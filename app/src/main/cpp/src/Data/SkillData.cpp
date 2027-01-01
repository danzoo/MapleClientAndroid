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
#include "SkillData.h"

#include <imgwz/wz.hpp>

#include "../Character/SkillId.h"
#include "../Character/SkillLookup.h"
#include "StringHandling.h"

namespace ms {
SkillData::SkillData(int32_t id) {
    /// Locate sources
    std::string strid = skill_lookup::string_id(id);
    std::string jobid = skill_lookup::img_stem(id);
    img::node src = img::wz::skill[jobid + ".img"]["skill"][strid];
    img::node strsrc = img::wz::string["Skill.img"][strid];
    passive_ = (id % 10000) / 1000 == 0;
    flags_ = flags_of(id);
    // A skill that carries a `summon` animation node spawns a special map object; the
    // server reads the cast position only for these, so the client must send it.
    if (src["summon"].size() > 0) {
        flags_ |= SUMMON;
    }

    // Load icons
    icons_ = { src["icon"], src["iconDisabled"], src["iconMouseOver"] };
    icon_level_ = src["iconLevel"].get_integer(0);
    if (icon_level_ > 0) {
        high_icons_ = { src["iconHigh"], src["iconHighDisabled"], src["iconHighMouseOver"] };
    }

    // Load strings
    name_ = std::string(strsrc["name"]);
    desc_ = std::string(strsrc["desc"]);

    for (int level = 1; img::node sub = strsrc["h" + std::to_string(level)];
         level++) {
        levels_.emplace(level, sub);
    }

    /// Load stats
    img::node levelsrc = src["level"];

    for (const auto &sub : levelsrc) {
        float damage = (float)sub["damage"] / 100;
        if (id == SkillId::ARROW_BOMB &&
            sub["damage"].data_type() == img::node::type::none) {
            // 3101005 的 WZ 没有 damage 节点，攻击力百分比写在 x（72%~130%）。
            // 取 x/100 作为技能倍率，基数仍是人物当前攻击力：
            // Skill::apply_stats 里 attack.mindamage/maxdamage *= stats.damage，
            // 与其他攻击技能走同一条「当前攻击力 x 技能倍率」公式，不写固定伤害。
            damage = (float)sub["x"] / 100;
        }
        int32_t matk = sub["mad"];
        int32_t fixdamage = sub["fixdamage"];
        int32_t mastery = sub["mastery"];
        uint8_t attackcount = (uint8_t)sub["attackCount"].get_integer(1);
        uint8_t mobcount = (uint8_t)sub["mobCount"].get_integer(1);
        uint8_t bulletcount = (uint8_t)sub["bulletCount"].get_integer(1);
        int16_t bulletcost =
            (int16_t)sub["bulletConsume"].get_integer(is_attack() ? bulletcount : 0);
        int32_t hpcost = sub["hpCon"];
        int32_t mpcost = sub["mpCon"];
        int32_t hp = sub["hp"].get_integer(0);
        float chance = (float)sub["prop"].get_real(100.0) / 100;
        float critical = 0.0f;
        float ignoredef = 0.0f;
        float hrange = (float)sub["range"].get_real(100.0) / 100;
        // 忍者冲击's `range` is not a reach multiplier; its hit box comes entirely from the
        // level lt/rb rectangle, and its push target is that box's edge.
        const bool ninja_storm = SkillId::is_ninja_storm(id);
        if (ninja_storm) {
            hrange = 1.0f;
        }
        Rectangle<int16_t> range = sub;
        // For Teleport skills the same `range` node is the horizontal displacement in
        // pixels, not a ranged-attack multiplier. Read it as an integer distance.
        int32_t teleport_range = SkillId::is_teleport_skill(id)
            ? static_cast<int32_t>(sub["range"].get_integer(0))
            : 0;
        // 激退射杀's `range` is likewise its backward hop distance in pixels.
        int32_t recoil_range = id == SkillId::RECOIL_SHOT
            ? static_cast<int32_t>(sub["range"].get_integer(0))
            : 0;
        int32_t item_con = sub["itemCon"].get_integer(0);
        int32_t item_con_no = sub["itemConNo"].get_integer(0);
        int32_t x = sub["x"].get_integer(0);
        int32_t y = sub["y"].get_integer(0);
        int32_t level = string_conversion::or_default<int32_t>(sub.name(), -1);

        stats_.emplace(std::piecewise_construct,
                       std::forward_as_tuple(level),
                       std::forward_as_tuple(damage,
                                             matk,
                                             fixdamage,
                                             mastery,
                                             attackcount,
                                             mobcount,
                                             bulletcount,
                                             bulletcost,
                                             hpcost,
                                             mpcost,
                                             hp,
                                             chance,
                                             critical,
                                             ignoredef,
                                             hrange,
                                             range,
                                             teleport_range,
                                             recoil_range,
                                             item_con,
                                             item_con_no,
                                             x,
                                             y));
    }

    element_ = std::string(src["elemAttr"]);

    if (jobid == "900" || jobid == "910") {
        req_weapon_ = Weapon::Type::NONE;
        req_weapon_alt_ = Weapon::Type::NONE;
    } else if (SkillId::is_booster_skill(id)) {
        // Booster skills have no `weapon` node in the WZ data; map them to the
        // weapon family they apply to. Both 1H and 2H variants are accepted
        // where they exist (standard MapleStory behavior).
        switch (id) {
            case SkillId::SWORD_BOOSTER_FIGHTER:
                req_weapon_ = Weapon::Type::SWORD_1H;
                req_weapon_alt_ = Weapon::Type::SWORD_2H;
                break;
            case SkillId::AXE_BOOSTER:
                req_weapon_ = Weapon::Type::AXE_1H;
                req_weapon_alt_ = Weapon::Type::AXE_2H;
                break;
            case SkillId::BW_BOOSTER:
                req_weapon_ = Weapon::Type::MACE_1H;
                req_weapon_alt_ = Weapon::Type::MACE_2H;
                break;
            case SkillId::SPEAR_BOOSTER:
                req_weapon_ = Weapon::Type::SPEAR;
                req_weapon_alt_ = Weapon::Type::NONE;
                break;
            case SkillId::PA_BOOSTER:
                req_weapon_ = Weapon::Type::POLEARM;
                req_weapon_alt_ = Weapon::Type::NONE;
                break;
            case SkillId::SPELL_BOOSTER_FP:  // 21008, shared spell booster
                req_weapon_ = Weapon::Type::WAND;
                req_weapon_alt_ = Weapon::Type::STAFF;
                break;
            case 3101002:  // Bow Booster
                req_weapon_ = Weapon::Type::BOW;
                req_weapon_alt_ = Weapon::Type::NONE;
                break;
            case 3201002:  // Crossbow Booster
                req_weapon_ = Weapon::Type::CROSSBOW;
                req_weapon_alt_ = Weapon::Type::NONE;
                break;
            case 4101003:  // Claw Booster
                req_weapon_ = Weapon::Type::CLAW;
                req_weapon_alt_ = Weapon::Type::NONE;
                break;
            case 4201002:  // Dagger Booster
                req_weapon_ = Weapon::Type::DAGGER;
                req_weapon_alt_ = Weapon::Type::NONE;
                break;
            case 5101006:  // Knuckler Booster
                req_weapon_ = Weapon::Type::KNUCKLE;
                req_weapon_alt_ = Weapon::Type::NONE;
                break;
            case 5201003:  // Gun Booster
                req_weapon_ = Weapon::Type::GUN;
                req_weapon_alt_ = Weapon::Type::NONE;
                break;
            default:
                req_weapon_ = Weapon::Type::NONE;
                req_weapon_alt_ = Weapon::Type::NONE;
                break;
        }
    } else {
        // 5001003 (Double Shot) names its node "weapon " with a trailing space, unlike
        // every other skill, so accept both spellings.
        img::node weapon_node = src["weapon"];
        if (weapon_node.data_type() != img::node::type::integer) {
            weapon_node = src["weapon "];
        }

        req_weapon_ = Weapon::by_value(100 + (int32_t)weapon_node);
        req_weapon_alt_ = Weapon::Type::NONE;

        // `weapon` can only name one type. `weapon2` is an optional WZ node that
        // grants any number of additional weapons, so skills can be opened up
        // purely from data. It is either a single int or a sub-tree of ints;
        // values use the same numbering as `weapon` (45=bow, 46=crossbow, ...),
        // i.e. Weapon::Type minus 100. Unknown/0 values map to NONE and are
        // ignored, so a missing node needs no special case.
        img::node extra = src["weapon2"];
        if (extra.size() > 0) {
            for (const auto &entry : extra) {
                Weapon::Type type =
                    Weapon::by_value(100 + (int32_t)entry.get_integer());
                if (type != Weapon::Type::NONE) {
                    extra_weapons_.push_back(type);
                }
            }
        } else if (extra.data_type() == img::node::type::integer) {
            Weapon::Type type =
                Weapon::by_value(100 + (int32_t)extra.get_integer());
            if (type != Weapon::Type::NONE) {
                extra_weapons_.push_back(type);
            }
        }
    }

    master_level_ = static_cast<int32_t>(stats_.size());
    invisible_ = src["invisible"].get_bool();
    // Generic opt-in from WZ data: no per-skill id checks in the combat code.
    hit_on_mob_ = src["hitOnMob"].get_bool();
    // A skill that ships its own cast sample is audible on its own; one without any falls
    // back to the weapon's swing sound rather than casting in silence.
    has_cast_sound_ =
        img::wz::sound["Skill.img"][strid]["Use"].data_type()
        == img::node::type::audio;

    /// Load required skills
    img::node reqsrc = src["req"];

    for (const auto &sub : reqsrc) {
        int32_t skillid =
            string_conversion::or_default<int32_t>(sub.name(), -1);
        int32_t reqlv = sub.get_integer();

        req_skills_.emplace(skillid, reqlv);
    }
}

int32_t SkillData::flags_of(int32_t id) const {
    static const std::unordered_map<int32_t, int32_t> skill_flags = {
        // Beginner
        { SkillId::THREE_SNAILS, ATTACK },
        // Warrior
        { SkillId::POWER_STRIKE, ATTACK },
        { SkillId::SLASH_BLAST, ATTACK },
        // Fighter
        // Page
        // Crusader
        { SkillId::SWORD_PANIC, ATTACK },
        { SkillId::AXE_PANIC, ATTACK },
        { SkillId::SWORD_COMA, ATTACK },
        { SkillId::AXE_COMA, ATTACK },
        // Hero
        { SkillId::RUSH_HERO, ATTACK },
        { SkillId::BRANDISH, ATTACK },
        // Page
        // White Knight
        { SkillId::CHARGE, ATTACK },
        // Paladin
        { SkillId::RUSH_PALADIN, ATTACK },
        { SkillId::BLAST, ATTACK },
        { SkillId::HEAVENS_HAMMER, ATTACK },
        // Spearman
        // Dragon Knight
        { SkillId::DRAGON_BUSTER, ATTACK },
        { SkillId::DRAGON_FURY, ATTACK },
        { SkillId::PA_BUSTER, ATTACK },
        { SkillId::PA_FURY, ATTACK },
        { SkillId::SACRIFICE, ATTACK },
        { SkillId::DRAGONS_ROAR, ATTACK },
        // Dark Knight
        { SkillId::RUSH_DK, ATTACK },
        // Mage
        { SkillId::ENERGY_BOLT, ATTACK | RANGED },
        { SkillId::MAGIC_CLAW, ATTACK | RANGED },
        // Bowman
        { SkillId::ARROW_BLOW, ATTACK | RANGED },
        { SkillId::DOUBLE_SHOT, ATTACK | RANGED },
        // F/P Mage
        // 21005 缓速术 and 21006 封印术 are monster debuffs with no damage: they go through
        // USE_SKILL so the server's StatEffect puts SPEED / SEAL on the mobs in their lt/rb box.
        // Marking them as attacks made the client send damage packets the skills cannot produce.
        { SkillId::FIRE_ARROW, ATTACK | RANGED },
        { SkillId::POISON_BREATH, ATTACK | RANGED },
        // F/P ArchMage
        { SkillId::EXPLOSION, ATTACK },
        { SkillId::POISON_MIST, ATTACK | RANGED },
        { SkillId::ELEMENT_COMPOSITION_FP, ATTACK | RANGED },
        //
        { SkillId::FIRE_DEMON, ATTACK },
        { SkillId::PARALYZE, ATTACK | RANGED },
        { SkillId::METEOR_SHOWER, ATTACK },
        // 其余职业的攻击技能按技能 id 直接列出（权威分类来自服务端 constants/skills）。
        // 只收录真正走攻击结算的主动技；带 damage 节点的 buff（精神力、属性_charge_、
        // 斗气集中、祝福）与召唤兽/变身/纯 debuff 一律不在此表，仍走 UseSkill 发包。
        // Crusader
        { SkillId::SHOUT, ATTACK },                  // 虎咆哮
        // F/P Archmage
        { SkillId::BIG_BANG, ATTACK | RANGED },         // 创世之破
        // I/L Wizard
        { SkillId::COLD_BEAM, ATTACK | RANGED },         // 冰冻术
        { SkillId::THUNDERBOLT, ATTACK | RANGED },         // 雷电术
        // I/L Mage
        { SkillId::ICE_STRIKE, ATTACK | RANGED },         // 冰咆哮
        { SkillId::THUNDER_SPEAR, ATTACK | RANGED },         // 落雷枪
        { SkillId::ELEMENT_COMPOSITION, ATTACK | RANGED },         // 冰雷合击
        // I/L Archmage
        { SkillId::BIG_BANG, ATTACK | RANGED },         // 创世之破
        { SkillId::ICE_DEMON, ATTACK | RANGED },         // 冰凤球
        { SkillId::CHAIN_LIGHTNING, ATTACK | RANGED },         // 链环闪电
        { SkillId::BLIZZARD, ATTACK | RANGED },         // 落霜冰破
        // Cleric
        { SkillId::HOLY_ARROW, ATTACK | RANGED },         // 圣箭术
        // Priest
        { SkillId::SHINING_RAY, ATTACK | RANGED },         // 圣光
        // Bishop
        { SkillId::BIG_BANG, ATTACK | RANGED },         // 创世之破
        { SkillId::ANGEL_RAY, ATTACK | RANGED },         // 光芒飞箭
        { SkillId::GENESIS, ATTACK | RANGED },         // 圣光普照
        // Hunter
        { SkillId::POWER_KNOCKBACK_BOW, ATTACK }, // 强弓：近战击退，不是射箭
        { SkillId::ARROW_BOMB, ATTACK | RANGED },         // 爆炸箭
        // Ranger
        { SkillId::FIRE_SHOT, ATTACK | RANGED },         // 烈火箭
        { SkillId::ARROW_RAIN, ATTACK | RANGED },         // 箭雨
        { SkillId::STRAFE_BOW, ATTACK | RANGED },         // 箭扫射
        // Bowmaster
        { SkillId::DRAGON_PULSE_BOW, ATTACK | RANGED },         // 飞龙冲击波
        { SkillId::HURRICANE, ATTACK | RANGED },         // 暴风箭雨
        // Crossbowman
        { SkillId::POWER_KNOCKBACK_CROSSBOW, ATTACK }, // 强弩：近战击退
        { SkillId::IRON_ARROW, ATTACK | RANGED },         // 穿透箭
        // Sniper
        { SkillId::ICE_SHOT, ATTACK | RANGED },         // 寒冰箭
        { SkillId::ARROW_ERUPTION, ATTACK | RANGED },         // 升龙弩
        { SkillId::STRAFE_BOW, ATTACK | RANGED },         // 箭扫射
        // Marksman
        { SkillId::IRON_ARROW, ATTACK | RANGED },         // 穿透箭
        { SkillId::DRAGON_PULSE_BOW, ATTACK | RANGED },         // 飞龙冲击波
        { SkillId::SNIPE, ATTACK | RANGED },         // 一击要害
        // Rogue
        { SkillId::DOUBLE_STAB, ATTACK },                  // 二连击
        { SkillId::DOUBLE_THROW, ATTACK | RANGED },         // 双飞斩
        // Assassin
        { SkillId::DRAIN, ATTACK | RANGED },         // 生命吸收
        // Hermit
        { SkillId::SHADOW_WEB, ATTACK }, // 暗影之网
        { SkillId::AVENGER, ATTACK | RANGED }, // 吸血镖
        // Night Lord
        { SkillId::NINJA_AMBUSH, ATTACK | RANGED },         // 忍者伏击
        { SkillId::TAUNT, ATTACK | RANGED }, // 挑衅
        { SkillId::NINJA_STORM, ATTACK },         // 忍者冲击
        { SkillId::TRIPLE_THROW, ATTACK | RANGED }, // 三飞杀
        // Bandit
        { SkillId::STEAL, ATTACK },                  // 神通术
        { SkillId::SAVAGE_BLOW, ATTACK },                  // 回旋斩
        // Chief Bandit
        { SkillId::ASSAULTER, ATTACK },                  // 落叶斩
        { SkillId::BAND_OF_THIEVES, ATTACK },                  // 分身术
        { SkillId::MESO_EXPLOSION, ATTACK },                  // 金钱炸弹
        // Shadower
        { SkillId::ASSASSINATE, ATTACK },                  // 暗杀
        { SkillId::NINJA_AMBUSH, ATTACK },                  // 忍者伏击
        { SkillId::BOOMERANG_STEP, ATTACK },                  // 一出双击
        // Pirate
        { SkillId::FLASH_FIST, ATTACK },                  // 百裂拳
        { SkillId::SOMERSAULT_KICK, ATTACK },                  // 半月踢
        { SkillId::DOUBLE_SHOT_PIRATE, ATTACK | RANGED },         // 双弹射击
        // Brawler
        { SkillId::BACK_SPIN_BLOW, ATTACK },                  // 回马
        { SkillId::DOUBLE_UPPERCUT, ATTACK },                  // 升龙连击
        { SkillId::CORKSCREW_BLOW, ATTACK },                  // 贯骨击
        // Marauder
        { SkillId::ENERGY_BLAST, ATTACK },                  // 能量爆破
        { SkillId::ENERGY_DRAIN, ATTACK },                  // 能量耗转
        { SkillId::SHOCKWAVE, ATTACK },                  // 碎石乱击
        // Buccaneer
        { SkillId::DRAGON_STRIKE, ATTACK },                  // 潜龙出渊
        { SkillId::ENERGY_ORB, ATTACK },                  // 超能量
        { SkillId::DEMOLITION, ATTACK },                  // 金手指
        { SkillId::SNATCH, ATTACK },                  // 索命
        { SkillId::BARRAGE, ATTACK },                  // 光速拳
        // Gunslinger
        { SkillId::INVISIBLE_SHOT, ATTACK | RANGED },         // 快枪手
        { SkillId::GRENADE, ATTACK | RANGED },         // 投弹攻击
        { SkillId::BLANK_SHOT, ATTACK | RANGED },         // 迷惑射击
        { SkillId::RECOIL_SHOT, ATTACK | RANGED },         // 激退射杀
        // Outlaw
        { SkillId::BURST_FIRE, ATTACK | RANGED },         // 三连射杀
        { SkillId::FLAME_THROWER, ATTACK | RANGED },         // 烈焰喷射
        { SkillId::ICE_SPLITTER, ATTACK | RANGED },         // 寒冰喷射
        { SkillId::HOMING_BEACON, ATTACK | RANGED },         // 导航
        // Corsair
        { SkillId::AERIAL_STRIKE, ATTACK | RANGED },         // 地毯式空袭
        { SkillId::RAPID_FIRE, ATTACK | RANGED },         // 金属风暴
        { SkillId::BATTLESHIP_CANNON, ATTACK | RANGED },         // 急速射
        { SkillId::BATTLESHIP_TORPEDO, ATTACK | RANGED },         // 重量炮击

        // Player buffs: checked against SkillFactory/StatEffect's player statups.
        // Non-attack is not sufficient: monster debuffs, summons, movement and map chairs
        // intentionally have no BUFF flag. Use the client's corrected Iron Body ID.
        { SkillId::HEAL, BUFF },                      // Recovery
        { SkillId::FEATHER, BUFF },                      // Nimble Feet
        { SkillId::ECHO_OF_THE_HERO, BUFF },                      // Echo of Hero
        { SkillId::IRON_BODY, BUFF },
        { SkillId::SWORD_BOOSTER_FIGHTER, BUFF },                   // Sword Booster
        { SkillId::AXE_BOOSTER, BUFF },                   // Axe Booster
        { SkillId::RAGE, BUFF },                   // Rage
        { SkillId::POWER_GUARD_FIGHTER, BUFF },                   // Power Guard
        { SkillId::COMBO, BUFF },                   // Combo
        { SkillId::MAPLE_WARRIOR, BUFF },                   // Maple Warrior
        { SkillId::STANCE, BUFF },                   // Stance
        { SkillId::ENRAGE, BUFF },                   // Enrage
        { SkillId::HEROS_WILL, BUFF },                   // Hero's Will
        { SkillId::SWORD_BOOSTER_FIGHTER, BUFF },                   // Sword Booster
        { SkillId::BW_BOOSTER, BUFF },                   // BW Booster
        { SkillId::POWER_GUARD_FIGHTER, BUFF },                   // Power Guard
        { SkillId::SWORD_FIRE_CHARGE, BUFF },                   // Sword Fire Charge
        { SkillId::BW_FIRE_CHARGE, BUFF },                   // BW Fire Charge
        { SkillId::SWORD_ICE_CHARGE, BUFF },                   // Sword Ice Charge
        { SkillId::BW_ICE_CHARGE, BUFF },                   // BW Ice Charge
        { SkillId::SWORD_LIT_CHARGE, BUFF },                   // Sword Lightning Charge
        { SkillId::BW_LIT_CHARGE, BUFF },                   // BW Lightning Charge
        { SkillId::MAPLE_WARRIOR, BUFF },                   // Maple Warrior
        { SkillId::STANCE, BUFF },                   // Stance
        { SkillId::SWORD_HOLY_CHARGE, BUFF },                   // Sword Holy Charge
        { SkillId::BW_HOLY_CHARGE, BUFF },                   // BW Holy Charge
        { SkillId::HEROS_WILL, BUFF },                   // Hero's Will
        { SkillId::SPEAR_BOOSTER, BUFF },                   // Spear Booster
        { SkillId::PA_BOOSTER, BUFF },                   // Polearm Booster
        { SkillId::IRON_WILL, BUFF },                   // Iron Will
        { SkillId::HYPER_BODY, BUFF },                   // Hyper Body
        { SkillId::DRAGON_BLOOD, BUFF },                   // Dragon Blood
        { SkillId::MAPLE_WARRIOR, BUFF },                   // Maple Warrior
        { SkillId::STANCE, BUFF },                   // Stance
        { SkillId::HEROS_WILL, BUFF },                   // Hero's Will
        { SkillId::MAGIC_GUARD, BUFF },                   // Magic Guard
        { SkillId::MAGIC_ARMOR, BUFF },                   // Magic Armor
        { SkillId::MEDITATION_FP, BUFF },                   // Meditation
        { SkillId::SPELL_BOOSTER_FP, BUFF },                   // Spell Booster
        { SkillId::MAPLE_WARRIOR, BUFF },                   // Maple Warrior
        { SkillId::MANA_REFLECTION, BUFF },                   // Mana Reflection
        { SkillId::INFINITY_BUFF, BUFF },                   // Infinity
        { SkillId::HEROS_WILL, BUFF },                   // Hero's Will
        { SkillId::MEDITATION_FP, BUFF },                   // Meditation
        { SkillId::SPELL_BOOSTER_FP, BUFF },                   // Spell Booster
        { SkillId::MAPLE_WARRIOR, BUFF },                   // Maple Warrior
        { SkillId::MANA_REFLECTION, BUFF },                   // Mana Reflection
        { SkillId::INFINITY_BUFF, BUFF },                   // Infinity
        { SkillId::HEROS_WILL, BUFF },                   // Hero's Will
        { SkillId::INVINCIBLE, BUFF },                   // Invincible
        { SkillId::BLESS, BUFF },                   // Bless
        { SkillId::HOLY_SYMBOL, BUFF },                   // Holy Symbol
        { SkillId::MAPLE_WARRIOR, BUFF },                   // Maple Warrior
        { SkillId::MANA_REFLECTION, BUFF },                   // Mana Reflection
        { SkillId::INFINITY_BUFF, BUFF },                   // Infinity
        { SkillId::HOLY_SHIELD, BUFF },                   // Holy Shield
        { SkillId::HEROS_WILL, BUFF },                   // Hero's Will
        { SkillId::FOCUS, BUFF },                   // Focus
        { SkillId::BOW_BOOSTER, BUFF },                   // Bow Booster
        { SkillId::SOUL_ARROW, BUFF },                   // Soul Arrow
        { SkillId::MAPLE_WARRIOR, BUFF },                   // Maple Warrior
        { SkillId::SHARP_EYES, BUFF },                   // Sharp Eyes
        { SkillId::HAMSTRING, BUFF },                   // Hamstring
        { SkillId::CONCENTRATE, BUFF },                   // Concentrate
        { SkillId::HEROS_WILL, BUFF },                   // Hero's Will
        { SkillId::CROSSBOW_BOOSTER, BUFF },                   // Crossbow Booster
        { SkillId::SOUL_ARROW, BUFF },                   // Soul Arrow
        { SkillId::MAPLE_WARRIOR, BUFF },                   // Maple Warrior
        { SkillId::SHARP_EYES, BUFF },                   // Sharp Eyes
        { SkillId::BLIND, BUFF },                   // Blind
        { SkillId::HEROS_WILL, BUFF },                   // Hero's Will
        { SkillId::DARK_SIGHT, BUFF },                   // Dark Sight
        { SkillId::OAK_BARREL, BUFF },                   // 橡木伪装 Oak Barrel
        { SkillId::CLAW_BOOSTER, BUFF },                   // Claw Booster
        { SkillId::HASTE, BUFF },                   // Haste
        { SkillId::MESO_UP, BUFF },                   // Meso Up
        { SkillId::SHADOW_PARTNER, BUFF },                   // Shadow Partner
        { SkillId::MAPLE_WARRIOR, BUFF },                   // Maple Warrior
        { SkillId::SHADOW_STARS, BUFF },                   // Shadow Stars: explicit ammunition cost retained
        { SkillId::HEROS_WILL, BUFF },                   // Hero's Will
        { SkillId::DAGGER_BOOSTER, BUFF },                   // Dagger Booster
        { SkillId::HASTE, BUFF },                   // Haste
        { SkillId::PICKPOCKET, BUFF },                   // Pickpocket
        { SkillId::MESO_GUARD, BUFF },                   // Meso Guard
        { SkillId::MAPLE_WARRIOR, BUFF },                   // Maple Warrior
        { SkillId::SMOKE_SCREEN, BUFF },                   // Smoke Screen
        { SkillId::HEROS_WILL, BUFF },                   // Hero's Will
        { SkillId::DASH, BUFF },                   // Dash
        { SkillId::KNUCKLER_BOOSTER, BUFF },                   // Knuckler Booster
        { SkillId::TRANSFORMATION, BUFF },                   // Transformation
        { SkillId::MAPLE_WARRIOR, BUFF },                   // Maple Warrior
        { SkillId::SUPER_TRANSFORMATION, BUFF },                   // Super Transformation
        { SkillId::SPEED_INFUSION, BUFF },                   // Speed Infusion
        { SkillId::GUN_BOOSTER, BUFF },                   // Gun Booster
        { SkillId::WINGS, BUFF },                   // 轻羽鞋 Wings
        { SkillId::MAPLE_WARRIOR, BUFF },                   // Maple Warrior
        { SkillId::BATTLE_SHIP, BUFF },                   // Battleship
        { SkillId::HEROS_WILL, BUFF },                   // Speed Infusion
        { SkillId::HASTE_SUPERGM, BUFF },                   // Haste
        { SkillId::HOLY_SYMBOL_SUPERGM, BUFF },                   // Holy Symbol
        { SkillId::BLESS_SUPERGM, BUFF },                   // Bless
        { SkillId::HIDE_SUPERGM, BUFF },                   // Hide
        { SkillId::HYPER_BODY_SUPERGM, BUFF },                   // Hyper Body

        // Summons whose v209 WZ data lacks a `summon` animation node. Without this
        // flag the client omits the cast position from USE_SKILL and the server never
        // spawns the summon entity (StatEffect checks pos != null).
        { SkillId::SUMMON_DRAGON, SUMMON },                   // 圣龙召唤 Priest Summon Dragon
        { SkillId::BAHAMUT, SUMMON },                   // Bahamut Bishop
        { SkillId::ELQUINES, SUMMON },                   // Elquines FP Archmage
        { SkillId::IFRIT, SUMMON },                   // Ifrit IL Archmage
        { SkillId::PUPPET, SUMMON },                   // Puppet Ranger
        { SkillId::SILVER_HAWK, SUMMON },                   // Silver Hawk Ranger
        { SkillId::PUPPET, SUMMON },                   // Puppet Sniper
        { SkillId::GOLDEN_EAGLE, SUMMON },                   // Golden Eagle Sniper
        { SkillId::PHOENIX, SUMMON },                   // Phoenix Bowmaster
        { SkillId::FROST_PREY, SUMMON },                   // Frost Prey Marksman
        { SkillId::OCTOPUS, SUMMON },                   // Octopus Outlaw
        { SkillId::GAVIOTA, SUMMON },                   // Gaviota Outlaw
        { SkillId::WRATH_OF_THE_OCTOPI, SUMMON }                    // Wrath of the Octopi Corsair
    };

    auto iter = skill_flags.find(id);

    if (iter == skill_flags.end()) {
        return NONE;
    }

    return iter->second;
}

bool SkillData::is_passive() const {
    return passive_;
}

bool SkillData::is_attack() const {
    // Flags decide this, not the passive id pattern: 三连射杀 (5210000) is a passive
    // enhancement that still carries ATTACK|RANGED combat data for 双弹射击 to borrow.
    return (flags_ & ATTACK) != 0;
}

bool SkillData::is_buff() const {
    return !passive_ && !is_attack() && (flags_ & BUFF);
}

bool SkillData::has_cast_sound() const {
    return has_cast_sound_;
}

bool SkillData::is_ranged() const {
    return is_attack() && (flags_ & RANGED);
}

bool SkillData::is_invisible() const {
    return invisible_;
}

bool SkillData::is_hit_on_mob() const {
    return hit_on_mob_;
}

bool SkillData::is_summon() const {
    // The SUMMON flag is set purely from the WZ `summon` node, which is definitive; it
    // must not be gated on !passive_ because some summons (e.g. Wrath of the Octopi,
    // 5220002) are classified passive by their id.
    return (flags_ & SUMMON) != 0;
}

int32_t SkillData::get_masterlevel() const {
    return master_level_;
}

Weapon::Type SkillData::get_required_weapon() const {
    return req_weapon_;
}

bool SkillData::is_weapon_allowed(Weapon::Type weapon) const {
    if (req_weapon_ == Weapon::Type::NONE) {
        return true;
    }

    if (weapon == req_weapon_) {
        return true;
    }

    if (req_weapon_alt_ != Weapon::Type::NONE && weapon == req_weapon_alt_) {
        return true;
    }

    for (const auto extra : extra_weapons_) {
        if (weapon == extra) {
            return true;
        }
    }

    return false;
}

const SkillData::Stats &SkillData::get_stats(int32_t level) const {
    auto iter = stats_.find(level);

    if (iter == stats_.end()) {
        static constexpr Stats null_stats = Stats(0.0f,
                                                  0,
                                                  0,
                                                  0,
                                                  0,
                                                  0,
                                                  0,
                                                  0,
                                                  0,
                                                  0,
                                                  0,
                                                  0.0f,
                                                  0.0f,
                                                  0.0f,
                                                  0.0f,
                                                  Rectangle<int16_t>(),
                                                  0,
                                                  0,
                                                  0,
                                                  0,
                                                  0,
                                                  0);

        return null_stats;
    }

    return iter->second;
}

const std::string &SkillData::get_name() const {
    return name_;
}

const std::string &SkillData::get_desc() const {
    return desc_;
}

const std::string &SkillData::get_level_desc(int32_t level) const {
    auto iter = levels_.find(level);

    if (iter == levels_.end()) {
        static const std::string null_level = "Missing level description.";

        return null_level;
    }
    return iter->second;
}

const Texture &SkillData::get_icon(Icon icon, int32_t level) const {
    if (icon_level_ > 0 && level >= icon_level_ && high_icons_[icon].is_valid()) {
        return high_icons_[icon];
    }
    return icons_[icon];
}

const std::unordered_map<int32_t, int32_t> &SkillData::get_reqskills() const {
    return req_skills_;
}
}  // namespace ms