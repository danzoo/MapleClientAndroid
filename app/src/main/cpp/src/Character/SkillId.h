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

namespace ms::SkillId {
enum Id : uint32_t {
    // Beginner
    FOLLOW_THE_LEAD = 8,
    ANGEL_BLESSING = 12,
    THREE_SNAILS = 1000,
    HEAL = 1001,
    FEATHER = 1002,
    LEGENDARY_SPIRIT = 1003,
    MONSTER_RIDER = 1004,
    ECHO_OF_THE_HERO = 1005,

    // Swordman
    IMPROVED_HP_RECOVERY = 1000000,
    IMPROVED_MAX_HP = 1000001,
    IMPROVED_LADDER_RECOVERY = 1000002,
    IRON_BODY = 1001003,
    POWER_STRIKE = 1001004,
    SLASH_BLAST = 1001005,

    // Fighter
    SWORD_MASTERY_FIGHTER = 10000,
    AXE_MASTERY = 1100001,
    SWORD_FA_FIGHTER = 10003,
    AXE_FA = 1100003,
    SWORD_BOOSTER_FIGHTER = 11004,
    AXE_BOOSTER = 1101005,
    RAGE = 1101006,
    POWER_GUARD_FIGHTER = 11007,

    // Crusader
    IMPROVED_MP_RECOVERY_CRUSADER = 10001,
    SHIELD_MASTERY = 10002,
    SWORD_PANIC = 1111003,
    AXE_PANIC = 1111004,
    SWORD_COMA = 1111005,
    AXE_COMA = 1111006,
    SHOUT = 1111008,

    // Hero
    ADVANCED_COMBO_ATTACK = 1120003,
    ACHILLES_HERO = 10004,
    GUARDIAN_HERO = 10005,
    RUSH_HERO = 11006,
    BRANDISH = 1121008,

    // Page
    SWORD_MASTERY_PAGE = 10000,
    BW_MASTERY = 1200001,
    SWORD_FA_PAGE = 10003,
    BW_FA = 1200003,
    SWORD_BOOSTER_PAGE = 11004,
    BW_BOOSTER = 1201005,
    THREATEN = 1201006,
    POWER_GUARD_PAGE = 11007,

    // White Knight
    CHARGE = 1211002,

    // Paladin
    ACHILLES_PALADIN = 10004,
    GUARDIAN_PALADIN = 10005,
    ADVANCED_CHARGE = 1220010,
    RUSH_PALADIN = 11006,
    BLAST = 1221009,
    HEAVENS_HAMMER = 1221011,

    // Spearman
    SPEAR_MASTERY = 1300000,
    PA_MASTERY = 1300001,
    SPEAR_FA = 1300002,
    PA_FA = 1300003,
    SPEAR_BOOSTER = 1301004,
    PA_BOOSTER = 1301005,
    IRON_WILL = 1301006,
    HYPER_BODY = 1301007,

    // Dragon Knight
    DRAGON_BUSTER = 1311001,
    DRAGON_FURY = 1311002,
    PA_BUSTER = 1311003,
    PA_FURY = 1311004,
    SACRIFICE = 1311005,
    DRAGONS_ROAR = 1311006,

    // Dark Knight
    ACHILLES_DK = 10004,
    BERSERK = 1320006,
    BEHOLDER_HEAL = 1320008,
    BEHOLDER_BUFF = 1320009,
    RUSH_DK = 11006,
    BEHOLDER = 1321007,

    // Magician
    IMPROVE_HP_RECOVERY = 2000000,
    IMPROVE_MAX_HP = 2000001,
    MAGIC_GUARD = 2001002,
    MAGIC_ARMOR = 2001003,
    ENERGY_BOLT = 2001004,
    MAGIC_CLAW = 2001005,

    // F/P Mage
    MP_EATER_FP = 20000,
    MEDITATION_FP = 21002,
    TELEPORT_FP = 21003,
    SLOW_FP = 21005,
    FIRE_ARROW = 2101004,
    POISON_BREATH = 2101005,

