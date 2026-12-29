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
#include "ItemDrop.h"

#include <imgwz/wz.hpp>

namespace ms {
namespace {
const char *aura_tier(int8_t affixcount) {
    switch (affixcount) {
        case 1: return "Rare";
        case 2: return "Unique";
        case 3: return "Epic";
        default: return nullptr;
    }
}
}  // namespace

ItemDrop::ItemDrop(int32_t oid,
                   int32_t owner,
                   Point<int16_t> start,
                   Point<int16_t> dest,
                   int8_t type,
                   int8_t mode,
                   int32_t iid,
                   bool pd,
                   const Texture &icn,
                   int8_t affixcount) :
    Drop(oid, owner, start, dest, type, mode, pd),
    icon_(icn),
    item_id_(iid),
    has_aura_(false) {
    if (const char *tier = aura_tier(affixcount)) {
        img::node aura = img::wz::effect["BasicEff.img"]["dropItemAura"];

        if (aura) {
            img::node tier_node = aura[tier];

            if (tier_node) {
                aura_back_ = Animation(tier_node["back"]);
                aura_front_ = Animation(tier_node["front"]);
                has_aura_ = true;
            }
        }
    }
}

int8_t ItemDrop::update(const Physics &physics) {
    const int8_t layer = Drop::update(physics);

    if (layer < 0) {
        return layer;
    }

    if (has_aura_ && landed() && !claimed()) {
        aura_back_.update();
        aura_front_.update();
    }

    return layer;
}

void ItemDrop::draw(double viewx, double viewy, float alpha) const {
    if (!active_) {
        return;
    }

    Point<int16_t> absp = phobj_.get_absolute(viewx, viewy, alpha);
    const float opacity = opacity_.get(alpha);
    const bool show_aura = has_aura_ && landed() && !claimed();

    if (show_aura) {
        aura_back_.draw({ absp, opacity }, alpha);
    }

    icon_.draw({ angle_.get(alpha),
                 absp - icon_shift(icon_.get_origin(), icon_.get_dimensions()),
                 opacity });

    if (show_aura) {
        aura_front_.draw({ absp, opacity }, alpha);
    }
}

Rectangle<int32_t> ItemDrop::bounds() const {
    return icon_bounds(icon_.get_origin(), icon_.get_dimensions());
}

int32_t ItemDrop::itemid() const {
    return item_id_;
}
}  // namespace ms