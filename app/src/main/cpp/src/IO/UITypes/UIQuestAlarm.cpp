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
#include "UIQuestAlarm.h"

#include <imgwz/wz.hpp>

#include <algorithm>
#include <cstdlib>
#include <utility>

#include "../../Character/Player.h"
#include "../../Character/QuestAlarm.h"
#include "../../Character/QuestLog.h"
#include "../../Character/QuestMarkers.h"
#include "../../Configuration.h"
#include "../../Constants.h"
#include "../../Gameplay/Stage.h"
#include "../../Graphics/GraphicsGL.h"
#include "../Components/MapleButton.h"
#include "../UI.h"
#include "../UIStrings.h"
#include "UIQuestLog.h"

namespace ms {
namespace {
void trim_to_width(Text &label, int16_t max_width) {
    std::string text = label.get_text();

    while (!text.empty() && label.width() > max_width) {
        size_t end = text.size() - 1;

        while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) {
            --end;
        }

        text.erase(end);
        label.change_text(text + "..");
    }
}

int16_t centered_text_y(const Text &label,
                        int16_t row_top,
                        int16_t row_height) {
    const Text::VerticalInk ink = label.ink_vertical();
    const int16_t ink_height = static_cast<int16_t>(ink.bottom - ink.top);

    return static_cast<int16_t>(
        row_top + (row_height - ink_height) / 2 - ink.top + 2);
}
}  // namespace

UIQuestAlarm::UIQuestAlarm() : UIDragElement<PosQUESTALARM>() {
    if (QuestAlarm::has_position()) {
        position_ = QuestAlarm::position();
    } else {
        auto &setting = Setting<PosQUESTALARM>::get();

        if (setting.is_default()) {
            position_ = default_position();
        } else {
            position_ = Constants::to_ui_space(setting.load());
        }

        QuestAlarm::adopt_position(position_);
    }

    position_revision_ = QuestAlarm::position_revision();

    img::node alarm = img::wz::ui["UIWindow2.img"]["QuestAlarm"];

    backgrnd_top_ = Texture(alarm["backgrndmax"]);
    backgrnd_row_ = Texture(alarm["backgrndcenter"]);
    backgrnd_bottom_ = Texture(alarm["backgrndbottom"]);
    backgrnd_min_ = Texture(alarm["backgrndmin"]);

    title_ = Text(Text::Font::A12B,
                  Text::Alignment::LEFT,
                  Color::Name::WHITE,
                  "");

    const Point<int16_t> header_shift(HEADER_BUTTON_SHIFT, 0);
    buttons_[Buttons::BT_AUTO] =
        std::make_unique<MapleButton>(alarm["BtAuto"], header_shift);
    buttons_[Buttons::BT_MIN] =
        std::make_unique<MapleButton>(alarm["BtMin"], header_shift);
    buttons_[Buttons::BT_MAX] =
        std::make_unique<MapleButton>(alarm["BtMax"], header_shift);
    buttons_[Buttons::BT_Q] = std::make_unique<MapleButton>(alarm["BtQ"]);

    for (size_t i = 0; i < MAX_ROWS; i++) {
        auto button = std::make_unique<MapleButton>(alarm["BtDelete"]);
        button->set_active(false);
        buttons_[Buttons::BT_DELETE + static_cast<uint16_t>(i)] =
            std::move(button);
    }

    refresh();
}

Point<int16_t> UIQuestAlarm::default_position() const {
    const int16_t view_width = Constants::Constants::get().get_ui_viewwidth();

    return Point<int16_t>(
        std::max<int16_t>(0, static_cast<int16_t>((view_width - WIDTH) / 2)),
        DEFAULT_TOP);
}

