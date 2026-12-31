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
#include "GamepadConfig.h"

#include <tuple>
#include <vector>

#include "../../Net/Packets/PlayerPackets.h"
#include "KeyConfig.h"
#include "UI.h"

namespace ms {
    GamepadConfig::GamepadConfig() {
        for (uint8_t slot = 0; slot < Slot::LENGTH; ++slot) {
            mappings_[slot] = default_mapping(static_cast<Slot>(slot));
        }

        apply();
    }

    int32_t GamepadConfig::keycode(Slot slot) {
        return VIRTUAL_KEY + slot;
    }

    uint8_t GamepadConfig::row_key(Slot slot) {
        if (slot >= Slot::PAD1) {
            return static_cast<uint8_t>(PAD_FIRST_KEY + (slot - Slot::PAD1));
        }

        return static_cast<uint8_t>(FIRST_KEY + slot);
    }

    bool GamepadConfig::owns_keymap_row(int32_t key) {
        return (key >= FIRST_KEY && key < FIRST_KEY + Slot::PAD1)
               || (key >= PAD_FIRST_KEY
                   && key < PAD_FIRST_KEY + (Slot::LENGTH - Slot::PAD1));
    }

    Keyboard::Mapping GamepadConfig::default_mapping(Slot slot) {
        using Action = KeyAction::Id;

        // What a character that has no saved keymap row is handed. The rest of the table starts
        // empty and is filled only by rows the server sends back.
        switch (slot) {
            case Slot::LS_UP:
                return {KeyType::Id::ACTION, Action::UP};
            case Slot::LS_RIGHT:
                return {KeyType::Id::ACTION, Action::RIGHT};
            case Slot::LS_DOWN:
                return {KeyType::Id::ACTION, Action::DOWN};
            case Slot::LS_LEFT:
                return {KeyType::Id::ACTION, Action::LEFT};
            case Slot::RS_LEFT:
                return {KeyType::Id::MENU, Action::ITEMS};
            case Slot::RS_UP:
                return {KeyType::Id::MENU, Action::STATS};
            case Slot::RS_RIGHT:
                return {KeyType::Id::MENU, Action::EQUIPMENT};
            case Slot::RS_DOWN:
                return {KeyType::Id::MENU, Action::SKILLS};
            case Slot::A:
                return {KeyType::Id::ACTION, Action::JUMP};
            case Slot::X:
                return {KeyType::Id::ACTION, Action::ATTACK};
            case Slot::Y:
                return {KeyType::Id::ACTION, Action::PICKUP};
            case Slot::SELECT:
                return {KeyType::Id::MENU, Action::ESCAPE};
            default:
                return {};
        }
    }

    Keyboard::Mapping GamepadConfig::mapping(Slot slot) const {
        return mappings_[slot];
    }

    const std::array<Keyboard::Mapping, GamepadConfig::Slot::LENGTH> &
    GamepadConfig::mappings() const {
        return mappings_;
    }

    void GamepadConfig::commit(Slot slot, Keyboard::Mapping mapping) {
        if (slot >= Slot::LENGTH) {
            return;
        }

        // A consumable occupies one input, so binding it again moves it rather than copying it.
        if (mapping.type == KeyType::Id::ITEM) {
            for (uint8_t other = 0; other < Slot::LENGTH; ++other) {
                if (other != slot && mappings_[other] == mapping) {
                    mappings_[other] = {};
                }
            }
        }

        mappings_[slot] = mapping;
        apply();

        std::vector<std::tuple<KeyConfig::Key, KeyType::Id, int32_t>> updated;

        for (uint8_t index = 0; index < Slot::LENGTH; ++index) {
            const Keyboard::Mapping &current = mappings_[index];
            const bool changed = current != default_mapping(static_cast<Slot>(index));

            updated.emplace_back(KeyConfig::actionbyid(row_key(static_cast<Slot>(index))),
                                 changed ? current.type : KeyType::Id::NONE,
                                 changed ? current.action : 0);
        }

        ChangeKeyMapPacket(updated).dispatch();
    }

    void GamepadConfig::assign_slot(int32_t key, uint8_t type, int32_t action) {
        int32_t slot = -1;

        if (key >= FIRST_KEY && key < FIRST_KEY + Slot::PAD1) {
            slot = key - FIRST_KEY;
        } else if (key >= PAD_FIRST_KEY
                   && key < PAD_FIRST_KEY + (Slot::LENGTH - Slot::PAD1)) {
            slot = Slot::PAD1 + (key - PAD_FIRST_KEY);
        }

        if (slot < 0 || slot >= Slot::LENGTH) {
            return;
        }

        if (type == 0 || type >= KeyType::LENGTH) {
            mappings_[slot] = default_mapping(static_cast<Slot>(slot));
        }
        else {
            mappings_[slot] = Keyboard::Mapping(static_cast<KeyType::Id>(type), action);
        }

        apply();
    }

    void GamepadConfig::apply() const {
        Keyboard &keyboard = UI::get().get_keyboard();

        for (uint8_t slot = 0; slot < Slot::LENGTH; ++slot) {
            keyboard.map_virtual(keycode(static_cast<Slot>(slot)),
                                 mappings_[slot]);
        }
    }
}  // namespace ms
