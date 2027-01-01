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
    COMBO = 1111002,

    // Hero
    ADVANCED_COMBO_ATTACK = 1120003,
    ACHILLES_HERO = 10004,
    GUARDIAN_HERO = 10005,
    RUSH_HERO = 11006,
    BRANDISH = 1121008,
    ENRAGE = 1121010,

    // Page
    SWORD_MASTERY_PAGE = 10000,
    BW_MASTERY = 1200001,
    SWORD_FA_PAGE = 10003,
    SWORD_BOOSTER_PAGE = 11004,
    BW_BOOSTER = 1201005,
    THREATEN = 1201006,
    POWER_GUARD_PAGE = 11007,

    // White Knight
    CHARGE = 1211002,
    SWORD_FIRE_CHARGE = 1211003,
    BW_FIRE_CHARGE = 1211004,
    SWORD_ICE_CHARGE = 1211005,
    BW_ICE_CHARGE = 1211006,
    SWORD_LIT_CHARGE = 1211007,
    BW_LIT_CHARGE = 1211008,

    // Paladin
    ACHILLES_PALADIN = 10004,
    GUARDIAN_PALADIN = 10005,
    ADVANCED_CHARGE = 1220010,
    RUSH_PALADIN = 11006,
    BLAST = 1221009,
    HEAVENS_HAMMER = 1221011,
    SWORD_HOLY_CHARGE = 1221003,
    BW_HOLY_CHARGE = 1221004,

    // Spearman
    SPEAR_MASTERY = 1300000,
    PA_MASTERY = 1300001,
    SPEAR_FA = 1300002,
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
    DRAGON_BLOOD = 1311008,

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
    COLD_BEAM = 2201004,
    THUNDERBOLT = 2201005,
    ICE_STRIKE = 2211002,
    THUNDER_SPEAR = 2211003,
    ELEMENT_COMPOSITION = 2211006,

    // I/L Archmage
    ICE_DEMON = 2221003,
    IFRIT = 2221005,
    CHAIN_LIGHTNING = 2221006,
    BLIZZARD = 2221007,

    // Priest
    PRIEST_TELEPORT = 21003,
    CLERIC_HEAL = 2301002,
    INVINCIBLE = 2301003,
    BLESS = 2301004,
    HOLY_ARROW = 2301005,
    HOLY_SYMBOL = 2311003,
    SHINING_RAY = 2311004,
    SUMMON_DRAGON = 2311006,

    // Bishop
    BAHAMUT = 2321003,
    HOLY_SHIELD = 2321005,
    ANGEL_RAY = 2321007,
    GENESIS = 2321008,

    // Bowman
    BLESSING_OF_AMAZON = 3000000,
    CRITICAL_SHOT = 3000001,
    WIND_WALK = 30000,
    BOW_MASTERY = 3100000,
    BOW_FA = 3100001,
    BOW_EXPERT = 3120005,
    CROSSBOW_MASTERY = 3200000,
    CROSSBOW_FA = 3200001,
    MARKSMAN_BOOST = 3220004,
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
    PHOENIX = 3121006,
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
    FOCUS = 3001003,
    BOW_BOOSTER = 3101002,
    SILVER_HAWK = 3111005,
    HAMSTRING = 3121007,
    CONCENTRATE = 3121008,
    CROSSBOW_BOOSTER = 3201002,
    GOLDEN_EAGLE = 3211005,
    BLIND = 3221006,

    // Rogue
    NIMBLE_BODY = 4000000,
    KEEN_EYES = 4000001,
    DOUBLE_THROW = 4001344,
    DARK_SIGHT = 4001003,
    DOUBLE_STAB = 4001334,

    // Assassin
    CLAW_MASTERY = 4100000,
    CRITICAL_THROW = 4100001,
    CLAW_BOOSTER = 4101003,
    DRAIN = 4101005,

    // Hermit
    SHADOW_PARTNER = 4111002,
    SHADOW_WEB = 4111003,
    AVENGER = 4111005,
    FLASH_JUMP = 4111006,
    MESO_UP = 4111001,

    // Night Lord
    TRIPLE_THROW = 4121007,
    SHADOW_STARS = 4121006,
    NINJA_STORM = 4121008,
    SHADOW_SHIFTER = 40002,  // 假动作, shared by 412/422 (4.img)
    TAUNT = 41003,  // 挑衅, shared by 412/422 (4.img)

    // Bandit
    DAGGER_MASTERY = 4200000,
    MESO_EXPLOSION = 4211006,
    DAGGER_BOOSTER = 4201002,
    STEAL = 4201004,
    SAVAGE_BLOW = 4201005,
    ASSAULTER = 4211002,
    PICKPOCKET = 4211003,
    BAND_OF_THIEVES = 4211004,
    MESO_GUARD = 4211005,

    // Chief Bandit
    SHIELD_MASTERY_BANDIT = 4210000,
    ASSASSINATE = 4221001,
    SMOKE_SCREEN = 4221006,
    BOOMERANG_STEP = 4221007,

    // Pirate
    QUICK_MOTION = 5000000,
    KNUCKLE_MASTERY = 5100001,
    GUN_MASTERY = 5200000,
    DASH = 5001005,
    FLASH_FIST = 5001001,
    SOMERSAULT_KICK = 5001002,
    DOUBLE_SHOT_PIRATE = 5001003,

    // Brawler
    BACK_SPIN_BLOW = 5101002,
    DOUBLE_UPPERCUT = 5101003,
    CORKSCREW_BLOW = 5101004,
    KNUCKLER_BOOSTER = 5101006,
    OAK_BARREL = 5101007,

    // Marauder
    ENERGY_CHARGE = 5110001,
    ENERGY_BLAST = 5111002,
    ENERGY_DRAIN = 5111004,
    TRANSFORMATION = 5111005,
    SHOCKWAVE = 5111006,

    // Buccaneer
    DRAGON_STRIKE = 5121001,
    ENERGY_ORB = 5121002,
    SUPER_TRANSFORMATION = 5121003,
    DEMOLITION = 5121004,
    SNATCH = 5121005,
    BARRAGE = 5121007,
    SPEED_INFUSION = 5121009,

    // Gunslinger
    INVISIBLE_SHOT = 5201001,
    GRENADE = 5201002,
    GUN_BOOSTER = 5201003,
    BLANK_SHOT = 5201004,
    WINGS = 5201005,
    RECOIL_SHOT = 5201006,

    // Outlaw
    BURST_FIRE = 5210000,
    OCTOPUS = 5211001,
    GAVIOTA = 5211002,
    FLAME_THROWER = 5211004,
    ICE_SPLITTER = 5211005,
    HOMING_BEACON = 5211006,

    // Corsair
    WRATH_OF_THE_OCTOPI = 5220002,
    AERIAL_STRIKE = 5221003,
    RAPID_FIRE = 5221004,
    BATTLE_SHIP = 5221006,
    BATTLESHIP_CANNON = 5221007,
    BATTLESHIP_TORPEDO = 5221008,

    // Shared skills migrated into 1.img..5.img / 666.img (5-digit ids).
    STANCE = 11002,             // 稳如泰山
    BIG_BANG = 21001,           // 创世之破
    MANA_REFLECTION = 21004,    // 魔法反击
    // Not plain INFINITY: <cmath> defines that as a macro, which would rewrite this name.
    INFINITY_BUFF = 21007,      // 终极无限
    PUPPET = 31002,             // 替身术
    SHARP_EYES = 31003,         // 火眼晶晶
    SOUL_ARROW = 31005,         // 无形箭
    NINJA_AMBUSH = 41004,       // 忍者伏击
    HASTE = 41005,              // 轻功
    MAPLE_WARRIOR = 66601,      // 冒险岛勇士, one node shared by every class
    HEROS_WILL = 66602,         // 勇士的意志, one node shared by every class

    // 超能力者 (SuperGM) test skills. They reuse the names of the regular skills above,
    // so the suffix keeps them distinct in this one flat namespace.
    HASTE_SUPERGM = 9101001,        // 轻功(超级)
    HOLY_SYMBOL_SUPERGM = 9101002,  // 圣化之力
    BLESS_SUPERGM = 9101003,        // 祝福
    HIDE_SUPERGM = 9101004,         // 隐身
    HYPER_BODY_SUPERGM = 9101008    // 神圣之火
};

