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

#include "../Net/Login.h"
#include "../Template/Rectangle.h"
#include "Job.h"

namespace ms {
class CharStats {
public:
    CharStats(const StatsEntry &entry);

    CharStats();

    void init_totalstats();

    void set_stat(MapleStat::Id stat, uint16_t value);

    void set_total(EquipStat::Id stat, int32_t value);

    void add_buff(EquipStat::Id stat, int32_t value);

    void add_value(EquipStat::Id stat, int32_t value);

    void add_percent(EquipStat::Id stat, float percent);

    void close_totalstats();

    void set_weapontype(Weapon::Type weapontype);

    void set_exp(int64_t exp);

    void set_portal(uint8_t portal);

    void add_mastery(float mastery);

    void add_damagepercent(float damagepercent);

    void add_buff_damagepercent(float damagepercent);

    void add_reducedamage(float reducedamage);

    void add_stance(float stance);

    void add_critical(float critical);

    void add_critdamage(float critdamage);

    void set_critdamage(float critdamage);

    void set_shield_wdef(int32_t wdef);

    int32_t get_shield_wdef() const;

    void change_job(uint16_t id);

    int32_t calculate_damage(int32_t mobatk) const;

    int32_t calculate_magic_damage(int32_t mobatk) const;

    uint16_t get_stat(MapleStat::Id stat) const;

    int32_t get_total(EquipStat::Id stat) const;

    int32_t get_buffdelta(EquipStat::Id stat) const;

    const std::vector<int32_t> &get_buff_contributions(EquipStat::Id stat) const;

    Rectangle<int16_t> get_range() const;

    void set_mapid(int32_t id);

    int32_t get_mapid() const;

    uint8_t get_portal() const;

    int64_t get_exp() const;

    const std::string &get_name() const;

    const std::string &get_jobname() const;

    Weapon::Type get_weapontype() const;

    float get_mastery() const;

    float get_critical() const;

    float get_critdamage() const;

    float get_reducedamage() const;

    float get_bossdmg() const;

    float get_ignoredef() const;

    float get_damagepercent() const;

    float get_stance() const;

    float get_shelter() const;

    float get_resistance() const;

    int32_t get_maxdamage() const;

    int32_t get_mindamage() const;

    uint16_t get_honor() const;

    void set_attackspeed(int8_t speed);

    int8_t get_attackspeed() const;

    const Job &get_job() const;

    bool get_female() const;

private:
    int32_t calculate_accuracy() const;

    int32_t calculate_avoidance() const;

    int32_t get_primary_stat() const;

    int32_t get_secondary_stat() const;

    float get_multiplier() const;

    std::string name_;
    std::vector<int64_t> pet_ids_;
    Job job_;
    int64_t exp_;
    int32_t map_id_;
    uint8_t portal_;
    std::pair<int32_t, int8_t> rank_;
    std::pair<int32_t, int8_t> job_rank_;
    EnumMap<MapleStat::Id, uint16_t> base_stats_;
    EnumMap<EquipStat::Id, int32_t> total_stats_;
    EnumMap<EquipStat::Id, int32_t> buff_deltas_;
    EnumMap<EquipStat::Id, std::vector<int32_t>> buff_contributions_;
    EnumMap<EquipStat::Id, float> percentages_;
    int32_t max_damage_;
    int32_t min_damage_;
    uint16_t honor_;
    int8_t attack_speed_;
    int16_t projectile_range_;
    int32_t shield_wdef_;
    Weapon::Type weapon_type_;
    float mastery_;
    float critical_;
    float crit_damage_;
    float damage_percent_;
    float boss_dmg_;
    float ignore_def_;
    float stance_;
    float resist_status_;
    float reduce_damage_;
    bool female_;
};
}  // namespace ms
