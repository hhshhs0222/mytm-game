// 程序生成的像素方块图集（8x8 瓦片，每片 32x32 → 256x256）与生物贴图（64x64）
#include "render/texture.h"
#include <algorithm>
#include <cmath>

namespace {

inline unsigned hash2(int x, int y, unsigned seed) {
    unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u + seed * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

inline float rnd(int x, int y, unsigned seed) {
    return (float)(hash2(x, y, seed) & 0xffffu) / 65535.0f;
}

float noise2(float x, float y, unsigned seed) {
    int ix = (int)std::floor(x), iy = (int)std::floor(y);
    float fx = x - ix, fy = y - iy;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    float a = rnd(ix, iy, seed), b = rnd(ix + 1, iy, seed);
    float c = rnd(ix, iy + 1, seed), d = rnd(ix + 1, iy + 1, seed);
    return (a + (b - a) * fx) * (1.0f - fy) + (c + (d - c) * fx) * fy;
}

float fbm(float x, float y, unsigned seed) {
    float v = 0.0f, amp = 0.55f, f = 1.0f;
    for (int i = 0; i < 3; ++i) {
        v += noise2(x * f, y * f, seed + i * 31u) * amp;
        f *= 2.0f;
        amp *= 0.5f;
    }
    return v;
}

inline uint8_t clamp8(float v) {
    return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
}

struct AtlasPainter {
    static constexpr int T = 32, N = 8, W = N * T;
    std::vector<uint8_t> img;
    AtlasPainter() : img((size_t)W * W * 4, 0) {}

    void put(int tile, int x, int y, float r, float g, float b) {
        if (x < 0 || x >= T || y < 0 || y >= T || tile < 0 || tile >= 17) return;
        int px = (tile % N) * T + x;
        int py = (tile / N) * T + y;
        size_t i = ((size_t)py * W + px) * 4;
        img[i] = clamp8(r); img[i + 1] = clamp8(g); img[i + 2] = clamp8(b); img[i + 3] = 255;
    }
    // 细腻颗粒 + 低频明暗
    void stoneBase(int tile, unsigned seed, float base = 124.0f) {
        for (int y = 0; y < T; ++y)
            for (int x = 0; x < T; ++x) {
                float n = (fbm(x * 0.18f, y * 0.18f, seed) - 0.45f) * 34.0f;
                float g = (rnd(x, y, seed + 7) - 0.5f) * 13.0f;
                float v = base + n + g;
                put(tile, x, y, v, v + 1, v + 5);
            }
        // 岩层裂缝
        for (int y = 0; y < T; ++y)
            for (int x = 0; x < T; ++x) {
                float c = noise2(x * 0.22f, y * 0.42f, seed + 91);
                if (c > 0.79f) put(tile, x, y, 78, 80, 86);
            }
    }
};

void makeOre(AtlasPainter& p, int tile, unsigned seed,
             float cr, float cg, float cb) {
    p.stoneBase(tile, seed);
    // 5 簇多面体矿晶：暗边 + 主色 + 高光
    const int cx[5] = {6, 22, 13, 26, 8};
    const int cy[5] = {7, 10, 20, 25, 27};
    for (int k = 0; k < 5; ++k) {
        for (int dy = -3; dy <= 3; ++dy)
            for (int dx = -3; dx <= 3; ++dx) {
                int x = cx[k] + dx, y = cy[k] + dy;
                float d = std::sqrt((float)(dx * dx + dy * dy)) +
                          (rnd(x, y, seed + k * 13) - 0.5f) * 0.8f;
                if (d > 2.7f) continue;
                float edge = d > 2.05f ? 0.62f : 1.0f;
                float hi = (dx + dy < -1) ? 1.22f : 1.0f;
                p.put(tile, x, y, cr * edge * hi, cg * edge * hi, cb * edge * hi);
            }
    }
}

}  // namespace

std::vector<uint8_t> makeBlockAtlas() {
    AtlasPainter p;
    constexpr int T = AtlasPainter::T;
    unsigned seed = 20261227u;

    // 0 草顶：层叠绿意 + 细草叶高光
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            float n = fbm(x * 0.20f, y * 0.20f, seed);
            float g = (rnd(x, y, seed + 3) - 0.5f) * 16.0f;
            float blade = rnd(x, y, seed + 19) > 0.86f ? 18.0f : 0.0f;
            p.put(0, x, y, 78 + n * 42 + g + blade * 0.5f,
                  138 + n * 54 + g + blade, 48 + n * 26 + g * 0.5f);
        }

