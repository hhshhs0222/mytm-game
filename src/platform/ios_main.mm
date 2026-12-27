// iOS 平台壳：UIKit + EAGL + GLES3 + 多点触控 + AudioQueue 音频输出 + 系统输入框
// 玩法与界面全部在跨平台核心 MobileGame（src/platform/mobile_game.*）中，与桌面端保持一致。
#import <UIKit/UIKit.h>
#import <QuartzCore/QuartzCore.h>
#include "render/gl_common.h"   // MYTM_GLES：工程内置 GLES3 头（兼容 iOS 26 SDK）
#ifndef kEAGLRenderingAPIProfile3_0
// OpenGLES/EAGL.h 中的枚举值（不依赖系统 OpenGLES 头文件时自备定义）
#define kEAGLRenderingAPIProfile3_0 ((EAGLRenderingAPI)3)
#endif
#import <AudioToolbox/AudioToolbox.h>
#import <AuthenticationServices/AuthenticationServices.h>
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#include "platform/mobile_game.h"
#include "core/brand.h"
#include "core/gameplay.h"
#include "render/renderer.h"
#include "render/ui.h"
namespace Bk = mytm::Bk;

static GLuint g_fbo = 0, g_colorRb = 0, g_depthRb = 0, g_colorTex = 0;
static std::vector<uint8_t> g_readBuf;
static std::vector<uint8_t> g_flipBuf;
static Renderer g_r;
static MobileGame g_game;
static CFTimeInterval g_lastT = 0.0;
static bool g_inited = false;
static bool g_presentFail = false;
static CFTimeInterval g_lastRenderT = 0.0;
static CFTimeInterval g_initT = 0.0;
static dispatch_source_t g_dispTimer = nullptr;
static volatile int g_tickCalls = 0;
static volatile int g_tickStage = -1;   // 0 进入 tick / 1 tick 完成 / 2 render 完成 / 3 present 完成
static volatile int g_timerCalls = 0;
static volatile int g_stateSnap = -1;
static volatile int g_glErr = 0;
static FILE* g_logf = nullptr;
static double g_logT0 = 0.0;
static void iosLog(const char* fmt, ...) {
    if (!g_logf) return;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    fprintf(g_logf, "[%.3f] %s\n", CACurrentMediaTime() - g_logT0, buf);
    fflush(g_logf);
}
static void iosLogHook(const char* msg) { iosLog("%s", msg); }
static int g_frameCount = 0;

// ---------- AudioQueue 音频输出（统一重采样到 22050 Hz，4 缓冲轮转） ----------
static const int kAqRate = 22050;
static const int kAqChunkBytes = 16384;   // 8192 采样 ≈ 0.37s

static AudioQueueRef g_aq = nullptr;
static std::mutex g_aqMu;
static std::deque<int16_t> g_aqPending;
static std::vector<AudioQueueBufferRef> g_aqFree;
static bool g_aqRunning = false;

static void aqPumpLocked() {
    if (!g_aq) return;
    size_t maxSamples = (size_t)kAqChunkBytes / sizeof(int16_t);
    while (!g_aqFree.empty() && !g_aqPending.empty()) {
        AudioQueueBufferRef b = g_aqFree.back();
        size_t n = std::min(maxSamples, g_aqPending.size());
        int16_t* dst = (int16_t*)b->mAudioData;
        for (size_t i = 0; i < n; ++i) {
            dst[i] = g_aqPending.front();
            g_aqPending.pop_front();
        }
        b->mAudioDataByteSize = (UInt32)(n * sizeof(int16_t));
        g_aqFree.pop_back();
        if (AudioQueueEnqueueBuffer(g_aq, b, 0, nullptr) != noErr) {
            g_aqFree.push_back(b);
            break;
        }
    }
}

static void aqCallback(void*, AudioQueueRef, AudioQueueBufferRef buf) {
    std::lock_guard<std::mutex> lk(g_aqMu);
    g_aqFree.push_back(buf);
    aqPumpLocked();
    if (g_aqFree.size() >= 4) g_aqRunning = false;   // 全部缓冲已播完并回收
}

