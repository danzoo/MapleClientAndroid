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

#include <memory>
#include <queue>

#include "MapObjects.h"

namespace ms {
// Ground mists spawned by skills. The server owns the lifetime; the client
// only mirrors the box and the visual.
class MapMists {
public:
    void draw(Layer::Id layer, double viewx, double viewy, float alpha) const;

    void update(const Physics &physics);

    void spawn(std::unique_ptr<MapObject> mist);

    void remove(int32_t oid);

    void clear();

    MapObjects *get_mists();

private:
    MapObjects mists_;
    std::queue<std::unique_ptr<MapObject>> spawns_;
};
}  // namespace ms
