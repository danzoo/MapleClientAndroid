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
#include "UIShop.h"

#include <imgwz/wz.hpp>
#include <string>

#include "../Audio/Audio.h"
#include "../Character/SkillBook.h"
#include "../Character/SkillId.h"
#include "../Components/AreaButton.h"
#include "../Components/Charset.h"
#include "../Components/BigButton.h"
#include "../Data/ItemData.h"
#include "../Net/Packets/NpcInteractionPackets.h"
#include "../UI.h"
#include "../UIStrings.h"
#include "UINotice.h"

namespace ms {
namespace {
auto fn_npc_shop_action = []<typename... T>(T && ...args) {
    NpcShopActionPacket(std::forward<T>(args)...).dispatch();
};

// The strip at the right end of a sell row that carries the batch-sale tick box. The row button
// stops where the strip begins, so one press cannot both select the row and tick the box: the
// window's button pass fires every control whose bounds hold the press.
constexpr int16_t CHECK_ZONE = 24;
constexpr int16_t CHECK_SHIFT = -20;

// Left of the tick strip, the per-row recharge button of a star/bullet stack. The row button stops
// short of it for the same reason: one press must reach either the row or the button, never both.
// The art is the 30x16 "Rech." frame the old shop drew beside each rechargable stack.
constexpr int16_t RECHARGE_WIDTH = 30;
constexpr int16_t RECHARGE_ZONE = 40;
constexpr int16_t RECHARGE_HEIGHT = 16;
constexpr int16_t RECHARGE_SLACK = (RECHARGE_ZONE - RECHARGE_WIDTH) / 2;

// One list shows nine rows at a 42 pixel pitch, 36 of them the row button. The 6 pixel bands
// between rows belong to the list; a press there must not pick the window up.
constexpr int16_t LIST_ROWS = 9;
constexpr int16_t LIST_PITCH = 42;
constexpr int16_t LIST_TOP = 123;
constexpr int16_t LIST_BOTTOM = LIST_TOP + LIST_PITCH * LIST_ROWS - 1;

bool is_rechargeable_item(int32_t itemid) {
    // The same split the server uses to decide what it will refill: every star is 207xxxx, every
    // bullet 233xxxx.
    const int32_t group = itemid / 10000;

    return group == 207 || group == 233;
}


// The per-row recharge art is only 30x16, which a finger cannot reliably land on. The drawn frame
// stays that size; only the hit box grows, stopping short of the neighbour rows and the tick strip.
class RowRechargeButton : public BigButton {
public:
    RowRechargeButton(const img::node &src, int16_t x, int16_t y) :
        BigButton(src, x, y) {}

