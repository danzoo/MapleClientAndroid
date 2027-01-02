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
#include "MapObjectHandlers.h"

#include <algorithm>
#include <functional>
#include <limits>
#include <memory>
#include <optional>

#include <imgwz/wz.hpp>

#include "../../Audio/RemoteSound.h"
#include "../../Character/SkillId.h"
#include "../../Character/SkillLookup.h"
#include "../../Constants.h"
#include "../../Gameplay/MapleMap/Mist.h"
#include "../../Gameplay/Stage.h"
#include "Helpers/LoginParser.h"

namespace ms {
namespace {
// Full control spawns may carry a parent OID or the fake-spawn short marker.
int8_t read_mob_control_effect(InPacket &recv) {
    if (recv.length() < 6) {
        throw PacketError("Truncated monster control effect");
    }
    int8_t effect = recv.read_byte();
    if (effect > 0) {
        if (recv.length() < 9) {
            throw PacketError("Truncated monster control effect data");
        }
        recv.skip(3);
        if (effect == 15 && recv.length() == 7 && recv.inspect_byte() == 0) {
            recv.skip(1);
        }
        effect = recv.read_byte();  // The server follows positive effects with the spawn marker.
    }
    if (effect == -3) {
        recv.skip(4);  // parent mob OID
    } else if (effect == -2 && recv.length() == 6) {
        if (recv.read_byte() != -1) {
            throw PacketError("Invalid fake monster marker");
        }
    } else if (effect != -1 && effect != -2) {
        throw PacketError("Invalid monster control effect");
    }
    if (recv.length() != 5) {
        throw PacketError("Invalid monster control suffix");
    }
    return effect;
}

// Control grants contain a variable temporary-stat block, not just its 16-byte mask.
// This server writes each 32-bit mask twice (Java int shifts wrap at 32 bits), so
// merge each pair before counting stats instead of counting duplicated bits twice.
void skip_mob_temporary_stats(InPacket &recv) {
    if (recv.length() < 16) {
        throw PacketError("Truncated monster temporary mask");
    }
    const uint32_t first_low = recv.read_uint();
    const uint32_t first_high = recv.read_uint();
    const uint32_t second_low = recv.read_uint();
    const uint32_t second_high = recv.read_uint();
    const uint32_t first = first_low | first_high;
    const uint32_t second = second_low | second_high;
    size_t count = 0;
    for (uint32_t mask : {first, second}) {
        while (mask) {
            mask &= mask - 1;
            ++count;
        }
    }
    recv.skip(count * 8);  // value short, skill int, duration short

    const size_t reflects = ((first & 0x20000000u) != 0)
        + static_cast<size_t>((first & 0x40000000u) != 0);
    if (!reflects) {
        return;
    }

    // Reflection counters are optional: the server emits them only for a MobSkill
    // whose counter is not -1. Records are unordered, so mask bits alone cannot tell
    // their presence. Match the optional tail against the complete spawn suffix.
    size_t matches = 0;
    size_t tail_length = 0;
    for (size_t tail : {size_t{0}, size_t{8}, size_t{12}}) {
        if ((tail == 12 && reflects != 2) || recv.length() < tail + 15) {
            continue;
        }
        InPacket probe = recv;
        try {
            if (tail) {
                bool valid_counters = true;
                for (size_t i = 0; i < tail / 4 - 1; ++i) {
                    valid_counters &= probe.read_int() != -1;
                }
                if (!valid_counters || probe.read_int() != 100) {
                    continue;
                }
            }
            probe.skip(5);  // position and stance
            if (probe.read_ushort() != 0) {  // origin foothold
                continue;
            }
            probe.skip(2);  // current foothold
            read_mob_control_effect(probe);
            probe.skip(1);  // team
            if (probe.read_uint() != 0 || probe.available()) {  // item effect
                continue;
            }
            tail_length = tail;
            ++matches;
        } catch (const PacketError &) {
            // This tail length does not leave a valid complete spawn suffix.
        }
    }
    if (matches != 1) {
        throw PacketError("Invalid monster reflection tail");
    }
    recv.skip(tail_length);
}

void require_pet_bytes(const InPacket &recv, size_t count) {
    if (recv.length() < count) {
        throw PacketError("Truncated pet packet");
    }
}

// addPetInfo(false) starts directly at itemid after the availability byte.
PetSpawn parse_pet_info(InPacket &recv) {
    require_pet_bytes(recv, 6);
    PetSpawn pet;
    pet.itemid = recv.read_int();
    const uint16_t name_length = static_cast<uint16_t>(recv.inspect_short());
    require_pet_bytes(recv, 2 + static_cast<size_t>(name_length) + 17);
    pet.name = recv.read_string();
    const int64_t uniqueid = recv.read_long();
    pet.position = recv.read_point();
    pet.stance = recv.read_ubyte();
    pet.fhid = recv.read_int();
    if (pet.itemid <= 0 || !uniqueid
        || uniqueid < std::numeric_limits<int32_t>::min()
        || uniqueid > std::numeric_limits<int32_t>::max()
        || pet.stance >= PetLook::Stance::LENGTH * 2) {
        throw PacketError("Invalid pet spawn identity or stance");
    }
    pet.uniqueid = static_cast<int32_t>(uniqueid);
    return pet;
}

// Match the server's serialized fragments for every life-movement packet (characters, pets, mobs).
std::vector<Movement> parse_movement_fragments(InPacket &recv) {
    require_pet_bytes(recv, 1);
    const uint8_t count = recv.read_ubyte();
    std::vector<Movement> movements;
    movements.reserve(count);
    for (uint16_t i = 0; i < count; ++i) {
        require_pet_bytes(recv, 1);
        Movement movement;
        // Movement's legacy default constructor resolves to the ABSOLUTE overload.
        movement.type = Movement::NONE;
        movement.command = recv.read_ubyte();
        switch (movement.command) {
            case 0:
            case 5:
            case 17:
            case 15:
                require_pet_bytes(recv, movement.command == 15 ? 15 : 13);
                movement.type = movement.command == 15 ? Movement::JUMPDOWN : Movement::ABSOLUTE;
                movement.xpos = recv.read_short();
                movement.ypos = recv.read_short();
                movement.lastx = recv.read_short();
                movement.lasty = recv.read_short();
                movement.fh = recv.read_ushort();
                if (movement.command == 15) {
                    recv.read_short();  // origin foothold, not the new foothold
                }
                movement.newstate = recv.read_ubyte();
                movement.duration = recv.read_short();
                break;
            case 1:
            case 2:
            case 6:
            case 12:
            case 13:
            case 16:
            case 18:
            case 19:
            case 20:
            case 22:
                require_pet_bytes(recv, 7);
                movement.type = Movement::RELATIVE;
                movement.xpos = recv.read_short();
                movement.ypos = recv.read_short();
                movement.newstate = recv.read_ubyte();
                movement.duration = recv.read_short();
                break;
            case 3:
            case 4:
            case 7:
            case 8:
            case 9:
            case 11:
                require_pet_bytes(recv, 9);
                movement.type = Movement::CHAIR;
                movement.xpos = recv.read_short();
                movement.ypos = recv.read_short();
                movement.lastx = recv.read_short();
                movement.lasty = recv.read_short();
                movement.newstate = recv.read_ubyte();
                break;
            case 10:
                require_pet_bytes(recv, 1);
                recv.read_byte();  // ChangeEquip has no movement state.
                break;
            case 14:
                require_pet_bytes(recv, 9);
                recv.skip(9);  // Jump-down without a stance fragment.
                break;
            case 21:
                require_pet_bytes(recv, 3);
                recv.skip(3);  // Legacy Aran movement.
                break;
            default:
                throw PacketError("Unsupported pet movement command");
        }
        movements.push_back(movement);
    }
    if (recv.available()) {
        throw PacketError("Trailing pet movement bytes");
    }
    return movements;
}
}  // namespace

void SpawnCharHandler::handle(InPacket &recv) const {
    int32_t cid = recv.read_int();

    // We don't need to spawn the player twice
    if (Stage::get().is_player(cid)) {
        return;
    }

    uint8_t level = recv.read_ubyte();
    std::string name = recv.read_string();

    recv.read_string();  // guildname
    recv.read_short();   // guildlogobg
    recv.read_byte();    // guildlogobgcolor
    recv.read_short();   // guildlogo
    recv.read_byte();    // guildlogocolor

    recv.skip(8);

    bool morphed = recv.read_int() == 2;
    int32_t buffmask1 = recv.read_int();
    int16_t buffvalue = 0;

    if (buffmask1 != 0) {
        buffvalue = morphed ? recv.read_short() : recv.read_byte();
    }

    bool combo_active = false;
    int16_t combo_orbs = 0;

    if (!morphed && buffmask1 != 0) {
        // COMBO shares its wire bit with SUMMON; the spawn packet only writes the combo
        // counter, stored one higher than the visible orb count.
        const uint32_t combo_bit = static_cast<uint32_t>(
            Buffstat::second_codes.at(Buffstat::Id::COMBO) >> 32);

        if ((static_cast<uint32_t>(buffmask1) & combo_bit) != 0) {
            combo_active = true;
            combo_orbs = buffvalue > 1 ? static_cast<int16_t>(buffvalue - 1) : 0;
        }
    }

    recv.read_int();  // buffmask 2

    // Foreign buffs open with Energy Charge: 1 means the spawned player has a full
    // charge (the server only sends the full flag on spawn, not partial progress).
    const int32_t energy_full = recv.read_int();
    recv.skip(39);  // rest of the foreign buff block

    const int32_t mount_itemid = recv.read_int();  // 'mount' (0 when not riding)

    recv.skip(61);

    int16_t job = recv.read_short();
    LookEntry look = LoginParser::parse_look(recv);

    recv.read_int();  // count of 5110000
    recv.read_int();  // 'itemeffect'
    recv.read_int();  // 'chair'

    Point<int16_t> position = recv.read_point();
    int8_t stance = recv.read_byte();

    recv.skip(3);

    std::vector<PetSpawn> pets;
    for (;;) {
        require_pet_bytes(recv, 1);
        const uint8_t available = recv.read_ubyte();
        if (available == 0) {
            break;  // The terminator is present even after all three pets.
        }
        if (available != 1 || pets.size() >= 3) {
            throw PacketError("Invalid embedded pet list");
        }
        pets.push_back(parse_pet_info(recv));
    }

    recv.read_int();  // mountlevel
    recv.read_int();  // mountexp
    recv.read_int();  // mounttiredness

    // TODO: Shop stuff
    recv.read_byte();
    // TODO: Shop stuff end

    bool chalkboard = recv.read_bool();
    std::string chalktext = chalkboard ? recv.read_string() : "";

    recv.skip(3);
    recv.read_byte();  // team

    CharSpawn spawn(cid, look, level, job, name, stance, position);
    spawn.set_pets(std::move(pets));
    spawn.set_energy_full(energy_full == 1);
    if (combo_active) {
        spawn.set_combo_orbs(combo_orbs);
    }
    if (mount_itemid > 0) {
        spawn.set_mount(mount_itemid);
    }
    Stage::get().get_chars().spawn(std::move(spawn));
}

void RemoveCharHandler::handle(InPacket &recv) const {
    int32_t cid = recv.read_int();

    Stage::get().get_chars().remove(cid);
}

void SpawnPetHandler::handle(InPacket &recv) const {
    require_pet_bytes(recv, 6);
    const int32_t cid = recv.read_int();
    const uint8_t petindex = recv.read_ubyte();
    const int8_t mode = recv.read_byte();

    if (mode == 1) {
        require_pet_bytes(recv, 1);
        recv.skip(1);  // addPetInfo(true) only
        const PetSpawn pet = parse_pet_info(recv);
        if (Stage::get().is_player(cid)) {
            Stage::get().get_player().add_pet(petindex, pet.itemid, pet.name, pet.uniqueid,
                                              pet.position, pet.stance, pet.fhid);
        } else {
            Stage::get().get_chars().add_pet(cid, petindex, pet);
        }
    } else if (mode == 0) {
        require_pet_bytes(recv, 1);
        const bool hunger = recv.read_bool();
        if (Stage::get().is_player(cid)) {
            Stage::get().get_player().remove_pet(petindex, hunger);
        } else {
            Stage::get().get_chars().remove_pet(cid, petindex, hunger);
        }
    }
}

void WildPetHandler::handle(InPacket &recv) const {
    const uint8_t mode = recv.read_ubyte();
    const int32_t oid = recv.read_int();
    if (mode == 1) {
        const int32_t item_id = recv.read_int();
        const int32_t x = recv.read_int();
        const int32_t y = recv.read_int();
        const int32_t fh = recv.read_int();
        Stage::get().get_wild_pets().spawn(
            oid,
            item_id,
            Point<int16_t>(static_cast<int16_t>(x), static_cast<int16_t>(y)),
            static_cast<uint16_t>(fh));
    } else {
        Stage::get().get_wild_pets().remove(oid);
    }
}

void MovePetHandler::handle(InPacket &recv) const {
    require_pet_bytes(recv, 9);
    const int32_t cid = recv.read_int();
    const uint8_t slot = recv.read_ubyte();
    const int32_t uniqueid = recv.read_int();
    if (Stage::get().is_player(cid)) {
        return;
    }
    const auto movements = parse_movement_fragments(recv);
    Stage::get().get_chars().send_pet_movement(cid, slot, uniqueid, movements);
}

void PetExceptionListHandler::handle(InPacket &recv) const {
    const int32_t cid = recv.read_int();
    const uint8_t index = recv.read_ubyte();
    const int64_t petid = recv.read_long();
    const uint8_t count = recv.read_ubyte();
    std::vector<int32_t> items;
    items.reserve(count);
    for (uint16_t i = 0; i < count; ++i) {
        items.push_back(recv.read_int());
    }
    if (!Stage::get().is_player(cid)) {
        return;
    }
    auto &pets = Stage::get().get_player().get_pets();
    if (index < pets.size() && pets[index].get_itemid()
        && static_cast<int64_t>(pets[index].get_uniqueid()) == petid) {
        pets[index].set_excluded_items(std::move(items));
    }
}

namespace {
PetLook *pet_at(Char &character, uint8_t index) {
    auto &pets = character.get_pets();
    if (index >= pets.size() || !pets[index].get_itemid()) {
        return nullptr;
    }
    return &pets[index];
}
}  // namespace

void PetChatHandler::handle(InPacket &recv) const {
    require_pet_bytes(recv, 8);
    const int32_t cid = recv.read_int();
    const uint8_t index = recv.read_ubyte();
    recv.read_byte();
    recv.read_ubyte();  // act
    const std::string text = recv.read_string();
    if (recv.available()) {
        recv.read_byte();
    }
    if (auto character = Stage::get().get_character(cid)) {
        if (PetLook *pet = pet_at(character->get(), index)) {
            pet->show_chat(text);
        }
    }
}

void PetNameChangeHandler::handle(InPacket &recv) const {
    require_pet_bytes(recv, 7);
    const int32_t cid = recv.read_int();
    recv.read_byte();
    const std::string name = recv.read_string();
    if (recv.available()) {
        recv.read_byte();
    }
    if (auto character = Stage::get().get_character(cid)) {
        auto &pets = character->get().get_pets();
        for (auto &pet : pets) {
            if (pet.get_itemid()) {
                pet.set_name(name);

                if (Stage::get().is_player(cid)) {
                    Inventory &inventory =
                        Stage::get().get_player().get_inventory();
                    const int16_t slotmax = static_cast<int16_t>(
                        inventory.get_slotmax(InventoryType::Id::CASH));
                    int64_t renamed_uid = 0;

                    for (int16_t slot = 1; slot <= slotmax; ++slot) {
                        auto pet_data =
                            inventory.get_pet(InventoryType::Id::CASH, slot);
                        if (!pet_data) {
                            continue;
                        }

                        Pet &data = pet_data->get();
                        if (static_cast<int64_t>(pet.get_uniqueid())
                            == data.get_unique_id()) {
                            data.set_name(name);
                            renamed_uid = data.get_unique_id();
                            break;
                        }
                    }

                    if (!renamed_uid) {
                        for (int16_t slot = 1; slot <= slotmax; ++slot) {
                            auto pet_data =
                                inventory.get_pet(InventoryType::Id::CASH, slot);
                            if (!pet_data) {
                                continue;
                            }

                            Pet &data = pet_data->get();
                            if (data.get_item_id() == pet.get_itemid()) {
                                data.set_name(name);
                                break;
                            }
                        }
                    }
                }

                break;
            }
        }
    }
}

void PetCommandResponseHandler::handle(InPacket &recv) const {
    require_pet_bytes(recv, 6);
    const int32_t cid = recv.read_int();
    const uint8_t index = recv.read_ubyte();
    const int8_t mode = recv.read_byte();
    auto character = Stage::get().get_character(cid);
    if (!character) {
        return;
    }
    PetLook *pet = pet_at(character->get(), index);
    if (!pet) {
        return;
    }
    if (mode == 1) {
        const bool success = recv.read_bool();
        if (recv.available()) {
            recv.read_bool();  // balloonType
        }
        pet->show_food(success);
    } else {
        const uint8_t animation = recv.read_ubyte();
        const bool success = recv.read_bool();
        if (recv.available()) {
            recv.read_bool();  // balloonType
        }
        pet->show_command(animation, success);
    }
}

void CharMovedHandler::handle(InPacket &recv) const {
    int32_t cid = recv.read_int();
    recv.skip(4);
    std::vector<Movement> movements = parse_movement_fragments(recv);

    Stage::get().get_chars().send_movement(cid, movements);
}

void UpdateCharLookHandler::handle(InPacket &recv) const {
    int32_t cid = recv.read_int();
    recv.read_byte();
    LookEntry look = LoginParser::parse_look(recv);

    Stage::get().get_chars().update_look(cid, look);
}

void ShowForeignEffectHandler::handle(InPacket &recv) const {
    int32_t cid = recv.read_int();
    int8_t effect = recv.read_byte();

    if (effect == 0)  // level up
    {
        Stage::get().show_character_effect(cid, CharEffect::LEVEL_UP);

        if (auto character = Stage::get().get_character(cid)) {
            RemoteSound::play(Sound::Name::LEVEL_UP,
                              character->get().get_position());
        }
    } else if (effect == 10 || effect == 11)  // HP / MP recovery
    {
        int8_t amount = recv.read_byte();

        if (auto character = Stage::get().get_character(cid)) {
            character->get().show_recovery(amount);
        }
    } else if (effect == 13)  // card effect
    {
        Stage::get().show_character_effect(cid, CharEffect::MONSTER_CARD);
    } else if (effect == 4)  // pet level up
    {
        recv.read_byte();
        const uint8_t index = recv.read_ubyte();
        if (auto character = Stage::get().get_character(cid)) {
            if (PetLook *pet = pet_at(character->get(), index)) {
                pet->play_levelup();
            }
        }
    } else if (recv.available())  // skill
    {
        int32_t skillid = recv.read_int();
        recv.read_byte();  // 'direction'
        // 9 more bytes after this

        if (effect == 1) {
            Stage::get().get_combat().show_buff(cid, skillid, effect);
        } else {
            Stage::get().get_combat().show_affected_by_buff(cid,
                                                            skillid,
                                                            effect);
        }
    } else {
        // TODO: Blank
    }
}

void FacialExpressionHandler::handle(InPacket &recv) const {
    int32_t cid = recv.read_int();
    int32_t expression = recv.read_int();

    if (auto character = Stage::get().get_character(cid)) {
        // Wire emotes are 1..7 for the basic faces and 8..22 for the cash ones.
        character->get().set_expression(expression);
    }
}

void DamagePlayerHandler::handle(InPacket &recv) const {
    int32_t cid = recv.read_int();
    int8_t skill = recv.read_byte();

    if (skill == -3) {
        recv.read_int();
    }

    int32_t damage = recv.read_int();

    if (skill != -4) {
        recv.read_int();  // monster template id
        recv.read_byte();  // direction

        // The server omits the power-guard block as a single short zero. Anything longer than the
        // trailing damage (and its optional miss value) is the expanded form.
        const bool has_pgmr_fields = recv.length() >= 16;

        if (has_pgmr_fields) {
            recv.read_byte();  // pgmr_1
            recv.read_byte();  // is_pg
            recv.read_int();   // monster oid
            recv.read_byte();  // fixed 6
            recv.read_short(); // x
            recv.read_short(); // y
            recv.read_byte();  // fixed 0
        } else {
            recv.read_short();
        }

        damage = recv.read_int();

        if (damage == -1 && recv.available()) {
            recv.read_int();  // fake hit item id
        }
    } else {
        damage = recv.read_int();  // skill == -4 repeats the damage
    }

    if (auto character = Stage::get().get_character(cid)) {
        character->get().show_damage(damage);
    }
}

void ForeignBuffHandler::handle(InPacket &recv) const {
    int32_t cid = recv.read_int();
    uint64_t firstmask = recv.read_long();
    uint64_t secondmask = recv.read_long();

    switch (secondmask) {
        case Buffstat::BATTLESHIP:
            handle_buff(recv, cid, Buffstat::BATTLESHIP);
            return;
    }

    auto handle_mask = [&](uint64_t mask, const auto &codes) {
        if (mask == 0) {
            return;
        }

        // Resolve each wire bit once to the lowest enum id, matching ApplyBuffHandler:
        // aliases such as COMBO/SUMMON and PICKPOCKET/PUPPET share the same bit, and
        // handling both would consume the packet's value field twice.
        std::vector<std::pair<Buffstat::Id, uint64_t>> ordered(codes.begin(),
                                                                codes.end());
        std::sort(ordered.begin(),
                  ordered.end(),
                  [](const auto &left, const auto &right) {
                      return left.first < right.first;
                  });

        uint64_t handled = 0;

        for (const auto &[buff_id, code] : ordered) {
            if ((mask & code) != 0 && (handled & code) == 0) {
                handled |= code;
                handle_buff(recv, cid, buff_id);
            }
        }
    };

    handle_mask(firstmask, Buffstat::first_codes);
    handle_mask(secondmask, Buffstat::second_codes);
}

void GiveForeignBuffHandler::handle_buff(InPacket &recv,
                                         int32_t cid,
                                         Buffstat::Id stat) const {
    if (Buffstat::is_disease(stat)) {
        if (stat == Buffstat::POISON) {
            int16_t value = recv.read_short();  // TODO
        }

        int16_t skill_id = recv.read_short();
        int16_t skill_level = recv.read_short();

        /* if (Optional<Char> chr = Stage::get().get_character(cid)) {

         }*/

        Stage::get().get_combat().give_foreign_buff(cid, skill_id, skill_level);
    } else if (stat == Buffstat::Id::MESO_MAGNET) {
        recv.read_short();  // value

        if (auto character = Stage::get().get_character(cid)) {
            character->get().show_magnet_effect();
        }
    } else if (stat == Buffstat::Id::ENERGY_CHARGE) {
        int16_t value = recv.read_short();

        if (auto character = Stage::get().get_character(cid)) {
            character->get().set_energy_charge(value);
        }
        return;
    } else if (stat == Buffstat::Id::COMBO) {
        int16_t value = recv.read_short();

        if (auto character = Stage::get().get_character(cid)) {
            character->get().set_combo_orbs(value > 1 ? value - 1 : 0);
        }
        return;
    } else if (stat == Buffstat::Id::MONSTER_RIDING) {
        // showMonsterRiding: value short, mount item id, riding skill id, tick, short, byte.
        recv.read_short();  // value
        const int32_t mount_itemid = recv.read_int();
        recv.read_int();  // riding skill id
        recv.skip(7);     // tick (4), trailing zero short + byte

        if (auto character = Stage::get().get_character(cid)) {
            character->get().set_mount(mount_itemid);
        }
        return;
    } else {
        int16_t value = recv.read_short();  // TODO

        if (stat == Buffstat::Id::SHADOWPARTNER) {
            if (auto character = Stage::get().get_character(cid)) {
                character->get().set_shadow_partner(true);
            }
        }

        if (stat == Buffstat::Id::DARKSIGHT) {
            if (auto character = Stage::get().get_character(cid)) {
                character->get().set_stealth(true);
            }
        }

        if (stat == Buffstat::Id::MORPH) {
            if (auto character = Stage::get().get_character(cid)) {
                character->get().set_morph(value);
            }
        }
    }

    std::cerr << std::endl
              << "Opcode [199] Error: Handler exists but is not implemented."
              << std::endl;
}

void CancelForeignBuffHandler::handle_buff(InPacket &recv,
                                           int32_t cid,
                                           Buffstat::Id stat) const {
    if (auto chr = Stage::get().get_character(cid)) {
        if (stat == Buffstat::Id::ENERGY_CHARGE) {
            chr->get().clear_energy_charge();
            return;
        }
        if (stat == Buffstat::Id::COMBO) {
            chr->get().clear_combo_orbs();
            return;
        }
        if (stat == Buffstat::Id::MESO_MAGNET) {
            chr->get().remove_magnet_effect();
        } else if (stat == Buffstat::Id::SHADOWPARTNER) {
            chr->get().set_shadow_partner(false);
        } else if (stat == Buffstat::Id::DARKSIGHT) {
            chr->get().set_stealth(false);
        } else if (stat == Buffstat::Id::MORPH) {
            chr->get().set_morph(0);
        } else if (stat == Buffstat::Id::MONSTER_RIDING) {
            chr->get().dismiss_mount();
        } else {
            chr->get().remove_recurring_effect();
        }
    }

    std::cerr << std::endl
              << "Opcode [200] Error: Handler exists but is not implemented."
              << std::endl;
}

void SpawnMobHandler::handle(InPacket &recv) const {
    int32_t oid = recv.read_int();

    // 5 = nobody controls this mob, 1 = some other client does. Either way this is a plain
    // spawn broadcast: control is granted only by SPAWN_MONSTER_CONTROL. Treating this byte as
    // a control mode made every client believe it owned every mob and ignore the controller's
    // relayed movement.
    recv.skip(1);

    int32_t id = recv.read_int();

    recv.skip(16);

    Point<int16_t> position = recv.read_point();
    int8_t stance = recv.read_byte();

    recv.skip(2);  // origin fh

    uint16_t fh = recv.read_ushort();
    int8_t effect = recv.read_byte();

    if (effect > 0) {
        recv.read_byte();
        recv.read_short();

        if (effect == 15) {
            recv.read_byte();
        }
    }

    int8_t team = recv.read_byte();

    recv.skip(4);  // item effect

    Stage::get().get_mobs().spawn(
        { oid, id, 0, stance, fh, effect == -2, team, position });
}

void KillMobHandler::handle(InPacket &recv) const {
    int32_t oid = recv.read_int();
    int8_t animation = recv.read_byte();

    Stage::get().get_mobs().remove(oid, animation);
}

void SpawnMobControllerHandler::handle(InPacket &recv) const {
    if (recv.length() < 5) {
        throw PacketError("Truncated monster control change");
    }
    int8_t mode = recv.read_byte();
    int32_t oid = recv.read_int();
    if (mode < 0 || mode > 2) {
        throw PacketError("Invalid monster control mode");
    }

    if (mode == 0) {
        Stage::get().get_mobs().revoke_control(oid);
    } else {
        if (recv.available()) {
            if (recv.length() < 5) {
                throw PacketError("Truncated monster control identity");
            }
            recv.skip(1);

            int32_t id = recv.read_int();

            skip_mob_temporary_stats(recv);
            if (recv.length() < 15) {
                throw PacketError("Truncated monster control spawn");
            }

            Point<int16_t> position = recv.read_point();
            int8_t stance = recv.read_byte();

            recv.skip(2);  // origin fh

            uint16_t fh = recv.read_ushort();
            int8_t effect = read_mob_control_effect(recv);
            int8_t team = recv.read_byte();
            if (recv.read_uint() != 0 || recv.available()) {
                throw PacketError("Invalid monster control item effect");
            }

            Stage::get().get_mobs().spawn(
                { oid, id, mode, stance, fh, effect == -2, team, position });
        } else {
            // The server's short mode-1 packet removes monster invisibility; it is not
            // a control grant. Visibility support is not implemented here yet.
        }
    }
}

void MobMovedHandler::handle(InPacket &recv) const {
    int32_t oid = recv.read_int();

    recv.read_byte();  // ?

    bool use_skills = recv.read_bool();       // useskill
    int8_t action = recv.read_byte();         // action
    uint8_t skillid = recv.read_ubyte();      // skill id
    uint8_t skill_level = recv.read_ubyte();  // skill level
    auto option = recv.read_short();          // option

    Point<int16_t> position = recv.read_point();
    std::vector<Movement> movements = parse_movement_fragments(recv);

    Stage::get().get_mobs().send_movement(oid, position, std::move(movements));
    Stage::get().get_mob_combat().use_move(oid, action, skillid, skill_level);
}

void MobMoveResponseHandler::handle(InPacket &recv) const {
    int32_t oid = recv.read_int();
    int16_t moveid = recv.read_short();

    // The slot the packet calls "use skills" is the server's answer to whether it still has this
    // mob on the player's tail. It is the only place the client is told, and it decides whether
    // the mob may leave the platform it is wandering on.
    bool aggro = recv.read_bool();

    uint16_t curr_mp = recv.read_ushort();
    uint8_t skillid = recv.read_ubyte();
    uint8_t skill_level = recv.read_ubyte();

    Stage::get().get_mobs().set_aggro(oid, aggro);
    Stage::get().get_mobs().set_mp(oid, curr_mp);
    (void)moveid;
    (void)skillid;
    (void)skill_level;
}

namespace {
// MonsterStatus.SPEED is 0x40, STUN 0x80, FREEZE 0x100, POISON 0x200, SEAL 0x400, SHOWDOWN
// 0x800, SHADOW_WEB 0x20000 and SEAL_SKILL 0x4000000, all in the second mask.
constexpr int32_t MOB_SPEED_BIT = 0x40;
constexpr int32_t MOB_STUN_BIT = 0x80;
constexpr int32_t MOB_FREEZE_BIT = 0x100;
constexpr int32_t MOB_POISON_BIT = 0x200;
constexpr int32_t MOB_SEAL_BIT = 0x400;
constexpr int32_t MOB_SHOWDOWN_BIT = 0x800;
constexpr int32_t MOB_SHADOW_WEB_BIT = 0x20000;
constexpr int32_t MOB_SEAL_SKILL_BIT = 0x4000000;

struct MobStatusEntry {
    bool present = false;
    int32_t skillid = 0;
    int32_t time = -1;
    int16_t value = 0;
};

// How long a stun lasts is not sent in the status packet (the server writes -1 for the time),
// so read it from the skill's WZ `time` node - 2/4/6 seconds for ARROW_BOMB - using the player's
// current skill level. Falls back to two seconds for statuses whose skill is not in the WZ.
int32_t mob_stun_duration(int32_t skillid) {
    constexpr int32_t FALLBACK_MS = 2000;

    if (skillid <= 0) {
        return FALLBACK_MS;
    }

    int32_t level = Stage::get().get_player().get_skilllevel(skillid);
    if (level <= 0) {
        return FALLBACK_MS;
    }

    std::string strid = skill_lookup::string_id(skillid);
    img::node skill = img::wz::skill[skill_lookup::img_name(skillid)]["skill"][strid];
    int64_t seconds = skill["level"][level]["time"].get_integer();

    return seconds > 0 ? static_cast<int32_t>(seconds * 1000) : FALLBACK_MS;
}

// The server doubles a freezing skill's WZ `time` in StatEffect, so the client mirror does the
// same. The ice summons are the exception: Elquines and Frost Prey freeze on every summon attack
// for a fixed four seconds (SummonDamageHandler), while their WZ time is the summon's lifetime.
int32_t mob_freeze_duration(int32_t skillid) {
    constexpr int32_t SUMMON_FREEZE_MS = 4000;
    constexpr int32_t FALLBACK_MS = 2000;

    if (skillid == SkillId::ELQUINES || skillid == SkillId::FROST_PREY) {
        return SUMMON_FREEZE_MS;
    }

    if (skillid <= 0) {
        return FALLBACK_MS;
    }

    int32_t level = Stage::get().get_player().get_skilllevel(skillid);
    if (level <= 0) {
        return FALLBACK_MS;
    }

    std::string strid = skill_lookup::string_id(skillid);
    img::node skill = img::wz::skill[skill_lookup::img_name(skillid)]["skill"][strid];
    int64_t seconds = skill["level"][level]["time"].get_integer();

    return seconds > 0 ? static_cast<int32_t>(seconds * 2000) : FALLBACK_MS;
}

// The server schedules poison with the mist's remaining lifetime but writes -1 in the
// packet, so mirror the WZ `time` of the applying skill. The caster knows its own level;
// for other players' mists use the longest WZ duration and let the server's cancel end
// the status.
int32_t mob_poison_duration(int32_t skillid) {
    constexpr int32_t FALLBACK_MS = 4000;
    constexpr int32_t SUMMON_BURN_MS = 4000;

    // The fire summons burn on every attack for a fixed four seconds (SummonDamageHandler),
    // while their WZ `time` is the summon's lifetime. Mirrors the ice summons' freeze rule.
    if (skillid == SkillId::IFRIT || skillid == SkillId::PHOENIX) {
        return SUMMON_BURN_MS;
    }

    // Mob-skill poisons carry a MobSkillType id packed as two shorts, not a Skill.wz id.
    if (skillid < 10000) {
        return FALLBACK_MS;
    }

    std::string strid = skill_lookup::string_id(skillid);
    img::node skill = img::wz::skill[skill_lookup::img_name(skillid)]["skill"][strid];

    int32_t level = Stage::get().get_player().get_skilllevel(skillid);
    if (level <= 0) {
        // Another player's cast: use the longest WZ duration and let the server's cancel
        // end the status. A level-1 fallback would stop the bubbles and the drain numbers
        // long before the mist actually expires.
        for (const auto &sub : skill["level"]) {
            const int32_t candidate =
                string_conversion::or_default<int32_t>(sub.name(), 0);
            if (candidate > level) {
                level = candidate;
            }
        }
    }

    int64_t seconds = skill["level"][level]["time"].get_integer();

    return seconds > 0 ? static_cast<int32_t>(seconds * 1000) : FALLBACK_MS;
}

// Slow's WZ `time` is the status duration in seconds. The server writes -1 in the packet, so
// mirror the duration from the caster's level; another player's cast falls back to the longest
// level and the server's cancel packet ends it at the real time.
int32_t mob_speed_change_duration(int32_t skillid) {
    constexpr int32_t FALLBACK_MS = 4000;

    if (skillid < 10000) {
        return FALLBACK_MS;
    }

    std::string strid = skill_lookup::string_id(skillid);
    img::node skill = img::wz::skill[skill_lookup::img_name(skillid)]["skill"][strid];

    int32_t level = Stage::get().get_player().get_skilllevel(skillid);
    if (level <= 0) {
        for (const auto &sub : skill["level"]) {
            const int32_t candidate =
                string_conversion::or_default<int32_t>(sub.name(), 0);
            if (candidate > level) {
                level = candidate;
            }
        }
    }

    int64_t seconds = skill["level"][level]["time"].get_integer();

    return seconds > 0 ? static_cast<int32_t>(seconds * 1000) : FALLBACK_MS;
}

// 封印术's WZ `time` is its status duration in seconds, and the server writes -1 in the
// packet. Mirror the duration from the caster's level; another player's cast falls back to
// the longest level and the server's cancel ends it at the real time.
int32_t mob_seal_duration(int32_t skillid) {
    constexpr int32_t FALLBACK_MS = 10000;

    if (skillid < 10000) {
        return FALLBACK_MS;
    }

    std::string strid = skill_lookup::string_id(skillid);
    img::node skill = img::wz::skill[skill_lookup::img_name(skillid)]["skill"][strid];

    int32_t level = Stage::get().get_player().get_skilllevel(skillid);
    if (level <= 0) {
        for (const auto &sub : skill["level"]) {
            const int32_t candidate =
                string_conversion::or_default<int32_t>(sub.name(), 0);
            if (candidate > level) {
                level = candidate;
            }
        }
    }

    int64_t seconds = skill["level"][level]["time"].get_integer();

    return seconds > 0 ? static_cast<int32_t>(seconds * 1000) : FALLBACK_MS;
}

// 防御崩坏's WZ level data carries no `time` node; the server's skill-seal window comes from
// the cast effect length. Fall back to the same short window when no `time` exists.
int32_t mob_seal_skill_duration(int32_t skillid) {
    constexpr int32_t FALLBACK_MS = 1000;

    if (skillid < 10000) {
        return FALLBACK_MS;
    }

    std::string strid = skill_lookup::string_id(skillid);
    img::node skill = img::wz::skill[skill_lookup::img_name(skillid)]["skill"][strid];

    int32_t level = Stage::get().get_player().get_skilllevel(skillid);
    if (level <= 0) {
        for (const auto &sub : skill["level"]) {
            const int32_t candidate =
                string_conversion::or_default<int32_t>(sub.name(), 0);
            if (candidate > level) {
                level = candidate;
            }
        }
    }

    int64_t seconds = skill["level"][level]["time"].get_integer();

    return seconds > 0 ? static_cast<int32_t>(seconds * 1000) : FALLBACK_MS;
}

// 挑衅's WZ `time` is its status duration in seconds, and the server writes -1 in the packet.
// Mirror the duration from the caster's level; another player's cast falls back to the longest
// level and the server's cancel ends it at the real time.
int32_t mob_showdown_duration(int32_t skillid) {
    constexpr int32_t FALLBACK_MS = 10000;

    if (skillid < 10000) {
        return FALLBACK_MS;
    }

    std::string strid = skill_lookup::string_id(skillid);
    img::node skill = img::wz::skill[skill_lookup::img_name(skillid)]["skill"][strid];

    int32_t level = Stage::get().get_player().get_skilllevel(skillid);
    if (level <= 0) {
        for (const auto &sub : skill["level"]) {
            const int32_t candidate =
                string_conversion::or_default<int32_t>(sub.name(), 0);
            if (candidate > level) {
                level = candidate;
            }
        }
    }

    int64_t seconds = skill["level"][level]["time"].get_integer();

    return seconds > 0 ? static_cast<int32_t>(seconds * 1000) : FALLBACK_MS;
}

// 暗影之网's WZ `time` is its status duration in seconds, and the server writes -1 in the
// packet. Mirror the duration from the caster's level; another player's cast falls back to the
// longest level and the server's cancel ends it at the real time.
int32_t mob_shadow_web_duration(int32_t skillid) {
    constexpr int32_t FALLBACK_MS = 5000;

    if (skillid < 10000) {
        return FALLBACK_MS;
    }

    std::string strid = skill_lookup::string_id(skillid);
    img::node skill = img::wz::skill[skill_lookup::img_name(skillid)]["skill"][strid];

    int32_t level = Stage::get().get_player().get_skilllevel(skillid);
    if (level <= 0) {
        for (const auto &sub : skill["level"]) {
            const int32_t candidate =
                string_conversion::or_default<int32_t>(sub.name(), 0);
            if (candidate > level) {
                level = candidate;
            }
        }
    }

    int64_t seconds = skill["level"][level]["time"].get_integer();

    return seconds > 0 ? static_cast<int32_t>(seconds * 1000) : FALLBACK_MS;
}

// Advance past one status entry. The server writes a short value, the int skill id (or a mob
// skill id packed as two shorts, which is the same four bytes) and a short time for each set
// bit in the two masks. The status map on the server is a ConcurrentHashMap, so its entry order
// is not tied to mask order - but every entry in one packet comes from the same
// MonsterStatusEffect and therefore carries the same skill id and time. Presence comes from the
// mask; the first nonzero entry supplies the skill for the duration lookup.
bool read_mob_status_entries(InPacket &recv,
                             int32_t first_mask,
                             int32_t second_mask,
                             MobStatusEntry &speed,
                             MobStatusEntry &stun,
                             MobStatusEntry &freeze,
                             MobStatusEntry &poison,
                             MobStatusEntry &seal,
                             MobStatusEntry &showdown,
                             MobStatusEntry &web,
                             MobStatusEntry &seal_skill) {
    const uint32_t masks[] = { static_cast<uint32_t>(first_mask),
                               static_cast<uint32_t>(second_mask) };
    const bool has_speed = (masks[1] & MOB_SPEED_BIT) != 0;
    const bool has_stun = (masks[1] & MOB_STUN_BIT) != 0;
    const bool has_freeze = (masks[1] & MOB_FREEZE_BIT) != 0;
    const bool has_poison = (masks[1] & MOB_POISON_BIT) != 0;
    const bool has_seal = (masks[1] & MOB_SEAL_BIT) != 0;
    const bool has_showdown = (masks[1] & MOB_SHOWDOWN_BIT) != 0;
    const bool has_web = (masks[1] & MOB_SHADOW_WEB_BIT) != 0;
    const bool has_seal_skill = (masks[1] & MOB_SEAL_SKILL_BIT) != 0;

    // The server writes one entry per set bit in bit order. Record where the speed and poison
    // bits sit so their own values are not confused with a status that shares the packet.
    int speed_entry = -1;
    int poison_entry = -1;
    int set_bits = 0;
    for (int mi = 0; mi < 2; mi++) {
        for (int bit = 0; bit < 32; ++bit) {
            if (!(masks[mi] & (1U << bit))) {
                continue;
            }
            if (mi == 1 && (1U << bit) == static_cast<uint32_t>(MOB_SPEED_BIT)) {
                speed_entry = set_bits;
            }
            if (mi == 1 && (1U << bit) == static_cast<uint32_t>(MOB_POISON_BIT)) {
                poison_entry = set_bits;
            }
            set_bits++;
        }
    }

    int32_t skillid = 0;
    int32_t time = -1;
    int16_t speed_value = 0;
    int16_t poison_value = 0;
    int entry_index = 0;

    for (uint32_t mask : masks) {
        for (int bit = 0; bit < 32; ++bit) {
            if (!(mask & (1U << bit))) {
                continue;
            }

            if (recv.length() < 8) {
                return false;
            }

            const int16_t value = recv.read_short();
            int32_t entry_skillid = recv.read_int();
            int32_t entry_time = recv.read_short();  // -1 from the server

            if (skillid == 0 && entry_skillid != 0) {
                skillid = entry_skillid;
                time = entry_time;
            }
            if (entry_index == speed_entry) {
                speed_value = value;
            }
            if (entry_index == poison_entry) {
                poison_value = value;
            }
            entry_index++;
        }
    }

    if (has_speed) {
        speed = { true, skillid, time, speed_value };
    }

    if (has_stun) {
        stun = { true, skillid, time, 0 };
    }

    if (has_freeze) {
        freeze = { true, skillid, time, 0 };
    }

    if (has_poison) {
        poison = { true, skillid, time, poison_value };
    }

    if (has_seal) {
        seal = { true, skillid, time, 0 };
    }

    if (has_showdown) {
        showdown = { true, skillid, time, 0 };
    }

    if (has_web) {
        web = { true, skillid, time, 0 };
    }

    if (has_seal_skill) {
        seal_skill = { true, skillid, time, 0 };
    }

    return has_speed || has_stun || has_freeze || has_poison || has_seal
           || has_showdown || has_web || has_seal_skill;
}
}  // namespace

void ApplyMobStatusHandler::handle(InPacket &recv) const {
    int32_t oid = recv.read_int();

    recv.read_long();

    int32_t first_mask = recv.read_int();
    int32_t second_mask = recv.read_int();

    MobStatusEntry speed;
    MobStatusEntry stun;
    MobStatusEntry freeze;
    MobStatusEntry poison;
    MobStatusEntry seal;
    MobStatusEntry showdown;
    MobStatusEntry web;
    MobStatusEntry seal_skill;
    read_mob_status_entries(recv,
                            first_mask,
                            second_mask,
                            speed,
                            stun,
                            freeze,
                            poison,
                            seal,
                            showdown,
                            web,
                            seal_skill);

    if (!speed.present && !stun.present && !freeze.present && !poison.present
        && !seal.present && !showdown.present && !web.present && !seal_skill.present) {
        return;
    }

    if (auto mob = Stage::get().get_mobs().get_mobs()->get<Mob>(oid)) {
        if (speed.present) {
            // 21005 缓速术 sends its negative WZ `x` here; the mob keeps moving, only slower,
            // and the skill's WZ "mob" swirl loops above its head.
            mob->get().apply_speed_change(
                speed.value,
                speed.time > 0 ? speed.time
                               : mob_speed_change_duration(speed.skillid),
                speed.skillid);
        }

        if (stun.present) {
            // Arrow Bomb's status packet beats its blast to the client. Hold the ring and the
            // movement lock until Combat draws the explosion; other stun skills start at once.
            // 忍者冲击 is a melee hit predicted locally on the action's strike frame, so hold
            // its stun only while that local blow is still pending.
            const bool wait_for_local_hit =
                stun.skillid == SkillId::ARROW_BOMB
                || (SkillId::is_ninja_storm(stun.skillid)
                    && mob->get().has_pending_hits());
            mob->get().apply_stun(stun.time > 0 ? stun.time
                                                : mob_stun_duration(stun.skillid),
                                  wait_for_local_hit,
                                  stun.skillid);
        }

        if (freeze.present) {
            // A locally predicted blow still in flight will pop its damage number later; the
            // freeze waits for that frame so the mob is only iced once the hit visibly connects.
            // Summon hits and other players' casts have no local number to wait for.
            mob->get().apply_freeze(
                freeze.time > 0 ? freeze.time : mob_freeze_duration(freeze.skillid),
                mob->get().has_pending_hits());
        }

        if (poison.present && poison.value > 0) {
            mob->get().apply_poison(
                poison.time > 0 ? poison.time : mob_poison_duration(poison.skillid),
                poison.value,
                poison.skillid);
        }

        if (seal.present) {
            // 封印术: while sealed the monster cannot start its own skills, and the seal
            // mark from the skill's WZ "mob" node loops above its head.
            mob->get().apply_seal(
                seal.time > 0 ? seal.time : mob_seal_duration(seal.skillid),
                seal.skillid);
        }

        if (showdown.present) {
            // 挑衅's status packet arrives with the attack; the show card loops above the
            // monster until the server's clock (or a cancel packet) ends it.
            mob->get().apply_showdown(
                showdown.time > 0 ? showdown.time
                                  : mob_showdown_duration(showdown.skillid),
                showdown.skillid);
        }

        if (web.present) {
            // 暗影之网 roots the monster under the skill's WZ web until the server's
            // clock (or a cancel packet) ends it.
            mob->get().apply_shadow_web(
                web.time > 0 ? web.time : mob_shadow_web_duration(web.skillid),
                web.skillid);
        }

        if (seal_skill.present) {
            // 防御崩坏: the applying skill's WZ "mob" burst plays once over every hit
            // monster while the short skill-seal window is live.
            mob->get().apply_seal_skill(
                seal_skill.time > 0 ? seal_skill.time
                                    : mob_seal_skill_duration(seal_skill.skillid),
                seal_skill.skillid);
        }
    }
}

void CancelMobStatusHandler::handle(InPacket &recv) const {
    int32_t oid = recv.read_int();

    recv.read_long();

    recv.read_int();  // first mask - SPEED, STUN, FREEZE, POISON and SHOWDOWN all live in the second
    int32_t second_mask = recv.read_int();

    recv.read_int();

    if (auto mob = Stage::get().get_mobs().get_mobs()->get<Mob>(oid)) {
        if (second_mask & MOB_SPEED_BIT) {
            mob->get().cancel_speed_change();
        }
        if (second_mask & MOB_STUN_BIT) {
            mob->get().cancel_stun();
        }
        if (second_mask & MOB_FREEZE_BIT) {
            mob->get().cancel_freeze();
        }
        if (second_mask & MOB_POISON_BIT) {
            mob->get().cancel_poison();
        }
        if (second_mask & MOB_SEAL_BIT) {
            mob->get().cancel_seal();
        }
        if (second_mask & MOB_SHOWDOWN_BIT) {
            mob->get().cancel_showdown();
        }
        if (second_mask & MOB_SHADOW_WEB_BIT) {
            mob->get().cancel_shadow_web();
        }
        if (second_mask & MOB_SEAL_SKILL_BIT) {
            mob->get().cancel_seal_skill();
        }
        if (!(second_mask
              & (MOB_SPEED_BIT | MOB_STUN_BIT | MOB_FREEZE_BIT | MOB_POISON_BIT
                 | MOB_SEAL_BIT | MOB_SHOWDOWN_BIT | MOB_SHADOW_WEB_BIT
                 | MOB_SEAL_SKILL_BIT))) {
            mob->get().cancel_buff(12345);  // TODO: other statuses still unimplemented
        }
    }
}

void ShowMobHpHandler::handle(InPacket &recv) const {
    int32_t oid = recv.read_int();
    int8_t hppercent = recv.read_byte();
    uint16_t playerlevel =
        Stage::get().get_player().get_stats().get_stat(MapleStat::Id::LEVEL);

    Stage::get().get_mobs().send_mobhp(oid, hppercent, playerlevel);
}

void SpawnNpcHandler::handle(InPacket &recv) const {
    int32_t oid = recv.read_int();
    int32_t id = recv.read_int();
    Point<int16_t> position = recv.read_point();
    bool flip = recv.read_bool();
    uint16_t fh = recv.read_ushort();

    recv.read_short();  // 'rx'
    recv.read_short();  // 'ry'

    Stage::get().get_npcs().spawn({ oid, id, position, flip, fh });
}

void SpawnNpcControllerHandler::handle(InPacket &recv) const {
    int8_t mode = recv.read_byte();
    int32_t oid = recv.read_int();

    if (mode == 0) {
        Stage::get().get_npcs().remove(oid);
    } else {
        int32_t id = recv.read_int();
        Point<int16_t> position = recv.read_point();
        bool flip = recv.read_bool();
        uint16_t fh = recv.read_ushort();

        recv.read_short();  // 'rx'
        recv.read_short();  // 'ry'
        recv.read_bool();   // 'minimap'

        Stage::get().get_npcs().spawn({ oid, id, position, flip, fh });
    }
}

void SetNpcScriptableHandler::handle(InPacket &recv) const {
    int size = recv.read_byte();

    for (int i = 0; i < size; ++i) {
        int id = recv.read_int();
        std::string name = recv.read_string();
        int start_time = recv.read_int();
        int end_time = recv.read_int();
    }

    std::cerr << std::endl
              << "Opcode [263] Error: Handler exists but is not implemented."
              << std::endl;
}

void DropLootHandler::handle(InPacket &recv) const {
    int8_t mode = recv.read_byte();
    int32_t oid = recv.read_int();
    bool meso = recv.read_bool();
    int32_t itemid = recv.read_int();
    int32_t owner = recv.read_int();
    int8_t pickuptype = recv.read_byte();
    Point<int16_t> dropto = recv.read_point();

    int32_t dropper = recv.read_int();

    Point<int16_t> dropfrom;
    int16_t serverdelay = 0;

    if (mode != 2) {
        dropfrom = recv.read_point();

        serverdelay = recv.read_short();
    } else {
        dropfrom = dropto;
    }

    if (!meso) {
        recv.skip(8);
    }

    bool playerdrop = !recv.read_bool();
    int8_t affixcount = 0;

    if (!meso && recv.available()) {
        affixcount = recv.read_byte();
    }

    // The sound belongs to the item being thrown out. Mode 2 is an item that has been lying on
    // this map all along and is only now being shown to whoever just walked in, so playing it made
    // coming back to a map with unlooted drops on it clatter as though every one of them had just
    // fallen; mode 3 is one that never lands at all.
    bool playsound = mode == 0 || mode == 1;

    // Everything a mob leaves behind reaches the client before the packet that kills it, and the
    // death itself waits for the blow that caused it, so the loot has to wait for that too. Drops
    // the player itself threw (mode 2, and anything flagged as a player drop) still land right
    // away.
    int16_t delay = 0;

    if (mode != 2 && !playerdrop) {
        // The server echoes back the swing length of the blow that killed the mob and holds that
        // mob's death for the same time, so this is the wait the loot has to match. For a death the
        // server worked out on its own - a script, a dot - it says nothing here, and the local
        // countdown for the blow still coming for that mob is the only thing to go on. Both are
        // already in the milliseconds the loot is held for, so nothing converts between them.
        int32_t millis
            = std::max(static_cast<int32_t>(serverdelay),
                       Stage::get().get_mobs().pending_hit(dropper));

        delay = Constants::DROP_DELAY
                + std::min(millis,
                           static_cast<int32_t>(INT16_MAX - Constants::DROP_DELAY));
    }

    // The meso-magnet buff collects a mob's mesos without a manual grab, but only the killer's:
    // the server hands drops to the mob's highest damager, and in a party the owner field is the
    // party id, so attribution falls back to the client's own damage ledger. The server settles
    // the loot after the kill packet, so MapMobs keeps the death verdict for those late drops.
    int32_t playercid = Stage::get().get_player().get_oid();
    bool autocollect = meso && !playerdrop
        && (owner == playercid
            || Stage::get().get_mobs().is_top_damager(dropper, playercid));

    Stage::get().get_drops().spawn({ oid,
                                     itemid,
                                     meso,
                                     owner,
                                     dropfrom,
                                     dropto,
                                     pickuptype,
                                     mode,
                                     playerdrop,
                                     playsound,
                                     delay,
                                     autocollect,
                                     affixcount });
}

void RemoveLootHandler::handle(InPacket &recv) const {
    int8_t mode = recv.read_byte();
    int32_t oid = recv.read_int();

    if (mode == 4) {
        // Exploded meso (PacketCreator.removeExplodedMesoFromMap): byte 4, oid, short delay.
        // It carries no picker; the icon vanishes once the explosion delay runs out.
        const int16_t delay = recv.read_short();
        Stage::get().get_drops().remove_exploded(oid, delay);
        return;
    }

    std::optional<std::reference_wrapper<PhysicsObject>> looter = {};
    std::optional<Point<int16_t>> pet_target = {};

    if (mode > 1) {
        int32_t cid = recv.read_int();

        if (recv.length() > 0) {
            const uint8_t slot = recv.read_ubyte();
            if (auto character = Stage::get().get_character(cid)) {
                const auto &pets = character->get().get_pets();
                if (slot < pets.size() && pets[slot].get_itemid()) {
                    pet_target = pets[slot].get_position();
                }
            }
        } else if (auto character = Stage::get().get_character(cid)) {
            looter = character->get().get_phobj();
        }

        if (Stage::get().is_player(cid)) {
            Sound(Sound::Name::PICKUP).play();
        }
    }

    Stage::get().get_drops().remove(oid, mode, looter ? &looter->get() : nullptr,
                                    pet_target);
}

void SpawnMistHandler::handle(InPacket &recv) const {
    // Layout per the server's PacketCreator.spawnMist:
    //   int oid, int type, int owner, int skill, byte level, short delay,
    //   int left, int top, int right, int bottom, int reserved.
    const int32_t oid = recv.read_int();
    recv.skip(4);  // mist type: 0 mob, 1 poison, 2 smoke screen, 4 recovery
    const int32_t owner_cid = recv.read_int();
    const int32_t skillid = recv.read_int();
    recv.skip(1);  // skill level
    recv.skip(2);  // skill delay
    const int32_t left = recv.read_int();
    const int32_t top = recv.read_int();
    const int32_t right = recv.read_int();
    const int32_t bottom = recv.read_int();
    recv.skip(4);  // reserved

    Stage::get().get_mists().spawn(std::make_unique<Mist>(
        oid,
        owner_cid,
        skillid,
        Rectangle<int16_t>(static_cast<int16_t>(left),
                           static_cast<int16_t>(right),
                           static_cast<int16_t>(top),
                           static_cast<int16_t>(bottom))));
}

void RemoveMistHandler::handle(InPacket &recv) const {
    const int32_t oid = recv.read_int();

    Stage::get().get_mists().remove(oid);
}

void HitReactorHandler::handle(InPacket &recv) const {
    int32_t oid = recv.read_int();
    int8_t state = recv.read_byte();
    Point<int16_t> point = recv.read_point();
    int8_t stance =
        recv.read_byte();  // TODO: When is this different than state?
    recv.skip(2);          // TODO: Unused
    recv.skip(1);          // "frame" delay but this is in the WZ file?

    Stage::get().get_reactors().trigger(oid, state);
}

void SpawnReactorHandler::handle(InPacket &recv) const {
    int32_t oid = recv.read_int();
    int32_t rid = recv.read_int();
    int8_t state = recv.read_byte();
    Point<int16_t> point = recv.read_point();

    // TODO: Unused, Check this!
    // uint16_t fhid = recv.read_short();
    // recv.read_byte()

    Stage::get().get_reactors().spawn({ oid, rid, state, point });
}

void RemoveReactorHandler::handle(InPacket &recv) const {
    int32_t oid = recv.read_int();
    int8_t state = recv.read_byte();
    Point<int16_t> point = recv.read_point();

    Stage::get().get_reactors().remove(oid, state, point);
}

void SpawnSummonHandler::handle(InPacket &recv) const {
    // Layout per the server's PacketCreator.spawnSummon:
    //   int owner, int oid, int skill, byte 0x0A, byte level, pos, byte stance,
    //   short 0, byte movementType, bool canAttack, bool !animated.
    int32_t owner_cid = recv.read_int();
    int32_t oid = recv.read_int();
    int32_t skill_id = recv.read_int();
    recv.skip(1);  // constant 0x0A (v83)
    int8_t skill_level = recv.read_byte();
    Point<int16_t> position = recv.read_point();
    recv.skip(1);  // stance (bMoveAction & foothold); the client picks its own
    recv.skip(2);  // reserved short
    int8_t movement_type = recv.read_byte();
    bool can_attack = recv.read_bool();
    bool not_animated = recv.read_bool();

    Stage::get().get_summons().spawn(
        { oid,
          owner_cid,
          skill_id,
          skill_level,
          movement_type,
          can_attack,
          !not_animated,
          position });
}

void RemoveSummonHandler::handle(InPacket &recv) const {
    recv.skip(4);  // owner id
    int32_t oid = recv.read_int();
    int8_t animation = recv.read_byte();  // 4 = animated removal, 1 = instant

    Stage::get().get_summons().remove(oid, animation == 4);
}

void MoveSummonHandler::handle(InPacket &recv) const {
    recv.skip(4);  // owner cid
    int32_t oid = recv.read_int();
    Point<int16_t> position = recv.read_point();
    std::vector<Movement> movements = parse_movement_fragments(recv);

    Stage::get().get_summons().send_movement(oid, position, std::move(movements));
}

void SummonAttackHandler::handle(InPacket &recv) const {
    recv.skip(4);  // owner cid
    int32_t oid = recv.read_int();
    recv.skip(1);  // char level
    int8_t direction = recv.read_byte();
    uint8_t count = recv.read_ubyte();

    std::vector<std::tuple<int32_t, int32_t, Point<int16_t>>> targets;
    targets.reserve(count);
    for (uint8_t i = 0; i < count; ++i) {
        int32_t mob_oid = recv.read_int();
        recv.skip(1);  // "who knows"
        int32_t damage = recv.read_int();
        Point<int16_t> mob_pos = Stage::get().get_mobs().get_mob_position(mob_oid);
        targets.emplace_back(mob_oid, damage, mob_pos);
    }

    Stage::get().get_summons().show_attack(oid, direction, targets);
}

void ThrowGrenadeHandler::handle(InPacket &recv) const {
    int32_t cid = recv.read_int();
    int32_t x = recv.read_int();
    int32_t y = recv.read_int();
    int32_t keyDown = recv.read_int();
    int32_t skill = recv.read_int();
    int32_t level = recv.read_int();

    Stage::get().get_combat().show_remote_bomb(
        cid,
        Point<int16_t>(static_cast<int16_t>(x), static_cast<int16_t>(y)),
        skill,
        keyDown,
        level);
}

void ContiStateHandler::handle(InPacket &recv) const {
    uint8_t state = recv.read_ubyte();
    recv.skip(1);
    Stage::get().set_ship_docked(state == 1);
}

void ContiMoveHandler::handle(InPacket &recv) const {
    uint8_t type = recv.read_ubyte();

    if (type == 10) {
        uint8_t state = recv.read_ubyte();
        Stage::get().set_crog_ship_visible(state == 4);
    }
}
}  // namespace ms