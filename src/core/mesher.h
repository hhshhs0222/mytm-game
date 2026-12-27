// 区块网格生成（面剔除 + 可选光追着色：顶点 AO + 太阳阴影）
#pragma once
#include <cstdint>
#include <vector>
#include "core/math.h"

class World;

struct Vertex {
    float x, y, z;
    float u, v;
    float shade;
};

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
};

class Mesher {
public:
    // mode: 0 基础面明暗 / 1 加顶点 AO / 2 加太阳阴影（光追）
    static MeshData buildChunk(const World& w, int cx, int cz, int shadeMode = 0);
};
