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
#include "ChatBalloon.h"

#include <algorithm>
#include <imgwz/wz.hpp>

#include "../Constants.h"
#include "../Util/StringHandling.h"

namespace ms {
ChatBalloon::ChatBalloon(int8_t type) {
    type_ = type;
    party_ = false;

    apply_style();

    text_label_ = Text(Text::Font::A13_PUHUI,
                       Text::Alignment::CENTER,
                       Color::Name::BLACK,
                       "",
                       80);

    duration_ = 0;
}

ChatBalloon::ChatBalloon() : ChatBalloon(0) {}

void ChatBalloon::set_party(bool party) {
    if (party_ != party) {
        party_ = party;
        apply_style();
    }
}

void ChatBalloon::apply_style() {
    if (party_) {
        img::node src = img::wz::ui["ChatBalloon.img"]["party"]["0"];

        arrow_ = src["arrow"];
        frame_ = MapleFrame(src, true);
        return;
    }

    std::string typestr;

    if (type_ < 0) {
        switch (type_) {
            case -1: typestr = "dead"; break;
        }
    } else {
        typestr = std::to_string(type_);
    }

    img::node src = img::wz::ui["ChatBalloon.img"][typestr];

    arrow_ = src["arrow"];
    frame_ = MapleFrame(src, true);
}

void ChatBalloon::change_text(const std::string &text) {
    const size_t separator = text.find(": ");
    std::vector<Text::Font> fonts(
            string_conversion::to_utf8_vector(text).size(),
            Text::Font::A13_PUHUI);

    if (separator != std::string::npos) {
        const size_t prefix_length = string_conversion::to_utf8_vector(
                text.substr(0, separator + 1)).size();
        std::fill(fonts.begin(), fonts.begin() + prefix_length, Text::Font::A13M);
    }

    text_label_.change_text(text, fonts);

    duration_ = DURATION;
}

void ChatBalloon::draw(Point<int16_t> position) const {
    if (duration_ == 0) {
        return;
    }

    const Text::VerticalInk ink = text_label_.ink_vertical();
    const int16_t ink_height = static_cast<int16_t>(ink.bottom - ink.top);
    const int16_t frame_width = text_label_.width();
    const int16_t frame_height = static_cast<int16_t>(ink_height + 2 * PADDING);

    frame_.draw(position, frame_width, frame_height);
    arrow_.draw(position);

    const int16_t draw_y = static_cast<int16_t>(
            position.y() - frame_height / 2 - (ink.top + ink.bottom) / 2);
    text_label_.draw_layered(Point<int16_t>(position.x(), draw_y));
}

void ChatBalloon::update() {
    duration_ -= Constants::TIMESTEP;

    if (duration_ < 0) {
        duration_ = 0;
    }
}

void ChatBalloon::expire() {
    duration_ = 0;
}

ChatBalloonHorizontal::ChatBalloonHorizontal() {
    img::node Balloon = img::wz::ui["Login.img"]["WorldNotice"]["Balloon"];

    arrow_ = Balloon["arrow"];
    center_ = Balloon["c"];
    east_ = Balloon["e"];
    north_east_ = Balloon["ne"];
    north_ = Balloon["n"];
    north_west_ = Balloon["nw"];
    west_ = Balloon["w"];
    south_west_ = Balloon["sw"];
    south_ = Balloon["s"];
    south_east_ = Balloon["se"];

    xtile_ = std::max<int16_t>(north_.width(), 1);
    ytile_ = std::max<int16_t>(west_.height(), 1);

    text_label_ = Text(Text::Font::A12_PUHUI,
                       Text::Alignment::LEFT,
                       Color::Name::BLACK,
                       "",
                       300);
}

void ChatBalloonHorizontal::draw(Point<int16_t> position) const {
    int16_t width = text_label_.width() + 9;
    int16_t height = text_label_.height() - 2;

    int16_t left = position.x() - width / 2;
    int16_t top = position.y() - height;
    int16_t right = left + width;
    int16_t bottom = top + height;

    north_west_.draw(DrawArgument(left, top));
    south_west_.draw(DrawArgument(left, bottom));

    for (int y = top; y < bottom; y += ytile_) {
        west_.draw(DrawArgument(left, y));
        east_.draw(DrawArgument(right, y));
    }

    center_.draw(DrawArgument(Point<int16_t>(left - 8, top),
                              Point<int16_t>(width + 8, height)));

    for (int x = left; x < right; x += xtile_) {
        north_.draw(DrawArgument(x, top));
        south_.draw(DrawArgument(x, bottom));
    }

    north_east_.draw(DrawArgument(right, top));
    south_east_.draw(DrawArgument(right, bottom));

    arrow_.draw(DrawArgument(right + 1, top));
    text_label_.draw(DrawArgument(left + 6, top - 5));
}

void ChatBalloonHorizontal::change_text(const std::string &text) {
    text_label_.change_text(text);
}
}  // namespace ms