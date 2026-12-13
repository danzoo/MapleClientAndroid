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
               bool toleft,
               int32_t rotate_period_ms) :
    animation_(std::move(a)),
    flip_(toleft),
    rotate_period_ms_(rotate_period_ms) {
    const Point<int16_t> start = muzzle(origin, toleft);

    move_obj_.set_x(start.x());
    move_obj_.set_y(start.y());
}

void Bullet::draw(double viewx, double viewy, float alpha) const {
    Point<int16_t> bulletpos = move_obj_.get_absolute(viewx, viewy, alpha);
    DrawArgument args(angle_ + spin_, bulletpos, flip_, 1.0f);
    animation_.draw(args, alpha);
}

bool Bullet::settarget(Point<int16_t> target) {
    const double xdelta = target.x() - move_obj_.crnt_x();
    const double ydelta = target.y() - move_obj_.crnt_y();

    // A victim already at the muzzle is struck immediately instead of spawning a flight.
    if (std::abs(xdelta) < 10.0 && std::abs(ydelta) < 10.0) {
        return true;
    }

    aim_at(target);
    return false;
}

void Bullet::aim_at(Point<int16_t> target) {
    double xdelta = target.x() - move_obj_.crnt_x();
    double ydelta = target.y() - move_obj_.crnt_y();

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
}

Point<double> Bullet::get_position() const {
    return { move_obj_.crnt_x(), move_obj_.crnt_y() };
}

bool Bullet::is_travelling_right() const {
    return move_obj_.hspeed > 0.0;
}

Bullet::Flight Bullet::update(Point<int16_t> target) {
    animation_.update();

    // Spin the sprite at the WZ period while the flight keeps advancing. The phase is kept
    // apart from the flight tilt so the per-frame re-aim cannot reset the spin.
    if (rotate_period_ms_ > 0) {
        constexpr float TAU = 6.283185307179586f;
        spin_ += TAU * Constants::TIMESTEP / rotate_period_ms_;
        if (spin_ >= TAU) {
            spin_ -= TAU;
        }
    }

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
        landed_ = true;
        return Flight::FLYING;
    }

    aim_at(target);
    move_obj_.move();

    return Flight::FLYING;
}
}  // namespace ms