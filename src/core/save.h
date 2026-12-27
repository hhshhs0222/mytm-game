// MyTM 存档：生存 / 创造模式、可选模组、方块差量持久化
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace mytm {

enum class GameMode { Survival = 0, Creative = 1 };

struct BlockDiff {
    int x = 0, y = 0, z = 0;
    uint8_t block = 0;
};

struct SaveInfo {
    std::string name;
    unsigned seed = 20261227u;
    GameMode mode = GameMode::Survival;
    int difficulty = 2;              // 0 和平 1 简单 2 一般 3 困难
    std::vector<std::string> mods;   // 启用的模组 id 列表（可为空）
    bool cheats = false;             // 启用作弊（总开关）
    bool keepInventory = false;      // 死亡不掉落（需开启作弊）
    bool flyInCheats = false;        // 作弊飞行（需开启作弊）
    bool instaBreak = false;         // 瞬破方块（需开启作弊）
    bool expMobs = false;            // 实验性：多方块生物
    bool expStructures = false;      // 实验性：自然生成建筑
    bool expVoice = false;           // 实验性：麦克风语音聊天
    bool expLoader = false;          // 实验性：高开放度加载器
    bool showCoords = false;         // 显示坐标
    bool mobSpawn = true;            // 生物生成
    bool structureSpawn = true;      // 建筑生成
    std::string created;
    int health = 20;
    float hunger = 20.0f;            // 生存饱食度
    int food = 3;                    // 食物数量（苹果）
    std::string inventory;           // 背包与快捷栏序列化（"id:count,..." 共 37 格）
    std::vector<BlockDiff> edits;
};

class SaveStore {
public:
    static std::string dir();
    static std::vector<SaveInfo> list();
    static bool create(const SaveInfo& info, std::string* err = nullptr);
    static bool load(const std::string& name, SaveInfo* out);
    static bool save(const SaveInfo& info);
    static bool remove(const std::string& name);
    static bool appendEdit(const std::string& name, const BlockDiff& d);
    static std::string safeName(const std::string& name);
};

inline const char* modeName(GameMode m) { return m == GameMode::Creative ? "创造" : "生存"; }

}  // namespace mytm
