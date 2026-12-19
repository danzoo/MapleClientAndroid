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
#include <vector>

#include "../Graphics/Animation.h"
#include "../Graphics/Texture.h"
#include "../Template/Point.h"

namespace ms {
// 能量获得 (5110001): the status-bar charge gauge and the full-charge orb aura.
// The server reports the charge through BuffStat::ENERGY_CHARGE (0..10000 while
// filling; a full charge is marked at 10000, while the server's own state uses
// 15000). The gauge art lives in UI.wz/UIWindow2.img/EnergyBar, and the skill
// image supplies the ground ring burst (`special`), the orb formation and idle
// loop (`effect/0`, `effect/1`) and the charged-attack impact flash (`hit/0`).
class EnergyCharge {
public:
    static constexpr int16_t FULL = 10000;

    // Set the charge amount; 10000 or above means fully charged.
    void set_value(int16_t value);

    bool is_full() const { return value_ >= FULL; }
    int16_t get_value() const { return value_; }

    // The +N hint shown to the right of the gauge: total gained since the last
    // hint flush, or 0 once the short display window has run out.
    int32_t get_gain_hint() const { return gain_hint_ms_ > 0 ? shown_gain_ : 0; }

    // Opacity of the +N hint: fades out over its last moments before hiding.
    float get_gain_hint_alpha() const;

    // Opacity of the gauge itself: 1 while charged, fading out after it empties.
    float get_bar_alpha() const;

    // Advance the full-bar flash and the orb animations; once per character tick.
    void update();

    // Draw the full-charge orb over the body, anchored at the character's feet.
    void draw_aura(Point<int16_t> feet, bool facing_right, float alpha) const;

    // Draw the gauge at the given top-left, as a fixed HUD element. While filling
    // it is a static, fully opaque fill; at full charge it plays the bright pulse
    // animation; an empty gauge draws nothing. alpha is the HUD frame interpolation.
    void draw_bar(Point<int16_t> top_left, float alpha) const;

    static void collect_textures(std::vector<const Texture *> &textures);
    static const Animation &ring_animation();
    static const Animation &hit_animation();

private:
    int16_t value_ = 0;
    int32_t pending_gain_ = 0;
    int32_t shown_gain_ = 0;
    int32_t gain_hint_ms_ = 0;
    int32_t bar_fade_ms_ = 0;
    Animation bar_full_;
    Animation orb_intro_;
    Animation orb_loop_;
    int32_t orb_intro_ms_ = 0;
    bool orb_visible_ = false;
    bool orb_looping_ = false;
};
}  // namespace ms
