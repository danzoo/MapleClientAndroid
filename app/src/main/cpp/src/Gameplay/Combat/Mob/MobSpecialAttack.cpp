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
#include "MobSpecialAttack.h"

#include <algorithm>

#include <imgwz/wz.hpp>

#include "StringHandling.h"
#include "../../MapleMap/Mob.h"

namespace ms {
MobSpecialAttack::MobSpecialAttack(int32_t mob_id, int32_t move_id) :
    move_id_(move_id) {
    std::string strid;

    if (mob_id < 10000000) {
        strid = string_format::extend_id(mob_id, 7);
    } else {
        strid = std::to_string(mob_id);
    }

    img::node mob = img::wz::mob[strid + ".img"];
    // The server reads attack info through info/link too, so the frames' owner is the same archive.
    std::string linkid = mob["info"]["link"];
    if (!linkid.empty()) {
        img::node link_src = img::wz::mob[linkid + ".img"];
        if (link_src) {
            mob = link_src;
        }
    }

    img::node src = mob["attack" + std::to_string(move_id)]["info"];

    type_ = static_cast<int32_t>(src["type"].get_integer(0));
    magic_ = src["magic"].get_integer(0) != 0;
    pad_damage_ = static_cast<int32_t>(src["PADamage"].get_integer(0));
    if (pad_damage_ <= 0) {
        pad_damage_ = static_cast<int32_t>(src["PADamge"].get_integer(0));
    }
    mad_damage_ = static_cast<int32_t>(src["MADamage"].get_integer(0));
    if (mad_damage_ <= 0) {
        mad_damage_ = static_cast<int32_t>(src["MADamge"].get_integer(0));
    }
    attack_after_ = static_cast<int32_t>(src["attackAfter"].get_integer(0));
    effect_after_ = static_cast<int32_t>(src["effectAfter"].get_integer(0));
    con_mp_ = static_cast<int32_t>(src["conMP"].get_integer(0));
    level_ = static_cast<int32_t>(src["level"].get_integer(0));
    deadly_attack_ = src["deadlyAttack"].get_integer(0) != 0;
    disease_ = static_cast<int32_t>(src["disease"].get_integer(0));
    if (disease_ <= 0) {
        disease_ = static_cast<int32_t>(src["desease"].get_integer(0));
    }
    mp_burn_ = static_cast<int32_t>(src["mpBurn"].get_integer(0));
    if (mp_burn_ <= 0) {
        mp_burn_ = static_cast<int32_t>(src["mpburn"].get_integer(0));
    }

    img::node range = src["range"];
    if (range["lt"] && range["rb"]) {
        const int32_t lt_x = range["lt"].x();
        const int32_t lt_y = range["lt"].y();
        const int32_t rb_x = range["rb"].x();
        const int32_t rb_y = range["rb"].y();
        range_ = Rectangle<int16_t>(
            static_cast<int16_t>(std::min(lt_x, rb_x)),
            static_cast<int16_t>(std::max(lt_x, rb_x)),
            static_cast<int16_t>(std::min(lt_y, rb_y)),
            static_cast<int16_t>(std::max(lt_y, rb_y)));
        has_range_ = true;

        if (type_ == 3 || type_ == 4) {
            area_start_ = static_cast<int32_t>(range["start"].get_integer(0));
            area_count_ = static_cast<int32_t>(range["areaCount"].get_integer(0));
            attack_count_ = static_cast<int32_t>(
                range["attackCount"].get_integer(1));
            if (attack_count_ <= 0) {
                attack_count_ = 1;
            }
            if (area_count_ > 0 && range_.right() > range_.left()) {
                has_area_ = true;
            }
        }
    } else if (range["sp"]) {
        const int32_t radius = static_cast<int32_t>(range["r"].get_integer(0));
        if (radius > 0) {
            const int32_t sp_x = range["sp"].x();
            const int32_t sp_y = range["sp"].y();
            circle_center_ = Point<int16_t>(
                static_cast<int16_t>(sp_x), static_cast<int16_t>(sp_y));
            circle_radius_ = radius;
            is_circle_ = true;
            range_ = Rectangle<int16_t>(
                static_cast<int16_t>(sp_x - radius),
                static_cast<int16_t>(sp_x + radius),
                static_cast<int16_t>(sp_y - radius),
                static_cast<int16_t>(sp_y + radius));
            has_range_ = true;
        }
    }

    if (range["coneHalfHeight"] && range["coneTaper"]) {
        cone_half_height_ =
            static_cast<int16_t>(range["coneHalfHeight"].get_integer(0));
        cone_taper_ = static_cast<int16_t>(range["coneTaper"].get_integer(0));
        has_cone_ = cone_half_height_ > 0 && cone_taper_ > 0;
    }

    img::node ball = src["ball"];
    if (ball.size() > 0) {
        ball_ = Animation(ball);
        has_ball_ = true;
        bullet_speed_ = static_cast<int32_t>(src["bulletSpeed"].get_integer(0));
    }

    img::node ball_start = src["ballStart"];
    if (ball_start) {
        ball_start_ = Point<int16_t>(static_cast<int16_t>(ball_start.x()),
                                     static_cast<int16_t>(ball_start.y()));
        has_ball_start_ = true;
    }

    img::node hit = src["hit"];
    if (hit.size() > 0) {
        hit_ = Animation(hit);
        has_hit_ = true;
    }

    // The structured effect0 (8200011) carries its own spawn delay when effectAfter is absent.
    if (effect_after_ <= 0 && src["effect0"]["delay"]) {
        effect_after_ = static_cast<int32_t>(src["effect0"]["delay"].get_integer(0));
    }

    img::node soundsrc = img::wz::sound["Mob.img"][strid];
    use_sound_ = soundsrc["Attack" + std::to_string(move_id_)];
    char_dam_sound_ = soundsrc["CharDam" + std::to_string(move_id_)];

    // sound_ = std::make_unique<SingleSkillSound>(strid);

    bool has_multi_effect = src["effect0"].size() > 0;
    bool has_area_warning_effect = src["areaWarning"].size() > 0;

    if (has_multi_effect || has_area_warning_effect) {
        use_effect_ =
            std::make_unique<MobMultiUseEffect>(src, has_area_warning_effect);
    } else {
        use_effect_ = std::make_unique<MobSingleUseEffect>(src);
    }

    // hit_effect_ = std::make_unique<MobSingleHitEffect>(src["level"][4]);

    // hit_effect_ =
    // std::make_unique<MobSingleHitEffect>(src["attack1"]["info"]); hit_effect_
    // = std::make_unique<NoHitEffect>();

    // action_ = std::make_unique<NoAction>();
}

std::vector<Point<int16_t>> MobSpecialAttack::effect_shifts(
    const Mob &mob) const {
    if (!has_area_) {
        return { Point<int16_t>(0, 0) };
    }

    const bool mirrored = mob.is_mirrored();
    const int32_t width = range_.right() - range_.left();
    const int32_t center = (range_.left() + range_.right()) / 2;
    std::vector<Point<int16_t>> shifts;
    shifts.reserve(static_cast<size_t>(area_count_));
    for (int32_t i = area_start_; i < area_start_ + area_count_; i++) {
        const int32_t x = center + i * width;
        shifts.push_back(
            Point<int16_t>(static_cast<int16_t>(mirrored ? -x : x), 0));
    }
    return shifts;
}

void MobSpecialAttack::play_use_sound() const {
    use_sound_.play();
}

void MobSpecialAttack::apply_use_warning(Mob &mob) const {
    const std::vector<Point<int16_t>> shifts = effect_shifts(mob);
    use_effect_->apply_warning(mob, shifts, mob.is_mirrored());
}

void MobSpecialAttack::apply_use_effects(Mob &mob) const {
    const std::vector<Point<int16_t>> shifts = effect_shifts(mob);
    use_effect_->apply(mob, shifts, mob.is_mirrored());
}

void MobSpecialAttack::apply_hiteffects(Mob &mob) const {
    // hit_effect_->apply(mob);
    // sound_->play_hit();
}

bool MobSpecialAttack::is_attack() const {
    return true;
}

bool MobSpecialAttack::is_skill() const {
    return false;
}

int32_t MobSpecialAttack::get_id() const {
    return move_id_;
}
}  // namespace ms