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
#include "../IO/UI.h"
#include "../IO/UITypes/UIStatusBar.h"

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

bool mob_requirements_met(img::node req, int16_t qid, Player &player) {
    // The server sends one zero-padded 3-digit counter per required mob, concatenated in the
    // order the mobs appear in Check.img.
    const std::string &data = player.get_quests().get_data(qid);
    size_t index = 0;

    for (auto entry : req) {
        const int32_t mob_id = static_cast<int32_t>(entry["id"].get_integer(-1));
        const int32_t count = static_cast<int32_t>(entry["count"].get_integer(0));

        if (mob_id > 0 && count > 0) {
            const size_t offset = index * 3;

            if (data.size() < offset + 3) {
                return false;
            }

            int32_t progress = 0;

            for (size_t i = 0; i < 3; i++) {
                const char digit = data[offset + i];

                if (digit < '0' || digit > '9') {
                    return false;
                }

                progress = progress * 10 + (digit - '0');
            }

            if (progress < count) {
                return false;
            }
        }

        index++;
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

bool can_complete(int32_t qid, img::node complete, Player &player) {
    if (!complete) {
        return false;
    }

    for (auto req : complete) {
        const std::string name = req.name();

        if (name == "npc" || name == "endscript" || name == "infoNumber"
            || name == "start" || name == "end" || name == "info") {
            continue;
        }

        // Custom scripted-quest gate: the first field of the quest's progress string is the
        // completion flag the server sends with SHOW_STATUS_INFO updates.
        if (name == "progress") {
            const std::string expected = req.get_string();
            const std::string &data = player.get_quests().get_data(static_cast<int16_t>(qid));

            if (expected.empty() || data.empty() || data[0] != expected[0]) {
                return false;
            }
            continue;
        }

        if (name == "item") {
            if (!item_requirements_met(req, player)) {
                return false;
            }
        } else if (name == "mob") {
            if (!mob_requirements_met(req, static_cast<int16_t>(qid), player)) {
                return false;
            }
        } else if (name == "quest") {
            if (!quest_requirements_met(req, player)) {
                return false;
            }
        } else if (name == "level") {
            if (static_cast<int32_t>(player.get_level()) < req.get_integer()) {
                return false;
            }
        } else if (name == "meso" || name == "endmeso") {
            if (player.get_inventory().get_meso() < req.get_integer()) {
                return false;
            }
        } else {
            // Requirements this client cannot verify (scripted flags, pets, buffs) stay unmet so
            // the marker never promises a turn-in early.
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

bool quest_completable(int16_t qid, Player &player) {
    img::node check = img::wz::quest["Check.img"][std::to_string(qid)];

    return check && can_complete(qid, check["1"], player);
}

bool has_completion_conditions(int16_t qid) {
    img::node check = img::wz::quest["Check.img"][std::to_string(qid)];

    if (!check) {
        return false;
    }

    for (auto req : check["1"]) {
        const std::string name = req.name();

        if (name != "npc" && name != "endscript" && name != "infoNumber"
            && name != "start" && name != "end" && name != "info") {
            return true;
        }
    }

    return false;
}

std::string quest_name(int16_t qid) {
    img::node info = img::wz::quest["QuestInfo.img"][std::to_string(qid)];
    std::string name = info["name"];

    if (name.empty()) {
        name = "Quest " + std::to_string(qid);
    }

    return name;
}

// Quests the player already had in progress at the previous evaluation, and which of those
// had their completion conditions satisfied then.
std::set<int16_t> known_started_;
std::set<int16_t> completable_quests_;
int32_t evaluated_cid_ = 0;

void evaluate_completions(Player &player) {
    const int32_t cid = player.get_cid();

    if (cid != evaluated_cid_) {
        evaluated_cid_ = cid;
        known_started_.clear();
        completable_quests_.clear();
    }

    std::set<int16_t> started;
    std::set<int16_t> completable;
    std::vector<int16_t> newly_completable;

    for (const auto &entry : player.get_quests().get_started()) {
        const int16_t qid = entry.first;

        started.insert(qid);

        if (quest_completable(qid, player)) {
            completable.insert(qid);

            if (known_started_.count(qid)) {
                if (!completable_quests_.count(qid)) {
                    newly_completable.push_back(qid);
                }
            } else if (has_completion_conditions(qid)) {
                // A newly accepted quest whose requirements the player already fulfills
                // (e.g. carrying the requested items) is ready to turn in right away.
                newly_completable.push_back(qid);
            }
        }
    }

    known_started_ = std::move(started);
    completable_quests_ = std::move(completable);

    if (!newly_completable.empty()) {
        if (auto statusbar = UI::get().get_element<UIStatusBar>()) {
            statusbar->get().show_notice(quest_name(newly_completable.front())
                                         + " 完成了");
        }
    }
}

void baseline_completions(Player &player) {
    evaluated_cid_ = player.get_cid();
    known_started_.clear();
    completable_quests_.clear();

    for (const auto &entry : player.get_quests().get_started()) {
        const int16_t qid = entry.first;

        known_started_.insert(qid);

        if (quest_completable(qid, player)) {
            completable_quests_.insert(qid);
        }
    }
}
}  // namespace

uint32_t QuestMarkers::revision_ = 0;

void QuestMarkers::invalidate() {
    revision_++;

    evaluate_completions(Stage::get().get_player());
}

void QuestMarkers::reload() {
    revision_++;

    baseline_completions(Stage::get().get_player());
}

bool QuestMarkers::is_completable(int16_t qid) {
    return quest_completable(qid, Stage::get().get_player());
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
                const bool done = can_complete(entry.qid, check["1"], player);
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