void UIQuestAlarm::refresh() {
    Player &player = Stage::get().get_player();
    QuestLog &quests = player.get_quests();

    alarm_revision_ = QuestAlarm::get_revision();
    questlog_revision_ = quests.get_revision();
    markers_revision_ = QuestMarkers::get_revision();

    rows_.clear();
    delete_count_ = 0;
    expanded_ = !QuestAlarm::minimized();
    header_height_ = expanded_ ? MAX_HEADER_H : MIN_HEADER_H;

    const std::vector<int16_t> &tracked = QuestAlarm::tracked();

    for (int16_t qid : tracked) {
        if (quests.get_status(qid) != 1) {
            continue;
        }

        const bool completable = QuestMarkers::is_completable(qid);
        const int16_t title_row_index = static_cast<int16_t>(rows_.size());

        Row title_row;
        title_row.kind = Row::Kind::TITLE;
        title_row.qid = qid;
        title_row.completable = completable;
        title_row.done = completable;
        title_row.text_x = TITLE_X;
        title_row.text = Text(
            Text::Font::A12B,
            Text::Alignment::LEFT,
            completable ? Color::Name::SUPERNOVA : Color::Name::WHITE,
            QuestMarkers::quest_name(qid));
        trim_to_width(title_row.text, TITLE_MAX_W);
        title_row.text_y = static_cast<int16_t>(
            centered_text_y(
                title_row.text,
                static_cast<int16_t>(header_height_ + title_row_index * ROW_H),
                ROW_H)
            - EXPANDED_TEXT_LIFT);
        rows_.push_back(std::move(title_row));

        if (delete_count_ < MAX_ROWS) {
            delete_qids_[delete_count_] = qid;
            delete_rows_[delete_count_] = title_row_index;
            delete_count_++;
        }

        std::vector<QuestMarkers::ProgressLine> lines =
            QuestMarkers::progress_lines(qid);

        if (completable && lines.size() < MAX_OBJECTIVE_LINES) {
            lines.insert(lines.begin(),
                         { UIStrings::Quest::HELPER_COMPLETABLE, true });
        }

        if (lines.size() > MAX_OBJECTIVE_LINES) {
            const size_t hidden = lines.size() - (MAX_OBJECTIVE_LINES - 1);
            lines.resize(MAX_OBJECTIVE_LINES - 1);
            lines.push_back(
                { UIStrings::Quest::helper_more_objectives(hidden), false });
        }

        for (const QuestMarkers::ProgressLine &line : lines) {
            const int16_t line_index = static_cast<int16_t>(rows_.size());

            Row row;
            row.kind = Row::Kind::OBJECTIVE;
            row.qid = qid;
            row.completable = completable;
            row.done = line.done;
            row.text_x = OBJECTIVE_X;
            row.text = Text(
                Text::Font::A11M,
                Text::Alignment::LEFT,
                line.done ? Color::Name::LIGHTGREEN : Color::Name::WHITE,
                line.text);
            trim_to_width(row.text, OBJECTIVE_MAX_W);
            row.text_y = static_cast<int16_t>(
                centered_text_y(
                    row.text,
                    static_cast<int16_t>(header_height_ + line_index * ROW_H),
                    ROW_H)
                - EXPANDED_TEXT_LIFT);
            rows_.push_back(std::move(row));
        }
    }

    visible_ = QuestAlarm::shown() && !rows_.empty();

    title_.change_text(
        UIStrings::Quest::helper_title(tracked.size(), QuestAlarm::MAX_TRACKED));
    title_y_ = centered_text_y(title_, 0, header_height_);

    if (!visible_ || !expanded_) {
        dimension_ = Point<int16_t>(WIDTH, MIN_HEADER_H);
        drag_area_ = Point<int16_t>(WIDTH, MIN_HEADER_H);
    } else {
        const int16_t height = static_cast<int16_t>(
            MAX_HEADER_H + rows_.size() * ROW_H + BOTTOM_H);
        dimension_ = Point<int16_t>(WIDTH, height);
        drag_area_ = Point<int16_t>(WIDTH, MAX_HEADER_H);
    }

    auto set_button = [this](uint16_t id, bool active, Button::State state) {
        if (Button *button = buttons_.at(id).get()) {
            button->set_active(active);
            button->set_state(state);
        }
    };

    set_button(Buttons::BT_AUTO,
               visible_,
               QuestAlarm::auto_track() ? Button::State::SELECTED
                                        : Button::State::NORMAL);
    set_button(Buttons::BT_MIN, visible_ && expanded_, Button::State::NORMAL);
    set_button(Buttons::BT_MAX, visible_ && !expanded_, Button::State::NORMAL);
    set_button(Buttons::BT_Q, visible_, Button::State::NORMAL);

    for (size_t i = 0; i < MAX_ROWS; i++) {
        Button *button = buttons_.at(
            static_cast<uint16_t>(Buttons::BT_DELETE + i)).get();

        if (!button) {
            continue;
        }

        const bool show = visible_ && expanded_ && i < delete_count_;
        button->set_active(show);
        button->set_state(Button::State::NORMAL);

        if (show) {
            button->set_position(Point<int16_t>(
                DELETE_X,
                static_cast<int16_t>(
                    MAX_HEADER_H + delete_rows_[i] * ROW_H + DELETE_TOP)));
        }
    }
}

