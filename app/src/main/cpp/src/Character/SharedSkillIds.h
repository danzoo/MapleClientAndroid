// Generated from mapping.txt by tools shared-skill migration.
// Maps each migrated short skill ID to the exact original job IDs that owned it.
#pragma once

#include <cstddef>
#include <cstdint>

namespace ms {
namespace shared_skills {

struct Entry {
    int32_t id;
    const uint16_t* jobs;
    size_t job_count;
    uint16_t representative_job;
    bool fourth_job;
};

inline constexpr uint16_t kJobs0[] = { 110, 120 };
inline constexpr uint16_t kJobs1[] = { 111, 121 };
inline constexpr uint16_t kJobs2[] = { 111, 121 };
inline constexpr uint16_t kJobs3[] = { 110, 120 };
inline constexpr uint16_t kJobs4[] = { 112, 122, 132 };
inline constexpr uint16_t kJobs5[] = { 112, 122 };
inline constexpr uint16_t kJobs6[] = { 112, 122, 132 };
inline constexpr uint16_t kJobs7[] = { 112, 122, 132 };
inline constexpr uint16_t kJobs8[] = { 110, 120 };
inline constexpr uint16_t kJobs9[] = { 112, 122, 132 };
inline constexpr uint16_t kJobs10[] = { 110, 120 };
inline constexpr uint16_t kJobs11[] = { 111, 121, 131 };
inline constexpr uint16_t kJobs12[] = { 210, 220, 230 };
inline constexpr uint16_t kJobs13[] = { 211, 221 };
inline constexpr uint16_t kJobs14[] = { 212, 222, 232 };
inline constexpr uint16_t kJobs15[] = { 210, 220 };
inline constexpr uint16_t kJobs16[] = { 210, 220, 230 };
inline constexpr uint16_t kJobs17[] = { 212, 222, 232 };
inline constexpr uint16_t kJobs18[] = { 210, 220 };
inline constexpr uint16_t kJobs19[] = { 211, 221 };
inline constexpr uint16_t kJobs20[] = { 212, 222, 232 };
inline constexpr uint16_t kJobs21[] = { 211, 221 };
inline constexpr uint16_t kJobs22[] = { 311, 321 };
inline constexpr uint16_t kJobs23[] = { 311, 321 };
inline constexpr uint16_t kJobs24[] = { 311, 321 };
inline constexpr uint16_t kJobs25[] = { 312, 322 };
inline constexpr uint16_t kJobs26[] = { 312, 322 };
inline constexpr uint16_t kJobs27[] = { 310, 320 };
inline constexpr uint16_t kJobs28[] = { 320, 322 };
inline constexpr uint16_t kJobs29[] = { 311, 321 };
inline constexpr uint16_t kJobs30[] = { 412, 422 };
inline constexpr uint16_t kJobs31[] = { 410, 420 };
inline constexpr uint16_t kJobs32[] = { 412, 422 };
inline constexpr uint16_t kJobs33[] = { 412, 422 };
inline constexpr uint16_t kJobs34[] = { 412, 422 };
inline constexpr uint16_t kJobs35[] = { 410, 420 };
inline constexpr uint16_t kJobs36[] = { 112, 122, 132, 212, 222, 232, 312, 322, 412, 422, 512, 522 };
inline constexpr uint16_t kJobs37[] = { 112, 122, 132, 212, 222, 232, 312, 322, 412, 422, 512, 522 };

inline constexpr Entry kEntries[] = {
    { 10000, kJobs0, 2, 110, false },  // 精准剑
    { 10001, kJobs1, 2, 111, false },  // 魔力恢复
    { 10002, kJobs2, 2, 111, false },  // 盾防精通
    { 10003, kJobs3, 2, 110, false },  // 终极武装
    { 10004, kJobs4, 3, 112, true },  // 阿基里斯
    { 10005, kJobs5, 2, 112, true },  // 寒冰掌
    { 11001, kJobs6, 3, 112, true },  // 磁石
    { 11002, kJobs7, 3, 112, true },  // 稳如泰山
    { 11004, kJobs8, 2, 110, false },  // 快速剑
    { 11006, kJobs9, 3, 112, true },  // 突进
    { 11007, kJobs10, 2, 110, false },  // 伤害反击
    { 11008, kJobs11, 3, 111, false },  // 防御崩坏
    { 20000, kJobs12, 3, 210, false },  // 魔力吸收
    { 20001, kJobs13, 2, 211, false },  // 魔力激化
    { 21001, kJobs14, 3, 212, true },  // 创世之破
    { 21002, kJobs15, 2, 210, false },  // 精神力
    { 21003, kJobs16, 3, 210, false },  // 快速移动
    { 21004, kJobs17, 3, 212, true },  // 魔法反击
    { 21005, kJobs18, 2, 210, false },  // 缓速术
    { 21006, kJobs19, 2, 211, false },  // 封印术
    { 21007, kJobs20, 3, 212, true },  // 终极无限
    { 21008, kJobs21, 2, 211, false },  // 魔法狂暴
    { 30000, kJobs22, 2, 311, false },  // 疾风步
    { 30001, kJobs23, 2, 311, false },  // 贯穿箭
    { 31002, kJobs24, 2, 311, false },  // 替身术
    { 31003, kJobs25, 2, 312, true },  // 火眼晶晶
    { 31004, kJobs26, 2, 312, true },  // 飞龙冲击波
    { 31005, kJobs27, 2, 310, false },  // 无形箭
    { 31006, kJobs28, 2, 320, true },  // 穿透箭
    { 31007, kJobs29, 2, 311, false },  // 箭扫射
    { 40002, kJobs30, 2, 412, true },  // 假动作
    { 40003, kJobs31, 2, 410, false },  // 恢复术
    { 40005, kJobs32, 2, 412, true },  // 武器用毒液
    { 41003, kJobs33, 2, 412, true },  // 挑衅
    { 41004, kJobs34, 2, 412, true },  // 忍者伏击
    { 41005, kJobs35, 2, 410, false },  // 轻功
    { 66601, kJobs36, 12, 112, true },  // 冒险岛勇士
    { 66602, kJobs37, 12, 112, true },  // 勇士的意志
};
inline constexpr size_t kEntryCount = sizeof(kEntries) / sizeof(kEntries[0]);

inline bool is_shared(int32_t id) {
    return (id >= 10000 && id <= 59999) || (id >= 66600 && id <= 66699);
}

inline const Entry* find(int32_t id) {
    for (const Entry& e : kEntries) {
        if (e.id == id) {
            return &e;
        }
    }
    return nullptr;
}

inline bool is_for_job(int32_t id, uint16_t job) {
    const Entry* e = find(id);
    if (!e) {
        return false;
    }
    for (size_t i = 0; i < e->job_count; i++) {
        if (e->jobs[i] == job) {
            return true;
        }
    }
    return false;
}

inline bool is_fourth_job(int32_t id) {
    const Entry* e = find(id);
    return e && e->fourth_job;
}

inline uint16_t representative_job(int32_t id) {
    const Entry* e = find(id);
    return e ? e->representative_job : static_cast<uint16_t>(id / 10000);
}

template <typename Fn>
inline void for_job(uint16_t job, Fn fn) {
    for (const Entry& e : kEntries) {
        for (size_t i = 0; i < e.job_count; i++) {
            if (e.jobs[i] == job) {
                fn(e.id);
                break;
            }
        }
    }
}

inline bool can_use(int32_t id, uint16_t job) {
    return is_shared(id) ? is_for_job(id, job) : (id / 10000 == job);
}

}  // namespace shared_skills
}  // namespace ms
