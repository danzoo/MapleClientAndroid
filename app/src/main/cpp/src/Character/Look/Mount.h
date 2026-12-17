#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <imgwz/node.hpp>

#include "../../Graphics/Texture.h"
#include "Stance.h"

namespace ms {
// A mount drawn from Character/TamingMob/<itemid>.img. Each frame carries one
// canvas per layer, labelled tamingMobRear / tamingMobMid / tamingMobFront so
// the rear and middle layers go behind the rider and the front layer covers it.
class Mount {
public:
    Mount() = default;

    // Select the mount item, 0 detaches. Keeps the item id active even if the
    // archive is missing so riding restrictions still follow the server state.
    void set(int32_t itemid);
    void clear();

    bool is_active() const { return itemid_ != 0; }
    bool is_drawable() const { return data_ != nullptr; }
    int32_t get_itemid() const { return itemid_; }

    // Movement modifiers from TamingMob/<tamingMob>.img info, 100 when absent.
    int32_t get_speed() const;
    int32_t get_jump() const;

    // Whether this mount's archive carries the named climbing/riding action, i.e.
    // TamingMob/<itemid>.img has a non-empty node for it. A mount without the
    // "ladder" node cannot take its rider up a rope or ladder.
    bool has_action(const std::string &name) const;

    void update(Stance::Id stance,
                const std::string &action,
                uint16_t timestep);

    // Rider attachment point (WZ map/navel) of the current mount frame.
    Point<int16_t> get_navel() const;

    void draw_rear(const DrawArgument &args) const;
    void draw_front(const DrawArgument &args) const;

    void collect_textures(std::vector<const Texture *> &textures) const;

private:
    struct Frame {
        std::vector<Texture> rear;
        std::vector<Texture> mid;
        std::vector<Texture> front;
        Point<int16_t> navel{ 0, 0 };
        uint32_t delay = 100;
    };

    struct Action {
        std::vector<Frame> frames;
        bool loop = true;
    };

    struct Data {
        img::node src;
        int32_t speed = 100;
        int32_t jump = 100;
        std::unordered_map<std::string, Action> actions;
    };

    static Action load_action(const Data &data, const std::string &name);
    static std::string pick_action(const Data &data,
                                   Stance::Id stance,
                                   const std::string &look_action);
    const Action *get_action(Data &data, const std::string &name);
    void draw_layers(const DrawArgument &args, bool front) const;

    std::shared_ptr<Data> data_;
    int32_t itemid_ = 0;
    std::string action_name_;
    int32_t frame_ = 0;
    uint32_t elapsed_ = 0;
};
}  // namespace ms
