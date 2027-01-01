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
#include <string>
#include <utility>

namespace ms {
class Pet {
public:
    Pet(int32_t item_id,
        int64_t expiration,
        std::string name,
        uint8_t level,
        uint16_t closeness,
        uint8_t fullness,
        int64_t unique_id = 0,
        int64_t acquired_at = 0,
        int8_t acquire_source = 0);

    int32_t get_item_id() const { return item_id_; }
    int64_t get_unique_id() const { return unique_id_; }
    void set_unique_id(int64_t unique_id) { unique_id_ = unique_id; }
    int64_t get_expiration() const { return expiration_; }
    const std::string &get_name() const { return pet_name_; }
    uint8_t get_level() const { return pet_level_; }
    uint16_t get_closeness() const { return closeness_; }
    uint8_t get_fullness() const { return fullness_; }
    int64_t get_acquired_at() const { return acquired_at_; }
    int8_t get_acquire_source() const { return acquire_source_; }

    void set_name(std::string name) { pet_name_ = std::move(name); }
    void set_level(uint8_t level) { pet_level_ = level; }
    void set_closeness(uint16_t closeness) { closeness_ = closeness; }
    void set_fullness(uint8_t fullness) { fullness_ = fullness; }

private:
    int32_t item_id_;
    int64_t expiration_;
    std::string pet_name_;
    uint8_t pet_level_;
    uint16_t closeness_;
    uint8_t fullness_;
    int64_t unique_id_;
    int64_t acquired_at_;
    int8_t acquire_source_;
};
}  // namespace ms