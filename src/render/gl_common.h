// 平台图形头：桌面走 GLFW+OpenGL 3.3 core，手机（MYTM_GLES）走 GLES3
#pragma once
#if defined(MYTM_GLES)
#include <GLES3/gl3.h>
#else
#ifndef GL_GLEXT_PROTOTYPES
#define GL_GLEXT_PROTOTYPES 1
#endif
#include <GLFW/glfw3.h>
#endif
