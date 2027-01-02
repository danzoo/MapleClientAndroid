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
#include "MessagingHandlers.h"

#include <array>
#include <vector>

#include "../../Audio/Audio.h"
#include "../../Character/CharStats.h"
#include "../../Character/Player.h"
#include "../../Data/ItemData.h"
#include "../../Character/QuestMarkers.h"
#include "../../Gameplay/Party.h"
#include "../../Gameplay/Stage.h"
#include "../../IO/UI.h"
#include "../../IO/NativeChat.h"
#include "../../IO/UIStrings.h"
#include "../../IO/UITypes/UINotice.h"
#include "../../IO/UITypes/UIStatusBar.h"
#include "../../IO/UITypes/UIStatusMessenger.h"
#include "../Packets/GameplayPackets.h"

namespace ms {
namespace {
void show_party_status(const std::string &message,
                       Color::Name color = Color::Name::WHITE) {
    if (auto messenger = UI::get().get_element<UIStatusMessenger>()) {
        messenger->get().show_status(color, message);
    } else {
        NativeChat::send_line(message, NativeChat::LineType::YELLOW,
                              NativeChat::NOTICE);
    }
}

void parse_party_status(InPacket &recv) {
    constexpr size_t STATUS_SIZE = 6 * sizeof(int32_t) + 6 * CHAR_NAME_BYTES
                                   + 6 * sizeof(int32_t)
                                   + 6 * sizeof(int32_t)
                                   + 6 * sizeof(int32_t) + sizeof(int32_t)
                                   + 6 * sizeof(int32_t)
                                   + 6 * 4 * sizeof(int32_t);

    if (recv.length() < STATUS_SIZE) {
        return;
    }

    std::array<int32_t, 6> ids {};
    std::array<std::string, 6> names;
    std::array<int32_t, 6> jobs {};
    std::array<int32_t, 6> levels {};
    std::array<int32_t, 6> channels {};
    std::array<int32_t, 6> maps {};

    for (int32_t &id : ids) {
        id = recv.read_int();
    }

    for (std::string &name : names) {
        name = recv.read_padded_string(CHAR_NAME_BYTES);
    }

    for (int32_t &job : jobs) {
        job = recv.read_int();
    }

    for (int32_t &level : levels) {
        level = recv.read_int();
    }

    for (int32_t &channel : channels) {
        channel = recv.read_int();
    }

    const int32_t leader_id = recv.read_int();

    for (int32_t &map : maps) {
        map = recv.read_int();
    }

    recv.skip(6 * 4 * sizeof(int32_t));

    std::vector<PartyMember> members;
    std::vector<int32_t> online;

    for (size_t i = 0; i < ids.size(); ++i) {
        if (ids[i] == 0) {
            continue;
        }

        PartyMember member;
        member.id = ids[i];
        member.name = names[i];
        member.job = jobs[i];
        member.level = levels[i];
        member.channel = channels[i];
        member.online = channels[i] >= 0;
        member.mapid = maps[i];

        if (member.online) {
            online.push_back(member.id);
        }

        members.push_back(std::move(member));
    }

    Party::get().set_status(std::move(members), leader_id);
    NativeChat::set_online_members(NativeChat::PARTY, online);
}

bool is_party_status_message(uint8_t mode) {
    switch (mode) {
        case 1:
        case 5:
        case 6:
        case 10:
        case 11:
        case 12:
        case 13:
        case 14:
        case 16:
        case 17:
        case 19:
        case 21:
        case 22:
        case 23:
        case 25:
        case 28:
        case 29:
        case 30:
            return true;
        default:
            return false;
    }
}

std::string party_status_text(uint8_t code, const std::string &name) {
    switch (code) {
        case 10: return UIStrings::Party::CREATE_LOW_LEVEL;
        case 12: return UIStrings::Party::LEADER_LEFT;
        case 13: return UIStrings::Party::NOT_IN_PARTY;
        case 16: return UIStrings::Party::ALREADY_IN_PARTY;
        case 17: return UIStrings::Party::FULL;
        case 19: return UIStrings::Party::TARGET_NOT_FOUND;
        case 21: return UIStrings::Party::INVITE_REJECTED;
        case 22: return name + UIStrings::Party::TARGET_BUSY_SUFFIX;
        case 23: return name + UIStrings::Party::INVITE_DENIED_SUFFIX;
        case 25: return UIStrings::Party::EXPELLED_IN_OTHER_MAP;
        case 28: return UIStrings::Party::LEADER_TRANSFER_NEARBY_SELF;
        case 29: return UIStrings::Party::LEADER_TRANSFER_NEARBY_TARGET;
        case 30: return UIStrings::Party::LEADER_TRANSFER_SAME_CHANNEL;
        default: return UIStrings::Party::OPERATION_FAILED;
    }
}

std::vector<int32_t> read_guild_members(InPacket &recv) {
    recv.skip(sizeof(int32_t));
    recv.read_string();

    for (int i = 0; i < 5; ++i) {
        recv.read_string();
    }

    const uint8_t count = recv.read_ubyte();
    std::vector<int32_t> ids;
    ids.reserve(count);

    for (uint8_t i = 0; i < count; ++i) {
        ids.push_back(recv.read_int());
    }

    std::vector<int32_t> online;
    online.reserve(count);

    for (uint8_t i = 0; i < count; ++i) {
        recv.skip(CHAR_NAME_BYTES + 3 * sizeof(int32_t));
        const int32_t is_online = recv.read_int();
        recv.skip(2 * sizeof(int32_t));

        if (is_online != 0) {
            online.push_back(ids[i]);
        }
    }

    recv.skip(sizeof(int32_t) + sizeof(int16_t) + 1 + sizeof(int16_t) + 1);
    recv.read_string();
    recv.skip(2 * sizeof(int32_t));

    return online;
}
}  // namespace

// Modes:
// 0 - Item(0) or Meso(1)
// 3 - Exp gain
// 4 - Fame
// 5 - Mesos
// 6 - Guild points
void ShowStatusInfoHandler::handle(InPacket &recv) const {
    int8_t mode = recv.read_byte();

    if (mode == 0) {
        int8_t mode2 = recv.read_byte();

        if (mode2 == -1) {
            // These generic notices also come from non-pickup inventory operations and carry no OID.
            show_status(Color::Name::WHITE, UIStrings::Status::PICKUP_BAG_FULL);
        } else if (mode2 == -2) {
            show_status(Color::Name::WHITE,
                        UIStrings::Status::PICKUP_UNAVAILABLE);
        } else if (mode2 == -3 || mode2 == -4) {
            if (recv.length() < 3 * sizeof(int32_t)) {
                return;
            }
            const int32_t mapid = recv.read_int();
            const int32_t oid = recv.read_int();
            const int32_t retry_after_ms = recv.read_int();
            Stage::get().note_pickup_failure(mapid, oid, retry_after_ms, mode2 == -4);
        } else if (mode2 == 0) {
            int32_t itemid = recv.read_int();
            int32_t qty = recv.read_int();

            const ItemData &idata = ItemData::get(itemid);

            if (!idata.is_valid()) {
                return;
            }

            std::string name = idata.get_name();

            if (name.length() > 21) {
                name.substr(0, 21);
                name += "..";
            }

            InventoryType::Id type = InventoryType::by_item_id(itemid);

            std::string tab = "";

            switch (type) {
                case InventoryType::Id::EQUIP: tab = UIStrings::Status::TAB_EQUIP; break;
                case InventoryType::Id::USE: tab = UIStrings::Status::TAB_USE; break;
                case InventoryType::Id::SETUP: tab = UIStrings::Status::TAB_SETUP; break;
                case InventoryType::Id::ETC: tab = UIStrings::Status::TAB_ETC; break;
                case InventoryType::Id::CASH: tab = UIStrings::Status::TAB_CASH; break;
                default: tab = UIStrings::Status::TAB_UNKNOWN; break;
            }

            if (qty < 0) {
                show_status(Color::Name::WHITE,
                            UIStrings::Status::item_lost(tab.c_str(), name));
            } else {
                show_status(Color::Name::WHITE,
                            UIStrings::Status::item_gained(tab.c_str(), name, qty));
            }
        } else if (mode2 == 1) {
            recv.skip(1);

            const int32_t gain = recv.read_int();

            show_status(Color::Name::WHITE,
                        UIStrings::Status::meso_change(gain));
        } else {
            show_status(Color::Name::RED,
                        UIStrings::Status::unhandled_submode(0, mode2));
        }
    } else if (mode == 1) {
        const int16_t quest_id = recv.read_short();
        const int8_t status = recv.read_byte();
        QuestLog &quests = Stage::get().get_player().get_quests();

        if (status == 2) {
            quests.add_completed(quest_id, recv.read_long());
            Sound(Sound::Name::QUEST_CLEAR).play();
        } else if (status == 1) {
            quests.add_started(quest_id, recv.read_string());
        } else {
            quests.remove_started(quest_id);
        }

        QuestMarkers::invalidate();
    } else if (mode == 3) {
        bool white = recv.read_bool();
        int32_t gain = recv.read_int();
        bool inchat = recv.read_bool();
        int32_t bonus_event_exp = recv.read_int();

        recv.read_short();  // third monster kill event + unused byte
        recv.read_int();    // wedding bonus

        if (inchat) {
            // Only the chat form carries the quest bonus rate byte.
            recv.read_byte();
        }

        recv.read_bool();  // 'event or party'
        recv.read_int();   // party bonus
        recv.read_int();   // equip bonus
        recv.read_int();   // internet cafe bonus
        recv.read_int();   // rainbow week bonus

        if (inchat) {
            NativeChat::send_line(UIStrings::Status::exp_gain(gain),
                                  white ? NativeChat::LineType::WHITE
                                        : NativeChat::LineType::YELLOW,
                                  NativeChat::BATTLE);
        } else {
            show_status(white ? Color::Name::WHITE : Color::Name::YELLOW,
                        UIStrings::Status::exp_gain(gain));

            if (bonus_event_exp > 0) {
                show_status(Color::Name::YELLOW,
                            UIStrings::Status::exp_bonus(bonus_event_exp));
            }
        }
    } else if (mode == 4) {
        const int32_t gain = recv.read_int();

        show_status(Color::Name::WHITE,
                    UIStrings::Status::fame_change(gain));
    } else if (mode == 5) {
        const int32_t gain = recv.read_int();

        NativeChat::send_line(UIStrings::Status::meso_change(gain),
                              NativeChat::LineType::WHITE,
                              NativeChat::BATTLE);
    } else {
        show_status(Color::Name::RED,
                    UIStrings::Status::unhandled_mode(mode));
    }
}

void ShowStatusInfoHandler::show_status(Color::Name color,
                                        const std::string &message) const {
    if (auto messenger = UI::get().get_element<UIStatusMessenger>()) {
        messenger->get().show_status(color, message);
    }
}

void UpdateQuestInfoHandler::handle(InPacket &) const {
    QuestMarkers::invalidate();
}

void ServerMessageHandler::handle(InPacket &recv) const {
    int8_t type = recv.read_byte();
    bool servermessage = recv.inspect_bool();

    if (servermessage) {
        recv.skip(1);
    }

    std::string message = recv.read_string();

    if (type == 3) {
        recv.read_byte();  // channel
        recv.read_bool();  // megaphone
    } else if (type == 4) {
        // How long the server wants this banner held up, in seconds. Anything that did not say - an
        // absent field, a zero, a negative - is no time, which the notice reads as its own default.
        const int32_t seconds =
            recv.length() >= sizeof(int32_t) ? recv.read_int() : 0;
        const uint32_t duration_ms =
            seconds > 0 ? static_cast<uint32_t>(seconds) * 1000u : 0;

        UI::get().set_scrollnotice(message, duration_ms);
    } else if (type == 6) {
        recv.read_int();  // server appends an unused int(0) after lightblue notices

        NativeChat::send_line(UIStrings::Status::NOTICE_PREFIX + message,
                              NativeChat::LineType::BLUE,
                              NativeChat::NOTICE);
    } else if (type == 9) {
        // Lightblue hint without the [公告] prefix, for short in-world prompts.
        NativeChat::send_line(message, NativeChat::LineType::BLUE,
                              NativeChat::NOTICE);
    } else if (type == 5) {
        NativeChat::send_line(message, NativeChat::LineType::RED,
                              NativeChat::BATTLE);
    } else if (type == 8) {
        // A notice this project defines for itself: the server's way of saying a thing the player
        // just tried didn't work, in the same red the interface uses for a skill that fell through.
        NativeChat::send_line(message, NativeChat::LineType::RED,
                              NativeChat::BATTLE);
    } else if (type == 7) {
        recv.read_int();  // npcid
    }
}

void NoticeBalloonHandler::handle(InPacket &recv) const {
    const std::string text = recv.read_string();

    if (auto statusbar = UI::get().get_element<UIStatusBar>()) {
        statusbar->get().show_notice(text);
    }

    NativeChat::send_line(UIStrings::Status::NOTICE_PREFIX + text,
                          NativeChat::LineType::YELLOW,
                          NativeChat::NOTICE);
}

void WeekEventMessageHandler::handle(InPacket &recv) const {
    recv.read_byte();  // TODO: Always 0xFF, Check this!

    std::string message = recv.read_string();

    static const std::string MAPLETIP = "[MapleTip]";

    if (message.substr(0, MAPLETIP.length()).compare("[MapleTip]")) {
        message = UIStrings::Status::NOTICE_PREFIX + message;
    }

    NativeChat::send_line(message, NativeChat::LineType::YELLOW, NativeChat::NOTICE);
}

void BuddylistHandler::handle(InPacket &recv) const {
    const uint8_t mode = recv.read_ubyte();

    if (mode == 0x14) {
        const int32_t id = recv.read_int();
        recv.read_byte();
        const int32_t channel = recv.read_int();
        NativeChat::set_member_online(NativeChat::FRIEND, id, channel >= 0);
        return;
    }

    if (mode != 7) {
        return;
    }

    const uint8_t count = recv.read_ubyte();
    std::vector<int32_t> ids;
    ids.reserve(count);

    for (uint8_t i = 0; i < count; i++) {
        constexpr size_t entry_size = sizeof(int32_t) + CHAR_NAME_BYTES + 1 + sizeof(int32_t)
                                      + 13 + sizeof(int32_t);

        if (recv.length() < entry_size + sizeof(int32_t) * (count - i)) {
            break;
        }

        const int32_t id = recv.read_int();
        recv.read_padded_string(CHAR_NAME_BYTES);
        recv.read_byte();
        const int32_t channel = recv.read_int();
        recv.read_padded_string(13);
        recv.read_int();

        if (channel >= 0) {
            ids.push_back(id);
        }
    }

    NativeChat::set_online_members(NativeChat::FRIEND, ids);
}

void PartyOperationHandler::handle(InPacket &recv) const {
    const uint8_t mode = recv.read_ubyte();

    switch (mode) {
        case 4: {  // invite
            const int32_t party_id = recv.read_int();
            const std::string from = recv.read_string();
            recv.read_ubyte();

            std::string sender = from;
            std::string verb = UIStrings::Party::INVITE_SUFFIX;

            if (sender.rfind("PS: ", 0) == 0) {
                sender = sender.substr(4);
                verb = UIStrings::Party::INVITE_SEARCH_SUFFIX;
            }

            const std::string question =
                sender + verb + UIStrings::Party::INVITE_ACCEPT_SUFFIX;

            UI::get().emplace<UIYesNo>(
                question,
                [party_id, from](bool yes) {
                    if (yes) {
                        JoinPartyPacket(party_id).dispatch();
                    } else {
                        DenyPartyRequestPacket(from).dispatch();
                    }
                });
            return;
        }
        case 8: {  // created
            const int32_t party_id = recv.read_int();
            recv.skip(4 * sizeof(int32_t));  // party door
            Party::get().set_id(party_id);

            const Player &player = Stage::get().get_player();
            const CharStats &stats = player.get_stats();

            PartyMember self;
            self.id = player.get_cid();
            self.name = player.get_name();
            self.job = stats.get_job().get_id();
            self.level = player.get_level();
            self.channel = player.get_channel_id();
            self.mapid = stats.get_mapid();
            self.hp = stats.get_stat(MapleStat::Id::HP);
            self.maxhp = stats.get_stat(MapleStat::Id::MAXHP);
            self.online = true;
            self.hp_known = true;

            Party::get().set_status({ self }, self.id);
            NativeChat::set_online_members(NativeChat::PARTY, { self.id });
            show_party_status(UIStrings::Party::CREATED);
            return;
        }
        case 0x07: {  // silent update / log on-off
            Party::get().set_id(recv.read_int());
            parse_party_status(recv);
            return;
        }
        case 0x0F: {  // join
            Party::get().set_id(recv.read_int());
            const std::string joined_name = recv.read_string();
            parse_party_status(recv);

            if (joined_name == Stage::get().get_player().get_name()) {
                show_party_status(UIStrings::Party::JOINED_SELF);
            } else {
                show_party_status(joined_name + UIStrings::Party::JOINED_SUFFIX);
            }
            return;
        }
        case 0x0C: {  // leave / expel / disband
            recv.read_int();  // party id
            const int32_t target_id = recv.read_int();
            const uint8_t has_members = recv.read_ubyte();
            const int32_t self_cid = Stage::get().get_player().get_cid();

            if (has_members == 0) {
                recv.read_int();  // party id
                Party::get().reset();
                NativeChat::set_online_members(NativeChat::PARTY, {});
                show_party_status(UIStrings::Party::DISBANDED);
                return;
            }

            const uint8_t expelled = recv.read_ubyte();
            const std::string target_name = recv.read_string();
            parse_party_status(recv);

            if (target_id == self_cid) {
                Party::get().reset();
                NativeChat::set_online_members(NativeChat::PARTY, {});
                show_party_status(expelled ? UIStrings::Party::EXPELLED_SELF
                                           : UIStrings::Party::LEFT_SELF);
            } else {
                show_party_status(
                    target_name
                    + (expelled ? UIStrings::Party::EXPELLED_SUFFIX
                                : UIStrings::Party::LEFT_SUFFIX));
            }
            return;
        }
        case 0x1B: {  // change leader
            const int32_t new_leader = recv.read_int();

            if (recv.length() > 0) {
                recv.read_ubyte();
            }

            Party::get().set_leader(new_leader);

            const int32_t self_cid = Stage::get().get_player().get_cid();

            if (new_leader == self_cid) {
                show_party_status(UIStrings::Party::NEW_LEADER_SELF);
            } else if (const PartyMember *member =
                           Party::get().find_member(new_leader)) {
                show_party_status(member->name + UIStrings::Party::NEW_LEADER_SUFFIX);
            }
            return;
        }
        default: break;
    }

    if (is_party_status_message(mode)) {
        std::string name;

        if (mode == 22 || mode == 23) {
            name = recv.read_string();
        }

        show_party_status(party_status_text(mode, name));
    }
}

void UpdatePartyMemberHPHandler::handle(InPacket &recv) const {
    const int32_t cid = recv.read_int();
    const int32_t hp = recv.read_int();
    const int32_t maxhp = recv.read_int();

    Party::get().set_member_hp(cid, hp, maxhp);
}

void GuildOperationHandler::handle(InPacket &recv) const {
    const int8_t mode = recv.read_byte();

    if (mode == 0x1A) {
        const uint8_t in_guild = recv.read_ubyte();

        if (in_guild == 0) {
            NativeChat::set_online_members(NativeChat::GUILD, {});
            return;
        }

        NativeChat::set_online_members(NativeChat::GUILD, read_guild_members(recv));
    } else if (mode == 0x3D) {
        recv.skip(sizeof(int32_t));
        const int32_t id = recv.read_int();
        NativeChat::set_member_online(NativeChat::GUILD, id, recv.read_bool());
    } else if (mode == 0x27) {
        recv.skip(sizeof(int32_t));
        const int32_t id = recv.read_int();
        recv.skip(CHAR_NAME_BYTES + 3 * sizeof(int32_t));
        const int32_t online = recv.read_int();
        NativeChat::set_member_online(NativeChat::GUILD, id, online != 0);
    } else if (mode == 0x2C || mode == 0x2F) {
        recv.skip(sizeof(int32_t));
        const int32_t id = recv.read_int();
        NativeChat::set_member_online(NativeChat::GUILD, id, false);
    } else if (mode == 0x32) {
        NativeChat::set_online_members(NativeChat::GUILD, {});
    }
}

void AllianceOperationHandler::handle(InPacket &recv) const {
    const int8_t mode = recv.read_byte();

    if (mode == 0x1D) {
        NativeChat::set_online_members(NativeChat::ALLIANCE, {});
        return;
    }

    if (mode == 0x0E) {
        recv.skip(2 * sizeof(int32_t));
        const int32_t id = recv.read_int();
        NativeChat::set_member_online(NativeChat::ALLIANCE, id, recv.read_bool());
        return;
    }

    uint8_t count = 0;

    if (mode == 0x0F) {
        recv.skip(sizeof(int32_t));
        recv.read_string();

        for (int i = 0; i < 5; ++i) {
            recv.read_string();
        }

        count = recv.read_ubyte();
        recv.skip(count * sizeof(int32_t) + sizeof(int32_t) + sizeof(int16_t));
    } else if (mode == 0x0D) {
        count = recv.read_ubyte();
    } else {
        return;
    }

    std::vector<int32_t> online;

    for (uint8_t i = 0; i < count; ++i) {
        auto members = read_guild_members(recv);
        online.insert(online.end(), members.begin(), members.end());
    }

    NativeChat::set_online_members(NativeChat::ALLIANCE, online);
}

void SpouseMapTransferHandler::handle(InPacket &recv) const {
    recv.read_int();
    const int32_t partner = recv.read_int();
    NativeChat::set_spouse(partner, partner > 0);
}

void WhisperReceivedHandler::handle(InPacket &recv) const {
    recv.read_byte();  // 0x12

    std::string sender = recv.read_string();

    recv.read_short();

    std::string message = recv.read_string();

    NativeChat::send_line(sender + "<< " + message,
                                 NativeChat::LineType::GREEN,
                                 NativeChat::FRIEND);
}

void MultiChatReceivedHandler::handle(InPacket &recv) const {
    const int8_t mode = recv.read_byte();
    const std::string sender = recv.read_string();
    const std::string message = recv.read_string();
    NativeChat::Category category;
    NativeChat::LineType type;

    switch (mode) {
        case 0: category = NativeChat::FRIEND; type = NativeChat::LineType::GREEN; break;
        case 1: category = NativeChat::PARTY; type = NativeChat::LineType::LPARTY; break;
        case 2: category = NativeChat::GUILD; type = NativeChat::LineType::LGUILD; break;
        case 3: category = NativeChat::ALLIANCE; type = NativeChat::LineType::LALLIANCE; break;
        default: return;
    }

    NativeChat::send_line(sender + ": " + message, type, category);

    if (mode == 1) {
        for (const PartyMember &member : Party::get().members()) {
            if (member.name == sender) {
                if (auto character = Stage::get().get_character(member.id)) {
                    character->get().speak(sender + ": " + message, true);
                }
                break;
            }
        }
    }
}

void SpouseChatReceivedHandler::handle(InPacket &recv) const {
    const int8_t mode = recv.read_byte();

    if (mode == 4) {
        recv.read_byte();
        NativeChat::set_spouse_online(false);
        NativeChat::send_line(recv.read_string(),
                                     NativeChat::LineType::RED,
                                     NativeChat::SPOUSE);
    } else if (mode == 5) {
        const std::string sender = recv.read_string();
        recv.read_byte();
        NativeChat::send_line(sender + ": " + recv.read_string(),
                                     NativeChat::LineType::LSPOUSE,
                                     NativeChat::SPOUSE);
    }
}

void ChatReceivedHandler::handle(InPacket &recv) const {
    int32_t charid = recv.read_int();

    recv.read_bool();  // 'gm'

    std::string message = recv.read_string();
    int8_t type = recv.read_byte();

    if (auto character = Stage::get().get_character(charid)) {
        message = character->get().get_name() + ": " + message;
        character->get().speak(message);
    }

    auto linetype = static_cast<NativeChat::LineType>(type);

    NativeChat::send_line(message, linetype, NativeChat::GENERAL);
}

void ScrollResultHandler::handle(InPacket &recv) const {
    int32_t cid = recv.read_int();
    bool success = recv.read_bool();
    bool destroyed = recv.read_bool();

    recv.read_short();  // Legendary spirit if 1

    CharEffect::Id effect;
    Messages::Type message;

    if (success) {
        effect = CharEffect::Id::SCROLL_SUCCESS;
        message = Messages::Type::SCROLL_SUCCESS;
    } else {
        effect = CharEffect::Id::SCROLL_FAILURE;

        if (destroyed) {
            message = Messages::Type::SCROLL_DESTROYED;
        } else {
            message = Messages::Type::SCROLL_FAILURE;
        }
    }

    Stage::get().show_character_effect(cid, effect);

    if (Stage::get().is_player(cid)) {
        NativeChat::display_message(
            message,
            success ? NativeChat::LineType::GREEN : NativeChat::LineType::RED);

        UI::get().enable();
    }
}

void ShowItemGainInChatHandler::handle(InPacket &recv) const {
    int8_t mode1 = recv.read_byte();

    if (mode1 == 3) {
        int8_t mode2 = recv.read_byte();

        if (mode2 == 1)  // This is actually 'item gain in chat'
        {
            int32_t itemid = recv.read_int();
            int32_t qty = recv.read_int();

            const ItemData &idata = ItemData::get(itemid);

            if (!idata.is_valid()) {
                return;
            }

            std::string name = idata.get_name();
            std::string message = UIStrings::Status::chat_item_change(name, qty);

            NativeChat::send_line(message,
                                         NativeChat::LineType::BLUE,
                                         NativeChat::BATTLE);
        }
    } else if (mode1 == 4)  // own pet level up
    {
        if (recv.length() < 2) {
            return;
        }
        recv.read_byte();
        const uint8_t index = recv.read_ubyte();
        auto &pets = Stage::get().get_player().get_pets();
        if (index < pets.size() && pets[index].get_itemid()) {
            pets[index].play_levelup();
        }
    } else if (mode1 == 13)  // card effect
    {
        Stage::get().get_player().show_effect_id(CharEffect::Id::MONSTER_CARD);
        Sound(Sound::Name::MONSTER_COLLECTED).play();
    } else if (mode1 == 9)  // quest complete
    {
        // The clear sound comes with the quest status packet.
    } else if (mode1 == 18)  // intro effect
    {
        recv.read_string();  // path
    } else if (mode1 == 23)  // info
    {
        recv.read_string();  // path
        recv.read_int();     // some int
    } else if (mode1 == 10 || mode1 == 11)  // own HP / MP recovery
    {
        int8_t amount = recv.read_byte();

        Stage::get().get_player().show_recovery(amount);
    } else                   // Buff effect
    {
        int32_t skillid = recv.read_int();

        // More bytes, but we don't need them.
        Stage::get().get_combat().show_player_affected_by_buff(skillid);
    }
}
}  // namespace ms