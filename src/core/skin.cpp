#include "core/skin.h"
#include <cstring>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

static void fillRect(std::vector<uint8_t>& px, int x0, int y0, int w, int h,
                     uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    for (int y = y0; y < y0 + h; ++y)
        for (int x = x0; x < x0 + w; ++x) {
            if (x < 0 || x >= 64 || y < 0 || y >= 64) continue;
            size_t i = (size_t)(y * 64 + x) * 4;
            px[i] = r; px[i + 1] = g; px[i + 2] = b; px[i + 3] = a;
        }
}

// 按经典 64x64 皮肤布局填充一个部件盒的 6 个 UV 面
static void paintUvBox(std::vector<uint8_t>& p, int su, int sv, int w, int h, int d,
                       const uint8_t top[3], const uint8_t side[3],
                       const uint8_t front[3], const uint8_t bottom[3]) {
    fillRect(p, su + d,     sv,     w, d, top[0], top[1], top[2]);
    fillRect(p, su + d + w, sv,     w, d, bottom[0], bottom[1], bottom[2]);
    fillRect(p, su,         sv + d, d, h, side[0], side[1], side[2]);
    fillRect(p, su + d + w, sv + d, d, h, side[0], side[1], side[2]);
    fillRect(p, su + d,     sv + d, w, h, front[0], front[1], front[2]);
    fillRect(p, su + 2*d+w, sv + d, w, h, side[0], side[1], side[2]);
}

