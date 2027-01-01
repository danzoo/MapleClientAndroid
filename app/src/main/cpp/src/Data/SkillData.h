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

#include "../Character/Inventory/Weapon.h"
#include "../Graphics/Texture.h"
#include "../Template/Cache.h"

#include <vector>

namespace ms {
// Contains information about a skill
class SkillData : public Cache<SkillData> {
public:
    // The stats of one level
    struct Stats {
        float damage;
        int32_t matk;
        int32_t fixdamage;
        int32_t mastery;
        uint8_t attackcount;
        uint8_t mobcount;
        uint8_t bulletcount;
        int16_t bulletcost;
        int32_t hpcost;
        int32_t mpcost;
        // WZ `hp`: the recovery percentage of skills such as 治疗术 (2301002); distinct from
        // the HP cost `hpCon`.
        int32_t hp;
        float chance;
        float critical;
        float ignoredef;
        float hrange;
        Rectangle<int16_t> range;
        // Horizontal teleport distance in pixels for Teleport skills (the WZ `range`
        // integer node); 0 for every other skill.
        int32_t teleport_range;
        // Backward hop distance in pixels for 激退射杀 (the same WZ `range` integer node);
        // 0 for every other skill.
        int32_t recoil_range;
        // Consumable item required to cast (WZ `itemCon`/`itemConNo`); 0 when none.
        int32_t item_con;
        int32_t item_con_no;
        // The level node's generic `x`/`y` values. Buff skills that do not use damage/matk
        // carry their effect magnitudes here (e.g. Shadow Partner's basic-attack and
        // skill-attack damage percentages).
        int32_t x;
        int32_t y;

        constexpr Stats(float damage,
                        int32_t matk,
                        int32_t fixdamage,
                        int32_t mastery,
                        uint8_t attackcount,
                        uint8_t mobcount,
                        uint8_t bulletcount,
                        int16_t bulletcost,
                        int32_t hpcost,
                        int32_t mpcost,
                        int32_t hp,
                        float chance,
                        float critical,
                        float ignoredef,
                        float hrange,
                        Rectangle<int16_t> range,
                        int32_t teleport_range,
                        int32_t recoil_range,
                        int32_t item_con,
                        int32_t item_con_no,
                        int32_t x,
                        int32_t y) :
            damage(damage),
            matk(matk),
            fixdamage(fixdamage),
            mastery(mastery),
            attackcount(attackcount),
            mobcount(mobcount),
            bulletcount(bulletcount),
            bulletcost(bulletcost),
            hpcost(hpcost),
            mpcost(mpcost),
            hp(hp),
            chance(chance),
            critical(critical),
            ignoredef(ignoredef),
            hrange(hrange),
            range(range),
            teleport_range(teleport_range),
            recoil_range(recoil_range),
            item_con(item_con),
            item_con_no(item_con_no),
            x(x),
            y(y) {}
    };

    // Skill flags, unfortunately these just have to be hard-coded
    enum Flags { NONE = 0x0000, ATTACK = 0x0001, RANGED = 0x0002, BUFF = 0x0004, SUMMON = 0x0008 };

    // Icon types
    enum Icon { NORMAL, DISABLED, MOUSEOVER, NUM_ICONS };

    // Return whether the skill is passive
    bool is_passive() const;

    // Return whether the skill is an attack skill.
    bool is_attack() const;

    // Player-beneficial active buffs only, not monster debuffs, summons or movement skills.
    bool is_buff() const;

    // Range classification only; ranged magic still uses the MAGIC attack packet.
    bool is_ranged() const;

    // Return whether this skill is invisible in the skill book ui.
    bool is_invisible() const;

    // Return whether this skill spawns a summon (has a WZ `summon` animation node).
    // Summon skills are non-attack buffs whose USE_SKILL packet must carry the cast
    // position so the server spawns the special map object.
    bool is_summon() const;

    // WZ `hitOnMob` opt-in: hit/0 plays on every damaged mob instead of being
    // reused as an impact-centred explosion (no world-anchored blast stages).
    bool is_hit_on_mob() const;

    // True when the skill carries its own cast sample in Sound/Skill.img (`Use`). Every skill
    // cast is then carried by that sample, so the equipped weapon's swing sound is suppressed.
    // A skill with no `Use` sample of its own is left to the weapon swing: it is heard only if
    // that skill's action really swings the weapon, and is silent otherwise.
    bool has_cast_sound() const;

    // Return the default masterlevel.
    int32_t get_masterlevel() const;

    // Return the required weapon.
    Weapon::Type get_required_weapon() const;

    // Return whether the given weapon satisfies this skill's requirement.
    // Besides the primary `weapon` from WZ, accepts booster families' 1H/2H
    // variant and any extra types listed in the WZ `weapon2` node, so a skill
    // can allow several weapons purely from data.
    bool is_weapon_allowed(Weapon::Type weapon) const;

    // Return the stats of one level.
    // If there are no stats for that level, a default object is returned.
    const Stats &get_stats(int32_t level) const;

    // Return the name of the skill.
    const std::string &get_name() const;

    // Return the description of the skill.
    const std::string &get_desc() const;

    // Return the description of a level.
    // If there is no description for this level, a warning message is returned.
    const std::string &get_level_desc(int32_t level) const;

    // Return one of the skill icons for the given learned level.
    // Skills carrying `iconLevel` + `iconHigh*` switch to the high icon from that level on.
    const Texture &get_icon(Icon icon, int32_t level = 0) const;

    // Return id and level of all required skills.
    const std::unordered_map<int32_t, int32_t> &get_reqskills() const;

private:
    // Allow the cache to use the constructor
    friend Cache<SkillData>;

    // Load a skill from the game files.
    SkillData(int32_t id);

    // Get some hard-coded information
    int32_t flags_of(int32_t id) const;

    std::unordered_map<int32_t, Stats> stats_;
    std::string element_;
    Weapon::Type req_weapon_;
    // Extra weapon type accepted by this skill. Booster families use it for the
    // 1H/2H variant (they have no WZ `weapon` node); it is set from code.
    Weapon::Type req_weapon_alt_;
    // Further weapon types granted by the WZ `weapon2` node (data-driven). Empty
    // for skills without that node.
    std::vector<Weapon::Type> extra_weapons_;
    int32_t master_level_;
    int32_t flags_;
    bool passive_;
    bool invisible_;
    bool hit_on_mob_;
    // Filled at load time: this skill has its own Sound/Skill.img `Use` sample.
    bool has_cast_sound_;

    std::string name_;
    std::string desc_;
    std::unordered_map<int32_t, std::string> levels_;
    std::unordered_map<int32_t, int32_t> req_skills_;

    std::array<Texture, Icon::NUM_ICONS> icons_;
    std::array<Texture, Icon::NUM_ICONS> high_icons_;
    // WZ `iconLevel`: the level from which the `iconHigh*` set replaces the base icons.
    int32_t icon_level_ = 0;
};
}  // namespace ms