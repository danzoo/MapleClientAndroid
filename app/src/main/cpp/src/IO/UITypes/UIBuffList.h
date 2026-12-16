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

#include <unordered_map>

#include "../Components/IconCover.h"
#include "../Constants.h"
#include "../Graphics/Texture.h"
#include "../Template/Rectangle.h"
#include "../UIElement.h"

namespace ms {
class BuffIcon {
public:
    BuffIcon(int32_t buff, int32_t dur, int32_t total);

    void draw(Point<int16_t> position, float alpha) const;

    bool update();

    // False means a real extension: the caller must construct a fresh icon.
    bool sync_remaining(int32_t duration);

private:
    static const uint16_t FLASH_TIME_ = 3'000;

    Texture icon_;
    // The generic buff frame under a piece that has no stat icon of its own, and the shift that
    // seats the piece's bottle inside it. Monster cards skip the frame entirely.
    Texture base_;
    Point<int16_t> icon_offset_{ 0, 0 };
    // Where the time fill's top-left sits relative to the icon anchor: the shared 30x30 slot
    // for framed icons, the card texture's own top-left for a shaped monster-card fill.
    Point<int16_t> cover_offset_{ 1, -31 };
    bool has_base_ = false;
    bool battleship_ = false;
    IconCover cover_;
    int32_t buffid_;
    int32_t duration_;
    Linear<float> opacity_;
    float opcstep_;
};

class UIBuffList : public UIElement {
public:
    static constexpr Type TYPE = UIElement::Type::BUFF_LIST;
    static constexpr bool FOCUSED = false;
    static constexpr bool TOGGLED = false;

    UIBuffList();

    void draw(float inter) const override;

    void update() override;

    void update_screen(int16_t new_width, int16_t new_height) override;

    Cursor::State send_cursor(bool pressed, Point<int16_t> position) override;

    void doubleclick(Point<int16_t> cursorpos) override;

    bool is_in_range(Point<int16_t> cursorpos) const override;

    UIElement::Type get_type() const override;

    void add_buff(int32_t buffid, int32_t duration, int32_t total);

    // Drop the icon of a buff the server has cancelled.
    void remove_buff(int32_t buffid);

private:
    // The whole row of icons, which grows leftwards from the right-hand anchor as buffs arrive.
    Rectangle<int16_t> row_bounds() const;

    std::unordered_map<int32_t, BuffIcon> icons_;
    int32_t tooltip_buffid_ = 0;
};
}  // namespace ms