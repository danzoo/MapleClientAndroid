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
#include "LobBullet.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "../../../Constants.h"

namespace ms {
LobBullet::LobBullet(const Sprite &sprite,
                     const Char &user,
                     int32_t bulletid,
                     Point<int16_t> origin,
                     bool toleft,
                     int32_t flight_ms,
                     int32_t arc_height) :
    Bullet(sprite, user, bulletid, origin, toleft),
    flight_ms_(std::max(1, flight_ms)),
    arc_height_(std::max(0, arc_height)) {
    const Point<int16_t> start = muzzle(origin, toleft);

    start_ = { static_cast<double>(start.x()), static_cast<double>(start.y()) };
    end_ = start_;
}

std::unique_ptr<Bullet> LobBullet::clone() const {
    return std::make_unique<LobBullet>(*this);
}

bool LobBullet::settarget(Point<int16_t> target) {
    // The lob always flies the whole arc, even to a point right at the muzzle.
    end_ = { static_cast<double>(target.x()), static_cast<double>(target.y()) };
    flip_ = end_.x() > start_.x();
    return false;
}

Bullet::Flight LobBullet::update(Point<int16_t>) {
    advance_sprite();

    if (landed_) {
        return Flight::ARRIVED;
    }

    // Fixed-time lob: x/y travel linearly along the hand->impact chord while a symmetric arc
    // lifts the sprite and brings it back down onto the target. The frame that reaches the
    // target is still drawn there; the next update reports ARRIVED, like the homing path.
    elapsed_ms_ += Constants::TIMESTEP;
    const float t = std::min(
        1.0f, static_cast<float>(elapsed_ms_) / static_cast<float>(flight_ms_));
    const double lift = arc_height_ * 4.0 * static_cast<double>(t) * (1.0 - t);
    const double x = start_.x() + (end_.x() - start_.x()) * t;
    const double y = start_.y() + (end_.y() - start_.y()) * t - lift;

    move_obj_.set_x(x);
    move_obj_.set_y(y);

    // Tilt the sprite along the parabola's tangent. Screen Y points down, so the rising half
    // tilts up; the sign follows the same convention as aim_at().
    const double vx = end_.x() - start_.x();
    const double vy = (end_.y() - start_.y())
                      - arc_height_ * 4.0 * (1.0 - 2.0 * static_cast<double>(t));
    angle_ = static_cast<float>(
        std::atan2(vy, std::abs(vx)) * (flip_ ? 1.0 : -1.0));

    if (t >= 1.0f) {
        landed_ = true;
    }

    return Flight::FLYING;
}
}  // namespace ms