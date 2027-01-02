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

#include <vector>

#include "../../Audio/Audio.h"
#include "../../Net/Login.h"
#include "../../Template/Interpolated.h"
#include "../../Template/Rectangle.h"
#include "../../Util/Randomizer.h"
#include "../../Util/TimedBool.h"
#include "Body.h"
#include "CharEquips.h"
#include "Face.h"
#include "Hair.h"

namespace ms {
// How long an emote expression stays on the face before reverting to the default one.
constexpr uint16_t EMOTE_EXPRESSION_DURATION = 5000;

class CharLook {
public:
    CharLook(const LookEntry &entry);

    CharLook();

    void reset();

    // force_flip fixes the figure facing right regardless of facing or per-frame action flip,
    // used by fixed-orientation previews such as the character info card.
    void draw(const DrawArgument &args, float alpha, bool force_flip = false) const;

    void draw(Point<int16_t> pos,
              bool flip,
              Stance::Id stance,
              Expression::Id expression) const;

    // Static pose draw with an explicit stance frame, for callers that run their own
    // animation clock (the card avatar's breathing stand while the map character climbs).
    void draw(Point<int16_t> pos,
              bool flip,
              Stance::Id stance,
              Expression::Id expression,
              uint8_t frame) const;

    // 死亡幽灵：幽灵身体（Body 的 ghoststand/ghostwalk 帧）配上角色自己的完整头部贴图
    // （头、脸、头发、帽子、头饰/耳饰），头部按站立姿态的图层顺序画在幽灵身体脖子位置。
    void draw_ghost(Point<int16_t> position,
                    bool flipped,
                    const Body::GhostFrame &ghost,
                    Expression::Id expression,
                    uint8_t expframe,
                    float opacity) const;

    void collect_textures(std::vector<const Texture *> &textures) const;

    bool update(uint16_t timestep);

    void set_hair(int32_t hairid);

    void set_body(int32_t skinid);

    void set_ear(uint8_t ear);

    void set_face(int32_t faceid);

    void add_equip(int32_t equipid);
    void add_default_equip(int32_t equipid);
    void remove_equip(EquipSlot::Id slot);

    void attack(bool degenerate);

    void attack(Stance::Id stance);

    // Arms the weapon sound queued by attack() to fire once the stance reaches this frame.
    // sound_volume scales the sample; 0 silently drops it (spells with their own skill sound,
    // or another player's swing beyond earshot).
    void set_attack_sound_frame(uint8_t frame, float sound_volume = 1.0f);

    // Play the weapon sound armed by the current attack again, for a later projectile of the
    // same swing (e.g. Double Throw's second star).
    void replay_attack_sound() const;

    void set_stance(Stance::Id stance);

    // Hide the equipped weapon. The weapon would otherwise hang across the mount under the
    // seated riding pose.
    void set_weapon_hidden(bool hidden);

    // Show the rider in the riding pose ("sit") even while an action clock runs.
    // The battleship plays every cast action itself, so the rider's body stays
    // still while the internal action timing keeps driving attack delays and the
    // ship's matching action.
    void set_pose_pinned(bool pinned);

    void set_expression(Expression::Id expression);

    // Show an emote expression for EMOTE_EXPRESSION_DURATION, looping its animation cycle.
    void set_emote(Expression::Id emote);

    void set_action(const std::string &action);

    // Run a body action as a persistent looping pose (hold-to-repeat skills). The action
    // restarts on its first frame instead of finishing until stop_looping_action() is called.
    void set_looping_action(const std::string &action);
    void stop_looping_action();

    // Drop any action playing right now (one-shot attack or looping pose) so the next
    // set_stance takes over instead of being ignored while an action owns the look.
    void clear_action();

    // The body action currently playing, empty for ordinary stances. The mount
    // reads it so cannon/torpedo and the other rider actions stay in step.
    const std::string &get_action() const;

    void set_direction(bool mirrored);

    bool get_direction() const;

    void set_alerted(int64_t millis);

    bool get_alerted() const;

