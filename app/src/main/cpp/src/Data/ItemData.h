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

#include <vector>

#include "../Graphics/Texture.h"
#include "../Template/BoolPair.h"
#include "../Template/Cache.h"

namespace ms {
// Class that represents an item loaded from the game's files
// Contains all shared data between concrete items
class ItemData : public Cache<ItemData> {
public:
    // One entry of a book page: the marked-up text and its alignment (0 left, 1 centre, 2 right).
    struct BookLine {
        std::string text;
        int8_t align = 0;
    };

    using BookPage = std::vector<BookLine>;

    // Returns whether the item was loaded correctly
    bool is_valid() const;

    // Returns whether the item is tradable or not.
    bool is_untradable() const;

    // Returns whether the item is a one-of-a-kind item or not.
    bool is_unique() const;

    // Returns whether the item is able to be sold or not.
    bool is_unsellable() const;

    // Returns whether the item is a cash item or not.
    bool is_cashitem() const;

    // Returns whether the item was loaded correctly.
    explicit operator bool() const;

    // Returns the item id
    int32_t get_id() const;

    // Returns the item price.
    int32_t get_price() const;

    // Returns the item's gender based on item id.
    int8_t get_gender() const;

    // Returns the level required to use this item, or 0 when it has no level requirement.
    int16_t get_reqlevel() const;

    // Returns the item's own stack limit (WZ info/slotMax), or 0 when the record has none.
    int16_t get_slotmax() const;

    // Returns the attack a projectile adds (WZ info/incPAD), or 0 when the record has none.
    int16_t get_watk() const;

    // Returns the item's name loaded from the String resources.
    const std::string &get_name() const;

    // Returns the item's description loaded from the String resources.
    const std::string &get_desc() const;

    // Return the item category (also the node name).
    const std::string &get_category() const;

    // Returns whether the item is a book whose pages open on a double-click.
    bool is_book() const;

    // Returns the pages of a book item, indexed by page number. Empty for any other item.
    const std::vector<BookPage> &get_book() const;

    // Returns one of the item's icons. For each item there is a 'raw' icon and
    // an icon with a drop shadow.
    const Texture &get_icon(bool raw) const;

private:
    // Allow the cache to use the constructor
    friend Cache<ItemData>;

    // Creates an item from the game's Item tree with the specified id.
    ItemData(int32_t itemid);

    std::string get_eqcategory(int32_t itemid) const;

    int32_t get_prefix(int32_t itemid) const;

    int32_t get_item_prefix(int32_t itemid) const;

    int8_t get_item_gender(int32_t itemid) const;

    BoolPair<Texture> icons_;
    int32_t item_id_;
    int32_t price_;
    int8_t gender_;
    int16_t req_level_;
    int16_t slot_max_;
    int16_t watk_;
    std::string name_;
    std::string desc_;
    std::string category_;
    std::vector<BookPage> book_;

    bool valid_;
    bool untradable;
    bool unique_;
    bool unsellable_;
    bool cash_item_;
};
}  // namespace ms