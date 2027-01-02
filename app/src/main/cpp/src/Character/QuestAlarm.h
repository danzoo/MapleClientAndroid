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

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "../Template/Point.h"

namespace ms {
class Player;

// Client-side state behind the quest progress window (UIWindow2.img/QuestAlarm):
// which in-progress quests are tracked, whether the window is shown, folded or auto-tracks,
// and where it was left. All of it is stored per character in the server keymap table.
class QuestAlarm {
public:
    static constexpr size_t MAX_TRACKED = 5;

    // Extra keymap rows after the virtual gamepad's 0..209 block, stored and echoed back by
    // the server per character. Position packs two int16 UI coordinates, state packs the
    // shown/minimized/auto bits, and the three tracked rows pack two quest ids each.
    static constexpr int32_t KEYMAP_FIRST_KEY = 210;
    static constexpr int32_t KEYMAP_POSITION_KEY = 210;
    static constexpr int32_t KEYMAP_STATE_KEY = 211;
    static constexpr int32_t KEYMAP_TRACKED_FIRST_KEY = 212;
    static constexpr int32_t KEYMAP_TRACKED_ROWS = 3;
    static constexpr int32_t KEYMAP_END = 215;
    static constexpr uint8_t KEYMAP_ROW_TYPE = 13;

    // Reconciles the tracked list with the player's quest log: drops finished or forgone
    // quests, releases their manual-removal marks, and (with auto-tracking on) appends newly
    // started quests with real quest info up to the limit. Resets on character change.
    static void sync(Player &player);

    static const std::vector<int16_t> &tracked();

    static bool is_tracked(int16_t qid);

    static bool track(int16_t qid);

    static void untrack(int16_t qid);

    static bool auto_track();

    static void set_auto_track(bool enabled);

    static bool minimized();

    static void set_minimized(bool minimized);

    static bool shown();

    static bool has_position();

    static Point<int16_t> position();

    // Takes the local default position before the server keymap has arrived.
    static void adopt_position(Point<int16_t> position);

    // Stores a position chosen by the player and sends the new state to the server.
    static void set_position(Point<int16_t> position);

    static uint32_t position_revision();

    static uint32_t get_revision();

    static bool owns_keymap_row(int32_t key);

    static void begin_keymap();

    static void assign_key(int32_t key, uint8_t type, int32_t action);

    static void finish_keymap();
};
}  // namespace ms
