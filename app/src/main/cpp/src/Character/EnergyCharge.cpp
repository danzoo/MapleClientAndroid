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
#include "EnergyCharge.h"

#include <algorithm>
#include <imgwz/wz.hpp>

#include "../Constants.h"

namespace ms {
namespace {
constexpr int16_t BAR_HEIGHT = 10;
constexpr int16_t BAR_INNER_LEFT = 2;
constexpr int16_t BAR_INNER_WIDTH = 78;
constexpr int16_t BAR_INNER_TOP = 2;
constexpr int16_t BAR_INNER_HEIGHT = 6;
constexpr int32_t GAIN_HINT_MS = 1200;
constexpr int32_t GAIN_HINT_FADE_MS = 350;
constexpr int32_t BAR_FADE_MS = 450;
// Gains arriving this close to the previous hint belong to the same attack burst
// (one attack landing on several targets sends one packet per target).
constexpr int32_t GAIN_HINT_BURST_MS = 300;

// UIWindow2.img/EnergyBar textures: a 6px cap, a 1x10 empty middle tile, a
// 1x6 blue fill tile stretched to width, and the full-bar `effect` frames that
// pulse the brightness while the gauge is fully charged.
struct Assets {
    Animation ring;
    Animation orb_intro;
    Animation orb_loop;
    Animation hit;
    Texture bar_left;
    Texture bar_mid;
    Texture bar_right;
    Texture bar_fill;
    Animation bar_full;

