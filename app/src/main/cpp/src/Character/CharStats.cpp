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
#include "CharStats.h"

#include "StatCaps.h"

namespace ms {
CharStats::CharStats(const StatsEntry &s) :
    name_(s.name),
    pet_ids_(s.petids),
    exp_(s.exp),
    map_id_(s.mapid),
    portal_(s.portal),
    rank_(s.rank),
    job_rank_(s.jobrank),
    base_stats_(s.stats),
    female_(s.female) {
    job_ = base_stats_[MapleStat::Id::JOB];

    init_totalstats();
}

CharStats::CharStats() = default;

void CharStats::init_totalstats() {
    total_stats_.clear();
    buff_deltas_.clear();
    buff_contributions_.clear();
    percentages_.clear();

    total_stats_[EquipStat::Id::HP] = get_stat(MapleStat::Id::MAXHP);
    total_stats_[EquipStat::Id::MP] = get_stat(MapleStat::Id::MAXMP);
    total_stats_[EquipStat::Id::STR] = get_stat(MapleStat::Id::STR);
    total_stats_[EquipStat::Id::DEX] = get_stat(MapleStat::Id::DEX);
    total_stats_[EquipStat::Id::INT] = get_stat(MapleStat::Id::INT);
    total_stats_[EquipStat::Id::LUK] = get_stat(MapleStat::Id::LUK);
    total_stats_[EquipStat::Id::SPEED] = 100;
    total_stats_[EquipStat::Id::JUMP] = 100;
    // 庇护 is a percentage multiplier on the post-hit invincibility window: 100 is the
    // unmodified 2000 ms, 150 stretches it by half.
    total_stats_[EquipStat::Id::SHELTER] = 100;

    max_damage_ = 0;
    min_damage_ = 0;
    honor_ = 0;
    attack_speed_ = 0;
    projectile_range_ = 400;
    shield_wdef_ = 0;
    mastery_ = 0.0f;
    critical_ = 0.05f;
    crit_damage_ = 1.5f;
    damage_percent_ = 0.0f;
    boss_dmg_ = 0.0f;
    ignore_def_ = 0.0f;
    stance_ = 0.0f;
    resist_status_ = 0.0f;
    reduce_damage_ = 0.0f;
}

void CharStats::close_totalstats() {
    if (stance_ > 1.0f) {
        stance_ = 1.0f;
    }

    if (mastery_ > 1.0f) {
        mastery_ = 1.0f;
    }

    if (reduce_damage_ > 1.0f) {
        reduce_damage_ = 1.0f;
    }

    total_stats_[EquipStat::Id::ACC] += calculate_accuracy();
    total_stats_[EquipStat::Id::AVOID] += calculate_avoidance();

    for (auto iter : percentages_) {
        EquipStat::Id stat = iter.first;
        int32_t total = total_stats_[stat];
        total += static_cast<int32_t>(total * iter.second);
        set_total(stat, total);
    }

    int32_t primary = get_primary_stat();
    int32_t secondary = get_secondary_stat();
    int32_t attack = get_total(EquipStat::Id::WATK);
    float multiplier = static_cast<float>(attack) / 100;
    float final_multiplier = 1.0f + damage_percent_;
    max_damage_ = static_cast<int32_t>((primary + secondary) * multiplier
                                       * final_multiplier);
    min_damage_ = static_cast<int32_t>(((primary * 0.9f * mastery_) + secondary)
                                       * multiplier * final_multiplier);
}

int32_t CharStats::calculate_accuracy() const {
    int32_t totaldex = get_total(EquipStat::Id::DEX);
    int32_t totalluk = get_total(EquipStat::Id::LUK);

    return static_cast<int32_t>(totaldex * 0.8f + totalluk * 0.5f);
}

int32_t CharStats::calculate_avoidance() const {
    int32_t totaldex = get_total(EquipStat::Id::DEX);
    int32_t totalluk = get_total(EquipStat::Id::LUK);

    // v0.83 base avoidance: the Brawler and Gunslinger lines use their own DEX factor from
    // second job onward; everyone else, first-job pirates included, uses 0.25.
    const uint16_t jobid = job_.get_id();
    float dex_factor = 0.25f;
    if (jobid >= 510 && jobid < 520) {
        dex_factor = 1.5f;
    } else if (jobid >= 520 && jobid < 530) {
        dex_factor = 0.125f;
    }

    return static_cast<int32_t>(totaldex * dex_factor + totalluk * 0.5f);
}

int32_t CharStats::get_primary_stat() const {
    EquipStat::Id primary = job_.get_primary(weapon_type_);

    return static_cast<int32_t>(get_multiplier() * get_total(primary));
}

int32_t CharStats::get_secondary_stat() const {
    EquipStat::Id secondary = job_.get_secondary(weapon_type_);

    return get_total(secondary);
}

float CharStats::get_multiplier() const {
    switch (weapon_type_) {
        case Weapon::Type::SWORD_1H: return 4.0f;
        case Weapon::Type::AXE_1H:
        case Weapon::Type::MACE_1H:
        case Weapon::Type::WAND:
        case Weapon::Type::STAFF: return 4.4f;
        case Weapon::Type::DAGGER:
        case Weapon::Type::CROSSBOW:
        case Weapon::Type::CLAW:
        case Weapon::Type::GUN: return 3.6f;
        case Weapon::Type::SWORD_2H: return 4.6f;
        case Weapon::Type::AXE_2H:
        case Weapon::Type::MACE_2H:
        case Weapon::Type::KNUCKLE: return 4.8f;
        case Weapon::Type::SPEAR:
        case Weapon::Type::POLEARM: return 5.0f;
        case Weapon::Type::BOW: return 3.4f;
        default: return 0.0f;
    }
}

void CharStats::set_stat(MapleStat::Id stat, uint16_t value) {
    base_stats_[stat] = value;
}

void CharStats::set_total(EquipStat::Id stat, int32_t value) {
    auto iter = EQSTAT_CAPS.find(stat);

    if (iter != EQSTAT_CAPS.end()) {
        int32_t cap_value = iter->second;

        if (value > cap_value) {
            value = cap_value;
        }
    }

    total_stats_[stat] = value;
}

void CharStats::add_buff(EquipStat::Id stat, int32_t value) {
    int32_t current = get_total(stat);
    set_total(stat, current + value);
    buff_deltas_[stat] += value;
    buff_contributions_[stat].push_back(value);
}

void CharStats::add_value(EquipStat::Id stat, int32_t value) {
    switch (stat) {
        case EquipStat::Id::CRITICAL:
            add_critical(static_cast<float>(value) / 100.0f);
            break;
        case EquipStat::Id::CRITICAL_DAMAGE:
            add_critdamage(static_cast<float>(value) / 100.0f);
            break;
        case EquipStat::Id::FINAL_DAMAGE:
            add_damagepercent(static_cast<float>(value) / 100.0f);
            break;
        case EquipStat::Id::BOSS_DAMAGE:
            boss_dmg_ += static_cast<float>(value) / 100.0f;
            break;
        case EquipStat::Id::IGNORE_DEFENSE:
            ignore_def_ += static_cast<float>(value);
            break;
        case EquipStat::Id::DAMAGE_RESISTANCE:
            add_reducedamage(static_cast<float>(value) / 100.0f);
            break;
        case EquipStat::Id::KNOCKBACK_RESISTANCE:
            add_stance(static_cast<float>(value) / 100.0f);
            break;
        case EquipStat::Id::STATUS_RESISTANCE:
            resist_status_ += static_cast<float>(value);
            break;
        case EquipStat::Id::WEAPON_MASTERY:
            add_mastery(static_cast<float>(value) / 100.0f);
            break;
        default: break;
    }

    int32_t current = get_total(stat);
    set_total(stat, current + value);
}

void CharStats::add_percent(EquipStat::Id stat, float percent) {
    percentages_[stat] += percent;
}

void CharStats::set_weapontype(Weapon::Type w) {
    weapon_type_ = w;
}

void CharStats::set_exp(int64_t e) {
    exp_ = e;
}

void CharStats::set_portal(uint8_t p) {
    portal_ = p;
}

void CharStats::add_mastery(float m) {
    mastery_ += m;
}

void CharStats::add_damagepercent(float d) {
    damage_percent_ += d;
}

void CharStats::add_buff_damagepercent(float d) {
    add_damagepercent(d);
    const int32_t percent = static_cast<int32_t>(d * 100.0f + 0.5f);
    buff_deltas_[EquipStat::Id::FINAL_DAMAGE] += percent;
    buff_contributions_[EquipStat::Id::FINAL_DAMAGE].push_back(percent);
}

void CharStats::add_reducedamage(float r) {
    reduce_damage_ += r;
}

void CharStats::add_stance(float s) {
    stance_ += s;
}

void CharStats::add_critical(float critical) {
    critical_ += critical;
}

void CharStats::add_critdamage(float critdamage) {
    crit_damage_ += critdamage;
}

void CharStats::set_critdamage(float critdamage) {
    crit_damage_ = critdamage;
}

void CharStats::set_shield_wdef(int32_t wdef) {
    shield_wdef_ = wdef;
}

int32_t CharStats::get_shield_wdef() const {
    return shield_wdef_;
}

void CharStats::change_job(uint16_t id) {
    base_stats_[MapleStat::Id::JOB] = id;
    job_.change_job(id);
}

int32_t CharStats::calculate_damage(int32_t mobatk) const {
    // TODO: Random stuff, need to find the actual formula somewhere.
    auto weapon_def = get_total(EquipStat::Id::WDEF);

    int32_t reduceatk =
        weapon_def == 0 ? mobatk : mobatk / 2 + mobatk / weapon_def;

    // Damage resistance is checked against the damage left after the defense
    // formula, so it still applies when the character has no weapon defense.
    return reduceatk - static_cast<int32_t>(reduceatk * reduce_damage_);
}

int32_t CharStats::calculate_magic_damage(int32_t mobatk) const {
    auto magic_def = get_total(EquipStat::Id::MDEF);

    int32_t reduceatk =
        magic_def == 0 ? mobatk : mobatk / 2 + mobatk / magic_def;

    return reduceatk - static_cast<int32_t>(reduceatk * reduce_damage_);
}

uint16_t CharStats::get_stat(MapleStat::Id stat) const {
    return base_stats_[stat];
}

int32_t CharStats::get_total(EquipStat::Id stat) const {
    return total_stats_[stat];
}

int32_t CharStats::get_buffdelta(EquipStat::Id stat) const {
    return buff_deltas_[stat];
}

const std::vector<int32_t> &CharStats::get_buff_contributions(
    EquipStat::Id stat) const {
    return buff_contributions_[stat];
}

Rectangle<int16_t> CharStats::get_range() const {
    return Rectangle<int16_t>(-projectile_range_, -5, -50, 50);
}

void CharStats::set_mapid(int32_t id) {
    map_id_ = id;
}

int32_t CharStats::get_mapid() const {
    return map_id_;
}

uint8_t CharStats::get_portal() const {
    return portal_;
}

int64_t CharStats::get_exp() const {
    return exp_;
}

const std::string &CharStats::get_name() const {
    return name_;
}

const std::string &CharStats::get_jobname() const {
    return job_.get_name();
}

Weapon::Type CharStats::get_weapontype() const {
    return weapon_type_;
}

float CharStats::get_mastery() const {
    return mastery_;
}

float CharStats::get_critical() const {
    return critical_;
}

float CharStats::get_critdamage() const {
    return crit_damage_;
}

float CharStats::get_reducedamage() const {
    return reduce_damage_;
}

float CharStats::get_bossdmg() const {
    return boss_dmg_;
}

float CharStats::get_ignoredef() const {
    return ignore_def_;
}

float CharStats::get_damagepercent() const {
    return damage_percent_;
}

float CharStats::get_stance() const {
    return stance_;
}

float CharStats::get_shelter() const {
    return static_cast<float>(total_stats_[EquipStat::Id::SHELTER]) / 100.0f;
}

float CharStats::get_resistance() const {
    return resist_status_;
}

int32_t CharStats::get_maxdamage() const {
    return max_damage_;
}

int32_t CharStats::get_mindamage() const {
    return min_damage_;
}

uint16_t CharStats::get_honor() const {
    return honor_;
}

void CharStats::set_attackspeed(int8_t as) {
    attack_speed_ = as;
}

int8_t CharStats::get_attackspeed() const {
    return attack_speed_;
}

const Job &CharStats::get_job() const {
    return job_;
}

bool CharStats::get_female() const {
    return female_;
}
}  // namespace ms
