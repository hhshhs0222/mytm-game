// Windows 桌面 OpenGL 3.3 函数加载器（MinGW 的 GL/gl.h 只声明到 GL 1.1，这里通过 glfwGetProcAddress 动态加载）
#pragma once
#if defined(_WIN32) && !defined(MYTM_GLES)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <GL/gl.h>
#include <GLFW/glfw3.h>
#include <cstddef>

// MinGW 的 GL/gl.h 只到 GL 1.1，缺这些类型
#ifndef GL_SIZEIPTR_DEFINED
#define GL_SIZEIPTR_DEFINED
typedef std::ptrdiff_t GLsizeiptr;
#endif
#ifndef GL_CHAR_DEFINED
#define GL_CHAR_DEFINED
typedef char GLchar;
#endif

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_ARRAY_BUFFER
#define GL_ARRAY_BUFFER 0x8892
#endif
#ifndef GL_ELEMENT_ARRAY_BUFFER
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#endif
#ifndef GL_STATIC_DRAW
#define GL_STATIC_DRAW 0x88E4
#endif
#ifndef GL_DYNAMIC_DRAW
#define GL_DYNAMIC_DRAW 0x88E8
#endif
#ifndef GL_FRAGMENT_SHADER
#define GL_FRAGMENT_SHADER 0x8B30
#endif
#ifndef GL_VERTEX_SHADER
#define GL_VERTEX_SHADER 0x8B31
#endif
#ifndef GL_COMPILE_STATUS
#define GL_COMPILE_STATUS 0x8B81
#endif
#ifndef GL_LINK_STATUS
#define GL_LINK_STATUS 0x8B82
#endif
#ifndef GL_TEXTURE0
#define GL_TEXTURE0 0x84C0
#endif

inline void* mytmGLProc(const char* name) {
    return reinterpret_cast<void*>(glfwGetProcAddress(name));
}

using PFN_mytm_glActiveTexture = void (APIENTRY*)(GLenum);
using PFN_mytm_glAttachShader = void (APIENTRY*)(GLuint, GLuint);
using PFN_mytm_glBindBuffer = void (APIENTRY*)(GLenum, GLuint);
using PFN_mytm_glBindVertexArray = void (APIENTRY*)(GLuint);
using PFN_mytm_glBufferData = void (APIENTRY*)(GLenum, GLsizeiptr, const void*, GLenum);
using PFN_mytm_glCompileShader = void (APIENTRY*)(GLuint);
using PFN_mytm_glCreateProgram = GLuint (APIENTRY*)(void);
using PFN_mytm_glCreateShader = GLuint (APIENTRY*)(GLenum);
using PFN_mytm_glDeleteBuffers = void (APIENTRY*)(GLsizei, const GLuint*);
using PFN_mytm_glDeleteShader = void (APIENTRY*)(GLuint);
using PFN_mytm_glDeleteVertexArrays = void (APIENTRY*)(GLsizei, const GLuint*);
using PFN_mytm_glEnableVertexAttribArray = void (APIENTRY*)(GLuint);
using PFN_mytm_glGenBuffers = void (APIENTRY*)(GLsizei, GLuint*);
using PFN_mytm_glGenVertexArrays = void (APIENTRY*)(GLsizei, GLuint*);
using PFN_mytm_glGetProgramInfoLog = void (APIENTRY*)(GLuint, GLsizei, GLsizei*, GLchar*);
using PFN_mytm_glGetProgramiv = void (APIENTRY*)(GLuint, GLenum, GLint*);
using PFN_mytm_glGetShaderInfoLog = void (APIENTRY*)(GLuint, GLsizei, GLsizei*, GLchar*);
using PFN_mytm_glGetShaderiv = void (APIENTRY*)(GLuint, GLenum, GLint*);
using PFN_mytm_glGetUniformLocation = GLint (APIENTRY*)(GLuint, const GLchar*);
using PFN_mytm_glLinkProgram = void (APIENTRY*)(GLuint);
using PFN_mytm_glShaderSource = void (APIENTRY*)(GLuint, GLsizei, const GLchar* const*, const GLint*);
using PFN_mytm_glUniform1f = void (APIENTRY*)(GLint, GLfloat);
using PFN_mytm_glUniform1i = void (APIENTRY*)(GLint, GLint);
using PFN_mytm_glUniform3f = void (APIENTRY*)(GLint, GLfloat, GLfloat, GLfloat);
using PFN_mytm_glUniformMatrix4fv = void (APIENTRY*)(GLint, GLsizei, GLboolean, const GLfloat*);
using PFN_mytm_glUseProgram = void (APIENTRY*)(GLuint);
using PFN_mytm_glVertexAttribPointer = void (APIENTRY*)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);

