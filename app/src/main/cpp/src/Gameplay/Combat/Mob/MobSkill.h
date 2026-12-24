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

#include <memory>

#include "../../../Graphics/Animation.h"
#include "../../../Template/Rectangle.h"
#include "MobSkillHitEffect.h"
#include "MobSkillUseEffect.h"

namespace ms {
class Mob;

struct MobBuff {
    int64_t time = 0;
    Animation anim;
};

// The skill implementation of special move
class MobSkill {
public:
    MobSkill(int32_t skillid, int32_t level);

    void apply_useeffects(Mob &mob) const;

    void apply_hiteffects(Mob &mob) const;

    bool is_attack() const;

    bool is_skill() const;

    bool is_buff() const;

    int32_t get_id() const;

    uint8_t get_level() const { return level_; }

    MobBuff get_buff() const { return buff_; }

    bool has_range() const { return has_range_; }

    const Rectangle<int16_t> &get_range() const { return range_; }

    int32_t get_interval_ms() const { return interval_ms_; }

    int32_t get_time_ms() const { return time_ms_; }

    int32_t get_mp_con() const { return mp_con_; }

    int32_t get_hp_threshold() const { return hp_threshold_; }

    float get_prop() const { return prop_; }

    bool is_targeted() const { return skill_id_ >= 120 && skill_id_ <= 136; }

private:
    std::unique_ptr<MobSkillUseEffect> use_effect_;
    std::unique_ptr<MobSkillHitEffect> hit_effect_;

    int32_t skill_id_;
    uint8_t level_;
    bool has_range_ = false;
    Rectangle<int16_t> range_;
    int32_t interval_ms_ = 0;
    int32_t time_ms_ = 0;
    int32_t mp_con_ = 0;
    int32_t hp_threshold_ = 100;
    float prop_ = 1.0f;

    MobBuff buff_;
};
}  // namespace ms