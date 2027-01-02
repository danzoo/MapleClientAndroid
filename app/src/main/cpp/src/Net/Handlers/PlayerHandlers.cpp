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
#include "PlayerHandlers.h"

#include "../../Constants.h"
#include "../../Character/Player.h"
#include "../../Character/QuestAlarm.h"
#include "../../Character/QuestMarkers.h"
#include "../../Data/SkillData.h"
#include "../../Character/SkillId.h"
#include "../../Gameplay/Stage.h"
#include "../../IO/UI.h"
#include "../../IO/VirtualGamepad.h"
#include "../../IO/UITypes/UIBuffList.h"
#include "../../IO/UITypes/UIMonsterBook.h"
#include "../../IO/UITypes/UINpcTalk.h"
#include "../../IO/UITypes/UISkillBook.h"
#include "../../IO/UITypes/UIStatsInfo.h"
#include "../../IO/Window.h"
#include "Helpers/LoginParser.h"
#include "../../IO/NativeChat.h"
#include "../../IO/UIStrings.h"
#include "../../Net/Packets/LoginPackets.h"
#include "../../Net/PacketProcessor.h"
#include "../Packets/GameplayPackets.h"

namespace ms {
namespace {
auto fn_player_login = []<typename... T>(T && ...args) {
    PlayerLoginPacket(std::forward<T>(args)...).dispatch();
};
}  // namespace

void ChangeChannelHandler::handle(InPacket &recv) const {
    auto [ip, port] = LoginParser::parse_login(recv);
    Player &player = Stage::get().get_player();

    UINpcTalk::dismiss();
    UI::get().disable();
    // Reconnect first, then let the destination SET_FIELD select the map and own the fade.
    PacketProcessor::get().reconnect(ip, port);
    fn_player_login(player.get_cid());
}

void ChangeStatsHandler::handle(InPacket &recv) const {
    // The first byte is the server's enableActions flag, not an item reaction. An empty update
    // (no stat mask) with it set is how the server says a conversation is disposed and actions are
    // free again; a real stat change carries a non-zero mask.
    bool enable_actions = recv.read_bool();
    int32_t updatemask = recv.read_int();

    bool recalculate = false;

    for (auto [stat_id, stat_mask] : MapleStat::codes) {
        if (updatemask & stat_mask) {
            recalculate |= handle_stat(stat_id, recv);
        }
    }

    if (recalculate) {
        Stage::get().get_player().recalc_stats(false);
    }

    if (enable_actions && updatemask == 0) {
        UINpcTalk::end_conversation();
    }

    UI::get().enable();
}

bool ChangeStatsHandler::handle_stat(MapleStat::Id stat, InPacket &recv) const {
    Player &player = Stage::get().get_player();

    bool recalculate = false;

    switch (stat) {
        case MapleStat::Id::SKIN:
            player.change_look(stat, recv.read_short());
            break;
        case MapleStat::Id::FACE:
        case MapleStat::Id::HAIR:
            player.change_look(stat, recv.read_int());
            break;
        case MapleStat::Id::LEVEL:
            player.change_level(recv.read_ubyte());
            QuestMarkers::invalidate();
            break;
        case MapleStat::Id::JOB:
            player.change_job(recv.read_ushort());
            QuestMarkers::invalidate();
            break;
        case MapleStat::Id::HP: {
            int16_t current_hp = recv.read_short();
            player.get_stats().set_stat(stat, current_hp);
            recalculate = true;
            // Dying stays on the map as a tombstone: ask whether to return instead of warping
            // straight away, and only send the warp request when the player confirms.
            if (current_hp <= 0 && !player.is_dead()) {
                player.set_state(Char::State::DIED);
                Stage::get().start_death_prompt_delay();
            }
            break;
        }
        case MapleStat::Id::EXP:
            player.get_stats().set_exp(recv.read_int());
            break;
        case MapleStat::Id::MESO:
            player.get_inventory().set_meso(recv.read_int());
            QuestMarkers::invalidate();
            break;
        case MapleStat::Id::PET: {
            std::array<int64_t, 3> uniqueids;
            for (auto &uniqueid : uniqueids) {
                uniqueid = recv.read_long();
            }
            player.reorder_pets(uniqueids);
            break;
        }
        case MapleStat::Id::GACHAEXP:
            // Not exposed by this client, but the field still occupies four bytes.
            recv.read_int();
            break;
        default:
            player.get_stats().set_stat(stat, recv.read_short());
            recalculate = true;
            break;
    }

    bool update_statsinfo = need_statsinfo_update(stat);

    if (update_statsinfo && !recalculate) {
        if (auto statsinfo = UI::get().get_element<UIStatsInfo>()) {
            statsinfo->get().update_stat(stat);
        }
    }

    bool update_skillbook = need_skillbook_update(stat);

    if (update_skillbook) {
        int16_t value = player.get_stats().get_stat(stat);

        if (auto skillbook = UI::get().get_element<UISkillBook>()) {
            skillbook->get().update_stat(stat, value);
        }
    }

    return recalculate;
}

bool ChangeStatsHandler::need_statsinfo_update(MapleStat::Id stat) const {
    switch (stat) {
        case MapleStat::Id::LEVEL:
        case MapleStat::Id::EXP:
        case MapleStat::Id::JOB:
        case MapleStat::Id::STR:
        case MapleStat::Id::DEX:
        case MapleStat::Id::INT:
        case MapleStat::Id::LUK:
        case MapleStat::Id::HP:
        case MapleStat::Id::MAXHP:
        case MapleStat::Id::MP:
        case MapleStat::Id::MAXMP:
        case MapleStat::Id::AP: return true;
        default: return false;
    }
}

bool ChangeStatsHandler::need_skillbook_update(MapleStat::Id stat) const {
    switch (stat) {
        case MapleStat::Id::JOB:
        case MapleStat::Id::SP: return true;
        default: return false;
    }
}

void BuffHandler::handle(InPacket &recv) const {
    uint64_t firstmask = recv.read_long();
    uint64_t secondmask = recv.read_long();

    // BATTLESHIP is a composite mask, not an individual status bit.
    if (secondmask == Buffstat::second_codes.at(Buffstat::BATTLESHIP)) {
        handle_buff(recv, Buffstat::BATTLESHIP);
        return;
    }

    auto handle_mask = [&](uint64_t mask, const auto &codes) {
        for (uint64_t bit = 1; bit != 0; bit <<= 1) {
            if (!(mask & bit)) {
                continue;
            }

            Buffstat::Id stat = Buffstat::NONE;
            for (const auto &[buff_id, code] : codes) {
                // Exact equality excludes composite masks. Choose the lowest enum id
                // for aliases (HANDS, COMBO, PICKPOCKET), independent of hash order.
                if (code == bit && (stat == Buffstat::NONE || buff_id < stat)) {
                    stat = buff_id;
                }
            }

            // NONE lets apply skip an unknown entry, while cancel consumes no data.
            handle_buff(recv, stat);
        }
    };

    // giveBuff writes second-mask statuses first, then first-mask statuses,
    // with each group ordered from the lowest bit to the highest bit.
    handle_mask(secondmask, Buffstat::second_codes);
    handle_mask(firstmask, Buffstat::first_codes);

    Stage::get().get_player().recalc_stats(false);
}

void ApplyBuffHandler::handle_buff(InPacket &recv, Buffstat::Id bs) const {
    if (bs == Buffstat::NONE) {
        recv.skip(14);  // Unknown status: short value + int source + int duration (ms) + int total (ms).
        return;
    }

    if (Buffstat::is_disease(bs)) {
        int16_t value = recv.read_short();
        int16_t skillid = recv.read_short();
        int16_t skill_level = recv.read_short();
        int32_t duration = recv.read_int();

        if (!Stage::get().get_player().has_buff(bs)) {
            Stage::get().get_combat().show_player_disease(skillid, skill_level);
        }

        Stage::get().get_player().give_buff({ bs, value, skillid, duration });
    } else {
        int16_t value = recv.read_short();
        int32_t skillid = recv.read_int();
        int32_t duration = recv.read_int();
        int32_t total = recv.read_int();

        Stage::get().get_player().give_buff({ bs, value, skillid, duration });

        // 能量获得 is drawn by the overhead energy gauge, not the buff icon row.
        if (bs != Buffstat::Id::ENERGY_CHARGE) {
            if (auto bufflist = UI::get().get_element<UIBuffList>()) {
                bufflist->get().add_buff(SkillId::buff_icon_source(skillid),
                                         duration,
                                         total);
            }
        }
    }
}

void CancelBuffHandler::handle_buff(InPacket &, Buffstat::Id bs) const {
    if (bs == Buffstat::NONE) {
        return;
    }

    const int32_t skillid = Stage::get().get_player().cancel_buff(bs);

    if (bs == Buffstat::Id::ENERGY_CHARGE) {
        return;
    }

    if (bs == Buffstat::Id::COMBO && skillid == SkillId::COMBO) {
        if (auto bufflist = UI::get().get_element<UIBuffList>()) {
            bufflist->get().remove_buff(SkillId::buff_icon_source(skillid));
        }
        return;
    }

    if (skillid > 0) {
        const int32_t icon_id = SkillId::buff_icon_source(skillid);
        // Mount buffs arrive named by the mount item id but use the riding
        // skill's icon, so map before deciding whether to drop the icon.
        if (icon_id != skillid) {
            if (auto bufflist = UI::get().get_element<UIBuffList>()) {
                bufflist->get().remove_buff(icon_id);
            }
            return;
        }

        // The buff list is keyed by source id, not stat, so a summon cancelled when a new one
        // replaces it would keep its icon until the old timer ran out. The wire mask also aliases
        // SUMMON to COMBO (PUPPET to PICKPOCKET), so identify the summon by its skill instead.
        if (SkillData::get(skillid).is_summon()) {
            if (auto bufflist = UI::get().get_element<UIBuffList>()) {
                bufflist->get().remove_buff(skillid);
            }
        }
    }
}

void RecalculateStatsHandler::handle(InPacket &) const {
    Stage::get().get_player().recalc_stats(false);
}

void UpdateSkillHandler::handle(InPacket &recv) const {
    recv.skip(3);

    int32_t skillid = recv.read_int();
    int32_t level = recv.read_int();
    int32_t masterlevel = recv.read_int();
    int64_t expire = recv.read_long();

    Stage::get().get_player().change_skill(skillid, level, masterlevel, expire);

    if (auto skillbook = UI::get().get_element<UISkillBook>()) {
        skillbook->get().update_skills(skillid);
    }

    UI::get().enable();
}

void FameResponseHandler::handle(InPacket &recv) const {
    std::string message;

    switch (auto result = recv.read_byte()) {
        case FameResponseHandler::Result::SUCCESS_GIVE: {
            auto char_name = recv.read_string();
            int8_t mode = recv.read_byte();
            auto new_fame = recv.read_ushort();
            recv.skip_byte();
            message = UIStrings::Fame::gave(char_name, mode == 1);
        } break;
        case FameResponseHandler::Result::SUCCESS_RECV: {
            auto from_char_name = recv.read_string();
            int8_t mode = recv.read_byte();
            message = UIStrings::Fame::received(from_char_name, mode == 1);
        } break;
        case FameResponseHandler::Result::ALREADY_FAMED_TODAY:
            message = UIStrings::Fame::ALREADY_TODAY;
            break;
        case FameResponseHandler::Result::FAMED_CHAR_TOO_RECENTLY:
            message = UIStrings::Fame::TOO_RECENTLY;
            break;
        case FameResponseHandler::Result::TOO_LOW_LEVEL:
            message = UIStrings::Fame::TOO_LOW_LEVEL;
            break;
        case FameResponseHandler::Result::INCORRECT_USERNAME:
            message = UIStrings::Fame::INCORRECT_USERNAME;
            break;
        case FameResponseHandler::Result::UNEXPECTED_ERROR:
            message = UIStrings::Fame::UNEXPECTED_ERROR;
            break;
        default: break;
    }

    if (!message.empty()) {
        NativeChat::send_line(message, NativeChat::LineType::RED, NativeChat::BATTLE);
    }
}

void SkillMacrosHandler::handle(InPacket &recv) const {
    uint8_t size = recv.read_ubyte();

    for (int i = 0; i < size; i++) {
        recv.read_string();  // name
        recv.read_byte();    // 'shout' byte
        recv.read_int();     // skill 1
        recv.read_int();     // skill 2
        recv.read_int();     // skill 3
    }
}

void AddCooldownHandler::handle(InPacket &recv) const {
    int32_t skill_id = recv.read_int();
    int16_t cooltime = recv.read_short();

    Stage::get().get_player().add_cooldown(skill_id, cooltime);
}

void KeymapHandler::handle(InPacket &recv) const {
    recv.skip(1);

    // A row the arriving character has no binding for carries type 0, which the editor path
    // ignores rather than erasing, so the table has to start empty or the character who was
    // logged in before leaves his skills in this character's quick slots.
    UI::get().get_keyboard().reset();

    // 210 virtual gamepad rows plus the quest alarm's 5 rows (210-214): ids 100-131 are the
    // quick-slot bar's 32 virtual cells, ids 132-155 the controller's original 24 slots, ids
    // 160-197 the on-screen pad's original 19 layout and 19 style rows, ids 198-201 the four
    // screen-only buttons' controller slots, ids 202-209 those buttons' own layout and style
    // rows and ids 210-214 the quest progress window's position/state/tracked rows; all of them
    // are stored per character. The packet is positional, so this has to reach as far as the
    // server's getKeymap loop. Reading by remaining length keeps an older server's shorter
    // packet working too.
    QuestAlarm::begin_keymap();

    int rows = 0;

    for (; rows < QuestAlarm::KEYMAP_END && recv.length() >= 5; rows++) {
        uint8_t type = recv.read_ubyte();
        int32_t action = recv.read_int();

        UI::get().add_keymapping(static_cast<uint8_t>(rows), type, action);
    }

    if (rows >= VirtualGamepad::KEYMAP_END) {
        VirtualGamepad::get().finish_keymap();
    }

    QuestAlarm::finish_keymap();
}

void AutoHpPotHandler::handle(InPacket &recv) const {
    UI::get().get_keyboard().set_autopot(91, recv.read_int());
}

void AutoMpPotHandler::handle(InPacket &recv) const {
    UI::get().get_keyboard().set_autopot(92, recv.read_int());
}

void MonsterBookSetCardHandler::handle(InPacket &recv) const {
    recv.read_byte();  // 0 = already full, 1 = level gained
    const int32_t card_id = recv.read_int();
    const int32_t level = recv.read_int();

    Stage::get().get_player().get_monsterbook().set_card(
        card_id,
        static_cast<int8_t>(level));
}

void MonsterBookSetCoverHandler::handle(InPacket &recv) const {
    const int32_t card_id = recv.read_int();

    Stage::get().get_player().get_monsterbook().set_cover(card_id);
}

void OpenUiHandler::handle(InPacket &recv) const {
    const uint8_t ui = recv.read_ubyte();

    switch (ui) {
        case 0x09:
            UI::get().emplace<UIMonsterBook>();
            break;
        default: break;
    }
}

void MonsterBookKillsHandler::handle(InPacket &recv) const {
    const uint8_t mode = recv.read_ubyte();
    const int16_t count = recv.read_short();
    MonsterBook &book = Stage::get().get_player().get_monsterbook();

    if (mode == 1) {
        book.clear_kills();
    }

    for (int16_t i = 0; i < count; i++) {
        const int32_t mob_id = recv.read_int();
        const int32_t kills = recv.read_int();
        book.set_kill(mob_id, kills);
    }
}

void MonsterBookDropsHandler::handle(InPacket &recv) const {
    const int32_t mob_id = recv.read_int();
    const int16_t count = recv.read_short();
    std::vector<int32_t> item_ids;
    if (count > 0) {
        item_ids.reserve(static_cast<size_t>(count));
    }
    for (int16_t i = 0; i < count; i++) {
        item_ids.push_back(recv.read_int());
    }

    if (auto book = UI::get().get_element<UIMonsterBook>()) {
        book->get().receive_drops(mob_id, std::move(item_ids));
    }
}
}  // namespace ms