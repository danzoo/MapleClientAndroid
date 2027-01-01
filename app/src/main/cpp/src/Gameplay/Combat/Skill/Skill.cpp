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
#include "Skill.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include <imgwz/wz.hpp>

#include "../../../Character/SkillId.h"
#include "../../../Character/SkillLookup.h"
#include "../../../Constants.h"
#include "../../../Data/SkillData.h"
#include "../../Stage.h"
#include "StringHandling.h"

namespace ms {
namespace {
// Hurricane's storm cadence: one arrow every 120 ms (8.33 shots/s), a fixed value the
// original client does not scale with attack speed.
constexpr int32_t HURRICANE_SHOT_INTERVAL_MS = 120;

// Traverse only the custom afterimage subtree, not effect/hit animations.
// UOL nodes can share an ancestor's child records; visit each node identity only once.
bool has_rectangle(const img::node &node) {
    std::vector<img::node> pending { node };
    std::vector<img::node> visited;
    while (!pending.empty()) {
        const img::node current = pending.back();
        pending.pop_back();
        if (!current || std::find(visited.begin(), visited.end(), current) != visited.end()) {
            continue;
        }
        visited.push_back(current);
        if (static_cast<bool>(current["lt"]) || static_cast<bool>(current["rb"])) {
            return true;
        }
        for (const img::node &child : current) {
            pending.push_back(child);
        }
    }
    return false;
}

// A cast effect shaped [blank, (flash, residual)*, blank] with each flash canvas larger
// than the residual after it is one muzzle flash per bullet: return each flash frame's
// start time on the effect's WZ timeline. Anything else returns empty.
std::vector<uint16_t> muzzle_flash_times(const img::node &effect) {
    std::vector<img::node> frames;

    for (const img::node &sub : effect) {
        if (sub.data_type() == img::node::type::bitmap) {
            frames.push_back(sub);
        }
    }

    std::sort(frames.begin(), frames.end(),
              [](const img::node &left, const img::node &right) {
                  return string_conversion::or_default<int16_t>(left.name(), -1)
                         < string_conversion::or_default<int16_t>(right.name(), -1);
              });

    auto blank = [](const img::node &frame) {
        const auto bitmap = frame.get_bitmap();
        return bitmap.width() <= 1 && bitmap.height() <= 1;
    };
    auto delay_of = [](const img::node &frame) {
        auto delay = frame["delay"].get_integer(0);
        return static_cast<uint32_t>(delay == 0 ? 100 : delay);
    };

    if (frames.size() < 4 || !blank(frames.front()) || !blank(frames.back())) {
        return {};
    }

    const size_t middle = frames.size() - 2;

    if (middle % 2 != 0) {
        return {};
    }

    std::vector<uint16_t> times;
    uint32_t elapsed = 0;

    for (size_t i = 0; i < frames.size(); i++) {
        if (i % 2 == 1 && i < middle + 1) {
            const auto flash = frames[i].get_bitmap();
            const auto residual = frames[i + 1].get_bitmap();

            if (blank(frames[i]) || blank(frames[i + 1])
                || flash.width() * flash.height()
                       <= residual.width() * residual.height()) {
                return {};
            }

            times.push_back(static_cast<uint16_t>(elapsed));
        }

        elapsed += delay_of(frames[i]);
    }

    return times;
}
}  // namespace

Skill::Skill(int32_t id) : skill_id_(id), hit_on_mob_(false) {
    const SkillData &data = SkillData::get(skill_id_);
    hit_on_mob_ = data.is_hit_on_mob();

    std::string strid;

    strid = skill_lookup::string_id(skill_id_);

    img::node src = img::wz::skill[skill_lookup::img_name(skill_id_)]["skill"][strid];

    // A `keydown` node with no prepare timer marks a hold-to-charge skill (Big Bang,
    // Corkscrew Blow, Grenade); Hurricane / Rapid Fire carry one too, but their prepare
    // timer turns them into hold-to-repeat instead. Only a `charge` node adds the actual
    // hold here: `time` in milliseconds and the fully charged lt/rb rectangle.
    if (src["keydown"].size() > 0 && src["prepare"]["time"].get_integer(0) <= 0) {
        charge_time_ = static_cast<int32_t>(src["charge"]["time"].get_integer(0));

        if (charge_time_ > 0) {
            charge_skill_ = true;
            charge_range_ = Rectangle<int16_t>(src["charge"]["lt"], src["charge"]["rb"]);
        }
    }

    // Hold-to-repeat (金属风暴 5221004 / 暴风箭雨 3121004): `prepare` plays once on
    // press, `keydown` loops while the key is held, optional `keydown0` loops behind the
    // caster, and `keydownend` plays on release.
    if (SkillId::is_hold_repeat_skill(skill_id_)) {
        img::node keydown = src["keydown"];
        img::node keydown0 = src["keydown0"];
        img::node keydownend = src["keydownend"];

        if (keydown.size() > 0 && keydownend.size() > 0) {
            channel_.prepare = Animation(src["prepare"]);
            channel_.keydown = Animation(keydown);
            channel_.has_aura = keydown0.size() > 0;
            if (channel_.has_aura) {
                channel_.keydown0 = Animation(keydown0);
            }
            channel_.keydownend = Animation(keydownend);

            img::node action_node = src["prepare"]["action"];
            if (action_node.data_type() == img::node::type::string) {
                channel_.action = std::string(action_node);
            }

            channel_.prepare_ms =
                static_cast<int32_t>(src["prepare"]["time"].get_integer(0));
            if (channel_.prepare_ms <= 0) {
                channel_.prepare_ms =
                    static_cast<int32_t>(channel_.prepare.get_total_delay());
            }

            if (skill_id_ == SkillId::HURRICANE) {
                channel_.shot_interval_ms = HURRICANE_SHOT_INTERVAL_MS;
                channel_.shot_scaled = false;
            } else {
                // Rapid Fire's 8-frame keydown loop holds two equal 4-frame muzzle
                // bursts, one shot per burst; WZ time scales with attack speed.
                const int32_t loop_ms =
                    static_cast<int32_t>(channel_.keydown.get_total_delay());
                channel_.shot_interval_ms = loop_ms / 2;
                channel_.shot_scaled = true;
            }

            channel_.prepare_z =
                static_cast<int8_t>(src["prepare"]["z"].get_integer(0));
            channel_.aura_z =
                static_cast<int8_t>(keydown0["z"].get_integer(0));
            channel_.keydown_z =
                static_cast<int8_t>(keydown["z"].get_integer(0));
            channel_.end_z =
                static_cast<int8_t>(keydownend["z"].get_integer(0));
            channel_.valid = channel_.prepare_ms > 0
                             && channel_.shot_interval_ms > 0;
        }
    }

    // Lobbed projectile (Grenade): the WZ `throw` node turns the shot into a fixed-time
    // parabola from the hand to a landing point ahead, instead of a homing shot. The base
    // distance is the uncharged throw; `charge/distance` is the full-charge one.
    throw_effect_.time_ms = static_cast<int32_t>(src["throw"]["time"].get_integer(0));
    throw_effect_.height = static_cast<int32_t>(src["throw"]["height"].get_integer(0));
    throw_effect_.distance = static_cast<int32_t>(src["throw"]["distance"].get_integer(0));
    throw_effect_.charged_distance =
        static_cast<int32_t>(src["charge"]["distance"].get_integer(0));

    bomb_.fuse_ms = static_cast<int32_t>(src["bomb"]["fuse"].get_integer(0));
    bomb_.prone_ms = static_cast<int32_t>(src["bomb"]["prone"].get_integer(0));
    bomb_.shake_amp = static_cast<int32_t>(src["bomb"]["amp"].get_integer(0));
    bomb_.shake_period_ms =
        static_cast<int32_t>(src["bomb"]["periodStart"].get_integer(0));
    bomb_.shake_period_end_ms =
        static_cast<int32_t>(src["bomb"]["periodEnd"].get_integer(0));
    bomb_.blasts = static_cast<int32_t>(src["bomb"]["blasts"].get_integer(0));
    bomb_.blast_gap_ms =
        static_cast<int32_t>(src["bomb"]["blastGap"].get_integer(0));

    if (skill_id_ == SkillId::ASSAULTER || skill_id_ == SkillId::BOOMERANG_STEP) {
        img::node assaulter = img::wz::effect["BasicEff.img"]["Assaulter"];

        if (assaulter.size() > 0) {
            assaulter_effect_.effect = Animation(assaulter["effect"]);
            assaulter_effect_.effect0 = Animation(assaulter["effect0"]);
            assaulter_effect_.remain = Animation(assaulter["remain"]);
        }

        const Animation cast_effect(src["effect"]);
        assaulter_effect_.effect_duration_ms = cast_effect.get_total_delay();

        if (skill_id_ == SkillId::BOOMERANG_STEP) {
            // The character reappears when the slash reaches frame 11; the body then
            // fades in over the remaining frames.
            uint32_t appear = 0;
            for (int16_t frame = 0; frame < 11; ++frame) {
                appear += cast_effect.get_delay(frame);
            }
            assaulter_effect_.effect_appear_ms = appear;
            assaulter_effect_.effect_fade_ms =
                assaulter_effect_.effect_duration_ms - appear;
        }
    }

    knockback_multiplier_ = static_cast<uint8_t>(
        std::max<int32_t>(1, src["knockback"].get_integer(1)));

    // Node existence, not vector values or range emptiness, protects explicit rectangles.
    preserve_rectangular_range_ = static_cast<bool>(src["lt"])
                                  || static_cast<bool>(src["rb"])
                                  || (!SkillId::bow_melee(skill_id_)
                                      && has_rectangle(src["afterimage"]));
    for (const img::node &level : src["level"]) {
        if (static_cast<bool>(level["lt"]) || static_cast<bool>(level["rb"])) {
            preserve_rectangular_range_ = true;
            break;
        }
    }

    if (static_cast<bool>(src["effect_ship"]["lt"])
        && static_cast<bool>(src["effect_ship"]["rb"])) {
        ship_range_ = Rectangle<int16_t>(src["effect_ship"]);
    }

    projectile_ = true;
    over_regular_ = false;

    sound_ = std::make_unique<SingleSkillSound>(strid);

    bool has_affected_effect = src["affected"].size() > 0;
    bool by_level_effect = src["CharLevel"]["10"]["effect"].size() > 0;
    bool multi_effect = src["effect0"].size() > 0;

    if (has_affected_effect) {
        affected_effects_ = std::make_unique<SingleAffectedEffect>(src["affected"]);
    } else if (skill_id_ == SkillId::DRAGON_BLOOD && src["special"].size() > 0) {
        // 龙之血 has no `affected` node; its `special` is the periodic drain pulse the
        // server triggers with a buff-effect packet every 4 seconds.
        affected_effects_ = std::make_unique<SingleAffectedEffect>(src["special"]);
    } else {
        affected_effects_ = std::make_unique<NoAffectedEffect>();
    }

    if (by_level_effect) {
        use_effect_ = std::make_unique<ByLevelUseEffect>(src);
    } else if (multi_effect) {
        use_effect_ = std::make_unique<MultiUseEffect>(src);
    } else {
        bool is_animation =
            src["effect"]["0"].data_type() == img::node::type::bitmap;
        bool has_effect1 = src["effect"]["1"].size() > 0;

        if (skill_id_ == SkillId::COMBO) {
            use_effect_ = std::make_unique<ComboUseEffect>(src);
        } else if (skill_id_ == SkillId::SACRIFICE) {
            use_effect_ = std::make_unique<SacrificeUseEffect>(src);
        } else if (is_animation) {
            use_effect_ = std::make_unique<SingleUseEffect>(src);
        } else if (has_effect1) {
            use_effect_ = std::make_unique<TwoHandedUseEffect>(src);
        } else {
            switch (skill_id_) {
                case SkillId::IRON_BODY:
                case SkillId::MAGIC_ARMOR:
                    use_effect_ = std::make_unique<IronBodyUseEffect>();
                    break;
                default: use_effect_ = std::make_unique<NoUseEffect>(); break;
            }
        }
    }

    bool by_level_hit = src["CharLevel"]["10"]["hit"].size() > 0;
    bool by_skill_level_hit = src["level"]["1"]["hit"].size() > 0;
    bool has_hit0 = src["hit"]["0"].size() > 0;
    bool has_hit1 = src["hit"]["1"].size() > 0;

    if (skill_id_ == SkillId::BAND_OF_THIEVES && has_hit0
        && src["hit"]["1"].size() > 0) {
        hit_effect_ = std::make_unique<BandOfThievesHitEffect>(src);
    } else if (skill_id_ == SkillId::MESO_EXPLOSION && has_hit0) {
        hit_effect_ = std::make_unique<MesoExplosionHitEffect>(src);
    } else if (skill_id_ == SkillId::BARRAGE && has_hit0
        && src["hit0"]["0"].size() > 0 && src["hit1"]["0"].size() > 0) {
        hit_effect_ = std::make_unique<BarrageHitEffect>(src);
    } else if (by_level_hit) {
        if (has_hit0 && has_hit1) {
            hit_effect_ = std::make_unique<ByLevelTwoHandedHitEffect>(src);
        } else {
            hit_effect_ = std::make_unique<ByLevelHitEffect>(src);
        }
    } else if (by_skill_level_hit) {
        hit_effect_ = std::make_unique<BySkillLevelHitEffect>(src);
    } else if (has_hit0 && has_hit1) {
        hit_effect_ = std::make_unique<TwoHandedHitEffect>(src);
    } else if (has_hit0) {
        hit_effect_ = std::make_unique<SingleHitEffect>(src);
    } else {
        hit_effect_ = std::make_unique<NoHitEffect>();
    }

    if (SkillId::is_ltrb_blast(skill_id_) && has_hit0 && !hit_on_mob_) {
        // Standard two-stage layout (Grenade): special/0 is the big blast, special/1 the
        // small one, and hit/0 stays the per-mob hit animation played on every victim.
        const bool staged_special = static_cast<bool>(src["special"]["0"]["0"]);

        if (staged_special) {
            explosion_big_ = Animation(src["special"]["0"]);
            explosion_small_ = src["special"]["1"].size() > 0
                                   ? Animation(src["special"]["1"])
                                   : explosion_big_;
        } else {
            // For the other impact-centred lt/rb skills the game's hit/0 is a blast drawn at
            // the arrow's landing point, not a per-mob hit animation. Combat spawns these at
            // world positions, so the generic per-mob hit effect must not also fire. Arrow
            // Bomb ships a second, smaller hit/1 for the chain blasts; Inferno/Blizzard only
            // have hit/0, so both stages reuse that animation. Skills with WZ `hitOnMob` keep
            // the normal per-mob hit effect instead.
            hit_effect_ = std::make_unique<NoHitEffect>();
            const bool plain_special_blast = src["special"].size() > 0
                                             && src["special"]["count"].get_integer(0) == 0
                                             && src["special"]["fall"].get_integer(0) == 0;
            explosion_big_ = plain_special_blast ? Animation(src["special"])
                                                 : Animation(src["hit"]["0"]);
            explosion_small_ = has_hit1 ? Animation(src["hit"]["1"])
                                        : Animation(src["hit"]["0"]);
        }
    }

    bool has_action0 = src["action"]["0"].data_type() == img::node::type::string;
    bool has_action1 = src["action"]["1"].data_type() == img::node::type::string;

    if (has_action0 && has_action1) {
        action_ = std::make_unique<TwoHandedAction>(src);
    } else if (has_action0) {
        action_ = std::make_unique<SingleAction>(src);
    } else if (data.is_attack()) {
        bool by_level =
            src["level"]["1"]["action"].data_type() == img::node::type::string;

        if (by_level) {
            action_ = std::make_unique<ByLevelAction>(src, skill_id_);
        } else {
            action_ = std::make_unique<RegularAction>();
            over_regular_ = true;
        }
    } else {
        action_ = std::make_unique<NoAction>();
    }

    bullet_sprite_ = Bullet::Sprite::from_skill(src, skill_id_);
    if (!bullet_sprite_.is_skill_sprite()) {
        projectile_ = false;
    }

    muzzle_times_ = muzzle_flash_times(src["effect"]);

    if (skill_id_ == SkillId::SHOCKWAVE) {
        // The five MultiUseEffect trails outlive the shockwave action by about a second:
        // once the action releases the caster they used to be drawn with the character and
        // follow any step he takes. Spawn them on the map at the cast position instead.
        img::node anchored = src["effect"];

        for (int32_t no = 0; anchored; ++no) {
            anchored_use_effects_.emplace_back(anchored);
            anchored = src["effect" + std::to_string(no)];
        }

        use_effect_ = std::make_unique<NoUseEffect>();
    }

    if (SkillId::is_aerial_strike(skill_id_)) {
        // The bombing run's `effect1` leads with a blank frame while the ship makes its pass;
        // the blasts start on the next frame. Remember that WZ-time offset so Combat's screen
        // shake lands together with them.
        shake_delay_ = static_cast<int32_t>(
            Animation(src["effect1"]).get_delay(0));
    }

    // Chain Lightning's `ball` node is not a frame list: ball/0,1,2 are three complete
    // animations for the individual hops between victims. Read each one as a variant.
    if (SkillId::is_chain_lightning(skill_id_)) {
        std::vector<std::pair<int32_t, Animation>> variants;

        for (const auto &sub : src["ball"]) {
            if (sub.data_type() == img::node::type::bitmap || sub.size() == 0) {
                continue;
            }
            variants.emplace_back(
                string_conversion::or_zero<int32_t>(sub.name()), Animation(sub));
        }

        std::sort(variants.begin(), variants.end(),
                  [](const auto &left, const auto &right) {
                      return left.first < right.first;
                  });
        for (auto &variant : variants) {
            chain_bullets_.push_back(std::move(variant.second));
        }
    }

    // The img's `special` / `tile` subtrees describe a sky-falling barrage: several
    // meteor animations drop onto the impact point and leave looping ground flames.
    // Read them generically so any skill shipping these nodes gets the effect without
    // a code change. `valid()` filters out skills whose special node is only a plain
    // projectile animation (no timing params) or that have no tile flames at all.
    img::node special = src["special"];
    img::node tile = src["tile"];

    for (const auto &sub : special) {
        if (sub.size() > 0) {
            falling_effect_.rock_speeds.push_back(
                static_cast<int32_t>(sub["speed"].get_integer(0)));
            falling_effect_.rocks.emplace_back(sub);
        }
    }
    for (const auto &sub : tile) {
        if (sub.size() > 0) {
            falling_effect_.flames.emplace_back(sub);
        }
    }

    falling_effect_.count = static_cast<int32_t>(special["count"].get_integer(0));
    falling_effect_.start = static_cast<int32_t>(special["start"].get_integer(0));
    falling_effect_.interval = static_cast<int32_t>(special["interval"].get_integer(0));
    falling_effect_.fall = static_cast<int32_t>(special["fall"].get_integer(0));
    falling_effect_.duration = static_cast<int32_t>(special["duration"].get_integer(0));
    falling_effect_.fade_in_ms =
        static_cast<int32_t>(special["fade_in"].get_integer(0));
    falling_effect_.fade_ms = static_cast<int32_t>(special["fade"].get_integer(0));
    falling_effect_.spread_x = static_cast<int32_t>(special["x"].get_integer(0));
    falling_effect_.spawn_above =
        static_cast<int32_t>(special["spawn_above"].get_integer(0));
    falling_effect_.height_extra = static_cast<int32_t>(special["y"].get_integer(0));
    falling_effect_.effect_distance =
        static_cast<int32_t>(tile["effectDistance"].get_integer(0));
    falling_effect_.no_tile = special["noTile"].get_bool();
    falling_effect_.tile_barrage =
        SkillId::is_sky_fall_barrage(skill_id_) && !falling_effect_.flames.empty();
    // Explosion-style area bursts: the special variants are complete one-shot blasts
    // (no `fall`, `x`/`y` spread or `tile` flames), repeated `count` times across the
    // skill's own lt/rb box. The cast itself is the `prepare` charge-up; the generic
    // `effect` pillar is not part of this skill's visuals.
    falling_effect_.burst =
        !falling_effect_.rocks.empty() && falling_effect_.count > 0
        && falling_effect_.duration > 0 && falling_effect_.fall <= 0
        && falling_effect_.flames.empty();
    // 箭雨 (3111004): the same `special` timing params drive a pure arrow shower;
    // there is no `tile` flame subtree, so it cannot use the meteor `valid()` path.
    falling_effect_.arrow_rain =
        SkillId::is_arrow_rain(skill_id_) && !falling_effect_.rocks.empty()
        && falling_effect_.count > 0 && falling_effect_.fall > 0;
    // 箭之爆发 (3211004): the same `special` timing params drive an upward eruption:
    // negative `y` is the height the arrow climbs above the victim's feet.
    falling_effect_.arrow_eruption =
        SkillId::is_arrow_eruption(skill_id_) && !falling_effect_.rocks.empty()
        && falling_effect_.count > 0 && falling_effect_.fall > 0
        && falling_effect_.height_extra < 0;

    if (falling_effect_.is_burst() && src["prepare"].size() > 0) {
        use_effect_ = std::make_unique<PrepareUseEffect>(src);

        // The blasts erupt on prepare frame 11 (the radial burst), not when the cast
        // starts. Sum the frames before it; frame delays are WZ-time and the effect
        // layer scales playback by the caster's attack speed.
        const Animation prepare(src["prepare"]);
        for (int16_t frame = 0; frame < 11; ++frame) {
            falling_effect_.prepare_start += prepare.get_delay(frame);
        }
    }

    if (falling_effect_.has_tile_barrage()) {
        // hit/0 repeats the same descent on every victim, which reads as the shower
        // chasing the mobs. The platform barrage replaces it as the impact visual.
        hit_effect_ = std::make_unique<NoHitEffect>();
    }
}

void Skill::apply_useeffects(Char &user) const {
    // Buff/utility casts' WZ effect timeline is authored against the fixed-speed Use sample
    // (4211005's clink lands on the last of its 17 x 53 ms frames), so they stay in real time
    // instead of speeding up with the caster's attack speed.
    use_effect_->apply(user, is_attack() ? 0.0f : 1.0f);

    // Another player's cast echoed beyond earshot keeps its visuals but drops its samples;
    // within range the samples fade out with distance.
    const float sound_volume = Constants::remote_attack_sound_volume(
        user.get_position(), Stage::get().get_player().get_position());
    if (sound_volume <= 0.0f) {
        return;
    }

    sound_->play_use(sound_volume);

    if (skill_id_ == SkillId::BARRAGE) {
        // 5121007's Hit sample is the whole 2.9 s barrage track with a baked 1.16 s lead-in.
        // Triggered once with the cast its impact lines up with the late punches; triggering
        // it per punch made every blow play a second sound and overlap itself.
        sound_->play_hit(sound_volume);
    }
}

void Skill::apply_actions(Char &user, Attack::Type type) const {
    action_->apply(user, type);
}

int16_t Skill::ranged_range_bonus(const Char &user) {
    int32_t passive;

    switch (user.get_weapontype()) {
        case Weapon::BOW:
        case Weapon::CROSSBOW: passive = SkillId::EYE_OF_AMAZON; break;
        case Weapon::CLAW: passive = SkillId::KEEN_EYES; break;
        default: return 0;
    }

    // WZ stores 远程箭/鹰眼's gain as raw pixels per level; stats.hrange already
    // divides the `range` node by 100, so multiply it back to pixels.
    const float gain =
        SkillData::get(passive).get_stats(user.get_skilllevel(passive)).hrange;
    return static_cast<int16_t>(gain * 100.0f + 0.5f);
}

void Skill::apply_stats(const Char &user, Attack &attack) const {
    attack.skill = skill_id_;
    attack.preserve_rectangular_range = preserve_rectangular_range_;

    // Hold-to-charge: Combat puts the held milliseconds in attack.charge before calling
    // here. Cap them at the skill's own charge time and turn them into the 0..1 share the
    // hit area grows by.
    if (charge_time_ > 0) {
        attack.charge = std::clamp<int32_t>(attack.charge, 0, charge_time_);
        attack.charge_fraction =
            static_cast<float>(attack.charge) / static_cast<float>(charge_time_);
    }

    int32_t level = user.get_skilllevel(skill_id_);
    attack.skilllevel = level;
    const SkillData &data = SkillData::get(skill_id_);
    const SkillData::Stats stats = data.get_stats(level);

    if (stats.fixdamage) {
        attack.fixdamage = stats.fixdamage;
        attack.damagetype = Attack::DMG_FIXED;
    } else if (stats.matk) {
        attack.matk += stats.matk;
        attack.damagetype = Attack::DMG_MAGIC;
    } else {
        attack.mindamage *= stats.damage;
        attack.maxdamage *= stats.damage;
        attack.damagetype = Attack::DMG_WEAPON;
    }

    attack.critical += stats.critical;
    attack.ignoredef += stats.ignoredef;
    attack.mobcount = stats.mobcount;
    attack.hrange = stats.hrange;
    if (knockback_multiplier_ > 1) {
        attack.knockback = static_cast<uint8_t>(std::min<int32_t>(
            255, static_cast<int32_t>(attack.knockback) * knockback_multiplier_));
    }
    // Power Knockback's img `prop` is its knock-back rate: the share of blows that shove a
    // victim whose own push threshold the damage did not reach.
    if (SkillId::bow_melee(skill_id_)) {
        attack.knockback_chance = static_cast<uint8_t>(std::lround(
            std::clamp(stats.chance, 0.0f, 1.0f) * 100.0f));
    }

    switch (attack.type) {
        case Attack::RANGED: attack.hitcount = stats.bulletcount; break;
        default: attack.hitcount = stats.attackcount; break;
    }

    const bool default_ranged_range = !preserve_rectangular_range_ && stats.range.empty()
                                      && (projectile_ || attack.bullet != 0
                                          || (stats.matk != 0 && data.is_ranged()));
    if (!stats.range.empty()) {
        attack.range = stats.range;
    } else if (default_ranged_range) {
        // Use the unmodified basic-arrow geometry for unspecified projectile/ranged magic
        // skills, including Magic Claw without a ball. Never inherit weapon/passive reach.
        attack.range = Rectangle<int16_t>(Constants::DEFAULT_RANGED_LT,
                                          Constants::DEFAULT_RANGED_RB);
        attack.hrange = 1.0f;
    }

    if (!ship_range_.empty() && user.has_mount()
        && user.get_mount().get_itemid() == SkillId::BATTLE_SHIP_ITEM) {
        attack.range = ship_range_;
    }

    // For these skills the img lt/rb is the blast rectangle centred on the arrow's first
    // victim, not the arrow's own hit strip. Combat reads the WZ box separately to grow the
    // target list, so here target selection and flight distance must use the same default
    // bow strip as a plain shot: 370px reach, 192px tall, tapered from the feet instead of
    // the 130px explosion rectangle. A held charge grows the blast box from the level's own
    // lt/rb to the img's full-charge `charge` rectangle; the flight strip stays fixed.
    if (SkillId::is_ltrb_blast(skill_id_)) {
        attack.range = Rectangle<int16_t>(Constants::DEFAULT_RANGED_LT,
                                          Constants::DEFAULT_RANGED_RB);
        attack.preserve_rectangular_range = false;
        attack.hrange = 1.0f;

        Rectangle<int16_t> blast = stats.range;

        if (charge_skill_ && attack.charge_fraction > 0.0f && !blast.empty()
            && !charge_range_.empty()) {
            const float share = attack.charge_fraction;
            auto grow = [share](int16_t base, int16_t charged) {
                return static_cast<int16_t>(
                    std::lround(base + (charged - base) * static_cast<float>(share)));
            };
            blast = Rectangle<int16_t>(grow(blast.left(), charge_range_.left()),
                                       grow(blast.right(), charge_range_.right()),
                                       grow(blast.top(), charge_range_.top()),
                                       grow(blast.bottom(), charge_range_.bottom()));
        }

        attack.blast_range = blast;
    }

    // Skills replace the plain-shot rectangle prepared by Player, which is where
    // 远程箭/鹰眼 normally adds its reach. Re-apply the same pixel gain here so both
    // the hit strip and the flight distance of these bow/claw skills grow with it.
    if (SkillId::uses_bow_range_bonus(skill_id_)
        || SkillId::uses_claw_range_bonus(skill_id_)) {
        const int16_t extra = ranged_range_bonus(user);

        if (extra != 0) {
            attack.range = Rectangle<int16_t>(static_cast<int16_t>(attack.range.left() - extra),
                                              attack.range.right(),
                                              attack.range.top(),
                                              attack.range.bottom());
        }
    }

    if (projectile_ && !attack.bullet) {
        attack.bullet = get_own_bullet(level);
    }

    if (SkillId::is_shotgun(skill_id_) || SkillId::is_stream_spray(skill_id_)
        || SkillId::is_aerial_strike(skill_id_)
        || SkillId::fires_no_projectile(skill_id_)) {
        // The scatter / spray / bombing run / area arrow shower resolves on the cast;
        // nothing leaves the muzzle to draw.
        attack.bullet = 0;
    }

    // Melee attacks without an img lt/rb (or a skill afterimage rectangle) inherit the
    // equipped weapon's afterimage hitbox. This covers skills with their own action too,
    // e.g. 4201005 Savage Blow uses action "savage" and must not fall back to the 400px
    // feet-origin cone meant for ranged/fallback skills.
    if (attack.type == Attack::CLOSE && !projectile_ && attack.bullet == 0
        && !default_ranged_range && stats.range.empty() && !preserve_rectangular_range_) {
        const Rectangle<int16_t> weapon_range = user.get_afterimage().get_range();

        if (!weapon_range.empty()) {
            attack.range = weapon_range;
            attack.preserve_rectangular_range = true;
        }
    }

    if (over_regular_) {
        attack.stance = user.get_look().get_stance();

        if (attack.preserve_rectangular_range && skill_id_ == SkillId::SLASH_BLAST) {
            // Its weapon afterimage is drawn without the skill level's range multiplier.
            attack.hrange = 1.0f;
        }
    }
}

void Skill::apply_hiteffects(const AttackUser &user,
                             Mob &target,
                             const HitFlash &flash) const {
    hit_effect_->apply(user, target, flash);

    if (skill_id_ != SkillId::BARRAGE) {
        const float sound_volume = Constants::remote_attack_sound_volume(
            user.origin, Stage::get().get_player().get_position());
        if (sound_volume > 0.0f) {
            sound_->play_hit(sound_volume);
        }
    }
}

int32_t Skill::get_hit_delay(const AttackUser &user) const {
    return hit_effect_->get_hit_delay(user);
}

void Skill::apply_hit_animation(const AttackUser &user,
                                Mob &target,
                                const HitFlash &flash) const {
    hit_effect_->apply(user, target, flash);
}

void Skill::apply_affected_effects(Char &user) const {
    affected_effects_->apply(user);
}

std::vector<Animation> Skill::get_chain_bullets(const Char &) const {
    return chain_bullets_;
}

int32_t Skill::get_own_bullet(int32_t skill_level) const {
    if (!projectile_ || SkillId::fires_no_projectile(skill_id_)) {
        return 0;
    }
    if (skill_id_ == SkillId::THREE_SNAILS) {
        return SkillId::three_snails_bullet(skill_level);
    }
    return skill_id_;
}

Animation Skill::get_explosion(uint8_t stage) const {
    if (!SkillId::is_ltrb_blast(skill_id_) || hit_on_mob_) {
        return Animation();
    }

    return stage == 2 ? explosion_small_ : explosion_big_;
}

FallingEffectData Skill::get_falling_effect() const {
    return falling_effect_;
}

ThrowEffectData Skill::get_throw_effect() const {
    return throw_effect_;
}

int32_t Skill::get_shake_delay() const {
    return shake_delay_;
}

const std::vector<uint16_t> &Skill::get_muzzle_times() const {
    return muzzle_times_;
}

const std::vector<Animation> &Skill::get_anchored_use_effects() const {
    return anchored_use_effects_;
}

BombData Skill::get_bomb() const {
    return bomb_;
}

Animation Skill::get_meso_explosion_burst() const {
    if (skill_id_ != SkillId::MESO_EXPLOSION || !hit_effect_) {
        return Animation();
    }
    return hit_effect_->get_random_hit_animation();
}

AssaulterEffectData Skill::get_assaulter_effect() const {
    return assaulter_effect_;
}

void Skill::play_impact_sound(float volume) const {
    if (volume > 0.0f) {
        sound_->play_hit(volume);
    }
}

void Skill::reset_hit_budget() const {
    sound_->reset_hit_budget();
}

void Skill::collect_textures(std::vector<const Texture *> &textures,
                             uint16_t level,
                             int32_t skill_level) const {
    if (use_effect_) {
        use_effect_->collect_textures(textures, level, skill_level);
    }
    if (hit_effect_) {
        hit_effect_->collect_textures(textures, level, skill_level);
    }
    if (affected_effects_) {
        affected_effects_->collect_textures(textures, level, skill_level);
    }
    bullet_sprite_.collect_textures(textures);
    for (const auto &bullet : chain_bullets_) {
        bullet.collect_textures(textures);
    }
    if (SkillId::is_ltrb_blast(skill_id_) && !hit_on_mob_) {
        explosion_big_.collect_textures(textures);
        explosion_small_.collect_textures(textures);
    }
    if (channel_.valid) {
        channel_.prepare.collect_textures(textures);
        channel_.keydown.collect_textures(textures);
        if (channel_.has_aura) {
            channel_.keydown0.collect_textures(textures);
        }
        channel_.keydownend.collect_textures(textures);
    }
    for (const auto &effect : anchored_use_effects_) {
        effect.collect_textures(textures);
    }
    if (assaulter_effect_.valid()) {
        assaulter_effect_.collect_textures(textures);
    }
    if (falling_effect_.valid() || falling_effect_.has_tile_barrage()
        || falling_effect_.is_burst() || falling_effect_.is_arrow_rain()
        || falling_effect_.is_arrow_eruption()) {
        for (const auto &rock : falling_effect_.rocks) {
            rock.collect_textures(textures);
        }
        for (const auto &flame : falling_effect_.flames) {
            flame.collect_textures(textures);
        }
    }
}

bool Skill::is_attack() const {
    return SkillData::get(skill_id_).is_attack();
}

bool Skill::is_skill() const {
    return true;
}

bool Skill::is_charge_skill() const {
    return charge_skill_;
}

int32_t Skill::get_charge_time() const {
    return charge_time_;
}

const ChannelData *Skill::get_channel() const {
    return channel_.valid ? &channel_ : nullptr;
}

void Skill::apply_channel_useeffects(Char &user) const {
    use_effect_->apply(user, 0.0f);
}

void Skill::start_channel_sound() const {
    sound_->play_use_loop();
}

void Skill::update_channel_useeffects(uint16_t timestep) const {
    sound_->update_use_loop(timestep);
}

void Skill::stop_channel_useeffects() const {
    sound_->stop_use_loop();
}

int32_t Skill::get_id() const {
    return skill_id_;
}

SpecialMove::ForbidReason Skill::can_use(int32_t level,
                                         Weapon::Type weapon,
                                         const Job &job,
                                         uint16_t hp,
                                         uint16_t mp,
                                         uint16_t bullets) const {
    if (level <= 0 || level > SkillData::get(skill_id_).get_masterlevel()) {
        return FBR_OTHER;
    }

    if (job.can_use(skill_id_) == false) {
        return FBR_OTHER;
    }

    const SkillData::Stats stats = SkillData::get(skill_id_).get_stats(level);

    if (!SkillData::get(skill_id_).is_weapon_allowed(weapon)) {
        return FBR_WEAPONTYPE;
    }

    if (hp <= stats.hpcost) {
        return FBR_HPCOST;
    }

    if (mp < stats.mpcost) {
        return FBR_MPCOST;
    }

    // 挑衅 (41003) throws the skill's own show-card rather than a throwing star; the server
    // bypasses its projectile handling for this skill, so it never needs ammunition.
    // 暗影之网 (4111003) and 忍者冲击 (4121008) are close-range casts that throw nothing
    // either, so a claw needs no stars for them.
    if (SkillId::needs_no_ammo(skill_id_) || skill_id_ == SkillId::SHADOW_WEB
        || SkillId::is_ninja_storm(skill_id_)) {
        return FBR_NONE;
    }

    // Ordinary buffs default to zero ammunition cost, but explicit costs (Shadow Stars)
    // must still be checked before the server consumes HP/MP.
    if (!is_attack()) {
        return bullets >= stats.bulletcost ? FBR_NONE : FBR_BULLETCOST;
    }

    // Power Knockback swings the weapon itself and does not need arrows.
    if (skill_id_ == SkillId::POWER_KNOCKBACK_BOW
        || skill_id_ == SkillId::POWER_KNOCKBACK_CROSSBOW) {
        return FBR_NONE;
    }

    switch (weapon) {
        case Weapon::BOW:
        case Weapon::CROSSBOW:
        case Weapon::CLAW:
        case Weapon::GUN:
            return (bullets >= stats.bulletcost) ? FBR_NONE : FBR_BULLETCOST;
        default: return FBR_NONE;
    }
}
}  // namespace ms