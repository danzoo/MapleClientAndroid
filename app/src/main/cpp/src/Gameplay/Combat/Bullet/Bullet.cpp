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
#include "Bullet.h"

#include <cmath>
#include <utility>

#include "../../../Character/Char.h"
#include "../../../Constants.h"
#include "../../../Data/BulletData.h"
#include "StringHandling.h"

namespace ms {
Bullet::Sprite::Sprite() = default;

Bullet::Sprite Bullet::Sprite::from_skill(const img::node &src, int32_t skill_id) {
    Sprite sprite;

    const bool has_ball = src["ball"].size() > 0;
    const bool by_level_ball = src["level"]["1"]["ball"].size() > 0;

    if (by_level_ball) {
        sprite.kind_ = Kind::BY_LEVEL;
        sprite.skill_id_ = skill_id;

        for (const auto &sub : src["level"]) {
            auto level = string_conversion::or_zero<int32_t>(sub.name());
            sprite.animations_[level] = Animation(sub["ball"]);
            sprite.rotate_periods_[level] =
                sub["ball"]["rotatePeriod"].get_integer(0);
        }
    } else if (has_ball) {
        sprite.kind_ = Kind::SINGLE;
        sprite.animation_ = Animation(src["ball"]);
        sprite.rotate_period_ = src["ball"]["rotatePeriod"].get_integer(0);
    }
    // Otherwise stay EQUIPPED: the skill has no sprite of its own and fires the
    // character's equipped bullets.

    return sprite;
}

Animation Bullet::Sprite::animation(const Char &user, int32_t bulletid) const {
    switch (kind_) {
        case Kind::EQUIPPED:
            return BulletData::get(bulletid).get_animation();
        case Kind::SINGLE:
            return animation_;
        case Kind::BY_LEVEL: {
            auto iter = animations_.find(user.get_skilllevel(skill_id_));
            return iter != animations_.end() ? iter->second : Animation();
        }
    }
    return {};
}

int32_t Bullet::Sprite::rotate_period(const Char &user, int32_t bulletid) const {
    switch (kind_) {
        case Kind::EQUIPPED:
            return BulletData::get(bulletid).get_rotate_period();
        case Kind::SINGLE:
            return rotate_period_;
        case Kind::BY_LEVEL: {
            auto iter = rotate_periods_.find(user.get_skilllevel(skill_id_));
            return iter != rotate_periods_.end() ? iter->second : 0;
        }
    }
    return 0;
}

void Bullet::Sprite::collect_textures(
    std::vector<const Texture *> &textures) const {
    if (kind_ == Kind::SINGLE) {
        animation_.collect_textures(textures);
    } else if (kind_ == Kind::BY_LEVEL) {
        for (const auto &entry : animations_) {
            entry.second.collect_textures(textures);
        }
    }
}

Point<int16_t> Bullet::muzzle(Point<int16_t> origin, bool toleft) {
    return Point<int16_t>(origin.x() + (toleft ? -Constants::MUZZLE_X : Constants::MUZZLE_X),
                          origin.y() + Constants::SHOOT_LINE_Y);
}

Bullet::Bullet(const Sprite &sprite,
               const Char &user,
               int32_t bulletid,
               Point<int16_t> origin,
               bool toleft) :
    animation_(sprite.animation(user, bulletid)),
    flip_(toleft),
    layer_(user.get_layer()) {
    // A spinning bullet's frames are one turn of its sprite, so the WZ rotatePeriod (ms) paces
    // the loop; bullets without one keep the per-frame delay from the archive.
    const int32_t rotate_period_ms = sprite.rotate_period(user, bulletid);

    if (rotate_period_ms > 0) {
        animation_.set_loop_period(static_cast<uint32_t>(rotate_period_ms));
    }

    const Point<int16_t> start = muzzle(origin, toleft);

    move_obj_.set_x(start.x());
    move_obj_.set_y(start.y());
}

double Bullet::draw_offset(float) const {
    return 0.0;
}

void Bullet::draw_glow(const DrawArgument &, float) const {}

float Bullet::spin_angle(float) const {
    return 0.0f;
}

void Bullet::draw(double viewx, double viewy, float alpha) const {
    Point<int16_t> bulletpos = move_obj_.get_absolute(viewx, viewy, alpha);
    bulletpos.shift_y(static_cast<int16_t>(std::lround(draw_offset(alpha))));
    DrawArgument args(angle_ + spin_angle(alpha), bulletpos, flip_, 1.0f);
    draw_glow(args, alpha);
    animation_.draw(args, alpha);
}

void Bullet::advance_sprite() {
    animation_.update();
}

void Bullet::aim_at(Point<int16_t> target) {
    const double xdelta = target.x() - move_obj_.crnt_x();
    const double ydelta = target.y() - move_obj_.crnt_y();

    // Normalize the firing direction so every shot travels at the same speed,
    // regardless of target distance or height. Only the flight duration changes.
    const double distance = std::hypot(xdelta, ydelta);
    move_obj_.hspeed = Constants::BULLET_SPEED * xdelta / distance;
    move_obj_.vspeed = Constants::BULLET_SPEED * ydelta / distance;

    // The unflipped sprite faces left. Rotate its horizontal facing to the actual
    // direction; screen Y points down, so leftward shots need the opposite angle.
    flip_ = xdelta > 0.0;
    angle_ = static_cast<float>(
        std::atan2(ydelta, std::abs(xdelta)) * (flip_ ? 1.0 : -1.0));
}

void Bullet::tilt_along(double dx, double dy) {
    // The same rotation rule as aim_at, but it leaves the facing alone: a lob that turns over
    // must not flip the sprite back and forth on the way.
    angle_ = static_cast<float>(
        std::atan2(dy, std::abs(dx)) * (flip_ ? 1.0 : -1.0));
}

Point<double> Bullet::get_position() const {
    return { move_obj_.crnt_x(), move_obj_.crnt_y() };
}

bool Bullet::is_travelling_right() const {
    return move_obj_.hspeed > 0.0;
}
}  // namespace ms