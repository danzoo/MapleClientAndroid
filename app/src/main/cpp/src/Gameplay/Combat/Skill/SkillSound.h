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

namespace ms {
// Interface for skill sound.
class SkillSound {
public:
    virtual ~SkillSound() = default;

    virtual void play_use() = 0;

    virtual void play_hit() = 0;

    // Start a fresh hit-sample budget. A normal cast starts one on play_use; a planted
    // bomb settles seconds later, so its blast restarts the budget at that moment.
    virtual void reset_hit_budget() {}
};

// No sound.
class NoSkillSound : public SkillSound {
public:
    void play_use() override {}

    void play_hit() override {}
};

// Plays one use and one hit sound. The hit sample is retriggered at most four times per
// cast - the standing rule for hit sounds - so a wide attack cannot stack a dozen copies
// of the same sample on one frame.
class SingleSkillSound : public SkillSound {
public:
    SingleSkillSound(const std::string &strid);

    void play_use() override;

    void play_hit() override;

    void reset_hit_budget() override;

private:
    static constexpr int32_t MAX_HIT_PLAYS = 4;

    // Per-cast budget; play_use starts a fresh one.
    int32_t hit_plays_ = 0;
    Sound use_sound_;
    Sound hit_sound_;
};
}  // namespace ms