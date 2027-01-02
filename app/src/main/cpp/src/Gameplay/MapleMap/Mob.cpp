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
#include "Mob.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

#include <imgwz/bitmap.hpp>
#include <imgwz/node.hpp>
#include <imgwz/wz.hpp>

#include "../../Character/Player.h"
#include "../../Character/SkillId.h"
#include "../../Character/SkillLookup.h"
#include "../../Constants.h"
#include "../../Net/Packets/AttackAndSkillPackets.h"
#include "../../Net/Packets/GameplayPackets.h"
#include "../Combat/AttackHitbox.h"
#include "../Physics/PhysicsParams.h"
#include "../Stage.h"
#include "StringHandling.h"

#ifdef MS_DEBUG_HITBOXES
#include "../../Graphics/GraphicsGL.h"
#endif

namespace ms {
namespace {
auto fn_move_mob = []<typename... T>(T && ...args) {
    MoveMobPacket(std::forward<T>(args)...).dispatch();
};

// How long a mob spends coming in and going out. The time is named in Constants and the step is
// whatever the updates it takes to spend it work out to.
constexpr float FADE_STEP = Constants::TIMESTEP / Constants::MOB_FADE_MS;

// Grace period after the queued-hit estimate expires. Real blows either arrive before this or
// keep the estimate alive while their projectile is flying; anything left after the grace is a
// token whose effect was dropped and must not block the death animation.
constexpr int16_t PENDING_HIT_STALE_MS = 600;

// Upper bound on waiting for the local blow that gates a server aggro grant, matching the other
// hit-gated statuses so a dropped effect still lets the mob fight.
constexpr int32_t AGGRO_PENDING_WAIT_MS = 3000;

// Upper bound on the post-kill fall. Almost every drop ends on a foothold well before this; the
// timer only exists so a mob knocked off the bottom of the map still finishes its death animation.
constexpr int16_t DEATH_FALL_TIMEOUT_MS = 3000;

// How long a finished death pose waits for its revive spawn. The server schedules that spawn on
// its own clock, so the packet can trail the local death animation by a few hundred milliseconds;
// holding the last frame bridges that gap instead of dropping the corpse and fading a new mob in.
constexpr int16_t DEATH_REVIVE_HOLD_MS = 2000;

// Control grants and spawn packets carry whole-pixel coordinates while a slope's surface is
// fractional, so the reported feet y can land up to a pixel below the surface under them (and
// the server stores a position 2 px above the feet, adding more). The foothold lookup only
// accepts ground at or below the feet, so such a mob would lose the slope and be handed to
// whatever platform lies underneath. Seat a freshly placed body on any surface within this
// distance.
constexpr double GROUND_SEAT_TOLERANCE = 4.0;

// A control grant for a mob already simulated here trails the previous controller's relayed
// position: the server keeps a whole-pixel copy offset a couple of pixels above the feet and
// may hold a sample a relay interval old, while our sprite can still be easing toward the
// last relay. Within this range the grant keeps the body where it is drawn, so a hit that
// just triggered the handoff does not snap the sprite to a stale pose and hop on a slope.
constexpr double ADOPT_KEEP_POSITION_RANGE = 40.0;

// A ground surface found within tolerance of the given point: which foothold it is and where
// that foothold's surface sits at the point's x.
struct GroundSeat {
    uint16_t fhid = 0;
    double ground = 0.0;

