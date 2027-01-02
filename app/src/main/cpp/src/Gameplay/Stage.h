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

#include <chrono>
#include <vector>

#include "../Character/Player.h"
#include "../IO/KeyType.h"
#include "Combat/Combat.h"
#include "Combat/Mob/MobCombat.h"
#include "MapleMap/MapBackgrounds.h"
#include "MapleMap/MapChars.h"
#include "MapleMap/MapClock.h"
#include "MapleMap/MapDrops.h"
#include "MapleMap/MapEffect.h"
#include "MapleMap/MapInfo.h"
#include "MapleMap/MapMists.h"
#include "MapleMap/MapMobs.h"
#include "MapleMap/MapNpcs.h"
#include "MapleMap/MapPortals.h"
#include "MapleMap/MapReactors.h"
#include "MapleMap/MapShip.h"
#include "MapleMap/MapSummons.h"
#include "MapleMap/MapWildPets.h"
#include "MapleMap/MapTilesObjs.h"
#include "Physics/Physics.h"

namespace ms {
class Stage : public Singleton<Stage> {
public:
    Stage();

    void init();

    // Loads the map to display
    void load(int32_t mapid, int8_t portalid, std::optional<Point<int16_t>> spawnpos = std::nullopt);

    // Prepare this player's appearance and learned skills while the screen is black.
    void start_preload();
    bool preload();

    // Character inventory arrives split across follow-up CHAR_INFO_PART packets; the
    // preload step keeps the screen hidden until the last one has been applied.
    void wait_character_info(int16_t parts);
    void advance_character_info(int16_t remaining);

    // Remove all map objects and graphics.
    void clear();

    // Remove all channel dependent map objects
    void clear_channel_objects();

    // Construct the player from a character entry.
    void load_player(const CharEntry &entry, uint8_t wid, uint8_t channel_id);

    // Call 'draw()' of all objects on stage
    void draw(float alpha) const;

    // Calls 'update()' of all objects on stage.
    void update();

    // Show a character effect
    void show_character_effect(int32_t cid, CharEffect::Id effect);

    // Send key input to the stage
    void send_key(KeyType::Id keytype, int32_t keycode, bool pressed);

    // 死亡后开始 3 秒倒计时，时间到再弹出“你挂了！！！”确认框（见 prompt_death_return）。
    void start_death_prompt_delay();

    // 弹出只有一个 OK 按钮的“你挂了！！！”窗口：点 OK 才请求回城；关掉窗口则保持墓碑状态，
    // 之后再按键或点地图可以再次弹出来。倒计时还没走完时不会弹。
    void prompt_death_return();

    // Send mouse input to the stage.
    Cursor::State send_cursor(bool pressed, Point<int16_t> position);

    void doubleclick(Point<int16_t> pos);

    // Check if the specified id is the player's id
    bool is_player(int32_t cid) const;

    // Returns a reference to the NPCs on the current map.
    MapNpcs &get_npcs();

    // Returns a reference to the other characters on the current map.
    MapChars &get_chars();

    // Returns a reference to the mobs on the current map.
    MapMobs &get_mobs();

    // Returns a reference to the reactors on the current map.
    MapReactors &get_reactors();

    // Returns a reference to the summons on the current map.
    MapSummons &get_summons();

    // Returns a reference to the wild quest pets on the current map.
    MapWildPets &get_wild_pets();

    // Returns a reference to the ground mists on the current map.
    MapMists &get_mists();

    // Returns a reference to the drops on the current map.
    MapDrops &get_drops();

    // Returns a reference to the terrain the current map is walked on.
    const Physics &get_physics() const;

    // Returns a reference to the Player.
    Player &get_player();

    // Return a reference to the attack and buff component.
    Combat &get_combat();

    // Return a reference to the mob attack and buff component.
    MobCombat &get_mob_combat();

    // Begin a screen shake after an optional delay.
    void shake_camera(int16_t intensity, int32_t duration_ms, int32_t delay_ms = 0);

    // Returns the current map ID.
    int32_t get_mapid();

    // Return a pointer to a character, possibly the player.
    std::optional<std::reference_wrapper<Char>> get_character(int32_t cid);

    // Set a map effect
    void add_effect(std::string path);

    // CONTI_STATE: the docked ferry arrives (true) or sails away (false).
    void set_ship_docked(bool docked);

    // CONTI_MOVE type 10: show or hide the pirate ship on a ride map.
    void set_crog_ship_visible(bool visible);

    // CLOCK type 1: show the map clock at the given server time of day.
    void set_map_clock(uint8_t hour, uint8_t minute, uint8_t second);

    // CLOCK type 2: show a countdown timer in the map clock area.
    void set_map_clock_countdown(int32_t seconds);

