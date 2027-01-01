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

#include <vector>

#include "MovementPacket.h"

namespace ms {
// Opcode: CHANGE_MAP(38)
class ChangeMapPacket : public OutPacket {
public:
    // Request the server to warp the player to a different map
    ChangeMapPacket(bool died,
                    int32_t targetid,
                    const std::string &targetp,
                    bool usewheel) :
        OutPacket(OutPacket::Opcode::CHANGE_MAP) {
        write_byte(died);
        write_int(targetid);
        write_string(targetp);
        skip(1);
        write_short(usewheel ? 1 : 0);
    }

    // Request the server to exit the cash shop
    ChangeMapPacket() : OutPacket(OutPacket::Opcode::CHANGE_MAP) {}
};

// Opcode: CHANGE_CHANNEL(39)
class ChangeChannelPacket : public OutPacket {
public:
    ChangeChannelPacket(uint8_t ch) :
        OutPacket(OutPacket::Opcode::CHANGE_CHANNEL) {
        write_byte(ch);
        write_int(0);
    }
};

// Opcode: MOVE_PLAYER(41)
class MovePlayerPacket : public MovementPacket {
public:
    // Updates the player's position with the server
    MovePlayerPacket(const Movement &movement) :
        MovementPacket(OutPacket::Opcode::MOVE_PLAYER) {
        skip(9);
        write_byte(1);
        write_movement(movement);
    }
};

// Opcode: FACE_EXPRESSION(51)
class FaceExpressionPacket : public OutPacket {
public:
    explicit FaceExpressionPacket(int32_t expression) :
        OutPacket(OutPacket::Opcode::FACE_EXPRESSION) {
        write_int(expression);
    }
};

// Opcode: MOVE_PET(167)
class MovePetPacket : public MovementPacket {
public:
    MovePetPacket(int32_t petid, const Movement &movement) :
        MovementPacket(OutPacket::Opcode::MOVE_PET) {
        write_int(petid);
        skip(8);
        write_byte(1);
        write_movement(movement);
    }
};

// Opcode: PET_LOOT(170)
class PetLootPacket : public OutPacket {
public:
    PetLootPacket(int32_t petid, int32_t oid, Point<int16_t> position) :
        OutPacket(OutPacket::Opcode::PET_LOOT) {
        write_int(petid);
        skip(4);  // High half of the pet's wire ID.
        write_int(0);
        write_byte(0x7f);  // Reuse the OID-bearing pickup rejection opt-in.
        write_point(position);
        write_int(oid);
    }
};

// Opcode: SPAWN_PET(98)
class SpawnPetPacket : public OutPacket {
public:
    SpawnPetPacket(uint8_t slot, bool lead) :
        OutPacket(OutPacket::Opcode::SPAWN_PET) {
        skip(4);
        write_byte(static_cast<int8_t>(slot));
        write_byte(0);
        write_byte(lead ? 1 : 0);
    }
};

// Opcode: PET_FOOD(76)
class PetFoodPacket : public OutPacket {
public:
    PetFoodPacket(int16_t position, int32_t itemid, int32_t petid = 0) :
        OutPacket(OutPacket::Opcode::PET_FOOD) {
        write_time();
        write_short(position);
        write_int(itemid);
        write_int(petid);
    }
};

// Opcode: PET_CHAT(168)
class PetChatPacket : public OutPacket {
public:
    PetChatPacket(int32_t petid, uint8_t act, const std::string &text) :
        OutPacket(OutPacket::Opcode::PET_CHAT) {
        write_int(petid);
        write_int(0);
        write_byte(0);
        write_byte(static_cast<int8_t>(act));
        write_string(text);
    }
};

// Opcode: PET_COMMAND(169)
class PetCommandPacket : public OutPacket {
public:
    PetCommandPacket(int32_t petid, uint8_t command) :
        OutPacket(OutPacket::Opcode::PET_COMMAND) {
        write_int(petid);
        write_int(0);
        write_byte(0);
        write_byte(static_cast<int8_t>(command));
    }
};

// Opcode: PET_AUTO_POT(171)
class PetAutoPotPacket : public OutPacket {
public:
    PetAutoPotPacket(int16_t slot, int32_t itemid) :
        OutPacket(OutPacket::Opcode::PET_AUTO_POT) {
        skip(1);
        write_long(0);
        write_int(0);
        write_short(slot);
        write_int(itemid);
    }
};

// Opcode: PET_EXCLUDE_ITEMS(172)
class PetExcludeItemsPacket : public OutPacket {
public:
    PetExcludeItemsPacket(int32_t petid, const std::vector<int32_t> &items) :
        OutPacket(OutPacket::Opcode::PET_EXCLUDE_ITEMS) {
        write_int(petid);
        write_int(0);
        write_byte(static_cast<int8_t>(items.size()));
        for (int32_t itemid : items) {
            write_int(itemid);
        }
    }
};

// Opcode: PARTY_OPERATION(124)
class PartyOperationPacket : public OutPacket {
public:
    enum Operation : int8_t {
        CREATE = 1,
        LEAVE = 2,
        JOIN = 3,
        INVITE = 4,
        EXPEL = 5,
        PASS_LEADER = 6
    };

protected:
    PartyOperationPacket(Operation op) :
        OutPacket(OutPacket::Opcode::PARTY_OPERATION) {
        write_byte(op);
    }
};

// Creates a new party
class CreatePartyPacket : public PartyOperationPacket {
public:
    CreatePartyPacket() :
        PartyOperationPacket(PartyOperationPacket::Operation::CREATE) {}
};

// Leaves a party
class LeavePartyPacket : public PartyOperationPacket {
public:
    LeavePartyPacket() :
        PartyOperationPacket(PartyOperationPacket::Operation::LEAVE) {}
};

// Joins a party
class JoinPartyPacket : public PartyOperationPacket {
public:
    JoinPartyPacket(int32_t party_id) :
        PartyOperationPacket(PartyOperationPacket::Operation::JOIN) {
        write_int(party_id);
    }
};

// Invites a player to a party
class InviteToPartyPacket : public PartyOperationPacket {
public:
    InviteToPartyPacket(const std::string &name) :
        PartyOperationPacket(PartyOperationPacket::Operation::INVITE) {
        write_string(name);
    }
};

// Expels someone from a party
class ExpelFromPartyPacket : public PartyOperationPacket {
public:
    ExpelFromPartyPacket(int32_t cid) :
        PartyOperationPacket(PartyOperationPacket::Operation::EXPEL) {
        write_int(cid);
    }
};

// Passes party leadership to another character
class ChangePartyLeaderPacket : public PartyOperationPacket {
public:
    ChangePartyLeaderPacket(int32_t cid) :
        PartyOperationPacket(PartyOperationPacket::Operation::PASS_LEADER) {
        write_int(cid);
    }
};

// Turns down a party invitation
class DenyPartyRequestPacket : public OutPacket {
public:
    explicit DenyPartyRequestPacket(const std::string &name) :
        OutPacket(OutPacket::Opcode::DENY_PARTY_REQUEST) {
        write_byte(0);
        write_string(name);
    }
};

// Opcode: ADMIN_COMMAND(128)
class AdminCommandPacket : public OutPacket {
public:
    enum Mode : int8_t { ENTER_MAP = 0x11 };

protected:
    AdminCommandPacket(Mode mode) :
        OutPacket(OutPacket::Opcode::ADMIN_COMMAND) {
        write_byte(mode);
    }
};

// Admin has entered the map
class AdminEnterMapPacket : public AdminCommandPacket {
public:
    enum Operation : int8_t { SHOW_USERS, ALERT_ADMINS = 12 };

