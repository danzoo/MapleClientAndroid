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
#include "Face.h"

#include <iostream>
#include <imgwz/wz.hpp>

namespace ms {
Expression::Id Expression::byemote(int32_t emote) {
    // Cash emotes in wire order (8..22). Their order follows the cash icon sheet, not the
    // alphabetical Face.wz expression order.
    static constexpr Id cash[] = {
        VOMIT, OOPS, CHEERS, CHU, WINK,
        PAIN, GLITTER, BLAZE, SHINE, LOVE,
        DESPAIR, HUM, BOWING, HOT, DAM
    };

    if (emote >= 1 && emote <= 7) {
        return static_cast<Id>(emote + 1);
    }

    if (emote >= 8 && emote <= 22) {
        return cash[emote - 8];
    }

    std::cout << "Unknown emote: [" << emote << "]" << std::endl;

    return Expression::Id::DEFAULT;
}

const EnumMap<Expression::Id, std::string> Expression::names_ = {
    "default", "blink",      "hit",     "smile",   "troubled", "cry",
    "angry",   "bewildered", "stunned", "blaze",   "bowing",   "cheers",
    "chu",     "dam",        "despair", "glitter", "hot",      "hum",
    "love",    "oops",       "pain",    "shine",   "vomit",    "wink"
};

Face::Face(int32_t faceid) {
    const int32_t color = (faceid / 100) % 10;
    std::string strid = "000" + std::to_string(faceid);
    img::node facenode = img::wz::character["Face"][strid + ".img"];

    if (!facenode) {
        const int32_t style = faceid - color * 100;
        facenode = img::wz::character["Face"]
                               ["000" + std::to_string(style) + ".img"];
    }

    Texture::ColorLut tint;
    if (facenode) {
        img::node encoded = facenode["_palette"][color];
        tint = Texture::decode_color_lut(encoded.get_string());
    }
    Texture::TintCache tinted;

    for (auto iter : Expression::names_) {
        Expression::Id exp = iter.first;

        if (exp == Expression::Id::DEFAULT) {
            expressions_[Expression::Id::DEFAULT].emplace(
                0, Frame(facenode["default"], tint, tinted));
        } else {
            const std::string &expname = iter.second;
            img::node expnode = facenode[expname];

            for (int frame = 0; img::node framenode = expnode[frame]; ++frame) {
                expressions_[exp].emplace(frame,
                                          Frame(framenode, tint, tinted));
            }
        }
    }

    // Cash faces ship with short loop delays; keep their original frame cadence and repeat
    // the cycle until it fills the same total time as a basic face expression.
    for (int32_t id = Expression::Id::BLAZE; id <= Expression::Id::WINK; ++id) {
        auto &frames = expressions_[static_cast<Expression::Id>(id)];

        if (frames.empty()) {
            continue;
        }

        if (frames.size() == 1) {
            frames.begin()->second.delay = DEFAULT_EXPRESSION_DELAY;
            continue;
        }

        std::vector<Frame> cycle;
        int32_t cycle_delay = 0;
        for (int32_t frame = 0;; ++frame) {
            auto it = frames.find(static_cast<uint8_t>(frame));

            if (it == frames.end()) {
                break;
            }

            cycle.push_back(it->second);
            cycle_delay += it->second.delay;
        }

        if (cycle.empty() || cycle_delay <= 0) {
            continue;
        }

        int32_t repeats = (DEFAULT_EXPRESSION_DELAY + cycle_delay / 2) / cycle_delay;

        if (repeats < 1) {
            repeats = 1;
        }

        const int32_t expanded = static_cast<int32_t>(cycle.size()) * repeats;
        const int32_t source_total = cycle_delay * repeats;
        int32_t remaining = DEFAULT_EXPRESSION_DELAY;

        frames.clear();

        for (int32_t i = 0; i < expanded; ++i) {
            Frame frame = cycle[i % cycle.size()];
            const int32_t delay =
                i + 1 == expanded
                    ? remaining
                    : frame.delay * DEFAULT_EXPRESSION_DELAY / source_total;
            frame.delay = static_cast<uint16_t>(delay);
            remaining -= delay;
            frames.emplace(static_cast<uint8_t>(i), frame);
        }
    }

    // TODO: (rich) fix
    name_ = std::string(img::wz::string["Eqp.img"]["Eqp"]["Face"]
                                      [std::to_string(faceid)]["name"]);
}

void Face::draw(Expression::Id expression,
                uint8_t frame,
                const DrawArgument &args) const {
    auto frameit = expressions_[expression].find(frame);

    if (frameit != expressions_[expression].end()) {
        frameit->second.texture.draw(args);
    }
}

void Face::collect_textures(std::vector<const Texture *> &textures) const {
    for (const auto &expression : expressions_) {
        for (const auto &frame : expression) {
            textures.push_back(&frame.second.texture);
        }
    }
}

uint8_t Face::nextframe(Expression::Id exp, uint8_t frame) const {
    return expressions_[exp].count(frame + 1) ? frame + 1 : 0;
}

int16_t Face::get_delay(Expression::Id exp, uint8_t frame) const {
    auto delayit = expressions_[exp].find(frame);
    return delayit != expressions_[exp].end() ? delayit->second.delay : 100;
}

const std::string &Face::get_name() const {
    return name_;
}
}  // namespace ms