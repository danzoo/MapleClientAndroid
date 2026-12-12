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
#include "Mist.h"

#include <imgwz/wz.hpp>

#include <algorithm>
#include <cmath>
#include <random>

#include "../../Character/SkillLookup.h"
#include "../../Constants.h"
#include "Layer.h"

namespace ms {
namespace {
// The mist is ground coverage, so it sits above the mobs and below the
// characters on the same layer.
constexpr int8_t MIST_LAYER = Layer::ZERO;
constexpr float FADE_IN_MS = 350.0f;
constexpr float FADE_OUT_MS = 450.0f;
}  // namespace

Mist::Mist(int32_t oid,
           int32_t owner_cid,
           int32_t skill_id,
           Rectangle<int16_t> area) :
    MapObject(oid, Point<int16_t>(area.left() + area.width() / 2,
                                  area.top() + area.height() / 2)),
    owner_cid_(owner_cid),
    skill_id_(skill_id),
    area_(area) {
    load_puffs();
}

int32_t Mist::get_owner_id() const {
    return owner_cid_;
}

Rectangle<int16_t> Mist::get_area() const {
    return area_;
}

bool Mist::has_visual() const {
    return !puffs_.empty();
}

Rectangle<int16_t> Mist::get_visual_bounds() const {
    return Rectangle<int16_t>(
        static_cast<int16_t>(std::lround(cloud_.center_x - cloud_.radius_x)),
        static_cast<int16_t>(std::lround(cloud_.center_x + cloud_.radius_x)),
        static_cast<int16_t>(std::lround(cloud_.center_y - cloud_.radius_y)),
        static_cast<int16_t>(std::lround(cloud_.center_y + cloud_.radius_y)));
}

const Mist::CloudShape &Mist::get_cloud_shape() const {
    return cloud_;
}

void Mist::clear_occluders() {
    occluders_.clear();
}

void Mist::add_occluder(const CloudShape &shape) {
    occluders_.push_back(shape);
}

void Mist::load_puffs() {
    // Mob mists carry a MobSkillType id rather than a Skill.wz id; they have no player
    // skill art to fill the box with.
    if (skill_id_ < 10000) {
        return;
    }

    std::string strid = skill_lookup::string_id(skill_id_);
    img::node skill =
        img::wz::skill[skill_lookup::img_name(skill_id_)]["skill"][strid];

    // Poison Mist and Smoke Screen carry their cloud puffs under `tile`. Older
    // data layouts only have the cast puff under `effect`, so fall back to it
    // rather than drawing an invisible mist.
    img::node tiles = skill["tile"];
    if (tiles.size() == 0) {
        tiles = skill["effect"];
    }
    if (tiles.size() == 0) {
        return;
    }

    std::vector<Animation> art;
    double average_width = 0.0;
    double average_height = 0.0;
    for (const auto &child : tiles) {
        if (child.size() == 0) {
            continue;
        }

        Animation animation(child);
        const Point<int16_t> size = animation.get_dimensions();
        if (size.x() <= 0 || size.y() <= 0) {
            continue;
        }

        average_width += size.x();
        average_height += size.y();
        art.push_back(std::move(animation));
    }
    if (art.empty()) {
        return;
    }

    average_width /= art.size();
    average_height /= art.size();

    // Tile the box at a spacing below one puff diameter so the cloud overlaps and fills the
    // whole lt/rb rectangle instead of leaving gaps between a handful of puffs.
    const int32_t width = std::max<int32_t>(1, area_.width());
    const int32_t height = std::max<int32_t>(1, area_.height());
    const float spacing_x = std::max(48.0f, static_cast<float>(average_width) * 0.72f);
    const float spacing_y = std::max(44.0f, static_cast<float>(average_height) * 0.72f);
    const int columns =
        std::max(1, static_cast<int>(std::ceil(width / spacing_x)));
    const int rows = std::max(1, static_cast<int>(std::ceil(height / spacing_y)));

    std::mt19937 rng(static_cast<uint32_t>(oid_));
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);

    // Every cast draws its own cloud: vary the ellipse radii, nudge its centre and
    // shift the cell grid so repeated mists never look like the same stamped pattern.
    const float radius_scale_x = 0.80f + unit(rng) * 0.20f;
    const float radius_scale_y = 0.80f + unit(rng) * 0.20f;
    const float center_offset_x = (unit(rng) - 0.5f) * width * 0.12f;
    const float center_offset_y = (unit(rng) - 0.5f) * height * 0.12f;
    const float phase_x = unit(rng);
    const float phase_y = unit(rng);
    const float jitter_amplitude = 0.18f + unit(rng) * 0.16f;
    std::uniform_real_distribution<float> jitter(-jitter_amplitude, jitter_amplitude);
    const size_t art_offset =
        static_cast<size_t>(unit(rng) * static_cast<float>(art.size()));

