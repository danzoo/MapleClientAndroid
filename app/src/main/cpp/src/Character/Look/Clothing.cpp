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
#include "Clothing.h"

#include <imgwz/wz.hpp>
#include <unordered_set>

#include "../../Data/WeaponData.h"
#include "StringHandling.h"

namespace ms {
Clothing::Clothing(int32_t id,
                   const BodyDrawInfo &drawinfo,
                   bool placeholder) : drawinfo_(&drawinfo), item_id_(id) {
    const EquipData &equipdata = EquipData::get(item_id_);

    eq_slot_ = equipdata.get_eqslot();

    if (placeholder) {
        eq_slot_ = (eq_slot_ == EquipSlot::Id::BOTTOM)
                       ? EquipSlot::Id::BOTTOM_DEFAULT
                       : EquipSlot::Id::TOP_DEFAULT;
    } else if (item_id_ == TOP_DEFAULT_ID) {
        eq_slot_ = EquipSlot::Id::TOP_DEFAULT;
    } else if (item_id_ == BOTTOM_DEFAULT_ID) {
        eq_slot_ = EquipSlot::Id::BOTTOM_DEFAULT;
    }

    if (eq_slot_ == EquipSlot::Id::WEAPON) {
        two_handed_ = WeaponData::get(item_id_).is_twohanded();
    } else {
        two_handed_ = false;
    }

    constexpr size_t NON_WEAPON_TYPES = 15;
    constexpr size_t WEAPON_OFFSET = NON_WEAPON_TYPES + 15;
    constexpr size_t WEAPON_TYPES = 20;

    constexpr Clothing::Layer layers[NON_WEAPON_TYPES] = {
        Clothing::Layer::CAP,     Clothing::Layer::FACE_ACC,
        Clothing::Layer::EYE_ACC, Clothing::Layer::EARRINGS,
        Clothing::Layer::TOP,     Clothing::Layer::MAIL,
        Clothing::Layer::PANTS,   Clothing::Layer::SHOES,
        Clothing::Layer::GLOVE,   Clothing::Layer::SHIELD,
        Clothing::Layer::CAPE,    Clothing::Layer::RING,
        Clothing::Layer::PENDANT, Clothing::Layer::BELT,
        Clothing::Layer::MEDAL
    };

    Clothing::Layer chlayer;
    size_t index = (item_id_ / 10000) - 100;

    if (placeholder) {
        chlayer = (eq_slot_ == EquipSlot::Id::BOTTOM_DEFAULT)
                      ? Clothing::Layer::PANTS_DEFAULT
                      : Clothing::Layer::TOP_DEFAULT;
    } else if (item_id_ == TOP_DEFAULT_ID) {
        chlayer = Clothing::Layer::TOP_DEFAULT;
    } else if (item_id_ == BOTTOM_DEFAULT_ID) {
        chlayer = Clothing::Layer::PANTS_DEFAULT;
    } else if (index < NON_WEAPON_TYPES) {
        chlayer = layers[index];
    } else if (index >= WEAPON_OFFSET && index < WEAPON_OFFSET + WEAPON_TYPES) {
        chlayer = Clothing::Layer::WEAPON;
    } else {
        chlayer = Clothing::Layer::CAPE;
    }

    std::string strid = "0" + std::to_string(item_id_);
    std::string category = equipdata.get_itemdata().get_category();
    img::node src = img::wz::character[category][strid + ".img"];
    img::node info = src["info"];

    vslot_ = std::string(info["vslot"]);

    switch (int32_t standno = info["stand"]) {
        case 1: stand_ = Stance::Id::STAND1; break;
        case 2: stand_ = Stance::Id::STAND2; break;
        default:
            stand_ = two_handed_ ? Stance::Id::STAND2 : Stance::Id::STAND1;
            break;
    }

    switch (int32_t walkno = info["walk"]) {
        case 1: walk_ = Stance::Id::WALK1; break;
        case 2: walk_ = Stance::Id::WALK2; break;
        default:
            walk_ = two_handed_ ? Stance::Id::WALK2 : Stance::Id::WALK1;
            break;
    }

    for (auto iter : Stance::names) {
        Stance::Id stance = iter.first;
        const std::string &stancename = iter.second;

        img::node stancenode = src[stancename];

        if (!stancenode) {
            continue;
        }

        for (const img::node &framenode : stancenode) {
            const int32_t parsed_frame =
                string_conversion::or_default<int32_t>(framenode.name(), -1);

            if (parsed_frame < 0 || parsed_frame > 255) {
                continue;
            }

            const uint8_t frame = static_cast<uint8_t>(parsed_frame);

            for (const img::node &partnode : framenode) {
                std::string part = partnode.name();

                if (!partnode
                    || partnode.data_type() != img::node::type::bitmap) {
                    continue;
                }

                Clothing::Layer z = chlayer;
                std::string zs = partnode["z"];

                if (placeholder) {
                    // Defaults always stay on their own default layer. Their art
                    // reuses regular z tags (the underwear is tagged
                    // pantsBelowShoes / backPantsBelowShoes), which the regular
                    // mapping would route to the BOTTOM slot's layers and leave
                    // the placeholder unseen (e.g. bare while on a rope).
                } else if (eq_slot_ == EquipSlot::Id::SHIELD
                    && stance == Stance::Id::ALERT) {
                    // The alert pose is the breathing stance used for a few
                    // seconds after an attack. Whatever z the WZ gives the
                    // alert frames (shieldOverHair / shield / shieldBelowBody),
                    // draw them over the face and hands instead.
                    z = Clothing::Layer::SHIELD_OVER_HAND;
                } else {
                    auto sublayer_iter = sub_layer_names_.find(zs);

                    if (sublayer_iter != sub_layer_names_.end()) {
                        z = sublayer_iter->second;
                    } else if (part == "mailArm") {
                        z = Clothing::Layer::MAILARM;
                    }
                }

                std::string parent;
                Point<int16_t> parentpos;

                for (const auto &mapnode : partnode["map"]) {
                    if (mapnode.data_type() == img::node::type::vector) {
                        parent = mapnode.name();
                        parentpos = mapnode;
                    }
                }

                Part piece { Texture(partnode), parent, parentpos };
                stances_[stance][z].emplace(frame, piece);

                if (eq_slot_ == EquipSlot::Id::WEAPON
                    && stance == Stance::Id::ALERT) {
                    // Keep the normal layering, and stage a copy above the
                    // alert shield so CharLook can draw the weapon on top of
                    // it when a shield is equipped.
                    stances_[stance][Clothing::Layer::WEAPON_OVER_SHIELD]
                        .emplace(frame, std::move(piece));
                }
            }
        }
    }

    static const std::unordered_set<int32_t> transparents = { 1002186 };

    transparent_ = transparents.count(item_id_) > 0;
}

void Clothing::draw(Stance::Id stance,
                    Layer layer,
                    uint8_t frame,
                    const DrawArgument &args) const {
    const auto &stance_parts = stances_[stance];
    bool has_frame = false;

    for (const auto &candidate : stance_parts) {
        if (candidate.second.find(frame) != candidate.second.end()) {
            has_frame = true;
            break;
        }
    }

    uint8_t draw_frame = frame;

    if (!has_frame) {
        // A missing frame borrows the nearest frame of the SAME stance, re-anchored to
        // the requested body pose. Cross-stance borrowing stays disabled.
        int32_t nearest_distance = 0x7FFFFFFF;

        for (const auto &candidate : stance_parts) {
            for (const auto &entry : candidate.second) {
                const int32_t distance = entry.first > frame
                                             ? entry.first - frame
                                             : frame - entry.first;

                if (distance < nearest_distance) {
                    nearest_distance = distance;
                    draw_frame = entry.first;
                }
            }
        }

        if (nearest_distance == 0x7FFFFFFF) {
            return;
        }
    }

    auto range = stances_[stance][layer].equal_range(draw_frame);

    for (auto iter = range.first; iter != range.second; ++iter) {
        const Part &part = iter->second;
        Point<int16_t> shift;

        switch (eq_slot_) {
            case EquipSlot::Id::FACE: shift -= part.parentpos; break;
            case EquipSlot::Id::SHOES:
            case EquipSlot::Id::GLOVES:
            case EquipSlot::Id::TOP:
            case EquipSlot::Id::TOP_DEFAULT:
            case EquipSlot::Id::BOTTOM:
            case EquipSlot::Id::BOTTOM_DEFAULT:
            case EquipSlot::Id::CAPE:
                shift = drawinfo_->get_body_position(stance, frame)
                        - part.parentpos;
                break;
            case EquipSlot::Id::HAT:
            case EquipSlot::Id::EARACC:
            case EquipSlot::Id::EYE_ACC:
                shift = drawinfo_->get_face_pos(stance, frame) - part.parentpos;
                break;
            case EquipSlot::Id::SHIELD:
            case EquipSlot::Id::WEAPON:
                if (part.parent == "handMove") {
                    shift += drawinfo_->get_hand_position(stance, frame);
                } else if (part.parent == "hand") {
                    shift += drawinfo_->get_arm_position(stance, frame);
                } else if (part.parent == "navel") {
                    shift += drawinfo_->get_body_position(stance, frame);
                }

                shift -= part.parentpos;
                break;
            default:
                break;
        }

        part.texture.draw(args + DrawArgument(shift, false, Point<int16_t>{}));
    }
}

void Clothing::collect_textures(std::vector<const Texture *> &textures) const {
    for (const auto &stance : stances_) {
        for (const auto &layer : stance.second) {
            for (const auto &frame : layer.second) {
                textures.push_back(&frame.second.texture);
            }
        }
    }
}

bool Clothing::contains_layer(Stance::Id stance, Layer layer) const {
    return !stances_[stance][layer].empty();
}

bool Clothing::is_transparent() const {
    return transparent_;
}

bool Clothing::is_twohanded() const {
    return two_handed_;
}

int32_t Clothing::get_id() const {
    return item_id_;
}

Stance::Id Clothing::get_stand() const {
    return stand_;
}

Stance::Id Clothing::get_walk() const {
    return walk_;
}

EquipSlot::Id Clothing::get_eqslot() const {
    return eq_slot_;
}

const std::string &Clothing::get_vslot() const {
    return vslot_;
}

const std::unordered_map<std::string, Clothing::Layer>
    Clothing::sub_layer_names_ = {
        // WEAPON. The v83 data tags most hand-held art with the newer
        // "OverArm"/"OverGlove" names instead of "OverHand"; without these
        // entries the part fell back to the WEAPON layer, which is drawn
        // before the arm and under the hand, hiding the weapon.
        { "weapon", Clothing::Layer::WEAPON },
        { "weaponOverHand", Clothing::Layer::WEAPON_OVER_HAND },
        { "weaponOverArm", Clothing::Layer::WEAPON_OVER_ARM },
        { "weaponOveArm", Clothing::Layer::WEAPON_OVER_ARM },
        { "weaponOverGlove", Clothing::Layer::WEAPON_OVER_GLOVE },
        { "weaponWrist", Clothing::Layer::WEAPON_WRIST_OVER_GLOVE },
        { "weaponWristOverGlove", Clothing::Layer::WEAPON_WRIST_OVER_GLOVE },
        { "weaponOverBody", Clothing::Layer::WEAPON_OVER_BODY },
        { "weaponBelowArm", Clothing::Layer::WEAPON_BELOW_ARM },
        { "weaponBelowHand", Clothing::Layer::WEAPON_BELOW_ARM },
        { "weaponBelowBody", Clothing::Layer::WEAPON_BELOW_BODY },
        { "weaponOverArmBelowHead", Clothing::Layer::WEAPON_OVER_ARM_BELOW_HEAD },
        { "backWeapon", Clothing::Layer::BACK_WEAPON },
        { "backWeaponOverGlove", Clothing::Layer::BACK_WEAPON_OVER_GLOVE },
        { "backWeaponOverHead", Clothing::Layer::BACK_WEAPON_OVER_HEAD },
        { "backWeaponOverShield", Clothing::Layer::BACK_WEAPON_OVER_SHIELD },
        // SHIELD
        { "shield", Clothing::Layer::SHIELD },
        { "shieldOverHair", Clothing::Layer::SHIELD_OVER_HAIR },
        { "shieldBelowBody", Clothing::Layer::SHIELD_BELOW_BODY },
        { "shieldBelowArm", Clothing::Layer::SHIELD_BELOW_ARM },
        { "backShield", Clothing::Layer::BACK_SHIELD },
        { "backShieldBelowBody", Clothing::Layer::BACK_SHIELD_BELOW_BODY },
        // GLOVE
        { "glove", Clothing::Layer::GLOVE },
        { "gloveBelowWeapon", Clothing::Layer::GLOVE_BELOW_WEAPON },
        { "gloveBelowHead", Clothing::Layer::GLOVE_BELOW_HEAD },
        { "gloveBelowHeadOverArm", Clothing::Layer::GLOVE_BELOW_HEAD },
        { "gloveBelowMailArm", Clothing::Layer::GLOVE_BELOW_MAIL_ARM },
        { "gloveWrist", Clothing::Layer::WRIST },
        { "gloveWristBelowWeapon", Clothing::Layer::GLOVE_WRIST_BELOW_WEAPON },
        { "gloveWristBelowHead", Clothing::Layer::GLOVE_WRIST_BELOW_HEAD },
        { "gloveWristBelowMailArm", Clothing::Layer::GLOVE_WRIST_BELOW_MAIL_ARM },
        { "gloveOverHair", Clothing::Layer::GLOVE_OVER_HAIR },
        { "gloveOverHairBelowWeapon", Clothing::Layer::GLOVE_OVER_HAIR },
        { "gloveOverBody", Clothing::Layer::GLOVE_OVER_BODY },
        { "gloveWristOverHair", Clothing::Layer::WRIST_OVER_HAIR },
        { "gloveWristOverBody", Clothing::Layer::WRIST_OVER_BODY },
        { "gloveBelowBody", Clothing::Layer::GLOVE_BELOW_BODY },
        { "gloveWristBelowBody", Clothing::Layer::GLOVE_WRIST_BELOW_BODY },
        { "backGlove", Clothing::Layer::BACK_GLOVE },
        { "backGloveWrist", Clothing::Layer::BACK_GLOVE },
        // CAP
        { "cap", Clothing::Layer::CAP },
        { "capOverHair", Clothing::Layer::CAP_OVER_HAIR },
        { "capAccessory", Clothing::Layer::CAP_ACCESSORY },
        { "capBelowBody", Clothing::Layer::CAP_BELOW_BODY },
        { "capAccessoryBelowBody", Clothing::Layer::CAP_BELOW_BODY },
        { "capBelowAccessory", Clothing::Layer::CAP_BELOW_ACC },
        { "capAccessoryBelowAccFace", Clothing::Layer::CAP_ACC_BELOW_FACE_ACC },
        { "backCap", Clothing::Layer::BACK_CAP },
        { "backCapOverHair", Clothing::Layer::BACK_CAP_OVER_HAIR },
        { "backCapAccessory", Clothing::Layer::BACK_CAP_ACCESSORY },
        { "backHair", Clothing::Layer::CAP_BACK_HAIR },
        { "backHairBelowCap", Clothing::Layer::CAP_BACK_HAIR_BELOW_CAP },
        { "backHairOverCape", Clothing::Layer::CAP_BACK_HAIR_OVER_CAPE },
        { "capeOverHead", Clothing::Layer::CAPE_OVER_HEAD },
        // CAPE
        { "cape", Clothing::Layer::CAPE },
        { "backCape", Clothing::Layer::BACK_CAPE },
        { "backWing", Clothing::Layer::BACK_WING },
        { "capeBelowBody", Clothing::Layer::CAPE_BELOW_BODY },
        // COAT / LONGCOAT
        { "armBelowHeadOverMailChest",
          Clothing::Layer::MAIL_ARM_BELOW_HEAD_OVER_MAIL_CHEST },
        { "armOverHairBelowWeapon",
          Clothing::Layer::MAIL_ARM_OVER_HAIR_BELOW_WEAPON },
        { "mailArm", Clothing::Layer::MAILARM },
        { "armOverHair", Clothing::Layer::MAIL_ARM_OVER_HAIR },
        { "mailArmOverHair", Clothing::Layer::MAIL_ARM_OVER_HAIR },
        { "mailArmOverHairBelowWeapon",
          Clothing::Layer::MAIL_ARM_OVER_HAIR_BELOW_WEAPON },
        { "mailArmBelowHead", Clothing::Layer::MAIL_ARM_BELOW_HEAD },
        { "mailArmBelowHeadOverMailChest",
          Clothing::Layer::MAIL_ARM_BELOW_HEAD_OVER_MAIL_CHEST },
        { "mailChestBelowPants", Clothing::Layer::MAIL_CHEST_BELOW_PANTS },
        { "mailChestBelowBody", Clothing::Layer::MAIL_CHEST_BELOW_BODY },
        { "mailChestOverPants", Clothing::Layer::MAIL_CHEST_OVER_PANTS },
        { "mailChestOverHighest", Clothing::Layer::MAIL_CHEST_OVER_HIGHEST },
        { "mailChestTop", Clothing::Layer::MAIL_CHEST_TOP },
        { "backMailChest", Clothing::Layer::BACK_MAIL },
        { "backMailChestOverPants", Clothing::Layer::BACK_MAIL },
        { "backMailChestBelowPants", Clothing::Layer::BACK_MAIL },
        { "backMailChestAccessory", Clothing::Layer::BACK_MAIL },
        { "backMailChestOverHead", Clothing::Layer::BACK_MAIL },
        // PANTS
        { "pants", Clothing::Layer::PANTS },
        { "pantsBelowShoes", Clothing::Layer::PANTS_BELOW_SHOES },
        { "pantsOverShoesBelowMailChest",
          Clothing::Layer::PANTS_OVER_SHOES_BELOW_MAIL_CHEST },
        { "pantsOverMailChest", Clothing::Layer::PANTS_OVER_MAIL_CHEST },
        { "backPants", Clothing::Layer::BACK_PANTS },
        { "backPantsBelowShoes", Clothing::Layer::BACK_PANTS },
        { "backPantsOverShoesBelowMailChest", Clothing::Layer::BACK_PANTS },
        { "backPantsOverMailChest", Clothing::Layer::BACK_PANTS_OVER_MAIL },
        // SHOES
        { "shoes", Clothing::Layer::SHOES },
        { "shoesOverPants", Clothing::Layer::SHOES_OVER_PANTS },
        { "shoesTop", Clothing::Layer::SHOES_TOP },
        { "backShoes", Clothing::Layer::BACK_SHOES },
        { "backShoesBelowPants", Clothing::Layer::BACK_SHOES },
        // ACCESSORY
        { "accessoryFace", Clothing::Layer::FACE_ACC },
        { "accessoryFaceBelowFace", Clothing::Layer::FACE_ACC_BELOW_FACE },
        { "accessoryFaceOverFaceBelowCap",
          Clothing::Layer::FACE_ACC_OVER_FACE_BELOW_CAP },
        { "accessoryFaceOverCap", Clothing::Layer::FACE_ACC_OVER_CAP },
        { "accessoryEye", Clothing::Layer::EYE_ACC },
        { "accessoryEyeOverCap", Clothing::Layer::EYE_ACC_OVER_CAP },
        { "accessoryEar", Clothing::Layer::EARRINGS },
        { "backAccessoryEar", Clothing::Layer::BACK_EARRINGS },
    };
}  // namespace ms