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
#include <ctime>
#include <memory>
#include <string>
#include <unordered_map>

#include "glfm.h"

#include "../Graphics/SceneFilter.h"
#include "../Graphics/SpecialText.h"
#include "../Graphics/Text.h"
#include "../Template/Point.h"
#include "../Template/Singleton.h"
#include "Components/Icon.h"
#include "GamepadConfig.h"

namespace ms {
    // The on-screen controller. A small clock box in the top-right corner toggles a left thumbstick
    // at the lower left, a right thumbstick in the open middle-right, the d-pad, the face buttons,
    // the shoulders and Start/Select/L3/R3, kept clear of the status bar and the quick-slot strip
    // along its bottom. Every control feeds the same Gamepad slots a physical controller does (the
    // right stick feeds the RS directions), so the player's bindings and the held-input and dialog
    // behaviour come along with it.
    class VirtualGamepad : public Singleton<VirtualGamepad> {
    public:
        static constexpr size_t BUTTON_COUNT = 21;

        VirtualGamepad();

        void draw() const;

        void update();

        // Offer one touch to the pad. Returns true when the pad took it, so the regular cursor
        // gesture must not also read that finger.
        bool on_touch(int touch_id, GLFMTouchPhase phase, Point<int16_t> position);

        // True while the pad is on screen and can take a drag-dropped binding.
        bool binding_target_active() const;

        // Drop a binding onto a visible button. Returns true when the drop landed on one.
        bool send_icon(const Icon &icon, Point<int16_t> position);

        // Let go of everything the pad is holding, keeping the open state. Fingers still on it are
        // swallowed until they lift instead of falling through to the interface.
        void release();

        // Back to closed and idle, as when the login screen comes back.
        void reset();

        // Switch to the layout and style saved for this character (built-in defaults when it has
        // none). Entering the game calls this before the keymap packet applies the saved rows.
        void select_character(int32_t cid);

        // One keymap row carrying this pad's layout, style or settings (ids
        // LAYOUT_FIRST_KEY..KEYMAP_END and SETTINGS_KEY).
        void assign_key(int32_t key, uint8_t type, int32_t action);

        // Called once the whole keymap packet has been read.
        void finish_keymap();

        // Keymap ids of the pad's own per-character rows: LAYOUT_FIRST_KEY + control for position
        // offsets and STYLE_FIRST_KEY + control for visibility/opacity, control 0..18. The View
        // button rides in two spare rows just below them so existing rows keep their ids, and the
        // four on-screen-only buttons (CONTROL_BUTTON1..4) get their own rows past the controller
        // rows those buttons add, so ids already stored on the server never move.
        static constexpr uint8_t LAYOUT_FIRST_KEY = 160;
        static constexpr uint8_t STYLE_FIRST_KEY = 179;
        static constexpr uint8_t EXTRA_LAYOUT_FIRST_KEY = 202;
        static constexpr uint8_t EXTRA_STYLE_FIRST_KEY = 206;
        static constexpr uint8_t KEYMAP_END = 210;
        // Spare keymap id the server already stores and sends back, holding whether the whole pad
        // is shown; 156-159 sit between the controller slots and LAYOUT_FIRST_KEY unused. 159
        // holds this character's BGM/SFX volume and scene filter, packed into one action word.
        static constexpr uint8_t VISIBILITY_KEY = 156;
        static constexpr uint8_t VIEW_LAYOUT_KEY = 157;
        static constexpr uint8_t VIEW_STYLE_KEY = 158;
        static constexpr uint8_t SETTINGS_KEY = 159;

        static_assert(VISIBILITY_KEY >= GamepadConfig::FIRST_KEY + GamepadConfig::Slot::PAD1
                          && VIEW_LAYOUT_KEY == VISIBILITY_KEY + 1
                          && VIEW_STYLE_KEY == VISIBILITY_KEY + 2
                          && SETTINGS_KEY == VIEW_STYLE_KEY + 1
                          && SETTINGS_KEY < LAYOUT_FIRST_KEY,
                      "visibility, view and settings rows have to take free keymap ids");

        // True for a keymap id holding one of the pad's own layout/style rows.
        static bool owns_keymap_row(int32_t key);

        // True while the layout editor is open (a long press on the clock box enters it).
        bool editing() const { return editing_; }

