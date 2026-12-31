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
#include "Drop.h"

#include <algorithm>
#include <cmath>

#include "../../../Constants.h"

namespace ms {
namespace {
// The rise is half of that route's level-ground flight, and the same acceleration governs both
// halves of the flight so the arc is one curve. The toss and the pickup hop have separate clocks.
constexpr double SPAWN_RISE_SECONDS = Constants::DROP_RISE_SECONDS;
constexpr double PICKUP_RISE_SECONDS = Constants::PICKUP_FLIGHT_SECONDS / 2.0;

// The acceleration that carries a peak of this height through the rise in rise_seconds. Picking it
// from the height and the duration is what keeps a flight over level ground at the chosen duration
// however high the peak is set, so raising the arc does not slow the drop down with it.
constexpr double arc_accel(double rise, double rise_seconds) {
    return 2.0 * rise / (rise_seconds * rise_seconds);
}

// One ballistic route: how high it peaks, and the gravity that carries it there and back down.
struct Arc {
    double rise;
    double accel;
    // Where the fall reaches DROP_MAX_FALL_SPEED, and how far it has fallen by then.
    double cap_seconds;
    double cap_dist;

    constexpr Arc(double r, double rise_seconds) :
        rise(r),
        accel(arc_accel(r, rise_seconds)),
        cap_seconds(Constants::DROP_MAX_FALL_SPEED / arc_accel(r, rise_seconds)),
        cap_dist(Constants::DROP_MAX_FALL_SPEED * Constants::DROP_MAX_FALL_SPEED
                 / (2.0 * arc_accel(r, rise_seconds))) {}

    // Seconds spent falling from the peak through the height of the destination below it.
    double seconds(double distance) const {
        if (distance <= cap_dist) {
            return std::sqrt(2.0 * distance / accel);
        }

        return cap_seconds + (distance - cap_dist) / Constants::DROP_MAX_FALL_SPEED;
    }

