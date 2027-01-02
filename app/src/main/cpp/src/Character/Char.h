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
#include <optional>
#include <vector>

#include "../Gameplay/Combat/DamageNumber.h"
#include "../Gameplay/MapleMap/MapObject.h"
#include "../Gameplay/Physics/CompanionFollow.h"
#include "../Graphics/EffectLayer.h"
#include "../IO/Components/ChatBalloon.h"
#include "CharEffect.h"
#include "ComboOrbs.h"
#include "EnergyCharge.h"
#include "../Graphics/RecurringEffect.h"
#include "Inventory/Weapon.h"
#include "Look/Afterimage.h"
#include "Look/CharLook.h"
#include "Look/Mount.h"
#include "Look/PetLook.h"
#include "Look/SummonLook.h"
#include "math.h"

namespace ms {
// Base for characters, e.g. the player and other clients on the same map.
class Char : public MapObject {
public:
    // Player states which determine animation and state
    // Values are used in movement packets (Add one if facing left)
    enum State : int8_t {
        WALK = 2,
        STAND = 4,
        FALL = 6,
        ALERT = 8,
        PRONE = 10,
        SWIM = 12,
        LADDER = 14,
        ROPE = 16,
        DIED = 18,
        SIT = 20
    };

    static State by_value(int8_t value) { return static_cast<State>(value); }

    // Draw look, NameTag and effects.
    void draw(double viewx, double viewy, float alpha) const override;
    // Draw the chat bubble above map content.
    void draw_chat_balloon(double viewx, double viewy, float alpha) const;
    // Draw the character's current look as a card avatar (UICharInfo). It reads look_ live,
    // so equipment changes appear without a relog; animation comes from the map look's state.
    void draw_preview(Point<int16_t> position, float alpha) const;
    // Advance the card avatar's own breathing clock, used only while the map character is
    // on a rope or ladder (the card shows an idle stand instead of the back-facing pose).
    void update_preview();
    // Update look and movements
    int8_t update(const Physics &physics) override;
    // Return the current map layer, or seven if on a ladder or rope.
    int8_t get_layer() const override;

    // Check whether the character is invincible
    virtual bool is_invincible() const;

    // 无形箭 (31005) active: basic attacks fire the skill's own ball sprite.
    virtual bool has_soul_arrow() const { return false; }

    // Post-hit flashing invincibility window in milliseconds; the player scales it by 庇护.
    virtual int32_t get_hit_invincible_ms() const;

    // Return the character's level.
    virtual uint16_t get_level() const = 0;

    // Return the character's level.
    virtual int32_t get_skilllevel(int32_t skillid) const = 0;

    // Return the character's base attacking speed.
    virtual int8_t get_integer_attackspeed() const = 0;

    // Return the attack speed as a multiplier
    float get_real_attackspeed() const;

    // Return the delay until applying an attack.
    uint16_t get_attackdelay(size_t no) const;

    // Real-time milliseconds left in the current attack action animation (stance or
    // skill action), scaled by attack speed like get_attackdelay().
    uint16_t get_attack_animation_remaining() const;

    // Set if the character sprite is mirrored (true = facing right)
    virtual void set_direction(bool flipped);

    // Change the character's state.
    virtual void set_state(State newstate);

    // Change the character's stance to an attack action.
    void attack(const std::string &action);

    // Change the character's stance to an attack stance.
    void attack(Stance::Id stance);

    // Change the character's stance to it's regular attack.
    void attack(bool degenerate);

    // Set the afterimage for an attack. sound_volume scales this attack's weapon sample; 0 keeps
    // the afterimage while silencing the swing (another player's echo beyond earshot).
    void set_afterimage(int32_t skill_id, float sound_volume = 1.0f);

    // Play this attack's weapon sound again, for a later projectile of the same swing.
    void replay_attack_sound() const;

    // Return the current afterimage.
    const Afterimage &get_afterimage() const;

    // All attacks use the physical foot position, unaffected by stance, frame or action move.
    Point<int16_t> get_attack_origin() const;

