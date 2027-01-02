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
#include "BodyDrawInfo.h"

#include <imgwz/wz.hpp>

#include "Body.h"
#include "../../Constants.h"

namespace ms {
namespace {
// 光速拳's `fist` marks all 22 post-windup frames positive, but only six are actual strikes:
// 3-4, 6-7, 9-10, 12-13 and 17-18 are the punch contact + hold pairs, and 24 is the finisher.
// The remaining frames are recoveries, spin/jump windups. Counting every positive frame put
// all six damage lines in frames 3-8.
// 英雄's 1121008 brandish1/brandish2 mark the whole follow-through of the second swing
// positive as well. Each cast is two strikes:
//   brandish1 frame 3 (swingOF contact, 360 ms) and frame 6 (stabOF contact, 720 ms)
//   brandish2 frame 2 (swingT3 contact, 240 ms) and frame 6 (swingTF contact, 720 ms)
// Counting every positive frame put both damage lines on the first swing.
bool is_strike_frame(const std::string &action, int frame) {
    if (action == "fist") {
        switch (frame) {
            case 3:
            case 6:
            case 9:
            case 12:
            case 17:
            case 24: return true;
            default: return false;
        }
    }

    if (action == "brandish1") {
        return frame == 3 || frame == 6;
    }

    if (action == "brandish2") {
        return frame == 2 || frame == 6;
    }

    return true;
}
}  // namespace

void BodyDrawInfo::init() {
    img::node bodynode = img::wz::character["00002000.img"];
    img::node headnode = img::wz::character["00012000.img"];

    for (const img::node &stancenode : bodynode) {
        std::string ststr = stancenode.name();

        uint16_t attackdelay = 0;

        for (int frame = 0; img::node framenode = stancenode[frame]; ++frame) {
            bool isaction =
                framenode["action"].data_type() == img::node::type::string;

            if (isaction) {
                BodyAction action = framenode;
                body_actions_[ststr][frame] = action;

                if (action.is_attack_frame() && is_strike_frame(ststr, frame)) {
                    attack_delays_[ststr].push_back(attackdelay);
                }

                attackdelay += action.get_delay();
            } else {
                Stance::Id stance = Stance::by_string(ststr);
                int16_t delay = framenode["delay"];

                if (delay <= 0) {
                    delay = 100;
                }

                stance_delays_[stance][frame] = delay;

                std::unordered_map<
                    Body::Layer,
                    std::unordered_map<std::string, Point<int16_t>>>
                    bodyshiftmap;

                for (const auto &partnode : framenode) {
                    std::string part = partnode.name();

                    if (part != "delay" && part != "face") {
                        std::string zstr = partnode["z"];
                        Body::Layer z = Body::layer_by_name(zstr);

                        for (const auto &mapnode : partnode["map"]) {
                            bodyshiftmap[z].emplace(mapnode.name(), mapnode);
                        }
                    }
                }

                img::node headmap = headnode[ststr][frame]["head"]["map"];

                for (const auto &mapnode : headmap) {
                    bodyshiftmap[Body::Layer::HEAD].emplace(mapnode.name(),
                                                            mapnode);
                }

                const auto body_layer =
                    bodyshiftmap.count(Body::Layer::BODY)
                        ? Body::Layer::BODY
                        : Body::Layer::BACK_BODY;
                const auto &bodyshifts = bodyshiftmap[body_layer];

                body_positions_[stance][frame] = bodyshifts.find("navel")
                                                     != bodyshifts.end()
                                                     ? bodyshifts.at("navel")
                                                     : Point<int16_t>{};
                neck_positions_[stance][frame] = bodyshifts.find("neck")
                                                     != bodyshifts.end()
                                                     ? bodyshifts.at("neck")
                                                     : Point<int16_t>{};

                Point<int16_t> arm_position = body_positions_[stance][frame];
                constexpr Body::Layer arm_layers[] = {
                    Body::Layer::ARM,
                    Body::Layer::ARM_OVER_HAIR,
                    Body::Layer::ARM_BELOW_HEAD,
                    Body::Layer::ARM_BELOW_HEAD_OVER_MAIL,
                    Body::Layer::ARM_OVER_HAIR_BELOW_WEAPON,
                };

                for (Body::Layer layer : arm_layers) {
                    auto layer_iter = bodyshiftmap.find(layer);

                    if (layer_iter == bodyshiftmap.end()) {
                        continue;
                    }

                    auto hand_iter = layer_iter->second.find("hand");
                    auto navel_iter = layer_iter->second.find("navel");

                    if (hand_iter != layer_iter->second.end()
                        && navel_iter != layer_iter->second.end()) {
                        arm_position = hand_iter->second - navel_iter->second
                                       + body_positions_[stance][frame];
                        break;
                    }
                }

                arm_positions_[stance][frame] = arm_position;

                hand_positions_[stance][frame] =
                    bodyshiftmap[Body::Layer::HAND_BELOW_WEAPON]["handMove"];
                head_positions_[stance][frame] =
                    bodyshifts.find("neck") != bodyshifts.end()
                        ? bodyshifts.at("neck")
                              - bodyshiftmap[Body::Layer::HEAD]["neck"]
                        : Point<int16_t>{};
                face_positions_[stance][frame] =
                    bodyshifts.find("neck") != bodyshifts.end()
                        ? bodyshifts.at("neck")
                              - bodyshiftmap[Body::Layer::HEAD]["neck"]
                              + bodyshiftmap[Body::Layer::HEAD]["brow"]
                        : Point<int16_t>{};
                hair_positions_[stance][frame] =
                    bodyshifts.find("neck") != bodyshifts.end()
                        ? bodyshiftmap[Body::Layer::HEAD]["brow"]
                              - bodyshiftmap[Body::Layer::HEAD]["neck"]
                              + bodyshifts.at("neck")
                        : Point<int16_t>{};
            }
        }
    }
}

Point<int16_t> BodyDrawInfo::get_body_position(Stance::Id stance,
                                               uint8_t frame) const {
    auto iter = body_positions_[stance].find(frame);

    if (iter == body_positions_[stance].end()) {
        return {};
    }

    return iter->second;
}

Point<int16_t> BodyDrawInfo::get_neck_position(Stance::Id stance,
                                               uint8_t frame) const {
    auto iter = neck_positions_[stance].find(frame);

    if (iter == neck_positions_[stance].end()) {
        return {};
    }

    return iter->second;
}

Point<int16_t> BodyDrawInfo::get_arm_position(Stance::Id stance,
                                              uint8_t frame) const {
    auto iter = arm_positions_[stance].find(frame);

    if (iter == arm_positions_[stance].end()) {
        return {};
    }

    return iter->second;
}

Point<int16_t> BodyDrawInfo::get_hand_position(Stance::Id stance,
                                               uint8_t frame) const {
    auto iter = hand_positions_[stance].find(frame);

    if (iter == hand_positions_[stance].end()) {
        return {};
    }

    return iter->second;
}

Point<int16_t> BodyDrawInfo::get_head_position(Stance::Id stance,
                                               uint8_t frame) const {
    auto iter = head_positions_[stance].find(frame);

    if (iter == head_positions_[stance].end()) {
        return {};
    }

    return iter->second;
}

Point<int16_t> BodyDrawInfo::get_hair_pos(Stance::Id stance,
                                          uint8_t frame) const {
    auto iter = hair_positions_[stance].find(frame);

    if (iter == hair_positions_[stance].end()) {
        return {};
    }

    return iter->second;
}

Point<int16_t> BodyDrawInfo::get_face_pos(Stance::Id stance,
                                          uint8_t frame) const {
    auto iter = face_positions_[stance].find(frame);

    if (iter == face_positions_[stance].end()) {
        return {};
    }

    return iter->second;
}

uint8_t BodyDrawInfo::next_frame(Stance::Id stance, uint8_t frame) const {
    if (stance_delays_[stance].count(frame + 1)) {
        return frame + 1;
    }

    return 0;
}

uint8_t BodyDrawInfo::get_last_frame(Stance::Id stance) const {
    uint8_t last = 0;

    for (const auto &entry : stance_delays_[stance]) {
        if (entry.first > last) {
            last = entry.first;
        }
    }

    return last;
}

uint16_t BodyDrawInfo::get_delay(Stance::Id stance, uint8_t frame) const {
    auto iter = stance_delays_[stance].find(frame);

    if (iter == stance_delays_[stance].end()) {
        return 100;
    }

    return iter->second;
}

uint16_t BodyDrawInfo::get_attack_delay(const std::string &action,
                                        size_t no) const {
    auto action_iter = attack_delays_.find(action);

    if (action_iter != attack_delays_.end() && !action_iter->second.empty()) {
        const std::vector<uint16_t> &delays = action_iter->second;

        if (no < delays.size()) {
            return delays[no];
        }

        // A skill can land more blows than its action has strike frames (4201005 at skill
        // level 21-30 hits 6 times while "savage" has 5). Keep the extra blows on the
        // multi-hit beat after the last frame instead of returning 0, which would land
        // them on the cast frame itself.
        return static_cast<uint16_t>(
            delays.back() + (no + 1 - delays.size()) * Constants::MULTI_HIT_SPREAD_MS);
    }

    return 0;
}

uint8_t BodyDrawInfo::next_action_frame(const std::string &action,
                                        uint8_t frame) const {
    auto action_iter = body_actions_.find(action);

    if (action_iter != body_actions_.end()) {
        if (action_iter->second.count(frame + 1)) {
            return frame + 1;
        }
    }

    return 0;
}

const BodyAction *BodyDrawInfo::get_action(const std::string &action,
                                           uint8_t frame) const {
    auto action_iter = body_actions_.find(action);

    if (action_iter != body_actions_.end()) {
        auto frame_iter = action_iter->second.find(frame);

        if (frame_iter != action_iter->second.end()) {
            return &(frame_iter->second);
        }
    }

    return nullptr;
}
}  // namespace ms
