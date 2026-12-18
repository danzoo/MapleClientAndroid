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
#include "PiercingBullet.h"

namespace ms {
// 4. Avenger (4111005) 大飞镖: the same piercing claw star as PiercingBullet, but the big
// dart spins through its WZ `ball/rotatePeriod` and skips the thin-star glow underlay -
// its 72px sprite is broad enough to read on its own without a halo behind it.
class AvengerBullet : public PiercingBullet {
public:
    AvengerBullet(const Sprite &sprite,
                  const Char &user,
                  int32_t bulletid,
                  Point<int16_t> origin,
                  bool toleft,
                  float arc_bow,
                  int32_t rotate_period_ms);

    std::unique_ptr<Bullet> clone() const override;

    Flight update(Point<int16_t> target) override;

private:
    void draw_glow(const DrawArgument &args, float alpha) const override;
    float spin_angle(float alpha) const override;

    Linear<float> spin_ {};
    float spin_speed_ = 0.0f;
};
}  // namespace ms
