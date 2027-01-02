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
#include "UISystemButton.h"

#include <imgwz/wz.hpp>

#include "../../Audio/Audio.h"
#include "../../Template/Rectangle.h"
#include "../Components/MapleButton.h"
#include "../Components/SystemButtonStyle.h"
#include "../QuickSlots.h"
#include "../UI.h"
#include "../UIStrings.h"
#include "../Window.h"

namespace ms {
    namespace {
        constexpr int16_t kButtonSize = 32;
        constexpr int16_t kCellSize = 35;
        constexpr int16_t kTitleBarHeight = 20;
        constexpr Point<int16_t> kGridOrigin(11, 24);
        constexpr Point<int16_t> kCellPitch(36, 35);
        constexpr Point<int16_t> kButtonInset(
            (kCellSize - kButtonSize) / 2,
            (kCellSize - kButtonSize) / 2);
        constexpr int16_t kVisibleRows = 6;
        constexpr int16_t kGridColumns = 7;
        constexpr Point<int16_t> kSliderPos(262, 24);
        constexpr int16_t kSliderBottom = 222;

        constexpr Color kTitleGradient[] = {
            Color(1.00f, 1.00f, 0.75f, 1.0f),
            Color(1.00f, 0.97f, 0.35f, 1.0f),
            Color(1.00f, 0.86f, 0.00f, 1.0f),
            Color(1.00f, 0.68f, 0.00f, 1.0f)
        };

        Point<int16_t> cell_origin(int16_t row, int16_t column) {
            return kGridOrigin
                   + Point<int16_t>(kCellPitch.x() * column,
                                    kCellPitch.y() * row);
        }
    }  // namespace

    UISystemButton::UISystemButton() : UIDragElement<PosSYSTEMBUTTON>() {
        img::node system = img::wz::ui["UIWindow2.img"]["SystemBt"];

        img::node backgrnd = system["backgrnd"];
        Texture bg = backgrnd;
        dimension_ = bg.get_dimensions();
        drag_area_ = dimension_;

        sprites_.emplace_back(backgrnd);

        title_ = StrokeOutlinedText(Text::Font::A11M,
                                    Text::Font::A11M_OUTLINE,
                                    Text::Alignment::CENTER,
                                    Color::Name::WHITE,
                                    Color::Name::BLACK);
        title_.change_text(UIStrings::WindowTitle::SYSTEM_WINDOW);

        img::node close = img::wz::ui["Basic.img"]["BtClose3"];
        buttons_[Buttons::CLOSE_WINDOW] = std::make_unique<MapleButton>(
            close, Point<int16_t>(dimension_.x() - 23, 5));

        using Action = KeyAction::Id;
        struct Spec {
            Kind kind;
            Action action;
            int16_t row;
            int16_t column;
        };

        const Spec specs[] = {
            {Kind::FACE, Action::FACE1, 0, 0},
            {Kind::FACE, Action::FACE2, 0, 1},
            {Kind::FACE, Action::FACE3, 0, 2},
            {Kind::FACE, Action::FACE4, 0, 3},
            {Kind::FACE, Action::FACE5, 0, 4},
            {Kind::FACE, Action::FACE6, 0, 5},
            {Kind::FACE, Action::FACE7, 0, 6},
            {Kind::FACE, Action::FACE8, 1, 0},
            {Kind::FACE, Action::FACE9, 1, 1},
            {Kind::FACE, Action::FACE10, 1, 2},
            {Kind::FACE, Action::FACE11, 1, 3},
            {Kind::FACE, Action::FACE12, 1, 4},
            {Kind::FACE, Action::FACE13, 1, 5},
            {Kind::FACE, Action::FACE14, 1, 6},
            {Kind::FACE, Action::FACE15, 2, 0},
            {Kind::FACE, Action::FACE16, 2, 1},
            {Kind::FACE, Action::FACE17, 2, 2},
            {Kind::FACE, Action::FACE18, 2, 3},
            {Kind::FACE, Action::FACE19, 2, 4},
            {Kind::FACE, Action::FACE20, 2, 5},
            {Kind::FACE, Action::FACE21, 2, 6},
            {Kind::FACE, Action::FACE22, 3, 0},
            {Kind::TEXT, Action::UP, 3, 1},
            {Kind::TEXT, Action::DOWN, 3, 2},
            {Kind::TEXT, Action::LEFT, 3, 3},
            {Kind::TEXT, Action::RIGHT, 3, 4},
            {Kind::TEXT, Action::MAIN_MENU, 3, 5},
            {Kind::CLOSE, Action::ESCAPE, 3, 6},

            {Kind::TEXT, Action::ITEMS, 4, 0},
            {Kind::TEXT, Action::STATS, 4, 1},
            {Kind::TEXT, Action::EQUIPMENT, 4, 2},
            {Kind::TEXT, Action::SKILLS, 4, 3},
            {Kind::TEXT, Action::JUMP, 4, 4},
            {Kind::TEXT, Action::ATTACK, 4, 5},
            {Kind::TEXT, Action::PICKUP, 4, 6},

            {Kind::TEXT, Action::FRIENDS, 5, 0},
            {Kind::TEXT, Action::PARTY, 5, 1},
            {Kind::TEXT, Action::GUILD, 5, 2},
            {Kind::TEXT, Action::QUEST_LOG, 5, 3},
            {Kind::TEXT, Action::QUICK_SLOTS, 5, 4},
            {Kind::TEXT, Action::CHANGE_CHANNEL, 5, 5},
            {Kind::TEXT, Action::CHANGE_CHARACTER, 5, 6},

            {Kind::TEXT, Action::SAY, 6, 0},
            {Kind::TEXT, Action::FRIENDS_CHAT, 6, 1},
            {Kind::TEXT, Action::PARTY_CHAT, 6, 2},
            {Kind::TEXT, Action::GUILD_CHAT, 6, 3},
            {Kind::TEXT, Action::ALLIANCE_CHAT, 6, 4},
            {Kind::TEXT, Action::WHISPER, 6, 5},
            {Kind::TEXT, Action::TOGGLE_CHAT, 6, 6},

            {Kind::TEXT, Action::SUMMON_PET, 7, 0},
            {Kind::TEXT, Action::MONSTER_BOOK, 7, 1},
            {Kind::TEXT, Action::GUIDE, 7, 2},
            {Kind::TEXT, Action::WORLD_MAP, 7, 3},
            {Kind::TEXT, Action::MINI_MAP, 7, 4},
        };

        entries_.reserve(sizeof(specs) / sizeof(specs[0]));

        for (const Spec &spec: specs) {
            Entry entry;
            entry.kind = spec.kind;
            entry.cell = cell_origin(spec.row, spec.column);
            entry.row = spec.row;

            entry.mapping = QuickSlots::function_mapping(spec.action);
            entry.art = spec.kind == Kind::CLOSE
                            ? SystemButtonStyle::create_esc()
                            : SystemButtonStyle::create(entry.mapping);
            entry.icon = QuickSlots::create_icon(entry.mapping);

            entries_.push_back(std::move(entry));

            if (spec.row + 1 > total_rows_) {
                total_rows_ = spec.row + 1;
            }
        }

        slider_ = Slider(Slider::Type::DEFAULT_SILVER,
                         Range<int16_t>(kSliderPos.y(), kSliderBottom),
                         kSliderPos.x(),
                         kVisibleRows,
                         total_rows_,
                         [this](bool upwards) {
                             scroll_by(upwards ? -1 : 1);
                         });
        slider_.setenabled(total_rows_ > kVisibleRows);
    }

