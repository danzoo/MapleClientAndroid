#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ms {
struct PartyMember {
    int32_t id = 0;
    std::string name;
    int32_t job = 0;
    int32_t level = 0;
    int32_t channel = -2;
    int32_t mapid = 0;
    int32_t hp = 0;
    int32_t maxhp = 0;
    bool online = false;
    bool hp_known = false;
};

// The client's view of the party the player is in. Filled from the server's party status
// packets and read by the user list window.
class Party {
public:
    static Party &get();

    void reset();

    void set_id(int32_t id) {
        id_ = id;
    }

    int32_t id() const {
        return id_;
    }

    void set_status(std::vector<PartyMember> members, int32_t leader_id);

    void set_leader(int32_t leader_id);

    void set_member_hp(int32_t cid, int32_t hp, int32_t maxhp);

    bool in_party() const {
        return !members_.empty();
    }

    const std::vector<PartyMember> &members() const {
        return members_;
    }

    const PartyMember *find_member(int32_t cid) const;

    int32_t leader_id() const {
        return leader_id_;
    }

    bool is_leader(int32_t cid) const {
        return cid != 0 && leader_id_ == cid;
    }

    uint32_t revision() const {
        return revision_;
    }

private:
    std::vector<PartyMember> members_;
    int32_t id_ = 0;
    int32_t leader_id_ = 0;
    uint32_t revision_ = 0;
};
}  // namespace ms