    private:
        enum ButtonIndex : uint8_t {
            BTN_DPAD_UP,
            BTN_DPAD_RIGHT,
            BTN_DPAD_DOWN,
            BTN_DPAD_LEFT,
            BTN_L1,
            BTN_L2,
            BTN_R1,
            BTN_R2,
            BTN_X,
            BTN_Y,
            BTN_A,
            BTN_B,
            BTN_SELECT,
            BTN_START,
            BTN_L3,
            BTN_R3,
            BTN_VIEW,
            BTN_PAD1,
            BTN_PAD2,
            BTN_PAD3,
            BTN_PAD4,
        };

        // Control ids of the saved layout. The original buttons keep their indices and the left
        // stick stays at 13 as it was before the later buttons arrived.
        static constexpr uint8_t CONTROL_LEFT_STICK = 13;
        static constexpr uint8_t CONTROL_START = 14;
        static constexpr uint8_t CONTROL_L3 = 15;
        static constexpr uint8_t CONTROL_R3 = 16;
        static constexpr uint8_t CONTROL_RIGHT_STICK = 17;
        static constexpr uint8_t CONTROL_CLOCK = 18;
        static constexpr uint8_t CONTROL_VIEW = 19;
        static constexpr uint8_t CONTROL_BUTTON1 = 20;
        static constexpr uint8_t CONTROL_BUTTON2 = 21;
        static constexpr uint8_t CONTROL_BUTTON3 = 22;
        static constexpr uint8_t CONTROL_BUTTON4 = 23;
        static constexpr uint8_t BASE_CONTROL_COUNT = 19;
        static constexpr uint8_t CONTROL_COUNT = 24;
        // Popup-only control ids for the four direction circles around each stick.
        static constexpr int STICK_DIR_POPUP_BASE = CONTROL_COUNT;
        static constexpr int STICK_DIR_POPUP_END = STICK_DIR_POPUP_BASE + 8;

        static_assert(LAYOUT_FIRST_KEY + BASE_CONTROL_COUNT == STYLE_FIRST_KEY
                          && STYLE_FIRST_KEY + BASE_CONTROL_COUNT
                                 == GamepadConfig::PAD_FIRST_KEY
                          && GamepadConfig::PAD_FIRST_KEY
                                 + (GamepadConfig::Slot::LENGTH - GamepadConfig::Slot::PAD1)
                                 == EXTRA_LAYOUT_FIRST_KEY
                          && EXTRA_LAYOUT_FIRST_KEY + (CONTROL_BUTTON4 - CONTROL_BUTTON1 + 1)
                                 == EXTRA_STYLE_FIRST_KEY
                          && EXTRA_STYLE_FIRST_KEY + (CONTROL_BUTTON4 - CONTROL_BUTTON1 + 1)
                                 == KEYMAP_END,
                      "layout and style rows have to cover the original controls and the new buttons");

        struct ButtonGeometry {
            Point<int16_t> center;
            int16_t radius;
        };

        struct Geometry {
            Point<int16_t> clock;
            Point<int16_t> stick;
            int16_t stick_radius;
            Point<int16_t> right_stick;
            int16_t right_stick_radius;
            std::array<ButtonGeometry, BUTTON_COUNT> buttons;
        };

        enum class TouchKind : uint8_t {
            NONE,
            IGNORE,
            CLOCK,
            STICK,
            RSTICK,
            BUTTON,
            PENDING,
            DRAG,
            SLIDER,
            SIZE_SLIDER,
            CLOCK_SLIDER,
            BGM_SLIDER,
            SFX_SLIDER
        };

        struct TouchState {
            TouchKind kind = TouchKind::NONE;
            uint8_t button = 0;
            int16_t grab_x = 0;
            int16_t grab_y = 0;
            int16_t origin_x = 0;
            int16_t origin_y = 0;
        };

        struct PopupLayout {
            float left;
            float top;
            float width;
            float height;
            float toggle_left;
            float toggle_top;
            float toggle_right;
            float toggle_bottom;
            float unbind_left;
            float unbind_top;
            float unbind_right;
            float unbind_bottom;
            float dirs_left;
            float dirs_top;
            float dirs_right;
            float dirs_bottom;
            float slider_left;
            float slider_right;
            float slider_top;
            float slider_bottom;
            float size_slider_left;
            float size_slider_right;
            float size_slider_top;
            float size_slider_bottom;
        };

