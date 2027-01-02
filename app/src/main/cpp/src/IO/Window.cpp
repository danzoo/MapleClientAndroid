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
#include "Window.h"
#include "../Configuration.h"
#include "../Constants.h"
#include "../Audio/Audio.h"
#include "../Graphics/GraphicsGL.h"
#include "../Graphics/PanelRenderer.h"
#include "../Graphics/OverlayRenderer.h"
#include "../Graphics/UIRenderer.h"
#include "../Timer.h"
#include "../Util/StringHandling.h"
#include "UI.h"
#include "stb/stb_image.h"
#include "GLES3/gl32.h"
#include "gl.h"
#include "Char.h"
#include "MapPortals.h"
#include "Singleton.h"
#include "Stage.h"
#include "NativeChat.h"
#include "NativeTooltip.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>
#include <EGL/egl.h>
#include <android/log.h>
#include <android/native_activity.h>
#include <jni.h>

#include "Gamepad.h"
#include "VirtualGamepad.h"

namespace ms {
    Window::Window() :
            display(nullptr),
            opacity_(1.0f),
            opc_step_(0.0f) {
    }

    Window::~Window() {
        display = nullptr;
//        glfmTerminate();
    }

    bool key_callback(GLFMDisplay *display, GLFMKeyCode keyCode, GLFMKeyAction action,
                      int modifiers) {
        std::cout << "key_callback" << keyCode << " action " << action << std::endl;

        // The device's volume keys are the keys with no mapping of their own, and claiming to have
        // handled one is what stops the framework from showing its own volume slider.
        if (keyCode == GLFMKeyCodeUnknown) {
            return false;
        }

        if (action != GLFMKeyActionReleased) {
            // A key that arrives is the reader working with the game - on this device every key that
            // reaches here is a controller's, and it is the controller the window gets out of the way
            // for.
            NativeChat::sink();
        }

        if (Gamepad::get().on_key(keyCode, action != GLFMKeyActionReleased)) {
            return true;
        }

        UI::get().send_key(keyCode, action != GLFMKeyActionReleased);
        return true;
    }

    void char_callback(GLFMDisplay *display, const char *string, int modifiers) {
        // GLFM hands over UTF-8; the C locale mbstowcs that used to sit here rejected every
        // non-ASCII character, so an IME's Chinese commit was dropped before reaching the field.
        for (uint32_t codepoint : string_conversion::to_utf8_vector(string)) {
            if (codepoint >= ' ' && codepoint != 0x7F) {
                UI::get().send_key(codepoint);
            }
        }
    }

    std::chrono::time_point<std::chrono::steady_clock> start =
            ContinuousTimer::get().start();

    std::chrono::time_point<std::chrono::steady_clock> click_start_time;

    // Touch is the only pointer this device has. A single finger swiping vertically scrolls the
    // window under it, row by row; a finger put down on a window's title strip drags that window
    // right away; holding still for ~500 ms picks up an icon or grabs the slider thumb, exactly as
    // before. Scroll-vs-hold is decided by whichever threshold the finger crosses first.
    //
    // A window may opt out of the hold and ask for a plain drag instead, which is what the
    // controller binding window does: it reports CAN_DRAG under its icons, and a finger that
    // started on one and then moved picks that icon up instead of scrolling.
    int active_touches = 0;
    int touch_mode = 0;  // 0 undecided, 1 hold-grab/click, 2 scroll, 3 window drag, 4 icon already grabbed, 5 pinch
    double touch_start_x = 0.0;
    double touch_start_y = 0.0;
    double scroll_last_y = 0.0;
    double scroll_acc = 0.0;
    bool touch_draggable = false;
    bool touch_cancelled = false;

    struct TrackedTouch {
        int id = -1;
        double x = 0.0;
        double y = 0.0;
    };

    // The two fingers a pinch is measured from, in surface pixels.
    TrackedTouch tracked_touches[2];
    double pinch_last_mid_x = 0.0;
    double pinch_last_mid_y = 0.0;
    double pinch_last_dist = 0.0;
    double pinch_pan_acc_x = 0.0;
    double pinch_pan_acc_y = 0.0;

