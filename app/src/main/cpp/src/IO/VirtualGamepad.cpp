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
#include "VirtualGamepad.h"

#include <imgwz/wz.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

#include "../Character/Player.h"
#include "../Constants.h"
#include "../Gameplay/Stage.h"
#include "../Graphics/Geometry.h"
#include "Gamepad.h"
#include "NativeChat.h"
#include "QuickSlots.h"
#include "UI.h"
#include "UIStateGame.h"
#include "Window.h"

namespace ms {
    namespace {
        // The status bar's art is 120 tall in interface units and wears the quick-slot strip along
        // its bottom; every control stays above this line.
        constexpr int16_t kStatusBarHeight = 120;

        constexpr int16_t kGearTop = 66;
        constexpr int16_t kGearInset = 8;
        constexpr int16_t kGearFallbackWidth = 34;
        constexpr int16_t kGearFallbackHeight = 37;

        constexpr int16_t kStickFromLeft = 100;
        // The native chat window is 174 units tall against the lower-left corner, so the whole
        // stick (ring plus hit padding) has to sit above that band or the chat claims the touch.
        constexpr int16_t kStickAboveBar = 130;
        constexpr int16_t kStickRadius = 62;
        constexpr int16_t kThumbRadius = 26;
        constexpr float kStickReach = 0.55f;

        constexpr int16_t kHitPadding = 6;

        struct ButtonLayout {
            int16_t x;
            int16_t above_bar;
            int16_t radius;
            bool from_right;
        };

        // D-pad, L1/L2, R1/R2, then the face cluster X, Y, A, B, Select. Everything sits above the
        // status bar and clear of the quick-slot strip, the minimap and the chat band.
        constexpr ButtonLayout kButtonLayouts[VirtualGamepad::BUTTON_COUNT] = {
            {275, 164, 21, false},  // D-Pad Up
            {305, 134, 21, false},  // D-Pad Right
            {275, 104, 21, false},  // D-Pad Down
            {245, 134, 21, false},  // D-Pad Left
            {392, 186, 26, false},  // L1
            {392, 116, 26, false},  // L2
            {105, 269, 26, true},   // R1
            {39, 269, 26, true},    // R2
            {187, 124, 36, true},   // X
            {105, 184, 30, true},   // Y
            {105, 72, 32, true},    // A
            {39, 129, 28, true},    // B
            {39, 191, 24, true},    // Select
        };

        constexpr GamepadConfig::Slot kButtonSlots[VirtualGamepad::BUTTON_COUNT] = {
            GamepadConfig::Slot::DPAD_UP,
            GamepadConfig::Slot::DPAD_RIGHT,
            GamepadConfig::Slot::DPAD_DOWN,
            GamepadConfig::Slot::DPAD_LEFT,
            GamepadConfig::Slot::L1,
            GamepadConfig::Slot::L2,
            GamepadConfig::Slot::R1,
            GamepadConfig::Slot::R2,
            GamepadConfig::Slot::X,
            GamepadConfig::Slot::Y,
            GamepadConfig::Slot::A,
            GamepadConfig::Slot::B,
            GamepadConfig::Slot::SELECT,
        };

        constexpr int32_t kButtonCodes[VirtualGamepad::BUTTON_COUNT] = {
            GLFMKeyCodeGamepadDpadUp,
            GLFMKeyCodeGamepadDpadRight,
            GLFMKeyCodeGamepadDpadDown,
            GLFMKeyCodeGamepadDpadLeft,
            GLFMKeyCodeGamepadLeftShoulder,
            GLFMKeyCodeGamepadLeftTrigger,
            GLFMKeyCodeGamepadRightShoulder,
            GLFMKeyCodeGamepadRightTrigger,
            GLFMKeyCodeGamepadX,
            GLFMKeyCodeGamepadY,
            GLFMKeyCodeGamepadA,
            GLFMKeyCodeGamepadB,
            GLFMKeyCodeGamepadSelect,
        };

        const char *const kButtonLabels[VirtualGamepad::BUTTON_COUNT] = {
            "^", ">", "v", "<", "L1", "L2", "R1", "R2", "X", "Y", "A", "B", "S",
        };