        struct SliderBar {
            float left;
            float top;
            float width;
            float height;
            float track_left;
            float track_right;
            float track_top;
            float track_bottom;
        };

        struct SelectorLayout {
            float left;
            float top;
            float width;
            float height;
            float chip_left[SCENE_FILTER_COUNT];
            float chip_right[SCENE_FILTER_COUNT];
            float chip_top;
            float chip_bottom;
        };

        struct EditSlidersLayout {
            SliderBar clock;
            SliderBar bgm;
            SliderBar sfx;
            SelectorLayout filter;
            float hide_all_left;
            float hide_all_right;
            float hide_all_top;
            float hide_all_bottom;
        };

        Geometry geometry() const;
        Geometry base_geometry() const;
        Point<int16_t> clamp_center(Point<int16_t> center, int16_t radius) const;
        Point<int16_t> clamp_box(Point<int16_t> center,
                                 int16_t half_width,
                                 int16_t half_height) const;

        bool hit_clock(const Geometry &g, Point<int16_t> pos) const;
        bool hit_stick(const Geometry &g, Point<int16_t> pos) const;
        bool hit_right_stick(const Geometry &g, Point<int16_t> pos) const;
        int hit_button(const Geometry &g, Point<int16_t> pos) const;
        int hit_edit_control(const Geometry &g, Point<int16_t> pos) const;
        Point<int16_t> stick_dir_center(const Geometry &g,
                                        int stick,
                                        int dir) const;
        int hit_stick_direction(const Geometry &g,
                                Point<int16_t> pos,
                                bool drag_targets) const;

        static uint8_t layout_control(ButtonIndex button);
        static int button_for_control(int control);
        static uint8_t layout_key(int control);
        static uint8_t style_key(int control);
        static int layout_control_for_key(int32_t key);
        static int style_control_for_key(int32_t key);
        static bool is_bindable_button(int button);
        static int stick_index_for_control(int control);
        static bool is_stick_dir_popup(int control);
        bool is_popup_control(int control) const;
        static const char *control_name(int control);
        Point<int16_t> control_center(const Geometry &g, int control) const;
        int16_t base_control_radius(int control) const;
        int16_t control_radius(int control) const;
        PopupLayout popup_layout(const Geometry &g) const;
        EditSlidersLayout edit_sliders_layout(const Geometry &g) const;

        void toggle();
        void toggle_view_mode();
        void clear_view_tooltip();
        void show_view_tooltip(const Keyboard::Mapping &mapping,
                               Point<int16_t> anchor);
        void enter_edit_mode();
        void exit_edit_mode();
        void move_drag(const TouchState &touch, Point<int16_t> position);
        void select_control(int control);
        void close_popup();
        void toggle_popup_hidden();
        void toggle_popup_hide_dirs();
        void toggle_all_hidden();
        void update_edit_hide_text();
        void clear_popup_binding();
        void set_popup_opacity(const PopupLayout &layout, float x);
        void set_popup_size(const PopupLayout &layout, float x);
        void set_clock_opacity(const SliderBar &bar, float x);
        void set_bgm_volume(const SliderBar &bar, float x);
        void set_sfx_volume(const SliderBar &bar, float x);
        void set_scene_filter(uint8_t filter);
        void update_popup_texts();
        void update_clock_alpha_text();
        void update_audio_texts();
        void update_filter_texts();
        void apply_audio_settings();
        void apply_scene_filter();
        void reset_settings();
        void save_audio_settings() const;
        void send_settings() const;
        void load_layout(const std::string &stored);
        void save_layout() const;
        void send_layout() const;
        void reset_layout();
        void load_style(const std::string &stored);
        void save_style() const;
        void send_style() const;
        void reset_style();
        void refresh_clock();
        void refresh_latency();
        void press_button(uint8_t index);
        void release_button(uint8_t index);
        void update_stick(const Geometry &g, Point<int16_t> pos);
        void update_right_stick(const Geometry &g, Point<int16_t> pos);
        void reset_stick();
        void reset_right_stick();
        void release_inputs();
        void release_touch(const TouchState &touch, bool cancelled);

