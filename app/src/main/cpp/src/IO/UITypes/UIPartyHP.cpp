#include "UIPartyHP.h"

#include <imgwz/wz.hpp>

#include <algorithm>
#include <string>

#include "../../Gameplay/Party.h"

namespace ms {
UIPartyHP::UIPartyHP() : UIDragElement<PosPARTYHP>() {
    img::node user_list = img::wz::ui["UIWindow2.img"]["UserList"];
    img::node party = user_list["Main"]["Party"];

    title_ = party["title"];
    row_bg_ = user_list["Sheet2"]["1"];
    leader_icon_ = party["icon0"]["0"];

    img::node gauge = party["PartyHP"]["GaugeBar"];
    gauge_frame_ = gauge["graduation"];
    gauge_bg_ = gauge["bar"];
    gauge_fill_ = gauge["gauge"];

    for (Text &name : names_) {
        name = Text(Text::Font::A12M,
                    Text::Alignment::LEFT,
                    Color::Name::BLACK,
                    "",
                    0);
    }

    for (Text &label : hp_labels_) {
        label = Text(Text::Font::A11M,
                     Text::Alignment::RIGHT,
                     Color::Name::DARKGREY,
                     "",
                     0);
    }

    dimension_ = Point<int16_t>(WIDTH, TITLE_HEIGHT);
}

void UIPartyHP::draw(float inter) const {
    const auto &members = Party::get().members();

    if (members.empty()) {
        return;
    }

    title_.draw(position_ + Point<int16_t>(-10, -60));

    for (size_t i = 0; i < members.size() && i < names_.size(); i++) {
        const PartyMember &member = members[i];
        const int16_t row_y =
            static_cast<int16_t>(TITLE_HEIGHT + i * ROW_HEIGHT);
        const Point<int16_t> row_pos = position_ + Point<int16_t>(0, row_y);

        row_bg_.draw(row_pos);

        if (Party::get().is_leader(member.id)) {
            leader_icon_.draw(row_pos + Point<int16_t>(1, 2));
        }

        names_[i].draw(row_pos + Point<int16_t>(17, -3));
        hp_labels_[i].draw(row_pos + Point<int16_t>(GAUGE_X - 4, -3));

        const Point<int16_t> gauge_pos = row_pos + Point<int16_t>(GAUGE_X, 3);
        const Point<int16_t> fill_pos = gauge_pos + Point<int16_t>(3, 3);

        gauge_bg_.draw(gauge_pos);

        if (member.hp_known && member.maxhp > 0) {
            const float ratio = std::clamp(
                static_cast<float>(member.hp)
                    / static_cast<float>(member.maxhp),
                0.0f,
                1.0f);
            const int16_t fill_w =
                static_cast<int16_t>(ratio * GAUGE_W + 0.5f);

            if (fill_w > 0) {
                gauge_fill_.draw(
                    DrawArgument(fill_pos, Point<int16_t>(fill_w, GAUGE_H)));
            }
        }

        gauge_frame_.draw(gauge_pos);
    }
}

void UIPartyHP::update() {
    UIElement::update();

    const auto &members = Party::get().members();

    dimension_ = Point<int16_t>(
        WIDTH,
        static_cast<int16_t>(TITLE_HEIGHT
                             + ROW_HEIGHT * static_cast<int16_t>(members.size())));

    for (size_t i = 0; i < names_.size(); i++) {
        if (i >= members.size()) {
            continue;
        }

        const PartyMember &member = members[i];
        const Color::Name name_color =
            member.online ? Color::Name::BLACK : Color::Name::GRAY;

        if (names_[i].get_text() != member.name) {
            names_[i].change_text(member.name);
        }
        if (names_[i].color() != name_color) {
            names_[i].change_color(name_color);
        }

        std::string label;

        if (member.hp_known && member.maxhp > 0) {
            label = std::to_string(std::max(member.hp, 0)) + "/"
                    + std::to_string(member.maxhp);
        } else {
            label = "--";
        }

        const Color::Name hp_color =
            member.online ? Color::Name::DARKGREY : Color::Name::GRAY;

        if (hp_labels_[i].get_text() != label) {
            hp_labels_[i].change_text(label);
        }
        if (hp_labels_[i].color() != hp_color) {
            hp_labels_[i].change_color(hp_color);
        }
    }
}

bool UIPartyHP::is_in_range(Point<int16_t> cursorpos) const {
    if (!Party::get().in_party()) {
        return false;
    }

    return Rectangle<int16_t>(position_, position_ + dimension_)
        .contains(cursorpos);
}

bool UIPartyHP::is_in_drag_range(Point<int16_t> cursorpos) const {
    return is_in_range(cursorpos);
}

UIElement::Type UIPartyHP::get_type() const {
    return TYPE;
}
}  // namespace ms
