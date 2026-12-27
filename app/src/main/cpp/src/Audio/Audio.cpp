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
#include "Audio.h"

#include <bass.h>

#include <android/log.h>
#include <imgwz/audio.hpp>
#include <imgwz/wz.hpp>
#include <chrono>
#include <utility>

#include "../Configuration.h"

namespace ms {
namespace {
//! The blob is a 51-byte DirectSound GUID, one length byte, that many bytes of
//! WAVEFORMATEX, then the audio. Only the payload is loadable.
constexpr std::uint32_t guid_len = 51;

//! One physical drop can reach the audio layer from several directions: the client's own request,
//! the server's echo, the paired mod=0/mod=1 broadcasts for a single item, and a whole mob's loot
//! burst. BASS opens an overlapping channel for every call, so the short "DropItem" clatter -
//! already a handful of impacts on its own - turned into a rapid burst of what sounded like many
//! throws. Gate ONLY this sample, and only for a window long enough to catch a network echo or a
//! duplicated callback; a genuinely separate throw a moment later still sounds on its own.
constexpr auto drop_sound_dedup = std::chrono::milliseconds(200);

void CALLBACK fade_out_done(HSYNC, DWORD channel, DWORD, void *) {
    BASS_ChannelStop(channel);
    BASS_ChannelSetAttribute(channel, BASS_ATTRIB_VOL, 1.0f);
}

std::uint16_t le16(const std::uint8_t *p) {
    return static_cast<std::uint16_t>(p[0] | (p[1] << 8));
}

std::uint32_t le32(const std::uint8_t *p) {
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8)
           | (static_cast<std::uint32_t>(p[2]) << 16)
           | (static_cast<std::uint32_t>(p[3]) << 24);
}
}  // namespace

Sound::Sound(Name name) : id_(soundids_[name]) {}

Sound::Sound(int32_t itemid) {
    auto fitemid = format_id(itemid);

    if (itemids_.find(fitemid) != itemids_.end()) {
        id_ = itemids_.at(fitemid);
    } else {
        auto pid = (10000 * (itemid / 10000));
        auto fpid = format_id(pid);

        if (itemids_.find(fpid) != itemids_.end()) {
            id_ = itemids_.at(fpid);
        } else {
            id_ = itemids_.at("02000000");
        }
    }
}

Sound::Sound(const img::node &src) : id_(add_sound(src)) {}

Sound::Sound() : id_(0) {}

void Sound::play(float volume) const {
    if (id_ > 0) {
        play(id_, volume);
    }
}

uint32_t Sound::play_loop(float volume) const {
    if (id_ == 0 || !samples_.count(id_)) {
        return 0;
    }

    auto channel = BASS_SampleGetChannel(
        static_cast<HSAMPLE>(samples_.at(id_)), false);

    if (!channel) {
        return 0;
    }

    BASS_ChannelSetAttribute(channel, BASS_ATTRIB_VOL, volume);

    // BASS loops the sample buffer back-to-back with no gap between passes.
    BASS_ChannelFlags(channel, BASS_SAMPLE_LOOP, BASS_SAMPLE_LOOP);
    BASS_ChannelPlay(channel, true);

    return static_cast<uint32_t>(channel);
}

double Sound::duration_seconds() const {
    if (id_ == 0 || !samples_.count(id_)) {
        return 0.0;
    }

    const HSAMPLE sample = static_cast<HSAMPLE>(samples_.at(id_));
    const auto channel = BASS_SampleGetChannel(sample, false);

    if (channel) {
        const QWORD length = BASS_ChannelGetLength(channel, BASS_POS_BYTE);
        const double seconds = BASS_ChannelBytes2Seconds(channel, length);
        BASS_ChannelStop(channel);

        if (seconds > 0.0) {
            return seconds;
        }
    }

    BASS_SAMPLE info {};
    if (BASS_SampleGetInfo(sample, &info) && info.freq > 0 && info.chans > 0) {
        const double bytes_per_sample =
            (info.flags & BASS_SAMPLE_FLOAT) ? 4.0
            : (info.flags & BASS_SAMPLE_8BITS) ? 1.0 : 2.0;
        return static_cast<double>(info.length)
               / (static_cast<double>(info.freq) * info.chans * bytes_per_sample);
    }

    return 0.0;
}

void Sound::stop_channel(uint32_t channel) {
    if (channel != 0) {
        BASS_ChannelStop(static_cast<HCHANNEL>(channel));
    }
}

