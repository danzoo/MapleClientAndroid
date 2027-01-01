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
#include "Text.h"

#include <algorithm>
#include <utility>

#include "../Util/StringHandling.h"
#include "GraphicsGL.h"

namespace ms {
void Text::metrics(Font id, float &px, bool &bold) {
    switch (id) {
        case Text::Font::A11B:
            px = 11.0f;
            bold = true;
            break;
        case Text::Font::A12M:
            px = 12.0f;
            bold = false;
            break;
        case Text::Font::A12B:
            px = 12.0f;
            bold = true;
            break;
        case Text::Font::A13M:
            px = 13.0f;
            bold = false;
            break;
        case Text::Font::A13B:
            px = 13.0f;
            bold = true;
            break;
        case Text::Font::A15M:
            px = 15.0f;
            bold = false;
            break;
        case Text::Font::A15B:
            px = 15.0f;
            bold = true;
            break;
        case Text::Font::A18M:
            px = 18.0f;
            bold = false;
            break;
        case Text::Font::A11_PUHUI:
            px = 11.0f;
            bold = false;
            break;
        case Text::Font::A12_PUHUI:
            px = 12.0f;
            bold = false;
            break;
        case Text::Font::A13_PUHUI:
            px = 13.0f;
            bold = false;
            break;
        case Text::Font::A22B:
            px = 22.0f;
            bold = true;
            break;
        case Text::Font::A28B:
            px = 28.0f;
            bold = true;
            break;
        case Text::Font::A34B:
            px = 34.0f;
            bold = true;
            break;
        case Text::Font::A11M_OUTLINE:
            px = 11.0f;
            bold = false;
            break;
        case Text::Font::A13B_OUTLINE:
            px = 13.0f;
            bold = true;
            break;
        case Text::Font::A15B_OUTLINE:
            px = 15.0f;
            bold = true;
            break;
        case Text::Font::A12M_OUTLINE:
            px = 12.0f;
            bold = false;
            break;
        case Text::Font::A18M_OUTLINE:
            px = 18.0f;
            bold = false;
            break;
        case Text::Font::A9M:
            px = 9.0f;
            bold = false;
            break;
        case Text::Font::A11M:
        default:
            px = 11.0f;
            bold = false;
            break;
    }
}

bool Text::is_outline(Font id) {
    return id == Font::A11M_OUTLINE || id == Font::A13B_OUTLINE
           || id == Font::A15B_OUTLINE || id == Font::A12M_OUTLINE
           || id == Font::A18M_OUTLINE;
}

Text::FontFamily Text::font_family(Font id) {
    return id == Font::A11_PUHUI || id == Font::A12_PUHUI
           || id == Font::A13_PUHUI
               ? FONT_CHAT_BALLOON
               : FONT_DEFAULT;
}

Text::Text(Font f,
           Alignment a,
           Color::Name c,
           Background b,
           const std::string &t,
           uint16_t mw,
           bool fm,
           int16_t la) :
    font_(f),
    alignment_(a),
    color_(c),
    background_(b),
    max_width_(mw),
    formatted_(fm),
    line_adj_(la) {
    change_text(t);
}

Text::Text(Font f,
           Alignment a,
           Color::Name c,
           const std::string &t,
           uint16_t mw,
           bool fm,
           int16_t la) :
    Text(f, a, c, Background::NONE, t, mw, fm, la) {}

Text::Text() : Text(Font::A11M, Alignment::LEFT, Color::BLACK) {}

void Text::reset_layout() {
    if (text_as_values_.empty()) {
        return;
    }

    layout_ = GraphicsGL::get().create_layout(text_as_values_,
                                              fonts_,
                                              font_,
                                              alignment_,
                                              max_width_,
                                              formatted_,
                                              line_adj_);
}

void Text::change_text(const std::string &t, const std::vector<Font> &fonts) {
    change_text(string_conversion::to_utf8_vector(t), fonts);
    text_ = t;
}

void Text::change_text(const std::vector<uint32_t> &t,
                       const std::vector<Font> &fonts) {
    std::vector<Font> resolved_fonts =
            fonts.size() == t.size() ? fonts : std::vector<Font>(t.size(), font_);

    if (text_as_values_ == t && fonts_ == resolved_fonts) {
        return;
    }

    if (text_.empty()) {
        text_ = "testing";
    }

    text_as_values_ = t;
    fonts_ = std::move(resolved_fonts);

    reset_layout();
}

Text Text::revealed(size_t shown) const {
    Text copy = *this;
    copy.layout_ = layout_.prefix(shown);
    return copy;
}

void Text::change_color(Color::Name c) {
    if (color_ == c) {
        return;
    }

    color_ = c;

    reset_layout();
}

void Text::set_background(Background b) {
    background_ = b;
}

void Text::draw(const DrawArgument &args) const {
    draw(args, Range<int16_t>(0, 0));
}

void Text::draw(const DrawArgument &args,
                const Range<int16_t> &vertical) const {
    GraphicsGL::get().draw_text(args,
                                vertical,
                                text_as_values_,
                                layout_,
                                font_,
                                color_,
                                background_);
}

void Text::draw_layered(const DrawArgument &args) const {
    GraphicsGL::get().draw_scene_text(args,
                                      Range<int16_t>(0, 0),
                                      text_as_values_,
                                      layout_,
                                      font_,
                                      color_,
                                      background_);
}

uint16_t Text::advance(size_t pos) const {
    return layout_.advance(pos);
}

bool Text::empty() const {
    return text_.empty();
}

size_t Text::length() const {
    return text_.size();
}

int16_t Text::width() const {
    return layout_.width();
}

Range<int16_t> Text::ink_bounds() const {
    auto line = layout_.begin();

    if (line == layout_.end()) {
        return Range<int16_t>(0, layout_.width());
    }

    return GraphicsGL::get().ink_horizontal(text_as_values_,
                                            layout_,
                                            *line,
                                            font_,
                                            0);
}

int16_t Text::height() const {
    return layout_.height();
}

Point<int16_t> Text::dimensions() const {
    return layout_.get_dimensions();
}

Point<int16_t> Text::end_offset() const {
    return layout_.get_endoffset();
}

Text::VerticalInk Text::ink_vertical() const {
    return GraphicsGL::get().measure_ink_vertical(text_as_values_, layout_, font_);
}

const std::string &Text::get_text() const {
    return text_;
}

Text::Layout::Layout(std::vector<Layout::Line> l,
                     std::vector<int16_t> a,
                     int16_t w,
                     int16_t h,
                     int16_t ex,
                     int16_t ey) :
    lines_(std::move(l)),
    advances_(std::move(a)),
    dimensions_(w, h),
    end_offset_(ex, ey) {}

Text::Layout::Layout() :
    Layout(std::vector<Layout::Line>(), std::vector<int16_t>(), 0, 0, 0, 0) {}

Text::Layout Text::Layout::prefix(size_t shown) const {
    if (lines_.empty() || shown + 1 >= advances_.size()) {
        return *this;
    }

    std::vector<Line> lines;
    int16_t width = 0;
    int16_t endx = 0;

    for (const auto &line: lines_) {
        Line kept;
        kept.position = line.position;

        for (const auto &word: line.words) {
            if (word.first >= shown) {
                break;
            }

            Word cut = word;
            cut.last = std::min(cut.last, shown);
            kept.words.push_back(cut);
        }

        if (kept.words.empty()) {
            break;
        }

        // The right edge of the last code point let through on this line: the advance stored after a
        // code point is where the next one would begin, and a mark that letters nothing leaves it
        // where the last drawn glyph ended.
        const int16_t right = advances_[kept.words.back().last];

        width = std::max(width, right);
        endx = right;

        lines.push_back(std::move(kept));
    }

    if (lines.empty()) {
        return Layout();
    }

    // One face spaces every line of a text, so the band left under the last line kept is the band the
    // whole layout left under its own last line.
    const int16_t below = dimensions_.y() - lines_.back().position.y();
    const int16_t endy = lines.back().position.y();

    return Layout(std::move(lines), advances_, width, endy + below, endx, endy);
}

int16_t Text::Layout::width() const {
    return dimensions_.x();
}

int16_t Text::Layout::height() const {
    return dimensions_.y();
}

int16_t Text::Layout::advance(size_t index) const {
    return index < advances_.size() ? advances_[index] : 0;
}

Point<int16_t> Text::Layout::get_dimensions() const {
    return dimensions_;
}

Point<int16_t> Text::Layout::get_endoffset() const {
    return end_offset_;
}

Text::Layout::iterator Text::Layout::begin() const {
    return lines_.begin();
}

Text::Layout::iterator Text::Layout::end() const {
    return lines_.end();
}
}  // namespace ms