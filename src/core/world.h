// 世界：4x4 个区块（64 x 64 x 64）
#pragma once
#include <vector>
#include "core/chunk.h"
#include "core/math.h"

class World {
public:
    static constexpr int CX = 4, CZ = 4;
    World(unsigned seed = 1, bool generate = true);
    void clear();
    void generateTerrain();
    uint8_t getBlock(int x, int y, int z) const;
    void setBlock(int x, int y, int z, uint8_t v);
    int sx() const { return CX * CHUNK_SX; }
    int sy() const { return CHUNK_SY; }
    int sz() const { return CZ * CHUNK_SZ; }
    int columnSurface(int x, int z) const;
    Vec3 findSpawn() const;
    Chunk& chunk(int cx, int cz) { return m_chunks[cz * CX + cx]; }
    const Chunk& chunk(int cx, int cz) const { return m_chunks[cz * CX + cx]; }
private:
    std::vector<Chunk> m_chunks;
    unsigned m_seed = 1;
};
