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
#include "SkillHitEffect.h"

#include <algorithm>
#include <utility>

#include "../../../Util/Randomizer.h"
#include "../../Stage.h"
#include "StringHandling.h"

namespace ms {
BandOfThievesHitEffect::BandOfThievesHitEffect(const img::node &src) :
    hit0_(src["hit"]["0"]) {
    for (const auto &sub : src["hit"]) {
        if (string_conversion::or_default<int32_t>(sub.name(), 0) >= 1) {
            clones_.emplace_back(sub);
        }
    }
}

void BandOfThievesHitEffect::apply(const AttackUser &user,
                                   Mob &target,
                                   const HitFlash &flash) const {
    hit0_.apply(user, target, flash);

    if (clones_.empty()) {
        return;
    }

    Randomizer randomizer;
    const auto index = static_cast<size_t>(randomizer.next_int<int32_t>(
        0, static_cast<int32_t>(clones_.size())));
    const Effect &clone = clones_[index];
    const Point<int16_t> position =
        target.get_position() + clone.shift_for(user, target, flash);
    Stage::get().get_combat().spawn_world_effect(clone.get_animation(), position,
                                                 user.flip);
}

void BandOfThievesHitEffect::collect_textures(
    std::vector<const Texture *> &textures,
    uint16_t,
    int32_t) const {
    hit0_.collect_textures(textures);
    for (const Effect &clone : clones_) {
        clone.collect_textures(textures);
    }
}

BarrageHitEffect::BarrageHitEffect(const img::node &src) :
    hit_(src["hit"]["0"]),
    hit0_(src["hit0"]["0"]),
    hit1_(src["hit1"]["0"]) {}

void BarrageHitEffect::apply(const AttackUser &user,
                             Mob &target,
                             const HitFlash &flash) const {
    if (user.hit_index != 0) {
        return;
    }

    hit_.apply_timed(user, target, flash, EFFECT_KEY_BARRAGE);
    hit0_.apply_timed(user, target, flash, EFFECT_KEY_BARRAGE + 1);
    hit1_.apply_timed(user, target, flash, EFFECT_KEY_BARRAGE + 2);
}

void BarrageHitEffect::collect_textures(
    std::vector<const Texture *> &textures,
    uint16_t,
    int32_t) const {
    hit_.collect_textures(textures);
    hit0_.collect_textures(textures);
    hit1_.collect_textures(textures);
}

MesoExplosionHitEffect::MesoExplosionHitEffect(const img::node &src) {
    std::vector<std::pair<int32_t, img::node>> variants;
    for (const auto &sub : src["hit"]) {
        if (sub.size() > 0) {
            variants.emplace_back(
                string_conversion::or_default<int32_t>(sub.name(), 0), sub);
        }
    }

    std::sort(variants.begin(), variants.end(),
              [](const auto &left, const auto &right) {
                  return left.first < right.first;
              });
    for (const auto &[index, node] : variants) {
        variants_.emplace_back(node);
    }
}

void MesoExplosionHitEffect::apply(const AttackUser &user,
                                   Mob &target,
                                   const HitFlash &flash) const {
    if (user.hit_index != 0 || variants_.empty()) {
        return;
    }

    Randomizer randomizer;
    const auto index = static_cast<size_t>(randomizer.next_int<int32_t>(
        0, static_cast<int32_t>(variants_.size())));
    variants_[index].apply(user, target, flash);
}

void MesoExplosionHitEffect::collect_textures(
    std::vector<const Texture *> &textures,
    uint16_t,
    int32_t) const {
    for (const Effect &variant : variants_) {
        variant.collect_textures(textures);
    }
}

Animation MesoExplosionHitEffect::get_random_hit_animation() const {
    if (variants_.empty()) {
        return Animation();
    }

    Randomizer randomizer;
    const auto index = static_cast<size_t>(randomizer.next_int<int32_t>(
        0, static_cast<int32_t>(variants_.size())));
    return variants_[index].get_animation();
}

SingleHitEffect::SingleHitEffect(const img::node &src) :
    effect_(src["hit"]["0"]) {}

void SingleHitEffect::apply(const AttackUser &user,
                            Mob &target,
                            const HitFlash &flash) const {
    effect_.apply(user, target, flash);
}

void SingleHitEffect::collect_textures(
    std::vector<const Texture *> &textures,
    uint16_t,
    int32_t) const {
    effect_.collect_textures(textures);
}

TwoHandedHitEffect::TwoHandedHitEffect(const img::node &src) :
    effects_(src["hit"]["0"], src["hit"]["1"]) {}

void TwoHandedHitEffect::apply(const AttackUser &user,
                               Mob &target,
                               const HitFlash &flash) const {
    effects_[user.second_weapon].apply(user, target, flash);
}

void TwoHandedHitEffect::collect_textures(
    std::vector<const Texture *> &textures,
    uint16_t,
    int32_t) const {
    effects_[false].collect_textures(textures);
    effects_[true].collect_textures(textures);
}

ByLevelHitEffect::ByLevelHitEffect(const img::node &src) {
    for (const auto &sub : src["CharLevel"]) {
        uint16_t level = string_conversion::or_zero<uint16_t>(sub.name());
        effects_.emplace(level, sub["hit"]["0"]);
    }
}

void ByLevelHitEffect::apply(const AttackUser &user,
                             Mob &target,
                             const HitFlash &flash) const {
    if (effects_.empty()) {
        return;
    }

    auto iter = effects_.begin();
    for (; iter != effects_.end() && user.level > iter->first; ++iter) {
    }

    if (iter != effects_.begin()) {
        iter--;
    }

    iter->second.apply(user, target, flash);
}

void ByLevelHitEffect::collect_textures(
    std::vector<const Texture *> &textures,
    uint16_t level,
    int32_t) const {
    // Only the variant apply() would pick for this character level can ever be drawn.
    if (effects_.empty()) {
        return;
    }

    auto iter = effects_.begin();
    for (; iter != effects_.end() && level > iter->first; ++iter) {
    }

    if (iter != effects_.begin()) {
        iter--;
    }

    iter->second.collect_textures(textures);
}

ByLevelTwoHandedHitEffect::ByLevelTwoHandedHitEffect(const img::node &src) {
    for (const auto &sub : src["CharLevel"]) {
        auto level = string_conversion::or_zero<uint16_t>(sub.name());

        effects_.emplace(
            std::piecewise_construct,
            std::forward_as_tuple(level),
            std::forward_as_tuple(sub["hit"]["0"], sub["hit"]["1"]));
    }
}

void ByLevelTwoHandedHitEffect::apply(const AttackUser &user,
                                      Mob &target,
                                      const HitFlash &flash) const {
    if (effects_.empty()) {
        return;
    }

    auto iter = effects_.begin();
    for (; iter != effects_.end() && user.level > iter->first; ++iter) {
    }

    if (iter != effects_.begin()) {
        iter--;
    }

    iter->second[user.second_weapon].apply(user, target, flash);
}

void ByLevelTwoHandedHitEffect::collect_textures(
    std::vector<const Texture *> &textures,
    uint16_t level,
    int32_t) const {
    // Only the variant apply() would pick for this character level can ever be drawn; both
    // weapon layouts are kept because the equipped weapon is not part of the warm pass.
    if (effects_.empty()) {
        return;
    }

    auto iter = effects_.begin();
    for (; iter != effects_.end() && level > iter->first; ++iter) {
    }

    if (iter != effects_.begin()) {
        iter--;
    }

    iter->second[false].collect_textures(textures);
    iter->second[true].collect_textures(textures);
}

BySkillLevelHitEffect::BySkillLevelHitEffect(const img::node &src) {
    for (const auto &sub : src["level"]) {
        auto level = string_conversion::or_zero<int32_t>(sub.name());
        effects_.emplace(level, sub["hit"]["0"]);
    }
}

void BySkillLevelHitEffect::apply(const AttackUser &user,
                                  Mob &target,
                                  const HitFlash &flash) const {
    auto iter = effects_.find(user.skill_level);

    if (iter != effects_.end()) {
        iter->second.apply(user, target, flash);
    }
}

void BySkillLevelHitEffect::collect_textures(
    std::vector<const Texture *> &textures,
    uint16_t,
    int32_t skill_level) const {
    auto iter = effects_.find(skill_level);
    if (iter != effects_.end()) {
        iter->second.collect_textures(textures);
    }
}
}  // namespace ms