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
#include "PassiveBuffs.h"

#include <imgwz/wz.hpp>

#include "SkillId.h"
#include "SkillLookup.h"
#include "StringHandling.h"
#include "../Data/SkillData.h"

namespace ms {
bool ConditionlessBuff::is_applicable(CharStats &, img::node) const {
    return true;
}

void AngelBlessingBuff::apply_to(CharStats &stats, img::node level) const {
    stats.add_value(EquipStat::Id::WATK, level["x"]);
    stats.add_value(EquipStat::Id::MAGIC, level["y"]);
    stats.add_value(EquipStat::Id::ACC, level["z"]);
    stats.add_value(EquipStat::Id::AVOID, level["z"]);
}

template<Weapon::Type W1, Weapon::Type W2>
bool f_is_applicable(CharStats &stats, img::node level) {
    return f_is_applicable<W1>(stats, level)
           || f_is_applicable<W2>(stats, level);
}

template<Weapon::Type W1>
bool f_is_applicable(CharStats &stats, const img::node &) {
    return stats.get_weapontype() == W1;
}

template<Weapon::Type... W>
bool WeaponMasteryBuff<W...>::is_applicable(CharStats &stats,
                                            img::node level) const {
    return f_is_applicable<W...>(stats, level);
}

template<Weapon::Type... W>
void WeaponMasteryBuff<W...>::apply_to(CharStats &stats, img::node level) const {
    // The WZ mastery node uses a compact scale: 1..10 maps to the tooltip's
    // 15%..60%, and the expert skills' 11..16 continues to 65%..90%.
    float mastery = (static_cast<float>(level["mastery"]) + 2.0f) * 0.05f;
    stats.add_mastery(mastery);
    stats.add_value(EquipStat::Id::ACC, level["x"]);
}

template<Weapon::Type... W>
bool WeaponMasteryExpertBuff<W...>::is_applicable(CharStats &stats,
                                                  img::node level) const {
    return f_is_applicable<W...>(stats, level);
}

template<Weapon::Type... W>
void WeaponMasteryExpertBuff<W...>::apply_to(CharStats &stats,
                                             img::node level) const {
    float mastery = (static_cast<float>(level["mastery"]) + 2.0f) * 0.05f;
    stats.add_mastery(mastery);
    stats.add_value(EquipStat::Id::WATK, level["x"]);
}

void WeaponFinalDamageBuff::apply_to(CharStats &stats, img::node level) const {
    stats.add_damagepercent(static_cast<float>(level["damage"]) / 100.0f);
}

void WindWalkBuff::apply_to(CharStats &stats, img::node level) const {
    stats.add_value(EquipStat::Id::SPEED, level["speed"]);
}

void AccuracyBuff::apply_to(CharStats &stats, img::node level) const {
    stats.add_value(EquipStat::Id::ACC, level["x"]);
}

void AccuracyAvoidBuff::apply_to(CharStats &stats, img::node level) const {
    stats.add_value(EquipStat::Id::ACC, level["x"]);
    stats.add_value(EquipStat::Id::AVOID, level["y"]);
}

bool CriticalShotBuff::is_applicable(CharStats &stats, img::node) const {
    const Weapon::Type type = stats.get_weapontype();
    return type == Weapon::Type::BOW || type == Weapon::Type::CROSSBOW;
}

void CriticalShotBuff::apply_to(CharStats &stats, img::node level) const {
    stats.add_critical(static_cast<float>(level["prop"]) / 100);
    stats.add_critdamage(static_cast<float>(level["damage"]) / 100);
}

void ShieldMasteryBuff::apply_to(CharStats &stats, img::node level) const {
    // x is 105..200: the shield's own defense is boosted by (x - 100)%.
    int32_t percent = static_cast<int32_t>(level["x"]);
    stats.add_value(EquipStat::Id::WDEF,
                    stats.get_shield_wdef() * (percent - 100) / 100);
}

void AchillesBuff::apply_to(CharStats &stats, img::node level) const {
    // The level's x is the share of incoming damage that remains, in thousandths
    // (995 means 0.5% is shaved off), so the reduction is its complement.
    float reducedamage = 1.0f - static_cast<float>(level["x"]) / 1000;
    stats.add_reducedamage(reducedamage);
}

bool BerserkBuff::is_applicable(CharStats &stats, img::node level) const {
    float hp_percent = static_cast<float>(level["x"]) / 100;
    int32_t hp_threshold =
        static_cast<int32_t>(stats.get_total(EquipStat::Id::HP) * hp_percent);
    int32_t hp_current = stats.get_stat(MapleStat::Id::HP);

    return hp_current <= hp_threshold;
}

void BerserkBuff::apply_to(CharStats &stats, img::node level) const {
    float damagepercent = static_cast<float>(level["damage"]) / 100;
    stats.add_damagepercent(damagepercent);
}

bool CriticalThrowBuff::is_applicable(CharStats &stats, img::node) const {
    return stats.get_weapontype() == Weapon::Type::CLAW;
}

void CriticalThrowBuff::apply_to(CharStats &stats, img::node level) const {
    stats.add_critical(static_cast<float>(level["prop"]) / 100);
    stats.add_critdamage(static_cast<float>(level["damage"]) / 100);
}

PassiveBuffs::PassiveBuffs() {
    // Beginner
    buffs_[SkillId::Id::ANGEL_BLESSING] = std::make_unique<AngelBlessingBuff>();

    // Fighter
    buffs_[SkillId::Id::SWORD_MASTERY_FIGHTER] = std::make_unique<
        WeaponMasteryBuff<Weapon::Type::SWORD_1H, Weapon::Type::SWORD_2H>>();
    buffs_[SkillId::Id::AXE_MASTERY] = std::make_unique<
        WeaponMasteryBuff<Weapon::Type::AXE_1H, Weapon::Type::AXE_2H>>();
    // 终极武装 (10003) is shared by Fighter and Page; its weapon list (sword/axe/mace) is in WZ.
    buffs_[SkillId::Id::SWORD_FA_FIGHTER] =
        std::make_unique<WeaponFinalDamageBuff>();

    // Crusader
    buffs_[SkillId::Id::SHIELD_MASTERY] = std::make_unique<ShieldMasteryBuff>();

    // Hero
    buffs_[SkillId::Id::ACHILLES_HERO] = std::make_unique<AchillesBuff>();

    // Page
    buffs_[SkillId::Id::SWORD_MASTERY_FIGHTER] = std::make_unique<
        WeaponMasteryBuff<Weapon::Type::SWORD_1H, Weapon::Type::SWORD_2H>>();
    buffs_[SkillId::Id::BW_MASTERY] = std::make_unique<
        WeaponMasteryBuff<Weapon::Type::MACE_1H, Weapon::Type::MACE_2H>>();

    // White Knight

    // Paladin
    buffs_[SkillId::Id::ACHILLES_PALADIN] = std::make_unique<AchillesBuff>();

    // Spearman
    buffs_[SkillId::Id::SPEAR_MASTERY] =
        std::make_unique<WeaponMasteryBuff<Weapon::Type::SPEAR>>();
    buffs_[SkillId::Id::PA_MASTERY] =
        std::make_unique<WeaponMasteryBuff<Weapon::Type::POLEARM>>();
    // 终极长兵 (1300002) covers spear + polearm; weapon list is in WZ.
    buffs_[SkillId::Id::SPEAR_FA] = std::make_unique<WeaponFinalDamageBuff>();

    // Dragon Knight

    // Dark Knight
    buffs_[SkillId::Id::ACHILLES_DK] = std::make_unique<AchillesBuff>();
    buffs_[SkillId::Id::BERSERK] = std::make_unique<BerserkBuff>();

    // Bowman
    buffs_[SkillId::Id::BLESSING_OF_AMAZON] =
        std::make_unique<AccuracyBuff>();
    buffs_[SkillId::Id::CRITICAL_SHOT] =
        std::make_unique<CriticalShotBuff>();
    buffs_[SkillId::Id::WIND_WALK] = std::make_unique<WindWalkBuff>();

    // Hunter
    buffs_[SkillId::Id::BOW_MASTERY] =
        std::make_unique<WeaponMasteryBuff<Weapon::Type::BOW>>();
    buffs_[SkillId::Id::BOW_FA] = std::make_unique<WeaponFinalDamageBuff>();
    buffs_[SkillId::Id::BOW_EXPERT] =
        std::make_unique<WeaponMasteryExpertBuff<Weapon::Type::BOW>>();

    // Crossbowman
    buffs_[SkillId::Id::CROSSBOW_MASTERY] =
        std::make_unique<WeaponMasteryBuff<Weapon::Type::CROSSBOW>>();
    buffs_[SkillId::Id::CROSSBOW_FA] =
        std::make_unique<WeaponFinalDamageBuff>();
    buffs_[SkillId::Id::MARKSMAN_BOOST] =
        std::make_unique<WeaponMasteryExpertBuff<Weapon::Type::CROSSBOW>>();

    // Rogue
    buffs_[SkillId::Id::NIMBLE_BODY] = std::make_unique<AccuracyAvoidBuff>();

    // Assassin
    buffs_[SkillId::Id::CLAW_MASTERY] =
        std::make_unique<WeaponMasteryBuff<Weapon::Type::CLAW>>();
    buffs_[SkillId::Id::CRITICAL_THROW] =
        std::make_unique<CriticalThrowBuff>();

    // Bandit
    buffs_[SkillId::Id::DAGGER_MASTERY] =
        std::make_unique<WeaponMasteryBuff<Weapon::Type::DAGGER>>();

    // Chief Bandit
    buffs_[SkillId::Id::SHIELD_MASTERY_BANDIT] =
        std::make_unique<ShieldMasteryBuff>();

    // Pirate
    buffs_[SkillId::Id::QUICK_MOTION] = std::make_unique<AccuracyAvoidBuff>();
    buffs_[SkillId::Id::KNUCKLE_MASTERY] =
        std::make_unique<WeaponMasteryBuff<Weapon::Type::KNUCKLE>>();
    buffs_[SkillId::Id::GUN_MASTERY] =
        std::make_unique<WeaponMasteryBuff<Weapon::Type::GUN>>();
}

void PassiveBuffs::apply_buff(CharStats &stats,
                              int32_t skill_id,
                              int32_t skill_level) const {
    if (!stats.get_job().can_use(skill_id)) {
        return;
    }

    // A passive whose WZ declares `weapon`/`weapon2` only applies while that weapon is equipped.
    if (!SkillData::get(skill_id).is_weapon_allowed(stats.get_weapontype())) {
        return;
    }

    std::string strid = skill_lookup::string_id(skill_id);

    img::node src = img::wz::skill[skill_lookup::img_name(skill_id)]["skill"][strid]
                                ["level"][skill_level];

    if (src.size() == 0) {
        return;
    }

    auto iter = buffs_.find(skill_id);

    if (iter != buffs_.end()) {
        const PassiveBuff *buff = iter->second.get();

        if (buff && buff->is_applicable(stats, src)) {
            buff->apply_to(stats, src);
        }
    }

    // 庇护: passive skills carry their own percentage in the level data, so any skill can
    // grant it without a dedicated handler entry.
    const int32_t shelter =
        static_cast<int32_t>(src["shelter"].get_integer(0));

    if (shelter != 0) {
        stats.add_value(EquipStat::Id::SHELTER, shelter);
    }
}
}  // namespace ms