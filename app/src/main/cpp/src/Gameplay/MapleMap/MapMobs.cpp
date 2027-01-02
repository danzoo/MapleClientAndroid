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
#include <cmath>
#include <iostream>
#include <map>

#include "../../Audio/RemoteSound.h"
#include "../../Character/SkillId.h"
#include "../../Constants.h"
#include "../Stage.h"
#include "Mob.h"
#include "OptionalCreator.h"

namespace ms {
namespace {
// The revive spawn carries the dead mob's server position; the client's corpse is that same
// body, allowing for a little movement drift during the kill sync.
constexpr double REVIVE_PARENT_RANGE = 100.0;
}

void MapMobs::draw(Layer::Id layer,
                   double viewx,
                   double viewy,
                   float alpha) const {
    mobs_.draw(layer, viewx, viewy, alpha);
}

void MapMobs::update(const Physics &physics) {
    flush_spawn_events();
    refresh_pending_revives();
    flush_pending_revives();
    mobs_.update(physics);
    // A parent whose DIE pose ended on this tick can be replaced before the frame is drawn.
    flush_pending_revives();
}

void MapMobs::flush_spawns() {
    flush_spawn_events();
}

void MapMobs::collect_textures(std::vector<const Texture *> &textures) const {
    mobs_.collect_textures(textures);
}

int32_t MapMobs::find_revive_parent(const MobSpawn &spawn) const {
    const Point<int16_t> target = spawn.get_position();
    int32_t best_oid = 0;
    double best_dist = REVIVE_PARENT_RANGE;

    for (auto it = mobs_.begin(); it != mobs_.end(); ++it) {
        auto ref = mobs_.get<Mob>(it->first);
        if (!ref) {
            continue;
        }

        const Mob &mob = ref->get();
        if (!mob.is_dying() || !mob.revives_into(spawn.get_id())) {
            continue;
        }

        const Point<int16_t> pos = mob.get_position();
        const double dx = static_cast<double>(pos.x()) - target.x();
        const double dy = static_cast<double>(pos.y()) - target.y();
        const double dist = std::hypot(dx, dy);

        if (dist <= best_dist) {
            best_dist = dist;
            best_oid = it->first;
        }
    }

    return best_oid;
}

bool MapMobs::has_pending_revive(int32_t oid) const {
    return std::any_of(pending_revives_.begin(), pending_revives_.end(),
                       [oid](const PendingRevive &pending) {
                           return pending.spawn.get_oid() == oid;
                       });
}

void MapMobs::queue_pending_revive(const MobSpawn &spawn,
                                   int32_t parent_oid,
                                   Point<int16_t> position,
                                   bool flip) {
    pending_revives_.push_back(PendingRevive{ spawn, parent_oid, position, flip });
}

void MapMobs::refresh_pending_revives() {
    for (auto &pending : pending_revives_) {
        if (pending.parent_oid == 0) {
            continue;
        }

        if (auto parent = mobs_.get<Mob>(pending.parent_oid)) {
            pending.position = parent->get().get_position();
            pending.flip = parent->get().is_flipped();
        }
    }
}

void MapMobs::flush_pending_revives() {
    for (auto it = pending_revives_.begin(); it != pending_revives_.end();) {
        Mob *parent = nullptr;

        if (it->parent_oid != 0) {
            if (auto ref = mobs_.get<Mob>(it->parent_oid)) {
                parent = &ref->get();
            }
        }

        // Wait only while the parent is still playing out its death; a missing parent means its
        // hold timed out or the mob was removed, and the revive must not be lost with it.
        if (parent && parent->is_dying() && !parent->is_death_hold()
            && !parent->is_death_finished()) {
            ++it;
            continue;
        }

        if (auto existing = mobs_.get<Mob>(it->spawn.get_oid())) {
            const int8_t mode = it->spawn.get_mode();
            if (mode > 0) {
                existing->get().set_control(mode);
                existing->get().adopt_spawn_state(it->spawn.get_position(),
                                                  it->spawn.get_stance(),
                                                  it->spawn.get_fh());
            }
            existing->get().makeactive();
        } else {
            const bool replace_parent = parent && parent->is_death_hold();
            mobs_.add(it->spawn.instantiate_revived(it->position, it->flip));

            if (replace_parent) {
                mobs_.remove(it->parent_oid);
            }
        }

        it = pending_revives_.erase(it);
    }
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
        } else if (has_pending_revive(spawn.get_oid())) {
            int32_t parent_oid = 0;
            for (const auto &pending : pending_revives_) {
                if (pending.spawn.get_oid() == spawn.get_oid()) {
                    parent_oid = pending.parent_oid;
                    break;
                }
            }
            queue_pending_revive(spawn, parent_oid, spawn.get_position(), false);
        } else {
            const int32_t parent_oid = find_revive_parent(spawn);
            if (parent_oid == 0) {
                mobs_.add(spawn.instantiate());
                continue;
            }

            Mob &parent = mobs_.get<Mob>(parent_oid)->get();
            if (parent.is_death_hold() || parent.is_death_finished()) {
                const Point<int16_t> position = parent.get_position();
                const bool flip = parent.is_flipped();
                const bool replace_parent = parent.is_death_hold();
                mobs_.add(spawn.instantiate_revived(position, flip));

                if (replace_parent) {
                    mobs_.remove(parent_oid);
                }
            } else {
                queue_pending_revive(spawn, parent_oid, parent.get_position(),
                                     parent.is_flipped());
            }
        }
    }
}

