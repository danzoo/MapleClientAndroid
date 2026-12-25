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
#include <imgwz/wz.hpp>
#include <vector>

#include "../../../Graphics/Animation.h"
#include "../../../Template/Point.h"

namespace ms {
class Mob;

class MobUseEffectVisual {
public:
    MobUseEffectVisual(const img::node &src);

    void apply(Mob &mob,
               const std::vector<Point<int16_t>> &shifts,
               bool flip) const;

private:
    Animation animation_;
    int8_t z_ = 0;
};

class MobSkillUseEffect {
public:
    virtual ~MobSkillUseEffect() = default;

    virtual void apply(Mob &mob) const = 0;

    // Area attacks repeat each effect over every tile of the attack row. `shifts` are the tile
    // centres in the mob's feet-local frame, already mirrored to match its facing.
    virtual void apply(Mob &mob,
                       const std::vector<Point<int16_t>> &shifts,
                       bool flip) const = 0;

    // Telegraphed attacks (areaWarning) show their warning at attack start, while the damaging
    // effect waits for WZ effectAfter.
    virtual void apply_warning(Mob &mob,
                               const std::vector<Point<int16_t>> &shifts,
                               bool flip) const {
        (void)mob;
        (void)shifts;
        (void)flip;
    }
};

// An effect which displays an animation over the mob's position
class MobSingleUseEffect : public MobSkillUseEffect {
public:
    MobSingleUseEffect(const img::node &src);

    void apply(Mob &mob) const override;

    void apply(Mob &mob,
               const std::vector<Point<int16_t>> &shifts,
               bool flip) const override;

private:
    MobUseEffectVisual effect_;
};

// An effect which displays multiple animations over the mob's position
class MobMultiUseEffect : public MobSkillUseEffect {
public:
    MobMultiUseEffect(const img::node &src, bool area_warning = false);

    void apply(Mob &mob) const override;

    void apply(Mob &mob,
               const std::vector<Point<int16_t>> &shifts,
               bool flip) const override;

    void apply_warning(Mob &mob,
                       const std::vector<Point<int16_t>> &shifts,
                       bool flip) const override;

private:
    std::vector<MobUseEffectVisual> warnings_;
    std::vector<MobUseEffectVisual> effects_;
};
}  // namespace ms
