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

#include <unordered_map>
#include <vector>

#include "../Character/Char.h"
#include "../Graphics/Animation.h"

namespace ms {
class SkillBullet {
public:
    virtual ~SkillBullet() = default;

    virtual Animation get(const Char &user, int32_t bulletid) const = 0;

    // WZ `bullet/rotatePeriod` in ms; 0 for balls that do not spin.
    virtual int32_t get_rotate_period(const Char &, int32_t bulletid) const { return 0; }

    virtual void collect_textures(std::vector<const Texture *> &textures) const {}

protected:
    struct Ball {
        Animation animation;

        Ball(const img::node &src) { animation = src; }

        Ball() = default;
    };
};

class RegularBullet : public SkillBullet {
public:
    Animation get(const Char &user, int32_t bulletid) const override;

    int32_t get_rotate_period(const Char &user, int32_t bulletid) const override;
};

class SingleBullet : public SkillBullet {
public:
    SingleBullet(const img::node &src);

    Animation get(const Char &user, int32_t bulletid) const override;

    int32_t get_rotate_period(const Char &, int32_t bulletid) const override;

    void collect_textures(std::vector<const Texture *> &textures) const override;

private:
    Ball ball_;
    int32_t rotate_period_ = 0;
};

class BySkillLevelBullet : public SkillBullet {
public:
    BySkillLevelBullet(const img::node &src, int32_t skillid);

    Animation get(const Char &user, int32_t bulletid) const override;

    int32_t get_rotate_period(const Char &user, int32_t bulletid) const override;

    void collect_textures(std::vector<const Texture *> &textures) const override;

private:
    std::unordered_map<int32_t, Ball> bullets_;
    std::unordered_map<int32_t, int32_t> rotate_periods_;
    int32_t skill_id_;
};
}  // namespace ms