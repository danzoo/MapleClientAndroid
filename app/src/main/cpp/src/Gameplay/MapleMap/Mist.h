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

#include "../../Graphics/Animation.h"
#include "../../Template/Point.h"
#include "../../Template/Rectangle.h"
#include "MapObject.h"

namespace ms {
// A ground mist spawned by a skill (Poison Mist, Smoke Screen, ...). The server
// owns the box and the lifetime; the client mirrors them and fills the box with
// the skill's WZ `tile` cloud puffs, each looping its own fade animation.
class Mist : public MapObject {
public:
    Mist(int32_t oid, int32_t owner_cid, int32_t skill_id, Rectangle<int16_t> area);

    void draw(double viewx, double viewy, float alpha) const override;

    int8_t update(const Physics &physics) override;

    int8_t get_layer() const override;

    // The server has removed the mist: fade the cloud out before retiring it.
    void destroy();

    int32_t get_owner_id() const;
    Rectangle<int16_t> get_area() const;

    // The visible cloud is the ellipse the puffs were laid out in. Overlapping mists
    // share one texture layer: a newer cloud claims the overlap and older clouds skip
    // the puffs whose centres fall inside it.
    struct CloudShape {
        double center_x = 0.0;
        double center_y = 0.0;
        double radius_x = 0.0;
        double radius_y = 0.0;

        bool contains(double x, double y) const {
            if (radius_x <= 0.0 || radius_y <= 0.0) {
                return false;
            }
            const double nx = (x - center_x) / radius_x;
            const double ny = (y - center_y) / radius_y;
            return nx * nx + ny * ny <= 1.0;
        }
    };

    bool has_visual() const;
    Rectangle<int16_t> get_visual_bounds() const;
    const CloudShape &get_cloud_shape() const;
    void clear_occluders();
    void add_occluder(const CloudShape &shape);

private:
    void load_puffs();

    struct Puff {
        Animation animation;
        Point<int16_t> position;
    };

    int32_t owner_cid_;
    int32_t skill_id_;
    Rectangle<int16_t> area_;
    std::vector<Puff> puffs_;
    CloudShape cloud_;
    std::vector<CloudShape> occluders_;

    // 0 on spawn, ramps up over the fade-in. On removal it ramps back down and the
    // object retires itself through update().
    float opacity_ = 0.0f;
    bool fading_out_ = false;
};
}  // namespace ms
