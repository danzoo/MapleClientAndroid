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
#include "EquipTooltip.h"

#include <imgwz/wz.hpp>

#include "../../Character/Job.h"
#include "../../Data/WeaponData.h"
#include "../../Gameplay/Stage.h"
#include "../UIStrings.h"

namespace ms {
namespace {
// The columns text is laid out in, measured from the left edge of the panel: the name across the top
// of it, and everything else under the divider. The attack summary is a column of digits, and the
// label over it is right-aligned to the edge those digits end at.
constexpr int16_t NAME_X = 17;
constexpr int16_t STAT_X = 13;
constexpr int16_t DESC_X = 9;
constexpr int16_t SUMMARY_X = 239;
constexpr int16_t SUMMARY_W = 11;
// One line of the stat block, shared by the height the panel reserves and the pen that draws it so
// the foot room the controls stand in stays the same distance from the last line at any row count.
constexpr int16_t LINE_HEIGHT = 15;
// Where the stat block begins below the panel top once the fixed requirement and job art has been
// walked past, how far the potential line pushes it down, and the clearance kept between the last
// line of the body and the controls at the foot.
constexpr int16_t CONTENT_TOP = 44 + 12 + 88 + 49;
constexpr int16_t POTENTIAL_OFFSET = 16;
constexpr int16_t PANEL_BORDER = 13;
constexpr int16_t FOOT_CLEARANCE = 5;

// Two labels are not laid out from the left of their column: the potential line is centred on the
// panel, and the attack label ends where its digits end. Their origin is the anchor, not the column,
// so reading either from STAT_X makes the word grow leftwards out of the frame.
constexpr int16_t POTFLAG_X = 130;
constexpr int16_t ATKINC_X = SUMMARY_X + SUMMARY_W - 2;

// reqJob is a bit mask over the five branches - 1 warrior, 2 magician, 4 bowman, 8 thief, 16
// pirate - and 0 means every job; combined masks like 13 are real archive values, so a switch over
// single bits reads them as "no job at all". The wear path decodes the mask the same way, Aran
// counting as a warrior. okjobs collects the branch indices whose bit is set, for the job icon row.
// Same spread the server's randomizeStats rolls with: 10% of the clean stat, capped at 5 for most
// stats and 10 for defence and HP/MP. Hands is never randomised.
int16_t roll_range_cap(EquipStat::Id stat) {
    switch (stat) {
        case EquipStat::Id::HP:
        case EquipStat::Id::MP:
        case EquipStat::Id::WDEF:
        case EquipStat::Id::MDEF: return 10;
        case EquipStat::Id::HANDS: return 0;
        default: return 5;
    }
}

// The tooltip reads the clean stat from the archive and names the range it could have rolled in
// instead of the roll this particular piece got.
std::string range_text(EquipStat::Id stat, int16_t base) {
    if (base <= 0) {
        return std::string();
    }

    int16_t spread = static_cast<int16_t>((base + 9) / 10);
    int16_t cap = roll_range_cap(stat);

    if (spread > cap) {
        spread = cap;
    }

    if (spread <= 0) {
        return std::string();
    }

    return "（" + std::to_string(base - spread) + " ～ "
           + std::to_string(base + spread) + "）";
}

std::string enhance_text(int16_t delta) {
    if (delta == 0) {
        return std::string();
    }

    return std::string("（") + (delta < 0 ? "-" : "+")
           + std::to_string(delta < 0 ? -delta : delta) + "）";
}

bool is_percent_stat(EquipStat::Id stat) {
    switch (stat) {
        case EquipStat::Id::CRITICAL:
        case EquipStat::Id::CRITICAL_DAMAGE:
        case EquipStat::Id::FINAL_DAMAGE:
        case EquipStat::Id::BOSS_DAMAGE:
        case EquipStat::Id::IGNORE_DEFENSE:
        case EquipStat::Id::DAMAGE_RESISTANCE:
        case EquipStat::Id::KNOCKBACK_RESISTANCE:
        case EquipStat::Id::STATUS_RESISTANCE:
        case EquipStat::Id::WEAPON_MASTERY:
        case EquipStat::Id::SHELTER: return true;
        default: return false;
    }
}

// The affix labels travel as the server's display strings, which are not the row captions the
// archive uses, so each one is matched against both spellings.
EquipStat::Id affix_stat(const std::string &label) {
    struct Entry {
        const char *label;
        EquipStat::Id stat;
    };
    static const Entry entries[] = {
        { UIStrings::AffixLabel::STR_EN, EquipStat::Id::STR },
        { UIStrings::AffixLabel::DEX_EN, EquipStat::Id::DEX },
        { UIStrings::AffixLabel::INT_EN, EquipStat::Id::INT },
        { UIStrings::AffixLabel::LUK_EN, EquipStat::Id::LUK },
        { UIStrings::AffixLabel::STR, EquipStat::Id::STR },
        { UIStrings::AffixLabel::DEX, EquipStat::Id::DEX },
        { UIStrings::AffixLabel::INT, EquipStat::Id::INT },
        { UIStrings::AffixLabel::LUK, EquipStat::Id::LUK },
        { UIStrings::AffixLabel::HP, EquipStat::Id::HP },
        { UIStrings::AffixLabel::MP, EquipStat::Id::MP },
        { UIStrings::AffixLabel::WATK, EquipStat::Id::WATK },
        { UIStrings::AffixLabel::ATTACK, EquipStat::Id::WATK },
        { UIStrings::AffixLabel::MAGIC, EquipStat::Id::MAGIC },
        { UIStrings::AffixLabel::WDEF, EquipStat::Id::WDEF },
        { UIStrings::AffixLabel::DEFENSE, EquipStat::Id::WDEF },
        { UIStrings::AffixLabel::MDEF, EquipStat::Id::MDEF },
        { UIStrings::AffixLabel::ACC, EquipStat::Id::ACC },
        { UIStrings::AffixLabel::AVOID, EquipStat::Id::AVOID },
        { UIStrings::AffixLabel::DODGE, EquipStat::Id::AVOID },
        { UIStrings::AffixLabel::SPEED, EquipStat::Id::SPEED },
        { UIStrings::AffixLabel::SPEED_SHORT, EquipStat::Id::SPEED },
        { UIStrings::AffixLabel::JUMP, EquipStat::Id::JUMP },
        { UIStrings::AffixLabel::CRITICAL, EquipStat::Id::CRITICAL },
        { UIStrings::AffixLabel::CRITICAL_DAMAGE, EquipStat::Id::CRITICAL_DAMAGE },
        { UIStrings::AffixLabel::FINAL_DAMAGE, EquipStat::Id::FINAL_DAMAGE },
        { UIStrings::AffixLabel::BOSS_DAMAGE, EquipStat::Id::BOSS_DAMAGE },
        { UIStrings::AffixLabel::IGNORE_DEFENSE, EquipStat::Id::IGNORE_DEFENSE },
        { UIStrings::AffixLabel::DAMAGE_RESISTANCE, EquipStat::Id::DAMAGE_RESISTANCE },
        { UIStrings::AffixLabel::KNOCKBACK_RESISTANCE, EquipStat::Id::KNOCKBACK_RESISTANCE },
        { UIStrings::AffixLabel::STATUS_RESISTANCE, EquipStat::Id::STATUS_RESISTANCE },
        { UIStrings::AffixLabel::WEAPON_MASTERY, EquipStat::Id::WEAPON_MASTERY },
        { UIStrings::AffixLabel::SHELTER, EquipStat::Id::SHELTER },
    };

    for (const Entry &entry : entries) {
        if (label == entry.label) {
            return entry.stat;
        }
    }

    return EquipStat::Id::LENGTH;
}

EnumMap<EquipStat::Id, int16_t> affix_totals(const Equip &equip) {
    EnumMap<EquipStat::Id, int16_t> totals;

    for (const Equip::Affix &affix : equip.get_affixes()) {
        for (const Equip::AffixBonus &bonus : affix.bonuses) {
            EquipStat::Id stat = affix_stat(bonus.label);

            if (stat != EquipStat::Id::LENGTH) {
                totals[stat] = static_cast<int16_t>(totals[stat] + bonus.value);
            }
        }
    }

    return totals;
}

std::vector<Text> build_affix_lines(const Equip &equip) {
    std::vector<Text> lines;
    static const Color::Name affix_colors[] = {
        Color::Name::MEDIUMBLUE,
        Color::Name::YELLOW,
        Color::Name::LIGHTVIOLET,
    };
    constexpr size_t affix_color_count = sizeof(affix_colors) / sizeof(affix_colors[0]);
    size_t affix_index = 0;

    for (const Equip::Affix &affix : equip.get_affixes()) {
        if (affix.bonuses.empty()) {
            continue;
        }

        std::string header = affix.name + "：（";
        std::string rolled;

        for (size_t i = 0; i < affix.bonuses.size(); i++) {
            const Equip::AffixBonus &bonus = affix.bonuses[i];
            EquipStat::Id stat = affix_stat(bonus.label);
            const std::string suffix =
                stat != EquipStat::Id::LENGTH && is_percent_stat(stat) ? "%" : "";

            if (i > 0) {
                header += "、";
                rolled += "、";
            }

            header += "+" + std::to_string(bonus.min) + suffix + " ～ +"
                      + std::to_string(bonus.max) + suffix + " " + bonus.label;
            rolled += "+" + std::to_string(bonus.value) + suffix + " " + bonus.label;
        }

        header += "）";

        Color::Name color = affix_index < affix_color_count
                                ? affix_colors[affix_index]
                                : Color::Name::WHITE;
        lines.emplace_back(Text::Font::A11M,
                           Text::Alignment::LEFT,
                           color,
                           header);
        lines.emplace_back(Text::Font::A11M,
                           Text::Alignment::LEFT,
                           Color::Name::WHITE,
                           rolled);
        affix_index++;
    }

    return lines;
}

void read_job_gate(int16_t reqjob,
                   uint16_t branch,
                   std::vector<uint8_t> &okjobs,
                   bool &can) {
    okjobs.clear();

    if (reqjob == 0) {
        for (uint8_t j = 0; j <= 5; j++) {
            okjobs.push_back(j);
        }
        can = true;
        return;
    }

    int16_t bit = 0;

    if (branch == 1 || branch >= 20) {
        bit = 1;
    } else if (branch >= 2 && branch <= 5) {
        bit = static_cast<int16_t>(1 << (branch - 1));
    }

    for (uint8_t j = 1; j <= 5; j++) {
        if (reqjob & (1 << (j - 1))) {
            okjobs.push_back(j);
        }
    }

    can = (reqjob & bit) != 0;
}
}  // namespace

// TODO: Add blue dot next to name
EquipTooltip::EquipTooltip() {
    img::node Item = img::wz::ui["UIToolTip.img"]["Item"];
    img::node Frame = Item["Frame"];
    img::node ItemIcon = Item["ItemIcon"];
    img::node Equip = Item["Equip"];
    img::node EquipCan = Equip["Can"];
    img::node EquipCannot = Equip["Cannot"];

    top_ = Frame["top"];
    mid_ = Frame["line"];
    line_ = Frame["dotline"];
    bot_ = Frame["bottom"];
    base_ = ItemIcon["base"];
    cover_ = Frame["cover"];
    item_cover_ = ItemIcon["cover"];
    type_[true] = ItemIcon["new"];
    type_[false] = ItemIcon["old"];

    potential_[Equip::Potential::POT_NONE] = Texture();
    potential_[Equip::Potential::POT_HIDDEN] = ItemIcon["0"];
    potential_[Equip::Potential::POT_RARE] = ItemIcon["1"];
    potential_[Equip::Potential::POT_EPIC] = ItemIcon["2"];
    potential_[Equip::Potential::POT_UNIQUE] = ItemIcon["3"];
    potential_[Equip::Potential::POT_LEGENDARY] = ItemIcon["4"];

    potential_names_[Equip::Potential::POT_NONE] = "";
    potential_names_[Equip::Potential::POT_HIDDEN] = "ItemIcon/0";
    potential_names_[Equip::Potential::POT_RARE] = "ItemIcon/1";
    potential_names_[Equip::Potential::POT_EPIC] = "ItemIcon/2";
    potential_names_[Equip::Potential::POT_UNIQUE] = "ItemIcon/3";
    potential_names_[Equip::Potential::POT_LEGENDARY] = "ItemIcon/4";

    requirements_.push_back(MapleStat::Id::LEVEL);
    requirements_.push_back(MapleStat::Id::STR);
    requirements_.push_back(MapleStat::Id::DEX);
    requirements_.push_back(MapleStat::Id::INT);
    requirements_.push_back(MapleStat::Id::LUK);

    req_stat_textures_[MapleStat::Id::LEVEL][false] = EquipCannot["reqLEV"];
    req_stat_textures_[MapleStat::Id::LEVEL][true] = EquipCan["reqLEV"];
    req_stat_textures_[MapleStat::Id::FAME][false] = EquipCannot["reqPOP"];
    req_stat_textures_[MapleStat::Id::FAME][true] = EquipCan["reqPOP"];
    req_stat_textures_[MapleStat::Id::STR][false] = EquipCannot["reqSTR"];
    req_stat_textures_[MapleStat::Id::STR][true] = EquipCan["reqSTR"];
    req_stat_textures_[MapleStat::Id::DEX][false] = EquipCannot["reqDEX"];
    req_stat_textures_[MapleStat::Id::DEX][true] = EquipCan["reqDEX"];
    req_stat_textures_[MapleStat::Id::INT][false] = EquipCannot["reqINT"];
    req_stat_textures_[MapleStat::Id::INT][true] = EquipCan["reqINT"];
    req_stat_textures_[MapleStat::Id::LUK][false] = EquipCannot["reqLUK"];
    req_stat_textures_[MapleStat::Id::LUK][true] = EquipCan["reqLUK"];

    req_stat_names_[MapleStat::Id::LEVEL][false] = "Equip/Cannot/reqLEV";
    req_stat_names_[MapleStat::Id::LEVEL][true] = "Equip/Can/reqLEV";
    req_stat_names_[MapleStat::Id::FAME][false] = "Equip/Cannot/reqPOP";
    req_stat_names_[MapleStat::Id::FAME][true] = "Equip/Can/reqPOP";
    req_stat_names_[MapleStat::Id::STR][false] = "Equip/Cannot/reqSTR";
    req_stat_names_[MapleStat::Id::STR][true] = "Equip/Can/reqSTR";
    req_stat_names_[MapleStat::Id::DEX][false] = "Equip/Cannot/reqDEX";
    req_stat_names_[MapleStat::Id::DEX][true] = "Equip/Can/reqDEX";
    req_stat_names_[MapleStat::Id::INT][false] = "Equip/Cannot/reqINT";
    req_stat_names_[MapleStat::Id::INT][true] = "Equip/Can/reqINT";
    req_stat_names_[MapleStat::Id::LUK][false] = "Equip/Cannot/reqLUK";
    req_stat_names_[MapleStat::Id::LUK][true] = "Equip/Can/reqLUK";

    req_stat_positions_[MapleStat::Id::LEVEL] = Point<int16_t>(97, 47);
    req_stat_positions_[MapleStat::Id::STR] = Point<int16_t>(97, 62);
    req_stat_positions_[MapleStat::Id::LUK] = Point<int16_t>(177, 62);
    req_stat_positions_[MapleStat::Id::DEX] = Point<int16_t>(97, 71);
    req_stat_positions_[MapleStat::Id::INT] = Point<int16_t>(177, 71);

    reqset_[false] = Charset(EquipCannot, Charset::Alignment::LEFT, "Equip/Cannot");
    reqset_[true] = Charset(EquipCan, Charset::Alignment::LEFT, "Equip/Can");

    lvset_[false] = Charset(EquipCannot, Charset::Alignment::LEFT, "Equip/Cannot");
    lvset_[true] = Charset(Equip["YellowNumber"], Charset::Alignment::LEFT,
                           "Equip/YellowNumber");

    atkincset_[false] =
        Charset(Equip["Summary"]["decline"], Charset::Alignment::RIGHT,
                "Equip/Summary/decline");
    atkincset_[true] =
        Charset(Equip["Summary"]["incline"], Charset::Alignment::RIGHT,
                "Equip/Summary/incline");

    jobs_back_ = Equip["Job"]["normal"];
    jobs_[false][0] = Equip["Job"]["disable"]["0"];
    jobs_[false][1] = Equip["Job"]["disable"]["1"];
    jobs_[false][2] = Equip["Job"]["disable"]["2"];
    jobs_[false][3] = Equip["Job"]["disable"]["3"];
    jobs_[false][4] = Equip["Job"]["disable"]["4"];
    jobs_[false][5] = Equip["Job"]["disable"]["5"];
    jobs_[true][0] = Equip["Job"]["enable"]["0"];
    jobs_[true][1] = Equip["Job"]["enable"]["1"];
    jobs_[true][2] = Equip["Job"]["enable"]["2"];
    jobs_[true][3] = Equip["Job"]["enable"]["3"];
    jobs_[true][4] = Equip["Job"]["enable"]["4"];
    jobs_[true][5] = Equip["Job"]["enable"]["5"];

    inv_pos_ = 0;
    inv_pos_preview_ = 0;
    goods_id_ = 0;
}

void EquipTooltip::set_equip(Tooltip::Parent parent, int16_t ivp,
                             InventoryType::Id invtype) {
    // A control belongs to the piece it was put up for, so the first thing any new reading of the
    // panel does is drop the one the last piece had. The window that wants one hands it over again
    // once the preview has been pointed at the piece.
    clear_actions();

    if (goods_id_ == 0 && inv_pos_ == ivp && inv_type_ == invtype) {
        return;
    }

    goods_id_ = 0;
    goods_.reset();
    inv_pos_ = ivp;
    inv_type_ = invtype;
    inv_pos_preview_ = 0;

    set_panel(parent);
}

void EquipTooltip::set_goods(Tooltip::Parent parent, int32_t item_id) {
    clear_actions();

    if (goods_id_ == item_id) {
        return;
    }

    goods_id_ = item_id;
    goods_.reset();
    inv_pos_ = 0;
    inv_pos_preview_ = 0;

    if (item_id != 0) {
        // A good has never been held by anyone: nothing has been scrolled into it, it has never been
        // leveled, and it carries exactly the stats its type is written down with. That is what there
        // is to say about it, and it is the same panel with the same readings as a piece the
        // character owns - including, beside it, the piece he would be taking the new one off of.
        const EquipData &equipdata = EquipData::get(item_id);
        EnumMap<EquipStat::Id, uint16_t> defstats;

        for (EquipStat::Id es : EquipStat::values) {
            defstats[es] = static_cast<uint16_t>(equipdata.get_defstat(es));
        }

        EnumMap<EquipStat::Id, int16_t> scrollstats;

        goods_.emplace(item_id,
                       0,
                       "",
                       0,
                       equipdata.get_slots(),
                       0,
                       defstats,
                       0,
                       0,
                       0,
                       scrollstats,
                       std::vector<Equip::Affix>());
    }

    set_panel(parent);
}

void EquipTooltip::set_panel(Tooltip::Parent parent) {
    parent_ = parent;

    // The panel is as wide as the art that caps it, and every wrap is taken from that, held back
    // from its right edge by the same margin the text is placed off its left. A wrap that runs to
    // the edge itself lays the last line of a long name over the frame.
    int16_t panel_w = top_.width();
    int16_t edge = panel_w - Tooltip::TEXT_MARGIN;
    int16_t name_w = edge - NAME_X;
    int16_t desc_w = edge - DESC_X;
    int16_t potflag_w = edge - STAT_X;

    // Right-aligned against the edge the attack summary's digits end at, so the label sits over them
    // whatever it says.
    int16_t atkinc_w = SUMMARY_X + SUMMARY_W - STAT_X;

    const Player &player = Stage::get().get_player();

    atk_delta_ = 0;

    InventoryType::Id invtype;

    switch (parent) {
        case Tooltip::Parent::ITEM_INVENTORY: invtype = inv_type_; break;
        case Tooltip::Parent::SHOP: invtype = InventoryType::Id::EQUIP; break;
        case Tooltip::Parent::EQUIP_INVENTORY:
        case Tooltip::Parent::CHAR_INFO:
            invtype = InventoryType::Id::EQUIPPED;
            break;
        default: invtype = InventoryType::Id::NONE;
    }

    const Inventory &inventory = player.get_inventory();

    // A good is read the same way as a piece in the character's bag: the panel below only ever asks
    // for "the equip this preview is about", and the copy built from the item's type lines up with
    // that. Nothing is looked up in the inventory when there is a good to show instead.
    std::optional<std::reference_wrapper<const Equip>> oequip =
            goods_id_ != 0
            ? std::optional<std::reference_wrapper<const Equip>>(
                      std::cref(*goods_))
            : inventory.get_equip(invtype, inv_pos_);

    const CharStats &stats = player.get_stats();
    const bool test_job =
        stats.get_stat(MapleStat::Id::JOB) == Job::TEST_JOB;

    // The row shows the value the piece actually carries after the drop roll, scrolls and affixes,
    // followed by the additions in the order scroll, affix, roll range.
    const bool range_only = parent_ == Tooltip::Parent::MONSTER_BOOK;

    auto make_stat_label =
        [range_only](const EquipData &equipdata,
           const Equip &equip,
           const EnumMap<EquipStat::Id, int16_t> &affix_sums,
           EquipStat::Id es) -> StatLabel {
        StatLabel label;

        const int16_t actual = static_cast<int16_t>(equip.get_stat(es));
        const std::string prefix = EquipStat::names[es] + std::string("：");
        const bool percent = is_percent_stat(es);

        if (range_only) {
            const int16_t defstat = equipdata.get_defstat(es);
            const std::string range = range_text(es, defstat);

            if (!range.empty()) {
                label.main = Text(Text::Font::A11M,
                                  Text::Alignment::LEFT,
                                  Color::Name::WHITE,
                                  prefix + range.substr(3, range.size() - 6)
                                      + (percent ? "%" : ""));
                return label;
            }

            label.main = Text(Text::Font::A11M,
                              Text::Alignment::LEFT,
                              Color::Name::WHITE,
                              prefix + std::to_string(actual)
                                  + (percent ? "%" : ""));
            return label;
        }

        label.main = Text(Text::Font::A11M,
                          Text::Alignment::LEFT,
                          Color::Name::WHITE,
                          prefix + std::to_string(actual)
                              + (percent ? "%" : ""));

        const int16_t scroll = equip.get_scroll_stat(es);
        const std::string enhance = enhance_text(scroll);

        if (!enhance.empty()) {
            label.enhance = Text(Text::Font::A11M,
                                 Text::Alignment::LEFT,
                                 scroll > 0 ? Color::Name::GREEN
                                            : Color::Name::RED,
                                 enhance);
        }

        const int16_t affix = affix_sums[es];
        const std::string affixtext = enhance_text(affix);

        if (!affixtext.empty()) {
            label.affix = Text(Text::Font::A11M,
                               Text::Alignment::LEFT,
                               affix > 0 ? Color::Name::YELLOW
                                         : Color::Name::RED,
                               affixtext);
        }

        const int16_t defstat = equipdata.get_defstat(es);

        if (defstat > 0) {
            const std::string range = range_text(es, defstat);

            if (!range.empty()) {
                label.range = Text(Text::Font::A11M,
                                   Text::Alignment::LEFT,
                                   Color::Name::MALIBU,
                                   range);
            }
        }

        return label;
    };

    if (invtype == InventoryType::Id::EQUIP
        || invtype == InventoryType::Id::CASH) {
        const int32_t item_id = oequip->get().get_item_id();
        const EquipData &equipdata = EquipData::get(item_id);
        EquipSlot::Id eqslot = equipdata.get_eqslot();

        // With nothing worn in the slot the whole attack of the piece is what equipping it adds.
        const Equip &piece = oequip->get();
        const int16_t attack = static_cast<int16_t>(
            piece.get_stat(EquipStat::Id::WATK) + piece.get_stat(EquipStat::Id::MAGIC));
        atk_delta_ = attack;

        if (!Inventory::is_pet_functional_item(item_id)
            && inventory.has_equipped(eqslot)) {
            auto eequip =
                inventory.get_equip(InventoryType::Id::EQUIPPED, eqslot);

            if (eequip) {
                const Equip &equip = *eequip;

                const int16_t worn = static_cast<int16_t>(
                    equip.get_stat(EquipStat::Id::WATK)
                    + equip.get_stat(EquipStat::Id::MAGIC));
                atk_delta_ = attack - worn;

                int32_t item_id = equip.get_item_id();

                const EquipData &equipdata = EquipData::get(item_id);
                const ItemData &itemdata = equipdata.get_itemdata();

                item_icon_preview_ = itemdata.get_icon(false);

                for (auto &ms : requirements_) {
                    can_equip_preview_[ms] =
                        test_job || stats.get_stat(ms) >= equipdata.get_reqstat(ms);
                    std::string reqstr =
                        std::to_string(equipdata.get_reqstat(ms));

                    if (ms != MapleStat::Id::LEVEL) {
                        reqstr.insert(0, 3 - reqstr.size(), '0');
                    }

                    req_stat_strings_preview_[ms] = reqstr;
                }

                okjobs_preview_.clear();

                read_job_gate(equipdata.get_reqstat(MapleStat::Id::JOB),
                              stats.get_stat(MapleStat::Id::JOB) / 100,
                              okjobs_preview_,
                              can_equip_preview_[MapleStat::Id::JOB]);

                // The wear path lets GM and SuperGM wear anything; the panel must agree with it.
                const std::string preview_jobname = stats.get_jobname();

                if (test_job || preview_jobname == "GM" || preview_jobname == "SuperGM") {
                    can_equip_preview_[MapleStat::Id::JOB] = true;
                }

                prank_preview_ = equip.get_potrank();

                Color::Name potcolor_preview = Color::Name::WHITE;
                std::string potstr_preview;

                switch (prank_preview_) {
                    case Equip::Potential::POT_HIDDEN:
                        potcolor_preview = Color::Name::RED;
                        potstr_preview = UIStrings::Tooltip::POTENTIAL_UNKNOWN;
                        break;
                    case Equip::Potential::POT_RARE:
                        potstr_preview = UIStrings::Tooltip::POTENTIAL_RARE;
                        break;
                    case Equip::Potential::POT_EPIC:
                        potstr_preview = UIStrings::Tooltip::POTENTIAL_EPIC;
                        break;
                    case Equip::Potential::POT_UNIQUE:
                        potstr_preview = UIStrings::Tooltip::POTENTIAL_UNIQUE;
                        break;
                    case Equip::Potential::POT_LEGENDARY:
                        potstr_preview = UIStrings::Tooltip::POTENTIAL_LEGENDARY;
                        break;
                    default: break;
                }

                if (prank_preview_ != Equip::Potential::POT_NONE) {
                    potflag_preview_ = Text(Text::Font::A11M,
                                            Text::Alignment::CENTER,
                                            potcolor_preview,
                                            potstr_preview,
                                            potflag_w);
                }

                Color::Name namecolor;

                switch (equip.get_quality()) {
                    case EquipQuality::Id::GREY:
                        namecolor = Color::Name::LIGHTGREY;
                        break;
                    case EquipQuality::Id::ORANGE:
                        namecolor = Color::Name::ORANGE;
                        break;
                    case EquipQuality::Id::BLUE:
                        namecolor = Color::Name::MEDIUMBLUE;
                        break;
                    case EquipQuality::Id::VIOLET:
                        namecolor = Color::Name::VIOLET;
                        break;
                    case EquipQuality::Id::GOLD:
                        namecolor = Color::Name::YELLOW;
                        break;
                    default: namecolor = Color::Name::WHITE; break;
                }

                std::string namestr = itemdata.get_name();
                const int8_t reqGender = itemdata.get_gender();
                const bool female = stats.get_female();

                switch (reqGender) {
                    case 0:  // Male
                        namestr += UIStrings::Tooltip::MALE_SUFFIX;
                        break;
                    case 1:  // Female
                        namestr += UIStrings::Tooltip::FEMALE_SUFFIX;
                        break;
                    case 2:  // Unisex
                    default: break;
                }

                if (equip.get_level() > 0) {
                    namestr.append(" (+");
                    namestr.append(std::to_string(equip.get_level()));
                    namestr.append(")");
                }

#ifdef MS_DEBUG_HITBOXES
                // Debug builds only: the piece already worn gets its own id beside its name, so
                // the two panels of a comparison can be told apart by their WZ entries too.
                namestr += "  [ID: " + std::to_string(item_id) + "]";
#endif

                name_preview_ = Text(Text::Font::A12B,
                                     Text::Alignment::LEFT,
                                     namecolor,
                                     namestr,
                                     name_w);
                std::string desctext = itemdata.get_desc();
                has_desc_preview_ = !desctext.empty();

                if (has_desc_preview_) {
                    desc_preview_ = Text(Text::Font::A12M,
                                         Text::Alignment::LEFT,
                                         Color::Name::WHITE,
                                         desctext,
                                         desc_w);
                }

                category_preview_ = Text(Text::Font::A11M,
                                         Text::Alignment::LEFT,
                                         Color::Name::WHITE,
                                         UIStrings::Tooltip::TYPE_PREFIX + equipdata.get_type());

                is_weapon_preview_ = equipdata.is_weapon();

                if (is_weapon_preview_) {
                    const WeaponData &weapon = WeaponData::get(item_id);
                    wepspeed_preview_ =
                        Text(Text::Font::A11M,
                             Text::Alignment::LEFT,
                             Color::Name::WHITE,
                             UIStrings::Tooltip::ATTACK_SPEED_PREFIX + weapon.getspeedstring());
                }

                has_slots_preview_ =
                    (equip.get_slots() > 0) || (equip.get_level() > 0);

                if (has_slots_preview_) {
                    slots_preview_ =
                        Text(Text::Font::A11M,
                             Text::Alignment::LEFT,
                             Color::Name::WHITE,
                             UIStrings::Tooltip::REMAINING_UPGRADES_PREFIX
                                 + std::to_string(equip.get_slots()));
                }

                stat_labels_preview_.clear();
                const EnumMap<EquipStat::Id, int16_t> affix_sums_preview =
                    affix_totals(equip);
                int16_t stat_rows_preview = 0;

                for (EquipStat::Id es = EquipStat::Id::STR;
                     es <= EquipStat::Id::SHELTER;
                     es = static_cast<EquipStat::Id>(es + 1)) {
                    int16_t defstat = equipdata.get_defstat(es);
                    int16_t actual = static_cast<int16_t>(equip.get_stat(es));

                    if (defstat > 0 || actual > 0) {
                        stat_labels_preview_[es] =
                            make_stat_label(equipdata, equip, affix_sums_preview, es);
                        stat_rows_preview++;
                    }
                }

                affix_lines_preview_ = build_affix_lines(equip);
                if (!affix_lines_preview_.empty()) {
                    affix_sep_preview_ =
                        Text(Text::Font::A11M,
                             Text::Alignment::LEFT,
                             Color::Name::LIGHTGREY,
                             UIStrings::Tooltip::AFFIX_SEPARATOR);
                }

                int16_t content_bottom_preview = CONTENT_TOP;

                if (prank_preview_ != Equip::Potential::POT_NONE) {
                    content_bottom_preview += POTENTIAL_OFFSET;
                }

                content_bottom_preview += LINE_HEIGHT;

                if (is_weapon_preview_) {
                    content_bottom_preview += LINE_HEIGHT;
                }

                content_bottom_preview +=
                    static_cast<int16_t>(stat_rows_preview * LINE_HEIGHT);

                if (has_slots_preview_) {
                    content_bottom_preview += LINE_HEIGHT;
                }

                if (!affix_lines_preview_.empty()) {
                    content_bottom_preview +=
                        static_cast<int16_t>((affix_lines_preview_.size() + 1)
                                             * LINE_HEIGHT);
                }

                if (has_desc_preview_) {
                    content_bottom_preview +=
                        static_cast<int16_t>(4 + desc_preview_.height());
                }

                height_preview_ = static_cast<int16_t>(content_bottom_preview
                                                       + FOOT_CLEARANCE
                                                       - PANEL_BORDER);

                inv_pos_preview_ = 1;
            }
        }
    }

    if (!oequip) {
        return;
    }

    const Equip &equip = *oequip;

    int32_t item_id = equip.get_item_id();

    const EquipData &equipdata = EquipData::get(item_id);
    const ItemData &itemdata = equipdata.get_itemdata();

    cash_item_ = itemdata.is_cashitem();
    item_icon_ = itemdata.get_icon(false);

    for (auto &ms : requirements_) {
        can_equip_[ms] =
            test_job || stats.get_stat(ms) >= equipdata.get_reqstat(ms);
        std::string reqstr = std::to_string(equipdata.get_reqstat(ms));

        if (ms != MapleStat::Id::LEVEL) {
            reqstr.insert(0, 3 - reqstr.size(), '0');
        }

        req_stat_strings_[ms] = reqstr;
    }

    okjobs_.clear();

    read_job_gate(equipdata.get_reqstat(MapleStat::Id::JOB),
                  stats.get_stat(MapleStat::Id::JOB) / 100,
                  okjobs_,
                  can_equip_[MapleStat::Id::JOB]);

    // The wear path lets GM and SuperGM wear anything; the panel must agree with it.
    const std::string jobname = stats.get_jobname();

    if (test_job || jobname == "GM" || jobname == "SuperGM") {
        can_equip_[MapleStat::Id::JOB] = true;
    }

    prank_ = equip.get_potrank();

    Color::Name potcolor = Color::Name::WHITE;
    std::string potstr;

    switch (prank_) {
        case Equip::Potential::POT_HIDDEN:
            potcolor = Color::Name::RED;
            potstr = UIStrings::Tooltip::POTENTIAL_UNKNOWN;
            break;
        case Equip::Potential::POT_RARE:
            potstr = UIStrings::Tooltip::POTENTIAL_RARE;
            break;
        case Equip::Potential::POT_EPIC:
            potstr = UIStrings::Tooltip::POTENTIAL_EPIC;
            break;
        case Equip::Potential::POT_UNIQUE:
            potstr = UIStrings::Tooltip::POTENTIAL_UNIQUE;
            break;
        case Equip::Potential::POT_LEGENDARY:
            potstr = UIStrings::Tooltip::POTENTIAL_LEGENDARY;
            break;
        default: break;
    }

    if (prank_ != Equip::Potential::POT_NONE) {
        potflag_ = Text(Text::Font::A11M,
                        Text::Alignment::CENTER,
                        potcolor,
                        potstr,
                        potflag_w);
    }

    Color::Name namecolor;

    switch (equip.get_quality()) {
        case EquipQuality::Id::GREY: namecolor = Color::Name::LIGHTGREY; break;
        case EquipQuality::Id::ORANGE: namecolor = Color::Name::ORANGE; break;
        case EquipQuality::Id::BLUE: namecolor = Color::Name::MEDIUMBLUE; break;
        case EquipQuality::Id::VIOLET: namecolor = Color::Name::VIOLET; break;
        case EquipQuality::Id::GOLD: namecolor = Color::Name::YELLOW; break;
        default: namecolor = Color::Name::WHITE; break;
    }

    std::string namestr = itemdata.get_name();
    const int8_t reqGender = itemdata.get_gender();
    const bool female = stats.get_female();

    switch (reqGender) {
        case 0:  // Male
            namestr += UIStrings::Tooltip::MALE_SUFFIX;
            break;
        case 1:  // Female
            namestr += UIStrings::Tooltip::FEMALE_SUFFIX;
            break;
        case 2:  // Unisex
        default: break;
    }

    if (equip.get_level() > 0) {
        namestr.append(" (+");
        namestr.append(std::to_string(equip.get_level()));
        namestr.append(")");
    }

#ifdef MS_DEBUG_HITBOXES
    // Debug builds only: the id makes it obvious which WZ entry the hovered piece resolves to,
    // which matters when several pieces share a name or an id was remapped. Release builds keep
    // the plain name.
    namestr += "  [ID: " + std::to_string(item_id) + "]";
#endif

    name_ =
        Text(Text::Font::A12B, Text::Alignment::LEFT, namecolor, namestr, name_w);
    atkinc_ = Text(Text::Font::A11M,
                   Text::Alignment::RIGHT,
                   Color::Name::DUSTYGRAY,
                   UIStrings::Tooltip::ATTACK_INCREASE,
                   atkinc_w);

    std::string desctext = itemdata.get_desc();
    has_desc_ = !desctext.empty();

    if (has_desc_) {
        desc_ = Text(Text::Font::A12M,
                     Text::Alignment::LEFT,
                     Color::Name::WHITE,
                     desctext,
                     desc_w);
    }

    category_ = Text(Text::Font::A11M,
                     Text::Alignment::LEFT,
                     Color::Name::WHITE,
                     UIStrings::Tooltip::TYPE_PREFIX + equipdata.get_type());

    is_weapon_ = equipdata.is_weapon();

    if (is_weapon_) {
        const WeaponData &weapon = WeaponData::get(item_id);
        wepspeed_ = Text(Text::Font::A11M,
                         Text::Alignment::LEFT,
                         Color::Name::WHITE,
                         UIStrings::Tooltip::ATTACK_SPEED_PREFIX + weapon.getspeedstring());
    }

    has_slots_ = (equip.get_slots() > 0) || (equip.get_level() > 0);

    if (has_slots_) {
        const char *slots_prefix = parent_ == Tooltip::Parent::MONSTER_BOOK
                                       ? UIStrings::Tooltip::UPGRADEABLE_UPGRADES_PREFIX
                                       : UIStrings::Tooltip::REMAINING_UPGRADES_PREFIX;
        slots_ = Text(
            Text::Font::A11M,
            Text::Alignment::LEFT,
            Color::Name::WHITE,
            slots_prefix + std::to_string(equip.get_slots()));
    }

    stat_labels_.clear();
    const EnumMap<EquipStat::Id, int16_t> affix_sums = affix_totals(equip);
    int16_t stat_rows = 0;

    for (EquipStat::Id es = EquipStat::Id::STR;
         es <= EquipStat::Id::SHELTER;
         es = static_cast<EquipStat::Id>(es + 1)) {
        int16_t defstat = equipdata.get_defstat(es);
        int16_t actual = static_cast<int16_t>(equip.get_stat(es));

        if (defstat > 0 || actual > 0) {
            stat_labels_[es] = make_stat_label(equipdata, equip, affix_sums, es);
            stat_rows++;
        }
    }

    affix_lines_ = build_affix_lines(equip);
    if (!affix_lines_.empty()) {
        affix_sep_ = Text(Text::Font::A11M,
                          Text::Alignment::LEFT,
                          Color::Name::LIGHTGREY,
                          UIStrings::Tooltip::AFFIX_SEPARATOR);
    }

    int16_t content_bottom = CONTENT_TOP;

    if (prank_ != Equip::Potential::POT_NONE) {
        content_bottom += POTENTIAL_OFFSET;
    }

    content_bottom += LINE_HEIGHT;

    if (is_weapon_) {
        content_bottom += LINE_HEIGHT;
    }

    content_bottom += static_cast<int16_t>(stat_rows * LINE_HEIGHT);

    if (has_slots_) {
        content_bottom += LINE_HEIGHT;
    }

    if (!affix_lines_.empty()) {
        content_bottom +=
            static_cast<int16_t>((affix_lines_.size() + 1) * LINE_HEIGHT);
    }

    if (has_desc_) {
        content_bottom += static_cast<int16_t>(16 + desc_.height());
    }

    height_ = static_cast<int16_t>(content_bottom + FOOT_CLEARANCE
                                   - PANEL_BORDER);
}

bool EquipTooltip::build(NativeTooltip::List &list, Point<int16_t> pos) const {
    if (inv_pos_ == 0 && goods_id_ == 0) {
        return false;
    }

    build_preview(list, pos);

    // The same clamp the pass that used to draw this worked out, for the same reason: the pair of
    // panels is placed against the finger that opened it and has to come back inside the interface's
    // screen when the finger is near an edge - and the width it holds itself to is the width of both
    // panels when there are two.
    int16_t max_width = Constants::Constants::get().get_ui_viewwidth();
    int16_t max_height = Constants::Constants::get().get_ui_viewheight();

    // The controls are set into the foot of the panel, so the body art is stretched to carry them.
    // The lettering walks down from the top, so the room handed to them is room it never used.
    const int16_t panel_height = height_ + actions_height();

    int16_t cur_width = pos.x() + top_.width();
    int16_t cur_height = pos.y() + 36;

    if (inv_pos_preview_ == 1) {
        cur_width += top_.width();
    }

    if (inv_pos_preview_ == 1) {
        cur_height += (panel_height > height_preview_) ? panel_height
                                                       : height_preview_;
    } else {
        cur_height += panel_height;
    }

    int16_t adj_x = cur_width - max_width;
    int16_t adj_y = cur_height - max_height;

    if (adj_x > 0) {
        pos.shift_x(adj_x * -1);
    }

    if (adj_y > 0) {
        pos.shift_y(adj_y * -1);
    }

    // Every line below moves `pos` about; the control is laid against the corner the panel itself
    // ended up at, so that corner is kept before the walking starts.
    const Point<int16_t> topleft = pos;

    list.picture(top_, DrawArgument(pos), "Frame/top");
    list.picture(mid_,
                 DrawArgument(pos + Point<int16_t>(0, 13),
                              Point<int16_t>(0, panel_height)),
                 "Frame/line");
    list.picture(bot_,
                 DrawArgument(pos + Point<int16_t>(0, panel_height + 13)),
                 "Frame/bottom");
    list.picture(cover_, DrawArgument(pos), "Frame/cover");

    list.text(name_, pos + Point<int16_t>(17, 7));

    if (prank_ != Equip::Potential::POT_NONE) {
        list.text(potflag_, pos + Point<int16_t>(POTFLAG_X, 20));
        pos.shift_y(16);
    }

    pos.shift_y(44);

    list.picture(line_, DrawArgument(pos), "Frame/dotline");

    const bool hide_compare = parent_ == Tooltip::Parent::MONSTER_BOOK;

    if (!cash_item_ && !hide_compare) {
        list.text(atkinc_, pos + Point<int16_t>(ATKINC_X, 4));
    }
    list.picture(base_, DrawArgument(pos + Point<int16_t>(12, 10)), "ItemIcon/base");
    list.picture(type_[false], DrawArgument(pos + Point<int16_t>(12, 10)), "ItemIcon/old");
    list.icon(item_icon_, DrawArgument(pos + Point<int16_t>(18, 82), 2.0f, 2.0f));
    list.picture(potential_[prank_],
                 DrawArgument(pos + Point<int16_t>(12, 10)),
                 potential_names_[prank_]);
    list.picture(item_cover_, DrawArgument(pos + Point<int16_t>(12, 10)), "ItemIcon/cover");

    if (!cash_item_ && !hide_compare) {
        int16_t atkincnum = atk_delta_;
        std::string atkincstr = std::to_string(atkincnum);
        bool atkinc_pos = true;

        // A piece the job gate refuses shows a bare red minus instead of a reading: the comparison is
        // meaningless for a piece that cannot be worn. Whether the gate passes is decided with the same
        // GM bypass the wear path uses, so a GM reads real numbers on anything he can actually equip.
        if (can_equip_[MapleStat::Id::JOB]) {
            if (atkincnum < 0) {
                atkincstr = "m" + std::to_string(-atkincnum);
                atkinc_pos = false;
            } else if (atkincnum > 0) {
                atkincstr = "p" + atkincstr;
                atkinc_pos = true;
            } else {
                atkinc_pos = true;
            }
        } else {
            atkincstr = "m";
            atkinc_pos = false;
        }

        atkincset_[atkinc_pos].build(list,
                                 atkincstr,
                                 pos + Point<int16_t>(ATKINC_X, 26));
    }

    pos.shift_y(12);

    for (MapleStat::Id ms : requirements_) {
        Point<int16_t> reqpos = req_stat_positions_[ms];
        bool reqok = can_equip_[ms];
        list.picture(req_stat_textures_[ms][reqok],
                     DrawArgument(pos + reqpos),
                     req_stat_names_[ms][reqok]);

        if (ms != MapleStat::Id::LEVEL) {
            reqset_[reqok].build(list,
                                 req_stat_strings_[ms],
                                 6,
                                 pos + reqpos + Point<int16_t>(54, 0));
        } else {
            lvset_[reqok].build(list,
                                req_stat_strings_[ms],
                                6,
                                pos + reqpos + Point<int16_t>(54, 0));
        }
    }

    pos.shift_y(88);

    Point<int16_t> job_position(pos + Point<int16_t>(10, 14));
    list.picture(jobs_back_, DrawArgument(job_position), "Equip/Job/normal");

    const bool jobok = can_equip_[MapleStat::Id::JOB];

    for (const auto &jbit : okjobs_) {
        list.picture(jobs_[jobok].at(jbit),
                     DrawArgument(job_position),
                     std::string("Equip/Job/") + (jobok ? "enable/" : "disable/")
                         + std::to_string(jbit));
    }

    list.picture(line_,
                 DrawArgument(pos + Point<int16_t>(0, 47)),
                 "Frame/dotline");

    pos.shift_y(49);

    int16_t stat_x = STAT_X;
    int16_t stat_y = LINE_HEIGHT;

    list.text(category_, pos + Point<int16_t>(stat_x, 0));

    pos.shift_y(stat_y);

    if (is_weapon_) {
        list.text(wepspeed_, pos + Point<int16_t>(stat_x, 0));
        pos.shift_y(stat_y);
    }

    for (const StatLabel &label : stat_labels_.values()) {
        if (label.main.empty()) {
            continue;
        }

        Point<int16_t> origin = pos + Point<int16_t>(stat_x, 0);
        list.text(label.main, origin);

        int16_t cursor_x = origin.x() + label.main.width();

        if (!label.enhance.empty()) {
            list.text(label.enhance, Point<int16_t>(cursor_x, origin.y()));
            cursor_x += label.enhance.width();
        }

        if (!label.affix.empty()) {
            list.text(label.affix, Point<int16_t>(cursor_x, origin.y()));
            cursor_x += label.affix.width();
        }

        if (!label.range.empty()) {
            list.text(label.range, Point<int16_t>(cursor_x, origin.y()));
        }

        pos.shift_y(stat_y);
    }

    if (has_slots_) {
        list.text(slots_, pos + Point<int16_t>(stat_x, 0));
        pos.shift_y(stat_y);
    }

    if (!affix_lines_.empty()) {
        list.text(affix_sep_, pos + Point<int16_t>(stat_x, 0));
        pos.shift_y(stat_y);
    }

    for (const Text &line : affix_lines_) {
        list.text(line, pos + Point<int16_t>(stat_x, 0));
        pos.shift_y(stat_y);
    }

    if (has_desc_) {
        pos.shift_y(13);
        list.picture(line_, DrawArgument(pos), "Frame/dotline");
        list.text(desc_, pos + Point<int16_t>(DESC_X, 3));
    }

    // Into the foot of the panel's body, at its own width, so the controls read as belonging to this
    // piece and not to whatever the preview beside it is about.
    build_actions(list,
                  Rectangle<int16_t>(topleft + Point<int16_t>(0, 13),
                                     topleft + Point<int16_t>(top_.width(),
                                                              13 + panel_height)));

    return true;
}

void EquipTooltip::build_preview(NativeTooltip::List &list, Point<int16_t> pos) const {
    if (inv_pos_preview_ == 0) {
        return;
    }

    // The piece already worn sits to the right of the piece under the finger, at its own width away.
    pos.shift_x(top_.width());

    int16_t max_width = Constants::Constants::get().get_ui_viewwidth();
    int16_t max_height = Constants::Constants::get().get_ui_viewheight();
    int16_t cur_width = pos.x() + top_.width();
    int16_t cur_height = pos.y() + height_preview_ + 36;

    int16_t adj_x = cur_width - max_width;
    int16_t adj_y = cur_height - max_height;

    if (adj_x > 0) {
        pos.shift_x(adj_x * -1);
    }

    if (adj_y > 0) {
        pos.shift_y(adj_y * -1);
    }

    list.picture(top_, DrawArgument(pos), "Frame/top");
    list.picture(mid_,
                 DrawArgument(pos + Point<int16_t>(0, 13),
                              Point<int16_t>(0, height_preview_)),
                 "Frame/line");
    list.picture(bot_,
                 DrawArgument(pos + Point<int16_t>(0, height_preview_ + 13)),
                 "Frame/bottom");
    list.picture(cover_, DrawArgument(pos), "Frame/cover");

    list.text(name_preview_, pos + Point<int16_t>(17, 7));

    if (prank_preview_ != Equip::Potential::POT_NONE) {
        list.text(potflag_preview_, pos + Point<int16_t>(POTFLAG_X, 20));
        pos.shift_y(16);
    }

    pos.shift_y(44);

    list.picture(line_, DrawArgument(pos), "Frame/dotline");

    list.picture(base_, DrawArgument(pos + Point<int16_t>(12, 10)), "ItemIcon/base");
    list.picture(type_[false], DrawArgument(pos + Point<int16_t>(12, 10)), "ItemIcon/old");
    list.icon(item_icon_preview_,
              DrawArgument(pos + Point<int16_t>(18, 82), 2.0f, 2.0f));
    list.picture(potential_[prank_preview_],
                 DrawArgument(pos + Point<int16_t>(12, 10)),
                 potential_names_[prank_preview_]);
    list.picture(item_cover_, DrawArgument(pos + Point<int16_t>(12, 10)), "ItemIcon/cover");

    pos.shift_y(12);

    for (MapleStat::Id ms : requirements_) {
        Point<int16_t> reqpos = req_stat_positions_[ms];
        bool reqok = can_equip_preview_[ms];
        list.picture(req_stat_textures_[ms][reqok],
                     DrawArgument(pos + reqpos),
                     req_stat_names_[ms][reqok]);

        if (ms != MapleStat::Id::LEVEL) {
            reqset_[reqok].build(list,
                                 req_stat_strings_preview_[ms],
                                 6,
                                 pos + reqpos + Point<int16_t>(54, 0));
        } else {
            lvset_[reqok].build(list,
                                req_stat_strings_preview_[ms],
                                6,
                                pos + reqpos + Point<int16_t>(54, 0));
        }
    }

    pos.shift_y(88);

    Point<int16_t> job_position(pos + Point<int16_t>(10, 14));
    list.picture(jobs_back_, DrawArgument(job_position), "Equip/Job/normal");

    const bool jobok = can_equip_preview_[MapleStat::Id::JOB];

    for (const auto &jbit : okjobs_preview_) {
        list.picture(jobs_[jobok].at(jbit),
                     DrawArgument(job_position),
                     std::string("Equip/Job/") + (jobok ? "enable/" : "disable/")
                         + std::to_string(jbit));
    }

    list.picture(line_,
                 DrawArgument(pos + Point<int16_t>(0, 47)),
                 "Frame/dotline");

    pos.shift_y(49);

    int16_t stat_x = STAT_X;
    int16_t stat_y = LINE_HEIGHT;

    list.text(category_preview_, pos + Point<int16_t>(stat_x, 0));

    pos.shift_y(stat_y);

    if (is_weapon_preview_) {
        list.text(wepspeed_preview_, pos + Point<int16_t>(stat_x, 0));
        pos.shift_y(stat_y);
    }

    for (const StatLabel &label : stat_labels_preview_.values()) {
        if (label.main.empty()) {
            continue;
        }

        Point<int16_t> origin = pos + Point<int16_t>(stat_x, 0);
        list.text(label.main, origin);

        int16_t cursor_x = origin.x() + label.main.width();

        if (!label.enhance.empty()) {
            list.text(label.enhance, Point<int16_t>(cursor_x, origin.y()));
            cursor_x += label.enhance.width();
        }

        if (!label.affix.empty()) {
            list.text(label.affix, Point<int16_t>(cursor_x, origin.y()));
            cursor_x += label.affix.width();
        }

        if (!label.range.empty()) {
            list.text(label.range, Point<int16_t>(cursor_x, origin.y()));
        }

        pos.shift_y(stat_y);
    }

    if (has_slots_preview_) {
        list.text(slots_preview_, pos + Point<int16_t>(stat_x, 0));
        pos.shift_y(stat_y);
    }

    if (!affix_lines_preview_.empty()) {
        list.text(affix_sep_preview_, pos + Point<int16_t>(stat_x, 0));
        pos.shift_y(stat_y);
    }

    for (const Text &line : affix_lines_preview_) {
        list.text(line, pos + Point<int16_t>(stat_x, 0));
        pos.shift_y(stat_y);
    }

    if (has_desc_preview_) {
        pos.shift_y(-4);
        list.picture(line_, DrawArgument(pos), "Frame/dotline");
        list.text(desc_preview_, pos + Point<int16_t>(DESC_X, 8));
    }
}
}  // namespace ms