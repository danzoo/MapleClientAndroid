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
#include "ArcBullet.h"

#include <utility>

#include "../../../Constants.h"

namespace ms {
ArcBullet::ArcBullet(const Sprite &sprite,
                     const Char &user,
                     int32_t bulletid,
                     Point<int16_t> origin,
                     bool toleft,
                     float arc_bow,
                     bool level_off) :
    StraightBullet(sprite, user, bulletid, origin, toleft),
    arc_(arc_bow, level_off) {}

std::unique_ptr<Bullet> ArcBullet::clone() const {
    return std::make_unique<ArcBullet>(*this);
}

double ArcBullet::draw_offset(float alpha) const {
    return arc_.offset_at(alpha);
}

void ArcBullet::draw_glow(const DrawArgument &args, float alpha) const {
    // Same pose as the solid sprite, scaled up and faded to a halo. Animation::draw composes this
    // with the run's own per-frame scale and the caller's alpha, so the glow tracks the star.
    const DrawArgument halo =
        args + DrawArgument(Constants::STAR_GLOW_SCALE,
                            Constants::STAR_GLOW_SCALE,
                            Constants::STAR_GLOW_OPACITY);
    animation_.draw(halo, alpha);
}

void ArcBullet::on_arrival() {
    arc_.settle_on_arrival();
}

void ArcBullet::on_chord_step(double distance,
                              double step,
                              double xdelta,
                              double ydelta) {
    if (!arc_.has_bow()) {
        return;
    }

    // Turn the sprite along the curve rather than the chord: rising over the first half,
    // level at the top, diving into the victim on the way down (or, for a throw with nothing
    // to hit, level from the apex to the end).
    const double bow_dy = arc_.advance(distance, step);
    tilt_along(xdelta, ydelta - bow_dy);
}
}  // namespace ms