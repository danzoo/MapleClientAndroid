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
#include "MapDrops.h"

#include <algorithm>
#include <cstdlib>
#include <limits>

#include <imgwz/node.hpp>
#include <imgwz/wz.hpp>

#include "../Audio/Audio.h"
#include "../Constants.h"
#include "../Data/ItemData.h"
#include "../Stage.h"
#include "Drop.h"
#include "ItemDrop.h"
#include "MesoDrop.h"
#include "OptionalCreator.h"

#ifdef MS_DEBUG_HITBOXES
#include "../../Graphics/GraphicsGL.h"
#endif

namespace ms {
MapDrops::MapDrops() : loot_enabled_(false), drop_sound_cooldown_(0) {}

void MapDrops::init() {
    img::node src = img::wz::item["Special"]["0900.img"];

    meso_icons_[MesoIcon::BRONZE] = src["09000000"]["iconRaw"];
    meso_icons_[MesoIcon::GOLD] = src["09000001"]["iconRaw"];
    meso_icons_[MesoIcon::BUNDLE] = src["09000002"]["iconRaw"];
    meso_icons_[MesoIcon::BAG] = src["09000003"]["iconRaw"];
}

void MapDrops::draw(Layer::Id layer,
                    double viewx,
                    double viewy,
                    float alpha) const {
    drops_.draw(layer, viewx, viewy, alpha);
}

#ifdef MS_DEBUG_HITBOXES
void MapDrops::draw_debug_pickup_boxes(double viewx, double viewy) const {
    const Color color(1.0f, 0.9f, 0.0f, 0.95f);

    for (const auto &entry : drops_) {
        auto drop = drops_.get<const Drop>(entry.first);
        if (!drop || !drop->get().is_active() || !drop->get().landed()
            || drop->get().claimed()) {
            continue;
        }

        // Show the collision geometry even while a pickup request or type cooldown is pending.
        const auto box = drop->get().bounds();
        if (box.left() >= box.right() || box.top() >= box.bottom()) {
            continue;
        }

        const Point<double> top_left(box.left() + viewx, box.top() + viewy);
        const Point<double> top_right(box.right() + viewx, box.top() + viewy);
        const Point<double> bottom_right(box.right() + viewx, box.bottom() + viewy);
        const Point<double> bottom_left(box.left() + viewx, box.bottom() + viewy);
        auto &graphics = GraphicsGL::get();
        graphics.draw_debug_line(top_left, top_right, color);
        graphics.draw_debug_line(top_right, bottom_right, color);
        graphics.draw_debug_line(bottom_right, bottom_left, color);
        graphics.draw_debug_line(bottom_left, top_left, color);
    }
}

void MapDrops::draw_debug_pickup_line(Point<int16_t> origin, int32_t height,
                                      double viewx, double viewy, const Color &color) {
    if (height <= 0) {
        return;
    }

    const auto line = Drop::pickup_line(origin, height);
    GraphicsGL::get().draw_debug_line(
        Point<double>(line.left() + viewx, line.top() + viewy),
        Point<double>(line.left() + viewx, line.bottom() + viewy), color);
}
#endif

void MapDrops::update(const Physics &physics) {
    // A mob's loot burst does not always land on one frame: each item is its own packet, and the
    // per-item server delay or the frame the packet arrives on can shift its countdown by an update
    // or two, so the items elapse across a few consecutive frames. Gating the clatter on a short
    // cooldown instead of "once per frame" collapses the whole burst into a single sound, while a
    // later, separate kill still clatters on its own. The cooldown is
    // Constants::DROP_SOUND_COOLDOWN_MS. Sound::play() adds a final wall-clock gate on the DROP
    // sample itself, so a play from outside this queue cannot stack another clatter on top.

    if (drop_sound_cooldown_ > 0) {
        drop_sound_cooldown_ -= Constants::TIMESTEP;
    }

    bool meso_exploded = false;
    for (auto it = delayed_removals_.begin(); it != delayed_removals_.end();) {
        it->remaining_ms = static_cast<int16_t>(
            std::max<int32_t>(0, static_cast<int32_t>(it->remaining_ms)
                                     - Constants::TIMESTEP));

        if (it->remaining_ms <= 0) {
            const int32_t oid = it->oid;
            if (auto drop = drops_.get<Drop>(oid)) {
                Stage::get().get_combat().spawn_meso_explosion_burst(
                    drop->get().get_pickup_position());
                meso_exploded = true;
            }
            remove(oid, 1, nullptr);
            drops_.remove(oid);
            it = delayed_removals_.erase(it);
        } else {
            ++it;
        }
    }
    if (meso_exploded) {
        Stage::get().get_combat().play_meso_explosion_sound();
    }

    for (size_t pending = spawns_.size(); pending > 0; --pending) {
        DropSpawn spawn = std::move(spawns_.front());

        spawns_.pop();

        if (!spawn.elapsed()) {
            // The mob it came out of is still dying. Put it back so that a drop with a shorter
            // wait, or none at all, isn't held up behind this one.
            spawns_.emplace(std::move(spawn));
            continue;
        }

        if (spawn.plays_sound() && drop_sound_cooldown_ <= 0) {
            const float sound_volume = Constants::sound_volume_at(
                spawn.get_position(),
                Stage::get().get_player().get_position(),
                Constants::DROP_SOUND_RANGE);
            if (sound_volume > 0.0f) {
                Sound(Sound::Name::DROP).play(sound_volume);
                drop_sound_cooldown_ = Constants::DROP_SOUND_COOLDOWN_MS;
            }
        }

        int32_t oid = spawn.get_oid();

        if (auto drop = drops_.get<MapObject>(oid)) {
            drop->get().makeactive();
        } else {
            int32_t itemid = spawn.get_itemid();
            bool meso = spawn.is_meso();

            if (meso) {
                MesoIcon mesotype = (itemid > 999)
                                        ? BAG
                                        : (itemid > 99)
                                              ? BUNDLE
                                              : (itemid > 49) ? GOLD : BRONZE;

                const Animation &icon = meso_icons_[mesotype];
                std::unique_ptr<MapObject> drop = spawn.instantiate(icon);
                static_cast<Drop *>(drop.get())->set_auto_collect(spawn.auto_collect());
                drops_.add(std::move(drop));
            } else if (const ItemData &itemdata = ItemData::get(itemid)) {
                const Texture &icon = itemdata.get_icon(true);
                drops_.add(spawn.instantiate(icon));
            }
        }
    }

    for (auto &mesoicon : meso_icons_) {
        mesoicon.update();
    }

    drops_.update(physics);

    loot_enabled_ = true;
}

void MapDrops::spawn(DropSpawn &&spawn) {
    spawns_.emplace(std::move(spawn));
}

void MapDrops::remove(int32_t oid, int8_t mode, const PhysicsObject *looter,
                      std::optional<Point<int16_t>> target) {
    // Another player can collect it while its local death animation still delays the spawn.
    // A final removal must cancel that queue entry too, or it later reappears as phantom loot.
    for (size_t pending = spawns_.size(); pending > 0; --pending) {
        DropSpawn spawn = std::move(spawns_.front());
        spawns_.pop();
        if (spawn.get_oid() != oid) {
            spawns_.emplace(std::move(spawn));
        }
    }
    if (auto drop = drops_.get<Drop>(oid)) {
        drop->get().expire(mode, looter, target);
    }
}

void MapDrops::clear() {
    drops_.clear();
    spawns_ = {};
    delayed_removals_.clear();
    loot_enabled_ = false;
    drop_sound_cooldown_ = 0;
    pickup_reject_at_.clear();
}

std::vector<MapDrops::ExplodableMeso> MapDrops::find_explodable_mesos(
    const Rectangle<int16_t> &box, int32_t owner, int32_t party_id) const {
    std::vector<ExplodableMeso> mesos;

    for (const auto &entry : drops_) {
        auto drop = drops_.get<const Drop>(entry.first);
        if (!drop) {
            continue;
        }

        // Only a meso lying on the ground can be detonated.
        const Drop &candidate = drop->get();
        if (!candidate.is_active() || !candidate.landed() || candidate.claimed()) {
            continue;
        }

        const int32_t amount = candidate.meso_amount();
        if (amount <= 0) {
            continue;
        }

        const int32_t drop_owner = candidate.owner();
        if (drop_owner != owner && !(party_id > 0 && drop_owner == party_id)) {
            continue;
        }

        // The skill's detonation box only needs to intersect the coin's pickup box (its icon
        // bounds), not contain the drop's anchor point.
        const Point<int16_t> position = candidate.get_pickup_position();
        const Rectangle<int32_t> pickup = candidate.bounds();
        if (pickup.right() < box.left() || pickup.left() > box.right()
            || pickup.bottom() < box.top() || pickup.top() > box.bottom()) {
            continue;
        }

        mesos.push_back({ entry.first, amount, position, candidate.explosion_bounds() });
    }

    return mesos;
}

void MapDrops::mark_exploding(int32_t oid) {
    if (auto drop = drops_.get<Drop>(oid)) {
        drop->get().mark_exploding();
    }
}

void MapDrops::remove_exploded(int32_t oid, int16_t delay_ms) {
    if (!drops_.get<Drop>(oid)) {
        return;
    }

    mark_exploding(oid);

    if (delay_ms <= 0) {
        if (auto drop = drops_.get<Drop>(oid)) {
            Stage::get().get_combat().spawn_meso_explosion_burst(
                drop->get().get_pickup_position());
            Stage::get().get_combat().play_meso_explosion_sound();
        }
        remove(oid, 1, nullptr);
        drops_.remove(oid);
        return;
    }

    delayed_removals_.push_back({ oid, delay_ms });
}

bool MapDrops::type_pickup_ready(int32_t itemid, PickupTime now) const {
    auto retry = pickup_reject_at_.find(itemid);

    return retry == pickup_reject_at_.end() || now >= retry->second;
}

void MapDrops::note_magnet_start() {
    magnet_since_ = PickupClock::now();
}

void MapDrops::note_pickup_failure(int32_t oid, int32_t retry_after_ms, bool inventory_full) {
    auto drop = drops_.get<Drop>(oid);

    if (!drop || !drop->get().consume_pickup_reply()) {
        return;
    }

    pickup_reject_at_[drop->get().itemid()] =
        PickupClock::now() + std::chrono::milliseconds(std::clamp(retry_after_ms, 100, 5000));

    if (inventory_full) {
        drop->get().set_pet_ignored(true);
    }
}

void MapDrops::clear_pet_ignored() {
    for (auto oid : drops_.draw_order()) {
        if (auto drop = drops_.get<Drop>(oid)) {
            drop->get().set_pet_ignored(false);
        }
    }
}

MapDrops::Loot MapDrops::find_loot_at(Point<int16_t> playerpos, int32_t height) {
    return find_loot(playerpos, height, true, true, {});
}

MapDrops::Loot MapDrops::find_auto_meso(Point<int16_t> playerpos) {
    if (!loot_enabled_) {
        return { 0, {} };
    }

    const PickupTime now = PickupClock::now();

    for (auto oid : drops_.draw_order()) {
        auto drop = drops_.get<const Drop>(oid);

        if (!drop) {
            continue;
        }

        const Drop &candidate = drop->get();

        if (candidate.itemid() != 0 || !candidate.auto_collect()
            || candidate.exploding()
            || candidate.spawned_at() < magnet_since_
            || !candidate.can_request_pickup(now) || !type_pickup_ready(0, now)) {
            continue;
        }

        // Asking past the server's authority box only earns a rejection that holds back every
        // meso pickup, so a coin out there waits until the character walks within reach.
        const Point<int16_t> pos = candidate.get_pickup_position();
        const int32_t deltax = static_cast<int32_t>(pos.x()) - playerpos.x();
        const int32_t deltay = static_cast<int32_t>(pos.y()) - playerpos.y();

        if (std::abs(deltax) > Constants::AUTO_PICKUP_RANGE_X
            || std::abs(deltay) > Constants::AUTO_PICKUP_RANGE_Y) {
            continue;
        }

        loot_enabled_ = false;
        drops_.get<Drop>(oid)->get().note_pickup_request(now);

        return { oid, pos };
    }

    return { 0, {} };
}

MapDrops::Loot MapDrops::find_pet_loot(Point<int16_t> petpos, int32_t height, bool can_meso,
                                     bool can_item, const std::vector<int32_t> &excluded,
                                     const PetOwnership &owner) {
    return find_loot(petpos, height, can_meso, can_item, excluded, &owner);
}

MapDrops::Loot MapDrops::find_pet_target(Point<int16_t> petpos, int32_t range, bool can_meso,
                                         bool can_item, const std::vector<int32_t> &excluded,
                                         const PetOwnership &owner) {
    if (!loot_enabled_ || range <= 0) {
        return { 0, {} };
    }

    const PickupTime now = PickupClock::now();

    for (auto oid : drops_.draw_order()) {
        auto drop = drops_.get<const Drop>(oid);

        if (!drop) {
            continue;
        }

        const Drop &candidate = drop->get();
        const int32_t itemid = candidate.itemid();
        const bool meso = itemid == 0;
        const int32_t excluded_id = meso ? std::numeric_limits<int32_t>::max() : itemid;

        if ((meso ? !can_meso : !can_item)
            || std::find(excluded.begin(), excluded.end(), excluded_id) != excluded.end()
            || candidate.pet_ignored()
            || !candidate.landed() || !candidate.can_request_pickup(now)
            || !type_pickup_ready(itemid, now)
            || !pet_eligible(candidate, owner, now)) {
            continue;
        }

        const Point<int16_t> pos = candidate.get_pickup_position();
        const Rectangle<int32_t> box = candidate.bounds();
        const int32_t centerx = box.right() > box.left()
            ? (box.left() + box.right()) / 2
            : static_cast<int32_t>(pos.x());
        const Point<int16_t> target(static_cast<int16_t>(centerx), pos.y());
        const int32_t deltax = static_cast<int32_t>(target.x()) - petpos.x();
        const int32_t deltay = static_cast<int32_t>(target.y()) - petpos.y();

        if (std::abs(deltax) > range
            || std::abs(deltay) > Constants::PET_SWEEP_VERTICAL_RANGE) {
            continue;
        }

        return { oid, target };
    }

    return { 0, {} };
}

bool MapDrops::pet_eligible(const Drop &drop, const PetOwnership &owner, PickupTime now) const {
    const int32_t drop_owner = drop.owner();

    if (drop_owner <= 0 || drop_owner == owner.cid
        || (owner.party_id > 0 && drop_owner == owner.party_id)) {
        return true;
    }

    return owner.pickup_others
        && now - drop.spawned_at()
               >= std::chrono::milliseconds(Constants::PET_PICKUP_OTHERS_DELAY_MS);
}

MapDrops::Loot MapDrops::find_loot(Point<int16_t> looterpos, int32_t height, bool can_meso,
                                 bool can_item, const std::vector<int32_t> &excluded,
                                 const PetOwnership *pet) {
    if (!loot_enabled_ || height <= 0) {
        return { 0, {} };
    }

    const PickupTime now = PickupClock::now();

    // Earliest dropped first: draw_order() is the order drops were added to their layer, so the
    // bottom of a stack is the first one registered and the one the hand closes on. This matches
    // the original PC client; do not rank candidates by their distance to the character.
    const std::vector<int32_t> oids = drops_.draw_order();

    for (auto iter = oids.begin(); iter != oids.end(); ++iter) {
        auto drop = drops_.get<const Drop>(*iter);

        if (!drop) {
            continue;
        }

        const int32_t itemid = drop->get().itemid();
        const bool meso = itemid == 0;
        const int32_t excluded_id = meso ? std::numeric_limits<int32_t>::max() : itemid;

        // A filtered pet candidate must not consume the frame gate or start its pickup retry.
        if ((meso ? !can_meso : !can_item)
            || std::find(excluded.begin(), excluded.end(), excluded_id) != excluded.end()
            || (pet && (drop->get().pet_ignored() || !pet_eligible(drop->get(), *pet, now)))) {
            continue;
        }

        // A tossing icon is not yet ordinary loot, even when the magnet can request it early.
        if (!drop->get().landed() || !drop->get().can_request_pickup(now)
            || !type_pickup_ready(itemid, now)
            || !drop->get().within_pickup_range(looterpos, height)) {
            continue;
        }

        loot_enabled_ = false;
        drops_.get<Drop>(*iter)->get().note_pickup_request(now);

        return { *iter, drop->get().get_pickup_position() };
    }

    return { 0, {} };
}
}  // namespace ms