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

#include "../../Character/Char.h"
#include "../../Character/Job.h"
#include "../../Graphics/Animation.h"
#include "Bullet/Bullet.h"
#include "../MapleMap/Mob.h"

#include <vector>

namespace ms {
// Data-driven "meteor + ground flame" barrage described by a skill's WZ `special`
// and `tile` nodes. Every animation and timing/spacing value comes from the img, so
// another skill picks this up just by shipping the nodes - no code change needed.
struct FallingEffectData {
    std::vector<Animation> rocks;
    std::vector<Animation> flames;
    // Constant descent speed (px/sec) for each rock variant, from WZ
    // `special/<variant>/speed`. No per-meteor jitter: the same variant always
    // falls at the same speed. Different variants may fall at different speeds.
    std::vector<int32_t> rock_speeds;
    int32_t count = 0;
    int32_t start = 0;
    int32_t interval = 0;
    int32_t fall = 0;
    int32_t duration = 0;
    // Fade lengths at the two ends of the burn (WZ `fade_in` / `fade`, ms):
    // flames fade in as they land and out as they expire. 0 means no fade.
    int32_t fade_in_ms = 0;
    int32_t fade_ms = 0;
    int32_t spread_x = 0;
    // How far above the skill's lt/rb top edge the meteors start their descent
    // (WZ `special/spawn_above`), so the fall has some visible air time.
    int32_t spawn_above = 0;
    // Older WZ fall-height extra; used only as a speed fallback when a variant
    // does not carry its own `speed`.
    int32_t height_extra = 0;
    int32_t effect_distance = 0;
    // WZ `special/noTile`: a rocks-only barrage. The meteors still fall onto the
    // ground inside the blast box, but no `tile` flames are spawned or drawn.
    bool no_tile = false;
    // Sky-fall ultimates carry no `special` timer data: every `tile` animation is already a
    // complete "descend from the sky and hit the ground" sequence, so Combat spawns them on
    // the platforms inside the cast rectangle instead of at each victim.
    bool tile_barrage = false;
    // Area bursts (Explosion): the `special` animations are complete one-shot blasts with
    // no descent or ground flames. Combat scatters `count` of them across the skill's own
    // lt/rb box, `start` ms after the cast and `interval` ms apart.
    bool burst = false;
    // WZ-time offset at which the `prepare` charge-up reaches its impact frame (frame 11).
    // The caster's effect layer plays `prepare` at attack-speed rate, so Combat divides
    // this by the caster's real attack speed to line the blasts up with that frame.
    int32_t prepare_start = 0;
    // 箭雨 (3111004): `special` carries one falling arrow frame and no `tile`/flames.
    // Combat scatters `count` arrows over `x` px either side of the caster inside the
    // attack box, dropping each from `y` px up over `fall` ms and keeping it planted
    // for `duration` ms.
    bool arrow_rain = false;
    // 箭之爆发 (3211004): `special` carries one rising arrow frame with a negative `y`
    // (the height it climbs above the victim's feet). Each hit victim fires `count` arrows
    // `interval` ms apart from `start`, each emerging from the feet and shooting up `y`
    // over `fall` ms.
    bool arrow_eruption = false;

    bool valid() const {
        return !rocks.empty() && (no_tile || !flames.empty()) && count > 0
               && fall > 0 && duration > 0;
    }

    bool has_tile_barrage() const {
        return tile_barrage && !flames.empty();
    }

    bool is_burst() const {
        return burst && !rocks.empty() && count > 0;
    }

    bool is_arrow_rain() const {
        return arrow_rain && !rocks.empty() && count > 0 && fall > 0;
    }

    bool is_arrow_eruption() const {
        return arrow_eruption && !rocks.empty() && count > 0 && fall > 0
               && height_extra < 0;
    }
};

// A lobbed projectile (WZ `throw` node): instead of homing at BULLET_SPEED the shot flies
// a fixed-time parabola from the hand to the impact point, peaking `height` px above the
// straight chord at mid-flight. The throw is never aimed at an enemy: it lands `distance`
// px ahead of the caster on the floor (the uncharged throw), growing to `charged_distance`
// at a full charge so the judged area always starts just in front of the player.
struct ThrowEffectData {
    int32_t time_ms = 0;
    int32_t height = 0;
    int32_t distance = 0;
    int32_t charged_distance = 0;

