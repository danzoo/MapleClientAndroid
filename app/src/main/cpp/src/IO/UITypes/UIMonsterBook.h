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
#include <chrono>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "../../Character/MonsterBook.h"
#include "../../Graphics/Animation.h"
#include "../../Graphics/Text.h"
#include "../../Graphics/Texture.h"
#include "../Components/Slider.h"
#include "../Components/Textfield.h"
#include "../UIDragElement.h"

namespace ms {
// The monster book window: a card grid grouped by tier on the left page and the selected
// card's basic info / episode / drops / habitat on the right page.
class UIMonsterBook : public UIDragElement<PosMONSTERBOOK> {
public:
    static constexpr Type TYPE = UIElement::Type::MONSTER_BOOK;
    static constexpr bool FOCUSED = false;
    static constexpr bool TOGGLED = true;

    UIMonsterBook();

    void draw(float inter) const override;

    void update() override;

    void toggle_active() override;

    Cursor::State send_cursor(bool clicked, Point<int16_t> cursorpos) override;

    void send_scroll(double yoffset) override;

    void send_key(int32_t keycode, bool pressed, bool escape) override;

    bool is_in_range(Point<int16_t> cursorpos) const override;

    UIElement::Type get_type() const override;

    // Applies a drop list answered by the server. Ignored unless it answers the request in flight.
    void receive_drops(int32_t mob_id, std::vector<int32_t> item_ids);

protected:
    Button::State button_pressed(uint16_t buttonid) override;

private:
    enum Buttons : uint16_t {
        BT_CLOSE,
        BT_SEARCH,
        BT_PREV,
        BT_NEXT
    };

    struct CardInfo {
        int32_t item_id = 0;
        int32_t mob_id = 0;
        int16_t index = 0;
        int8_t tier = 0;
        std::string mob_name;
        img::node icon;
    };

    struct DropCell {
        int32_t item_id = 0;
        int16_t col = 0;
        int16_t row = 0;
        Text name;
    };

    const MonsterBook &book() const;

    void build_catalog();

    static std::string lookup_mob_name(int32_t mob_id);
    static std::string map_name(int32_t map_id);
    static std::string clean_text(std::string text);
    static std::string trim_text(const std::string &text, int16_t max_width, Text::Font font = Text::Font::A11M);

    const std::vector<int> &current_list() const;
    int16_t page_count() const;
    int catalog_at_slot(int slot) const;
    int catalog_for_card_index(int16_t card_index) const;
    int card_slot_at(Point<int16_t> cursorpos) const;
    bool card_owned(int catalog_index) const;
    int8_t card_level(int catalog_index) const;
    const Texture &card_texture(int catalog_index) const;
    int32_t drop_item_at(Point<int16_t> cursorpos) const;

    void apply_search();
    void set_tier(int tier);
    void set_info_mode(bool enabled);
    void select_card(int catalog_index);
    void reload_selection();
    void refresh_detail();
    void refresh_info_page();
    void update_buttons();
    void request_drops(int32_t mob_id);
    void reset_drops_state();

    void change_detail_row(int16_t new_row);
    void load_mob_detail(int32_t mob_id, int8_t level);
    bool right_tab_locked(int tab) const;

    void close();

    bool info_tab_at(Point<int16_t> cursorpos) const;
    int left_tab_at(Point<int16_t> cursorpos) const;
    int right_tab_at(Point<int16_t> cursorpos) const;
    bool in_search_field(Point<int16_t> cursorpos) const;
    bool in_grid_area(Point<int16_t> cursorpos) const;
    bool in_right_area(Point<int16_t> cursorpos) const;
    bool is_in_drag_range(Point<int16_t> cursorpos) const override;

    Point<int16_t> card_frame_origin(int slot) const;
    Point<int16_t> card_hole_origin(int slot) const;
    Rectangle<int16_t> right_tab_rect(int tab) const;
    static int16_t left_tab_y(int tier);

    void draw_left_page(float alpha) const;
    void draw_grid(float alpha) const;
    void draw_info_page(float alpha) const;
    void draw_right_page(float alpha) const;
    void draw_right_tabs(float alpha) const;
    void draw_basic_info(float alpha) const;
    void draw_episode(float alpha) const;
    void draw_dropping(float alpha) const;
    void draw_found_in(float alpha) const;
    void draw_at(const Texture &tex, Point<int16_t> top_left, float alpha = 1.0f) const;

    std::vector<CardInfo> catalog_;
    std::array<std::vector<int>, 9> tier_lists_;
    std::unordered_map<int16_t, int> catalog_by_card_;
    std::vector<int> search_results_;
    mutable std::unordered_map<int, Texture> card_textures_;

    int16_t basic_total_ = 0;
    int16_t special_total_ = 0;

    int tier_ = 0;
    int page_ = 0;
    int selected_ = -1;
    int right_tab_ = 0;
    bool info_mode_ = false;
    std::string query_;

    int16_t detail_row_ = 0;
    int16_t detail_total_rows_ = 0;
    int16_t detail_visible_rows_ = 0;
    int16_t detail_step_px_ = 16;
    bool detail_locked_ = false;

    int32_t mob_id_ = 0;
    int32_t mob_level_ = 0;
    int32_t mob_hp_ = 0;
    int32_t mob_mp_ = 0;
    int32_t mob_exp_ = 0;
    bool mob_available_ = false;
    Animation mob_anim_;

    uint32_t last_revision_ = 0;

    Texture card_slot_;
    Texture info_page_;
    Texture select_tex_;
    Texture full_mark_;
    Texture info_tab_normal_;
    Texture info_tab_selected_;
    std::array<Texture, 9> left_tab_normal_;
    std::array<Texture, 9> left_tab_selected_;
    std::array<Texture, 4> right_tab_normal_;
    std::array<Texture, 4> right_tab_selected_;
    std::array<Texture, 4> right_tab_disabled_;
    std::array<Texture, 8> book_icons_;

    Textfield search_;
    Text placeholder_;
    Slider detail_slider_;

    Text name_text_;
    Text progress_text_;
    Text episode_text_;
    Text detail_hint_;
    Text grid_hint_;
    Text page_text_;
    Text mob_missing_;
    Text info_lvl_;
    Text info_total_;
    Text info_special_;
    Text info_basic_;
    Text info_cover_;
    std::vector<Text> basic_texts_;
    std::vector<Point<int16_t>> basic_positions_;
    std::vector<DropCell> drop_cells_;
    std::vector<Text> map_rows_;

    // Drop list state: the Dropping page asks the server for the selected mob's live drop table.
    // -1 means none: loaded holds the mob whose ids sit in drop_ids_, loading/failed record the
    // request state so a late answer can be matched to the card on screen.
    std::vector<int32_t> drop_ids_;
    int32_t drops_loaded_mob_ = -1;
    int32_t drops_loading_mob_ = -1;
    int32_t drops_failed_mob_ = -1;
    std::chrono::steady_clock::time_point drops_request_time_;
};
}  // namespace ms
