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
#include "MapWildPets.h"

#include <memory>

#include "../../Net/Packets/WildPetPackets.h"
#include "WildPet.h"

namespace ms {
void MapWildPets::draw(Layer::Id layer,
                       double viewx,
                       double viewy,
                       float alpha) const {
    pets_.draw(layer, viewx, viewy, alpha);
}

void MapWildPets::update(const Physics &physics,
                         const Rectangle<int16_t> &player_body) {
    flush_spawns(physics);

    pets_.update(physics);

    for (auto &entry : pets_) {
        auto *pet = static_cast<WildPet *>(entry.second.get());
        if (!pet || pet->is_disappearing()) {
            continue;
        }
        if (pet->get_touch_bounds().overlaps(player_body)) {
            pet->begin_disappear();
            WildPetTouchPacket(pet->get_oid(), pet->get_position()).dispatch();
        }
    }
}

void MapWildPets::flush_spawns(const Physics &physics) {
    for (; !spawns_.empty(); spawns_.pop()) {
        const Spawn &spawn = spawns_.front();

        if (auto existing = pets_.get<WildPet>(spawn.oid)) {
            if (!existing->get().is_disappearing()) {
                existing->get().makeactive();
                existing->get().set_position(spawn.position);
                continue;
            }
            pets_.remove(spawn.oid);
        }

        pets_.add(std::make_unique<WildPet>(physics,
                                            spawn.oid,
                                            spawn.item_id,
                                            spawn.position,
                                            spawn.fhid));
    }
}

void MapWildPets::collect_textures(std::vector<const Texture *> &textures) const {
    pets_.collect_textures(textures);
}

void MapWildPets::spawn(int32_t oid,
                        int32_t item_id,
                        Point<int16_t> position,
                        uint16_t fhid) {
    spawns_.push({ oid, item_id, position, fhid });
}

void MapWildPets::remove(int32_t oid) {
    if (auto existing = pets_.get<WildPet>(oid)) {
        if (existing->get().is_disappearing()) {
            // The server's remove acknowledges our catch; let the poof and fade finish first.
            return;
        }
    }
    pets_.remove(oid);
}

void MapWildPets::clear() {
    pets_.clear();
    spawns_ = {};
}
}  // namespace ms
