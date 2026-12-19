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

#include "../../Data/ItemData.h"
#include "../../Character/QuestMarkers.h"
#include "../../Gameplay/Stage.h"
#include "../../IO/UI.h"
#include "../../IO/NativeChat.h"
#include "../../IO/UITypes/UIStatusMessenger.h"

namespace ms {
namespace {
std::vector<int32_t> read_party_members(InPacket &recv) {
    std::array<int32_t, 6> ids;
    std::array<int32_t, 6> channels;

    for (int32_t &id : ids) {
        id = recv.read_int();
    }

    recv.skip(6 * 13 + 6 * sizeof(int32_t) + 6 * sizeof(int32_t));

    for (int32_t &channel : channels) {
        channel = recv.read_int();
    }

    recv.skip(sizeof(int32_t) + 6 * sizeof(int32_t) + 6 * 4 * sizeof(int32_t));

    std::vector<int32_t> online;
    online.reserve(ids.size());

    for (size_t i = 0; i < ids.size(); ++i) {
        if (ids[i] != 0 && channels[i] >= 0) {
            online.push_back(ids[i]);
        }
    }

    return online;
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
        recv.skip(13 + 3 * sizeof(int32_t));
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
            show_status(Color::Name::WHITE, "背包已满，无法再拾取物品。");
        } else if (mode2 == -2) {
            show_status(Color::Name::WHITE, "该物品当前无法拾取。");
        } else if (mode2 == -3) {
            if (recv.length() < 3 * sizeof(int32_t)) {
                return;
            }
            const int32_t mapid = recv.read_int();
            const int32_t oid = recv.read_int();
            const int32_t retry_after_ms = recv.read_int();
            Stage::get().note_pickup_failure(mapid, oid, retry_after_ms);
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
                case InventoryType::Id::EQUIP: tab = "Eqp"; break;
                case InventoryType::Id::USE: tab = "Use"; break;
                case InventoryType::Id::SETUP: tab = "Setup"; break;
                case InventoryType::Id::ETC: tab = "Etc"; break;
                case InventoryType::Id::CASH: tab = "Cash"; break;
                default: tab = "UNKNOWN"; break;
            }

            // TODO: show_status(Color::Name::WHITE, "You have lost items in the
            // " + tab + " tab (" + name + " " + std::to_string(qty) + ")");

            if (qty < 0) {
                show_status(Color::Name::WHITE,
                            "You have lost an item in the " + tab + " tab ("
                                + name + ")");
            } else if (qty == 1) {
                show_status(Color::Name::WHITE,
                            "You have gained an item in the " + tab + " tab ("
                                + name + ")");
            } else {
                show_status(Color::Name::WHITE,
                            "You have gained items in the " + tab + " tab ("
                                + name + " " + std::to_string(qty) + ")");
            }
        } else if (mode2 == 1) {
            recv.skip(1);

            int32_t gain = recv.read_int();
            std::string sign = (gain < 0) ? "-" : "+";

            show_status(
                Color::Name::WHITE,
                "You have gained mesos (" + sign + std::to_string(gain) + ")");
        } else {
            show_status(Color::Name::RED,
                        "Mode: 0, Mode 2: " + std::to_string(mode2)
                            + " is not handled.");
        }
    } else if (mode == 1) {
        const int16_t quest_id = recv.read_short();
        const int8_t status = recv.read_byte();
        QuestLog &quests = Stage::get().get_player().get_quests();

        if (status == 2) {
            quests.add_completed(quest_id, recv.read_long());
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
        int32_t bonus1 = recv.read_int();

        recv.read_short();
        recv.read_int();   // bonus 2
        recv.read_bool();  // 'event or party'
        recv.read_int();   // bonus 3
        recv.read_int();   // bonus 4
        recv.read_int();   // bonus 5

        std::string message =
            "You have gained experience (+" + std::to_string(gain) + ")";

        if (inchat) {
            show_status(Color::Name::RED, "Mode: 3, inchat is not handled.");
        } else {
            show_status(white ? Color::Name::WHITE : Color::Name::YELLOW,
                        message);

            if (bonus1 > 0) {
                show_status(Color::Name::YELLOW,
                            "+ Bonus EXP (+" + std::to_string(bonus1) + ")");
            }
        }
    } else if (mode == 4) {
        int32_t gain = recv.read_int();
        std::string sign = (gain < 0) ? "-" : "+";

        // TODO: Lose fame?
        show_status(
            Color::Name::WHITE,
            "You have gained fame. (" + sign + std::to_string(gain) + ")");
    } else {
        show_status(Color::Name::RED,
                    "Mode: " + std::to_string(mode) + " is not handled.");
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

        NativeChat::send_line("[Notice] " + message,
                              NativeChat::LineType::BLUE,
                              NativeChat::NOTICE);
    } else if (type == 8) {
        // A notice this project defines for itself: the server's way of saying a thing the player
        // just tried didn't work, in the same red the interface uses for a skill that fell through.
        NativeChat::send_line(message, NativeChat::LineType::RED,
                              NativeChat::BATTLE);
    } else if (type == 7) {
        recv.read_int();  // npcid
    }
}

void WeekEventMessageHandler::handle(InPacket &recv) const {
    recv.read_byte();  // TODO: Always 0xFF, Check this!

    std::string message = recv.read_string();

    static const std::string MAPLETIP = "[MapleTip]";

    if (message.substr(0, MAPLETIP.length()).compare("[MapleTip]")) {
        message = "[Notice] " + message;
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
        constexpr size_t entry_size = sizeof(int32_t) + 13 + 1 + sizeof(int32_t)
                                      + 13 + sizeof(int32_t);

        if (recv.length() < entry_size + sizeof(int32_t) * (count - i)) {
            break;
        }

        const int32_t id = recv.read_int();
        recv.read_padded_string(13);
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
    const int8_t mode = recv.read_byte();

    if (mode == 0x1B) {
        return;
    }

    recv.skip(sizeof(int32_t));

    if (mode == 0x0C) {
        recv.skip(sizeof(int32_t));
        const uint8_t disbanded = recv.read_ubyte();

        if (disbanded == 0) {
            recv.skip(sizeof(int32_t));
            NativeChat::set_online_members(NativeChat::PARTY, {});
            return;
        }

        recv.read_byte();
        recv.read_string();
    } else if (mode == 0x0F) {
        recv.read_string();
    } else if (mode != 0x07) {
        return;
    }

    NativeChat::set_online_members(NativeChat::PARTY, read_party_members(recv));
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
        recv.skip(13 + 3 * sizeof(int32_t));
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
        NativeChat::display_message(message, NativeChat::LineType::RED);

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
            std::string message = qty < 0
                                      ? "丢弃物品：" + name + "（"
                                            + std::to_string(-qty) + "）"
                                      : "获得物品：" + name + "（"
                                            + std::to_string(qty) + "）";

            NativeChat::send_line(message,
                                         NativeChat::LineType::BLUE,
                                         NativeChat::BATTLE);
        }
    } else if (mode1 == 13)  // card effect
    {
        Stage::get().get_player().show_effect_id(CharEffect::Id::MONSTER_CARD);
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