    AdminEnterMapPacket(Operation op) :
        AdminCommandPacket(AdminCommandPacket::Mode::ENTER_MAP) {
        write_byte(op);
    }
};

// Opcode: AUTO_AGGRO(189)
class AutoAggroPacket : public OutPacket {
public:
    explicit AutoAggroPacket(int32_t oid) :
        OutPacket(OutPacket::Opcode::AUTO_AGGRO) {
        write_int(oid);
    }
};

// Opcode: MOVE_MONSTER(188)
class MoveMobPacket : public MovementPacket {
public:
    // Updates a mob's position with the server
    MoveMobPacket(int32_t oid,
                  int16_t type,
                  int8_t nibbles,
                  int8_t action,
                  int8_t skill,
                  int8_t skill_level,
                  int16_t option,
                  Point<int16_t> startpos,
                  const Movement &movement) :
        MovementPacket(OutPacket::Opcode::MOVE_MONSTER) {
        write_int(oid);
        write_short(type);  // moveid?
        write_byte(nibbles);
        write_byte(action);
        write_byte(skill);
        write_byte(skill_level);
        write_short(option);

        skip(13);

        write_point(startpos);

        write_byte(1);
        write_movement(movement);
    }
};

// Opcode: MOVE_SUMMON(175)
class MoveSummonPacket : public MovementPacket {
public:
    // Reports a summon's position with the server. The handler reads the oid, the start position
    // and then the movement fragments, with no mob-style preamble in between.
    MoveSummonPacket(int32_t oid, Point<int16_t> startpos, const Movement &movement) :
        MovementPacket(OutPacket::Opcode::MOVE_SUMMON) {
        write_int(oid);
        write_point(startpos);

        write_byte(1);
        write_movement(movement);
    }
};

// Opcode: SUMMON_ATTACK(176)
class SummonAttackPacket : public OutPacket {
public:
    // Reports the damage a summon dealt. The layout matches the server's read order exactly:
    // oid, a skipped int, the direction byte, the target count, a skipped 8 (mob x/y and summon
    // x/y the server ignores), then per target the oid, a skipped 8, two positions, the delay and
    // the damage.
    struct Target {
        int32_t oid;
        Point<int16_t> position;
        int16_t delay;
        int32_t damage;
    };

