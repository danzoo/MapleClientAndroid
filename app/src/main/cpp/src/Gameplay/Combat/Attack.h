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
#include <unordered_map>
#include <vector>

#include "../Template/Rectangle.h"

namespace ms {
// Where a skill's hit sprite is placed on the mob it struck.
struct HitFlash {
    enum class Mode {
        // WZ `hit/0/pos`: the victim's own anchor (head or feet, per the skill image).
        Pose,
        // A piercing shot's flight line: the flash sits at that world y, centred on the body.
        ArrowLine,
        // Exactly on the world point a projectile stopped at, so the shot's last drawn frame
        // and the flash share one position.
        Impact,
    };

    Mode mode = Mode::Pose;
    // ArrowLine: world y of the flight line. Impact: the projectile's stop point.
    Point<int16_t> point;
};

struct Attack {
    enum Type { CLOSE, RANGED, MAGIC };

    enum DamageType { DMG_WEAPON, DMG_MAGIC, DMG_FIXED };

    Type type = Type::CLOSE;
    DamageType damagetype = DamageType::DMG_WEAPON;

    double mindamage = 1.0;
    double maxdamage = 1.0;
    float critical = 0.0f;
    // Multiplier applied to a damage line when it crits; 1.5 is the 150% base.
    float critdamage = 1.5f;
    float ignoredef = 0.0f;
    int32_t matk = 0;
    int32_t accuracy = 0;
    int32_t fixdamage = 0;
    uint16_t playerlevel = 1;

    uint8_t hitcount = 0;
    uint8_t mobcount = 0;
    uint8_t speed = 0;
    uint8_t stance = 0;
    int32_t skill = 0;
    // Caster's level in that skill; read by damage formulas that scale with it (暗影之网).
    int32_t skilllevel = 0;
    int32_t bullet = 0;

    // Hold-to-charge skills: the held time (already capped to the skill's charge time), the
    // resulting 0..1 fraction, and the impact-centred blast box after the charge scaling.
    // blast_range stays empty for attacks that are not explosions.
    int32_t charge = 0;
    float charge_fraction = 0.0f;
    Rectangle<int16_t> blast_range;

    // All attacks originate at the character's physical foot position.
    Point<int16_t> origin;
    Rectangle<int16_t> range;
    float hrange = 1.0f;
    // Preserve explicit IMG/afterimage rectangles; unspecified ranges use a cone.
    bool preserve_rectangular_range = false;
    bool toleft = false;
    // Where an unaimed projectile of this attack dies: the far edge of the hit strip the attack
    // actually uses - a skill's own lt/rb from the img, or the straight-shot strip, which the
    // 远程箭 bonus pushes out. 0 for attacks that fly nothing.
    int16_t shootdistance = 0;
    // The swung weapon's push, straight from its img (knockback points). 0 unless a bow or
    // crossbow is the one swinging - those files carry the key and nothing else's do.
    uint8_t knockback = 0;
    // Percent chance to force the knockback reaction even when the victim's `pushed`
    // threshold is above the damage; Power Knockback reads it from the skill's `prop`.
    uint8_t knockback_chance = 0;
};

// an attack coming from a mob
struct MobAttack {
    Attack::Type type = Attack::Type::CLOSE;
    int32_t watk = 0;
    int32_t matk = 0;
    int32_t mobid = 0;
    int32_t oid = 0;
    Point<int16_t> origin;
    bool valid = false;
    // Terrain damage, which always puts a climber back on the ground.
    bool trap = false;
    // A mob's active skill attack rather than body contact. Reserved: no mob skill currently
    // deals damage through this struct (MobCombat::apply_move only animates); when one does,
    // it must set this flag - a skill hit knocks a rope climber off in any state.
    bool skill = false;
    // Attacker's accuracy and level, read so Player::damage can roll the v0.83 physical dodge.
    int32_t accuracy = 0;
    int16_t level = 0;
    // Zero-based attack slot when this is an active mob attack; -1 for body contact/traps.
    int8_t index = -1;

