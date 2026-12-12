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
#include "MapMists.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "Mist.h"

namespace ms {
void MapMists::draw(Layer::Id layer,
                    double viewx,
                    double viewy,
                    float alpha) const {
    mists_.draw(layer, viewx, viewy, alpha);
}

void MapMists::update(const Physics &physics) {
    for (; !spawns_.empty(); spawns_.pop()) {
        std::unique_ptr<MapObject> mist = std::move(spawns_.front());
        const int32_t oid = mist->get_oid();

        if (auto existing = mists_.get<MapObject>(oid)) {
            existing->get().makeactive();
            continue;
        }

        mists_.add(std::move(mist));
    }

    mists_.update(physics);

    // Overlapping clouds share a single texture layer: walk the clouds newest first and
    // let each one occlude the puff centres of every older cloud beneath it. The damage
    // areas still belong to their own mist objects; only the drawing is de-duplicated.
    std::vector<Mist *> visible;
    for (auto &entry : mists_) {
        auto *mist = dynamic_cast<Mist *>(entry.second.get());
        if (mist != nullptr && mist->is_active() && mist->has_visual()) {
            visible.push_back(mist);
        }
    }
    std::sort(visible.begin(), visible.end(),
              [](Mist *a, Mist *b) { return a->get_oid() > b->get_oid(); });

    for (auto *mist : visible) {
        mist->clear_occluders();
    }
    for (size_t i = 0; i < visible.size(); i++) {
        for (size_t j = 0; j < i; j++) {
            if (visible[i]->get_visual_bounds().overlaps(
                    visible[j]->get_visual_bounds())) {
                visible[i]->add_occluder(visible[j]->get_cloud_shape());
            }
        }
    }
}

void MapMists::spawn(std::unique_ptr<MapObject> mist) {
    spawns_.emplace(std::move(mist));
}

void MapMists::remove(int32_t oid) {
    if (auto mist = mists_.get<Mist>(oid)) {
        mist->get().destroy();
    } else {
        mists_.remove(oid);
    }
}

void MapMists::clear() {
    mists_.clear();

    std::queue<std::unique_ptr<MapObject>> empty;
    spawns_.swap(empty);
}

MapObjects *MapMists::get_mists() {
    return &mists_;
}
}  // namespace ms
