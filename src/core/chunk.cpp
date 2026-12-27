#include "core/chunk.h"

uint8_t Chunk::get(int x, int y, int z) const {
    if (x < 0 || x >= CHUNK_SX || y < 0 || y >= CHUNK_SY || z < 0 || z >= CHUNK_SZ) return 0;
    return m_blocks[(y * CHUNK_SZ + z) * CHUNK_SX + x];
}

void Chunk::set(int x, int y, int z, uint8_t v) {
    if (x < 0 || x >= CHUNK_SX || y < 0 || y >= CHUNK_SY || z < 0 || z >= CHUNK_SZ) return;
    m_blocks[(y * CHUNK_SZ + z) * CHUNK_SX + x] = v;
}
