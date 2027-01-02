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
#include <list>
#include <unordered_set>
#include <vector>

#include "../../Audio/Audio.h"
#include "../../Graphics/EffectLayer.h"
#include "../../Graphics/Geometry.h"
#include "../../Graphics/RecurringEffect.h"
#include "../../Util/Randomizer.h"
#include "../../Util/TimedBool.h"
#include "../Combat/Attack.h"
#include "../Combat/DamageNumber.h"
#include "../Combat/Mob/MobSkill.h"
#include "../Combat/Mob/MobSpecialAttack.h"
#include "../Movement.h"
#include "MapObject.h"

namespace ms {
class AttackHitbox;

class Mob : public MapObject {
public:
    static const size_t NUM_STANCES = 6;

    enum Stance : uint8_t {
        MOVE = 2,
        STAND = 4,
        JUMP = 6,
        HIT = 8,
        DIE = 10,
        SKILL = 12
    };

    static std::string nameof(Stance stance) {
        static const std::array<std::string, NUM_STANCES> stance_names = {
            "move", "stand", "jump", "hit1", "die1", "fly"
        };

        size_t index = (stance - 1) / 2;

        return stance_names[index];
    }

    static uint8_t value_of(Stance stance, bool flip) {
        return flip ? stance : stance + 1;
    }

    // Construct a mob by combining data from game files with data sent by the
    // server.
    Mob(int32_t oid,
        int32_t mobid,
        int8_t mode,
        int8_t stance,
        uint16_t fhid,
        bool newspawn,
        int8_t team,
        Point<int16_t> position);

    // Draw the mob
    void draw(double viewx, double viewy, float alpha) const override;

    void collect_textures(std::vector<const Texture *> &textures) const override;

    // Update movement and animations.
    int8_t update(const Physics &physics) override;

    // Change this mob's control mode:
    // 0 - no control, 1 - control, 2 - aggro
    void set_control(int8_t mode);

    // Adopt the authoritative state carried by a control grant for an already spawned mob.
    // Without this the new controller reports movement from its old position and every other
    // client sees the mob jump when control changes hands.
    void adopt_spawn_state(Point<int16_t> position, int8_t stance, uint16_t fhid);

    // Note whether the server still has this mob on the player's tail. Chasing only leans the
    // direction picked at the next wander roll; it does not change which platform the mob can leave.
    // A grant arriving while a locally predicted blow is still in flight waits for that blow's
    // damage number instead, so the mob cannot cast or chase before the hit visibly lands.
    void set_aggro(bool aggro);

    // Send movement to the mob.
    void send_movement(Point<int16_t> start, std::vector<Movement> &&movements);

    // Kill the mob with the appropriate type:
    // 0 - make inactive 1 - death animation 2 - fade out
    void kill(int8_t killtype);

    // Display the hp percentage above the mob.
    // Use the playerlevel to determine color of nametag.
    void show_hp(int8_t percentage, uint16_t playerlevel);

    // Record the boss bar's hp percentage without showing the regular mob HP bar.
    void set_hp_percent(int8_t percentage);

    int32_t get_id() const { return id_; }

    // Show an effect at the mob's position.
    // A nonzero key restarts any earlier effect carrying the same key on this
    // mob, so repeated hits never stack animations running at different phases.
    void show_effect(const Animation &animation,
                     int8_t pos,
                     int8_t z,
                     bool flip,
                     uint32_t key = 0);

    // Show an effect at an explicit offset from the mob's feet, for callers that already
    // know the anchor (e.g. a piercing arrow's flight line). The offset is in the mob's
    // local frame, so the effect stays on it if the sprite is mirrored.
    void show_effect(const Animation &animation,
                     Point<int16_t> shift,
                     int8_t z,
                     bool flip,
                     uint32_t key = 0,
                     float speed = EFFECT_RATE_DEFAULT);

