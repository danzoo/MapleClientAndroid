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
#include "UIUserList.h"

#include <imgwz/wz.hpp>

#include "../../Character/Job.h"
#include "../../Character/Player.h"
#include "../../Gameplay/Party.h"
#include "../../Gameplay/Stage.h"
#include "../../Net/Packets/GameplayPackets.h"
#include "../IO/Components/MapleButton.h"
#include "../IO/Components/TwoSpriteButton.h"
#include "../UI.h"
#include "../UIStrings.h"
#include "UINotice.h"

namespace ms {
UIUserList::UIUserList(uint16_t t) :
    UIDragElement<PosUSERLIST>(Point<int16_t>(260, 20)),
    tab_(t) {
    img::node close = img::wz::ui["Basic.img"]["BtClose3"];
    user_list_ = img::wz::ui["UIWindow2.img"]["UserList"];
    img::node Main = user_list_["Main"];

    sprites_.emplace_back(Main["backgrnd"]);

    buttons_[Buttons::BT_CLOSE] =
        std::make_unique<MapleButton>(close, Point<int16_t>(244, 7));

    img::node taben = Main["Tab"]["enabled"];
    img::node tabdis = Main["Tab"]["disabled"];

    buttons_[Buttons::BT_TAB_FRIEND] =
        std::make_unique<TwoSpriteButton>(tabdis["0"], taben["0"]);
    buttons_[Buttons::BT_TAB_PARTY] =
        std::make_unique<TwoSpriteButton>(tabdis["1"], taben["1"]);
    buttons_[Buttons::BT_TAB_BOSS] =
        std::make_unique<TwoSpriteButton>(tabdis["2"], taben["2"]);
    buttons_[Buttons::BT_TAB_BLACKLIST] =
        std::make_unique<TwoSpriteButton>(tabdis["3"], taben["3"]);

    // Party Tab
    img::node Party = Main["Party"];
    img::node PartySearch = Party["PartySearch"];

    party_tab_ = Tab::PARTY_MINE;
    party_title_ = Party["title"];

    for (size_t i = 0; i < party_mine_grid_.size(); i++) {
        party_mine_grid_[i] = user_list_["Sheet2"][i];
    }

    party_mine_name_ = Text(Text::Font::A12M,
                            Text::Alignment::LEFT,
                            Color::Name::DARKGREY,
                            UIStrings::UserList::NO_PARTY,
                            0);

    party_leader_icon_ = Party["icon0"]["0"];

    for (size_t i = 0; i < party_names_.size(); i++) {
        party_names_[i] = Text(Text::Font::A12M,
                               Text::Alignment::LEFT,
                               Color::Name::BLACK,
                               "",
                               0);
        party_jobs_[i] = Text(Text::Font::A12M,
                              Text::Alignment::LEFT,
                              Color::Name::BLACK,
                              "",
                              0);
        party_levels_[i] = Text(Text::Font::A12M,
                                Text::Alignment::LEFT,
                                Color::Name::BLACK,
                                "",
                                0);
    }

    img::node party_taben = Party["Tab"]["enabled"];
    img::node party_tabdis = Party["Tab"]["disabled"];

    buttons_[Buttons::BT_PARTY_CREATE] =
        std::make_unique<MapleButton>(Party["BtPartyMake"]);
    buttons_[Buttons::BT_PARTY_INVITE] =
        std::make_unique<MapleButton>(Party["BtPartyInvite"]);
    buttons_[Buttons::BT_PARTY_LEAVE] =
        std::make_unique<MapleButton>(Party["BtPartyOut"]);
    buttons_[Buttons::BT_PARTY_SETTINGS] =
        std::make_unique<MapleButton>(Party["BtPartySettings"]);
    buttons_[Buttons::BT_PARTY_CREATE]->set_active(false);
    buttons_[Buttons::BT_PARTY_INVITE]->set_active(false);
    buttons_[Buttons::BT_PARTY_LEAVE]->set_active(false);
    buttons_[Buttons::BT_PARTY_SETTINGS]->set_active(false);

    buttons_[Buttons::BT_TAB_PARTY_MINE] =
        std::make_unique<TwoSpriteButton>(party_tabdis["0"], party_taben["0"]);
    buttons_[Buttons::BT_TAB_PARTY_SEARCH] =
        std::make_unique<TwoSpriteButton>(party_tabdis["1"], party_taben["1"]);
    buttons_[Buttons::BT_TAB_PARTY_MINE]->set_active(false);
    buttons_[Buttons::BT_TAB_PARTY_SEARCH]->set_active(false);

    party_search_grid_[0] = PartySearch["partyName"];
    party_search_grid_[1] = PartySearch["request"];
    party_search_grid_[2] = PartySearch["table"];

    buttons_[Buttons::BT_PARTY_SEARCH_LEVEL] =
        std::make_unique<MapleButton>(PartySearch["BtPartyLevel"]);
    buttons_[Buttons::BT_PARTY_SEARCH_LEVEL]->set_active(false);

    int16_t party_x = 243;
    int16_t party_y = 114;
    int16_t party_height = party_y + 168;
    int16_t party_unitrows = 6;
    int16_t party_rowmax = 6;
    party_slider_ = Slider(Slider::Type::DEFAULT_SILVER,
                           Range<int16_t>(party_y, party_height),
                           party_x,
                           party_unitrows,
                           party_rowmax,
                           [](bool) {});

    // Buddy Tab
    img::node Friend = Main["Friend"];

    friend_tab_ = Tab::FRIEND_ALL;
    friend_sprites_.emplace_back(Friend["title"]);
    friend_sprites_.emplace_back(Friend["CbCondition"]["text"]);
    friend_sprites_.emplace_back(
        user_list_["line"],
        DrawArgument(Point<int16_t>(132, 115), Point<int16_t>(230, 0)));

    buttons_[Buttons::BT_FRIEND_GROUP_0] =
        std::make_unique<MapleButton>(user_list_["BtSheetIClose"],
                                      Point<int16_t>(13, 118));
    buttons_[Buttons::BT_FRIEND_GROUP_0]->set_active(false);

    for (size_t i = 0; i < friend_grid_.size(); i++) {
        friend_grid_[i] = user_list_["Sheet1"][i];
    }

    std::string text = "(" + std::to_string(friend_count_) + std::string("/")
                       + std::to_string(friend_total_) + std::string(")");
    friends_online_text_ = Text(Text::Font::A11M,
                                Text::Alignment::LEFT,
                                Color::Name::WHITE,
                                text,
                                0);

    friends_cur_location_ = Text(Text::Font::A11M,
                                 Text::Alignment::LEFT,
                                 Color::Name::LIGHTGREY,
                                 UIStrings::UserList::LOCATION_PREFIX
                                     + get_cur_location(),
                                 0);
    friends_name_ = Text(Text::Font::A11M,
                         Text::Alignment::LEFT,
                         Color::Name::BLACK,
                         UIStrings::UserList::NONE,
                         0);
    friends_group_name_ = Text(Text::Font::A11M,
                               Text::Alignment::LEFT,
                               Color::Name::WHITE,
                               UIStrings::UserList::DEFAULT_GROUP,
                               0);

    buttons_[Buttons::BT_FRIEND_ADD] =
        std::make_unique<MapleButton>(Friend["BtAddFriend"]);
    buttons_[Buttons::BT_FRIEND_ADD_GROUP] =
        std::make_unique<MapleButton>(Friend["BtAddGroup"]);
    buttons_[Buttons::BT_FRIEND_EXPAND] =
        std::make_unique<MapleButton>(Friend["BtPlusFriend"]);
    buttons_[Buttons::BT_FRIEND_ADD]->set_active(false);
    buttons_[Buttons::BT_FRIEND_ADD_GROUP]->set_active(false);
    buttons_[Buttons::BT_FRIEND_EXPAND]->set_active(false);

    buttons_[Buttons::BT_TAB_FRIEND_ALL] =
        std::make_unique<MapleButton>(Friend["TapShowAll"]);
    buttons_[Buttons::BT_TAB_FRIEND_ONLINE] =
        std::make_unique<MapleButton>(Friend["TapShowOnline"]);
    buttons_[Buttons::BT_TAB_FRIEND_ALL]->set_active(false);
    buttons_[Buttons::BT_TAB_FRIEND_ONLINE]->set_active(false);

    int16_t friends_x = 243;
    int16_t friends_y = 115;
    int16_t friends_height = friends_y + 148;
    int16_t friends_unitrows = 6;
    int16_t friends_rowmax = 6;
    friends_slider_ = Slider(Slider::Type::DEFAULT_SILVER,
                             Range<int16_t>(friends_y, friends_height),
                             friends_x,
                             friends_unitrows,
                             friends_rowmax,
                             [](bool) {});

    // Boss tab
    img::node Boss = Main["Boss"];

    boss_sprites_.emplace_back(Boss["base"]);
    boss_sprites_.emplace_back(Boss["base3"]);
    boss_sprites_.emplace_back(Boss["base2"]);

    buttons_[Buttons::BT_BOSS_0] = std::make_unique<TwoSpriteButton>(
        Boss["BossList"]["0"]["icon"]["disabled"]["0"],
        Boss["BossList"]["0"]["icon"]["normal"]["0"]);
    buttons_[Buttons::BT_BOSS_1] = std::make_unique<TwoSpriteButton>(
        Boss["BossList"]["1"]["icon"]["disabled"]["0"],
        Boss["BossList"]["1"]["icon"]["normal"]["0"]);
    buttons_[Buttons::BT_BOSS_2] = std::make_unique<TwoSpriteButton>(
        Boss["BossList"]["2"]["icon"]["disabled"]["0"],
        Boss["BossList"]["2"]["icon"]["normal"]["0"]);
    buttons_[Buttons::BT_BOSS_3] = std::make_unique<TwoSpriteButton>(
        Boss["BossList"]["3"]["icon"]["disabled"]["0"],
        Boss["BossList"]["3"]["icon"]["normal"]["0"]);
    buttons_[Buttons::BT_BOSS_4] = std::make_unique<TwoSpriteButton>(
        Boss["BossList"]["4"]["icon"]["disabled"]["0"],
        Boss["BossList"]["4"]["icon"]["normal"]["0"]);
    buttons_[Buttons::BT_BOSS_L] =
        std::make_unique<MapleButton>(Boss["BtArrow"]["Left"]);
    buttons_[Buttons::BT_BOSS_R] =
        std::make_unique<MapleButton>(Boss["BtArrow"]["Right"]);
    buttons_[Buttons::BT_BOSS_DIFF_L] =
        std::make_unique<MapleButton>(Boss["BtArrow2"]["Left"]);
    buttons_[Buttons::BT_BOSS_DIFF_R] =
        std::make_unique<MapleButton>(Boss["BtArrow2"]["Right"]);
    buttons_[Buttons::BT_BOSS_GO] =
        std::make_unique<MapleButton>(Boss["BtEntry"]);
    buttons_[Buttons::BT_BOSS_0]->set_active(false);
    buttons_[Buttons::BT_BOSS_1]->set_active(false);
    buttons_[Buttons::BT_BOSS_2]->set_active(false);
    buttons_[Buttons::BT_BOSS_3]->set_active(false);
    buttons_[Buttons::BT_BOSS_4]->set_active(false);
    buttons_[Buttons::BT_BOSS_L]->set_active(false);
    buttons_[Buttons::BT_BOSS_R]->set_active(false);
    buttons_[Buttons::BT_BOSS_DIFF_L]->set_active(false);
    buttons_[Buttons::BT_BOSS_DIFF_R]->set_active(false);
    buttons_[Buttons::BT_BOSS_GO]->set_active(false);

    // Blacklist tab
    img::node Blacklist = Main["Blacklist"];

    blacklist_title_ = Blacklist["base"];

    for (size_t i = 0; i < blacklist_grid_.size(); i++) {
        blacklist_grid_[i] = user_list_["Sheet6"][i];
    }

    blacklist_name_ = Text(Text::Font::A12M,
                           Text::Alignment::LEFT,
                           Color::Name::BLACK,
                           UIStrings::UserList::NONE,
                           0);

    img::node blacklist_taben = Blacklist["Tab"]["enabled"];
    img::node blacklist_tabdis = Blacklist["Tab"]["disabled"];

    buttons_[Buttons::BT_BLACKLIST_ADD] =
        std::make_unique<MapleButton>(Blacklist["BtAdd"]);
    buttons_[Buttons::BT_BLACKLIST_DELETE] =
        std::make_unique<MapleButton>(Blacklist["BtDelete"]);
    buttons_[Buttons::BT_TAB_BLACKLIST_INDIVIDUAL] =
        std::make_unique<MapleButton>(Blacklist["TapShowIndividual"]);
    buttons_[Buttons::BT_TAB_BLACKLIST_GUILD] =
        std::make_unique<MapleButton>(Blacklist["TapShowGuild"]);
    buttons_[Buttons::BT_BLACKLIST_ADD]->set_active(false);
    buttons_[Buttons::BT_BLACKLIST_DELETE]->set_active(false);
    buttons_[Buttons::BT_TAB_BLACKLIST_INDIVIDUAL]->set_active(false);
    buttons_[Buttons::BT_TAB_BLACKLIST_GUILD]->set_active(false);

    change_tab(tab_);

    refresh_party();

    dimension_ = Point<int16_t>(276, 390);
}

void UIUserList::draw(float alpha) const {
    UIElement::draw_sprites(alpha);

    background_.draw(position_);

    if (tab_ == Buttons::BT_TAB_PARTY) {
        party_title_.draw(position_);

        if (party_tab_ == Buttons::BT_TAB_PARTY_MINE) {
            party_mine_grid_[0].draw(position_ + Point<int16_t>(10, 115));

            const auto &members = Party::get().members();

            if (members.empty()) {
                party_mine_grid_[4].draw(position_ + Point<int16_t>(10, 133));
                party_mine_name_.draw(position_ + Point<int16_t>(27, 130));
            } else {
                for (size_t i = 0; i < members.size() && i < party_names_.size();
                     i++) {
                    const int16_t row_y =
                        static_cast<int16_t>(133 + i * 20);
                    const Point<int16_t> row_pos =
                        position_ + Point<int16_t>(10, row_y);

                    party_mine_grid_[1 + (i % 4)].draw(row_pos);

                    if (Party::get().is_leader(members[i].id)) {
                        party_leader_icon_.draw(row_pos
                                                + Point<int16_t>(-1, 2));
                    }

                    party_names_[i].draw(row_pos + Point<int16_t>(17, -3));
                    party_jobs_[i].draw(row_pos + Point<int16_t>(130, -3));
                    party_levels_[i].draw(row_pos + Point<int16_t>(202, -3));
                }
            }
        } else if (party_tab_ == Buttons::BT_TAB_PARTY_SEARCH) {
            party_search_grid_[0].draw(position_);
            party_search_grid_[1].draw(position_);
            party_search_grid_[2].draw(position_);
            party_slider_.draw(position_);
        }
    } else if (tab_ == Buttons::BT_TAB_FRIEND) {
        for (const auto &sprite : friend_sprites_) {
            sprite.draw(position_, alpha);
        }

        friends_online_text_.draw(position_ + Point<int16_t>(211, 62));
        friends_cur_location_.draw(position_ + Point<int16_t>(9, 279));
        friend_grid_[0].draw(position_ + Point<int16_t>(10, 116));
        friend_grid_[2].draw(position_ + Point<int16_t>(10, 135));
        friends_name_.draw(position_ + Point<int16_t>(24, 134));
        friends_group_name_.draw(position_ + Point<int16_t>(29, 114));
        friends_slider_.draw(position_);
    } else if (tab_ == Buttons::BT_TAB_BOSS) {
        for (const auto &sprite : boss_sprites_) {
            sprite.draw(position_, alpha);
        }
    } else if (tab_ == Buttons::BT_TAB_BLACKLIST) {
        blacklist_title_.draw(position_ + Point<int16_t>(24, 104));
        blacklist_grid_[0].draw(position_ + Point<int16_t>(24, 134));
        blacklist_name_.draw(position_ + Point<int16_t>(24, 134));
    }

    UIElement::draw_buttons(alpha);
}

void UIUserList::update() {
    UIElement::update();

    if (tab_ == Buttons::BT_TAB_PARTY) {
        refresh_party();
    }

    if (tab_ == Buttons::BT_TAB_FRIEND) {
        for (auto sprite : friend_sprites_) {
            sprite.update();
        }
    }

    if (tab_ == Buttons::BT_TAB_BOSS) {
        for (auto sprite : boss_sprites_) {
            sprite.update();
        }
    }
}

void UIUserList::send_key(int32_t keycode, bool pressed, bool escape) {
    if (pressed) {
        if (escape) {
            deactivate();
        } else if (keycode == KeyAction::Id::TAB) {
            uint16_t new_tab = tab_;

            if (new_tab < Buttons::BT_TAB_BLACKLIST) {
                new_tab++;
            } else {
                new_tab = Buttons::BT_TAB_FRIEND;
            }

            change_tab(new_tab);
        }
    }
}

UIElement::Type UIUserList::get_type() const {
    return TYPE;
}

Button::State UIUserList::button_pressed(uint16_t buttonid) {
    switch (buttonid) {
        case Buttons::BT_CLOSE: deactivate(); break;
        case Buttons::BT_TAB_FRIEND:
        case Buttons::BT_TAB_PARTY:
        case Buttons::BT_TAB_BOSS:
        case Buttons::BT_TAB_BLACKLIST:
            change_tab(buttonid);
            return Button::State::PRESSED;
        case Buttons::BT_TAB_PARTY_MINE:
        case Buttons::BT_TAB_PARTY_SEARCH:
            change_party_tab(buttonid);
            return Button::State::PRESSED;
        case Buttons::BT_PARTY_CREATE:
            if (!Party::get().in_party()) {
                CreatePartyPacket().dispatch();
            }
            return Button::State::NORMAL;
        case Buttons::BT_PARTY_INVITE: {
            const Party &party = Party::get();

            if (!party.in_party() || party.members().size() < 6) {
                UI::get().emplace<UIEnterString>(
                    UIStrings::UserList::INVITE_PROMPT,
                    [](std::string name) {
                        if (!name.empty()) {
                            InviteToPartyPacket(name).dispatch();
                        }
                    });
            }
            return Button::State::NORMAL;
        }
        case Buttons::BT_PARTY_LEAVE: {
            const Party &party = Party::get();

            if (party.in_party()) {
                const bool leader =
                    party.is_leader(Stage::get().get_player().get_cid());
                const std::string question =
                    leader
                        ? UIStrings::UserList::LEAVE_AS_LEADER_CONFIRM
                        : UIStrings::UserList::LEAVE_CONFIRM;

                UI::get().emplace<UIYesNo>(question, [](bool yes) {
                    if (yes) {
                        LeavePartyPacket().dispatch();
                    }
                });
            }
            return Button::State::NORMAL;
        }
        case Buttons::BT_TAB_FRIEND_ALL:
        case Buttons::BT_TAB_FRIEND_ONLINE:
            change_friend_tab(buttonid);
            return Button::State::PRESSED;
        case Buttons::BT_TAB_BLACKLIST_INDIVIDUAL:
        case Buttons::BT_TAB_BLACKLIST_GUILD:
            change_blacklist_tab(buttonid);
            return Button::State::PRESSED;
        default: return Button::State::NORMAL;
    }

    return Button::State::NORMAL;
}

void UIUserList::change_tab(uint8_t tabid) {
    uint8_t oldtab = tab_;
    tab_ = tabid;

    background_ = tabid == Buttons::BT_TAB_BOSS
                      ? user_list_["Main"]["Boss"]["backgrnd3"]
                      : user_list_["Main"]["backgrnd2"];

    if (oldtab != tab_) {
        buttons_[Buttons::BT_TAB_FRIEND + oldtab]->set_state(
            Button::State::NORMAL);
    }

    buttons_[Buttons::BT_TAB_FRIEND + tab_]->set_state(Button::State::PRESSED);

    if (tab_ == Buttons::BT_TAB_PARTY) {
        buttons_[Buttons::BT_TAB_PARTY_MINE]->set_active(true);
        buttons_[Buttons::BT_TAB_PARTY_SEARCH]->set_active(true);

        change_party_tab(Tab::PARTY_MINE);
        refresh_party();
    } else {
        buttons_[Buttons::BT_PARTY_CREATE]->set_active(false);
        buttons_[Buttons::BT_PARTY_INVITE]->set_active(false);
        buttons_[Buttons::BT_PARTY_LEAVE]->set_active(false);
        buttons_[Buttons::BT_PARTY_SETTINGS]->set_active(false);
        buttons_[Buttons::BT_TAB_PARTY_MINE]->set_active(false);
        buttons_[Buttons::BT_TAB_PARTY_SEARCH]->set_active(false);
        buttons_[Buttons::BT_PARTY_SEARCH_LEVEL]->set_active(false);
    }

    if (tab_ == Buttons::BT_TAB_FRIEND) {
        buttons_[Buttons::BT_FRIEND_ADD]->set_active(true);
        buttons_[Buttons::BT_FRIEND_ADD_GROUP]->set_active(true);
        buttons_[Buttons::BT_FRIEND_EXPAND]->set_active(true);
        buttons_[Buttons::BT_TAB_FRIEND_ALL]->set_active(true);
        buttons_[Buttons::BT_TAB_FRIEND_ONLINE]->set_active(true);
        buttons_[Buttons::BT_FRIEND_GROUP_0]->set_active(true);

        change_friend_tab(Tab::FRIEND_ALL);
    } else {
        buttons_[Buttons::BT_FRIEND_ADD]->set_active(false);
        buttons_[Buttons::BT_FRIEND_ADD_GROUP]->set_active(false);
        buttons_[Buttons::BT_FRIEND_EXPAND]->set_active(false);
        buttons_[Buttons::BT_TAB_FRIEND_ALL]->set_active(false);
        buttons_[Buttons::BT_TAB_FRIEND_ONLINE]->set_active(false);
        buttons_[Buttons::BT_FRIEND_GROUP_0]->set_active(false);
    }

    if (tab_ == Buttons::BT_TAB_BOSS) {
        buttons_[Buttons::BT_BOSS_0]->set_active(true);
        buttons_[Buttons::BT_BOSS_1]->set_active(true);
        buttons_[Buttons::BT_BOSS_2]->set_active(true);
        buttons_[Buttons::BT_BOSS_3]->set_active(true);
        buttons_[Buttons::BT_BOSS_4]->set_active(true);
        buttons_[Buttons::BT_BOSS_L]->set_active(true);
        buttons_[Buttons::BT_BOSS_R]->set_active(true);
        buttons_[Buttons::BT_BOSS_DIFF_L]->set_active(true);
        buttons_[Buttons::BT_BOSS_DIFF_R]->set_active(true);
        buttons_[Buttons::BT_BOSS_GO]->set_active(true);
        buttons_[Buttons::BT_BOSS_L]->set_state(Button::State::DISABLED);
        buttons_[Buttons::BT_BOSS_R]->set_state(Button::State::DISABLED);
        buttons_[Buttons::BT_BOSS_GO]->set_state(Button::State::DISABLED);
        buttons_[Buttons::BT_BOSS_DIFF_L]->set_state(Button::State::DISABLED);
        buttons_[Buttons::BT_BOSS_DIFF_R]->set_state(Button::State::DISABLED);
    } else {
        buttons_[Buttons::BT_BOSS_0]->set_active(false);
        buttons_[Buttons::BT_BOSS_1]->set_active(false);
        buttons_[Buttons::BT_BOSS_2]->set_active(false);
        buttons_[Buttons::BT_BOSS_3]->set_active(false);
        buttons_[Buttons::BT_BOSS_4]->set_active(false);
        buttons_[Buttons::BT_BOSS_L]->set_active(false);
        buttons_[Buttons::BT_BOSS_R]->set_active(false);
        buttons_[Buttons::BT_BOSS_DIFF_L]->set_active(false);
        buttons_[Buttons::BT_BOSS_DIFF_R]->set_active(false);
        buttons_[Buttons::BT_BOSS_GO]->set_active(false);
    }

    if (tab_ == Buttons::BT_TAB_BLACKLIST) {
        buttons_[Buttons::BT_BLACKLIST_ADD]->set_active(true);
        buttons_[Buttons::BT_BLACKLIST_DELETE]->set_active(true);
        buttons_[Buttons::BT_TAB_BLACKLIST_INDIVIDUAL]->set_active(true);
        buttons_[Buttons::BT_TAB_BLACKLIST_GUILD]->set_active(true);
    } else {
        buttons_[Buttons::BT_BLACKLIST_ADD]->set_active(false);
        buttons_[Buttons::BT_BLACKLIST_DELETE]->set_active(false);
        buttons_[Buttons::BT_TAB_BLACKLIST_INDIVIDUAL]->set_active(false);
        buttons_[Buttons::BT_TAB_BLACKLIST_GUILD]->set_active(false);
    }
}

uint16_t UIUserList::get_tab() {
    return tab_;
}

void UIUserList::change_party_tab(uint8_t tabid) {
    uint8_t oldtab = party_tab_;
    party_tab_ = tabid;

    if (oldtab != party_tab_) {
        buttons_[Buttons::BT_TAB_FRIEND + oldtab]->set_state(
            Button::State::NORMAL);
    }

    buttons_[Buttons::BT_TAB_FRIEND + party_tab_]->set_state(
        Button::State::PRESSED);

    if (party_tab_ == Buttons::BT_TAB_PARTY_SEARCH) {
        buttons_[Buttons::BT_PARTY_SEARCH_LEVEL]->set_active(true);
    } else {
        buttons_[Buttons::BT_PARTY_SEARCH_LEVEL]->set_active(false);
    }
}

void UIUserList::change_friend_tab(uint8_t tabid) {
    uint8_t oldtab = friend_tab_;
    friend_tab_ = tabid;

    if (oldtab != friend_tab_) {
        buttons_[Buttons::BT_TAB_FRIEND + oldtab]->set_state(
            Button::State::NORMAL);
    }

    buttons_[Buttons::BT_TAB_FRIEND + friend_tab_]->set_state(
        Button::State::PRESSED);
}

void UIUserList::change_blacklist_tab(uint8_t tabid) {
    uint8_t oldtab = blacklist_tab_;
    blacklist_tab_ = tabid;

    if (oldtab != blacklist_tab_) {
        buttons_[Buttons::BT_TAB_FRIEND + oldtab]->set_state(
            Button::State::NORMAL);
    }

    buttons_[Buttons::BT_TAB_FRIEND + blacklist_tab_]->set_state(
        Button::State::PRESSED);
}

std::string UIUserList::get_cur_location() {
    return UIStrings::UserList::LOCATION_DEFAULT;
}

void UIUserList::refresh_party() {
    const Party &party = Party::get();
    const bool in_party = party.in_party();

    if (tab_ == Buttons::BT_TAB_PARTY) {
        const bool full = party.members().size() >= 6;

        buttons_[Buttons::BT_PARTY_CREATE]->set_active(!in_party);
        buttons_[Buttons::BT_PARTY_LEAVE]->set_active(in_party);
        buttons_[Buttons::BT_PARTY_INVITE]->set_active(!in_party || !full);
        buttons_[Buttons::BT_PARTY_SETTINGS]->set_active(false);
    }

    if (party.revision() == party_revision_) {
        return;
    }

    party_revision_ = party.revision();

    const auto &members = party.members();

    for (size_t i = 0; i < party_names_.size(); i++) {
        if (i >= members.size()) {
            continue;
        }

        const PartyMember &member = members[i];
        const Color::Name color =
            member.online ? Color::Name::BLACK : Color::Name::GRAY;

        party_names_[i].change_text(member.name);
        party_names_[i].change_color(color);

        party_jobs_[i].change_text(
            Job(static_cast<uint16_t>(member.job)).get_name());
        party_jobs_[i].change_color(color);

        party_levels_[i].change_text(std::to_string(member.level));
        party_levels_[i].change_color(color);
    }
}
}  // namespace ms