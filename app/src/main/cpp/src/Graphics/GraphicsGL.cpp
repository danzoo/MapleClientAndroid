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
#include "GraphicsGL.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>

#ifdef MS_DEBUG_HITBOXES
#include <limits>
#endif

#include <android/log.h>

#include "AndroidText.h"
#include "PanelRenderer.h"
#include "OverlayRenderer.h"
#include "UIRenderer.h"
#include "Window.h"

namespace ms {
    GraphicsGL::GraphicsGL() : locked_(false) {
        VWIDTH = Constants::Constants::get().get_viewwidth();
        VHEIGHT = Constants::Constants::get().get_viewheight();
        SCREEN = Rectangle<int16_t>(0, VWIDTH, 0, VHEIGHT);

        scene_fbo_ = 0;
        scene_tex_ = 0;
        scene_width_ = 0;
        scene_height_ = 0;
        target_width_ = 0;
        target_height_ = 0;

        filter_target_fbo_ = 0;
        filter_target_tex_ = 0;
        filter_target_width_ = 0;
        filter_target_height_ = 0;
    }

    Error GraphicsGL::init(GLFMDisplay *pApp) {
        // Set image to left top. Each axis is normalised by the view's own size, so whatever
        // resolution the game runs at still covers the whole viewport.
        // Frag color changes to bgra because color is incorrect on Android platform
        const char *vertexShaderSource =
                "#version 320 es\n"
                "precision highp float;"
                "in vec4 coord;"
                "in vec4 color;"
                "out vec2 texpos;"
                "out vec4 colormod;"
                "uniform vec2 screensize;"
                "uniform int yoffset;"

                "void main(void)"
                "{"
                "	float x = -1.0 + 2.0 * coord.x / screensize.x;"
                "	float y = 1.0 - 2.0 * (coord.y + float(yoffset)) / screensize.y;"
                "   gl_Position = vec4(x, y, 0.0, 1.0);"
                "	texpos = coord.zw;"
                "	colormod = color;"
                "}";

        const char *fragmentShaderSource =
                "#version 320 es\n"
                "precision highp float;"
                "in vec2 texpos;"
                "in vec4 colormod;"
                "out vec4 FragColor;"
                "uniform sampler2D texture;"
                "uniform vec2 atlassize;"
                "uniform int fontregion;"

                "void main(void)"
                "{"
                "	if (texpos.y == 0.0)"
                "	{"
                "		FragColor = colormod;"
                "	}"
                "	else if (texpos.y <= float(fontregion))"
                "	{"
                "		FragColor = vec4(1.0, 1.0, 1.0, texture(texture, texpos / "
                "atlassize).r) * colormod;"
                "	}"
                "	else"
                "	{"
                "		FragColor = texture(texture, texpos / atlassize).bgra * "
                "colormod;"
                "	}"
                "}";

        const GLsizei bufSize = 512;

        GLint success;
        GLchar infoLog[bufSize];

        std::cout << "Using OpenGL " << glGetString(GL_VERSION) << std::endl;

        // Build and compile our shader program
        // ------------------------------------

        // Vertex Shader
        GLuint vertexShader = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vertexShader, 1, &vertexShaderSource, nullptr);
        glCompileShader(vertexShader);

        // Check for shader compile errors
        glGetShaderiv(vertexShader, GL_COMPILE_STATUS, &success);

        if (success != GL_TRUE) {
            glGetShaderInfoLog(vertexShader, bufSize, nullptr, infoLog);

            return Error(Error::Code::VERTEX_SHADER, infoLog);
        }