    // Calculate the damage to this mob with the specified attack.
    std::vector<std::pair<int32_t, bool>> calculate_damage(
        const Attack &attack);

    // Roll one physical hit from a raw pre-defense range that does not come from the
    // attacker's weapon stats (金钱炸弹's meso value), applying this mob's defense and level
    // difference. Always lands and never crits.
    int32_t calculate_raw_damage(double mindamage,
                                 double maxdamage,
                                 float ignoredef,
                                 int32_t playerlevel) const;

    // Apply damage to the mob. knockback is the swung weapon's img value (0 when it has none).
    // knockback_chance is a percent chance to force knockback past the `pushed` threshold;
    // knockback_requires_chance makes that roll the only way to knock back (忍者冲击's push).
    // push_target_x is set by Dragon Pulse, 突进 and 忍者冲击: the victim slides to that world x
    // until it arrives or is blocked; push_speed overrides the default slide speed when non-zero.
    // attack_id is shared by all lines of one attack so only its first blow knocks back.
    // sound_volume scales this blow's hurt/death voices (0 mutes them for another player's
    // attack beyond earshot while the reaction still shows).
    void apply_damage(int32_t damage,
                      bool toleft,
                      uint8_t knockback = 0,
                      int16_t push_target_x = 0,
                      uint64_t attack_id = 0,
                      uint8_t knockback_chance = 0,
                      double push_speed = 0.0,
                      bool knockback_requires_chance = false,
                      float sound_volume = 1.0f);

    // Register each queued damage line once, then retire it on arrival or obstruction.
    // Tokens belong to this mob instance, so old effects cannot hit a replacement with the same oid.
    void queue_hit(uint64_t token, int32_t millis);
    bool has_pending_hit(uint64_t token) const;
    void finish_hit(uint64_t token);

    // Extend the estimated wait for queued/in-flight blows without registering another hit.
    void expect_hit(int32_t millis);

    // Estimated wait for the last locally queued blow, used to synchronize drops.
    int32_t pending_hit() const;

    // Create a touch damage attack to the player
    MobAttack create_touch_attack() const;

    // Check if this mob collides with the specified rectangle.
    bool is_in_range(const Rectangle<int16_t> &range) const;

    // Use the same animation bounds for rectangular and tapered attacks.
    bool is_in_range(const AttackHitbox &range) const;

    // Read the exact world collision bounds.
    Rectangle<int16_t> get_hit_bounds() const;

#ifdef MS_DEBUG_HITBOXES
    // Draw the current collision bounds, without sprite mirroring/interpolation.
    void draw_debug_hitbox(double viewx, double viewy) const;
#endif

    // Check if this mob is still alive.
    bool is_alive() const;

    // True when the mob's info/revive lists mobid as the form it becomes after dying.
    bool revives_into(int32_t mobid) const;
    bool is_dying() const { return dying_; }
    // The death pose has finished and is held on its last frame for the revived mob to replace.
    bool is_death_hold() const { return death_hold_; }
    bool is_death_finished() const { return dead_; }

    // 治疗术 (2301002) damages only undead monsters (Mob.wz `undead`).
    bool is_undead() const { return undead_; }

    // The HIT pose is the stagger window: a flinching mob deals no touch damage, which is
    // what lets 突进 push the mobs it struck without being knocked out of the dash.
    bool is_flinching() const { return stance_ == Stance::HIT; }

    // A reported death may still be waiting for local hits; DIE/fade/inactive mobs accept none.
    bool can_receive_hit() const;

    // Return the head position.
    Point<int16_t> get_head_position() const;

    // Return the middle of the body, which is where a thrown or shot thing is aimed. The head is
    // drawn above the sprite and is where the name, the buffs and the damage go; aiming a projectile
    // at it sends the arrow or the star over the mob instead of into it.
    Point<int16_t> get_body_position() const;

    // Clamp a world y into the current sprite: from its bottom edge up to the WZ head anchor,
    // which is where the hit flash sat before. A shooter jumping above the mob cannot push the
    // flash or the aim line off the drawn body.
    int16_t clamp_hit_y(int16_t y) const;

