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

#include <limits>
#include <unordered_map>
#include <vector>

#include "Foothold.h"
#include "PhysicsObject.h"

namespace ms {
// The collection of platforms in a maple map
// Used for collision-detection
class FootholdTree {
public:
    FootholdTree(const img::node &source);

    FootholdTree();

    // Takes an accelerated PhysicsObject and limits its movement based on the
    // platforms in this tree.
    void limit_movement(PhysicsObject &touse) const;

    // Same check, measured against a displacement given by hand instead of read back off the
    // object's speed. One update taken in pieces needs each piece looked at on its own; asking the
    // whole tick's speed whether it fits would test the end of the tick from the middle of it.
    void limit_movement(PhysicsObject &touse, double hmove, double vmove) const;

    // The field's info/fieldLimit bit 0x20000 (CANNOTJUMPDOWN): even when a platform lies
    // below, Down+Jump is refused for every object on the map.
    void set_cannot_jump_down(bool forbidden);

    // Updates a PhysicsObject's fhid based on its position. Only a completed collision
    // substep may carry its verified support to the new x; external placements must requery.
    void update_fh(PhysicsObject &touse, bool follow_ground = false) const;

    // Determine the point on the ground below the specified position.
    int16_t get_y_below(Point<int16_t> position) const;

    // Determine the platform directly below the specified position, or zero if there is none
    // within the borders of the map. Object queries exclude only its released drop floors.
    uint16_t get_fhid_below(double fx, double fy,
                           const PhysicsObject *object = nullptr) const;

    // Sweep a straight displacement for the first platform surface met from above and report
    // the contact point and foothold. Walls and edges are ignored; used to keep a relayed body
    // on the terrain under its path instead of letting it cut through a platform.
    bool swept_landing(double fromx, double fromy, double tox, double toy,
                       const PhysicsObject &object, double &crossx, double &crossy,
                       uint16_t &fhid) const;

    // Ids of every floor (walls are already absent from the index) whose span
    // covers this x column. Callers decide which of those stacked surfaces they
    // want, e.g. every platform inside a skill's lt/rb box rather than just the
    // one directly below a point.
    std::vector<uint16_t> get_footholds_at(int16_t x) const;

    // Teleport landing query. Scans the columns between near_x and target_x (the horizontal
    // span of the landing box, whose near edge sits a deadzone away from the caster) for a
    // standable surface whose ground lies within the vertical band [top_y, bottom_y]. Walking
    // back from the far column toward the near edge, the first column holding such a surface
    // wins, so the result travels the greatest horizontal distance; at that column the surface
    // closest to foot_y is chosen. Writes the landing position (feet one pixel above the
    // ground, matching the rest of the client) and returns true, or returns false when the box
    // holds nothing to stand on. This keeps a horizontal teleport from dropping the player into
    // a pit or off-map when the destination column has no floor at a reachable height, and from
    // landing on a platform right under the caster when the skill is meant to cover ground.
    bool find_teleport_landing(double near_x, double foot_y, double target_x,
                               double top_y, double bottom_y,
                               Point<int16_t> &out) const;

    // Vertical (up/down) Teleport landing query, the counterpart of the horizontal one
    // above. The landing box spans [left_x, right_x] horizontally and [top_y, bottom_y]
    // vertically (the deadzone and distance are already folded into these bounds by the
    // caller). Among the standable surfaces inside the box the one farthest along the
    // travel direction wins - the highest for up=true, the lowest for up=false - and among
    // surfaces at that extreme the one closest to from_x horizontally is chosen, so the
    // character lands with the least sideways drift. Writes the landing position (feet one
    // pixel above the ground) and returns true, or returns false when the box holds nothing
    // to stand on.
    bool find_teleport_landing_vertical(double from_x, bool up,
                                        double left_x, double right_x,
                                        double top_y, double bottom_y,
                                        Point<int16_t> &out) const;

    // Returns the platform with the specified identifier, or a null platform.
    const Foothold &get_foothold(uint16_t fhid) const;

    // The shelf a ground body stands across: the same-layer, endpoint-exact floor stretch through
    // `fhid`, with the surface height at both ends. A step up or down, a layer change or a gap
    // ends the stretch, unlike the prev/next chain get_platform walks through.
    struct FloorShelf {
        int16_t left = 0;
        int16_t left_y = 0;
        int16_t right = 0;
        int16_t right_y = 0;
        bool valid = false;
    };

    FloorShelf get_floor_shelf(uint16_t fhid) const;

    // Returns the leftmost and rightmost platform positions of the map.
    Range<int16_t> get_walls() const;

    // Returns the topmost and bottommost platform positions of the map.
    Range<int16_t> get_borders() const;

private:
    // Recheck horizontal travel using the surface selected by this substep's landing.
    void limit_movement(PhysicsObject &object, double hmove, double vmove,
                        uint16_t landed_fhid) const;

    // Follow the connected floor/wall chain. Airborne lookups have no horizontal bound;
    // grounded lookups stop once the current substep's destination is inside a floor span.
    // A supplied settled body uses its actual connected support height at each wall.
    double get_air_wall(uint16_t fhid, bool left, double fy,
                        double to_x = std::numeric_limits<double>::quiet_NaN(),
                        const PhysicsObject *supporting = nullptr) const;

    double get_wall(uint16_t fhid, bool left, double fy,
                    const PhysicsObject *supporting = nullptr) const;

    double get_edge(uint16_t fhid, bool left) const;

    const Foothold &get_fh(uint16_t fhid) const;

    // Resolve only the current support's same-layer, shared-endpoint floor chain.
    // Wall checks and completed ground substeps must use the same surface at x.
    const Foothold &connected_support(const PhysicsObject &object, double x) const;

    // With a displacement, reject one-way floors approached from below at the
    // same x on the path. A plain lookup uses NaN and does no path classification.
    uint16_t find_fhid_below(double fx, double fy, const PhysicsObject *object,
                            double hmove = std::numeric_limits<double>::quiet_NaN(),
                            double vmove = 0.0) const;

    void prepare_drop(PhysicsObject &object) const;
    void finish_drop(PhysicsObject &object) const;

    // Where a movement segment first meets terrain it started above, or false when it meets none.
    // Unlike the fall test this also sees ground that rises to meet the body sideways, which is
    // what a slope does to a body knocked back up it.
    bool swept_ground(double fromx, double fromy, double tox, double toy,
                      double &crossx, double &crossy,
                      const PhysicsObject &object) const;

    std::unordered_map<uint16_t, Foothold> footholds_;
    std::unordered_multimap<int16_t, uint16_t> footholds_by_x_;

    Foothold null_fh_;
    Range<int16_t> walls_{std::numeric_limits<int16_t>::min(),
                          std::numeric_limits<int16_t>::max()};
    Range<int16_t> borders_{std::numeric_limits<int16_t>::min(),
                            std::numeric_limits<int16_t>::max()};
    bool cannot_jump_down_ = false;
};
}  // namespace ms