    // Display an animation as an effect with the character
    void show_attack_effect(const Animation &animation, int8_t z);

    // Same as above, shifted by a screen-space offset from the feet anchor.
    void show_attack_effect(const Animation &animation,
                            int8_t z,
                            Point<int16_t> offset);

    // Same as above at an explicit playback rate (1 = WZ frame delays); a non-positive
    // rate falls back to the character's attack speed.
    void show_attack_effect(const Animation &animation,
                            int8_t z,
                            Point<int16_t> offset,
                            float speed);

    // One-shot overlay anchored at an offset from the feet, played at the WZ frame delays
    // rather than the character's attack speed. A nonzero key restarts any earlier effect
    // carrying the same key.
    void show_effect(const Animation &animation,
                     Point<int16_t> offset,
                     int8_t z,
                     bool flip,
                     uint32_t key = 0);

    // Looping attack effect, anchored to the character until remove_attack_effect(key).
    void show_looping_attack_effect(uint32_t key,
                                    const Animation &animation,
                                    int8_t z);
    void remove_attack_effect(uint32_t key);

    // Display an animation as an effect on top of the character.
    void show_effect_id(CharEffect::Id toshow);

    // Display a recurring animation as an effect on top of the character (foreign buffs and
    // disease icons both draw here).
    void add_recurring_effect(const Animation &animation);

    // Remove a recurring animation.
    void remove_recurring_effect();

    // Turn the 影分身 silhouette on or off, fading in/out unless animate is false.
    void set_shadow_partner(bool on, bool animate = true);

    // 隐身: fade the body between opaque and the translucent stealth look.
    void set_stealth(bool on, bool animate = true);

    // 闪身: hide the character body for `vanish_ms`, then fade it in over `fade_ms`.
    void set_flash_vanish(uint16_t vanish_ms, uint16_t fade_ms = 0);

    // Morph buff (Oak Barrel 1002, Transformation 1000/1001/1003): draw the Morph art in
    // place of the character look. 0 restores the normal look. start_frame seeds the stance
    // animation so a cast can join the previous effect pose seamlessly.
    void set_morph(int32_t morph_id, int16_t start_frame = 0);
    void set_morph_paused(bool paused);
    void set_morph_offset(int16_t offset_y);

    // Whether the 影分身 silhouette is currently active for this character.
    bool has_shadow_partner() const;

    // 能量获得 (5110001): charge amount shown by the overhead gauge. 10000 (and
    // the server's internal 15000) means fully charged; 0 hides gauge and aura.
    void set_energy_charge(int16_t value);
    void clear_energy_charge();
    int16_t get_energy_charge() const;
    bool has_full_energy() const;

    // 斗气集中 (1111002): orbs drawn around the body. The buff packet's value is one
    // more than the visible orb count; set_combo_orbs also shows the central swirl when
    // the count is zero, clear_combo_orbs removes the whole display.
    void set_combo_orbs(int32_t orbs);
    void clear_combo_orbs();
    int32_t get_combo_orbs() const;
    bool has_combo_display() const;
    // Draw the status-bar energy gauge at the given top-left (HUD pass).
    void draw_energy_bar(Point<int16_t> top_left, float alpha) const;
    // The +N gain hint currently displayed beside the energy gauge (0 when idle).
    int32_t get_energy_gain_hint() const;
    float get_energy_gain_alpha() const;
    float get_energy_bar_alpha() const;

    // Display the spinning coin while the meso magnet buff is active.
    void show_magnet_effect();

    // Remove the spinning coin.
    void remove_magnet_effect();

    // Floating companions belonging to this character must share this layout. Keep the acquired
    // slot for their lifetime, pass its offset to reset/update, and release it on removal.
    CompanionFollowLayout &get_companion_layout();

    // Display the iron body skill animation.
    void show_iron_body();

    // Display damage over the characters head.
    void show_damage(int32_t damage);

    // 清掉受击留下的闪烁/硬直、受击表情和招架（警戒）姿态；回城复活后不应还带着这些。
    void clear_hit_state();