    // Clamp a world x into the current sprite's horizontal extent, so a spread impact point
    // stays on the drawn body instead of hanging off a narrow mob.
    int16_t clamp_hit_x(int16_t x) const;

    const MobSkill &get_move(int32_t move_id, uint8_t level);

    const MobSpecialAttack &get_move(int32_t move_id) const;

    void update_movement(int16_t type,
                         int8_t nibbles,
                         int8_t action,
                         int8_t skill,
                         int8_t skill_level,
                         int16_t option);

    void give_buff(const MobBuff &buff);

    // Stun applied by a player skill: the stun ring animation from that skill's WZ node is
    // played and the mob is held still once it has landed. Duration comes from the applied
    // status (milliseconds). Arrow Bomb's status packet arrives before its blast, so that
    // skill waits for reveal_stun() instead of showing the ring while the arrow is in flight;
    // 忍者冲击 waits for its locally predicted strike frame the same way.
    void apply_stun(int32_t duration, bool wait_for_reveal, int32_t skillid);

    // Start a stun that was waiting for its explosion. Also the fallback for status packets whose
    // blast never plays locally (e.g. another player's arrow bomb).
    void reveal_stun();

    // Clear an active stun, e.g. when the server cancels the status early.
    void cancel_stun();

    bool is_stunned() const { return stun_remaining_ > 0 && !stun_visual_pending_; }

    // Freeze applied by an ice skill: the mob is held in the flinch pose where it was caught
    // and tinted cold for the duration. Unlike stun there is no WZ ring, and a ground mob
    // frozen in mid-air keeps falling until it reaches the ground. When wait_for_damage is set
    // the status packet beat a locally predicted blow to the client; the freeze stays pending
    // until reveal_freeze() fires as that blow's damage number pops.
    void apply_freeze(int32_t duration, bool wait_for_damage);

    // Start a freeze that was waiting for its damage number. Also the fallback for statuses
    // whose matching blow never lands locally (e.g. another player's cast).
    void reveal_freeze();

    // Clear an active freeze, e.g. when the server cancels the status early.
    void cancel_freeze();

    bool is_frozen() const { return freeze_remaining_ > 0 && !freeze_pending_; }

    // Start the fire skills' red heat tint on the frame their hit animation lands, like the
    // freeze reveal. Also the fallback for burns whose matching local blow never arrives.
    void reveal_burn();

    // Start a poisoned mob's bubbles and per-second drain on the frame the applying blow's
    // hit animation lands. `move_id` is the skill that dealt the blow; a burn only accepts its
    // own fire skill, so its numbers never appear before the red tint.
    void reveal_poison(int32_t move_id);

    // Poison applied by a mist: the skill's WZ "mob" bubbles play over the monster and
    // the status value (damage per second) is shown as a damage number every second.
    // The server settles the real HP; this only mirrors the visible effect.
    void apply_poison(int32_t duration, int32_t damage, int32_t skillid);

    // Clear an active poison, e.g. when the server cancels the status.
    void cancel_poison();

    // Speed change from a player debuff (Slow, negative delta) or a mob speed buff (positive
    // delta). The value is the WZ `x` node's delta on the mob's speed stat, applied to both
    // ground and flight movement. The skill's WZ "mob" swirl, when present, loops above the
    // head for the status duration. The server owns the status; the client only mirrors its clock.
    void apply_speed_change(int16_t delta, int32_t duration, int32_t skillid);

    // Clear an active speed change, e.g. when the server cancels the status.
    void cancel_speed_change();

    // Showdown (挑衅) applied by a player attack: the applying skill's WZ "mob" card loops
    // above the monster for the status duration. The server owns the EXP/drop bonus and the
    // defence penalty; the client only mirrors the visible marker and its clock. A locally
    // predicted blow still in flight holds the marker until reveal_showdown() fires on the
    // frame its damage number lands (挑衅's cast has a long wind-up).
    void apply_showdown(int32_t duration, int32_t skillid);

