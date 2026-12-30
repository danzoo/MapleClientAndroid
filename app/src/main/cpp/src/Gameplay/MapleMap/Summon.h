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

#include <cstdint>
#include <list>
#include <map>
#include <tuple>
#include <vector>

#include "../../Graphics/Animation.h"
#include "../../Util/Randomizer.h"
#include "../Combat/DamageNumber.h"
#include "../Movement.h"
#include "MapObject.h"

namespace ms {
class MapMobs;
class Mob;
class Physics;

// A skill summon (special map object). The server owns lifetime — it sends
// SPAWN_SPECIAL_MAPOBJECT / REMOVE_SPECIAL_MAPOBJECT — but the owner's client
// drives motion and attacks and reports them back, exactly as it does for mobs
// it controls. Remote clients ease toward the relayed position.
class Summon : public MapObject {
public:
    // Wire stance bytes follow the mob convention: even = facing left, odd =
    // facing right. The server stores and relays the byte without interpreting it.
    enum Stance : uint8_t {
        SUMMONED = 0,
        MOVE = 2,
        STAND = 4,
        ATTACK = 6,
        DIE = 8
    };

    enum MovementType : int8_t {
        STATIONARY = 0,
        FOLLOW = 1,
        CIRCLE_FOLLOW = 3
    };

    Summon(int32_t oid,
           int32_t owner_cid,
           int32_t skill_id,
           int8_t skill_level,
           Point<int16_t> position,
           int8_t movement_type,
           bool can_attack,
           bool animated);

    void draw(double viewx, double viewy, float alpha) const override;

    void collect_textures(std::vector<const Texture *> &textures) const override;
    int8_t update(const Physics &physics) override;
    // The layer this summon is registered on in MapObjects. It follows the owner's
    // draw layer (7 while the owner climbs), but must be a CACHED value: MapObjects
    // migrates an object between layer buckets by comparing get_layer() before
    // update() with update()'s return value. A live getter would report the new
    // layer on both sides of that comparison, the migration would never fire, and
    // the summon would keep drawing from its spawn-layer bucket.
    int8_t get_layer() const override;

    // Whether this client owns the summon and therefore drives its motion and attacks.
    void set_owner(bool is_owner);
    bool is_owner() const;

    // Remote: adopt the controller's relayed position as the easing target.
    void send_movement(Point<int16_t> start, std::vector<Movement> &&movements);

    // Remote: play the attack animation and queue damage numbers.
    // Each entry is (mob_oid, damage, mob_position).
    void show_attack(int8_t direction,
                     const std::vector<std::tuple<int32_t, int32_t, Point<int16_t>>> &targets);

    // Begin the death animation. The object self-removes when it finishes.
    void destroy(bool animated);

    int32_t get_skill_id() const;
    int32_t get_owner_cid() const;
    MovementType get_movement_type() const;
    bool is_alive() const;

    // Owner-side: run one auto-attack tick against the supplied mob collection.
    // Returns true when an attack was launched (the caller sends the packet).
    bool tick_attack(MapMobs &mobs);

    // Owner-side: report the current position to the server.
    void report_movement();

    // Build the damage lines for the current attack against the supplied mobs.
    // Returns (mob_oid, damage) pairs. Damage is rolled strictly under the
    // server's per-hit cap so the autoban check can never fire.
    std::vector<std::pair<int32_t, int32_t>> compute_attack_damage(
        MapMobs &mobs) const;

#ifdef MS_DEBUG_HITBOXES
    void draw_debug_hitbox(double viewx, double viewy) const;
    Rectangle<int16_t> get_attack_bounds() const;
#endif

private:
    // Resolve the owner's current draw layer; the summon paints on the same layer.
    int8_t owner_layer() const;

    static uint8_t value_of(Stance stance, bool flip);
    void set_stance(Stance newstance);
    void load_animations();
    void update_owner_motion(const Physics &physics);
    // Owner-side trailing-leash motion (Beholder baseline, shared with Elquines/Ifrit/Bahamut).
    // owner_vx is the owner's horizontal velocity in px/s (used only to latch the walk
    // direction), the displacement mirror itself is measured between consecutive ticks.
    void update_beholder_motion(const Physics &physics,
                                double owner_x,
                                double owner_y,
                                double owner_vx);
    // Write an owner-driven position without running the player's integrator.
    void apply_owner_position(const Physics &physics, double x, double y);
    void update_remote_motion(const Physics &physics);
    void begin_teleport(Point<int16_t> dest);
    void flush_pending_damage(MapMobs &mobs);
    int32_t compute_damage_cap() const;
    Rectangle<int16_t> attack_range() const;
    // Whether the current attack frame is the invisible hold of a flash attack (the
    // bowman birds vanish mid-swing while the blow lands on the mob off-screen).
    bool attack_frame_hidden() const;

