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

#include <unordered_map>
#include <vector>

#include "Layer.h"
#include "Portal.h"

namespace ms {
class FootholdTree;

// Collection of portals on a map
// Draws and updates portals
// Also contains methods for using portals and obtaining spawn points
class MapPortals {
public:
    static void init();

    MapPortals(const img::node &source,
               int32_t mapid,
               const FootholdTree *footholds = nullptr);

    MapPortals();

    void update(Point<int16_t> playerpos);

    void draw(Point<int16_t> viewpos, float inter) const;

    void draw_underlay(Layer::Id layer, Point<int16_t> viewpos, float inter) const;

    void collect_textures(std::vector<const Texture *> &textures) const;

    Portal::WarpInfo find_warp_at(Point<int16_t> playerpos);

    Point<int16_t> get_portal_by_id(uint8_t id) const;

    Point<int16_t> get_portal_by_name(const std::string &name) const;

private:
    static std::unordered_map<Portal::Type, Animation> animations_;

    std::unordered_map<uint8_t, Portal> portals_by_id_;
    std::unordered_map<std::string, uint8_t> portal_ids_by_name_;

    // Milliseconds of not firing a portal again right after walking out of one is
    // Constants::PORTAL_COOLDOWN_MS.
    int16_t cooldown_;
};
}  // namespace ms