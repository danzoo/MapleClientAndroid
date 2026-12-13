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
#include "SkillBullet.h"

#include "../Data/BulletData.h"
#include "StringHandling.h"

namespace ms {
Animation RegularBullet::get(const Char &, int32_t bulletid) const {
    return BulletData::get(bulletid).get_animation();
}

int32_t RegularBullet::get_rotate_period(const Char &, int32_t bulletid) const {
    return BulletData::get(bulletid).get_rotate_period();
}

SingleBullet::SingleBullet(const img::node &src) {
    ball_ = src["ball"];
    rotate_period_ = src["ball"]["rotatePeriod"].get_integer(0);
}

Animation SingleBullet::get(const Char &, int32_t) const {
    return ball_.animation;
}

int32_t SingleBullet::get_rotate_period(const Char &, int32_t) const {
    return rotate_period_;
}

void SingleBullet::collect_textures(std::vector<const Texture *> &textures) const {
    ball_.animation.collect_textures(textures);
}

BySkillLevelBullet::BySkillLevelBullet(const img::node &src, int32_t id) {
    skill_id_ = id;

    for (const auto &sub : src["level"]) {
        auto level = string_conversion::or_zero<int32_t>(sub.name());
        bullets_[level] = sub["ball"];
        rotate_periods_[level] = sub["ball"]["rotatePeriod"].get_integer(0);
    }
}

Animation BySkillLevelBullet::get(const Char &user, int32_t) const {
    int32_t level = user.get_skilllevel(skill_id_);
    auto iter = bullets_.find(level);

    if (iter != bullets_.end()) {
        return iter->second.animation;
    }
    return {};
}

int32_t BySkillLevelBullet::get_rotate_period(const Char &user, int32_t) const {
    int32_t level = user.get_skilllevel(skill_id_);
    auto iter = rotate_periods_.find(level);

    if (iter != rotate_periods_.end()) {
        return iter->second;
    }
    return 0;
}

void BySkillLevelBullet::collect_textures(
    std::vector<const Texture *> &textures) const {
    for (const auto &bullet : bullets_) {
        bullet.second.animation.collect_textures(textures);
    }
}
}  // namespace ms