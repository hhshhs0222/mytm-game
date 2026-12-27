// 物品图标绘制（像素风，桌面与移动端共用）：方块 / 木棍 / 镐 / 斧 / 剑
#pragma once
#include <algorithm>
#include "core/items.h"
#include "render/renderer.h"

namespace mytm {

// 在 (x,y) 处绘制边长 s 的物品图标；dim 为亮度衰减（无库存时变暗），a 为透明度
inline void drawItemIcon(Renderer& r, float x, float y, float s, int itemId,
                         float dim = 1.0f, float a = 1.0f) {
    if (itemId < 0 || itemId >= ITEM_COUNT) return;
    float u = s / 16.0f;
    auto P = [&](float gx, float gy, float gw, float gh, float cr, float cg, float cb) {
        r.uiRect(x + gx * u, y + gy * u, gw * u, gh * u,
                 std::min(1.0f, cr * dim), std::min(1.0f, cg * dim), std::min(1.0f, cb * dim), a);
    };
    if (itemId < BLOCK_COUNT) {
        float cr, cg, cb;
        itemColor(itemId, cr, cg, cb);
        P(1, 1, 14, 14, cr, cg, cb);
        P(1, 1, 14, 2, cr * 1.15f + 0.06f, cg * 1.15f + 0.06f, cb * 1.15f + 0.06f);  // 顶部高光
        P(1, 13, 14, 2, cr * 0.72f, cg * 0.72f, cb * 0.72f);                          // 底部暗边
        P(1, 1, 1, 14, cr * 0.80f, cg * 0.80f, cb * 0.80f);
        P(14, 1, 1, 14, cr * 0.80f, cg * 0.80f, cb * 0.80f);
        switch (itemId) {
            case GRASS:
                P(1, 1, 14, 5, 0.30f, 0.62f, 0.22f);
                P(3, 4, 2, 2, 0.38f, 0.72f, 0.28f); P(8, 3, 2, 2, 0.36f, 0.68f, 0.26f);
                break;
            case WOOD:
                P(4, 3, 1, 10, cr * 0.70f, cg * 0.70f, cb * 0.70f);
                P(9, 3, 1, 10, cr * 0.70f, cg * 0.70f, cb * 0.70f);
                P(11, 5, 2, 4, cr * 0.74f, cg * 0.74f, cb * 0.74f);
                break;
            case PLANKS:
                P(2, 5, 12, 1, 0.36f, 0.26f, 0.14f);
                P(2, 10, 12, 1, 0.36f, 0.26f, 0.14f);
                P(7, 2, 1, 3, 0.36f, 0.26f, 0.14f);
                P(11, 11, 1, 3, 0.36f, 0.26f, 0.14f);
                break;
            case CRAFTING_TABLE:
                P(2, 2, 12, 12, 0.56f, 0.38f, 0.20f);
                P(2, 7, 12, 1, 0.25f, 0.16f, 0.08f);
                P(2, 11, 12, 1, 0.25f, 0.16f, 0.08f);
                P(6, 2, 1, 12, 0.25f, 0.16f, 0.08f);
                P(10, 2, 1, 12, 0.25f, 0.16f, 0.08f);
                P(2, 2, 12, 1, 0.78f, 0.60f, 0.36f);
                break;
            case COBBLE:
                P(3, 3, 4, 4, cr * 1.25f, cg * 1.25f, cb * 1.25f);
                P(9, 4, 4, 3, cr * 0.68f, cg * 0.68f, cb * 0.68f);
                P(4, 9, 5, 4, cr * 0.68f, cg * 0.68f, cb * 0.68f);
                P(10, 9, 3, 3, cr * 1.25f, cg * 1.25f, cb * 1.25f);
                break;
            case BRICK:
                P(1, 5, 14, 1, 0.76f, 0.74f, 0.70f);
                P(1, 10, 14, 1, 0.76f, 0.74f, 0.70f);
                P(5, 1, 1, 4, 0.76f, 0.74f, 0.70f);
                P(11, 6, 1, 4, 0.76f, 0.74f, 0.70f);
                P(7, 11, 1, 4, 0.76f, 0.74f, 0.70f);
                break;
            case LEAVES:
                P(3, 3, 3, 3, 0.22f, 0.52f, 0.18f);
                P(9, 4, 3, 3, 0.28f, 0.60f, 0.22f);
                P(5, 9, 3, 3, 0.28f, 0.60f, 0.22f);
                P(10, 10, 3, 2, 0.20f, 0.46f, 0.16f);
                break;
            case GOLD_ORE:
                P(4, 4, 3, 3, 0.98f, 0.82f, 0.30f); P(9, 8, 3, 3, 0.98f, 0.82f, 0.30f);
                P(6, 10, 2, 2, 1.0f, 0.92f, 0.55f);
                break;
            case DIAMOND_ORE:
                P(4, 4, 3, 3, 0.36f, 0.90f, 0.94f); P(9, 8, 3, 3, 0.36f, 0.90f, 0.94f);
                P(6, 10, 2, 2, 0.78f, 0.98f, 1.0f);
                break;
            case STONE:
                P(4, 5, 6, 1, cr * 0.72f, cg * 0.72f, cb * 0.72f);
                P(8, 9, 5, 1, cr * 0.72f, cg * 0.72f, cb * 0.72f);
                break;
            default: break;
        }
        return;
    }
    const ItemDef& d = itemDef(itemId);
    float cr = d.r, cg = d.g, cb = d.b;
    const float woodHandR = 0.55f, woodHandG = 0.38f, woodHandB = 0.20f;
    if (itemId == ITEM_STICK) {
        for (int i = 0; i < 5; ++i) P(3 + i * 2, 11 - i * 2, 2, 2, cr, cg, cb);
        return;
    }
    // 通用木柄：从左下到右上的斜柄
    for (int i = 0; i < 4; ++i) P(3 + i * 2, 12 - i * 2, 2, 2, woodHandR, woodHandG, woodHandB);
    if (d.kind == Tool_Sword) {
        for (int i = 0; i < 5; ++i) P(6 + i * 2, 9 - i * 2, 2, 2, cr + 0.12f, cg + 0.12f, cb + 0.12f);
        P(5, 9, 4, 2, 0.42f, 0.30f, 0.16f);        // 护手
        P(2, 12, 2, 2, woodHandR, woodHandG, woodHandB);
    } else if (d.kind == Tool_Pick) {
        P(9, 2, 5, 2, cr + 0.10f, cg + 0.10f, cb + 0.10f);   // 镐头横梁
        P(7, 4, 2, 2, cr, cg, cb);
        P(12, 4, 2, 2, cr, cg, cb);
        P(10, 1, 2, 1, cr + 0.25f, cg + 0.25f, cb + 0.25f);
    } else if (d.kind == Tool_Axe) {
        P(8, 2, 5, 5, cr + 0.08f, cg + 0.08f, cb + 0.08f);   // 斧头
        P(8, 2, 2, 5, cr + 0.26f, cg + 0.26f, cb + 0.26f);
        P(7, 6, 2, 2, woodHandR, woodHandG, woodHandB);
    }
}

}  // namespace mytm
