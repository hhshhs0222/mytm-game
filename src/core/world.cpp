#include "core/world.h"
#include "core/noise.h"
#include "core/block.h"

World::World(unsigned seed, bool generate) : m_seed(seed) {
    m_chunks.resize(CX * CZ);
    if (generate) generateTerrain();
}

void World::clear() {
    for (auto& c : m_chunks) c = Chunk();
}

uint8_t World::getBlock(int x, int y, int z) const {
    if (x < 0 || x >= sx() || y < 0 || y >= sy() || z < 0 || z >= sz()) return AIR;
    const Chunk& c = m_chunks[(z / CHUNK_SZ) * CX + (x / CHUNK_SX)];
    return c.get(x % CHUNK_SX, y, z % CHUNK_SZ);
}

void World::setBlock(int x, int y, int z, uint8_t v) {
    if (x < 0 || x >= sx() || y < 0 || y >= sy() || z < 0 || z >= sz()) return;
    Chunk& c = m_chunks[(z / CHUNK_SZ) * CX + (x / CHUNK_SX)];
    c.set(x % CHUNK_SX, y, z % CHUNK_SZ, v);
}

int World::columnSurface(int x, int z) const {
    for (int y = sy() - 1; y >= 0; --y)
        if (isSolid(getBlock(x, y, z))) return y;
    return -1;
}

Vec3 World::findSpawn() const {
    int x = sx() / 2, z = sz() / 2;
    int h = columnSurface(x, z);
    if (h < 0) h = 8;
    return Vec3((float)x + 0.5f, (float)h + 1.0f, (float)z + 0.5f);
}

void World::generateTerrain() {
    clear();
    Noise2D n(m_seed);
    for (int x = 0; x < sx(); ++x) {
        for (int z = 0; z < sz(); ++z) {
            float f = n.fbm(x * 0.035f, z * 0.035f, 4, 1.0f);
            int h = (int)(22.0f + f * 9.0f);
            if (h < 5) h = 5;
            if (h > sy() - 8) h = sy() - 8;
            for (int y = 0; y <= h; ++y) {
                uint8_t b;
                if (y == h) {
                    if (h <= 16) b = SAND;
                    else if (h >= 29) b = SNOW;
                    else b = GRASS;
                } else if (y == h - 1 && h >= 29) {
                    b = STONE;
                } else if (y >= h - 3) {
                    b = DIRT;
                } else {
                    b = STONE;
                    unsigned bh = ((unsigned)x * 73856093u) ^ ((unsigned)y * 19349663u)
                                ^ ((unsigned)z * 83492791u) ^ m_seed;
                    bh = bh * 2654435761u; bh ^= bh >> 13;
                    if (y <= 4 && bh % 173u == 0) b = DIAMOND_ORE;
                    else if (y <= 12 && bh % 89u == 0) b = GOLD_ORE;
                    else if (y <= 18 && bh % 61u == 0) b = COBBLE;
                }
                setBlock(x, y, z, b);
            }
            // 稀疏种树
            unsigned hsh = (unsigned)(x * 73856093) ^ (unsigned)(z * 19349663) ^ m_seed;
            hsh = hsh * 2654435761u;
            hsh ^= hsh >> 15;
            if (h > 18 && (hsh % 89) == 0 && x > 2 && z > 2 && x < sx() - 3 && z < sz() - 3) {
                int top = h + 1;
                for (int t = 0; t < 4; ++t) setBlock(x, top + t, z, WOOD);
                for (int dy = 3; dy <= 5; ++dy) {
                    int r = (dy == 5) ? 1 : 2;
                    for (int dx = -r; dx <= r; ++dx)
                        for (int dz = -r; dz <= r; ++dz) {
                            if (dx == 0 && dz == 0 && dy < 5) continue;
                            if (getBlock(x + dx, top + dy, z + dz) == AIR)
                                setBlock(x + dx, top + dy, z + dz, LEAVES);
                        }
                }
            }
        }
    }
}
