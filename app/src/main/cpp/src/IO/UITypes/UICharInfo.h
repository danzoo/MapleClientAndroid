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
#include <optional>
#include <string>
#include <vector>

#include "../../Character/Char.h"
#include "../../Graphics/Text.h"
#include "../../Template/BoolPair.h"
#include "../../Template/EnumMap.h"
#include "../Components/Icon.h"
#include "../Components/Slider.h"
#include "../UIDragElement.h"

namespace ms {
class UICharInfo : public UIDragElement<PosCHARINFO> {
public:
    static constexpr Type TYPE = UIElement::Type::CHAR_INFO;
    static constexpr bool FOCUSED = false;
    static constexpr bool TOGGLED = true;

    UICharInfo(int32_t cid);

    void draw(float inter) const override;
    void update() override;

    Button::State button_pressed(uint16_t buttonid) override;

    Cursor::State send_cursor(bool clicked, Point<int16_t> cursorpos) override;

    bool send_icon(const Icon &icon, Point<int16_t> cursorpos) override;

    void send_scroll(double yoffset) override;

    bool is_in_range(Point<int16_t> cursorpos) const override;
    void send_key(int32_t keycode, bool pressed, bool escape) override;

    UIElement::Type get_type() const override;

    bool is_for(int32_t cid) const;
    void open_pet_exception();

    void update_stats(int32_t character_id,
                      int16_t job_id,
                      uint8_t level,
                      int16_t fame,
                      const std::string &guild,
                      const std::string &alliance);

private:
    void show_bottom_window(uint16_t buttonid);
    void show_right_window(uint16_t buttonid);
    void load_equips();
    void clear_item_tooltip();
    Point<int16_t> item_row_pos(int16_t row) const;
    EquipSlot::Id item_slot_at(Point<int16_t> cursorpos) const;
    bool is_in_drag_range(Point<int16_t> cursorpos) const override;

    struct PetView {
        int16_t cash_slot = 0;
        int32_t item_id = 0;
        int64_t unique_id = 0;
        std::string name;
        uint8_t level = 0;
        uint16_t closeness = 0;
        uint8_t fullness = 0;
        bool summoned = false;
    };

    bool is_self() const;
    void refresh_pets();
    void rebuild_pet_display();
    void update_pet_equips();
    void update_pet_buttons();
    PetLook *selected_pet_look();
    const PetLook *selected_pet_look() const;
    PetLook *find_pet_look(int64_t unique_id);
    void select_pet_tab(int tab);
    void toggle_pet_action();
    void send_exclusions(int64_t unique_id, std::vector<int32_t> items);
    void add_excluded_number(int64_t unique_id, int32_t number);
    void toggle_mesos_excluded();
    void remove_selected_excluded();
    void prompt_add_excluded();
    bool pet_action_hit(Point<int16_t> cursorpos) const;
    int pet_equip_row_at(Point<int16_t> cursorpos) const;
    bool pet_exception_list_contains(Point<int16_t> cursorpos) const;
    int pet_exception_cell_at(Point<int16_t> cursorpos) const;
    Point<int16_t> pet_exception_cell_origin(int index) const;
    void draw_pet_panel(float inter) const;
    void draw_pet_exception_panel(float inter) const;

    enum Buttons : uint16_t {
        BT_CLOSE,
        BT_COLLECT,
        BT_DAMAGE,
        BT_FAMILY,
        BT_ITEM,
        BT_PARTY,
        BT_PERSONALITY,
        BT_PET,
        BT_POP_DOWN,
        BT_POP_UP,
        BT_RIDE,
        BT_TRADE,
        BT_ARRAY_GET,
        BT_ARRAY_NAME,
        BT_FAQ,
        BT_REGIST,
        BT_PET_TAB0,
        BT_PET_TAB1,
        BT_PET_TAB2,
        BT_PET_EXCEPTION,
        BT_PET_EXC_DELETE,
        BT_PET_EXC_MESO,
        BT_PET_EXC_ADD
    };

    /// Main Window
    Text name_;
    Text job_;
    Text level_;
    Text fame_;
    Text guild_;
    Text alliance_;

    Char *target_character_;
    int32_t cid_;

    /// Sub Windows
    Point<int16_t> bottom_window_adj_;
    Point<int16_t> right_window_adj_;

    /// Personality
    bool personality_enabled_;
    std::vector<Sprite> personality_sprites_;
    BoolPair<std::vector<Sprite>> personality_sprites_enabled_;
    Point<int16_t> personality_dimensions_;

    /// Collect
    bool collect_enabled_;
    std::vector<Sprite> collect_sprites_;
    Point<int16_t> collect_dimensions_;
    Point<int16_t> collect_adj_;
    Sprite default_medal_;
    Text medal_text_;
    Text medal_total_;

    /// Damage
    bool damage_enabled_;
    std::vector<Sprite> damage_sprites_;
    Point<int16_t> damage_dimensions_;

    /// Item
    bool item_enabled_;
    std::vector<Sprite> item_sprites_;
    Point<int16_t> item_dimensions_;
    // The pieces he actually wears, packed with no gaps; item_scroll_row_ is the first row shown.
    std::vector<EquipSlot::Id> item_rows_;
    // Per-slot ids the rows were built from, for exactly the slots in ITEM_SLOT_ORDER;
    // update() compares that same set against the live look so an equip change while the
    // card is open rebuilds the list (and only then - a persistent mismatch resets the
    // scroll row every frame, which reads as a list that will not scroll).
    EnumMap<EquipSlot::Id, int32_t> equip_snapshot_;
    int16_t item_scroll_row_;
    Slider item_slider_;
    EnumMap<EquipSlot::Id, std::unique_ptr<Icon>> item_icons_;
    EnumMap<EquipSlot::Id, Text> item_names_;
    EnumMap<EquipSlot::Id, Text> item_reqlvs_;

    /// Pet
    bool pet_enabled_;
    bool pet_available_;
    int pet_tab_;
    std::array<PetView, 3> pet_views_;
    std::vector<Sprite> pet_sprites_;
    std::vector<Sprite> pet_action_sprites_;
    Point<int16_t> pet_dimensions_;
    std::unique_ptr<Icon> pet_portrait_;
    int32_t pet_portrait_item_;
    std::array<std::unique_ptr<Icon>, 3> pet_equip_icons_;
    std::array<int32_t, 3> pet_equip_ids_;
    Text pet_name_;
    Text pet_action_;
    Text pet_type_;
    Text pet_level_;
    Text pet_exp_;
    Text pet_fullness_;
    std::array<Text, 3> pet_equip_names_;
    std::array<Text, 3> pet_equip_reqlvs_;

    /// Pet exception list
    bool pet_exception_enabled_;
    int pet_exception_selected_;
    std::vector<Sprite> pet_exception_sprites_;
    Point<int16_t> pet_exception_adj_;
    Point<int16_t> pet_exception_dimensions_;
    Text pet_exception_meso_;
};
}  // namespace ms