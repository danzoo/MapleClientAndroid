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
#include <map>

namespace ms {
// Class that represents the monster card collection of an individual character
class MonsterBook {
public:
    static constexpr int32_t CARD_ITEM_BASE = 2380000;
    static constexpr int16_t CARD_COUNT = 343;

    MonsterBook();

    void clear();

    void set_cover(int32_t);

    void add_card(int16_t, int8_t);

    void set_card(int32_t card_item_id, int8_t level);

    int32_t get_cover() const;

    void clear_kills();

    void set_kill(int32_t mob_id, int32_t kills);

    int32_t get_kill_count(int32_t mob_id) const;

    const std::map<int16_t, int8_t> &get_cards() const;

    int8_t get_card_level(int16_t card) const;

    bool has_card(int16_t card) const;

    int get_total() const;

    int get_normal_count() const;

    int get_special_count() const;

    int get_book_level() const;

    uint32_t get_revision() const;

    static int16_t card_index(int32_t item_id);

    static int32_t card_item_id(int16_t index);

    static int8_t card_tier(int16_t index);

private:
    int32_t cover_;
    std::map<int16_t, int8_t> cards_;
    std::map<int32_t, int32_t> kills_;
    uint32_t revision_;
};
}  // namespace ms
