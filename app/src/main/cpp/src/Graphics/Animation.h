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

#include <set>
#include <vector>

#include "../Template/Interpolated.h"
#include "../Template/Rectangle.h"
#include "Texture.h"

namespace ms {
// A single frame within an animation.
class Frame {
public:
    Frame(const img::node &src);

    Frame();

    void draw(const DrawArgument &args) const;

    const Texture &get_texture() const;

    uint8_t start_opacity() const;

    uint16_t start_scale() const;

    uint16_t get_delay() const;

    // Replace the WZ per-frame delay, for callers that run the run off their own clock.
    void set_delay(uint16_t delay);

    Point<int16_t> get_origin() const;

    Point<int16_t> get_dimensions() const;

    Point<int16_t> get_head() const;

    Rectangle<int16_t> get_bounds() const;

    float opcstep(uint16_t timestep) const;

    float scalestep(uint16_t timestep) const;

private:
    Texture texture_;
    uint16_t delay_;
    std::pair<uint8_t, uint8_t> opacities_;
    std::pair<int16_t, int16_t> scales_;
    Rectangle<int16_t> bounds_;
    Point<int16_t> head_;
};

// Class which consists of multiple textures to make an Animation.
class Animation {
public:
    Animation(const img::node &source);

    // Same as above, but only keeps the listed numeric frame ids. An empty set
    // keeps every frame; this lets a caller match a server's trimmed animation
    // without rewriting the shared WZ resources.
    Animation(const img::node &source, const std::set<int16_t> &keep_frames);

    Animation();

    bool update();

    bool update(uint16_t timestep, bool finish_static = false);

    // Whether the run has more than one frame. A single-frame (static) pose is held on its first
    // value and never reports completion from update(), so anything that waits on a pose to finish
    // - the mob's wander roll - has to treat a static pose as already finished.
    bool is_animated() const;

    // Restart the run from the given frame index. A frame the archive copied from another run,
    // such as a death pose that repeats the flinch, can be skipped when it is already on screen.
    void reset(int16_t start_frame = 0);

    void stop();

    // Freeze on the last frame until reset(). Used when an attack's WZ attackAfter outlasts its
    // animation, so the run does not wrap back to frame 0 while the mob holds the pose.
    void hold_last_frame();

    // Play the run back and forth (0,1,2,1,0,…) instead of wrapping. The archive flags this per
    // node, but idle stands are meant to breathe even where the flag is absent.
    void set_zigzag(bool on);

    // Give every frame the same delay so one full pass over the run takes period_ms. Used for
    // WZ bullets, whose frames are one turn paced by `bullet/rotatePeriod` rather than by the
    // per-frame `delay` the archive carries (or omits).
    void set_loop_period(uint32_t period_ms);

    void draw(const DrawArgument &arguments, float alpha) const;

    // Draw one frame at a fixed pose, for callers running the run off their own clock.
    void draw_frame(int16_t frame, const DrawArgument &arguments) const;

    void collect_textures(std::vector<const Texture *> &textures) const;

    uint16_t get_delay(int16_t frame) const;

    uint16_t getdelayuntil(int16_t frame) const;

    // Sum of every frame's delay: the full one-shot playback time in milliseconds.
    uint32_t get_total_delay() const;

    // Milliseconds from the start of the run until the frame with the largest opaque area
    // starts, i.e. the puff's widest frame. Zero when no frame has pixels.
    uint32_t get_peak_frame_delay() const;

    Point<int16_t> get_origin() const;

    Point<int16_t> get_dimensions() const;

    Point<int16_t> get_head() const;

    Rectangle<int16_t> get_bounds() const;

private:
    const Frame &get_frame() const;

    std::vector<Frame> frames_;
    bool animated_;
    bool zigzag_;
    bool held_ = false;

    Nominal<int16_t> frame_;
    Linear<float> opacity_;
    Linear<float> xyscale_;

    uint16_t delay_;
    int16_t frame_step_;
    float opc_step_;
};
}  // namespace ms