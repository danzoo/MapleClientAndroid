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
#include "ComboOrbs.h"

#include <algorithm>
#include <cmath>
#include <imgwz/wz.hpp>

#include "../Constants.h"

namespace ms {
namespace {
// The state canvases carry a 300 ms pop-in (alpha 64->255, zoom 300%->100%).
constexpr int16_t FADE_MS = 300;
// Orbs and the centre swirl fade out over the same span when removed.
constexpr int16_t FADE_OUT_MS = 300;
// One full revolution around the character takes 2.4 seconds.
constexpr float ORBIT_RADIANS_PER_SECOND = 2.0f * 3.14159265358979f / 2.4f;

// Placement relative to the character's feet anchor; the ring spins around the centre
// swirl's own origin so both share one pivot. The cast effect animation is shifted to
// line up with this swirl instead (see SkillUseEffect's ComboUseEffect).
constexpr Point<int16_t> CENTER_OFFSET(-1, -34);
constexpr std::array<Point<int16_t>, ComboOrbs::VISIBLE_ORBS>
    ORB_BASE_OFFSETS { {
        Point<int16_t>(0, -44),
        Point<int16_t>(-42, -14),
        Point<int16_t>(42, -14),
        Point<int16_t>(26, 36),
        Point<int16_t>(-26, 36),
    } };

bool slot_visible(int32_t combo, int32_t slot) {
    return slot < std::min<int32_t>(combo, ComboOrbs::VISIBLE_ORBS);
}

bool slot_purple(int32_t combo, int32_t slot) {
    return combo > ComboOrbs::VISIBLE_ORBS
           && slot < combo - ComboOrbs::VISIBLE_ORBS;
}

struct Assets {
    Animation center;
    std::array<Animation, ComboOrbs::VISIBLE_ORBS> orbs;
    Animation advanced_center;
    std::array<Animation, ComboOrbs::VISIBLE_ORBS> advanced_orbs;

