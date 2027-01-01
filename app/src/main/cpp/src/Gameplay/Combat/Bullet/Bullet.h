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
#include <unordered_map>
#include <vector>

#include "../../../Graphics/Animation.h"
#include "../../../Template/Point.h"
#include "../../Physics/PhysicsObject.h"

namespace ms {
class Char;

// Base class of every projectile on a map. It owns the parts all shots share - the sprite
// source and its looping frame animation, the facing/angle state and the interpolated
// draw - while subclasses decide how the shot travels: StraightBullet (aimed, optionally
// bowed/piercing/spinning) and LobBullet (fixed-time parabola).
class Bullet {
public:
    enum class Flight { FLYING, ARRIVED };

    // Where a shot's sprite comes from. This is the one place a projectile's texture is
    // resolved: the equipped bullet item, a skill's single WZ `ball`, or its per-level
    // `level/<n>/ball`. A sprite can be paired with any flight subclass.
    class Sprite {
    public:
        // Equipped bullet: resolved from BulletData using the attack's bullet id.
        Sprite();

        // Skill sprite from the skill's WZ source: `level/<n>/ball` when present, else
        // `ball`, else the equipped bullet (the skill fires the character's own bullets).
        static Sprite from_skill(const img::node &src, int32_t skill_id);

        // Whether the skill ships its own sprite; false means it uses the equipped bullet.
        bool is_skill_sprite() const { return kind_ != Kind::EQUIPPED; }

        Animation animation(const Char &user, int32_t bulletid) const;

        // WZ `ball/rotatePeriod` in ms; decides how high a claw star bows on its arc.
        int32_t rotate_period(const Char &user, int32_t bulletid) const;

        void collect_textures(std::vector<const Texture *> &textures) const;

    private:
        enum class Kind { EQUIPPED, SINGLE, BY_LEVEL };

        Kind kind_ = Kind::EQUIPPED;
        int32_t skill_id_ = 0;
        Animation animation_;
        int32_t rotate_period_ = 0;
        std::unordered_map<int32_t, Animation> animations_;
        std::unordered_map<int32_t, int32_t> rotate_periods_;
    };

    // Where a shot leaves the character.
    static Point<int16_t> muzzle(Point<int16_t> origin, bool toleft);

    virtual ~Bullet() = default;

    // Copy the bullet with its current flight state. Queued bullets are copied by value, so
    // every concrete type must reproduce itself.
    virtual std::unique_ptr<Bullet> clone() const = 0;

    void draw(double viewx, double viewy, float alpha) const;

    // Map layer the shooter occupied when the shot left; the projectile is drawn in that
    // layer so map elements covering the shooter cover the shot too.
    int8_t get_layer() const { return layer_; }

    // Point the flight at the target. Returns true when the target is already at the muzzle
    // and the shot should resolve on the spot instead of flying.
    virtual bool settarget(Point<int16_t> target) = 0;

    // Advances the flight one tick. The frame that reaches the target is still drawn there;
    // the next update reports ARRIVED.
    virtual Flight update(Point<int16_t> target) = 0;

    // Current world position and flight direction, for pass-through hit tests.
    virtual Point<double> get_position() const;
    virtual bool is_travelling_right() const;

protected:
    // Resolves the sprite against the user and bullet id, then seats the shot at the muzzle.
    Bullet(const Sprite &sprite,
           const Char &user,
           int32_t bulletid,
           Point<int16_t> origin,
           bool toleft);

    // Advance the sprite's frame animation one tick.
    void advance_sprite();

    // Point the flight at the target, normalising the speed so every shot travels at
    // BULLET_SPEED regardless of target distance or height.
    void aim_at(Point<int16_t> target);

    // Turn the sprite to a direction given as a delta without re-deciding which way it faces.
    void tilt_along(double dx, double dy);

    // Vertical draw-only offset of the sprite at the given interpolation fraction.
    virtual double draw_offset(float alpha) const;

    // Drawn just under the solid sprite, with the same pose arguments. Default does nothing; a
    // subclass uses it to add a glow/outline that makes a thin projectile read on screen.
    virtual void draw_glow(const DrawArgument &args, float alpha) const;

    // Additional sprite rotation layered on top of the flight tilt, in radians. Default none;
    // a continuously spinning projectile overrides it with its own interpolated angle.
    virtual float spin_angle(float alpha) const;

    Animation animation_;
    MovingObject move_obj_;
    bool flip_;
    int8_t layer_ = 0;
    float angle_ = 0.0f;
    // Set on the frame the shot lands on its target; that frame still draws there and the
    // following update reports ARRIVED.
    bool landed_ = false;
};
}  // namespace ms