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

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <optional>
#include <sstream>
#include <tuple>
#include <utility>
#include <vector>

#include "../Audio/Audio.h"
#include "../Character/Player.h"
#include "../Configuration.h"
#include "../Constants.h"
#include "../Gameplay/Stage.h"
#include "../Graphics/VectorPainter.h"
#include "../Net/PacketProcessor.h"
#include "../Net/Packets/PlayerPackets.h"
#include "Cursor.h"
#include "Gamepad.h"
#include "KeyConfig.h"
#include "NativeChat.h"
#include "QuickSlots.h"
#include "UI.h"
#include "UIStateGame.h"
#include "UIStrings.h"
#include "Window.h"

namespace ms {
    namespace {
        // Row markers for the pad's own keymap ids (156-197). Not real key types; the server only
        // treats type 1 as a skill and stores anything else verbatim.
        constexpr uint8_t kLayoutRowType = 10;
        constexpr uint8_t kStyleRowType = 11;
        constexpr uint8_t kSettingsRowType = 12;

        // Per-character layout/style settings pack "characterid:value|characterid:value|...".
        std::string character_setting_get(const std::string &stored, int32_t cid) {
            const std::string key = std::to_string(cid);

            size_t start = 0;

            while (start < stored.size()) {
                size_t end = stored.find('|', start);

                if (end == std::string::npos) {
                    end = stored.size();
                }

                const std::string block = stored.substr(start, end - start);
                const size_t colon = block.find(':');

                if (colon != std::string::npos
                    && block.substr(0, colon) == key) {
                    return block.substr(colon + 1);
                }

                start = end + 1;
            }

            return {};
        }

        std::string character_setting_set(const std::string &stored,
                                          int32_t cid,
                                          const std::string &value) {
            const std::string key = std::to_string(cid);
            std::string out;
            bool replaced = false;
            size_t start = 0;

            while (start < stored.size()) {
                size_t end = stored.find('|', start);

                if (end == std::string::npos) {
                    end = stored.size();
                }

                const std::string block = stored.substr(start, end - start);
                const size_t colon = block.find(':');

                if (colon != std::string::npos
                    && block.substr(0, colon) == key) {
                    if (!value.empty()) {
                        out += key + ':' + value + '|';
                    }

                    replaced = true;
                } else if (!block.empty()) {
                    out += block + '|';
                }

                start = end + 1;
            }

            if (!replaced && !value.empty()) {
                out += key + ':' + value + '|';
            }

            if (!out.empty() && out.back() == '|') {
                out.pop_back();
            }

            return out;
        }

        // The status bar's art is 120 tall in interface units and wears the quick-slot strip along
        // its bottom; every control stays above this line.
        constexpr int16_t kStatusBarHeight = 120;

        constexpr int16_t kClockTop = 60;
        constexpr int16_t kClockInset = 8;
        constexpr int16_t kClockWidth = 148;
        constexpr int16_t kClockHeight = 46;
        constexpr int16_t kClockLatencyGap = 10;
        // Fixed room for the latency readout so its digits changing never shifts the time or box.
        constexpr int16_t kClockLatencySlotWidth = 58;

        constexpr int16_t kStickFromLeft = 100;
        // The native chat window is 174 units tall against the lower-left corner, so the whole
        // stick (ring plus hit padding) has to sit above that band or the chat claims the touch.
        constexpr int16_t kStickAboveBar = 138;
        constexpr int16_t kStickRadius = 64;
        constexpr int16_t kRightStickFromLeft = 650;
        constexpr int16_t kRightStickAboveBar = 88;
        constexpr float kStickKnob = 0.45f;
        constexpr float kStickReach = 0.55f;

        constexpr int16_t kHitPadding = 6;
        constexpr int16_t kButtonRadius = 23;
        constexpr float kMaxScale = 2.0f;
        constexpr int kSizeMinPercent = 100;
        constexpr int kSizeMaxPercent = 200;
        constexpr int kClockLongPressMs = 500;
        constexpr int kClockDoubleTapMs = 220;
        constexpr int kClockDragThreshold = 8;
        constexpr int kEditDragThreshold = 8;
        constexpr float kPopupWidth = 176.0f;
        constexpr float kPopupHeight = 150.0f;
        constexpr float kMinOpacity = 0.2f;
        constexpr float kDefaultClockOpacity = 0.5f;
        constexpr float kSliderBarWidth = 120.0f;
        constexpr float kSliderBarHeight = 38.0f;
        constexpr float kSliderBarGap = 6.0f;
        constexpr float kEditHideToggleHeight = 32.0f;

        struct ButtonLayout {
            int16_t x;
            int16_t above_bar;
            bool from_right;
        };

        // D-pad, L1/L2, R1/R2, then the face cluster X, Y, A, B, Select, and the four screen-only
        // buttons 1..4. Everything sits above the status bar and clear of the quick-slot strip,
        // the minimap and the chat band. Every button shares the R3 disc radius; the popup's size
        // slider scales individual controls up from it.
        constexpr ButtonLayout kButtonLayouts[VirtualGamepad::BUTTON_COUNT] = {
            {275, 168, false},  // D-Pad Up
            {309, 134, false},  // D-Pad Right
            {275, 100, false},  // D-Pad Down
            {241, 134, false},  // D-Pad Left
            {392, 186, false},  // L1
            {392, 116, false},  // L2
            {105, 269, true},   // R1
            {39, 269, true},    // R2
            {187, 124, true},   // X
            {105, 184, true},   // Y
            {105, 72, true},    // A
            {39, 129, true},    // B
            {39, 191, true},    // Select
            {165, 351, true},   // Start
            {392, 243, false},  // L3
            {650, 204, false},  // R3
            {492, 330, false},  // View
            {478, 162, false},  // Pad 1
            {542, 162, false},  // Pad 2
            {478, 98, false},   // Pad 3
            {542, 98, false},   // Pad 4
        };

        // What a character that has never saved a layout of its own starts with, in offsets from
        // the table above and the stick constants: the controls sit low against the status bar and
        // pushed out towards the screen sides. Stored as offsets so characters with a saved layout
        // of their own do not move when this changes.
        constexpr int16_t kInitialLayoutOffsets[][2] = {
            { -158, 2 },    // D-Pad Up
            { -136, -7 },   // D-Pad Right
            { -152, 4 },    // D-Pad Down
            { -170, 7 },    // D-Pad Left
            { -328, -79 },  // L1
            { -271, -127 }, // L2
            { -74, -19 },   // R1
            { -106, 71 },   // R2
            { 45, 43 },     // X
            { 6, 37 },      // Y
            { 33, 66 },     // A
            { -3, 37 },     // B
            { -8, -20 },    // Select
            { 39, 146 },    // Left Stick
            { -80, -36 },   // Start
            { -193, 32 },   // L3
            { 114, 39 },    // R3
            { 51, 42 },     // Right Stick
            { 8, -2 },      // Clock
            { -241, 263 },  // View
            { -168, 171 },  // Pad 1
            { -153, 172 },  // Pad 2
            { -21, 97 },    // Pad 3
            { -13, 92 },    // Pad 4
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
            GamepadConfig::Slot::START,
            GamepadConfig::Slot::LS_PRESS,
            GamepadConfig::Slot::RS_PRESS,
            GamepadConfig::Slot::DPAD_UP,  // View has its own action, never a slot
            GamepadConfig::Slot::PAD1,
            GamepadConfig::Slot::PAD2,
            GamepadConfig::Slot::PAD3,
            GamepadConfig::Slot::PAD4,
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
            GLFMKeyCodeGamepadStart,
            GLFMKeyCodeGamepadLeftStick,
            GLFMKeyCodeGamepadRightStick,
            0,  // View has its own action, never a key
            0,  // Pad 1..4 have no place on a physical controller, only the screen presses them
            0,
            0,
            0,
        };

        const auto &kButtonLabels = UIStrings::Gamepad::BUTTON_LABELS;
        const auto &kButtonBadgeLabels = UIStrings::Gamepad::BUTTON_BADGE_LABELS;
        const auto &kStickDirLabels = UIStrings::Gamepad::STICK_DIR_LABELS;
        constexpr int16_t kStickDirRimInset = 8;
        constexpr int16_t kStickDirFadeMs = 160;
        constexpr int16_t kStickDirDx[4] = { 0, 1, 0, -1 };
        constexpr int16_t kStickDirDy[4] = { -1, 0, 1, 0 };
        constexpr GamepadConfig::Slot kStickDirSlots[2][4] = {
            { GamepadConfig::Slot::LS_UP,
              GamepadConfig::Slot::LS_RIGHT,
              GamepadConfig::Slot::LS_DOWN,
              GamepadConfig::Slot::LS_LEFT },
            { GamepadConfig::Slot::RS_UP,
              GamepadConfig::Slot::RS_RIGHT,
              GamepadConfig::Slot::RS_DOWN,
              GamepadConfig::Slot::RS_LEFT },
        };

        bool is_direction_mapping(const Keyboard::Mapping &mapping) {
            if (mapping.type != KeyType::Id::ACTION) {
                return false;
            }

            return mapping.action == KeyAction::Id::UP
                   || mapping.action == KeyAction::Id::DOWN
                   || mapping.action == KeyAction::Id::LEFT
                   || mapping.action == KeyAction::Id::RIGHT;
        }

        bool is_system_mapping(const Keyboard::Mapping &mapping) {
            return mapping.type == KeyType::Id::MENU
                   || mapping.type == KeyType::Id::ACTION
                   || mapping.type == KeyType::Id::FACE;
        }

        const Text::Font kLabelFonts[VirtualGamepad::BUTTON_COUNT] = {
            Text::Font::A22B,  // D-Pad Up
            Text::Font::A22B,  // D-Pad Right
            Text::Font::A22B,  // D-Pad Down
            Text::Font::A22B,  // D-Pad Left
            Text::Font::A22B,  // L1
            Text::Font::A22B,  // L2
            Text::Font::A22B,  // R1
            Text::Font::A22B,  // R2
            Text::Font::A22B,  // X
            Text::Font::A22B,  // Y
            Text::Font::A22B,  // A
            Text::Font::A22B,  // B
            Text::Font::A15B,  // Selct
            Text::Font::A15B,  // Start
            Text::Font::A22B,  // L3
            Text::Font::A22B,  // R3
            Text::Font::A15B,  // View
            Text::Font::A22B,  // Pad 1
            Text::Font::A22B,  // Pad 2
            Text::Font::A22B,  // Pad 3
            Text::Font::A22B,  // Pad 4
        };

        constexpr float kPi = 3.14159265358979323846f;

        constexpr Color rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
            return Color(r, g, b, a);
        }

        // The login form's blue-and-white palette (NativeLogin.java): porcelain faces with a
        // slate-blue frame, white rules, and blue ink that turns white when pressed.
        const Color kRim = rgba(29, 111, 166);           // #1D6FA6, primary edge
        const Color kRule = rgba(234, 244, 251);         // #EAF4FB, ice white
        const Color kFace = rgba(243, 246, 249);         // #F3F6F9, porcelain
        const Color kPressedFace = rgba(46, 143, 208);   // #2E8FD0, primary blue
        const Color kGlow = rgba(158, 216, 255);         // #9ED8FF, pressed glow
        const Color kGlyph = rgba(0, 102, 171);          // #0066AB, Color::ENDEAVOUR ink
        const Color kStickFill = rgba(29, 78, 115);      // #1D4E73, deep blue well
        const Color kHintPlate = rgba(29, 79, 115, 200); // #1D4F73, hint backing
        const Color kTrack = rgba(201, 211, 220);        // #C9D3DC, slider track
        const Color kSky = rgba(99, 190, 242);           // #63BEF2, slider fill

        void fill_rect(float left, float top, float right, float bottom, const Color &color) {
            if (right <= left || bottom <= top || color.a() <= 0.0f) {
                return;
            }

            VectorPainter::rect(left, top, right, bottom, color);
        }

        bool inside_circle(Point<int16_t> pos, Point<int16_t> center, int32_t radius) {
            const int32_t dx = static_cast<int32_t>(pos.x()) - center.x();
            const int32_t dy = static_cast<int32_t>(pos.y()) - center.y();

            return dx * dx + dy * dy <= radius * radius;
        }

        bool in_game() {
            return UI::get().get_state_type() == typeid(UIStateGame)
                   && !Window::get().is_loading();
        }

        void fill_diamond(float cx, float cy, float dx, float dy, const Color &color) {
            const VectorPainter::Vec2 corners[4] = {
                { cx, cy - dy },
                { cx + dx, cy },
                { cx, cy + dy },
                { cx - dx, cy },
            };
            VectorPainter::polygon(corners, 4, color);
        }

        // A blue-and-white disc: a slate-blue rim with a white rule and four studs, a porcelain
        // face that turns sky blue while pressed, and a light blue glow around it.
        void draw_disc(float cx, float cy, float r, bool pressed, float opacity = 1.0f) {
            VectorPainter::circle(cx, cy, r, VectorPainter::fade(kRim, opacity));
            VectorPainter::ring(cx, cy, r * 0.91f, r * 0.06f,
                                VectorPainter::fade(kRule, opacity));
            VectorPainter::circle(cx,
                                  cy,
                                  r * 0.84f,
                                  VectorPainter::fade(pressed ? kPressedFace : kFace,
                                                      opacity));

            for (int i = 0; i < 4; ++i) {
                const float angle = kPi * 0.25f + static_cast<float>(i) * kPi * 0.5f;
                fill_diamond(cx + std::cos(angle) * r * 0.955f,
                             cy + std::sin(angle) * r * 0.955f,
                             r * 0.07f,
                             r * 0.07f,
                             VectorPainter::fade(kRule, opacity));
            }

            if (pressed) {
                VectorPainter::ring(cx, cy, r * 1.10f, r * 0.08f,
                                    VectorPainter::fade(kGlow, 0.70f * opacity));
                VectorPainter::ring(cx, cy, r * 1.20f, r * 0.06f,
                                    VectorPainter::fade(kGlow, 0.25f * opacity));
            }
        }