static void iosAudioInit() {
    std::lock_guard<std::mutex> lk(g_aqMu);
    if (g_aq) return;
    AudioStreamBasicDescription fmt = {};
    fmt.mSampleRate = kAqRate;
    fmt.mFormatID = kAudioFormatLinearPCM;
    fmt.mFormatFlags = kLinearPCMFormatFlagIsSignedInteger | kLinearPCMFormatFlagIsPacked;
    fmt.mBytesPerPacket = 2;
    fmt.mFramesPerPacket = 1;
    fmt.mBytesPerFrame = 2;
    fmt.mChannelsPerFrame = 1;
    fmt.mBitsPerChannel = 16;
    if (AudioQueueNewOutput(&fmt, aqCallback, nullptr, nullptr, nullptr, 0, &g_aq) != noErr) {
        g_aq = nullptr;
        return;
    }
    for (int i = 0; i < 4; ++i) {
        AudioQueueBufferRef b = nullptr;
        if (AudioQueueAllocateBuffer(g_aq, kAqChunkBytes, &b) == noErr) g_aqFree.push_back(b);
    }
}

static std::vector<int16_t> iosResample(const int16_t* data, size_t frames, int rate) {
    std::vector<int16_t> out;
    if (!data || frames == 0) return out;
    if (rate <= 0 || rate == kAqRate) {
        out.assign(data, data + frames);
        return out;
    }
    size_t n = (size_t)((double)frames * kAqRate / rate);
    if (n == 0) return out;
    out.resize(n);
    for (size_t i = 0; i < n; ++i) {
        double src = (double)i * rate / kAqRate;
        size_t i0 = (size_t)src;
        if (i0 >= frames) i0 = frames - 1;
        float f = (float)(src - (double)i0);
        size_t i1 = i0 + 1 < frames ? i0 + 1 : i0;
        out[i] = (int16_t)((float)data[i0] * (1.0f - f) + (float)data[i1] * f);
    }
    return out;
}

static void iosAudioSink(const int16_t* data, size_t frames, int rate) {
    std::vector<int16_t> pcm = iosResample(data, frames, rate > 0 ? rate : kAqRate);
    if (pcm.empty()) return;
    std::lock_guard<std::mutex> lk(g_aqMu);
    if (!g_aq) return;
    for (int16_t v : pcm) g_aqPending.push_back(v);
    // 积压超过 1.5 秒时丢弃最旧的数据，避免延迟累积
    const size_t maxPending = (size_t)(kAqRate * 1.5);
    if (g_aqPending.size() > maxPending)
        g_aqPending.erase(g_aqPending.begin(), g_aqPending.begin() + (g_aqPending.size() - maxPending));
    aqPumpLocked();
    if (!g_aqRunning) {
        if (AudioQueueStart(g_aq, nullptr) == noErr) g_aqRunning = true;
    }
}

static void iosAudioShutdown() {
    std::lock_guard<std::mutex> lk(g_aqMu);
    if (g_aq) {
        AudioQueueStop(g_aq, true);
        AudioQueueDispose(g_aq, true);
        g_aq = nullptr;
    }
    g_aqFree.clear();
    g_aqPending.clear();
    g_aqRunning = false;
}

// ---------- OLKM 登录：ASWebAuthenticationSession 系统授权小窗 + NSURLSession ----------
@interface MyTMAuthPresenter : NSObject <ASWebAuthenticationPresentationContextProviding>
@property (nonatomic, weak) UIWindow* window;
@end
@implementation MyTMAuthPresenter
- (ASPresentationAnchor)presentationAnchorForWebAuthenticationSession:(ASWebAuthenticationSession*)session {
    if (self.window) return self.window;
    for (UIWindow* w in UIApplication.sharedApplication.windows) {
        if (w.isKeyWindow) return w;
    }
    return UIApplication.sharedApplication.windows.firstObject;
}
@end

static ASWebAuthenticationSession* g_authSession = nil;
static MyTMAuthPresenter* g_authPresenter = nil;

