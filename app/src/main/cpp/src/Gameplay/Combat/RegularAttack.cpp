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
#include "RegularAttack.h"

#include "../../Character/EnergyCharge.h"
#include "../../Graphics/EffectLayer.h"

namespace ms {
void RegularAttack::apply_useeffects(Char &) const {}

void RegularAttack::apply_actions(Char &user, Attack::Type type) const {
    action_.apply(user, type);
}

void RegularAttack::apply_stats(const Char &user, Attack &attack) const {
    attack.damagetype = Attack::DMG_WEAPON;
    attack.skill = 0;
    attack.mobcount = 1;
    attack.hitcount = 1;
    attack.stance = user.get_look().get_stance();

    if (attack.type == Attack::CLOSE) {
        // A claw or gun swing is one of several random jabs/slashes; use the band covering
        // all of them, the same one the close-range test uses, instead of the drawn move's box.
        const Weapon::Type weapon = user.get_weapontype();
        attack.range = (weapon == Weapon::CLAW || weapon == Weapon::GUN)
                           ? user.get_look().get_degenerate_range()
                           : user.get_afterimage().get_range();
        attack.preserve_rectangular_range = true;
    }
}

void RegularAttack::apply_hiteffects(const AttackUser &user,
                                     Mob &target,
                                     const HitFlash &) const {
    if (!user.energy_charged) {
        return;
    }

    // Full 能量获得 (5110001): every plain swing lands a blue energy burst on the
    // victim's body. The flash is centered, so place it on the body centre rather
    // than the hand-height line used by weapon skills.
    const Point<int16_t> body = target.get_body_position();
    const Point<int16_t> feet = target.get_position();
    const Point<int16_t> shift(static_cast<int16_t>(body.x() - feet.x()),
                               static_cast<int16_t>(body.y() - feet.y()));

    target.show_effect(EnergyCharge::hit_animation(), shift, 0, user.flip,
                       EFFECT_KEY_HIT);
}

bool RegularAttack::is_attack() const {
    return true;
}

bool RegularAttack::is_skill() const {
    return false;
}

int32_t RegularAttack::get_id() const {
    return 0;
}

SpecialMove::ForbidReason RegularAttack::can_use(int32_t,
                                                 Weapon::Type weapon,
                                                 const Job &,
                                                 uint16_t,
                                                 uint16_t,
                                                 uint16_t bullets) const {
    switch (weapon) {
        case Weapon::BOW:
        case Weapon::CROSSBOW:
        case Weapon::CLAW:
        case Weapon::GUN: return bullets ? FBR_NONE : FBR_BULLETCOST;
        default: return FBR_NONE;
    }
}
}  // namespace ms