        bool inside_circle(Point<int16_t> pos, Point<int16_t> center, int32_t radius) {
            const int32_t dx = static_cast<int32_t>(pos.x()) - center.x();
            const int32_t dy = static_cast<int32_t>(pos.y()) - center.y();

            return dx * dx + dy * dy <= radius * radius;
        }

        bool in_game() {
            return UI::get().get_state_type() == typeid(UIStateGame)
                   && !Window::get().is_loading();
        }
    }  // namespace

    VirtualGamepad::VirtualGamepad() {
        img::node setting =
            img::wz::ui["StatusBar3.img"]["mainBar"]["menu"]["button:Setting"];
        gear_normal_ = setting["normal"]["0"];
        // mouseOver in this sheet is a "Settings" text plate; the pressed state is the same gear
        // art lit up, which is what an open pad should show.
        gear_open_ = setting["pressed"]["0"];

        for (size_t i = 0; i < BUTTON_COUNT; ++i) {
            button_labels_[i] = Text(Text::Font::A13B,
                                     Text::Alignment::CENTER,
                                     Color::Name::WHITE,
                                     kButtonLabels[i]);
        }
    }

    VirtualGamepad::Geometry VirtualGamepad::geometry() const {
        const int16_t width = Constants::Constants::get().get_ui_viewwidth();
        const int16_t height = Constants::Constants::get().get_ui_viewheight();
        const int16_t bar_top = static_cast<int16_t>(height - kStatusBarHeight);
        const int16_t gear_width =
            gear_normal_.is_valid() ? gear_normal_.width() : kGearFallbackWidth;

        Geometry g;
        g.gear = Point<int16_t>(static_cast<int16_t>(width - gear_width - kGearInset),
                                kGearTop);
        g.stick = Point<int16_t>(kStickFromLeft,
                                 static_cast<int16_t>(bar_top - kStickAboveBar));
        g.stick_radius = kStickRadius;

        for (size_t i = 0; i < BUTTON_COUNT; ++i) {
            const int16_t x = kButtonLayouts[i].from_right
                                  ? static_cast<int16_t>(width - kButtonLayouts[i].x)
                                  : kButtonLayouts[i].x;
            g.buttons[i].center = Point<int16_t>(
                x, static_cast<int16_t>(bar_top - kButtonLayouts[i].above_bar));
            g.buttons[i].radius = kButtonLayouts[i].radius;
        }

        return g;
    }

    void VirtualGamepad::update() {
        if (!visible_) {
            return;
        }

        const Inventory &inventory = Stage::get().get_player().get_inventory();

        for (size_t i = 0; i < BUTTON_COUNT; ++i) {
            const Keyboard::Mapping mapping = GamepadConfig::get().mapping(kButtonSlots[i]);

            if (mapping != button_mapping_[i]) {
                button_mapping_[i] = mapping;

                if (mapping.type == KeyType::Id::NONE) {
                    button_icons_[i].reset();
                } else {
                    const int16_t count =
                        mapping.type == KeyType::Id::ITEM
                            ? inventory.get_total_item_count(mapping.action)
                            : -1;
                    button_icons_[i] = std::make_unique<Icon>(
                        std::make_unique<Icon::Binding>(mapping),
                        QuickSlots::icon(mapping),
                        count);
                }
            } else if (mapping.type == KeyType::Id::ITEM && button_icons_[i]) {
                button_icons_[i]->set_count(
                    inventory.get_total_item_count(mapping.action));
            }
        }
    }