static void iosStartOAuth(const std::string& urlStr) {
    NSString* str = [NSString stringWithUTF8String:urlStr.c_str()];
    NSURL* url = str ? [NSURL URLWithString:str] : nil;
    if (!url) return;
    dispatch_async(dispatch_get_main_queue(), ^{
        if (!g_authPresenter) g_authPresenter = [MyTMAuthPresenter new];
        UIWindow* keyWin = nil;
        for (UIScene* sc in UIApplication.sharedApplication.connectedScenes) {
            if (sc.activationState == UISceneActivationStateForegroundActive && [sc isKindOfClass:[UIWindowScene class]]) {
                for (UIWindow* w in ((UIWindowScene*)sc).windows) {
                    if (w.isKeyWindow) { keyWin = w; break; }
                }
            }
        }
        if (!keyWin) keyWin = UIApplication.sharedApplication.windows.firstObject;
        g_authPresenter.window = keyWin;
        if (g_authSession) { [g_authSession cancel]; g_authSession = nil; }
        g_authSession = [[ASWebAuthenticationSession alloc]
            initWithURL:url
            callbackURLScheme:@"mytm"
            completionHandler:^(NSURL* _Nullable callbackURL, NSError* _Nullable error) {
                if (callbackURL && callbackURL.absoluteString) {
                    const char* u = callbackURL.absoluteString.UTF8String;
                    if (u) g_game.account().submitCallbackUrl(u);
                }
                g_authSession = nil;
            }];
        g_authSession.presentationContextProvider = g_authPresenter;
        if (@available(iOS 13.0, *)) g_authSession.prefersEphemeralWebBrowserSession = NO;
        [g_authSession start];
    });
}

static std::string iosHttpRequest(const std::string& method, const std::string& url,
                                  const std::string& headers, const std::string& body) {
    NSString* us = [NSString stringWithUTF8String:url.c_str()];
    NSURL* u = us ? [NSURL URLWithString:us] : nil;
    if (!u) return std::string();
    NSMutableURLRequest* req = [NSMutableURLRequest requestWithURL:u
                                                       cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                                   timeoutInterval:25.0];
    req.HTTPMethod = [NSString stringWithUTF8String:method.c_str()];
    if (!headers.empty()) {
        NSString* hs = [NSString stringWithUTF8String:headers.c_str()];
        for (NSString* line in [hs componentsSeparatedByString:@"\n"]) {
            NSRange r = [line rangeOfString:@":"];
            if (r.location != NSNotFound) {
                NSString* k = [[line substringToIndex:r.location]
                    stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
                NSString* v = [[line substringFromIndex:r.location + 1]
                    stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
                [req setValue:v forHTTPHeaderField:k];
            }
        }
    }
    if (!body.empty()) req.HTTPBody = [NSData dataWithBytes:body.data() length:body.size()];

    __block std::string result;
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    NSOperationQueue* q = [[NSOperationQueue alloc] init];
    NSURLSession* session = [NSURLSession sessionWithConfiguration:[NSURLSessionConfiguration ephemeralSessionConfiguration]
                                                          delegate:nil
                                                     delegateQueue:q];
    [[session dataTaskWithRequest:req completionHandler:^(NSData* data, NSURLResponse* resp, NSError* err) {
        if (data && !err) result.assign((const char*)data.bytes, data.length);
        dispatch_semaphore_signal(sem);
    }] resume];
    dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(25 * NSEC_PER_SEC)));
    [session finishTasksAndInvalidate];
    return result;
}

// ---------- 启动游戏核心 ----------
static std::string g_bootMsg = "启动中…";
static void bootstrap(int w, int h) {
    if (g_inited) return;
    iosLog("bootstrap %dx%d begin", w, h);
    g_mobileLogHook = iosLogHook;
    if (!g_r.init()) { g_bootMsg = "OpenGL 初始化失败（着色器编译/程序链接失败）"; return; }
    g_bootMsg = "GL 已就绪";
    iosAudioInit();
    g_game.audio().setPcmSink(iosAudioSink);
    // iOS 不允许在后台维持本地回环监听：授权走 ASWebAuthenticationSession + mytm://oauth/callback
    g_game.setLoopbackLogin(false);
    g_game.account().openUrl = [](const std::string& url) { iosStartOAuth(url); };
    g_game.account().http = [](const std::string& method, const std::string& url,
                               const std::string& headers, const std::string& body) -> std::string {
        return iosHttpRequest(method, url, headers, body);
    };
    g_game.resize(w, h);
    g_game.init(&g_r);
    g_inited = true;
    iosLog("bootstrap done w=%d h=%d state=%d step=%d", w, h, g_game.state(), g_game.loadStepIndex());
}