Skin Skin::makeDefault() {
    Skin s;
    s.width = 64; s.height = 64;
    s.rgba.assign(64 * 64 * 4, 0);
    auto& p = s.rgba;

    const uint8_t skin[3]   = {226, 184, 150};
    const uint8_t skinS[3]  = {192, 146, 116};
    const uint8_t hair[3]   = {82, 54, 38};
    const uint8_t hairHi[3] = {122, 84, 58};
    const uint8_t shirt[3]  = {36, 152, 178};
    const uint8_t shirtD[3] = {24, 112, 138};
    const uint8_t shirtH[3] = {74, 192, 210};
    const uint8_t pants[3]  = {56, 72, 138};
    const uint8_t shoe[3]   = {52, 42, 42};
    const uint8_t sole[3]   = {92, 82, 80};

    // 头：8x8x8，su=0 sv=0
    paintUvBox(p, 0, 0, 8, 8, 8, hair, skinS, skin, skinS);
    // 头发：头顶 + 后脑 + 两侧刘海 + 正面刘海（细高光，避免大色块）
    fillRect(p, 8, 0, 8, 8, hair[0], hair[1], hair[2]);
    for (int x = 9; x < 16; x += 3)
        fillRect(p, x, 0, 1, 6, hairHi[0], hairHi[1], hairHi[2]);
    fillRect(p, 24, 8, 8, 6, hair[0], hair[1], hair[2]);
    fillRect(p, 24, 13, 8, 1, hairHi[0], hairHi[1], hairHi[2]);
    fillRect(p, 0, 8, 8, 4, hair[0], hair[1], hair[2]);
    fillRect(p, 16, 8, 8, 4, hair[0], hair[1], hair[2]);
    fillRect(p, 8, 8, 8, 2, hair[0], hair[1], hair[2]);
    fillRect(p, 8, 10, 1, 1, hair[0], hair[1], hair[2]);
    fillRect(p, 15, 10, 1, 1, hair[0], hair[1], hair[2]);
    // 耳朵
    fillRect(p, 0, 12, 1, 1, skinS[0], skinS[1], skinS[2]);
    fillRect(p, 23, 12, 1, 1, skinS[0], skinS[1], skinS[2]);
    // 精致五官：1x2 眼睛 + 鼻影 + 浅笑 + 淡腮红
    fillRect(p, 10, 11, 1, 2, 248, 248, 252);
    fillRect(p, 13, 11, 1, 2, 248, 248, 252);
    fillRect(p, 10, 12, 1, 1, 52, 82, 148);
    fillRect(p, 13, 12, 1, 1, 52, 82, 148);
    fillRect(p, 11, 13, 2, 1, skinS[0], skinS[1], skinS[2]);
    fillRect(p, 11, 14, 2, 1, 166, 104, 94);
    fillRect(p, 9, 13, 1, 1, 230, 166, 154);
    fillRect(p, 14, 13, 1, 1, 230, 166, 154);

    // 身体：8x12x4，su=16 sv=16
    paintUvBox(p, 16, 16, 8, 12, 4, shirtH, shirtD, shirt, shirtD);
    // 正面 (20..28, 20..32)：细衣领、胸线、MOUSTACHE 小胡子徽章、细腰带
    fillRect(p, 22, 20, 4, 1, shirtD[0], shirtD[1], shirtD[2]);
    fillRect(p, 20, 26, 8, 1, shirtH[0], shirtH[1], shirtH[2]);
    fillRect(p, 23, 23, 1, 1, 76, 58, 48);   // 小胡子徽章
    fillRect(p, 25, 23, 1, 1, 76, 58, 48);
    fillRect(p, 23, 24, 2, 1, 76, 58, 48);
    fillRect(p, 20, 30, 8, 1, 68, 56, 46);   // 细腰带
    fillRect(p, 23, 30, 2, 1, 214, 178, 76); // 皮带扣
    // 背面装饰线
    fillRect(p, 35, 22, 1, 8, shirtD[0], shirtD[1], shirtD[2]);

    // 右臂：4x12x4，su=40 sv=16
    paintUvBox(p, 40, 16, 4, 12, 4, shirtH, shirt, shirt, skin);
    fillRect(p, 40, 24, 16, 4, skin[0], skin[1], skin[2]);
    fillRect(p, 40, 23, 16, 1, shirtD[0], shirtD[1], shirtD[2]);
    // 左臂：4x12x4，su=32 sv=48
    paintUvBox(p, 32, 48, 4, 12, 4, shirtH, shirt, shirt, skin);
    fillRect(p, 32, 56, 16, 4, skin[0], skin[1], skin[2]);
    fillRect(p, 32, 55, 16, 1, shirtD[0], shirtD[1], shirtD[2]);

    // 右腿：4x12x4，su=0 sv=16
    paintUvBox(p, 0, 16, 4, 12, 4, pants, pants, pants, shoe);
    fillRect(p, 0, 16, 16, 1, 48, 40, 36);   // 细腰带
    fillRect(p, 0, 28, 16, 4, shoe[0], shoe[1], shoe[2]);
    fillRect(p, 0, 31, 16, 1, sole[0], sole[1], sole[2]);
    // 左腿：4x12x4，su=16 sv=48
    paintUvBox(p, 16, 48, 4, 12, 4, pants, pants, pants, shoe);
    fillRect(p, 16, 48, 16, 1, 48, 40, 36);
    fillRect(p, 16, 60, 16, 4, shoe[0], shoe[1], shoe[2]);
    fillRect(p, 16, 63, 16, 1, sole[0], sole[1], sole[2]);

    return s;
}

bool Skin::loadPNG(const std::string& path) {
    int w = 0, h = 0, comp = 0;
    unsigned char* data = stbi_load(path.c_str(), &w, &h, &comp, 4);
    if (!data) return false;
    if (w != 64 || h != 64) { stbi_image_free(data); return false; }
    width = w; height = h;
    rgba.assign(data, data + 64 * 64 * 4);
    stbi_image_free(data);
    return true;
}

