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

#include <array>
#include <chrono>
#include <optional>
#include <queue>
#include <unordered_map>
#include <vector>

#include "../Graphics/Animation.h"
#include "../Spawn.h"
#include "../Template/Rectangle.h"
#include "MapObjects.h"

namespace ms {
class Drop;

class MapDrops {
public:
    MapDrops();

    // Initialize the meso icons.
    void init();

    // Draw all drops on a layer.
    void draw(Layer::Id layer, double viewx, double viewy, float alpha) const;

#ifdef MS_DEBUG_HITBOXES
    void draw_debug_pickup_boxes(double viewx, double viewy) const;
    static void draw_debug_pickup_line(Point<int16_t> origin, int32_t height,
                                       double viewx, double viewy, const Color &color);
#endif

    // Update all drops.
    void update(const Physics &physics);

    // Spawn a new drop.
    void spawn(DropSpawn &&spawn);

    // Remove a drop. target is the fixed point a pet pickup flies to when the server reports a
    // pet rather than a character.
    void remove(int32_t oid, int8_t mode, const PhysicsObject *looter,
                std::optional<Point<int16_t>> target = std::nullopt);

    // One meso 金钱炸弹 (4211006) may detonate: a landed meso owned by the caster (or their
    // party) whose resting point lies inside the skill's selection box.
    struct ExplodableMeso {
        int32_t oid = 0;
        int32_t amount = 0;
        Point<int16_t> position;
        Rectangle<int16_t> blast_range;
    };

    std::vector<ExplodableMeso> find_explodable_mesos(const Rectangle<int16_t> &box,
                                                      int32_t owner,
                                                      int32_t party_id) const;

    // Reserve a meso for a local cast so it cannot be picked up or selected again before the
    // server's removal packet arrives.
    void mark_exploding(int32_t oid);

    // REMOVE_ITEM_FROM_MAP mode 4 (exploded meso): the server reports the meso gone together
    // with the delay before its icon should disappear, matching the explosion animation.
    void remove_exploded(int32_t oid, int16_t delay_ms);

    // Remove all drops, including delayed spawns.
    void clear();

    // Only an explicit server rejection identifies which item type should wait. An inventory-full
    // rejection also stops pets from chasing that drop until the inventory changes.
    void note_pickup_failure(int32_t oid, int32_t retry_after_ms, bool inventory_full = false);

    // Let pets retry drops that were skipped because the bag was full.
    void clear_pet_ignored();

    // Find the first eligible drop in draw order; return its OID and stable server destination.
    using Loot = std::pair<int32_t, Point<int16_t>>;

    // The player's origin-upward segment uses the current assembled body height, with zero width.
    Loot find_loot_at(Point<int16_t> playerpos, int32_t height);

    // The next meso the meso-magnet buff may collect: one the player killed, popped out after the
    // buff was (re)applied, and inside the server's pickup authority box. Shares the
    // one-request-per-frame gate and the meso rejection cooldown with manual and pet pickup.
    Loot find_auto_meso(Point<int16_t> playerpos);

    // Marks the moment the buff became active; coins spawned before it are never magnet-collected.
    void note_magnet_start();

    // Filter pet equipment and ignored types before registering a request. INT32_MAX means mesos.
    struct PetOwnership {
        int32_t cid = 0;
        int32_t party_id = 0;
        bool pickup_others = false;
    };

    Loot find_pet_loot(Point<int16_t> petpos, int32_t height, bool can_meso, bool can_item,
                       const std::vector<int32_t> &excluded, const PetOwnership &owner);

    // A drop a Wing Boots pet should walk toward. Does not claim the frame pickup gate.
    Loot find_pet_target(Point<int16_t> petpos, int32_t range, bool can_meso, bool can_item,
                         const std::vector<int32_t> &excluded, const PetOwnership &owner);

private:
    using PickupClock = std::chrono::steady_clock;
    using PickupTime = PickupClock::time_point;

    // Manual and pet pickup share geometry, retry/type cooldowns, priority and the frame gate.
    Loot find_loot(Point<int16_t> looterpos, int32_t height, bool can_meso, bool can_item,
                   const std::vector<int32_t> &excluded, const PetOwnership *pet = nullptr);

    bool pet_eligible(const Drop &drop, const PetOwnership &owner, PickupTime now) const;

    // A server rejection holds back every drop of that item type (mesos are one type, key 0),
    // not just the one instance the request was sent for; other types stay pickable.
    bool type_pickup_ready(int32_t itemid, PickupTime now) const;

    std::unordered_map<int32_t, PickupTime> pickup_reject_at_;

    // Coins that appeared before this moment predate the current buff application.
    PickupTime magnet_since_{};

    MapObjects drops_;

    enum MesoIcon { BRONZE, GOLD, BUNDLE, BAG, NUM_ICONS };

    std::array<Animation, MesoIcon::NUM_ICONS> meso_icons_;
    bool loot_enabled_;

    // Counts down the window during which a further drop clatter is suppressed, so one mob's loot
    // burst - whose items can elapse a few ticks apart - sounds once instead of once per item.
    int16_t drop_sound_cooldown_;

    std::queue<DropSpawn> spawns_;

    // Exploded meso icons waiting for their removal delay to run out.
    struct PendingRemoval {
        int32_t oid = 0;
        int16_t remaining_ms = 0;
    };
    std::vector<PendingRemoval> delayed_removals_;
};
}  // namespace ms