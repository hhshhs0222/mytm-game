// 自然生成建筑实现
#include "core/structure.h"
#include "core/world.h"
#include "core/block.h"
#include <algorithm>
#include <cmath>

namespace {

unsigned rnd(unsigned& s) {
    s = s * 1664525u + 1013904223u;
    return s >> 8;
}

bool flatEnough(const World& w, int x, int z, int wSpan, int dSpan, int& baseY) {
    if (x < 3 || z < 3 || x + wSpan >= w.sx() - 3 || z + dSpan >= w.sz() - 3) return false;
    int ref = -1;
    for (int dz = 0; dz < dSpan; ++dz)
        for (int dx = 0; dx < wSpan; ++dx) {
            int h = w.columnSurface(x + dx, z + dz);
            if (h < 6 || h > w.sy() - 12) return false;
            uint8_t b = w.getBlock(x + dx, h, z + dz);
            if (b != GRASS && b != SAND) return false;
            if (ref < 0) ref = h;
            else if (std::abs(h - ref) > 1) return false;
        }
    baseY = ref;
    return true;
}

void buildCabin(World& w, int x, int y, int z) {
    constexpr int W = 7, D = 6;
    for (int dz = 0; dz < D; ++dz)
        for (int dx = 0; dx < W; ++dx) {
            w.setBlock(x + dx, y + 1, z + dz, COBBLE);   // 地基
            int wall = y + 2;
            bool edge = dx == 0 || dx == W - 1 || dz == 0 || dz == D - 1;
            if (edge) {
                bool corner = (dx == 0 || dx == W - 1) && (dz == 0 || dz == D - 1);
                bool door = dz == D - 1 && dx == 3;
                bool window = (dz == 0 || dz == D - 1) && (dx == 1 || dx == 5) && wall + 1 <= y + 3;
                if (corner) w.setBlock(x + dx, wall, z + dz, WOOD);
                if (!door && !(window && !corner)) {
                    w.setBlock(x + dx, wall, z + dz, PLANKS);
                    w.setBlock(x + dx, wall + 1, z + dz, PLANKS);
                }
                if (corner) w.setBlock(x + dx, wall + 1, z + dz, WOOD);
            }
            w.setBlock(x + dx, y + 4, z + dz, PLANKS);   // 屋顶一层
        }
    // 坡顶二层 + 顶脊
    for (int dz = 1; dz < D - 1; ++dz)
        for (int dx = 1; dx < W - 1; ++dx) w.setBlock(x + dx, y + 5, z + dz, PLANKS);
    for (int dz = 2; dz < D - 2; ++dz)
        for (int dx = 2; dx < W - 2; ++dx) w.setBlock(x + dx, y + 6, z + dz, COBBLE);
    // 门口台阶
    w.setBlock(x + 3, y + 1, z + D, COBBLE);
}

void buildCamp(World& w, int x, int y, int z) {
    for (int dz = -2; dz <= 2; ++dz)
        for (int dx = -2; dx <= 2; ++dx)
            if (std::abs(dx) + std::abs(dz) <= 3)
                w.setBlock(x + dx, y + 1, z + dz, COBBLE);
    w.setBlock(x, y + 2, z, WOOD);
    w.setBlock(x + 1, y + 2, z, WOOD);
    w.setBlock(x - 2, y + 2, z, PLANKS);
    w.setBlock(x + 2, y + 2, z, PLANKS);
    w.setBlock(x, y + 2, z - 2, PLANKS);
    // 简易木棚
    for (int dx = -1; dx <= 1; ++dx) {
        w.setBlock(x + dx, y + 4, z - 3, WOOD);
        w.setBlock(x + dx, y + 5, z - 3, PLANKS);
    }
    w.setBlock(x - 1, y + 2, z - 3, WOOD);
    w.setBlock(x + 1, y + 2, z - 3, WOOD);
}

void buildRuins(World& w, int x, int y, int z) {
    for (int dz = -2; dz <= 2; ++dz)
        for (int dx = -2; dx <= 2; ++dx) w.setBlock(x + dx, y + 1, z + dz, BRICK);
    for (int sgnX : {-2, 2})
        for (int sgnZ : {-2, 2})
            for (int h = 2; h <= 5; ++h) w.setBlock(x + sgnX, y + h, z + sgnZ, COBBLE);
    for (int dx = -2; dx <= 2; ++dx) {
        w.setBlock(x + dx, y + 6, z - 2, COBBLE);
        w.setBlock(x + dx, y + 6, z + 2, COBBLE);
    }
    for (int dz = -1; dz <= 1; ++dz) w.setBlock(x, y + 2, z + dz, STONE);
    w.setBlock(x, y + 3, z, GOLD_ORE);
}

}  // namespace

const char* structureName(StructureKind k) {
    switch (k) {
        case StructureKind::Cabin: return "木屋";
        case StructureKind::Camp: return "营地";
        case StructureKind::Ruins: return "遗迹";
        default: return "建筑";
    }
}

std::vector<StructureSite> generateStructures(World& w, unsigned seed) {
    std::vector<StructureSite> sites;
    unsigned s = seed * 2654435761u + 17u;
    const int target = 4;
    for (int tries = 0; tries < 600 && (int)sites.size() < target; ++tries) {
        int kind = (int)(rnd(s) % 3);
        int spanW = kind == 0 ? 7 : 5, spanD = kind == 0 ? 6 : 5;
        int x = 4 + (int)(rnd(s) % (w.sx() - spanW - 8));
        int z = 4 + (int)(rnd(s) % (w.sz() - spanD - 8));
        if (std::abs(x - w.sx() / 2) < 9 && std::abs(z - w.sz() / 2) < 9) continue;
        bool near = false;
        for (const auto& p : sites)
            if (std::abs(p.x - x) < 13 && std::abs(p.z - z) < 13) near = true;
        if (near) continue;
        int y = -1;
        if (!flatEnough(w, x, z, spanW, spanD, y)) continue;
        StructureSite site{(StructureKind)kind, x, y, z};
        if (kind == 0) buildCabin(w, x, y, z);
        else if (kind == 1) buildCamp(w, x + 2, y, z + 2);
        else buildRuins(w, x + 2, y, z + 2);
        sites.push_back(site);
    }
    return sites;
}
