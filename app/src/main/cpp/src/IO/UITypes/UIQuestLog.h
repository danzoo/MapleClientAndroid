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
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "../../Character/QuestLog.h"
#include "../Components/Slider.h"
#include "../Components/Textfield.h"
#include "../Graphics/Animation.h"
#include "../Graphics/Text.h"
#include "../UIDragElement.h"

namespace ms {
enum class QuestDetailHeading : uint8_t {
    NONE,
    SUMMARY,
    START,
    REWARD,
    BASIC,
    PROB,
    SELECT
};

class UIQuestLog : public UIDragElement<PosQUEST> {
public:
    static constexpr Type TYPE = UIElement::Type::QUEST_LOG;
    static constexpr bool FOCUSED = false;
    static constexpr bool TOGGLED = true;

    UIQuestLog(const QuestLog &questLog);

    void draw(float inter) const override;

    void update() override;

    void toggle_active() override;

    void send_key(int32_t keycode, bool pressed, bool escape) override;

    void send_scroll(double yoffset) override;

    Cursor::State send_cursor(bool clicking, Point<int16_t> cursorpos) override;

    UIElement::Type get_type() const override;

    // Opens the detail page of a quest on the in-progress tab, used by the progress window.
    void open_quest(int32_t qid);

protected:
    Button::State button_pressed(uint16_t buttonid) override;

private:
    enum class RowIcon : uint8_t {
        NONE,
        AVAILABLE,
        IN_PROGRESS,
        COMPLETABLE,
        COMPLETED
    };

    struct Row {
        int32_t qid;
        std::string name;
        RowIcon icon;
    };

    struct DetailPiece {
        enum class Kind : uint8_t {
            HEADING,
            TEXT,
            ITEM
        };

        Kind kind = Kind::TEXT;
        QuestDetailHeading heading = QuestDetailHeading::NONE;
        int16_t y = 0;
        int16_t height = 0;
        int32_t item_id = 0;
        size_t text_index = 0;
    };

    static constexpr int16_t VISIBLE_ROWS = 12;
    static constexpr int16_t DETAIL_WIDTH = 296;

    void change_tab(uint16_t tabid);

    void rebuild();

    void change_offset(int16_t new_offset);

    void refresh_labels();

    void refresh_detail();

    void refresh_track_button(int8_t status);

    void change_detail_row(int16_t delta);

    void select_quest(int32_t qid);

    void close_detail();

    void set_detail_open(bool open);

    int32_t row_at(Point<int16_t> cursorpos) const;

    bool is_in_drag_range(Point<int16_t> cursorpos) const override;

    void close();

    enum Buttons : uint16_t {
        TAB0,
        TAB1,
        TAB2,
        CLOSE,
        SEARCH,
        ALL_LEVEL,
        MY_LOCATION,
        DETAIL_CLOSE,
        TRACK
    };

    const QuestLog &questlog_;
    uint16_t tab_;
    std::vector<Sprite> notice_sprites_;
    std::vector<Sprite> detail_sprites_;
    Textfield search_;
    Text placeholder_;
    Slider slider_;
    Slider detail_slider_;
    Texture search_area_;
    Texture complete_count_;
    Texture icon_available_;
    Texture icon_completed_;
    Animation icon_in_progress_;
    Animation icon_completable_;
    std::array<RowIcon, VISIBLE_ROWS> row_icons_{};
    Texture head_summary_;
    Texture head_start_;
    Texture head_reward_;
    Texture head_basic_;
    Texture head_prob_;
    Texture head_select_;
    Text detail_title_;
    Text detail_desc_;
    std::vector<Text> detail_texts_;
    std::vector<DetailPiece> detail_pieces_;
    std::array<Text, VISIBLE_ROWS> row_labels_;
    std::array<int16_t, VISIBLE_ROWS> row_text_y_{};
    std::vector<Row> rows_;
    Animation detail_npc_;
    int32_t detail_npc_id_ = -1;
    int32_t selected_qid_ = -1;
    bool detail_open_ = false;
    int16_t offset_ = 0;
    int16_t detail_row_ = 0;
    int16_t detail_scroll_ = 0;
    int16_t detail_max_row_ = 0;
    int16_t detail_max_scroll_ = 0;
    int16_t detail_summary_top_ = 0;
    int16_t detail_summary_height_ = 0;
    std::string query_;
    uint32_t questlog_revision_ = 0;
    uint32_t markers_revision_ = 0;
    uint32_t alarm_revision_ = 0;
    Point<int16_t> bg_dimensions_;
};
}  // namespace ms
