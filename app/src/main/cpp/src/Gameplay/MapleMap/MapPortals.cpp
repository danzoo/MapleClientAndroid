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
#include "MapPortals.h"

#include <imgwz/wz.hpp>

#include "../../Constants.h"
#include "../Physics/FootholdTree.h"
#include "StringHandling.h"

namespace ms {
MapPortals::MapPortals(const img::node &src,
                       int32_t mapid,
                       const FootholdTree *footholds) {
    for (const auto &sub : src) {
        int8_t portal_id =
            string_conversion::or_default<int8_t>(sub.name(), -1);

        if (portal_id < 0) {
            continue;
        }

        Portal::Type type = Portal::typebyid(sub["pt"]);
        std::string name = sub["pn"];
        std::string target_name = sub["tn"];
        int32_t target_id = sub["tm"];
        Point<int16_t> position = { sub["x"], sub["y"] };

        // A scripted portal keeps its destination in the server's script, so its tm is the
        // no-target sentinel; the warp packet still has to go out for the script to run.
        const std::string script = sub["script"].get_string();
        bool scripted = !script.empty();

        // The training ground entrance shows the glowing ring effect rather than the light pillar.
        const bool ring = script == "entertraining";
        const Animation *animation =
            ring ? &animations_[Portal::HIDDEN] : &animations_[type];
        bool intramap = target_id == mapid;

        int8_t ring_layer = 0;

        if (ring && footholds) {
            if (uint16_t fhid = footholds->get_fhid_below(position.x(), position.y())) {
                ring_layer = static_cast<int8_t>(footholds->get_foothold(fhid).layer());
            }
        }

        portals_by_id_.emplace(std::piecewise_construct,
                               std::forward_as_tuple(portal_id),
                               std::forward_as_tuple(animation,
                                                     type,
                                                     name,
                                                     intramap,
                                                     position,
                                                     target_id,
                                                     target_name,
                                                     scripted,
                                                     ring,
                                                     ring_layer));

        portal_ids_by_name_.emplace(name, portal_id);
    }

    cooldown_ = Constants::PORTAL_COOLDOWN_MS;
}

MapPortals::MapPortals() {
    cooldown_ = Constants::PORTAL_COOLDOWN_MS;
}

void MapPortals::update(Point<int16_t> playerpos) {
    animations_[Portal::REGULAR].update(Constants::TIMESTEP);
    animations_[Portal::SCRIPTED].update(Constants::TIMESTEP);
    animations_[Portal::HIDDEN].update(Constants::TIMESTEP);

    for (auto &iter : portals_by_id_) {
        Portal &portal = iter.second;
        switch (portal.get_type()) {
            case Portal::HIDDEN:
            case Portal::TOUCH: portal.update(playerpos); break;
        }
    }

    if (cooldown_ > 0) {
        cooldown_ -= Constants::TIMESTEP;
    }
}

void MapPortals::draw(Point<int16_t> viewpos, float inter) const {
    for (const auto &ptit : portals_by_id_) {
        if (!ptit.second.is_underlay()) {
            ptit.second.draw(viewpos, inter);
        }
    }
}

void MapPortals::draw_underlay(Layer::Id layer,
                               Point<int16_t> viewpos,
                               float inter) const {
    for (const auto &ptit : portals_by_id_) {
        const Portal &portal = ptit.second;

        if (portal.is_underlay()
            && portal.get_underlay_layer() == static_cast<int8_t>(layer)) {
            portal.draw(viewpos, inter);
        }
    }
}

void MapPortals::collect_textures(std::vector<const Texture *> &textures) const {
    for (const auto &portal : portals_by_id_) {
        const auto animation = animations_.find(portal.second.get_type());
        if (animation != animations_.end()) {
            animation->second.collect_textures(textures);
        }
    }
}

Point<int16_t> MapPortals::get_portal_by_id(uint8_t portal_id) const {
    auto iter = portals_by_id_.find(portal_id);

    if (iter != portals_by_id_.end()) {
        constexpr Point<int16_t> ABOVE(0, 30);

        return iter->second.get_position() - ABOVE;
    }
    return {};
}

Point<int16_t> MapPortals::get_portal_by_name(
    const std::string &portal_name) const {
    auto iter = portal_ids_by_name_.find(portal_name);

    if (iter != portal_ids_by_name_.end()) {
        return get_portal_by_id(iter->second);
    }
    return {};
}

Portal::WarpInfo MapPortals::find_warp_at(Point<int16_t> playerpos) {
    if (cooldown_ <= 0) {
        cooldown_ = Constants::PORTAL_COOLDOWN_MS;

        for (auto &iter : portals_by_id_) {
            const Portal &portal = iter.second;

            if (portal.bounds().contains(playerpos)) {
                return portal.getwarpinfo();
            }
        }
    }

    return {};
}

void MapPortals::init() {
    img::node src = img::wz::map["MapHelper.img"]["portal"]["game"];

    animations_[Portal::HIDDEN] = src["ph"]["default"]["portalContinue"];
    animations_[Portal::REGULAR] = src["pv"];
    animations_[Portal::SCRIPTED] = src["pv"];
}

std::unordered_map<Portal::Type, Animation> MapPortals::animations_;
}  // namespace ms