    UISystemButton::~UISystemButton() = default;

    void UISystemButton::draw(float inter) const {
        UIElement::draw(inter);

        title_.draw_gradient(
            position_
                + Point<int16_t>(
                    dimension_.x() / 2,
                    (kTitleBarHeight - title_.inner.height()) / 2 - 3),
            kTitleGradient,
            sizeof(kTitleGradient) / sizeof(kTitleGradient[0]));

        for (const Entry &entry: entries_) {
            if (entry.row < scroll_row_
                || entry.row >= scroll_row_ + kVisibleRows) {
                continue;
            }

            if (entry.art) {
                entry.art->draw(entry_origin(entry) + kButtonInset);
            }
        }

        slider_.draw(position_);
    }

    Cursor::State UISystemButton::send_cursor(bool clicked,
                                              Point<int16_t> cursorpos) {
        if (dragged_ || is_in_drag_range(cursorpos)) {
            Cursor::State dstate = UIDragElement::send_cursor(clicked, cursorpos);

            if (dragged_) {
                return dstate;
            }
        }

        // The slider is display-only: a press on the strip falls through to the page, so
        // only a vertical swipe scrolls the grid and the thumb just follows it.
        uint16_t buttonid = 0;
        if (button_at(cursorpos, buttonid)) {
            // Closing plays the window's close sound, so the press must not add the generic
            // button click on top of it.
            if (buttonid == Buttons::CLOSE_WINDOW) {
                if (!clicked) {
                    return Cursor::State::CAN_CLICK;
                }

                close();

                return Cursor::State::IDLE;
            }

            return UIElement::send_cursor(clicked, cursorpos);
        }

        Entry *entry = entry_at(cursorpos);

        if (!clicked) {
            if (!entry) {
                return UIElement::send_cursor(false, cursorpos);
            }

            // A swipe on a cell always scrolls the grid; only a hold picks the icon up,
            // whether or not the virtual gamepad is on screen as a drop target.
            if (entry->kind == Kind::CLOSE) {
                return entry->icon ? Cursor::State::CAN_GRAB : Cursor::State::CAN_CLICK;
            }

            return Cursor::State::CAN_GRAB;
        }

        if (!entry) {
            return UIElement::send_cursor(true, cursorpos);
        }

        if (Window::get().is_hold_press()) {
            if (!entry->icon) {
                return Cursor::State::IDLE;
            }

            Point<int16_t> offset =
                cursorpos - entry_origin(*entry) - kButtonInset;

            return grab(*entry, offset);
        }

        if (entry->kind == Kind::CLOSE) {
            close();

            return Cursor::State::CLICKING;
        }

        // The 系统 cell toggles this very window through MAIN_MENU, which already plays the
        // window's open/close sound; a generic click on top would double it.
        if (entry->mapping.action != KeyAction::Id::MAIN_MENU) {
            Sound(Sound::Name::BUTTON_CLICK).play();
        }

        UI::get().send_binding(entry->mapping);

        return Cursor::State::CLICKING;
    }

