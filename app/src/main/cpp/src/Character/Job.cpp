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
#include "Job.h"

#include "SharedSkillIds.h"

#include "../Data/JobData.h"
#include "../IO/UIStrings.h"

namespace ms {
Job::Job(uint16_t i) {
    change_job(i);
}

Job::Job() {
    change_job(0);
}

void Job::change_job(uint16_t i) {
    id_ = i;
    name_ = get_name(id_);
    level_ = level_by_id(i);
}

Job::Level Job::level_by_id(uint16_t id) {
    if (id == 0) {
        return Level::BEGINNER;
    } else if (id % 100 == 0) {
        return Level::FIRST;
    } else if (id % 10 == 0) {
        return Level::SECOND;
    } else if (id % 10 == 1) {
        return Level::THIRD;
    }

    return Level::FOURTH;
}

bool Job::is_sub_job(uint16_t subid) const {
    for (int lvit = BEGINNER; lvit <= FOURTH; lvit++) {
        Level lv = static_cast<Level>(lvit);

        if (subid == get_subjob(lv)) {
            return true;
        }
    }

    return false;
}

bool Job::can_use(int32_t skill_id) const {
    // The omnipotent test job is meant to run every skill, the same way it already wears every
    // equip; its synthetic subjob ids match no real skill, so without this it could use none.
    if (id_ == TEST_JOB) {
        return true;
    }

    // Shared skills live in 1.img..5.img / 666.img with short IDs. The generated
    // table keeps the exact job IDs each one came from, matching the server's
    // skill-book and job-tree checks.
    if (shared_skills::is_shared(skill_id)) {
        return shared_skills::is_for_job(skill_id, id_);
    }

    uint16_t required = static_cast<uint16_t>(skill_id / 10000);

    return is_sub_job(required);
}

uint16_t Job::get_id() const {
    return id_;
}

uint16_t Job::get_subjob(Level lv) const {
    if (lv <= level_) {
        switch (lv) {
            case Level::BEGINNER: return 0;
            case Level::FIRST: return (id_ / 100) * 100;
            case Level::SECOND: return (id_ / 10) * 10;
            case Level::THIRD: return (level_ == Level::FOURTH) ? id_ - 1 : id_;
            case Level::FOURTH: return id_;
        }
    }

    return 0;
}

const std::string &Job::get_name() const {
    return name_;
}

Job::Level Job::get_level() const {
    return level_;
}

std::string Job::get_name(uint16_t jid) const {
    if (jid == TEST_JOB) {
        return UIStrings::Job::TEST_NAME;
    }

    return JobData::get(jid).get_job_name();
}

EquipStat::Id Job::get_primary(Weapon::Type weapontype) const {
    switch (id_ / 100) {
        case 2: return EquipStat::Id::INT;
        case 3: return EquipStat::Id::DEX;
        case 4: return EquipStat::Id::LUK;
        case 5:
            return (weapontype == Weapon::Type::GUN) ? EquipStat::Id::DEX
                                                     : EquipStat::Id::STR;
        default: return EquipStat::Id::STR;
    }
}

EquipStat::Id Job::get_secondary(Weapon::Type weapontype) const {
    switch (id_ / 100) {
        case 2: return EquipStat::Id::LUK;
        case 3: return EquipStat::Id::STR;
        case 4: return EquipStat::Id::DEX;
        case 5:
            return (weapontype == Weapon::Type::GUN) ? EquipStat::Id::STR
                                                     : EquipStat::Id::DEX;
        default: return EquipStat::Id::DEX;
    }
}
}  // namespace ms