void UIQuestAlarm::draw(float alpha) const {
    if (!visible_) {
        return;
    }

    if (!expanded_) {
        backgrnd_min_.draw(position_);
        title_.draw(position_ + Point<int16_t>(HEADER_TITLE_X, title_y_));
        draw_buttons(alpha);
        return;
    }

    // The row art is only a faint border over the world; a dark scrim keeps the progress
    // text readable when bright map art scrolls behind it. It starts at the faint bottom
    // 6px band of the title texture (so header and body match) and covers the bottom cap
    // too (inset at its rounded corners).
    constexpr int16_t HEADER_CLEAR_H = MAX_HEADER_H - 6;
    const int16_t body_top =
        static_cast<int16_t>(position_.y() + HEADER_CLEAR_H);
    const int16_t body_height =
        static_cast<int16_t>(MAX_HEADER_H - HEADER_CLEAR_H
                             + rows_.size() * ROW_H + BOTTOM_H);

    GraphicsGL::get().draw_rectangle(
        position_.x() + 1,
        body_top,
        WIDTH - 2,
        static_cast<int16_t>(body_height - 2),
        0.04f,
        0.05f,
        0.07f,
        0.55f);
    GraphicsGL::get().draw_rectangle(
        position_.x() + 1,
        static_cast<int16_t>(body_top + body_height - 2),
        WIDTH - 2,
        1,
        0.04f,
        0.05f,
        0.07f,
        0.55f);
    GraphicsGL::get().draw_rectangle(
        position_.x() + 2,
        static_cast<int16_t>(body_top + body_height - 1),
        WIDTH - 4,
        1,
        0.04f,
        0.05f,
        0.07f,
        0.55f);

    backgrnd_top_.draw(position_);
    title_.draw(position_
                + Point<int16_t>(
                    HEADER_TITLE_X,
                    static_cast<int16_t>(title_y_ - EXPANDED_TEXT_LIFT)));

    const Point<int16_t> row_origin =
        position_ + Point<int16_t>(0, MAX_HEADER_H);

    for (size_t i = 0; i < rows_.size(); i++) {
        backgrnd_row_.draw(
            row_origin + Point<int16_t>(0, static_cast<int16_t>(i * ROW_H)));
    }

    backgrnd_bottom_.draw(
        position_
        + Point<int16_t>(0,
                         static_cast<int16_t>(MAX_HEADER_H
                                              + rows_.size() * ROW_H)));

    for (size_t i = 0; i < rows_.size(); i++) {
        const Row &row = rows_[i];
        row.text.draw(position_ + Point<int16_t>(row.text_x, row.text_y));
    }

    draw_buttons(alpha);
}

void UIQuestAlarm::update() {
    UIElement::update();

    const uint32_t position_revision = QuestAlarm::position_revision();

    if (position_revision != position_revision_) {
        position_revision_ = position_revision;

        if (QuestAlarm::has_position()) {
            position_ = QuestAlarm::position();
            Setting<PosQUESTALARM>::get().save(
                Constants::to_view_space(position_));
        }
    }

    QuestLog &quests = Stage::get().get_player().get_quests();

    if (QuestAlarm::get_revision() != alarm_revision_
        || quests.get_revision() != questlog_revision_
        || QuestMarkers::get_revision() != markers_revision_) {
        refresh();
    }
}

void UIQuestAlarm::update_screen(int16_t, int16_t) {
    if (Setting<PosQUESTALARM>::get().is_default()) {
        position_ = default_position();
        QuestAlarm::set_position(position_);
        position_revision_ = QuestAlarm::position_revision();
    }
}

bool UIQuestAlarm::is_in_range(Point<int16_t> cursorpos) const {
    if (!visible_) {
        return false;
    }

    return Rectangle<int16_t>(position_, position_ + dimension_)
        .contains(cursorpos);
}

int32_t UIQuestAlarm::quest_at(Point<int16_t> cursorpos) const {
    if (!visible_ || !expanded_) {
        return -1;
    }

    const Point<int16_t> relative = cursorpos - position_;

    if (relative.x() < 0 || relative.x() >= WIDTH
        || relative.y() < MAX_HEADER_H) {
        return -1;
    }

    const int16_t row_index =
        static_cast<int16_t>((relative.y() - MAX_HEADER_H) / ROW_H);

    if (row_index < 0 || static_cast<size_t>(row_index) >= rows_.size()) {
        return -1;
    }

    return rows_[row_index].qid;
}

