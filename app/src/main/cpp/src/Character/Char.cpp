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
#include "Char.h"

#include <algorithm>
#include <android/log.h>
#include <cmath>
#include <imgwz/wz.hpp>
#include <unordered_map>
#include <utility>

#include "../Data/SkillData.h"
#include "../Data/WeaponData.h"
#include "SkillId.h"

namespace ms {
namespace {
// 能量获得's ground ring plays once at the feet when the gauge reaches full.
constexpr uint32_t ENERGY_CHARGE_RING_KEY = 0x51100001;

// Coin-specific tuning; the shared controller does not depend on its sprite or buff.
constexpr CompanionFollow::Config MAGNET_FOLLOW_CONFIG {
    40.0,                      // initial horizontal offset
    -32.0,                     // floating height relative to the owner
    Constants::PET_FLY_ACCEL,  // horizontal drive
    50.0,                      // follow dead zone
    80.0,                      // hard horizontal leash
    0.22                       // vertical smoothing time constant, in seconds
};

// 影分身's silhouettes are authored in the skill archive, one numbered run per stance. The
// clone does not wear the caster's equipment; it replays these frames off the look's clock.
const Animation &shadow_partner_animation(Stance::Id stance) {
    static std::unordered_map<int32_t, Animation> cache;

    const int32_t key = static_cast<int32_t>(stance);
    auto iter = cache.find(key);

    if (iter != cache.end()) {
        return iter->second;
    }

    img::node special =
        img::wz::skill["411.img"]["skill"]["4111002"]["special"];
    img::node src = special[Stance::names[stance]];

    if (src.size() == 0) {
        src = special["stand1"];
    }

    return cache.emplace(key, Animation(src)).first->second;
}

// 武装 (5221006) carries a paired use effect: `effect` is the flash/summon and `effect0` the
// light burst that starts after its blank lead-in. The skill plays both in step on cast;
// dismissing the battleship replays the same pair from the start.
const Animation &battleship_effect_animation() {
    static const Animation effect =
        Animation(img::wz::skill["522.img"]["skill"]["5221006"]["effect"]);
    return effect;
}

const Animation &battleship_effect0_animation() {
    static const Animation effect =
        Animation(img::wz::skill["522.img"]["skill"]["5221006"]["effect0"]);
    return effect;
}

const char *morph_stance_name(Stance::Id stance) {
    switch (stance) {
        case Stance::WALK1:
        case Stance::WALK2: return "walk";
        case Stance::JUMP: return "jump";
        case Stance::FLY: return "fly";
        case Stance::PRONE:
        case Stance::PRONESTAB: return "prone";
        case Stance::SIT: return "sit";
        case Stance::LADDER: return "ladder";
        case Stance::ROPE: return "rope";
        default: return "stand";
    }
}

bool morph_is_superman(int32_t morph_id) {
    std::string stem = std::to_string(morph_id);
    while (stem.size() < 4) {
        stem.insert(stem.begin(), '0');
    }

    return img::wz::morph[stem + ".img"]["info"]["superman"].get_bool();
}

bool morph_has_animation(int32_t morph_id, const std::string &track) {    static std::unordered_map<std::string, bool> cache;

    const std::string key = std::to_string(morph_id) + "/" + track;
    auto iter = cache.find(key);
    if (iter != cache.end()) {
        return iter->second;
    }

    std::string stem = std::to_string(morph_id);
    while (stem.size() < 4) {
        stem.insert(stem.begin(), '0');
    }

    const bool exists = img::wz::morph[stem + ".img"][track].size() > 0;
    cache.emplace(key, exists);
    return exists;
}

const Animation &morph_animation_source(int32_t morph_id,
                                        const std::string &stance) {
    static std::unordered_map<std::string, Animation> cache;

    const std::string key = std::to_string(morph_id) + "/" + stance;
    auto iter = cache.find(key);
    if (iter != cache.end()) {
        return iter->second;
    }

    std::string stem = std::to_string(morph_id);
    while (stem.size() < 4) {
        stem.insert(stem.begin(), '0');
    }

    img::node root = img::wz::morph[stem + ".img"];
    img::node src = root[stance];
    if (src.size() == 0) {
        src = root["stand"];
    }
    return cache.emplace(key, Animation(src)).first->second;
}

// Time the dismiss effect takes to play through frame 5, at its authored rate; the mount
// detaches when that frame finishes, mirroring how boarding waits for `effect` frame 5 too.
uint16_t battleship_leave_delay_ms() {
    static const uint16_t delay = [] {
        img::node node =
            img::wz::skill["522.img"]["skill"]["5221006"]["effect"];
        uint16_t total = 0;
        for (int frame = 0; frame <= 5; ++frame) {
            int64_t frame_delay =
                node[std::to_string(frame)]["delay"].get_integer(0);
            total += static_cast<uint16_t>(frame_delay > 0 ? frame_delay : 100);
        }
        return total;
    }();
    return delay;
}
}  // namespace

Char::Char(int32_t o, const CharLook &lk, const std::string &name) :
    MapObject(o),
    look_(lk),
    name_label_(Text(Text::Font::A13M,
                      Text::Alignment::CENTER,
                      Color::Name::WHITE,
                      Text::Background::NAMETAG,
                      name)) {
    img::node hang = img::wz::effect["PetEff.img"]["Basic"]["hang"];
    if (hang) {
        pet_hang_effect_ = Animation(hang);
    }
}

void Char::draw(double viewx, double viewy, float alpha) const {
    Point<int16_t> absp = phobj_.get_absolute(viewx, viewy, alpha);

    effects_.drawbelow(absp, alpha);
    recurring_effects_.drawbelow(absp, alpha);

    // Draw before the body so the coin sits behind the character, like a far-side summon.
    magnet_.draw(viewx, viewy, alpha);

    // The chair a seated character sits on stands behind the whole look; its effect node carries
    // z = -1. The anchor lifts the sprite so its legs meet the ground line at absp.
    if (chair_itemid_ != 0 && is_sitting()) {
        chair_anim_.draw(
            DrawArgument(Point<int16_t>(absp.x(), absp.y() - 51), facing_right_,
                         leave_opacity_),
            alpha);
    }

    // Boarding fade: the summoned ship and its rider ramp in together. Dismissing fades the
    // ship body itself out over the wait for effect frame 5.
    const float mount_opacity =
        mount_fade_ms_ > 0
            ? 1.0f - static_cast<float>(mount_fade_ms_)
                         / static_cast<float>(Constants::BATTLESHIP_MOUNT_FADE_MS)
            : 1.0f;
    float ship_opacity = mount_opacity;
    if (mount_dismiss_pending_) {
        const uint16_t dismiss_total = battleship_leave_delay_ms();
        ship_opacity *= static_cast<float>(mount_dismiss_ms_)
                        / static_cast<float>(dismiss_total > 0 ? dismiss_total : 1);
    }
    ship_opacity *= leave_opacity_;

    const float flash_opacity = [&] {
        if (flash_vanish_ms_ > 0) {
            return 0.0f;
        }
        if (flash_fade_ms_ > 0 && flash_fade_total_ms_ > 0) {
            return 1.0f - static_cast<float>(flash_fade_ms_)
                              / static_cast<float>(flash_fade_total_ms_);
        }
        return 1.0f;
    }();
    const bool body_vanished = flash_opacity <= 0.0f;

    if (mount_.is_drawable() && !body_vanished) {
        mount_.draw_rear(DrawArgument(absp, facing_right_,
                                      ship_opacity * flash_opacity));
    }

    if (!body_vanished && (shadow_partner_ || shadow_fade_ms_ > 0)) {
        // 影分身 is its own art set (Skill.wz/411.img/4111002/special), a dark silhouette
        // with one run per stance. It shares the caster's stance frame, so the clone copies
        // every walk and attack swing on the same frame.
        const Point<int16_t> offset {
            static_cast<int16_t>(std::lround(shadow_x_)),
            static_cast<int16_t>(std::lround(shadow_y_))
        };
        // Dim out while fading in after cast (or while fading out after the buff ends).
        const float opacity =
            shadow_partner_
                ? (shadow_fade_in_ms_ > 0
                       ? 1.0f - static_cast<float>(shadow_fade_in_ms_)
                                    / static_cast<float>(Constants::SHADOW_PARTNER_FADE_MS)
                       : 1.0f)
                : static_cast<float>(shadow_fade_ms_)
                      / static_cast<float>(Constants::SHADOW_PARTNER_FADE_MS);
        shadow_partner_animation(look_.get_stance())
            .draw_frame(look_.get_frame(),
                        DrawArgument(absp + offset, facing_right_,
                                     opacity * leave_opacity_ * flash_opacity));
    }

    Color color;

    if (hit_reaction_) {
        float phi = hit_reaction_.alpha() * 30;
        float rgb = 0.9f - 0.5f * std::abs(std::sin(phi));

        color = Color(rgb, rgb, rgb, 1.0f);
    } else {
        color = Color::Code::CWHITE;
    }

    if (mount_opacity < 1.0f) {
        color = Color(color.r(), color.g(), color.b(), color.a() * mount_opacity);
    }

    if (stealth_opacity_ < 1.0f) {
        color = Color(color.r(), color.g(), color.b(), color.a() * stealth_opacity_);
    }

    if (leave_opacity_ < 1.0f) {
        color = Color(color.r(), color.g(), color.b(), color.a() * leave_opacity_);
    }

    if (flash_opacity < 1.0f) {
        color = Color(color.r(), color.g(), color.b(), color.a() * flash_opacity);
    }

    Point<int16_t> lookpos = absp;
    if (mount_.is_drawable()) {
        // Seat the rider so its navel meets the mount frame's map/navel point;
        // the horizontal offset mirrors with the facing like both sprites do.
        const Point<int16_t> mount_navel = mount_.get_navel();
        const Point<int16_t> char_navel = look_.get_navel();
        const int16_t offset_x =
            static_cast<int16_t>(mount_navel.x() - char_navel.x());
        lookpos += Point<int16_t>(
            static_cast<int16_t>(facing_right_ ? -offset_x : offset_x),
            static_cast<int16_t>(mount_navel.y() - char_navel.y()));
    }

    const bool morphed = morph_id_ != 0;
    const float morph_progress =
        morph_fade_ms_ > 0
            ? 1.0f - static_cast<float>(morph_fade_ms_)
                         / static_cast<float>(Constants::MORPH_FADE_MS)
            : 1.0f;

    if (body_vanished) {
        // 闪身 mid-dash: the body is gone until the reappear timer runs out.
    } else if (morphed) {
        Point<int16_t> mpos = lookpos;
        mpos.set_y(static_cast<int16_t>(mpos.y() + morph_offset_y_));

        if (morph_fade_ms_ > 0) {
            const Color old_color(color.r(), color.g(), color.b(),
                                  color.a() * (1.0f - morph_progress));
            look_.draw(DrawArgument(lookpos, old_color), alpha);
            morph_anim_.draw(DrawArgument(mpos, facing_right_,
                                          leave_opacity_ * flash_opacity)
                                 + morph_progress,
                             alpha);
        } else {
            morph_anim_.draw(DrawArgument(mpos, facing_right_,
                                          leave_opacity_ * flash_opacity),
                             alpha);
        }
    } else if (morph_fading_out_ && morph_fade_ms_ > 0) {
        const Color restored_color(color.r(), color.g(), color.b(),
                                   color.a() * morph_progress);
        look_.draw(DrawArgument(lookpos, restored_color), alpha);

        Point<int16_t> mpos = lookpos;
        mpos.set_y(static_cast<int16_t>(mpos.y() + morph_fade_out_offset_y_));
        morph_fade_out_anim_.draw(DrawArgument(mpos, facing_right_,
                                                leave_opacity_ * flash_opacity)
                                      + (1.0f - morph_progress),
                                  alpha);
    } else {
        look_.draw(DrawArgument(lookpos, color), alpha);
    }

    if (mount_.is_drawable() && !body_vanished) {
        mount_.draw_front(DrawArgument(absp, facing_right_,
                                       ship_opacity * flash_opacity));
    }

    if (!body_vanished && !morphed) {
        after_image_.draw(look_.get_frame(),
                          DrawArgument(lookpos, facing_right_,
                                       leave_opacity_ * flash_opacity),
                          alpha);

        if (iron_body_) {
            float ibalpha = iron_body_.alpha();
            float scale = 1.0f + ibalpha;
            float opacity = (1.0f - ibalpha) * flash_opacity;

            look_.draw(DrawArgument(lookpos, scale, scale, opacity), alpha);
        }
    }

    if (!body_vanished) {
        energy_charge_.draw_aura(lookpos, facing_right_, alpha);
        combo_orbs_.draw(lookpos, leave_opacity_ * flash_opacity);
    }

    int active_pets = 0;
    bool pets_hanging = false;
    for (const auto &pet : pets_) {
        if (pet.get_itemid()) {
            ++active_pets;
            if (active_pets == 1) {
                pets_hanging = pet.get_stance() == PetLook::Stance::HANG;
            }
        }
    }

    const bool multi_pet_hang = active_pets > 1 && pets_hanging;
    if (multi_pet_hang) {
        pet_hang_effect_.draw(
            DrawArgument(absp, facing_right_, leave_opacity_), alpha);
        for (const auto &pet : pets_) {
            if (pet.get_itemid()) {
                pet.draw_warp_overlay(viewx, viewy, alpha);
            }
        }
    } else {
        for (const auto &pet : pets_) {
            if (pet.get_itemid()) {
                pet.draw(viewx, viewy, alpha, leave_opacity_);
            }
        }
    }

    for (const auto &pet : pet_ghosts_) {
        pet.draw(viewx, viewy, alpha, leave_opacity_);
    }

    // If ever changing code for namelabel confirm placements with map 10000
    name_label_.draw_layered(
        DrawArgument(absp + Point<int16_t>(0, -4), leave_opacity_));

    effects_.drawabove(absp, alpha);
    recurring_effects_.drawabove(absp, alpha);

    for (const auto &number : damage_numbers_) {
        number.draw(viewx, viewy, alpha);
    }
}

void Char::draw_chat_balloon(double viewx, double viewy, float alpha) const {
    Point<int16_t> absp = phobj_.get_absolute(viewx, viewy, alpha);
    chat_balloon_.draw(absp - Point<int16_t>(0, 85));

    for (const auto &pet : pets_) {
        if (pet.get_itemid()) {
            pet.draw_chat_balloon(viewx, viewy, alpha);
        }
    }
}

void Char::draw_preview(Point<int16_t> position, float alpha) const {
    // The card avatar draws through the same look the map character wears, so an equipment
    // change shows on the card immediately. A snapshot copy taken at construction went stale
    // until the next relog. The idle stand frames and blinking come from that look's own
    // animation state; alpha is the simulation interpolation fraction, same as the map draw.
    // Artwork convention (verified in-game): the unmirrored canvas faces LEFT; a net
    // xscale of -1 (mirrored) faces RIGHT. The card always shows the right-facing figure.
    //
    // Centring uses one fixed reference pose, not the live stance/frame. The mirrored
    // (right-facing) artwork's centre sits at -center_x from the foot anchor, so the anchor
    // is pushed right by that offset. Measuring it per live frame rocked the whole avatar
    // by up to ~24 px while the map character attacked (swingO1 frames resolve to
    // 0 / -7 / -24), which made the card visibly jitter during darts and other attacks.
    // The pose itself still animates freely around this planted anchor, as it does on the map.
    Stance::Id anchor = look_.get_equips().adjust_stance(Stance::Id::STAND1);
    if (const Body *body = look_.get_body()) {
        position += Point<int16_t>(
            static_cast<int16_t>(body->get_center_x(anchor, 0)), 0);
    }
    if (Stance::is_climbing(look_.get_stance())) {
        // A rope/ladder pose is back-facing artwork; on the card it reads as a turned-away
        // figure. Show the weapon-adjusted idle stand facing right instead, breathing on
        // the card's own clock (update_preview), so the map look's state is untouched.
        look_.draw(position, true, anchor, Expression::Id::DEFAULT, preview_frame_);
        return;
    }
    // Force the right-facing (mirrored, net xscale -1) artwork regardless of which way the
    // map character faces; stance, frame and expression still come live from the look, so
    // actions and faces stay in sync. force_flip also suppresses per-frame action flips (e.g.
    // 光速拳 frame 23) so the card does not blink mirrored for a single frame.
    look_.draw(DrawArgument(position), alpha, true);
}

void Char::update_preview() {
    // Only the climbing card pose runs this clock: the idle stand breathes through its
    // ping-pong frames at the artwork's own delays, independent of the climbing animation.
    if (!Stance::is_climbing(look_.get_stance())) {
        preview_frame_ = 0;
        preview_elapsed_ = 0;
        return;
    }
    Stance::Id stand = look_.get_equips().adjust_stance(Stance::Id::STAND1);
    preview_elapsed_ += Constants::TIMESTEP;
    uint16_t delay = look_.get_delay(stand, preview_frame_);
    if (preview_elapsed_ >= delay) {
        preview_elapsed_ -= delay;
        preview_frame_ = look_.getnextframe(stand, preview_frame_);
    }
}

bool Char::update(const Physics &physics, float speed) {
    damage_numbers_.remove_if(
        [](DamageNumber &number) { return number.update(); });

    effects_.update();
    recurring_effects_.update();
    energy_charge_.update();
    combo_orbs_.update();

    if (chair_itemid_ != 0) {
        chair_anim_.update();
    }

    magnet_.update(physics, get_position(), is_climbing(), companion_layout_);

    if (shadow_partner_) {
        // Ease toward the pose's spot at a fixed time constant, so a turn slides the clone
        // across the character and stepping onto a rope slides it down instead of snapping.
        const Point<int16_t> target = shadow_partner_target();
        const float factor = std::min(
            1.0f, static_cast<float>(Constants::TIMESTEP)
                      / Constants::SHADOW_PARTNER_SLIDE_MS);
        shadow_x_ += (static_cast<float>(target.x()) - shadow_x_) * factor;
        shadow_y_ += (static_cast<float>(target.y()) - shadow_y_) * factor;
        if (shadow_fade_in_ms_ > 0) {
            shadow_fade_in_ms_ = shadow_fade_in_ms_ > Constants::TIMESTEP
                                     ? static_cast<uint16_t>(shadow_fade_in_ms_ - Constants::TIMESTEP)
                                     : 0;
        }
    } else if (shadow_fade_ms_ > 0) {
        // The clone stays put while it fades; there is no buff left to follow the pose.
        shadow_fade_ms_ = shadow_fade_ms_ > Constants::TIMESTEP
                              ? static_cast<uint16_t>(shadow_fade_ms_ - Constants::TIMESTEP)
                              : 0;
    }

    chat_balloon_.update();
    invincible_.update();
    hit_reaction_.update();
    iron_body_.update();

    const float stealth_target =
        stealth_ ? Constants::STEALTH_OPACITY : 1.0f;
    if (stealth_opacity_ != stealth_target) {
        const float step =
            static_cast<float>(Constants::TIMESTEP)
            * (1.0f - Constants::STEALTH_OPACITY)
            / static_cast<float>(Constants::STEALTH_FADE_MS);
        stealth_opacity_ = stealth_target > stealth_opacity_
                               ? std::min(stealth_target, stealth_opacity_ + step)
                               : std::max(stealth_target, stealth_opacity_ - step);
    }

    if (flash_vanish_ms_ > 0) {
        if (flash_vanish_ms_ > Constants::TIMESTEP) {
            flash_vanish_ms_ = static_cast<uint16_t>(flash_vanish_ms_ - Constants::TIMESTEP);
        } else {
            flash_vanish_ms_ = 0;
            flash_fade_ms_ = flash_fade_total_ms_;
        }
    } else if (flash_fade_ms_ > 0) {
        flash_fade_ms_ = flash_fade_ms_ > Constants::TIMESTEP
                             ? static_cast<uint16_t>(flash_fade_ms_ - Constants::TIMESTEP)
                             : 0;
    }

    if (morph_fade_ms_ > 0) {
        morph_fade_ms_ = morph_fade_ms_ > Constants::TIMESTEP
                             ? static_cast<uint16_t>(morph_fade_ms_ - Constants::TIMESTEP)
                             : 0;
        if (morph_fade_ms_ == 0) {
            morph_fading_out_ = false;
        }
    }

    if (mount_fade_ms_ > 0) {
        mount_fade_ms_ = mount_fade_ms_ > Constants::TIMESTEP
                             ? static_cast<uint16_t>(mount_fade_ms_ - Constants::TIMESTEP)
                             : 0;
    }

    if (mount_dismiss_pending_) {
        if (mount_dismiss_ms_ > Constants::TIMESTEP) {
            mount_dismiss_ms_ -= Constants::TIMESTEP;
        } else {
            clear_mount();
        }
    }

    // Hold the hit expression (the F1 face) for the whole hit window. CharLook reverts a
    // non-default expression after one animation cycle, so re-applying it every frame keeps the
    // face visible while the character flashes. Only damage actually taken sets hit_reaction_,
    // via show_damage; a miss shows no hit face.
    if (hit_reaction_) {
        look_.set_expression(Expression::Id::HIT);
    }

    int active_pets = 0;
    for (const auto &pet : pets_) {
        if (pet.get_itemid()) {
            ++active_pets;
        }
    }

    if (active_pets > 1 && is_climbing()) {
        pet_hang_effect_.update();
    } else {
        pet_hang_effect_.reset();
    }

    int pet_rank = 0;
    for (auto &pet : pets_) {
        if (pet.get_itemid()) {
            switch (state_) {
                case State::LADDER:
                case State::ROPE: pet.set_stance(PetLook::Stance::HANG); break;
                case State::SWIM: pet.set_stance(PetLook::Stance::FLY); break;
                default:
                    if (pet.get_stance() == PetLook::Stance::HANG
                        || pet.get_stance() == PetLook::Stance::FLY) {
                        pet.set_stance(PetLook::Stance::STAND);
                    }

                    break;
            }

            int16_t offset_x = 0;
            int16_t formation_stop = 0;
            if (active_pets > 1) {
                const int dir = facing_right_ ? 1 : -1;
                const int slot = pet_rank == 0 ? 1 : -pet_rank;
                offset_x = static_cast<int16_t>(
                    dir * slot * Constants::PET_FORMATION_SPACING);
                formation_stop = Constants::PET_FORMATION_STOP_X;
            }
            pet.update(physics, get_position(), phobj_,
                       Point<int16_t>(offset_x, 0), formation_stop);
            ++pet_rank;
        }
    }

    for (auto it = pet_ghosts_.begin(); it != pet_ghosts_.end();) {
        it->update_ghost();
        if (it->is_gone()) {
            it = pet_ghosts_.erase(it);
        } else {
            ++it;
        }
    }

    // speed is already the animation milliseconds this update spends, so only the too-slow-to-count
    // case has to be held: an update worth less than a millisecond leaves the stance where it is
    // rather than creeping forward.
    const uint16_t stancespeed = speed >= 1.0f ? static_cast<uint16_t>(speed) : 0;

    after_image_.update(look_.get_frame(), stancespeed);

    // A mounted rider shows the riding pose (body "sit", see body_stance) in every movement
    // state, so the look's stance no longer names the action the mount should play: it would
    // hover under a striding rider or under a lying one. While no body action owns the pose,
    // hand the mount the stance the movement state asks for (walk1 under a walking rider,
    // prone under a lying one, jump in the air). A swing owns the pose, and then the mount
    // follows the look as it always has.
    const bool pose_held_by_mount =
        mount_.is_drawable() && !attacking_ && look_.get_action().empty()
        && body_stance(state_) != Stance::by_state(state_);

    // The distance-based rate paces a stride. The rider's pose is the riding idle now, so
    // that rate belongs to the mount alone; advanced by it, the riding loop would speed up
    // with the mount's own speed instead of with the clock.
    const uint16_t look_speed =
        pose_held_by_mount ? Constants::TIMESTEP : stancespeed;

    bool aniend = look_.update(look_speed);

    // Read after the update, as the mount always has: the look may have finished an action and
    // settled back to a stance during this tick. The action is checked again so a rider whose
    // swing just ended hands the mount its movement stance on the same tick instead of a
    // one-tick stand1 that would restart the mount animation.
    const bool mount_owns_stance =
        mount_.is_drawable() && look_.get_action().empty()
        && body_stance(state_) != Stance::by_state(state_);
    const Stance::Id stride =
        mount_owns_stance
            ? look_.get_equips().adjust_stance(Stance::by_state(state_))
            : look_.get_stance();

    mount_.update(stride, look_.get_action(), stancespeed);

    if (morph_id_ != 0) {
        // Superman-form morph art ships its own clip for skills with a body action (shockwave,
        // doubleupper, dragonstrike, ...); those replace the stance loop while the cast runs.
        const std::string &action = look_.get_action();
        const bool action_track =
            !action.empty() && morph_has_animation(morph_id_, action);
        const std::string track =
            action_track ? action : std::string(morph_stance_name(look_.get_stance()));

        if (morph_track_ != track) {
            morph_track_ = track;
            morph_anim_ = morph_animation_source(morph_id_, morph_track_);
            if (morph_start_frame_ != 0 && !action_track) {
                morph_anim_.reset(morph_start_frame_);
            }
        } else if (!morph_paused_) {
            morph_anim_.update(action_track ? look_speed : Constants::TIMESTEP);
        }
    } else if (morph_fading_out_ && !morph_paused_) {
        morph_fade_out_anim_.update();
    }

    return aniend;
}

float Char::get_stancespeed() const {
    // Two families come through here and they are calibrated against different things.
    //
    // A walk and a climb are advanced by ground covered: the artwork is drawn to move one pixel for
    // every Constants::ANIMATION_MS_PER_PIXEL of its own timeline, so what is spent is that many
    // milliseconds for each pixel the update walked.
    //
    // Everything else - standing, idle, and an attack running at its attackspeed rate - is a rate on
    // real time, and one update of real time is Constants::TIMESTEP long. The reference client
    // multiplies a rate by its own timestep, which was 8; keeping the 8 as a literal through the
    // timestep's move to 14 is what left attacks and idle animations playing at eight fourteenths of
    // their speed.
    if (attacking_) {
        return get_real_attackspeed() * Constants::TIMESTEP;
    }

    switch (state_) {
        case State::WALK:
            return static_cast<float>(std::abs(phobj_.hstep()))
                * Constants::ANIMATION_MS_PER_PIXEL;
        case State::LADDER:
        case State::ROPE:
            return static_cast<float>(std::abs(phobj_.vstep()))
                * Constants::ANIMATION_MS_PER_PIXEL;
        default:
            return static_cast<float>(Constants::TIMESTEP);
    }
}

float Char::get_real_attackspeed() const {
    int8_t speed = get_integer_attackspeed();

    return 1.7f - static_cast<float>(speed) / 10;
}

uint16_t Char::get_attackdelay(size_t no) const {
    uint8_t first_frame = after_image_.get_first_frame();
    uint16_t delay = look_.get_attackdelay(no, first_frame);
    float fspeed = get_real_attackspeed();

    return static_cast<uint16_t>(delay / fspeed);
}

uint16_t Char::get_attack_animation_remaining() const {
    const float fspeed = get_real_attackspeed();
    const float rate = fspeed > 0.0f ? fspeed : 1.0f;
    return static_cast<uint16_t>(std::lround(
        static_cast<float>(look_.get_pose_remaining_delay()) / rate));
}

int8_t Char::update(const Physics &physics) {
    // A character that is not walked or climbed by the stance - a mob, an npc - has no ground covered
    // to measure against, so its animation simply runs at real time.
    update(physics, static_cast<float>(Constants::TIMESTEP));

    return get_layer();
}

int8_t Char::get_layer() const {
    return is_climbing() ? 7 : phobj_.fhlayer;
}

void Char::show_attack_effect(const Animation &toshow, int8_t z) {
    show_attack_effect(toshow, z, Point<int16_t>(0, 0));
}

void Char::show_attack_effect(const Animation &toshow,
                              int8_t z,
                              Point<int16_t> offset) {
    show_attack_effect(toshow, z, offset, get_real_attackspeed());
}

void Char::show_attack_effect(const Animation &toshow,
                              int8_t z,
                              Point<int16_t> offset,
                              float speed) {
    const float rate = speed > 0.0f ? speed : get_real_attackspeed();

    effects_.add(toshow,
                 DrawArgument(facing_right_) + DrawArgument(offset),
                 z,
                 rate);
}

void Char::show_effect(const Animation &animation,
                       Point<int16_t> offset,
                       int8_t z,
                       bool flip,
                       uint32_t key) {
    if (key != 0) {
        effects_.add_restarting(key, animation, DrawArgument(offset, flip), z);
    } else {
        effects_.add(animation, DrawArgument(offset, flip), z);
    }
}

void Char::show_looping_attack_effect(uint32_t key,
                                      const Animation &toshow,
                                      int8_t z) {
    effects_.add_looping(key,
                         toshow,
                         DrawArgument(facing_right_),
                         z,
                         get_real_attackspeed());
}

void Char::remove_attack_effect(uint32_t key) {
    effects_.remove(key);
}

void Char::show_effect_id(CharEffect::Id toshow) {
    effects_.add(char_effect(toshow));
}

const Animation &Char::char_effect(CharEffect::Id toshow) {
    Animation &effect = char_effects_[toshow];

    // The table is filled once at first draw. An entry that came back empty there would make
    // every show of it paint nothing for the whole session, so reload it at the moment it is
    // asked for, when every provider and the atlas are certainly up.
    if (effect.get_dimensions().x() <= 0) {
        img::node src = img::wz::effect["BasicEff.img"];
        effect = Animation(src.resolve(CharEffect::PATHS[toshow]));
        __android_log_print(ANDROID_LOG_WARN, "CharEffect",
                            "reloaded %s at show: %dx%d", CharEffect::PATHS[toshow],
                            effect.get_dimensions().x(), effect.get_dimensions().y());
    }

    return effect;
}

void Char::add_recurring_effect(const Animation &animation) {
    // Buff icons and disease markers both sit above the body, offset to the head. The id and
    // draw layer the callers used to pass were never read, so they are gone rather than kept
    // as parameters that change nothing.
    recurring_effects_.add(animation, DrawArgument(0, -60));
}

void Char::remove_recurring_effect() {
    recurring_effects_ = RecurringEffect();
}

void Char::set_shadow_partner(bool on, bool animate) {
    if (on) {
        // Appear where the clone belongs: there is nothing to slide from on the summon frame.
        if (!shadow_partner_) {
            const Point<int16_t> target = shadow_partner_target();
            shadow_x_ = target.x();
            shadow_y_ = target.y();
            shadow_fade_in_ms_ = animate ? Constants::SHADOW_PARTNER_FADE_MS : 0;
        }
        shadow_fade_ms_ = 0;
    } else if (animate) {
        // Dim out where the clone stands instead of blinking away. The buff itself is already
        // off (damage routing reads shadow_partner_), this only keeps the art on screen.
        if (shadow_partner_) {
            // Continue from the current opacity if the clone was still fading in.
            shadow_fade_ms_ = Constants::SHADOW_PARTNER_FADE_MS
                              - shadow_fade_in_ms_;
        }
        shadow_fade_in_ms_ = 0;
    } else {
        shadow_fade_ms_ = 0;
        shadow_fade_in_ms_ = 0;
    }

    shadow_partner_ = on;
}

bool Char::has_shadow_partner() const {
    return shadow_partner_;
}

void Char::set_stealth(bool on, bool animate) {
    stealth_ = on;
    if (!animate) {
        stealth_opacity_ = on ? Constants::STEALTH_OPACITY : 1.0f;
    }
}

void Char::set_flash_vanish(uint16_t vanish_ms, uint16_t fade_ms) {
    flash_vanish_ms_ = vanish_ms;
    flash_fade_ms_ = 0;
    flash_fade_total_ms_ = fade_ms;
}

void Char::set_morph(int32_t morph_id, int16_t start_frame) {
    const bool entering = morph_id != 0 && morph_id_ == 0;
    const bool leaving = morph_id == 0 && morph_id_ != 0;
    const bool transforming =
        (entering && morph_is_superman(morph_id))
        || (leaving && morph_is_superman(morph_id_));

    if (entering) {
        morph_fade_ms_ = Constants::MORPH_FADE_MS;
        morph_fading_out_ = false;
    } else if (leaving) {
        morph_fade_out_anim_ = morph_anim_;
        morph_fade_out_offset_y_ = morph_offset_y_;
        morph_fade_ms_ = Constants::MORPH_FADE_MS;
        morph_fading_out_ = true;
    }

    morph_id_ = morph_id;
    morph_start_frame_ = morph_id != 0 ? start_frame : 0;
    morph_paused_ = false;
    morph_offset_y_ = 0;
    morph_track_.clear();
    morph_anim_ = Animation();

    if (transforming) {
        show_effect_id(is_climbing() ? CharEffect::Id::TRANSFORM_ON_LADDER
                                     : CharEffect::Id::TRANSFORM);
    }
}

void Char::set_morph_paused(bool paused) {
    morph_paused_ = paused;
}

void Char::set_morph_offset(int16_t offset_y) {
    morph_offset_y_ = offset_y;
}

Point<int16_t> Char::shadow_partner_target() const {
    if (is_climbing()) {
        // A rope/ladder has no "behind" axis; the clone hangs down the same rope.
        return Point<int16_t>(0, Constants::SHADOW_PARTNER_CLIMB_OFFSET);
    }

    return Point<int16_t>(facing_right_ ? -Constants::SHADOW_PARTNER_OFFSET
                                        : Constants::SHADOW_PARTNER_OFFSET,
                          0);
}

void Char::show_magnet_effect() {
    magnet_.activate(MAGNET_FOLLOW_CONFIG,
                     Sprite(img::wz::effect["PixelfxEff.img"]["CoinSpin"],
                            DrawArgument()),
                     get_position(),
                     companion_layout_);
}

void Char::remove_magnet_effect() {
    magnet_.deactivate(companion_layout_);
}

CompanionFollowLayout &Char::get_companion_layout() {
    return companion_layout_;
}

void Char::show_iron_body() {
    iron_body_.set_for(500);
}

void Char::set_energy_charge(int16_t value) {
    const bool was_full = energy_charge_.is_full();

    energy_charge_.set_value(value);

    if (energy_charge_.is_full() && !was_full) {
        effects_.add_restarting(ENERGY_CHARGE_RING_KEY,
                                EnergyCharge::ring_animation(),
                                DrawArgument(facing_right_),
                                -1);
    }
}

void Char::clear_energy_charge() {
    set_energy_charge(0);
}

int16_t Char::get_energy_charge() const {
    return energy_charge_.get_value();
}

bool Char::has_full_energy() const {
    return energy_charge_.is_full();
}

void Char::draw_energy_bar(Point<int16_t> top_left, float alpha) const {
    energy_charge_.draw_bar(top_left, alpha);
}

int32_t Char::get_energy_gain_hint() const {
    return energy_charge_.get_gain_hint();
}

float Char::get_energy_gain_alpha() const {
    return energy_charge_.get_gain_hint_alpha();
}

float Char::get_energy_bar_alpha() const {
    return energy_charge_.get_bar_alpha();
}

void Char::set_combo_orbs(int32_t orbs) {
    combo_orbs_.set_orbs(orbs);
}

void Char::clear_combo_orbs() {
    combo_orbs_.clear();
}

int32_t Char::get_combo_orbs() const {
    return combo_orbs_.get_orbs();
}

bool Char::has_combo_display() const {
    return combo_orbs_.is_active();
}

void Char::show_damage(int32_t damage) {
    int16_t start_y = phobj_.get_y() - 60;
    int16_t x = phobj_.get_x() - 10;

    damage_numbers_.emplace_back(DamageNumber::Type::TOPLAYER,
                                 damage,
                                 start_y,
                                 x);

    // A miss shows only the MISS glyph: the hit brace, face and flash belong to damage actually
    // taken. The invincibility window stays either way, as it also paces touch damage while
    // standing in a mob.
    const int32_t invincible_ms = get_hit_invincible_ms();
    if (damage > 0) {
        look_.set_alerted(5000);
        hit_reaction_.set_for(invincible_ms);
    }

    invincible_.set_for(invincible_ms);
}

void Char::show_dodge() {
    invincible_.set_for(get_hit_invincible_ms());
}

void Char::clear_hit_state() {
    hit_reaction_ = false;
    invincible_ = false;
    look_.set_alerted(0);
    look_.set_expression(Expression::Id::DEFAULT);
}

int32_t Char::get_hit_invincible_ms() const {
    return 2000;
}

void Char::show_recovery(int32_t amount) {
    if (amount <= 0) {
        return;
    }

    // Same head-relative placement as damage, without the alerted/invincible side effects a hit
    // carries: a heal is not an attack.
    damage_numbers_.emplace_back(DamageNumber::Type::HEAL,
                                 amount,
                                 phobj_.get_y() - 60,
                                 phobj_.get_x() - 10);
}

void Char::speak(const std::string &line, bool party) {
    chat_balloon_.set_party(party);
    chat_balloon_.change_text(line);
}

void Char::change_look(MapleStat::Id stat, int32_t id) {
    switch (stat) {
        case MapleStat::Id::SKIN: look_.set_body(id); break;
        case MapleStat::Id::FACE: look_.set_face(id); break;
        case MapleStat::Id::HAIR: look_.set_hair(id); break;
        case MapleStat::Id::LEVEL: break;
        case MapleStat::Id::JOB: break;
        case MapleStat::Id::STR: break;
        case MapleStat::Id::DEX: break;
        case MapleStat::Id::INT: break;
        case MapleStat::Id::LUK: break;
        case MapleStat::Id::HP: break;
        case MapleStat::Id::MAXHP: break;
        case MapleStat::Id::MP: break;
        case MapleStat::Id::MAXMP: break;
        case MapleStat::Id::AP: break;
        case MapleStat::Id::SP: break;
        case MapleStat::Id::EXP: break;
        case MapleStat::Id::FAME: break;
        case MapleStat::Id::MESO: break;
        case MapleStat::Id::PET: break;
        case MapleStat::Id::GACHAEXP: break;
        case MapleStat::Id::LENGTH: break;
    }
}

void Char::set_state(uint8_t statebyte) {
    if (statebyte % 2 == 1) {
        set_direction(false);

        statebyte -= 1;
    } else {
        set_direction(true);
    }

    Char::State newstate = by_value(statebyte);
    set_state(newstate);
}

void Char::set_expression(int32_t expid) {
    look_.set_emote(Expression::byemote(expid));
}

void Char::attack(const std::string &action) {
    look_.set_action(action);

    attacking_ = true;
    // A mounted rider stays in its riding pose after a swing: the mount carries the attack
    // motion, so the post-attack alert (breathing) brace would only stack on top of it.
    if (!mount_.is_drawable()) {
        look_.set_alerted(5000);
    }
}

void Char::attack(Stance::Id stance) {
    look_.attack(stance);

    attacking_ = true;
    if (!mount_.is_drawable()) {
        look_.set_alerted(5000);
    }
}

void Char::attack(bool degenerate) {
    look_.attack(degenerate);

    attacking_ = true;
    if (!mount_.is_drawable()) {
        look_.set_alerted(5000);
    }
}

void Char::set_afterimage(int32_t skill_id, float sound_volume) {
    int32_t weapon_id = look_.get_equips().get_weapon();

    if (weapon_id <= 0) {
        return;
    }

    const WeaponData &weapon = WeaponData::get(weapon_id);

    std::string stance_name = Stance::names[look_.get_stance()];
    int16_t weapon_level =
        weapon.get_equipdata().get_reqstat(MapleStat::Id::LEVEL);
    const std::string &ai_name = weapon.get_afterimage();

    // The weapon's swing sound and sprite belong to plain attacks only. Every skill cast is
    // carried by the skill's own Sound/Skill.img sample, so the equipped weapon's whoosh is
    // never layered on top of it - the same rule that hides the weapon's afterimage for every
    // skill. A skill with no `Use` sample of its own is left to the weapon swing; whether that
    // is heard then depends on the skill's action being an actual weapon swing (a BodyAction
    // such as alert2 or magic3 never fires the pending sound). A cast that neither ships a
    // sample nor swings the weapon is simply silent, which is the intended behaviour.
    //
    // A small, extensible set of skills opts out of the mute because the weapon sound is part
    // of how the skill sounds rather than a leftover from a plain swing; that set lives in
    // SkillId::keeps_weapon_swing_with_cast_sound so play testing can grow it in one place.
    //
    // The planted bomb (投弹攻击) is laid down while lying prone, not swung, so its cast never
    // carries the weapon's use sound either - and with no stance timing to wait for, arming it
    // here would replay the stale swing sound immediately.
    const bool mute_weapon_swing =
        skill_id != 0
        && ((SkillData::get(skill_id).has_cast_sound()
             && !SkillId::keeps_weapon_swing_with_cast_sound(skill_id))
            || SkillId::is_placed_bomb(skill_id));

    after_image_ = Afterimage(skill_id, ai_name, stance_name, weapon_level);

    look_.set_attack_sound_frame(after_image_.get_first_frame(),
                                 mute_weapon_swing ? 0.0f : sound_volume);
}

const Afterimage &Char::get_afterimage() const {
    return after_image_;
}

void Char::replay_attack_sound() const {
    look_.replay_attack_sound();
}

Point<int16_t> Char::get_attack_origin() const {
    return get_position();
}

void Char::set_direction(bool f) {
    facing_right_ = f;
    look_.set_direction(f);
}

void Char::set_state(State st) {
    state_ = st;

    look_.set_stance(body_stance(state_));
}

Stance::Id Char::body_stance(State st) const {
    // A mounted rider holds the riding pose (body "sit": seated, the same artwork the chair
    // uses) in every movement state; the walk cycle, the jump and the prone pose belong to
    // the mount. Climbing keeps the rope/ladder art, which faces the wall like the mount's
    // own climb frames. The test is on the artwork rather than on the item, so a mount with
    // no archive to draw falls back to the ordinary stance instead of sitting in midair.
    if (mount_.is_drawable()) {
        switch (st) {
            case State::LADDER:
            case State::ROPE:
            case State::DIED:
            case State::SIT:
                break;
            default:
                return Stance::Id::SIT;
        }
    }

    return Stance::by_state(st);
}

void Char::add_pet(uint8_t index,
                   int32_t iid,
                   const std::string &name,
                   int32_t uniqueid,
                   Point<int16_t> pos,
                   uint8_t stance,
                   int32_t fhid) {
    if (index >= pets_.size() || !iid || !uniqueid) {
        return;
    }

    size_t existing = pets_.size();
    for (size_t i = 0; i < pets_.size(); ++i) {
        if (pets_[i].get_itemid() && pets_[i].get_uniqueid() == uniqueid) {
            existing = i;
            break;
        }
    }

    if (existing != pets_.size()) {
        PetLook pet = std::move(pets_[existing]);
        for (size_t i = existing; i < index; ++i) {
            pets_[i] = std::move(pets_[i + 1]);
        }
        for (size_t i = existing; i > index; --i) {
            pets_[i] = std::move(pets_[i - 1]);
        }
        pets_[index] = std::move(pet);
        // A repeated spawn must not erase the pet's ignore list or send cache.
        pets_[index].set_position(pos.x(), pos.y());
        pets_[index].set_foothold(static_cast<uint16_t>(fhid));
        pets_[index].set_stance(stance);
        return;
    }

    // A newly summoned lead pet occupies slot zero; the existing pets move right.
    if (pets_[index].get_itemid()) {
        for (size_t i = pets_.size() - 1; i > index; --i) {
            pets_[i] = std::move(pets_[i - 1]);
        }
    }
    pets_[index] = PetLook(iid, name, uniqueid, pos, stance, fhid);
}

void Char::remove_pet(uint8_t index, bool hunger) {
    if (index >= pets_.size()) {
        return;
    }

    if (pets_[index].get_itemid()) {
        pets_[index].start_fading_out(hunger);
        pet_ghosts_.push_back(std::move(pets_[index]));
    }

    for (size_t i = index; i + 1 < pets_.size(); ++i) {
        pets_[i] = std::move(pets_[i + 1]);
    }
    pets_.back() = PetLook();
}

void Char::reorder_pets(const std::array<int64_t, 3> &uniqueids) {
    std::array<PetLook, 3> ordered;
    for (size_t slot = 0; slot < uniqueids.size(); ++slot) {
        if (!uniqueids[slot]) {
            continue;
        }
        for (auto &pet : pets_) {
            if (pet.get_itemid()
                && static_cast<int64_t>(pet.get_uniqueid()) == uniqueids[slot]) {
                ordered[slot] = std::move(pet);
                pet = PetLook();
                break;
            }
        }
    }
    pets_ = std::move(ordered);
}

std::array<PetLook, 3> &Char::get_pets() {
    return pets_;
}

const std::array<PetLook, 3> &Char::get_pets() const {
    return pets_;
}

bool Char::is_invincible() const {
    return invincible_ == true;
}

bool Char::is_sitting() const {
    return state_ == State::SIT;
}

void Char::set_chair(int32_t itemid) {
    chair_itemid_ = itemid;

    if (itemid == 0) {
        chair_anim_ = Animation();
        return;
    }

    // A chair's world sprite is its Install "effect" node; info/icon is only the tiny UI art.
    std::string strprefix = "0" + std::to_string(itemid / 10000);
    std::string strid = "0" + std::to_string(itemid);
    chair_anim_ =
        Animation(img::wz::item["Install"][strprefix + ".img"][strid]["effect"]);
}

int32_t Char::get_chair() const {
    return chair_itemid_;
}

bool Char::can_use_chair() const {
    // The alerted (brace) window covers both the swing itself and the few seconds after a hit, so
    // it is the one test for "committed to the fight". A chair then would cancel the combat pose,
    // and is refused silently rather than with a dialog.
    return !look_.get_alerted() && !has_mount();
}

bool Char::is_climbing() const {
    return state_ == State::LADDER || state_ == State::ROPE;
}

bool Char::is_twohanded() const {
    return look_.get_equips().is_twohanded();
}

Weapon::Type Char::get_weapontype() const {
    int32_t weapon_id = look_.get_equips().get_weapon();

    if (weapon_id <= 0) {
        return Weapon::Type::NONE;
    }

    return WeaponData::get(weapon_id).get_type();
}

void Char::set_mount(int32_t itemid, bool fade_in) {
    const bool already_mounted =
        mount_.is_drawable() && mount_.get_itemid() == itemid;
    mount_dismiss_ms_ = 0;
    mount_dismiss_pending_ = false;
    mount_.set(itemid);
    // The seated rider's weapon would hang across the mount.
    look_.set_weapon_hidden(mount_.is_drawable());
    // The battleship plays every cast action itself (cannon, torpedo, fireburner, ...), so
    // its rider stays in the riding pose while the action clock runs for timing.
    look_.set_pose_pinned(mount_.is_drawable()
                          && mount_.get_itemid() == SkillId::BATTLE_SHIP_ITEM);
    // Mounting or dismounting mid-walk leaves the state unchanged, so the pose of a mounted
    // walk has to be re-applied here rather than waiting for the next state transition.
    look_.set_stance(body_stance(state_));
    if (fade_in && !already_mounted && mount_.is_drawable()) {
        mount_fade_ms_ = Constants::BATTLESHIP_MOUNT_FADE_MS;
    } else if (!mount_.is_drawable()) {
        mount_fade_ms_ = 0;
    }
}

void Char::clear_mount() {
    mount_.clear();
    mount_fade_ms_ = 0;
    mount_dismiss_ms_ = 0;
    mount_dismiss_pending_ = false;
    look_.set_weapon_hidden(false);
    look_.set_pose_pinned(false);
    look_.set_stance(body_stance(state_));
}

void Char::dismiss_mount() {
    if (!mount_.is_drawable()
        || mount_.get_itemid() != SkillId::BATTLE_SHIP_ITEM) {
        clear_mount();
        return;
    }

    if (mount_dismiss_pending_) {
        return;
    }

    // Replay 武装 (5221006)'s effect pair at the authored rate (not paced by attack speed);
    // the ship stays under the rider until effect has played through frame 5.
    img::node node = img::wz::skill["522.img"]["skill"]["5221006"]["effect0"];
    effects_.add(battleship_effect_animation(), DrawArgument(facing_right_), 0);
    effects_.add(battleship_effect0_animation(),
                 DrawArgument(facing_right_),
                 static_cast<int8_t>(node["z"].get_integer(-1)));
    mount_dismiss_ms_ = battleship_leave_delay_ms();
    mount_dismiss_pending_ = true;
}

bool Char::has_mount() const {
    return mount_.is_active();
}

const Mount &Char::get_mount() const {
    return mount_;
}

Mount &Char::get_mount() {
    return mount_;
}

bool Char::getflip() const {
    return facing_right_;
}

std::string Char::get_name() const {
    return name_label_.get_text();
}

CharLook &Char::get_look() {
    return look_;
}

const CharLook &Char::get_look() const {
    return look_;
}

PhysicsObject &Char::get_phobj() {
    return phobj_;
}

void Char::init() {
    CharLook::init();

    img::node src = img::wz::effect["BasicEff.img"];

    for (auto iter : CharEffect::PATHS) {
        char_effects_.emplace(iter.first, src.resolve(iter.second));
    }
}

void Char::collect_textures(std::vector<const Texture *> &textures) const {
    look_.collect_textures(textures);
    mount_.collect_textures(textures);
    for (const auto &pet : pets_) {
        pet.collect_textures(textures);
    }
    for (const auto &pet : pet_ghosts_) {
        pet.collect_textures(textures);
    }
    pet_hang_effect_.collect_textures(textures);
}

void Char::collect_char_effect_textures(std::vector<const Texture *> &textures) {
    // The static table is filled by init() at startup; hand each frame's texture to the preload
    // set so a map change re-uploads them into the freshly cleared atlas before the screen fades in.
    for (const auto &effect : char_effects_.values()) {
        effect.collect_textures(textures);
    }

    EnergyCharge::collect_textures(textures);
    ComboOrbs::collect_textures(textures);
}

EnumMap<CharEffect::Id, Animation> Char::char_effects_;
}  // namespace ms