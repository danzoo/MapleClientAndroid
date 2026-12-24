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
#include "Textfield.h"

#include <sstream>
#include <utility>

#include "../../Util/StringHandling.h"
#include "../../Constants.h"
#include "../NativeInput.h"
#include "../UI.h"
#include "IO/Window.h"

namespace ms {
namespace {
size_t utf8_length(uint32_t c) {
    if (c < 0x80) {
        return 1;
    }
    if (c < 0x800) {
        return 2;
    }
    if (c < 0x10000) {
        return 3;
    }
    return 4;
}
}  // namespace

Textfield::Textfield() :
    text_(""),
    show_marker_(true),
    elapsed_(0),
    marker_pos_(0),
    bounds_(),
    limit_(),
    crypt_(0),
    state_(State::NORMAL) {}

Textfield::Textfield(Text::Font font,
                     Text::Alignment alignment,
                     Color::Name color,
                     Rectangle<int16_t> bounds,
                     size_t limit) :
    text_label_(font, alignment, color, "", 0, false),
    text_(""),
    marker_(font, alignment, color, "|"),
    show_marker_(true),
    elapsed_(0),
    marker_pos_(0),
    bounds_(bounds),
    limit_(limit),
    crypt_(0),
    state_(State::NORMAL) {}

void Textfield::draw(Point<int16_t> posiiton) const {
    if (state_ == State::DISABLED) {
        return;
    }

    Point<int16_t> absp = bounds_.get_left_top() + posiiton;

    if (!text_as_values_.empty()) {
        text_label_.draw(absp);
    }

    if (state_ == State::FOCUSED && show_marker_) {
        Point<int16_t> mpos =
            absp + Point<int16_t>(text_label_.advance(marker_pos_), -1);

        marker_.draw(mpos);
    }
}

void Textfield::update(Point<int16_t> parent) {
    if (state_ == State::DISABLED) {
        return;
    }

    parent_pos_ = parent;
    elapsed_ += Constants::TIMESTEP;

    if (elapsed_ > 256) {
        show_marker_ = !show_marker_;
        elapsed_ = 0;
    }
}

void Textfield::set_state(State st) {
    if (state_ != st) {
        state_ = st;

        if (state_ != State::DISABLED) {
            elapsed_ = 0;
            show_marker_ = true;
        } else {
            UI::get().remove_textfield();
        }

        if (state_ == State::FOCUSED) {
            // The soft keyboard is raised only from send_cursor, i.e. on an explicit tap of the
            // field. Windows focus their fields programmatically on open and when tabbing between
            // account/password, and doing so here made the Android keyboard pop up unprompted.
            UI::get().focus_textfield(this);
        }
    }
}

void Textfield::set_enter_callback(std::function<void(std::string)> onr) {
    onreturn_ = std::move(onr);
}

void Textfield::set_key_callback(KeyAction::Id key,
                                 std::function<void(void)> action) {
    callbacks_[key] = std::move(action);
}

void Textfield::send_key(KeyType::Id type, int32_t key, bool pressed) {
    if (pressed) {
        if (type == KeyType::Id::ACTION) {
            switch (key) {
                case KeyAction::Id::LEFT:
                    if (marker_pos_ > 0) {
                        marker_pos_--;
                    }

                    break;
                case KeyAction::Id::RIGHT:
                    if (marker_pos_ < text_as_values_.size()) {
                        marker_pos_++;
                    }

                    break;
                case KeyAction::Id::BACK:
                    if (!text_as_values_.empty() && marker_pos_ > 0) {
                        text_as_values_.erase(text_as_values_.begin()
                                              + marker_pos_ - 1);

                        marker_pos_--;

                        modify_text(text_as_values_);
                    }

                    break;
                case KeyAction::Id::RETURN:
                    if (onreturn_) {
                        onreturn_(text_);
                    }

                    break;
                case KeyAction::Id::SPACE:
                    // add_string(" ");
                    break;
                case KeyAction::Id::HOME: marker_pos_ = 0; break;
                case KeyAction::Id::END:
                    marker_pos_ = text_as_values_.size();
                    break;
                case KeyAction::Id::DELETE:
                    if (!text_as_values_.empty()
                        && marker_pos_ < text_as_values_.size()) {
                        text_as_values_.erase(text_as_values_.begin()
                                              + marker_pos_);

                        modify_text(text_as_values_);
                    }

                    break;
                default:
                    if (callbacks_.count(key) != 0) {
                        callbacks_.at(key)();
                    }

                    break;
            }
        } else if (type == KeyType::Id::TEXT) {
            std::vector<uint32_t> vec = { static_cast<uint32_t>(key) };
            add_string(vec);
        }
    }
}

void Textfield::add_string(const std::string &str) {
    add_string(string_conversion::to_utf8_vector(str));
}

void Textfield::add_string(const std::vector<uint32_t> &str) {
    for (auto val : str) {
        if (below_limit() && below_byte_limit(val)) {
            auto it = text_as_values_.begin() + marker_pos_;
            text_as_values_.insert(it, val);

            marker_pos_++;

            modify_text(text_as_values_);
        }
    }
}

void Textfield::modify_text(const std::vector<uint32_t> &str) {
    text_.clear();
    for (auto val : str) {
        for (auto c : string_conversion::to_utf8_string(val)) {
            text_.push_back(c);
        }
    }

    if (crypt_ > 0) {
        std::string crypted;
        crypted.insert(0, str.size(), crypt_);

        text_label_.change_text(crypted);
    } else {
        text_label_.change_text(str);
    }

    text_as_values_ = str;
}

Cursor::State Textfield::send_cursor(Point<int16_t> cursorpos, bool clicked) {
    if (state_ == State::DISABLED) {
        return Cursor::State::IDLE;
    }

    if (on_panel_) {
        cursorpos = Constants::to_panel_space(cursorpos);
    }

    if (get_bounds().contains(cursorpos)) {
        if (clicked) {
            if (state_ == State::NORMAL) {
                set_state(State::FOCUSED);
            }

            // A tap is the only gesture that raises the soft keyboard. When the field is already
            // focused - dismissing the keyboard is a system gesture that keeps the focus, so
            // set_state() never runs again - this re-raises it on the next tap.
            raise_keyboard();

            return Cursor::State::CLICKING;
        }
        return Cursor::State::CAN_CLICK;
    }

    if (clicked && state_ == State::FOCUSED) {
        set_state(State::NORMAL);
    }

    return Cursor::State::IDLE;
}

void Textfield::raise_keyboard() {
    if (!NativeInput::open(text_, limit_, byte_limit_)) {
        glfmSetKeyboardVisible(Window::get().get_display(), true);
    }
}

void Textfield::change_text(const std::string &t) {
    std::vector<uint32_t> chars = string_conversion::to_utf8_vector(t);

    if (limit_ > 0 && chars.size() > limit_) {
        chars.resize(limit_);
    }

    if (byte_limit_ > 0) {
        size_t bytes = 0;
        size_t kept = 0;

        for (uint32_t c : chars) {
            bytes += utf8_length(c);

            if (bytes > byte_limit_) {
                break;
            }

            kept++;
        }

        chars.resize(kept);
    }

    modify_text(chars);
    marker_pos_ = text_as_values_.size();
}

void Textfield::set_cryptchar(int8_t character) {
    crypt_ = character;
}

void Textfield::set_panel_space(bool on_panel) {
    on_panel_ = on_panel;
}

void Textfield::set_byte_limit(size_t bytes) {
    byte_limit_ = bytes;
}

bool Textfield::below_byte_limit(uint32_t codepoint) const {
    if (byte_limit_ == 0) {
        return true;
    }

    size_t bytes = 0;

    for (uint32_t c : text_as_values_) {
        bytes += utf8_length(c);
    }

    return bytes + utf8_length(codepoint) <= byte_limit_;
}

bool Textfield::below_limit() const {
    if (limit_ > 0) {
        return text_as_values_.size() < limit_;
    }

    uint16_t advance = text_label_.advance(text_as_values_.size());

    return (advance + 50) < bounds_.get_horizontal().length();
}

const std::string &Textfield::get_text() const {
    return text_;
}

bool Textfield::empty() const {
    return text_as_values_.empty();
}

Textfield::State Textfield::get_state() const {
    return state_;
}

Rectangle<int16_t> Textfield::get_bounds() const {
    return Rectangle<int16_t>(bounds_.get_left_top() + parent_pos_,
                              bounds_.get_right_bottom() + parent_pos_);
}
}  // namespace ms