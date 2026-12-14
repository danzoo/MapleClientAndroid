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
#pragma once

#include <cstdint>

#include "../Graphics/Animation.h"
#include "../Physics/PhysicsObject.h"
#include "../Template/Point.h"

namespace ms {
// Represents a projectile on a map.
class Bullet {
public:
    enum class Flight { FLYING, ARRIVED };

    // Where a shot leaves the character.
    static Point<int16_t> muzzle(Point<int16_t> origin, bool toleft);

    // rotate_period_ms is the WZ `ball/rotatePeriod`: the sprite spins once per this many
    // milliseconds while flying (the avenger star). 0 keeps the sprite fixed.
    Bullet(Animation animation,
           Point<int16_t> origin,
           bool toleft,
           int32_t rotate_period_ms = 0);

    // Lobbed variant (WZ `throw`): the shot does not home. It flies a fixed-time parabola
    // from the muzzle to whatever point settarget() names, peaking `arc_height` px above
    // the straight chord at mid-flight, and lands exactly on the point at `flight_ms`.
    Bullet(Animation animation,
           Point<int16_t> origin,
           bool toleft,
           int32_t rotate_period_ms,
           int32_t flight_ms,
           int32_t arc_height);

    void draw(double viewx, double viewy, float alpha) const;

    bool settarget(Point<int16_t> target);

    // Advances the sprite and re-aims at the live target every frame, so a moving victim
    // is followed instead of the line worked out at launch. The frame that reaches the
    // target lands exactly on it and is still drawn; the next update reports ARRIVED, so
    // the shot never vanishes short of its impact point. A lobbed bullet ignores the
    // argument and follows the parabola worked out by settarget().
    Flight update(Point<int16_t> target);

    // Current world position and flight direction, for pass-through hit tests.
    Point<double> get_position() const;
    bool is_travelling_right() const;

private:
    // Point the flight at the target. Arrival is decided by update(), which can land the
    // sprite exactly on the point instead of stopping a step short of it.
    void aim_at(Point<int16_t> target);

    Animation animation_;
    MovingObject move_obj_;
    bool flip_;
    float angle_ = 0.0f;
    float spin_ = 0.0f;
    int32_t rotate_period_ms_ = 0;
    // Set on the frame the shot lands on its target; that frame still draws there and the
    // following update reports ARRIVED.
    bool landed_ = false;

    // Lobbing (WZ `throw`): fixed start/end points, flight time and arc height. While
    // ballistic_ is set the homing path above never runs.
    bool ballistic_ = false;
    int32_t flight_ms_ = 1;
    int32_t arc_height_ = 0;
    int32_t elapsed_ms_ = 0;
    Point<double> start_;
    Point<double> end_;
};
}  // namespace ms