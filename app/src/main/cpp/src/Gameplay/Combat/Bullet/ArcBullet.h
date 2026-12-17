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

#include "ArcOffset.h"
#include "StraightBullet.h"

namespace ms {
// 2. Arc-flying throwing star: the same homing chord as StraightBullet, with a draw-only bow
// that lifts (or drops) the sprite off the line and turns it along the curve. The logical
// flight position, arrival frame and impact point stay exactly on the straight line.
//
// arc_bow bows the drawn flight off the straight muzzle-to-victim line. Positive always lifts
// the sprite up the screen and negative always drops it, whichever way the shot travels; 0
// keeps the flat line. level_off marks a throw that never lands on anything: instead of
// bowing back to the chord at the far end, the star climbs to its apex a
// STAR_ARC_APEX_FRACTION of the way into the flight and then holds that offset, flying level
// until it leaves the strip.
class ArcBullet : public StraightBullet {
public:
    ArcBullet(const Sprite &sprite,
              const Char &user,
              int32_t bulletid,
              Point<int16_t> origin,
              bool toleft,
              float arc_bow,
              bool level_off = false);

    std::unique_ptr<Bullet> clone() const override;

protected:
    void on_chord_step(double distance,
                       double step,
                       double xdelta,
                       double ydelta) override;
    void on_arrival() override;
    double draw_offset(float alpha) const override;
    void draw_glow(const DrawArgument &args, float alpha) const override;

private:
    ArcOffset arc_;
};
}  // namespace ms