    bool valid() const { return time_ms > 0; }
};

// A bomb planted on the ground (WZ `bomb` node). The cast leaves the bomb at the caster's
// feet; it rocks about its bottom edge like a roly-poly, with a period that shrinks from
// `shake_period_ms` to `shake_period_end_ms` and a maximum tilt of `shake_amp` degrees,
// and explodes `fuse_ms` after placement. `prone_ms` is how long the caster stays lying
// down for the placement. The blast itself is `blasts` extra explosions scattered over the
// lt/rb area, `blast_gap_ms` apart, on top of the one at the bomb.
struct BombData {
    int32_t fuse_ms = 0;
    int32_t prone_ms = 0;
    int32_t shake_amp = 0;
    int32_t shake_period_ms = 0;
    int32_t shake_period_end_ms = 0;
    int32_t blasts = 0;
    int32_t blast_gap_ms = 0;

    bool valid() const { return fuse_ms > 0; }
};

// Hold-to-repeat channel (金属风暴 5221004 / 暴风箭雨 3121004). The WZ `prepare`
// charge-up plays once on press, `keydown` loops for the whole firing hold (Rapid Fire's
// muzzle flash, Hurricane's winged wind aura), optional `keydown0` loops behind the
// caster (Rapid Fire's wings) and `keydownend` plays on release.
struct ChannelData {
    Animation prepare;
    Animation keydown;
    Animation keydown0;
    Animation keydownend;
    std::string action;
    int32_t prepare_ms = 0;
    int32_t shot_interval_ms = 0;
    int8_t prepare_z = 0;
    int8_t aura_z = 0;
    int8_t keydown_z = 0;
    int8_t end_z = 0;
    // Hurricane has no keydown0: its solo `keydown` loop is the wind aura.
    bool has_aura = false;
    // Rapid Fire's shots follow its muzzle-flash frames and scale with attack speed;
    // Hurricane fires on a fixed 120 ms storm cadence regardless of attack speed.
    bool shot_scaled = true;
    bool valid = false;
};

// 落叶斩 (4211002) / 一出双击 (4221007) flash trail from Effect.wz/BasicEff.img/Assaulter:
// `effect0` and `remain` stay at the cast spot as the dash afterimage, `effect` plays where
// the dash lands (for the in-place 一出双击 it plays at the cast spot too).
struct AssaulterEffectData {
    Animation effect;
    Animation effect0;
    Animation remain;
    // Playback time of the skill's own cast effect at rate 1 (一出双击's 15-frame slash);
    // 0 when the skill has no own `effect` node.
    uint32_t effect_duration_ms = 0;
    // 4221007: when the body reappears (start of effect frame 11) and how long its
    // fade-in runs (the remaining frames 11..14).
    uint32_t effect_appear_ms = 0;
    uint32_t effect_fade_ms = 0;

    bool effect_valid() const { return effect.get_dimensions().x() > 0; }

    bool valid() const {
        return effect_valid() || effect0.get_dimensions().x() > 0
               || remain.get_dimensions().x() > 0;
    }

    void collect_textures(std::vector<const Texture *> &textures) const {
        effect.collect_textures(textures);
        effect0.collect_textures(textures);
        remain.collect_textures(textures);
    }
};

// Base class for attacks and buffs
class SpecialMove {
public:
    enum ForbidReason {
        FBR_NONE,
        FBR_WEAPONTYPE,
        FBR_HPCOST,
        FBR_MPCOST,
        FBR_BULLETCOST,
        FBR_COOLDOWN,
        FBR_OTHER
    };

    virtual ~SpecialMove() = default;

    virtual void apply_useeffects(Char &user) const = 0;

    virtual void apply_actions(Char &user, Attack::Type type) const = 0;

    virtual void apply_stats(const Char &user, Attack &attack) const = 0;

    // flash says where the hit sprite is drawn. Projectile blows pin it to the point the
    // shot stopped at, so the spark appears where the projectile vanished.
    virtual void apply_hiteffects(const AttackUser &user,
                                  Mob &target,
                                  const HitFlash &flash = {}) const = 0;

    // Milliseconds after the hit effect starts until its WZ `hitAfter` impact frame, where
    // the damage number and the monster's hit reaction belong (5121001's dragon head);
    // 0 when the hit lands on the first frame.
    virtual int32_t get_hit_delay(const AttackUser &) const { return 0; }

    // The hit sprite alone, without the impact sample: for skills with a positive
    // get_hit_delay() the sprite starts on the hit frame while the sound, the flinch and
    // the damage numbers wait for the `hitAfter` frame.
    virtual void apply_hit_animation(const AttackUser &,
                                     Mob &,
                                     const HitFlash & = {}) const {}

    virtual void apply_affected_effects(Char &user) const = 0;

    // The projectile sprite this move fires: the skill's own WZ `ball` (or per-level
    // `level/<n>/ball`) when it has one, otherwise the character's equipped bullets.
    const Bullet::Sprite &get_bullet_sprite() const { return bullet_sprite_; }

    // Raw animation for non-flying uses of the same sprite (planted bomb, charge ball).
    Animation get_bullet(const Char &user, int32_t bulletid) const {
        return bullet_sprite_.animation(user, bulletid);
    }

