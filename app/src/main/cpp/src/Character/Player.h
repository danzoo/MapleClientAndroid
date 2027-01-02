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
#include <optional>
#include <vector>

#include "../Audio/Audio.h"
#include "../Gameplay/Combat/Skill/Skill.h"
#include "../Gameplay/MapleMap/Layer.h"
#include "../Gameplay/MapleMap/MapInfo.h"
#include "../Gameplay/Physics/Physics.h"
#include "../Gameplay/Playable.h"
#include "ActiveBuffs.h"
#include "Inventory/Inventory.h"
#include "MonsterBook.h"
#include "PassiveBuffs.h"
#include "QuestLog.h"
#include "SkillBook.h"
#include "TeleportRock.h"

namespace ms {
class Player : public Playable, public Char {
public:
    // Construct a player object from the given character entry.
    Player(const CharEntry &entry, uint8_t wid, uint8_t channel_id);

    Player();

    // Draw the player
    using Char::draw;
    void draw(Layer::Id layer, double viewx, double viewy, float alpha) const;

    // Adds the character's textures plus the death tombstone frames to the scene preload set.
    void collect_textures(std::vector<const Texture *> &textures) const override;

#ifdef MS_DEBUG_HITBOXES
    void draw_debug_hurtbox(double viewx, double viewy) const;
    // The swept body frozen at the last climb knock-off decision, green when the climb
    // survived and red when it was knocked off. Only shown for the short window after a hit.
    void draw_debug_rope_hit(double viewx, double viewy) const;
#endif

    // World-space swept body used for mob contact and terrain trap damage.
    Rectangle<int16_t> get_hurt_bounds() const;

    // Update the player's animation, physics and states.
    int8_t update(const Physics &physics) override;

    // Set flipped ignore if attacking.
    void set_direction(bool flipped) override;

    // Set state ignore if attacking.
    void set_state(State stance) override;

    // Respawn the player at the given position. waterline is the map's swimArea surface, if
    // it has one; a map with a waterline uses the FLOATING engine instead of ground physics.
    void respawn(Point<int16_t> position,
                 bool underwater,
                 std::optional<int16_t> waterline);

    // Sends a Keyaction to the player's state, to apply forces, change the
    // state and other behaviour.
    void send_action(KeyAction::Id action, bool pressed) override;

    // Recalculates the total stats from base stats, inventories and skills.
    void recalc_stats(bool equipchanged);

    // Change the equipment at the specified slot and recalculate stats.
    void change_equip(int16_t slot);

    // Use the item from the player's inventory with the given id.
    void use_item(int32_t itemid);

    // Make the given projectile stack the active ammo when it matches the equipped weapon.
    void select_projectile(int16_t slot, int32_t item_id);

    // Return if the player is attacking (a held skill charge or channel counts as busy).
    bool is_attacking() const;

    // A held skill charge roots the character like an attack does, so walking, turning and
    // posture changes wait until the key is released.
    void set_charging(bool charging);
    bool is_charging() const;

    // Hold-to-repeat skill (金属风暴 5221004): loops the skill's body action for the held
    // duration instead of playing it as a one-shot swing.
    void begin_channel(const std::string &action);
    void end_channel();
    bool is_channeling() const;

    // Keep the rope pose while running the skill's normal cast action as a movement lock.
    void begin_rope_cast(const SpecialMove &move);
    bool is_rope_casting() const;
    void clear_rope_cast();

    // Return whether the player can attack or not.
    bool can_attack() const;

    // Independent character unlocks; only waive the bow/crossbow ground rule.
    // Future proficiency/level systems supply the complete snapshot; no unlock is granted by default.
    struct BowAttackCapabilities {
        bool airborne = false;
    };
    void set_bow_attack_capabilities(BowAttackCapabilities capabilities);
    bool can_shoot_bow_in_air() const;

    // Validate the requested skill before choosing a prone/basic fallback when ignore_prone is set.
    SpecialMove::ForbidReason can_use(const SpecialMove &move, bool ignore_prone = false) const;

    // Create an attack from its skill ID (0 for basic attacks), not just the equipped weapon.
    // close selects a bow/crossbow swing before its action is chosen.
    Attack prepare_attack(int32_t skill_id, bool close = false) const;

    // 突进 (11006): dash a fixed distance in the facing direction, stopping at a wall/platform
    // edge or on the skill's natural finish without overshooting on slopes.
    void rush(int32_t distance_px);

    // 落叶斩 (4211002): flash to the struck mob; only called when the cast actually hit.
    void assaulter_blink(Point<int16_t> destination);

    // 回马 (5101002): the backward recoil on the strike frame. Covers the whole distance
    // in one tick opposite the facing direction, stopping at platform edges and walls.
    void backstep(int32_t distance_px);

