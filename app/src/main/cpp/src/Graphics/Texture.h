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

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include <imgwz/bitmap.hpp>

#include "DrawArgument.h"

namespace ms {
// Represents a single image loaded from a of game data
class Texture {
public:
    // Indexed by the class id stored in the master texture; lut[0] is the transparent class.
    using ColorLut = std::vector<std::uint32_t>;
    using TintCache = std::unordered_map<std::size_t, img::bitmap>;

    static ColorLut decode_color_lut(const std::string &raw);

    Texture(img::node source);
    Texture(img::node source, const ColorLut &lut, TintCache &cache);
    explicit Texture(img::bitmap bitmap);

    Texture();

    ~Texture() = default;

    void draw(const DrawArgument &args) const;

    void shift(Point<int16_t> amount);

    bool is_valid() const;

    int16_t width() const;

    int16_t height() const;

    Point<int16_t> get_origin() const;

    Point<int16_t> get_dimensions() const;

    // The canvas itself. Only the pictures that are not in the shared art - an item's or a skill's
    // own icon - are taken this far, because a native window cannot read an archive and has to be
    // handed the pixels.
    const img::bitmap &bitmap() const { return bitmap_; }

private:
    static img::node find_child(const img::node &source, const std::string &link);

    void init(img::node src, const ColorLut *lut, TintCache *cache);

    img::bitmap bitmap_;
    Point<int16_t> origin_;
    Point<int16_t> dimensions_;
};
}  // namespace ms