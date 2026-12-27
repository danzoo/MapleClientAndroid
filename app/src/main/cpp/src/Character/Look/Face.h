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

#include <array>
#include <vector>

#include "../../Graphics/Texture.h"
#include "BodyDrawInfo.h"

namespace ms {
constexpr uint16_t DEFAULT_EXPRESSION_DELAY = 2500;

class Expression {
public:
    enum Id {
        DEFAULT,
        BLINK,
        HIT,
        SMILE,
        TROUBLED,
        CRY,
        ANGRY,
        BEWILDERED,
        STUNNED,
        BLAZE,
        BOWING,
        CHEERS,
        CHU,
        DAM,
        DESPAIR,
        GLITTER,
        HOT,
        HUM,
        LOVE,
        OOPS,
        PAIN,
        SHINE,
        VOMIT,
        WINK,
        LENGTH
    };

    // Maps a wire emote (1..7 basic, 8..22 cash) to the face expression it plays.
    static Id byemote(int32_t emote);

    static const EnumMap<Id, std::string> names_;
};

class Face {
public:
    Face(int32_t faceid);

    void draw(Expression::Id expression,
              uint8_t frame,
              const DrawArgument &args) const;

    void collect_textures(std::vector<const Texture *> &textures) const;

    uint8_t nextframe(Expression::Id expression, uint8_t frame) const;

    int16_t get_delay(Expression::Id expression, uint8_t frame) const;

    const std::string &get_name() const;

private:
    struct Frame {
        Texture texture;
        uint16_t delay;

        Frame(const img::node &src) {
            texture = src["face"];

            Point<int16_t> shift = src["face"]["map"]["brow"];
            texture.shift(-shift);

            delay = src["delay"];

            if (delay == 0) {
                delay = DEFAULT_EXPRESSION_DELAY;
            }
        }

        Frame(const img::node &src,
              const Texture::ColorLut &lut,
              Texture::TintCache &cache) {
            texture = Texture(src["face"], lut, cache);

            Point<int16_t> shift = src["face"]["map"]["brow"];
            texture.shift(-shift);

            delay = src["delay"];

            if (delay == 0) {
                delay = DEFAULT_EXPRESSION_DELAY;
            }
        }
    };

    std::array<std::unordered_map<uint8_t, Frame>, Expression::Id::LENGTH>
        expressions_;
    std::string name_;
};
}  // namespace ms