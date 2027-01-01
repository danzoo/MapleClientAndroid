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
#include "TestingHandlers.h"

#include "../../Gameplay/Stage.h"
#include "../../IO/UI.h"
#include "../../IO/UITypes/Login/UILoginNotice.h"
#include "../../IO/UITypes/UIGaugeBoss.h"

namespace ms {
void CheckSpwResultHandler::handle(InPacket &recv) const {
    auto reason = recv.read_byte();

    if (reason == 0) {
        UI::get().emplace<UILoginNotice>(UILoginNotice::Message::INCORRECT_PIC);
    } else {
        std::cout << "[CheckSpwResultHandler]: Unknown reason: [" << reason
                  << "]" << std::endl;
    }

    UI::get().enable();
}

void FieldEffectHandler::handle(InPacket &recv) const {
    auto rand = recv.read_byte();

    // Effect
    if (rand == 3) {
        std::string path = recv.read_string();
        Stage::get().add_effect(path);
    } else if (rand == 5) {
        int32_t mob_id = recv.read_int();
        int32_t curr_hp = recv.read_int();
        int32_t max_hp = recv.read_int();
        uint8_t tag_color = recv.read_ubyte();
        uint8_t tag_bg_color = recv.read_ubyte();

        float percent = float(curr_hp) / max_hp;

        if (curr_hp == -1) {
            UI::get().remove(UIElement::Type::GAUGE_BOSS);
        } else {
            if (max_hp > 0) {
                int hp_percent = static_cast<int>(percent * 100.0f);
                if (hp_percent < 0) {
                    hp_percent = 0;
                } else if (hp_percent > 100) {
                    hp_percent = 100;
                }
                Stage::get().get_mobs().set_boss_hp_percent(
                    mob_id, static_cast<int8_t>(hp_percent));
            }

            if (auto elem = UI::get().get_element<UIGaugeBoss>()) {
                elem->get().update(percent);
            } else {
                UI::get().emplace<UIGaugeBoss>(800,
                                               tag_color,
                                               tag_bg_color,
                                               mob_id,
                                               percent);
            }
        }
    } else {
        std::cout << "[FieldEffectHandler]: Unknown value: [" << rand << "]"
                  << std::endl;
    }
}

void ClockHandler::handle(InPacket &recv) const {
    const uint8_t type = recv.read_ubyte();

    if (type == 1) {
        const uint8_t hour = recv.read_ubyte();
        const uint8_t minute = recv.read_ubyte();
        const uint8_t second = recv.read_ubyte();
        Stage::get().set_map_clock(hour, minute, second);
    } else if (type == 2) {
        const int32_t seconds = recv.read_int();
        Stage::get().set_map_clock_countdown(seconds);
    }
}

void StopClockHandler::handle(InPacket &recv) const {
    recv.skip(1);
    Stage::get().clear_map_clock();
}
}  // namespace ms