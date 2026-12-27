// iOS 启动壳（原版 main.cpp 版）：UIKit 窗口 + 离屏 FBO 渲染 + 读回 UIImageView 显示
// 游戏逻辑完全由原版桌面 src/main.cpp 提供（8 项主菜单与全部功能原样保留），通过 ios_glfw_shim 适配。
#import <UIKit/UIKit.h>
#import <QuartzCore/QuartzCore.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreGraphics/CoreGraphics.h>
#include <pthread.h>
#include <unistd.h>
#include <cstdio>
#include <cstdarg>
#include <string>
#include <mutex>
#include <deque>
#include <vector>
#include <algorithm>
#include <map>

#define MYTM_IOS_NO_VP_MACRO 1
#include "render/gl_common.h"
#include "platform/ios_glfw_shim.h"

int mytm_desktop_main(int argc, char** argv);
extern "C" void iosInputInjectText(const char* utf8);

// ---------------- 日志 ----------------
static std::mutex g_logMu;
static std::string g_logPath;
extern "C" void iosShellLog(const char* msg) {
    std::lock_guard<std::mutex> lk(g_logMu);
    if (g_logPath.empty()) return;
    FILE* f = fopen(g_logPath.c_str(), "a");
    if (!f) return;
    fprintf(f, "%s\n", msg ? msg : "");
    fclose(f);
}
static void iosShellLogf(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    iosShellLog(buf);
}

