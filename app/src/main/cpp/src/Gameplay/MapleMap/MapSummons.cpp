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
#include "MapSummons.h"

#include "../Stage.h"
#include "MapMobs.h"
#include "Mob.h"

namespace ms {
void MapSummons::draw(Layer::Id layer, double viewx, double viewy, float alpha) const {
    summons_.draw(layer, viewx, viewy, alpha);
}

void MapSummons::update(const Physics &physics, MapMobs &mobs) {
    flush_spawns(physics);

    // Owned summons swing on their own tick; the packet is sent from within.
    for (auto &entry : summons_) {
        if (auto *summon = static_cast<Summon *>(entry.second.get())) {
            summon->tick_attack(mobs);
        }
    }

    summons_.update(physics);
}

void MapSummons::flush_spawns(const Physics &physics) {
    const int32_t player_oid = Stage::get().get_player().get_oid();

    for (; !spawns_.empty(); spawns_.pop()) {
        const SummonSpawn &spawn = spawns_.front();
        int32_t oid = spawn.get_oid();

        if (auto existing = summons_.get<MapObject>(oid)) {
            existing->get().makeactive();
        } else {
            std::unique_ptr<MapObject> object = spawn.instantiate(physics);
            auto *summon = static_cast<Summon *>(object.get());
            const bool owned = summon->get_owner_cid() == player_oid;
            summon->set_owner(owned);
            if (owned) {
                // Only one player-owned summon at a time: casting a new one retires the previous
                // instantly, mirroring the server cancelling the old SUMMON buff.
                for (auto &entry : summons_) {
                    if (auto *old = static_cast<Summon *>(entry.second.get())) {
                        if (old->is_owner()) {
                            old->destroy(false);
                        }
                    }
                }
            }
            summons_.add(std::move(object));
        }
    }
}

void MapSummons::collect_textures(std::vector<const Texture *> &textures) const {
    summons_.collect_textures(textures);
}

void MapSummons::spawn(SummonSpawn &&spawn) {
    spawns_.emplace(std::move(spawn));
}

void MapSummons::remove(int32_t oid, bool animated) {
    if (auto summon = summons_.get<Summon>(oid)) {
        summon->get().destroy(animated);
    }
}

void MapSummons::send_movement(int32_t oid,
                               Point<int16_t> start,
                               std::vector<Movement> &&movements) {
    if (auto summon = summons_.get<Summon>(oid)) {
        summon->get().send_movement(start, std::move(movements));
    }
}

void MapSummons::show_attack(
    int32_t oid,
    int8_t direction,
    const std::vector<std::tuple<int32_t, int32_t, Point<int16_t>>> &targets) {
    if (auto summon = summons_.get<Summon>(oid)) {
        summon->get().show_attack(direction, targets);
    }
}

void MapSummons::clear() {
    summons_.clear();
}

MapObjects *MapSummons::get_summons() {
    return &summons_;
}

#ifdef MS_DEBUG_HITBOXES
void MapSummons::draw_debug_hitboxes(double viewx, double viewy) const {
    for (const auto &entry : summons_) {
        if (const auto *summon = static_cast<const Summon *>(entry.second.get())) {
            summon->draw_debug_hitbox(viewx, viewy);
        }
    }
}
#endif
}  // namespace ms