    // F/P Archmage
    PARTIAL_RESISTANCE_FP = 2110000,
    ELEMENT_AMPLIFICATION_FP = 20001,
    EXPLOSION = 2111002,
    POISON_MIST = 2111003,
    SEAL_FP = 21006,
    SPELL_BOOSTER_FP = 21008,
    ELEMENT_COMPOSITION_FP = 2111006,

    // TODO: ?
    FIRE_DEMON = 2121003,
    ELQUINES = 2121005,
    PARALYZE = 2121006,
    METEOR_SHOWER = 2121007,

    // I/L Mage
    IL_TELEPORT = 21003,

    // I/L Archmage
    IFRIT = 2221005,

    // Priest
    PRIEST_TELEPORT = 21003,

    // Bishop
    BAHAMUT = 2321003,

    // Bowman
    BOW_MASTERY = 3100000,
    CROSSBOW_MASTERY = 3200000,
    EYE_OF_AMAZON = 3000002,
    ARROW_BLOW = 3001004,
    DOUBLE_SHOT = 3001005,
    POWER_KNOCKBACK_BOW = 3101003,
    ARROW_BOMB = 3101005,
    MORTAL_BLOW_BOW = 30001,
    FIRE_SHOT = 3111003,
    ARROW_RAIN = 3111004,
    STRAFE_BOW = 31007,
    DRAGON_PULSE_BOW = 31004,
    HURRICANE = 3121004,
    POWER_KNOCKBACK_CROSSBOW = 3201003,
    IRON_ARROW = 31006,
    MORTAL_BLOW_CROSSBOW = 30001,
    ICE_SHOT = 3211003,
    ARROW_ERUPTION = 3211004,
    STRAFE_CROSSBOW = 31007,
    PIERCING_ARROW = 31006,
    DRAGON_PULSE_CROSSBOW = 31004,
    SNIPE = 3221007,
    FROST_PREY = 3221005,

    // Assassin
    CLAW_MASTERY = 4100000,

    // Hermit
    AVENGER = 4111005,
    FLASH_JUMP = 4111006,

    // Night Lord
    TRIPLE_THROW = 4121007,

    // Bandit
    DAGGER_MASTERY = 4200000,
    MESO_EXPLOSION = 4211006,

