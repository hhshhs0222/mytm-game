// 玩家皮肤（64x64 PNG）与方块模型（玩家 / 生物）
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "core/mesher.h"

class Skin {
public:
    int width = 64, height = 64;
    std::vector<uint8_t> rgba;   // RGBA8
    static Skin makeDefault();
    bool loadPNG(const std::string& path);
};

// 可动部件：pivot 为旋转轴心（模型空间，脚底为原点）
struct ModelPart {
    MeshData mesh;
    Vec3 pivot;
};

// 玩家 12 可动部件（支持屈膝/屈肘）：
// 0 右大腿 1 右小腿 2 左大腿 3 左小腿 4 身体 5 右上臂 6 右前臂
// 7 左上臂 8 左前臂 9 头 10 右肩饰 11 左肩饰
std::vector<ModelPart> buildPlayerParts();
// 合并版（兼容旧接口）
MeshData buildPlayerModel();
// 兼容旧接口：合并版多方块生物（羊）
MeshData buildMobModel();
