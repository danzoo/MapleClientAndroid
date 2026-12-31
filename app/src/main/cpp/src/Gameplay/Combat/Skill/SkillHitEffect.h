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

#include "../../../Constants.h"
#include "../../../Template/BoolPair.h"
#include "../../MapleMap/Mob.h"

namespace ms {
// Interface for hit effects, animations applied to a mob for each hit.
class SkillHitEffect {
public:
    virtual ~SkillHitEffect() = default;

    virtual void apply(const AttackUser &user,
                       Mob &target,
                       const HitFlash &flash = {}) const = 0;

    // WZ `hitAfter` of the hit animation that applies to this user: milliseconds from the hit
    // effect start until its impact frame (5121001's dragon head) where the damage number
    // belongs. 0 when the skill data has no such offset.
    virtual int32_t get_hit_delay(const AttackUser &) const { return 0; }

    virtual void collect_textures(std::vector<const Texture *> &textures,
                                  uint16_t = 0,
                                  int32_t = 0) const {}

    // One randomly picked hit animation variant, for effects that replay the skill's hit art
    // without a victim (金钱炸弹 bursting on the exploded mesos themselves).
    virtual Animation get_random_hit_animation() const {
        return Animation();
    }

protected:
    class Effect {
    public:
        Effect(const img::node &src) {
            animation_ = src;
            pos_ = src["pos"];
            z_ = src["z"];
            hit_after_ = src["hitAfter"];
        }

        int32_t get_hit_delay() const { return hit_after_; }

        void apply(const AttackUser &user,
                   Mob &target,
                   const HitFlash &flash) const {
            // One keyed instance per mob: a fresh hit restarts the crystal
            // instead of stacking a second copy at a different phase. All
            // targets therefore play the same frames at the same rate. A
            // multi-projectile throw hands each projectile its own key so its
            // hit sprite plays independently at that projectile's impact point.
            const uint32_t key = user.hit_effect_key != 0
                                     ? user.hit_effect_key
                                     : EFFECT_KEY_HIT;
            target.show_effect(animation_, shift_for(user, target, flash), z_,
                               user.flip, key);
        }

        // One layer of a multi-stage hit timeline: keyed per cast, played at the caster's
        // attack speed so its frame delays line up with the body-action frames.
        void apply_timed(const AttackUser &user,
                         Mob &target,
                         const HitFlash &flash,
                         uint32_t key) const {
            target.show_effect(animation_, shift_for(user, target, flash), z_,
                               user.flip, key, user.attack_speed);
        }

        Point<int16_t> shift_for(const AttackUser &user,
                                 Mob &target,
                                 const HitFlash &flash) const {
            Point<int16_t> shift;

            switch (flash.mode) {
                case HitFlash::Mode::Impact: {
                    // The shot stopped on this point. Draw the flash there instead of on the
                    // victim's pose anchor, so it replaces the projectile's last frame exactly.
                    const Point<int16_t> feet = target.get_position();
                    shift = { static_cast<int16_t>(flash.point.x() - feet.x()),
                              static_cast<int16_t>(flash.point.y() - feet.y()) };
                    break;
                }
                case HitFlash::Mode::ArrowLine: {
                    // Piercing arrows fly level, so the flash belongs on the line they cross the
                    // body at, not above the mob's head. Keep it centred on the body horizontally.
                    const Point<int16_t> body = target.get_body_position();
                    const Point<int16_t> feet = target.get_position();
                    shift = { static_cast<int16_t>(body.x() - feet.x()),
                              static_cast<int16_t>(flash.point.y() - feet.y()) };
                    break;
                }
                case HitFlash::Mode::Pose:
                default: {
                    switch (pos_) {
                        case 0: {
                            // The WZ `pos` 0 anchor sits on the mob's head. Draw the flash on
                            // the shooter's hand-height line instead, where the projectile
                            // arrives, keeping the WZ head offset for the horizontal position.
                            const Point<int16_t> head = target.get_head_position();
                            const Point<int16_t> feet = target.get_position();
                            const int16_t hand_y = static_cast<int16_t>(
                                user.origin.y() + Constants::SHOOT_LINE_Y);
                            const int16_t hit_y = target.clamp_hit_y(hand_y);
                            shift = { static_cast<int16_t>(head.x() - feet.x()),
                                      static_cast<int16_t>(hit_y - feet.y()) };
                            break;
                        }
                        case 4: {
                            // WZ `pos` 4 (光速拳 / 攫取 close-range hits): the art is centred on
                            // the anchor and belongs on the mob's torso. Effects are drawn from
                            // the mob's feet origin, so without this shift they land on the floor.
                            const Point<int16_t> body = target.get_body_position();
                            const Point<int16_t> feet = target.get_position();
                            shift = { static_cast<int16_t>(body.x() - feet.x()),
                                      static_cast<int16_t>(body.y() - feet.y()) };
                            break;
                        }
                        default: break;
                    }
                    break;
                }
            }

            return shift;
        }

        void collect_textures(std::vector<const Texture *> &textures) const {
            animation_.collect_textures(textures);
        }

        const Animation &get_animation() const { return animation_; }

