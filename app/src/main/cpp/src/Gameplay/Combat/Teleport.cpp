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
#include "Teleport.h"

#include <algorithm>
#include <cmath>

#include "../../Character/CharEffect.h"
#include "../../Character/Player.h"
#include "../../Constants.h"
#include "../../IO/KeyAction.h"
#include "../Physics/FootholdTree.h"
#include "../Stage.h"

#ifdef MS_DEBUG_HITBOXES
#include "../../Graphics/Color.h"
#include "../../Graphics/GraphicsGL.h"
#endif

namespace ms {

Teleport::Teleport(Player &player) : player_(player) {}

void Teleport::update() {
    interval_.update();
#ifdef MS_DEBUG_HITBOXES
    debug_box_timer_.update();
#endif
}

bool Teleport::landing_box(int32_t distance, Rectangle<int16_t> &box, bool &vertical,
                           bool &up) const {
    const bool left = player_.is_key_down(KeyAction::Id::LEFT);
    const bool right = player_.is_key_down(KeyAction::Id::RIGHT);
    up = player_.is_key_down(KeyAction::Id::UP);
    const bool down = player_.is_key_down(KeyAction::Id::DOWN);
    // Up wins over a simultaneous down, matching the way the ground integrator
    // resolves the pair.
    vertical = up || down;

    const PhysicsObject &phobj = player_.get_phobj();
    const FootholdTree &fht = Stage::get().get_physics().get_fht();
    const double gap = static_cast<double>(Constants::TELEPORT_MIN_GAP);
    const double crnt = phobj.crnt_x();
    const double foot_y = phobj.crnt_y();
    const double span = static_cast<double>(distance);

    if (vertical) {
        // The box sits entirely above (up) or below (down) the caster, offset by the same
        // deadzone as the horizontal one, and is padded sideways a little wider than the
        // character sprite so a slightly offset platform still counts.
        const Range<int16_t> walls = fht.get_walls();
        const double halfw =
            static_cast<double>(Constants::TELEPORT_LANDING_HALF_WIDTH);
        const double lo = up ? foot_y - gap - span : foot_y + gap;
        const double hi = up ? foot_y - gap : foot_y + gap + span;
        box = Rectangle<int16_t>(
            static_cast<int16_t>(std::clamp(crnt - halfw,
                                            static_cast<double>(walls.first()),
                                            static_cast<double>(walls.second()))),
            static_cast<int16_t>(std::clamp(crnt + halfw,
                                            static_cast<double>(walls.first()),
                                            static_cast<double>(walls.second()))),
            static_cast<int16_t>(lo), static_cast<int16_t>(hi));
        return true;
    }

    // One held horizontal arrow travels that way; both held keeps the column.
    const bool toleft = (left && !right) || (!(right && !left) && !player_.getflip());
    const Range<int16_t> walls = fht.get_walls();
    double farx = crnt;
    if (left != right) {
        farx += toleft ? -span : span;
    }
    farx = std::clamp(farx, static_cast<double>(walls.first()),
                      static_cast<double>(walls.second()));

    // The box starts a deadzone away from the caster so a teleport always covers real ground.
    const double nearx = crnt + (farx < crnt ? -gap : gap);
    // The box is shifted so its lower edge rests just below the player's feet (the origin) by
    // TELEPORT_LANDING_DROP: it reaches well above head height but stops a little under foot
    // level, so a platform slightly below the caster still counts while one far below does not.
    const double half =
        static_cast<double>(Constants::TELEPORT_LANDING_HALF_HEIGHT);
    const double drop = static_cast<double>(Constants::TELEPORT_LANDING_DROP);
    box = Rectangle<int16_t>(static_cast<int16_t>(std::min(nearx, farx)),
                             static_cast<int16_t>(std::max(nearx, farx)),
                             static_cast<int16_t>(foot_y - 2.0 * half + drop),
                             static_cast<int16_t>(foot_y + drop));
    return true;
}

bool Teleport::destination(int32_t distance, Point<int16_t> &out) {
    if (interval_) {
        return false;  // Still inside the local repeat interval.
    }

    // A direction key must be held to aim the Teleport. Without one the cast is refused
    // silently - no MP, no effect, no message - instead of drifting along the facing.
    if (!player_.is_key_down(KeyAction::Id::LEFT)
        && !player_.is_key_down(KeyAction::Id::RIGHT)
        && !player_.is_key_down(KeyAction::Id::UP)
        && !player_.is_key_down(KeyAction::Id::DOWN)) {
        return false;
    }

    const PhysicsObject &phobj = player_.get_phobj();

    // Teleport is a ground skill: mid-jump or otherwise airborne on land it is refused
    // silently - no MP, no effect, no red line. Swimming/floating engines never report
    // onground and are excluded from this guard, so water maps keep their freedom.
    if (phobj.is_ground_type() && !phobj.onground) {
        return false;
    }

    Rectangle<int16_t> box;
    bool vertical = false;
    bool up = false;
    if (!landing_box(distance, box, vertical, up)) {
        return false;
    }

    const FootholdTree &fht = Stage::get().get_physics().get_fht();
    bool landed = false;
    if (vertical) {
        landed = fht.find_teleport_landing_vertical(phobj.crnt_x(), up,
                                                    box.left(), box.right(),
                                                    box.top(), box.bottom(), out);
    } else {
        // Walk the box from its far edge back toward its deadzone edge; the first column
        // holding a standable surface is the farthest reachable landing, and at that column
        // the surface closest to the feet wins. Nothing in the box refuses the cast instead
        // of dropping the player into a pit or off-map.
        const bool toleft = box.left() < phobj.crnt_x();
        const double near_x = toleft ? box.right() : box.left();
        const double far_x = toleft ? box.left() : box.right();
        landed = fht.find_teleport_landing(near_x, phobj.crnt_y(), far_x,
                                           box.top(), box.bottom(), out);
    }

#ifdef MS_DEBUG_HITBOXES
    if (landed) {
        // Record the box of the cast that just resolved so the debug overlay can draw exactly
        // the region that was searched, deadzone edge included. The draw window is armed only
        // in teleport_to, so a cast rejected later (e.g. for MP) never paints a box.
        debug_box_ = box;
        debug_origin_ = { static_cast<int16_t>(phobj.crnt_x()),
                          static_cast<int16_t>(phobj.crnt_y()) };
        debug_vertical_ = vertical;
    }
#endif

    return landed;
}

void Teleport::teleport_to(Point<int16_t> destination) {
    const Physics &physics = Stage::get().get_physics();
    PhysicsObject &phobj = player_.get_phobj();

    player_.set_position(destination.x(), destination.y());
    phobj.hspeed = 0.0;
    phobj.vspeed = 0.0;
    phobj.onground = true;

#ifdef MS_DEBUG_HITBOXES
    // The teleport really fired: open the short window that draws the box this cast searched.
    if (debug_box_) {
        debug_box_timer_.set_for(Constants::TELEPORT_DEBUG_BOX_MS);
    }
#endif

    // The Teleport skills carry no `effect` node of their own, so apply_useeffects has nothing
    // to show. The arrival swirl lives in Effect/BasicEff.img/Teleport instead.
    player_.show_effect_id(CharEffect::Id::TELEPORT);

    interval_.set_for(Constants::TELEPORT_INTERVAL_MS);

    // Reattach to the terrain at the new spot so the reported foothold and draw
    // layer are correct immediately instead of a frame later.
    if (uint16_t fhid = physics.get_fht().get_fhid_below(destination.x(),
                                                         destination.y())) {
        phobj.fhid = fhid;
        phobj.fhlayer = physics.get_fht().get_foothold(fhid).layer();
    }
}

#ifdef MS_DEBUG_HITBOXES
void Teleport::draw_debug_box(double viewx, double viewy) const {
    // Only draw the box that was frozen when a teleport actually fired, and only for the
    // short window after the cast - it never previews on its own or follows the character.
    if (!debug_box_timer_ || !debug_box_) {
        return;
    }
    const Rectangle<int16_t> &box = *debug_box_;

    const Point<double> lt(box.left() + viewx, box.top() + viewy);
    const Point<double> rt(box.right() + viewx, box.top() + viewy);
    const Point<double> rb(box.right() + viewx, box.bottom() + viewy);
    const Point<double> lb(box.left() + viewx, box.bottom() + viewy);
    const Color box_color(0.35f, 1.0f, 0.35f, 0.95f);
    auto &graphics = GraphicsGL::get();

    graphics.draw_debug_line(lt, rt, box_color);
    graphics.draw_debug_line(rt, rb, box_color);
    graphics.draw_debug_line(rb, lb, box_color);
    graphics.draw_debug_line(lb, lt, box_color);

    // Mark the deadzone edge - the side of the box nearest the caster - in yellow so the
    // gap between the caster and the landing box is visible. For an up-box that is its
    // bottom edge, for a down-box its top edge; for a horizontal box the nearer side edge.
    const Color gap_color(1.0f, 0.85f, 0.1f, 0.95f);
    if (debug_vertical_) {
        const bool up = debug_origin_.y() > box.bottom();
        const Point<double> a = up ? lb : lt;
        const Point<double> b = up ? rb : rt;
        graphics.draw_debug_line(a, b, gap_color);
    } else {
        const bool near_is_left =
            std::abs(box.left() - debug_origin_.x())
            <= std::abs(box.right() - debug_origin_.x());
        const Point<double> a = near_is_left ? lt : rt;
        const Point<double> b = near_is_left ? lb : rb;
        graphics.draw_debug_line(a, b, gap_color);
    }
}
#endif
}  // namespace ms
