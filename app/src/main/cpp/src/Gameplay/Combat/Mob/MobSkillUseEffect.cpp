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
#include "MobSkillUseEffect.h"

#include "../../MapleMap/Mob.h"

namespace ms {
MobUseEffectVisual::MobUseEffectVisual(const img::node &src) {
    animation_ = src;
    z_ = src["z"];
}

void MobUseEffectVisual::apply(Mob &mob,
                               const std::vector<Point<int16_t>> &shifts,
                               bool flip) const {
    if (!animation_.is_animated() && animation_.get_total_delay() == 0) {
        return;
    }
    for (const auto &shift : shifts) {
        mob.show_effect(animation_, shift, z_, flip);
    }
}

MobSingleUseEffect::MobSingleUseEffect(const img::node &src) :
    effect_(src["effect"]) {}

void MobSingleUseEffect::apply(Mob &mob) const {
    apply(mob, { Point<int16_t>(0, 0) }, false);
}

void MobSingleUseEffect::apply(Mob &mob,
                               const std::vector<Point<int16_t>> &shifts,
                               bool flip) const {
    effect_.apply(mob, shifts, flip);
}

MobMultiUseEffect::MobMultiUseEffect(const img::node &src, bool area_warning) {
    if (area_warning) {
        warnings_.emplace_back(src["areaWarning"]);
    }

    effects_.emplace_back(src["effect"]);

    img::node effect0 = src["effect0"]["0"];
    if (effect0.size() > 0) {
        effects_.emplace_back(effect0);
    }
}

void MobMultiUseEffect::apply(Mob &mob) const {
    const std::vector<Point<int16_t>> shift{ Point<int16_t>(0, 0) };
    apply_warning(mob, shift, false);
    apply(mob, shift, false);
}

void MobMultiUseEffect::apply(Mob &mob,
                              const std::vector<Point<int16_t>> &shifts,
                              bool flip) const {
    for (const auto &effect : effects_) {
        effect.apply(mob, shifts, flip);
    }
}

void MobMultiUseEffect::apply_warning(
    Mob &mob,
    const std::vector<Point<int16_t>> &shifts,
    bool flip) const {
    for (const auto &warning : warnings_) {
        warning.apply(mob, shifts, flip);
    }
}
}  // namespace ms
