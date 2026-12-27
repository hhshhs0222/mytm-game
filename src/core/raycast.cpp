#include "core/raycast.h"
#include "core/world.h"
#include "core/block.h"
#include <cmath>

RayHit raycastBlock(const World& w, const Vec3& origin, const Vec3& dir, float maxDist) {
    RayHit h;
    Vec3 d = normalize(dir);
    float step = 0.02f;
    for (float t = 0.0f; t <= maxDist; t += step) {
        Vec3 p = origin + d * t;
        int bx = (int)std::floor(p.x), by = (int)std::floor(p.y), bz = (int)std::floor(p.z);
        if (isSolid(w.getBlock(bx, by, bz))) {
            h.hit = true;
            h.x = bx; h.y = by; h.z = bz;
            h.dist = t;
            // 法线：用上一步位置判断
            Vec3 q = origin + d * (t - step);
            int qx = (int)std::floor(q.x), qy = (int)std::floor(q.y), qz = (int)std::floor(q.z);
            h.nx = qx - bx; h.ny = qy - by; h.nz = qz - bz;
            if (h.nx == 0 && h.ny == 0 && h.nz == 0) { h.ny = 1; }
            return h;
        }
    }
    return h;
}
