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
#include "../../Audio/Audio.h"
#include <vector>

namespace ms {
// Interface for skill sound.
class SkillSound {
public:
    virtual ~SkillSound() = default;

    virtual void play_use(float volume = 1.0f) = 0;

    // Hold-to-repeat channel: loop the whole Use sample for the whole hold and stop it
    // on release, instead of playing it once per cast.
    virtual void play_use_loop() {}

    // Advance the hold audio clock; further copies start every 20% of the sample so
    // consecutive passes overlap by 80%.
    virtual void update_use_loop(uint16_t) {}

    virtual void stop_use_loop() {}

    virtual void play_hit(float volume = 1.0f) = 0;

    // Start a fresh hit-sample budget. A normal cast starts one on play_use; a planted
    // bomb settles seconds later, so its blast restarts the budget at that moment.
    virtual void reset_hit_budget() {}
};

// No sound.
class NoSkillSound : public SkillSound {
public:
    void play_use(float) override {}

    void play_hit(float) override {}
};

// Plays one use and one hit sound. The hit sample is retriggered at most four times per
// cast - the standing rule for hit sounds - so a wide attack cannot stack a dozen copies
// of the same sample on one frame.
class SingleSkillSound : public SkillSound {
public:
    SingleSkillSound(const std::string &strid);

    void play_use(float volume = 1.0f) override;

    void play_use_loop() override;

    void update_use_loop(uint16_t timestep) override;

    void stop_use_loop() override;

    void play_hit(float volume = 1.0f) override;

    void reset_hit_budget() override;

private:
    static constexpr int32_t MAX_HIT_PLAYS = 4;

    // Per-cast budget; play_use starts a fresh one.
    int32_t hit_plays_ = 0;
    // Overlapping loop voices: a new looping voice starts every 20% of the Use
    // sample, so five voices are active at once and consecutive passes overlap 80%.
    std::vector<uint32_t> use_loop_channels_;
    uint32_t use_loop_overlap_delay_ms_ = 0;
    uint32_t use_loop_elapsed_ms_ = 0;
    uint32_t use_loop_target_count_ = 1;
    Sound use_sound_;
    Sound hit_sound_;
};
}  // namespace ms