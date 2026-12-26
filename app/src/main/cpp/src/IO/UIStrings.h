// 界面静态文字集中定义：窗口标题、按钮文字、面板标题与字段标签。
// 只放固定不变的 UI 文案；来自 WZ/服务端的数据以及对话框消息不在此处。
#pragma once

namespace ms::UIStrings {
// 双语文案：中文 + 英文，由 current_language 统一选择；后续语言切换功能直接改这个值。
enum class Language { CHINESE, ENGLISH };

struct Bilingual {
    const char *zh;
    const char *en;
};

inline Language current_language = Language::CHINESE;

inline const char *text(const Bilingual &entry) {
    return current_language == Language::ENGLISH ? entry.en : entry.zh;
}

namespace WindowTitle {
inline constexpr const char *SYSTEM_WINDOW = "SYSTEM";
inline constexpr const char *GAMEPAD_SETTINGS = "按钮设置";
inline constexpr const char *GAMEPAD_CONTROL_SUFFIX = " 设置";
}  // namespace WindowTitle

namespace Arrow {
inline constexpr const char *UP = "↑";
inline constexpr const char *RIGHT = "→";
inline constexpr const char *DOWN = "↓";
inline constexpr const char *LEFT = "←";
}  // namespace Arrow

namespace Shop {
inline constexpr const char *EXIT = "离开";
inline constexpr const char *BUY = "购买";
inline constexpr const char *SELL = "出售";
inline constexpr const char *RECHARGE_PREFIX = "补充：";
inline constexpr const char *MESO_SUFFIX = " meso";
}  // namespace Shop

namespace Inventory {
inline constexpr const char *SORT = "排序";
inline constexpr const char *GATHER = "集合";
inline constexpr const char *ACTION_EQUIP = "装备";
inline constexpr const char *ACTION_USE = "使用";
inline constexpr const char *ACTION_PET = "召唤/召回";
inline constexpr const char *ACTION_RENAME = "改名";
inline constexpr const char *ACTION_DROP = "丢掉";
}  // namespace Inventory

namespace Pet {
inline constexpr const char *SUMMON = "召唤";
inline constexpr const char *RECALL = "召回";
}  // namespace Pet

namespace SystemButton {
inline constexpr const char *ITEMS = "道具";
inline constexpr const char *STATS = "能力值";
inline constexpr const char *EQUIPMENT = "装备";
inline constexpr const char *SKILLS = "技能";
inline constexpr const char *JUMP = "跳跃";
inline constexpr const char *ATTACK = "攻击";
inline constexpr const char *PICKUP = "捡取";
inline constexpr const char *MAIN_MENU = "系统";
inline constexpr const char *CHANGE_CHANNEL = "切换频道";
inline constexpr const char *CHANGE_CHARACTER = "切换人物";
inline constexpr const char *FRIENDS = "好友";
inline constexpr const char *PARTY = "组队";
inline constexpr const char *GUILD = "工会";
inline constexpr const char *QUEST_LOG = "任务";
inline constexpr const char *SAY = "对所有人";
inline constexpr const char *FRIENDS_CHAT = "对好友";
inline constexpr const char *PARTY_CHAT = "对组队";
inline constexpr const char *GUILD_CHAT = "对公会";
inline constexpr const char *ALLIANCE_CHAT = "对联盟";
inline constexpr const char *WHISPER = "悄悄话";
}  // namespace SystemButton

namespace Gamepad {
inline constexpr const char *EDIT_HINT = "拖拽摆放位置，点按钮选项，点时钟退出";
inline constexpr const char *TOGGLE_HIDDEN = "已隐藏，点击显示";
inline constexpr const char *TOGGLE_SHOWN = "显示中，点击隐藏";
inline constexpr const char *UNBIND = "取消绑定";
inline constexpr const char *HIDE_DIRS_ON = "隐藏方位按钮：开";
inline constexpr const char *HIDE_DIRS_OFF = "隐藏方位按钮：关";
inline constexpr const char *OPACITY_PREFIX = "透明度 ";
inline constexpr const char *SIZE_PREFIX = "大小 ";
inline constexpr const char *CLOCK_ALPHA_PREFIX = "时钟背景 ";
inline constexpr const char *BGM_VOLUME_PREFIX = "BGM 音量 ";
inline constexpr const char *SFX_VOLUME_PREFIX = "效果音量 ";
inline constexpr const char *STICK_LEFT_PREFIX = "左摇杆 ";
inline constexpr const char *STICK_RIGHT_PREFIX = "右摇杆 ";
inline constexpr const char *FILTER_TITLE = "滤镜";
inline constexpr const char *FILTER_LABELS[] = {
    "关闭", "DLS",
};

inline constexpr const char *BUTTON_LABELS[] = {
    "^", ">", "v", "<", "L1", "L2", "R1", "R2", "X", "Y", "A", "B",
    "Selct", "Start", "L3", "R3", "View",
};

inline constexpr const char *BUTTON_BADGE_LABELS[] = {
    "^", ">", "v", "<", "L1", "L2", "R1", "R2", "X", "Y", "A", "B",
    "Selct", "ST", "L3", "R3", "View",
};

inline constexpr const char *STICK_DIR_LABELS[] = {
    Arrow::UP, Arrow::RIGHT, Arrow::DOWN, Arrow::LEFT,
};

// 顺序与 VirtualGamepad::CONTROL_COUNT 一一对应。
inline constexpr const char *CONTROL_NAMES[] = {
    "十字键 上", "十字键 右", "十字键 下", "十字键 左",
    "L1", "L2", "R1", "R2",
    "X", "Y", "A", "B",
    "选择键",
    "左摇杆",   // CONTROL_LEFT_STICK
    "开始键",   // CONTROL_START
    "L3",       // CONTROL_L3
    "R3",       // CONTROL_R3
    "右摇杆",   // CONTROL_RIGHT_STICK
    "",         // CONTROL_CLOCK
    "视图",     // CONTROL_VIEW
};
}  // namespace Gamepad

namespace Stats {
inline constexpr const char *DETAIL_CAPTIONS[] = {
    "物理攻击力", "魔法攻击力", "最终伤害",   "暴击率",     "暴击伤害",
    "首领伤害",   "无视防御力", "命中率",     "回避率",     "物理防御力",
    "魔法防御力", "伤害抗性",   "击退抗性",   "状态抗性",   "移动速度",
    "跳跃力",     "武器熟练度",
};
}  // namespace Stats

namespace Quest {
inline constexpr const char *STATE_AVAILABLE = "AVAILABLE";
inline constexpr const char *STATE_IN_PROGRESS = "IN PROGRESS";
inline constexpr const char *STATE_COMPLETED = "COMPLETED";
inline constexpr const char *LEVEL_PREFIX = "等级：Lv.";
inline constexpr const char *EXP_REWARD_PREFIX = "经验值 +";
inline constexpr const char *MESO_REWARD_PREFIX = "金币 +";
}  // namespace Quest

namespace Gender {
inline constexpr const char *MALE = "Male";
inline constexpr const char *FEMALE = "Female";
}  // namespace Gender

namespace Tooltip {
inline constexpr const char *TYPE_PREFIX = "类型：";
inline constexpr const char *ATTACK_SPEED_PREFIX = "攻击速度：";
inline constexpr const char *REMAINING_UPGRADES_PREFIX = "剩余强化次数：";
inline constexpr const char *VICIOUS_HAMMER_PREFIX = "强化锤使用次数：";
inline constexpr const char *VICIOUS_LIMIT_SUFFIX = "（上限）";
inline constexpr const char *MALE_SUFFIX = "（男）";
inline constexpr const char *FEMALE_SUFFIX = "（女）";
inline constexpr const char *ATTACK_INCREASE = "攻击提升";

inline constexpr const char *POTENTIAL_UNKNOWN = "（未知潜能）";
inline constexpr const char *POTENTIAL_RARE = "（稀有潜能）";
inline constexpr const char *POTENTIAL_EPIC = "（史诗潜能）";
inline constexpr const char *POTENTIAL_UNIQUE = "（独特潜能）";
inline constexpr const char *POTENTIAL_LEGENDARY = "（传说潜能）";

inline constexpr const char *QUALITY_UNIQUE_UNTRADABLE = "唯一，不可交易";
inline constexpr const char *QUALITY_UNIQUE = "唯一道具";
inline constexpr const char *QUALITY_UNTRADABLE = "不可交易";

inline constexpr const char *REQUIRED_LEVEL_PREFIX = "需要等级：";
inline constexpr const char *PET_LEVEL_PREFIX = "等级：Lv. ";
inline constexpr const char *PET_CLOSENESS_PREFIX = "  亲密度：";
inline constexpr const char *PET_FULLNESS_PREFIX = "  饱食度：";
inline constexpr const char *PET_NAME_PREFIX = "名字：";

inline constexpr const char *CURRENT_LEVEL_PREFIX = "[当前等级 : ";
inline constexpr const char *NEXT_LEVEL_PREFIX = "[下一等级 : ";
inline constexpr const char *MAX_LEVEL_TAG = "最高等级";
}  // namespace Tooltip

namespace Creation {
// 顺序与 UIExplorerCreation 的选项行一一对应；索引 3 是发色色块行，没有标签。
inline constexpr Bilingual ROW_TITLES[] = {
    {"脸型", "FACE"},
    {"眼色", "EYE COLOR"},
    {"发型", "HAIR STYLE"},
    {"", ""},
    {"肤色", "SKIN COLOR"},
    {"服装", "OUTFIT"},
    {"鞋子", "SHOES"},
    {"武器", "WEAPON"},
};

// 索引即脸型 ID 百位上的眼色编号。
inline constexpr Bilingual FACE_COLORS[] = {
    {"黑色", "Black"},
    {"蓝色", "Blue"},
    {"红色", "Red"},
    {"绿色", "Green"},
    {"褐色", "Brown"},
    {"宝蓝色", "Sapphire"},
    {"紫色", "Purple"},
    {"淡紫色", "Lavender"},
    {"白色", "White"},
};
}  // namespace Creation

namespace Skin {
// 顺序与 Body 的肤色编号 0..11 一一对应，空项表示没有该肤色的名称。
inline constexpr Bilingual SKIN_COLORS[] = {
    {"浅色", "Light"},
    {"小麦色", "Tan"},
    {"深色", "Dark"},
    {"苍白", "Pale"},
    {"蓝色", "Blue"},
    {"绿色", "Green"},
    {"", ""},
    {"", ""},
    {"", ""},
    {"灰色", "Grey"},
    {"粉色", "Pink"},
    {"红色", "Red"},
};
}  // namespace Skin
}  // namespace ms::UIStrings
