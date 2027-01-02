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
#include "UIBook.h"

#include <imgwz/wz.hpp>

#include <algorithm>
#include <memory>
#include <utility>

#include "../../Audio/Audio.h"
#include "../Components/MapleButton.h"

namespace ms {
namespace {
// Text boxes of the two pages, worked out from the 478x353 backgrnd art: the cream paper runs
// from x 25 to 231 and x 248 to 452, and from y 5 to 318.
constexpr int16_t PAGE_WIDTH = 186;
constexpr int16_t PAGE_TOP_Y = 22;
constexpr int16_t LEFT_PAGE_X = 36;
constexpr int16_t RIGHT_PAGE_X = 258;

// A 12px line sits 17px apart, so a link's box is a little shorter than the pitch between links.
constexpr int16_t LINK_ASCENT = 13;
constexpr int16_t LINK_DESCENT = 3;
constexpr int16_t LINK_PAD = 2;

constexpr int16_t BTN_HEIGHT = 24;
constexpr int16_t BTN_BOTTOM_MARGIN = 6;
constexpr int16_t BTN_SIDE_MARGIN = 36;
constexpr int16_t BTN_WIDTH = 40;
constexpr int16_t PAPER_BOTTOM = 318;
constexpr int16_t BTN_TOP = PAPER_BOTTOM - BTN_HEIGHT - BTN_BOTTOM_MARGIN;
// Keeps the page text clear of the flip buttons sitting in the bottom corners of the paper.
constexpr int16_t TEXT_BOTTOM = BTN_TOP - 6;
constexpr int16_t MAX_LINE_ADJ = 8;

struct RawLink {
    int32_t page;
    size_t first;
    size_t last;
};

// The `#L<n>#...#l` spans of a page text, in code point indices into the rendered text.
std::vector<RawLink> find_book_links(const std::vector<uint32_t> &cps) {
    std::vector<RawLink> links;
    const size_t length = cps.size();
    size_t i = 0;

    while (i + 3 < length) {
        if (cps[i] != '#' || cps[i + 1] != 'L') {
            i++;
            continue;
        }

        size_t j = i + 2;
        int32_t page = 0;
        bool digits = false;

        while (j < length && cps[j] >= '0' && cps[j] <= '9') {
            page = page * 10 + static_cast<int32_t>(cps[j] - '0');
            digits = true;
            j++;
        }

        if (!digits || j >= length || cps[j] != '#') {
            i++;
            continue;
        }

        const size_t first = j + 1;
        size_t close = length;

        for (size_t k = first; k + 1 < length; k++) {
            if (cps[k] != '#') {
                continue;
            }

            if (cps[k + 1] == 'l') {
                close = k;
                break;
            }

            if (cps[k + 1] == 'L') {
                break;
            }
        }

        links.push_back({ page, first, close });

        if (close >= length) {
            break;
        }

        i = close + 2;
    }

    return links;
}
}  // namespace

UIBook::UIBook(int32_t item_id) :
    UIDragElement<PosBOOK>(Point<int16_t>(0, 0)),
    pages_(ItemData::get(item_id).get_book()),
    spread_(0),
    spread_count_(static_cast<int32_t>((pages_.size() + 1) / 2)) {
    img::node book = img::wz::ui["UIWindow.img"]["Book"];
    img::node backgrnd = book["backgrnd"];

    sprites_.emplace_back(backgrnd);

    const Point<int16_t> dimensions = Texture(backgrnd).get_dimensions();

    buttons_[Buttons::BT_CLOSE] = std::make_unique<MapleButton>(
        book["BtClose"],
        Point<int16_t>(dimensions.x() - 46, 7));

    const int16_t button_y = BTN_TOP;

    buttons_[Buttons::BT_PREV] = std::make_unique<MapleButton>(
        book["BtPrev"],
        Point<int16_t>(BTN_SIDE_MARGIN, button_y));
    buttons_[Buttons::BT_NEXT] = std::make_unique<MapleButton>(
        book["BtNext"],
        Point<int16_t>(dimensions.x() - BTN_SIDE_MARGIN - BTN_WIDTH, button_y));

    dimension_ = dimensions;
    drag_area_ = dimensions;

    if (spread_count_ < 1) {
        spread_count_ = 1;
    }

    set_spread(0);
}

void UIBook::draw(float inter) const {
    draw_sprites(inter);

    const Range<int16_t> clip(position_.y() + PAGE_TOP_Y - 4,
                              position_.y() + BTN_TOP);

    for (const auto &side : texts_) {
        for (const PageText &entry : side) {
            entry.text.draw(DrawArgument(position_ + entry.origin), clip);
        }
    }

    draw_buttons(inter);
}

Cursor::State UIBook::send_cursor(bool pressed, Point<int16_t> cursorpos) {
    if (pressed && !dragged_ && !is_in_drag_range(cursorpos)) {
        if (const int32_t page = link_page_at(cursorpos); page >= 0) {
            Sound(Sound::Name::BUTTON_CLICK).play();
            set_spread(page / 2);

            return Cursor::State::IDLE;
        }
    }

    return UIDragElement::send_cursor(pressed, cursorpos);
}

void UIBook::send_key(int32_t, bool pressed, bool escape) {
    if (pressed && escape) {
        close();
    }
}

UIElement::Type UIBook::get_type() const {
    return TYPE;
}

Button::State UIBook::button_pressed(uint16_t buttonid) {
    switch (buttonid) {
        case Buttons::BT_CLOSE: close(); break;
        case Buttons::BT_PREV:
            set_spread(spread_ - 1);

            return spread_ > 0 ? Button::State::NORMAL : Button::State::DISABLED;
        case Buttons::BT_NEXT:
            set_spread(spread_ + 1);

            return spread_ + 1 < spread_count_ ? Button::State::NORMAL
                                               : Button::State::DISABLED;
        default: break;
    }

    return Button::State::NORMAL;
}

bool UIBook::is_in_drag_range(Point<int16_t> cursorpos) const {
    uint16_t buttonid = 0;

    if (button_at(cursorpos, buttonid)) {
        return false;
    }

    if (link_page_at(cursorpos) >= 0) {
        return false;
    }

    return Rectangle<int16_t>(position_, position_ + dimension_).contains(cursorpos);
}

void UIBook::set_spread(int32_t spread) {
    spread_ = static_cast<int32_t>(std::clamp(spread, 0, spread_count_ - 1));

    build_page(spread_ * 2, LEFT_PAGE_X, texts_[0], links_[0]);
    build_page(spread_ * 2 + 1, RIGHT_PAGE_X, texts_[1], links_[1]);

    update_buttons();
}

void UIBook::build_page(int32_t page_index,
                        int16_t page_x,
                        std::vector<PageText> &texts,
                        std::vector<PageLink> &links) const {
    if (page_index < 0 || page_index >= static_cast<int32_t>(pages_.size())) {
        texts.clear();
        links.clear();
        return;
    }

    auto layout_page = [&](int16_t line_adj) -> int16_t {
        texts.clear();
        links.clear();

        int16_t y = PAGE_TOP_Y;

        for (const ItemData::BookLine &line : pages_[page_index]) {
            Text::Alignment alignment = Text::Alignment::LEFT;
            int16_t anchor_x = page_x;

            switch (line.align) {
                case 1:
                    alignment = Text::Alignment::CENTER;
                    anchor_x = static_cast<int16_t>(page_x + PAGE_WIDTH / 2);
                    break;
                case 2:
                    alignment = Text::Alignment::RIGHT;
                    anchor_x = static_cast<int16_t>(page_x + PAGE_WIDTH);
                    break;
                default: break;
            }

            Text text(Text::Font::A12M,
                      alignment,
                      Color::Name::DARKGREY,
                      line.text,
                      PAGE_WIDTH,
                      true,
                      line_adj);
            const Point<int16_t> origin(anchor_x, y);

            for (const RawLink &raw : find_book_links(text.codepoints())) {
                if (raw.page < 0 || raw.page >= static_cast<int32_t>(pages_.size())) {
                    continue;
                }

                bool found = false;
                int16_t left = 0;
                int16_t top = 0;
                int16_t right = 0;
                int16_t bottom = 0;

                for (const Text::Layout::Line &layout_line : text.layout()) {
                    bool line_found = false;
                    int16_t line_left = 0;
                    int16_t line_right = 0;
                    size_t line_first = SIZE_MAX;
                    size_t line_last = 0;

                    for (const Text::Layout::Word &word : layout_line.words) {
                        if (word.first < line_first) {
                            line_first = word.first;
                        }

                        if (word.last > line_last) {
                            line_last = word.last;
                        }

                        if (word.last <= raw.first || word.first >= raw.last) {
                            continue;
                        }

                        const size_t from = std::max(word.first, raw.first);
                        const size_t to = std::min(word.last, raw.last);
                        const int16_t pen_from = static_cast<int16_t>(
                            layout_line.position.x() + text.advance(from));
                        const int16_t pen_to = static_cast<int16_t>(
                            layout_line.position.x() + text.advance(to));

                        if (!line_found || pen_from < line_left) {
                            line_left = pen_from;
                        }

                        if (!line_found || pen_to > line_right) {
                            line_right = pen_to;
                        }

                        line_found = true;
                    }

                    if (!line_found) {
                        continue;
                    }

                    // A line that is nothing but the link is clickable across the whole page
                    // column, so a thumb does not have to find the few words themselves.
                    const bool covers_line = raw.first <= line_first
                        && raw.last >= line_last;
                    const int16_t lx1 = covers_line
                                            ? page_x
                                            : static_cast<int16_t>(origin.x() + line_left - LINK_PAD);
                    const int16_t lx2 = covers_line
                                            ? static_cast<int16_t>(page_x + PAGE_WIDTH)
                                            : static_cast<int16_t>(origin.x() + line_right + LINK_PAD);
                    const int16_t ly1 = static_cast<int16_t>(
                        origin.y() + layout_line.position.y() - LINK_ASCENT);
                    const int16_t ly2 = static_cast<int16_t>(
                        origin.y() + layout_line.position.y() + LINK_DESCENT);

                    if (!found) {
                        left = lx1;
                        right = lx2;
                        top = ly1;
                        bottom = ly2;
                        found = true;
                    } else {
                        left = std::min(left, lx1);
                        right = std::max(right, lx2);
                        top = std::min(top, ly1);
                        bottom = std::max(bottom, ly2);
                    }
                }

                if (found) {
                    links.push_back({ Rectangle<int16_t>(Point<int16_t>(left, top),
                                                         Point<int16_t>(right, bottom)),
                                      raw.page });
                }
            }

            y = static_cast<int16_t>(y + text.height());
            texts.push_back(PageText{ std::move(text), origin });
        }

        return y;
    };

    // Tighten the line pitch just enough for dense pages to stay above the corner buttons.
    int16_t bottom = layout_page(0);

    for (int16_t line_adj = 1;
         bottom > TEXT_BOTTOM && line_adj <= MAX_LINE_ADJ;
         ++line_adj) {
        bottom = layout_page(line_adj);
    }
}

int32_t UIBook::link_page_at(Point<int16_t> cursorpos) const {
    // A link only occupies one 16px-tall line, which is smaller than a fingertip. The box is
    // grown on every side and where two grow into each other the nearer row wins, so a tap
    // between two entries of the table of contents picks the one it is closer to.
    constexpr int16_t HIT_PAD_X = 8;
    constexpr int16_t HIT_PAD_Y = 10;

    const Point<int16_t> local = cursorpos - position_;

    const PageLink *best = nullptr;
    int32_t best_offset = 0;

    for (const auto &links : links_) {
        for (const PageLink &link : links) {
            const Rectangle<int16_t> &bounds = link.bounds;

            if (local.x() < bounds.left() - HIT_PAD_X
                || local.x() > bounds.right() + HIT_PAD_X
                || local.y() < bounds.top() - HIT_PAD_Y
                || local.y() > bounds.bottom() + HIT_PAD_Y) {
                continue;
            }

            const int32_t center_y = (bounds.top() + bounds.bottom()) / 2;
            const int32_t dy = local.y() - center_y;
            const int32_t offset = dy < 0 ? -dy : dy;

            if (!best || offset < best_offset) {
                best = &link;
                best_offset = offset;
            }
        }
    }

    return best ? best->page : -1;
}

void UIBook::update_buttons() {
    buttons_[Buttons::BT_PREV]->set_state(
        spread_ > 0 ? Button::State::NORMAL : Button::State::DISABLED);
    buttons_[Buttons::BT_NEXT]->set_state(
        spread_ + 1 < spread_count_ ? Button::State::NORMAL : Button::State::DISABLED);
}

void UIBook::close() {
    deactivate();
}
}  // namespace ms
