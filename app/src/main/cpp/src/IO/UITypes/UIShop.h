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

#include <set>

#include "../Character/Look/CharLook.h"
#include "../Components/AffixBadge.h"
#include "../Components/Slider.h"
#include "../Graphics/Animation.h"
#include "../Graphics/Text.h"
#include "../UIDragElement.h"

namespace ms {
class SkillBook;

class UIShop : public UIDragElement<PosSHOP> {
public:
    static constexpr Type TYPE = UIElement::Type::SHOP;
    static constexpr bool FOCUSED = true;
    static constexpr bool TOGGLED = true;

    UIShop(const CharLook &charlook,
           const Inventory &inventory,
           const SkillBook &skills);

    void draw(float alpha) const override;

    void update() override;

    Cursor::State send_cursor(bool clicked, Point<int16_t> position) override;

    void send_scroll(double yoffset) override;

    void send_key(int32_t keycode, bool pressed, bool escape) override;

    UIElement::Type get_type() const override;

    void reset(int32_t npcid);

    void add_item(int32_t id,
                  int32_t price,
                  int32_t pitch,
                  int32_t time,
                  int16_t buyable);

    void add_rechargable(int32_t id,
                         int32_t price,
                         int32_t pitch,
                         int32_t time,
                         int16_t chargeprice,
                         int16_t buyable);

    void modify(InventoryType::Id type);

    void confirm_transaction(uint8_t result);

protected:
    Button::State button_pressed(uint16_t buttonid) override;

private:
    void clear_tooltip();

    class SellItem;

    void show_item(int16_t slot, bool sale);

    // How many the server would add to this bag stack; 0 when it is full or not a star/bullet.
    int32_t recharge_shortage(const SellItem &item) const;

    // Whether the server would refill this bag stack: a star or bullet below its limit.
    bool can_recharge(const SellItem &item) const;

    // The mesos the server would charge for that refill, or -1 when there is nothing to refill.
    int32_t recharge_cost(const SellItem &item) const;

    void changeselltab(InventoryType::Id tab);

    int16_t slot_by_position(int16_t y);

    uint16_t tabbyinventory(InventoryType::Id type);

    void exit_shop();

    // Set by the click that completes a sale, which is the second click on the same row. The preview
    // is raised from the click that selects the row, so this is what tells the pass to leave it down
    // rather than put it back over the piece that has just been sold.
    bool sold_;

    // Whether the preview stood when this press came in, read before anything is done that could put
    // it down. The row button cannot ask for it itself: pressing a button takes the preview down
    // first, so by the time the row is reached the answer would always be no.
    bool previewed_;

    // Everything the window is not already using: the lists belong to their rows, the two scroll
    // strips to their sliders, and the tabs and buttons to themselves.
    bool is_in_drag_range(Point<int16_t> cursorpos) const override;

    enum Buttons : int16_t {
        BUY_ITEM,
        SELL_ITEM,
        EXIT,
        OVERALL,
        EQUIP,
        USE,
        ETC,
        SETUP,
        CASH,
        SCROLL,
        ORE,
        BUY0,
        BUY1,
        BUY2,
        BUY3,
        BUY4,
        BUY5,
        BUY6,
        BUY7,
        BUY8,
        CHECK0,
        CHECK1,
        CHECK2,
        CHECK3,
        CHECK4,
        CHECK5,
        CHECK6,
        CHECK7,
        CHECK8,
        RECH0,
        RECH1,
        RECH2,
        RECH3,
        RECH4,
        RECH5,
        RECH6,
        RECH7,
        RECH8,
        SELL0,
        SELL1,
        SELL2,
        SELL3,
        SELL4,
        SELL5,
        SELL6,
        SELL7,
        SELL8,
        NUM_BUTTONS
    };

    const CharLook &charlook_;
    const Inventory &inventory_;
    // Claw/Gun Mastery raise the stack limit of stars/bullets on the server, so the refill check
    // has to read the same levels or a mastered stack would look full at its base size.
    const SkillBook &skills_;

    // The player's portrait, a standing copy of the live look with its own animation clock.
    CharLook portrait_;

    Animation npc_;
    Texture buy_selection_;
    Texture sell_selection_;
    Texture check_on_;
    Texture check_off_;
    Texture meso_;
    AffixBadge affix_badge_;
    Text meso_label_;

    Slider buy_slider_;
    Slider sell_slider_;

    int16_t buy_x_;
    int16_t buy_width_;
    int16_t sell_x_;
    int16_t sell_width_;

    Point<int16_t> last_cursor_pos_;

    class BuyItem {
    public:
        BuyItem(Texture cur,
                int32_t i,
                int32_t p,
                int32_t pt,
                int32_t t,
                int16_t cp,
                int16_t b);

        void draw(Point<int16_t> position) const;

        int32_t get_id() const;

        int16_t get_buyable() const;

    private:
        Texture icon_;
        Texture currency_;
        int32_t id_;
        int32_t price_;
        int32_t pitch_;
        int32_t time;
        int16_t charge_price_;
        int16_t buyable_;
        Text name_label_;
        Text price_label_;
    };

    class SellItem {
    public:
        SellItem(int32_t item_id,
                 int16_t count,
                 int16_t slot,
                 bool showcount,
                 Texture cur,
                 size_t affixes);

        void draw(Point<int16_t> position, const AffixBadge &badges) const;

        int32_t get_id() const;

        int16_t get_slot() const;

        int16_t get_sellable() const;

        // Refill cost shown after the price; -1 removes it (a full stack, or not rechargeable).
        void set_recharge_price(int32_t price);

    private:
        Texture icon_;
        int32_t id_;
        int16_t slot_;
        int16_t sellable_;
        bool show_count_;
        size_t affix_count_;
        int32_t recharge_price_;
        Text name_label_;
        Text price_label_;
        Text recharge_label_;
    };

    struct BuyState {
        std::vector<BuyItem> items;
        int16_t offset;
        int16_t last_slot;
        int16_t selection;

        void reset();

        void draw(Point<int16_t> position, const Texture &selected) const;

        void show_item(int16_t slot, Point<int16_t> anchor);

        void add(const BuyItem &item);

        void buy() const;

        // As SellState::select: the row is asked for only while its preview still stands.
        void select(int16_t selected, bool previewed);
    };

    BuyState buy_state_;

    struct SellState {
        std::vector<SellItem> items;
        int16_t offset;
        InventoryType::Id tab;
        int16_t last_slot;
        int16_t selection;

        // Bag slots ticked for the batch sale. Kept against the bag slot rather than the row so a
        // scroll or a rebuild of the list does not move a tick onto another piece.
        std::set<int16_t> checked_slots;

        void reset();

        void change_tab(const Inventory &inventory,
                        InventoryType::Id type,
                        Texture meso);

        void draw(Point<int16_t> position,
                  const Texture &selected,
                  const Texture &check_on,
                  const Texture &check_off,
                  const AffixBadge &badges) const;

        void show_item(int16_t slot, Point<int16_t> anchor);

        // The piece drawn on screen row `row` (the list may be scrolled), or nullptr past the end.
        const SellItem *item_at_row(int16_t row) const;

        void sell(bool skip_confirmation) const;

        void toggle(int16_t row);

        bool has_checked() const;

        // One confirmation for the whole ticked set, each piece going out as its full stack.
        void sell_checked() const;

        // Whether this click completed the sale rather than only marking the row. That takes the row
        // to have been looked at already, which is what previewed says: the preview the row was
        // marked by, still standing.
        bool select(int16_t selected, bool previewed);
    };

    SellState sell_state_;
};
}  // namespace ms