// MyTM 玩法共享辅助（桌面端 main.cpp 与移动端 mobile_game.cpp 共用，避免两套规则漂移）
// 方块中文名 / HUD 代表色 / 采集耗时 / 近战命中 / UTF-8 文本编辑
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include "core/block.h"
#include "core/math.h"
#include "core/mob.h"
#include "core/world.h"

namespace mytm {

inline std::string blockChineseName(uint8_t b) {
    switch (b) {
        case GRASS: return "草方块";
        case DIRT: return "泥土";
        case STONE: return "石头";
        case SAND: return "沙子";
        case WOOD: return "原木";
        case LEAVES: return "树叶";
        case PLANKS: return "木板";
        case COBBLE: return "圆石";
        case BRICK: return "砖块";
        case SNOW: return "雪块";
        case GOLD_ORE: return "金矿石";
        case DIAMOND_ORE: return "钻石矿石";
        case CRAFTING_TABLE: return "工作台";
        default: return "未知方块";
    }
}

inline void blockHudColor(uint8_t b, float& r, float& g, float& bl) {
    switch (b) {
        case GRASS:  r = 0.34f; g = 0.66f; bl = 0.22f; break;
        case DIRT:   r = 0.55f; g = 0.38f; bl = 0.24f; break;
        case STONE:  r = 0.52f; g = 0.52f; bl = 0.54f; break;
        case SAND:   r = 0.85f; g = 0.79f; bl = 0.52f; break;
        case WOOD:   r = 0.42f; g = 0.28f; bl = 0.16f; break;
        case LEAVES: r = 0.22f; g = 0.52f; bl = 0.20f; break;
        case PLANKS: r = 0.72f; g = 0.55f; bl = 0.32f; break;
        case COBBLE: r = 0.45f; g = 0.45f; bl = 0.45f; break;
        case BRICK:  r = 0.66f; g = 0.30f; bl = 0.24f; break;
        case SNOW:   r = 0.92f; g = 0.95f; bl = 0.98f; break;
        case GOLD_ORE: r = 0.86f; g = 0.70f; bl = 0.28f; break;
        case DIAMOND_ORE: r = 0.42f; g = 0.86f; bl = 0.88f; break;
        case CRAFTING_TABLE: r = 0.66f; g = 0.46f; bl = 0.26f; break;
        default: r = 0.55f; g = 0.55f; bl = 0.55f;
    }
}

// 生存模式徒手采集耗时（秒），工具会在此基础上再乘工具效率
inline float blockBreakTime(uint8_t b) {
    switch (b) {
        case GRASS: case DIRT: case SAND: case LEAVES: case SNOW: return 0.35f;
        case PLANKS: case COBBLE: case BRICK: case CRAFTING_TABLE: return 0.62f;
        case WOOD: return 0.90f;          // 徒手砍树可整棵砍倒；斧头 ×0.50 明显更快
        default: return 0.95f;
    }
}

// 采集掉落物：草方块掉泥土，其余掉自身
inline uint8_t blockDropOf(uint8_t b) { return b == GRASS ? DIRT : b; }

// 砍树：从 (sx,sy,sz) 的原木出发，收集连通的整棵原木（最多 cap 块）
inline int collectTreeLogs(const World& w, int sx, int sy, int sz,
                           std::vector<std::array<int, 3>>& out, int cap = 64) {
    out.clear();
    if (w.getBlock(sx, sy, sz) != WOOD) return 0;
    std::vector<std::array<int, 3>> pending;
    pending.push_back({sx, sy, sz});
    static const int N6[6][3] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    while (!pending.empty() && (int)out.size() < cap) {
        auto c = pending.back();
        pending.pop_back();
        if (w.getBlock(c[0], c[1], c[2]) != WOOD) continue;
        bool seen = false;
        for (const auto& o : out)
            if (o[0] == c[0] && o[1] == c[1] && o[2] == c[2]) { seen = true; break; }
        if (seen) continue;
        for (const auto& o : pending)
            if (o[0] == c[0] && o[1] == c[1] && o[2] == c[2]) { seen = true; break; }
        if (seen) continue;
        out.push_back(c);
        for (int d = 0; d < 6; ++d) {
            int nx = c[0] + N6[d][0], ny = c[1] + N6[d][1], nz = c[2] + N6[d][2];
            if (ny < 1 || ny >= w.sy()) continue;
            if (w.getBlock(nx, ny, nz) == WOOD) pending.push_back({nx, ny, nz});
        }
    }
    return (int)out.size();
}

// 近战命中：沿视线寻找最近生物（半径约 1 格）
inline bool raycastMob(const std::vector<Mob>& mobs, const Vec3& origin, const Vec3& dir,
                       float maxDist, int& index) {
    index = -1;
    float best = maxDist;
    for (size_t i = 0; i < mobs.size(); ++i) {
        Vec3 c = mobs[i].pos + Vec3(0.0f, 0.55f, 0.0f);
        Vec3 oc = c - origin;
        float t = oc.x * dir.x + oc.y * dir.y + oc.z * dir.z;
        if (t <= 0.0f || t > maxDist) continue;
        float px = oc.x - dir.x * t, py = oc.y - dir.y * t, pz = oc.z - dir.z * t;
        float d2 = px * px + py * py + pz * pz;
        if (d2 < 1.05f && t < best) { best = t; index = (int)i; }
    }
    return index >= 0;
}

inline void appendUtf8(std::string& s, unsigned cp) {
    if (cp < 0x80) s.push_back((char)cp);
    else if (cp < 0x800) {
        s.push_back((char)(0xC0 | (cp >> 6)));
        s.push_back((char)(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        s.push_back((char)(0xE0 | (cp >> 12)));
        s.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        s.push_back((char)(0x80 | (cp & 0x3F)));
    }
}

inline void popUtf8(std::string& s) {
    if (s.empty()) return;
    s.pop_back();
    // 退掉后续的续字节（10xxxxxx），再退掉首字节（11xxxxxx）
    while (!s.empty() && ((unsigned char)s.back() & 0xC0) == 0x80) s.pop_back();
    if (!s.empty() && (unsigned char)s.back() >= 0xC0) s.pop_back();
}

}  // namespace mytm