    // 1 泥土：温润褐色 + 小石子
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            float n = fbm(x * 0.22f, y * 0.22f, seed + 11);
            float grit = (rnd(x, y, seed + 23) - 0.5f) * 20.0f;
            float pebble = rnd(x, y, seed + 41) > 0.94f ? 24.0f : 0.0f;
            p.put(1, x, y, 112 + n * 44 + grit + pebble,
                  78 + n * 34 + grit + pebble, 48 + n * 26 + grit + pebble);
        }

    // 2 草侧：起伏草皮 + 垂落草叶 + 泥土
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            float edge = 5.0f + noise2(x * 0.28f, 0.5f, seed + 5) * 4.0f;
            float drip = (rnd(x, y, seed + 29) > 0.89f && y < edge + 3) ? 1.0f : 0.0f;
            if (y < edge + drip) {
                float n = fbm(x * 0.20f, y * 0.20f, seed);
                float g = (rnd(x, y, seed + 3) - 0.5f) * 14.0f;
                float top = y < 2 ? 16.0f : 0.0f;
                p.put(2, x, y, 78 + n * 40 + g + top, 140 + n * 52 + g + top, 48 + n * 24 + g);
            } else {
                float n = fbm(x * 0.22f, y * 0.22f, seed + 11);
                float grit = (rnd(x, y, seed + 23) - 0.5f) * 18.0f;
                float shadow = y < edge + 3 ? -18.0f : 0.0f;
                p.put(2, x, y, 112 + n * 44 + grit + shadow,
                      78 + n * 34 + grit + shadow, 48 + n * 26 + grit + shadow);
            }
        }

    // 3 石头：岩层 + 裂缝 + 亮暗斑
    p.stoneBase(3, seed + 100);

    // 4 沙子：柔和波纹 + 亮粒
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            float wave = std::sin((x * 0.35f + y * 0.18f) + noise2(x * 0.1f, y * 0.1f, seed + 51) * 2.0f) * 7.0f;
            float grain = (rnd(x, y, seed + 57) - 0.5f) * 14.0f;
            float sparkle = rnd(x, y, seed + 63) > 0.96f ? 20.0f : 0.0f;
            p.put(4, x, y, 218 + wave + grain + sparkle, 206 + wave + grain + sparkle,
                  158 + wave + grain + sparkle);
        }

    // 5 木头侧：竖向树皮沟壑 + 节疤
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            float ridge = noise2(x * 0.45f, y * 0.09f, seed + 71) * 38.0f;
            float grain = (rnd(x, y, seed + 73) - 0.5f) * 10.0f;
            float knot = (x - 21) * (x - 21) + (y - 18) * (y - 18) < 18 ? -26.0f : 0.0f;
            p.put(5, x, y, 88 + ridge + grain + knot, 62 + ridge * 0.72f + grain + knot,
                  38 + ridge * 0.45f + grain + knot * 0.5f);
        }

    // 6 木头顶：同心年轮 + 髓心 + 边材
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            float dx = x - 15.5f, dy = y - 15.5f;
            float r = std::sqrt(dx * dx + dy * dy) +
                      (noise2(x * 0.18f, y * 0.18f, seed + 81) - 0.5f) * 2.4f;
            float ring = std::sin(r * 1.55f) * 15.0f;
            float bark = r > 14.6f ? -42.0f : 0.0f;
            float n = (rnd(x, y, seed + 83) - 0.5f) * 8.0f;
            p.put(6, x, y, 162 + ring + bark + n, 122 + ring * 0.8f + bark + n,
                  76 + ring * 0.55f + bark + n);
        }

    // 7 树叶：团簇明暗 + 叶脉点
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            float n = fbm(x * 0.28f, y * 0.28f, seed + 91);
            float leaf = rnd(x, y, seed + 97) > 0.82f ? 24.0f : 0.0f;
            float dark = n < 0.36f ? -18.0f : 0.0f;
            p.put(7, x, y, 44 + n * 48 + leaf + dark, 104 + n * 66 + leaf + dark,
                  36 + n * 34 + leaf * 0.5f + dark);
        }

    // 8 木板：错缝 + 木纹 + 钉头
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            int row = y / 8;
            float grain = noise2(x * 0.14f, y * 0.55f, seed + 101) * 20.0f;
            float seam = (y % 8 == 0) ? -52.0f : ((y % 8 == 7) ? 10.0f : 0.0f);
            int jx = (row % 2) ? 6 : 22;
            float vseam = (std::abs(x - jx) <= 0) ? -44.0f : 0.0f;
            float nail = ((std::abs(x - jx) <= 1) && (y % 8 == 2 || y % 8 == 6)) ? -65.0f : 0.0f;
            p.put(8, x, y, 186 + grain + seam + vseam + nail,
                  144 + grain * 0.8f + seam + vseam + nail,
                  88 + grain * 0.5f + seam + vseam + nail);
        }

    // 9 圆石：不规则石块 + 缝隙 + 顶部高光
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            float warp = noise2(x * 0.25f, y * 0.25f, seed + 111) * 3.0f;
            bool gap = std::fabs(std::fmod(x + warp, 10.0f)) < 0.85f ||
                       std::fmod(y + warp * 0.7f, 9.0f) < 0.85f;
            float n = (fbm(x * 0.2f, y * 0.2f, seed + 113) - 0.45f) * 26.0f;
            float hi = (!gap && y % 9 < 2) ? 18.0f : 0.0f;
            float v = gap ? 72 + n * 0.4f : 136 + n + hi;
            p.put(9, x, y, v, v, v + 5);
        }

    // 10 砖块：错缝红砖 + 灰浆 + 砖面高光
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            int row = y / 8;
            bool mortar = (y % 8 == 0) || ((x + row * 8) % 16 == 0);
            float n = (fbm(x * 0.22f, y * 0.22f, seed + 121) - 0.45f) * 22.0f;
            if (mortar) p.put(10, x, y, 196 + n * 0.4f, 192 + n * 0.4f, 184 + n * 0.4f);
            else {
                float hi = (y % 8 == 1) ? 16.0f : 0.0f;
                p.put(10, x, y, 164 + n + hi, 80 + n * 0.7f + hi, 66 + n * 0.6f + hi);
            }
        }

    // 11 雪：蓝白柔光 + 冰晶闪点
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            float n = fbm(x * 0.18f, y * 0.18f, seed + 131) * 14.0f;
            float sparkle = rnd(x, y, seed + 137) > 0.95f ? 16.0f : 0.0f;
            p.put(11, x, y, 228 + n + sparkle, 236 + n + sparkle, 248 + sparkle);
        }

    // 12 金矿 / 13 钻石矿
    makeOre(p, 12, seed + 141, 248.0f, 206.0f, 68.0f);
    makeOre(p, 13, seed + 151, 92.0f, 226.0f, 238.0f);

    // 14 工作台顶面：木面 + 3x3 合成网格 + 深色边框
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            float grain = noise2(x * 0.16f, y * 0.30f, seed + 161) * 18.0f;
            float v = 176 + grain;
            float cr = v, cg = v * 0.76f, cb = v * 0.46f;
            bool border = x < 2 || y < 2 || x >= T - 2 || y >= T - 2;
            bool grid = (x % 10 == 0 || y % 10 == 0);
            if (border) { cr *= 0.60f; cg *= 0.60f; cb *= 0.60f; }
            else if (grid) { cr = 92; cg = 66; cb = 38; }
            else if (x % 10 == 1 || y % 10 == 1) { cr *= 1.06f; cg *= 1.06f; cb *= 1.06f; }
            p.put(14, x, y, cr, cg, cb);
        }

    // 15 工作台侧面：木板 + 顶沿 + 挂着的锯子与锤子
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            float grain = noise2(x * 0.14f, y * 0.55f, seed + 171) * 18.0f;
            float seam = (y % 8 == 0) ? -46.0f : 0.0f;
            float v = 148 + grain + seam;
            float cr = v, cg = v * 0.74f, cb = v * 0.44f;
            if (y < 4) { cr = 96; cg = 68; cb = 40; }
            p.put(15, x, y, cr, cg, cb);
        }
    {
        auto bar = [&](int x0, int y0, int x1, int y1, int r, int g, int b) {
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) p.put(15, x, y, (float)r, (float)g, (float)b);
        };
        bar(6, 10, 12, 12, 200, 204, 210);    // 锯片
        bar(6, 13, 6, 22, 92, 62, 36);        // 锯柄
        bar(19, 9, 24, 11, 208, 210, 214);    // 锤头
        bar(21, 12, 22, 24, 110, 74, 42);     // 锤柄
    }

    return p.img;
}

