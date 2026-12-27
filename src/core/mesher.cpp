#include "core/mesher.h"
#include "core/world.h"
#include "core/block.h"
#include <cmath>

namespace {
constexpr float TILE = 1.0f / 8.0f;   // 8x8 图集
constexpr int   ATLAS = 8;

struct FaceDef {
    int dx, dy, dz;
    float corner[4][3];
    float uv[4][2];
    float shade;
};

// 顺序：+X -X +Y -Y +Z -Z；角点逆时针（从外侧看）
const FaceDef FACES[6] = {
    { 1, 0, 0, {{1,0,1},{1,0,0},{1,1,0},{1,1,1}}, {{0,1},{1,1},{1,0},{0,0}}, 0.80f},
    {-1, 0, 0, {{0,0,0},{0,0,1},{0,1,1},{0,1,0}}, {{0,1},{1,1},{1,0},{0,0}}, 0.80f},
    { 0, 1, 0, {{0,1,0},{0,1,1},{1,1,1},{1,1,0}}, {{0,0},{0,1},{1,1},{1,0}}, 1.00f},
    { 0,-1, 0, {{0,0,0},{1,0,0},{1,0,1},{0,0,1}}, {{0,0},{1,0},{1,1},{0,1}}, 0.55f},
    { 0, 0, 1, {{0,0,1},{1,0,1},{1,1,1},{0,1,1}}, {{0,1},{1,1},{1,0},{0,0}}, 0.90f},
    { 0, 0,-1, {{0,0,0},{0,1,0},{1,1,0},{1,0,0}}, {{0,1},{0,0},{1,0},{1,1}}, 0.90f},
};

// 太阳方向（用于光追阴影）
const float SUNX = 0.45f, SUNY = 0.80f, SUNZ = 0.35f;

inline float vertexAO(const World& w, int bx, int by, int bz, const FaceDef& fd, const float c[3]) {
    int a1, a2;   // 切向两轴
    if (fd.dx != 0) { a1 = 1; a2 = 2; }
    else if (fd.dy != 0) { a1 = 0; a2 = 2; }
    else { a1 = 0; a2 = 1; }
    int s1 = c[a1] > 0.5f ? 1 : -1;
    int s2 = c[a2] > 0.5f ? 1 : -1;
    int base[3] = {bx + fd.dx, by + fd.dy, bz + fd.dz};
    int p1[3] = {base[0], base[1], base[2]}; p1[a1] += s1;
    int p2[3] = {base[0], base[1], base[2]}; p2[a2] += s2;
    int pc[3] = {base[0], base[1], base[2]}; pc[a1] += s1; pc[a2] += s2;
    bool a = isSolid(w.getBlock(p1[0], p1[1], p1[2]));
    bool b = isSolid(w.getBlock(p2[0], p2[1], p2[2]));
    bool cc = isSolid(w.getBlock(pc[0], pc[1], pc[2]));
    int cnt = (a ? 1 : 0) + (b ? 1 : 0) + ((a && b) ? 1 : (cc ? 1 : 0));
    switch (cnt) {
        case 0: return 1.00f;
        case 1: return 0.85f;
        case 2: return 0.70f;
        default: return 0.55f;
    }
}

// 沿太阳方向步进：被挡住 → 阴影
inline float castShadow(const World& w, float fx, float fy, float fz) {
    for (int i = 1; i <= 80; ++i) {
        float t = i * 0.35f;
        if (isSolid(w.getBlock((int)std::floor(fx + SUNX * t), (int)std::floor(fy + SUNY * t),
                               (int)std::floor(fz + SUNZ * t))))
            return 0.42f;
    }
    return 1.0f;
}
}  // namespace

MeshData Mesher::buildChunk(const World& w, int cx, int cz, int shadeMode) {
    MeshData md;
    int bx = cx * CHUNK_SX;
    int bz = cz * CHUNK_SZ;
    for (int y = 0; y < CHUNK_SY; ++y) {
        for (int z = 0; z < CHUNK_SZ; ++z) {
            for (int x = 0; x < CHUNK_SX; ++x) {
                uint8_t b = w.getBlock(bx + x, y, bz + z);
                if (!isSolid(b)) continue;
                const BlockDef& def = blockDef(b);
                for (int f = 0; f < 6; ++f) {
                    const FaceDef& fd = FACES[f];
                    if (isSolid(w.getBlock(bx + x + fd.dx, y + fd.dy, bz + z + fd.dz))) continue;
                    int tile = fd.dy > 0 ? def.texTop : (fd.dy < 0 ? def.texBottom : def.texSide);
                    float tu = (float)(tile % ATLAS) * TILE;
                    float tv = (float)(tile / ATLAS) * TILE;

                    float shadow = 1.0f;
                    if (shadeMode >= 2) {
                        float fx = (float)(bx + x) + 0.5f + fd.dx * 0.52f;
                        float fy = (float)y + 0.5f + fd.dy * 0.52f;
                        float fz = (float)(bz + z) + 0.5f + fd.dz * 0.52f;
                        shadow = castShadow(w, fx, fy, fz);
                    }

                    uint32_t base = (uint32_t)md.vertices.size();
                    for (int i = 0; i < 4; ++i) {
                        Vertex v;
                        v.x = (float)(bx + x) + fd.corner[i][0];
                        v.y = (float)y + fd.corner[i][1];
                        v.z = (float)(bz + z) + fd.corner[i][2];
                        v.u = tu + fd.uv[i][0] * TILE;
                        v.v = tv + fd.uv[i][1] * TILE;
                        float shade = fd.shade;
                        if (shadeMode >= 1) shade *= vertexAO(w, bx + x, y, bz + z, fd, fd.corner[i]);
                        if (shadeMode >= 2) shade *= shadow;
                        v.shade = shade;
                        md.vertices.push_back(v);
                    }
                    md.indices.push_back(base + 0);
                    md.indices.push_back(base + 1);
                    md.indices.push_back(base + 2);
                    md.indices.push_back(base + 0);
                    md.indices.push_back(base + 2);
                    md.indices.push_back(base + 3);
                }
            }
        }
    }
    return md;
}
