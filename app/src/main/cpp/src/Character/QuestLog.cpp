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
#include "QuestLog.h"

#include <string>

namespace ms {
void QuestLog::add_started(int16_t qid, const std::string &quest_data) {
    started_[qid] = quest_data;
    completed_.erase(qid);
    revision_++;
}

void QuestLog::add_in_progress(int16_t qid,
                               int16_t qidl,
                               const std::string &quest_data) {
    in_progress_[qid] = make_pair(qidl, quest_data);
    revision_++;
}

void QuestLog::add_completed(int16_t qid, int64_t time) {
    started_.erase(qid);
    in_progress_.erase(qid);
    completed_[qid] = time;
    revision_++;
}

void QuestLog::remove_started(int16_t qid) {
    started_.erase(qid);
    in_progress_.erase(qid);
    revision_++;
}

void QuestLog::remove_completed(int16_t qid) {
    completed_.erase(qid);
    revision_++;
}

bool QuestLog::is_started(int16_t qid) const {
    return started_.count(qid) > 0;
}

bool QuestLog::is_completed(int16_t qid) const {
    return completed_.count(qid) > 0;
}

int8_t QuestLog::get_status(int16_t qid) const {
    if (started_.count(qid) > 0 || in_progress_.count(qid) > 0) {
        return 1;
    }

    if (completed_.count(qid) > 0) {
        return 2;
    }

    return 0;
}

const std::string &QuestLog::get_data(int16_t qid) const {
    static const std::string empty;

    auto it = started_.find(qid);

    return it != started_.end() ? it->second : empty;
}

size_t QuestLog::get_completed_count() const {
    return completed_.size();
}

int16_t QuestLog::get_last_started() const {
    auto qend = started_.end();
    qend--;

    return qend->first;
}
}  // namespace ms
