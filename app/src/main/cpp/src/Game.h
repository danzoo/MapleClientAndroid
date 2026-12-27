//	This file is part of the continued Journey MMORPG client
//	Copyright (C) 2015-2020  Daniel Allendorf, Ryan Payton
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

#include "Error.h"
#include "glfm.h"

namespace ms {
class Game {
public:
    Game();

    bool is_running();

    void start(GLFMDisplay *pApp);

    // One frame's worth of the loop: spend the time since the last call on as many fixed-timestep
    // updates as it buys, then draw the moment in between that is left over.
    void frame();

    // The same without presenting a picture: while the app is in the background the simulation and
    // the packet handlers have to keep running so the server stays connected and the inbox drains.
    void background_frame();

    void update();

    void draw(float alpha);

private:
    Error init(GLFMDisplay *pApp);
    void advance(bool render);
};
}  // namespace ms