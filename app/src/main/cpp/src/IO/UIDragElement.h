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

#include "../Configuration.h"
#include "../Constants.h"
#include "UI.h"
#include "UIElement.h"

namespace ms {
template<typename T>
// Base class for UI Windows which can be moved with the mouse cursor.
class UIDragElement : public UIElement {
public:
    bool in_drag_range(Point<int16_t> cursorpos) const override {
        return is_in_drag_range(cursorpos);
    }

    void center_on_screen() override {
        position_ = Point<int16_t>(
            (Constants::Constants::get().get_ui_viewwidth() - dimension_.x()) / 2,
            (Constants::Constants::get().get_ui_viewheight() - dimension_.y()) / 2);

        // Write it down as the place the window was last left. A warp rebuilds the whole interface
        // from these settings, and reopening a window later in the session must not walk it back
        // to wherever it had been dragged in the previous session.
        Setting<T>::get().save(Constants::to_view_space(position_));
    }

    Cursor::State send_cursor(bool clicked, Point<int16_t> cursorpos) override {
        if (clicked) {
            if (dragged_) {
                position_ = cursorpos - cursor_offset_;

                return Cursor::State::CLICKING;
            }
            if (is_in_drag_range(cursorpos)) {
                cursor_offset_ = cursorpos - position_;
                dragged_ = true;
                // A preview says what stands under the cursor in this window. The moment the window
                // itself is being carried, the cell it described is no longer there, so the picture
                // goes with the first motion rather than outliving the drag.
                UI::get().clear_tooltip();

                return UIElement::send_cursor(clicked, cursorpos);
            }
        } else {
            if (dragged_) {
                dragged_ = false;

                Setting<T>::get().save(Constants::to_view_space(position_));
            }
        }

        return UIElement::send_cursor(clicked, cursorpos);
    }

protected:
    UIDragElement() : UIDragElement(Point<int16_t>(0, 0)) {}

    UIDragElement(Point<int16_t> d) : drag_area_(d) {
        // Where a window was left is remembered against the view, which is not the screen the
        // interface is laid out on.
        position_ = Constants::to_ui_space(Setting<T>::get().load());
    }

    bool dragged_ = false;
    Point<int16_t> drag_area_;
    Point<int16_t> cursor_offset_;

private:
    virtual bool is_in_drag_range(Point<int16_t> cursorpos) const {
        auto bounds = Rectangle<int16_t>(position_, position_ + drag_area_);

        return bounds.contains(cursorpos);
    }
};
}  // namespace ms