static int g_glW = 0, g_glH = 0;

@interface MyTMEAGLView : UIView
@end
@implementation MyTMEAGLView
// iOS 26 上 CAEAGLLayer/presentRenderbuffer 会卡死主线程且画面黑屏：
// 改为离屏 FBO 渲染 + glReadPixels 读回 + layer.contents 显示（普通 CALayer）。
@end

@interface MyTMViewController : UIViewController
@property (nonatomic, strong) CADisplayLink* link;
@property (nonatomic, strong) EAGLContext* ctx;
@property (nonatomic, strong) UILabel* bootLabel;
@property (nonatomic, strong) NSTimer* fallbackTimer;
@property (nonatomic, strong) UILabel* prevLabel;
@property (nonatomic, copy) NSString* prevLog;
@end

@implementation MyTMViewController

- (void)promptText:(NSString*)title placeholder:(NSString*)hint done:(void (^)(NSString*))done {
    if (self.presentedViewController) return;
    UIAlertController* ac = [UIAlertController alertControllerWithTitle:title
                                                                 message:nil
                                                          preferredStyle:UIAlertControllerStyleAlert];
    [ac addTextFieldWithConfigurationHandler:^(UITextField* tf) { tf.placeholder = hint; }];
    [ac addAction:[UIAlertAction actionWithTitle:@"取消" style:UIAlertActionStyleCancel handler:nil]];
    [ac addAction:[UIAlertAction actionWithTitle:@"确定" style:UIAlertActionStyleDefault
                                        handler:^(UIAlertAction* action) {
        UITextField* tf = ac.textFields.firstObject;
        done(tf.text ? tf.text : @"");
    }]];
    [self presentViewController:ac animated:YES completion:nil];
}

- (void)setupCallbacks {
    __weak MyTMViewController* weakSelf = self;
    g_game.onRequestChatInput = [weakSelf]() {
        MyTMViewController* s = weakSelf;
        if (!s) return;
        [s promptText:@"自定义聊天" placeholder:@"输入消息内容" done:^(NSString* text) {
            g_game.submitChat(text ? text.UTF8String : "");
        }];
    };
    g_game.onRequestJoinInput = [weakSelf]() {
        MyTMViewController* s = weakSelf;
        if (!s) return;
        [s promptText:@"加入局域网房间" placeholder:@"输入主机 IP，例如 192.168.1.10" done:^(NSString* text) {
            if (text && text.length) g_game.requestJoin(text.UTF8String);
        }];
    };
    g_game.onQuit = [weakSelf]() {
        MyTMViewController* s = weakSelf;
        if (!s) return;
        UIAlertController* ac = [UIAlertController alertControllerWithTitle:@"退出游戏"
                                                                    message:@"iOS 版本请从屏幕底部上滑返回桌面"
                                                             preferredStyle:UIAlertControllerStyleAlert];
        [ac addAction:[UIAlertAction actionWithTitle:@"知道了" style:UIAlertActionStyleDefault handler:nil]];
        [s presentViewController:ac animated:YES completion:nil];
    };
}

// iOS 26 下 UIScreen.mainScreen 不可靠，倍率从视图所在窗口的屏幕取；兜底 2.0（iPad 视网膜）
- (CGFloat)nativeScale {
    CGFloat s = 0;
    UIWindow* win = self.view.window;
    if (@available(iOS 13.0, *)) {
        UIWindowScene* ws = win.windowScene;
        if (ws && ws.screen) s = ws.screen.scale;
    }
    if (s <= 0) {
        UIScreen* scr = [UIScreen mainScreen];
        if (scr) s = scr.scale;
    }
    if (s <= 0) s = 2.0;
    return s;
}

