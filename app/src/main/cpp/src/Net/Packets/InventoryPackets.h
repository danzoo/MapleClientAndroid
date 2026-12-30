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

#include "../../Audio/Audio.h"
#include "../../Character/Inventory/Inventory.h"
#include "../OutPacket.h"

namespace ms {
// Packet which requests that the inventory is sorted
// Opcode: GATHER_ITEMS(69)
class GatherItemsPacket : public OutPacket {
public:
    GatherItemsPacket(InventoryType::Id type) :
        OutPacket(OutPacket::Opcode::GATHER_ITEMS) {
        write_time();
        write_byte(type);
    }
};

// Packet which requests that the inventory is sorted
// Opcode: SORT_ITEMS(70)
class SortItemsPacket : public OutPacket {
public:
    SortItemsPacket(InventoryType::Id type) :
        OutPacket(OutPacket::Opcode::SORT_ITEMS) {
        write_time();
        write_byte(type);
    }
};

// Packet which requests that an item is moved
// Opcode: MOVE_ITEM(71)
class MoveItemPacket : public OutPacket {
public:
    MoveItemPacket(InventoryType::Id type,
                   int16_t slot,
                   int16_t action,
                   int16_t qty) :
        OutPacket(OutPacket::Opcode::MOVE_ITEM) {
        write_time();
        write_byte(type);
        write_short(slot);
        write_short(action);
        write_short(qty);
    }
};

// Packet which requests that an item is equipped
// Opcode: MOVE_ITEM(71)
class EquipItemPacket : public MoveItemPacket {
public:
    EquipItemPacket(int16_t src,
                    EquipSlot::Id dest,
                    InventoryType::Id tab = InventoryType::Id::EQUIP) :
        MoveItemPacket(tab, src, -dest, 1) {}
};

// Packet which requests that an item is unequipped
// Opcode: MOVE_ITEM(71)
class UnequipItemPacket : public MoveItemPacket {
public:
    UnequipItemPacket(int16_t src, int16_t dest) :
        MoveItemPacket(InventoryType::Id::EQUIPPED, -src, dest, 1) {}
};

// A packet which requests that an 'USE' item is used
// Opcode: USE_ITEM(72)
class UseItemPacket : public OutPacket {
public:
    UseItemPacket(int16_t slot, int32_t itemid) :
        OutPacket(OutPacket::Opcode::USE_ITEM) {
        Sound(itemid).play();

        write_time();
        write_short(slot);
        write_int(itemid);
    }
};

// Packet which requests using a cash item. The server reads the position and item id directly
// without a timestamp.
// Opcode: USE_CASH_ITEM(79)
class UseCashItemPacket : public OutPacket {
public:
    UseCashItemPacket(int16_t position, int32_t itemid) :
        OutPacket(OutPacket::Opcode::USE_CASH_ITEM) {
        write_short(position);
        write_int(itemid);
    }
};

// Packet which requests renaming a pet with a cash name tag.
// Opcode: USE_CASH_ITEM(79)
class PetNameChangePacket : public UseCashItemPacket {
public:
    PetNameChangePacket(int16_t position, int32_t itemid, const std::string &name) :
        UseCashItemPacket(position, itemid) {
        write_string(name);
    }
};

// A packet which requests to sit on a chair item. The server reads only the item id.
// Opcode: USE_CHAIR(43)
class UseChairPacket : public OutPacket {
public:
    explicit UseChairPacket(int32_t itemid) :
        OutPacket(OutPacket::Opcode::USE_CHAIR) {
        write_int(itemid);
    }
};

// Requests standing up from an item or map chair. The server reads only the chair id.
// Opcode: CANCEL_CHAIR(42)
class CancelChairPacket : public OutPacket {
public:
    CancelChairPacket() : OutPacket(OutPacket::Opcode::CANCEL_CHAIR) {
        write_short(-1);
    }
};

// Requests using a scroll on an equip
// Opcode: SCROLL_EQUIP(86)
class ScrollEquipPacket : public OutPacket {
public:
    enum Flag : uint8_t { NONE = 0x00, UNKNOWN = 0x01, WHITESCROLL = 0x02 };

    ScrollEquipPacket(int16_t source, EquipSlot::Id target, uint8_t flags) :
        OutPacket(OutPacket::Opcode::SCROLL_EQUIP) {
        write_time();
        write_short(source);
        write_short(-target);
        write_short(flags);
    }

    ScrollEquipPacket(int16_t source, EquipSlot::Id target) :
        ScrollEquipPacket(source, target, 0) {}
};

// Packet which requests that mesos are dropped
// Opcode: DROP_MESOS(94)
class DropMesosPacket : public OutPacket {
public:
    DropMesosPacket(int32_t amount) : OutPacket(OutPacket::Opcode::DROP_MESOS) {
        // No sound here. The clatter belongs to the drop actually appearing in the world, which
        // the server confirms with a DROP_LOOT packet: DropLootHandler marks that spawn as
        // sounding and MapDrops plays it once (with a cooldown for loot bursts). Playing it here
        // too made every throw clatter twice - once on the tap and again on the echo - and even
        // sounded when the server rejected the amount. Item drops through MoveItemPacket never
        // played a local sound either; mesos now follow the same rule.
        write_int(0);
        write_int(amount);
    }
};
}  // namespace ms