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
#include "ItemData.h"

#include <algorithm>
#include <array>
#include <map>
#include <imgwz/wz.hpp>
#include <string>
#include <utility>

namespace ms {
ItemData::ItemData(int32_t id) : item_id_(id) {
    untradable = false;
    unique_ = false;
    unsellable_ = false;
    cash_item_ = false;
    gender_ = 0;
    req_level_ = 0;
    slot_max_ = 0;
    watk_ = 0;
    valid_ = false;

    img::node src;
    img::node strsrc;
    img::node booksrc;

    std::string strprefix = "0" + std::to_string(get_item_prefix(item_id_));
    std::string strid = "0" + std::to_string(item_id_);
    int32_t prefix = get_prefix(item_id_);

    switch (prefix) {
        case 1: {
            const int32_t item_prefix = get_item_prefix(item_id_);
            if (item_prefix >= 180 && item_prefix <= 183) {
                category_ = "PetEquip";
                src = img::wz::character[category_][strid + ".img"]["info"];
                strsrc = img::wz::string["Eqp.img"]["Eqp"][category_]
                                       [std::to_string(item_id_)];
                break;
            }
            category_ = get_eqcategory(item_id_);
            src = img::wz::character[category_][strid + ".img"]["info"];
            strsrc = img::wz::string["Eqp.img"]["Eqp"][category_]
                                   [std::to_string(item_id_)];
            break;
        }
        case 2:
            category_ = "Consume";
            src = img::wz::item["Consume"][strprefix + ".img"][strid]["info"];
            strsrc = img::wz::string["Consume.img"][std::to_string(item_id_)];
            break;
        case 3:
            category_ = "Install";
            src = img::wz::item["Install"][strprefix + ".img"][strid]["info"];
            strsrc = img::wz::string["Ins.img"][std::to_string(item_id_)];
            break;
        case 4: {
            category_ = "Etc";
            img::node entry = img::wz::item["Etc"][strprefix + ".img"][strid];
            src = entry["info"];
            booksrc = entry["book"];
            strsrc = img::wz::string["Etc.img"]["Etc"][std::to_string(item_id_)];
            break;
        }
        case 5:
            if (get_item_prefix(item_id_) == 500) {
                category_ = "Pet";
                src = img::wz::item["Pet"][std::to_string(item_id_) + ".img"]["info"];
                strsrc = img::wz::string["Pet.img"][std::to_string(item_id_)];
            } else {
                category_ = "Cash";
                src = img::wz::item["Cash"][strprefix + ".img"][strid]["info"];
                strsrc = img::wz::string["Cash.img"][std::to_string(item_id_)];
            }
            break;
    }

    if (src) {
        icons_[false] = src["icon"];
        icons_[true] = src["iconRaw"];
        price_ = src["price"];
        req_level_ = src["reqLevel"];
        slot_max_ = src["slotMax"];
        watk_ = src["incPAD"];
        untradable = src["tradeBlock"].get_bool();
        unique_ = src["only"].get_bool();
        unsellable_ = src["notSale"].get_bool();
        cash_item_ = src["cash"].get_bool();
        gender_ = get_item_gender(item_id_);

        name_ = std::string(strsrc["name"]);
        desc_ = std::string(strsrc["desc"]);

        valid_ = true;
    } else {
        valid_ = false;
    }

    if (booksrc) {
        std::map<int32_t, BookPage> pages;
        int32_t last_page = -1;

        for (const img::node &pagenode : booksrc) {
            const std::string pagename = pagenode.name();
            int32_t page_number = pagename.empty() ? -1 : 0;

            for (char digit : pagename) {
                if (digit < '0' || digit > '9') {
                    page_number = -1;
                    break;
                }

                page_number = page_number * 10 + (digit - '0');
            }

            if (page_number < 0) {
                continue;
            }

            BookPage page;

            for (const img::node &linenode : pagenode) {
                std::string text = linenode["text"].get_string();

                if (text.empty()) {
                    continue;
                }

                const int64_t align = linenode["align"].get_integer(0);
                const int8_t clamped =
                    align >= 1 && align <= 2 ? static_cast<int8_t>(align) : 0;

                page.push_back({ std::move(text), clamped });
            }

            last_page = std::max(last_page, page_number);
            pages[page_number] = std::move(page);
        }

        if (last_page >= 0) {
            book_.assign(static_cast<size_t>(last_page) + 1, BookPage());

            for (auto &entry : pages) {
                book_[entry.first] = std::move(entry.second);
            }
        }
    }
}

std::string ItemData::get_eqcategory(int32_t id) const {
    const std::array<std::string, 15> categorynames = {
        "Cap",      "Accessory", "Accessory", "Accessory", "Coat",
        "Longcoat", "Pants",     "Shoes",     "Glove",     "Shield",
        "Cape",     "Ring",      "Accessory", "Accessory", "Accessory"
    };

    int32_t index = get_item_prefix(id) - 100;

    if (index < categorynames.size()) {
        return categorynames[index];
    }

    if (index >= 30 && index <= 70) {
        return "Weapon";
    }

    return "";
}

int32_t ItemData::get_prefix(int32_t id) const {
    return id / 1000000;
}

int32_t ItemData::get_item_prefix(int32_t id) const {
    return id / 10000;
}

int8_t ItemData::get_item_gender(int32_t id) const {
    const int32_t item_prefix = get_item_prefix(id);

    if ((get_prefix(id) != 1 && item_prefix != 254) || item_prefix == 119
        || item_prefix == 168) {
        return 2;
    }

    const int32_t gender_digit = id / 1000 % 10;

    return (gender_digit > 1) ? 2 : gender_digit;
}

bool ItemData::is_valid() const {
    return valid_;
}

bool ItemData::is_untradable() const {
    return untradable;
}

bool ItemData::is_unique() const {
    return unique_;
}

bool ItemData::is_unsellable() const {
    return unsellable_;
}

bool ItemData::is_cashitem() const {
    return cash_item_;
}

ItemData::operator bool() const {
    return is_valid();
}

int32_t ItemData::get_id() const {
    return item_id_;
}

int32_t ItemData::get_price() const {
    return price_;
}

int8_t ItemData::get_gender() const {
    return gender_;
}

int16_t ItemData::get_reqlevel() const {
    return req_level_;
}

int16_t ItemData::get_slotmax() const {
    return slot_max_;
}

int16_t ItemData::get_watk() const {
    return watk_;
}

const std::string &ItemData::get_name() const {
    return name_;
}

const std::string &ItemData::get_desc() const {
    return desc_;
}

const std::string &ItemData::get_category() const {
    return category_;
}

bool ItemData::is_book() const {
    return !book_.empty();
}

const std::vector<ItemData::BookPage> &ItemData::get_book() const {
    return book_;
}

const Texture &ItemData::get_icon(bool raw) const {
    return icons_[raw];
}
}  // namespace ms