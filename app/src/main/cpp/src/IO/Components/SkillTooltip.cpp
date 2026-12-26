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
#include "SkillTooltip.h"

#include <imgwz/wz.hpp>

#include "../Data/SkillData.h"
#include "../UIStrings.h"
#include "../../Util/StringHandling.h"

namespace ms {
namespace {
// The description sits right of the skill icon rather than inside the text margin, so it has its own
// left edge and only shares the right one.
constexpr int16_t DESC_OFFSET = 73;

// The frame is anchored at its horizontal centre this far from the left edge of the preview, so the
// content edges it leaves can be worked out before anything is placed.
constexpr int16_t FRAME_CENTER_X = 176;

// The archive hard-wraps a description to the PC tooltip's own column, so in this narrower one the
// breaks leave lines that stop halfway across and the block reads as ragged. The leading level tag
// is a heading and keeps its line; every other break becomes part of the prose, which the layout
// then wraps by the column's width.
std::string reflow_description(const std::string &text) {
    const std::string mark = "\\n";
    size_t first = text.find(mark);

    if (first == std::string::npos) {
        return text;
    }

    size_t head_start = text.find_first_not_of(' ');
    size_t head_end = first > 0 ? text.find_last_not_of(' ', first - 1) : std::string::npos;
    bool heading = head_start != std::string::npos && head_end != std::string::npos
                   && head_start <= head_end && text[head_start] == '['
                   && text[head_end] == ']';

    std::string out;

    if (heading) {
        out = text.substr(head_start, head_end - head_start + 1) + mark;
    }

    size_t pos = heading ? first + mark.size() : 0;

    while (true) {
        size_t next = text.find(mark, pos);
        size_t piece_end = next == std::string::npos ? text.size() : next;
        size_t start = text.find_first_not_of(' ', pos);

        if (start != std::string::npos && start < piece_end) {
            size_t end = text.find_last_not_of(' ', piece_end - 1);

            if (end != std::string::npos && end >= start) {
                out.append(text, start, end - start + 1);
            }
        }

        if (next == std::string::npos) {
            break;
        }

        pos = next + mark.size();
    }

    return out;
}

bool is_digit_character(uint32_t point) {
    return point >= '0' && point <= '9';
}

bool is_letter_character(uint32_t point) {
    return (point >= 'A' && point <= 'Z') || (point >= 'a' && point <= 'z');
}

// Half-width marks that have a full-width Chinese form take it. Anything else is a numeric or unit
// symbol and is left as the archive wrote it.
uint32_t wide_mark(uint32_t point) {
    switch (point) {
        case ',': return 0xFF0C;
        case '.': return 0x3002;
        case ':': return 0xFF1A;
        case ';': return 0xFF1B;
        case '!': return 0xFF01;
        case '?': return 0xFF1F;
        case '(': return 0xFF08;
        case ')': return 0xFF09;
        case '[': return 0x3010;
        case ']': return 0x3011;
        case '/': return 0xFF0F;
        case '~': return 0xFF5E;
        default: return point;
    }
}

// The archive mixes half-width marks into Chinese sentences and pads them with spaces that only made
// sense to the client it was written for. A reader of one language sees one form: every mark takes
// its full-width shape and the spaces either side of it are dropped. A point between two digits is a
// decimal point and belongs to the number, so it keeps its half-width form and its spacing. A space
// only survives between two Latin words; anywhere else it is the archive's own layout, and keeping it
// would pin the wrap to where that client's column ended.
std::string unify_punctuation(const std::string &text) {
    std::vector<uint32_t> points = string_conversion::to_utf8_vector(text);
    std::string out;
    bool space = false;
    uint32_t last = 0;

    for (size_t i = 0; i < points.size(); i++) {
        uint32_t point = points[i];

        if (point == ' ') {
            space = true;
            continue;
        }

        bool decimal = point == '.' && i > 0 && i + 1 < points.size()
                       && is_digit_character(points[i - 1])
                       && is_digit_character(points[i + 1]);

        if (!decimal) {
            point = wide_mark(point);
        }

        if (space && is_letter_character(last) && is_letter_character(point)) {
            out.push_back(' ');
        }

        space = false;
        out += string_conversion::to_utf8_string(point);
        last = point;
    }

    return out;
}
}  // namespace

SkillTooltip::SkillTooltip() {
    img::node Frame = img::wz::ui["UIToolTip.img"]["Item"]["Frame2"];

    frame_ = Frame;
    cover_ = Frame["cover"];

    skill_id_ = 0;
}

void SkillTooltip::set_skill(int32_t id,
                             int32_t level,
                             int32_t mlevel,
                             int64_t expiration) {
    if (skill_id_ == id && level_ == level) {
        return;
    }

    skill_id_ = id;
    level_ = level;

    if (skill_id_ == 0) {
        return;
    }

    const SkillData &data = SkillData::get(id);

    int32_t masterlevel;

    if (mlevel > 0) {
        masterlevel = mlevel;
    } else {
        masterlevel = data.get_masterlevel();
    }

    std::string descstr = data.get_desc();

    if (masterlevel > 0) {
        // The archive writes this tag itself, in Chinese, but with the number as published rather
        // than the number this skill really has - so the number is replaced in place and no second
        // tag is added beside it. The colon comes in both a full-width and a half-width form in the
        // files, so the number is found by scanning for digits inside the bracket instead of after
        // one particular colon.
        const std::string mltag = UIStrings::Tooltip::MAX_LEVEL_TAG;
        const std::string mlstr = std::to_string(masterlevel);
        const std::string digits = "0123456789";

        size_t mlstart = descstr.find(mltag);
        size_t mlclose = descstr.find(']', mlstart);
        size_t mlpos =
            descstr.find_first_of(digits, mlstart + mltag.size());

        if (mlpos == std::string::npos || mlclose == std::string::npos
            || mlpos >= mlclose) {
            descstr.insert(0, "[" + mltag + " : " + mlstr + "]\\n");
        } else {
            size_t mlend = descstr.find_first_not_of(digits, mlpos);
            descstr.replace(mlpos, mlend - mlpos, mlstr);
        }
    }

    const std::string exptag = "#cAvailable until";

    if (expiration > 0) {
        // TODO: Blank
    } else {
        size_t expstart = descstr.find(exptag);
        size_t expend = descstr.find('#', expstart + 1);

        if (expstart < expend && expend != std::string::npos) {
            size_t expsize = expend - expstart + 1;
            descstr.erase(expstart, expsize);
        }
    }

    descstr = unify_punctuation(reflow_description(descstr));

    std::string levelstr;
    bool current = level > 0;
    bool next = level < masterlevel;

    if (current) {
        levelstr += UIStrings::Tooltip::CURRENT_LEVEL_PREFIX + std::to_string(level) + "]\\n"
                    + data.get_level_desc(level);
    }

    if (current && next) {
        levelstr += "\\n";
    }

    if (next) {
        levelstr += UIStrings::Tooltip::NEXT_LEVEL_PREFIX + std::to_string(level + 1) + "]\\n"
                    + data.get_level_desc(level + 1);
    }

    levelstr = unify_punctuation(levelstr);

    width_ = 292;

    // Only the horizontal edges are taken from this. The vertical ones depend on how tall the text
    // turns out, which is not known until the text exists - and the text cannot be laid out until
    // the horizontal edges are known. The frame's width does not change with its height, so the
    // edges come out the same whatever height is passed.
    MapleFrame::Box box = frame_.inner_box(Point<int16_t>(FRAME_CENTER_X, 1),
                                           width_,
                                           1);

    icon_ = data.get_icon(SkillData::Icon::NORMAL, level);

    text_x_ = box.left + Tooltip::TEXT_MARGIN;

    // The tile is the art magnified twice with two units of padding on each side, so where it ends
    // depends on the icon rather than on the frame.
    int16_t icon_width = (icon_.get_dimensions().x() * 2) + 4;

    // The description column is the tile's neighbour on the right and has to start clear of it. The
    // fixed offset was only ever right while the tile sat left of the text edge; once the tile moved
    // onto that edge its last units ran over the first glyph of every line in the column.
    desc_x_ = std::max(box.left + DESC_OFFSET, text_x_ + icon_width + 8);

    int16_t edge = box.right - Tooltip::TEXT_MARGIN;
    int16_t text_w = edge - text_x_;
    int16_t desc_w = edge - desc_x_;

    std::string name_text = data.get_name();

#ifdef MS_DEBUG_HITBOXES
    // Debug builds only: the id makes it obvious which WZ entry the hovered skill resolves to,
    // which matters when several skills share a name or were remapped to a canonical id.
    name_text += "  [ID: " + std::to_string(skill_id_) + "]";
#endif

    name_ = Text(Text::Font::A15M,
                 Text::Alignment::LEFT,
                 Color::Name::WHITE,
                 name_text,
                 text_w);
    desc_ = Text(Text::Font::A12M,
                 Text::Alignment::LEFT,
                 Color::Name::WHITE,
                 descstr,
                 desc_w);
    level_desc_ = Text(Text::Font::A12M,
                       Text::Alignment::LEFT,
                       Color::Name::WHITE,
                       levelstr,
                       text_w);

    int16_t desc_height = desc_.height() + 11;

    icon_offset_ = name_.height();
    level_offset_ = std::max<int16_t>(desc_height, 85);
    height_ = icon_offset_ + level_offset_ + level_desc_.height();

    line_ = ColorLine(box.right - Tooltip::TEXT_MARGIN - text_x_,
                      Color::Name::WHITE,
                      1.0f);
    box_ = ColorBox(icon_width, icon_width, Color::Name::WHITE, 0.65f);
}

bool SkillTooltip::build(NativeTooltip::List &list, Point<int16_t> pos) const {
    if (skill_id_ == 0) {
        return false;
    }

    // The same clamp the pass that used to draw this worked out, for the same reason: the preview is
    // placed against the finger that opened it and has to come back inside the interface's screen
    // when the finger is near an edge.
    int16_t max_width = Constants::Constants::get().get_ui_viewwidth();
    int16_t max_height = Constants::Constants::get().get_ui_viewheight();
    int16_t cur_width = pos.x() + width_ + 45;
    int16_t cur_height = pos.y() + height_ + 35;

    int16_t adj_x = cur_width - max_width;
    int16_t adj_y = cur_height - max_height;

    if (adj_x > 0) {
        pos.shift_x(adj_x * -1);
    }

    if (adj_y > 0) {
        pos.shift_y(adj_y * -1);
    }

    frame_.build(list,
                 pos + Point<int16_t>(FRAME_CENTER_X, height_ + 11),
                 width_,
                 height_ - 1,
                 "Frame2");
    list.text(name_, pos + Point<int16_t>(text_x_, 3));
    list.picture(cover_, DrawArgument(pos + Point<int16_t>(16, -1)), "Frame2/cover");

    pos.shift_y(icon_offset_);

    // The tile is the icon's visible left edge, so it is set to the same one the text under it is
    // laid out against. The art sits two units inside it, because the tile is two units wider than
    // the art on each side.
    list.block(pos + Point<int16_t>(text_x_, 21),
               Point<int16_t>(box_.width(), box_.height()),
               box_.color(),
               box_.opacity());
    list.icon(icon_,
              DrawArgument(pos + Point<int16_t>(text_x_ + 2, 87), 2.0f, 2.0f));
    list.text(desc_, pos + Point<int16_t>(desc_x_, 15));

    pos.shift_y(level_offset_);

    list.block(pos + Point<int16_t>(text_x_, 10),
               Point<int16_t>(line_.width(), 1),
               line_.color(),
               line_.opacity());
    list.text(level_desc_, pos + Point<int16_t>(text_x_, 11));

    return true;
}
}  // namespace ms