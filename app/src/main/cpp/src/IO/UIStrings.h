// 界面静态文字与提示文案集中定义：窗口标题、按钮文字、标签、状态提示、对话框与聊天提示。
// 所有硬编码的可见文案统一在此管理；来自 WZ/服务端的数据以及仅用于日志/断言的文本不在此处。
#pragma once

#include <array>
#include <cstdint>
#include <string>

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
inline constexpr const char *SYSTEM_WINDOW = "系统";
inline constexpr const char *GAMEPAD_SETTINGS = "按钮设置";
inline constexpr const char *GAMEPAD_CONTROL_SUFFIX = " 设置";
}  // namespace WindowTitle

namespace Arrow {
inline constexpr const char *UP = "↑";
inline constexpr const char *RIGHT = "→";
inline constexpr const char *DOWN = "↓";
inline constexpr const char *LEFT = "←";
}  // namespace Arrow

namespace StatLabel {
inline constexpr const char *STR = "力量";
inline constexpr const char *DEX = "敏捷";
inline constexpr const char *INT = "智力";
inline constexpr const char *LUK = "幸运";
inline constexpr const char *LUK_ALT = "运气";
inline constexpr const char *MAX_HP = "最大HP";
inline constexpr const char *MAX_MP = "最大MP";
inline constexpr const char *WATK = "物理攻击力";
inline constexpr const char *ATTACK = "攻击力";
inline constexpr const char *MAGIC = "魔法攻击力";
inline constexpr const char *WDEF = "物理防御力";
inline constexpr const char *DEFENSE = "防御力";
inline constexpr const char *MDEF = "魔法防御力";
inline constexpr const char *ACC = "命中率";
inline constexpr const char *AVOID = "闪避率";
inline constexpr const char *DODGE = "回避率";
inline constexpr const char *ATTACK_SPEED = "攻击速度";
inline constexpr const char *SPEED = "移动速度";
inline constexpr const char *SPEED_SHORT = "速度";
inline constexpr const char *JUMP = "跳跃力";
inline constexpr const char *CRITICAL = "暴击率";
inline constexpr const char *CRITICAL_DAMAGE = "暴击伤害";
inline constexpr const char *FINAL_DAMAGE = "最终伤害";
inline constexpr const char *BOSS_DAMAGE = "首领伤害";
inline constexpr const char *IGNORE_DEFENSE = "无视防御力";
inline constexpr const char *DAMAGE_RESISTANCE = "伤害抗性";
inline constexpr const char *KNOCKBACK_RESISTANCE = "击退抗性";
inline constexpr const char *STATUS_RESISTANCE = "状态抗性";
inline constexpr const char *WEAPON_MASTERY = "武器熟练度";
inline constexpr const char *SHELTER = "庇护";
}  // namespace StatLabel

namespace Shop {
inline constexpr const char *EXIT = "离开";
inline constexpr const char *BUY = "购买";
inline constexpr const char *SELL = "出售";
inline constexpr const char *RECHARGE_PREFIX = "补充：";
inline constexpr const char *MESO_SUFFIX = " 金币";
inline constexpr const char *SELL_QUESTION = "要出售多少个？";
inline constexpr const char *BUY_QUESTION = "要购买多少个？";
inline constexpr const char *BUY_CONFIRM = "确定要购买吗？";
inline constexpr const char *SELL_CONFIRM = "确定要出售吗？";

inline std::string sell_checked_confirm(int count) {
    return "确定要出售勾选的 " + std::to_string(count) + " 件物品吗？";
}
}  // namespace Shop

namespace Inventory {
inline constexpr const char *SORT = "排序";
inline constexpr const char *GATHER = "集合";
inline constexpr const char *ACTION_EQUIP = "装备";
inline constexpr const char *ACTION_UNEQUIP = "卸下";
inline constexpr const char *ACTION_USE = "使用";
inline constexpr const char *ACTION_OPEN = "打开";
inline constexpr const char *ACTION_RENAME = "改名";
inline constexpr const char *ACTION_DROP = "丢掉";
inline constexpr const char *DROP_UNTRADABLE = "该物品无法丢弃。";
inline constexpr const char *DROP_COUNT_QUESTION = "要丢弃多少个？";
inline constexpr const char *DROP_CONFIRM = "该物品丢弃后无法找回。\\n仍要丢弃吗？";
inline constexpr const char *DROP_MESO_QUESTION = "要丢弃多少金币？";
inline constexpr const char *ENTER_PET_NAME = "请输入宠物名字。";
inline constexpr const char *NO_PET_FOOD = "没有可以喂食的宠物食品。";
inline constexpr const char *BUSY_CANNOT_ACT = "当前无法完成该操作。\\n请先躲避攻击后再试。";
inline constexpr const char *JOB_CANNOT_EQUIP = "当前职业\\n无法装备该物品。";
inline constexpr const char *STATS_CANNOT_EQUIP = "能力值不足，或不符合\\n职业要求，无法装备。";
}  // namespace Inventory