        // Fragment Shader
        GLuint fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fragmentShader, 1, &fragmentShaderSource, nullptr);
        glCompileShader(fragmentShader);

        // Check for shader compile errors
        glGetShaderiv(fragmentShader, GL_COMPILE_STATUS, &success);

        if (success != GL_TRUE) {
            glGetShaderInfoLog(fragmentShader, bufSize, nullptr, infoLog);

            return Error(Error::Code::FRAGMENT_SHADER, infoLog);
        }

        // Link Shaders
        shader_program_ = glCreateProgram();
        glAttachShader(shader_program_, vertexShader);
        glAttachShader(shader_program_, fragmentShader);
        glLinkProgram(shader_program_);

        // Check for linking errors
        glGetProgramiv(shader_program_, GL_LINK_STATUS, &success);

        if (success != GL_TRUE) {
            glGetProgramInfoLog(shader_program_, bufSize, nullptr, infoLog);

            return Error(Error::Code::SHADER_PROGRAM_LINK, infoLog);
        }

        // Validate Program
        glValidateProgram(shader_program_);

        // Check for validation errors
        glGetProgramiv(shader_program_, GL_VALIDATE_STATUS, &success);

        if (success != GL_TRUE) {
            glGetProgramInfoLog(shader_program_, bufSize, nullptr, infoLog);

            return Error(Error::Code::SHADER_PROGRAM_VALID, infoLog);
        }

        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);

        attribute_coord_ = glGetAttribLocation(shader_program_, "coord");
        attribute_color_ = glGetAttribLocation(shader_program_, "color");
        uniform_texture_ = glGetUniformLocation(shader_program_, "texture");
        uniform_atlas_size_ = glGetUniformLocation(shader_program_, "atlassize");
        uniform_screen_size_ = glGetUniformLocation(shader_program_, "screensize");
        uniform_yoffset = glGetUniformLocation(shader_program_, "yoffset");
        uniform_font_region_ = glGetUniformLocation(shader_program_, "fontregion");

        if (attribute_coord_ == -1 || attribute_color_ == -1
            || uniform_texture_ == -1 || uniform_atlas_size_ == -1
            || uniform_screen_size_ == -1 || uniform_yoffset == -1) {
            return Error::Code::SHADER_VARS;
        }

        // The scene is composited into an off-screen texture and only then stretched over the view
        // box, which is where this program applies the filter.
        const char *filterVertexSource =
                "#version 320 es\n"
                "precision highp float;"
                "in vec2 coord;"
                "out vec2 texpos;"

                "void main(void)"
                "{"
                "   gl_Position = vec4(coord, 0.0, 1.0);"
                "   texpos = coord * 0.5 + 0.5;"
                "}";

        const char *filterFragmentSource =
                "#version 320 es\n"
                "precision highp float;"
                "in vec2 texpos;"
                "out vec4 FragColor;"
                "uniform sampler2D scene;"

                "void main(void)"
                "{"
                "   FragColor = texture(scene, texpos);"
                "}";

        GLuint filterVertex = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(filterVertex, 1, &filterVertexSource, nullptr);
        glCompileShader(filterVertex);
        glGetShaderiv(filterVertex, GL_COMPILE_STATUS, &success);

        if (success != GL_TRUE) {
            glGetShaderInfoLog(filterVertex, bufSize, nullptr, infoLog);

            return Error(Error::Code::VERTEX_SHADER, infoLog);
        }

        GLuint filterFragment = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(filterFragment, 1, &filterFragmentSource, nullptr);
        glCompileShader(filterFragment);
        glGetShaderiv(filterFragment, GL_COMPILE_STATUS, &success);

        if (success != GL_TRUE) {
            glGetShaderInfoLog(filterFragment, bufSize, nullptr, infoLog);

            return Error(Error::Code::FRAGMENT_SHADER, infoLog);
        }

        filter_program_ = glCreateProgram();
        glAttachShader(filter_program_, filterVertex);
        glAttachShader(filter_program_, filterFragment);
        glLinkProgram(filter_program_);
        glGetProgramiv(filter_program_, GL_LINK_STATUS, &success);

        if (success != GL_TRUE) {
            glGetProgramInfoLog(filter_program_, bufSize, nullptr, infoLog);

            return Error(Error::Code::SHADER_PROGRAM_LINK, infoLog);
        }

        filter_attribute_coord_ = glGetAttribLocation(filter_program_, "coord");
        filter_uniform_scene_ = glGetUniformLocation(filter_program_, "scene");

        if (filter_attribute_coord_ == -1 || filter_uniform_scene_ == -1) {
            return Error::Code::SHADER_VARS;
        }

        // DLS sharpening, always on, ported from gu-native's shaders.c dls.frag
        // (Winlator-Ludashi's applyDLS at full strength): stronger contrast and colour around the
        // Rec. 601 luma, then an unsharp mask against the mean of the four nearest texels. The
        // picture is read as the display's bytes (no sRGB decode) and its alpha kept.
        const char *dlsFragmentSource =
                "#version 320 es\n"
                "precision highp float;"
                "precision highp int;"
                "in vec2 texpos;"
                "out vec4 FragColor;"
                "uniform sampler2D scene;"

                "void main(void)"
                "{"
                "	ivec2 size = textureSize(scene, 0);"
                "	ivec2 hi = size - ivec2(1);"
                "	ivec2 sp = clamp(ivec2(texpos * vec2(size)), ivec2(0), hi);"
                "	vec4 orig = texelFetch(scene, sp, 0);"
                "	vec3 c = clamp((orig.rgb - 0.5) * 1.12 + 0.5, 0.0, 1.0);"
                "	c = mix(vec3(dot(c, vec3(0.299, 0.587, 0.114))), c, 1.05);"
                "	vec3 blur = (texelFetch(scene, clamp(sp + ivec2(0, -1), ivec2(0), hi), 0).rgb"
                "	           + texelFetch(scene, clamp(sp + ivec2(0, 1), ivec2(0), hi), 0).rgb"
                "	           + texelFetch(scene, clamp(sp + ivec2(-1, 0), ivec2(0), hi), 0).rgb"
                "	           + texelFetch(scene, clamp(sp + ivec2(1, 0), ivec2(0), hi), 0).rgb) * 0.25;"
                "	FragColor = vec4(clamp(c + (orig.rgb - blur) * 1.2, 0.0, 1.0), orig.a);"
                "}";

        GLuint dlsVertex = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(dlsVertex, 1, &filterVertexSource, nullptr);
        glCompileShader(dlsVertex);
        glGetShaderiv(dlsVertex, GL_COMPILE_STATUS, &success);

        if (success != GL_TRUE) {
            glGetShaderInfoLog(dlsVertex, bufSize, nullptr, infoLog);

            return Error(Error::Code::VERTEX_SHADER, infoLog);
        }

        GLuint dlsFragment = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(dlsFragment, 1, &dlsFragmentSource, nullptr);
        glCompileShader(dlsFragment);
        glGetShaderiv(dlsFragment, GL_COMPILE_STATUS, &success);

        if (success != GL_TRUE) {
            glGetShaderInfoLog(dlsFragment, bufSize, nullptr, infoLog);

            return Error(Error::Code::FRAGMENT_SHADER, infoLog);
        }

        dls_program_ = glCreateProgram();
        glAttachShader(dls_program_, dlsVertex);
        glAttachShader(dls_program_, dlsFragment);
        glLinkProgram(dls_program_);
        glGetProgramiv(dls_program_, GL_LINK_STATUS, &success);

        if (success != GL_TRUE) {
            glGetProgramInfoLog(dls_program_, bufSize, nullptr, infoLog);

            return Error(Error::Code::SHADER_PROGRAM_LINK, infoLog);
        }

        glDeleteShader(dlsVertex);
        glDeleteShader(dlsFragment);

        dls_attribute_coord_ = glGetAttribLocation(dls_program_, "coord");
        dls_uniform_scene_ = glGetUniformLocation(dls_program_, "scene");

        if (dls_attribute_coord_ == -1 || dls_uniform_scene_ == -1) {
            return Error::Code::SHADER_VARS;
        }

        // One unit quad already covers clip space, so the scene only needs stretching to the view.
        static const GLfloat FULLSCREEN[] = {
                -1.0f, -1.0f, 1.0f, -1.0f, 1.0f, 1.0f,
                -1.0f, -1.0f, 1.0f, 1.0f, -1.0f, 1.0f
        };

        glGenBuffers(1, &filter_vbo_);
        glBindBuffer(GL_ARRAY_BUFFER, filter_vbo_);
        glBufferData(GL_ARRAY_BUFFER, sizeof(FULLSCREEN), FULLSCREEN, GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);

        // Vertex Buffer Object
        glGenBuffers(1, &VBO_);

        // With the scene rasterised at the view box's native resolution, the scene atlas is
        // magnified inside the scene pass instead of afterwards, so it interpolates for the same
        // smooth upscale the old blit provided while remaining one texel per pixel at 1x.
        init_atlas(scene_atlas_, ATLASW, ATLASH, true);
        init_atlas(ui_atlas_, ATLASW, ATLASH, true);
        init_atlas(panel_atlas_, PANEL_ATLASW, PANEL_ATLASH, true);
        init_atlas(overlay_atlas_, OVERLAY_ATLASW, OVERLAY_ATLASH, true);

        if (!AndroidText::init(pApp)) {
            __android_log_print(ANDROID_LOG_ERROR, "NativeText", "bridge init failed");
        }

        return Error::Code::NONE;
    }

    void GraphicsGL::init_atlas(AtlasState &atlas, GLshort width, GLshort height, bool linear) {
        if (atlas.texture == 0) {
            glGenTextures(1, &atlas.texture);
        }

        atlas.width = width;
        atlas.height = height;

        glBindTexture(GL_TEXTURE_2D, atlas.texture);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, linear ? GL_LINEAR : GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,
                     0,
                     GL_RGBA,
                     width,
                     height,
                     0,
                     GL_RGBA,
                     GL_UNSIGNED_BYTE,
                     nullptr);

        atlas.glyph_region_bottom = GLYPH_REGION_H;
        atlas.glyphs.clear();
        reset_glyph_region(atlas);
        clear_internal(atlas);
    }

    void GraphicsGL::clear_internal(AtlasState &atlas) {
        // Sprites are packed from the first row under the glyph strip. It has to be strictly below
        // the fontregion the shader compares against, or the top sprite row would be sampled as a
        // glyph (white times its red channel) instead of as a picture.
        atlas.border = Point<GLshort>(0, static_cast<GLshort>(atlas.glyph_region_bottom + 1));
        atlas.y_range = Range<GLshort>();
        atlas.offsets.clear();
        atlas.leftovers = QuadTree<size_t, Leftover>(
                [](const Leftover &first, const Leftover &second) {
                    bool width_comparison = first.width() >= second.width();
                    bool height_comparison = first.height() >= second.height();

                    if (width_comparison && height_comparison) {
                        return QuadTree<size_t, Leftover>::Direction::RIGHT;
                    }
                    if (width_comparison) {
                        return QuadTree<size_t, Leftover>::Direction::DOWN;
                    }
                    if (height_comparison) {
                        return QuadTree<size_t, Leftover>::Direction::UP;
                    }
                    return QuadTree<size_t, Leftover>::Direction::LEFT;
                });
        atlas.rlid = 1;
        atlas.wasted = 0;
        atlas.overflow_pending = false;
    }

    void GraphicsGL::reset_glyph_region(AtlasState &atlas) {
        atlas.glyph_x = 1;
        atlas.glyph_y = 1;
        atlas.glyph_row_h = 0;
    }

    void GraphicsGL::bind_atlas(AtlasState &atlas) {
        glUseProgram(shader_program_);
        glBindTexture(GL_TEXTURE_2D, atlas.texture);
        glUniform2f(uniform_atlas_size_, atlas.width, atlas.height);
        glUniform1i(uniform_font_region_, atlas.glyph_region_bottom);
    }

    GraphicsGL::AtlasState &GraphicsGL::active_atlas() {
        switch (active_batch()) {
            case Batch::PANEL:
                return panel_atlas_;
            case Batch::OVERLAY:
                return overlay_atlas_;
            case Batch::UI:
                return ui_atlas_;
            case Batch::SCENE:
            default:
                return scene_atlas_;
        }
    }

    void GraphicsGL::set_atlas_text_scale(AtlasState &atlas, float scale) {
        if (std::abs(scale - atlas.text_scale) <= 0.01f) {
            return;
        }

        // Rewind the strip because its density moved: every bitmap in it was rasterised for the old
        // size. Logical metrics survive, since they are the device numbers divided back out of the
        // density; only the pixels have to be redrawn.
        atlas.text_scale = scale;
        atlas.rasters.clear();
        atlas.glyphs.clear();
        reset_glyph_region(atlas);
    }

    void GraphicsGL::set_output_size(int32_t box_width, int32_t box_height) {
        if (box_width <= 0 || box_height <= 0 || VWIDTH <= 0) {
            return;
        }

        // A fade holds the previous picture and its batches and re-submits them every frame, so
        // rewinding a strip here would move glyphs out from under the frame being shown.
        if (locked_) {
            return;
        }

        // The scene goes into a texture the size of the view and is then stretched over the box; the
        // interface and the panel are each laid out on a screen of their own smaller than the view
        // and rasterised straight into a target the size of the box. Each pass's text has to be built
        // for its own stretch, or the letters get resampled on the way to the screen.
        const int16_t layout_width =
                static_cast<int16_t>(std::ceil(VWIDTH / Constants::UI_SCALE));
        const int16_t panel_layout_width =
                static_cast<int16_t>(std::ceil(VWIDTH / Constants::PANEL_SCALE));

        set_atlas_text_scale(scene_atlas_,
                             static_cast<float>(box_width) / static_cast<float>(VWIDTH));
        set_atlas_text_scale(ui_atlas_,
                             static_cast<float>(box_width) / static_cast<float>(layout_width));
        set_atlas_text_scale(panel_atlas_,
                             static_cast<float>(box_width) / static_cast<float>(panel_layout_width));
        set_atlas_text_scale(overlay_atlas_,
                             static_cast<float>(box_width) / static_cast<float>(layout_width));

        target_width_ = static_cast<int16_t>(box_width);
        target_height_ = static_cast<int16_t>(box_height);
    }

    int16_t GraphicsGL::font_linespace(Text::Font id) const {
        float px;
        bool bold;
        Text::metrics(id, px, bold);

        return static_cast<int16_t>(px * 1.35 + 1);
    }

    int16_t GraphicsGL::glyph_advance(uint32_t codepoint, Text::Font id) {
        uint64_t key = (static_cast<uint64_t>(id) << 32) | codepoint;

        auto cached = advance_cache_.find(key);

        if (cached != advance_cache_.end()) {
            return cached->second;
        }

        float px;
        bool bold;
        Text::metrics(id, px, bold);
        int font_family = static_cast<int>(Text::font_family(id));

        float advance = 0.0f;
        AndroidText::measure(codepoint, px, bold, font_family, advance);

        return advance_cache_.emplace(key,
                                      static_cast<int16_t>(std::lround(advance))).first->second;
    }

    const GraphicsGL::GlyphRaster &
    GraphicsGL::get_raster(uint32_t codepoint, Text::Font id, AtlasState &atlas) {
        uint64_t key = (static_cast<uint64_t>(id) << 32) | codepoint;

        auto cached = atlas.rasters.find(key);

        if (cached != atlas.rasters.end()) {
            return cached->second;
        }

        float px;
        bool bold;
        Text::metrics(id, px, bold);
        int font_family = static_cast<int>(Text::font_family(id));

        const float density = atlas.text_scale;

        GlyphBitmap bmp;

        if (Text::is_outline(id)) {
            // The stroke is centred on the glyph contour; 2 * density makes its outer half extend
            // one layout pixel beyond the fill. Round joins are set on the platform side.
            AndroidText::rasterize_outline(codepoint, px * density, bold, font_family,
                                           2.0f * density, bmp);
        } else {
            AndroidText::rasterize(codepoint, px * density, bold, font_family, bmp);
        }

        GlyphRaster raster;

        // The advance is shared by every atlas so a layout counted in one pass still fits the glyph
        // drawn in the other. Blank glyphs (a space) have no ink but still move the pen.
        raster.ax = glyph_advance(codepoint, id);

        if (bmp.width > 0 && bmp.height > 0) {
            // The device box is the truth the glyph is drawn from: its bearings and size exactly as
            // the rasteriser produced them. The logical box is only ever used to measure a plate
            // around the ink, where a rounding difference of one pixel is invisible.
            raster.dx = static_cast<GLshort>(std::lround(bmp.bearing_x));
            raster.dy = static_cast<GLshort>(std::lround(bmp.bearing_y));
            raster.nw = static_cast<GLshort>(bmp.width);
            raster.nh = static_cast<GLshort>(bmp.height);
            raster.bl = static_cast<GLshort>(std::lround(bmp.bearing_x / density));
            raster.bt = static_cast<GLshort>(std::lround(bmp.bearing_y / density));
            raster.bw = static_cast<GLshort>(std::lround(static_cast<float>(bmp.width) / density));
            raster.bh = static_cast<GLshort>(std::lround(static_cast<float>(bmp.height) / density));
            raster.alpha = std::move(bmp.alpha);
        }

        return atlas.rasters.emplace(key, std::move(raster)).first->second;
    }

    const GraphicsGL::Glyph &GraphicsGL::get_glyph(uint32_t codepoint, Text::Font id) {
        AtlasState &atlas = active_atlas();
        const GlyphRaster &raster = get_raster(codepoint, id, atlas);
        uint64_t key = (static_cast<uint64_t>(id) << 32) | codepoint;

        auto cached = atlas.glyphs.find(key);

        if (cached != atlas.glyphs.end()) {
            return cached->second;
        }

        Glyph glyph;
        glyph.ax = raster.ax;
        glyph.bl = raster.bl;
        glyph.bt = raster.bt;
        glyph.bw = raster.bw;
        glyph.bh = raster.bh;
        glyph.dx = raster.dx;
        glyph.dy = raster.dy;
        glyph.nw = raster.nw;
        glyph.nh = raster.nh;

        if (raster.nw > 0 && raster.nh > 0) {
            const GLshort w = raster.nw;
            const GLshort h = raster.nh;

            // Every upload carries a frame of transparent texels around the bitmap, so the gutter the
            // shelf leaves between two glyphs is painted rather than left as whatever the driver put
            // there. A glyph that is misaligned by a fraction of a pixel can then only ever blend
            // with nothing, never with its neighbour.
            const GLshort fw = static_cast<GLshort>(w + 2);
            const GLshort fh = static_cast<GLshort>(h + 2);

            // Shelf-pack into this atlas's glyph strip. A glyph too wide for the rest of the row
            // starts a new row; running off the bottom throws the strip away and starts over, which
            // is cheap because the raster is already cached and only the upload is redone.
            if (atlas.glyph_x + fw + 1 > atlas.width) {
                atlas.glyph_y = static_cast<int16_t>(atlas.glyph_y + atlas.glyph_row_h + 1);
                atlas.glyph_x = 1;
                atlas.glyph_row_h = 0;
            }

            if (atlas.glyph_y + fh + 1 > atlas.glyph_region_bottom) {
                atlas.glyphs.clear();
                reset_glyph_region(atlas);
            }

            glyph_scratch_.assign(static_cast<size_t>(fw) * fh * 4, 0);
            uint8_t *dst = glyph_scratch_.data();

            for (GLshort row = 0; row < h; row++) {
                uint8_t *drow = dst + (static_cast<size_t>(row) + 1) * fw * 4;

                for (GLshort col = 0; col < w; col++) {
                    const uint8_t coverage = raster.alpha[static_cast<size_t>(row) * w + col];
                    uint8_t *texel = drow + (static_cast<size_t>(col) + 1) * 4;

                    // Only the coverage channel is ever read back, by the shader's text branch; the
                    // rest is filled the way a sprite texel would be so the atlas stays uniform.
                    texel[0] = coverage;
                    texel[1] = coverage;
                    texel[2] = coverage;
                    texel[3] = 255;
                }
            }

            glBindTexture(GL_TEXTURE_2D, atlas.texture);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexSubImage2D(GL_TEXTURE_2D,
                            0,
                            atlas.glyph_x,
                            atlas.glyph_y,
                            fw,
                            fh,
                            GL_RGBA,
                            GL_UNSIGNED_BYTE,
                            dst);
            if (preloading_) {
                ++preload_upload_count_;
            }

            glyph.offset = Offset(static_cast<GLshort>(atlas.glyph_x + 1),
                                  static_cast<GLshort>(atlas.glyph_y + 1),
                                  w,
                                  h);

            atlas.glyph_x = static_cast<int16_t>(atlas.glyph_x + fw + 1);

            if (fh > atlas.glyph_row_h) {
                atlas.glyph_row_h = fh;
            }
        }

        return atlas.glyphs.emplace(key, glyph).first->second;
    }

    void GraphicsGL::reinit() {
        int32_t new_width = Constants::Constants::get().get_viewwidth();
        int32_t new_height = Constants::Constants::get().get_viewheight();

        if (VWIDTH != new_width || VHEIGHT != new_height) {
            VWIDTH = new_width;
            VHEIGHT = new_height;
            SCREEN = Rectangle<int16_t>(0, VWIDTH, 0, VHEIGHT);
        }

        glUseProgram(shader_program_);

        glUniform2f(uniform_screen_size_, VWIDTH, VHEIGHT);

        glBindBuffer(GL_ARRAY_BUFFER, VBO_);
        glVertexAttribPointer(attribute_coord_,
                              4,
                              GL_SHORT,
                              GL_FALSE,
                              sizeof(Quad::Vertex),
                              0);
        glVertexAttribPointer(attribute_color_,
                              4,
                              GL_FLOAT,
                              GL_FALSE,
                              sizeof(Quad::Vertex),
                              (const void *) offsetof(Quad::Vertex, color));

        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        clear_internal(scene_atlas_);
        clear_internal(ui_atlas_);
        clear_internal(panel_atlas_);
        clear_internal(overlay_atlas_);

        bind_atlas(scene_atlas_);
    }

    void GraphicsGL::clear() {
        for (AtlasState *atlas : {&scene_atlas_, &ui_atlas_, &panel_atlas_, &overlay_atlas_}) {
            size_t used = atlas->width * atlas->border.y() + atlas->border.x() * atlas->y_range.second();
            double usedpercent = static_cast<double>(used) / (atlas->width * atlas->height);

            // usedpercent is a 0..1 fraction, so the threshold has to be one too. Comparing it
            // against 80.0 kept this reclaim dead. clear() runs at discrete state changes (a map
            // load, leaving a session); an overflow seen while a frame is drawn is handled by
            // reclaim() at the start of the next frame, where no quad holds an offset yet.
            if (atlas->overflow_pending || usedpercent > 0.80) {
                clear_internal(*atlas);
            }
        }
    }

    void GraphicsGL::reclaim() {
        // A locked renderer re-submits the previous picture's batches during a fade, so moving
        // the atlas under it would invalidate those quads too. Wait for the fade to finish.
        if (locked_) {
            return;
        }

        // Only an overflow actually seen during a previous frame asks for a rewind. Reclaiming on
        // a plain occupancy threshold at the start of every frame would discard the whole offset
        // cache before the frame could use it and force every bitmap to be decoded and uploaded
        // again; an overflow is the only case that actually needs the atlas rewound.
        for (AtlasState *atlas : {&scene_atlas_, &ui_atlas_, &panel_atlas_, &overlay_atlas_}) {
            if (atlas->overflow_pending) {
                clear_internal(*atlas);
            }
        }
    }

    bool GraphicsGL::has_pending_reclaim() const {
        return scene_atlas_.overflow_pending
               || ui_atlas_.overflow_pending
               || panel_atlas_.overflow_pending
               || overlay_atlas_.overflow_pending;
    }

    void GraphicsGL::add_bitmap(const img::bitmap &bmp) {
        if (!preloading_) {
            get_offset(scene_atlas_, bmp);
        }
    }

    void GraphicsGL::begin_preload() {
        preloading_ = true;
        preload_capacity_misses_ = 0;
        preload_upload_count_ = 0;
    }

    void GraphicsGL::prepare_preload_atlas() {
        // The old scene is covered by a presented black frame. Rewind once before warming,
        // never after it, so cached Skill/CharLook objects regain valid GPU offsets too.
        clear_internal(scene_atlas_);
    }

    bool GraphicsGL::preload_bitmap(const img::bitmap &bmp) {
        preload_warming_ = true;
        const auto &offset = get_offset(scene_atlas_, bmp);
        preload_warming_ = false;
        return bmp.width() <= 0 || bmp.height() <= 0
               || (offset.right > offset.left && offset.bottom > offset.top);
    }

    void GraphicsGL::finish_preload_gpu() {
        // This blocking barrier runs once, while the presented surface is still black. It
        // includes uploads and first-use render work, not just CPU-side queue construction.
        glFinish();
    }

    double GraphicsGL::scene_atlas_usage() const {
        const AtlasState &atlas = scene_atlas_;
        size_t used = static_cast<size_t>(atlas.width) * atlas.border.y()
                      + static_cast<size_t>(atlas.border.x()) * atlas.y_range.second();
        return static_cast<double>(used) / (static_cast<double>(atlas.width) * atlas.height);
    }

    void GraphicsGL::end_preload() {
        if (preload_capacity_misses_ != 0) {
            __android_log_print(ANDROID_LOG_WARN, "Preload",
                                "%zu bitmaps exceed scene atlas capacity; retaining warmed textures, "
                                "remaining textures use on-demand upload", preload_capacity_misses_);
        }
        preloading_ = false;
        preload_capacity_misses_ = 0;
    }

    const GraphicsGL::Offset &GraphicsGL::get_offset(AtlasState &atlas, const img::bitmap &bmp) {
        size_t id = bmp.id();
        auto offiter = atlas.offsets.find(id);

        if (offiter != atlas.offsets.end()) {
            return offiter->second;
        }

        GLshort x = 0;
        GLshort y = 0;
        GLshort width = bmp.width();
        GLshort height = bmp.height();

        if (width <= 0 || height <= 0) {
            return null_offset_;
        }

        // Decode before reserving any atlas area. A canvas with no payload (a blank animation
        // frame) has nothing to upload, and packing it first burned atlas space on every attempt
        // while caching nothing, so the atlas filled up and was wiped over and over.
        //
        // The pixels come into a buffer this pass owns rather than into the scratch that
        // img::bitmap::data() hands out, because that one goes out of date under the next decode -
        // including a decode on another thread, which is what warming a picture up ahead of time
        // would be.
        decode_scratch_.resize(static_cast<size_t>(bmp.length()));

        if (bmp.decode_into(decode_scratch_.data(), decode_scratch_.size())
            != decode_scratch_.size()) {
            // A canvas whose payload cannot be decoded stays unpainted instead of taking the
            // whole frame down with it. Caching the empty offset also stops the decode from
            // being retried on every frame; it is dropped with the rest of the cache on clear.
            return atlas.offsets.emplace(id, null_offset_).first->second;
        }

        const uint8_t *src = decode_scratch_.data();

        // Bitmaps are stored with a one-texel border of replicated edge pixels. Texture
        // coordinates address texel corners, so a filtered sample taken exactly on a sprite's
        // edge would otherwise blend with whichever sprite happens to be packed next to it in
        // the atlas; the replicated border makes those edge samples resolve to the sprite's
        // own edge colour. This is what keeps a stretched one-pixel fill (tooltip bodies) and
        // abutting nine-slice pieces (window borders) free of foreign-colour fringes.
        const GLshort pw = static_cast<GLshort>(width + 2);
        const GLshort ph = static_cast<GLshort>(height + 2);

        Leftover value = Leftover(x, y, pw, ph);

        size_t lid = atlas.leftovers.findnode(
                value,
                [](const Leftover &val, const Leftover &leaf) {
                    return val.width() <= leaf.width() && val.height() <= leaf.height();
                });

        if (lid > 0) {
            const Leftover &leftover = atlas.leftovers[lid];

            x = leftover.left;
            y = leftover.top;

            GLshort width_delta = leftover.width() - pw;
            GLshort height_delta = leftover.height() - ph;

            atlas.leftovers.erase(lid);

            atlas.wasted -= pw * ph;

            if (width_delta >= MINLOSIZE && height_delta >= MINLOSIZE) {
                atlas.leftovers.add(
                        atlas.rlid,
                        Leftover(x + pw, y + ph, width_delta, height_delta));
                atlas.rlid++;

                if (pw >= MINLOSIZE) {
                    atlas.leftovers.add(atlas.rlid,
                                        Leftover(x, y + ph, pw, height_delta));
                    atlas.rlid++;
                }

                if (ph >= MINLOSIZE) {
                    atlas.leftovers.add(atlas.rlid,
                                        Leftover(x + pw, y, width_delta, ph));
                    atlas.rlid++;
                }
            } else if (width_delta >= MINLOSIZE) {
                atlas.leftovers.add(
                        atlas.rlid,
                        Leftover(x + pw, y, width_delta, ph + height_delta));
                atlas.rlid++;
            } else if (height_delta >= MINLOSIZE) {
                atlas.leftovers.add(
                        atlas.rlid,
                        Leftover(x, y + ph, pw + width_delta, height_delta));
                atlas.rlid++;
            }
        } else {
            const Point<GLshort> saved_border = atlas.border;
            const Range<GLshort> saved_range = atlas.y_range;

            // An overflow has to leave the atlas exactly as it was: leaving it on a row past the
            // texture hands every bitmap packed after it in this frame an out-of-range slot,
            // which is sampled as a transparent glyph - the whole backdrop disappears for the
            // rest of the frame.
            auto no_space = [&]() -> const Offset & {
                atlas.border = saved_border;
                atlas.y_range = saved_range;

                // Rewinding the atlas here would overwrite the texels of quads already batched
                // for this frame. The background animation is drawn first, so it was the
                // clearest victim: one picture sampled a stale slot and looked as though the
                // animation had started over. Remember the overflow and reclaim at the start
                // of the next frame instead; this bitmap sits out the rest of this one.
                if (preloading_ && preload_warming_) {
                    // The warm list never exceeds the occupied budget, so a miss here is a single
                    // bitmap that does not fit the remaining shelf space. Skip it instead of
                    // triggering a reclaim that would discard every earlier warm upload.
                    ++preload_capacity_misses_;
                    return null_offset_;
                }
                atlas.overflow_pending = true;

                return atlas.offsets.emplace(id, null_offset_).first->second;
            };

            if (atlas.border.x() + pw > atlas.width) {
                atlas.border.set_x(0);
                atlas.border.shift_y(atlas.y_range.second());

                if (atlas.border.y() + ph > atlas.height) {
                    return no_space();
                }

                atlas.y_range = Range<GLshort>();
            }

            x = atlas.border.x();
            y = atlas.border.y();

            atlas.border.shift_x(pw);

            if (ph > atlas.y_range.second()) {
                // A sprite taller than the rest of its row stretches the row downward. It still
                // has to end inside the atlas: without this check a row started by a small
                // sprite passes the new-row test, and the taller one is uploaded past the bottom
                // edge, where GL drops it silently and the cached offset keeps it invisible for
                // good. No later row could fit it either, since every later row starts lower.
                if (y + ph > atlas.height) {
                    return no_space();
                }

                if (x >= MINLOSIZE && ph - atlas.y_range.second() >= MINLOSIZE) {
                    atlas.leftovers.add(atlas.rlid,
                                        Leftover(0,
                                                 atlas.y_range.first(),
                                                 x,
                                                 ph - atlas.y_range.second()));
                    atlas.rlid++;
                }

                atlas.wasted += x * (ph - atlas.y_range.second());

                atlas.y_range = Range<int16_t>(y + ph, ph);
            } else if (ph < atlas.y_range.first() - y) {
                if (pw >= MINLOSIZE
                    && atlas.y_range.first() - y - ph >= MINLOSIZE) {
                    atlas.leftovers.add(atlas.rlid,
                                        Leftover(x,
                                                 y + ph,
                                                 pw,
                                                 atlas.y_range.first() - y - ph));
                    atlas.rlid++;
                }

                atlas.wasted += pw * (atlas.y_range.first() - y - ph);
            }
        }

        // The border is built in one reusable scratch buffer. A per-bitmap vector would have to be
        // mmapped, zeroed and munmapped again for every sprite, and the login animation frames are
        // large enough for that to dominate the time spent painting the logo.
        atlas_scratch_.resize(static_cast<size_t>(pw) * ph * 4);
        uint8_t *dst = atlas_scratch_.data();

        const size_t src_stride = static_cast<size_t>(width) * 4;
        const size_t dst_stride = static_cast<size_t>(pw) * 4;

        for (GLshort row = 0; row < ph; row++) {
            // Row 0 repeats the first source row and row ph-1 the last; the outer columns repeat
            // the first and last pixel of their row.
            const GLshort srow = std::min<GLshort>(std::max<GLshort>(row - 1, 0), height - 1);
            const uint8_t *srowp = src + static_cast<size_t>(srow) * src_stride;
            uint8_t *drowp = dst + static_cast<size_t>(row) * dst_stride;

            std::memcpy(drowp + 4, srowp, src_stride);
            std::memcpy(drowp, srowp, 4);
            std::memcpy(drowp + 4 + src_stride, srowp + src_stride - 4, 4);
        }

        glBindTexture(GL_TEXTURE_2D, atlas.texture);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexSubImage2D(GL_TEXTURE_2D,
                        0,
                        x,
                        y,
                        pw,
                        ph,
                        GL_RGBA,
                        GL_UNSIGNED_BYTE,
                        dst);
        if (preloading_) {
            ++preload_upload_count_;
        }

        return atlas.offsets
                .emplace(std::piecewise_construct,
                         std::forward_as_tuple(id),
                         std::forward_as_tuple(static_cast<GLshort>(x + 1),
                                               static_cast<GLshort>(y + 1),
                                               width,
                                               height))
                .first->second;
    }

    void GraphicsGL::draw(const img::bitmap &bmp,
                          const Rectangle<int16_t> &rect,
                          const Color &color,
                          float angle) {
        if (locked_) {
            return;
        }

        if (color.invisible()) {
            return;
        }

        if (!rect.overlaps(SCREEN)) {
            return;
        }

        const Offset offset = get_offset(active_atlas(), bmp);

        if (clip_enabled_ && angle == 0.0f) {
            const int16_t left = std::max(rect.left(), clip_rect_.left());
            const int16_t right = std::min(rect.right(), clip_rect_.right());
            const int16_t top = std::max(rect.top(), clip_rect_.top());
            const int16_t bottom = std::min(rect.bottom(), clip_rect_.bottom());

            if (left >= right || top >= bottom) {
                return;
            }

            if (left != rect.left() || right != rect.right()
                || top != rect.top() || bottom != rect.bottom()) {
                const float rw = static_cast<float>(rect.right() - rect.left());
                const float rh = static_cast<float>(rect.bottom() - rect.top());
                const float u0 = static_cast<float>(left - rect.left()) / rw;
                const float u1 = static_cast<float>(right - rect.left()) / rw;
                const float v0 = static_cast<float>(top - rect.top()) / rh;
                const float v1 = static_cast<float>(bottom - rect.top()) / rh;
                const GLshort tex_left = static_cast<GLshort>(std::lround(
                        offset.left + (offset.right - offset.left) * u0));
                const GLshort tex_right = static_cast<GLshort>(std::lround(
                        offset.left + (offset.right - offset.left) * u1));
                const GLshort tex_top = static_cast<GLshort>(std::lround(
                        offset.top + (offset.bottom - offset.top) * v0));
                const GLshort tex_bottom = static_cast<GLshort>(std::lround(
                        offset.top + (offset.bottom - offset.top) * v1));

                Quad quad(left, right, top, bottom, offset, color, 0.0f);
                quad.vertices[0].texcoord_x = tex_left;
                quad.vertices[0].texcoord_y = tex_top;
                quad.vertices[1].texcoord_x = tex_left;
                quad.vertices[1].texcoord_y = tex_bottom;
                quad.vertices[2].texcoord_x = tex_right;
                quad.vertices[2].texcoord_y = tex_bottom;
                quad.vertices[3].texcoord_x = tex_right;
                quad.vertices[3].texcoord_y = tex_top;
                batch_quads().push_back(quad);
                return;
            }
        }

        batch_quads().emplace_back(rect.left(),
                                   rect.right(),
                                   rect.top(),
                                   rect.bottom(),
                                   offset,
                                   color,
                                   angle);
    }

