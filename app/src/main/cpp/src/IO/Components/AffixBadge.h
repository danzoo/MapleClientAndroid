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

#include <cstddef>
#include <cstdint>
#include <map>

#include "../../Graphics/Texture.h"

namespace ms {
// The affix marker worn by an equipped piece: the quality triangle in the icon's top-left corner
// and the tinted halo behind the icon, both keyed by how many affixes the piece carries. Shared
// so the bag and other windows showing the same piece draw it identically.
class AffixBadge {
public:
    AffixBadge();

    // `cell` is the top-left of the 32x32 box the item icon sits in. The halo is built once per
    // item id from the icon's silhouette and cached.
    void draw_glow(Point<int16_t> cell,
                   int32_t item_id,
                   const Texture &icon,
                   size_t affixes) const;

    void draw_badge(Point<int16_t> cell, size_t affixes) const;

private:
    Texture badge_1_;
    Texture badge_2_;
    Texture badge_3_;
    mutable std::map<int32_t, Texture> glows_;
};
}  // namespace ms