    Rectangle<int16_t> bounds(Point<int16_t> parentpos) const override {
        const Rectangle<int16_t> frame = BigButton::bounds(parentpos);

        return Rectangle<int16_t>(frame.left() - 2,
                                  frame.right() + 2,
                                  frame.top() - 7,
                                  frame.bottom() + 7);
    }
};

// Taking a piece out of the character's bag and into the shop. A stack is asked for with a box that
// starts filled at the most that can be sold, so the usual case is a press through the box rather
// than a typed number; one piece goes straight out. `slot` is the slot in the bag, not the row the
// piece was read off.
void sell_goods(int32_t itemid, int16_t slot, int16_t sellable) {
    if (sellable > 1) {
        const std::string question = UIStrings::Shop::SELL_QUESTION;

        auto onenter = [itemid, slot](int32_t qty) {
            auto shortqty = static_cast<int16_t>(qty);

            fn_npc_shop_action(slot, itemid, shortqty, false);
        };

        UI::get().emplace<UIEnterNumber>(question, onenter, sellable, sellable);
    } else if (sellable > 0) {
        fn_npc_shop_action(slot, itemid, 1, false);
    }
}
}  // namespace

UIShop::UIShop(const CharLook &in_charlook,
               const Inventory &in_inventory,
               const SkillBook &in_skills) :
    UIDragElement<PosSHOP>(),
    charlook_(in_charlook),
    inventory_(in_inventory),
    skills_(in_skills) {
    img::node src = img::wz::ui["UIWindow2.img"]["Shop2"];

    img::node background = src["backgrnd"];
    Texture bg = background;

    auto bg_dimensions = bg.get_dimensions();

    sprites_.emplace_back(background);
    sprites_.emplace_back(src["backgrnd2"]);
    sprites_.emplace_back(src["backgrnd3"]);

    img::node big_orange = img::wz::ui["UIWindow2.img"]["BtBigOrange_104_36"];
    img::node big_blue = img::wz::ui["UIWindow2.img"]["BtBigBlue_104_36"];

    buttons_[Buttons::EXIT] = std::make_unique<BigButton>(
        big_blue, 161, 12, UIStrings::Shop::EXIT, Text::Font::A18M, Text::Font::A18M_OUTLINE,
        Color::Name::WHITE, Color::Name::BLACK);
    buttons_[Buttons::BUY_ITEM] = std::make_unique<BigButton>(
        big_orange, 161, 52, UIStrings::Shop::BUY, Text::Font::A18M, Text::Font::A18M_OUTLINE,
        Color::Name::WHITE, Color::Name::BLACK);
    buttons_[Buttons::SELL_ITEM] = std::make_unique<BigButton>(
        big_orange, 478, 52, UIStrings::Shop::SELL, Text::Font::A18M, Text::Font::A18M_OUTLINE,
        Color::Name::WHITE, Color::Name::BLACK);

    img::node buyen = src["TabBuy"]["enabled"];
    img::node buydis = src["TabBuy"]["disabled"];

    buttons_[Buttons::OVERALL] =
        std::make_unique<TwoSpriteButton>(buydis[0], buyen[0]);

    img::node sellen = src["TabSell"]["enabled"];
    img::node selldis = src["TabSell"]["disabled"];

    for (int i = Buttons::EQUIP; i <= Buttons::CASH; i++) {
        std::string tabnum = std::to_string(i - Buttons::EQUIP);
        buttons_[i] =
            std::make_unique<TwoSpriteButton>(selldis[tabnum], sellen[tabnum]);
    }

    // The scroll and ore tabs are named art nodes, not part of the numeric run above. Like the
    // others they place themselves purely by canvas origin, which is what slides them in between
    // etc and setup.
    buttons_[Buttons::SCROLL] =
        std::make_unique<TwoSpriteButton>(selldis["src"], sellen["src"]);
    buttons_[Buttons::ORE] =
        std::make_unique<TwoSpriteButton>(selldis["ore"], sellen["ore"]);

    int16_t item_y = 124;
    int16_t item_height = 36;

    buy_x_ = 8;
    buy_width_ = 257;

    for (int i = Buttons::BUY0; i <= Buttons::BUY8; i++) {
        Point<int16_t> pos(buy_x_, item_y + 42 * (i - Buttons::BUY0));
        Point<int16_t> dim(buy_width_, item_height);
        buttons_[i] = std::make_unique<AreaButton>(pos, dim);
    }

    sell_x_ = 284;
    sell_width_ = 286;

    for (int i = Buttons::SELL0; i <= Buttons::SELL8; i++) {
        Point<int16_t> pos(sell_x_, item_y + 42 * (i - Buttons::SELL0));
        Point<int16_t> dim(sell_width_ - CHECK_ZONE - RECHARGE_ZONE + CHECK_SHIFT,
                           item_height);
        buttons_[i] = std::make_unique<AreaButton>(pos, dim);
    }

    for (int i = Buttons::CHECK0; i <= Buttons::CHECK8; i++) {
        Point<int16_t> pos(sell_x_ + sell_width_ - CHECK_ZONE + CHECK_SHIFT,
                           item_y + 42 * (i - Buttons::CHECK0));
        Point<int16_t> dim(CHECK_ZONE, item_height);
        buttons_[i] = std::make_unique<AreaButton>(pos, dim);
    }

    // One refill button per visible sell row, standing just left of that row's tick strip. It is
    // only shown on star/bullet stacks; update() decides per frame whether the row has one and
    // whether it is still short of its limit.
    img::node row_recharge = src["RowRecharge"];
    const int16_t recharge_x = sell_x_ + sell_width_ - CHECK_ZONE - RECHARGE_ZONE
                               + RECHARGE_SLACK + CHECK_SHIFT;

    for (int i = Buttons::RECH0; i <= Buttons::RECH8; i++) {
        const int16_t row = i - Buttons::RECH0;
        const int16_t y = item_y + 42 * row + (item_height - RECHARGE_HEIGHT) / 2;

        buttons_[i] = std::make_unique<RowRechargeButton>(row_recharge, recharge_x, y);
        buttons_[i]->set_active(false);
        buttons_[i]->set_state(Button::State::DISABLED);
    }

    buy_selection_ = src["select"];
    sell_selection_ = src["select2"];
    check_on_ = src["checkBox"][0];
    check_off_ = src["checkBox"][1];
    meso_ = src["meso"];

    meso_label_ =
        Text(Text::Font::A11M, Text::Alignment::RIGHT, Color::Name::MINESHAFT);

    buy_slider_ = Slider(Slider::Type::DEFAULT_SILVER,
                         Range<int16_t>(123, 484),
                         257,
                         LIST_ROWS,
                         1,
                         [&](bool upwards) {
                             int16_t shift = upwards ? -1 : 1;
                             bool above = buy_state_.offset + shift >= 0;
                             bool below = buy_state_.offset + shift
                                          <= buy_state_.last_slot - LIST_ROWS;

                             if (above && below) {
                                 buy_state_.offset += shift;
                             }
                         });

    sell_slider_ = Slider(Slider::Type::DEFAULT_SILVER,
                          Range<int16_t>(123, 484),
                          574,
                          LIST_ROWS,
                          1,
                          [&](bool upwards) {
                              int16_t shift = upwards ? -1 : 1;
                              bool above = sell_state_.offset + shift >= 0;
                              bool below = sell_state_.offset + shift
                                           <= sell_state_.last_slot - LIST_ROWS;

                              if (above && below) {
                                  sell_state_.offset += shift;
                              }
                          });

    active_ = false;
    sold_ = false;
    previewed_ = false;
    dimension_ = bg_dimensions;
    drag_area_ = bg_dimensions;

    // A shop that has never been dragged opens in the middle of the screen; one that has been
    // moved keeps the position the drag saved.
    if (Setting<PosSHOP>::get().is_default()) {
        position_ = Point<int16_t>(
            (Constants::Constants::get().get_ui_viewwidth() - dimension_.x()) / 2,
            (Constants::Constants::get().get_ui_viewheight() - dimension_.y()) / 2);
    }
}

void UIShop::draw(float alpha) const {
    UIElement::draw(alpha);

    npc_.draw(DrawArgument(position_ + Point<int16_t>(58, 85), true), alpha);
    portrait_.draw({ position_ + Point<int16_t>(338, 85), false }, alpha);

    meso_label_.draw(position_ + Point<int16_t>(493, 51));

    buy_state_.draw(position_, buy_selection_);
    sell_state_.draw(position_, sell_selection_, check_on_, check_off_, affix_badge_);

    buy_slider_.draw(position_);
    sell_slider_.draw(position_);
}

void UIShop::update() {
    UIElement::update();

    npc_.update();
    portrait_.update(Constants::TIMESTEP);

    int64_t num_mesos = inventory_.get_meso();
    std::string mesostr = std::to_string(num_mesos);
    string_format::split_number(mesostr);
    meso_label_.change_text(mesostr);

    // The refill buttons follow whatever the visible rows hold: a scroll or a refill that rebuilt
    // the list moves both the piece under each row and its count. Settling them here covers those
    // without threading a refresh through every path, and a button BigButton is still wearing down
    // is left alone until its pressed frame has had its time.
    for (int i = 0; i < 9; i++) {
        auto &button = buttons_[Buttons::RECH0 + i];

        if (button->get_state() == Button::State::PRESSED) {
            continue;
        }

        const SellItem *item = sell_state_.item_at_row(static_cast<int16_t>(i));

        // A stack that is already full has nothing to charge, so the button is simply absent.
        if (!item || !can_recharge(*item)) {
            button->set_active(false);
            continue;
        }

        button->set_active(true);
        button->set_state(Button::State::NORMAL);
    }

    // BUY and SELL act on the row that is marked, so with nothing marked they have nothing to act
    // on and wear their disabled art, which the button pass skips. A ticked row counts as marked
    // for SELL, because the button is what sends the ticked set. A mark left pointing past the end
    // of a rebuilt list (a sale shrank the bag) is no mark any more.
    const bool buy_ready = buy_state_.selection >= 0
                           && buy_state_.selection < buy_state_.last_slot;
    const bool sell_ready =
        sell_state_.has_checked()
        || (sell_state_.selection >= 0
            && sell_state_.selection < sell_state_.last_slot);

    auto settle_action_button = [this](uint16_t id, bool ready) {
        auto &button = buttons_[id];

        if (button->get_state() == Button::State::PRESSED) {
            return;
        }

        button->set_state(ready ? Button::State::NORMAL
                                : Button::State::DISABLED);
    };

    settle_action_button(Buttons::BUY_ITEM, buy_ready);
    settle_action_button(Buttons::SELL_ITEM, sell_ready);
}

int32_t UIShop::recharge_shortage(const SellItem &item) const {
    // Only the USE tab can hold stars and bullets.
    if (sell_state_.tab != InventoryType::Id::USE) {
        return 0;
    }

    const int32_t itemid = item.get_id();

    if (!is_rechargeable_item(itemid)) {
        return 0;
    }

    const int32_t mastery = itemid / 10000 == 207
                                ? skills_.get_level(SkillId::Id::CLAW_MASTERY)
                                : skills_.get_level(SkillId::Id::GUN_MASTERY);

    // Same limit the server will refill to: the record's own stack size, 100 when it carries none,
    // plus ten per mastery level (Shop.recharge asks ItemInformationProvider for exactly this).
    int32_t slotmax = ItemData::get(itemid).get_slotmax();

    if (slotmax <= 0) {
        slotmax = 100;
    }

    slotmax += mastery * 10;

    const int32_t missing = slotmax - item.get_sellable();

    return missing > 0 ? missing : 0;
}

bool UIShop::can_recharge(const SellItem &item) const {
    return recharge_shortage(item) > 0;
}

int32_t UIShop::recharge_cost(const SellItem &item) const {
    const int32_t missing = recharge_shortage(item);

    if (missing <= 0) {
        return -1;
    }

    // Same rule the server charges by: one meso per point of the projectile's attack.
    return ItemData::get(item.get_id()).get_watk() * missing;
}

Button::State UIShop::button_pressed(uint16_t buttonid) {
    clear_tooltip();

    constexpr Range<uint16_t> buy(Buttons::BUY0, Buttons::BUY8);
    constexpr Range<uint16_t> sell(Buttons::SELL0, Buttons::SELL8);

    if (buy.contains(buttonid)) {
        int16_t selected = buttonid - Buttons::BUY0;
        buy_state_.select(selected, previewed_);
        sell_state_.selection = -1;

        return Button::State::NORMAL;
    }
    if (sell.contains(buttonid)) {
        int16_t selected = buttonid - Buttons::SELL0;
        sold_ = sell_state_.select(selected, previewed_);
        buy_state_.selection = -1;

        return Button::State::NORMAL;
    }
    constexpr Range<uint16_t> check(Buttons::CHECK0, Buttons::CHECK8);

    if (check.contains(buttonid)) {
        sell_state_.toggle(buttonid - Buttons::CHECK0);

        return Button::State::NORMAL;
    }
    constexpr Range<uint16_t> recharge(Buttons::RECH0, Buttons::RECH8);

    if (recharge.contains(buttonid)) {
        const int16_t row = buttonid - Buttons::RECH0;
        const SellItem *item = sell_state_.item_at_row(row);

        if (item && can_recharge(*item)) {
            fn_npc_shop_action(item->get_slot());
        }

        return Button::State::PRESSED;
    }
    switch (buttonid) {
        case Buttons::BUY_ITEM: buy_state_.buy(); return Button::State::PRESSED;
        case Buttons::SELL_ITEM:
            if (sell_state_.has_checked()) {
                sell_state_.sell_checked();
            } else {
                sell_state_.sell(false);
            }

            return Button::State::PRESSED;
        case Buttons::EXIT: exit_shop(); return Button::State::PRESSED;
        case Buttons::EQUIP:
            changeselltab(InventoryType::Id::EQUIP);

            return Button::State::IDENTITY;
        case Buttons::USE:
            changeselltab(InventoryType::Id::USE);

            return Button::State::IDENTITY;
        case Buttons::ETC:
            changeselltab(InventoryType::Id::ETC);

            return Button::State::IDENTITY;
        case Buttons::SETUP:
            changeselltab(InventoryType::Id::SETUP);

            return Button::State::IDENTITY;
        case Buttons::CASH:
            changeselltab(InventoryType::Id::CASH);

            return Button::State::IDENTITY;
        case Buttons::SCROLL:
            changeselltab(InventoryType::Id::SCROLL);

            return Button::State::IDENTITY;
        case Buttons::ORE:
            changeselltab(InventoryType::Id::ORE);

            return Button::State::IDENTITY;
    }

    return Button::State::PRESSED;
}

Cursor::State UIShop::send_cursor(bool clicked, Point<int16_t> cursorpos) {
    // The base class carries its own pass over buttons_, and this window walks buttons_ below, so
    // it is only asked where nothing it would fire stands: while a carry is already in progress, and
    // on a press that lands in the blank space the window owns. Asking it everywhere would press
    // whatever control stands under the finger twice.
    if (dragged_ || is_in_drag_range(cursorpos)) {
        Cursor::State dstate = UIDragElement::send_cursor(clicked, cursorpos);

        if (dragged_) {
            return dstate;
        }
    }

    Point<int16_t> cursoroffset = cursorpos - position_;
    last_cursor_pos_ = cursoroffset;

    if (buy_slider_.isenabled()) {
        Cursor::State bstate = buy_slider_.send_cursor(cursoroffset, clicked);

        if (bstate != Cursor::State::IDLE) {
            clear_tooltip();

            return bstate;
        }
    }

    if (sell_slider_.isenabled()) {
        Cursor::State sstate = sell_slider_.send_cursor(cursoroffset, clicked);

        if (sstate != Cursor::State::IDLE) {
            clear_tooltip();

            return sstate;
        }
    }

    Cursor::State ret = clicked ? Cursor::State::CLICKING : Cursor::State::IDLE;
    bool matched = false;

    // Read fresh on every pass: only the row button below can say that this click sold something,
    // and a click that never reached a button must not be judged by the one before it. The preview is
    // asked the same moment, before the button loop puts it down, so that a row counts as already
    // looked at only when the preview it was marked by still stands -- which is what makes a click
    // after the preview has gone (a tap on blank space, a scroll, another window coming forward) show
    // the preview again instead of selling the piece outright.
    sold_ = false;
    previewed_ = UI::get().has_tooltip(Tooltip::Parent::SHOP);

    for (size_t i = 0; i < Buttons::NUM_BUTTONS; i++) {
        if (!buttons_[i]->is_active()
            || buttons_[i]->get_state() == Button::State::DISABLED
            || !buttons_[i]->bounds(position_).contains(cursorpos)) {
            continue;
        }

        matched = true;

        if (!clicked) {
            if (i >= Buttons::BUY_ITEM && i <= Buttons::EXIT) {
                ret = Cursor::State::CAN_CLICK;
            }

            continue;
        }

        if (i >= Buttons::OVERALL && i <= Buttons::ORE) {
            Sound(Sound::Name::TAB).play();
        } else {
            Sound(Sound::Name::BUTTON_CLICK).play();
        }

        buttons_[i]->set_state(button_pressed(i));

        ret = Cursor::State::IDLE;
    }

    // The list preview used to follow the pointer; it is a tap now. It runs after the buttons so
    // that the row button, which clears the preview to select a fresh row, does not undo it. The
    // preview goes down on the hit query too, because it is drawn at the cursor -- waiting for the
    // press would show it once at wherever the finger came down. See UISkillBook::send_cursor.
    int16_t xoff = cursoroffset.x();
    int16_t yoff = cursoroffset.y();
    int16_t slot = slot_by_position(yoff);
    bool on_row = slot >= 0 && slot <= 8;
    bool on_buy = on_row && xoff >= buy_x_ && xoff <= buy_width_;
    bool on_sell = on_row && xoff >= sell_x_
                   && xoff <= sell_x_ + sell_width_ - CHECK_ZONE - RECHARGE_ZONE + CHECK_SHIFT;

    if (clicked && (on_buy || on_sell)) {
        // The second click on a row sells the piece it stands on. That one leaves the preview down:
        // what it was describing has just been handed over, and putting it back over the row would
        // hold up a picture of something the character no longer has.
        if (sold_) {
            clear_tooltip();
        }
        else {
            show_item(slot, on_buy);
        }
    } else if (!matched && !on_buy && !on_sell) {
        clear_tooltip();
    }

    return ret;
}

void UIShop::send_scroll(double yoffset) {
    int16_t xoff = last_cursor_pos_.x();
    int16_t slider_width = 10;

    if (buy_slider_.isenabled()) {
        if (xoff >= buy_x_ && xoff <= buy_width_ + slider_width) {
            buy_slider_.send_scroll(yoffset);
        }
    }

    if (sell_slider_.isenabled()) {
        if (xoff >= sell_x_ && xoff <= sell_x_ + sell_width_ + slider_width) {
            sell_slider_.send_scroll(yoffset);
        }
    }
}

// The shop is mostly two lists and a scroll strip beside each, so the parts of it that carry the
// window are the header, the seam between the columns and the foot - which is what is left once the
// controls that already answer to a press are taken out. The rows and the tabs are buttons, so
// button_at covers them; the sliders are not, so they have to be asked themselves.
bool UIShop::is_in_drag_range(Point<int16_t> cursorpos) const {
    uint16_t buttonid;

    if (button_at(cursorpos, buttonid)) {
        return false;
    }

    Point<int16_t> relative = cursorpos - position_;

    if (buy_slider_.isenabled() && buy_slider_.contains(relative)) {
        return false;
    }
    if (sell_slider_.isenabled() && sell_slider_.contains(relative)) {
        return false;
    }

    // The lists own their whole columns, the bands between rows included: a finger browsing the
    // goods that lands in a gap between two rows must not start carrying the window. What remains
    // to carry it is the header, the seam between the columns and the foot.
    if (relative.y() >= LIST_TOP && relative.y() <= LIST_BOTTOM) {
        const int16_t x = relative.x();
        if ((x >= buy_x_ && x <= buy_x_ + buy_width_)
            || (x >= sell_x_ && x <= sell_x_ + sell_width_)) {
            return false;
        }
    }

    return Rectangle<int16_t>(position_, position_ + drag_area_).contains(
        cursorpos);
}

void UIShop::send_key(int32_t keycode, bool pressed, bool escape) {
    if (pressed && escape) {
        exit_shop();
    }
}

UIElement::Type UIShop::get_type() const {
    return TYPE;
}

void UIShop::clear_tooltip() {
    UI::get().clear_tooltip(Tooltip::Parent::SHOP);
}

void UIShop::show_item(int16_t slot, bool buy) {
    // The middle of the row that took the tap, at the icon that stands at its left. The band a row
    // occupies comes from slot_by_position: 42 pixels of pitch, 38 of them live, starting 123 down
    // from the top of the window - so 143 + 42 * slot is the middle of the row it just accepted.
    const Point<int16_t> centre(position_ +
                                 Point<int16_t>(buy ? 24 : 298,
                                                143 + 42 * slot));

    if (buy) {
        buy_state_.show_item(slot, centre);
    } else {
        sell_state_.show_item(slot, centre);
    }
}

void UIShop::changeselltab(InventoryType::Id type) {
    uint16_t oldtab = tabbyinventory(sell_state_.tab);

    if (oldtab > 0) {
        buttons_[oldtab]->set_state(Button::State::NORMAL);
    }

    uint16_t newtab = tabbyinventory(type);

    if (newtab > 0) {
        buttons_[newtab]->set_state(Button::State::PRESSED);
    }

    sell_state_.change_tab(inventory_, type, meso_);

    // A rebuild of the same tab (a refill or a sale sends the inventory) must keep the list where
    // the player left it. The slider's own row is what the thumb is placed by, so it goes back to
    // the same row; a row that no longer exists (the list shrank) falls back to the last one the
    // slider would allow.
    const int16_t row_max = sell_state_.last_slot - LIST_ROWS;

    if (sell_state_.offset > row_max) {
        sell_state_.offset = row_max > 0 ? row_max : 0;
    }

    sell_slider_.setrows(sell_state_.offset, LIST_ROWS, sell_state_.last_slot);

    // The refill price lives on the row's own subtitle line and is read off the count, which this
    // rebuild has just refreshed: a stack the refill has topped up loses both the price and (with
    // it, in update) the button.
    for (SellItem &item : sell_state_.items) {
        item.set_recharge_price(recharge_cost(item));
    }

    for (size_t i = Buttons::SELL0; i <= Buttons::SELL8; i++) {
        if (i - Buttons::SELL0 < sell_state_.last_slot) {
            buttons_[i]->set_state(Button::State::NORMAL);
        } else {
            buttons_[i]->set_state(Button::State::DISABLED);
        }
    }

    for (size_t i = Buttons::CHECK0; i <= Buttons::CHECK8; i++) {
        if (i - Buttons::CHECK0 < sell_state_.last_slot) {
            buttons_[i]->set_state(Button::State::NORMAL);
        } else {
            buttons_[i]->set_state(Button::State::DISABLED);
        }
    }
}

void UIShop::reset(int32_t npcid) {
    std::string strid = string_format::extend_id(npcid, 7);
    // The whole stand action, not its first frame: the frames hang directly off the action node,
    // so reading stand/0 froze every NPC on frame 0. A stand with a single frame stays still.
    npc_ = img::wz::npc[strid + ".img"]["stand"];
    // Idle stands breathe back and forth; only one NPC in the archive carries the zigzag flag,
    // the rest would wrap 0,1,2,0,1,2 without this.
    npc_.set_zigzag(true);

    // The player's portrait is a copy of the live look standing still, so it blinks and shifts
    // its weight on its own animation clock without touching the character in the world.
    portrait_ = charlook_;
    portrait_.reset();
    portrait_.set_direction(false);

    for (auto &button : buttons_) {
        button.second->set_state(Button::State::NORMAL);
    }

    buttons_[Buttons::OVERALL]->set_state(Button::State::PRESSED);
    buttons_[Buttons::EQUIP]->set_state(Button::State::PRESSED);

    buy_state_.reset();
    sell_state_.reset();

    changeselltab(InventoryType::Id::EQUIP);

    makeactive();
}

void UIShop::modify(InventoryType::Id type) {
    if (type == sell_state_.tab) {
        changeselltab(type);
    }
}

void UIShop::confirm_transaction(uint8_t result) {
    // The server sends 0x00 for a purchase and 0x08 for a sale or a recharge.
    if (!is_active() || (result != 0x00 && result != 0x08)) {
        return;
    }

    // Reset first so another successful transaction restarts an ongoing smile.
    portrait_.set_expression(Expression::Id::DEFAULT);
    portrait_.set_expression(Expression::Id::SMILE);
}

void UIShop::add_item(int32_t id,
                      int32_t price,
                      int32_t pitch,
                      int32_t time,
                      int16_t buyable) {
    add_rechargable(id, price, pitch, time, 0, buyable);
}

void UIShop::add_rechargable(int32_t id,
                             int32_t price,
                             int32_t pitch,
                             int32_t time,
                             int16_t chargeprice,
                             int16_t buyable) {
    auto buyitem = BuyItem(meso_, id, price, pitch, time, chargeprice, buyable);
    buy_state_.add(buyitem);

    buy_slider_.setrows(LIST_ROWS, buy_state_.last_slot);
}

int16_t UIShop::slot_by_position(int16_t y) {
    int16_t yoff = y - 123;

    if (yoff > 0 && yoff < 38) {
        return 0;
    }
    if (yoff > 42 && yoff < 80) {
        return 1;
    }
    if (yoff > 84 && yoff < 122) {
        return 2;
    }
    if (yoff > 126 && yoff < 164) {
        return 3;
    }
    if (yoff > 168 && yoff < 206) {
        return 4;
    }
    if (yoff > 210 && yoff < 248) {
        return 5;
    }
    if (yoff > 252 && yoff < 290) {
        return 6;
    }
    if (yoff > 294 && yoff < 332) {
        return 7;
    }
    if (yoff > 336 && yoff < 374) {
        return 8;
    }
    return -1;
}

uint16_t UIShop::tabbyinventory(InventoryType::Id type) {
    switch (type) {
        case InventoryType::Id::EQUIP: return Buttons::EQUIP;
        case InventoryType::Id::USE: return Buttons::USE;
        case InventoryType::Id::ETC: return Buttons::ETC;
        case InventoryType::Id::SETUP: return Buttons::SETUP;
        case InventoryType::Id::CASH: return Buttons::CASH;
        case InventoryType::Id::SCROLL: return Buttons::SCROLL;
        case InventoryType::Id::ORE: return Buttons::ORE;
        default: return 0;
    }
}

void UIShop::exit_shop() {
    clear_tooltip();

    deactivate();
    fn_npc_shop_action();
}

UIShop::BuyItem::BuyItem(Texture cur,
                         int32_t i,
                         int32_t p,
                         int32_t pt,
                         int32_t t,
                         int16_t cp,
                         int16_t b) :
    currency_(cur),
    id_(i),
    price_(p),
    pitch_(pt),
    time(t),
    charge_price_(cp),
    buyable_(b) {
    name_label_ =
        Text(Text::Font::A11M, Text::Alignment::LEFT, Color::Name::MINESHAFT);
    price_label_ =
        Text(Text::Font::A11M, Text::Alignment::LEFT, Color::Name::MINESHAFT);

    const ItemData &item = ItemData::get(id_);

    if (item.is_valid()) {
        icon_ = item.get_icon(false);
        name_label_.change_text(item.get_name());
    }

    std::string mesostr = std::to_string(price_);
    string_format::split_number(mesostr);
    price_label_.change_text(mesostr + UIStrings::Shop::MESO_SUFFIX);
}

void UIShop::BuyItem::draw(Point<int16_t> pos) const {
    icon_.draw(pos + Point<int16_t>(0, 42));
    name_label_.draw(pos + Point<int16_t>(40, 6));
    currency_.draw(pos + Point<int16_t>(38, 29));
    price_label_.draw(pos + Point<int16_t>(55, 24));
}

int32_t UIShop::BuyItem::get_id() const {
    return id_;
}

int16_t UIShop::BuyItem::get_buyable() const {
    return buyable_;
}

UIShop::SellItem::SellItem(int32_t item_id,
                           int16_t count,
                           int16_t s,
                           bool sc,
                           Texture cur,
                           size_t affixes) {
    const ItemData &idata = ItemData::get(item_id);

    icon_ = idata.get_icon(false);
    id_ = item_id;
    sellable_ = count;
    slot_ = s;
    show_count_ = sc;
    affix_count_ = affixes;
    recharge_price_ = -1;

    name_label_ =
        Text(Text::Font::A11M, Text::Alignment::LEFT, Color::Name::MINESHAFT);
    price_label_ =
        Text(Text::Font::A11M, Text::Alignment::LEFT, Color::Name::MINESHAFT);
    recharge_label_ =
        Text(Text::Font::A11M, Text::Alignment::LEFT, Color::Name::MINESHAFT);

    std::string name = idata.get_name();

    if (name.length() >= 28) {
        name = name.substr(0, 28) + "..";
    }

    name_label_.change_text(name);

    int32_t price = idata.get_price();
    std::string mesostr = std::to_string(price);
    string_format::split_number(mesostr);
    price_label_.change_text(mesostr + UIStrings::Shop::MESO_SUFFIX);
}

void UIShop::SellItem::draw(Point<int16_t> pos, const AffixBadge &badges) const {
    // The single icon is drawn at pos + (43,42); Icon shifts its texture (0,32) in Y, so the
    // 32x32 box the affix halo and badge align to is that top-left pulled 32 pixels back up.
    const Point<int16_t> cell = pos + Point<int16_t>(43, 10);

    if (affix_count_ > 0) {
        badges.draw_glow(cell, id_, icon_, affix_count_);
    }

    icon_.draw(pos + Point<int16_t>(43, 42));

    if (show_count_) {
        static const Charset countset =
            Charset(img::wz::ui["Basic.img"]["ItemNo"],
                    Charset::Alignment::LEFT);
        countset.draw(std::to_string(sellable_), pos + Point<int16_t>(41, 28));
    }

    name_label_.draw(pos + Point<int16_t>(84, 6));
    price_label_.draw(pos + Point<int16_t>(84, 24));

    if (recharge_price_ >= 0) {
        recharge_label_.draw(pos
                             + Point<int16_t>(84 + price_label_.width() + 6, 24));
    }

    if (affix_count_ > 0) {
        badges.draw_badge(cell, affix_count_);
    }
}

void UIShop::SellItem::set_recharge_price(int32_t price) {
    if (price == recharge_price_) {
        return;
    }

    recharge_price_ = price;

    if (price < 0) {
        recharge_label_.change_text("");
        return;
    }

    std::string text = std::to_string(price);
    string_format::split_number(text);
    recharge_label_.change_text(
        std::string(UIStrings::Shop::RECHARGE_PREFIX) + text + UIStrings::Shop::MESO_SUFFIX);
}

int32_t UIShop::SellItem::get_id() const {
    return id_;
}

int16_t UIShop::SellItem::get_slot() const {
    return slot_;
}

int16_t UIShop::SellItem::get_sellable() const {
    return sellable_;
}

void UIShop::BuyState::reset() {
    items.clear();

    offset = 0;
    last_slot = 0;
    selection = -1;
}

void UIShop::BuyState::draw(Point<int16_t> parentpos,
                            const Texture &selected) const {
    for (int i = 0; i < 9; i++) {
        auto slot = i + offset;

        if (slot >= last_slot) {
            break;
        }

        auto itempos = Point<int16_t>(12, 116 + 42 * i);

        if (slot == selection) {
            selected.draw(parentpos + itempos + Point<int16_t>(35, 8));
        }

        items[slot].draw(parentpos + itempos);
    }
}

void UIShop::BuyState::show_item(int16_t slot, Point<int16_t> anchor) {
    int16_t absslot = slot + offset;

    if (absslot < 0 || absslot >= last_slot) {
        return;
    }

    int32_t itemid = items[absslot].get_id();

    if (InventoryType::is_equip_item(itemid)) {
        // A piece for sale is in nobody's bag, so the plain item preview has only the name and the
        // picture to show: everything else an equip is described by is read off the piece itself, and
        // there is no piece to read off. The panel built from the goods' own id says what a piece the
        // character owns would say, because it takes its numbers from the same record.
        UI::get().show_goods(Tooltip::Parent::SHOP, itemid, anchor);
    } else {
        UI::get().show_item(Tooltip::Parent::SHOP, itemid, anchor);
    }
}

void UIShop::BuyState::add(const BuyItem &item) {
    items.push_back(item);

    last_slot++;
}

void UIShop::BuyState::buy() const {
    if (selection < 0 || selection >= last_slot) {
        return;
    }

    const BuyItem &item = items[selection];
    int16_t buyable = item.get_buyable();
    int16_t slot = selection;
    int32_t itemid = item.get_id();

    if (buyable > 1) {
        const std::string question = UIStrings::Shop::BUY_QUESTION;

        auto onenter = [slot, itemid](int32_t qty) {
            auto shortqty = static_cast<int16_t>(qty);

            fn_npc_shop_action(slot, itemid, shortqty, true);
        };

        UI::get().emplace<UIEnterNumber>(question, onenter, buyable, 1);
    } else if (buyable > 0) {
        const std::string question = UIStrings::Shop::BUY_CONFIRM;

        auto ondecide = [slot, itemid](bool yes) {
            if (yes) {
                fn_npc_shop_action(slot, itemid, 1, true);
            }
        };

        UI::get().emplace<UIYesNo>(question, ondecide);
    }
}

void UIShop::BuyState::select(int16_t selected, bool previewed) {
    int16_t slot = selected + offset;

    if (previewed && slot == selection) {
        buy();
        return;
    }

    selection = slot;
}

void UIShop::SellState::reset() {
    items.clear();

    offset = 0;
    last_slot = 0;
    selection = -1;
    tab = InventoryType::Id::NONE;
    checked_slots.clear();
}

void UIShop::SellState::change_tab(const Inventory &inventory,
                                   InventoryType::Id newtab,
                                   Texture meso) {
    // Ticks belong to the tab they were made on; carrying them into another tab would tick pieces
    // the player never looked at. A rebuild of the same tab keeps them, minus whatever left the bag.
    // The scroll follows the same rule: a refill or a sale inside the tab leaves the list where it
    // was, only a real tab switch starts at the top.
    if (newtab != tab) {
        checked_slots.clear();
        offset = 0;
    }

    tab = newtab;

    items.clear();

    int16_t slots = static_cast<int16_t>(inventory.get_slotmax(tab));

    for (int i = 1; i <= slots; i++) {
        if (int32_t item_id = inventory.get_item_id(tab, i)) {
            int16_t count = inventory.get_item_count(tab, i);
            auto equip = inventory.get_equip(tab, i);
            size_t affixes = equip ? equip->get().get_affixes().size() : 0;
            items.emplace_back(item_id,
                               count,
                               i,
                               tab != InventoryType::Id::EQUIP,
                               meso,
                               affixes);
        }
    }

    last_slot = static_cast<int16_t>(items.size());

    for (auto iter = checked_slots.begin(); iter != checked_slots.end();) {
        bool present = false;

        for (const SellItem &item : items) {
            if (item.get_slot() == *iter) {
                present = true;
                break;
            }
        }

        if (present) {
            ++iter;
        } else {
            iter = checked_slots.erase(iter);
        }
    }
}

void UIShop::SellState::draw(Point<int16_t> parentpos,
                             const Texture &selected,
                             const Texture &check_on,
                             const Texture &check_off,
                             const AffixBadge &badges) const {
    for (int i = 0; i <= 8; i++) {
        auto slot = i + offset;

        if (slot >= last_slot) {
            break;
        }

        Point<int16_t> itempos(243, 116 + 42 * i);

        if (slot == selection) {
            selected.draw(parentpos + itempos + Point<int16_t>(78, 8));
        }

        items[slot].draw(parentpos + itempos, badges);

        // The tick box sits in the strip the row button gave up, shifted left from the right end.
        // The sprite's own origin is the old control's anchor, so it is added back to place the box.
        const Texture &tick =
            checked_slots.count(items[slot].get_slot()) ? check_on : check_off;
        tick.draw(parentpos + itempos + Point<int16_t>(307 + CHECK_SHIFT, 20) + tick.get_origin());
    }
}

void UIShop::SellState::show_item(int16_t slot, Point<int16_t> anchor) {
    int16_t absslot = slot + offset;

    if (absslot < 0 || absslot >= last_slot) {
        return;
    }

    const SellItem &item = items[absslot];

    if (tab == InventoryType::Id::EQUIP) {
        int16_t realslot = item.get_slot();
        UI::get().show_equip(Tooltip::Parent::SHOP, realslot, anchor);
    } else {
        int32_t itemid = item.get_id();
        UI::get().show_item(Tooltip::Parent::SHOP, itemid, anchor);
    }
}

const UIShop::SellItem *UIShop::SellState::item_at_row(int16_t row) const {
    const int16_t slot = row + offset;

    if (row < 0 || slot < 0 || slot >= last_slot) {
        return nullptr;
    }

    return &items[slot];
}

void UIShop::SellState::sell(bool skip_confirmation) const {
    if (selection < 0 || selection >= last_slot) {
        return;
    }

    const SellItem &item = items[selection];
    int32_t itemid = item.get_id();
    int16_t sellable = item.get_sellable();
    int16_t slot = item.get_slot();

    if (sellable > 1 || skip_confirmation) {
        sell_goods(itemid, slot, sellable);
        return;
    }

    if (sellable > 0) {
        const std::string question = UIStrings::Shop::SELL_CONFIRM;

        auto ondecide = [itemid, slot](bool yes) {
            if (yes) {
                fn_npc_shop_action(slot, itemid, 1, false);
            }
        };

        UI::get().emplace<UIYesNo>(question, ondecide);
    }
}

bool UIShop::SellState::select(int16_t selected, bool previewed) {
    int16_t slot = selected + offset;

    // A row that has not been looked at in this press is only marked: the preview goes up over it and
    // the piece stays where it is. Selling takes the row to be the marked one and the mark to still be
    // on show, so that the second click on a preview the player has already dismissed does not spend
    // the item instead of describing it again.
    if (!previewed || slot != selection) {
        selection = slot;

        return false;
    }

    sell(false);

    return true;
}

void UIShop::SellState::toggle(int16_t row) {
    int16_t slot = row + offset;

    if (slot < 0 || slot >= last_slot) {
        return;
    }

    int16_t bagslot = items[slot].get_slot();
    auto found = checked_slots.find(bagslot);

    if (found != checked_slots.end()) {
        checked_slots.erase(found);
    } else {
        checked_slots.insert(bagslot);
    }
}

bool UIShop::SellState::has_checked() const {
    return !checked_slots.empty();
}

void UIShop::SellState::sell_checked() const {
    struct Piece {
        int32_t itemid;
        int16_t slot;
        int16_t sellable;
    };

    std::vector<Piece> pieces;

    for (const SellItem &item : items) {
        if (item.get_sellable() > 0 && checked_slots.count(item.get_slot())) {
            pieces.push_back({ item.get_id(), item.get_slot(), item.get_sellable() });
        }
    }

    if (pieces.empty()) {
        return;
    }

    const std::string question =
        UIStrings::Shop::sell_checked_confirm(static_cast<int>(pieces.size()));

    auto ondecide = [pieces](bool yes) {
        if (yes) {
            for (const Piece &piece : pieces) {
                fn_npc_shop_action(piece.slot, piece.itemid, piece.sellable, false);
            }
        }
    };

    UI::get().emplace<UIYesNo>(question, ondecide);
}
}  // namespace ms