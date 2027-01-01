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
#include <deque>
#include <memory>
#include <vector>

#include "../../Character/Player.h"
#include "../../Graphics/Animation.h"
#include "../../Template/TimedQueue.h"
#include "../MapleMap/Layer.h"
#include "../MapleMap/MapChars.h"
#include "../MapleMap/MapMobs.h"
#include "../MapleMap/MapReactors.h"
#include "Bullet/Bullet.h"
#include "RegularAttack.h"
#include "Teleport.h"

#ifdef MS_DEBUG_HITBOXES
#include <optional>
#include <vector>
#include "../../Util/TimedBool.h"
#include "AttackHitbox.h"
#endif

namespace ms {
class AttackHitbox;

class Combat {
public:
    Combat(Player &player,
           MapChars &chars,
           MapMobs &mobs,
           MapReactors &reactors);

    // Draw bullets, damage numbers etc.
    void draw(double viewx, double viewy, float alpha) const;

    // Draw the projectiles belonging to one map layer, alongside the shooter's sprite, so
    // map elements on higher layers can occlude them.
    void draw_projectiles(Layer::Id layer,
                          double viewx,
                          double viewy,
                          float alpha) const;

#ifdef MS_DEBUG_HITBOXES
    // Draw the local attack while attacking and current mob collision bounds every frame.
    void draw_debug_hitboxes(double viewx, double viewy) const;

    // Draw the Teleport landing box of the cast that last fired.
    void draw_debug_teleport_box(double viewx, double viewy) const;
#endif

    // Poll attacks, damage effects, etc.
    void update();

    // Clear field-local effects on map changes; keep the skill resource cache.
    void clear();

    // Begin preloading this player's learned skill resources (effects, sounds, textures).
    void start_preload();

    // Advance only resource loading, not combat. Returns true when the queue is complete.
    bool preload();
    void collect_preload_textures(std::vector<const Texture *> &textures) const;

    // Make the player use a special move
    void use_move(int32_t move_id);

    // Key-up for a skill: a held charge fires its skill; every other skill ignores it.
    void release_move(int32_t move_id);

    // Add an attack to the attack queue.
    void push_attack(const AttackResult &attack);

    // Another player planted a 投弹攻击 bomb (THROW_GRENADE echo): show the same shaking
    // bomb where they placed it. `fuse_ms` is the fuse that packet carried.
    void show_remote_bomb(int32_t cid,
                          Point<int16_t> position,
                          int32_t skillid,
                          int32_t fuse_ms,
                          int32_t level);

    // Spawn a one-shot effect anchored to the world at `position`, so it keeps playing in
    // place even if the mob it was placed on walks or dies.
    void spawn_world_effect(const Animation &animation,
                            Point<int16_t> position,
                            bool flip);

    // 金钱炸弹 (4211006): explosion burst on an exploded meso's resting spot, using a random
    // one of the skill's `hit` variants. Driven by the server's meso removal packet so the
    // coins pop in the same staggered timing for every player in view.
    void spawn_meso_explosion_burst(Point<int16_t> position);

    // 金钱炸弹's explosion sample, played when the mesos detonate even if no monster was hit.
    void play_meso_explosion_sound();

    // Show a buff effect.
    void show_buff(int32_t cid, int32_t skillid, int8_t level);

    // Show a buff effect.
    void show_player_buff(int32_t skillid);

    // Show affected by buff effect
    void show_affected_by_buff(int32_t cid, int32_t skillid, int8_t level);

    // Show affected by buff effect
    void show_player_affected_by_buff(int32_t skillid);

    void give_foreign_buff(int32_t cid, int32_t skillid, int8_t level);