// 治疗术 (2301002) is a recovery skill rather than a player buff, so it carries no
// BUFF flag, but it still has to be castable while hanging on a rope or ladder.
constexpr bool casts_while_climbing(int32_t id) {
    return id == CLERIC_HEAL;
}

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

// Double Throw fires two stars from one action, but the weapon's attack ("fu") sound is
// armed once per cast from the afterimage's first frame, so the client replays it for the
// second star's release.
constexpr bool repeats_attack_sound_per_projectile(int32_t id) {
    return id == DOUBLE_THROW;
}

// Skills that keep the equipped weapon's swing sound even though they ship their own
// Sound/Skill.img `Use` sample: for these the weapon's attack sound is part of how the
// skill sounds, not a leftover from a plain swing. Every other skill is carried by its
// `Use` sample alone (see SkillData::has_cast_sound).
// Add further skills here when play testing shows they need the same treatment.
constexpr bool keeps_weapon_swing_with_cast_sound(int32_t id) {
    switch (id) {
        case POWER_STRIKE:  // 1001004 强力攻击, swings the equipped weapon itself
        case SLASH_BLAST:   // 1001005 群体攻击, swings the equipped weapon itself
        case DOUBLE_THROW:  // 4001344 双飞斩, two stars, one "fu" per star
            return true;
        default:
            return false;
    }
}

