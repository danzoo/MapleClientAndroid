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
#include "SystemButtonStyle.h"

#include <imgwz/wz.hpp>
#include <algorithm>
#include <utility>

#include "../../Util/StringHandling.h"

namespace ms {
    namespace {
        constexpr int16_t kButtonSize = 32;
        constexpr int16_t kMultiLinePitch = 12;
        constexpr int16_t kMultiLineLift = 3;
        constexpr Point<int16_t> kLeftColumnCenter(10, 0);
        constexpr Point<int16_t> kRightColumnCenter(22, 0);

        StrokeOutlinedText make_label() {
            StrokeOutlinedText label(Text::Font::A11M,
                                     Text::Font::A11M_OUTLINE,
                                     Text::Alignment::CENTER,
                                     Color::Name::WHITE,
                                     Color::Name::SYSTEM_LABEL_OUTLINE);
            return label;
        }
    }  // namespace

    std::unique_ptr<SystemButtonStyle> SystemButtonStyle::create(
        const Keyboard::Mapping &mapping) {
        if (mapping.type != KeyType::Id::MENU
            && mapping.type != KeyType::Id::ACTION
            && mapping.type != KeyType::Id::FACE) {
            return nullptr;
        }

        const auto action = KeyAction::get_action_by_id(mapping.action);

        if (is_face(action)) {
            auto style = std::make_unique<SystemButtonStyle>();
            img::node system = img::wz::ui["UIWindow2.img"]["SystemBt"];
            style->valid_ = true;
            style->base_ = Texture(system["bt"]);
            style->face_ = Texture(system[std::to_string(mapping.action)]);
            return style;
        }

        if (const char *label = label_for(action)) {
            return create_text(label);
        }

        return nullptr;
    }

    std::unique_ptr<SystemButtonStyle> SystemButtonStyle::create_text(
        const std::string &label) {
        const std::vector<uint32_t> glyphs =
            string_conversion::to_utf8_vector(label);
        if (glyphs.empty()) {
            return nullptr;
        }

        auto style = std::make_unique<SystemButtonStyle>();
        img::node system = img::wz::ui["UIWindow2.img"]["SystemBt"];
        style->valid_ = true;
        style->base_ = Texture(system["bt"]);

        if (glyphs.size() > 2) {
            const size_t count = std::min<size_t>(glyphs.size(), 4);
            for (size_t i = 0; i < count; ++i) {
                Glyph glyph;
                glyph.text = make_label();
                glyph.text.change_text(
                    string_conversion::to_utf8_string(glyphs[i]));
                style->glyphs_.push_back(std::move(glyph));
            }

            const int16_t line_height = style->glyphs_[0].text.inner.height();
            const int16_t top = static_cast<int16_t>(
                (kButtonSize - line_height * 2) / 2 - kMultiLineLift
                + (line_height - kMultiLinePitch) / 2);
            const int16_t bottom =
                static_cast<int16_t>(top + kMultiLinePitch);
            const int16_t xs[4] = {
                kLeftColumnCenter.x(),
                kRightColumnCenter.x(),
                kLeftColumnCenter.x(),
                kRightColumnCenter.x()
            };
            const int16_t ys[4] = { top, top, bottom, bottom };
            for (size_t i = 0; i < count; ++i) {
                style->glyphs_[i].anchor = Point<int16_t>(xs[i], ys[i]);
            }

            return style;
        }

        Glyph glyph;
        glyph.text = make_label();
        glyph.text.change_text(label);
        const int16_t height = glyph.text.inner.height();
        glyph.anchor = Point<int16_t>(
            static_cast<int16_t>(kButtonSize / 2),
            static_cast<int16_t>((kButtonSize - height) / 2));
        style->glyphs_.push_back(std::move(glyph));

        return style;
    }

    void SystemButtonStyle::draw(Point<int16_t> top, float alpha) const {
        if (!valid_ || alpha <= 0.0f) {
            return;
        }

        base_.draw(DrawArgument(top, alpha));

        if (face_.is_valid()) {
            face_.draw(DrawArgument(top, alpha));
            return;
        }

        for (const Glyph &glyph: glyphs_) {
            glyph.text.draw(top + glyph.anchor, alpha);
        }
    }

    bool SystemButtonStyle::is_face(KeyAction::Id action) {
        return action >= KeyAction::Id::FACE1
               && action <= KeyAction::Id::FACE7;
    }

    const char *SystemButtonStyle::label_for(KeyAction::Id action) {
        switch (action) {
            case KeyAction::Id::ITEMS:
                return "道具";
            case KeyAction::Id::STATS:
                return "能力值";
            case KeyAction::Id::EQUIPMENT:
                return "装备";
            case KeyAction::Id::SKILLS:
                return "技能";
            case KeyAction::Id::JUMP:
                return "跳跃";
            case KeyAction::Id::ATTACK:
                return "攻击";
            case KeyAction::Id::PICKUP:
                return "捡取";
            case KeyAction::Id::MAIN_MENU:
                return "系统";
            default:
                return nullptr;
        }
    }
}  // namespace ms