    const float cellwidth = static_cast<float>(width) / columns;
    const float cellheight = static_cast<float>(height) / rows;

    // The damage area stays the full lt/rb rectangle; only the cloud silhouette is
    // rounded. Keep cells whose centre falls inside the ellipse, which leaves the
    // corners empty and turns the block into a cloud shape.
    const double ellipse_x = area_.left() + width / 2.0 + center_offset_x;
    const double ellipse_y = area_.top() + height / 2.0 + center_offset_y;
    const double ellipse_rx =
        std::max(1.0, (width / 2.0) * radius_scale_x);
    const double ellipse_ry =
        std::max(1.0, (height / 2.0) * radius_scale_y);

    cloud_.center_x = ellipse_x;
    cloud_.center_y = ellipse_y;
    cloud_.radius_x = ellipse_rx;
    cloud_.radius_y = ellipse_ry;

    puffs_.reserve(static_cast<size_t>(columns) * rows);
    for (int row = 0; row < rows; row++) {
        for (int column = 0; column < columns; column++) {
            const float centerx = area_.left() + (column + phase_x) * cellwidth
                                  + jitter(rng) * cellwidth;
            const float centery = area_.top() + (row + phase_y) * cellheight
                                  + jitter(rng) * cellheight;

            const double nx = (centerx - ellipse_x) / ellipse_rx;
            const double ny = (centery - ellipse_y) / ellipse_ry;
            if (nx * nx + ny * ny > 1.0) {
                continue;
            }

            const size_t art_index =
                (art_offset + static_cast<size_t>(row) * 7
                 + static_cast<size_t>(column) * 3)
                % art.size();

            Puff puff;
            puff.animation = art[art_index];

            // Keep the whole sprite inside the lt/rb box: the drawn texture spans
            // origin.x() to the left of the origin point and the remaining width to the
            // right, so pull the centre in until both edges land on or inside the box.
            const Point<int16_t> origin = puff.animation.get_origin();
            const Point<int16_t> size = puff.animation.get_dimensions();
            const int32_t min_x = area_.left() + origin.x();
            const int32_t max_x = area_.right() - (size.x() - origin.x());
            const int32_t min_y = area_.top() + origin.y();
            const int32_t max_y = area_.bottom() - (size.y() - origin.y());

            int32_t px = static_cast<int32_t>(std::lround(centerx));
            int32_t py = static_cast<int32_t>(std::lround(centery));

            if (min_x <= max_x) {
                px = std::clamp(px, min_x, max_x);
            } else {
                px = area_.left() + area_.width() / 2;
            }
            if (min_y <= max_y) {
                py = std::clamp(py, min_y, max_y);
            } else {
                py = area_.top() + area_.height() / 2;
            }

            puff.position = Point<int16_t>(static_cast<int16_t>(px),
                                           static_cast<int16_t>(py));
            puffs_.push_back(std::move(puff));
        }
    }
}

void Mist::draw(double viewx, double viewy, float alpha) const {
    const auto xshift = static_cast<int16_t>(std::lround(viewx));
    const auto yshift = static_cast<int16_t>(std::lround(viewy));
    const float opacity = std::clamp(opacity_, 0.0f, 1.0f);

    for (const auto &puff : puffs_) {
        // A newer overlapping cloud owns the shared area; do not paint the older
        // cloud's puffs there, or the overlap would blend two texture layers.
        bool covered = false;
        for (const auto &shape : occluders_) {
            if (shape.contains(puff.position.x(), puff.position.y())) {
                covered = true;
                break;
            }
        }
        if (covered) {
            continue;
        }

        const Point<int16_t> absolute(
            static_cast<int16_t>(puff.position.x() + xshift),
            static_cast<int16_t>(puff.position.y() + yshift));
        puff.animation.draw(DrawArgument(absolute, opacity), alpha);
    }
}

int8_t Mist::update(const Physics &) {
    if (!active_) {
        return MIST_LAYER;
    }

    if (fading_out_) {
        opacity_ -= Constants::TIMESTEP / FADE_OUT_MS;
        if (opacity_ <= 0.0f) {
            opacity_ = 0.0f;
            deactivate();
            return -1;
        }
    } else if (opacity_ < 1.0f) {
        opacity_ += Constants::TIMESTEP / FADE_IN_MS;
        if (opacity_ > 1.0f) {
            opacity_ = 1.0f;
        }
    }

    for (auto &puff : puffs_) {
        // The tile animations are short alpha fades; loop them for as long as
        // the server keeps the mist on the map.
        if (puff.animation.update()) {
            puff.animation.reset();
        }
    }

    return MIST_LAYER;
}

void Mist::destroy() {
    fading_out_ = true;
}

int8_t Mist::get_layer() const {
    return MIST_LAYER;
}
}  // namespace ms
