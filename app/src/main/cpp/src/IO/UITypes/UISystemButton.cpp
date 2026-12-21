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
#include "../Components/SystemButtonStyle.h"
#include "../QuickSlots.h"
#include "../UI.h"
#include "../Window.h"

namespace ms {
    namespace {
        constexpr int16_t kColumns = 7;
        constexpr int16_t kButtonSize = 32;
        constexpr int16_t kCellSize = 35;
        constexpr Point<int16_t> kGridOrigin(11, 24);
        constexpr Point<int16_t> kCellPitch(36, 35);
        constexpr Point<int16_t> kButtonInset(
            (kCellSize - kButtonSize) / 2,
            (kCellSize - kButtonSize) / 2);

        Point<int16_t> cell_origin(int16_t index) {
            return kGridOrigin
                   + Point<int16_t>(kCellPitch.x() * (index % kColumns),
                                    kCellPitch.y() * (index / kColumns));
        }
    }  // namespace

    UISystemButton::UISystemButton() : UIDragElement<PosSYSTEMBUTTON>() {
        img::node system = img::wz::ui["UIWindow2.img"]["SystemBt"];

        img::node backgrnd = system["backgrnd"];
        Texture bg = backgrnd;
        dimension_ = bg.get_dimensions();
        drag_area_ = dimension_;

        sprites_.emplace_back(backgrnd);

        using Action = KeyAction::Id;
        struct Spec {
            Kind kind;
            Action action;
            const char *label;
        };

        const Spec specs[] = {
            { Kind::FACE, Action::FACE1, nullptr },
            { Kind::FACE, Action::FACE2, nullptr },
            { Kind::FACE, Action::FACE3, nullptr },
            { Kind::FACE, Action::FACE4, nullptr },
            { Kind::FACE, Action::FACE5, nullptr },
            { Kind::FACE, Action::FACE6, nullptr },
            { Kind::FACE, Action::FACE7, nullptr },
            { Kind::TEXT, Action::ITEMS, nullptr },
            { Kind::TEXT, Action::STATS, nullptr },
            { Kind::TEXT, Action::EQUIPMENT, nullptr },
            { Kind::TEXT, Action::SKILLS, nullptr },
            { Kind::TEXT, Action::JUMP, nullptr },
            { Kind::TEXT, Action::ATTACK, nullptr },
            { Kind::TEXT, Action::PICKUP, nullptr },
            { Kind::TEXT, Action::MAIN_MENU, nullptr },
            { Kind::CLOSE, Action::NONE, "X" },
        };

        entries_.reserve(sizeof(specs) / sizeof(specs[0]));

        int16_t index = 0;
        for (const Spec &spec: specs) {
            Entry entry;
            entry.kind = spec.kind;
            entry.cell = cell_origin(index++);

            if (spec.action == Action::NONE) {
                entry.art = SystemButtonStyle::create_text(spec.label);
            }
            else {
                entry.mapping = QuickSlots::function_mapping(spec.action);
                entry.art = SystemButtonStyle::create(entry.mapping);
                entry.icon = QuickSlots::create_icon(entry.mapping);
            }

            entries_.push_back(std::move(entry));
        }
    }

    UISystemButton::~UISystemButton() = default;

    void UISystemButton::draw(float inter) const {
        UIElement::draw(inter);

        for (const Entry &entry: entries_) {
            if (entry.art) {
                entry.art->draw(position_ + entry.cell + kButtonInset);
            }
        }
    }

    Cursor::State UISystemButton::send_cursor(bool clicked,
                                              Point<int16_t> cursorpos) {
        if (dragged_ || is_in_drag_range(cursorpos)) {
            Cursor::State dstate = UIDragElement::send_cursor(clicked, cursorpos);

            if (dragged_) {
                return dstate;
            }
        }

        Entry *entry = entry_at(cursorpos);

        if (!clicked) {
            if (!entry) {
                return UIElement::send_cursor(false, cursorpos);
            }

            return entry->kind == Kind::CLOSE ? Cursor::State::CAN_CLICK
                                              : Cursor::State::CAN_DRAG;
        }

        if (!entry) {
            return UIElement::send_cursor(true, cursorpos);
        }

        if (entry->kind == Kind::CLOSE) {
            if (!Window::get().is_hold_press()) {
                Sound(Sound::Name::BUTTON_CLICK).play();
                close();
            }

            return Cursor::State::CLICKING;
        }

        if (Window::get().is_hold_press()) {
            Point<int16_t> offset = cursorpos - position_ - entry->cell
                                    - kButtonInset;

            return grab(*entry, offset);
        }

        Sound(Sound::Name::BUTTON_CLICK).play();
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

    UIElement::Type UISystemButton::get_type() const {
        return TYPE;
    }

    void UISystemButton::close() {
        deactivate();
    }

    UISystemButton::Entry *UISystemButton::entry_at(Point<int16_t> cursorpos) {
        return const_cast<Entry *>(
            static_cast<const UISystemButton *>(this)->entry_at(cursorpos));
    }

    const UISystemButton::Entry *UISystemButton::entry_at(
        Point<int16_t> cursorpos) const {
        for (const Entry &entry: entries_) {
            const Point<int16_t> top = position_ + entry.cell;
            const Rectangle<int16_t> bounds(top, top + kCellPitch);
            if (bounds.contains(cursorpos)) {
                return &entry;
            }
        }

        return nullptr;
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

        return bounds.contains(cursorpos) && !entry_at(cursorpos);
    }
}  // namespace ms