    private:
        Animation animation_;
        int8_t pos_;
        int8_t z_;
        int32_t hit_after_ = 0;
    };
};

// No animation
class NoHitEffect : public SkillHitEffect {
public:
    void apply(const AttackUser &, Mob &, const HitFlash &) const override {}
};

// 光速拳 (5121007): its three hit nodes are one layered timeline measured from the first
// punch — hit/0's 12 frames are the first four punches' bursts (3 frames each), hit0 starts
// its big burst 1260 ms in (fifth punch), and hit1's 450 ms lead-in ends with the ring blast
// on the finisher. Playing the first four as four separate bursts in one node only works if
// the whole set is spawned once per cast, not restarted on every damage line.
class BarrageHitEffect : public SkillHitEffect {
public:
    BarrageHitEffect(const img::node &src);

    void apply(const AttackUser &user,
               Mob &target,
               const HitFlash &flash) const override;

    void collect_textures(std::vector<const Texture *> &textures,
                          uint16_t level,
                          int32_t skill_level) const override;

private:
    Effect hit_;
    Effect hit0_;
    Effect hit1_;
};

// 分身术 (4211004): besides the per-mob hit/0 flash, each hit plays a random one of
// hit/1..hit/5 shadow-ninja strikes. The clone is anchored at the victim's position on
// the hit frame and then plays in place instead of trailing the mob as it moves.
class BandOfThievesHitEffect : public SkillHitEffect {
public:
    BandOfThievesHitEffect(const img::node &src);

    void apply(const AttackUser &user,
               Mob &target,
               const HitFlash &flash) const override;

    int32_t get_hit_delay(const AttackUser &) const override {
        return hit0_.get_hit_delay();
    }

    void collect_textures(std::vector<const Texture *> &textures,
                          uint16_t level,
                          int32_t skill_level) const override;

private:
    Effect hit0_;
    std::vector<Effect> clones_;
};

// 金钱炸弹 (4211006): hit/0..hit/8 are nine independent explosion bursts for the mesos
// attacking a monster. One random variant plays on the first damage line of each victim, so
// a pile of mesos on the same target still reads as one blast instead of restarting the same
// burst on every line.
class MesoExplosionHitEffect : public SkillHitEffect {
public:
    MesoExplosionHitEffect(const img::node &src);

    void apply(const AttackUser &user,
               Mob &target,
               const HitFlash &flash) const override;

    void collect_textures(std::vector<const Texture *> &textures,
                          uint16_t level,
                          int32_t skill_level) const override;

    Animation get_random_hit_animation() const override;

private:
    std::vector<Effect> variants_;
};

// A single animation
class SingleHitEffect : public SkillHitEffect {
public:
    SingleHitEffect(const img::node &src);

    void apply(const AttackUser &user,
               Mob &target,
               const HitFlash &flash) const override;

    int32_t get_hit_delay(const AttackUser &) const override {
        return effect_.get_hit_delay();
    }

    void collect_textures(std::vector<const Texture *> &textures,
                          uint16_t level,
                          int32_t skill_level) const override;

private:
    Effect effect_;
};

// The animation changes depending on the weapon used
class TwoHandedHitEffect : public SkillHitEffect {
public:
    TwoHandedHitEffect(const img::node &src);

    void apply(const AttackUser &user,
               Mob &target,
               const HitFlash &flash) const override;

    int32_t get_hit_delay(const AttackUser &user) const override {
        return effects_[user.second_weapon].get_hit_delay();
    }

    void collect_textures(std::vector<const Texture *> &textures,
                          uint16_t level,
                          int32_t skill_level) const override;

private:
    BoolPair<Effect> effects_;
};

// The animation changes with the character level
class ByLevelHitEffect : public SkillHitEffect {
public:
    ByLevelHitEffect(const img::node &src);

    void apply(const AttackUser &user,
               Mob &target,
               const HitFlash &flash) const override;

    int32_t get_hit_delay(const AttackUser &user) const override {
        if (effects_.empty()) {
            return 0;
        }

        auto iter = effects_.begin();
        for (; iter != effects_.end() && user.level > iter->first; ++iter) {
        }

        if (iter != effects_.begin()) {
            iter--;
        }

        return iter->second.get_hit_delay();
    }

    void collect_textures(std::vector<const Texture *> &textures,
                          uint16_t level,
                          int32_t skill_level) const override;

private:
    std::map<uint16_t, Effect> effects_;
};

// The animation changes with the character level and weapon used
class ByLevelTwoHandedHitEffect : public SkillHitEffect {
public:
    ByLevelTwoHandedHitEffect(const img::node &src);

    void apply(const AttackUser &user,
               Mob &target,
               const HitFlash &flash) const override;

    int32_t get_hit_delay(const AttackUser &user) const override {
        if (effects_.empty()) {
            return 0;
        }

        auto iter = effects_.begin();
        for (; iter != effects_.end() && user.level > iter->first; ++iter) {
        }

        if (iter != effects_.begin()) {
            iter--;
        }

        return iter->second[user.second_weapon].get_hit_delay();
    }

    void collect_textures(std::vector<const Texture *> &textures,
                          uint16_t level,
                          int32_t skill_level) const override;

private:
    std::map<uint16_t, BoolPair<Effect>> effects_;
};

// The animation changes with the skill level
class BySkillLevelHitEffect : public SkillHitEffect {
public:
    BySkillLevelHitEffect(const img::node &src);

    void apply(const AttackUser &user,
               Mob &target,
               const HitFlash &flash) const override;

    int32_t get_hit_delay(const AttackUser &user) const override {
        auto iter = effects_.find(user.skill_level);
        return iter != effects_.end() ? iter->second.get_hit_delay() : 0;
    }

    void collect_textures(std::vector<const Texture *> &textures,
                          uint16_t level,
                          int32_t skill_level) const override;

private:
    std::map<int32_t, Effect> effects_;
};
}  // namespace ms