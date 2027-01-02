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

#include "../Components/AreaButton.h"
#include "../Components/Textfield.h"
#include "../UIDragElement.h"

namespace ms {
class UIWorldMap : public UIDragElement<PosMAP> {
public:
    static constexpr Type TYPE = UIElement::Type::WORLD_MAP;
    static constexpr bool FOCUSED = false;
    static constexpr bool TOGGLED = true;

    UIWorldMap();

    void draw(float inter) const override;

    void update() override;

    void toggle_active() override;

    Cursor::State send_cursor(bool clicked, Point<int16_t> cursor_pos) override;

    void send_pinch(Point<int16_t> focus, float scale, Point<int16_t> delta) override;

    void send_key(int32_t keycode, bool pressed, bool escape) override;

    UIElement::Type get_type() const override;

protected:
    Button::State button_pressed(uint16_t buttonid) override;

private:
    static constexpr uint8_t MAPSPOT_TYPE_MAX_ = 4u;
    static constexpr float MIN_ZOOM_ = 1.0f;
    static constexpr float MAX_ZOOM_ = 3.0f;
    // Interface units a finger may travel after touching the map before it counts as a pan rather
    // than a tap on whatever lay under it; the touch layer's own tap slop is about this much.
    static constexpr int16_t PAN_SLOP_ = 12;

    void set_search(bool enable);

    void go_back();

    void reset_view();

    void clamp_view();

    void apply_transform();

    Rectangle<int16_t> map_view_local() const;

    Rectangle<int16_t> map_view_abs() const;

    Point<int16_t> map_to_window(Point<int16_t> map_pos) const;

    void update_world(const std::string &parent_map);

    // Hand-drawn vector routes between the overview's region spots.
    void draw_connections() const;

    // Answer a tap on the map: the spots, region titles, world links and the empty map itself
    // all pan when dragged, so what a press means is only decided when the finger lifts.
    Cursor::State tap_at(Point<int16_t> cursorpos);

    // The whole window is a drag range, including the map and everything clickable drawn on it,
    // because a drag has to be able to start on a spot, title or world link as well. Only the
    // controls that are not part of the map stay out: the buttons and the search field.
    bool is_in_drag_range(Point<int16_t> cursorpos) const override;

    enum Buttons {
        BT_BACK,
        BT_CLOSE,
        BT_SEARCH,
        BT_SEARCH_CLOSE,
        BT_ALL_SEARCH,
        BT_LINK0,
        BT_LINK1,
        BT_LINK2,
        BT_LINK3,
        BT_LINK4,
        BT_LINK5,
        BT_LINK6,
        BT_LINK7,
        BT_LINK8,
        BT_LINK9
    };

    struct MapSpot {
        std::string description;
        Texture path;
        std::string title;
        uint8_t type;
        Texture marker;
        bool bolded;
        std::vector<int32_t> map_ids;
        std::string link_map;
    };

    struct RegionLink {
        std::string map;
        Point<int16_t> origin;
        Point<int16_t> dims;
    };

    const MapSpot *spot_at(Point<int16_t> cursorpos) const;

    Point<float> to_map_local(Point<int16_t> cursorpos) const;

    const char *title_map_at(Point<int16_t> cursorpos) const;

    bool search_;
    bool panning_;
    bool pan_dragged_;
    bool overview_;

    int32_t mapid_;

    std::string parent_map_;
    std::string user_map_;

    float zoom_;
    Point<float> pan_;
    Point<int16_t> base_dimensions_;
    Point<int16_t> base_origin_;
    Point<int16_t> pan_last_cursor_;

    std::vector<RegionLink> region_links_;

    Texture search_background_;
    Texture search_notice_;
    Texture base_img_;

    Animation cur_pos_;
    std::array<Animation, MAPSPOT_TYPE_MAX_> npc_pos_;

    Textfield search_text_;

    std::map<uint16_t, Texture> link_images_;
    std::map<uint16_t, std::string> link_maps_;

    std::vector<std::pair<Point<int16_t>, MapSpot>> map_spots_;

    Point<int16_t> bg_dimensions_;
    Point<int16_t> bg_search_dimensions_;
    Point<int16_t> background_dimensions_;
    Point<int16_t> base_position_;
};
}  // namespace ms