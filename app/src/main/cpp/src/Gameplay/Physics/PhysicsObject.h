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

#include <algorithm>
#include <cmath>
#include <vector>

#include "../../Constants.h"
#include "../../Template/Interpolated.h"
#include "../../Template/Point.h"

namespace ms {
// Positions are in pixels, speeds are in pixels per second and forces are in pixels per second
// squared - the same units Map/Physics.img uses - so a value read from the archive is assigned
// without being translated first. The simulation still only runs once per timestep, which is where
// the step() accessors come in: they are the distance actually covered in one update.
struct MovingObject {
    Linear<double> x{};
    Linear<double> y{};
    double hspeed = 0.0;
    double vspeed = 0.0;
    // Records a vertical constraint even when this step's mean vertical travel is zero.
    bool vertical_limited = false;

    void normalize() {
        x.normalize();
        y.normalize();
    }

    void move() {
        x += hstep();
        y += vstep();
    }

    double hstep() const { return hspeed * Constants::TICK_SECONDS; }

    double vstep() const { return vspeed * Constants::TICK_SECONDS; }

    void set_x(double d) { x.set(d); }

    void set_y(double d) { y.set(d); }

    void limitx(double d) {
        x = d;
        hspeed = 0.0;
    }

    void limity(double d) {
        y = d;
        vspeed = 0.0;
        vertical_limited = true;
    }

    // Distance in pixels, delay in milliseconds of game time: the quotient is a speed in pixels per
    // real second, which is what makes the move take the delay it names whatever the timestep is.
    void movexuntil(double d, uint16_t delay) {
        if (delay) {
            hspeed = (d - x.get()) * Constants::SIMULATION_SPEED * 1000 / delay;
        }
    }

    void moveyuntil(double d, uint16_t delay) {
        if (delay) {
            vspeed = (d - y.get()) * Constants::SIMULATION_SPEED * 1000 / delay;
        }
    }

    bool hmobile() const { return hspeed != 0.0; }

    bool vmobile() const { return vspeed != 0.0; }

    bool mobile() const { return hmobile() || vmobile(); }

    double crnt_x() const { return x.get(); }

    double crnt_y() const { return y.get(); }

    double next_x() const { return x + hstep(); }

    double next_y() const { return y + vstep(); }

    int16_t get_x() const {
        double rounded = std::round(x.get());
        return static_cast<int16_t>(rounded);
    }

    int16_t get_y() const {
        double rounded = std::round(y.get());
        return static_cast<int16_t>(rounded);
    }

    int16_t get_last_x() const {
        double rounded = std::round(x.last());
        return static_cast<int16_t>(rounded);
    }

    int16_t get_last_y() const {
        double rounded = std::round(y.last());
        return static_cast<int16_t>(rounded);
    }

    Point<int16_t> get_position() const { return { get_x(), get_y() }; }

    int16_t get_absolute_x(double viewx, float alpha) const {
        return static_cast<int16_t>(std::round(get_absolute_x_d(viewx, alpha)));
    }

    int16_t get_absolute_y(double viewy, float alpha) const {
        return static_cast<int16_t>(std::round(get_absolute_y_d(viewy, alpha)));
    }

    // Unrounded absolute coordinates. A scrolling background accumulates its offset forever;
    // the int16_t accessors above would wrap that sum once it passed 32767 pixels and make the
    // picture jump. Callers that tile the result need the full sum so they can wrap it by the
    // tile size first and only truncate the small remainder.
    double get_absolute_x_d(double viewx, float alpha) const {
        double interx = x.normalized() ? std::round(x.get()) : x.get(alpha);

        return interx + viewx;
    }

    double get_absolute_y_d(double viewy, float alpha) const {
        double intery = y.normalized() ? std::round(y.get()) : y.get(alpha);

        return intery + viewy;
    }

    Point<int16_t> get_absolute(double viewx, double viewy, float alpha) const {
        return { get_absolute_x(viewx, alpha), get_absolute_y(viewy, alpha) };
    }
};

// Structure that contains all properties necessary for physics calculations
struct PhysicsObject : public MovingObject {
    // Determines which physics engine to use. NORMAL and ICE share the ground integrator and
    // all terrain checks; FLOATING is a water-surface body (floatDrag1/2 + floatCoefficient).
    enum Type { NORMAL, ICE, SWIMMING, FLYING, FLOATING, FIXATED };

    enum Flag {
        NO_GRAVITY = 0x0001,
        TURN_AT_EDGES = 0x0002,
        CHECK_BELOW = 0x0004
    };

    Type type = Type::NORMAL;
    int32_t flags = 0;
    uint16_t fhid = 0;
    double fhslope = 0.0;
    // Unit tangent of the foothold in the +x direction. The original client stores
    // footholds as a normalized (cos, sin) pair, not as dy/dx:
    //   cos = 1 / sqrt(1 + slope^2),  sin = slope * cos.
    // Flat ground is (1, 0); the sampled slopes are (0.832050, +/-0.554700).
    // Recovered from the live foothold tree and VA 0x9B242B / 0x9B244A.
    double fhcos = 1.0;
    double fhsin = 0.0;