void MapMobs::spawn(MobSpawn &&spawn) {
    spawn_events_.emplace(std::move(spawn));
}

void MapMobs::remove(int32_t oid, int8_t animation) {
    flush_spawn_events();
    pending_revives_.erase(
        std::remove_if(pending_revives_.begin(), pending_revives_.end(),
                       [oid](const PendingRevive &pending) {
                           return pending.spawn.get_oid() == oid;
                       }),
        pending_revives_.end());
    if (auto mob = mobs_.get<Mob>(oid)) {
        mob->get().kill(animation);
    }

    if (animation == 0) {
        mobs_.remove(oid);
    }

    if (auto damaged = damage_by_mob_.find(oid); damaged != damage_by_mob_.end()) {
        // The server broadcasts the kill before settling the loot off the channel thread, so the
        // drop packets arrive after this ledger entry would already be gone.
        remember_dead_damage(oid, damaged->second);
        damage_by_mob_.erase(damaged);
    }
}

void MapMobs::clear() {
    mobs_.clear();
    spawn_events_ = {};
    pending_revives_.clear();
    damage_by_mob_.clear();
    dead_top_damager_.clear();
}

void MapMobs::remember_dead_damage(int32_t oid,
                                   const std::unordered_map<int32_t, int64_t> &damage) {
    const PickupTime now = PickupClock::now();

    for (auto it = dead_top_damager_.begin(); it != dead_top_damager_.end();) {
        if (now - it->second.second >= DEAD_DAMAGER_TTL) {
            it = dead_top_damager_.erase(it);
        } else {
            ++it;
        }
    }

    int32_t top = -1;
    int64_t best = -1;
    bool tied = false;
    for (const auto &[cid, total] : damage) {
        if (total > best) {
            best = total;
            top = cid;
            tied = false;
        } else if (total == best) {
            tied = true;
        }
    }

    dead_top_damager_[oid] = { tied ? -1 : top, now };
}

void MapMobs::note_damage(int32_t oid, int32_t cid, int32_t damage) {
    if (damage > 0) {
        damage_by_mob_[oid][cid] += damage;
    }
}

