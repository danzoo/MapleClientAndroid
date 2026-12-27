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
#include "OtherChar.h"

#include "../Constants.h"

namespace ms {
OtherChar::OtherChar(int32_t id,
                     const CharLook &lk,
                     uint8_t lvl,
                     int16_t jb,
                     const std::string &nm,
                     int8_t st,
                     Point<int16_t> pos) :
    Char(id, lk, nm) {
    level_ = lvl;
    job_ = jb;
    set_position(pos);

    last_move_.xpos = pos.x();
    last_move_.ypos = pos.y();
    last_move_.newstate = st;
    timer_ = 0;

    attack_speed_ = 6;
    attacking_ = false;
}

int8_t OtherChar::update(const Physics &physics) {
    if (leaving_) {
        if (leave_ms_ <= Constants::TIMESTEP) {
            deactivate();
            return -1;
        }

        leave_ms_ -= Constants::TIMESTEP;

        const uint16_t fade_ms =
            leave_total_ms_ > leave_hold_ms_ ? leave_total_ms_ - leave_hold_ms_ : 1;
        leave_opacity_ = leave_ms_ >= fade_ms
                             ? 1.0f
                             : static_cast<float>(leave_ms_)
                                   / static_cast<float>(fade_ms);

        // Freeze the pose where the leave packet caught the character; the look and the
        // disappear effect keep advancing so the body fades while the poof plays out.
        phobj_.hspeed = 0.0;
        phobj_.vspeed = 0.0;
        Char::update(physics, get_stancespeed());

        return get_layer();
    }

    if (timer_ > Constants::TIMESTEP) {
        timer_ -= Constants::TIMESTEP;
    } else if (timer_ > 0) {
        if (!movements_.empty()) {
            last_move_ = movements_.front();
            movements_.pop();
        } else {
            timer_ = 0;
        }
    }

    if (!attacking_) {
        uint8_t laststate = last_move_.newstate;
        set_state(laststate);
    }

    // Another client's character is told where it should be, so the whole gap left to cover is
    // spent in this one tick - which is a distance, not a speed quoted in the old timestep.
    phobj_.hspeed = (last_move_.xpos - phobj_.crnt_x()) / Constants::TICK_SECONDS;
    phobj_.vspeed = (last_move_.ypos - phobj_.crnt_y()) / Constants::TICK_SECONDS;
    phobj_.move();

    physics.get_fht().update_fh(phobj_);

    bool aniend = Char::update(physics, get_stancespeed());

    if (aniend && attacking_) {
        attacking_ = false;
        // Restore the movement stance now rather than on the next tick's state update: the
        // look fell back to stand1 when the action ended, and a mounted rider would flash it
        // for a frame before the riding pose returns.
        set_state(last_move_.newstate);
    }

    return get_layer();
}

void OtherChar::begin_leave() {
    if (leaving_) {
        return;
    }

    leaving_ = true;

    const bool climbing = is_climbing();
    const CharEffect::Id effect =
        climbing ? CharEffect::Id::TRANSFORM_ON_LADDER
                 : CharEffect::Id::TRANSFORM;

    // Stay fully opaque until the smoke reaches its widest frame, then fade over what is left
    // of the effect so the body and the poof finish on the same frame.
    const Animation &anim = char_effect(effect);
    leave_total_ms_ = static_cast<uint16_t>(anim.get_total_delay());
    leave_hold_ms_ = static_cast<uint16_t>(anim.get_peak_frame_delay());
    leave_ms_ = leave_total_ms_;

    show_effect_id(effect);

    // Pets puff away at their own spot along with the owner. The pet riding the climber's
    // back only fades with the body, without a second puff over the player's.
    if (!climbing) {
        for (auto &pet : pets_) {
            if (pet.get_itemid() && pet.get_stance() != PetLook::Stance::HANG) {
                pet.play_disappear_effect(anim);
            }
        }
    }
}

bool OtherChar::is_leaving() const {
    return leaving_;
}

void OtherChar::send_movement(const std::vector<Movement> &newmoves) {
    movements_.push(newmoves.back());

    if (timer_ == 0) {
        timer_ = Constants::OTHERCHAR_BUFFER_MS;
    }
}

void OtherChar::update_skill(int32_t skillid, uint8_t skilllevel) {
    skill_levels_[skillid] = skilllevel;
}

void OtherChar::update_speed(uint8_t as) {
    attack_speed_ = as;
}

void OtherChar::update_look(const LookEntry &newlook) {
    look_ = newlook;

    uint8_t laststate = last_move_.newstate;
    set_state(laststate);
}

int8_t OtherChar::get_integer_attackspeed() const {
    return attack_speed_;
}

uint16_t OtherChar::get_level() const {
    return level_;
}

int32_t OtherChar::get_skilllevel(int32_t skillid) const {
    auto iter = skill_levels_.find(skillid);

    if (iter == skill_levels_.end()) {
        return 0;
    }

    return iter->second;
}
}  // namespace ms