    void show_player_disease(int32_t skillid, int8_t level);

private:
    struct DamageEffect {
        AttackUser user;
        DamageNumber number;
        int32_t damage;
        bool toleft;
        int32_t target_oid;
        int32_t move_id;
        // Weapon img knockback points behind this blow; 0 for arrows and every weapon without
        // the key.
        uint8_t knockback = 0;
        // Nonzero for an aimed damage line registered on the original mob instance.
        uint64_t hit_token = 0;
        // Shared by every damage line of one attack: the victim flinches and slides once
        // per cast instead of once per line. 0 = no grouping (every line knocks back).
        uint64_t attack_id = 0;
        // Impact-centred lt/rb skills only: 1 = primary blast at the impact point, 2 = chain
        // blast on another mob inside the WZ lt/rb rectangle, 3 = extra damage line on the
        // impact target (lands with the primary blast but draws no second explosion). 0 = none.
        uint8_t explosion_stage = 0;
        Point<int16_t> explosion_position;
        // Impact blast of a held charge: the explosion sprite grows with the charge.
        float explosion_scale = 1.0f;
        // Dragon Pulse only: world x of the far end of the shot. Every pierced victim
        // slides along the arrow to this x instead of just flinching. 0 = no push.
        int16_t push_target_x = 0;
        // Where the hit sprite goes. Projectile blows pin it to the point the shot stopped or
        // crossed the body at, so the flash replaces the shot's last frame in the same spot.
        HitFlash flash;
        // Percent chance to force knockback past the victim's `pushed` threshold.
        uint8_t knockback_chance = 0;
        // Second stage of a hit whose animation has a `hitAfter` impact frame: the hit
        // sprite already started, and this pass lands the reaction, sound and number.
        bool reaction_only = false;
        // Push slide speed in px/s; 0 uses the default MOB_PUSH_SPEED (Dragon Pulse's arrow
        // speed). 突进 passes its own dash speed so the victims travel with the caster.
        double push_speed = 0.0;
    };

    struct Explosion {
        Animation animation;
        Point<int16_t> position;
        bool flip;
        // 1.0 unless a held charge grew the blast.
        float scale = 1.0f;
        // Scattered bomb blasts start `delay` ms after the primary one; elapsed only
        // matters while that wait is still running.
        int32_t delay = 0;
        int32_t elapsed = 0;
        // Playback rate for the animation timeline (the caster's attack speed for anchored
        // cast effects); 1.0 for blasts.
        float speed = 1.0f;
    };

    // One meteor from an img-driven barrage. The rock glides down along its own
    // sprite axis (its head points down-left, mirrored down-right) from up the
    // flame trail onto its band of ground, then leaves a contiguous run of
    // looping ground flames that burn for the WZ `duration`, fading in over
    // `fade_in` ms and out over `fade` ms. Flame positions are
    // world coordinates on each column's own foothold, never on a mob's body
    // centre. Timing comes from the skill's WZ nodes; launch order and animation
    // variants are random, but each variant's descent speed is constant.
    struct FallingEffect {
        Animation rock;
        std::vector<Animation> flames;
        Point<int16_t> ground;
        std::vector<Point<int16_t>> flame_positions;
        int32_t delay = 0;
        int32_t elapsed = 0;
        int32_t fall_ms = 0;
        int32_t burn_ms = 0;
        // Fade lengths at the two ends of `burn_ms`; 0 means no fade.
        int32_t fade_in_ms = 0;
        int32_t fade_ms = 0;
        int32_t height = 0;
        // Signed horizontal distance from the start of the descent to the impact
        // point, derived from the rock frame's aspect ratio so the flight follows
        // the sprite's diagonal instead of dropping straight down.
        int32_t drift_x = 0;
        bool flip = false;

        bool update(uint16_t timestep);
        void draw(double viewx, double viewy, float alpha) const;
    };

    // One arrow of 箭之爆发 (3211004): starts just below the victim's feet and shoots up
    // `rise` px above them over `travel_ms`, then vanishes. Drawn above the mobs so it reads
    // as the arrow drilling out of the ground at the victim's position.
    struct EruptionEffect {
        Animation arrow;
        Point<int16_t> feet;
        int32_t delay = 0;
        int32_t elapsed = 0;
        int32_t travel_ms = 0;
        int32_t rise = 0;
        int32_t height = 0;

        bool update(uint16_t timestep);
        void draw(double viewx, double viewy, float alpha) const;
    };

    // One `tile` impact of a sky-fall ultimate. The animation itself already starts high
    // above the anchor, so it is placed directly on a foothold surface inside the cast
    // rectangle and simply played through once.
    struct TileEffect {
        Animation animation;
        Point<int16_t> ground;
        int32_t delay = 0;
        int32_t elapsed = 0;
        bool flip = false;