    // Create a mob attack for touch damage.
    MobAttack(int32_t watk,
              Point<int16_t> origin,
              int32_t mobid,
              int32_t oid,
              bool trap = false,
              bool skill = false,
              int32_t accuracy = 0,
              int16_t level = 0) :
        type(Attack::Type::CLOSE),
        watk(watk),
        mobid(mobid),
        oid(oid),
        origin(origin),
        valid(true),
        trap(trap),
        skill(skill),
        accuracy(accuracy),
        level(level) {}

    MobAttack() : valid(false) {}

    explicit operator bool() const { return valid; }
};

// result of a mob's attack
struct MobAttackResult {
    int32_t damage;
    int32_t mobid;
    int32_t oid;
    uint8_t direction;
    int8_t index;

    MobAttackResult(const MobAttack &attack,
                    int32_t damage,
                    uint8_t direction) :
        damage(damage),
        mobid(attack.mobid),
        oid(attack.oid),
        direction(direction),
        index(attack.index) {}
};

// result of a player's attack
struct AttackResult {
    AttackResult(const Attack &attack) {
        type = attack.type;
        hitcount = attack.hitcount;
        skill = attack.skill;
        speed = attack.speed;
        stance = attack.stance;
        bullet = attack.bullet;
        toleft = attack.toleft;
        shootdistance = attack.shootdistance;
        knockback = attack.knockback;
        knockback_chance = attack.knockback_chance;
        charge = attack.charge;
        charge_fraction = attack.charge_fraction;
    }

    AttackResult() = default;

    Attack::Type type;
    int32_t attacker = 0;
    uint8_t mobcount = 0;
    uint8_t hitcount = 1;
    int32_t skill = 0;
    int32_t charge = 0;
    // 0..1 share of a hold-to-charge attack; 0 for every aimed or echoed attack.
    float charge_fraction = 0.0f;
    int32_t bullet = 0;
    uint8_t level = 0;
    uint8_t display = 0;
    uint8_t stance = 0;
    uint8_t speed = 0;
    bool toleft = false;
    int16_t shootdistance = 0;
    uint8_t knockback = 0;
    uint8_t knockback_chance = 0;
    std::unordered_map<int32_t, std::vector<std::pair<int32_t, bool>>>
        damage_lines;
    // Where each attacked mob actually stood when the blow was worked out. The server never
    // learns this on its own - nothing here reports mob movement - so without it the server
    // computes range, aggro and drop positions around the spot the mob spawned at.
    std::unordered_map<int32_t, Point<int16_t>> target_positions;
    // Chain Lightning: victims in the order the bolt visits them, first target included.
    // Echoed packets carry no chain order, so Combat rebuilds it there.
    std::vector<int32_t> chain_targets;
    // 金钱炸弹 (4211006): map object ids of the mesos this cast detonates, in explosion order.
    // Only the local cast carries them; the server broadcasts the damage alone.
    std::vector<int32_t> exploded_mesos;
    // Impact-centred lt/rb skills (Arrow Bomb / Inferno / Blizzard): body centre of the mob
    // the arrow lands on. The client anchors its WZ lt/rb blast rectangle here; target
    // selection and packet damage stay client-authoritative.
    Point<int16_t> blast_position;
    // Milliseconds until this attack actually lands, reported to the server so it can hold back
    // the mob's death and its loot until then instead of killing it mid-swing.
    uint16_t hitdelay = 0;
    int32_t first_oid = 0;
    int32_t last_oid = 0;
};

// an attack coming from a user
struct AttackUser {
    int32_t skill_level;
    uint16_t level;
    bool second_weapon;
    bool flip;
    // The attacker's feet when the attack was extracted. The hit flash rides on the
    // hand-height line above this point, the same line aimed projectiles fly on.
    Point<int16_t> origin;
    // The attacker had a full Energy Charge (5110001) gauge when the blow was drawn;
    // a plain swing then carries the skill's `hit` impact flash on each victim.
    bool energy_charged;
    // Index of this damage line within the victim's list for the cast (0 = first blow).
    uint8_t hit_index = 0;
    // Caster's real attack speed, for scaling multi-hit hit-effect timelines to the action.
    float attack_speed = 1.0f;
    // Nonzero gives this blow's hit animation its own key on the victim, so several
    // projectiles of one throw can each play an independent hit sprite. 0 keeps the
    // shared EFFECT_KEY_HIT (a fresh blow restarts the previous sprite).
    uint32_t hit_effect_key = 0;
};
}  // namespace ms