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
#include "MobCombat.h"

#include <algorithm>
#include <cmath>

#include "../../../Character/SkillId.h"
#include "../../../Constants.h"
#include "../../../IO/Messages.h"
#include "../../../Net/Packets/AttackAndSkillPackets.h"
#include "../../../Net/Packets/GameplayPackets.h"
#include "../../MapleMap/Mob.h"

namespace ms {
namespace {
// The player's hurt bounds collapse to a zero-width line while standing still, so projectile
// collision uses a body-sized box centred on them.
constexpr int32_t PLAYER_BODY_HALF_WIDTH = 18;

Point<double> trajectory_point(const Point<int16_t> &start,
                               const Point<int16_t> &end,
                               float t) {
    return { static_cast<double>(start.x())
                 + (static_cast<double>(end.x()) - start.x())
                       * static_cast<double>(t),
             static_cast<double>(start.y())
                 + (static_cast<double>(end.y()) - start.y())
                       * static_cast<double>(t) };
}

// Liang-Barsky segment/rectangle intersection, so a fast shot cannot tunnel through the player
// between two ticks.
bool segment_intersects_rect(Point<double> a,
                             Point<double> b,
                             const Rectangle<int16_t> &rect) {
    const double dx = b.x() - a.x();
    const double dy = b.y() - a.y();
    const double p[4] = { -dx, dx, -dy, dy };
    const double q[4] = { a.x() - rect.left(),
                          rect.right() - a.x(),
                          a.y() - rect.top(),
                          rect.bottom() - a.y() };
    double t0 = 0.0;
    double t1 = 1.0;

    for (int i = 0; i < 4; i++) {
        if (p[i] == 0.0) {
            if (q[i] < 0.0) {
                return false;
            }
            continue;
        }

        const double r = q[i] / p[i];
        if (p[i] < 0.0) {
            if (r > t1) {
                return false;
            }
            if (r > t0) {
                t0 = r;
            }
        } else {
            if (r < t0) {
                return false;
            }
            if (r < t1) {
                t1 = r;
            }
        }
    }

    return t0 <= t1;
}
}  // namespace

MobCombat::MobCombat(Player &in_player, MapChars &in_chars, MapMobs &in_mobs) :
    player_(in_player),
    chars_(in_chars),
    mobs_(in_mobs),
    attack_results_([&](const AttackResult &attack) { apply_attack(attack); }),
    damage_effects_(
        [&](const DamageEffect &effect) { apply_damage_effect(effect); }) {}

void MobCombat::draw(double viewx, double viewy, float alpha) const {
    for (const auto &projectile : projectiles_) {
        if (projectile.landed) {
            if (!projectile.has_hit) {
                continue;
            }

            const Point<int16_t> screen(
                static_cast<int16_t>(projectile.target.x() + viewx),
                static_cast<int16_t>(projectile.target.y() + viewy));
            projectile.hit.draw(DrawArgument(screen, projectile.faces_right),
                               alpha);
            continue;
        }

        const float t = std::clamp(projectile.progress.get(alpha), 0.0f, 1.0f);
        const Point<double> point =
            trajectory_point(projectile.start, projectile.target, t);
        const Point<int16_t> screen(
            static_cast<int16_t>(std::lround(point.x() + viewx)),
            static_cast<int16_t>(std::lround(point.y() + viewy)));
        projectile.ball.draw(
            DrawArgument(projectile.angle, screen, projectile.faces_right, 1.0f),
            alpha);
    }
}

void MobCombat::update() {
    for (auto it = pending_shots_.begin(); it != pending_shots_.end();) {
        if (it->delay_ms > 0) {
            it->delay_ms -= Constants::TIMESTEP;
            if (it->delay_ms > 0) {
                ++it;
                continue;
            }
        }

        const int32_t mob_oid = it->mob_oid;
        const int32_t attack_id = it->attack_id;
        it = pending_shots_.erase(it);

        auto mob = mobs_.get_mobs()->get<Mob>(mob_oid);
        if (mob && mob->get().is_alive() && !mob->get().is_frozen()
            && !mob->get().is_stunned()) {
            show_attack_projectile(mob->get(), mob->get().get_move(attack_id), nullptr);
        }
    }

    for (auto it = projectiles_.begin(); it != projectiles_.end();) {
        Projectile &projectile = *it;

        if (projectile.landed) {
            if (projectile.has_hit
                && !projectile.hit.update(Constants::TIMESTEP, true)) {
                ++it;
            } else {
                it = projectiles_.erase(it);
            }
            continue;
        }

        projectile.ball.update();

        const float previous = projectile.progress.get();
        projectile.elapsed_ms += Constants::TIMESTEP;
        const float next = std::clamp(
            static_cast<float>(projectile.elapsed_ms)
                / static_cast<float>(projectile.flight_ms),
            0.0f, 1.0f);
        projectile.progress = next;

        if (projectile.damages_player && !player_.is_invincible()
            && segment_intersects_rect(
                trajectory_point(projectile.start, projectile.target, previous),
                trajectory_point(projectile.start, projectile.target, next),
                player_hit_bounds())) {
            const Point<int16_t> impact = player_target();
            MobAttackResult result = player_.damage(projectile.damage);
            TakeDamagePacket(result, static_cast<int8_t>(result.index)).dispatch();
            projectile.char_dam_sound.play();

            projectile.target = impact;
            projectile.landed = true;
            if (projectile.has_hit) {
                projectile.hit.reset();
            } else {
                it = projectiles_.erase(it);
                continue;
            }
            ++it;
            continue;
        }

        if (next >= 1.0f) {
            projectile.landed = true;

            // A controller shot that ran out its range hit nothing. Remote replays cannot see
            // the victim, so they end with the impact sprite on the far edge.
            if (projectile.has_hit && !projectile.damages_player) {
                projectile.hit.reset();
            } else {
                it = projectiles_.erase(it);
                continue;
            }
        }

        ++it;
    }
}

void MobCombat::clear() {
    projectiles_.clear();
    pending_shots_.clear();
}

Point<int16_t> MobCombat::player_target() const {
    const Rectangle<int16_t> bounds = player_.get_hurt_bounds();

    return { static_cast<int16_t>((bounds.left() + bounds.right()) / 2),
             static_cast<int16_t>((bounds.top() + bounds.bottom()) / 2) };
}

Rectangle<int16_t> MobCombat::player_hit_bounds() const {
    const Rectangle<int16_t> hurt = player_.get_hurt_bounds();
    const int32_t center = (hurt.left() + hurt.right()) / 2;
    const int32_t left =
        std::min<int32_t>(hurt.left(), center - PLAYER_BODY_HALF_WIDTH);
    const int32_t right =
        std::max<int32_t>(hurt.right(), center + PLAYER_BODY_HALF_WIDTH);

    return { static_cast<int16_t>(left),
             static_cast<int16_t>(right),
             hurt.top(),
             hurt.bottom() };
}

void MobCombat::show_attack_projectile(Mob &mob,
                                       const MobSpecialAttack &attack,
                                       const MobAttack *damage) {
    if (!attack.has_ball()) {
        return;
    }

    Projectile projectile;
    projectile.ball = attack.get_ball();
    projectile.has_hit = attack.has_hit();
    if (projectile.has_hit) {
        projectile.hit = attack.get_hit();
    }

    if (attack.has_ball_start()) {
        const Point<int16_t> offset = attack.get_ball_start();
        projectile.start = mob.get_position();
        projectile.start.shift_x(mob.is_flipped() ? -offset.x() : offset.x());
        projectile.start.shift_y(offset.y());
    } else {
        projectile.start = mob.get_body_position();
    }
    const Point<int16_t> range_end = mob.get_attack_target_point(attack);
    const double reach_x =
        static_cast<double>(range_end.x() - projectile.start.x());
    const double reach_y =
        static_cast<double>(range_end.y() - projectile.start.y());
    double reach = std::max(1.0, std::hypot(reach_x, reach_y));

    if (damage) {
        // Aim once at where the player stands at launch. The shot keeps that direction to the
        // edge of the attack range; it only hurts the player if it actually crosses them.
        const Point<int16_t> aim = player_target();
        const double dx = static_cast<double>(aim.x() - projectile.start.x());
        const double dy = static_cast<double>(aim.y() - projectile.start.y());
        const double distance = std::hypot(dx, dy);
        // The ball leaves the mouth along the attack's facing; a player who moved behind the mob
        // during the charge is missed instead of pulling the shot backwards through its body.
        const bool in_front = mob.is_flipped() ? dx > 0.0 : dx < 0.0;
        const double direction_x =
            distance > 1.0 && in_front
                ? dx / distance
                : (mob.is_flipped() ? 1.0 : -1.0);
        const double direction_y =
            distance > 1.0 && in_front ? dy / distance : 0.0;

        projectile.target = Point<int16_t>(
            static_cast<int16_t>(std::lround(
                static_cast<double>(projectile.start.x())
                + direction_x * reach)),
            static_cast<int16_t>(std::lround(
                static_cast<double>(projectile.start.y())
                + direction_y * reach)));
        projectile.damages_player = true;
        projectile.damage = *damage;
        projectile.char_dam_sound = attack.get_char_dam_sound();
    } else {
        projectile.target = range_end;
    }

    const double shot_dx =
        static_cast<double>(projectile.target.x() - projectile.start.x());
    const double shot_dy =
        static_cast<double>(projectile.target.y() - projectile.start.y());
    projectile.faces_right = shot_dx >= 0.0;
    // The ball art faces left by default, so tilt it along the launch line the same way the
    // player's bullets aim: flip toward the travel side, then rotate by the slope.
    projectile.angle = static_cast<float>(
        std::atan2(shot_dy, std::abs(shot_dx))
        * (projectile.faces_right ? 1.0 : -1.0));

    const double travel = std::hypot(shot_dx, shot_dy);
    const double speed = attack.get_bullet_speed() > 0
        ? static_cast<double>(attack.get_bullet_speed())
        : Constants::MOB_BULLET_SPEED_DEFAULT;
    projectile.flight_ms =
        std::max<int32_t>(1, static_cast<int32_t>(std::lround(travel / speed * 1000.0)));
    projectile.progress.set(0.0f);
    projectiles_.push_back(std::move(projectile));
}

void MobCombat::use_move(int oid, int move_id, int skill_id, uint8_t level) {
    if (auto mob = mobs_.get_mobs()->get<Mob>(oid)) {
        if (move_id >= 24 && move_id <= 41) {
            const int attack_id = (move_id - 24) / 2 + 1;
            if (mob->get().has_attack(attack_id)) {
                mob->get().set_flip((move_id % 2) == 0);
                const auto &move = mob->get().get_move(attack_id);
                apply_move(move, *mob);
            }
        } else if (move_id >= 42 && move_id <= 59 && skill_id != 0) {
            mob->get().set_flip((move_id % 2) == 0);
            const auto &move =
                mob->get().get_move(skill_id, static_cast<uint8_t>(level));
            apply_move(move, *mob);
        }
    }
}

void MobCombat::apply_move(const MobSkill &move, Mob &mob) {
    mob.use_skill(move);
    move.apply_useeffects(mob);
    // The controller owns the damage and status application; remote clients only replay the
    // action broadcast by the server.
}

void MobCombat::apply_move(const MobSpecialAttack &move, Mob &mob) {
    mob.use_attack(move);
    move.apply_useeffects(mob);

    if (!move.has_ball()) {
        return;
    }

    // Remote replays only see the attack packet, which arrives as the animation starts. The ball
    // leaves at the WZ attackAfter release frame; until then there is no projectile on the map.
    const int32_t delay_ms = std::max(0, move.get_attack_after());
    if (delay_ms <= 0) {
        show_attack_projectile(mob, move, nullptr);
        return;
    }
    pending_shots_.push_back({ mob.get_oid(), move.get_id(), delay_ms });
}

void MobCombat::use_some_attack(int oid) {
    if (auto mob = mobs_.get_mobs()->get<Mob>(oid)) {
        mob->get().use_some_attack();
    }
}

std::vector<int32_t> MobCombat::find_closest(MapObjects *objs,
                                             Rectangle<int16_t> range,
                                             Point<int16_t> origin,
                                             uint8_t objcount,
                                             bool use_mobs) const {
    std::vector<int32_t> targets;

    return targets;
}

void MobCombat::apply_use_movement(const SpecialMove &move) {}

void MobCombat::apply_result_movement(const SpecialMove &move,
                                      const AttackResult &result) {}

void MobCombat::apply_rush(const AttackResult &result) {}

void MobCombat::apply_bullet_effect(const BulletEffect &effect) {}

void MobCombat::apply_damage_effect(const DamageEffect &effect) {}

void MobCombat::push_attack(const AttackResult &attack) {}

void MobCombat::apply_attack(const AttackResult &attack) {}

void MobCombat::extract_effects(const Char &user,
                                const SpecialMove &move,
                                const AttackResult &result) {}

std::vector<DamageNumber> MobCombat::place_numbers(
    int32_t oid,
    const std::vector<std::pair<int32_t, bool>> &damagelines) {
    std::vector<DamageNumber> numbers;

    return numbers;
}

void MobCombat::show_buff(int32_t cid, int32_t skillid, int8_t level) {}

void MobCombat::show_player_buff(int32_t skillid) {}

const SpecialMove &MobCombat::get_move(int32_t move_id) {
    if (move_id == 0) {
        return regular_attack_;
    }

    auto iter = skills_.find(move_id);

    if (iter == skills_.end()) {
        iter = skills_.emplace(move_id, move_id).first;
    }

    return iter->second;
}
}  // namespace ms