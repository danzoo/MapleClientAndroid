//	This file is part of the continued Journey MMORPG client
//	Copyright (C) 2015-2019  Daniel Allendorf, Ryan Payton
//
//	This program is free software: you can redistribute it and/or modify
//	it under the terms of the GNU Affero General Public License as published by
//	the Free Software Foundation, either version 3 of the License, or
//	(at your option) any later version.
//
//	This program is distributed in the hope that it will be useful,
//	but WITHOUT ANY WARRANTY; without even the implied warranty of
//	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//	GNU Affero General Public License for more details.
//
//	You should have received a copy of the GNU Affero General Public License
//	along with this program.  If not, see <https://www.gnu.org/licenses/>.
#include "Summon.h"

#include <imgwz/wz.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

#include "../../Character/CharStats.h"
#include "../../Character/Player.h"
#include "../../Character/SkillId.h"
#include "../../Character/SkillLookup.h"
#include "../../Constants.h"
#include "../../Net/Packets/GameplayPackets.h"
#include "../Stage.h"
#include "MapMobs.h"
#include "Mob.h"
#include "StringHandling.h"

#ifdef MS_DEBUG_HITBOXES
#include "../../Graphics/GraphicsGL.h"
#endif

namespace ms {
namespace {
auto fn_move_summon = []<typename... T>(T &&...args) {
    MoveSummonPacket(std::forward<T>(args)...).dispatch();
};

auto fn_summon_attack = []<typename... T>(T &&...args) {
    SummonAttackPacket(std::forward<T>(args)...).dispatch();
};

constexpr double TWO_PI = 6.283185307179586;

// 圣龙召唤 (Summon Dragon, Priest). Uses the Beholder trailing-leash motion model.
constexpr int32_t SUMMON_DRAGON_SKILL = 2311006;

// Only this summon has a measured original-client baseline (REPORT.md 5.13,
// evidence/baseline/beholder_parity.json 12/12). Everything else keeps the legacy
// hand-tuned model, which must never be described as 1:1 reverse-engineered.
constexpr int32_t BEHOLDER_SKILL_ID = static_cast<int32_t>(SkillId::BEHOLDER);

// Summons that share the Beholder trailing-leash motion model (displacement mirror,
// linear height chase, leashed warp). They still attack unlike Beholder itself.
constexpr int32_t ELQUINES_SKILL_ID = static_cast<int32_t>(SkillId::ELQUINES);
constexpr int32_t IFRIT_SKILL_ID = static_cast<int32_t>(SkillId::IFRIT);
constexpr int32_t BAHAMUT_SKILL_ID = static_cast<int32_t>(SkillId::BAHAMUT);

// MapleRoyals ships trimmed versions of a few summon animations. Keep the
// frame sets here instead of rewriting the shared WZ-derived resources, so the
// rest of the client keeps the stock v83 frames.
const std::set<int16_t> &royals_frames(int32_t skill_id, Summon::Stance stance) {
    static const std::set<int16_t> puppet_stand = { 0, 1, 2, 5, 6, 7, 8 };
    static const std::set<int16_t> all_frames;

    if ((skill_id == 31002 || skill_id == 31002)
        && stance == Summon::Stance::STAND) {
        return puppet_stand;
    }
    return all_frames;
}

// The server's WeaponType multiplier table, keyed by the client's Weapon::Type. A
// summon's reported damage is validated against a cap built from this, so the client
// must use the very same numbers rather than its own attack multiplier.
double server_weapon_multiplier(Weapon::Type type) {
    switch (type) {
        case Weapon::SWORD_1H: return 4.0;
        case Weapon::AXE_1H:
        case Weapon::MACE_1H: return 4.4;
        case Weapon::DAGGER:
        case Weapon::WAND:
        case Weapon::STAFF:
        case Weapon::CROSSBOW:
        case Weapon::CLAW:
        case Weapon::GUN: return 3.6;
        case Weapon::BOW: return 3.4;
        case Weapon::SWORD_2H: return 4.6;
        case Weapon::AXE_2H:
        case Weapon::MACE_2H:
        case Weapon::KNUCKLE: return 4.8;
        case Weapon::SPEAR:
        case Weapon::POLEARM: return 5.0;
        default: return 4.0;  // No weapon: the server falls back to SWORD1H.
    }
}
}  // namespace

uint8_t Summon::value_of(Stance stance, bool flip) {
    return flip ? stance : stance + 1;
}

Summon::Summon(int32_t oid,
               int32_t owner_cid,
               int32_t skill_id,
               int8_t skill_level,
               Point<int16_t> position,
               int8_t movement_type,
               bool can_attack,
               bool animated) :
    MapObject(oid, position),
    skill_id_(skill_id),
    owner_cid_(owner_cid),
    skill_level_(skill_level),
    movement_type_(static_cast<MovementType>(movement_type)),
    can_attack_(can_attack),
    animated_spawn_(animated) {
    load_animations();

    // Summons hover: the flying integrator applies no gravity and damps motion to rest,
    // so a stationary summon holds its spawn point while a follower can still be driven.
    phobj_.type = PhysicsObject::Type::FLYING;
    remote_x_ = phobj_.crnt_x();
    remote_y_ = phobj_.crnt_y();

    // Register on the owner's layer from the first frame (MapObjects::add reads get_layer()).
    draw_layer_ = owner_layer();

    // Play the summoning flourish first when the spawn is animated; otherwise rest
    // in the idle pose right away.
    if (animated_spawn_ && animations_.count(Stance::SUMMONED)) {
        set_stance(Stance::SUMMONED);
    } else {
        set_stance(Stance::STAND);
    }
}

void Summon::load_animations() {
    std::string strid = skill_lookup::string_id(skill_id_);
    std::string jobid = skill_lookup::img_stem(skill_id_);
    img::node src = img::wz::skill[jobid + ".img"]["skill"][strid];

    // Damage comes from the same level node the server reads (pad = watk, mad = matk).
    img::node level = src["level"][std::to_string(skill_level_)];
    pad_ = level["pad"].get_integer();
    mad_ = level["mad"].get_integer();

    img::node art = src["summon"];
    if (!art) {
        // v209 stripped summon animations from most summon skills (only Beholder retains
        // its own). Fall back to Beholder's art so the summon is visible and functional.
        art = img::wz::skill["132.img"]["skill"]["1321007"]["summon"];
    }
    if (!art) {
        animations_[Stance::STAND] = Animation();
        return;
    }

    can_fly_ = art["fly"].size() > 0;
    has_attack_anim_ = art["attack1"].size() > 0;

    // WZ `summon/attack1/info/mobCount` caps a swing's victims, nearest first. The key is
    // absent on single-target birds (Silver Hawk 3111005, Golden Eagle 3211005), so their
    // default of 1 is exactly the archive's own statement of the limit.
    attack_mob_count_ = static_cast<int8_t>(
        std::min<int32_t>(127, std::max<int32_t>(
            1, art["attack1"]["info"]["mobCount"].get_integer(1))));

    // The skill's own hit overlay lives at the skill root (not under `summon`), mirroring how
    // SingleHitEffect reads it. Drawn on each struck mob so a summon's blow flashes the same
    // impact sprite a player attack does.
    img::node hit = src["hit"]["0"];
    if (hit.size() > 0) {
        has_hit_effect_ = true;
        hit_effect_ = hit;
        hit_effect_pos_ = hit["pos"];
        hit_effect_z_ = hit["z"];
    }
    img::node hit_alt = src["hit"]["1"];
    if (hit_alt.size() > 0) {
        has_hit_effect_alt_ = true;
        hit_effect_alt_ = hit_alt;
        hit_effect_alt_pos_ = hit_alt["pos"];
        hit_effect_alt_z_ = hit_alt["z"];
    }

    animations_[Stance::STAND] = Animation(art["stand"], royals_frames(skill_id_, Stance::STAND));
    animations_[Stance::MOVE] = can_fly_ ? art["fly"] : art["move"];
    animations_[Stance::DIE] = art["die"];
    if (art["summoned"].size() > 0) {
        animations_[Stance::SUMMONED] = art["summoned"];
    }
    if (has_attack_anim_) {
        animations_[Stance::ATTACK] =
            Animation(art["attack1"], royals_frames(skill_id_, Stance::ATTACK));
        attack_anim_ms_ = animations_[Stance::ATTACK].get_total_delay();
    }
}

void Summon::set_stance(Stance newstance) {
    // Fall back to the idle pose for any stance this summon has no frames for, so the
    // current stance always maps to a drawable animation.
    if (!animations_.count(newstance)) {
        newstance = Stance::STAND;
    }
    if (stance_ != newstance) {
        stance_ = newstance;
        animations_.at(stance_).reset();
    }
}

void Summon::set_owner(bool owner) {
    is_owner_ = owner;
    if (owner) {
        remote_position_ = false;
        sync_counter_ = 0;
        attack_timer_ = Constants::SUMMON_ATTACK_INTERVAL_MS / 2;
        // Start the Beholder displacement mirror from this tick, not from a stale x.
        beholder_owner_x_valid_ = false;
    } else {
        remote_x_ = phobj_.crnt_x();
        remote_y_ = phobj_.crnt_y();
        remote_position_ = true;
    }
}

bool Summon::is_owner() const {
    return is_owner_;
}

int32_t Summon::get_skill_id() const {
    return skill_id_;
}

int32_t Summon::get_owner_cid() const {
    return owner_cid_;
}

Summon::MovementType Summon::get_movement_type() const {
    return movement_type_;
}

bool Summon::is_alive() const {
    return active_ && !dead_;
}

void Summon::destroy(bool animated) {
    if (dying_) {
        return;
    }
    if (animated && animations_.count(Stance::DIE)) {
        dying_ = true;
        set_stance(Stance::DIE);
    } else {
        dead_ = true;
    }
}

int8_t Summon::owner_layer() const {
    // Draw with the owner's layer, never the summon's own physics-derived one. The
    // summon hovers next to the owner, so move_object may resolve a foothold on a
    // different layer than the owner stands on — or none at all (layer 0), which
    // let map tiles paint over it. A climbing owner draws at layer 7 (Char::get_layer);
    // inheriting that keeps the summon in front of the rope-climber too. Stage draws
    // summons after the player within the same layer, so equal layers still put the
    // summon on top of its owner.
    Stage &stage = Stage::get();
    if (owner_cid_ == stage.get_player().get_cid()) {
        return stage.get_player().get_layer();
    }
    if (auto owner = stage.get_chars().get_char(owner_cid_)) {
        return owner->get().get_layer();
    }
    // Owner not on this map (yet): keep the physics-derived layer.
    return phobj_.fhlayer;
}

int8_t Summon::get_layer() const {
    // Cached bucket layer, NOT a live read of the owner. MapObjects::update migrates
    // an object between draw buckets only when update()'s return differs from
    // get_layer() read before the update; a live getter makes both sides equal and
    // the summon would stay drawn from its spawn-layer bucket forever.
    return draw_layer_;
}

int8_t Summon::update(const Physics &physics) {
    if (!active_) {
        draw_layer_ = owner_layer();
        return draw_layer_;
    }

    // Advance the current animation. A one-shot pose (summoned / attack / die) falls
    // back to idle — or to removal, for die — when it runs out.
    bool aniend = false;
    if (animations_.count(stance_)) {
        aniend = animations_.at(stance_).update();
    }

    if (aniend || !animations_.at(stance_).is_animated()) {
        if (stance_ == Stance::DIE) {
            dead_ = true;
        } else if (stance_ == Stance::SUMMONED) {
            set_stance(Stance::STAND);
        } else if (stance_ == Stance::ATTACK) {
            set_stance(Stance::STAND);
            if (skill_id_ == static_cast<int32_t>(SkillId::GAVIOTA)) {
                // The bomb toss sends the seagull up and away; keep it off the field
                // until the attack timer brings it back for the next run.
                hidden_ = true;
            }
        }
    }

    if (dead_) {
        deactivate();
        return -1;
    }

    // Long-distance teleport: a short procedural fade, not an animation. Phase 1 fades out at the
    // old spot then jumps to the destination; phase 2 fades back in. Keeping it off the frame
    // data makes it snappy regardless of how long the summon's death/spawn art is.
    if (teleport_phase_ != 0) {
        teleport_t_ += Constants::TIMESTEP;
        if (teleport_t_ >= Constants::SUMMON_TELEPORT_FADE_MS) {
            if (teleport_phase_ == 1) {
                phobj_.set_x(teleport_dest_.x());
                phobj_.set_y(teleport_dest_.y());
                phobj_.hspeed = 0.0;
                phobj_.vspeed = 0.0;
                teleport_phase_ = 2;
                // Relay the arrival at once. The fade hid a jump of up to ~200 px, and a remote
                // client that only learns about it on the next regular sync would ease across the
                // whole gap instead of appearing beside the owner.
                sync_counter_ = 0;
                report_movement();
            } else {
                teleport_phase_ = 0;
            }
            teleport_t_ = 0;
        }
    }

    // An attack pose is held for its own window before the summon may swing again; the
    // animation-end above returns it to idle, this only gates the owner's next attack.
    if (attack_hold_ > 0) {
        attack_hold_ -= Constants::TIMESTEP;
    }

    // While dying, let the death animation play out untouched. The follow logic below would
    // otherwise override the DIE stance back to idle, so the summon would never finish
    // despawning and would linger as a ghost that still swings at mobs.
    // While attacking, hold position too: the swing animates in place and the summon only
    // resumes following the owner once the attack animation has finished. Exception: the
    // flash attack hides the summon behind a 1x1 frame for part of the swing, so track the
    // anchor underneath it and it reappears beside the owner as they are NOW rather than at
    // the spot the attack launched from.
    // While teleporting, hold position so the fade plays out at each endpoint.
    const bool flash_hidden = stance_ == Stance::ATTACK && attack_frame_hidden();
    if (!dying_ && (stance_ != Stance::ATTACK || flash_hidden) && teleport_phase_ == 0) {
        // The server's movement_type byte cannot be recovered from the client (REPORT.md 5.13
        // evidence boundary), but the measured original Beholder always follows its owner.
        // Use that measured path even if the server happens to label this summon STATIONARY.
        const bool beholder = skill_id_ == BEHOLDER_SKILL_ID;
        if (movement_type_ != STATIONARY || beholder) {
            if (is_owner_) {
                update_owner_motion(physics);
            } else if (remote_position_) {
                update_remote_motion(physics);
            }
        } else {
            physics.move_object(phobj_);
        }
    }

    damage_numbers_.remove_if(
        [](DamageNumber &number) { return number.update(); });

    draw_layer_ = owner_layer();
    return draw_layer_;
}

void Summon::update_owner_motion(const Physics &physics) {
    // Non-const: get_phobj() is a non-const accessor.
    Player &player = Stage::get().get_player();
    // Anchor off the owner's continuous position rather than the int16 map position, whose +-1px
    // quantization leaks through the easing as a visible jitter while the owner walks or stands.
    const PhysicsObject &owner_phobj = player.get_phobj();
    const double owner_x = owner_phobj.crnt_x();
    const double owner_y = owner_phobj.crnt_y();
    const Point<int16_t> owner = player.get_position();

    // Beholder (1321007) is the only summon with a measured original-client baseline.
    // Elquines, Ifrit, Bahamut and Summon Dragon share the same trailing-leash motion model;
    // they still attack (handled by tick_attack), but movement follows the Beholder path.
    if (skill_id_ == BEHOLDER_SKILL_ID
        || skill_id_ == ELQUINES_SKILL_ID
        || skill_id_ == IFRIT_SKILL_ID
        || skill_id_ == BAHAMUT_SKILL_ID
        || skill_id_ == SUMMON_DRAGON_SKILL) {
        update_beholder_motion(physics, owner_x, owner_y, owner_phobj.hspeed);
        return;
    }

    // Birds orbit above the owner's head.
    const bool orbit = movement_type_ == CIRCLE_FOLLOW;

    const double prev_x = phobj_.crnt_x();
    double target_x;
    double target_y;
    if (orbit) {
        circle_angle_ += Constants::SUMMON_CIRCLE_SPEED * Constants::TICK_SECONDS;
        if (circle_angle_ > TWO_PI) {
            circle_angle_ -= TWO_PI;
        }
        target_x = owner_x + std::cos(circle_angle_) * Constants::SUMMON_CIRCLE_RADIUS;
        target_y = owner_y + Constants::SUMMON_FOLLOW_Y
                   + std::sin(circle_angle_) * Constants::SUMMON_CIRCLE_RADIUS * 0.5;
    } else {
        // Anchor behind the owner along the last WALK direction. Latching onto actual movement
        // (not the instantaneous facing) means an in-place turn — facing the other way to attack,
        // say — never swings the anchor or the summon's facing to the other side.
        if (owner.x() != last_owner_x_) {
            behind_dir_ = player.getflip() ? 1.0 : -1.0;  // +1 = owner faces/walks right
            last_owner_x_ = owner.x();
        }

        // Free-roam hysteresis. Commit to flying home only once the owner leaves the roam
        // radius, and stand the summon down again only once it is back inside the tighter
        // resume radius; the wide gap between the two thresholds keeps the latch from flapping
        // right at the edge as the owner walks back and forth.
        const double gap = std::abs(prev_x - owner_x);
        if (!returning_ && gap > Constants::SUMMON_FREE_ROAM_RADIUS) {
            returning_ = true;
        } else if (returning_ && gap <= Constants::SUMMON_ATTACK_RESUME_DISTANCE) {
            returning_ = false;
        }

        if (returning_) {
            target_x = owner_x - behind_dir_ * Constants::SUMMON_COMPANION_BACK;
        } else {
            // Free-roaming: hold the current horizontal spot instead of snapping to the owner
            // every frame, so the summon may stay put and keep swinging at mobs around it while
            // the owner moves anywhere inside the roam radius. Height still eases to the owner's
            // feet so it never drifts to a stale floor level.
            target_x = prev_x;
        }
        target_y = owner_y + Constants::SUMMON_COMPANION_Y;
    }

    // Ease both axes exponentially toward the anchor. Unlike a bang-bang force this never
    // overshoots, so a fast return home glides to a stop instead of oscillating around the owner.
    // A flash-hidden summon has no visible frame to glide across: land exactly on the anchor so
    // it surfaces at the spot it should be following, with no residual ease-in offset.
    const bool snap = stance_ == Stance::ATTACK;
    const double x_ease =
        snap ? 1.0
             : 1.0 - std::exp(-Constants::TIMESTEP / (1000.0 * Constants::SUMMON_FOLLOW_X_TAU));
    const double y_ease =
        snap ? 1.0
             : 1.0
                   - std::exp(-Constants::TIMESTEP
                              / (1000.0 * Constants::SUMMON_FOLLOW_HEIGHT_TAU));
    const double eased_x = prev_x + (target_x - prev_x) * x_ease;
    const double eased_y = phobj_.crnt_y() + (target_y - phobj_.crnt_y()) * y_ease;

    phobj_.type = PhysicsObject::Type::FLYING;
    phobj_.hforce = 0.0;
    phobj_.hspeed = 0.0;
    phobj_.vspeed = 0.0;
    phobj_.vforce = 0.0;
    phobj_.set_x(eased_x);
    phobj_.set_y(eased_y);
    physics.move_object(phobj_);
    phobj_.set_x(eased_x);
    phobj_.set_y(eased_y);

    if (orbit) {
        // Bird summon art faces left when drawn unflipped, so mirror it on rightward travel;
        // the opposite sign here flew the hawks and eagles tail-first around the owner.
        // Keep the swing's facing while a flash attack is hidden, so the bird surfaces still
        // turned toward the mob it struck instead of toward its orbit travel.
        if (stance_ != Stance::ATTACK) {
            flip_ = (target_x - prev_x) > 0.0;
        }
    } else {
        // Face the direction the summon is actually traveling, not the owner's instantaneous
        // facing. When the owner turns and walks the other way the anchor jumps to the new
        // behind-side; keying flip on real per-frame displacement makes the summon turn to lead
        // the move instead of snapping its facing first and then sliding backwards across.
        // Held steady once settled so it never flickers at the anchor. (Summon polarity: +x = right.)
        const double dx = eased_x - prev_x;
        if (std::abs(dx) > 0.5) {
            flip_ = dx > 0.0;
        }
    }

    // The owner got too far (e.g. ran off during a frozen swing): fade out here and reappear
    // beside them instead of easing the whole way across the map.
    // Land beside the CURRENT owner (raw anchor), never a lagging value, or the threshold
    // re-trips on the next frame and the summon loops in place.
    if (!orbit && std::abs(eased_x - owner_x) > Constants::SUMMON_TELEPORT_DISTANCE) {
        const double snap_x = owner_x - behind_dir_ * Constants::SUMMON_COMPANION_BACK;
        const double snap_y = owner_y + Constants::SUMMON_COMPANION_Y;
        begin_teleport(Point<int16_t>(static_cast<int16_t>(snap_x),
                                      static_cast<int16_t>(snap_y)));
        return;
    }

    // Travel pose only while actually closing on the anchor; otherwise stand. Keyed on real
    // per-frame displacement so the pose never flickers near the anchor.
    if (stance_ != Stance::ATTACK && stance_ != Stance::SUMMONED) {
        const bool moving = std::abs(eased_x - prev_x) > 0.5;
        set_stance(moving ? Stance::MOVE : Stance::STAND);
    }

    sync_counter_ += Constants::TIMESTEP;
    if (sync_counter_ >= Constants::SUMMON_SYNC_MS) {
        sync_counter_ = 0;
        report_movement();
    }
}

void Summon::apply_owner_position(const Physics &physics, double x, double y) {
    // The original summon is not a physics actor: no foothold, no gravity, no integrator.
    // Zero every drive, let move_object refresh the layer bookkeeping, then restore the
    // exact owner-driven position (the same pattern the legacy owner path uses).
    phobj_.type = PhysicsObject::Type::FLYING;
    phobj_.hforce = 0.0;
    phobj_.hspeed = 0.0;
    phobj_.vspeed = 0.0;
    phobj_.vforce = 0.0;
    phobj_.set_x(x);
    phobj_.set_y(y);
    physics.move_object(phobj_);
    phobj_.set_x(x);
    phobj_.set_y(y);
}

void Summon::update_beholder_motion(const Physics &physics,
                                    double owner_x,
                                    double owner_y,
                                    double owner_vx) {
    // Original PC Beholder (skill 1321007), REPORT.md 5.13 / maple_physics/summon.py.
    // Measured on 193.6 s of read-only live sampling: 70 px trailing leash, per-tick
    // mirror of the owner's displacement, fixed 7 px / 30 ms height chase, one-tick
    // snaps at ~200 px vertical / ~155 px horizontal lag, no attack, no timer, no fade.
    //
    // DEPARTURE from that baseline, on request: the two snaps keep their measured
    // thresholds and destinations but travel through the shared teleport fade
    // (SUMMON_TELEPORT_FADE_MS out, then in) instead of landing in one tick.
    //
    // Tick conversion: the original ran at 30 ms and stored integer coordinates. This
    // port runs at TICK_SECONDS (14 ms), so rates are expressed per second and positions
    // stay continuous; get_position() and the draw path still quantize to int16. A
    // continuous trajectory re-samples the measured px/s exactly instead of losing up
    // to half a pixel to rounding on every 14 ms tick.
    const double dt = Constants::TICK_SECONDS;
    const double prev_x = phobj_.crnt_x();
    const double prev_y = phobj_.crnt_y();

    // Mirror the owner's displacement between two owner-side updates. Measuring it from
    // the stored x makes this independent of whether Stage updates the player before or
    // after the summons, and reproduces the original's "mirror every tick" rule directly.
    const double owner_dx = beholder_owner_x_valid_
                                ? owner_x - beholder_owner_x_
                                : 0.0;
    beholder_owner_x_ = owner_x;
    beholder_owner_x_valid_ = true;

    // Latch the owner's actual walk direction, not instantaneous facing. The ~1 s pause
    // seen on a reversal is the 140 px crossing from owner+70 to owner-70: the summon
    // never walks towards the owner, the owner has to come to it. No timer is involved.
    if (owner_vx > 0.0) {
        behind_dir_ = 1.0;
    } else if (owner_vx < 0.0) {
        behind_dir_ = -1.0;
    }

    const double dy = owner_y - prev_y;
    if (std::fabs(dy) >= Constants::SUMMON_BEHOLDER_VERTICAL_WARP_MIN_LAG_PX) {
        // Height lag ~180 px: the measured original landed straight onto the owner's exact
        // (x,y) in ONE tick (all four events within 1 px of the owner's coordinates). Keep
        // that destination, but travel to it through the shared teleport fade rather than
        // popping across the map.
        begin_teleport(Point<int16_t>(static_cast<int16_t>(owner_x),
                                      static_cast<int16_t>(owner_y)));
        return;
    }

    // Fixed linear height chase (7 px per original 30 ms tick = 233.33 px/s),
    // clamped so the final short step lands exactly on the owner's height.
    const double vstep = Constants::SUMMON_BEHOLDER_VERTICAL_FOLLOW_SPEED * dt;
    double new_y = prev_y;
    if (dy > 0.0) {
        new_y = prev_y + std::min(vstep, dy);
    } else if (dy < 0.0) {
        new_y = prev_y - std::min(vstep, -dy);
    }

    // Horizontal: mirror the owner's displacement only while the summon is on the
    // TRAILING side at the 70 px leash. 591/616 (95.9%) of measured small steps
    // equal round(|owner.vx| * 0.030 s) within 1 px; full speed gives 4..5 px.
    //
    // RECONSTRUCTION, not a recovered machine-code formula: the capture shows the
    // summon standing still for ~1 s on a direction reversal while the owner covers
    // the 140 px crossing between +70 and -70 (REPORT.md 5.13). This gate is the
    // geometric consequence of the measured 70 px anchor - the summon never walks
    // towards the owner - not a separately measured rule. The 0.5 px tolerance is
    // a port-side implementation epsilon, NOT a reverse-engineered value.
    double new_x = prev_x;
    const double trailing_gap = behind_dir_ * (owner_x - prev_x);
    if (trailing_gap
        >= Constants::SUMMON_BEHOLDER_FOLLOW_DISTANCE_PX - 0.5) {
        new_x = prev_x + owner_dx;
    }

    // Horizontal lag ~150 px: the measured original snapped back onto the 70 px anchor in
    // ONE tick. Same treatment as the vertical warp - measured destination, faded travel.
    if (std::fabs(owner_x - new_x)
        >= Constants::SUMMON_BEHOLDER_HORIZONTAL_WARP_MIN_LAG_PX) {
        const double anchor_x = owner_x
                                - behind_dir_ * Constants::SUMMON_BEHOLDER_FOLLOW_DISTANCE_PX;
        begin_teleport(Point<int16_t>(static_cast<int16_t>(anchor_x),
                                      static_cast<int16_t>(new_y)));
        return;
    }

    apply_owner_position(physics, new_x, new_y);

    // Original stances: 2 = move right, 3 = move left, 4/5 = stand/fall. A purely
    // vertical chase therefore stays in STAND, and Beholder has no ATTACK stance at all.
    const double dx = new_x - prev_x;
    if (dx > 0.0) {
        flip_ = true;
    } else if (dx < 0.0) {
        flip_ = false;
    }
    if (stance_ != Stance::ATTACK && stance_ != Stance::SUMMONED) {
        set_stance(dx != 0.0 ? Stance::MOVE : Stance::STAND);
    }

    // A warp never reaches this point: both warp branches return through begin_teleport,
    // which relays the arrival from the fade's landing instead (see Summon::update).
    sync_counter_ += Constants::TIMESTEP;
    if (sync_counter_ >= Constants::SUMMON_SYNC_MS) {
        sync_counter_ = 0;
        report_movement();
    }
}

void Summon::begin_teleport(Point<int16_t> dest) {
    if (dying_ || teleport_phase_ != 0) {
        return;
    }
    teleport_dest_ = dest;
    teleport_phase_ = 1;
    teleport_t_ = 0;
    pending_hits_.clear();
    damage_delay_ = 0;
    // The displacement mirror measures the owner's movement since the previous owner-side tick.
    // The freeze below skips ~2 fade phases worth of those ticks, so restart the mirror on the
    // first tick after landing rather than dumping the whole skipped movement into one step.
    beholder_owner_x_valid_ = false;
}

void Summon::update_remote_motion(const Physics &physics) {
    // A flash-hidden summon surfaces exactly on the relayed follow anchor; there is no visible
    // frame to ease across while it is off-screen.
    const bool snap = stance_ == Stance::ATTACK;
    const double alpha =
        snap ? 1.0
             : 1.0 - std::exp(-Constants::TIMESTEP / (1000.0 * Constants::MOB_REMOTE_TAU));
    double x = phobj_.crnt_x() + (remote_x_ - phobj_.crnt_x()) * alpha;
    double y = phobj_.crnt_y() + (remote_y_ - phobj_.crnt_y()) * alpha;

    if (std::fabs(x - remote_x_) < 0.5) {
        x = remote_x_;
    }
    if (std::fabs(y - remote_y_) < 0.5) {
        y = remote_y_;
    }

    phobj_.x = x;
    phobj_.y = y;
    phobj_.hspeed = 0.0;
    phobj_.vspeed = 0.0;
    phobj_.hforce = 0.0;
    phobj_.vforce = 0.0;
    phobj_.normalize();
    physics.get_fht().update_fh(phobj_);
}

void Summon::report_movement() {
    if (!is_owner_ || !is_alive()) {
        return;
    }
    fn_move_summon(oid_,
                   get_position(),
                   Movement(phobj_, value_of(stance_, flip_)));
}

void Summon::send_movement(Point<int16_t> start, std::vector<Movement> &&movements) {
    if (is_owner_ || !is_alive() || movements.empty()) {
        return;
    }

    // Only the final absolute position matters for a hovering summon; relative and
    // teleport fragments accumulate onto the start point just as the server does.
    Point<int16_t> position = start;
    for (const auto &movement : movements) {
        switch (movement.type) {
            case Movement::ABSOLUTE:
            case Movement::JUMPDOWN:
            case Movement::CHAIR:
                position = Point<int16_t>(movement.xpos, movement.ypos);
                break;
            case Movement::RELATIVE:
                position += Point<int16_t>(movement.xpos, movement.ypos);
                break;
            default: break;
        }
        flip_ = (movement.newstate % 2) == 0;
    }

    remote_x_ = position.x();
    remote_y_ = position.y();
    remote_position_ = true;
}

Rectangle<int16_t> Summon::attack_range() const {
    const Point<int16_t> origin = get_position();
    const int16_t reach = Constants::SUMMON_ATTACK_RANGE_X;
    const int16_t half = Constants::SUMMON_ATTACK_RANGE_Y;

    // Acquisition is symmetric: a summon (a stationary puppet above all) never turns on
    // its own, so it must be able to reach a mob on either side. The swing then faces
    // whichever target was picked.
    return Rectangle<int16_t>(Point<int16_t>(origin.x() - reach, origin.y() - half),
                              Point<int16_t>(origin.x() + reach, origin.y() + half));
}

bool Summon::attack_frame_hidden() const {
    auto attack = animations_.find(Stance::ATTACK);
    if (attack == animations_.end()) {
        return false;
    }
    // The flash hold is authored as a 1x1 canvas at the animation's midpoint (Silver Hawk,
    // Golden Eagle, Phoenix, Frost Prey): the bird is off-screen striking the mob, then the
    // remaining frames fly it back into view.
    const Point<int16_t> dimensions = attack->second.get_dimensions();
    return dimensions.x() <= 1 && dimensions.y() <= 1;
}

#ifdef MS_DEBUG_HITBOXES
Rectangle<int16_t> Summon::get_attack_bounds() const {
    return attack_range();
}

void Summon::draw_debug_hitbox(double viewx, double viewy) const {
    if (!is_alive() || !can_attack_) {
        return;
    }
    const Rectangle<int16_t> bounds = attack_range();
    const std::array<Point<double>, 4> corners {
        Point<double>(bounds.left() + viewx, bounds.top() + viewy),
        Point<double>(bounds.right() + viewx, bounds.top() + viewy),
        Point<double>(bounds.right() + viewx, bounds.bottom() + viewy),
        Point<double>(bounds.left() + viewx, bounds.bottom() + viewy)
    };
    const Color color(0.2f, 0.7f, 1.0f, 0.9f);
    for (size_t i = 0; i < corners.size(); ++i) {
        GraphicsGL::get().draw_debug_line(corners[i], corners[(i + 1) % corners.size()], color);
    }
}
#endif

int32_t Summon::compute_damage_cap() const {
    const Player &player = Stage::get().get_player();
    const CharStats &stats = player.get_stats();

    if (pad_ == 0) {
        // Magic summon: mirror the server's calculateMaxBaseMagicDamage path.
        const int32_t matk = std::max(stats.get_total(EquipStat::MAGIC), 14);
        const int32_t totalint = stats.get_total(EquipStat::INT);

        int32_t base = matk;
        if (totalint > 2000) {
            base -= 2000;
            base += static_cast<int32_t>(0.09033024267 * totalint + 3823.8038);
        } else {
            base -= totalint;
            const double exponent = totalint > 1700 ? 1.300631341 : 1.290631341;
            base += static_cast<int32_t>(0.1996049769 * std::pow(totalint, exponent));
        }
        const int32_t magic_base = (base * 107) / 100;
        return static_cast<int32_t>(magic_base * (0.05 * mad_));
    }

    // Physical summon: mirror calculateMaxBaseDamage with the server's weapon table.
    const int32_t watk = std::max(stats.get_total(EquipStat::WATK), 14);
    const Weapon::Type weapon = stats.get_weapontype();

    // With no weapon the server's cap collapses to 1 (or a pirate-specific formula this
    // does not replicate), so a positive figure here could trip the autoban. Report none;
    // physical summons belong to bowmen and pirates, who always have a weapon equipped.
    if (weapon == Weapon::NONE) {
        return 0;
    }

    const double multiplier = server_weapon_multiplier(weapon);

    int32_t main;
    int32_t secondary;
    switch (weapon) {
        case Weapon::BOW:
        case Weapon::CROSSBOW:
        case Weapon::GUN:
            main = stats.get_total(EquipStat::DEX);
            secondary = stats.get_total(EquipStat::STR);
            break;
        case Weapon::CLAW:
        case Weapon::DAGGER:
            main = stats.get_total(EquipStat::LUK);
            secondary = stats.get_total(EquipStat::DEX) + stats.get_total(EquipStat::STR);
            break;
        default:
            main = stats.get_total(EquipStat::STR);
            secondary = stats.get_total(EquipStat::DEX);
            break;
    }

    const int32_t max_base = static_cast<int32_t>(
        std::ceil((multiplier * main + secondary) / 100.0 * watk));
    const double mod = max_base >= 438 ? 0.054 : 0.077;
    return static_cast<int32_t>(max_base * (mod * pad_));
}

std::vector<std::pair<int32_t, int32_t>> Summon::compute_attack_damage(
    MapMobs &mobs) const {
    std::vector<std::pair<int32_t, int32_t>> result;
    // A summon without attack frames of its own (Beholder's skill poses, for one) never
    // swings here, and one whose damage node the server values at zero would trip the
    // damage autoban on any positive figure, so it stays silent too.
    if (!can_attack_ || !has_attack_anim_) {
        return result;
    }

    const Rectangle<int16_t> range = attack_range();
    const Point<int16_t> origin = get_position();

    // The reported figure must stay under the server's per-hit cap; roll inside a safe
    // fraction of it so a minor client/server stat drift can never trip the autoban.
    const int32_t cap = compute_damage_cap();
    if (cap <= 0) {
        return result;
    }
    const int32_t high = std::max<int32_t>(
        1, static_cast<int32_t>(cap * Constants::SUMMON_DAMAGE_FRACTION));
    const int32_t low = std::min<int32_t>(
        high,
        std::max<int32_t>(
            1, static_cast<int32_t>(cap * Constants::SUMMON_DAMAGE_MIN_FRACTION)));

    std::multimap<uint16_t, int32_t> by_distance;
    for (auto &entry : *mobs.get_mobs()) {
        const auto *mob = static_cast<const Mob *>(entry.second.get());
        if (mob && mob->is_alive() && mob->is_in_range(range)) {
            const uint16_t distance = mob->get_position().distance(origin);
            by_distance.emplace(distance, mob->get_oid());
        }
    }

    // Nearest first, and no more victims than the summon's own WZ mobCount allows.
    for (const auto &[distance, oid] : by_distance) {
        if (static_cast<int32_t>(result.size()) >= attack_mob_count_) {
            break;
        }
        const int32_t damage = low < high ? randomizer_.next_int(low, high + 1) : high;
        result.emplace_back(oid, damage);
    }

    return result;
}

bool Summon::tick_attack(MapMobs &mobs) {
    if (!is_owner_ || !can_attack_ || !has_attack_anim_ || !is_alive() || dying_) {
        return false;
    }

    // Land a swing that was wound up on an earlier frame, so the damage coincides with the
    // attack animation's impact instead of firing on its very first frame.
    if (damage_delay_ > 0) {
        // Unsigned countdown: flush on the last step rather than underflowing past zero.
        if (damage_delay_ <= Constants::TIMESTEP) {
            damage_delay_ = 0;
            flush_pending_damage(mobs);
        } else {
            damage_delay_ -= Constants::TIMESTEP;
        }
    }

    // The cadence timer always runs down; the animation hold only blocks a new swing
    // while the current one is still playing, so the two never stack into a longer wait.
    if (attack_timer_ > 0) {
        attack_timer_ -= Constants::TIMESTEP;
        return false;
    }
    if (hidden_) {
        hidden_ = false;
    }
    // Also wait for the swing animation itself to finish before winding up the next one, so
    // consecutive attacks play start-to-finish instead of overlapping mid-sequence. Never cut
    // into the spawn flourish or a teleport fade either.
    if (attack_hold_ > 0 || stance_ == Stance::ATTACK || stance_ == Stance::SUMMONED
        || teleport_phase_ != 0) {
        return false;
    }

    // While the free-roam latch is set the owner has walked off, so fly home first and do not
    // stop to swing at every mob en route — this is what removes the attack/creep/attack stutter.
    // Free-roaming (latch clear) the summon holds its ground and attacks whatever is in reach.
    if (returning_) {
        attack_timer_ = Constants::TIMESTEP * 8;
        return false;
    }

    const std::vector<std::pair<int32_t, int32_t>> hits = compute_attack_damage(mobs);
    if (hits.empty()) {
        // Nothing in range: keep polling at a short interval instead of the full swing wait.
        attack_timer_ = Constants::TIMESTEP * 8;
        return false;
    }
    attack_timer_ = Constants::SUMMON_ATTACK_INTERVAL_MS;

    // Face the nearest target for the swing (flip_ true = facing right, so face right only
    // when the target is to the right).
    const Point<int16_t> first = mobs.get_mob_position(hits.front().first);
    flip_ = first.x() > get_position().x();

    set_stance(Stance::ATTACK);
    attack_hold_ = Constants::SUMMON_ATTACK_INTERVAL_MS / 2;

    // Hold the blow until the swing reaches its impact — a fraction of this summon's own attack
    // animation — so the damage lands when the art connects (e.g. Ifrit's fist meeting the ground).
    pending_hits_ = hits;
    const uint32_t impact_ms =
        static_cast<uint32_t>(attack_anim_ms_ * Constants::SUMMON_ATTACK_IMPACT_FRACTION);
    damage_delay_ = static_cast<uint16_t>(std::min<uint32_t>(impact_ms, 0xFFFF));
    if (damage_delay_ == 0) {
        flush_pending_damage(mobs);
    }
    return true;
}

void Summon::show_hit_overlay(Mob &mob, bool primary) const {
    if (!has_hit_effect_) {
        return;
    }
    if (!primary && has_hit_effect_alt_) {
        mob.show_effect(hit_effect_alt_, hit_effect_alt_pos_, hit_effect_alt_z_, flip_);
    } else {
        mob.show_effect(hit_effect_, hit_effect_pos_, hit_effect_z_, flip_);
    }
}

void Summon::flush_pending_damage(MapMobs &mobs) {
    if (pending_hits_.empty()) {
        return;
    }

    std::vector<SummonAttackPacket::Target> targets;
    targets.reserve(pending_hits_.size());
    bool primary = true;
    for (const auto &[oid, damage] : pending_hits_) {
        auto mob = mobs.get_mobs()->get<Mob>(oid);
        if (!mob || !mob->get().is_alive()) {
            continue;  // the target moved out or died during the wind-up
        }
        const Point<int16_t> mobpos = mobs.get_mob_position(oid);
        targets.push_back({ oid, mobpos, 0, damage });

        // Show the blow locally: the server broadcasts summon damage to everyone but
        // the owner, so the owner renders its own numbers and flinch.
        const int16_t head = mobs.get_mob_head_position(oid).y();
        damage_numbers_.emplace_back(DamageNumber::Type::NORMAL, damage, head, mobpos.x());
        mob->get().apply_damage(damage, !flip_);
        show_hit_overlay(mob->get(), primary);
        primary = false;
    }
    pending_hits_.clear();

    if (!targets.empty()) {
        fn_summon_attack(oid_, flip_ ? 1 : 0, targets);
    }
}

void Summon::show_attack(
    int8_t direction,
    const std::vector<std::tuple<int32_t, int32_t, Point<int16_t>>> &targets) {
    if (!is_alive() || dying_) {
        return;
    }
    hidden_ = false;

    flip_ = direction != 0;
    if (has_attack_anim_) {
        set_stance(Stance::ATTACK);
        attack_hold_ = Constants::SUMMON_ATTACK_INTERVAL_MS / 2;
    }

    bool primary = true;
    for (const auto &[oid, damage, mob_pos] : targets) {
        const int16_t head_y = mob_pos.y() - 60;
        damage_numbers_.emplace_back(DamageNumber::Type::NORMAL, damage, head_y, mob_pos.x());
        // The mob's flinch rides on the server's generic hit broadcast, but that path cannot
        // know which summon skill's overlay to flash, so draw the impact sprite here or struck
        // mobs show numbers with no hit effect. Purely a draw overlay; it never touches stance.
        if (has_hit_effect_) {
            if (auto mob = Stage::get().get_mobs().get_mobs()->get<Mob>(oid)) {
                show_hit_overlay(mob->get(), primary);
                primary = false;
            }
        }
    }
}

void Summon::collect_textures(std::vector<const Texture *> &textures) const {
    for (const auto &entry : animations_) {
        entry.second.collect_textures(textures);
    }
    if (has_hit_effect_) {
        hit_effect_.collect_textures(textures);
    }
    if (has_hit_effect_alt_) {
        hit_effect_alt_.collect_textures(textures);
    }
}

void Summon::draw(double viewx, double viewy, float alpha) const {
    const Point<int16_t> absp = phobj_.get_absolute(viewx, viewy, alpha);

    // During a teleport the summon fades out at the old spot and fades in at the new one. The
    // fade rides on the DrawArgument opacity (operator+ multiplies color alpha) — the `alpha`
    // parameter is the frame-interpolation factor, not transparency, so it must stay untouched.
    DrawArgument args(absp, flip_);
    if (teleport_phase_ != 0) {
        const float t = std::min(1.0f, static_cast<float>(teleport_t_)
                                     / static_cast<float>(Constants::SUMMON_TELEPORT_FADE_MS));
        args = args + ((teleport_phase_ == 1) ? (1.0f - t) : t);
    }

    if (!dead_ && !hidden_ && animations_.count(stance_)) {
        animations_.at(stance_).draw(args, alpha);
    }

    for (const auto &number : damage_numbers_) {
        number.draw(viewx, viewy, alpha);
    }
}
}  // namespace ms
