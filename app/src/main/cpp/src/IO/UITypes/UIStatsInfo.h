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

#include "../../Character/CharStats.h"
#include "../../Graphics/SpecialText.h"
#include "../UIDragElement.h"

namespace ms {
class UIStatsInfo : public UIDragElement<PosSTATS> {
public:
    static constexpr Type TYPE = UIElement::Type::STATS_INFO;
    static constexpr bool FOCUSED = false;
    static constexpr bool TOGGLED = true;

    UIStatsInfo(const CharStats &stats);

    void draw(float alpha) const override;

    void send_key(int32_t keycode, bool pressed, bool escape) override;

    bool is_in_range(Point<int16_t> cursorpos) const override;

    UIElement::Type get_type() const override;

    void update_all_stats();
    void update_stat(MapleStat::Id stat);

protected:
    Button::State button_pressed(uint16_t buttonid) override;

private:
    // Rows the main frame already captions in its art.
    enum MainLabel {
        NAME,
        JOB,
        LEVEL,
        EXP,
        HONOR_LEVEL,
        HONOR_EXP,
        GUILD,
        HP,
        MP,
        FAME,
        STR,
        DEX,
        INT,
        LUK,
        AP,
        NUM_MAIN_LABELS
    };

    // Rows laid out on repeated detail.statstrip strips.
    enum DetailLabel {
        PHYSICAL_ATTACK,
        MAGIC_ATTACK,
        FINAL_DAMAGE,
        CRITICAL_RATE,
        CRITICAL_DAMAGE,
        BOSS_DAMAGE,
        IGNORE_DEFENSE,
        ACCURACY,
        AVOIDANCE,
        SHELTER,
        PHYSICAL_DEFENSE,
        MAGIC_DEFENSE,
        DAMAGE_RESISTANCE,
        KNOCKBACK_RESISTANCE,
        STATUS_RESISTANCE,
        SPEED,
        JUMP,
        WEAPON_MASTERY,
        NUM_DETAIL_LABELS
    };

    void update_ap();

    void update_simple(MainLabel label, MapleStat::Id stat);

    void update_basevstotal(MainLabel label,
                            MapleStat::Id bstat,
                            EquipStat::Id tstat);

    void update_buffed(DetailLabel label, EquipStat::Id stat);

    void update_buffed_percent(DetailLabel label,
                               int32_t value,
                               int32_t delta,
                               const std::vector<int32_t> *contributions = nullptr);

    void send_apup(MapleStat::Id stat) const;

    // Every part of the window is a handle to move it by, except the buttons that already answer a
    // press of their own.
    bool is_in_drag_range(Point<int16_t> cursorpos) const override;

    enum Buttons { BT_CLOSE, BT_STR, BT_DEX, BT_INT, BT_LUK, BT_AUTO };

    const CharStats &stats_;

    std::array<Texture, 2> textures_detail_;
    Texture statstrip_;

    // Overlaid on STR/DEX/INT/LUK while there is no AP to spend.
    std::array<Texture, 4> disabled_rows_;

    bool has_ap_;

    std::array<Text, MainLabel::NUM_MAIN_LABELS> main_values_;
    std::array<Point<int16_t>, MainLabel::NUM_MAIN_LABELS> main_offsets_;

    std::array<StrokeOutlinedText, DetailLabel::NUM_DETAIL_LABELS> detail_captions_;
    std::array<Text, DetailLabel::NUM_DETAIL_LABELS> detail_values_;
    std::array<Point<int16_t>, DetailLabel::NUM_DETAIL_LABELS> detail_offsets_;
};
}  // namespace ms