// 主线程 GCD 定时器兜底：即使 CADisplayLink/NSTimer 都不回调也能推进渲染
- (void)startDispatchRenderLoop {
    if (g_dispTimer) return;
    dispatch_queue_t q = dispatch_get_main_queue();
    g_dispTimer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, q);
    dispatch_source_set_timer(g_dispTimer, dispatch_time(DISPATCH_TIME_NOW, 0),
                              16666666ull, 2000000ull);
    __weak MyTMViewController* weakSelf = self;
    dispatch_source_set_event_handler(g_dispTimer, ^{
        MyTMViewController* me = weakSelf;
        if (!me) return;
        ++g_timerCalls;
        iosLog("timer %d tickCalls=%d stage=%d frame=%d", g_timerCalls, g_tickCalls, g_tickStage, g_frameCount);
        CFTimeInterval now = CACurrentMediaTime();
        if (now - g_lastRenderT > 0.05) [me tick];
        if (!g_inited) return;
        if (me.bootLabel.hidden) {
            me.bootLabel.hidden = NO;
            me.bootLabel.frame = CGRectMake(40, 40, me.view.bounds.size.width - 80, 80);
        }
        me.bootLabel.text = [NSString stringWithFormat:
            @"帧 %d  tick %d  阶段 %d  定时 %d\n状态 %d  缓冲 %dx%d  present失败 %d  glErr 0x%x  init %d",
            g_frameCount, g_tickCalls, g_tickStage, g_timerCalls,
            g_stateSnap, g_glW, g_glH, (int)g_presentFail, (unsigned)g_glErr, (int)g_inited];
    });
    dispatch_resume(g_dispTimer);
}

