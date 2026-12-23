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

#include <list>
#include <map>

#include "../Constants.h"
#include "Sprite.h"

namespace ms {
// Effects carrying the same key are restarted instead of stacked. Skill hit
// effects use this so every damaged mob shows exactly one instance, advancing
// on the same clock, regardless of how many hits land on it.
constexpr uint32_t EFFECT_KEY_HIT = 1;
// 光速拳's layered hit timeline (hit + hit0 + hit1) restarts as a set on recast.
constexpr uint32_t EFFECT_KEY_BARRAGE = 2;
// Multi-projectile throws give each projectile its own hit key from this range, so the
// stars land their hit sprites independently instead of restarting one shared copy.
constexpr uint32_t EFFECT_KEY_HIT_PROJECTILE_BASE = 0x100;

// The rate used by one-shot overlays that do not supply their own speed. Every
// mob overlay shares it, so no target can play its effect faster than another.
constexpr float EFFECT_RATE_DEFAULT = 1.0f;

// A list of animations. Animations will be removed after all frames were
// displayed.
class EffectLayer {
public:
    void drawbelow(Point<int16_t> position, float alpha) const;

    void drawabove(Point<int16_t> position, float alpha) const;

    void update();

    // True once every one-shot overlay has finished. A host object can use this
    // to stay alive for its effects instead of cutting them off.
    bool empty() const;

    // Restart (rather than stack) any earlier effect with the same key.
    void add_restarting(uint32_t key,
                        const Animation &effect,
                        const DrawArgument &args,
                        int8_t z,
                        float speed = EFFECT_RATE_DEFAULT);

    void add(const Animation &effect,
             const DrawArgument &args,
             int8_t z,
             float speed);

    // A looping effect stays until remove(key) is called; it restarts from frame 0
    // each time the animation reaches its end.
    void add_looping(uint32_t key,
                     const Animation &effect,
                     const DrawArgument &args,
                     int8_t z,
                     float speed = EFFECT_RATE_DEFAULT);

    void remove(uint32_t key);

    void add(const Animation &effect, const DrawArgument &args, int8_t z);

    void add(const Animation &effect, const DrawArgument &args);

    void add(const Animation &effect);

private:
    class Effect {
    public:
        Effect(const Animation &a,
               const DrawArgument &args,
               float s,
               uint32_t key = 0,
               bool looping = false) :
            sprite_(a, args),
            speed_(s),
            key_(key),
            looping_(looping) {}

        uint32_t key() const { return key_; }

        void draw(Point<int16_t> position, float alpha) const {
            sprite_.draw(position, alpha);
        }

        bool update() {
            // The speed an effect carries is a rate on real time - the attacker's attackspeed - so
            // it spends one timestep of the artwork's timeline per update at rate one.
            // Effects are always one-shot: a single-frame hit effect (e.g. Savage Blow's 4201005
            // hit/1 and hit/2) must finish after its delay instead of being held on screen forever.
            if (sprite_.update(
                    static_cast<uint16_t>(Constants::TIMESTEP * speed_), true)) {
                if (looping_) {
                    sprite_.reset();
                    return false;
                }

                return true;
            }

            return false;
        }

    private:
        Sprite sprite_;
        float speed_;
        uint32_t key_;
        bool looping_;
    };

    std::map<int8_t, std::list<Effect>> effects_;
};
}  // namespace ms