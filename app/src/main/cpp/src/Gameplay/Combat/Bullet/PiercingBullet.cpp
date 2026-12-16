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
#include "PiercingBullet.h"

#include <utility>

namespace ms {
PiercingBullet::PiercingBullet(const Sprite &sprite,
                               const Char &user,
                               int32_t bulletid,
                               Point<int16_t> origin,
                               bool toleft,
                               float arc_bow) :
    ArcBullet(sprite, user, bulletid, origin, toleft, arc_bow, false) {}

std::unique_ptr<Bullet> PiercingBullet::clone() const {
    return std::make_unique<PiercingBullet>(*this);
}

bool PiercingBullet::settarget(Point<int16_t> target) {
    flight_target_ = target;
    return ArcBullet::settarget(target);
}

Bullet::Flight PiercingBullet::update(Point<int16_t>) {
    // A piercing shot never re-homes: it keeps the launch line all the way out.
    return ArcBullet::update(flight_target_);
}
}  // namespace ms