namespace Pet {
inline constexpr const char *SUMMON = "召唤";
inline constexpr const char *RECALL = "召回";
inline constexpr const char *FEED = "喂食";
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
inline constexpr const char *QUICK_SLOTS = "快捷栏";
inline constexpr const char *SAY = "对所有人";
inline constexpr const char *FRIENDS_CHAT = "对好友";
inline constexpr const char *PARTY_CHAT = "对组队";
inline constexpr const char *GUILD_CHAT = "对公会";
inline constexpr const char *ALLIANCE_CHAT = "对联盟";
inline constexpr const char *WHISPER = "悄悄话";
inline constexpr const char *TOGGLE_CHAT = "聊天框";
inline constexpr const char *SUMMON_PET = "召唤宠物";
inline constexpr const char *MONSTER_BOOK = "图鉴";
inline constexpr const char *GUIDE = "指南";
inline constexpr const char *WORLD_MAP = "大地图";
inline constexpr const char *MINI_MAP = "小地图";
}  // namespace SystemButton

namespace MonsterBook {
inline constexpr const char *SEARCH_HINT = "搜索怪物名称";
inline constexpr const char *NO_RESULTS = "没有找到匹配的怪物";
inline constexpr const char *NO_CARD_SELECTED = "点击左侧卡片查看怪物资料";
inline constexpr const char *UNOWNED_HINT = "尚未收集到这张卡片";
inline constexpr const char *LOCKED_EPISODE = "卡片达到 3 级后解锁怪物说明";
inline constexpr const char *LOCKED_DROPPING = "卡片达到 4 级后解锁掉落物品";
inline constexpr const char *LOCKED_FOUND_IN = "卡片达到 5 级后解锁出没地图";
inline constexpr const char *LOCKED_BASIC = "卡片达到 2 级后解锁生命/魔力信息";
inline constexpr const char *EMPTY_INFO = "暂无资料";
inline constexpr const char *LOADING_DROPS = "正在加载掉落信息…";
inline constexpr const char *DROPS_LOAD_FAILED = "掉落信息加载失败，请重新打开";
inline constexpr const char *LABEL_LEVEL = "等级";
inline constexpr const char *LABEL_CARD_LEVEL = "卡片";
inline constexpr const char *LABEL_HP = "生命";
inline constexpr const char *LABEL_MP = "魔力";
inline constexpr const char *LABEL_EXP = "经验";
inline constexpr const char *LABEL_KILLS = "击杀数";
inline constexpr const char *CARD_FULL = "已集满";
inline constexpr const char *NO_IMAGE = "暂无怪物图像";
inline constexpr const char *MONSTER_PREFIX = "怪物 ";
inline constexpr const char *MAP_PREFIX = "地图 ";
inline constexpr const char *NONE = "无";
}  // namespace MonsterBook

namespace Gamepad {
inline constexpr const char *EDIT_HINT = "拖拽摆放位置，点按钮选项，点时钟退出";
inline constexpr const char *TOGGLE_HIDDEN = "已隐藏，点击显示";
inline constexpr const char *TOGGLE_SHOWN = "显示中，点击隐藏";
inline constexpr const char *UNBIND = "取消绑定";
inline constexpr const char *HIDE_DIRS_ON = "隐藏方位按钮：开";
inline constexpr const char *HIDE_DIRS_OFF = "隐藏方位按钮：关";
inline constexpr const char *HIDE_ALL = "隐藏所有按钮";
inline constexpr const char *SHOW_ALL = "显示所有按钮";
inline constexpr const char *OPACITY_PREFIX = "透明度 ";
inline constexpr const char *SIZE_PREFIX = "大小 ";
inline constexpr const char *CLOCK_ALPHA_PREFIX = "时钟背景 ";
inline constexpr const char *BGM_VOLUME_PREFIX = "BGM 音量 ";
inline constexpr const char *SFX_VOLUME_PREFIX = "效果音量 ";
inline constexpr const char *STICK_LEFT_PREFIX = "左摇杆 ";
inline constexpr const char *STICK_RIGHT_PREFIX = "右摇杆 ";

inline constexpr const char *BUTTON_LABELS[] = {
    "^", ">", "v", "<", "L1", "L2", "R1", "R2", "X", "Y", "A", "B",
    "Selct", "Start", "L3", "R3", "View", "1", "2", "3", "4",
};

inline constexpr const char *BUTTON_BADGE_LABELS[] = {
    "^", ">", "v", "<", "L1", "L2", "R1", "R2", "X", "Y", "A", "B",
    "Selct", "ST", "L3", "R3", "View", "1", "2", "3", "4",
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
    "按键 1",   // CONTROL_BUTTON1
    "按键 2",   // CONTROL_BUTTON2
    "按键 3",   // CONTROL_BUTTON3
    "按键 4",   // CONTROL_BUTTON4
};
}  // namespace Gamepad

