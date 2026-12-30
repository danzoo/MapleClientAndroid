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
#include "Texture.h"

#include <memory>
#include <utility>
#include <vector>

#include "GraphicsGL.h"

namespace ms {
Texture::ColorLut Texture::decode_color_lut(const std::string &raw) {
    ColorLut lut;

    auto hex32 = [&raw](std::size_t at) {
        std::uint32_t value = 0;
        for (std::size_t i = 0; i < 8; ++i) {
            const char c = raw[at + i];
            value <<= 4;
            if (c >= '0' && c <= '9') {
                value |= static_cast<std::uint32_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                value |= static_cast<std::uint32_t>(c - 'a' + 10);
            } else if (c >= 'A' && c <= 'F') {
                value |= static_cast<std::uint32_t>(c - 'A' + 10);
            }
        }
        return value;
    };

    for (std::size_t i = 0; i + 8 <= raw.size(); i += 8) {
        lut.push_back(hex32(i));
    }
    return lut;
}

Texture::Texture(img::node src) {
    init(std::move(src), nullptr, nullptr);
}

Texture::Texture(img::node src, const ColorLut &lut, TintCache &cache) {
    init(std::move(src), &lut, &cache);
}

void Texture::init(img::node src, const ColorLut *lut, TintCache *cache) {
    if (src.data_type() == img::node::type::bitmap) {
        origin_ = src["origin"];

        std::string source = src["source"];
        std::string _outlink = src["_outlink"];
        std::string _inlink = src["_inlink"];

        auto foundSource = find_child(src, source);
        auto foundOutlink = find_child(src, _outlink);

        auto foundChild = foundSource || foundOutlink;

        if (foundChild) {
            src = foundSource ? foundSource : foundOutlink;
        }

        if (!foundChild && !_inlink.empty()) {
            auto parent_node = src.root();

            for (auto child_node = parent_node.begin();
                 child_node != parent_node.end();
                 ++child_node) {
                auto found_node = child_node.resolve(_inlink);

                if (found_node.data_type() == img::node::type::bitmap) {
                    src = found_node;
                    break;
                }
            }
        }

        bitmap_ = src;
        dimensions_ = Point<int16_t>(bitmap_.width(), bitmap_.height());

        if (lut && lut->size() > 1) {
            const std::size_t source_id = bitmap_.id();
            bool already_tinted = false;
            if (cache) {
                auto cached = cache->find(source_id);
                if (cached != cache->end()) {
                    bitmap_ = cached->second;
                    already_tinted = true;
                }
            }
            if (!already_tinted) {
                std::vector<uint8_t> pixels(bitmap_.length());
                if (bitmap_.decode_into(pixels.data(), pixels.size()) == pixels.size()) {
                    for (std::size_t i = 0; i + 3 < pixels.size(); i += 4) {
                        const uint32_t key = static_cast<uint32_t>(pixels[i])
                                             | (static_cast<uint32_t>(pixels[i + 1]) << 8)
                                             | (static_cast<uint32_t>(pixels[i + 2]) << 16)
                                             | (static_cast<uint32_t>(pixels[i + 3]) << 24);
                        if (key >= lut->size()) {
                            continue;
                        }
                        const uint32_t value = (*lut)[key];
                        pixels[i] = static_cast<uint8_t>(value);
                        pixels[i + 1] = static_cast<uint8_t>(value >> 8);
                        pixels[i + 2] = static_cast<uint8_t>(value >> 16);
                        pixels[i + 3] = static_cast<uint8_t>(value >> 24);
                    }
                    bitmap_ = img::bitmap(
                        std::make_shared<std::vector<uint8_t>>(std::move(pixels)),
                        dimensions_.x(),
                        dimensions_.y());
                    if (cache) {
                        (*cache)[source_id] = bitmap_;
                    }
                }
            }
        }

        GraphicsGL::get().add_bitmap(bitmap_);
    }
}

Texture::Texture(img::bitmap bitmap) : bitmap_(std::move(bitmap)) {
    dimensions_ = Point<int16_t>(bitmap_.width(), bitmap_.height());
    origin_ = Point<int16_t>(0, 0);

    if (bitmap_) {
        GraphicsGL::get().add_bitmap(bitmap_);
    }
}

Texture::Texture() = default;

void Texture::draw(const DrawArgument &args) const {
    size_t id = bitmap_.id();

    if (id == 0) {
        return;
    }

    GraphicsGL::get().draw(bitmap_,
                           args.get_rectangle(origin_, dimensions_),
                           args.get_color(),
                           args.get_angle());
}

void Texture::shift(Point<int16_t> amount) {
    origin_ -= amount;
}

bool Texture::is_valid() const {
    return bitmap_.id() > 0;
}

int16_t Texture::width() const {
    return dimensions_.x();
}

int16_t Texture::height() const {
    return dimensions_.y();
}

Point<int16_t> Texture::get_origin() const {
    return origin_;
}

Point<int16_t> Texture::get_dimensions() const {
    return dimensions_;
}

img::node Texture::find_child(const img::node &source, const std::string &link) {
    if (!link.empty()) {
        img::node parent_node = source.root();

        return parent_node.resolve(link.substr(link.find('/') + 1));
    }

    return img::node();
}
}  // namespace ms