    void VirtualGamepad::draw() const {
        const Geometry g = geometry();

        const Texture &gear = (visible_ || gear_held_) ? gear_open_ : gear_normal_;

        if (gear.is_valid()) {
            gear.draw(DrawArgument(g.gear + gear.get_origin()));
        }

        if (!visible_) {
            return;
        }

        ColorCircle stick_ring(0, 0, g.stick_radius, Color::Name::WHITE, 0.30f);
        stick_ring.draw(g.stick);
        ColorCircle stick_fill(0,
                               0,
                               static_cast<int16_t>(g.stick_radius - 2),
                               Color::Name::BLACK,
                               0.35f);
        stick_fill.draw(g.stick);

        const Point<int16_t> thumb = g.stick + thumb_offset_;
        ColorCircle knob(0,
                         0,
                         kThumbRadius,
                         Color::Name::WHITE,
                         stick_held_ ? 0.75f : 0.55f);
        knob.draw(thumb);
        ColorCircle knob_inner(0,
                               0,
                               static_cast<int16_t>(kThumbRadius - 6),
                               Color::Name::BLACK,
                               0.18f);
        knob_inner.draw(thumb);

        for (size_t i = 0; i < BUTTON_COUNT; ++i) {
            const ButtonGeometry &button = g.buttons[i];
            const bool held = button_held_[i];

            ColorCircle ring(0,
                             0,
                             static_cast<int16_t>(button.radius + 2),
                             Color::Name::WHITE,
                             held ? 0.85f : 0.30f);
            ring.draw(button.center);
            ColorCircle fill(0,
                             0,
                             button.radius,
                             held ? Color::Name::WHITE : Color::Name::BLACK,
                             held ? 0.35f : 0.45f);
            fill.draw(button.center);

            if (const Icon *icon = button_icons_[i].get()) {
                icon->draw(button.center - Point<int16_t>(16, 16));
            } else {
                const Text &label = button_labels_[i];
                label.draw(button.center + Point<int16_t>(0, -label.height() / 2));
            }
        }
    }

    bool VirtualGamepad::on_touch(int touch_id,
                                  GLFMTouchPhase phase,
                                  Point<int16_t> position) {
        auto iter = touches_.find(touch_id);

        // A gesture whose end was never delivered (or a new finger reusing its id) starts over.
        if (iter != touches_.end() && phase == GLFMTouchPhaseBegan) {
            release_touch(iter->second);
            touches_.erase(iter);
            iter = touches_.end();
        }

        if (iter != touches_.end()) {
            TouchState &touch = iter->second;

            switch (phase) {
                case GLFMTouchPhaseMoved:
                    if (touch.kind == TouchKind::STICK && visible_ && in_game()) {
                        update_stick(geometry(), position);
                    }
                    break;
                case GLFMTouchPhaseEnded:
                case GLFMTouchPhaseCancelled:
                    release_touch(touch);
                    touches_.erase(iter);
                    break;
                default:
                    break;
            }

            return true;
        }

        if (phase != GLFMTouchPhaseBegan || !in_game()) {
            return false;
        }

        // A window or preview control standing over the pad keeps the touch; the pad is drawn
        // under the interface for exactly this reason.
        if (UI::get().claims_touch(position)) {
            return false;
        }

        if (NativeChat::covers(position.x(), position.y())) {
            return false;
        }

        const Geometry g = geometry();

        if (hit_gear(g, position)) {
            if (gear_touch_ >= 0) {
                touches_[touch_id] = {TouchKind::IGNORE, 0};
            } else {
                gear_touch_ = touch_id;
                gear_held_ = true;
                touches_[touch_id] = {TouchKind::GEAR, 0};
                toggle();
            }

            return true;
        }

        if (!visible_) {
            return false;
        }

        const int button = hit_button(g, position);

        if (button >= 0) {
            if (button_held_[button]) {
                touches_[touch_id] = {TouchKind::IGNORE, 0};
            } else {
                touches_[touch_id] = {TouchKind::BUTTON,
                                      static_cast<uint8_t>(button)};
                press_button(static_cast<uint8_t>(button));
            }

            return true;
        }

        if (hit_stick(g, position)) {
            if (stick_held_) {
                touches_[touch_id] = {TouchKind::IGNORE, 0};
            } else {
                touches_[touch_id] = {TouchKind::STICK, 0};
                update_stick(g, position);
            }

            return true;
        }

        return false;
    }

    void VirtualGamepad::release() {
        release_inputs();
    }

    void VirtualGamepad::reset() {
        release_inputs();
        visible_ = false;
        gear_held_ = false;
        gear_touch_ = -1;

        for (auto &entry : touches_) {
            entry.second.kind = TouchKind::IGNORE;
        }
    }

