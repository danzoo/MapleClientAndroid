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
#include <vector>

namespace ms {
// Evaluates quest availability for the player and caches the result per NPC until invalidated.
class QuestMarkers {
public:
    enum class State : int8_t {
        NONE,
        AVAILABLE,    // bulb over the NPC head, '!' on the minimap
        IN_PROGRESS,  // ellipsis over the NPC head
        COMPLETABLE   // book over the NPC head, '?' on the minimap
    };

    static State state_for_npc(int32_t npc_id);

    // Quest ids the player can accept right now, in quest id order. Only quests marked npcIcon=1
    // (the ones an NPC actually offers) are considered.
    static std::vector<int32_t> available_quests();

    // Whether the player already satisfies the turn-in conditions of a started quest.
    static bool is_completable(int16_t qid);

    // Called whenever quest status, inventory, level or job changes.
    static void invalidate();

    // Called when SET_FIELD reloads the quest log: adopts the current quests as the baseline
    // without firing completion alerts for quests the player already carries.
    static void reload();

    static uint32_t get_revision() {
        return revision_;
    }

private:
    static uint32_t revision_;
};
}  // namespace ms