        bool update(uint16_t timestep);
        void draw(double viewx, double viewy, float alpha) const;
    };

    // One arc of Chain Lightning, built from the skill's WZ `ball` variants laid end to
    // end between the previous point and the next victim's body. Consecutive arcs share
    // their endpoint on the mob, so the chain reads as one connected bolt.
    struct ChainEffect {
        std::vector<Animation> animations;
        Point<int16_t> from;
        Point<int16_t> to;
        int32_t delay = 0;
        int32_t elapsed = 0;

        bool update(uint16_t timestep);
        void draw(double viewx, double viewy, float alpha) const;
    };

    // Pass-through victims of a piercing shot (31006 and the demon orbs), sorted in flight
    // order. body_x is the victim's body centre on the cast frame, so the straight shot strikes
    // each one as its line passes that x, independent of later mob movement.
    struct PierceHit {
        DamageEffect effect;
        int16_t body_x;
    };

    struct BulletEffect {
        DamageEffect damageeffect;
        std::unique_ptr<Bullet> bullet;
        Point<int16_t> target;
        // World y of an aimed shot's desired flight line (shooter's hand height plus the
        // multi-shot spread; 箭扫射 keeps the unspread hand line here and carries its lane in
        // hit_offset.y). The per-frame re-target re-clamps it into the victim's sprite, and
        // the flash is then pinned to the point the shot stops at. Unused by fixed-target
        // shots (explosion arrows), which keep `target` as launched.
        int16_t aim_y = 0;
        // Offset of this shot's impact point from the aimed line (the hand-height line, or the
        // victim's body centre for 箭扫射's diagonal fan). Multi-star throws scatter their hit
        // points into a small cluster on the mob and keep each shot on its own spot while the
        // victim moves; 箭扫射 carries its vertical lane here. Zero for single shots and
        // fixed-target arrows.
        Point<int16_t> hit_offset;
        // Explosion-arrow victims: one projectile lands, then every listed blow is applied.
        std::vector<DamageEffect> splash;
        // Non-empty only for piercing arrows; these are applied one by one as the arrow
        // passes them instead of on arrival.
        std::vector<PierceHit> pierce;

        BulletEffect(DamageEffect damageeffect,
                     std::unique_ptr<Bullet> bullet,
                     Point<int16_t> target,
                     int16_t aim_y = 0,
                     std::vector<DamageEffect> splash = {},
                     std::vector<PierceHit> pierce = {},
                     Point<int16_t> hit_offset = {}) :
            damageeffect(std::move(damageeffect)),
            bullet(std::move(bullet)),
            target(target),
            aim_y(aim_y),
            hit_offset(hit_offset),
            splash(std::move(splash)),
            pierce(std::move(pierce)) {}

        BulletEffect(const BulletEffect &other) :
            damageeffect(other.damageeffect),
            bullet(other.bullet ? other.bullet->clone() : nullptr),
            target(other.target),
            aim_y(other.aim_y),
            hit_offset(other.hit_offset),
            splash(other.splash),
            pierce(other.pierce) {}

        BulletEffect &operator=(const BulletEffect &other) {
            if (this != &other) {
                damageeffect = other.damageeffect;
                bullet = other.bullet ? other.bullet->clone() : nullptr;
                target = other.target;
                aim_y = other.aim_y;
                hit_offset = other.hit_offset;
                splash = other.splash;
                pierce = other.pierce;
            }
            return *this;
        }

        BulletEffect(BulletEffect &&) = default;
        BulletEffect &operator=(BulletEffect &&) = default;
    };

    using HitTokens = std::unordered_map<int32_t, std::vector<uint64_t>>;
    struct QueuedAttack {
        AttackResult result;
        HitTokens hit_tokens;
    };