// Text::Layout GraphicsGL::create_layout(const std::string &text,
//                                        Text::Font id,
//                                        Text::Alignment alignment,
//                                        int16_t maxwidth,
//                                        bool formatted,
//                                        int16_t line_adj) {
//     size_t length = text.length();

//     if (length == 0) {
//         return Text::Layout();
//     }

//     LayoutBuilder builder(fonts_[id], alignment, maxwidth, formatted,
//     line_adj);

//     const char *p_text = text.c_str();

//     size_t first = 0;
//     size_t offset = 0;

//     while (offset < length) {
//         size_t last = text.find_first_of(" \\#", offset + 1);

//         if (last == std::string::npos) {
//             last = length;
//         }

//         first = builder.add(p_text, first, offset, last);
//         offset = last;
//     }

    namespace {
        // Closing marks may not open a line; opening marks may not end one. Without this the layout
        // breaks on width alone and Chinese text ends up with a line starting on "，" or "。".
        bool is_forbidden_line_start(uint32_t c) {
            switch (c) {
                case ',': case '.': case '!': case '?': case ':': case ';':
                case ')': case ']': case '}': case '%':
                case 0x00B7:  // ·
                case 0x2014:  // —
                case 0x2019:  // ’
                case 0x201D:  // ”
                case 0x2026:  // …
                case 0x3001:  // 、
                case 0x3002:  // 。
                case 0x3009:  // 〉
                case 0x300B:  // 》
                case 0x300D:  // 」
                case 0x300F:  // 』
                case 0x3011:  // 】
                case 0x3015:  // 〕
                case 0xFF01:  // ！
                case 0xFF05:  // ％
                case 0xFF09:  // ）
                case 0xFF0C:  // ，
                case 0xFF0E:  // ．
                case 0xFF1A:  // ：
                case 0xFF1B:  // ；
                case 0xFF1F:  // ？
                case 0xFF3D:  // ］
                case 0xFF5D:  // ｝
                case 0xFF5E:  // ～
                    return true;
                default:
                    return false;
            }
        }

        bool is_forbidden_line_end(uint32_t c) {
            switch (c) {
                case '(': case '[': case '{':
                case 0x2018:  // ‘
                case 0x201C:  // “
                case 0x3008:  // 〈
                case 0x300A:  // 《
                case 0x300C:  // 「
                case 0x300E:  // 『
                case 0x3010:  // 【
                case 0x3014:  // 〔
                case 0xFF08:  // （
                case 0xFF3B:  // ［
                case 0xFF5B:  // ｛
                    return true;
                default:
                    return false;
            }
        }

        bool is_word_cp(uint32_t c) {
            return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z')
                   || (c >= 'a' && c <= 'z');
        }

        uint32_t first_codepoint(const std::string &text) {
            if (text.empty()) {
                return 0;
            }

            const auto lead = static_cast<unsigned char>(text[0]);

            if ((lead & 0x80) == 0) {
                return lead;
            }

            size_t extra = 0;

            if ((lead & 0xE0) == 0xC0) {
                extra = 1;
            } else if ((lead & 0xF0) == 0xE0) {
                extra = 2;
            } else if ((lead & 0xF8) == 0xF0) {
                extra = 3;
            }

            uint32_t cp = lead & ((1u << (6 - extra)) - 1);

            for (size_t i = 1; i <= extra && i < text.size(); i++) {
                cp = (cp << 6) | (static_cast<unsigned char>(text[i]) & 0x3F);
            }

            return cp;
        }
    }  // namespace

    Text::Layout GraphicsGL::create_layout(
            const std::vector<uint32_t> &text_as_values,
            const std::vector<Text::Font> &fonts,
            Text::Font id,
            Text::Alignment alignment,
            int16_t maxwidth,
            bool formatted,
            int16_t line_adj) {
        const size_t length = text_as_values.size();

        if (length == 0) {
            return Text::Layout();
        }

        const int16_t max_width = maxwidth > 0 ? maxwidth : 800;
        const int16_t linespace = font_linespace(id);

        enum class TokKind : uint8_t { GLYPH, SPACE, MARK, BREAK };
        enum class BreakKind : uint8_t { NONE, LF, CR };

        struct Tok {
            TokKind kind = TokKind::GLYPH;
            BreakKind brk = BreakKind::NONE;
            size_t idx = 0;
            size_t count = 1;
            uint32_t cp = 0;
            Text::Font font = Text::Font::A11M;
            Color::Name color = Color::Name::NUM_COLORS;
            int16_t advance = 0;
        };

        auto is_digit_cp = [](uint32_t c) {
            return c >= '0' && c <= '9';
        };

        auto font_at = [&](size_t index) {
            return index < fonts.size() ? fonts[index] : id;
        };

        // `#e` swaps every glyph after it to the bold cut of the same size and `#n` swaps it back.
        auto emphatic_font = [](Text::Font f) {
            switch (f) {
                case Text::Font::A11M: return Text::Font::A11B;
                case Text::Font::A12M: return Text::Font::A12B;
                case Text::Font::A13M: return Text::Font::A13B;
                case Text::Font::A15M: return Text::Font::A15B;
                default: return f;
            }
        };

        std::vector<Tok> tokens;
        Color::Name color = Color::Name::NUM_COLORS;
        bool emphasis = false;
        size_t i = 0;

        while (i < length) {
            const uint32_t c = text_as_values[i];

            Tok tok;
            tok.idx = i;
            tok.font = emphasis ? emphatic_font(font_at(i)) : font_at(i);
            tok.color = color;

            if (formatted && c == '#') {
                size_t len = 1;

                if (i + 1 < length) {
                    const uint32_t mark = text_as_values[i + 1];

                    switch (mark) {
                        case 'k': color = Color::Name::DARKGREY; len = 2; break;
                        case 'b': color = Color::Name::BLUE; len = 2; break;
                        case 'r': color = Color::Name::RED; len = 2; break;
                        case 'c': color = Color::Name::ORANGE; len = 2; break;
                        case 'g': color = Color::Name::GREEN; len = 2; break;
                        case 'e': emphasis = true; len = 2; break;
                        case 'n': emphasis = false; len = 2; break;
                        case 'l': len = 2; break;
                        case 'L': {
                            size_t j = i + 2;

                            while (j < length && is_digit_cp(text_as_values[j])) {
                                j++;
                            }

                            if (j < length && text_as_values[j] == '#') {
                                j++;
                            }

                            len = j - i;
                        } break;
                        default: len = 1; break;
                    }
                }

                tok.kind = TokKind::MARK;
                tok.count = len;
                tok.color = color;
                tokens.push_back(tok);
                i += len;
                continue;
            }

            if (formatted && c == '\\') {
                size_t len = 1;
                BreakKind brk = BreakKind::NONE;

                if (i + 1 < length) {
                    const uint32_t next = text_as_values[i + 1];
                    len = 2;

                    if (next == 'n') {
                        brk = BreakKind::LF;
                    } else if (next == 'r') {
                        brk = BreakKind::CR;
                    }
                }

                tok.kind = brk == BreakKind::NONE ? TokKind::MARK : TokKind::BREAK;
                tok.brk = brk;
                tok.count = len;
                tokens.push_back(tok);
                i += len;
                continue;
            }

            if (c == 10 || c == 13) {
                tok.kind = TokKind::BREAK;
                tok.brk = c == 10 ? BreakKind::LF : BreakKind::CR;
                tokens.push_back(tok);
                i++;
                continue;
            }

            if (c < 32) {
                tok.kind = TokKind::MARK;
                tokens.push_back(tok);
                i++;
                continue;
            }

            if (c == ' ') {
                tok.kind = TokKind::SPACE;
                tok.advance = glyph_advance(' ', tok.font);
                tokens.push_back(tok);
                i++;
                continue;
            }

            tok.kind = TokKind::GLYPH;
            tok.cp = c;
            tok.advance = glyph_advance(c, tok.font);
            tokens.push_back(tok);
            i++;
        }

        std::vector<int16_t> advances(length + 1, 0);
        std::vector<Text::Layout::Line> out_lines;
        std::vector<Text::Layout::Word> current_words;
        int16_t ax = 0;
        int16_t ay = linespace;
        int16_t width = 0;
        int16_t endy = 0;
        bool line_has_glyph = false;

        bool word_active = false;
        size_t w_first = 0;
        size_t w_last = 0;
        Text::Font w_font = id;
        Color::Name w_color = Color::Name::NUM_COLORS;

        auto flush_word = [&]() {
            if (word_active) {
                current_words.push_back({ w_first, w_last, w_font, w_color });
                word_active = false;
            }
        };

        auto assign_advances = [&](const Tok &tok) {
            for (size_t k = 0; k < tok.count && tok.idx + k < advances.size(); k++) {
                advances[tok.idx + k] = ax;
            }
        };

        auto make_line_x = [&]() -> int16_t {
            if (alignment == Text::Alignment::CENTER) {
                return static_cast<int16_t>(-ax / 2);
            }
            if (alignment == Text::Alignment::RIGHT) {
                return static_cast<int16_t>(-ax);
            }
            return 0;
        };

        auto start_new_line = [&]() {
            flush_word();

            Text::Layout::Line line;
            line.words = current_words;
            line.position = Point<int16_t>(make_line_x(), ay);
            out_lines.push_back(std::move(line));
            current_words.clear();

            endy = ay;
            ax = 0;
            line_has_glyph = false;
            ay = static_cast<int16_t>(ay + linespace);

            if (!out_lines.empty()) {
                ay = static_cast<int16_t>(ay - line_adj);
            }
        };

        size_t t = 0;

        while (t < tokens.size()) {
            const Tok &tk = tokens[t];

            if (tk.kind == TokKind::MARK) {
                flush_word();
                assign_advances(tk);
                t++;
                continue;
            }

            if (tk.kind == TokKind::SPACE) {
                flush_word();
                assign_advances(tk);

                if (line_has_glyph) {
                    ax = static_cast<int16_t>(ax + tk.advance);
                    if (width < ax) {
                        width = ax;
                    }
                }

                t++;
                continue;
            }

            if (tk.kind == TokKind::BREAK) {
                flush_word();
                assign_advances(tk);

                if (tk.brk == BreakKind::LF || (tk.brk == BreakKind::CR && ax > 0)) {
                    start_new_line();
                }

                t++;
                continue;
            }

            size_t chunk_begin = t;
            size_t chunk_end = t;
            int32_t chunk_width = 0;

            while (chunk_end < tokens.size()
                   && tokens[chunk_end].kind != TokKind::SPACE
                   && tokens[chunk_end].kind != TokKind::BREAK) {
                if (tokens[chunk_end].kind == TokKind::GLYPH) {
                    chunk_width += tokens[chunk_end].advance;
                }
                chunk_end++;
            }

            size_t first_glyph_tok = SIZE_MAX;

            for (size_t q = chunk_begin; q < chunk_end; q++) {
                if (tokens[q].kind == TokKind::GLYPH) {
                    first_glyph_tok = q;
                    break;
                }
            }

            if (line_has_glyph && static_cast<int32_t>(ax) + chunk_width > max_width
                && chunk_width <= max_width
                && !(first_glyph_tok != SIZE_MAX
                     && is_forbidden_line_start(tokens[first_glyph_tok].cp))) {
                start_new_line();
            }

            size_t pos = chunk_begin;

            while (pos < chunk_end) {
                const int32_t limit =
                    line_has_glyph ? (static_cast<int32_t>(max_width) - ax)
                                   : static_cast<int32_t>(max_width);
                int32_t used = 0;
                int32_t glyph_count = 0;
                size_t seg_end = pos;
                size_t k = pos;

                for (; k < chunk_end; k++) {
                    const Tok &ct = tokens[k];

                    if (ct.kind == TokKind::MARK) {
                        seg_end = k + 1;
                        continue;
                    }

                    const int32_t w = ct.advance;

                    if (used + w > limit) {
                        if (glyph_count == 0
                            && (!line_has_glyph || is_forbidden_line_start(ct.cp))) {
                            // A line always holds at least one glyph, and a closing mark that
                            // would open the next line hangs on the end of this one instead.
                            used += w;
                            glyph_count++;
                            seg_end = k + 1;
                            k++;
                        }
                        break;
                    }

                    used += w;
                    glyph_count++;
                    seg_end = k + 1;
                }

                if (glyph_count == 0) {
                    if (line_has_glyph) {
                        start_new_line();
                        continue;
                    }

                    seg_end = pos + 1;
                }

                if (k < chunk_end && glyph_count > 0) {
                    size_t first_seg_glyph = SIZE_MAX;

                    for (size_t q = pos; q < k; q++) {
                        if (tokens[q].kind == TokKind::GLYPH) {
                            first_seg_glyph = q;
                            break;
                        }
                    }

                    size_t split = k;

                    while (tokens[split].kind == TokKind::GLYPH) {
                        size_t prev_glyph = SIZE_MAX;

                        for (size_t q = split; q > pos;) {
                            q--;
                            if (tokens[q].kind == TokKind::GLYPH) {
                                prev_glyph = q;
                                break;
                            }
                        }

                        if (prev_glyph == SIZE_MAX
                            || (!line_has_glyph && prev_glyph == first_seg_glyph)) {
                            break;
                        }

                        const uint32_t next_cp = tokens[split].cp;
                        const uint32_t prev_cp = tokens[prev_glyph].cp;

                        if (is_forbidden_line_start(next_cp)
                            || is_forbidden_line_end(prev_cp)) {
                            split = prev_glyph;
                            continue;
                        }

                        if (!is_word_cp(prev_cp) || !is_word_cp(next_cp)) {
                            break;
                        }

                        // Keep a run of letters or digits on one line when it fits on a line of
                        // its own; a run wider than the column has to be broken somewhere.
                        size_t run_start = prev_glyph;
                        size_t run_end = split;

                        while (true) {
                            size_t before = SIZE_MAX;

                            for (size_t q = run_start; q > pos;) {
                                q--;
                                if (tokens[q].kind == TokKind::GLYPH) {
                                    before = q;
                                    break;
                                }
                            }

                            if (before == SIZE_MAX || !is_word_cp(tokens[before].cp)) {
                                break;
                            }

                            run_start = before;
                        }

                        while (true) {
                            size_t after = SIZE_MAX;

                            for (size_t q = run_end + 1; q < chunk_end; q++) {
                                if (tokens[q].kind == TokKind::GLYPH) {
                                    after = q;
                                    break;
                                }
                            }

                            if (after == SIZE_MAX || !is_word_cp(tokens[after].cp)) {
                                break;
                            }

                            run_end = after;
                        }

                        int32_t run_width = 0;

                        for (size_t q = run_start; q <= run_end; q++) {
                            if (tokens[q].kind == TokKind::GLYPH) {
                                run_width += tokens[q].advance;
                            }
                        }

                        if (run_width > max_width
                            || (!line_has_glyph && run_start == first_seg_glyph)) {
                            break;
                        }

                        split = run_start;
                    }

                    seg_end = split;
                }

                for (size_t q = pos; q < seg_end; q++) {
                    const Tok &pt = tokens[q];

                    if (pt.kind == TokKind::MARK) {
                        flush_word();
                        assign_advances(pt);
                        continue;
                    }

                    if (word_active && w_last == pt.idx && w_font == pt.font
                        && w_color == pt.color) {
                        w_last = pt.idx + pt.count;
                    } else {
                        flush_word();
                        word_active = true;
                        w_first = pt.idx;
                        w_last = pt.idx + pt.count;
                        w_font = pt.font;
                        w_color = pt.color;
                    }

                    for (size_t z = 0; z < pt.count && pt.idx + z < advances.size(); z++) {
                        advances[pt.idx + z] = ax;
                    }

                    ax = static_cast<int16_t>(ax + pt.advance);

                    if (width < ax) {
                        width = ax;
                    }

                    line_has_glyph = true;
                }

                pos = seg_end;

                if (pos < chunk_end) {
                    start_new_line();
                }
            }

            t = chunk_end;
        }

        flush_word();

        Text::Layout::Line last_line;
        last_line.words = current_words;
        last_line.position = Point<int16_t>(make_line_x(), ay);
        out_lines.push_back(std::move(last_line));

        advances[length] = ax;

        return Text::Layout(out_lines, advances, width, ay, ax, endy);
    }

    namespace {
    // A run of digits is one word as far as wrapping goes. Chinese has no spaces for the layout to
    // break on, so a whole sentence arrives as a single run and every break inside it is chosen by
    // the width alone - which is how 「每提高10级」 came apart between the 1 and the 0.
    bool is_digit(uint32_t codepoint) {
        return codepoint >= '0' && codepoint <= '9';
    }
    }  // namespace

    size_t GraphicsGL::LayoutBuilder::add(const unsigned int *text,
                                          size_t prev,
                                          size_t first,
                                          size_t last,
                                          bool font_break) {
        if (first == last) {
            return prev;
        }

        const Text::Font run_font = fonts_[first];
        Text::Font last_font = font_id_;
        Color::Name last_color = color_;

        if (font_break) {
            add_word(prev, first, last_font, last_color);
            prev = first;
            font_id_ = run_font;
            last_font = run_font;
        }

        size_t skip = 0;
        bool linebreak = false;

        if (formatted_) {
            switch (text[first]) {
                case '\\':
                    if (first + 1 < last) {
                        switch (text[first + 1]) {
                            case 'n':
                                linebreak = true;
                                break;
                            case 'r':
                                linebreak = ax_ > 0;
                                break;
                        }

                        skip++;
                    }

                    skip++;
                    break;
                case '#':
                    if (first + 1 < last) {
                        switch (text[first + 1]) {
                            case 'k':
                                color_ = Color::Name::DARKGREY;
                                skip++;
                                break;
                            case 'b':
                                color_ = Color::Name::BLUE;
                                skip++;
                                break;
                            case 'r':
                                color_ = Color::Name::RED;
                                skip++;
                                break;
                            case 'c':
                                color_ = Color::Name::ORANGE;
                                skip++;
                                break;
                            case 'g':
                                color_ = Color::Name::GREEN;
                                skip++;
                                break;
                            case 'L':
                                // The number of the answer is part of the mark that opens it, not a
                                // character: the layout used to letter it, so every answer of a
                                // character's came up reading 「01. …」 for 「1. …」.
                                skip++;

                                while (first + 1 + skip < last
                                       && is_digit(text[first + 1 + skip])) {
                                    skip++;
                                }

                                break;
                            case 'l':
                                skip++;
                                break;
                            default:
                                break;
                        }
                    }

                    skip++;
                    break;
            }
        }

        int16_t wordwidth = 0;

        if (linebreak && skip > 0) {
            // A run that opens with a break marker used to be placed without ever being measured,
            // because the measuring below is skipped the moment a break is seen. Any sentence with
            // no spaces in it - which is every Chinese one - is a single run, so it landed as one
            // line straight past the wrap. The marker is applied here and the glyphs after it are
            // measured and split as a run of their own.
            add_word(prev, first, last_font, last_color);

            start_line();

            size_t content = first + skip;

            for (size_t pos = first; pos < content; pos++) {
                advances_.push_back(ax_);
            }

            font_id_ = run_font;
            return add(text, content, content, last, false);
        }

        if (!linebreak) {
            for (size_t i = first; i < last; i++) {
                auto c = text[i];

                if (c < 32) {
                    if (c == 10) { // 10 = line feed
                        linebreak = true;
                    } else if (c == 13) { // 13 = carriage return
                        linebreak = ax_ > 0;
                    }

                    continue;
                }

                wordwidth += graphics_.glyph_advance(c, run_font);

                if (wordwidth > max_width_) {
                    if (last - first == 1) {
                        font_id_ = run_font;
                        return last;
                    }

                    // The overflow only says where the line runs out, not where the word does. A
                    // break that fell inside a number is moved back to the front of it, so the whole
                    // number goes to the next line instead of being split into two.
                    size_t split = i;

                    while (split > first && is_digit(text[split - 1])) {
                        split--;
                    }

                    // Kept only when something actually precedes the digits. A number too wide for
                    // the column on its own has to be broken somewhere, and backing up to the start
                    // of the run would ask for the same split again for ever.
                    if (split > first) {
                        i = split;
                    }

                    prev = add(text, prev, first, i, false);
                    return add(text, prev, i, last, false);
                }
            }
        }

        bool newword = skip > 0;
        bool newline = linebreak || ax_ + wordwidth > max_width_;

        if (newword || newline) {
            add_word(prev, first, last_font, last_color);
        }

        if (newline) {
            start_line();
        }

        for (size_t pos = first; pos < last; pos++) {
            auto c = text[pos];
            const int16_t advance = graphics_.glyph_advance(c, run_font);

            advances_.push_back(ax_);

            if (pos < first + skip || newline && c == ' ') {
                continue;
            }

            if (c < 32) {
                continue;
            }

            ax_ += advance;

            if (width_ < ax_) {
                width_ = ax_;
            }
        }

        font_id_ = run_font;

        if (newword || newline) {
            return first + skip;
        }

        return prev;
    }

    GraphicsGL::LayoutBuilder::LayoutBuilder(GraphicsGL &graphics,
                                             const std::vector<Text::Font> &fonts,
                                             Text::Font id,
                                             Text::Alignment a,
                                             int16_t mw,
                                             bool fm,
                                             int16_t la) :
            graphics_(graphics),
            fonts_(fonts),
            id_(id),
            alignment_(a),
            max_width_(mw),
            formatted_(fm),
            line_adj_(la),
            font_id_(id),
            color_(Color::Name::NUM_COLORS),
            ax_(0),
            ay_(graphics.font_linespace(id)),
            width_(0),
            endy_(0) {
        if (max_width_ == 0) {
            max_width_ = 800;
        }
    }

