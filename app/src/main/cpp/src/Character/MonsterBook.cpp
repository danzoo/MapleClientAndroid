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
#include "MonsterBook.h"

#include <algorithm>

namespace ms {
MonsterBook::MonsterBook() : cover_(0), revision_(0) {}

void MonsterBook::clear() {
    cover_ = 0;
    cards_.clear();
    kills_.clear();
    revision_++;
}

void MonsterBook::clear_kills() {
    kills_.clear();
    revision_++;
}

void MonsterBook::set_kill(int32_t mob_id, int32_t kills) {
    kills_[mob_id] = kills;
    revision_++;
}

int32_t MonsterBook::get_kill_count(int32_t mob_id) const {
    const auto iter = kills_.find(mob_id);
    return iter == kills_.end() ? 0 : iter->second;
}

void MonsterBook::set_cover(int32_t cov) {
    cover_ = cov;
    revision_++;
}

void MonsterBook::add_card(int16_t card, int8_t level) {
    cards_[card] = std::clamp<int8_t>(level, 1, 5);
    revision_++;
}

void MonsterBook::set_card(int32_t card_item_id_, int8_t level) {
    const int16_t card = card_index(card_item_id_);

    if (card < 0) {
        return;
    }

    cards_[card] = std::clamp<int8_t>(level, 1, 5);
    revision_++;
}

int32_t MonsterBook::get_cover() const {
    return cover_;
}

const std::map<int16_t, int8_t> &MonsterBook::get_cards() const {
    return cards_;
}

int8_t MonsterBook::get_card_level(int16_t card) const {
    const auto iter = cards_.find(card);
    return iter == cards_.end() ? 0 : iter->second;
}

bool MonsterBook::has_card(int16_t card) const {
    return cards_.find(card) != cards_.end();
}

int MonsterBook::get_total() const {
    return static_cast<int>(cards_.size());
}

int MonsterBook::get_normal_count() const {
    int count = 0;

    for (const auto &entry : cards_) {
        if (card_tier(entry.first) < 8) {
            count++;
        }
    }

    return count;
}

int MonsterBook::get_special_count() const {
    int count = 0;

    for (const auto &entry : cards_) {
        if (card_tier(entry.first) >= 8) {
            count++;
        }
    }

    return count;
}

int MonsterBook::get_book_level() const {
    const int collection_exp = get_total();
    int level = 0;
    int exp_to_next = 1;

    do {
        level++;
        exp_to_next += level * 10;
    } while (collection_exp >= exp_to_next);

    return level;
}

uint32_t MonsterBook::get_revision() const {
    return revision_;
}

int16_t MonsterBook::card_index(int32_t item_id) {
    if (item_id < CARD_ITEM_BASE || item_id >= CARD_ITEM_BASE + 10000) {
        return -1;
    }

    return static_cast<int16_t>(item_id - CARD_ITEM_BASE);
}

int32_t MonsterBook::card_item_id(int16_t index) {
    return CARD_ITEM_BASE + index;
}

int8_t MonsterBook::card_tier(int16_t index) {
    return static_cast<int8_t>(index / 1000);
}
}  // namespace ms
