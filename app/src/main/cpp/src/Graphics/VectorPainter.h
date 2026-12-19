//	This file is part of the continued Journey MMORPG client
//	Copyright (C) 2015-2024  Daniel Allendorf, Ryan Payton, Bizhou Xing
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

#include <cstddef>

#include "Color.h"

namespace ms {
// Solid-colour vector shapes, queued into the active pass as triangles. Every edge is feathered
// with a thin alpha ramp so the shapes stay smooth at the interface's magnification. Coordinates
// are in the active pass's layout space; shapes are submitted below the pass's textured quads,
// so pictures and lettering drawn afterwards cover them.
namespace VectorPainter {
    struct Vec2 {
        float x;
        float y;
    };

    // The same colour with its alpha multiplied by alpha, clamped to the valid range.
    Color fade(const Color &color, float alpha);

    void circle(float cx, float cy, float radius, const Color &color, int segments = 0);

    // A stroked circle: the band from radius - thickness / 2 to radius + thickness / 2.
    void ring(float cx,
              float cy,
              float radius,
              float thickness,
              const Color &color,
              int segments = 0);

    // A filled convex polygon, given in either winding order.
    void polygon(const Vec2 *points, size_t count, const Color &color);

    void rect(float left, float top, float right, float bottom, const Color &color);

    void line(float x0, float y0, float x1, float y1, float thickness, const Color &color);
}  // namespace VectorPainter
}  // namespace ms