    // STOP_CLOCK: hide the map clock.
    void clear_map_clock();

    // Get the total up time of the client
    int64_t get_uptime();
    // Get the level at the start of the client
    uint16_t get_uplevel();
    // Get the EXP at the start of the client
    int64_t get_upexp();

    // Notify the server that the player has moved maps
    void transfer_player();

    void change_channel(uint8_t ch);

    // Pick the earliest drop touching the player's origin-upward, sprite-height segment.
    void pick_up();

    // An opted-in rejection includes both the map and drop, never the last requested OID.
    void note_pickup_failure(int32_t mapid, int32_t oid, int32_t retry_after_ms,
                             bool inventory_full = false);

private:
    void load_map(int32_t mapid);

    void respawn(int8_t portalid, std::optional<Point<int16_t>> spawnpos = std::nullopt);

    void check_portals();

    void check_seats();

    void check_ladders(bool up);

    // Dash is a direction-key command: a fresh press of the same left/right key
    // within the double-tap window casts the skill.
    void check_dash(int32_t action);

    void update_pet_pickup();

    void update_auto_pickup();

    enum State { INACTIVE, TRANSITION, ACTIVE, PRELOADING };

    Camera camera_;
    Physics physics_;
    Player player_;

    std::optional<std::reference_wrapper<Playable>> playable_;
    State state_;
    int32_t map_id_;

    MapInfo map_info_;
    MapTilesObjs tiles_objs_;
    MapShip ship_;
    bool pending_ship_state_ = false;
    bool pending_ship_docked_ = true;
    bool pending_crog_state_ = false;
    bool pending_crog_visible_ = false;
    MapClock clock_;
    bool pending_clock_state_ = false;
    bool pending_clock_countdown_ = false;
    int32_t pending_clock_seconds_ = 0;
    MapBackgrounds backgrounds_;
    MapPortals portals_;
    MapReactors reactors_;
    MapNpcs npcs_;
    MapChars chars_;
    MapMobs mobs_;
    MapDrops drops_;
    MapSummons summons_;
    MapWildPets wild_pets_;
    MapMists mists_;
    MapEffect effect_;

    Combat combat_;
    MobCombat mob_combat_;

    std::chrono::time_point<std::chrono::steady_clock> start_;
    int32_t dash_tap_action_ = 0;  // KeyAction::Id::NONE
    std::chrono::steady_clock::time_point dash_tap_time_;
    uint16_t level_before_;
    int64_t exp_before_;
    bool magnet_active_ = false;
    bool death_return_pending_ = false;
    uint16_t death_prompt_delay_ms_ = 0;
    int32_t pet_ignore_inventory_revision_ = -1;
    std::vector<const Texture *> preload_textures_;
    size_t preload_texture_index_ = 0;
    size_t preload_visible_count_ = 0;
    bool preload_collected_ = false;
    bool preload_scene_ready_ = false;
    size_t preload_missing_textures_ = 0;
    size_t preload_skipped_ = 0;
    bool preload_settling_ = false;
    bool preload_resources_done_ = false;
    int16_t character_info_parts_ = 0;
    size_t preload_upload_count_ = 0;
    std::chrono::steady_clock::time_point preload_settle_start_;
    std::chrono::steady_clock::time_point preload_last_upload_;
    // Phase marks for the transition log: where the black time actually goes.
    std::chrono::steady_clock::time_point preload_load_start_;
    std::chrono::steady_clock::time_point preload_begin_;
    std::chrono::steady_clock::time_point preload_collect_done_;
    // Upload work allowed per presented frame. The screen is black and the only picture to
    // present is that black frame, so the old 4 ms left ~12.7 ms of every 16.7 ms frame idle and
    // stretched ~1.9 s of real upload work into 8.0 s (measured: 4555 uploads / 8036 ms).
    static constexpr int32_t PRELOAD_BUDGET_MS = 32;
    // Floor on the post-upload settle, during which real scene/UI frames keep drawing behind the
    // black mask so lazily discovered sprites and glyphs still land in the atlas. PRELOAD_QUIET_MS
    // is the real guard and extends this whenever uploads are still arriving; the floor used to be
    // 3000 ms and always ran to it (measured: 3015/3013 ms), a third of the whole transition.
    static constexpr int32_t PRELOAD_SETTLE_MS = 1000;
    static constexpr int32_t PRELOAD_QUIET_MS = 250;
    // Stop uploading bulk map textures once the scene atlas reaches this fraction of capacity.
    // The remainder loads on demand when the camera first shows it. Without headroom the first
    // on-demand texture after a move overflows the atlas, which triggers a full reclaim and
    // flashes every sprite white for a frame.
    static constexpr double PRELOAD_ATLAS_LIMIT = 0.75;
};
}  // namespace ms