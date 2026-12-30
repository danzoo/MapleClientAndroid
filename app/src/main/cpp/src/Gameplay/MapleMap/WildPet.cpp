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
#include "WildPet.h"

#include <imgwz/wz.hpp>

#include <algorithm>
#include <cmath>
#include <string>

#include "../../Constants.h"
#include "../../Graphics/DrawArgument.h"
#include "../Physics/PhysicsParams.h"

namespace ms {
namespace {
// Keep enough room ahead that a hop cannot carry the pet off the end of its platform.
constexpr int32_t HOP_CLEARANCE = 80;
// A pet hops a little higher than before, scaling with the character jump from the physics archive.
constexpr double HOP_SPEED_FACTOR = 0.85;
}  // namespace

WildPet::WildPet(const Physics &physics,
                 int32_t oid,
                 int32_t item_id,
                 Point<int16_t> position,
                 uint16_t fhid) :
    MapObject(oid) {
    img::node src = img::wz::item["Pet"][std::to_string(item_id) + ".img"];
    move_ = Animation(src["move"]);
    stand_ = Animation(src["stand0"]);
    jump_ = Animation(src["jump"]);
    if (!src["stand0"]) {
        stand_ = move_;
    }
    if (!src["jump"]) {
        jump_ = move_;
    }

    img::node poof_src = img::wz::effect["BasicEff.img"]["Transform"];
    if (poof_src) {
        poof_ = Animation(poof_src);
    }

    const FootholdTree &fht = physics.get_fht();
    const Point<int16_t> ground = physics.get_y_below(position);

    uint16_t grounded_fh = 0;
    if (fhid) {
        const Foothold &fh = fht.get_foothold(fhid);
        if (fh.id() && !fh.is_wall()) {
            grounded_fh = fhid;
        }
    }
    if (!grounded_fh) {
        grounded_fh = fht.get_fhid_below(ground.x(), ground.y() - 2.0);
    }

    phobj_.type = PhysicsObject::Type::NORMAL;
    phobj_.onground = true;
    phobj_.fhid = grounded_fh;
    phobj_.set_flag(PhysicsObject::Flag::TURN_AT_EDGES);

    Point<int16_t> spawn = ground;
    if (grounded_fh) {
        const Foothold &fh = fht.get_foothold(grounded_fh);
        phobj_.fhlayer = fh.layer();
        spawn = Point<int16_t>(ground.x(), static_cast<int16_t>(std::lround(fh.ground_below(ground.x()))));
    }
    set_position(spawn);

    const Physics::Platform platform = physics.get_platform(grounded_fh);
    if (platform.right > platform.left) {
        patrol_left_ = std::max<int16_t>(platform.left, spawn.x() - 220);
        patrol_right_ = std::min<int16_t>(platform.right, spawn.x() + 220);
        if (patrol_left_ > patrol_right_) {
            patrol_left_ = patrol_right_ = spawn.x();
        }
    } else {
        patrol_left_ = spawn.x() - 100;
        patrol_right_ = spawn.x() + 100;
    }

    direction_ = randomizer_.next_bool() ? 1 : -1;
    moving_ = true;
    flipped_ = direction_ > 0;
    stance_ = Stance::STAND;
    action_timer_ = randomizer_.next_int<int32_t>(900, 2100);
    opacity_.set(0.0f);
}

void WildPet::draw(double viewx, double viewy, float alpha) const {
    Point<int16_t> absp = phobj_.get_absolute(viewx, viewy, alpha);
    const float opacity = disappearing_ ? disappear_opacity_ : opacity_.get(alpha);

    if (opacity > 0.0f) {
        active_animation().draw(DrawArgument(absp, flipped_, opacity), alpha);
    }

    if (disappearing_ && poof_.get_total_delay() > 0) {
        poof_.draw(DrawArgument(absp), alpha);
    }
}

void WildPet::collect_textures(std::vector<const Texture *> &textures) const {
    move_.collect_textures(textures);
    stand_.collect_textures(textures);
    jump_.collect_textures(textures);
    poof_.collect_textures(textures);
}

int8_t WildPet::update(const Physics &physics) {
    if (disappearing_) {
        if (disappear_ms_ <= Constants::TIMESTEP) {
            deactivate();
            return -1;
        }

        disappear_ms_ -= Constants::TIMESTEP;
        disappear_opacity_ = disappear_start_opacity_ *
                             static_cast<float>(disappear_ms_) /
                             static_cast<float>(disappear_total_ms_);

        if (jumping_) {
            // Let a pet caught mid-hop finish landing while it fades.
            phobj_.hforce = 0.0;
            physics.move_object(phobj_);
            if (phobj_.onground) {
                jumping_ = false;
            }
        }

        if (poof_.get_total_delay() > 0) {
            poof_.update();
        }
        active_animation().update();

        return phobj_.fhlayer;
    }

    if (fade_in_) {
        opacity_ += static_cast<float>(Constants::TIMESTEP) / Constants::WILD_PET_FADE_MS;
        if (opacity_.get() >= 1.0f) {
            opacity_.set(1.0f);
            fade_in_ = false;
        }
    }

    action_timer_ -= Constants::TIMESTEP;
    if (action_timer_ <= 0) {
        roll_next_action();
    }

    const int16_t x = phobj_.get_x();
    if (!jumping_) {
        if (direction_ < 0 && x <= patrol_left_ + 8) {
            direction_ = 1;
        } else if (direction_ > 0 && x >= patrol_right_ - 8) {
            direction_ = -1;
        }
    }

    if (jumping_) {
        phobj_.hforce = 0.0;
    } else if (moving_) {
        const double drive = PhysicsParams::ground_drive(PhysicsParams::walk_speed());
        phobj_.set_flag(PhysicsObject::Flag::TURN_AT_EDGES);
        phobj_.hforce = direction_ > 0 ? drive : -drive;
        flipped_ = direction_ > 0;
    } else {
        phobj_.hforce = 0.0;
    }

    if (jumping_) {
        set_stance(Stance::JUMP);
    } else {
        set_stance(moving_ ? Stance::MOVE : Stance::STAND);
    }

    physics.move_object(phobj_);

    if (jumping_ && phobj_.onground) {
        jumping_ = false;
        set_stance(moving_ ? Stance::MOVE : Stance::STAND);
    }

    active_animation().update();

    return phobj_.fhlayer;
}

Rectangle<int16_t> WildPet::get_touch_bounds() const {
    const Point<int16_t> pos = get_position();
    return Rectangle<int16_t>(static_cast<int16_t>(pos.x() - 22),
                              static_cast<int16_t>(pos.x() + 22),
                              static_cast<int16_t>(pos.y() - 38),
                              pos.y());
}

void WildPet::begin_disappear() {
    if (disappearing_) {
        return;
    }

    disappearing_ = true;
    set_moving(false);
    set_stance(Stance::STAND);
    phobj_.hforce = 0.0;
    disappear_start_opacity_ = opacity_.get();
    disappear_opacity_ = disappear_start_opacity_;
    const uint32_t total = poof_.get_total_delay();
    disappear_total_ms_ = total > 0
                              ? static_cast<uint16_t>(total)
                              : static_cast<uint16_t>(Constants::WILD_PET_FADE_MS);
    disappear_ms_ = disappear_total_ms_;
}

bool WildPet::is_disappearing() const {
    return disappearing_;
}

void WildPet::set_stance(Stance stance) {
    if (stance_ != stance) {
        stance_ = stance;
        active_animation().reset();
    }
}

void WildPet::set_moving(bool moving) {
    moving_ = moving;
    if (!jumping_) {
        set_stance(moving_ ? Stance::MOVE : Stance::STAND);
    }
}

void WildPet::roll_next_action() {
    if (jumping_) {
        action_timer_ = randomizer_.next_int<int32_t>(400, 900);
        return;
    }

    const int32_t roll = randomizer_.next_int<int32_t>(0, 100);
    if (moving_) {
        if (roll < 18) {
            direction_ = static_cast<int8_t>(-direction_);
            set_moving(true);
            action_timer_ = randomizer_.next_int<int32_t>(900, 1800);
        } else if (roll < 66) {
            set_moving(false);
            action_timer_ = randomizer_.next_int<int32_t>(1800, 4200);
        } else if (roll < 82 && can_hop_ahead()) {
            start_jump();
            set_moving(true);
            action_timer_ = randomizer_.next_int<int32_t>(900, 1800);
        } else {
            set_moving(true);
            action_timer_ = randomizer_.next_int<int32_t>(900, 1800);
        }
    } else if (roll < 40) {
        if (roll < 14) {
            start_jump();
        }
        action_timer_ = randomizer_.next_int<int32_t>(1200, 2800);
    } else {
        direction_ = randomizer_.next_bool() ? 1 : -1;
        set_moving(true);
        if (roll < 55 && can_hop_ahead()) {
            start_jump();
        }
        action_timer_ = randomizer_.next_int<int32_t>(900, 1700);
    }
}

void WildPet::start_jump() {
    if (jumping_ || !phobj_.onground) {
        return;
    }

    const double hop_speed = PhysicsParams::jump_speed() * HOP_SPEED_FACTOR;
    phobj_.vforce = -hop_speed / Constants::TICK_SECONDS;
    jumping_ = true;
    set_stance(Stance::JUMP);
}

bool WildPet::can_hop_ahead() const {
    const double x = phobj_.crnt_x();
    return direction_ > 0 ? patrol_right_ - x >= HOP_CLEARANCE
                          : x - patrol_left_ >= HOP_CLEARANCE;
}

Animation &WildPet::active_animation() {
    switch (stance_) {
        case Stance::MOVE: return move_;
        case Stance::JUMP: return jump_;
        default: return stand_;
    }
}

const Animation &WildPet::active_animation() const {
    switch (stance_) {
        case Stance::MOVE: return move_;
        case Stance::JUMP: return jump_;
        default: return stand_;
    }
}
}  // namespace ms