    // Pirate
    KNUCKLE_MASTERY = 5100001,
    GUN_MASTERY = 5200000
};

// Teleport skills: the mage Teleport line moves the player a WZ `range` distance
// along the facing direction. Flash Jump is a projectile-style leap, not an
// instant teleport, and is excluded here.
constexpr bool is_teleport_skill(int32_t id) {
    switch (id) {
        case TELEPORT_FP:     // 21003, shared by 快速移动 across mage/priest jobs
            return true;
        default:
            return false;
    }
}

// Booster skills: each accepts a specific weapon family (1H and 2H where applicable).
// The WZ `weapon` field is absent for these, so the mapping lives here to gate use
// in both the client can_use check and the server SpecialMoveHandler.
constexpr bool is_booster_skill(int32_t id) {
    switch (id) {
        case SWORD_BOOSTER_FIGHTER:   // 11004, shared sword booster (Fighter/Page)
        case AXE_BOOSTER:             // 1101005
        case BW_BOOSTER:              // 1201005
        case SPEAR_BOOSTER:           // 1301004
        case PA_BOOSTER:              // 1301005
        case SPELL_BOOSTER_FP:        // 21008, shared spell booster (F/P and I/L)
        case 3101002:                 // Bow Booster
        case 3201002:                 // Crossbow Booster
        case 4101003:                 // Claw Booster
        case 4201002:                 // Dagger Booster
        case 5101006:                 // Knuckler Booster
        case 5201003:                 // Gun Booster
            return true;
        default:
            return false;
    }
}

// Legacy bow/crossbow action rules are not encoded in Skill.wz's jump stat (a buff bonus).
constexpr bool bow_melee(int32_t id) {
    return id == POWER_KNOCKBACK_BOW || id == POWER_KNOCKBACK_CROSSBOW;
}

constexpr bool bow_requires_ground(int32_t id) {
    switch (id) {
        case 0:
        case ARROW_BLOW:
        case DOUBLE_SHOT:
        case ARROW_BOMB:
        case FIRE_SHOT:
        case ARROW_RAIN:
        case STRAFE_BOW:          // 31007, shared by both bow/crossbow strafe
        case DRAGON_PULSE_BOW:    // 31004, shared by both dragon pulse skills
        case HURRICANE:
        case IRON_ARROW:          // 31006, shared by Iron Arrow / Piercing Arrow
        case ICE_SHOT:
        case ARROW_ERUPTION:
        case SNIPE: return true;
        // Period discussions distinguish jump-shot timing from starting an attack airborne;
        // only Power Knockback is identified as an airborne exception, not Rain/Eruption.
        // Buffs, summons and unrelated skills must not inherit the equipped bow's restriction.
        default: return false;
    }
}

constexpr bool bow_has_minimum_range(int32_t id) {
    switch (id) {
        case 0:
        case ARROW_BLOW:
        case DOUBLE_SHOT:
        case ARROW_BOMB:
        case FIRE_SHOT:
        case STRAFE_BOW:          // 31007, shared strafe
        case HURRICANE:
        case IRON_ARROW:          // 31006, shared by Iron Arrow / Piercing Arrow
        case ICE_SHOT:
        case SNIPE: return true;
        // Knockback/area attacks and Dragon Pulse remain usable against nearby mobs.
        default: return false;
    }
}

// Skills whose hit strip / flight distance must also grow with 远程箭 (3000002).
// Plain shots get this bonus in Player::prepare_attack; these skills override the
// range there, so Skill::apply_stats re-applies it after their own range is set.
constexpr bool uses_bow_range_bonus(int32_t id) {
    switch (id) {
        case ARROW_BLOW:        // 3001004
        case DOUBLE_SHOT:       // 3001005
        case ARROW_BOMB:        // 3101005
        case IRON_ARROW:        // 31006
        case FIRE_SHOT:         // 3111003
        case STRAFE_BOW:        // 31007
        case ICE_SHOT:          // 3211003
        case DRAGON_PULSE_BOW:  // 31004
        case HURRICANE:         // 3121004
        case SNIPE:             // 3221007
            return true;
        default: return false;
    }
}

// Skills whose WZ lt/rb is a blast rectangle centred on the arrow's first victim rather
// than a hit strip anchored on the player. Combat first picks the nearest mob in the normal
// bow strip, anchors the lt/rb box at that mob's body centre, then adds every living mob
// inside it to the same attack packet. Target selection stays client-authoritative; the
// server only validates the resulting mob count.
constexpr bool is_ltrb_blast(int32_t id) {
    switch (id) {
        case ARROW_BOMB:  // 3101005 爆炸箭
        case FIRE_SHOT:   // 3111003 烈火箭
        case ICE_SHOT:    // 3211003 寒冰箭
            return true;
        default: return false;
    }
}

// One straight arrow instead of one aimed arrow per victim: it keeps flying parallel to
// the firing line and strikes every mob it passes, in path order. 31006 shares Iron Arrow
// (Crossbowman) and Piercing Arrow (Marksman); 31004 shares Dragon Pulse for bow/crossbow.
constexpr bool is_piercing_projectile(int32_t id) {
    return id == IRON_ARROW || id == DRAGON_PULSE_BOW;
}

// Dragon Pulse (31004) is the same straight piercing shot, but every victim it passes
// is dragged along the flight line to the far end of the arrow's reach.
constexpr bool pushes_pierced_victims(int32_t id) {
    return id == DRAGON_PULSE_BOW;
}
}  // namespace ms::SkillId
