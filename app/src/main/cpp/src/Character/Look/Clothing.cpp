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

namespace ms {
namespace {
const std::vector<Stance::Id> &fallback_stances(Stance::Id stance) {
    static const std::vector<Stance::Id> none;
    static const std::vector<Stance::Id> swing_tf {
        Stance::Id::STABTF, Stance::Id::SWINGT1, Stance::Id::SWINGOF
    };
    static const std::vector<Stance::Id> swing_t {
        Stance::Id::SWINGT1, Stance::Id::SWINGT2, Stance::Id::SWINGT3,
        Stance::Id::SWINGOF
    };
    static const std::vector<Stance::Id> swing_o {
        Stance::Id::SWINGO1, Stance::Id::SWINGO2, Stance::Id::SWINGO3,
        Stance::Id::SWINGOF
    };
    static const std::vector<Stance::Id> swing_p {
        Stance::Id::SWINGP1, Stance::Id::SWINGP2, Stance::Id::SWINGPF
    };
    static const std::vector<Stance::Id> stab_o {
        Stance::Id::STABO1, Stance::Id::STABO2, Stance::Id::STABOF
    };
    static const std::vector<Stance::Id> stab_t {
        Stance::Id::STABT1, Stance::Id::STABT2, Stance::Id::STABTF
    };

    switch (stance) {
        case Stance::Id::SWINGTF: return swing_tf;
        case Stance::Id::SWINGT1:
        case Stance::Id::SWINGT2:
        case Stance::Id::SWINGT3: return swing_t;
        case Stance::Id::SWINGO1:
        case Stance::Id::SWINGO2:
        case Stance::Id::SWINGO3:
        case Stance::Id::SWINGOF: return swing_o;
        case Stance::Id::SWINGP1:
        case Stance::Id::SWINGP2:
        case Stance::Id::SWINGPF: return swing_p;
        case Stance::Id::STABO1:
        case Stance::Id::STABO2:
        case Stance::Id::STABOF: return stab_o;
        case Stance::Id::STABT1:
        case Stance::Id::STABT2:
        case Stance::Id::STABTF: return stab_t;
        default: return none;
    }
}
}  // namespace

Clothing::Clothing(int32_t id, const BodyDrawInfo &drawinfo) : item_id_(id) {
    const EquipData &equipdata = EquipData::get(item_id_);

    eq_slot_ = equipdata.get_eqslot();

    if (item_id_ == TOP_DEFAULT_ID)
        eq_slot_ = EquipSlot::Id::TOP_DEFAULT;
    else if (item_id_ == BOTTOM_DEFAULT_ID)
        eq_slot_ = EquipSlot::Id::BOTTOM_DEFAULT;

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

    if (item_id_ == TOP_DEFAULT_ID) {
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

        for (int frame = 0; img::node framenode = stancenode[frame]; ++frame) {
            for (const img::node &partnode : framenode) {
                std::string part = partnode.name();

                if (!partnode
                    || partnode.data_type() != img::node::type::bitmap) {
                    continue;
                }

                Clothing::Layer z = chlayer;
                std::string zs = partnode["z"];

                if (part == "mailArm") {
                    z = Clothing::Layer::MAILARM;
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

                img::node mapnode = partnode["map"];
                Point<int16_t> shift;

                switch (eq_slot_) {
                    case EquipSlot::Id::FACE: shift -= parentpos; break;
                    case EquipSlot::Id::SHOES:
                    case EquipSlot::Id::GLOVES:
                    case EquipSlot::Id::TOP:
                    case EquipSlot::Id::TOP_DEFAULT:
                    case EquipSlot::Id::BOTTOM:
                    case EquipSlot::Id::BOTTOM_DEFAULT:
                    case EquipSlot::Id::CAPE:
                        shift = drawinfo.get_body_position(stance, frame)
                                - parentpos;
                        break;
                    case EquipSlot::Id::HAT:
                    case EquipSlot::Id::EARACC:
                    case EquipSlot::Id::EYE_ACC:
                        shift =
                            drawinfo.get_face_pos(stance, frame) - parentpos;
                        break;
                    case EquipSlot::Id::SHIELD:
                    case EquipSlot::Id::WEAPON:
                        if (parent == "handMove") {
                            shift += drawinfo.get_hand_position(stance, frame);
                        } else if (parent == "hand") {
                            shift += drawinfo.get_arm_position(stance, frame);
                        } else if (parent == "navel") {
                            shift += drawinfo.get_body_position(stance, frame);
                        }

                        shift -= parentpos;
                        break;
                    default:
                        break;
                }

                stances_[stance][z]
                    .emplace(frame, partnode)
                    ->second.shift(shift);

                if (eq_slot_ == EquipSlot::Id::WEAPON
                    && stance == Stance::Id::ALERT) {
                    // Keep the normal layering, and stage a copy above the
                    // alert shield so CharLook can draw the weapon on top of
                    // it when a shield is equipped.
                    stances_[stance][Clothing::Layer::WEAPON_OVER_SHIELD]
                        .emplace(frame, partnode)
                        ->second.shift(shift);
                }
            }
        }
    }

    static const std::unordered_set<int32_t> transparents = { 1002186 };

    transparent_ = transparents.count(item_id_) > 0;
}

bool Clothing::has_stance(Stance::Id stance) const {
    for (const auto &layer : stances_[stance]) {
        if (!layer.second.empty()) {
            return true;
        }
    }
    return false;
}

bool Clothing::has_frame(Stance::Id stance, uint8_t frame) const {
    for (const auto &layer : stances_[stance]) {
        if (layer.second.find(frame) != layer.second.end()) {
            return true;
        }
    }
    return false;
}

uint8_t Clothing::nearest_frame(Stance::Id stance, uint8_t frame) const {
    int32_t nearest = -1;
    int32_t nearest_distance = 0x7FFFFFFF;

    for (const auto &layer : stances_[stance]) {
        for (const auto &entry : layer.second) {
            const int32_t distance = entry.first > frame ? entry.first - frame
                                                         : frame - entry.first;

            if (distance < nearest_distance
                || (distance == nearest_distance
                    && (nearest < 0 || entry.first < nearest))) {
                nearest = entry.first;
                nearest_distance = distance;
            }
        }
    }

    return static_cast<uint8_t>(nearest < 0 ? frame : nearest);
}

void Clothing::draw(Stance::Id stance,
                    Layer layer,
                    uint8_t frame,
                    const DrawArgument &args) const {
    Stance::Id resolved = stance;

    if (!has_stance(resolved)
        && (eq_slot_ == EquipSlot::Id::WEAPON || eq_slot_ == EquipSlot::Id::GLOVES)) {
        // Body actions can borrow a stance this older item never authored (e.g.
        // 光速拳's `fist` uses swingOF 1/2 and swingTF 1, which legacy knuckles and gloves
        // lack). Use a related swing stance so the hand-held piece does not blink off.
        for (Stance::Id fallback : fallback_stances(stance)) {
            if (has_stance(fallback)) {
                resolved = fallback;
                break;
            }
        }
    }

    const auto &frames = stances_[resolved][layer];

    if (frames.empty()) {
        return;
    }

    // A stance that authors this frame is drawn exactly as authored: fill nothing from
    // another frame or stance, or its pre-shifted sprites land at a different pose's
    // hand position (the knuckle trailing behind 回马's swing frames).
    const uint8_t source_frame =
        resolved == stance && has_frame(resolved, frame)
            ? frame
            : nearest_frame(resolved, frame);

    auto range = frames.equal_range(source_frame);

    for (auto iter = range.first; iter != range.second; ++iter) {
        iter->second.draw(args);
    }
}

void Clothing::collect_textures(std::vector<const Texture *> &textures) const {
    for (const auto &stance : stances_) {
        for (const auto &layer : stance.second) {
            for (const auto &frame : layer.second) {
                textures.push_back(&frame.second);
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
        // WEAPON
        { "weaponOverHand", Clothing::Layer::WEAPON_OVER_HAND },
        { "weaponOverGlove", Clothing::Layer::WEAPON_OVER_GLOVE },
        { "weaponOverBody", Clothing::Layer::WEAPON_OVER_BODY },
        { "weaponBelowArm", Clothing::Layer::WEAPON_BELOW_ARM },
        { "weaponBelowBody", Clothing::Layer::WEAPON_BELOW_BODY },
        { "backWeaponOverShield", Clothing::Layer::BACK_WEAPON },
        // SHIELD
        { "shieldOverHair", Clothing::Layer::SHIELD_OVER_HAIR },
        { "shieldBelowBody", Clothing::Layer::SHIELD_BELOW_BODY },
        { "shieldBelowArm", Clothing::Layer::SHIELD_BELOW_ARM },
        { "backShield", Clothing::Layer::BACK_SHIELD },
        { "backShieldBelowBody", Clothing::Layer::BACK_SHIELD_BELOW_BODY },
        // GLOVE
        { "gloveWrist", Clothing::Layer::WRIST },
        { "gloveOverHair", Clothing::Layer::GLOVE_OVER_HAIR },
        { "gloveOverBody", Clothing::Layer::GLOVE_OVER_BODY },
        { "gloveWristOverHair", Clothing::Layer::WRIST_OVER_HAIR },
        { "gloveWristOverBody", Clothing::Layer::WRIST_OVER_BODY },
        // CAP
        { "capOverHair", Clothing::Layer::CAP_OVER_HAIR },
        { "capBelowBody", Clothing::Layer::CAP_BELOW_BODY },
        // Without these entries the parts fell back to the plain CAP layer, which is drawn
        // after the face - a cap's rear cloth (capAccessoryBelowBody, e.g. 1002029) then
        // covered the whole face instead of hanging behind the body.
        { "capAccessoryBelowBody", Clothing::Layer::CAP_BELOW_BODY },
        { "capBelowAccessory", Clothing::Layer::CAP_BELOW_ACC },
        { "capAccessoryBelowAccFace", Clothing::Layer::CAP_ACC_BELOW_FACE_ACC },
        { "backHair", Clothing::Layer::CAP_BACK_HAIR },
        { "backHairOverCape", Clothing::Layer::CAP_BACK_HAIR_OVER_CAPE },
        { "capeOverHead", Clothing::Layer::CAPE_OVER_HEAD },
    };
}  // namespace ms