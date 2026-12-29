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
#include "EquipStat.h"

namespace ms::EquipStat {
Id by_id(size_t id) {
    return static_cast<Id>(id);
}

int32_t value_of(Id value) {
    return value;
}

std::array<const char *, Id::LENGTH> names = {
    "力量",
    "敏捷",
    "智力",
    "幸运",
    "最大HP",
    "最大MP",
    "物理攻击力",
    "魔法攻击力",
    "物理防御力",
    "魔法防御力",
    "命中率",
    "闪避率",
    "攻击速度",
    "移动速度",
    "跳跃力",
    "暴击率",
    "暴击伤害",
    "最终伤害",
    "首领伤害",
    "无视防御力",
    "伤害抗性",
    "击退抗性",
    "状态抗性",
    "武器熟练度",
    "庇护"
};
}  // namespace ms::EquipStat
