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
        float chance = (float)sub["prop"].get_real(100.0) / 100;
        float critical = 0.0f;
        float ignoredef = 0.0f;
        float hrange = (float)sub["range"].get_real(100.0) / 100;
        Rectangle<int16_t> range = sub;
        // For Teleport skills the same `range` node is the horizontal displacement in
        // pixels, not a ranged-attack multiplier. Read it as an integer distance.
        int32_t teleport_range = SkillId::is_teleport_skill(id)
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
                                             chance,
                                             critical,
                                             ignoredef,
                                             hrange,
                                             range,
                                             teleport_range,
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
        // 21005 缓速术 is a monster debuff with no damage: it goes through USE_SKILL so the
        // server's StatEffect puts SPEED on the mobs in its lt/rb box. Marking it as an attack
        // made the client send a damage packet that the skill cannot produce.
        { SkillId::FIRE_ARROW, ATTACK | RANGED },
        { SkillId::POISON_BREATH, ATTACK | RANGED },
        // F/P ArchMage
        { SkillId::EXPLOSION, ATTACK },
        { SkillId::POISON_MIST, ATTACK | RANGED },
        { SkillId::SEAL_FP, ATTACK },
        { SkillId::ELEMENT_COMPOSITION_FP, ATTACK | RANGED },
        //
        { SkillId::FIRE_DEMON, ATTACK },
        { SkillId::PARALYZE, ATTACK | RANGED },
        { SkillId::METEOR_SHOWER, ATTACK },
        // 其余职业的攻击技能按技能 id 直接列出（权威分类来自服务端 constants/skills）。
        // 只收录真正走攻击结算的主动技；带 damage 节点的 buff（精神力、属性_charge_、
        // 斗气集中、祝福）与召唤兽/变身/纯 debuff 一律不在此表，仍走 UseSkill 发包。
        // Crusader
        { 1111008, ATTACK },                  // 虎咆哮
        // F/P Archmage
        { 21001, ATTACK | RANGED },         // 创世之破
        // I/L Wizard
        { 2201004, ATTACK | RANGED },         // 冰冻术
        { 2201005, ATTACK | RANGED },         // 雷电术
        // I/L Mage
        { 2211002, ATTACK | RANGED },         // 冰咆哮
        { 2211003, ATTACK | RANGED },         // 落雷枪
        { 21006, ATTACK },                  // 封印术
        { 2211006, ATTACK | RANGED },         // 冰雷合击
        // I/L Archmage
        { 21001, ATTACK | RANGED },         // 创世之破
        { SkillId::ICE_DEMON, ATTACK | RANGED },         // 冰凤球
        { SkillId::CHAIN_LIGHTNING, ATTACK | RANGED },         // 链环闪电
        { 2221007, ATTACK | RANGED },         // 落霜冰破
        // Cleric
        { 2301005, ATTACK | RANGED },         // 圣箭术
        // Priest
        { 2311004, ATTACK | RANGED },         // 圣光
        // Bishop
        { 21001, ATTACK | RANGED },         // 创世之破
        { 2321007, ATTACK | RANGED },         // 光芒飞箭
        { 2321008, ATTACK | RANGED },         // 圣光普照
        // Hunter
        { SkillId::POWER_KNOCKBACK_BOW, ATTACK }, // 强弓：近战击退，不是射箭
        { 3101005, ATTACK | RANGED },         // 爆炸箭
        // Ranger
        { 3111003, ATTACK | RANGED },         // 烈火箭
        { 3111004, ATTACK | RANGED },         // 箭雨
        { 31007, ATTACK | RANGED },         // 箭扫射
        // Bowmaster
        { 31004, ATTACK | RANGED },         // 飞龙冲击波
        { 3121004, ATTACK | RANGED },         // 暴风箭雨
        // Crossbowman
        { SkillId::POWER_KNOCKBACK_CROSSBOW, ATTACK }, // 强弩：近战击退
        { 31006, ATTACK | RANGED },         // 穿透箭
        // Sniper
        { 3211003, ATTACK | RANGED },         // 寒冰箭
        { 3211004, ATTACK | RANGED },         // 升龙弩
        { 31007, ATTACK | RANGED },         // 箭扫射
        // Marksman
        { 31006, ATTACK | RANGED },         // 穿透箭
        { 31004, ATTACK | RANGED },         // 飞龙冲击波
        { 3221007, ATTACK | RANGED },         // 一击要害
        // Rogue
        { 4001334, ATTACK },                  // 二连击
        { 4001344, ATTACK | RANGED },         // 双飞斩
        // Assassin
        { 4101005, ATTACK | RANGED },         // 生命吸收
        // Hermit
        { SkillId::AVENGER, ATTACK | RANGED }, // 吸血镖
        // Night Lord
        { 41004, ATTACK | RANGED },         // 忍者伏击
        { SkillId::TAUNT, ATTACK | RANGED }, // 挑衅
        { 4121008, ATTACK | RANGED },         // 忍者冲击
        { SkillId::TRIPLE_THROW, ATTACK | RANGED }, // 三飞杀
        // Bandit
        { 4201004, ATTACK },                  // 神通术
        { 4201005, ATTACK },                  // 回旋斩
        // Chief Bandit
        { 4211002, ATTACK },                  // 落叶斩
        { 4211004, ATTACK },                  // 分身术
        // Shadower
        { 4221001, ATTACK },                  // 暗杀
        { 41004, ATTACK },                  // 忍者伏击
        { 4221007, ATTACK },                  // 一出双击
        // Pirate
        { 5001001, ATTACK },                  // 百裂拳
        { 5001002, ATTACK },                  // 半月踢
        { 5001003, ATTACK | RANGED },         // 双弹射击
        // Brawler
        { 5101002, ATTACK },                  // 回马
        { 5101003, ATTACK },                  // 升龙连击
        { 5101004, ATTACK },                  // 贯骨击
        // Marauder
        { 5111002, ATTACK },                  // 能量爆破
        { 5111004, ATTACK },                  // 能量耗转
        { 5111006, ATTACK },                  // 碎石乱击
        // Buccaneer
        { 5121001, ATTACK },                  // 潜龙出渊
        { 5121002, ATTACK },                  // 超能量
        { 5121004, ATTACK },                  // 金手指
        { 5121005, ATTACK },                  // 索命
        { 5121007, ATTACK },                  // 光速拳
        // Gunslinger
        { 5201001, ATTACK | RANGED },         // 快枪手
        { 5201002, ATTACK | RANGED },         // 投弹攻击
        { 5201004, ATTACK | RANGED },         // 迷惑射击
        { 5201006, ATTACK | RANGED },         // 激退射杀
        // Outlaw
        { 5211004, ATTACK | RANGED },         // 烈焰喷射
        { 5211005, ATTACK | RANGED },         // 寒冰喷射
        { 5211006, ATTACK | RANGED },         // 导航
        // Corsair
        { 5221003, ATTACK | RANGED },         // 地毯式空袭
        { 5221004, ATTACK | RANGED },         // 金属风暴
        { 5221007, ATTACK | RANGED },         // 急速射
        { 5221008, ATTACK | RANGED },         // 重量炮击

        // Player buffs: checked against SkillFactory/StatEffect's player statups.
        // Non-attack is not sufficient: monster debuffs, summons, movement and map chairs
        // intentionally have no BUFF flag. Use the client's corrected Iron Body ID.
        { 1001, BUFF },                      // Recovery
        { 1002, BUFF },                      // Nimble Feet
        { 1005, BUFF },                      // Echo of Hero
        { SkillId::IRON_BODY, BUFF },
        { 11004, BUFF },                   // Sword Booster
        { 1101005, BUFF },                   // Axe Booster
        { 1101006, BUFF },                   // Rage
        { 11007, BUFF },                   // Power Guard
        { 1111002, BUFF },                   // Combo
        { 66601, BUFF },                   // Maple Warrior
        { 11002, BUFF },                   // Stance
        { 1121010, BUFF },                   // Enrage
        { 66602, BUFF },                   // Hero's Will
        { 11004, BUFF },                   // Sword Booster
        { 1201005, BUFF },                   // BW Booster
        { 11007, BUFF },                   // Power Guard
        { 1211003, BUFF },                   // Sword Fire Charge
        { 1211004, BUFF },                   // BW Fire Charge
        { 1211005, BUFF },                   // Sword Ice Charge
        { 1211006, BUFF },                   // BW Ice Charge
        { 1211007, BUFF },                   // Sword Lightning Charge
        { 1211008, BUFF },                   // BW Lightning Charge
        { 66601, BUFF },                   // Maple Warrior
        { 11002, BUFF },                   // Stance
        { 1221003, BUFF },                   // Sword Holy Charge
        { 1221004, BUFF },                   // BW Holy Charge
        { 66602, BUFF },                   // Hero's Will
        { 1301004, BUFF },                   // Spear Booster
        { 1301005, BUFF },                   // Polearm Booster
        { 1301006, BUFF },                   // Iron Will
        { 1301007, BUFF },                   // Hyper Body
        { 1311008, BUFF },                   // Dragon Blood
        { 66601, BUFF },                   // Maple Warrior
        { 11002, BUFF },                   // Stance
        { 66602, BUFF },                   // Hero's Will
        { 2001002, BUFF },                   // Magic Guard
        { 2001003, BUFF },                   // Magic Armor
        { 21002, BUFF },                   // Meditation
        { 21008, BUFF },                   // Spell Booster
        { 66601, BUFF },                   // Maple Warrior
        { 21004, BUFF },                   // Mana Reflection
        { 21007, BUFF },                   // Infinity
        { 66602, BUFF },                   // Hero's Will
        { 21002, BUFF },                   // Meditation
        { 21008, BUFF },                   // Spell Booster
        { 66601, BUFF },                   // Maple Warrior
        { 21004, BUFF },                   // Mana Reflection
        { 21007, BUFF },                   // Infinity
        { 66602, BUFF },                   // Hero's Will
        { 2301003, BUFF },                   // Invincible
        { 2301004, BUFF },                   // Bless
        { 2311003, BUFF },                   // Holy Symbol
        { 66601, BUFF },                   // Maple Warrior
        { 21004, BUFF },                   // Mana Reflection
        { 21007, BUFF },                   // Infinity
        { 2321005, BUFF },                   // Holy Shield
        { 66602, BUFF },                   // Hero's Will
        { 3001003, BUFF },                   // Focus
        { 3101002, BUFF },                   // Bow Booster
        { 31005, BUFF },                   // Soul Arrow
        { 66601, BUFF },                   // Maple Warrior
        { 31003, BUFF },                   // Sharp Eyes
        { 3121007, BUFF },                   // Hamstring
        { 3121008, BUFF },                   // Concentrate
        { 66602, BUFF },                   // Hero's Will
        { 3201002, BUFF },                   // Crossbow Booster
        { 31005, BUFF },                   // Soul Arrow
        { 66601, BUFF },                   // Maple Warrior
        { 31003, BUFF },                   // Sharp Eyes
        { 3221006, BUFF },                   // Blind
        { 66602, BUFF },                   // Hero's Will
        { 4001003, BUFF },                   // Dark Sight
        { 4101003, BUFF },                   // Claw Booster
        { 41005, BUFF },                   // Haste
        { 4111001, BUFF },                   // Meso Up
        { 4111002, BUFF },                   // Shadow Partner
        { 66601, BUFF },                   // Maple Warrior
        { 4121006, BUFF },                   // Shadow Stars: explicit ammunition cost retained
        { 66602, BUFF },                   // Hero's Will
        { 4201002, BUFF },                   // Dagger Booster
        { 41005, BUFF },                   // Haste
        { 4211003, BUFF },                   // Pickpocket
        { 4211005, BUFF },                   // Meso Guard
        { 66601, BUFF },                   // Maple Warrior
        { 4221006, BUFF },                   // Smoke Screen
        { 66602, BUFF },                   // Hero's Will
        { 5001005, BUFF },                   // Dash
        { 5101006, BUFF },                   // Knuckler Booster
        { 5111005, BUFF },                   // Transformation
        { 66601, BUFF },                   // Maple Warrior
        { 5121003, BUFF },                   // Super Transformation
        { 5121009, BUFF },                   // Speed Infusion
        { 5201003, BUFF },                   // Gun Booster
        { 66601, BUFF },                   // Maple Warrior
        { 5221006, BUFF },                   // Battleship
        { 66602, BUFF },                   // Speed Infusion
        { 9101001, BUFF },                   // Haste
        { 9101002, BUFF },                   // Holy Symbol
        { 9101003, BUFF },                   // Bless
        { 9101004, BUFF },                   // Hide
        { 9101008, BUFF },                   // Hyper Body

        // Summons whose v209 WZ data lacks a `summon` animation node. Without this
        // flag the client omits the cast position from USE_SKILL and the server never
        // spawns the summon entity (StatEffect checks pos != null).
        { 2311006, SUMMON },                   // 圣龙召唤 Priest Summon Dragon
        { 2321003, SUMMON },                   // Bahamut Bishop
        { 2121005, SUMMON },                   // Elquines FP Archmage
        { 2221005, SUMMON },                   // Ifrit IL Archmage
        { 31002, SUMMON },                   // Puppet Ranger
        { 3111005, SUMMON },                   // Silver Hawk Ranger
        { 31002, SUMMON },                   // Puppet Sniper
        { 3211005, SUMMON },                   // Golden Eagle Sniper
        { 3121006, SUMMON },                   // Phoenix Bowmaster
        { 3221005, SUMMON },                   // Frost Prey Marksman
        { 5211001, SUMMON },                   // Octopus Outlaw
        { 5211002, SUMMON },                   // Gaviota Outlaw
        { 5220002, SUMMON }                    // Wrath of the Octopi Corsair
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
    return !passive_ && (flags_ & ATTACK);
}

bool SkillData::is_buff() const {
    return !passive_ && !is_attack() && (flags_ & BUFF);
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
                                                  0.0f,
                                                  0.0f,
                                                  0.0f,
                                                  0.0f,
                                                  Rectangle<int16_t>(),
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

const Texture &SkillData::get_icon(Icon icon) const {
    return icons_[icon];
}

const std::unordered_map<int32_t, int32_t> &SkillData::get_reqskills() const {
    return req_skills_;
}
}  // namespace ms