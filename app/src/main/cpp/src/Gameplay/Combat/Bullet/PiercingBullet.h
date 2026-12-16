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

#include "ArcBullet.h"

namespace ms {
// 3. Piercing projectile (Iron Arrow, Dragon Pulse, Avenger, the archmage demon orbs): it
// flies the whole strip in a straight line, along the launch target, and never stops or
// disappears when it crosses a monster - Combat applies each victim's blow as its own hit
// when the flight line passes that victim. The draw-only bow is kept so Avenger's claw star
// still arcs on screen, while the logical flight line stays straight.
class PiercingBullet : public ArcBullet {
public:
    PiercingBullet(const Sprite &sprite,
                   const Char &user,
                   int32_t bulletid,
                   Point<int16_t> origin,
                   bool toleft,
                   float arc_bow = 0.0f);

    std::unique_ptr<Bullet> clone() const override;

    // The launch target fixes the flight direction; later calls keep that line instead of
    // re-homing on a victim.
    bool settarget(Point<int16_t> target) override;
    Flight update(Point<int16_t> target) override;

private:
    Point<int16_t> flight_target_ {};
};
}  // namespace ms