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

#include <vector>

#include "../../Template/BoolPair.h"
#include "../MapleMap/Mob.h"

namespace ms {
// Interface for hit effects, animations applied to a mob for each hit.
class SkillHitEffect {
public:
    virtual ~SkillHitEffect() = default;

    virtual void apply(const AttackUser &user,
                       Mob &target,
                       bool hit_on_arrow_line = false,
                       int16_t arrow_line_y = 0) const = 0;

    virtual void collect_textures(std::vector<const Texture *> &textures) const {}

protected:
    class Effect {
    public:
        Effect(const img::node &src) {
            animation_ = src;
            pos_ = src["pos"];
            z_ = src["z"];
        }

        void apply(Mob &target,
                   bool flip,
                   bool hit_on_arrow_line,
                   int16_t arrow_line_y) const {
            Point<int16_t> shift;

            if (hit_on_arrow_line) {
                // Piercing arrows fly level, so the flash belongs on the line they cross the
                // body at, not above the mob's head. Keep it centred on the body horizontally.
                const Point<int16_t> body = target.get_body_position();
                const Point<int16_t> feet = target.get_position();
                shift = { static_cast<int16_t>(body.x() - feet.x()),
                          static_cast<int16_t>(arrow_line_y - feet.y()) };
            } else {
                switch (pos_) {
                    case 0: shift = target.get_head_position() - target.get_position(); break;
                    default: break;
                }
            }

            // One keyed instance per mob: a fresh hit restarts the crystal
            // instead of stacking a second copy at a different phase. All
            // targets therefore play the same frames at the same rate.
            target.show_effect(animation_, shift, z_, flip, EFFECT_KEY_HIT);
        }

        void collect_textures(std::vector<const Texture *> &textures) const {
            animation_.collect_textures(textures);
        }

    private:
        Animation animation_;
        int8_t pos_;
        int8_t z_;
    };
};

// No animation
class NoHitEffect : public SkillHitEffect {
public:
    void apply(const AttackUser &, Mob &, bool, int16_t) const override {}
};

// A single animation
class SingleHitEffect : public SkillHitEffect {
public:
    SingleHitEffect(const img::node &src);

    void apply(const AttackUser &user,
               Mob &target,
               bool hit_on_arrow_line,
               int16_t arrow_line_y) const override;

    void collect_textures(std::vector<const Texture *> &textures) const override;

private:
    Effect effect_;
};

// The animation changes depending on the weapon used
class TwoHandedHitEffect : public SkillHitEffect {
public:
    TwoHandedHitEffect(const img::node &src);

    void apply(const AttackUser &user,
               Mob &target,
               bool hit_on_arrow_line,
               int16_t arrow_line_y) const override;

    void collect_textures(std::vector<const Texture *> &textures) const override;

private:
    BoolPair<Effect> effects_;
};

// The animation changes with the character level
class ByLevelHitEffect : public SkillHitEffect {
public:
    ByLevelHitEffect(const img::node &src);

    void apply(const AttackUser &user,
               Mob &target,
               bool hit_on_arrow_line,
               int16_t arrow_line_y) const override;

    void collect_textures(std::vector<const Texture *> &textures) const override;

private:
    std::map<uint16_t, Effect> effects_;
};

// The animation changes with the character level and weapon used
class ByLevelTwoHandedHitEffect : public SkillHitEffect {
public:
    ByLevelTwoHandedHitEffect(const img::node &src);

    void apply(const AttackUser &user,
               Mob &target,
               bool hit_on_arrow_line,
               int16_t arrow_line_y) const override;

    void collect_textures(std::vector<const Texture *> &textures) const override;

private:
    std::map<uint16_t, BoolPair<Effect>> effects_;
};

// The animation changes with the skill level
class BySkillLevelHitEffect : public SkillHitEffect {
public:
    BySkillLevelHitEffect(const img::node &src);

    void apply(const AttackUser &user,
               Mob &target,
               bool hit_on_arrow_line,
               int16_t arrow_line_y) const override;

    void collect_textures(std::vector<const Texture *> &textures) const override;

private:
    std::map<int32_t, Effect> effects_;
};
}  // namespace ms