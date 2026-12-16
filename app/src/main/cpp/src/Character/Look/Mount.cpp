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
#include "Mount.h"

#include <algorithm>
#include <cstdio>
#include <unordered_map>
#include <utility>

#include <imgwz/wz.hpp>

#include "StringHandling.h"

namespace ms {
namespace {
bool is_looping_action(const std::string &name) {
    return name == "stand1" || name == "stand2" || name == "walk1"
           || name == "walk2" || name == "fly" || name == "prone"
           || name == "alert2" || name == "alert3" || name == "ladder"
           || name == "rope" || name == "tired";
}
}  // namespace

void Mount::set(int32_t itemid) {
    if (itemid == itemid_ && (itemid == 0 || data_)) {
        return;
    }

    clear();

    if (itemid <= 0) {
        return;
    }

    itemid_ = itemid;

    static std::unordered_map<int32_t, std::shared_ptr<Data>> cache;
    auto cached = cache.find(itemid);
    if (cached != cache.end()) {
        data_ = cached->second;
        return;
    }

    std::string path = "0" + std::to_string(itemid) + ".img";
    img::node src = img::wz::character["TamingMob"][path];
    if (!src) {
        return;
    }

    auto data = std::make_shared<Data>();
    data->src = src;

    int32_t type = static_cast<int32_t>(
        src["info"]["tamingMob"].get_integer(0));
    if (type > 0) {
        char statpath[32];
        std::snprintf(statpath, sizeof(statpath), "%04d.img", type);
        img::node info = img::wz::tamingmob[std::string(statpath)]["info"];
        data->speed = static_cast<int32_t>(info["speed"].get_integer(100));
        data->jump = static_cast<int32_t>(info["jump"].get_integer(100));
    }

    data_ = data;
    cache.emplace(itemid, data);
}

void Mount::clear() {
    data_.reset();
    itemid_ = 0;
    action_name_.clear();
    frame_ = 0;
    elapsed_ = 0;
}

int32_t Mount::get_speed() const {
    return data_ ? data_->speed : 100;
}

int32_t Mount::get_jump() const {
    return data_ ? data_->jump : 100;
}

bool Mount::has_action(const std::string &name) const {
    if (!data_) {
        return false;
    }
    img::node node = data_->src[name];
    return static_cast<bool>(node) && node.size() > 0;
}

bool Mount::can_climb() const {
    return has_action("ladder") || has_action("rope");
}

Mount::Action Mount::load_action(const Data &data, const std::string &name) {
    Action action;
    action.loop = is_looping_action(name);

    img::node node = data.src[name];
    if (!node) {
        return action;
    }

    std::vector<std::pair<int32_t, img::node>> ordered;
    for (const img::node &frame : node) {
        int32_t id = string_conversion::or_default<int32_t>(frame.name(), -1);
        if (id >= 0 && frame.data_type() == img::node::type::none
            && frame.size() > 0) {
            ordered.emplace_back(id, frame);
        }
    }
    std::sort(ordered.begin(), ordered.end(),
              [](const auto &left, const auto &right) {
                  return left.first < right.first;
              });

    for (const auto &entry : ordered) {
        const img::node &frame_node = entry.second;
        Frame frame;
        int64_t delay = frame_node["delay"].get_integer(100);
        frame.delay = static_cast<uint32_t>(std::max<int64_t>(delay, 1));

        for (const img::node &layer : frame_node) {
            if (layer.data_type() != img::node::type::bitmap) {
                continue;
            }

            img::node mapnode = layer["map"];
            if (mapnode) {
                Point<int16_t> navel = mapnode["navel"];
                if (navel.x() != 0 || navel.y() != 0) {
                    frame.navel = navel;
                }
            }

            std::string z = layer["z"];
            Texture texture(layer);
            if (z.find("Front") != std::string::npos
                || z.find("front") != std::string::npos) {
                frame.front.push_back(std::move(texture));
            } else if (z.find("Rear") != std::string::npos
                       || z.find("rear") != std::string::npos
                       || z.find("back") != std::string::npos
                       || z.find("Back") != std::string::npos) {
                frame.rear.push_back(std::move(texture));
            } else {
                frame.mid.push_back(std::move(texture));
            }
        }

        action.frames.push_back(std::move(frame));
    }

    return action;
}

std::string Mount::pick_action(const Data &data,
                               Stance::Id stance,
                               const std::string &look_action) {
    auto exists = [&data](const std::string &name) {
        img::node node = data.src[name];
        return static_cast<bool>(node) && node.size() > 0;
    };

    if (!look_action.empty() && exists(look_action)) {
        return look_action;
    }

    std::vector<const char *> candidates;
    switch (stance) {
        case Stance::Id::STAND1:
            candidates = { "stand1", "stand2" };
            break;
        case Stance::Id::STAND2:
            candidates = { "stand2", "stand1" };
            break;
        case Stance::Id::WALK1:
            candidates = { "walk1", "walk2", "fly", "stand1" };
            break;
        case Stance::Id::WALK2:
            candidates = { "walk2", "walk1", "fly", "stand1" };
            break;
        case Stance::Id::JUMP:
            candidates = { "jump", "fly", "stand1" };
            break;
        case Stance::Id::FLY:
            candidates = { "fly", "jump", "stand1" };
            break;
        case Stance::Id::PRONE:
        case Stance::Id::PRONESTAB:
            candidates = { "prone", "stand1" };
            break;
        case Stance::Id::ALERT:
            candidates = { "alert2", "alert", "stand1" };
            break;
        case Stance::Id::LADDER:
            candidates = { "ladder", "stand1" };
            break;
        case Stance::Id::ROPE:
            candidates = { "rope", "stand1" };
            break;
        case Stance::Id::SIT:
            candidates = { "sit", "stand1" };
            break;
        case Stance::Id::DEAD:
            candidates = { "prone", "stand1" };
            break;
        default:
            candidates = { "stand1", "stand2", "walk1", "jump" };
            break;
    }

    for (const char *candidate : candidates) {
        if (exists(candidate)) {
            return candidate;
        }
    }

    for (const char *candidate : { "stand1", "stand2", "walk1", "fly", "jump" }) {
        if (exists(candidate)) {
            return candidate;
        }
    }

    return {};
}

const Mount::Action *Mount::get_action(Data &data, const std::string &name) {
    auto iter = data.actions.find(name);
    if (iter == data.actions.end()) {
        iter = data.actions.emplace(name, load_action(data, name)).first;
    }
    return &iter->second;
}

void Mount::update(Stance::Id stance,
                   const std::string &action,
                   uint16_t timestep) {
    if (!data_) {
        return;
    }

    const std::string wanted = pick_action(*data_, stance, action);
    if (wanted != action_name_) {
        action_name_ = wanted;
        frame_ = 0;
        elapsed_ = 0;
    }

    if (action_name_.empty() || timestep == 0) {
        return;
    }

    const Action *current = get_action(*data_, action_name_);
    if (!current || current->frames.empty()) {
        return;
    }

    if (frame_ >= static_cast<int32_t>(current->frames.size())) {
        frame_ = 0;
        elapsed_ = 0;
    }

    elapsed_ += timestep;
    while (elapsed_ >= current->frames[frame_].delay) {
        elapsed_ -= current->frames[frame_].delay;
        if (frame_ + 1 < static_cast<int32_t>(current->frames.size())) {
            ++frame_;
        } else if (current->loop) {
            frame_ = 0;
        } else {
            elapsed_ = 0;
            break;
        }
    }
}

Point<int16_t> Mount::get_navel() const {
    if (!data_ || action_name_.empty()) {
        return { 0, 0 };
    }
    auto iter = data_->actions.find(action_name_);
    if (iter == data_->actions.end() || iter->second.frames.empty()) {
        return { 0, 0 };
    }
    if (frame_ < 0 || frame_ >= static_cast<int32_t>(iter->second.frames.size())) {
        return { 0, 0 };
    }
    return iter->second.frames[frame_].navel;
}

void Mount::draw_layers(const DrawArgument &args, bool front) const {
    if (!data_ || action_name_.empty()) {
        return;
    }

    auto iter = data_->actions.find(action_name_);
    if (iter == data_->actions.end() || iter->second.frames.empty()) {
        return;
    }

    const Action &action = iter->second;
    if (frame_ < 0 || frame_ >= static_cast<int32_t>(action.frames.size())) {
        return;
    }

    const Frame &frame = action.frames[frame_];
    if (!front) {
        for (const auto &texture : frame.rear) {
            texture.draw(args);
        }
        for (const auto &texture : frame.mid) {
            texture.draw(args);
        }
    } else {
        for (const auto &texture : frame.front) {
            texture.draw(args);
        }
    }
}

void Mount::draw_rear(const DrawArgument &args) const {
    draw_layers(args, false);
}

void Mount::draw_front(const DrawArgument &args) const {
    draw_layers(args, true);
}

void Mount::collect_textures(std::vector<const Texture *> &textures) const {
    if (!data_) {
        return;
    }

    for (const auto &[name, action] : data_->actions) {
        for (const auto &frame : action.frames) {
            for (const auto &texture : frame.rear) {
                textures.push_back(&texture);
            }
            for (const auto &texture : frame.mid) {
                textures.push_back(&texture);
            }
            for (const auto &texture : frame.front) {
                textures.push_back(&texture);
            }
        }
    }
}
}  // namespace ms
