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
#include "MesoDrop.h"

namespace ms {
MesoDrop::MesoDrop(int32_t oid,
                   int32_t owner,
                   int32_t amount,
                   Point<int16_t> start,
                   Point<int16_t> dest,
                   int8_t type,
                   int8_t mode,
                   bool pd,
                   const Animation &icn) :
    Drop(oid, owner, start, dest, type, mode, pd),
    icon_(icn),
    amount_(amount) {}

void MesoDrop::draw(double viewx, double viewy, float alpha) const {
    if (!active_) {
        return;
    }

    Point<int16_t> absp = phobj_.get_absolute(viewx, viewy, alpha);
    icon_.draw({ angle_.get(alpha),
                 absp - icon_shift(icon_.get_origin(), icon_.get_dimensions()),
                 opacity_.get(alpha) },
               alpha);
}

Rectangle<int32_t> MesoDrop::bounds() const {
    return icon_bounds(icon_.get_origin(), icon_.get_dimensions());
}

Rectangle<int16_t> MesoDrop::explosion_bounds() const {
    // The blast covers the coin/bill/bag sprite plus a 50 px margin on every side, measured
    // from the drop's resting point so the idle bob never changes the damage area.
    constexpr int32_t BLAST_MARGIN = 50;
    const Point<int16_t> resting = get_pickup_position();
    const Point<int16_t> origin = icon_.get_origin();
    const Point<int16_t> dimensions = icon_.get_dimensions();

    const int32_t left = static_cast<int32_t>(resting.x()) - dimensions.x() / 2;
    const int32_t top = static_cast<int32_t>(resting.y()) - origin.y();

    return Rectangle<int16_t>(
        static_cast<int16_t>(left - BLAST_MARGIN),
        static_cast<int16_t>(left + dimensions.x() + BLAST_MARGIN),
        static_cast<int16_t>(top - BLAST_MARGIN),
        static_cast<int16_t>(top + dimensions.y() + BLAST_MARGIN));
}

bool MesoDrop::spins() const {
    return false;
}
}  // namespace ms