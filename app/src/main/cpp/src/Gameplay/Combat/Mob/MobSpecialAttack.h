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

#include "../../../Audio/Audio.h"
#include "../../../Graphics/Animation.h"
#include "../../../Template/Rectangle.h"
#include "MobSkillHitEffect.h"
#include "MobSkillUseEffect.h"

namespace ms {
class Mob;

// The attack implementation of special move
class MobSpecialAttack {
public:
    MobSpecialAttack(int32_t mob_id, int32_t move_id);

    void apply_useeffects(Mob &mob) const;

    void apply_hiteffects(Mob &mob) const;

    // WZ Sound/Mob.img/<mob>/CharDam<n>: played when this attack lands on the character.
    const Sound &get_char_dam_sound() const { return char_dam_sound_; }

    bool is_attack() const;

    bool is_skill() const;

    int32_t get_id() const;

    bool has_range() const { return has_range_; }

    const Rectangle<int16_t> &get_range() const { return range_; }

    bool is_magic() const { return magic_; }

    int32_t get_pad_damage() const { return pad_damage_; }

    int32_t get_mad_damage() const { return mad_damage_; }

    int32_t get_attack_after() const { return attack_after_; }

    int32_t get_effect_after() const { return effect_after_; }

    int32_t get_con_mp() const { return con_mp_; }

    int32_t get_level() const { return level_; }

    bool is_deadly_attack() const { return deadly_attack_; }

    int32_t get_disease() const { return disease_; }

    int32_t get_mp_burn() const { return mp_burn_; }

    bool has_ball() const { return has_ball_; }

    const Animation &get_ball() const { return ball_; }

    int32_t get_bullet_speed() const { return bullet_speed_; }

    bool has_ball_start() const { return has_ball_start_; }

    // WZ attackN/info/ballStart: mouth anchor relative to the feet anchor in the art's default
    // (facing-left) orientation.
    Point<int16_t> get_ball_start() const { return ball_start_; }

    bool has_hit() const { return has_hit_; }

    const Animation &get_hit() const { return hit_; }

private:
    std::unique_ptr<MobSkillUseEffect> use_effect_;
    std::unique_ptr<MobSkillHitEffect> hit_effect_;

    int32_t move_id_;
    bool has_range_ = false;
    Rectangle<int16_t> range_;
    bool magic_ = false;
    int32_t pad_damage_ = 0;
    int32_t mad_damage_ = 0;
    int32_t attack_after_ = 0;
    int32_t effect_after_ = 0;
    int32_t con_mp_ = 0;
    int32_t level_ = 0;
    bool deadly_attack_ = false;
    int32_t disease_ = 0;
    int32_t mp_burn_ = 0;
    bool has_ball_ = false;
    Animation ball_;
    int32_t bullet_speed_ = 0;
    bool has_ball_start_ = false;
    Point<int16_t> ball_start_;
    bool has_hit_ = false;
    Animation hit_;
    // Sound/Mob.img/<mob>/Attack<n> and CharDam<n> for this attack slot.
    Sound use_sound_;
    Sound char_dam_sound_;
};
}  // namespace ms