    void track_touch_begin(int id, double x, double y) {
        for (auto &t : tracked_touches) {
            if (t.id == id) {
                t.x = x;
                t.y = y;
                return;
            }
        }
        for (auto &t : tracked_touches) {
            if (t.id < 0) {
                t.id = id;
                t.x = x;
                t.y = y;
                return;
            }
        }
    }

    void track_touch_move(int id, double x, double y) {
        for (auto &t : tracked_touches) {
            if (t.id == id) {
                t.x = x;
                t.y = y;
                return;
            }
        }
    }

    void track_touch_end(int id) {
        for (auto &t : tracked_touches) {
            if (t.id == id) {
                t.id = -1;
                return;
            }
        }
    }

    void clear_tracked_touches() {
        for (auto &t : tracked_touches) {
            t.id = -1;
        }
    }

    int tracked_touch_count() {
        int count = 0;
        for (auto &t : tracked_touches) {
            if (t.id >= 0) {
                ++count;
            }
        }
        return count;
    }

    bool tracked_pair(Point<double_t> &first, Point<double_t> &second) {
        int found = 0;
        for (auto &t : tracked_touches) {
            if (t.id < 0) {
                continue;
            }
            Point<double_t> p = Window::get().to_ui(t.x, t.y);
            if (found == 0) {
                first = p;
            } else {
                second = p;
            }
            ++found;
        }
        return found >= 2;
    }

    void begin_pinch_baseline() {
        Point<double_t> a, b;
        if (!tracked_pair(a, b)) {
            pinch_last_dist = 0.0;
            return;
        }
        pinch_last_mid_x = (a.x() + b.x()) * 0.5;
        pinch_last_mid_y = (a.y() + b.y()) * 0.5;
        const double dx = a.x() - b.x();
        const double dy = a.y() - b.y();
        pinch_last_dist = std::sqrt(dx * dx + dy * dy);
        pinch_pan_acc_x = 0.0;
        pinch_pan_acc_y = 0.0;
    }

    // Set while the press being sent is the one a hold or a drag commits to, and clear for the press
    // a tap synthesises on the way up. See Window::is_hold_press().
    bool hold_press = false;

    // Surface pixels one finger travels per row scrolled. Rows are the smallest unit there is,
    // so a swipe never leaves a list between two rows.
    constexpr double SCROLL_ROW_PX = 60.0;

    // View units of travel that commit an undecided finger to scrolling instead of waiting out the
    // hold-to-drag timeout. Scaled by the display so it stays roughly the same distance under the
    // finger: a fixed 12 surface pixels was barely half a millimetre on a 1080p phone, so the natural
    // roll of a thumb during a tap crossed it first, became a scroll, and swallowed the button click
    // (the YES on an NPC dialog could not be answered at all).
    constexpr double SCROLL_SLOP_UNITS = 16.0;

    // The sticks report as often as they are looked at, so only a stick that has actually been pushed
    // out of its resting place is the reader steering.
    bool stick_moved(double x, double y) {
        return std::abs(x) >= 0.1 || std::abs(y) >= 0.1;
    }

    void joystick_axis_callback(GLFMDisplay *display, double x, double y) {
        if (stick_moved(x, y)) {
            NativeChat::sink();
        }

        Gamepad::get().set_left_stick(x, y);
    }

    void joystick_axis2_callback(GLFMDisplay *display, double x, double y) {
        if (stick_moved(x, y)) {
            NativeChat::sink();
        }

        Gamepad::get().set_right_stick(x, y);
    }