// Legacy bow/crossbow action rules are not encoded in Skill.wz's jump stat (a buff bonus).
constexpr bool bow_melee(int32_t id) {
    return id == POWER_KNOCKBACK_BOW || id == POWER_KNOCKBACK_CROSSBOW;
}

// Skills that swing the equipped weapon even though their Skill.wz entry carries no
// afterimage subtree of its own. They draw the weapon's own afterimage instead of hiding it.
constexpr bool draws_weapon_afterimage(int32_t id) {
    return bow_melee(id) || id == POWER_STRIKE || id == SLASH_BLAST;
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

// Mage skills cannot start an airborne cast in v83: with the character off the ground
// the key does nothing. The plain staff swing is not listed here.
constexpr bool mage_requires_ground(int32_t id) {
    switch (id) {
        case ENERGY_BOLT:            // 2001004 魔法弹
        case MAGIC_CLAW:             // 2001005 魔法双击
        case FIRE_ARROW:             // 2101004 火焰箭
        case POISON_BREATH:          // 2101005 毒雾术
        case 2201004:                // 冰冻术
        case 2201005:                // 雷电术
        case 2301005:                // 圣箭术
        case EXPLOSION:              // 2111002 末日烈焰
        case POISON_MIST:            // 2111003 致命毒雾
        case ELEMENT_COMPOSITION_FP: // 2111006 火毒合击
        case 2211003:                // 落雷枪
        case 2211006:                // 冰雷合击
        case 2311004:                // 圣光
        case 2311005:                // 巫毒术
        case FIRE_DEMON:             // 2121003 火凤球
        case ICE_DEMON:              // 2221003 冰凤球
        case PARALYZE:               // 2121006 连环爆破
        case CHAIN_LIGHTNING:        // 2221006 链环闪电
        case 2221007:                // 落霜冰破
        case 2321008:                // 圣光普照
        case METEOR_SHOWER: return true; // 2121007 天降落星
        default: return false;
    }
}

// 投弹攻击 plants the bomb at the caster's feet, so it can only be cast standing on a
// platform: an airborne cast would drop the bomb in mid-air.
constexpr bool bomb_requires_ground(int32_t id) {
    return id == 5201002;
}

// 突进 (11006) is a grounded dash: it only exists while standing on a platform.
constexpr bool rush_requires_ground(int32_t id) {
    return id == RUSH_HERO;
}

// 金钱炸弹 (4211006) kneels the caster down (action prone2) over the mesos on the floor,
// so it can only be cast while standing on the ground.
constexpr bool meso_explosion_requires_ground(int32_t id) {
    return id == MESO_EXPLOSION;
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

// A star cannot be thrown at a mob the character is standing on; like the bow's minimum
// range, the attack key degrades to a claw swing instead.
constexpr bool claw_has_minimum_range(int32_t id) {
    switch (id) {
        case 0:
        case DOUBLE_THROW:  // 4001344
        case 4101005:       // 生命吸收 (Drain)
        case AVENGER:       // 4111005
        case TRIPLE_THROW:  // 4121007
            return true;
        default: return false;
    }
}

// A bullet cannot leave at a mob the character is standing on either; a gun swings instead
// of firing. Grenade, Blank Shot, Homing Beacon and Air Strike remain exempt.
constexpr bool gun_has_minimum_range(int32_t id) {
    switch (id) {
        case 0:
        case DOUBLE_SHOT_PIRATE:  // 5001003 双弹射击
        case BURST_FIRE:          // 5210000 三连射杀, the form 5001003 casts through once learnt
        case 5201001:  // 快枪手 (Double Shot)
        case RECOIL_SHOT:  // 5201006 激退射杀
        case 5211004:  // 烈焰喷射 (Flamethrower)
        case 5211005:  // 寒冰喷射 (Ice Splitter)
        case 5221004:  // 金属风暴 (Rapid Fire)
        case 5221007:  // 急速射 (Battleship Cannon)
        case 5221008:  // 重量炮击 (Battleship Torpedo)
            return true;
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

// 武装 (5221006) mounts the battleship item; the server names its riding buff
// with that item id, so the buff list icon and cancel packet map back to the skill.
constexpr int32_t BATTLE_SHIP_ITEM = 1932000;

constexpr int32_t buff_icon_source(int32_t sourceid) {
    return sourceid == BATTLE_SHIP_ITEM ? BATTLE_SHIP : sourceid;
}

// 急速射 (5221007) and 重量炮击 (5221008) only exist while riding the battleship.
constexpr bool requires_battleship(int32_t id) {
    return id == BATTLESHIP_CANNON || id == BATTLESHIP_TORPEDO;
}

// 碎石乱击 (5111006) is only usable while 超人变形 (Transformation / Super Transformation)
// is active.
constexpr bool requires_transformation(int32_t id) {
    return id == SHOCKWAVE;
}

// 金手指 (5121004) and 索命 (5121005) only exist during 超级变身 (Super Transformation),
// not the regular 超人变身.
constexpr bool requires_super_transformation(int32_t id) {
    switch (id) {
        case DEMOLITION:
        case SNATCH:
            return true;
        default: return false;
    }
}

// Locked out while the regular 超人变身 (Transformation) is active. 三连射杀 is included
// because 双弹射击 (5001003) casts through its node once learnt.
constexpr bool forbidden_during_transformation(int32_t id) {
    switch (id) {
        case DOUBLE_SHOT_PIRATE:
        case BURST_FIRE:
        case OAK_BARREL:
        case DEMOLITION:
        case SNATCH:
            return true;
        default: return false;
    }
}

// 能量爆破 (5111002), 能量耗转 (5111004) and 超能量 (5121002) only exist while
// 能量获得 (5110001) is fully charged.
constexpr bool requires_energy_charge(int32_t id) {
    switch (id) {
        case ENERGY_BLAST:
        case ENERGY_DRAIN:
        case ENERGY_ORB:
            return true;
        default: return false;
    }
}

// Skills usable while the battleship is out, matching the 武装 skill description:
// 武装, 投弹攻击, 速射, 烈焰喷射, 寒冰喷射, 海鸥空袭, 章鱼炮台, 冒险岛勇士,
// 勇士的意志, plus 急速射/重量炮击 which the skills themselves require.
constexpr bool battleship_allows(int32_t id) {
    switch (id) {
        case BATTLE_SHIP:
        case GRENADE:             // 5201002 投弹攻击
        case GUN_BOOSTER:         // 5201003 速射
        case BATTLESHIP_CANNON:   // 5221007 急速射
        case BATTLESHIP_TORPEDO:  // 5221008 重量炮击
        case FLAME_THROWER:       // 5211004 烈焰喷射
        case ICE_SPLITTER:        // 5211005 寒冰喷射
        case GAVIOTA:             // 5211002 海鸥空袭
        case OCTOPUS:             // 5211001 章鱼炮台
        case MAPLE_WARRIOR:       // 66601 冒险岛勇士
        case HEROS_WILL:          // 66602 勇士的意志
            return true;
        default: return false;
    }
}

// Skills whose hit strip / flight distance must also grow with 鹰眼 (4000001).
// Plain throwing-star shots get the bonus in Player::prepare_attack; these skills
// override the range there, so Skill::apply_stats re-applies it after their range
// is set. Kept in sync with the claw half of Skill::ranged_range_bonus.
constexpr bool uses_claw_range_bonus(int32_t id) {
    switch (id) {
        case DOUBLE_THROW:  // 4001344
        case 4101005:       // 生命吸收 (Drain)
        case AVENGER:       // 4111005
        case TRIPLE_THROW:  // 4121007
        case TAUNT:         // 41003 挑衅
            return true;
        default: return false;
    }
}

// 快枪手 (5201001) fires a scatter instead of a bullet: its damage resolves on the strike
// frame against every mob inside its lt/rb box, and no projectile is ever spawned for it.
constexpr bool is_shotgun(int32_t id) {
    return id == INVISIBLE_SHOT;
}

// 烈焰喷射 (5211004) / 寒冰喷射 (5211005) spray a stream from the gun instead of firing a
// projectile: damage resolves on the cast against the lt/rb box, with no bullet in either
// the on-foot or battleship state.
constexpr bool is_stream_spray(int32_t id) {
    return id == FLAME_THROWER || id == ICE_SPLITTER;
}

// 地毯式空袭 (5221003) calls in an aerial bombing run: the bombs fall from the sky over the
// lt/rb box, so the gun never fires and no bullet is spawned for it.
constexpr bool is_aerial_strike(int32_t id) {
    return id == AERIAL_STRIKE;
}

// 忍者冲击 (4121008): a close-range spin around the caster. Its WZ lt/rb is the hit box,
// `range` is the knockback push distance in pixels (not a reach multiplier), `prop` the push
// chance and `time` the stun duration in seconds. It throws no star and fires no projectile.
constexpr bool is_ninja_storm(int32_t id) {
    return id == NINJA_STORM;
}

// 箭雨 (3111004) / 箭之爆发 (3211004) cover the whole attack box with falling/erupting
// arrows: the bow does not also fire a projectile on cast. 忍者冲击 likewise resolves on
// the cast and spawns no projectile.
constexpr bool fires_no_projectile(int32_t id) {
    return id == ARROW_RAIN || id == ARROW_ERUPTION || is_ninja_storm(id);
}

// 挑衅 (41003) throws the skill's own show-card at the mobs instead of a throwing star.
// It is a ranged claw strike with no ammunition requirement, and the server consumes none.
constexpr bool needs_no_ammo(int32_t id) {
    return id == TAUNT;
}

// The shell 蜗牛投掷术 (1000) throws at each skill level. The skill is a close-range attack
// in the protocol, so the server's echo always carries projectile 0 and the receiving client
// has to resolve the shell from the skill level, the same way the caster does.
constexpr int32_t three_snails_bullet(int32_t level) {
    switch (level) {
        case 1: return 4000019;
        case 2: return 4000000;
        case 3: return 4000016;
        default: return 0;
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
        case 5201002:     // 投弹攻击 Grenade: WZ special is the blast, hit/0 the chain blast
            return true;
        default: return false;
    }
}

// 投弹攻击 is a planted bomb rather than a thrown one: the cast lies the character down,
// drops a fuse bomb at the caster's feet and the blast - damage packet included - goes off
// when the WZ `bomb/fuse` timer ends. Combat owns the timer; the packet is sent then.
constexpr bool is_placed_bomb(int32_t id) {
    return id == 5201002;
}

// Skills whose damage packet carries the 4-byte charge time right after the skill id.
// The server's parseDamage reads that integer unconditionally for these ids, so it must be
// written even for a zero-length hold. These are exactly the skills shipping a `keydown`
// node with `prepare/time` 0 (hold-to-charge); Hurricane / Rapid Fire also carry `keydown`
// but their prepare timer marks them as hold-to-repeat and their extra bytes differ.
constexpr bool expects_charge_int(int32_t id) {
    switch (id) {
        case 21001:    // 创世之破 Big Bang (shared id)
        case 5101004:  // 贯骨击 Corkscrew Blow
        case 5201002:  // 投弹攻击 Grenade
            return true;
        default: return false;
    }
}

// Hold-to-repeat skills: pressing the key starts the WZ `prepare` charge-up and the
// `keydown` loop keeps firing shots until the key is released, then `keydownend` plays.
// 5221004 金属风暴 (Rapid Fire) and 3121004 暴风箭雨 (Hurricane) share this WZ shape.
constexpr bool is_hold_repeat_skill(int32_t id) {
    return id == RAPID_FIRE || id == HURRICANE;
}

// Blast skills the server lets damage up to 15 mobs regardless of WZ mobCount (the
// AbstractDealDamageHandler whitelist). Grenade is not on that list, so its blast targets
// have to stay within the skill's own mobCount or the server flags the attack.
constexpr bool blast_hits_mobcount(int32_t id) {
    return id == 5201002;
}

// Sky-fall ultimates whose WZ `tile` animations are complete impact sequences (the shard or
// beam is already high above the anchor on the first frames). They are spawned on the
// platforms inside the skill's lt/rb box at cast time instead of being replayed on every
// victim, so the shower covers the whole damage area rather than following each mob.
constexpr bool is_sky_fall_barrage(int32_t id) {
    switch (id) {
        case METEOR_SHOWER:  // 2121007 天降落星
        case 2221007:        // 落霜冰破
        case 2321008:        // 圣光普照
            return true;
        default: return false;
    }
}

// 箭雨 (3111004): the WZ `special` node is only the falling arrow art plus count/start/
// interval/fall/duration/x/y. Unlike the sky-fall ultimates it has no `tile` impacts or
// ground flames; the arrows themselves rain across the skill's attack box and linger for
// `duration` after each `fall`.
constexpr bool is_arrow_rain(int32_t id) {
    return id == ARROW_RAIN;
}

// 箭之爆发 (3211004): the WZ `special` arrow erupts upward from the ground under every
// victim it hits. `special/y` is negative (the rise distance above the feet), unlike
// 箭雨's positive spawn height above the caster.
constexpr bool is_arrow_eruption(int32_t id) {
    return id == ARROW_ERUPTION;
}

// Skills that shake the whole screen on their impact frame: Dragon's Roar, the sky-fall
// ultimates and the aerial bombing run. Shared by the local cast and remote attack echoes.
constexpr bool shakes_screen(int32_t id) {
    return id == DRAGONS_ROAR || is_sky_fall_barrage(id) || is_aerial_strike(id);
}

// One straight projectile instead of one aimed projectile per victim: it keeps flying parallel
// to the firing line and strikes every mob it passes, in path order. 31006 shares Iron Arrow
// (Crossbowman) and Piercing Arrow (Marksman); 31004 shares Dragon Pulse for bow/crossbow. The
// archmage demon orbs (2121003/2221003) fly the same way through every selected mob, as does
// Avenger's single star through its mobCount targets.
constexpr bool is_piercing_projectile(int32_t id) {
    switch (id) {
        case IRON_ARROW:
        case DRAGON_PULSE_BOW:
        case AVENGER:
        case FIRE_DEMON:
        case ICE_DEMON:
            return true;
        default:
            return false;
    }
}

// Only the arrow-like piercing shots move their hit flash onto the flight line. The demon orbs
// keep the WZ per-mob hit effect anchored on the victim, where it reads as a pillar around it.
constexpr bool pierces_on_arrow_line(int32_t id) {
    return id == IRON_ARROW || id == DRAGON_PULSE_BOW;
}

// Dragon Pulse (31004) is the same straight piercing shot, but every victim it passes
// is dragged along the flight line to the far end of the arrow's reach.
constexpr bool pushes_pierced_victims(int32_t id) {
    return id == DRAGON_PULSE_BOW;
}

// Chain Lightning (2221006) fires one bolt at the nearest mob in the cast strip, then
// continues from that victim to the nearest other mobs around it. Combat picks the
// first target normally and extends the list mob by mob; each hop draws its own bolt.
constexpr bool is_chain_lightning(int32_t id) {
    return id == CHAIN_LIGHTNING;
}

// Fire skills whose hits leave the monster red-hot. The server's POISON status is only the
// burn clock: the client shows the per-second drain and tints the mob while it ticks. Ice
// Demon carries POISON as well, but its visual is the freeze.
constexpr bool is_burn_skill(int32_t id) {
    switch (id) {
        case EXPLOSION:       // 2111002 爆炸
        case FIRE_DEMON:      // 2121003 火凤球
        case FIRE_ARROW:      // 2101004 火焰箭
        case METEOR_SHOWER:   // 2121007 天降落星
        case IFRIT:           // 2221005 火魔兽
        case FIRE_SHOT:       // 3111003 烈火箭
        case PHOENIX:         // 3121006 火凤凰
        case FLAME_THROWER:   // 5211004 烈焰喷射
            return true;
        default: return false;
    }
}
}  // namespace ms::SkillId
