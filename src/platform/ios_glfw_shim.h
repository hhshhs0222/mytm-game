// iOS 平台 GLFW 兼容层声明：让原版桌面 src/main.cpp 不改一行即可在 iOS 上编译运行
#pragma once
#include <string>

// ---------------- 给 UIKit 壳调用的输入注入接口（C 链接） ----------------
extern "C" {
void iosInputTouchDown(int id, float x, float y);   // 逻辑坐标 0..1280 x 0..720
void iosInputTouchMove(int id, float x, float y);
void iosInputTouchUp(int id, float x, float y);
void iosInputScroll(double dy);                      // 菜单列表滚动
int  iosInputCursorDisabled(void);                   // 当前是否处于鼠标锁定（游戏内）模式
void iosInputPressKey(int key, int down);            // 屏幕按钮模拟键盘按键
void iosInputTapKey(int key);                        // 轻点一次（按下后自动抬起）

// 原版 main.cpp / renderer.cpp 的 glViewport 统一映射到 iOS 离屏 FBO 的实际尺寸（低一档分辨率降低读回开销）
void mytmIosViewport(int x, int y, int w, int h);
void iosShimSetFboSize(int w, int h);
}
#if defined(MYTM_GLES) && defined(__APPLE__) && !defined(MYTM_IOS_NO_VP_MACRO)
#define glViewport mytmIosViewport
#endif

// iOS 原生文件选择（UIDocumentPicker），供 ModManager::systemPickFile 调用
std::string iosPickFile(const std::string& ext);

// ---------------- GLFW 子集（仅实现 main.cpp 用到的接口） ----------------
typedef struct GLFWwindow GLFWwindow;
typedef void (*GLFWerrorfun)(int, const char*);
typedef void (*GLFWcharfun)(GLFWwindow*, unsigned int);
typedef void (*GLFWscrollfun)(GLFWwindow*, double, double);

#define GLFW_PRESS 1
#define GLFW_RELEASE 0
#define GLFW_TRUE 1
#define GLFW_FALSE 0

#define GLFW_CURSOR 0x00033001
#define GLFW_CURSOR_NORMAL 0x00034001
#define GLFW_CURSOR_DISABLED 0x00034003

#define GLFW_CONTEXT_VERSION_MAJOR 0x00022002
#define GLFW_CONTEXT_VERSION_MINOR 0x00022003
#define GLFW_OPENGL_PROFILE 0x00022008
#define GLFW_OPENGL_CORE_PROFILE 0x00032001
#define GLFW_OPENGL_FORWARD_COMPAT 0x00022006

#define GLFW_MOUSE_BUTTON_LEFT 0
#define GLFW_MOUSE_BUTTON_RIGHT 1

#define GLFW_KEY_SPACE 32
#define GLFW_KEY_0 48
#define GLFW_KEY_1 49
#define GLFW_KEY_2 50
#define GLFW_KEY_3 51
#define GLFW_KEY_4 52
#define GLFW_KEY_5 53
#define GLFW_KEY_6 54
#define GLFW_KEY_7 55
#define GLFW_KEY_8 56
#define GLFW_KEY_9 57
#define GLFW_KEY_A 65
#define GLFW_KEY_C 67
#define GLFW_KEY_D 68
#define GLFW_KEY_E 69
#define GLFW_KEY_F 70
#define GLFW_KEY_I 73
#define GLFW_KEY_N 78
#define GLFW_KEY_O 79
#define GLFW_KEY_P 80
#define GLFW_KEY_Q 81
#define GLFW_KEY_R 82
#define GLFW_KEY_S 83
#define GLFW_KEY_T 84
#define GLFW_KEY_V 86
#define GLFW_KEY_W 87
#define GLFW_KEY_X 88
#define GLFW_KEY_ESCAPE 256
#define GLFW_KEY_ENTER 257
#define GLFW_KEY_LEFT_SHIFT 340
#define GLFW_KEY_F5 294

extern "C" {
int glfwInit(void);
void glfwTerminate(void);
void glfwWindowHint(int hint, int value);
GLFWwindow* glfwCreateWindow(int width, int height, const char* title, void* monitor, void* share);
void glfwSetErrorCallback(GLFWerrorfun cb);
void glfwMakeContextCurrent(GLFWwindow* win);
void glfwSwapInterval(int interval);
void glfwSwapBuffers(GLFWwindow* win);
void glfwPollEvents(void);
double glfwGetTime(void);
void glfwSetWindowUserPointer(GLFWwindow* win, void* p);
void* glfwGetWindowUserPointer(GLFWwindow* win);
void glfwSetCharCallback(GLFWwindow* win, GLFWcharfun cb);
void glfwSetScrollCallback(GLFWwindow* win, GLFWscrollfun cb);
void glfwSetInputMode(GLFWwindow* win, int mode, int value);
int glfwWindowShouldClose(GLFWwindow* win);
void glfwSetWindowShouldClose(GLFWwindow* win, int value);
int glfwGetKey(GLFWwindow* win, int key);
int glfwGetMouseButton(GLFWwindow* win, int button);
void glfwGetCursorPos(GLFWwindow* win, double* x, double* y);
}