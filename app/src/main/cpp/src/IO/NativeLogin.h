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

#include <string>

namespace ms {
    // The account/password window of the login screen, built as an android view on top of the game
    // surface rather than out of the glyph atlas. This is the same arrangement NativeChat uses:
    // the game keeps the login state, the connection and the packets, while the platform window
    // collects the typing. Credentials come back through a queue and are read on the thread that
    // owns the connection.
    class NativeLogin {
    public:
        static void activate();

        static void deactivate();

        static void update();

        static bool available();

        static bool pending();

        static bool take(std::string &account, std::string &password);

        static void set_active(bool active);

        static void set_message(const std::string &message);

    private:
        static bool prepare();

        static bool open();

        static void close();
    };
}  // namespace ms