namespace Stats {
inline constexpr const char *DETAIL_CAPTIONS[] = {
    "物理攻击力", "魔法攻击力", "最终伤害",   "暴击率",     "暴击伤害",
    "首领伤害",   "无视防御力", "命中率",     "回避率",     "庇护",
    "物理防御力", "魔法防御力", "伤害抗性",   "击退抗性",   "状态抗性",
    "移动速度",   "跳跃力",     "武器熟练度",
};
}  // namespace Stats

namespace Quest {
inline constexpr const char *STATE_AVAILABLE = "可接取";
inline constexpr const char *STATE_IN_PROGRESS = "进行中";
inline constexpr const char *STATE_COMPLETED = "已完成";
inline constexpr const char *LEVEL_PREFIX = "等级：Lv.";
inline constexpr const char *EXP_REWARD_PREFIX = "经验值 +";
inline constexpr const char *MESO_REWARD_PREFIX = "金币 +";
inline constexpr const char *COMPLETED_SUFFIX = " 完成了";
inline constexpr const char *ENTRY_FALLBACK_PREFIX = "任务 ";
inline constexpr const char *SEARCH_PLACEHOLDER = "输入任务名称。";
inline constexpr const char *HELPER_COMPLETABLE = "可完成，去找 NPC 交付";
inline constexpr const char *HELPER_IN_PROGRESS = "进行中";
inline constexpr const char *HELPER_FULL = "最多只能追踪 5 个任务。";
inline constexpr const char *HELPER_LEVEL_PREFIX = "等级达到 Lv.";
inline constexpr const char *HELPER_MOB_FALLBACK_PREFIX = "怪物 ";
inline constexpr const char *HELPER_ITEM_FALLBACK_PREFIX = "道具 ";

inline std::string helper_title(size_t tracked, size_t max) {
    return "任务进度 " + std::to_string(tracked) + "/" + std::to_string(max);
}

inline std::string helper_mob_objective(const std::string &name,
                                        int32_t current,
                                        int32_t required) {
    return "击败 " + name + " " + std::to_string(current) + "/"
           + std::to_string(required);
}

inline std::string helper_item_objective(const std::string &name,
                                         int32_t current,
                                         int32_t required) {
    return "收集 " + name + " " + std::to_string(current) + "/"
           + std::to_string(required);
}

inline std::string helper_level_objective(int32_t level) {
    return HELPER_LEVEL_PREFIX + std::to_string(level);
}

inline std::string helper_meso_objective(int64_t current, int64_t required) {
    return "金币 " + std::to_string(current) + "/" + std::to_string(required);
}

inline std::string helper_quest_objective(const std::string &name) {
    return "前置任务 " + name;
}

inline std::string helper_special_objective(bool done) {
    return std::string("任务条件 ") + (done ? "1/1" : "0/1");
}

inline std::string helper_more_objectives(size_t count) {
    return "…另外 " + std::to_string(count) + " 项";
}
}  // namespace Quest

namespace Gender {
inline constexpr const char *MALE = "男";
inline constexpr const char *FEMALE = "女";
}  // namespace Gender

namespace Tooltip {
inline constexpr const char *TYPE_PREFIX = "类型：";
inline constexpr const char *ATTACK_SPEED_PREFIX = "攻击速度：";
inline constexpr const char *REMAINING_UPGRADES_PREFIX = "剩余强化次数：";
inline constexpr const char *UPGRADEABLE_UPGRADES_PREFIX = "可以强化的次数：";
inline constexpr const char *AFFIX_SEPARATOR = "--------------";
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
inline constexpr const char *PET_CLOSENESS_PREFIX = "亲密度：";
inline constexpr const char *PET_FULLNESS_PREFIX = "饱食度：";
inline constexpr const char *PET_NAME_PREFIX = "名字：";
inline constexpr const char *PET_ACQUIRE_OPEN = "【";
inline constexpr const char *PET_ACQUIRE_CLOSE = "】";
inline constexpr const char *PET_ACQUIRED_LABEL = "获得";
inline constexpr const char *PET_RYAN_GIFT_LABEL = "瑞恩赠送";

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
    {"耳朵", "EARS"},
    {"服装", "OUTFIT"},
    {"下装", "BOTTOM"},
    {"鞋子", "SHOES"},
    {"武器", "WEAPON"},
};

