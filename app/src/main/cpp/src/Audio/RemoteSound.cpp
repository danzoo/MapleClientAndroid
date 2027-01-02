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
#include "RemoteSound.h"

#include <cmath>

#include "../Gameplay/Stage.h"

namespace ms {
float RemoteSound::volume_at(Point<int16_t> origin) {
    const Point<int16_t> listener = Stage::get().get_player().get_position();
    const double dx = static_cast<double>(origin.x()) - listener.x();
    const double dy = static_cast<double>(origin.y()) - listener.y();
    const double distance = std::sqrt(dx * dx + dy * dy);

    if (distance >= AUDIBLE_RANGE) {
        return 0.0f;
    }

    return static_cast<float>(1.0 - distance / AUDIBLE_RANGE);
}

bool RemoteSound::play(Sound::Name sound, Point<int16_t> origin) {
    const float volume = volume_at(origin);

    if (volume <= 0.0f) {
        return false;
    }

    Sound(sound).play(volume);
    return true;
}
}  // namespace ms
