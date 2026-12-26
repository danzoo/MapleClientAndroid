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
#include "OverlayRenderer.h"

#include <cmath>

#include "../Constants.h"

namespace ms {
void OverlayRenderer::flush() {
    if (empty()) {
        return;
    }

    GraphicsGL &graphics = GraphicsGL::get();

    // The controls are laid out on the interface's own screen (UI_SCALE smaller than the scene) and
    // take the scene size the picture is actually being drawn at, exactly like the interface pass.
    const int16_t layout_width =
        static_cast<int16_t>(std::ceil(graphics.get_screen_width() / Constants::UI_SCALE));
    const int16_t layout_height =
        static_cast<int16_t>(std::ceil(graphics.get_screen_height() / Constants::UI_SCALE));

    const int16_t target_width =
        native_width_ > 0 ? static_cast<int16_t>(native_width_) : layout_width;
    const int16_t target_height =
        native_height_ > 0 ? static_cast<int16_t>(native_height_) : layout_height;

    if (overlay_width_ != target_width || overlay_height_ != target_height) {
        if (overlay_fbo_) {
            glDeleteFramebuffers(1, &overlay_fbo_);
            glDeleteTextures(1, &overlay_tex_);
        }

        glGenTextures(1, &overlay_tex_);
        glBindTexture(GL_TEXTURE_2D, overlay_tex_);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, target_width, target_height, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, nullptr);

        glGenFramebuffers(1, &overlay_fbo_);
        glBindFramebuffer(GL_FRAMEBUFFER, overlay_fbo_);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                               overlay_tex_, 0);

        overlay_width_ = target_width;
        overlay_height_ = target_height;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, overlay_fbo_);
    glViewport(0, 0, overlay_width_, overlay_height_);
    glScissor(0, 0, overlay_width_, overlay_height_);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    // Composited as premultiplied alpha, so the accumulation inside it has to keep rgb and alpha
    // consistent with the interface pass's arrangement.
    glBlendFuncSeparate(GL_SRC_ALPHA,
                        GL_ONE_MINUS_SRC_ALPHA,
                        GL_ONE,
                        GL_ONE_MINUS_SRC_ALPHA);

    graphics.bind_atlas(graphics.overlay_atlas_);
    graphics.flush_ui(overlay_quads_, overlay_circles_, overlay_mesh_, overlay_mesh_runs_,
                      layout_width, layout_height, target_width, target_height);

    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindFramebuffer(GL_FRAMEBUFFER, graphics.scene_fbo_);
    glViewport(0, 0, graphics.scene_width_, graphics.scene_height_);
    glScissor(0, 0, graphics.scene_width_, graphics.scene_height_);
    glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
    graphics.set_scene_attribs();
}
}  // namespace ms
