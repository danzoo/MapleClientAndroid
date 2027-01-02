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
#include "UIWorldMap.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

#include <imgwz/wz.hpp>

#include "../../Constants.h"
#include "../../Graphics/Color.h"
#include "../../Graphics/GraphicsGL.h"
#include "../Gameplay/Stage.h"
#include "../IO/Components/MapleButton.h"
#include "../UI.h"
#include "../Window.h"
#include "GameInfo.h"

namespace ms {
namespace {
struct TitleRect {
    int16_t left;
    int16_t top;
    int16_t right;
    int16_t bottom;
    const char *map;
};

// Region titles painted into WorldMap.img BaseImg, in that image's own pixels.
constexpr TitleRect OVERVIEW_TITLES[] = {
    { 116, 28, 190, 54, "WorldMap000" },
    { 48, 130, 132, 160, "WorldMap010" },
    { 166, 112, 228, 138, "WorldMap090" },
    { 316, 148, 400, 177, "WorldMap020" },
    { 167, 183, 240, 212, "WorldMap040" },
    { 13, 252, 72, 280, "WorldMap100" },
    { 227, 298, 315, 331, "WorldMap030" },
    { 141, 346, 229, 376, "WorldMap050" },
    { 386, 282, 452, 310, "WorldMap020" },
    { 493, 283, 574, 313, "WorldMap060" },
    { 338, 369, 406, 397, "WorldMap070" },
    { 16, 403, 105, 435, "WorldMap080" },
};

// The overview's route network, hand-drawn as single cubic Béziers (C2 smooth, no corners) instead
// of the old per-spot path textures whose end discs piled up on every shared node. Endpoints are
// the spots' leading map ids; the two control points are WorldMap.img BaseImg pixels, fitted so
// each curve bows wide while keeping every other spot's marker clear of the line.
struct MapPoint {
    int16_t x;
    int16_t y;
};

struct OverviewEdge {
    int32_t from;
    int32_t to;
    MapPoint control1;
    MapPoint control2;
};

constexpr OverviewEdge OVERVIEW_EDGES[] = {
    { 0, 104000000, { 78, 0 }, { -34, 139 } },
    { 104000000, 140000000, { 14, 192 }, { 20, 227 } },
    { 101000000, 200000000, { 138, 65 }, { 243, 157 } },
    { 101000000, 130000000, { 98, 89 }, { 162, 76 } },
    { 130000000, 200000000, { 244, 58 }, { 283, 107 } },
    { 103000000, 540000000, { -34, -17 }, { 238, 41 } },
    { 103000000, 600000000, { -14, 105 }, { 39, 31 } },
    { 200000000, 220000000, { 261, 164 }, { 230, 203 } },
    { 200000000, 240000000, { 290, 239 }, { 281, 338 } },
    { 200000000, 250000000, { 409, 115 }, { 494, 187 } },
    { 200000000, 260000000, { 361, 229 }, { 354, 324 } },
    { 240000000, 270000100, { 152, 477 }, { 87, 413 } },
};

struct MapVec2 {
    float x;
    float y;
};

MapVec2 map_vec(float x, float y) {
    return { x, y };
}

MapVec2 bezier_at(const MapVec2 &p0,
                  const MapVec2 &p1,
                  const MapVec2 &p2,
                  const MapVec2 &p3,
                  float t) {
    const float inv = 1.0f - t;
    const float inv2 = inv * inv;
    const float t2 = t * t;

    return map_vec(inv2 * inv * p0.x + 3.0f * inv2 * t * p1.x + 3.0f * inv * t2 * p2.x
                           + t2 * t * p3.x,
                   inv2 * inv * p0.y + 3.0f * inv2 * t * p1.y + 3.0f * inv * t2 * p2.y
                           + t2 * t * p3.y);
}

constexpr float kClearAlpha = 0.0f;

struct ClipVertex {
    MapVec2 point;
    Color color;
};

MapVec2 lerp_point(const MapVec2 &a, const MapVec2 &b, float t) {
    return map_vec(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t);
}

Color lerp_color(const Color &a, const Color &b, float t) {
    return Color(a.r() + (b.r() - a.r()) * t,
                 a.g() + (b.g() - a.g()) * t,
                 a.b() + (b.b() - a.b()) * t,
                 a.a() + (b.a() - a.a()) * t);
}

// Clip a polygon against one axis-aligned edge: keep x >= limit (or <=) / y >= limit (or <=).
int clip_half_plane(const ClipVertex *in,
                    int count,
                    ClipVertex *out,
                    bool along_x,
                    float limit,
                    bool keep_greater) {
    int written = 0;

    for (int i = 0; i < count; i++) {
        const ClipVertex &cur = in[i];
        const ClipVertex &prev = in[(i + count - 1) % count];
        const float cur_value = along_x ? cur.point.x : cur.point.y;
        const float prev_value = along_x ? prev.point.x : prev.point.y;
        const bool cur_inside = keep_greater ? (cur_value >= limit) : (cur_value <= limit);
        const bool prev_inside = keep_greater ? (prev_value >= limit) : (prev_value <= limit);

        if (cur_inside != prev_inside) {
            const float t = (limit - prev_value) / (cur_value - prev_value);
            out[written].point = lerp_point(prev.point, cur.point, t);
            out[written].color = lerp_color(prev.color, cur.color, t);
            written++;
        }

        if (cur_inside) {
            out[written++] = cur;
        }
    }

    return written;
}

void draw_clipped_triangle(GraphicsGL &gl,
                           const MapVec2 &a,
                           const Color &ca,
                           const MapVec2 &b,
                           const Color &cb,
                           const MapVec2 &c,
                           const Color &cc,
                           float left,
                           float top,
                           float right,
                           float bottom) {
    if ((a.x < left && b.x < left && c.x < left)
        || (a.x > right && b.x > right && c.x > right)
        || (a.y < top && b.y < top && c.y < top)
        || (a.y > bottom && b.y > bottom && c.y > bottom)) {
        return;
    }

    const bool all_inside = a.x >= left && a.x <= right && a.y >= top && a.y <= bottom
            && b.x >= left && b.x <= right && b.y >= top && b.y <= bottom
            && c.x >= left && c.x <= right && c.y >= top && c.y <= bottom;

    if (all_inside) {
        gl.draw_mesh_triangle(a.x, a.y, ca, b.x, b.y, cb, c.x, c.y, cc);

        return;
    }

    ClipVertex buf[2][8];
    int count = 3;
    buf[0][0] = { a, ca };
    buf[0][1] = { b, cb };
    buf[0][2] = { c, cc };
    count = clip_half_plane(buf[0], count, buf[1], true, left, true);
    count = clip_half_plane(buf[1], count, buf[0], true, right, false);
    count = clip_half_plane(buf[0], count, buf[1], false, top, true);
    count = clip_half_plane(buf[1], count, buf[0], false, bottom, false);

    for (int i = 1; i + 1 < count; i++) {
        gl.draw_mesh_triangle(buf[0][0].point.x,
                              buf[0][0].point.y,
                              buf[0][0].color,
                              buf[0][i].point.x,
                              buf[0][i].point.y,
                              buf[0][i].color,
                              buf[0][i + 1].point.x,
                              buf[0][i + 1].point.y,
                              buf[0][i + 1].color);
    }
}

void draw_ribbon(const std::vector<MapVec2> &points,
                 float inner_half,
                 float outer_half,
                 const Color &color,
                 float clip_left,
                 float clip_top,
                 float clip_right,
                 float clip_bottom) {
    if (points.size() < 2 || inner_half <= 0.0f || outer_half <= inner_half) {
        return;
    }

    const Color clear(color.r(), color.g(), color.b(), kClearAlpha);
    struct Section {
        MapVec2 outer_left;
        MapVec2 inner_left;
        MapVec2 inner_right;
        MapVec2 outer_right;
    };

    auto cross_section = [&](size_t i) {
        const MapVec2 &point = points[i];
        const MapVec2 &prev = points[i == 0 ? i : i - 1];
        const MapVec2 &next = points[i + 1 == points.size() ? i : i + 1];
        float dx = next.x - prev.x;
        float dy = next.y - prev.y;
        float length = std::hypot(dx, dy);

        if (length < 1e-4f) {
            dx = 1.0f;
            dy = 0.0f;
            length = 1.0f;
        }

        const float nx = -dy / length;
        const float ny = dx / length;

        return Section{
            map_vec(point.x + nx * outer_half, point.y + ny * outer_half),
            map_vec(point.x + nx * inner_half, point.y + ny * inner_half),
            map_vec(point.x - nx * inner_half, point.y - ny * inner_half),
            map_vec(point.x - nx * outer_half, point.y - ny * outer_half)
        };
    };

    auto &gl = GraphicsGL::get();

    auto quad = [&](const MapVec2 &a,
                    const Color &ca,
                    const MapVec2 &b,
                    const Color &cb,
                    const MapVec2 &c,
                    const Color &cc,
                    const MapVec2 &d,
                    const Color &cd) {
        draw_clipped_triangle(gl, a, ca, b, cb, c, cc,
                              clip_left, clip_top, clip_right, clip_bottom);
        draw_clipped_triangle(gl, a, ca, c, cc, d, cd,
                              clip_left, clip_top, clip_right, clip_bottom);
    };

    Section prev = cross_section(0);

    for (size_t i = 1; i < points.size(); i++) {
        const Section cur = cross_section(i);

        quad(prev.outer_left, clear, prev.inner_left, color, cur.inner_left, color,
             cur.outer_left, clear);
        quad(prev.inner_left, color, prev.inner_right, color, cur.inner_right, color,
             cur.inner_left, color);
        quad(prev.inner_right, color, prev.outer_right, clear, cur.outer_right, clear,
             cur.inner_right, color);

        prev = cur;
    }
}

struct MapClip {
    float left;
    float top;
    float right;
    float bottom;
};

// The rectangle where the map image is actually visible: the window's map viewport clipped by the
// base image's own drawn bounds.
MapClip visible_map_clip(const Rectangle<int16_t> &view,
                         float ox,
                         float oy,
                         Point<int16_t> base_origin,
                         Point<int16_t> base_dimensions,
                         float zoom) {
    const float base_left = ox - static_cast<float>(base_origin.x()) * zoom;
    const float base_top = oy - static_cast<float>(base_origin.y()) * zoom;
    const float base_right = base_left + static_cast<float>(base_dimensions.x()) * zoom;
    const float base_bottom = base_top + static_cast<float>(base_dimensions.y()) * zoom;

    return MapClip{
        std::max(static_cast<float>(view.left()), base_left),
        std::max(static_cast<float>(view.top()), base_top),
        std::min(static_cast<float>(view.right()), base_right),
        std::min(static_cast<float>(view.bottom()), base_bottom)
    };
}

void draw_curve_ribbon(const std::vector<MapVec2> &curve, float zoom, const MapClip &clip) {
    if (curve.size() < 2 || clip.left >= clip.right || clip.top >= clip.bottom) {
        return;
    }

    struct RibbonLayer {
        float inner;
        float outer;
        Color color;
    };

    const RibbonLayer layers[] = {
        { 1.2f * zoom, 4.5f * zoom, Color(0.30f, 0.62f, 1.0f, 0.32f) },
        { 0.8f * zoom, 2.4f * zoom, Color(0.50f, 0.80f, 1.0f, 0.60f) },
        { 0.4f * zoom, 0.9f * zoom, Color(0.88f, 0.96f, 1.0f, 0.97f) }
    };

    for (const RibbonLayer &layer : layers) {
        draw_ribbon(curve,
                    layer.inner,
                    layer.outer,
                    layer.color,
                    clip.left,
                    clip.top,
                    clip.right,
                    clip.bottom);
    }
}
}  // namespace

UIWorldMap::UIWorldMap() :
    UIDragElement<PosMAP>(),
    search_(true),
    panning_(false),
    pan_dragged_(false),
    overview_(false),
    mapid_(-1),
    zoom_(1.0f),
    pan_(0.0f, 0.0f),
    base_dimensions_(0, 0),
    base_origin_(0, 0),
    pan_last_cursor_(0, 0) {
    img::node close = img::wz::ui["Basic.img"]["BtClose3"];
    img::node WorldMap = img::wz::ui["UIWindow2.img"]["WorldMap"];
    img::node WorldMapSearch = WorldMap["WorldMapSearch"];
    img::node Border = WorldMap["Border"]["0"];
    img::node backgrnd = WorldMapSearch["backgrnd"];
    img::node MapHelper = img::wz::map["MapHelper.img"]["worldMap"];

    cur_pos_ = MapHelper["curPos"];

    for (size_t i = 0; i < npc_pos_.size(); i++) {
        npc_pos_[i] = MapHelper["npcPos" + std::to_string(i)];
    }

    sprites_.emplace_back(Border);

    search_background_ = backgrnd;
    search_notice_ = WorldMapSearch["notice"];

    bg_dimensions_ = Texture(Border).get_dimensions();
    bg_search_dimensions_ = search_background_.get_dimensions();

    int16_t bg_dimension_x = bg_dimensions_.x();
    background_dimensions_ = Point<int16_t>(bg_dimension_x, 0);

    int16_t base_x = bg_dimension_x / 2;
    int16_t base_y = bg_dimensions_.y() / 2;
    base_position_ = Point<int16_t>(base_x, base_y + 15);

    Point<int16_t> close_dimensions = Point<int16_t>(bg_dimension_x - 22, 4);

    buttons_[Buttons::BT_BACK] =
        std::make_unique<MapleButton>(WorldMap["BtBefore"]);
    buttons_[Buttons::BT_BACK]->set_position(
        Point<int16_t>(14, 26) + buttons_[Buttons::BT_BACK]->origin());
    buttons_[Buttons::BT_CLOSE] =
        std::make_unique<MapleButton>(close, close_dimensions);
    buttons_[Buttons::BT_SEARCH] =
        std::make_unique<MapleButton>(WorldMap["BtSearch"]);
    buttons_[Buttons::BT_SEARCH_CLOSE] = std::make_unique<MapleButton>(
        close,
        close_dimensions + Point<int16_t>(bg_search_dimensions_.x(), 0));
    buttons_[Buttons::BT_ALL_SEARCH] =
        std::make_unique<MapleButton>(WorldMapSearch["BtAllsearch"],
                                      background_dimensions_);

    Point<int16_t> search_text_pos = Point<int16_t>(bg_dimension_x + 14, 25);
    Point<int16_t> search_box_dim = Point<int16_t>(83, 15);
    Rectangle<int16_t> search_text_dim =
        Rectangle<int16_t>(search_text_pos, search_text_pos + search_box_dim);

    search_text_ = Textfield(Text::Font::A11M,
                             Text::Alignment::LEFT,
                             Color::Name::BLACK,
                             search_text_dim,
                             8);

    set_search(true);
}

void UIWorldMap::draw(float alpha) const {
    UIElement::draw_sprites(alpha);

    if (search_) {
        search_background_.draw(position_ + background_dimensions_);
        search_notice_.draw(position_ + background_dimensions_);
        search_text_.draw(position_ + Point<int16_t>(1, -5));
    }

    const Point<int16_t> anchor = position_
            + Point<int16_t>(
                    static_cast<int16_t>(std::lround(base_position_.x() + pan_.x())),
                    static_cast<int16_t>(std::lround(base_position_.y() + pan_.y())));
    const DrawArgument map_args(anchor, anchor, zoom_, zoom_, 1.0f);

    GraphicsGL::get().set_clip_rect(map_view_abs());

    base_img_.draw(map_args);

    // The route network is vector-drawn over the overview so the lines meet cleanly at each
    // spot instead of stacking the old per-spot path textures' end discs.
    if (overview_) {
        draw_connections();
    }

    for (const auto &spot : map_spots_) {
        const Point<int16_t> spot_pos = map_to_window(spot.first);
        spot.second.marker.draw(DrawArgument(spot_pos, spot_pos, zoom_, zoom_, 1.0f));
    }

    bool found = false;

    if (!found) {
        for (const auto &[spot_pos, spot] : map_spots_) {
            for (auto map_id : spot.map_ids) {
                if (map_id == mapid_) {
                    found = true;
                    const Point<int16_t> marker_pos = map_to_window(spot_pos);
                    const DrawArgument marker_args(
                        marker_pos,
                        marker_pos,
                        zoom_,
                        zoom_,
                        1.0f);
                    npc_pos_[spot.type].draw(marker_args, alpha);
                    cur_pos_.draw(marker_args, alpha);
                    break;
                }
            }

            if (found) {
                break;
            }
        }
    }

    GraphicsGL::get().clear_clip_rect();

    UIElement::draw_buttons(alpha);
}

void UIWorldMap::draw_connections() const {
    const float ox = static_cast<float>(position_.x())
            + static_cast<float>(base_position_.x()) + pan_.x();
    const float oy = static_cast<float>(position_.y())
            + static_cast<float>(base_position_.y()) + pan_.y();
    const float zoom = zoom_;
    const MapClip clip = visible_map_clip(
            map_view_abs(), ox, oy, base_origin_, base_dimensions_, zoom);

    if (clip.left >= clip.right || clip.top >= clip.bottom) {
        return;
    }

    for (const OverviewEdge &edge : OVERVIEW_EDGES) {
        const Point<int16_t> *from = nullptr;
        const Point<int16_t> *to = nullptr;

        for (const auto &entry : map_spots_) {
            const std::vector<int32_t> &ids = entry.second.map_ids;

            if (std::find(ids.begin(), ids.end(), edge.from) != ids.end()) {
                from = &entry.first;
            }

            if (std::find(ids.begin(), ids.end(), edge.to) != ids.end()) {
                to = &entry.first;
            }
        }

        if (!from || !to) {
            continue;
        }

        const MapVec2 a = map_vec(ox + static_cast<float>(from->x()) * zoom,
                                  oy + static_cast<float>(from->y()) * zoom);
        const MapVec2 b = map_vec(ox + static_cast<float>(to->x()) * zoom,
                                  oy + static_cast<float>(to->y()) * zoom);
        const auto to_layout = [&](const MapPoint &point) {
            return map_vec(
                    ox + static_cast<float>(point.x - base_origin_.x()) * zoom,
                    oy + static_cast<float>(point.y - base_origin_.y()) * zoom);
        };
        const MapVec2 c1 = to_layout(edge.control1);
        const MapVec2 c2 = to_layout(edge.control2);
        const float arc_length =
                std::hypot(c1.x - a.x, c1.y - a.y)
                + std::hypot(c2.x - c1.x, c2.y - c1.y)
                + std::hypot(b.x - c2.x, b.y - c2.y);
        const int steps =
                std::clamp(static_cast<int>(std::ceil(arc_length / (4.0f * zoom))), 12, 72);
        std::vector<MapVec2> sampled;
        sampled.reserve(static_cast<size_t>(steps) + 1);

        for (int s = 0; s <= steps; s++) {
            sampled.push_back(bezier_at(a, c1, c2, b, static_cast<float>(s) / steps));
        }

        draw_curve_ribbon(sampled, zoom, clip);
    }
}


void UIWorldMap::update() {
    int32_t mid = Stage::get().get_mapid();

    if (mid != mapid_) {
        mapid_ = mid;
        auto prefix = mapid_ / 10000000;
        auto parent_map = "WorldMap0" + std::to_string(prefix);
        user_map_ = parent_map;

        update_world(parent_map);
    }

    if (search_) {
        search_text_.update(position_);
    }

    for (auto &npc_po : npc_pos_) {
        // An eighth of real time, the one millisecond of art these markers were walked through every
        // eight millisecond tick; a whole millisecond is as close as the api gets at this timestep.
        npc_po.update(Constants::CRAWLING_ANIMATION_MS);
    }

    cur_pos_.update();

    UIElement::update();
}

void UIWorldMap::toggle_active() {
    UIElement::toggle_active();

    if (!active_) {
        set_search(true);
        update_world(user_map_);
    } else {
        reset_view();
    }
}

void UIWorldMap::send_key(int32_t keycode, bool pressed, bool escape) {
    if (pressed && escape) {
        if (search_) {
            set_search(false);
        } else {
            go_back();
        }
    }
}

void UIWorldMap::go_back() {
    if (parent_map_.empty()) {
        toggle_active();

        update_world(user_map_);
    } else {
        Sound(Sound::Name::SELECT_MAP).play();

        update_world(parent_map_);
    }
}

UIElement::Type UIWorldMap::get_type() const {
    return TYPE;
}

Button::State UIWorldMap::button_pressed(uint16_t buttonid) {
    switch (buttonid) {
        case Buttons::BT_BACK: go_back(); break;
        case Buttons::BT_CLOSE: toggle_active(); break;
        case Buttons::BT_SEARCH: set_search(!search_); break;
        case Buttons::BT_SEARCH_CLOSE: set_search(false); break;
        default: break;
    }

    if (buttonid >= Buttons::BT_LINK0) {
        update_world(link_maps_[buttonid]);

        return Button::State::IDENTITY;
    }

    return Button::State::NORMAL;
}

Cursor::State UIWorldMap::send_cursor(bool clicked, Point<int16_t> cursorpos) {
    if (panning_) {
        if (!clicked) {
            panning_ = false;

            // A finger that never travelled far enough to pan is a tap on whatever it touched,
            // unless the system took the touch away before it lifted.
            if (!pan_dragged_ && !Window::get().is_touch_down()
                && !Window::get().is_touch_cancelled()) {
                return tap_at(cursorpos);
            }

            pan_dragged_ = false;

            return Cursor::State::IDLE;
        }

        const Point<int16_t> delta = cursorpos - pan_last_cursor_;

        if (delta.x() != 0 || delta.y() != 0) {
            if (!pan_dragged_) {
                // Still could be a tap, so the map holds still under the finger until it has
                // travelled far enough to mean a drag.
                if (std::max(std::abs(delta.x()), std::abs(delta.y()))
                    <= PAN_SLOP_) {
                    return Cursor::State::CLICKING;
                }

                pan_dragged_ = true;
                UI::get().clear_tooltip(Tooltip::Parent::WORLD_MAP);
            }

            pan_ += Point<float>(static_cast<float>(delta.x()),
                                 static_cast<float>(delta.y()));
            pan_last_cursor_ = cursorpos;

            apply_transform();
        }

        return Cursor::State::CLICKING;
    }

    if (dragged_) {
        return UIDragElement::send_cursor(clicked, cursorpos);
    }

    if (Cursor::State new_state =
            search_text_.send_cursor(cursorpos, clicked)) {
        return new_state;
    }

    if (!clicked) {
        return UIDragElement::send_cursor(false, cursorpos);
    }

    UI::get().clear_tooltip(Tooltip::Parent::WORLD_MAP);

    uint16_t buttonid = 0;
    const bool on_button = button_at(cursorpos, buttonid);

    if (on_button && buttonid < Buttons::BT_LINK0) {
        return UIDragElement::send_cursor(clicked, cursorpos);
    }

    // The map and everything clickable drawn on it - the spots, the region titles, the world
    // links - all start a pan on the way down; a tap is answered on the way up (see tap_at).
    if ((on_button && buttonid >= Buttons::BT_LINK0)
        || map_view_abs().contains(cursorpos) || spot_at(cursorpos) != nullptr
        || title_map_at(cursorpos) != nullptr) {
        panning_ = true;
        pan_dragged_ = false;
        pan_last_cursor_ = cursorpos;

        return Cursor::State::CLICKING;
    }

    return UIDragElement::send_cursor(clicked, cursorpos);
}

Cursor::State UIWorldMap::tap_at(Point<int16_t> cursorpos) {
    uint16_t buttonid = 0;

    if (button_at(cursorpos, buttonid) && buttonid >= Buttons::BT_LINK0) {
        return UIElement::send_cursor(true, cursorpos);
    }

    if (const MapSpot *spot = spot_at(cursorpos)) {
        if (overview_ && !spot->link_map.empty()) {
            const std::string link_map = spot->link_map;

            Sound(Sound::Name::BUTTON_CLICK).play();

            update_world(link_map);

            return Cursor::State::IDLE;
        }

        UI::get().show_map(Tooltip::Parent::WORLD_MAP,
                           spot->title,
                           spot->description,
                           spot->map_ids[0],
                           spot->bolded,
                           cursorpos);

        return Cursor::State::IDLE;
    }

    if (const char *title_map = title_map_at(cursorpos)) {
        Sound(Sound::Name::BUTTON_CLICK).play();

        update_world(title_map);

        return Cursor::State::IDLE;
    }

    return Cursor::State::IDLE;
}

void UIWorldMap::send_pinch(Point<int16_t> focus,
                            float scale,
                            Point<int16_t> delta) {
    if (!Rectangle<int16_t>(position_, position_ + bg_dimensions_)
             .contains(focus)) {
        return;
    }

    const float new_zoom = std::clamp(zoom_ * scale, MIN_ZOOM_, MAX_ZOOM_);
    const Point<float> anchor(
        static_cast<float>(position_.x() + base_position_.x()),
        static_cast<float>(position_.y() + base_position_.y()));
    const Point<float> focus_f(static_cast<float>(focus.x()),
                               static_cast<float>(focus.y()));
    const Point<float> local = (focus_f - anchor - pan_) / zoom_;
    const Point<float> moved = focus_f
                               + Point<float>(static_cast<float>(delta.x()),
                                              static_cast<float>(delta.y()));

    zoom_ = new_zoom;
    pan_ = moved - anchor - local * new_zoom;

    apply_transform();
}

void UIWorldMap::reset_view() {
    zoom_ = 1.0f;
    pan_ = Point<float>(0.0f, 0.0f);
    panning_ = false;
    pan_dragged_ = false;

    apply_transform();
}

void UIWorldMap::clamp_view() {
    const float half_base_w = static_cast<float>(base_dimensions_.x()) * 0.5f;
    const float half_base_h = static_cast<float>(base_dimensions_.y()) * 0.5f;
    const float half_w = half_base_w * zoom_;
    const float half_h = half_base_h * zoom_;
    const Rectangle<int16_t> view(
        static_cast<int16_t>(base_position_.x() - half_base_w),
        static_cast<int16_t>(base_position_.x() + half_base_w),
        static_cast<int16_t>(base_position_.y() - half_base_h),
        static_cast<int16_t>(base_position_.y() + half_base_h));
    float cx = static_cast<float>(base_position_.x()) + pan_.x();
    float cy = static_cast<float>(base_position_.y()) + pan_.y();

    if (half_w * 2.0f <= static_cast<float>(view.width())) {
        cx = std::clamp(cx,
                        static_cast<float>(view.left()) + half_w,
                        static_cast<float>(view.right()) - half_w);
    } else {
        cx = std::clamp(cx,
                        static_cast<float>(view.right()) - half_w,
                        static_cast<float>(view.left()) + half_w);
    }

    if (half_h * 2.0f <= static_cast<float>(view.height())) {
        cy = std::clamp(cy,
                        static_cast<float>(view.top()) + half_h,
                        static_cast<float>(view.bottom()) - half_h);
    } else {
        cy = std::clamp(cy,
                        static_cast<float>(view.bottom()) - half_h,
                        static_cast<float>(view.top()) + half_h);
    }

    pan_.set_x(cx - static_cast<float>(base_position_.x()));
    pan_.set_y(cy - static_cast<float>(base_position_.y()));
}

void UIWorldMap::apply_transform() {
    if (base_dimensions_.x() > 0 && base_dimensions_.y() > 0) {
        clamp_view();
    }

    for (const auto &[btnid, image] : link_images_) {
        auto it = buttons_.find(btnid);

        if (it == buttons_.end() || !it->second) {
            continue;
        }

        const Point<int16_t> origin = image.get_origin();
        const Point<int16_t> dims = image.get_dimensions();
        auto *button = static_cast<AreaButton *>(it->second.get());

        button->set_position(Point<int16_t>(
            static_cast<int16_t>(std::lround(base_position_.x() + pan_.x()
                                             - origin.x() * zoom_)),
            static_cast<int16_t>(std::lround(base_position_.y() + pan_.y()
                                             - origin.y() * zoom_))));
        button->set_dimensions(Point<int16_t>(
            static_cast<int16_t>(std::lround(dims.x() * zoom_)),
            static_cast<int16_t>(std::lround(dims.y() * zoom_))));
    }
}

Rectangle<int16_t> UIWorldMap::map_view_local() const {
    return Rectangle<int16_t>(9,
                              bg_dimensions_.x() - 9,
                              21,
                              bg_dimensions_.y() - 9);
}

Rectangle<int16_t> UIWorldMap::map_view_abs() const {
    const Rectangle<int16_t> view = map_view_local();

    return Rectangle<int16_t>(position_ + view.get_left_top(),
                              position_ + view.get_right_bottom());
}

Point<int16_t> UIWorldMap::map_to_window(Point<int16_t> map_pos) const {
    return Point<int16_t>(
        static_cast<int16_t>(std::lround(position_.x() + base_position_.x() + pan_.x()
                                         + map_pos.x() * zoom_)),
        static_cast<int16_t>(std::lround(position_.y() + base_position_.y() + pan_.y()
                                         + map_pos.y() * zoom_)));
}

bool UIWorldMap::is_in_drag_range(Point<int16_t> cursorpos) const {
    if (!is_in_range(cursorpos)) {
        return false;
    }

    uint16_t buttonid = 0;

    if (button_at(cursorpos, buttonid) && buttonid < Buttons::BT_LINK0) {
        return false;
    }

    if (search_ && search_text_.get_bounds().contains(cursorpos)) {
        return false;
    }

    return true;
}

const UIWorldMap::MapSpot *UIWorldMap::spot_at(
    Point<int16_t> cursorpos) const {
    const Point<float> local = to_map_local(cursorpos);

    for (const auto &[path_pos, path_spot] : map_spots_) {
        const float left = static_cast<float>(path_pos.x() - 10);
        const float top = static_cast<float>(path_pos.y() - 10);
        const Point<int16_t> dims = path_spot.marker.get_dimensions();
        const float right = left + static_cast<float>(dims.x());
        const float bottom = top + static_cast<float>(dims.y());

        if (local.x() >= left && local.x() <= right && local.y() >= top
            && local.y() <= bottom) {
            return &path_spot;
        }
    }

    return nullptr;
}

Point<float> UIWorldMap::to_map_local(Point<int16_t> cursorpos) const {
    const Point<float> anchor(
        static_cast<float>(position_.x() + base_position_.x() + pan_.x()),
        static_cast<float>(position_.y() + base_position_.y() + pan_.y()));

    return (Point<float>(static_cast<float>(cursorpos.x()),
                         static_cast<float>(cursorpos.y()))
            - anchor)
           / zoom_;
}

const char *UIWorldMap::title_map_at(Point<int16_t> cursorpos) const {
    if (!overview_) {
        return nullptr;
    }

    const Point<float> local = to_map_local(cursorpos);
    const float base_x = local.x() + static_cast<float>(base_origin_.x());
    const float base_y = local.y() + static_cast<float>(base_origin_.y());

    for (const TitleRect &title : OVERVIEW_TITLES) {
        if (base_x >= static_cast<float>(title.left)
            && base_x <= static_cast<float>(title.right)
            && base_y >= static_cast<float>(title.top)
            && base_y <= static_cast<float>(title.bottom)) {
            return title.map;
        }
    }

    return nullptr;
}

void UIWorldMap::set_search(bool enable) {
    search_ = enable;

    buttons_[Buttons::BT_SEARCH_CLOSE]->set_active(enable);
    buttons_[Buttons::BT_ALL_SEARCH]->set_active(enable);

    if (enable) {
        search_text_.set_state(Textfield::State::NORMAL);
        dimension_ =
            bg_dimensions_ + Point<int16_t>(bg_search_dimensions_.x(), 0);
    } else {
        search_text_.set_state(Textfield::State::DISABLED);
        dimension_ = bg_dimensions_;
    }
}

void UIWorldMap::update_world(const std::string &map) {
    UI::get().clear_tooltip(Tooltip::Parent::WORLD_MAP);
    zoom_ = 1.0f;
    pan_ = Point<float>(0.0f, 0.0f);
    panning_ = false;
    pan_dragged_ = false;

    img::node WorldMap = img::wz::map["WorldMap"][map + ".img"];

    if (!WorldMap) {
        WorldMap = img::wz::map["WorldMap"]["WorldMap.img"];
    }

    base_img_ = WorldMap["BaseImg"][0];
    base_dimensions_ = base_img_.get_dimensions();
    base_origin_ = base_img_.get_origin();
    parent_map_ = std::string(WorldMap["info"]["parentMap"]);
    overview_ = parent_map_.empty();

    link_images_.clear();
    link_maps_.clear();
    region_links_.clear();

    for (auto &[btnid, button] : buttons_) {
        if (button.get()) {
            if (btnid >= Buttons::BT_LINK0) {
                button->set_active(false);
            }
        }
    }

    size_t i = Buttons::BT_LINK0;

    for (const img::node &link : WorldMap["MapLink"]) {
        img::node l = link["link"];
        Texture link_image = l["linkImg"];
        const std::string link_map = std::string(l["linkMap"]);

        region_links_.push_back(
            { link_map, link_image.get_origin(), link_image.get_dimensions() });

        if (overview_) {
            continue;
        }

        link_images_[i] = link_image;
        link_maps_[i] = link_map;

        buttons_[i] = std::make_unique<AreaButton>(
            base_position_ - link_image.get_origin(),
            link_image.get_dimensions());
        buttons_[i]->set_active(true);

        i++;
    }

    img::node mapImage = img::wz::map["MapHelper.img"]["worldMap"]["mapImage"];

    map_spots_.clear();

    for (const img::node &list : WorldMap["MapList"]) {
        img::node desc = list["desc"];
        img::node mapNo = list["mapNo"];
        img::node path = list["path"];
        img::node spot = list["spot"];
        img::node title = list["title"];
        img::node type = list["type"];
        img::node marker = mapImage[type];

        std::vector<int32_t> map_ids;

        for (const img::node &map_no : mapNo) {
            map_ids.push_back(map_no);
        }

        if (!desc && !title) {
            NxHelper::Map::MapInfo map_info =
                NxHelper::Map::get_map_info_by_id(mapNo[0]);

            map_spots_.emplace_back(
                std::make_pair<Point<int16_t>, MapSpot>(spot,
                                                        { map_info.description,
                                                          path,
                                                          map_info.full_name,
                                                          type,
                                                          marker,
                                                          true,
                                                          map_ids }));
        } else {
            map_spots_.emplace_back(std::make_pair<Point<int16_t>, MapSpot>(
                spot,
                { desc, path, title, type, marker, false, map_ids }));
        }
    }

    if (overview_) {
        for (auto &[spot_pos, spot] : map_spots_) {
            const RegionLink *best = nullptr;

            for (const RegionLink &link : region_links_) {
                const int16_t left = static_cast<int16_t>(-link.origin.x());
                const int16_t top = static_cast<int16_t>(-link.origin.y());
                const int16_t right = static_cast<int16_t>(left + link.dims.x());
                const int16_t bottom = static_cast<int16_t>(top + link.dims.y());

                if (spot_pos.x() >= left && spot_pos.x() <= right
                    && spot_pos.y() >= top && spot_pos.y() <= bottom) {
                    if (!best
                        || static_cast<int32_t>(link.dims.x()) * link.dims.y()
                               < static_cast<int32_t>(best->dims.x()) * best->dims.y()) {
                        best = &link;
                    }
                }
            }

            if (best) {
                spot.link_map = best->map;
            }
        }
    }

    apply_transform();
}
}  // namespace ms