    Assets() {
        img::node skill = img::wz::skill["511.img"]["skill"]["5110001"];
        img::node bar = img::wz::ui["UIWindow2.img"]["EnergyBar"];

        ring = Animation(skill["special"]);
        orb_intro = Animation(skill["effect"]["0"]);
        orb_loop = Animation(skill["effect"]["1"]);
        hit = Animation(skill["hit"]["0"]);
        bar_left = Texture(bar["w"]);
        bar_mid = Texture(bar["c"]);
        bar_right = Texture(bar["e"]);
        bar_fill = Texture(bar["Gage"]["1"]["1"]);
        bar_full = Animation(bar["effect"]);
    }
};

const Assets &assets() {
    static const Assets value;
    return value;
}
}  // namespace

void EnergyCharge::set_value(int16_t value) {
    const int16_t clamped = std::clamp<int16_t>(value, 0, FULL);
    const int16_t previous = value_;
    const bool was_full = is_full();

    if (clamped > value_) {
        pending_gain_ += clamped - value_;
    }

    value_ = clamped;

    if (clamped > 0) {
        bar_fade_ms_ = 0;
    } else if (previous > 0) {
        bar_fade_ms_ = BAR_FADE_MS;
    }

    const bool now_full = is_full();

    if (now_full == was_full) {
        return;
    }

    if (now_full) {
        const Assets &src = assets();

        bar_full_ = src.bar_full;
        bar_full_.reset();
        orb_intro_ = src.orb_intro;
        orb_intro_.reset();
        orb_loop_ = src.orb_loop;
        orb_loop_.reset();
        orb_intro_ms_ = static_cast<int32_t>(orb_intro_.get_total_delay());
        orb_visible_ = true;
        orb_looping_ = false;
    } else {
        bar_full_ = Animation();
        orb_intro_ = Animation();
        orb_loop_ = Animation();
        orb_intro_ms_ = 0;
        orb_visible_ = false;
        orb_looping_ = false;
    }
}

float EnergyCharge::get_gain_hint_alpha() const {
    if (gain_hint_ms_ <= 0) {
        return 0.0f;
    }
    if (gain_hint_ms_ >= GAIN_HINT_FADE_MS) {
        return 1.0f;
    }
    return static_cast<float>(gain_hint_ms_)
           / static_cast<float>(GAIN_HINT_FADE_MS);
}

float EnergyCharge::get_bar_alpha() const {
    if (value_ > 0) {
        return 1.0f;
    }
    if (bar_fade_ms_ <= 0) {
        return 0.0f;
    }
    return static_cast<float>(bar_fade_ms_)
           / static_cast<float>(BAR_FADE_MS);
}

void EnergyCharge::update() {
    if (bar_fade_ms_ > 0) {
        bar_fade_ms_ -= Constants::TIMESTEP;
        if (bar_fade_ms_ < 0) {
            bar_fade_ms_ = 0;
        }
    }

    if (pending_gain_ > 0) {
        if (gain_hint_ms_ >= GAIN_HINT_MS - GAIN_HINT_BURST_MS) {
            shown_gain_ += pending_gain_;
        } else {
            shown_gain_ = pending_gain_;
        }
        pending_gain_ = 0;
        gain_hint_ms_ = GAIN_HINT_MS;
    } else if (gain_hint_ms_ > 0) {
        gain_hint_ms_ -= Constants::TIMESTEP;

        if (gain_hint_ms_ <= 0) {
            gain_hint_ms_ = 0;
            shown_gain_ = 0;
        }
    }

    if (!is_full()) {
        return;
    }

    bar_full_.update();

    if (!orb_visible_) {
        return;
    }

    if (orb_intro_ms_ > 0) {
        orb_intro_.update();
        orb_intro_ms_ -= Constants::TIMESTEP;

        if (orb_intro_ms_ <= 0) {
            orb_intro_ms_ = 0;
            orb_looping_ = true;
            orb_loop_.reset();
        }
    } else if (orb_looping_) {
        orb_loop_.update();
    }
}

void EnergyCharge::draw_aura(Point<int16_t> feet,
                             bool facing_right,
                             float alpha) const {
    if (!is_full() || !orb_visible_) {
        return;
    }

    const DrawArgument args(feet, facing_right);

    if (orb_intro_ms_ > 0) {
        orb_intro_.draw(args, alpha);
    } else if (orb_looping_) {
        orb_loop_.draw(args, alpha);
    }
}

void EnergyCharge::draw_bar(Point<int16_t> top_left, float alpha) const {
    const float opacity = get_bar_alpha();

    if (opacity <= 0.0f) {
        return;
    }

    const int16_t left = top_left.x();
    const int16_t top = top_left.y();

    if (is_full()) {
        bar_full_.draw(
            DrawArgument(Point<int16_t>(static_cast<int16_t>(left + 41),
                                        static_cast<int16_t>(top + 5)),
                         opacity),
            alpha);
        return;
    }

    const Assets &src = assets();

    src.bar_left.draw(DrawArgument(Point<int16_t>(left, top), opacity));
    src.bar_mid.draw(
        DrawArgument(Point<int16_t>(static_cast<int16_t>(left + BAR_INNER_LEFT), top),
                     Point<int16_t>(BAR_INNER_WIDTH, BAR_HEIGHT))
        + opacity);
    src.bar_right.draw(
        DrawArgument(Point<int16_t>(static_cast<int16_t>(left + 76), top),
                     opacity));

    const int32_t clamped = std::clamp<int32_t>(value_, 0, FULL);
    const int32_t fill = (clamped * BAR_INNER_WIDTH + FULL / 2) / FULL;

    if (fill > 0) {
        src.bar_fill.draw(
            DrawArgument(Point<int16_t>(static_cast<int16_t>(left + BAR_INNER_LEFT),
                                        static_cast<int16_t>(top + BAR_INNER_TOP)),
                         Point<int16_t>(static_cast<int16_t>(fill), BAR_INNER_HEIGHT))
            + opacity);
    }
}

void EnergyCharge::collect_textures(
    std::vector<const Texture *> &textures) {
    const Assets &src = assets();

    src.ring.collect_textures(textures);
    src.orb_intro.collect_textures(textures);
    src.orb_loop.collect_textures(textures);
    src.hit.collect_textures(textures);
}

const Animation &EnergyCharge::ring_animation() {
    return assets().ring;
}

const Animation &EnergyCharge::hit_animation() {
    return assets().hit;
}
}  // namespace ms