    // Bullet id a receiving client should draw when the server echo carries projectile 0.
    // Only skills shipping their own WZ `ball` resolve one here (from the skill and the
    // skill level); plain swings and ammo-driven shots have none.
    virtual int32_t get_own_bullet(int32_t) const { return 0; }

    // Chain Lightning draws one connected bolt made of the skill's WZ `ball` variants
    // laid end to end. Only the chain skill overrides this.
    virtual std::vector<Animation> get_chain_bullets(const Char &) const {
        return {};
    }

    // Stage 1 is the big blast at the arrow's impact, stage 2 the small chain blast on
    // other mobs inside the explosion rectangle. Only the impact-centred lt/rb skills
    // (Arrow Bomb / Inferno / Blizzard) override this.
    virtual Animation get_explosion(uint8_t) const { return Animation(); }

    // Impact effects that fall from the sky and leave a burning tile on the ground.
    // Only skills with both WZ `special` and `tile` nodes return a valid payload.
    virtual FallingEffectData get_falling_effect() const { return {}; }

    // Lobbed-projectile flight (WZ `throw` node); invalid for every other skill.
    virtual ThrowEffectData get_throw_effect() const { return {}; }

    // Planted-bomb timing (WZ `bomb` node); invalid for every other skill.
    virtual BombData get_bomb() const { return {}; }

    // 金钱炸弹 (4211006): one random explosion burst from the skill's `hit` variants, drawn
    // where an exploded meso lay on the ground. Invalid for every other skill.
    virtual Animation get_meso_explosion_burst() const { return Animation(); }

    // 落叶斩 (4211002) / 一出双击 (4221007) flash trail authored in
    // Effect.wz/BasicEff.img/Assaulter; invalid for every other skill.
    virtual AssaulterEffectData get_assaulter_effect() const { return {}; }

    // WZ-time offset from the cast until the skill's impact visuals start (the screen shake
    // fires on that frame); 0 for moves that shake on their action's hit frame instead.
    virtual int32_t get_shake_delay() const { return 0; }

    // WZ-time offsets where a muzzle-flash cast effect starts each shot (one flash frame
    // per bullet, e.g. 双弹射击 / 三连射杀). Empty when the effect is not such a sequence.
    virtual const std::vector<uint16_t> &get_muzzle_times() const {
        static const std::vector<uint16_t> empty;
        return empty;
    }

    // One-shot cast effects that stay on the map where the cast happened instead of
    // riding the caster (5111006 碎石乱击's shockwave trails). Combat plays them itself at
    // the cast position; every other move leaves this empty and uses apply_useeffects.
    virtual const std::vector<Animation> &get_anchored_use_effects() const {
        static const std::vector<Animation> empty;
        return empty;
    }

    // The impact sample on its own, for blows that resolve without a mob (a bomb blast
    // that caught nothing still has to be heard). volume scales it by distance.
    virtual void play_impact_sound(float = 1.0f) const {}

    // Start a fresh hit-sample budget (the hit sample plays at most four times per
    // settlement). Casts reset it through play_use; a planted bomb settles long after
    // its cast and resets at the blast instead.
    virtual void reset_hit_budget() const {}

    virtual bool is_attack() const = 0;

    virtual bool is_skill() const = 0;

    virtual int32_t get_id() const = 0;

    // Hold-to-charge attacks (WZ `keydown` with prepare/time 0 plus a `charge` node):
    // Combat charges them while the key is held and casts them on the release.
    virtual bool is_charge_skill() const { return false; }

    // Milliseconds of holding that make a full charge (0 when the move does not charge).
    virtual int32_t get_charge_time() const { return 0; }

    // Hold-to-repeat channel data; nullptr for every other move.
    virtual const ChannelData *get_channel() const { return nullptr; }

    // Start/stop the hold-to-repeat channel's repeating Use sound. Ordinary moves keep
    // the one-shot cast sound; channel skills loop it until the key is released.
    virtual void apply_channel_useeffects(Char &user) const {
        apply_useeffects(user);
    }

    // Hold audio starts when the channel's first shot actually leaves, not during prepare.
    virtual void start_channel_sound() const {}

    virtual void update_channel_useeffects(uint16_t) const {}

    virtual void stop_channel_useeffects() const {}

    virtual ForbidReason can_use(int32_t level,
                                 Weapon::Type weapon,
                                 const Job &job,
                                 uint16_t hp,
                                 uint16_t mp,
                                 uint16_t bullets) const = 0;

protected:
    // Resolved once when the move is parsed: the skill's own WZ sprite or the equipped
    // bullet fallback. Kept here so every projectile of the move starts from the same source.
    Bullet::Sprite bullet_sprite_;
};
}  // namespace ms