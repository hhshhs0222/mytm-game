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

static GLuint g_fbo = 0, g_colorRb = 0, g_depthRb = 0;
static Renderer g_r;
static MobileGame g_game;
static CFTimeInterval g_lastT = 0.0;
static bool g_inited = false;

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
static void bootstrap(int w, int h) {
    if (g_inited) return;
    if (!g_r.init()) return;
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
}

static int g_glW = 0, g_glH = 0;

@interface MyTMEAGLView : UIView
@end
@implementation MyTMEAGLView
+ (Class)layerClass { return [CAEAGLLayer class]; }
@end

@interface MyTMViewController : UIViewController
@property (nonatomic, strong) CADisplayLink* link;
@property (nonatomic, strong) EAGLContext* ctx;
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

- (void)applySafeArea {
    if (@available(iOS 11.0, *)) {
        UIEdgeInsets e = self.view.safeAreaInsets;
        CGFloat sc = self.view.contentScaleFactor;
        g_game.setSafeArea((int)lround(e.left * sc), (int)lround(e.top * sc),
                           (int)lround(e.right * sc), (int)lround(e.bottom * sc));
    }
}

// 创建 / 重建 EAGL 颜色与深度缓冲（首次启动、旋转、分屏尺寸变化时调用）
- (void)setupBuffers {
    if (!self.ctx) return;
    [EAGLContext setCurrentContext:self.ctx];
    if (g_fbo) { glDeleteFramebuffers(1, &g_fbo); g_fbo = 0; }
    if (g_colorRb) { glDeleteRenderbuffers(1, &g_colorRb); g_colorRb = 0; }
    if (g_depthRb) { glDeleteRenderbuffers(1, &g_depthRb); g_depthRb = 0; }

    CAEAGLLayer* layer = (CAEAGLLayer*)self.view.layer;
    layer.drawableProperties = @{kEAGLDrawablePropertyRetainedBacking: @NO,
                                 kEAGLDrawablePropertyColorFormat: kEAGLColorFormatRGBA8};
    layer.opaque = YES;
    layer.contentsScale = UIScreen.mainScreen.scale;

    glGenRenderbuffers(1, &g_colorRb);
    glBindRenderbuffer(GL_RENDERBUFFER, g_colorRb);
    [self.ctx renderbufferStorage:GL_RENDERBUFFER fromDrawable:layer];
    GLint w = 0, h = 0;
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &w);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &h);
    if (w <= 0 || h <= 0) return;

    glGenRenderbuffers(1, &g_depthRb);
    glBindRenderbuffer(GL_RENDERBUFFER, g_depthRb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);

    glGenFramebuffers(1, &g_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, g_colorRb);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g_depthRb);

    g_glW = (int)w;
    g_glH = (int)h;
    if (!g_inited) {
        bootstrap((int)w, (int)h);
    } else {
        g_game.resize((int)w, (int)h);
    }
    [self applySafeArea];
}

- (void)viewDidLoad {
    [super viewDidLoad];
    self.view = [[MyTMEAGLView alloc] initWithFrame:UIScreen.mainScreen.bounds];
    self.view.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    self.view.multipleTouchEnabled = YES;
    self.view.contentScaleFactor = UIScreen.mainScreen.scale;

    self.ctx = [[EAGLContext alloc] initWithAPI:kEAGLRenderingAPIProfile3_0];
    [EAGLContext setCurrentContext:self.ctx];
    [self setupBuffers];
    [self setupCallbacks];

    g_lastT = CACurrentMediaTime();
    self.link = [CADisplayLink displayLinkWithTarget:self selector:@selector(tick)];
    [self.link addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];

    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(onResignActive)
                                                 name:UIApplicationWillResignActiveNotification
                                               object:nil];
}

- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    if (!self.ctx) return;
    CGFloat sc = self.view.contentScaleFactor;
    int wantW = (int)lround(self.view.bounds.size.width * sc);
    int wantH = (int)lround(self.view.bounds.size.height * sc);
    if (wantW <= 0 || wantH <= 0) return;
    if (wantW != g_glW || wantH != g_glH) {
        [self setupBuffers];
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
    if (!g_inited) return;
    CFTimeInterval now = CACurrentMediaTime();
    float dt = (float)(now - g_lastT);
    g_lastT = now;
    if (dt > 0.1f) dt = 0.1f;
    if (dt <= 0.0f) dt = 1.0f / 60.0f;
    g_game.tick(dt);
    g_game.render();
    [self.ctx presentRenderbuffer:GL_RENDERBUFFER];
}

- (void)dispatchTouches:(NSSet<UITouch*>*)touches action:(int)action {
    if (!g_inited) return;
    CGFloat sc = self.view.contentScaleFactor;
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
