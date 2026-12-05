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
#include "PlayerStates.h"

#include "../Gameplay/Physics/PhysicsParams.h"

namespace ms {
namespace {
// The rope-top release keeps its climb speed as the hop. A down-jump gets a little more lift than
// that so the hop reads clearly on a touch screen, without turning into an ordinary jump.
constexpr double DOWN_JUMP_HOP_SCALE = 2.5;

// Current steering sign, using the same key state the ground integrator reads.
double steer_dir(const Player &player) {
    return (player.is_key_down(KeyAction::Id::RIGHT) ? 1.0 : 0.0)
         - (player.is_key_down(KeyAction::Id::LEFT) ? 1.0 : 0.0);
}

// Every jump impulse starts a new airborne episode. Remember the steering
// sign it launched with so a different steer pressed in the air can be
// isolated at touchdown.
void arm_jump(Player &player) {
    player.get_phobj().jump_input_dir = steer_dir(player);
    player.get_phobj().air_direction_changed = false;
    player.get_phobj().vforce = -player.get_jumpforce();
}
}  // namespace

// Base class
void PlayerState::play_jumpsound() const {
    Sound(Sound::JUMP).play();
}

void PlayerState::down_jump(Player &player) const {
    // The rope-top release keeps its climb speed as an upward velocity; give the down-jump a
    // slightly stronger version so it visibly hops before dropping instead of simply sinking.
    if (player.get_phobj().drop_through(player.get_climbspeed() * DOWN_JUMP_HOP_SCALE)) {
        play_jumpsound();
        player.set_state(Char::State::FALL);
    }
}

// Null state
void PlayerNullState::update_state(Player &player) const {
    Char::State state;

    if (player.get_phobj().onground) {
        if (player.is_key_down(KeyAction::Id::LEFT)) {
            state = Char::State::WALK;
            player.set_direction(false);
        } else if (player.is_key_down(KeyAction::Id::RIGHT)) {
            state = Char::State::WALK;
            player.set_direction(true);
        } else if (player.is_key_down(KeyAction::Id::DOWN)) {
            state = Char::State::PRONE;
        } else {
            state = Char::State::STAND;
        }
    } else {
        auto ladder = player.get_ladder();

        if (ladder) {
            state = ladder->get().is_ladder() ? Char::State::LADDER
                                              : Char::State::ROPE;
        } else {
            state = Char::State::FALL;
        }
    }

    player.get_phobj().clear_flags();

    player.set_state(state);
}

// Standing
void PlayerStandState::initialize(Player &player) const {
    player.get_phobj().type = player.is_floating()
                                  ? PhysicsObject::Type::FLOATING
                                  : PhysicsObject::Type::NORMAL;
}

void PlayerStandState::send_action(Player &player,
                                   KeyAction::Id ka,
                                   bool down) const {
    if (player.is_attacking()) {
        return;
    }

    if (down) {
        switch (ka) {
            case KeyAction::Id::LEFT:
                player.set_direction(false);
                player.set_state(Char::State::WALK);
                break;
            case KeyAction::Id::RIGHT:
                player.set_direction(true);
                player.set_state(Char::State::WALK);
                break;
            case KeyAction::Id::JUMP:
                if (player.is_key_down(KeyAction::Id::DOWN)) {
                    down_jump(player);
                } else {
                    play_jumpsound();
                    arm_jump(player);
                }
                break;
            case KeyAction::Id::DOWN:
                player.set_state(Char::State::PRONE);
                break;
            default:
                break;
        }
    }
}

void PlayerStandState::update(Player &player) const {
    if (player.get_phobj().enablejd == false) {
        player.get_phobj().set_flag(PhysicsObject::Flag::CHECK_BELOW);
    }
}

void PlayerStandState::update_state(Player &player) const {
    if (!player.get_phobj().onground) {
        player.set_state(Char::State::FALL);
    }
}

// Walking
void PlayerWalkState::initialize(Player &player) const {
    player.get_phobj().type = player.is_floating()
                                  ? PhysicsObject::Type::FLOATING
                                  : PhysicsObject::Type::NORMAL;
}

void PlayerWalkState::send_action(Player &player,
                                  KeyAction::Id ka,
                                  bool down) const {
    if (player.is_attacking()) {
        return;
    }

    if (down) {
        switch (ka) {
            case KeyAction::Id::LEFT: player.set_direction(false); break;
            case KeyAction::Id::RIGHT: player.set_direction(true); break;
            case KeyAction::Id::JUMP:
                // A rejected down-jump must neither jump upward nor play a sound.
                if (player.is_key_down(KeyAction::Id::DOWN)) {
                    down_jump(player);
                } else {
                    play_jumpsound();
                    arm_jump(player);
                }
                break;
            case KeyAction::Id::DOWN:
                player.set_state(Char::State::PRONE);
                break;
            default:
                break;
        }
    }
}

bool PlayerWalkState::haswalkinput(const Player &player) const {
    return player.is_key_down(KeyAction::Id::LEFT)
           || player.is_key_down(KeyAction::Id::RIGHT);
}

void PlayerWalkState::update(Player &player) const {
    if (!player.is_attacking() && haswalkinput(player)) {
        player.get_phobj().hforce +=
            player.getflip() ? player.get_walkforce() : -player.get_walkforce();
    }

    if (player.get_phobj().enablejd == false) {
        player.get_phobj().set_flag(PhysicsObject::Flag::CHECK_BELOW);
    }
}

void PlayerWalkState::update_state(Player &player) const {
    if (player.get_phobj().onground) {
        if (!haswalkinput(player) || player.get_phobj().hspeed == 0.0f) {
            player.set_state(player.is_key_down(KeyAction::Id::DOWN)
                                 ? Char::State::PRONE
                                 : Char::State::STAND);
        }
    } else {
        player.set_state(Char::State::FALL);
    }
}

// Falling
void PlayerFallState::initialize(Player &player) const {
    player.get_phobj().type = player.is_floating()
                                  ? PhysicsObject::Type::FLOATING
                                  : PhysicsObject::Type::NORMAL;
}

void PlayerFallState::send_action(Player &player,
                                  KeyAction::Id ka,
                                  bool down) const {
    if (down) {
        // Compare the key being PRESSED with the direction that launched this
        // jump - do not add it to the already-held key state. A gamepad / virtual
        // joystick re-sends the held direction every WALK_REPEAT so a press that
        // arrives mid-air is not necessarily a change; adding it made a held
        // RIGHT read as 2 and cancelled every auto-jump.
        switch (ka) {
            case KeyAction::Id::LEFT:
                if (-1.0 != player.get_phobj().jump_input_dir) {
                    player.get_phobj().air_direction_changed = true;
                }
                player.set_direction(false);
                break;
            case KeyAction::Id::RIGHT:
                if (1.0 != player.get_phobj().jump_input_dir) {
                    player.get_phobj().air_direction_changed = true;
                }
                player.set_direction(true);
                break;
            default: break;
        }
    }
}

void PlayerFallState::update(Player &player) const {
    // While airborne the horizontal force is discarded by move_normal, but on the landing frame the
    // character is still in FALL when physics runs, so ground friction bleeds speed with no walk
    // force to offset it. Over repeated jump-while-walking cycles that accumulates into a visible
    // slowdown. Re-applying the walk force here cancels the friction on the touch-down frame, so
    // jump-moving holds the same steady speed as walking.
    if (!player.is_attacking()
        && (player.is_key_down(KeyAction::Id::LEFT)
            || player.is_key_down(KeyAction::Id::RIGHT))) {
        player.get_phobj().hforce +=
            player.getflip() ? player.get_walkforce() : -player.get_walkforce();
    }
}

void PlayerFallState::update_state(Player &player) const {
    if (player.get_phobj().onground) {
        if (player.is_key_down(KeyAction::Id::LEFT)) {
            player.set_direction(false);
            player.set_state(Char::State::WALK);
        } else if (player.is_key_down(KeyAction::Id::RIGHT)) {
            player.set_direction(true);
            player.set_state(Char::State::WALK);
        } else if (player.is_key_down(KeyAction::Id::DOWN)) {
            player.set_state(Char::State::PRONE);
        } else {
            player.set_state(Char::State::STAND);
        }

        // Holding the jump key generates a single press event, so the impulse has to be renewed
        // every time the character touches the ground or the jumping stops after one jump.
        // A steer that changed in the air cancels this re-arm: movement takes over at touchdown
        // instead (user-specified jump/movement isolation, see REPORT.md 5.10).
        if (!player.is_key_down(KeyAction::Id::DOWN)
            && player.is_key_down(KeyAction::Id::JUMP)
            && !player.is_attacking()
            && !player.get_phobj().air_direction_changed) {
            play_jumpsound();
            arm_jump(player);
        }
    } else if (player.is_underwater() || player.is_floating()) {
        player.set_state(Char::State::SWIM);
    }
}

// Prone
void PlayerProneState::send_action(Player &player,
                                   KeyAction::Id ka,
                                   bool down) const {
    if (down) {
        switch (ka) {
            case KeyAction::Id::JUMP:
                if (player.is_key_down(KeyAction::Id::DOWN)) {
                    down_jump(player);
                }

                break;
        }
    } else {
        switch (ka) {
            case KeyAction::Id::DOWN:
                player.set_state(Char::State::STAND);
                break;
            default: break;
        }
    }
}

void PlayerProneState::update(Player &player) const {
    if (player.get_phobj().enablejd == false) {
        player.get_phobj().set_flag(PhysicsObject::Flag::CHECK_BELOW);
    }
}

void PlayerProneState::update_state(Player &player) const {
    // Prone is a ground-only posture, so leaving the ground must drop it, exactly as the
    // standing and walking states do. Without this a down-pressed that lands in the same
    // window as a jump impulse (before the physics tick flips onground) carries the prone
    // pose into the air, showing the character flying and landing while lying down.
    if (!player.get_phobj().onground) {
        player.set_state(Char::State::FALL);
    }
}

// Sitting
void PlayerSitState::send_action(Player &player,
                                 KeyAction::Id ka,
                                 bool down) const {
    if (down) {
        switch (ka) {
            case KeyAction::Id::LEFT:
                player.set_direction(false);
                player.set_state(Char::State::WALK);
                break;
            case KeyAction::Id::RIGHT:
                player.set_direction(true);
                player.set_state(Char::State::WALK);
                break;
            case KeyAction::Id::JUMP:
                play_jumpsound();
                player.set_state(Char::State::STAND);
                break;
            case KeyAction::Id::UP: player.set_state(Char::State::STAND); break;
        }
    }
}

// Flying
void PlayerFlyState::initialize(Player &player) const {
    player.get_phobj().type =
        player.is_underwater() ? PhysicsObject::Type::SWIMMING
        : player.is_floating() ? PhysicsObject::Type::FLOATING
                               : PhysicsObject::Type::FLYING;
}

void PlayerFlyState::send_action(Player &player,
                                 KeyAction::Id ka,
                                 bool down) const {
    if (down) {
        switch (ka) {
            case KeyAction::Id::LEFT: player.set_direction(false); break;
            case KeyAction::Id::RIGHT: player.set_direction(true); break;
            case KeyAction::Id::JUMP:
                // flyJumpDec is what a jump costs you in the air: the archive's fraction of a
                // ground jump impulse. It also lifts a floating body out of the water surface.
                play_jumpsound();
                player.get_phobj().vforce -=
                    player.get_jumpforce() * PhysicsParams::fly_jump_dec();
                break;
            default: break;
        }
    }
}

void PlayerFlyState::update(Player &player) const {
    if (player.is_attacking()) {
        return;
    }

    // A stroke, a surface paddle and a flight are three different pushes in the archive, even
    // though the numbers it gives the first two happen to be the same; water damps and caps
    // them differently again. A floating body paddles with the swim drive and is damped by
    // floatDrag1/floatDrag2 rather than by the flight drag alone.
    const double drive = (player.is_underwater() || player.is_floating())
                             ? player.get_swimforce()
                             : player.get_flyforce();

    if (player.is_key_down(KeyAction::Id::LEFT)) {
        player.get_phobj().hforce = -drive;
    } else if (player.is_key_down(KeyAction::Id::RIGHT)) {
        player.get_phobj().hforce = drive;
    }

    if (player.is_key_down(KeyAction::Id::UP)) {
        player.get_phobj().vforce = -drive;
    } else if (player.is_key_down(KeyAction::Id::DOWN)) {
        player.get_phobj().vforce = drive;
    }
}

void PlayerFlyState::update_state(Player &player) const {
    if (player.get_phobj().onground
        && (player.is_underwater() || player.is_floating())) {
        Char::State state;

        if (player.is_key_down(KeyAction::Id::LEFT)) {
            state = Char::State::WALK;
            player.set_direction(false);
        } else if (player.is_key_down(KeyAction::Id::RIGHT)) {
            state = Char::State::WALK;
            player.set_direction(true);
        } else if (player.is_key_down(KeyAction::Id::DOWN)) {
            state = Char::State::PRONE;
        } else {
            state = Char::State::STAND;
        }

        player.set_state(state);
    }
}

// Climbing
void PlayerClimbState::initialize(Player &player) const {
    player.get_phobj().type = PhysicsObject::Type::FIXATED;
}

void PlayerClimbState::send_action(Player &player,
                                   KeyAction::Id ka,
                                   bool down) const {
    if (player.is_rope_casting()) {
        return;
    }

    if (down) {
        switch (ka) {
            case KeyAction::Id::JUMP:
                if (player.is_key_down(KeyAction::Id::LEFT)) {
                    play_jumpsound();
                    player.set_direction(false);
                    // Leaping off a ladder throws the character sideways at the speed it walks at,
                    // and two thirds of the way it jumps.
                    player.get_phobj().hspeed = -player.get_walkspeed();
                    player.get_phobj().vspeed = -player.get_jumpspeed() / 1.5;
                    cancel_ladder(player, true);
                } else if (player.is_key_down(KeyAction::Id::RIGHT)) {
                    play_jumpsound();
                    player.set_direction(true);
                    player.get_phobj().hspeed = player.get_walkspeed();
                    player.get_phobj().vspeed = -player.get_jumpspeed() / 1.5;
                    cancel_ladder(player, true);
                }

                break;
        }
    }
}

namespace {
// A rope whose top end has no platform on it ends in mid-air, and that end is as far as a climb
// goes. Only an upward climb against such a top is stopped by it; a rope installed on a platform is
// left to the release in Ladder::felloff, which is what hands a climber onto the platform - and the
// short hop that release leaves the body with, over the ledge and back down onto it, is what he
// asked to keep: it reads as arriving at the top rather than as being set down there.
const Ladder *dead_end_top(Player &player) {
    if (!player.is_key_down(KeyAction::Id::UP)
        || player.is_key_down(KeyAction::Id::DOWN)) {
        return nullptr;
    }

    auto ladder = player.get_ladder();

    if (!ladder) {
        return nullptr;
    }

    const Ladder &l = ladder->get();

    if (l.get_top_mount() != Ladder::NO_TOP_MOUNT
        || player.get_phobj().get_y() > l.get_top()) {
        return nullptr;
    }

    return &l;
}
}  // namespace

void PlayerClimbState::update(Player &player) const {
    if (player.is_rope_casting()) {
        player.get_phobj().vspeed = 0.0;
        return;
    }

    if (player.is_key_down(KeyAction::Id::UP)) {
        // Past the end there is nothing to hold the body up, so the one thing it must not do is keep
        // climbing: released there, it falls back down the rope and the next frame's grab pulls it up
        // again, which reads as the rope snatching the character back and forth.
        if (dead_end_top(player)) {
            player.get_phobj().vspeed = 0.0;
            return;
        }

        player.get_phobj().vspeed = -player.get_climbspeed();
    } else if (player.is_key_down(KeyAction::Id::DOWN)) {
        player.get_phobj().vspeed = player.get_climbspeed();
    } else {
        player.get_phobj().vspeed = 0.0;
    }
}

void PlayerClimbState::update_state(Player &player) const {
    if (player.is_rope_casting()) {
        // A held down key must not release a stationary caster inside the bottom margin.
        return;
    }

    int16_t y = player.get_phobj().get_y();
    bool downwards = player.is_key_down(KeyAction::Id::DOWN);
    auto ladder = player.get_ladder();

    if (const Ladder *top = dead_end_top(player)) {
        // The body is left attached to the rope, with its feet on the last pixel of it. Sitting the
        // feet on the end rather than where the climb happened to stop is what keeps the release
        // margin away from a rope this short.
        player.get_phobj().set_y(top->get_top());
        return;
    }

    if (ladder && ladder->get().felloff(y, downwards)) {
        // Neither end of a rope needs the cooldown, because neither can take itself back on: coming
        // off over the top is the end of a climb, and the character has reached the platform it
        // climbed to, while coming off at the bottom leaves the body further below the rope than a
        // grab measured with the same margin as the release can reach. The rope stays one drag away
        // in either case, which is what a touch player expects from a rope it has just ridden. Only
        // a leap needs the cooldown, since that leaves along the rope instead of past its end.
        cancel_ladder(player, false);
    }
}

void PlayerClimbState::cancel_ladder(Player &player, bool cooldown) const {
    auto prev = player.get_ladder();
    player.set_state(Char::State::FALL);
    player.set_ladder({});

    if (!cooldown) {
        return;
    }

    // Leaping off a rope is followed by a moment in which that same rope cannot be grabbed back. The
    // key that held it is still down, and the ladder check now runs every frame it is held, so without
    // this the leap - which leaves along the rope rather than past an end of it - is undone by the
    // next frame's grab. Other ropes remain grabbable so a mid-air transfer works.
    player.set_climb_cooldown(prev ? &prev->get() : nullptr);
}
}  // namespace ms