// size_t GraphicsGL::LayoutBuilder::add(const char *text,
//                                       size_t prev,
//                                       size_t first,
//                                       size_t last) {
//     if (first == last) {
//         return prev;
//     }

//     Text::Font last_font = font_id_;
//     Color::Name last_color = color_;
//     size_t skip = 0;
//     bool linebreak = false;

//     if (formatted_) {
//         switch (text[first]) {
//             case '\\':
//                 if (first + 1 < last) {
//                     switch (text[first + 1]) {
//                         case 'n': linebreak = true; break;
//                         case 'r': linebreak = ax_ > 0; break;
//                     }

//                     skip++;
//                 }

//                 skip++;
//                 break;
//             case '#':
//                 if (first + 1 < last) {
//                     switch (text[first + 1]) {
//                         case 'k': color_ = Color::Name::DARKGREY; break;
//                         case 'b': color_ = Color::Name::BLUE; break;
//                         case 'r': color_ = Color::Name::RED; break;
//                         case 'c': color_ = Color::Name::ORANGE; break;
//                     }

//                     skip++;
//                 }

//                 skip++;
//                 break;
//         }
//     }

//     int16_t wordwidth = 0;

//     if (!linebreak) {
//         for (size_t i = first; i < last; i++) {
//             auto c = text[i];
//             wordwidth += font_.chars[c].ax;

