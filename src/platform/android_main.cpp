// Android 平台壳：NativeActivity + EGL + GLES3 + 多点触控 + 输入法文本 + OpenSL ES 音频输出
// 玩法与界面全部在跨平台核心 MobileGame（src/platform/mobile_game.*）中，与桌面端保持一致。
#include <android_native_app_glue.h>
#include <jni.h>
#include <android/log.h>
#include <android/keycodes.h>
#include <android/input.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <SLES/OpenSLES.h>
#include <SLES/OpenSLES_Android.h>

#include <chrono>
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

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "MyTM", __VA_ARGS__)
namespace Bk = mytm::Bk;

namespace {

// ---------- 全局状态 ----------
android_app* g_app = nullptr;
Renderer g_renderer;
MobileGame g_game;
EGLDisplay g_dpy = EGL_NO_DISPLAY;
EGLSurface g_srf = EGL_NO_SURFACE;
EGLContext g_ctx = EGL_NO_CONTEXT;
bool g_glReady = false;

// 文本输入（聊天自定义 / 加入房间地址）
int g_textMode = 0;        // 0 无，1 聊天，2 加入房间地址
std::string g_textBuf;

// ---------- OpenSL ES 音频输出（统一重采样到 22050 Hz） ----------
const int kAudioRate = 22050;

SLObjectItf g_slEngineObj = nullptr;
SLEngineItf g_slEngine = nullptr;
SLObjectItf g_slMixObj = nullptr;
SLObjectItf g_slPlayerObj = nullptr;
SLPlayItf g_slPlay = nullptr;
SLAndroidSimpleBufferQueueItf g_slQueue = nullptr;

std::mutex g_audioMu;
std::deque<int16_t*> g_audioPool;

void slQueueCb(SLAndroidSimpleBufferQueueItf, void*) {
    int16_t* done = nullptr;
    {
        std::lock_guard<std::mutex> lk(g_audioMu);
        if (!g_audioPool.empty()) {
            done = g_audioPool.front();
            g_audioPool.pop_front();
        }
    }
    delete[] done;
}

bool initAudioOutput() {
    if (g_slQueue) return true;
    if (slCreateEngine(&g_slEngineObj, 0, nullptr, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) return false;
    if ((*g_slEngineObj)->Realize(g_slEngineObj, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) return false;
    if ((*g_slEngineObj)->GetInterface(g_slEngineObj, SL_IID_ENGINE, &g_slEngine) != SL_RESULT_SUCCESS) return false;
    if ((*g_slEngine)->CreateOutputMix(g_slEngine, &g_slMixObj, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) return false;
    if ((*g_slMixObj)->Realize(g_slMixObj, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) return false;

    SLDataLocator_AndroidSimpleBufferQueue locBufq = {SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE, 4};
    SLDataFormat_PCM fmt = {SL_DATAFORMAT_PCM, 1, SL_SAMPLINGRATE_22_05,
                            SL_PCMSAMPLEFORMAT_FIXED_16, SL_PCMSAMPLEFORMAT_FIXED_16,
                            SL_SPEAKER_FRONT_CENTER, SL_BYTEORDER_LITTLEENDIAN};
    SLDataSource src = {&locBufq, &fmt};
    SLDataLocator_OutputMix locMix = {SL_DATALOCATOR_OUTPUTMIX, g_slMixObj};
    SLDataSink sink = {&locMix, nullptr};
    const SLInterfaceID ids[1] = {SL_IID_ANDROIDSIMPLEBUFFERQUEUE};
    const SLboolean req[1] = {SL_BOOLEAN_TRUE};
    if ((*g_slEngine)->CreateAudioPlayer(g_slEngine, &g_slPlayerObj, &src, &sink, 1, ids, req) != SL_RESULT_SUCCESS)
        return false;
    if ((*g_slPlayerObj)->Realize(g_slPlayerObj, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) return false;
    if ((*g_slPlayerObj)->GetInterface(g_slPlayerObj, SL_IID_PLAY, &g_slPlay) != SL_RESULT_SUCCESS) return false;
    if ((*g_slPlayerObj)->GetInterface(g_slPlayerObj, SL_IID_ANDROIDSIMPLEBUFFERQUEUE, &g_slQueue) != SL_RESULT_SUCCESS)
        return false;
    (*g_slQueue)->RegisterCallback(g_slQueue, slQueueCb, nullptr);
    (*g_slPlay)->SetPlayState(g_slPlay, SL_PLAYSTATE_PLAYING);
    LOGI("OpenSL ES audio ready");
    return true;
}

void shutdownAudioOutput() {
    if (g_slPlayerObj) { (*g_slPlayerObj)->Destroy(g_slPlayerObj); g_slPlayerObj = nullptr; }
    if (g_slMixObj) { (*g_slMixObj)->Destroy(g_slMixObj); g_slMixObj = nullptr; }
    if (g_slEngineObj) { (*g_slEngineObj)->Destroy(g_slEngineObj); g_slEngineObj = nullptr; }
    g_slEngine = nullptr;
    g_slPlay = nullptr;
    g_slQueue = nullptr;
    std::lock_guard<std::mutex> lk(g_audioMu);
    while (!g_audioPool.empty()) { delete[] g_audioPool.front(); g_audioPool.pop_front(); }
}

std::vector<int16_t> resampleTo(int16_t const* data, size_t frames, int rate, int outRate) {
    std::vector<int16_t> out;
    if (!data || frames == 0) return out;
    if (rate <= 0 || rate == outRate) { out.assign(data, data + frames); return out; }
    size_t n = (size_t)((double)frames * outRate / rate);
    if (n == 0) return out;
    out.resize(n);
    for (size_t i = 0; i < n; ++i) {
        double src = (double)i * rate / outRate;
        size_t i0 = (size_t)src;
        if (i0 >= frames) i0 = frames - 1;
        float f = (float)(src - (double)i0);
        size_t i1 = i0 + 1 < frames ? i0 + 1 : i0;
        out[i] = (int16_t)((float)data[i0] * (1.0f - f) + (float)data[i1] * f);
    }
    return out;
}

void androidAudioSink(const int16_t* data, size_t frames, int rate) {
    if (!g_slQueue || !data || frames == 0) return;
    std::vector<int16_t> pcm = resampleTo(data, frames, rate > 0 ? rate : kAudioRate, kAudioRate);
    if (pcm.empty()) return;
    int16_t* buf = new int16_t[pcm.size()];
    std::memcpy(buf, pcm.data(), pcm.size() * sizeof(int16_t));
    std::lock_guard<std::mutex> lk(g_audioMu);
    if (g_audioPool.size() >= 4) {   // 队列满则丢弃新片段，避免释放正在播放的缓冲
        delete[] buf;
        return;
    }
    g_audioPool.push_back(buf);
    if ((*g_slQueue)->Enqueue(g_slQueue, buf, (SLuint32)(pcm.size() * sizeof(int16_t))) != SL_RESULT_SUCCESS) {
        g_audioPool.pop_back();
        delete[] buf;
    }
}

// ---------- EGL ----------
bool initEgl(ANativeWindow* win) {
    g_dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (g_dpy == EGL_NO_DISPLAY) return false;
    if (!eglInitialize(g_dpy, nullptr, nullptr)) { g_dpy = EGL_NO_DISPLAY; return false; }
    const EGLint cfgAttr[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8,
                              EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
    EGLConfig cfg;
    EGLint n = 0;
    if (!eglChooseConfig(g_dpy, cfgAttr, &cfg, 1, &n) || n < 1) return false;
    g_srf = eglCreateWindowSurface(g_dpy, cfg, win, nullptr);
    if (g_srf == EGL_NO_SURFACE) return false;
    const EGLint ctxAttr[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    g_ctx = eglCreateContext(g_dpy, cfg, EGL_NO_CONTEXT, ctxAttr);
    if (g_ctx == EGL_NO_CONTEXT) return false;
    if (!eglMakeCurrent(g_dpy, g_srf, g_srf, g_ctx)) return false;
    return true;
}

void closeEgl() {
    if (g_dpy != EGL_NO_DISPLAY) {
        eglMakeCurrent(g_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (g_srf != EGL_NO_SURFACE) { eglDestroySurface(g_dpy, g_srf); g_srf = EGL_NO_SURFACE; }
        if (g_ctx != EGL_NO_CONTEXT) { eglDestroyContext(g_dpy, g_ctx); g_ctx = EGL_NO_CONTEXT; }
        eglTerminate(g_dpy);
        g_dpy = EGL_NO_DISPLAY;
    }
}

// ---------- 文本输入条（平台层叠加绘制） ----------
void drawTextBar() {
    if (!g_textMode) return;
    float s = g_renderer.height / 720.0f;
    if (s <= 0.0f) return;
    g_renderer.uiBegin();
    Bk::rect(g_renderer, 0, 0, (float)g_renderer.width, 108.0f * s, Bk::Border, 0.88f);
    Bk::rect(g_renderer, 0, 108.0f * s, (float)g_renderer.width, 2.0f * s, Bk::Green, 0.9f);
    std::string line = (g_textMode == 1 ? "聊天输入: " : "加入房间地址: ") + g_textBuf + "_";
    Bk::text(g_renderer, 20.0f * s, 14.0f * s, 2.2f * s, line, Bk::White);
    Bk::text(g_renderer, 20.0f * s, 72.0f * s, 1.5f * s, "回车确认 · 退格删除 · ESC 取消（中文请使用快捷短语）", Bk::Gold);
    g_renderer.uiEnd();
}

void startTextInput(int mode) {
    g_textMode = mode;
    g_textBuf.clear();
    if (g_app && g_app->activity)
        ANativeActivity_showSoftInput(g_app->activity, ANATIVEACTIVITY_SHOW_SOFT_INPUT_FORCED);
}

void endTextInput() {
    g_textMode = 0;
    g_textBuf.clear();
    if (g_app && g_app->activity)
        ANativeActivity_hideSoftInput(g_app->activity, 0);
}

// ---------- 输入事件 ----------
int32_t handleTouch(AInputEvent* ev) {
    int action = AMotionEvent_getAction(ev);
    int type = action & AMOTION_EVENT_ACTION_MASK;
    int idx = (action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
    if (g_textMode) return 1;   // 输入法弹出时不响应场景触摸

    if (type == AMOTION_EVENT_ACTION_MOVE) {
        size_t n = AMotionEvent_getPointerCount(ev);
        for (size_t i = 0; i < n; ++i)
            g_game.touch(AMotionEvent_getPointerId(ev, i), 1,
                         AMotionEvent_getX(ev, i), AMotionEvent_getY(ev, i));
        return 1;
    }
    if (type == AMOTION_EVENT_ACTION_DOWN || type == AMOTION_EVENT_ACTION_POINTER_DOWN) {
        g_game.touch(AMotionEvent_getPointerId(ev, (size_t)idx), 0,
                     AMotionEvent_getX(ev, (size_t)idx), AMotionEvent_getY(ev, (size_t)idx));
        return 1;
    }
    if (type == AMOTION_EVENT_ACTION_UP || type == AMOTION_EVENT_ACTION_POINTER_UP) {
        g_game.touch(AMotionEvent_getPointerId(ev, (size_t)idx), 2,
                     AMotionEvent_getX(ev, (size_t)idx), AMotionEvent_getY(ev, (size_t)idx));
        return 1;
    }
    if (type == AMOTION_EVENT_ACTION_CANCEL) {
        size_t n = AMotionEvent_getPointerCount(ev);
        for (size_t i = 0; i < n; ++i)
            g_game.touch(AMotionEvent_getPointerId(ev, i), 2,
                         AMotionEvent_getX(ev, i), AMotionEvent_getY(ev, i));
        return 1;
    }
    return 1;
}

static int keyCodeToAscii(int code) {
    if (code >= AKEYCODE_A && code <= AKEYCODE_Z) return 'a' + (code - AKEYCODE_A);
    if (code >= AKEYCODE_0 && code <= AKEYCODE_9) return '0' + (code - AKEYCODE_0);
    if (code == AKEYCODE_SPACE) return ' ';
    if (code == AKEYCODE_PERIOD) return '.';
    if (code == AKEYCODE_COMMA) return ',';
    if (code == AKEYCODE_MINUS) return '-';
    if (code == AKEYCODE_UNDERLINE) return '_';
    if (code == AKEYCODE_SLASH) return '/';
    if (code == AKEYCODE_COLON) return ':';
    if (code == AKEYCODE_AT) return '@';
    return 0;
}

int32_t handleKey(android_app* app, AInputEvent* ev) {
    if (AKeyEvent_getAction(ev) != AKEY_EVENT_ACTION_DOWN) return 0;
    int code = AKeyEvent_getKeyCode(ev);
    if (g_textMode) {
        if (code == AKEYCODE_ENTER || code == AKEYCODE_DPAD_CENTER) {
            std::string text = g_textBuf;
            int mode = g_textMode;
            endTextInput();
            if (mode == 1) g_game.submitChat(text);
            else g_game.requestJoin(text);
        } else if (code == AKEYCODE_DEL) {
            mytm::popUtf8(g_textBuf);
        } else if (code == AKEYCODE_BACK || code == AKEYCODE_ESCAPE) {
            endTextInput();
        } else {
            int uc = keyCodeToAscii(code);
            if (uc >= 32 && g_textBuf.size() < 120) mytm::appendUtf8(g_textBuf, (unsigned)uc);
        }
        return 1;
    }
    if (code == AKEYCODE_BACK || code == AKEYCODE_ESCAPE) {
        if (g_game.state() == 0) {
            if (app && app->activity) ANativeActivity_finish(app->activity);
        } else {
            g_game.togglePause();   // 游戏中 → 暂停；暂停 → 继续
        }
        return 1;
    }
    return 0;
}

int32_t onInputEvent(android_app* app, AInputEvent* ev) {
    int t = AInputEvent_getType(ev);
    if (t == AINPUT_EVENT_TYPE_MOTION) return handleTouch(ev);
    if (t == AINPUT_EVENT_TYPE_KEY) return handleKey(app, ev);
    return 0;
}


// ---------- OLKM 登录：JNI 打开系统浏览器 + HttpURLConnection ----------
static JNIEnv* jniAttach() {
    if (!g_app || !g_app->activity || !g_app->activity->vm) return nullptr;
    JNIEnv* env = nullptr;
    JavaVM* vm = g_app->activity->vm;
    jint r = vm->GetEnv((void**)&env, JNI_VERSION_1_6);
    if (r == JNI_EDETACHED) {
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return nullptr;
    }
    return env;
}

static void androidOpenUrl(const std::string& url) {
    JNIEnv* env = jniAttach();
    if (!env || !g_app->activity->clazz) return;
    jobject activity = g_app->activity->clazz;
    jclass uriCls = env->FindClass("android/net/Uri");
    if (!uriCls) { env->ExceptionClear(); return; }
    jmethodID parse = env->GetStaticMethodID(uriCls, "parse", "(Ljava/lang/String;)Landroid/net/Uri;");
    jstring jurl = env->NewStringUTF(url.c_str());
    jobject uri = env->CallStaticObjectMethod(uriCls, parse, jurl);
    jclass intentCls = env->FindClass("android/content/Intent");
    jmethodID ctor = env->GetMethodID(intentCls, "<init>", "(Ljava/lang/String;Landroid/net/Uri;)V");
    jstring action = env->NewStringUTF("android.intent.action.VIEW");
    jobject intent = env->NewObject(intentCls, ctor, action, uri);
    jmethodID addFlags = env->GetMethodID(intentCls, "addFlags", "(I)Landroid/content/Intent;");
    env->CallObjectMethod(intent, addFlags, (jint)0x10000000);   // FLAG_ACTIVITY_NEW_TASK
    jclass actCls = env->GetObjectClass(activity);
    jmethodID getAppCtx = env->GetMethodID(actCls, "getApplicationContext", "()Landroid/content/Context;");
    jobject ctx = env->CallObjectMethod(activity, getAppCtx);
    jclass ctxCls = env->GetObjectClass(ctx);
    jmethodID startActivity = env->GetMethodID(ctxCls, "startActivity", "(Landroid/content/Intent;)V");
    env->CallVoidMethod(ctx, startActivity, intent);
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(jurl); env->DeleteLocalRef(action);
    env->DeleteLocalRef(uri); env->DeleteLocalRef(intent); env->DeleteLocalRef(ctx);
}

static std::string androidHttpRequest(const std::string& method, const std::string& url,
                                      const std::string& headers, const std::string& body) {
    std::string result;
    JNIEnv* env = jniAttach();
    if (!env) return result;
    jclass urlCls = env->FindClass("java/net/URL");
    if (!urlCls) { env->ExceptionClear(); return result; }
    jmethodID urlCtor = env->GetMethodID(urlCls, "<init>", "(Ljava/lang/String;)V");
    jstring jurl = env->NewStringUTF(url.c_str());
    jobject urlObj = env->NewObject(urlCls, urlCtor, jurl);
    jmethodID openConn = env->GetMethodID(urlCls, "openConnection", "()Ljava/net/URLConnection;");
    jobject conn = env->CallObjectMethod(urlObj, openConn);
    if (!conn || env->ExceptionCheck()) { env->ExceptionClear(); return result; }
    jclass httpCls = env->FindClass("java/net/HttpURLConnection");
    jmethodID setMethod = env->GetMethodID(httpCls, "setRequestMethod", "(Ljava/lang/String;)V");
    env->CallVoidMethod(conn, setMethod, env->NewStringUTF(method.c_str()));
    jmethodID setTimeout = env->GetMethodID(httpCls, "setConnectTimeout", "(I)V");
    jmethodID setReadTimeout = env->GetMethodID(httpCls, "setReadTimeout", "(I)V");
    env->CallVoidMethod(conn, setTimeout, (jint)25000);
    env->CallVoidMethod(conn, setReadTimeout, (jint)25000);
    jmethodID setDoInput = env->GetMethodID(httpCls, "setDoInput", "(Z)V");
    jmethodID setDoOutput = env->GetMethodID(httpCls, "setDoOutput", "(Z)V");
    env->CallVoidMethod(conn, setDoInput, (jboolean)JNI_TRUE);
    if (!body.empty()) env->CallVoidMethod(conn, setDoOutput, (jboolean)JNI_TRUE);
    jmethodID setProp = env->GetMethodID(httpCls, "setRequestProperty",
                                         "(Ljava/lang/String;Ljava/lang/String;)V");
    if (!headers.empty()) {
        size_t pos = 0;
        while (pos <= headers.size()) {
            size_t nl = headers.find('\n', pos);
            std::string line = headers.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            size_t colon = line.find(':');
            if (colon != std::string::npos) {
                std::string k = line.substr(0, colon);
                std::string v = line.substr(colon + 1);
                while (!v.empty() && v.front() == ' ') v.erase(v.begin());
                jstring jk = env->NewStringUTF(k.c_str());
                jstring jv = env->NewStringUTF(v.c_str());
                env->CallVoidMethod(conn, setProp, jk, jv);
                env->DeleteLocalRef(jk); env->DeleteLocalRef(jv);
            }
            if (nl == std::string::npos) break;
            pos = nl + 1;
        }
    }
    if (!body.empty()) {
        jmethodID getOut = env->GetMethodID(httpCls, "getOutputStream", "()Ljava/io/OutputStream;");
        jobject os = env->CallObjectMethod(conn, getOut);
        if (os) {
            jclass osCls = env->FindClass("java/io/OutputStream");
            jmethodID writeM = env->GetMethodID(osCls, "write", "([B)V");
            jbyteArray arr = env->NewByteArray((jsize)body.size());
            env->SetByteArrayRegion(arr, 0, (jsize)body.size(), (const jbyte*)body.data());
            env->CallVoidMethod(os, writeM, arr);
            jmethodID flushM = env->GetMethodID(osCls, "flush", "()V");
            env->CallVoidMethod(os, flushM);
            jmethodID closeM = env->GetMethodID(osCls, "close", "()V");
            env->CallVoidMethod(os, closeM);
            env->DeleteLocalRef(arr); env->DeleteLocalRef(os);
        }
    }
    jmethodID getCode = env->GetMethodID(httpCls, "getResponseCode", "()I");
    jint code = env->CallIntMethod(conn, getCode);
    if (env->ExceptionCheck()) { env->ExceptionClear(); code = 0; }
    // 只看响应正文（错误响应也读 errorStream 以获得 error_description）
    jmethodID getIn = env->GetMethodID(httpCls, "getInputStream", "()Ljava/io/InputStream;");
    jmethodID getErr = env->GetMethodID(httpCls, "getErrorStream", "()Ljava/io/InputStream;");
    jobject is = nullptr;
    if (code >= 200 && code < 400) is = env->CallObjectMethod(conn, getIn);
    else is = env->CallObjectMethod(conn, getErr);
    if (env->ExceptionCheck()) { env->ExceptionClear(); is = nullptr; }
    if (is) {
        jclass isCls = env->FindClass("java/io/InputStream");
        jmethodID readM = env->GetMethodID(isCls, "read", "([B)I");
        jbyteArray buf = env->NewByteArray(4096);
        while (true) {
            jint n = env->CallIntMethod(is, readM, buf);
            if (n <= 0 || env->ExceptionCheck()) break;
            char tmp[4096];
            env->GetByteArrayRegion(buf, 0, n, (jbyte*)tmp);
            result.append(tmp, (size_t)n);
        }
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(buf);
        env->DeleteLocalRef(is);
    }
    jmethodID disconnect = env->GetMethodID(httpCls, "disconnect", "()V");
    env->CallVoidMethod(conn, disconnect);
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(jurl); env->DeleteLocalRef(urlObj); env->DeleteLocalRef(conn);
    return result;
}

// ---------- 生命周期 ----------
void onAppCmd(android_app* app, int32_t cmd) {
    switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            if (app->window && !g_glReady) {
                if (!initEgl(app->window)) { LOGI("EGL init failed"); return; }
                EGLint sw = 0, sh = 0;
                eglQuerySurface(g_dpy, g_srf, EGL_WIDTH, &sw);
                eglQuerySurface(g_dpy, g_srf, EGL_HEIGHT, &sh);
                g_renderer = Renderer();
                if (!g_renderer.init()) { LOGI("Renderer init failed"); return; }
                initAudioOutput();
                g_game.audio().setPcmSink(androidAudioSink);
                // OLKM 登录：系统浏览器 + 127.0.0.1:28962 回环回调 + HttpURLConnection
                g_game.setLoopbackLogin(true);
                g_game.account().openUrl = [](const std::string& url) { androidOpenUrl(url); };
                g_game.account().http = [](const std::string& method, const std::string& url,
                                           const std::string& headers, const std::string& body) -> std::string {
                    return androidHttpRequest(method, url, headers, body);
                };
                g_game.onRequestChatInput = []() { startTextInput(1); };
                g_game.onRequestJoinInput = []() { startTextInput(2); };
                g_game.onQuit = []() { if (g_app && g_app->activity) ANativeActivity_finish(g_app->activity); };
                g_game.resize(sw, sh);
                g_game.init(&g_renderer);
                g_glReady = true;
                LOGI("MyTM 移动端核心就绪 %dx%d", sw, sh);
            }
            break;
        case APP_CMD_TERM_WINDOW:
            if (g_glReady) {
                g_game.shutdown();
                g_glReady = false;
            }
            closeEgl();
            break;
        case APP_CMD_CONFIG_CHANGED:
            if (g_glReady && g_dpy != EGL_NO_DISPLAY && g_srf != EGL_NO_SURFACE) {
                EGLint sw = 0, sh = 0;
                eglQuerySurface(g_dpy, g_srf, EGL_WIDTH, &sw);
                eglQuerySurface(g_dpy, g_srf, EGL_HEIGHT, &sh);
                if (sw > 0 && sh > 0) g_game.resize(sw, sh);
            }
            break;
        case APP_CMD_PAUSE:
            if (g_glReady && g_game.state() == 1) g_game.togglePause();
            break;
        case APP_CMD_DESTROY:
            if (g_glReady) { g_game.shutdown(); g_glReady = false; }
            closeEgl();
            break;
        default:
            break;
    }
}

}  // namespace

void android_main(android_app* app) {
    app_dummy();
    g_app = app;
    app->userData = &g_game;
    app->onAppCmd = onAppCmd;
    app->onInputEvent = onInputEvent;

    auto last = std::chrono::steady_clock::now();
    while (!app->destroyRequested) {
        int events = 0;
        android_poll_source* source = nullptr;
        int timeout = g_glReady ? 0 : -1;
        int id = ALooper_pollOnce(timeout, nullptr, &events, (void**)&source);
        if (id >= 0 && source) source->process(app, source);
        if (app->destroyRequested) break;
        if (!g_glReady) continue;

        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        if (dt > 0.1f) dt = 0.1f;
        if (dt <= 0.0f) dt = 1.0f / 60.0f;

        g_game.tick(dt);
        g_game.render();
        if (g_textMode) drawTextBar();
        eglSwapBuffers(g_dpy, g_srf);
    }
    if (g_glReady) g_game.shutdown();
    closeEgl();
    shutdownAudioOutput();
}