    // 激退射杀 (5201006): the cast's backward recoil hop, opposite the facing direction.
    // `distance_px` is the skill level's WZ `range`; the hop height fixes the airtime.
    void recoil(int32_t distance_px);

    // 二段跳 (4111006): a second leap that only exists in the air, once per take-off.
    // Distance is the skill's WZ `x`: the ground the leap covers from a cast at the top
    // of a jump, growing with level. Combat draws its Flying ring at the cast spot.
    bool can_flash_jump() const;
    void flash_jump(int32_t distance_px);

    // Check whether the player is invincible
    bool is_invincible() const override;

    int32_t get_hit_invincible_ms() const override;

    bool has_soul_arrow() const override;

    bool is_dead() const { return state_ == Char::State::DIED; }

    // Handle an attack to the player.
    MobAttackResult damage(const MobAttack &attack);

    // Apply a buff to the player
    void give_buff(Buff buff);

    // Cancel a buff, returning the cancelled source id (0 when none was active). The caller
    // needs it to drop the matching buff-list icon, which is keyed by source rather than stat.
    int32_t cancel_buff(Buffstat::Id stat);

    // A new channel session restores authoritative buffs only after its first bright frame.
    void clear_buffs();

    // Return whether the buff is active.
    bool has_buff(Buffstat::Id stat) const;

    // Whether the 超人变形 buff (Transformation / Super Transformation) is active.
    bool is_transformed() const;

    // Whether the 超级变身 (Super Transformation) form is the active morph.
    bool is_super_transformed() const;

    // Whether the regular 超人变身 (Transformation) form is the active morph.
    bool is_normal_transformed() const;

    // Whether the battleship mount is currently out (ride buff active).
    bool is_riding_battleship() const;

    // 武装 (5221006) cast locally: the rider boards only after the summon effect has played
    // through frame 5, then the mounted sprite fades in.
    void begin_battleship_summon();

    // 橡木伪装 (5101007) cast locally: turn into the barrel only after the cast effect
    // animation has finished playing.
    void begin_oak_barrel_morph();

    // Current battleship durability from the server's 5221999 cooldown marker,
    // and the full value derived from the character level and 武装 skill level.
    int32_t get_battleship_hp() const;
    int32_t get_battleship_max_hp() const;

    // The stat value carried by the buff packet (0 when the stat is not active).
    int16_t get_buff_value(Buffstat::Id stat) const;

    // Change a skill
    void change_skill(int32_t skill_id,
                      int32_t level,
                      int32_t masterlevel,
                      int64_t expiration);

    // Apply server packet seconds; 5221999 carries battleshipHp instead.
    void add_cooldown(int32_t skill_id, int32_t seconds);

    // Check the server flag, not local display expiry.
    bool has_cooldown(int32_t skill_id) const;

    // Return the display-only remaining ratio [0, 1], or 0 for 5221999.
    float get_cooldown_scale(int32_t skill_id) const;

    // Clear all cooldowns before replacing them with a full server snapshot.
    void clear_cooldowns();

    // Change the player's level, display the "level up" effect.
    void change_level(uint16_t level);

    // Change the player's job, display the job change effect.
    void change_job(uint16_t jobid);

    // Return the character's level
    uint16_t get_level() const override;

    // Return the character's level of a skill.
    int32_t get_skilllevel(int32_t skillid) const override;

    // Return the character's attacking speed.
    int8_t get_integer_attackspeed() const override;

    // The force that drives a walk, and the speed it settles at. Both are the values named by
    // Map/Physics.img for the baseline character, put on the character's total ES_SPEED stat.
    float get_walkforce() const;

    float get_walkspeed() const;

    // A jump is one tick of force, so the force is the speed the jump leaves the ground with spread
    // over that tick. Both are scaled by the character's total ES_JUMP stat.
    float get_jumpspeed() const;

    float get_jumpforce() const;

    // Climbing a rope or a ladder. The archive has nothing to say about these, so the speed stays
    // the client's own, worked off the total ES_SPEED stat.
    float get_climbspeed() const;

    // The force that drives a flight, and the one that drives a stroke through water.
    float get_flyforce() const;

    float get_swimforce() const;

    uint8_t get_world_id() const;

    uint8_t get_channel_id() const;

    // Return whether the player is underwater
    bool is_underwater() const;

    // Return whether the map has a water surface for the player to float on
    bool is_floating() const;

    // Returns if a Keyaction is currently active.
    bool is_key_down(KeyAction::Id action) const;

    // Whether the character is actively climbing a rope or a ladder: on one, with a vertical
    // direction held. Read from the input state rather than the instantaneous vertical speed,
    // which the climb state zeroes for a rope cast, a dead-end top and the frame a climb
    // is grabbed on. Both Char::State::ROPE and LADDER use PlayerClimbState.
    bool is_active_climb() const;

