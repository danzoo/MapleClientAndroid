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

#include <map>

#include "KeyAction.h"
#include "KeyType.h"

namespace ms {
class Keyboard {
public:
    struct Mapping {
        KeyType::Id type;
        int32_t action;

        Mapping() : type(KeyType::Id::NONE), action(0) {}

        Mapping(KeyType::Id in_type, int32_t in_action) :
            type(in_type),
            action(in_action) {}

        bool operator==(const Mapping &other) const {
            return type == other.type && action == other.action;
        }

        bool operator!=(const Mapping &other) const {
            return type != other.type || action != other.action;
        }
    };

    Keyboard();

    // Back to the mappings a fresh keyboard starts with; called before a character's keymap rows
    // are applied so nothing bound by the character that logged out before survives the switch.
    void reset();

    void assign(uint8_t key, uint8_t type, int32_t action);

    void remove(uint8_t key);

    // Store one of the server's reserved auto-potion rows (91 HP / 92 MP) without touching the
    // physical keymap; those rows have no platform key and are read back by row id.
    void set_autopot(int32_t key, int32_t item_id);

    // Bind a code that no physical key produces. A controller slot is dispatched under one of
    // these, so a press of it travels the whole keyboard path and a window sees it as the key the
    // binding stands for.
    void map_virtual(int32_t keycode, const Mapping &mapping);

    // The code a physical key is dispatched under. A binding is read back by a window that has the
    // Maple id of its slot, but a press is sent as the platform code, so the two have to be turned
    // into each other somewhere.
    int32_t get_keycode(uint8_t key) const;

    int32_t left_shift_code() const;

    int32_t right_shift_code() const;

    int32_t capslock_code() const;

    int32_t left_ctrl_code() const;

    int32_t right_ctrl_code() const;

    std::map<int32_t, Mapping> get_maplekeys() const;

    KeyAction::Id get_ctrl_action(int32_t keycode) const;

    Mapping get_mapping(int32_t keycode) const;

    Mapping get_maple_mapping(int32_t keycode) const;

    Mapping get_text_mapping(int32_t keycode, bool shift) const;

private:
    std::map<int32_t, Mapping> keymap_;
    std::map<int32_t, Mapping> maple_keys_;
    std::map<int32_t, KeyAction::Id> text_actions_;
    std::map<int32_t, bool> key_state_;
};
}  // namespace ms