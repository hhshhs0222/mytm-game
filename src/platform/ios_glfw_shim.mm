// iOS GLFW 兼容层实现：把原版 main.cpp 的窗口/输入/交换缓冲映射到 UIKit + EAGL + 离屏 FBO 读回显示
#define MYTM_IOS_NO_VP_MACRO 1
#include "platform/ios_glfw_shim.h"
#include "render/gl_common.h"

#include <mach/mach_time.h>
#include <unistd.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <map>
#include <mutex>
#include <vector>
#include <string>

#import <UIKit/UIKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

struct GLFWwindow {
    int w = 1280, h = 720;
    void* user = nullptr;
    GLFWcharfun charCb = nullptr;
    GLFWscrollfun scrollCb = nullptr;
};

static GLFWerrorfun g_errCb = nullptr;
static GLFWwindow g_win;
static std::mutex g_mu;
static int g_keys[512];
static int g_mouse[2];
static double g_cx = 640.0, g_cy = 360.0;
static int g_cursorMode = GLFW_CURSOR_NORMAL;
static int g_shouldClose = 0;
static double g_autoRelease[2] = {0, 0};
static double g_t0 = -1.0;

static double nowSec() {
    static mach_timebase_info_data_t tb = {0, 0};
    if (tb.denom == 0) mach_timebase_info(&tb);
    return (double)mach_absolute_time() * tb.numer / tb.denom / 1e9;
}

extern "C" void iosPresentCGImage(CGImageRef img);
extern "C" void iosShellLog(const char* msg);
static int g_fboW = 1280, g_fboH = 720;
static int g_viewportPending[4] = {0, 0, 1280, 720};

// ---------------- GLFW 实现 ----------------
extern "C" {

int glfwInit(void) { return 1; }
void glfwTerminate(void) {}
void glfwWindowHint(int, int) {}
void glfwSetErrorCallback(GLFWerrorfun cb) { g_errCb = cb; }

GLFWwindow* glfwCreateWindow(int width, int height, const char*, void*, void*) {
    g_win.w = width > 0 ? width : 1280;
    g_win.h = height > 0 ? height : 720;
    g_t0 = nowSec();
    return &g_win;
}
void glfwMakeContextCurrent(GLFWwindow*) {}
void glfwSwapInterval(int) {}

void glfwPollEvents(void) {
    double t = nowSec();
    std::lock_guard<std::mutex> lk(g_mu);
    for (int i = 0; i < 2; ++i) {
        if (g_autoRelease[i] > 0.0 && t >= g_autoRelease[i]) {
            g_mouse[i] = GLFW_RELEASE;
            g_autoRelease[i] = 0.0;
        }
    }
}

double glfwGetTime(void) { return nowSec() - (g_t0 < 0 ? 0 : g_t0); }

void glfwSetWindowUserPointer(GLFWwindow* win, void* p) { if (win) win->user = p; }
void* glfwGetWindowUserPointer(GLFWwindow* win) { return win ? win->user : nullptr; }
void glfwSetCharCallback(GLFWwindow* win, GLFWcharfun cb) { if (win) win->charCb = cb; }
void glfwSetScrollCallback(GLFWwindow* win, GLFWscrollfun cb) { if (win) win->scrollCb = cb; }

void glfwSetInputMode(GLFWwindow*, int mode, int value) {
    if (mode == GLFW_CURSOR) {
        std::lock_guard<std::mutex> lk(g_mu);
        g_cursorMode = value;
    }
}
int glfwWindowShouldClose(GLFWwindow*) { return g_shouldClose; }
void glfwSetWindowShouldClose(GLFWwindow*, int v) { g_shouldClose = v; }

int glfwGetKey(GLFWwindow*, int key) {
    if (key < 0 || key >= 512) return GLFW_RELEASE;
    std::lock_guard<std::mutex> lk(g_mu);
    return g_keys[key] ? GLFW_PRESS : GLFW_RELEASE;
}

int glfwGetMouseButton(GLFWwindow*, int button) {
    if (button < 0 || button >= 2) return GLFW_RELEASE;
    std::lock_guard<std::mutex> lk(g_mu);
    return g_mouse[button] ? GLFW_PRESS : GLFW_RELEASE;
}

void glfwGetCursorPos(GLFWwindow*, double* x, double* y) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (x) *x = g_cx;
    if (y) *y = g_cy;
}

