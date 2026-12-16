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
#include "StraightBullet.h"

#include <cmath>
#include <utility>

#include "../../../Constants.h"

namespace ms {
StraightBullet::StraightBullet(const Sprite &sprite,
                               const Char &user,
                               int32_t bulletid,
                               Point<int16_t> origin,
                               bool toleft) :
    Bullet(sprite, user, bulletid, origin, toleft) {}

bool StraightBullet::settarget(Point<int16_t> target) {
    const double xdelta = target.x() - move_obj_.crnt_x();
    const double ydelta = target.y() - move_obj_.crnt_y();

    // A victim already at the muzzle is struck immediately instead of spawning a flight.
    if (std::abs(xdelta) < 10.0 && std::abs(ydelta) < 10.0) {
        return true;
    }

    aim_at(target);
    return false;
}

std::unique_ptr<Bullet> StraightBullet::clone() const {
    return std::make_unique<StraightBullet>(*this);
}

void StraightBullet::on_chord_step(double, double, double, double) {}

void StraightBullet::on_arrival() {}

Bullet::Flight StraightBullet::update(Point<int16_t> target) {
    advance_sprite();

    if (landed_) {
        return Flight::ARRIVED;
    }

    // Home in on the live target: the direction is re-derived every frame instead of being
    // frozen at launch, so a walking or flying victim stays in the shot's path.
    const double xdelta = target.x() - move_obj_.crnt_x();
    const double ydelta = target.y() - move_obj_.crnt_y();
    const double distance = std::hypot(xdelta, ydelta);
    const double step = Constants::BULLET_SPEED * Constants::TICK_SECONDS;

    // Do not stop short of the target: the frame that covers the remaining distance lands
    // exactly on it and is still drawn there. The next update reports ARRIVED, and the hit
    // flash is pinned to this same point, so the shot disappears where the flash appears.
    if (distance <= step) {
        move_obj_.set_x(target.x());
        move_obj_.set_y(target.y());
        on_arrival();
        landed_ = true;
        return Flight::FLYING;
    }

    // A flat shot keeps the original path exactly: re-aim at the victim, then advance.
    aim_at(target);
    move_obj_.move();
    on_chord_step(distance, step, xdelta, ydelta);

    return Flight::FLYING;
}
}  // namespace ms