inline PFN_mytm_glActiveTexture p_mytm_glActiveTexture = nullptr;
inline PFN_mytm_glAttachShader p_mytm_glAttachShader = nullptr;
inline PFN_mytm_glBindBuffer p_mytm_glBindBuffer = nullptr;
inline PFN_mytm_glBindVertexArray p_mytm_glBindVertexArray = nullptr;
inline PFN_mytm_glBufferData p_mytm_glBufferData = nullptr;
inline PFN_mytm_glCompileShader p_mytm_glCompileShader = nullptr;
inline PFN_mytm_glCreateProgram p_mytm_glCreateProgram = nullptr;
inline PFN_mytm_glCreateShader p_mytm_glCreateShader = nullptr;
inline PFN_mytm_glDeleteBuffers p_mytm_glDeleteBuffers = nullptr;
inline PFN_mytm_glDeleteShader p_mytm_glDeleteShader = nullptr;
inline PFN_mytm_glDeleteVertexArrays p_mytm_glDeleteVertexArrays = nullptr;
inline PFN_mytm_glEnableVertexAttribArray p_mytm_glEnableVertexAttribArray = nullptr;
inline PFN_mytm_glGenBuffers p_mytm_glGenBuffers = nullptr;
inline PFN_mytm_glGenVertexArrays p_mytm_glGenVertexArrays = nullptr;
inline PFN_mytm_glGetProgramInfoLog p_mytm_glGetProgramInfoLog = nullptr;
inline PFN_mytm_glGetProgramiv p_mytm_glGetProgramiv = nullptr;
inline PFN_mytm_glGetShaderInfoLog p_mytm_glGetShaderInfoLog = nullptr;
inline PFN_mytm_glGetShaderiv p_mytm_glGetShaderiv = nullptr;
inline PFN_mytm_glGetUniformLocation p_mytm_glGetUniformLocation = nullptr;
inline PFN_mytm_glLinkProgram p_mytm_glLinkProgram = nullptr;
inline PFN_mytm_glShaderSource p_mytm_glShaderSource = nullptr;
inline PFN_mytm_glUniform1f p_mytm_glUniform1f = nullptr;
inline PFN_mytm_glUniform1i p_mytm_glUniform1i = nullptr;
inline PFN_mytm_glUniform3f p_mytm_glUniform3f = nullptr;
inline PFN_mytm_glUniformMatrix4fv p_mytm_glUniformMatrix4fv = nullptr;
inline PFN_mytm_glUseProgram p_mytm_glUseProgram = nullptr;
inline PFN_mytm_glVertexAttribPointer p_mytm_glVertexAttribPointer = nullptr;

#define glActiveTexture p_mytm_glActiveTexture
#define glAttachShader p_mytm_glAttachShader
#define glBindBuffer p_mytm_glBindBuffer
#define glBindVertexArray p_mytm_glBindVertexArray
#define glBufferData p_mytm_glBufferData
#define glCompileShader p_mytm_glCompileShader
#define glCreateProgram p_mytm_glCreateProgram
#define glCreateShader p_mytm_glCreateShader
#define glDeleteBuffers p_mytm_glDeleteBuffers
#define glDeleteShader p_mytm_glDeleteShader
#define glDeleteVertexArrays p_mytm_glDeleteVertexArrays
#define glEnableVertexAttribArray p_mytm_glEnableVertexAttribArray
#define glGenBuffers p_mytm_glGenBuffers
#define glGenVertexArrays p_mytm_glGenVertexArrays
#define glGetProgramInfoLog p_mytm_glGetProgramInfoLog
#define glGetProgramiv p_mytm_glGetProgramiv
#define glGetShaderInfoLog p_mytm_glGetShaderInfoLog
#define glGetShaderiv p_mytm_glGetShaderiv
#define glGetUniformLocation p_mytm_glGetUniformLocation
#define glLinkProgram p_mytm_glLinkProgram
#define glShaderSource p_mytm_glShaderSource
#define glUniform1f p_mytm_glUniform1f
#define glUniform1i p_mytm_glUniform1i
#define glUniform3f p_mytm_glUniform3f
#define glUniformMatrix4fv p_mytm_glUniformMatrix4fv
#define glUseProgram p_mytm_glUseProgram
#define glVertexAttribPointer p_mytm_glVertexAttribPointer

