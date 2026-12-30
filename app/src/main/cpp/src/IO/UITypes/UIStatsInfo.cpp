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
#include "UIStatsInfo.h"

#include <imgwz/wz.hpp>

#include "../../Gameplay/Stage.h"
#include "../../Net/Packets/PlayerPackets.h"
#include "../Components/MapleButton.h"
#include "../UI.h"
#include "../UIStrings.h"
#include "UINotice.h"

namespace ms {
namespace {
auto fn_spend_ap = []<typename... T>(T && ...args) {
    SpendApPacket(std::forward<T>(args)...).dispatch();
};

// Detail rows are 190x16 statstrips stacked down the white body, close enough to the frame's
// margins to read as one table.
constexpr int16_t DETAIL_STRIP_X = 11;
constexpr int16_t DETAIL_ROW_TOP = 14;
constexpr int16_t DETAIL_ROW_STEP = 18;
constexpr int16_t DETAIL_CAPTION_DX = 5;
constexpr int16_t DETAIL_VALUE_RIGHT = 197;
// The letter layout carries six pixels of leading above the ink, so a 16-pixel strip needs its
// text four pixels above the strip's top to centre the 11-point ink.
constexpr int16_t DETAIL_TEXT_DY = -4;
}  // namespace

UIStatsInfo::UIStatsInfo(const CharStats &st) :
    UIDragElement<PosSTATS>(Point<int16_t>(212, 20)),
    stats_(st),
    has_ap_(false) {
    img::node close = img::wz::ui["Basic.img"]["BtClose3"];
    img::node Stat = img::wz::ui["UIWindow2.img"]["Stat"];
    img::node main = Stat["main"];
    img::node detail = Stat["detail"];

    sprites_.emplace_back(main["backgrnd"]);
    sprites_.emplace_back(main["backgrnd2"]);
    sprites_.emplace_back(main["backgrnd3"]);

    textures_detail_[0] = detail["backgrnd"];
    textures_detail_[1] = detail["backgrnd2"];
    statstrip_ = detail["statstrip"];

    img::node disabled = main["Disabled"];
    disabled_rows_[0] = disabled["STR"];
    disabled_rows_[1] = disabled["DEX"];
    disabled_rows_[2] = disabled["INT"];
    disabled_rows_[3] = disabled["LUK"];

    buttons_[Buttons::BT_CLOSE] =
        std::make_unique<MapleButton>(close, Point<int16_t>(190, 6));
    buttons_[Buttons::BT_STR] = std::make_unique<MapleButton>(main["BtStrUp"]);
    buttons_[Buttons::BT_DEX] = std::make_unique<MapleButton>(main["BtDexUp"]);
    buttons_[Buttons::BT_INT] = std::make_unique<MapleButton>(main["BtIntUp"]);
    buttons_[Buttons::BT_LUK] = std::make_unique<MapleButton>(main["BtLukUp"]);
    buttons_[Buttons::BT_AUTO] = std::make_unique<MapleButton>(main["BtAuto"]);

    for (size_t i = MainLabel::NAME; i < MainLabel::NUM_MAIN_LABELS; i++) {
        const bool right_aligned = i == MainLabel::AP;

        main_values_[i] = Text(Text::Font::A11M,
                               right_aligned ? Text::Alignment::RIGHT
                                             : Text::Alignment::LEFT,
                               Color::Name::EMPEROR);
    }

    main_offsets_[MainLabel::NAME] = Point<int16_t>(73, 26);
    main_offsets_[MainLabel::JOB] = Point<int16_t>(73, 44);
    main_offsets_[MainLabel::LEVEL] = Point<int16_t>(73, 62);
    main_offsets_[MainLabel::EXP] = Point<int16_t>(73, 80);
    main_offsets_[MainLabel::HONOR_LEVEL] = Point<int16_t>(73, 98);
    main_offsets_[MainLabel::HONOR_EXP] = Point<int16_t>(73, 116);
    main_offsets_[MainLabel::GUILD] = Point<int16_t>(73, 134);
    main_offsets_[MainLabel::HP] = Point<int16_t>(73, 152);
    main_offsets_[MainLabel::MP] = Point<int16_t>(73, 170);
    main_offsets_[MainLabel::FAME] = Point<int16_t>(73, 188);
    main_offsets_[MainLabel::AP] = Point<int16_t>(91, 229);
    main_offsets_[MainLabel::STR] = Point<int16_t>(73, 257);
    main_offsets_[MainLabel::DEX] = Point<int16_t>(73, 275);
    main_offsets_[MainLabel::INT] = Point<int16_t>(73, 293);
    main_offsets_[MainLabel::LUK] = Point<int16_t>(73, 311);

    static_assert(
        sizeof(UIStrings::Stats::DETAIL_CAPTIONS)
                / sizeof(UIStrings::Stats::DETAIL_CAPTIONS[0])
            == DetailLabel::NUM_DETAIL_LABELS,
        "detail captions 与 DetailLabel 数量不一致");
    const auto &DETAIL_CAPTIONS = UIStrings::Stats::DETAIL_CAPTIONS;

    for (size_t i = DetailLabel::PHYSICAL_ATTACK; i < DetailLabel::NUM_DETAIL_LABELS;
         i++) {
        detail_captions_[i] = StrokeOutlinedText(Text::Font::A11M,
                                                 Text::Font::A11M_OUTLINE,
                                                 Text::Alignment::LEFT,
                                                 Color::Name::WHITE,
                                                 Color::Name::BLACK);
        detail_captions_[i].change_text(DETAIL_CAPTIONS[i]);

        detail_values_[i] = Text(Text::Font::A11M,
                                 Text::Alignment::RIGHT,
                                 Color::Name::EMPEROR);

        detail_offsets_[i] =
            Point<int16_t>(DETAIL_STRIP_X,
                           DETAIL_ROW_TOP + DETAIL_ROW_STEP * static_cast<int16_t>(i));
    }

    update_ap();
    update_all_stats();
    update_stat(MapleStat::Id::JOB);

    dimension_ = Point<int16_t>(212, 373);
}

void UIStatsInfo::draw(float alpha) const {
    UIElement::draw_sprites(alpha);

    if (!has_ap_) {
        for (const Texture &row : disabled_rows_) {
            row.draw(position_);
        }
    }

    Point<int16_t> detail_pos = position_ + Point<int16_t>(212, 0);

    textures_detail_[0].draw(detail_pos);
    textures_detail_[1].draw(detail_pos);

    for (size_t i = DetailLabel::PHYSICAL_ATTACK; i < DetailLabel::NUM_DETAIL_LABELS;
         i++) {
        Point<int16_t> strip_pos = detail_pos + detail_offsets_[i];
        statstrip_.draw(strip_pos);

        Point<int16_t> text_pos(strip_pos.x() + DETAIL_CAPTION_DX,
                                strip_pos.y() + DETAIL_TEXT_DY);
        detail_captions_[i].draw(text_pos);
        detail_values_[i].draw(
            Point<int16_t>(detail_pos.x() + DETAIL_VALUE_RIGHT, text_pos.y()));
    }

    for (size_t i = MainLabel::NAME; i < MainLabel::NUM_MAIN_LABELS; i++) {
        main_values_[i].draw(position_ + main_offsets_[i]);
    }

    UIElement::draw_buttons(alpha);
}

void UIStatsInfo::send_key(int32_t, bool pressed, bool escape) {
    if (pressed && escape) {
        deactivate();
    }
}

bool UIStatsInfo::is_in_range(Point<int16_t> cursorpos) const {
    auto main_bounds =
        Rectangle<int16_t>(position_, position_ + dimension_);
    auto detail_bounds =
        Rectangle<int16_t>(position_ + Point<int16_t>(212, 0),
                           position_ + Point<int16_t>(212, 0) + Point<int16_t>(212, 385));

    return main_bounds.contains(cursorpos) || detail_bounds.contains(cursorpos);
}

// The title strip is twenty pixels of art on a screen that shows it at a few times that size, so it
// is not where a finger goes. The whole window carries instead, detail panel included: what is left
// once the buttons that answer to a press are taken out is blank art.
bool UIStatsInfo::is_in_drag_range(Point<int16_t> cursorpos) const {
    uint16_t buttonid;

    return !button_at(cursorpos, buttonid) && is_in_range(cursorpos);
}

UIElement::Type UIStatsInfo::get_type() const {
    return TYPE;
}

void UIStatsInfo::update_all_stats() {
    update_simple(MainLabel::AP, MapleStat::Id::AP);

    if (has_ap_ ^ (stats_.get_stat(MapleStat::Id::AP) > 0)) {
        update_ap();
    }

    main_values_[MainLabel::NAME].change_text(stats_.get_name());
    main_values_[MainLabel::JOB].change_text(stats_.get_jobname());
    main_values_[MainLabel::LEVEL].change_text(
        std::to_string(stats_.get_stat(MapleStat::Id::LEVEL)));
    main_values_[MainLabel::EXP].change_text(std::to_string(stats_.get_exp()));
    // The server does not carry honor level/exp yet, so both rows stay at zero rather than show
    // stale art.
    main_values_[MainLabel::HONOR_LEVEL].change_text("0");
    main_values_[MainLabel::HONOR_EXP].change_text(
        std::to_string(stats_.get_honor()));
    main_values_[MainLabel::GUILD].change_text("-");
    main_values_[MainLabel::HP].change_text(
        std::to_string(stats_.get_stat(MapleStat::Id::HP)) + " / "
        + std::to_string(stats_.get_total(EquipStat::Id::HP)));
    main_values_[MainLabel::MP].change_text(
        std::to_string(stats_.get_stat(MapleStat::Id::MP)) + " / "
        + std::to_string(stats_.get_total(EquipStat::Id::MP)));
    update_simple(MainLabel::FAME, MapleStat::Id::FAME);

    update_basevstotal(MainLabel::STR, MapleStat::Id::STR, EquipStat::Id::STR);
    update_basevstotal(MainLabel::DEX, MapleStat::Id::DEX, EquipStat::Id::DEX);
    update_basevstotal(MainLabel::INT, MapleStat::Id::INT, EquipStat::Id::INT);
    update_basevstotal(MainLabel::LUK, MapleStat::Id::LUK, EquipStat::Id::LUK);

    // The row shows the damage range the attack packet will roll, not the raw weapon attack.
    detail_values_[DetailLabel::PHYSICAL_ATTACK].change_text(
        std::to_string(stats_.get_mindamage()) + " ~ "
        + std::to_string(stats_.get_maxdamage()));
    // Only a physical attack buff raises this range, so mark the row for WATK deltas alone. A
    // magic attack buff (Meditation) belongs on the magic row below.
    detail_values_[DetailLabel::PHYSICAL_ATTACK].change_color(
        stats_.get_buffdelta(EquipStat::Id::WATK) > 0 ? Color::Name::RED
                                                     : Color::Name::EMPEROR);
    update_buffed(DetailLabel::MAGIC_ATTACK, EquipStat::Id::MAGIC);
    update_buffed_percent(
        DetailLabel::FINAL_DAMAGE,
        static_cast<int32_t>(stats_.get_damagepercent() * 100.0f + 0.5f),
        stats_.get_buffdelta(EquipStat::Id::FINAL_DAMAGE),
        &stats_.get_buff_contributions(EquipStat::Id::FINAL_DAMAGE));
    detail_values_[DetailLabel::CRITICAL_RATE].change_text(
        std::to_string(static_cast<int32_t>(stats_.get_critical() * 100))
        + "%");
    detail_values_[DetailLabel::CRITICAL_DAMAGE].change_text(
        std::to_string(static_cast<int32_t>(stats_.get_critdamage() * 100))
        + "%");
    detail_values_[DetailLabel::BOSS_DAMAGE].change_text(
        std::to_string(static_cast<int32_t>(stats_.get_bossdmg() * 100)) + "%");
    detail_values_[DetailLabel::IGNORE_DEFENSE].change_text(
        std::to_string(static_cast<int32_t>(stats_.get_ignoredef())) + "%");
    // Focus (3001003) and other acc/eva buffs arrive as buff stats, so these rows mark them the
    // same way the defense rows do.
    update_buffed(DetailLabel::ACCURACY, EquipStat::Id::ACC);
    update_buffed(DetailLabel::AVOIDANCE, EquipStat::Id::AVOID);

    update_buffed_percent(
        DetailLabel::SHELTER,
        stats_.get_total(EquipStat::Id::SHELTER),
        stats_.get_buffdelta(EquipStat::Id::SHELTER),
        &stats_.get_buff_contributions(EquipStat::Id::SHELTER));

    update_buffed(DetailLabel::PHYSICAL_DEFENSE, EquipStat::Id::WDEF);
    update_buffed(DetailLabel::MAGIC_DEFENSE, EquipStat::Id::MDEF);

    // Achilles (10004) cuts the damage left after the defense formula by its percentage; the
    // skill moves in half-point steps, so keep one decimal when it is not a whole number.
    const int32_t resistance_tenths = static_cast<int32_t>(
        stats_.get_reducedamage() * 1000.0f + 0.5f);
    std::string resistance_text = std::to_string(resistance_tenths / 10);
    if (resistance_tenths % 10 != 0) {
        resistance_text += "." + std::to_string(resistance_tenths % 10);
    }
    detail_values_[DetailLabel::DAMAGE_RESISTANCE].change_text(
        resistance_text + "%");
    // Stance (11002 稳如泰山) is the only source of knockback resistance and it always
    // arrives as a timed buff, so the whole value is also the buff's contribution.
    const int32_t stance_percent =
        static_cast<int32_t>(stats_.get_stance() * 100);
    update_buffed_percent(DetailLabel::KNOCKBACK_RESISTANCE,
                          stance_percent,
                          stance_percent);
    detail_values_[DetailLabel::STATUS_RESISTANCE].change_text(
        std::to_string(static_cast<int32_t>(stats_.get_resistance())));
    // Speed and jump potions arrive as timed buffs on top of the base 100.
    update_buffed_percent(
        DetailLabel::SPEED,
        stats_.get_total(EquipStat::Id::SPEED),
        stats_.get_buffdelta(EquipStat::Id::SPEED),
        &stats_.get_buff_contributions(EquipStat::Id::SPEED));
    update_buffed_percent(
        DetailLabel::JUMP,
        stats_.get_total(EquipStat::Id::JUMP),
        stats_.get_buffdelta(EquipStat::Id::JUMP),
        &stats_.get_buff_contributions(EquipStat::Id::JUMP));
    // Weapon mastery comes from the equipped weapon's mastery skill; with no weapon of a matching
    // type nothing applies it and the counter stays at zero.
    detail_values_[DetailLabel::WEAPON_MASTERY].change_text(
        std::to_string(static_cast<int32_t>(stats_.get_mastery() * 100)) + "%");
}

void UIStatsInfo::update_stat(MapleStat::Id stat) {
    switch (stat) {
        case MapleStat::Id::JOB:
            main_values_[MainLabel::JOB].change_text(stats_.get_jobname());
            break;
        case MapleStat::Id::FAME:
            update_simple(MainLabel::FAME, MapleStat::Id::FAME);
            break;
        default: update_all_stats(); break;
    }
}

Button::State UIStatsInfo::button_pressed(uint16_t id) {
    const Player &player = Stage::get().get_player();

    switch (id) {
        case Buttons::BT_CLOSE: deactivate(); break;
        case Buttons::BT_STR: send_apup(MapleStat::Id::STR); break;
        case Buttons::BT_DEX: send_apup(MapleStat::Id::DEX); break;
        case Buttons::BT_INT: send_apup(MapleStat::Id::INT); break;
        case Buttons::BT_LUK: send_apup(MapleStat::Id::LUK); break;
        case Buttons::BT_AUTO: {
            uint16_t autostr = 0;
            uint16_t autodex = 0;
            uint16_t autoint = 0;
            uint16_t autoluk = 0;
            uint16_t nowap = stats_.get_stat(MapleStat::Id::AP);
            EquipStat::Id id = player.get_stats().get_job().get_primary(
                player.get_weapontype());

            switch (id) {
                case EquipStat::Id::STR: autostr = nowap; break;
                case EquipStat::Id::DEX: autodex = nowap; break;
                case EquipStat::Id::INT: autoint = nowap; break;
                case EquipStat::Id::LUK: autoluk = nowap; break;
            }

            std::string message = "AP 将按如下分配：\\r"
                                  "\\n力量 : +"
                                  + std::to_string(autostr) + "\\n敏捷 : +"
                                  + std::to_string(autodex) + "\\n智力 : +"
                                  + std::to_string(autoint) + "\\n运气 : +"
                                  + std::to_string(autoluk) + "\\r\\n";

            std::function<void(bool)> yesnohandler =
                [&, autostr, autodex, autoint, autoluk](bool yes) {
                    if (yes) {
                        if (autostr > 0) {
                            for (size_t i = 0; i < autostr; i++) {
                                send_apup(MapleStat::Id::STR);
                            }
                        }

                        if (autodex > 0) {
                            for (size_t i = 0; i < autodex; i++) {
                                send_apup(MapleStat::Id::DEX);
                            }
                        }

                        if (autoint > 0) {
                            for (size_t i = 0; i < autoint; i++) {
                                send_apup(MapleStat::Id::INT);
                            }
                        }

                        if (autoluk > 0) {
                            for (size_t i = 0; i < autoluk; i++) {
                                send_apup(MapleStat::Id::LUK);
                            }
                        }
                    }
                };

            UI::get().emplace<UIYesNo>(message,
                                       yesnohandler,
                                       Text::Alignment::LEFT);
        } break;
        default: break;
    }

    return Button::State::NORMAL;
}

void UIStatsInfo::send_apup(MapleStat::Id stat) const {
    fn_spend_ap(stat);
    UI::get().disable();
}

void UIStatsInfo::update_ap() {
    bool nowap = stats_.get_stat(MapleStat::Id::AP) > 0;
    Button::State newstate =
        nowap ? Button::State::NORMAL : Button::State::DISABLED;

    for (int i = Buttons::BT_STR; i <= Buttons::BT_AUTO; i++) {
        buttons_[i]->set_state(newstate);
    }

    has_ap_ = nowap;
}

void UIStatsInfo::update_simple(MainLabel label, MapleStat::Id stat) {
    main_values_[label].change_text(std::to_string(stats_.get_stat(stat)));
}

void UIStatsInfo::update_basevstotal(MainLabel label,
                                     MapleStat::Id bstat,
                                     EquipStat::Id tstat) {
    int32_t base = stats_.get_stat(bstat);
    int32_t total = stats_.get_total(tstat);
    int32_t delta = total - base;

    std::string stattext = std::to_string(total);

    if (delta) {
        stattext += " (" + std::to_string(base);

        if (delta > 0) {
            stattext += "+" + std::to_string(delta);
        } else if (delta < 0) {
            stattext += "-" + std::to_string(-delta);
        }

        stattext += ")";
    }

    main_values_[label].change_text(stattext);
}

namespace {
std::string format_buff_contributions(const std::vector<int32_t> &contributions,
                                      const char *suffix = "") {
    std::string text = "(";

    for (size_t i = 0; i < contributions.size(); i++) {
        if (i > 0) {
            text += " ";
        }

        const int32_t value = contributions[i];
        if (value >= 0) {
            text += "+";
        }

        text += std::to_string(value);
        text += suffix;
    }

    text += ")";
    return text;
}
}  // namespace

void UIStatsInfo::update_buffed(DetailLabel label, EquipStat::Id stat) {
    int32_t total = stats_.get_total(stat);
    int32_t delta = stats_.get_buffdelta(stat);
    const auto &contributions = stats_.get_buff_contributions(stat);

    std::string stattext = std::to_string(total);
    Color::Name color = Color::Name::EMPEROR;

    if (!contributions.empty()) {
        stattext += format_buff_contributions(contributions);

        if (delta > 0) {
            color = Color::Name::RED;
        } else if (delta < 0) {
            color = Color::Name::BLUE;
        }
    }

    detail_values_[label].change_text(stattext);
    // Recalculated rows keep their previous color otherwise, so a buff that has just expired would
    // leave the row red.
    detail_values_[label].change_color(color);
}

void UIStatsInfo::update_buffed_percent(DetailLabel label,
                                        int32_t value,
                                        int32_t delta,
                                        const std::vector<int32_t> *contributions) {
    std::string stattext = std::to_string(value) + "%";
    Color::Name color = Color::Name::EMPEROR;

    if (contributions != nullptr && !contributions->empty()) {
        stattext += format_buff_contributions(*contributions, "%");

        if (delta > 0) {
            color = Color::Name::RED;
        } else if (delta < 0) {
            color = Color::Name::BLUE;
        }
    } else if (delta) {
        stattext += format_buff_contributions({ delta }, "%");

        if (delta > 0) {
            color = Color::Name::RED;
        } else {
            color = Color::Name::BLUE;
        }
    }

    detail_values_[label].change_text(stattext);
    detail_values_[label].change_color(color);
}
}  // namespace ms
