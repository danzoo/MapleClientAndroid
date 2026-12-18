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
#include "AvengerBullet.h"

#include <cmath>
#include <utility>

#include "../../../Constants.h"

namespace ms {
AvengerBullet::AvengerBullet(const Sprite &sprite,
                             const Char &user,
                             int32_t bulletid,
                             Point<int16_t> origin,
                             bool toleft,
                             float arc_bow,
                             int32_t rotate_period_ms) :
    PiercingBullet(sprite, user, bulletid, origin, toleft, arc_bow) {
    if (rotate_period_ms > 0) {
        spin_speed_ = static_cast<float>(
            2.0 * 3.14159265358979323846 * 1000.0 / rotate_period_ms);
    }

    spin_.set(0.0f);
}

std::unique_ptr<Bullet> AvengerBullet::clone() const {
    return std::make_unique<AvengerBullet>(*this);
}

Bullet::Flight AvengerBullet::update(Point<int16_t> target) {
    spin_ += spin_speed_ * static_cast<float>(Constants::TICK_SECONDS);

    return PiercingBullet::update(target);
}

void AvengerBullet::draw_glow(const DrawArgument &, float) const {}

float AvengerBullet::spin_angle(float alpha) const {
    return spin_.get(alpha);
}
}  // namespace ms
