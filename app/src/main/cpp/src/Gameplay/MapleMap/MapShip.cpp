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
#include "MapShip.h"

#include <algorithm>
#include <cmath>
#include <string>

#include <imgwz/wz.hpp>

#include "../../Constants.h"

namespace ms {
namespace {
// The ride map writes "Map/Obj/vehicle/ship/ossyria/97" without the .img suffix that
// the dock maps carry; add it so both resolve to the same archive node.
std::string resolve_ship_path(const std::string &raw) {
    std::string path = raw;

    if (path.rfind("Map/", 0) == 0) {
        path.erase(0, 4);
    }

    const auto dir_end = path.find('/');

    if (dir_end == std::string::npos) {
        return path;
    }

    const auto file_end = path.find('/', dir_end + 1);
    const std::string file = path.substr(
        dir_end + 1,
        file_end == std::string::npos ? std::string::npos : file_end - dir_end - 1);

    if (file.size() < 4 || file.compare(file.size() - 4, 4, ".img") != 0) {
        path.insert(file_end == std::string::npos ? path.size() : file_end, ".img");
    }

    return path;
}
}  // namespace

MapShip::MapShip() = default;

MapShip::MapShip(const img::node &src) {
    if (!src) {
        return;
    }

    const std::string raw = src["shipObj"].get_string();

    if (raw.empty()) {
        return;
    }

    const img::node node = img::wz::map.resolve(resolve_ship_path(raw));

    if (!node) {
        return;
    }

    animation_ = Animation(node);
    x_ = static_cast<int16_t>(src["x"].get_integer(0));
    x0_ = static_cast<int16_t>(src["x0"].get_integer(x_));
    pos_ = Point<int16_t>(x_, static_cast<int16_t>(src["y"].get_integer(0)));
    flip_ = src["f"].get_bool();
    layer_ = static_cast<int8_t>(
        std::clamp<int64_t>(src["z"].get_integer(0), 0, Layer::LENGTH - 1));
    enemy_kind_ = src["shipKind"].get_integer(0) != 0;
    move_ms_ = static_cast<int32_t>(src["tMove"].get_integer(0)) * 1000;
    visible_ = !enemy_kind_;
    loaded_ = true;
}

void MapShip::draw(Layer::Id layer, Point<int16_t> viewpos, float alpha) const {
    if (!loaded_ || !visible_ || layer != static_cast<Layer::Id>(layer_)) {
        return;
    }

    animation_.draw(DrawArgument(pos_ + viewpos, flip_), alpha);
}

void MapShip::update() {
    if (!loaded_) {
        return;
    }

    animation_.update();

    if (move_remaining_ms_ <= 0) {
        return;
    }

    const int32_t step =
        std::min<int32_t>(Constants::TIMESTEP, move_remaining_ms_);
    move_remaining_ms_ -= step;

    if (move_remaining_ms_ <= 0) {
        pos_.set_x(static_cast<int16_t>(move_to_));
    } else {
        const double t = 1.0 - static_cast<double>(move_remaining_ms_) / move_ms_;
        pos_.set_x(static_cast<int16_t>(
            std::lround(move_from_ + (move_to_ - move_from_) * t)));
    }
}

void MapShip::collect_textures(std::vector<const Texture *> &textures) const {
    if (loaded_) {
        animation_.collect_textures(textures);
    }
}

void MapShip::set_docked(bool docked) {
    if (!loaded_) {
        return;
    }

    if (enemy_kind_) {
        visible_ = docked;
        return;
    }

    const int16_t target = docked ? x_ : x0_;

    // The state packet that follows SET_FIELD describes where the ship already is, not
    // a trip to replay; only state changes while the map is visible animate.
    if (!state_received_) {
        state_received_ = true;
        move_remaining_ms_ = 0;
        pos_.set_x(target);
        return;
    }

    if (pos_.x() == target) {
        move_remaining_ms_ = 0;
        return;
    }

    move_from_ = pos_.x();
    move_to_ = target;
    move_remaining_ms_ = move_ms_;

    if (move_remaining_ms_ <= 0) {
        pos_.set_x(target);
    }
}

void MapShip::set_enemy_visible(bool visible) {
    if (!loaded_ || !enemy_kind_) {
        return;
    }

    visible_ = visible;
}
}  // namespace ms
