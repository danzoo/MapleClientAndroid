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
#include "UIItemInventory.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>
#include <imgwz/wz.hpp>
#include <string>

#include "../../Constants.h"
#include "../../Character/Job.h"
#include "../../Data/EquipData.h"
#include "../../Gameplay/Stage.h"
#include "../../Net/Packets/GameplayPackets.h"
#include "../../Net/Packets/InventoryPackets.h"
#include "../Components/BigButton.h"
#include "../Components/MapleButton.h"
#include "../UI.h"
#include "../UIStrings.h"
#include "../VirtualGamepad.h"
#include "../Window.h"
#include "UIBook.h"
#include "UINotice.h"

namespace ms {
namespace {
auto fn_gather_items = []<typename... T>(T && ...args) {
    GatherItemsPacket(std::forward<T>(args)...).dispatch();
};
auto fn_sort_items = []<typename... T>(T && ...args) {
    SortItemsPacket(std::forward<T>(args)...).dispatch();
};
auto fn_equip_item = []<typename... T>(T && ...args) {
    EquipItemPacket(std::forward<T>(args)...).dispatch();
};
auto fn_use_item = []<typename... T>(T && ...args) {
    UseItemPacket(std::forward<T>(args)...).dispatch();
};
auto fn_use_chair = []<typename... T>(T && ...args) {
    UseChairPacket(std::forward<T>(args)...).dispatch();
};
auto fn_move_item = []<typename... T>(T && ...args) {
    MoveItemPacket(std::forward<T>(args)...).dispatch();
};
auto fn_scroll_equip = []<typename... T>(T && ...args) {
    ScrollEquipPacket(std::forward<T>(args)...).dispatch();
};
auto fn_drop_mesos = []<typename... T>(T && ...args) {
    DropMesosPacket(std::forward<T>(args)...).dispatch();
};
auto fn_spawn_pet = [](uint8_t slot, bool lead) {
    SpawnPetPacket(slot, lead).dispatch();
};
auto fn_pet_food = [](int16_t slot, int32_t item_id, int32_t pet_id = 0) {
    PetFoodPacket(slot, item_id, pet_id).dispatch();
};
auto fn_use_cash_item = [](int16_t slot, int32_t item_id) {
    UseCashItemPacket(slot, item_id).dispatch();
};
auto fn_pet_name_change = [](int16_t slot, int32_t item_id, std::string name) {
    PetNameChangePacket(slot, item_id, name).dispatch();
};

bool is_pet_summoned(const Inventory &inventory,
                     InventoryType::Id tab,
                     int16_t slot) {
    if (tab != InventoryType::Id::CASH) {
        return false;
    }

    const auto pet = inventory.get_pet(tab, slot);
    if (!pet) {
        return false;
    }

    const int64_t unique_id = pet->get().get_unique_id();
    for (const auto &active : Stage::get().get_player().get_pets()) {
        if (active.get_itemid()
            && static_cast<int64_t>(active.get_uniqueid()) == unique_id) {
            return true;
        }
    }

    return false;
}

// Throwing a piece out is asked for in two places: an icon dragged onto the map, and the control on
// the preview of a piece still in the bag. Only the first asks how many - a press on the preview
// spends one piece of the stack, so the bag is not emptied by a tap that was meant to read it.
void request_drop(InventoryType::Id tab,
                  int16_t slot,
                  int16_t count,
                  bool untradable,
                  bool cashitem,
                  bool ask_count) {
    if (cashitem) {
        UI::get().emplace<UIOk>("该物品无法丢弃。", [](bool) {});

        return;
    }

    // Everything the throw needs is taken by value: the preview stands while the bag underneath it
    // is scrolled, sorted or emptied, and the dialog it raises outlives this call.
    auto throw_out = [tab, slot, count, ask_count] {
        if (ask_count && count > 1) {
            auto onenter = [tab, slot](int32_t qty) {
                fn_move_item(tab, slot, 0, qty);
            };

            UI::get().emplace<UIEnterNumber>("要丢弃多少个？",
                                             onenter,
                                             count,
                                             count);
        } else {
            fn_move_item(tab, slot, 0, 1);

            // Throwing out the last piece empties the slot the preview describes, so the preview
            // goes with it. The count is read live rather than from the preview's snapshot: a
            // stack previewed at two and spent down to one still closes on its final throw.
            if (!ask_count
                && Stage::get().get_player().get_inventory().get_item_count(tab, slot) <= 1) {
                UI::get().clear_tooltip(Tooltip::Parent::ITEM_INVENTORY);
            }
        }
    };

    if (untradable) {
        auto onok = [throw_out](bool ok) {
            if (ok) {
                throw_out();
            }
        };

        UI::get().emplace<UIYesNo>(
            "该物品丢弃后无法找回。\\n仍要丢弃吗？",
            onok);
    } else {
        throw_out();
    }
}
}  // namespace

namespace {
constexpr int16_t AFFIX_GLOW_PAD = 3;
constexpr float AFFIX_GLOW_RADIUS = 3.0f;

Color affix_glow_color(size_t affixes) {
    if (affixes == 1) {
        return Color(0.35f, 0.57f, 1.00f, 1.0f);
    }
    if (affixes == 2) {
        return Color(1.00f, 0.78f, 0.24f, 1.0f);
    }
    return Color(0.78f, 0.45f, 1.00f, 1.0f);
}

// Same silhouette as the icon, feathered outwards, so the tinted draw reads as a soft halo.
// The halo is clipped to the slot's 32x32 icon box, the way the inventory UI frames an icon.
Texture build_affix_glow(const Texture &icon, Point<int16_t> origin) {
    const img::bitmap &bmp = icon.bitmap();
    const int16_t w = icon.width();
    const int16_t h = icon.height();
    if (!bmp || w <= 0 || h <= 0) {
        return {};
    }

    std::vector<uint8_t> pixels(bmp.length());
    if (bmp.decode_into(pixels.data(), pixels.size()) != pixels.size()) {
        return {};
    }

    std::vector<std::pair<int16_t, int16_t>> solid;
    solid.reserve(static_cast<size_t>(w) * h);
    for (int16_t y = 0; y < h; ++y) {
        for (int16_t x = 0; x < w; ++x) {
            if (pixels[(static_cast<size_t>(y) * w + x) * 4 + 3] > 32) {
                solid.emplace_back(x, y);
            }
        }
    }
    if (solid.empty()) {
        return {};
    }

    // Icon::draw shifts the texture (0,32) in Y, so the icon's top-left lands here in the slot.
    const int16_t tx = -origin.x();
    const int16_t ty = 32 - origin.y();

    const int16_t gw = w + AFFIX_GLOW_PAD * 2;
    const int16_t gh = h + AFFIX_GLOW_PAD * 2;
    std::vector<uint8_t> out(static_cast<size_t>(gw) * gh * 4, 0);
    for (int16_t gy = 0; gy < gh; ++gy) {
        for (int16_t gx = 0; gx < gw; ++gx) {
            const int16_t x = gx - AFFIX_GLOW_PAD;
            const int16_t y = gy - AFFIX_GLOW_PAD;
            const int16_t sx_pos = tx + x;
            const int16_t sy_pos = ty + y;
            if (sx_pos < 0 || sx_pos >= 32 || sy_pos < 0 || sy_pos >= 32) {
                continue;
            }
            float best = AFFIX_GLOW_RADIUS;
            for (const auto &[sx, sy] : solid) {
                const float dx = static_cast<float>(sx - x);
                const float dy = static_cast<float>(sy - y);
                const float d = std::sqrt(dx * dx + dy * dy);
                if (d < best) {
                    best = d;
                    if (best == 0.0f) {
                        break;
                    }
                }
            }
            if (best >= AFFIX_GLOW_RADIUS) {
                continue;
            }
            const float t = 1.0f - best / AFFIX_GLOW_RADIUS;
            uint8_t *p = &out[(static_cast<size_t>(gy) * gw + gx) * 4];
            p[0] = 255;
            p[1] = 255;
            p[2] = 255;
            p[3] = static_cast<uint8_t>(
                std::min(255.0f, std::pow(t, 0.9f) * 255.0f));
        }
    }

    return Texture(img::bitmap(std::make_shared<std::vector<uint8_t>>(std::move(out)),
                               gw,
                               gh));
}
}  // namespace

UIItemInventory::UIItemInventory(const Inventory &invent) :
    UIDragElement<PosINV>(),
    inventory_(invent),
    tab_(InventoryType::Id::EQUIP),
    sort_enabled_(false) {
    img::node Item = img::wz::ui["UIWindow2.img"]["Item"];

    // TODO: Change these to production
    backgrnd_ = Item["backgrnd"];
    backgrnd2_ = Item["backgrnd2"];
    backgrnd3_ = Item["backgrnd3"];

    bg_dimensions_ = backgrnd_.get_dimensions();

    img::node New = Item["New"];
    new_item_slot_ = New["inventory"];
    new_item_tab_ = New["Tab0"];

    projectile_ = Item["activeIcon"];
    active_icon2_ = Item["activeIcon2"];
    disabled_ = Item["disabled"];
    cash_coin_ = img::wz::ui["CashShop.img"]["CashItem"]["0"];

    // The Item/Quality triangles: 1 blue, 2 violet, 3 gold. Affixes map 1/2/3 to blue/gold/violet.
    img::node quality = Item["Quality"];
    affix_badge_1_ = quality["1"]["0"];
    affix_badge_2_ = quality["3"]["0"];
    affix_badge_3_ = quality["2"]["0"];

    img::node Tab = Item["Tab"];
    img::node taben = Tab["enabled"];
    img::node tabdis = Tab["disabled"];

    img::node close = img::wz::ui["Basic.img"]["BtClose3"];
    buttons_[Buttons::BT_CLOSE] = std::make_unique<MapleButton>(close);

    buttons_[Buttons::BT_TAB_EQUIP] =
        std::make_unique<TwoSpriteButton>(tabdis["0"], taben["0"]);
    buttons_[Buttons::BT_TAB_USE] =
        std::make_unique<TwoSpriteButton>(tabdis["1"], taben["1"]);
    buttons_[Buttons::BT_TAB_ETC] =
        std::make_unique<TwoSpriteButton>(tabdis["2"], taben["2"]);
    // Tab art order is equip/use/etc/scroll/ore/setup/cash; setup and cash moved to images 5/6.
    buttons_[Buttons::BT_TAB_SCROLL] =
        std::make_unique<TwoSpriteButton>(tabdis["3"], taben["3"]);
    buttons_[Buttons::BT_TAB_ORE] =
        std::make_unique<TwoSpriteButton>(tabdis["4"], taben["4"]);
    buttons_[Buttons::BT_TAB_SETUP] =
        std::make_unique<TwoSpriteButton>(tabdis["5"], taben["5"]);
    buttons_[Buttons::BT_TAB_CASH] =
        std::make_unique<TwoSpriteButton>(tabdis["6"], taben["6"]);

    buttons_[Buttons::BT_COIN] = std::make_unique<MapleButton>(Item["BtCoin3"]);
    buttons_[Buttons::BT_POINT] =
        std::make_unique<MapleButton>(Item["BtPoint0"]);
    img::node big_orange =
        img::wz::ui["UIWindow2.img"]["BtBigOrange_68_35"];
    buttons_[Buttons::BT_GATHER] = std::make_unique<BigButton>(
        big_orange, 191, 268, "GATHER", Text::Font::A15B, Text::Font::A15B_OUTLINE,
        Color::Name::WHITE, Color::Name::BLACK);
    buttons_[button_by_tab(tab_)]->set_state(Button::State::PRESSED);

    meso_label_ =
        Text(Text::Font::A11M, Text::Alignment::RIGHT, Color::Name::BLACK);
    maple_points_label_ =
        Text(Text::Font::A11M, Text::Alignment::RIGHT, Color::Name::BLACK);
    maple_points_label_.change_text("0");  // TODO: Implement

    // The bag is a fixed 6x7 grid: every tab's visible window is exactly the whole grid, so a tab
    // whose slot limit fits (<= MAX_SLOTS_) shows all of it at once and never scrolls. A tab with
    // more slots than the grid (CASH) starts here and slides the window with the slider.
    const int16_t window_last = static_cast<int16_t>(MAX_SLOTS_);
    slot_range_[InventoryType::Id::EQUIPPED] = { 1, window_last };
    slot_range_[InventoryType::Id::EQUIP] = { 1, window_last };
    slot_range_[InventoryType::Id::USE] = { 1, window_last };
    slot_range_[InventoryType::Id::SETUP] = { 1, window_last };
    slot_range_[InventoryType::Id::ETC] = { 1, window_last };
    slot_range_[InventoryType::Id::CASH] = { 1, window_last };
    slot_range_[InventoryType::Id::SCROLL] = { 1, window_last };
    slot_range_[InventoryType::Id::ORE] = { 1, window_last };

    slider_ = Slider(Slider::Type::DEFAULT_SILVER,
                     Range<int16_t>(60, 265),
                     260,
                     ROWS_,
                     // Rows of content = ceil(slots / columns). Subtracting the ROWS_ viewport
                     // inside the slider leaves a row_max_ of 0 when the whole tab fits the grid
                     // (so it cannot scroll items out of view) and the exact number of scroll
                     // steps when it does not (CASH).
                     static_cast<int16_t>(std::min<uint64_t>(
                         (inventory_.get_slotmax(tab_) + COLUMNS_ - 1) / COLUMNS_,
                         INT16_MAX)),
                     [&](bool upwards) {
                         int16_t shift = upwards ? -COLUMNS_ : COLUMNS_;
                         bool above = slot_range_[tab_].first + shift > 0;
                         bool below =
                             static_cast<uint64_t>(slot_range_[tab_].second + shift)
                             < inventory_.get_slotmax(tab_) + 1 + COLUMNS_;

                         if (above && below) {
                             clear_tooltip();
                             slot_range_[tab_].first += shift;
                             slot_range_[tab_].second += shift;
                             load_icons();
                         }
                     });

    dimension_ = bg_dimensions_;
    buttons_[Buttons::BT_CLOSE]->set_position(Point<int16_t>(dimension_.x() - 22, 6));

    buttons_[Buttons::BT_COIN]->set_active(true);
    buttons_[Buttons::BT_POINT]->set_active(true);
    set_sort(sort_enabled_);

    clear_new();
    load_icons();
}

void UIItemInventory::draw(float alpha) const {
    UIElement::draw_sprites(alpha);

    // The value boxes live in backgrnd3; the numbers hang two pixels off each box's right border
    // and ride the box when it moves, so the points row sits three pixels lower than the meso row's
    // own box top offset because its box is drawn three pixels down the panel.
    Point<int16_t> mesolabel_pos = position_ + Point<int16_t>(184, 263);
    Point<int16_t> maplepointslabel_pos = position_ + Point<int16_t>(184, 284);

    backgrnd_.draw(position_);
    backgrnd2_.draw(position_);
    backgrnd3_.draw(position_);

    slider_.draw(position_ + Point<int16_t>(0, -16));

    meso_label_.draw(mesolabel_pos);
    maple_points_label_.draw(maplepointslabel_pos);

    auto range = slot_range_.at(tab_);

    uint64_t numslots = inventory_.get_slotmax(tab_);

    // Walk the grid cell by cell and resolve each cell to the slot the window puts there, so a
    // scrolled window (CASH) draws the slots it actually covers, not always slots 1..MAX_SLOTS_.
    for (uint16_t cell = 0; cell < MAX_SLOTS_; cell++) {
        int16_t slot = static_cast<int16_t>(range.first + cell);
        Point<int16_t> slotpos = get_slotpos(slot);

        auto icon = icons_.find(slot);

        if (icon != icons_.end()) {
            if (icon->second) {
                const int32_t item_id = icon->second->get_item_id();
                const auto equip = inventory_.get_equip(tab_, slot);
                const size_t affix_count =
                    equip ? equip->get().get_affixes().size() : 0;

                const auto glow = affix_glows_.find(slot);
                if (glow != affix_glows_.end() && affix_count > 0) {
                    // The icon texture is shifted (0,32) by Icon, so its top-left sits at
                    // slotpos + (-origin.x, 32 - origin.y); the halo carries AFFIX_GLOW_PAD
                    // pixels of feather on each side.
                    const Point<int16_t> origin =
                        ItemData::get(item_id).get_icon(false).get_origin();
                    glow->second.draw(DrawArgument(
                        position_ + slotpos
                            + Point<int16_t>(-origin.x() - AFFIX_GLOW_PAD,
                                             32 - origin.y() - AFFIX_GLOW_PAD),
                        affix_glow_color(affix_count)));
                }

                icon->second->draw(position_ + slotpos);

                if (item_id != 0 && ItemData::get(item_id).is_cashitem()) {
                    // The coin's origin is its bottom-right corner, so anchoring it there keeps it
                    // on the slot corner at any icon size.
                    cash_coin_.draw(position_ + slotpos
                                    + Point<int16_t>(ICON_WIDTH_ - 3, ICON_HEIGHT_ - 3));
                }

                // Summoned pets and active pet functional items wear the orange frame, drawn on
                // top of the icon and the cash coin badge.
                if (is_pet_summoned(inventory_, tab_, slot)
                    || (equip && Inventory::is_pet_functional_item(item_id)
                        && (equip->get().get_flags() & Equip::FLAG_PET_ACTIVE))) {
                    active_icon2_.draw(position_ + slotpos);
                }

                if (affix_count > 0) {
                    const Texture *badge = nullptr;
                    if (affix_count == 1) {
                        badge = &affix_badge_1_;
                    } else if (affix_count == 2) {
                        badge = &affix_badge_2_;
                    } else if (affix_count >= 3) {
                        badge = &affix_badge_3_;
                    }
                    if (badge) {
                        badge->draw(position_ + slotpos + Point<int16_t>(1, 1));
                    }
                }
            }
        } else if (static_cast<uint64_t>(slot) > numslots) {
            disabled_.draw(position_ + slotpos);
        }
    }

    int16_t bulletslot = inventory_.get_bulletslot();

    if (tab_ == InventoryType::Id::USE && is_visible(bulletslot)) {
        projectile_.draw(position_ + get_slotpos(bulletslot));
    }

    if (tab_ == new_tab_) {
        new_item_tab_.draw(position_ + get_tabpos(new_tab_), alpha);

        if (is_visible(new_slot_)) {
            new_item_slot_.draw(
                position_ + get_slotpos(new_slot_) + Point<int16_t>(1, 1),
                alpha);
        }
    }

    UIElement::draw_buttons(alpha);
}

void UIItemInventory::draw_selection(Point<int16_t> tooltip_anchor) const {
    const auto icon = icons_.find(selected_slot_);
    if (selected_slot_ <= 0 || icon == icons_.end() || !icon->second
        || !is_visible(selected_slot_)) {
        return;
    }

    const Point<int16_t> slotpos =
        position_ + get_slotpos(selected_slot_);
    if (tooltip_anchor != slotpos + Point<int16_t>(ICON_WIDTH_ / 2, ICON_HEIGHT_ / 2)) {
        return;
    }

    // The existing activeIcon is a transparent-centred frame, also used for ammunition.
    projectile_.draw(slotpos);
}

void UIItemInventory::update() {
    UIElement::update();

    // The NEW badge is played at three quarters of real time, the six milliseconds of art it used to
    // be walked through every eight millisecond tick.
    new_item_tab_.update(Constants::REDUCED_ANIMATION_MS);
    new_item_slot_.update(Constants::REDUCED_ANIMATION_MS);

    std::string meso_str = std::to_string(inventory_.get_meso());
    string_format::split_number(meso_str);

    meso_label_.change_text(meso_str);
}

void UIItemInventory::update_slot(int16_t slot) {
    if (int32_t item_id = inventory_.get_item_id(tab_, slot)) {
        int16_t count;

        if (tab_ == InventoryType::Id::EQUIP
            || InventoryType::is_equip_item(item_id)) {
            count = -1;
        } else {
            count = inventory_.get_item_count(tab_, slot);
        }

        const bool untradable = ItemData::get(item_id).is_untradable();
        const bool cashitem = ItemData::get(item_id).is_cashitem();
        const Texture &texture = ItemData::get(item_id).get_icon(false);
        EquipSlot::Id eqslot = inventory_.find_equipslot(item_id);

        icons_[slot] =
            std::make_unique<Icon>(std::make_unique<ItemIcon>(*this,
                                                              tab_,
                                                              eqslot,
                                                              slot,
                                                              item_id,
                                                              count,
                                                              untradable,
                                                              cashitem),
                                   texture,
                                   count);

        // Chairs, pets and equipment (cash equipment included) never stack, so the quantity
        // digits would only ever read "1".
        const int32_t prefix = item_id / 10000;
        if (prefix == 301 || prefix == 500
            || InventoryType::is_equip_item(item_id)) {
            icons_[slot]->set_show_count(false);
        }

        const auto equip = inventory_.get_equip(tab_, slot);
        if (equip && !equip->get().get_affixes().empty()) {
            auto cached = affix_glow_cache_.find(item_id);
            if (cached == affix_glow_cache_.end()) {
                cached = affix_glow_cache_
                             .emplace(item_id,
                                      build_affix_glow(texture,
                                                       texture.get_origin()))
                             .first;
            }
            affix_glows_[slot] = cached->second;
        } else {
            affix_glows_.erase(slot);
        }
    } else {
        if (icons_.count(slot)) {
            icons_.erase(slot);
        }
        affix_glows_.erase(slot);
    }
}

void UIItemInventory::load_icons() {
    if (selected_slot_ != 0) {
        clear_tooltip();
    }
    icons_.clear();
    affix_glows_.clear();

    const auto range = slot_range_.at(tab_);
    uint64_t numslots = inventory_.get_slotmax(tab_);

    // Only the slots the window currently covers need icons; scrolling reloads for the new window.
    for (int16_t slot = range.first; slot <= range.second; slot++) {
        if (slot >= 0 && static_cast<uint64_t>(slot) <= numslots) {
            update_slot(slot);
        }
    }
}

Button::State UIItemInventory::button_pressed(uint16_t buttonid) {
    InventoryType::Id oldtab = tab_;

    switch (buttonid) {
        case Buttons::BT_CLOSE: toggle_active(); return Button::State::NORMAL;
        case Buttons::BT_TAB_EQUIP: tab_ = InventoryType::Id::EQUIP; break;
        case Buttons::BT_TAB_USE: tab_ = InventoryType::Id::USE; break;
        case Buttons::BT_TAB_SETUP: tab_ = InventoryType::Id::SETUP; break;
        case Buttons::BT_TAB_ETC: tab_ = InventoryType::Id::ETC; break;
        case Buttons::BT_TAB_CASH: tab_ = InventoryType::Id::CASH; break;
        case Buttons::BT_TAB_SCROLL: tab_ = InventoryType::Id::SCROLL; break;
        case Buttons::BT_TAB_ORE: tab_ = InventoryType::Id::ORE; break;
        case Buttons::BT_GATHER:
            if (sort_enabled_) {
                fn_sort_items(tab_);
            } else {
                fn_gather_items(tab_);
            }
            return Button::State::PRESSED;
        case Buttons::BT_COIN: {
            const std::string question = "How many do you want to drop?";
            auto onenter = [](auto amount) { fn_drop_mesos(amount); };

            UI::get().emplace<UIEnterNumber>(question, onenter, 50000, 10);
        } break;
        case Buttons::BT_POINT: return Button::State::NORMAL;
    }

    if (tab_ != oldtab) {
        uint16_t row = slot_range_.at(tab_).first / COLUMNS_;
        slider_.setrows(row,
                        ROWS_,
                        static_cast<int16_t>(std::min<uint64_t>(
                            (inventory_.get_slotmax(tab_) + COLUMNS_ - 1) / COLUMNS_,
                            INT16_MAX)));

        buttons_[button_by_tab(oldtab)]->set_state(Button::State::NORMAL);
        buttons_[button_by_tab(tab_)]->set_state(Button::State::PRESSED);

        load_icons();
        set_sort(false);
    }

    return Button::State::IDENTITY;
}

void UIItemInventory::doubleclick(Point<int16_t> cursorpos) {
    int16_t slot = slot_by_position(cursorpos - position_);

    if (icons_.count(slot) && is_visible(slot)) {
        if (int32_t item_id = inventory_.get_item_id(tab_, slot)) {
            switch (tab_) {
                case InventoryType::Id::EQUIP:
                    // Double-tapping an equip either wears it or pops a "can't equip" dialog;
                    // either way the preview that the first tap raised must go, or it hangs over
                    // the result (and over the dialog).
                    clear_tooltip();
                    if (can_wear_equip(slot)) {
                        fn_equip_item(slot, inventory_.find_equipslot(item_id), tab_);
                        Sound(Sound::Name::DRAG_END).play();
                    }
                    break;
                case InventoryType::Id::USE:
                    if (Inventory::is_selectable_projectile(item_id)) {
                        Stage::get().get_player().select_projectile(slot, item_id);
                    } else if (item_id / 10000 == 212) {
                        fn_pet_food(slot, item_id);
                    } else {
                        fn_use_item(slot, item_id);
                    }
                    break;
                case InventoryType::Id::CASH:
                    if (InventoryType::is_equip_item(item_id)) {
                        clear_tooltip();
                        if (can_wear_equip(slot)) {
                            fn_equip_item(slot, inventory_.find_equipslot(item_id),
                                          tab_);
                            Sound(Sound::Name::DRAG_END).play();
                        }
                    } else if (item_id / 10000 == 500) {
                        clear_tooltip();
                        fn_spawn_pet(static_cast<uint8_t>(slot), false);
                    } else if (item_id / 10000 == 517) {
                        clear_tooltip();
                        UI::get().emplace<UIEnterString>(
                            "请输入宠物名字。",
                            [slot, item_id](std::string name) {
                                if (!name.empty()) {
                                    fn_pet_name_change(slot, item_id, name);
                                }
                            });
                    } else if (item_id / 10000 == 524) {
                        clear_tooltip();
                        fn_use_cash_item(slot, item_id);
                    }
                    break;
                case InventoryType::Id::SETUP:
                    // Chairs live on the setup tab. The server only broadcasts the sit to the
                    // *other* players, so the local player has to drop into the sit pose here too.
                    if (item_id / 10000 == 301
                        && Stage::get().get_player().can_use_chair()) {
                        fn_use_chair(item_id);
                        Stage::get().get_player().set_chair(item_id);
                        Stage::get().get_player().set_state(Char::State::SIT);
                    }
                    break;
                case InventoryType::Id::ETC:
                    // Books live on the etc tab and are read locally: the pages come out of
                    // Item.wz/Etc/0416.img and the server is not asked to consume anything.
                    if (ItemData::get(item_id).is_book()) {
                        clear_tooltip();
                        UI::get().emplace<UIBook>(item_id);
                    }
                    break;
            }
        }
    }
}

bool UIItemInventory::send_icon(const Icon &icon, Point<int16_t> cursorpos) {
    int16_t slot = slot_by_position(cursorpos - position_);

    if (slot > 0) {
        int32_t item_id = inventory_.get_item_id(tab_, slot);
        EquipSlot::Id eqslot;
        bool equip;

        if (item_id
            && (tab_ == InventoryType::Id::EQUIP
                || InventoryType::is_equip_item(item_id))) {
            eqslot = inventory_.find_equipslot(item_id);
            equip = true;
        } else {
            eqslot = EquipSlot::Id::NONE;
            equip = false;
        }

        return icon.drop_on_items(tab_, eqslot, slot, equip);
    }

    return true;
}

void UIItemInventory::send_scroll(double yoffset) {
    if (slider_.isenabled()) {
        slider_.send_scroll(yoffset);
    }
}

Cursor::State UIItemInventory::send_cursor(bool pressed,
                                           Point<int16_t> cursorpos) {
    // The base walks buttons_ of its own and so does the tail of this function, so it is only asked
    // where the press cannot reach that tail: mid-carry, and on the title strip. Asking it everywhere
    // fires the control under the finger twice, and two click sounds started together clip.
    if (dragged_ || in_drag_range(cursorpos)) {
        Cursor::State dstate = UIDragElement::send_cursor(pressed, cursorpos);

        if (dragged_) {
            return dstate;
        }
    }

    Point<int16_t> cursor_relative = cursorpos - position_;

    // The slider's touch strip is its eight pixel track padded by six on each side, and the
    // combined gather/sort button now sits under that strip. Asked first, the slider swallows the
    // button's right column - a press there scrolls a grid that cannot scroll instead of pressing
    // the button the finger is on - so a press that lands on a button never reaches the strip.
    uint16_t buttonid;
    bool on_button = button_at(cursorpos, buttonid);

    if (slider_.isenabled() && !on_button) {
        Cursor::State sstate = slider_.send_cursor(cursor_relative, pressed);

        if (sstate != Cursor::State::IDLE) {
            clear_tooltip();

            return sstate;
        }
    }

    int16_t slot = slot_by_position(cursor_relative);
    Icon *icon = get_icon(slot);
    bool is_icon = icon && is_visible(slot);

    if (is_icon) {
        if (!pressed) {
            if (icon->binding() && VirtualGamepad::get().binding_target_active()) {
                return Cursor::State::CAN_DRAG;
            }

            return Cursor::State::CAN_GRAB;
        }

        // A tap previews, a hold picks the icon up. The touch layer tells the two apart with
        // Window::is_hold_press(), because a press arrives for both.
        if (!Window::get().is_hold_press()) {
            show_item(slot);

            return Cursor::State::IDLE;
        }

        clear_tooltip();
        Point<int16_t> slotpos = get_slotpos(slot);
        icon->start_drag(cursor_relative - slotpos);
        UI::get().drag_icon(icon);

        return Cursor::State::GRABBING;
    }

    // Same rule as the skill book: the preview is drawn at the cursor, so it has to go the moment
    // the cursor is no longer over an item, not only when the finger presses again.
    clear_tooltip();

    return UIElement::send_cursor(pressed, cursorpos);
}

// The head of the background hangs its origin above the window anchor, so stretching the art's top
// lifts the title strip with it and the fixed band of the base class ends up on plain body. The
// strip that carries the window therefore starts at the art's top edge and runs to the tab row;
// the close button on it keeps its press.
bool UIItemInventory::is_in_drag_range(Point<int16_t> cursorpos) const {
    uint16_t buttonid;

    if (button_at(cursorpos, buttonid)) {
        return false;
    }

    Point<int16_t> relative = cursorpos - position_;
    int16_t head_top = -backgrnd_.get_origin().y();

    return relative.x() >= 0 && relative.x() < dimension_.x()
           && relative.y() >= head_top && relative.y() < get_tabpos(tab_).y();
}

bool UIItemInventory::is_in_range(Point<int16_t> cursorpos) const {
    int16_t head_top = -backgrnd_.get_origin().y();
    Rectangle<int16_t> bounds(position_ + Point<int16_t>(0, head_top),
                              position_ + Point<int16_t>(dimension_.x(),
                                                         head_top + dimension_.y()));

    return bounds.contains(cursorpos);
}

void UIItemInventory::send_key(int32_t keycode, bool pressed, bool escape) {
    if (pressed) {
        if (escape) {
            toggle_active();
        } else if (keycode == KeyAction::Id::TAB) {
            clear_tooltip();

            InventoryType::Id newtab;

            switch (tab_) {
                case InventoryType::Id::EQUIP:
                    newtab = InventoryType::Id::USE;
                    break;
                case InventoryType::Id::USE:
                    newtab = InventoryType::Id::ETC;
                    break;
                case InventoryType::Id::ETC:
                    newtab = InventoryType::Id::SCROLL;
                    break;
                case InventoryType::Id::SCROLL:
                    newtab = InventoryType::Id::ORE;
                    break;
                case InventoryType::Id::ORE:
                    newtab = InventoryType::Id::SETUP;
                    break;
                case InventoryType::Id::SETUP:
                    newtab = InventoryType::Id::CASH;
                    break;
                case InventoryType::Id::CASH:
                    newtab = InventoryType::Id::EQUIP;
                    break;
                default:
                    newtab = InventoryType::Id::EQUIP;
                    break;
            }

            button_pressed(button_by_tab(newtab));
        }
    }
}

UIElement::Type UIItemInventory::get_type() const {
    return TYPE;
}

void UIItemInventory::modify(InventoryType::Id type,
                             int16_t slot,
                             int8_t mode,
                             int16_t arg) {
    if (slot <= 0) {
        return;
    }

    if (type == tab_) {
        // The preview describes a particular slot record, not whichever item later occupies it.
        // Positive stack-count updates keep that record; replacement/removal/movement do not.
        // A pet slot is rewritten as remove + add whenever the pet's numbers change (feeding,
        // commands), but the preview still describes the same pet, so it stays up and is rebuilt
        // from the refreshed record instead of closing.
        const bool pet_preview = selected_item_id_ / 10000 == 500;
        if (selected_slot_ != 0) {
            const bool source_changed = slot == selected_slot_
                && (mode == Inventory::Modification::ADD
                    || mode == Inventory::Modification::REMOVE
                    || ((mode == Inventory::Modification::CHANGE_COUNT
                         || mode == Inventory::Modification::ADD_COUNT) && arg <= 0));
            const bool source_moved = mode == Inventory::Modification::SWAP && arg != slot
                && (slot == selected_slot_ || arg == selected_slot_);
            if ((source_changed && !pet_preview) || source_moved) {
                clear_tooltip();
            }
        }

        switch (mode) {
            case Inventory::Modification::ADD:
                update_slot(slot);

                // A stack the server placed in a slot other than the one the packet named leaves
                // the targeted refresh with nothing to show; rebuilding from the bag always agrees
                // with the model, whichever slot it chose.
                if (icons_.find(slot) == icons_.end()) {
                    load_icons();
                }

                new_tab_ = type;
                new_slot_ = slot;
                break;
            case Inventory::Modification::CHANGE_COUNT:
            case Inventory::Modification::ADD_COUNT:
                if (auto *icon = get_icon(slot)) {
                    icon->set_count(arg);
                }

                break;
            case Inventory::Modification::SWAP:
                if (arg != slot) {
                    update_slot(slot);
                    update_slot(arg);
                }

                break;
            case Inventory::Modification::REMOVE: update_slot(slot); break;
            case Inventory::Modification::UPDATE_FLAG:
                if (selected_slot_ == slot) {
                    clear_tooltip();
                }

                update_slot(slot);
                break;
        }

        // The refreshed pet record is already in the model when the add is handled, so the
        // preview can be rewritten with the pet's new level/closeness/fullness.
        if (mode == Inventory::Modification::ADD && selected_slot_ == slot
            && selected_item_id_ / 10000 == 500) {
            show_item(slot);
        }
    }

    switch (mode) {
        case Inventory::Modification::ADD:
        case Inventory::Modification::ADD_COUNT:
            new_tab_ = type;
            new_slot_ = slot;
            break;
        case Inventory::Modification::CHANGE_COUNT:
        case Inventory::Modification::SWAP:
        case Inventory::Modification::REMOVE:
            if (new_slot_ == slot && new_tab_ == type) {
                clear_new();
            }

            break;
        case Inventory::Modification::UPDATE_FLAG: break;
    }
}

void UIItemInventory::set_sort(bool enabled) {
    sort_enabled_ = enabled;

    static_cast<BigButton *>(buttons_[Buttons::BT_GATHER].get())
        ->set_label(enabled ? UIStrings::Inventory::SORT
                            : UIStrings::Inventory::GATHER);
}

void UIItemInventory::change_tab(InventoryType::Id type) {
    button_pressed(button_by_tab(type));
}

void UIItemInventory::clear_new() {
    new_tab_ = InventoryType::Id::NONE;
    new_slot_ = 0;
}

void UIItemInventory::toggle_active() {
    UIElement::toggle_active();

    if (!active_) {
        clear_new();
        clear_tooltip();
    }
}

void UIItemInventory::show_item(int16_t slot) {
    const int32_t item_id = inventory_.get_item_id(tab_, slot);
    if (!item_id) {
        clear_tooltip();
        return;
    }
    selected_slot_ = slot;
    selected_item_id_ = item_id;

    // The preview stands in the middle of the slot that was touched rather than under the finger,
    // so that where inside the slot the finger happened to land says nothing about where the words
    // appear. The same choice of slot table the drawing makes, so the anchor and the art agree.
    const Point<int16_t> centre = position_ + get_slotpos(slot)
        + Point<int16_t>(ICON_WIDTH_ / 2, ICON_HEIGHT_ / 2);

    if (tab_ == InventoryType::Id::EQUIP
        || InventoryType::is_equip_item(item_id)) {
        UI::get().show_equip(Tooltip::Parent::ITEM_INVENTORY, slot, centre,
                             tab_);
    } else {
        UI::get().show_item(Tooltip::Parent::ITEM_INVENTORY, item_id, centre, slot);
    }

    // Every preview of a piece in the bag carries the way to throw it out. The reading is taken from
    // the slot that was touched, not from the bag as it stands when the control is pressed: the
    // preview stands still while the slots underneath it are scrolled or refilled.
    const InventoryType::Id tab = tab_;
    const int16_t count = (tab == InventoryType::Id::EQUIP
                           || InventoryType::is_equip_item(item_id))
                              ? 1
                              : inventory_.get_item_count(tab, slot);
    const bool untradable = ItemData::get(item_id).is_untradable();
    const bool cashitem = ItemData::get(item_id).is_cashitem();

    if (tab == InventoryType::Id::EQUIP
        || InventoryType::is_equip_item(item_id)) {
        // Wearing straight from the preview, the same path a double-tap on the slot takes. It stands
        // left of the drop control, a thumb's width apart, so the two are not one mistaken press.
        // Active pet functional items toggle off again from here instead of being worn.
        const bool pet_functional = Inventory::is_pet_functional_item(item_id);
        const bool pet_active = pet_functional
            && inventory_.is_pet_functional_active(item_id);
        UI::get().add_tooltip_action(
            pet_active ? UIStrings::Inventory::ACTION_UNEQUIP
                       : UIStrings::Inventory::ACTION_EQUIP,
            [this, slot, tab] {
                clear_tooltip();

                if (can_wear_equip(slot)) {
                    fn_equip_item(slot,
                                  inventory_.find_equipslot(
                                      inventory_.get_item_id(tab, slot)),
                                  tab);
                    Sound(Sound::Name::DRAG_END).play();
                }
            });
    } else if (tab == InventoryType::Id::USE) {
        // Projectiles can only be made current while the matching weapon is worn; other
        // consumables keep the plain use path. Wearing an equip may still change, so the weapon is
        // read when the preview opens rather than cached.
        const bool selectable_projectile =
            Inventory::is_selectable_projectile(item_id);
        const bool projectile_matches =
            !selectable_projectile
            || (Inventory::projectile_matches_weapon(
                    item_id, Stage::get().get_player().get_weapontype())
                && Inventory::projectile_usable_at_level(
                    item_id, Stage::get().get_player().get_level()));

        if (projectile_matches) {
            // Consumables are used straight from the preview, the same path a double-tap on the
            // slot takes. Unlike wearing an equip the piece may still have another use left, so
            // the preview stays put and the server's removal of the last one takes it down.
            UI::get().add_tooltip_action(UIStrings::Inventory::ACTION_USE, [this, slot, selectable_projectile] {
                if (int32_t use_id =
                        inventory_.get_item_id(InventoryType::Id::USE, slot)) {
                    if (selectable_projectile) {
                        Stage::get().get_player().select_projectile(slot, use_id);
                    } else if (use_id / 10000 == 212) {
                        fn_pet_food(slot, use_id);
                    } else {
                        fn_use_item(slot, use_id);
                    }
                }
            });
        }
    } else if (tab == InventoryType::Id::ETC) {
        // Book items are read locally, the same path a double-tap on the slot takes.
        if (ItemData::get(item_id).is_book()) {
            UI::get().add_tooltip_action(UIStrings::Inventory::ACTION_OPEN, [this, item_id] {
                clear_tooltip();
                UI::get().emplace<UIBook>(item_id);
            });
        }
    } else if (tab == InventoryType::Id::CASH
               && !InventoryType::is_equip_item(item_id)) {
        switch (item_id / 10000) {
            case 500: {
                const bool summoned = is_pet_summoned(inventory_, tab, slot);

                UI::get().add_tooltip_action(
                    summoned ? UIStrings::Pet::RECALL : UIStrings::Pet::SUMMON,
                    [this, slot] {
                        clear_tooltip();
                        fn_spawn_pet(static_cast<uint8_t>(slot), false);
                    });

                if (summoned) {
                    const auto pet = inventory_.get_pet(tab, slot);
                    const int32_t pet_id =
                        pet ? static_cast<int32_t>(pet->get().get_unique_id()) : 0;

                    UI::get().add_tooltip_action(UIStrings::Pet::FEED, [this, pet_id] {
                        const uint64_t slotmax =
                            inventory_.get_slotmax(InventoryType::Id::USE);

                        for (int16_t food_slot = 1; food_slot <= slotmax; ++food_slot) {
                            const int32_t food_id =
                                inventory_.get_item_id(InventoryType::Id::USE, food_slot);

                            if (food_id / 10000 == 212) {
                                fn_pet_food(food_slot, food_id, pet_id);
                                return;
                            }
                        }

                        UI::get().emplace<UIOk>("没有可以喂食的宠物食品。", [](bool) {});
                    });
                }
                break;
            }
            case 517:
                UI::get().add_tooltip_action(UIStrings::Inventory::ACTION_RENAME, [slot, item_id] {
                    UI::get().emplace<UIEnterString>(
                        "请输入宠物名字。",
                        [slot, item_id](std::string name) {
                            if (!name.empty()) {
                                fn_pet_name_change(slot, item_id, name);
                            }
                        });
                });
                break;
            case 524:
                UI::get().add_tooltip_action(UIStrings::Inventory::ACTION_USE, [slot, item_id] {
                    fn_use_cash_item(slot, item_id);
                });
                break;
        }
    }

    // Cash items cannot be thrown out, so the control is left off their preview entirely.
    if (!cashitem) {
        // Resting the finger on 丢掉 keeps spending one piece of the stack until it is emptied or the
        // finger lifts; a tap still spends a single piece.
        UI::get().add_tooltip_action(UIStrings::Inventory::ACTION_DROP, [tab, slot, count, untradable] {
            request_drop(tab, slot, count, untradable, false, false);
        }, true);
    }
}

void UIItemInventory::clear_tooltip() {
    selected_slot_ = 0;
    selected_item_id_ = 0;
    UI::get().clear_tooltip(Tooltip::Parent::ITEM_INVENTORY);
}

bool UIItemInventory::is_visible(int16_t slot) const {
    return !is_not_visible(slot);
}

bool UIItemInventory::is_not_visible(int16_t slot) const {
    auto range = slot_range_.at(tab_);

    return slot < range.first || slot > range.second;
}

bool UIItemInventory::can_wear_equip(int16_t slot) const {
    const Player &player = Stage::get().get_player();
    const CharStats &stats = player.get_stats();
    const CharLook &look = player.get_look();
    const bool alerted = look.get_alerted();

    if (alerted) {
        UI::get().emplace<UIOk>("当前无法完成该操作。\\n请先躲避攻击后再试。",
                                [](bool) {});
        return false;
    }

    if (stats.get_stat(MapleStat::Id::JOB) == Job::TEST_JOB) {
        return true;
    }

    const int32_t item_id = inventory_.get_item_id(tab_, slot);
    const EquipData &equipdata = EquipData::get(item_id);
    const ItemData &itemdata = equipdata.get_itemdata();

    const int8_t reqGender = itemdata.get_gender();
    const bool female = stats.get_female();

    switch (reqGender) {
        case 0:  // Male
            if (female) {
                return false;
            }

            break;
        case 1:  // Female
            if (!female) {
                return false;
            }

            break;
        case 2:  // Unisex
        default: break;
    }

    const std::string jobname = stats.get_jobname();

    if (jobname == "GM" || jobname == "SuperGM") {
        return true;
    }

    int16_t reqJOB = equipdata.get_reqstat(MapleStat::Id::JOB);

    // reqJob is a bit mask over the five branches - 1 warrior, 2 magician, 4 bowman, 8 thief,
    // 16 pirate - and 0 means every job. Aran counts as a warrior, same as the reference client.
    if (reqJOB != 0) {
        uint16_t branch = stats.get_stat(MapleStat::Id::JOB) / 100;
        int16_t bit = 0;

        if (branch == 1 || branch >= 20) {
            bit = 1;
        } else if (branch >= 2 && branch <= 5) {
            bit = static_cast<int16_t>(1 << (branch - 1));
        }

        if ((reqJOB & bit) == 0) {
            UI::get().emplace<UIOk>(
                "当前职业\\n无法装备该物品。",
                [](bool) {});
            return false;
        }
    }

    int16_t reqLevel = equipdata.get_reqstat(MapleStat::Id::LEVEL);
    int16_t reqDEX = equipdata.get_reqstat(MapleStat::Id::DEX);
    int16_t reqSTR = equipdata.get_reqstat(MapleStat::Id::STR);
    int16_t reqLUK = equipdata.get_reqstat(MapleStat::Id::LUK);
    int16_t reqINT = equipdata.get_reqstat(MapleStat::Id::INT);
    int16_t reqFAME = equipdata.get_reqstat(MapleStat::Id::FAME);

    int8_t i = 0;

    if (reqLevel > stats.get_stat(MapleStat::Id::LEVEL)) {
        i++;
    } else if (reqDEX > stats.get_total(EquipStat::Id::DEX)) {
        i++;
    } else if (reqSTR > stats.get_total(EquipStat::Id::STR)) {
        i++;
    } else if (reqLUK > stats.get_total(EquipStat::Id::LUK)) {
        i++;
    } else if (reqINT > stats.get_total(EquipStat::Id::INT)) {
        i++;
    } else if (reqFAME > stats.get_honor()) {
        i++;
    }

    if (i > 0) {
        UI::get().emplace<UIOk>(
            "能力值不足，或不符合\\n职业要求，无法装备。",
            [](bool) {});
        return false;
    }

    return true;
}

int16_t UIItemInventory::slot_by_position(Point<int16_t> cursorpos) const {
    int16_t xoff = cursorpos.x() - 11;
    int16_t yoff = cursorpos.y() - 51;

    if (xoff < 1 || xoff > COLUMNS_ * ICON_WIDTH_ - 1 || yoff < 1) {
        return 0;
    }

    int16_t slot = slot_range_.at(tab_).first + (xoff / ICON_WIDTH_)
                   + COLUMNS_ * (yoff / ICON_HEIGHT_);

    return is_visible(slot) ? slot : 0;
}

Point<int16_t> UIItemInventory::get_slotpos(int16_t slot) const {
    int16_t absslot = slot - slot_range_.at(tab_).first;

    return Point<int16_t>(10 + (absslot % COLUMNS_) * ICON_WIDTH_,
                          51 + (absslot / COLUMNS_) * ICON_HEIGHT_);
}

Point<int16_t> UIItemInventory::get_tabpos(InventoryType::Id tb) const {
    // Visual order is equip/use/etc/scroll/ore/setup/cash. Each tab button sits at the position
    // its sprite origin gives it (33px art, 36px pitch, first at x=9, top y=26), so the new-item
    // tab indicator and the head hit-test line up with the actual buttons.
    int8_t visual;

    switch (tb) {
        case InventoryType::Id::USE: visual = 1; break;
        case InventoryType::Id::ETC: visual = 2; break;
        case InventoryType::Id::SCROLL: visual = 3; break;
        case InventoryType::Id::ORE: visual = 4; break;
        case InventoryType::Id::SETUP: visual = 5; break;
        case InventoryType::Id::CASH: visual = 6; break;
        default: visual = 0; break;  // EQUIP
    }

    return Point<int16_t>(9 + visual * 36, 26);
}

uint16_t UIItemInventory::button_by_tab(InventoryType::Id tb) const {
    switch (tb) {
        case InventoryType::Id::EQUIP: return Buttons::BT_TAB_EQUIP;
        case InventoryType::Id::USE: return Buttons::BT_TAB_USE;
        case InventoryType::Id::SETUP: return Buttons::BT_TAB_SETUP;
        case InventoryType::Id::ETC: return Buttons::BT_TAB_ETC;
        case InventoryType::Id::SCROLL: return Buttons::BT_TAB_SCROLL;
        case InventoryType::Id::ORE: return Buttons::BT_TAB_ORE;
        default: return Buttons::BT_TAB_CASH;
    }
}

Icon *UIItemInventory::get_icon(int16_t slot) {
    auto iter = icons_.find(slot);

    if (iter != icons_.end()) {
        return iter->second.get();
    }
    return nullptr;
}

void UIItemInventory::ItemIcon::set_count(int16_t c) {
    count_ = c;
}

Icon::IconType UIItemInventory::ItemIcon::get_type() {
    return Icon::IconType::ITEM;
}

UIItemInventory::ItemIcon::ItemIcon(const UIItemInventory &parent,
                                    InventoryType::Id st,
                                    EquipSlot::Id eqs,
                                    int16_t s,
                                    int32_t iid,
                                    int16_t c,
                                    bool u,
                                    bool cash) :
    parent_(parent) {
    source_tab_ = st;
    eqsource_ = eqs;
    source_ = s;
    item_id_ = iid;
    count_ = c;
    untradable_ = u;
    cash_item_ = cash;
}

void UIItemInventory::ItemIcon::drop_on_stage() const {
    request_drop(source_tab_, source_, count_, untradable_, cash_item_, true);
}

void UIItemInventory::ItemIcon::drop_on_equips(EquipSlot::Id eqslot) const {
    switch (source_tab_) {
        case InventoryType::Id::EQUIP:
        case InventoryType::Id::CASH: {
            if (source_tab_ == InventoryType::Id::CASH
                && !InventoryType::is_equip_item(item_id_)) {
                break;
            }
            if (Inventory::is_pet_functional_item(item_id_)) {
                // Functional pet items stay in the bag; dropping on a pet slot toggles them on
                // or off instead of occupying the slot.
                if (eqslot >= EquipSlot::Id::PET_EQUIP1
                    && eqslot <= EquipSlot::Id::PET_EQUIP3
                    && parent_.can_wear_equip(source_)) {
                    fn_equip_item(source_, eqslot, source_tab_);
                }

                Sound(Sound::Name::DRAG_END).play();

                break;
            }
            const bool pet_slot =
                eqsource_ >= EquipSlot::Id::PET_EQUIP1
                && eqsource_ <= EquipSlot::Id::PET_EQUIP3;
            const bool same_slot = eqsource_ == eqslot;
            const bool free_pet_slot =
                pet_slot && eqslot >= EquipSlot::Id::PET_EQUIP1
                && eqslot <= EquipSlot::Id::PET_EQUIP3
                && !parent_.inventory_.get_item_id(InventoryType::Id::EQUIPPED,
                                                   eqslot);

            if (same_slot || free_pet_slot) {
                if (parent_.can_wear_equip(source_)) {
                    fn_equip_item(source_, eqslot, source_tab_);
                }
            }

            Sound(Sound::Name::DRAG_END).play();

            break;
        }
        case InventoryType::Id::USE: fn_scroll_equip(source_, eqslot); break;
        // Scrolls live in the dedicated SCROLL tab now; dragging one onto an equipment slot
        // applies it (the server reads the scroll from the SCROLL inventory).
        case InventoryType::Id::SCROLL: fn_scroll_equip(source_, eqslot); break;
    }
}

bool UIItemInventory::ItemIcon::drop_on_items(InventoryType::Id tab,
                                              EquipSlot::Id,
                                              int16_t slot,
                                              bool) const {
    if (tab != source_tab_ || slot == source_) {
        return true;
    }

    fn_move_item(tab, source_, slot, 1);

    return true;
}

std::optional<Keyboard::Mapping> UIItemInventory::ItemIcon::binding() const {
    // Only the tab that a use or setup item actually lives in can be bound; equipment has no
    // binding to make.
    if (source_tab_ != InventoryType::Id::USE
        && source_tab_ != InventoryType::Id::SETUP) {
        return std::nullopt;
    }

    return Keyboard::Mapping(KeyType::Id::ITEM, item_id_);
}
}  // namespace ms