// 顺序与 Body 的耳朵节点（humanEar / ear / lefEar / highlefEar）一一对应。
inline constexpr Bilingual EAR_TYPES[] = {
    {"普通耳", "Normal"},
    {"长尖耳", "Pointed"},
    {"精灵耳", "Elf"},
    {"高等精灵耳", "High Elf"},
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
// 顺序与 Body 的肤色编号 0..51 一一对应；空项是官服没有素材/名称的编号（14、17、31）。
// 12 起的名称取自官服 String/Eqp.img 的 Eqp/Skin/120xx/name。
inline constexpr Bilingual SKIN_COLORS[] = {
    {"浅色", "Light"},
    {"小麦色", "Tan"},
    {"深色", "Dark"},
    {"苍白", "Pale"},
    {"蓝色", "Blue"},
    {"绿色", "Green"},
    {"金珠皮肤", "Gold Pearl Skin"},
    {"银珠皮肤", "Silver Pearl Skin"},
    {"铜珠皮肤", "Bronze Pearl Skin"},
    {"灰色", "Grey"},
    {"粉色", "Pink"},
    {"红色", "Red"},
    {"精灵皮肤", "Elf Skin"},
    {"恶魔皮肤", "Demon Skin"},
    {"", ""},
    {"松软花瓣皮肤", "Soft Petal Skin"},
    {"红潮花瓣皮肤", "Flushed Petal Skin"},
    {"", ""},
    {"晶彩薰衣草皮肤", "Crystal Lavender Skin"},
    {"红潮薰衣草皮肤", "Flushed Lavender Skin"},
    {"黑色牛仔皮肤", "Black Denim Skin"},
    {"粉色牛仔皮肤", "Pink Denim Skin"},
    {"棕色牛仔皮肤", "Brown Denim Skin"},
    {"米色牛仔皮肤", "Beige Denim Skin"},
    {"玉珠皮肤", "Jade Pearl Skin"},
    {"金珠皮肤", "Gold Pearl Skin"},
    {"银珠皮肤", "Silver Pearl Skin"},
    {"铜珠皮肤", "Bronze Pearl Skin"},
    {"尖晶石皮肤", "Spinel Skin"},
    {"紫水晶皮肤", "Amethyst Skin"},
    {"健康肌肤", "Healthy Skin"},
    {"", ""},
    {"磷灰石皮肤", "Apatite Skin"},
    {"杏色皮肤", "Apricot Skin"},
    {"是夏天皮肤", "Summer Skin"},
    {"怪物品克缤皮肤", "Monster Pink Bean Skin"},
    {"怪物白雪人皮肤", "Monster Yeti Skin"},
    {"怪物绿水灵皮肤", "Monster Slime Skin"},
    {"怪物花蘑菇皮肤", "Monster Orange Mushroom Skin"},
    {"怪物石精灵皮肤", "Monster Stone Golem Skin"},
    {"怪物企鹅王皮肤", "Monster Pepe Skin"},
    {"墨玄皮肤", "Mo Xuan Skin"},
    {"鲜嫩薰衣草皮肤", "Fresh Lavender Skin"},
    {"红晕薰衣草皮肤", "Blush Lavender Skin"},
    {"自定义红晕桃子皮肤", "Custom Blush Peach Skin"},
    {"自定义蓝色熊猫皮肤", "Custom Blue Panda Skin"},
    {"自定义三色猫皮肤", "Custom Calico Cat Skin"},
    {"自定义糖果紫皮肤", "Custom Candy Purple Skin"},
    {"橙晶石皮肤", "Orange Crystal Skin"},
    {"个性僵尸皮肤", "Unique Zombie Skin"},
    {"晓月皮肤", "Dawn Moon Skin"},
    {"神妙皮肤", "Mystic Skin"},
};
}  // namespace Skin