    // A skill dodge (假动作) plays its own substitution animation instead of a MISS glyph, but
    // still gets the post-hit invincibility window that paces touch damage.
    void show_dodge();

    // Pop a healed amount over the character's head, as chairs and recovery effects report it.
    void show_recovery(int32_t amount);

    // Display a chat bubble with the specified line in it.
    void speak(const std::string &line, bool party = false);

    // Change a part of the character's look.
    void change_look(MapleStat::Id stat, int32_t id);

    // Change the character's state by id.
    void set_state(uint8_t statebyte);

    // Change the character's face expression by id.
    void set_expression(int32_t expression);

    // Add a pet with the specified stats.
    void add_pet(uint8_t index,
                 int32_t iid,
                 const std::string &name,
                 int32_t uniqueid,
                 Point<int16_t> pos,
                 uint8_t stance,
                 int32_t fhid);

    // Remove a pet with the specified index and reason.
    void remove_pet(uint8_t index, bool hunger);

    // Reconcile the server's summoned slots without discarding surviving pet state.
    void reorder_pets(const std::array<int64_t, 3> &uniqueids);

    std::array<PetLook, 3> &get_pets();
    const std::array<PetLook, 3> &get_pets() const;

    // Return if the character is facing left
    bool getflip() const;
    // Return the name of this character
    std::string get_name() const;

    // Return if the char is in the Char::State::SIT state
    bool is_sitting() const;

    // The chair item (301xxxx) this character is seated on, 0 for none. Map benches sit without a
    // chair item, so the sprite is gated on this rather than on the sit state alone.
    void set_chair(int32_t itemid);

    int32_t get_chair() const;

    // Mid-swing or bracing after a hit the character is committed to the fight, so a chair is
    // refused. Callers fail silently; there is deliberately no dialog for this.
    bool can_use_chair() const;

    // Return if the char is in the Char::LADDER or Char::ROPE state.
    bool is_climbing() const;

    // Return whether the character sprite uses stances for two-handed weapons.
    bool is_twohanded() const;

    // Return the type of the currently equipped weapon.
    Weapon::Type get_weapontype() const;

    // Attach or detach the mount item drawn under/over this character (0 detaches).
    // fade_in ramps the mounted sprite (mount and rider) in from transparent.
    void set_mount(int32_t itemid, bool fade_in = false);
    // Detach at once, dropping any pending battleship dismissal.
    void clear_mount();
    // Dismiss like the cancel-buff packet: a battleship plays its effect pair and detaches
    // when effect reaches frame 5; other mounts detach immediately.
    void dismiss_mount();
    bool has_mount() const;
    const Mount &get_mount() const;
    Mount &get_mount();

    // Obtain a reference to this character's look.
    CharLook &get_look();

    // Obtain a const reference to this character's look.
    const CharLook &get_look() const;

    // Return a reference to this characters's physics.
    PhysicsObject &get_phobj();

    // Initialize character effects
    static void init();

    // Adds the look, mount and pets' textures to the scene preload set.
    void collect_textures(std::vector<const Texture *> &textures) const override;

    // Collect the textures of the shared character effects (BasicEff.img: level up, job change,
    // scroll, monster card, teleport arrival) so a map transition preloads them into the atlas.
    // They live in a static table built once at startup, so a new map wipes their offsets without
    // ever re-uploading them; an effect shown before its slot is reclaimed again draws as a white
    // box instead of its sprite.
    static void collect_char_effect_textures(std::vector<const Texture *> &textures);

    // Animation behind a CharEffect id, lazy-loaded the same way show_effect_id does it.
    // Callers that anchor the effect to the world (not to the body) draw this themselves.
    static const Animation &char_effect(CharEffect::Id id);

protected:
    Char(int32_t oid, const CharLook &look, const std::string &name);

    // Update the character's animation, spending the animation milliseconds per update that
    // get_stancespeed reports.
    bool update(const Physics &physics, float speed);

