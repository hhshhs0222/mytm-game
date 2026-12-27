// 方块定义表（14 种方块：新增工作台）
#pragma once
#include <cstdint>

enum BlockId : uint8_t {
    AIR = 0, GRASS, DIRT, STONE, SAND, WOOD, LEAVES,
    PLANKS, COBBLE, BRICK, SNOW, GOLD_ORE, DIAMOND_ORE,
    CRAFTING_TABLE,
    BLOCK_COUNT
};

struct BlockDef {
    const char* name;
    int texTop;     // 图集瓦片号（8x8 图集）
    int texSide;
    int texBottom;
};

inline const BlockDef& blockDef(uint8_t id) {
    static const BlockDef defs[BLOCK_COUNT] = {
        {"air",            0,  0,  0},
        {"grass",          0,  2,  1},
        {"dirt",           1,  1,  1},
        {"stone",          3,  3,  3},
        {"sand",           4,  4,  4},
        {"wood",           6,  5,  6},
        {"leaves",         7,  7,  7},
        {"planks",         8,  8,  8},
        {"cobble",         9,  9,  9},
        {"brick",         10, 10, 10},
        {"snow",          11, 11, 11},
        {"gold_ore",      12, 12, 12},
        {"diamond_ore",   13, 13, 13},
        {"crafting_table",14, 15, 8},
    };
    if (id >= BLOCK_COUNT) id = 0;
    return defs[id];
}

inline bool isSolid(uint8_t id) { return id != AIR; }
