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

#include <chrono>
#include <optional>

#include "../Template/Interpolated.h"
#include "../Template/Rectangle.h"
#include "MapObject.h"

namespace ms {
class Drop : public MapObject {
public:
    // A pet cannot keep chasing a drop the bag has no room for. The flag clears once the
    // inventory changes, so the pet retries after space is made.
    bool pet_ignored() const { return pet_ignored_; }
    void set_pet_ignored(bool ignored) { pet_ignored_ = ignored; }

    int8_t update(const Physics &physics) override;

    // target is the fixed point a pet pickup flies to when no live physics object is available.
    void expire(int8_t, const PhysicsObject *, std::optional<Point<int16_t>> target = std::nullopt);

    virtual Rectangle<int32_t> bounds() const;

    // Stable server destination for pickup requests, independent of the icon's flight or idle bob.
    Point<int16_t> get_pickup_position() const;

    // The looter's zero-width segment from its physical origin upward must touch the icon box.
    bool within_pickup_range(Point<int16_t> origin, int32_t height) const;

    // Shared world-space geometry for collision and its Debug outline; height must be positive.
    static Rectangle<int32_t> pickup_line(Point<int16_t> origin, int32_t height);

    // Whether the item has already been claimed and is flying to whoever claimed it. It is still
    // drawn and still active while that happens, so without this a pile keeps handing out the same
    // item until the flight has faded.
    bool claimed() const;

    // Whether the item is down on the ground rather than still in the air. A toss out of a mob or out
    // of the character is a flight to the spot the server measured the drop at, and until it arrives
    // there is nothing lying at that spot to pick up.
    bool landed() const;

    // The item type this drop belongs to for the shared rejection cooldown; mesos are one type (0).
    virtual int32_t itemid() const;

    // The meso amount carried by a meso drop; 0 for an item drop.
    virtual int32_t meso_amount() const;

    // World-space rectangle a 金钱炸弹 explosion covers when this drop is detonated: the drop's
    // own icon texture expanded by 50 px on every side. Empty for non-meso drops.
    virtual Rectangle<int16_t> explosion_bounds() const {
        return {};
    }

    // Mark a meso as taken by 金钱炸弹 before the server's removal packet arrives, so it can no
    // longer be picked up or selected by a second cast. It stays drawn until it is removed.
    void mark_exploding() {
        exploding_ = true;
    }

    bool exploding() const {
        return exploding_;
    }

    // The character or party id that owns this drop, or 0 when it has no owner.
    int32_t owner() const;

    // Whether this meso came off a mob the player killed, so the meso-magnet buff may request its
    // pickup without a manual grab. Set once at spawn; mesos the player threw down never carry it.
    bool auto_collect() const;
    void set_auto_collect(bool autocollect);

    using PickupClock = std::chrono::steady_clock;
    using PickupTime = PickupClock::time_point;
    bool can_request_pickup(PickupTime now = PickupClock::now()) const;
    void note_pickup_request(PickupTime now = PickupClock::now());

    // Whether a pickup request is still waiting for its reply, consuming the wait so a second
    // rejection for the same request is ignored. The retry itself is served per item type by
    // MapDrops, not by this drop.
    bool consume_pickup_reply();

    // When this drop popped out of its source, so the magnet can refuse coins that were already
    // lying around when the buff was (re)applied.
    PickupTime spawned_at() const;

protected:
    Drop(int32_t oid,
         int32_t owner,
         Point<int16_t> start,
         Point<int16_t> dest,
         int8_t type,
         int8_t mode,
         bool playerdrop);

    // The box an icon covers on screen, laid out exactly the way the renderer lays it out. The
    // position a drop is stored at is only one point of that box, so measuring from it makes an
    // item look nearer on one side of the character than on the other.
    Rectangle<int32_t> icon_bounds(Point<int16_t> origin,
                                  Point<int16_t> dimensions) const;

    // What to draw an icon from so that it sits centred over the drop's own position. Icons hang off
    // their origin, which puts the sprite to one side of the point it is stored at: an item coming
    // out of the character appeared to leave from beside them rather than from them. Only the width
    // is squared up, because the height an icon hangs at is what makes it rest on the ground.
    static Point<int16_t> icon_shift(Point<int16_t> origin,
                                     Point<int16_t> dimensions);

    // Whether the icon tumbles while it flies to the ground. Mesos stay upright even when the
    // character throws them; ordinary item icons keep spinning.
    virtual bool spins() const;

    Linear<float> opacity_;
    Linear<float> angle_;

private:
    enum State { DROPPED, FLOATING, PICKED_UP };

    // State dies with this drop. Generic inventory messages never update it.
    PickupTime pickup_retry_at_{};
    bool awaiting_pickup_reply_ = false;
    const PickupTime spawned_at_ = PickupClock::now();

    int32_t owner_;
    int8_t pickup_type_;
    bool player_drop_;
    bool auto_collect_ = false;

    const PhysicsObject *looter_;
    Point<int16_t> looter_point_{};
    bool has_looter_point_ = false;
    bool pet_ignored_ = false;
    bool exploding_ = false;
    State state_;

    Point<int16_t> dest_;
    Point<int16_t> launch_;
    // The height the current flight peaks at, how many seconds it takes to get there, and how high
    // above the ground it was thrown. The height picks the gravity the rest of the flight is
    // computed with, so the toss out of a mob and the hop to whoever picks it up are separate
    // routes.
    double apex_;
    double rise_seconds_;
    double rise_;
    double base_y_;
    double moved_;
    // Seconds of the current flight that have gone by, and how long the whole flight takes.
    double fallen_;
    double air_seconds_;
};
}  // namespace ms