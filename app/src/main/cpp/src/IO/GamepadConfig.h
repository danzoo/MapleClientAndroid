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
#include <cstdint>

#include "Keyboard.h"
#include "Point.h"
#include "Singleton.h"

namespace ms {
    // Every place on a controller that a function can be bound to, the code each one is sent
    // under, where it sits on the art and what it does before the player changes it. The binding
    // window edits a copy of this and hands the whole table back on OK; the rest of the client
    // only ever reads the committed one.
    class GamepadConfig : public Singleton<GamepadConfig> {
    public:
        // Ordered the way the controller is drawn, so the table reads as the picture does.
        enum Slot : uint8_t {
            DPAD_UP,
            DPAD_RIGHT,
            DPAD_DOWN,
            DPAD_LEFT,
            L1,
            L2,
            R2,
            R1,
            START,
            SELECT,
            Y,
            X,
            B,
            A,
            LS_UP,
            LS_RIGHT,
            LS_DOWN,
            LS_LEFT,
            LS_PRESS,
            RS_UP,
            RS_RIGHT,
            RS_DOWN,
            RS_LEFT,
            RS_PRESS,
            // Four more on-screen buttons with no place on a physical controller: only the
            // screen presses them.
            PAD1,
            PAD2,
            PAD3,
            PAD4,
            LENGTH
        };

        // Codes no keyboard produces. A slot is dispatched through the ordinary key path under
        // its own code, so dialogs, menus and the chat bar treat a controller press exactly like
        // the key the binding stands for.
        static constexpr int32_t VIRTUAL_KEY = 0x200;
        // The Maple key ids the table travels to the server under. Ids 0-99 are the physical
        // keyboard, 100-131 the quick-slot bar's cells and 132-159 are the rest of what the keymap
        // packet reaches, so the 24 controller slots go there: the server already stores that
        // packet per character, which is what makes the bindings belong to one character instead
        // of to the device.
        static constexpr uint8_t FIRST_KEY = 132;
        // The four on-screen-only buttons ride past the rows the on-screen pad already stores:
        // their rows sit at 198-201, between the pad's original layout/style rows and the ones
        // these same buttons add for themselves (see VirtualGamepad).
        static constexpr uint8_t PAD_FIRST_KEY = 198;

        static_assert(FIRST_KEY + Slot::PAD1 <= 160,
                      "the original controller slots have to fit inside the keymap packet");
        static_assert(VIRTUAL_KEY + Slot::LENGTH <= 0x220,
                      "the controller's virtual codes have to stay below the quick-slot cells");

        GamepadConfig();

        static int32_t keycode(Slot slot);

        // Keymap row id a slot's binding travels under.
        static uint8_t row_key(Slot slot);

        // True for a keymap id that holds one of the controller table's bindings.
        static bool owns_keymap_row(int32_t key);

        // What a slot holds unless the character's keymap carries a row for it.
        static Keyboard::Mapping default_mapping(Slot slot);

        Keyboard::Mapping mapping(Slot slot) const;

        const std::array<Keyboard::Mapping, Slot::LENGTH> &mappings() const;

        // Install one binding as the live table and send the whole table to the server, where it
        // survives a relog like the quick-slot cells do.
        void commit(Slot slot, Keyboard::Mapping mapping);

        // One slot arriving in the keymap packet, addressed by its Maple key id rather than by slot
        // so the caller does not have to know the range. A type of zero means the server holds no
        // row for this character here, which is the slot's own default.
        void assign_slot(int32_t key, uint8_t type, int32_t action);

    private:
        void apply() const;

        std::array<Keyboard::Mapping, Slot::LENGTH> mappings_;
    };
}  // namespace ms