    // Start a showdown marker that was waiting for its local blow.
    void reveal_showdown();

    // Activate a server aggro grant that was waiting for the locally predicted blow to land.
    void reveal_aggro();

    // Clear an active showdown, e.g. when the server cancels the status.
    void cancel_showdown();

    // 封印术 (21006) cast by a player: the skill's WZ "mob" seal mark loops above the head and
    // the mob cannot start its own skills until the server's clock runs out or cancels it.
    void apply_seal(int32_t duration, int32_t skillid);

    // Clear an active seal, e.g. when the server cancels the status.
    void cancel_seal();

    bool is_sealed() const { return seal_remaining_ > 0; }

    // 防御崩坏 (11008) cast by a player: the skill's WZ "mob" burst plays once over every hit
    // monster while the server's skill-seal status is live; the mob cannot start its own
    // skills until the status is cancelled.
    void apply_seal_skill(int32_t duration, int32_t skillid);

    // Clear an active skill-seal, e.g. when the server cancels the status.
    void cancel_seal_skill();

    bool is_skill_sealed() const { return seal_skill_remaining_ > 0; }

    // 暗影之网 (4111003) applied by a player attack: the mob is held in place (no walking,
    // hopping or active attacks) and the skill's WZ web loop (mob0) flickers over its body
    // with the one-shot mob burst played once on the frame the bind becomes visible. A
    // locally predicted blow still in flight holds the reveal until its damage number lands.
    void apply_shadow_web(int32_t duration, int32_t skillid);

    // Start a webbed mob's visuals once its local blow lands. Also the fallback for status
    // packets whose matching blow never arrives on this client.
    void reveal_shadow_web();

    // Clear the web (duration over, server cancel, or the mob died).
    void cancel_shadow_web();

    bool is_webbed() const {
        return shadow_web_remaining_ > 0 && !shadow_web_pending_;
    }

    // True while a locally predicted blow is still on its way to some mob. The status packet
    // uses this to decide whether its freeze has a local damage number to wait for.
    bool has_pending_hits() const { return !pending_hits_.empty(); }

    void use_skill(const MobSkill &skill);

    void use_attack(const MobSpecialAttack &attack);

    void use_some_attack();

    void cancel_buff(int32_t stat);

    bool has_buff() const;

    void set_mp(int32_t mp);

    int32_t get_mp() const { return mp_; }

    int32_t get_max_mp() const { return max_mp_; }

    int32_t get_attack_count() const {
        return static_cast<int32_t>(attack_stands_.size());
    }

    bool has_attack(int32_t attack_id) const {
        return attack_stands_.find(attack_id) != attack_stands_.end();
    }

    void set_flip(bool flip) { flip_ = flip; }

    bool is_flipped() const { return flip_; }

    // True when the sprite is actually drawn mirrored, i.e. noFlip mobs never are.
    bool is_mirrored() const { return flip_ && !no_flip_; }

    // World-space point at the far end of a special attack's hit range on the side the mob
    // faces, used as the impact point for attacks with no player target on this client.
    Point<int16_t> get_attack_target_point(const MobSpecialAttack &attack,
                                           bool flipped) const;

    // World-space mouth anchor of a projectile attack in the given facing.
    Point<int16_t> get_attack_start_point(const MobSpecialAttack &attack,
                                          bool flipped) const;

    // Play the starting sound/warning of an attack and queue its effect for effectAfter.
    void play_attack_use(const MobSpecialAttack &attack);

    // Queue (or immediately play) a skill's use effect after its skill entry's effectAfter.
    void play_skill_use(const MobSkill &skill);

private:
    // True while a fire skill's burn (the poison status it applies) is ticking on this mob.
    bool is_burning() const;

