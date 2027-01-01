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

namespace ms::KeyAction {
// Maple-specific keycodes, sent via the Keymap Packet.
enum Id : int32_t {
    NONE = 0,
    EQUIPMENT = 1,
    ITEMS = 2,
    STATS = 3,
    SKILLS = 4,
    FRIENDS = 5,
    WORLD_MAP = 6,
    MAPLE_CHAT = 7,
    MINI_MAP = 8,
    QUEST_LOG = 9,
    KEY_BINDINGS = 10,
    TOGGLE_CHAT = 11,
    WHISPER = 12,
    SAY = 13,
    PARTY_CHAT = 14,
    MENU = 15,
    QUICK_SLOTS = 16,
    GUILD = 18,
    FRIENDS_CHAT = 19,
    PARTY = 20,
    NOTIFIER = 21,
    CASHSHOP = 24,
    GUILD_CHAT = 25,
    MEDALS = 28,
    BITS,
    ALLIANCE_CHAT,
    MAPLE_NEWS,
    MANAGE_LEGION,
    PROFESSION,
    BOSS_PARTY,
    ITEM_POT,
    EVENT,
    SILENT_CRUSADE,
    BATTLE_ANALYSIS,
    GUIDE,
    VIEWERS_CHAT,
    ENHANCE_EQUIP,
    MONSTER_COLLECTION,
    SOUL_WEAPON,
    CHAR_INFO,
    CHANGE_CHANNEL,
    MAIN_MENU,
    PICTURE_MODE,
    MAPLE_ACHIEVEMENT,
    PICKUP = 51,
    SIT = 52,
    ATTACK = 53,
    JUMP = 54,
    INTERACT_HARVEST = 55,
    MAPLE_STORAGE,
    SAFE_MODE,
    MUTE,
    MONSTER_BOOK,
    TO_SPOUSE,
    CHANGE_CHARACTER = 61,
    // Client-side action: warps every summoned pet to the player.
    SUMMON_PET = 300,
    FACE1 = 100,
    FACE2 = 101,
    FACE3 = 102,
    FACE4 = 103,
    FACE5 = 104,
    FACE6 = 105,
    FACE7 = 106,
    // Cash-emote faces (wire emotes 8..22). Kept above the static keys so their values stay put.
    FACE8 = 200,
    FACE9,
    FACE10,
    FACE11,
    FACE12,
    FACE13,
    FACE14,
    FACE15,
    FACE16,
    FACE17,
    FACE18,
    FACE19,
    FACE20,
    FACE21,
    FACE22,
    // Static keys, pinned to their original values.
    LEFT = 107,
    RIGHT = 108,
    UP = 109,
    DOWN = 110,
    BACK = 111,
    TAB = 112,
    RETURN = 113,
    ESCAPE = 114,
    SPACE = 115,
    DELETE = 116,
    HOME = 117,
    END = 118,
    COPY = 119,
    PASTE = 120,
    LENGTH = 121
};

inline Id get_action_by_id(int32_t id) {
    return static_cast<Id>(id);
}

inline bool is_face(Id action) {
    return (action >= FACE1 && action <= FACE7)
           || (action >= FACE8 && action <= FACE22);
}

// Wire emote number for a face action: 1..7 for the basic faces, 8..22 for the cash ones.
inline int32_t face_emote(Id action) {
    if (action >= FACE1 && action <= FACE7) {
        return action - FACE1 + 1;
    }

    if (action >= FACE8 && action <= FACE22) {
        return action - FACE8 + 8;
    }

    return 0;
}
}  // namespace ms::KeyAction