void Sound::fade_out_channel(uint32_t channel, uint32_t fade_ms) {
    if (channel == 0) {
        return;
    }

    const DWORD handle = static_cast<DWORD>(channel);

    if (fade_ms == 0) {
        BASS_ChannelStop(handle);
        return;
    }

    const HSYNC sync = BASS_ChannelSetSync(
        handle, BASS_SYNC_SLIDE | BASS_SYNC_ONETIME, 0, &fade_out_done, nullptr);

    if (!BASS_ChannelSlideAttribute(handle, BASS_ATTRIB_VOL, 0.0f, fade_ms)) {
        if (sync) {
            BASS_ChannelRemoveSync(handle, sync);
        }

        BASS_ChannelStop(handle);
    }
}

Error Sound::init() {
    if (!BASS_Init(-1, 44100, 0, nullptr, 0)) {
        return Error::Code::AUDIO;
    }

    img::node uisrc = img::wz::sound["UI.img"];

    add_sound(Sound::Name::BUTTON_CLICK, uisrc["BtMouseClick"]);
    add_sound(Sound::Name::TOOLTIP, uisrc["BtMouseOver"]);
    add_sound(Sound::Name::CHAR_SELECT, uisrc["CharSelect"]);
    add_sound(Sound::Name::DLG_NOTICE, uisrc["DlgNotice"]);
    add_sound(Sound::Name::MENU_DOWN, uisrc["MenuDown"]);
    add_sound(Sound::Name::MENU_UP, uisrc["MenuUp"]);
    add_sound(Sound::Name::SCROLL_UP, uisrc["ScrollUp"]);
    add_sound(Sound::Name::SELECT_MAP, uisrc["SelectMap"]);
    add_sound(Sound::Name::TAB, uisrc["Tab"]);
    add_sound(Sound::Name::WORLD_SELECT, uisrc["WorldSelect"]);
    add_sound(Sound::Name::DRAG_START, uisrc["DragStart"]);
    add_sound(Sound::Name::DRAG_END, uisrc["DragEnd"]);
    add_sound(Sound::Name::WORLD_MAP_OPEN, uisrc["WorldmapOpen"]);
    add_sound(Sound::Name::WORLD_MAP_CLOSE, uisrc["WorldmapClose"]);
    add_sound(Sound::Name::MONSTER_COLLECTED, uisrc["MonsterCollected"]);
    add_sound(Sound::Name::QUEST_ALERT, uisrc["Invite"]);

    img::node gamesrc = img::wz::sound["Game.img"];

    add_sound(Sound::Name::GAME_START, gamesrc["GameIn"]);
    add_sound(Sound::Name::JUMP, gamesrc["Jump"]);
    add_sound(Sound::Name::DROP, gamesrc["DropItem"]);
    add_sound(Sound::Name::PICKUP, gamesrc["PickUpItem"]);
    add_sound(Sound::Name::PORTAL, gamesrc["Portal"]);
    add_sound(Sound::Name::LEVEL_UP, gamesrc["LevelUp"]);
    add_sound(Sound::Name::JOB_CHANGE, gamesrc["JobChanged"]);
    add_sound(Sound::Name::TOMBSTONE, gamesrc["Tombstone"]);
    add_sound(Sound::Name::QUEST_CLEAR, gamesrc["QuestClear"]);

    img::node itemsrc = img::wz::sound["Item.img"];

    for (const auto &node : itemsrc) {
        add_sound(node.name(), node["Use"]);
    }

    uint8_t volume = Setting<SFXVolume>::get().load();

    if (!set_sfxvolume(volume)) {
        return Error::Code::AUDIO;
    }

    return Error::Code::NONE;
}

void Sound::close() {
    BASS_Free();
}

void Sound::pause() {
    BASS_Pause();
}

void Sound::resume() {
    if (BASS_Start()) {
        return;
    }

    int error = BASS_ErrorGetCode();

    // Android can take the output stream away while the app is in the background; BASS then
    // pauses the device on its own and refuses to start again until it is reinitialized. The
    // REINIT flag rebuilds the output while keeping every loaded sample and stream handle.
    if (error == BASS_ERROR_REINIT) {
        const int device = static_cast<int>(BASS_GetDevice());

        if (device > 0
            && BASS_Init(device, 44100, BASS_DEVICE_REINIT, nullptr, nullptr)
            && BASS_Start()) {
            return;
        }

        error = BASS_ErrorGetCode();
    }

    __android_log_print(ANDROID_LOG_WARN, "Audio", "BASS_Start failed: %d", error);
}

bool Sound::set_sfxvolume(uint8_t vol) {
    return BASS_SetConfig(BASS_CONFIG_GVOL_SAMPLE, vol * 100) == TRUE;
}

void Sound::play(size_t id, float volume) {
    if (!samples_.count(id)) {
        return;
    }

    // Final, call-site-independent gate. MapDrops already collapses the spawns it queues, but a
    // local packet play, a duplicate UI callback, or a future caller would bypass that cooldown.
    // Comparing against the DROP sample id keeps every other sound untouched.
    if (id == soundids_[Name::DROP]) {
        using Clock = std::chrono::steady_clock;
        static Clock::time_point last_drop{};

        const auto now = Clock::now();

        if (now - last_drop < drop_sound_dedup) {
            return;
        }

        last_drop = now;
    }

    auto channel =
        BASS_SampleGetChannel(static_cast<HSAMPLE>(samples_.at(id)), false);

    BASS_ChannelSetAttribute(channel, BASS_ATTRIB_VOL, volume);
    BASS_ChannelPlay(channel, true);
}

