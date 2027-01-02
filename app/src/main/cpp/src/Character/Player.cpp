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
#include "Player.h"

#include <algorithm>
#include <cmath>
#include <imgwz/wz.hpp>

#include "../Audio/Audio.h"
#include "../Constants.h"
#include "../Data/SkillData.h"
#include "../Data/WeaponData.h"
#include "../Gameplay/Combat/Skill/Skill.h"
#include "../Gameplay/Physics/PhysicsParams.h"
#include "../Gameplay/Stage.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIStatsInfo.h"
#include "../Net/Packets/GameplayPackets.h"
#include "../Net/Packets/InventoryPackets.h"
#include "PlayerStates.h"
#include "SkillId.h"

#ifdef MS_DEBUG_HITBOXES
#include "../Graphics/GraphicsGL.h"
#endif

namespace ms {
namespace {
auto fn_move_player = [](auto&&... args) {
    MovePlayerPacket(std::forward<decltype(args)>(args)...).dispatch();
};

auto fn_use_item = [](auto&&... args) {
    UseItemPacket(std::forward<decltype(args)>(args)...).dispatch();
};

auto fn_use_chair = [](auto&&... args) {
    UseChairPacket(std::forward<decltype(args)>(args)...).dispatch();
};

// Additive stat buffs that combine across sources: skills stack with each other and with the
// strongest item buff, while items of the same stat still override each other.
bool is_stackable_buffstat(Buffstat::Id stat) {
    switch (stat) {
        case Buffstat::Id::WATK:
        case Buffstat::Id::WDEF:
        case Buffstat::Id::MATK:
        case Buffstat::Id::MDEF:
        case Buffstat::Id::ACC:
        case Buffstat::Id::AVOID:
        case Buffstat::Id::SPEED:
        case Buffstat::Id::JUMP:
            return true;
        default: return false;
    }
}

constexpr int16_t OAK_BARREL_MORPH_START_FRAME = 2;

bool is_element_amplification_job(uint16_t job_id) {
    return job_id == 211 || job_id == 212 || job_id == 221 || job_id == 222;
}

// 突进 stops when the leftover distance is within this many pixels: the capped last tick ends
// slightly short of the target because ground friction slows it before the move is integrated.
constexpr double RUSH_STOP_EPS = 0.5;

const Animation &oak_barrel_affected_animation() {
    static const Animation affected =
        Animation(img::wz::skill["510.img"]["skill"]["5101007"]["affected"]);
    return affected;
}

uint16_t oak_barrel_effect_ms() {
    static const uint16_t total = [] {
        img::node effect =
            img::wz::skill["510.img"]["skill"]["5101007"]["effect"];
        uint32_t sum = 0;
        for (int frame = 0; frame <= 5; ++frame) {
            img::node canvas = effect[std::to_string(frame)];
            int64_t delay = canvas["delay"].get_integer(0);
            sum += static_cast<uint32_t>(delay > 0 ? delay : 100);
        }
        return static_cast<uint16_t>(sum);
    }();
    return total;
}

struct OakBarrelTailFrame {
    uint16_t start_ms;
    uint16_t duration_ms;
    int16_t offset_y;
};

const std::array<OakBarrelTailFrame, 4> &oak_barrel_tail_frames() {
    static const std::array<OakBarrelTailFrame, 4> frames = [] {
        img::node effect =
            img::wz::skill["510.img"]["skill"]["5101007"]["effect"];
        img::node morph_stand = img::wz::morph["1002.img"]["stand"];
        Point<int16_t> morph_origin =
            morph_stand[std::to_string(OAK_BARREL_MORPH_START_FRAME)]
                ["origin"];
        std::array<OakBarrelTailFrame, 4> out {};
        uint16_t start = 0;
        for (int i = 0; i < 4; ++i) {
            img::node canvas = effect[std::to_string(6 + i)];
            int64_t delay = canvas["delay"].get_integer(0);
            Point<int16_t> origin = canvas["origin"];
            out[i] = {
                start,
                static_cast<uint16_t>(delay > 0 ? delay : 100),
                static_cast<int16_t>(morph_origin.y() - origin.y())
            };
            start = static_cast<uint16_t>(start + out[i].duration_ms);
        }
        return out;
    }();
    return frames;
}

uint16_t oak_barrel_tail_total_ms() {
    static const uint16_t total = [] {
        uint16_t sum = 0;
        for (const auto &frame : oak_barrel_tail_frames()) {
            sum = static_cast<uint16_t>(sum + frame.duration_ms);
        }
        return sum;
    }();
    return total;
}

int16_t oak_barrel_tail_offset(uint16_t elapsed_ms) {
    for (const auto &frame : oak_barrel_tail_frames()) {
        if (elapsed_ms < frame.start_ms + frame.duration_ms) {
            return frame.offset_y;
        }
    }
    return 0;
}

// 死亡表现：墓碑从上方落到死亡点（Effect/Tomb.img/fall 的前 12 帧 0..11 是翻滚下落的墓碑，
// 第 12 帧起落地扬尘，末帧是落定墓碑），死亡瞬间播 Tombstone 音效，动画按 TOMB_FALL_SPEED
// 加速播完；人物变成幽灵时播 BasicEff 的 Transform 烟雾；幽灵（官方幽灵身体 + 角色自己的
// 完整头部贴图）在墓碑正上方绕小椭圆轨迹环绕飘浮（2 秒一圈）。
constexpr int TOMB_DROP_FRAMES = 12;
constexpr int16_t TOMB_DROP_HEIGHT = 180;
constexpr uint16_t TOMB_FALL_SPEED = 2;           // 墓碑下落/扬尘动画整体倍速
constexpr int16_t TOMB_GROUND_OFFSET_Y = 7;       // 墓碑画布底边没贴住平台，整体下移 7px
constexpr int16_t GHOST_HOVER_OFFSET_Y = -20;     // 环绕飘浮的中心：相对墓碑落点的高度（负值向上）
constexpr int16_t GHOST_FORWARD_OFFSET_X = -5;    // 幽灵整体沿朝向前移 5px（轨迹中心也带这个偏移）
constexpr int16_t GHOST_ORBIT_RADIUS_X = 11;      // 环绕轨迹横半轴（像素）
constexpr int16_t GHOST_ORBIT_RADIUS_Y = 9;       // 环绕轨迹纵半轴（像素）
constexpr uint16_t GHOST_ORBIT_PERIOD_MS = 2000;  // 环绕一圈 2 秒（视频里约 60 帧@30fps）
constexpr double GHOST_PI = 3.14159265358979323846;

const Animation &tomb_fall_animation() {
    static const Animation animation = [] {
        img::node tomb = img::wz::effect["Tomb.img"];

        if (tomb) {
            img::node fall = tomb["fall"];

            if (fall) {
                return Animation(fall);
            }
        }

        return Animation();
    }();

    return animation;
}

const Animation &ghost_transform_animation() {
    static const Animation animation = [] {
        img::node source = img::wz::effect["BasicEff.img"]["Transform"];

        if (source) {
            return Animation(source);
        }

        return Animation();
    }();

    return animation;
}

// 墓碑翻滚下落到开始扬尘（第 TOMB_DROP_FRAMES 帧之前）的总时长，用来把下落位移对齐到落地帧。
uint16_t tomb_impact_ms() {
    static const uint16_t duration = [] {
        img::node fall = img::wz::effect["Tomb.img"]["fall"];
        uint32_t total = 0;

        for (int frame = 0; frame < TOMB_DROP_FRAMES; ++frame) {
            img::node framenode = fall[frame];

            if (!framenode) {
                break;
            }

            const int64_t delay = framenode["delay"].get_integer(0);
            total += static_cast<uint32_t>(delay > 0 ? delay : 100);
        }

        return total > 0 ? static_cast<uint16_t>(total) : uint16_t { 960 };
    }();

    return duration;
}
}  // namespace

const PlayerNullState nullstate;

const PlayerState *get_state(Char::State state) {
    static PlayerStandState standing;
    static PlayerWalkState walking;
    static PlayerFallState falling;
    static PlayerProneState lying;
    static PlayerClimbState climbing;
    static PlayerSitState sitting;
    static PlayerFlyState flying;

    switch (state) {
        case Char::State::STAND: return &standing;
        case Char::State::WALK: return &walking;
        case Char::State::FALL: return &falling;
        case Char::State::PRONE: return &lying;
        case Char::State::LADDER:
        case Char::State::ROPE: return &climbing;
        case Char::State::SIT: return &sitting;
        case Char::State::SWIM: return &flying;
        default: return nullptr;
    }
}

Player::Player(const CharEntry &entry, uint8_t wid, uint8_t channel_id) :
    Char(entry.id, entry.look, entry.stats.name),
    stats_(entry.stats),
    cid_(entry.id),
    wid_(wid),
    channel_id_(channel_id) {
    attacking_ = false;
    underwater_ = false;
    waterline_.reset();

    set_state(Char::State::STAND);
    set_direction(true);
}

Player::Player() : Char(0, {}, "") {}

void Player::respawn(Point<int16_t> pos,
                     bool uw,
                     std::optional<int16_t> waterline) {
    set_position(pos.x(), pos.y());
    underwater_ = uw;
    waterline_ = waterline;

    // The physics object owns the waterline so move_floating() can read it without going
    // back through the map. It survives state changes, which each re-select the engine.
    phobj_.floating = waterline_.has_value();
    phobj_.waterline = static_cast<double>(waterline_.value_or(0));

    keys_down_.clear();
    attacking_ = false;
    charging_ = false;
    look_.stop_looping_action();
    channeling_ = false;
    prone_cast_ = false;
    prone_cast_forced_ = false;
    battleship_board_delay_ = 0;
    battleship_board_pending_ = false;
    clear_rope_cast();
    ladder_ = {};
    leap_exclusion_ = nullptr;
    wings_airborne_ = false;
    wings_finish_playing_ = false;
    backstep_after_move_ = false;
    rushing_ = false;
    dash_special_walking_ = false;
    meso_guard_special_playing_ = false;
    shadow_shifter_special_playing_ = false;

    if (wings_loop_channel_ != 0) {
        Sound::stop_channel(wings_loop_channel_);
        wings_loop_channel_ = 0;
    }

    // 死亡时受击留下的闪烁/硬直、受击表情和招架姿态在冻结期间没走完，复活回城时清掉。
    clear_hit_state();

    nullstate.update_state(*this);
}

void Player::send_action(KeyAction::Id action, bool down) {
    const PlayerState *pst = get_state(state_);

    if (pst) {
        pst->send_action(*this, action, down);
    }

    keys_down_[action] = down;
}

void Player::recalc_stats(bool equipchanged) {
    Weapon::Type weapontype = get_weapontype();

    stats_.set_weapontype(weapontype);
    stats_.init_totalstats();

    if (equipchanged) {
        inventory_.recalc_stats(weapontype,
                                stats_.get_stat(MapleStat::Id::LEVEL));
    }

    for (auto stat : EquipStat::values) {
        int32_t inventory_total = inventory_.get_stat(stat);
        stats_.add_value(stat, inventory_total);
    }

    if (auto shield = inventory_.get_equip(
            InventoryType::Id::EQUIPPED,
            static_cast<int16_t>(EquipSlot::Id::SHIELD))) {
        stats_.set_shield_wdef(shield->get().get_stat(EquipStat::Id::WDEF));
    }

    auto passive_skills = skill_book_.collect_passives();

    for (auto &[skill_id, skill_level] : passive_skills) {
        passive_buffs_.apply_buff(stats_, skill_id, skill_level);
    }

    for (Buffstat::Id stat :
         { Buffstat::Id::WATK, Buffstat::Id::WDEF, Buffstat::Id::MATK,
           Buffstat::Id::MDEF, Buffstat::Id::ACC, Buffstat::Id::AVOID,
           Buffstat::Id::SPEED, Buffstat::Id::JUMP }) {
        bool has_item = false;
        int16_t item_value = 0;

        for (const Buff &buff : buffs_) {
            if (buff.stat != stat) {
                continue;
            }

            if (buff.skillid > 0) {
                active_buffs_.apply_buff(stats_, stat, buff.value);
            } else if (!has_item || buff.value >= item_value) {
                has_item = true;
                item_value = buff.value;
            }
        }

        if (has_item) {
            active_buffs_.apply_buff(stats_, stat, item_value);
        }
    }

    for (const Buff &buff : buffs_) {
        if (is_stackable_buffstat(buff.stat)) {
            continue;
        }

        active_buffs_.apply_buff(stats_, buff.stat, buff.value);
    }

    // 能量获得: while the gauge is full the level's damage/pad/acc/eva/knockback
    // resistance are active. The server sends only the charge value in the buff, so
    // the stats come from the skill image's level node.
    if (has_full_energy()) {
        const int32_t level = skill_book_.get_level(SkillId::ENERGY_CHARGE);

        if (level > 0) {
            img::node src =
                img::wz::skill["511.img"]["skill"]["5110001"]["level"][std::to_string(level)];

            if (src.size() > 0) {
                stats_.add_buff(EquipStat::Id::WATK, src["pad"].get_integer(0));
                stats_.add_buff(EquipStat::Id::ACC, src["acc"].get_integer(0));
                stats_.add_buff(EquipStat::Id::AVOID, src["eva"].get_integer(0));
                stats_.add_buff_damagepercent(
                    static_cast<float>(src["damage"].get_integer(0)) / 100.0f);
                stats_.add_stance(
                    static_cast<float>(src["prop"].get_integer(0)) / 100.0f);
            }
        }
    }

    // 斗气集中 (1111002) / 进阶斗气 (1120003): each held orb adds an equal share of the
    // skill level's damage bonus as final damage; the buff's value is orbs + 1.
    if (const Buff *combo = find_buff(Buffstat::Id::COMBO);
        combo != nullptr && combo->skillid == SkillId::COMBO && combo->value > 1) {
        const int32_t orbs = combo->value - 1;
        int32_t skill_id = SkillId::COMBO;
        int32_t skill_level = skill_book_.get_level(SkillId::COMBO);

        if (orbs > 5) {
            const int32_t advanced_level =
                skill_book_.get_level(SkillId::ADVANCED_COMBO_ATTACK);

            if (advanced_level > 0) {
                skill_id = SkillId::ADVANCED_COMBO_ATTACK;
                skill_level = advanced_level;
            }
        }

        if (skill_level > 0) {
            const SkillData::Stats &combo_stats =
                SkillData::get(skill_id).get_stats(skill_level);

            if (combo_stats.x > 0 && combo_stats.damage > 1.0f) {
                const int32_t held = std::min(orbs, combo_stats.x);
                stats_.add_buff_damagepercent(
                    static_cast<float>(held) * (combo_stats.damage - 1.0f)
                    / static_cast<float>(combo_stats.x));
            }
        }
    }

    stats_.close_totalstats();

    if (auto statsinfo = UI::get().get_element<UIStatsInfo>()) {
        statsinfo->get().update_all_stats();
    }
}

void Player::change_equip(int16_t slot) {
    if (int32_t itemid =
            inventory_.get_item_id(InventoryType::Id::EQUIPPED, slot)) {
        look_.add_equip(itemid);
    } else {
        look_.remove_equip(EquipSlot::by_id(slot));
    }
}

void Player::use_item(int32_t itemid) {
    InventoryType::Id type = InventoryType::by_item_id(itemid);

    if (int16_t slot = inventory_.find_item(type, itemid)) {
        if (type == InventoryType::Id::USE) {
            if (Inventory::is_selectable_projectile(itemid)) {
                select_projectile(slot, itemid);
            } else if (itemid / 10000 == 212) {
                PetFoodPacket(slot, itemid).dispatch();
            } else {
                fn_use_item(slot, itemid);
            }
        } else if (type == InventoryType::Id::SETUP && itemid / 10000 == 301
                   && can_use_chair()) {
            // A chair bound to a key or quick slot uses the chair packet and the sit pose, not the
            // consumable packet the USE gate sends.
            fn_use_chair(itemid);
            set_chair(itemid);
            set_state(Char::State::SIT);
        }
    }
}

void Player::select_projectile(int16_t slot, int32_t item_id) {
    if (!Inventory::is_selectable_projectile(item_id)
        || !Inventory::projectile_matches_weapon(item_id, get_weapontype())
        || !Inventory::projectile_usable_at_level(item_id, get_level())) {
        return;
    }

    inventory_.select_bulletslot(slot, item_id);
    recalc_stats(true);
    fn_use_item(slot, item_id);
}

void Player::draw(Layer::Id layer,
                  double viewx,
                  double viewy,
                  float alpha) const {
    if (layer == get_layer()) {
        if (is_dead()) {
            draw_death_presentation(viewx, viewy, alpha);
            return;
        }

        // The wing streaks sit behind the body, like the 影分身 silhouette does.
        draw_wings(viewx, viewy, alpha);
        draw_dash_special(viewx, viewy, alpha);
        Char::draw(viewx, viewy, alpha);
        draw_meso_guard_special(viewx, viewy, alpha);
        draw_shadow_shifter_special(viewx, viewy, alpha);
    }
}

void Player::collect_textures(std::vector<const Texture *> &textures) const {
    Char::collect_textures(textures);

    // 墓碑和变幽灵的烟雾贴图也放进地图预加载，避免第一次死亡时才现场建纹理。
    tomb_fall_animation().collect_textures(textures);
    ghost_transform_animation().collect_textures(textures);
}

void Player::begin_death_presentation() {
    // DIED 后物理不再推进；不把上一帧的插值状态收正的话，get_absolute 的 last/current 会随
    // alpha 每帧来回切，整块死亡画面（墓碑和幽灵）就会一直抖。
    phobj_.normalize();

    tomb_fall_ = tomb_fall_animation();
    tomb_fall_.reset();
    tomb_landed_ = !tomb_fall_.is_animated();
    tomb_elapsed_ms_ = 0;

    // 变成幽灵时在死亡点播 BasicEff 的 Transform 烟雾。
    ghost_transform_ = ghost_transform_animation();
    ghost_transform_.reset();
    ghost_transform_playing_ = ghost_transform_.get_total_delay() > 0;

    ghost_facing_right_ = facing_right_;
    ghost_frame_ = 0;
    ghost_frame_elapsed_ms_ = 0;
    ghost_hover_ms_ = 0;

    Sound(Sound::Name::TOMBSTONE).play();
}

void Player::update_death_presentation() {
    constexpr uint16_t dt = Constants::TIMESTEP;

    // 死态下 Player::update 不再跑 Char::update，这里单独推进表情/招架等 look 计时，
    // 这样墓碑状态下做表情会动、5 秒后也会自己收回默认表情。
    get_look().update(dt);

    if (!tomb_landed_) {
        constexpr uint16_t fall_step = dt * TOMB_FALL_SPEED;
        tomb_elapsed_ms_ = static_cast<uint16_t>(tomb_elapsed_ms_ + fall_step);

        if (tomb_fall_.update(fall_step)) {
            tomb_fall_.hold_last_frame();
            tomb_landed_ = true;
        }
    }

    if (ghost_transform_playing_ && ghost_transform_.update(dt)) {
        ghost_transform_playing_ = false;
    }

    ghost_hover_ms_ = static_cast<uint16_t>(
        (ghost_hover_ms_ + dt) % GHOST_ORBIT_PERIOD_MS);

    // 幽灵身体播 Body 里的 ghoststand 帧（只上下飘，不再左右移动）。
    const Body *body = get_look().get_body();

    if (!body) {
        return;
    }

    const auto &frames = body->ghost_frames(Body::GhostStance::STAND);

    if (frames.empty()) {
        ghost_frame_ = 0;
        ghost_frame_elapsed_ms_ = 0;
        return;
    }

    ghost_frame_ = static_cast<uint8_t>(ghost_frame_ % frames.size());
    ghost_frame_elapsed_ms_ =
        static_cast<uint16_t>(ghost_frame_elapsed_ms_ + dt);

    while (ghost_frame_elapsed_ms_ >= frames[ghost_frame_].delay) {
        ghost_frame_elapsed_ms_ = static_cast<uint16_t>(
            ghost_frame_elapsed_ms_ - frames[ghost_frame_].delay);
        ghost_frame_ = static_cast<uint8_t>((ghost_frame_ + 1) % frames.size());
    }
}

void Player::draw_death_presentation(double viewx,
                                     double viewy,
                                     float alpha) const {
    const Point<int16_t> anchor =
        phobj_.get_absolute(viewx, viewy, alpha);

    // 墓碑从上方翻滚落向死亡点：前 12 帧按缓入下落，落地后偏移归零，扬起尘烟并停在末帧。
    int16_t drop_y = 0;

    if (!tomb_landed_) {
        const uint16_t impact = tomb_impact_ms();
        const double progress =
            impact > 0
                ? std::min(1.0, static_cast<double>(tomb_elapsed_ms_)
                                    / static_cast<double>(impact))
                : 1.0;
        const double remain = 1.0 - progress;
        drop_y = static_cast<int16_t>(
            -std::lround(static_cast<double>(TOMB_DROP_HEIGHT) * remain * remain));
    }

    const Point<int16_t> tomb_pos{
        anchor.x(),
        static_cast<int16_t>(anchor.y() + drop_y + TOMB_GROUND_OFFSET_Y)
    };
    tomb_fall_.draw(DrawArgument(tomb_pos), alpha);

    // 幽灵：官方幽灵身体 + 角色自己的完整头部贴图（头发、帽子、脸），在墓碑正上方按
    // 视频里的环绕轨迹飘浮：绕一个横向 11px、纵向 9px 的小椭圆顺时针转，2 秒一圈，
    // 朝向保持死亡前最后一刻的朝向。
    const double orbit_angle =
        static_cast<double>(ghost_hover_ms_) * 2.0 * GHOST_PI
        / static_cast<double>(GHOST_ORBIT_PERIOD_MS);
    const Point<int16_t> ghost_pos{
        static_cast<int16_t>(std::lround(
            static_cast<double>(anchor.x()) + GHOST_FORWARD_OFFSET_X
            + std::cos(orbit_angle) * GHOST_ORBIT_RADIUS_X)),
        static_cast<int16_t>(std::lround(
            static_cast<double>(anchor.y()) + GHOST_HOVER_OFFSET_Y
            + std::sin(orbit_angle) * GHOST_ORBIT_RADIUS_Y))
    };
    const Body *body = get_look().get_body();

    if (body) {
        const auto &frames = body->ghost_frames(Body::GhostStance::STAND);

        if (!frames.empty()) {
            const auto frame =
                static_cast<size_t>(ghost_frame_) % frames.size();
            // 保持人物死亡前最后一刻的朝向。
            get_look().draw_ghost(ghost_pos,
                                  ghost_facing_right_,
                                  frames[frame],
                                  get_look().get_expression(),
                                  get_look().get_expression_frame(),
                                  1.0f);
        }
    }

    // 变成幽灵时在死亡点播 BasicEff 的 Transform 烟雾。
    if (ghost_transform_playing_) {
        ghost_transform_.draw(DrawArgument(anchor), alpha);
    }
}

Rectangle<int16_t> Player::get_hurt_bounds() const {
    const Range<int16_t> horizontal(phobj_.get_last_x(), phobj_.get_x());
    const Range<int16_t> vertical(phobj_.get_last_y(), phobj_.get_y());
    return { horizontal.smaller(),
             horizontal.greater(),
             static_cast<int16_t>(vertical.smaller() - 50),
             vertical.greater() };
}

#ifdef MS_DEBUG_HITBOXES
void Player::draw_debug_hurtbox(double viewx, double viewy) const {
    // Show the exact simulation sweep, not a box around the interpolated character sprite.
    const auto bounds = get_hurt_bounds();
    const Point<double> lt(bounds.left() + viewx, bounds.top() + viewy);
    const Point<double> rt(bounds.right() + viewx, bounds.top() + viewy);
    const Point<double> rb(bounds.right() + viewx, bounds.bottom() + viewy);
    const Point<double> lb(bounds.left() + viewx, bounds.bottom() + viewy);
    const Color hurt_color(0.0f, 0.85f, 1.0f, 0.95f);
    auto &graphics = GraphicsGL::get();

    // Standing still really has zero horizontal extent; keep the diagnostic as a single line.
    if (bounds.left() == bounds.right()) {
        graphics.draw_debug_line(lt, lb, hurt_color);
        return;
    }
    if (bounds.top() == bounds.bottom()) {
        graphics.draw_debug_line(lt, rt, hurt_color);
        return;
    }

    graphics.draw_debug_line(lt, rt, hurt_color);
    graphics.draw_debug_line(rt, rb, hurt_color);
    graphics.draw_debug_line(rb, lb, hurt_color);
    graphics.draw_debug_line(lb, lt, hurt_color);
}

void Player::draw_debug_rope_hit(double viewx, double viewy) const {
    // Only the box frozen at the moment a rope hit was judged, and only for the short
    // window after it - green when the climb survived, red when the hit knocked off.
    if (!debug_rope_hit_timer_ || !debug_rope_hit_box_) {
        return;
    }
    const Rectangle<int16_t> &box = *debug_rope_hit_box_;
    const Point<double> lt(box.left() + viewx, box.top() + viewy);
    const Point<double> rt(box.right() + viewx, box.top() + viewy);
    const Point<double> rb(box.right() + viewx, box.bottom() + viewy);
    const Point<double> lb(box.left() + viewx, box.bottom() + viewy);
    const Color color = debug_rope_knockback_
                            ? Color(1.0f, 0.2f, 0.2f, 0.95f)
                            : Color(0.35f, 1.0f, 0.35f, 0.95f);
    auto &graphics = GraphicsGL::get();

    graphics.draw_debug_line(lt, rt, color);
    graphics.draw_debug_line(rt, rb, color);
    graphics.draw_debug_line(rb, lb, color);
    graphics.draw_debug_line(lb, lt, color);
}
#endif

int8_t Player::update(const Physics &physics) {
    const PlayerState *pst = get_state(state_);

    climb_cooldown_.update();
    prone_cast_.update();
#ifdef MS_DEBUG_HITBOXES
    debug_rope_hit_timer_.update();
#endif

    if (is_dead()) {
        update_death_presentation();
    }

    if (pst) {
        pst->update(*this);

        if (knockback_launch_) {
            knockback_launch_ = false;
            // The tick that launches the hop is still a ground tick, so the ground damping would take
            // a quarter of the sideways speed out of it before the body is airborne. The drive is
            // exactly what that damping removes at the speed the hop leaves with, and it lasts the
            // one tick: from the next one on the body is in the air, where hforce is not even read.
            // It is added to rather than placed over hforce because the walk state may well have
            // driven this same tick, and that drive is the part of the run the blow has to cancel.
            phobj_.hforce += PhysicsParams::ground_drive(knockback_speed_);
        }

        // 轻羽鞋 lowers this fall's terminal speed; every other state keeps the archive's.
        phobj_.fall_speed_cap =
            has_buff(Buffstat::Id::WINGS) && state_ == Char::State::FALL
                ? static_cast<double>(get_buff_value(Buffstat::Id::WINGS))
                : 0.0;

        // 突进 (11006): cap the tick that would carry the dash past its target so the body
        // lands on it instead of overshooting. Capping before physics keeps the move on the
        // foothold - update_fh follows a slope at the actual x - whereas shifting x back after
        // the fact leaves y off the surface (falling through a downhill, hopping on an uphill).
        if (rushing_) {
            const double remaining = rush_target_x_ - phobj_.crnt_x();
            const bool ahead = rush_to_right_ ? remaining > 0.0 : remaining < 0.0;

            if (!ahead || phobj_.hspeed == 0.0) {
                phobj_.hspeed = 0.0;
                phobj_.clear_flag(PhysicsObject::Flag::TURN_AT_EDGES);
                rushing_ = false;
            } else {
                const double step =
                    std::abs(phobj_.hspeed) * Constants::TICK_SECONDS;

                if (step >= std::abs(remaining)) {
                    phobj_.hspeed = remaining / Constants::TICK_SECONDS;
                }
            }
        }

        physics.move_object(phobj_);

        if (backstep_after_move_) {
            backstep_after_move_ = false;
            // The whole recoil distance is covered in this one update; the speed that
            // carried it must not keep the body sliding in the ticks that follow.
            phobj_.hspeed = 0.0;
        }

        if (rushing_) {
            const bool moving_to_target =
                rush_to_right_ ? phobj_.hspeed > 0.0 : phobj_.hspeed < 0.0;
            const double remaining = rush_target_x_ - phobj_.crnt_x();
            const bool arrived = rush_to_right_ ? remaining <= RUSH_STOP_EPS
                                                : remaining >= -RUSH_STOP_EPS;

            if (!phobj_.onground || !moving_to_target || arrived) {
                // A wall, the platform edge, a knockback or the target itself ends the dash.
                // Clear the speed even when the ground was lost (an overshoot past a platform
                // end used to keep it), or the body flies on to the screen edge.
                phobj_.hspeed = 0.0;
                phobj_.clear_flag(PhysicsObject::Flag::TURN_AT_EDGES);
                rushing_ = false;
            }
        }

        // 二段跳 hands its one airborne reuse back once the feet are down again.
        if (phobj_.onground) {
            flash_jump_used_ = false;
        }

        bool aniend = Char::update(physics, get_stancespeed());

        if (aniend && attacking_) {
            attacking_ = false;
            nullstate.update_state(*this);
        } else {
            pst->update_state(*this);
        }

        update_prone_cast();
        update_battleship_board();
        update_oak_barrel_morph();

        // Finish the hidden action after this tick's movement, just like a ground cast.
        update_rope_cast();

        update_wings();
        update_dash_special();
        update_meso_guard_special();
        update_shadow_shifter_special();
    }

    uint8_t stancebyte = facing_right_ ? state_ : state_ + 1;
    Movement newmove(phobj_, stancebyte);
    bool needupdate = last_move_.hasmoved(newmove);

    if (needupdate) {
        fn_move_player(newmove);
        last_move_ = newmove;
    }

    return get_layer();
}

int8_t Player::get_integer_attackspeed() const {
    int32_t weapon_id = look_.get_equips().get_weapon();

    if (weapon_id <= 0) {
        return 0;
    }

    const WeaponData &weapon = WeaponData::get(weapon_id);

    int8_t base_speed = stats_.get_attackspeed();
    int8_t weapon_speed = weapon.get_speed();

    return base_speed + weapon_speed;
}

void Player::set_direction(bool flipped) {
    if (!attacking_ && !charging_ && !channeling_) {
        Char::set_direction(flipped);
    }
}

void Player::set_channel_id(uint8_t ch) {
    channel_id_ = ch;
}

void Player::set_state(State st) {
    // DOWN must not put a battleship rider into PRONE: its prone frames repeat stand1, and
    // switching the mount action would restart the idle cycle from frame 0.
    if (st == State::PRONE && is_riding_battleship()) {
        st = State::STAND;
    }

    // Dying drops a held charge or channel immediately; every other posture waits for the release.
    // The tombstone pose also overrides an attack in progress, so the action is cleared first
    // (otherwise set_stance would keep the swing frame) and held directions are let go.
    if (st == State::DIED) {
        attacking_ = false;
        charging_ = false;
        channeling_ = false;
        look_.clear_action();
        keys_down_.clear();

        if (state_ != State::DIED) {
            begin_death_presentation();
        }
    }

    if (!attacking_ && !charging_ && !channeling_) {
        // The server only stops item-chair recovery when it receives CANCEL_CHAIR; movement alone
        // does not clear its chair state. Map benches have no chair item and need no cancellation.
        if (state_ == State::SIT && st != State::SIT && chair_itemid_ != 0) {
            CancelChairPacket().dispatch();
        }

        Char::set_state(st);

        if (st != State::ROPE && st != State::LADDER) {
            clear_rope_cast();
        }

        if (st != State::SIT) {
            set_chair(0);
        }

        const PlayerState *pst = get_state(st);

        if (pst) {
            pst->initialize(*this);
        }
    }
}

bool Player::is_attacking() const {
    return attacking_ || charging_ || channeling_;
}

void Player::set_charging(bool charging) {
    charging_ = charging;
}

bool Player::is_charging() const {
    return charging_;
}

void Player::begin_channel(const std::string &action) {
    channeling_ = true;
    look_.set_looping_action(action);

    if (!mount_.is_drawable()) {
        look_.set_alerted(5000);
    }
}

void Player::end_channel() {
    if (!channeling_) {
        return;
    }

    channeling_ = false;
    look_.stop_looping_action();
    nullstate.update_state(*this);
}

bool Player::is_channeling() const {
    return channeling_;
}

void Player::begin_rope_cast(const SpecialMove &move) {
    if (!ladder_ || !is_climbing()
        || attacking_ || is_rope_casting() || move.is_attack()) {
        return;
    }

    // Skill actions only change the look and attacking_. Capture the exact action selected
    // for this weapon, then restore the visible rope look before any update or input runs.
    CharLook climbing_look = look_;
    move.apply_actions(*this, Attack::Type::MAGIC);
    if (attacking_) {
        rope_cast_ = std::move(look_);
        phobj_.vspeed = 0.0;
    }
    look_ = std::move(climbing_look);
    attacking_ = false;
    look_.set_alerted(5000);
}

bool Player::is_rope_casting() const {
    return rope_cast_.has_value();
}

void Player::clear_rope_cast() {
    rope_cast_.reset();
}

void Player::update_rope_cast() {
    if (!rope_cast_) {
        return;
    }

    // Match Char::update's attack animation clock, including speed changes from buffs.
    const float speed = get_real_attackspeed() * Constants::TIMESTEP;
    const uint16_t timestep = speed >= 1.0f ? static_cast<uint16_t>(speed) : 0;
    if (rope_cast_->update(timestep)) {
        clear_rope_cast();
    }
}

bool Player::can_attack() const {
    return !attacking_ && !is_rope_casting() && !is_climbing() && !is_sitting()
           && look_.get_equips().has_weapon();
}

void Player::set_bow_attack_capabilities(BowAttackCapabilities capabilities) {
    bow_attack_capabilities_ = capabilities;
}

bool Player::can_shoot_bow_in_air() const {
    return bow_attack_capabilities_.airborne;
}

SpecialMove::ForbidReason Player::can_use(const SpecialMove &move, bool ignore_prone) const {
    const Weapon::Type weapon = get_weapontype();
    const int32_t move_id = move.get_id();
    if (move.is_skill()) {
        if (SkillId::requires_battleship(move_id) && !is_riding_battleship()) {
            return SpecialMove::ForbidReason::FBR_OTHER;
        }
        if (is_riding_battleship() && !SkillId::battleship_allows(move_id)) {
            return SpecialMove::ForbidReason::FBR_OTHER;
        }
        if (SkillId::requires_transformation(move_id) && !is_transformed()) {
            return SpecialMove::ForbidReason::FBR_OTHER;
        }
        if (SkillId::requires_super_transformation(move_id) && !is_super_transformed()) {
            return SpecialMove::ForbidReason::FBR_OTHER;
        }
        if (SkillId::forbidden_during_transformation(move_id) && is_normal_transformed()) {
            return SpecialMove::ForbidReason::FBR_OTHER;
        }
        if ((move_id == SkillId::TRANSFORMATION && is_super_transformed())
            || (move_id == SkillId::SUPER_TRANSFORMATION && is_normal_transformed())) {
            // 超人变身 (5111005) and 超级变身 (5121003) cannot be cast while the other
            // form is active.
            return SpecialMove::ForbidReason::FBR_OTHER;
        }
        if (SkillId::requires_energy_charge(move_id) && !has_full_energy()) {
            return SpecialMove::ForbidReason::FBR_OTHER;
        }
    }

    if (move.is_skill() && SkillId::mage_requires_ground(move.get_id())
        && (!phobj_.onground || phobj_.vforce < 0.0)) {
        // Same jump-impulse caveat as the bow rule below; reject before MP fallback.
        return SpecialMove::ForbidReason::FBR_OTHER;
    }

    if (move.is_skill() && SkillId::bomb_requires_ground(move.get_id())
        && (!phobj_.onground || phobj_.vforce < 0.0)) {
        // 投弹攻击 drops the bomb at the feet, so it refuses an airborne cast instead of
        // leaving one hanging in the air.
        return SpecialMove::ForbidReason::FBR_OTHER;
    }

    if (move.is_skill() && SkillId::rush_requires_ground(move.get_id())
        && (!phobj_.onground || phobj_.vforce < 0.0)) {
        // 突进 (11006) only dashes along the ground, so it refuses an airborne cast.
        return SpecialMove::ForbidReason::FBR_OTHER;
    }

    if (move.is_skill() && SkillId::meso_explosion_requires_ground(move.get_id())
        && (!phobj_.onground || phobj_.vforce < 0.0)) {
        // 金钱炸弹 kneels the caster onto the floor to reach the mesos lying there.
        return SpecialMove::ForbidReason::FBR_OTHER;
    }

    if (move.is_attack()
        && (weapon == Weapon::BOW || weapon == Weapon::CROSSBOW)
        && SkillId::bow_requires_ground(move.get_id())
        && !can_shoot_bow_in_air()
        && (!phobj_.onground || phobj_.vforce < 0.0)) {
        // A jump input sets its impulse before the next physics tick clears onground.
        // Without the unlock, reject before MP fallback can produce an airborne basic shot.
        return SpecialMove::ForbidReason::FBR_OTHER;
    }

    if (!ignore_prone && move.is_skill() && state_ == Char::State::PRONE) {
        return SpecialMove::ForbidReason::FBR_OTHER;
    }

    if (move.is_attack()
        && (state_ == Char::State::LADDER || state_ == Char::State::ROPE)) {
        return SpecialMove::ForbidReason::FBR_OTHER;
    }

    if (has_cooldown(move.get_id())) {
        return SpecialMove::ForbidReason::FBR_COOLDOWN;
    }

    int32_t level = skill_book_.get_level(move.get_id());
    const Job &job = stats_.get_job();
    uint16_t hp = stats_.get_stat(MapleStat::Id::HP);
    uint16_t mp = stats_.get_stat(MapleStat::Id::MP);
    uint16_t bullets = inventory_.get_bulletcount();

    // 龙咆哮 (1311006) only goes off while HP is above 50% of its maximum.
    if (move.is_skill() && move_id == SkillId::DRAGONS_ROAR
        && static_cast<int32_t>(hp) * 2
               <= static_cast<int32_t>(stats_.get_stat(MapleStat::Id::MAXHP))) {
        return SpecialMove::ForbidReason::FBR_HPCOST;
    }

    const SpecialMove::ForbidReason reason =
        move.can_use(level, weapon, job, hp, mp, bullets);

    if (reason != SpecialMove::ForbidReason::FBR_NONE) {
        return reason;
    }

    if (move.is_skill() && is_element_amplification_job(job.get_id())) {
        const int32_t amp_level =
            skill_book_.get_level(SkillId::ELEMENT_AMPLIFICATION_FP);

        if (amp_level > 0) {
            const int32_t mpcost = SkillData::get(move_id).get_stats(level).mpcost;

            if (mpcost > 0) {
                const int32_t amp_x = SkillData::get(SkillId::ELEMENT_AMPLIFICATION_FP)
                                          .get_stats(amp_level).x;
                const int32_t effective_cost =
                    static_cast<int32_t>(mpcost * (static_cast<double>(amp_x) / 100.0));

                if (mp < effective_cost) {
                    return SpecialMove::ForbidReason::FBR_MPCOST;
                }
            }
        }
    }

    return SpecialMove::ForbidReason::FBR_NONE;
}

Attack Player::prepare_attack(int32_t skill_id, bool close) const {
    const bool skill = skill_id != 0;
    const SkillData::Stats *skillstats = skill
                                             ? &SkillData::get(skill_id).get_stats(
                                                 get_skilllevel(skill_id))
                                             : nullptr;
    const bool magic = skill && skillstats->matk != 0;
    Attack::Type attacktype;
    bool degenerate;

    if (state_ == Char::State::PRONE || close) {
        // A basic bow swing is weak; Power Knockback is a real melee skill, not a degeneration.
        degenerate = state_ == Char::State::PRONE || !skill;
        attacktype = Attack::Type::CLOSE;
    } else if (magic) {
        // Magic Claw has no ball or explicit lt/rb. A non-staff weapon must not turn it
        // into CLOSE and let the weapon afterimage replace the default magic reach.
        attacktype = Attack::Type::MAGIC;
        degenerate = false;
    } else if (skill && SkillId::needs_no_ammo(skill_id)) {
        // 挑衅 is a ranged strike whose projectile is the skill's own show-card. With no
        // throwing stars in the inventory it must stay RANGED instead of degenerating into
        // a weak weapon swing; Skill::apply_stats supplies the skill ball for the visual.
        attacktype = Attack::Type::RANGED;
        degenerate = false;
    } else if (skill
               && (skill_id == SkillId::SHADOW_WEB
                   || SkillId::is_ninja_storm(skill_id))) {
        // 暗影之网 (action swingO1) and 忍者冲击 (action ninjastorm) are close-range casts
        // whose lt/rb box decides the victims; they throw no star, so they stay melee attacks
        // even with a claw equipped.
        attacktype = Attack::Type::CLOSE;
        degenerate = false;
    } else {
        Weapon::Type weapontype;
        weapontype = get_weapontype();

        switch (weapontype) {
            case Weapon::Type::BOW:
            case Weapon::Type::CROSSBOW:
            case Weapon::Type::CLAW:
            case Weapon::Type::GUN:
                degenerate = !inventory_.has_projectile();
                attacktype =
                    degenerate ? Attack::Type::CLOSE : Attack::Type::RANGED;
                break;
            case Weapon::Type::WAND:
            case Weapon::Type::STAFF:
                degenerate = !skill;
                attacktype =
                    degenerate ? Attack::Type::CLOSE : Attack::Type::MAGIC;
                break;
            default:
                attacktype = Attack::Type::CLOSE;
                degenerate = false;
                break;
        }
    }

    Attack attack;
    attack.type = attacktype;
    attack.mindamage = stats_.get_mindamage();
    attack.maxdamage = stats_.get_maxdamage();

    if (magic) {
        // Magic skills roll off total MATK and INT scaled by the skill's WZ mad, matching the
        // server's magic calcDmgMax. WZ mastery (1..10) maps to the tooltip's 15%..60% min share,
        // the same compact scale the weapon mastery passives use.
        const int32_t totalmagic = stats_.get_total(EquipStat::Id::MAGIC);
        const int32_t totalint = stats_.get_total(EquipStat::Id::INT);
        int64_t base_magic = static_cast<int64_t>(
            std::ceil((totalmagic * std::ceil(totalmagic / 1000.0) + totalmagic) / 30.0)
            + std::ceil(totalint / 200.0));

        if (is_element_amplification_job(stats_.get_job().get_id())) {
            const int32_t amp_level =
                skill_book_.get_level(SkillId::ELEMENT_AMPLIFICATION_FP);

            if (amp_level > 0) {
                const int32_t amp_y = SkillData::get(SkillId::ELEMENT_AMPLIFICATION_FP)
                                          .get_stats(amp_level).y;
                base_magic = base_magic * amp_y / 100;
            }
        }

        const double maxdamage = static_cast<double>(base_magic) * skillstats->matk;
        const float mastery = (static_cast<float>(skillstats->mastery) + 2.0f) * 0.05f;
        attack.maxdamage = maxdamage;
        attack.mindamage = static_cast<int32_t>(maxdamage * mastery);
    } else if (degenerate) {
        attack.mindamage /= 10;
        attack.maxdamage /= 10;
    }

    attack.critical = stats_.get_critical();
    attack.critdamage = stats_.get_critdamage();
    attack.ignoredef = stats_.get_ignoredef();
    attack.accuracy = stats_.get_total(EquipStat::Id::ACC);
    attack.playerlevel = stats_.get_stat(MapleStat::Id::LEVEL);
    attack.range = stats_.get_range();
    if (attacktype == Attack::Type::RANGED) {
        // Default shots are defined relative to the physical feet, not the muzzle.
        // Skills with their own lt/rb still replace this rectangle in apply_stats.
        const Rectangle<int16_t> ranged(Constants::DEFAULT_RANGED_LT,
                                         Constants::DEFAULT_RANGED_RB);
        // 远程箭/鹰眼 buy extra bow/claw flight distance per level; the shared helper
        // reads the pixel gain straight out of Skill.wz for both plain shots and skills.
        const int16_t extra = Skill::ranged_range_bonus(*this);
        attack.range = Rectangle<int16_t>(static_cast<int16_t>(ranged.left() - extra),
                                          ranged.right(),
                                          ranged.top(),
                                          ranged.bottom());
    }
    attack.bullet = attacktype == Attack::Type::RANGED ? inventory_.get_bulletid() : 0;
    if (attacktype == Attack::Type::CLOSE) {
        // A swing pushes with the weapon's own strength: the key lives in the weapon's img, and
        // only bow and crossbow files carry it, so every other weapon stays at the base flinch.
        int32_t swung = look_.get_equips().get_weapon();

        if (swung > 0) {
            attack.knockback = WeaponData::get(swung).get_knockback();
        }
    }
    attack.origin = get_attack_origin();
    attack.toleft = !facing_right_;
    attack.speed = get_integer_attackspeed();

    return attack;
}

void Player::rush(int32_t distance_px) {
    if (!phobj_.onground || distance_px <= 0) {
        return;
    }

    uint16_t delay = get_attackdelay(1);

    if (delay == 0) {
        return;
    }

    rush_target_x_ = phobj_.crnt_x() + (facing_right_ ? distance_px : -distance_px);
    rush_to_right_ = facing_right_;
    phobj_.movexuntil(rush_target_x_, delay);
    phobj_.set_flag(PhysicsObject::Flag::TURN_AT_EDGES);
    rushing_ = true;
}

void Player::assaulter_blink(Point<int16_t> destination) {
    const FootholdTree &fht = Stage::get().get_physics().get_fht();
    const Range<int16_t> walls = fht.get_walls();
    const int16_t dest_x = static_cast<int16_t>(std::clamp(
        static_cast<int32_t>(destination.x()),
        static_cast<int32_t>(walls.first()),
        static_cast<int32_t>(walls.second())));
    double dest_y = destination.y();
    const uint16_t ground_fhid = fht.get_fhid_below(dest_x, dest_y);
    bool grounded = false;

    if (ground_fhid) {
        const double surface = fht.get_foothold(ground_fhid).ground_below(dest_x);

        if (std::abs(surface - dest_y) <= 8.0) {
            dest_y = surface - 1.0;
            grounded = true;
        }
    }

    set_position(dest_x, static_cast<int16_t>(std::lround(dest_y)));
    phobj_.hspeed = 0.0;

    if (rushing_) {
        rushing_ = false;
        phobj_.clear_flag(PhysicsObject::Flag::TURN_AT_EDGES);
    }

    if (grounded) {
        phobj_.vspeed = 0.0;
        phobj_.onground = true;
        phobj_.fhid = ground_fhid;
        phobj_.fhlayer = fht.get_foothold(ground_fhid).layer();
    } else {
        phobj_.onground = false;
        phobj_.fhid = ground_fhid;
    }
}

void Player::backstep(int32_t distance_px) {
    if (distance_px <= 0) {
        return;
    }

    // One tick carries the whole distance, matching the single-frame backward step of the
    // reference client. movexuntil feeds the ground integrator, so walls stop the body and
    // TURN_AT_EDGES keeps it on its platform instead of sliding off the end.
    const double targetx = phobj_.crnt_x()
        + (facing_right_ ? -distance_px : distance_px);
    phobj_.movexuntil(targetx, Constants::TIMESTEP);

    if (phobj_.onground) {
        phobj_.set_flag(PhysicsObject::Flag::TURN_AT_EDGES);
    }

    // movexuntil only sets the speed for this tick; clear it after the move so the body
    // stops at the destination instead of sliding on with the same velocity.
    backstep_after_move_ = true;
}

void Player::recoil(int32_t distance_px) {
    if (distance_px <= 0 || state_ == Char::State::DIED) {
        return;
    }

    // Same hop a blow lands, opposite the facing direction: the WZ `range` is the ground
    // covered, the hop height fixes the airtime against this map's gravity, and the
    // sideways speed is the distance over that airtime so the two stay independent.
    const double gravity = PhysicsParams::gravity();
    const double rise = std::sqrt(2.0 * gravity * Constants::RECOIL_SHOT_HOP_HEIGHT);
    const double airtime = 2.0 * rise / gravity;
    const double shove = distance_px / airtime * (facing_right_ ? -1.0 : 1.0);

    if (rushing_) {
        rushing_ = false;
        phobj_.clear_flag(PhysicsObject::Flag::TURN_AT_EDGES);
    }

    // Replace a running speed instead of adding to it: the distance is the skill level's,
    // not a function of how fast the character happened to be moving when the shot went off.
    phobj_.hspeed = shove;

    if (phobj_.onground) {
        // The take-off tick is still a ground tick, where the ground friction and a held
        // walk key's clamp would eat the launch speed; ground_drive offsets that one tick.
        knockback_speed_ = shove;
        knockback_launch_ = true;
        phobj_.vforce -= rise / Constants::TICK_SECONDS;
    } else if (phobj_.is_ground_type()) {
        // Cast mid-air: kick slightly upward on top of the sideways shove so the recoil
        // reads as a diagonal leap instead of a straight drop. A faster rise is left alone.
        phobj_.vspeed = std::min(phobj_.vspeed,
                                 -rise * Constants::RECOIL_SHOT_AIR_RISE_SCALE);
    }
}

bool Player::can_flash_jump() const {
    // Airborne on the ground engines only; water and floating maps keep their own movement.
    return phobj_.is_ground_type() && !phobj_.onground && !flash_jump_used_;
}

void Player::flash_jump(int32_t distance_px) {
    flash_jump_used_ = true;

    // The WZ `x` is the ground one leap covers when it starts at the top of a jump. The
    // speed that covers it is that distance over the airtime the rise buys under this
    // map's gravity, so the img figure alone decides how far the leap reaches.
    const double gravity = PhysicsParams::gravity();
    const double airtime =
        gravity > 0.0 ? 2.0 * Constants::FLASH_JUMP_RISE / gravity : 0.0;

    if (distance_px > 0 && airtime > 0.0) {
        const double speed = static_cast<double>(distance_px) / airtime;
        phobj_.hspeed = facing_right_ ? speed : -speed;
    }

    // A rise already faster than this leap keeps its momentum; a fall is reset into the leap.
    phobj_.vspeed = std::min(phobj_.vspeed, -Constants::FLASH_JUMP_RISE);
}

bool Player::is_invincible() const {
    if (state_ == Char::State::DIED) {
        return true;
    }

    if (has_buff(Buffstat::Id::DARKSIGHT)) {
        return true;
    }

    return Char::is_invincible();
}

int32_t Player::get_hit_invincible_ms() const {
    return static_cast<int32_t>(
        std::lround(Char::get_hit_invincible_ms() * stats_.get_shelter()));
}

MobAttackResult Player::damage(const MobAttack &attack) {
    int32_t damage;
    if (attack.type == Attack::Type::MAGIC) {
        const int32_t matk = attack.matk > 0 ? attack.matk : attack.watk;
        damage = stats_.calculate_magic_damage(matk);
    } else {
        damage = stats_.calculate_damage(attack.watk);
    }

    // v0.83 physical dodge: the panel's total avoid is reduced by half the level gap when the
    // mob outlevels the player, and the dodge rate is avoid / (4.5 * mob accuracy). Thieves are
    // capped to 5%-95%, everyone else to 2%-80%. Terrain traps are not attacks and never miss.
    //
    // While a knockback-resistance buff (Stance / 稳如泰山) is up the avoid roll is off: the
    // attribute's only effect is the no-knockback roll below, so a blow inside it always lands
    // its damage instead of turning into a MISS. Without the buff the v0.83 dodge is unchanged.
    if (!attack.trap && stats_.get_stance() <= 0.0f) {
        int32_t avoid = stats_.get_total(EquipStat::Id::AVOID);
        const int32_t playerlevel = stats_.get_stat(MapleStat::Id::LEVEL);

        if (playerlevel < attack.level) {
            avoid = std::max(0, avoid - (attack.level - playerlevel) / 2);
        }

        if (attack.accuracy > 0) {
            const bool thief = stats_.get_stat(MapleStat::Id::JOB) / 100 == 4;
            const float min_dodge = thief ? 0.05f : 0.02f;
            const float max_dodge = thief ? 0.95f : 0.80f;
            float dodge = static_cast<float>(avoid)
                          / (4.5f * static_cast<float>(attack.accuracy));
            dodge = std::min(max_dodge, std::max(min_dodge, dodge));

            if (randomizer_.below(dodge)) {
                damage = 0;
            }
        }
    }

    // 假动作 (40002): passive chance to sidestep an attack outright. The level's prop is the
    // percentage (30 at max level), and a successful roll joins the avoid dodge above: the hit
    // turns into a MISS with no damage, knockback or hit reaction, and the skill's `special`
    // substitution-log animation plays in the character's place.
    bool shifter_dodged = false;

    if (damage > 0 && !attack.trap) {
        const int32_t shifter_level = skill_book_.get_level(SkillId::SHADOW_SHIFTER);

        if (shifter_level > 0) {
            img::node src = img::wz::skill["4.img"]["skill"]["40002"]["level"]
                                          [std::to_string(shifter_level)];
            const float prop =
                static_cast<float>(src["prop"].get_integer(0)) / 100.0f;

            if (prop > 0.0f && randomizer_.below(prop)) {
                damage = 0;
                shifter_dodged = true;
                play_shadow_shifter_special();
            }
        }
    }

    // The substitution log replaces the MISS glyph: the dodge is already shown by the effect.
    if (shifter_dodged) {
        show_dodge();
    } else {
        show_damage(damage);
    }

    if (damage > 0 && has_buff(Buffstat::Id::MESOGUARD)
        && !has_buff(Buffstat::Id::MAGIC_GUARD)
        && inventory_.get_meso() > 0) {
        if (!meso_guard_special_loaded_) {
            meso_guard_special_ = Animation(
                img::wz::skill["421.img"]["skill"]["4211005"]["special"]);
            meso_guard_special_loaded_ = true;
        }
        meso_guard_special_.reset();
        meso_guard_special_playing_ = true;
    }

    bool fromleft = attack.origin.x() > phobj_.get_x();

    bool missed = damage <= 0;
    bool immovable = state_ == Char::State::DIED;
    bool knockback = !missed && !immovable;

    if (ladder_) {
        // Both ropes and ladders (WZ ladderRope with l = 0 or 1) share PlayerClimbState.
        // A mob's active skill attack (or terrain) always knocks the climber off; body
        // contact only knocks off an idle climb. A climber holding a vertical direction
        // rides through the touch, however hard the hit. The test is the held key, not the
        // instantaneous vertical speed: the climb state zeroes that speed while casting a
        // buff on the rope, at a dead-end top, on the frame a climb is grabbed, and whenever
        // the stick briefly resolves UP/DOWN to a horizontal direction.
        //
        // Ladders used to fall through to the stance roll here. With no STANCE buff the
        // stat is 0 and Randomizer::above(0) is true on essentially every hit, so a
        // ladder-only map such as 100010000 knocked the climber off 100% of the time.
        knockback = knockback
                    && (attack.trap || attack.skill || !is_active_climb());
    } else {
        // Keep the existing stance chance for ground movement.
        knockback = knockback && randomizer_.above(stats_.get_stance());
    }

#ifdef MS_DEBUG_HITBOXES
    if (ladder_) {
        // Freeze the exact swept body this rope decision was made on, for the short window
        // after the hit: green when the climb survives, red when the hit knocks off. Drawn
        // only at the moment a hit is actually judged, never as a standing overlay.
        debug_rope_hit_box_ = get_hurt_bounds();
        debug_rope_knockback_ = knockback;
        debug_rope_hit_timer_.set_for(Constants::ROPE_HIT_DEBUG_BOX_MS);
    }
#endif

    if (knockback) {
        if (ladder_) {
            // The grab cooldown prevents a held up key from undoing the knock-off next frame.
            const Ladder *was_on = &ladder_->get();
            set_state(Char::State::FALL);
            set_ladder({});
            set_climb_cooldown(was_on);
        }
        // The hop is the two figures in Constants - how high, how far back - and its speeds are worked
        // out from them against the gravity this map is using: the lift is whatever speed comes back
        // down to that height, the airtime is twice that speed over gravity, and the sideways speed is
        // the distance divided by the airtime. That is what keeps the two knobs independent, since a
        // higher hop is a longer flight and a fixed distance would else be covered at a new speed.
        const double gravity = PhysicsParams::gravity();
        const double rise
            = std::sqrt(2.0 * gravity * Constants::PLAYER_KNOCKBACK_HEIGHT);
        const double airtime = 2.0 * rise / gravity;
        const double shove
            = Constants::PLAYER_KNOCKBACK_DISTANCE / airtime * (fromleft ? -1.0 : 1.0);

        if (rushing_) {
            // Being struck ends the 突进 dash before the shove is computed: the dash speed is
            // thousands of px/s, and carrying it into the knockback flew the body across the
            // screen. Its edge flag must not clip the hop either.
            rushing_ = false;
            phobj_.clear_flag(PhysicsObject::Flag::TURN_AT_EDGES);
            phobj_.hspeed = 0.0;
        }

        // The shove is added to the speed the character is already going at rather than put in its
        // place, so running into a blow and standing there for it are two different hops: struck from
        // the far side, part of the run is spent against the shove and the body goes back a shorter
        // way than the distance asks; struck from behind, it rides both and goes further.
        knockback_speed_ = phobj_.hspeed + shove;
        knockback_launch_ = true;
        phobj_.hspeed = knockback_speed_;

        // The lift goes in through vforce, which is the one channel the ground branch of move_normal
        // listens to, and it is spent by the single tick that follows - so the force that buys a rise
        // of that speed in one tick is the speed over the length of the tick.
        phobj_.vforce -= rise / Constants::TICK_SECONDS;
    }

    uint8_t direction = fromleft ? 0 : 1;

    return { attack, damage, direction };
}

void Player::give_buff(Buff buff) {
    if (is_stackable_buffstat(buff.stat)) {
        bool replaced = false;
        for (Buff &existing : buffs_) {
            if (existing.stat == buff.stat && existing.skillid == buff.skillid) {
                existing = buff;
                replaced = true;
                break;
            }
        }
        if (!replaced) {
            buffs_.push_back(buff);
        }
    } else {
        buffs_.erase(std::remove_if(buffs_.begin(),
                                    buffs_.end(),
                                    [&](const Buff &existing) {
                                        return existing.stat == buff.stat;
                                    }),
                     buffs_.end());
        buffs_.push_back(buff);
    }

    if (buff.stat == Buffstat::Id::ENERGY_CHARGE) {
        set_energy_charge(buff.value);
        return;
    }

    if (buff.stat == Buffstat::Id::COMBO
        && buff.skillid == SkillId::COMBO) {
        set_combo_orbs(buff.value > 1 ? buff.value - 1 : 0);
    }

    if (buff.stat == Buffstat::Id::MONSTER_RIDING) {
        if (buff.skillid == SkillId::BATTLE_SHIP_ITEM
            && battleship_board_delay_ > 0) {
            // The server's riding buff arrived while the summon effect is still playing;
            // hold the ship until the effect reaches its ship frame.
            battleship_board_pending_ = true;
            return;
        }
        set_mount(buff.skillid);
        return;
    }

    if (buff.stat == Buffstat::Id::SHADOWPARTNER) {
        set_shadow_partner(buff.value > 0);
    }

    if (buff.stat == Buffstat::Id::MORPH) {
        if (buff.skillid == SkillId::OAK_BARREL && buff.value > 0
            && oak_barrel_morph_delay_ > 0) {
            oak_barrel_morph_pending_ = buff.value;
        } else {
            oak_barrel_morph_pending_ = 0;
            set_morph(buff.value,
                      buff.skillid == SkillId::OAK_BARREL
                          ? OAK_BARREL_MORPH_START_FRAME
                          : 0);
        }
    }

    if (buff.stat == Buffstat::Id::DARKSIGHT
        && buff.skillid == SkillId::DARK_SIGHT) {
        set_stealth(buff.value > 0);
    }
}

int32_t Player::cancel_buff(Buffstat::Id stat) {
    int32_t skillid = 0;
    bool found = false;
    for (size_t i = 0; i < buffs_.size();) {
        if (buffs_[i].stat == stat) {
            if (!found) {
                skillid = buffs_[i].skillid;
                found = true;
            }
            buffs_.erase(buffs_.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            i++;
        }
    }

    if (stat == Buffstat::Id::ENERGY_CHARGE) {
        clear_energy_charge();
        return skillid;
    }

    if (stat == Buffstat::Id::COMBO && skillid == SkillId::COMBO) {
        clear_combo_orbs();
    }

    if (stat == Buffstat::Id::MONSTER_RIDING) {
        battleship_board_delay_ = 0;
        battleship_board_pending_ = false;
        dismiss_mount();
        cooldowns_.erase(5221999);
        return skillid;
    }

    remove_recurring_effect();

    if (stat == Buffstat::Id::SHADOWPARTNER) {
        set_shadow_partner(false);
    }

    if (stat == Buffstat::Id::MORPH) {
        set_morph(0);
        oak_barrel_morph_delay_ = 0;
        oak_barrel_morph_pending_ = 0;
        oak_barrel_tail_ms_ = 0;
        if (skillid == SkillId::OAK_BARREL) {
            show_attack_effect(oak_barrel_affected_animation(), 0);
        }
    }

    if (stat == Buffstat::Id::DARKSIGHT && skillid == SkillId::DARK_SIGHT) {
        set_stealth(false);
    }

    return skillid;
}

void Player::clear_buffs() {
    buffs_ = {};
    battleship_board_delay_ = 0;
    battleship_board_pending_ = false;
    clear_mount();
    cooldowns_.erase(5221999);
    remove_recurring_effect();
    remove_magnet_effect();
    clear_combo_orbs();
    // Map transitions drop the clone outright: a ghost fading in on the new field reads as a bug.
    set_shadow_partner(false, false);
    set_stealth(false, false);
    set_morph(0);
    oak_barrel_morph_delay_ = 0;
    oak_barrel_morph_pending_ = 0;
    oak_barrel_tail_ms_ = 0;

    if (wings_loop_channel_ != 0) {
        Sound::stop_channel(wings_loop_channel_);
        wings_loop_channel_ = 0;
    }

    wings_airborne_ = false;
    wings_finish_playing_ = false;
    dash_special_walking_ = false;
}

bool Player::has_buff(Buffstat::Id stat) const {
    for (const Buff &buff : buffs_) {
        if (buff.stat == stat && buff.value > 0) {
            return true;
        }
    }
    return false;
}

const Buff *Player::find_buff(Buffstat::Id stat) const {
    for (const Buff &buff : buffs_) {
        if (buff.stat == stat) {
            return &buff;
        }
    }
    return nullptr;
}

bool Player::has_soul_arrow() const {
    const Buff *buff = find_buff(Buffstat::Id::SOULARROW);
    return buff != nullptr && buff->value > 0
           && buff->skillid == SkillId::SOUL_ARROW;
}

bool Player::is_transformed() const {
    const Buff *morph = find_buff(Buffstat::Id::MORPH);
    return morph != nullptr && morph->value > 0
           && (morph->skillid == SkillId::TRANSFORMATION
               || morph->skillid == SkillId::SUPER_TRANSFORMATION);
}

bool Player::is_super_transformed() const {
    const Buff *morph = find_buff(Buffstat::Id::MORPH);
    return morph != nullptr && morph->value > 0
           && morph->skillid == SkillId::SUPER_TRANSFORMATION;
}

bool Player::is_normal_transformed() const {
    const Buff *morph = find_buff(Buffstat::Id::MORPH);
    return morph != nullptr && morph->value > 0
           && morph->skillid == SkillId::TRANSFORMATION;
}

bool Player::is_riding_battleship() const {
    return has_mount() && get_mount().get_itemid() == SkillId::BATTLE_SHIP_ITEM;
}

void Player::begin_battleship_summon() {
    // The effect layer plays the skill's `effect` frames at the caster's attack-speed rate;
    // the rider boards once frame 5 has played, so sum frames 0..5 of its WZ delays.
    img::node effect =
        img::wz::skill["522.img"]["skill"]["5221006"]["effect"];
    uint16_t effect_ms = 0;
    for (int frame = 0; frame <= 5; ++frame) {
        int64_t delay =
            effect[std::to_string(frame)]["delay"].get_integer(0);
        effect_ms += static_cast<uint16_t>(delay > 0 ? delay : 100);
    }

    battleship_board_delay_ = effect_ms;
    battleship_board_speed_ = get_real_attackspeed();
    battleship_board_pending_ = false;
}

void Player::update_battleship_board() {
    if (battleship_board_delay_ == 0) {
        return;
    }

    const uint16_t step = static_cast<uint16_t>(
        Constants::TIMESTEP * battleship_board_speed_);

    if (step < battleship_board_delay_) {
        battleship_board_delay_ -= step;
        return;
    }

    battleship_board_delay_ = 0;
    if (battleship_board_pending_) {
        battleship_board_pending_ = false;
        set_mount(SkillId::BATTLE_SHIP_ITEM, true);
    }
}

void Player::begin_oak_barrel_morph() {
    oak_barrel_morph_delay_ = oak_barrel_effect_ms();
    oak_barrel_morph_speed_ = get_real_attackspeed();
    oak_barrel_morph_pending_ = 0;
    oak_barrel_tail_ms_ = 0;
}

void Player::update_oak_barrel_morph() {
    if (oak_barrel_morph_delay_ > 0) {
        const uint16_t step = static_cast<uint16_t>(
            Constants::TIMESTEP * oak_barrel_morph_speed_);

        if (step < oak_barrel_morph_delay_) {
            oak_barrel_morph_delay_ -= step;
            return;
        }

        oak_barrel_morph_delay_ = 0;
        if (oak_barrel_morph_pending_ != 0) {
            set_morph(oak_barrel_morph_pending_, OAK_BARREL_MORPH_START_FRAME);
            set_morph_paused(true);
            oak_barrel_morph_pending_ = 0;
            oak_barrel_tail_ms_ = oak_barrel_tail_total_ms();
            set_morph_offset(oak_barrel_tail_offset(0));
        }
        return;
    }

    if (oak_barrel_tail_ms_ == 0) {
        return;
    }

    const uint16_t step = static_cast<uint16_t>(
        Constants::TIMESTEP * oak_barrel_morph_speed_);

    if (step < oak_barrel_tail_ms_) {
        oak_barrel_tail_ms_ -= step;
        const uint16_t elapsed = static_cast<uint16_t>(
            oak_barrel_tail_total_ms() - oak_barrel_tail_ms_);
        set_morph_offset(oak_barrel_tail_offset(elapsed));
        return;
    }

    oak_barrel_tail_ms_ = 0;
    set_morph_offset(0);
    set_morph_paused(false);
}

int32_t Player::get_battleship_hp() const {
    auto iter = cooldowns_.find(5221999);
    return iter == cooldowns_.end() ? 0 : iter->second.seconds;
}

int32_t Player::get_battleship_max_hp() const {
    const int32_t skill_level = skill_book_.get_level(SkillId::BATTLE_SHIP);
    if (skill_level <= 0) {
        return 0;
    }
    const int32_t extra = std::max<int32_t>(0, static_cast<int32_t>(get_level()) - 120);
    return 400 * skill_level + extra * 200;
}

int16_t Player::get_buff_value(Buffstat::Id stat) const {
    const Buff *buff = find_buff(stat);
    return buff != nullptr ? buff->value : 0;
}

void Player::change_skill(int32_t skill_id,
                          int32_t skill_level,
                          int32_t masterlevel,
                          int64_t expiration) {
    int32_t old_level = skill_book_.get_level(skill_id);
    skill_book_.set_skill(skill_id, skill_level, masterlevel, expiration);

    if (old_level != skill_level) {
        recalc_stats(false);
    }
}

void Player::add_cooldown(int32_t skill_id, int32_t seconds) {
    if (seconds <= 0) {
        cooldowns_.erase(skill_id);
    } else {
        cooldowns_[skill_id] = { seconds, CooldownClock::now() };
    }
}

bool Player::has_cooldown(int32_t skill_id) const {
    auto iter = cooldowns_.find(skill_id);

    if (iter == cooldowns_.end()) {
        return false;
    }

    return iter->second.seconds > 0;
}

float Player::get_cooldown_scale(int32_t skill_id) const {
    // This packet value is battleshipHp, not a duration; keep its server flag.
    if (skill_id == 5221999) {
        return 0.0f;
    }

    auto iter = cooldowns_.find(skill_id);

    if (iter == cooldowns_.end()) {
        return 0.0f;
    }

    const Cooldown &cooldown = iter->second;
    const double elapsed =
        std::chrono::duration<double>(CooldownClock::now() - cooldown.started)
            .count();

    // Local display expiry must not clear the server's skill-use flag.
    return static_cast<float>(
        std::clamp(1.0 - elapsed / cooldown.seconds, 0.0, 1.0));
}

void Player::clear_cooldowns() {
    cooldowns_.clear();
}

void Player::change_level(uint16_t level) {
    uint16_t oldlevel = get_level();

    if (level > oldlevel) {
        Sound(Sound::Name::LEVEL_UP).play();
        show_effect_id(CharEffect::Id::LEVEL_UP);
    }

    stats_.set_stat(MapleStat::Id::LEVEL, level);

    // The projectile slot is level-gated, so reaching a throwing star's reqLevel has to re-pick it;
    // otherwise the slot stays stale until the next equip or inventory change.
    inventory_.recalc_stats(get_weapontype(), level);
}

uint16_t Player::get_level() const {
    return stats_.get_stat(MapleStat::Id::LEVEL);
}

int32_t Player::get_skilllevel(int32_t skillid) const {
    return skill_book_.get_level(skillid);
}

uint8_t Player::get_world_id() const {
    return wid_;
}

uint8_t Player::get_channel_id() const {
    return channel_id_;
}

void Player::change_job(uint16_t jobid) {
    Sound(Sound::Name::JOB_CHANGE).play(0.5f);
    show_effect_id(CharEffect::Id::JOB_CHANGE);
    stats_.change_job(jobid);
}

void Player::set_seat(std::optional<std::reference_wrapper<const Seat>> seat) {
    if (seat) {
        set_position(seat->get().getpos());
        set_state(Char::State::SIT);
    }
}

void Player::set_ladder(
    std::optional<std::reference_wrapper<const Ladder>> ldr) {
    clear_rope_cast();
    ladder_ = ldr;

    if (ladder_) {
        // A rope holds the body up, so grabbing it ends whatever airborne episode was in
        // progress: leaping off starts a fresh one and 二段跳 is available again. Without
        // this the one-per-flight flag set before the grab stayed spent until the next
        // ground contact, locking the leap-off double jump until the body landed.
        flash_jump_used_ = false;
        leap_exclusion_ = nullptr;
        phobj_.set_x(ldr->get().get_x());
        phobj_.hspeed = 0.0;
        phobj_.vspeed = 0.0;
        phobj_.fhlayer = 7;
        // A rope is always climbed facing the same way. The stance art is not symmetric about the
        // navel, so whichever way the character happens to have been looking when it jumped on
        // decides whether its body sits a pixel left or a pixel right of the rope - arriving from
        // the left and from the right then look like two different ropes. Leaping off still turns
        // the character towards the leap, which is the only place the facing matters here.
        set_direction(true);
        set_state(ldr->get().is_ladder() ? Char::State::LADDER
                                         : Char::State::ROPE);
    }
}

void Player::set_climb_cooldown(const Ladder *exclude) {
    climb_cooldown_.set_for(Constants::CLIMB_COOLDOWN_MS);
    leap_exclusion_ = exclude;
}

bool Player::can_climb(const Ladder *ladder) const {
    // Riding a mount up a rope or ladder needs that mount's own climbing artwork. A mount
    // archive without the matching action (e.g. the battleship 01932000, which has neither
    // ladder nor rope) stays on the ground instead of sliding up in a standing pose.
    if (ladder && has_mount()) {
        const Mount &mount = get_mount();
        const bool artwork =
            ladder->is_ladder() ? mount.has_action("ladder")
                                : mount.has_action("rope");
        if (!artwork) {
            return false;
        }
    }

    if (!climb_cooldown_) {
        return true;
    }
    return ladder != leap_exclusion_;
}

bool Player::is_prone() const {
    return state_ == Char::State::PRONE;
}

void Player::begin_prone_cast(int32_t millis) {
    if (millis > 0) {
        prone_cast_.set_for(millis);
    }
}

bool Player::is_prone_cast() const {
    return static_cast<bool>(prone_cast_);
}

void Player::update_prone_cast() {
    // The cast action itself already shows the prone pose; the state only takes over once
    // the attack releases the look, so this waits for that frame.
    if (attacking_ || charging_) {
        return;
    }

    if (prone_cast_) {
        if (state_ == Char::State::STAND || state_ == Char::State::WALK) {
            prone_cast_forced_ = true;
            set_state(Char::State::PRONE);
        }
        return;
    }

    if (prone_cast_forced_) {
        prone_cast_forced_ = false;

        if (state_ == Char::State::PRONE) {
            set_state(Char::State::STAND);
        }
    }
}

void Player::update_wings() {
    const bool active = has_buff(Buffstat::Id::WINGS);

    if (!active) {
        if (wings_loop_channel_ != 0) {
            Sound::stop_channel(wings_loop_channel_);
            wings_loop_channel_ = 0;
        }
        wings_airborne_ = false;
        wings_finish_playing_ = false;
        return;
    }

    if (!wings_loaded_) {
        const img::node src =
            img::wz::skill["520.img"]["skill"]["5201005"];
        wings_special_ = Animation(src["special"]);
        wings_finish_ = Animation(src["finish"]);
        wings_loaded_ = true;
    }

    if (!wings_sound_loaded_) {
        wings_loop_sound_ =
            Sound(img::wz::sound["Skill.img"]["5201005"]["Loop"]);
        wings_sound_loaded_ = true;
    }

    const bool airborne = state_ == Char::State::FALL;

    if (airborne) {
        if (!wings_airborne_) {
            wings_special_.reset();
            wings_finish_playing_ = false;
        }
        wings_special_.update(Constants::TIMESTEP);

        // The 0.75 s Loop sample has to repeat for the whole glide.
        if (wings_loop_channel_ == 0) {
            wings_loop_channel_ = wings_loop_sound_.play_loop();
        }
    } else {
        if (wings_airborne_) {
            // Touch-down frame: the one-shot finish run takes over from the looping special.
            wings_finish_.reset();
            wings_finish_playing_ = true;
        }
        if (wings_loop_channel_ != 0) {
            Sound::stop_channel(wings_loop_channel_);
            wings_loop_channel_ = 0;
        }
    }

    if (wings_finish_playing_ && wings_finish_.update(Constants::TIMESTEP)) {
        wings_finish_playing_ = false;
    }

    wings_airborne_ = airborne;
}

void Player::draw_wings(double viewx, double viewy, float alpha) const {
    if (!wings_loaded_ || !has_buff(Buffstat::Id::WINGS)) {
        return;
    }

    const Point<int16_t> absp = phobj_.get_absolute(viewx, viewy, alpha);
    const DrawArgument args(absp, facing_right_);

    if (state_ == Char::State::FALL) {
        wings_special_.draw(args, alpha);
    } else if (wings_finish_playing_) {
        wings_finish_.draw(args, alpha);
    }
}

void Player::update_dash_special() {
    const bool walking =
        has_buff(Buffstat::Id::DASH) && state_ == Char::State::WALK;

    if (!walking) {
        dash_special_walking_ = false;
        return;
    }

    if (!dash_special_loaded_) {
        dash_special_ = Animation(
            img::wz::skill["500.img"]["skill"]["5001005"]["special"]);
        dash_special_loaded_ = true;
    }

    if (!dash_special_walking_) {
        dash_special_.reset();
    }

    dash_special_.update(Constants::TIMESTEP);
    dash_special_walking_ = true;
}

void Player::draw_dash_special(double viewx, double viewy, float alpha) const {
    if (!dash_special_loaded_ || !dash_special_walking_) {
        return;
    }

    const Point<int16_t> absp = phobj_.get_absolute(viewx, viewy, alpha);
    dash_special_.draw(DrawArgument(absp, facing_right_), alpha);
}

void Player::update_meso_guard_special() {
    if (!meso_guard_special_playing_) {
        return;
    }

    if (meso_guard_special_.update(Constants::TIMESTEP)) {
        meso_guard_special_playing_ = false;
    }
}

void Player::draw_meso_guard_special(double viewx,
                                     double viewy,
                                     float alpha) const {
    if (!meso_guard_special_playing_) {
        return;
    }

    const Point<int16_t> absp = phobj_.get_absolute(viewx, viewy, alpha);
    meso_guard_special_.draw(DrawArgument(absp, facing_right_), alpha);
}

void Player::play_shadow_shifter_special() {
    if (!shadow_shifter_special_loaded_) {
        shadow_shifter_special_ = Animation(
            img::wz::skill["4.img"]["skill"]["40002"]["special"]);
        shadow_shifter_sound_ =
            Sound(img::wz::sound["Skill.img"]["40002"]["Use"]);
        shadow_shifter_special_loaded_ = true;
    }

    shadow_shifter_special_.reset();
    shadow_shifter_special_playing_ = true;
    shadow_shifter_sound_.play();
}

void Player::update_shadow_shifter_special() {
    if (!shadow_shifter_special_playing_) {
        return;
    }

    if (shadow_shifter_special_.update(Constants::TIMESTEP)) {
        shadow_shifter_special_playing_ = false;
    }
}

void Player::draw_shadow_shifter_special(double viewx,
                                         double viewy,
                                         float alpha) const {
    if (!shadow_shifter_special_playing_) {
        return;
    }

    const Point<int16_t> absp = phobj_.get_absolute(viewx, viewy, alpha);
    shadow_shifter_special_.draw(DrawArgument(absp, facing_right_), alpha);
}

float Player::get_walkforce() const {
    // A constant acceleration scaled so the hard speed cap equals this character's walk speed.
    // Measured on the original PC client: 1400 px/s^2 at SPEED 100 (walkForce / 100).
    return static_cast<float>(PhysicsParams::ground_drive(get_walkspeed()));
}

float Player::get_walkspeed() const {
    if (has_mount()) {
        return PhysicsParams::walk_speed()
               * static_cast<float>(get_mount().get_speed()) / 100.0f;
    }

    const float speed =
        static_cast<float>(stats_.get_total(EquipStat::Id::SPEED));

    return PhysicsParams::walk_speed() * speed / 100;
}

float Player::get_jumpspeed() const {
    if (has_mount()) {
        return PhysicsParams::jump_speed()
               * static_cast<float>(get_mount().get_jump()) / 100.0f;
    }

    const float jump =
        static_cast<float>(stats_.get_total(EquipStat::Id::JUMP));

    // Each JUMP point adds 1% of jumpSpeed: 555 px/s at 100, 666 px/s at 120.
    return PhysicsParams::jump_speed() * jump / 100.0f;
}

float Player::get_jumpforce() const {
    return get_jumpspeed() / Constants::TICK_SECONDS;
}

float Player::get_climbspeed() const {
    const double speed = stats_.get_total(EquipStat::Id::SPEED);

    // Rope and ladder share one px/s per SPEED point, including the same +20 offset as walking.
    return static_cast<float>(speed * Constants::CLIMB_SPEED_PER_POINT);
}

float Player::get_flyforce() const {
    return PhysicsParams::fly_accel();
}

float Player::get_swimforce() const {
    return PhysicsParams::swim_accel();
}

bool Player::is_underwater() const {
    return underwater_;
}

bool Player::is_floating() const {
    return waterline_.has_value();
}

bool Player::is_key_down(KeyAction::Id action) const {
    return keys_down_.count(action) ? keys_down_.at(action) : false;
}

bool Player::is_active_climb() const {
    if (!ladder_
        || (state_ != Char::State::ROPE && state_ != Char::State::LADDER)) {
        return false;
    }

    return is_key_down(KeyAction::Id::UP)
           || is_key_down(KeyAction::Id::DOWN);
}

CharStats &Player::get_stats() {
    return stats_;
}

const CharStats &Player::get_stats() const {
    return stats_;
}

Inventory &Player::get_inventory() {
    return inventory_;
}

const Inventory &Player::get_inventory() const {
    return inventory_;
}

SkillBook &Player::get_skills() {
    return skill_book_;
}

QuestLog &Player::get_quests() {
    return quest_log_;
}

TeleportRock &Player::get_teleport_rock() {
    return teleport_rock_;
}

MonsterBook &Player::get_monsterbook() {
    return monster_book_;
}

std::optional<std::reference_wrapper<const Ladder>> Player::get_ladder() const {
    return ladder_;
}

int32_t Player::get_cid() const {
    return cid_;
}
}  // namespace ms