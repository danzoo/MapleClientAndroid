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

#include "../Components/Textfield.h"
#include "../UIDragElement.h"

namespace ms {
class UINotice : public UIDragElement<PosNOTICE> {
public:
    static constexpr Type TYPE = UIElement::Type::NOTICE;
    static constexpr bool FOCUSED = true;
    static constexpr bool TOGGLED = false;

protected:
    enum NoticeType : uint8_t { YESNO, ENTER_NUMBER, ENTER_TEXT, OK };

    UINotice(const std::string &message,
             NoticeType type,
             Text::Alignment alignment);

    UINotice(std::string message, NoticeType type);

    // 对话框实际绘制高度比 dimension_ 大，按钮落在下沿外面；只按 dimension_ 判范围的话，
    // 非聚焦（UIOkPassive）时按不到 OK 按钮，所以把按钮自身命中范围也算进来。
    bool is_in_range(Point<int16_t> cursorpos) const override;

    // The whole dialog carries, not just its title band: what is left once the buttons and any
    // input field are taken out is blank plate.
    bool is_in_drag_range(Point<int16_t> cursorpos) const override;

    void draw(bool textfield) const;

    int16_t band_height() const;

    int16_t box2offset(bool textfield) const;

protected:
    // A subclass control that answers a press of its own and so must not be dragged over.
    virtual bool in_control_range(Point<int16_t> cursorpos) const {
        return false;
    }

private:
    Texture top_;
    Texture center_;
    Texture centerbox_;
    Texture box_;
    Texture box2_;
    Texture bottom_;
    Texture bottombox_;
    Text question_;
    int16_t height_;
    NoticeType type_;
    Text::Alignment alignment_;
};

class UIYesNo : public UINotice {
public:
    UIYesNo(std::string message,
            std::function<void(bool yes)> yesnohandler,
            Text::Alignment alignment);

    UIYesNo(std::string message, std::function<void(bool yes)> yesnohandler);

    void draw(float alpha) const override;

    void send_key(int32_t keycode, bool pressed, bool escape) override;

    UIElement::Type get_type() const override;

protected:
    Button::State button_pressed(uint16_t buttonid) override;

private:
    enum Buttons : int16_t { YES, NO };

    std::function<void(bool yes)> yesno_handler_;
};

class UIEnterNumber : public UINotice {
public:
    UIEnterNumber(std::string message,
                  std::function<void(int32_t number)> numhandler,
                  int32_t max,
                  int32_t quantity);

    void draw(float alpha) const override;

    void update() override;

    Cursor::State send_cursor(bool pressed, Point<int16_t> cursorpos) override;

    void send_key(int32_t keycode, bool pressed, bool escape) override;

    UIElement::Type get_type() const override;

protected:
    Button::State button_pressed(uint16_t buttonid) override;

    bool in_control_range(Point<int16_t> cursorpos) const override;

private:
    void handlestring(const std::string &numstr);

    enum Buttons : int16_t { OK, CANCEL };

    std::function<void(int32_t number)> numhandler;
    Textfield numfield;
    int32_t max;
};

class UIEnterString : public UINotice {
public:
    UIEnterString(std::string message,
                  std::function<void(std::string text)> strhandler,
                  size_t limit = 13);

    void draw(float alpha) const override;

    void update() override;

    Cursor::State send_cursor(bool pressed, Point<int16_t> cursorpos) override;

    void send_key(int32_t keycode, bool pressed, bool escape) override;

    UIElement::Type get_type() const override;

protected:
    Button::State button_pressed(uint16_t buttonid) override;

    bool in_control_range(Point<int16_t> cursorpos) const override;

private:
    void handlestring(const std::string &text);

    enum Buttons : int16_t { OK, CANCEL };

    std::function<void(std::string)> strhandler;
    Textfield strfield;
};

class UIOk : public UINotice {
public:
    UIOk(std::string message, std::function<void(bool ok)> okhandler);

    void draw(float alpha) const override;

    void send_key(int32_t keycode, bool pressed, bool escape) override;

    UIElement::Type get_type() const override;

protected:
    Button::State button_pressed(uint16_t buttonid) override;

private:
    enum Buttons : int16_t { OK };

    std::function<void(bool ok)> okhandler_;
};

// 死亡复活提示框：用 UIWindow2.img/Notice/0 的原画（墓碑+光环，印着 PRESS OK TO BE
// REVIVED. / YOU WILL BE SENT TO A SAFE TOWN NEARBY.）和 Notice/btOK 按钮，不抢焦点，
// 弹着时其它按钮、聊天、表情都能照常用。
class UIDeathNotice : public UIDragElement<PosNOTICE> {
public:
    static constexpr Type TYPE = UIElement::Type::NOTICE;
    static constexpr bool FOCUSED = false;
    static constexpr bool TOGGLED = false;

    explicit UIDeathNotice(std::function<void(bool ok)> okhandler);

    void draw(float alpha) const override;

    void send_key(int32_t keycode, bool pressed, bool escape) override;

    UIElement::Type get_type() const override;

protected:
    Button::State button_pressed(uint16_t buttonid) override;

    // 整个对话框都可以拖动（OK 按钮上除外，那里仍然点按钮）。
    bool is_in_drag_range(Point<int16_t> cursorpos) const override;

private:
    enum Buttons : int16_t { OK };

    Texture background_;
    std::function<void(bool ok)> okhandler_;
};
}  // namespace ms