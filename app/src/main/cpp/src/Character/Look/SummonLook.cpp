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
#include "SummonLook.h"

#include <utility>

namespace ms {

void SummonLook::activate(const CompanionFollow::Config &config,
                          Sprite sprite,
                          Point<int16_t> owner,
                          CompanionFollowLayout &layout) {
    if (is_active()) {
        return;
    }

    auto slot = layout.acquire();
    try {
        follow_.emplace(config).reset(owner, layout.offset(slot));
        sprite_.emplace(std::move(sprite));
        slot_ = slot;
    } catch (...) {
        follow_.reset();
        sprite_.reset();
        layout.release(slot);
        throw;
    }
}

void SummonLook::deactivate(CompanionFollowLayout &layout) {
    sprite_.reset();
    follow_.reset();
    if (slot_) {
        layout.release(*slot_);
        slot_.reset();
    }
}

bool SummonLook::is_active() const {
    return follow_.has_value() && sprite_.has_value() && slot_.has_value();
}

void SummonLook::update(const Physics &physics,
                        Point<int16_t> owner,
                        bool climbing,
                        const CompanionFollowLayout &layout) {
    if (!is_active()) {
        return;
    }

    follow_->update(physics, owner, climbing, layout.offset(*slot_));
    if (sprite_->update()) {
        sprite_->reset();
    }
}

void SummonLook::draw(double viewx, double viewy, float alpha) const {
    if (!is_active()) {
        return;
    }
    sprite_->draw(follow_->get_absolute(viewx, viewy, alpha), alpha);
}

Point<int16_t> SummonLook::get_absolute(double viewx, double viewy, float alpha) const {
    if (!is_active()) {
        return {};
    }
    return follow_->get_absolute(viewx, viewy, alpha);
}
}  // namespace ms