    // Return a pointer to the ladder the player is on.
    std::optional<std::reference_wrapper<const Ladder>> get_ladder() const;

    // Change players position to the seat's position and stance to
    // Char::State::SIT
    void set_seat(std::optional<std::reference_wrapper<const Seat>> seat);

    // Change players x-pos to the ladder x and change stance to Char::LADDER or
    // Char::ROPE.
    void set_ladder(std::optional<std::reference_wrapper<const Ladder>> ladder);

    // Keep the character off the rope it just left for a moment.
    void set_climb_cooldown(const Ladder *exclude);

    // Whether a specific rope or ladder can be grabbed right now.
    bool can_climb(const Ladder *ladder) const;

    bool is_prone() const;

    // Lie the character down for a placement (投弹攻击): the prone pose takes over as soon
    // as the cast action ends and is released again when `millis` runs out.
    void begin_prone_cast(int32_t millis);

    // True while the placement prone still holds the character: attack input is ignored
    // instead of degenerating, so a held key cannot swing right after the plant.
    bool is_prone_cast() const;

    void set_channel_id(uint8_t ch);

    // Obtain a reference to the player's stats.
    CharStats &get_stats();

    // Obtain a reference to the player's stats.
    const CharStats &get_stats() const;

    // Obtain a reference to the player's inventory.
    Inventory &get_inventory();

    // Obtain a reference to the player's inventory.
    const Inventory &get_inventory() const;

    // Obtain a reference to the player's skills.
    SkillBook &get_skills();

    // Obtain a reference to the player's questlog.
    QuestLog &get_quests();

    // Obtain a reference to the player's telerock locations.
    TeleportRock &get_teleport_rock();

    // Obtain a reference to the player's monsterbook.
    MonsterBook &get_monsterbook();

    int32_t get_cid() const;

private:
    const Buff *find_buff(Buffstat::Id stat) const;

    // 死亡表现（仅本地玩家，其余端看不到）：角色死亡时在死亡点落下墓碑并播放 Tombstone 音效，
    // 人物变成幽灵绕墓碑缓慢飘动，直到回城重生。
    void begin_death_presentation();
    void update_death_presentation();
    void draw_death_presentation(double viewx, double viewy, float alpha) const;

    void update_rope_cast();

    // Apply/release the placement prone pose around the attack action it rides on.
    void update_prone_cast();

    // Count down the 5221006 summon effect and attach the waiting battleship when it finishes.
    void update_battleship_board();

    // Count down the 5101007 cast effect and apply the waiting barrel morph when it finishes.
    void update_oak_barrel_morph();

    // 轻羽鞋 (5201005): cap the fall speed while the buff lasts and clock the WZ `special`
    // (airborne) and one-shot `finish` (landing) runs.
    void update_wings();
    void draw_wings(double viewx, double viewy, float alpha) const;

    // Dash (5001005): loop the skill's `special` dust frames at the feet while walking.
    void update_dash_special();
    void draw_dash_special(double viewx, double viewy, float alpha) const;

    // 4211005 Meso Guard: one-shot `special` hit effect whenever damage is paid for with mesos.
    void update_meso_guard_special();
    void draw_meso_guard_special(double viewx, double viewy, float alpha) const;

    // 假动作 (40002): one-shot substitution-log `special` played when the passive dodges a hit.
    void play_shadow_shifter_special();
    void update_shadow_shifter_special();
    void draw_shadow_shifter_special(double viewx, double viewy, float alpha) const;

    // An undrawn cast look uses the same frame delays/completion as a ground cast.
    std::optional<CharLook> rope_cast_;

    CharStats stats_;
    Inventory inventory_;
    SkillBook skill_book_;
    QuestLog quest_log_;
    TeleportRock teleport_rock_;
    MonsterBook monster_book_;

    // Multiple sources may coexist per additive stat: skills stack with each other and with the
    // strongest item buff, while items of the same stat still override each other.
    std::vector<Buff> buffs_;
    ActiveBuffs active_buffs_;
    PassiveBuffs passive_buffs_;

    // Character-local state: retained on map respawn, reset by construction of a new character.
    BowAttackCapabilities bow_attack_capabilities_ {};

    using CooldownClock = std::chrono::steady_clock;
    struct Cooldown {
        int32_t seconds;
        CooldownClock::time_point started;
    };

    std::unordered_map<int32_t, Cooldown> cooldowns_;

    std::map<KeyAction::Id, bool> keys_down_;

    Movement last_move_;

    Randomizer randomizer_;

    std::optional<std::reference_wrapper<const Ladder>> ladder_;

    TimedBool climb_cooldown_;
    const Ladder *leap_exclusion_ = nullptr;

    bool underwater_;
    std::optional<int16_t> waterline_;