// ---------------- AudioQueue 音频输出（重采样到 22050 Hz，4 缓冲轮转） ----------------
static const int kAqRate = 22050;
static const int kAqChunkBytes = 16384;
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
    if (g_aqFree.size() >= 4) g_aqRunning = false;
}
static void iosAudioInitImpl() {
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
    iosShellLog("audio queue ready");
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
static void iosAudioPushImpl(const int16_t* data, size_t frames, int rate) {
    std::vector<int16_t> pcm = iosResample(data, frames, rate > 0 ? rate : kAqRate);
    if (pcm.empty()) return;
    std::lock_guard<std::mutex> lk(g_aqMu);
    if (!g_aq) return;
    for (int16_t v : pcm) g_aqPending.push_back(v);
    const size_t maxPending = (size_t)(kAqRate * 1.5);
    if (g_aqPending.size() > maxPending)
        g_aqPending.erase(g_aqPending.begin(), g_aqPending.begin() + (g_aqPending.size() - maxPending));
    aqPumpLocked();
    if (!g_aqRunning) {
        if (AudioQueueStart(g_aq, nullptr) == noErr) g_aqRunning = true;
    }
}
extern "C" void iosAudioInit() { iosAudioInitImpl(); }
extern "C" void iosAudioPush(const int16_t* data, size_t frames, int rate) { iosAudioPushImpl(data, frames, rate); }

// ---------------- 全局 UI 引用 ----------------
static __weak UIView* g_rootView = nil;
static __weak UIImageView* g_imageView = nil;
static __weak UIView* g_hudView = nil;
static __weak UITextField* g_textField = nil;
static UIViewController* g_rootVC = nil;

UIViewController* iosRootViewController(void) { return g_rootVC; }

// 合并投递：游戏线程每帧只保留最新一帧，主线程忙时自动跳帧不积压
static UIImage* g_pendingImage = nil;
static bool g_pendingPosted = false;
static std::mutex g_presMu;
extern "C" void iosPresentCGImage(CGImageRef img) {
    if (!img) return;
    UIImage* ui = [UIImage imageWithCGImage:img];
    bool needPost = false;
    {
        std::lock_guard<std::mutex> lk(g_presMu);
        g_pendingImage = ui;
        if (!g_pendingPosted) { g_pendingPosted = true; needPost = true; }
    }
    if (needPost) {
        dispatch_async(dispatch_get_main_queue(), ^{
            UIImage* latest = nil;
            {
                std::lock_guard<std::mutex> lk(g_presMu);
                latest = g_pendingImage;
                g_pendingPosted = false;
            }
            UIImageView* iv = g_imageView;
            if (iv && latest) iv.image = latest;
        });
    }
}

// ---------------- 游戏线程：EAGL 上下文 + 离屏 FBO + 原版 main ----------------
static const int kWinW = 1280, kWinH = 720;
static const int kFboW = 1024, kFboH = 576;   // 0.8x 渲染分辨率：大幅降低每帧读回/上传开销，画质几乎无差
static std::string g_docsDir;

static void copyDirIfMissing(NSString* from, NSString* to) {
    NSFileManager* fm = [NSFileManager defaultManager];
    if (![fm fileExistsAtPath:from]) return;
    [fm createDirectoryAtPath:to withIntermediateDirectories:YES attributes:nil error:nil];
    NSArray* items = [fm contentsOfDirectoryAtPath:from error:nil];
    for (NSString* name in items) {
        NSString* s = [from stringByAppendingPathComponent:name];
        NSString* d = [to stringByAppendingPathComponent:name];
        if (![fm fileExistsAtPath:d]) {
            NSError* err = nil;
            [fm copyItemAtPath:s toPath:d error:&err];
        }
    }
}

static void* gameThread(void* arg) {
    (void)arg;
    @autoreleasepool {
        iosShellLog("=== game thread start ===");
        // 工作目录切到 Documents（可写），并拷贝包内示例资产
        NSString* docs = [NSString stringWithUTF8String:g_docsDir.c_str()];
        NSFileManager* fm = [NSFileManager defaultManager];
        [fm createDirectoryAtPath:docs withIntermediateDirectories:YES attributes:nil error:nil];
        NSString* bres = NSBundle.mainBundle.resourcePath;
        copyDirIfMissing([bres stringByAppendingPathComponent:@"assets/skins"],
                         [docs stringByAppendingPathComponent:@"assets/skins"]);
        copyDirIfMissing([bres stringByAppendingPathComponent:@"examples"],
                         [docs stringByAppendingPathComponent:@"examples"]);
        if (chdir(g_docsDir.c_str()) != 0) iosShellLog("chdir Documents failed");

        EAGLContext* ctx = [[EAGLContext alloc] initWithAPI:((EAGLRenderingAPI)3)];
        if (!ctx) { iosShellLog("EAGLContext create failed"); return nullptr; }
        if (![EAGLContext setCurrentContext:ctx]) { iosShellLog("setCurrentContext failed"); return nullptr; }

        GLuint fbo = 0, tex = 0, dep = 0;
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kFboW, kFboH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        glGenRenderbuffers(1, &dep);
        glBindRenderbuffer(GL_RENDERBUFFER, dep);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, kFboW, kFboH);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, dep);
        GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        iosShellLogf("fbo=%u status=0x%x gl=%s", fbo, (unsigned)st,
                     (const char*)glGetString(GL_VERSION));
        if (st != GL_FRAMEBUFFER_COMPLETE) { iosShellLog("FBO incomplete"); return nullptr; }

        // 绑定好后不再切回 0：渲染器所有绘制与读回都在该 FBO 上进行
        iosShimSetFboSize(kFboW, kFboH);
        int ret = mytm_desktop_main(0, nullptr);
        iosShellLogf("desktop main exited ret=%d", ret);
        (void)ret;
        (void)ctx;
    }
    return nullptr;
}

// ---------------- 触屏容器视图 ----------------
@interface MyTMTouchView : UIView
@end
@implementation MyTMTouchView {
    std::map<uintptr_t, CGPoint> _pts;
    BOOL _scrollMode;
    CGFloat _lastScrollY;
}
- (void)layoutSubviews {
    [super layoutSubviews];
    g_rootView = self;
}

