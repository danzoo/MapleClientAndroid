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
#include "Spawn.h"

#include <utility>

#include "../Character/OtherChar.h"
#include "MapleMap/ItemDrop.h"
#include "MapleMap/MesoDrop.h"
#include "MapleMap/Mob.h"
#include "MapleMap/Npc.h"
#include "MapleMap/Reactor.h"
#include "MapleMap/Summon.h"

namespace ms {
NpcSpawn::NpcSpawn(int32_t o,
                   int32_t i,
                   Point<int16_t> p,
                   bool fl,
                   uint16_t f) :
    oid_(o),
    id_(i),
    position_(p),
    flip_(fl),
    fh_(f) {}

int32_t NpcSpawn::get_oid() const {
    return oid_;
}

std::unique_ptr<MapObject> NpcSpawn::instantiate(const Physics &physics) const {
    auto spawnposition = physics.get_y_below(position_);
    return std::make_unique<Npc>(id_, oid_, flip_, fh_, false, spawnposition);
}

MobSpawn::MobSpawn(int32_t o,
                   int32_t i,
                   int8_t m,
                   int8_t st,
                   uint16_t f,
                   bool ns,
                   int8_t t,
                   Point<int16_t> p) :
    oid_(o),
    id_(i),
    mode_(m),
    stance_(st),
    fh_(f),
    new_spawn_(ns),
    team_(t),
    position_(p) {}

int8_t MobSpawn::get_mode() const {
    return mode_;
}

int32_t MobSpawn::get_oid() const {
    return oid_;
}

int32_t MobSpawn::get_id() const {
    return id_;
}

Point<int16_t> MobSpawn::get_position() const {
    return position_;
}

int8_t MobSpawn::get_stance() const {
    return stance_;
}

uint16_t MobSpawn::get_fh() const {
    return fh_;
}

std::unique_ptr<MapObject> MobSpawn::instantiate() const {
    return std::make_unique<Mob>(oid_,
                                 id_,
                                 mode_,
                                 stance_,
                                 fh_,
                                 new_spawn_,
                                 team_,
                                 position_);
}

std::unique_ptr<MapObject> MobSpawn::instantiate_revived(Point<int16_t> position,
                                                         bool flip) const {
    // The low bit of a stance byte is which side the sprite faces, so mirror the spawn stance to
    // the corpse's facing instead of letting the revived mob flip as the hand-off happens.
    const int8_t stance = static_cast<int8_t>((stance_ & ~1) | (flip ? 0 : 1));

    return std::make_unique<Mob>(oid_,
                                 id_,
                                 mode_,
                                 stance,
                                 fh_,
                                 false,
                                 team_,
                                 position);
}

ReactorSpawn::ReactorSpawn(int32_t o, int32_t r, int8_t s, Point<int16_t> p) :
    oid_(o),
    rid_(r),
    state_(s),
    position_(p) {}

int32_t ReactorSpawn::get_oid() const {
    return oid_;
}

std::unique_ptr<MapObject> ReactorSpawn::instantiate(
    const Physics &physics) const {
    auto spawnposition = physics.get_y_below(position_);
    return std::make_unique<Reactor>(oid_, rid_, state_, spawnposition);
}

SummonSpawn::SummonSpawn(int32_t o,
                         int32_t owner_cid,
                         int32_t skill_id,
                         int8_t skill_level,
                         int8_t movement_type,
                         bool can_attack,
                         bool animated,
                         Point<int16_t> p) :
    oid_(o),
    owner_cid_(owner_cid),
    skill_id_(skill_id),
    skill_level_(skill_level),
    movement_type_(movement_type),
    can_attack_(can_attack),
    animated_(animated),
    position_(p) {}

int32_t SummonSpawn::get_oid() const {
    return oid_;
}

std::unique_ptr<MapObject> SummonSpawn::instantiate(const Physics &) const {
    // The server sends the summon's own spawn position; a summon floats or stands
    // there rather than dropping to the ground below, so it is used as-is.
    return std::make_unique<Summon>(oid_,
                                    owner_cid_,
                                    skill_id_,
                                    skill_level_,
                                    position_,
                                    movement_type_,
                                    can_attack_,
                                    animated_);
}

DropSpawn::DropSpawn(int32_t o,
                     int32_t i,
                     bool ms,
                     int32_t ow,
                     Point<int16_t> p,
                     Point<int16_t> d,
                     int8_t t,
                     int8_t m,
                     bool pd,
                     bool ps,
                     int16_t dl,
                     bool ac,
                     int8_t af) :
    oid_(o),
    id_(i),
    meso_(ms),
    owner_(ow),
    start_(p),
    dest_(d),
    drop_type_(t),
    mode_(m),
    player_drop_(pd),
    play_sound_(ps),
    delay_(dl),
    auto_collect_(ac),
    affix_count_(af) {}

bool DropSpawn::is_meso() const {
    return meso_;
}

bool DropSpawn::auto_collect() const {
    return auto_collect_;
}

int32_t DropSpawn::get_itemid() const {
    return id_;
}

int32_t DropSpawn::get_oid() const {
    return oid_;
}

int8_t DropSpawn::get_affix_count() const {
    return affix_count_;
}

bool DropSpawn::elapsed() {
    if (delay_ > 0) {
        delay_ -= Constants::TIMESTEP;
        return false;
    }

    return true;
}

bool DropSpawn::plays_sound() const {
    return play_sound_;
}

Point<int16_t> DropSpawn::get_position() const {
    return start_;
}

std::unique_ptr<MapObject> DropSpawn::instantiate(const Animation &icon) const {
    return std::make_unique<MesoDrop>(oid_,
                                      owner_,
                                      id_,
                                      start_,
                                      dest_,
                                      drop_type_,
                                      mode_,
                                      player_drop_,
                                      icon);
}

std::unique_ptr<MapObject> DropSpawn::instantiate(const Texture &icon) const {
    return std::make_unique<ItemDrop>(oid_,
                                      owner_,
                                      start_,
                                      dest_,
                                      drop_type_,
                                      mode_,
                                      id_,
                                      player_drop_,
                                      icon,
                                      affix_count_);
}

CharSpawn::CharSpawn(int32_t c,
                     LookEntry lk,
                     uint8_t l,
                     int16_t j,
                     std::string nm,
                     int8_t st,
                     Point<int16_t> p) :
    cid_(c),
    level_(l),
    job_(j),
    name_(std::move(nm)),
    stance_(st),
    position_(p),
    look_(std::move(lk)) {}

int32_t CharSpawn::get_cid() const {
    return cid_;
}

std::unique_ptr<MapObject> CharSpawn::instantiate() const {
    auto character = std::make_unique<OtherChar>(cid_,
                                                 look_,
                                                 level_,
                                                 job_,
                                                 name_,
                                                 stance_,
                                                 position_);
    if (mount_itemid_ > 0) {
        character->set_mount(mount_itemid_);
    }
    if (energy_full_) {
        character->set_energy_charge(EnergyCharge::FULL);
    }
    if (has_combo_orbs_) {
        character->set_combo_orbs(combo_orbs_);
    }
    return character;
}
}  // namespace ms