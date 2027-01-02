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
#include <queue>
#include <unordered_map>
#include <variant>

#include "../Combat/Attack.h"
#include "../Combat/SpecialMove.h"
#include "../Spawn.h"
#include "MapObjects.h"

namespace ms {
// A collection of mobs on a map.
class MapMobs {
public:
    // Draw all mobs on a layer.
    void draw(Layer::Id layer, double viewx, double viewy, float alpha) const;

    // Update all mobs.
    void update(const Physics &physics);

    // Spawn a new mob.
    void spawn(MobSpawn &&spawn);

    // Kill a mob.
    void remove(int32_t oid, int8_t effect);

    // Remove all mobs.
    void clear();

    // Queue a control revocation in the same order as spawns and full grants.
    void revoke_control(int32_t oid);

    // Update whether the server has a mob chasing the player.
    void set_aggro(int32_t oid, bool aggro);

    // Update the mob's authoritative MP after a move response.
    void set_mp(int32_t oid, uint16_t mp);

    // Update a mob's hp display.
    void send_mobhp(int32_t oid, int8_t percent, uint16_t playerlevel);

    // Update boss mobs' hp percentage from the boss HP bar packets.
    void set_boss_hp_percent(int32_t mobid, int8_t percent);

    // Update a mob's movements.
    void send_movement(int32_t oid,
                       Point<int16_t> start,
                       std::vector<Movement> &&movements);

    // Calculate the results of an attack. shadow_pct is the 影分身 share of each hit (0 when the
    // buff is not up): the shadow appends one extra line per hit at that percentage.
    void send_attack(AttackResult &result,
                     const Attack &attack,
                     const std::vector<int32_t> &targets,
                     int16_t shadow_pct);

    // Applies damage to a mob. flash places the hit sprite (projectile blows pin it to the
    // point the shot stopped at). attack_id is shared by all lines of one attack, so its
    // victim is knocked back once per cast rather than once per line.
    void apply_damage(int32_t oid,
                      int32_t damage,
                      bool toleft,
                      const AttackUser &user,
                      const SpecialMove &move,
                      uint8_t knockback = 0,
                      int16_t push_target_x = 0,
                      const HitFlash &flash = {},
                      uint64_t attack_id = 0,
                      uint8_t knockback_chance = 0,
                      double push_speed = 0.0,
                      bool knockback_requires_chance = false);

    // Plays the skill's hit sprite/sound on a mob without damaging or staggering it
    // (挑衅 marks the target instead of hurting it).
    void apply_hit_effects(int32_t oid,
                           const AttackUser &user,
                           const SpecialMove &move,
                           const HitFlash &flash = {});

    // Applies only the mob's damage reaction (flinch, knockback, hit voice) without the
    // skill's hit sprite or impact sample, for hits whose reaction waits for the hit
    // animation's `hitAfter` frame. sound_volume scales (or mutes at 0) the mob's hurt/death
    // voices for a blow struck at a distance.
    void apply_damage_only(int32_t oid,
                           int32_t damage,
                           bool toleft,
                           uint8_t knockback = 0,
                           int16_t push_target_x = 0,
                           uint64_t attack_id = 0,
                           uint8_t knockback_chance = 0,
                           double push_speed = 0.0,
                           bool knockback_requires_chance = false,
                           float sound_volume = 1.0f);

    // Shows the skill's hit sprite alone on a mob (no sound, no damage), starting the
    // animation whose `hitAfter` frame will bring the reaction and numbers later.
    void show_hit_animation(int32_t oid,
                            const AttackUser &user,
                            const SpecialMove &move,
                            const HitFlash &flash = {});

    // Reveal a stun that was waiting for its Arrow Bomb blast on this mob.
    void reveal_stun(int32_t oid);

    // Reveal a freeze that was waiting for its locally predicted damage number on this mob.
    void reveal_freeze(int32_t oid);

    // Reveal a fire skill's burn tint on the frame its local hit animation lands.
    void reveal_burn(int32_t oid);

    // Reveal a pending poison (bubbles + drain) when the applying blow's hit animation lands.
    void reveal_poison(int32_t oid, int32_t move_id);

    // Reveal a pending showdown marker when 挑衅's locally predicted blow lands.
    void reveal_showdown(int32_t oid);

    // Reveal a pending 暗影之网 web when its locally predicted blow lands.
    void reveal_shadow_web(int32_t oid);

    // Activate a server aggro grant held back for the locally predicted blow on this mob.
    void reveal_aggro(int32_t oid);