std::vector<uint8_t> makeMobTexture(
    const std::map<std::string, std::array<uint8_t, 3>>& tints) {
    // 128x128 分区调色板：4 个物种 x 8 个材质槽（每槽 16x32）
    const int S = 128;
    std::vector<uint8_t> img((size_t)S * S * 4, 0);
    auto put = [&](int x, int y, float r, float g, float b) {
        if (x < 0 || x >= S || y < 0 || y >= S) return;
        size_t i = ((size_t)y * S + x) * 4;
        img[i] = clamp8(r); img[i + 1] = clamp8(g); img[i + 2] = clamp8(b); img[i + 3] = 255;
    };
    static const char* names[4] = {"sheep", "pig", "cow", "chicken"};
    // 每物种 8 个槽：主色/暗部/浅色/深色/眼白/粉红/斑纹/高光
    float pal[4][8][3] = {
        {{242,236,222},{204,194,178},{252,248,240},{68,60,58},{252,252,255},{232,158,156},{224,216,202},{255,250,240}},
        {{242,166,174},{204,120,132},{252,198,202},{94,60,66},{252,250,250},{236,124,138},{216,136,146},{255,218,218}},
        {{118,80,56},{78,52,38},{244,240,230},{56,44,38},{250,250,250},{224,158,152},{240,236,226},{234,220,192}},
        {{236,232,222},{192,186,176},{252,250,244},{52,44,44},{252,252,252},{208,52,52},{180,168,156},{240,170,56}},
    };
    // 模组 FS 染色：覆盖主色、暗部、浅色三个槽
    for (int sp = 0; sp < 4; ++sp) {
        auto it = tints.find(names[sp]);
        if (it == tints.end()) continue;
        auto c = it->second;
        pal[sp][0][0] = c[0]; pal[sp][0][1] = c[1]; pal[sp][0][2] = c[2];
        pal[sp][1][0] = c[0] * 0.82f; pal[sp][1][1] = c[1] * 0.82f; pal[sp][1][2] = c[2] * 0.82f;
        pal[sp][2][0] = std::min(255.0f, c[0] * 1.06f + 8);
        pal[sp][2][1] = std::min(255.0f, c[1] * 1.06f + 8);
        pal[sp][2][2] = std::min(255.0f, c[2] * 1.06f + 8);
    }
    unsigned seed = 777u;
    for (int sp = 0; sp < 4; ++sp) {
        for (int slot = 0; slot < 8; ++slot) {
            bool fuzzy = slot == 0 || slot == 1 || slot == 2 || slot == 6;
            for (int y = 0; y < 32; ++y) {
                for (int x = 0; x < 16; ++x) {
                    float n = fuzzy ? (noise2(x * 0.28f + slot * 3, y * 0.28f + sp * 5, seed) - 0.5f) * 22.0f
                                    : (rnd(x + slot * 16, y + sp * 32, seed + 9) - 0.5f) * 5.0f;
                    float grain = (rnd(x + slot * 7, y + sp * 11, seed + 17) - 0.5f) * (fuzzy ? 12.0f : 4.0f);
                    float shade = (1.0f - y / 32.0f) * (fuzzy ? 10.0f : 2.0f);
                    put(slot * 16 + x, sp * 32 + y,
                        pal[sp][slot][0] + n + grain + shade,
                        pal[sp][slot][1] + n + grain + shade,
                        pal[sp][slot][2] + n + grain + shade);
                }
            }
        }
    }
    return img;
}