//             if (wordwidth > max_width_) {
//                 if (last - first == 1) {
//                     return last;
//                 }

//                 prev = add(text, prev, first, i);
//                 return add(text, prev, i, last);
//             }
//         }
//     }

//     bool newword = skip > 0;
//     bool newline = linebreak || ax_ + wordwidth > max_width_;

//     if (newword || newline) {
//         add_word(prev, first, last_font, last_color);
//     }

//     if (newline) {
//         add_line();

//         endy_ = ay_;
//         ax_ = 0;
//         ay_ += font_.linespace();

//         if (!lines_.empty()) {
//             ay_ -= line_adj_;
//         }
//     }

//     for (size_t pos = first; pos < last; pos++) {
//         auto c = text[pos];
//         const Font::Char &ch = font_.chars[c];

//         advances_.push_back(ax_);

//         if (pos < first + skip || newline && c == ' ') {
//             continue;
//         }

//         ax_ += ch.ax;

//         if (width_ < ax_) {
//             width_ = ax_;
//         }
//     }

//     if (newword || newline) {
//         return first + skip;
//     }

//     return prev;
// }

    Text::Layout GraphicsGL::LayoutBuilder::finish(size_t first, size_t last) {
        add_word(first, last, font_id_, color_);
        add_line();

        advances_.push_back(ax_);

        return Text::Layout(lines_, advances_, width_, ay_, ax_, endy_);
    }

    void GraphicsGL::LayoutBuilder::add_word(size_t word_first,
                                             size_t word_last,
                                             Text::Font word_font,
                                             Color::Name word_color) {
        words_.push_back({word_first, word_last, word_font, word_color});
    }

    void GraphicsGL::LayoutBuilder::add_line() {
        int16_t line_x = 0;
        int16_t line_y = ay_;

        switch (alignment_) {
            case Text::Alignment::CENTER:
                line_x -= ax_ / 2;
                break;
            case Text::Alignment::RIGHT:
                line_x -= ax_;
                break;
        }

        lines_.push_back({words_, {line_x, line_y}});
        words_.clear();
    }

    void GraphicsGL::LayoutBuilder::start_line() {
        add_line();

        endy_ = ay_;
        ax_ = 0;
        ay_ += graphics_.font_linespace(id_);

        if (!lines_.empty()) {
            ay_ -= line_adj_;
        }
    }

// void GraphicsGL::draw_text(const DrawArgument &args,
//                            const Range<int16_t> &vertical,
//                            const std::string &text,
//                            const Text::Layout &layout,
//                            Text::Font id,
//                            Color::Name colorid,
//                            Text::Background background) {
//     if (locked_) {
//         return;
//     }

//     const Color &color = args.get_color();

//     if (text.empty() || color.invisible()) {
//         return;
//     }

//     auto vec = to_utf8_vector(text);

//     const Font &font = fonts_[id];

//     GLshort x = args.get_pos().x();
//     GLshort y = args.get_pos().y();
//     GLshort w = layout.width();
//     GLshort h = layout.height();
//     GLshort minheight = vertical.first() > 0 ? vertical.first() :
//     SCREEN.top(); GLshort maxheight =
//         vertical.second() > 0 ? vertical.second() : SCREEN.bottom();

//     switch (background) {
//         case Text::Background::NAMETAG:
//             // If ever changing code in here confirm placements with map
//             10000 for (const Text::Layout::Line &line : layout) {
//                 GLshort left = x + line.position.x() - 1;
//                 GLshort right = left + w + 3;
//                 GLshort top = y + line.position.y() - font.linespace() + 6;
//                 GLshort bottom = top + h - 2;
//                 Color ntcolor = Color(0.0f, 0.0f, 0.0f, 0.6f);

//                 quads_.emplace_back(left,
//                                     right,
//                                     top,
//                                     bottom,
//                                     null_offset_,
//                                     ntcolor,
//                                     0.0f);
//                 quads_.emplace_back(left - 1,
//                                     left,
//                                     top + 1,
//                                     bottom - 1,
//                                     null_offset_,
//                                     ntcolor,
//                                     0.0f);
//                 quads_.emplace_back(right,
//                                     right + 1,
//                                     top + 1,
//                                     bottom - 1,
//                                     null_offset_,
//                                     ntcolor,
//                                     0.0f);
//             }

//             break;
//     }

//     for (const Text::Layout::Line &line : layout) {
//         Point<int16_t> position = line.position;

//         for (const Text::Layout::Word &word : line.words) {
//             GLshort ax = position.x() + layout.advance(word.first);
//             GLshort ay = position.y();

