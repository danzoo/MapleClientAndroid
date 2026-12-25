#include "Party.h"

#include <algorithm>

namespace ms {
Party &Party::get() {
    static Party instance;
    return instance;
}

void Party::reset() {
    members_.clear();
    id_ = 0;
    leader_id_ = 0;
    revision_++;
}

void Party::set_status(std::vector<PartyMember> members, int32_t leader_id) {
    for (PartyMember &member : members) {
        const PartyMember *old = find_member(member.id);

        if (old && old->hp_known && old->online && member.online
            && old->mapid == member.mapid) {
            member.hp = old->hp;
            member.maxhp = old->maxhp;
            member.hp_known = true;
        }
    }

    members_ = std::move(members);
    leader_id_ = leader_id;
    revision_++;
}

void Party::set_leader(int32_t leader_id) {
    if (leader_id_ != leader_id) {
        leader_id_ = leader_id;
        revision_++;
    }
}

void Party::set_member_hp(int32_t cid, int32_t hp, int32_t maxhp) {
    for (PartyMember &member : members_) {
        if (member.id == cid) {
            member.hp = hp;
            member.maxhp = maxhp;
            member.hp_known = true;
            return;
        }
    }
}

const PartyMember *Party::find_member(int32_t cid) const {
    auto iter = std::find_if(members_.begin(), members_.end(),
                             [cid](const PartyMember &member) {
                                 return member.id == cid;
                             });

    return iter != members_.end() ? &*iter : nullptr;
}
}  // namespace ms
