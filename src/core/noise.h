// 2D Simplex 噪声
#pragma once
class Noise2D {
public:
    explicit Noise2D(unsigned seed = 1337);
    float noise(float x, float y) const;                 // [-1, 1]
    float fbm(float x, float y, int octaves, float freq = 1.0f,
              float lacunarity = 2.0f, float gain = 0.5f) const;
private:
    unsigned char perm[512];
};