    // Standing-jump landing on a slope: with no direction key held the body
    // keeps half the impact velocity's tangential projection and slides down
    // (REPORT.md 5.9). Holding a direction suppresses this entirely so a
    // running jump keeps its speed. One-shot EVENT, not a per-frame terrain
    // condition: FootholdTree::limit_movement also fires on every standing /
    // walking tick (gravity keeps vspeed > 0 and crnt_y <= ground <= next_y),
    // so was_airborne gates it to the tick onground flips false -> true.
    bool was_airborne = false;
    bool landing_conversion = false;
    uint16_t landing_fhid = 0;
    double landing_vx = 0.0;
    double landing_vy = 0.0;
    double landing_fhcos = 1.0;
    double landing_fhsin = 0.0;
    // Sign of hforce at the START of the tick (move_normal clears it). This is
    // the client's encrypted movement direction at object+0x150, getter 0x416563.
    double landing_input_dir = 0.0;

    // Direction that was held when this jump was launched, and whether a
    // DIFFERENT direction was pressed while airborne. The landing rules are
    // input-priority while a steer is held, except when the steer changed in
    // mid-air: that one landing is allowed to use the client's own projection
    // + opposite-input clamp so the body stops the old momentum and the new
    // direction drives it immediately. Jump and movement are therefore handled
    // independently: a changed steer cancels the automatic re-jump, a released
    // steer leaves the jump armed. This is a user-specified behaviour, not a
    // value measured from the PC client, and is marked as such in REPORT.md.
    double jump_input_dir = 0.0;
    bool air_direction_changed = false;

    int8_t fhlayer = 0;
    double groundbelow = 0.0;
    bool onground = true;
    bool enablejd = false;

    // A deliberate down-jump releases only its old connected floor component.
    // Keep the departure id separate from the candidate landing foothold; walls
    // still use it, while the tree lazily collects the finite non-wall floor ids.
    uint16_t drop_from_fhid = 0;
    std::vector<uint16_t> drop_footholds;

    // hop_speed is an upward launch speed like the one a climber keeps at the top of a rope: the
    // body leaves the old floor with it, rises a few pixels, then falls through it. The
    // floor being dropped from is ignored for the whole descent, so the hop cannot seat him back on
    // it. Passing zero keeps any caller that has no hop unchanged.
    bool drop_through(double hop_speed = 0.0) {
        if (!onground || !enablejd || !fhid || !std::isfinite(groundbelow)
            || groundbelow <= crnt_y()) {
            return false;
        }
        drop_from_fhid = fhid;
        drop_footholds.clear();
        y = groundbelow;
        vspeed = -std::max(0.0, hop_speed);
        onground = false;
        return true;
    }

    bool ignores_drop_floor(uint16_t id) const {
        return drop_from_fhid && (id == drop_from_fhid
            || std::binary_search(drop_footholds.begin(), drop_footholds.end(), id));
    }

    void clear_drop() {
        drop_from_fhid = 0;
        drop_footholds.clear();
    }

    // Surface of the foothold currently under the object. friction is dimensionless: 1.0 is
    // ordinary ground, the archive's minFriction is the slipperiest ice, maxFriction the
    // grippiest. foothold_force is the WZ `force` conveyor push in px/s^2, signed by direction.
    // FootholdTree::update_fh refreshes both every tick and selects ICE from them.
    double surface_friction = 1.0;
    double foothold_force = 0.0;

    // A map that declares a swimArea gives the body a waterline. FLOATING bodies are pulled
    // back to it by floatCoefficient * gravityAcc instead of falling under full gravity.
    bool floating = false;
    double waterline = 0.0;

    // Accelerations applied by whatever is steering this object, and the sums the integrator
    // builds from them, both in pixels per second squared.
    double hforce = 0.0;
    double vforce = 0.0;
    double hacc = 0.0;
    double vacc = 0.0;

    // Per-object terminal falling speed in px/s; 0 keeps the archive's fallSpeed. 轻羽鞋
    // (5201005) lowers it for the buff's duration so the body glides down.
    double fall_speed_cap = 0.0;

    // How far one force alone carries the object during a single timestep, in pixels. This is the
    // term that a step projection has to add to hstep() to see where the object will be next tick.
    double hpush() const {
        return hforce * Constants::TICK_SECONDS * Constants::TICK_SECONDS;
    }

    double vpush() const {
        return vforce * Constants::TICK_SECONDS * Constants::TICK_SECONDS;
    }

    void apply_substep(double dx, double dy) {
        x.shift(dx);
        y.shift(dy);
    }

    // Ground movement (including ice) shares the swept-terrain path; a floating body does not.
    bool is_ground_type() const {
        return type == Type::NORMAL || type == Type::ICE;
    }

    // Flight is bound by the map's edges only: it never lands on, follows or collides with
    // a platform.
    bool is_flying() const { return type == Type::FLYING; }

    bool is_flag_set(Flag f) { return (flags & f) != 0; }

    bool is_flag_not_set(Flag f) { return !is_flag_set(f); }

    void set_flag(Flag f) { flags |= f; }

    void clear_flag(Flag f) { flags &= ~f; }

    void clear_flags() { flags = 0; }
};

// Decode legacy fixed-point force/drag values against a fixed reference period. This conversion
// is independent of the simulation timestep: changing update resolution must not change the
// accelerations and damping loaded from Physics.img.
namespace tick_units {
    inline double velocity(double pixels_per_tick) {
        return pixels_per_tick / Constants::PHYSICS_REFERENCE_SECONDS;
    }

    inline double accel(double pixels_per_tick_squared) {
        return pixels_per_tick_squared
            / (Constants::PHYSICS_REFERENCE_SECONDS * Constants::PHYSICS_REFERENCE_SECONDS);
    }
}  // namespace tick_units
}  // namespace ms