    // A hold-to-charge skill is being held down (Combat owns the timer).
    bool charging_ = false;

    // A hold-to-repeat skill channel is active (Combat owns the timer and shots).
    bool channeling_ = false;

    // 二段跳 has been spent since the last take-off; landing hands it back.
    bool flash_jump_used_ = false;

    // 回马 (5101002): the one-tick backward displacement still needs its speed cleared
    // once this update's physics has carried it, or the body keeps sliding with it.
    bool backstep_after_move_ = false;

    // 突进 (11006): the dash destination and travel direction. movexuntil alone only sets
    // the speed; without capping the last tick the body overshoots the mob, and clamping the
    // x afterwards on a slope leaves y off the foothold.
    bool rushing_ = false;
    bool rush_to_right_ = true;
    double rush_target_x_ = 0.0;

    // Placement prone (投弹攻击): how much longer the cast keeps the character lying down,
    // and whether the prone state currently on screen is this forced one.
    TimedBool prone_cast_;
    bool prone_cast_forced_ = false;

    // 武装 (5221006): the summon effect's frames 0..5 must play before the mount appears.
    // The delay counts the effect's own WZ milliseconds at the rate it is played back, and
    // remembers whether the server's buff packet already arrived while waiting.
    uint16_t battleship_board_delay_ = 0;
    float battleship_board_speed_ = 1.0f;
    bool battleship_board_pending_ = false;

    // 橡木伪装 (5101007): the cast effect's frames must play before the barrel morph appears.
    uint16_t oak_barrel_morph_delay_ = 0;
    float oak_barrel_morph_speed_ = 1.0f;
    int32_t oak_barrel_morph_pending_ = 0;
    uint16_t oak_barrel_tail_ms_ = 0;

    // 轻羽鞋 art comes from Skill.wz/520.img/5201005; both runs load on the first buff.
    Animation wings_special_;
    Animation wings_finish_;
    bool wings_loaded_ = false;
    bool wings_airborne_ = false;
    bool wings_finish_playing_ = false;

    // The active glide keeps the Loop sample playing on its own channel; the cast plays one
    // pass through the ordinary one-shot path.
    Sound wings_loop_sound_;
    bool wings_sound_loaded_ = false;
    uint32_t wings_loop_channel_ = 0;

    // Dash dust comes from Skill.wz/500.img/5001005/special and loads on the first walk under
    // the buff; the run restarts from frame 0 whenever the walk begins.
    Animation dash_special_;
    bool dash_special_loaded_ = false;
    bool dash_special_walking_ = false;

    // 4211005 Meso Guard's hit effect comes from Skill.wz/421.img/4211005/special and restarts
    // on every hit whose damage the buff pays for with mesos.
    Animation meso_guard_special_;
    bool meso_guard_special_loaded_ = false;
    bool meso_guard_special_playing_ = false;

    // 假动作 (40002): the substitution-log dodge from Skill.wz/4.img/40002/special, with its
    // Use sample from Sound.wz/Skill.img/40002, restarted on every dodge the passive rolls.
    Animation shadow_shifter_special_;
    Sound shadow_shifter_sound_;
    bool shadow_shifter_special_loaded_ = false;
    bool shadow_shifter_special_playing_ = false;

    // The speed the hop leaves with, the character's own run included, and whether the tick that
    // launches it is still owed. The launch tick is a ground tick, so it needs the drive that
    // cancels the ground damping at that speed or the body leaves the ground short of the hop.
    bool knockback_launch_ = false;
    double knockback_speed_ = 0.0;

    // 死亡表现的状态：墓碑从上方落下的一次性动画（末帧即墓碑落定态），变幽灵时的 Transform
    // 烟雾，以及幽灵在墓碑正上方缓慢上下飘动的计时；只影响绘制，不改 phobj_ 与服务端位置。
    Animation tomb_fall_;
    bool tomb_landed_ = false;
    uint16_t tomb_elapsed_ms_ = 0;
    Animation ghost_transform_;
    bool ghost_transform_playing_ = false;
    // 幽灵保持人物死亡前最后一刻的朝向，不一定和墓碑一致。
    bool ghost_facing_right_ = true;
    uint8_t ghost_frame_ = 0;
    uint16_t ghost_frame_elapsed_ms_ = 0;
    uint16_t ghost_hover_ms_ = 0;

    int32_t cid_;
    uint8_t wid_;
    uint8_t channel_id_;

#ifdef MS_DEBUG_HITBOXES
    // Snapshot of the hit that last ran the rope knock-off decision, so the debug overlay
    // shows the body as it was judged rather than one that follows the character around.
    std::optional<Rectangle<int16_t>> debug_rope_hit_box_;
    bool debug_rope_knockback_ = false;
    TimedBool debug_rope_hit_timer_;
#endif
};
}  // namespace ms