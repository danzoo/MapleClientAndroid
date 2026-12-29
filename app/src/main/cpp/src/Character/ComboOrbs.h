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

#include <array>
#include <cstdint>
#include <vector>

#include "../Graphics/Animation.h"
#include "../Graphics/Texture.h"
#include "../Template/Point.h"

namespace ms {
// 斗气集中 (1111002) / 进阶斗气 (1120003): the combo counter drawn around the character.
// Skill.wz/111.img/1111002/state holds the blue central swirl (0) and five orb glyphs (1..5);
// Skill.wz/112.img/1120003/state holds the purple set used to replace blue orbs one by one
// once more than five combo points are held. The server's BuffStat::COMBO value is one
// higher than the visible combo count.
class ComboOrbs {
public:
    static constexpr int32_t VISIBLE_ORBS = 5;
    static constexpr int32_t MAX_ORBS = 10;

    // Show the combo state with the given combo count (0..10). Orbs 1..5 appear blue from
    // 1111002; counts 6..10 keep the five positions and turn them purple one by one from
    // 1120003, while the centre swirl switches to the purple version. Newly visible or
    // re-coloured orbs fade/zoom in over their WZ delay; unchanged orbs stay static.
    void set_orbs(int32_t orbs);

    // Hide the whole combo state (buff cancelled or character reset).
    void clear();

    bool is_active() const { return active_; }
    int32_t get_orbs() const { return count_; }

    // Advance the per-orb pop-in animations; once per character tick.
    void update();

    // Draw the orbs around the character, anchored at its feet.
    void draw(Point<int16_t> anchor, float opacity) const;

    static void collect_textures(std::vector<const Texture *> &textures);

private:
    bool active_ = false;
    int32_t count_ = 0;
    std::array<int16_t, VISIBLE_ORBS> fade_ms_ {};
    std::array<int16_t, VISIBLE_ORBS> fade_out_ms_ {};
    std::array<bool, VISIBLE_ORBS> purple_ {};
    int16_t center_fade_out_ms_ = 0;
    float angle_ = 0.0f;
};
}  // namespace ms
