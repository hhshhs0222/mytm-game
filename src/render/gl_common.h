// 平台图形头：桌面走 GLFW+OpenGL 3.3 core，手机（MYTM_GLES）走 GLES3
#pragma once
#if defined(MYTM_GLES)
// 统一用工程内置的 Khronos GLES3 头（iOS 26 SDK 的 OpenGLES.framework 头文件布局已变，不再依赖系统头）
#include <GLES3/gl3.h>
#if defined(__APPLE__)
// iOS：不依赖系统 GLFW，用本工程 GLFW 兼容层声明（供原版 main.cpp 直接编译）
#include "platform/ios_glfw_shim.h"
#endif
#elif defined(_WIN32)
// Windows：GL 1.1 静态头 + 运行时加载 OpenGL 3.3 函数
#include "platform/gl_loader_win.h"
#elif defined(__APPLE__)
// macOS：要求 GLFW 引入 OpenGL 3.2 core 头（含 VAO 等 3.3 函数）
#define GL_SILENCE_DEPRECATION 1
#define GLFW_INCLUDE_GLCOREARB 1
#include <GLFW/glfw3.h>
#else
#ifndef GL_GLEXT_PROTOTYPES
#define GL_GLEXT_PROTOTYPES 1
#endif
#include <GLFW/glfw3.h>
#endif
