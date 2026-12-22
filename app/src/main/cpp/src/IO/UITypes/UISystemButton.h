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

#include <memory>
#include <vector>

#include "../../Graphics/SpecialText.h"
#include "../Components/Icon.h"
#include "../Components/Slider.h"
#include "../UIDragElement.h"

namespace ms {
    class SystemButtonStyle;

    // The system-button palette built on UIWindow2.img/SystemBt: seven expression buttons
    // followed by the window/action buttons. A tap runs the button's binding, while a hold or
    // drag hands an icon carrying that same binding to the quick-slot bar; the button itself
    // stays in the grid afterwards.
    class UISystemButton : public UIDragElement<PosSYSTEMBUTTON> {
    public:
        static constexpr Type TYPE = UIElement::Type::SYSTEM_BUTTON;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        UISystemButton();

        ~UISystemButton() override;

        void draw(float inter) const override;

        Cursor::State send_cursor(bool clicked, Point<int16_t> cursorpos) override;

        bool send_icon(const Icon &icon, Point<int16_t> cursorpos) override;

        void send_key(int32_t keycode, bool pressed, bool escape) override;

        void send_scroll(double yoffset) override;

        UIElement::Type get_type() const override;

        void close();

    protected:
        Button::State button_pressed(uint16_t buttonid) override;

    private:
        enum Buttons : uint16_t { CLOSE_WINDOW };

        enum class Kind : uint8_t { FACE, TEXT, CLOSE };

        struct Entry {
            Kind kind = Kind::TEXT;
            Keyboard::Mapping mapping;
            Point<int16_t> cell;
            int16_t row = 0;
            std::unique_ptr<SystemButtonStyle> art;
            std::unique_ptr<Icon> icon;
        };

        Entry *entry_at(Point<int16_t> cursorpos);
        const Entry *entry_at(Point<int16_t> cursorpos) const;

        Point<int16_t> entry_origin(const Entry &entry) const;

        void scroll_by(int16_t delta);

        Cursor::State grab(Entry &entry, Point<int16_t> offset);

        bool is_in_drag_range(Point<int16_t> cursorpos) const override;

        std::vector<Entry> entries_;
        StrokeOutlinedText title_;
        Slider slider_;
        int16_t scroll_row_ = 0;
        int16_t total_rows_ = 0;
    };
}  // namespace ms
