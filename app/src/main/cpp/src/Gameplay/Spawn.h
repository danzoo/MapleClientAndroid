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

#include <memory>
#include <utility>
#include <vector>

#include "../Graphics/Animation.h"
#include "../Net/Login.h"
#include "MapleMap/MapObject.h"

namespace ms {
class NpcSpawn {
public:
    NpcSpawn(int32_t oid,
             int32_t npcid,
             Point<int16_t> position,
             bool mirrored,
             uint16_t fh);

    int32_t get_oid() const;

    std::unique_ptr<MapObject> instantiate(const Physics &physics) const;

private:
    int32_t oid_;
    int32_t id_;
    Point<int16_t> position_;
    bool flip_;
    uint16_t fh_;
};

class MobSpawn {
public:
    MobSpawn(int32_t oid,
             int32_t id,
             int8_t mode,
             int8_t stance,
             uint16_t fh,
             bool newspawn,
             int8_t team,
             Point<int16_t> position);

    int8_t get_mode() const;

    int32_t get_oid() const;

    int32_t get_id() const;

    Point<int16_t> get_position() const;

    int8_t get_stance() const;

    uint16_t get_fh() const;

    std::unique_ptr<MapObject> instantiate() const;

    // Create the mob that rises from a corpse: full opacity, and facing the way the corpse did.
    std::unique_ptr<MapObject> instantiate_revived(Point<int16_t> position,
                                                   bool flip) const;

private:
    int32_t oid_;
    int32_t id_;
    int8_t mode_;
    int8_t stance_;
    uint16_t fh_;
    bool new_spawn_;
    int8_t team_;
    Point<int16_t> position_;
};

class ReactorSpawn {
public:
    ReactorSpawn(int32_t oid,
                 int32_t rid,
                 int8_t state,
                 Point<int16_t> position);

    int32_t get_oid() const;

    std::unique_ptr<MapObject> instantiate(const Physics &physics) const;

private:
    int32_t oid_;
    int32_t rid_;
    int8_t state_;
    Point<int16_t> position_;
};

class SummonSpawn {
public:
    SummonSpawn(int32_t oid,
                int32_t owner_cid,
                int32_t skill_id,
                int8_t skill_level,
                int8_t movement_type,
                bool can_attack,
                bool animated,
                Point<int16_t> position);

    int32_t get_oid() const;

    std::unique_ptr<MapObject> instantiate(const Physics &physics) const;

private:
    int32_t oid_;
    int32_t owner_cid_;
    int32_t skill_id_;
    int8_t skill_level_;
    int8_t movement_type_;
    bool can_attack_;
    bool animated_;
    Point<int16_t> position_;
};

class DropSpawn {
public:
    DropSpawn(int32_t oid,
              int32_t id,
              bool meso,
              int32_t owner,
              Point<int16_t> position,
              Point<int16_t> destination,
              int8_t droptype,
              int8_t mode,
              bool playerdrop,
              bool playsound,
              int16_t delay,
              bool autocollect,
              int8_t affixcount);

    bool is_meso() const;

    bool auto_collect() const;

    int32_t get_itemid() const;

    int32_t get_oid() const;

    int8_t get_affix_count() const;

    // Take the update that just went by off the wait and report whether the drop may come out yet.
    bool elapsed();

    bool plays_sound() const;

    // Where the drop came out of (the dying monster's position); used to place its sound.
    Point<int16_t> get_position() const;

    std::unique_ptr<MapObject> instantiate(const Animation &icon) const;

    std::unique_ptr<MapObject> instantiate(const Texture &icon) const;

private:
    int32_t oid_;
    int32_t id_;
    bool meso_;
    int32_t owner_;
    Point<int16_t> start_;
    Point<int16_t> dest_;
    int8_t drop_type_;
    int8_t mode_;
    bool player_drop_;
    bool play_sound_;
    int16_t delay_;
    bool auto_collect_;
    int8_t affix_count_;
};

struct PetSpawn {
    int32_t itemid;
    std::string name;
    int32_t uniqueid;
    Point<int16_t> position;
    uint8_t stance;
    int32_t fhid;
};

class CharSpawn {
public:
    CharSpawn(int32_t cid,
              LookEntry look,
              uint8_t level,
              int16_t job,
              std::string name,
              int8_t stance,
              Point<int16_t> position);

    int32_t get_cid() const;

    std::unique_ptr<MapObject> instantiate() const;

    void set_pets(std::vector<PetSpawn> pets) { pets_ = std::move(pets); }
    const std::vector<PetSpawn> &get_pets() const { return pets_; }

    void set_mount(int32_t itemid) { mount_itemid_ = itemid; }
    void set_energy_full(bool full) { energy_full_ = full; }
    void set_combo_orbs(int32_t orbs) {
        has_combo_orbs_ = true;
        combo_orbs_ = orbs;
    }

private:
    std::vector<PetSpawn> pets_;
    int32_t mount_itemid_ = 0;
    bool energy_full_ = false;
    bool has_combo_orbs_ = false;
    int32_t combo_orbs_ = 0;
    int32_t cid_;
    uint8_t level_;
    int16_t job_;
    std::string name_;
    int8_t stance_;
    Point<int16_t> position_;
    LookEntry look_;
};
}  // namespace ms