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

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../../Graphics/SpecialText.h"
#include "../../Graphics/Texture.h"
#include "../KeyAction.h"
#include "../Keyboard.h"

namespace ms {
    // The button look shared by the SystemButton window and every icon bound from it: the
    // SystemBt/bt orange plate, the bt_b blue plate for direction and quick-slot toggles, a face
    // texture, or lettering over the plate.
    class SystemButtonStyle {
    public:
        static std::unique_ptr<SystemButtonStyle> create(
            const Keyboard::Mapping &mapping);
        static std::unique_ptr<SystemButtonStyle> create_text(
            const std::string &label);
        static std::unique_ptr<SystemButtonStyle> create_esc();

        void draw(Point<int16_t> top, float alpha = 1.0f) const;

    private:
        struct Glyph {
            StrokeOutlinedText text;
            Point<int16_t> anchor;
        };

        bool valid_ = false;
        Texture base_;
        Texture face_;
        std::vector<Glyph> glyphs_;

        static const char *label_for(KeyAction::Id action);
        static bool is_face(KeyAction::Id action);
        static bool is_direction(KeyAction::Id action);
        static std::unique_ptr<SystemButtonStyle> create_label(
            const std::string &label,
            const char *base_name,
            bool blue);
    };
}  // namespace ms