//             const GLfloat *wordcolor = nullptr;

//             if (word.color < Color::Name::NUM_COLORS) {
//                 wordcolor = Color::colors[word.color];
//             } else {
//                 wordcolor = Color::colors[colorid];
//             }

//             Color abscolor =
//                 color * Color(wordcolor[0], wordcolor[1],
//                 wordcolor[2], 1.0f);

//             for (size_t pos = word.first; pos < word.last; ++pos) {
//                 auto c = static_cast<unsigned char>(text[pos]);
//                 const Font::Char &ch = font.chars[c];

//                 GLshort char_x = x + ax + ch.bl;
//                 GLshort char_y = y + ay - ch.bt;
//                 GLshort char_width = ch.bw;
//                 GLshort char_height = ch.bh;
//                 GLshort char_bottom = char_y + char_height;

//                 Offset offset = ch.offset;

//                 if (char_bottom > maxheight) {
//                     GLshort bottom_adjust = char_bottom - maxheight;

//                     if (bottom_adjust < 10) {
//                         offset.bottom -= bottom_adjust;
//                         char_bottom -= bottom_adjust;
//                     } else {
//                         continue;
//                     }
//                 }

//                 if (char_y < minheight) {
//                     continue;
//                 }

//                 if (ax == 0 && c == ' ') {
//                     continue;
//                 }

//                 ax += ch.ax;

//                 if (char_width <= 0 || char_height <= 0) {
//                     continue;
//                 }

//                 quads_.emplace_back(char_x,
//                                     char_x + char_width,
//                                     char_y,
//                                     char_bottom,
//                                     offset,
//                                     abscolor,
//                                     0.0f);
//             }
//         }
//     }
// }

    Text::VerticalInk GraphicsGL::measure_ink_vertical(const std::vector<uint32_t> &text,
                                                       const Text::Layout &layout,
                                                       Text::Font id) {
        Text::VerticalInk ink{0, 0};
        bool found = false;

        for (const Text::Layout::Line &line: layout) {
            // The layout stores each line's baseline offset from the draw origin.
            const int16_t baseline = line.position.y();

            for (const Text::Layout::Word &word: line.words) {
                const Text::Font word_font =
                        word.font < Text::Font::NUM_FONTS ? word.font : id;

                for (size_t pos = word.first; pos < word.last; ++pos) {
                    const Glyph &ch = get_glyph(text[pos], word_font);

                    if (ch.bw <= 0 || ch.bh <= 0) {
                        continue;
                    }

                    const int16_t glyph_top = baseline - ch.bt;
                    const int16_t glyph_bottom = glyph_top + ch.bh;

                    if (found) {
                        ink.top = std::min(ink.top, glyph_top);
                        ink.bottom = std::max(ink.bottom, glyph_bottom);
                    } else {
                        ink.top = glyph_top;
                        ink.bottom = glyph_bottom;
                        found = true;
                    }
                }
            }
        }

        return ink;
    }

    Range<int16_t> GraphicsGL::ink_horizontal(const std::vector<uint32_t> &text,
                                              const Text::Layout &layout,
                                              const Text::Layout::Line &line,
                                              Text::Font id,
                                              int16_t x) {
        int16_t ink_left = 0;
        int16_t ink_right = 0;
        bool found = false;

        for (const Text::Layout::Word &word: line.words) {
            const Text::Font word_font =
                    word.font < Text::Font::NUM_FONTS ? word.font : id;

            for (size_t pos = word.first; pos < word.last; ++pos) {
                const Glyph &ch = get_glyph(text[pos], word_font);

                if (ch.bw <= 0 || ch.bh <= 0) {
                    continue;
                }

                const int16_t glyph_left =
                    x + line.position.x() + layout.advance(pos) + ch.bl;
                const int16_t glyph_right = glyph_left + ch.bw;

                if (found) {
                    ink_left = std::min(ink_left, glyph_left);
                    ink_right = std::max(ink_right, glyph_right);
                } else {
                    ink_left = glyph_left;
                    ink_right = glyph_right;
                    found = true;
                }
            }
        }

        if (!found) {
            ink_left = x + line.position.x();
            ink_right = ink_left + layout.width();
        }

        return Range<int16_t>(ink_left, ink_right);
    }

    void GraphicsGL::draw_text(const DrawArgument &args,
                               const Range<int16_t> &vertical,
                               const std::vector<uint32_t> &text,
                               const Text::Layout &layout,
                               Text::Font id,
                               Color::Name colorid,
                               Text::Background background) {
        draw_text_impl(args, vertical, text, layout, id, colorid, background, false);
    }

    void GraphicsGL::draw_scene_text(const DrawArgument &args,
                                     const Range<int16_t> &vertical,
                                     const std::vector<uint32_t> &text,
                                     const Text::Layout &layout,
                                     Text::Font id,
                                     Color::Name colorid,
                                     Text::Background background) {
        draw_text_impl(args, vertical, text, layout, id, colorid, background, true);
    }

    void GraphicsGL::draw_text_impl(const DrawArgument &args,
                                    const Range<int16_t> &vertical,
                                    const std::vector<uint32_t> &text,
                                    const Text::Layout &layout,
                                    Text::Font id,
                                    Color::Name colorid,
                                    Text::Background background,
                                    bool in_scene) {
        if (locked_) {
            return;
        }

        const Color &color = args.get_color();

        if (text.empty() || color.invisible()) {
            return;
        }

        GLshort x = args.get_pos().x();
        GLshort y = args.get_pos().y();
        GLshort w = layout.width();
        GLshort h = layout.height();
        const bool clipped = !vertical.empty();
        GLshort minheight = clipped ? vertical.first() : SCREEN.top();
        GLshort maxheight = clipped ? vertical.second() : SCREEN.bottom();

        // Text is submitted in the device pixels of the target it is composited onto, at the density
        // the glyphs were rasterised for. Everything else in the same pass is still in logical pixels
        // and gets magnified, but a letter that goes through that magnification arrives as a blurred
        // average of itself - and, because the squeeze is not the same at every position, the strokes
        // of one word come out a shade heavier than the strokes of the next.
        const float density = active_atlas().text_scale;

        auto to_device = [density](int32_t logical) {
            return static_cast<int32_t>(std::lround(logical * density));
        };

        const GLshort dev_min = static_cast<GLshort>(to_device(minheight));
        const GLshort dev_max = static_cast<GLshort>(to_device(maxheight));

        // The draw origin is snapped once and every glyph keeps a fixed device offset from it.
        // Rounding each glyph's absolute position instead sends two glyphs of one word opposite
        // ways on a fractional density (1.5x is what a 1080p panel gives the 1280-wide view), so
        // the spacing inside the word changes by a pixel every frame the camera moves and the
        // lettering reads as torn apart while it travels.
        const int32_t dev_x = to_device(x);
        const int32_t dev_y = to_device(y);

        // Interface lettering is queued with the rest of the interface, in the order the windows drew
        // it, and only flagged, so that a window opened later still covers an earlier one's text.
        // Scene lettering that asked to be layered sits in the scene's own quad list at its draw
        // position in device pixels; flush() splits that list by the flag and switches the screen
        // size between the sprites' logical space and the lettering's native pixels.
        auto emit_text = [this, in_scene](GLshort left, GLshort right, GLshort top, GLshort bottom,
                                          const Offset &offset, const Color &color) {
            std::vector<Quad> &batch = in_scene ? batch_quads() : batch_text_quads();

            batch.emplace_back(left, right, top, bottom, offset, color, 0.0f);
            batch.back().text = true;
        };

        struct LineInk {
            int32_t left = 0;
            int32_t right = 0;
            bool found = false;
        };
        std::vector<LineInk> line_inks;

        switch (background) {
            case Text::Background::NAMETAG: {
                // If ever changing code in here confirm placements with map 10000
                // The plate has to follow the real ink box. Deriving it from the font's synthetic
                // line spacing only happened to look centred for the bundled latin faces, whose ink
                // reaches as high as the x-height; a CJK glyph's tight box fills nearly the whole
                // ascent and then sits flush against the top edge with the spare band below it.
                // Horizontally the advance box has the same problem: alignment centres it around the
                // draw position, but a glyph's left side bearing is not its right one, so the ink
                // sits off-centre inside it and the plate drifts away from the text.
                static constexpr int16_t NAMETAG_PAD = 2;
                const int32_t pad = to_device(NAMETAG_PAD);
                const int32_t ear = std::max<int32_t>(1, to_device(1));

                int32_t ink_top = 0;
                int32_t ink_bottom = 0;
                bool ink_found = false;

                for (const Text::Layout::Line &line: layout) {
                    LineInk li;
                    const int32_t baseline = dev_y + to_device(line.position.y());

                    for (const Text::Layout::Word &word: line.words) {
                        const Text::Font word_font =
                                word.font < Text::Font::NUM_FONTS ? word.font : id;
                        int32_t pen = line.position.x() + layout.advance(word.first);

                        for (size_t pos = word.first; pos < word.last; ++pos) {
                            const Glyph &ch = get_glyph(text[pos], word_font);
                            const int32_t glyph_left = dev_x + to_device(pen) + ch.dx;
                            pen += ch.ax;

                            if (ch.nw <= 0 || ch.nh <= 0) {
                                continue;
                            }

                            const int32_t glyph_top = baseline - ch.dy;
                            const int32_t glyph_right = glyph_left + ch.nw;
                            const int32_t glyph_bottom = glyph_top + ch.nh;

                            if (!li.found) {
                                li.left = glyph_left;
                                li.right = glyph_right;
                                li.found = true;
                            } else {
                                li.left = std::min(li.left, glyph_left);
                                li.right = std::max(li.right, glyph_right);
                            }

                            if (!ink_found) {
                                ink_top = glyph_top;
                                ink_bottom = glyph_bottom;
                                ink_found = true;
                            } else {
                                ink_top = std::min(ink_top, glyph_top);
                                ink_bottom = std::max(ink_bottom, glyph_bottom);
                            }
                        }
                    }

                    if (!li.found) {
                        // A line of blanks has no ink to wrap: the plate falls back to the advance
                        // box of the line.
                        li.left = dev_x + to_device(line.position.x());
                        li.right = li.left + to_device(layout.width());
                    }

                    line_inks.push_back(li);
                }

                if (!ink_found) {
                    // Nothing to measure at all - a run of blanks still gets the old band.
                    ink_top = dev_y + to_device(6);
                    ink_bottom = dev_y + to_device(6 + h - 2);
                } else {
                    ink_top -= pad;
                    ink_bottom += pad;
                }

                Color ntcolor = Color(0.0f, 0.0f, 0.0f, 0.6f * color.a());

                // The plate rides with the ink it is behind, so it is measured from the same
                // device-pixel glyph boxes the draw loop uses and submitted in the same batch.
                for (const LineInk &li: line_inks) {
                    const GLshort left = static_cast<GLshort>(li.left - pad);
                    const GLshort right = static_cast<GLshort>(li.right + pad);
                    const GLshort top = static_cast<GLshort>(ink_top);
                    const GLshort bottom = static_cast<GLshort>(ink_bottom);

                    emit_text(left, right, top, bottom, null_offset_, ntcolor);
                    emit_text(static_cast<GLshort>(left - ear),
                              left,
                              static_cast<GLshort>(top + ear),
                              static_cast<GLshort>(bottom - ear),
                              null_offset_,
                              ntcolor);
                    emit_text(right,
                              static_cast<GLshort>(right + ear),
                              static_cast<GLshort>(top + ear),
                              static_cast<GLshort>(bottom - ear),
                              null_offset_,
                              ntcolor);
                }

                break;
            }
        }

        for (const Text::Layout::Line &line: layout) {
            Point<int16_t> position = line.position;
            const int32_t baseline = dev_y + to_device(position.y());

            for (const Text::Layout::Word &word: line.words) {
                int32_t ax = position.x() + layout.advance(word.first);

                const GLfloat *wordcolor = nullptr;

                if (word.color < Color::Name::NUM_COLORS) {
                    wordcolor = Color::colors[word.color];
                } else {
                    wordcolor = Color::colors[colorid];
                }

                Color abscolor =
                        color * Color(wordcolor[0], wordcolor[1], wordcolor[2], 1.0f);
                const Text::Font word_font =
                        word.font < Text::Font::NUM_FONTS ? word.font : id;

                for (size_t pos = word.first; pos < word.last; ++pos) {
                    auto c = text[pos];
                    const Glyph &ch = get_glyph(c, word_font);

                    if (ax == 0 && c == ' ') {
                        continue;
                    }

                    // The pen advances in logical pixels, because that is what the layout counts
                    // in, and only the origin is snapped to a device pixel; each glyph then sits at
                    // its pen's fixed offset from that origin. Where the ink starts inside the pen
                    // and how far it reaches are taken from the bitmap's own device box, so the
                    // glyph is painted with the exact pixels the platform renderer produced and
                    // never drifts against its neighbours.
                    const GLshort char_x = static_cast<GLshort>(dev_x + to_device(ax) + ch.dx);
                    ax += ch.ax;

                    if (ch.nw <= 0 || ch.nh <= 0) {
                        continue;
                    }

                    GLshort char_y = static_cast<GLshort>(baseline - ch.dy);
                    GLshort char_right = static_cast<GLshort>(char_x + ch.nw);
                    GLshort char_bottom = static_cast<GLshort>(char_y + ch.nh);

                    Offset offset = ch.offset;

                    if (char_bottom <= dev_min || char_y >= dev_max) {
                        continue;
                    }

                    if (char_y < dev_min) {
                        const GLshort top_adjust = dev_min - char_y;
                        offset.top = static_cast<GLshort>(offset.top + top_adjust);
                        char_y = dev_min;
                    }

                    if (char_bottom > dev_max) {
                        const GLshort bottom_adjust = char_bottom - dev_max;
                        offset.bottom =
                            static_cast<GLshort>(offset.bottom - bottom_adjust);
                        char_bottom = dev_max;
                    }

                    emit_text(char_x, char_right, char_y, char_bottom, offset, abscolor);
                }
            }
        }
    }

    void GraphicsGL::draw_rectangle(int16_t x,
                                    int16_t y,
                                    int16_t width,
                                    int16_t height,
                                    float red,
                                    float green,
                                    float blue,
                                    float alpha) {
        if (locked_) {
            return;
        }

        batch_quads().emplace_back(x,
                                   x + width,
                                   y,
                                   y + height,
                                   null_offset_,
                                   Color(red, green, blue, alpha),
                                   0.0f);
    }

    void GraphicsGL::draw_mesh_triangle(float ax,
                                        float ay,
                                        const Color &ca,
                                        float bx,
                                        float by,
                                        const Color &cb,
                                        float cx,
                                        float cy,
                                        const Color &cc) {
        if (locked_) {
            return;
        }

        const Batch batch = active_batch();
        std::vector<MeshVertex> &mesh = batch_mesh();
        std::vector<MeshRun> *runs = nullptr;
        size_t quads = 0;

        if (batch == Batch::UI) {
            runs = &UIRenderer::get().mesh_runs();
            quads = UIRenderer::get().quads().size();
        } else if (batch == Batch::PANEL) {
            runs = &PanelRenderer::get().mesh_runs();
            quads = PanelRenderer::get().quads().size();
        } else if (batch == Batch::OVERLAY) {
            runs = &OverlayRenderer::get().mesh_runs();
            quads = OverlayRenderer::get().quads().size();
        }

        if (runs) {
            if (runs->empty() || runs->back().quad_index != quads) {
                runs->push_back({ quads, mesh.size(), 0 });
            }

            runs->back().vertex_count += 3;
        }

        mesh.push_back({{ax, ay, 0.0f, 0.0f}, ca});
        mesh.push_back({{bx, by, 0.0f, 0.0f}, cb});
        mesh.push_back({{cx, cy, 0.0f, 0.0f}, cc});
    }

