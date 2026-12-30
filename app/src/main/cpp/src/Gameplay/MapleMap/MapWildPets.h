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

#include <queue>
#include <vector>

#include "../../Template/Rectangle.h"
#include "MapObjects.h"

namespace ms {
// Collection of quest pets roaming the map. The server tells us when one appears and removes it;
// touching one sends the catch request and takes it off the map locally at once.
class MapWildPets {
public:
    void draw(Layer::Id layer, double viewx, double viewy, float alpha) const;

    void update(const Physics &physics, const Rectangle<int16_t> &player_body);

    void spawn(int32_t oid, int32_t item_id, Point<int16_t> position, uint16_t fhid);

    void remove(int32_t oid);

    void clear();

    // Create the queued spawns now so the preload can see them before the first update.
    void flush_spawns(const Physics &physics);

    // Add every wild pet's textures to the scene preload set.
    void collect_textures(std::vector<const Texture *> &textures) const;

private:
    struct Spawn {
        int32_t oid;
        int32_t item_id;
        Point<int16_t> position;
        uint16_t fhid;
    };

    MapObjects pets_;
    std::queue<Spawn> spawns_;
};
}  // namespace ms