// 把视图坐标换算到 1280x720 逻辑坐标（按 aspectFit 后的显示区域）
static void toLogical(UIView* view, CGPoint p, float* ox, float* oy) {
    CGFloat bw = view.bounds.size.width, bh = view.bounds.size.height;
    if (bw < 1) bw = 1;
    if (bh < 1) bh = 1;
    CGFloat sw = bw / kWinW, sh = bh / kWinH;
    CGFloat scale = sw < sh ? sw : sh;   // aspectFit
    CGFloat dw = kWinW * scale, dh = kWinH * scale;
    CGFloat ox0 = (bw - dw) * 0.5, oy0 = (bh - dh) * 0.5;
    float x = (float)((p.x - ox0) / scale);
    float y = (float)((p.y - oy0) / scale);
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > kWinW - 1) x = kWinW - 1;
    if (y > kWinH - 1) y = kWinH - 1;
    *ox = x;
    *oy = y;
}

- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    NSUInteger count = event.allTouches.count;
    if (count >= 2 && !_scrollMode) {
        // 进入双指滚动：先把已按下的单指松开
        _scrollMode = YES;
        for (auto& kv : _pts) iosInputTouchUp((int)kv.first, 0, 0);
        _pts.clear();
    }
    if (_scrollMode) {
        for (UITouch* t in touches) _pts[(uintptr_t)(__bridge void*)t] = [t locationInView:self];
        if (event.allTouches.count >= 1) {
            UITouch* any = [touches anyObject];
            _lastScrollY = [any locationInView:self].y;
        }
        return;
    }
    for (UITouch* t in touches) {
        CGPoint p = [t locationInView:self];
        float x, y;
        toLogical(self, p, &x, &y);
        int tid = (int)(((uintptr_t)(__bridge void*)t) & 0x7fffffff);
        _pts[(uintptr_t)(__bridge void*)t] = p;
        iosInputTouchDown(tid, x, y);
    }
}
- (void)touchesMoved:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    if (_scrollMode) {
        // 双指平均位移 → 滚轮
        CGFloat sum = 0;
        int n = 0;
        for (UITouch* t in event.allTouches) {
            auto it = _pts.find((uintptr_t)(__bridge void*)t);
            if (it == _pts.end()) continue;
            CGPoint p = [t locationInView:self];
            sum += p.y - it->second.y;
            it->second = p;
            ++n;
        }
        if (n > 0) iosInputScroll(-(double)(sum / n) * 0.35);
        return;
    }
    for (UITouch* t in touches) {
        CGPoint p = [t locationInView:self];
        float x, y;
        toLogical(self, p, &x, &y);
        int tid = (int)(((uintptr_t)(__bridge void*)t) & 0x7fffffff);
        _pts[(uintptr_t)(__bridge void*)t] = p;
        iosInputTouchMove(tid, x, y);
    }
}
- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    for (UITouch* t in touches) {
        uintptr_t k = (uintptr_t)(__bridge void*)t;
        _pts.erase(k);
        if (!_scrollMode) {
            CGPoint p = [t locationInView:self];
            float x, y;
            toLogical(self, p, &x, &y);
            int tid = (int)(k & 0x7fffffff);
            iosInputTouchUp(tid, x, y);
        }
    }
    if (event.allTouches.count == 0) _scrollMode = NO;
}
- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    [self touchesEnded:touches withEvent:event];
}
@end

// 只让 hud 里的按钮接收触摸，空白区域穿透给触屏层（摇杆/视角）
@interface MyTMPassView : UIView
@end
@implementation MyTMPassView
- (UIView*)hitTest:(CGPoint)point withEvent:(UIEvent*)event {
    UIView* v = [super hitTest:point withEvent:event];
    return v == self ? nil : v;
}
@end

// ---------------- 屏幕按键（游戏内 HUD） ----------------
@interface MyTMKeyButton : UIButton
@property (nonatomic, assign) int glfwKey;
@property (nonatomic, assign) BOOL holdMode;
@end
@implementation MyTMKeyButton
@end

