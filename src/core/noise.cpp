#include "core/noise.h"
#include <cmath>
#include <algorithm>

static const float F2 = 0.3660254037844386f;   // 0.5*(sqrt(3)-1)
static const float G2 = 0.21132486540518713f;  // (3-sqrt(3))/6

static inline float grad2(int hash, float x, float y) {
    switch (hash & 7) {
        case 0: return x + y;
        case 1: return x - y;
        case 2: return -x + y;
        case 3: return -x - y;
        case 4: return x;
        case 5: return -x;
        case 6: return y;
        default: return -y;
    }
}

Noise2D::Noise2D(unsigned seed) {
    unsigned p[256];
    for (int i = 0; i < 256; ++i) p[i] = (unsigned)i;
    unsigned s = seed ? seed : 1u;
    for (int i = 255; i > 0; --i) {
        s = s * 1664525u + 1013904223u;
        int j = (int)((s >> 8) % (unsigned)(i + 1));
        std::swap(p[i], p[j]);
    }
    for (int i = 0; i < 512; ++i) perm[i] = (unsigned char)p[i & 255];
}

float Noise2D::noise(float x, float y) const {
    float s = (x + y) * F2;
    int i = (int)std::floor(x + s), j = (int)std::floor(y + s);
    float t = (i + j) * G2;
    float X0 = (float)i - t, Y0 = (float)j - t;
    float x0 = x - X0, y0 = y - Y0;
    int i1, j1;
    if (x0 > y0) { i1 = 1; j1 = 0; } else { i1 = 0; j1 = 1; }
    float x1 = x0 - i1 + G2, y1 = y0 - j1 + G2;
    float x2 = x0 - 1.0f + 2.0f * G2, y2 = y0 - 1.0f + 2.0f * G2;
    int ii = i & 255, jj = j & 255;
    float n0 = 0, n1 = 0, n2 = 0;
    float t0 = 0.5f - x0 * x0 - y0 * y0;
    if (t0 > 0) { t0 *= t0; n0 = t0 * t0 * grad2(perm[ii + perm[jj]], x0, y0); }
    float t1 = 0.5f - x1 * x1 - y1 * y1;
    if (t1 > 0) { t1 *= t1; n1 = t1 * t1 * grad2(perm[ii + i1 + perm[jj + j1]], x1, y1); }
    float t2 = 0.5f - x2 * x2 - y2 * y2;
    if (t2 > 0) { t2 *= t2; n2 = t2 * t2 * grad2(perm[ii + 1 + perm[jj + 1]], x2, y2); }
    return 70.0f * (n0 + n1 + n2);
}

float Noise2D::fbm(float x, float y, int octaves, float freq, float lacunarity, float gain) const {
    float sum = 0, amp = 1, norm = 0;
    for (int i = 0; i < octaves; ++i) {
        sum += noise(x * freq, y * freq) * amp;
        norm += amp;
        amp *= gain;
        freq *= lacunarity;
    }
    return norm > 0 ? sum / norm : 0.0f;
}