- (void)startRenderLoop {
    [self startDispatchRenderLoop];
    if (!self.link) {
        g_lastT = CACurrentMediaTime();
        g_lastRenderT = g_lastT;
        self.link = [CADisplayLink displayLinkWithTarget:self selector:@selector(tick)];
        [self.link addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
    }
    if (!self.fallbackTimer) {
        // 兜底：若 CADisplayLink 在 iPadOS 26 的 UIScene 里不回调，用 NSTimer 驱动渲染
        self.fallbackTimer = [NSTimer timerWithTimeInterval:1.0 / 60.0
                                                     target:self
                                                   selector:@selector(fallbackTick)
                                                   userInfo:nil
                                                    repeats:YES];
        [[NSRunLoop mainRunLoop] addTimer:self.fallbackTimer forMode:NSRunLoopCommonModes];
    }
}

- (void)fallbackTick {
    CFTimeInterval now = CACurrentMediaTime();
    if (now - g_lastRenderT > 0.05) {
        [self tick];
    }
}

- (void)applySafeArea {
    if (@available(iOS 11.0, *)) {
        UIEdgeInsets e = self.view.safeAreaInsets;
        CGFloat sc = [self nativeScale];
        g_game.setSafeArea((int)lround(e.left * sc), (int)lround(e.top * sc),
                           (int)lround(e.right * sc), (int)lround(e.bottom * sc));
    }
}

// 创建 / 重建离屏 FBO（颜色=RGB8 纹理，深度=renderbuffer）。不依赖 CAEAGLLayer。
- (BOOL)setupBuffers {
    if (!self.ctx) {
        g_bootMsg = "EAGLContext 初始化失败（设备不支持 OpenGL ES 3）";
        return NO;
    }
    CGFloat scale = [self nativeScale];
    if (self.view.contentScaleFactor != scale) self.view.contentScaleFactor = scale;
    CGSize bs = self.view.bounds.size;
    int w = (int)lround(bs.width * scale);
    int h = (int)lround(bs.height * scale);
    if (w <= 0 || h <= 0) return NO;

    [EAGLContext setCurrentContext:self.ctx];
    if (g_fbo) { glDeleteFramebuffers(1, &g_fbo); g_fbo = 0; }
    if (g_colorRb) { glDeleteRenderbuffers(1, &g_colorRb); g_colorRb = 0; }
    if (g_depthRb) { glDeleteRenderbuffers(1, &g_depthRb); g_depthRb = 0; }
    if (g_colorTex) { glDeleteTextures(1, &g_colorTex); g_colorTex = 0; }

    glGenTextures(1, &g_colorTex);
    glBindTexture(GL_TEXTURE_2D, g_colorTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

    glGenRenderbuffers(1, &g_depthRb);
    glBindRenderbuffer(GL_RENDERBUFFER, g_depthRb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);

    glGenFramebuffers(1, &g_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_colorTex, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g_depthRb);
    GLenum fbs = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (fbs != GL_FRAMEBUFFER_COMPLETE) {
        g_bootMsg = [NSString stringWithFormat:@"帧缓冲不完整 (0x%x)", (unsigned)fbs].UTF8String;
        iosLog("FBO incomplete 0x%x", (unsigned)fbs);
        return NO;
    }

    iosLog("setupBuffers fbo %dx%d", w, h);
    g_glW = w;
    g_glH = h;
    g_readBuf.assign((size_t)w * h * 4, 0);
    g_flipBuf.assign((size_t)w * h * 4, 0);
    self.view.layer.contentsScale = scale;
    self.view.layer.opaque = YES;
    self.view.layer.contentsGravity = kCAGravityResize;

    if (!g_inited) {
        bootstrap(w, h);
        g_initT = CACurrentMediaTime();
        g_lastRenderT = g_initT - 1.0;
    } else {
        g_game.resize(w, h);
    }
    [self applySafeArea];
    return g_inited;
}

// 把翻转后的 RGBA 像素包装成 CGImage 显示到 CALayer（不经过 CAEAGLLayer）
- (void)showPixels {
    int w = g_glW, h = g_glH;
    size_t rowBytes = (size_t)w * 4;
    if (w <= 0 || h <= 0 || g_flipBuf.size() != rowBytes * (size_t)h) return;
    NSData* data = [NSData dataWithBytes:g_flipBuf.data() length:g_flipBuf.size()];
    CGDataProviderRef prov = CGDataProviderCreateWithCFData((__bridge CFDataRef)data);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGImageRef img = CGImageCreate((size_t)w, (size_t)h, 8, 32, rowBytes, cs,
                                   kCGBitmapByteOrderDefault | kCGImageAlphaNoneSkipLast,
                                   prov, nullptr, false, kCGRenderingIntentDefault);
    if (img) {
        self.view.layer.contents = (__bridge id)img;
        CFRelease(img);
    }
    CGColorSpaceRelease(cs);
    CGDataProviderRelease(prov);
}

- (void)loadView {
    // 用 EAGL 图层作为根视图；尺寸由窗口/约束决定，不再依赖 UIScreen.mainScreen（iOS 26 已弃用）
    MyTMEAGLView* v = [[MyTMEAGLView alloc] initWithFrame:CGRectMake(0, 0, 0, 0)];
    v.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    v.multipleTouchEnabled = YES;
    v.opaque = YES;
    v.backgroundColor = [UIColor blackColor];
    self.view = v;
}

- (void)updateDebugLabel {
    if (!self.bootLabel) return;
    NSString* txt;
    if (self.ctx == nil) {
        txt = @"启动失败：EAGLContext 创建失败（OpenGL ES 3 不可用）";
    } else if (!g_inited) {
        txt = [NSString stringWithFormat:@"启动中：%@", [NSString stringWithUTF8String:g_bootMsg.c_str()]];
    } else {
        txt = [NSString stringWithFormat:@"GL 就绪 %dx%d 等待首帧 tick %d 定时 %d", g_glW, g_glH, g_tickCalls, g_timerCalls];
    }
    self.bootLabel.text = txt;
    self.bootLabel.hidden = NO;
}

- (void)viewDidLoad {
    [super viewDidLoad];
    // ---- 启动诊断日志：写到沙盒 Documents/mytm_boot.log，上次运行的尾部显示在屏幕下方 ----
    g_logT0 = CACurrentMediaTime();
    NSString* docs = [NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES) firstObject];
    NSString* logPath = [docs stringByAppendingPathComponent:@"mytm_boot.log"];
    NSString* oldLog = [NSString stringWithContentsOfFile:logPath encoding:NSUTF8StringEncoding error:nil];
    if (oldLog.length > 0) {
        NSArray<NSString*>* lines = [oldLog componentsSeparatedByString:@"\n"];
        NSUInteger n = lines.count;
        NSUInteger from = n > 16 ? n - 16 : 0;
        self.prevLog = [[lines subarrayWithRange:NSMakeRange(from, n - from)] componentsJoinedByString:@"\n"];
    }
    g_logf = fopen(logPath.UTF8String, "w");
    iosLog("=== launch === viewDidLoad");

    self.ctx = [[EAGLContext alloc] initWithAPI:kEAGLRenderingAPIProfile3_0];
    iosLog("EAGLContext=%p", self.ctx);
    if (self.ctx) [EAGLContext setCurrentContext:self.ctx];
    [self setupCallbacks];

    self.bootLabel = [[UILabel alloc] initWithFrame:CGRectMake(16, 16, 10, 10)];
    self.bootLabel.numberOfLines = 0;
    self.bootLabel.textColor = [UIColor whiteColor];
    self.bootLabel.backgroundColor = [UIColor colorWithWhite:0.0 alpha:0.65];
    self.bootLabel.font = [UIFont monospacedSystemFontOfSize:20 weight:UIFontWeightMedium];
    self.bootLabel.userInteractionEnabled = NO;
    self.bootLabel.hidden = NO;
    [self.view addSubview:self.bootLabel];

    if (self.prevLog.length > 0) {
        self.prevLabel = [[UILabel alloc] initWithFrame:CGRectMake(20, 200, 900, 500)];
        self.prevLabel.numberOfLines = 0;
        self.prevLabel.textColor = [UIColor colorWithRed:1.0 green:0.85 blue:0.4 alpha:1.0];
        self.prevLabel.backgroundColor = [UIColor colorWithWhite:0.0 alpha:0.6];
        self.prevLabel.font = [UIFont monospacedSystemFontOfSize:15 weight:UIFontWeightRegular];
        self.prevLabel.userInteractionEnabled = NO;
        self.prevLabel.text = [@"上次运行日志尾部：\n" stringByAppendingString:self.prevLog];
        [self.view addSubview:self.prevLabel];
    }
    [self updateDebugLabel];
    [self startRenderLoop];

    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(onResignActive)
                                                 name:UIApplicationWillResignActiveNotification
                                               object:nil];
}