    // Target walk/fly speed with any active speed change folded in. The stored speeds already
    // fold the mob's (stat + 100) into pixels, so the delta is scaled by the same per-point
    // constant and the result is clamped at a standstill.
    double current_walk_speed() const;
    double current_fly_speed() const;

    // Release a pending poison reveal and put the first drain on the current frame.
    void finish_poison_pending();

    enum FlyDirection { STRAIGHT, UPWARDS, DOWNWARDS, NUM_DIRECTIONS };

    // Set the stance by byte value
    void set_stance(uint8_t stancebyte);

    // Set the stance by enum value.
    void set_stance(Stance newstance);

    // Start the death sequence. The DIE pose starts as soon as the kill is accepted; a ground mob
    // that was airborne keeps falling while that animation plays.
    void apply_death();

    // Switch to the DIE pose and play the death sound if it has not started yet.
    void start_death_pose();

    // Start the death sound once. It is triggered by the fatal blow (with the flinch) so it runs
    // with the whole death sequence instead of trailing the flinch wait before DIE begins.
    void play_die_sound();

    // Add the WZ stun-ring animation to the recurring overlay.
    void start_stun_effect();

    // Decide on the next state.
    void next_move();

    // Pick the flight direction for a wander roll, steering toward the map middle near boundaries.
    void roll_fly_wander();

    // End a Dragon Pulse slide, at the far end, a platform edge or a wall.
    void finish_push();

    // Send the current position and state to the server.
    void update_movement();

    // Calculate the hit chance
    float calculate_hitchance(int16_t leveldelta, int32_t accuracy) const;

    // Calculate the minimum damage. ignoredef is the share of the mob's defense ignored, in
    // percent points (5 means 5%).
    double calculate_mindamage(int16_t leveldelta,
                               double mindamage,
                               bool magic,
                               float ignoredef) const;

    // Calculate the maximum damage.
    double calculate_maxdamage(int16_t leveldelta,
                               double maxdamage,
                               bool magic,
                               float ignoredef) const;

    // Calculate a random damage line based on the specified values.
    std::pair<int32_t, bool> next_damage(double mindamage,
                                         double maxdamage,
                                         float hitchance,
                                         float critical,
                                         float critdamage) const;

    // Return the current 'head' position
    Point<int16_t> get_head_position(Point<int16_t> position) const;

    // Current frame's WZ lt/rb in feet-local space, mirrored like the drawn sprite.
    Rectangle<int16_t> get_local_bounds() const;

    struct SkillEntry {
        int32_t skill_id = 0;
        int32_t level = 1;
        int32_t action = 1;
        int32_t effect_after = 0;
    };

    enum class ActiveAction : uint8_t { NONE, ATTACK, SKILL };

    struct PendingUseEffect {
        bool skill = false;
        int32_t id = 0;
        uint8_t level = 0;
        int32_t delay_ms = 0;
    };

    Rectangle<int16_t> get_world_range(const Rectangle<int16_t> &local,
                                       bool mirrored) const;

    // Circle ranges, tiled type 3/4 rows and ordinary rectangles all resolve through here.
    AttackHitbox get_attack_hitbox(const MobSpecialAttack &attack,
                                   bool mirrored) const;

    bool attack_overlaps(const MobSpecialAttack &attack,
                         const Rectangle<int16_t> &target,
                         bool mirrored) const;

    void update_pending_use_effects();

    void update_active_action(bool aniend);
    void update_auto_aggro();
    bool try_start_active_action();
    bool try_start_active_skill();
    bool try_start_active_attack();
    void start_active_skill(const SkillEntry &entry, const MobSkill &skill);
    bool start_active_attack(int32_t attack_id, const MobSpecialAttack &attack);
    MobAttack build_active_attack() const;
    void apply_active_attack_impact();
    void finish_active_action();
    void cancel_active_action();