    SummonAttackPacket(int32_t oid,
                       int8_t direction,
                       const std::vector<Target> &targets) :
        OutPacket(OutPacket::Opcode::SUMMON_ATTACK) {
        write_int(oid);
        skip(4);
        write_byte(direction);
        write_byte(static_cast<int8_t>(targets.size()));
        skip(8);

        for (const Target &target : targets) {
            write_int(target.oid);
            skip(8);
            write_point(target.position);
            write_point(target.position);
            write_short(target.delay);
            write_int(target.damage);
        }
    }
};

// Opcode: PICKUP_ITEM(202)
class PickupItemPacket : public OutPacket {
public:
    // Requests picking up an item
    PickupItemPacket(int32_t oid, Point<int16_t> position) :
        OutPacket(OutPacket::Opcode::PICKUP_ITEM) {
        write_int(0);
        write_byte(0x7f);  // Opt in to OID-bearing rejection; old servers ignore this byte.
        write_point(position);
        write_int(oid);
    }
};

// Opcode: DAMAGE_REACTOR(205)
class DamageReactorPacket : public OutPacket {
public:
    // Requests damaging a reactor
    DamageReactorPacket(int32_t oid,
                        Point<int16_t> position,
                        int16_t stance,
                        int skillid) :
        OutPacket(OutPacket::Opcode::DAMAGE_REACTOR) {
        write_int(oid);
        write_point(position);
        write_short(stance);
        skip(4);
        write_int(skillid);
    };
};

// Opcode: PLAYER_MAP_TRANSFER(207)
class PlayerMapTransferPacket : public OutPacket {
public:
    // Reports the destination map's first fully bright presented frame.
    explicit PlayerMapTransferPacket(int32_t mapid) :
        OutPacket(OutPacket::Opcode::PLAYER_MAP_TRANSFER) {
        write_int(mapid);
    }
};

// Opcode: PLAYER_UPDATE(223)
class PlayerUpdatePacket : public OutPacket {
public:
    // Finished updating player stats
    PlayerUpdatePacket() : OutPacket(OutPacket::Opcode::PLAYER_UPDATE) {}
};
}  // namespace ms