@interface MyTMRootViewController : UIViewController <UITextFieldDelegate>
@property (nonatomic, strong) MyTMTouchView* touchView;
@property (nonatomic, strong) UIImageView* imageView;
@property (nonatomic, strong) UIView* hudView;
@property (nonatomic, strong) UITextField* textField;
@property (nonatomic, strong) UIButton* keyboardBtn;
@property (nonatomic, assign) BOOL started;
@end

@implementation MyTMRootViewController

- (void)viewDidLoad {
    [super viewDidLoad];
    self.view.backgroundColor = [UIColor blackColor];
    g_rootVC = self;
    MyTMTouchView* tv = [[MyTMTouchView alloc] initWithFrame:self.view.bounds];
    tv.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    tv.multipleTouchEnabled = YES;
    tv.backgroundColor = [UIColor blackColor];
    [self.view addSubview:tv];
    self.touchView = tv;

    UIImageView* iv = [[UIImageView alloc] initWithFrame:tv.bounds];
    iv.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    iv.contentMode = UIViewContentModeScaleAspectFit;
    iv.backgroundColor = [UIColor blackColor];
    iv.userInteractionEnabled = NO;
    [self.view addSubview:iv];
    self.imageView = iv;
    g_imageView = iv;

    // 隐藏输入框：用于聊天/输入种子等文本输入
    UITextField* tf = [[UITextField alloc] initWithFrame:CGRectMake(-500, -80, 320, 40)];
    tf.delegate = self;
    tf.autocorrectionType = UITextAutocorrectionTypeNo;
    tf.autocapitalizationType = UITextAutocapitalizationTypeNone;
    tf.returnKeyType = UIReturnKeySend;
    [self.view addSubview:tf];
    self.textField = tf;
    g_textField = tf;

    // 游戏内 HUD 按键层（鼠标锁定模式下显示）
    MyTMPassView* hud = [[MyTMPassView alloc] initWithFrame:self.view.bounds];
    hud.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    hud.backgroundColor = [UIColor clearColor];
    hud.hidden = YES;
    hud.userInteractionEnabled = YES;
    [self.view addSubview:hud];
    self.hudView = hud;
    g_hudView = hud;

    // 键盘开关（常显，小按钮）
    UIButton* kb = [UIButton buttonWithType:UIButtonTypeSystem];
    [kb setTitle:@"⌨" forState:UIControlStateNormal];
    [kb setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
    kb.titleLabel.font = [UIFont systemFontOfSize:20];
    kb.backgroundColor = [UIColor colorWithWhite:0.1 alpha:0.55];
    kb.layer.cornerRadius = 8;
    [kb addTarget:self action:@selector(toggleKeyboard) forControlEvents:UIControlEventTouchUpInside];
    [self.view addSubview:kb];
    self.keyboardBtn = kb;

    [NSTimer scheduledTimerWithTimeInterval:0.25 target:self selector:@selector(pollState) userInfo:nil repeats:YES];
}

- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    CGRect b = self.view.bounds;
    self.touchView.frame = b;
    self.imageView.frame = b;
    self.hudView.frame = b;
    self.keyboardBtn.frame = CGRectMake(b.size.width - 54, 10, 44, 36);
    [self layoutHud];
}

