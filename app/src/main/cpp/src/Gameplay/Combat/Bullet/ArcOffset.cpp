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
#include "ArcOffset.h"

#include <algorithm>
#include <cmath>

#include "../../../Constants.h"

namespace ms {
namespace {
constexpr double PI = 3.14159265358979323846;
}  // namespace

ArcOffset::ArcOffset(float bow, bool level_off) :
    bow_(bow),
    level_off_(level_off) {}

double ArcOffset::advance(double distance, double step) {
    flown_ += step;

    if (bow_ == 0.0f) {
        return 0.0;
    }

    // A bowed star flies the straight chord; the arc is only the offset draw() adds, so the
    // flight position, the arrival frame and the impact point are a flat shot's.
    //
    // How far along its whole flight the star is, 0 at the muzzle and 1 at the victim. Both
    // ends are live, so a victim walking into or away from the shot only stretches or
    // squeezes the arc instead of making it jump.
    const double rest = distance - step;
    const double total = flown_ + rest;
    const double along = total > 0.0 ? flown_ / total : 1.0;
    // A short throw gets only a share of the bow, so a point-blank star cannot loop.
    const double bow_scale =
        std::min(1.0, total / Constants::STAR_ARC_FULL_BOW_DISTANCE);
    const double amplitude = bow_ * bow_scale;

    // The bow lifts the sprite straight up the screen whichever way the shot travels, so a
    // star thrown left rises exactly like one thrown right instead of swapping ends.
    offset_ = -bow_at(amplitude, along);

    // The bow's rate is per fraction of the flight, so it is divided by the whole chord to
    // become slope per pixel and then scaled by the distance still to fly, which puts it in
    // the same units as the chord deltas.
    return bow_slope_at(amplitude, along) * (distance / total);
}

void ArcOffset::settle_on_arrival() {
    // An aimed star settles the bow as it comes in: the arc has already flattened to nothing
    // at this end, and the flash is drawn on the straight line, so the last frame leaves no
    // gap between the sprite and the spark. A throw with nothing to hit keeps the apex offset
    // it has been holding - there is no impact point to converge on.
    if (!level_off_) {
        offset_ = 0.0;
    }
}

double ArcOffset::offset_at(float alpha) const {
    // Sampling the bow at the same interpolation fraction as the position keeps the sprite on
    // the smooth path between two ticks.
    return offset_.normalized() ? offset_.get() : offset_.get(alpha);
}

double ArcOffset::bow_at(double amplitude, double along) const {
    if (!level_off_) {
        // A star that lands on a victim bows out of the chord and returns to it by the impact
        // point, so the sprite and the flash meet at the end of the flight.
        return amplitude * std::sin(PI * along);
    }

    // A star with nothing to hit climbs to its apex a fraction of the way into the flight and
    // then holds it. Half a sine period reaches the top with the slope already eased to zero,
    // so the level run joins the climb without a kink, and the launch still leaves at the same
    // angle as an aimed star's first quarter of the arc.
    const double apex = Constants::STAR_ARC_APEX_FRACTION;

    return along < apex
        ? amplitude * std::sin(PI * along / (2.0 * apex))
        : amplitude;
}

double ArcOffset::bow_slope_at(double amplitude, double along) const {
    if (!level_off_) {
        return amplitude * PI * std::cos(PI * along);
    }

    const double apex = Constants::STAR_ARC_APEX_FRACTION;
    if (along >= apex) {
        return 0.0;
    }

    return amplitude * (PI / (2.0 * apex)) * std::cos(PI * along / (2.0 * apex));
}
}  // namespace ms