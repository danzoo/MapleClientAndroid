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
class Body {
public:
    enum Layer {
        NONE,
        BACK_BODY,
        BODY,
        ARM,
        ARM_BELOW_HEAD,
        ARM_BELOW_HEAD_OVER_MAIL,
        ARM_OVER_HAIR,
        ARM_OVER_HAIR_BELOW_WEAPON,
        HAND_BELOW_WEAPON,
        HAND_OVER_HAIR,
        HAND_OVER_WEAPON,
        HEAD,
        BACK_HEAD,
        EARS,
        EARS_OVER_HAIR,
        NUM_LAYERS
    };

    Body(int32_t skin, const BodyDrawInfo &drawinfo, uint8_t ear = 0);

    // Only the v229 head skins split the ears into selectable canvases (humanEar + elf
    // variants); the older ones keep their ears baked into the head canvas.
    static bool has_ear_options(int32_t skin);

    void draw(Stance::Id stance,
              Layer layer,
              uint8_t frame,
              const DrawArgument &args) const;

    void collect_textures(std::vector<const Texture *> &textures) const;

    // Back-facing body frames (turnaround swings, climbing) hide the face via the frame's
    // `face` flag and place the head behind the back hair/cap via the `backHead` z tag.
    bool is_face_visible(Stance::Id stance, uint8_t frame) const;

    // Vertical span of the assembled head and body canvases for this pose.
    int32_t get_height(Stance::Id stance, uint8_t frame) const;

    // Horizontal centre of the assembled head and body canvases relative to the draw anchor
    // (navel line), in the unflipped artwork's frame. Flipping mirrors this offset around the
    // anchor, which is what a caller centring a mirrored pose has to compensate.
    int32_t get_center_x(Stance::Id stance, uint8_t frame) const;

    const std::string &get_name() const;

    static Layer layer_by_name(const std::string &name);

    // Death ghost body from the skin's Body archive, ghoststand / ghostwalk group "1" (the
    // human ghost; group "2" is the ride-shaped variant). `neck` is the body canvas' map/neck
    // offset from its origin, where the character's own head is attached.
    struct GhostFrame {
        Texture texture;
        Point<int16_t> neck;
        uint16_t delay = 100;
    };

    enum class GhostStance : uint8_t { STAND, WALK, LENGTH };

    const std::vector<GhostFrame> &ghost_frames(GhostStance stance) const;

private:
    const Texture *get_texture(Stance::Id stance, Layer layer, uint8_t frame) const;

    using MapTex = std::unordered_map<uint8_t, Texture>;

    std::array<std::array<MapTex, Layer::NUM_LAYERS>, Stance::Id::LENGTH>
        stances_;

    std::array<std::unordered_map<uint8_t, bool>, Stance::Id::LENGTH>
        face_visible_;

    std::array<std::vector<GhostFrame>,
               static_cast<size_t>(GhostStance::LENGTH)>
        ghost_frames_;

    std::string name_;

    static const std::unordered_map<std::string, Layer> layers_by_name_;
};
}  // namespace ms