    // A bomb planted by 投弹攻击. It sits at the caster's feet for `fuse_ms`, drawn shaking
    // left and right with a period that shrinks toward the blast, then explodes: Combat
    // picks the mobs inside the skill's lt/rb box and sends the attack packet then.
    struct PlacedBomb {
        Animation sprite;
        Attack attack;
        Point<int16_t> position;
        // Constant lift that rests the sprite's bottom edge on the floor. Frozen at
        // placement: the ball frames alternate sizes, and following them would bob.
        int16_t lift = 0;
        bool toleft = false;
        int32_t fuse_ms = 0;
        int32_t elapsed = 0;
        int32_t shake_amp = 0;
        int32_t shake_period_ms = 1;
        int32_t shake_period_end_ms = 1;
        double shake_phase = 0.0;
        // Skill level for the blast scatter (remote bombs come from the echo packet).
        int32_t level = 0;
        // False for bombs shown on behalf of another player: the texture blasts at the end
        // of their fuse, but the blows and their numbers come later with the attack echo.
        bool damaging = true;
    };

    // A weapon attack sound replayed when a later projectile of the same swing is released.
    struct DelayedAttackSound {};

    void apply_attack(const QueuedAttack &attack);

    // Enter the hold of a charge skill (press edge) and drop it without casting.
    void begin_charge(const SpecialMove &move);
    void cancel_charge();

    // Run the move proper; charge_ms is the held time of a charge skill (0 otherwise).
    void cast_move(int32_t move_id, int32_t charge_ms);

    // Hold-to-repeat channel (金属风暴 5221004): press starts the WZ `prepare` charge-up,
    // the `keydown` loop keeps firing shots until the key is released, and release plays
    // `keydownend`. Combat owns the timers; Player only owns the rooted pose.
    void start_channel(const SpecialMove &move);
    void update_channel();
    void fire_channel_shot(const SpecialMove &move);
    void end_channel(bool play_end);

    // Replay the weapon's attack sound for every projectile after the first one. Double
    // Throw arms that sound once per cast but releases its two stars one beat apart.
    void schedule_extra_attack_sounds(const SpecialMove &move, const Char &user);

    void apply_move(const SpecialMove &move,
                    bool close = false,
                    int32_t charge_ms = 0,
                    bool channel_shot = false);

    // 金钱炸弹 (4211006): explodes the caster's own mesos lying in the skill's lt/rb box in
    // front of them. Each selected meso deals raw damage derived from its amount and the
    // skill's mastery `x` to the nearest victim in the box; the attack packet carries the
    // exploded meso ids so the server removes them.
    void apply_meso_explosion(const SpecialMove &move);

    // 治疗术 (2301002): the cast heals through USE_SKILL; when undead monsters stand in the
    // skill's lt/rb box, it also sends one magic attack so they take heal damage.
    void apply_heal_attack(const SpecialMove &move, int32_t level);

    // Spawn the move's map-anchored cast effects (5111006 碎石乱击's shockwave trails) at
    // the caster's current position, so they stay put after the action releases him.
    void spawn_anchored_use_effects(const SpecialMove &move, const Char &user);

    // Minimum shooting range is checked before choosing an action, against live mobs in the
    // weapon's own melee band; shared by the bow/crossbow, claw and gun close-range fallbacks.
    bool has_close_ranged_target() const;

    // Choose the nearest eligible targets inside the actual attack hitbox.
    std::vector<int32_t> find_closest(MapObjects *objs,
                                      const AttackHitbox &range,
                                      Point<int16_t> origin,
                                      uint8_t objcount,
                                      bool use_mobs) const;

    // 突进 (11006): every mob standing on the platform stretch the dash crosses, sampled
    // against the ground along the path instead of a flat rectangle at the cast height.
    std::vector<int32_t> find_rush_targets(MapObjects *objs,
                                           const Attack &attack,
                                           Point<int16_t> origin) const;

    void apply_use_movement(const SpecialMove &move);

    void apply_result_movement(const SpecialMove &move,
                               const AttackResult &result);

    void apply_rush(const SpecialMove &move, const AttackResult &result);

    // 落叶斩 (4211002) flashes to the struck mob and shows the landing slash from
    // BasicEff.img/Assaulter; a cast that hits nothing stays put like Rush.
    // 一出双击 (4221007) stays in place, plays the same flash effect and hides the body
    // until its own effect reaches frame 11, then fades back in.
    void apply_assaulter(const SpecialMove &move, const AttackResult &result);

    void apply_bullet_effect(const BulletEffect &effect);

