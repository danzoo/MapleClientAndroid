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
#include "QuickSlots.h"

#include <iterator>
#include <tuple>
#include <utility>
#include <vector>

#include "../../Net/Packets/PlayerPackets.h"
#include "../Constants.h"
#include "../Data/ItemData.h"
#include "../Data/SkillData.h"
#include "../Gameplay/Stage.h"
#include "Components/Icon.h"
#include "Components/SystemButtonStyle.h"
#include "KeyConfig.h"
#include "UI.h"

namespace ms {
    namespace {
        auto fn_change_keymap = []<typename... T>(T &&...args) {
            ChangeKeyMapPacket(std::forward<T>(args)...).dispatch();
        };

        // Applying a set of slot changes at once, and telling the server about all of them in one
        // keymap packet.
        void apply(const std::vector<std::pair<int16_t, Keyboard::Mapping>> &changes) {
            if (changes.empty()) {
                return;
            }

            Keyboard &keyboard = UI::get().get_keyboard();
            std::vector<std::tuple<KeyConfig::Key, KeyType::Id, int32_t>> updated;

            for (const std::pair<int16_t, Keyboard::Mapping> &change: changes) {
                const int32_t key = QuickSlots::keycode(change.first);
                const Keyboard::Mapping &mapping = change.second;

                if (mapping.type == KeyType::Id::NONE) {
                    keyboard.remove(key);
                }
                else {
                    keyboard.assign(key,
                                    static_cast<uint8_t>(mapping.type),
                                    mapping.action);
                }

                updated.emplace_back(KeyConfig::actionbyid(key),
                                     mapping.type,
                                     mapping.action);
            }

            fn_change_keymap(updated);
        }
    }  // namespace

    int32_t QuickSlots::keycode(int16_t slot) {
        return VIRTUAL_BASE + slot;
    }

    Keyboard::Mapping QuickSlots::default_mapping(int16_t slot) {
        using Action = KeyAction::Id;

        // The two rows as they are handed to a fresh character, laid out for the folded bar: only
        // the ten leftmost columns show without opening the fold. The top row carries the seven
        // faces then the codex, the guide and the escape key; the bottom row carries the bag,
        // stats, equipment, skills and the windows he jumps between.
        static constexpr Action kTopRow[] = {
            Action::FACE1,
            Action::FACE2,
            Action::FACE3,
            Action::FACE4,
            Action::FACE5,
            Action::FACE6,
            Action::FACE7,
            Action::MONSTER_BOOK,
            Action::GUIDE,
            Action::ESCAPE,
        };
        static constexpr Action kBottomRow[] = {
            Action::ITEMS,
            Action::STATS,
            Action::EQUIPMENT,
            Action::SKILLS,
            Action::QUEST_LOG,
            Action::FRIENDS,
            Action::PARTY,
            Action::CHANGE_CHANNEL,
            Action::CHANGE_CHARACTER,
            Action::QUICK_SLOTS,
        };

        constexpr int16_t top_row_length = static_cast<int16_t>(std::size(kTopRow));
        constexpr int16_t bottom_row_length =
            static_cast<int16_t>(std::size(kBottomRow));

        const int16_t column = slot % Constants::QUICKSLOT_COLS;
        const int16_t row = slot / Constants::QUICKSLOT_COLS;

        if (row == 0 && column >= 0 && column < top_row_length) {
            return function_mapping(kTopRow[column]);
        }

        if (row == 1 && column >= 0 && column < bottom_row_length) {
            return function_mapping(kBottomRow[column]);
        }

        return {};
    }

    Keyboard::Mapping QuickSlots::at(int16_t slot) {
        return UI::get().get_keyboard().get_maple_mapping(keycode(slot));
    }

    void QuickSlots::press(int16_t slot, bool pressed) {
        Keyboard &keyboard = UI::get().get_keyboard();

        UI::get().send_key(keyboard.get_keycode(
                               static_cast<uint8_t>(keycode(slot))),
                           pressed);
    }

