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
namespace {
constexpr double PI = 3.14159265358979323846;
}  // namespace

StraightBullet::StraightBullet(const Sprite &sprite,
                               const Char &user,
                               int32_t bulletid,
                               Point<int16_t> origin,
                               bool toleft,
                               Options options) :
    Bullet(sprite, user, bulletid, origin, toleft),
    arc_(options.arc_bow, options.level_off),
    lock_target_(options.lock_target),
    glow_(options.glow) {
    if (options.spin_period_ms > 0) {
        spin_speed_ = static_cast<float>(
            2.0 * PI * 1000.0 / options.spin_period_ms);
    }

    spin_.set(0.0f);
}

bool StraightBullet::settarget(Point<int16_t> target) {
    flight_target_ = target;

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

double StraightBullet::draw_offset(float alpha) const {
    return arc_.offset_at(alpha);
}

void StraightBullet::draw_glow(const DrawArgument &args, float alpha) const {
    if (!glow_) {
        return;
    }

    // Same pose as the solid sprite, scaled up and faded to a halo. Animation::draw composes this
    // with the run's own per-frame scale and the caller's alpha, so the glow tracks the star.
    const DrawArgument halo =
        args + DrawArgument(Constants::STAR_GLOW_SCALE,
                            Constants::STAR_GLOW_SCALE,
                            Constants::STAR_GLOW_OPACITY);
    animation_.draw(halo, alpha);
}

float StraightBullet::spin_angle(float alpha) const {
    return spin_.get(alpha);
}

Bullet::Flight StraightBullet::update(Point<int16_t> target) {
    // A piercing shot never re-homes: it keeps the launch line all the way out.
    if (lock_target_) {
        target = flight_target_;
    }

    spin_ += spin_speed_ * static_cast<float>(Constants::TICK_SECONDS);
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
        // A star that lands settles its bow flat so the sprite and the spark meet with no gap;
        // an unaimed throw keeps its held apex offset.
        arc_.settle_on_arrival();
        landed_ = true;
        return Flight::FLYING;
    }

    // A flat shot keeps the original path exactly: re-aim at the victim, then advance.
    aim_at(target);
    move_obj_.move();

    // Turn the sprite along the curve rather than the chord: rising over the first half,
    // level at the top, diving into the victim on the way down (or, for a throw with nothing
    // to hit, level from the apex to the end).
    if (arc_.has_bow()) {
        const double bow_dy = arc_.advance(distance, step);
        tilt_along(xdelta, ydelta - bow_dy);
    }

    return Flight::FLYING;
}
}  // namespace ms