- (void)layoutHud {
    CGRect b = self.hudView.bounds;
    CGFloat W = b.size.width, H = b.size.height;
    // 右下角功能键（两行）
    CGFloat bw = 62, bh = 46, gap = 8;
    CGFloat right = W - 14;
    CGFloat bottom = H - 14;
    // 第一行（靠上）
    NSArray* row1 = @[@[@"跳", @(32), @"hold"], @[@"视角", @(294), @"tap"], @[@"模式", @(70), @"tap"], @[@"快捷栏", @(-1), @"scroll"]];
    NSArray* row2 = @[@[@"背包", @(69), @"tap"], @[@"吃", @(81), @"tap"], @[@"聊天", @(84), @"tapkb"], @[@"语音", @(86), @"hold"]];
    NSInteger tag = 100;
    for (int r = 0; r < 2; ++r) {
        NSArray* row = r == 0 ? row1 : row2;
        for (int i = (int)row.count - 1; i >= 0; --i) {
            NSArray* spec = row[i];
            CGFloat x = right - (CGFloat)((int)row.count - i) * bw - (CGFloat)((int)row.count - 1 - i) * gap;
            CGFloat y = r == 0 ? bottom - bh * 2 - gap : bottom - bh;
            MyTMKeyButton* btn = [[MyTMKeyButton alloc] initWithFrame:CGRectMake(x, y, bw, bh)];
            btn.tag = tag++;
            [btn setTitle:spec[0] forState:UIControlStateNormal];
            [btn setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
            btn.titleLabel.font = [UIFont boldSystemFontOfSize:15];
            btn.backgroundColor = [UIColor colorWithWhite:0.08 alpha:0.5];
            btn.layer.cornerRadius = 10;
            btn.layer.borderWidth = 1;
            btn.layer.borderColor = [UIColor colorWithWhite:1 alpha:0.35].CGColor;
            int key = [spec[1] intValue];
            if ([spec[2] isEqualToString:@"hold"]) {
                btn.glfwKey = key;
                btn.holdMode = YES;
                [btn addTarget:self action:@selector(btnDown:) forControlEvents:UIControlEventTouchDown];
                [btn addTarget:self action:@selector(btnUp:) forControlEvents:UIControlEventTouchUpInside | UIControlEventTouchUpOutside | UIControlEventTouchCancel];
            } else if ([spec[2] isEqualToString:@"scroll"]) {
                btn.glfwKey = -2;
                [btn addTarget:self action:@selector(btnScroll:) forControlEvents:UIControlEventTouchUpInside];
            } else if ([spec[2] isEqualToString:@"tapkb"]) {
                btn.glfwKey = key;
                [btn addTarget:self action:@selector(btnTapKeyboard:) forControlEvents:UIControlEventTouchUpInside];
            } else {
                btn.glfwKey = key;
                [btn addTarget:self action:@selector(btnTap:) forControlEvents:UIControlEventTouchUpInside];
            }
            [self.hudView addSubview:btn];
        }
    }
    // 左上角 ESC 暂停
    MyTMKeyButton* esc = [[MyTMKeyButton alloc] initWithFrame:CGRectMake(14, 10, 78, 40)];
    esc.glfwKey = 256;
    [esc setTitle:@"暂停" forState:UIControlStateNormal];
    [esc setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
    esc.titleLabel.font = [UIFont boldSystemFontOfSize:15];
    esc.backgroundColor = [UIColor colorWithWhite:0.08 alpha:0.5];
    esc.layer.cornerRadius = 10;
    esc.layer.borderWidth = 1;
    esc.layer.borderColor = [UIColor colorWithWhite:1 alpha:0.35].CGColor;
    [esc addTarget:self action:@selector(btnTap:) forControlEvents:UIControlEventTouchUpInside];
    [self.hudView addSubview:esc];
    // 左下角摇杆提示圈（不拦截触摸）
    UIView* ring = [[UIView alloc] initWithFrame:CGRectMake(36, H - 36 - 110, 110, 110)];
    ring.userInteractionEnabled = NO;
    ring.layer.cornerRadius = 55;
    ring.layer.borderWidth = 2;
    ring.layer.borderColor = [UIColor colorWithWhite:1 alpha:0.25].CGColor;
    UIView* dot = [[UIView alloc] initWithFrame:CGRectMake(35, 35, 40, 40)];
    dot.layer.cornerRadius = 20;
    dot.backgroundColor = [UIColor colorWithWhite:1 alpha:0.16];
    [ring addSubview:dot];
    [self.hudView addSubview:ring];
}

- (void)btnDown:(MyTMKeyButton*)b { iosInputPressKey(b.glfwKey, 1); }
- (void)btnUp:(MyTMKeyButton*)b { iosInputPressKey(b.glfwKey, 0); }
- (void)btnTap:(MyTMKeyButton*)b { iosInputTapKey(b.glfwKey); }
- (void)btnScroll:(MyTMKeyButton*)b { iosInputScroll(-1.0); }
- (void)btnTapKeyboard:(MyTMKeyButton*)b {
    iosInputTapKey(b.glfwKey);
    [self.textField becomeFirstResponder];
}
- (void)toggleKeyboard {
    if ([self.textField isFirstResponder]) [self.textField resignFirstResponder];
    else [self.textField becomeFirstResponder];
}

- (void)pollState {
    if (self.hudView) {
        BOOL want = iosInputCursorDisabled() ? YES : NO;
        if (self.hudView.hidden == want) self.hudView.hidden = !want;
    }
}

- (BOOL)textField:(UITextField*)textField shouldChangeCharactersInRange:(NSRange)range replacementString:(NSString*)string {
    if (string.length > 0) {
        iosInputInjectText(string.UTF8String);
    } else if (range.length > 0) {
        // 退格：注入 DEL 字符（原版聊天/输入框按字符处理）
        iosInputInjectText("\b");
    }
    return NO;
}
- (BOOL)textFieldShouldReturn:(UITextField*)textField {
    iosInputTapKey(257);   // ENTER
    return YES;
}

- (void)viewDidAppear:(BOOL)animated {
    [super viewDidAppear:animated];
    [UIApplication sharedApplication].idleTimerDisabled = YES;
    if (!self.started) {
        self.started = YES;
        pthread_t th;
        pthread_create(&th, nullptr, gameThread, nullptr);
        pthread_detach(th);
    }
}
- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return UIInterfaceOrientationMaskLandscape; }
- (BOOL)prefersStatusBarHidden { return YES; }
@end

// ---------------- 应用 / 场景代理 ----------------
@interface MyTMSceneDelegate : UIResponder <UIWindowSceneDelegate>
@property (nonatomic, strong) UIWindow* window;
@end
@implementation MyTMSceneDelegate
- (void)scene:(UIScene*)scene willConnectToSession:(UISceneSession*)session
      options:(UISceneConnectionOptions*)connectionOptions {
    if (![scene isKindOfClass:[UIWindowScene class]]) return;
    static bool s_sceneCreated = false;
    if (s_sceneCreated) return;
    s_sceneCreated = true;
    UIWindowScene* ws = (UIWindowScene*)scene;
    self.window = [[UIWindow alloc] initWithWindowScene:ws];
    self.window.frame = ws.coordinateSpace.bounds;
    self.window.backgroundColor = [UIColor blackColor];
    self.window.rootViewController = [MyTMRootViewController new];
    [self.window makeKeyAndVisible];
}
@end

@interface MyTMAppDelegate : UIResponder <UIApplicationDelegate>
@end
@implementation MyTMAppDelegate
- (BOOL)application:(UIApplication*)application didFinishLaunchingWithOptions:(NSDictionary*)launchOptions {
    // 初始化日志文件路径并清空旧日志
    NSArray* dirs = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
    if (dirs.count > 0) {
        g_docsDir = [dirs[0] UTF8String];
        g_logPath = [[dirs[0] stringByAppendingPathComponent:@"mytm_boot.log"] UTF8String];
        [[NSFileManager defaultManager] removeItemAtPath:[NSString stringWithUTF8String:g_logPath.c_str()] error:nil];
        iosShellLog("=== MyTM iOS (desktop main.cpp) launch ===");
    }
    return YES;
}
- (UIInterfaceOrientationMask)application:(UIApplication*)application
    supportedInterfaceOrientationsForWindow:(UIWindow*)window {
    return UIInterfaceOrientationMaskLandscape;
}
- (void)applicationDidEnterBackground:(UIApplication*)application {
    iosInputTapKey(256);   // 切后台时发 ESC，游戏内即暂停
}
@end

int main(int argc, char* argv[]) {
    @autoreleasepool {
        return UIApplicationMain(argc, argv, nil, NSStringFromClass([MyTMAppDelegate class]));
    }
}