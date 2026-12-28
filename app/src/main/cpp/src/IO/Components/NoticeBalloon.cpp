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
#include "NoticeBalloon.h"

#include <algorithm>
#include <imgwz/wz.hpp>

#include "../../Constants.h"

namespace ms {
NoticeBalloon::NoticeBalloon(uint16_t max_width) {
    img::node src = img::wz::ui["ChatBalloon.img"]["251"];

    frame_ = src;
    arrow_ = src["arrow"];
    text_label_ = Text(Text::Font::A11B,
                       Text::Alignment::CENTER,
                       Color::Name::WHITE,
                       "",
                       max_width);
}

void NoticeBalloon::show(const std::string &text, int16_t duration) {
    text_label_.change_text(text);
    duration_ = duration;
    age_ = 0;
}

void NoticeBalloon::update() {
    if (duration_ <= 0) {
        return;
    }

    age_ = static_cast<int16_t>(age_ + Constants::TIMESTEP);
    duration_ =
        static_cast<int16_t>(std::max<int16_t>(duration_ - Constants::TIMESTEP, 0));
}

void NoticeBalloon::draw(Point<int16_t> position) const {
    if (duration_ <= 0) {
        return;
    }

    const float fade_in =
        std::clamp(static_cast<float>(age_) / FADE_IN, 0.0f, 1.0f);
    const float fade_out =
        std::clamp(static_cast<float>(duration_) / FADE_OUT, 0.0f, 1.0f);
    const float opacity = std::min(fade_in, fade_out);

    const int16_t width = text_label_.width();
    const int16_t height = text_label_.height();

    // The arrow covers the bottom border under itself, so leave that span out of the frame: on a
    // translucent balloon, drawing both would blend the semi-transparent interior twice.
    const Point<int16_t> arrow_origin = arrow_.get_origin();
    const int16_t gap_left =
        static_cast<int16_t>(position.x() - arrow_origin.x());
    const int16_t gap_right =
        static_cast<int16_t>(gap_left + arrow_.width());

    frame_.draw(position, width, height, opacity, gap_left, gap_right);
    arrow_.draw(DrawArgument(position, opacity));
    text_label_.draw(
        DrawArgument(position - Point<int16_t>(0, height + 4), opacity));
}
}  // namespace ms
