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

#include "../Error.h"
#include "../Template/Point.h"
#include "../Template/Singleton.h"
#include "glfm.h"
#include <functional>
#include <string>
#include <unistd.h>
#include <iostream>
#include <unistd.h>
#define GetCurrentDir getcwd

namespace ms {
    class Window : public Singleton<Window> {
    public:
        Window();

        ~Window() override;

        Error init(GLFMDisplay *pApp);

        Error init_window();

        void update();

        void begin();

        void end();

        // Present a fully black frame before running the procedure. An optional loading step
        // keeps the screen black until it returns true, then the scene fades back in.
        // onPresented runs once after the first fully faded-in frame has been swapped.
        void fadeout(uint16_t millis,
                     std::function<void()> fadeprocedure,
                     std::function<bool()> loadingstep = {},
                     std::function<void()> onPresented = {});

        // Whether the screen is showing the scene at full strength. A transition takes the whole
        // picture down and back up, and anything that is not part of that picture - a platform
        // window floating over the surface, for one - has to wait for it to finish before it looks
        // like it belongs to the scene rather than like it arrived during the loading screen.
        bool is_faded_in() const;

        // Which way the screen is moving. A thing that is not part of the picture fades alongside it
        // rather than inside it, and to do that it has to know when the going starts - the end it can
        // already read off `is_faded_in`.
        bool is_fading_out() const;

        bool is_fading_in() const;

        // A transition owns input and native overlays until the screen is fully faded in.
        bool is_loading() const;

        void set_clipboard(const std::string &text) const;

        std::string get_clipboard() const;

        // Ends the application for good. glfm owns the render loop on its own thread, so unlike
        // the desktop build there is no loop condition to return from: the activity is asked to
        // remove its task and the process is terminated here.
        void terminate();

        void move_cursor(double x, double y);

        // Whether the press being delivered right now came out of a committed hold or drag rather
        // than out of a tap. Only this layer knows the difference — a tap sends its press and its
        // lift inside one event, a hold sends the press while the finger is still down — and a
        // widget that does both with one icon, like a quick-slot button that triggers on a tap and
        // picks up on a hold, cannot tell them apart on its own.
        bool is_hold_press() const;

        // Whether a finger is currently resting on the screen. A press delivered on the way up
        // cannot tell a tap from the lift of a hold on its own; a control that repeats while
        // held needs to know whether the finger is still down.
        bool is_touch_down() const;

        // Whether the touch that last ended was taken away by the system (a screen-edge gesture)
        // instead of being lifted by the player. A gesture ended that way is not a tap.
        bool is_touch_cancelled() const;

        // Translate a touch position in surface pixels from the top left into the space the
        // interface is laid out in, undoing the letterbox offset and the interface's own scale.
        Point<double_t> to_ui(double x, double y) const;

        // Surface pixels per interface unit and the centring offsets of the view box, for
        // overlays that place themselves in surface pixels (the native chat window).
        double get_scale() const;
        int32_t get_offset_x() const;
        int32_t get_offset_y() const;

        GLFMDisplay* get_display();

    private:
        void update_opc();

        // Stretch the game view over the surface, keeping its aspect and centring it.
        void update_viewport();

        GLFMDisplay *display;
        float opacity_;
        float opc_step_;
        float fade_in_step_ = 0.0f;
        bool black_frame_presented_ = false;
        bool loading_ = false;
        // Surface pixels per game unit, and the centring offsets of the view box.
        double scale_ = 1.0;
        int32_t offset_x_ = 0;
        int32_t offset_y_ = 0;
        // The view box and the surface around it, which the frame has to be stretched onto.
        int32_t box_width_ = 0;
        int32_t box_height_ = 0;
        int32_t surface_width_ = 0;
        int32_t surface_height_ = 0;
        std::function<void()> fade_procedure_;
        std::function<bool()> loading_step_;
        std::function<void()> visible_callback_;
    };
}  // namespace ms