    bool VirtualGamepad::hit_gear(const Geometry &g, Point<int16_t> pos) const {
        const int16_t width =
            gear_normal_.is_valid() ? gear_normal_.width() : kGearFallbackWidth;
        const int16_t height =
            gear_normal_.is_valid() ? gear_normal_.height() : kGearFallbackHeight;

        return pos.x() >= g.gear.x() - kHitPadding
               && pos.x() <= g.gear.x() + width + kHitPadding
               && pos.y() >= g.gear.y() - kHitPadding
               && pos.y() <= g.gear.y() + height + kHitPadding;
    }

    bool VirtualGamepad::hit_stick(const Geometry &g, Point<int16_t> pos) const {
        return inside_circle(pos, g.stick, g.stick_radius + kHitPadding);
    }

    int VirtualGamepad::hit_button(const Geometry &g, Point<int16_t> pos) const {
        for (size_t i = 0; i < BUTTON_COUNT; ++i) {
            if (inside_circle(pos,
                              g.buttons[i].center,
                              g.buttons[i].radius + kHitPadding)) {
                return static_cast<int>(i);
            }
        }

        return -1;
    }

    void VirtualGamepad::toggle() {
        visible_ = !visible_;

        if (!visible_) {
            release_inputs();
        } else {
            update();
        }
    }

    void VirtualGamepad::press_button(uint8_t index) {
        NativeChat::sink();
        button_held_[index] = true;
        Gamepad::get().on_key(kButtonCodes[index], true);
    }

    void VirtualGamepad::release_button(uint8_t index) {
        if (!button_held_[index]) {
            return;
        }

        button_held_[index] = false;
        Gamepad::get().on_key(kButtonCodes[index], false);
    }

    void VirtualGamepad::update_stick(const Geometry &g, Point<int16_t> pos) {
        float dx = static_cast<float>(pos.x() - g.stick.x());
        float dy = static_cast<float>(pos.y() - g.stick.y());
        const float distance = std::hypot(dx, dy);

        if (distance > static_cast<float>(g.stick_radius)) {
            const float scale = static_cast<float>(g.stick_radius) / distance;
            dx *= scale;
            dy *= scale;
        }

        thumb_offset_ = Point<int16_t>(static_cast<int16_t>(std::lround(dx)),
                                       static_cast<int16_t>(std::lround(dy)));

        // Finger travel is mapped so the stick reaches a full axis value well inside the ring:
        // the Gamepad deadzone is measured in axis units and was tuned against the physical stick.
        const double reach = static_cast<double>(g.stick_radius) * kStickReach;
        const double axis_x = std::clamp(static_cast<double>(dx) / reach, -1.0, 1.0);
        const double axis_y = std::clamp(static_cast<double>(dy) / reach, -1.0, 1.0);

        if (!stick_held_ && std::hypot(axis_x, axis_y) > Constants::STICK_DEADZONE) {
            NativeChat::sink();
        }

        stick_held_ = true;
        Gamepad::get().set_virtual_stick(axis_x, axis_y);
    }

    void VirtualGamepad::reset_stick() {
        thumb_offset_ = Point<int16_t>(0, 0);

        if (stick_held_) {
            stick_held_ = false;
            Gamepad::get().set_virtual_stick(0.0, 0.0);
        }
    }

    void VirtualGamepad::release_inputs() {
        reset_stick();

        for (uint8_t i = 0; i < BUTTON_COUNT; ++i) {
            release_button(i);
        }

        for (auto &entry : touches_) {
            if (entry.second.kind == TouchKind::STICK
                || entry.second.kind == TouchKind::BUTTON) {
                entry.second.kind = TouchKind::IGNORE;
            }
        }
    }

    void VirtualGamepad::release_touch(const TouchState &touch) {
        switch (touch.kind) {
            case TouchKind::GEAR:
                gear_held_ = false;
                gear_touch_ = -1;
                break;
            case TouchKind::STICK:
                reset_stick();
                break;
            case TouchKind::BUTTON:
                release_button(touch.button);
                break;
            default:
                break;
        }
    }
}  // namespace ms
