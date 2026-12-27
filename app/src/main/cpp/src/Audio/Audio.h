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

#include <cstdint>
#include <imgwz/node.hpp>
#include <unordered_map>

#include "../Error.h"
#include "../MSClient.h"
#include "../Template/EnumMap.h"

namespace ms {
class Sound {
public:
    // Preloaded sounds
    enum Name {
        /// UI
        BUTTON_CLICK,
        TOOLTIP,  // UI.img/BtMouseOver, the hover pop, now played when a preview pops up on a tap
        CHAR_SELECT,
        DLG_NOTICE,
        MENU_DOWN,
        MENU_UP,
        SCROLL_UP,
        SELECT_MAP,
        TAB,
        WORLD_SELECT,
        DRAG_START,
        DRAG_END,
        WORLD_MAP_OPEN,
        WORLD_MAP_CLOSE,
        MONSTER_COLLECTED,

        /// Login
        GAME_START,

        /// Game
        JUMP,
        DROP,
        PICKUP,
        PORTAL,
        LEVEL_UP,
        JOB_CHANGE,
        TOMBSTONE,
        QUEST_ALERT,
        QUEST_CLEAR,
        LENGTH
    };

    Sound(Name name);
    Sound(int32_t itemid);
    Sound(const img::node &src);
    Sound();

    void play(float volume = 1.0f) const;

    // Start a looping playback of this sample on a free channel. Returns the channel
    // handle (0 when unavailable); hand it to stop_channel() to end the loop.
    uint32_t play_loop(float volume = 1.0f) const;

    // Playback length of this sample in seconds; 0 when unknown/invalid.
    double duration_seconds() const;

    // Stop a looping channel started by play_loop().
    static void stop_channel(uint32_t channel);

    // Fade a channel's volume to zero over fade_ms and stop it when the slide ends.
    static void fade_out_channel(uint32_t channel, uint32_t fade_ms);

    static Error init();
    static void close();
    static bool set_sfxvolume(uint8_t volume);

    static void pause();
    static void resume();

private:
    size_t id_;

    static void play(size_t id, float volume);

    static size_t add_sound(const img::node &src);
    static void add_sound(Name name, const img::node &src);
    static void add_sound(const std::string &itemid, const img::node &src);

    static std::string format_id(int32_t itemid);

    static std::unordered_map<size_t, uint64_t> samples_;
    static EnumMap<Name, size_t> soundids_;
    static std::unordered_map<std::string, size_t> itemids_;
};

class Music {
public:
    Music(std::string path);

    void play() const;
    void play_once() const;

    static Error init();
    static bool set_bgmvolume(uint8_t volume);
    static void update_context();

private:
    std::string path_;
};
}  // namespace ms