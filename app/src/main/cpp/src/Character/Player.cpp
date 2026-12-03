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

#include "../Audio/Audio.h"
#include "../Constants.h"
#include "../Data/SkillData.h"
#include "../Data/WeaponData.h"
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
    clear_rope_cast();
    ladder_ = {};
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

    auto passive_skills = skill_book_.collect_passives();

    for (auto &[skill_id, skill_level] : passive_skills) {
        passive_buffs_.apply_buff(stats_, skill_id, skill_level);
    }

    for (const Buff &buff : buffs_.values()) {
        active_buffs_.apply_buff(stats_, buff.stat, buff.value);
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
            fn_use_item(slot, itemid);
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

void Player::draw(Layer::Id layer,
                  double viewx,
                  double viewy,
                  float alpha) const {
    if (layer == get_layer()) {
        Char::draw(viewx, viewy, alpha);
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
#endif

int8_t Player::update(const Physics &physics) {
    const PlayerState *pst = get_state(state_);

    climb_cooldown_.update();
    teleport_interval_.update();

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

        physics.move_object(phobj_);

        bool aniend = Char::update(physics, get_stancespeed());

        if (aniend && attacking_) {
            attacking_ = false;
            nullstate.update_state(*this);
        } else {
            pst->update_state(*this);
        }

        // Finish the hidden action after this tick's movement, just like a ground cast.
        update_rope_cast();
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
    if (!attacking_) {
        Char::set_direction(flipped);
    }
}

void Player::set_channel_id(uint8_t ch) {
    channel_id_ = ch;
}

void Player::set_state(State st) {
    if (!attacking_) {
        // The server only stops item-chair recovery when it receives CANCEL_CHAIR; movement alone
        // does not clear its chair state. Map benches have no chair item and need no cancellation.
        if (state_ == State::SIT && st != State::SIT && chair_itemid_ != 0) {
            CancelChairPacket().dispatch();
        }

        Char::set_state(st);

        if (st != State::ROPE) {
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
    return attacking_;
}

void Player::begin_rope_cast(const SpecialMove &move) {
    if (!ladder_ || ladder_->get().is_ladder() || !is_climbing()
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

bool Player::can_shoot_bow_at_close_range() const {
    return bow_attack_capabilities_.close_range;
}

SpecialMove::ForbidReason Player::can_use(const SpecialMove &move, bool ignore_prone) const {
    const Weapon::Type weapon = get_weapontype();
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

    return move.can_use(level, weapon, job, hp, mp, bullets);
}

Attack Player::prepare_attack(int32_t skill_id, bool close) const {
    const bool skill = skill_id != 0;
    const bool magic = skill
                       && SkillData::get(skill_id).get_stats(get_skilllevel(skill_id)).matk != 0;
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

    if (degenerate) {
        attack.mindamage /= 10;
        attack.maxdamage /= 10;
    }

    attack.critical = stats_.get_critical();
    attack.ignoredef = stats_.get_ignoredef();
    attack.accuracy = stats_.get_total(EquipStat::Id::ACC);
    attack.playerlevel = stats_.get_stat(MapleStat::Id::LEVEL);
    attack.range = stats_.get_range();
    if (attacktype == Attack::Type::RANGED) {
        // Default shots are defined relative to the physical feet, not the muzzle.
        // Skills with their own lt/rb still replace this rectangle in apply_stats.
        const Rectangle<int16_t> ranged(Constants::DEFAULT_RANGED_LT,
                                         Constants::DEFAULT_RANGED_RB);
        int16_t extra = 0;
        Weapon::Type rangedtype = get_weapontype();
        if (rangedtype == Weapon::BOW || rangedtype == Weapon::CROSSBOW) {
            // 远程箭 buys extra bow/crossbow flight distance per level; its range stat is the
            // pixel gain straight out of Skill.wz.
            float gain = SkillData::get(SkillId::EYE_OF_AMAZON)
                             .get_stats(get_skilllevel(SkillId::EYE_OF_AMAZON)).hrange;
            extra = static_cast<int16_t>(gain * 100.0f + 0.5f);
        }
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

void Player::rush(double targetx) {
    if (phobj_.onground) {
        uint16_t delay = get_attackdelay(1);
        phobj_.movexuntil(targetx, delay);
        phobj_.set_flag(PhysicsObject::Flag::TURN_AT_EDGES);
    }
}

bool Player::teleport_destination(int32_t distance, Point<int16_t> &out) const {
    if (teleport_interval_) {
        return false;  // Still inside the local repeat interval.
    }

    const bool left = is_key_down(KeyAction::Id::LEFT);
    const bool right = is_key_down(KeyAction::Id::RIGHT);
    const bool up = is_key_down(KeyAction::Id::UP);
    const bool down = is_key_down(KeyAction::Id::DOWN);
    const bool noinput = !left && !right && !up && !down;
    const bool toleft = (left && !right) || (!(right && !left) && !getflip());

    const Physics &physics = Stage::get().get_physics();
    const FootholdTree &fht = physics.get_fht();

    // One held horizontal arrow shifts by the skill's distance; both held, or only a vertical
    // one, keeps the column. Nothing held shifts the way the character faces, so a lone tap of
    // the skill on a touch screen still moves instead of silently doing nothing.
    const Range<int16_t> walls = fht.get_walls();
    double targetx = phobj_.crnt_x();
    if (noinput || left != right) {
        targetx += toleft ? -static_cast<double>(distance)
                          : static_cast<double>(distance);
    }
    targetx = std::clamp(targetx,
                         static_cast<double>(walls.first()),
                         static_cast<double>(walls.second()));
    const int16_t destx = static_cast<int16_t>(targetx);

    // A held up lands on the closest platform overhead; no platform above means no
    // destination. It takes precedence over a simultaneous down, matching the way the
    // ground integrator lets up win when both are held.
    if (up) {
        const uint16_t fhid = fht.get_fhid_above(destx, phobj_.crnt_y());
        if (!fhid) {
            return false;
        }
        const int16_t desty =
            static_cast<int16_t>(fht.get_foothold(fhid).ground_below(destx)) - 1;
        out = { destx, desty };
        return true;
    }

    // A held down lands on the closest platform below the current height, excluding the
    // one stood on by probing just under the feet.
    if (down) {
        const uint16_t fhid = fht.get_fhid_below(destx, phobj_.crnt_y() + 1.0);
        if (!fhid) {
            return false;
        }
        const int16_t desty =
            static_cast<int16_t>(fht.get_foothold(fhid).ground_below(destx)) - 1;
        out = { destx, desty };
        return true;
    }

    // Horizontal-only teleport: land on the ground below the destination column.
    out = physics.get_y_below({ destx, phobj_.get_y() });
    return true;
}

void Player::teleport_to(Point<int16_t> destination) {
    const Physics &physics = Stage::get().get_physics();

    set_position(destination.x(), destination.y());
    phobj_.hspeed = 0.0;
    phobj_.vspeed = 0.0;
    phobj_.onground = true;

    // The Teleport skills carry no `effect` node of their own, so apply_useeffects has nothing
    // to show. The arrival swirl lives in Effect/BasicEff.img/Teleport instead.
    show_effect_id(CharEffect::Id::TELEPORT);

    teleport_interval_.set_for(Constants::TELEPORT_INTERVAL_MS);

    // Reattach to the terrain at the new spot so the reported foothold and draw
    // layer are correct immediately instead of a frame later.
    if (uint16_t fhid = physics.get_fht().get_fhid_below(destination.x(),
                                                        destination.y())) {
        phobj_.fhid = fhid;
        phobj_.fhlayer = physics.get_fht().get_foothold(fhid).layer();
    }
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

MobAttackResult Player::damage(const MobAttack &attack) {
    int32_t damage = stats_.calculate_damage(attack.watk);
    show_damage(damage);

    bool fromleft = attack.origin.x() > phobj_.get_x();

    bool missed = damage <= 0;
    bool immovable = state_ == Char::State::DIED;
    bool knockback = !missed && !immovable;

    if (ladder_ && !ladder_->get().is_ladder()) {
        // Only a moving rope climber resists hits below the threshold. A held up key at a
        // dead-end top has zero speed and counts as idle; stance never protects an idle rope.
        knockback = knockback
                    && (phobj_.vspeed == 0.0 || damage >= Constants::ROPE_KNOCKBACK_DAMAGE);
    } else {
        // Keep the existing stance chance for ground movement and ladders.
        knockback = knockback && randomizer_.above(stats_.get_stance());
    }

    if (knockback) {
        if (ladder_) {
            // The grab cooldown prevents a held up key from undoing the knock-off next frame.
            set_state(Char::State::FALL);
            set_ladder({});
            set_climb_cooldown();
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
    buffs_[buff.stat] = buff;
}

void Player::cancel_buff(Buffstat::Id stat) {
    buffs_[stat] = {};
    remove_recurring_effect();
}

void Player::clear_buffs() {
    buffs_ = {};
    remove_recurring_effect();
    remove_magnet_effect();
}

bool Player::has_buff(Buffstat::Id stat) const {
    return buffs_[stat].value > 0;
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
        Sound(Sound::Name::LEVEL_UP).play(0.5f);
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

void Player::set_climb_cooldown() {
    climb_cooldown_.set_for(Constants::CLIMB_COOLDOWN_MS);
}

bool Player::can_climb() const {
    return !climb_cooldown_;
}

bool Player::is_prone() const {
    return state_ == Char::State::PRONE;
}

float Player::get_walkforce() const {
    // A constant acceleration scaled so the hard speed cap equals this character's walk speed.
    // Measured on the original PC client: 1400 px/s^2 at SPEED 100 (walkForce / 100).
    return static_cast<float>(PhysicsParams::ground_drive(get_walkspeed()));
}

float Player::get_walkspeed() const {
    const float speed =
        static_cast<float>(stats_.get_total(EquipStat::Id::SPEED));

    return PhysicsParams::walk_speed() * speed / 100;
}

float Player::get_jumpspeed() const {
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