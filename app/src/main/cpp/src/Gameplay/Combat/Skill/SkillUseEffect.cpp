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
#include "SkillUseEffect.h"

#include "StringHandling.h"

namespace ms {
namespace {
// 1111002/effect's rune circle centre sits at (-4, -47) from the feet anchor when unflipped
// and mirrors to (+4, -47) when facing right; the persistent swirl is drawn at (-1, -34).
// Shift the cast animation by the difference so both share the same centre.
constexpr Point<int16_t> COMBO_CAST_OFFSET_LEFT(3, 13);
constexpr Point<int16_t> COMBO_CAST_OFFSET_RIGHT(-5, 13);
// 1311005/effect's canvas origin is the circle centre (80,80) so the emblem expands
// outward from its own centre; shift it from the feet anchor back onto the body
// (the original origin was (81,152)).
constexpr Point<int16_t> SACRIFICE_CAST_OFFSET(-1, -72);
}  // namespace

SingleUseEffect::SingleUseEffect(const img::node &src) :
    effect_(src["effect"], src["effect_ship"]) {}

void SingleUseEffect::apply(Char &target, float speed) const {
    effect_.apply(target, speed);
}

void SingleUseEffect::collect_textures(
    std::vector<const Texture *> &textures,
    uint16_t,
    int32_t) const {
    effect_.collect_textures(textures);
}

ComboUseEffect::ComboUseEffect(const img::node &src) :
    effect_(src["effect"]) {}

void ComboUseEffect::apply(Char &target, float speed) const {
    effect_.apply(target,
                  target.getflip() ? COMBO_CAST_OFFSET_RIGHT
                                   : COMBO_CAST_OFFSET_LEFT,
                  speed);
}

void ComboUseEffect::collect_textures(
    std::vector<const Texture *> &textures,
    uint16_t,
    int32_t) const {
    effect_.collect_textures(textures);
}

SacrificeUseEffect::SacrificeUseEffect(const img::node &src) :
    effect_(src["effect"]) {}

void SacrificeUseEffect::apply(Char &target, float speed) const {
    effect_.apply(target, SACRIFICE_CAST_OFFSET, speed);
}

void SacrificeUseEffect::collect_textures(
    std::vector<const Texture *> &textures,
    uint16_t,
    int32_t) const {
    effect_.collect_textures(textures);
}

PrepareUseEffect::PrepareUseEffect(const img::node &src) :
    effect_(src["prepare"]) {}

void PrepareUseEffect::apply(Char &target, float speed) const {
    effect_.apply(target, speed);
}

void PrepareUseEffect::collect_textures(
    std::vector<const Texture *> &textures,
    uint16_t,
    int32_t) const {
    effect_.collect_textures(textures);
}

TwoHandedUseEffect::TwoHandedUseEffect(const img::node &src) :
    effects_(src["effect"]["0"], src["effect"]["1"]) {}

void TwoHandedUseEffect::apply(Char &target, float speed) const {
    bool twohanded = target.is_twohanded();
    effects_[twohanded].apply(target, speed);
}

void TwoHandedUseEffect::collect_textures(
    std::vector<const Texture *> &textures,
    uint16_t,
    int32_t) const {
    effects_[false].collect_textures(textures);
    effects_[true].collect_textures(textures);
}

MultiUseEffect::MultiUseEffect(const img::node &src) {
    int8_t no = -1;
    img::node sub = src["effect"];

    while (sub) {
        effects_.push_back(sub);

        no++;
        sub = src["effect" + std::to_string(no)];
    }
}

void MultiUseEffect::apply(Char &target, float speed) const {
    for (const auto &effect : effects_) {
        effect.apply(target, speed);
    }
}

void MultiUseEffect::collect_textures(
    std::vector<const Texture *> &textures,
    uint16_t,
    int32_t) const {
    for (const auto &effect : effects_) {
        effect.collect_textures(textures);
    }
}

ByLevelUseEffect::ByLevelUseEffect(const img::node &src) {
    for (const auto &sub : src["CharLevel"]) {
        auto level = string_conversion::or_zero<uint16_t>(sub.name());
        effects_.emplace(level, sub["effect"]);
    }
}

void ByLevelUseEffect::apply(Char &target, float speed) const {
    if (effects_.empty()) {
        return;
    }

    uint16_t level = target.get_level();
    auto iter = effects_.begin();
    for (; iter != effects_.end() && level > iter->first; ++iter) {
    }

    if (iter != effects_.begin()) {
        iter--;
    }

    iter->second.apply(target, speed);
}

void ByLevelUseEffect::collect_textures(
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

void IronBodyUseEffect::apply(Char &target, float) const {
    target.show_iron_body();
}
}  // namespace ms