#ifdef MS_DEBUG_HITBOXES
    void GraphicsGL::draw_debug_line(Point<double> from, Point<double> to, const Color &color) {
        if (locked_ || color.invisible() || VWIDTH <= 0 || VHEIGHT <= 0) {
            return;
        }

        double x0 = from.x();
        double y0 = from.y();
        double x1 = to.x();
        double y1 = to.y();

        if (!std::isfinite(x0) || !std::isfinite(y0)
            || !std::isfinite(x1) || !std::isfinite(y1)) {
            return;
        }

        // Clip the centreline before narrowing any coordinates. Two pixels of margin cover both
        // the one-pixel half-width and the one-pixel square caps, including diagonal overhang.
        const double min_x = -2.0;
        const double min_y = -2.0;
        const double max_x = static_cast<double>(VWIDTH) + 2.0;
        const double max_y = static_cast<double>(VHEIGHT) + 2.0;
        auto clip_axis = [](double &a0, double &b0, double &a1, double &b1,
                            double lower, double upper) {
            if ((a0 < lower && a1 < lower) || (a0 > upper && a1 > upper)) {
                return false;
            }
            if (a0 >= lower && a0 <= upper && a1 >= lower && a1 <= upper) {
                return true;
            }

            double da = a1 - a0;
            double db = b1 - b0;
            if (!std::isfinite(da) || !std::isfinite(db)) {
                // Opposite finite endpoints can overflow their difference, but not this half-step.
                da = a1 * 0.5 - a0 * 0.5;
                db = b1 * 0.5 - b0 * 0.5;
            }
            const double slope = db / da;
            // Anchor near the viewport to keep slope roundoff from becoming a huge intercept.
            // The midpoint also preserves symmetric distant segments passing through the origin.
            double origin_a = a0 * 0.5 + a1 * 0.5;
            double origin_b = b0 * 0.5 + b1 * 0.5;
            if (std::abs(a0) < std::abs(origin_a)) {
                origin_a = a0;
                origin_b = b0;
            }
            if (std::abs(a1) < std::abs(origin_a)) {
                origin_a = a1;
                origin_b = b1;
            }
            const double intercept = std::fma(-origin_a, slope, origin_b);
            if (!std::isfinite(slope) || !std::isfinite(intercept)) {
                return false;
            }

            // Intersect at each boundary directly: a shared parametric t can round both ends of
            // an extremely long segment to the same point and lose its entire visible portion.
            if (a0 < lower || a0 > upper) {
                a0 = std::max(lower, std::min(upper, a0));
                b0 = std::fma(a0, slope, intercept);
            }
            if (a1 < lower || a1 > upper) {
                a1 = std::max(lower, std::min(upper, a1));
                b1 = std::fma(a1, slope, intercept);
            }
            return std::isfinite(b0) && std::isfinite(b1);
        };

        // Start with the dominant axis so the first slope stays bounded even for very distant
        // endpoints. The second clip operates on the already shortened segment.
        if (std::abs(x1 * 0.5 - x0 * 0.5) >= std::abs(y1 * 0.5 - y0 * 0.5)) {
            if (!clip_axis(x0, y0, x1, y1, min_x, max_x)
                || !clip_axis(y0, x0, y1, x1, min_y, max_y)) {
                return;
            }
        } else {
            if (!clip_axis(y0, x0, y1, x1, min_y, max_y)
                || !clip_axis(x0, y0, x1, y1, min_x, max_x)) {
                return;
            }
        }

        // Remove possible boundary-intersection roundoff before constructing the stroke.
        x0 = std::max(min_x, std::min(max_x, x0));
        y0 = std::max(min_y, std::min(max_y, y0));
        x1 = std::max(min_x, std::min(max_x, x1));
        y1 = std::max(min_y, std::min(max_y, y1));
        const double dx = x1 - x0;
        const double dy = y1 - y0;
        const double length = std::hypot(dx, dy);
        const double ux = length > 0.0 ? dx / length : 1.0;
        const double uy = length > 0.0 ? dy / length : 0.0;
        const double nx = -uy;
        const double ny = ux;

        // Extend one pixel at each end so adjacent hitbox edges overlap at their corners. With
        // coincident endpoints the fallback tangent above produces a visible 2x2 square instead.
        x0 -= ux;
        y0 -= uy;
        x1 += ux;
        y1 += uy;
        auto to_coord = [](double value) {
            const double lower = std::numeric_limits<GLshort>::lowest();
            const double upper = std::numeric_limits<GLshort>::max();
            return static_cast<GLshort>(std::max(lower, std::min(upper, std::round(value))));
        };

        std::vector<Quad> &batch = batch_quads();
        batch.emplace_back(0, 0, 0, 0, null_offset_, color, 0.0f);
        Quad &quad = batch.back();
        // Preserve Quad's perimeter order: submit emits (0,1,2) and (0,2,3).
        quad.vertices[0].localcoord_x = to_coord(x0 - nx);
        quad.vertices[0].localcoord_y = to_coord(y0 - ny);
        quad.vertices[1].localcoord_x = to_coord(x0 + nx);
        quad.vertices[1].localcoord_y = to_coord(y0 + ny);
        quad.vertices[2].localcoord_x = to_coord(x1 + nx);
        quad.vertices[2].localcoord_y = to_coord(y1 + ny);
        quad.vertices[3].localcoord_x = to_coord(x1 - nx);
        quad.vertices[3].localcoord_y = to_coord(y1 - ny);
    }