    // Height below the peak after seconds of the fall.
    double offset(double seconds) const {
        if (seconds <= cap_seconds) {
            return 0.5 * accel * seconds * seconds;
        }

        return cap_dist + Constants::DROP_MAX_FALL_SPEED * (seconds - cap_seconds);
    }
};

// How far above the ground an item is carried when it comes out of a mob or out of the character's
// bag. Kept away from the destination so an item that ends up on a platform below still gets the
// same toss up out of the mob, rather than having its arc flattened into a fall by the height it
// has left to drop.
constexpr Arc SPAWN(Constants::DROP_TOSS_RISE, SPAWN_RISE_SECONDS);

// The hop an item gets when someone picks it up.
constexpr Arc PICKUP(Constants::PICKUP_RISE, PICKUP_RISE_SECONDS);

}  // namespace

bool Drop::spins() const {
    return true;
}

Drop::Drop(int32_t id,
           int32_t own,
           Point<int16_t> start,
           Point<int16_t> dst,
           int8_t type,
           int8_t mode,
           bool pldrp) :
    MapObject(id) {
    owner_ = own;
    set_position(start.x(), start.y() - 4);
    dest_ = dst;
    pickup_type_ = type;
    player_drop_ = pldrp;

    angle_.set(0.0f);
    opacity_.set(1.0f);
    moved_ = 0.0f;
    looter_ = nullptr;
    rise_ = PICKUP.rise;

    switch (mode) {
        case 0:
        case 1: {
            state_ = Drop::State::DROPPED;
            base_y_ = static_cast<double>(dest_.y() - 4);
            // The walk to the destination is animated directly rather than handed to the terrain,
            // because a launch speed picked from the drop's height above the ground overshot the
            // spot the server measured the pickup from and the item got snapped back the moment it
            // touched down.
            launch_ = Point<int16_t>(start.x(), start.y() - 4);
            fallen_ = 0.0;

            // The peak sits one spawn rise above whichever end of the flight is higher, so an item
            // the server put on a step above the corpse is thrown onto it instead of running out of
            // flight at the corpse's own height and jumping the last step. Over level ground and
            // downhill this is the launch point minus the rise.
            const double landing = dest_.y() - 4;

            rise_ = SPAWN.rise;
            apex_ = std::min(static_cast<double>(launch_.y()), landing) - SPAWN.rise;
            rise_seconds_ = std::sqrt(2.0 * (launch_.y() - apex_) / SPAWN.accel);
            air_seconds_ = rise_seconds_ + SPAWN.seconds(landing - apex_);

            phobj_.type = PhysicsObject::Type::FIXATED;
            break;
        }
        case 2:
            state_ = Drop::State::FLOATING;
            base_y_ = phobj_.crnt_y();
            phobj_.type = PhysicsObject::Type::FIXATED;
            break;
        case 3:
            state_ = Drop::State::PICKED_UP;
            // The drop is fixated by now, so this is not physics: it is the height the item is
            // lifted as it leaves for the hand, walked at a steady pace and never accelerated.
            phobj_.vspeed = -Constants::PICKUP_LIFT_SPEED;
            break;
    }
}

int8_t Drop::update(const Physics &physics) {
    if (phobj_.type == PhysicsObject::Type::FIXATED) {
        // Scripted drops keep the server's coordinates. update_fh() can clamp an object with
        // no foothold to the empty foothold's x=0, even when it is FIXATED; a floating drop
        // never restores x afterwards. Look up only its draw layer, without terrain movement.
        if (!phobj_.fhid) {
            const uint16_t fhid =
                physics.get_fht().get_fhid_below(phobj_.get_x(), phobj_.get_y());

            if (fhid) {
                phobj_.fhid = fhid;
                phobj_.fhlayer = physics.get_fht().get_foothold(fhid).layer();
            }
        }

        phobj_.normalize();
    } else {
        physics.move_object(phobj_);
    }

    if (state_ == Drop::State::DROPPED) {
        fallen_ += Constants::TICK_SECONDS;

        double progress = fallen_ / air_seconds_;

        if (progress >= 1.0) {
            phobj_.hspeed = 0.0;
            state_ = Drop::State::FLOATING;
            angle_.set(0.0f);
            set_position(dest_.x(), dest_.y() - 4);

            // Layered with what it landed on rather than with where it was thrown from. The
            // foothold is pinned for the whole flight, so an item that came off something up on a
            // bridge and landed on the ground would keep the bridge's layer and be drawn over the
            // scenery the ground is behind.
            const uint16_t landed =
                physics.get_fht().get_fhid_below(dest_.x(), dest_.y() - 4);

            if (landed) {
                phobj_.fhid = landed;
                phobj_.fhlayer = physics.get_fht().get_foothold(landed).layer();
            }
        } else {
            phobj_.x = launch_.x() + (dest_.x() - launch_.x()) * progress;

            const Arc arc(rise_, SPAWN_RISE_SECONDS);

            if (fallen_ <= rise_seconds_) {
                // The rise is the fall run backwards from the peak, so both halves are one curve.
                const double since = fallen_ - rise_seconds_;

                phobj_.y = apex_ + 0.5 * arc.accel * since * since;
            } else {
                phobj_.y = apex_ + arc.offset(fallen_ - rise_seconds_);
            }

            // How fast the icon spins on its way down. Mesos are drawn upright throughout.
            if (spins()) {
                angle_ += Constants::DROP_SPIN_DEGREES_PER_SECOND * Constants::TICK_SECONDS;
            }
        }
    }

    if (state_ == Drop::State::FLOATING) {
        // Same story for the idle bob: the wave is walked at a fixed rate rather than the clock.
        phobj_.y = base_y_ + 5.0f + (cos(moved_) - 1.0f) * 2.5f;
        moved_ = (moved_ < 360.0f)
                     ? moved_ + Constants::DROP_BOB_DEGREES_PER_SECOND * Constants::TICK_SECONDS
                     : 0.0f;
    }

    if (state_ == Drop::State::PICKED_UP) {
        // The fade is spread over exactly the flight, so the item reaches the hand at the moment it
        // disappears. With nothing to fly to (someone else's loot, or a plain despawn) it fades out
        // where it lies, over the length of the pickup hop across level ground. Either way it is
        // one unit of opacity for the whole flight, so what this update takes is its share of a
        // second. The slower toss must not hold a vanished drop on screen.
        const bool has_looter = looter_ != nullptr || has_looter_point_;
        const double flight = has_looter ? air_seconds_ : Constants::PICKUP_FLIGHT_SECONDS;
        const float step = static_cast<float>(Constants::TICK_SECONDS / flight);

        if (has_looter) {
            fallen_ += Constants::TICK_SECONDS;

            const double progress = fallen_ / air_seconds_;

            // Aimed at where the hand is now rather than where it was when the item left the ground,
            // so walking off with a flight already under way still ends at the character. A pet
            // pickup has no live physics object to track, so it flies to the pet's position at claim.
            const double handx = looter_ ? looter_->x.get()
                                         : static_cast<double>(looter_point_.x());

            phobj_.x = launch_.x() + (handx - launch_.x()) * progress;

            const Arc arc(rise_, PICKUP_RISE_SECONDS);

            if (fallen_ <= rise_seconds_) {
                const double since = fallen_ - rise_seconds_;

                phobj_.y = apex_ + 0.5 * arc.accel * since * since;
            } else {
                phobj_.y = apex_ + arc.offset(fallen_ - rise_seconds_);
            }
        }

        opacity_ -= step;

        if (opacity_.last() <= step) {
            opacity_.set(1.0f);

            MapObject::deactivate();
            return -1;
        }
    }

    return phobj_.fhlayer;
}

void Drop::expire(int8_t type, const PhysicsObject *lt,
                  std::optional<Point<int16_t>> target) {
    switch (type) {
        case 0: state_ = Drop::State::PICKED_UP; break;
        case 1: deactivate(); break;
        case 2:
        case 5:  // Pet pickup flies to the pet too when its position is known.
            angle_.set(0.0f);
            state_ = Drop::State::PICKED_UP;
            looter_ = lt;
            has_looter_point_ = !lt && target.has_value();
            if (has_looter_point_) {
                looter_point_ = *target;
            }

            // The toss it got coming out of the mob, aimed at the hand instead of at the ground and
            // peaked a little lower, because being collected reads as handed over rather than as
            // thrown again. Gravity is kept out of it, otherwise it decides how long the hop takes
            // and the flight ends well before the fade does.
            launch_ = phobj_.get_position();
            fallen_ = 0.0;

            {
                const double landing = lt ? lt->y.get()
                    : (has_looter_point_ ? static_cast<double>(looter_point_.y())
                                         : static_cast<double>(launch_.y()));

                rise_ = PICKUP.rise;
                apex_ = std::min(static_cast<double>(launch_.y()), landing) - PICKUP.rise;
                rise_seconds_ = std::sqrt(2.0 * (launch_.y() - apex_) / PICKUP.accel);
                air_seconds_ = rise_seconds_ + PICKUP.seconds(landing - apex_);
            }

            phobj_.hspeed = 0.0;
            phobj_.vspeed = 0.0;
            phobj_.type = PhysicsObject::Type::FIXATED;
            break;
    }
}

Rectangle<int32_t> Drop::bounds() const {
    const auto position = get_position();
    const int32_t x = position.x();
    const int32_t y = position.y();
    return { x, x + 32, y, y + 32 };
}

Point<int16_t> Drop::get_pickup_position() const {
    return dest_;
}

bool Drop::within_pickup_range(Point<int16_t> origin, int32_t height) const {
    if (height <= 0) {
        return false;
    }
    const auto box = bounds();
    if (box.left() >= box.right() || box.top() >= box.bottom()) {
        return false;
    }
    // Overlap includes endpoints so touching a drop's icon edge is enough for either type.
    return pickup_line(origin, height).overlaps(box);
}

Rectangle<int32_t> Drop::pickup_line(Point<int16_t> origin, int32_t height) {
    // Widen before subtracting the height. Zero horizontal extent is intentional.
    const int32_t x = origin.x();
    const int32_t y = origin.y();
    return { x, x, y - height, y };
}

bool Drop::claimed() const {
    return state_ == Drop::State::PICKED_UP;
}

bool Drop::landed() const {
    return state_ == Drop::State::FLOATING && !exploding_;
}

int32_t Drop::itemid() const {
    return 0;
}

int32_t Drop::meso_amount() const {
    return 0;
}

int32_t Drop::owner() const {
    return owner_;
}

bool Drop::auto_collect() const {
    return auto_collect_;
}

void Drop::set_auto_collect(bool autocollect) {
    auto_collect_ = autocollect;
}

bool Drop::can_request_pickup(PickupTime now) const {
    // Magnet mesos ask while the toss out of the corpse is still in the air: the server measures
    // pickups at the stable destination, so the reply redirects the coin straight to the hand
    // instead of letting it land and hop a second time.
    return is_active() && (landed() || auto_collect_) && !claimed()
           && now >= pickup_retry_at_;
}

void Drop::note_pickup_request(PickupTime now) {
    // Old servers have no OID-bearing rejection. Bound their retry rate too, without blocking
    // another drop or turning every successful pickup into a five-second wait.
    pickup_retry_at_ = now + std::chrono::milliseconds(500);
    awaiting_pickup_reply_ = true;
}

bool Drop::consume_pickup_reply() {
    if (!awaiting_pickup_reply_ || !is_active() || claimed()) {
        return false;
    }
    awaiting_pickup_reply_ = false;
    return true;
}

Drop::PickupTime Drop::spawned_at() const {
    return spawned_at_;
}

Point<int16_t> Drop::icon_shift(Point<int16_t> origin,
                                Point<int16_t> dimensions) {
    return Point<int16_t>(dimensions.x() / 2 - origin.x(), 0);
}

Rectangle<int32_t> Drop::icon_bounds(Point<int16_t> origin,
                                    Point<int16_t> dimensions) const {
    // As in the icon draw, the horizontal origin cancels out after the centering shift.
    // Calculate edges in wide world coordinates before applying any camera offset.
    const auto position = get_position();
    const int32_t left = static_cast<int32_t>(position.x()) - dimensions.x() / 2;
    const int32_t top = static_cast<int32_t>(position.y()) - origin.y();
    return { left, left + dimensions.x(), top, top + dimensions.y() };
}
}  // namespace ms