    // Where the 影分身 silhouette belongs for the current pose: behind on the ground,
    // below while climbing a rope or ladder.
    Point<int16_t> shadow_partner_target() const;

    // The stance the body wears for a state. A rider on a mount does not stride - the walk
    // cycle belongs to the mount - so a mounted walk keeps the body standing.
    Stance::Id body_stance(State st) const;

    // The milliseconds of the artwork's own timeline that one update is worth: pixels of ground
    // covered for a walk or a climb, a rate on real time for everything else.
    float get_stancespeed() const;

    CharLook look_;
    Mount mount_;
    // The card avatar's own idle-stand clock, run only while the map character climbs.
    uint8_t preview_frame_ = 0;
    uint16_t preview_elapsed_ = 0;
    std::array<PetLook, 3> pets_;
    // Recalled pets kept on screen only while their fade-out runs to zero.
    std::vector<PetLook> pet_ghosts_;
    // PetEff.img/Basic/hang: shown beside the owner instead of individual pets when more than
    // one pet rides along on a rope or ladder.
    Animation pet_hang_effect_;

    // Seeded as standing: a spawn attaches the mount before the first update reports a state,
    // and the mounted pose is read from it.
    State state_ = State::STAND;
    bool attacking_;
    bool facing_right_;
    bool shadow_partner_ = false;
    // Screen-space offset of the silhouette from the feet anchor, eased toward its target so
    // a turn (or grabbing a rope) makes the clone slide across instead of jumping there.
    float shadow_x_ = 0.0f;
    float shadow_y_ = 0.0f;
    // Remaining fade-out time in milliseconds after the buff ends. The silhouette keeps
    // drawing at a dimming opacity until this runs down, then it is gone.
    uint16_t shadow_fade_ms_ = 0;
    // Remaining fade-in time in milliseconds after the buff starts, ramping the clone from
    // transparent to fully opaque.
    uint16_t shadow_fade_in_ms_ = 0;
    bool stealth_ = false;
    float stealth_opacity_ = 1.0f;
    // Remaining body-vanish time for a flash step (0 when the body is visible).
    uint16_t flash_vanish_ms_ = 0;
    // Remaining/total fade-in time after the vanish ends.
    uint16_t flash_fade_ms_ = 0;
    uint16_t flash_fade_total_ms_ = 0;
    // Draw-side opacity while a remote character fades out after leaving the field.
    float leave_opacity_ = 1.0f;
    int32_t morph_id_ = 0;
    int16_t morph_start_frame_ = 0;
    bool morph_paused_ = false;
    int16_t morph_offset_y_ = 0;
    std::string morph_track_;
    Animation morph_anim_;
    // Remaining morph crossfade time: normal look fades out while the morph fades in.
    uint16_t morph_fade_ms_ = 0;
    // Morph art kept on screen while it fades out after the buff ends.
    Animation morph_fade_out_anim_;
    int16_t morph_fade_out_offset_y_ = 0;
    bool morph_fading_out_ = false;
    uint16_t mount_fade_ms_ = 0;
    // Battleship dismissal: effect pair is playing and the mount waits for effect frame 5.
    uint16_t mount_dismiss_ms_ = 0;
    bool mount_dismiss_pending_ = false;
    int32_t chair_itemid_ = 0;
    Animation chair_anim_;

private:
    Text name_label_;
    ChatBalloon chat_balloon_;
    EffectLayer effects_;
    RecurringEffect recurring_effects_;
    CompanionFollowLayout companion_layout_;
    SummonLook magnet_;
    Afterimage after_image_;
    TimedBool invincible_;
    // Hit brace, HIT face and damage flash. A miss leaves these alone while invincible_ still
    // paces touch damage, so a dodge shows only the MISS glyph.
    TimedBool hit_reaction_;
    TimedBool iron_body_;
    EnergyCharge energy_charge_;
    ComboOrbs combo_orbs_;
    std::list<DamageNumber> damage_numbers_;

    static EnumMap<CharEffect::Id, Animation> char_effects_;
};
}  // namespace ms