        bool visible_ = false;
        bool view_mode_ = false;
        bool clock_held_ = false;
        bool clock_long_fired_ = false;
        bool editing_ = false;
        bool stick_held_ = false;
        bool right_stick_held_ = false;
        int clock_touch_ = -1;
        int32_t character_id_ = 0;
        uint16_t server_rows_ = 0;
        bool settings_loaded_ = false;
        std::chrono::steady_clock::time_point clock_press_time_{};
        std::array<bool, BUTTON_COUNT> button_held_ = {};
        Point<int16_t> thumb_offset_ = Point<int16_t>(0, 0);
        Point<int16_t> right_thumb_offset_ = Point<int16_t>(0, 0);
        std::array<Point<int16_t>, CONTROL_COUNT> offsets_ = {};
        std::array<bool, CONTROL_COUNT> hidden_ = {};
        std::array<float, CONTROL_COUNT> opacity_ = {};
        std::array<float, CONTROL_COUNT> scale_ = {};
        int popup_control_ = -1;

        std::unordered_map<int, TouchState> touches_;

        std::array<Text, BUTTON_COUNT> label_normal_;
        std::array<Text, BUTTON_COUNT> label_hot_;
        std::array<StrokeOutlinedText, BUTTON_COUNT> button_badges_;
        mutable std::array<int16_t, BUTTON_COUNT> badge_offsets_ = {};
        Text edit_hint_;
        Text edit_hide_toggle_;
        Text popup_title_;
        Text popup_toggle_;
        Text popup_unbind_;
        Text popup_dirs_toggle_;
        Text popup_opacity_;
        Text popup_size_;
        Text clock_alpha_label_;
        Text bgm_volume_label_;
        Text sfx_volume_label_;
        Text filter_title_;
        std::array<Text, SCENE_FILTER_COUNT> filter_labels_;
        uint8_t scene_filter_ = 0;
        uint8_t bgm_volume_ = 50;
        uint8_t sfx_volume_ = 50;
        uint8_t default_scene_filter_ = 0;
        uint8_t default_bgm_volume_ = 50;
        uint8_t default_sfx_volume_ = 50;
        StrokeOutlinedText clock_date_;
        StrokeOutlinedText clock_time_;
        StrokeOutlinedText clock_latency_;
        std::string clock_date_text_;
        std::string clock_time_text_;
        std::string clock_latency_text_ = "--";
        std::time_t clock_last_tick_ = 0;
        int32_t clock_latency_ms_ = -2;
        int16_t clock_time_slot_width_ = 0;
        mutable std::array<int16_t, BUTTON_COUNT> label_offsets_ = {};
        mutable int16_t edit_hint_offset_ = 0;
        mutable int16_t edit_hide_offset_ = 0;
        mutable int16_t clock_date_offset_ = 0;
        mutable int16_t clock_time_offset_ = 0;
        mutable int16_t clock_latency_offset_ = 0;
        mutable int16_t popup_title_offset_ = 0;
        mutable int16_t popup_toggle_offset_ = 0;
        mutable int16_t popup_unbind_offset_ = 0;
        mutable int16_t popup_dirs_offset_ = 0;
        mutable int16_t popup_opacity_offset_ = 0;
        mutable int16_t popup_size_offset_ = 0;
        mutable int16_t clock_alpha_offset_ = 0;
        mutable int16_t bgm_volume_offset_ = 0;
        mutable int16_t sfx_volume_offset_ = 0;
        mutable int16_t filter_title_offset_ = 0;
        mutable std::array<int16_t, SCENE_FILTER_COUNT> filter_label_offsets_ = {};
        mutable bool label_offsets_ready_ = false;
        std::array<Keyboard::Mapping, BUTTON_COUNT> button_mapping_;
        std::array<std::unique_ptr<Icon>, BUTTON_COUNT> button_icons_;
        std::array<Keyboard::Mapping, 8> stick_mapping_;
        std::array<std::unique_ptr<Icon>, 8> stick_icons_;
        std::array<Text, 4> stick_arrows_;
        mutable std::array<int16_t, 4> stick_arrow_offsets_ = {};
        std::array<float, 2> stick_dir_fade_ = {};
        std::array<bool, 2> stick_show_always_ = {};
    };
}  // namespace ms