    void QuickSlots::tap(int16_t slot) {
        Keyboard &keyboard = UI::get().get_keyboard();

        UI::get().tap_key(keyboard.get_keycode(
            static_cast<uint8_t>(keycode(slot))));
    }

    void QuickSlots::commit(int16_t slot, Keyboard::Mapping mapping) {
        std::vector<std::pair<int16_t, Keyboard::Mapping>> changes;
        changes.emplace_back(slot, mapping);

        // One consumable occupies one slot: binding an item that is already bound somewhere else
        // moves it out of that slot instead of leaving two cells that both drink from the same
        // supply.
        if (mapping.type == KeyType::Id::ITEM) {
            for (int16_t other = 0; other < LENGTH; ++other) {
                if (other != slot && at(other) == mapping) {
                    changes.emplace_back(other,
                                         Keyboard::Mapping(KeyType::Id::NONE, 0));
                }
            }
        }

        apply(changes);
    }

    void QuickSlots::prune_duplicate_items() {
        // The rule is only as old as this file, so a character's stored keymap can still hold the
        // same consumable in several slots; the first cell to hold it keeps it and the rest give it
        // up, which is what an item is bound to once.
        std::vector<std::pair<int16_t, Keyboard::Mapping>> changes;

        for (int16_t slot = 0; slot < LENGTH; ++slot) {
            const Keyboard::Mapping mapping = at(slot);

            if (mapping.type != KeyType::Id::ITEM) {
                continue;
            }

            for (int16_t first = 0; first < slot; ++first) {
                if (at(first) == mapping) {
                    changes.emplace_back(slot,
                                         Keyboard::Mapping(KeyType::Id::NONE, 0));
                    break;
                }
            }
        }

        apply(changes);
    }

    Texture QuickSlots::icon(Keyboard::Mapping mapping) {
        switch (mapping.type) {
            case KeyType::Id::ITEM:
            case KeyType::Id::AUTOPOT:
                return ItemData::get(mapping.action).get_icon(false);
            case KeyType::Id::SKILL: {
                const SkillBook &skills = Stage::get().get_player().get_skills();
                return SkillData::get(mapping.action).get_icon(
                    SkillData::Icon::NORMAL,
                    skills.get_level(mapping.action));
            }
            default:
                return Texture();
        }
    }

    std::unique_ptr<Icon> QuickSlots::create_icon(Keyboard::Mapping mapping,
                                                  int16_t slot,
                                                  int16_t count) {
        if (auto style = SystemButtonStyle::create(mapping)) {
            return std::make_unique<Icon>(
                std::make_unique<Icon::Binding>(mapping, slot),
                Texture(),
                count,
                std::move(style));
        }

        if (mapping.type == KeyType::Id::MENU
            || mapping.type == KeyType::Id::ACTION
            || mapping.type == KeyType::Id::FACE) {
            return nullptr;
        }

        return std::make_unique<Icon>(
            std::make_unique<Icon::Binding>(mapping, slot),
            icon(mapping),
            count);
    }

    KeyType::Id QuickSlots::function_key_type(KeyAction::Id action) {
        switch (action) {
            case KeyAction::Id::PICKUP:
            case KeyAction::Id::SIT:
            case KeyAction::Id::ATTACK:
            case KeyAction::Id::JUMP:
            case KeyAction::Id::LEFT:
            case KeyAction::Id::RIGHT:
            case KeyAction::Id::UP:
            case KeyAction::Id::DOWN:
                return KeyType::Id::ACTION;
            default:
                return KeyAction::is_face(action) ? KeyType::Id::FACE
                                                  : KeyType::Id::MENU;
        }
    }

    Keyboard::Mapping QuickSlots::function_mapping(KeyAction::Id action) {
        return Keyboard::Mapping(function_key_type(action), action);
    }
}  // namespace ms
