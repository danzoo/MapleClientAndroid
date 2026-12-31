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

#include <string>
#include <vector>

#include "EquipQuality.h"

namespace ms {
class Equip {
public:
    // Server item flag marking a pet functional item (1812xxx) as active while it stays in the bag.
    static constexpr int16_t FLAG_PET_ACTIVE = 0x0400;

    enum Potential {
        POT_NONE,
        POT_HIDDEN,
        POT_RARE,
        POT_EPIC,
        POT_UNIQUE,
        POT_LEGENDARY,
        LENGTH
    };

    struct AffixBonus {
        std::string label;
        int16_t min = 0;
        int16_t max = 0;
        int16_t value = 0;
    };

    struct Affix {
        std::string name;
        std::vector<AffixBonus> bonuses;
    };

    Equip(int32_t item_id,
          int64_t expiration,
          std::string owner,
          int16_t flags,
          uint8_t slots,
          uint8_t level,
          const EnumMap<EquipStat::Id, uint16_t> &stats,
          uint8_t item_level,
          int16_t item_exp,
          int32_t vicious,
          const EnumMap<EquipStat::Id, int16_t> &scroll_stats,
          const std::vector<Affix> &affixes);

    int32_t get_item_id() const;

    int64_t get_expiration() const;

    const std::string &get_owner() const;

    int16_t get_flags() const;

    void set_flags(int16_t flags) { flags_ = flags; }

    uint8_t get_slots() const;

    uint8_t get_level() const;

    uint8_t get_itemlevel() const;

    uint16_t get_stat(EquipStat::Id type) const;

    // Net stat change from scrolls the player applied, kept apart from the drop roll and any
    // equipment level-up gains.
    int16_t get_scroll_stat(EquipStat::Id type) const;

    int32_t get_vicious() const;

    const std::vector<Affix> &get_affixes() const;

    Potential get_potrank() const;

    EquipQuality::Id get_quality() const;

private:
    EnumMap<EquipStat::Id, uint16_t> stats_;
    EnumMap<EquipStat::Id, int16_t> scroll_stats_;
    std::vector<Affix> affixes_;
    int32_t item_id_;
    int64_t expiration_;
    std::string owner_;
    int16_t flags_;
    uint8_t slots_;
    uint8_t level_;
    uint8_t item_level_;
//    int16_t item_exp_;
    int32_t vicious_;
    Potential potential_rank_;
    EquipQuality::Id quality_;
};
}  // namespace ms