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

#include <array>
#include <memory>
#include <optional>
#include <vector>

#include "../../Gameplay/Movement.h"
#include "../../Gameplay/Physics/Physics.h"
#include "../../Graphics/Animation.h"
#include "../../Graphics/Text.h"
#include "../../IO/Components/ChatBalloon.h"
#include "../../Template/EnumMap.h"

namespace ms {
class PetLook {
public:
    enum Stance : uint8_t {
        MOVE,
        STAND,
        JUMP,
        ALERT,
        PRONE,
        FLY,
        HANG,
        WARP,
        LENGTH
    };

    static Stance stancebyvalue(uint8_t value) {
        uint8_t valueh = value / 2;

        return valueh >= LENGTH ? STAND : static_cast<Stance>(valueh);
    }

    PetLook(int32_t iid,
            std::string name,
            int32_t uniqueid,
            Point<int16_t> pos,
            uint8_t stance,
            int32_t fhid);

    PetLook();

    void draw(double viewx, double viewy, float alpha, float opacity = 1.0f) const;

    void collect_textures(std::vector<const Texture *> &textures) const;

    void update(const Physics &physics,
                Point<int16_t> charpos,
                const PhysicsObject &owner,
                Point<int16_t> follow_offset = {},
                int16_t formation_stop = 0);

    // Remote pets animate locally but are positioned only by server movement.
    void set_remote();
    void receive_movement(const std::vector<Movement> &movements);

    void set_position(int16_t xpos, int16_t ypos);
    void set_foothold(uint16_t fhid) { phobj_.fhid = fhid; }

    void set_stance(Stance stance);

    void set_stance(uint8_t stancebyte);

    int32_t get_itemid() const;

    Stance get_stance() const;

    int32_t get_uniqueid() const;
    Point<int16_t> get_position() const;
    int16_t get_sprite_height() const;

    // Starts the fade-out; the owner keeps drawing this copy until is_gone() turns true.
    // A hungry pet holds its cry animation at full opacity before fading out.
    void start_fading_out(bool hunger = false);
    bool is_gone() const { return gone_ && !warp_effect_active_; }
    // Advances only the animation and the fade-out clock, without chasing or moving.
    void update_ghost();
    // Plays the Transform puff at the pet's spot while the owner leaves the field.
    void play_disappear_effect(const Animation &effect);
    // Draws only the active warp/teleport/effect overlay (used when the body itself is hidden).
    void draw_warp_overlay(double viewx, double viewy, float alpha) const;
    // Draws the pet's speech balloon in the above-map balloon pass.
    void draw_chat_balloon(double viewx, double viewy, float alpha) const;

    // Called only for the local player's pets, never from shared look updates.
    std::optional<Movement> take_movement(bool force);
    void set_pickup_target(std::optional<Point<int16_t>> target);
    // Queues a warp to the owner on the next update, bypassing the follow-distance check.
    void request_teleport();
    void reset_movement();

    void set_excluded_items(std::vector<int32_t> items);
    const std::vector<int32_t> &get_excluded_items() const;

    void set_name(std::string name);
    const std::string &get_name() const { return name_; }

    // Drives the low-fullness cry pose whenever fullness drops below the hungry threshold.
    void set_fullness(uint8_t fullness);

    void show_chat(const std::string &text);
    void show_command(uint8_t command, bool success);
    void show_food(bool success);
    void play_levelup();

private:
    bool play_action(const std::string &actname);
    void cancel_action();
    void advance_fade();
    float fade_opacity() const;
    void play_effect(const Animation &effect, Point<int16_t> position);
    void play_warp_effect(Point<int16_t> position);
    void play_teleport_effect(Point<int16_t> position);

    // Remote pets replay the owner's samples as chained cubic Hermite segments on a short
    // playout buffer: position AND speed are interpolated, so a walk, a jump arc and the
    // stop all read as one continuous motion instead of steps at the packet cadence.
    struct RemoteSegment {
        double from_x = 0.0;
        double from_y = 0.0;
        double to_x = 0.0;
        double to_y = 0.0;
        double from_vx = 0.0;
        double from_vy = 0.0;
        double to_vx = 0.0;
        double to_vy = 0.0;
        uint16_t duration_ms = 0;
        uint8_t stancebyte = 0;
    };
    static constexpr uint8_t REMOTE_MAX_SEGMENTS = 6;

    void enqueue_remote_sample(int16_t x,
                               int16_t y,
                               int16_t vx,
                               int16_t vy,
                               uint16_t duration_ms,
                               uint8_t stancebyte);
    void snap_remote(Point<int16_t> position,
                     double vx,
                     double vy,
                     uint8_t stancebyte);
    void pop_remote_segment();
    void merge_oldest_remote_pending();

    std::optional<Movement> last_sent_move_;
    int32_t sync_elapsed_ = 0;
    std::optional<Point<int16_t>> pickup_target_;
    std::vector<int32_t> excluded_items_;
    uint16_t fade_ms_ = 0;
    bool fading_out_ = false;
    bool gone_ = false;
    bool hungry_ = false;
    Animation warp_effect_;
    Animation teleport_effect_;
    Point<int16_t> warp_pos_;
    bool warp_effect_active_ = false;
    bool has_warp_effect_ = false;
    bool has_teleport_effect_ = false;
    // Set after a walk into a wall/step and while a jump cooldown runs, so the pet climbs a
    // blocking ledge in a jump instead of pushing against it forever.
    bool blocked_ = false;
    bool teleport_requested_ = false;
    uint16_t jump_cooldown_ms_ = 0;
    bool was_hanging_ = false;
    uint16_t rope_jump_delay_ms_ = 0;
    double rope_jump_hspeed_ = 0.0;
    double rope_jump_vspeed_ = 0.0;

    // Remote pets are positioned by sparse absolute movement packets (~10 Hz). The samples are
    // queued and played back as Hermite segments on a short buffer so the pet glides.
    std::array<RemoteSegment, REMOTE_MAX_SEGMENTS> remote_segments_{};
    uint8_t remote_segment_count_ = 0;
    uint16_t remote_elapsed_ms_ = 0;
    uint16_t remote_start_delay_ms_ = 0;
    uint16_t remote_idle_ms_ = 0;
    bool remote_has_sample_ = false;
    // Chain anchor: the last sample's position and speed, where the next segment starts from.
    double remote_sample_x_ = 0.0;
    double remote_sample_y_ = 0.0;
    double remote_sample_vx_ = 0.0;
    double remote_sample_vy_ = 0.0;

    int32_t item_id_;
    std::string name_;
    int32_t unique_id_;
    Stance stance_ = Stance::STAND;
    bool flip_ = false;
    bool remote_ = false;

    EnumMap<Stance, Animation> animations_;
    Animation cry_;
    bool has_cry_ = false;
    bool low_fullness_ = false;
    PhysicsObject phobj_;
    Text name_label_;

    std::unique_ptr<ChatBalloon> chat_balloon_;
    Animation action_;
    uint32_t action_timer_ = 0;
    bool action_active_ = false;
    bool hold_position_ = false;
    Animation levelup_effect_;
    bool has_levelup_effect_ = false;
    bool levelup_active_ = false;
};
}  // namespace ms