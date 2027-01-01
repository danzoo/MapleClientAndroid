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
#include <memory>
#include <vector>

#include "SkillAction.h"
#include "SkillAffectedEffect.h"
#include "SkillHitEffect.h"
#include "SkillSound.h"
#include "SkillUseEffect.h"
#include "../SpecialMove.h"

namespace ms {
// The skill implementation of special move
class Skill : public SpecialMove {
public:
    Skill(int32_t skillid);

    void apply_useeffects(Char &user) const override;

    void apply_actions(Char &user, Attack::Type type) const override;

    void apply_stats(const Char &user, Attack &attack) const override;

    // 远程箭 (3000002) / 鹰眼 (4000001) grant extra bow / claw reach in raw pixels.
    // Shared by plain shots (Player::prepare_attack) and skills that replace their range.
    static int16_t ranged_range_bonus(const Char &user);

    void apply_hiteffects(const AttackUser &user,
                          Mob &target,
                          const HitFlash &flash) const override;

    int32_t get_hit_delay(const AttackUser &user) const override;

    void apply_hit_animation(const AttackUser &user,
                             Mob &target,
                             const HitFlash &flash) const override;

    void apply_affected_effects(Char &user) const override;

    std::vector<Animation> get_chain_bullets(const Char &user) const override;

    int32_t get_own_bullet(int32_t skill_level) const override;

    Animation get_explosion(uint8_t stage) const override;

    FallingEffectData get_falling_effect() const override;

    ThrowEffectData get_throw_effect() const override;

    BombData get_bomb() const override;

    Animation get_meso_explosion_burst() const override;

    AssaulterEffectData get_assaulter_effect() const override;

    int32_t get_shake_delay() const override;

    const std::vector<uint16_t> &get_muzzle_times() const override;

    const std::vector<Animation> &get_anchored_use_effects() const override;

    void play_impact_sound(float volume = 1.0f) const override;

    void reset_hit_budget() const override;

    void collect_textures(std::vector<const Texture *> &textures,
                          uint16_t level = 0,
                          int32_t skill_level = 0) const;

    bool is_attack() const override;

    bool is_skill() const override;

    bool is_charge_skill() const override;

    int32_t get_charge_time() const override;

    const ChannelData *get_channel() const override;

    void apply_channel_useeffects(Char &user) const override;

    void start_channel_sound() const override;

    void update_channel_useeffects(uint16_t timestep) const override;

    void stop_channel_useeffects() const override;

    int32_t get_id() const override;

    ForbidReason can_use(int32_t level,
                         Weapon::Type weapon,
                         const Job &job,
                         uint16_t hp,
                         uint16_t mp,
                         uint16_t bullets) const override;

private:
    std::unique_ptr<SkillAction> action_;
    std::unique_ptr<SkillSound> sound_;
    std::unique_ptr<SkillUseEffect> use_effect_;
    std::unique_ptr<SkillHitEffect> hit_effect_;
    std::unique_ptr<SkillAffectedEffect> affected_effects_;

    // Impact-centred lt/rb skills (Arrow Bomb / Inferno / Blizzard) reuse their hit
    // animations as explosion stages instead of per-mob weapon variants.
    Animation explosion_big_;
    Animation explosion_small_;

    // Chain Lightning's WZ `ball` node holds one animation per hop shape (ball/0,1,2).
    std::vector<Animation> chain_bullets_;

    // WZ `special` / `tile` barrage, empty for skills without those nodes.
    FallingEffectData falling_effect_;

    // Lobbed flight from the WZ `throw` node; invalid when the skill fires normally.
    ThrowEffectData throw_effect_;

    // Planted bomb from the WZ `bomb` node; invalid when the skill does not plant one.
    BombData bomb_;

    // 落叶斩 / 一出双击's dash trail from Effect.wz/BasicEff.img/Assaulter; invalid for
    // other skills.
    AssaulterEffectData assaulter_effect_;

    // WZ-time offsets of each muzzle-flash frame when the cast effect is a
    // [blank, (flash, residual)*, blank] sequence; one shot leaves on each flash.
    std::vector<uint16_t> muzzle_times_;

    // Skill `effect`/`effect0…` animations that are spawned on the map at the cast position
    // instead of attached to the caster (5111006 碎石乱击).
    std::vector<Animation> anchored_use_effects_;

    // WZ-time offset from the cast until the skill's delayed impact visuals start; 0 when
    // the skill shakes on its action's hit frame instead.
    int32_t shake_delay_ = 0;

    int32_t skill_id_;
    bool over_regular_;
    bool projectile_;
    bool preserve_rectangular_range_;
    // Multiple applied to the equipped weapon's knockback points, read from the skill img's
    // `knockback` node; 1 for every skill without one.
    uint8_t knockback_multiplier_ = 1;
    // WZ `hitOnMob`: hit/0 stays a per-mob hit effect instead of an explosion stage.
    bool hit_on_mob_;

    // Hold-to-charge (WZ `keydown` with prepare/time 0). `charge` adds a real hold: `time`
    // is the milliseconds to a full charge and `lt`/`rb` the fully charged blast rectangle.
    bool charge_skill_ = false;
    int32_t charge_time_ = 0;
    Rectangle<int16_t> charge_range_;

    // Hold-to-repeat channel (5221004 金属风暴): prepare/keydown/keydown0/keydownend runs.
    ChannelData channel_;
    // WZ `effect_ship/lt` + `rb`: hitbox replacing the level box while riding the battleship.
    Rectangle<int16_t> ship_range_;
};
}  // namespace ms