    void apply_bullet_damage(const BulletEffect &effect);

    void apply_damage_effect(const DamageEffect &effect);

    // 投弹攻击: arm the fuse bomb at the caster's feet instead of firing this instant.
    void place_bomb(const SpecialMove &move, const Attack &attack);

    // The fuse ran out: blow the bomb, damage every mob inside the skill's lt/rb box
    // anchored at the bomb, and report that attack to the server now.
    void explode_bomb(const PlacedBomb &bomb);

    // The blast visuals: one explosion on the bomb, then `bomb/blasts` more scattered
    // across the level lt/rb box (anchored here), `bomb/blastGap` ms apart. Shared by the
    // local cast and the remote placement echo.
    void spawn_bomb_blasts(int32_t skillid,
                           Point<int16_t> position,
                           bool toleft,
                           const Rectangle<int16_t> &blast_range);

    void extract_effects(const Char &user,
                         const SpecialMove &move,
                         const AttackResult &result,
                         const HitTokens *reserved_hits = nullptr);

    // Spawn the WZ `special` / `tile` barrage at an impact point. Flames are laid
    // at WZ `effectDistance` spacing across the skill's lt/rb box, on every
    // standable floor surface inside that rectangle (including stacked
    // platforms), each column projected onto its own foothold. Rocks enter a
    // WZ-defined gap above the box's top edge and fall at a constant speed that
    // depends only on their variant. Launch order, animation variants and timing
    // stay randomised; base_delay lines the barrage up with the arrow landing.
    void queue_falling_effects(const FallingEffectData &data,
                               Point<int16_t> impact,
                               uint16_t base_delay,
                               bool toleft,
                               const Rectangle<int16_t> &blast);

    // Sky-fall ultimates: lay one `tile` animation on every standable surface inside the
    // skill's lt/rb box at WZ `effectDistance` spacing, starting at cast time. Every victim
    // in `result.damage_lines` also gets an impact on its own platform, even when that
    // platform lies below the box. `toleft` mirrors the rectangle the same way apply_move
    // mirrors the skill's attack box.
    void queue_tile_barrage(const FallingEffectData &data,
                            Point<int16_t> origin,
                            const Rectangle<int16_t> &box,
                            bool toleft,
                            const AttackResult &result);

    // 箭雨 (3111004): rain the WZ `special` arrow over the skill's lt/rb box after
    // `base_delay` (the caster's shot action finishing). Each arrow launches `interval` ms
    // apart from `start`, drops from `y` px above the caster to the hit box's bottom edge
    // in `fall` ms, and vanishes on landing with no platform or foothold lookup. `toleft`
    // mirrors the box and the arrow art the same way apply_move mirrors the attack.
    void queue_arrow_rain(const FallingEffectData &data,
                          Point<int16_t> origin,
                          const Rectangle<int16_t> &box,
                          bool toleft,
                          uint16_t base_delay);

    // 箭之爆发 (3211004): fire the WZ `special` arrows straight up from one victim's feet,
    // spread across `half_width` px either side so a volley does not stack on one column.
    // `count` arrows launch `interval` ms apart from `start`, each climbing `-y` px above
    // the feet over `fall` ms after emerging from the ground line.
    void queue_arrow_eruption(const FallingEffectData &data,
                              Point<int16_t> feet,
                              int16_t half_width);

    // Explosion-style bursts: scatter `count` one-shot special animations at random
    // points across the full skill lt/rb box (both axes, not just standable surfaces).
    // The first blast waits for the `prepare` charge-up to reach its impact frame
    // (scaled by `speed`, the caster's attack-speed rate); the rest follow `interval`
    // ms apart. `toleft` mirrors the rectangle exactly like apply_move mirrors it.
    // Returns the wall-clock delay of the first blast (0 when this is not a burst),
    // so the victim damage numbers can be shown on the same frame.
    int32_t queue_burst_effects(const FallingEffectData &data,
                                Point<int16_t> origin,
                                const Rectangle<int16_t> &box,
                                bool toleft,
                                float speed);

