// 渲染器：3D 网格 + 2D UI（同一套代码跑桌面 GL3.3 / 手机 GLES3）
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "core/math.h"
#include "core/mesher.h"

struct GpuMesh {
    unsigned vao = 0, vbo = 0, ebo = 0;
    int indexCount = 0;
};

class Renderer {
public:
    bool init();
    void setViewport(int w, int h);
    void clear(float r, float g, float b);
    void setLight(float lum);   // 全局亮度（昼夜）
    void setSky(float r, float g, float b);   // 雾效融合色（与天空一致）
    void setFog(float nearD, float farD);     // 3D 雾效起止距离（画质档位控制）
    void setGrade(float g);                   // 0..1 后期调色强度（对比/饱和/暖高光）

    unsigned createTexture(const uint8_t* rgba, int w, int h);
    GpuMesh createMesh(const MeshData& md);
    void destroyMesh(GpuMesh& m);
    void drawMesh(const GpuMesh& m, unsigned tex, const Mat4& model, const Mat4& viewProj);

    // 2D UI：像素坐标，左上角原点
    void uiBegin();
    void uiRect(float x, float y, float w, float h, float r, float g, float b, float a = 1.0f);
    void uiText(float x, float y, float scale, const char* text, float r, float g, float b);
    // 2D 贴图（真实游戏截图缩略图等）；tex 为 createTexture 返回的 RGBA 纹理
    void uiImage(float x, float y, float w, float h, unsigned tex,
                 float alpha = 1.0f, float tr = 1.0f, float tg = 1.0f, float tb = 1.0f);
    void uiEnd();

    int width = 0, height = 0;
private:
    unsigned program3d = 0, program2d = 0;
    unsigned uiVao = 0, uiVbo = 0;
    int uViewProj = -1, uModel = -1, uTex = -1, uLum = -1, uSky = -1;
    int uFogNear = -1, uFogFar = -1, uGrade = -1;
    int uUITex = -1, uUseTex = -1;
    float lum = 1.0f;
    float skyR = 0.53f, skyG = 0.72f, skyB = 0.95f;
    float fogNear = 20.0f, fogFar = 70.0f, grade = 0.0f;
    std::vector<float> uiVerts;
    void flushUi();
};
