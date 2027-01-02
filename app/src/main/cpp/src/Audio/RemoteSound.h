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

#include "../Template/Point.h"
#include "Audio.h"

namespace ms {
// Distance attenuation for sounds emitted away from the local player (other players'
// attacks, casts and level-ups, and mob drops). The sample is heard at full volume at its
// source and fades linearly to silence at AUDIBLE_RANGE, so anything farther is not started
// at all. The local player's own origin sits on the listener, so its own sounds always play
// at full volume.
class RemoteSound {
public:
    // Audible radius for remote sounds, matching the server's ranged broadcast distance.
    static constexpr double AUDIBLE_RANGE = 850.0;

    // Volume in [0, 1] for a sample emitted at `origin`; 0 means out of earshot and the caller
    // must not start the sample.
    static float volume_at(Point<int16_t> origin);

    // Play a one-shot sample at `origin` scaled by its distance from the local player. Returns
    // false when the source is out of earshot and nothing was started.
    static bool play(Sound::Name sound, Point<int16_t> origin);
};
}  // namespace ms
