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

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "../Graphics/Text.h"
#include "../Graphics/Texture.h"
#include "../UIDragElement.h"

namespace ms {
// The quest progress window: tracks up to five in-progress quests, showing their fulfilled
// objectives live. Folds to its title bar, lets the reader drop quests, and opens the quest
// log at the selected quest when a row is tapped.
class UIQuestAlarm : public UIDragElement<PosQUESTALARM> {
public:
    static constexpr Type TYPE = UIElement::Type::QUEST_ALARM;
    static constexpr bool FOCUSED = false;
    static constexpr bool TOGGLED = false;

    UIQuestAlarm();

    void draw(float alpha) const override;

    void update() override;

    void update_screen(int16_t new_width, int16_t new_height) override;

    Cursor::State send_cursor(bool clicking, Point<int16_t> cursorpos) override;

    bool is_in_range(Point<int16_t> cursorpos) const override;

    UIElement::Type get_type() const override;

protected:
    Button::State button_pressed(uint16_t buttonid) override;

private:
    enum Buttons : uint16_t {
        BT_AUTO,
        BT_MIN,
        BT_MAX,
        BT_Q,
        BT_DELETE
    };

    struct Row {
        enum class Kind : uint8_t {
            TITLE,
            OBJECTIVE
        };

        Kind kind = Kind::OBJECTIVE;
        int32_t qid = 0;
        bool completable = false;
        bool done = false;
        int16_t text_x = 0;
        int16_t text_y = 0;
        Text text;
    };

    static constexpr int16_t WIDTH = 180;
    static constexpr int16_t MAX_HEADER_H = 25;
    static constexpr int16_t MIN_HEADER_H = 20;
    static constexpr int16_t ROW_H = 18;
    static constexpr int16_t BOTTOM_H = 5;
    static constexpr size_t MAX_ROWS = 5;
    static constexpr size_t MAX_OBJECTIVE_LINES = 3;
    static constexpr int16_t HEADER_TITLE_X = 22;
    static constexpr int16_t TITLE_X = 8;
    static constexpr int16_t OBJECTIVE_X = 22;
    static constexpr int16_t TITLE_MAX_W = 154;
    static constexpr int16_t OBJECTIVE_MAX_W = 150;
    static constexpr int16_t HEADER_BUTTON_SHIFT = 12;
    static constexpr int16_t DELETE_X = 164;
    static constexpr int16_t DELETE_TOP = 0;
    static constexpr int16_t EXPANDED_TEXT_LIFT = 3;
    static constexpr int16_t DRAG_SLOP = 4;
    static constexpr int16_t DEFAULT_TOP = 40;

    Point<int16_t> default_position() const;

    void refresh();

    void open_quest(int32_t qid);

    void open_quest_log();

    int32_t quest_at(Point<int16_t> cursorpos) const;

    bool is_in_drag_range(Point<int16_t> cursorpos) const override;

    Texture backgrnd_top_;
    Texture backgrnd_row_;
    Texture backgrnd_bottom_;
    Texture backgrnd_min_;
    Text title_;
    std::vector<Row> rows_;
    std::array<int32_t, MAX_ROWS> delete_qids_{};
    std::array<int16_t, MAX_ROWS> delete_rows_{};
    size_t delete_count_ = 0;
    int16_t title_y_ = 0;
    int16_t header_height_ = MAX_HEADER_H;
    bool visible_ = false;
    bool expanded_ = true;
    bool press_active_ = false;
    bool press_dragging_ = false;
    Point<int16_t> press_pos_;
    Point<int16_t> drag_offset_;
    uint32_t alarm_revision_ = 0;
    uint32_t position_revision_ = 0;
    uint32_t questlog_revision_ = 0;
    uint32_t markers_revision_ = 0;
};
}  // namespace ms