    // pair_base > 0 (lines == 2 * pair_base) stacks each 影分身 copy directly above its
    // source line instead of leaving all copies in a block past the originals.
    // stack = false starts every line at the same fixed head position instead of stacking
    // rows vertically.
    std::vector<DamageNumber> place_numbers(
        int32_t oid,
        const std::vector<std::pair<int32_t, bool>> &damage_lines,
        size_t pair_base = 0,
        bool stack = true);

    const SpecialMove &get_move(int32_t move_id);

    Player &player_;
    MapChars &chars_;
    MapMobs &mobs_;
    MapReactors &reactors_;

    std::unordered_map<int32_t, Skill> skills_;
    RegularAttack regular_attack_;
    Teleport teleport_;

    // A held charge skill: its id (0 when idle), when the hold started, how long it takes
    // to fill, and the grenade hovered in hand as the indicator.
    int32_t charge_skill_ = 0;
    int32_t charge_time_ = 0;
    std::chrono::steady_clock::time_point charge_start_;
    Animation charge_ball_;

    // A held channel skill: its id (0 when idle), whether the prepare wind-up finished and
    // firing has started, and the accumulated WZ-time in prepare / since the last shot.
    int32_t channel_skill_ = 0;
    bool channel_firing_ = false;
    float channel_prepare_elapsed_ = 0.0f;
    float channel_shot_elapsed_ = 0.0f;

    // Minimum repeat-cast throttle; Player separately tracks the actual rope cast action.
    TimedBool rope_skill_delay_;
    static constexpr uint16_t ROPE_SKILL_DELAY_MS = 600;

    TimedQueue<QueuedAttack> attack_results_;
    TimedQueue<BulletEffect> bullet_effects_;
    TimedQueue<DamageEffect> damage_effects_;
    TimedQueue<DelayedAttackSound> delayed_attack_sounds_;
    // 回马 (5101002): backward slide distance in pixels, fired on the strike frame.
    TimedQueue<int32_t> backsteps_;

    std::list<BulletEffect> bullets_;
    std::list<DamageNumber> damage_numbers_;
    std::list<Explosion> explosions_;
    std::list<FallingEffect> falling_effects_;
    std::list<EruptionEffect> eruption_effects_;
    std::list<TileEffect> tile_effects_;
    std::list<ChainEffect> chain_effects_;
    std::list<PlacedBomb> bombs_;

#ifdef MS_DEBUG_HITBOXES
    struct DebugTarget {
        enum class State { SELECTED, TARGET_LIMIT, NOT_ALIVE };

        Rectangle<int16_t> bounds;
        State state;
    };

    // Exact world-space snapshots used to select targets; never move them with the sprites.
    std::optional<AttackHitbox> debug_attack_hitbox_;
    std::vector<DebugTarget> debug_targets_;

    // Impact-centred lt/rb skills only: the WZ blast rectangle anchored at the arrow's
    // impact point, kept until the short post-cast draw window expires.
    std::optional<Rectangle<int16_t>> debug_explosion_range_;
    TimedBool debug_explosion_range_timer_;

    // Slow (21005) has no client-side attack; show the mirrored lt/rb area the server uses
    // to pick mobs, anchored at the caster's feet for a short window after the cast.
    std::optional<Rectangle<int16_t>> debug_slow_range_;
    TimedBool debug_slow_range_timer_;

    // 金钱炸弹 (4211006): the WZ lt/rb box from which mesos are picked, plus one blast box
    // per exploded coin (centred on that coin) in which the coin damages monsters.
    std::optional<Rectangle<int16_t>> debug_meso_range_;
    std::vector<Rectangle<int16_t>> debug_meso_blast_ranges_;
    TimedBool debug_meso_range_timer_;
#endif

    // Skill preloading state
    std::deque<int32_t> preload_queue_;
    bool preloading_ = false;

    // Time budget per frame for skill preloading (milliseconds). This phase runs behind the
    // presented black frame while vsync still paces the loop, so there is no visible frame to
    // protect: get_move() only parses WZ on the CPU and touches no GPU/atlas state. The old 4 ms
    // left ~12.7 ms of every 16.7 ms frame idle and stretched a busy skillbook's parse across many
    // black frames for no reason; matched to Stage's upload budget.
    static constexpr int32_t PRELOAD_BUDGET_MS = 32;
};
}  // namespace ms