void glfwSwapBuffers(GLFWwindow* win) {
    if (!win) return;
    // 直接按离屏 FBO 实际尺寸读回（无需 glFinish：glReadPixels 自身即同步）
    const int W = g_fboW, H = g_fboH;
    static std::vector<uint8_t> pix, flip;
    pix.resize((size_t)W * H * 4);
    flip.resize((size_t)W * H * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, pix.data());
    size_t row = (size_t)W * 4;
    for (int y = 0; y < H; ++y)
        std::memcpy(&flip[(size_t)y * row], &pix[(size_t)(H - 1 - y) * row], row);

    // 生成 CGImage（独立堆内存，交给 CG 释放）
    void* buf = malloc(flip.size());
    std::memcpy(buf, flip.data(), flip.size());
    CGDataProviderRef prov = CGDataProviderCreateWithData(nullptr, buf, flip.size(),
        [](void*, const void* p, size_t) { free((void*)p); });
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGImageRef img = CGImageCreate(W, H, 8, 32, row, cs,
        kCGBitmapByteOrderDefault | kCGImageAlphaNoneSkipLast, prov, nullptr, false,
        kCGRenderingIntentDefault);
    if (img) {
        iosPresentCGImage(img);
        CGImageRelease(img);
    }
    CGColorSpaceRelease(cs);
    CGDataProviderRelease(prov);

    // 每 300 帧记录一次真实帧率到日志（诊断用）
    static int frameCnt = 0;
    static double fpsT0 = nowSec();
    if (++frameCnt % 300 == 0) {
        double t1 = nowSec();
        char lb[96];
        snprintf(lb, sizeof(lb), "fps=%.1f (%d frames, %dx%d)", 300.0 / (t1 - fpsT0), 300, W, H);
        iosShellLog(lb);
        fpsT0 = t1;
    }

    // 限帧 ~60fps
    static double next = 0.0;
    double t = nowSec();
    if (next <= 0.0 || t > next + 0.1) next = t + 1.0 / 60.0;
    else next += 1.0 / 60.0;
    double wait = next - nowSec();
    if (wait > 0.001) usleep((useconds_t)(wait * 1e6));
}

}  // extern "C"

// ---------------- 触屏 → 鼠标/键盘 映射 ----------------
namespace {
struct TouchInfo {
    float sx = 0, sy = 0, lx = 0, ly = 0;
    int role = 0;   // 0=光标点击 1=虚拟摇杆 2=视角
    bool moved = false;
    double downT = 0;
};
std::map<int, TouchInfo> g_touches;
}

static void updateJoy(TouchInfo& t, float x, float y) {
    float dx = x - t.sx, dy = y - t.sy;
    float d = std::sqrt(dx * dx + dy * dy);
    if (d > 26.0f) t.moved = true;
    auto set = [](int key, bool on) { g_keys[key] = on ? 1 : 0; };
    set(GLFW_KEY_W, d > 18.0f && dy < -12.0f);
    set(GLFW_KEY_S, d > 18.0f && dy > 12.0f);
    set(GLFW_KEY_A, d > 18.0f && dx < -12.0f);
    set(GLFW_KEY_D, d > 18.0f && dx > 12.0f);
}

extern "C" {

void iosInputTouchDown(int id, float x, float y) {
    std::lock_guard<std::mutex> lk(g_mu);
    TouchInfo t;
    t.sx = t.lx = x; t.sy = t.ly = y; t.downT = nowSec();
    if (g_cursorMode == GLFW_CURSOR_DISABLED) {
        t.role = (x < g_win.w * 0.5f) ? 1 : 2;
    } else {
        t.role = 0;
        g_cx = x; g_cy = y;
        g_mouse[0] = GLFW_PRESS;
        g_autoRelease[0] = 0;
    }
    g_touches[id] = t;
}

void iosInputTouchMove(int id, float x, float y) {
    std::lock_guard<std::mutex> lk(g_mu);
    auto it = g_touches.find(id);
    if (it == g_touches.end()) return;
    TouchInfo& t = it->second;
    if (t.role == 0) {
        g_cx = x; g_cy = y;
    } else if (t.role == 1) {
        updateJoy(t, x, y);
    } else {
        float dx = x - t.lx, dy = y - t.ly;
        if (std::fabs(dx) + std::fabs(dy) > 3.0f) t.moved = true;
        g_cx += dx * 1.6;
        g_cy += dy * 1.6;
    }
    t.lx = x; t.ly = y;
}

void iosInputTouchUp(int id, float x, float y) {
    std::lock_guard<std::mutex> lk(g_mu);
    auto it = g_touches.find(id);
    if (it == g_touches.end()) return;
    TouchInfo t = it->second;
    g_touches.erase(it);
    if (t.role == 0) {
        g_cx = x; g_cy = y;
        g_mouse[0] = GLFW_RELEASE;
    } else if (t.role == 1) {
        updateJoy(t, x, y);
        for (int k : {GLFW_KEY_W, GLFW_KEY_A, GLFW_KEY_S, GLFW_KEY_D}) g_keys[k] = 0;
        if (!t.moved && nowSec() - t.downT < 0.35) {
            g_mouse[0] = GLFW_PRESS;
            g_autoRelease[0] = nowSec() + 0.12;
        }
    } else if (t.role == 2) {
        if (!t.moved && nowSec() - t.downT < 0.35) {
            g_mouse[1] = GLFW_PRESS;
            g_autoRelease[1] = nowSec() + 0.10;
        }
    }
}

void iosInputScroll(double dy) {
    if (g_win.scrollCb) g_win.scrollCb(&g_win, 0.0, dy);
}

int iosInputCursorDisabled(void) {
    std::lock_guard<std::mutex> lk(g_mu);
    return g_cursorMode == GLFW_CURSOR_DISABLED ? 1 : 0;
}

void iosInputPressKey(int key, int down) {
    if (key < 0 || key >= 512) return;
    std::lock_guard<std::mutex> lk(g_mu);
    g_keys[key] = down ? 1 : 0;
}

void mytmIosViewport(int x, int y, int w, int h) {
    g_viewportPending[0] = x; g_viewportPending[1] = y;
    g_viewportPending[2] = w; g_viewportPending[3] = h;
    float sx = (float)g_fboW / 1280.0f, sy = (float)g_fboH / 720.0f;
    glViewport((GLint)(x * sx), (GLint)(y * sy), (GLsizei)(w * sx), (GLsizei)(h * sy));
}

void iosShimSetFboSize(int w, int h) {
    if (w > 0) g_fboW = w;
    if (h > 0) g_fboH = h;
}

void iosInputTapKey(int key) {
    iosInputPressKey(key, 1);
    // 由 glfwPollEvents 在下一帧之后释放；这里直接排队用定时方式
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.09 * NSEC_PER_SEC)),
                   dispatch_get_main_queue(), ^{ iosInputPressKey(key, 0); });
}