#endif

    void GraphicsGL::draw_circle(int16_t x,
                                 int16_t y,
                                 int16_t radius,
                                 float red,
                                 float green,
                                 float blue,
                                 float alpha) {
        if (locked_) {
            return;
        }

        batch_circles().emplace_back(x, y, radius,
                                     Color(red, green, blue, alpha));
    }

    void GraphicsGL::draw_screen_fill(float red,
                                      float green,
                                      float blue,
                                      float alpha) {
        draw_rectangle(0, 0, VWIDTH, VHEIGHT, red, green, blue, alpha);
    }

    void GraphicsGL::lock() {
        locked_ = true;
    }

    void GraphicsGL::unlock() {
        locked_ = false;
    }

    void GraphicsGL::sync_screen_size() {
        if (locked_) {
            return;
        }

        int16_t new_width = Constants::Constants::get().get_viewwidth();
        int16_t new_height = Constants::Constants::get().get_viewheight();

        if (new_width == VWIDTH && new_height == VHEIGHT) {
            return;
        }

        VWIDTH = new_width;
        VHEIGHT = new_height;
        SCREEN = Rectangle<int16_t>(0, VWIDTH, 0, VHEIGHT);

        glUseProgram(shader_program_);
        glUniform2f(uniform_screen_size_, VWIDTH, VHEIGHT);
    }

    void GraphicsGL::begin_scene() {
        // Rasterise the scene at the real size it fills on screen rather than at the logical view
        // size. Sprites map from logical coordinates through the screen-size uniform, while
        // lettering queued in the scene batch is already in these device pixels; rendering at the
        // target size lets both share one buffer at native density, and the downstream filter
        // then reads it one texel per pixel.
        const int16_t target_width = target_width_ > 0 ? target_width_ : VWIDTH;
        const int16_t target_height = target_height_ > 0 ? target_height_ : VHEIGHT;

        if (scene_width_ != target_width || scene_height_ != target_height) {
            if (scene_fbo_) {
                glDeleteFramebuffers(1, &scene_fbo_);
                glDeleteTextures(1, &scene_tex_);
            }

            glGenTextures(1, &scene_tex_);
            glBindTexture(GL_TEXTURE_2D, scene_tex_);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, target_width, target_height, 0, GL_RGBA,
                         GL_UNSIGNED_BYTE, nullptr);

            glGenFramebuffers(1, &scene_fbo_);
            glBindFramebuffer(GL_FRAMEBUFFER, scene_fbo_);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                   scene_tex_, 0);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);

            scene_width_ = target_width;
            scene_height_ = target_height;
        }

        glBindFramebuffer(GL_FRAMEBUFFER, scene_fbo_);
        // The scene program maps its own coordinates onto whatever viewport is set, so the off-screen
        // pass has to be told the scene's size rather than the view box it will eventually fill.
        glViewport(0, 0, scene_width_, scene_height_);
        glScissor(0, 0, scene_width_, scene_height_);

        set_scene_attribs();
    }

    void GraphicsGL::set_scene_attribs() {
        bind_atlas(scene_atlas_);

        // There is no vertex array object backing either program, so the attribute pointers are
        // global state that the filter pass left pointing at its own quad.
        glBindBuffer(GL_ARRAY_BUFFER, VBO_);
        glVertexAttribPointer(attribute_coord_,
                              4,
                              GL_SHORT,
                              GL_FALSE,
                              sizeof(Quad::Vertex),
                              nullptr);
        glVertexAttribPointer(attribute_color_,
                              4,
                              GL_FLOAT,
                              GL_FALSE,
                              sizeof(Quad::Vertex),
                              (const void *) offsetof(Quad::Vertex, color));
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    void GraphicsGL::end_scene(int32_t box_x, int32_t box_y, int32_t box_width,
                               int32_t box_height, int32_t surface_width,
                               int32_t surface_height, float opacity) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        glDisable(GL_SCISSOR_TEST);
        glViewport(0, 0, surface_width, surface_height);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        glViewport(box_x, box_y, box_width, box_height);
        glScissor(box_x, box_y, box_width, box_height);
        glEnable(GL_SCISSOR_TEST);

        // DLS sharpens the whole game picture - the scene, its world lettering and the interface,
        // panels included - at the resolution it is shown at. The picture is composited into the
        // filter target first and sharpened onto the surface; the on-screen controls are the one
        // pass left out, composited over the sharpened picture afterwards. The filter is always on.
        const bool dls = box_width > 0 && box_height > 0;
        if (dls) {
            ensure_filter_target(static_cast<int16_t>(box_width),
                                 static_cast<int16_t>(box_height));
            glDisable(GL_SCISSOR_TEST);
            glBindFramebuffer(GL_FRAMEBUFFER, filter_target_fbo_);
            glViewport(0, 0, box_width, box_height);
        }

        // The scene is already blended into itself; blending it again over the black bars would
        // only wash out whatever alpha the last sprite left behind.
        glDisable(GL_BLEND);
        draw_filter(scene_tex_);
        glEnable(GL_BLEND);

        // World lettering goes onto the picture, not into the scene texture itself: the scene has
        // to be magnified to fit the box and text that rides along comes out of it soft. Its
        // coordinates are the box's own pixels, so it is one texel per pixel and as sharp as the
        // interface's.
        if (!text_quads_.empty()) {
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            set_scene_attribs();
            flush_batch(text_quads_,
                        static_cast<int16_t>(box_width),
                        static_cast<int16_t>(box_height));
        }

        if (!UIRenderer::get().empty()) {
            // The interface goes through the same single stretch the scene just went through, never
            // into the scene texture first - being resampled twice is what made the buttons softer
            // than the picture behind them. Unlike the scene blit this one keeps blending, because
            // it lies over a picture that is already there, and it blends as premultiplied: its
            // target was cleared to nothing, so what it holds is already multiplied by its own
            // alpha. Blending it as if it weren't would multiply twice and leave a grey line along
            // every hard edge the interface draws.
            glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            draw_filter(UIRenderer::get().texture());
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }

        if (!PanelRenderer::get().empty()) {
            // Over the interface: a window that opts into this pass is the thing being looked at, so
            // it covers whatever the interface happens to draw where it stands. What has to stay
            // above an enlarged window - notices, tooltips, status text - belongs to the game's own
            // interface rather than to the screen the enlarged window is standing on.
            glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            draw_filter(PanelRenderer::get().texture());
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }

        if (dls) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(box_x, box_y, box_width, box_height);
            glScissor(box_x, box_y, box_width, box_height);
            glEnable(GL_SCISSOR_TEST);
            glDisable(GL_BLEND);
            draw_dls(filter_target_tex_);
            glEnable(GL_BLEND);
        }

        if (!OverlayRenderer::get().empty()) {
            // The on-screen controls stay outside the filter: the game picture underneath is
            // sharpened, the pad's buttons and its menu are not. Premultiplied like the interface.
            glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            draw_filter(OverlayRenderer::get().texture());
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }

        if (opacity != 1.0f) {
            const Color color = Color(0.0f, 0.0f, 0.0f, 1.0f - opacity);
            std::vector<Quad> fade;
            std::vector<Circle> fade_circles;

            // Applied last, so the transition darkens the interface along with the scene.
            fade.emplace_back(0,
                              static_cast<GLshort>(box_width),
                              0,
                              static_cast<GLshort>(box_height),
                              null_offset_,
                              color,
                              0.0f);
            fade_circles.emplace_back(1, 1, 1, color);

            set_scene_attribs();
            flush_batch(fade, fade_circles,
                        static_cast<int16_t>(box_width), static_cast<int16_t>(box_height));
        }

        // Bitmaps get packed into the atlas from Game::update(), which runs outside this frame, so
        // leaving a texture bound here would upload them into it instead.
        glBindTexture(GL_TEXTURE_2D, scene_atlas_.texture);
    }

    void GraphicsGL::draw_filter(GLuint source) {
        glUseProgram(filter_program_);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, source);
        glUniform1i(filter_uniform_scene_, 0);

        glBindBuffer(GL_ARRAY_BUFFER, filter_vbo_);
        glEnableVertexAttribArray(filter_attribute_coord_);
        glVertexAttribPointer(filter_attribute_coord_, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glDisableVertexAttribArray(filter_attribute_coord_);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    void GraphicsGL::draw_dls(GLuint source) {
        glUseProgram(dls_program_);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, source);
        glUniform1i(dls_uniform_scene_, 0);

        glBindBuffer(GL_ARRAY_BUFFER, filter_vbo_);
        glEnableVertexAttribArray(dls_attribute_coord_);
        glVertexAttribPointer(dls_attribute_coord_, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glDisableVertexAttribArray(dls_attribute_coord_);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    void GraphicsGL::ensure_filter_target(int16_t width, int16_t height) {
        if (width <= 0 || height <= 0) {
            return;
        }

        if (filter_target_width_ == width && filter_target_height_ == height
            && filter_target_fbo_) {
            return;
        }

        if (filter_target_fbo_) {
            glDeleteFramebuffers(1, &filter_target_fbo_);
            glDeleteTextures(1, &filter_target_tex_);
        }

        glGenTextures(1, &filter_target_tex_);
        glBindTexture(GL_TEXTURE_2D, filter_target_tex_);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, nullptr);

        glGenFramebuffers(1, &filter_target_fbo_);
        glBindFramebuffer(GL_FRAMEBUFFER, filter_target_fbo_);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                               filter_target_tex_, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        filter_target_width_ = width;
        filter_target_height_ = height;
    }

    GraphicsGL::Batch GraphicsGL::active_batch() {
        // The overlay (touch controls) wins over everything while it draws, so the pad keeps its
        // own unfiltered pass even though it is drawn from inside the interface's bracket. The
        // panel pass wins over the interface, and either over the scene.
        if (OverlayRenderer::get().active()) {
            return Batch::OVERLAY;
        }

        if (PanelRenderer::get().active()) {
            return Batch::PANEL;
        }

        return UIRenderer::get().active() ? Batch::UI : Batch::SCENE;
    }

    std::vector<GraphicsGL::Quad> &GraphicsGL::batch_quads() {
        switch (active_batch()) {
            case Batch::PANEL:
                return PanelRenderer::get().quads();
            case Batch::OVERLAY:
                return OverlayRenderer::get().quads();
            case Batch::UI:
                return UIRenderer::get().quads();
            case Batch::SCENE:
            default:
                return quads_;
        }
    }

    std::vector<GraphicsGL::Circle> &GraphicsGL::batch_circles() {
        switch (active_batch()) {
            case Batch::PANEL:
                return PanelRenderer::get().circles();
            case Batch::OVERLAY:
                return OverlayRenderer::get().circles();
            case Batch::UI:
                return UIRenderer::get().circles();
            case Batch::SCENE:
            default:
                return circles_;
        }
    }

    std::vector<GraphicsGL::MeshVertex> &GraphicsGL::batch_mesh() {
        switch (active_batch()) {
            case Batch::PANEL:
                return PanelRenderer::get().mesh();
            case Batch::OVERLAY:
                return OverlayRenderer::get().mesh();
            case Batch::UI:
                return UIRenderer::get().mesh();
            case Batch::SCENE:
            default:
                return mesh_;
        }
    }

    std::vector<GraphicsGL::Quad> &GraphicsGL::batch_text_quads() {
        // The magnified passes keep their lettering in the same ordered batch as their geometry,
        // so the two still cover each other the way they were drawn; the scene has to hold its
        // lettering aside because that one is not composited until the stretched picture is already on
        // the surface.
        switch (active_batch()) {
            case Batch::PANEL:
                return PanelRenderer::get().quads();
            case Batch::OVERLAY:
                return OverlayRenderer::get().quads();
            case Batch::UI:
                return UIRenderer::get().quads();
            case Batch::SCENE:
            default:
                return text_quads_;
        }
    }

    void GraphicsGL::flush_batch(const std::vector<Quad> &quads,
                                  int16_t screen_width,
                                  int16_t screen_height) {
        static const std::vector<Circle> no_circles;

        flush_batch(quads, no_circles, screen_width, screen_height);
    }

    void GraphicsGL::flush_batch(const std::vector<Quad> &quads,
                                  const std::vector<Circle> &circles,
                                  int16_t screen_width,
                                  int16_t screen_height) {
        submit(quads.data(), quads.size(), circles, screen_width, screen_height);
    }

    void GraphicsGL::flush_ui(const std::vector<Quad> &quads,
                              const std::vector<Circle> &circles,
                              const std::vector<MeshVertex> &mesh,
                              const std::vector<MeshRun> &mesh_runs,
                              int16_t layout_width,
                              int16_t layout_height,
                              int16_t target_width,
                              int16_t target_height) {
        // Circles are the backdrop of the controls that draw them, so they go down before every
        // picture and lettering of the interface.
        if (!circles.empty()) {
            submit(nullptr, 0, circles, layout_width, layout_height);
        }

        static const std::vector<Circle> no_circles;
        size_t first = 0;

        auto submit_quads = [&](size_t end) {
            end = std::min(end, quads.size());

            while (first < end) {
                const bool text = quads[first].text;
                size_t last = first + 1;

                while (last < end && quads[last].text == text) {
                    ++last;
                }

                submit(quads.data() + first,
                       last - first,
                       no_circles,
                       text ? target_width : layout_width,
                       text ? target_height : layout_height);

                first = last;
            }
        };

        // Vector shapes are submitted where they were queued among the pictures and lettering, so a
        // shape drawn after a window covers it and one drawn before stays under its pictures.
        for (const MeshRun &run : mesh_runs) {
            submit_quads(run.quad_index);

            if (run.first_vertex + run.vertex_count <= mesh.size()) {
                submit_mesh(mesh.data() + run.first_vertex,
                            run.vertex_count,
                            layout_width,
                            layout_height);
            }
        }

        submit_quads(quads.size());
    }

    void GraphicsGL::submit(const Quad *quads,
                            size_t count,
                            const std::vector<Circle> &circles,
                            int16_t screen_width,
                            int16_t screen_height) {
        if (count == 0 && circles.empty()) {
            return;
        }

        // A batch's coordinates are divided by this size to land in clip space, so drawing the
        // interface against a smaller screen is what magnifies every window, button and picture of
        // it together. Nothing else about the submission changes.
        glUseProgram(shader_program_);
        glUniform2f(uniform_screen_size_, screen_width, screen_height);

        std::vector<Quad::Vertex> triangles;
        std::vector<Circle::Vertex> circle_vertices;

        triangles.reserve(count * 6);
        for (size_t i = 0; i < count; ++i) {
            const Quad &quad = quads[i];

            triangles.push_back(quad.vertices[0]);
            triangles.push_back(quad.vertices[1]);
            triangles.push_back(quad.vertices[2]);

            triangles.push_back(quad.vertices[0]);
            triangles.push_back(quad.vertices[2]);
            triangles.push_back(quad.vertices[3]);
        }

        for (const Circle &circle: circles) {
            for (int i = 0; i < Circle::NUM_SEGMENTS; i++) {
                circle_vertices.push_back(circle.vertices[i]);
            }
        }

        glEnableVertexAttribArray(attribute_coord_);
        glEnableVertexAttribArray(attribute_color_);

        if (!triangles.empty()) {
            glBindBuffer(GL_ARRAY_BUFFER, VBO_);
            glBufferData(GL_ARRAY_BUFFER, triangles.size() * sizeof(Quad::Vertex),
                         triangles.data(), GL_STREAM_DRAW);
            glDrawArrays(GL_TRIANGLES, 0, triangles.size());
        }

        if (!circle_vertices.empty()) {
            glBindBuffer(GL_ARRAY_BUFFER, VBO_);
            glBufferData(GL_ARRAY_BUFFER, circle_vertices.size() * sizeof(Circle::Vertex),
                         circle_vertices.data(), GL_STREAM_DRAW);

            // One fan per circle. A single fan over every circle's vertices would join the last
            // vertex of each circle to the next and fan across the screen between them.
            for (size_t i = 0; i < circles.size(); ++i) {
                glDrawArrays(GL_TRIANGLE_FAN,
                             static_cast<GLint>(i * Circle::NUM_SEGMENTS),
                             Circle::NUM_SEGMENTS);
            }
        }

        glDisableVertexAttribArray(attribute_coord_);
        glDisableVertexAttribArray(attribute_color_);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    void GraphicsGL::submit_mesh(const MeshVertex *mesh,
                                 size_t count,
                                 int16_t screen_width,
                                 int16_t screen_height) {
        if (count == 0) {
            return;
        }

        glUseProgram(shader_program_);
        glUniform2f(uniform_screen_size_, screen_width, screen_height);

        glBindBuffer(GL_ARRAY_BUFFER, VBO_);
        glBufferData(GL_ARRAY_BUFFER, count * sizeof(MeshVertex), mesh,
                     GL_STREAM_DRAW);

        glEnableVertexAttribArray(attribute_coord_);
        glEnableVertexAttribArray(attribute_color_);
        glVertexAttribPointer(attribute_coord_, 4, GL_FLOAT, GL_FALSE, sizeof(MeshVertex),
                              reinterpret_cast<const void *>(offsetof(MeshVertex, coord)));
        glVertexAttribPointer(attribute_color_, 4, GL_FLOAT, GL_FALSE, sizeof(MeshVertex),
                              reinterpret_cast<const void *>(offsetof(MeshVertex, color)));
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(count));
        glDisableVertexAttribArray(attribute_coord_);
        glDisableVertexAttribArray(attribute_color_);

        // The other batches all use the Quad vertex layout, which shares this VBO.
        glVertexAttribPointer(attribute_coord_, 4, GL_SHORT, GL_FALSE, sizeof(Quad::Vertex),
                              nullptr);
        glVertexAttribPointer(attribute_color_, 4, GL_FLOAT, GL_FALSE, sizeof(Quad::Vertex),
                              reinterpret_cast<const void *>(offsetof(Quad::Vertex, color)));
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    void GraphicsGL::flush() {
        // The bars around the view are cleared separately from it, so they stay black.
        glDisable(GL_SCISSOR_TEST);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_SCISSOR_TEST);
        glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        bind_atlas(scene_atlas_);

        // The scene batch mixes logical-coordinate sprites with device-coordinate lettering in
        // draw order, so each run is submitted against its own screen-size uniform. Keeping the
        // runs in order is what lets a later sprite cover an earlier label.
        static const std::vector<Circle> no_circles;
        size_t first = 0;
        while (first < quads_.size()) {
            const bool text = quads_[first].text;
            size_t last = first + 1;
            while (last < quads_.size() && quads_[last].text == text) {
                ++last;
            }
            submit(quads_.data() + first,
                   last - first,
                   no_circles,
                   text ? scene_width_ : VWIDTH,
                   text ? scene_height_ : VHEIGHT);
            first = last;
        }
        if (!circles_.empty()) {
            submit(nullptr, 0, circles_, VWIDTH, VHEIGHT);
        }

        submit_mesh(mesh_.data(), mesh_.size(), VWIDTH, VHEIGHT);
        PanelRenderer::get().flush();
        UIRenderer::get().flush();
        OverlayRenderer::get().flush();
    }

    void GraphicsGL::clear_scene() {
        if (!locked_) {
            quads_.clear();
            circles_.clear();
            mesh_.clear();
            text_quads_.clear();
            PanelRenderer::get().clear();
            UIRenderer::get().clear();
            OverlayRenderer::get().clear();
        }
    }
}  // namespace ms