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

#include <optional>

#include "../../Template/Point.h"
#include "../PacketHandler.h"

namespace ms {
// Handler for a packet which contains all character information on first login
// or warps the player to a different map
class SetFieldHandler : public PacketHandler {
public:
    void handle(InPacket &recv) const override;

private:
    void transition(int32_t mapid,
                    uint8_t portalid,
                    std::optional<Point<int16_t>> spawnpos = std::nullopt) const;
    void change_map(InPacket &recv, int32_t map_id) const;
    void set_field(InPacket &recv) const;
};

// One chunk of the character inventory deferred out of SET_FIELD (CHAR_INFO_PART).
// Carries how many chunks still follow; 0 means the character is complete.
class CharInfoPartHandler : public PacketHandler {
public:
    void handle(InPacket &recv) const override;
};
}  // namespace ms