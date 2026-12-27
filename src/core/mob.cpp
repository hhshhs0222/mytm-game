// 多方块体素生物：羊 / 猪 / 牛 / 鸡，逐方块拼装 + 独立肢体动画 + 自然生成
#include "core/mob.h"
#include "core/world.h"
#include "core/block.h"
#include <algorithm>
#include <cmath>

namespace {

// 与 mesher 相同的 6 个面（+X -X +Y -Y +Z -Z），保证 CCW 剔除一致
struct Face { float c[4][3]; float uv[4][2]; float shade; };
const Face FACES[6] = {
    {{{1,0,1},{1,0,0},{1,1,0},{1,1,1}}, {{0,1},{1,1},{1,0},{0,0}}, 0.80f},
    {{{0,0,0},{0,0,1},{0,1,1},{0,1,0}}, {{0,1},{1,1},{1,0},{0,0}}, 0.80f},
    {{{0,1,0},{0,1,1},{1,1,1},{1,1,0}}, {{0,0},{0,1},{1,1},{1,0}}, 1.00f},
    {{{0,0,0},{1,0,0},{1,0,1},{0,0,1}}, {{0,0},{1,0},{1,1},{0,1}}, 0.55f},
    {{{0,0,1},{1,0,1},{1,1,1},{0,1,1}}, {{0,1},{1,1},{1,0},{0,0}}, 0.90f},
    {{{0,0,0},{0,1,0},{1,1,0},{1,0,0}}, {{0,1},{0,0},{1,0},{1,1}}, 0.90f},
};

// 128x128 生物调色板：每个物种占 32 行 x 128 列，8 个 16x32 材质槽
struct Vox {
    float x, y, z, sx, sy, sz;
    int slot;
    float shade = 1.0f;
};

void addVoxel(MeshData& md, const Vox& v, Species sp) {
    float eps = 0.35f / 128.0f;
    float u0 = (v.slot * 16.0f) / 128.0f + eps;
    float u1 = ((v.slot + 1) * 16.0f) / 128.0f - eps;
    float v0 = ((int)sp * 32.0f) / 128.0f + eps;
    float v1 = (((int)sp + 1) * 32.0f) / 128.0f - eps;
    for (int f = 0; f < 6; ++f) {
        uint32_t base = (uint32_t)md.vertices.size();
        for (int i = 0; i < 4; ++i) {
            Vertex vt;
            vt.x = v.x + FACES[f].c[i][0] * v.sx;
            vt.y = v.y + FACES[f].c[i][1] * v.sy;
            vt.z = v.z + FACES[f].c[i][2] * v.sz;
            vt.u = u0 + FACES[f].uv[i][0] * (u1 - u0);
            vt.v = v0 + FACES[f].uv[i][1] * (v1 - v0);
            vt.shade = FACES[f].shade * v.shade;
            md.vertices.push_back(vt);
        }
        md.indices.push_back(base + 0);
        md.indices.push_back(base + 1);
        md.indices.push_back(base + 2);
        md.indices.push_back(base + 0);
        md.indices.push_back(base + 2);
        md.indices.push_back(base + 3);
    }
}

void box(ModelPart& p, Species sp, float x, float y, float z,
         float sx, float sy, float sz, int slot, float shade = 1.0f) {
    addVoxel(p.mesh, {x, y, z, sx, sy, sz, slot, shade}, sp);
}

// 四条腿通用：每腿 2 块（上段 + 深色蹄）
void addLeg(ModelPart& p, Species sp, float x, float z, float w, float h, int coat, int hoof) {
    box(p, sp, x, 0.05f, z, w, h - 0.05f, w, coat);
    box(p, sp, x - 0.006f, 0.0f, z - 0.006f, w + 0.012f, 0.07f, w + 0.012f, hoof, 0.95f);
}

std::vector<ModelPart> sheep() {
    constexpr Species S = Species::Sheep;
    std::vector<ModelPart> out(7);
    // 0 躯干：蓬松羊毛由多块错层组合
    box(out[0], S, -0.30f, 0.32f, -0.44f, 0.60f, 0.44f, 0.88f, 2);
    box(out[0], S, -0.24f, 0.68f, -0.38f, 0.48f, 0.16f, 0.76f, 2, 1.02f);
    const float wool[4][4] = {
        {-0.34f, 0.42f, -0.34f, 0.12f}, {0.22f, 0.42f, -0.34f, 0.12f},
        {-0.34f, 0.46f,  0.10f, 0.12f}, {0.22f, 0.46f,  0.10f, 0.12f},
    };
    for (const auto& w : wool) box(out[0], S, w[0], w[1], w[2], w[3], 0.26f, 0.26f, 0, 1.01f);
    box(out[0], S, -0.22f, 0.40f, 0.38f, 0.44f, 0.30f, 0.14f, 2);
    box(out[0], S, -0.26f, 0.30f, -0.50f, 0.52f, 0.34f, 0.10f, 2);
    out[0].pivot = Vec3(0, 0, 0);

    // 1 头：深色脸 + 白额毛 + 垂耳 + 眼睛 + 口鼻
    box(out[1], S, -0.16f, 0.62f, 0.44f, 0.32f, 0.32f, 0.32f, 1);
    box(out[1], S, -0.15f, 0.86f, 0.42f, 0.30f, 0.11f, 0.30f, 2);
    box(out[1], S, -0.24f, 0.78f, 0.48f, 0.08f, 0.11f, 0.07f, 1);
    box(out[1], S,  0.16f, 0.78f, 0.48f, 0.08f, 0.11f, 0.07f, 1);
    box(out[1], S, -0.11f, 0.74f, 0.755f, 0.055f, 0.065f, 0.012f, 4);
    box(out[1], S,  0.055f, 0.74f, 0.755f, 0.055f, 0.065f, 0.012f, 4);
    box(out[1], S, -0.095f, 0.74f, 0.768f, 0.030f, 0.048f, 0.012f, 3);
    box(out[1], S,  0.065f, 0.74f, 0.768f, 0.030f, 0.048f, 0.012f, 3);
    box(out[1], S, -0.08f, 0.64f, 0.75f, 0.16f, 0.09f, 0.06f, 5);
    out[1].pivot = Vec3(0, 0.62f, 0.44f);

    // 2..5 四腿
    const float xs[2] = {-0.25f, 0.13f};
    for (int i = 0; i < 2; ++i) {
        addLeg(out[2 + i], S, xs[i], 0.24f, 0.12f, 0.33f, 1, 3);
        addLeg(out[4 + i], S, xs[i], -0.32f, 0.12f, 0.33f, 1, 3);
    }
    out[2].pivot = Vec3(-0.19f, 0.33f, 0.30f);
    out[3].pivot = Vec3( 0.19f, 0.33f, 0.30f);
    out[4].pivot = Vec3(-0.19f, 0.33f, -0.26f);
    out[5].pivot = Vec3( 0.19f, 0.33f, -0.26f);

    // 6 短尾
    box(out[6], S, -0.08f, 0.54f, -0.56f, 0.16f, 0.16f, 0.14f, 2);
    out[6].pivot = Vec3(0, 0.58f, -0.50f);
    return out;
}

std::vector<ModelPart> pig() {
    constexpr Species S = Species::Pig;
    std::vector<ModelPart> out(7);
    // 0 躯干：圆润分层 + 背部斑点
    box(out[0], S, -0.30f, 0.30f, -0.44f, 0.60f, 0.44f, 0.86f, 0);
    box(out[0], S, -0.25f, 0.68f, -0.36f, 0.50f, 0.12f, 0.70f, 0, 1.02f);
    box(out[0], S, -0.22f, 0.28f, -0.28f, 0.44f, 0.10f, 0.54f, 2, 0.96f);
    box(out[0], S, -0.12f, 0.79f, -0.18f, 0.22f, 0.03f, 0.18f, 6);
    box(out[0], S,  0.08f, 0.79f,  0.14f, 0.14f, 0.03f, 0.16f, 6);
    out[0].pivot = Vec3(0, 0, 0);

    // 1 头：大鼻子 + 鼻孔 + 招风耳
    box(out[1], S, -0.19f, 0.52f, 0.40f, 0.38f, 0.36f, 0.34f, 0);
    box(out[1], S, -0.13f, 0.56f, 0.72f, 0.26f, 0.19f, 0.10f, 5);
    box(out[1], S, -0.08f, 0.61f, 0.815f, 0.045f, 0.065f, 0.012f, 3);
    box(out[1], S,  0.035f, 0.61f, 0.815f, 0.045f, 0.065f, 0.012f, 3);
    box(out[1], S, -0.22f, 0.80f, 0.42f, 0.13f, 0.17f, 0.09f, 0);
    box(out[1], S,  0.09f, 0.80f, 0.42f, 0.13f, 0.17f, 0.09f, 0);
    box(out[1], S, -0.20f, 0.81f, 0.495f, 0.09f, 0.13f, 0.012f, 5);
    box(out[1], S,  0.11f, 0.81f, 0.495f, 0.09f, 0.13f, 0.012f, 5);
    box(out[1], S, -0.13f, 0.72f, 0.733f, 0.055f, 0.06f, 0.012f, 4);
    box(out[1], S,  0.075f, 0.72f, 0.733f, 0.055f, 0.06f, 0.012f, 4);
    box(out[1], S, -0.115f, 0.72f, 0.746f, 0.030f, 0.045f, 0.012f, 3);
    box(out[1], S,  0.085f, 0.72f, 0.746f, 0.030f, 0.045f, 0.012f, 3);
    out[1].pivot = Vec3(0, 0.52f, 0.42f);

    const float xs[2] = {-0.25f, 0.13f};
    for (int i = 0; i < 2; ++i) {
        addLeg(out[2 + i], S, xs[i], 0.24f, 0.13f, 0.30f, 0, 3);
        addLeg(out[4 + i], S, xs[i], -0.32f, 0.13f, 0.30f, 0, 3);
    }
    out[2].pivot = Vec3(-0.18f, 0.30f, 0.30f);
    out[3].pivot = Vec3( 0.18f, 0.30f, 0.30f);
    out[4].pivot = Vec3(-0.18f, 0.30f, -0.26f);
    out[5].pivot = Vec3( 0.18f, 0.30f, -0.26f);

    // 6 卷尾（3 个小块）
    box(out[6], S, -0.04f, 0.62f, -0.50f, 0.08f, 0.07f, 0.10f, 5);
    box(out[6], S, -0.04f, 0.66f, -0.58f, 0.08f, 0.10f, 0.07f, 5);
    box(out[6], S, -0.04f, 0.72f, -0.55f, 0.08f, 0.07f, 0.07f, 5);
    out[6].pivot = Vec3(0, 0.60f, -0.46f);
    return out;
}

std::vector<ModelPart> cow() {
    constexpr Species S = Species::Cow;
    std::vector<ModelPart> out(7);
    // 0 躯干：棕色大块 + 多块白斑 + 肩峰
    box(out[0], S, -0.34f, 0.40f, -0.50f, 0.68f, 0.52f, 1.00f, 0);
    box(out[0], S, -0.28f, 0.88f, -0.40f, 0.56f, 0.11f, 0.80f, 0, 1.02f);
    box(out[0], S, -0.22f, 0.90f, -0.32f, 0.24f, 0.03f, 0.26f, 2);
    box(out[0], S,  0.06f, 0.90f,  0.10f, 0.22f, 0.03f, 0.24f, 2);
    box(out[0], S, -0.35f, 0.50f, -0.18f, 0.02f, 0.28f, 0.28f, 2);
    box(out[0], S,  0.33f, 0.58f,  0.14f, 0.02f, 0.24f, 0.24f, 2);
    box(out[0], S, -0.28f, 0.54f, -0.52f, 0.20f, 0.26f, 0.03f, 2);
    out[0].pivot = Vec3(0, 0, 0);

    // 1 头：白额星 + 双角 + 大口鼻
    box(out[1], S, -0.21f, 0.70f, 0.48f, 0.42f, 0.40f, 0.36f, 0);
    box(out[1], S, -0.09f, 0.98f, 0.56f, 0.18f, 0.11f, 0.03f, 2);
    // 双角： staircase 3 块
    for (int sgn : {-1, 1}) {
        float x = sgn < 0 ? -0.26f : 0.20f;
        box(out[1], S, x, 1.06f, 0.54f, 0.07f, 0.10f, 0.08f, 7);
        box(out[1], S, x + sgn * 0.05f, 1.13f, 0.54f, 0.07f, 0.08f, 0.08f, 7);
        box(out[1], S, x + sgn * 0.09f, 1.18f, 0.55f, 0.06f, 0.07f, 0.07f, 7);
    }
    // 耳
    box(out[1], S, -0.30f, 0.88f, 0.52f, 0.10f, 0.10f, 0.06f, 1);
    box(out[1], S,  0.20f, 0.88f, 0.52f, 0.10f, 0.10f, 0.06f, 1);
    // 口鼻与鼻孔
    box(out[1], S, -0.16f, 0.68f, 0.82f, 0.32f, 0.22f, 0.14f, 5);
    box(out[1], S, -0.11f, 0.76f, 0.955f, 0.05f, 0.05f, 0.012f, 3);
    box(out[1], S,  0.06f, 0.76f, 0.955f, 0.05f, 0.05f, 0.012f, 3);
    // 眼睛
    box(out[1], S, -0.15f, 0.90f, 0.835f, 0.06f, 0.07f, 0.012f, 4);
    box(out[1], S,  0.09f, 0.90f, 0.835f, 0.06f, 0.07f, 0.012f, 4);
    box(out[1], S, -0.135f, 0.90f, 0.848f, 0.03f, 0.05f, 0.012f, 3);
    box(out[1], S,  0.105f, 0.90f, 0.848f, 0.03f, 0.05f, 0.012f, 3);
    out[1].pivot = Vec3(0, 0.70f, 0.48f);

    const float xs[2] = {-0.30f, 0.16f};
    for (int i = 0; i < 2; ++i) {
        addLeg(out[2 + i], S, xs[i], 0.28f, 0.14f, 0.42f, 0, 3);
        addLeg(out[4 + i], S, xs[i], -0.38f, 0.14f, 0.42f, 0, 3);
    }
    out[2].pivot = Vec3(-0.23f, 0.42f, 0.35f);
    out[3].pivot = Vec3( 0.23f, 0.42f, 0.35f);
    out[4].pivot = Vec3(-0.23f, 0.42f, -0.31f);
    out[5].pivot = Vec3( 0.23f, 0.42f, -0.31f);

    // 6 长尾 + 尾穗
    box(out[6], S, -0.03f, 0.62f, -0.58f, 0.06f, 0.30f, 0.06f, 0);
    box(out[6], S, -0.05f, 0.36f, -0.58f, 0.10f, 0.14f, 0.09f, 3);
    out[6].pivot = Vec3(0, 0.86f, -0.52f);
    return out;
}

std::vector<ModelPart> chicken() {
    constexpr Species S = Species::Chicken;
    std::vector<ModelPart> out(7);
    // 0 躯干：圆润白身 + 胸
    box(out[0], S, -0.15f, 0.22f, -0.20f, 0.30f, 0.30f, 0.36f, 2);
    box(out[0], S, -0.12f, 0.36f, -0.16f, 0.24f, 0.10f, 0.28f, 0);
    box(out[0], S, -0.11f, 0.22f,  0.14f, 0.22f, 0.24f, 0.10f, 2);
    out[0].pivot = Vec3(0, 0, 0);

    // 1 头：红冠 3 块 + 橙喙 + 肉垂 + 眼睛
    box(out[1], S, -0.10f, 0.48f, 0.12f, 0.20f, 0.20f, 0.20f, 2);
    box(out[1], S, -0.07f, 0.68f, 0.16f, 0.05f, 0.09f, 0.07f, 5);
    box(out[1], S, -0.02f, 0.70f, 0.16f, 0.05f, 0.11f, 0.07f, 5);
    box(out[1], S,  0.03f, 0.68f, 0.16f, 0.05f, 0.08f, 0.07f, 5);
    box(out[1], S, -0.06f, 0.52f, 0.31f, 0.12f, 0.07f, 0.11f, 7);
    box(out[1], S, -0.04f, 0.45f, 0.30f, 0.08f, 0.07f, 0.05f, 5);
    box(out[1], S, -0.085f, 0.58f, 0.313f, 0.035f, 0.045f, 0.012f, 4);
    box(out[1], S,  0.05f, 0.58f, 0.313f, 0.035f, 0.045f, 0.012f, 4);
    box(out[1], S, -0.073f, 0.58f, 0.326f, 0.020f, 0.032f, 0.012f, 3);
    box(out[1], S,  0.062f, 0.58f, 0.326f, 0.020f, 0.032f, 0.012f, 3);
    out[1].pivot = Vec3(0, 0.48f, 0.16f);

    // 2、3 左右翅膀（每翅 2 块，可扇动）
    for (int s = 0; s < 2; ++s) {
        float x = s == 0 ? -0.19f : 0.13f;
        box(out[2 + s], S, x, 0.32f, -0.18f, 0.06f, 0.18f, 0.30f, 0);
        box(out[2 + s], S, x + (s == 0 ? -0.01f : 0.01f), 0.28f, -0.24f,
            0.06f, 0.12f, 0.18f, 6);
    }
    out[2].pivot = Vec3(-0.14f, 0.48f, -0.05f);
    out[3].pivot = Vec3( 0.14f, 0.48f, -0.05f);

    // 4、5 两条细腿 + 爪
    for (int s = 0; s < 2; ++s) {
        float x = s == 0 ? -0.09f : 0.04f;
        box(out[4 + s], S, x, 0.04f, 0.02f, 0.05f, 0.19f, 0.05f, 7);
        box(out[4 + s], S, x - 0.03f, 0.0f, 0.02f, 0.11f, 0.04f, 0.09f, 7);
    }
    out[4].pivot = Vec3(-0.06f, 0.23f, 0.04f);
    out[5].pivot = Vec3( 0.06f, 0.23f, 0.04f);

    // 6 扇形尾羽
    box(out[6], S, -0.10f, 0.42f, -0.28f, 0.07f, 0.14f, 0.18f, 6);
    box(out[6], S,  0.03f, 0.44f, -0.28f, 0.07f, 0.16f, 0.18f, 1);
    box(out[6], S, -0.03f, 0.48f, -0.30f, 0.06f, 0.18f, 0.16f, 0);
    out[6].pivot = Vec3(0, 0.36f, -0.20f);
    return out;
}

float frand(unsigned& s) {
    s = s * 1664525u + 1013904223u;
    return (float)((s >> 8) & 0xffffu) / 65535.0f;   // 0..1
}

}  // namespace

