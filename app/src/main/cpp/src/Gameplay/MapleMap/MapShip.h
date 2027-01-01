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

#include <cstdint>
#include <vector>

#include "../../Graphics/Animation.h"
#include "../../Template/Point.h"
#include "Layer.h"

namespace ms {
// The map/shipObj node: a station ferry that sails out to x0 and back (shipKind 0), or
// the pirate ship shown while a balrog attacks the ride (shipKind 1).
class MapShip {
public:
    MapShip();

    explicit MapShip(const img::node &src);

    void draw(Layer::Id layer, Point<int16_t> viewpos, float alpha) const;

    void update();

    void collect_textures(std::vector<const Texture *> &textures) const;

    // CONTI_STATE: true puts the ferry at the pier, false sends it out to x0.
    void set_docked(bool docked);

    // CONTI_MOVE type 10: toggles the pirate ship on the ride map.
    void set_enemy_visible(bool visible);

private:
    bool loaded_ = false;
    bool enemy_kind_ = false;
    bool visible_ = false;
    bool state_received_ = false;
    bool flip_ = false;
    int8_t layer_ = 0;

    Animation animation_;
    Point<int16_t> pos_;
    int16_t x_ = 0;
    int16_t x0_ = 0;
    int32_t move_ms_ = 0;
    int32_t move_remaining_ms_ = 0;
    double move_from_ = 0.0;
    double move_to_ = 0.0;
};
}  // namespace ms
