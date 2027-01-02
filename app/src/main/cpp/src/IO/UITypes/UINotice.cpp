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
#include "UINotice.h"

#include <imgwz/wz.hpp>
#include <utility>

#include "../Audio/Audio.h"
#include "../Components/MapleButton.h"
#include "../UI.h"
#include "../UIStrings.h"
#include "../Window.h"

namespace ms {
UINotice::UINotice(const std::string &message,
                   NoticeType t,
                   Text::Alignment a) :
    UIDragElement<PosNOTICE>(),
    type_(t),
    alignment_(a) {
    img::node src = img::wz::ui["Basic.img"]["Notice6"];

    top_ = src["t"];
    center_ = src["c"];
    centerbox_ = src["c_box"];
    box_ = src["box"];
    box2_ = src["box2"];
    bottom_ = src["s"];
    bottombox_ = src["s_box"];

    int16_t lift = 0;

    if (type_ == NoticeType::YESNO) {
        lift = -8;
        question_ = Text(Text::Font::A11M,
                         alignment_,
                         Color::Name::WHITE,
                         message,
                         200);
    } else if (type_ == NoticeType::ENTER_NUMBER
               || type_ == NoticeType::ENTER_TEXT) {
        lift = -16;
        question_ = Text(Text::Font::A12M,
                         Text::Alignment::LEFT,
                         Color::Name::WHITE,
                         message,
                         200);
    } else if (type_ == NoticeType::OK) {
        uint16_t maxwidth = top_.width() - 6;

        lift = -8;
        question_ = Text(Text::Font::A11M,
                         Text::Alignment::CENTER,
                         Color::Name::WHITE,
                         message,
                         maxwidth);
    }

    height_ = question_.height();
    dimension_ = Point<int16_t>(top_.width(),
                                top_.height() + height_ + bottom_.height());

    // The drag saves the top-left corner, so a saved position is already where the dialog was
    // dropped and is used as-is. Only the never-dragged default is built from the screen centre:
    // half the box off it, with the same small type lift the old default carried. Reading a saved
    // top-left as a centre and subtracting half the box again is what walked moved dialogs up and
    // left on every reopen.
    if (Setting<PosNOTICE>::get().is_default()) {
        position_ = Point<int16_t>(
            Constants::Constants::get().get_ui_viewwidth() / 2 - dimension_.x() / 2,
            Constants::Constants::get().get_ui_viewheight() / 2 + lift - dimension_.y() / 2);
    }

    drag_area_ = Point<int16_t>(dimension_.x(), 20);

    if (type_ != NoticeType::ENTER_NUMBER
        && type_ != NoticeType::ENTER_TEXT) {
        Sound(Sound::Name::DLG_NOTICE).play();
    }
}

UINotice::UINotice(std::string message, NoticeType t) :
    UINotice(std::move(message), t, Text::Alignment::CENTER) {}

bool UINotice::is_in_range(Point<int16_t> cursorpos) const {
    uint16_t buttonid = 0;
    return UIElement::is_in_range(cursorpos)
           || button_at(cursorpos, buttonid);
}

bool UINotice::is_in_drag_range(Point<int16_t> cursorpos) const {
    uint16_t buttonid;

    return !button_at(cursorpos, buttonid) && !in_control_range(cursorpos)
           && Rectangle<int16_t>(position_, position_ + dimension_)
                  .contains(cursorpos);
}

void UINotice::draw(bool textfield) const {
    Point<int16_t> start = position_;

    top_.draw(start);
    start.shift_y(top_.height());

    if (textfield) {
        center_.draw(start);
        start.shift_y(center_.height());
        centerbox_.draw(start);
        start.shift_y(centerbox_.height() - 1);
        box2_.draw(start);
        start.shift_y(box2_.height());
        box_.draw(DrawArgument(start, Point<int16_t>(0, 29)));
        start.shift_y(29);

        question_.draw(position_ + Point<int16_t>(13, 13));
    } else {
        const int16_t pos_y = band_height();

        center_.draw(DrawArgument(start, Point<int16_t>(0, pos_y)));
        start.shift_y(pos_y);
        centerbox_.draw(start);
        start.shift_y(centerbox_.height());
        box_.draw(start);
        start.shift_y(box_.height());

        if (type_ == NoticeType::YESNO && alignment_ == Text::Alignment::LEFT) {
            question_.draw(position_ + Point<int16_t>(31, 14));
        } else {
            question_.draw(position_ + Point<int16_t>(131, 14));
        }
    }

    bottombox_.draw(start);
}

int16_t UINotice::band_height() const {
    return height_ >= 32 ? height_ : 32;
}

int16_t UINotice::box2offset(bool textfield) const {
    if (!textfield) {
        // The white band draw() actually produces is the last four rows of
        // centerbox_, all of box_, and the first two rows of bottombox_; the
        // rest of those three pieces is blue. The button goes in the middle of
        // that band, so its offset has to be measured from the band's own top
        // and height rather than from the pieces' nominal edges.
        const int16_t white_top =
            top_.height() + band_height() + centerbox_.height() - 4;
        const int16_t white_height = 4 + box_.height() + 2;

        return white_top + (white_height - 16) / 2;
    }

    return top_.height() + centerbox_.height() + box_.height() + height_;
}

UIYesNo::UIYesNo(std::string message,
                 std::function<void(bool yes)> yh,
                 Text::Alignment alignment) :
    UINotice(std::move(message), NoticeType::YESNO, alignment) {
    yesno_handler_ = std::move(yh);

    int16_t belowtext = box2offset(false);

    img::node src = img::wz::ui["Basic.img"];

    buttons_[Buttons::YES] =
        std::make_unique<MapleButton>(src["BtOK4"],
                                      Point<int16_t>(156, belowtext));
    buttons_[Buttons::NO] =
        std::make_unique<MapleButton>(src["BtCancel4"],
                                      Point<int16_t>(198, belowtext));
}

UIYesNo::UIYesNo(std::string message,
                 std::function<void(bool yes)> yesnohandler) :
    UIYesNo(std::move(message),
            std::move(yesnohandler),
            Text::Alignment::CENTER) {}

void UIYesNo::draw(float alpha) const {
    UINotice::draw(false);
    UIElement::draw(alpha);
}

void UIYesNo::send_key(int32_t keycode, bool pressed, bool escape) {
    if (keycode == KeyAction::Id::RETURN) {
        yesno_handler_(true);
        deactivate();
    } else if (escape) {
        yesno_handler_(false);
        deactivate();
    }
}

UIElement::Type UIYesNo::get_type() const {
    return TYPE;
}

Button::State UIYesNo::button_pressed(uint16_t buttonid) {
    deactivate();

    switch (buttonid) {
        case Buttons::YES: yesno_handler_(true); break;
        case Buttons::NO: yesno_handler_(false); break;
    }

    return Button::State::PRESSED;
}

UIEnterNumber::UIEnterNumber(std::string message,
                             std::function<void(int32_t)> nh,
                             int32_t m,
                             int32_t quantity) :
    UINotice(std::move(message), NoticeType::ENTER_NUMBER) {
    numhandler = std::move(nh);
    max = m;

    int16_t belowtext = box2offset(true) - 21;
    int16_t pos_y = belowtext + 35;

    img::node src = img::wz::ui["Basic.img"];

    buttons_[Buttons::OK] =
        std::make_unique<MapleButton>(src["BtOK4"], 156, pos_y);
    buttons_[Buttons::CANCEL] =
        std::make_unique<MapleButton>(src["BtCancel4"], 198, pos_y);

    numfield = Textfield(Text::Font::A11M,
                         Text::Alignment::LEFT,
                         Color::Name::LIGHTGREY,
                         Rectangle<int16_t>(24, 232, belowtext, belowtext + 20),
                         10);
    numfield.change_text(std::to_string(quantity));

    numfield.set_enter_callback(
        [&](std::string numstr) { handlestring(std::move(numstr)); });

    numfield.set_key_callback(KeyAction::Id::ESCAPE, [&]() { deactivate(); });

    numfield.set_state(Textfield::State::FOCUSED);
}

void UIEnterNumber::draw(float alpha) const {
    UINotice::draw(true);
    UIElement::draw(alpha);

    numfield.draw(position_);
}

void UIEnterNumber::update() {
    UIElement::update();

    numfield.update(position_);
}

Cursor::State UIEnterNumber::send_cursor(bool clicked,
                                         Point<int16_t> cursorpos) {
    // The blank plate carries the window like every other dialog; the field and the buttons keep
    // their own presses.
    if (dragged_ || is_in_drag_range(cursorpos)) {
        Cursor::State dstate = UIDragElement::send_cursor(clicked, cursorpos);

        if (dragged_) {
            return dstate;
        }
    }

    if (numfield.get_state() == Textfield::State::NORMAL) {
        Cursor::State nstate = numfield.send_cursor(cursorpos, clicked);

        if (nstate != Cursor::State::IDLE) {
            return nstate;
        }
    }

    return UIElement::send_cursor(clicked, cursorpos);
}

void UIEnterNumber::send_key(int32_t keycode, bool pressed, bool escape) {
    if (keycode == KeyAction::Id::RETURN) {
        handlestring(numfield.get_text());
        deactivate();
    } else if (escape) {
        deactivate();
    }
}

UIElement::Type UIEnterNumber::get_type() const {
    return TYPE;
}

Button::State UIEnterNumber::button_pressed(uint16_t buttonid) {
    switch (buttonid) {
        case Buttons::OK: handlestring(numfield.get_text()); break;
        case Buttons::CANCEL: deactivate(); break;
    }

    return Button::State::NORMAL;
}

bool UIEnterNumber::in_control_range(Point<int16_t> cursorpos) const {
    Rectangle<int16_t> field = numfield.get_bounds();
    field.shift(position_);

    return field.contains(cursorpos);
}

void UIEnterNumber::handlestring(const std::string &numstr) {
    int num = -1;
    bool has_only_digits =
        (numstr.find_first_not_of("0123456789") == std::string::npos);

    auto okhandler = [&](bool) {
        numfield.set_state(Textfield::State::FOCUSED);
        buttons_[Buttons::OK]->set_state(Button::State::NORMAL);
    };

    if (!has_only_digits) {
        numfield.set_state(Textfield::State::DISABLED);
        UI::get().emplace<UIOk>(UIStrings::Dialog::DIGITS_ONLY, okhandler);
        return;
    }
    num = std::stoi(numstr);

    if (num < 1) {
        numfield.set_state(Textfield::State::DISABLED);
        UI::get().emplace<UIOk>(
            UIStrings::Dialog::MIN_ONE,
            okhandler);
        return;
    }
    if (num > max) {
        numfield.set_state(Textfield::State::DISABLED);
        UI::get().emplace<UIOk>(
            UIStrings::Dialog::max_value(max),
            okhandler);
        return;
    }
    numhandler(num);
    deactivate();

    buttons_[Buttons::OK]->set_state(Button::State::NORMAL);
}

UIEnterString::UIEnterString(std::string message,
                             std::function<void(std::string)> sh,
                             size_t limit) :
    UINotice(std::move(message), NoticeType::ENTER_TEXT) {
    strhandler = std::move(sh);

    int16_t belowtext = box2offset(true) - 21;
    int16_t pos_y = belowtext + 35;

    img::node src = img::wz::ui["Basic.img"];

    buttons_[Buttons::OK] =
        std::make_unique<MapleButton>(src["BtOK4"], 156, pos_y);
    buttons_[Buttons::CANCEL] =
        std::make_unique<MapleButton>(src["BtCancel4"], 198, pos_y);

    strfield = Textfield(Text::Font::A11M,
                         Text::Alignment::LEFT,
                         Color::Name::LIGHTGREY,
                         Rectangle<int16_t>(24, 232, belowtext, belowtext + 20),
                         limit);

    strfield.set_enter_callback(
        [this](std::string text) { handlestring(text); });

    strfield.set_key_callback(KeyAction::Id::ESCAPE, [this]() {
        strfield.set_state(Textfield::State::DISABLED);
        deactivate();
    });

    strfield.set_state(Textfield::State::FOCUSED);

    strfield.raise_keyboard();
}

void UIEnterString::draw(float alpha) const {
    UINotice::draw(true);
    UIElement::draw(alpha);

    strfield.draw(position_);
}

void UIEnterString::update() {
    UIElement::update();

    strfield.update(position_);
}

Cursor::State UIEnterString::send_cursor(bool clicked,
                                         Point<int16_t> cursorpos) {
    if (dragged_ || is_in_drag_range(cursorpos)) {
        Cursor::State dstate = UIDragElement::send_cursor(clicked, cursorpos);

        if (dragged_) {
            return dstate;
        }
    }

    if (strfield.get_state() != Textfield::State::DISABLED) {
        Cursor::State nstate = strfield.send_cursor(cursorpos, clicked);

        if (nstate != Cursor::State::IDLE) {
            return nstate;
        }
    }

    return UIElement::send_cursor(clicked, cursorpos);
}

void UIEnterString::send_key(int32_t keycode, bool pressed, bool escape) {
    if (!pressed) {
        return;
    }

    if (keycode == KeyAction::Id::RETURN) {
        handlestring(strfield.get_text());
    } else if (escape) {
        strfield.set_state(Textfield::State::DISABLED);
        deactivate();
    }
}

UIElement::Type UIEnterString::get_type() const {
    return TYPE;
}

Button::State UIEnterString::button_pressed(uint16_t buttonid) {
    switch (buttonid) {
        case Buttons::OK: handlestring(strfield.get_text()); break;
        case Buttons::CANCEL:
            strfield.set_state(Textfield::State::DISABLED);
            deactivate();
            break;
    }

    return Button::State::NORMAL;
}

bool UIEnterString::in_control_range(Point<int16_t> cursorpos) const {
    Rectangle<int16_t> field = strfield.get_bounds();
    field.shift(position_);

    return field.contains(cursorpos);
}

void UIEnterString::handlestring(const std::string &text) {
    const auto start = text.find_first_not_of(" \t\r\n");

    if (start == std::string::npos) {
        return;
    }

    const auto end = text.find_last_not_of(" \t\r\n");
    std::string name = text.substr(start, end - start + 1);

    if (name.empty()) {
        return;
    }

    strfield.set_state(Textfield::State::DISABLED);
    deactivate();

    if (strhandler) {
        strhandler(name);
    }
}

UIOk::UIOk(std::string message, std::function<void(bool ok)> oh) :
    UINotice(std::move(message), NoticeType::OK) {
    okhandler_ = std::move(oh);

    img::node src = img::wz::ui["Basic.img"];

    buttons_[Buttons::OK] =
        std::make_unique<MapleButton>(src["BtOK4"], 197, box2offset(false));
}

void UIOk::draw(float alpha) const {
    UINotice::draw(false);
    UIElement::draw(alpha);
}

void UIOk::send_key(int32_t keycode, bool pressed, bool escape) {
    if (pressed) {
        if (keycode == KeyAction::Id::RETURN) {
            okhandler_(true);
            deactivate();
        } else if (escape) {
            okhandler_(false);
            deactivate();
        }
    }
}

UIElement::Type UIOk::get_type() const {
    return TYPE;
}

Button::State UIOk::button_pressed(uint16_t buttonid) {
    deactivate();

    switch (buttonid) {
        case Buttons::OK: okhandler_(true); break;
    }

    return Button::State::NORMAL;
}

UIDeathNotice::UIDeathNotice(std::function<void(bool ok)> oh) :
    okhandler_(std::move(oh)) {
    img::node src = img::wz::ui["UIWindow2.img"]["Notice"];
    img::node frame = src["0"];
    img::node okbutton = src["btOK"];

    background_ = Texture(frame);
    dimension_ = background_.get_dimensions();

    // 按钮放在下方浅色槽的中间；按钮画布自带 origin，按钮位置要按 origin 反推，
    // 这样 canvas 的左上角落到 (130, 100)。
    const Point<int16_t> button_origin = okbutton["normal"]["0"]["origin"];
    const Point<int16_t> button_tl{
        static_cast<int16_t>((dimension_.x() - 40) / 2),
        static_cast<int16_t>(100)
    };
    buttons_[Buttons::OK] = std::make_unique<MapleButton>(
        okbutton, button_tl + button_origin);

    if (Setting<PosNOTICE>::get().is_default()) {
        position_ = Point<int16_t>(
            Constants::Constants::get().get_ui_viewwidth() / 2 - dimension_.x() / 2,
            Constants::Constants::get().get_ui_viewheight() / 2 - 8 - dimension_.y() / 2);
    }

    drag_area_ = Point<int16_t>(dimension_.x(), 20);

    Sound(Sound::Name::DLG_NOTICE).play();
}

void UIDeathNotice::draw(float alpha) const {
    background_.draw(position_);
    UIElement::draw(alpha);
}

void UIDeathNotice::send_key(int32_t keycode, bool pressed, bool escape) {
    if (keycode == KeyAction::Id::RETURN) {
        okhandler_(true);
        deactivate();
    } else if (escape) {
        okhandler_(false);
        deactivate();
    }
}

UIElement::Type UIDeathNotice::get_type() const {
    return TYPE;
}

Button::State UIDeathNotice::button_pressed(uint16_t buttonid) {
    deactivate();

    switch (buttonid) {
        case Buttons::OK: okhandler_(true); break;
    }

    return Button::State::NORMAL;
}

bool UIDeathNotice::is_in_drag_range(Point<int16_t> cursorpos) const {
    uint16_t buttonid = 0;
    return !button_at(cursorpos, buttonid)
           && Rectangle<int16_t>(position_, position_ + dimension_)
                  .contains(cursorpos);
}
}  // namespace ms