        void draw_dpad_arrow(float cx, float cy, int direction, float r, const Color &color) {
            static constexpr float kDirections[4][2] = {
                { 0.0f, -1.0f },  // up
                { 1.0f, 0.0f },   // right
                { 0.0f, 1.0f },   // down
                { -1.0f, 0.0f },  // left
            };
            const float dx = kDirections[direction][0];
            const float dy = kDirections[direction][1];
            const float px = -dy;
            const float py = dx;
            const float size = r * 0.5f;
            const VectorPainter::Vec2 points[3] = {
                { cx + dx * size, cy + dy * size },
                { cx - dx * size * 0.55f + px * size * 0.8f,
                  cy - dy * size * 0.55f + py * size * 0.8f },
                { cx - dx * size * 0.55f - px * size * 0.8f,
                  cy - dy * size * 0.55f - py * size * 0.8f },
            };
            VectorPainter::polygon(points, 3, color);
        }

        void draw_clock_panel(float cx,
                              float cy,
                              float half_w,
                              float half_h,
                              bool lit,
                              float opacity) {
            if (opacity <= 0.0f) {
                return;
            }

            const float left = cx - half_w;
            const float top = cy - half_h;
            const float right = cx + half_w;
            const float bottom = cy + half_h;

            VectorPainter::rect(left, top, right, bottom,
                                VectorPainter::fade(kRim, opacity));
            VectorPainter::rect(left + 1.5f,
                                top + 1.5f,
                                right - 1.5f,
                                bottom - 1.5f,
                                VectorPainter::fade(lit ? kGlow : kRule, opacity));
            VectorPainter::rect(left + 3.5f,
                                top + 3.5f,
                                right - 3.5f,
                                bottom - 3.5f,
                                VectorPainter::fade(kFace, opacity));
        }

