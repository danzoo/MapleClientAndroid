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

#include "../Gameplay/Combat/Attack.h"
#include "../OutPacket.h"

#include "../../Character/SkillId.h"

namespace ms {
// Notifies the server of an attack. The opcode is determined by the attack
// type. Attack::CLOSE = CLOSE_ATTACK(44) Attack::RANGED = RANGED_ATTACK(45)
// Attack::MAGIC = MAGIC_ATTACK(46)
class AttackPacket : public OutPacket {
public:
    AttackPacket(const AttackResult &attack) :
        OutPacket(opcodefor(attack.type)) {
        skip(1);

        write_byte((attack.mobcount << 4) | attack.hitcount);
        write_int(attack.skill);

        // The server's damage parser reads a charge-time integer right after the skill id
        // for these skills unconditionally, so it has to be present even for a 0 ms hold.
        if (SkillId::expects_charge_int(attack.skill)) {
            write_int(attack.charge);
        }

        skip(8);

        write_byte(attack.display);
        write_byte(attack.toleft);
        write_byte(attack.stance);

        skip(1);

        write_byte(attack.speed);

        if (attack.type == Attack::Type::RANGED) {
            skip(1);
            write_byte(attack.toleft);
            skip(7);
            if (attack.skill == 3121004 || attack.skill == 31006
                || attack.skill == 13111002 || attack.skill == 5221004) {
                // The server's ranged parser expects this extra field for held/charged shots.
                skip(4);
            }
        } else {
            skip(4);
        }

        if (attack.skill == SkillId::Id::MESO_EXPLOSION) {
            // The server parses Meso Explosion on its own (parseMesoExplosion): every target
            // carries its own damage-line byte instead of the shared hit count, and the
            // packet ends with the exploded meso oids and the attack delay.
            for (const auto &damage_to_mob : attack.damage_lines) {
                write_int(damage_to_mob.first);
                skip(4);

                auto position_it = attack.target_positions.find(damage_to_mob.first);
                Point<int16_t> position =
                    position_it != attack.target_positions.end()
                        ? position_it->second
                        : Point<int16_t>(0, 0);

                write_point(position);
                write_point(position);

                const auto &lines = damage_to_mob.second;
                write_byte(static_cast<uint8_t>(lines.size()));
                for (const auto &single_damage : lines) {
                    write_int(single_damage.first);
                }

                skip(4);
            }

            skip(4);
            write_byte(static_cast<uint8_t>(attack.exploded_mesos.size()));
            for (int32_t meso_oid : attack.exploded_mesos) {
                write_int(meso_oid);
                skip(1);
            }
            // attack.hitdelay carries the caster's scaled strike delay for this skill.
            write_short(static_cast<int16_t>(attack.hitdelay));
            return;
        }

        for (const auto &damage_to_mob : attack.damage_lines) {
            write_int(damage_to_mob.first);

            skip(4);

            // Where the mob stood when the blow was worked out, reported twice: the server has
            // no idea where its mobs got to, and everything it derives from the attack - range,
            // aggro, where the loot lands - is measured from here.
            auto position_it = attack.target_positions.find(damage_to_mob.first);
            Point<int16_t> position =
                position_it != attack.target_positions.end()
                    ? position_it->second
                    : Point<int16_t>(0, 0);

            write_point(position);
            write_point(position);

            // How long this attack takes to land. The server holds the mob's death and everything
            // it drops for this many milliseconds; the 14 bytes above are the two target positions
            // plus this short.
            write_short(static_cast<int16_t>(attack.hitdelay));

            for (const auto &single_damage : damage_to_mob.second) {
                write_int(single_damage.first);
                // TODO: Add critical here
            }

            skip(4);
        }
    }

private:
    static OutPacket::Opcode opcodefor(Attack::Type type) {
        switch (type) {
            case Attack::Type::CLOSE: return OutPacket::Opcode::CLOSE_ATTACK;
            case Attack::Type::RANGED: return OutPacket::Opcode::RANGED_ATTACK;
            default: return OutPacket::Opcode::MAGIC_ATTACK;
        }
    }
};

// Tells the server that the player took damage.
// Opcode: TAKE_DAMAGE(48)
class TakeDamagePacket : public OutPacket {
public:
    enum From : int8_t { TOUCH = -1, TRAP = -2 };

    TakeDamagePacket(int8_t from,
                     uint8_t element,
                     int32_t damage,
                     int32_t mobid,
                     int32_t oid,
                     uint8_t direction) :
        OutPacket(OutPacket::Opcode::TAKE_DAMAGE) {
        write_time();
        write_byte(from);
        write_byte(element);
        write_int(damage);
        write_int(mobid);
        write_int(oid);
        write_byte(direction);
    }

    // From mob attack result.
    TakeDamagePacket(const MobAttackResult &result, From from) :
        TakeDamagePacket(from,
                         0,
                         result.damage,
                         result.mobid,
                         result.oid,
                         result.direction) {}

    TakeDamagePacket(const MobAttackResult &result, int8_t from) :
        TakeDamagePacket(from,
                         0,
                         result.damage,
                         result.mobid,
                         result.oid,
                         result.direction) {}
};

// Packet which notifies the server of a skill usage.
// Opcode: USE_SKILL(91)
class UseSkillPacket : public OutPacket {
public:
    UseSkillPacket(int32_t skillid, int32_t level) :
        OutPacket(OutPacket::Opcode::USE_SKILL) {
        write_time();
        write_int(skillid);
        write_byte(static_cast<uint8_t>(level));

        // If monster magnet : some more bytes

        if (skillid % 10000000 == 1004) {
            skip(2);  // TODO: No idea what this could be
        }

        // TODO: A point (4 bytes) could be added at the end
    }

    // Summon variant: the server spawns the special map object only when USE_SKILL
    // carries a five-byte tail (x short, y short, facing byte), which it reads as
    // `p.available() == 5` after the skill header. Append it at the cast position.
    UseSkillPacket(int32_t skillid, int32_t level, Point<int16_t> position, bool facing_left) :
        OutPacket(OutPacket::Opcode::USE_SKILL) {
        write_time();
        write_int(skillid);
        write_byte(static_cast<uint8_t>(level));
        write_point(position);
        write_byte(facing_left ? 1 : 0);
    }
};

// Notifies the server that this player planted a 投弹攻击 bomb. The server rebroadcasts it
// to the players around as THROW_GRENADE, so they can draw the same bomb; the fuse rides in
// the keyDown field the echo carries.
// Opcode: GRENADE_EFFECT(109)
class GrenadeEffectPacket : public OutPacket {
public:
    GrenadeEffectPacket(Point<int16_t> position, int32_t fuse_ms, int32_t skillid) :
        OutPacket(OutPacket::Opcode::GRENADE_EFFECT) {
        write_int(position.x());
        write_int(position.y());
        write_int(fuse_ms);
        write_int(skillid);
    }
};
}  // namespace ms