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
#include "MapTilesObjs.h"

namespace ms {
TilesObjs::TilesObjs(const img::node &src) {
    auto tileset = src["info"]["tS"] + ".img";

    for (const auto &tilenode : src["tile"]) {
        Tile tile { tilenode, tileset };
        int8_t z = tile.getz();
        tiles_.emplace(z, std::move(tile));
    }

    for (const auto &objnode : src["obj"]) {
        Obj obj { objnode };
        int8_t z = obj.getz();
        objs_.emplace(z, std::move(obj));
    }
}

TilesObjs::TilesObjs() = default;

void TilesObjs::update() {
    for (auto &iter : objs_) {
        iter.second.update();
    }
}

void TilesObjs::collect_textures(std::vector<const Texture *> &textures) const {
    for (const auto &item : tiles_) {
        item.second.collect_textures(textures);
    }

    for (const auto &item : objs_) {
        item.second.collect_textures(textures);
    }
}

int16_t TilesObjs::trap_damage_at(const Rectangle<int16_t> &body) const {
    for (const auto &iter : objs_) {
        if (int16_t damage = iter.second.trap_damage_at(body)) {
            return damage;
        }
    }
    return 0;
}

void TilesObjs::draw(Point<int16_t> viewpos, float alpha) const {
    for (const auto &iter : objs_) {
        iter.second.draw(viewpos, alpha);
    }

    for (const auto &iter : tiles_) {
        iter.second.draw(viewpos);
    }
}

MapTilesObjs::MapTilesObjs(const img::node &src) {
    for (auto iter : layers_) {
        iter.second = src[iter.first];
    }
}

MapTilesObjs::MapTilesObjs() = default;

void MapTilesObjs::draw(Layer::Id layer,
                        Point<int16_t> viewpos,
                        float alpha) const {
    layers_[layer].draw(viewpos, alpha);
}

void MapTilesObjs::update() {
    for (auto iter : layers_) {
        iter.second.update();
    }
}

void MapTilesObjs::collect_textures(std::vector<const Texture *> &textures) const {
    for (auto stance : layers_) {
        stance.second.collect_textures(textures);
    }
}

int16_t MapTilesObjs::trap_damage_at(const Rectangle<int16_t> &body) const {
    for (auto iter : layers_) {
        if (int16_t damage = iter.second.trap_damage_at(body)) {
            return damage;
        }
    }
    return 0;
}

#ifdef MS_DEBUG_HITBOXES
void TilesObjs::draw_debug_trap_hitboxes(Point<int16_t> viewpos) const {
    for (const auto &iter : objs_) {
        iter.second.draw_debug_trap_hitbox(viewpos);
    }
}

void MapTilesObjs::draw_debug_trap_hitboxes(Point<int16_t> viewpos) const {
    for (auto iter : layers_) {
        iter.second.draw_debug_trap_hitboxes(viewpos);
    }
}
#endif
}  // namespace ms