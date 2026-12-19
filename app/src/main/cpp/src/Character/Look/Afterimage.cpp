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
#include "Afterimage.h"

#include <imgwz/wz.hpp>

#include "../SkillId.h"
#include "../SkillLookup.h"
#include "StringHandling.h"

namespace ms {
Afterimage::Afterimage(int32_t skill_id,
                       const std::string &name,
                       const std::string &stance_name,
                       int16_t level) {
    img::node src;
    bool skill_specific = false;
    // Skills that swing the equipped weapon itself (Power Knockback, Power Strike, Slash
    // Blast) resolve the weapon's own afterimage (frames and lt/rb) and draw it like a plain
    // melee swing, even when their skill img has no afterimage subtree.
    const bool weapon_swing = SkillId::draws_weapon_afterimage(skill_id);

    if (skill_id > 0 && !weapon_swing) {
        std::string strid = skill_lookup::string_id(skill_id);
        img::node afterimages =
            img::wz::skill[skill_lookup::img_name(skill_id)]["skill"][strid]
                          ["afterimage"];
        src = afterimages[name][stance_name];

        // A skill can key its own swings by weapon family ("spear", "poleArm") while the
        // equipped weapon's info still reports "swordOL". Look for the authored variant
        // that actually carries this stance before falling back to the generic weapon
        // blur, which has no polearm P-stances at all.
        if (!src) {
            for (const img::node &variant : afterimages) {
                img::node stance = variant[stance_name];

                if (stance) {
                    src = stance;
                    break;
                }
            }
        }

        skill_specific = static_cast<bool>(src);
    }

    if (!src) {
        src = img::wz::character["Afterimage"][name + ".img"][level / 10]
                               [stance_name];
    }

    range_ = src;
    first_frame_ = 0;
    displayed_ = false;
    // A swing authored in the skill's own afterimage subtree is the skill's own visual and is
    // drawn. The generic weapon blur belongs to plain attacks only: on a skill cast its late
    // stance frame reads as a delayed slash, so only its range and timing are kept - except
    // skills that swing the weapon itself (SkillId::draws_weapon_afterimage), which draw the
    // weapon's afterimage too. Deriving that here keeps the policy with the sprite instead of
    // leaving every caller to repeat it.
    visible_ = skill_id == 0 || skill_specific || weapon_swing;

    for (const img::node &sub : src) {
        auto frame = string_conversion::or_default<uint8_t>(sub.name(), 255);

        if (frame < 255) {
            animation_ = sub;
            first_frame_ = frame;
        }
    }
}

Afterimage::Afterimage() : first_frame_(0), displayed_(true), visible_(true) {}

void Afterimage::draw(uint8_t stframe,
                      const DrawArgument &args,
                      float alpha) const {
    if (visible_ && !displayed_ && stframe >= first_frame_) {
        animation_.draw(args, alpha);
    }
}

void Afterimage::update(uint8_t stframe, uint16_t timestep) {
    if (!displayed_ && stframe >= first_frame_) {
        displayed_ = animation_.update(timestep, true);
    }
}

uint8_t Afterimage::get_first_frame() const {
    return first_frame_;
}

Rectangle<int16_t> Afterimage::get_range() const {
    return range_;
}
}  // namespace ms