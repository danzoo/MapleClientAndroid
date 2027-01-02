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
#include <vector>

#include "../../Data/ItemData.h"
#include "../Graphics/Text.h"
#include "../UIDragElement.h"

namespace ms {
// An open book item (Item.wz/Etc/0416.img .../book): two pages of marked-up text at a time,
// flipped with the page buttons and #L links.
class UIBook : public UIDragElement<PosBOOK> {
public:
    static constexpr Type TYPE = UIElement::Type::BOOK;
    static constexpr bool FOCUSED = false;
    static constexpr bool TOGGLED = false;
    // 新手指南 (Item.wz/Etc/0416.img): opened by the 指南 key action without an inventory item.
    static constexpr int32_t GUIDE_ITEM_ID = 4161001;

    explicit UIBook(int32_t item_id);

    void draw(float inter) const override;

    Cursor::State send_cursor(bool pressed, Point<int16_t> cursorpos) override;

    void send_key(int32_t keycode, bool pressed, bool escape) override;

    UIElement::Type get_type() const override;

protected:
    Button::State button_pressed(uint16_t buttonid) override;

    bool is_in_drag_range(Point<int16_t> cursorpos) const override;

private:
    enum Buttons : uint16_t { BT_CLOSE, BT_PREV, BT_NEXT };

    struct PageText {
        Text text;
        Point<int16_t> origin;
    };

    struct PageLink {
        Rectangle<int16_t> bounds;
        int32_t page;
    };

    void set_spread(int32_t spread);

    void build_page(int32_t page_index,
                    int16_t page_x,
                    std::vector<PageText> &texts,
                    std::vector<PageLink> &links) const;

    int32_t link_page_at(Point<int16_t> cursorpos) const;

    void update_buttons();

    void close();

    const std::vector<ItemData::BookPage> &pages_;
    int32_t spread_;
    int32_t spread_count_;
    std::array<std::vector<PageText>, 2> texts_;
    std::array<std::vector<PageLink>, 2> links_;
};
}  // namespace ms