const char* speciesName(Species sp) {
    switch (sp) {
        case Species::Sheep: return "羊";
        case Species::Pig: return "猪";
        case Species::Cow: return "牛";
        case Species::Chicken: return "鸡";
        default: return "生物";
    }
}

float speciesBaseSpeed(Species sp) {
    switch (sp) {
        case Species::Sheep: return 1.35f;
        case Species::Pig: return 1.55f;
        case Species::Cow: return 1.15f;
        case Species::Chicken: return 2.05f;
        default: return 1.4f;
    }
}

std::vector<ModelPart> buildMobParts(Species sp) {
    switch (sp) {
        case Species::Sheep: return sheep();
        case Species::Pig: return pig();
        case Species::Cow: return cow();
        case Species::Chicken: return chicken();
        default: return sheep();
    }
}

MeshData buildMobModel() {
    MeshData all;
    for (const ModelPart& p : buildMobParts(Species::Sheep)) {
        uint32_t base = (uint32_t)all.vertices.size();
        all.vertices.insert(all.vertices.end(), p.mesh.vertices.begin(), p.mesh.vertices.end());
        for (uint32_t idx : p.mesh.indices) all.indices.push_back(base + idx);
    }
    return all;
}

void Mob::update(float dt, const World& w, float speedScale, float spawnScale) {
    (void)spawnScale;
    float spd = speed * speedScale;
    if (flee > 0.0f) {
        // 受击后朝远离攻击者的方向加速逃跑
        flee -= dt;
        float ax = pos.x - fleeFrom.x, az = pos.z - fleeFrom.z;
        if (ax * ax + az * az > 0.04f) yaw = std::atan2(ax, -az);
        spd *= 1.9f;
        timer = 0.6f;
    } else {
        timer -= dt;
        if (timer <= 0) {
            yaw += (frand(seed) - 0.5f) * 2.8f;
            timer = 1.5f + frand(seed) * 2.5f;
        }
    }
    float dx = std::sin(yaw) * spd * dt;
    float dz = -std::cos(yaw) * spd * dt;
    float nx = pos.x + dx, nz = pos.z + dz;
    int cy = (int)std::floor(pos.y + 0.01f);
    int gx = (int)std::floor(nx), gz = (int)std::floor(nz);
    bool blocked = isSolid(w.getBlock(gx, cy, gz)) || isSolid(w.getBlock(gx, cy + 1, gz));
    int ground = cy - 1;
    bool gap = !isSolid(w.getBlock(gx, ground, gz));
    if (blocked || gap) {
        yaw += 2.2f;
        timer = 0.8f;
    } else {
        pos.x = nx;
        pos.z = nz;
        int surf = w.columnSurface(gx, gz);
        if (surf >= 0) pos.y = (float)surf + 1.0f;
        phase += spd * dt * 5.0f;
    }
    cryTimer -= dt;
}

