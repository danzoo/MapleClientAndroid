#include "UIPartyHP.h"

#include <imgwz/wz.hpp>

#include <algorithm>
#include <string>

#include "../../Gameplay/Party.h"

namespace ms {
UIPartyHP::UIPartyHP() : UIDragElement<PosPARTYHP>() {
    img::node user_list = img::wz::ui["UIWindow2.img"]["UserList"];
    img::node party = user_list["Main"]["Party"];

    img::node party_hp = party["PartyHP"];
    frame_ = party_hp;

    img::node gauge = party_hp["GaugeBar"];
    gauge_frame_ = gauge["graduation"];
    gauge_bg_ = gauge["bar"];
    gauge_fill_ = gauge["gauge"];

    for (StrokeOutlinedText &star : leader_stars_) {
        star = StrokeOutlinedText(Text::Font::A12M,
                                  Text::Font::A12M_OUTLINE,
                                  Text::Alignment::LEFT,
                                  Color::Name::YELLOW,
                                  Color::Name::WHITE);
        star.change_text("★");
    }

    Text space(Text::Font::A12M,
               Text::Alignment::LEFT,
               Color::Name::BLACK,
               " ",
               0);
    name_x_ = static_cast<int16_t>(LEADER_X + leader_stars_[0].width()
                                   + space.width() + STAR_GAP);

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

    for (Text &reserve : hp_reserves_) {
        reserve = Text(Text::Font::A11M,
                       Text::Alignment::RIGHT,
                       Color::Name::DARKGREY,
                       "",
                       0);
    }

    row_ids_.fill(-1);
    hp_ratios_.fill(0.0f);
    hp_targets_.fill(0.0f);
    hp_steps_.fill(0.0f);

    gauge_x_ = static_cast<int16_t>(
        width_ - GAUGE_RIGHT_MARGIN - GAUGE_FRAME_W);

    dimension_ = Point<int16_t>(width_, ROW_HEIGHT);
}

void UIPartyHP::draw(float inter) const {
    const auto &members = Party::get().members();

    if (members.empty()) {
        return;
    }

    const size_t count = std::min(members.size(), names_.size());
    const int16_t rows_h = static_cast<int16_t>(count * ROW_HEIGHT);
    const int16_t inner_w =
        static_cast<int16_t>(width_ - FRAME_LEFT - FRAME_RIGHT);
    const int16_t inner_h =
        static_cast<int16_t>(rows_h - FRAME_TOP - FRAME_BOTTOM);

    // MapleFrame sizes the inner box from the 1px n/s edge, so it reports two pixels more
    // width than requested; ask for two less to make the frame span the full window width.
    frame_.draw(
        Point<int16_t>(
            static_cast<int16_t>(position_.x() + FRAME_LEFT + inner_w / 2),
            static_cast<int16_t>(position_.y() + FRAME_TOP + inner_h)),
        static_cast<int16_t>(inner_w - 2),
        inner_h);

    for (size_t i = 0; i < count; i++) {
        const PartyMember &member = members[i];
        const int16_t row_y = static_cast<int16_t>(i * ROW_HEIGHT);
        const Point<int16_t> row_pos = position_ + Point<int16_t>(0, row_y);

        if (Party::get().is_leader(member.id)) {
            leader_stars_[i].draw(row_pos + Point<int16_t>(LEADER_X, -3));
        }
        names_[i].draw(row_pos + Point<int16_t>(name_x_, -3));
        hp_labels_[i].draw(row_pos + Point<int16_t>(gauge_x_ - LABEL_GAP, HP_LABEL_Y));

        const Point<int16_t> gauge_pos = row_pos + Point<int16_t>(gauge_x_, 3);
        const Point<int16_t> fill_pos = gauge_pos + Point<int16_t>(3, 3);

        gauge_bg_.draw(gauge_pos);

        const int16_t fill_w =
            static_cast<int16_t>(hp_ratios_[i] * GAUGE_W + 0.5f);

        if (fill_w > 0) {
            gauge_fill_.draw(
                DrawArgument(fill_pos, Point<int16_t>(fill_w, GAUGE_H)));
        }

        gauge_frame_.draw(gauge_pos);
    }
}

void UIPartyHP::update() {
    UIElement::update();

    const auto &members = Party::get().members();
    const size_t count = std::min(members.size(), names_.size());

    for (size_t i = 0; i < names_.size(); i++) {
        if (i >= members.size()) {
            row_ids_[i] = -1;
            hp_ratios_[i] = 0.0f;
            hp_targets_[i] = 0.0f;
            hp_steps_[i] = 0.0f;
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

        const std::string reserve =
            member.maxhp > 0
                ? std::to_string(member.maxhp) + "/"
                      + std::to_string(member.maxhp)
                : "--";

        if (hp_reserves_[i].get_text() != reserve) {
            hp_reserves_[i].change_text(reserve);
        }

        const float target =
            (member.hp_known && member.maxhp > 0)
                ? std::clamp(static_cast<float>(member.hp)
                                 / static_cast<float>(member.maxhp),
                             0.0f,
                             1.0f)
                : 0.0f;

        if (row_ids_[i] != member.id) {
            row_ids_[i] = member.id;
            hp_ratios_[i] = target;
            hp_targets_[i] = target;
            hp_steps_[i] = 0.0f;
        } else if (hp_targets_[i] != target) {
            hp_targets_[i] = target;
            hp_steps_[i] =
                (target - hp_ratios_[i]) / static_cast<float>(HP_ANIM_FRAMES);
        } else if (hp_ratios_[i] != hp_targets_[i] && hp_steps_[i] != 0.0f) {
            hp_ratios_[i] += hp_steps_[i];

            if ((hp_steps_[i] > 0.0f && hp_ratios_[i] >= hp_targets_[i])
                || (hp_steps_[i] < 0.0f && hp_ratios_[i] <= hp_targets_[i])) {
                hp_ratios_[i] = hp_targets_[i];
            }
        }
    }

    int16_t max_name_w = 0;
    int16_t max_label_w = 0;

    for (size_t i = 0; i < count; i++) {
        max_name_w = std::max(max_name_w, names_[i].width());
        max_label_w = std::max(
            max_label_w,
            std::max(hp_labels_[i].width(), hp_reserves_[i].width()));
    }

    const int16_t needed = static_cast<int16_t>(
        name_x_ + max_name_w + NAME_GAP + max_label_w + LABEL_GAP
        + GAUGE_FRAME_W + GAUGE_RIGHT_MARGIN);
    width_ = std::max(MIN_WIDTH, needed);
    gauge_x_ = static_cast<int16_t>(
        width_ - GAUGE_RIGHT_MARGIN - GAUGE_FRAME_W);
    dimension_ = Point<int16_t>(
        width_, static_cast<int16_t>(ROW_HEIGHT * count));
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
