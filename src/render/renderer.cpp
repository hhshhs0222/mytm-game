#include "render/renderer.h"
#include "render/gl_common.h"
#include "render/cn_font.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>

#if defined(MYTM_GLES)
#define GLSL_HDR "#version 300 es\nprecision mediump float;\n"
#else
#define GLSL_HDR "#version 330 core\n"
#endif

static const char* VS3D = GLSL_HDR
    "layout(location=0) in vec3 aPos;\n"
    "layout(location=1) in vec2 aUV;\n"
    "layout(location=2) in float aShade;\n"
    "uniform mat4 uViewProj; uniform mat4 uModel;\n"
    "out vec2 vUV; out float vShade; out float vFog;\n"
    "void main(){ vUV=aUV; vShade=aShade; vec4 p=uViewProj*uModel*vec4(aPos,1.0); "
    "gl_Position=p; vFog=p.w; }\n";

static const char* FS3D = GLSL_HDR
    "in vec2 vUV; in float vShade; in float vFog; out vec4 oColor;\n"
    "uniform sampler2D uTex; uniform float uLum; uniform vec3 uSky;\n"
    "uniform float uFogNear; uniform float uFogFar; uniform float uGrade;\n"
    "void main(){ vec4 c=texture(uTex,vUV); if(c.a<0.5) discard;\n"
    "  vec3 col=c.rgb*vShade*uLum;\n"
    "  float f=clamp((vFog-uFogNear)/max(1.0,(uFogFar-uFogNear)),0.0,0.78);\n"
    "  col=mix(col,uSky*uLum,f);\n"
    "  if(uGrade>0.001){\n"
    "    vec3 g=col*(0.94+0.18*col);\n"
    "    float l=dot(g,vec3(0.299,0.587,0.114));\n"
    "    g=mix(vec3(l),g,1.0+0.14*uGrade);\n"
    "    g+=vec3(0.020,0.012,-0.004)*uGrade*uLum;\n"
    "    col=mix(col,clamp(g,0.0,1.0),uGrade);\n"
    "  }\n"
    "  oColor=vec4(clamp(col,0.0,1.0),1.0); }\n";

static const char* VS2D = GLSL_HDR
    "layout(location=0) in vec2 aPos; layout(location=1) in vec4 aColor;\n"
    "layout(location=2) in vec2 aUV; out vec4 vColor; out vec2 vUV;\n"
    "void main(){ vColor=aColor; vUV=aUV; gl_Position=vec4(aPos,0.0,1.0); }\n";

static const char* FS2D = GLSL_HDR
    "in vec4 vColor; in vec2 vUV; out vec4 oColor;\n"
    "uniform sampler2D uTex; uniform float uUseTex;\n"
    "void main(){ vec4 c=vColor; if(uUseTex>0.5) c*=texture(uTex,vUV); oColor=c; }\n";

// 5x7 点阵字库：A-Z 0-9 : . - ! 空格
static const char* GLYPHS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:.-! ";
static const char* GLYPH_DATA =
    "01110100011000111111100011000110001"
    "11110100011000111110100011000111110"
    "01111100001000010000100001000001111"
    "11110100011000110001100011000111110"
    "11111100001000011110100001000011111"
    "11111100001000011110100001000010000"
    "01111100001000010111100011000101111"
    "10001100011000111111100011000110001"
    "11111001000010000100001000010011111"
    "00111000100001000010000101001001100"
    "10001100101010011000101001001010001"
    "10000100001000010000100001000011111"
    "10001110111010110101100011000110001"
    "10001110011010110011100011000110001"
    "01110100011000110001100011000101110"
    "11110100011000111110100001000010000"
    "01110100011000110001101011001001101"
    "11110100011000111110101001001010001"
    "01111100001000001110000010000111110"
    "11111001000010000100001000010000100"
    "10001100011000110001100011000101110"
    "10001100011000110001100010101000100"
    "10001100011000110101101011101110001"
    "10001100010101000100010101000110001"
    "10001100010101000100001000010000100"
    "11111000010001000100010001000011111"
    "01110100011001110101110011000101110"
    "00100011000010000100001000010001110"
    "01110100010000100010001000100011111"
    "11111000100010000010000011000101110"
    "00010001100101010010111110001000010"
    "11111100001111000001000011000101110"
    "00110010001000011110100011000101110"
    "11111000010001000100010000100001000"
    "01110100011000101110100011000101110"
    "01110100011000101111000010001001100"
    "00000001000010000000001000010000000"
    "00000000000000000000000000000000100"
    "00000000000000011111000000000000000"
    "00100001000010000100001000000000100"
    "00000000000000000000000000000000000";