    bool is_twohanded(Stance::Id stance) const;

    uint16_t get_attackdelay(size_t no, uint8_t first_frame) const;

    // Remaining WZ-time of the current action or stance cycle, from the pose's current
    // frame/elapsed clock until it wraps back to frame 0. Used to hold follow-up visuals
    // until an attack animation (e.g. 箭雨's shot) has finished playing.
    uint16_t get_pose_remaining_delay() const;

    // The current pose's navel offset from the foot anchor (WZ map/navel),
    // used to seat the rider on a mount's own map/navel point.
    Point<int16_t> get_navel() const;

    // The stance frame delay and the ping-pong next frame, public for a caller running its
    // own animation clock on a static pose (see the frame-taking draw overload).
    uint16_t get_delay(Stance::Id stance, uint8_t frame) const;

    uint8_t getnextframe(Stance::Id stance, uint8_t frame);

    uint8_t get_frame() const;

    Stance::Id get_stance() const;

    // 当前表情与表情帧，死亡幽灵画脸时沿用（这样死后也能做表情）。
    Expression::Id get_expression() const;
    uint8_t get_expression_frame() const;

    int32_t get_body_height() const;

    const Body *get_body() const;

    const Hair *get_hair() const;

    const Face *get_face() const;

    const CharEquips &get_equips() const;

    // Close-range switching box: candidate afterimage intersection relative to the physical
    // foot origin, facing left. This is not a replacement for the IMG melee damage box.
    Rectangle<int16_t> get_degenerate_range() const;

    // Initialize drawinfo
    static void init();

private:
    void updatetwohanded();

    void apply_expression(Expression::Id expression);

    void draw(const DrawArgument &args,
              Stance::Id interstance,
              Expression::Id interexp,
              uint8_t interframe,
              uint8_t interfcframe) const;

    // 只画角色头部相关的图层（头、脸、头发、帽子/头饰/耳饰），按普通绘制的图层顺序。
    void draw_head_assembly(const DrawArgument &args,
                            Stance::Id stance,
                            Expression::Id expression,
                            uint8_t frame,
                            uint8_t expframe) const;

    Stance::Id getattackstance(uint8_t attack, bool degenerate) const;

    Nominal<Stance::Id> stance_;
    Nominal<uint8_t> st_frame_;
    uint16_t st_elapsed_;
    // Direction the idle stand walks its frames in: it breathes back and forth (0,1,2,1,0,…)
    // rather than wrapping, so the step flips at each end of the run.
    int8_t stand_step_ = 1;
    bool pose_pinned_ = false;
    bool weapon_hidden_ = false;
    bool loop_action_ = false;

    Nominal<Expression::Id> expression_;
    Nominal<uint8_t> exp_frame_;
    uint16_t exp_elapsed_;
    uint16_t exp_hold_ = 0;
    uint8_t blink_repeats_ = 0;

    bool flip_;

    const BodyAction *action_;
    std::string actionstr_;
    uint8_t actframe_;
    // The current action frame's pose is picked through `stance_`/`st_frame_` with the frame's
    // threshold, so its offset and rotation must follow the same before/now split; reading them
    // straight from `action_` would draw the previous pose with the next frame's transform for
    // part of the transition tick and make the flip flicker.
    Nominal<Point<int16_t>> action_move_;
    Nominal<int16_t> action_rotate_;
    Nominal<bool> action_flip_;

    Sound attack_sound_;
    uint8_t attack_sound_frame_;
    bool attack_sound_pending_;
    float attack_sound_volume_;

    const Body *body_;
    const Hair *hair_;
    const Face *face_;
    CharEquips equips_;

    Randomizer randomizer_;
    TimedBool alerted_;
    int32_t skin_id_ = 0;
    uint8_t ear_ = 0;

    static BodyDrawInfo draw_info_;
    static std::unordered_map<int32_t, Hair> hair_styles_;
    static std::unordered_map<int32_t, Face> face_types_;
    static std::unordered_map<int32_t, Body> body_types_;
};
}  // namespace ms