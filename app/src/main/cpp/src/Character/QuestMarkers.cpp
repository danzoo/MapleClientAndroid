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
#include "QuestMarkers.h"

#include <imgwz/wz.hpp>

#include <cstdlib>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "../Gameplay/Stage.h"

namespace ms {
namespace {
struct QuestEntry {
    int32_t qid = 0;
    int32_t start_npc = -1;
    int32_t end_npc = -1;
};

const std::unordered_map<int32_t, std::vector<QuestEntry>> &npc_index() {
    static const std::unordered_map<int32_t, std::vector<QuestEntry>> index = [] {
        std::unordered_map<int32_t, std::vector<QuestEntry>> map;
        img::node info = img::wz::quest["QuestInfo.img"];
        img::node check = img::wz::quest["Check.img"];

        // Only quests explicitly marked as offered (npcIcon=1 in QuestInfo.img) drive NPC
        // markers; the legacy archive carries hundreds of unreachable quests that would otherwise
        // light up every NPC.
        for (auto quest_info : info) {
            if (quest_info["npcIcon"].get_integer(0) != 1) {
                continue;
            }

            const std::string name = quest_info.name();

            if (name.empty() || name[0] < '0' || name[0] > '9') {
                continue;
            }

            img::node quest = check[name];

            if (!quest) {
                continue;
            }

            const int32_t qid = std::atoi(name.c_str());
            img::node start = quest["0"];
            img::node complete = quest["1"];
            const int32_t start_npc = static_cast<int32_t>(start["npc"].get_integer(-1));
            const int32_t end_npc = static_cast<int32_t>(
                complete["npc"].get_integer(start_npc));

            if (start_npc > 0) {
                map[start_npc].push_back({ qid, start_npc, end_npc });
            }

            if (end_npc > 0 && end_npc != start_npc) {
                map[end_npc].push_back({ qid, start_npc, end_npc });
            }
        }

        return map;
    }();

    return index;
}

bool item_requirements_met(img::node req, Player &player) {
    for (auto entry : req) {
        const int32_t item_id = static_cast<int32_t>(entry["id"].get_integer(-1));
        const int32_t count = static_cast<int32_t>(entry["count"].get_integer(0));

        if (item_id <= 0 || count <= 0) {
            continue;
        }

        if (player.get_inventory().get_total_item_count(item_id) < count) {
            return false;
        }
    }

    return true;
}

bool quest_requirements_met(img::node req, Player &player) {
    for (auto entry : req) {
        const int32_t qid = static_cast<int32_t>(entry["id"].get_integer(-1));
        const int32_t state = static_cast<int32_t>(entry["state"].get_integer(0));

        if (qid <= 0) {
            continue;
        }

        if (player.get_quests().get_status(static_cast<int16_t>(qid)) != state) {
            return false;
        }
    }

    return true;
}

bool can_start(img::node start, Player &player) {
    if (!start || start["normalAutoStart"].get_integer(0) != 0) {
        return false;
    }

    const int32_t level = player.get_stats().get_stat(MapleStat::Id::LEVEL);
    const uint16_t job = player.get_stats().get_job().get_id();

    for (auto req : start) {
        const std::string name = req.name();

        if (name == "npc" || name == "startscript" || name == "start" || name == "end"
            || name == "interval" || name == "dayByDay" || name == "dayOfWeek"
            || name == "infoNumber" || name == "infoex" || name == "info"
            || name == "fieldEnter" || name == "skill" || name == "pet"
            || name == "pop" || name == "worldmin" || name == "worldmax"
            || name == "equipAllNeed" || name == "equipSelectNeed"
            || name == "exceptbuff" || name == "pettamenessmin"
            || name == "petRecallLimit" || name == "petAutoSpeakingLimit"
            || name == "tamingmoblevelmin") {
            continue;
        }

        if (name == "lvmin") {
            if (level < req.get_integer()) {
                return false;
            }
        } else if (name == "lvmax") {
            if (level > req.get_integer()) {
                return false;
            }
        } else if (name == "job") {
            bool job_ok = false;

            for (auto allowed : req) {
                if (allowed.get_integer() == job) {
                    job_ok = true;
                    break;
                }
            }

            if (!job_ok) {
                return false;
            }
        } else if (name == "item") {
            if (!item_requirements_met(req, player)) {
                return false;
            }
        } else if (name == "quest") {
            if (!quest_requirements_met(req, player)) {
                return false;
            }
        } else if (name == "completedQuest") {
            if (static_cast<int64_t>(player.get_quests().get_completed_count())
                < req.get_integer()) {
                return false;
            }
        } else if (name == "meso") {
            if (player.get_inventory().get_meso() < req.get_integer()) {
                return false;
            }
        } else {
            return false;
        }
    }

    return true;
}

bool can_complete(img::node complete, Player &player) {
    if (!complete) {
        return false;
    }

    for (auto req : complete) {
        const std::string name = req.name();

        if (name == "npc") {
            continue;
        }

        if (name == "item") {
            if (!item_requirements_met(req, player)) {
                return false;
            }
        } else if (name == "quest") {
            if (!quest_requirements_met(req, player)) {
                return false;
            }
        } else if (name == "meso" || name == "endmeso") {
            if (player.get_inventory().get_meso() < req.get_integer()) {
                return false;
            }
        } else {
            // Mob progress, script-driven endings and similar conditions are not tracked here;
            // treating them as unmet keeps the book marker from promising a turn-in early.
            return false;
        }
    }

    return true;
}

bool quest_available(int32_t qid, Player &player) {
    if (player.get_quests().get_status(static_cast<int16_t>(qid)) != 0) {
        return false;
    }

    const std::string key = std::to_string(qid);
    img::node info = img::wz::quest["QuestInfo.img"][key];

    if (!info || info["autoStart"].get_integer(0) == 1) {
        return false;
    }

    img::node check = img::wz::quest["Check.img"][key];

    if (!check) {
        return false;
    }

    return can_start(check["0"], player);
}
}  // namespace

uint32_t QuestMarkers::revision_ = 0;

void QuestMarkers::invalidate() {
    revision_++;
}

QuestMarkers::State QuestMarkers::state_for_npc(int32_t npc_id) {
    static std::unordered_map<int32_t, std::pair<uint32_t, State>> cache;

    auto cached = cache.find(npc_id);

    if (cached != cache.end() && cached->second.first == revision_) {
        return cached->second.second;
    }

    State state = State::NONE;
    const auto &index = npc_index();
    auto entries = index.find(npc_id);

    if (entries != index.end()) {
        Player &player = Stage::get().get_player();
        bool available = false;
        bool in_progress = false;
        bool completable = false;

        for (const QuestEntry &entry : entries->second) {
            img::node check = img::wz::quest["Check.img"][std::to_string(entry.qid)];
            const int8_t status = player.get_quests().get_status(
                static_cast<int16_t>(entry.qid));

            if (status == 0 && entry.start_npc == npc_id) {
                if (quest_available(entry.qid, player)) {
                    available = true;
                }
            } else if (status == 1) {
                const bool done = can_complete(check["1"], player);
                const int32_t completion_npc =
                    entry.end_npc > 0 ? entry.end_npc : entry.start_npc;

                if (done && completion_npc == npc_id) {
                    completable = true;
                } else if (!done
                           && (entry.start_npc == npc_id || entry.end_npc == npc_id)) {
                    in_progress = true;
                }
            }
        }

        if (completable) {
            state = State::COMPLETABLE;
        } else if (available) {
            state = State::AVAILABLE;
        } else if (in_progress) {
            state = State::IN_PROGRESS;
        }
    }

    cache[npc_id] = { revision_, state };
    return state;
}

std::vector<int32_t> QuestMarkers::available_quests() {
    static uint32_t cached_revision = 0;
    static bool cache_valid = false;
    static std::vector<int32_t> cache;

    if (cache_valid && cached_revision == revision_) {
        return cache;
    }

    cache.clear();
    cached_revision = revision_;
    cache_valid = true;

    Player &player = Stage::get().get_player();
    std::set<int32_t> quest_ids;

    for (const auto &[npc_id, entries] : npc_index()) {
        for (const QuestEntry &entry : entries) {
            quest_ids.insert(entry.qid);
        }
    }

    for (int32_t qid : quest_ids) {
        if (quest_available(qid, player)) {
            cache.push_back(qid);
        }
    }

    return cache;
}
}  // namespace ms
