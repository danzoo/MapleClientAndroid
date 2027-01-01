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

#include <cmath>
#include <cstdint>

#include "Template/Point.h"
#include "Template/Singleton.h"

namespace ms::Constants {
// Rate the picture is held to, in frames per real second. Rendering only: the simulation below runs
// at a rate of its own and each frame is drawn at the moment it belongs to, so nothing about this
// number changes how fast the game plays.
constexpr double FRAME_RATE = 60;

// Simulation resolution in milliseconds of game time. The accumulator schedules updates from
// this duration, and animations/timers consume the same duration per update; at simulation
// speed 1.0, changing the resolution alone must not change the intended px/s movement speeds.
//
// Keep a 14 ms simulation step. The baseline walk is walkSpeed * SPEED / 100 =
// 125 px/s at SPEED 100, or 1.75 pixels per step; it does not require changing the simulation
// frequency. Physics.img does not specify a timestep, so the legacy force/drag ratio is a
// conversion calibration, not proof of the original client's update period.
constexpr uint16_t TIMESTEP = 14;

// Legacy unit conversion still used by the flight / swim / floating models, which have NOT been
// measured against the original client. It is a calibration, not a recovered value. Ground
// motion no longer uses it: the PC baseline below gives the forces' real magnitude.
constexpr double PHYSICS_REFERENCE_SECONDS = 0.014;

// Ground motion recovered from a 90 s read-only per-frame capture of the original PC client
// (evidence/baseline/physics_baseline.json in F:\Rb\pys, REPORT.md section 5.8). Observed on
// flat ground, with 554 distinct client ticks:
//
//   tick dt                 30 ms  (the original's update period; this port keeps 14 ms)
//   key held     vx += 42 px/tick  -> 1400 px/s^2, hard cap at 125 px/s
//   key released vx -= 24 px/tick  ->  800 px/s^2, clamped at zero, no overshoot
//   gravity      vy += 60 px/tick  -> 2000 px/s^2, cap 670 px/s, jump v0 -555 px/s
//   position     trapezoidal: pos += (v_old + v_new) / 2 * dt (median residual 0 px)
//
// The two horizontal accelerations are exactly walkForce / 100 and walkDrag / 100, so their
// ratio is the archive's walkForce : walkDrag = 1.75. The shared divisor is the runtime mass/t
// scale that the encrypted getter could not expose statically; it is now MEASURED, not fitted.
// The speed caps come straight from walkSpeed / gravityAcc / fallSpeed / jumpSpeed, every one
// of which the capture reproduced exactly. Integrating accelerations in px/s^2 means a different
// simulation tick only re-samples the same trajectory instead of changing how it feels.
constexpr double PHYSICS_FORCE_DIVISOR = 100.0;
constexpr double ORIGINAL_TICK_SECONDS = 0.030;

// Air steering is derived from the archive keys in PhysicsParams::air_steer_accel()
// and PhysicsParams::air_steer_limit(); see REPORT.md 5.12. It is not a tuned
// coefficient and no separate constant is kept here.

// Fraction of real time the simulation advances at, so 1.0 is real time. Movement, jumps and
// animations are all driven by the timestep, so scaling it slows them together and keeps every
// trajectory intact; lowering walk speed or jump force directly would shorten the jumps instead.
constexpr double SIMULATION_SPEED = 1.0;

// Seconds used by the movement integrators. Ground motion integrates accelerations in px/s^2,
// so a different tick only re-samples the same trajectory; PHYSICS_REFERENCE_SECONDS remains
// only for the unmeasured flight / swim / floating conversions.
constexpr double TICK_SECONDS = TIMESTEP * 0.001 / SIMULATION_SPEED;

// Movement-driven animation consumes 8 ms per pixel. Clock-driven animations instead consume
// TIMESTEP per update; neither calibration depends on a fixed walking displacement per tick.
constexpr float ANIMATION_MS_PER_PIXEL = 8.0f;

// How long loot that a mob dropped stays hidden after its packet arrives, on top of however long
// that mob is still waiting for the blow that killed it. The server sends the loot before it sends
// the kill, so without a wait the items are already flying out of a mob that is still standing.
// Forty updates at the timestep this was written against.
constexpr int16_t DROP_DELAY = 320;

// Longest a mob flinches before the death animation starts, in milliseconds. Only reached if the
// flinch never reports that it has finished playing.
constexpr int16_t HIT_DEATH_WAIT = 320;

// How long a mob keeps its name tag and HP bar up after the last damage packet, in milliseconds.
constexpr int16_t MOB_HP_SHOW_MS = 5000;

// How far short of the end of a platform a knocked-back mob is held. Mobs hang off the point they
// are stored at, so keeping this much clearance stops them from ending up over the gap they would
// fall into.
constexpr int16_t PLATFORM_EDGE_MARGIN = 8;

// Everything below is written for the second rather than for the tick, so that changing TIMESTEP
// re-samples these animations and re-times the physics without changing any of the lengths written
// here. Each one notes the count of updates it was when the tick was 8ms, which is where the
// artwork and the server's timings were calibrated; the millisecond value is that count times 8.

// How long an item's whole flight over level ground lasts, and the half of it spent going up. The
// fall is capped so that an item dropped from a high platform onto a low one falls rather than
// snapping across the gap. The two rises are how far above the ground an item is carried: the toss
// a mob bursts into and the bag throw share the higher one, and being picked up reads as handed
// over rather than thrown again, so it uses the lower one. The pickup hop has its own duration so
// slowing the toss does not hold an item on its way to the hand.
constexpr double DROP_FLIGHT_SECONDS = 0.9;
constexpr double DROP_RISE_SECONDS = DROP_FLIGHT_SECONDS / 2.0;
constexpr double PICKUP_FLIGHT_SECONDS = 0.608;
constexpr double DROP_MAX_FALL_SPEED = 375.0;
constexpr double DROP_TOSS_RISE = 96.0;
constexpr double PICKUP_RISE = 42.0;

// Degrees a second a tumbling icon spins (a fifth of a degree an update), and the idle bob's wave
// (a fortieth). Meso icons keep their upright facing for the whole flight; only item icons tumble.
// Pixels a second the item is lifted as it leaves for the player's hand (five a tick); it is
// fixated, so that speed is walked at, never accelerated into.
constexpr float DROP_SPIN_DEGREES_PER_SECOND = 25.0f;
constexpr float DROP_BOB_DEGREES_PER_SECOND = 3.125f;
constexpr double PICKUP_LIFT_SPEED = 625.0;

// How long loot keeps the drop sound from re-triggering (fifteen updates), how long a portal waits
// before it can be taken again (forty-eight), and how long another character's buffered movement is
// allowed to lag behind the packets (fifty updates).
constexpr uint16_t DROP_SOUND_COOLDOWN_MS = 120;
// A drop's clatter fades with the distance between the monster that dropped it and the local
// player: full volume at the drop spot, silent from this range onwards.
constexpr double DROP_SOUND_RANGE = 850.0;
constexpr uint16_t PORTAL_COOLDOWN_MS = 384;
// How long the hidden portal's ring takes to fade in when the player enters its bounds and to
// fade out after walking away.
constexpr uint16_t PORTAL_HIDDEN_FADE_MS = 300;
constexpr uint16_t OTHERCHAR_BUFFER_MS = 400;

// Pixels the 影分身 (Shadow Partner, 4111002) silhouette stands behind its caster, measured along
// the ground opposite the facing direction. The clone reuses the caster's live look state, so it
// copies every stance, attack swing and expression while the buff lasts.
constexpr int16_t SHADOW_PARTNER_OFFSET = 30;

// On a rope or ladder there is no "behind": the clone hangs below the climber instead, and
// turning or mounting a rope slides it to the new spot rather than snapping there.
constexpr int16_t SHADOW_PARTNER_CLIMB_OFFSET = 40;
constexpr float SHADOW_PARTNER_SLIDE_MS = 80.0f;

// The clone fades in over this long when the buff starts and dims out over the same span when
// the buff ends. Draw-side opacity ramp only; the buff itself is off from the first frame of
// the fade-out.
constexpr uint16_t SHADOW_PARTNER_FADE_MS = 400;

// After 武装 (5221006)'s summon effect plays through the ship frame, the mounted sprite fades
// in over this long instead of popping onto the field.
constexpr uint16_t BATTLESHIP_MOUNT_FADE_MS = 400;

// 隐身 (4001003 Dark Sight / 5101007 Oak Barrel): the body fades to translucent over this long
// when the buff starts and fades back to opaque over the same span when it ends.
constexpr uint16_t STEALTH_FADE_MS = 400;
constexpr float STEALTH_OPACITY = 0.5f;

// 变身 (5111005 Transformation / 5121003 Super Transformation): the normal look fades out
// while the morph form fades in over this long instead of swapping on a single frame.
constexpr uint16_t MORPH_FADE_MS = 400;

// How long a body that has just leapt off a rope or ladder is kept from grabbing that same one back.
// A leap leaves along the rope rather than past an end of it, and the key is still held, so without
// this the next frame undoes the jump. Other ropes stay grabbable during the cooldown so a mid-air
// transfer between two ropes works. Reaching either end of a rope needs no such lock: the grab is
// measured with the same margin as the release, so the rope is out of reach on the frame it lets go.
constexpr uint16_t CLIMB_COOLDOWN_MS = 1000;

// How long one Teleport keeps the next from firing. A local rate limit, not a skill cooltime:
// it carries no description line and no icon cover, and the server never hears about it.
constexpr uint16_t TELEPORT_INTERVAL_MS = 700;

// Half the vertical span of the horizontal Teleport landing box, in pixels. The box is built
// twice this tall, then shifted so its lower edge rests just below the player's feet by
// TELEPORT_LANDING_DROP: it reaches well above head height but stops a little under foot level.
constexpr int16_t TELEPORT_LANDING_HALF_HEIGHT = 55;

// How far, in pixels, the horizontal Teleport landing box is dropped below the player's feet
// (the origin). Its lower edge sits this far under foot level, so a platform slightly below
// the caster still counts as a landing while one far below does not.
constexpr int16_t TELEPORT_LANDING_DROP = 20;

// Horizontal padding of the vertical (up/down) Teleport landing box, in pixels, on either
// side of the caster. The box is taller than the character sprite, so a slope or a
// slightly-offset platform still counts as a landing, but a platform far to the side does not.
constexpr int16_t TELEPORT_LANDING_HALF_WIDTH = 40;

// Horizontal deadzone, in pixels, between the caster and the near edge of the Teleport
// landing box. A teleport must actually cover ground, so platforms within this distance of
// the player are not chosen as a landing; the box starts this far along the travel direction.
constexpr int16_t TELEPORT_MIN_GAP = 40;

// How far, in pixels, a chosen Teleport landing is pulled in from the platform's ends. Landing
// exactly on an edge drops the character off it the moment the walk check runs, so the landing x
// is clamped to at least this far inside the foothold; a platform narrower than twice the margin
// lands at its centre instead.
constexpr int16_t TELEPORT_EDGE_MARGIN = 20;

// How long the debug build keeps drawing the Teleport landing box after the cast, in
// milliseconds. The box is frozen at the moment the skill fires so it stays on screen long
// enough to inspect, but never floats around on its own.
constexpr uint16_t TELEPORT_DEBUG_BOX_MS = 1000;

// How long the debug build keeps drawing the swept body a rope knock-off decision was made
// on, in milliseconds. Frozen at the moment the hit lands (green: climb survived, red:
// knocked off), never a standing overlay.
constexpr uint16_t ROPE_HIT_DEBUG_BOX_MS = 1000;

// How long the screen takes to go out and come back wherever the client fades between maps or
// leaves the game (forty updates of a fortieth of the opacity apiece), and how long a mob takes to
// fade in and out for the same reason.
constexpr uint16_t SCREEN_FADE_MS = 320;
constexpr float MOB_FADE_MS = 320.0f;

// How long a mob holds the stance it was given before it thinks of another one (two hundred
// updates), and how much of that wait a blow spends off the end of it (thirty rather than two
// hundred).
constexpr uint16_t MOB_WANDER_MS = 1600;
// Remote mobs ease toward the controller's reported position instead of jumping to it.
constexpr double MOB_REMOTE_TAU = 0.12;
// How often the controller streams its current position so other clients can walk continuously
// instead of sliding once per wander decision.
constexpr uint16_t MOB_SYNC_MS = 120;
constexpr uint16_t MOB_HIT_GRACE_MS = 240;

// How long the cold tint of a thawing mob takes to fade back to normal after the status ends.
constexpr float MOB_FREEZE_FADE_MS = 250.0f;

// How long Fire Demon's red heat tint takes to ramp in on the landing hit and to fade out once
// the burn status ends.
constexpr float MOB_BURN_FADE_MS = 250.0f;

// The targets of one area attack are struck nearest first, the farther ones waiting in proportion
// to how much farther they are. This is the whole spread, so the nearest lands on the animation's
// own frame and the farthest at most this much later.
constexpr uint16_t MOB_HIT_SPREAD_MS = 100;

// The successive blows of one multi-hit attack that rides the regular stance (no skill action of
// its own, e.g. 二连射) land this far apart, so the two arrows read as a "da-da" double tap instead
// of one merged hit. Attacks with their own action table already carry per-hit frame timing.
constexpr uint16_t MULTI_HIT_SPREAD_MS = 100;

// The arrows of one multi-hit shot are spread vertically around the aim line, this far between
// neighbours, so they read as separate shafts (上下隔开) yet still overlap since an arrow is only
// a few pixels tall. The front-back stagger comes from MULTI_HIT_SPREAD_MS.
constexpr int16_t ARROW_SPREAD_Y = 2;

// 重做后的 断魂箭 (3001004) 11级以上：沿用原版光箭贴图（WZ ball），两支箭从弓口几乎
// 并在一起同时射出，飞行中一上一下向两端微微散开，到达目标处上下共隔 20px（±10px）。
constexpr int16_t ARROW_BLOW_SPREAD_Y = 20;

// 箭扫射 (31007) 四支箭：从弓口贴近（±1/±3px）依次射出，向目标处上下扇形散开，
// 相邻两箭上下相隔 18px（四箭共 ±9/±27px），飞行中连成参考录像里那条斜向箭链。
constexpr int16_t STRAFE_SPREAD_Y = 18;

// A claw throw of several stars fans its impact points into a small cluster on the victim
// instead of stacking every star on the body centre: neighbouring stars step this far
// sideways and alternate this far above/below the aim line, so each star's own hit sprite
// has its own spot to play on.
constexpr int16_t STAR_HIT_SPREAD_X = 5;
constexpr int16_t STAR_HIT_SPREAD_Y = 6;

// Double Throw leaves its second star on the plain MULTI_HIT_SPREAD_MS beat, which keeps the two
// stars close enough in flight to read as one streak. This extra gap widens the front/back pair:
// the second star - with its damage and its release sound - moves back by this much, while the
// first star keeps the afterimage's release frame.
constexpr uint16_t DOUBLE_THROW_STAR_GAP_MS = 100;

// 影分身's Avenger star leaves after the caster's own star. At BULLET_SPEED this beat also sets
// how much later the clone's doubled blow lands on each victim it passes.
constexpr uint16_t AVENGER_SHADOW_STAR_GAP_MS = 120;

// An angry mob is not handed a different movement loop; it only gets a say in the one the wander
// already runs. This is how often its next stance is chosen to close on the player rather than
// rolled as usual, and the horizontal distance under which it stops bothering to close - a mob's
// origin is its foot and a snail is forty-odd pixels across, so this is about where the two are
// already touching and walking on would mean standing on the player.
constexpr float MOB_CHASE_CHANCE = 0.75f;
constexpr double MOB_CHASE_RANGE = 40.0;

// An aggressive mob notices the player inside this box around its feet and auto-aggroes.
// The vertical bound keeps mobs on other platforms from reacting through floors.
constexpr double MOB_AGGRO_RANGE = 300.0;
constexpr double MOB_AGGRO_VERTICAL_RANGE = 150.0;
constexpr int16_t MOB_AGGRO_RETRY_MS = 1500;
// Global gap after a mob's active attack or skill ends before it may begin another.
constexpr int16_t MOB_ACTIVE_ACTION_RECOVERY_MS = 500;

// Fixed projectile speed in pixels per second, including diagonal travel.
// Target distance changes the flight duration, not the speed.
constexpr double BULLET_SPEED = 750.0;

// Mob attackN/info/bulletSpeed, same px/s unit. Only some ball attacks carry the key; the rest
// use the most common archive value.
constexpr double MOB_BULLET_SPEED_DEFAULT = 140.0;

// A throwing star leaves the claw on a lob instead of the flat line an arrow draws: the path
// bows this far off the straight muzzle-to-victim line at mid-flight, upward for even stars and
// downward for odd ones, and the bow widens by the step for every second star. That is what
// makes the stars of one cast read as several stars instead of one streak. The bow is scaled
// down over short flights so a point-blank star does not loop (full bow from this distance on).
//
// A star whose WZ carries no rotatePeriod (金钱镖 2070005 is 48x9) reads flat as it flies, so
// its drawn tilt along the arc is the main cue that it is flying a curve rather than a line -
// and on a long thin sprite the ordinary bow's ~8 degrees is nearly invisible. Those stars bow
// this much higher (~15 degrees over a 300px throw). Stars that carry a rotatePeriod animate
// through their rotation frames and keep the ordinary bow, which already reads as motion.
constexpr float STAR_ARC_BOW = 16.0f;
constexpr float STAR_ARC_BOW_SPINLESS = 30.0f;
constexpr float STAR_ARC_BOW_STEP = 6.0f;
constexpr double STAR_ARC_FULL_BOW_DISTANCE = 120.0;

// Glow underlay for arc-flying stars. A throwing star sprite is a thin sliver (金钱镖 2070005 is
// 48x9) and flies fast, so it barely registers on screen. Each star draws its own texture once,
// enlarged by this scale and at this low opacity, underneath the solid frame - which reads as a
// halo/outline that thickens the silhouette without a real bloom (textures shade multiply-only, so
// they can darken/tint but never brighten). Only aimed shots configured with the glow halo
// enable it; straight bolts stay plain.
constexpr float STAR_GLOW_SCALE = 1.8f;
constexpr float STAR_GLOW_OPACITY = 0.45f;

// How far into its flight a star that never hits anything climbs before it stops rising. An
// unaimed throw has no victim to return to, so past this point the bow holds flat and the star
// flies level at its apex until it runs out of strip and disappears. Half the flight keeps the
// climb and the level run balanced; the rate itself is continuous, so the sprite tilt eases to
// level exactly at this point rather than snapping.
constexpr double STAR_ARC_APEX_FRACTION = 0.5;

// Default ranged hitbox relative to the physical feet position, facing left.
// Full height is 192px, extending 96px above and below the attack origin.
// Mirror horizontally when facing right; skills with their own img lt/rb override this box.
constexpr Point<int16_t> DEFAULT_RANGED_LT(-370, -96);
constexpr Point<int16_t> DEFAULT_RANGED_RB(0, 96);

// Fallback skill and projectile hitboxes expand from a point at the physical feet.
// Reach the resolved top/bottom over the first 300px, then retain a rectangular tail.
// Shorter ranges compress the cone; explicit img and afterimage ranges stay rectangular.
constexpr int16_t DEFAULT_ATTACK_TAPER_LENGTH = 300;

// Projectile launch offsets relative to the physical feet position, also used for line of sight.
// These do not shift the separate attack hitbox. SHOOT_LINE_Y is also the hand-height line that
// per-mob hit flashes are drawn and aimed shots fly on, so the flash and the projectile meet;
// both are clamped into the victim's sprite (Mob::clamp_hit_y) when the shooter is above it.
constexpr int16_t MUZZLE_X = 30;
constexpr int16_t SHOOT_LINE_Y = -26;

// Chain Lightning: each jump reaches the nearest other mob within this many pixels of the
// previous victim's body centre. A hop must also leave the target inside the server's magic
// distance check, which measures the mob's feet against the caster's feet and allows about
// 632px, so a distant victim simply stops the chain instead of raising a distance alarm.
constexpr double CHAIN_LIGHTNING_JUMP_DISTANCE = 200.0;
constexpr double CHAIN_LIGHTNING_MAX_CAST_DISTANCE = 600.0;

// Another player's screen-shaking skill only shakes our camera when they are within the
// server's ranged broadcast distance (850 px: 722500 squared) of us. The server sends attack
// echoes to the whole map under USE_MAXRANGE, so the client has to apply that cutoff itself.
constexpr double REMOTE_SHAKE_RANGE = 850.0;

// Another player's attack sounds (weapon swing, the skill's Use/Hit samples, and the hurt/death
// voices of the mobs their blows land on) are scaled by their distance from the local player:
// full volume at the attacker's feet, fading linearly to silence at this range. Attack echoes
// arrive map-wide under USE_MAXRANGE, so the client applies the cutoff itself; the figure matches
// REMOTE_SHAKE_RANGE and the server's ranged broadcast distance.
constexpr double REMOTE_ATTACK_SOUND_RANGE = 850.0;

// Volume for a sound made at `origin` heard from `listener`, in [0, 1]: full volume at the source,
// fading linearly to silence at `range`. Zero means out of range and the sound must not be started
// at all. The local player's own origin sits on `listener`, so its own sounds always play at full
// volume.
inline float sound_volume_at(Point<int16_t> origin,
                             Point<int16_t> listener,
                             double range) {
    if (range <= 0.0) {
        return 0.0f;
    }
    const double dx = static_cast<double>(origin.x()) - listener.x();
    const double dy = static_cast<double>(origin.y()) - listener.y();
    const double distance = std::sqrt(dx * dx + dy * dy);
    if (distance >= range) {
        return 0.0f;
    }
    return static_cast<float>(1.0 - distance / range);
}

inline float remote_attack_sound_volume(Point<int16_t> origin,
                                        Point<int16_t> listener) {
    return sound_volume_at(origin, listener, REMOTE_ATTACK_SOUND_RANGE);
}

// How long the login wait holds before deciding the server is not going to answer.
constexpr uint32_t LOGIN_WAIT_TIMEOUT_MS = 30000;

// How long one connection attempt gets in full: the name, the dial, and the handshake key that
// follows the dial. It is a bound on the whole sequence rather than each step because the login
// screen has one thing to say about all three - the server is not reachable - and a screen that
// waited on thirty seconds of silence per step would spend most of a minute saying nothing.
constexpr uint32_t CONNECT_TIMEOUT_MS = 5000;

// How long the notice across the top of the screen stays up when the server asks for a banner but
// gives no length. The banner is no longer something the client holds on its own - it arrives with a
// packet and goes when its time is up - so a packet without a time still has to decide one. This is
// the time a short notice needs to cross the bar once at ScrollingNotice's own speed.
constexpr uint32_t SCROLL_NOTICE_DEFAULT_MS = 30000;

// The interface artwork and the world-map arrow are both fed a fraction of the tick rather than all
// of it, because their art was authored to play slower than the game runs: three quarters of a tick
// for the button and inventory shine and the skill effects, an eighth for the arrow crawling around
// the world map.
constexpr uint16_t REDUCED_ANIMATION_MS = TIMESTEP * 3 / 4;
constexpr uint16_t CRAWLING_ANIMATION_MS = TIMESTEP / 8;

// How much of its opacity a buff icon loses a second once its time is nearly up.
constexpr float BUFF_FADE_PER_SECOND = 6.25f;

// Ground motion no longer uses a velocity-proportional damping at all. The original client
// applies a CONSTANT acceleration while a direction is held and a CONSTANT (weaker) deceleration
// when it is released; both are hard-clamped, and the two magnitudes are walkForce / 100 and
// walkDrag / 100. That is why a walk starts in ~90 ms but slides for ~180 ms - one exponential
// time constant could never produce that asymmetry. See PHYSICS_FORCE_DIVISOR above and
// Physics::move_normal for the implementation. Ice/floating/swimming behaviour is derived from
// the same model but has no measured baseline of its own yet.

// The shape of the hop a blow knocks the player into, as the two figures that are actually seen: how
// many pixels the body is lifted off the ground, and how many pixels back it travels over it. They
// are heights and distances rather than speeds because the speeds are worked out from them against
// the gravity the map is using - the lift is whatever speed gravity turns into that height, and the
// sideways speed is the distance divided by the airtime that same lift buys - so setting a height
// cannot shorten the hop and setting a distance cannot change the arc. The reference client's own
// figures (a pixel and a half a tick of shove, three and a half a tick squared of lift, at its 8 ms
// tick) are 48 pixels high and 82 across. The mob's knockback is the acceleration the flinch used to
// add every tick - a fifth of a pixel a tick on the ground, a tenth in the air, where nothing can be
// pushed off against. A mob's hop is delivered once, as a speed of five pixels a tick.
constexpr double PLAYER_KNOCKBACK_HEIGHT = 10.0;
constexpr double PLAYER_KNOCKBACK_DISTANCE = 40.0;
// 激退射杀 (5201006): the backward hop the cast kicks the body into. The level's WZ `range`
// supplies the distance; this height fixes the airtime against the map gravity the same way
// PLAYER_KNOCKBACK_HEIGHT does for a blow.
constexpr double RECOIL_SHOT_HOP_HEIGHT = 30.0;
// Airborne cast of 激退射杀: the upward kick as a share of the ground hop's take-off speed.
constexpr double RECOIL_SHOT_AIR_RISE_SCALE = 0.5;
constexpr double MOB_KNOCKBACK_ACCEL = 3125.0;
constexpr double MOB_KNOCKBACK_ACCEL_AIR = 1562.5;
// Pixels per second of knockback slide per knockback point in the swung weapon's img (bows
// carry 15-75, crossbows 28-35), capped at MOB_KNOCKBACK_MAX_SPEED. The slide covers
// MOB_KNOCKBACK_TRAVEL pixels per point, so a capped slide simply runs longer to keep the
// travel proportional to the points; Power Knockback's img multiplies the points by 3.
constexpr double MOB_KNOCKBACK_SHOVE = 7.5;
constexpr double MOB_KNOCKBACK_MAX_SPEED = 400.0;
constexpr double MOB_KNOCKBACK_TRAVEL = 4.0;
constexpr double MOB_HOP_SPEED = 625.0;
// A mob will not leave the floor it stands on when the next surface below that edge is farther
// than this (vertical pixels), or when nothing lies below it. Keeps wanderers from walking or
// hopping off high ledges onto distant platforms; a short drop stays allowed.
constexpr double MOB_MAX_DROP_HEIGHT = 120.0;

// 二段跳 (4111006): one airborne reuse of a jump per take-off. The cast resets a fall
// into a fresh rise and replaces the body's horizontal speed with one that covers the
// leap's distance. The distance itself grows with skill level and lives in the img
// (Skill/411.img/4111006/level/<n>/x, pixels from a cast at the top of a jump); the rise
// is fixed because the archive carries nothing for it either. The PC client hardcodes
// both, so this rise is this client's own figure - about a jump's height at JUMP 100.
constexpr double FLASH_JUMP_RISE = 550.0;

// Dragon Pulse (31004) drags every pierced victim along the arrow instead of only
// flinching. The slide uses the arrow's own flight speed so a mob the arrow reaches
// reaches the far end together with the arrow itself.
constexpr double MOB_PUSH_SPEED = 750.0;
// Distance from the far end at which a pushed mob is considered to have arrived.
constexpr double MOB_PUSH_ARRIVE = 2.0;

// Pixels per second per stat point. Mob movement retains its own (speed + 100) conversion;
// player walking uses walkSpeed * SPEED / 100 (125 px/s at SPEED 100), and rope/ladder
// climbing uses SPEED. The stat window shows SPEED unchanged.
constexpr float MOB_WALK_SPEED_PER_POINT = 0.9375f;
constexpr float MOB_FLY_SPEED_PER_POINT = 1.25f;
// A flying mob within this distance of a map boundary aims its next wander toward the middle
// of the map instead of rolling a heading that pins it along the edge.
constexpr double MOB_FLY_EDGE_MARGIN = 150.0;
constexpr double CLIMB_SPEED_PER_POINT = 1.0;
constexpr double CHAR_SLOT_SCROLL_SPEED = 125.0;
// How long a freshly created character takes to fade into its slot on the select screen, and a
// deleted one to fade out before the slot empties.
constexpr uint16_t CHAR_SELECT_FADE_MS = 320;

// Dash (5001005) is cast by tapping the same direction key twice in a row.
// The second press has to land inside this window from the first one's press edge.
constexpr int32_t DASH_DOUBLE_TAP_MS = 250;

// A pet's flight drive, and how fast a damage number leaves for the top of the screen (a quarter
// of a pixel a tick). The background scroll is per point of the map's own rx/ry speed. On the
// ground the pet walks at the owner's base walkSpeed (Physics.img, before the SPEED bonus).
constexpr double PET_FLY_ACCEL = 3125.0;
// Horizontal gap the pet keeps before it stops following. Previously 50, which kept it on top of
// the owner; 90 leaves it clearly beside the owner instead. When the target is on another level
// (a platform or step) the pet closes in on the target's x instead so it can jump up or drop.
constexpr int16_t PET_FOLLOW_STOP_X = 90;
// With more than one pet summoned, pets fan out around the owner instead of sharing the
// single-pet deadzone: the lead pet takes the front slot, the rest line up behind it, and each
// closes in on its own slot so their sprites stay apart.
constexpr int16_t PET_FORMATION_SPACING = 64;
constexpr int16_t PET_FORMATION_STOP_X = 8;
constexpr int16_t PET_FOLLOW_LEVEL_Y = 20;
constexpr int16_t PET_FOLLOW_LEVEL_STOP_X = 16;
// Distance at which the pet gives up and warps to the owner, matching the warp effect. Raised from
// the old 150 so following at the owner's own speed, jumping and dropping never trigger it early.
constexpr int16_t PET_FOLLOW_TELEPORT = 280;
// Jumping over steps, platforms and gaps. The launch speed is Physics.img's jumpSpeed, so the
// pet clears the same height as a base-stat character. A higher target within reach, a blocked
// walk or a ledge ahead (target not much lower) each start a jump.
constexpr int16_t PET_JUMP_MIN_RISE = 12;
constexpr int16_t PET_JUMP_REACH_X = 96;
constexpr int16_t PET_JUMP_PROBE_AHEAD = 10;
constexpr int16_t PET_JUMP_LEDGE_DROP = 24;
constexpr uint16_t PET_JUMP_COOLDOWN_MS = 250;
// Delay before the pet follows an owner jump off a rope/ladder, so its leap trails the owner's.
constexpr uint16_t PET_ROPE_JUMP_DELAY_MS = 100;
// How long the quest pet roaming the map (瑞恩的宠物) takes to fade in when it appears.
constexpr float WILD_PET_FADE_MS = 350.0f;
// How long a summoned pet takes to fade in, and a recalled/disappearing pet to fade out.
constexpr uint16_t PET_FADE_MS = 300;
// A pet whose fullness falls below this shows its cry animation until fed back above it.
constexpr uint8_t PET_HUNGRY_FULLNESS = 30;
// Pet Wing Boots / Telescope sweep ranges (px from the pet) and the owner leash before the pet
// gives up chasing a drop. The vertical tolerance keeps a pet on its own platform.
constexpr int32_t PET_SWEEP_RANGE = 160;
constexpr int32_t PET_SWEEP_RANGE_LONG = 320;
constexpr int32_t PET_SWEEP_LEASH = 340;
constexpr int32_t PET_SWEEP_VERTICAL_RANGE = 40;
constexpr int16_t PET_SWEEP_STOP_X = 4;
// Magic Scales only collects drops that have been unowned for over 30 seconds.
constexpr int64_t PET_PICKUP_OTHERS_DELAY_MS = 30000;
// The owner streams its pet's position to the server this often while the pet is moving; each
// sample carries the position, the speed and the time since the previous sample, so an observer
// can replay the path smoothly instead of stepping once per packet.
constexpr uint16_t PET_SYNC_INTERVAL_MS = 100;
// A remote client holds the first sample of a new movement burst this long before replaying it,
// so the next sample is already queued when the first segment ends and network arrival jitter
// cannot starve the playback. Shorter gaps between segments are packet jitter and start at once.
constexpr uint16_t PET_REMOTE_BUFFER_MS = 112;
// Samples claiming a longer span (a stalled sender or a sender without a duration) are played
// over this cap so a remote pet never crawls across the map.
constexpr uint16_t PET_REMOTE_MAX_SEGMENT_MS = 300;
// Queue empty for this long means the pet came to rest; the next moving sample starts a new burst
// and gets the playout buffer again.
constexpr uint16_t PET_REMOTE_REST_MS = 150;
// Sanity bound for a sample's reported speed, in pixels per second.
constexpr double PET_REMOTE_MAX_SPEED = 2000.0;
constexpr double DAMAGE_NUMBER_RISE = 31.25;
constexpr double BACKGROUND_SCROLL_PER_POINT = 7.8125;

// Summon (special map object) tuning. Like mobs, only the owner drives a summon's motion and its
// attacks and streams them to the server; every other client eases toward the relayed position.
//
// === ORIGINAL PC Beholder (skill 1321007): REVERSE-ENGINEERED, NOT TUNED ===
// Source: F:\Rb\pys\evidence\baseline\beholder.csv (193.6 s / 49,732 rows / 300 Hz),
// beholder_parity.json (12/12 PASS), REPORT.md 5.13. Every value here was measured on the
// live client by read-only sampling; none was chosen to make the port feel better. The
// original client ran a fixed 30 ms tick (ORIGINAL_TICK_SECONDS), this port re-samples the
// same rule with TICK_SECONDS (14 ms), so the speeds are written per second, not per tick.
// Beholder is the ONLY summon with a measured baseline; the block below is for the others.
constexpr int16_t SUMMON_BEHOLDER_FOLLOW_DISTANCE_PX = 70;  // object +0x264, 1575/1575 snapshots
// Fixed LINEAR height chase: 7 px per original 30 ms tick (593/637 small steps were exactly 7 px).
constexpr double SUMMON_BEHOLDER_VERTICAL_FOLLOW_SPEED = 7.0 / ORIGINAL_TICK_SECONDS;
// The exact warp thresholds could NOT be recovered. The four observed vertical warps fired at
// 183.9 / 188.2 / 188.9 / 201.0 px of lag and the three horizontal ones at 155.2 / 155.5 /
// 156.0 px. These are OBSERVED LOWER BOUNDS (also used by maple_physics/summon.py), so the true
// thresholds lie in (180, 183.9] and (150, 155.2] px. Bounds, not recovered constants; the
// unclassified t=180.709 s event is deliberately not covered by widening them.
constexpr double SUMMON_BEHOLDER_VERTICAL_WARP_MIN_LAG_PX = 180.0;
constexpr double SUMMON_BEHOLDER_HORIZONTAL_WARP_MIN_LAG_PX = 150.0;

// === LEGACY summon model: CALIBRATION / HAND-TUNED, NOT reverse-engineered ===
// Used only by summons other than Beholder, for which there is no original-client baseline.
// Do NOT present any of these as 1:1 original behaviour (REPORT.md 5.13). The sync cadence
// matches the mob's so remote summons walk as smoothly as remote mobs; 120 ms is a guess
// because the sampler never touched network packets.
constexpr uint16_t SUMMON_SYNC_MS = 120;
// How long a summon holds its attack stance before it may swing again, and how far it reaches.
// The interval is the client's own cadence; the server validates only the reported damage.
constexpr uint16_t SUMMON_ATTACK_INTERVAL_MS = 1400;
// The swing lands on its impact frame, not its first frame: damage is held back until this
// fraction of the attack animation has played, so it scales with each summon's own animation.
// ~0.5 lands mid-slam (e.g. Ifrit's fist meeting the ground at frame 9 of 19), before the
// long recovery tail; too high and the hit reads as landing after the swing already finished.
constexpr double SUMMON_ATTACK_IMPACT_FRACTION = 0.5;
constexpr int16_t SUMMON_ATTACK_RANGE_X = 220;
constexpr int16_t SUMMON_ATTACK_RANGE_Y = 120;
// Flying bird summons (CIRCLE_FOLLOW) orbit this far above the owner's head.
constexpr double SUMMON_FOLLOW_Y = -60.0;
// Ground/companion summons free-roam instead of snapping to the owner every frame. While the
// owner stays inside FREE_ROAM_RADIUS the summon holds its ground (and may still swing at mobs
// in reach); only once the owner leaves that radius does it commit to flying home. The behind
// anchor still keys off the owner's last WALK direction (not the instantaneous facing), so an
// in-place turn never swings the summon to the other side; both axes ease exponentially toward
// the anchor while returning so a fast trip home glides in instead of overshooting.
// All four values below are hand-tuned; the original Beholder has no free-roam hysteresis.
constexpr double SUMMON_COMPANION_Y = -20.0;
constexpr double SUMMON_COMPANION_BACK = 24.0;
constexpr double SUMMON_FREE_ROAM_RADIUS = 130.0;
constexpr double SUMMON_ATTACK_RESUME_DISTANCE = 48.0;
// Beyond this distance from the owner a returning companion stops easing back and instead fades
// out and reappears beside the owner. Hand-tuned: the original snaps in ONE tick.
constexpr double SUMMON_TELEPORT_DISTANCE = 200.0;
// Per-phase length of that fade (out at the old spot, then in at the destination). Shared by the
// legacy companion path and the Beholder-family warps; for the latter the thresholds and
// destinations stay the measured ones and only the travel is faded, which the original did not do.
constexpr uint16_t SUMMON_TELEPORT_FADE_MS = 130;
// Exponential easing time constants. Hand-tuned ("0.12 felt abrupt"); the original uses a
// per-tick displacement mirror and a fixed 7 px/tick chase, with no easing at all.
constexpr double SUMMON_FOLLOW_HEIGHT_TAU = 0.22;
constexpr double SUMMON_FOLLOW_X_TAU = 0.18;
constexpr double SUMMON_CIRCLE_RADIUS = 70.0;
constexpr double SUMMON_CIRCLE_SPEED = 1.6;  // radians per second
// Reported summon damage is rolled strictly under the server's per-hit cap so a small client/server
// stat discrepancy can never trip the damage autoban. Both ends derive the cap from the same
// buffed totals; this margin keeps the local roll comfortably inside it. Hand-tuned; Beholder
// never attacks, so none of the attack values above are verifiable against its baseline.
constexpr double SUMMON_DAMAGE_FRACTION = 0.8;
constexpr double SUMMON_DAMAGE_MIN_FRACTION = 0.55;

// Nothing that is not being pushed keeps going this slowly: below here an object has stopped.
// The archive's minFriction is now used for slippery footholds (see PhysicsParams::clamp_friction
// and Physics::move_normal); this remains the client's own restatement for when a foothold
// gives no friction of its own - the tenth of a pixel a tick it was written at.
constexpr double STOP_SPEED = 12.5;

// How much bigger the interface is drawn than the world around it. Everything the UI lays out is
// measured in a screen that is this much smaller than the real one and then magnified, so raising
// it grows every window, button and piece of text together while the map stays the same size.
constexpr float UI_SCALE = 1.3f;

// A third space, above the world and beside the interface, for the windows that have to read bigger
// than the interface's own magnification allows. It works exactly like UI_SCALE - the window lays
// itself out on a screen this much smaller than the view and is rasterised straight into a target
// the size of the view box - but the two numbers are independent, so growing the windows that opt
// into this pass leaves every other window, and the map, the size it was.
//
// How small a window can be laid out is bounded by the screen it has to fit inside: a panel window
// still has to leave room for whatever it is pinned against, so this sits only a little above
// UI_SCALE. Raising it grows every panel window together, the way UI_SCALE grows the interface.
constexpr float PANEL_SCALE = 1.7f;

// The interface and the panel share one screen, so a point of the interface is this much of a point
// of the panel. Anything that stays on the panel's screen but must not be enlarged - the backdrop a
// panel window is laid over, a control pinned to a corner - is submitted shrunk by this factor,
// which lands every one of its pixels on the pixel the interface would have put it on. The same
// factor brings a pointer, which the interface hands over in its own units, into the panel.
constexpr float PANEL_FROM_UI = UI_SCALE / PANEL_SCALE;

constexpr Point<int16_t> to_panel_space(const Point<int16_t> &uipos) {
    return Point<int16_t>(static_cast<int16_t>(uipos.x() * PANEL_FROM_UI),
                          static_cast<int16_t>(uipos.y() * PANEL_FROM_UI));
}

// The interface is laid out on a screen UI_SCALE smaller than the view, so a placement made
// against the view - a window's stored origin, for instance - has to be brought into that space
// before the interface can use it. Writing it back out goes the other way.
constexpr Point<int16_t> to_ui_space(const Point<int16_t> &viewpos) {
    return Point<int16_t>(static_cast<int16_t>(viewpos.x() / UI_SCALE),
                          static_cast<int16_t>(viewpos.y() / UI_SCALE));
}

constexpr Point<int16_t> to_view_space(const Point<int16_t> &uipos) {
    return Point<int16_t>(static_cast<int16_t>(uipos.x() * UI_SCALE),
                          static_cast<int16_t>(uipos.y() * UI_SCALE));
}

// The bands the game itself measures things in - how close you have to be for an action to take -
// as opposed to how any one input device is driven.
//
// The server rejects pickup requests beyond this box around the character, so the meso-magnet
// buff only asks inside it; a coin farther out is collected once the character walks close enough.
constexpr int16_t AUTO_PICKUP_RANGE_X = 800;
constexpr int16_t AUTO_PICKUP_RANGE_Y = 600;
constexpr int16_t TALK_RANGE = 350;

// How wide a band around a rope or ladder still counts as standing at it. The reference client's ten
// pixels are a mouse-width target; on a phone the position is aimed with a joystick, so the grab has
// to forgive noticeably more. Only the grab reads this - once it lands the character is snapped onto
// the rope's own x, so a wide window cannot make it drift.
constexpr int16_t CLIMB_RANGE_X = 16;

// The vertical margin a climb is measured with: both the grab downwards from a platform and the
// release test read this one number, and for those two it cannot be two numbers - a downward grab
// reaches further past the rope's bottom than a release tested with a narrower margin allows, so it
// would be cancelled on the frame it landed and, with the climb cooldown behind it, read as being
// dropped off the rope. A grab may use a narrower margin than this.
constexpr int16_t CLIMB_MARGIN_Y = 8;

// A character in mid-air that drags up past a rope is not aiming at it, and the window above is wide
// enough that every leap across a rope snatched the character onto it. Only that one approach -
// airborne, upwards - keeps the reference client's own bands; the grabs made from a platform, and the
// downward ones, stay as forgiving as a joystick needs. Nothing here may make the vertical reach
// exceed CLIMB_MARGIN_Y, which is what the release test is measured with.
constexpr int16_t CLIMB_RANGE_X_AIR = 10;
constexpr int16_t CLIMB_MARGIN_Y_AIR = 5;

// How far above a rope's top end a platform may sit and still count as the ledge that rope is
// installed on, which is what decides whether the end of an upward climb is the little release-hop
// onto a platform or a rope that stops in mid-air and holds the climber on it. The climb is let go
// one pixel past the reach of the release test, which is measured with CLIMB_MARGIN_Y, and a body
// released that high has to fall onto the platform rather than back down the rope - so the ledge may
// be at most as far above the rope's end as that release is. Measured in the shipped maps, every
// rope there hangs exactly two pixels under the platform it belongs to, well inside this.
constexpr int16_t CLIMB_TOP_MOUNT_Y = CLIMB_MARGIN_Y + 1;

// The size the login and character selection screens are designed around.
constexpr int16_t LOGIN_WIDTH = 800;
constexpr int16_t LOGIN_HEIGHT = 600;

// The shortcut strip along the bottom of the status bar is a single piece of art holding a grid of
// empty cells, and the quick slots are laid into that grid rather than drawn over it. So the bar's
// own art decides where a slot is: the frame lines sit on a 35px pitch both ways and enclose 32x32
// cells, and measured against the point the art is drawn at the first cell begins 12 in from the
// left and 3 down.
//
// Every cell of the art is a slot: 16 columns by 2 rows, and every one of them stands for a virtual
// key id (QuickSlots::keycode) rather than one of the keyboard's function keys. Folded, the strip
// shows only the leftmost ten columns; the fold button opens it to reach the rest, exactly as the
// original bar works.
// The distance from one cell's top-left to the next, horizontally and vertically: a 32x32 picture
// inside a 3px frame line. Hit testing uses this rather than the picture, so a finger on a border
// still belongs to a slot instead of falling between two of them.
constexpr int16_t QUICKSLOT_PITCH = 35;
constexpr int16_t QUICKSLOT_COLS = 16;
// From the point the art is drawn at to the top-left of the first cell.
constexpr Point<int16_t> QUICKSLOT_ART_ORIGIN(12, 3);

// How a controller is read. These are not the game's own bands but one device's translation of a
// player's hand into them, and every number here was measured off the device rather than taken from
// a specification.
//
// How far from its centre a thumbstick has to be travelled, as a fraction of its own range, before
// it does anything at all. Travel rather than the two axes separately, so pushing diagonally asks
// for the same effort as pushing straight.
//
// It is high because the axis is not a straight reading of the stick: the driver applies its own
// curve on the way, and on the device this was measured on half the axis range was already spent by
// the time the stick had moved a fifth of its physical throw. A threshold that reads as a proper
// deadzone on one axis is therefore crossed before the hand has noticed anything on another. At rest
// the axes read a thousandth, and full deflection reads one, so the whole range is usable.
constexpr double STICK_DEADZONE = 0.75;

// A direction being held doesn't need the stick to stay out at the deadzone edge, since a stick held
// still reports nothing and axes jitter by a percent or two: it is kept down to here, but only while
// the stick still points the same way. Half the engage point rather than a number of its own, so the
// band a direction carries through stays the same share of the stick's travel as the deadzone grows.
constexpr double STICK_RETURN = STICK_DEADZONE * 0.5;

// Around the diagonal the axis that already owns the direction keeps owning it, so a stick parked
// near forty-five degrees doesn't flicker between the two keys as the axes jitter.
constexpr double STICK_AXIS_MARGIN = 0.06;

// No disconnect event reaches the app, so a controller is forgotten once it stays quiet. A stick or
// button held at a constant reading reports nothing either, which is why holding on past this point
// isn't taken for the controller having gone away while it is still being used.
constexpr uint16_t GAMEPAD_CONNECT_TIMEOUT_MS = 5000;

// A controller gives one press for a held input, and the client has no key repeat of its own, so
// anything that has to go on while something is held is renewed on these clocks instead. A keyboard
// arrow hides the same hole because Android repeats it.
//
// Walking is renewed because a press that lands while the character can't take it - mid attack,
// before the map has gone active - would otherwise be lost until the stick was centred and pushed
// again. Attacking because it is what a controller is actually held down for. Picking up is fast
// because loot is picked one item at a time and a pile is worked through. Talking is slow because an
// answer arrives from the server and a second request while the first is outstanding reads as a
// stutter.
//
// Using is the clock for a bound consumable or skill. Nothing on the client holds a potion back after
// a drink or waits out a cast, so this number is the packet rate of a key held down. A skill whose
// conditions fail asks again on this clock but only reports on the chat bar's own, so the hold ends
// up retrying often and reading as one line at a time.
//
// Held at half what it was because a dropped cast otherwise waits this long before it is asked for
// again, which reads as the second skill of a hold lagging behind the first. What is left of that
// gap is the skill's own animation: attacking_ is only let go when the animation ends, so this clock
// cannot bring the next cast on sooner than the last one finishes.
constexpr uint16_t GAMEPAD_WALK_REPEAT_MS = 100;
constexpr uint16_t GAMEPAD_ATTACK_REPEAT_MS = 250;
constexpr uint16_t GAMEPAD_PICKUP_REPEAT_MS = 100;
constexpr uint16_t GAMEPAD_TALK_REPEAT_MS = 500;
constexpr uint16_t GAMEPAD_USE_REPEAT_MS = 150;

// The message window handed to android.widget, measured in interface units like every other window
// so that its lettering lands at the height the interface is drawn at. The row height and the line
// width are taken from the chat bar it replaces, so a line breaks where it used to break.
constexpr int16_t NATIVE_CHAT_WIDTH = 480;
constexpr int16_t NATIVE_CHAT_ROW_HEIGHT = 13;
constexpr int16_t NATIVE_CHAT_ROWS = 8;
// The strips above and below the list, each one as tall as the art it is drawn out of: the top strip
// the window is grabbed by, the tabs, and the band a line is typed into. Measured off the built
// window, so that a window placed by it lands flush with the bottom of the frame rather than hanging
// past it.
constexpr int16_t NATIVE_CHAT_CHROME = 24 + 18 + 28;
constexpr int16_t NATIVE_CHAT_MARGIN_X = 6;
// Nothing of the game's own is left under the window, so it is put against the bottom edge.
constexpr int16_t NATIVE_CHAT_MARGIN_Y = 0;
// Lines kept for the tab that is not open, so switching tabs shows what was missed. The list is
// rebuilt from these when a tab is picked, which is why the number costs little and bounds what a
// long session can hold.
constexpr int32_t NATIVE_CHAT_MAX_LINES = 200;

// How long a character of what a non-player character is saying takes to arrive, in milliseconds. The
// words come one after another rather than all at once, which is what makes a conversation the reader
// has already heard worth skipping: a tap puts up the rest of the page. It is a rate of its own rather
// than a count of updates so that re-tuning the timestep does not quietly change how fast a character
// talks.
constexpr uint16_t NPC_TALK_MS_PER_CHAR = 14;

// How long the dialog is kept up after an answer is sent, waiting for the next page to come back. A
// conversation that continues replaces the words without a blank frame; one that is done sends no
// more, so the wait running out is what takes the dialog down. Blanking on the press instead is what
// made a continuing dialog flash once between the press and the reply.
constexpr uint16_t NPC_TALK_ANSWER_MS = 500;

class Constants : public Singleton<Constants> {
public:
    Constants() : VIEWWIDTH(1280), VIEWHEIGHT(720) {}

    ~Constants() override = default;

    int16_t get_viewwidth() { return VIEWWIDTH; }

    void set_viewwidth(int16_t width) { VIEWWIDTH = width; }

    int16_t get_viewheight() { return VIEWHEIGHT; }

    void set_viewheight(int16_t height) { VIEWHEIGHT = height; }

    // The size of the screen the interface is laid out on. Positions and sizes given in this
    // space are magnified by UI_SCALE on their way to the frame, so a window that has to reach an
    // edge has to be anchored in here rather than in the view size. Rounded up so that an element
    // which is made to fill this screen still covers the view once it is magnified.
    int16_t get_ui_viewwidth() { return static_cast<int16_t>(std::ceil(VIEWWIDTH / UI_SCALE)); }

    int16_t get_ui_viewheight() { return static_cast<int16_t>(std::ceil(VIEWHEIGHT / UI_SCALE)); }

private:
    // Window and screen width.
    int16_t VIEWWIDTH;
    // Window and screen height.
    int16_t VIEWHEIGHT;
};
}  // namespace ms::Constants