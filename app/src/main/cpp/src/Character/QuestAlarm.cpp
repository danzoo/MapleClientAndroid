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
#include "QuestAlarm.h"

#include <imgwz/wz.hpp>

#include <algorithm>
#include <string>
#include <tuple>
#include <utility>

#include "../Gameplay/Stage.h"
#include "../IO/KeyConfig.h"
#include "../IO/KeyType.h"
#include "../Net/Packets/PlayerPackets.h"
#include "Player.h"
#include "QuestLog.h"

namespace ms {
namespace {
std::vector<int16_t> tracked_;
std::vector<int16_t> dismissed_;
bool auto_track_ = true;
bool minimized_ = false;
bool shown_ = false;
bool has_position_ = false;
Point<int16_t> position_;
uint32_t position_revision_ = 0;
int32_t owner_cid_ = 0;
uint32_t revision_ = 0;
bool server_ready_ = false;

bool incoming_state_seen_ = false;
bool incoming_position_seen_ = false;
uint32_t incoming_state_bits_ = 0;
Point<int16_t> incoming_position_;
std::vector<int16_t> incoming_tracked_;

bool contains(const std::vector<int16_t> &list, int16_t qid) {
    return std::find(list.begin(), list.end(), qid) != list.end();
}

bool erase(std::vector<int16_t> &list, int16_t qid) {
    const auto end = std::remove(list.begin(), list.end(), qid);
    const bool found = end != list.end();
    list.erase(end, list.end());
    return found;
}

bool has_quest_info(int16_t qid) {
    img::node info = img::wz::quest["QuestInfo.img"][std::to_string(qid)];
    return !std::string(info["name"]).empty();
}

std::vector<int16_t> active_started_quests(const QuestLog &quests) {
    std::vector<int16_t> ids;

    auto add = [&ids, &quests](int16_t qid) {
        if (qid > 0 && quests.get_status(qid) == 1 && has_quest_info(qid)
            && !contains(ids, qid)) {
            ids.push_back(qid);
        }
    };

    for (const auto &entry : quests.get_started()) {
        add(entry.first);
    }

    for (const auto &entry : quests.get_in_progress()) {
        add(entry.first);
    }

    return ids;
}

uint32_t pack_pair(int16_t low, int16_t high) {
    return static_cast<uint16_t>(low)
           | (static_cast<uint32_t>(static_cast<uint16_t>(high)) << 16);
}

uint32_t pack_position(Point<int16_t> position) {
    return pack_pair(position.x(), position.y());
}

uint32_t state_bits() {
    return (shown_ ? 1u : 0u) | (minimized_ ? 2u : 0u)
           | (auto_track_ ? 4u : 0u);
}

void push_state() {
    if (!server_ready_ || owner_cid_ == 0) {
        return;
    }

    std::vector<std::tuple<KeyConfig::Key, KeyType::Id, int32_t>> rows;
    rows.reserve(2 + static_cast<size_t>(QuestAlarm::KEYMAP_TRACKED_ROWS));

    rows.emplace_back(KeyConfig::actionbyid(QuestAlarm::KEYMAP_STATE_KEY),
                      static_cast<KeyType::Id>(QuestAlarm::KEYMAP_ROW_TYPE),
                      static_cast<int32_t>(state_bits()));

    if (has_position_) {
        rows.emplace_back(
            KeyConfig::actionbyid(QuestAlarm::KEYMAP_POSITION_KEY),
            static_cast<KeyType::Id>(QuestAlarm::KEYMAP_ROW_TYPE),
            static_cast<int32_t>(pack_position(position_)));
    } else {
        rows.emplace_back(KeyConfig::actionbyid(QuestAlarm::KEYMAP_POSITION_KEY),
                          KeyType::Id::NONE,
                          0);
    }

    for (int32_t row = 0; row < QuestAlarm::KEYMAP_TRACKED_ROWS; row++) {
        const size_t first = static_cast<size_t>(row * 2);
        const int16_t a = first < tracked_.size() ? tracked_[first] : 0;
        const int16_t b = first + 1 < tracked_.size() ? tracked_[first + 1] : 0;
        const int32_t key = QuestAlarm::KEYMAP_TRACKED_FIRST_KEY + row;

        if (a != 0 || b != 0) {
            rows.emplace_back(KeyConfig::actionbyid(key),
                              static_cast<KeyType::Id>(QuestAlarm::KEYMAP_ROW_TYPE),
                              static_cast<int32_t>(pack_pair(a, b)));
        } else {
            rows.emplace_back(KeyConfig::actionbyid(key),
                              KeyType::Id::NONE,
                              0);
        }
    }

    ChangeKeyMapPacket(rows).dispatch();
}

void bump() {
    revision_++;
}
}  // namespace

void QuestAlarm::sync(Player &player) {
    bool changed = false;

    if (player.get_cid() != owner_cid_) {
        owner_cid_ = player.get_cid();
        tracked_.clear();
        dismissed_.clear();
        auto_track_ = true;
        minimized_ = false;
        shown_ = false;
        has_position_ = false;
        position_ = Point<int16_t>();
        position_revision_++;
        server_ready_ = false;
        changed = true;
    }

    QuestLog &quests = player.get_quests();

    auto active = [&quests](int16_t qid) {
        return quests.get_status(qid) == 1;
    };

    for (size_t i = 0; i < tracked_.size();) {
        if (active(tracked_[i])) {
            ++i;
        } else {
            tracked_.erase(tracked_.begin() + static_cast<std::ptrdiff_t>(i));
            changed = true;
        }
    }

    // A manually removed quest stays out of the list until it finishes or is restarted;
    // only then can auto-tracking pick it up again.
    for (size_t i = 0; i < dismissed_.size();) {
        if (active(dismissed_[i])) {
            ++i;
        } else {
            dismissed_.erase(dismissed_.begin() + static_cast<std::ptrdiff_t>(i));
            changed = true;
        }
    }

    bool added = false;

    if (auto_track_) {
        for (int16_t qid : active_started_quests(quests)) {
            if (tracked_.size() >= MAX_TRACKED) {
                break;
            }

            if (contains(tracked_, qid) || contains(dismissed_, qid)) {
                continue;
            }

            tracked_.push_back(qid);
            added = true;
            changed = true;
        }
    }

    if (added && !shown_) {
        shown_ = true;
        changed = true;
    }

    if (tracked_.empty() && shown_) {
        shown_ = false;
        changed = true;
    }

    if (changed) {
        bump();

        if (server_ready_) {
            push_state();
        }
    }
}

const std::vector<int16_t> &QuestAlarm::tracked() {
    return tracked_;
}

bool QuestAlarm::is_tracked(int16_t qid) {
    return contains(tracked_, qid);
}

bool QuestAlarm::track(int16_t qid) {
    if (is_tracked(qid)) {
        return true;
    }

    if (qid <= 0 || tracked_.size() >= MAX_TRACKED || !has_quest_info(qid)) {
        return false;
    }

    erase(dismissed_, qid);
    tracked_.push_back(qid);
    shown_ = true;
    bump();

    if (server_ready_) {
        push_state();
    }

    return true;
}

void QuestAlarm::untrack(int16_t qid) {
    if (!erase(tracked_, qid)) {
        return;
    }

    if (!contains(dismissed_, qid)) {
        dismissed_.push_back(qid);
    }

    if (tracked_.empty()) {
        shown_ = false;
    }

    bump();

    if (server_ready_) {
        push_state();
    }
}

bool QuestAlarm::auto_track() {
    return auto_track_;
}

void QuestAlarm::set_auto_track(bool enabled) {
    if (auto_track_ == enabled) {
        return;
    }

    auto_track_ = enabled;
    bump();

    if (server_ready_) {
        push_state();
    }
}

bool QuestAlarm::minimized() {
    return minimized_;
}

void QuestAlarm::set_minimized(bool minimized) {
    if (minimized_ == minimized) {
        return;
    }

    minimized_ = minimized;
    bump();

    if (server_ready_) {
        push_state();
    }
}

bool QuestAlarm::shown() {
    return shown_;
}

bool QuestAlarm::has_position() {
    return has_position_;
}

Point<int16_t> QuestAlarm::position() {
    return position_;
}

void QuestAlarm::adopt_position(Point<int16_t> position) {
    if (has_position_) {
        return;
    }

    position_ = position;
    has_position_ = true;
    position_revision_++;
}

void QuestAlarm::set_position(Point<int16_t> position) {
    if (has_position_ && position_ == position) {
        return;
    }

    position_ = position;
    has_position_ = true;
    position_revision_++;

    if (server_ready_) {
        push_state();
    }
}

uint32_t QuestAlarm::position_revision() {
    return position_revision_;
}

uint32_t QuestAlarm::get_revision() {
    return revision_;
}

bool QuestAlarm::owns_keymap_row(int32_t key) {
    return key >= KEYMAP_FIRST_KEY && key < KEYMAP_END;
}

void QuestAlarm::begin_keymap() {
    incoming_state_seen_ = false;
    incoming_position_seen_ = false;
    incoming_state_bits_ = 0;
    incoming_position_ = Point<int16_t>();
    incoming_tracked_.clear();
    server_ready_ = false;
}

void QuestAlarm::assign_key(int32_t key, uint8_t type, int32_t action) {
    if (type == 0) {
        return;
    }

    if (key == KEYMAP_STATE_KEY) {
        incoming_state_seen_ = true;
        incoming_state_bits_ = static_cast<uint32_t>(action);
        return;
    }

    if (key == KEYMAP_POSITION_KEY) {
        incoming_position_seen_ = true;
        incoming_position_ = Point<int16_t>(
            static_cast<int16_t>(action & 0xFFFF),
            static_cast<int16_t>((action >> 16) & 0xFFFF));
        return;
    }

    if (key >= KEYMAP_TRACKED_FIRST_KEY
        && key < KEYMAP_TRACKED_FIRST_KEY + KEYMAP_TRACKED_ROWS) {
        const uint32_t bits = static_cast<uint32_t>(action);
        const int16_t a = static_cast<int16_t>(bits & 0xFFFF);
        const int16_t b = static_cast<int16_t>((bits >> 16) & 0xFFFF);

        if (a > 0) {
            incoming_tracked_.push_back(a);
        }

        if (b > 0) {
            incoming_tracked_.push_back(b);
        }
    }
}

void QuestAlarm::finish_keymap() {
    if (owner_cid_ == 0) {
        return;
    }

    Player &player = Stage::get().get_player();
    QuestLog &quests = player.get_quests();
    bool changed = false;

    if (incoming_state_seen_) {
        const bool shown = (incoming_state_bits_ & 1u) != 0;
        const bool minimized = (incoming_state_bits_ & 2u) != 0;
        const bool auto_track = (incoming_state_bits_ & 4u) != 0;

        std::vector<int16_t> restored;

        for (int16_t qid : incoming_tracked_) {
            if (restored.size() >= MAX_TRACKED) {
                break;
            }

            if (qid <= 0 || quests.get_status(qid) != 1
                || !has_quest_info(qid) || contains(restored, qid)) {
                continue;
            }

            restored.push_back(qid);
        }

        tracked_ = std::move(restored);
        dismissed_.clear();

        if (auto_track) {
            for (int16_t qid : active_started_quests(quests)) {
                if (!contains(tracked_, qid)) {
                    dismissed_.push_back(qid);
                }
            }
        }

        shown_ = shown && !tracked_.empty();
        minimized_ = minimized;
        auto_track_ = auto_track;
        changed = true;
    } else if (tracked_.empty() && shown_) {
        shown_ = false;
        changed = true;
    }

    if (incoming_position_seen_) {
        if (!has_position_ || position_ != incoming_position_) {
            position_ = incoming_position_;
            has_position_ = true;
            position_revision_++;
            changed = true;
        }
    }

    server_ready_ = true;

    if (changed) {
        bump();
    }

    // A character with no saved quest-alarm rows yet uploads its current state (or its
    // default position when only the position row was missing) so the next login restores it.
    if (!incoming_state_seen_ || !incoming_position_seen_) {
        push_state();
    }
}
}  // namespace ms
