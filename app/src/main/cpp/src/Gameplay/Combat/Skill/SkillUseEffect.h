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

#include "../../../Character/Char.h"
#include "../../../Character/SkillId.h"

namespace ms {
// Interface for skill effects
class SkillUseEffect {
public:
    virtual ~SkillUseEffect() = default;

    virtual void apply(Char &target, float speed) const = 0;

    virtual void collect_textures(std::vector<const Texture *> &textures,
                                  uint16_t = 0,
                                  int32_t = 0) const {}

protected:
    class Effect {
    public:
        Effect(const img::node &src, const img::node &ship = img::node()) {
            animation_ = src;
            z_ = src["z"];
            if (ship) {
                ship_animation_ = ship;
                has_ship_ = true;
            }
        }

        void apply(Char &target, float speed) const {
            apply(target, Point<int16_t>(0, 0), speed);
        }

        void apply(Char &target, Point<int16_t> offset, float speed) const {
            const bool on_ship =
                has_ship_ && target.has_mount()
                && target.get_mount().get_itemid() == SkillId::BATTLE_SHIP_ITEM;
            target.show_attack_effect(on_ship ? ship_animation_ : animation_,
                                      z_,
                                      offset,
                                      speed);
        }

        void collect_textures(std::vector<const Texture *> &textures) const {
            animation_.collect_textures(textures);
            if (has_ship_) {
                ship_animation_.collect_textures(textures);
            }
        }

    private:
        Animation animation_;
        Animation ship_animation_;
        bool has_ship_ = false;
        int8_t z_;
    };
};

// No animation
class NoUseEffect : public SkillUseEffect {
public:
    void apply(Char &, float) const override {}
};

// An effect which displays an animation over the character's position
class SingleUseEffect : public SkillUseEffect {
public:
    SingleUseEffect(const img::node &src);

    void apply(Char &target, float speed) const override;

    void collect_textures(std::vector<const Texture *> &textures,
                          uint16_t level,
                          int32_t skill_level) const override;

private:
    Effect effect_;
};

// 斗气集中's cast effect shifted to line up with the persistent swirl.
class ComboUseEffect : public SkillUseEffect {
public:
    ComboUseEffect(const img::node &src);

    void apply(Char &target, float speed) const override;

    void collect_textures(std::vector<const Texture *> &textures,
                          uint16_t level,
                          int32_t skill_level) const override;

private:
    Effect effect_;
};

// 献祭's cast emblem: its canvas origin is the circle's exact centre so z0/z1 expands
// outward evenly; shifted back onto the body from the feet anchor.
class SacrificeUseEffect : public SkillUseEffect {
public:
    SacrificeUseEffect(const img::node &src);

    void apply(Char &target, float speed) const override;

    void collect_textures(std::vector<const Texture *> &textures,
                          uint16_t level,
                          int32_t skill_level) const override;

private:
    Effect effect_;
};

// Charge-up animation from the skill's WZ `prepare` node, played on the caster for
// skills whose real impact is an area burst (`special` with burst timing).
class PrepareUseEffect : public SkillUseEffect {
public:
    PrepareUseEffect(const img::node &src);

    void apply(Char &target, float speed) const override;

    void collect_textures(std::vector<const Texture *> &textures,
                          uint16_t level,
                          int32_t skill_level) const override;

private:
    Effect effect_;
};

// An effect which displays an animation over the character's position
// The effect changes based on whether the character uses a two-handed weapon
class TwoHandedUseEffect : public SkillUseEffect {
public:
    TwoHandedUseEffect(const img::node &src);

    void apply(Char &target, float speed) const override;

    void collect_textures(std::vector<const Texture *> &textures,
                          uint16_t level,
                          int32_t skill_level) const override;

private:
    BoolPair<Effect> effects_;
};

// An effect which displays multiple animations over the character's position
class MultiUseEffect : public SkillUseEffect {
public:
    MultiUseEffect(const img::node &src);

    void apply(Char &target, float speed) const override;

    void collect_textures(std::vector<const Texture *> &textures,
                          uint16_t level,
                          int32_t skill_level) const override;

private:
    std::vector<Effect> effects_;
};

// The animation changes with the character level
class ByLevelUseEffect : public SkillUseEffect {
public:
    ByLevelUseEffect(const img::node &src);

    void apply(Char &target, float speed) const override;

    void collect_textures(std::vector<const Texture *> &textures,
                          uint16_t level,
                          int32_t skill_level) const override;

private:
    std::map<uint16_t, Effect> effects_;
};

// Use effect for Iron Body
class IronBodyUseEffect : public SkillUseEffect {
public:
    void apply(Char &target, float speed) const override;
};
}  // namespace ms