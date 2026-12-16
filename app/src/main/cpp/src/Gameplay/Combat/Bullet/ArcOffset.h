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

#include "../../../Template/Interpolated.h"

namespace ms {
// Draw-only bow shared by the arc star and the piercing star (Avenger): the logical flight
// stays on its straight chord while the sprite is drawn off it. `bow` is the height in pixels
// at mid-flight (positive lifts on screen, negative drops); 0 disables the bow. `level_off`
// marks a throw that never lands on anything, so the bow eases up to its apex and holds
// instead of returning to the chord.
class ArcOffset {
public:
    ArcOffset(float bow, bool level_off = false);

    bool has_bow() const { return bow_ != 0.0f; }

    // Advance the bow by one chord step. `distance` is the remaining chord before the step.
    // Returns the vertical dy to subtract from the chord's dy when tilting the sprite along
    // the curve.
    double advance(double distance, double step);

    // Settle (or hold) the bow on the frame the shot reaches its target.
    void settle_on_arrival();

    double offset_at(float alpha) const;

private:
    // Height of the drawn bow `amplitude` pixels tall a fraction `along` (0 at the muzzle, 1
    // at the end) into the flight.
    double bow_at(double amplitude, double along) const;

    // d(bow_at)/d(along), used to pitch the sprite along the curve.
    double bow_slope_at(double amplitude, double along) const;

    float bow_ = 0.0f;
    bool level_off_ = false;
    double flown_ = 0.0;
    Linear<double> offset_ {};
};
}  // namespace ms