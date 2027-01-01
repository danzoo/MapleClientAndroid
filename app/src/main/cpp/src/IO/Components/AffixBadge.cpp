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
#include "AffixBadge.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

#include <imgwz/wz.hpp>

#include "../../Graphics/Color.h"

namespace ms {
namespace {
constexpr int16_t AFFIX_GLOW_PAD = 3;
constexpr float AFFIX_GLOW_RADIUS = 3.0f;

Color affix_glow_color(size_t affixes) {
    if (affixes == 1) {
        return Color(0.35f, 0.57f, 1.00f, 1.0f);
    }
    if (affixes == 2) {
        return Color(1.00f, 0.78f, 0.24f, 1.0f);
    }
    return Color(0.78f, 0.45f, 1.00f, 1.0f);
}

// Same silhouette as the icon, feathered outwards, so the tinted draw reads as a soft halo.
// The halo is clipped to the slot's 32x32 icon box, the way the inventory UI frames an icon.
Texture build_affix_glow(const Texture &icon, Point<int16_t> origin) {
    const img::bitmap &bmp = icon.bitmap();
    const int16_t w = icon.width();
    const int16_t h = icon.height();
    if (!bmp || w <= 0 || h <= 0) {
        return {};
    }

    std::vector<uint8_t> pixels(bmp.length());
    if (bmp.decode_into(pixels.data(), pixels.size()) != pixels.size()) {
        return {};
    }

    std::vector<std::pair<int16_t, int16_t>> solid;
    solid.reserve(static_cast<size_t>(w) * h);
    for (int16_t y = 0; y < h; ++y) {
        for (int16_t x = 0; x < w; ++x) {
            if (pixels[(static_cast<size_t>(y) * w + x) * 4 + 3] > 32) {
                solid.emplace_back(x, y);
            }
        }
    }
    if (solid.empty()) {
        return {};
    }

    // Icon::draw shifts the texture (0,32) in Y, so the icon's top-left lands here in the slot.
    const int16_t tx = -origin.x();
    const int16_t ty = 32 - origin.y();

    const int16_t gw = w + AFFIX_GLOW_PAD * 2;
    const int16_t gh = h + AFFIX_GLOW_PAD * 2;
    std::vector<uint8_t> out(static_cast<size_t>(gw) * gh * 4, 0);
    for (int16_t gy = 0; gy < gh; ++gy) {
        for (int16_t gx = 0; gx < gw; ++gx) {
            const int16_t x = gx - AFFIX_GLOW_PAD;
            const int16_t y = gy - AFFIX_GLOW_PAD;
            const int16_t sx_pos = tx + x;
            const int16_t sy_pos = ty + y;
            if (sx_pos < 0 || sx_pos >= 32 || sy_pos < 0 || sy_pos >= 32) {
                continue;
            }
            float best = AFFIX_GLOW_RADIUS;
            for (const auto &[sx, sy] : solid) {
                const float dx = static_cast<float>(sx - x);
                const float dy = static_cast<float>(sy - y);
                const float d = std::sqrt(dx * dx + dy * dy);
                if (d < best) {
                    best = d;
                    if (best == 0.0f) {
                        break;
                    }
                }
            }
            if (best >= AFFIX_GLOW_RADIUS) {
                continue;
            }
            const float t = 1.0f - best / AFFIX_GLOW_RADIUS;
            uint8_t *p = &out[(static_cast<size_t>(gy) * gw + gx) * 4];
            p[0] = 255;
            p[1] = 255;
            p[2] = 255;
            p[3] = static_cast<uint8_t>(
                std::min(255.0f, std::pow(t, 0.9f) * 255.0f));
        }
    }

    return Texture(img::bitmap(std::make_shared<std::vector<uint8_t>>(std::move(out)),
                               gw,
                               gh));
}
}  // namespace

AffixBadge::AffixBadge() {
    // The Item/Quality triangles: 1 blue, 2 violet, 3 gold. Affixes map 1/2/3 to blue/gold/violet.
    img::node quality = img::wz::ui["UIWindow2.img"]["Item"]["Quality"];
    badge_1_ = quality["1"]["0"];
    badge_2_ = quality["3"]["0"];
    badge_3_ = quality["2"]["0"];
}

void AffixBadge::draw_glow(Point<int16_t> cell,
                           int32_t item_id,
                           const Texture &icon,
                           size_t affixes) const {
    if (affixes == 0) {
        return;
    }

    auto glow = glows_.find(item_id);
    if (glow == glows_.end()) {
        glow = glows_.emplace(item_id, build_affix_glow(icon, icon.get_origin())).first;
    }

    if (!glow->second.is_valid()) {
        return;
    }

    // The icon texture is shifted (0,32) by Icon, so its top-left sits at
    // cell + (-origin.x, 32 - origin.y); the halo carries AFFIX_GLOW_PAD pixels of feather on
    // each side.
    const Point<int16_t> origin = icon.get_origin();
    glow->second.draw(DrawArgument(
        cell + Point<int16_t>(-origin.x() - AFFIX_GLOW_PAD,
                              32 - origin.y() - AFFIX_GLOW_PAD),
        affix_glow_color(affixes)));
}

void AffixBadge::draw_badge(Point<int16_t> cell, size_t affixes) const {
    const Texture *badge = nullptr;
    if (affixes == 1) {
        badge = &badge_1_;
    } else if (affixes == 2) {
        badge = &badge_2_;
    } else if (affixes >= 3) {
        badge = &badge_3_;
    }
    if (badge) {
        badge->draw(cell + Point<int16_t>(1, 1));
    }
}
}  // namespace ms
