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

#include <cstdint>
#include <map>
#include <optional>
#include <unordered_map>

#include "../Look/EquipSlot.h"
#include "Equip.h"
#include "InventoryType.h"
#include "Item.h"
#include "Pet.h"
#include "Weapon.h"

namespace ms {
// The player's inventory
class Inventory {
public:
    enum Movement : int8_t {
        MOVE_NONE = -1,
        MOVE_INTERNAL = 0,
        MOVE_UNEQUIP = 1,
        MOVE_EQUIP = 2
    };

    enum Modification : int8_t { ADD, CHANGE_COUNT, SWAP, REMOVE, UPDATE_FLAG, ADD_COUNT };

    // Pet functional items (181xxxx: magnet, pickup bag, auto pot packs, ...) stay in the bag while
    // active and apply to every pet; only appearance pet equips wear in the pet slots.
    static bool is_pet_functional_item(int32_t item_id);

    // Whether the bag holds an active pet functional item of this id.
    bool is_pet_functional_active(int32_t item_id) const;

    // Return the move type by value
    static Movement movementbyvalue(int8_t value);

    Inventory();

    // Clear contents and derived caches before a full snapshot, retaining slot limits and UID sequence.
    void clear_items();

    // Recalculate sums of equip stats
    void recalc_stats(Weapon::Type weapontype, uint16_t level);

    // Return the projectile slot selected for the specified weapon. level gates throwing stars the
    // character cannot yet use, mirroring what the server will accept.
    int16_t find_bulletslot(Weapon::Type weapontype, uint16_t level) const;

    // Return whether the item id is a projectile the player can pick as current ammo.
    static bool is_selectable_projectile(int32_t item_id);

    // Return whether the projectile belongs to the given weapon (star for claw, arrow for bow).
    static bool projectile_matches_weapon(int32_t item_id, Weapon::Type weapontype);

    // Return whether the character level meets the projectile's required level.
    static bool projectile_usable_at_level(int32_t item_id, uint16_t level);

    // Mark the given USE stack as the projectile to prefer; recalc_stats re-validates it.
    void select_bulletslot(int16_t slot, int32_t item_id);

    // Set the meso amount.
    void set_meso(int64_t meso);

    // Set the number of slots for a given inventory.
    void set_slotmax(InventoryType::Id type, uint64_t value);

    // Modify the inventory with info from a packet
    void modify(InventoryType::Id type,
                int16_t pos,
                int8_t mode,
                int16_t arg,
                Movement movement);

    // Add a general item.
    void add_item(InventoryType::Id type,
                  int16_t slot,
                  int32_t itemid,
                  bool cash,
                  int64_t expire,
                  uint16_t count,
                  const std::string &owner,
                  int16_t flag);

    // Add a pet item.
    void add_pet(InventoryType::Id type,
                 int16_t slot,
                 int32_t itemid,
                 bool cash,
                 int64_t expire,
                 const std::string &name,
                 int8_t level,
                 int16_t closeness,
                 int8_t fullness,
                 int64_t unique_id,
                 int64_t acquired_at,
                 int8_t acquire_source);

    // Add an equip item.
    void add_equip(InventoryType::Id type,
                   int16_t slot,
                   int32_t itemid,
                   bool cash,
                   int64_t expire,
                   uint8_t slots,
                   uint8_t level,
                   const EnumMap<EquipStat::Id, uint16_t> &stats,
                   const std::string &owner,
                   int16_t flag,
                   uint8_t itemlevel,
                   uint16_t itemexp,
                   int32_t vicious,
                   const EnumMap<EquipStat::Id, int16_t> &scroll_stats,
                   const std::vector<Equip::Affix> &affixes);

    // Check if the use inventory contains at least one projectile
    bool has_projectile() const;

    // Return if an equip is equipped in the specfied slot.
    bool has_equipped(EquipSlot::Id slot) const;

    // Return the currently active projectile slot.
    int16_t get_bulletslot() const;

    // Return the count of the currently active projectile.
    uint16_t get_bulletcount() const;

    // Return the itemid of the currently active projectile.
    int32_t get_bulletid() const;

    // Return the number of slots for the specified inventory.
    uint64_t get_slotmax(InventoryType::Id type) const;

    // Return a total stat.
    uint16_t get_stat(EquipStat::Id type) const;

    // Return the amount of meso.
    int64_t get_meso() const;

    // Find a free slot for the specified equip.
    EquipSlot::Id find_equipslot(int32_t itemid) const;

    // Find a free slot in the specified inventory.
    int16_t find_free_slot(InventoryType::Id type) const;

    // Return the first slot which contains the specified item.
    int16_t find_item(InventoryType::Id type, int32_t itemid) const;

    // Return the count of an item. Returns 0 if the slot is empty.
    int16_t get_item_count(InventoryType::Id type, int16_t slot) const;

    // Return the total count of an item. Returns 0 if no instances of item
    // found.
    int16_t get_total_item_count(int32_t itemid) const;

    // Return the id of an item. Returns 0 if the slot is empty.
    int32_t get_item_id(InventoryType::Id type, int16_t slot) const;

    // Bumps whenever an item slot is added, removed or its count changes.
    int32_t change_revision() const { return change_revision_; }

    // Return a pointer to an equip
    std::optional<std::reference_wrapper<const Equip>> get_equip(
        InventoryType::Id type,
        int16_t slot) const;

    // Return a pointer to a pet stored in a CASH slot.
    std::optional<std::reference_wrapper<const Pet>> get_pet(
        InventoryType::Id type,
        int16_t slot) const;
    std::optional<std::reference_wrapper<Pet>> get_pet(InventoryType::Id type,
                                                      int16_t slot);

    // Return the pet with the given server pet id.
    std::optional<std::reference_wrapper<const Pet>> get_pet_by_uniqueid(
        int64_t unique_id) const;

private:
    // Add an inventory slot and return the unique_id
    int32_t add_slot(InventoryType::Id type,
                     int16_t slot,
                     int32_t item_id,
                     int16_t count,
                     bool cash);

    // Change the quantity of an item.
    void change_count(InventoryType::Id type, int16_t slot, int16_t count);

    // Swap two items.
    void swap(InventoryType::Id firsttype,
              int16_t firstslot,
              InventoryType::Id secondtype,
              int16_t secondslot);

    // Remove an item.
    void remove(InventoryType::Id type, int16_t slot);

    // Replace the server flags of an equipped item in place.
    void set_equip_flags(InventoryType::Id type, int16_t slot, int16_t flags);

    struct Slot {
        int32_t unique_id;
        int32_t item_id;
        int16_t count;
        bool cash;
    };

    EnumMap<InventoryType::Id, std::map<int16_t, Slot>> inventories_;
    std::unordered_map<int32_t, Item> items_;
    std::unordered_map<int32_t, Equip> equips_;
    std::unordered_map<int32_t, Pet> pets_;
    int32_t running_uid_;
    int32_t change_revision_ = 0;

    EnumMap<EquipStat::Id, uint16_t> total_stats_;
    EnumMap<InventoryType::Id, uint64_t> slot_maxima_;
    int64_t meso_;
    int16_t bullet_slot_;
    int16_t selected_bullet_slot_;
    int32_t selected_bullet_id_;
};
}  // namespace ms