    bool mousekey_callback(GLFMDisplay *display, int touch, GLFMTouchPhase phase,
                           double x, double y) {
        // The on-screen gamepad reads touches in the interface's own space and takes a finger
        // whole, so a thumb on the stick or a button never also moves the cursor or taps a slot.
        const Point<double_t> ui_pos = Window::get().to_ui(x, y);
        const Point<int16_t> ui_point(static_cast<int16_t>(std::lround(ui_pos.x())),
                                      static_cast<int16_t>(std::lround(ui_pos.y())));
        const double scroll_slop =
                std::max(12.0, SCROLL_SLOP_UNITS * Window::get().get_scale());

        if (UI::get().get_cursor_state() != Cursor::State::GRABBING
            && !(phase == GLFMTouchPhaseBegan
                 && UI::get().tooltip_action_at(ui_point))
            && VirtualGamepad::get().on_touch(touch, phase, ui_point)) {
            return true;
        }

        // While a scroll gesture owns the finger the cursor is frozen where scrolling began.
        // send_scroll routes to the window under the cursor, so freezing it keeps that same window
        // scrolling no matter where the finger drifts; the frozen position is also what the release
        // reads, so the gesture cannot end as a tap somewhere else on the page.
        // A finger landing while another already rests on the screen starts a two-finger gesture:
        // it must not move the cursor to itself first, or the press it replays would drag the
        // window or the map to the second finger before the pinch is even measured.
        const bool extra_finger = phase == GLFMTouchPhaseBegan && active_touches > 0;

        if (touch_mode != 2 && touch_mode != 5 && !extra_finger) {
            Window::get().move_cursor(x, y);
        }

        if (phase == GLFMTouchPhaseBegan) {
            track_touch_begin(touch, x, y);
        } else if (phase == GLFMTouchPhaseMoved) {
            track_touch_move(touch, x, y);
        } else if (phase == GLFMTouchPhaseEnded || phase == GLFMTouchPhaseCancelled) {
            track_touch_end(touch);
        }

        switch (phase) {
            case GLFMTouchPhaseHover:
                break;
            case GLFMTouchPhaseBegan: {
                click_start_time = std::chrono::steady_clock::now();
                active_touches++;

                if (active_touches == 1) {
                    touch_start_x = x;
                    touch_start_y = y;
                    scroll_last_y = y;
                    scroll_acc = 0.0;
                    touch_draggable = false;
                    hold_press = false;
                    touch_cancelled = false;

                    if (UI::get().get_cursor_state() == Cursor::State::GRABBING) {
                        // An icon is already picked up from a previous gesture. This finger
                        // drags it around; a single stationary tap on release drops it. Do not
                        // press here — a press would drop the icon immediately.
                        touch_mode = 4;
                    } else if (UI::get().cursor_in_drag_area()) {
                        touch_mode = 3;  // title strip: drag the window immediately
                        hold_press = true;
                        UI::get().send_cursor(true);
                    } else {
                        touch_mode = 0;  // wait to see if this is a tap, a swipe or a hold
                        UI::get().send_cursor(false);
                        touch_draggable = UI::get().get_cursor_state()
                                          == Cursor::State::CAN_DRAG;
                    }
                } else {
                    touch_draggable = false;

                    // Finish whatever the first finger had started so both fingers belong to the
                    // pinch, and only pinch when that gesture was a plain drag or still undecided.
                    if (touch_mode == 3) {
                        UI::get().send_cursor(false);
                    }

                    if (tracked_touch_count() >= 2
                        && (touch_mode == 0 || touch_mode == 3)) {
                        touch_mode = 5;
                        begin_pinch_baseline();
                    } else {
                        // Scrolling is single-finger only; a second finger cancels the gesture.
                        touch_mode = 0;
                        UI::get().send_cursor(false);
                    }
                }
                break;
            }
            case GLFMTouchPhaseMoved: {
                if (touch_mode == 5) {
                    Point<double_t> a, b;
                    if (tracked_pair(a, b)) {
                        const double mid_x = (a.x() + b.x()) * 0.5;
                        const double mid_y = (a.y() + b.y()) * 0.5;
                        const double dx = a.x() - b.x();
                        const double dy = a.y() - b.y();
                        const double dist = std::sqrt(dx * dx + dy * dy);
                        const float scale = (pinch_last_dist > 1.0 && dist > 1.0)
                                ? static_cast<float>(dist / pinch_last_dist)
                                : 1.0f;
                        pinch_pan_acc_x += mid_x - pinch_last_mid_x;
                        pinch_pan_acc_y += mid_y - pinch_last_mid_y;
                        const int16_t delta_x = static_cast<int16_t>(std::lround(pinch_pan_acc_x));
                        const int16_t delta_y = static_cast<int16_t>(std::lround(pinch_pan_acc_y));
                        pinch_pan_acc_x -= delta_x;
                        pinch_pan_acc_y -= delta_y;
                        pinch_last_mid_x = mid_x;
                        pinch_last_mid_y = mid_y;
                        pinch_last_dist = dist;

                        if (scale != 1.0f || delta_x != 0 || delta_y != 0) {
                            UI::get().send_pinch(
                                    Point<int16_t>(static_cast<int16_t>(std::lround(mid_x)),
                                                   static_cast<int16_t>(std::lround(mid_y))),
                                    scale,
                                    Point<int16_t>(delta_x, delta_y));
                        }
                    }
                    break;
                }

                if (active_touches != 1) {
                    break;
                }

                if (touch_mode == 3) {
                    UI::get().send_cursor(true);
                    break;
                }

                if (touch_mode == 4) {
                    // Dragging an already-grabbed icon. move_cursor at the top of this event
                    // re-sends the persisted GRABBING state, so the icon follows the finger.
                    break;
                }

                if (touch_mode == 1) {
                    // The grab was already sent once on the hold transition below. move_cursor at
                    // the top of this event keeps the drag alive through the persisted cursor
                    // state (GRABBING for an icon, VSCROLL_IDLE for the slider thumb), so sending
                    // another press here would re-click and drop-then-regrab every frame.
                    break;
                }

                if (touch_mode == 2) {
                    scroll_acc += y - scroll_last_y;
                    scroll_last_y = y;

                    while (scroll_acc >= SCROLL_ROW_PX) {
                        scroll_acc -= SCROLL_ROW_PX;
                        UI::get().send_scroll(1.0);
                    }

                    while (scroll_acc <= -SCROLL_ROW_PX) {
                        scroll_acc += SCROLL_ROW_PX;
                        UI::get().send_scroll(-1.0);
                    }
                    break;
                }

                // touch_mode == 0: still undecided between a tap, a swipe and a hold.
                double dx = x - touch_start_x;
                double dy = y - touch_start_y;
                double adx = dx < 0.0 ? -dx : dx;
                double ady = dy < 0.0 ? -dy : dy;

                if (touch_draggable && (adx > scroll_slop || ady > scroll_slop)) {
                    // The finger landed on an icon a drag may start on, so it means that icon and
                    // not a scroll. The cursor has since travelled with the finger, so put it back
                    // where the touch began before pressing.
                    touch_mode = 1;
                    hold_press = true;
                    Window::get().move_cursor(touch_start_x, touch_start_y);
                    UI::get().send_cursor(true);
                    break;
                }

                if (ady > scroll_slop && ady > adx) {
                    touch_mode = 2;  // a vertical swipe scrolls
                    scroll_last_y = y;
                    scroll_acc = 0.0;
                    // Committing to a scroll takes down whatever preview was up: the finger is no
                    // longer tapping the thing it started on, and the cursor stays where it is.
                    UI::get().clear_tooltip();
                    break;
                }

                auto diff_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - click_start_time).count();
                if (diff_ms > 500) {
                    touch_mode = 1;  // held still: pick up the icon / grab the slider thumb once
                    hold_press = true;
                    // The finger may already have travelled off the icon before this first
                    // Moved arrives; the grab belongs to what the touch began on.
                    Window::get().move_cursor(touch_start_x, touch_start_y);
                    UI::get().send_cursor(true);
                    break;
                }

                // Still undecided: only move the cursor, so the hit query the release will press
                // against stays under the finger.
                UI::get().send_cursor(false);
                break;
            }
            case GLFMTouchPhaseEnded:
            case GLFMTouchPhaseCancelled: {
                touch_cancelled = phase == GLFMTouchPhaseCancelled;

                if (active_touches > 0) {
                    active_touches--;
                }

                if (active_touches == 0) {
                    clear_tracked_touches();
                }

                if (touch_mode == 5) {
                    // The pinch ends with the first finger that lifts; the one left behind is
                    // ignored until it lifts too so it cannot read as a tap.
                    if (active_touches == 0) {
                        touch_mode = 0;
                    }
                    break;
                }

                if (touch_mode == 2) {
                    touch_mode = 0;
                    break;  // a finger that was scrolling never taps on the way up
                }

                if (touch_mode == 3) {
                    UI::get().send_cursor(false);
                    touch_mode = 0;
                    break;  // the drag already moved the window; no tap on top of it
                }

                bool cancelled = phase == GLFMTouchPhaseCancelled;

                auto down_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - click_start_time).count();
                double adx = std::fabs(x - touch_start_x);
                double ady = std::fabs(y - touch_start_y);
                bool stationary = (adx > ady ? adx : ady) <= scroll_slop;

                if (cancelled) {
                    // A drag the system stole mid-flight (a home gesture taking the touch stream)
                    // must not leave the icon glued to a finger that is gone: put it back. A hold
                    // that never moved keeps its sticky grab, exactly as a normal release would.
                    if (!stationary
                        && UI::get().get_cursor_state() == Cursor::State::GRABBING) {
                        UI::get().cancel_drag();
                        UI::get().send_cursor(false);
                    }
                    touch_mode = 0;
                    break;  // a cancelled finger neither taps nor drops anything
                }

                if (touch_mode == 4) {
                    // This finger went down on an already-grabbed icon.
                    touch_mode = 0;
                    if (stationary) {
                        // A single tap while holding: drop the icon here.
                        UI::get().send_cursor(true);
                        UI::get().send_cursor(false);
                    }
                    // Otherwise it was a drag: the icon stays grabbed and follows the next finger.
                    break;
                }

                if (touch_mode == 1) {
                    // Grabbed during this gesture by holding past the timeout.
                    touch_mode = 0;
                    if (UI::get().get_cursor_state() == Cursor::State::GRABBING) {
                        if (stationary) {
                            // Held the item without dragging it: keep it grabbed (sticky). A
                            // later single tap (touch_mode 4) drops it. Leaving the state
                            // GRABBING is what makes the next Began see it as already picked up.
                            break;
                        }
                        // Held AND dragged to a new spot: drop it here — the classic
                        // grab-drag-release. send_cursor(true) toggles UIStateGame's
                        // if(dragged_icon_) drop branch at the release position.
                        UI::get().send_cursor(true);
                        UI::get().send_cursor(false);
                        break;
                    }
                    // Held without grabbing anything: the hold transition already sent the press the
                    // control acts on, so releasing must not press it again (a second click sound on
                    // plain buttons, and a second action on world-select buttons). Drag-style controls
                    // (slider thumb, scroll strips) hold VSCROLL_IDLE, which move_cursor at the top of
                    // this callback already re-sends as the release position; the send_cursor(false)
                    // below then ends their drag.
                } else {
                    // touch_mode == 0: never committed to a scroll, a window drag or a hold-move.
                    touch_mode = 0;

                    if (stationary && down_ms > 500
                        && (UI::get().get_cursor_state() == Cursor::State::CAN_GRAB
                            || UI::get().get_cursor_state()
                               == Cursor::State::CAN_DRAG)) {
                        // A long press that never moved (no Moved events to trip the timeout
                        // above): pick the item up now and keep holding it, same sticky grab. An
                        // icon that only a hold picks up (CAN_DRAG) has to be caught here too, or a
                        // finger that holds without jittering would read as a tap.
                        hold_press = true;
                        UI::get().send_cursor(true);
                        break;
                    }

                    // A quick tap is a press of its own. The window it lands on decides what a
                    // press that was not a hold means: an item takes it as "show me this", a
                    // button as the click.
                    UI::get().send_cursor(true);
                }

                auto diff_ms = ContinuousTimer::get().stop(start) / 1000;
                start = ContinuousTimer::get().start();

                if (diff_ms > 10 && diff_ms < 200) {
                    UI::get().doubleclick();
                }
                UI::get().send_cursor(false);
                break;
            }
        }

        return true;
    }

    bool Window::is_hold_press() const {
        return hold_press;
    }

    bool Window::is_touch_down() const {
        return active_touches > 0;
    }

    bool Window::is_touch_cancelled() const {
        return touch_cancelled;
    }

    void Window::move_cursor(double x, double y) {
        Point<double_t> ui_pos = to_ui(x, y);
        auto pos = Point<int16_t>(static_cast<int16_t>(ui_pos.x()),
                                  static_cast<int16_t>(ui_pos.y()));
        UI::get().send_cursor(pos);
    }

    void focus_callback(GLFMDisplay *display, bool focused) {
        UI::get().send_focus(focused);
    }

    void close_callback(GLFMDisplay *display) {
        UI::get().send_close();
    }

    void background_callback(GLFMDisplay *display) {
        (void)display;
        // Nothing is initialised until the first rendered frame, so there is no game to advance yet.
        if (program_ == 0) {
            return;
        }

        if (game.is_running()) {
            game.background_frame();
        }
    }

    // The rate the frames actually reach the panel, measured over a window long enough that the
    // rounding of one frame cannot show. The cap itself is not here: it is the render loop's own
    // deadline, which waits before calling this function rather than letting the frame through and
    // refusing it afterwards, so every callback here draws and every drawing is swapped.
    void count_frames() {
        using clock = std::chrono::steady_clock;
        constexpr uint16_t WINDOW = 120;

        static clock::time_point window;
        static uint16_t frames = 0;

        if (!Configuration::get().get_show_fps()) {
            return;
        }

        const clock::time_point now = clock::now();
        if (frames++ == 0) {
            window = now;
        }

        if (frames == WINDOW) {
            // The window is timed between the first frame in it and the last, so it holds one
            // interval fewer than the count.
            const double seconds = std::chrono::duration<double>(now - window).count();
            __android_log_print(ANDROID_LOG_INFO, "Window", "present %.1f fps",
                                 (frames - 1) / seconds);
            frames = 0;
        }
    }

    void onDraw(GLFMDisplay *display) {
        if (ms::program_ == 0) {
            program_ = glCreateProgram();
            GraphicsGL::get().init(display);
            GraphicsGL::get().reinit();
            // One buffer swap per vsync, so a frame cannot be thrown at the panel faster than the
            // panel takes them and the queue never runs ahead of the picture.
            eglSwapInterval(eglGetCurrentDisplay(), 1);
            // The cap itself, held at the source: glfm's loop waits until the next frame is due before
            // calling this function, so onDraw runs at FRAME_RATE on a panel of any rate rather than
            // being entered more often and refused afterwards. Naming the rate to the compositor as
            // well so that a panel faster than the cap serves frames at the cap rather than at its own
            // rate, which is what leaves a frame the whole 1/60 to work in.
            glfmSetFrameRate(display, static_cast<float>(Constants::FRAME_RATE));
            __android_log_print(ANDROID_LOG_INFO, "Window", "panel %.0f Hz, capped at %.0f fps",
                                glfmGetDisplayRefreshRate(display), Constants::FRAME_RATE);
            Char::init();
            DamageNumber::init();
            MapPortals::init();
            Stage::get().init();
            UI::get().init();
        }

        count_frames();

        if (game.is_running()) {
            Gamepad::get().update();
            // The whole loop body, paced by the clock inside it: this frame is worth however many
            // updates the time since the last one buys, and the picture is drawn at the moment
            // between them that is left over. Held to FRAME_RATE by the deadline above, so the two
            // rates are set independently of each other.
            game.frame();
        } else {
            // Only reached once the interface has been quit, which is after the last picture this run
            // will want: the surface is left showing black rather than whatever it was created with.
            int surface_width, surface_height;
            glfmGetDisplaySize(display, &surface_width, &surface_height);

            glViewport(0, 0, surface_width, surface_height);
            glDisable(GL_SCISSOR_TEST);
            glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            glfmSwapBuffers(display);
        }
    }

    Error Window::init(GLFMDisplay *pApp) {
        display = pApp;
        glfmSetDisplayConfig(display,
                             GLFMRenderingAPIOpenGLES32,
                             GLFMColorFormatRGBA8888,
                             GLFMDepthFormatNone,
                             GLFMStencilFormatNone,
                             GLFMMultisampleNone);
        glfmSetMultitouchEnabled(display, true);
        // The bottom row of the quick-slot strip lies in the last pixels of the screen, which Android
        // keeps for the swipe-up home gesture even while the navigation bar is only hidden: a touch
        // that starts or ends down there is taken by the system, so a drag into that row never
        // finishes. Immersive chrome hands the whole surface, gestures included, to the game.
        glfmSetDisplayChrome(display, GLFMUserInterfaceChromeNone);
        return init_window();
    }

    Error Window::init_window() {
        glfmSetMouseCursor(display, GLFMMouseCursorDefault);
        glfmSetKeyFunc(display, key_callback);
        glfmSetCharFunc(display, char_callback);
        glfmSetRenderFunc(display, onDraw);
        glfmSetBackgroundFunc(display, background_callback);
        glfmSetTouchFunc(display, mousekey_callback);
        glfmJoystickAxisFunc = joystick_axis_callback;
        glfmJoystickAxis2Func = joystick_axis2_callback;
        glfmSetAppFocusFunc(display, focus_callback);
        glfmSetSurfaceDestroyedFunc(display, close_callback);

        return Error::Code::NONE;
    }

    void Window::update() {
        update_opc();
    }

    void Window::update_opc() {
        if (loading_) {
            // Updates may run several times before a draw. Do not start expensive work until
            // end() has actually swapped a completely black picture onto the surface.
            if (!black_frame_presented_) {
                return;
            }

            black_frame_presented_ = false;
            if (fade_procedure_) {
                auto procedure = std::move(fade_procedure_);
                fade_procedure_ = {};
                procedure();
            }

            if (!loading_step_ || loading_step_()) {
                loading_step_ = {};
                loading_ = false;
                opc_step_ = fade_in_step_;
            }
            return;
        }

        if (opc_step_ != 0.0f) {
            opacity_ += opc_step_;

            if (opacity_ >= 1.0f) {
                opacity_ = 1.0f;
                opc_step_ = 0.0f;
            } else if (opacity_ <= 0.0f) {
                opacity_ = 0.0f;
                opc_step_ = 0.0f;
                loading_ = true;
            }
        }
    }

    bool Window::is_faded_in() const {
        // A transition leaves the opacity at one and the step at zero only once it has finished
        // coming back up, so the step has to be asked about as well: a fade that has been started
        // but not yet stepped is still sitting at full strength.
        return opacity_ >= 1.0f && opc_step_ == 0.0f;
    }

    bool Window::is_fading_out() const {
        return opc_step_ < 0.0f;
    }

    bool Window::is_fading_in() const {
        return opc_step_ > 0.0f;
    }

    bool Window::is_loading() const {
        // Keep the input/overlay barrier through fade-in and replacement transitions too.
        // Clearing a loading callback on disconnect must not reopen the old game's controls.
        // A full-opacity update is not yet a presented frame: keep input blocked until end()
        // has swapped that frame and dispatched the field-ready acknowledgement.
        return !is_faded_in() || static_cast<bool>(visible_callback_);
    }

    void Window::begin() {
        GraphicsGL::get().sync_screen_size();
        update_viewport();
        GraphicsGL::get().begin_scene();
        GraphicsGL::get().clear_scene();
    }

    void Window::end() {
        GraphicsGL::get().flush();
        GraphicsGL::get().end_scene(offset_x_, offset_y_, box_width_, box_height_,
                                    surface_width_, surface_height_, opacity_);
        glfmSwapBuffers(display);
        if (loading_ && opacity_ <= 0.0f) {
            black_frame_presented_ = true;
        }
        if (!loading_ && is_faded_in() && visible_callback_) {
            auto callback = std::move(visible_callback_);
            visible_callback_ = {};
            callback();
        }
    }

    void Window::fadeout(uint16_t millis,
                         std::function<void()> fadeproc,
                         std::function<bool()> loadingstep,
                         std::function<void()> onPresented) {
        // A replacement transition (including a lost connection) cancels old callbacks.
        visible_callback_ = std::move(onPresented);
        fade_in_step_ = static_cast<float>(Constants::TIMESTEP)
                        / static_cast<float>(std::max<uint16_t>(millis, 1));
        opc_step_ = -fade_in_step_;
        black_frame_presented_ = false;
        loading_ = false;
        fade_procedure_ = std::move(fadeproc);
        loading_step_ = std::move(loadingstep);
        UI::get().clear_tooltip();
        NativeTooltip::deactivate();
    }

    void Window::set_clipboard(const std::string &text) const {
//        glfwSetClipboardString(glwnd_, text.c_str());
    }

    std::string Window::get_clipboard() const {
//        const char *text = glfwGetClipboardString(glwnd_);

//        return text != nullptr ? text : "";
        return "";
    }

    void Window::update_viewport() {
        int surface_width, surface_height;
        glfmGetDisplaySize(display, &surface_width, &surface_height);

        if (surface_width <= 0 || surface_height <= 0) {
            return;
        }

        // Fit the size the scene is actually being drawn at, which the renderer holds back while a
        // transition fades: a box cut for a resolution the picture isn't drawn at yet leaves that
        // picture in the corner of it.
        const int view_width = GraphicsGL::get().get_screen_width();
        const int view_height = GraphicsGL::get().get_screen_height();

        // Fitting the view by the smaller scale keeps the whole picture and its aspect; anything
        // the surface has to spare on that axis becomes a bar.
        const double scale
                = std::min(static_cast<double>(surface_width) / view_width,
                           static_cast<double>(surface_height) / view_height);
        const int32_t box_width = static_cast<int32_t>(std::lround(view_width * scale));
        const int32_t box_height = static_cast<int32_t>(std::lround(view_height * scale));

        scale_ = scale;
        offset_x_ = (surface_width - box_width) / 2;
        offset_y_ = (surface_height - box_height) / 2;
        box_width_ = box_width;
        box_height_ = box_height;
        surface_width_ = surface_width;
        surface_height_ = surface_height;

        // Both magnified passes are rasterised straight into targets this size, so they come out at
        // native pixel density instead of being drawn small and stretched over the box afterwards.
        UIRenderer::get().set_native_size(box_width, box_height);
        PanelRenderer::get().set_native_size(box_width, box_height);
        OverlayRenderer::get().set_native_size(box_width, box_height);

        // Every pass magnifies by a ratio of this box to its own screen, and text has to be
        // rasterised at that ratio to reach the screen one texel per pixel.
        GraphicsGL::get().set_output_size(box_width, box_height);

        glViewport(offset_x_, offset_y_, box_width, box_height);
        // Keeps the bars black, since the view itself is cleared over its own box.
        glScissor(offset_x_, offset_y_, box_width, box_height);
    }

    double Window::get_scale() const {
        return scale_;
    }

    int32_t Window::get_offset_x() const {
        return offset_x_;
    }

    int32_t Window::get_offset_y() const {
        return offset_y_;
    }

    Point<double_t> Window::to_ui(double x, double y) const {
        // Touches arrive as surface pixels from the top left. The view box is centred, so the bar
        // trimmed off the top is the same height as the one at the bottom.
        const double_t view_x = (x - offset_x_) / scale_;
        const double_t view_y = (y - offset_y_) / scale_;

        // The cursor belongs to the interface, which is drawn on a screen UI_SCALE smaller than
        // the view, so that is the space a touch has to be read in.
        return Point<double_t>(view_x / Constants::UI_SCALE, view_y / Constants::UI_SCALE);
    }

    GLFMDisplay *Window::get_display() {
        return display;
    }

    void Window::terminate() {
        // BASS runs its own threads and holds the audio device, so releasing it first is what stops
        // the music being cut off mid-buffer and leaves the device free for whatever starts next.
        Sound::close();

        auto *activity = static_cast<ANativeActivity *>(glfmGetAndroidActivity(display));

        if (activity != nullptr && activity->vm != nullptr) {
            // ANativeActivity_finish only queues a message on the Java main thread, which this
            // process is about to stop having, so the request to close the window has to be made
            // synchronously here. finishAndRemoveTask is what takes the task out of recents rather
            // than leaving a dead entry behind.
            JNIEnv *env = nullptr;

            if (activity->vm->AttachCurrentThread(&env, nullptr) == JNI_OK && env != nullptr) {
                const jclass clazz = env->GetObjectClass(activity->clazz);
                const jmethodID finish = env->GetMethodID(clazz, "finishAndRemoveTask", "()V");

                if (finish != nullptr) {
                    env->CallVoidMethod(activity->clazz, finish);
                }

                if (env->ExceptionCheck()) {
                    env->ExceptionClear();
                }

                env->DeleteLocalRef(clazz);
            }
        }

        // glfm's frame loop is what this callback was called from, so there is no way back out of
        // it, and running the static destructors would race with the network thread that is still
        // alive. Ending the process directly is the clean exit; the socket goes with it, which is
        // how the server learns the client is gone.
        _exit(0);
    }
}  // namespace ms