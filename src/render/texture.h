// 程序生成的方块纹理图集（8x8 瓦片，每片 32x32 → 256x256）与多物种生物贴图（128x128）
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

std::vector<uint8_t> makeBlockAtlas();
std::vector<uint8_t> makeMobTexture(
    const std::map<std::string, std::array<uint8_t, 3>>& tints = {});
