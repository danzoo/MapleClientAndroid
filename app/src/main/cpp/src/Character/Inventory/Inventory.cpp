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
#include "Inventory.h"

#include <iostream>

#include "../../Data/BulletData.h"
#include "../../Data/EquipData.h"

namespace ms {
Inventory::Inventory() :
    running_uid_(0),
    meso_(0),
    bullet_slot_(0),
    selected_bullet_slot_(0),
    selected_bullet_id_(0) {
    slot_maxima_[InventoryType::Id::EQUIPPED] = EquipSlot::Id::LENGTH;
}

void Inventory::clear_items() {
    inventories_.clear();
    items_.clear();
    equips_.clear();
    pets_.clear();
    total_stats_.clear();
    bullet_slot_ = 0;
    selected_bullet_slot_ = 0;
    selected_bullet_id_ = 0;
    change_revision_++;
}

void Inventory::recalc_stats(Weapon::Type type, uint16_t level) {
    total_stats_.clear();

    for (auto &iter : inventories_[InventoryType::Id::EQUIPPED]) {
        auto equip_iter = equips_.find(iter.second.unique_id);

        if (equip_iter != equips_.end()) {
            const Equip &equip = equip_iter->second;

            for (auto stat_iter : total_stats_) {
                stat_iter.second += equip.get_stat(stat_iter.first);
            }
        }
    }

    bullet_slot_ = find_bulletslot(type, level);

    if (int32_t bulletid = get_bulletid()) {
        total_stats_[EquipStat::Id::WATK] +=
            BulletData::get(bulletid).get_watk();
    }
}

bool Inventory::is_selectable_projectile(int32_t item_id) {
    const int32_t group = item_id / 1000;
    const int32_t category = item_id / 10000;

    return group == 2060 || group == 2061 || category == 207 || category == 233;
}

bool Inventory::projectile_matches_weapon(int32_t item_id, Weapon::Type weapontype) {
    const int32_t category = item_id / 10000;

    if (category == 207) {
        return weapontype == Weapon::Type::CLAW;
    }

    if (category == 233) {
        return weapontype == Weapon::Type::GUN;
    }

    const int32_t group = item_id / 1000;

    if (group == 2060) {
        return weapontype == Weapon::Type::BOW;
    }

    if (group == 2061) {
        return weapontype == Weapon::Type::CROSSBOW;
    }

    return false;
}

bool Inventory::projectile_usable_at_level(int32_t item_id, uint16_t level) {
    return ItemData::get(item_id).get_reqlevel() <= level;
}

int16_t Inventory::find_bulletslot(Weapon::Type type, uint16_t level) const {
    if (type != Weapon::Type::BOW && type != Weapon::Type::CROSSBOW
        && type != Weapon::Type::CLAW && type != Weapon::Type::GUN) {
        return 0;
    }

    auto matches_type = [&](int32_t item_id) {
        switch (type) {
            case Weapon::Type::BOW: return item_id / 1000 == 2060;
            case Weapon::Type::CROSSBOW: return item_id / 1000 == 2061;
            case Weapon::Type::CLAW: return item_id / 10000 == 207;
            case Weapon::Type::GUN: return item_id / 10000 == 233;
            default: return false;
        }
    };

    auto eligible = [&](const Slot &slot) {
        if (!slot.count || !matches_type(slot.item_id)) {
            return false;
        }

        // Skip any projectile whose reqLevel the character has not reached: the server drops
        // throwing stars that fail this gate and applies no damage, and the tooltip hides 使用 on
        // every under-leveled star, arrow or bullet.
        return projectile_usable_at_level(slot.item_id, level);
    };

    if (selected_bullet_id_) {
        auto iter = inventories_[InventoryType::Id::USE].find(selected_bullet_slot_);
        if (iter != inventories_[InventoryType::Id::USE].end()
            && iter->second.item_id == selected_bullet_id_
            && eligible(iter->second)) {
            return iter->first;
        }

        // Sorting or dragging can move the chosen stack; follow the item id to its new slot.
        for (const auto &iter : inventories_[InventoryType::Id::USE]) {
            if (iter.second.item_id == selected_bullet_id_
                && eligible(iter.second)) {
                return iter.first;
            }
        }
    }

    for (const auto &iter : inventories_[InventoryType::Id::USE]) {
        if (eligible(iter.second)) {
            return iter.first;
        }
    }

    return 0;
}

void Inventory::select_bulletslot(int16_t slot, int32_t item_id) {
    selected_bullet_slot_ = slot;
    selected_bullet_id_ = item_id;
}

void Inventory::set_meso(int64_t m) {
    meso_ = m;
}

void Inventory::set_slotmax(InventoryType::Id type, uint64_t slotmax) {
    slot_maxima_[type] = slotmax;
}

void Inventory::add_item(InventoryType::Id invtype,
                         int16_t slot,
                         int32_t item_id,
                         bool cash,
                         int64_t expire,
                         uint16_t count,
                         const std::string &owner,
                         int16_t flags) {
    items_.emplace(
        std::piecewise_construct,
        std::forward_as_tuple(add_slot(invtype, slot, item_id, count, cash)),
        std::forward_as_tuple(item_id, expire, owner, flags));
}

void Inventory::add_pet(InventoryType::Id invtype,
                        int16_t slot,
                        int32_t item_id,
                        bool cash,
                        int64_t expire,
                        const std::string &name,
                        int8_t level,
                        int16_t closeness,
                        int8_t fullness,
                        int64_t unique_id,
                        int64_t acquired_at,
                        int8_t acquire_source) {
    pets_.emplace(
        std::piecewise_construct,
        std::forward_as_tuple(add_slot(invtype, slot, item_id, 1, cash)),
        std::forward_as_tuple(item_id,
                              expire,
                              name,
                              level,
                              closeness,
                              fullness,
                              unique_id,
                              acquired_at,
                              acquire_source));
}

void Inventory::add_equip(InventoryType::Id invtype,
                          int16_t slot,
                          int32_t item_id,
                          bool cash,
                          int64_t expire,
                          uint8_t slots,
                          uint8_t level,
                          const EnumMap<EquipStat::Id, uint16_t> &stats,
                          const std::string &owner,
                          int16_t flag,
                          uint8_t ilevel,
                          uint16_t iexp,
                          int32_t vicious,
                          const EnumMap<EquipStat::Id, int16_t> &scroll_stats,
                          const std::vector<Equip::Affix> &affixes) {
    equips_.emplace(
        std::piecewise_construct,
        std::forward_as_tuple(add_slot(invtype, slot, item_id, 1, cash)),
        std::forward_as_tuple(item_id,
                              expire,
                              owner,
                              flag,
                              slots,
                              level,
                              stats,
                              ilevel,
                              iexp,
                              vicious,
                              scroll_stats,
                              affixes));
}

void Inventory::remove(InventoryType::Id type, int16_t slot) {
    auto iter = inventories_[type].find(slot);

    if (iter == inventories_[type].end()) {
        return;
    }

    int32_t unique_id = iter->second.unique_id;
    inventories_[type].erase(iter);
    items_.erase(unique_id);
    equips_.erase(unique_id);
    pets_.erase(unique_id);
    change_revision_++;
}

void Inventory::swap(InventoryType::Id firsttype,
                     int16_t firstslot,
                     InventoryType::Id secondtype,
                     int16_t secondslot) {
    Slot first = std::move(inventories_[firsttype][firstslot]);
    inventories_[firsttype][firstslot] =
        std::move(inventories_[secondtype][secondslot]);
    inventories_[secondtype][secondslot] = std::move(first);

    if (!inventories_[firsttype][firstslot].item_id) {
        remove(firsttype, firstslot);
    }

    if (!inventories_[secondtype][secondslot].item_id) {
        remove(secondtype, secondslot);
    }
}

int32_t Inventory::add_slot(InventoryType::Id type,
                            int16_t slot,
                            int32_t item_id,
                            int16_t count,
                            bool cash) {
    running_uid_++;
    inventories_[type][slot] = { running_uid_, item_id, count, cash };
    change_revision_++;

    return running_uid_;
}

void Inventory::change_count(InventoryType::Id type,
                             int16_t slot,
                             int16_t count) {
    auto iter = inventories_[type].find(slot);

    if (iter != inventories_[type].end()) {
        iter->second.count = count;
        change_revision_++;
    }
}

void Inventory::modify(InventoryType::Id type,
                       int16_t slot,
                       int8_t mode,
                       int16_t arg,
                       Movement move) {
    const InventoryType::Id home = type;

    if (slot < 0) {
        slot = -slot;
        type = InventoryType::Id::EQUIPPED;
    }

    arg = (arg < 0) ? -arg : arg;

    switch (mode) {
        case Modification::CHANGE_COUNT: change_count(type, slot, arg); break;
        case Modification::UPDATE_FLAG: set_equip_flags(type, slot, arg); break;
        case Modification::SWAP:
            switch (move) {
                case Movement::MOVE_INTERNAL:
                    swap(type, slot, type, arg);
                    break;
                case Movement::MOVE_UNEQUIP:
                    swap(InventoryType::Id::EQUIPPED, slot, home, arg);
                    break;
                case Movement::MOVE_EQUIP:
                    swap(type, slot, InventoryType::Id::EQUIPPED, arg);
                    break;
                default: break;
            }

            break;
        case Modification::REMOVE: remove(type, slot); break;
    }
}

uint64_t Inventory::get_slotmax(InventoryType::Id type) const {
    return slot_maxima_[type];
}

uint16_t Inventory::get_stat(EquipStat::Id type) const {
    return total_stats_[type];
}

int64_t Inventory::get_meso() const {
    return meso_;
}

bool Inventory::has_projectile() const {
    return bullet_slot_ > 0;
}

bool Inventory::has_equipped(EquipSlot::Id slot) const {
    return inventories_[InventoryType::Id::EQUIPPED].count(slot) > 0;
}

bool Inventory::is_pet_functional_item(int32_t item_id) {
    return item_id / 10000 == 181;
}

bool Inventory::is_pet_functional_active(int32_t item_id) const {
    if (!is_pet_functional_item(item_id)) {
        return false;
    }

    for (auto type : { InventoryType::Id::CASH, InventoryType::Id::EQUIP,
                       InventoryType::Id::EQUIPPED }) {
        for (const auto &entry : inventories_[type]) {
            if (entry.second.item_id != item_id) {
                continue;
            }

            auto equip_iter = equips_.find(entry.second.unique_id);

            if (equip_iter != equips_.end()
                && (equip_iter->second.get_flags() & Equip::FLAG_PET_ACTIVE)) {
                return true;
            }
        }
    }

    return false;
}

void Inventory::set_equip_flags(InventoryType::Id type,
                                int16_t slot,
                                int16_t flags) {
    auto slot_iter = inventories_[type].find(slot);

    if (slot_iter == inventories_[type].end()) {
        return;
    }

    auto equip_iter = equips_.find(slot_iter->second.unique_id);

    if (equip_iter == equips_.end()) {
        return;
    }

    equip_iter->second.set_flags(flags);
    change_revision_++;
}

int16_t Inventory::get_bulletslot() const {
    return bullet_slot_;
}

uint16_t Inventory::get_bulletcount() const {
    return get_item_count(InventoryType::Id::USE, bullet_slot_);
}

int32_t Inventory::get_bulletid() const {
    return get_item_id(InventoryType::Id::USE, bullet_slot_);
}

EquipSlot::Id Inventory::find_equipslot(int32_t itemid) const {
    const EquipData &cloth = EquipData::get(itemid);

    if (!cloth.is_valid()) {
        return EquipSlot::Id::NONE;
    }

    EquipSlot::Id eqslot = cloth.get_eqslot();

    if (eqslot == EquipSlot::Id::RING1) {
        if (!has_equipped(EquipSlot::Id::RING2)) {
            return EquipSlot::Id::RING2;
        }

        if (!has_equipped(EquipSlot::Id::RING3)) {
            return EquipSlot::Id::RING3;
        }

        if (!has_equipped(EquipSlot::Id::RING4)) {
            return EquipSlot::Id::RING4;
        }

        return EquipSlot::Id::RING1;
    }

    if (eqslot == EquipSlot::Id::PET_EQUIP1) {
        if (is_pet_functional_item(itemid)) {
            return EquipSlot::Id::PET_EQUIP1;
        }

        if (!has_equipped(EquipSlot::Id::PET_EQUIP1)) {
            return EquipSlot::Id::PET_EQUIP1;
        }

        if (!has_equipped(EquipSlot::Id::PET_EQUIP2)) {
            return EquipSlot::Id::PET_EQUIP2;
        }

        if (!has_equipped(EquipSlot::Id::PET_EQUIP3)) {
            return EquipSlot::Id::PET_EQUIP3;
        }

        return EquipSlot::Id::PET_EQUIP1;
    }

    return eqslot;
}

int16_t Inventory::find_free_slot(InventoryType::Id type) const {
    int16_t counter = 1;

    for (const auto &iter : inventories_[type]) {
        if (iter.first != counter) {
            return counter;
        }

        counter++;
    }

    return static_cast<uint64_t>(counter) <= slot_maxima_[type] ? counter : 0;
}

int16_t Inventory::find_item(InventoryType::Id type, int32_t itemid) const {
    for (const auto &iter : inventories_[type]) {
        if (iter.second.item_id == itemid) {
            return iter.first;
        }
    }

    return 0;
}

int16_t Inventory::get_item_count(InventoryType::Id type, int16_t slot) const {
    auto iter = inventories_[type].find(slot);

    if (iter != inventories_[type].end()) {
        return iter->second.count;
    }

    return 0;
}

int16_t Inventory::get_total_item_count(int32_t itemid) const {
    InventoryType::Id type = InventoryType::by_item_id(itemid);

    int16_t total_count = 0;

    for (const auto &iter : inventories_[type]) {
        if (iter.second.item_id == itemid) {
            total_count += iter.second.count;
        }
    }

    return total_count;
}

int32_t Inventory::get_item_id(InventoryType::Id type, int16_t slot) const {
    auto iter = inventories_[type].find(slot);

    if (iter != inventories_[type].end()) {
        return iter->second.item_id;
    }

    return 0;
}

std::optional<std::reference_wrapper<const Equip>> Inventory::get_equip(
    InventoryType::Id type,
    int16_t slot) const {
    if (type != InventoryType::Id::EQUIPPED
        && type != InventoryType::Id::EQUIP
        && type != InventoryType::Id::CASH) {
        return {};
    }

    auto slot_iter = inventories_[type].find(slot);

    if (slot_iter == inventories_[type].end()) {
        return {};
    }

    auto equip_iter = equips_.find(slot_iter->second.unique_id);

    if (equip_iter == equips_.end()) {
        return {};
    }

    return equip_iter->second;
}

std::optional<std::reference_wrapper<const Pet>> Inventory::get_pet(
    InventoryType::Id type,
    int16_t slot) const {
    if (type != InventoryType::Id::CASH) {
        return {};
    }

    auto slot_iter = inventories_[type].find(slot);

    if (slot_iter == inventories_[type].end()) {
        return {};
    }

    auto pet_iter = pets_.find(slot_iter->second.unique_id);

    if (pet_iter == pets_.end()) {
        return {};
    }

    return pet_iter->second;
}

std::optional<std::reference_wrapper<Pet>> Inventory::get_pet(
    InventoryType::Id type,
    int16_t slot) {
    if (type != InventoryType::Id::CASH) {
        return {};
    }

    auto slot_iter = inventories_[type].find(slot);

    if (slot_iter == inventories_[type].end()) {
        return {};
    }

    auto pet_iter = pets_.find(slot_iter->second.unique_id);

    if (pet_iter == pets_.end()) {
        return {};
    }

    return pet_iter->second;
}

std::optional<std::reference_wrapper<const Pet>> Inventory::get_pet_by_uniqueid(
    int64_t unique_id) const {
    for (const auto &iter : pets_) {
        if (iter.second.get_unique_id() == unique_id) {
            return iter.second;
        }
    }

    return {};
}

Inventory::Movement Inventory::movementbyvalue(int8_t value) {
    if (value >= Inventory::Movement::MOVE_INTERNAL
        && value <= Inventory::Movement::MOVE_EQUIP) {
        return static_cast<Movement>(value);
    }

    std::cout << "Unknown Inventory::Movement value: [" << value << "]"
              << std::endl;

    return Inventory::Movement::MOVE_NONE;
}
}  // namespace ms