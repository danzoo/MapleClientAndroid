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

#include "../../Template/Point.h"
#include "../../Template/Rectangle.h"
#include "../../Util/TimedBool.h"

#ifdef MS_DEBUG_HITBOXES
#include <optional>
#endif

namespace ms {
class Player;

// The mage Teleport move, kept separate from Combat the way Bullet is: it owns the local
// repeat interval, the landing-box search against the current map's terrain and, in a debug
// build, the frozen box drawn for the cast that last fired. Combat validates a cast before
// spending MP, then applies the movement.
class Teleport {
public:
    explicit Teleport(Player &player);

    // Poll the timers once per frame.
    void update();

    // Compute the landing point for a Teleport given the currently held direction keys and
    // the skill's distance. A cast with no direction held is refused silently: the facing
    // alone does not aim the Teleport. Every direction sweeps a landing box that starts a
    // deadzone (TELEPORT_MIN_GAP) away from the caster: left/right a horizontal box to the
    // destination column, up a box overhead, down a box below; the farthest platform inside
    // the box along the travel direction is the landing.
    // Returns false while the local repeat interval is running, with no direction held,
    // while airborne on land (a jump cannot teleport; refused silently), or when the box
    // holds no platform.
    bool destination(int32_t distance, Point<int16_t> &out);

    // Build the Teleport landing box for the currently held direction keys, reporting
    // whether the box is vertical (up/down held) and which way it travels. Returns false
    // only when no box applies at all.
    bool landing_box(int32_t distance, Rectangle<int16_t> &box, bool &vertical,
                     bool &up) const;

    // Move the player to a precomputed teleport destination, reattaching to the
    // terrain so the reported foothold and draw layer are correct immediately.
    void teleport_to(Point<int16_t> destination);

#ifdef MS_DEBUG_HITBOXES
    // Draw the landing box of the cast that last fired, for the short window after it.
    void draw_debug_box(double viewx, double viewy) const;
#endif

private:
    Player &player_;

    TimedBool interval_;

#ifdef MS_DEBUG_HITBOXES
    // The landing box frozen at the moment of the last successful teleport cast, so the
    // debug overlay draws exactly the region that was searched rather than a box that
    // floats with the (already-moved) character. Written from the const cast path, hence
    // mutable.
    mutable std::optional<Rectangle<int16_t>> debug_box_;
    mutable Point<int16_t> debug_origin_{0, 0};
    mutable bool debug_vertical_ = false;
    mutable TimedBool debug_box_timer_;
#endif
};
}  // namespace ms
