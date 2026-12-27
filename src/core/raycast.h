// 视线拾取（挖/放方块用）
#pragma once
#include "core/math.h"

class World;

struct RayHit {
    bool hit = false;
    int x = 0, y = 0, z = 0;   // 命中的方块坐标
    int nx = 0, ny = 0, nz = 0; // 命中面的法线（放方块用）
    float dist = 0;
};

RayHit raycastBlock(const World& w, const Vec3& origin, const Vec3& dir, float maxDist);