    // Record damage a character dealt to a mob, mirroring the server's drop-ownership rule.
    void note_damage(int32_t oid, int32_t cid, int32_t damage);

    // Whether cid dealt strictly more cumulative damage to this mob than anyone else. The server
    // hands a mob's drops to its highest damager, and in a party the drop packet's owner is the
    // party id, so this is the only way to tell one's own kills from a party member's. The kill
    // packet retires the live ledger before the server settles the loot, so the verdict recorded
    // at death still answers for the drops that arrive afterwards.
    bool is_top_damager(int32_t oid, int32_t cid) const;

    // Register/retire one queued damage line, including projectiles stopped by terrain.
    void queue_hit(int32_t oid, uint64_t token, uint16_t delay);
    bool has_pending_hit(int32_t oid, uint64_t token) const;
    void finish_hit(int32_t oid, uint64_t token);

    // Extend the wait estimate while a registered projectile is still flying.
    void expect_hit(int32_t oid, uint16_t delay);

    // Estimated wait for the last locally queued blow, used to synchronize drops.
    int32_t pending_hit(int32_t oid) const;

    // Check if the mob with the specified oid exists.
    bool contains(int32_t oid) const;

    // Death waiting accepts local hits; DIE/fade/inactive/missing mobs do not.
    bool can_receive_hit(int32_t oid) const;

    // Return the id of the first live mob overlapping the supplied body bounds.
    int32_t find_colliding(const Rectangle<int16_t> &body) const;

    // Create an attack by the specified mob.
    MobAttack create_attack(int32_t oid) const;

    // Return the position of a mob.
    Point<int16_t> get_mob_position(int32_t oid) const;

    // Return the head position of a mob.
    Point<int16_t> get_mob_head_position(int32_t oid) const;

    // Return the middle of a mob's body, which is what a projectile is aimed at.
    Point<int16_t> get_mob_body_position(int32_t oid) const;

    // Clamp a world y into the mob's sprite so hit flashes and aimed shots stay on it.
    int16_t clamp_mob_hit_y(int32_t oid, int16_t y) const;

    // Clamp a world x into the mob's sprite so a spread impact point stays on its body.
    int16_t clamp_mob_hit_x(int32_t oid, int16_t x) const;

    // Return all mob map objects
    MapObjects *get_mobs();

    // Create the queued spawns now so the preload can see them before the first update.
    void flush_spawns();

    // Add every mob's textures to the scene preload set.
    void collect_textures(std::vector<const Texture *> &textures) const;

private:
    using PickupClock = std::chrono::steady_clock;
    using PickupTime = PickupClock::time_point;

    // Apply preceding spawns/control changes before later movement or removal packets.
    void flush_spawn_events();

    // Keeps who was the top damager (or -1 on a tie) when the kill packet retires the live ledger.
    void remember_dead_damage(int32_t oid,
                              const std::unordered_map<int32_t, int64_t> &damage);

    struct ControlRevocation {
        int32_t oid;
    };

    // A revived mob whose spawn arrived on its own clock. It waits until the dying parent's
    // death pose has played out, then replaces the corpse at the same spot and facing.
    struct PendingRevive {
        MobSpawn spawn;
        int32_t parent_oid;
        Point<int16_t> position;
        bool flip;
    };

    // Return the oid of the nearest dying mob whose revive list contains this spawn's id.
    int32_t find_revive_parent(const MobSpawn &spawn) const;
    bool has_pending_revive(int32_t oid) const;
    void queue_pending_revive(const MobSpawn &spawn,
                              int32_t parent_oid,
                              Point<int16_t> position,
                              bool flip);
    // Swap a finished death pose for its revived mob, or apply a queued follow-up control grant.
    void flush_pending_revives();
    // Keep each queued revive anchored to its parent's latest position and facing.
    void refresh_pending_revives();

    MapObjects mobs_;
    std::queue<std::variant<MobSpawn, ControlRevocation>> spawn_events_;
    std::vector<PendingRevive> pending_revives_;

    std::unordered_map<int32_t, std::unordered_map<int32_t, int64_t>> damage_by_mob_;

    // The server settles loot after broadcasting the kill, so a dead mob's drop packets arrive
    // once its live ledger entry is gone; these verdicts bridge that gap and expire shortly after.
    static constexpr auto DEAD_DAMAGER_TTL = std::chrono::seconds(30);
    std::unordered_map<int32_t, std::pair<int32_t, PickupTime>> dead_top_damager_;
};
}  // namespace ms