// 区块：16 x 64 x 16
#pragma once
#include <cstdint>

constexpr int CHUNK_SX = 16, CHUNK_SY = 64, CHUNK_SZ = 16;

class Chunk {
public:
    static constexpr int SIZE = CHUNK_SX * CHUNK_SY * CHUNK_SZ;
    uint8_t get(int x, int y, int z) const;
    void set(int x, int y, int z, uint8_t v);
private:
    uint8_t m_blocks[SIZE] = {};
};
