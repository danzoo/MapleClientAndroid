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
#include "../UIStrings.h"

namespace ms {
    namespace {
        constexpr int16_t kButtonSize = 32;
        constexpr int16_t kMultiLinePitch = 12;
        constexpr int16_t kMultiLineLift = 3;
        constexpr Point<int16_t> kLeftColumnCenter(10, 0);
        constexpr Point<int16_t> kRightColumnCenter(22, 0);

        StrokeOutlinedText make_label(bool blue) {
            StrokeOutlinedText label(Text::Font::A11M,
                                     Text::Font::A11M_OUTLINE,
                                     Text::Alignment::CENTER,
                                     Color::Name::WHITE,
                                     blue ? Color::Name::SYSTEM_DIRECTION_OUTLINE
                                          : Color::Name::SYSTEM_LABEL_OUTLINE);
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

        if (action == KeyAction::Id::ESCAPE) {
            return create_esc();
        }

        if (is_face(action)) {
            img::node system = img::wz::ui["UIWindow2.img"]["SystemBt"];
            auto style = std::make_unique<SystemButtonStyle>();
            style->valid_ = true;
            style->base_ = Texture(system["bt"]);

            if (mapping.action <= KeyAction::Id::FACE7) {
                style->face_ = Texture(system[std::to_string(mapping.action)]);
            } else {
                // Cash faces have no SystemBt art; reuse the native cash item icon.
                const int32_t itemid = 5159992 + KeyAction::face_emote(action);
                const std::string strid = "0" + std::to_string(itemid);
                img::node icon =
                    img::wz::item["Cash"]["0516.img"][strid]["info"]["icon"];
                style->face_ = Texture(icon);
                // Item icons carry an origin of (0, 32); cancel it so the face sits on
                // the button top-left instead of 32 px (one grid row) above it.
                style->face_.shift(style->face_.get_origin());
            }

            return style;
        }

        if (const char *label = label_for(action)) {
            const bool blue = is_direction(action)
                              || action == KeyAction::Id::QUICK_SLOTS;
            return create_label(label, blue ? "bt_b" : "bt", blue);
        }

        return nullptr;
    }

    std::unique_ptr<SystemButtonStyle> SystemButtonStyle::create_text(
        const std::string &label) {
        return create_label(label, "bt", false);
    }

    std::unique_ptr<SystemButtonStyle> SystemButtonStyle::create_esc() {
        img::node system = img::wz::ui["UIWindow2.img"]["SystemBt"];
        auto style = std::make_unique<SystemButtonStyle>();
        style->valid_ = true;
        style->base_ = Texture(system["ESC"]);
        return style;
    }

    std::unique_ptr<SystemButtonStyle> SystemButtonStyle::create_label(
        const std::string &label,
        const char *base_name,
        bool blue) {
        const std::vector<uint32_t> glyphs =
            string_conversion::to_utf8_vector(label);
        if (glyphs.empty()) {
            return nullptr;
        }

        auto style = std::make_unique<SystemButtonStyle>();
        img::node system = img::wz::ui["UIWindow2.img"]["SystemBt"];
        style->valid_ = true;
        style->base_ = Texture(system[base_name]);

        if (glyphs.size() > 2) {
            const size_t count = std::min<size_t>(glyphs.size(), 4);
            for (size_t i = 0; i < count; ++i) {
                Glyph glyph;
                glyph.text = make_label(blue);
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
        glyph.text = make_label(blue);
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
        return KeyAction::is_face(action);
    }

    bool SystemButtonStyle::is_direction(KeyAction::Id action) {
        return action == KeyAction::Id::UP || action == KeyAction::Id::DOWN
               || action == KeyAction::Id::LEFT || action == KeyAction::Id::RIGHT;
    }

    const char *SystemButtonStyle::label_for(KeyAction::Id action) {
        switch (action) {
            case KeyAction::Id::ITEMS:
                return UIStrings::SystemButton::ITEMS;
            case KeyAction::Id::STATS:
                return UIStrings::SystemButton::STATS;
            case KeyAction::Id::EQUIPMENT:
                return UIStrings::SystemButton::EQUIPMENT;
            case KeyAction::Id::SKILLS:
                return UIStrings::SystemButton::SKILLS;
            case KeyAction::Id::JUMP:
                return UIStrings::SystemButton::JUMP;
            case KeyAction::Id::ATTACK:
                return UIStrings::SystemButton::ATTACK;
            case KeyAction::Id::PICKUP:
                return UIStrings::SystemButton::PICKUP;
            case KeyAction::Id::MAIN_MENU:
                return UIStrings::SystemButton::MAIN_MENU;
            case KeyAction::Id::CHANGE_CHANNEL:
                return UIStrings::SystemButton::CHANGE_CHANNEL;
            case KeyAction::Id::CHANGE_CHARACTER:
                return UIStrings::SystemButton::CHANGE_CHARACTER;
            case KeyAction::Id::FRIENDS:
                return UIStrings::SystemButton::FRIENDS;
            case KeyAction::Id::PARTY:
                return UIStrings::SystemButton::PARTY;
            case KeyAction::Id::GUILD:
                return UIStrings::SystemButton::GUILD;
            case KeyAction::Id::QUEST_LOG:
                return UIStrings::SystemButton::QUEST_LOG;
            case KeyAction::Id::QUICK_SLOTS:
                return UIStrings::SystemButton::QUICK_SLOTS;
            case KeyAction::Id::UP:
                return UIStrings::Arrow::UP;
            case KeyAction::Id::DOWN:
                return UIStrings::Arrow::DOWN;
            case KeyAction::Id::LEFT:
                return UIStrings::Arrow::LEFT;
            case KeyAction::Id::RIGHT:
                return UIStrings::Arrow::RIGHT;
            case KeyAction::Id::SAY:
                return UIStrings::SystemButton::SAY;
            case KeyAction::Id::FRIENDS_CHAT:
                return UIStrings::SystemButton::FRIENDS_CHAT;
            case KeyAction::Id::PARTY_CHAT:
                return UIStrings::SystemButton::PARTY_CHAT;
            case KeyAction::Id::GUILD_CHAT:
                return UIStrings::SystemButton::GUILD_CHAT;
            case KeyAction::Id::ALLIANCE_CHAT:
                return UIStrings::SystemButton::ALLIANCE_CHAT;
            case KeyAction::Id::WHISPER:
                return UIStrings::SystemButton::WHISPER;
            case KeyAction::Id::TOGGLE_CHAT:
                return UIStrings::SystemButton::TOGGLE_CHAT;
            case KeyAction::Id::SUMMON_PET:
                return UIStrings::SystemButton::SUMMON_PET;
            case KeyAction::Id::MONSTER_BOOK:
                return UIStrings::SystemButton::MONSTER_BOOK;
            case KeyAction::Id::GUIDE:
                return UIStrings::SystemButton::GUIDE;
            case KeyAction::Id::WORLD_MAP:
                return UIStrings::SystemButton::WORLD_MAP;
            case KeyAction::Id::MINI_MAP:
                return UIStrings::SystemButton::MINI_MAP;
            default:
                return nullptr;
        }
    }
}  // namespace ms