namespace EquipStat {
inline constexpr std::array<const char *, 25> NAMES = {
    StatLabel::STR,
    StatLabel::DEX,
    StatLabel::INT,
    StatLabel::LUK,
    StatLabel::MAX_HP,
    StatLabel::MAX_MP,
    StatLabel::WATK,
    StatLabel::MAGIC,
    StatLabel::WDEF,
    StatLabel::MDEF,
    StatLabel::ACC,
    StatLabel::AVOID,
    StatLabel::ATTACK_SPEED,
    StatLabel::SPEED,
    StatLabel::JUMP,
    StatLabel::CRITICAL,
    StatLabel::CRITICAL_DAMAGE,
    StatLabel::FINAL_DAMAGE,
    StatLabel::BOSS_DAMAGE,
    StatLabel::IGNORE_DEFENSE,
    StatLabel::DAMAGE_RESISTANCE,
    StatLabel::KNOCKBACK_RESISTANCE,
    StatLabel::STATUS_RESISTANCE,
    StatLabel::WEAPON_MASTERY,
    StatLabel::SHELTER,
};
}  // namespace EquipStat

namespace EquipData {
inline constexpr const char *NON_WEAPON_TYPES[] = {
    "帽子", "脸部", "眼部", "耳环", "上衣",
    "套装", "下衣", "鞋子", "手套", "盾牌",
    "披风", "戒指", "项链", "腰带", "徽章",
};

inline constexpr const char *WEAPON_TYPES[] = {
    "单手剑", "单手斧", "单手钝器", "匕首", "", "", "", "短杖",
    "长杖",   "",       "双手剑",   "双手斧", "双手钝器", "长枪", "长矛",
    "弓",     "弩",     "拳套",     "指虎", "火枪",
};

inline constexpr const char *PET_EQUIP = "宠物装备";
inline constexpr const char *CASH_ITEM = "商城道具";
}  // namespace EquipData

namespace WeaponSpeed {
inline constexpr const char *LABELS[] = {
    "", "快 (1)", "快 (2)", "快 (3)", "快 (4)", "普通 (5)",
    "普通 (6)", "慢 (7)", "慢 (8)", "慢 (9)",
};
}  // namespace WeaponSpeed

namespace Job {
inline constexpr const char *TEST_NAME = "神";
}  // namespace Job

namespace SkillMessage {
inline constexpr const char *WEAPONTYPE = "当前武器无法使用该技能。";
inline constexpr const char *HP_COST = "HP 不足，无法使用该技能。";
inline constexpr const char *MP_COST = "MP 不足，无法使用该技能。";
inline constexpr const char *NO_ARROWS = "箭矢不足，无法使用该攻击。";
inline constexpr const char *NO_BULLETS = "子弹不足，无法使用该攻击。";
inline constexpr const char *NO_STARS = "飞镖不足，无法使用该攻击。";
inline constexpr const char *COOLDOWN = "技能冷却中，暂时无法使用。";
inline constexpr const char *NO_ITEM = "所需道具不足，无法使用该技能。";
inline constexpr const char *SCROLL_SUCCESS = "卷轴亮起，神秘力量已注入装备。";
inline constexpr const char *SCROLL_NO_CHANGE = "卷轴亮起，但装备毫无变化。";
inline constexpr const char *SCROLL_DESTROYED = "卷轴力量过强，装备被摧毁了。";
}  // namespace SkillMessage

namespace Chat {
inline constexpr const char *WELCOME = "欢迎回家！！！";
inline constexpr const char *NO_PARTY_MEMBERS = "没有组队或队友都不在线，无法发送组队聊天。";
inline constexpr const char *NO_ONLINE_FRIENDS = "没有在线好友，无法发送好友聊天。";
inline constexpr const char *NO_GUILD_MEMBERS = "没有加入家族或家族成员都不在线，无法发送家族聊天。";
inline constexpr const char *NO_ALLIANCE_MEMBERS = "没有加入联盟或联盟成员都不在线，无法发送联盟聊天。";
inline constexpr const char *NO_SPOUSE = "没有夫妻，无法发送夫妻聊天。";
inline constexpr const char *SPOUSE_OFFLINE = "夫妻不在线，无法发送夫妻聊天。";
inline constexpr const char *PET_USAGE = "用法：/pet 内容";
inline constexpr const char *PET_MESSAGE_TOO_LONG = "宠物聊天内容过长。";
}  // namespace Chat

