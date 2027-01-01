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
#include "Combat.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>

#include "../../Character/SkillId.h"
#include "../../Data/SkillData.h"
#include "../../IO/Messages.h"
#include "../../IO/UI.h"
#include "../../IO/UIStateGame.h"
#include "../../Net/Packets/AttackAndSkillPackets.h"
#include "../../Net/Packets/GameplayPackets.h"
#include "../../Net/Packets/PlayerPackets.h"
#include "../../Util/Randomizer.h"
#include "../Party.h"
#include "../Stage.h"
#include "AttackHitbox.h"
#include "Bullet/LobBullet.h"
#include "Bullet/StraightBullet.h"

#ifdef MS_DEBUG_HITBOXES
#include <android/log.h>
#include "../../Graphics/GraphicsGL.h"
#endif

namespace ms {
namespace {
auto fn_attack = []<typename... T>(T && ...args) {
    AttackPacket(std::forward<T>(args)...).dispatch();
};
auto fn_damage_reactor = []<typename... T>(T && ...args) {
    DamageReactorPacket(std::forward<T>(args)...).dispatch();
};
auto fn_use_skill = []<typename... T>(T && ...args) {
    UseSkillPacket(std::forward<T>(args)...).dispatch();
};

uint64_t next_hit_token() {
    // Never reuse a token when a map or Combat instance changes.
    static std::atomic<uint64_t> token { 0 };
    return token.fetch_add(1, std::memory_order_relaxed) + 1;
}

// Vertical gap between the parallel projectiles of one cast at the victim. 断魂箭's reworked
// 11+ double shot launches its two glowing arrows tight on the aim line and fans them apart
// toward the victim (ARROW_BLOW_SPREAD_Y); 箭扫射 fans its four arrows out to STRAFE_SPREAD_Y so
// they form the diagonal chain of the reference recording; every other multi-hit shot keeps the
// tight ARROW_SPREAD_Y from muzzle to target.
int16_t projectile_spread_y(int32_t skill) {
    switch (skill) {
        case SkillId::ARROW_BLOW: return Constants::ARROW_BLOW_SPREAD_Y;
        case SkillId::STRAFE_BOW: return Constants::STRAFE_SPREAD_Y;
        default: return Constants::ARROW_SPREAD_Y;
    }
}

// Vertical gap between the same projectiles at the muzzle. Only the reworked double shot and
// 箭扫射 start narrow and widen; everything else flies parallel to its spread line.
int16_t projectile_launch_spread_y(int32_t skill) {
    switch (skill) {
        case SkillId::ARROW_BLOW:
        case SkillId::STRAFE_BOW: return Constants::ARROW_SPREAD_Y;
        default: return projectile_spread_y(skill);
    }
}

// 箭扫射 (31007) fans its arrows around the hand-height line, which keeps the stream level with
// the shooter when the victim overlaps that line. A victim standing above or below it does not:
// every lane then clamps onto the same sprite edge and the fan collapses back into one line, so
// those shots centre the fan on the victim's body instead.
int16_t strafe_fan_center_y(const MapMobs &mobs,
                            int32_t oid,
                            int16_t aim_y,
                            Point<int16_t> body) {
    return mobs.clamp_mob_hit_y(oid, aim_y) == aim_y ? aim_y : body.y();
}

// Extra real-time delay inserted between the successive projectiles of one cast. The first
// projectile keeps the afterimage's release frame; every later one moves back by this much,
// which is what sets the front/back spacing of Double Throw's two stars in flight.
uint16_t projectile_gap_extra_ms(int32_t skill) {
    return skill == SkillId::DOUBLE_THROW ? Constants::DOUBLE_THROW_STAR_GAP_MS : 0;
}

// Shake the ground for the skills that do, on their impact frame rather than the input frame.
// The roar, the sky-fall ultimates and the aerial bombing run all use this timing; the
// bombing run's blasts start after its use effect's lead-in frame, which the effect layer
// plays at the caster's attack-speed rate.
void apply_screen_shake(const SpecialMove &move, const Char &user) {
    if (!SkillId::shakes_screen(move.get_id())) {
        return;
    }

    uint16_t impact_delay = user.get_attackdelay(0);
    const int32_t shake_delay = move.get_shake_delay();
    if (shake_delay > 0) {
        const float rate = user.get_real_attackspeed();
        impact_delay = static_cast<uint16_t>(std::lround(
            static_cast<float>(shake_delay) / (rate > 0.0f ? rate : 1.0f)));
    }

    Stage::get().shake_camera(7, 500, impact_delay);
}

// 突进 (11006) travels the forward reach of its WZ lt/rb rectangle at the current level
// (|lt.x| * range multiplier, 160..250 px), regardless of where the struck mobs stand.
int32_t rush_reach(const SkillData::Stats &stats) {
    const int32_t forward = std::max(std::abs(static_cast<int32_t>(stats.range.left())),
                                     static_cast<int32_t>(stats.range.right()));
    return static_cast<int32_t>(std::lround(static_cast<float>(forward) * stats.hrange));
}

// A skill whose cast effect carries one muzzle flash per bullet (e.g. 双弹射击 / 三连射杀)
// releases each shot on its flash frame. The effect layer plays its WZ timeline at the
// caster's real attack speed, so the offset is converted the same way as Char::get_attackdelay.
uint16_t muzzle_shot_delay(const SpecialMove &move,
                           const Char &user,
                           size_t hitcount,
                           size_t index) {
    const std::vector<uint16_t> &times = move.get_muzzle_times();

    if (times.size() != hitcount || index >= times.size()) {
        return user.get_attackdelay(index);
    }

    const float speed = user.get_real_attackspeed();
    return static_cast<uint16_t>(
        static_cast<float>(times[index]) / (speed > 0.0f ? speed : 1.0f));
}

// A throwing star leaves the claw on a lob; an arrow or a bullet keeps its flat line. The arc
// is a draw-time offset, so hit timing and impact points stay exactly where a flat shot would
// have put them.
// 挑衅 (41003) throws the skill's own show-card rather than a star, so it stays flat too.
// 蜗牛投掷术 (1000) throws its shell straight regardless of the caster's weapon.
bool tosses_arc(const Char &user, int32_t skill) {
    return user.get_weapontype() == Weapon::CLAW && skill != SkillId::TAUNT
           && skill != SkillId::THREE_SNAILS;
}

// One arc per star of a cast: the first goes over the top, the second under, and each further
// pair bows a little wider, so a three- or four-star throw reads as a fan of separate stars
// instead of one thick streak. The widening stops after a few pairs: past that the outer stars
// would drift so far off the line that they read as missing rather than as a fan.
//
// A star whose WZ carries no rotatePeriod has only a short flip of frames that reads poorly as
// rotation, so it bows higher: its tilt along the arc is then the clearest cue that this is a
// curve and not a straight shot.
float star_arc(int32_t index, int32_t rotate_period_ms) {
    const float base = rotate_period_ms > 0
        ? Constants::STAR_ARC_BOW : Constants::STAR_ARC_BOW_SPINLESS;
    const int32_t pair = std::min(index / 2, 2);
    const float bow = base + static_cast<float>(pair) * Constants::STAR_ARC_BOW_STEP;

    return index % 2 == 0 ? bow : -bow;
}

// A multi-star throw fans its impacts into a small cluster on the victim instead of
// stacking every star on the body centre: stars step sideways around the centre and
// alternate above/below the aim line, matching the arc parity (even stars bow over the
// top and land high, odd stars dive in low). Single shots and non-star shots keep the
// exact centre.
Point<int16_t> projectile_hit_scatter(bool arcing, size_t index, size_t count) {
    if (!arcing || count <= 1) {
        return {};
    }

    const int32_t k = static_cast<int32_t>(index) * 2
                      - static_cast<int32_t>(count) + 1;
    const int32_t dx = k * Constants::STAR_HIT_SPREAD_X;
    const int32_t dy = (index % 2 == 0 ? -1 : 1) * Constants::STAR_HIT_SPREAD_Y;

    return { static_cast<int16_t>(dx), static_cast<int16_t>(dy) };
}

// The small chain blasts start while the primary blast is still expanding.
constexpr int64_t LTRB_BLAST_CHAIN_DELAY_MS = 120;

// Maximum random start offset between the sky-fall ultimates' platform impacts.
constexpr int32_t TILE_BARRAGE_STAGGER_MS = 400;

// Looping effect layer keys for the channeled skill's behind-caster aura and its main
// keydown loop (Rapid Fire muzzle flash / Hurricane wind aura).
constexpr uint32_t CHANNEL_FX_AURA = 0x52210041;
constexpr uint32_t CHANNEL_FX_MAIN = 0x52210042;

#ifdef MS_DEBUG_HITBOXES
// Long enough to cover the arrow flight plus the blast animation after a cast.
constexpr int64_t LTRB_BLAST_DEBUG_RANGE_MS = 1500;
// Slow's effect is applied instantly; keep its area visible briefly after the cast.
constexpr int64_t SLOW_DEBUG_RANGE_MS = 1500;
// 金钱炸弹: keep the cast's coin box and per-coin blast boxes on screen through the kneel.
constexpr int64_t MESO_DEBUG_RANGE_MS = 1800;
#endif
}  // namespace

Combat::Combat(Player &player,
               MapChars &chars,
               MapMobs &mobs,
               MapReactors &reactors) :
    player_(player),
    chars_(chars),
    mobs_(mobs),
    reactors_(reactors),
    teleport_(player),
    attack_results_([&](const QueuedAttack &attack) { apply_attack(attack); }),
    bullet_effects_(
        [&](const BulletEffect &effect) { apply_bullet_effect(effect); }),
    damage_effects_(
        [&](const DamageEffect &effect) { apply_damage_effect(effect); }),
    delayed_attack_sounds_([&](const DelayedAttackSound &) {
        player_.replay_attack_sound();
    }),
    backsteps_([&](const int32_t &distance) {
        // A cast cancelled by death or a map change must not slide afterwards.
        if (player_.is_attacking()) {
            player_.backstep(distance);
        }
    }) {}

void Combat::clear() {
    cancel_charge();
    end_channel(false);
    attack_results_.clear();
    bullet_effects_.clear();
    damage_effects_.clear();
    delayed_attack_sounds_.clear();
    backsteps_.clear();
    bullets_.clear();
    damage_numbers_.clear();
    explosions_.clear();
    falling_effects_.clear();
    eruption_effects_.clear();
    tile_effects_.clear();
    chain_effects_.clear();
    bombs_.clear();
    preload_queue_.clear();
    preloading_ = false;
    rope_skill_delay_ = false;
    player_.clear_rope_cast();
#ifdef MS_DEBUG_HITBOXES
    debug_attack_hitbox_.reset();
    debug_targets_.clear();
    debug_explosion_range_.reset();
    debug_explosion_range_timer_ = false;
    debug_slow_range_.reset();
    debug_slow_range_timer_ = false;
    debug_meso_range_.reset();
    debug_meso_blast_ranges_.clear();
    debug_meso_range_timer_ = false;
#endif
}

void Combat::start_preload() {
    auto ids = player_.get_skills().collect_active_ids();
    preload_queue_.assign(ids.begin(), ids.end());
    preloading_ = !preload_queue_.empty();
}

bool Combat::preload() {
    if (!preloading_) {
        return true;
    }

    const auto deadline = std::chrono::steady_clock::now()
                          + std::chrono::milliseconds(PRELOAD_BUDGET_MS);
    while (!preload_queue_.empty()
           && std::chrono::steady_clock::now() < deadline) {
        get_move(preload_queue_.front());
        preload_queue_.pop_front();
    }

    preloading_ = !preload_queue_.empty();
    return !preloading_;
}

void Combat::collect_preload_textures(std::vector<const Texture *> &textures) const {
    const uint16_t level = player_.get_level();
    for (int32_t id : player_.get_skills().collect_active_ids()) {
        const auto found = skills_.find(id);
        if (found != skills_.end()) {
            found->second.collect_textures(textures, level,
                                           player_.get_skills().get_level(id));
        }
    }
}

void Combat::draw_projectiles(Layer::Id layer,
                              double viewx,
                              double viewy,
                              float alpha) const {
    for (const auto &bullet_eff : bullets_) {
        if (bullet_eff.bullet
            && bullet_eff.bullet->get_layer() == static_cast<int8_t>(layer)) {
            bullet_eff.bullet->draw(viewx, viewy, alpha);
        }
    }
}

void Combat::draw(double viewx, double viewy, float alpha) const {
    for (const auto &dmg_eff : damage_numbers_) {
        dmg_eff.draw(viewx, viewy, alpha);
    }

    // Fuse bombs rest on the floor at the caster's feet and rock side to side about that
    // bottom edge like a roly-poly. Drawn before the blasts so the explosion covers them.
    for (const auto &bomb : bombs_) {
        const double angle = static_cast<double>(bomb.shake_amp)
                             * (M_PI / 180.0)
                             * std::sin(2.0 * M_PI * bomb.shake_phase);

        // The sprite quad rotates around its own centre, so put the pivot's rotation
        // displacement back: the bottom edge stays planted while the body leans.
        const double pivot =
            std::max<int32_t>(1, bomb.sprite.get_dimensions().y() / 2);
        const double dx = pivot * std::sin(angle);
        const double dy = pivot * (1.0 - std::cos(angle));

        const Point<int16_t> screen(
            static_cast<int16_t>(std::lround(
                static_cast<double>(bomb.position.x()) + dx + viewx)),
            static_cast<int16_t>(std::lround(
                static_cast<double>(bomb.position.y() - bomb.lift) + dy + viewy)));
        bomb.sprite.draw(
            DrawArgument(static_cast<float>(angle), screen, false, 1.0f), alpha);
    }

    // Blasts are anchored to the world, not to a mob sprite, so they stay at the exact
    // impact position even if the target walks or dies while the animation is playing.
    for (const auto &explosion : explosions_) {
        if (explosion.elapsed < explosion.delay) {
            continue;
        }
        // Round like the mob and tile draws: truncating here steps at different fractional
        // camera offsets and makes a world-fixed effect jitter 1px against the mob while the
        // camera glides.
        Point<int16_t> screen(
            static_cast<int16_t>(std::lround(explosion.position.x() + viewx)),
            static_cast<int16_t>(std::lround(explosion.position.y() + viewy)));
        const float s = explosion.scale;
        explosion.animation.draw(
            DrawArgument(screen, screen, explosion.flip ? -s : s, s, 1.0f),
            alpha);
    }

    for (const auto &falling : falling_effects_) {
        falling.draw(viewx, viewy, alpha);
    }

    for (const auto &eruption : eruption_effects_) {
        eruption.draw(viewx, viewy, alpha);
    }

    for (const auto &tile : tile_effects_) {
        tile.draw(viewx, viewy, alpha);
    }

    for (const auto &chain : chain_effects_) {
        chain.draw(viewx, viewy, alpha);
    }

    // A held charge shows the skill's own projectile hovering in the caster's hand and
    // growing with the hold, so the charge reads without any dedicated body animation.
    if (charge_skill_ != 0) {
        const auto held = std::chrono::duration_cast<std::chrono::milliseconds>(
                              std::chrono::steady_clock::now() - charge_start_)
                              .count();
        const float share = charge_time_ > 0
            ? std::min(1.0f, static_cast<float>(held)
                                 / static_cast<float>(charge_time_))
            : 1.0f;
        const Point<int16_t> feet = player_.get_position();
        const Point<int16_t> muzzle = Bullet::muzzle(feet, !player_.getflip());
        const Point<int16_t> screen(
            static_cast<int16_t>(muzzle.x() + viewx),
            static_cast<int16_t>(muzzle.y() + viewy - 6));
        const float scale = 0.9f + 0.3f * share;
        charge_ball_.draw(DrawArgument(screen, screen, scale, scale, 1.0f), alpha);
    }
}

bool Combat::TileEffect::update(uint16_t timestep) {
    elapsed += timestep;

    if (elapsed < delay) {
        return false;
    }

    return animation.update(timestep);
}

void Combat::TileEffect::draw(double viewx, double viewy, float alpha) const {
    if (elapsed < delay) {
        return;
    }

    const Point<int16_t> screen(
        static_cast<int16_t>(ground.x() + viewx),
        static_cast<int16_t>(ground.y() + viewy));
    animation.draw(DrawArgument(screen, flip), alpha);
}

bool Combat::EruptionEffect::update(uint16_t timestep) {
    elapsed += timestep;
    return elapsed >= delay + travel_ms;
}

void Combat::EruptionEffect::draw(double viewx, double viewy, float alpha) const {
    if (elapsed < delay) {
        return;
    }

    const int32_t t = std::min(elapsed - delay, travel_ms);
    const int32_t travel = rise + height;
    const int32_t climb = static_cast<int32_t>(
        static_cast<int64_t>(travel) * t / travel_ms);
    const int16_t top = static_cast<int16_t>(feet.y() - climb);
    const Point<int16_t> origin = arrow.get_origin();
    const Point<int16_t> screen(static_cast<int16_t>(feet.x() + viewx),
                                static_cast<int16_t>(top + origin.y() + viewy));
    arrow.draw(DrawArgument(screen), alpha);
}

bool Combat::ChainEffect::update(uint16_t timestep) {
    elapsed += timestep;

    if (elapsed < delay) {
        return false;
    }

    for (auto &animation : animations) {
        animation.update(timestep);
    }

    const uint32_t total = animations.empty()
        ? 0 : animations.front().get_total_delay();

    return static_cast<int32_t>(elapsed - delay) >= static_cast<int32_t>(total);
}

void Combat::ChainEffect::draw(double viewx, double viewy, float alpha) const {
    if (elapsed < delay || animations.empty()) {
        return;
    }

    const int32_t dx = to.x() - from.x();
    const int32_t dy = to.y() - from.y();
    const double length = std::hypot(static_cast<double>(dx),
                                     static_cast<double>(dy));

    if (length <= 0.0) {
        return;
    }

    const bool flip = dx > 0;
    const float angle = static_cast<float>(
        std::atan2(static_cast<double>(dy),
                   std::abs(static_cast<double>(dx)))
        * (flip ? 1.0 : -1.0));
    const double ux = dx / length;
    const double uy = dy / length;

    // Lay the ball variants end to end at their natural size. The tiles are spread so
    // the first one starts exactly on `from` and the last one ends exactly on `to`,
    // overlapping slightly instead of stretching; variants cycle 0,1,2.
    const int16_t width = animations.front().get_dimensions().x();
    if (width <= 0) {
        return;
    }

    const int32_t tiles = std::max<int32_t>(
        1, static_cast<int32_t>(std::ceil(length / static_cast<double>(width))));
    const double spacing = tiles > 1
        ? (length - static_cast<double>(width))
          / static_cast<double>(tiles - 1)
        : 0.0;

    for (int32_t tile = 0; tile < tiles; ++tile) {
        const double distance = tiles > 1
            ? static_cast<double>(width) / 2.0 + spacing * static_cast<double>(tile)
            : length / 2.0;
        const Point<int16_t> world(
            static_cast<int16_t>(from.x() + ux * distance),
            static_cast<int16_t>(from.y() + uy * distance));
        const Point<int16_t> screen(
            static_cast<int16_t>(world.x() + viewx),
            static_cast<int16_t>(world.y() + viewy));

        animations[static_cast<size_t>(tile) % animations.size()].draw(
            DrawArgument(angle, screen, flip, 1.0f), alpha);
    }
}

bool Combat::FallingEffect::update(uint16_t timestep) {
    elapsed += timestep;

    if (elapsed < delay) {
        return false;
    }

    const int32_t t = elapsed - delay;

    if (t < fall_ms) {
        // Falling: loop the meteor animation for the whole descent.
        if (rock.update()) {
            rock.reset();
        }
        return false;
    }

    if (t >= fall_ms + burn_ms) {
        return true;
    }

    // Landed: keep the ground flames looping until the WZ duration runs out.
    for (auto &flame : flames) {
        if (flame.update()) {
            flame.reset();
        }
    }
    return false;
}

void Combat::FallingEffect::draw(double viewx, double viewy, float alpha) const {
    if (elapsed < delay) {
        return;
    }

    const int32_t t = elapsed - delay;

    if (t < fall_ms) {
        const float progress = fall_ms > 0
            ? static_cast<float>(t) / static_cast<float>(fall_ms) : 1.0f;
        // Start up the sprite's flame trail and glide down along its diagonal to
        // the impact point. Both axes reach the ground together, so the rock's own
        // drawn direction and its motion agree instead of it dropping vertically.
        const int16_t sx = static_cast<int16_t>(
            ground.x() + drift_x * (1.0f - progress) + viewx);
        const int16_t sy = static_cast<int16_t>(
            ground.y() - height * (1.0f - progress) + viewy);
        rock.draw(DrawArgument(Point<int16_t>(sx, sy), flip), alpha);
        return;
    }

    // Fade the flames in when they land and out over the tail of the burn,
    // instead of popping in/out abruptly. This is draw-only: the animations keep
    // looping underneath until the whole effect is removed when the burn ends.
    float opacity = 1.0f;
    const int32_t burn_t = t - fall_ms;
    if (fade_in_ms > 0 && burn_t < fade_in_ms) {
        opacity = std::max(
            0.0f, static_cast<float>(burn_t) / static_cast<float>(fade_in_ms));
    } else if (fade_ms > 0 && burn_t > burn_ms - fade_ms) {
        opacity = std::max(
            0.0f, 1.0f - static_cast<float>(burn_t - (burn_ms - fade_ms))
                            / static_cast<float>(fade_ms));
    }

    const size_t n = std::min(flames.size(), flame_positions.size());
    for (size_t i = 0; i < n; ++i) {
        const Point<int16_t> &position = flame_positions[i];
        const Point<int16_t> screen(
            static_cast<int16_t>(position.x() + viewx),
            static_cast<int16_t>(position.y() + viewy));
        flames[i].draw(DrawArgument(screen, flip, opacity), alpha);
    }
}

#ifdef MS_DEBUG_HITBOXES
void Combat::draw_debug_hitboxes(double viewx, double viewy) const {
    for (const auto &entry : *mobs_.get_mobs()) {
        const auto *mob = static_cast<const Mob *>(entry.second.get());
        if (mob) {
            mob->draw_debug_hitbox(viewx, viewy);
        }
    }

    // An impact-centred lt/rb skill's WZ box is the blast area, not the arrow's hit strip.
    // Draw that area around the impact point so it can be compared with the arrow hitbox above.
    if (debug_explosion_range_timer_ && debug_explosion_range_) {
        const Color explosion_color(1.0f, 0.75f, 0.1f, 0.95f);
        AttackHitbox(*debug_explosion_range_).for_each_outline_edge(
            [viewx, viewy, &explosion_color](Point<int32_t> from, Point<int32_t> to) {
                GraphicsGL::get().draw_debug_line(
                    Point<double>(from.x() + viewx, from.y() + viewy),
                    Point<double>(to.x() + viewx, to.y() + viewy), explosion_color);
            });
    }

    // Slow casts no client attack, so nothing above covers it: draw the mirrored lt/rb box
    // the server's StatEffect uses to pick mobs, already anchored at the caster's feet.
    if (debug_slow_range_timer_ && debug_slow_range_) {
        const Color slow_color(0.9f, 0.35f, 1.0f, 0.95f);
        AttackHitbox(*debug_slow_range_).for_each_outline_edge(
            [viewx, viewy, &slow_color](Point<int32_t> from, Point<int32_t> to) {
                GraphicsGL::get().draw_debug_line(
                    Point<double>(from.x() + viewx, from.y() + viewy),
                    Point<double>(to.x() + viewx, to.y() + viewy), slow_color);
            });
    }

    // 金钱炸弹: magenta is the WZ lt/rb box that picks landed mesos; green is each exploded
    // coin's own explosion damage box, centred on that coin.
    if (debug_meso_range_timer_) {
        const Color meso_range_color(1.0f, 0.3f, 0.85f, 0.95f);
        if (debug_meso_range_) {
            AttackHitbox(*debug_meso_range_).for_each_outline_edge(
                [viewx, viewy, &meso_range_color](Point<int32_t> from, Point<int32_t> to) {
                    GraphicsGL::get().draw_debug_line(
                        Point<double>(from.x() + viewx, from.y() + viewy),
                        Point<double>(to.x() + viewx, to.y() + viewy), meso_range_color);
                });
        }
        const Color meso_blast_color(0.25f, 1.0f, 0.55f, 0.95f);
        for (const Rectangle<int16_t> &blast : debug_meso_blast_ranges_) {
            AttackHitbox(blast).for_each_outline_edge(
                [viewx, viewy, &meso_blast_color](Point<int32_t> from, Point<int32_t> to) {
                    GraphicsGL::get().draw_debug_line(
                        Point<double>(from.x() + viewx, from.y() + viewy),
                        Point<double>(to.x() + viewx, to.y() + viewy), meso_blast_color);
                });
        }
    }

    if (!player_.is_attacking() || !debug_attack_hitbox_
        || player_.get_stats().get_stat(MapleStat::Id::HP) == 0) {
        return;
    }

    const Color attack_color(1.0f, 0.2f, 0.15f, 0.9f);
    debug_attack_hitbox_->for_each_outline_edge(
        [viewx, viewy, &attack_color](Point<int32_t> from, Point<int32_t> to) {
            GraphicsGL::get().draw_debug_line(
                Point<double>(from.x() + viewx, from.y() + viewy),
                Point<double>(to.x() + viewx, to.y() + viewy), attack_color);
        });

    for (const auto &snapshot : debug_targets_) {
        Color color(0.6f, 0.6f, 0.6f, 0.9f);
        switch (snapshot.state) {
            case DebugTarget::State::SELECTED:
                color = Color(0.1f, 0.9f, 1.0f, 0.95f);
                break;
            case DebugTarget::State::TARGET_LIMIT:
            case DebugTarget::State::NOT_ALIVE:
                break;
        }

        const auto draw_edge = [viewx, viewy, &color](Point<int32_t> from,
                                                     Point<int32_t> to) {
            GraphicsGL::get().draw_debug_line(
                Point<double>(from.x() + viewx, from.y() + viewy),
                Point<double>(to.x() + viewx, to.y() + viewy), color);
        };
        AttackHitbox(snapshot.bounds).for_each_outline_edge(draw_edge);
    }
}

void Combat::draw_debug_teleport_box(double viewx, double viewy) const {
    teleport_.draw_debug_box(viewx, viewy);
}
#endif

void Combat::update() {
    update_channel();

    if (charge_skill_ != 0) {
        // Spinning bomb in hand: loop, and drop the hold if it can no longer be cast.
        if (charge_ball_.update()) {
            charge_ball_.reset();
        }

        // Keep the two halves of the hold in sync: Player drops its flag on death/respawn,
        // which must end the charge here too instead of leaving every later press blocked.
        if (!player_.is_charging()
            || player_.get_stats().get_stat(MapleStat::Id::HP) == 0
            || player_.is_sitting()
            || (UI::get().get_state_type() == typeid(UIStateGame)
                && UI::get().is_modal_active())) {
            cancel_charge();
        }
    }

    if (player_.is_climbing()) {
        rope_skill_delay_.update();
    } else {
        rope_skill_delay_ = false;
    }
#ifdef MS_DEBUG_HITBOXES
    debug_explosion_range_timer_.update();
    debug_slow_range_timer_.update();
    debug_meso_range_timer_.update();
    if (!player_.is_attacking() || player_.get_stats().get_stat(MapleStat::Id::HP) == 0) {
        debug_attack_hitbox_.reset();
        debug_targets_.clear();
    }
#endif
    for (auto it = bombs_.begin(); it != bombs_.end();) {
        PlacedBomb &bomb = *it;
        bomb.elapsed += Constants::TIMESTEP;

        // The bomb texture is a single still frame (ball/0); only the fuse and the shake
        // run on the clock.

        // The rocking speeds up toward the blast: the swing period shrinks from the
        // placement value to the final one, and the phase integrates that period so the
        // motion never jumps when the period changes.
        const float share = std::min(
            1.0f, static_cast<float>(bomb.elapsed)
                      / static_cast<float>(std::max(1, bomb.fuse_ms)));
        const int32_t period = static_cast<int32_t>(std::lround(
            static_cast<float>(bomb.shake_period_ms)
            + (bomb.shake_period_end_ms - bomb.shake_period_ms) * share));

        if (period > 0) {
            // Phase runs one full left-right-left rock in 1.0 units, so a shrinking period
            // only speeds up the sway without changing its shape.
            bomb.shake_phase += static_cast<double>(Constants::TIMESTEP)
                                / static_cast<double>(period);
            bomb.shake_phase -= std::floor(bomb.shake_phase);
        }

        if (bomb.elapsed >= bomb.fuse_ms) {
            if (bomb.damaging) {
                explode_bomb(bomb);
            } else {
                // Someone else's bomb: the blast is ours to show where it was planted, but
                // the blows and their numbers arrive with the attack echo.
                const int32_t level = std::max<int32_t>(1, bomb.level);
                spawn_bomb_blasts(
                    bomb.attack.skill, bomb.position, bomb.toleft,
                    SkillData::get(bomb.attack.skill).get_stats(level).range);
            }
            it = bombs_.erase(it);
        } else {
            ++it;
        }
    }

    attack_results_.update();
    bullet_effects_.update();
    damage_effects_.update();
    delayed_attack_sounds_.update();
    backsteps_.update();
    teleport_.update();

    bullets_.remove_if([&](BulletEffect &mb) {
        if (!mb.pierce.empty()) {
            // Piercing shot: it never re-aims, so each victim is struck when the straight
            // line passes its body x, one after another down the path. Any victim still
            // waiting when the shot runs out of strip has its blow land at the end.
            const bool flying =
                mb.bullet->update(mb.target) == Bullet::Flight::FLYING;
            const bool to_right = mb.bullet->is_travelling_right();
            const Point<double> pos = mb.bullet->get_position();

            for (auto it = mb.pierce.begin(); it != mb.pierce.end();) {
                const bool passed =
                    !flying || (to_right ? pos.x() >= it->body_x : pos.x() <= it->body_x);
                if (passed) {
                    apply_damage_effect(it->effect);
                    it = mb.pierce.erase(it);
                } else {
                    if (mobs_.has_pending_hit(it->effect.target_oid,
                                              it->effect.hit_token)) {
                        mobs_.expect_hit(it->effect.target_oid, 2 * Constants::TIMESTEP);
                    }
                    ++it;
                }
            }

            return !flying;
        }

        int32_t target_oid = mb.damageeffect.target_oid;

        if (mb.damageeffect.hit_token != 0
            && mobs_.has_pending_hit(target_oid, mb.damageeffect.hit_token)) {
            if (mb.damageeffect.explosion_stage == 0) {
                // Aimed shot: track the victim live, its body centre plus this shot's
                // scatter offset cropped into the current sprite, and the hand-height line
                // clamped into it too. Explosion arrows keep the blast point they were
                // launched at, so the arrow lands where the blast appears.
                const Point<int16_t> body =
                    mobs_.get_mob_body_position(target_oid);
                const int16_t line_y =
                    mb.damageeffect.move_id == SkillId::STRAFE_BOW
                        ? strafe_fan_center_y(mobs_, target_oid, mb.aim_y, body)
                        : mb.aim_y;
                mb.target = Point<int16_t>(
                    mobs_.clamp_mob_hit_x(
                        target_oid,
                        static_cast<int16_t>(body.x() + mb.hit_offset.x())),
                    mobs_.clamp_mob_hit_y(
                        target_oid,
                        static_cast<int16_t>(line_y + mb.hit_offset.y())));
            }
            Bullet::Flight flight = mb.bullet->update(mb.target);

            switch (flight) {
                case Bullet::Flight::ARRIVED: {
                    // The shot stopped here on its last drawn frame. Pin the hit flash to that
                    // point so it appears exactly where the projectile disappeared.
                    const Point<double> stop = mb.bullet->get_position();
                    mb.damageeffect.flash = {
                        HitFlash::Mode::Impact,
                        Point<int16_t>(
                            static_cast<int16_t>(std::lround(stop.x())),
                            static_cast<int16_t>(std::lround(stop.y())))
                    };
                    apply_bullet_damage(mb);
                    break;
                }
                case Bullet::Flight::FLYING:
                    mobs_.expect_hit(target_oid, 2 * Constants::TIMESTEP);
                    break;
            }

            return flight != Bullet::Flight::FLYING;
        }

        // The target died, faded or was replaced. Finish the visible flight toward its
        // last valid position, without reading DIE bounds or producing a corpse hit.
        mobs_.finish_hit(target_oid, mb.damageeffect.hit_token);
        mb.damageeffect.hit_token = 0;
        const bool arrived = mb.bullet->update(mb.target) != Bullet::Flight::FLYING;

        // A charged explosion that hit nothing still blows up where the bomb lands; the
        // per-victim blasts above never ran because there was no victim to anchor them on.
        const int32_t blast_skill = mb.damageeffect.move_id;
        if (arrived && blast_skill != 0 && SkillId::is_ltrb_blast(blast_skill)
            && get_move(blast_skill).is_charge_skill()) {
            const Point<double> stop = mb.bullet->get_position();
            explosions_.push_back(
                { get_move(blast_skill).get_explosion(1),
                  Point<int16_t>(static_cast<int16_t>(std::lround(stop.x())),
                                 static_cast<int16_t>(std::lround(stop.y()))),
                  !mb.damageeffect.toleft, mb.damageeffect.explosion_scale });
        }

        return arrived;
    });

    damage_numbers_.remove_if([](DamageNumber &dn) { return dn.update(); });
    explosions_.remove_if([](Explosion &explosion) {
        explosion.elapsed += Constants::TIMESTEP;

        if (explosion.elapsed < explosion.delay) {
            return false;
        }

        if (explosion.speed != 1.0f) {
            const auto step = static_cast<uint16_t>(std::max<int32_t>(
                1, static_cast<int32_t>(Constants::TIMESTEP * explosion.speed)));
            return explosion.animation.update(step);
        }

        return explosion.animation.update();
    });
    falling_effects_.remove_if([](FallingEffect &fx) {
        return fx.update(static_cast<uint16_t>(Constants::TIMESTEP));
    });
    eruption_effects_.remove_if([](EruptionEffect &fx) {
        return fx.update(static_cast<uint16_t>(Constants::TIMESTEP));
    });
    tile_effects_.remove_if([](TileEffect &fx) {
        return fx.update(static_cast<uint16_t>(Constants::TIMESTEP));
    });
    chain_effects_.remove_if([](ChainEffect &fx) {
        return fx.update(static_cast<uint16_t>(Constants::TIMESTEP));
    });
}

void Combat::use_move(int32_t move_id) {
    if (player_.has_buff(Buffstat::Id::DARKSIGHT)) {
        return;
    }

    if (channel_skill_ != 0) {
        // A held channel key keeps re-asking (keyboard/gamepad repeat): the hold is
        // already running and only release_move ends it.
        return;
    }

    if (charge_skill_ != 0) {
        // A held skill key keeps re-asking (gamepad repeat): one charge at a time.
        return;
    }

    if (player_.is_rope_casting() || player_.is_attacking() || player_.is_sitting()) {
        return;
    }

    const auto ladder = player_.get_ladder();
    const bool climbing = ladder && player_.is_climbing();
    const bool on_rope = climbing && !ladder->get().is_ladder();
    const bool climb_cast =
        on_rope || (climbing && SkillId::casts_while_climbing(move_id));
    if (!climb_cast) {
        // Leaving the rope must not carry its minimum repeat delay into ground combat.
        rope_skill_delay_ = false;
    }
    if (rope_skill_delay_ || (!player_.can_attack() && !climb_cast)) {
        return;
    }

    const SpecialMove &move = get_move(move_id);

    // Hold-to-charge skills (Grenade): the press starts the charge, the key-up fires it.
    // Only the skill itself is charged - a missing resource or posture shows its red line
    // now instead of silently rooting the character for nothing.
    if (!on_rope && move.is_attack() && move.is_charge_skill()) {
        const auto reason = player_.can_use(move, true);
        if (reason != SpecialMove::ForbidReason::FBR_NONE) {
            ForbidSkillMessage(reason, player_.get_weapontype()).drop();
            return;
        }
        begin_charge(move);
        return;
    }

    cast_move(move_id, 0);
}

void Combat::release_move(int32_t move_id) {
    if (channel_skill_ != 0 && move_id == channel_skill_) {
        // A tap that lets go before the wind-up finished still fires one shot, so a quick
        // press or a touch quick-slot tap is not a dead input.
        if (!channel_firing_) {
            fire_channel_shot(get_move(channel_skill_));
        }

        end_channel(true);
        return;
    }

    if (charge_skill_ == 0 || move_id != charge_skill_) {
        return;
    }

    const auto held = std::chrono::duration_cast<std::chrono::milliseconds>(
                          std::chrono::steady_clock::now() - charge_start_)
                          .count();
    cancel_charge();
    cast_move(move_id,
              static_cast<int32_t>(std::min<int64_t>(held, 0x7FFFFFFF)));
}

void Combat::begin_charge(const SpecialMove &move) {
    charge_skill_ = move.get_id();
    charge_time_ = move.get_charge_time();
    charge_start_ = std::chrono::steady_clock::now();
    charge_ball_ = move.get_bullet(player_, 0);
    charge_ball_.reset();

    // Root the character in a clean stand; Player::set_charging then blocks walking,
    // turning and posture changes until the key is released.
    player_.set_state(Char::State::STAND);
    player_.set_charging(true);
}

void Combat::cancel_charge() {
    if (charge_skill_ == 0) {
        return;
    }

    charge_skill_ = 0;
    charge_time_ = 0;
    charge_ball_ = Animation();
    player_.set_charging(false);
}

void Combat::start_channel(const SpecialMove &move) {
    const ChannelData *channel = move.get_channel();

    if (channel == nullptr || !channel->valid || channel_skill_ != 0) {
        return;
    }

    channel_skill_ = move.get_id();
    channel_firing_ = false;
    channel_prepare_elapsed_ = 0.0f;
    channel_shot_elapsed_ = 0.0f;

    // Root a grounded character in a clean stand, then hand it the skill's looping pose.
    // Airborne casts keep their FALL state; the loop pose still overrides the body look.
    if (player_.get_phobj().onground) {
        player_.set_state(Char::State::STAND);
    }

    player_.begin_channel(channel->action);
    player_.set_afterimage(move.get_id());

    move.apply_channel_useeffects(player_);
    player_.show_attack_effect(channel->prepare, channel->prepare_z);
}

void Combat::update_channel() {
    if (channel_skill_ == 0) {
        return;
    }

    const SpecialMove &move = get_move(channel_skill_);
    const ChannelData *channel = move.get_channel();

    if (channel == nullptr || !channel->valid
        || !player_.is_channeling()
        || player_.get_stats().get_stat(MapleStat::Id::HP) == 0
        || player_.is_sitting()
        || player_.is_climbing()
        || (UI::get().get_state_type() == typeid(UIStateGame)
            && UI::get().is_modal_active())) {
        end_channel(false);
        return;
    }

    move.update_channel_useeffects(Constants::TIMESTEP);

    const float speed = player_.get_real_attackspeed();
    const uint16_t wz_step = static_cast<uint16_t>(
        Constants::TIMESTEP * (speed > 0.0f ? speed : 1.0f));

    if (!channel_firing_) {
        channel_prepare_elapsed_ += static_cast<float>(wz_step);

        if (channel_prepare_elapsed_ < static_cast<float>(channel->prepare_ms)) {
            return;
        }

        channel_firing_ = true;
        channel_shot_elapsed_ = 0.0f;

        // The Use sample starts together with the first arrow/bullet, not during prepare.
        move.start_channel_sound();

        // Rapid Fire loops a wings aura behind the caster with its muzzle flash in front;
        // Hurricane's solo keydown loop is its winged wind aura. All effect runs play at
        // the caster's attack-speed rate.
        if (channel->has_aura) {
            player_.show_looping_attack_effect(
                CHANNEL_FX_AURA, channel->keydown0, channel->aura_z);
        }
        player_.show_looping_attack_effect(
            CHANNEL_FX_MAIN, channel->keydown, channel->keydown_z);

        fire_channel_shot(get_move(channel_skill_));
        return;
    }

    channel_shot_elapsed_ += channel->shot_scaled
        ? static_cast<float>(wz_step)
        : static_cast<float>(Constants::TIMESTEP);
    const float interval = static_cast<float>(
        std::max<int32_t>(1, channel->shot_interval_ms));

    while (channel_skill_ != 0 && channel_shot_elapsed_ >= interval) {
        channel_shot_elapsed_ -= interval;
        fire_channel_shot(get_move(channel_skill_));
    }
}

void Combat::fire_channel_shot(const SpecialMove &move) {
    const SpecialMove::ForbidReason reason = player_.can_use(move, true);

    if (reason != SpecialMove::ForbidReason::FBR_NONE) {
        if (reason == SpecialMove::ForbidReason::FBR_MPCOST
            || reason == SpecialMove::ForbidReason::FBR_BULLETCOST) {
            ForbidSkillMessage(reason, player_.get_weapontype()).drop();
        }

        end_channel(true);
        return;
    }

    // Every shot is its own settlement, so its hit sample gets a fresh budget.
    move.reset_hit_budget();
    apply_move(move, false, 0, true);
}

void Combat::end_channel(bool play_end) {
    if (channel_skill_ == 0) {
        return;
    }

    const int32_t skill = channel_skill_;
    const ChannelData *channel = get_move(skill).get_channel();

    channel_skill_ = 0;
    channel_firing_ = false;
    channel_prepare_elapsed_ = 0.0f;
    channel_shot_elapsed_ = 0.0f;

    get_move(skill).stop_channel_useeffects();
    player_.remove_attack_effect(CHANNEL_FX_AURA);
    player_.remove_attack_effect(CHANNEL_FX_MAIN);

    if (play_end && channel != nullptr && channel->valid) {
        player_.show_attack_effect(channel->keydownend, channel->end_z);
    }

    player_.end_channel();
}

void Combat::cast_move(int32_t move_id, int32_t charge_ms) {
    if (player_.has_buff(Buffstat::Id::DARKSIGHT)) {
        return;
    }

    // Passive skills have no cast of their own. 三连射杀 (5210000) is the passive
    // enhancement of 双弹射击 (5001003), which borrows its data below.
    if (move_id != 0 && SkillData::get(move_id).is_passive()) {
        return;
    }

    if (move_id == SkillId::DOUBLE_SHOT_PIRATE
        && player_.get_skilllevel(SkillId::BURST_FIRE) > 0) {
        // With 三连射杀 learnt, 双弹射击 casts as 5210000: its three-bullet stats,
        // triplefire action, effect/hit frames and ball sprite all come from that node.
        move_id = SkillId::BURST_FIRE;
    }

    if (player_.is_rope_casting() || player_.is_attacking() || player_.is_sitting()
        || player_.is_prone_cast()) {
        // The placement prone (投弹攻击) also swallows attack input: a held key must not
        // degenerate into a basic swing right after the plant.
        return;
    }

    const auto ladder = player_.get_ladder();
    const bool climbing = ladder && player_.is_climbing();
    const bool on_rope = climbing && !ladder->get().is_ladder();
    const bool climb_cast =
        on_rope || (climbing && SkillId::casts_while_climbing(move_id));
    if (!climb_cast) {
        // Leaving the rope must not carry its minimum repeat delay into ground combat.
        rope_skill_delay_ = false;
    }
    if (rope_skill_delay_ || (!player_.can_attack() && !climb_cast)) {
        return;
    }

    const SpecialMove *move = &get_move(move_id);
    if (climb_cast && (move->is_attack() || !move->is_skill()
                       || (!SkillData::get(move_id).is_buff()
                           && !SkillId::casts_while_climbing(move_id)))) {
        // Only explicitly classified player buffs (on a rope) and explicitly listed
        // climb-castable skills (治疗术) can use the rope/ladder exception.
        // Reject debuffs/utility skills and attacks before resource/prone fallbacks.
        return;
    }

    const bool riding_battleship = player_.is_riding_battleship();
    if (riding_battleship) {
        if (move_id == SkillId::Id::BATTLE_SHIP) {
            // Using 武装 again leaves the battleship; the server owns the buff.
            CancelBuffPacket(SkillId::Id::BATTLE_SHIP).dispatch();
            return;
        }
        if (!move->is_skill()) {
            // No basic gun swing while the battleship is out.
            return;
        }
    }

    if (SkillId::is_teleport_skill(move_id)) {
        // Teleport needs a held direction to aim and a reachable platform to land on.
        // Otherwise refuse silently - no MP spent, no effect, no message.
        const int32_t level = player_.get_skilllevel(move_id);
        const int32_t distance =
            SkillData::get(move_id).get_stats(level).teleport_range;
        Point<int16_t> dest;
        if (!teleport_.destination(distance, dest)) {
            return;
        }
    }

    if (move_id == SkillId::Id::FLASH_JUMP && !player_.can_flash_jump()) {
        // 二段跳 is an airborne skill: on the ground, or already spent since this take-off,
        // the key refuses silently - no MP spent, no effect, no message.
        return;
    }

    const auto requested_reason = player_.can_use(*move, true);
    if (requested_reason != SpecialMove::FBR_NONE
        && requested_reason != SpecialMove::FBR_MPCOST
        && requested_reason != SpecialMove::FBR_BULLETCOST) {
        // Only resource/posture failures can degenerate. Do not bypass skill ownership,
        // weapon requirements, cooldowns or the ground requirement through a basic swing.
        ForbidSkillMessage(requested_reason, player_.get_weapontype()).drop();
        return;
    }

    // An attack the character has not the MP for swings instead, so an attack key never dead-presses.
    // The red line still says why the skill did not go off.
    if (move->is_attack()
        && player_.can_use(*move) == SpecialMove::ForbidReason::FBR_MPCOST) {
        ForbidSkillMessage(SpecialMove::ForbidReason::FBR_MPCOST,
                           player_.get_stats().get_weapontype())
            .drop();
        move = &get_move(0);
    }

    // Prone carries no skill swing either; the same key still means an attack, so it degenerates to
    // the basic one instead of being refused.
    if (move->is_attack() && move->is_skill() && player_.is_prone()) {
        move = &get_move(0);
    }

    // Holding DOWN drops the character into PRONE, but that is also the input for a downward
    // Teleport. The first can_use above already ignored prone; the second one must not
    // re-introduce the block for a teleport, which is never an attack and never degenerates.
    const bool is_teleport = SkillId::is_teleport_skill(move->get_id());
    SpecialMove::ForbidReason reason = player_.can_use(*move, is_teleport);
    const Weapon::Type weapontype = player_.get_weapontype();
    const bool bow = weapontype == Weapon::BOW || weapontype == Weapon::CROSSBOW;
    const bool claw = weapontype == Weapon::CLAW;
    const bool gun = weapontype == Weapon::GUN;
    const bool ammo_weapon = weapontype == Weapon::BOW || weapontype == Weapon::CROSSBOW
                            || weapontype == Weapon::CLAW;
    bool close = move->is_attack() && SkillId::bow_melee(move->get_id());

    // Out of arrows/bolts/stars, a skill that needs them still warns why it did not fire even
    // though the key swings instead; the basic attack stays silent. display_message throttles
    // repeats per type (MESSAGE_COOLDOWN_), so holding the key does not spam the red line.
    if (ammo_weapon && move->is_skill() && reason == SpecialMove::FBR_BULLETCOST) {
        ForbidSkillMessage(SpecialMove::FBR_BULLETCOST, weapontype).drop();
    }

    if (bow && move->is_attack() && SkillId::bow_has_minimum_range(move->get_id())
        && !riding_battleship
        && (reason == SpecialMove::FBR_NONE || reason == SpecialMove::FBR_BULLETCOST)
        && has_close_ranged_target()) {
        // Use the basic move in its entirety: no skill MP, multiplier, effect or projectile.
        // Invalid/unlearned/cooling skills and locked airborne shots cannot enter this fallback.
        move = &get_move(0);
        close = true;
        reason = player_.can_use(*move);
        if (reason == SpecialMove::FBR_BULLETCOST) {
            reason = SpecialMove::FBR_NONE; // A weapon swing does not consume arrows.
        }
    }

    // A claw has the bow's minimum range: the star cannot leave at a mob the character is
    // standing on, so the key swings the claw instead of throwing. The whole skill is
    // dropped - no MP, multiplier, effect or star is spent.
    if (claw && move->is_attack() && SkillId::claw_has_minimum_range(move->get_id())
        && !riding_battleship
        && (reason == SpecialMove::FBR_NONE || reason == SpecialMove::FBR_BULLETCOST)
        && has_close_ranged_target()) {
        move = &get_move(0);
        close = true;
        reason = player_.can_use(*move);
        if (reason == SpecialMove::FBR_BULLETCOST) {
            reason = SpecialMove::FBR_NONE; // A claw swing does not consume stars.
        }
    }

    // A gun shares that minimum range: the bullet cannot leave at a mob the character is
    // standing on, so the key swings the gun instead. The skill is dropped whole - no MP,
    // multiplier, effect or bullet is spent.
    if (gun && move->is_attack() && SkillId::gun_has_minimum_range(move->get_id())
        && !riding_battleship
        && (reason == SpecialMove::FBR_NONE || reason == SpecialMove::FBR_BULLETCOST)
        && has_close_ranged_target()) {
        move = &get_move(0);
        close = true;
        reason = player_.can_use(*move);
        if (reason == SpecialMove::FBR_BULLETCOST) {
            reason = SpecialMove::FBR_NONE; // A gun swing does not consume bullets.
        }
    }

    // Out of arrows, bolts or throwing stars, a bow/crossbow/claw still answers the attack key:
    // swing it as a degenerate melee attack instead of dead-pressing. prepare_attack turns the
    // empty projectile slot into a CLOSE swing; fall back to the basic move so the failed skill
    // spends no MP, multiplier or effect. Ownership/weapon/cooldown refusals never reach here.
    if (ammo_weapon && move->is_attack() && reason == SpecialMove::FBR_BULLETCOST) {
        move = &get_move(0);
        close = true;
        reason = SpecialMove::FBR_NONE;
    }

    if (reason == SpecialMove::ForbidReason::FBR_NONE) {
        const ChannelData *channel = move->get_channel();

        if (!close && channel != nullptr && channel->valid) {
            start_channel(*move);
        } else {
            apply_move(*move, close, charge_ms);
        }
    } else {
        ForbidSkillMessage(reason, weapontype).drop();
    }
}

bool Combat::has_close_ranged_target() const {
    const Point<int16_t> origin = player_.get_attack_origin();
    const bool toleft = !player_.getflip();
    // Candidate afterimage lt/rb share the physical feet anchor with the melee hitbox.
    // Preserve their intersection's offsets; only mirror horizontally for facing.
    Rectangle<int16_t> range = player_.get_look().get_degenerate_range();

    if (range.empty()) {
        return false;
    }

    if (toleft) {
        range = { static_cast<int16_t>(origin.x() + range.left()),
                  static_cast<int16_t>(origin.x() + range.right()),
                  static_cast<int16_t>(origin.y() + range.top()),
                  static_cast<int16_t>(origin.y() + range.bottom()) };
    } else {
        range = { static_cast<int16_t>(origin.x() - range.right()),
                  static_cast<int16_t>(origin.x() - range.left()),
                  static_cast<int16_t>(origin.y() + range.top()),
                  static_cast<int16_t>(origin.y() + range.bottom()) };
    }
    for (const auto &entry : *mobs_.get_mobs()) {
        const auto *mob = static_cast<const Mob *>(entry.second.get());

        if (mob && mob->is_alive() && mob->is_in_range(range)) {
            return true;
        }
    }

    return false;
}

void Combat::apply_move(const SpecialMove &move,
                        bool close,
                        int32_t charge_ms,
                        bool channel_shot) {
    if (move.is_attack()) {
        if (move.get_id() == SkillId::MESO_EXPLOSION) {
            apply_meso_explosion(move);
            return;
        }

        Attack attack = player_.prepare_attack(move.get_id(), close);
        // Skill::apply_stats caps this and derives the charge share the blast grows by.
        attack.charge = charge_ms;

        const BombData bomb = move.get_bomb();
        if (bomb.valid()) {
            // 投弹攻击 plants a bomb instead of shooting: the cast is the prone placement,
            // the blast and its damage packet wait for the fuse.
            move.apply_useeffects(player_);
            move.apply_actions(player_, attack.type);

            player_.set_afterimage(move.get_id());

            move.apply_stats(player_, attack);

            attack.origin = player_.get_attack_origin();
            place_bomb(move, attack);
            return;
        }

        if (!channel_shot) {
            move.apply_useeffects(player_);
            spawn_anchored_use_effects(move, player_);
            move.apply_actions(player_, attack.type);

            player_.set_afterimage(move.get_id());
            schedule_extra_attack_sounds(move, player_);
        }

        apply_screen_shake(move, player_);

        move.apply_stats(player_, attack);

        // All hit ranges share the physical feet anchor, independent of animation/action move.
        attack.origin = player_.get_attack_origin();

        // A projectile with nothing to hit runs to the far edge of this attack's own hit strip,
        // read after apply_stats: a skill's lt/rb from the img - 蜗牛投掷术 flies to its defined 464
        // and never rides the bow's bonus - scaled by the range percentage the same node carries,
        // or the weapon's straight-shot band for a plain shot, which 远程箭 lengthens.
        if (attack.bullet != 0) {
            attack.shootdistance = static_cast<int16_t>(
                std::max<int32_t>(static_cast<int32_t>(-attack.range.left() * attack.hrange),
                                  attack.range.right()));
        }

        Point<int16_t> origin = attack.origin;
        Rectangle<int16_t> range = attack.range;
        auto hrange = static_cast<int16_t>(range.left() * attack.hrange);

        if (attack.toleft) {
            range = { static_cast<int16_t>(origin.x() + hrange),
                      static_cast<int16_t>(origin.x() + range.right()),
                              static_cast<int16_t>(origin.y() + range.top()),
                                      static_cast<int16_t>(origin.y() + range.bottom()) };
        } else {
            range = { static_cast<int16_t>(origin.x() - range.right()),
                    static_cast<int16_t>(origin.x() - hrange),
                            static_cast<int16_t>(origin.y() + range.top()),
                                    static_cast<int16_t>(origin.y() + range.bottom()) };
        }

        // This approach should also make it easier to implement PvP
        uint8_t mobcount = attack.mobcount;
        AttackResult result = attack;

        const Point<int16_t> physical_origin = player_.get_position();
        const bool projectile = attack.bullet != 0;
        // Skills without img lt/rb and ordinary projectile attacks use a feet-origin cone
        // plus a full-height tail, including non-projectile skills with a fallback range.
        // Explicit img/afterimage rectangles retain their bounds, multipliers and facing.
        const bool tapered = !attack.preserve_rectangular_range
                             && (move.is_skill() || projectile);
        AttackHitbox hitbox = tapered
            ? AttackHitbox::cone_with_rectangular_tail(
                  range, origin, attack.toleft, Constants::DEFAULT_ATTACK_TAPER_LENGTH)
            : AttackHitbox(range);

#ifdef MS_DEBUG_HITBOXES
        debug_attack_hitbox_ = hitbox;
#endif

        MapObjects *mob_objs = mobs_.get_mobs();
        MapObjects *reactor_objs = reactors_.get_reactors();

        // Boxes, fruits and coconuts only break to a basic melee swing; skills and
        // ranged/magic attacks pass through them.
        const bool can_hit_reactors =
            attack.skill == 0 && attack.type == Attack::Type::CLOSE;

        // Poison Mist is cast as a magic attack packet so the server runs the skill's
        // applyTo and spawns the ground mist, but the skill itself deals no direct
        // damage - every monster inside the lt/rb box is only poisoned by the mist.
        const bool ground_mist = move.get_id() == SkillId::POISON_MIST;

        std::vector<int32_t> mob_targets;
        std::vector<int32_t> reactor_targets;
        const ThrowEffectData toss = move.get_throw_effect();
        const bool lobbed = toss.valid() && SkillId::is_ltrb_blast(move.get_id());

        if (!ground_mist) {
            if (lobbed) {
                // Ground-targeted lob: nothing is aimed at. The bomb lands `distance` px
                // ahead on the floor - from the uncharged throw up to the full-charge one,
                // so the box always covers the ground from just in front of the player -
                // and the charge-scaled box around that landing point decides the victims
                // (none, when nothing stands there).
                int32_t throw_distance = toss.distance;

                if (toss.charged_distance > toss.distance
                    && attack.charge_fraction > 0.0f) {
                    throw_distance = static_cast<int32_t>(std::lround(
                        toss.distance
                        + (toss.charged_distance - toss.distance)
                              * attack.charge_fraction));
                }

                // Land on the first surface the drawn arc actually meets, not a point
                // picked by dropping from the caster's feet level: an uphill slope ahead
                // sits above that level and would otherwise resolve to the map floor,
                // letting the bomb pass through it.
                //
                // The arc the bomb draws is the muzzle->landing chord lifted by
                // `throw/height`, so the landing must be found on that same chord. A throw
                // aimed downhill ends far below the caster's feet; the flat-ground chord
                // never reaches the platforms under it, so it skims over them and the bomb
                // visually passes through them before the fallback point. Re-fit the landing
                // until the chord no longer crosses anything before the landing itself.
                const Physics &physics = Stage::get().get_physics();
                const Point<int16_t> muzzle =
                    Bullet::muzzle(physical_origin, attack.toleft);
                const int16_t reach_x = static_cast<int16_t>(
                    physical_origin.x()
                    + (attack.toleft ? -throw_distance : throw_distance));

                // Candidate: whatever surface sits under the reach column, probed from above
                // the nominal arc so rising ground is found too. Over a gap there is nothing
                // to land on, so keep the flat-ground height there instead of aiming the
                // chord at the map's bottom border, which would dive through the ledge the
                // caster is standing on.
                const Point<int16_t> reach_probe(reach_x, static_cast<int16_t>(
                    std::min(muzzle.y(), physical_origin.y()) - toss.height - 24));
                Point<int16_t> landing = physics.has_ground_below(reach_probe)
                    ? physics.get_y_below(reach_probe)
                    : Point<int16_t>(reach_x, physical_origin.y());

                for (int pass = 0; pass < 4; ++pass) {
                    const int32_t span = std::max<int32_t>(
                        1, std::abs(landing.x() - muzzle.x()));
                    const bool to_right = landing.x() > muzzle.x();
                    // Above the whole chord, so a slope the bomb is already under counts,
                    // while anything higher (a ceiling it flies beneath) does not.
                    const int16_t probe_y = static_cast<int16_t>(
                        std::min(muzzle.y(), landing.y()) - toss.height - 24);
                    Point<int16_t> hit = landing;
                    bool found = false;

                    // One-pixel columns: a ledge the arc only grazes for a few pixels must
                    // still stop it, so an 8-pixel stride is not enough.
                    for (int32_t dx = 1; dx <= span; ++dx) {
                        const float s =
                            static_cast<float>(dx) / static_cast<float>(span);
                        const int16_t x = static_cast<int16_t>(
                            muzzle.x() + (to_right ? dx : -dx));
                        const int16_t arc_y = static_cast<int16_t>(std::lround(
                            muzzle.y() + (landing.y() - muzzle.y()) * s
                            - toss.height * 4.0f * s * (1.0f - s)));
                        const int16_t surface =
                            physics.get_y_below(Point<int16_t>(x, probe_y)).y();

                        if (surface <= arc_y) {
                            hit = Point<int16_t>(x, surface);
                            found = true;
                            break;
                        }
                    }

                    if (!found || hit.x() == landing.x()) {
                        break;
                    }

                    landing = hit;
                }
                result.blast_position = landing;

                Rectangle<int16_t> box = attack.blast_range.empty()
                    ? SkillData::get(move.get_id())
                          .get_stats(player_.get_skilllevel(move.get_id()))
                          .range
                    : attack.blast_range;
                box.shift(landing);

                const size_t cap = static_cast<size_t>(
                    std::max<int32_t>(1, std::min<int32_t>(15, attack.mobcount)));

                for (const auto &entry : *mob_objs) {
                    if (mob_targets.size() >= cap) {
                        break;
                    }
                    const auto *mob = static_cast<const Mob *>(entry.second.get());
                    if (mob && mob->is_alive() && box.contains(mob->get_position())) {
                        mob_targets.push_back(mob->get_oid());
                    }
                }

                if (can_hit_reactors) {
                    for (const auto &entry : *reactor_objs) {
                        const auto *reactor =
                            static_cast<const Reactor *>(entry.second.get());
                        if (reactor && reactor->is_hittable()
                            && box.contains(reactor->get_position())) {
                            reactor_targets.push_back(reactor->get_oid());
                        }
                    }
                }

                mobcount = static_cast<uint8_t>(mob_targets.size());

                // The judgment area is this box, not the forward strip: point the shared
                // debug hitbox at it so the target snapshots below test the real area.
                hitbox = AttackHitbox(box);

#ifdef MS_DEBUG_HITBOXES
                // Red box while the swing plays, then orange until the bomb has landed:
                // the timer covers windup + flight + a short after-landing margin.
                debug_attack_hitbox_ = hitbox;
                debug_explosion_range_ = box;
                debug_explosion_range_timer_.set_for(
                    static_cast<int64_t>(player_.get_attackdelay(0))
                    + toss.time_ms + 300);
#endif
            } else {
            const bool chain_lightning = SkillId::is_chain_lightning(result.skill);
            const uint8_t first_targets =
                static_cast<uint8_t>(chain_lightning ? 1 : mobcount);
            if ((move.get_id() == SkillId::RUSH_HERO
                 || move.get_id() == SkillId::ASSAULTER)
                && player_.get_phobj().onground) {
                mob_targets = find_rush_targets(mob_objs, attack, physical_origin);
            } else {
                mob_targets = find_closest(mob_objs, hitbox, physical_origin,
                                           first_targets, true);
            }

            if (chain_lightning && !mob_targets.empty()) {
                // The bolt lands on the nearest mob in the cast strip and then jumps
                // from victim to victim: each hop picks the nearest other mob around
                // the previous victim. A hop may not leave the whole chain outside the
                // server's magic distance check, or the cast would trip its distance
                // alarm - far-away mobs simply stop the chain instead.
                Point<int16_t> anchor =
                    mobs_.get_mob_body_position(mob_targets.front());

                while (mob_targets.size() < mobcount) {
                    int32_t next = -1;
                    double nearest = Constants::CHAIN_LIGHTNING_JUMP_DISTANCE;

                    for (const auto &entry : *mob_objs) {
                        const auto *mob =
                            static_cast<const Mob *>(entry.second.get());

                        if (!mob || !mob->is_alive()) {
                            continue;
                        }

                        const int32_t oid = mob->get_oid();
                        if (std::find(mob_targets.begin(), mob_targets.end(), oid)
                            != mob_targets.end()) {
                            continue;
                        }

                        const Point<int16_t> feet = mob->get_position();
                        if (std::hypot(feet.x() - physical_origin.x(),
                                       feet.y() - physical_origin.y())
                            > Constants::CHAIN_LIGHTNING_MAX_CAST_DISTANCE) {
                            continue;
                        }

                        const Point<int16_t> body =
                            mobs_.get_mob_body_position(oid);
                        const double distance =
                            std::hypot(body.x() - anchor.x(),
                                       body.y() - anchor.y());

                        if (distance <= nearest) {
                            nearest = distance;
                            next = oid;
                        }
                    }

                    if (next < 0) {
                        break;
                    }

                    mob_targets.push_back(next);
                    anchor = mobs_.get_mob_body_position(next);
                }

                result.chain_targets = mob_targets;
            }

            if (can_hit_reactors) {
                reactor_targets =
                    find_closest(reactor_objs, hitbox, physical_origin, mobcount, false);
            }
            }
        }

#ifdef MS_DEBUG_HITBOXES
        // No update has intervened since selection; freeze only intersecting world bounds
        // before send_attack can calculate damage or change a mob's state.
        debug_targets_.clear();
        for (const auto &entry : *mob_objs) {
            const auto *mob = static_cast<const Mob *>(entry.second.get());
            if (!mob) {
                continue;
            }
            const auto bounds = mob->get_hit_bounds();
            if (!hitbox.overlaps(bounds)) {
                continue;
            }

            const int32_t oid = mob->get_oid();
            DebugTarget snapshot { bounds, DebugTarget::State::TARGET_LIMIT };
            const char *state = "TARGET_LIMIT";
            if (std::find(mob_targets.begin(), mob_targets.end(), oid) != mob_targets.end()) {
                snapshot.state = DebugTarget::State::SELECTED;
                state = "SELECTED";
            } else if (!mob->is_alive()) {
                snapshot.state = DebugTarget::State::NOT_ALIVE;
                state = "NOT_ALIVE";
            }
            debug_targets_.push_back(snapshot);
            __android_log_print(
                ANDROID_LOG_DEBUG, "HitboxDebug",
                "Selection oid=%d state=%s bounds=(left=%d,right=%d,top=%d,bottom=%d) "
                "skill=%d facing=%s",
                static_cast<int>(oid), state,
                static_cast<int>(bounds.left()), static_cast<int>(bounds.right()),
                static_cast<int>(bounds.top()), static_cast<int>(bounds.bottom()),
                static_cast<int>(move.get_id()), attack.toleft ? "left" : "right");
        }
#endif

        // Impact-centred lt/rb skills choose their targets here, like every other skill. The
        // arrow lands on the nearest mob in its bow strip; the WZ lt/rb rectangle around that
        // body centre is the real blast area. find_closest() may also have picked mobs further
        // along the bow strip - those are NOT blast victims and are dropped below. The attack
        // packet encodes numAttacked in 4 bits, so cap the total at 15, like the server.
        // Grenade is not on the server's 15-mob whitelist, so its blast stays within the
        // skill's own mobCount. The rectangle is attack.blast_range, already grown by the charge.
        // Lobbed skills already selected their box victims above and have no anchor mob.
        if (!lobbed && SkillId::is_ltrb_blast(result.skill) && !mob_targets.empty()) {
            const Point<int16_t> centre = mobs_.get_mob_body_position(mob_targets.front());
            result.blast_position = centre;

            const Rectangle<int16_t> blast = attack.blast_range.empty()
                ? SkillData::get(move.get_id())
                      .get_stats(player_.get_skilllevel(move.get_id()))
                      .range
                : attack.blast_range;
            const size_t blast_limit = SkillId::blast_hits_mobcount(move.get_id())
                ? static_cast<size_t>(std::max<int32_t>(1, attack.mobcount))
                : 15;

            if (!blast.empty()) {
                Rectangle<int16_t> blast_box = blast;
                blast_box.shift(centre);

                // Keep the impact anchor (it defines the box) and discard any bow-strip
                // target the blast rectangle does not cover.
                mob_targets.erase(
                    std::remove_if(mob_targets.begin() + 1, mob_targets.end(),
                                   [&](int32_t oid) {
                                       auto mob = mob_objs->get<Mob>(oid);
                                       return !mob || !mob->get().is_alive()
                                              || !blast_box.contains(
                                                  mob->get().get_position());
                                   }),
                    mob_targets.end());

                for (const auto &entry : *mob_objs) {
                    if (mob_targets.size() >= blast_limit) {
                        break;
                    }
                    const auto *mob = static_cast<const Mob *>(entry.second.get());
                    if (!mob || !mob->is_alive()) {
                        continue;
                    }
                    const int32_t oid = mob->get_oid();
                    if (std::find(mob_targets.begin(), mob_targets.end(), oid)
                        != mob_targets.end()) {
                        continue;
                    }
                    if (blast_box.contains(mob->get_position())) {
                        mob_targets.push_back(oid);
                    }
                }

                mobcount = static_cast<uint8_t>(
                    std::min<size_t>(blast_limit, mob_targets.size()));
            }
        }

        // 影分身 (4111002) makes the clone land one extra hit per line. The WZ level node
        // gives two shares: `x` for basic attacks and `y` for skill attacks. The buff packet's
        // value is the `x` the server actually applied, which covers GM-buffed levels too.
        int16_t shadow_pct = 0;
        if (player_.has_buff(Buffstat::Id::SHADOWPARTNER)) {
            const int16_t buff_pct =
                player_.get_buff_value(Buffstat::Id::SHADOWPARTNER);
            const SkillData::Stats &shadow_stats =
                SkillData::get(SkillId::SHADOW_PARTNER)
                    .get_stats(player_.get_skilllevel(SkillId::SHADOW_PARTNER));

            shadow_pct = attack.skill != 0 ? static_cast<int16_t>(shadow_stats.y)
                                           : buff_pct;
            if (shadow_pct <= 0) {
                shadow_pct = buff_pct;
            }
        }

        if (shadow_pct > 0 && move.get_id() != SkillId::TAUNT) {
            // The packet's numDamage nibble must match the doubled line list, and the
            // targetless projectile path draws one star per declared hit.
            result.hitcount =
                static_cast<uint8_t>(std::min<int32_t>(15, attack.hitcount * 2));
        }

        mobs_.send_attack(result, attack, mob_targets, shadow_pct);
        result.attacker = player_.get_oid();
        extract_effects(player_, move, result);

        apply_use_movement(move);
        apply_result_movement(move, result);

        result.hitdelay = muzzle_shot_delay(move, player_, attack.hitcount, 0);

        fn_attack(result);

        if (!reactor_targets.empty()) {
            if (auto reactor =
                    reactor_objs->get<Reactor>(reactor_targets.at(0))) {
                fn_damage_reactor(reactor->get().get_oid(),
                                  player_.get_position(),
                                  0,
                                  0);
            }
        }
    } else {
#ifdef MS_DEBUG_HITBOXES
        debug_attack_hitbox_.reset();
        debug_targets_.clear();
#endif
        int32_t moveid = move.get_id();
        int32_t level = player_.get_skills().get_level(moveid);
        const auto &skillstats = SkillData::get(moveid).get_stats(level);
        if (skillstats.item_con_no > 0
            && player_.get_inventory().get_total_item_count(skillstats.item_con)
                   < skillstats.item_con_no) {
            InChatMessage(Messages::SKILL_NOITEM).drop();
            return;
        }

#ifdef MS_DEBUG_HITBOXES
        debug_slow_range_.reset();
        debug_slow_range_timer_ = false;
        if (moveid == SkillId::SLOW_FP && !skillstats.range.empty()) {
            // Mirror exactly like StatEffect::calculateBoundingBox: the WZ box extends left
            // as authored, a right-facing caster flips it, then it is anchored at the feet.
            Rectangle<int16_t> box = skillstats.range;
            if (player_.getflip()) {
                box = Rectangle<int16_t>(static_cast<int16_t>(-box.right()),
                                         static_cast<int16_t>(-box.left()),
                                         box.top(), box.bottom());
            }
            box.shift(player_.get_position());
            debug_slow_range_ = box;
            debug_slow_range_timer_.set_for(SLOW_DEBUG_RANGE_MS);
        }
#endif

        move.apply_useeffects(player_);
        if (moveid == SkillId::Id::BATTLE_SHIP) {
            // The rider boards only after the summon effect reaches its ship frame.
            player_.begin_battleship_summon();
        }
        if (moveid == SkillId::OAK_BARREL) {
            // The barrel morph appears only after the cast effect finishes.
            player_.begin_oak_barrel_morph();
        }
        if (player_.is_climbing()) {
            // The cast action runs off-screen: lock only skills that also lock ground movement,
            // without making attacking_ prevent damage from releasing the rope.
            player_.begin_rope_cast(move);
            rope_skill_delay_.set_for(ROPE_SKILL_DELAY_MS);
        } else {
            move.apply_actions(player_, Attack::Type::MAGIC);
        }

        // Teleport moves the player without an attack result, so it is applied here.
        apply_use_movement(move);

        if (SkillData::get(moveid).is_summon()) {
            // The server spawns the summon only when USE_SKILL carries the cast position;
            // the summon appears where the caster stands, facing the caster's direction.
            fn_use_skill(moveid, level, player_.get_position(), !player_.getflip());
        } else {
            fn_use_skill(moveid, level);
        }

        if (moveid == SkillId::CLERIC_HEAL) {
            apply_heal_attack(move, level);
        }
    }
}

void Combat::apply_heal_attack(const SpecialMove &move, int32_t level) {
    const SkillData::Stats stats = SkillData::get(SkillId::CLERIC_HEAL).get_stats(level);
    if (stats.range.empty() || stats.mobcount == 0 || stats.hp <= 0) {
        return;
    }

    const Point<int16_t> origin = player_.get_attack_origin();
    const bool toleft = !player_.getflip();
    Rectangle<int16_t> box = stats.range;
    if (!toleft) {
        box = Rectangle<int16_t>(static_cast<int16_t>(-box.right()),
                                 static_cast<int16_t>(-box.left()),
                                 box.top(), box.bottom());
    }
    box.shift(origin);

    std::vector<std::pair<uint16_t, int32_t>> candidates;
    for (const auto &entry : *mobs_.get_mobs()) {
        const auto *mob = static_cast<const Mob *>(entry.second.get());
        if (mob && mob->is_alive() && mob->is_undead() && mob->is_in_range(box)) {
            candidates.emplace_back(mob->get_position().distance(origin), mob->get_oid());
        }
    }
    if (candidates.empty()) {
        return;
    }
    std::sort(candidates.begin(), candidates.end());

    const size_t cap = static_cast<size_t>(
        std::max<int32_t>(1, std::min<int32_t>(15, stats.mobcount)));
    std::vector<int32_t> mob_targets;
    mob_targets.reserve(std::min(cap, candidates.size()));
    for (const auto &[distance, oid] : candidates) {
        if (mob_targets.size() >= cap) {
            break;
        }
        mob_targets.push_back(oid);
    }

    // Same upper bound the server computes for a reported heal hit: the skill's heal
    // percentage applied to the INT/LUK/magic base.
    const int32_t total_int = player_.get_stats().get_total(EquipStat::Id::INT);
    const int32_t total_luk = player_.get_stats().get_total(EquipStat::Id::LUK);
    const int32_t total_magic = player_.get_stats().get_total(EquipStat::Id::MAGIC);
    const int64_t base = std::llround(
        (static_cast<double>(total_int) * 4.8 + static_cast<double>(total_luk) * 4.0)
        * static_cast<double>(total_magic) / 1000.0);
    const int64_t bound = std::max<int64_t>(1, base * stats.hp / 100);

    Attack attack;
    attack.type = Attack::Type::MAGIC;
    attack.damagetype = Attack::DamageType::DMG_MAGIC;
    attack.mindamage = static_cast<double>(bound);
    attack.maxdamage = static_cast<double>(bound);
    attack.critical = 0.0f;
    attack.critdamage = 1.0f;
    // Heal damage never misses; a high accuracy keeps Mob::calculate_damage from rolling one.
    attack.accuracy = 1000000;
    attack.hitcount = 1;
    attack.mobcount = stats.mobcount;
    attack.skill = SkillId::CLERIC_HEAL;
    attack.skilllevel = level;
    attack.playerlevel = player_.get_level();
    attack.speed = static_cast<uint8_t>(player_.get_integer_attackspeed());
    attack.origin = origin;
    attack.toleft = toleft;
    attack.range = stats.range;
    attack.hrange = 1.0f;
    attack.preserve_rectangular_range = true;

    AttackResult result(attack);
    result.attacker = player_.get_oid();
    result.toleft = toleft;

    mobs_.send_attack(result, attack, mob_targets, 0);
    if (result.damage_lines.empty()) {
        return;
    }

    extract_effects(player_, move, result);
    result.hitdelay = player_.get_attackdelay(0);
    fn_attack(result);
}

void Combat::apply_meso_explosion(const SpecialMove &move) {
    const int32_t skill_id = move.get_id();
    const int32_t level = player_.get_skilllevel(skill_id);
    const SkillData::Stats stats = SkillData::get(skill_id).get_stats(level);

    if (stats.range.empty() || stats.attackcount <= 0) {
        return;
    }

    const Point<int16_t> origin = player_.get_attack_origin();
    const bool toleft = !player_.getflip();
    Rectangle<int16_t> box = stats.range;
    box = toleft
        ? Rectangle<int16_t>(
              static_cast<int16_t>(origin.x() + box.left()),
              static_cast<int16_t>(origin.x() + box.right()),
              static_cast<int16_t>(origin.y() + box.top()),
              static_cast<int16_t>(origin.y() + box.bottom()))
        : Rectangle<int16_t>(
              static_cast<int16_t>(origin.x() - box.right()),
              static_cast<int16_t>(origin.x() - box.left()),
              static_cast<int16_t>(origin.y() + box.top()),
              static_cast<int16_t>(origin.y() + box.bottom()));

    MapDrops &drops = Stage::get().get_drops();
    const int32_t owner = player_.get_oid();
    const int32_t party_id = Party::get().id();
    std::vector<MapDrops::ExplodableMeso> mesos =
        drops.find_explodable_mesos(box, owner, party_id);

    std::sort(mesos.begin(), mesos.end(),
              [&](const MapDrops::ExplodableMeso &a,
                  const MapDrops::ExplodableMeso &b) {
                  const double da = std::hypot(
                      static_cast<double>(a.position.x()) - origin.x(),
                      static_cast<double>(a.position.y()) - origin.y());
                  const double db = std::hypot(
                      static_cast<double>(b.position.x()) - origin.x(),
                      static_cast<double>(b.position.y()) - origin.y());
                  return da < db;
              });

    const size_t meso_cap = static_cast<size_t>(stats.attackcount);
    if (mesos.size() > meso_cap) {
        mesos.resize(meso_cap);
    }

    Attack attack = player_.prepare_attack(skill_id, false);
    attack.type = Attack::CLOSE;
    attack.bullet = 0;

    move.apply_useeffects(player_);
    spawn_anchored_use_effects(move, player_);
    move.apply_actions(player_, attack.type);
    player_.set_afterimage(skill_id);
    schedule_extra_attack_sounds(move, player_);
    apply_screen_shake(move, player_);
    move.apply_stats(player_, attack);
    attack.origin = player_.get_attack_origin();

    // Each exploded coin bursts around itself: the blast box is that drop's icon texture
    // (coin / bill / money bag) expanded by 50 px on every side, computed by
    // MesoDrop::explosion_bounds(). A monster overlapping a coin's blast takes that coin's
    // damage; one cast still hits at most mobCount distinct monsters.
    std::vector<Rectangle<int16_t>> blast_boxes;
    blast_boxes.reserve(mesos.size());
    for (const auto &meso : mesos) {
        blast_boxes.push_back(meso.blast_range);
    }

#ifdef MS_DEBUG_HITBOXES
    debug_meso_range_ = box;
    debug_meso_blast_ranges_ = blast_boxes;
    debug_meso_range_timer_.set_for(MESO_DEBUG_RANGE_MS);
#endif

    MapObjects *mob_objs = mobs_.get_mobs();

    AttackResult result = attack;
    result.attacker = owner;
    result.type = Attack::CLOSE;
    result.skill = skill_id;
    result.toleft = toleft;
    result.hitcount = 0;
    result.mobcount = 0;
    result.damage_lines.clear();
    result.target_positions.clear();

    result.exploded_mesos.reserve(mesos.size());
    for (const auto &meso : mesos) {
        result.exploded_mesos.push_back(meso.oid);
        drops.mark_exploding(meso.oid);
    }

    // Pick the monsters covered by at least one coin blast, nearest to the caster first, up
    // to mobCount. Stay within the server's attack-distance allowance.
    constexpr double MESO_MAX_TARGET_DISTANCE = 420.0;
    std::vector<std::pair<double, int32_t>> candidates;

    for (const auto &entry : *mob_objs) {
        const Mob *mob = static_cast<const Mob *>(entry.second.get());
        if (!mob || !mob->is_alive()) {
            continue;
        }

        const Point<int16_t> feet = mob->get_position();
        const double distance = std::hypot(
            static_cast<double>(feet.x()) - origin.x(),
            static_cast<double>(feet.y()) - origin.y());
        if (distance > MESO_MAX_TARGET_DISTANCE) {
            continue;
        }

        bool covered = false;
        for (const Rectangle<int16_t> &blast : blast_boxes) {
            if (mob->is_in_range(AttackHitbox(blast))) {
                covered = true;
                break;
            }
        }
        if (covered) {
            candidates.emplace_back(distance, mob->get_oid());
        }
    }

    std::sort(candidates.begin(), candidates.end(),
              [](const auto &left, const auto &right) {
                  return left.first < right.first;
              });
    const size_t target_cap = static_cast<size_t>(
        std::max<int32_t>(1, attack.mobcount));
    if (candidates.size() > target_cap) {
        candidates.resize(target_cap);
    }

    std::unordered_map<int32_t, std::vector<int32_t>> target_damage;

    for (size_t m = 0; m < mesos.size(); ++m) {
        const AttackHitbox blast(blast_boxes[m]);
        const double amount = static_cast<double>(mesos[m].amount);
        const double high = static_cast<double>(stats.x) * 0.5
                            * (1.0 + amount / (amount + 10.0));
        const double low = high * 0.5;

        for (const auto &[distance, oid] : candidates) {
            auto mob = mob_objs->get<const Mob>(oid);
            if (!mob || !mob->get().is_alive() || !mob->get().is_in_range(blast)) {
                continue;
            }

            target_damage[oid].push_back(std::max<int32_t>(
                1, mob->get().calculate_raw_damage(low, high, attack.ignoredef,
                                                   player_.get_level())));
        }
    }

    for (const auto &[oid, damages] : target_damage) {
        if (damages.empty()) {
            continue;
        }

        auto mob = mob_objs->get<const Mob>(oid);
        if (!mob) {
            continue;
        }

        // All mesos hitting one monster fold into at most five displayed lines while keeping
        // the full total (the classic hidden-lines behaviour).
        const size_t line_count = std::min<size_t>(5, damages.size());
        std::vector<std::pair<int32_t, bool>> lines(line_count, { 0, false });
        for (size_t i = 0; i < damages.size(); ++i) {
            lines[i % line_count].first += damages[i];
        }

        result.damage_lines[oid] = std::move(lines);
        result.target_positions[oid] = mob->get().get_position();
        if (result.mobcount == 0) {
            result.first_oid = oid;
        }
        result.last_oid = oid;
        result.mobcount++;
    }

    // The strike lands on prone2's attack frame (after the kneel), scaled by attack speed.
    // The server uses this same delay for its meso removal and monster damage timing.
    result.hitdelay = player_.get_attackdelay(0);

    extract_effects(player_, move, result);
    apply_use_movement(move);
    apply_result_movement(move, result);
    fn_attack(result);
}

void Combat::spawn_world_effect(const Animation &animation,
                                Point<int16_t> position,
                                bool flip) {
    if (animation.get_dimensions().x() <= 0) {
        return;
    }

    explosions_.push_back({ animation, position, flip, 1.0f });
}

void Combat::spawn_meso_explosion_burst(Point<int16_t> position) {
    const SpecialMove &move = get_move(SkillId::MESO_EXPLOSION);
    const Animation burst = move.get_meso_explosion_burst();

    if (burst.get_dimensions().x() <= 0) {
        return;
    }

    Randomizer randomizer;
    // The hit bursts are centred on their origin; lift the anchor a little so the blast reads
    // as bursting up from the coin on the floor instead of being half buried in the ground.
    const Point<int16_t> spot(position.x(),
                              static_cast<int16_t>(position.y() - 24));
    spawn_world_effect(burst, spot, randomizer.next_bool());
}

void Combat::play_meso_explosion_sound() {
    get_move(SkillId::MESO_EXPLOSION).play_impact_sound();
}

void Combat::spawn_anchored_use_effects(const SpecialMove &move,
                                        const Char &user) {
    const std::vector<Animation> &effects = move.get_anchored_use_effects();
    const AssaulterEffectData assaulter = move.get_assaulter_effect();

    if (effects.empty() && !assaulter.valid()) {
        return;
    }

    const Point<int16_t> position = user.get_position();
    const bool flip = user.getflip();
    const float speed = user.get_real_attackspeed();

    auto add_effect = [&](const Animation &animation) {
        if (animation.get_dimensions().x() <= 0) {
            return;
        }
        Explosion effect;
        effect.animation = animation;
        effect.position = position;
        effect.flip = flip;
        effect.speed = speed;
        explosions_.push_back(std::move(effect));
    };

    for (const Animation &animation : effects) {
        add_effect(animation);
    }

    if (assaulter.valid()) {
        // 落叶斩 / 一出双击's dash afterimage and residual slash stay where the cast began.
        add_effect(assaulter.effect0);
        add_effect(assaulter.remain);
    }
}

void Combat::schedule_extra_attack_sounds(const SpecialMove &move,
                                          const Char &user) {
    if (!SkillId::repeats_attack_sound_per_projectile(move.get_id())) {
        return;
    }

    // The weapon sound is armed once, at the afterimage's first frame, so the caster's
    // watch already plays it on the first star. Replay it at the second star's release,
    // which is get_attackdelay(1) after the cast (MULTI_HIT_SPREAD_MS, speed-scaled) plus
    // whatever extra gap that star was actually given.
    const uint16_t second = static_cast<uint16_t>(
        user.get_attackdelay(1) + projectile_gap_extra_ms(move.get_id()));

    if (second > 0) {
        delayed_attack_sounds_.push(second, DelayedAttackSound {});
    }
}

std::vector<int32_t> Combat::find_rush_targets(MapObjects *objs,
                                               const Attack &attack,
                                               Point<int16_t> origin) const {
    const int32_t level = player_.get_skilllevel(attack.skill);
    const SkillData::Stats stats =
        SkillData::get(attack.skill).get_stats(level);
    const int32_t reach = rush_reach(stats);

    if (reach <= 0) {
        return {};
    }

    const int32_t dir = attack.toleft ? -1 : 1;
    const double start_x = origin.x();
    const double end_x = start_x + dir * reach;

    // 突进 follows the platform under it, slopes included, so sample the ground of every
    // column the dash crosses starting from the cast column. The probe sits a few pixels
    // above the previous ground and the next column must stay within the same tolerance,
    // which rejects cliffs and gaps the dash would stop at.
    const FootholdTree &fht = Stage::get().get_physics().get_fht();
    std::vector<double> ground(static_cast<size_t>(reach + 1), 0.0);
    std::vector<bool> sampled(static_cast<size_t>(reach + 1), false);
    double y = origin.y();

    for (int32_t step = 0; step <= reach; step++) {
        const double x = start_x + dir * step;
        const uint16_t fhid = fht.get_fhid_below(x, y - 4.0);

        if (!fhid) {
            break;
        }

        const double g = fht.get_foothold(fhid).ground_below(x);

        if (step > 0 && std::abs(g - y) > 4.0) {
            break;
        }

        y = g;
        ground[static_cast<size_t>(step)] = g;
        sampled[static_cast<size_t>(step)] = true;
    }

    const double left = std::min(start_x, end_x);
    const double right = std::max(start_x, end_x);
    const double band_top = static_cast<double>(stats.range.top());
    const double band_bottom = static_cast<double>(stats.range.bottom());
    std::vector<std::pair<double, int32_t>> candidates;

    for (const auto &entry : *objs) {
        const auto *mob = static_cast<const Mob *>(entry.second.get());

        if (!mob || !mob->is_alive()) {
            continue;
        }

        const Rectangle<int16_t> bounds = mob->get_hit_bounds();

        if (bounds.right() < left || bounds.left() > right) {
            continue;
        }

        const double centre = std::clamp(
            (static_cast<double>(bounds.left()) + bounds.right()) * 0.5, left, right);
        const size_t idx = static_cast<size_t>(
            std::llround(std::abs(centre - start_x)));

        if (idx > static_cast<size_t>(reach) || !sampled[idx]) {
            continue;
        }

        // The WZ lt/rb height band, anchored on the path surface under the mob instead of
        // the cast height: keeps the cast's vertical reach while covering slope heights.
        const double surface = ground[idx];

        if (bounds.top() > surface + band_bottom
            || bounds.bottom() < surface + band_top) {
            continue;
        }

        candidates.emplace_back(
            std::abs(static_cast<double>(mob->get_position().x()) - start_x),
            mob->get_oid());
    }

    std::sort(candidates.begin(), candidates.end());

    const size_t cap = static_cast<size_t>(
        std::max<int32_t>(1, std::min<int32_t>(15, attack.mobcount)));
    std::vector<int32_t> targets;
    targets.reserve(std::min(cap, candidates.size()));

    for (const auto &[distance, oid] : candidates) {
        if (targets.size() >= cap) {
            break;
        }
        targets.push_back(oid);
    }

    return targets;
}

std::vector<int32_t> Combat::find_closest(MapObjects *objs,
                                          const AttackHitbox &range,
                                          Point<int16_t> origin,
                                          uint8_t objcount,
                                          bool use_mobs) const {
    std::multimap<uint16_t, int32_t> distances;

    for (auto &mmo : *objs) {
        if (use_mobs) {
            const Mob *mob = static_cast<const Mob *>(mmo.second.get());

            if (mob && mob->is_alive() && mob->is_in_range(range)) {
                int32_t oid = mob->get_oid();
                uint16_t distance = mob->get_position().distance(origin);
                distances.emplace(distance, oid);
            }
        } else {
            // Assume Reactor
            const Reactor *reactor =
                static_cast<const Reactor *>(mmo.second.get());

            if (reactor && reactor->is_hittable()
                && reactor->is_in_range(range)) {
                Point<int16_t> pos = reactor->get_position();
                int32_t oid = reactor->get_oid();
                uint16_t distance = pos.distance(origin);
                distances.emplace(distance, oid);
            }
        }
    }

    std::vector<int32_t> targets;

    for (auto &iter : distances) {
        if (targets.size() >= objcount) {
            break;
        }

        targets.push_back(iter.second);
    }

    return targets;
}

void Combat::apply_use_movement(const SpecialMove &move) {
    const int32_t moveid = move.get_id();

    switch (moveid) {
        case SkillId::Id::TELEPORT_FP: {  // 21003, shared teleport
            // The Teleport skills carry their horizontal distance in the WZ `range`
            // node for the current level. The destination was already validated by
            // use_move before MP was spent; recompute it here to move.
            const int32_t level = player_.get_skilllevel(moveid);
            const int32_t distance =
                SkillData::get(moveid).get_stats(level).teleport_range;
            Point<int16_t> dest;
            if (teleport_.destination(distance, dest)) {
                teleport_.teleport_to(dest);
            }
            break;
        }
        case SkillId::Id::FLASH_JUMP: {
            // 二段跳 (4111006): the airborne forward boost. The cast position was already
            // validated by can_flash_jump before MP was spent. Its 飞 ring plays once where
            // the leap began - anchored to the world, so the body flies out of it instead of
            // dragging it along - and mirrors to the facing like every use effect.
            const int32_t level = player_.get_skilllevel(SkillId::Id::FLASH_JUMP);
            const int32_t distance =
                SkillData::get(SkillId::Id::FLASH_JUMP).get_stats(level).x;
            explosions_.push_back({ Char::char_effect(CharEffect::Id::FLASH_JUMP),
                                    player_.get_position(),
                                    player_.getflip(),
                                    1.0f });
            player_.flash_jump(distance);
            break;
        }
        case SkillId::Id::BACK_SPIN_BLOW: {
            // 回马 (5101002): the character slides backwards on the strike frame, when the
            // effect's thrust appears. The level's `x` is the backward distance in pixels.
            const int32_t level = player_.get_skilllevel(moveid);
            const int32_t distance = SkillData::get(moveid).get_stats(level).x;
            if (distance > 0) {
                backsteps_.push(player_.get_attackdelay(0), distance);
            }
            break;
        }
        case SkillId::Id::RECOIL_SHOT: {
            // 激退射杀 (5201006): the cast kicks the body backwards in a small hop, opposite
            // the facing direction. The level's `range` is that distance in pixels.
            const int32_t level = player_.get_skilllevel(moveid);
            player_.recoil(SkillData::get(moveid).get_stats(level).recoil_range);
            break;
        }
        default: break;
    }
}

void Combat::apply_result_movement(const SpecialMove &move,
                                   const AttackResult &result) {
    switch (move.get_id()) {
        case SkillId::Id::RUSH_HERO: apply_rush(move, result); break;  // 11006, shared rush
        case SkillId::Id::ASSAULTER: apply_assaulter(move, result); break;
        case SkillId::Id::BOOMERANG_STEP: apply_assaulter(move, result); break;
        default: break;
    }
}

void Combat::apply_assaulter(const SpecialMove &move, const AttackResult &result) {
    const AssaulterEffectData fx = move.get_assaulter_effect();

    // 一出双击 plays the full flash step: the body vanishes at the cast spot and only
    // fades back in once the skill's own cast `effect` reaches frame 11.
    if (move.get_id() == SkillId::Id::BOOMERANG_STEP) {
        uint32_t vanish_ms = fx.effect_appear_ms;
        uint32_t fade_ms = fx.effect_fade_ms;
        if (vanish_ms == 0) {
            vanish_ms = fx.effect_duration_ms;
            fade_ms = 0;
        }
        const float speed = player_.get_real_attackspeed();
        if (speed > 0.0f) {
            vanish_ms = static_cast<uint32_t>(
                static_cast<float>(vanish_ms) / speed);
            fade_ms = static_cast<uint32_t>(
                static_cast<float>(fade_ms) / speed);
        }
        player_.set_flash_vanish(
            static_cast<uint16_t>(std::min<uint32_t>(vanish_ms, 0xFFFF)),
            static_cast<uint16_t>(std::min<uint32_t>(fade_ms, 0xFFFF)));
    }

    // 落叶斩 flashes to the struck mob; 一出双击 only plays its in-place flash effect.
    if (move.get_id() == SkillId::Id::ASSAULTER && result.mobcount > 0) {
        auto iter = result.target_positions.find(result.first_oid);

        if (iter != result.target_positions.end()) {
            player_.assaulter_blink(iter->second);
        }
    }

    if (fx.effect_valid()) {
        explosions_.push_back({ fx.effect,
                                player_.get_position(),
                                player_.getflip(),
                                1.0f,
                                0,
                                0,
                                player_.get_real_attackspeed() });
    }
}

void Combat::apply_rush(const SpecialMove &move, const AttackResult &result) {
    if (result.mobcount == 0) {
        return;
    }

    // 突进 covers a fixed distance no matter where the struck mobs stand: the forward reach of
    // the skill's own WZ lt/rb rectangle for the current level (|lt.x|, 160..250 by level).
    const int32_t level = player_.get_skilllevel(move.get_id());
    const SkillData::Stats stats = SkillData::get(move.get_id()).get_stats(level);
    player_.rush(rush_reach(stats));
}

void Combat::apply_bullet_effect(const BulletEffect &effect) {
    bullets_.push_back(effect);
    auto &bullet_effect = bullets_.back();
    auto &damage = bullet_effect.damageeffect;
    if (damage.hit_token != 0
        && !mobs_.has_pending_hit(damage.target_oid, damage.hit_token)) {
        mobs_.finish_hit(damage.target_oid, damage.hit_token);
        damage.hit_token = 0;
    }

    if (bullet_effect.bullet->settarget(effect.target)) {
        // Already touching the muzzle: resolve on the spot, with the spark on the victim.
        bullet_effect.damageeffect.flash = { HitFlash::Mode::Impact, effect.target };
        apply_bullet_damage(bullet_effect);
        bullets_.pop_back();
    }
}

void Combat::apply_bullet_damage(const BulletEffect &effect) {
    // The arrow lands on the first victim: big blast now, small blasts shortly after.
    apply_damage_effect(effect.damageeffect);

    for (const auto &victim : effect.splash) {
        // Stage 3 is an extra damage line on the impact target, not a second blast.
        if (victim.explosion_stage == 3) {
            apply_damage_effect(victim);
        } else {
            damage_effects_.push(LTRB_BLAST_CHAIN_DELAY_MS, victim);
        }
    }
}

void Combat::apply_damage_effect(const DamageEffect &effect) {
    // This gate also covers near-muzzle instant hits and queued non-projectile damage.
    // is_alive() is intentionally not used: the server can report death before a lethal arrow lands.
    if (effect.hit_token == 0
        || !mobs_.has_pending_hit(effect.target_oid, effect.hit_token)) {
        mobs_.finish_hit(effect.target_oid, effect.hit_token);
        return;
    }

    const SpecialMove &move = get_move(effect.move_id);

    // Skills whose hit animation builds up to a later impact frame (WZ `hitAfter`, e.g.
    // 5121001's dragon head): start the hit sprite on the mob now, and hold the whole
    // reaction - flinch, knockback, hit sound and damage number - until that frame arrives.
    if (!effect.reaction_only) {
        const int32_t hit_delay = move.get_hit_delay(effect.user);

        if (hit_delay > 0) {
            if (effect.move_id != SkillId::TAUNT) {
                mobs_.show_hit_animation(effect.target_oid, effect.user, move,
                                         effect.flash);
            }

            // Keep the reserved token alive across the wait so a pre-arrived death packet
            // still waits for this blow instead of retiring it as stale.
            mobs_.expect_hit(effect.target_oid, static_cast<uint16_t>(
                std::min<int32_t>(hit_delay + 2 * Constants::TIMESTEP, 0x7FFF)));

            DamageEffect deferred = effect;
            deferred.reaction_only = true;
            damage_effects_.push(hit_delay, deferred);
            return;
        }
    }

    // WZ `hitOnMob` skills play their hit/0 on each mob in apply_hiteffects();
    // their explosion stages are only used to time the single arrow's hits, so
    // no world-anchored blast animation should be spawned here.
    if (effect.explosion_stage != 0
        && !SkillData::get(effect.move_id).is_hit_on_mob()) {
        explosions_.push_back(
            { move.get_explosion(effect.explosion_stage),
              effect.explosion_position, !effect.toleft, effect.explosion_scale });

        // Arrow Bomb's stun status packet arrives when the server processes the hit, but the
        // blast is queued behind the arrow's flight. Release the pending stun here so the WZ
        // stun ring and movement lock start on the same frame the explosion is drawn. The
        // other lt/rb skills have no delayed stun, so revealing would be a no-op for them.
        if (effect.move_id == SkillId::ARROW_BOMB) {
            mobs_.reveal_stun(effect.target_oid);
        }
    }

    // 挑衅 lands its show card without hurting the mob: no number, no flinch, no hit
    // reaction. The blow only exists to make the server apply SHOWDOWN on every target.
    const bool marker_only = effect.move_id == SkillId::TAUNT;
    if (!marker_only) {
        Point<int16_t> head_position =
            mobs_.get_mob_head_position(effect.target_oid);
        damage_numbers_.push_back(effect.number);
        damage_numbers_.back().set_x(head_position.x());
    }

    // The freeze status packet arrives when the server processes the hit, which is before a
    // queued arrow or spellball has flown to the target. Release the pending freeze here so the
    // mob is iced on the same frame its damage number pops; other statuses have no pending
    // freeze, so this is a no-op for them.
    mobs_.reveal_freeze(effect.target_oid);

    // The red burn tint waits for the same frame, but only a fire skill's own blows reveal it.
    if (SkillId::is_burn_skill(effect.move_id)) {
        mobs_.reveal_burn(effect.target_oid);
    }

    // The poison bubbles and the per-second drain wait for the same blow too; a burn refuses
    // any other skill here so its number can never appear before the red tint.
    mobs_.reveal_poison(effect.target_oid, effect.move_id);

    // 挑衅's show card waits for the same frame, so it never appears before the throw.
    mobs_.reveal_showdown(effect.target_oid);

    // 暗影之网's web closes on the mob on the frame its damage number pops.
    mobs_.reveal_shadow_web(effect.target_oid);

    // 忍者冲击's stun waits for the local blow too, so the stun ring starts with the push
    // and the damage number rather than before the cast animation reaches its strike frame.
    if (SkillId::is_ninja_storm(effect.move_id)) {
        mobs_.reveal_stun(effect.target_oid);
    }

    // The server gives the attacker control with aggro the moment it reads the attack packet,
    // which for a thrown shot is before the projectile has flown to the victim. Start the aggro
    // on the same frame the hit lands and its damage number shows.
    mobs_.reveal_aggro(effect.target_oid);

    if (marker_only) {
        // 挑衅 keeps the skill's hit sprite and sound, but never damages or staggers.
        mobs_.apply_hit_effects(effect.target_oid, effect.user, move, effect.flash);
    } else {
        const FallingEffectData falling = move.get_falling_effect();
        if (!effect.reaction_only && falling.is_arrow_eruption()) {
            // 箭之爆发: each struck monster gets its own arrows erupting from its feet,
            // fanned across the victim's body width instead of one vertical column.
            int16_t half_width = 32;
            if (auto mob = mobs_.get_mobs()->get<Mob>(effect.target_oid)) {
                half_width = static_cast<int16_t>(std::clamp<int32_t>(
                    mob->get().get_hit_bounds().width() / 2 - 6, 24, 56));
            }
            queue_arrow_eruption(falling,
                                 mobs_.get_mob_position(effect.target_oid),
                                 half_width);
        }

        int16_t push_target_x = effect.push_target_x;
        double push_speed = effect.push_speed;
        uint8_t knockback_chance = effect.knockback_chance;
        const bool ninja_storm = SkillId::is_ninja_storm(effect.move_id);

        if (ninja_storm) {
            // 忍者冲击: `prop` is the push chance. Each victim is pushed from the caster to
            // the far edge of the skill's lt/rb hit box on its own side, not by `range` px
            // past its current position. The mob is held still by the stun otherwise, so Mob
            // allows this slide to finish while stunned.
            const SkillData::Stats &stats = SkillData::get(effect.move_id)
                                                .get_stats(effect.user.skill_level);
            knockback_chance = static_cast<uint8_t>(std::lround(
                std::clamp(stats.chance, 0.0f, 1.0f) * 100.0f));

            const Rectangle<int16_t> &box = stats.range;
            if (!box.empty()) {
                const int16_t origin_x = effect.user.origin.x();
                const int16_t mob_x = mobs_.get_mob_position(effect.target_oid).x();
                int32_t dx = static_cast<int32_t>(mob_x)
                             - static_cast<int32_t>(origin_x);
                if (dx == 0) {
                    dx = effect.toleft ? -1 : 1;
                }

                // Same world-space mirroring as Combat::apply_move builds the hit box. A mob
                // whose body reaches the box while its feet already sit outside is left where
                // it is (target = its current x) instead of being dragged back inward.
                const int32_t left_edge = effect.toleft
                                              ? static_cast<int32_t>(origin_x) + box.left()
                                              : static_cast<int32_t>(origin_x) - box.right();
                const int32_t right_edge = effect.toleft
                                               ? static_cast<int32_t>(origin_x) + box.right()
                                               : static_cast<int32_t>(origin_x) - box.left();
                const int32_t target_x =
                    dx > 0 ? std::max<int32_t>(mob_x, right_edge)
                           : std::min<int32_t>(mob_x, left_edge);
                push_target_x = static_cast<int16_t>(target_x);
                push_speed = 0.0;
            }
        }

        if (effect.reaction_only) {
            // The hit sprite and its buildup already started on the hit frame; this is the
            // `hitAfter` frame where the impact lands, so the mob reacts and the impact sample
            // plays now together with the damage number.
            const float sound_volume = Constants::remote_attack_sound_volume(
                effect.user.origin, player_.get_position());
            mobs_.apply_damage_only(effect.target_oid,
                                    effect.damage,
                                    effect.toleft,
                                    effect.knockback,
                                    push_target_x,
                                    effect.attack_id,
                                    knockback_chance,
                                    push_speed,
                                    ninja_storm,
                                    sound_volume);
            if (sound_volume > 0.0f) {
                move.play_impact_sound(sound_volume);
            }
        } else {
            mobs_.apply_damage(effect.target_oid,
                               effect.damage,
                               effect.toleft,
                               effect.user,
                               move,
                               effect.knockback,
                               push_target_x,
                               effect.flash,
                               effect.attack_id,
                               knockback_chance,
                               push_speed,
                               ninja_storm);
        }
    }
    mobs_.finish_hit(effect.target_oid, effect.hit_token);
}

void Combat::place_bomb(const SpecialMove &move, const Attack &attack) {
    const BombData data = move.get_bomb();

    PlacedBomb bomb;
    bomb.sprite = move.get_bullet(player_, attack.bullet);
    bomb.attack = attack;
    bomb.position = player_.get_position();

    const Point<int16_t> dims = bomb.sprite.get_dimensions();
    const Point<int16_t> origin = bomb.sprite.get_origin();
    bomb.lift = dims.y() > 0
        ? static_cast<int16_t>(dims.y() - origin.y()) : 0;

    bomb.toleft = attack.toleft;
    bomb.fuse_ms = data.fuse_ms;
    bomb.shake_amp = data.shake_amp;
    bomb.shake_period_ms = std::max<int32_t>(1, data.shake_period_ms);
    bomb.shake_period_end_ms = std::max<int32_t>(1, data.shake_period_end_ms);
    bomb.level = player_.get_skilllevel(move.get_id());
    bombs_.push_back(std::move(bomb));

    // The server rebroadcasts this to the players around as THROW_GRENADE, so they can
    // draw the same bomb; the fuse rides in the keyDown field.
    GrenadeEffectPacket(player_.get_position(), data.fuse_ms, move.get_id()).dispatch();

    player_.begin_prone_cast(data.prone_ms);
}

void Combat::show_remote_bomb(int32_t cid,
                              Point<int16_t> position,
                              int32_t skillid,
                              int32_t fuse_ms,
                              int32_t level) {
    if (cid == player_.get_oid() || !SkillId::is_placed_bomb(skillid)) {
        return;
    }

    const SpecialMove &move = get_move(skillid);
    const BombData data = move.get_bomb();
    if (!data.valid()) {
        return;
    }

    PlacedBomb bomb;
    bomb.sprite = move.get_bullet(player_, 0);
    bomb.attack.skill = skillid;
    bomb.position = position;

    const Point<int16_t> dims = bomb.sprite.get_dimensions();
    const Point<int16_t> origin = bomb.sprite.get_origin();
    bomb.lift = dims.y() > 0
        ? static_cast<int16_t>(dims.y() - origin.y()) : 0;

    bomb.fuse_ms = fuse_ms > 0 ? fuse_ms : data.fuse_ms;
    bomb.shake_amp = data.shake_amp;
    bomb.shake_period_ms = std::max<int32_t>(1, data.shake_period_ms);
    bomb.shake_period_end_ms = std::max<int32_t>(1, data.shake_period_end_ms);
    bomb.level = level;
    bomb.damaging = false;
    bombs_.push_back(std::move(bomb));
}

void Combat::explode_bomb(const PlacedBomb &bomb) {
    const int32_t move_id = bomb.attack.skill;
    const SpecialMove &move = get_move(move_id);
    const int32_t level = player_.get_skilllevel(move_id);

    // The blast is this bomb's settlement: its hit sample starts a fresh budget here, not
    // at the cast seconds ago.
    move.reset_hit_budget();

    Attack attack = bomb.attack;
    AttackResult result(attack);
    result.attacker = player_.get_oid();
    result.blast_position = bomb.position;

    // The WZ level lt/rb is the explosion area, anchored at the bomb.
    Rectangle<int16_t> blast_range = attack.blast_range;
    if (blast_range.empty()) {
        blast_range = SkillData::get(move_id).get_stats(level).range;
    }

    Rectangle<int16_t> box = blast_range;
    std::vector<int32_t> mob_targets;

    if (!box.empty()) {
        box.shift(bomb.position);
        // The server caps a skill's blow at its own WZ mobCount; a bomb is no exception.
        const size_t cap = static_cast<size_t>(
            std::max<int32_t>(1, std::min<int32_t>(15, attack.mobcount)));

        for (const auto &entry : *mobs_.get_mobs()) {
            if (mob_targets.size() >= cap) {
                break;
            }
            const auto *mob = static_cast<const Mob *>(entry.second.get());
            // Judge the mob's body box, not its feet point: a bomb planted on the platform
            // above a mob still catches the part of it that pokes into the blast.
            if (mob && mob->is_alive() && mob->is_in_range(box)) {
                mob_targets.push_back(mob->get_oid());
            }
        }
    }

    mobs_.send_attack(result, attack, mob_targets, 0);
    result.hitdelay = 0;
    fn_attack(result);

#ifdef MS_DEBUG_HITBOXES
    // The blast's real area around the bomb, kept on screen briefly so it can be compared
    // with the mobs that took the hit.
    if (!box.empty()) {
        debug_explosion_range_ = box;
        debug_explosion_range_timer_.set_for(LTRB_BLAST_DEBUG_RANGE_MS);
    }
#endif

    // One big blast on the bomb itself, shown even when the box caught nothing, plus the
    // scattered ones across the area. With victims, their hit effects already play the
    // impact sample once per blow; a whiff has no one to play it, so it is heard here.
    spawn_bomb_blasts(move_id, bomb.position, bomb.toleft, blast_range);

    if (result.damage_lines.empty()) {
        move.play_impact_sound();
        return;
    }

    // Same rollout as the ordinary cast path, but one victim at a time: every interval
    // moves to the next mob (nearest first), so the hit samples and numbers do not all
    // fire on the same frame. One blast drowning out itself in six copies is what made
    // the multi-target hit sound so loud.
    AttackUser user { level, player_.get_level(), player_.is_twohanded(),
                      !bomb.toleft, player_.get_position(),
                      player_.has_full_energy() };
    const uint64_t attack_id = next_hit_token();

    std::vector<std::pair<uint16_t, int32_t>> victims;
    victims.reserve(result.damage_lines.size());
    for (const auto &[oid, lines] : result.damage_lines) {
        int64_t total = 0;
        for (const auto &[amount, critical] : lines) {
            total += amount;
        }
        mobs_.note_damage(oid, player_.get_oid(), static_cast<int32_t>(total));
        victims.emplace_back(mobs_.get_mob_position(oid).distance(bomb.position), oid);
    }
    std::sort(victims.begin(), victims.end());

    for (size_t v = 0; v < victims.size(); ++v) {
        const int32_t oid = victims[v].second;
        const auto &lines = result.damage_lines.at(oid);
        std::vector<DamageNumber> numbers = place_numbers(oid, lines);
        const size_t count = std::min(lines.size(), numbers.size());
        const int64_t delay =
            static_cast<int64_t>(v) * Constants::MOB_HIT_SPREAD_MS;

        for (size_t i = 0; i < count; ++i) {
            DamageEffect effect { user, numbers[i], lines[i].first,
                                  bomb.toleft, oid, move_id };
            effect.hit_token = next_hit_token();
            mobs_.queue_hit(oid, effect.hit_token, 0);
            effect.attack_id = attack_id;
            damage_effects_.push(delay, effect);
        }
    }
}

void Combat::spawn_bomb_blasts(int32_t skillid,
                               Point<int16_t> position,
                               bool toleft,
                               const Rectangle<int16_t> &blast_range) {
    const SpecialMove &move = get_move(skillid);
    const BombData data = move.get_bomb();
    const Animation big = move.get_explosion(1);
    const Animation small = move.get_explosion(2);
    const bool flip = !toleft;

    explosions_.push_back({ big, position, flip, 1.0f });

    if (data.blasts <= 0) {
        return;
    }

    // Scatter the extra blasts over the WZ lt/rb box, else a modest band around the bomb.
    Rectangle<int16_t> area = blast_range;
    if (area.empty()) {
        area = Rectangle<int16_t>(-70, 70, -70, 30);
    }
    area.shift(position);

    Randomizer rng;
    const int32_t width = std::max<int32_t>(0, area.width());
    const int32_t height = std::max<int32_t>(0, area.height());
    const int32_t gap = std::max<int32_t>(1, data.blast_gap_ms);
    const int32_t count = std::min<int32_t>(data.blasts, 15);

    for (int32_t i = 0; i < count; ++i) {
        const Point<int16_t> spot(
            static_cast<int16_t>(area.left() + rng.next_int<int32_t>(width + 1)),
            static_cast<int16_t>(area.top() + rng.next_int<int32_t>(height + 1)));
        // Each scattered blast is one of the two authored sizes (WZ special / the
        // smaller hit/0 sequence), slightly rescaled so repeats do not look stamped.
        const Animation &burst = rng.next_bool() ? big : small;
        const float scale = 0.85f + 0.3f * rng.next_real<float>(1.0f);
        // Each extra blast follows the previous one, with a little jitter so the chain
        // does not read as a metronome.
        const int32_t delay = gap + i * gap / 2 + rng.next_int<int32_t>(gap / 2 + 1);

        explosions_.push_back({ burst, spot, flip, scale, delay });
    }
}

void Combat::push_attack(const AttackResult &attack) {
    QueuedAttack queued { attack, {} };
    for (const auto &[oid, lines] : attack.damage_lines) {
        for (size_t i = 0; i < lines.size(); ++i) {
            uint64_t token = next_hit_token();
            mobs_.queue_hit(oid, token, 400);
            queued.hit_tokens[oid].push_back(token);
        }
    }
    attack_results_.push(400, queued);
}

void Combat::apply_attack(const QueuedAttack &queued) {
    const AttackResult &attack = queued.result;
    if (auto ouser = chars_.get_char(attack.attacker)) {
        OtherChar &user = *ouser;
        user.update_skill(attack.skill, attack.level);
        user.update_speed(attack.speed);

        // Attack echoes are broadcast map-wide under USE_MAXRANGE; beyond earshot only the
        // visuals play, and within range this player's attack samples fade with distance.
        const float sound_volume = Constants::remote_attack_sound_volume(
            user.get_position(), player_.get_position());

        const SpecialMove &move = get_move(attack.skill);
        move.apply_useeffects(user);
        spawn_anchored_use_effects(move, user);

        if (Stance::Id stance = Stance::by_id(attack.stance)) {
            user.attack(stance);
        } else {
            move.apply_actions(user, attack.type);
        }

        user.set_afterimage(attack.skill, sound_volume);

        if (SkillId::shakes_screen(attack.skill)) {
            // The server broadcasts attack echoes map-wide under USE_MAXRANGE; only players
            // within the ranged broadcast distance of the caster should feel the shake.
            const Point<int16_t> from = user.get_position();
            const Point<int16_t> to = player_.get_position();
            const double dx = static_cast<double>(from.x()) - to.x();
            const double dy = static_cast<double>(from.y()) - to.y();
            if (dx * dx + dy * dy
                <= Constants::REMOTE_SHAKE_RANGE * Constants::REMOTE_SHAKE_RANGE) {
                apply_screen_shake(move, user);
            }
        }

        // Close/magic echoes carry projectile 0; a skill with its own WZ `ball` still has
        // to draw its shot, so resolve the bullet from the skill and packet level the same
        // way the caster's apply_stats does.
        AttackResult effective = attack;
        if (effective.bullet == 0) {
            effective.bullet = move.get_own_bullet(effective.level);
        }

        extract_effects(user, move, effective, &queued.hit_tokens);
    } else {
        // The attacker left during the display delay; none of its queued hits will run.
        for (const auto &[oid, tokens] : queued.hit_tokens) {
            for (uint64_t token : tokens) {
                mobs_.finish_hit(oid, token);
            }
        }
    }
}

void Combat::queue_falling_effects(const FallingEffectData &data,
                                   Point<int16_t> impact,
                                   uint16_t base_delay,
                                   bool toleft,
                                   const Rectangle<int16_t> &blast) {
    if (!data.valid()) {
        return;
    }

    Randomizer rng;
    const int32_t spread = std::max(0, data.spread_x);
    const int32_t spacing = std::max(1, data.effect_distance);
    const Physics &physics = Stage::get().get_physics();

    // Blanket the whole lt/rb box, not just a single ground line: every floor
    // surface inside the rectangle catches fire. Barrages without a hitbox fall
    // back to the WZ `x` spread and a best-effort band around the impact.
    const bool has_box = !blast.empty();
    int32_t left = static_cast<int32_t>(impact.x()) - spread;
    int32_t right = static_cast<int32_t>(impact.x()) + spread;
    int32_t top = static_cast<int32_t>(impact.y()) - 100;
    int32_t bottom = static_cast<int32_t>(impact.y()) + 100;
    if (has_box) {
        left = static_cast<int32_t>(impact.x()) + blast.left();
        right = static_cast<int32_t>(impact.x()) + blast.right();
        top = static_cast<int32_t>(impact.y()) + blast.top();
        bottom = static_cast<int32_t>(impact.y()) + blast.bottom();
        if (left > right) {
            std::swap(left, right);
        }
        if (top > bottom) {
            std::swap(top, bottom);
        }
    }
    left = std::clamp<int32_t>(left, -32768, 32767);
    right = std::clamp<int32_t>(right, -32768, 32767);
    top = std::clamp<int32_t>(top, -32768, 32767);
    bottom = std::clamp<int32_t>(bottom, -32768, 32767);

    // The meteors enter above the lt/rb box's top edge; the WZ `spawn_above`
    // gap adds visible air time on top of the skill's own damage area.
    const int32_t spawn_y =
        std::clamp<int32_t>(top - data.spawn_above, -32768, 32767);

    const FootholdTree &footholds = physics.get_fht();

    // One flame per WZ `effectDistance` column, on every stacked floor whose
    // surface lies inside the box at that column. The x-index in FootholdTree
    // already omits walls, so only standable surfaces are considered.
    struct FlameColumn {
        int16_t x;
        int16_t y;
    };
    std::vector<FlameColumn> columns;
    auto add_column = [&](int32_t raw_x) {
        const auto x = static_cast<int16_t>(raw_x);
        if (!has_box) {
            const uint16_t fhid = footholds.get_fhid_below(x, impact.y());
            if (fhid != 0) {
                columns.push_back({
                    x, static_cast<int16_t>(
                           footholds.get_foothold(fhid).ground_below(x) - 1.0) });
            }
            return;
        }

        for (uint16_t fhid : footholds.get_footholds_at(x)) {
            const auto &fh = footholds.get_foothold(fhid);
            if (fh.is_wall()) {
                continue;
            }
            const auto y = static_cast<int16_t>(fh.ground_below(x) - 1.0);
            if (y >= top && y <= bottom) {
                columns.push_back({ x, y });
            }
        }
    };
    for (int32_t x = left; x < right; x += spacing) {
        add_column(x);
    }
    add_column(right);

    std::sort(columns.begin(), columns.end(),
              [](const FlameColumn &a, const FlameColumn &b) {
                  return a.x != b.x ? a.x < b.x : a.y < b.y;
              });

    if (columns.empty()) {
        return;
    }

    // Each rock lights one contiguous band of the strip. Launch slots stay
    // shuffled, so the bands still arrive in no particular order; only the
    // coverage is deterministic, with no gaps between bands.
    const auto rock_count = static_cast<size_t>(std::max<int32_t>(
        1, std::min<int32_t>(data.count, static_cast<int32_t>(columns.size()))));
    std::vector<int32_t> slots(rock_count);
    for (size_t i = 0; i < rock_count; ++i) {
        slots[i] = static_cast<int32_t>(i);
    }
    for (int32_t i = static_cast<int32_t>(rock_count) - 1; i > 0; --i) {
        std::swap(slots[static_cast<size_t>(i)],
                  slots[static_cast<size_t>(rng.next_int<int32_t>(i + 1))]);
    }

    for (size_t i = 0; i < rock_count; ++i) {
        const size_t begin = columns.size() * i / rock_count;
        const size_t end = columns.size() * (i + 1) / rock_count;

        int32_t center_x = 0;
        int32_t center_y = 0;
        for (size_t j = begin; j < end; ++j) {
            center_x += columns[j].x;
            center_y += columns[j].y;
        }
        const size_t band = end - begin;
        center_x /= static_cast<int32_t>(band);
        center_y /= static_cast<int32_t>(band);

        FallingEffect fx;
        const size_t rock_index = rng.next_int<size_t>(data.rocks.size());
        fx.rock = data.rocks[rock_index];
        fx.ground = Point<int16_t>(static_cast<int16_t>(center_x),
                                   static_cast<int16_t>(center_y));

        // A `noTile` barrage still uses the columns to pick landing points, but
        // has no flame animations to attach or draw.
        if (!data.flames.empty()) {
            for (size_t j = begin; j < end; ++j) {
                fx.flames.push_back(
                    data.flames[rng.next_int<size_t>(data.flames.size())]);
                fx.flame_positions.emplace_back(columns[j].x, columns[j].y);
            }
        }

        const int32_t slot = slots[i];
        const int32_t delay_jitter = data.interval > 0
            ? rng.next_int<int32_t>(0, data.interval + 1) : 0;
        fx.delay = base_delay + data.start + slot * data.interval + delay_jitter;

        // Constant speed per size: the same rock variant always takes the same
        // time per pixel, with no per-meteor jitter. Different variants carry
        // their own WZ `speed` (0 fastest, 1 slower, 2 slowest). Skills without
        // variant speeds fall back to the old WZ `fall` / `y` ratio.
        int32_t speed = 250;
        if (rock_index < data.rock_speeds.size()
            && data.rock_speeds[rock_index] > 0) {
            speed = data.rock_speeds[rock_index];
        } else if (data.fall > 0 && data.height_extra > 0) {
            speed = data.height_extra * 1000 / data.fall;
        }
        // Distance is this rock's own drop from the spawn line to its landing
        // ground, so a longer fall simply takes proportionally longer.
        fx.height = std::max<int32_t>(1, fx.ground.y() - spawn_y);
        fx.fall_ms = std::max<int32_t>(1, fx.height * 1000 / speed);
        fx.burn_ms = data.duration;
        // Independent fade-in / fade-out lengths; cap each at half the burn so
        // the two ramps cannot overlap. Skills without `fade_in` keep the old
        // symmetric fade driven by `fade` alone.
        fx.fade_ms = std::clamp<int32_t>(data.fade_ms, 0, fx.burn_ms / 2);
        fx.fade_in_ms = data.fade_in_ms > 0
            ? std::clamp<int32_t>(data.fade_in_ms, 0, fx.burn_ms / 2)
            : fx.fade_ms;
        fx.flip = !toleft;

        // The rock sprite is drawn as a diagonal streak: head down-left, flame
        // trail up-right (mirrored when flip). Derive the flight slope from that
        // frame's own aspect ratio so it glides along its artwork instead of
        // dropping vertically. No jitter here either: both axes cover their
        // distance at one steady speed and reach the ground together.
        const Point<int16_t> dims = fx.rock.get_dimensions();
        const float slope = dims.y() > 0
            ? static_cast<float>(dims.x()) / static_cast<float>(dims.y())
            : 1.0f;
        const int32_t drift = static_cast<int32_t>(fx.height * slope);
        fx.drift_x = fx.flip ? -drift : drift;

        falling_effects_.push_back(std::move(fx));
    }
}

void Combat::queue_tile_barrage(const FallingEffectData &data,
                                Point<int16_t> origin,
                                const Rectangle<int16_t> &box,
                                bool toleft,
                                const AttackResult &result) {
    if (!data.has_tile_barrage() || box.empty()) {
        return;
    }

    // Same mirroring as apply_move: the img rectangle is authored facing right, and its
    // left edge is the one the hrange multiplier would stretch (1.0 for these skills).
    int32_t left = toleft ? static_cast<int32_t>(origin.x()) + box.left()
                          : static_cast<int32_t>(origin.x()) - box.right();
    int32_t right = toleft ? static_cast<int32_t>(origin.x()) + box.right()
                           : static_cast<int32_t>(origin.x()) - box.left();
    int32_t top = static_cast<int32_t>(origin.y()) + box.top();
    int32_t bottom = static_cast<int32_t>(origin.y()) + box.bottom();
    if (left > right) {
        std::swap(left, right);
    }
    if (top > bottom) {
        std::swap(top, bottom);
    }
    left = std::clamp<int32_t>(left, -32768, 32767);
    right = std::clamp<int32_t>(right, -32768, 32767);
    top = std::clamp<int32_t>(top, -32768, 32767);
    bottom = std::clamp<int32_t>(bottom, -32768, 32767);

    const FootholdTree &footholds = Stage::get().get_physics().get_fht();
    const int32_t spacing = std::max(1, data.effect_distance);
    Randomizer rng;
    bool first = true;
    std::vector<Point<int16_t>> placed;

    auto spawn_tile = [&](int16_t x, int16_t y) {
        for (const auto &point : placed) {
            if (point.x() == x && point.y() == y) {
                return;
            }
        }
        placed.emplace_back(x, y);

        TileEffect fx;
        fx.animation = data.flames[rng.next_int<size_t>(data.flames.size())];
        fx.ground = Point<int16_t>(x, y);
        // The first impact starts with the cast so the descent is visible
        // immediately; the rest are staggered so they do not land in one wave.
        fx.delay = first
            ? 0
            : rng.next_int<int32_t>(0, TILE_BARRAGE_STAGGER_MS);
        first = false;
        // The WZ art is authored falling from the upper right to the lower left.
        // Keep every shard that way instead of mirroring it per spawn.
        fx.flip = false;
        tile_effects_.push_back(std::move(fx));
    };

    auto spawn_column = [&](int32_t raw_x) {
        const auto x = static_cast<int16_t>(raw_x);
        for (uint16_t fhid : footholds.get_footholds_at(x)) {
            const auto &fh = footholds.get_foothold(fhid);
            if (fh.is_wall()) {
                continue;
            }
            const auto y = static_cast<int16_t>(fh.ground_below(x) - 1.0);
            if (y < top || y > bottom) {
                continue;
            }
            spawn_tile(x, y);
        }
    };

    for (int32_t x = left; x < right; x += spacing) {
        spawn_column(x);
    }
    spawn_column(right);

    // A tall victim whose body reaches into the box can stand on a platform whose surface
    // lies below the box, and a column may also simply miss the platform under a mob. The
    // damage already landed on those victims, so give each of them an impact on its own
    // platform instead of only on surfaces the box spacing happened to cover.
    for (const auto &entry : result.damage_lines) {
        const int32_t oid = entry.first;
        auto mob = mobs_.get_mobs()->get<Mob>(oid);
        if (!mob || !mob->get().is_alive()) {
            continue;
        }

        const Point<int16_t> feet = mob->get().get_position();
        if (feet.x() < left || feet.x() > right) {
            continue;
        }

        const uint16_t fhid = footholds.get_fhid_below(feet.x(), feet.y());
        if (fhid == 0) {
            continue;
        }
        const auto &fh = footholds.get_foothold(fhid);
        if (fh.is_wall()) {
            continue;
        }
        const auto y = static_cast<int16_t>(fh.ground_below(feet.x()) - 1.0);

        // A flying mob can have any floor far below its feet; only take that floor when it
        // is the surface the mob is standing on (or just under its collision box).
        const Rectangle<int16_t> bounds = mob->get().get_hit_bounds();
        if (y > bounds.bottom() + 1) {
            continue;
        }

        spawn_tile(feet.x(), y);
    }
}

void Combat::queue_arrow_rain(const FallingEffectData &data,
                              Point<int16_t> origin,
                              const Rectangle<int16_t> &box,
                              bool toleft,
                              uint16_t base_delay) {
    if (!data.is_arrow_rain() || box.empty()) {
        return;
    }

    // Mirror the skill's lt/rb box exactly like apply_move mirrors its attack box.
    int32_t left = toleft ? static_cast<int32_t>(origin.x()) + box.left()
                          : static_cast<int32_t>(origin.x()) - box.right();
    int32_t right = toleft ? static_cast<int32_t>(origin.x()) + box.right()
                           : static_cast<int32_t>(origin.x()) - box.left();
    int32_t top = static_cast<int32_t>(origin.y()) + box.top();
    int32_t bottom = static_cast<int32_t>(origin.y()) + box.bottom();
    if (left > right) {
        std::swap(left, right);
    }
    if (top > bottom) {
        std::swap(top, bottom);
    }
    left = std::clamp<int32_t>(left, -32768, 32767);
    right = std::clamp<int32_t>(right, -32768, 32767);
    bottom = std::clamp<int32_t>(bottom, -32768, 32767);

    Randomizer rng;
    const int32_t count = std::max<int32_t>(1, data.count);
    std::vector<int32_t> order(static_cast<size_t>(count));
    for (int32_t i = 0; i < count; ++i) {
        order[static_cast<size_t>(i)] = i;
    }
    for (int32_t i = count - 1; i > 0; --i) {
        std::swap(order[static_cast<size_t>(i)],
                  order[static_cast<size_t>(rng.next_int<int32_t>(i + 1))]);
    }

    const int32_t start = std::max<int32_t>(0, data.start);
    const int32_t interval = std::max<int32_t>(0, data.interval);
    const int32_t fall_ms = std::max<int32_t>(1, data.fall);
    // WZ `special/y` places the spawn line above the caster; the arrows then fall the
    // whole way to the bottom edge of the skill's hit box.
    const int32_t spawn_y =
        static_cast<int32_t>(origin.y()) - std::max<int32_t>(1, data.height_extra);
    const int32_t drop = std::max<int32_t>(1, bottom - spawn_y);
    const int32_t span = std::max<int32_t>(0, right - left);

    for (int32_t i = 0; i < count; ++i) {
        // Split the attack box into `count` horizontal bands and shuffle which band
        // each launch slot gets, so the arrows cover the whole range without falling
        // left-to-right. No foothold lookup: every arrow lands on the hit box's bottom
        // edge and plays out even over gaps or platforms.
        const int32_t band = order[static_cast<size_t>(i)];
        const int32_t band_left = left + span * band / count;
        const int32_t band_right = left + span * (band + 1) / count;
        const int32_t x = band_left
            + rng.next_int<int32_t>(std::max<int32_t>(1, band_right - band_left + 1));

        FallingEffect fx;
        fx.rock = data.rocks[rng.next_int<size_t>(data.rocks.size())];
        fx.ground = Point<int16_t>(static_cast<int16_t>(x),
                                   static_cast<int16_t>(bottom));
        fx.delay = static_cast<int32_t>(base_delay) + start + i * interval;
        fx.height = drop;
        fx.fall_ms = fall_ms;
        fx.burn_ms = 0;
        fx.flip = !toleft;

        // The arrow art is diagonal; derive the flight slope from its own aspect ratio
        // so the descent glides along the streak instead of dropping straight down.
        const Point<int16_t> dims = fx.rock.get_dimensions();
        const float slope = dims.y() > 0
            ? static_cast<float>(dims.x()) / static_cast<float>(dims.y())
            : 1.0f;
        const int32_t drift = static_cast<int32_t>(drop * slope);
        fx.drift_x = fx.flip ? -drift : drift;

        falling_effects_.push_back(std::move(fx));
    }
}

void Combat::queue_arrow_eruption(const FallingEffectData &data,
                                  Point<int16_t> feet,
                                  int16_t half_width) {
    if (!data.is_arrow_eruption()) {
        return;
    }

    Randomizer rng;
    const int32_t start = std::max<int32_t>(0, data.start);
    const int32_t interval = std::max<int32_t>(0, data.interval);
    const int32_t count = std::max<int32_t>(1, data.count);
    const int32_t rise = std::max<int32_t>(1, -data.height_extra);
    const int32_t rise_ms = std::max<int32_t>(1, data.fall);
    const int32_t spread = data.spread_x > 0
        ? std::max<int32_t>(0, data.spread_x)
        : std::max<int32_t>(0, half_width);
    const int32_t jitter_range = std::max<int32_t>(1, spread / 6);

    for (int32_t i = 0; i < count; ++i) {
        EruptionEffect fx;
        fx.arrow = data.rocks[rng.next_int<size_t>(data.rocks.size())];
        int32_t offset = 0;
        if (count > 1) {
            const int32_t span = spread * 2;
            offset = -spread + span * i / (count - 1)
                     + rng.next_int<int32_t>(-jitter_range, jitter_range + 1);
        } else {
            offset = rng.next_int<int32_t>(-spread, spread + 1);
        }
        offset = std::clamp<int32_t>(offset, -spread, spread);
        fx.feet = Point<int16_t>(static_cast<int16_t>(feet.x() + offset),
                                 feet.y());
        fx.delay = start + i * interval;
        fx.rise = rise;
        fx.height = std::max<int32_t>(1, fx.arrow.get_dimensions().y());
        // Climb at `rise` px per `fall` ms; the arrow starts with its top on the feet
        // line, so it also has to clear its own sprite height before stopping `rise` up.
        fx.travel_ms = std::max<int32_t>(
            1, static_cast<int32_t>(std::lround(
                   static_cast<double>(rise + fx.height) * rise_ms
                   / static_cast<double>(rise))));
        eruption_effects_.push_back(std::move(fx));
    }
}

int32_t Combat::queue_burst_effects(const FallingEffectData &data,
                                    Point<int16_t> origin,
                                    const Rectangle<int16_t> &box,
                                    bool toleft,
                                    float speed) {
    if (!data.is_burst() || box.empty()) {
        return 0;
    }

    // Same mirroring as apply_move: the img rectangle is authored facing right, and its
    // left edge is the one the hrange multiplier would stretch.
    int32_t left = toleft ? static_cast<int32_t>(origin.x()) + box.left()
                          : static_cast<int32_t>(origin.x()) - box.right();
    int32_t right = toleft ? static_cast<int32_t>(origin.x()) + box.right()
                           : static_cast<int32_t>(origin.x()) - box.left();
    int32_t top = static_cast<int32_t>(origin.y()) + box.top();
    int32_t bottom = static_cast<int32_t>(origin.y()) + box.bottom();
    if (left > right) {
        std::swap(left, right);
    }
    if (top > bottom) {
        std::swap(top, bottom);
    }
    left = std::clamp<int32_t>(left, -32768, 32767);
    right = std::clamp<int32_t>(right, -32768, 32767);
    top = std::clamp<int32_t>(top, -32768, 32767);
    bottom = std::clamp<int32_t>(bottom, -32768, 32767);

    Randomizer rng;
    const int32_t span = std::max(0, right - left);
    const int32_t height = std::max(0, bottom - top);
    const int32_t count = std::max(1, data.count);
    const float rate = speed > 0.0f ? speed : 1.0f;
    // The prepare charge-up runs at attack-speed rate, so its impact frame lands on
    // the wall clock sooner on a faster weapon. Skills without a prepare use `start`.
    const int32_t base = data.prepare_start > 0
        ? static_cast<int32_t>(std::lround(data.prepare_start / rate))
        : data.start;

    for (int32_t i = 0; i < count; ++i) {
        // Fill the whole lt/rb box, not only its standable surfaces: a random point in
        // both axes, so the blasts cover the full area the skill damages.
        const auto x = static_cast<int16_t>(
            left + rng.next_int<int32_t>(span + 1));
        const auto y = static_cast<int16_t>(
            top + rng.next_int<int32_t>(height + 1));

        TileEffect fx;
        fx.animation = data.rocks[rng.next_int<size_t>(data.rocks.size())];
        fx.ground = Point<int16_t>(x, y);
        fx.delay = base + i * data.interval;
        tile_effects_.push_back(std::move(fx));
    }

    return base;
}

void Combat::extract_effects(const Char &user,
                             const SpecialMove &move,
                             const AttackResult &result,
                             const HitTokens *reserved_hits) {
    AttackUser attack_user = { user.get_skilllevel(move.get_id()),
                               user.get_level(),
                               user.is_twohanded(),
                               !result.toleft,
                               user.get_position(),
                               user.has_full_energy() };
    attack_user.attack_speed = user.get_real_attackspeed();
    // Every damage line of this cast shares one id, so a multi-hit skill flinches and
    // knocks its victim back on the first blow only.
    const uint64_t attack_id = next_hit_token();

    // Sky-fall ultimates resolve their damage against the whole lt/rb box, but their
    // `tile` impacts belong on the platforms inside that box. Spawning them here (the
    // cast path and the echo path both pass through) starts the shower immediately,
    // instead of waiting for each victim's delayed hit/0 to replay the descent.
    const FallingEffectData falling = move.get_falling_effect();
    if (falling.has_tile_barrage()) {
        const SkillData::Stats &stats =
            SkillData::get(move.get_id()).get_stats(attack_user.skill_level);
        queue_tile_barrage(falling, user.get_position(), stats.range,
                           result.toleft, result);
    }
    if (falling.is_arrow_rain()) {
        // 箭雨 starts only after the shot action finishes, falls across the caster's
        // whole attack box, and a whiffed cast still shows the shower.
        const SkillData::Stats &stats =
            SkillData::get(move.get_id()).get_stats(attack_user.skill_level);
        queue_arrow_rain(falling, user.get_position(), stats.range, result.toleft,
                         user.get_attack_animation_remaining());
    }
    int32_t burst_hit_delay = 0;
    if (falling.is_burst()) {
        // Explosion-style skills erupt across their own lt/rb box, independent of how
        // many victims were hit (a whiffed cast still shows the field of blasts).
        const SkillData::Stats &stats =
            SkillData::get(move.get_id()).get_stats(attack_user.skill_level);
        burst_hit_delay =
            queue_burst_effects(falling, user.get_position(), stats.range,
                                result.toleft, user.get_real_attackspeed());
    }

    // The nearest target is struck on the animation's own frame, the farther ones wait in proportion
    // to how much farther they are, so the blows of one area attack land in turn instead of all at
    // once. damage_lines is unordered, hence the sort.
    Point<int16_t> from = user.get_position();
    std::vector<std::pair<int32_t, float>> ranges;

    auto reserve_hit = [&](int32_t oid, size_t line, uint16_t delay) -> uint64_t {
        if (reserved_hits) {
            auto target = reserved_hits->find(oid);
            if (target == reserved_hits->end() || line >= target->second.size()) {
                return 0;
            }
            uint64_t token = target->second[line];
            if (!mobs_.has_pending_hit(oid, token)) {
                return 0;
            }
            mobs_.expect_hit(oid, delay);
            return token;
        }
        uint64_t token = next_hit_token();
        mobs_.queue_hit(oid, token, delay);
        return token;
    };

    for (const auto &[oid, vec] : result.damage_lines) {
        bool original_target = true;
        if (reserved_hits) {
            auto target = reserved_hits->find(oid);
            original_target = target != reserved_hits->end() && !target->second.empty()
                              && mobs_.has_pending_hit(oid, target->second.front());
        }
        if (original_target && mobs_.can_receive_hit(oid)) {
            Point<int16_t> delta = mobs_.get_mob_position(oid) - from;
            ranges.emplace_back(oid, std::hypot(delta.x(), delta.y()));

            int64_t total = 0;
            for (const auto &[amount, critical] : vec) {
                total += amount;
            }
            mobs_.note_damage(oid, result.attacker, static_cast<int32_t>(total));
        } else if (original_target && reserved_hits) {
            // A kill can arrive before the echoed attack is applied. The mob is then DIE/fading
            // and cannot be selected again, so none of these reserved lines will ever be turned
            // into a damage effect. Retire them here or the mob waits on its own tokens forever.
            auto target = reserved_hits->find(oid);
            if (target != reserved_hits->end()) {
                for (uint64_t token : target->second) {
                    mobs_.finish_hit(oid, token);
                }
            }
        }
    }

    std::sort(ranges.begin(), ranges.end(),
              [](const auto &a, const auto &b) { return a.second < b.second; });

    std::vector<std::pair<int32_t, uint16_t>> order;

    if (!ranges.empty()) {
        float nearest = ranges.front().second;
        float span = ranges.back().second - nearest;

        for (const auto &[oid, range] : ranges) {
            uint16_t wait = span > 0.0f
                ? static_cast<uint16_t>(Constants::MOB_HIT_SPREAD_MS * (range - nearest) / span)
                : 0;
            order.emplace_back(oid, wait);
        }
    }

    // 金钱炸弹 (4211006): every exploded meso bursts on its victim on the prone2 strike frame.
    // The mesos are already gone from the floor (server removal packets), so the whole cast
    // resolves as hit bursts and damage numbers on the monsters, with no projectile.
    if (result.skill == SkillId::MESO_EXPLOSION) {
        const uint16_t hitdelay = user.get_attackdelay(0);

        for (const auto &[oid, wait] : order) {
            const auto &vec = result.damage_lines.at(oid);
            std::vector<DamageNumber> numbers = place_numbers(oid, vec);
            const size_t count = std::min(vec.size(), numbers.size());

            for (size_t i = 0; i < count; ++i) {
                DamageEffect effect { attack_user,   numbers[i], vec[i].first,
                                      result.toleft, oid,        move.get_id() };
                effect.user.hit_index = static_cast<uint8_t>(i);
                effect.hit_token = reserve_hit(oid, i, hitdelay);
                effect.attack_id = attack_id;
                damage_effects_.emplace(hitdelay, std::move(effect));
            }
        }

        return;
    }

    // A planted bomb from another player: the bomb and its blast are drawn from the
    // placement echo (Combat::show_remote_bomb), so this damage echo only settles the
    // blows - one damage effect per line, all on the same frame, no projectile.
    if (SkillId::is_placed_bomb(result.skill)) {
        if (result.damage_lines.empty()) {
            return;
        }

        const uint16_t hitdelay = user.get_attackdelay(0);

        // The echo is this blast's settlement: give the hit sample its own budget.
        move.reset_hit_budget();

        // One victim per interval, nearest first, so the echoed hit samples do not stack
        // on the same frame.
        for (size_t v = 0; v < order.size(); ++v) {
            const int32_t oid = order[v].first;
            const auto &vec = result.damage_lines.at(oid);
            std::vector<DamageNumber> numbers = place_numbers(oid, vec);
            const size_t count = std::min(vec.size(), numbers.size());
            const int64_t delay = static_cast<int64_t>(hitdelay)
                                  + static_cast<int64_t>(v)
                                        * Constants::MOB_HIT_SPREAD_MS;
            const uint16_t reserve_delay =
                static_cast<uint16_t>(std::min<int64_t>(delay, 0x7FFF));

            for (size_t i = 0; i < count; ++i) {
                DamageEffect effect { attack_user, numbers[i], vec[i].first,
                                      result.toleft, oid, move.get_id() };
                effect.hit_token = reserve_hit(oid, i, reserve_delay);
                effect.attack_id = attack_id;
                damage_effects_.push(delay, effect);
            }
        }

        return;
    }

    // Chain Lightning: one connected bolt per hop, starting at the caster and continuing
    // from victim to victim. The first link appears on the character's swing; later links
    // propagate outward. The visit order is chosen on the cast frame; echoed packets carry
    // none, so rebuild the same nearest-neighbour walk from the damage targets. A cast
    // that hit nothing shows no bolt at all.
    if (SkillId::is_chain_lightning(result.skill)) {
        if (result.damage_lines.empty()) {
            return;
        }

        std::vector<int32_t> chain;

        if (!result.chain_targets.empty()) {
            for (int32_t oid : result.chain_targets) {
                const bool known =
                    std::find(chain.begin(), chain.end(), oid) != chain.end();
                if (!known && result.damage_lines.count(oid) != 0
                    && mobs_.can_receive_hit(oid)) {
                    chain.push_back(oid);
                }
            }
            // Every selected victim must still get its blow, even if the stored order
            // missed one (e.g. a mob that changed state since the cast frame).
            for (const auto &[oid, wait] : order) {
                if (std::find(chain.begin(), chain.end(), oid) == chain.end()) {
                    chain.push_back(oid);
                }
            }
        } else {
            std::vector<int32_t> remaining;
            for (const auto &[oid, wait] : order) {
                remaining.push_back(oid);
            }

            Point<int16_t> previous = from;
            while (!remaining.empty()) {
                size_t nearest = 0;
                double nearest_distance = 0.0;

                for (size_t i = 0; i < remaining.size(); ++i) {
                    const Point<int16_t> body =
                        mobs_.get_mob_body_position(remaining[i]);
                    const double distance =
                        std::hypot(body.x() - previous.x(),
                                   body.y() - previous.y());

                    if (i == 0 || distance < nearest_distance) {
                        nearest = i;
                        nearest_distance = distance;
                    }
                }

                const int32_t oid = remaining[nearest];
                chain.push_back(oid);
                previous = mobs_.get_mob_body_position(oid);
                remaining.erase(
                    remaining.begin()
                    + static_cast<std::vector<int32_t>::difference_type>(nearest));
            }
        }

        // The first link fires on the cast action's hit frame - the moment the weapon
        // swings out - rather than at input or after the bolt's flight time. Every
        // later hop covers its own distance, so the chain spreads mob by mob.
        uint32_t delay = user.get_attackdelay(0);
        Point<int16_t> previous = from;

        for (size_t hop = 0; hop < chain.size(); ++hop) {
            const int32_t oid = chain[hop];
            const auto &lines = result.damage_lines.at(oid);
            const Point<int16_t> body = mobs_.get_mob_body_position(oid);
            const bool toleft =
                hop == 0 ? result.toleft : body.x() < previous.x();
            const double distance =
                std::hypot(body.x() - previous.x(), body.y() - previous.y());
            const uint32_t travel = static_cast<uint32_t>(
                distance * 1000.0 / Constants::BULLET_SPEED);
            const uint32_t arrival = hop == 0 ? delay : delay + travel;

            AttackUser hop_user = attack_user;
            hop_user.flip = !toleft;

            std::vector<DamageNumber> numbers = place_numbers(oid, lines);
            for (size_t line = 0; line < numbers.size(); ++line) {
                const uint64_t token = reserve_hit(
                    oid, line,
                    static_cast<uint16_t>(
                        std::min<uint32_t>(arrival, 0x7FFFu)));

                DamageEffect effect {
                    hop_user, numbers[line], lines[line].first, toleft, oid,
                    move.get_id()
                };
                effect.hit_token = token;
                effect.attack_id = attack_id;
                // The arc ends on the victim's body centre, so the hit flash is pinned to that
                // same point instead of the mob's default hit anchor.
                effect.flash = { HitFlash::Mode::Impact, body };

                damage_effects_.push(static_cast<int64_t>(arrival), effect);
            }

            // One arc per hop, tiled from the ball variants between the previous point
            // and this victim's body; the next hop starts on the same body, so the
            // arcs join up.
            const Point<int16_t> start = hop == 0
                ? Bullet::muzzle(previous, toleft)
                : previous;
            chain_effects_.push_back(
                { move.get_chain_bullets(user), start, body,
                  static_cast<int32_t>(arrival) });

            previous = body;
            delay = arrival;
        }

        return;
    }

    if (result.bullet && !SkillId::is_shotgun(result.skill)
        && !SkillId::is_stream_spray(result.skill)
        && !SkillId::is_aerial_strike(result.skill)
        && !SkillId::fires_no_projectile(result.skill)) {
        // 断魂箭 3001004 11级起的双箭沿用技能自带的光箭（WZ ball）贴图，两支同时离弦后
        // 一上一下向两端微微散开（ARROW_BLOW_SPREAD_Y 是到达目标处的总间隔）。
        const bool arrow_blow_double =
            result.skill == SkillId::ARROW_BLOW && result.hitcount >= 2;
        // 无形箭 (31005) replaces the equipped arrows of a plain attack with the skill's
        // own ball sprite for as long as the buff is up.
        const Bullet::Sprite &bullet_sprite =
            move.get_id() == 0 && user.has_soul_arrow()
                ? get_move(SkillId::SOUL_ARROW).get_bullet_sprite()
                : move.get_bullet_sprite();
        const int32_t bullet_rotate_period =
            bullet_sprite.rotate_period(user, result.bullet);
        Point<int16_t> origin = user.get_position();

        if (SkillId::is_piercing_projectile(result.skill)) {
            // 穿透箭 / the demon orbs fire a single straight projectile along the muzzle line
            // instead of one aimed projectile per victim. Every hit line rides on the same
            // flight and is released when it passes that victim's body x, so the blows land in
            // path order rather than all at once. The strip itself still comes from the
            // skill's WZ lt/rb, so target selection is unchanged.
            const uint16_t hitdelay = user.get_attackdelay(0);

            int16_t flight = result.shootdistance;
            if (flight == 0) {
                // Other players' packets carry no strip, so rebuild it from the skill's
                // own WZ lt/rb (plus the bow-range multiplier where the data has one).
                const SkillData::Stats &stats =
                    SkillData::get(move.get_id()).get_stats(attack_user.skill_level);
                const int32_t reach = static_cast<int32_t>(
                    std::max(-stats.range.left() * stats.hrange,
                             static_cast<float>(stats.range.right())));
                flight = static_cast<int16_t>(reach);
            }
            if (flight == 0) {
                flight = 400;
            }

            // Keep the aim line at the muzzle height so the flight stays horizontal.
            Point<int16_t> target = origin + Point<int16_t>(
                result.toleft ? -flight : flight, Constants::SHOOT_LINE_Y);
            const int16_t arrow_line_y =
                static_cast<int16_t>(origin.y() + Constants::SHOOT_LINE_Y);

            struct PathVictim {
                int32_t oid;
                int16_t body_x;
            };
            std::vector<PathVictim> path;
            for (const auto &entry : order) {
                path.push_back(
                    { entry.first, mobs_.get_mob_body_position(entry.first).x() });
            }
            std::sort(path.begin(), path.end(),
                      [&](const PathVictim &a, const PathVictim &b) {
                          return result.toleft ? a.body_x > b.body_x
                                               : a.body_x < b.body_x;
                      });

            const int16_t muzzle_x = Bullet::muzzle(origin, result.toleft).x();
            const bool push = SkillId::pushes_pierced_victims(result.skill);
            const int16_t far_x = static_cast<int16_t>(
                origin.x() + (result.toleft ? -flight : flight));

            // 影分身 throws a second Avenger star from behind the caster. The doubled damage
            // lines are split evenly between the two stars - the second half is the clone's
            // low-percentage copy - and the trailing star releases its share when it passes
            // each victim, so the two blows land in front/back stages.
            const bool staged_shadow =
                result.skill == SkillId::AVENGER && user.has_shadow_partner();
            const int16_t behind = static_cast<int16_t>(
                result.toleft ? Constants::SHADOW_PARTNER_OFFSET
                              : -Constants::SHADOW_PARTNER_OFFSET);
            const uint16_t shadow_hitdelay = static_cast<uint16_t>(
                hitdelay + Constants::AVENGER_SHADOW_STAR_GAP_MS);
            const Point<int16_t> shadow_origin =
                staged_shadow ? origin + Point<int16_t>(behind, 0) : origin;
            const int16_t shadow_muzzle_x =
                Bullet::muzzle(shadow_origin, result.toleft).x();

            std::vector<PierceHit> pierce;
            std::vector<PierceHit> shadow_pierce;
            for (const auto &victim : path) {
                const auto &vec = result.damage_lines.at(victim.oid);
                std::vector<DamageNumber> numbers = place_numbers(victim.oid, vec);
                const size_t split =
                    staged_shadow ? vec.size() / 2 : vec.size();

                for (size_t i = 0; i < vec.size(); i++) {
                    const bool shadow_line = i >= split;
                    const uint16_t launch = shadow_line ? shadow_hitdelay : hitdelay;
                    const int16_t from_muzzle =
                        shadow_line ? shadow_muzzle_x : muzzle_x;

                    // The star reaches BULLET_SPEED px/s, so the reservation has to last
                    // until the flight actually crosses this victim.
                    const int32_t travel_ms = static_cast<int32_t>(
                        std::abs(static_cast<int32_t>(victim.body_x) - from_muzzle)
                        * 1000.0 / Constants::BULLET_SPEED);
                    const uint16_t arrival = static_cast<uint16_t>(
                        launch + travel_ms + 2 * Constants::TIMESTEP);

                    DamageEffect effect { attack_user, std::move(numbers[i]),
                                          vec[i].first, result.toleft,
                                          victim.oid, move.get_id() };
                    effect.hit_token = reserve_hit(victim.oid, i, arrival);
                    effect.attack_id = attack_id;
                    if (SkillId::pierces_on_arrow_line(result.skill)) {
                        // Arrow-like shots flash on the line they cross the body at.
                        effect.flash = {
                            HitFlash::Mode::ArrowLine,
                            Point<int16_t>(0, arrow_line_y)
                        };
                    }
                    if (push) {
                        effect.push_target_x = far_x;
                    }
                    auto &list = shadow_line ? shadow_pierce : pierce;
                    list.push_back({ std::move(effect), victim.body_x });
                }
            }

            // 吸血镖 is a claw star like any other, so it bows too. Its victims are struck as
            // the flight line crosses their body x, which the arc does not move - the bow is
            // only how far off that line the sprite is drawn, and at 16px it stays well inside
            // a mob's body. The clone's trailing star takes the opposite bow.
            const bool arc = tosses_arc(user, result.skill);

            // Avenger (4111005) is the big spinning claw star: it skips the thin-star glow
            // halo its broad 72px sprite does not need, and spins through its WZ
            // rotatePeriod. Every other piercing shot is the plain glowing star.
            const auto piercing_shot = [&](Point<int16_t> shot_origin,
                                           int32_t star_index) {
                const bool avenger = result.skill == SkillId::AVENGER;
                StraightBullet::Options options;
                options.arc_bow =
                    arc ? star_arc(star_index, bullet_rotate_period) : 0.0f;
                options.lock_target = true;
                options.glow = !avenger;
                options.spin_period_ms = avenger ? bullet_rotate_period : 0;
                return std::make_unique<StraightBullet>(
                    bullet_sprite, user, result.bullet, shot_origin,
                    result.toleft, options);
            };

            auto hit_bullet = piercing_shot(origin, 0);
            bullet_effects_.emplace(hitdelay, DamageEffect {}, std::move(hit_bullet),
                                    target, static_cast<int16_t>(0),
                                    std::vector<DamageEffect> {},
                                    std::move(pierce));

            if (staged_shadow) {
                auto shadow_bullet = piercing_shot(shadow_origin, 1);
                bullet_effects_.emplace(shadow_hitdelay,
                                        DamageEffect {},
                                        std::move(shadow_bullet),
                                        target + Point<int16_t>(behind, 0),
                                        static_cast<int16_t>(0),
                                        std::vector<DamageEffect> {},
                                        std::move(shadow_pierce));
            }
        } else if (SkillId::is_ltrb_blast(result.skill)) {
            // These skills fire one arrow; the blast at its impact point damages every listed
            // victim. The ordinary path below would spawn one arrow per damage line, which
            // for a 6-target explosion looks like six separate shots. Reserve every hit at
            // the same attack frame, aim the single arrow at the chosen impact point, and
            // carry the remaining blows on that projectile until it lands.
            const int32_t impact_oid = order.empty() ? 0 : order.front().first;
            const uint16_t hitdelay = user.get_attackdelay(0);

            Point<int16_t> target;
            if (reserved_hits == nullptr && move.get_throw_effect().valid()) {
                // Lobbed local casts always fly to the fixed landing point picked at cast
                // time - with or without victims, so a whiff still explodes where it lands.
                target = result.blast_position;
            } else if (SkillId::is_ltrb_blast(result.skill) && impact_oid != 0
                       && reserved_hits == nullptr) {
                // Local casts: keep the visual explosion pinned to the same centre
                // apply_move() used to select the blast victims, even if another victim
                // ends up closer to the player.
                target = result.blast_position;
            } else if (impact_oid != 0) {
                // Echo/other-player packets carry no blast_position - the server never learns
                // the impact centre - so anchor the blast on the nearest victim's body instead.
                target = mobs_.get_mob_body_position(impact_oid);
            } else {
                int16_t flight = result.shootdistance != 0 ? result.shootdistance : 400;
                int16_t xshift = result.toleft ? -flight : flight;
                target = origin + Point<int16_t>(xshift, -26);
            }

            // Inferno's img-driven barrage: meteors glide down along their sprite
            // axis onto the ground around the impact column and leave looping
            // flames there. The blast itself stays anchored to the impact point;
            // the falling effects resolve their own foothold so they never hang on
            // the mob's body. A cast that hit no monster has no damage_lines and
            // no impact_oid - its synthetic arrow-end point is not a blast centre -
            // so it must not spawn rocks or ground flames either.
            const Rectangle<int16_t> blast = SkillData::get(move.get_id())
                                                 .get_stats(attack_user.skill_level).range;

            if (!result.damage_lines.empty() && impact_oid != 0) {
                queue_falling_effects(move.get_falling_effect(), target, hitdelay,
                                      result.toleft, blast);
            }

#ifdef MS_DEBUG_HITBOXES
            // Snapshot the WZ blast rectangle at the same impact point the explosion uses,
            // so the debug overlay shows the real area instead of the bow's attack strip.
            // Lobbed skills already drew their charge-scaled landing box in apply_move.
            if (!move.get_throw_effect().valid()) {
                if (impact_oid != 0 && !blast.empty()) {
                    Rectangle<int16_t> debug_blast = blast;
                    debug_blast.shift(target);
                    debug_explosion_range_ = debug_blast;
                    debug_explosion_range_timer_.set_for(LTRB_BLAST_DEBUG_RANGE_MS);
                } else {
                    debug_explosion_range_.reset();
                    debug_explosion_range_timer_ = false;
                }
            }
#endif

            std::vector<DamageEffect> victims;
            for (const auto &entry : order) {
                const int32_t oid = entry.first;
                const auto &vec = result.damage_lines.at(oid);
                std::vector<DamageNumber> numbers = place_numbers(oid, vec);

                size_t i = 0;
                for (auto &number : numbers) {
                    DamageEffect effect {
                        attack_user,   number, vec[i].first,
                        result.toleft, oid,    move.get_id()
                    };
                    effect.hit_token = reserve_hit(oid, i, hitdelay);
                    effect.attack_id = attack_id;
                    victims.push_back(std::move(effect));
                    i++;
                }
            }

            // The impact effect doubles as the projectile's payload: keep the skill id and the
            // facing so a whiffed charged blast can still be blown up where it lands.
            DamageEffect impact { attack_user, {}, 0, result.toleft, 0, move.get_id() };
            impact.explosion_scale = 1.0f + 0.4f * result.charge_fraction;
            bool impact_assigned = false;
            std::vector<DamageEffect> splash;
            for (auto &victim : victims) {
                if (victim.target_oid == impact_oid && !impact_assigned) {
                    victim.explosion_stage = 1;
                    victim.explosion_position = target;
                    // The charged blast sprite grows with the hold.
                    victim.explosion_scale = 1.0f + 0.4f * result.charge_fraction;
                    impact = std::move(victim);
                    impact_assigned = true;
                    continue;
                }

                if (victim.target_oid == impact_oid) {
                    // Extra damage lines on the impact target share the primary blast.
                    victim.explosion_stage = 3;
                } else {
                    // Every other damaged mob gets the small chain blast, regardless of
                    // where it stands relative to the WZ lt/rb explosion rectangle.
                    victim.explosion_stage = 2;
                    victim.explosion_position =
                        mobs_.get_mob_body_position(victim.target_oid);
                }
                splash.push_back(std::move(victim));
            }

            std::unique_ptr<Bullet> hit_bullet;
            if (move.get_throw_effect().valid()) {
                hit_bullet = std::make_unique<LobBullet>(
                    bullet_sprite, user, result.bullet, origin, result.toleft,
                    move.get_throw_effect().time_ms, move.get_throw_effect().height);
            } else {
                hit_bullet = std::make_unique<StraightBullet>(
                    bullet_sprite, user, result.bullet, origin, result.toleft,
                    StraightBullet::Options {});
            }
            bullet_effects_.emplace(hitdelay,
                                    std::move(impact),
                                    std::move(hit_bullet),
                                    target,
                                    static_cast<int16_t>(0),
                                    std::move(splash));
        } else {
            // Aimed shots fly level with the shooter's hand instead of climbing to each
            // victim's body centre, so they meet the hit flash drawn on that same line.
            const int16_t aim_y = static_cast<int16_t>(
                origin.y() + Constants::SHOOT_LINE_Y);
            // A claw lobs its stars; a bow or gun keeps the flat line. This branch is the
            // aimed shot, so every star here flies at its own victim and the bow is safe.
            const bool arc = tosses_arc(user, result.skill);
            const bool strafe_fan = result.skill == SkillId::STRAFE_BOW;
            int32_t star = 0;

            for (const auto &[oid, wait] : order) {
                const auto &vec = result.damage_lines.at(oid);
                std::vector<DamageNumber> numbers = place_numbers(oid, vec);
                const Point<int16_t> body = mobs_.get_mob_body_position(oid);

                size_t n = numbers.size();
                size_t i = 0;
                // Each star of a multi-star throw lands its own splash independently instead
                // of restarting the previous one's hit sprite.
                const bool independent_hit_fx = arc && n > 1;

                for (auto &number : numbers) {
                    DamageEffect effect {
                        attack_user,   number, vec[i].first,
                        result.toleft, oid,    move.get_id()
                    };
                    if (independent_hit_fx) {
                        effect.user.hit_effect_key =
                            EFFECT_KEY_HIT_PROJECTILE_BASE
                            + static_cast<uint32_t>(i);
                    }

                    // 双箭两支同时离弦，不分前后。
                    uint16_t hitdelay = static_cast<uint16_t>(
                        muzzle_shot_delay(move, user, result.hitcount,
                                          arrow_blow_double ? 0 : i)
                        + wait
                        + static_cast<uint16_t>(i)
                            * projectile_gap_extra_ms(result.skill));
                    effect.hit_token = reserve_hit(oid, i, hitdelay);
                    effect.attack_id = attack_id;

                    const int32_t lane =
                        static_cast<int32_t>(i) * 2 - static_cast<int32_t>(n) + 1;
                    const int16_t launch_yoff = static_cast<int16_t>(
                        lane * projectile_launch_spread_y(result.skill) / 2);
                    const int16_t flight_yoff = static_cast<int16_t>(
                        lane * projectile_spread_y(result.skill) / 2);
                    // Each star of the cast gets its own bow, so the two stars of Double
                    // Throw leave on opposite arcs instead of on top of each other.
                    const Point<int16_t> start = origin + Point<int16_t>(0, launch_yoff);
                    StraightBullet::Options options;
                    if (arc) {
                        options.arc_bow = star_arc(star, bullet_rotate_period);
                        options.glow = true;
                    }
                    auto hit_bullet = std::make_unique<StraightBullet>(
                        bullet_sprite, user, result.bullet, start, result.toleft,
                        options);
                    star++;
                    // Desired flight line; the per-frame re-target re-clamps it into the
                    // victim's sprite as it animates. On arrival the hit flash is pinned to
                    // wherever the shot actually stopped, so both share one position.
                    const int16_t flight_y = static_cast<int16_t>(aim_y + flight_yoff);
                    const Point<int16_t> scatter =
                        projectile_hit_scatter(arc, i, n);
                    const int16_t target_x = mobs_.clamp_mob_hit_x(
                        oid, static_cast<int16_t>(body.x() + scatter.x()));
                    // 箭扫射的扇形绕手部高度线展开；敌人站在这条线之外（斜方向）时绕敌人身体
                    // 中心展开，否则四支箭会全部压到敌人同一侧边缘、又叠成一条直线。
                    const int16_t line_y = strafe_fan
                        ? static_cast<int16_t>(
                            strafe_fan_center_y(mobs_, oid, aim_y, body)
                            + flight_yoff)
                        : flight_y;
                    const int16_t target_y = mobs_.clamp_mob_hit_y(
                        oid, static_cast<int16_t>(line_y + scatter.y()));

                    bullet_effects_.emplace(
                        hitdelay,
                        std::move(effect),
                        std::move(hit_bullet),
                        Point<int16_t>(target_x, target_y),
                        strafe_fan ? aim_y : flight_y,
                        std::vector<DamageEffect> {},
                        std::vector<PierceHit> {},
                        strafe_fan
                            ? Point<int16_t>(
                                  scatter.x(),
                                  static_cast<int16_t>(flight_yoff + scatter.y()))
                            : scatter);
                    i++;
                }
            }

            if (result.damage_lines.empty()) {
                // An unaimed projectile flies to the far edge of its attack's strip, which apply_move
                // worked out from the weapon band (carrying the 远程箭 bonus) or the skill's own lt/rb.
                int16_t flight = result.shootdistance != 0 ? result.shootdistance : 400;
                int16_t xshift = result.toleft ? -flight : flight;
                Point<int16_t> target = origin + Point<int16_t>(xshift, -26);

                for (int i = 0; i < result.hitcount; i++) {
                    DamageEffect effect { attack_user, {}, 0, false, 0, 0 };
                    const int32_t lane = i * 2 - result.hitcount + 1;
                    const int16_t launch_yoff = static_cast<int16_t>(
                        lane * projectile_launch_spread_y(result.skill) / 2);
                    const int16_t flight_yoff = static_cast<int16_t>(
                        lane * projectile_spread_y(result.skill) / 2);
                    // Nothing to hit, so the star bows up and then holds its apex level to the
                    // end of the strip instead of arcing back onto the launch line (there is no
                    // impact to meet). A hit-seeking star above keeps the full arc that lands it
                    // on the victim, so its sprite and the flash converge.
                    const Point<int16_t> start = origin + Point<int16_t>(0, launch_yoff);
                    StraightBullet::Options options;
                    if (arc) {
                        options.arc_bow = star_arc(star, bullet_rotate_period);
                        options.level_off = true;
                        options.glow = true;
                    }
                    auto hit_bullet = std::make_unique<StraightBullet>(
                        bullet_sprite, user, result.bullet, start, result.toleft,
                        options);
                    star++;
                    bullet_effects_.emplace(
                        muzzle_shot_delay(move, user, result.hitcount,
                                          arrow_blow_double
                                              ? 0
                                              : static_cast<size_t>(i))
                            + static_cast<uint16_t>(i)
                                * projectile_gap_extra_ms(result.skill),
                        std::move(effect),
                        std::move(hit_bullet),
                        target + Point<int16_t>(0, flight_yoff));
                }
            }
        }
    } else {
        // 突进 (11006) carries every mob it struck to the end of its dash like 飞龙冲击波
        // (31004). The push runs at the dash's own speed so the victims travel with the caster.
        int16_t rush_end_x = 0;
        double rush_push_speed = 0.0;
        if (result.skill == SkillId::RUSH_HERO) {
            const int32_t reach = rush_reach(
                SkillData::get(result.skill).get_stats(attack_user.skill_level));
            rush_end_x = static_cast<int16_t>(
                from.x() + (result.toleft ? -reach : reach));
            const uint16_t dash_ms = user.get_attackdelay(1);
            rush_push_speed = dash_ms > 0
                ? static_cast<double>(reach) * 1000.0 / dash_ms
                : Constants::MOB_PUSH_SPEED;
        }

        for (const auto &[oid, wait] : order) {
            const auto &vec = result.damage_lines.at(oid);

            // 影分身 (4111002) appends the clone's copy of each line after the originals.
            // Time each copy on its source line's strike frame so every punch lands both
            // blows together, instead of pushing the copies past the last strike frame.
            size_t base_count = vec.size();
            if (vec.size() > 1) {
                size_t natural = 1;
                if (result.skill != 0) {
                    const SkillData::Stats &stats = SkillData::get(result.skill)
                                                        .get_stats(attack_user.skill_level);
                    natural = result.type == Attack::RANGED
                                  ? static_cast<size_t>(stats.bulletcount)
                                  : static_cast<size_t>(stats.attackcount);
                }
                if (natural > 0 && vec.size() == natural * 2) {
                    base_count = natural;
                }
            }

            // 英雄 1121008 的两段伤害先后落地，数字各自从固定的头部位置冒出，
            // 不做上下分行的叠加排布。
            std::vector<DamageNumber> numbers = place_numbers(
                oid, vec, base_count < vec.size() ? base_count : 0,
                result.skill != SkillId::BRANDISH);

            size_t i = 0;

            for (auto &number : numbers) {
                const size_t strike = i < base_count ? i : i - base_count;
                // Burst skills do not land on the swing frame: their victims take the
                // blow when the first special blast erupts, so the damage numbers and
                // the explosion appear on the same frame.
                uint16_t hitdelay = static_cast<uint16_t>(
                    wait + (falling.is_burst() ? burst_hit_delay
                                               : user.get_attackdelay(strike)));
                uint64_t token = reserve_hit(oid, i, hitdelay);

                DamageEffect effect { attack_user,   number, vec[i].first,
                                      result.toleft, oid,    move.get_id(),
                                      result.knockback, token };
                effect.attack_id = attack_id;
                effect.knockback_chance = result.knockback_chance;
                effect.user.hit_index = static_cast<uint8_t>(i);
                if (rush_end_x != 0) {
                    effect.push_target_x = rush_end_x;
                    effect.push_speed = rush_push_speed;
                }
                damage_effects_.emplace(hitdelay, std::move(effect));

                i++;
            }
        }
    }
}

std::vector<DamageNumber> Combat::place_numbers(
    int32_t oid,
    const std::vector<std::pair<int32_t, bool>> &damage_lines,
    size_t pair_base,
    bool stack) {
    std::vector<DamageNumber> numbers;
    int16_t head = mobs_.get_mob_head_position(oid).y();

    auto place = [&](size_t index) {
        const auto &[amount, is_critical] = damage_lines[index];
        DamageNumber::Type type = is_critical ? DamageNumber::Type::CRITICAL
                                              : DamageNumber::Type::NORMAL;
        DamageNumber number(type, amount, head);
        if (stack) {
            head -= DamageNumber::row_height(is_critical);
        }
        return number;
    };

    if (pair_base == 0 || damage_lines.size() != pair_base * 2) {
        numbers.reserve(damage_lines.size());
        for (size_t i = 0; i < damage_lines.size(); i++) {
            numbers.emplace_back(place(i));
        }
        return numbers;
    }

    numbers.resize(damage_lines.size());
    for (size_t k = 0; k < pair_base; k++) {
        numbers[k] = place(k);
        numbers[pair_base + k] = place(pair_base + k);
    }
    return numbers;
}

void Combat::show_buff(int32_t cid, int32_t skillid, int8_t level) {
    if (auto ouser = chars_.get_char(cid)) {
        OtherChar &user = *ouser;
        user.update_skill(skillid, level);

        const SpecialMove &move = get_move(skillid);

        // 二段跳 (4111006): the caster draws the world-anchored Flying ring in
        // apply_use_movement; other players get this echo instead.
        if (skillid == SkillId::Id::FLASH_JUMP) {
            explosions_.push_back({ Char::char_effect(CharEffect::Id::FLASH_JUMP),
                                    user.get_position(),
                                    user.getflip(),
                                    1.0f });
        }

        move.apply_useeffects(user);
        if (!user.is_climbing() || move.is_attack()) {
            move.apply_actions(user, Attack::Type::MAGIC);
        }
    }
}

void Combat::show_player_buff(int32_t skillid) {
    get_move(skillid).apply_useeffects(player_);
}

void Combat::show_affected_by_buff(int32_t cid, int32_t skillid, int8_t level) {
    if (auto ouser = chars_.get_char(cid)) {
        OtherChar &user = *ouser;
        user.update_skill(skillid, level);

        const SpecialMove &move = get_move(skillid);
        move.apply_affected_effects(user);
    }
}

void Combat::show_player_affected_by_buff(int32_t skillid) {
    get_move(skillid).apply_affected_effects(player_);
}

void Combat::give_foreign_buff(int32_t cid, int32_t skillid, int8_t level) {
    if (auto ouser = chars_.get_char(cid)) {
        OtherChar &user = *ouser;
        user.update_skill(skillid, level);

        user.add_recurring_effect(
            img::wz::skill["MobSkill.img"][skillid]["level"][level]["affected"]);
    }
}

void Combat::show_player_disease(int32_t skillid, int8_t level) {
    player_.add_recurring_effect(
        img::wz::skill["MobSkill.img"][skillid]["level"][level]["affected"]);
}

const SpecialMove &Combat::get_move(int32_t move_id) {
    if (move_id == 0) {
        return regular_attack_;
    }

    auto iter = skills_.find(move_id);

    if (iter == skills_.end()) {
        iter = skills_.emplace(move_id, move_id).first;
    }

    return iter->second;
}
}  // namespace ms