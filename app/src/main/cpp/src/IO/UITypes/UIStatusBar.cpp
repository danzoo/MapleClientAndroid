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
#include "UIStatusBar.h"

#include <algorithm>
#include <imgwz/wz.hpp>

#include "../../Audio/Audio.h"
#include "../../Character/EnergyCharge.h"
#include "../../Character/ExpTable.h"
#include "../../Character/Job.h"
#include "../../Character/Player.h"
#include "../../Character/SkillId.h"
#include "../../Gameplay/Stage.h"
#include "../Components/MapleButton.h"
#include "../UI.h"
#include "../Window.h"
#include "UIChannel.h"
#include "UICharInfo.h"
#include "UIChat.h"
#include "UIEquipInventory.h"
#include "UIEvent.h"
#include "UIItemInventory.h"
#include "UIOptionMenu.h"
#include "UIQuestLog.h"
#include "UIQuit.h"
#include "UISkillBook.h"
#include "UIStatsInfo.h"
#include "UISystemButton.h"
#include "UIUserList.h"
#include "UIWorldSelect.h"

namespace ms {

namespace {
    // The quit art's canvas sits two rows below the top of the setting strip; lifting it by two
    // rows lets it follow the option entry once the two binding-page entries are gone.
    constexpr Point<int16_t> kSettingQuitOffset(0, -56);
}

UIStatusBar::UIStatusBar(const CharStats &st, uint8_t channel_count) :
    stats_(st),
    notice_balloon_(160),
    channel_count_(channel_count) {
    quickslot_active_ = false;
    quickslot_adj_ = Point<int16_t>(QUICKSLOT_MAX_, 0);
    VWIDTH_ = Constants::Constants::get().get_viewwidth();
    UIWIDTH_ = Constants::Constants::get().get_ui_viewwidth();
    UIHEIGHT_ = Constants::Constants::get().get_ui_viewheight();

    menu_active_ = false;
    setting_active_ = false;
    community_active_ = false;
    character_active_ = false;
    event_active_ = false;

    std::string stat = "status";

    if (VWIDTH_ == 800) {
        stat += "800";
    }

    img::node mainBar = img::wz::ui["StatusBar3.img"]["mainBar"];
    img::node status = mainBar[stat];
    img::node EXPBar = mainBar["EXPBar"];
    img::node EXPBarRes = EXPBar[VWIDTH_];
    img::node menu = mainBar["menu"];
    img::node quickSlot = mainBar["quickSlot"];
    img::node submenu = mainBar["submenu"];

    exp_pos_ = Point<int16_t>(0, 87);

    sprites_.emplace_back(
        EXPBar["backgrnd"],
        DrawArgument(Point<int16_t>(0, 87), Point<int16_t>(UIWIDTH_, 0)));
    sprites_.emplace_back(EXPBarRes["layer:back"], exp_pos_);

    int16_t exp_max = UIWIDTH_ - 16;

    exp_bar_ = Gauge(Gauge::Type::GAME,
                     EXPBarRes.resolve("layer:gauge"),
                     EXPBarRes.resolve("layer:cover"),
                     EXPBar.resolve("layer:effect"),
                     exp_max,
                     0.0f);

    int16_t pos_adj = 0;

    if (VWIDTH_ == 1280) {
        pos_adj = 87;
    } else if (VWIDTH_ == 1366) {
        pos_adj = 171;
    } else if (VWIDTH_ == 1920) {
        pos_adj = 448;
    }

    if (VWIDTH_ == 1024) {
        quickslot_min_ = 1;
    } else {
        quickslot_min_ = 0;
    }

    // The meters are placed from the left of the bar but reach its right edge, so on the
    // interface's narrower screen the whole cluster has to move left by the difference between the
    // two. The nudges above are the art's own spacing and stay untouched.
    pos_adj += UIWIDTH_ - VWIDTH_;

    if (VWIDTH_ == 800) {
        hpmp_pos_ = Point<int16_t>(412 + pos_adj, 40);
        hpset_pos_ = Point<int16_t>(530 + pos_adj, 70);
        mpset_pos_ = Point<int16_t>(528 + pos_adj, 86);
        statset_pos_ = Point<int16_t>(427 + pos_adj, 111);
        levelset_pos_ = Point<int16_t>(461 + pos_adj, 48);
        namelabel_pos_ = Point<int16_t>(487 + pos_adj, 40);
        quickslot_pos_ = Point<int16_t>(579 + pos_adj, 0);

        // Menu
        menu_pos_ = Point<int16_t>(647 + pos_adj, -280);
        setting_pos_ = menu_pos_ + Point<int16_t>(0, 168);
        community_pos_ = menu_pos_ + Point<int16_t>(-26, 196);
        character_pos_ = menu_pos_ + Point<int16_t>(-61, 168);
        event_pos_ = menu_pos_ + Point<int16_t>(-94, 252);
    } else {
        hpmp_pos_ = Point<int16_t>(416 + pos_adj, 40);
        hpset_pos_ = Point<int16_t>(550 + pos_adj, 70);
        mpset_pos_ = Point<int16_t>(546 + pos_adj, 86);
        statset_pos_ = Point<int16_t>(539 + pos_adj, 111);
        levelset_pos_ = Point<int16_t>(465 + pos_adj, 48);
        namelabel_pos_ = Point<int16_t>(493 + pos_adj, 40);
        quickslot_pos_ = Point<int16_t>(628 + pos_adj, 37);

        // Menu
        menu_pos_ = Point<int16_t>(685 + pos_adj, -280);
        setting_pos_ = menu_pos_ + Point<int16_t>(0, 168);
        community_pos_ = menu_pos_ + Point<int16_t>(-26, 196);
        character_pos_ = menu_pos_ + Point<int16_t>(-61, 168);
        event_pos_ = menu_pos_ + Point<int16_t>(-94, 252);
    }

    if (VWIDTH_ == 1280) {
        statset_pos_ = Point<int16_t>(580 + pos_adj, 111);
        quickslot_pos_ = Point<int16_t>(622 + pos_adj, 37);

        // Menu
        menu_pos_ += Point<int16_t>(-7, 0);
        setting_pos_ += Point<int16_t>(-7, 0);
        community_pos_ += Point<int16_t>(-7, 0);
        character_pos_ += Point<int16_t>(-7, 0);
        event_pos_ += Point<int16_t>(-7, 0);
    } else if (VWIDTH_ == 1366) {
        quickslot_pos_ = Point<int16_t>(623 + pos_adj, 37);

        // Menu
        menu_pos_ += Point<int16_t>(-5, 0);
        setting_pos_ += Point<int16_t>(-5, 0);
        community_pos_ += Point<int16_t>(-5, 0);
        character_pos_ += Point<int16_t>(-5, 0);
        event_pos_ += Point<int16_t>(-5, 0);
    } else if (VWIDTH_ == 1920) {
        quickslot_pos_ = Point<int16_t>(900 + pos_adj, 37);

        // Menu
        menu_pos_ += Point<int16_t>(272, 0);
        setting_pos_ += Point<int16_t>(272, 0);
        community_pos_ += Point<int16_t>(272, 0);
        character_pos_ += Point<int16_t>(272, 0);
        event_pos_ += Point<int16_t>(272, 0);
    }

    // 能量获得 (5110001) gauge sits directly above the HP/MP frame, left edges
    // aligned: the 204px/174px cover art's top-left is hpmp_pos_ - (2, 0).
    energy_bar_pos_ = Point<int16_t>(
        static_cast<int16_t>(hpmp_pos_.x() - 2),
        static_cast<int16_t>(hpmp_pos_.y() - 12));
    energy_gain_pos_ = Point<int16_t>(
        static_cast<int16_t>(energy_bar_pos_.x() + 82 + 5),
        static_cast<int16_t>(energy_bar_pos_.y() - 8));
    energy_gain_label_ = OutlinedText(Text::Font::A11B,
                                      Text::Alignment::LEFT,
                                      Color::Name::MALIBU,
                                      Color::Name::BLACK);

    hpmp_sprites_.emplace_back(status["backgrnd"],
                               hpmp_pos_ - Point<int16_t>(1, 0));
    hpmp_sprites_.emplace_back(status["layer:cover"],
                               hpmp_pos_ - Point<int16_t>(1, 0));

    if (VWIDTH_ == 800) {
        hpmp_sprites_.emplace_back(status["layer:Lv"], hpmp_pos_);
    } else {
        hpmp_sprites_.emplace_back(status["layer:Lv"],
                                   hpmp_pos_ - Point<int16_t>(1, 0));
    }

    int16_t hpmp_max = 139;

    if (VWIDTH_ > 800) {
        hpmp_max += 30;
    }

    hp_bar_ = Gauge(Gauge::Type::GAME,
                    status.resolve("gauge/hp/layer:0"),
                    hpmp_max,
                    0.0f);
    mp_bar_ = Gauge(Gauge::Type::GAME,
                    status.resolve("gauge/mp/layer:0"),
                    hpmp_max,
                    0.0f);

    stat_set_ = Charset(EXPBar["number"], Charset::Alignment::RIGHT);
    hpmp_set_ = Charset(status["gauge"]["number"], Charset::Alignment::RIGHT);
    level_set_ = Charset(status["lvNumber"], Charset::Alignment::LEFT);

    name_label_ = OutlinedText(Text::Font::A13M,
                               Text::Alignment::LEFT,
                               Color::Name::GALLERY,
                               Color::Name::TUNA);

    job_label_ = Text(Text::Font::A11M,
                      Text::Alignment::RIGHT,
                      Color::Name::GALLERY);

    quickslot_[0] = quickSlot["backgrnd"];
    quickslot_[1] = quickSlot["layer:cover"];

    Point<int16_t> buttonPos = Point<int16_t>(591 + pos_adj, 73);

    if (VWIDTH_ == 1024) {
        buttonPos += Point<int16_t>(38, 0);
    } else if (VWIDTH_ == 1280) {
        buttonPos += Point<int16_t>(31, 0);
    } else if (VWIDTH_ == 1366) {
        buttonPos += Point<int16_t>(33, 0);
    } else if (VWIDTH_ == 1920) {
        buttonPos += Point<int16_t>(310, 0);
    }

    // Three buttons remain after the calendar and gear entries were removed; keep the original
    // 35px pitch and pack them left against where the row used to start. The submenu anchors
    // above are offset by the same 35px so each popup stays over its button.
    menu_button_pos_ = buttonPos + Point<int16_t>(-70, 0);

    buttons_[Buttons::BT_CHARACTER] =
        std::make_unique<MapleButton>(menu["button:Character"], menu_button_pos_);
    buttons_[Buttons::BT_COMMUNITY] =
        std::make_unique<MapleButton>(menu["button:Community"], menu_button_pos_);
    buttons_[Buttons::BT_SYSTEM_BUTTONS] =
        std::make_unique<MapleButton>(menu["button:Menu"],
                                      menu_button_pos_ + Point<int16_t>(-35, 0));

    if (quickslot_active_ && VWIDTH_ > 800) {
        buttons_[Buttons::BT_CHARACTER]->set_active(false);
        buttons_[Buttons::BT_COMMUNITY]->set_active(false);
        buttons_[Buttons::BT_SYSTEM_BUTTONS]->set_active(false);
    }

    std::string fold = "button:Fold";
    std::string extend = "button:Extend";

    if (VWIDTH_ == 800) {
        fold += "800";
        extend += "800";
    }

    if (VWIDTH_ == 1366) {
        quickslot_qs_adj_ = Point<int16_t>(213, 0);
    } else {
        quickslot_qs_adj_ = Point<int16_t>(211, 0);
    }

    if (VWIDTH_ == 800) {
        Point<int16_t> quickslot_qs = Point<int16_t>(579 + pos_adj, 0);

        buttons_[Buttons::BT_FOLD_QS] =
            std::make_unique<MapleButton>(quickSlot[fold], quickslot_qs);
        buttons_[Buttons::BT_EXTEND_QS] =
            std::make_unique<MapleButton>(quickSlot[extend],
                                          quickslot_qs + quickslot_qs_adj_);
    } else if (VWIDTH_ == 1024) {
        Point<int16_t> quickslot_qs = Point<int16_t>(627 + pos_adj, 37);

        buttons_[Buttons::BT_FOLD_QS] =
            std::make_unique<MapleButton>(quickSlot[fold], quickslot_qs);
        buttons_[Buttons::BT_EXTEND_QS] =
            std::make_unique<MapleButton>(quickSlot[extend],
                                          quickslot_qs + quickslot_qs_adj_);
    } else if (VWIDTH_ == 1280) {
        Point<int16_t> quickslot_qs = Point<int16_t>(621 + pos_adj, 37);

        buttons_[Buttons::BT_FOLD_QS] =
            std::make_unique<MapleButton>(quickSlot[fold], quickslot_qs);
        buttons_[Buttons::BT_EXTEND_QS] =
            std::make_unique<MapleButton>(quickSlot[extend],
                                          quickslot_qs + quickslot_qs_adj_);
    } else if (VWIDTH_ == 1366) {
        Point<int16_t> quickslot_qs = Point<int16_t>(623 + pos_adj, 37);

        buttons_[Buttons::BT_FOLD_QS] =
            std::make_unique<MapleButton>(quickSlot[fold], quickslot_qs);
        buttons_[Buttons::BT_EXTEND_QS] =
            std::make_unique<MapleButton>(quickSlot[extend],
                                          quickslot_qs + quickslot_qs_adj_);
    } else if (VWIDTH_ == 1920) {
        Point<int16_t> quickslot_qs = Point<int16_t>(900 + pos_adj, 37);

        buttons_[Buttons::BT_FOLD_QS] =
            std::make_unique<MapleButton>(quickSlot[fold], quickslot_qs);
        buttons_[Buttons::BT_EXTEND_QS] =
            std::make_unique<MapleButton>(quickSlot[extend],
                                          quickslot_qs + quickslot_qs_adj_);
    }

    if (quickslot_active_) {
        buttons_[Buttons::BT_EXTEND_QS]->set_active(false);
    } else {
        buttons_[Buttons::BT_FOLD_QS]->set_active(false);
    }

    // The strip is drawn QUICKSLOT_MAX_ further right while folded. Shift the meters and the three
    // menu buttons by that same gap minus the buttons' own width, so in the folded state the row
    // ends flush against the strip's left edge; as the strip opens, status_shift() hands the same
    // distance back to the panel so the strip pushes it left again.
    const int16_t art_adj = (VWIDTH_ > 800 && VWIDTH_ < 1366) ? -1 : 0;
    int16_t cluster_right = 0;
    for (uint16_t id :
         { Buttons::BT_CHARACTER, Buttons::BT_COMMUNITY, Buttons::BT_SYSTEM_BUTTONS }) {
        const Rectangle<int16_t> bounds = buttons_[id]->bounds(Point<int16_t>());
        cluster_right = std::max(cluster_right, bounds.get_right_bottom().x());
    }

    status_shift_max_ = static_cast<int16_t>(
        quickslot_pos_.x() + art_adj + QUICKSLOT_MAX_ - 2 - cluster_right);

    if (status_shift_max_ < 0) {
        status_shift_max_ = 0;
    }

    apply_status_button_positions();

#pragma region Menu
    menu_background_[0] = submenu["backgrnd"]["0"];
    menu_background_[1] = submenu["backgrnd"]["1"];
    menu_background_[2] = submenu["backgrnd"]["2"];

    buttons_[Buttons::BT_MENU_ACHIEVEMENT] =
        std::make_unique<MapleButton>(submenu["menu"]["button:achievement"],
                                      menu_pos_);
    buttons_[Buttons::BT_MENU_AUCTION] =
        std::make_unique<MapleButton>(submenu["menu"]["button:auction"],
                                      menu_pos_);
    buttons_[Buttons::BT_MENU_BATTLE] =
        std::make_unique<MapleButton>(submenu["menu"]["button:battleStats"],
                                      menu_pos_);
    buttons_[Buttons::BT_MENU_CLAIM] =
        std::make_unique<MapleButton>(submenu["menu"]["button:Claim"],
                                      menu_pos_);
    buttons_[Buttons::BT_MENU_FISHING] =
        std::make_unique<MapleButton>(submenu["menu"]["button:Fishing"],
                                      menu_pos_ + Point<int16_t>(3, 1));
    buttons_[Buttons::BT_MENU_HELP] =
        std::make_unique<MapleButton>(submenu["menu"]["button:Help"],
                                      menu_pos_);
    buttons_[Buttons::BT_MENU_MEDAL] =
        std::make_unique<MapleButton>(submenu["menu"]["button:medal"],
                                      menu_pos_);
    buttons_[Buttons::BT_MENU_MONSTER_COLLECTION] =
        std::make_unique<MapleButton>(
            submenu["menu"]["button:monsterCollection"],
            menu_pos_);
    buttons_[Buttons::BT_MENU_MONSTER_LIFE] =
        std::make_unique<MapleButton>(submenu["menu"]["button:monsterLife"],
                                      menu_pos_);
    buttons_[Buttons::BT_MENU_QUEST] =
        std::make_unique<MapleButton>(submenu["menu"]["button:quest"],
                                      menu_pos_);
    buttons_[Buttons::BT_MENU_UNION] =
        std::make_unique<MapleButton>(submenu["menu"]["button:union"],
                                      menu_pos_);

    buttons_[Buttons::BT_SETTING_CHANNEL] =
        std::make_unique<MapleButton>(submenu["setting"]["button:channel"],
                                      setting_pos_);
    buttons_[Buttons::BT_SETTING_QUIT] =
        std::make_unique<MapleButton>(submenu["setting"]["button:GameQuit"],
                                      setting_pos_ + kSettingQuitOffset);
    buttons_[Buttons::BT_SETTING_OPTION] =
        std::make_unique<MapleButton>(submenu["setting"]["button:option"],
                                      setting_pos_);

    buttons_[Buttons::BT_COMMUNITY_PARTY] =
        std::make_unique<MapleButton>(submenu["community"]["button:bossParty"],
                                      community_pos_);
    buttons_[Buttons::BT_COMMUNITY_FRIENDS] =
        std::make_unique<MapleButton>(submenu["community"]["button:friends"],
                                      community_pos_);
    buttons_[Buttons::BT_COMMUNITY_GUILD] =
        std::make_unique<MapleButton>(submenu["community"]["button:guild"],
                                      community_pos_);
    buttons_[Buttons::BT_COMMUNITY_MAPLECHAT] =
        std::make_unique<MapleButton>(submenu["community"]["button:mapleChat"],
                                      community_pos_);

    buttons_[Buttons::BT_CHARACTER_INFO] =
        std::make_unique<MapleButton>(submenu["character"]["button:character"],
                                      character_pos_);
    buttons_[Buttons::BT_CHARACTER_EQUIP] =
        std::make_unique<MapleButton>(submenu["character"]["button:Equip"],
                                      character_pos_);
    buttons_[Buttons::BT_CHARACTER_ITEM] =
        std::make_unique<MapleButton>(submenu["character"]["button:Item"],
                                      character_pos_);
    buttons_[Buttons::BT_CHARACTER_SKILL] =
        std::make_unique<MapleButton>(submenu["character"]["button:Skill"],
                                      character_pos_);
    buttons_[Buttons::BT_CHARACTER_STAT] =
        std::make_unique<MapleButton>(submenu["character"]["button:Stat"],
                                      character_pos_);

    buttons_[Buttons::BT_EVENT_DAILY] =
        std::make_unique<MapleButton>(submenu["event"]["button:dailyGift"],
                                      event_pos_);
    buttons_[Buttons::BT_EVENT_SCHEDULE] =
        std::make_unique<MapleButton>(submenu["event"]["button:schedule"],
                                      event_pos_);

    for (size_t i = Buttons::BT_MENU_QUEST; i <= Buttons::BT_EVENT_DAILY; i++) {
        buttons_[i]->set_active(false);
    }

    menu_title_[0] = submenu["title"]["character"];
    menu_title_[1] = submenu["title"]["community"];
    menu_title_[2] = submenu["title"]["event"];
    menu_title_[3] = submenu["title"]["menu"];
    menu_title_[4] = submenu["title"]["setting"];
#pragma endregion

    // Both anchors are edges of the screen the interface is laid out on - the bar against its
    // bottom, the meters against its right - while how far in from those edges the art reaches is
    // the art's own size, so it stays as authored.
    if (VWIDTH_ == 800) {
        position_ = Point<int16_t>(0, UIHEIGHT_ - 120);
        position_x_ = UIWIDTH_ - 390;
        position_y_ = position_.y();
        dimension_ = Point<int16_t>(390, 140);
    } else if (VWIDTH_ == 1024) {
        position_ = Point<int16_t>(0, UIHEIGHT_ - 120);
        position_x_ = UIWIDTH_ - 614;
        position_y_ = position_.y() + 42;
        dimension_ = Point<int16_t>(614, 75);
    } else if (VWIDTH_ == 1280) {
        position_ = Point<int16_t>(0, UIHEIGHT_ - 120);
        position_x_ = UIWIDTH_ - 780;
        position_y_ = position_.y() + 42;
        dimension_ = Point<int16_t>(780, 75);
    } else if (VWIDTH_ == 1366) {
        position_ = Point<int16_t>(0, UIHEIGHT_ - 120);
        position_x_ = UIWIDTH_ - 781;
        position_y_ = position_.y() + 42;
        dimension_ = Point<int16_t>(781, 75);
    } else if (VWIDTH_ == 1920) {
        position_ = Point<int16_t>(0, UIHEIGHT_ - 120);
        position_x_ = UIWIDTH_ - 1060;
        position_y_ = position_.y() + 40;
        dimension_ = Point<int16_t>(1060, 80);
    }
}

void UIStatusBar::draw(float alpha) const {
    UIElement::draw_sprites(alpha);

    const Point<int16_t> shift = status_shift();

    buttons_.at(Buttons::BT_CHARACTER)->draw(position_);
    buttons_.at(Buttons::BT_COMMUNITY)->draw(position_);
    buttons_.at(Buttons::BT_SYSTEM_BUTTONS)->draw(position_);

    hpmp_sprites_[0].draw(position_ + shift, alpha);

    exp_bar_.draw(position_ + exp_pos_);
    hp_bar_.draw(position_ + hpmp_pos_ + shift);
    mp_bar_.draw(position_ + hpmp_pos_ + shift);

    hpmp_sprites_[1].draw(position_ + shift, alpha);
    hpmp_sprites_[2].draw(position_ + shift, alpha);

    const Player &player = Stage::get().get_player();

    if (player.get_energy_bar_alpha() > 0.0f) {
        player.draw_energy_bar(position_ + energy_bar_pos_ + shift, alpha);
    }
    if (energy_gain_shown_ > 0) {
        energy_gain_label_.draw(position_ + energy_gain_pos_ + shift,
                                player.get_energy_gain_alpha());
    }

    int16_t level = stats_.get_stat(MapleStat::Id::LEVEL);
    int16_t hp = stats_.get_stat(MapleStat::Id::HP);
    int16_t mp = stats_.get_stat(MapleStat::Id::MP);
    int32_t maxhp = stats_.get_total(EquipStat::Id::HP);
    int32_t maxmp = stats_.get_total(EquipStat::Id::MP);
    int64_t exp = stats_.get_exp();

    std::string expstring = std::to_string(100 * getexppercent());

    stat_set_.draw(std::to_string(exp) + "["
                       + expstring.substr(0, expstring.find('.') + 3) + "%]",
                   position_ + statset_pos_);

    hpmp_set_.draw("[" + std::to_string(hp) + "/" + std::to_string(maxhp) + "]",
                   position_ + hpset_pos_ + shift);

    hpmp_set_.draw("[" + std::to_string(mp) + "/" + std::to_string(maxmp) + "]",
                   position_ + mpset_pos_ + shift);

    level_set_.draw(std::to_string(level), position_ + levelset_pos_ + shift);

    name_label_.draw(position_ + namelabel_pos_ + shift);

    // The header's free slot runs from the name to the plate's right inner edge. A job name that
    // would run into the name is dropped rather than drawn over it.
    const int16_t job_right = hpmp_pos_.x() + 197;
    const int16_t job_room =
        job_right - (namelabel_pos_.x() + name_label_.width() + 4);
    if (job_label_.width() > 0 && job_label_.width() <= job_room) {
        job_label_.draw(position_
                        + shift
                        + Point<int16_t>(job_right, namelabel_pos_.y() + 2));
    }

    buttons_.at(Buttons::BT_FOLD_QS)->draw(position_ + quickslot_adj_);
    buttons_.at(Buttons::BT_EXTEND_QS)
        ->draw(position_ + quickslot_adj_ - quickslot_qs_adj_);

    quickslot_[0].draw(quickslot_art_pos());
    quickslot_[1].draw(quickslot_art_pos());

    for (int16_t slot = 0; slot < QuickSlots::LENGTH; ++slot) {
        if (const Icon *icon = quickslot_icons_[slot].get()) {
            icon->draw(quickslot_cell(slot));
        }
    }

    if (notice_balloon_.is_active()) {
        const Point<int16_t> anchor =
            position_ + hpmp_pos_ + shift + Point<int16_t>(196, -14);
        notice_balloon_.draw(anchor);
    }

#pragma region Menu
    Point<int16_t> pos_adj = Point<int16_t>(0, 0);

    if (quickslot_active_) {
        if (VWIDTH_ == 800) {
            pos_adj += Point<int16_t>(0, -73);
        } else {
            pos_adj += Point<int16_t>(0, -31);
        }
    }

    Point<int16_t> pos;
    uint8_t button_count = 0;
    uint8_t menutitle_index = 0;

    if (character_active_) {
        pos = character_pos_;
        button_count = 5;
        menutitle_index = 0;
    } else if (community_active_) {
        pos = community_pos_;
        button_count = 4;
        menutitle_index = 1;
    } else if (event_active_) {
        pos = event_pos_;
        button_count = 2;
        menutitle_index = 2;
    } else if (menu_active_) {
        pos = menu_pos_;
        button_count = 11;
        menutitle_index = 3;
    } else if (setting_active_) {
        pos = setting_pos_;
        button_count = 3;
        menutitle_index = 4;
    } else {
        return;
    }

    Point<int16_t> mid_pos = Point<int16_t>(0, 29);

    uint16_t end_y = std::floor(28.2 * button_count);

    if (menu_active_) {
        end_y -= 1;
    }

    uint16_t mid_y = end_y - mid_pos.y();

    menu_background_[0].draw(position_ + pos + pos_adj + shift);
    menu_background_[1].draw(DrawArgument(position_ + pos + pos_adj + shift)
                             + DrawArgument(mid_pos, Point<int16_t>(0, mid_y)));
    menu_background_[2].draw(position_ + pos + pos_adj + shift
                             + Point<int16_t>(0, end_y));

    menu_title_[menutitle_index].draw(position_ + pos + pos_adj + shift);

    for (size_t i = Buttons::BT_MENU_QUEST; i <= Buttons::BT_EVENT_DAILY; i++) {
        buttons_.at(i)->draw(position_);
    }
#pragma endregion
}

void UIStatusBar::update() {
    UIElement::update();

    notice_balloon_.update();

    const int32_t energy_gain =
        Stage::get().get_player().get_energy_gain_hint();
    if (energy_gain != energy_gain_shown_) {
        energy_gain_shown_ = energy_gain;
        if (energy_gain > 0) {
            energy_gain_label_.change_text("+" + std::to_string(energy_gain));
        }
    }

    for (auto sprite : hpmp_sprites_) {
        sprite.update();
    }

    exp_bar_.update(getexppercent());
    hp_bar_.update(gethppercent());
    mp_bar_.update(getmppercent());

    name_label_.change_text(stats_.get_name());
    job_label_.change_text(Job(stats_.get_stat(MapleStat::Id::JOB)).get_name());

    refresh_quickslots();

    Point<int16_t> pos_adj = get_quickslot_pos();

    if (quickslot_active_) {
        if (quickslot_adj_.x() > quickslot_min_) {
            int16_t new_x = quickslot_adj_.x() - Constants::TIMESTEP;

            if (new_x < quickslot_min_) {
                quickslot_adj_.set_x(quickslot_min_);
            } else {
                quickslot_adj_.shift_x(-Constants::TIMESTEP);
            }
        }
    } else {
        if (quickslot_adj_.x() < QUICKSLOT_MAX_) {
            int16_t new_x = quickslot_adj_.x() + Constants::TIMESTEP;

            if (new_x > QUICKSLOT_MAX_) {
                quickslot_adj_.set_x(QUICKSLOT_MAX_);
            } else {
                quickslot_adj_.shift_x(Constants::TIMESTEP);
            }
        }
    }

    apply_status_button_positions();

    const Point<int16_t> shift = status_shift();

    for (size_t i = Buttons::BT_MENU_QUEST; i <= Buttons::BT_MENU_CLAIM; i++) {
        Point<int16_t> menu_adj = Point<int16_t>(0, 0);

        if (i == Buttons::BT_MENU_FISHING) {
            menu_adj = Point<int16_t>(3, 1);
        }

        buttons_[i]->set_position(menu_pos_ + menu_adj + pos_adj + shift);
    }

    for (size_t i = Buttons::BT_SETTING_CHANNEL; i <= Buttons::BT_SETTING_QUIT;
         i++) {
        const Point<int16_t> button_adj =
            i == Buttons::BT_SETTING_QUIT ? kSettingQuitOffset
                                          : Point<int16_t>(0, 0);
        buttons_[i]->set_position(setting_pos_ + pos_adj + button_adj + shift);
    }

    for (size_t i = Buttons::BT_COMMUNITY_FRIENDS;
         i <= Buttons::BT_COMMUNITY_MAPLECHAT;
         i++) {
        buttons_[i]->set_position(community_pos_ + pos_adj + shift);
    }

    for (size_t i = Buttons::BT_CHARACTER_INFO; i <= Buttons::BT_CHARACTER_ITEM;
         i++) {
        buttons_[i]->set_position(character_pos_ + pos_adj + shift);
    }

    for (size_t i = Buttons::BT_EVENT_SCHEDULE; i <= Buttons::BT_EVENT_DAILY;
         i++) {
        buttons_[i]->set_position(event_pos_ + pos_adj + shift);
    }
}

Button::State UIStatusBar::button_pressed(uint16_t id) {
    switch (id) {
        case Buttons::BT_OPTIONS: toggle_setting(); break;
        case Buttons::BT_CHARACTER: toggle_character(); break;
        case Buttons::BT_COMMUNITY: toggle_community(); break;
        case Buttons::BT_EVENT: toggle_event(); break;
        case Buttons::BT_SYSTEM_BUTTONS: toggle_system_buttons(); break;
        case Buttons::BT_FOLD_QS: toggle_qs(false); break;
        case Buttons::BT_EXTEND_QS: toggle_qs(true); break;
        case Buttons::BT_MENU_QUEST:
            UI::get().emplace<UIQuestLog>(
                Stage::get().get_player().get_quests());

            remove_menus();
            break;
        case Buttons::BT_MENU_MEDAL:
        case Buttons::BT_MENU_UNION:
        case Buttons::BT_MENU_MONSTER_COLLECTION:
        case Buttons::BT_MENU_AUCTION:
        case Buttons::BT_MENU_MONSTER_LIFE:
        case Buttons::BT_MENU_BATTLE:
        case Buttons::BT_MENU_ACHIEVEMENT:
        case Buttons::BT_MENU_FISHING:
        case Buttons::BT_MENU_HELP:
        case Buttons::BT_MENU_CLAIM: remove_menus(); break;
        case Buttons::BT_SETTING_CHANNEL:
            UI::get().emplace<UIChannel>(
                Stage::get().get_player().get_world_id(),
                Stage::get().get_player().get_channel_id(),
                channel_count_);

            remove_menus();
            break;
        case Buttons::BT_SETTING_OPTION:
            UI::get().emplace<UIOptionMenu>();

            remove_menus();
            break;
        case Buttons::BT_SETTING_QUIT:
            UI::get().emplace<UIQuit>(stats_);

            remove_menus();
            break;
        case Buttons::BT_COMMUNITY_FRIENDS:
        case Buttons::BT_COMMUNITY_PARTY: {
            auto userlist = UI::get().get_element<UIUserList>();
            auto tab = (id == Buttons::BT_COMMUNITY_FRIENDS)
                           ? UIUserList::Tab::FRIEND
                           : UIUserList::Tab::PARTY;

            if (!userlist) {
                UI::get().emplace<UIUserList>(tab);
            } else {
                auto cur_tab = userlist->get().get_tab();
                auto is_active = userlist->get().is_active();

                if (cur_tab == tab) {
                    if (is_active) {
                        userlist->get().deactivate();
                    } else {
                        userlist->get().makeactive();
                    }
                } else {
                    if (!is_active) {
                        userlist->get().makeactive();
                    }

                    userlist->get().change_tab(tab);
                }
            }

            remove_menus();
        } break;
        case Buttons::BT_COMMUNITY_GUILD: remove_menus(); break;
        case Buttons::BT_COMMUNITY_MAPLECHAT:
            UI::get().emplace<UIChat>();

            remove_menus();
            break;
        case Buttons::BT_CHARACTER_INFO:
            UI::get().emplace<UICharInfo>(Stage::get().get_player().get_oid());

            remove_menus();
            break;
        case Buttons::BT_CHARACTER_STAT:
            UI::get().emplace<UIStatsInfo>(
                Stage::get().get_player().get_stats());

            remove_menus();
            break;
        case Buttons::BT_CHARACTER_SKILL:
            UI::get().emplace<UISkillBook>(
                Stage::get().get_player().get_stats(),
                Stage::get().get_player().get_skills());

            remove_menus();
            break;
        case Buttons::BT_CHARACTER_EQUIP:
            UI::get().emplace<UIEquipInventory>(
                Stage::get().get_player().get_inventory());

            remove_menus();
            break;
        case Buttons::BT_CHARACTER_ITEM:
            UI::get().emplace<UIItemInventory>(
                Stage::get().get_player().get_inventory());

            remove_menus();
            break;
        case Buttons::BT_EVENT_SCHEDULE:
            UI::get().emplace<UIEvent>();

            remove_menus();
            break;
        case Buttons::BT_EVENT_DAILY: remove_menus(); break;
    }

    return Button::State::NORMAL;
}

void UIStatusBar::send_key(int32_t keycode, bool pressed, bool escape) {
    if (pressed && keycode == KeyAction::Id::MAIN_MENU) {
        toggle_system_buttons();
        return;
    }

    if (pressed) {
        if (escape) {
            if (!menu_active_ && !setting_active_ && !community_active_
                && !character_active_ && !event_active_) {
                toggle_system_buttons();
            } else {
                remove_menus();
            }
        } else if (keycode == KeyAction::Id::RETURN) {
            for (size_t i = Buttons::BT_MENU_QUEST;
                 i <= Buttons::BT_EVENT_DAILY;
                 i++) {
                if (buttons_[i]->get_state() == Button::State::SELECTED) {
                    button_pressed(i);
                }
            }
        } else if (keycode == KeyAction::Id::UP
                   || keycode == KeyAction::Id::DOWN) {
            uint16_t min_id, max_id;

            if (menu_active_) {
                min_id = Buttons::BT_MENU_QUEST;
                max_id = Buttons::BT_MENU_CLAIM;
            } else if (setting_active_) {
                min_id = Buttons::BT_SETTING_CHANNEL;
                max_id = Buttons::BT_SETTING_QUIT;
            } else if (community_active_) {
                min_id = Buttons::BT_COMMUNITY_FRIENDS;
                max_id = Buttons::BT_COMMUNITY_MAPLECHAT;
            } else if (character_active_) {
                min_id = Buttons::BT_CHARACTER_INFO;
                max_id = Buttons::BT_CHARACTER_ITEM;
            } else if (event_active_) {
                min_id = Buttons::BT_EVENT_SCHEDULE;
                max_id = Buttons::BT_EVENT_DAILY;
            }

            uint16_t id = min_id;

            for (size_t i = min_id; i <= max_id; i++) {
                if (buttons_[i]->get_state() != Button::State::NORMAL) {
                    id = i;

                    buttons_[i]->set_state(Button::State::NORMAL);
                    break;
                }
            }

            if (keycode == KeyAction::Id::DOWN) {
                if (id < max_id) {
                    id++;
                } else {
                    id = min_id;
                }
            } else if (keycode == KeyAction::Id::UP) {
                if (id > min_id) {
                    id--;
                } else {
                    id = max_id;
                }
            }

            buttons_[id]->set_state(Button::State::SELECTED);
        }
    }
}

bool UIStatusBar::is_in_range(Point<int16_t> cursorpos) const {
    Point<int16_t> pos;
    Rectangle<int16_t> bounds;

    // A slot is part of the bar wherever it sits, including the top row, which reaches two pixels
    // above the box the meters are measured with.
    if (quickslot_by_position(cursorpos) >= 0) {
        return true;
    }

    if (!character_active_ && !community_active_ && !event_active_
        && !menu_active_ && !setting_active_) {
        pos = Point<int16_t>(position_x_, position_y_);
        bounds = Rectangle<int16_t>(pos, pos + dimension_);
    } else {
        uint8_t button_count = 0;

        if (character_active_) {
            pos = character_pos_;
            button_count = 5;
        } else if (community_active_) {
            pos = community_pos_;
            button_count = 4;
        } else if (event_active_) {
            pos = event_pos_;
            button_count = 2;
        } else if (menu_active_) {
            pos = menu_pos_;
            button_count = 11;
        } else if (setting_active_) {
            pos = setting_pos_;
            button_count = 3;
        }

        // The submenu is drawn at position_ + anchor + quickslot offset (see draw()), so the hit
        // area has to use the same base. The old abs(anchor.y()) + magic-constant formula placed
        // the box ~112px too low, leaving the top entries (stat/skill/info) outside it and dead
        // to the touch.
        Point<int16_t> pos_adj = get_quickslot_pos();
        pos = position_ + pos + pos_adj + status_shift();

        uint16_t end_y = std::floor(28.2 * button_count);

        bounds = Rectangle<int16_t>(pos, pos + Point<int16_t>(113, end_y + 35));
    }

    return bounds.contains(cursorpos);
}

UIElement::Type UIStatusBar::get_type() const {
    return TYPE;
}

void UIStatusBar::toggle_qs() {
    if (!menu_active_ && !setting_active_ && !community_active_
        && !character_active_ && !event_active_) {
        toggle_qs(!quickslot_active_);
    }
}

void UIStatusBar::toggle_qs(bool quick_slot_active) {
    if (quickslot_active_ == quick_slot_active) {
        return;
    }

    quickslot_active_ = quick_slot_active;
    buttons_[Buttons::BT_FOLD_QS]->set_active(quickslot_active_);
    buttons_[Buttons::BT_EXTEND_QS]->set_active(!quickslot_active_);

    if (VWIDTH_ > 800) {
        buttons_[Buttons::BT_CHARACTER]->set_active(!quickslot_active_);
        buttons_[Buttons::BT_COMMUNITY]->set_active(!quickslot_active_);
        buttons_[Buttons::BT_SYSTEM_BUTTONS]->set_active(!quickslot_active_);
    }
}

void UIStatusBar::toggle_menu() {
    remove_active_menu(MenuType::MENU);

    menu_active_ = !menu_active_;

    buttons_[Buttons::BT_MENU_ACHIEVEMENT]->set_active(menu_active_);
    buttons_[Buttons::BT_MENU_AUCTION]->set_active(menu_active_);
    buttons_[Buttons::BT_MENU_BATTLE]->set_active(menu_active_);
    buttons_[Buttons::BT_MENU_CLAIM]->set_active(menu_active_);
    buttons_[Buttons::BT_MENU_FISHING]->set_active(menu_active_);
    buttons_[Buttons::BT_MENU_HELP]->set_active(menu_active_);
    buttons_[Buttons::BT_MENU_MEDAL]->set_active(menu_active_);
    buttons_[Buttons::BT_MENU_MONSTER_COLLECTION]->set_active(menu_active_);
    buttons_[Buttons::BT_MENU_MONSTER_LIFE]->set_active(menu_active_);
    buttons_[Buttons::BT_MENU_QUEST]->set_active(menu_active_);
    buttons_[Buttons::BT_MENU_UNION]->set_active(menu_active_);

    if (menu_active_) {
        buttons_[Buttons::BT_MENU_QUEST]->set_state(Button::State::SELECTED);

        Sound(Sound::Name::DLG_NOTICE).play();
    }
}

void UIStatusBar::toggle_setting() {
    remove_active_menu(MenuType::SETTING);

    setting_active_ = !setting_active_;

    buttons_[Buttons::BT_SETTING_CHANNEL]->set_active(setting_active_);
    buttons_[Buttons::BT_SETTING_QUIT]->set_active(setting_active_);
    buttons_[Buttons::BT_SETTING_OPTION]->set_active(setting_active_);

    if (setting_active_) {
        buttons_[Buttons::BT_SETTING_CHANNEL]->set_state(
            Button::State::SELECTED);

        Sound(Sound::Name::DLG_NOTICE).play();
    }
}

void UIStatusBar::toggle_community() {
    remove_active_menu(MenuType::COMMUNITY);

    community_active_ = !community_active_;

    buttons_[Buttons::BT_COMMUNITY_PARTY]->set_active(community_active_);
    buttons_[Buttons::BT_COMMUNITY_FRIENDS]->set_active(community_active_);
    buttons_[Buttons::BT_COMMUNITY_GUILD]->set_active(community_active_);
    buttons_[Buttons::BT_COMMUNITY_MAPLECHAT]->set_active(community_active_);

    if (community_active_) {
        buttons_[Buttons::BT_COMMUNITY_FRIENDS]->set_state(
            Button::State::SELECTED);

        Sound(Sound::Name::DLG_NOTICE).play();
    }
}

void UIStatusBar::toggle_character() {
    remove_active_menu(MenuType::CHARACTER);

    character_active_ = !character_active_;

    buttons_[Buttons::BT_CHARACTER_INFO]->set_active(character_active_);
    buttons_[Buttons::BT_CHARACTER_EQUIP]->set_active(character_active_);
    buttons_[Buttons::BT_CHARACTER_ITEM]->set_active(character_active_);
    buttons_[Buttons::BT_CHARACTER_SKILL]->set_active(character_active_);
    buttons_[Buttons::BT_CHARACTER_STAT]->set_active(character_active_);

    if (character_active_) {
        buttons_[Buttons::BT_CHARACTER_INFO]->set_state(
            Button::State::SELECTED);

        Sound(Sound::Name::DLG_NOTICE).play();
    }
}

void UIStatusBar::toggle_event() {
    remove_active_menu(MenuType::EVENT);

    event_active_ = !event_active_;

    buttons_[Buttons::BT_EVENT_DAILY]->set_active(event_active_);
    buttons_[Buttons::BT_EVENT_SCHEDULE]->set_active(event_active_);

    if (event_active_) {
        buttons_[Buttons::BT_EVENT_SCHEDULE]->set_state(
            Button::State::SELECTED);

        Sound(Sound::Name::DLG_NOTICE).play();
    }
}

void UIStatusBar::toggle_system_buttons() {
    const bool created = !UI::get().get_element<UISystemButton>();

    UI::get().emplace<UISystemButton>();

    if (created) {
        Sound(Sound::Name::MENU_UP).play();
    }

    remove_menus();
}

void UIStatusBar::remove_menus() {
    if (menu_active_) {
        toggle_menu();
    } else if (setting_active_) {
        toggle_setting();
    } else if (community_active_) {
        toggle_community();
    } else if (character_active_) {
        toggle_character();
    } else if (event_active_) {
        toggle_event();
    }
}

void UIStatusBar::remove_active_menu(MenuType type) {
    for (size_t i = Buttons::BT_MENU_QUEST; i <= Buttons::BT_EVENT_DAILY; i++) {
        buttons_[i]->set_state(Button::State::NORMAL);
    }

    if (menu_active_ && type != MenuType::MENU) {
        toggle_menu();
    } else if (setting_active_ && type != MenuType::SETTING) {
        toggle_setting();
    } else if (community_active_ && type != MenuType::COMMUNITY) {
        toggle_community();
    } else if (character_active_ && type != MenuType::CHARACTER) {
        toggle_character();
    } else if (event_active_ && type != MenuType::EVENT) {
        toggle_event();
    }
}

Point<int16_t> UIStatusBar::get_quickslot_pos() const {
    if (quickslot_active_) {
        if (VWIDTH_ == 800) {
            return Point<int16_t>(0, -73);
        }
        return Point<int16_t>(0, -31);
    }

    return Point<int16_t>(0, 0);
}

Point<int16_t> UIStatusBar::status_shift() const {
    return Point<int16_t>(std::min(quickslot_adj_.x(), status_shift_max_), 0);
}

void UIStatusBar::apply_status_button_positions() {
    const Point<int16_t> shift = status_shift();

    buttons_[Buttons::BT_CHARACTER]->set_position(menu_button_pos_ + shift);
    buttons_[Buttons::BT_COMMUNITY]->set_position(menu_button_pos_ + shift);
    buttons_[Buttons::BT_SYSTEM_BUTTONS]
        ->set_position(menu_button_pos_ + Point<int16_t>(-35, 0) + shift);
}

Point<int16_t> UIStatusBar::quickslot_art_pos() const {
    Point<int16_t> pos = position_ + quickslot_pos_ + quickslot_adj_;

    if (VWIDTH_ > 800 && VWIDTH_ < 1366) {
        pos += Point<int16_t>(-1, 0);
    }

    return pos;
}

Point<int16_t> UIStatusBar::quickslot_cell(int16_t slot) const {
    const int16_t column = slot % Constants::QUICKSLOT_COLS;
    const int16_t row = slot / Constants::QUICKSLOT_COLS;

    return quickslot_art_pos() + Constants::QUICKSLOT_ART_ORIGIN
           + Point<int16_t>(column * Constants::QUICKSLOT_PITCH,
                            row * Constants::QUICKSLOT_PITCH);
}

int16_t UIStatusBar::quickslot_by_position(Point<int16_t> cursorpos) const {
    for (int16_t slot = 0; slot < QuickSlots::LENGTH; ++slot) {
        const Point<int16_t> cell = quickslot_cell(slot);
        // The whole pitch, not just the picture inside it: the 3px frame between two cells would
        // otherwise belong to no slot, and a drop landing on it would be swallowed.
        const Rectangle<int16_t> bounds(
            cell, cell + Point<int16_t>(Constants::QUICKSLOT_PITCH,
                                        Constants::QUICKSLOT_PITCH));

        if (bounds.contains(cursorpos)) {
            return slot;
        }
    }

    return -1;
}

bool UIStatusBar::over_quickslot(Point<int16_t> cursorpos) const {
    return quickslot_by_position(cursorpos) >= 0;
}

bool UIStatusBar::over_filled_quickslot(Point<int16_t> cursorpos) const {
    const int16_t slot = quickslot_by_position(cursorpos);

    return slot >= 0 && QuickSlots::at(slot).type != KeyType::Id::NONE;
}

void UIStatusBar::refresh_quickslots() {
    const Inventory &inventory = Stage::get().get_player().get_inventory();

    // A keymap saved before the one-item-one-slot rule can still hold the same consumable in two
    // cells, and it does not tell the bar so on its own; once this has cleared the extras it has
    // nothing left to do and stops sending anything.
    QuickSlots::prune_duplicate_items();

    for (int16_t slot = 0; slot < QuickSlots::LENGTH; ++slot) {
        const Keyboard::Mapping mapping = QuickSlots::at(slot);
        const int32_t skill_level =
            mapping.type == KeyType::Id::SKILL
                ? Stage::get().get_player().get_skills().get_level(mapping.action)
                : 0;

        if (mapping != quickslot_drawn_[slot] || skill_level != quickslot_skill_levels_[slot]) {
            quickslot_drawn_[slot] = mapping;
            quickslot_skill_levels_[slot] = skill_level;

            if (mapping.type == KeyType::Id::NONE) {
                quickslot_icons_[slot].reset();
            } else {
                quickslot_icons_[slot] = QuickSlots::create_icon(
                    mapping,
                    slot,
                    mapping.type == KeyType::Id::ITEM
                        ? inventory.get_total_item_count(mapping.action)
                        : -1);

                // Chairs never stack, so the quantity digits would only ever read "1".
                if (mapping.type == KeyType::Id::ITEM
                    && mapping.action / 10000 == 301) {
                    quickslot_icons_[slot]->set_show_count(false);
                }
            }
        }

        // The picture stays put while a stack is being eaten, so the number under it is the only
        // part that has to be followed.
        if (mapping.type == KeyType::Id::ITEM && quickslot_icons_[slot]) {
            quickslot_icons_[slot]->set_count(
                inventory.get_total_item_count(mapping.action));
        }
    }
}

Cursor::State UIStatusBar::grab_quickslot(int16_t slot,
                                         Point<int16_t> cursorpos) {
    Icon *icon = quickslot_icons_[slot].get();

    if (!icon) {
        return UIElement::send_cursor(true, cursorpos);
    }

    // The drag layer holds a reference to this icon rather than a copy, so it has to be the one the
    // bar keeps, and it stays grabbed until something takes it.
    icon->start_drag(cursorpos - quickslot_cell(slot));
    UI::get().drag_icon(icon);

    return Cursor::State::GRABBING;
}

bool UIStatusBar::send_icon(const Icon &icon, Point<int16_t> cursorpos) {
    const int16_t slot = quickslot_by_position(cursorpos);
    const std::optional<Keyboard::Mapping> mapping = icon.binding();

    if (slot < 0 || !mapping) {
        // Either not a cell, or something that has no binding to make (an piece of equipment, say).
        // The bar takes nothing and the gesture ends with the icon back where it came from, rather
        // than left stuck to the finger.
        return UIElement::send_icon(icon, cursorpos);
    }

    // Dragging a slot's icon onto another slot moves it, so the cell it came from gives it up.
    const int16_t from = icon.quick_slot();

    if (from < 0 && !icon.binding_drag_source()) {
        return true;
    }

    if (from < 0 && mapping->type == KeyType::Id::ACTION
        && (mapping->action == KeyAction::Id::UP
            || mapping->action == KeyAction::Id::DOWN
            || mapping->action == KeyAction::Id::LEFT
            || mapping->action == KeyAction::Id::RIGHT)) {
        return true;
    }

    if (from >= 0 && from != slot) {
        QuickSlots::commit(from, Keyboard::Mapping(KeyType::Id::NONE, 0));
    }

    QuickSlots::commit(slot, *mapping);

    return true;
}

Cursor::State UIStatusBar::send_cursor(bool clicked,
                                      Point<int16_t> cursorpos) {
    const int16_t slot = quickslot_by_position(cursorpos);

    if (slot >= 0) {
        const Keyboard::Mapping mapping = QuickSlots::at(slot);

        if (mapping.type != KeyType::Id::NONE) {
            if (!clicked) {
                // A filled slot is picked up by a hold only, whether or not a window that could
                // take the icon is open. CAN_GRAB lets the touch layer catch a long press that
                // stays completely still, without opting into the instant drag CAN_DRAG offers.
                return Cursor::State::CAN_GRAB;
            }

            if (Window::get().is_hold_press()) {
                return grab_quickslot(slot, cursorpos);
            }

            // A tap fires the slot's own key; direction keys stay down long enough to move a step.
            QuickSlots::tap(slot);

            return Cursor::State::CLICKING;
        }
    }

    // The system-button window answers a press with the window's own open/close sound rather
    // than the generic button click, the same single sound a quick-slot toggle of a window plays.
    uint16_t buttonid = 0;
    if (button_at(cursorpos, buttonid)
        && buttonid == Buttons::BT_SYSTEM_BUTTONS) {
        if (!clicked) {
            return Cursor::State::CAN_CLICK;
        }

        buttons_[buttonid]->set_state(button_pressed(buttonid));

        return Cursor::State::IDLE;
    }

    return UIElement::send_cursor(clicked, cursorpos);
}

bool UIStatusBar::is_menu_active() {
    return menu_active_ || setting_active_ || community_active_
           || character_active_ || event_active_;
}

void UIStatusBar::show_notice(const std::string &text) {
    Sound(Sound::Name::QUEST_ALERT).play();
    notice_balloon_.show(text);
}

float UIStatusBar::getexppercent() const {
    int16_t level = stats_.get_stat(MapleStat::Id::LEVEL);

    if (level >= ExpTable::LEVELCAP) {
        return 0.0f;
    }

    int64_t exp = stats_.get_exp();

    return static_cast<float>(static_cast<double>(exp)
                              / ExpTable::values[level]);
}

float UIStatusBar::gethppercent() const {
    int16_t hp = stats_.get_stat(MapleStat::Id::HP);
    int32_t maxhp = stats_.get_total(EquipStat::Id::HP);

    return static_cast<float>(hp) / maxhp;
}

float UIStatusBar::getmppercent() const {
    int16_t mp = stats_.get_stat(MapleStat::Id::MP);
    int32_t maxmp = stats_.get_total(EquipStat::Id::MP);

    return static_cast<float>(mp) / maxmp;
}
}  // namespace ms