namespace Status {
inline constexpr const char *PICKUP_BAG_FULL = "背包已满，无法再拾取物品。";
inline constexpr const char *PICKUP_UNAVAILABLE = "该物品当前无法拾取。";
inline constexpr const char *NOTICE_PREFIX = "[公告] ";
inline constexpr const char *TAB_EQUIP = "装备";
inline constexpr const char *TAB_USE = "消耗";
inline constexpr const char *TAB_SETUP = "设置";
inline constexpr const char *TAB_ETC = "其他";
inline constexpr const char *TAB_CASH = "现金";
inline constexpr const char *TAB_UNKNOWN = "未知";

inline std::string item_lost(const char *tab, const std::string &name) {
    return std::string("在") + tab + "栏中失去了物品（" + name + "）";
}

inline std::string item_gained(const char *tab, const std::string &name, int32_t qty) {
    if (qty == 1) {
        return std::string("在") + tab + "栏中获得了物品（" + name + "）";
    }

    return std::string("在") + tab + "栏中获得了物品（" + name + " ×"
           + std::to_string(qty) + "）";
}

inline std::string chat_item_change(const std::string &name, int32_t qty) {
    if (qty < 0) {
        return "丢弃物品：" + name + "（" + std::to_string(-qty) + "）";
    }

    return "获得物品：" + name + "（" + std::to_string(qty) + "）";
}

inline std::string meso_change(int32_t gain) {
    if (gain < 0) {
        return "消耗金币：" + std::to_string(-gain);
    }

    return "获得金币：+" + std::to_string(gain);
}

inline std::string exp_gain(int32_t gain) {
    return "获得经验值：+" + std::to_string(gain);
}

inline std::string exp_bonus(int32_t bonus) {
    return "额外经验值：+" + std::to_string(bonus);
}

inline std::string fame_change(int32_t gain) {
    if (gain < 0) {
        return "失去了人气值：" + std::to_string(-gain);
    }

    return "获得了人气值：+" + std::to_string(gain);
}

inline std::string unhandled_mode(int mode) {
    return "未处理的状态模式：" + std::to_string(mode);
}

inline std::string unhandled_submode(int mode, int submode) {
    return "未处理的状态模式：" + std::to_string(mode) + "，子模式："
           + std::to_string(submode);
}
}  // namespace Status

namespace Party {
inline constexpr const char *CREATE_LOW_LEVEL = "等级不足10级，无法创建队伍。";
inline constexpr const char *LEADER_LEFT = "队长已离开队伍。";
inline constexpr const char *NOT_IN_PARTY = "你还没有加入队伍。";
inline constexpr const char *ALREADY_IN_PARTY = "你已经加入了其他队伍。";
inline constexpr const char *FULL = "队伍人数已满（最多6人）。";
inline constexpr const char *TARGET_NOT_FOUND = "在当前频道找不到该角色。";
inline constexpr const char *INVITE_REJECTED = "对方拒绝所有组队邀请。";
inline constexpr const char *TARGET_BUSY_SUFFIX = " 正在处理其他邀请。";
inline constexpr const char *INVITE_DENIED_SUFFIX = " 拒绝了你的组队邀请。";
inline constexpr const char *EXPELLED_IN_OTHER_MAP = "无法请出不在同一地图的队员。";
inline constexpr const char *LEADER_TRANSFER_NEARBY_SELF = "只能将队长转给身边的队员。";
inline constexpr const char *LEADER_TRANSFER_NEARBY_TARGET = "只能将队长转给附近的队员。";
inline constexpr const char *LEADER_TRANSFER_SAME_CHANNEL = "只能向同一频道的队员转移队长。";
inline constexpr const char *OPERATION_FAILED = "队伍操作未能完成，请稍后再试。";
inline constexpr const char *INVITE_SUFFIX = " 邀请你加入队伍。";
inline constexpr const char *INVITE_SEARCH_SUFFIX = " 通过组队搜索邀请你加入队伍。";
inline constexpr const char *INVITE_ACCEPT_SUFFIX = "\\n是否接受？";
inline constexpr const char *CREATED = "队伍已创建。";
inline constexpr const char *JOINED_SELF = "你加入了队伍。";
inline constexpr const char *JOINED_SUFFIX = " 加入了队伍。";
inline constexpr const char *DISBANDED = "队伍已解散。";
inline constexpr const char *EXPELLED_SELF = "你被请出了队伍。";
inline constexpr const char *LEFT_SELF = "你退出了队伍。";
inline constexpr const char *EXPELLED_SUFFIX = " 被请出了队伍。";
inline constexpr const char *LEFT_SUFFIX = " 退出了队伍。";
inline constexpr const char *NEW_LEADER_SELF = "你成为了新队长。";
inline constexpr const char *NEW_LEADER_SUFFIX = " 成为了新队长。";
}  // namespace Party