- (void)viewDidAppear:(BOOL)animated {
    [super viewDidAppear:animated];
    [self tryStartRendering];
    [self startRenderLoop];
}

- (void)tryStartRendering {
    if (!self.ctx) { [self updateDebugLabel]; return; }
    CGFloat sc = [self nativeScale];
    int wantW = (int)lround(self.view.bounds.size.width * sc);
    int wantH = (int)lround(self.view.bounds.size.height * sc);
    BOOL ok = NO;
    if (wantW > 0 && wantH > 0 && (wantW != g_glW || wantH != g_glH || !g_inited || !g_fbo)) {
        ok = [self setupBuffers];
    } else if (g_fbo) {
        ok = g_inited;
    }
    if (!ok) {
        [self updateDebugLabel];
        __weak MyTMViewController* weakSelf = self;
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.15 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
            [weakSelf tryStartRendering];
        });
    } else {
        [self updateDebugLabel];
    }
}

- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    CGSize bs = self.view.bounds.size;
    if (self.bootLabel) {
        self.bootLabel.frame = CGRectMake(20, 20, bs.width - 40, 90);
    }
    if (self.prevLabel) {
        self.prevLabel.frame = CGRectMake(20, 150, bs.width - 40, bs.height - 320);
    }
    if (!self.ctx) return;
    CGFloat sc = [self nativeScale];
    int wantW = (int)lround(bs.width * sc);
    int wantH = (int)lround(bs.height * sc);
    if (wantW <= 0 || wantH <= 0 || !self.view.window) return;
    if (wantW != g_glW || wantH != g_glH || !g_inited) {
        if ([self setupBuffers]) [self updateDebugLabel];
    } else {
        [self applySafeArea];
    }
}

- (UIInterfaceOrientationMask)supportedInterfaceOrientations {
    return UIInterfaceOrientationMaskLandscape;
}
- (BOOL)prefersStatusBarHidden { return YES; }
- (BOOL)prefersHomeIndicatorAutoHidden { return YES; }

- (void)onResignActive {
    if (g_inited && g_game.state() == 1) g_game.togglePause();   // 切后台自动暂停
}

