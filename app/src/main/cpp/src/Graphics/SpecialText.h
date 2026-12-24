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

#include "Text.h"

namespace ms {
struct OutlinedText {
    Text inner;
    Text l;
    Text r;
    Text t;
    Text b;

    OutlinedText(Text::Font font,
                 Text::Alignment alignment,
                 Color::Name innerColor,
                 Color::Name outerColor) :
        inner(Text(font, alignment, innerColor)),
        l(Text(font, alignment, outerColor)),
        r(Text(font, alignment, outerColor)),
        t(Text(font, alignment, outerColor)),
        b(Text(font, alignment, outerColor)) {}

    OutlinedText() = default;

    void draw(Point<int16_t> parentpos) const {
        draw(parentpos, 1.0f);
    }

    void draw(Point<int16_t> parentpos, float opacity) const {
        if (opacity <= 0.0f) {
            return;
        }
        l.draw(DrawArgument(parentpos + Point<int16_t>(-1, 0), opacity));
        r.draw(DrawArgument(parentpos + Point<int16_t>(1, 0), opacity));
        t.draw(DrawArgument(parentpos + Point<int16_t>(0, -1), opacity));
        b.draw(DrawArgument(parentpos + Point<int16_t>(0, 1), opacity));
        inner.draw(DrawArgument(parentpos, opacity));
    }

    void change_text(const std::string &text) {
        inner.change_text(text);
        l.change_text(text);
        r.change_text(text);
        t.change_text(text);
        b.change_text(text);
    }

    void change_color(Color::Name color) { inner.change_color(color); }

    int16_t width() const { return inner.width(); }
};

struct StrokeOutlinedText {
    Text outline;
    Text inner;

    StrokeOutlinedText(Text::Font inner_font,
                       Text::Font outline_font,
                       Text::Alignment alignment,
                       Color::Name innerColor,
                       Color::Name outerColor) :
        outline(Text(outline_font, alignment, outerColor)),
        inner(Text(inner_font, alignment, innerColor)) {}

    StrokeOutlinedText() = default;

    void draw(Point<int16_t> parentpos) const {
        draw(parentpos, 1.0f);
    }

    void draw(Point<int16_t> parentpos, float opacity) const {
        if (opacity <= 0.0f) {
            return;
        }

        outline.draw(DrawArgument(parentpos, opacity));
        inner.draw(DrawArgument(parentpos, opacity));
    }

    // Paints the fill in `count` flat colour bands stacked from the top of the ink down, so the
    // colour changes in visible steps instead of blending smoothly. The inner text must be white
    // for the band colours to show as given, since the glyph colour is used to tint the draw colour.
    void draw_gradient(Point<int16_t> parentpos,
                       const Color *colors,
                       size_t count,
                       float opacity = 1.0f) const {
        if (opacity <= 0.0f || count == 0) {
            return;
        }

        outline.draw(DrawArgument(parentpos, opacity));

        const Text::VerticalInk ink = inner.ink_vertical();
        // One logical pixel of slack on both ends keeps the outer bands from clipping the
        // antialiased edge of the ink when the logical ink box rounds inside the device box.
        const int16_t ink_top = parentpos.y() + ink.top - 1;
        const int16_t ink_bottom = parentpos.y() + ink.bottom + 1;
        const int32_t height = ink_bottom - ink_top;

        if (height <= 0) {
            inner.draw(DrawArgument(parentpos,
                                    Color(colors[0].r(),
                                          colors[0].g(),
                                          colors[0].b(),
                                          opacity)));
            return;
        }

        const int32_t steps = static_cast<int32_t>(count);

        for (size_t i = 0; i < count; i++) {
            const int16_t band_top = static_cast<int16_t>(
                ink_top + height * static_cast<int32_t>(i) / steps);
            const int16_t band_bottom = static_cast<int16_t>(
                ink_top + height * static_cast<int32_t>(i + 1) / steps);

            if (band_bottom <= band_top) {
                continue;
            }

            inner.draw(DrawArgument(parentpos,
                                    Color(colors[i].r(),
                                          colors[i].g(),
                                          colors[i].b(),
                                          opacity)),
                       Range<int16_t>(band_top, band_bottom));
        }
    }

    void change_text(const std::string &text) {
        outline.change_text(text);
        inner.change_text(text);
    }

    void change_color(Color::Name color) { inner.change_color(color); }

    bool empty() const { return inner.empty(); }

    int16_t width() const { return inner.width(); }
};

struct ShadowText {
    Text top;
    Text shadow;

    ShadowText(Text::Font font,
               Text::Alignment alignment,
               Color::Name topColor,
               Color::Name shadowColor) :
        top(Text(font, alignment, topColor)),
        shadow(Text(font, alignment, shadowColor)) {}

    ShadowText() = default;

    void draw(Point<int16_t> parentpos) const {
        shadow.draw(parentpos + Point<int16_t>(1, 1));
        top.draw(parentpos);
    }

    void change_text(const std::string &text) {
        top.change_text(text);
        shadow.change_text(text);
    }

    void change_color(Color::Name color) { top.change_color(color); }

    int16_t width() const { return top.width(); }
};
}  // namespace ms