namespace Fame {
inline std::string gave(const std::string &name, bool up) {
    return std::string(up ? "你提高了 " : "你降低了 ") + name + " 的人气值。";
}

inline std::string received(const std::string &name, bool up) {
    return "你收到了来自 " + name + (up ? " 的人气值提升。" : " 的人气值下降。");
}

inline constexpr const char *ALREADY_TODAY = "今天无法再增加或降低人气值了。";
inline constexpr const char *TOO_RECENTLY = "你刚刚已经对该角色操作过人气值了。";
inline constexpr const char *TOO_LOW_LEVEL = "等级达到 15 级后才能对他人进行人气操作。";
inline constexpr const char *INCORRECT_USERNAME = "角色名不正确。";
inline constexpr const char *UNEXPECTED_ERROR = "发生了未知错误，请稍后再试。";
}  // namespace Fame

namespace AutoPotion {
inline constexpr const char *SET_PREFIX = "设置自动恢复";
inline constexpr const char *HP = "HP";
inline constexpr const char *MP = "MP";
inline constexpr const char *ID_PROMPT = "药水道具ID（输入0清除";
inline constexpr const char *CURRENT_PREFIX = "，当前:";
inline constexpr const char *CLOSE_SUFFIX = "）";
inline constexpr const char *INVALID_ID = "请输入0或9位以内的道具ID。";
inline constexpr const char *ENABLE_HP_PACK = "请先在背包中启用自动服用HP药水包。";
inline constexpr const char *ENABLE_MP_PACK = "请先在背包中启用自动服用MP药水包。";
inline constexpr const char *INVALID_ITEM = "道具ID无效，或背包中没有该消耗品。";
inline constexpr const char *NEED_PACK = "请先启用自动服用HP药水包或MP药水包。";

inline std::string prompt(bool hp, int32_t current) {
    std::string message =
        std::string(SET_PREFIX) + (hp ? HP : MP) + ID_PROMPT;

    if (current > 0) {
        message += CURRENT_PREFIX + std::to_string(current);
    }

    return message + CLOSE_SUFFIX;
}

inline const char *enable_pack(bool hp) {
    return hp ? ENABLE_HP_PACK : ENABLE_MP_PACK;
}
}  // namespace AutoPotion

namespace Dialog {
inline constexpr const char *DIGITS_ONLY = "只能输入数字。";
inline constexpr const char *MIN_ONE = "只能输入大于或等于 1 的数字。";
inline constexpr const char *DEATH_RETURN = "你挂了！！！";
inline constexpr const char *TRADE_REQUEST_PREFIX = "收到来自 ";
inline constexpr const char *TRADE_REQUEST_SUFFIX = " 的交易请求";

inline std::string max_value(int32_t max) {
    return "只能输入小于或等于 " + std::to_string(max) + " 的数字。";
}

inline std::string trade_request(const std::string &name) {
    return TRADE_REQUEST_PREFIX + name + TRADE_REQUEST_SUFFIX;
}
}  // namespace Dialog

namespace UserList {
inline constexpr const char *NO_PARTY = "当前没有组队。";
inline constexpr const char *LOCATION_PREFIX = "我的位置 - ";
inline constexpr const char *LOCATION_DEFAULT = "射手村集市";
inline constexpr const char *NONE = "无";
inline constexpr const char *DEFAULT_GROUP = "默认分组 (0/0)";
inline constexpr const char *INVITE_PROMPT = "请输入要邀请的角色名：";
inline constexpr const char *LEAVE_AS_LEADER_CONFIRM = "你是队长，退出队伍将解散整个队伍。\\n确定要退出吗？";
inline constexpr const char *LEAVE_CONFIRM = "确定要退出当前队伍吗？";
}  // namespace UserList

namespace Whisper {
inline constexpr const char *TARGET_PROMPT = "请输入对方角色名";
inline constexpr const char *MESSAGE_PROMPT = "请输入悄悄话内容";
}  // namespace Whisper

namespace CharInfo {
inline constexpr const char *DEFAULT_MEDAL = "初级冒险家";
inline constexpr const char *IGNORE_ITEM_ID_PROMPT = "请输入要忽略的道具ID";
}  // namespace CharInfo

namespace Login {
inline constexpr const char *PIC_REENTER = "请重新输入新的二级密码。";
inline constexpr const char *PIC_NEW_MIN_LENGTH = "新的二级密码至少需要 6 位字符。";
inline constexpr const char *PIC_MIN_LENGTH = "二级密码至少需要 6 位字符。";
inline constexpr const char *UNKNOWN_EQUIP_NAME = "未知装备";
}  // namespace Login

namespace Version {
inline constexpr const char *PREFIX = "Ver. ";
}  // namespace Version

