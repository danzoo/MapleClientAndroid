//	This file is part of the continued Journey MMORPG client
//	Copyright (C) 2015-2024  Daniel Allendorf, Ryan Payton, Bizhou Xing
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
#include <vector>

#include "GLES3/gl32.h"

#include "../Template/Singleton.h"
#include "GraphicsGL.h"

namespace ms {
// Owns the on-screen controls' render pass end to end: the virtual gamepad draws into its own
// batch and target so it can be composited over the finished game picture without being touched by
// the screen filter (DLS sharpens the scene and the interface, never the touch controls). Laid out
// like the interface on a screen UI_SCALE smaller than the view and rasterised at the view box's
// native size, so its magnification and text density match the interface exactly.
class OverlayRenderer : public Singleton<OverlayRenderer> {
public:
    OverlayRenderer() = default;

    // Route every draw queued from here until end() into the overlay batch.
    void begin() { active_ = true; }

    void end() { active_ = false; }

    // True while draws belong to the on-screen controls rather than the scene or the interface.
    // GraphicsGL's batch and atlas accessors read this to decide where a draw lands.
    bool active() const { return active_; }

    std::vector<GraphicsGL::Quad> &quads() { return overlay_quads_; }

    std::vector<GraphicsGL::Circle> &circles() { return overlay_circles_; }

    std::vector<GraphicsGL::MeshVertex> &mesh() { return overlay_mesh_; }

    std::vector<GraphicsGL::MeshRun> &mesh_runs() { return overlay_mesh_runs_; }

    // The size, in real surface pixels, of the letterboxed view box the controls are composited
    // over. Set every frame from Window::update_viewport.
    void set_native_size(int32_t width, int32_t height) {
        native_width_ = width;
        native_height_ = height;
    }

    // Submit the overlay batch into its own target, then hand the scene pass back the state it
    // left (framebuffer, viewport, program, atlas, attribute pointers).
    void flush();

    // The composite step in GraphicsGL::end_scene reads this to blit the controls over the picture.
    bool empty() const {
        return overlay_quads_.empty() && overlay_circles_.empty() && overlay_mesh_.empty();
    }

    GLuint texture() const { return overlay_tex_; }

    // Drop the queued geometry. Called with the other batches at the start of every frame.
    void clear() {
        overlay_quads_.clear();
        overlay_circles_.clear();
        overlay_mesh_.clear();
        overlay_mesh_runs_.clear();
    }

private:
    bool active_ = false;

    // Geometry, icons and lettering in one vector, in the order they were drawn, so a control
    // drawn later covers one drawn earlier. GraphicsGL::flush_ui splits the run by Quad::text.
    std::vector<GraphicsGL::Quad> overlay_quads_;
    std::vector<GraphicsGL::Circle> overlay_circles_;
    std::vector<GraphicsGL::MeshVertex> overlay_mesh_;
    std::vector<GraphicsGL::MeshRun> overlay_mesh_runs_;

    // Native surface size of the view box, fed in each frame; 0 until the first viewport update.
    int32_t native_width_ = 0;
    int32_t native_height_ = 0;

    GLuint overlay_fbo_ = 0;
    GLuint overlay_tex_ = 0;
    // Current size the target texture/FBO is built at (native pixels).
    int16_t overlay_width_ = 0;
    int16_t overlay_height_ = 0;
};
}  // namespace ms