bool UIQuestAlarm::is_in_drag_range(Point<int16_t> cursorpos) const {
    return visible_ && is_in_range(cursorpos);
}

Cursor::State UIQuestAlarm::send_cursor(bool clicking,
                                        Point<int16_t> cursorpos) {
    if (!visible_) {
        press_active_ = false;
        press_dragging_ = false;
        return Cursor::State::IDLE;
    }

    if (clicking) {
        if (!press_active_) {
            press_active_ = true;
            press_dragging_ = false;
            press_pos_ = cursorpos;
            return Cursor::State::CLICKING;
        }

        if (!press_dragging_) {
            const int16_t dx = static_cast<int16_t>(cursorpos.x() - press_pos_.x());
            const int16_t dy = static_cast<int16_t>(cursorpos.y() - press_pos_.y());

            if (std::abs(dx) <= DRAG_SLOP && std::abs(dy) <= DRAG_SLOP) {
                return Cursor::State::CLICKING;
            }

            press_dragging_ = true;
            drag_offset_ = cursorpos - position_;
        }

        position_ = cursorpos - drag_offset_;
        return Cursor::State::CLICKING;
    }

    if (!press_active_) {
        return Cursor::State::IDLE;
    }

    const bool was_dragging = press_dragging_;
    press_active_ = false;
    press_dragging_ = false;

    if (was_dragging) {
        Setting<PosQUESTALARM>::get().save(
            Constants::to_view_space(position_));
        QuestAlarm::set_position(position_);
        position_revision_ = QuestAlarm::position_revision();
        return Cursor::State::IDLE;
    }

    uint16_t buttonid;

    if (button_at(press_pos_, buttonid)) {
        UIElement::send_cursor(true, press_pos_);
        return Cursor::State::IDLE;
    }

    const int32_t qid = quest_at(press_pos_);

    if (qid >= 0) {
        open_quest(qid);
    }

    return Cursor::State::IDLE;
}

UIElement::Type UIQuestAlarm::get_type() const {
    return TYPE;
}

Button::State UIQuestAlarm::button_pressed(uint16_t buttonid) {
    switch (buttonid) {
        case Buttons::BT_AUTO: {
            const bool enabled = !QuestAlarm::auto_track();
            QuestAlarm::set_auto_track(enabled);

            if (enabled) {
                QuestAlarm::sync(Stage::get().get_player());
            }

            refresh();

            return enabled ? Button::State::SELECTED : Button::State::NORMAL;
        }
        case Buttons::BT_MIN:
            QuestAlarm::set_minimized(true);
            refresh();
            return Button::State::NORMAL;
        case Buttons::BT_MAX:
            QuestAlarm::set_minimized(false);
            refresh();
            return Button::State::NORMAL;
        case Buttons::BT_Q: open_quest_log(); return Button::State::NORMAL;
        default: break;
    }

    if (buttonid >= Buttons::BT_DELETE
        && buttonid < Buttons::BT_DELETE + MAX_ROWS) {
        const size_t index = static_cast<size_t>(buttonid - Buttons::BT_DELETE);

        if (index < delete_count_) {
            const int32_t qid = delete_qids_[index];
            QuestAlarm::untrack(static_cast<int16_t>(qid));
            refresh();
        }
    }

    return Button::State::NORMAL;
}

void UIQuestAlarm::open_quest(int32_t qid) {
    QuestLog &quests = Stage::get().get_player().get_quests();
    auto questlog = UI::get().get_element<UIQuestLog>();

    if (questlog) {
        if (!questlog->get().is_active()) {
            UI::get().emplace<UIQuestLog>(quests);
        }
    } else {
        UI::get().emplace<UIQuestLog>(quests);
        questlog = UI::get().get_element<UIQuestLog>();
    }

    if (questlog) {
        questlog->get().open_quest(qid);
    }
}

void UIQuestAlarm::open_quest_log() {
    QuestLog &quests = Stage::get().get_player().get_quests();
    auto questlog = UI::get().get_element<UIQuestLog>();

    if (questlog) {
        if (!questlog->get().is_active()) {
            UI::get().emplace<UIQuestLog>(quests);
        }
    } else {
        UI::get().emplace<UIQuestLog>(quests);
    }
}
}  // namespace ms
