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
#include "MapMobs.h"

#include <algorithm>
#include <iostream>
#include <map>

#include "Mob.h"
#include "OptionalCreator.h"

namespace ms {
void MapMobs::draw(Layer::Id layer,
                   double viewx,
                   double viewy,
                   float alpha) const {
    mobs_.draw(layer, viewx, viewy, alpha);
}

void MapMobs::update(const Physics &physics) {
    flush_spawn_events();
    mobs_.update(physics);
}

void MapMobs::flush_spawn_events() {
    for (; !spawn_events_.empty(); spawn_events_.pop()) {
        const auto &event = spawn_events_.front();
        if (const auto *revoke = std::get_if<ControlRevocation>(&event)) {
            if (auto mob = mobs_.get<Mob>(revoke->oid)) {
                mob->get().set_control(0);
            }
            continue;
        }

        const MobSpawn &spawn = std::get<MobSpawn>(event);
        if (auto mob = mobs_.get<Mob>(spawn.get_oid())) {
            const int8_t mode = spawn.get_mode();
            if (mode > 0) {
                mob->get().set_control(mode);
                // Adopt the server's authoritative state before reporting local movement.
                mob->get().adopt_spawn_state(spawn.get_position(),
                                             spawn.get_stance(),
                                             spawn.get_fh());
            }
            mob->get().makeactive();
        } else {
            mobs_.add(spawn.instantiate());
        }
    }
}

void MapMobs::spawn(MobSpawn &&spawn) {
    spawn_events_.emplace(std::move(spawn));
}

void MapMobs::remove(int32_t oid, int8_t animation) {
    flush_spawn_events();
    if (auto mob = mobs_.get<Mob>(oid)) {
        mob->get().kill(animation);
    }

    if (animation == 0) {
        mobs_.remove(oid);
    }

    damage_by_mob_.erase(oid);
}

void MapMobs::clear() {
    mobs_.clear();
    spawn_events_ = {};
    damage_by_mob_.clear();
}

void MapMobs::note_damage(int32_t oid, int32_t cid, int32_t damage) {
    if (damage > 0) {
        damage_by_mob_[oid][cid] += damage;
    }
}

bool MapMobs::is_top_damager(int32_t oid, int32_t cid) const {
    auto mob = damage_by_mob_.find(oid);

    if (mob == damage_by_mob_.end()) {
        return false;
    }

    auto mine = mob->second.find(cid);

    if (mine == mob->second.end()) {
        return false;
    }

    for (const auto &[attacker, total] : mob->second) {
        if (attacker != cid && total >= mine->second) {
            return false;
        }
    }

    return true;
}

void MapMobs::revoke_control(int32_t oid) {
    spawn_events_.emplace(ControlRevocation{oid});
}

void MapMobs::set_aggro(int32_t oid, bool aggro) {
    flush_spawn_events();
    if (auto mob = mobs_.get<Mob>(oid)) {
        mob->get().set_aggro(aggro);
    }
}

void MapMobs::send_mobhp(int32_t oid, int8_t percent, uint16_t playerlevel) {
    if (auto mob = mobs_.get<Mob>(oid)) {
        mob->get().show_hp(percent, playerlevel);
    }
}

void MapMobs::send_movement(int32_t oid,
                            Point<int16_t> start,
                            std::vector<Movement> &&movements) {
    flush_spawn_events();
    if (auto mob = mobs_.get<Mob>(oid)) {
        mob->get().send_movement(start, std::move(movements));
    }
}

void MapMobs::send_attack(AttackResult &result,
                          const Attack &attack,
                          const std::vector<int32_t> &targets,
                          uint8_t mobcount) {
    flush_spawn_events();
    for (const auto &target : targets) {
        if (auto mob = mobs_.get<Mob>(target)) {
            result.damage_lines[target] = mob->get().calculate_damage(attack);
            result.target_positions[target] = mob->get().get_position();
            result.mobcount++;

            if (result.mobcount == 1) {
                result.first_oid = target;
            }

            if (result.mobcount == mobcount) {
                result.last_oid = target;
            }
        }
    }
}

void MapMobs::apply_damage(int32_t oid,
                           int32_t damage,
                           bool toleft,
                           const AttackUser &user,
                           const SpecialMove &move,
                           uint8_t knockback,
                           int16_t push_target_x,
                           bool hit_on_arrow_line,
                           int16_t arrow_line_y) {
    flush_spawn_events();
    if (auto mob = mobs_.get<Mob>(oid); mob && mob->get().can_receive_hit()) {
        mob->get().apply_damage(damage, toleft, knockback, push_target_x);
        move.apply_hiteffects(user, *mob, hit_on_arrow_line, arrow_line_y);
    }
}

void MapMobs::reveal_stun(int32_t oid) {
    flush_spawn_events();
    if (auto mob = mobs_.get<Mob>(oid); mob) {
        mob->get().reveal_stun();
    }
}

void MapMobs::reveal_freeze(int32_t oid) {
    flush_spawn_events();
    if (auto mob = mobs_.get<Mob>(oid); mob) {
        mob->get().reveal_freeze();
    }
}

void MapMobs::reveal_burn(int32_t oid) {
    flush_spawn_events();
    if (auto mob = mobs_.get<Mob>(oid); mob) {
        mob->get().reveal_burn();
    }
}

void MapMobs::reveal_poison(int32_t oid, int32_t move_id) {
    flush_spawn_events();
    if (auto mob = mobs_.get<Mob>(oid); mob) {
        mob->get().reveal_poison(move_id);
    }
}

void MapMobs::queue_hit(int32_t oid, uint64_t token, uint16_t delay) {
    flush_spawn_events();
    if (auto mob = mobs_.get<Mob>(oid)) {
        mob->get().queue_hit(token, delay);
    }
}

bool MapMobs::has_pending_hit(int32_t oid, uint64_t token) const {
    if (auto mob = mobs_.get<const Mob>(oid)) {
        return mob->get().has_pending_hit(token);
    }
    return false;
}

void MapMobs::finish_hit(int32_t oid, uint64_t token) {
    if (auto mob = mobs_.get<Mob>(oid)) {
        mob->get().finish_hit(token);
    }
}

void MapMobs::expect_hit(int32_t oid, uint16_t delay) {
    if (auto mob = mobs_.get<Mob>(oid)) {
        mob->get().expect_hit(delay);
    }
}

int32_t MapMobs::pending_hit(int32_t oid) const {
    if (auto mob = mobs_.get<const Mob>(oid)) {
        return mob->get().pending_hit();
    }

    return 0;
}

bool MapMobs::contains(int32_t oid) const {
    return mobs_.contains(oid);
}

bool MapMobs::can_receive_hit(int32_t oid) const {
    if (auto mob = mobs_.get<const Mob>(oid)) {
        return mob->get().can_receive_hit();
    }
    return false;
}

int32_t MapMobs::find_colliding(const Rectangle<int16_t> &body) const {
    auto iter =
        std::find_if(mobs_.begin(), mobs_.end(), [&body](auto &mmo) {
            auto mob = create_optional<Mob>(mmo.second.get());
            return mob && mob->get().is_alive()
                   && mob->get().is_in_range(body);
        });

    if (iter == mobs_.end()) {
        return 0;
    }

    return iter->second->get_oid();
}

MobAttack MapMobs::create_attack(int32_t oid) const {
    if (auto mob = mobs_.get<const Mob>(oid)) {
        return mob->get().create_touch_attack();
    }
    return {};
}

Point<int16_t> MapMobs::get_mob_position(int32_t oid) const {
    if (auto mob = mobs_.get<MapObject>(oid)) {
        return mob->get().get_position();
    }
    return Point<int16_t>(0, 0);
}

Point<int16_t> MapMobs::get_mob_head_position(int32_t oid) const {
    if (auto mob = mobs_.get<const Mob>(oid)) {
        return mob->get().get_head_position();
    }
    return Point<int16_t>(0, 0);
}

Point<int16_t> MapMobs::get_mob_body_position(int32_t oid) const {
    if (auto mob = mobs_.get<const Mob>(oid)) {
        return mob->get().get_body_position();
    }
    return Point<int16_t>(0, 0);
}

MapObjects *MapMobs::get_mobs() {
    return &mobs_;
}
}  // namespace ms