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

#include <imgwz/wz.hpp>
#include <utility>

#include "../../Audio/Audio.h"
#include "../../Constants.h"
#include "../../Gameplay/Physics/PhysicsParams.h"

namespace ms {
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
        name_label_.draw(DrawArgument(absp - Point<int16_t>(0, 4), fade));
    }

    if (chat_balloon_ && fade_opacity() >= 1.0f) {
        chat_balloon_->draw(absp
                            - Point<int16_t>(0, get_sprite_height() + 6));
    }

    if (warp_effect_active_) {
        const Point<int16_t> warppos(
            static_cast<int16_t>(std::round(warp_pos_.x() + viewx)),
            static_cast<int16_t>(std::round(warp_pos_.y() + viewy)));
        warp_effect_.draw(DrawArgument(warppos), alpha);
    }
}

void PetLook::update(const Physics &physics,
                     Point<int16_t> charpos,
                     const PhysicsObject &owner) {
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
        animations_[stance_].update();
        return;
    }

    if (jump_cooldown_ms_ > 0) {
        jump_cooldown_ms_ = jump_cooldown_ms_ > Constants::TIMESTEP
            ? static_cast<uint16_t>(jump_cooldown_ms_ - Constants::TIMESTEP)
            : 0;
    }

    // Ground motion uses the archive's constant acceleration scaled to the owner's base walkSpeed
    // (before SPEED bonuses), so the pet no longer outruns the character it follows.
    const double base_speed = PhysicsParams::walk_speed();
    const double walkdrive = PhysicsParams::ground_drive(base_speed);
    const double flydrive = Constants::PET_FLY_ACCEL;

    Point<int16_t> curpos = phobj_.get_position();
    const bool chase_target = pickup_target_
        && std::abs(static_cast<int32_t>(pickup_target_->x()) - charpos.x())
               <= Constants::PET_SWEEP_LEASH
        && std::abs(static_cast<int32_t>(pickup_target_->y()) - curpos.y())
               <= Constants::PET_SWEEP_VERTICAL_RANGE;
    const Point<int16_t> target =
        (hold_position_ && action_active_)
            ? curpos
            : (chase_target ? *pickup_target_ : charpos);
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
                    // The owner jumped off the rope/ladder: hold the rope spot for a beat, then
                    // launch on the same arc so the pet's leap trails the owner's.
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

                set_position(charpos.x(), charpos.y());
                phobj_.hspeed = 0.0;
                phobj_.vspeed = 0.0;
                phobj_.hforce = 0.0;
                phobj_.vforce = 0.0;
                blocked_ = false;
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

            if (!holding && !chase_target
                && curpos.distance(charpos) > Constants::PET_FOLLOW_TELEPORT) {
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

            const int32_t dx = static_cast<int32_t>(target.x()) - curpos.x();
            const int32_t rise = static_cast<int32_t>(curpos.y()) - target.y();
            const bool other_level = !chase_target && owner.onground
                && std::abs(rise) > Constants::PET_FOLLOW_LEVEL_Y;
            const bool target_below = !chase_target && owner.onground
                && rise < -Constants::PET_FOLLOW_LEVEL_Y;
            const int16_t stop = chase_target ? Constants::PET_SWEEP_STOP_X
                : (other_level ? Constants::PET_FOLLOW_LEVEL_STOP_X
                               : Constants::PET_FOLLOW_STOP_X);
            const int dir = dx > stop ? 1 : (dx < -stop ? -1 : 0);

            // An owner who dropped straight down leaves the pet directly above them; walk to the
            // nearest platform end so the ledge jump can take the pet down after them.
            int move_dir = dir;
            if (target_below && move_dir == 0) {
                const Physics::Platform platform = physics.get_platform(phobj_.fhid);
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
                if (stable_target && rise > Constants::PET_JUMP_MIN_RISE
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
            if (curpos.distance(charpos) > 16) {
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
            phobj_.x = owner.x;
            phobj_.y = owner.y;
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
            if (!holding && !chase_target && (charpos - curpos).length() > 250) {
                set_position(charpos.x(), charpos.y());
                phobj_.hspeed = 0.0;
                phobj_.vspeed = 0.0;
                play_teleport_effect(charpos);
            } else {
                const int16_t stop = chase_target ? Constants::PET_SWEEP_STOP_X : 50;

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
                set_position(movement.xpos, movement.ypos);
                phobj_.fhid = movement.fh;
                break;
            case Movement::CHAIR:
                // Teleport/chair fragments carry a position, but no foothold.
                set_position(movement.xpos, movement.ypos);
                break;
            case Movement::RELATIVE:
                // Relative x/y are velocities, not a new map position.
                break;
            default:
                continue;
        }
        set_stance(movement.newstate);
    }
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

    play_warp_effect(phobj_.get_position());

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
    if (!has_warp_effect_) {
        return;
    }

    play_effect(animations_[Stance::WARP], position);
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
    sync_elapsed_ = std::min(sync_elapsed_ + Constants::TIMESTEP, 1000);
    Movement movement(phobj_, static_cast<uint8_t>(stance_ * 2 + (flip_ ? 1 : 0)));
    // These two fields are speeds in the server's absolute movement format.
    movement.lastx = static_cast<int16_t>(std::clamp(std::round(phobj_.hspeed), -32768.0, 32767.0));
    movement.lasty = static_cast<int16_t>(std::clamp(std::round(phobj_.vspeed), -32768.0, 32767.0));
    movement.duration = static_cast<int16_t>(sync_elapsed_);
    const bool changed = !last_sent_move_ || last_sent_move_->hasmoved(movement)
                         || last_sent_move_->fh != movement.fh;
    if (!force && last_sent_move_ && (sync_elapsed_ < 100 || !changed)) {
        return std::nullopt;
    }
    last_sent_move_ = movement;
    sync_elapsed_ = 0;
    return movement;
}

void PetLook::set_pickup_target(std::optional<Point<int16_t>> target) {
    pickup_target_ = target;
}

void PetLook::reset_movement() {
    last_sent_move_.reset();
    pickup_target_.reset();
    sync_elapsed_ = 0;
    blocked_ = false;
    jump_cooldown_ms_ = 0;
    was_hanging_ = false;
    rope_jump_delay_ms_ = 0;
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