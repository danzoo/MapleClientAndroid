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
#include "MobSkill.h"

#include <algorithm>

#include <imgwz/wz.hpp>

#include "../../MapleMap/Mob.h"

namespace ms {
MobSkill::MobSkill(int32_t id, int32_t level) : skill_id_(id), level_(level) {
    img::node root = img::wz::skill["MobSkill.img"][skill_id_];
    img::node lvlsrc = root["level"][level];

    // sound_ = std::make_unique<SingleSkillSound>(strid);

    // img::node src = img::wz::mob["8510000.img"];
    // bool multi_effect = src["attack1"]["info"]["effect0"].size() > 0;

    use_effect_ = std::make_unique<MobSingleUseEffect>(lvlsrc);

    // hit_effect_ = std::make_unique<MobSingleHitEffect>(src["level"][4]);

    int32_t interval_seconds = static_cast<int32_t>(lvlsrc["interval"].get_integer(0));
    if (interval_seconds <= 0) {
        interval_seconds = static_cast<int32_t>(lvlsrc["inteval"].get_integer(0));
    }
    interval_ms_ = std::max(0, interval_seconds) * 1000;

    time_ms_ = std::max(0, static_cast<int32_t>(lvlsrc["time"].get_integer(0))) * 1000;
    mp_con_ = static_cast<int32_t>(lvlsrc["mpCon"].get_integer(0));
    hp_threshold_ = static_cast<int32_t>(lvlsrc["hp"].get_integer(100));
    prop_ = static_cast<float>(lvlsrc["prop"].get_integer(100)) / 100.0f;

    img::node lt = lvlsrc["lt"];
    img::node rb = lvlsrc["rb"];
    if (lt && rb) {
        const int32_t lt_x = lt.x();
        const int32_t lt_y = lt.y();
        const int32_t rb_x = rb.x();
        const int32_t rb_y = rb.y();
        range_ = Rectangle<int16_t>(
            static_cast<int16_t>(std::min(lt_x, rb_x)),
            static_cast<int16_t>(std::max(lt_x, rb_x)),
            static_cast<int16_t>(std::min(lt_y, rb_y)),
            static_cast<int16_t>(std::max(lt_y, rb_y)));
        has_range_ = true;
    }

    if (time_ms_ > 0) {
        img::node mob_anim = lvlsrc["mob"];
        if (mob_anim.size() > 0) {
            buff_ = { time_ms_, Animation(mob_anim) };
        }
    } else {
        buff_ = {};
    }

    // hit_effect_ =
    // std::make_unique<MobSingleHitEffect>(src["attack1"]["info"]); hit_effect_
    // = std::make_unique<NoHitEffect>();

    // action_ = std::make_unique<NoAction>();
}

void MobSkill::apply_useeffects(Mob &mob) const {
    use_effect_->apply(mob);
    // sound_->play_use();
}

void MobSkill::apply_hiteffects(Mob &mob) const {
    // hit_effect_->apply(mob);
    // sound_->play_hit();
}

bool MobSkill::is_attack() const {
    return false;
}

bool MobSkill::is_skill() const {
    return true;
}

bool MobSkill::is_buff() const {
    return buff_.time > 0;
}

int32_t MobSkill::get_id() const {
    return skill_id_;
}
}  // namespace ms