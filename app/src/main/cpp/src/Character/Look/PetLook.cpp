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
#include "PetLook.h"

#include <algorithm>
#include <cmath>
#include <imgwz/wz.hpp>
#include <utility>

#include "../../Audio/Audio.h"
#include "../../Constants.h"
#include "../../Gameplay/Physics/PhysicsParams.h"

namespace ms {
namespace {
// Cubic Hermite ease between two samples given their positions and end speeds (px/s).
double hermite(double from,
               double from_v,
               double to,
               double to_v,
               double u,
               double dt_seconds) {
    const double u2 = u * u;
    const double u3 = u2 * u;
    const double h00 = 2.0 * u3 - 3.0 * u2 + 1.0;
    const double h10 = u3 - 2.0 * u2 + u;
    const double h01 = -2.0 * u3 + 3.0 * u2;
    const double h11 = u3 - u2;
    return h00 * from + h10 * from_v * dt_seconds + h01 * to + h11 * to_v * dt_seconds;
}
}  // namespace

PetLook::PetLook(int32_t iid,
                 std::string nm,
                 int32_t uqid,
                 Point<int16_t> pos,
                 uint8_t st,
                 int32_t fhid) {
    item_id_ = iid;
    name_ = std::move(nm);
    unique_id_ = uqid;
    fade_ms_ = Constants::PET_FADE_MS;

    set_position(pos.x(), pos.y());
    phobj_.fhid = static_cast<uint16_t>(fhid);
    set_stance(st);

    name_label_ = Text(Text::Font::A13M,
                       Text::Alignment::CENTER,
                       Color::Name::WHITE,
                       Text::Background::NAMETAG,
                       name_);

    std::string strid = std::to_string(iid);
    img::node src = img::wz::item["Pet"][strid + ".img"];

    animations_[Stance::MOVE] = src["move"];
    animations_[Stance::STAND] = src["stand0"];
    animations_[Stance::JUMP] = src["jump"];
    animations_[Stance::ALERT] = src["alert"];
    animations_[Stance::PRONE] = src["prone"];
    animations_[Stance::FLY] = src["fly"];
    animations_[Stance::HANG] = src["hang"];

    img::node cry = src["cry"];
    if (cry) {
        has_cry_ = true;
        cry_ = Animation(cry);
    }

    img::node effsrc = img::wz::effect["PetEff.img"][strid];

    img::node warp = effsrc["warp"];
    if (warp) {
        has_warp_effect_ = true;
        animations_[Stance::WARP] = warp;
    }

    img::node teleport = img::wz::effect["PetEff.img"]["Basic"]["Teleport"];
    if (teleport) {
        has_teleport_effect_ = true;
        teleport_effect_ = Animation(teleport);
    }

    img::node levelup = img::wz::effect["PetEff.img"]["Basic"]["LevelUp"];
    if (levelup) {
        has_levelup_effect_ = true;
        levelup_effect_ = Animation(levelup);
    }
}

PetLook::PetLook() {
    item_id_ = 0;
    name_ = "";
    unique_id_ = 0;
    stance_ = Stance::STAND;
    flip_ = false;
}

void PetLook::collect_textures(std::vector<const Texture *> &textures) const {
    for (const auto &entry : animations_) {
        entry.second.collect_textures(textures);
    }
    action_.collect_textures(textures);
    if (has_cry_) {
        cry_.collect_textures(textures);
    }
    warp_effect_.collect_textures(textures);
    teleport_effect_.collect_textures(textures);
    levelup_effect_.collect_textures(textures);
}

void PetLook::draw(double viewx, double viewy, float alpha, float opacity) const {
    Point<int16_t> absp = phobj_.get_absolute(viewx, viewy, alpha);
    const float fade = opacity * fade_opacity();

    if (action_active_) {
        action_.draw(DrawArgument(absp, flip_, fade), alpha);
    } else if (low_fullness_ && has_cry_ && stance_ == Stance::STAND) {
        cry_.draw(DrawArgument(absp, flip_, fade), alpha);
    } else {
        animations_[stance_].draw(DrawArgument(absp, flip_, fade), alpha);
    }

    if (levelup_active_) {
        levelup_effect_.draw(DrawArgument(absp, fade), alpha);
    }

    if (stance_ != Stance::HANG) {
        name_label_.draw_layered(DrawArgument(absp - Point<int16_t>(0, 4), fade));
    }

    if (warp_effect_active_) {
        draw_warp_overlay(viewx, viewy, alpha);
    }
}

void PetLook::draw_chat_balloon(double viewx, double viewy, float alpha) const {
    if (!chat_balloon_ || fade_opacity() < 1.0f) {
        return;
    }

    Point<int16_t> absp = phobj_.get_absolute(viewx, viewy, alpha);
    chat_balloon_->draw(absp - Point<int16_t>(0, get_sprite_height() + 6));
}

void PetLook::draw_warp_overlay(double viewx,
                                double viewy,
                                float alpha) const {
    if (!warp_effect_active_) {
        return;
    }
    const Point<int16_t> warppos(
        static_cast<int16_t>(std::round(warp_pos_.x() + viewx)),
        static_cast<int16_t>(std::round(warp_pos_.y() + viewy)));
    warp_effect_.draw(DrawArgument(warppos), alpha);
}

void PetLook::update(const Physics &physics,
                     Point<int16_t> charpos,
                     const PhysicsObject &owner,
                     Point<int16_t> follow_offset,
                     int16_t formation_stop) {
    advance_fade();

    if (chat_balloon_) {
        chat_balloon_->update();
    }

    if (has_cry_ && low_fullness_) {
        cry_.update();
    }

    if (action_active_) {
        action_.update();
        if (action_timer_ > Constants::TIMESTEP) {
            action_timer_ -= Constants::TIMESTEP;
        } else {
            action_active_ = false;
            hold_position_ = false;
        }
    }

    if (levelup_active_ && levelup_effect_.update()) {
        levelup_active_ = false;
    }

    if (warp_effect_active_ && warp_effect_.update()) {
        warp_effect_active_ = false;
    }

    if (remote_) {
        if (remote_segment_count_ == 0) {
            remote_idle_ms_ = static_cast<uint16_t>(
                std::min<int32_t>(remote_idle_ms_ + Constants::TIMESTEP, 0x7FFF));
            phobj_.normalize();
            animations_[stance_].update();
            return;
        }

        uint16_t remaining = Constants::TIMESTEP;
        double pos_x = phobj_.x.get();
        double pos_y = phobj_.y.get();

        if (remote_start_delay_ms_ > 0) {
            const uint16_t wait = std::min(remaining, remote_start_delay_ms_);
            remote_start_delay_ms_ = static_cast<uint16_t>(remote_start_delay_ms_ - wait);
            remaining = static_cast<uint16_t>(remaining - wait);
            if (remote_start_delay_ms_ == 0) {
                set_stance(remote_segments_[0].stancebyte);
            }
        }

        while (remaining > 0 && remote_segment_count_ > 0) {
            const RemoteSegment &seg = remote_segments_[0];
            const uint16_t left = seg.duration_ms > remote_elapsed_ms_
                                      ? static_cast<uint16_t>(seg.duration_ms
                                                              - remote_elapsed_ms_)
                                      : 0;
            if (left == 0) {
                pos_x = seg.to_x;
                pos_y = seg.to_y;
                pop_remote_segment();
                if (remote_segment_count_ > 0) {
                    set_stance(remote_segments_[0].stancebyte);
                }
                continue;
            }

            const uint16_t step = std::min(remaining, left);
            remote_elapsed_ms_ = static_cast<uint16_t>(remote_elapsed_ms_ + step);
            remaining = static_cast<uint16_t>(remaining - step);

            const double dt = seg.duration_ms / 1000.0;
            const double u = seg.duration_ms > 0
                                 ? static_cast<double>(remote_elapsed_ms_)
                                       / static_cast<double>(seg.duration_ms)
                                 : 1.0;
            pos_x = hermite(seg.from_x, seg.from_vx, seg.to_x, seg.to_vx, u, dt);
            pos_y = hermite(seg.from_y, seg.from_vy, seg.to_y, seg.to_vy, u, dt);

            if (remote_elapsed_ms_ >= seg.duration_ms) {
                pos_x = seg.to_x;
                pos_y = seg.to_y;
                pop_remote_segment();
                if (remote_segment_count_ > 0) {
                    set_stance(remote_segments_[0].stancebyte);
                }
            }
        }

        phobj_.x = pos_x;
        phobj_.y = pos_y;
        phobj_.hspeed = 0.0;
        phobj_.vspeed = 0.0;
        phobj_.hforce = 0.0;
        phobj_.vforce = 0.0;
        animations_[stance_].update();
        return;
    }

    if (jump_cooldown_ms_ > 0) {
        jump_cooldown_ms_ = jump_cooldown_ms_ > Constants::TIMESTEP
            ? static_cast<uint16_t>(jump_cooldown_ms_ - Constants::TIMESTEP)
            : 0;
    }

    const bool forced_teleport = teleport_requested_;
    teleport_requested_ = false;

    // Ground motion uses the archive's constant acceleration scaled to the owner's base walkSpeed
    // (before SPEED bonuses), so the pet no longer outruns the character it follows.
    const double base_speed = PhysicsParams::walk_speed();
    const double walkdrive = PhysicsParams::ground_drive(base_speed);
    const double flydrive = Constants::PET_FLY_ACCEL;

    const Point<int16_t> follow_pos(
        static_cast<int16_t>(charpos.x() + follow_offset.x()),
        static_cast<int16_t>(charpos.y() + follow_offset.y()));
    Point<int16_t> curpos = phobj_.get_position();
    const bool chase_target = pickup_target_
        && std::abs(static_cast<int32_t>(pickup_target_->x()) - charpos.x())
               <= Constants::PET_SWEEP_LEASH
        && std::abs(static_cast<int32_t>(pickup_target_->y()) - curpos.y())
               <= Constants::PET_SWEEP_VERTICAL_RANGE;
    const Point<int16_t> target =
        (hold_position_ && action_active_)
            ? curpos
            : (chase_target ? *pickup_target_ : follow_pos);
    const bool holding = hold_position_ && action_active_;

    bool drove_horizontally = false;

    switch (stance_) {
        case Stance::STAND:
        case Stance::MOVE:
        case Stance::JUMP: {
            phobj_.type = PhysicsObject::Type::NORMAL;
            phobj_.clear_flag(PhysicsObject::Flag::NO_GRAVITY);

            if (was_hanging_) {
                was_hanging_ = false;
                if (!owner.onground) {
                    // The owner jumped off the rope/ladder: every pet leaves from the owner's
                    // spot, holds for a beat, then launches on the same arc.
                    set_position(charpos.x(), charpos.y());
                    rope_jump_delay_ms_ = Constants::PET_ROPE_JUMP_DELAY_MS;
                    rope_jump_hspeed_ = owner.hspeed;
                    rope_jump_vspeed_ = owner.vspeed;
                    if (owner.hspeed != 0.0) {
                        flip_ = owner.hspeed > 0.0;
                    }
                    phobj_.hspeed = 0.0;
                    phobj_.vspeed = 0.0;
                    phobj_.hforce = 0.0;
                    phobj_.vforce = 0.0;
                    phobj_.set_flag(PhysicsObject::Flag::NO_GRAVITY);
                    blocked_ = false;
                    break;
                }

                // Climbed off onto solid ground: appear at the owner first, then walk out
                // to the formation slot on the following frames.
                set_position(charpos.x(), charpos.y());
                phobj_.hspeed = 0.0;
                phobj_.vspeed = 0.0;
                phobj_.hforce = 0.0;
                phobj_.vforce = 0.0;
                blocked_ = false;
                set_stance(Stance::STAND);
                break;
            }

            if (forced_teleport) {
                cancel_action();
                set_position(charpos.x(), charpos.y());
                phobj_.hspeed = 0.0;
                phobj_.vspeed = 0.0;
                phobj_.hforce = 0.0;
                phobj_.vforce = 0.0;
                play_teleport_effect(charpos);
                blocked_ = false;
                rope_jump_delay_ms_ = 0;
                set_stance(Stance::STAND);
                break;
            }

            if (rope_jump_delay_ms_ > 0) {
                phobj_.hforce = 0.0;
                phobj_.vforce = 0.0;
                if (owner.onground) {
                    // The owner already landed: skip the delayed leap and settle beside them.
                    rope_jump_delay_ms_ = 0;
                    set_position(charpos.x(), charpos.y());
                    phobj_.hspeed = 0.0;
                    phobj_.vspeed = 0.0;
                    blocked_ = false;
                    set_stance(Stance::STAND);
                    break;
                }
                if (rope_jump_delay_ms_ > Constants::TIMESTEP) {
                    rope_jump_delay_ms_ -= Constants::TIMESTEP;
                    phobj_.hspeed = 0.0;
                    phobj_.vspeed = 0.0;
                    phobj_.set_flag(PhysicsObject::Flag::NO_GRAVITY);
                    break;
                }
                rope_jump_delay_ms_ = 0;
                phobj_.onground = false;
                phobj_.hspeed = rope_jump_hspeed_;
                phobj_.vspeed = rope_jump_vspeed_;
                blocked_ = false;
                set_stance(Stance::JUMP);
                break;
            }

            if (!holding && !chase_target
                && (phobj_.onground || phobj_.fhid == 0)
                && curpos.distance(follow_pos) > Constants::PET_FOLLOW_TELEPORT) {
                // Teleport to the owner first; formation slots are walked out on later frames.
                // The airborne branch is allowed only when no foothold lies below (fhid 0): a
                // pet that fell out of the terrain rests on the map bottom border without ever
                // becoming onground, so the grounded check alone would strand it there until
                // the summon button is pressed.
                set_position(charpos.x(), charpos.y());
                phobj_.hspeed = 0.0;
                phobj_.vspeed = 0.0;
                phobj_.hforce = 0.0;
                phobj_.vforce = 0.0;
                play_teleport_effect(charpos);
                blocked_ = false;
                set_stance(Stance::STAND);
                break;
            }

            if (!phobj_.onground) {
                // Keep the jump arc: the horizontal speed carries, and the held direction only
                // tells the landing rule a steer is active so it does not halve that momentum.
                if (phobj_.hspeed > 0.0) {
                    flip_ = true;
                } else if (phobj_.hspeed < 0.0) {
                    flip_ = false;
                }
                const int32_t dx = static_cast<int32_t>(target.x()) - curpos.x();
                phobj_.hforce = dx > 0 ? walkdrive : (dx < 0 ? -walkdrive : 0.0);
                set_stance(Stance::JUMP);
                break;
            }

            const int32_t dx = static_cast<int32_t>(target.x()) - curpos.x();
            const int32_t rise = static_cast<int32_t>(curpos.y()) - target.y();
            const Physics::Platform platform = physics.get_platform(phobj_.fhid);
            const Physics::Platform owner_platform =
                physics.get_platform(owner.fhid);
            const bool owner_same_platform = !chase_target && owner.onground
                && platform.right > platform.left
                && owner_platform.right > owner_platform.left
                && owner_platform.left == platform.left
                && owner_platform.right == platform.right;
            // A sloped platform changes height along x; that is not another level.
            const bool other_level = !chase_target && owner.onground
                && !owner_same_platform
                && std::abs(rise) > Constants::PET_FOLLOW_LEVEL_Y;
            const bool target_below = !chase_target && owner.onground
                && !owner_same_platform
                && rise < -Constants::PET_FOLLOW_LEVEL_Y;
            const int16_t stop = chase_target ? Constants::PET_SWEEP_STOP_X
                : (other_level ? Constants::PET_FOLLOW_LEVEL_STOP_X
                               : (formation_stop > 0 ? formation_stop
                                                     : Constants::PET_FOLLOW_STOP_X));
            const int dir = dx > stop ? 1 : (dx < -stop ? -1 : 0);

            // An owner who dropped straight down leaves the pet directly above them; walk to the
            // nearest platform end so the ledge jump can take the pet down after them.
            int move_dir = dir;
            if (target_below && move_dir == 0) {
                if (platform.right > platform.left) {
                    const int32_t left_dist = curpos.x() - platform.left;
                    const int32_t right_dist = platform.right - curpos.x();
                    move_dir = left_dist <= right_dist ? -1 : 1;
                }
            }

            if (move_dir != 0) {
                phobj_.hforce = move_dir * walkdrive;
                flip_ = move_dir > 0;
                drove_horizontally = true;
                set_stance(Stance::MOVE);
                cancel_action();
            } else {
                phobj_.hforce = 0.0;
                set_stance(Stance::STAND);
            }

            const double jump_speed = PhysicsParams::jump_speed();
            const double gravity = PhysicsParams::gravity();
            const double max_rise = gravity > 0.0
                ? jump_speed * jump_speed / (2.0 * gravity) - 2.0
                : 70.0;
            bool want_jump = false;
            int jump_dir =
                move_dir != 0 ? move_dir : (dx > 8 ? 1 : (dx < -8 ? -1 : 0));

            if (jump_cooldown_ms_ == 0 && jump_speed > 0.0) {
                // Do not mirror an owner who is mid-jump; only a grounded owner (or a drop) on a
                // higher platform/step within reach asks for a jump up.
                const bool stable_target = chase_target || owner.onground;
                if (!owner_same_platform && stable_target
                    && rise > Constants::PET_JUMP_MIN_RISE
                    && rise <= max_rise && std::abs(dx) <= Constants::PET_JUMP_REACH_X) {
                    want_jump = true;
                } else if (blocked_ && move_dir != 0 && rise <= max_rise) {
                    // Walking into a wall or step: launch over it.
                    want_jump = true;
                    jump_dir = move_dir;
                } else if (move_dir != 0) {
                    // Ledge/gap ahead: jump over it or down off the platform to follow.
                    const int16_t probe_x = static_cast<int16_t>(
                        curpos.x() + move_dir * Constants::PET_JUMP_PROBE_AHEAD);
                    const int16_t ground_ahead = physics.get_y_below(
                        Point<int16_t>(probe_x,
                                       static_cast<int16_t>(
                                           curpos.y() - Constants::PET_JUMP_LEDGE_DROP)))
                                              .y();
                    if (static_cast<int32_t>(ground_ahead) - curpos.y()
                        > Constants::PET_JUMP_LEDGE_DROP) {
                        want_jump = true;
                        jump_dir = move_dir;
                    }
                }
            }

            if (want_jump) {
                cancel_action();
                phobj_.vforce = -jump_speed / Constants::TICK_SECONDS;
                // Carry the base speed into the air so the pet clears the step or gap instead of
                // only rising straight up. A negligible horizontal offset jumps vertically.
                phobj_.hspeed = jump_dir * base_speed;
                if (jump_dir != 0) {
                    phobj_.hforce = jump_dir * walkdrive;
                    flip_ = jump_dir > 0;
                } else {
                    phobj_.hforce = 0.0;
                }
                jump_cooldown_ms_ = Constants::PET_JUMP_COOLDOWN_MS;
                blocked_ = false;
                set_stance(Stance::JUMP);
            }
            break;
        }
        case Stance::HANG: {
            cancel_action();
            // The pet rides on the climber's back. The first snap from the ground leaves the
            // pet's disappearance spot to play that pet's own warp animation.
            if (!was_hanging_ && curpos.distance(charpos) > 16) {
                play_warp_effect(curpos);
            }
            // The pet is pinned to the climber, not driven by physics: any speed left from the
            // ground/jump would be applied after the pin every tick and make it vibrate there.
            phobj_.hspeed = 0.0;
            phobj_.vspeed = 0.0;
            phobj_.hforce = 0.0;
            phobj_.vforce = 0.0;
            phobj_.clear_drop();
            // Mirror the climber's interpolated position so the pet moves between ticks exactly
            // like the character instead of stepping on its rounded coordinates.
            phobj_.x = owner.x + follow_offset.x();
            phobj_.y = owner.y + follow_offset.y();
            phobj_.set_flag(PhysicsObject::Flag::NO_GRAVITY);
            was_hanging_ = true;
            rope_jump_delay_ms_ = 0;
            blocked_ = false;
            break;
        }
        case Stance::FLY:
            rope_jump_delay_ms_ = 0;
            if (was_hanging_) {
                was_hanging_ = false;
                set_position(charpos.x(), charpos.y());
                phobj_.hspeed = 0.0;
                phobj_.vspeed = 0.0;
            }
            if (forced_teleport || (!holding && !chase_target
                                    && (follow_pos - curpos).length() > 250)) {
                set_position(charpos.x(), charpos.y());
                phobj_.hspeed = 0.0;
                phobj_.vspeed = 0.0;
                play_teleport_effect(charpos);
            } else {
                const int16_t stop = chase_target
                    ? Constants::PET_SWEEP_STOP_X
                    : (formation_stop > 0 ? formation_stop : 50);

                if (target.x() - curpos.x() > stop) {
                    phobj_.hforce = flydrive;
                    flip_ = true;
                } else if (target.x() - curpos.x() < -stop) {
                    phobj_.hforce = -flydrive;
                    flip_ = false;
                } else {
                    phobj_.hforce = 0.0f;
                }

                if (target.y() - curpos.y() > stop) {
                    phobj_.vforce = flydrive;
                } else if (target.y() - curpos.y() < -stop) {
                    phobj_.vforce = -flydrive;
                } else {
                    phobj_.vforce = 0.0f;
                }

                if (phobj_.hforce != 0.0 || phobj_.vforce != 0.0) {
                    cancel_action();
                }
            }

            phobj_.type = PhysicsObject::Type::FLYING;
            phobj_.clear_flag(PhysicsObject::Flag::NO_GRAVITY);
            blocked_ = false;
            break;
    }

    const bool ground_stance = stance_ == Stance::STAND || stance_ == Stance::MOVE
                               || stance_ == Stance::JUMP;

    if (stance_ != Stance::HANG) {
        physics.move_object(phobj_);
    }

    if (ground_stance) {
        if (phobj_.onground) {
            blocked_ = drove_horizontally && phobj_.hspeed == 0.0;
            if (stance_ == Stance::JUMP) {
                set_stance(Stance::STAND);
            }
        } else {
            blocked_ = false;
            set_stance(Stance::JUMP);
        }
    }

    animations_[stance_].update();
}

void PetLook::set_remote() {
    remote_ = true;
    reset_movement();
}

void PetLook::receive_movement(const std::vector<Movement> &movements) {
    if (!remote_ || !item_id_) {
        return;
    }

    for (const auto &movement : movements) {
        if (movement.newstate >= Stance::LENGTH * 2) {
            continue;
        }
        switch (movement.type) {
            case Movement::ABSOLUTE:
            case Movement::JUMPDOWN:
                phobj_.fhid = movement.fh;
                enqueue_remote_sample(movement.xpos,
                                      movement.ypos,
                                      movement.lastx,
                                      movement.lasty,
                                      movement.duration > 0
                                          ? static_cast<uint16_t>(movement.duration)
                                          : Constants::PET_SYNC_INTERVAL_MS,
                                      movement.newstate);
                break;
            case Movement::RELATIVE: {
                // Relative fragments carry a delta from the previous sample instead of a map
                // position; fold it onto the chain anchor and derive the speed from it.
                const uint16_t duration = movement.duration > 0
                                              ? static_cast<uint16_t>(movement.duration)
                                              : Constants::PET_SYNC_INTERVAL_MS;
                const double anchor_x =
                    remote_has_sample_ ? remote_sample_x_ : phobj_.x.get();
                const double anchor_y =
                    remote_has_sample_ ? remote_sample_y_ : phobj_.y.get();
                const double dt = duration / 1000.0;
                const int16_t tx = static_cast<int16_t>(
                    std::clamp(std::round(anchor_x + movement.xpos), -32768.0, 32767.0));
                const int16_t ty = static_cast<int16_t>(
                    std::clamp(std::round(anchor_y + movement.ypos), -32768.0, 32767.0));
                const int16_t vx = static_cast<int16_t>(
                    std::clamp(std::round(movement.xpos / dt), -32768.0, 32767.0));
                const int16_t vy = static_cast<int16_t>(
                    std::clamp(std::round(movement.ypos / dt), -32768.0, 32767.0));
                enqueue_remote_sample(tx, ty, vx, vy, duration, movement.newstate);
                break;
            }
            case Movement::CHAIR:
                // Teleport/chair fragments carry a position, but no foothold.
                snap_remote(Point<int16_t>(movement.xpos, movement.ypos), 0.0, 0.0,
                            movement.newstate);
                break;
            default:
                continue;
        }
    }
}

void PetLook::enqueue_remote_sample(int16_t x_i,
                                    int16_t y_i,
                                    int16_t vx_i,
                                    int16_t vy_i,
                                    uint16_t duration_ms,
                                    uint8_t stancebyte) {
    const double x = x_i;
    const double y = y_i;
    const double vx = std::clamp(static_cast<double>(vx_i),
                                 -Constants::PET_REMOTE_MAX_SPEED,
                                 Constants::PET_REMOTE_MAX_SPEED);
    const double vy = std::clamp(static_cast<double>(vy_i),
                                 -Constants::PET_REMOTE_MAX_SPEED,
                                 Constants::PET_REMOTE_MAX_SPEED);

    const bool had_sample = remote_has_sample_;
    double from_x = had_sample ? remote_sample_x_ : phobj_.x.get();
    double from_y = had_sample ? remote_sample_y_ : phobj_.y.get();
    double from_vx = had_sample ? remote_sample_vx_ : 0.0;
    double from_vy = had_sample ? remote_sample_vy_ : 0.0;

    const double dx = x - from_x;
    const double dy = y - from_y;
    if (std::abs(dx) > Constants::PET_FOLLOW_TELEPORT
        || std::abs(dy) > Constants::PET_FOLLOW_TELEPORT) {
        // Teleport / far warp: land at once instead of gliding across the map.
        snap_remote(Point<int16_t>(x_i, y_i), vx, vy, stancebyte);
        return;
    }

    const uint16_t duration = std::clamp<uint16_t>(
        duration_ms > 0 ? duration_ms : Constants::PET_SYNC_INTERVAL_MS,
        Constants::TIMESTEP,
        Constants::PET_REMOTE_MAX_SEGMENT_MS);

    // A carrier-pinned sample (rope/ride) reports zero speed while its position still moves
    // with the owner; derive the real speed so the segment is a steady glide, not an ease.
    double to_vx = vx;
    double to_vy = vy;
    if (to_vx == 0.0 && to_vy == 0.0 && (dx != 0.0 || dy != 0.0)) {
        const double dt = duration / 1000.0;
        to_vx = dx / dt;
        to_vy = dy / dt;
    }

    remote_has_sample_ = true;
    remote_sample_x_ = x;
    remote_sample_y_ = y;
    remote_sample_vx_ = to_vx;
    remote_sample_vy_ = to_vy;

    // A repeated sample (same position and speed) carries only a pose change at most.
    if (dx == 0.0 && dy == 0.0 && to_vx == from_vx && to_vy == from_vy) {
        if (remote_segment_count_ == 0) {
            set_stance(stancebyte);
        }
        return;
    }

    RemoteSegment seg;
    seg.from_x = from_x;
    seg.from_y = from_y;
    seg.to_x = x;
    seg.to_y = y;
    seg.from_vx = from_vx;
    seg.from_vy = from_vy;
    seg.to_vx = to_vx;
    seg.to_vy = to_vy;
    seg.duration_ms = duration;
    seg.stancebyte = stancebyte;

    if (remote_segment_count_ == 0) {
        const bool from_rest = !had_sample
                               || remote_idle_ms_ >= Constants::PET_REMOTE_REST_MS;
        remote_segments_[0] = seg;
        remote_segment_count_ = 1;
        remote_elapsed_ms_ = 0;
        remote_idle_ms_ = 0;
        if (from_rest) {
            remote_start_delay_ms_ = Constants::PET_REMOTE_BUFFER_MS;
        } else {
            remote_start_delay_ms_ = 0;
            set_stance(stancebyte);
        }
        return;
    }

    if (remote_segment_count_ == REMOTE_MAX_SEGMENTS) {
        merge_oldest_remote_pending();
    }

    remote_segments_[remote_segment_count_++] = seg;
}

void PetLook::merge_oldest_remote_pending() {
    if (remote_segment_count_ < 3) {
        return;
    }

    // Drop the first pending segment's intermediate sample, keeping its time in the chain so
    // the playback clock stays aligned with the sender.
    RemoteSegment &first = remote_segments_[1];
    const RemoteSegment &second = remote_segments_[2];
    first.to_x = second.to_x;
    first.to_y = second.to_y;
    first.to_vx = second.to_vx;
    first.to_vy = second.to_vy;
    first.duration_ms = static_cast<uint16_t>(
        std::min<int32_t>(first.duration_ms + second.duration_ms,
                          Constants::PET_REMOTE_MAX_SEGMENT_MS));
    first.stancebyte = second.stancebyte;

    for (uint8_t i = 3; i < remote_segment_count_; ++i) {
        remote_segments_[i - 1] = remote_segments_[i];
    }
    --remote_segment_count_;
}

void PetLook::snap_remote(Point<int16_t> position,
                          double vx,
                          double vy,
                          uint8_t stancebyte) {
    set_position(position.x(), position.y());
    remote_has_sample_ = true;
    remote_sample_x_ = position.x();
    remote_sample_y_ = position.y();
    remote_sample_vx_ = vx;
    remote_sample_vy_ = vy;
    remote_segment_count_ = 0;
    remote_elapsed_ms_ = 0;
    remote_start_delay_ms_ = 0;
    remote_idle_ms_ = Constants::PET_REMOTE_REST_MS;
    set_stance(stancebyte);
}

void PetLook::pop_remote_segment() {
    for (uint8_t i = 1; i < remote_segment_count_; ++i) {
        remote_segments_[i - 1] = remote_segments_[i];
    }
    if (remote_segment_count_ > 0) {
        --remote_segment_count_;
    }
    remote_elapsed_ms_ = 0;
}

void PetLook::set_position(int16_t x, int16_t y) {
    phobj_.clear_drop();
    phobj_.set_x(x);
    phobj_.set_y(y);
}

void PetLook::set_stance(Stance st) {
    // Char::update derives these overrides from the owner's ladder/swim state.
    if (!remote_ && stance_ != st) {
        stance_ = st;
        animations_[stance_].reset();
    }
}

void PetLook::set_stance(uint8_t stancebyte) {
    flip_ = stancebyte % 2 == 1;
    const Stance st = stancebyvalue(stancebyte);
    if (stance_ != st) {
        stance_ = st;
        animations_[stance_].reset();
    }
}

int32_t PetLook::get_itemid() const {
    return item_id_;
}

PetLook::Stance PetLook::get_stance() const {
    return stance_;
}

int32_t PetLook::get_uniqueid() const {
    return unique_id_;
}

Point<int16_t> PetLook::get_position() const {
    return phobj_.get_position();
}

int16_t PetLook::get_sprite_height() const {
    return animations_[stance_].get_dimensions().y();
}

void PetLook::start_fading_out(bool hunger) {
    if (!item_id_ || fading_out_ || hungry_) {
        return;
    }

    if (hunger && play_action("cry")) {
        hungry_ = true;
        return;
    }

    const float current = fade_opacity();
    fading_out_ = true;
    fade_ms_ = static_cast<uint16_t>(current * Constants::PET_FADE_MS);
    if (fade_ms_ == 0) {
        gone_ = true;
    }
}

void PetLook::update_ghost() {
    if (chat_balloon_) {
        chat_balloon_->update();
    }

    if (hungry_) {
        action_.update();
        if (action_timer_ > Constants::TIMESTEP) {
            action_timer_ -= Constants::TIMESTEP;
        } else {
            hungry_ = false;
            cancel_action();
            start_fading_out();
        }
        advance_fade();
        if (warp_effect_active_ && warp_effect_.update()) {
            warp_effect_active_ = false;
        }
        return;
    }

    animations_[stance_].update();
    if (warp_effect_active_ && warp_effect_.update()) {
        warp_effect_active_ = false;
    }
    advance_fade();
}

void PetLook::play_disappear_effect(const Animation &effect) {
    if (!item_id_) {
        return;
    }

    play_effect(effect, phobj_.get_position());
}

void PetLook::play_effect(const Animation &effect, Point<int16_t> position) {
    warp_effect_ = effect;
    warp_effect_.reset();
    warp_pos_ = position;
    warp_effect_active_ = true;
}

void PetLook::play_warp_effect(Point<int16_t> position) {
    if (has_warp_effect_) {
        play_effect(animations_[Stance::WARP], position);
    } else if (has_teleport_effect_) {
        play_effect(teleport_effect_, position);
    }
}

void PetLook::play_teleport_effect(Point<int16_t> position) {
    if (!has_teleport_effect_) {
        return;
    }

    play_effect(teleport_effect_, position);
}

void PetLook::advance_fade() {
    if (fade_ms_ == 0) {
        return;
    }

    if (fade_ms_ > Constants::TIMESTEP) {
        fade_ms_ -= Constants::TIMESTEP;
    } else {
        fade_ms_ = 0;
        if (fading_out_) {
            gone_ = true;
        }
    }
}

float PetLook::fade_opacity() const {
    if (fade_ms_ == 0) {
        return fading_out_ ? 0.0f : 1.0f;
    }

    const float remaining =
        static_cast<float>(fade_ms_) / static_cast<float>(Constants::PET_FADE_MS);
    return fading_out_ ? remaining : 1.0f - remaining;
}

std::optional<Movement> PetLook::take_movement(bool force) {
    if (remote_ || !item_id_ || !unique_id_) {
        return std::nullopt;
    }
    Movement movement(phobj_, static_cast<uint8_t>(stance_ * 2 + (flip_ ? 1 : 0)));
    // These two fields are speeds in the server's absolute movement format.
    movement.lastx = static_cast<int16_t>(std::clamp(std::round(phobj_.hspeed), -32768.0, 32767.0));
    movement.lasty = static_cast<int16_t>(std::clamp(std::round(phobj_.vspeed), -32768.0, 32767.0));
    const bool changed = !last_sent_move_ || last_sent_move_->hasmoved(movement)
                         || last_sent_move_->fh != movement.fh;
    if (!changed && !force) {
        // Idle time must not stretch the next sample's duration: otherwise the first step
        // after a pause is interpolated across the whole idle gap and the pet crawls.
        sync_elapsed_ = 0;
        return std::nullopt;
    }
    sync_elapsed_ = std::min(sync_elapsed_ + Constants::TIMESTEP, 1000);
    if (!force && last_sent_move_ && sync_elapsed_ < Constants::PET_SYNC_INTERVAL_MS) {
        return std::nullopt;
    }
    movement.duration = static_cast<int16_t>(sync_elapsed_);
    last_sent_move_ = movement;
    sync_elapsed_ = 0;
    return movement;
}

void PetLook::set_pickup_target(std::optional<Point<int16_t>> target) {
    pickup_target_ = target;
}

void PetLook::request_teleport() {
    if (remote_ || !item_id_) {
        return;
    }
    teleport_requested_ = true;
}

void PetLook::reset_movement() {
    last_sent_move_.reset();
    pickup_target_.reset();
    sync_elapsed_ = 0;
    blocked_ = false;
    jump_cooldown_ms_ = 0;
    was_hanging_ = false;
    rope_jump_delay_ms_ = 0;
    remote_segment_count_ = 0;
    remote_elapsed_ms_ = 0;
    remote_start_delay_ms_ = 0;
    remote_idle_ms_ = 0;
    remote_has_sample_ = false;
    remote_sample_x_ = 0.0;
    remote_sample_y_ = 0.0;
    remote_sample_vx_ = 0.0;
    remote_sample_vy_ = 0.0;
}

void PetLook::set_excluded_items(std::vector<int32_t> items) {
    excluded_items_ = std::move(items);
}

const std::vector<int32_t> &PetLook::get_excluded_items() const {
    return excluded_items_;
}

void PetLook::set_name(std::string name) {
    name_ = std::move(name);
    name_label_.change_text(name_);
}

void PetLook::set_fullness(uint8_t fullness) {
    const bool low = fullness < Constants::PET_HUNGRY_FULLNESS;
    if (low == low_fullness_) {
        return;
    }

    low_fullness_ = low;
    if (low && has_cry_) {
        cry_.reset();
    }
}

void PetLook::show_chat(const std::string &text) {
    if (!chat_balloon_) {
        chat_balloon_ = std::make_unique<ChatBalloon>(0);
    }

    chat_balloon_->change_text(text);
    play_action("chat");
}

void PetLook::show_command(uint8_t command, bool success) {
    if (!item_id_) {
        return;
    }

    img::node src = img::wz::item["Pet"][std::to_string(item_id_) + ".img"];
    img::node entry = src["interact"][std::to_string(command)]
                          [success ? "success" : "fail"]["0"];
    if (!entry) {
        return;
    }

    play_action(entry["act"].get_string());
}

void PetLook::show_food(bool success) {
    if (!item_id_) {
        return;
    }

    img::node src = img::wz::item["Pet"][std::to_string(item_id_) + ".img"];
    img::node entry = src["food"]["0"][success ? "success" : "fail"]["0"];
    if (!entry) {
        return;
    }

    play_action(entry["act"].get_string());
    hold_position_ = !success && action_active_;
}

void PetLook::play_levelup() {
    if (!item_id_) {
        return;
    }

    img::node petsound = img::wz::sound["Pet.img"];
    img::node sound = petsound[std::to_string(item_id_)]["levelup"];
    if (!sound) {
        sound = petsound["5000000"]["levelup"];
    }
    if (sound) {
        Sound(sound).play();
    }

    if (!has_levelup_effect_) {
        return;
    }

    levelup_effect_.reset();
    levelup_active_ = true;
}

void PetLook::cancel_action() {
    action_active_ = false;
    hold_position_ = false;
}

bool PetLook::play_action(const std::string &actname) {
    if (actname.empty() || !item_id_) {
        return false;
    }

    img::node src =
        img::wz::item["Pet"][std::to_string(item_id_) + ".img"][actname];
    if (!src) {
        return false;
    }

    action_ = Animation(src);
    action_timer_ = std::max<uint32_t>(action_.get_total_delay(), 500);
    action_active_ = true;
    return true;
}
}  // namespace ms