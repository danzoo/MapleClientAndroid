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

#include <list>
#include <memory>

#include "../../../Audio/Audio.h"
#include "../../../Character/Player.h"
#include "../../../Graphics/Animation.h"
#include "../../../Template/Interpolated.h"
#include "../../../Template/TimedQueue.h"
#include "../../MapleMap/MapChars.h"
#include "../../MapleMap/MapMobs.h"
#include "../../MapleMap/MapReactors.h"
#include "../Bullet/Bullet.h"
#include "../RegularAttack.h"

namespace ms {
class MobCombat {
public:
    MobCombat(Player &player, MapChars &chars, MapMobs &mobs);

    // Draw bullets, damage numbers etc.
    void draw(double viewx, double viewy, float alpha) const;

    // Poll attacks, damage effects, etc.
    void update();

    // Clear field-local effects on map changes.
    void clear();

    struct ProjectilePlan {
        Point<int16_t> start;
        Point<int16_t> target;
    };

    // Fix a ball attack's launch point and target at the moment the attack action starts.
    // `aimed_at_player` is the controller's aimed shot; remote replays fire to the range edge.
    ProjectilePlan plan_attack_projectile(const Mob &mob,
                                          const MobSpecialAttack &attack,
                                          bool aimed_at_player) const;

    // Launch the projectile of an attack whose WZ info carries a `ball` sprite. Called on the
    // attack's release frame with the plan fixed when the action started; flight duration comes
    // from the planned distance and the WZ bulletSpeed. When `damage` is non-null the shot
    // belongs to the mob controller and only deals damage on contact.
    void show_attack_projectile(const MobSpecialAttack &attack,
                                const MobAttack *damage,
                                const ProjectilePlan &plan);

    // Make the mob use a special move
    void use_move(int oid, int move_id, int skill_id, uint8_t level);

    // Add an attack to the attack queue.
    void push_attack(const AttackResult &attack);

    // Show a buff effect.
    void show_buff(int32_t cid, int32_t skillid, int8_t level);

    // Show a buff effect.
    void show_player_buff(int32_t skillid);

    void use_some_attack(int oid);

private:
    struct Projectile {
        Animation ball;
        Animation hit;
        Point<int16_t> start;
        Point<int16_t> target;
        int32_t flight_ms = 1;
        int32_t elapsed_ms = 0;
        bool faces_right = false;
        float angle = 0.0f;
        bool landed = false;
        bool has_hit = false;
        bool damages_player = false;
        MobAttack damage;
        Sound char_dam_sound;
        Linear<float> progress;
    };

    struct PendingShot {
        int32_t mob_oid = 0;
        int32_t attack_id = 0;
        int32_t delay_ms = 0;
        ProjectilePlan plan;
    };

    Point<int16_t> player_target() const;

    Rectangle<int16_t> player_hit_bounds() const;

    struct DamageEffect {
        AttackUser user;
        DamageNumber number;
        int32_t damage;
        bool toleft;
        int32_t target_oid;
        int32_t move_id;
    };

    struct BulletEffect {
        DamageEffect damageeffect;
        std::unique_ptr<Bullet> bullet;
        Point<int16_t> target;
    };

    void apply_attack(const AttackResult &attack);

    void apply_move(const MobSkill &move, Mob &mob);

    void apply_move(const MobSpecialAttack &move, Mob &mob);

    std::vector<int32_t> find_closest(MapObjects *objs,
                                      Rectangle<int16_t> range,
                                      Point<int16_t> origin,
                                      uint8_t objcount,
                                      bool use_mobs) const;

    void apply_use_movement(const SpecialMove &move);

    void apply_result_movement(const SpecialMove &move,
                               const AttackResult &result);

    void apply_rush(const AttackResult &result);

    void apply_bullet_effect(const BulletEffect &effect);

    void apply_damage_effect(const DamageEffect &effect);

    void extract_effects(const Char &user,
                         const SpecialMove &move,
                         const AttackResult &result);

    std::vector<DamageNumber> place_numbers(
        int32_t oid,
        const std::vector<std::pair<int32_t, bool>> &damagelines);

    const SpecialMove &get_move(int32_t move_id);

    Player &player_;
    MapChars &chars_;
    MapMobs &mobs_;

    std::unordered_map<int32_t, Skill> skills_;
    RegularAttack regular_attack_;

    TimedQueue<AttackResult> attack_results_;
    TimedQueue<DamageEffect> damage_effects_;

    std::list<Projectile> projectiles_;
    std::list<PendingShot> pending_shots_;
    std::list<DamageNumber> damage_numbers_;
};
}  // namespace ms