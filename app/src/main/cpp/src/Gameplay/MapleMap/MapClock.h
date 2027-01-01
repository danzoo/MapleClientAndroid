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
#include <chrono>
#include <cstdint>
#include <vector>

#include "../../Graphics/Animation.h"
#include "../../Template/Point.h"

namespace ms {
// The wall clock drawn on maps that carry a `clock` node (station and dock boards).
// CLOCK type 1 supplies the server's time of day; the client ticks it once per second.
class MapClock {
public:
    MapClock();

    explicit MapClock(const img::node &src);

    void draw(Point<int16_t> viewpos, float alpha) const;

    void collect_textures(std::vector<const Texture *> &textures) const;

    void set_time(uint8_t hour, uint8_t minute, uint8_t second);

    void set_countdown(int32_t seconds);

    void clear();

private:
    enum class Mode : uint8_t { NONE, TIME, COUNTDOWN };

    struct Glyph {
        const Frame *frame = nullptr;
        int16_t width = 0;
        int16_t gap = 0;
    };

    int32_t current_seconds() const;

    bool colon_visible() const;

    std::vector<Glyph> layout(int32_t seconds, bool colon_on) const;

    bool has_rect_ = false;
    bool font_loaded_ = false;
    int16_t x_ = 0;
    int16_t y_ = 0;
    int16_t width_ = 0;
    int16_t height_ = 0;
    Mode mode_ = Mode::NONE;
    int32_t base_seconds_ = 0;
    std::chrono::steady_clock::time_point base_time_;

    std::array<Frame, 10> digits_;
    Frame am_;
    Frame pm_;
    Frame colon_;
};
}  // namespace ms
