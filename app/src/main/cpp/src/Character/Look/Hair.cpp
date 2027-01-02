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
#include "Hair.h"

#include <array>
#include <iostream>
#include <imgwz/wz.hpp>
#include <string>
#include <tuple>
#include <unordered_map>

namespace ms {
Hair::Hair(int32_t hairid, const BodyDrawInfo &drawinfo) {
    const int32_t color = hairid % 10;
    img::node hairnode =
        img::wz::character["Hair"]["000" + std::to_string(hairid) + ".img"];

    if (!hairnode) {
        const int32_t style = hairid - color;
        hairnode =
            img::wz::character["Hair"]["000" + std::to_string(style) + ".img"];
    }

    Texture::ColorLut tint;
    if (hairnode) {
        img::node encoded = hairnode["_palette"][color];
        tint = Texture::decode_color_lut(encoded.get_string());
    }
    Texture::TintCache tinted;

    for (auto stance_iter : Stance::names) {
        Stance::Id stance = stance_iter.first;
        const std::string &stancename = stance_iter.second;

        img::node stancenode = hairnode[stancename];

        if (!stancenode) {
            continue;
        }

        for (int frame = 0; img::node framenode = stancenode[frame]; ++frame) {
            for (const img::node &layernode : framenode) {
                std::string layername = layernode.name();
                auto layer_iter = layers_by_name_.find(layername);

                if (layer_iter == layers_by_name_.end()) {
                    std::cout << "Unknown Hair::Layer name: [" << layername
                              << "]" << std::endl;
                    continue;
                }

                Layer layer = layer_iter->second;

                Point<int16_t> brow = layernode["map"]["brow"];
                Point<int16_t> shift =
                    drawinfo.get_hair_pos(stance, frame) - brow;

                auto &slot = stances_[stance][layer];
                auto placed = tint.size() <= 1
                    ? slot.emplace(std::piecewise_construct,
                                   std::forward_as_tuple(frame),
                                   std::forward_as_tuple(layernode))
                    : slot.emplace(std::piecewise_construct,
                                   std::forward_as_tuple(frame),
                                   std::forward_as_tuple(layernode, tint, tinted));
                placed.first->second.shift(shift);
            }
        }
    }

    name_ = std::string(img::wz::string["Eqp.img"]["Eqp"]["Hair"]
                                      [std::to_string(hairid)]["name"]);

    const std::array<std::string, 8> haircolors = { "Black",  "Red",   "Orange",
                                                    "Blonde", "Green", "Blue",
                                                    "Violet", "Brown" };

    size_t index = hairid % 10;
    color_ = (index < haircolors.size()) ? haircolors[index] : "";
}

void Hair::draw(Stance::Id stance,
                Layer layer,
                uint8_t frame,
                const DrawArgument &args) const {
    auto frameit = stances_[stance][layer].find(frame);

    if (frameit == stances_[stance][layer].end()) {
        return;
    }

    frameit->second.draw(args);
}

void Hair::collect_textures(std::vector<const Texture *> &textures) const {
    for (const auto &stance : stances_) {
        for (const auto &layer : stance) {
            for (const auto &frame : layer) {
                textures.push_back(&frame.second);
            }
        }
    }
}

const std::string &Hair::get_name() const {
    return name_;
}

const std::string &Hair::getcolor() const {
    return color_;
}

const std::unordered_map<std::string, Hair::Layer> Hair::layers_by_name_ = {
    { "hair", Hair::Layer::DEFAULT },
    { "hairBelowBody", Hair::Layer::BELOW_BODY },
    { "hairOverHead", Hair::Layer::OVER_HEAD },
    { "hairShade", Hair::Layer::SHADE },
    { "backHair", Hair::Layer::BACK },
    { "backHairBelowCap", Hair::Layer::BELOW_CAP },
    { "backHairBelowCapWide", Hair::Layer::BELOW_CAP },
    { "backHairBelowCapNarrow", Hair::Layer::BELOW_CAP },
    { "backHairOverCape", Hair::Layer::BACK_OVER_CAPE },
    { "backHairBelowHead", Hair::Layer::BACK_BELOW_HEAD },
    { "hairBelowHead", Hair::Layer::HAIR_BELOW_HEAD },
    { "backHairOverHead", Hair::Layer::BACK_OVER_HEAD }
};
}  // namespace ms