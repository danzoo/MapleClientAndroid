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
#include <string>

namespace ms {
    // Bridge from a native Textfield to a real Android EditText in a one-pixel overlay window.
    // Showing the IME on the activity's own window leaves it with no editor connection, so the
    // keyboard will not switch to a composing language (Gboard stays on English). The overlay gives
    // the IME an editor and this mirrors its text and enter action back to the focused field.
    class NativeInput {
    public:
        // Opens the IME seeded with the field's text. limit is the field's character limit and
        // byteLimit its UTF-8 byte limit, 0 for none. Returns false if the bridge is unavailable.
        static bool open(const std::string &text, size_t limit, size_t byteLimit);

        // Withdraws the IME and the overlay.
        static void close();

        // True between a successful open and close.
        static bool active();

        // Takes the overlay's text if it changed since the last call.
        static bool take_text(std::string &out);

        // Takes one press of the IME action key.
        static bool take_enter();

    private:
        static bool resolve();
    };
}  // namespace ms