namespace {
struct UvRect { float x, y, w, h; };

// 与 mesher 相同的 6 个面（+X -X +Y -Y +Z -Z）
struct FaceDef2 { float corner[4][3]; float uv[4][2]; float shade; };
const FaceDef2 FACES[6] = {
    {{{1,0,1},{1,0,0},{1,1,0},{1,1,1}}, {{0,1},{1,1},{1,0},{0,0}}, 0.80f},
    {{{0,0,0},{0,0,1},{0,1,1},{0,1,0}}, {{0,1},{1,1},{1,0},{0,0}}, 0.80f},
    {{{0,1,0},{0,1,1},{1,1,1},{1,1,0}}, {{0,0},{0,1},{1,1},{1,0}}, 1.00f},
    {{{0,0,0},{1,0,0},{1,0,1},{0,0,1}}, {{0,0},{1,0},{1,1},{0,1}}, 0.55f},
    {{{0,0,1},{1,0,1},{1,1,1},{0,1,1}}, {{0,1},{1,1},{1,0},{0,0}}, 0.90f},
    {{{0,0,0},{0,1,0},{1,1,0},{1,0,0}}, {{0,1},{0,0},{1,0},{1,1}}, 0.90f},
};

// 部件：位置(px) + 尺寸(px) + 皮肤布局左上角(px) + 旋转轴心(px)
// 12 部件：腿/臂拆成上下两段，支持屈膝与屈肘
struct PartDef { float x, y, z, w, h, d, su, sv, px, py, pz; };
const PartDef PARTS[12] = {
    {-4,  6, -2, 4, 6, 4,  0, 16, -2, 12, 0},   // 0 右大腿（髋 y=12）
    {-4,  0, -2, 4, 6, 4,  0, 22, -2,  6, 0},   // 1 右小腿（膝 y=6）
    { 0,  6, -2, 4, 6, 4, 16, 48,  2, 12, 0},   // 2 左大腿
    { 0,  0, -2, 4, 6, 4, 16, 54,  2,  6, 0},   // 3 左小腿
    {-4, 12, -2, 8,12, 4, 16, 16,  0, 12, 0},   // 4 身体
    {-8, 18, -2, 4, 6, 4, 40, 16, -6, 24, 0},   // 5 右上臂（肩 y=24）
    {-8, 12, -2, 4, 6, 4, 40, 22, -6, 18, 0},   // 6 右前臂（肘 y=18）
    { 4, 18, -2, 4, 6, 4, 32, 48,  6, 24, 0},   // 7 左上臂
    { 4, 12, -2, 4, 6, 4, 32, 54,  6, 18, 0},   // 8 左前臂
    {-4, 24, -4, 8, 8, 8,  0,  0,  0, 24, 0},   // 9 头（颈 y=24）
    {-8, 22,-2.2f, 1, 2, 4.4f, 40, 16, -6, 24, 0}, // 10 右肩
    { 7, 22,-2.2f, 1, 2, 4.4f, 32, 48,  6, 24, 0}, // 11 左肩
};

UvRect faceRect(const PartDef& p, int face) {
    float w = p.w, h = p.h, d = p.d, u = p.su, v = p.sv;
    switch (face) {
        case 2: return {u + d, v, w, d};
        case 3: return {u + d + w, v, w, d};
        case 0: return {u, v + d, d, h};
        case 1: return {u + d + w, v + d, d, h};
        case 4: return {u + d, v + d, w, h};
        default: return {u + 2 * d + w, v + d, w, h};
    }
}

void addQuad(MeshData& md, int f, float x0, float y0, float z0,
             float sx, float sy, float sz, float u0, float v0, float u1, float v1,
             float shadeScale = 1.0f) {
    uint32_t base = (uint32_t)md.vertices.size();
    for (int i = 0; i < 4; ++i) {
        Vertex v;
        v.x = x0 + FACES[f].corner[i][0] * sx;
        v.y = y0 + FACES[f].corner[i][1] * sy;
        v.z = z0 + FACES[f].corner[i][2] * sz;
        v.u = u0 + FACES[f].uv[i][0] * (u1 - u0);
        v.v = v0 + FACES[f].uv[i][1] * (v1 - v0);
        v.shade = FACES[f].shade * shadeScale;
        md.vertices.push_back(v);
    }
    md.indices.push_back(base + 0);
    md.indices.push_back(base + 1);
    md.indices.push_back(base + 2);
    md.indices.push_back(base + 0);
    md.indices.push_back(base + 2);
    md.indices.push_back(base + 3);
}

void addBox(MeshData& md, float x0, float y0, float z0, float sx, float sy, float sz,
            const UvRect uv[6], float shadeScale = 1.0f) {
    for (int f = 0; f < 6; ++f)
        addQuad(md, f, x0, y0, z0, sx, sy, sz,
                uv[f].x, uv[f].y, uv[f].x + uv[f].w, uv[f].y + uv[f].h, shadeScale);
}

void addSolidBox(MeshData& md, float x0, float y0, float z0, float sx, float sy, float sz,
                 const UvRect& uv, float shadeScale = 1.0f) {
    UvRect all[6] = {uv, uv, uv, uv, uv, uv};
    addBox(md, x0, y0, z0, sx, sy, sz, all, shadeScale);
}

}  // namespace

