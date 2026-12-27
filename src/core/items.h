// 物品定义与合成配方（方块物品 0..BLOCK_COUNT-1 + 木棍/工具；桌面与移动端共用）
#pragma once
#include <string>
#include <vector>
#include "core/block.h"
#include "core/gameplay.h"

namespace mytm {

// 额外物品 id（紧接方块 id 之后）
constexpr int ITEM_STICK       = BLOCK_COUNT + 0;
constexpr int ITEM_WOOD_SWORD  = BLOCK_COUNT + 1;
constexpr int ITEM_WOOD_PICK   = BLOCK_COUNT + 2;
constexpr int ITEM_WOOD_AXE    = BLOCK_COUNT + 3;
constexpr int ITEM_STONE_SWORD = BLOCK_COUNT + 4;
constexpr int ITEM_STONE_PICK  = BLOCK_COUNT + 5;
constexpr int ITEM_STONE_AXE   = BLOCK_COUNT + 6;
constexpr int ITEM_COUNT       = BLOCK_COUNT + 7;

enum ToolKind { Tool_None = 0, Tool_Sword = 1, Tool_Pick = 2, Tool_Axe = 3 };
constexpr int ITEM_HAND_DAMAGE = 4;

struct ItemDef {
    const char* name;
    bool tool;        // true = 工具（不可堆叠）
    ToolKind kind;
    float mineSpeed;  // 采集速度倍率（乘在 blockBreakTime 上）
    int damage;       // 近战伤害（生存）
    float r, g, b;    // 界面图标色
};

inline const ItemDef& itemDef(int id) {
    static const ItemDef defs[ITEM_COUNT - BLOCK_COUNT] = {
        {"木棍",     false, Tool_None,  1.0f,  0, 0.62f, 0.44f, 0.24f},
        {"木剑",     true,  Tool_Sword, 0.85f, 7, 0.74f, 0.56f, 0.32f},
        {"木镐",     true,  Tool_Pick,  0.56f, 5, 0.70f, 0.52f, 0.30f},
        {"木斧",     true,  Tool_Axe,   0.50f, 6, 0.78f, 0.56f, 0.30f},
        {"石剑",     true,  Tool_Sword, 0.85f, 10, 0.62f, 0.64f, 0.68f},
        {"石镐",     true,  Tool_Pick,  0.44f, 6, 0.56f, 0.58f, 0.62f},
        {"石斧",     true,  Tool_Axe,   0.42f, 8, 0.64f, 0.62f, 0.62f},
    };
    if (id < BLOCK_COUNT || id >= ITEM_COUNT) return defs[0];
    return defs[id - BLOCK_COUNT];
}

inline bool isBlockItem(int id) { return id >= 1 && id < BLOCK_COUNT; }
inline bool isToolItem(int id) { return id >= BLOCK_COUNT && itemDef(id).tool; }
inline int itemMaxStack(int id) { return isToolItem(id) ? 1 : 99; }

inline std::string itemName(int id) {
    if (id >= 0 && id < BLOCK_COUNT) return blockChineseName((uint8_t)id);
    if (id >= BLOCK_COUNT && id < ITEM_COUNT) return itemDef(id).name;
    return "空";
}

inline void itemColor(int id, float& r, float& g, float& b) {
    if (id >= 0 && id < BLOCK_COUNT) { blockHudColor((uint8_t)id, r, g, b); return; }
    if (id >= BLOCK_COUNT && id < ITEM_COUNT) {
        const ItemDef& d = itemDef(id);
        r = d.r; g = d.g; b = d.b; return;
    }
    r = g = b = 0.35f;
}

// 工具采集耗时：斧头砍木类、镐挖石类明显更快；徒手也可采集所有方块（只是慢）
inline float itemMiningTime(int itemId, uint8_t block) {
    float base = blockBreakTime(block);
    if (isToolItem(itemId)) {
        const ItemDef& d = itemDef(itemId);
        bool wooden = (block == WOOD || block == PLANKS || block == CRAFTING_TABLE);
        bool stony = (block == STONE || block == COBBLE || block == BRICK ||
                      block == GOLD_ORE || block == DIAMOND_ORE);
        if (d.kind == Tool_Axe && wooden) return base * d.mineSpeed;
        if (d.kind == Tool_Pick && stony) return base * d.mineSpeed;
    }
    return base;
}

inline int itemAttackDamage(int itemId) {
    if (isToolItem(itemId)) return itemDef(itemId).damage;
    return ITEM_HAND_DAMAGE;
}

// 合成配方：out 产物；in[0..nIn) 材料；needTable=true 需靠近/右键工作台（3×3 合成）
struct Recipe {
    int out;
    int outCount;
    int in[3];
    int inCount[3];
    int nIn;
    bool needTable;
};

inline const std::vector<Recipe>& recipes() {
    static const std::vector<Recipe> r = {
        {PLANKS,         4, {WOOD, -1, -1},           {1, 0, 0}, 1, false},
        {ITEM_STICK,     4, {PLANKS, -1, -1},         {2, 0, 0}, 1, false},
        {CRAFTING_TABLE, 1, {PLANKS, -1, -1},         {4, 0, 0}, 1, false},
        {ITEM_WOOD_SWORD, 1, {PLANKS, ITEM_STICK, -1}, {2, 1, 0}, 2, true},
        {ITEM_WOOD_PICK,  1, {PLANKS, ITEM_STICK, -1}, {3, 2, 0}, 2, true},
        {ITEM_WOOD_AXE,   1, {PLANKS, ITEM_STICK, -1}, {3, 2, 0}, 2, true},
        {ITEM_STONE_SWORD, 1, {COBBLE, ITEM_STICK, -1}, {2, 1, 0}, 2, true},
        {ITEM_STONE_PICK,  1, {COBBLE, ITEM_STICK, -1}, {3, 2, 0}, 2, true},
        {ITEM_STONE_AXE,   1, {COBBLE, ITEM_STICK, -1}, {3, 2, 0}, 2, true},
    };
    return r;
}

// 配方的材料说明文本，如 "木板×3 + 木棍×2"
inline std::string recipeNeedsText(const Recipe& r) {
    std::string s;
    for (int i = 0; i < r.nIn; ++i) {
        if (i) s += " + ";
        s += itemName(r.in[i]) + "×" + std::to_string(r.inCount[i]);
    }
    return s;
}

// 「锻造台/工作台」范围检测：玩家周围 4.5 格内是否存在工作台
inline bool craftingTableNear(const World& w, const Vec3& p, float radius = 4.5f) {
    int px = (int)std::floor(p.x), py = (int)std::floor(p.y), pz = (int)std::floor(p.z);
    int r = (int)std::ceil(radius);
    for (int dx = -r; dx <= r; ++dx)
        for (int dz = -r; dz <= r; ++dz)
            for (int dy = -2; dy <= 2; ++dy) {
                int x = px + dx, y = py + dy, z = pz + dz;
                if (w.getBlock(x, y, z) != CRAFTING_TABLE) continue;
                float ddx = (float)x + 0.5f - p.x, ddy = (float)y + 0.5f - p.y, ddz = (float)z + 0.5f - p.z;
                if (ddx * ddx + ddy * ddy + ddz * ddz <= radius * radius) return true;
            }
    return false;
}

}  // namespace mytm
