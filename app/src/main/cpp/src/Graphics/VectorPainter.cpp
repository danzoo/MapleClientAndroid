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
#include "VectorPainter.h"

#include "GraphicsGL.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace ms {
namespace VectorPainter {
namespace {
constexpr float kTau = 6.28318530717958647692f;

// Width of the transparent fringe around an edge, in layout units. The interface is magnified
// past this by UI_SCALE, so it lands on about one screen pixel.
constexpr float kFringe = 0.85f;

Color clear_of(const Color &color) {
    return Color(color.r(), color.g(), color.b(), 0.0f);
}

int circle_segments(float radius, int requested) {
    if (requested > 1) {
        return requested;
    }

    const int by_size = static_cast<int>(std::ceil(radius * 1.4f));

    return std::clamp(by_size, 16, 72);
}

void triangle(float ax,
              float ay,
              const Color &ca,
              float bx,
              float by,
              const Color &cb,
              float cx,
              float cy,
              const Color &cc) {
    GraphicsGL::get().draw_mesh_triangle(ax, ay, ca, bx, by, cb, cx, cy, cc);
}

void quad(float ax,
          float ay,
          const Color &ca,
          float bx,
          float by,
          const Color &cb,
          float cx,
          float cy,
          const Color &cc,
          float dx,
          float dy,
          const Color &cd) {
    triangle(ax, ay, ca, bx, by, cb, cx, cy, cc);
    triangle(ax, ay, ca, cx, cy, cc, dx, dy, cd);
}

Vec2 outward_normal(const Vec2 &a, const Vec2 &b) {
    const float ex = b.x - a.x;
    const float ey = b.y - a.y;
    const float length = std::hypot(ex, ey);

    return length > 1e-6f ? Vec2{ ey / length, -ex / length } : Vec2{ 0.0f, 0.0f };
}
}  // namespace

Color fade(const Color &color, float alpha) {
    return Color(color.r(),
                 color.g(),
                 color.b(),
                 std::clamp(color.a() * alpha, 0.0f, 1.0f));
}

void circle(float cx, float cy, float radius, const Color &color, int segments) {
    if (radius <= 0.0f || color.a() <= 0.0f) {
        return;
    }

    const int count = circle_segments(radius, segments);
    const Color clear = clear_of(color);
    const float outer = radius + kFringe;

    float inner_x = cx + radius;
    float inner_y = cy;
    float outer_x = cx + outer;
    float outer_y = cy;

    for (int i = 1; i <= count; ++i) {
        const float angle = kTau * static_cast<float>(i % count) / static_cast<float>(count);
        const float c = std::cos(angle);
        const float s = std::sin(angle);
        const float next_inner_x = cx + c * radius;
        const float next_inner_y = cy + s * radius;
        const float next_outer_x = cx + c * outer;
        const float next_outer_y = cy + s * outer;

        triangle(cx, cy, color, inner_x, inner_y, color, next_inner_x, next_inner_y, color);
        quad(inner_x,
             inner_y,
             color,
             next_inner_x,
             next_inner_y,
             color,
             next_outer_x,
             next_outer_y,
             clear,
             outer_x,
             outer_y,
             clear);

        inner_x = next_inner_x;
        inner_y = next_inner_y;
        outer_x = next_outer_x;
        outer_y = next_outer_y;
    }
}

void ring(float cx,
          float cy,
          float radius,
          float thickness,
          const Color &color,
          int segments) {
    if (radius <= 0.0f || thickness <= 0.0f || color.a() <= 0.0f) {
        return;
    }

    const float outer_edge = radius + thickness * 0.5f;
    const float inner_edge = std::max(0.0f, radius - thickness * 0.5f);
    const int count = circle_segments(outer_edge, segments);
    const Color clear = clear_of(color);

    // Four concentric vertices per step: inner fade, inner edge, outer edge, outer fade.
    const bool fade_inner = inner_edge > kFringe;
    const float radii[4] = {
        fade_inner ? inner_edge - kFringe : inner_edge,
        inner_edge,
        outer_edge,
        outer_edge + kFringe
    };
    const Color colors[4] = { fade_inner ? clear : color, color, color, clear };

    float previous_x[4];
    float previous_y[4];

    for (int level = 0; level < 4; ++level) {
        previous_x[level] = cx + radii[level];
        previous_y[level] = cy;
    }

    for (int i = 1; i <= count; ++i) {
        const float angle = kTau * static_cast<float>(i % count) / static_cast<float>(count);
        const float c = std::cos(angle);
        const float s = std::sin(angle);
        float current_x[4];
        float current_y[4];

        for (int level = 0; level < 4; ++level) {
            current_x[level] = cx + c * radii[level];
            current_y[level] = cy + s * radii[level];
        }

        for (int band = 0; band < 3; ++band) {
            const Color &inner_color = colors[band];
            const Color &outer_color = colors[band + 1];
            quad(previous_x[band],
                 previous_y[band],
                 inner_color,
                 current_x[band],
                 current_y[band],
                 inner_color,
                 current_x[band + 1],
                 current_y[band + 1],
                 outer_color,
                 previous_x[band + 1],
                 previous_y[band + 1],
                 outer_color);
        }

        for (int level = 0; level < 4; ++level) {
            previous_x[level] = current_x[level];
            previous_y[level] = current_y[level];
        }
    }
}

void polygon(const Vec2 *points, size_t count, const Color &color) {
    if (!points || count < 3 || color.a() <= 0.0f) {
        return;
    }

    double signed_area = 0.0;

    for (size_t i = 0; i < count; ++i) {
        const Vec2 &a = points[i];
        const Vec2 &b = points[(i + 1) % count];
        signed_area += static_cast<double>(a.x) * b.y - static_cast<double>(b.x) * a.y;
    }

    if (std::abs(signed_area) < 1e-6) {
        return;
    }

    const bool reversed = signed_area < 0.0;

    auto vertex = [&](size_t i) -> const Vec2 & {
        return reversed ? points[count - 1 - i] : points[i];
    };

    float cx = 0.0f;
    float cy = 0.0f;

    for (size_t i = 0; i < count; ++i) {
        cx += vertex(i).x;
        cy += vertex(i).y;
    }

    cx /= static_cast<float>(count);
    cy /= static_cast<float>(count);

    for (size_t i = 0; i < count; ++i) {
        const Vec2 &a = vertex(i);
        const Vec2 &b = vertex((i + 1) % count);
        triangle(cx, cy, color, a.x, a.y, color, b.x, b.y, color);
    }

    auto offset_vertex = [&](size_t i) -> Vec2 {
        const Vec2 &previous = vertex((i + count - 1) % count);
        const Vec2 &current = vertex(i);
        const Vec2 &next = vertex((i + 1) % count);
        const Vec2 in_normal = outward_normal(previous, current);
        const Vec2 out_normal = outward_normal(current, next);
        float mx = in_normal.x + out_normal.x;
        float my = in_normal.y + out_normal.y;
        const float miter_length = std::hypot(mx, my);

        if (miter_length < 1e-4f) {
            mx = out_normal.x;
            my = out_normal.y;
        } else {
            mx /= miter_length;
            my /= miter_length;
        }

        const float cos_half = mx * out_normal.x + my * out_normal.y;
        const float reach = kFringe / std::max(cos_half, 0.35f);

        return Vec2{ current.x + mx * reach, current.y + my * reach };
    };

    const Color clear = clear_of(color);

    for (size_t i = 0; i < count; ++i) {
        const Vec2 &a = vertex(i);
        const Vec2 &b = vertex((i + 1) % count);
        const Vec2 expanded_a = offset_vertex(i);
        const Vec2 expanded_b = offset_vertex((i + 1) % count);

        quad(a.x,
             a.y,
             color,
             b.x,
             b.y,
             color,
             expanded_b.x,
             expanded_b.y,
             clear,
             expanded_a.x,
             expanded_a.y,
             clear);
    }
}

void rect(float left, float top, float right, float bottom, const Color &color) {
    if (left > right) {
        std::swap(left, right);
    }

    if (top > bottom) {
        std::swap(top, bottom);
    }

    const Vec2 points[4] = { { left, top },
                             { right, top },
                             { right, bottom },
                             { left, bottom } };
    polygon(points, 4, color);
}

void line(float x0, float y0, float x1, float y1, float thickness, const Color &color) {
    if (thickness <= 0.0f) {
        return;
    }

    const float dx = x1 - x0;
    const float dy = y1 - y0;
    const float length = std::hypot(dx, dy);

    if (length < 1e-4f) {
        return;
    }

    const float nx = -dy / length * thickness * 0.5f;
    const float ny = dx / length * thickness * 0.5f;
    const Vec2 points[4] = { { x0 + nx, y0 + ny },
                             { x1 + nx, y1 + ny },
                             { x1 - nx, y1 - ny },
                             { x0 - nx, y0 - ny } };
    polygon(points, 4, color);
}
}  // namespace VectorPainter
}  // namespace ms