    bool valid() const { return fhid != 0; }
};

GroundSeat find_ground_seat(const FootholdTree &fht, double x, double y, double tolerance) {
    GroundSeat seat;
    const uint16_t fhid = fht.get_fhid_below(x, y - tolerance);

    if (!fhid) {
        return seat;
    }

    const Foothold &fh = fht.get_foothold(fhid);

    if (!fh.id() || fh.is_wall()) {
        return seat;
    }

    const double ground = fh.ground_below(x);

    if (ground < y - tolerance || ground > y + tolerance) {
        return seat;
    }

    seat.fhid = fhid;
    seat.ground = ground;
    return seat;
}

// Whether both footholds belong to the same continuous walkable floor stretch (linked across
// slopes and flats, but not across a step, ledge or separate platform).
bool same_floor_stretch(const FootholdTree &fht, uint16_t left, uint16_t right) {
    if (!left || !right) {
        return false;
    }

    if (left == right) {
        return true;
    }

    const FootholdTree::FloorShelf a = fht.get_floor_shelf(left);
    const FootholdTree::FloorShelf b = fht.get_floor_shelf(right);

    return a.valid && b.valid && a.left == b.left && a.right == b.right;
}

// Snap a just-placed body onto the foothold around its feet instead of letting a rounding-sized
// mismatch drop it through the surface. A body further than the tolerance from any ground stays
// where it is and falls normally. Returns true when it seated.
bool seat_on_foothold(PhysicsObject &phobj) {
    const FootholdTree &fht = Stage::get().get_physics().get_fht();
    const GroundSeat seat = find_ground_seat(fht, phobj.crnt_x(), phobj.crnt_y(),
                                             GROUND_SEAT_TOLERANCE);

    if (!seat.valid()) {
        return false;
    }

    phobj.y.shift_to(seat.ground);
    phobj.normalize();
    phobj.fhid = seat.fhid;
    phobj.onground = true;

    return true;
}

// Whether two canvas nodes share the same pixels, frame size and transparency. Used to recognise
// archives that copied a pose from one action into another instead of drawing it twice.
bool same_canvas(const img::node &left_node, const img::node &right_node) {
    if (left_node.data_type() != img::node::type::bitmap
        || right_node.data_type() != img::node::type::bitmap) {
        return false;
    }

    img::bitmap left = left_node.get_bitmap();
    img::bitmap right = right_node.get_bitmap();

    if (!left || !right || left.width() != right.width()
        || left.height() != right.height()) {
        return false;
    }

    std::vector<uint8_t> left_pixels(left.length());
    std::vector<uint8_t> right_pixels(right.length());

    if (left.decode_into(left_pixels.data(), left_pixels.size())
            != left_pixels.size()
        || right.decode_into(right_pixels.data(), right_pixels.size())
               != right_pixels.size()) {
        return false;
    }

    return left_pixels == right_pixels;
}

// True when stepping off the floor at (edge_x, edge_y) would drop more than a mob may hop down,
// including when there is no surface below to land on at all.
bool drop_exceeds_limit(const FootholdTree &fht, double edge_x, double edge_y) {
    const uint16_t below = fht.get_fhid_below(edge_x, edge_y + 1.0);
    if (!below) {
        return true;
    }

    const Foothold &fh = fht.get_foothold(below);
    if (!fh.id() || fh.is_wall()) {
        return true;
    }

    return fh.ground_below(edge_x) - edge_y > Constants::MOB_MAX_DROP_HEIGHT;
}
}  // namespace

Mob::Mob(int32_t oi,
         int32_t mid,
         int8_t mode,
         int8_t st,
         uint16_t fh,
         bool newspawn,
         int8_t tm,
         Point<int16_t> position) :
    MapObject(oi) {
    std::string strid = string_format::extend_id(mid, 7);
    img::node src = img::wz::mob[strid + ".img"];

    img::node info = src["info"];

    // A linked mob wears another archive's frames but keeps its own stats, name and sound.
    img::node art = src;
    std::string linkid = info["link"];
    if (!linkid.empty()) {
        img::node link_src = img::wz::mob[linkid + ".img"];
        if (link_src) {
            art = link_src;
        }
    }

    level_ = info["level"];
    watk_ = info["PADamage"];
    matk_ = info["MADamage"];
    wdef_ = info["PDDamage"];
    mdef_ = info["MDDamage"];
    accuracy_ = info["acc"];
    avoid_ = info["eva"];
    knockback_ = info["pushed"];
    speed_ = info["speed"];
    fly_speed_ = info["flySpeed"];
    touch_damage_ = info["bodyAttack"].get_bool();
    undead_ = info["undead"].get_bool();
    is_boss_ = info["boss"].get_bool();
    no_flip_ = info["noFlip"].get_bool();
    not_attack_ = info["notAttack"].get_bool();
    first_attack_ = info["firstAttack"].get_integer(0) != 0;

    const img::node revive_node = info["revive"];
    for (size_t i = 0; i < revive_node.size(); i++) {
        const int32_t revive_id =
            static_cast<int32_t>(revive_node[i].get_integer(0));
        if (revive_id > 0) {
            revives_.push_back(revive_id);
        }
    }
    max_mp_ = static_cast<int32_t>(info["maxMP"].get_integer(0));
    mp_ = max_mp_;
    max_hp_ = static_cast<int32_t>(info["maxHP"].get_integer(0));
    hp_ = max_hp_;
    can_jump_ = art["jump"].size() > 0;
    can_fly_ = art["fly"].size() > 0;
    can_hit_ = art["hit1"].size() > 0;
    can_move_ = art["move"].size() > 0 || can_fly_;

    if (can_fly_) {
        animations_[Stance::STAND] = art["fly"];
        animations_[Stance::MOVE] = art["fly"];
    } else {
        animations_[Stance::STAND] = art["stand"];
        animations_[Stance::MOVE] = art["move"];
    }

    animations_[Stance::JUMP] = art["jump"];
    animations_[Stance::HIT] = art["hit1"];
    animations_[Stance::DIE] = art["die1"];

    // Many mobs (369 of the 1,258 in the archive) carry a pixel copy of their first flinch
    // frame as the first death frame, so a client that cuts straight from hit1 to die1 never
    // sees the sprite change. This client plays the flinch out first, so remember the copy and
    // skip it there.
    die_starts_with_hit_ = same_canvas(art["hit1"]["0"], art["die1"]["0"]);

    name_ = std::string(img::wz::string["Mob.img"][std::to_string(mid)]["name"]);
#ifdef MS_DEBUG
    name_ += " [" + std::to_string(mid) + "]";
#endif

    img::node sndsrc = img::wz::sound["Mob.img"][strid];

    hit_sound_ = sndsrc["Damage"];
    die_sound_ = sndsrc["Die"];

    for (size_t i = 0; i < info["skill"].size(); i++) {
        img::node skill_node = info["skill"][i];
        const int32_t skill_id =
            static_cast<int32_t>(skill_node["skill"].get_integer(0));
        int32_t level =
            static_cast<int32_t>(skill_node["level"].get_integer(1));
        int32_t action = static_cast<int32_t>(
            skill_node["action"].get_integer(static_cast<int64_t>(i) + 1));
        const int32_t effect_after =
            static_cast<int32_t>(skill_node["effectAfter"].get_integer(0));
        if (skill_id <= 0) {
            continue;
        }
        if (level <= 0) {
            level = 1;
        }
        if (action <= 0) {
            action = static_cast<int32_t>(i) + 1;
        }

        skill_entries_.push_back({ skill_id, level, action, effect_after });

        const int64_t key =
            (static_cast<int64_t>(skill_id) << 16) | (level & 0xFFFF);
        skill_actions_[key] = action;

        img::node animation = art["skill" + std::to_string(action)];
        if (animation) {
            skill_stands_.emplace(key, Animation(animation));
        }
    }

    for (size_t i = 1; art["attack" + std::to_string(i)].size() > 0; i++) {
        img::node animation = art["attack" + std::to_string(i)];
        if (animation) {
            attack_stands_.insert(
                { static_cast<int32_t>(i), Animation(animation) });
        }
    }

    // init or risk crash
    animations_[Stance::SKILL] = animations_[Stance::STAND];

    // A mob stat used to be read as a push in pixels per tick squared, which the client's own ground
    // damping - 0.4 over 3 taken off an object every tick - turned into a held speed seven and a
    // half times as large, and its flight damping - 0.05 - into one a hundred times as large. Those
    // products are the speeds the stats were always worth, and they are what the archive's damping
    // and the archive's own speed caps are asked to hold now.
    speed_ = (speed_ + 100) * Constants::MOB_WALK_SPEED_PER_POINT;
    fly_speed_ = (fly_speed_ + 100) * Constants::MOB_FLY_SPEED_PER_POINT;

    if (can_fly_) {
        phobj_.type = PhysicsObject::Type::FLYING;
    }

    id_ = mid;
    team_ = tm;
    set_position(position);
    set_control(mode);
    phobj_.fhid = can_fly_ ? 0 : fh;

    if (can_fly_) {
        phobj_.onground = false;
    } else {
        seat_on_foothold(phobj_);
    }

    remote_x_ = phobj_.crnt_x();
    remote_y_ = phobj_.crnt_y();

    // The one thing that holds a walking mob to the foothold under it. Left unarmed it walks over
    // the end and is handed to whatever is below. A mob with a jump animation can still leave by
    // hopping: once it is airborne there is no foothold under it to clamp it to. A flyer has no
    // foothold to be held to at all.
    if (!can_fly_) {
        phobj_.set_flag(PhysicsObject::Flag::TURN_AT_EDGES);
    }

    hp_percent_ = 0;
    has_hp_percent_ = false;
    dying_ = false;
    dead_ = false;
    fading_ = false;
    death_pending_ = false;
    death_falling_ = false;
    death_fall_time_ = 0;
    death_hold_ = false;
    death_hold_time_ = 0;
    hit_played_ = false;
    death_wait_ = 0;
    pending_hit_ = 0;
    pending_hit_stale_ = 0;
    set_stance(st);
    fly_direction_ = STRAIGHT;
    counter_ = 0;
    sync_counter_ = 0;

    name_label_ = Text(Text::Font::A13M,
                       Text::Alignment::CENTER,
                       Color::Name::WHITE,
                       Text::Background::NAMETAG,
                       name_);

    level_label_ = Text(Text::Font::A11M,
                        Text::Alignment::CENTER,
                        Color::Name::WHITE,
                        Text::Background::NAMETAG,
                        "Lv." + std::to_string(level_));

    if (newspawn) {
        fade_in_ = true;
        opacity_.set(0.0f);
    } else {
        fade_in_ = false;
        opacity_.set(1.0f);
    }

    if (control_ && stance_ == Stance::STAND) {
        next_move();
    }
}

void Mob::set_stance(uint8_t stancebyte) {
    flip_ = (stancebyte % 2) == 0;

    if (!flip_) {
        stancebyte -= 1;
    }

    if (stancebyte < Stance::MOVE) {
        stancebyte = Stance::MOVE;
    }

    set_stance(static_cast<Stance>(stancebyte));
}

void Mob::set_stance(Stance newstance) {
    if (stance_ != newstance) {
        stance_ = newstance;

        animations_.at(stance_).reset();
    }
}

int8_t Mob::update(const Physics &physics) {
    if (!active_) {
        return phobj_.fhlayer;
    }

    dot_numbers_.remove_if(
        [](DamageNumber &number) { return number.update(); });

    // A DIE pose with a single frame (for example 9300158's die1, which is a copy of hit1) is
    // static and never reports ended on its own, so the mob would sit in its death pose forever
    // with its buff icon still drawn above it. Let the death pose finish on its frame delay.
    bool aniend =
        animations_.at(stance_).update(Constants::TIMESTEP, stance_ == Stance::DIE);

    if (active_action_ != ActiveAction::NONE) {
        update_active_action(aniend);
        if (active_action_ != ActiveAction::NONE && aniend
            && stance_ == Stance::SKILL) {
            animations_.at(stance_).hold_last_frame();
        }
    } else if (aniend && stance_ == Stance::SKILL) {
        set_stance(Stance::STAND);
    }

    update_pending_use_effects();

    for (auto it = attack_cooldowns_.begin(); it != attack_cooldowns_.end();) {
        it->second -= Constants::TIMESTEP;
        if (it->second <= 0) {
            it = attack_cooldowns_.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = skill_cooldowns_.begin(); it != skill_cooldowns_.end();) {
        it->second -= Constants::TIMESTEP;
        if (it->second <= 0) {
            it = skill_cooldowns_.erase(it);
        } else {
            ++it;
        }
    }
    if (auto_aggro_retry_ > 0) {
        auto_aggro_retry_ -= Constants::TIMESTEP;
        if (auto_aggro_retry_ < 0) {
            auto_aggro_retry_ = 0;
        }
    }
    if (active_recovery_ms_ > 0) {
        active_recovery_ms_ -= Constants::TIMESTEP;
        if (active_recovery_ms_ < 0) {
            active_recovery_ms_ = 0;
        }
    }

    if (aggro_pending_) {
        aggro_pending_wait_ -= Constants::TIMESTEP;

        if (aggro_pending_wait_ <= 0) {
            reveal_aggro();
        }
    }

    // The DIE animation plays during the fall too. Its end does not remove the sprite until the
    // mob has actually landed, otherwise a long knockback arc would erase it in mid-air.
    if (aniend && stance_ == Stance::DIE && !death_falling_ && !death_hold_) {
        if (revives_.empty()) {
            dead_ = true;
        } else {
            // The last death frame is the revived mob's standing pose. Hold it until the revive
            // spawn replaces this mob, so the hand-off happens without a gap, overlap or fade.
            death_hold_ = true;
            death_hold_time_ = 0;
            animations_.at(Stance::DIE).hold_last_frame();
        }
    }

    if (death_hold_) {
        death_hold_time_ += Constants::TIMESTEP;

        if (death_hold_time_ >= DEATH_REVIVE_HOLD_MS) {
            dead_ = true;
        }
    }

    if (pending_hit_ > 0) {
        pending_hit_ -= Constants::TIMESTEP;

        if (pending_hit_ < 0) {
            pending_hit_ = 0;
        }
    }

    if (knockback_remaining_ > 0) {
        knockback_remaining_ -= Constants::TIMESTEP;

        if (knockback_remaining_ < 0) {
            knockback_remaining_ = 0;
        }
    }

    if (death_pending_) {
        if (!pending_hits_.empty()) {
            // An old HIT may finish while another arrow is queued or flying. Neither its
            // animation end nor the flinch timeout may start DIE before those hits settle.
            death_wait_ = 0;

            // A token whose effect was dropped has no arrival to retire it. Once the wait
            // estimate is long past and nothing has extended it, stop waiting so the death
            // animation can finish instead of leaving the sprite standing on the map.
            if (pending_hit_ > 0) {
                pending_hit_stale_ = 0;
            } else if ((pending_hit_stale_ += Constants::TIMESTEP)
                       >= PENDING_HIT_STALE_MS) {
                pending_hits_.clear();
                pending_hit_ = 0;
                apply_death();
            }
        } else {
            pending_hit_stale_ = 0;

            if (stance_ == Stance::HIT) {
                if (aniend || (death_wait_ += Constants::TIMESTEP)
                    >= Constants::HIT_DEATH_WAIT) {
                    apply_death();
                }
            } else if (hit_played_ || !can_hit_) {
                apply_death();
            } else {
                // No local attack is available to supply the final flinch.
                set_stance(Stance::HIT);
                if (sound_volume_ > 0.0f) {
                    hit_sound_.play(sound_volume_);
                }
                hit_played_ = true;
                play_die_sound();
            }
        }
    }

    if (death_falling_) {
        death_fall_time_ += Constants::TIMESTEP;

        if (death_fall_time_ >= DEATH_FALL_TIMEOUT_MS) {
            death_falling_ = false;
            death_fall_time_ = 0;
        }
    }

    if (fading_) {
        opacity_ -= FADE_STEP;

        if (opacity_.last() < FADE_STEP) {
            opacity_.set(0.0f);
            fading_ = false;
            dead_ = true;
        }
    } else if (fade_in_) {
        opacity_ += FADE_STEP;

        if (opacity_.last() > 1.0f - FADE_STEP) {
            opacity_.set(1.0f);
            fade_in_ = false;
        }
    }

    if (dead_) {
        // The body is gone, but one-shot overlays run on their own clock. A mob
        // whose DIE animation is short (for example the blue snail's 660ms die1)
        // would otherwise cut off a 1300ms skill hit effect halfway through, so
        // the same hit/0 looks much faster on it than on mobs that survive or
        // take longer to die. Keep the overlays advancing and drawn until they
        // finish, then retire the object. Dying mobs are already excluded from
        // targeting, damage and touch collision by is_alive()/can_receive_hit().
        effects_.update();

        if (effects_.empty()) {
            deactivate();

            return -1;
        }

        return phobj_.fhlayer;
    }

    effects_.update();
    stun_effects_.update();
    speed_effects_.update();
    show_hp_.update();

    if (buff_active_) {
        buff_remaining_ -= Constants::TIMESTEP;
        if (buff_remaining_ <= 0) {
            buff_active_ = false;
        } else {
            buff_sprite_.update();
        }
    }

    // Advance the stun clock alongside the WZ ring overlay. Both stop as soon as the status is
    // over so the effect and the movement lock never disagree about whether the mob is stunned.
    // A stun waiting for its explosion still counts down (the server's clock has already started),
    // but nothing is drawn and no movement is held until reveal_stun() releases it.
    if (stun_remaining_ > 0) {
        stun_remaining_ -= Constants::TIMESTEP;

        if (stun_visual_pending_) {
            stun_visual_wait_ -= Constants::TIMESTEP;

            if (stun_visual_wait_ <= 0) {
                reveal_stun();
            }
        } else {
            // Hold the idle pose too. Zeroing the forces stops the mob walking, but leaving it in
            // a MOVE/JUMP stance would play a walk cycle in place beneath the stun ring. A frozen
            // mob keeps its flinch pose instead. A push (忍者冲击) still slides it, so leave the
            // HIT pose alone until the slide finishes.
            if (phobj_.onground && !dying_ && !dead_ && !is_frozen() && !pushing_
                && stance_ != Stance::STAND) {
                set_stance(Stance::STAND);
            }
        }

        if (stun_remaining_ <= 0) {
            cancel_stun();
        }
    }

    if (freeze_pending_) {
        // The server's cancel owns the real end of the status; only the visible lock waits for
        // the local damage number, so the clock starts then. If that blow never lands here
        // (dropped effect, target retired), start anyway after the bound.
        freeze_pending_wait_ -= Constants::TIMESTEP;

        if (freeze_pending_wait_ <= 0) {
            reveal_freeze();
        }
    } else if (freeze_remaining_ > 0) {
        freeze_remaining_ -= Constants::TIMESTEP;

        if (!dying_ && !dead_ && can_hit_ && stance_ != Stance::HIT) {
            // The flinch pose is the frozen pose. Nothing else may drive the stance while the
            // mob is held, and a mob caught walking must be put back into it if it landed.
            set_stance(Stance::HIT);
        }

        if (freeze_remaining_ <= 0) {
            cancel_freeze();
        }
    }

    // A status packet can beat the local blow to the client. Hold the bubbles and the drain
    // until that blow's hit animation lands, then start both on the same frame. The clock is
    // held too, so the visible duration does not lose the wait.
    if (poison_pending_) {
        poison_pending_wait_ -= Constants::TIMESTEP;

        if (poison_pending_wait_ <= 0) {
            finish_poison_pending();
        }
    } else if (poison_remaining_ > 0) {
        // Poison: keep the bubbles looping and show one damage number per second. The server
        // settles the mob's real HP silently (poison DOT is client-displayed in this client),
        // so this tick is the only visible blood loss.
        poison_remaining_ -= Constants::TIMESTEP;
        poison_effects_.update();

        poison_tick_ -= Constants::TIMESTEP;
        if (poison_tick_ <= 0) {
            poison_tick_ = 1000;

            if (poison_damage_ > 0) {
                // The server settles this tick silently; mirror it so the HP estimate
                // used by 暗影之网's damage share stays close to the real value.
                if (hp_ > 0) {
                    hp_ = std::max<int32_t>(1, hp_ - poison_damage_);
                }

                const Point<int16_t> head = get_head_position(get_position());
                dot_numbers_.emplace_back(DamageNumber::Type::NORMAL,
                                          poison_damage_,
                                          head.y(),
                                          head.x());
            }
        }

        if (poison_remaining_ <= 0) {
            cancel_poison();
        }
    }

    // The speed status runs on the same client-side clock as the other mirrored statuses. It
    // only changes the movement drive; the server still owns the authoritative end of the status.
    if (speed_change_remaining_ > 0) {
        speed_change_remaining_ -= Constants::TIMESTEP;

        if (speed_change_remaining_ <= 0) {
            cancel_speed_change();
        }
    }

    // Showdown runs on the same client-side clock as the other mirrored statuses; only the
    // over-head marker and its loop are driven here. A marker waiting for its local blow
    // holds the clock, exactly like a pending freeze.
    if (showdown_pending_) {
        showdown_pending_wait_ -= Constants::TIMESTEP;

        if (showdown_pending_wait_ <= 0) {
            reveal_showdown();
        }
    } else if (showdown_remaining_ > 0) {
        showdown_remaining_ -= Constants::TIMESTEP;
        showdown_effects_.update();

        if (showdown_remaining_ <= 0) {
            cancel_showdown();
        }
    }

    // 封印术 mirrors the server's status clock like showdown. While live the seal mark loops
    // above the head and the mob cannot start its own skills.
    if (seal_remaining_ > 0) {
        seal_remaining_ -= Constants::TIMESTEP;
        seal_effects_.update();

        if (seal_remaining_ <= 0) {
            cancel_seal();
        }
    }

    // 防御崩坏's skill-seal mirrors the server's status clock. The burst is a one-shot in
    // effects_; only the skill block is clocked here.
    if (seal_skill_remaining_ > 0) {
        seal_skill_remaining_ -= Constants::TIMESTEP;

        if (seal_skill_remaining_ <= 0) {
            cancel_seal_skill();
        }
    }

    // 暗影之网 mirrors the server's status clock like showdown. A web waiting for its local
    // blow holds its clock until that damage number reveals it; while live the mob is rooted
    // in its idle pose under the web loop.
    if (shadow_web_pending_) {
        shadow_web_pending_wait_ -= Constants::TIMESTEP;

        if (shadow_web_pending_wait_ <= 0) {
            reveal_shadow_web();
        }
    } else if (shadow_web_remaining_ > 0) {
        shadow_web_remaining_ -= Constants::TIMESTEP;
        shadow_web_effects_.update();

        if (phobj_.onground && !dying_ && !dead_ && !is_frozen()
            && stance_ != Stance::STAND) {
            set_stance(Stance::STAND);
        }

        if (shadow_web_remaining_ <= 0) {
            cancel_shadow_web();
        }
    }

    // The fire skills' burn uses the poison status only as its clock. The tint waits like the
    // freeze for the local blow that shows the hit animation, then ramps in and eases out.
    if (burn_pending_) {
        burn_pending_wait_ -= Constants::TIMESTEP;

        if (burn_pending_wait_ <= 0) {
            reveal_burn();
        }
    }

    if (is_burning()) {
        if (burn_tint_ < 1.0f) {
            burn_tint_ += Constants::TIMESTEP / Constants::MOB_BURN_FADE_MS;

            if (burn_tint_ > 1.0f) {
                burn_tint_ = 1.0f;
            }
        }
    } else if (burn_tint_ > 0.0f) {
        burn_tint_ -= Constants::TIMESTEP / Constants::MOB_BURN_FADE_MS;

        if (burn_tint_ < 0.0f) {
            burn_tint_ = 0.0f;
        }
    }

    // Hold the tint while iced, then ease it off over the fade window so the thaw reads as the
    // ice melting instead of switching colors in one frame.
    if (is_frozen()) {
        freeze_tint_ = 1.0f;
    } else if (freeze_tint_ > 0.0f) {
        freeze_tint_ -= Constants::TIMESTEP / Constants::MOB_FREEZE_FADE_MS;

        if (freeze_tint_ < 0.0f) {
            freeze_tint_ = 0.0f;
        }
    }

    // A ground mob killed in mid-air is still carried by gravity to its foothold while the DIE
    // pose plays; no stance drive, wander roll or movement packet runs during that fall, and the
    // sprite is only allowed to disappear once it has landed. While the kill is still waiting for
    // its local blow the mob moves normally, so only the post-death fall is handled here.
    const bool falling_to_death = dying_ && !phobj_.onground && !can_fly_
                                  && death_falling_
                                  && phobj_.is_flag_not_set(
                                      PhysicsObject::Flag::NO_GRAVITY);

    if (falling_to_death) {
        phobj_.hforce = 0.0;
        phobj_.vforce = 0.0;
        physics.move_object(phobj_);

        if (phobj_.onground) {
            // Touchdown: let the in-flight DIE animation finish from here instead of restarting it.
            death_falling_ = false;
            death_fall_time_ = 0;
        }
    } else if (!dying_ || death_pending_) {
        // The server revokes control when it settles the kill, often before the local killing
        // blow has landed. Easing toward the frozen remote target in that window pins the walk
        // pose in place, so a death still waiting for its blow keeps running its own stride.
        if (!control_ && remote_position_ && !death_pending_) {
            // The controller's relayed path is authoritative. Ease toward the latest reported
            // position: a hard set makes every correction (handoff, range re-entry, skill move)
            // read as a teleport, while the local wander would integrate the same mob twice.
            const double alpha =
                1.0 - std::exp(-Constants::TIMESTEP / (1000.0 * Constants::MOB_REMOTE_TAU));
            double x = phobj_.crnt_x() + (remote_x_ - phobj_.crnt_x()) * alpha;
            double y = phobj_.crnt_y() + (remote_y_ - phobj_.crnt_y()) * alpha;

            if (std::fabs(x - remote_x_) < 0.5) {
                x = remote_x_;
            }

            if (std::fabs(y - remote_y_) < 0.5) {
                y = remote_y_;
            }

            const double fromx = phobj_.crnt_x();
            const double fromy = phobj_.crnt_y();
            bool grounded = false;
            uint16_t landed_fhid = 0;

            if (!can_fly_ && phobj_.is_ground_type() && (x != fromx || y != fromy)) {
                const FootholdTree &fht = physics.get_fht();
                double crossx = 0.0;
                double crossy = 0.0;
                uint16_t crossfhid = 0;

                // Never ease straight through a platform: a smoothed step across a ramp corner
                // or off a ledge that dips under the surface is stopped on that surface, and a
                // fall lands on the first platform it reaches from above like the controller's
                // own physics does.
                if (fht.swept_landing(fromx, fromy, x, y, phobj_, crossx, crossy,
                                      crossfhid)) {
                    x = crossx;
                    y = crossy;
                    grounded = true;
                    landed_fhid = crossfhid;
                }

                // While the target is standing on the same floor stretch, follow that surface
                // exactly instead of trusting the per-axis lerp, which drifts off ramps and
                // cuts corners whenever the target changes slope.
                const GroundSeat target = find_ground_seat(fht, remote_x_, remote_y_,
                                                          GROUND_SEAT_TOLERANCE);
                const GroundSeat here = find_ground_seat(fht, x, y,
                                                         GROUND_SEAT_TOLERANCE);

                if (target.valid() && here.valid()
                    && same_floor_stretch(fht, target.fhid, here.fhid)) {
                    y = here.ground;
                    grounded = true;
                    landed_fhid = here.fhid;
                }
            }

            phobj_.x = x;
            phobj_.y = y;
            phobj_.hspeed = 0.0;
            phobj_.vspeed = 0.0;
            phobj_.hforce = 0.0;
            phobj_.vforce = 0.0;
            phobj_.normalize();

            if (grounded) {
                phobj_.fhid = landed_fhid;
                phobj_.onground = true;
            } else {
                physics.get_fht().update_fh(phobj_);
            }
        } else {
        if (edge_side_ != 0) {
            // Held at an edge. Keep the wall check armed without turning a second time; the hold
            // is released below only after the body has genuinely retreated inside the margin.
            phobj_.set_flag(PhysicsObject::Flag::TURN_AT_EDGES);
        } else if (!can_fly_ && !is_frozen() && !is_webbed()
                   && phobj_.is_flag_not_set(
                       PhysicsObject::Flag::TURN_AT_EDGES)) {
            // The physics layer stopped this mob at the real end of its foothold. Turn once here
            // and re-arm the wall check. The margin clamp below owns its own one-shot turn.
            flip_ = !flip_;
            phobj_.set_flag(PhysicsObject::Flag::TURN_AT_EDGES);

            if (stance_ == Stance::HIT && !is_frozen() && !is_webbed()) {
                set_stance(Stance::STAND);
            }
        }

        // A stunned mob keeps whatever knockback arc it had when the status landed, but once it
        // touches ground it is held there for the duration: no walk drive, no hop, no wander roll.
        // The position stays authoritative with the server, so this is purely the local motion.
        // A frozen mob is held the same way even in the air, except that gravity is left alone so
        // a ground mob caught mid-air falls straight down instead of hanging where it was hit.
        // A webbed mob is rooted too; a ground mob caught mid-air still drops to the floor first,
        // and a flyer is held where it hovers.
        // A push-in-progress (忍者冲击's knockback slide) overrides the stun hold so the victim
        // still travels to its push target; once the slide ends the stun holds it in place.
        const bool held_by_stun = is_stunned() && phobj_.onground && !pushing_;
        const bool held_by_freeze = is_frozen();
        const bool held_by_web = is_webbed();

        if (held_by_stun || held_by_freeze || held_by_web) {
            phobj_.hforce = 0.0;
            phobj_.hspeed = 0.0;

            if (phobj_.onground || held_by_freeze || (held_by_web && can_fly_)) {
                phobj_.vforce = 0.0;
            }
        }

        // Where an angry mob goes is decided at the roll point in next_move, not here: re-deriving
        // the facing every update is what made it glue itself to the player and walk him down, and
        // the wander's own cadence is what gives the chase back up.
        if (!held_by_stun && !held_by_freeze && !held_by_web) switch (stance_) {
            case Stance::MOVE:
                if (can_fly_) {
                    const double drive =
                        PhysicsParams::fly_damping() * current_fly_speed();

                    phobj_.hforce = flip_ ? drive : -drive;

                    switch (fly_direction_) {
                        case FlyDirection::UPWARDS:
                            phobj_.vforce = -drive;
                            break;
                        case FlyDirection::DOWNWARDS:
                            phobj_.vforce = drive;
                            break;
                    }
                } else {
                    const double drive =
                        PhysicsParams::ground_drive(current_walk_speed());

                    phobj_.hforce = flip_ ? drive : -drive;
                }

                break;
            case Stance::HIT:
                if (pushing_) {
                    // Slide toward the push target; Dragon Pulse moves at the arrow's own
                    // speed and 突进 at its dash speed. Close the last pixels at the distance
                    // still left instead of overshooting.
                    const double dx =
                        static_cast<double>(push_target_x_) - phobj_.crnt_x();
                    const double remaining = std::fabs(dx);

                    if (remaining > Constants::MOB_PUSH_ARRIVE) {
                        const double speed = push_speed_ > 0.0
                            ? push_speed_ : Constants::MOB_PUSH_SPEED;
                        const double step =
                            std::min(speed, remaining / Constants::TICK_SECONDS);
                        phobj_.hspeed = (dx > 0.0 ? 1.0 : -1.0) * step;
                    } else {
                        phobj_.hspeed = 0.0;
                    }
                    phobj_.hforce = 0.0;
                } else if (can_move_) {
                    // Held for as long as the flinch plays, so what carries over from the old
                    // timestep is the acceleration it amounted to. How far the mob slides is then
                    // the flinch's business. Later lines of the same multi-hit attack keep the
                    // flinch but let this drive run out, so the mob does not slide farther with
                    // every line.
                    if (knockback_remaining_ > 0) {
                        if (knockback_slide_ != 0.0) {
                            phobj_.hspeed = knockback_slide_;
                            phobj_.hforce = 0.0;
                        } else {
                            const double kbaccel =
                                phobj_.onground ? Constants::MOB_KNOCKBACK_ACCEL
                                                : Constants::MOB_KNOCKBACK_ACCEL_AIR;
                            phobj_.hforce = flip_ ? -kbaccel : kbaccel;
                        }
                    } else {
                        if (knockback_slide_ != 0.0) {
                            phobj_.hspeed = 0.0;
                            knockback_slide_ = 0.0;
                        }
                        phobj_.hforce = 0.0;
                    }

                    // The platform lookup follows the chain of footholds off the end of a
                    // platform, so a mob shoved as far as the edge of the one it stands on has to
                    // be stopped there rather than knocked off it.
                    if (phobj_.onground && phobj_.fhid) {
                        const Physics::Platform platform =
                            physics.get_platform(phobj_.fhid);
                        const double projected =
                            phobj_.crnt_x() + phobj_.hstep() + phobj_.hpush();
                        const double edgeleft =
                            platform.left + Constants::PLATFORM_EDGE_MARGIN;
                        const double edgeright =
                            platform.right - Constants::PLATFORM_EDGE_MARGIN;

                        if (projected > edgeright || projected < edgeleft) {
                            phobj_.hforce = 0.0;
                            phobj_.hspeed = 0.0;
                        }
                    }
                }

                break;
            case Stance::JUMP:
                // Delivered once, because a force is only heard by the integrator while the mob is
                // still on the ground and it leaves the ground on the tick it is given this: a force
                // lasts for one tick, so the speed the hop starts with over that tick is what is
                // asked for.
                phobj_.vforce = -Constants::MOB_HOP_SPEED / Constants::TICK_SECONDS;
                break;
            case Stance::SKILL:
                phobj_.hforce = 0.0;
                if (can_fly_) {
                    phobj_.vforce = 0.0;
                } else if (phobj_.onground) {
                    phobj_.hspeed = 0.0;
                }
                break;
        }

        // A mob that is held to its platform stays on it. Off the end of one the foothold lookup
        // hands the mob to whatever is below, so without this a slow walk to the edge becomes a drop
        // it cannot climb back out of. Only a mob that can neither jump nor fly is held: a jumper
        // can leave its platform with a hop and hop back, a flyer is never on a foothold to begin
        // with. Which of the two it is comes from the mob's own animations, not from the player's
        // position; walls stop either kind regardless.
        const bool held_to_platform = !can_fly_ && !can_jump_
            && phobj_.onground && phobj_.fhid;
        // A ground mob's shelf edge is also a wall when the next surface below it is further down
        // than a hop can cover (or there is none): without that, a wanderer drifting over the edge
        // drops from any height onto whatever platform lies far below. A short drop stays allowed
        // so low ledges can still be stepped off. Jumpers are left out: a hop is how a jumping mob
        // leaves its platform, so the guard drops on the take-off tick and never follows the
        // flight (nor a knockback, which is meant to put the mob wherever the blow sends it).
        const bool jumping = can_jump_ && stance_ == Stance::JUMP;
        const bool drop_guarded = !can_fly_ && phobj_.fhid && phobj_.is_ground_type()
            && phobj_.onground && !jumping;

        if (held_to_platform || drop_guarded) {
            double bound_left = -std::numeric_limits<double>::infinity();
            double bound_right = std::numeric_limits<double>::infinity();

            if (held_to_platform) {
                const Physics::Platform platform = physics.get_platform(phobj_.fhid);
                bound_left = platform.left;
                bound_right = platform.right;
            }

            if (drop_guarded) {
                const FootholdTree &fht = physics.get_fht();
                const FootholdTree::FloorShelf shelf = fht.get_floor_shelf(phobj_.fhid);
                const double x = phobj_.crnt_x();

                if (shelf.valid && x >= shelf.left && x <= shelf.right) {
                    if (drop_exceeds_limit(fht, shelf.left, shelf.left_y)) {
                        bound_left = std::max(bound_left, static_cast<double>(shelf.left));
                    }

                    if (drop_exceeds_limit(fht, shelf.right, shelf.right_y)) {
                        bound_right = std::min(bound_right, static_cast<double>(shelf.right));
                    }
                }
            }

            const double edgeleft = bound_left + Constants::PLATFORM_EDGE_MARGIN;
            const double edgeright = bound_right - Constants::PLATFORM_EDGE_MARGIN;
            const double x = phobj_.crnt_x();

            // Held to the stretch only while standing on it, so a mob that has come off somewhere
            // else keeps walking instead of freezing where the two margins cross over.
            if (edgeleft >= edgeright || x < bound_left || x > bound_right) {
                edge_side_ = 0;
            } else {
                // A hold ends only once the body has retreated a full margin back inside the
                // platform. Testing the projected position here would release the hold on the
                // very tick the turn sends the mob inward, re-arming the same edge every beat -
                // which is exactly what jitters a mob on a short steep end foothold.
                const double release_right =
                    std::max(edgeleft, edgeright - Constants::PLATFORM_EDGE_MARGIN);
                const double release_left =
                    std::min(edgeright, edgeleft + Constants::PLATFORM_EDGE_MARGIN);

                if (edge_side_ > 0 && x <= release_right) {
                    edge_side_ = 0;
                } else if (edge_side_ < 0 && x >= release_left) {
                    edge_side_ = 0;
                }

                const double projected =
                    x + phobj_.hstep() + phobj_.hpush();
                const bool past_right = projected > edgeright;
                const bool past_left = projected < edgeleft;

                if (past_right || past_left) {
                    // Stop only motion that is still aiming past the edge. Clearing the drive
                    // after the turn as well would pin a slow mob to a sloped end foothold it
                    // has no chance to walk back up. The wall flag still stops a real wall.
                    const double outward = past_right ? 1.0 : -1.0;
                    // Momentum and steering are read separately: an inward-facing turn must not
                    // hide the outward speed the body still carries toward the edge.
                    const bool driving_out = phobj_.hforce * outward > 0.0
                        || phobj_.hspeed * outward > 0.0;

                    if (driving_out) {
                        phobj_.hforce = 0.0;
                        phobj_.hspeed = 0.0;
                    }

                    // A frozen or webbed mob is held where it was caught; defer the turn until
                    // the status ends, as the physics-driven edge flip already does.
                    if (edge_side_ == 0 && !is_frozen() && !is_webbed()) {
                        edge_side_ = past_right ? 1 : -1;
                        // Turn once when the edge is first reached. The wall flag stays set so
                        // the physics layer still blocks a real foothold wall; the top of update()
                        // will not flip again while this hold is active.
                        flip_ = !flip_;

                        if (stance_ == Stance::HIT) {
                            set_stance(Stance::STAND);
                        }
                    }
                }
            }
        } else if (edge_side_ != 0) {
            // Airborne, flying or off the platform: an old hold has no meaning any more.
            edge_side_ = 0;
        }

        // Which side of the ground the tick began on. A mob that is jumping only ever decides what to
        // do next while it is still on the ground, and move_object samples the terrain once more for
        // every sub-step it takes, so a mob that has just left the ground reports that it is no longer
        // on it by the time the tick is over. Asking the flag afterwards leaves the jump with no tick
        // to decide on at all: the hop is delivered again the moment it touches down, which is what
        // holds it in the air, and a mob that has hopped once then hops for the rest of its life.
        const bool leftground = phobj_.onground;
        const uint16_t fhid_before_terrain = phobj_.fhid;
        const double push_before_x = pushing_ ? phobj_.crnt_x() : 0.0;

        physics.move_object(phobj_);

        // Leaving or reaching a platform, or crossing onto a different floor stretch, is where a
        // stale server position would put a handoff controller on the wrong platform. Report the
        // new authoritative spot right away instead of waiting out the sync interval.
        const bool terrain_changed =
            leftground != phobj_.onground
            || (leftground && phobj_.onground && phobj_.fhid
                && !same_floor_stretch(physics.get_fht(), fhid_before_terrain, phobj_.fhid));

        if (pushing_) {
            // Arrived at the far end, or the step was walled off (foothold edge, terrain).
            const double remaining = std::fabs(
                static_cast<double>(push_target_x_) - phobj_.crnt_x());
            const double moved = std::fabs(phobj_.crnt_x() - push_before_x);

            if (remaining <= Constants::MOB_PUSH_ARRIVE || moved < 1.0) {
                finish_push();
            }
        }

        if (control_) {
            counter_ += Constants::TIMESTEP;
            sync_counter_ += Constants::TIMESTEP;
            update_auto_aggro();

            bool next = false;
            bool started_active = false;
            if (active_action_ == ActiveAction::NONE && !is_frozen()
                && !is_stunned() && !is_webbed() && !dying_
                && try_start_active_action()) {
                started_active = true;
                counter_ = 0;
                sync_counter_ = 0;
            }

            if (!started_active && !is_frozen() && !is_webbed()
                && (!is_stunned() || !phobj_.onground)) {
                switch (stance_) {
                    // A queued line still in flight is part of the same volley: no matter how
                    // far apart two blows are timed, the mob keeps flinching until the last
                    // one has landed, then runs the usual recovery beat.
                    case Stance::HIT:
                        next = counter_ > Constants::MOB_WANDER_MS
                               && knockback_remaining_ <= 0
                               && !has_pending_hits();
                        break;
                    case Stance::JUMP: next = leftground; break;
                    case Stance::SKILL: next = false; break;
                    default:
                        // A static (single-frame) idle pose - the red snail's stand, for one - never
                        // reports aniend, so gating the roll on it freezes the mob in that pose for
                        // good. Roll on the wander timer alone when the pose has nothing to play out.
                        next = (aniend || !animations_.at(stance_).is_animated())
                               && counter_ > Constants::MOB_WANDER_MS;
                        break;
                }
            }

            if (next) {
                next_move();
                update_movement();
                counter_ = 0;
                sync_counter_ = 0;
            } else if (!started_active && active_action_ == ActiveAction::NONE
                       && (sync_counter_ >= Constants::MOB_SYNC_MS || terrain_changed)) {
                sync_counter_ = 0;
                // One snapshot per wander makes remote mobs slide between points. Stream the
                // walk; nibbles=1 marks these intermediate packets as non-skill-roll points.
                update_movement(1, 1, 0, 0, 0, 0);
            }
        }
        }
    } else {
        phobj_.normalize();
        physics.get_fht().update_fh(phobj_);
    }

    return phobj_.fhlayer;
}

void Mob::finish_push() {
    pushing_ = false;
    push_target_x_ = 0;
    push_speed_ = 0.0;
    phobj_.hspeed = 0.0;
    // Keep the flinch up for its usual short recovery after the slide ends.
    counter_ = Constants::MOB_WANDER_MS - Constants::MOB_HIT_GRACE_MS;
}

void Mob::next_move() {
    if (active_action_ != ActiveAction::NONE) {
        return;
    }

    // A frozen or webbed mob takes no new action until the status is over, even across a
    // control handoff.
    if (is_frozen() || is_webbed()) {
        return;
    }

    if (edge_side_ != 0) {
        // Keep the inward heading picked when the edge clamped this mob. A wander roll back
        // toward the edge before it has retreated into the platform would pin it there again.
        if (can_move_) {
            flip_ = edge_side_ < 0;
            set_stance(Stance::MOVE);
        }

        return;
    }

    if (can_move_) {
        // Being angry leans this decision rather than replacing it. Most rolls spend the next
        // stance closing on the player and the rest are made as if nobody had hit it at all, so a
        // chase is a run of these with the wander still in it. Once the two are touching the mob
        // stops closing, because a mob that walks into the player only gets in the way.
        const double deltax =
            Stage::get().get_player().get_position().x() - phobj_.crnt_x();

        const bool chasing = aggro_ && stance_ != Stance::SKILL
            && (deltax > Constants::MOB_CHASE_RANGE
                || deltax < -Constants::MOB_CHASE_RANGE)
            && randomizer_.below(Constants::MOB_CHASE_CHANCE);

        if (chasing) {
            set_stance(Stance::MOVE);
            flip_ = deltax > 0.0;
        } else {
            switch (stance_) {
                case Stance::HIT:
                case Stance::STAND:
                    set_stance(Stance::MOVE);
                    flip_ = randomizer_.next_bool();
                    break;
                case Stance::MOVE:
                case Stance::JUMP:
                    if (can_jump_ && phobj_.onground
                        && randomizer_.below(0.25f)) {
                        set_stance(Stance::JUMP);
                    } else {
                        switch (randomizer_.next_int(3)) {
                            case 0: set_stance(Stance::STAND); break;
                            case 1:
                                set_stance(Stance::MOVE);
                                flip_ = false;
                                break;
                            case 2:
                                set_stance(Stance::MOVE);
                                flip_ = true;
                                break;
                        }
                    }

                    break;
            }
        }

        if (stance_ == Stance::MOVE && can_fly_) {
            if (chasing) {
                fly_direction_ =
                    randomizer_.next_enum(FlyDirection::NUM_DIRECTIONS);
            } else {
                roll_fly_wander();
            }
        }
    } else {
        set_stance(Stance::STAND);
    }
}

void Mob::roll_fly_wander() {
    const FootholdTree &fht = Stage::get().get_physics().get_fht();
    const Range<int16_t> walls = fht.get_walls();
    const Range<int16_t> borders = fht.get_borders();
    const double x = phobj_.crnt_x();
    const double y = phobj_.crnt_y();
    const double margin = Constants::MOB_FLY_EDGE_MARGIN;

    if (walls.second() > walls.first()) {
        const bool near_left = x - walls.first() < margin;
        const bool near_right = walls.second() - x < margin;

        if (near_left || near_right) {
            // flip_ true flies right (+x). When both edges are within the margin on a narrow
            // map, head for whichever side of the middle the mob is on.
            flip_ = near_left && near_right ? x <= walls.center() : near_left;
        }
    }

    if (borders.second() > borders.first()) {
        const bool near_top = y - borders.first() < margin;
        const bool near_bottom = borders.second() - y < margin;

        if (near_top || near_bottom) {
            // +y is down: near the top heads DOWNWARDS, near the bottom UPWARDS.
            fly_direction_ = near_top && near_bottom
                ? (y <= borders.center() ? FlyDirection::DOWNWARDS
                                         : FlyDirection::UPWARDS)
                : (near_top ? FlyDirection::DOWNWARDS : FlyDirection::UPWARDS);

            return;
        }
    }

    fly_direction_ = randomizer_.next_enum(FlyDirection::NUM_DIRECTIONS);
}

void Mob::update_movement() {
    // A mob the server already killed keeps simulating its last steps locally, but must not
    // report movement for a monster that is gone from the server's map.
    if (!control_ || dying_) {
        return;
    }
    fn_move_mob(oid_,
                1,
                0,
                0,
                0,
                0,
                0,
                get_position(),
                Movement(phobj_, value_of(stance_, flip_)));
}

void Mob::update_movement(int16_t type,
                          int8_t nibbles,
                          int8_t action,
                          int8_t skill,
                          int8_t skill_level,
                          int16_t option) {
    if (!control_ || dying_) {
        return;
    }
    fn_move_mob(oid_,
                type,
                nibbles,
                action,
                skill,
                skill_level,
                option,
                get_position(),
                Movement(phobj_, value_of(stance_, flip_)));
}

void Mob::give_buff(const MobBuff &buff) {
    buff_sprite_ = Sprite(buff.anim, DrawArgument());
    buff_remaining_ = buff.time;
    buff_active_ = true;
}

void Mob::apply_stun(int32_t duration, bool wait_for_reveal, int32_t skillid) {
    if (duration <= 0 || !is_alive()) {
        return;
    }

    cancel_active_action();

    // A stunned victim no longer travels with the arrow. 忍者冲击 stuns while it also pushes
    // its victims away, so that skill keeps the slide the hit started.
    if (skillid != SkillId::NINJA_STORM) {
        pushing_ = false;
        push_target_x_ = 0;
        push_speed_ = 0.0;
    }

    stun_remaining_ = duration;
    stun_visual_pending_ = wait_for_reveal;
    stun_visual_wait_ = 1000;
    stun_effects_ = RecurringEffect();
    stun_has_effect_ = false;

    // The circle of stars is authored per skill as the "mob" node in Skill.wz. Play that
    // existing animation instead of composing an effect out of mob sprites.
    std::string strid = skill_lookup::string_id(skillid);
    img::node src = img::wz::skill[skill_lookup::img_name(skillid)]["skill"][strid]["mob"];
    if (src.size() > 0) {
        stun_animation_ = Animation(src);
        stun_has_effect_ = true;
    }

    if (!wait_for_reveal) {
        start_stun_effect();
    }

    // A stun applied while the mob is in the air keeps its knockback arc. The movement lock below
    // takes over the moment it lands, so the flinch still reads as a flinch.
}

void Mob::start_stun_effect() {
    stun_effects_ = RecurringEffect();
    if (!stun_has_effect_) {
        return;
    }

    stun_animation_.reset();
    stun_effects_.add(stun_animation_, DrawArgument(), 0);
}

void Mob::reveal_stun() {
    if (stun_remaining_ <= 0 || !stun_visual_pending_) {
        return;
    }

    // Start the WZ ring from its first frame on the exact frame the blast plays.
    stun_visual_pending_ = false;
    start_stun_effect();
}

void Mob::cancel_stun() {
    stun_remaining_ = 0;
    stun_visual_pending_ = false;
    stun_visual_wait_ = 0;
    stun_has_effect_ = false;
    stun_effects_ = RecurringEffect();
}

void Mob::apply_freeze(int32_t duration, bool wait_for_damage) {
    if (duration <= 0 || !is_alive()) {
        return;
    }

    cancel_active_action();

    // A frozen victim no longer travels with the arrow.
    pushing_ = false;
    push_target_x_ = 0;
    push_speed_ = 0.0;

    // A second freeze on a mob that is already iced only refreshes the status. There is no
    // visible ice to wait for: dropping back to a pending reveal here blinks the tint and the
    // pose off until this blow's damage number lands.
    if (is_frozen()) {
        freeze_remaining_ = duration;
        return;
    }

    freeze_remaining_ = duration;
    freeze_pending_ = wait_for_damage;
    freeze_pending_wait_ = 3000;

    // A local blow is still in flight: the damage number pops later, and the freeze starts on
    // that frame so the mob is only iced once the hit visibly connects.
    if (!wait_for_damage) {
        reveal_freeze();
    }
}

void Mob::reveal_freeze() {
    if (freeze_remaining_ <= 0 || !freeze_pending_) {
        return;
    }

    freeze_pending_ = false;
    freeze_pending_wait_ = 0;
    freeze_tint_ = 1.0f;

    // Freezing does not add a visual of its own in WZ; the skill's hit effect already plays on
    // the blow, and the mob is drawn with a cold tint for as long as the status lasts. A mob
    // with no hit frames is just held in its idle pose.
    set_stance(can_hit_ ? Stance::HIT : Stance::STAND);
}

void Mob::reveal_burn() {
    burn_pending_ = false;
    burn_pending_wait_ = 0;
    // The drain number belongs to the same status: start it together with the tint.
    finish_poison_pending();
}

void Mob::reveal_poison(int32_t move_id) {
    if (!poison_pending_ || poison_remaining_ <= 0) {
        return;
    }

    // A burn's drain may not start before its red tint, so only the fire skill's own blow
    // may reveal it, mirroring the tint's reveal rule in Combat.
    if (SkillId::is_burn_skill(poison_skill_) && move_id != poison_skill_) {
        return;
    }

    finish_poison_pending();
}

void Mob::finish_poison_pending() {
    if (!poison_pending_) {
        return;
    }

    poison_pending_ = false;
    poison_pending_wait_ = 0;
    // Show the first drain on the reveal frame instead of a full second later.
    poison_tick_ = 0;
}

void Mob::cancel_freeze() {
    freeze_remaining_ = 0;
    freeze_pending_ = false;
    freeze_pending_wait_ = 0;

    // Ease out of the held flinch instead of snapping from the frozen hit frame straight into
    // a walk: resume from the idle pose after the same short beat the ordinary hit recovery
    // gives. Death, despawn and control handoffs are left alone.
    if (control_ && is_alive() && !dying_ && !dead_ && stance_ == Stance::HIT) {
        set_stance(Stance::STAND);
        counter_ = Constants::MOB_WANDER_MS - Constants::MOB_HIT_GRACE_MS;
    }
}

void Mob::apply_poison(int32_t duration, int32_t damage, int32_t skillid) {
    if (duration <= 0 || damage <= 0 || !is_alive()) {
        return;
    }

    // A refresh keeps the number clock running; restarting it on every mist tick would
    // show a single number per re-application instead of the one-per-second drain.
    const bool first = poison_remaining_ <= 0;
    if (first) {
        poison_tick_ = 1000;
    }

    poison_remaining_ = duration;
    poison_damage_ = damage;

    // The status packet usually arrives before the local blow. Mists and mob-skill poisons have
    // no local blow to wait for; every other poison starts its bubbles and drain with the hit.
    if (first && skillid >= 10000 && skillid != SkillId::POISON_MIST
        && has_pending_hits()) {
        poison_pending_ = true;
        poison_pending_wait_ = 3000;
    }

    // The red heat tint waits for the local blow that shows the hit animation, exactly like
    // the freeze. Only the first application arms the wait; refreshes keep the burn visible.
    if (SkillId::is_burn_skill(skillid) && burn_tint_ <= 0.0f && !burn_pending_
        && has_pending_hits()) {
        burn_pending_ = true;
        burn_pending_wait_ = 3000;
    }

    if (skillid != poison_skill_ || !poison_has_effect_) {
        poison_skill_ = skillid;
        poison_has_effect_ = false;

        if (skillid >= 10000) {
            std::string strid = skill_lookup::string_id(skillid);
            img::node src = img::wz::skill[skill_lookup::img_name(skillid)]["skill"]
                                          [strid]["mob"];
            if (src.size() > 0) {
                poison_animation_ = Animation(src);
                poison_has_effect_ = true;
            }
        }
    }

    poison_effects_ = RecurringEffect();
    if (poison_has_effect_) {
        poison_animation_.reset();
        poison_effects_.add(poison_animation_, DrawArgument(), 0);
    }
}

void Mob::cancel_poison() {
    poison_remaining_ = 0;
    poison_damage_ = 0;
    poison_tick_ = 0;
    poison_effects_ = RecurringEffect();
    poison_pending_ = false;
    poison_pending_wait_ = 0;
    burn_pending_ = false;
    burn_pending_wait_ = 0;
}

bool Mob::is_burning() const {
    // Poison mist and Ice Demon also carry POISON, but only the fire skills burn red; the
    // tint stays hidden until the local hit reveals it.
    return poison_remaining_ > 0 && SkillId::is_burn_skill(poison_skill_) && !burn_pending_;
}

void Mob::apply_speed_change(int16_t delta, int32_t duration, int32_t skillid) {
    if (duration <= 0 || !is_alive()) {
        return;
    }

    speed_change_ = delta;
    speed_change_remaining_ = duration;
    speed_effects_ = RecurringEffect();
    speed_has_effect_ = false;

    // The swirling icon above the head is authored per skill as the "mob" node in Skill.wz.
    // Slow ships it; mob speed buffs without one simply move faster with no overlay.
    std::string strid = skill_lookup::string_id(skillid);
    img::node src = img::wz::skill[skill_lookup::img_name(skillid)]["skill"][strid]["mob"];
    if (src.size() > 0) {
        speed_animation_ = Animation(src);
        speed_has_effect_ = true;
        speed_effects_.add(speed_animation_, DrawArgument(), 0);
    }
}

void Mob::cancel_speed_change() {
    speed_change_ = 0;
    speed_change_remaining_ = 0;
    speed_has_effect_ = false;
    speed_effects_ = RecurringEffect();
}

void Mob::apply_showdown(int32_t duration, int32_t skillid) {
    if (duration <= 0 || !is_alive()) {
        return;
    }

    // Re-casting 挑衅 on a mob that is already marked only renews its clock. Clearing and
    // restarting here would visibly blink the card away and back.
    if (showdown_has_effect_ || showdown_pending_) {
        showdown_remaining_ = duration;
        return;
    }

    showdown_remaining_ = duration;
    showdown_pending_ = false;
    showdown_pending_wait_ = 0;
    showdown_effects_ = RecurringEffect();
    showdown_has_effect_ = false;

    // 挑衅's show card is authored as the "mob" node in Skill.wz; loop it above the head
    // for as long as the server keeps the status on this monster.
    std::string strid = skill_lookup::string_id(skillid);
    img::node src = img::wz::skill[skill_lookup::img_name(skillid)]["skill"][strid]["mob"];
    if (src.size() > 0) {
        showdown_animation_ = Animation(src);
        showdown_has_effect_ = true;

        if (has_pending_hits()) {
            // The status packet beats the locally predicted blow (挑衅's wind-up is over a
            // second long). Hold the marker and its clock until that blow's number lands.
            showdown_pending_ = true;
            showdown_pending_wait_ = 3000;
        } else {
            showdown_effects_.add(showdown_animation_, DrawArgument(), 0);
        }
    }
}

void Mob::reveal_showdown() {
    if (!showdown_pending_ || showdown_remaining_ <= 0) {
        return;
    }

    showdown_pending_ = false;
    showdown_pending_wait_ = 0;

    if (showdown_has_effect_) {
        showdown_animation_.reset();
        showdown_effects_.add(showdown_animation_, DrawArgument(), 0);
    }
}

void Mob::cancel_showdown() {
    showdown_remaining_ = 0;
    showdown_pending_ = false;
    showdown_pending_wait_ = 0;
    showdown_has_effect_ = false;
    showdown_effects_ = RecurringEffect();
}

void Mob::apply_seal(int32_t duration, int32_t skillid) {
    if (duration <= 0 || !is_alive()) {
        return;
    }

    // Re-casting 封印术 on an already sealed mob only renews its clock.
    if (seal_remaining_ > 0) {
        seal_remaining_ = duration;
        return;
    }

    seal_remaining_ = duration;
    seal_effects_ = RecurringEffect();
    seal_has_effect_ = false;

    // 封印术's seal mark is authored as the "mob" node in Skill.wz; loop it above the head
    // for as long as the server keeps the status on this monster.
    std::string strid = skill_lookup::string_id(skillid);
    img::node src = img::wz::skill[skill_lookup::img_name(skillid)]["skill"][strid]["mob"];
    if (src.size() > 0) {
        seal_animation_ = Animation(src);
        seal_has_effect_ = true;
        seal_effects_.add(seal_animation_, DrawArgument(), 0);
    }

    // A skill or attack already in progress is cut off when the seal lands.
    if (active_action_ != ActiveAction::NONE) {
        cancel_active_action();
    }
}

void Mob::cancel_seal() {
    seal_remaining_ = 0;
    seal_has_effect_ = false;
    seal_effects_ = RecurringEffect();
}

void Mob::apply_seal_skill(int32_t duration, int32_t skillid) {
    if (duration <= 0 || !is_alive()) {
        return;
    }

    seal_skill_remaining_ = duration;

    // 防御崩坏's "mob" node is the expanding burst drawn once over every hit monster (the
    // `effect` node is the caster's own cast animation). Play it as a one-shot overlay so
    // the burst runs to its end even when the short server clock cancels the status.
    std::string strid = skill_lookup::string_id(skillid);
    img::node src = img::wz::skill[skill_lookup::img_name(skillid)]["skill"][strid]["mob"];
    if (src.size() > 0) {
        Animation burst(src);
        burst.reset();
        show_effect(burst, 0, 0, false);
    }

    // A skill or attack already in progress is cut off when the skill-seal lands.
    if (active_action_ != ActiveAction::NONE) {
        cancel_active_action();
    }
}

void Mob::cancel_seal_skill() {
    seal_skill_remaining_ = 0;
}

void Mob::apply_shadow_web(int32_t duration, int32_t skillid) {
    if (duration <= 0 || !is_alive()) {
        return;
    }

    // Re-casting on a mob that is already webbed only renews its clock: restarting here
    // would visibly blink the web away and back.
    if (shadow_web_remaining_ > 0 && !shadow_web_pending_) {
        shadow_web_remaining_ = duration;
        return;
    }

    cancel_active_action();
    pushing_ = false;
    push_target_x_ = 0;
    push_speed_ = 0.0;

    shadow_web_remaining_ = duration;
    shadow_web_pending_ = false;
    shadow_web_pending_wait_ = 0;
    shadow_web_has_effect_ = false;
    shadow_web_has_burst_ = false;
    shadow_web_effects_ = RecurringEffect();

    // Both overlays are authored in the applying skill's WZ: `mob0` is the repeating web
    // (repeat=1), `mob` the one-shot burst that closes it over the monster.
    std::string strid = skill_lookup::string_id(skillid);
    img::node src = img::wz::skill[skill_lookup::img_name(skillid)]["skill"][strid];
    img::node loop = src["mob0"];
    if (loop.size() > 0) {
        shadow_web_animation_ = Animation(loop);
        shadow_web_has_effect_ = true;
    }
    img::node burst = src["mob"];
    if (burst.size() > 0) {
        shadow_web_burst_ = Animation(burst);
        shadow_web_has_burst_ = true;
    }

    if (has_pending_hits()) {
        // The status packet usually beats the locally predicted blow; hold the web until
        // that blow's damage number lands so it appears together with the hit.
        shadow_web_pending_ = true;
        shadow_web_pending_wait_ = 3000;
        return;
    }

    shadow_web_pending_ = true;
    reveal_shadow_web();
}

void Mob::reveal_shadow_web() {
    if (!shadow_web_pending_ || shadow_web_remaining_ <= 0) {
        return;
    }

    shadow_web_pending_ = false;
    shadow_web_pending_wait_ = 0;

    if (!is_alive()) {
        shadow_web_remaining_ = 0;
        return;
    }

    if (shadow_web_has_burst_) {
        shadow_web_burst_.reset();
        show_effect(shadow_web_burst_, Point<int16_t>(), 0, false);
    }

    if (shadow_web_has_effect_) {
        shadow_web_animation_.reset();
        shadow_web_effects_.add(shadow_web_animation_, DrawArgument(), 0);
    }
}

void Mob::cancel_shadow_web() {
    shadow_web_remaining_ = 0;
    shadow_web_pending_ = false;
    shadow_web_pending_wait_ = 0;
    shadow_web_has_effect_ = false;
    shadow_web_has_burst_ = false;
    shadow_web_effects_ = RecurringEffect();
}

double Mob::current_walk_speed() const {
    const double speed = static_cast<double>(speed_)
                         + speed_change_ * Constants::MOB_WALK_SPEED_PER_POINT;

    return speed > 0.0 ? speed : 0.0;
}

double Mob::current_fly_speed() const {
    const double speed = static_cast<double>(fly_speed_)
                         + speed_change_ * Constants::MOB_FLY_SPEED_PER_POINT;

    return speed > 0.0 ? speed : 0.0;
}

void Mob::use_skill(const MobSkill &skill) {
    if (!is_alive() || is_frozen() || is_webbed() || is_sealed()
        || is_skill_sealed()) {
        return;
    }

    const int64_t key = (static_cast<int64_t>(skill.get_id()) << 16)
                        | (skill.get_level() & 0xFFFF);
    auto iter = skill_stands_.find(key);
    if (iter == skill_stands_.end()) {
        for (const auto &entry : skill_entries_) {
            if (entry.skill_id != skill.get_id()) {
                continue;
            }
            const int64_t fallback_key =
                (static_cast<int64_t>(entry.skill_id) << 16)
                | (entry.level & 0xFFFF);
            iter = skill_stands_.find(fallback_key);
            if (iter != skill_stands_.end()) {
                break;
            }
        }
    }

    if (iter != skill_stands_.end()) {
        animations_[Stance::SKILL] = iter->second;
    } else {
        animations_[Stance::SKILL] = animations_[Stance::STAND];
    }
    animations_[Stance::SKILL].reset();
    set_stance(Stance::SKILL);

    if (skill.is_buff() && !buff_active_) {
        give_buff(skill.get_buff());
    }
}

void Mob::use_attack(const MobSpecialAttack &attack) {
    if (!is_alive() || is_frozen() || is_webbed()) {
        return;
    }

    auto iter = attack_stands_.find(attack.get_id());
    if (iter != attack_stands_.end()) {
        animations_[Stance::SKILL] = iter->second;
    } else {
        animations_[Stance::SKILL] = animations_[Stance::STAND];
    }
    animations_[Stance::SKILL].reset();
    set_stance(Stance::SKILL);
}

void Mob::use_some_attack() {
    if (!is_alive() || is_frozen() || is_webbed() || stance_ == Stance::SKILL
        || attack_stands_.empty()) {
        return;
    }

    std::vector<int32_t> ids;
    ids.reserve(attack_stands_.size());
    for (const auto &entry : attack_stands_) {
        ids.push_back(entry.first);
    }
    const int32_t attack_id =
        ids[static_cast<size_t>(randomizer_.next_int(static_cast<int32_t>(ids.size())))];
    animations_[Stance::SKILL] = attack_stands_.at(attack_id);
    animations_[Stance::SKILL].reset();
    set_stance(Stance::SKILL);
}

void Mob::set_mp(int32_t mp) {
    if (max_mp_ > 0) {
        mp_ = std::clamp(mp, 0, max_mp_);
    } else {
        mp_ = std::max(0, mp);
    }
}

void Mob::cancel_buff(int32_t buff) {
    buff_active_ = false;
    buff_remaining_ = 0;
}

bool Mob::has_buff() const {
    return buff_active_;
}

void Mob::collect_textures(std::vector<const Texture *> &textures) const {
    for (const auto &entry : animations_) {
        entry.second.collect_textures(textures);
    }
    for (const auto &entry : skill_stands_) {
        entry.second.collect_textures(textures);
    }
    for (const auto &entry : attack_stands_) {
        entry.second.collect_textures(textures);
    }
}

void Mob::draw(double viewx, double viewy, float alpha) const {
    Point<int16_t> absp = phobj_.get_absolute(viewx, viewy, alpha);
    Point<int16_t> headpos = get_head_position(absp);

    effects_.drawbelow(absp, alpha);

    if (!dead_) {
        float interopc = opacity_.get(alpha);

        // A frozen mob is drawn with a cold tint so the held pose reads as ice rather than as a
        // stalled flinch. The tint multiplies the sprite, so only red/green are pulled down;
        // freeze_tint_ eases the ice off after the thaw instead of switching colors in a frame.
        // A burning mob gets the opposite treatment: red kept, green/blue pulled down to
        // read as red-hot. Both tints compose when a mob is iced while on fire.
        const float cold = freeze_tint_;
        const float heat = burn_tint_;
        const Color tint(1.0f - cold * 0.45f,
                         (1.0f - cold * 0.25f) * (1.0f - heat * 0.50f),
                         1.0f - heat * 0.55f,
                         interopc);

        animations_.at(stance_).draw(
            DrawArgument(absp,
                         absp,
                         Point<int16_t>(0, 0),
                         flip_ && !no_flip_ ? -1.0f : 1.0f,
                         1.0f,
                         tint,
                         0.0f),
            alpha);

        if (show_hp_) {
            // The name plate row (name plus level badge) rides three pixels above the sprite's
            // foot anchor.
            constexpr int16_t PLATE_RISE = 3;
            const Point<int16_t> plate_pos = absp - Point<int16_t>(0, PLATE_RISE);

            name_label_.draw_layered(plate_pos);

            // The level badge keeps a fixed two pixel gap from the name tag's plate. The plates wrap
            // each text's ink plus two pixels of padding and a one pixel ear per side, and the ink
            // is not the advance box width() reports, so the gap is measured between inks - an
            // advance-width offset leaves a different gap for every name's first glyph.
            constexpr int16_t PLATE_EDGE = 3;
            constexpr int16_t GAP = 2;
            const Range<int16_t> name_ink = name_label_.ink_bounds();
            const Range<int16_t> level_ink = level_label_.ink_bounds();
            const int16_t shift =
                PLATE_EDGE + GAP + PLATE_EDGE + level_ink.second() - name_ink.first();

            level_label_.draw_layered(plate_pos - Point<int16_t>(shift, 0));

            // The bar stays up while the death is still waiting for the blow that caused it.
            if ((!dying_ || death_pending_) && hp_percent_ > 0) {
                hp_bar_.draw(headpos, hp_percent_);
            }
        }
    }

    // A dead mob can linger only to finish its one-shot overlays; its status
    // sprite must not come back with the body already gone.
    if (buff_active_ && !dead_) {
        buff_sprite_.draw(headpos, alpha);
    }

    effects_.drawabove(absp, alpha);

    // The stun ring is registered at z=0, which RecurringEffect treats as an above-layer
    // effect. Anchor it at the head (the WZ frame has a centred origin) so it circles above
    // the mob instead of sitting at its feet or being hidden behind the sprite.
    stun_effects_.drawabove(headpos, alpha);

    // The Slow swirl uses the same above-head anchor as the stun ring, but only while the
    // status is live and the mob is still a standing sprite.
    if (!dead_ && !dying_ && speed_change_remaining_ > 0 && speed_has_effect_) {
        speed_effects_.drawabove(headpos, alpha);
    }

    if (!dead_ && !dying_ && poison_remaining_ > 0 && !poison_pending_) {
        poison_effects_.drawabove(headpos, alpha);
    }

    if (!dead_ && !dying_ && showdown_remaining_ > 0 && showdown_has_effect_
        && !showdown_pending_) {
        showdown_effects_.drawabove(headpos, alpha);
    }

    // 封印术's seal mark is authored as the skill's WZ "mob" node and loops above the head
    // while the status is live.
    if (!dead_ && !dying_ && seal_remaining_ > 0 && seal_has_effect_) {
        seal_effects_.drawabove(headpos, alpha);
    }

    // 暗影之网 anchors its web frames at the feet: their WZ origins lift the 41x39 loop onto
    // the mob's torso, so it wraps the body instead of floating over the head.
    if (!dead_ && !dying_ && shadow_web_remaining_ > 0 && shadow_web_has_effect_
        && !shadow_web_pending_) {
        shadow_web_effects_.drawabove(absp, alpha);
    }

    for (const auto &number : dot_numbers_) {
        number.draw(viewx, viewy, alpha);
    }
}

void Mob::set_control(int8_t mode) {
    cancel_active_action();
    control_ = mode > 0;
    set_aggro(mode == 2);
    // A handoff can place the body anywhere; an edge hold belongs to the old controller's path.
    edge_side_ = 0;

    if (control_) {
        remote_position_ = false;
        counter_ = 0;
        sync_counter_ = 0;
    } else if (dying_ && death_pending_) {
        // Control was revoked because the kill settled on the server while the blow that killed
        // this mob is still on its way here. Keep the local stride and velocities intact so the
        // mob keeps moving until that blow lands; no relayed movement follows a dead mob.
        remote_position_ = false;
    } else {
        // A plain spawn (or a stopControllingMonster handoff) leaves this client as an observer.
        // Anchor the remote target at the position we currently show and clear local motion, so
        // the mob neither wanders on its own nor snaps when the first relayed position arrives.
        remote_x_ = phobj_.crnt_x();
        remote_y_ = phobj_.crnt_y();
        remote_position_ = true;
        phobj_.hspeed = 0.0;
        phobj_.vspeed = 0.0;
        phobj_.hforce = 0.0;
        phobj_.vforce = 0.0;
        pushing_ = false;
        push_target_x_ = 0;
        push_speed_ = 0.0;
    }
}

void Mob::adopt_spawn_state(Point<int16_t> position,
                            int8_t stance,
                            uint16_t fhid) {
    if (!is_alive()) {
        return;
    }

    cancel_active_action();

    const double dx = static_cast<double>(position.x()) - phobj_.crnt_x();
    const double dy = static_cast<double>(position.y()) - phobj_.crnt_y();
    const bool nearby = std::fabs(dx) <= ADOPT_KEEP_POSITION_RANGE
                        && std::fabs(dy) <= ADOPT_KEEP_POSITION_RANGE;
    bool kept = false;

    if (nearby) {
        if (can_fly_) {
            // A flyer has no foothold to seat on; keep it where it is drawn.
            kept = true;
        } else {
            // The mob is already simulated at (or easing toward) this spot: keep the pose and the
            // position on screen. Only lift the body when the local spot sits fractionally under
            // the slope surface (which would drop it through the platform); a spot a fraction
            // above the surface is left to settle by gravity instead of being snapped onto it.
            // This is only safe while both points sit on the same walkable floor stretch: when
            // the local eased position still lags on the ledge the mob just dropped from, or is
            // in the air, keeping it would make this client control a mob on a platform the
            // server and the old controller no longer have it on, and the mob would slide back
            // through the platform on their screens.
            const FootholdTree &fht = Stage::get().get_physics().get_fht();
            const double x = phobj_.crnt_x();
            const double y = phobj_.crnt_y();
            const GroundSeat local = find_ground_seat(fht, x, y, GROUND_SEAT_TOLERANCE);
            const GroundSeat target = find_ground_seat(fht, position.x(), position.y(),
                                                       GROUND_SEAT_TOLERANCE);

            if (local.valid() && target.valid()
                && same_floor_stretch(fht, local.fhid, target.fhid)) {
                if (y > local.ground) {
                    phobj_.y.shift_to(local.ground);
                    phobj_.normalize();
                }

                phobj_.fhid = local.fhid;
                phobj_.onground = phobj_.y == local.ground;
                kept = true;
            }
        }
    }

    if (!kept) {
        set_position(position);
        phobj_.fhid = can_fly_ ? 0 : fhid;

        if (can_fly_) {
            phobj_.onground = false;
        } else {
            // A failed seat (mid-air handoff) must not inherit the old grounded flag; the next
            // tick resolves the support from the actual position.
            phobj_.onground = false;
            seat_on_foothold(phobj_);
        }

        set_stance(static_cast<uint8_t>(stance));
    }

    phobj_.hspeed = 0.0;
    phobj_.vspeed = 0.0;
    phobj_.hforce = 0.0;
    phobj_.vforce = 0.0;

    if (can_fly_) {
        phobj_.clear_flag(PhysicsObject::Flag::TURN_AT_EDGES);
    } else {
        phobj_.set_flag(PhysicsObject::Flag::TURN_AT_EDGES);
    }

    edge_side_ = 0;
    remote_x_ = phobj_.crnt_x();
    remote_y_ = phobj_.crnt_y();
    remote_position_ = false;

    if (!kept) {
        counter_ = 0;
        sync_counter_ = 0;
    }

    // A kept, non-aggro grant is a fresh controller taking over an idle mob (map entry, first
    // spawn); set_control() just zeroed its wander clock, so waiting out MOB_WANDER_MS reads as
    // a freeze. Aggro handoffs keep their current pose until the hit reaction plays, including
    // ones held back for the incoming blow's damage number.
    if (control_ && stance_ == Stance::STAND && (!kept || (!aggro_ && !aggro_pending_))) {
        next_move();
    }
}

void Mob::set_aggro(bool aggro) {
    // The server hands the mob to its attacker when the attack packet arrives, which for a
    // thrown shot is still in flight. Hold that aggro until the blow's damage number lands.
    if (aggro && !aggro_ && has_pending_hits()) {
        if (!aggro_pending_) {
            aggro_pending_ = true;
            aggro_pending_wait_ = AGGRO_PENDING_WAIT_MS;
        }
        return;
    }

    aggro_pending_ = false;
    aggro_pending_wait_ = 0;
    aggro_ = aggro;
    if (!aggro_) {
        cancel_active_action();
    }
}

void Mob::reveal_aggro() {
    if (!aggro_pending_) {
        return;
    }

    aggro_pending_ = false;
    aggro_pending_wait_ = 0;

    if (control_ && is_alive() && !dying_ && !dead_) {
        aggro_ = true;
    }
}

void Mob::update_auto_aggro() {
    if (!first_attack_ || aggro_ || aggro_pending_ || !control_ || not_attack_ || !is_alive()
        || dying_ || dead_ || auto_aggro_retry_ > 0) {
        return;
    }

    Player &player = Stage::get().get_player();
    if (player.is_invincible()) {
        return;
    }

    const Point<int16_t> player_pos = player.get_position();
    const double dx = static_cast<double>(player_pos.x()) - phobj_.crnt_x();
    const double dy = static_cast<double>(player_pos.y()) - phobj_.crnt_y();
    if (std::fabs(dx) > Constants::MOB_AGGRO_RANGE
        || std::fabs(dy) > Constants::MOB_AGGRO_VERTICAL_RANGE) {
        return;
    }

    set_aggro(true);
    AutoAggroPacket(oid_).dispatch();
    auto_aggro_retry_ = Constants::MOB_AGGRO_RETRY_MS;
}

void Mob::send_movement(Point<int16_t> start,
                        std::vector<Movement> &&in_movements) {
    if (control_ || !is_alive()) {
        return;
    }

    movements_ = std::forward<decltype(in_movements)>(in_movements);

    // Accumulate the controller's fragments into a final absolute position. Relative commands carry
    // deltas; absolute/jump-down/chair commands carry world coordinates.
    Point<int16_t> position = start;

    for (const auto &movement : movements_) {
        switch (movement.type) {
            case Movement::ABSOLUTE:
            case Movement::JUMPDOWN:
            case Movement::CHAIR:
                position = Point<int16_t>(movement.xpos, movement.ypos);
                break;
            case Movement::RELATIVE:
                position.shift_x(movement.xpos);
                position.shift_y(movement.ypos);
                break;
            default: break;
        }
    }

    // The first relay establishes the mob's remote position; later relays only move the target
    // so the update loop can ease there instead of snapping on every packet.
    if (!remote_position_) {
        set_position(position);
    }

    remote_x_ = position.x();
    remote_y_ = position.y();

    if (!movements_.empty()) {
        const Movement &lastmove = movements_.back();
        set_stance(lastmove.newstate);

        if (lastmove.fh && !can_fly_) {
            phobj_.fhid = lastmove.fh;
        }
    }

    phobj_.hspeed = 0.0;
    phobj_.vspeed = 0.0;
    phobj_.hforce = 0.0;
    phobj_.vforce = 0.0;
    remote_position_ = true;
}

Point<int16_t> Mob::get_head_position(Point<int16_t> position) const {
    Point<int16_t> head = animations_.at(stance_).get_head();

    position.shift_x((flip_ && !no_flip_) ? -head.x() : head.x());
    position.shift_y(head.y());

    return position;
}

void Mob::kill(int8_t animation) {
    if (animation != 0 && (dying_ || !can_receive_hit())) {
        return;
    }

    cancel_active_action();

    // The server broadcasts the burn/poison status before it settles the damage, so a
    // one-shot burn kill arrives with the status still pending. The dead mob's drain must
    // end with it: without this the local killing blow would reveal the burn and pop a
    // drain number on the corpse.
    cancel_poison();
    dot_numbers_.clear();

    switch (animation) {
        case 0:
            pending_hits_.clear();
            pending_hit_ = 0;
            pending_hit_stale_ = 0;
            death_pending_ = false;
            death_falling_ = false;
            death_fall_time_ = 0;
            aggro_pending_ = false;
            aggro_pending_wait_ = 0;
            cancel_stun();
            cancel_freeze();
            cancel_shadow_web();
            deactivate();
            break;
        case 1:
            dying_ = true;

            // The server has already resolved the blow the player is still swinging: the damage
            // that killed this mob is sitting in the local attack queue and lands a few hundred
            // milliseconds from now. Waiting for it is what keeps the flinch, the death and the
            // loot in step with the attack instead of running ahead of it.
            if (can_hit_ || !pending_hits_.empty()) {
                death_pending_ = true;
                death_wait_ = 0;

                // The mob keeps moving normally while the fatal blow is still on its way; only
                // the blow itself ends its stride. A mob in the air likewise keeps falling under
                // normal physics instead of freezing where it was hit.
            } else {
                apply_death();
            }
            break;
        case 2:
            pending_hits_.clear();
            pending_hit_ = 0;
            pending_hit_stale_ = 0;
            death_pending_ = false;
            death_falling_ = false;
            death_fall_time_ = 0;
            aggro_pending_ = false;
            aggro_pending_wait_ = 0;
            cancel_stun();
            cancel_freeze();
            cancel_shadow_web();
            fading_ = true;
            dying_ = true;
            break;
    }
}

void Mob::show_hp(int8_t percent, uint16_t playerlevel) {
    if (hp_percent_ == 0) {
        int16_t delta = playerlevel - level_;

        if (delta > 9) {
            name_label_.change_color(Color::Name::YELLOW);
            level_label_.change_color(Color::Name::YELLOW);
        } else if (delta < -9) {
            name_label_.change_color(Color::Name::RED);
            level_label_.change_color(Color::Name::RED);
        }
    }

    if (percent > 100) {
        percent = 100;
    } else if (percent < 0) {
        percent = 0;
    }

    hp_percent_ = percent;
    has_hp_percent_ = true;
    if (max_hp_ > 0) {
        // The server floors the percentage, so this lands at or just under its real HP.
        hp_ = std::max<int32_t>(1, static_cast<int32_t>(max_hp_) * percent / 100);
    }
    show_hp_.set_for(Constants::MOB_HP_SHOW_MS);
}

void Mob::set_hp_percent(int8_t percent) {
    if (percent > 100) {
        percent = 100;
    } else if (percent < 0) {
        percent = 0;
    }

    hp_percent_ = percent;
    has_hp_percent_ = true;
    if (max_hp_ > 0) {
        hp_ = std::max<int32_t>(1, static_cast<int32_t>(max_hp_) * percent / 100);
    }
}

void Mob::show_effect(const Animation &animation,
                      int8_t pos,
                      int8_t z,
                      bool f,
                      uint32_t key) {
    Point<int16_t> shift;

    switch (pos) {
        case 0: shift = get_head_position(Point<int16_t>()); break;
        case 4: {
            const Point<int16_t> body = get_body_position();
            shift = body - get_position();
            break;
        }
        case 1: break;
        case 2: break;
        case 3: break;
    }

    show_effect(animation, shift, z, f, key);
}

void Mob::show_effect(const Animation &animation,
                      Point<int16_t> shift,
                      int8_t z,
                      bool f,
                      uint32_t key,
                      float speed) {
    if (!active_) {
        return;
    }

    if (key != 0) {
        effects_.add_restarting(key, animation, DrawArgument(shift, f), z,
                                speed);
    } else {
        effects_.add(animation, DrawArgument(shift, f), z, speed);
    }
}

float Mob::calculate_hitchance(int16_t leveldelta,
                               int32_t player_accuracy) const {
    float faccuracy = static_cast<float>(player_accuracy);
    float hitchance =
        faccuracy / (((1.84f + 0.07f * leveldelta) * avoid_) + 1.0f);

    if (hitchance < 0.01f) {
        hitchance = 0.01f;
    }

    return hitchance;
}

namespace {
// Each ignore-defense point counts triple: the defense left is (1 - ignore/100)^3, so points
// stay useful all the way to 100% while early points feel ~3x stronger.
constexpr double IGNORE_DEFENSE_EXPONENT = 3.0;

double remaining_defense(float ignoredef) {
    const double ignore =
        std::clamp(static_cast<double>(ignoredef) / 100.0, 0.0, 1.0);
    return std::pow(1.0 - ignore, IGNORE_DEFENSE_EXPONENT);
}
}  // namespace

double Mob::calculate_mindamage(int16_t leveldelta,
                                double damage,
                                bool magic,
                                float ignoredef) const {
    const double defense_share = remaining_defense(ignoredef);
    double mindamage =
        magic ? damage - (1 + 0.01 * leveldelta) * mdef_ * defense_share * 0.6
              : damage * (1 - 0.01 * leveldelta) - wdef_ * defense_share * 0.6;

    return mindamage < 1.0 ? 1.0 : mindamage;
}

double Mob::calculate_maxdamage(int16_t leveldelta,
                                double damage,
                                bool magic,
                                float ignoredef) const {
    const double defense_share = remaining_defense(ignoredef);
    double maxdamage =
        magic ? damage - (1 + 0.01 * leveldelta) * mdef_ * defense_share * 0.5
              : damage * (1 - 0.01 * leveldelta) - wdef_ * defense_share * 0.5;

    return maxdamage < 1.0 ? 1.0 : maxdamage;
}

int32_t Mob::calculate_raw_damage(double mindamage,
                                  double maxdamage,
                                  float ignoredef,
                                  int32_t playerlevel) const {
    int16_t leveldelta = static_cast<int16_t>(level_ - playerlevel);

    if (leveldelta < 0) {
        leveldelta = 0;
    }

    const double defended_min =
        calculate_mindamage(leveldelta, mindamage, false, ignoredef);
    const double defended_max =
        calculate_maxdamage(leveldelta, maxdamage, false, ignoredef);

    return next_damage(defended_min, defended_max, 1.0f, 0.0f, 1.0f).first;
}

std::vector<std::pair<int32_t, bool>> Mob::calculate_damage(
    const Attack &attack) {
    double mindamage;
    double maxdamage;
    float hitchance;
    float critical;
    float critdamage;
    int16_t leveldelta = level_ - attack.playerlevel;

    if (leveldelta < 0) {
        leveldelta = 0;
    }

    Attack::DamageType damagetype = attack.damagetype;

    if (attack.skill == SkillId::SHADOW_WEB) {
        // 暗影之网 deals a small share of the monster's current HP: the server caps each
        // hit at hp / (50 - skillLevel) and then applies the usual physical defense, so
        // roll that same base through the same defense math and never miss.
        const int32_t level = std::max<int32_t>(1, attack.skilllevel);
        const int32_t current = max_hp_ > 0 ? std::clamp(hp_, 1, max_hp_) : 1;
        const int32_t base = current / std::max<int32_t>(1, 50 - level);
        mindamage =
            calculate_mindamage(leveldelta, base, false, attack.ignoredef);
        maxdamage =
            calculate_maxdamage(leveldelta, base, false, attack.ignoredef);
        hitchance = 1.0f;
        critical = 0.0f;
        critdamage = 1.0f;
    } else switch (damagetype) {
        case Attack::DamageType::DMG_WEAPON:
        case Attack::DamageType::DMG_MAGIC:
            mindamage = calculate_mindamage(
                leveldelta,
                attack.mindamage,
                damagetype == Attack::DamageType::DMG_MAGIC,
                attack.ignoredef);
            maxdamage = calculate_maxdamage(
                leveldelta,
                attack.maxdamage,
                damagetype == Attack::DamageType::DMG_MAGIC,
                attack.ignoredef);
            hitchance = calculate_hitchance(leveldelta, attack.accuracy);
            critical = attack.critical;
            critdamage = attack.critdamage;
            break;
        case Attack::DamageType::DMG_FIXED:
            mindamage = attack.fixdamage;
            maxdamage = attack.fixdamage;
            hitchance = 1.0f;
            critical = 0.0f;
            critdamage = 1.0f;
            break;
    }

    std::vector<std::pair<int32_t, bool>> result(attack.hitcount);

    std::generate(result.begin(), result.end(), [&]() {
        return next_damage(mindamage, maxdamage, hitchance, critical, critdamage);
    });

    update_movement();

    return result;
}

std::pair<int32_t, bool> Mob::next_damage(double mindamage,
                                          double maxdamage,
                                          float hitchance,
                                          float critical,
                                          float critdamage) const {
    bool hit = randomizer_.below(hitchance);

    if (!hit) {
        return std::pair<int32_t, bool>(0, false);
    }

    constexpr double DAMAGECAP = 999999.0;

    double damage = randomizer_.next_real(mindamage, maxdamage);
    bool iscritical = randomizer_.below(critical);

    if (iscritical) {
        damage *= critdamage;
    }

    if (damage < 1) {
        damage = 1;
    } else if (damage > DAMAGECAP) {
        damage = DAMAGECAP;
    }

    auto intdamage = static_cast<int32_t>(damage);

    return std::pair<int32_t, bool>(intdamage, iscritical);
}

void Mob::apply_damage(int32_t damage,
                       bool toleft,
                       uint8_t knockback,
                       int16_t push_target_x,
                       uint64_t attack_id,
                       uint8_t knockback_chance,
                       double push_speed,
                       bool knockback_requires_chance,
                       float sound_volume) {
    if (!can_receive_hit()) {
        return;
    }

    if (damage > 0 && hp_ > 0) {
        hp_ = std::max<int32_t>(1, hp_ - damage);
    }

    sound_volume_ = sound_volume;

    if (death_pending_) {
        cancel_active_action();
        // Each arriving damage line gets its sound. Do not clear another arrow's wait;
        // Combat retires only this line's token. Restart an old HIT for the final blow.
        if (can_hit_) {
            if (!is_frozen()) {
                flip_ = toleft;
            }

            set_stance(Stance::HIT);
            animations_.at(Stance::HIT).reset();
        }
        death_wait_ = 0;
        if (sound_volume > 0.0f) {
            hit_sound_.play(sound_volume);
        }
        hit_played_ = true;

        // The fatal blow lands here and the flinch it starts is the first frame of the death
        // sequence; the death cry belongs to that same moment, not to the DIE pose that follows
        // the flinch wait.
        play_die_sound();

        return;
    }

    if (sound_volume > 0.0f) {
        hit_sound_.play(sound_volume);
    }
    hit_played_ = true;

    if (dying_ && stance_ != Stance::DIE) {
        apply_death();
        return;
    }

    if (!can_hit_) {
        return;
    }

    const bool same_attack = attack_id != 0
                             && attack_id == last_knockback_attack_;
    bool threshold_hit = false;
    if (is_alive() && !is_webbed()) {
        if (knockback_requires_chance) {
            // 忍者冲击: `prop` is the only path to the push, regardless of the victim's
            // `pushed` threshold. Roll once per cast: the first line decides for the whole
            // attack, so 影分身's extra line does not roll a second time.
            if (control_ && !same_attack) {
                last_knockback_attack_ = attack_id;
                threshold_hit = knockback_chance > 0
                                && randomizer_.below(
                                    static_cast<float>(knockback_chance) / 100.0f);
            }
        } else {
            threshold_hit = damage >= knockback_
                            || (knockback_chance > 0
                                && randomizer_.below(
                                    static_cast<float>(knockback_chance) / 100.0f))
                            || same_attack;
        }
    }

    // A blow under the mob's `pushed` threshold only draws the damage number and hit sound:
    // it does not flinch, interrupt the mob's current action or hold up its stride.
    if (!threshold_hit) {
        return;
    }

    cancel_active_action();

    // Bosses take the flinch above the threshold but never slide; only the client that
    // controls the mob moves it.
    const bool knockback_hit = control_ && !is_boss_;

    // A multi-hit skill delivers its lines as separate blows in quick succession. Every
    // line keeps the flinch up so the mob only starts recovering after the whole attack
    // has landed; only the first qualifying line knocks it back and slides it, or the
    // reset flinch would carry it farther with every line.
    if (knockback_hit && same_attack && pushing_) {
        // The carried victim is already sliding at the arrow's speed; leave it alone.
        return;
    }

    counter_ = Constants::MOB_WANDER_MS - Constants::MOB_HIT_GRACE_MS;

    // A frozen victim is not knocked back, so there is no slide to match with a turn:
    // keep the facing it had when the ice landed instead of snapping to the attack side.
    if (knockback_hit && !is_frozen() && stance_ != Stance::HIT) {
        flip_ = toleft;
    }

    if (knockback_hit && !same_attack) {
        last_knockback_attack_ = attack_id;
        knockback_remaining_ = Constants::MOB_HIT_GRACE_MS;
        knockback_slide_ = 0.0;

        // The swung weapon's own push, from its img: only bow and crossbow files carry the
        // key, and it slides at a steady speed so the distance stays proportional to the
        // points (Power Knockback triples them). Once the speed cap binds, the slide simply
        // runs longer to cover the same distance.
        if (knockback && can_move_ && !is_frozen()) {
            const double raw_speed =
                knockback * Constants::MOB_KNOCKBACK_SHOVE;
            const double speed =
                std::min(raw_speed, Constants::MOB_KNOCKBACK_MAX_SPEED);
            const double travel = knockback * Constants::MOB_KNOCKBACK_TRAVEL;
            const auto slide_ms = static_cast<int16_t>(std::lround(
                speed > 0.0 ? travel / speed * 1000.0 : 0.0));
            knockback_slide_ = (toleft ? -1.0 : 1.0) * speed;
            knockback_remaining_ =
                std::max<int16_t>(Constants::MOB_HIT_GRACE_MS, slide_ms);
        }
    }

    // The qualifying blow flinches the mob. An attack cast in progress (this client's active
    // attack or a replayed one) must be replaced by the hit pose or the mob keeps showing the
    // cast sprite through the hit.
    set_stance(Stance::HIT);

    if (!is_frozen()) {
        animations_.at(Stance::HIT).reset();
    }

    // Dragon Pulse and 突进 carry the victim along the path to the far end of the reach.
    // Hold the flinch open so next_move() cannot end it mid-slide.
    if (knockback_hit && !same_attack && push_target_x != 0 && can_move_
        && !is_frozen()) {
        pushing_ = true;
        push_target_x_ = push_target_x;
        push_speed_ = push_speed;
        counter_ = 0;
    }

    if (control_) {
        update_movement();
    }
}

void Mob::queue_hit(uint64_t token, int32_t millis) {
    if (token != 0 && can_receive_hit() && pending_hits_.insert(token).second) {
        hit_played_ = false;
        pending_hit_stale_ = 0;
        expect_hit(millis);
    }
}

bool Mob::has_pending_hit(uint64_t token) const {
    return can_receive_hit() && pending_hits_.count(token) != 0;
}

void Mob::finish_hit(uint64_t token) {
    if (pending_hits_.erase(token) != 0 && pending_hits_.empty()) {
        pending_hit_ = 0;
        pending_hit_stale_ = 0;
    }
}

void Mob::expect_hit(int32_t millis) {
    if (can_receive_hit() && millis > pending_hit_) {
        pending_hit_ = millis;
    }
}

int32_t Mob::pending_hit() const {
    return pending_hit_;
}

MobAttack Mob::create_touch_attack() const {
    if (!touch_damage_) {
        return MobAttack();
    }

    int32_t minattack = static_cast<int32_t>(watk_ * 0.8f);
    int32_t maxattack = watk_;
    int32_t attack = randomizer_.next_int(minattack, maxattack);

    return MobAttack(attack,
                     get_position(),
                     id_,
                     oid_,
                     false,
                     false,
                     accuracy_,
                     static_cast<int16_t>(level_));
}

void Mob::apply_death() {
    cancel_active_action();
    death_pending_ = false;
    pending_hits_.clear();
    pending_hit_ = 0;
    pending_hit_stale_ = 0;
    aggro_pending_ = false;
    aggro_pending_wait_ = 0;
    pushing_ = false;
    push_target_x_ = 0;
    push_speed_ = 0.0;
    cancel_stun();
    cancel_freeze();

    // A ground mob killed in the air plays DIE while it falls. Flyers never reach a foothold, so
    // they keep the old behaviour: die in place where the blow landed.
    const bool fall_to_ground = !phobj_.onground && !can_fly_
                                && phobj_.is_flag_not_set(
                                    PhysicsObject::Flag::NO_GRAVITY);

    start_death_pose();

    if (fall_to_ground) {
        death_falling_ = true;
        death_fall_time_ = 0;
    }
}

void Mob::play_die_sound() {
    if (!die_sound_played_) {
        die_sound_played_ = true;
        if (sound_volume_ > 0.0f) {
            die_sound_.play(sound_volume_);
        }
    }
}

void Mob::start_death_pose() {
    death_falling_ = false;
    death_fall_time_ = 0;
    death_hold_ = false;
    death_hold_time_ = 0;

    // The flinch pose is the frame on screen when the death starts after the wait, and for these
    // mobs it is also the first death frame. Playing that frame again reads as one extra frame
    // before the body collapses; begin on the collapse instead.
    const bool skip_repeated_flinch =
        die_starts_with_hit_ && stance_ == Stance::HIT;

    set_stance(Stance::DIE);

    if (skip_repeated_flinch && animations_.at(Stance::DIE).is_animated()) {
        animations_.at(Stance::DIE).reset(1);
    }

    play_die_sound();
    dying_ = true;
}

bool Mob::is_alive() const {
    return active_ && !dying_;
}

bool Mob::revives_into(int32_t mobid) const {
    return std::find(revives_.begin(), revives_.end(), mobid) != revives_.end();
}

bool Mob::can_receive_hit() const {
    return active_ && !dead_ && !fading_ && stance_ != Stance::DIE
           && (!dying_ || death_pending_);
}

Rectangle<int16_t> Mob::get_local_bounds() const {
    Rectangle<int16_t> bounds = animations_.at(stance_).get_bounds();

    if (flip_ && !no_flip_) {
        bounds = Rectangle<int16_t>(
            Point<int16_t>(static_cast<int16_t>(-bounds.right()), bounds.top()),
            Point<int16_t>(static_cast<int16_t>(-bounds.left()), bounds.bottom()));
    }

    return bounds;
}

Rectangle<int16_t> Mob::get_hit_bounds() const {
    Rectangle<int16_t> bounds = get_local_bounds();
    bounds.shift(get_position());
    return bounds;
}

#ifdef MS_DEBUG_HITBOXES
void Mob::draw_debug_hitbox(double viewx, double viewy) const {
    if (!can_receive_hit()) {
        return;
    }

    const auto draw_outline = [viewx, viewy](const Rectangle<int16_t> &bounds,
                                             const Color &color) {
        const std::array<Point<double>, 4> corners {
            Point<double>(bounds.left() + viewx, bounds.top() + viewy),
            Point<double>(bounds.right() + viewx, bounds.top() + viewy),
            Point<double>(bounds.right() + viewx, bounds.bottom() + viewy),
            Point<double>(bounds.left() + viewx, bounds.bottom() + viewy)
        };
        for (size_t i = 0; i < corners.size(); ++i) {
            GraphicsGL::get().draw_debug_line(
                corners[i], corners[(i + 1) % corners.size()], color);
        }
    };

    // Reuse exactly the current WZ lt/rb + physical position used by is_in_range.
    draw_outline(get_hit_bounds(), Color(0.15f, 1.0f, 0.25f, 0.9f));

    // Active attacks pick their facing toward the local player, so draw the trigger range
    // with that same facing; a ball attack's magenta line is the actual aim line.
    const Player &player = Stage::get().get_player();
    const Rectangle<int16_t> player_bounds = player.get_hurt_bounds();
    const bool flipped = player.get_position().x() > phobj_.crnt_x();
    const bool mirrored = flipped && !no_flip_;
    const Color range_color(1.0f, 0.55f, 0.1f, 0.9f);
    const Color shot_color(0.95f, 0.35f, 1.0f, 0.95f);
    for (const auto &entry : attack_stands_) {
        const MobSpecialAttack &attack = get_move(entry.first);
        if (!attack.has_range()) {
            continue;
        }
        if (attack.is_circle()) {
            get_attack_hitbox(attack, flipped).for_each_outline_edge(
                [viewx, viewy, &range_color](Point<int32_t> from,
                                             Point<int32_t> to) {
                    GraphicsGL::get().draw_debug_line(
                        Point<double>(from.x() + viewx, from.y() + viewy),
                        Point<double>(to.x() + viewx, to.y() + viewy),
                        range_color);
                });
        } else if (attack.has_area()) {
            const Rectangle<int16_t> &local = attack.get_range();
            const int32_t width = local.right() - local.left();
            for (int32_t i = attack.get_area_start();
                 width > 0 && i < attack.get_area_start() + attack.get_area_count();
                 i++) {
                const Rectangle<int16_t> tile(
                    static_cast<int16_t>(local.left() + i * width),
                    static_cast<int16_t>(local.left() + (i + 1) * width),
                    local.top(),
                    local.bottom());
                draw_outline(get_world_range(tile, mirrored), range_color);
            }
        } else {
            draw_outline(get_world_range(attack.get_range(), mirrored),
                         range_color);
        }
        if (attack.has_ball()) {
            const Point<int16_t> start = get_attack_start_point(attack, flipped);
            Point<int16_t> target = get_attack_target_point(attack, flipped);
            if (attack_overlaps(attack, player_bounds, flipped)) {
                target = {
                    static_cast<int16_t>(
                        (player_bounds.left() + player_bounds.right()) / 2),
                    static_cast<int16_t>(
                        (player_bounds.top() + player_bounds.bottom()) / 2)
                };
            }
            GraphicsGL::get().draw_debug_line(
                Point<double>(start.x() + viewx, start.y() + viewy),
                Point<double>(target.x() + viewx, target.y() + viewy),
                shot_color);
        }
    }
}
#endif

bool Mob::is_in_range(const Rectangle<int16_t> &range) const {
    return active_ && range.overlaps(get_hit_bounds());
}

bool Mob::is_in_range(const AttackHitbox &range) const {
    return active_ && range.overlaps(get_hit_bounds());
}

Point<int16_t> Mob::get_head_position() const {
    Point<int16_t> position = get_position();

    return get_head_position(position);
}

Point<int16_t> Mob::get_body_position() const {
    const Rectangle<int16_t> bounds = get_local_bounds();
    const Point<int16_t> position = get_position();

    return {static_cast<int16_t>(position.x()
                                 + (bounds.left() + bounds.right()) / 2),
            static_cast<int16_t>(position.y()
                                 + (bounds.top() + bounds.bottom()) / 2)};
}

int16_t Mob::clamp_hit_y(int16_t y) const {
    const Rectangle<int16_t> bounds = animations_.at(stance_).get_bounds();
    const Point<int16_t> feet = get_position();
    const int32_t top = feet.y() + std::min(bounds.top(), bounds.bottom());
    const int32_t bottom = feet.y() + std::max(bounds.top(), bounds.bottom());
    // Screen y grows downward: the head anchor is the higher bound, the sprite bottom the
    // lower one. Only a flash above the head (a jumping shooter) is pulled down onto it.
    const int32_t head =
        std::clamp(feet.y() + animations_.at(stance_).get_head().y(), top, bottom);

    return static_cast<int16_t>(std::clamp<int32_t>(y, head, bottom));
}

int16_t Mob::clamp_hit_x(int16_t x) const {
    const Rectangle<int16_t> bounds = get_local_bounds();
    const Point<int16_t> feet = get_position();
    const int32_t left = feet.x() + std::min(bounds.left(), bounds.right());
    const int32_t right = feet.x() + std::max(bounds.left(), bounds.right());

    return static_cast<int16_t>(std::clamp<int32_t>(x, left, right));
}

const MobSkill &Mob::get_move(int32_t move_id, uint8_t level) {
    const int64_t key = (static_cast<int64_t>(move_id) << 16)
                        | (static_cast<int64_t>(level) & 0xFFFF);
    auto iter = skills_.find(key);

    if (iter == skills_.end()) {
        iter = skills_.emplace(key, MobSkill(move_id, level)).first;
    }

    return iter->second;
}

const MobSpecialAttack &Mob::get_move(int32_t move_id) const {
    auto iter = attacks_.find(move_id);

    if (iter == attacks_.end()) {
        iter = attacks_.emplace(move_id, MobSpecialAttack(id_, move_id)).first;
    }

    return iter->second;
}

Rectangle<int16_t> Mob::get_world_range(const Rectangle<int16_t> &local,
                                        bool mirrored) const {
    const int32_t left = std::min(local.left(), local.right());
    const int32_t right = std::max(local.left(), local.right());
    const int32_t top = std::min(local.top(), local.bottom());
    const int32_t bottom = std::max(local.top(), local.bottom());
    const Point<int16_t> pos = get_position();

    int32_t world_left;
    int32_t world_right;
    if (mirrored && !no_flip_) {
        world_left = pos.x() - right;
        world_right = pos.x() - left;
    } else {
        world_left = pos.x() + left;
        world_right = pos.x() + right;
    }

    return Rectangle<int16_t>(static_cast<int16_t>(world_left),
                              static_cast<int16_t>(world_right),
                              static_cast<int16_t>(pos.y() + top),
                              static_cast<int16_t>(pos.y() + bottom));
}

Point<int16_t> Mob::get_attack_target_point(const MobSpecialAttack &attack,
                                            bool flipped) const {
    const Point<int16_t> pos = get_position();
    const bool mirrored = flipped && !no_flip_;
    if (attack.is_circle()) {
        const Point<int16_t> local = attack.get_circle_center();
        const int32_t cx = pos.x() + (mirrored ? -local.x() : local.x());
        const int32_t cy = pos.y() + local.y();
        const int32_t r = attack.get_circle_radius();
        return { static_cast<int16_t>(cx + (mirrored ? r : -r)),
                 static_cast<int16_t>(cy) };
    }
    const Rectangle<int16_t> local = attack.has_range()
        ? attack.get_range()
        : Rectangle<int16_t>(-120, 120, -120, 20);
    const Rectangle<int16_t> world = get_world_range(local, mirrored);
    const int32_t x = mirrored ? world.right() : world.left();
    const int32_t y = (world.top() + world.bottom()) / 2;

    return { static_cast<int16_t>(x), static_cast<int16_t>(y) };
}

Point<int16_t> Mob::get_attack_start_point(const MobSpecialAttack &attack,
                                           bool flipped) const {
    if (attack.has_ball_start()) {
        const Point<int16_t> offset = attack.get_ball_start();
        Point<int16_t> start = get_position();
        start.shift_x(flipped ? -offset.x() : offset.x());
        start.shift_y(offset.y());
        return start;
    }
    return get_body_position();
}

AttackHitbox Mob::get_attack_hitbox(const MobSpecialAttack &attack,
                                    bool mirrored) const {
    const Point<int16_t> pos = get_position();
    const bool flip = mirrored && !no_flip_;
    if (attack.is_circle()) {
        if (!attack.has_cone()) {
            return AttackHitbox(get_world_range(attack.get_range(), mirrored));
        }
        const Point<int16_t> local = attack.get_circle_center();
        const int32_t reach =
            std::max<int32_t>(0, attack.get_circle_radius() - local.x());
        const int32_t far_x = flip ? pos.x() + reach : pos.x() - reach;
        const int16_t half_height = attack.get_cone_half_height();
        const int16_t top = static_cast<int16_t>(pos.y() - half_height);
        const int16_t bottom = static_cast<int16_t>(pos.y() + half_height);
        const Rectangle<int16_t> range(
            static_cast<int16_t>(std::min<int32_t>(pos.x(), far_x)),
            static_cast<int16_t>(std::max<int32_t>(pos.x(), far_x)),
            top,
            bottom);
        return AttackHitbox::cone_with_rectangular_tail(
            range, pos, !flip, attack.get_cone_taper());
    }

    const Rectangle<int16_t> local = attack.has_range()
        ? attack.get_range()
        : Rectangle<int16_t>(-120, 120, -120, 20);
    return AttackHitbox(get_world_range(local, mirrored));
}

bool Mob::attack_overlaps(const MobSpecialAttack &attack,
                          const Rectangle<int16_t> &target,
                          bool mirrored) const {
    if (attack.is_circle()) {
        return get_attack_hitbox(attack, mirrored).overlaps(target);
    }

    if (attack.has_area()) {
        const Rectangle<int16_t> &local = attack.get_range();
        const int32_t left = local.left();
        const int32_t right = local.right();
        const int32_t width = right - left;
        if (width <= 0) {
            return false;
        }
        for (int32_t i = attack.get_area_start();
             i < attack.get_area_start() + attack.get_area_count();
             i++) {
            const Rectangle<int16_t> tile(
                static_cast<int16_t>(left + i * width),
                static_cast<int16_t>(left + (i + 1) * width),
                local.top(),
                local.bottom());
            if (get_world_range(tile, mirrored).overlaps(target)) {
                return true;
            }
        }
        return false;
    }

    return get_attack_hitbox(attack, mirrored).overlaps(target);
}

void Mob::play_attack_use(const MobSpecialAttack &attack) {
    attack.play_use_sound();
    attack.apply_use_warning(*this);

    const int32_t delay = attack.get_effect_after();
    if (delay <= 0) {
        attack.apply_use_effects(*this);
        return;
    }
    pending_use_effects_.push_back({ false, attack.get_id(), 0, delay });
}

void Mob::play_skill_use(const MobSkill &skill) {
    int32_t delay = 0;
    for (const auto &entry : skill_entries_) {
        if (entry.skill_id != skill.get_id()) {
            continue;
        }
        delay = entry.effect_after;
        if (entry.level == skill.get_level()) {
            break;
        }
    }

    if (delay <= 0) {
        skill.apply_useeffects(*this);
        return;
    }
    pending_use_effects_.push_back(
        { true, skill.get_id(), skill.get_level(), delay });
}

void Mob::update_pending_use_effects() {
    if (pending_use_effects_.empty()) {
        return;
    }
    if (!is_alive() || dying_ || dead_) {
        pending_use_effects_.clear();
        return;
    }

    for (auto it = pending_use_effects_.begin();
         it != pending_use_effects_.end();) {
        it->delay_ms -= Constants::TIMESTEP;
        if (it->delay_ms > 0) {
            ++it;
            continue;
        }

        const PendingUseEffect pending = *it;
        it = pending_use_effects_.erase(it);
        if (pending.skill) {
            get_move(pending.id, pending.level).apply_useeffects(*this);
        } else {
            get_move(pending.id).apply_use_effects(*this);
        }
    }
}

void Mob::update_active_action(bool aniend) {
    (void)aniend;
    if (active_action_ == ActiveAction::NONE) {
        return;
    }

    if (!is_alive() || dying_ || dead_ || !control_ || !aggro_
        || is_frozen() || is_stunned() || is_webbed() || is_sealed()
        || is_skill_sealed()) {
        cancel_active_action();
        return;
    }

    active_elapsed_ms_ += Constants::TIMESTEP;

    if (active_action_ == ActiveAction::ATTACK) {
        if (!active_impact_done_ && active_elapsed_ms_ >= active_impact_ms_) {
            apply_active_attack_impact();
        }
        if (active_elapsed_ms_ >= active_duration_ms_) {
            finish_active_action();
            active_recovery_ms_ = Constants::MOB_ACTIVE_ACTION_RECOVERY_MS;
        }
    } else if (active_elapsed_ms_ >= active_duration_ms_) {
        finish_active_action();
        active_recovery_ms_ = Constants::MOB_ACTIVE_ACTION_RECOVERY_MS;
    }
}

bool Mob::try_start_active_action() {
    if (active_action_ != ActiveAction::NONE || !control_ || !aggro_
        || !is_alive() || dying_ || dead_ || not_attack_
        || active_recovery_ms_ > 0) {
        return false;
    }
    if (is_frozen() || is_stunned() || is_webbed() || is_sealed()
        || is_skill_sealed()) {
        return false;
    }
    if (stance_ != Stance::STAND && stance_ != Stance::MOVE) {
        return false;
    }
    if (!phobj_.onground && !can_fly_) {
        return false;
    }

    Player &player = Stage::get().get_player();
    if (player.is_invincible()) {
        return false;
    }

    if (try_start_active_skill()) {
        return true;
    }
    return try_start_active_attack();
}

bool Mob::try_start_active_skill() {
    if (skill_entries_.empty()) {
        return false;
    }

    Player &player = Stage::get().get_player();
    const Rectangle<int16_t> player_bounds = player.get_hurt_bounds();
    const int32_t hpp = has_hp_percent_ ? hp_percent_ : 100;

    std::vector<size_t> eligible;
    eligible.reserve(skill_entries_.size());

    for (size_t i = 0; i < skill_entries_.size(); i++) {
        const SkillEntry &entry = skill_entries_[i];
        if (skill_cooldowns_.find(entry.skill_id) != skill_cooldowns_.end()) {
            continue;
        }

        const MobSkill &skill = get_move(entry.skill_id, static_cast<uint8_t>(entry.level));
        if (mp_ < skill.get_mp_con()) {
            continue;
        }
        if (hpp > skill.get_hp_threshold()) {
            continue;
        }
        if (skill.is_buff() && buff_active_) {
            continue;
        }
        if (skill.is_targeted()) {
            Rectangle<int16_t> range = skill.has_range()
                ? get_world_range(skill.get_range(), false)
                : get_world_range(Rectangle<int16_t>(-400, 400, -300, 150), false);
            if (!range.overlaps(player_bounds)) {
                continue;
            }
        }
        eligible.push_back(i);
    }

    if (eligible.empty()) {
        return false;
    }

    const size_t pick = static_cast<size_t>(
        randomizer_.next_int(static_cast<int32_t>(eligible.size())));
    const SkillEntry &entry = skill_entries_[eligible[pick]];
    const MobSkill &skill = get_move(entry.skill_id, static_cast<uint8_t>(entry.level));
    start_active_skill(entry, skill);
    return true;
}

void Mob::start_active_skill(const SkillEntry &entry, const MobSkill &skill) {
    Player &player = Stage::get().get_player();
    flip_ = player.get_position().x() > phobj_.crnt_x();

    const int64_t key = (static_cast<int64_t>(entry.skill_id) << 16)
                        | (entry.level & 0xFFFF);
    auto iter = skill_stands_.find(key);
    if (iter != skill_stands_.end()) {
        animations_[Stance::SKILL] = iter->second;
    } else {
        animations_[Stance::SKILL] = animations_[Stance::STAND];
    }
    animations_[Stance::SKILL].reset();
    set_stance(Stance::SKILL);

    if (skill.is_buff() && !buff_active_) {
        give_buff(skill.get_buff());
    }
    play_skill_use(skill);

    phobj_.hforce = 0.0;
    phobj_.hspeed = 0.0;
    if (can_fly_) {
        phobj_.vforce = 0.0;
    }

    int32_t animation_time =
        static_cast<int32_t>(animations_[Stance::SKILL].get_total_delay());
    if (animation_time <= 0) {
        animation_time = 600;
    }

    active_action_ = ActiveAction::SKILL;
    active_elapsed_ms_ = 0;
    active_impact_ms_ = 0;
    active_duration_ms_ = animation_time;
    active_impact_done_ = true;
    active_id_ = entry.skill_id;
    active_level_ = entry.level;
    active_damage_ = 0;
    active_magic_ = false;

    mp_ = std::max(0, mp_ - skill.get_mp_con());

    const int32_t action_slot = entry.action > 0 ? entry.action : 1;
    const int8_t action = static_cast<int8_t>(
        42 + (action_slot - 1) * 2 + (flip_ ? 0 : 1));
    update_movement(1,
                    1,
                    action,
                    static_cast<int8_t>(entry.skill_id),
                    static_cast<int8_t>(entry.level),
                    0);

    int32_t cooldown = skill.get_interval_ms() > 0
        ? skill.get_interval_ms() + 150
        : std::max(animation_time + 150, 1000);
    skill_cooldowns_[entry.skill_id] = cooldown;
    counter_ = 0;
    sync_counter_ = 0;
}

bool Mob::try_start_active_attack() {
    if (attack_stands_.empty()) {
        return false;
    }

    const Player &player = Stage::get().get_player();
    const Rectangle<int16_t> player_bounds = player.get_hurt_bounds();
    const bool face_right = player.get_position().x() > phobj_.crnt_x();

    std::vector<int32_t> eligible;
    eligible.reserve(attack_stands_.size());

    for (const auto &entry : attack_stands_) {
        const int32_t attack_id = entry.first;
        if (attack_cooldowns_.find(attack_id) != attack_cooldowns_.end()) {
            continue;
        }
        const MobSpecialAttack &attack = get_move(attack_id);
        if (mp_ < attack.get_con_mp()) {
            continue;
        }
        if (!attack_overlaps(attack, player_bounds, face_right)) {
            continue;
        }
        eligible.push_back(attack_id);
    }

    if (eligible.empty()) {
        return false;
    }

    const int32_t attack_id =
        eligible[static_cast<size_t>(randomizer_.next_int(
            static_cast<int32_t>(eligible.size())))];
    return start_active_attack(attack_id, get_move(attack_id));
}

bool Mob::start_active_attack(int32_t attack_id, const MobSpecialAttack &attack) {
    auto stand = attack_stands_.find(attack_id);
    if (stand == attack_stands_.end()) {
        return false;
    }

    Player &player = Stage::get().get_player();
    flip_ = player.get_position().x() > phobj_.crnt_x();

    if (!attack_overlaps(attack, player.get_hurt_bounds(), flip_)) {
        return false;
    }

    active_has_shot_ = false;
    if (attack.has_ball()) {
        const MobCombat::ProjectilePlan plan =
            Stage::get().get_mob_combat().plan_attack_projectile(
                *this, attack, true);
        active_shot_start_ = plan.start;
        active_shot_target_ = plan.target;
        active_has_shot_ = true;
    }

    animations_[Stance::SKILL] = stand->second;
    animations_[Stance::SKILL].reset();
    set_stance(Stance::SKILL);
    play_attack_use(attack);

    phobj_.hforce = 0.0;
    phobj_.hspeed = 0.0;
    if (can_fly_) {
        phobj_.vforce = 0.0;
    }

    int32_t animation_time =
        static_cast<int32_t>(animations_[Stance::SKILL].get_total_delay());
    if (animation_time <= 0) {
        animation_time = 600;
    }
    int32_t impact_time = attack.get_attack_after();
    if (impact_time <= 0) {
        impact_time = animation_time / 2;
    }
    const int32_t duration_time = std::max(animation_time, impact_time);
    if (duration_time <= 0) {
        return false;
    }

    int32_t base_damage = attack.is_magic()
        ? attack.get_mad_damage()
        : attack.get_pad_damage();
    if (base_damage <= 0) {
        base_damage = attack.is_magic()
            ? attack.get_pad_damage()
            : attack.get_mad_damage();
    }
    if (base_damage <= 0) {
        base_damage = attack.is_magic() ? matk_ : watk_;
    }
    if (base_damage <= 0) {
        base_damage = std::max(matk_, watk_);
    }
    if (base_damage <= 0) {
        base_damage = 1;
    }

    const int32_t min_damage = std::max(1, base_damage * 8 / 10);
    active_damage_ = randomizer_.next_int(min_damage, base_damage + 1);

    active_action_ = ActiveAction::ATTACK;
    active_elapsed_ms_ = 0;
    active_impact_ms_ = impact_time;
    active_duration_ms_ = duration_time;
    active_id_ = attack_id;
    active_level_ = attack.get_level();
    active_magic_ = attack.is_magic();
    // A projectile attack's damage lands on contact in MobCombat; its impact timer is the WZ
    // `attackAfter` release frame, where the ball leaves the mouth and starts flying.
    active_impact_done_ = false;

    mp_ = std::max(0, mp_ - attack.get_con_mp());

    const int8_t action = static_cast<int8_t>(
        24 + (attack_id - 1) * 2 + (flip_ ? 0 : 1));
    update_movement(1, 1, action, 0, 0, 0);

    attack_cooldowns_[attack_id] = duration_time + 150;
    counter_ = 0;
    sync_counter_ = 0;
    return true;
}

MobAttack Mob::build_active_attack() const {
    MobAttack attack(active_damage_,
                     get_position(),
                     id_,
                     oid_,
                     false,
                     true,
                     accuracy_,
                     static_cast<int16_t>(level_));
    attack.type = active_magic_ ? Attack::Type::MAGIC : Attack::Type::CLOSE;
    attack.watk = active_damage_;
    attack.matk = active_magic_ ? active_damage_ : 0;
    attack.index = static_cast<int8_t>(active_id_ - 1);
    return attack;
}

void Mob::apply_active_attack_impact() {
    if (active_action_ != ActiveAction::ATTACK || active_impact_done_) {
        return;
    }
    active_impact_done_ = true;

    if (!is_alive() || dying_ || dead_ || !control_ || !aggro_) {
        return;
    }

    const MobSpecialAttack &special = get_move(active_id_);
    if (special.has_ball()) {
        // The ball leaves at the release frame along the path fixed when the action started;
        // a player who moved out of it during the charge is simply missed.
        const MobAttack attack = build_active_attack();
        MobCombat::ProjectilePlan plan { active_shot_start_, active_shot_target_ };
        if (!active_has_shot_) {
            plan = Stage::get().get_mob_combat().plan_attack_projectile(
                *this, special, true);
        }
        Stage::get().get_mob_combat().show_attack_projectile(
            special, &attack, plan);
        return;
    }

    Player &player = Stage::get().get_player();
    if (player.is_invincible()) {
        return;
    }
    if (!attack_overlaps(special, player.get_hurt_bounds(), flip_)) {
        return;
    }

    const int32_t hits = special.has_area()
        ? std::max<int32_t>(1, special.get_attack_count())
        : 1;
    MobAttack attack = build_active_attack();
    bool landed = false;
    for (int32_t i = 0; i < hits; i++) {
        if (player.is_dead()) {
            break;
        }
        MobAttackResult result = player.damage(attack);
        if (result.damage > 0) {
            landed = true;
        }
        TakeDamagePacket(result, static_cast<int8_t>(result.index)).dispatch();
    }
    if (landed && special.has_hit()) {
        player.show_effect(special.get_hit(),
                           player.get_look().get_navel(),
                           0,
                           flip_,
                           EFFECT_KEY_HIT);
    }
    special.get_char_dam_sound().play();
}

void Mob::finish_active_action() {
    active_action_ = ActiveAction::NONE;
    active_elapsed_ms_ = 0;
    active_impact_ms_ = 0;
    active_duration_ms_ = 0;
    active_impact_done_ = false;
    active_id_ = 0;
    active_level_ = 0;
    active_damage_ = 0;
    active_magic_ = false;
    active_has_shot_ = false;
    active_shot_start_ = {};
    active_shot_target_ = {};

    if (stance_ == Stance::SKILL) {
        set_stance(Stance::STAND);
    }
}

void Mob::cancel_active_action() {
    if (active_action_ == ActiveAction::NONE) {
        return;
    }
    pending_use_effects_.clear();
    finish_active_action();
}
}  // namespace ms