bool MapMobs::is_top_damager(int32_t oid, int32_t cid) const {
    auto mob = damage_by_mob_.find(oid);

    if (mob != damage_by_mob_.end()) {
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

    auto dead = dead_top_damager_.find(oid);

    return dead != dead_top_damager_.end() && dead->second.first == cid;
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

void MapMobs::set_mp(int32_t oid, uint16_t mp) {
    flush_spawn_events();
    if (auto mob = mobs_.get<Mob>(oid)) {
        mob->get().set_mp(static_cast<int32_t>(mp));
    }
}

void MapMobs::send_mobhp(int32_t oid, int8_t percent, uint16_t playerlevel) {
    if (auto mob = mobs_.get<Mob>(oid)) {
        mob->get().show_hp(percent, playerlevel);
    }
}

void MapMobs::set_boss_hp_percent(int32_t mobid, int8_t percent) {
    flush_spawn_events();
    for (auto iter = mobs_.begin(); iter != mobs_.end(); ++iter) {
        auto mob = mobs_.get<Mob>(iter->first);
        if (mob && mob->get().get_id() == mobid) {
            mob->get().set_hp_percent(percent);
        }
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
                          int16_t shadow_pct) {
    flush_spawn_events();
    if (attack.skill == SkillId::TAUNT) {
        // 挑衅 never hurts the mob: the hit only carries the targets so the server
        // can put SHOWDOWN on them. Shadow Partner must not add a second line either.
        shadow_pct = 0;
    }
    for (const auto &target : targets) {
        if (auto mob = mobs_.get<Mob>(target)) {
            std::vector<std::pair<int32_t, bool>> lines =
                attack.skill == SkillId::TAUNT
                    ? std::vector<std::pair<int32_t, bool>>(
                          attack.hitcount, std::pair<int32_t, bool>(0, false))
                    : mob->get().calculate_damage(attack);
            if (shadow_pct > 0) {
                // 影分身 adds one line per hit. It copies the already-rolled hit at the
                // skill's percentage, so a miss stays a miss; the crit multiplier is undone
                // first because the shadow's own blow is not a crit.
                const double scale = shadow_pct / 100.0;
                const double crit =
                    attack.critdamage > 1.0f ? attack.critdamage : 1.0;
                const size_t base_count = lines.size();
                lines.reserve(base_count * 2);

                for (size_t i = 0; i < base_count; i++) {
                    const int32_t amount = lines[i].first;
                    const double raw = lines[i].second ? amount / crit : amount;
                    lines.emplace_back(static_cast<int32_t>(raw * scale), false);
                }
            }
            result.damage_lines[target] = std::move(lines);
            result.target_positions[target] = mob->get().get_position();
            result.mobcount++;

            if (result.mobcount == 1) {
                result.first_oid = target;
            }

            // The targets arrive nearest-first, so the last hit mob is the farthest one. 突进
            // stops on it: the old guard only wrote this when the hit count matched the skill's
            // maximum, leaving rush with a garbage oid whenever fewer mobs were struck.
            result.last_oid = target;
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
                           const HitFlash &flash,
                           uint64_t attack_id,
                           uint8_t knockback_chance,
                           double push_speed,
                           bool knockback_requires_chance) {
    flush_spawn_events();
    if (auto mob = mobs_.get<Mob>(oid); mob && mob->get().can_receive_hit()) {
        const float sound_volume = RemoteSound::volume_at(user.origin);
        mob->get().apply_damage(damage, toleft, knockback, push_target_x,
                                attack_id, knockback_chance, push_speed,
                                knockback_requires_chance, sound_volume);
        move.apply_hiteffects(user, *mob, flash);
    }
}

void MapMobs::apply_hit_effects(int32_t oid,
                                const AttackUser &user,
                                const SpecialMove &move,
                                const HitFlash &flash) {
    flush_spawn_events();
    if (auto mob = mobs_.get<Mob>(oid); mob && mob->get().can_receive_hit()) {
        move.apply_hiteffects(user, *mob, flash);
    }
}

void MapMobs::apply_damage_only(int32_t oid,
                                int32_t damage,
                                bool toleft,
                                uint8_t knockback,
                                int16_t push_target_x,
                                uint64_t attack_id,
                                uint8_t knockback_chance,
                                double push_speed,
                                bool knockback_requires_chance,
                                float sound_volume) {
    flush_spawn_events();
    if (auto mob = mobs_.get<Mob>(oid); mob && mob->get().can_receive_hit()) {
        mob->get().apply_damage(damage, toleft, knockback, push_target_x,
                                attack_id, knockback_chance, push_speed,
                                knockback_requires_chance, sound_volume);
    }
}

void MapMobs::show_hit_animation(int32_t oid,
                                 const AttackUser &user,
                                 const SpecialMove &move,
                                 const HitFlash &flash) {
    flush_spawn_events();
    if (auto mob = mobs_.get<Mob>(oid); mob && mob->get().can_receive_hit()) {
        move.apply_hit_animation(user, *mob, flash);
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

void MapMobs::reveal_showdown(int32_t oid) {
    flush_spawn_events();
    if (auto mob = mobs_.get<Mob>(oid); mob) {
        mob->get().reveal_showdown();
    }
}

void MapMobs::reveal_shadow_web(int32_t oid) {
    flush_spawn_events();
    if (auto mob = mobs_.get<Mob>(oid); mob) {
        mob->get().reveal_shadow_web();
    }
}

void MapMobs::reveal_aggro(int32_t oid) {
    flush_spawn_events();
    if (auto mob = mobs_.get<Mob>(oid); mob) {
        mob->get().reveal_aggro();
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
            return mob && mob->get().is_alive() && !mob->get().is_flinching()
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

int16_t MapMobs::clamp_mob_hit_y(int32_t oid, int16_t y) const {
    if (auto mob = mobs_.get<const Mob>(oid)) {
        return mob->get().clamp_hit_y(y);
    }
    return y;
}

int16_t MapMobs::clamp_mob_hit_x(int32_t oid, int16_t x) const {
    if (auto mob = mobs_.get<const Mob>(oid)) {
        return mob->get().clamp_hit_x(x);
    }
    return x;
}

MapObjects *MapMobs::get_mobs() {
    return &mobs_;
}
}  // namespace ms