inline bool mytmLoadGL() {
    bool ok = true;
    auto load = [&ok](const char* name) -> void* {
        void* p = mytmGLProc(name);
        if (!p) ok = false;
        return p;
    };
    p_mytm_glActiveTexture = reinterpret_cast<PFN_mytm_glActiveTexture>(load("glActiveTexture"));
    p_mytm_glAttachShader = reinterpret_cast<PFN_mytm_glAttachShader>(load("glAttachShader"));
    p_mytm_glBindBuffer = reinterpret_cast<PFN_mytm_glBindBuffer>(load("glBindBuffer"));
    p_mytm_glBindVertexArray = reinterpret_cast<PFN_mytm_glBindVertexArray>(load("glBindVertexArray"));
    p_mytm_glBufferData = reinterpret_cast<PFN_mytm_glBufferData>(load("glBufferData"));
    p_mytm_glCompileShader = reinterpret_cast<PFN_mytm_glCompileShader>(load("glCompileShader"));
    p_mytm_glCreateProgram = reinterpret_cast<PFN_mytm_glCreateProgram>(load("glCreateProgram"));
    p_mytm_glCreateShader = reinterpret_cast<PFN_mytm_glCreateShader>(load("glCreateShader"));
    p_mytm_glDeleteBuffers = reinterpret_cast<PFN_mytm_glDeleteBuffers>(load("glDeleteBuffers"));
    p_mytm_glDeleteShader = reinterpret_cast<PFN_mytm_glDeleteShader>(load("glDeleteShader"));
    p_mytm_glDeleteVertexArrays = reinterpret_cast<PFN_mytm_glDeleteVertexArrays>(load("glDeleteVertexArrays"));
    p_mytm_glEnableVertexAttribArray = reinterpret_cast<PFN_mytm_glEnableVertexAttribArray>(load("glEnableVertexAttribArray"));
    p_mytm_glGenBuffers = reinterpret_cast<PFN_mytm_glGenBuffers>(load("glGenBuffers"));
    p_mytm_glGenVertexArrays = reinterpret_cast<PFN_mytm_glGenVertexArrays>(load("glGenVertexArrays"));
    p_mytm_glGetProgramInfoLog = reinterpret_cast<PFN_mytm_glGetProgramInfoLog>(load("glGetProgramInfoLog"));
    p_mytm_glGetProgramiv = reinterpret_cast<PFN_mytm_glGetProgramiv>(load("glGetProgramiv"));
    p_mytm_glGetShaderInfoLog = reinterpret_cast<PFN_mytm_glGetShaderInfoLog>(load("glGetShaderInfoLog"));
    p_mytm_glGetShaderiv = reinterpret_cast<PFN_mytm_glGetShaderiv>(load("glGetShaderiv"));
    p_mytm_glGetUniformLocation = reinterpret_cast<PFN_mytm_glGetUniformLocation>(load("glGetUniformLocation"));
    p_mytm_glLinkProgram = reinterpret_cast<PFN_mytm_glLinkProgram>(load("glLinkProgram"));
    p_mytm_glShaderSource = reinterpret_cast<PFN_mytm_glShaderSource>(load("glShaderSource"));
    p_mytm_glUniform1f = reinterpret_cast<PFN_mytm_glUniform1f>(load("glUniform1f"));
    p_mytm_glUniform1i = reinterpret_cast<PFN_mytm_glUniform1i>(load("glUniform1i"));
    p_mytm_glUniform3f = reinterpret_cast<PFN_mytm_glUniform3f>(load("glUniform3f"));
    p_mytm_glUniformMatrix4fv = reinterpret_cast<PFN_mytm_glUniformMatrix4fv>(load("glUniformMatrix4fv"));
    p_mytm_glUseProgram = reinterpret_cast<PFN_mytm_glUseProgram>(load("glUseProgram"));
    p_mytm_glVertexAttribPointer = reinterpret_cast<PFN_mytm_glVertexAttribPointer>(load("glVertexAttribPointer"));
    return ok;
}
#endif