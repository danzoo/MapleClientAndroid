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
#include <list>

#include "../../Character/Look/CharLook.h"
#include "../Components/Charset.h"
#include "../Components/NameTag.h"
#include "../UIElement.h"

namespace ms {
// The character selection screen
class UICharSelect : public UIElement {
public:
    static constexpr Type TYPE = UIElement::Type::CHAR_SELECT;
    static constexpr bool FOCUSED = false;
    static constexpr bool TOGGLED = false;

    UICharSelect(std::vector<CharEntry> characters,
                 int8_t characters_count,
                 int32_t slots,
                 int8_t require_pic);

    void draw(float inter) const override;

    void update() override;

    void doubleclick(Point<int16_t> cursorpos) override;

    Cursor::State send_cursor(bool clicked, Point<int16_t> cursorpos) override;

    void send_key(int32_t keycode, bool pressed, bool escape) override;

    UIElement::Type get_type() const override;

    void add_character(CharEntry &&character);

    void post_add_character();

    void remove_character(int32_t id);

    const CharEntry &get_character(int32_t id);

    bool update_character(int32_t id, const StatsEntry &stats);

protected:
    Button::State button_pressed(uint16_t buttonid) override;

private:
    bool is_fading_out(int32_t id) const;

    void erase_character(size_t index);

    void update_buttons();

    void update_selected_character();

    void select_last_slot();

    std::string get_slot_text();

    std::string pad_number_with_leading_zero(uint8_t value) const;

    Point<int16_t> get_character_slot_pos(size_t index,
                                          uint16_t x_adj,
                                          uint16_t y_adj) const;

    Point<int16_t> get_infolabel_pos(size_t index) const;

    std::string get_infolabel(size_t index, StatsEntry character_stats) const;

    void request_pic(int32_t id);

    void check_pic(const std::string &entered_pic, int32_t id) const;

    void enter_character(int32_t id);

    void activate_button(uint16_t buttonid);

    void restore_button_states();

    void cancel_pending_press();

    static constexpr uint8_t PAGESIZE_ = 8;
    // Sits in selected_character_ when no slot is chosen, which is where deleting the chosen
    // character leaves the screen: the remaining characters stay unselected until one is tapped.
    static constexpr uint8_t NO_SELECTION_ = 0xFF;

    enum Buttons : uint16_t {
        CHARACTER_SELECT,
        CHARACTER_NEW,
        CHARACTER_DELETE,
        PAGE_LEFT,
        PAGE_RIGHT,
        BACK,
        CHARACTER_SLOT0
    };

    std::vector<CharEntry> characters_;
    // Opacity of each character in its slot. A newly created character starts at zero and rises;
    // a deleted one is kept in the list, falling to zero, until it can be erased.
    std::vector<float> char_fade_;
    std::vector<int32_t> fade_out_ids_;
    int8_t characters_count_;
    int32_t slots_;
    int8_t require_pic_;
    Text version_;
    Point<int16_t> page_pos_;
    Point<int16_t> world_pos_;
    Point<int16_t> charinfo_pos_;
    uint8_t selected_character_;
    uint8_t selected_page;
    uint8_t page_count_;
    Texture tab_;
    uint8_t tab_index_;
    bool tab_active_;
    bool tab_move_;
    std::array<Point<int16_t>, 3> tab_pos_;
    int16_t tab_move_pos_;
    std::map<uint8_t, uint16_t> tab_map_;
    Point<int16_t> world_dimensions_;
    std::vector<Sprite> world_sprites_;
    Texture charinfo_;
    Texture charslot_;
    Texture pagebase_;
    Charset pagenumber_;
    img::node pagenumber_pos_;
    Texture sign_post_;
    img::node nametag_;
    Charset level_set_;
    OutlinedText name_label_;
    std::vector<CharLook> char_looks_;
    std::vector<NameTag> nametags_;
    Animation empty_slot_effect_;
    Texture empty_slot_;
    std::array<Animation, 2> selected_slot_effect_;
    OutlinedText chat_slot_label_;
    int16_t timestamp_;
    // Pixels the slot label has slid. It moves a hundred and twenty five pixels a second, which at
    // this timestep is more than a whole pixel an update, so the height is kept as a fraction and
    // squared up only when it is drawn.
    double charslot_y_;
    bool show_timestamp_;
    static constexpr uint16_t NO_PENDING_BUTTON_ = 0xFFFF;
    // Button wearing its pressed art while waiting out the press hold. Touch fires a button on
    // the press edge, so without this held frame the click has no visible answer.
    uint16_t pending_button_ = NO_PENDING_BUTTON_;
    uint16_t press_ms_ = 0;
    int32_t pending_char_id_ = 0;

    enum InfoLabel : uint8_t { JOB, STR, DEX, INT, LUK, NUM_LABELS };

    std::array<OutlinedText, UICharSelect::InfoLabel::NUM_LABELS> info_labels_;
};
}  // namespace ms