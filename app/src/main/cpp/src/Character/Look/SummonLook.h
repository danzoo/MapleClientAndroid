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

#include <optional>

#include "../../Gameplay/Physics/CompanionFollow.h"
#include "../../Graphics/Sprite.h"
#include "../../Template/Point.h"

namespace ms {
class Physics;

// A reusable, character-anchored summon: one sprite riding the floating follow policy, with its
// slot on the owner's companion layout. Encapsulates lifetime (activate/deactivate), per-frame
// motion plus animation, and drawing, so callers such as the meso-magnet coin only pick a follow
// config and a sprite.
//
// The layout is supplied per call so multiple summons on the same character share it. The follow
// policy is a floating one (see CompanionFollow); ground or network-driven summons keep their
// own code path.
class SummonLook {
public:
    SummonLook() = default;

    // Acquire a slot from `layout`, spawn the follow policy at `owner` with `config`, and begin
    // drawing `sprite`. If activation throws, the slot is released before the exception escapes.
    // A second activate while active is a no-op; call deactivate first.
    void activate(const CompanionFollow::Config &config,
                  Sprite sprite,
                  Point<int16_t> owner,
                  CompanionFollowLayout &layout);

    // Stop following, drop the sprite and give the slot back. Safe to call when inactive.
    void deactivate(CompanionFollowLayout &layout);

    bool is_active() const;

    // Advance the follow policy and the sprite's animation. `climbing` freezes the horizontal
    // chase exactly as CompanionFollow prescribes. No-op when inactive.
    void update(const Physics &physics,
                Point<int16_t> owner,
                bool climbing,
                const CompanionFollowLayout &layout);

    // Draw the sprite at its current position; no-op when inactive.
    void draw(double viewx, double viewy, float alpha) const;

    // Absolute screen position of the summon, for external diagnostics or hit tests.
    Point<int16_t> get_absolute(double viewx, double viewy, float alpha) const;

private:
    std::optional<CompanionFollow> follow_;
    std::optional<Sprite> sprite_;
    std::optional<CompanionFollowLayout::Slot> slot_;
};
}  // namespace ms