static unsigned makeProgram(const char* vs, const char* fs) {
    auto comp = [](GLenum type, const char* src) {
        unsigned s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        int ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[2048];
            glGetShaderInfoLog(s, 2048, nullptr, log);
            std::printf("[shader] compile error: %s\n", log);
        }
        return s;
    };
    unsigned v = comp(GL_VERTEX_SHADER, vs);
    unsigned f = comp(GL_FRAGMENT_SHADER, fs);
    unsigned p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    int ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(p, 2048, nullptr, log);
        std::printf("[program] link error: %s\n", log);
    }
    glDeleteShader(v);
    glDeleteShader(f);
    return p;
}

bool Renderer::init() {
    if (std::strlen(GLYPH_DATA) != 41 * 35) {
        std::printf("[font] glyph table length mismatch: %zu\n", std::strlen(GLYPH_DATA));
        return false;
    }
    program3d = makeProgram(VS3D, FS3D);
    uViewProj = glGetUniformLocation(program3d, "uViewProj");
    uModel = glGetUniformLocation(program3d, "uModel");
    uTex = glGetUniformLocation(program3d, "uTex");
    uLum = glGetUniformLocation(program3d, "uLum");
    uSky = glGetUniformLocation(program3d, "uSky");
    uFogNear = glGetUniformLocation(program3d, "uFogNear");
    uFogFar = glGetUniformLocation(program3d, "uFogFar");
    uGrade = glGetUniformLocation(program3d, "uGrade");

    program2d = makeProgram(VS2D, FS2D);
    uUITex = glGetUniformLocation(program2d, "uTex");
    uUseTex = glGetUniformLocation(program2d, "uUseTex");
    glGenVertexArrays(1, &uiVao);
    glGenBuffers(1, &uiVbo);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(uiVao);
    glBindBuffer(GL_ARRAY_BUFFER, uiVbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(6 * sizeof(float)));
    glBindVertexArray(0);
    return program3d != 0 && program2d != 0;
}

void Renderer::setViewport(int w, int h) {
    width = w;
    height = h;
    glViewport(0, 0, w, h);
}

void Renderer::setLight(float l) { lum = l; }

void Renderer::setSky(float r, float g, float b) { skyR = r; skyG = g; skyB = b; }
void Renderer::setFog(float nearD, float farD) {
    fogNear = nearD < 2.0f ? 2.0f : nearD;
    fogFar = farD > fogNear + 4.0f ? farD : fogNear + 4.0f;
}
void Renderer::setGrade(float g) { grade = g < 0.0f ? 0.0f : (g > 1.0f ? 1.0f : g); }

