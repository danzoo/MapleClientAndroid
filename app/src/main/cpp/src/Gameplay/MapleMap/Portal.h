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
#include <map>
#include <utility>

#include "../Graphics/Animation.h"
#include "../Template/Rectangle.h"

namespace ms {
class Portal {
public:
    enum Type {
        SPAWN,
        INVISIBLE,
        REGULAR,
        TOUCH,
        TYPE4,
        TYPE5,
        WARP,
        SCRIPTED,
        SCRIPTED_INVISIBLE,
        SCRIPTED_TOUCH,
        HIDDEN,
        SCRIPTED_HIDDEN,
        SPRING1,
        SPRING2,
        TYPE14
    };

    static Type typebyid(int32_t id) { return static_cast<Type>(id); }

    struct WarpInfo {
        int32_t mapid;
        std::string toname;
        std::string name;
        bool intramap;
        bool valid;

        WarpInfo(int32_t m, bool i, std::string tn, std::string n, bool scripted = false) :
            mapid(m),
            toname(std::move(tn)),
            name(std::move(n)),
            intramap(i),
            valid(mapid < 999999999 || scripted) {}

        WarpInfo() : WarpInfo(999999999, false, {}, {}) {}
    };

    Portal(const Animation *animation,
           Type type,
           const std::string &name,
           bool intramap,
           Point<int16_t> position,
           int32_t tomap,
           std::string toname,
           bool scripted = false,
           bool underlay = false,
           int8_t underlay_layer = 0);

    Portal();

    void update(Point<int16_t> playerpos);

    void draw(Point<int16_t> viewpos, float alpha) const;

    bool is_underlay() const;

    int8_t get_underlay_layer() const;

    std::string get_name() const;

    Type get_type() const;

    Point<int16_t> get_position() const;

    Rectangle<int16_t> bounds() const;

    WarpInfo getwarpinfo() const;

private:
    const Animation *animation_;
    Type type_;
    std::string name_;
    Point<int16_t> position_;
    WarpInfo warp_info_;
    bool touched_;
    // Current ring opacity of a hidden portal, ramped between 0 and 1 by the proximity state.
    float fade_;
    // Drawn beneath the characters but above the map elements, on this layer.
    bool underlay_;
    int8_t underlay_layer_;
};
}  // namespace ms