namespace Event {
inline constexpr const char *TITLES[] = {
    "LINE FRIENDS",
    "LINE FRIENDS 金币商店",
    "[14街] 大爆炸商店",
    "[14街] 时装营销大挑战",
    "[14街] 舞蹈对决 V",
    "冒险岛 14 周年感谢祭..",
    "[14街] 大爆炸商店 第二季..",
    "[14街] 枫叶之星美食街！",
    "[14街] 极寒狩猎",
    "[14街] 传奇归来！",
    "[14街] 叛逆者特训",
    "[14街] Round-We-Go 咖啡厅崛起新星！",
    "[14街] 大爆炸攻击！",
    "[14街] 斯皮格曼的美术品回收",
    "[14街] 14街天空",
    "[周日福利] 好处多多！",
};

inline constexpr const char *DATES[] = {
    "04/24/2019 - 05/21/2019, 23:59",
    "04/24/2019 - 05/21/2019, 23:59",
    "04/24/2019 - 05/21/2019, 23:59",
    "04/24/2019 - 05/07/2019, 23:59",
    "04/24/2019 - 06/11/2019, 23:59",
    "05/11/2019 - 05/11/2019, 23:59",
    "05/22/2019 - 06/11/2019, 23:59",
    "05/08/2019 - 05/21/2019, 23:59",
    "05/08/2019 - 05/21/2019, 23:59",
    "05/08/2019 - 06/11/2019, 23:59",
    "05/22/2019 - 06/11/2019, 23:59",
    "05/22/2019 - 06/11/2019, 23:59",
    "05/22/2019 - 06/11/2019, 23:59",
    "05/29/2019 - 06/11/2019, 23:59",
    "05/29/2019 - 06/11/2019, 23:59",
    "05/05/2019 - 05/05/2019, 23:59",
};
}  // namespace Event

namespace AffixLabel {
inline constexpr const char *STR_EN = "STR";
inline constexpr const char *DEX_EN = "DEX";
inline constexpr const char *INT_EN = "INT";
inline constexpr const char *LUK_EN = "LUK";
inline constexpr const char *STR = StatLabel::STR;
inline constexpr const char *DEX = StatLabel::DEX;
inline constexpr const char *INT = StatLabel::INT;
inline constexpr const char *LUK = StatLabel::LUK;
inline constexpr const char *HP = StatLabel::MAX_HP;
inline constexpr const char *MP = StatLabel::MAX_MP;
inline constexpr const char *WATK = StatLabel::WATK;
inline constexpr const char *ATTACK = StatLabel::ATTACK;
inline constexpr const char *MAGIC = StatLabel::MAGIC;
inline constexpr const char *WDEF = StatLabel::WDEF;
inline constexpr const char *DEFENSE = StatLabel::DEFENSE;
inline constexpr const char *MDEF = StatLabel::MDEF;
inline constexpr const char *ACC = StatLabel::ACC;
inline constexpr const char *AVOID = StatLabel::AVOID;
inline constexpr const char *DODGE = StatLabel::DODGE;
inline constexpr const char *SPEED = StatLabel::SPEED;
inline constexpr const char *SPEED_SHORT = StatLabel::SPEED_SHORT;
inline constexpr const char *JUMP = StatLabel::JUMP;
inline constexpr const char *CRITICAL = StatLabel::CRITICAL;
inline constexpr const char *CRITICAL_DAMAGE = StatLabel::CRITICAL_DAMAGE;
inline constexpr const char *FINAL_DAMAGE = StatLabel::FINAL_DAMAGE;
inline constexpr const char *BOSS_DAMAGE = StatLabel::BOSS_DAMAGE;
inline constexpr const char *IGNORE_DEFENSE = StatLabel::IGNORE_DEFENSE;
inline constexpr const char *DAMAGE_RESISTANCE = StatLabel::DAMAGE_RESISTANCE;
inline constexpr const char *KNOCKBACK_RESISTANCE = StatLabel::KNOCKBACK_RESISTANCE;
inline constexpr const char *STATUS_RESISTANCE = StatLabel::STATUS_RESISTANCE;
inline constexpr const char *WEAPON_MASTERY = StatLabel::WEAPON_MASTERY;
inline constexpr const char *SHELTER = StatLabel::SHELTER;
}  // namespace AffixLabel

namespace Stats {
inline std::string ap_distribution(int32_t str, int32_t dex, int32_t intel, int32_t luk) {
    return std::string("AP 将按如下分配：\\r\\n力量 : +") + std::to_string(str)
           + "\\n敏捷 : +" + std::to_string(dex) + "\\n智力 : +"
           + std::to_string(intel) + "\\n运气 : +" + std::to_string(luk)
           + "\\r\\n";
}
}  // namespace Stats

}  // namespace ms::UIStrings