void Renderer::clear(float r, float g, float b) {
    glClearColor(r, g, b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

unsigned Renderer::createTexture(const uint8_t* rgba, int w, int h) {
    unsigned t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

GpuMesh Renderer::createMesh(const MeshData& md) {
    GpuMesh m;
    m.indexCount = (int)md.indices.size();
    if (m.indexCount == 0) return m;
    glGenVertexArrays(1, &m.vao);
    glGenBuffers(1, &m.vbo);
    glGenBuffers(1, &m.ebo);
    glBindVertexArray(m.vao);
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glBufferData(GL_ARRAY_BUFFER, (long)(md.vertices.size() * sizeof(Vertex)), md.vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (long)(md.indices.size() * sizeof(uint32_t)), md.indices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)(5 * sizeof(float)));
    glBindVertexArray(0);
    return m;
}

void Renderer::destroyMesh(GpuMesh& m) {
    if (m.vao) glDeleteVertexArrays(1, &m.vao);
    if (m.vbo) glDeleteBuffers(1, &m.vbo);
    if (m.ebo) glDeleteBuffers(1, &m.ebo);
    m = GpuMesh();
}

void Renderer::drawMesh(const GpuMesh& m, unsigned tex, const Mat4& model, const Mat4& viewProj) {
    if (!m.indexCount) return;
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glUseProgram(program3d);
    glUniformMatrix4fv(uViewProj, 1, GL_FALSE, viewProj.m);
    glUniformMatrix4fv(uModel, 1, GL_FALSE, model.m);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glUniform1i(uTex, 0);
    glUniform1f(uLum, lum);
    glUniform3f(uSky, skyR, skyG, skyB);
    glUniform1f(uFogNear, fogNear);
    glUniform1f(uFogFar, fogFar);
    glUniform1f(uGrade, grade);
    glBindVertexArray(m.vao);
    glDrawElements(GL_TRIANGLES, m.indexCount, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}

void Renderer::uiBegin() { uiVerts.clear(); }

void Renderer::uiRect(float x, float y, float w, float h, float r, float g, float b, float a) {
    if (width <= 0 || height <= 0) return;
    float x0 = x / width * 2.0f - 1.0f;
    float x1 = (x + w) / width * 2.0f - 1.0f;
    float y0 = 1.0f - y / height * 2.0f;
    float y1 = 1.0f - (y + h) / height * 2.0f;
    const float q[6][8] = {
        {x0, y0, r, g, b, a, 0, 0}, {x1, y0, r, g, b, a, 0, 0}, {x1, y1, r, g, b, a, 0, 0},
        {x0, y0, r, g, b, a, 0, 0}, {x1, y1, r, g, b, a, 0, 0}, {x0, y1, r, g, b, a, 0, 0},
    };
    for (int i = 0; i < 6; ++i)
        for (int k = 0; k < 8; ++k) uiVerts.push_back(q[i][k]);
}

static unsigned utf8Next(const char*& p) {
    unsigned char c = (unsigned char)*p++;
    if (c < 0x80) return c;
    int extra = 0;
    unsigned cp = 0;
    if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
    else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
    else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
    else return '?';
    for (int i = 0; i < extra; ++i) {
        unsigned char n = (unsigned char)*p;
        if (!n) break;
        ++p;
        cp = (cp << 6) | (n & 0x3F);
    }
    return cp;
}

static const CnGlyph* findCn(unsigned cp) {
    static std::map<unsigned, const CnGlyph*> cache;
    auto it = cache.find(cp);
    if (it != cache.end()) return it->second;
    const CnGlyph* res = nullptr;
    for (int i = 0; i < CN_GLYPH_COUNT; ++i)
        if (CN_GLYPHS[i].cp == cp) { res = &CN_GLYPHS[i]; break; }
    cache[cp] = res;
    return res;
}

void Renderer::uiText(float x, float y, float s, const char* text, float r, float g, float b) {
    const char* p = text;
    const float cs = std::max(1.0f, s * 7.0f / 16.0f);   // 中文字像素下限 1px，保证小字号清晰
    while (*p) {
        if ((unsigned char)*p < 0x80) {
            char c = *p;
            if (c >= 'a' && c <= 'z') c = (char)(c - 32);
            const char* pos = std::strchr(GLYPHS, c);
            if (pos) {
                ++p;
                const char* glyph = GLYPH_DATA + (pos - GLYPHS) * 35;
                for (int row = 0; row < 7; ++row)
                    for (int col = 0; col < 5; ++col)
                        if (glyph[row * 5 + col] == '1')
                            uiRect(x + col * s, y + row * s, s, s, r, g, b);
                x += 6.0f * s;
                continue;
            }
        }
        unsigned cp = utf8Next(p);
        const CnGlyph* gl = findCn(cp);
        if (gl) {
            for (int row = 0; row < 16; ++row)
                for (int col = 0; col < 16; ++col)
                    if (gl->bits[row * 2 + col / 8] & (0x80 >> (col % 8)))
                        uiRect(x + col * cs, y + row * cs, cs, cs, r, g, b);
        }
        x += 17.0f * cs;
    }
}

void Renderer::flushUi() {
    if (uiVerts.empty()) return;
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glUseProgram(program2d);
    glUniform1i(uUITex, 0);
    glUniform1f(uUseTex, 0.0f);
    glBindVertexArray(uiVao);
    glBindBuffer(GL_ARRAY_BUFFER, uiVbo);
    glBufferData(GL_ARRAY_BUFFER, (long)(uiVerts.size() * sizeof(float)), uiVerts.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (int)(uiVerts.size() / 8));
    glBindVertexArray(0);
    glEnable(GL_DEPTH_TEST);
    uiVerts.clear();
}

void Renderer::uiImage(float x, float y, float w, float h, unsigned tex,
                       float alpha, float tr, float tg, float tb) {
    if (width <= 0 || height <= 0 || tex == 0) return;
    flushUi();
    float x0 = x / width * 2.0f - 1.0f;
    float x1 = (x + w) / width * 2.0f - 1.0f;
    float y0 = 1.0f - y / height * 2.0f;
    float y1 = 1.0f - (y + h) / height * 2.0f;
    // 数据第 0 行即图片顶部：屏幕上方对应 v=0
    const float q[6][8] = {
        {x0, y0, tr, tg, tb, alpha, 0, 0}, {x1, y0, tr, tg, tb, alpha, 1, 0}, {x1, y1, tr, tg, tb, alpha, 1, 1},
        {x0, y0, tr, tg, tb, alpha, 0, 0}, {x1, y1, tr, tg, tb, alpha, 1, 1}, {x0, y1, tr, tg, tb, alpha, 0, 1},
    };
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glUseProgram(program2d);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glUniform1i(uUITex, 0);
    glUniform1f(uUseTex, 1.0f);
    glBindVertexArray(uiVao);
    glBindBuffer(GL_ARRAY_BUFFER, uiVbo);
    glBufferData(GL_ARRAY_BUFFER, (long)sizeof(q), q, GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
    glUniform1f(uUseTex, 0.0f);
    glEnable(GL_DEPTH_TEST);
}

void Renderer::uiEnd() {
    flushUi();
}
