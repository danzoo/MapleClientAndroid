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

#include "../../Graphics/Animation.h"
#include "../../Util/Randomizer.h"
#include "MapObject.h"

namespace ms {
// A quest pet roaming wild on the map (瑞恩的宠物). Rendered from Item.wz/Pet and moved locally;
// the server only decides when it appears and listens for the touch that catches it.
class WildPet : public MapObject {
public:
    WildPet(const Physics &physics,
            int32_t oid,
            int32_t item_id,
            Point<int16_t> position,
            uint16_t fhid);

    void draw(double viewx, double viewy, float alpha) const override;

    void collect_textures(std::vector<const Texture *> &textures) const override;

    int8_t update(const Physics &physics) override;

    // World-space body the player touches to catch the pet.
    Rectangle<int16_t> get_touch_bounds() const;

    // Caught by the player: play the Transform poof while the pet fades out, then leave the map.
    void begin_disappear();

    bool is_disappearing() const;

private:
    enum class Stance { STAND, MOVE, JUMP };

    void set_stance(Stance stance);

    void set_moving(bool moving);

    void roll_next_action();

    void start_jump();

    bool can_hop_ahead() const;

    Animation &active_animation();

    const Animation &active_animation() const;

    bool moving_ = false;
    bool jumping_ = false;
    bool flipped_ = false;
    bool fade_in_ = true;
    bool disappearing_ = false;
    Stance stance_ = Stance::STAND;
    int8_t direction_ = 1;
    int16_t patrol_left_ = 0;
    int16_t patrol_right_ = 0;
    int32_t action_timer_ = 0;
    uint16_t disappear_ms_ = 0;
    uint16_t disappear_total_ms_ = 0;
    float disappear_opacity_ = 1.0f;
    float disappear_start_opacity_ = 1.0f;
    Linear<float> opacity_;
    Animation move_;
    Animation stand_;
    Animation jump_;
    Animation poof_;
    Randomizer randomizer_;
};
}  // namespace ms