- (void)tick {
    if (!g_inited || !self.ctx) return;
    ++g_tickCalls;
    g_tickStage = 0;
    iosLog("tick %d begin", g_tickCalls);
    CFTimeInterval now = CACurrentMediaTime();
    float dt = (float)(now - g_lastT);
    g_lastT = now;
    if (dt > 0.1f) dt = 0.1f;
    if (dt <= 0.0f) dt = 1.0f / 60.0f;
    g_lastRenderT = now;
    [EAGLContext setCurrentContext:self.ctx];
    g_game.tick(dt);
    g_tickStage = 1;
    g_stateSnap = (int)g_game.state();
    iosLog("tick %d afterTick state=%d step=%d", g_tickCalls, g_stateSnap, g_game.loadStepIndex());
    g_game.render();
    g_tickStage = 2;
    iosLog("tick %d afterRender", g_tickCalls);
    glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, g_glW, g_glH, GL_RGBA, GL_UNSIGNED_BYTE, g_readBuf.data());
    g_glErr = (int)glGetError();
    g_tickStage = 3;
    // 上下翻转（GL 原点在左下，CGImage 原点在左上）
    {
        size_t rowBytes = (size_t)g_glW * 4;
        for (int y = 0; y < g_glH; ++y)
            std::memcpy(&g_flipBuf[(size_t)y * rowBytes],
                        &g_readBuf[(size_t)(g_glH - 1 - y) * rowBytes], rowBytes);
        [self showPixels];
    }
    g_presentFail = NO;
    g_tickStage = 4;
    ++g_frameCount;
    iosLog("tick %d afterShow glErr=0x%x", g_tickCalls, (unsigned)g_glErr);
    if (g_frameCount < 60 && (g_frameCount % 10) == 1) [self updateDebugLabel];
}

- (void)dispatchTouches:(NSSet<UITouch*>*)touches action:(int)action {
    if (!g_inited) return;
    CGFloat sc = [self nativeScale];
    for (UITouch* t in touches) {
        CGPoint p = [t locationInView:self.view];
        int tid = (int)(((uintptr_t)(__bridge void*)t) & 0x7fffffff);
        g_game.touch(tid, action, (float)(p.x * sc), (float)(p.y * sc));
    }
}

- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    [self dispatchTouches:touches action:0];
}

- (void)touchesMoved:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    [self dispatchTouches:touches action:1];
}

- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    [self dispatchTouches:touches action:2];
}

- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    [self dispatchTouches:touches action:2];
}

- (void)dealloc {
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    [self.link invalidate];
    [self.fallbackTimer invalidate];
}

@end

@interface MyTMAppDelegate : UIResponder <UIApplicationDelegate>
@property (nonatomic, strong) UIWindow* window;
@end

// iOS 13+/26 SDK：UIScene 生命周期（Xcode 26 / iOS 26 SDK 强制要求，否则启动即崩溃）
@interface MyTMSceneDelegate : UIResponder <UIWindowSceneDelegate>
@property (nonatomic, strong) UIWindow* window;
@end
@implementation MyTMSceneDelegate
- (void)scene:(UIScene*)scene willConnectToSession:(UISceneSession*)session
      options:(UISceneConnectionOptions*)connectionOptions {
    if (![scene isKindOfClass:[UIWindowScene class]]) return;
    UIWindowScene* ws = (UIWindowScene*)scene;
    self.window = [[UIWindow alloc] initWithWindowScene:ws];
    self.window.frame = ws.coordinateSpace.bounds;
    self.window.backgroundColor = [UIColor blackColor];
    self.window.rootViewController = [MyTMViewController new];
    [self.window makeKeyAndVisible];
}
- (void)sceneDidEnterBackground:(UIScene*)scene {
    if (g_inited && g_game.state() == 1) g_game.togglePause();
}
@end

@implementation MyTMAppDelegate
- (BOOL)application:(UIApplication*)application
    didFinishLaunchingWithOptions:(NSDictionary*)launchOptions {
    self.window = [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
    self.window.rootViewController = [MyTMViewController new];
    [self.window makeKeyAndVisible];
    return YES;
}
- (UIInterfaceOrientationMask)application:(UIApplication*)application
    supportedInterfaceOrientationsForWindow:(UIWindow*)window {
    return UIInterfaceOrientationMaskLandscape;
}
- (void)applicationDidEnterBackground:(UIApplication*)application {
    if (g_inited && g_game.state() == 1) g_game.togglePause();
}
@end

int main(int argc, char* argv[]) {
    @autoreleasepool {
        int ret = UIApplicationMain(argc, argv, nil, NSStringFromClass([MyTMAppDelegate class]));
        g_game.shutdown();
        iosAudioShutdown();
        return ret;
    }
}