std::vector<Mob> spawnMobs(const World& w, unsigned seed,
                           const std::map<std::string, float>& spawnWeights,
                           int maxCount) {
    std::vector<Mob> out;
    unsigned s = seed ? seed : 4242u;
    auto weight = [&](Species sp) {
        auto it = spawnWeights.find(speciesName(sp));
        return it == spawnWeights.end() ? 1.0f : std::max(0.0f, it->second);
    };
    int attempts = 220 + maxCount * 12;
    for (int i = 0; i < attempts && (int)out.size() < maxCount; ++i) {
        s = s * 1664525u + 1013904223u;
        int x = 4 + (int)((s >> 8) % (w.sx() - 8));
        s = s * 1664525u + 1013904223u;
        int z = 4 + (int)((s >> 8) % (w.sz() - 8));
        int hh = w.columnSurface(x, z);
        if (hh < 0 || hh > w.sy() - 6) continue;
        uint8_t top = w.getBlock(x, hh, z);
        if (top != GRASS && top != SAND && top != SNOW) continue;
        // 按群系分配物种权重：雪地多羊、沙地多鸡、草地均衡
        float ws[4] = {1.0f, 1.0f, 1.0f, 0.7f};
        if (top == SNOW) { ws[0] = 2.2f; ws[1] = 0.3f; ws[2] = 1.4f; ws[3] = 0.15f; }
        else if (top == SAND) { ws[0] = 0.25f; ws[1] = 0.7f; ws[2] = 0.4f; ws[3] = 2.0f; }
        for (int k = 0; k < 4; ++k) ws[k] *= weight((Species)k);
        float tot = ws[0] + ws[1] + ws[2] + ws[3];
        if (tot <= 0.001f) continue;
        float pick = frand(s) * tot;
        int sp = 3;
        for (int k = 0; k < 4; ++k) { pick -= ws[k]; if (pick <= 0) { sp = k; break; } }
        float yaw = frand(s) * 6.28f;
        out.emplace_back(Vec3((float)x + 0.5f, (float)hh + 1.0f, (float)z + 0.5f),
                         yaw, s, (Species)sp);
    }
    return out;
}