    std::map<Stance, Animation> animations_;
    std::unordered_map<int64_t, MobSkill> skills_;
    mutable std::unordered_map<int32_t, MobSpecialAttack> attacks_;
    std::unordered_map<int64_t, Animation> skill_stands_;
    std::unordered_map<int64_t, int32_t> skill_actions_;
    std::unordered_map<int32_t, Animation> attack_stands_;
    std::vector<SkillEntry> skill_entries_;
    std::unordered_map<int32_t, int32_t> attack_cooldowns_;
    std::unordered_map<int32_t, int32_t> skill_cooldowns_;
    ActiveAction active_action_ = ActiveAction::NONE;
    int32_t active_elapsed_ms_ = 0;
    int32_t active_impact_ms_ = 0;
    int32_t active_duration_ms_ = 0;
    bool active_impact_done_ = false;
    int32_t active_id_ = 0;
    int32_t active_level_ = 0;
    int32_t active_damage_ = 0;
    bool active_magic_ = false;
    bool active_has_shot_ = false;
    Point<int16_t> active_shot_start_ {};
    Point<int16_t> active_shot_target_ {};
    int16_t active_recovery_ms_ = 0;
    std::vector<PendingUseEffect> pending_use_effects_;
    int32_t max_mp_ = 0;
    int32_t mp_ = 0;
    bool has_hp_percent_ = false;
    Sprite buff_sprite_;
    int64_t buff_remaining_ = 0;
    bool buff_active_ = false;
    // Remaining stun in milliseconds. The server owns the authoritative status; this is only a
    // client-side mirror so the effect and the movement lock end together with the packet.
    int32_t stun_remaining_ = 0;
    // True between the status packet and the explosion that should reveal the effect. While set,
    // is_stunned() is false, so neither the ring nor the movement lock starts early.
    bool stun_visual_pending_ = false;
    // Upper bound on the wait, in case the matching blast never reaches this client.
    int32_t stun_visual_wait_ = 0;
    // The stun ring from the applied skill's WZ "mob" node, played as a recurring overlay.
    Animation stun_animation_;
    bool stun_has_effect_ = false;
    RecurringEffect stun_effects_;
    // Poison mirrored from the server: remaining time, damage per tick and the one-second
    // number clock. The bubbles come from the applying skill's WZ "mob" node.
    int32_t poison_remaining_ = 0;
    int32_t poison_damage_ = 0;
    int32_t poison_tick_ = 0;
    int32_t poison_skill_ = 0;
    Animation poison_animation_;
    bool poison_has_effect_ = false;
    RecurringEffect poison_effects_;
    std::list<DamageNumber> dot_numbers_;
    // Speed status mirrored from the server, like the stun/freeze clocks. The delta is a flat
    // number of speed-stat points (negative for Slow) held until the status ends.
    int32_t speed_change_remaining_ = 0;
    int16_t speed_change_ = 0;
    // The applying skill's WZ "mob" animation (21005's swirl), looped above the head while
    // the speed status is active.
    Animation speed_animation_;
    bool speed_has_effect_ = false;
    RecurringEffect speed_effects_;
    // Showdown status mirrored from the server, like the slow clock. The applying skill's
    // WZ "mob" card (挑衅's show card) loops above the head while the status is live.
    int32_t showdown_remaining_ = 0;
    Animation showdown_animation_;
    bool showdown_has_effect_ = false;
    RecurringEffect showdown_effects_;
    // True between the status packet and the local blow whose damage number should reveal
    // the marker; while set nothing is drawn and the status clock is held.
    bool showdown_pending_ = false;
    int32_t showdown_pending_wait_ = 0;
    // 封印术 status mirrored from the server, like the showdown clock. While live the mob
    // cannot start its own skills and the applying skill's WZ "mob" seal mark loops above
    // the head.
    int32_t seal_remaining_ = 0;
    Animation seal_animation_;
    bool seal_has_effect_ = false;
    RecurringEffect seal_effects_;
    // 防御崩坏 status mirrored from the server, like the seal clock. While live the mob cannot
    // start its own skills; the applying skill's WZ "mob" burst plays once when it lands.
    int32_t seal_skill_remaining_ = 0;
    // 暗影之网 status mirrored from the server, like the showdown clock. While live the mob is
    // rooted and the skill's WZ web overlays play on its body.
    int32_t shadow_web_remaining_ = 0;
    // The applying skill's WZ mob0 loop (flickering web) stays on the mob for the duration.
    Animation shadow_web_animation_;
    bool shadow_web_has_effect_ = false;
    RecurringEffect shadow_web_effects_;
    // The applying skill's WZ mob burst, played once when the web closes around the mob.
    Animation shadow_web_burst_;
    bool shadow_web_has_burst_ = false;
    // True between the status packet and the local blow whose damage number should reveal the
    // web; while set is_webbed() is false and nothing is drawn yet.
    bool shadow_web_pending_ = false;
    int32_t shadow_web_pending_wait_ = 0;
    // Remaining freeze in milliseconds, mirrored from the server's status like the stun clock.
    // While set the mob is inert: no walk drive, no hop, no wander roll and no flinch knockback.
    int32_t freeze_remaining_ = 0;
    // True between the status packet and the local damage number that should reveal the freeze.
    // While set is_frozen() is false, so the mob keeps moving until its hit number pops.
    bool freeze_pending_ = false;
    // Upper bound on the wait, in case the matching damage number never lands on this client.
    int32_t freeze_pending_wait_ = 0;
    // Strength of the cold tint, 1 while frozen and eased to 0 after the thaw so the ice does
    // not pop off in one frame.
    float freeze_tint_ = 0.0f;
    // Strength of the red heat tint while a fire skill's burn ticks. Ramps in when the hit
    // animation lands and eases out after the status ends.
    float burn_tint_ = 0.0f;
    // True between Fire Demon's status packet and the local blow whose hit animation should
    // reveal the tint; while set the mob stays uncolored. The wait is bounded in case that
    // blow never lands on this client.
    bool burn_pending_ = false;
    int32_t burn_pending_wait_ = 0;
    // True between a poison status packet and the local blow that applies it; while set the
    // bubbles and the drain number are held back so they start with the hit animation.
    bool poison_pending_ = false;
    int32_t poison_pending_wait_ = 0;
    std::string name_;
    Sound hit_sound_;
    Sound die_sound_;
    uint16_t level_;
    float speed_;
    float fly_speed_;
    uint16_t watk_;
    uint16_t matk_;
    uint16_t wdef_;
    uint16_t mdef_;
    uint16_t accuracy_;
    uint16_t avoid_;
    uint16_t knockback_;
    bool undead_;
    bool touch_damage_;
    bool no_flip_;
    bool not_attack_;
    bool first_attack_;
    bool can_move_;
    bool can_jump_;
    // Which platform end this mob is held at (+1 right, -1 left, 0 free). A hold is released
    // only once the body has retreated a full margin back inside the platform, so a downhill
    // push that keeps it against the same edge cannot re-arm the turn and make it jitter.
    int8_t edge_side_ = 0;
    bool can_fly_;
    bool can_hit_;
    bool is_boss_;
    // Set when the archive's first death frame is a pixel copy of the first flinch frame. That
    // copy exists for a hand-off straight from hit1 to die1; this client holds the flinch out
    // first, so playing the copy again would show the same pose twice.
    bool die_starts_with_hit_ = false;
    bool die_sound_played_ = false;
    // Mob ids this mob turns into after its death animation, from info/revive.
    std::vector<int32_t> revives_;
    // Death pose ended on its final frame and waits for the revived mob's spawn to take over.
    bool death_hold_ = false;
    int16_t death_hold_time_ = 0;
    // Volume for the latest blow's hurt/death voices; 0 for an attack echo from another player
    // beyond earshot, fading with distance inside it.
    float sound_volume_ = 1.0f;

