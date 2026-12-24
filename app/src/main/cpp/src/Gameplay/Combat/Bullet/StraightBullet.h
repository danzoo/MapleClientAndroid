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

#include "../../../Template/Interpolated.h"
#include "ArcOffset.h"
#include "Bullet.h"

namespace ms {
// Aimed projectile: the logical flight is the straight chord from the muzzle to the target,
// re-aimed every frame so it homes on a live victim. Per-skill variations ride on Options:
// a draw-only bow (claw stars), a halo under thin sprites, a continuous spin, and a target
// lock for piercing shots that keep their launch line instead of re-homing. Flight position,
// arrival frame and impact point always stay on the straight line.
class StraightBullet : public Bullet {
public:
    struct Options {
        // Height in pixels of the draw-only bow at mid-flight; positive lifts on screen,
        // negative drops, 0 keeps the flat line.
        float arc_bow = 0.0f;
        // A throw that never lands on anything: instead of bowing back to the chord at the
        // far end, the star climbs to its apex a STAR_ARC_APEX_FRACTION of the way into the
        // flight and then holds that offset, flying level until it leaves the strip.
        bool level_off = false;
        // Piercing shot: keep the launch target's line instead of re-homing every frame.
        bool lock_target = false;
        // Draw a scaled, faded halo under the solid sprite so a thin projectile reads on screen.
        bool glow = false;
        // Continuous additional sprite spin in ms per turn; 0 disables it.
        int32_t spin_period_ms = 0;
    };

    StraightBullet(const Sprite &sprite,
                   const Char &user,
                   int32_t bulletid,
                   Point<int16_t> origin,
                   bool toleft,
                   Options options);

    bool settarget(Point<int16_t> target) override;
    Flight update(Point<int16_t> target) override;
    std::unique_ptr<Bullet> clone() const override;

private:
    double draw_offset(float alpha) const override;
    void draw_glow(const DrawArgument &args, float alpha) const override;
    float spin_angle(float alpha) const override;

    ArcOffset arc_;
    bool lock_target_ = false;
    bool glow_ = false;
    Point<int16_t> flight_target_ {};
    Linear<float> spin_ {};
    float spin_speed_ = 0.0f;
};
}  // namespace ms