    Assets() {
        img::node state =
            img::wz::skill["111.img"]["skill"]["1111002"]["state"];

        center = Animation(state["0"]);
        for (int32_t i = 0; i < ComboOrbs::VISIBLE_ORBS; ++i) {
            orbs[i] = Animation(state[std::to_string(i + 1)]);
        }

        img::node advanced_state =
            img::wz::skill["112.img"]["skill"]["1120003"]["state"];

        advanced_center = Animation(advanced_state["0"]);
        for (int32_t i = 0; i < ComboOrbs::VISIBLE_ORBS; ++i) {
            advanced_orbs[i] = Animation(advanced_state[std::to_string(i + 1)]);
        }
    }
};

const Assets &assets() {
    static const Assets value;
    return value;
}
}  // namespace

void ComboOrbs::set_orbs(int32_t orbs) {
    const int32_t clamped = std::clamp<int32_t>(orbs, 0, MAX_ORBS);

    for (int32_t i = 0; i < VISIBLE_ORBS; ++i) {
        const bool was_visible = slot_visible(count_, i);
        const bool visible = slot_visible(clamped, i);
        const bool purple = slot_purple(clamped, i);

        if (visible) {
            // A blue orb turning purple counts as a new appearance so it pops in as the
            // advanced art instead of swapping textures abruptly.
            if (!was_visible || purple_[i] != purple) {
                fade_ms_[i] = 0;
            }
            fade_out_ms_[i] = 0;
            purple_[i] = purple;
        } else if (was_visible && fade_out_ms_[i] <= 0) {
            fade_out_ms_[i] = FADE_OUT_MS;
        }
    }

    count_ = clamped;
    active_ = true;
    center_fade_out_ms_ = 0;
}

void ComboOrbs::clear() {
    if (!active_) {
        return;
    }

    for (int32_t i = 0; i < VISIBLE_ORBS; ++i) {
        if (slot_visible(count_, i) && fade_out_ms_[i] <= 0) {
            fade_out_ms_[i] = FADE_OUT_MS;
        }
    }

    center_fade_out_ms_ = FADE_OUT_MS;
    active_ = false;
    count_ = 0;
}

void ComboOrbs::update() {
    bool fading = center_fade_out_ms_ > 0;
    for (int16_t remaining : fade_out_ms_) {
        fading = fading || remaining > 0;
    }

    if (!active_ && !fading) {
        return;
    }

    constexpr float TWO_PI = 2.0f * 3.14159265358979f;
    angle_ = std::fmod(
        angle_ + ORBIT_RADIANS_PER_SECOND * static_cast<float>(Constants::TICK_SECONDS),
        TWO_PI);

    for (int32_t i = 0; i < VISIBLE_ORBS; ++i) {
        if (slot_visible(count_, i) && fade_ms_[i] < FADE_MS) {
            fade_ms_[i] = static_cast<int16_t>(
                std::min<int32_t>(FADE_MS, fade_ms_[i] + Constants::TIMESTEP));
        }
    }

    for (int32_t i = 0; i < VISIBLE_ORBS; ++i) {
        if (fade_out_ms_[i] > 0) {
            fade_out_ms_[i] = static_cast<int16_t>(
                std::max<int32_t>(0, fade_out_ms_[i] - Constants::TIMESTEP));
        }
    }

    if (center_fade_out_ms_ > 0) {
        center_fade_out_ms_ = static_cast<int16_t>(
            std::max<int32_t>(0, center_fade_out_ms_ - Constants::TIMESTEP));
    }
}

void ComboOrbs::draw(Point<int16_t> anchor, float opacity) const {
    bool fading_any = center_fade_out_ms_ > 0;
    for (int16_t remaining : fade_out_ms_) {
        fading_any = fading_any || remaining > 0;
    }

    if (!active_ && !fading_any) {
        return;
    }

    const Assets &src = assets();
    bool advanced = count_ > VISIBLE_ORBS;
    for (int32_t i = 0; i < VISIBLE_ORBS && !advanced; ++i) {
        advanced = purple_[i] && fade_out_ms_[i] > 0;
    }

    if (active_ || center_fade_out_ms_ > 0) {
        const float center_opacity =
            active_
                ? opacity
                : opacity
                      * (static_cast<float>(center_fade_out_ms_)
                         / static_cast<float>(FADE_OUT_MS));
        const Animation &center =
            advanced ? src.advanced_center : src.center;
        center.draw_frame(
            0,
            DrawArgument(angle_, anchor + CENTER_OFFSET, false, center_opacity));
    }

    const float cos_angle = std::cos(angle_);
    const float sin_angle = std::sin(angle_);
    const Point<int16_t> orbit = anchor + CENTER_OFFSET;

    for (int32_t i = 0; i < VISIBLE_ORBS; ++i) {
        const bool current = slot_visible(count_, i);
        const bool fading_out = fade_out_ms_[i] > 0;

        if (!current && !fading_out) {
            continue;
        }

        const float progress = std::clamp(
            static_cast<float>(fade_ms_[i]) / static_cast<float>(FADE_MS),
            0.0f,
            1.0f);
        float orb_opacity =
            ((64.0f + 191.0f * progress) / 255.0f) * opacity;
        const float scale = (300.0f - 200.0f * progress) / 100.0f;

        if (!current) {
            orb_opacity *= static_cast<float>(fade_out_ms_[i])
                           / static_cast<float>(FADE_OUT_MS);
        }

        const Point<int16_t> base = ORB_BASE_OFFSETS[i];
        const Point<int16_t> offset(
            static_cast<int16_t>(std::lround(
                static_cast<float>(base.x()) * cos_angle
                - static_cast<float>(base.y()) * sin_angle)),
            static_cast<int16_t>(std::lround(
                static_cast<float>(base.x()) * sin_angle
                + static_cast<float>(base.y()) * cos_angle)));

        const Animation &orb =
            purple_[i] ? src.advanced_orbs[i] : src.orbs[i];
        orb.draw_frame(
            0,
            DrawArgument(orbit + offset, scale, scale, orb_opacity));
    }
}

void ComboOrbs::collect_textures(std::vector<const Texture *> &textures) {
    const Assets &src = assets();

    src.center.collect_textures(textures);
    for (const auto &orb : src.orbs) {
        orb.collect_textures(textures);
    }
    src.advanced_center.collect_textures(textures);
    for (const auto &orb : src.advanced_orbs) {
        orb.collect_textures(textures);
    }
}
}  // namespace ms
