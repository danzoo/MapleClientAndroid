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
#include "Obj.h"

#include <imgwz/wz.hpp>

#ifdef MS_DEBUG_HITBOXES
#include <array>

#include "../../Graphics/GraphicsGL.h"
#endif

namespace ms {
Obj::Obj(const img::node &src) {
    auto node = img::wz::map["Obj"][src["oS"] + ".img"][src["l0"]][src["l1"]]
                              [src["l2"]];
    animation_ = Animation(node);
    pos_ = Point<int16_t>(src["x"], src["y"]);
    flip_ = src["f"].get_bool();
    z_ = src["z"];

    // Trap hitboxes are per frame: a frame carries lt/rb only while it should hurt, so
    // intermittent traps (steam columns, falling rocks, ice spikes) are inert on their
    // idle/fade frames. Frames that define no box, such as the ice/laser sets, stay inert.
    if (src["oS"].get_string() == "trap") {
        trap_damage_ = node["damage"];
    }
}

Rectangle<int16_t> Obj::trap_box() const {
    const Rectangle<int16_t> bounds = animation_.get_bounds();
    if (!has_trap_damage() || bounds.straight()) {
        return {};
    }
    int16_t left = flip_ ? pos_.x() - bounds.right() : pos_.x() + bounds.left();
    int16_t right = flip_ ? pos_.x() - bounds.left() : pos_.x() + bounds.right();
    return Rectangle<int16_t>(left, right, pos_.y() + bounds.top(), pos_.y() + bounds.bottom());
}

int16_t Obj::trap_damage_at(const Rectangle<int16_t> &body) const {
    const Rectangle<int16_t> box = trap_box();
    if (!box.straight() && box.overlaps(body)) {
        return trap_damage_;
    }
    return 0;
}

#ifdef MS_DEBUG_HITBOXES
void Obj::draw_debug_trap_hitbox(Point<int16_t> viewpos) const {
    const Rectangle<int16_t> box = trap_box();
    if (box.straight()) {
        return;
    }

    // The collision box is already in world coordinates, with the object's flip applied.
    const double left = box.left() + viewpos.x();
    const double right = box.right() + viewpos.x();
    const double top = box.top() + viewpos.y();
    const double bottom = box.bottom() + viewpos.y();
    const std::array<Point<double>, 4> corners {
        Point<double>(left, top),
        Point<double>(right, top),
        Point<double>(right, bottom),
        Point<double>(left, bottom)
    };
    const Color trap_color(1.0f, 0.65f, 0.0f, 0.9f);
    auto &graphics = GraphicsGL::get();
    for (size_t i = 0; i < corners.size(); ++i) {
        graphics.draw_debug_line(corners[i], corners[(i + 1) % corners.size()], trap_color);
    }
}
#endif

void Obj::update() {
    animation_.update();
}

void Obj::draw(Point<int16_t> viewpos, float inter) const {
    animation_.draw(DrawArgument(pos_ + viewpos, flip_), inter);
}

void Obj::collect_textures(std::vector<const Texture *> &textures) const {
    animation_.collect_textures(textures);
}

uint8_t Obj::getz() const {
    return z_;
}
}  // namespace ms