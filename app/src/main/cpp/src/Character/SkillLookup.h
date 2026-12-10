// Route skill IDs to the right Skill.wz .img and string key.
//
// Normal skills keep the classic 7-digit form (job id in the first 3 digits).
// Shared skills migrated into 1.img..5.img / 666.img use the short 5-digit ID
// verbatim as the node name, so the file cannot be derived from the first
// three digits any more.
#pragma once

#include <cstdint>
#include <string>

#include "../Util/StringHandling.h"

namespace ms {
namespace skill_lookup {
inline bool is_shared(int32_t id) {
    return (id >= 10000 && id <= 59999) || (id >= 66600 && id <= 66699);
}

inline std::string string_id(int32_t id) {
    return is_shared(id) ? std::to_string(id) : string_format::extend_id(id, 7);
}

inline std::string img_stem(int32_t id) {
    if (id >= 66600 && id <= 66699) {
        return "666";
    }
    if (is_shared(id)) {
        return std::to_string(id / 10000);
    }
    return string_format::extend_id(id, 7).substr(0, 3);
}

inline std::string img_name(int32_t id) {
    return img_stem(id) + ".img";
}
}  // namespace skill_lookup
}  // namespace ms
