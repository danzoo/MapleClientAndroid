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
#include "InventoryHandlers.h"

#include "../Character/Inventory/Inventory.h"
#include "../Character/QuestMarkers.h"
#include "../Gameplay/Stage.h"
#include "../IO/Messages.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIEquipInventory.h"
#include "../IO/UITypes/UIGamepadConfig.h"
#include "../IO/UITypes/UIItemInventory.h"
#include "../IO/UITypes/UIKeyConfig.h"
#include "../IO/UITypes/UIShop.h"
#include "Helpers/ItemParser.h"

namespace ms {
namespace {
    // Both binding windows can carry an item, so a change to the inventory has to reach whichever
    // of them the player has open.
    void update_binding_counts(InventoryType::Id type,
                               int16_t pos,
                               int16_t change) {
        if (auto keyconfig = UI::get().get_element<UIKeyConfig>()) {
            keyconfig->get().update_item_count(type, pos, change);
        }

        if (auto gamepad = UI::get().get_element<UIGamepadConfig>()) {
            gamepad->get().update_item_count(type, pos, change);
        }
    }
}  // namespace

void GatherResultHandler::handle(InPacket &) const {
    if (auto iteminventory = UI::get().get_element<UIItemInventory>()) {
        iteminventory->get().set_sort(true);
    }
}

void SortResultHandler::handle(InPacket &) const {
    if (auto iteminventory = UI::get().get_element<UIItemInventory>()) {
        iteminventory->get().set_sort(false);
        iteminventory->get().clear_new();
    }
}

void ModifyInventoryHandler::handle(InPacket &recv) const {
    recv.read_bool();  // 'updatetick'

    Player &player = Stage::get().get_player();
    Inventory &inventory = player.get_inventory();
    const Weapon::Type weapon_type = player.get_weapontype();
    const uint16_t level = player.get_stats().get_stat(MapleStat::Id::LEVEL);
    const int16_t bullet_slot_before = inventory.get_bulletslot();
    const int32_t bullet_id_before = inventory.get_bulletid();
    bool equipment_changed = false;
    bool use_changed = false;

    struct Mod {
        int8_t mode;
        InventoryType::Id type;
        int16_t pos;
        int16_t arg;
    };

    std::vector<Mod> mods;

    int8_t size = recv.read_byte();

    for (int i = 0; i < size; i++) {
        Mod mod;
        mod.mode = recv.read_byte();
        mod.type = InventoryType::by_value(recv.read_byte());
        mod.pos = recv.read_short();

        equipment_changed = equipment_changed
            || mod.type == InventoryType::Id::EQUIPPED || mod.pos < 0;
        use_changed = use_changed || mod.type == InventoryType::Id::USE;
        mod.arg = 0;

        switch (mod.mode) {
            case Inventory::Modification::ADD:
                ItemParser::parse_item(recv, mod.type, mod.pos, inventory);

                update_binding_counts(mod.type,
                                      mod.pos,
                                      inventory.get_item_count(mod.type, mod.pos));

                break;
            case Inventory::Modification::CHANGE_COUNT: {
                mod.arg = recv.read_short();

                int16_t count_before =
                    inventory.get_item_count(mod.type, mod.pos);
                int16_t count_now = mod.arg;

                inventory.modify(mod.type,
                                 mod.pos,
                                 mod.mode,
                                 mod.arg,
                                 Inventory::Movement::MOVE_NONE);

                update_binding_counts(mod.type, mod.pos, count_now - count_before);

                if (count_before < count_now) {
                    mod.mode = Inventory::Modification::ADD_COUNT;
                }
            } break;
            case Inventory::Modification::SWAP:
                mod.arg = recv.read_short();
                break;
            case Inventory::Modification::REMOVE:
                update_binding_counts(mod.type,
                                      mod.pos,
                                      -1 * inventory.get_item_count(mod.type, mod.pos));

                inventory.modify(mod.type,
                                 mod.pos,
                                 mod.mode,
                                 mod.arg,
                                 Inventory::Movement::MOVE_INTERNAL);
                break;
        }

        mods.push_back(mod);
    }

    Inventory::Movement move =
        (recv.length() > 0) ? Inventory::movementbyvalue(recv.read_byte())
                            : Inventory::Movement::MOVE_INTERNAL;

    for (const Mod &mod : mods) {
        if (mod.mode == Inventory::Modification::SWAP) {
            equipment_changed = equipment_changed
                || move == Inventory::Movement::MOVE_EQUIP
                || move == Inventory::Movement::MOVE_UNEQUIP;
            inventory.modify(mod.type, mod.pos, mod.mode, mod.arg, move);
        }

        if (auto shop = UI::get().get_element<UIShop>()) {
            shop->get().modify(mod.type);
        }

        auto eqinvent = UI::get().get_element<UIEquipInventory>();
        auto itinvent = UI::get().get_element<UIItemInventory>();

        switch (move) {
            case Inventory::Movement::MOVE_INTERNAL:
                switch (mod.type) {
                    case InventoryType::Id::EQUIPPED:
                        if (eqinvent) {
                            eqinvent->get().modify(mod.pos, mod.mode, mod.arg);
                        }

                        Stage::get().get_player().change_equip(-mod.pos);
                        Stage::get().get_player().change_equip(-mod.arg);
                        break;
                    case InventoryType::Id::EQUIP:
                    case InventoryType::Id::USE:
                    case InventoryType::Id::SETUP:
                    case InventoryType::Id::ETC:
                    case InventoryType::Id::CASH:
                    case InventoryType::Id::SCROLL:
                    case InventoryType::Id::ORE:
                        if (itinvent) {
                            itinvent->get().modify(mod.type,
                                                   mod.pos,
                                                   mod.mode,
                                                   mod.arg);
                        }

                        break;
                }

                break;
            case Inventory::Movement::MOVE_EQUIP:
            case Inventory::Movement::MOVE_UNEQUIP:
                if (mod.pos < 0) {
                    if (eqinvent) {
                        eqinvent->get().modify(-mod.pos, 3, 0);
                    }

                    if (itinvent) {
                        itinvent->get().modify(InventoryType::Id::EQUIP,
                                               mod.arg,
                                               mod.mode,
                                               0);
                    }

                    Stage::get().get_player().change_equip(-mod.pos);
                } else if (mod.arg < 0) {
                    if (eqinvent) {
                        eqinvent->get().modify(-mod.arg, 0, 0);
                    }

                    if (itinvent) {
                        itinvent->get().modify(InventoryType::Id::EQUIP,
                                               mod.pos,
                                               Inventory::Modification::REMOVE,
                                               0);
                    }

                    Stage::get().get_player().change_equip(-mod.arg);
                }

                break;
        }
    }

    bool projectile_changed = false;
    if (use_changed && !equipment_changed) {
        const int16_t bullet_slot_after = inventory.find_bulletslot(weapon_type, level);
        const int32_t bullet_id_after = inventory.get_item_id(
            InventoryType::Id::USE, bullet_slot_after);
        projectile_changed = bullet_slot_after != bullet_slot_before
            || bullet_id_after != bullet_id_before;
    }

    if (equipment_changed || projectile_changed) {
        player.recalc_stats(true);
    }
    QuestMarkers::invalidate();
    UI::get().enable();
}
}  // namespace ms