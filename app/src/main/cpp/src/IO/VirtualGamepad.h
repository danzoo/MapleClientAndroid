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
#include <memory>
#include <unordered_map>

#include "glfm.h"

#include "../Graphics/Text.h"
#include "../Graphics/Texture.h"
#include "../Template/Point.h"
#include "../Template/Singleton.h"
#include "Components/Icon.h"
#include "GamepadConfig.h"

namespace ms {
    // The on-screen controller. A small gear in the top-right corner toggles a thumbstick at the
    // lower left and the face buttons plus Select over the right side, kept clear of the status
    // bar and the quick-slot strip along its bottom. Every control feeds the same Gamepad slots a
    // physical controller does, so the player's bindings and the held-input and dialog behaviour
    // come along with it.
    class VirtualGamepad : public Singleton<VirtualGamepad> {
    public:
        static constexpr size_t BUTTON_COUNT = 13;

        VirtualGamepad();

        void draw() const;

        void update();

        // Offer one touch to the pad. Returns true when the pad took it, so the regular cursor
        // gesture must not also read that finger.
        bool on_touch(int touch_id, GLFMTouchPhase phase, Point<int16_t> position);

        // Let go of everything the pad is holding, keeping the open state. Fingers still on it are
        // swallowed until they lift instead of falling through to the interface.
        void release();

        // Back to closed and idle, as when the login screen comes back.
        void reset();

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
        };

        struct ButtonGeometry {
            Point<int16_t> center;
            int16_t radius;
        };

        struct Geometry {
            Point<int16_t> gear;
            Point<int16_t> stick;
            int16_t stick_radius;
            std::array<ButtonGeometry, BUTTON_COUNT> buttons;
        };

        enum class TouchKind : uint8_t { NONE, IGNORE, GEAR, STICK, BUTTON };

        struct TouchState {
            TouchKind kind = TouchKind::NONE;
            uint8_t button = 0;
        };

        Geometry geometry() const;

        bool hit_gear(const Geometry &g, Point<int16_t> pos) const;
        bool hit_stick(const Geometry &g, Point<int16_t> pos) const;
        int hit_button(const Geometry &g, Point<int16_t> pos) const;

        void toggle();
        void press_button(uint8_t index);
        void release_button(uint8_t index);
        void update_stick(const Geometry &g, Point<int16_t> pos);
        void reset_stick();
        void release_inputs();
        void release_touch(const TouchState &touch);

        bool visible_ = false;
        bool gear_held_ = false;
        bool stick_held_ = false;
        int gear_touch_ = -1;
        std::array<bool, BUTTON_COUNT> button_held_ = {};
        Point<int16_t> thumb_offset_ = Point<int16_t>(0, 0);

        std::unordered_map<int, TouchState> touches_;

        Texture gear_normal_;
        Texture gear_open_;
        std::array<Text, BUTTON_COUNT> button_labels_;
        std::array<Keyboard::Mapping, BUTTON_COUNT> button_mapping_;
        std::array<std::unique_ptr<Icon>, BUTTON_COUNT> button_icons_;
    };
}  // namespace ms
