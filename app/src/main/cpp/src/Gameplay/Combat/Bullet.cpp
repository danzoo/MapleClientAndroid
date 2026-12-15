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

#include <algorithm>
#include <cmath>
#include <utility>

#include "../../Constants.h"

#ifdef MS_DEBUG_HITBOXES
#include "../../Graphics/GraphicsGL.h"
#endif

namespace ms {
namespace {
constexpr double PI = 3.14159265358979323846;
constexpr float TAU = 6.283185307179586f;
}  // namespace

Point<int16_t> Bullet::muzzle(Point<int16_t> origin, bool toleft) {
    return Point<int16_t>(origin.x() + (toleft ? -Constants::MUZZLE_X : Constants::MUZZLE_X),
                          origin.y() + Constants::SHOOT_LINE_Y);
}

Bullet::Bullet(Animation a,
               Point<int16_t> origin,
               bool toleft,
               int32_t rotate_period_ms,
               float arc_bow,
               float spin_phase) :
    animation_(std::move(a)),
    flip_(toleft),
    rotate_period_ms_(rotate_period_ms),
    arc_bow_(arc_bow) {
    const Point<int16_t> start = muzzle(origin, toleft);

    move_obj_.set_x(start.x());
    move_obj_.set_y(start.y());
    launch_ = Point<double>(start.x(), start.y());

    if (rotate_period_ms_ > 0) {
        spin_ = std::fmod(spin_phase, TAU);

        if (spin_ < 0.0f) {
            spin_ += TAU;
        }
    }
}

Bullet::Bullet(Animation a,
               Point<int16_t> origin,
               bool toleft,
               int32_t rotate_period_ms,
               int32_t flight_ms,
               int32_t arc_height) :
    animation_(std::move(a)),
    flip_(toleft),
    rotate_period_ms_(rotate_period_ms),
    ballistic_(true),
    flight_ms_(std::max(1, flight_ms)),
    arc_height_(std::max(0, arc_height)) {
    const Point<int16_t> start = muzzle(origin, toleft);

    start_ = { static_cast<double>(start.x()), static_cast<double>(start.y()) };
    end_ = start_;
    move_obj_.set_x(start.x());
    move_obj_.set_y(start.y());
}

void Bullet::draw(double viewx, double viewy, float alpha) const {
    Point<int16_t> bulletpos = move_obj_.get_absolute(viewx, viewy, alpha);
    // The bow only moves the picture. Sampling it at the same interpolation fraction as the
    // position keeps the sprite on the smooth path between two ticks; the flight itself is
    // the straight line, so arrival, hit tests and the impact flash are a flat shot's.
    const double bow =
        bow_offset_.normalized() ? bow_offset_.get() : bow_offset_.get(alpha);
    bulletpos.shift_y(static_cast<int16_t>(std::lround(bow)));
    DrawArgument args(angle_ + spin_, bulletpos, flip_, 1.0f);
    animation_.draw(args, alpha);
}

bool Bullet::settarget(Point<int16_t> target) {
    if (ballistic_) {
        // The lob always flies the whole arc, even to a point right at the muzzle.
        end_ = { static_cast<double>(target.x()), static_cast<double>(target.y()) };
        flip_ = end_.x() > start_.x();
        return false;
    }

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
    aim_target_ = target;

    const double xdelta = target.x() - move_obj_.crnt_x();
    const double ydelta = target.y() - move_obj_.crnt_y();

    // Normalize the firing direction so every shot travels at the same speed,
    // regardless of target distance or height. Only the flight duration changes.
    const double distance = std::hypot(xdelta, ydelta);
    move_obj_.hspeed = Constants::BULLET_SPEED * xdelta / distance;
    move_obj_.vspeed = Constants::BULLET_SPEED * ydelta / distance;

    // The unflipped sprite faces left. Rotate its horizontal facing to the actual
    // direction; screen Y points down, so leftward shots need the opposite angle.
    flip_ = xdelta > 0.0;
    angle_ = static_cast<float>(
        std::atan2(ydelta, std::abs(xdelta)) * (flip_ ? 1.0 : -1.0));
}

void Bullet::tilt_along(double dx, double dy) {
    // The same rotation rule as aim_at, but it leaves the facing alone: a lob that turns over
    // must not flip the sprite back and forth on the way.
    angle_ = static_cast<float>(
        std::atan2(dy, std::abs(dx)) * (flip_ ? 1.0 : -1.0));
}

Point<double> Bullet::get_position() const {
    return { move_obj_.crnt_x(), move_obj_.crnt_y() };
}

bool Bullet::is_travelling_right() const {
    return move_obj_.hspeed > 0.0;
}

#ifdef MS_DEBUG_HITBOXES
void Bullet::draw_debug_path(double viewx, double viewy) const {
    if (arc_bow_ == 0.0f) {
        return;
    }

    const double dx = aim_target_.x() - launch_.x();
    const double dy = aim_target_.y() - launch_.y();
    const double length = std::hypot(dx, dy);

    if (length < 1.0) {
        return;
    }

    // Walk the same bow the sprite is riding, so the debug build shows the curve starting on
    // the muzzle and ending on the victim while the shot is in the air. Lifting bows are cyan
    // and dropping bows violet, which tells the several stars of one throw apart.
    const Color color = arc_bow_ > 0.0f
        ? Color(0.15f, 0.95f, 1.0f, 0.85f)
        : Color(0.85f, 0.45f, 1.0f, 0.85f);
    // Same total the flight itself uses, so the drawn curve is the one the star is on rather
    // than a close approximation drawn from the remaining distance alone.
    const double total = flown_ + length;
    const double bow_scale =
        std::min(1.0, total / Constants::STAR_ARC_FULL_BOW_DISTANCE);

    constexpr int SAMPLES = 12;
    Point<double> previous(launch_.x() + viewx, launch_.y() + viewy);

    for (int i = 1; i <= SAMPLES; ++i) {
        const double along = static_cast<double>(i) / SAMPLES;
        const double bow = arc_bow_ * bow_scale * std::sin(PI * along);
        const Point<double> next(launch_.x() + dx * along + viewx,
                                 launch_.y() + dy * along - bow + viewy);
        GraphicsGL::get().draw_debug_line(previous, next, color);
        previous = next;
    }
}
#endif

Bullet::Flight Bullet::update(Point<int16_t> target) {
    animation_.update();
    aim_target_ = target;

    // Spin the sprite at the WZ period while the flight keeps advancing. The phase is kept
    // apart from the flight tilt so the per-frame re-aim cannot reset the spin.
    if (rotate_period_ms_ > 0) {
        spin_ += TAU * Constants::TIMESTEP / rotate_period_ms_;

        if (spin_ >= TAU) {
            spin_ -= TAU;
        }
    }

    if (landed_) {
        return Flight::ARRIVED;
    }

    if (ballistic_) {
        // Fixed-time lob: x/y travel linearly along the hand->impact chord while a
        // symmetric arc lifts the sprite and brings it back down onto the target. The
        // frame that reaches the target is still drawn there; the next update reports
        // ARRIVED, like the homing path.
        elapsed_ms_ += Constants::TIMESTEP;
        const float t = std::min(
            1.0f, static_cast<float>(elapsed_ms_) / static_cast<float>(flight_ms_));
        const double lift = arc_height_ * 4.0 * static_cast<double>(t) * (1.0 - t);
        const double x = start_.x() + (end_.x() - start_.x()) * t;
        const double y = start_.y() + (end_.y() - start_.y()) * t - lift;

        move_obj_.set_x(x);
        move_obj_.set_y(y);

        // Tilt the sprite along the parabola's tangent. Screen Y points down, so the
        // rising half tilts up; the sign follows the same convention as aim_at().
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
        // Settle the bow as it comes in. The arc has already flattened to nothing at this
        // end, and the flash is drawn on the straight line, so the last frame leaves no gap
        // between the sprite and the spark.
        bow_offset_ = 0.0;
        landed_ = true;
        return Flight::FLYING;
    }

    // A flat shot keeps the original path exactly: re-aim at the victim, then advance.
    aim_at(target);
    move_obj_.move();
    flown_ += step;

    if (arc_bow_ == 0.0f) {
        return Flight::FLYING;
    }

    // A bowed star flies that same chord; the arc is only the offset draw() adds, so the
    // flight position, the arrival frame and the impact point are a flat shot's.
    //
    // How far along its whole flight the star is, 0 at the muzzle and 1 at the victim. Both
    // ends are live, so a victim walking into or away from the shot only stretches or
    // squeezes the arc instead of making it jump.
    const double rest = distance - step;
    const double total = flown_ + rest;
    const double along = total > 0.0 ? flown_ / total : 1.0;
    // A short throw gets only a share of the bow, so a point-blank star cannot loop.
    const double bow_scale =
        std::min(1.0, total / Constants::STAR_ARC_FULL_BOW_DISTANCE);
    // The bow lifts the sprite straight up the screen whichever way the shot travels, so a
    // star thrown left rises exactly like one thrown right instead of swapping ends.
    const double bow = arc_bow_ * bow_scale * std::sin(PI * along);
    bow_offset_ = -bow;

    // Turn the sprite along the curve rather than the chord: rising over the first half, level
    // at the top, diving into the victim on the way down. The bow's rate is per fraction of the
    // flight, so it is divided by the whole chord to become slope per pixel and then scaled by
    // the distance still to fly, which puts it in the same units as the deltas below.
    const double swing = arc_bow_ * bow_scale * PI * std::cos(PI * along)
                         * (distance / total);
    tilt_along(xdelta, ydelta - swing);

    return Flight::FLYING;
}
}  // namespace ms