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
#include "JobData.h"

#include <imgwz/node.hpp>
#include <imgwz/wz.hpp>

#include "../Character/SharedSkillIds.h"
#include "StringHandling.h"

namespace ms {
JobData::JobData(int32_t id) {
    std::string strid = string_format::extend_id(id, 3);
    img::node src = img::wz::skill[strid + ".img"];
    img::node strsrc = img::wz::string["Skill.img"][strid];

    icon_ = src["info"]["icon"];

    name_ = std::string(strsrc["bookName"]);

    img::node jobname = strsrc["jobName"];
    job_name_ = jobname ? std::string(jobname) : std::string();

    for (const img::node &sub : src["skill"]) {
        int32_t skill_id = string_conversion::or_zero<int32_t>(sub.name());

        if (skill_id == 0) {
            continue;
        }

        skills_.push_back(skill_id);
    }

    // The shared skills were moved out of this job's .img, so add the ones that
    // originally belonged to this job back to the skill-book tab.
    shared_skills::for_job(static_cast<uint16_t>(id), [this](int32_t skill_id) {
        skills_.push_back(skill_id);
    });
}

const std::vector<std::int32_t> &JobData::get_skills() const {
    return skills_;
}

const std::string &JobData::get_name() const {
    return name_;
}

const std::string &JobData::get_job_name() const {
    return job_name_;
}

const Texture &JobData::get_icon() const {
    return icon_;
}
}  // namespace ms