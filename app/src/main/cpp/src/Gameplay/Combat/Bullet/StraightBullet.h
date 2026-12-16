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

#include "Bullet.h"

namespace ms {
// 1. Basic flying projectile: homes on a live target every frame, flies straight at
// BULLET_SPEED and lands exactly on the target.
class StraightBullet : public Bullet {
public:
    StraightBullet(const Sprite &sprite,
                   const Char &user,
                   int32_t bulletid,
                   Point<int16_t> origin,
                   bool toleft);

    bool settarget(Point<int16_t> target) override;
    Flight update(Point<int16_t> target) override;
    std::unique_ptr<Bullet> clone() const override;

protected:
    // Called once per flight step after the position has advanced, for subclasses that
    // decorate the straight flight (ArcBullet recomputes its draw-only bow here).
    virtual void on_chord_step(double distance,
                               double step,
                               double xdelta,
                               double ydelta);

    // Called on the frame the shot reaches its target, before the next update reports ARRIVED.
    virtual void on_arrival();
};
}  // namespace ms