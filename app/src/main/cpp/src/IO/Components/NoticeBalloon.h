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

#include "../Graphics/Text.h"
#include "MapleFrame.h"

namespace ms {
// The notification bubble shown by the HUD (quest completion, server notices). It fades in and
// out and is independent of the speech balloons that characters and pets wear.
class NoticeBalloon {
public:
    static constexpr int16_t DURATION = 10000;

    explicit NoticeBalloon(uint16_t max_width = 160);

    void show(const std::string &text, int16_t duration = DURATION);

    void update();

    bool is_active() const {
        return duration_ > 0;
    }

    void draw(Point<int16_t> position) const;

private:
    static constexpr int16_t FADE_IN = 300;
    static constexpr int16_t FADE_OUT = 300;

    MapleFrame frame_;
    Text text_label_;
    Texture arrow_;
    int16_t duration_ = 0;
    int16_t age_ = 0;
};
}  // namespace ms
