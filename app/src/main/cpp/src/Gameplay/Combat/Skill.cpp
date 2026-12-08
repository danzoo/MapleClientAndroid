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
#include "Skill.h"

#include <algorithm>
#include <vector>

#include <imgwz/wz.hpp>

#include "../../Character/SkillId.h"
#include "../../Constants.h"
#include "../../Data/SkillData.h"
#include "StringHandling.h"

namespace ms {
namespace {
// Traverse only the custom afterimage subtree, not effect/hit animations.
// UOL nodes can share an ancestor's child records; visit each node identity only once.
bool has_rectangle(const img::node &node) {
    std::vector<img::node> pending { node };
    std::vector<img::node> visited;
    while (!pending.empty()) {
        const img::node current = pending.back();
        pending.pop_back();
        if (!current || std::find(visited.begin(), visited.end(), current) != visited.end()) {
            continue;
        }
        visited.push_back(current);
        if (static_cast<bool>(current["lt"]) || static_cast<bool>(current["rb"])) {
            return true;
        }
        for (const img::node &child : current) {
            pending.push_back(child);
        }
    }
    return false;
}
}  // namespace

Skill::Skill(int32_t id) : skill_id_(id) {
    const SkillData &data = SkillData::get(skill_id_);

    std::string strid;

    if (skill_id_ < 10000000) {
        strid = string_format::extend_id(skill_id_, 7);
    } else {
        strid = std::to_string(skill_id_);
    }

    img::node src = img::wz::skill[strid.substr(0, 3) + ".img"]["skill"][strid];

    // Node existence, not vector values or range emptiness, protects explicit rectangles.
    preserve_rectangular_range_ = static_cast<bool>(src["lt"])
                                  || static_cast<bool>(src["rb"])
                                  || has_rectangle(src["afterimage"]);
    for (const img::node &level : src["level"]) {
        if (static_cast<bool>(level["lt"]) || static_cast<bool>(level["rb"])) {
            preserve_rectangular_range_ = true;
            break;
        }
    }

    projectile_ = true;
    over_regular_ = false;

    sound_ = std::make_unique<SingleSkillSound>(strid);

    bool has_affected_effect = src["affected"].size() > 0;
    bool by_level_effect = src["CharLevel"]["10"]["effect"].size() > 0;
    bool multi_effect = src["effect0"].size() > 0;

    if (has_affected_effect) {
        affected_effects_ = std::make_unique<SingleAffectedEffect>(src);
    } else {
        affected_effects_ = std::make_unique<NoAffectedEffect>();
    }

    if (by_level_effect) {
        use_effect_ = std::make_unique<ByLevelUseEffect>(src);
    } else if (multi_effect) {
        use_effect_ = std::make_unique<MultiUseEffect>(src);
    } else {
        bool is_animation =
            src["effect"]["0"].data_type() == img::node::type::bitmap;
        bool has_effect1 = src["effect"]["1"].size() > 0;

        if (is_animation) {
            use_effect_ = std::make_unique<SingleUseEffect>(src);
        } else if (has_effect1) {
            use_effect_ = std::make_unique<TwoHandedUseEffect>(src);
        } else {
            switch (skill_id_) {
                case SkillId::IRON_BODY:
                case SkillId::MAGIC_ARMOR:
                    use_effect_ = std::make_unique<IronBodyUseEffect>();
                    break;
                default: use_effect_ = std::make_unique<NoUseEffect>(); break;
            }
        }
    }

    bool by_level_hit = src["CharLevel"]["10"]["hit"].size() > 0;
    bool by_skill_level_hit = src["level"]["1"]["hit"].size() > 0;
    bool has_hit0 = src["hit"]["0"].size() > 0;
    bool has_hit1 = src["hit"]["1"].size() > 0;

    if (by_level_hit) {
        if (has_hit0 && has_hit1) {
            hit_effect_ = std::make_unique<ByLevelTwoHandedHitEffect>(src);
        } else {
            hit_effect_ = std::make_unique<ByLevelHitEffect>(src);
        }
    } else if (by_skill_level_hit) {
        hit_effect_ = std::make_unique<BySkillLevelHitEffect>(src);
    } else if (has_hit0 && has_hit1) {
        hit_effect_ = std::make_unique<TwoHandedHitEffect>(src);
    } else if (has_hit0) {
        hit_effect_ = std::make_unique<SingleHitEffect>(src);
    } else {
        hit_effect_ = std::make_unique<NoHitEffect>();
    }

    if (skill_id_ == SkillId::ARROW_BOMB && has_hit0 && has_hit1) {
        // The game treats hit/0 and hit/1 as two weapon variants for most skills, but for
        // Arrow Bomb they are the 9-frame primary blast and the 4-frame chain blast. Combat
        // spawns them at world positions; the generic per-mob hit animation must not also fire.
        hit_effect_ = std::make_unique<NoHitEffect>();
        explosion_big_ = Animation(src["hit"]["0"]);
        explosion_small_ = Animation(src["hit"]["1"]);
    }

    bool has_action0 = src["action"]["0"].data_type() == img::node::type::string;
    bool has_action1 = src["action"]["1"].data_type() == img::node::type::string;

    if (has_action0 && has_action1) {
        action_ = std::make_unique<TwoHandedAction>(src);
    } else if (has_action0) {
        action_ = std::make_unique<SingleAction>(src);
    } else if (data.is_attack()) {
        bool by_level =
            src["level"]["1"]["action"].data_type() == img::node::type::string;

        if (by_level) {
            action_ = std::make_unique<ByLevelAction>(src, skill_id_);
        } else {
            action_ = std::make_unique<RegularAction>();
            over_regular_ = true;
        }
    } else {
        action_ = std::make_unique<NoAction>();
    }

    bool has_ball = src["ball"].size() > 0;
    bool by_level_ball = src["level"]["1"]["ball"].size() > 0;

    if (by_level_ball) {
        bullet_ = std::make_unique<BySkillLevelBullet>(src, skill_id_);
    } else if (has_ball) {
        bullet_ = std::make_unique<SingleBullet>(src);
    } else {
        bullet_ = std::make_unique<RegularBullet>();
        projectile_ = false;
    }
}

void Skill::apply_useeffects(Char &user) const {
    use_effect_->apply(user);

    sound_->play_use();
}

void Skill::apply_actions(Char &user, Attack::Type type) const {
    action_->apply(user, type);
}

void Skill::apply_stats(const Char &user, Attack &attack) const {
    attack.skill = skill_id_;
    attack.preserve_rectangular_range = preserve_rectangular_range_;

    int32_t level = user.get_skilllevel(skill_id_);
    const SkillData &data = SkillData::get(skill_id_);
    const SkillData::Stats stats = data.get_stats(level);

    if (stats.fixdamage) {
        attack.fixdamage = stats.fixdamage;
        attack.damagetype = Attack::DMG_FIXED;
    } else if (stats.matk) {
        attack.matk += stats.matk;
        attack.damagetype = Attack::DMG_MAGIC;
    } else {
        attack.mindamage *= stats.damage;
        attack.maxdamage *= stats.damage;
        attack.damagetype = Attack::DMG_WEAPON;
    }

    attack.critical += stats.critical;
    attack.ignoredef += stats.ignoredef;
    attack.mobcount = stats.mobcount;
    attack.hrange = stats.hrange;

    switch (attack.type) {
        case Attack::RANGED: attack.hitcount = stats.bulletcount; break;
        default: attack.hitcount = stats.attackcount; break;
    }

    const bool default_ranged_range = !preserve_rectangular_range_ && stats.range.empty()
                                      && (projectile_ || attack.bullet != 0
                                          || (stats.matk != 0 && data.is_ranged()));
    if (!stats.range.empty()) {
        attack.range = stats.range;
    } else if (default_ranged_range) {
        // Use the unmodified basic-arrow geometry for unspecified projectile/ranged magic
        // skills, including Magic Claw without a ball. Never inherit weapon/passive reach.
        attack.range = Rectangle<int16_t>(Constants::DEFAULT_RANGED_LT,
                                          Constants::DEFAULT_RANGED_RB);
        attack.hrange = 1.0f;
    }

    // 3101005's img lt/rb is the explosion radius, not the arrow's own hit strip. The WZ box
    // stays untouched for the server's explosion AoE, but arrow target selection and flight
    // distance must use the same default bow strip as a plain shot: 370px reach, 192px tall,
    // tapered from the feet instead of the 130px explosion rectangle.
    if (skill_id_ == SkillId::ARROW_BOMB) {
        attack.range = Rectangle<int16_t>(Constants::DEFAULT_RANGED_LT,
                                          Constants::DEFAULT_RANGED_RB);
        attack.preserve_rectangular_range = false;
        attack.hrange = 1.0f;
    }

    if (projectile_ && !attack.bullet) {
        switch (skill_id_) {
            case SkillId::THREE_SNAILS:
                switch (level) {
                    case 1: attack.bullet = 4000019; break;
                    case 2: attack.bullet = 4000000; break;
                    case 3: attack.bullet = 4000016; break;
                }
                break;
            default: attack.bullet = skill_id_; break;
        }
    }

    // Melee attacks without an img lt/rb (or a skill afterimage rectangle) inherit the
    // equipped weapon's afterimage hitbox. This covers skills with their own action too,
    // e.g. 4201005 Savage Blow uses action "savage" and must not fall back to the 400px
    // feet-origin cone meant for ranged/fallback skills.
    if (attack.type == Attack::CLOSE && !projectile_ && attack.bullet == 0
        && !default_ranged_range && stats.range.empty() && !preserve_rectangular_range_) {
        const Rectangle<int16_t> weapon_range = user.get_afterimage().get_range();

        if (!weapon_range.empty()) {
            attack.range = weapon_range;
            attack.preserve_rectangular_range = true;
        }
    }

    if (over_regular_) {
        attack.stance = user.get_look().get_stance();

        if (attack.preserve_rectangular_range && skill_id_ == SkillId::SLASH_BLAST) {
            // Its weapon afterimage is drawn without the skill level's range multiplier.
            attack.hrange = 1.0f;
        }
    }
}

void Skill::apply_hiteffects(const AttackUser &user, Mob &target) const {
    hit_effect_->apply(user, target);

    sound_->play_hit();
}

void Skill::apply_affected_effects(Char &user) const {
    affected_effects_->apply(user);
}

Animation Skill::get_bullet(const Char &user, int32_t bulletid) const {
    return bullet_->get(user, bulletid);
}

Animation Skill::get_explosion(uint8_t stage) const {
    if (skill_id_ != SkillId::ARROW_BOMB) {
        return Animation();
    }

    return stage == 2 ? explosion_small_ : explosion_big_;
}

void Skill::collect_textures(std::vector<const Texture *> &textures) const {
    if (use_effect_) {
        use_effect_->collect_textures(textures);
    }
    if (hit_effect_) {
        hit_effect_->collect_textures(textures);
    }
    if (affected_effects_) {
        affected_effects_->collect_textures(textures);
    }
    if (bullet_) {
        bullet_->collect_textures(textures);
    }
    if (skill_id_ == SkillId::ARROW_BOMB) {
        explosion_big_.collect_textures(textures);
        explosion_small_.collect_textures(textures);
    }
}

bool Skill::is_attack() const {
    return SkillData::get(skill_id_).is_attack();
}

bool Skill::is_skill() const {
    return true;
}

int32_t Skill::get_id() const {
    return skill_id_;
}

SpecialMove::ForbidReason Skill::can_use(int32_t level,
                                         Weapon::Type weapon,
                                         const Job &job,
                                         uint16_t hp,
                                         uint16_t mp,
                                         uint16_t bullets) const {
    if (level <= 0 || level > SkillData::get(skill_id_).get_masterlevel()) {
        return FBR_OTHER;
    }

    if (job.can_use(skill_id_) == false) {
        return FBR_OTHER;
    }

    const SkillData::Stats stats = SkillData::get(skill_id_).get_stats(level);

    if (!SkillData::get(skill_id_).is_weapon_allowed(weapon)) {
        return FBR_WEAPONTYPE;
    }

    if (hp <= stats.hpcost) {
        return FBR_HPCOST;
    }

    if (mp < stats.mpcost) {
        return FBR_MPCOST;
    }

    // Ordinary buffs default to zero ammunition cost, but explicit costs (Shadow Stars)
    // must still be checked before the server consumes HP/MP.
    if (!is_attack()) {
        return bullets >= stats.bulletcost ? FBR_NONE : FBR_BULLETCOST;
    }

    // Power Knockback swings the weapon itself and does not need arrows.
    if (skill_id_ == SkillId::POWER_KNOCKBACK_BOW
        || skill_id_ == SkillId::POWER_KNOCKBACK_CROSSBOW) {
        return FBR_NONE;
    }

    switch (weapon) {
        case Weapon::BOW:
        case Weapon::CROSSBOW:
        case Weapon::CLAW:
        case Weapon::GUN:
            return (bullets >= stats.bulletcost) ? FBR_NONE : FBR_BULLETCOST;
        default: return FBR_NONE;
    }
}
}  // namespace ms