    EffectLayer effects_;
    Text name_label_;
    Text level_label_;
    MobHpBar hp_bar_;
    Randomizer randomizer_;

    TimedBool show_hp_;

    std::vector<Movement> movements_;
    // Set once the server relays the controller's movement: from then on this client follows the
    // authoritative path instead of running its own wander physics, so players cannot disagree
    // about where the mob is.
    bool remote_position_ = false;
    // Latest authoritative position from the controller; the drawn position eases toward it so a
    // correction never appears as an instant teleport.
    double remote_x_ = 0.0;
    double remote_y_ = 0.0;
    // Milliseconds the current stance has been held for; a wander is picked when it runs out.
    uint16_t counter_;
    // Milliseconds since the last position stream to the server/other players.
    uint16_t sync_counter_;

    int32_t id_;
    int8_t effect_;
    int8_t team_;
    bool dying_;
    bool dead_;
    bool control_;
    bool aggro_ = false;
    // Server aggro waiting for the local blow that earned it to show its damage.
    bool aggro_pending_ = false;
    int32_t aggro_pending_wait_ = 0;
    int16_t auto_aggro_retry_ = 0;
    Stance stance_ = Stance::STAND;
    bool flip_;
    FlyDirection fly_direction_;
    float walk_force_;
    int8_t hp_percent_;
    // Current HP estimate: seeded from Mob.wz maxHP, decremented by every blow applied here
    // (local and echoed) and resynced from the server's ShowMonsterHP percent. 暗影之网's
    // damage is a share of the monster's current HP, mirroring the server's cap.
    int32_t max_hp_ = 0;
    int32_t hp_ = 0;
    bool fading_;
    bool fade_in_;
    // Set when the kill arrived while the client still had a blow coming for this mob: the flinch
    // waits for that blow, and the death animation waits for the flinch.
    bool death_pending_;
    // A ground mob killed while airborne keeps its knockback arc and falls to a foothold while the
    // DIE animation already plays. The corpse is held until that landing; the loot's origin stays
    // at the in-air kill point because it is carried by the server's drop packet, untouched here.
    bool death_falling_ = false;
    // Watchdog for a fall that never reaches a foothold: never leave a dead sprite in the air.
    int16_t death_fall_time_ = 0;
    // Set once the flinch and its sound for the blow being waited on have been played, so the
    // death doesn't add a second reaction for the same swing.
    bool hit_played_;
    // Both countdowns are in milliseconds of game time; tokens, not the estimate, gate death.
    int16_t death_wait_;
    int32_t pending_hit_;
    // Time since the queued-hit estimate ran out while tokens are still registered. An effect
    // that never arrives (for example an echo attack suppressed by an earlier kill) would
    // otherwise hold death_pending_ open forever and leave the sprite on the map.
    int16_t pending_hit_stale_ = 0;
    std::unordered_set<uint64_t> pending_hits_;
    // Dragon Pulse's carried victim: the mob stays in HIT and slides at the arrow's speed
    // toward push_target_x_ (the far end of the shot) until it arrives or is blocked.
    // 突进 sets a per-cast speed so the victims move together with the caster.
    bool pushing_ = false;
    int16_t push_target_x_ = 0;
    double push_speed_ = 0.0;
    // The attack whose flinch already knocked this mob back; its later damage lines must
    // not slide it again. Attack ids are globally unique, so no reset is needed.
    uint64_t last_knockback_attack_ = 0;
    // Milliseconds the current blow may keep driving the knockback slide. Later lines of a
    // multi-hit attack refresh the flinch but not this window, so the mob stays flinching in
    // place instead of sliding farther with every line.
    int16_t knockback_remaining_ = 0;
    // Signed px/s slide speed for the weapon-knockback shove while knockback_remaining_ runs;
    // 0 means the blow only has the plain flinch drive.
    double knockback_slide_ = 0.0;
    Linear<float> opacity_;
};
}  // namespace ms