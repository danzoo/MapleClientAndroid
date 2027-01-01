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
#include "SkillSound.h"

#include <imgwz/wz.hpp>

namespace ms {
SingleSkillSound::SingleSkillSound(const std::string &strid) {
    img::node soundsrc = img::wz::sound["Skill.img"][strid];

    use_sound_ = soundsrc["Use"];
    hit_sound_ = soundsrc["Hit"];
}

void SingleSkillSound::play_use(float volume) {
    // Every cast starts a fresh hit budget.
    hit_plays_ = 0;
    use_sound_.play(volume);
}

namespace {
// Consecutive Use passes overlap 80%: each next pass starts 20% of the sample in,
// and five looping voices keep that 20% cadence continuous.
constexpr double USE_LOOP_STEP_RATIO = 0.2;
constexpr uint32_t USE_LOOP_VOICES = 5;
// Release/cancel fades the active Use voices out instead of cutting them abruptly.
constexpr uint32_t USE_LOOP_FADE_MS = 300;
}  // namespace

void SingleSkillSound::play_use_loop() {
    // A channel starts a fresh hit budget and keeps the Use sample looping until release.
    hit_plays_ = 0;

    if (!use_loop_channels_.empty()) {
        return;
    }

    stop_use_loop();

    const double duration_ms = use_sound_.duration_seconds() * 1000.0;

    if (duration_ms > 0.0) {
        use_loop_overlap_delay_ms_ = static_cast<uint32_t>(
            duration_ms * USE_LOOP_STEP_RATIO + 0.5);
        use_loop_target_count_ = USE_LOOP_VOICES;
    } else {
        use_loop_overlap_delay_ms_ = 0;
        use_loop_target_count_ = 1;
    }

    use_loop_elapsed_ms_ = 0;

    if (const uint32_t channel = use_sound_.play_loop(); channel != 0) {
        use_loop_channels_.push_back(channel);
    }
}

void SingleSkillSound::update_use_loop(uint16_t timestep) {
    if (use_loop_channels_.empty() || use_loop_overlap_delay_ms_ == 0
        || use_loop_channels_.size() >= use_loop_target_count_) {
        return;
    }

    use_loop_elapsed_ms_ += timestep;

    while (use_loop_channels_.size() < use_loop_target_count_
           && use_loop_elapsed_ms_
                  >= static_cast<uint32_t>(use_loop_channels_.size())
                         * use_loop_overlap_delay_ms_) {
        const uint32_t channel = use_sound_.play_loop();

        if (channel == 0) {
            break;
        }

        use_loop_channels_.push_back(channel);
    }
}

void SingleSkillSound::stop_use_loop() {
    for (uint32_t channel : use_loop_channels_) {
        Sound::fade_out_channel(channel, USE_LOOP_FADE_MS);
    }

    use_loop_channels_.clear();
    use_loop_overlap_delay_ms_ = 0;
    use_loop_elapsed_ms_ = 0;
    use_loop_target_count_ = 1;
}

void SingleSkillSound::play_hit(float volume) {
    if (hit_plays_ >= MAX_HIT_PLAYS) {
        return;
    }

    ++hit_plays_;
    hit_sound_.play(volume);
}

void SingleSkillSound::reset_hit_budget() {
    hit_plays_ = 0;
}
}  // namespace ms