    int32_t skill_id_;
    int32_t owner_cid_;
    int8_t skill_level_;
    int32_t pad_ = 0;
    int32_t mad_ = 0;
    MovementType movement_type_;
    bool can_attack_ = false;
    bool is_owner_ = false;
    bool animated_spawn_;
    bool dying_ = false;
    bool dead_ = false;
    // 海鸥空袭 (Gaviota) leaves the field after its bomb-toss animation and reappears
    // when the attack timer comes back around; other summons stay visible between swings.
    bool hidden_ = false;
    bool flip_ = false;
    bool can_fly_ = false;
    bool has_attack_anim_ = false;
    uint32_t attack_anim_ms_ = 0;

    Stance stance_ = Stance::STAND;
    std::map<Stance, Animation> animations_;

    // Layer bucket this summon is currently registered on (see get_layer()).
    // Refreshed at the end of update(), which returns the new value so MapObjects
    // can migrate the bucket.
    int8_t draw_layer_ = 0;

    // Long-distance teleport: a short procedural fade rather than an animation.
    // phase 0 = none, 1 = fading out at the old spot, 2 = fading in at the destination.
    uint8_t teleport_phase_ = 0;
    uint16_t teleport_t_ = 0;
    Point<int16_t> teleport_dest_;

    // Owner-side timers.
    uint16_t attack_timer_ = 0;
    uint16_t sync_counter_ = 0;
    double circle_angle_ = 0.0;

    // Companion follow: the behind-anchor direction is latched to the owner's last walk direction
    // so an in-place turn does not swing the summon to the other side.
    double behind_dir_ = 1.0;
    int16_t last_owner_x_ = 0;
    // Free-roam hysteresis latch. Set once the owner walks beyond SUMMON_FREE_ROAM_RADIUS; while
    // set the summon flies straight home and will not stop to swing at mobs en route, and it
    // clears only after the summon is back within SUMMON_ATTACK_RESUME_DISTANCE. This is what
    // stops the attack/creep/attack stutter when the owner keeps moving after a swing.
    bool returning_ = false;

    // Beholder (REPORT.md 5.13): the summon mirrors the owner's displacement between two
    // owner-side updates, so keep the owner's continuous x from the previous tick. This is
    // independent of whether Stage updates the player before or after the summons.
    double beholder_owner_x_ = 0.0;
    bool beholder_owner_x_valid_ = false;

    // A swing's damage is held until the animation reaches its impact, then reported in one go.
    std::vector<std::pair<int32_t, int32_t>> pending_hits_;
    uint16_t damage_delay_ = 0;

    // The summon skill's own hit overlay (WZ `hit/0`), drawn on each struck mob exactly as a
    // player attack draws its skill hit effect. Absent for summons whose art carries no hit node.
    bool has_hit_effect_ = false;
    Animation hit_effect_;
    int8_t hit_effect_pos_ = 0;
    int8_t hit_effect_z_ = 0;

    // Secondary overlay (WZ `hit/1`): the first mob a swing lands on flashes the primary
    // hit/0, every additional victim the smaller hit/1. Summons that ship no hit/1 (Silver
    // Hawk, Golden Eagle, Elquines/Ifrit/Bahamut) keep drawing hit/0 on every victim.
    bool has_hit_effect_alt_ = false;
    Animation hit_effect_alt_;
    int8_t hit_effect_alt_pos_ = 0;
    int8_t hit_effect_alt_z_ = 0;

    // WZ `summon/attack1/info/mobCount`: how many mobs one swing may damage, nearest first.
    // Missing key means the archive's single-target default (Silver Hawk / Golden Eagle).
    int8_t attack_mob_count_ = 1;

    void show_hit_overlay(Mob &mob, bool primary) const;

    // Remote easing state.
    bool remote_position_ = false;
    double remote_x_ = 0.0;
    double remote_y_ = 0.0;

    // Attack animation hold (both owner and remote).
    uint16_t attack_hold_ = 0;

    std::list<DamageNumber> damage_numbers_;
    Randomizer randomizer_;
};
}  // namespace ms
