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

#include "../../Graphics/Geometry.h"
#include "../../Graphics/Texture.h"
#include "../../Template/Interpolated.h"

namespace ms {
// A translucent time fill clipped either to the shared 30x30 rounded icon outline or, for pieces
// shown without that frame (monster cards), to the picture's own opaque silhouette.
class IconCover {
public:
    enum Type { BUFF, COOLDOWN };

    IconCover(Type type, int32_t duration, int32_t elapsed = 0);

    // Clip the fill to the texture's own alpha shape instead of the generic icon outline. The
    // spans are read once here; position at draw time is the texture's top-left on screen.
    void set_shape(const Texture &texture);

    void draw(Point<int16_t> position, float alpha) const;

    // Draw shared cooldown state without starting a separate timer per icon.
    // position is the cover's top-left; remaining_scale is the fraction left.
    static void draw_cooldown(Point<int16_t> position,
                              float remaining_scale,
                              float opacity = 1.0f);

    void update();

    // Correct the clock against its original duration, not a new full cover.
    void sync_remaining(int32_t remaining);

private:
    static void draw_fill(const ColorBox &cover,
                          Point<int16_t> position,
                          float scale);

    // One opaque run of a shaped row, relative to the texture's top-left.
    struct ShapeSpan {
        int16_t y;
        int16_t left;
        int16_t width;
    };

    void draw_shaped(Point<int16_t> position, float scale) const;

    ColorBox cover_;
    Linear<float> yscale_;
    float scale_step_;
    int32_t duration_;
    Type type_;
    // Non-empty only in shaped mode; rows sorted by y.
    std::vector<ShapeSpan> shape_;
    int16_t shape_height_ = 0;
};
}  // namespace ms