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
#include "Messages.h"

#include "NativeChat.h"
#include "UIStrings.h"

namespace ms {
const EnumMap<Messages::Type, const char *> Messages::messages = {
    "",
    UIStrings::SkillMessage::WEAPONTYPE,
    UIStrings::SkillMessage::HP_COST,
    UIStrings::SkillMessage::MP_COST,
    UIStrings::SkillMessage::NO_ARROWS,
    UIStrings::SkillMessage::NO_BULLETS,
    UIStrings::SkillMessage::NO_STARS,
    UIStrings::SkillMessage::COOLDOWN,
    UIStrings::SkillMessage::NO_ITEM,
    UIStrings::SkillMessage::SCROLL_SUCCESS,
    UIStrings::SkillMessage::SCROLL_NO_CHANGE,
    UIStrings::SkillMessage::SCROLL_DESTROYED
};

InChatMessage::InChatMessage(Messages::Type t) {
    type = t;
}

void InChatMessage::drop() const {
    if (type == Messages::Type::NONE) {
        return;
    }

    NativeChat::display_message(type, NativeChat::RED);
}

ForbidSkillMessage::ForbidSkillMessage(SpecialMove::ForbidReason reason,
                                       Weapon::Type weapon) :
    InChatMessage(message_by_reason(reason, weapon)) {}

Messages::Type ForbidSkillMessage::message_by_reason(
    SpecialMove::ForbidReason reason,
    Weapon::Type weapon) {
    switch (reason) {
        case SpecialMove::FBR_WEAPONTYPE: return Messages::SKILL_WEAPONTYPE;
        case SpecialMove::FBR_HPCOST: return Messages::SKILL_HPCOST;
        case SpecialMove::FBR_MPCOST: return Messages::SKILL_MPCOST;
        case SpecialMove::FBR_COOLDOWN: return Messages::SKILL_COOLDOWN;
        case SpecialMove::FBR_BULLETCOST: return message_by_weapon(weapon);
        default: return Messages::NONE;
    }
}

Messages::Type ForbidSkillMessage::message_by_weapon(Weapon::Type weapon) {
    switch (weapon) {
        case Weapon::BOW:
        case Weapon::CROSSBOW: return Messages::SKILL_NOARROWS;
        case Weapon::CLAW: return Messages::SKILL_NOSTARS;
        default: return Messages::SKILL_NOBULLETS;
    }
}
}  // namespace ms