size_t Sound::add_sound(const img::node &src) {
    img::audio ad = src;

    const auto *blob = static_cast<const std::uint8_t *>(ad.data());

    if (!blob || ad.length() <= guid_len + 1) {
        return 0;
    }

    const size_t id = ad.id();

    // Spawning a mob builds fresh Sound handles for its hurt/death/attack entries; the mapped
    // archive keeps each node's address stable, so one loaded BASS sample serves every instance.
    if (samples_.count(id)) {
        return id;
    }

    const std::uint32_t fmt_len = blob[guid_len];
    const std::uint32_t payload = guid_len + 1 + fmt_len;

    // A WAVEFORMATEX is at least 16 bytes, and the payload has to be non-empty.
    if (fmt_len < 16 || payload >= ad.length()) {
        return id;
    }

    const std::uint8_t *fmt = blob + guid_len + 1;
    const std::uint16_t tag = le16(fmt);
    const DWORD length = static_cast<DWORD>(ad.length() - payload);
    HSAMPLE sample = 0;

    if (tag == 0x0001 && le16(fmt + 14) == 16) {
        // Raw PCM has no container for BASS to sniff, so the sample is built from the
        // format header instead of loaded. Skill.img stores 353 of these.
        sample = BASS_SampleCreate(length,
                                   le32(fmt + 4),
                                   le16(fmt + 2),
                                   16,
                                   BASS_SAMPLE_OVER_POS);

        if (sample && !BASS_SampleSetData(sample, blob + payload)) {
            BASS_SampleFree(sample);
            sample = 0;
        }
    } else {
        sample = BASS_SampleLoad(true,
                                 blob + payload,
                                 0,
                                 length,
                                 16,
                                 BASS_SAMPLE_OVER_POS);
    }

    if (sample) {
        samples_[id] = sample;
    }

    return id;
}

void Sound::add_sound(Name name, const img::node &src) {
    size_t id = add_sound(src);

    if (id) {
        soundids_[name] = id;
    }
}

void Sound::add_sound(const std::string &itemid, const img::node &src) {
    size_t id = add_sound(src);

    if (id) {
        itemids_[itemid] = id;
    }
}

std::string Sound::format_id(int32_t itemid) {
    std::string strid = std::to_string(itemid);
    strid.insert(0, 8 - strid.size(), '0');

    return strid;
}

std::unordered_map<size_t, uint64_t> Sound::samples_;
EnumMap<Sound::Name, size_t> Sound::soundids_;
std::unordered_map<std::string, size_t> Sound::itemids_;

Music::Music(std::string p) {
    path_ = std::move(p);
}

void Music::play() const {
    static HSTREAM stream = 0;
    static std::string bgmpath = "";

    if (path_ == bgmpath) {
        return;
    }

    img::audio ad = img::wz::sound.resolve(path_);
    const auto *data = reinterpret_cast<const void *>(ad.data());

    if (data) {
        if (stream) {
            BASS_ChannelStop(stream);
            BASS_StreamFree(stream);
        }

        stream = BASS_StreamCreateFile(true,
                                       data,
                                       82,
                                       ad.length(),
                                       BASS_SAMPLE_FLOAT | BASS_SAMPLE_LOOP);
        BASS_ChannelPlay(stream, true);

        bgmpath = path_;
    }
}

void Music::play_once() const {
    static HSTREAM stream = 0;
    static std::string bgmpath = "";

    if (path_ == bgmpath) {
        return;
    }

    img::audio ad = img::wz::sound.resolve(path_);
    const auto *data = reinterpret_cast<const void *>(ad.data());

    if (data) {
        if (stream) {
            BASS_ChannelStop(stream);
            BASS_StreamFree(stream);
        }

        stream = BASS_StreamCreateFile(true,
                                       data,
                                       82,
                                       ad.length(),
                                       BASS_SAMPLE_FLOAT);
        BASS_ChannelPlay(stream, true);

        bgmpath = path_;
    }
}

Error Music::init() {
    uint8_t volume = Setting<BGMVolume>::get().load();

    if (!set_bgmvolume(volume)) {
        return Error::Code::AUDIO;
    }

    return Error::Code::NONE;
}

bool Music::set_bgmvolume(uint8_t vol) {
    return BASS_SetConfig(BASS_CONFIG_GVOL_STREAM, vol * 100) == TRUE;
}

void Music::update_context() {}
}  // namespace ms