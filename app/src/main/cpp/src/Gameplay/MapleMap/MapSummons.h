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

#include "../Spawn.h"
#include "MapObjects.h"
#include "Summon.h"

namespace ms {
class MapMobs;

// Collection of skill summons on a map. The server owns lifetime; this client
// drives motion and attacks for the summons it owns and relays everything else.
class MapSummons {
public:
    // Draw all summons on a layer.
    void draw(Layer::Id layer, double viewx, double viewy, float alpha) const;

    // Update all summons. Owned summons run their follow motion and attack tick;
    // remote summons ease toward the controller's reported position.
    void update(const Physics &physics, MapMobs &mobs);

    // Spawn a new summon.
    void spawn(SummonSpawn &&spawn);

    // Remove a summon, optionally playing its death animation.
    void remove(int32_t oid, bool animated);

    // Relay a remote summon's movement.
    void send_movement(int32_t oid,
                       Point<int16_t> start,
                       std::vector<Movement> &&movements);

    // Relay a remote summon's attack. Each entry is (mob_oid, damage, mob_position).
    void show_attack(
        int32_t oid,
        int8_t direction,
        const std::vector<std::tuple<int32_t, int32_t, Point<int16_t>>> &targets);

    // Remove all summons.
    void clear();

    MapObjects *get_summons();

    // Create the queued spawns now so the preload can see them before the first update.
    void flush_spawns(const Physics &physics);

    // Add every summon's textures to the scene preload set.
    void collect_textures(std::vector<const Texture *> &textures) const;

#ifdef MS_DEBUG_HITBOXES
    void draw_debug_hitboxes(double viewx, double viewy) const;
#endif

private:
    MapObjects summons_;
    std::queue<SummonSpawn> spawns_;
};
}  // namespace ms
