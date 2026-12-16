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
// 4. Parabolic / lobbed projectile (WZ `throw`): it does not home. It flies a fixed-time
// parabola from the muzzle to whatever point settarget() names, peaking `arc_height` pixels
// above the straight chord at mid-flight, and lands exactly on that point at `flight_ms`.
class LobBullet : public Bullet {
public:
    LobBullet(const Sprite &sprite,
              const Char &user,
              int32_t bulletid,
              Point<int16_t> origin,
              bool toleft,
              int32_t flight_ms,
              int32_t arc_height);

    bool settarget(Point<int16_t> target) override;
    Flight update(Point<int16_t> target) override;
    std::unique_ptr<Bullet> clone() const override;

private:
    int32_t flight_ms_ = 1;
    int32_t arc_height_ = 0;
    int32_t elapsed_ms_ = 0;
    Point<double> start_;
    Point<double> end_;
};
}  // namespace ms