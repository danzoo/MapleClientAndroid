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

#include <vector>

#include "../../Graphics/Texture.h"
#include "BodyDrawInfo.h"
#include "EquipSlot.h"

namespace ms {
class Clothing {
public:
    // Defaults when no clothes are equipped
    static constexpr int32_t TOP_DEFAULT_ID = 1042399;
    static constexpr int32_t BOTTOM_DEFAULT_ID = 1060026;
    enum Layer {
        CAPE,
        SHOES,
        PANTS,
        TOP,
        MAIL,
        MAILARM,
        EARRINGS,
        FACE_ACC,
        EYE_ACC,
        PENDANT,
        BELT,
        MEDAL,
        RING,
        CAP,
        CAP_BELOW_BODY,
        CAP_OVER_HAIR,
        CAP_BELOW_ACC,
        CAP_ACC_BELOW_FACE_ACC,
        CAP_BACK_HAIR,
        CAP_BACK_HAIR_OVER_CAPE,
        CAPE_OVER_HEAD,
        GLOVE,
        WRIST,
        GLOVE_OVER_HAIR,
        WRIST_OVER_HAIR,
        GLOVE_OVER_BODY,
        WRIST_OVER_BODY,
        SHIELD,
        BACK_SHIELD,
        SHIELD_BELOW_BODY,
        SHIELD_BELOW_ARM,
        BACK_SHIELD_BELOW_BODY,
        SHIELD_OVER_HAIR,
        SHIELD_OVER_HAND,
        WEAPON_OVER_SHIELD,
        WEAPON,
        BACK_WEAPON,
        WEAPON_BELOW_ARM,
        WEAPON_BELOW_BODY,
        WEAPON_OVER_HAND,
        WEAPON_OVER_BODY,
        WEAPON_OVER_GLOVE,
        PANTS_DEFAULT,
        TOP_DEFAULT,
        NUM_LAYERS
    };

    // Construct a new equip.
    Clothing(int32_t itemid, const BodyDrawInfo &drawinfo);

    // Draw the equip.
    void draw(Stance::Id stance,
              Layer layer,
              uint8_t frame,
              const DrawArgument &args) const;

    void collect_textures(std::vector<const Texture *> &textures) const;

    // Check if a part of the equip lies on the specified layer while in the
    // specified stance.
    bool contains_layer(Stance::Id stance, Layer layer) const;

    // Return whether the equip is invisible
    bool is_transparent() const;

    // Return whether this equip uses twohanded stances.
    bool is_twohanded() const;

    // Return the item id.
    int32_t get_id() const;

    // Return the equip slot for this cloth.
    EquipSlot::Id get_eqslot() const;

    // Return the standing stance to use while equipped.
    Stance::Id get_stand() const;

    // Return the walking stance to use while equipped.
    Stance::Id get_walk() const;

    // Return the vslot, used to distinguish some layering types.
    const std::string &get_vslot() const;

private:
    bool has_stance(Stance::Id stance) const;
    bool has_frame(Stance::Id stance, uint8_t frame) const;
    uint8_t nearest_frame(Stance::Id stance, uint8_t frame) const;

    EnumMap<Stance::Id,
            EnumMap<Layer,
                    std::unordered_multimap<uint8_t, Texture>,
                    Layer::NUM_LAYERS>>
        stances_;
    int32_t item_id_;
    EquipSlot::Id eq_slot_;
    Stance::Id walk_;
    Stance::Id stand_;
    std::string vslot_;
    bool two_handed_;
    bool transparent_;

    static const std::unordered_map<std::string, Layer> sub_layer_names_;
};
}  // namespace ms