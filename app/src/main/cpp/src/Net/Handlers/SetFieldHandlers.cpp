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
#include "SetFieldHandlers.h"

#include "../../Character/QuestMarkers.h"
#include "../../Configuration.h"
#include "../../Constants.h"
#include "../../Gameplay/Stage.h"
#include "../../IO/UI.h"
#include "../../IO/UITypes/Login/UICharSelect.h"
#include "../../IO/UITypes/UINpcTalk.h"
#include "../../IO/Window.h"
#include "../Packets/GameplayPackets.h"
#include "Helpers/CharacterParser.h"
#include "Helpers/ItemParser.h"
#include "../../Character/Inventory/Inventory.h"
#include "Helpers/LoginParser.h"
#include "../../Timer.h"

namespace ms {
namespace {
auto fn_player_update = []<typename... T>(T && ...args) {
    PlayerUpdatePacket(std::forward<T>(args)...).dispatch();
};
}  // namespace

void SetFieldHandler::transition(int32_t mapid,
                                 uint8_t portalid,
                                 std::optional<Point<int16_t>> spawnpos) const {
    // The map is changing, so a dialog still waiting on an answer must not stand over the new one.
    UINpcTalk::dismiss();
    // The boss gauge belongs to the field being left; the destination resends it if it has one.
    UI::get().remove(UIElement::Type::GAUGE_BOSS);

    Window::get().fadeout(Constants::SCREEN_FADE_MS, [mapid, portalid, spawnpos]() {
        GraphicsGL::get().clear();
        GraphicsGL::get().begin_preload();
        Stage::get().load(mapid, portalid, spawnpos);
        Stage::get().start_preload();
    }, []() {
        if (!Stage::get().preload()) {
            return false;
        }

        Stage::get().transfer_player();
        UI::get().enable();
        Timer::get().start();
        GraphicsGL::get().unlock();
        return true;
    }, [mapid]() {
        PlayerMapTransferPacket(mapid).dispatch();
    });

    UI::get().disable();
    GraphicsGL::get().lock();
    Stage::get().clear();
    Timer::get().start();
}

void SetFieldHandler::handle(InPacket &recv) const {
    Constants::Constants::get().set_viewwidth(Setting<Width>::get().load());
    Constants::Constants::get().set_viewheight(Setting<Height>::get().load());

    int32_t channel = recv.read_int();
    int8_t mode1 = recv.read_byte();
    int8_t mode2 = recv.read_byte();

    if (mode1 == 0 && mode2 == 0) {
        change_map(recv, channel);
    } else {
        set_field(recv);
    }
}

void SetFieldHandler::change_map(InPacket &recv, int32_t) const {
    recv.skip(3);

    int32_t mapid = recv.read_int();
    int8_t portalid = recv.read_byte();
    recv.read_short();  // hp

    // SET_FIELD carries an explicit spawn position when the warp is not tied to a portal
    // (e.g. the return scroll's saved coordinates).
    std::optional<Point<int16_t>> spawnpos;
    if (recv.read_bool()) {
        int32_t x = recv.read_int();
        int32_t y = recv.read_int();
        spawnpos = Point<int16_t>(static_cast<int16_t>(x), static_cast<int16_t>(y));
    }

    // This is the map the server put the character on, so it is where the stats learn it; a channel
    // switch afterwards loads from here.
    Stage::get().get_player().get_stats().set_mapid(mapid);

    transition(mapid, portalid, spawnpos);
}

void SetFieldHandler::set_field(InPacket &recv) const {
    recv.skip(23);

    int32_t cid = recv.read_int();
    auto charselect = UI::get().get_element<UICharSelect>();
    const bool firstLogin = static_cast<bool>(charselect);
    if (firstLogin) {
        const CharEntry &playerentry = charselect->get().get_character(cid);
        if (playerentry.id != cid) {
            return;
        }
        charselect->get().update_character(cid, LoginParser::parse_stats(recv));
        Stage::get().load_player(playerentry,
                                 Configuration::get().get_worldid(),
                                 Configuration::get().get_channelid());
    } else {
        Player &existing = Stage::get().get_player();
        if (existing.get_cid() != cid) {
            return;
        }
        // Channel/cash-shop returns have no character-selection UI. Parse their SET_FIELD
        // instead of discarding it, and use the destination's authoritative map and portal.
        StatsEntry stats = LoginParser::parse_stats(recv);
        for (const auto &[stat, value] : stats.stats) {
            existing.get_stats().set_stat(stat, value);
        }
        existing.get_stats().set_exp(stats.exp);
        existing.get_stats().set_mapid(stats.mapid);
        existing.get_stats().set_portal(stats.portal);
        existing.clear_buffs();
    }

    Player &player = Stage::get().get_player();

    recv.read_byte();  // 'buddycap'

    if (recv.read_bool()) {
        recv.read_string();  // 'linkedname'
    }

    CharacterParser::parse_inventory(recv, player.get_inventory());
    CharacterParser::parse_skillbook(recv, player.get_skills());
    CharacterParser::parse_cooldowns(recv, player);
    CharacterParser::parse_questlog(recv, player.get_quests());
    QuestMarkers::reload();
    CharacterParser::parse_minigame(recv);
    CharacterParser::parse_ring1(recv);
    CharacterParser::parse_ring2(recv);
    CharacterParser::parse_ring3(recv, player.get_cid());
    CharacterParser::parse_teleportrock(recv, player.get_teleport_rock());
    CharacterParser::parse_monsterbook(recv, player.get_monsterbook());
    CharacterParser::parse_nyinfo(recv);
    CharacterParser::parse_areainfo(recv);

    // New servers follow SET_FIELD with CHAR_INFO_PART chunks carrying the unequipped
    // inventories; the trailing count keeps the screen hidden until they are all applied.
    // The character info ends with the legacy trailing short + login timestamp long.
    int16_t pending_parts = 0;
    if (recv.available() >= 12) {
        recv.skip(10);
        pending_parts = recv.read_short();
    }

    player.recalc_stats(true);

    fn_player_update();

    uint8_t portalid = player.get_stats().get_portal();
    int32_t mapid = player.get_stats().get_mapid();

    if (firstLogin) {
        Sound(Sound::Name::GAME_START).play();
    }
    // Rebuild the buff row too: the old session's icons must not keep counting behind black.
    UI::get().change_state(UI::State::GAME);
    transition(mapid, portalid);
    Stage::get().wait_character_info(pending_parts);
}

void CharInfoPartHandler::handle(InPacket &recv) const {
    const int16_t remaining = recv.read_short();
    const uint8_t count = recv.read_ubyte();
    Player &player = Stage::get().get_player();
    Inventory &inventory = player.get_inventory();

    for (uint8_t i = 0; i < count; i++) {
        const InventoryType::Id type = InventoryType::by_value(recv.read_byte());
        const int16_t pos = recv.read_short();
        ItemParser::parse_item(recv, type, pos, inventory);
    }

    Stage::get().advance_character_info(remaining);
    if (remaining <= 0) {
        // Deferred tabs include bullets and equipment; recompute derived stats once the
        // whole character has arrived.
        player.recalc_stats(true);
        QuestMarkers::invalidate();
    }
}
}  // namespace ms