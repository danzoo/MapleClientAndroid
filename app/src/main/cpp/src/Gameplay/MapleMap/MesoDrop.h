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

#include "../Graphics/Animation.h"
#include "Drop.h"

namespace ms {
class MesoDrop : public Drop {
public:
    MesoDrop(int32_t oid,
             int32_t owner,
             int32_t amount,
             Point<int16_t> start,
             Point<int16_t> dest,
             int8_t type,
             int8_t mode,
             bool playerdrop,
             const Animation &icon);

    void draw(double viewx, double viewy, float alpha) const override;

    Rectangle<int32_t> bounds() const override;

    int32_t meso_amount() const override {
        return amount_;
    }

    Rectangle<int16_t> explosion_bounds() const override;

protected:
    // Coins, bundles and bags stay upright instead of tumbling through the toss.
    bool spins() const override;

private:
    const Animation &icon_;
    int32_t amount_;
};
}  // namespace ms