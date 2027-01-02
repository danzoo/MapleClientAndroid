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
#include "Stage.h"

#include <algorithm>
#include <imgwz/wz.hpp>
#include <android/log.h>
#include <unordered_set>
#include <utility>

#include "../Character/Buff.h"
#include "../Character/Inventory/Inventory.h"
#include "../Character/SkillId.h"
#include "../Configuration.h"
#include "Party.h"
#include "../Constants.h"
#include "../IO/UI.h"
#include "../IO/UIStateGame.h"
#include "../IO/UIStrings.h"
#include "../IO/UITypes/UINotice.h"
#include "../IO/UITypes/UIStatusBar.h"
#include "../Net/Packets/AttackAndSkillPackets.h"
#include "../Net/Packets/GameplayPackets.h"
#include "../Net/Packets/PlayerInteractionPackets.h"
#include "../../IO/UITypes/UICharInfo.h"
#include "../Timer.h"

namespace ms {
namespace {
auto fn_take_damage = []<typename... T>(T && ...args) {
    TakeDamagePacket(std::forward<T>(args)...).dispatch();
};
auto fn_change_map = []<typename... T>(T && ...args) {
    ChangeMapPacket(std::forward<T>(args)...).dispatch();
};
auto fn_face_expression = []<typename... T>(T && ...args) {
    FaceExpressionPacket(std::forward<T>(args)...).dispatch();
};
auto fn_pickup_item = []<typename... T>(T && ...args) {
    PickupItemPacket(std::forward<T>(args)...).dispatch();
};
auto fn_admin_enter_map = []<typename... T>(T && ...args) {
    AdminEnterMapPacket(std::forward<T>(args)...).dispatch();
};
auto fn_change_channel = []<typename... T>(T && ...args) {
    ChangeChannelPacket(std::forward<T>(args)...).dispatch();
};
auto fn_char_info_req = []<typename... T>(T && ...args) {
    CharInfoRequestPacket(std::forward<T>(args)...).dispatch();
};

// 死亡后等 3 秒再弹“你挂了！！！”确认框，别盖住墓碑落下和变幽灵的那一下。
constexpr uint16_t DEATH_PROMPT_DELAY_MS = 3000;
}  // namespace

Stage::Stage() :
    state_(State::INACTIVE),
    map_id_(10000),
    level_before_(1),
    combat_(player_, chars_, mobs_, reactors_),
    mob_combat_(player_, chars_, mobs_),
    exp_before_(0) {}

void Stage::init() {
    drops_.init();
}

void Stage::load(int32_t mapid, int8_t portalid, std::optional<Point<int16_t>> spawnpos) {
    preload_load_start_ = std::chrono::steady_clock::now();

    switch (state_) {
        case State::INACTIVE:
            load_map(mapid);
            respawn(portalid, spawnpos);
            break;
        case State::TRANSITION: respawn(portalid, spawnpos); break;
        case State::ACTIVE:
        case State::PRELOADING: return;
    }

    state_ = State::ACTIVE;
}

void Stage::start_preload() {
    state_ = State::PRELOADING;
    preload_begin_ = std::chrono::steady_clock::now();
    preload_textures_.clear();
    preload_texture_index_ = 0;
    preload_visible_count_ = 0;
    preload_collected_ = false;
    preload_scene_ready_ = false;
    preload_missing_textures_ = 0;
    preload_skipped_ = 0;
    preload_settling_ = false;
    preload_resources_done_ = false;
    preload_upload_count_ = 0;
    combat_.start_preload();
}

void Stage::wait_character_info(int16_t parts) {
    character_info_parts_ = std::max<int16_t>(0, parts);
}

void Stage::advance_character_info(int16_t remaining) {
    character_info_parts_ = std::max<int16_t>(0, remaining);
}

bool Stage::preload() {
    if (state_ != State::PRELOADING) {
        // A canceled/replaced load must not run the old transition's success callback.
        return false;
    }

    // Spawn packets arrive during the fade (and can trail in while the black preload runs) and
    // wait in the map queues until Stage::update, which is not called before the reveal. Flush
    // them every preload frame so everything the first visible frame draws is warmed or drawn
    // behind the black mask.
    npcs_.flush_spawns(physics_);
    mobs_.flush_spawns();
    reactors_.flush_spawns(physics_);
    summons_.flush_spawns(physics_);
    chars_.flush_spawns();
    wild_pets_.flush_spawns(physics_);

    if (!preload_collected_) {
        if (!combat_.preload()) {
            return false;
        }

        std::unordered_set<size_t> seen;
        std::vector<const Texture *> unique;

        const auto append = [&](const std::vector<const Texture *> &batch) {
            for (const auto *texture : batch) {
                if (texture && texture->is_valid()
                    && seen.insert(texture->bitmap().id()).second) {
                    unique.push_back(texture);
                }
            }
        };

        // Visible first: the reveal shows the player, the map and every object standing on it.
        // A character carrying many skills can contribute more skill art than the scene atlas
        // holds, so skill/effect art must not take slots ahead of what the first frame draws.
        preload_textures_.clear();
        player_.collect_textures(preload_textures_);
        append(preload_textures_);

        preload_textures_.clear();
        portals_.collect_textures(preload_textures_);
        backgrounds_.collect_textures(preload_textures_);
        tiles_objs_.collect_textures(preload_textures_);
        ship_.collect_textures(preload_textures_);
        clock_.collect_textures(preload_textures_);
        append(preload_textures_);

        preload_textures_.clear();
        npcs_.collect_textures(preload_textures_);
        mobs_.collect_textures(preload_textures_);
        chars_.collect_textures(preload_textures_);
        summons_.collect_textures(preload_textures_);
        wild_pets_.collect_textures(preload_textures_);
        reactors_.collect_textures(preload_textures_);
        append(preload_textures_);

        preload_visible_count_ = unique.size();

        // Skill and effect art is not drawn until the player acts, so it only takes the slots
        // left under the atlas budget after the visible set.
        preload_textures_.clear();
        combat_.collect_preload_textures(preload_textures_);
        Char::collect_char_effect_textures(preload_textures_);
        append(preload_textures_);

        preload_textures_ = std::move(unique);
        GraphicsGL::get().prepare_preload_atlas();
        preload_collected_ = true;
        preload_scene_ready_ = true;
        preload_collect_done_ = std::chrono::steady_clock::now();
        GraphicsGL::get().unlock();
        return false;
    }

    if (!preload_settling_) {
        const auto deadline = std::chrono::steady_clock::now()
                              + std::chrono::milliseconds(PRELOAD_BUDGET_MS);
        while (preload_texture_index_ < preload_textures_.size()
               && std::chrono::steady_clock::now() < deadline) {
            if (GraphicsGL::get().scene_atlas_usage() > PRELOAD_ATLAS_LIMIT) {
                // Budget the same headroom for every texture, visible or not. The settle frames
                // below still lazily upload whatever the real scene/UI draws; a full atlas would
                // make the first such texture overflow, blank the frame white and trigger a full
                // reclaim on the visible screen.
                preload_skipped_ = preload_textures_.size() - preload_texture_index_;
                preload_texture_index_ = preload_textures_.size();
                break;
            }
            if (!GraphicsGL::get().preload_bitmap(
                    preload_textures_[preload_texture_index_]->bitmap())) {
                ++preload_missing_textures_;
            }
            ++preload_texture_index_;
        }
        if (preload_texture_index_ < preload_textures_.size()) {
            return false;
        }

        preload_settling_ = true;
        preload_settle_start_ = std::chrono::steady_clock::now();
        preload_last_upload_ = preload_settle_start_;
        preload_upload_count_ = GraphicsGL::get().preload_upload_count();
        return false;
    }

    const auto now = std::chrono::steady_clock::now();
    const size_t uploads = GraphicsGL::get().preload_upload_count();
    if (uploads != preload_upload_count_) {
        preload_upload_count_ = uploads;
        preload_last_upload_ = now;
    }
    // A settle frame overflowed the scene atlas; the next frame starts with a reclaim and
    // re-uploads the visible sprites into a fresh atlas, still behind the black mask.
    if (GraphicsGL::get().has_pending_reclaim()) {
        return false;
    }
    // Continue drawing real scene/UI frames behind the black mask rather than sleeping or
    // letting the map simulation run. Newly discovered sprites/glyphs extend the quiet window.
    if (now - preload_settle_start_ < std::chrono::milliseconds(PRELOAD_SETTLE_MS)
        || now - preload_last_upload_ < std::chrono::milliseconds(PRELOAD_QUIET_MS)) {
        return false;
    }

    if (!preload_resources_done_) {
        // Queue exhaustion is not GPU completion. Finish pending uploads and hidden draws while
        // the black frame is still on screen, before the handler releases input or starts fading in.
        GraphicsGL::get().finish_preload_gpu();
        const auto ms_between = [](std::chrono::steady_clock::time_point from,
                                   std::chrono::steady_clock::time_point to) {
            return static_cast<long long>(
                std::chrono::duration_cast<std::chrono::milliseconds>(to - from).count());
        };
        __android_log_print(ANDROID_LOG_INFO, "Preload",
                            "%zu textures (%zu visible), %zu skipped, %zu nonresident, "
                            "%zu uploads, atlas %.0f%%; "
                            "load %lld ms, collect %lld ms, upload %lld ms, settle %lld ms",
                            preload_textures_.size(), preload_visible_count_,
                            preload_skipped_, preload_missing_textures_, uploads,
                            GraphicsGL::get().scene_atlas_usage() * 100.0,
                            ms_between(preload_load_start_, preload_begin_),
                            ms_between(preload_begin_, preload_collect_done_),
                            ms_between(preload_collect_done_, preload_settle_start_),
                            ms_between(preload_settle_start_, now));
        GraphicsGL::get().end_preload();
        preload_textures_.clear();
        preload_texture_index_ = 0;
        preload_resources_done_ = true;
    }
    if (character_info_parts_ > 0) {
        return false;
    }
    state_ = State::ACTIVE;
    return true;
}

void Stage::load_player(const CharEntry &entry,
                        uint8_t wid,
                        uint8_t channel_id) {
    player_ = Player(entry, wid, channel_id);
    playable_ = player_;

    start_ = ContinuousTimer::get().start();

    CharStats stats = player_.get_stats();
    level_before_ = stats.get_stat(MapleStat::Id::LEVEL);
    exp_before_ = stats.get_exp();
}

void Stage::clear() {
    GraphicsGL::get().end_preload();
    state_ = State::INACTIVE;
    preload_textures_.clear();
    preload_texture_index_ = 0;
    preload_visible_count_ = 0;
    preload_collected_ = false;
    preload_scene_ready_ = false;
    preload_settling_ = false;
    preload_resources_done_ = false;
    preload_skipped_ = 0;
    character_info_parts_ = 0;
    preload_upload_count_ = 0;
    // The next field re-sends its buffs; let the magnet edge fire again so the coin effect and
    // the pickup start time are both rebuilt on the new map.
    magnet_active_ = false;
    death_return_pending_ = false;
    death_prompt_delay_ms_ = 0;
    player_.remove_magnet_effect();

    combat_.clear();
    mob_combat_.clear();
    ship_ = MapShip();
    pending_ship_state_ = false;
    pending_crog_state_ = false;
    clock_ = MapClock();
    pending_clock_state_ = false;
    chars_.clear();
    npcs_.clear();
    mobs_.clear();
    drops_.clear();
    reactors_.clear();
    summons_.clear();
    wild_pets_.clear();
    mists_.clear();
    for (auto &pet : player_.get_pets()) {
        pet.reset_movement();
    }
}

void Stage::load_map(int32_t mapid) {
    Stage::map_id_ = mapid;

    std::string strid = string_format::extend_id(mapid, 9);
    std::string prefix = std::to_string(mapid / 100000000);

    img::node src = img::wz::map["Map"]["Map" + prefix][strid + ".img"];

    tiles_objs_ = MapTilesObjs(src);
    ship_ = MapShip(src["shipObj"]);
    if (pending_ship_state_) {
        ship_.set_docked(pending_ship_docked_);
        pending_ship_state_ = false;
    }
    if (pending_crog_state_) {
        ship_.set_enemy_visible(pending_crog_visible_);
        pending_crog_state_ = false;
    }
    clock_ = MapClock(src["clock"]);
    if (pending_clock_state_) {
        if (pending_clock_countdown_) {
            clock_.set_countdown(pending_clock_seconds_);
        } else {
            clock_.set_time(static_cast<uint8_t>(pending_clock_seconds_ / 3600),
                            static_cast<uint8_t>(pending_clock_seconds_ / 60 % 60),
                            static_cast<uint8_t>(pending_clock_seconds_ % 60));
        }
        pending_clock_state_ = false;
    }
    backgrounds_ = MapBackgrounds(src["back"]);
    physics_ = Physics(src["foothold"]);
    map_info_ = MapInfo(src,
                        physics_.get_fht().get_walls(),
                        physics_.get_fht().get_borders());
    physics_.set_cannot_jump_down(map_info_.cannot_jump_down());
    portals_ = MapPortals(src["portal"], mapid, &physics_.get_fht());
}

void Stage::respawn(int8_t portalid, std::optional<Point<int16_t>> spawnpos) {
    Music(map_info_.get_bgm()).play();

    death_return_pending_ = false;
    death_prompt_delay_ms_ = 0;

    Point<int16_t> spawnpoint =
        spawnpos ? *spawnpos : portals_.get_portal_by_id(portalid);
    Point<int16_t> startpos = physics_.get_y_below(spawnpoint);
    player_.respawn(startpos,
                    map_info_.is_underwater(),
                    map_info_.get_water_surface_y());
    camera_.set_position(startpos);
    camera_.set_view(map_info_.get_walls(), map_info_.get_borders());
}

void Stage::draw(float alpha) const {
    if (state_ != State::ACTIVE
        && !(state_ == State::PRELOADING && preload_scene_ready_)) {
        return;
    }

    Point<int16_t> viewpos = camera_.position(alpha);
    Point<double> viewrpos = camera_.real_position(alpha);
    double viewx = viewrpos.x();
    double viewy = viewrpos.y();

    backgrounds_.drawbackgrounds(viewx, viewy, alpha);

    for (auto id : Layer::IDs) {
        ship_.draw(id, viewpos, alpha);
        tiles_objs_.draw(id, viewpos, alpha);
        reactors_.draw(id, viewx, viewy, alpha);
        npcs_.draw(id, viewx, viewy, alpha);
        mobs_.draw(id, viewx, viewy, alpha);
        // Ring portals sit above the map elements of their layer, beneath the characters.
        portals_.draw_underlay(id, viewpos, alpha);
        chars_.draw(id, viewx, viewy, alpha);
        player_.draw(id, viewx, viewy, alpha);
        combat_.draw_projectiles(id, viewx, viewy, alpha);
        summons_.draw(id, viewx, viewy, alpha);
        wild_pets_.draw(id, viewx, viewy, alpha);

        // Loot comes last within its own layer: the mob it fell out of and the character walking
        // over it cannot paint it out, but the layer above still can. Grass and railings someone
        // walks behind live up there, and an item lying on the ground is behind them just the same.
        // A drop is layered with the platform it ended up on, not the one it was thrown from.
        drops_.draw(id, viewx, viewy, alpha);
    }

    clock_.draw(viewpos, alpha);

    // Ground mists paint over every map tile/object layer - a fog cloud lying on the
    // terrain must not be cut apart by the scenery layers above the gear layer.
    mists_.draw(Layer::ZERO, viewx, viewy, alpha);

    combat_.draw(viewx, viewy, alpha);
    mob_combat_.draw(viewx, viewy, alpha);
    portals_.draw(viewpos, alpha);
    backgrounds_.drawforegrounds(viewx, viewy, alpha);
    effect_.draw();

    chars_.draw_chat_balloons(viewx, viewy, alpha);
    player_.draw_chat_balloon(viewx, viewy, alpha);

#ifdef MS_DEBUG_HITBOXES
    // Draw after all map layers/effects, so foregrounds cannot hide the diagnostic outlines.
    tiles_objs_.draw_debug_trap_hitboxes(viewpos);
    combat_.draw_debug_hitboxes(viewx, viewy);
    summons_.draw_debug_hitboxes(viewx, viewy);
    player_.draw_debug_hurtbox(viewx, viewy);
    player_.draw_debug_rope_hit(viewx, viewy);
    combat_.draw_debug_teleport_box(viewx, viewy);
    drops_.draw_debug_pickup_boxes(viewx, viewy);
    MapDrops::draw_debug_pickup_line(player_.get_position(),
                                     player_.get_look().get_body_height(),
                                     viewx, viewy, Color(1.0f, 0.25f, 0.7f, 0.95f));
    for (const auto &pet : player_.get_pets()) {
        if (pet.get_itemid() && pet.get_uniqueid()) {
            MapDrops::draw_debug_pickup_line(pet.get_position(), pet.get_sprite_height(),
                                             viewx, viewy, Color(0.65f, 0.35f, 1.0f, 0.95f));
        }
    }
#endif
}

void Stage::update() {
    if (state_ != State::ACTIVE) {
        return;
    }

    if (death_prompt_delay_ms_ > 0) {
        if (player_.is_dead() && !death_return_pending_) {
            death_prompt_delay_ms_ =
                death_prompt_delay_ms_ > Constants::TIMESTEP
                    ? static_cast<uint16_t>(death_prompt_delay_ms_
                                            - Constants::TIMESTEP)
                    : 0;

            if (death_prompt_delay_ms_ == 0) {
                prompt_death_return();
            }
        } else {
            death_prompt_delay_ms_ = 0;
        }
    }

    combat_.update();
    mob_combat_.update();
    backgrounds_.update();
    effect_.update();
    ship_.update();
    tiles_objs_.update();

    reactors_.update(physics_);
    npcs_.update(physics_);
    mobs_.update(physics_);
    mists_.update(physics_);
    // Summons need the mob collection to pick their attack targets, so they update
    // after mobs_ has flushed its own spawns and moved.
    summons_.update(physics_, mobs_);
    chars_.update(physics_);
    drops_.update(physics_);
    player_.update(physics_);
    {
        const Point<int16_t> ppos = player_.get_position();
        const Rectangle<int16_t> pbody(static_cast<int16_t>(ppos.x() - 18),
                                       static_cast<int16_t>(ppos.x() + 18),
                                       static_cast<int16_t>(ppos.y() - 48),
                                       ppos.y());
        wild_pets_.update(physics_, pbody);
    }
    update_pet_pickup();
    update_auto_pickup();

    // A ladder has to be re-checked while the key is held rather than only on the edge of the press.
    // The edge arrives once - the stick reports a direction when the direction changes, not every
    // frame it is held - and a character still walking into the rope spends that single edge one
    // frame short of the range. Down is the worse of the two on touch, since a down-drag begun from a
    // walk is often absorbed as the horizontal direction the stick already owns, so missing it left
    // the rope at the platform's edge ungrabbable. Up gives way when down is held as well, so the two
    // cannot fight over one rope.
    if (player_.is_key_down(KeyAction::Id::UP)
        && !player_.is_key_down(KeyAction::Id::DOWN)) {
        check_ladders(true);
    }

    if (player_.is_key_down(KeyAction::Id::DOWN)) {
        check_ladders(false);
    }

    portals_.update(player_.get_position());

    // A portal on a rope is reached by holding up, and the stick reports that hold as a single
    // press, so the edge check in send_key only ever ran at the rope's foot. While climbing,
    // check every frame; the portal cooldown keeps the warp from repeating.
    if (player_.is_climbing()) {
        check_portals();
    }

    camera_.update(player_.get_position());

    if (player_.is_invincible()) {
        return;
    }

    const auto player_rect = player_.get_hurt_bounds();
    if (int32_t oid_id = mobs_.find_colliding(player_rect)) {
        if (MobAttack attack = mobs_.create_attack(oid_id)) {
            MobAttackResult result = player_.damage(attack);
            fn_take_damage(result, TakeDamagePacket::From::TOUCH);
        }
    } else {
        // Terrain traps (thorns, spikes, steam columns) carry their damage and per-frame hitbox in
        // trap.img. Test the same swept body the mob touch uses so a fast fall cannot tunnel through
        // a thin row. Mob touch wins the tick; the 2s i-frames show_damage sets then gate the trap
        // to once per window.
        if (int16_t trap_damage = tiles_objs_.trap_damage_at(player_rect)) {
            MobAttack attack(trap_damage, player_.get_position(), 0, 0, true);
            MobAttackResult result = player_.damage(attack);
            fn_take_damage(result, TakeDamagePacket::From::TRAP);
        }
    }
}

void Stage::show_character_effect(int32_t cid, CharEffect::Id effect) {
    if (auto character = get_character(cid)) {
        character->get().show_effect_id(effect);
    }
}

void Stage::set_ship_docked(bool docked) {
    if (state_ == State::INACTIVE) {
        pending_ship_docked_ = docked;
        pending_ship_state_ = true;
        return;
    }

    ship_.set_docked(docked);
}

void Stage::set_crog_ship_visible(bool visible) {
    if (state_ == State::INACTIVE) {
        pending_crog_visible_ = visible;
        pending_crog_state_ = true;
        return;
    }

    ship_.set_enemy_visible(visible);
}

void Stage::set_map_clock(uint8_t hour, uint8_t minute, uint8_t second) {
    const int32_t seconds =
        (hour % 24) * 3600 + (minute % 60) * 60 + (second % 60);

    if (state_ == State::INACTIVE) {
        pending_clock_seconds_ = seconds;
        pending_clock_countdown_ = false;
        pending_clock_state_ = true;
        return;
    }

    clock_.set_time(hour, minute, second);
}

void Stage::set_map_clock_countdown(int32_t seconds) {
    if (state_ == State::INACTIVE) {
        pending_clock_seconds_ = seconds;
        pending_clock_countdown_ = true;
        pending_clock_state_ = true;
        return;
    }

    clock_.set_countdown(seconds);
}

void Stage::clear_map_clock() {
    if (state_ == State::INACTIVE) {
        pending_clock_state_ = false;
        return;
    }

    clock_.clear();
}

void Stage::check_portals() {
    if (player_.is_attacking()) {
        return;
    }

    Point<int16_t> playerpos = player_.get_position();
    Portal::WarpInfo warpinfo = portals_.find_warp_at(playerpos);

    if (warpinfo.intramap) {
        Point<int16_t> spawnpoint =
            portals_.get_portal_by_name(warpinfo.toname);
        Point<int16_t> startpos = physics_.get_y_below(spawnpoint);

        player_.respawn(startpos,
                        map_info_.is_underwater(),
                        map_info_.get_water_surface_y());
    } else if (warpinfo.valid) {
        // Only a character standing on terrain may take a map-warp portal. A jump or mid-air fall
        // through the door's bounds is silently ignored; landing inside it and pressing up warps.
        if (!player_.get_phobj().onground) {
            return;
        }
        // Which map this lands on is the server's to answer, so nothing here records the door's own
        // target: a door the server won't open leaves the character on the map it is actually on.
        fn_change_map(false, -1, warpinfo.name, false);

        Sound(Sound::Name::PORTAL).play();
    }
}

void Stage::check_seats() {
    if (player_.is_sitting() || player_.is_attacking()) {
        return;
    }

    auto seat = map_info_.findseat(player_.get_position());
    player_.set_seat(seat);
}

void Stage::check_ladders(bool up) {
    if (player_.is_climbing() || player_.is_attacking()) {
        return;
    }

    // Whether the character stands on terrain decides how generously it may reach for a rope, so a
    // leap across one is not read as an attempt to grab it.
    auto ladder = map_info_.findladder(player_.get_position(), up,
                                       player_.get_phobj().onground);
    if (ladder && !player_.can_climb(&ladder->get())) {
        return;
    }
    player_.set_ladder(ladder);
}

void Stage::pick_up() {
    if (state_ != State::ACTIVE || player_.is_dead()) {
        return;
    }
    auto [drop_oid, drop_pos] = drops_.find_loot_at(player_.get_position(),
                                                  player_.get_look().get_body_height());

    if (drop_oid) {
        fn_pickup_item(drop_oid, drop_pos);
    }
}

void Stage::update_pet_pickup() {
    const Inventory &inventory = player_.get_inventory();
    if (inventory.change_revision() != pet_ignore_inventory_revision_) {
        pet_ignore_inventory_revision_ = inventory.change_revision();
        drops_.clear_pet_ignored();
    }
    const bool can_meso = inventory.is_pet_functional_active(1812000);
    const bool can_item = inventory.is_pet_functional_active(1812001);
    const bool use_ignore = inventory.is_pet_functional_active(1812007);
    const bool sweep = inventory.is_pet_functional_active(1812004);
    const bool long_range = inventory.is_pet_functional_active(1812005);
    const bool pickup_others = inventory.is_pet_functional_active(1812006);
    const MapDrops::PetOwnership owner{ player_.get_oid(),
                                        Party::get().id(),
                                        pickup_others };
    const int32_t sweep_range =
        sweep && (can_meso || can_item)
            ? (long_range ? Constants::PET_SWEEP_RANGE_LONG : Constants::PET_SWEEP_RANGE)
            : 0;
    std::vector<int32_t> excluded;
    if (use_ignore) {
        // The server applies the union of all summoned pets' exception lists.
        for (const auto &pet : player_.get_pets()) {
            if (pet.get_itemid()) {
                const auto &items = pet.get_excluded_items();
                excluded.insert(excluded.end(), items.begin(), items.end());
            }
        }
    }

    const bool alive = player_.get_stats().get_stat(MapleStat::Id::HP) > 0;
    // A pet hanging on the climber's back rides at the rope/ladder position and must not loot there.
    const bool climbing = player_.is_climbing();

    for (auto &pet : player_.get_pets()) {
        if (!pet.get_itemid() || !pet.get_uniqueid()) {
            continue;
        }
        if (auto data = inventory.get_pet_by_uniqueid(pet.get_uniqueid())) {
            pet.set_fullness(data->get().get_fullness());
        }
        int32_t oid = 0;
        if (alive && !climbing && (can_meso || can_item)) {
            oid = drops_.find_pet_loot(pet.get_position(), pet.get_sprite_height(),
                                       can_meso, can_item, excluded, owner).first;
        }
        if (oid || !alive || climbing || sweep_range <= 0) {
            pet.set_pickup_target(std::nullopt);
        } else {
            auto target = drops_.find_pet_target(pet.get_position(), sweep_range,
                                                 can_meso, can_item, excluded, owner);
            // find_pet_target returns the centre of the drop's icon box, so the pet's
            // zero-width pickup line lands inside it from either approach direction.
            pet.set_pickup_target(target.first
                                      ? std::optional<Point<int16_t>>(target.second)
                                      : std::nullopt);
        }
        // Always synchronize this exact foot position before its loot request.
        // Both packets use the same ordered connection; server validation never
        // needs to authorize a client-supplied loot coordinate.
        if (auto movement = pet.take_movement(oid != 0)) {
            MovePetPacket(pet.get_uniqueid(), *movement).dispatch();
        }
        if (oid) {
            PetLootPacket(pet.get_uniqueid(), oid, pet.get_position()).dispatch();
        }
    }
}

void Stage::update_auto_pickup() {
    const bool active = player_.has_buff(Buffstat::Id::MESO_MAGNET)
        && player_.get_stats().get_stat(MapleStat::Id::HP) != 0;

    // Each application of the buff only claims coins that pop out from now on; loot already lying
    // around from earlier kills stays for manual or pet pickup.
    if (active && !magnet_active_) {
        drops_.note_magnet_start();
        player_.show_magnet_effect();
    } else if (!active && magnet_active_) {
        player_.remove_magnet_effect();
    }
    magnet_active_ = active;

    if (!active) {
        return;
    }

    auto [drop_oid, drop_pos] = drops_.find_auto_meso(player_.get_position());

    if (drop_oid) {
        fn_pickup_item(drop_oid, drop_pos);
    }
}

void Stage::note_pickup_failure(int32_t mapid, int32_t oid, int32_t retry_after_ms,
                                bool inventory_full) {
    if (state_ == State::ACTIVE && mapid == map_id_) {
        drops_.note_pickup_failure(oid, retry_after_ms, inventory_full);
    }
}

void Stage::check_dash(int32_t action) {
    if (action != KeyAction::Id::LEFT && action != KeyAction::Id::RIGHT) {
        return;
    }

    if (player_.get_skilllevel(SkillId::DASH) <= 0
        || player_.has_buff(Buffstat::Id::DASH)) {
        dash_tap_action_ = KeyAction::Id::NONE;
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    const int64_t elapsed =
        std::chrono::duration_cast<std::chrono::milliseconds>(now - dash_tap_time_)
            .count();

    if (dash_tap_action_ == action && elapsed >= 0
        && elapsed <= Constants::DASH_DOUBLE_TAP_MS) {
        dash_tap_action_ = KeyAction::Id::NONE;
        combat_.use_move(SkillId::DASH);
        return;
    }

    dash_tap_action_ = action;
    dash_tap_time_ = now;
}

void Stage::start_death_prompt_delay() {
    death_prompt_delay_ms_ = DEATH_PROMPT_DELAY_MS;
}

void Stage::prompt_death_return() {
    if (death_return_pending_ || death_prompt_delay_ms_ > 0
        || UI::get().get_state_type() != typeid(UIStateGame)) {
        return;
    }

    // 窗口已经弹着的时候按键/点地图不要反复重建它。
    if (auto notice = UI::get().get_element<UIDeathNotice>();
        notice && notice->get().is_active()) {
        return;
    }

    UI::get().emplace<UIDeathNotice>(
        [this](bool ok) {
            if (ok) {
                death_return_pending_ = true;
                fn_change_map(true, 0, "sp", false);
            }
        });
}

void Stage::send_key(KeyType::Id type, int32_t action, bool down) {
    if (state_ != State::ACTIVE || !playable_) {
        return;
    }

    // 墓碑状态下不能行动，但还能做表情；按其他键会重新弹回城确认框。
    if (player_.is_dead() && type != KeyType::Id::FACE) {
        if (down) {
            prompt_death_return();
        }
        return;
    }

    switch (type) {
        case KeyType::Id::ACTION:
            if (down) {
                // Gamepads repeat held directions as fresh presses; only a real
                // press edge can be the first half of a dash command.
                if (!player_.is_key_down(KeyAction::get_action_by_id(action))) {
                    check_dash(action);
                }

                switch (action) {
                    case KeyAction::Id::UP:
                        check_ladders(true);
                        check_portals();
                        break;
                    case KeyAction::Id::DOWN: check_ladders(false); break;
                    case KeyAction::Id::SIT: check_seats(); break;
                    case KeyAction::Id::ATTACK: combat_.use_move(0); break;
                    case KeyAction::Id::PICKUP: pick_up(); break;
                }
            }

            playable_->get().send_action(KeyAction::get_action_by_id(action),
                                         down);
            break;
        // A held skill key casts on the press; a hold-to-charge skill (Grenade) casts on the
        // release instead, so the key-up must reach Combat too.
        case KeyType::Id::SKILL:
            if (down) {
                combat_.use_move(action);
            } else {
                combat_.release_move(action);
            }
            break;
        case KeyType::Id::ITEM:
            if (down) {
                player_.use_item(action);
            }
            break;
        case KeyType::Id::AUTOPOT:
            if (down) {
                const int16_t slot = player_.get_inventory().find_item(
                    InventoryType::Id::USE,
                    action);
                if (slot > 0) {
                    PetAutoPotPacket(slot, action).dispatch();
                }
            }
            break;
        case KeyType::Id::FACE:
            if (down) {
                const int32_t emote = KeyAction::face_emote(
                    KeyAction::get_action_by_id(action));

                if (emote > 0) {
                    player_.set_expression(emote);
                    fn_face_expression(emote);
                }
            }
            break;
    }
}

Cursor::State Stage::send_cursor(bool pressed, Point<int16_t> position) {
    if (state_ != State::ACTIVE) {
        return Cursor::State::IDLE;
    }

    auto statusbar = UI::get().get_element<UIStatusBar>();

    if (statusbar && statusbar->get().is_menu_active()) {
        if (pressed) {
            statusbar->get().remove_menus();
        }

        if (statusbar->get().is_in_range(position)) {
            return statusbar->get().send_cursor(pressed, position);
        }
    }

    // A tap on the map while dead is another way to ask again whether to return.
    if (player_.is_dead()) {
        if (pressed) {
            prompt_death_return();
        }
        return Cursor::State::IDLE;
    }

    // The cursor is measured on the screen the interface is laid out on; whatever of the map it
    // reaches has to be asked about in the picture's own pixels.
    const Point<int16_t> viewpos = Constants::to_view_space(position);

    return npcs_.send_cursor(pressed, viewpos, camera_.position());
}

void Stage::doubleclick(Point<int16_t> pos) {
    if (state_ != State::ACTIVE) {
        return;
    }
    const Point<int16_t> viewpos = Constants::to_view_space(pos);
    auto chr = chars_.get_char(viewpos, camera_.position());

    if (chr) {
        fn_char_info_req(chr->get().get_oid());
    } else if (chars_.inrange(player_.get_position(),
                              viewpos,
                              camera_.position())) {
        fn_char_info_req(player_.get_oid());
    }
}

bool Stage::is_player(int32_t cid) const {
    return cid == player_.get_oid();
}

MapNpcs &Stage::get_npcs() {
    return npcs_;
}

MapChars &Stage::get_chars() {
    return chars_;
}

MapMobs &Stage::get_mobs() {
    return mobs_;
}

MapReactors &Stage::get_reactors() {
    return reactors_;
}

MapSummons &Stage::get_summons() {
    return summons_;
}

MapWildPets &Stage::get_wild_pets() {
    return wild_pets_;
}

MapMists &Stage::get_mists() {
    return mists_;
}

MapDrops &Stage::get_drops() {
    return drops_;
}

const Physics &Stage::get_physics() const {
    return physics_;
}

Player &Stage::get_player() {
    return player_;
}

Combat &Stage::get_combat() {
    return combat_;
}

MobCombat &Stage::get_mob_combat() {
    return mob_combat_;
}

void Stage::shake_camera(int16_t intensity, int32_t duration_ms, int32_t delay_ms) {
    camera_.shake(intensity, duration_ms, delay_ms);
}

std::optional<std::reference_wrapper<Char>> Stage::get_character(int32_t cid) {
    if (is_player(cid)) {
        return create_optional<Char>(&player_);
    }
    return create_optional<Char>(chars_.get_char(cid));
}

int Stage::get_mapid() {
    return map_id_;
}

void Stage::add_effect(std::string path) {
    effect_ = MapEffect(std::move(path));
}

int64_t Stage::get_uptime() {
    return ContinuousTimer::get().stop(start_);
}

uint16_t Stage::get_uplevel() {
    return level_before_;
}

int64_t Stage::get_upexp() {
    return exp_before_;
}

void Stage::transfer_player() {
    if (Configuration::get().get_admin()) {
        fn_admin_enter_map(AdminEnterMapPacket::Operation::ALERT_ADMINS);
    }
}

void Stage::clear_channel_objects() {
    combat_.clear();
    mob_combat_.clear();
    chars_.clear();
    mobs_.clear();
    drops_.clear();
    reactors_.clear();
    summons_.clear();
    wild_pets_.clear();
    mists_.clear();
}

void Stage::change_channel(uint8_t ch) {
    if (state_ != State::ACTIVE) {
        return;
    }

    UI::get().disable();
    GraphicsGL::get().lock();
    fn_change_channel(ch);
    player_.set_channel_id(ch);
    state_ = State::TRANSITION;
}
}  // namespace ms