// 文本输入（聊天/种子等）：注入字符并触发 glfwSetCharCallback
void iosInputInjectText(const char* utf8) {
    if (!utf8 || !*utf8) return;
    NSString* s = [NSString stringWithUTF8String:utf8];
    if (!s) return;
    for (NSUInteger i = 0; i < s.length; ++i) {
        unichar ch = [s characterAtIndex:i];
        if (g_win.charCb) g_win.charCb(&g_win, (unsigned int)ch);
    }
}

// 供 ios_desktop_main 获取当前窗口指针（用于直接调 charCb 等）
void* iosShimWindow(void) { return &g_win; }
void iosShimSetCharCallbackInvoke(unsigned int cp) {
    if (g_win.charCb) g_win.charCb(&g_win, cp);
}

}  // extern "C"

// ---------------- iOS 原版文件选择器 ----------------
@interface MyTMPickerDelegate : NSObject <UIDocumentPickerDelegate>
@end
static dispatch_semaphore_t g_pickSem = nullptr;
static std::string g_pickResult;
static MyTMPickerDelegate* g_pickDelegate = nil;
extern UIViewController* iosRootViewController(void);

@implementation MyTMPickerDelegate
- (void)finishWithURL:(NSURL*)url {
    if (url) {
        NSString* name = url.lastPathComponent;
        const char* env = std::getenv("MYTM_HOME");
        std::string inboxS = std::string(env && *env ? env : "mytm_data") + "/inbox";
        NSString* inbox = [NSString stringWithUTF8String:inboxS.c_str()];
        NSFileManager* fm = [NSFileManager defaultManager];
        [fm createDirectoryAtPath:inbox withIntermediateDirectories:YES attributes:nil error:nil];
        NSString* dst = [inbox stringByAppendingPathComponent:name];
        [fm removeItemAtPath:dst error:nil];
        NSError* err = nil;
        if (![fm copyItemAtURL:url toURL:[NSURL fileURLWithPath:dst] error:&err]) {
            // 复制失败时也把原文件路径交回去（沙盒临时副本可能可直接读）
            dst = url.path;
        }
        g_pickResult = dst.UTF8String ? dst.UTF8String : "";
    }
    if (g_pickSem) dispatch_semaphore_signal(g_pickSem);
}
- (void)documentPicker:(UIDocumentPickerViewController*)controller
    didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls {
    [self finishWithURL:urls.firstObject];
}
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)controller {
    if (g_pickSem) dispatch_semaphore_signal(g_pickSem);
}
@end

std::string iosPickFile(const std::string& ext) {
    (void)ext;
    __block std::string result;
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    g_pickSem = sem;
    g_pickResult.clear();
    dispatch_async(dispatch_get_main_queue(), ^{
        UIViewController* root = iosRootViewController();
        if (!root) { dispatch_semaphore_signal(sem); return; }
        if (!g_pickDelegate) g_pickDelegate = [MyTMPickerDelegate new];
        UIDocumentPickerViewController* picker = nil;
        if (@available(iOS 14.0, *)) {
            picker = [[UIDocumentPickerViewController alloc]
                initForOpeningContentTypes:@[UTTypeItem] asCopy:YES];
        } else {
            picker = [[UIDocumentPickerViewController alloc]
                initWithDocumentTypes:@[@"public.data"] inMode:UIDocumentPickerModeImport];
        }
        picker.delegate = g_pickDelegate;
        picker.allowsMultipleSelection = NO;
        [root presentViewController:picker animated:YES completion:nil];
    });
    dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(180 * NSEC_PER_SEC)));
    g_pickSem = nullptr;
    result = g_pickResult;
    return result;
}