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
    static constexpr int32_t FEMALE_TOP_DEFAULT_ID = 1041046;  // 粉红无袖衫
    static constexpr int32_t BOTTOM_DEFAULT_ID = 1060026;
    static constexpr int32_t FEMALE_BOTTOM_DEFAULT_ID = 1061039;  // 粉红棉内裤
    enum Layer {
        CAPE,
        BACK_CAPE,
        BACK_WING,
        CAPE_BELOW_BODY,
        SHOES,
        SHOES_TOP,
        PANTS,
        TOP,
        MAIL,
        MAILARM,
        EARRINGS,
        BACK_EARRINGS,
        FACE_ACC,
        FACE_ACC_BELOW_FACE,
        FACE_ACC_OVER_CAP,
        FACE_ACC_OVER_FACE_BELOW_CAP,
        EYE_ACC,
        EYE_ACC_OVER_CAP,
        PENDANT,
        BELT,
        MEDAL,
        RING,
        CAP,
        CAP_ACCESSORY,
        CAP_BELOW_BODY,
        CAP_OVER_HAIR,
        CAP_BELOW_ACC,
        CAP_ACC_BELOW_FACE_ACC,
        CAP_BACK_HAIR,
        CAP_BACK_HAIR_BELOW_CAP,
        CAP_BACK_HAIR_OVER_CAPE,
        CAPE_OVER_HEAD,
        BACK_CAP,
        BACK_CAP_OVER_HAIR,
        BACK_CAP_ACCESSORY,
        GLOVE,
        WRIST,
        GLOVE_OVER_HAIR,
        WRIST_OVER_HAIR,
        GLOVE_OVER_BODY,
        WRIST_OVER_BODY,
        GLOVE_BELOW_HEAD,
        GLOVE_WRIST_BELOW_HEAD,
        GLOVE_BELOW_MAIL_ARM,
        GLOVE_WRIST_BELOW_MAIL_ARM,
        GLOVE_BELOW_WEAPON,
        GLOVE_WRIST_BELOW_WEAPON,
        GLOVE_BELOW_BODY,
        GLOVE_WRIST_BELOW_BODY,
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
        BACK_WEAPON_OVER_GLOVE,
        BACK_WEAPON_OVER_HEAD,
        BACK_WEAPON_OVER_SHIELD,
        WEAPON_BELOW_ARM,
        WEAPON_BELOW_BODY,
        WEAPON_OVER_HAND,
        WEAPON_OVER_ARM,
        WEAPON_OVER_BODY,
        WEAPON_OVER_GLOVE,
        WEAPON_WRIST_OVER_GLOVE,
        WEAPON_OVER_ARM_BELOW_HEAD,
        PANTS_DEFAULT,
        TOP_DEFAULT,
        PANTS_BELOW_SHOES,
        SHOES_OVER_PANTS,
        PANTS_OVER_SHOES_BELOW_MAIL_CHEST,
        PANTS_OVER_MAIL_CHEST,
        MAIL_CHEST_BELOW_PANTS,
        MAIL_CHEST_BELOW_BODY,
        MAIL_CHEST_OVER_PANTS,
        MAIL_CHEST_OVER_HIGHEST,
        MAIL_CHEST_TOP,
        MAIL_ARM_BELOW_HEAD,
        MAIL_ARM_BELOW_HEAD_OVER_MAIL_CHEST,
        MAIL_ARM_OVER_HAIR,
        MAIL_ARM_OVER_HAIR_BELOW_WEAPON,
        BACK_MAIL,
        BACK_PANTS,
        BACK_PANTS_OVER_MAIL,
        BACK_SHOES,
        BACK_GLOVE,
        NUM_LAYERS
    };

    // Construct a new equip. placeholder seeds the naked-body defaults; they are
    // drawn on TOP_DEFAULT / BOTTOM_DEFAULT no matter what z their art carries,
    // and never collide with a real equip of the same item id.
    Clothing(int32_t itemid,
             const BodyDrawInfo &drawinfo,
             bool placeholder = false);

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
    // One canvas of an equip, kept with the map anchor it hangs from so its shift can be
    // computed for the body pose on screen (including a same-stance frame fallback).
    struct Part {
        Texture texture;
        std::string parent;
        Point<int16_t> parentpos;
    };

    EnumMap<Stance::Id,
            EnumMap<Layer,
                    std::unordered_multimap<uint8_t, Part>,
                    Layer::NUM_LAYERS>>
        stances_;
    const BodyDrawInfo *drawinfo_;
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