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
#include "Body.h"

#include <algorithm>
#include <array>
#include <imgwz/wz.hpp>
#include <string>
#include <utility>

#include "../../IO/UIStrings.h"
#include "StringHandling.h"

namespace ms {
namespace {
constexpr const char *EAR_NODE_NAMES[] = {"humanEar", "ear", "lefEar", "highlefEar"};
constexpr size_t EAR_NODE_COUNT =
    sizeof(EAR_NODE_NAMES) / sizeof(EAR_NODE_NAMES[0]);
}  // namespace

bool Body::has_ear_options(int32_t skin) {
    std::string strid = string_format::extend_id(skin, 2);
    img::node headnode = img::wz::character["000120" + strid + ".img"];

    return static_cast<bool>(headnode["front"]["humanEar"]);
}

Body::Body(int32_t skin, const BodyDrawInfo &drawinfo, uint8_t ear) {
    std::string strid = string_format::extend_id(skin, 2);
    img::node bodynode = img::wz::character["000020" + strid + ".img"];
    img::node headnode = img::wz::character["000120" + strid + ".img"];
    const bool split_ears = static_cast<bool>(headnode["front"]["humanEar"]);
    const size_t ear_index = split_ears && ear < EAR_NODE_COUNT ? ear : 0;
    const char *ear_name = EAR_NODE_NAMES[ear_index];

    for (const auto &[stance, stance_name] : Stance::names) {
        img::node stancenode = bodynode[stance_name];

        if (!stancenode) {
            continue;
        }

        for (int frame = 0; img::node framenode = stancenode[frame]; ++frame) {
            if (img::node facenode = framenode["face"]) {
                face_visible_[stance][frame] =
                    static_cast<int32_t>(facenode) != 0;
            }

            for (const auto &partnode : framenode) {
                std::string part = partnode.name();

                if (part != "delay" && part != "face") {
                    std::string z = partnode["z"];
                    Body::Layer layer = layer_by_name(z);

                    if (layer == Body::Layer::NONE) {
                        continue;
                    }

                    Point<int16_t> shift;

                    switch (layer) {
                        case Body::Layer::HAND_BELOW_WEAPON:
                            shift = drawinfo.get_hand_position(stance, frame);
                            shift -= partnode["map"]["handMove"];
                            break;
                        default:
                            shift = drawinfo.get_body_position(stance, frame);
                            if (Stance::Id::DEAD == stance) {
                                shift -= Point<int16_t>(5, 4);
                            }

                            shift -= partnode["map"]["navel"];
                            break;
                    }

                    stances_[stance][layer]
                        .emplace(frame, partnode)
                        .first->second.shift(shift);
                }
            }

            if (img::node headsfnode = headnode[stance_name][frame]["head"]) {
                Point<int16_t> shift =
                    drawinfo.get_head_position(stance, frame);

                Body::Layer layer =
                    std::string(headsfnode["z"]) == "backHead"
                        ? Body::Layer::BACK_HEAD
                        : Body::Layer::HEAD;

                stances_[stance][layer]
                    .emplace(frame, headsfnode)
                    .first->second.shift(shift);
            }

            // v229 head skins split ears out of the head canvas. The ear canvas's own
            // z tag picks the slot: humanEar is tagged hairShade (above the face), while
            // the elf variants are tagged accessoryOverHair and stay above the hair.
            if (img::node earsfnode = headnode[stance_name][frame][ear_name]) {
                Point<int16_t> shift =
                    drawinfo.get_head_position(stance, frame);

                Body::Layer ear_layer =
                    std::string(earsfnode["z"]) == "accessoryOverHair"
                        ? Body::Layer::EARS_OVER_HAIR
                        : Body::Layer::EARS;

                stances_[stance][ear_layer]
                    .emplace(frame, earsfnode)
                    .first->second.shift(shift);
            }
        }
    }

    // 死态幽灵的身体图挂在 Body 的 ghoststand / ghostwalk 下：第 1 组帧（0,1,2…）是人形幽灵身体，
    // 每帧的 body 画布自带 origin 与 map/neck；外层子节点 delay 才是帧间隔。第 2 组是另一套
    // 载具形幽灵，不取。
    constexpr std::pair<GhostStance, const char *> GHOST_SOURCES[] = {
        { GhostStance::STAND, "ghoststand" },
        { GhostStance::WALK, "ghostwalk" },
    };

    for (const auto &[stance, name] : GHOST_SOURCES) {
        img::node groupnode = bodynode[name]["1"];
        auto &frames = ghost_frames_[static_cast<size_t>(stance)];

        for (int frame = 0; img::node framenode = groupnode[frame]; ++frame) {
            img::node bodycanvas = framenode["body"];

            if (!bodycanvas) {
                continue;
            }

            GhostFrame ghost;
            ghost.texture = Texture(bodycanvas);
            ghost.neck = bodycanvas["map"]["neck"];

            const int64_t subdelay = framenode["delay"].get_integer(0);
            const int64_t canvasdelay = bodycanvas["delay"].get_integer(0);
            const int64_t delay = subdelay > 0 ? subdelay : canvasdelay;
            ghost.delay = static_cast<uint16_t>(delay > 0 ? delay : 100);
            frames.push_back(std::move(ghost));
        }
    }

    constexpr size_t skintype_count = sizeof(UIStrings::Skin::SKIN_COLORS)
                                      / sizeof(UIStrings::Skin::SKIN_COLORS[0]);

    size_t index = skin;
    name_ = (index < skintype_count)
                ? UIStrings::text(UIStrings::Skin::SKIN_COLORS[index])
                : "";
}

const Texture *Body::get_texture(Stance::Id stance, Layer layer, uint8_t frame) const {
    const auto &textures = stances_[stance][layer];
    const auto frameit = textures.find(frame);
    return frameit == textures.end() ? nullptr : &frameit->second;
}

void Body::draw(Stance::Id stance,
                Layer layer,
                uint8_t frame,
                const DrawArgument &args) const {
    if (const auto *texture = get_texture(stance, layer, frame)) {
        texture->draw(args);
    }
}

void Body::collect_textures(std::vector<const Texture *> &textures) const {
    for (const auto &stance : stances_) {
        for (const auto &layer : stance) {
            for (const auto &frame : layer) {
                textures.push_back(&frame.second);
            }
        }
    }

    for (const auto &frames : ghost_frames_) {
        for (const auto &frame : frames) {
            textures.push_back(&frame.texture);
        }
    }
}

const std::vector<Body::GhostFrame> &Body::ghost_frames(GhostStance stance) const {
    static const std::vector<GhostFrame> empty;
    const size_t index = static_cast<size_t>(stance);

    return index < ghost_frames_.size() ? ghost_frames_[index] : empty;
}

bool Body::is_face_visible(Stance::Id stance, uint8_t frame) const {
    auto iter = face_visible_[stance].find(frame);
    return iter == face_visible_[stance].end() || iter->second;
}

int32_t Body::get_height(Stance::Id stance, uint8_t frame) const {
    bool found = false;
    int32_t top = 0;
    int32_t bottom = 0;
    const auto include = [&](const Texture *texture) {
        if (!texture || !texture->is_valid() || texture->height() <= 0) {
            return;
        }
        // Body construction already puts the navel/neck alignment into the texture origin.
        const int32_t layer_top = -static_cast<int32_t>(texture->get_origin().y());
        const int32_t layer_bottom = layer_top + texture->height();
        top = found ? std::min(top, layer_top) : layer_top;
        bottom = found ? std::max(bottom, layer_bottom) : layer_bottom;
        found = true;
    };
    include(get_texture(stance, Layer::BACK_BODY, frame));
    include(get_texture(stance, Layer::BODY, frame));
    include(get_texture(stance, Layer::BACK_HEAD, frame));
    include(get_texture(stance, Layer::HEAD, frame));
    if (stance == Stance::Id::DEAD) {
        include(get_texture(Stance::Id::STAND1, Layer::HEAD, 1));
    }
    return found ? bottom - top : 0;
}

int32_t Body::get_center_x(Stance::Id stance, uint8_t frame) const {
    bool found = false;
    int32_t left = 0;
    int32_t right = 0;
    const auto include = [&](const Texture *texture) {
        if (!texture || !texture->is_valid() || texture->width() <= 0) {
            return;
        }
        // Same origin convention as get_height: construction puts the navel/neck alignment
        // into the texture origin, so -origin.x() is the canvas left relative to the anchor.
        const int32_t layer_left = -static_cast<int32_t>(texture->get_origin().x());
        const int32_t layer_right = layer_left + texture->width();
        left = found ? std::min(left, layer_left) : layer_left;
        right = found ? std::max(right, layer_right) : layer_right;
        found = true;
    };
    include(get_texture(stance, Layer::BACK_BODY, frame));
    include(get_texture(stance, Layer::BODY, frame));
    include(get_texture(stance, Layer::BACK_HEAD, frame));
    include(get_texture(stance, Layer::HEAD, frame));
    if (stance == Stance::Id::DEAD) {
        include(get_texture(Stance::Id::STAND1, Layer::HEAD, 1));
    }
    return found ? (left + right) / 2 : 0;
}

const std::string &Body::get_name() const {
    return name_;
}

Body::Layer Body::layer_by_name(const std::string &name) {
    auto layer_iter = layers_by_name_.find(name);

    if (layer_iter == layers_by_name_.end()) {
        if (!name.empty()) {
            std::cout << "Unknown Body::Layer name: [" << name << "]"
                      << std::endl;
        }

        return Body::Layer::NONE;
    }

    return layer_iter->second;
}

const std::unordered_map<std::string, Body::Layer> Body::layers_by_name_ = {
    { "body", Body::Layer::BODY },
    { "backBody", Body::Layer::BACK_BODY },
    { "arm", Body::Layer::ARM },
    { "armBelowHead", Body::Layer::ARM_BELOW_HEAD },
    { "armBelowHeadOverMailChest", Body::Layer::ARM_BELOW_HEAD_OVER_MAIL },
    { "armOverHair", Body::Layer::ARM_OVER_HAIR },
    { "armOverHairBelowWeapon", Body::Layer::ARM_OVER_HAIR_BELOW_WEAPON },
    { "handBelowWeapon", Body::Layer::HAND_BELOW_WEAPON },
    { "handOverHair", Body::Layer::HAND_OVER_HAIR },
    { "handOverWeapon", Body::Layer::HAND_OVER_WEAPON },
    { "head", Body::Layer::HEAD },
    { "backHead", Body::Layer::BACK_HEAD }
};
}  // namespace ms