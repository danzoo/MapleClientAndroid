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
#include "MapClock.h"

#include <imgwz/wz.hpp>

namespace ms {
MapClock::MapClock() = default;

MapClock::MapClock(const img::node &src) {
    if (!src) {
        return;
    }

    x_ = static_cast<int16_t>(src["x"].get_integer(0));
    y_ = static_cast<int16_t>(src["y"].get_integer(0));
    width_ = static_cast<int16_t>(src["width"].get_integer(0));
    height_ = static_cast<int16_t>(src["height"].get_integer(0));
    has_rect_ = width_ > 0 && height_ > 0;

    if (!has_rect_) {
        return;
    }

    const img::node font = img::wz::map["Obj"]["etc.img"]["clock"]["fontTime"];

    if (!font) {
        return;
    }

    for (int i = 0; i < 10; ++i) {
        digits_[i] = Frame(font[i]);
    }
    am_ = Frame(font["am"]);
    pm_ = Frame(font["pm"]);
    colon_ = Frame(font["comma"]);
    font_loaded_ = true;
}

void MapClock::draw(Point<int16_t> viewpos, float) const {
    if (!has_rect_ || !font_loaded_ || mode_ == Mode::NONE) {
        return;
    }

    const std::vector<Glyph> glyphs = layout(current_seconds(), colon_visible());

    int32_t total = 0;
    for (const Glyph &glyph : glyphs) {
        total += glyph.width + glyph.gap;
    }

    int32_t cx = x_ + width_ / 2 - total / 2;
    const int16_t cy = static_cast<int16_t>(y_ + height_ / 2);

    for (const Glyph &glyph : glyphs) {
        if (glyph.frame) {
            const Point<int16_t> dim = glyph.frame->get_dimensions();
            const Point<int16_t> pos(
                static_cast<int16_t>(cx + viewpos.x()),
                static_cast<int16_t>(cy - dim.y() / 2 + viewpos.y()));
            glyph.frame->draw(DrawArgument(pos));
        }
        cx += glyph.width + glyph.gap;
    }
}

void MapClock::collect_textures(std::vector<const Texture *> &textures) const {
    if (!font_loaded_) {
        return;
    }

    for (const Frame &digit : digits_) {
        textures.push_back(&digit.get_texture());
    }
    textures.push_back(&am_.get_texture());
    textures.push_back(&pm_.get_texture());
    textures.push_back(&colon_.get_texture());
}

void MapClock::set_time(uint8_t hour, uint8_t minute, uint8_t second) {
    mode_ = Mode::TIME;
    base_seconds_ = (hour % 24) * 3600 + (minute % 60) * 60 + (second % 60);
    base_time_ = std::chrono::steady_clock::now();
}

void MapClock::set_countdown(int32_t seconds) {
    mode_ = Mode::COUNTDOWN;
    base_seconds_ = seconds > 0 ? seconds : 0;
    base_time_ = std::chrono::steady_clock::now();
}

void MapClock::clear() {
    mode_ = Mode::NONE;
}

int32_t MapClock::current_seconds() const {
    const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                             std::chrono::steady_clock::now() - base_time_)
                             .count();

    if (mode_ == Mode::COUNTDOWN) {
        const int64_t left = static_cast<int64_t>(base_seconds_) - elapsed;
        return left > 0 ? static_cast<int32_t>(left) : 0;
    }

    int64_t seconds = (static_cast<int64_t>(base_seconds_) + elapsed) % 86400;
    if (seconds < 0) {
        seconds += 86400;
    }
    return static_cast<int32_t>(seconds);
}

bool MapClock::colon_visible() const {
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now().time_since_epoch())
                        .count();
    return ((ms / 500) % 2) == 0;
}

std::vector<MapClock::Glyph> MapClock::layout(int32_t seconds,
                                              bool colon_on) const {
    std::vector<Glyph> glyphs;

    const auto add_digit = [&glyphs, this](int32_t digit) {
        const Frame &frame = digits_[digit % 10];
        glyphs.push_back(Glyph { &frame, frame.get_dimensions().x(), 0 });
    };
    const auto add_colon = [&glyphs, this, colon_on]() {
        glyphs.push_back(Glyph { colon_on ? &colon_ : nullptr,
                                 colon_.get_dimensions().x(),
                                 0 });
    };

    if (mode_ == Mode::TIME) {
        const int32_t hour24 = seconds / 3600;
        const int32_t minute = (seconds % 3600) / 60;
        const bool pm = hour24 >= 12;
        int32_t hour12 = hour24 % 12;
        if (hour12 == 0) {
            hour12 = 12;
        }

        const Frame &meridiem = pm ? pm_ : am_;
        glyphs.push_back(
            Glyph { &meridiem, meridiem.get_dimensions().x(), 6 });
        add_digit(hour12 / 10);
        add_digit(hour12 % 10);
        add_colon();
        add_digit(minute / 10);
        add_digit(minute % 10);
        return glyphs;
    }

    if (seconds >= 3600) {
        const int32_t hour = seconds / 3600;
        const int32_t minute = (seconds % 3600) / 60;
        const int32_t second = seconds % 60;
        add_digit(hour / 10);
        add_digit(hour % 10);
        add_colon();
        add_digit(minute / 10);
        add_digit(minute % 10);
        add_colon();
        add_digit(second / 10);
        add_digit(second % 10);
    } else {
        const int32_t minute = seconds / 60;
        const int32_t second = seconds % 60;
        add_digit(minute / 10);
        add_digit(minute % 10);
        add_colon();
        add_digit(second / 10);
        add_digit(second % 10);
    }
    return glyphs;
}
}  // namespace ms