    bool UISystemButton::send_icon(const Icon &, Point<int16_t>) {
        return true;
    }

    void UISystemButton::send_key(int32_t, bool pressed, bool escape) {
        if (pressed && escape) {
            close();
        }
    }

    void UISystemButton::send_scroll(double yoffset) {
        if (slider_.isenabled()) {
            slider_.send_scroll(yoffset);
        }
    }

    UIElement::Type UISystemButton::get_type() const {
        return TYPE;
    }

    void UISystemButton::close() {
        if (is_active()) {
            Sound(Sound::Name::MENU_DOWN).play();
        }

        deactivate();
    }

    Button::State UISystemButton::button_pressed(uint16_t buttonid) {
        if (buttonid == Buttons::CLOSE_WINDOW) {
            close();
        }

        return Button::State::NORMAL;
    }

    UISystemButton::Entry *UISystemButton::entry_at(Point<int16_t> cursorpos) {
        return const_cast<Entry *>(
            static_cast<const UISystemButton *>(this)->entry_at(cursorpos));
    }

    const UISystemButton::Entry *UISystemButton::entry_at(
        Point<int16_t> cursorpos) const {
        for (const Entry &entry: entries_) {
            if (entry.row < scroll_row_
                || entry.row >= scroll_row_ + kVisibleRows) {
                continue;
            }

            const Point<int16_t> top = entry_origin(entry);
            const Rectangle<int16_t> bounds(top, top + kCellPitch);
            if (bounds.contains(cursorpos)) {
                return &entry;
            }
        }

        return nullptr;
    }

    Point<int16_t> UISystemButton::entry_origin(const Entry &entry) const {
        return position_ + entry.cell
               + Point<int16_t>(
                   0,
                   static_cast<int16_t>(-scroll_row_ * kCellPitch.y()));
    }

    void UISystemButton::scroll_by(int16_t delta) {
        const int16_t row = scroll_row_ + delta;

        if (row >= 0 && row <= total_rows_ - kVisibleRows) {
            scroll_row_ = row;
        }
    }

    Cursor::State UISystemButton::grab(Entry &entry, Point<int16_t> offset) {
        if (!entry.icon) {
            return Cursor::State::IDLE;
        }

        entry.icon->start_drag(offset);
        UI::get().drag_icon(entry.icon.get());

        return Cursor::State::GRABBING;
    }

    bool UISystemButton::is_in_drag_range(Point<int16_t> cursorpos) const {
        const Rectangle<int16_t> bounds(
            position_, position_ + dimension_);

        if (!bounds.contains(cursorpos)) {
            return false;
        }

        const Point<int16_t> relative = cursorpos - position_;

        if (slider_.isenabled()) {
            // Blank cells in a scrollable grid must act as the list itself: a swipe there
            // scrolls instead of dragging the window. Only the frame around it carries the window.
            const Rectangle<int16_t> grid(
                kGridOrigin.x(),
                kGridOrigin.x() + kGridColumns * kCellPitch.x(),
                kGridOrigin.y(),
                kGridOrigin.y() + kVisibleRows * kCellPitch.y());

            if (grid.contains(relative) || slider_.contains(relative)) {
                return false;
            }
        }

        uint16_t buttonid = 0;
        if (button_at(cursorpos, buttonid)) {
            return false;
        }

        return !entry_at(cursorpos);
    }
}  // namespace ms