        void draw_stick(Point<int16_t> base,
                        Point<int16_t> knob,
                        float r,
                        bool held,
                        float opacity = 1.0f) {
            const float bx = static_cast<float>(base.x());
            const float by = static_cast<float>(base.y());

            VectorPainter::circle(bx,
                                  by,
                                  r,
                                  VectorPainter::fade(kStickFill,
                                                      (held ? 0.45f : 0.28f) * opacity));
            VectorPainter::ring(bx, by, r, r * 0.07f, VectorPainter::fade(kRim, opacity));
            VectorPainter::ring(bx, by, r * 0.955f, r * 0.025f,
                                VectorPainter::fade(kRule, 0.90f * opacity));

            for (int i = 0; i < 8; ++i) {
                const float angle = static_cast<float>(i) * kPi * 0.25f;
                const float ux = std::cos(angle);
                const float uy = std::sin(angle);
                const float ox = bx + ux * r * 0.82f;
                const float oy = by + uy * r * 0.82f;
                const float d = r * ((i % 2) ? 0.035f : 0.06f);
                const VectorPainter::Vec2 notch[4] = {
                    { ox + ux * d * 1.6f, oy + uy * d * 1.6f },
                    { ox - uy * d, oy + ux * d },
                    { ox - ux * d * 1.6f, oy - uy * d * 1.6f },
                    { ox + uy * d, oy - ux * d },
                };
                VectorPainter::polygon(notch, 4,
                                       VectorPainter::fade(kRule, 0.85f * opacity));
            }

            const float kx = static_cast<float>(knob.x());
            const float ky = static_cast<float>(knob.y());
            const float kr = r * kStickKnob;

            draw_disc(kx, ky, kr, held, opacity);
            fill_diamond(kx, ky, kr * 0.32f, kr * 0.32f,
                         VectorPainter::fade(held ? kRule : kRim, opacity));
        }
    }  // namespace

    VirtualGamepad::VirtualGamepad() {
        for (size_t i = 0; i < BUTTON_COUNT; ++i) {
            label_normal_[i] = Text(kLabelFonts[i],
                                    Text::Alignment::CENTER,
                                    Color::Name::ENDEAVOUR,
                                    kButtonLabels[i]);
            label_hot_[i] = Text(kLabelFonts[i],
                                 Text::Alignment::CENTER,
                                 Color::Name::WHITE,
                                 kButtonLabels[i]);
            button_badges_[i] = StrokeOutlinedText(
                Text::Font::A11M,
                Text::Font::A11M_OUTLINE,
                Text::Alignment::CENTER,
                Color::Name::WHITE,
                Color::Name::ENDEAVOUR);
            button_badges_[i].change_text(kButtonBadgeLabels[i]);
        }

        for (size_t i = 0; i < stick_arrows_.size(); ++i) {
            stick_arrows_[i] = Text(Text::Font::A13B,
                                    Text::Alignment::CENTER,
                                    Color::Name::ENDEAVOUR,
                                    kStickDirLabels[i]);
        }

        edit_hint_ = Text(Text::Font::A15B,
                          Text::Alignment::CENTER,
                          Color::Name::WHITE,
                          UIStrings::Gamepad::EDIT_HINT);
        edit_hide_toggle_ = Text(Text::Font::A13B,
                                 Text::Alignment::CENTER,
                                 Color::Name::ENDEAVOUR,
                                 UIStrings::Gamepad::HIDE_ALL);
        clock_date_ = StrokeOutlinedText(Text::Font::A13B,
                                         Text::Font::A13B_OUTLINE,
                                         Text::Alignment::CENTER,
                                         Color::Name::TUNA,
                                         Color::Name::WHITE);
        clock_time_ = StrokeOutlinedText(Text::Font::A15B,
                                         Text::Font::A15B_OUTLINE,
                                         Text::Alignment::LEFT,
                                         Color::Name::ENDEAVOUR,
                                         Color::Name::WHITE);
        clock_latency_ = StrokeOutlinedText(Text::Font::A15B,
                                            Text::Font::A15B_OUTLINE,
                                            Text::Alignment::LEFT,
                                            Color::Name::ENDEAVOUR,
                                            Color::Name::TUNA);
        popup_title_ = Text(Text::Font::A13B,
                            Text::Alignment::LEFT,
                            Color::Name::ENDEAVOUR,
                            UIStrings::WindowTitle::GAMEPAD_SETTINGS);
        popup_toggle_ = Text(Text::Font::A13B,
                             Text::Alignment::CENTER,
                             Color::Name::ENDEAVOUR,
                             UIStrings::Gamepad::TOGGLE_SHOWN);
        popup_unbind_ = Text(Text::Font::A13B,
                             Text::Alignment::CENTER,
                             Color::Name::ENDEAVOUR,
                             UIStrings::Gamepad::UNBIND);
        popup_dirs_toggle_ = Text(Text::Font::A13B,
                                  Text::Alignment::CENTER,
                                  Color::Name::ENDEAVOUR,
                                  UIStrings::Gamepad::HIDE_DIRS_ON);
        popup_opacity_ = Text(Text::Font::A13B,
                              Text::Alignment::LEFT,
                              Color::Name::TUNA,
                              std::string(UIStrings::Gamepad::OPACITY_PREFIX) + "100%");
        popup_size_ = Text(Text::Font::A13B,
                           Text::Alignment::LEFT,
                           Color::Name::TUNA,
                           std::string(UIStrings::Gamepad::SIZE_PREFIX) + "100%");
        clock_alpha_label_ = Text(Text::Font::A11B,
                                  Text::Alignment::CENTER,
                                  Color::Name::ENDEAVOUR,
                                  std::string(UIStrings::Gamepad::CLOCK_ALPHA_PREFIX) + "50%");
        bgm_volume_label_ = Text(Text::Font::A11B,
                                 Text::Alignment::CENTER,
                                 Color::Name::ENDEAVOUR,
                                 std::string(UIStrings::Gamepad::BGM_VOLUME_PREFIX) + "50%");
        sfx_volume_label_ = Text(Text::Font::A11B,
                                 Text::Alignment::CENTER,
                                 Color::Name::ENDEAVOUR,
                                 std::string(UIStrings::Gamepad::SFX_VOLUME_PREFIX) + "50%");
        default_bgm_volume_ = std::min<uint8_t>(Setting<BGMVolume>::get().load(), 100);
        default_sfx_volume_ = std::min<uint8_t>(Setting<SFXVolume>::get().load(), 100);
        bgm_volume_ = default_bgm_volume_;
        sfx_volume_ = default_sfx_volume_;
        reset_style();
        refresh_clock();
        clock_time_slot_width_ = clock_time_.width();
        refresh_latency();
        load_layout(Setting<VirtualGamepadLayout>::get().load());
        load_style(Setting<VirtualGamepadStyle>::get().load());
        update_clock_alpha_text();
        update_audio_texts();
        update_edit_hide_text();
    }

    void VirtualGamepad::refresh_clock() {
        const std::time_t now = std::time(nullptr);

        if (now == clock_last_tick_) {
            return;
        }

        clock_last_tick_ = now;

        std::tm local{};
        localtime_r(&now, &local);

        char date[16];
        char time[16];
        std::strftime(date, sizeof date, "%Y-%m-%d", &local);
        std::strftime(time, sizeof time, "%H:%M:%S", &local);

        if (clock_date_text_ != date) {
            clock_date_text_ = date;
            clock_date_.change_text(clock_date_text_);
        }

        if (clock_time_text_ != time) {
            clock_time_text_ = time;
            clock_time_.change_text(clock_time_text_);
        }
    }

    void VirtualGamepad::refresh_latency() {
        const int32_t ms = PacketProcessor::get().latency_ms();

        if (ms == clock_latency_ms_) {
            return;
        }

        clock_latency_ms_ = ms;
        clock_latency_text_ = ms >= 0 ? std::to_string(ms) + "ms" : "--";

        Color::Name color = Color::Name::ENDEAVOUR;

        if (ms >= 0) {
            if (ms < 50) {
                color = Color::Name::GREEN;
            } else if (ms < 100) {
                color = Color::Name::YELLOW;
            } else {
                color = Color::Name::RED;
            }
        }

        clock_latency_.change_text(clock_latency_text_);
        clock_latency_.change_color(color);
    }

    VirtualGamepad::Geometry VirtualGamepad::base_geometry() const {
        const int16_t width = Constants::Constants::get().get_ui_viewwidth();
        const int16_t height = Constants::Constants::get().get_ui_viewheight();
        const int16_t bar_top = static_cast<int16_t>(height - kStatusBarHeight);

        Geometry g;
        g.clock = Point<int16_t>(
            static_cast<int16_t>(width - kClockInset - kClockWidth / 2),
            static_cast<int16_t>(kClockTop + kClockHeight / 2));
        g.stick = Point<int16_t>(kStickFromLeft,
                                 static_cast<int16_t>(bar_top - kStickAboveBar));
        g.stick_radius = kStickRadius;
        g.right_stick = Point<int16_t>(kRightStickFromLeft,
                                       static_cast<int16_t>(bar_top - kRightStickAboveBar));
        g.right_stick_radius = kStickRadius;

        for (size_t i = 0; i < BUTTON_COUNT; ++i) {
            const int16_t x = kButtonLayouts[i].from_right
                                  ? static_cast<int16_t>(width - kButtonLayouts[i].x)
                                  : kButtonLayouts[i].x;
            g.buttons[i].center = Point<int16_t>(
                x, static_cast<int16_t>(bar_top - kButtonLayouts[i].above_bar));
            g.buttons[i].radius = kButtonRadius;
        }

        return g;
    }

    Point<int16_t> VirtualGamepad::clamp_center(Point<int16_t> center, int16_t radius) const {
        const int16_t width = Constants::Constants::get().get_ui_viewwidth();
        const int16_t height = Constants::Constants::get().get_ui_viewheight();
        const int16_t min_x = std::min(radius, static_cast<int16_t>(width / 2));
        const int16_t min_y = std::min(radius, static_cast<int16_t>(height / 2));
        const int16_t max_x = std::max(min_x, static_cast<int16_t>(width - radius));
        const int16_t max_y = std::max(min_y, static_cast<int16_t>(height - radius));

        center.set_x(std::clamp(center.x(), min_x, max_x));
        center.set_y(std::clamp(center.y(), min_y, max_y));

        return center;
    }

    Point<int16_t> VirtualGamepad::clamp_box(Point<int16_t> center,
                                             int16_t half_width,
                                             int16_t half_height) const {
        const int16_t width = Constants::Constants::get().get_ui_viewwidth();
        const int16_t height = Constants::Constants::get().get_ui_viewheight();
        const int16_t min_x = std::min(half_width, static_cast<int16_t>(width / 2));
        const int16_t min_y = std::min(half_height, static_cast<int16_t>(height / 2));
        const int16_t max_x = std::max(min_x, static_cast<int16_t>(width - half_width));
        const int16_t max_y = std::max(min_y, static_cast<int16_t>(height - half_height));

        center.set_x(std::clamp(center.x(), min_x, max_x));
        center.set_y(std::clamp(center.y(), min_y, max_y));

        return center;
    }

    VirtualGamepad::Geometry VirtualGamepad::geometry() const {
        const Geometry base = base_geometry();

        Geometry g = base;
        g.clock = clamp_box(base.clock + offsets_[CONTROL_CLOCK],
                            kClockWidth / 2,
                            kClockHeight / 2);
        g.stick_radius = control_radius(CONTROL_LEFT_STICK);
        g.right_stick_radius = control_radius(CONTROL_RIGHT_STICK);
        g.stick = clamp_center(base.stick + offsets_[CONTROL_LEFT_STICK], g.stick_radius);
        g.right_stick = clamp_center(base.right_stick + offsets_[CONTROL_RIGHT_STICK],
                                     g.right_stick_radius);

        for (size_t i = 0; i < BUTTON_COUNT; ++i) {
            const uint8_t control = layout_control(static_cast<ButtonIndex>(i));
            g.buttons[i].radius = control_radius(control);
            g.buttons[i].center = clamp_center(base.buttons[i].center + offsets_[control],
                                               g.buttons[i].radius);
        }

        return g;
    }

    uint8_t VirtualGamepad::layout_control(ButtonIndex button) {
        switch (button) {
            case BTN_START:
                return CONTROL_START;
            case BTN_L3:
                return CONTROL_L3;
            case BTN_R3:
                return CONTROL_R3;
            case BTN_VIEW:
                return CONTROL_VIEW;
            case BTN_PAD1:
                return CONTROL_BUTTON1;
            case BTN_PAD2:
                return CONTROL_BUTTON2;
            case BTN_PAD3:
                return CONTROL_BUTTON3;
            case BTN_PAD4:
                return CONTROL_BUTTON4;
            default:
                return static_cast<uint8_t>(button);
        }
    }

    int VirtualGamepad::button_for_control(int control) {
        switch (control) {
            case CONTROL_START:
                return BTN_START;
            case CONTROL_L3:
                return BTN_L3;
            case CONTROL_R3:
                return BTN_R3;
            case CONTROL_VIEW:
                return BTN_VIEW;
            case CONTROL_BUTTON1:
                return BTN_PAD1;
            case CONTROL_BUTTON2:
                return BTN_PAD2;
            case CONTROL_BUTTON3:
                return BTN_PAD3;
            case CONTROL_BUTTON4:
                return BTN_PAD4;
            default:
                return control >= 0 && control < static_cast<int>(BTN_SELECT) + 1
                           ? control
                           : -1;
        }
    }

    bool VirtualGamepad::is_bindable_button(int button) {
        return button >= 0 && button < static_cast<int>(BUTTON_COUNT)
               && button != static_cast<int>(BTN_VIEW);
    }

    uint8_t VirtualGamepad::layout_key(int control) {
        if (control == CONTROL_VIEW) {
            return VIEW_LAYOUT_KEY;
        }

        if (control >= CONTROL_BUTTON1) {
            return static_cast<uint8_t>(EXTRA_LAYOUT_FIRST_KEY
                                        + (control - CONTROL_BUTTON1));
        }

        return static_cast<uint8_t>(LAYOUT_FIRST_KEY + control);
    }

    uint8_t VirtualGamepad::style_key(int control) {
        if (control == CONTROL_VIEW) {
            return VIEW_STYLE_KEY;
        }

        if (control >= CONTROL_BUTTON1) {
            return static_cast<uint8_t>(EXTRA_STYLE_FIRST_KEY
                                        + (control - CONTROL_BUTTON1));
        }

        return static_cast<uint8_t>(STYLE_FIRST_KEY + control);
    }

    int VirtualGamepad::layout_control_for_key(int32_t key) {
        if (key == VIEW_LAYOUT_KEY) {
            return CONTROL_VIEW;
        }

        if (key >= LAYOUT_FIRST_KEY && key < STYLE_FIRST_KEY) {
            return key - LAYOUT_FIRST_KEY;
        }

        if (key >= EXTRA_LAYOUT_FIRST_KEY && key < EXTRA_STYLE_FIRST_KEY) {
            return CONTROL_BUTTON1 + (key - EXTRA_LAYOUT_FIRST_KEY);
        }

        return -1;
    }

    int VirtualGamepad::style_control_for_key(int32_t key) {
        if (key == VIEW_STYLE_KEY) {
            return CONTROL_VIEW;
        }

        if (key >= STYLE_FIRST_KEY && key < GamepadConfig::PAD_FIRST_KEY) {
            return key - STYLE_FIRST_KEY;
        }

        if (key >= EXTRA_STYLE_FIRST_KEY && key < KEYMAP_END) {
            return CONTROL_BUTTON1 + (key - EXTRA_STYLE_FIRST_KEY);
        }

        return -1;
    }

    bool VirtualGamepad::owns_keymap_row(int32_t key) {
        return (key >= VISIBILITY_KEY && key < LAYOUT_FIRST_KEY)
               || layout_control_for_key(key) >= 0
               || style_control_for_key(key) >= 0;
    }

    bool VirtualGamepad::is_popup_control(int control) const {
        return control >= 0 && control < CONTROL_COUNT && control != CONTROL_CLOCK;
    }

    bool VirtualGamepad::control_hidden(int control) const {
        return control >= 0 && control < CONTROL_COUNT && hidden_[control]
               && !reveal_all_;
    }

    int VirtualGamepad::stick_index_for_control(int control) {
        if (control == CONTROL_LEFT_STICK) {
            return 0;
        }

        if (control == CONTROL_RIGHT_STICK) {
            return 1;
        }

        return -1;
    }

    bool VirtualGamepad::is_stick_dir_popup(int control) {
        return control >= STICK_DIR_POPUP_BASE && control < STICK_DIR_POPUP_END;
    }

    const char *VirtualGamepad::control_name(int control) {
        static_assert(sizeof(UIStrings::Gamepad::CONTROL_NAMES)
                          / sizeof(UIStrings::Gamepad::CONTROL_NAMES[0])
                      == CONTROL_COUNT,
                      "controls 与文案表数量不一致");

        return control >= 0 && control < CONTROL_COUNT
                   ? UIStrings::Gamepad::CONTROL_NAMES[control]
                   : "";
    }

    Point<int16_t> VirtualGamepad::control_center(const Geometry &g, int control) const {
        if (is_stick_dir_popup(control)) {
            const int index = control - STICK_DIR_POPUP_BASE;
            return stick_dir_center(g, index / 4, index % 4);
        }

        if (control == CONTROL_LEFT_STICK) {
            return g.stick;
        }

        if (control == CONTROL_RIGHT_STICK) {
            return g.right_stick;
        }

        if (control == CONTROL_CLOCK) {
            return g.clock;
        }

        const int button = button_for_control(control);

        return button >= 0 ? g.buttons[button].center : g.clock;
    }

    int16_t VirtualGamepad::base_control_radius(int control) const {
        if (control == CONTROL_LEFT_STICK || control == CONTROL_RIGHT_STICK) {
            return kStickRadius;
        }

        const int button = button_for_control(control);

        return button >= 0 ? kButtonRadius : 0;
    }

    int16_t VirtualGamepad::control_radius(int control) const {
        const int16_t base = base_control_radius(control);

        if (base <= 0) {
            return 0;
        }

        const float scale =
            control >= 0 && control < CONTROL_COUNT ? scale_[control] : 1.0f;

        return static_cast<int16_t>(std::lround(static_cast<float>(base) * scale));
    }

    VirtualGamepad::PopupLayout VirtualGamepad::popup_layout(const Geometry &g) const {
        const int16_t width = Constants::Constants::get().get_ui_viewwidth();
        const int16_t height = Constants::Constants::get().get_ui_viewheight();
        const Point<int16_t> anchor = control_center(g, popup_control_);
        const bool stick_dir = is_stick_dir_popup(popup_control_);
        const float radius = stick_dir
                                 ? static_cast<float>(kButtonRadius)
                                 : static_cast<float>(base_control_radius(popup_control_));
        const int popup_button = button_for_control(popup_control_);
        const bool has_button = is_bindable_button(popup_button);
        const bool is_stick = stick_index_for_control(popup_control_) >= 0;
        const float extra = (has_button || is_stick) ? 30.0f : 0.0f;
        const float popup_height = stick_dir ? 78.0f : kPopupHeight + extra;

        float left = static_cast<float>(anchor.x()) + radius + 14.0f;

        if (left + kPopupWidth > static_cast<float>(width) - 4.0f) {
            left = static_cast<float>(anchor.x()) - radius - 14.0f - kPopupWidth;
        }

        if (left < 4.0f) {
            left = std::clamp(static_cast<float>(anchor.x()) - kPopupWidth * 0.5f,
                              4.0f,
                              static_cast<float>(width) - kPopupWidth - 4.0f);
        }

        const float top = std::clamp(static_cast<float>(anchor.y()) - popup_height * 0.5f,
                                     4.0f,
                                     static_cast<float>(height) - popup_height - 4.0f);

        PopupLayout p{};
        p.left = left;
        p.top = top;
        p.width = kPopupWidth;
        p.height = popup_height;
        if (stick_dir) {
            p.unbind_left = left + 12.0f;
            p.unbind_right = left + kPopupWidth - 12.0f;
            p.unbind_top = top + 34.0f;
            p.unbind_bottom = top + 58.0f;
            return p;
        }
        p.toggle_left = left + 12.0f;
        p.toggle_right = left + kPopupWidth - 12.0f;
        p.toggle_top = top + 34.0f;
        p.toggle_bottom = top + 58.0f;
        if (has_button) {
            p.unbind_left = left + 12.0f;
            p.unbind_right = left + kPopupWidth - 12.0f;
            p.unbind_top = top + 64.0f;
            p.unbind_bottom = top + 88.0f;
        }
        if (is_stick) {
            p.dirs_left = left + 12.0f;
            p.dirs_right = left + kPopupWidth - 12.0f;
            p.dirs_top = top + 64.0f;
            p.dirs_bottom = top + 88.0f;
        }
        p.slider_left = left + 16.0f;
        p.slider_right = left + kPopupWidth - 16.0f;
        p.slider_top = top + 84.0f + extra;
        p.slider_bottom = top + 94.0f + extra;
        p.size_slider_left = left + 16.0f;
        p.size_slider_right = left + kPopupWidth - 16.0f;
        p.size_slider_top = top + 125.0f + extra;
        p.size_slider_bottom = top + 135.0f + extra;

        return p;
    }

    VirtualGamepad::EditSlidersLayout VirtualGamepad::edit_sliders_layout(
        const Geometry &g) const {
        const int16_t width = Constants::Constants::get().get_ui_viewwidth();
        const int16_t height = Constants::Constants::get().get_ui_viewheight();
        const float clock_half_h = static_cast<float>(kClockHeight) * 0.5f;

        auto make_bar = [](float left, float top) {
            SliderBar bar{};
            bar.left = left;
            bar.top = top;
            bar.width = kSliderBarWidth;
            bar.height = kSliderBarHeight;
            bar.track_left = bar.left + 12.0f;
            bar.track_right = bar.left + bar.width - 12.0f;
            bar.track_top = bar.top + 22.0f;
            bar.track_bottom = bar.top + 30.0f;
            return bar;
        };

        float clock_top = static_cast<float>(g.clock.y()) + clock_half_h + 8.0f;

        if (clock_top + kSliderBarHeight > static_cast<float>(height) - 4.0f) {
            clock_top = static_cast<float>(g.clock.y()) - clock_half_h - 8.0f
                        - kSliderBarHeight;
        }

        clock_top = std::clamp(
            clock_top, 4.0f, static_cast<float>(height) - kSliderBarHeight - 4.0f);
        const float clock_left =
            std::clamp(static_cast<float>(g.clock.x()) - kSliderBarWidth * 0.5f,
                       4.0f,
                       static_cast<float>(width) - kSliderBarWidth - 4.0f);

        // The volume sliders sit fixed under the edit hint header at the top centre.
        const float hint_bottom = 10.0f + static_cast<float>(edit_hint_.height()) + 6.0f;
        const float volume_left =
            static_cast<float>(width) * 0.5f - kSliderBarWidth * 0.5f;
        const float bgm_top = hint_bottom + 8.0f;
        const float sfx_top = bgm_top + kSliderBarHeight + kSliderBarGap;

        EditSlidersLayout layout{};
        layout.clock = make_bar(clock_left, clock_top);
        layout.bgm = make_bar(volume_left, bgm_top);
        layout.sfx = make_bar(volume_left, sfx_top);

        layout.hide_all_left = volume_left;
        layout.hide_all_right = volume_left + kSliderBarWidth;
        layout.hide_all_top = sfx_top + kSliderBarHeight + kSliderBarGap;
        layout.hide_all_bottom = layout.hide_all_top + kEditHideToggleHeight;

        return layout;
    }

    void VirtualGamepad::select_control(int control) {
        if (control < 0 || control == CONTROL_CLOCK
            || control >= STICK_DIR_POPUP_END) {
            popup_control_ = -1;
            return;
        }

        popup_control_ = control;
        update_popup_texts();
    }

    void VirtualGamepad::close_popup() {
        popup_control_ = -1;
    }

    void VirtualGamepad::toggle_popup_hidden() {
        if (!is_popup_control(popup_control_)) {
            return;
        }

        hidden_[popup_control_] = !hidden_[popup_control_];
        update_popup_texts();
        update_edit_hide_text();
        save_style();
    }

    void VirtualGamepad::toggle_popup_hide_dirs() {
        const int stick = stick_index_for_control(popup_control_);
        if (stick < 0) {
            return;
        }

        stick_show_always_[stick] = !stick_show_always_[stick];
        update_popup_texts();
        save_style();
    }

    void VirtualGamepad::toggle_all_hidden() {
        const bool all_hidden = [this]() {
            for (int control = 0; control < CONTROL_COUNT; ++control) {
                if (is_popup_control(control) && !hidden_[control]) {
                    return false;
                }
            }

            return true;
        }();
        const bool target = !all_hidden;

        for (int control = 0; control < CONTROL_COUNT; ++control) {
            if (is_popup_control(control)) {
                hidden_[control] = target;
            }
        }

        if (is_popup_control(popup_control_)) {
            update_popup_texts();
        }

        update_edit_hide_text();
        save_style();
    }

    void VirtualGamepad::update_edit_hide_text() {
        bool all_hidden = true;

        for (int control = 0; control < CONTROL_COUNT; ++control) {
            if (is_popup_control(control) && !hidden_[control]) {
                all_hidden = false;
                break;
            }
        }

        edit_hide_toggle_.change_text(all_hidden ? UIStrings::Gamepad::SHOW_ALL
                                                 : UIStrings::Gamepad::HIDE_ALL);
        edit_hide_toggle_.change_color(all_hidden ? Color::Name::WHITE
                                                  : Color::Name::ENDEAVOUR);
    }

    void VirtualGamepad::clear_popup_binding() {
        if (is_stick_dir_popup(popup_control_)) {
            const int index = popup_control_ - STICK_DIR_POPUP_BASE;
            const GamepadConfig::Slot slot = kStickDirSlots[index / 4][index % 4];
            if (GamepadConfig::get().mapping(slot).type == KeyType::Id::NONE) {
                return;
            }

            GamepadConfig::get().commit(slot, Keyboard::Mapping());
            update_popup_texts();
            return;
        }

        if (!is_popup_control(popup_control_)) {
            return;
        }

        const int button = button_for_control(popup_control_);
        if (!is_bindable_button(button)) {
            return;
        }

        const GamepadConfig::Slot slot = kButtonSlots[button];
        if (GamepadConfig::get().mapping(slot).type == KeyType::Id::NONE) {
            return;
        }

        GamepadConfig::get().commit(slot, Keyboard::Mapping());
        update_popup_texts();
    }

    void VirtualGamepad::set_popup_opacity(const PopupLayout &layout, float x) {
        if (!is_popup_control(popup_control_)) {
            return;
        }

        const float span = layout.slider_right - layout.slider_left;
        const float t = span > 0.0f
                            ? std::clamp((x - layout.slider_left) / span, 0.0f, 1.0f)
                            : 0.0f;
        opacity_[popup_control_] = kMinOpacity + t * (1.0f - kMinOpacity);
        update_popup_texts();
    }

    void VirtualGamepad::set_popup_size(const PopupLayout &layout, float x) {
        if (!is_popup_control(popup_control_)) {
            return;
        }

        const float span = layout.size_slider_right - layout.size_slider_left;
        const float t = span > 0.0f
                            ? std::clamp((x - layout.size_slider_left) / span, 0.0f, 1.0f)
                            : 0.0f;
        scale_[popup_control_] = 1.0f + t * (kMaxScale - 1.0f);
        update_popup_texts();
    }

    void VirtualGamepad::set_clock_opacity(const SliderBar &bar, float x) {
        const float span = bar.track_right - bar.track_left;
        const float t = span > 0.0f
                            ? std::clamp((x - bar.track_left) / span, 0.0f, 1.0f)
                            : 0.0f;
        opacity_[CONTROL_CLOCK] = t;
        update_clock_alpha_text();
    }

    void VirtualGamepad::set_bgm_volume(const SliderBar &bar, float x) {
        const float span = bar.track_right - bar.track_left;
        const float t = span > 0.0f
                            ? std::clamp((x - bar.track_left) / span, 0.0f, 1.0f)
                            : 0.0f;
        const uint8_t volume =
            static_cast<uint8_t>(std::lround(t * 100.0f));

        if (volume == bgm_volume_) {
            return;
        }

        bgm_volume_ = volume;
        Setting<BGMVolume>::get().save(bgm_volume_);
        Music::set_bgmvolume(bgm_volume_);
        update_audio_texts();
    }

    void VirtualGamepad::set_sfx_volume(const SliderBar &bar, float x) {
        const float span = bar.track_right - bar.track_left;
        const float t = span > 0.0f
                            ? std::clamp((x - bar.track_left) / span, 0.0f, 1.0f)
                            : 0.0f;
        const uint8_t volume =
            static_cast<uint8_t>(std::lround(t * 100.0f));

        if (volume == sfx_volume_) {
            return;
        }

        sfx_volume_ = volume;
        Setting<SFXVolume>::get().save(sfx_volume_);
        Sound::set_sfxvolume(sfx_volume_);
        update_audio_texts();
    }

    void VirtualGamepad::apply_audio_settings() {
        Setting<BGMVolume>::get().save(bgm_volume_);
        Setting<SFXVolume>::get().save(sfx_volume_);
        Music::set_bgmvolume(bgm_volume_);
        Sound::set_sfxvolume(sfx_volume_);
        update_audio_texts();
    }

    void VirtualGamepad::reset_settings() {
        bgm_volume_ = default_bgm_volume_;
        sfx_volume_ = default_sfx_volume_;
        settings_loaded_ = false;
        apply_audio_settings();
    }

    void VirtualGamepad::update_audio_texts() {
        bgm_volume_label_.change_text(
            UIStrings::Gamepad::BGM_VOLUME_PREFIX
            + std::to_string(bgm_volume_) + "%");
        sfx_volume_label_.change_text(
            UIStrings::Gamepad::SFX_VOLUME_PREFIX
            + std::to_string(sfx_volume_) + "%");
    }

    void VirtualGamepad::save_audio_settings() const {
        Setting<BGMVolume>::get().save(bgm_volume_);
        Setting<SFXVolume>::get().save(sfx_volume_);
        Configuration::get().save();
        send_settings();
    }

    void VirtualGamepad::send_settings() const {
        if (character_id_ == 0) {
            return;
        }

        const uint32_t bits = static_cast<uint32_t>(bgm_volume_)
                              | (static_cast<uint32_t>(sfx_volume_) << 8);
        std::vector<std::tuple<KeyConfig::Key, KeyType::Id, int32_t>> rows;
        rows.emplace_back(KeyConfig::actionbyid(SETTINGS_KEY),
                          static_cast<KeyType::Id>(kSettingsRowType),
                          static_cast<int32_t>(bits));
        ChangeKeyMapPacket(rows).dispatch();
    }

    void VirtualGamepad::update_clock_alpha_text() {
        clock_alpha_label_.change_text(
            UIStrings::Gamepad::CLOCK_ALPHA_PREFIX
            + std::to_string(
                static_cast<int>(std::lround(opacity_[CONTROL_CLOCK] * 100.0f)))
            + "%");
    }

    void VirtualGamepad::update_popup_texts() {
        if (is_stick_dir_popup(popup_control_)) {
            const int index = popup_control_ - STICK_DIR_POPUP_BASE;
            const int stick = index / 4;
            const int dir = index % 4;
            popup_title_.change_text(
                std::string(stick == 0 ? UIStrings::Gamepad::STICK_LEFT_PREFIX
                                       : UIStrings::Gamepad::STICK_RIGHT_PREFIX)
                + kStickDirLabels[dir]);

            const bool bound =
                GamepadConfig::get()
                    .mapping(kStickDirSlots[stick][dir])
                    .type
                != KeyType::Id::NONE;
            popup_unbind_.change_color(bound ? Color::Name::ENDEAVOUR
                                             : Color::Name::DUSTYGRAY);
            return;
        }

        if (!is_popup_control(popup_control_)) {
            return;
        }

        popup_title_.change_text(std::string(control_name(popup_control_))
                                 + UIStrings::WindowTitle::GAMEPAD_CONTROL_SUFFIX);

        const bool hidden = hidden_[popup_control_];
        popup_toggle_.change_text(hidden ? UIStrings::Gamepad::TOGGLE_HIDDEN
                                         : UIStrings::Gamepad::TOGGLE_SHOWN);
        popup_toggle_.change_color(hidden ? Color::Name::WHITE : Color::Name::ENDEAVOUR);

        const int stick = stick_index_for_control(popup_control_);
        if (stick >= 0) {
            const bool hide_dirs = !stick_show_always_[stick];
            popup_dirs_toggle_.change_text(hide_dirs
                                               ? UIStrings::Gamepad::HIDE_DIRS_ON
                                               : UIStrings::Gamepad::HIDE_DIRS_OFF);
            popup_dirs_toggle_.change_color(hide_dirs ? Color::Name::ENDEAVOUR
                                                      : Color::Name::TUNA);
        }

        const int button = button_for_control(popup_control_);
        const bool bound = is_bindable_button(button)
                           && GamepadConfig::get().mapping(kButtonSlots[button]).type
                                  != KeyType::Id::NONE;
        popup_unbind_.change_color(bound ? Color::Name::ENDEAVOUR
                                         : Color::Name::DUSTYGRAY);
        popup_opacity_.change_text(
            UIStrings::Gamepad::OPACITY_PREFIX
            + std::to_string(static_cast<int>(std::lround(opacity_[popup_control_] * 100.0f)))
            + "%");
        popup_size_.change_text(
            UIStrings::Gamepad::SIZE_PREFIX
            + std::to_string(static_cast<int>(std::lround(scale_[popup_control_] * 100.0f)))
            + "%");
    }

    void VirtualGamepad::reset_layout() {
        offsets_.fill(Point<int16_t>(0, 0));
    }

    void VirtualGamepad::reset_style() {
        hidden_.fill(false);
        opacity_.fill(1.0f);
        scale_.fill(1.0f);
        opacity_[CONTROL_CLOCK] = kDefaultClockOpacity;
        stick_show_always_.fill(false);
    }

    void VirtualGamepad::select_character(int32_t cid) {
        if (cid == character_id_) {
            return;
        }

        character_id_ = cid;
        server_rows_ = 0;
        settings_loaded_ = false;
        visible_ = false;
        view_mode_ = false;
        reveal_all_ = false;
        clock_tap_pending_ = false;
        clock_double_candidate_ = false;
        clock_has_last_tap_ = false;
        clear_view_tooltip();
        stick_dir_fade_.fill(0.0f);
        reset_layout();
        reset_style();
        reset_settings();
        update_clock_alpha_text();
    }

    void VirtualGamepad::assign_key(int32_t key, uint8_t type, int32_t action) {
        if (key == VISIBILITY_KEY) {
            visible_ = type != 0 && (action & 1) != 0;
            return;
        }

        if (key == SETTINGS_KEY) {
            if (type == 0) {
                return;
            }

            settings_loaded_ = true;
            const uint32_t bits = static_cast<uint32_t>(action);
            bgm_volume_ = static_cast<uint8_t>(
                std::min<uint32_t>(bits & 0xFFu, 100u));
            sfx_volume_ = static_cast<uint8_t>(
                std::min<uint32_t>((bits >> 8) & 0xFFu, 100u));
            apply_audio_settings();
            return;
        }

        const int layout_control = layout_control_for_key(key);
        if (layout_control >= 0) {
            if (key == VIEW_LAYOUT_KEY) {
                server_rows_ = 0;
            }

            const int control = layout_control;

            if (control < 0 || control >= CONTROL_COUNT) {
                return;
            }

            if (type == 0) {
                offsets_[control] = Point<int16_t>(0, 0);
                return;
            }

            ++server_rows_;
            const uint32_t bits = static_cast<uint32_t>(action);
            offsets_[control] = Point<int16_t>(
                static_cast<int16_t>(bits & 0xFFFFu),
                static_cast<int16_t>((bits >> 16) & 0xFFFFu));
            return;
        }

        const int style_control = style_control_for_key(key);
        if (style_control >= 0) {
            const int control = style_control;

            if (control < 0 || control >= CONTROL_COUNT) {
                return;
            }

            if (type == 0) {
                if (control == CONTROL_CLOCK) {
                    opacity_[CONTROL_CLOCK] = kDefaultClockOpacity;
                    update_clock_alpha_text();
                } else {
                    hidden_[control] = false;
                    opacity_[control] = 1.0f;
                    scale_[control] = 1.0f;
                    const int stick = stick_index_for_control(control);
                    if (stick >= 0) {
                        stick_show_always_[stick] = false;
                    }
                }
                return;
            }

            ++server_rows_;
            const uint32_t bits = static_cast<uint32_t>(action);
            const bool hidden = (bits & 1u) != 0;
            // bit 0 hidden, bits 1-7 opacity percent, bits 8-15 size percent (0 keeps the
            // pre-size rows at the minimum size), bit 16 sticks show every bound direction.
            const int percent =
                static_cast<int>(std::min<uint32_t>((bits >> 1) & 0x7Fu, 100u));
            const int size_raw = static_cast<int>((bits >> 8) & 0xFFu);
            const int size_percent =
                size_raw < kSizeMinPercent
                    ? kSizeMinPercent
                    : std::min(size_raw, kSizeMaxPercent);
            const float alpha = static_cast<float>(percent) / 100.0f;

            if (control == CONTROL_CLOCK) {
                opacity_[CONTROL_CLOCK] = std::clamp(alpha, 0.0f, 1.0f);
                update_clock_alpha_text();
            } else {
                hidden_[control] = hidden;
                opacity_[control] = std::clamp(alpha, kMinOpacity, 1.0f);
                scale_[control] = static_cast<float>(size_percent) / 100.0f;
                const int stick = stick_index_for_control(control);
                if (stick >= 0) {
                    stick_show_always_[stick] = (bits & (1u << 16)) != 0;
                }
            }
        }
    }

    void VirtualGamepad::finish_keymap() {
        static_assert(sizeof(kInitialLayoutOffsets) / sizeof(kInitialLayoutOffsets[0])
                          == CONTROL_COUNT,
                      "initial layout has to cover every control");

        if (character_id_ == 0) {
            return;
        }

        const std::string layouts = Setting<VirtualGamepadLayouts>::get().load();
        const std::string styles = Setting<VirtualGamepadStyles>::get().load();
        const std::string local_layout = character_setting_get(layouts, character_id_);
        const std::string local_style = character_setting_get(styles, character_id_);

        // A character the server has no rows for adopts whatever the pre-server build saved on
        // this device once, uploads it, and the local copy is then retired so a reset made on
        // another device cannot be undone by a stale cache here.
        bool legacy_cleared = false;

        if (server_rows_ == 0) {
            std::string seed_layout;
            std::string seed_style;
            bool clear_legacy = false;

            if (!local_layout.empty() || !local_style.empty()) {
                seed_layout = local_layout;
                seed_style = local_style;
            } else {
                const std::string legacy_layout =
                    Setting<VirtualGamepadLayout>::get().load();
                const std::string legacy_style =
                    Setting<VirtualGamepadStyle>::get().load();

                if (!legacy_layout.empty() || !legacy_style.empty()) {
                    seed_layout = legacy_layout;
                    seed_style = legacy_style;
                    clear_legacy = true;
                }
            }

            if (!seed_layout.empty() || !seed_style.empty()) {
                reset_layout();
                reset_style();
                load_layout(seed_layout);
                load_style(seed_style);
                update_clock_alpha_text();
                send_layout();
                send_style();
            } else {
                // A brand-new character starts on the built-in initial layout and uploads it, so
                // from then on it belongs to the character like any layout dragged by hand.
                reset_layout();

                for (size_t control = 0; control < CONTROL_COUNT; ++control) {
                    offsets_[control] = Point<int16_t>(kInitialLayoutOffsets[control][0],
                                                       kInitialLayoutOffsets[control][1]);
                }

                send_layout();
            }

            if (clear_legacy) {
                Setting<VirtualGamepadLayout>::get().save("");
                Setting<VirtualGamepadStyle>::get().save("");
                legacy_cleared = true;
            }
        }

        const std::string new_layouts =
            character_setting_set(layouts, character_id_, "");
        const std::string new_styles = character_setting_set(styles, character_id_, "");

        if (new_layouts != layouts) {
            Setting<VirtualGamepadLayouts>::get().save(new_layouts);
        }

        if (new_styles != styles) {
            Setting<VirtualGamepadStyles>::get().save(new_styles);
        }

        if (legacy_cleared || new_layouts != layouts || new_styles != styles) {
            Configuration::get().save();
        }

        if (!settings_loaded_) {
            // No row for this character yet: the sound fields are already back on the device
            // default from reset_settings, so upload them once to seed its own rows.
            send_settings();
        }
    }

    void VirtualGamepad::send_layout() const {
        if (character_id_ == 0) {
            return;
        }

        std::vector<std::tuple<KeyConfig::Key, KeyType::Id, int32_t>> rows;
        rows.reserve(CONTROL_COUNT);

        for (uint8_t control = 0; control < CONTROL_COUNT; ++control) {
            const Point<int16_t> &offset = offsets_[control];
            const int32_t key = layout_key(control);

            if (offset.x() == 0 && offset.y() == 0) {
                rows.emplace_back(KeyConfig::actionbyid(key), KeyType::Id::NONE, 0);
                continue;
            }

            const uint32_t bits = static_cast<uint16_t>(offset.x())
                                  | (static_cast<uint32_t>(
                                         static_cast<uint16_t>(offset.y()))
                                     << 16);
            rows.emplace_back(KeyConfig::actionbyid(key),
                              static_cast<KeyType::Id>(kLayoutRowType),
                              static_cast<int32_t>(bits));
        }

        ChangeKeyMapPacket(rows).dispatch();
    }

    void VirtualGamepad::send_style() const {
        if (character_id_ == 0) {
            return;
        }

        std::vector<std::tuple<KeyConfig::Key, KeyType::Id, int32_t>> rows;
        rows.reserve(CONTROL_COUNT + 1);

        for (uint8_t control = 0; control < CONTROL_COUNT; ++control) {
            const int percent =
                static_cast<int>(std::lround(opacity_[control] * 100.0f));
            const int32_t key = style_key(control);

            if (control == CONTROL_CLOCK) {
                if (percent
                    == static_cast<int>(std::lround(kDefaultClockOpacity * 100.0f))) {
                    rows.emplace_back(KeyConfig::actionbyid(key), KeyType::Id::NONE, 0);
                    continue;
                }

                const uint32_t bits = static_cast<uint32_t>(percent) << 1;
                rows.emplace_back(KeyConfig::actionbyid(key),
                                  static_cast<KeyType::Id>(kStyleRowType),
                                  static_cast<int32_t>(bits));
                continue;
            }

            const int stick = stick_index_for_control(control);
            const bool show_always = stick >= 0 && stick_show_always_[stick];

            if (!hidden_[control] && percent >= 100
                && static_cast<int>(std::lround(scale_[control] * 100.0f))
                       <= kSizeMinPercent
                && !show_always) {
                rows.emplace_back(KeyConfig::actionbyid(key), KeyType::Id::NONE, 0);
                continue;
            }

            const int size_percent = std::clamp(
                static_cast<int>(std::lround(scale_[control] * 100.0f)),
                kSizeMinPercent,
                kSizeMaxPercent);
            const uint32_t size_bits =
                size_percent > kSizeMinPercent ? static_cast<uint32_t>(size_percent) << 8 : 0u;
            const uint32_t bits = (hidden_[control] ? 1u : 0u)
                                  | (static_cast<uint32_t>(percent) << 1) | size_bits
                                  | (show_always ? (1u << 16) : 0u);
            rows.emplace_back(KeyConfig::actionbyid(key),
                              static_cast<KeyType::Id>(kStyleRowType),
                              static_cast<int32_t>(bits));
        }

        if (visible_) {
            rows.emplace_back(KeyConfig::actionbyid(VISIBILITY_KEY),
                              static_cast<KeyType::Id>(kStyleRowType), 1);
        } else {
            rows.emplace_back(KeyConfig::actionbyid(VISIBILITY_KEY), KeyType::Id::NONE, 0);
        }

        ChangeKeyMapPacket(rows).dispatch();
    }

    void VirtualGamepad::load_style(const std::string &stored) {
        std::istringstream stream(stored);
        std::string entry;

        while (std::getline(stream, entry, ';')) {
            const size_t equals = entry.find('=');

            if (equals == std::string::npos) {
                continue;
            }

            std::istringstream head(entry.substr(0, equals));
            int control = -1;

            if (!(head >> control) || control < 0 || control >= CONTROL_COUNT) {
                continue;
            }

            std::istringstream body(entry.substr(equals + 1));
            int hidden = 0;
            int percent = 100;
            int size = kSizeMinPercent;

            if (!(body >> hidden)) {
                continue;
            }

            body.ignore(1);

            if (!(body >> percent)) {
                continue;
            }

            char size_sep = 0;

            if (body >> size_sep) {
                body >> size;
            }

            size = std::clamp(size, kSizeMinPercent, kSizeMaxPercent);

            if (control == CONTROL_CLOCK) {
                opacity_[CONTROL_CLOCK] =
                    std::clamp(static_cast<float>(percent) / 100.0f, 0.0f, 1.0f);
            } else {
                hidden_[control] = hidden != 0;
                opacity_[control] =
                    std::clamp(static_cast<float>(percent) / 100.0f, kMinOpacity, 1.0f);
                scale_[control] = static_cast<float>(size) / 100.0f;
            }
        }
    }

    void VirtualGamepad::save_style() const {
        send_style();
    }

    void VirtualGamepad::update() {
        refresh_clock();
        refresh_latency();

        if (clock_touch_ >= 0 && !editing_ && !clock_long_fired_) {
            const auto held = std::chrono::steady_clock::now() - clock_press_time_;

            if (held >= std::chrono::milliseconds(kClockLongPressMs)) {
                clock_long_fired_ = true;
                enter_edit_mode();
            }
        }

        if (clock_tap_pending_ && clock_touch_ < 0
            && std::chrono::steady_clock::now() - clock_pending_tap_time_
                   >= std::chrono::milliseconds(kClockDoubleTapMs)) {
            clock_tap_pending_ = false;
            clock_has_last_tap_ = false;
            save_style();
        }

        if (!visible_ && !reveal_all_) {
            stick_dir_fade_.fill(0.0f);
            return;
        }

        const float fade_step = static_cast<float>(Constants::TIMESTEP)
                                / static_cast<float>(kStickDirFadeMs);
        const bool left_dir_active =
            stick_held_ && (thumb_offset_.x() != 0 || thumb_offset_.y() != 0);
        const bool right_dir_active =
            right_stick_held_
            && (right_thumb_offset_.x() != 0 || right_thumb_offset_.y() != 0);
        auto advance_fade = [fade_step](float &value, bool active) {
            value = std::clamp(value + (active ? fade_step : -fade_step), 0.0f, 1.0f);
        };
        advance_fade(stick_dir_fade_[0], left_dir_active);
        advance_fade(stick_dir_fade_[1], right_dir_active);

        const Inventory &inventory = Stage::get().get_player().get_inventory();

        for (size_t i = 0; i < BUTTON_COUNT; ++i) {
            if (!is_bindable_button(static_cast<int>(i))) {
                continue;
            }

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
                    button_icons_[i] = QuickSlots::create_icon(mapping, -1, count);
                }
            } else if (mapping.type == KeyType::Id::ITEM && button_icons_[i]) {
                button_icons_[i]->set_count(
                    inventory.get_total_item_count(mapping.action));
            }
        }

        for (int stick = 0; stick < 2; ++stick) {
            for (int dir = 0; dir < 4; ++dir) {
                const int index = stick * 4 + dir;
                const Keyboard::Mapping mapping = GamepadConfig::get().mapping(
                    kStickDirSlots[stick][dir]);

                if (mapping != stick_mapping_[index]) {
                    stick_mapping_[index] = mapping;

                    if (mapping.type == KeyType::Id::NONE) {
                        stick_icons_[index].reset();
                    } else {
                        const int16_t count =
                            mapping.type == KeyType::Id::ITEM
                                ? inventory.get_total_item_count(mapping.action)
                                : -1;
                        stick_icons_[index] = QuickSlots::create_icon(mapping, -1, count);
                    }
                } else if (mapping.type == KeyType::Id::ITEM && stick_icons_[index]) {
                    stick_icons_[index]->set_count(
                        inventory.get_total_item_count(mapping.action));
                }
            }
        }
    }

    void VirtualGamepad::draw() const {
        const Geometry g = geometry();

        auto dragging = [this](uint8_t control) {
            for (const auto &entry : touches_) {
                if (entry.second.kind == TouchKind::DRAG
                    && entry.second.button == control) {
                    return true;
                }
            }

            return false;
        };

        if (!label_offsets_ready_) {
            for (size_t i = BTN_L1; i < BUTTON_COUNT; ++i) {
                const Text::VerticalInk ink = label_normal_[i].ink_vertical();
                label_offsets_[i] = static_cast<int16_t>(-(ink.top + ink.bottom) / 2);
            }

            for (size_t i = 0; i < BUTTON_COUNT; ++i) {
                const Text::VerticalInk ink = button_badges_[i].inner.ink_vertical();
                badge_offsets_[i] = static_cast<int16_t>(-(ink.top + ink.bottom) / 2);
            }

            for (size_t i = 0; i < stick_arrows_.size(); ++i) {
                const Text::VerticalInk ink = stick_arrows_[i].ink_vertical();
                stick_arrow_offsets_[i] = static_cast<int16_t>(-(ink.top + ink.bottom) / 2);
            }

            const Text::VerticalInk hint_ink = edit_hint_.ink_vertical();
            edit_hint_offset_ = static_cast<int16_t>(-(hint_ink.top + hint_ink.bottom) / 2);
            const Text::VerticalInk hide_ink = edit_hide_toggle_.ink_vertical();
            edit_hide_offset_ = static_cast<int16_t>(-(hide_ink.top + hide_ink.bottom) / 2);
            const Text::VerticalInk date_ink = clock_date_.inner.ink_vertical();
            clock_date_offset_ = static_cast<int16_t>(-(date_ink.top + date_ink.bottom) / 2);
            const Text::VerticalInk time_ink = clock_time_.inner.ink_vertical();
            clock_time_offset_ = static_cast<int16_t>(-(time_ink.top + time_ink.bottom) / 2);
            const Text::VerticalInk latency_ink = clock_latency_.inner.ink_vertical();
            clock_latency_offset_ =
                static_cast<int16_t>(-(latency_ink.top + latency_ink.bottom) / 2);
            const Text::VerticalInk title_ink = popup_title_.ink_vertical();
            popup_title_offset_ = static_cast<int16_t>(-(title_ink.top + title_ink.bottom) / 2);
            const Text::VerticalInk toggle_ink = popup_toggle_.ink_vertical();
            popup_toggle_offset_ = static_cast<int16_t>(-(toggle_ink.top + toggle_ink.bottom) / 2);
            const Text::VerticalInk unbind_ink = popup_unbind_.ink_vertical();
            popup_unbind_offset_ = static_cast<int16_t>(-(unbind_ink.top + unbind_ink.bottom) / 2);
            const Text::VerticalInk dirs_ink = popup_dirs_toggle_.ink_vertical();
            popup_dirs_offset_ = static_cast<int16_t>(-(dirs_ink.top + dirs_ink.bottom) / 2);
            const Text::VerticalInk opacity_ink = popup_opacity_.ink_vertical();
            popup_opacity_offset_ =
                static_cast<int16_t>(-(opacity_ink.top + opacity_ink.bottom) / 2);
            const Text::VerticalInk size_ink = popup_size_.ink_vertical();
            popup_size_offset_ =
                static_cast<int16_t>(-(size_ink.top + size_ink.bottom) / 2);
            const Text::VerticalInk clock_alpha_ink = clock_alpha_label_.ink_vertical();
            clock_alpha_offset_ =
                static_cast<int16_t>(-(clock_alpha_ink.top + clock_alpha_ink.bottom) / 2);
            const Text::VerticalInk bgm_volume_ink = bgm_volume_label_.ink_vertical();
            bgm_volume_offset_ =
                static_cast<int16_t>(-(bgm_volume_ink.top + bgm_volume_ink.bottom) / 2);
            const Text::VerticalInk sfx_volume_ink = sfx_volume_label_.ink_vertical();
            sfx_volume_offset_ =
                static_cast<int16_t>(-(sfx_volume_ink.top + sfx_volume_ink.bottom) / 2);
            label_offsets_ready_ = true;
        }

        {
            const float clock_cx = static_cast<float>(g.clock.x());
            const float clock_cy = static_cast<float>(g.clock.y());
            const float half_w = static_cast<float>(kClockWidth) * 0.5f;
            const float half_h = static_cast<float>(kClockHeight) * 0.5f;

            draw_clock_panel(clock_cx,
                             clock_cy,
                             half_w,
                             half_h,
                             visible_ || reveal_all_ || clock_held_,
                             opacity_[CONTROL_CLOCK]);

            const bool clock_dragging = dragging(CONTROL_CLOCK);

            if (editing_ || clock_dragging) {
                const float pad = 3.0f;
                const float thickness = 1.3f;
                const float left = clock_cx - half_w - pad;
                const float right = clock_cx + half_w + pad;
                const float top = clock_cy - half_h - pad;
                const float bottom = clock_cy + half_h + pad;
                const Color outline =
                    clock_dragging ? kGlow : VectorPainter::fade(kRule, 0.85f);

                VectorPainter::rect(left, top, right, top + thickness, outline);
                VectorPainter::rect(left, bottom - thickness, right, bottom, outline);
                VectorPainter::rect(left, top, left + thickness, bottom, outline);
                VectorPainter::rect(right - thickness, top, right, bottom, outline);
            }

            clock_date_.draw(Point<int16_t>(
                g.clock.x(),
                static_cast<int16_t>(g.clock.y() - 9 + clock_date_offset_)));
            const int16_t time_w = clock_time_slot_width_;
            const int16_t line_w = static_cast<int16_t>(
                time_w + kClockLatencyGap + kClockLatencySlotWidth);
            const int16_t line_left = static_cast<int16_t>(g.clock.x() - line_w / 2);
            clock_time_.draw(Point<int16_t>(
                line_left,
                static_cast<int16_t>(g.clock.y() + 9 + clock_time_offset_)));
            clock_latency_.draw(Point<int16_t>(
                static_cast<int16_t>(line_left + time_w + kClockLatencyGap),
                static_cast<int16_t>(g.clock.y() + 9 + clock_latency_offset_)));
        }

        if (!visible_ && !reveal_all_) {
            return;
        }

        const float left_stick_alpha =
            editing_ && hidden_[CONTROL_LEFT_STICK] ? 0.30f : opacity_[CONTROL_LEFT_STICK];
        const float right_stick_alpha =
            editing_ && hidden_[CONTROL_RIGHT_STICK] ? 0.30f : opacity_[CONTROL_RIGHT_STICK];

        if (editing_ || !control_hidden(CONTROL_LEFT_STICK)) {
            draw_stick(g.stick,
                       g.stick + thumb_offset_,
                       static_cast<float>(g.stick_radius),
                       stick_held_,
                       left_stick_alpha);
        }

        if (editing_ || !control_hidden(CONTROL_RIGHT_STICK)) {
            draw_stick(g.right_stick,
                       g.right_stick + right_thumb_offset_,
                       static_cast<float>(g.right_stick_radius),
                       right_stick_held_,
                       right_stick_alpha);
        }

        auto highlight = [this, &dragging](uint8_t control) {
            return dragging(control) || popup_control_ == control
                       ? kGlow
                       : VectorPainter::fade(kRule, 0.85f);
        };

        if (editing_) {
            VectorPainter::ring(static_cast<float>(g.stick.x()),
                                static_cast<float>(g.stick.y()),
                                static_cast<float>(g.stick_radius) + 4.0f,
                                1.3f,
                                highlight(CONTROL_LEFT_STICK));
            VectorPainter::ring(static_cast<float>(g.right_stick.x()),
                                static_cast<float>(g.right_stick.y()),
                                static_cast<float>(g.right_stick_radius) + 4.0f,
                                1.3f,
                                highlight(CONTROL_RIGHT_STICK));
        }

        // The edit-mode sliders sit under every button so a control placed over one still draws
        // (and takes the touch) on top.
        if (editing_) {
            const EditSlidersLayout s = edit_sliders_layout(g);

            auto draw_bar = [](const SliderBar &bar, float t) {
                fill_rect(bar.left - 1.2f,
                          bar.top - 1.2f,
                          bar.left + bar.width + 1.2f,
                          bar.top + bar.height + 1.2f,
                          kRim);
                fill_rect(bar.left,
                          bar.top,
                          bar.left + bar.width,
                          bar.top + bar.height,
                          kFace);
                fill_rect(bar.track_left - 1.0f,
                          bar.track_top - 1.0f,
                          bar.track_right + 1.0f,
                          bar.track_bottom + 1.0f,
                          kRim);
                fill_rect(bar.track_left,
                          bar.track_top,
                          bar.track_right,
                          bar.track_bottom,
                          kTrack);

                const float knob_x =
                    bar.track_left + std::clamp(t, 0.0f, 1.0f)
                                         * (bar.track_right - bar.track_left);
                const float mid_y = (bar.track_top + bar.track_bottom) * 0.5f;

                if (knob_x > bar.track_left) {
                    fill_rect(bar.track_left, bar.track_top, knob_x, bar.track_bottom, kSky);
                }

                fill_rect(knob_x - 4.2f, mid_y - 7.2f, knob_x + 4.2f, mid_y + 7.2f, kRim);
                fill_rect(knob_x - 3.0f, mid_y - 6.0f, knob_x + 3.0f, mid_y + 6.0f, kFace);
            };
            auto draw_label = [](const Text &label,
                                 const SliderBar &bar,
                                 int16_t offset) {
                label.draw(Point<int16_t>(
                    static_cast<int16_t>(bar.left + bar.width * 0.5f),
                    static_cast<int16_t>(bar.top + 12.0f + offset)));
            };

            draw_bar(s.clock, opacity_[CONTROL_CLOCK]);
            draw_label(clock_alpha_label_, s.clock, clock_alpha_offset_);

            draw_bar(s.bgm, static_cast<float>(bgm_volume_) / 100.0f);
            draw_label(bgm_volume_label_, s.bgm, bgm_volume_offset_);

            draw_bar(s.sfx, static_cast<float>(sfx_volume_) / 100.0f);
            draw_label(sfx_volume_label_, s.sfx, sfx_volume_offset_);

            bool all_hidden = true;
            for (int control = 0; control < CONTROL_COUNT; ++control) {
                if (is_popup_control(control) && !hidden_[control]) {
                    all_hidden = false;
                    break;
                }
            }

            fill_rect(s.hide_all_left - 1.2f,
                      s.hide_all_top - 1.2f,
                      s.hide_all_right + 1.2f,
                      s.hide_all_bottom + 1.2f,
                      kRim);
            fill_rect(s.hide_all_left,
                      s.hide_all_top,
                      s.hide_all_right,
                      s.hide_all_bottom,
                      all_hidden ? kPressedFace : kFace);
            edit_hide_toggle_.draw(Point<int16_t>(
                static_cast<int16_t>((s.hide_all_left + s.hide_all_right) * 0.5f),
                static_cast<int16_t>((s.hide_all_top + s.hide_all_bottom) * 0.5f
                                     + edit_hide_offset_)));
        }

        const bool binding_drag =
            UI::get().get_cursor_state() == Cursor::State::GRABBING;

        for (int stick = 0; stick < 2; ++stick) {
            const uint8_t control = stick == 0 ? CONTROL_LEFT_STICK
                                               : CONTROL_RIGHT_STICK;

            if (!editing_ && control_hidden(control)) {
                continue;
            }

            const float fade = stick_dir_fade_[stick];
            const float stick_alpha =
                stick == 0 ? left_stick_alpha : right_stick_alpha;
            const bool show_always = stick_show_always_[stick];

            for (int dir = 0; dir < 4; ++dir) {
                const int index = stick * 4 + dir;
                const Keyboard::Mapping &mapping = stick_mapping_[index];
                const bool bound = mapping.type != KeyType::Id::NONE;
                const bool normal_visible = bound && !is_direction_mapping(mapping);

                if (!editing_ && !binding_drag) {
                    if (show_always) {
                        if (!bound) {
                            continue;
                        }
                    } else if (!normal_visible || fade <= 0.0f) {
                        continue;
                    }
                }

                const float alpha =
                    stick_alpha
                    * ((editing_ || binding_drag || show_always) ? 1.0f : fade);

                const Point<int16_t> center = stick_dir_center(g, stick, dir);
                const float cx = static_cast<float>(center.x());
                const float cy = static_cast<float>(center.y());

                draw_disc(cx, cy, static_cast<float>(kButtonRadius), false, alpha);

                if (const Icon *icon = stick_icons_[index].get()) {
                    icon->draw(center - Point<int16_t>(16, 16), alpha);
                } else {
                    stick_arrows_[dir].draw(DrawArgument(
                        center + Point<int16_t>(0, stick_arrow_offsets_[dir]), alpha));
                }
            }
        }

        for (size_t i = 0; i < BUTTON_COUNT; ++i) {
            const uint8_t control = layout_control(static_cast<ButtonIndex>(i));

            if (!editing_ && control_hidden(control)) {
                continue;
            }

            const ButtonGeometry &button = g.buttons[i];
            const bool held = button_held_[i];
            const bool active = held || (i == BTN_VIEW && view_mode_);
            const float cx = static_cast<float>(button.center.x());
            const float cy = static_cast<float>(button.center.y());
            const float r = active ? static_cast<float>(button.radius) * 0.95f
                                   : static_cast<float>(button.radius);
            const float alpha =
                editing_ && hidden_[control] ? 0.30f : opacity_[control];
            const float mark_alpha =
                editing_ && hidden_[control] ? 1.0f : alpha;

            draw_disc(cx, cy, r, active, alpha);

            if (editing_) {
                VectorPainter::ring(cx,
                                    cy,
                                    static_cast<float>(button.radius) + 4.0f,
                                    1.3f,
                                    highlight(control));
            }

            if (const Icon *icon = button_icons_[i].get()) {
                icon->draw(button.center - Point<int16_t>(16, 16), mark_alpha);
            } else if (i <= BTN_DPAD_LEFT) {
                draw_dpad_arrow(cx,
                                cy,
                                static_cast<int>(i),
                                r,
                                VectorPainter::fade(active ? kRule : kGlyph, mark_alpha));
            } else {
                const Text &label = active ? label_hot_[i] : label_normal_[i];
                label.draw(DrawArgument(
                    button.center + Point<int16_t>(0, label_offsets_[i]), mark_alpha));
            }

            if (button_mapping_[i].type != KeyType::Id::NONE) {
                constexpr float kBadgeGap = 10.0f;
                constexpr float kInvSqrt2 = 0.70710678f;
                const float reach =
                    (static_cast<float>(button.radius) + kBadgeGap) * kInvSqrt2;
                button_badges_[i].draw(
                    Point<int16_t>(
                        static_cast<int16_t>(std::lround(cx - reach)),
                        static_cast<int16_t>(std::lround(
                            cy - reach + badge_offsets_[i]))),
                    mark_alpha);
            }
        }

        if (editing_) {
            const int16_t width = Constants::Constants::get().get_ui_viewwidth();
            const int16_t text_width = edit_hint_.width();
            const int16_t text_height = edit_hint_.height();
            const float center_x = static_cast<float>(width) * 0.5f;
            const float top = 10.0f;
            const float bottom = top + static_cast<float>(text_height) + 6.0f;

            VectorPainter::rect(center_x - static_cast<float>(text_width) * 0.5f - 10.0f,
                                top,
                                center_x + static_cast<float>(text_width) * 0.5f + 10.0f,
                                bottom,
                                kHintPlate);
            edit_hint_.draw(Point<int16_t>(
                static_cast<int16_t>(center_x),
                static_cast<int16_t>((top + bottom) * 0.5f + edit_hint_offset_)));
        }

        if (editing_ && is_stick_dir_popup(popup_control_)) {
            const PopupLayout p = popup_layout(g);
            const int index = popup_control_ - STICK_DIR_POPUP_BASE;
            const bool bound =
                GamepadConfig::get()
                    .mapping(kStickDirSlots[index / 4][index % 4])
                    .type
                != KeyType::Id::NONE;

            fill_rect(p.left, p.top, p.left + p.width, p.top + p.height, kRim);
            fill_rect(p.left + 1.5f,
                      p.top + 1.5f,
                      p.left + p.width - 1.5f,
                      p.top + p.height - 1.5f,
                      kFace);
            fill_rect(p.left + 10.0f,
                      p.top + 28.0f,
                      p.left + p.width - 10.0f,
                      p.top + 29.0f,
                      kTrack);
            popup_title_.draw(Point<int16_t>(
                static_cast<int16_t>(p.left + 12.0f),
                static_cast<int16_t>(p.top + 16.0f + popup_title_offset_)));

            fill_rect(p.unbind_left, p.unbind_top, p.unbind_right, p.unbind_bottom, kRim);
            fill_rect(p.unbind_left + 1.2f,
                      p.unbind_top + 1.2f,
                      p.unbind_right - 1.2f,
                      p.unbind_bottom - 1.2f,
                      bound ? kRule : kTrack);
            popup_unbind_.draw(Point<int16_t>(
                static_cast<int16_t>((p.unbind_left + p.unbind_right) * 0.5f),
                static_cast<int16_t>(
                    (p.unbind_top + p.unbind_bottom) * 0.5f + popup_unbind_offset_)));
        }

        if (editing_ && is_popup_control(popup_control_)) {
            const PopupLayout p = popup_layout(g);

            fill_rect(p.left, p.top, p.left + p.width, p.top + p.height, kRim);
            fill_rect(p.left + 1.5f,
                      p.top + 1.5f,
                      p.left + p.width - 1.5f,
                      p.top + p.height - 1.5f,
                      kFace);
            fill_rect(p.left + 10.0f,
                      p.top + 28.0f,
                      p.left + p.width - 10.0f,
                      p.top + 29.0f,
                      kTrack);

            popup_title_.draw(Point<int16_t>(
                static_cast<int16_t>(p.left + 12.0f),
                static_cast<int16_t>(p.top + 16.0f + popup_title_offset_)));

            const bool hidden = hidden_[popup_control_];
            fill_rect(p.toggle_left, p.toggle_top, p.toggle_right, p.toggle_bottom, kRim);
            fill_rect(p.toggle_left + 1.2f,
                      p.toggle_top + 1.2f,
                      p.toggle_right - 1.2f,
                      p.toggle_bottom - 1.2f,
                      hidden ? kPressedFace : kRule);
            popup_toggle_.draw(Point<int16_t>(
                static_cast<int16_t>((p.toggle_left + p.toggle_right) * 0.5f),
                static_cast<int16_t>(
                    (p.toggle_top + p.toggle_bottom) * 0.5f + popup_toggle_offset_)));

            const int popup_button = button_for_control(popup_control_);
            const int popup_stick = stick_index_for_control(popup_control_);
            const bool bindable = is_bindable_button(popup_button);
            const float extra = (bindable || popup_stick >= 0) ? 30.0f : 0.0f;
            if (bindable) {
                const bool bound =
                    GamepadConfig::get().mapping(kButtonSlots[popup_button]).type
                    != KeyType::Id::NONE;
                fill_rect(p.unbind_left, p.unbind_top, p.unbind_right, p.unbind_bottom, kRim);
                fill_rect(p.unbind_left + 1.2f,
                          p.unbind_top + 1.2f,
                          p.unbind_right - 1.2f,
                          p.unbind_bottom - 1.2f,
                          bound ? kRule : kTrack);
                popup_unbind_.draw(Point<int16_t>(
                    static_cast<int16_t>((p.unbind_left + p.unbind_right) * 0.5f),
                    static_cast<int16_t>(
                        (p.unbind_top + p.unbind_bottom) * 0.5f + popup_unbind_offset_)));
            }
            else if (popup_stick >= 0) {
                const bool hide_dirs = !stick_show_always_[popup_stick];
                fill_rect(p.dirs_left, p.dirs_top, p.dirs_right, p.dirs_bottom, kRim);
                fill_rect(p.dirs_left + 1.2f,
                          p.dirs_top + 1.2f,
                          p.dirs_right - 1.2f,
                          p.dirs_bottom - 1.2f,
                          hide_dirs ? kRule : kTrack);
                popup_dirs_toggle_.draw(Point<int16_t>(
                    static_cast<int16_t>((p.dirs_left + p.dirs_right) * 0.5f),
                    static_cast<int16_t>(
                        (p.dirs_top + p.dirs_bottom) * 0.5f + popup_dirs_offset_)));
            }

            popup_opacity_.draw(Point<int16_t>(
                static_cast<int16_t>(p.left + 12.0f),
                static_cast<int16_t>(p.top + 71.0f + extra + popup_opacity_offset_)));

            auto draw_slider = [](float left,
                                  float top,
                                  float right,
                                  float bottom,
                                  float t) {
                fill_rect(left - 1.2f,
                          top - 1.2f,
                          right + 1.2f,
                          bottom + 1.2f,
                          kRim);
                fill_rect(left, top, right, bottom, kTrack);

                const float knob_x = left + std::clamp(t, 0.0f, 1.0f) * (right - left);
                const float mid_y = (top + bottom) * 0.5f;

                if (knob_x > left) {
                    fill_rect(left, top, knob_x, bottom, kSky);
                }

                fill_rect(knob_x - 5.2f, mid_y - 9.2f, knob_x + 5.2f, mid_y + 9.2f, kRim);
                fill_rect(knob_x - 4.0f, mid_y - 8.0f, knob_x + 4.0f, mid_y + 8.0f, kFace);
            };

            draw_slider(p.slider_left,
                        p.slider_top,
                        p.slider_right,
                        p.slider_bottom,
                        (opacity_[popup_control_] - kMinOpacity) / (1.0f - kMinOpacity));

            popup_size_.draw(Point<int16_t>(
                static_cast<int16_t>(p.left + 12.0f),
                static_cast<int16_t>(p.top + 112.0f + extra + popup_size_offset_)));

            draw_slider(p.size_slider_left,
                        p.size_slider_top,
                        p.size_slider_right,
                        p.size_slider_bottom,
                        (scale_[popup_control_] - 1.0f) / (kMaxScale - 1.0f));
        }
    }

    bool VirtualGamepad::on_touch(int touch_id,
                                  GLFMTouchPhase phase,
                                  Point<int16_t> position) {
        auto iter = touches_.find(touch_id);

        // A gesture whose end was never delivered (or a new finger reusing its id) starts over.
        if (iter != touches_.end() && phase == GLFMTouchPhaseBegan) {
            release_touch(iter->second, true);
            touches_.erase(iter);
            iter = touches_.end();
        }

        if (iter != touches_.end()) {
            TouchState &touch = iter->second;

            switch (phase) {
                case GLFMTouchPhaseMoved:
                    if (touch.kind == TouchKind::PENDING && editing_ && in_game()) {
                        const int dx = position.x() - touch.origin_x;
                        const int dy = position.y() - touch.origin_y;

                        if (std::abs(dx) > kEditDragThreshold
                            || std::abs(dy) > kEditDragThreshold) {
                            touch.kind = TouchKind::DRAG;
                            move_drag(touch, position);
                        }
                    } else if (touch.kind == TouchKind::SLIDER && editing_ && in_game()) {
                        if (is_popup_control(popup_control_)) {
                            const PopupLayout p = popup_layout(geometry());
                            set_popup_opacity(p, static_cast<float>(position.x()));
                        }
                    } else if (touch.kind == TouchKind::SIZE_SLIDER && editing_
                               && in_game()) {
                        if (is_popup_control(popup_control_)) {
                            const PopupLayout p = popup_layout(geometry());
                            set_popup_size(p, static_cast<float>(position.x()));
                        }
                    } else if (touch.kind == TouchKind::CLOCK_SLIDER && editing_
                               && in_game()) {
                        const EditSlidersLayout s = edit_sliders_layout(geometry());
                        set_clock_opacity(s.clock, static_cast<float>(position.x()));
                    } else if (touch.kind == TouchKind::BGM_SLIDER && editing_
                               && in_game()) {
                        const EditSlidersLayout s = edit_sliders_layout(geometry());
                        set_bgm_volume(s.bgm, static_cast<float>(position.x()));
                    } else if (touch.kind == TouchKind::SFX_SLIDER && editing_
                               && in_game()) {
                        const EditSlidersLayout s = edit_sliders_layout(geometry());
                        set_sfx_volume(s.sfx, static_cast<float>(position.x()));
                    } else if (touch.kind == TouchKind::CLOCK && in_game()) {
                        const int dx = position.x() - touch.origin_x;
                        const int dy = position.y() - touch.origin_y;

                        if (std::abs(dx) > kClockDragThreshold
                            || std::abs(dy) > kClockDragThreshold) {
                            clock_touch_ = -1;
                            clock_held_ = false;
                            clock_long_fired_ = false;
                            if (clock_tap_pending_) {
                                clock_tap_pending_ = false;
                                save_style();
                            }
                            clock_double_candidate_ = false;
                            clock_has_last_tap_ = false;
                            touch.kind = TouchKind::DRAG;
                            touch.button = CONTROL_CLOCK;
                            move_drag(touch, position);
                        }
                    } else if (touch.kind == TouchKind::DRAG && in_game()
                               && (editing_ || touch.button == CONTROL_CLOCK)) {
                        move_drag(touch, position);
                    } else if (touch.kind == TouchKind::STICK && (visible_ || reveal_all_)
                               && in_game()) {
                        update_stick(geometry(), position);
                    } else if (touch.kind == TouchKind::RSTICK && (visible_ || reveal_all_)
                               && in_game()) {
                        update_right_stick(geometry(), position);
                    }
                    break;
                case GLFMTouchPhaseEnded:
                case GLFMTouchPhaseCancelled:
                    release_touch(touch, phase != GLFMTouchPhaseEnded);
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

        if (view_mode_) {
            clear_view_tooltip();
        }

        if (NativeChat::covers(position.x(), position.y())) {
            return false;
        }

        const Geometry g = geometry();

        if (editing_ && is_stick_dir_popup(popup_control_)) {
            const PopupLayout p = popup_layout(g);
            const float px = static_cast<float>(position.x());
            const float py = static_cast<float>(position.y());

            if (px >= p.unbind_left && px <= p.unbind_right
                && py >= p.unbind_top && py <= p.unbind_bottom) {
                clear_popup_binding();
                touches_[touch_id] = {TouchKind::IGNORE, 0};
                return true;
            }

            if (px >= p.left && px <= p.left + p.width && py >= p.top
                && py <= p.top + p.height) {
                touches_[touch_id] = {TouchKind::IGNORE, 0};
                return true;
            }

            close_popup();
        }

        if (editing_ && is_popup_control(popup_control_)) {
            const PopupLayout p = popup_layout(g);
            const float px = static_cast<float>(position.x());
            const float py = static_cast<float>(position.y());

            if (px >= p.toggle_left && px <= p.toggle_right
                && py >= p.toggle_top && py <= p.toggle_bottom) {
                toggle_popup_hidden();
                touches_[touch_id] = {TouchKind::IGNORE, 0};
                return true;
            }

            if (stick_index_for_control(popup_control_) >= 0
                && px >= p.dirs_left && px <= p.dirs_right
                && py >= p.dirs_top && py <= p.dirs_bottom) {
                toggle_popup_hide_dirs();
                touches_[touch_id] = {TouchKind::IGNORE, 0};
                return true;
            }

            if (is_bindable_button(button_for_control(popup_control_))
                && px >= p.unbind_left && px <= p.unbind_right
                && py >= p.unbind_top && py <= p.unbind_bottom) {
                clear_popup_binding();
                touches_[touch_id] = {TouchKind::IGNORE, 0};
                return true;
            }

            if (px >= p.slider_left - 8.0f && px <= p.slider_right + 8.0f
                && py >= p.slider_top - 10.0f && py <= p.slider_bottom + 10.0f) {
                touches_[touch_id] = {TouchKind::SLIDER, 0};
                set_popup_opacity(p, px);
                return true;
            }

            if (px >= p.size_slider_left - 8.0f && px <= p.size_slider_right + 8.0f
                && py >= p.size_slider_top - 10.0f && py <= p.size_slider_bottom + 10.0f) {
                touches_[touch_id] = {TouchKind::SIZE_SLIDER, 0};
                set_popup_size(p, px);
                return true;
            }

            if (px >= p.left && px <= p.left + p.width && py >= p.top
                && py <= p.top + p.height) {
                touches_[touch_id] = {TouchKind::IGNORE, 0};
                return true;
            }

            close_popup();
        }

        if (editing_) {
            const EditSlidersLayout s = edit_sliders_layout(g);
            const float px = static_cast<float>(position.x());
            const float py = static_cast<float>(position.y());

            auto hit_bar = [px, py](const SliderBar &bar) {
                return px >= bar.left - 1.2f && px <= bar.left + bar.width + 1.2f
                       && py >= bar.top - 1.2f && py <= bar.top + bar.height + 1.2f;
            };

            // The sliders are drawn under the button layer, so any control lying over one keeps
            // the press for itself - the sliders must not swallow a tap meant for a button.
            const bool on_control = hit_edit_control(g, position) >= 0;

            if (!on_control && hit_bar(s.clock)) {
                touches_[touch_id] = {TouchKind::CLOCK_SLIDER, 0};
                set_clock_opacity(s.clock, px);
                return true;
            }

            if (!on_control && hit_bar(s.bgm)) {
                touches_[touch_id] = {TouchKind::BGM_SLIDER, 0};
                set_bgm_volume(s.bgm, px);
                return true;
            }

            if (!on_control && hit_bar(s.sfx)) {
                touches_[touch_id] = {TouchKind::SFX_SLIDER, 0};
                set_sfx_volume(s.sfx, px);
                return true;
            }

            if (!on_control && px >= s.hide_all_left - 1.2f
                && px <= s.hide_all_right + 1.2f
                && py >= s.hide_all_top - 1.2f
                && py <= s.hide_all_bottom + 1.2f) {
                toggle_all_hidden();
                touches_[touch_id] = {TouchKind::IGNORE, 0};
                return true;
            }
        }

        if (hit_clock(g, position)) {
            if (clock_touch_ >= 0) {
                touches_[touch_id] = {TouchKind::IGNORE, 0};
            } else {
                const auto now = std::chrono::steady_clock::now();
                clock_double_candidate_ =
                    clock_has_last_tap_ && !reveal_all_ && !editing_
                    && now - clock_last_tap_time_
                           <= std::chrono::milliseconds(kClockDoubleTapMs);
                if (clock_tap_pending_ && !clock_double_candidate_
                    && now - clock_pending_tap_time_
                           >= std::chrono::milliseconds(kClockDoubleTapMs)) {
                    clock_tap_pending_ = false;
                    clock_has_last_tap_ = false;
                    save_style();
                }
                clock_touch_ = touch_id;
                clock_held_ = true;
                clock_long_fired_ = false;
                clock_press_time_ = now;
                touches_[touch_id] = {
                    TouchKind::CLOCK,
                    0,
                    static_cast<int16_t>(g.clock.x() - position.x()),
                    static_cast<int16_t>(g.clock.y() - position.y()),
                    static_cast<int16_t>(position.x()),
                    static_cast<int16_t>(position.y())
                };
            }

            return true;
        }

        if (editing_) {
            const int control = hit_edit_control(g, position);

            if (control >= 0) {
                bool busy = false;

                for (const auto &entry : touches_) {
                    if ((entry.second.kind == TouchKind::DRAG
                         || entry.second.kind == TouchKind::PENDING)
                        && entry.second.button == control) {
                        busy = true;
                        break;
                    }
                }

                if (!busy) {
                    const Point<int16_t> center = control_center(g, control);
                    touches_[touch_id] = {
                        TouchKind::PENDING,
                        static_cast<uint8_t>(control),
                        static_cast<int16_t>(center.x() - position.x()),
                        static_cast<int16_t>(center.y() - position.y()),
                        static_cast<int16_t>(position.x()),
                        static_cast<int16_t>(position.y())
                    };
                    return true;
                }
            }

            touches_[touch_id] = {TouchKind::IGNORE, 0};
            return true;
        }

        if (!visible_ && !reveal_all_) {
            return false;
        }

        const int stick_dir = hit_stick_direction(g, position, false);
        if (stick_dir >= 0) {
            const Keyboard::Mapping &mapping = stick_mapping_[stick_dir];

            if (view_mode_ && !is_system_mapping(mapping)) {
                show_view_tooltip(mapping,
                                  stick_dir_center(g, stick_dir / 4, stick_dir % 4));
            } else {
                Gamepad::get().tap_slot(kStickDirSlots[stick_dir / 4][stick_dir % 4]);
            }

            touches_[touch_id] = {TouchKind::IGNORE, 0};
            return true;
        }

        const int button = hit_button(g, position);

        if (button >= 0) {
            if (view_mode_ && button != BTN_VIEW) {
                const Keyboard::Mapping mapping =
                    is_bindable_button(button)
                        ? GamepadConfig::get().mapping(kButtonSlots[button])
                        : Keyboard::Mapping();

                if (!is_system_mapping(mapping)) {
                    if (is_bindable_button(button)) {
                        show_view_tooltip(mapping, g.buttons[button].center);
                    } else {
                        clear_view_tooltip();
                    }

                    touches_[touch_id] = {TouchKind::IGNORE, 0};
                    return true;
                }
            }

            if (button_held_[button]) {
                touches_[touch_id] = {TouchKind::IGNORE, 0};
            } else {
                press_button(static_cast<uint8_t>(button));
                touches_[touch_id] = {TouchKind::BUTTON,
                                      static_cast<uint8_t>(button)};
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

        if (hit_right_stick(g, position)) {
            if (right_stick_held_) {
                touches_[touch_id] = {TouchKind::IGNORE, 0};
            } else {
                touches_[touch_id] = {TouchKind::RSTICK, 0};
                update_right_stick(g, position);
            }

            return true;
        }

        return false;
    }

    bool VirtualGamepad::binding_target_active() const {
        return (visible_ || reveal_all_) && !editing_ && in_game();
    }

    bool VirtualGamepad::send_icon(const Icon &icon, Point<int16_t> position) {
        if (!binding_target_active()) {
            return false;
        }

        const std::optional<Keyboard::Mapping> mapping = icon.binding();
        if (!mapping) {
            return false;
        }

        const Geometry g = geometry();
        const int stick_dir = hit_stick_direction(g, position, true);
        const int button = stick_dir >= 0 ? -1 : hit_button(g, position);

        if (stick_dir < 0 && button < 0) {
            return false;
        }

        if (stick_dir < 0 && !is_bindable_button(button)) {
            return true;
        }

        if (icon.quick_slot() >= 0 || !icon.binding_drag_source()) {
            return true;
        }

        if (stick_dir >= 0) {
            GamepadConfig::get().commit(
                kStickDirSlots[stick_dir / 4][stick_dir % 4], *mapping);
            return true;
        }

        GamepadConfig::get().commit(kButtonSlots[button], *mapping);

        return true;
    }

    void VirtualGamepad::release() {
        release_inputs();
        view_mode_ = false;
        clear_view_tooltip();
        reveal_all_ = false;
        if (clock_tap_pending_) {
            clock_tap_pending_ = false;
            save_style();
        }
        clock_double_candidate_ = false;
        clock_has_last_tap_ = false;
    }

    void VirtualGamepad::reset() {
        release_inputs();
        visible_ = false;
        view_mode_ = false;
        clear_view_tooltip();
        editing_ = false;
        reveal_all_ = false;
        clock_held_ = false;
        clock_long_fired_ = false;
        clock_tap_pending_ = false;
        clock_double_candidate_ = false;
        clock_has_last_tap_ = false;
        clock_touch_ = -1;
        popup_control_ = -1;
        character_id_ = 0;
        server_rows_ = 0;
        settings_loaded_ = false;
        stick_dir_fade_.fill(0.0f);

        for (auto &entry : touches_) {
            entry.second.kind = TouchKind::IGNORE;
        }
    }

    bool VirtualGamepad::hit_clock(const Geometry &g, Point<int16_t> pos) const {
        const int16_t half_w = kClockWidth / 2 + kHitPadding;
        const int16_t half_h = kClockHeight / 2 + kHitPadding;

        return std::abs(pos.x() - g.clock.x()) <= half_w
               && std::abs(pos.y() - g.clock.y()) <= half_h;
    }

    bool VirtualGamepad::hit_stick(const Geometry &g, Point<int16_t> pos) const {
        return !control_hidden(CONTROL_LEFT_STICK)
               && inside_circle(pos, g.stick, g.stick_radius + kHitPadding);
    }

    bool VirtualGamepad::hit_right_stick(const Geometry &g, Point<int16_t> pos) const {
        return !control_hidden(CONTROL_RIGHT_STICK)
               && inside_circle(pos, g.right_stick, g.right_stick_radius + kHitPadding);
    }

    Point<int16_t> VirtualGamepad::stick_dir_center(const Geometry &g,
                                                    int stick,
                                                    int dir) const {
        const Point<int16_t> center = stick == 0 ? g.stick : g.right_stick;
        const int16_t radius = stick == 0 ? g.stick_radius : g.right_stick_radius;
        const int16_t offset =
            std::max<int16_t>(0, static_cast<int16_t>(radius - kStickDirRimInset));

        return center
               + Point<int16_t>(static_cast<int16_t>(kStickDirDx[dir] * offset),
                                static_cast<int16_t>(kStickDirDy[dir] * offset));
    }

    int VirtualGamepad::hit_stick_direction(const Geometry &g,
                                            Point<int16_t> pos,
                                            bool drag_targets) const {
        if ((!visible_ && !reveal_all_) || editing_) {
            return -1;
        }

        for (int stick = 0; stick < 2; ++stick) {
            const uint8_t control = stick == 0 ? CONTROL_LEFT_STICK
                                               : CONTROL_RIGHT_STICK;

            if (control_hidden(control)) {
                continue;
            }

            const int16_t hit_radius = kButtonRadius - 2;

            if (!drag_targets && !stick_show_always_[stick]
                && stick_dir_fade_[stick] <= 0.0f) {
                continue;
            }

            for (int dir = 0; dir < 4; ++dir) {
                const int index = stick * 4 + dir;
                const Keyboard::Mapping &mapping = stick_mapping_[index];

                if (!drag_targets) {
                    if (mapping.type == KeyType::Id::NONE) {
                        continue;
                    }

                    if (!stick_show_always_[stick] && is_direction_mapping(mapping)) {
                        continue;
                    }
                }

                const Point<int16_t> center = stick_dir_center(g, stick, dir);
                if (inside_circle(pos, center, hit_radius)) {
                    return index;
                }
            }
        }

        return -1;
    }

    int VirtualGamepad::hit_button(const Geometry &g, Point<int16_t> pos) const {
        for (size_t i = 0; i < BUTTON_COUNT; ++i) {
            if (control_hidden(layout_control(static_cast<ButtonIndex>(i)))) {
                continue;
            }

            if (inside_circle(pos,
                              g.buttons[i].center,
                              g.buttons[i].radius + kHitPadding)) {
                return static_cast<int>(i);
            }
        }

        return -1;
    }

    int VirtualGamepad::hit_edit_control(const Geometry &g, Point<int16_t> pos) const {
        for (int index = 0; index < 8; ++index) {
            const Point<int16_t> center =
                stick_dir_center(g, index / 4, index % 4);
            if (inside_circle(pos, center, kButtonRadius + 2)) {
                return STICK_DIR_POPUP_BASE + index;
            }
        }

        for (size_t i = BUTTON_COUNT; i-- > 0;) {
            if (inside_circle(pos,
                              g.buttons[i].center,
                              g.buttons[i].radius + kHitPadding)) {
                return static_cast<int>(layout_control(static_cast<ButtonIndex>(i)));
            }
        }

        // Hidden controls keep a ghost in edit mode so they can be selected and shown again,
        // so the gameplay visibility checks in hit_stick/hit_right_stick must not apply here.
        if (inside_circle(pos, g.stick, g.stick_radius + kHitPadding)) {
            return CONTROL_LEFT_STICK;
        }

        if (inside_circle(pos, g.right_stick, g.right_stick_radius + kHitPadding)) {
            return CONTROL_RIGHT_STICK;
        }

        if (hit_clock(g, pos)) {
            return CONTROL_CLOCK;
        }

        return -1;
    }

    void VirtualGamepad::toggle() {
        visible_ = !visible_;

        if (!visible_) {
            release_inputs();
            view_mode_ = false;
            clear_view_tooltip();
            Sound(Sound::Name::MENU_DOWN).play();
        } else {
            update();
            Sound(Sound::Name::MENU_UP).play();
        }
    }

    void VirtualGamepad::toggle_view_mode() {
        view_mode_ = !view_mode_;

        if (view_mode_) {
            release_inputs();
        } else {
            clear_view_tooltip();
        }
    }

    void VirtualGamepad::clear_view_tooltip() {
        UI::get().clear_tooltip(Tooltip::Parent::VIRTUAL_GAMEPAD);
    }

    void VirtualGamepad::show_view_tooltip(const Keyboard::Mapping &mapping,
                                           Point<int16_t> anchor) {
        if (mapping.type == KeyType::Id::ITEM) {
            UI::get().show_item(Tooltip::Parent::VIRTUAL_GAMEPAD,
                                mapping.action,
                                anchor);
            return;
        }

        if (mapping.type == KeyType::Id::SKILL) {
            const SkillBook &skills = Stage::get().get_player().get_skills();
            UI::get().show_skill(Tooltip::Parent::VIRTUAL_GAMEPAD,
                                 mapping.action,
                                 skills.get_level(mapping.action),
                                 skills.get_masterlevel(mapping.action),
                                 skills.get_expiration(mapping.action),
                                 anchor);
            return;
        }

        clear_view_tooltip();
    }

    void VirtualGamepad::enter_edit_mode() {
        view_mode_ = false;
        reveal_all_ = false;
        clock_tap_pending_ = false;
        clock_double_candidate_ = false;
        clock_has_last_tap_ = false;
        clear_view_tooltip();
        editing_ = true;
        visible_ = true;
        update_edit_hide_text();
        release_inputs();
    }

    void VirtualGamepad::exit_edit_mode() {
        if (!editing_) {
            return;
        }

        editing_ = false;
        clock_long_fired_ = false;
        popup_control_ = -1;

        for (auto &entry : touches_) {
            if (entry.second.kind == TouchKind::DRAG
                || entry.second.kind == TouchKind::PENDING
                || entry.second.kind == TouchKind::SLIDER
                || entry.second.kind == TouchKind::SIZE_SLIDER
                || entry.second.kind == TouchKind::CLOCK_SLIDER
                || entry.second.kind == TouchKind::BGM_SLIDER
                || entry.second.kind == TouchKind::SFX_SLIDER) {
                entry.second.kind = TouchKind::IGNORE;
            }
        }

        save_layout();
        save_style();
        save_audio_settings();
    }

    void VirtualGamepad::move_drag(const TouchState &touch, Point<int16_t> position) {
        const Geometry base = base_geometry();
        const Point<int16_t> target(
            static_cast<int16_t>(position.x() + touch.grab_x),
            static_cast<int16_t>(position.y() + touch.grab_y));

        if (touch.button == CONTROL_CLOCK) {
            const Point<int16_t> clamped =
                clamp_box(target, kClockWidth / 2, kClockHeight / 2);
            offsets_[CONTROL_CLOCK] = clamped - base.clock;
        } else if (touch.button == CONTROL_LEFT_STICK) {
            const Point<int16_t> clamped =
                clamp_center(target, control_radius(CONTROL_LEFT_STICK));
            offsets_[CONTROL_LEFT_STICK] = clamped - base.stick;
            thumb_offset_ = Point<int16_t>(0, 0);
        } else if (touch.button == CONTROL_RIGHT_STICK) {
            const Point<int16_t> clamped =
                clamp_center(target, control_radius(CONTROL_RIGHT_STICK));
            offsets_[CONTROL_RIGHT_STICK] = clamped - base.right_stick;
            right_thumb_offset_ = Point<int16_t>(0, 0);
        } else {
            const int button = button_for_control(touch.button);

            if (button < 0) {
                return;
            }

            const Point<int16_t> clamped =
                clamp_center(target, control_radius(touch.button));
            offsets_[touch.button] = clamped - base.buttons[button].center;
        }
    }

    void VirtualGamepad::load_layout(const std::string &stored) {
        std::istringstream stream(stored);
        std::string entry;

        while (std::getline(stream, entry, ';')) {
            const size_t equals = entry.find('=');

            if (equals == std::string::npos) {
                continue;
            }

            std::istringstream head(entry.substr(0, equals));
            int control = -1;

            if (!(head >> control) || control < 0 || control >= CONTROL_COUNT) {
                continue;
            }

            std::istringstream body(entry.substr(equals + 1));
            int dx = 0;
            int dy = 0;

            if (!(body >> dx)) {
                continue;
            }

            body.ignore(1);

            if (!(body >> dy)) {
                continue;
            }

            offsets_[control] = Point<int16_t>(
                static_cast<int16_t>(std::clamp(dx, -32000, 32000)),
                static_cast<int16_t>(std::clamp(dy, -32000, 32000)));
        }
    }

    void VirtualGamepad::save_layout() const {
        send_layout();
    }

    void VirtualGamepad::press_button(uint8_t index) {
        NativeChat::sink();

        if (index == BTN_VIEW) {
            toggle_view_mode();
            button_held_[index] = true;
            return;
        }

        button_held_[index] = true;

        if (kButtonCodes[index] == 0) {
            Gamepad::get().on_virtual_slot(kButtonSlots[index], true);
            return;
        }

        Gamepad::get().on_virtual_key(kButtonCodes[index], true);
    }

    void VirtualGamepad::release_button(uint8_t index) {
        if (!button_held_[index]) {
            return;
        }

        button_held_[index] = false;

        if (index == BTN_VIEW) {
            return;
        }

        if (kButtonCodes[index] == 0) {
            Gamepad::get().on_virtual_slot(kButtonSlots[index], false);
            return;
        }

        Gamepad::get().on_virtual_key(kButtonCodes[index], false);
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

    void VirtualGamepad::update_right_stick(const Geometry &g, Point<int16_t> pos) {
        float dx = static_cast<float>(pos.x() - g.right_stick.x());
        float dy = static_cast<float>(pos.y() - g.right_stick.y());
        const float distance = std::hypot(dx, dy);

        if (distance > static_cast<float>(g.right_stick_radius)) {
            const float scale = static_cast<float>(g.right_stick_radius) / distance;
            dx *= scale;
            dy *= scale;
        }

        right_thumb_offset_ = Point<int16_t>(static_cast<int16_t>(std::lround(dx)),
                                             static_cast<int16_t>(std::lround(dy)));

        const double reach = static_cast<double>(g.right_stick_radius) * kStickReach;
        const double axis_x = std::clamp(static_cast<double>(dx) / reach, -1.0, 1.0);
        const double axis_y = std::clamp(static_cast<double>(dy) / reach, -1.0, 1.0);

        if (!right_stick_held_ && std::hypot(axis_x, axis_y) > Constants::STICK_DEADZONE) {
            NativeChat::sink();
        }

        right_stick_held_ = true;
        Gamepad::get().set_right_stick(axis_x, axis_y);
    }

    void VirtualGamepad::reset_right_stick() {
        right_thumb_offset_ = Point<int16_t>(0, 0);

        if (right_stick_held_) {
            right_stick_held_ = false;
            Gamepad::get().set_right_stick(0.0, 0.0);
        }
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
        reset_right_stick();

        for (uint8_t i = 0; i < BUTTON_COUNT; ++i) {
            release_button(i);
        }

        for (auto &entry : touches_) {
            if (entry.second.kind == TouchKind::STICK
                || entry.second.kind == TouchKind::RSTICK
                || entry.second.kind == TouchKind::BUTTON
                || entry.second.kind == TouchKind::PENDING
                || entry.second.kind == TouchKind::SLIDER
                || entry.second.kind == TouchKind::SIZE_SLIDER
                || entry.second.kind == TouchKind::CLOCK_SLIDER
                || entry.second.kind == TouchKind::BGM_SLIDER
                || entry.second.kind == TouchKind::SFX_SLIDER
                || entry.second.kind == TouchKind::DRAG) {
                entry.second.kind = TouchKind::IGNORE;
            }
        }
    }

    void VirtualGamepad::release_touch(const TouchState &touch, bool cancelled) {
        switch (touch.kind) {
            case TouchKind::PENDING:
                if (!cancelled) {
                    select_control(touch.button);
                }
                break;
            case TouchKind::SLIDER:
            case TouchKind::SIZE_SLIDER:
            case TouchKind::CLOCK_SLIDER:
                save_style();
                break;
            case TouchKind::BGM_SLIDER:
            case TouchKind::SFX_SLIDER:
                save_audio_settings();
                break;
            case TouchKind::CLOCK: {
                clock_held_ = false;
                clock_touch_ = -1;
                const bool was_long = clock_long_fired_;
                const bool double_tap = clock_double_candidate_;
                const bool had_pending_commit = clock_tap_pending_;
                clock_long_fired_ = false;
                clock_double_candidate_ = false;
                clock_tap_pending_ = false;

                if (cancelled || was_long) {
                    clock_has_last_tap_ = false;
                    if (cancelled && had_pending_commit) {
                        clock_tap_pending_ = true;
                    }
                    break;
                }

                if (editing_) {
                    clock_has_last_tap_ = false;
                    exit_edit_mode();
                } else if (reveal_all_) {
                    reveal_all_ = false;
                    clock_has_last_tap_ = false;
                    release_inputs();
                } else if (double_tap) {
                    clock_has_last_tap_ = false;
                    visible_ = clock_pre_tap_visible_;
                    reveal_all_ = true;
                    view_mode_ = false;
                    clear_view_tooltip();
                    release_inputs();
                } else {
                    clock_pre_tap_visible_ = visible_;
                    toggle();
                    clock_has_last_tap_ = true;
                    clock_last_tap_time_ = std::chrono::steady_clock::now();
                    clock_pending_tap_time_ = clock_last_tap_time_;
                    clock_tap_pending_ = true;
                }
                break;
            }
            case TouchKind::STICK:
                reset_stick();
                break;
            case TouchKind::RSTICK:
                reset_right_stick();
                break;
            case TouchKind::BUTTON:
                release_button(touch.button);
                break;
            case TouchKind::DRAG:
                save_layout();
                break;
            default:
                break;
        }
    }
}  // namespace ms