std::vector<ModelPart> buildPlayerParts() {
    std::vector<ModelPart> out;
    for (int pi = 0; pi < 12; ++pi) {
        const PartDef& p = PARTS[pi];
        ModelPart part;
        float x0 = p.x / 16.0f, y0 = p.y / 16.0f, z0 = p.z / 16.0f;
        float sx = p.w / 16.0f, sy = p.h / 16.0f, sz = p.d / 16.0f;
        UvRect uv[6];
        for (int f = 0; f < 6; ++f) {
            UvRect r = faceRect(p, f);
            uv[f] = {r.x / 64.0f, r.y / 64.0f, r.w / 64.0f, r.h / 64.0f};
            addQuad(part.mesh, f, x0, y0, z0, sx, sy, sz,
                    uv[f].x, uv[f].y, uv[f].x + uv[f].w, uv[f].y + uv[f].h);
        }
        // 立体装饰层：让轮廓更饱满（仍使用同一张皮肤 UV，兼容所有自定义皮肤）
        if (pi == 1 || pi == 3) {
            // 薄鞋底外沿（小腿底部）
            UvRect shoeUv = { (p.su + p.d) / 64.0f, (p.sv + p.d + p.h - 3) / 64.0f,
                              p.w / 64.0f, 3.0f / 64.0f };
            addSolidBox(part.mesh, x0 - 0.008f, y0, z0 - 0.008f,
                        sx + 0.016f, 0.05f, sz + 0.016f, shoeUv, 0.98f);
        } else if (pi == 4) {
            // 细腰带外沿
            UvRect beltUv = { (p.su + p.d) / 64.0f, (p.sv + p.d + p.h - 1) / 64.0f,
                              p.w / 64.0f, 1.0f / 64.0f };
            addSolidBox(part.mesh, x0 - 0.007f, y0 + sy - 0.085f, z0 - 0.007f,
                        sx + 0.014f, 0.055f, sz + 0.014f, beltUv, 0.96f);
        } else if (pi == 6 || pi == 8) {
            // 细袖口外沿（前臂底部）
            UvRect cuffUv = { (p.su + p.d) / 64.0f, (p.sv + p.d + p.h - 1) / 64.0f,
                              p.w / 64.0f, 1.0f / 64.0f };
            addSolidBox(part.mesh, x0 - 0.007f, y0 + sy - 0.08f, z0 - 0.007f,
                        sx + 0.014f, 0.05f, sz + 0.014f, cuffUv, 0.97f);
        } else if (pi == 9) {
            // 极薄头发顶冠，增加头部轮廓但不遮挡额头
            UvRect hairUv = { (p.su + p.d) / 64.0f, p.sv / 64.0f,
                              p.w / 64.0f, p.d / 64.0f };
            addSolidBox(part.mesh, x0 - 0.010f, y0 + sy - 0.028f, z0 - 0.010f,
                        sx + 0.020f, 0.038f, sz + 0.020f, hairUv, 1.0f);
        }
        part.pivot = Vec3(p.px / 16.0f, p.py / 16.0f, p.pz / 16.0f);
        out.push_back(part);
    }
    return out;
}

MeshData buildPlayerModel() {
    MeshData all;
    for (const ModelPart& p : buildPlayerParts()) {
        uint32_t base = (uint32_t)all.vertices.size();
        all.vertices.insert(all.vertices.end(), p.mesh.vertices.begin(), p.mesh.vertices.end());
        for (uint32_t idx : p.mesh.indices) all.indices.push_back(base + idx);
    }
    return all;
}
