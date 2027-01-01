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

#include <functional>
#include <optional>
#include <vector>

#include "../../Template/Point.h"
#include "../../Template/Range.h"

namespace ms {
class Seat {
public:
    Seat(const img::node &source);

    bool inrange(Point<int16_t> position) const;

    Point<int16_t> getpos() const;

private:
    Point<int16_t> pos_;
};

class Ladder {
public:
    Ladder(const img::node &source, const img::node &footholds);

    bool is_ladder() const;

    bool inrange(Point<int16_t> position, bool upwards, bool onground) const;

    bool felloff(int16_t y, bool downwards) const;

    int16_t get_x() const;

    int16_t get_top() const;

    // The platform which receives a climber at the top end of this rope, or NO_TOP_MOUNT when the
    // top end hangs in the air.
    int16_t get_top_mount() const;

    static constexpr int16_t NO_TOP_MOUNT = 0x7FFF;

private:
    int16_t x_;
    int16_t y1_;
    int16_t y2_;
    int16_t top_mount_ = NO_TOP_MOUNT;
    bool ladder_;
};

class MapInfo {
public:
    MapInfo(const img::node &src, Range<int16_t> walls, Range<int16_t> borders);

    MapInfo();

    // Whether the map is entirely submerged (info/swim).
    bool is_underwater() const;

    // info/fieldLimit bit 0x20000 (the server's FieldLimit.CANNOTJUMPDOWN): the original
    // client refuses Down+Jump on every platform of this field, whatever lies beneath.
    bool cannot_jump_down() const;

    // The top of the map's swimArea, or nothing when the map has no water surface. Those
    // rectangles are what the client's own `swimArea` lookup reads; the smallest y1 is the
    // waterline a FLOATING body is pulled back to.
    std::optional<int16_t> get_water_surface_y() const;

    std::string get_bgm() const;

    Range<int16_t> get_walls() const;

    Range<int16_t> get_borders() const;

    // Find a seat the player's position
    std::optional<std::reference_wrapper<const Seat>> findseat(
        Point<int16_t> position) const;
    // Find a ladder at the player's position
    // !upwards - implies downwards
    // onground - whether the character is standing on terrain rather than flying past
    std::optional<std::reference_wrapper<const Ladder>> findladder(
        Point<int16_t> position,
        bool upwards,
        bool onground) const;

private:
    int32_t field_limit_;
    bool cloud_;
    std::string bgm_;
    std::string map_desc_;
    std::string map_name_;
    std::string street_name_;
    std::string map_mark_;
    bool swim_;
    std::optional<int16_t> water_surface_y_;
    bool town_;
    bool hide_minimap_;
    Range<int16_t> map_walls_;
    Range<int16_t> map_borders_;
    std::vector<Seat> seats_;
    std::vector<Ladder> ladders_;
};
}  // namespace ms