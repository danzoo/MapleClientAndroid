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
#include "Bullet.h"

#include <cmath>
#include <utility>

#include "../../Constants.h"

namespace ms {

Point<int16_t> Bullet::muzzle(Point<int16_t> origin, bool toleft) {
    return Point<int16_t>(origin.x() + (toleft ? -Constants::MUZZLE_X : Constants::MUZZLE_X),
                          origin.y() + Constants::SHOOT_LINE_Y);
}

Bullet::Bullet(Animation a,
               Point<int16_t> origin,
               bool toleft) :
    animation_(std::move(a)),
    flip_(toleft) {
    const Point<int16_t> start = muzzle(origin, toleft);

    move_obj_.set_x(start.x());
    move_obj_.set_y(start.y());
}

void Bullet::draw(double viewx, double viewy, float alpha) const {
    Point<int16_t> bulletpos = move_obj_.get_absolute(viewx, viewy, alpha);
    DrawArgument args(angle_, bulletpos, flip_, 1.0f);
    animation_.draw(args, alpha);
}

bool Bullet::settarget(Point<int16_t> target) {
    double xdelta = target.x() - move_obj_.crnt_x();
    double ydelta = target.y() - move_obj_.crnt_y();

    if (std::abs(xdelta) < 10.0) {
        return true;
    }

    flip_ = xdelta > 0.0;

    // Normalize the firing direction so every shot travels at the same speed,
    // regardless of target distance or height. Only the flight duration changes.
    const double distance = std::hypot(xdelta, ydelta);
    move_obj_.hspeed = Constants::BULLET_SPEED * xdelta / distance;
    move_obj_.vspeed = Constants::BULLET_SPEED * ydelta / distance;

    // The unflipped sprite faces left. Rotate its horizontal facing to the actual
    // velocity; screen Y points down, so leftward shots need the opposite angle.
    angle_ = static_cast<float>(
        std::atan2(move_obj_.vspeed, std::abs(move_obj_.hspeed)) * (flip_ ? 1.0 : -1.0));

    return false;
}

Point<double> Bullet::get_position() const {
    return { move_obj_.crnt_x(), move_obj_.crnt_y() };
}

bool Bullet::is_travelling_right() const {
    return move_obj_.hspeed > 0.0;
}

Bullet::Flight Bullet::update(Point<int16_t> target) {
    animation_.update();

    const Point<double> before(move_obj_.crnt_x(), move_obj_.crnt_y());
    const bool to_right = move_obj_.hspeed > 0.0;
    const auto has_arrived = [to_right](double xdelta) {
        // Mirror the same ten-pixel arrival tolerance for both flight directions.
        return to_right ? xdelta < 10 : xdelta > -10;
    };
    if (has_arrived(target.x() - before.x())) {
        // A moving target may have reached/passed the arrow since the previous update.
        return Flight::ARRIVED;
    }

    move_obj_.move();

    return has_arrived(target.x() - move_obj_.crnt_x())
        ? Flight::ARRIVED : Flight::FLYING;
}
}  // namespace ms