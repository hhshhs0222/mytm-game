// 自然生成建筑：木屋 / 营地 / 石遗迹
#pragma once
#include <string>
#include <vector>

class World;

enum class StructureKind { Cabin = 0, Camp = 1, Ruins = 2 };

struct StructureSite {
    StructureKind kind = StructureKind::Cabin;
    int x = 0, y = 0, z = 0;
};

const char* structureName(StructureKind k);
// 在地形上挑选平坦区域生成建筑，返回生成位置（重复调用幂等：同种子同位置）
std::vector<StructureSite> generateStructures(World& w, unsigned seed);
