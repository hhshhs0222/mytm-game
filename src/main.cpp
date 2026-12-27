// MyTM v0.7：基岩风界面 / 画质四档 + 天空云日 / 背包与合成栏 / 工作台 / 工具与砍树 / 自定义皮肤导入
// 真实 3D 创建预览 / 生存·创造 / 多方块生物 / 建筑 / 模组(FHL·FD·FS·.MY·.MH) / 移动端共享核心
// 走路骨骼动画 / 聊天栏与麦克风 / 音效 / 局域网联机 / MOUSTACHE 工作室版权标识
#include "render/gl_common.h"
#ifdef __APPLE__
// 不直接包含 <mach-o/dyld.h>（其 mach-o/loader.h 的 struct section 会和 Bk::section 重名）
extern "C" int _NSGetExecutablePath(char* buf, uint32_t* bufsize);
#endif
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <filesystem>
#include <fstream>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#include "stb_image.h"

#include "core/world.h"
#include "core/player.h"
#include "core/camera.h"
#include "core/skin.h"
#include "core/raycast.h"
#include "core/block.h"
#include "core/mob.h"
#include "core/brand.h"
#include "core/account.h"
#include "platform/desktop_platform.h"
#if defined(MYTM_GLES) && defined(__APPLE__)
#include "platform/ios_desktop_platform.h"
#endif
#include "core/save.h"
#include "core/structure.h"
#include "core/gameplay.h"
#include "core/items.h"
#include "core/inventory.h"
#include "net/lan.h"
#include "mod/mod.h"
#include "audio/audio.h"
#include "render/renderer.h"
#include "render/ui.h"
#include "render/texture.h"
#include "render/item_draw.h"
namespace Bk = mytm::Bk;

using mytm::blockChineseName;
using mytm::blockHudColor;
using mytm::blockBreakTime;
using mytm::blockDropOf;
using mytm::raycastMob;
using mytm::appendUtf8;
using mytm::popUtf8;
using mytm::drawItemIcon;
using mytm::Inventory;
using mytm::ItemSlot;
using mytm::Recipe;

namespace fs = std::filesystem;

struct AnimPart {
    GpuMesh mesh;
    Vec3 pivot;
};

struct Latch {
    bool prev = false;
    bool edge(GLFWwindow* w, int key) {
        bool now = glfwGetKey(w, key) == GLFW_PRESS;
        bool e = now && !prev;
        prev = now;
        return e;
    }
};

struct Theme {
    float ar, ag, ab;   // 强调色
    float br, bg, bb;   // 辅色
};

// 鼠标可点击区域（由 UI 绘制填充，输入帧消费）
enum ClickAct {
    CA_None = 0,
    CA_Menu, CA_CreateTab, CA_CreateRow, CA_CreateToggle, CA_CreateGo, CA_CreateBack,
    CA_Pause, CA_SettingsRow, CA_SettingsToggle, CA_SavesRow, CA_SavesNew, CA_SavesPlay,
    CA_SavesDelete, CA_ModsRow, CA_ModsToggle, CA_LanHost, CA_LoaderRow, CA_LoaderSelect,
    CA_HudView, CA_HudChat, CA_HudMic, CA_TutorialPage, CA_Back,
    CA_HudInv, CA_InvSlot, CA_InvCraft, CA_InvGive, CA_InvClose, CA_InvDrop,
    CA_SkinRow, CA_SkinPick, CA_SkinList, CA_SkinDefault, CA_SkinNext, CA_MenuSkin,
    CA_GateLogin, CA_GateGuest,
};
struct ClickZone {
    float x, y, w, h;
    int act = CA_None;
    int arg = 0;
};

static void glfwErr(int c, const char* d) { std::printf("[glfw] %s\n", d); }
static float fovOf(int i) { static const float a[4] = {60, 70, 80, 90}; return a[i]; }
static const char* qualityName(int q) { static const char* n[4] = {"流畅", "均衡", "精细", "极致"}; return n[q]; }
// 画质档位 → 天空细节级别：0 纯渐变 1 云层 2 云层+日月星空 3 同 2（3D 另带阴影与调色）
static int skyDetail(int q) { return q <= 0 ? 0 : (q == 1 ? 1 : 2); }
static const char* modTypeName(mytm::ModType t) {
    switch (t) {
        case mytm::ModType::FD: return "FD";
        case mytm::ModType::FS: return "FS";
        case mytm::ModType::Both: return "FD+FS";
        default: return "—";
    }
}
static Mat4 pivotPose(const Vec3& p, const AnimPose& a) {
    Mat4 t1 = Mat4::translate(p);
    Mat4 t2 = Mat4::translate(Vec3(-p.x, -p.y, -p.z));
    Mat4 rot = Mat4::rotateX(a.rx) * Mat4::rotateY(a.ry) * Mat4::rotateZ(a.rz);
    return t1 * rot * t2;
}
static float textWidth(const std::string& s, float scale) {
    float w = 0;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x80) { w += 6.0f * scale; ++i; }
        else {
            w += 17.0f * std::max(1.0f, scale * 7.0f / 16.0f);
            i += (c & 0xE0) == 0xC0 ? 2 : ((c & 0xF0) == 0xE0 ? 3 : 4);
        }
    }
    return w;
}
static std::string clipText(const std::string& s, float maxPix, float scale) {
    float w = 0;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        size_t n = c < 0x80 ? 1 : ((c & 0xE0) == 0xC0 ? 2 : ((c & 0xF0) == 0xE0 ? 3 : 4));
        float cw = n == 1 ? 6.0f * scale : 17.0f * std::max(1.0f, scale * 7.0f / 16.0f);
        if (w + cw > maxPix) return s.substr(0, i) + "...";
        w += cw;
        i += n;
    }
    return s;
}
struct App {
    GLFWwindow* win = nullptr;
    Renderer r;
    World world{20261227u, true};
    Player player;
    Camera cam;
    Skin skin;
    std::vector<std::string> skinFiles;
    int skinIndex = 0;
    unsigned skinTex = 0, atlasTex = 0, mobTex = 0, pedestalTex = 0;
    GpuMesh pedestal;
    std::vector<AnimPart> playerParts;
    std::vector<AnimPart> mobParts;   // 兼容备用
    std::map<Species, std::vector<AnimPart>> mobMeshes;
    std::vector<GpuMesh> chunkMeshes;
    std::vector<Mob> mobs;
    std::vector<StructureSite> sites;
    std::map<std::string, unsigned> skinTextures;
    LanSession lan;
    mytm::AudioEngine audio;
    mytm::MicCapture mic;
    mytm::ModManager mods;
    mytm::ActiveRules rules;
    mytm::SaveInfo currentSave;
    std::vector<mytm::SaveInfo> saves;

    // 状态：0 主菜单 1 设置 2 游戏 3 联机 10 存档 11 创建世界 50 暂停菜单
    //       20 模组 21 模组详情 30 加载器 31 加载器详情 40 教程 41 文件选择
    int state = 0;
    // OLKM 登录与游客试玩（状态 60 = 登录入口）
    mytm::Account account;
    bool guestMode = false;
    double guestAccMs = 0.0;
    float guestFlushT = 0.0f;
    void uiGate();
    void checkAccount();
    void flushGuest();
    int quality = 2, fovIdx = 1, settingsSel = 0, lanSel = 0;
    bool raytrace = false;
    int menuSel = 0, saveSel = 0, createSel = 0, modSel = 0, loaderSel = 0;
    int pickerSel = 0, detailSel = 0, tutorialPage = 0, pauseSel = 0;
    std::string pickerExt = ".MY", pickerDir;
    std::vector<std::string> pickerFiles;

    // 创建世界：默认进「游戏」页，啥都不用改即可直接创建
    int createTab = 0, createRow = 0, createEditField = -1;
    std::string createName = "我的世界";
    std::string createSeedText = "20261227";
    unsigned createSeed = 20261227u;
    mytm::GameMode createMode = mytm::GameMode::Survival;
    int createDiff = 2;
    bool createNoMods = false;
    bool createCheats = false, createKeepInventory = false, createFly = false, createInstaBreak = false;
    bool createExpMobs = false, createExpStructures = false, createExpVoice = false, createExpLoader = false;
    bool createShowCoords = false, createMobSpawn = true, createStructSpawn = true;
    std::vector<std::string> createMods;
    // 真实游戏画面预览（创建世界页左上角 + 存档缩略图）
    World previewWorld{1, false};
    std::vector<GpuMesh> previewMeshes;
    std::vector<Mob> previewMobs;
    unsigned previewSeed = 0;
    bool previewBuilt = false, previewStruct = false, previewMobsOn = false, previewExp = false;
    std::map<std::string, unsigned> thumbTex;
    bool needPreview = true;
    std::vector<ClickZone> zones;
    float mx = 0, my = 0;
    bool clickDown = false, prevClickDown = false;
    std::string detailText;
    double netT = 0.0;
    std::string hudMsg;
    float hudMsgT = 0.0f;
    float timeOfDay = 0.30f;
    bool thirdPerson = false;
    int w = 1280, h = 720;
    float menuT = 0.0f;
    double lastX = 0, lastY = 0;
    bool haveMouse = false;
    bool demo = false;
    std::string demoDir;
    float walkPhase = 0.0f, walkAmp = 0.0f;
    double stepClock = 0.0;
    bool chatOpen = false;
    std::string chatBuf;
    std::vector<std::string> chatLog;
    bool micOn = false, voiceHeard = false;
    std::string voiceWho;
    float voiceFlash = 0.0f;
    float mobCryT = 6.0f;

    // 生存 / 创造玩法：通用物品栏（快捷栏 + 背包）、采集、放置、战斗、饥饿、合成
    static constexpr int HOTBAR = Inventory::HOTBAR;
    mytm::Inventory inv;
    int food = 3;                    // 食物（苹果）
    float hunger = 20.0f;            // 饱食度 0..20
    float regenT = 0.0f, hungerHurtT = 0.0f;
    float breakT = 0.0f;             // 当前挖掘进度
    int breakX = -1, breakY = -1, breakZ = -1;
    float mobRespawnT = 8.0f;
    int mobTarget = 16;
    int xp = 0;
    bool thumbMode = false;          // 抓缩略图时隐藏 HUD
    double scrollDelta = 0.0;
    // 背包与合成界面
    bool invOpen = false, invOpenTable = false;
    int heldId = -1, heldCount = 0;  // 鼠标拿起的物品堆
    int skinSel = 0;

    Latch kW, kS, kA, kD, kEnter, kEsc, kO, kR, kF5, kT, kL, kC, kI, kX, kP, kN, kF, kV, kE;
    Latch k1, k2, k3, k4, k5, k6, k7, k8, k9, k0, kSpace, kQ;

    bool init();
    void installExamples();
    void loadSkins();
    void nextSkin();
    void applyRules();
    void rebuildWorld();
    void rebuildMobTextures();
    void startSave(const mytm::SaveInfo& s);
    void refreshSaves();
    void refreshPicker();
    void notice(const std::string& s, float t = 4.0f);
    void render();
    void shot(const std::string& name);
    void sky(float& sr, float& sg, float& sb) const;
    float lum() const;
    Theme theme() const;
    void panel(float x, float y, float ww, float hh, float a = 0.72f);
    void label(float x, float y, float s, const std::string& t, float rr, float gg, float bb);
    void wrapText(float x, float y, float maxW, float s, const std::string& t,
                  float rr, float gg, float bb, int maxLines = 12);
    void drawParts(const std::vector<AnimPart>& parts, unsigned tex, const Mat4& base,
                   const Mat4& vp, const std::vector<AnimPose>& poses);
    void ensurePreview();
    void drawPreview3D(float px, float py, float pw, float ph);
    void loadThumbs();
    void captureThumb(const std::string& saveName);
    void applySeedText();
    void uiMenu();
    void uiSettings();
    void uiLan();
    void uiSaves();
    void uiCreateSave();
    void uiMods();
    void uiModDetail();
    void uiLoaders();
    void uiLoaderDetail();
    void uiTutorial();
    void uiPicker();
    void uiPause();
    void uiGame();
    void uiSkins();
    void uiInventory();
    // 画质 / 天空
    void drawSkyPic(float sr, float sg, float sb);
    int meshMode() const { return (raytrace || quality >= 3) ? 2 : (quality >= 1 ? 1 : 0); }
    float gradeAmt() const { return quality <= 0 ? 0.0f : (quality == 1 ? 0.35f : (quality == 2 ? 0.62f : 0.85f)); }
    void applyQuality();
    // 背包 / 合成 / 工具
    bool tableNearby() const { return mytm::craftingTableNear(world, player.pos); }
    void openInventory(bool withTable);
    void closeInventory();
    void returnHeld();
    void invClickSlot(int idx);
    void doCraft(int idx);
    void saveInventoryToCurrent();
    // 皮肤
    void applySkin(int idx);
    bool importSkinFile(const std::string& path);
    void saveSkinConfig();
    std::string loadSkinConfig();
    std::string currentSkinName() const;
    // 启动加载画面（基岩版风格加载条）
    void loadStep();
    void loadingTick(float dt);
    void uiLoading();
    void finishLoading();
    static constexpr int LOAD_STEPS = 8;
    int loadStep_ = 0;
    float loadShown_ = 0.0f, loadT_ = 0.0f, loadBlink_ = 0.0f;
    int loadTip_ = 0;
    // 背包 / 合成 / 皮肤界面
    void drawSkinPreview3D(float px, float py, float pw, float ph);
    void addZone(float x, float y, float w, float h, int act, int arg = 0);
    void triggerClick(int act, int arg = 0);
    void handleInput(float dt);
};

static App* g_app = nullptr;
static void charCb(GLFWwindow* w, unsigned int cp) {
    App* a = (App*)glfwGetWindowUserPointer(w);
    if (!a) return;
    if (a->state == 2 && a->chatOpen) {
        if (cp == '\b') popUtf8(a->chatBuf);
        else if (cp >= 32 && a->chatBuf.size() < 140) appendUtf8(a->chatBuf, cp);
    } else if (a->state == 11 && a->createEditField == 0) {
        if (cp == '\b') popUtf8(a->createName);
        else if (cp >= 32 && a->createName.size() < 24) appendUtf8(a->createName, cp);
    } else if (a->state == 11 && a->createEditField == 1) {
        if (cp == '\b') { if (!a->createSeedText.empty()) a->createSeedText.pop_back(); }
        else if (cp >= '0' && cp <= '9' && a->createSeedText.size() < 10) a->createSeedText.push_back((char)cp);
    }
}

void App::applySeedText() {
    if (createSeedText.empty()) { createSeedText = std::to_string(createSeed); return; }
    unsigned v = (unsigned)std::strtoul(createSeedText.c_str(), nullptr, 10);
    if (v == 0) { createSeedText = std::to_string(createSeed); return; }
    createSeed = v;
    createSeedText = std::to_string(createSeed);
}

void App::sky(float& sr, float& sg, float& sb) const {
    float t = std::sin(timeOfDay * 2.0f * PI);
    float day = t > 0 ? t : 0.0f;
    sr = 0.02f + (0.53f - 0.02f) * day;
    sg = 0.03f + (0.72f - 0.03f) * day;
    sb = 0.08f + (0.95f - 0.08f) * day;
}
float App::lum() const {
    float t = std::sin(timeOfDay * 2.0f * PI);
    return 0.30f + 0.70f * (t > 0 ? t : 0.0f);
}
Theme App::theme() const {
    if (rules.menuTheme == "teal")   return {0.24f, 0.78f, 0.72f, 0.10f, 0.42f, 0.46f};
    if (rules.menuTheme == "violet") return {0.66f, 0.48f, 0.88f, 0.34f, 0.20f, 0.48f};
    return {0.30f, 0.72f, 0.20f, 0.15f, 0.42f, 0.10f};
}
void App::notice(const std::string& s, float t) { hudMsg = s; hudMsgT = t; }
void App::label(float x, float y, float s, const std::string& t, float rr, float gg, float bb) {
    r.uiText(x, y, s, t.c_str(), rr, gg, bb);
}
void App::panel(float x, float y, float ww, float hh, float a) {
    using namespace mytm::Bk;
    rect(r, x, y, ww, hh, Border, a);
    rect(r, x + 2, y + 2, ww - 4, hh - 4, Panel, a);
    rect(r, x + 2, y + 2, ww - 4, 2, {0.42f, 0.42f, 0.42f}, a * 0.5f);
}
void App::addZone(float x, float y, float w, float h, int act, int arg) {
    zones.push_back({x, y, w, h, act, arg});
}
void App::triggerClick(int act, int arg) {
    using namespace mytm;
    switch (act) {
    case CA_GateLogin:
        audio.play(mytm::Sfx::Click);
        guestMode = false;
#if defined(MYTM_GLES) && defined(__APPLE__)
        account.startLogin(false);   // iOS：用 ASWebAuthenticationSession + mytm:// 回调，不起本地回环
#else
        account.startLogin(true);
#endif
        break;
    case CA_GateGuest:
        if (account.guestExhausted()) {
            audio.play(mytm::Sfx::Error);
            notice("游客试玩时间已用完，请登录 OLKM 账号后永久游玩", 5.0f);
        } else {
            audio.play(mytm::Sfx::Click);
            guestMode = true;
            state = 0;
            notice(std::string("游客试玩：仅剩 ") + mytm::Account::fmtRemain(account.guestRemainMs()) +
                   "，登录 OLKM 后永久游玩", 5.0f);
        }
        break;
    case CA_Menu: {
        audio.play(mytm::Sfx::Click);
        switch (arg) {
            case 0: refreshSaves(); saveSel = 0; state = 10; break;
            case 1: state = 3; lanSel = 0; hudMsgT = 0; lan.scan(); break;
            case 2: modSel = 0; state = 20; break;
            case 3: loaderSel = 0; state = 30; break;
            case 4: skinSel = skinIndex; state = 6; break;
            case 5: settingsSel = 0; state = 1; break;
            case 6: tutorialPage = 0; state = 40; break;
            case 7: glfwSetWindowShouldClose(win, GLFW_TRUE); break;
        }
        break;
    }
    case CA_Back:
        audio.play(mytm::Sfx::Back);
        if (state == 41) state = (pickerExt == ".MY") ? 20 : (pickerExt == ".MH" ? 30 : 6);
        else if (state == 21) state = 20;
        else if (state == 31) state = 30;
        else if (state == 6) state = 0;
        else state = 0;
        break;
    case CA_CreateBack: applySeedText(); state = 10; createEditField = -1; break;
    case CA_CreateTab:
        applySeedText();
        createTab = arg; createRow = 0; createEditField = -1; audio.play(mytm::Sfx::Click); break;
    case CA_CreateRow:
        applySeedText();
        createRow = arg;
        createEditField = (createTab == 0 && arg == 0) ? 0 : (createTab == 0 && arg == 3) ? 1 : -1;
        audio.play(mytm::Sfx::Click);
        break;
    case CA_CreateGo: {
        applySeedText();
        createEditField = -1;
        SaveInfo s;
        s.name = createName.empty() ? "我的世界" : createName;
        s.seed = createSeed;
        s.mode = createMode;
        s.difficulty = createDiff;
        s.mods = createNoMods ? std::vector<std::string>{} : createMods;
        s.cheats = createCheats;
        s.keepInventory = createCheats && createKeepInventory;
        s.flyInCheats = createCheats && createFly;
        s.instaBreak = createCheats && createInstaBreak;
        s.expMobs = createExpMobs; s.expStructures = createExpStructures;
        s.expVoice = createExpVoice; s.expLoader = createExpLoader;
        s.showCoords = createShowCoords; s.mobSpawn = createMobSpawn; s.structureSpawn = createStructSpawn;
        std::string err;
        if (SaveStore::create(s, &err)) { refreshSaves(); startSave(s); }
        else notice("创建存档失败：" + err);
        break;
    }
    case CA_CreateToggle: {
        audio.play(mytm::Sfx::Click);
        int a = arg;
        if (a >= 100 && a < 200) {
            if (a == 100) createEditField = createEditField == 0 ? -1 : 0;
            else if (a == 101) createMode = GameMode::Survival;
            else if (a == 102) createMode = GameMode::Creative;
            else if (a == 103) { applySeedText(); createEditField = createEditField == 1 ? -1 : 1; createSeedText = std::to_string(createSeed); }
            else if (a == 104) {
                createSeed = (unsigned)(std::rand() % 90000000u) + 1000000u;
                createSeedText = std::to_string(createSeed);
                notice("已生成新种子：" + std::to_string(createSeed));
            }
            else if (a >= 110 && a < 114) createDiff = a - 110;
        } else if (a >= 200 && a < 400) {
            int row = (a - 200) / 10, opt = (a - 200) % 10;
            if (row == 0) { quality = std::max(0, std::min(3, opt)); applyQuality(); rebuildWorld(); }
            else if (row == 2) fovIdx = opt;
            else if (row == 3) audio.setVolume(opt * 0.25f);
        } else if (a >= 400 && a < 500) {
            int row = a - 400;
            if (row == 1) { raytrace = !raytrace; rebuildWorld(); }
            else if (row == 4) createShowCoords = !createShowCoords;
            else if (row == 5) createMobSpawn = !createMobSpawn;
            else if (row == 6) createStructSpawn = !createStructSpawn;
        } else if (a >= 500 && a < 600) {
            int row = a - 500;
            if (row == 0) createExpMobs = !createExpMobs;
            else if (row == 1) createExpStructures = !createExpStructures;
            else if (row == 2) createExpVoice = !createExpVoice;
            else if (row == 3) createExpLoader = !createExpLoader;
        } else if (a >= 600 && a < 700) {
            int row = a - 600;
            if (row == 0) createCheats = !createCheats;
            else if (createCheats) {
                if (row == 1) createKeepInventory = !createKeepInventory;
                else if (row == 2) createFly = !createFly;
                else if (row == 3) createInstaBreak = !createInstaBreak;
            } else notice("需先开启「启用作弊」才能使用此功能");
        } else if (createTab == 1) {
            auto avail = mods.availableMods();
            if (a == 0) createNoMods = !createNoMods;
            else if (a - 1 < (int)avail.size()) {
                createNoMods = false;
                const std::string& id = avail[a - 1].id;
                auto it = std::find(createMods.begin(), createMods.end(), id);
                if (it == createMods.end()) createMods.push_back(id);
                else createMods.erase(it);
            }
        }
        break;
    }
    case CA_Pause:
        if (arg == 0) { state = 2; audio.play(mytm::Sfx::Back); }
        else if (arg == 1) { thirdPerson = !thirdPerson; audio.play(mytm::Sfx::Click); }
        else if (arg == 2) { settingsSel = 0; state = 1; }
        else {
            if (micOn) { micOn = false; mic.stop(); }
            lan.stop();
            currentSave.health = std::max(0, player.health);
            currentSave.hunger = hunger;
            currentSave.food = food;
            saveInventoryToCurrent();
            // 退出前用真实游戏画面抓一张缩略图（隐藏 HUD，存档列表里显示的就是这张）
            thumbMode = true;
            state = 2;
            render();
            captureThumb(currentSave.name);
            thumbMode = false;
            SaveStore::save(currentSave);
            refreshSaves();
            state = 0;
            glfwSetInputMode(win, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            audio.play(mytm::Sfx::Back);
        }
        break;
    case CA_SettingsRow: settingsSel = arg; audio.play(mytm::Sfx::Click); break;
    case CA_SettingsToggle: {
        audio.play(mytm::Sfx::Click);
        int a = arg;
        if (a == 0) { quality = (quality + 1) % 4; applyQuality(); rebuildWorld(); }
        else if (a == 1) { raytrace = !raytrace; rebuildWorld(); }
        else if (a >= 10 && a < 14) fovIdx = a - 10;
        else if (a >= 20 && a < 25) audio.setVolume((a - 20) * 0.25f);
        break;
    }
    case CA_HudView: thirdPerson = !thirdPerson; audio.play(mytm::Sfx::Click); break;
    case CA_HudChat:
        if (state == 2 && !chatOpen) {
            chatOpen = true;
            glfwSetInputMode(win, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            audio.play(mytm::Sfx::Click);
        }
        break;
    case CA_HudMic:
        notice("按住 V 键开启麦克风说话");
        audio.play(mytm::Sfx::Click);
        break;
    case CA_SavesRow:
        if (state == 41) pickerSel = arg;
        else if (state == 3) lanSel = arg;
        else saveSel = arg;
        audio.play(mytm::Sfx::Click);
        break;
    case CA_SavesNew:
        createTab = 0; createRow = 0; createEditField = -1;
        createName = "我的世界";
        createSeed = (unsigned)(std::rand() % 90000000u) + 1000000u;
        createMode = GameMode::Survival;
        createDiff = 2;
        createNoMods = false;
        createCheats = createKeepInventory = createFly = createInstaBreak = false;
        createExpMobs = createExpStructures = createExpVoice = createExpLoader = false;
        createShowCoords = false; createMobSpawn = true; createStructSpawn = true;
        createMods.clear();
        state = 11;
        audio.play(mytm::Sfx::Click);
        break;
    case CA_SavesPlay:
        if (state == 41) {
            if (!pickerFiles.empty()) {
                if (pickerExt == ".PNG") {
                    importSkinFile(pickerFiles[pickerSel]);
                } else {
                    std::string err;
                    bool ok = pickerExt == ".MY" ? mods.importMod(pickerFiles[pickerSel], &err)
                                                 : mods.importLoader(pickerFiles[pickerSel], &err);
                    notice(ok ? "导入成功" : ("导入失败：" + err));
                    if (ok) { applyRules(); audio.play(mytm::Sfx::Success); }
                }
            }
        } else if (!saves.empty()) {
            startSave(saves[saveSel]);
        }
        break;
    case CA_SavesDelete:
        if (!saves.empty()) {
            SaveStore::remove(saves[saveSel].name);
            refreshSaves();
            saveSel = std::min(saveSel, std::max(0, (int)saves.size() - 1));
            notice("已删除存档");
        }
        break;
    case CA_ModsRow: modSel = arg; audio.play(mytm::Sfx::Click); break;
    case CA_ModsToggle: {
        audio.play(mytm::Sfx::Click);
        int a = arg;
        if (a == 0) {
            mods.setOfficialEnabled(!mods.officialEnabled());
            applyRules(); modSel = 0;
            notice(mods.officialEnabled() ? "FHL 官方加载器已装载" : "FHL 已卸载，不再查找模组");
        } else if (a == 1 || a == 2) {
            pickerExt = (state == 30) ? ".MH" : ".MY";
            pickerSel = 0; refreshPicker(); state = 41;
            if (a == 1) {
                std::string p = ModManager::systemPickFile(pickerExt);
                if (!p.empty()) {
                    std::string err;
                    bool ok = pickerExt == ".MY" ? mods.importMod(p, &err) : mods.importLoader(p, &err);
                    notice(ok ? ("导入成功：" + fs::path(p).filename().string()) : ("导入失败：" + err));
                    if (ok) applyRules();
                }
            }
        } else if (a == 3) {
            if (state == 30) {
                const auto& ls = mods.loaders();
                if (!ls.empty()) {
                    const auto& l = ls[std::min(loaderSel, (int)ls.size() - 1)];
                    detailText = "名称：" + l.name + "\n介绍：" + l.desc + "\n版本：" + l.version +
                                 "\n开放度：" + l.openness + "\n独立运行：" + (l.independent ? "是" : "否") +
                                 "\n路径：" + l.path + "\n\n[CONFIG] 配置键值：\n";
                    for (const auto& kv : l.config) detailText += kv.first + "=" + kv.second + "\n";
                    detailText += "\n说明：low 仅官方 FHL 白名单；medium 可改主菜单；high 可改世界与扩展键。\n"
                                  "卸载官方加载器后，若当前加载器非独立运行，将不再查找任何模组。";
                    state = 31;
                }
            } else {
                auto avail = mods.availableMods();
                if (!avail.empty()) {
                    const auto& m = avail[std::min(modSel, (int)avail.size() - 1)];
                    detailText = "名称：" + m.name + "\n介绍：" + m.desc + "\n版本：" + m.version +
                                 "\n类型：" + std::string(modTypeName(m.type)) +
                                 "\n前置包：" + (m.fdRequires.empty() ? "无" : m.fdRequires) +
                                 "\n加载关系：" + (m.loadAfter.empty() ? "无" : m.loadAfter) +
                                 "\n路径：" + m.path + "\n\n[FD] 行为键值：\n";
                    for (const auto& kv : m.fd) detailText += kv.first + "=" + kv.second + "\n";
                    detailText += "\n[FS] 资源键值：\n";
                    for (const auto& kv : m.fs) detailText += kv.first + "=" + kv.second + "\n";
                    state = 21;
                }
            }
        } else if (a == 4) {
            auto avail = mods.availableMods();
            if (state == 30) {
                const auto& ls = mods.loaders();
                if (!ls.empty() && !ls[loaderSel].official && mods.removeLoader(ls[loaderSel].id)) {
                    loaderSel = 0; applyRules(); notice("已卸载自定义加载器");
                } else notice("官方加载器只能卸载其启用开关");
            } else if (!avail.empty()) {
                mods.removeMod(avail[modSel].id); applyRules(); notice("已删除模组文件");
            }
        }
        break;
    }
    case CA_LoaderRow:
        loaderSel = arg;
        if (mods.selectLoader(mods.loaders()[arg].id)) {
            applyRules();
            notice("已装载：" + mods.loaders()[arg].name);
            audio.play(mytm::Sfx::Success);
        }
        break;
    case CA_LanHost:
        if (arg == 0) {
            if (lan.isHost()) { lan.stop(); notice("已关闭房间"); }
            else if (lan.host("MOUSTACHE_HOST")) notice("房间已创建，等待同一网络内的玩家加入");
            else notice("创建房间失败：端口可能被占用");
        } else if (arg == 1) { lanSel = 0; lan.scan(); notice("已刷新房间列表"); }
        else if (arg == 2) {
            bool ok = lan.isActive();
            if (!ok) {
                auto peers = lan.peers();
                if (!peers.empty()) {
                    ok = lan.join(peers[std::min(lanSel, (int)peers.size() - 1)].addr,
                                  peers[std::min(lanSel, (int)peers.size() - 1)].port, "MOUSTACHE_PLAYER");
                    if (!ok) notice("加入房间失败，请重试");
                }
            }
            if (ok) {
                lan.setName("MOUSTACHE_PLAYER");
                SaveInfo s = saves.empty() ? SaveInfo{} : saves[std::min(saveSel, (int)saves.size() - 1)];
                startSave(s);
            } else notice("请先创建房间或选择同一网络内的房间");
        }
        break;
    case CA_TutorialPage:
        tutorialPage = arg == 0 ? std::max(0, tutorialPage - 1)
                                : std::min(3, tutorialPage + 1);
        audio.play(mytm::Sfx::Click);
        break;
    // ----- 自定义皮肤页 -----
    case CA_SkinRow:
        skinSel = arg;
        applySkin(arg);
        break;
    case CA_SkinPick: {
        std::string p = ModManager::systemPickFile(".PNG");
        if (!p.empty()) importSkinFile(p);
        else notice("未选择文件：可用「从目录选择 PNG」或把 64×64 PNG 放进 mytm_data/skins/", 5.0f);
        break;
    }
    case CA_SkinList:
        pickerExt = ".PNG"; pickerSel = 0; refreshPicker(); state = 41;
        audio.play(mytm::Sfx::Click);
        break;
    case CA_SkinDefault:
        if (!skinFiles.empty()) { skinSel = 0; applySkin(0); notice("已恢复默认皮肤"); }
        break;
    case CA_SkinNext:
        nextSkin();
        skinSel = skinIndex;
        break;
    // ----- 游戏内背包 / 合成 -----
    case CA_HudInv:
        if (state == 2 && !invOpen) openInventory(tableNearby());
        break;
    case CA_InvSlot:
        invClickSlot(arg);
        break;
    case CA_InvCraft:
        doCraft(arg);
        break;
    case CA_InvClose:
        closeInventory();
        break;
    case CA_InvDrop:
        if (heldId >= 0 && heldCount > 0) {
            notice("已放回：" + mytm::itemName(heldId) + " ×" + std::to_string(heldCount));
            returnHeld();
        }
        audio.play(mytm::Sfx::Back);
        break;
    case CA_InvGive:
        // 创造模式：一键领取全套方块与工具
        if (player.mode == mytm::GameMode::Creative) {
            for (int id = 1; id < BLOCK_COUNT; ++id) inv.add(id, 64);
            for (int id = BLOCK_COUNT; id < mytm::ITEM_COUNT; ++id) inv.add(id, 1);
            notice("已领取全套方块与工具");
            audio.play(mytm::Sfx::Pickup);
        } else notice("仅创造模式可一键领取物品");
        break;
    default: break;
    }
}
void App::wrapText(float x, float y, float maxW, float s, const std::string& t,
                   float rr, float gg, float bb, int maxLines) {
    float cx = x, cy = y;
    int lines = 0;
    for (size_t i = 0; i < t.size() && lines < maxLines;) {
        size_t j = i;
        float w = 0;
        while (j < t.size() && t[j] != '\n') {
            unsigned char c = (unsigned char)t[j];
            float cw = c < 0x80 ? 6.0f * s : 17.0f * std::max(1.0f, s * 7.0f / 16.0f);
            if (cx + w + cw > x + maxW && j > i) break;
            w += cw;
            j += c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : ((c & 0xF0) == 0xE0 ? 3 : 4);
        }
        label(cx, cy, s, t.substr(i, j - i), rr, gg, bb);
        cy += s * 9.5f;
        ++lines;
        if (j < t.size() && t[j] == '\n') ++j;
        i = j;
        cx = x;
    }
}

// 简易纯色方块网格（主菜单展示台）
static MeshData makeSingleBox(float x0, float y0, float z0, float sx, float sy, float sz,
                              float u0, float v0, float u1, float v1) {
    struct F { float c[4][3], uv[4][2], shade; };
    static const F F6[6] = {
        {{{1,0,1},{1,0,0},{1,1,0},{1,1,1}}, {{0,1},{1,1},{1,0},{0,0}}, 0.80f},
        {{{0,0,0},{0,0,1},{0,1,1},{0,1,0}}, {{0,1},{1,1},{1,0},{0,0}}, 0.80f},
        {{{0,1,0},{0,1,1},{1,1,1},{1,1,0}}, {{0,0},{0,1},{1,1},{1,0}}, 1.00f},
        {{{0,0,0},{1,0,0},{1,0,1},{0,0,1}}, {{0,0},{1,0},{1,1},{0,1}}, 0.55f},
        {{{0,0,1},{1,0,1},{1,1,1},{0,1,1}}, {{0,1},{1,1},{1,0},{0,0}}, 0.90f},
        {{{0,0,0},{0,1,0},{1,1,0},{1,0,0}}, {{0,1},{0,0},{1,0},{1,1}}, 0.90f},
    };
    MeshData md;
    for (int f = 0; f < 6; ++f) {
        uint32_t base = (uint32_t)md.vertices.size();
        for (int i = 0; i < 4; ++i) {
            Vertex v;
            v.x = x0 + F6[f].c[i][0] * sx;
            v.y = y0 + F6[f].c[i][1] * sy;
            v.z = z0 + F6[f].c[i][2] * sz;
            v.u = u0 + F6[f].uv[i][0] * (u1 - u0);
            v.v = v0 + F6[f].uv[i][1] * (v1 - v0);
            v.shade = F6[f].shade;
            md.vertices.push_back(v);
        }
        md.indices.push_back(base + 0); md.indices.push_back(base + 1); md.indices.push_back(base + 2);
        md.indices.push_back(base + 0); md.indices.push_back(base + 2); md.indices.push_back(base + 3);
    }
    return md;
}

void App::installExamples() {
    auto copyIfMissing = [](const std::string& from, const std::string& to) {
        std::error_code ec;
        if (fs::exists(to, ec)) return;
        std::ifstream in(from, std::ios::binary);
        if (!in) return;
        std::ofstream out(to, std::ios::binary);
        out << in.rdbuf();
    };
    std::error_code ec;
    if (!fs::exists("examples", ec)) return;
    for (auto& e : fs::directory_iterator("examples", ec)) {
        if (!e.is_regular_file()) continue;
        std::string ext = mytm::ModManager::extOf(e.path().string());
        if (ext == ".MY") copyIfMissing(e.path().string(),
            std::string(mytm::ModManager::modsDir()) + "/" + e.path().filename().string());
        else if (ext == ".MH") copyIfMissing(e.path().string(),
            std::string(mytm::ModManager::loadersDir()) + "/" + e.path().filename().string());
    }
}

bool App::init() {
    glfwSetErrorCallback(glfwErr);
    if (!glfwInit()) { std::printf("[app] glfwInit 失败\n"); return false; }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif
    win = glfwCreateWindow(w, h, "MyTM - MOUSTACHE Studio", nullptr, nullptr);
    if (!win) { std::printf("[app] 创建窗口失败\n"); return false; }
    glfwSetWindowUserPointer(win, this);
    glfwSetCharCallback(win, charCb);
    glfwSetScrollCallback(win, [](GLFWwindow* w, double, double dy) {
        App* a = (App*)glfwGetWindowUserPointer(w);
        if (a) a->scrollDelta += dy;
    });
    glfwMakeContextCurrent(win);
#if defined(_WIN32)
    if (!mytmLoadGL()) { std::printf("[app] OpenGL 3.3 函数加载失败\n"); return false; }
#endif
    glfwSwapInterval(1);
    if (!r.init()) return false;
    r.setViewport(w, h);

    audio.init();
    mods.ensureDirs();
    account.load();
#if defined(MYTM_GLES) && defined(__APPLE__)
    account.openUrl = [this](const std::string& u) {
        mytm::iosplat::startOAuth(u, [this](const std::string& cb) { this->account.submitCallbackUrl(cb); });
    };
#else
    account.openUrl = [](const std::string& u) { mytm::desktop::openInBrowser(u); };
#endif
    account.http = [](const std::string& method, const std::string& url,
                      const std::string& headers, const std::string& body) {
        return mytm::desktop::httpRequest(method, url, headers, body);
    };
    installExamples();
    mods.reload();
    rules = mods.resolve();
    // 其余耗时加载进入启动加载画面，由 loadStep() 分步执行（进度条真实反映加载阶段）
    state = -1;
    loadStep_ = 0;
    loadShown_ = 0.0f;
    loadT_ = 0.0f;
    loadBlink_ = 0.0f;
    loadTip_ = 0;
    return true;
}

// 启动加载步骤：每一步完成一项真实初始化工作
void App::loadStep() {
    switch (loadStep_) {
        case 0: {   // 方块图集（16 种方块贴图）
            std::vector<uint8_t> atlas = makeBlockAtlas();
            atlasTex = r.createTexture(atlas.data(), 256, 256);
            break;
        }
        case 1:     // 生物贴图
            rebuildMobTextures();
            break;
        case 2:     // 皮肤列表
            loadSkins();
            break;
        case 3: {   // 玩家 12 部件模型
            for (const auto& p : buildPlayerParts()) {
                AnimPart ap; ap.mesh = r.createMesh(p.mesh); ap.pivot = p.pivot;
                playerParts.push_back(ap);
            }
            break;
        }
        case 4: {   // 4 物种多方块生物模型
            for (int sp = 0; sp < (int)Species::Count; ++sp) {
                std::vector<AnimPart> parts;
                for (const auto& p : buildMobParts((Species)sp)) {
                    AnimPart ap; ap.mesh = r.createMesh(p.mesh); ap.pivot = p.pivot;
                    parts.push_back(ap);
                }
                mobMeshes[(Species)sp] = parts;
            }
            break;
        }
        case 5:     // 主菜单展示台 + 默认世界
            pedestal = r.createMesh(makeSingleBox(-5.5f, -0.35f, -3.5f, 11.0f, 0.35f, 7.0f,
                                                  0.0f, 0.0f, 1.0f / 8.0f, 1.0f / 8.0f));
            rebuildWorld();
            break;
        case 6:     // 存档列表与真实缩略图
            refreshSaves();
            break;
        case 7:     // 画质设置与随机加载提示
            applyQuality();
            loadTip_ = (int)(std::rand() % 12);
            break;
        default: break;
    }
    if (loadStep_ < LOAD_STEPS) ++loadStep_;
}

// 加载推进：每个步骤至少停留一小段时间，进度条平滑追赶目标百分比
void App::loadingTick(float dt) {
    if (state != -1) return;
    loadBlink_ += dt;
    if (loadStep_ < LOAD_STEPS) {
        loadT_ += dt;
        if (loadT_ >= 0.16f) { loadT_ = 0.0f; loadStep(); }
    }
    float target = (float)loadStep_ / (float)LOAD_STEPS;
    loadShown_ += (target - loadShown_) * std::min(1.0f, dt * 8.0f);
    if (loadShown_ > target) loadShown_ = target;
    if (loadStep_ >= LOAD_STEPS) {
        loadShown_ = std::min(1.0f, loadShown_ + dt * 1.8f);
        if (loadShown_ >= 0.999f) finishLoading();
    }
}

void App::finishLoading() {
    loadShown_ = 1.0f;
    state = account.loggedIn() ? 0 : 60;
}

static const char* kLoadStages[8] = {
    "正在生成方块贴图…", "正在绘制生物贴图…", "正在加载玩家皮肤…", "正在搭建玩家模型…",
    "正在生成多方块生物…", "正在构建方块世界…", "正在读取存档数据…", "正在准备主界面…",
};
static const char* kLoadTips[12] = {
    "提示：用合适的工具劳作更快——斧头砍树远快于徒手，镐子挖石头更省力。",
    "提示：对着树干按住左键，砍倒一棵树可以一次收获整棵原木。",
    "提示：4 个木板可以合成一个工作台，放在身边后就能合成工具与武器。",
    "提示：按 E 打开背包与合成栏，点击左侧配方即可制作物品。",
    "提示：木剑、木镐、木斧需要靠近工作台才能合成。",
    "提示：在皮肤页面可以导入自己的 64×64 像素 PNG 皮肤。",
    "提示：按 F5 或点击右上角按钮，随时切换第一 / 第三人称视角。",
    "提示：打破方块、拾取资源，使用合成栏制作有用的物品——尽情合成吧！",
    "提示：饥饿度过低会扣血，击败生物可以获得苹果。",
    "提示：在「创建新世界」里可以调整画质档位，开启更远处的天空与调色。",
    "提示：局域网联机时，按 T 打开聊天栏，按住 V 可以语音说话。",
    "提示：本作品版权归 MOUSTACHE 工作室所有。",
};

// 启动加载画面（基岩版风格）：深色背景 + 立体标题 + 旋转加载点 + 白框进度条 + 百分比 + 顶部提示
void App::uiLoading() {
    using namespace mytm::Bk;
    r.setLight(1.0f);
    r.setGrade(0.0f);
    r.clear(0.105f, 0.098f, 0.110f);
    r.uiBegin();
    // 背景：上方略亮、底部压暗的深色渐变
    for (int i = 0; i < 12; ++i) {
        float t = (float)i / 11.0f;
        r.uiRect(0, (float)h * i / 12.0f, (float)w, (float)h / 12.0f + 1.0f,
                 0.125f - 0.03f * t, 0.118f - 0.03f * t, 0.132f - 0.03f * t);
    }
    // 顶部加载提示（基岩版在加载时屏幕顶部显示提示语）
    {
        const std::string tip = clipText(std::string("加载提示  ") + kLoadTips[loadTip_ % 12],
                                         w - 80.0f, 1.55f);
        float tw = textWidth(tip, 1.55f);
        text(r, (w - tw) * 0.5f, 26, 1.55f, tip, {0.78f, 0.78f, 0.80f});
    }
    // 立体像素标题：先画深色偏移轮廓，再画白色主体（类似基岩版粗体 LOGO）
    {
        const float ts = 11.5f;
        float tw = textWidth("MYTM", ts);
        float tx = (w - tw) * 0.5f, ty = h * 0.30f;
        // 3D 厚度（向右下延伸）
        for (int d = 10; d >= 1; --d)
            text(r, tx + d * 0.9f, ty + d * 0.9f, ts, "MYTM", {0.27f, 0.27f, 0.29f});
        // 深色描边
        for (int ox = -2; ox <= 2; ++ox)
            for (int oy = -2; oy <= 2; ++oy)
                if (ox != 0 || oy != 0) text(r, tx + ox, ty + oy, ts, "MYTM", {0.06f, 0.06f, 0.07f});
        text(r, tx, ty, ts, "MYTM", {0.94f, 0.94f, 0.96f});
        // 标题顶部高光
        textC(r, w * 0.5f, ty - 30, 2.1f, "MOUSTACHE STUDIO", {0.80f, 0.80f, 0.83f});
    }
    // 旋转加载点（像素风小圆弧，围绕中心旋转）
    {
        float cx = w * 0.5f, cy = h * 0.545f, rad = 13.0f;
        int head = (int)(loadBlink_ * 7.0f) % 8;
        for (int i = 0; i < 8; ++i) {
            float a = (float)i / 8.0f * 2.0f * PI;
            float x = cx + std::sin(a) * rad, y = cy - std::cos(a) * rad;
            int lag = (head - i + 8) % 8;
            float br = 0.94f - lag * 0.10f;
            r.uiRect(std::round(x) - 3, std::round(y) - 3, 6, 6, br, br, br);
        }
    }
    // “正在加载” + 动画省略号
    {
        int dots = (int)(loadBlink_ * 2.2f) % 4;
        std::string ld = "正在加载";
        for (int i = 0; i < dots; ++i) ld += ".";
        textC(r, w * 0.5f, h * 0.545f + 34, 1.9f, ld, {0.96f, 0.96f, 0.96f});
    }
    // 基岩版启动进度条：细白框 + 深色槽 + 白色填充
    {
        float bw = std::min(620.0f, w * 0.62f), bh = 16.0f;
        float bx = (w - bw) * 0.5f, by = h * 0.545f + 82.0f;
        r.uiRect(bx - 3, by - 3, bw + 6, bh + 6, 0.90f, 0.90f, 0.92f, 0.95f);   // 白色外框
        r.uiRect(bx, by, bw, bh, 0.115f, 0.11f, 0.12f, 1.0f);                   // 深色槽
        float fw = std::max(0.0f, std::min(1.0f, loadShown_)) * bw;
        if (fw > 0.5f) {
            r.uiRect(bx, by, fw, bh, 0.95f, 0.95f, 0.95f, 1.0f);                // 白色填充
            r.uiRect(bx, by, fw, 3, 1.0f, 1.0f, 1.0f, 1.0f);                    // 顶部高光
            r.uiRect(bx, by + bh - 3, fw, 3, 0.78f, 0.78f, 0.80f, 1.0f);        // 底部暗边
        }
        int pct = (int)std::lround(loadShown_ * 100.0f);
        if (pct > 100) pct = 100;
        std::string ps = std::to_string(pct) + "%";
        textC(r, w * 0.5f, by + bh + 10, 1.8f, ps, {0.96f, 0.96f, 0.96f});
        // 当前阶段（进度条下方，灰字）
        int st = std::min(loadStep_, 7);
        textC(r, w * 0.5f, by + bh + 42, 1.5f, kLoadStages[st], {0.62f, 0.62f, 0.66f});
    }
    // 底部版权条
    rect(r, 0, h - 40, w, 40, {0.08f, 0.075f, 0.09f});
    rect(r, 0, h - 40, w, 2, {0.30f, 0.72f, 0.20f}, 0.65f);
    text(r, 24, h - 28, 1.7f, mytm::kCopyright, {0.92f, 0.92f, 0.92f});
    text(r, w - textWidth(mytm::kLanHud, 1.6f) - 24, h - 28, 1.6f, mytm::kLanHud, {0.72f, 0.86f, 0.72f});
    r.uiEnd();
}

void App::rebuildMobTextures() {
    auto t = makeMobTexture(rules.mobColor);
    if (mobTex) glDeleteTextures(1, &mobTex);
    mobTex = r.createTexture(t.data(), 128, 128);
}

void App::applyRules() {
    rules = mods.resolve();
    player.walkAmpScale = rules.playerWalkAmp;
    player.speedScale = rules.playerSpeed;
    player.jumpVel = rules.playerJump;
    player.gravity = rules.playerGravity;
    rebuildMobTextures();
    previewBuilt = false;   // 模组颜色/生成变化后刷新真实预览
}

std::string App::currentSkinName() const {
    if (skinFiles.empty() || skinIndex < 0 || skinIndex >= (int)skinFiles.size()) return "默认皮肤";
    return fs::path(skinFiles[skinIndex]).filename().string();
}

void App::saveSkinConfig() {
    std::string dir = std::string(mytm::ModManager::dataDir()) + "/config";
    std::error_code ec;
    fs::create_directories(dir, ec);
    std::ofstream f(dir + "/player.ini");
    if (f) f << "skin=" << currentSkinName() << "\n";
}

std::string App::loadSkinConfig() {
    std::ifstream f(std::string(mytm::ModManager::dataDir()) + "/config/player.ini");
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("skin=", 0) == 0) return line.substr(5);
    }
    return "";
}

void App::loadSkins() {
    std::string userDir = std::string(mytm::ModManager::dataDir()) + "/skins";
    std::error_code ec;
    fs::create_directories(userDir, ec);
    std::string prev = currentSkinName();
    if (prev == "默认皮肤") prev.clear();
    skinFiles.clear();
    if (fs::exists("assets/skins", ec)) {
        for (auto& e : fs::directory_iterator("assets/skins", ec))
            if (e.is_regular_file() && e.path().extension() == ".png")
                skinFiles.push_back(e.path().string());
    }
    std::sort(skinFiles.begin(), skinFiles.end());
    for (size_t i = 0; i < skinFiles.size(); ++i)
        if (fs::path(skinFiles[i]).filename().string() == "default.png" && i > 0) {
            std::swap(skinFiles[0], skinFiles[i]); break;
        }
    std::vector<std::string> userFiles;
    if (fs::exists(userDir, ec)) {
        for (auto& e : fs::directory_iterator(userDir, ec))
            if (e.is_regular_file() && e.path().extension() == ".png")
                userFiles.push_back(e.path().string());
    }
    std::sort(userFiles.begin(), userFiles.end());
    for (auto& f : userFiles) skinFiles.push_back(f);
    for (auto& kv : skinTextures) glDeleteTextures(1, &kv.second);
    skinTextures.clear();
    if (skinTex) { glDeleteTextures(1, &skinTex); skinTex = 0; }
    int idx = 0;
    std::string want = loadSkinConfig();
    if (want.empty()) want = prev;
    for (size_t i = 0; i < skinFiles.size(); ++i)
        if (fs::path(skinFiles[i]).filename().string() == want) { idx = (int)i; break; }
    skinIndex = idx;
    if (skinFiles.empty()) skin = Skin::makeDefault();
    else if (!skin.loadPNG(skinFiles[skinIndex])) skin = Skin::makeDefault();
    skinTex = r.createTexture(skin.rgba.data(), 64, 64);
    for (const auto& path : skinFiles) {
        Skin s;
        if (s.loadPNG(path)) {
            std::string key = fs::path(path).filename().string();
            skinTextures[key] = r.createTexture(s.rgba.data(), 64, 64);
        }
    }
}

void App::applySkin(int idx) {
    if (skinFiles.empty()) return;
    int i = std::max(0, std::min(idx, (int)skinFiles.size() - 1));
    Skin s;
    if (!s.loadPNG(skinFiles[i])) {
        notice("这个 PNG 无法作为皮肤读取（需为 64×64）");
        audio.play(mytm::Sfx::Error);
        return;
    }
    skinIndex = i;
    skin = s;
    if (skinTex) glDeleteTextures(1, &skinTex);
    skinTex = r.createTexture(skin.rgba.data(), 64, 64);
    saveSkinConfig();
    audio.play(mytm::Sfx::Click);
}

bool App::importSkinFile(const std::string& path) {
    if (mytm::ModManager::extOf(path) != ".PNG") {
        notice("皮肤必须是 .png 文件");
        audio.play(mytm::Sfx::Error);
        return false;
    }
    Skin test;
    if (!test.loadPNG(path)) {
        notice("皮肤需为 64×64 像素的 PNG 图片");
        audio.play(mytm::Sfx::Error);
        return false;
    }
    std::string dir = std::string(mytm::ModManager::dataDir()) + "/skins";
    std::error_code ec;
    fs::create_directories(dir, ec);
    std::string base = fs::path(path).stem().string();
    if (base.empty()) base = "skin";
    for (char& c : base)
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') c = '_';
    std::string dst = dir + "/" + base + ".png";
    fs::copy_file(path, dst, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        notice("复制皮肤文件失败");
        audio.play(mytm::Sfx::Error);
        return false;
    }
    loadSkins();
    std::string fname = base + ".png";
    for (size_t i = 0; i < skinFiles.size(); ++i)
        if (fs::path(skinFiles[i]).filename().string() == fname) { applySkin((int)i); break; }
    notice("已导入并应用皮肤：" + fname, 4.0f);
    audio.play(mytm::Sfx::Success);
    return true;
}

void App::nextSkin() {
    if (skinFiles.size() < 2) return;
    applySkin((skinIndex + 1) % (int)skinFiles.size());
}

// ---------- 自定义皮肤页（大号 3D 预览 + 明显的导入入口） ----------
void App::drawSkinPreview3D(float px, float py, float pw, float ph) {
    int ix = (int)px, iy = (int)py, iw = (int)pw, ih = (int)ph;
    if (iw <= 0 || ih <= 0) return;
    glEnable(GL_SCISSOR_TEST);
    glScissor(ix, h - (iy + ih), iw, ih);
    glViewport(ix, h - (iy + ih), iw, ih);
    float sr = 0.53f, sg = 0.72f, sb = 0.95f;
    r.setLight(1.0f);
    r.setSky(sr, sg, sb);
    r.setGrade(0.0f);
    glClearColor(sr, sg, sb, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    Mat4 proj = Mat4::perspective(42.0f * PI / 180.0f, (float)iw / ih, 0.1f, 40.0f);
    Mat4 vp = proj * Mat4::lookAt(Vec3(0.0f, 2.35f, 5.7f), Vec3(0.0f, 1.02f, 0.0f), Vec3(0, 1, 0));
    r.drawMesh(pedestal, atlasTex, Mat4::identity(), vp);
    Mat4 base = Mat4::translate(Vec3(0.2f, 0.0f, 0.0f)) * Mat4::rotateY(menuT * 0.55f + 0.45f);
    drawParts(playerParts, skinTex, base, vp, player.pose());
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, w, h);
}

void App::uiSkins() {
    using namespace mytm::Bk;
    r.setLight(1.0f);
    r.clear(0.14f, 0.14f, 0.14f);
    r.uiBegin();
    titleBar(r, 0, 0, w, "自定义皮肤");
    addZone(12, 10, 44, 34, CA_Back);
    float sy = 56, sh = h - 86;
    float lw = 430.0f;
    rect(r, 0, sy, lw, sh, PanelDark);
    section(r, 0, sy, lw, "我的皮肤（" + std::to_string((int)skinFiles.size()) + "）");
    const int maxShow = 7;
    for (int i = 0; i < (int)skinFiles.size() && i < maxShow; ++i) {
        float y = sy + 42 + i * 62;
        bool sel = (skinIndex == i);
        if (sel) { rect(r, 0, y, lw, 58, {0.33f, 0.33f, 0.33f}); rect(r, 0, y, 5, 58, Green); }
        rect(r, 12, y + 5, 48, 48, {0.08f, 0.08f, 0.08f});
        std::string nm = fs::path(skinFiles[i]).filename().string();
        auto it = skinTextures.find(nm);
        if (it != skinTextures.end()) r.uiImage(14, y + 7, 44, 44, it->second);
        text(r, 74, y + 8, 1.9f, nm, White);
        text(r, 74, y + 33, 1.5f, i == 0 ? "默认皮肤（原版）" : "自定义皮肤 · 已导入", Muted);
        addZone(0, y, lw, 58, CA_SkinRow, i);
    }
    if (skinFiles.empty()) text(r, 20, sy + 70, 1.8f, "未找到皮肤文件", White);
    text(r, 16, sy + sh - 46, 1.5f, "↑↓ 选择 · Enter 应用 · 导入立即生效", Muted);

    // 右侧：3D 实时预览 + 明显的导入入口
    float rx = lw + 16, rw = w - rx - 16;
    float py = sy + 12, ph = 300;
    r.uiEnd();
    drawSkinPreview3D(rx, py, rw, ph);
    r.uiBegin();
    rect(r, rx - 2, py - 2, rw + 4, 2, Border);
    rect(r, rx - 2, py + ph, rw + 4, 2, Border);
    rect(r, rx - 2, py - 2, 2, ph + 4, Border);
    rect(r, rx + rw, py - 2, 2, ph + 4, Border);
    rect(r, rx + 2, py + ph - 28, rw - 4, 26, {0.05f, 0.05f, 0.05f}, 0.70f);
    text(r, rx + 10, py + ph - 23, 1.6f, "当前皮肤：" + currentSkinName() + "（实时 3D 预览）", White);

    float by = py + ph + 16;
    button(r, rx, by, rw, 56, "导入自定义皮肤 PNG（系统文件选择）  I", 1, false, true, 2.2f);
    addZone(rx, by, rw, 56, CA_SkinPick);
    button(r, rx, by + 68, rw, 44, "从目录选择 PNG 文件  O", 0, false, true, 2.0f);
    addZone(rx, by + 68, rw, 44, CA_SkinList);
    float halfW = (rw - 12) * 0.5f;
    button(r, rx, by + 122, halfW, 44, "恢复默认皮肤", 0, false, true, 2.0f);
    addZone(rx, by + 122, halfW, 44, CA_SkinDefault);
    button(r, rx + halfW + 12, by + 122, halfW, 44, "换下一个皮肤  R", 0, false, true, 2.0f);
    addZone(rx + halfW + 12, by + 122, halfW, 44, CA_SkinNext);
    text(r, rx, by + 180, 1.6f, "皮肤要求：64×64 像素 PNG 图片；导入后复制到 mytm_data/skins/ 并立即应用。", Muted);
    text(r, rx, by + 206, 1.6f, "也可以直接把 PNG 放进 mytm_data/skins/ 后重新打开本页。", Muted);
    if (hudMsgT > 0) text(r, rx, by + 238, 1.7f, hudMsg, Gold);
    rect(r, 0, h - 30, w, 30, Border, 0.8f);
    text(r, 20, h - 24, 1.6f, mytm::kCopyright, Muted);
    r.uiEnd();
}

// ---------- 游戏内背包、合成与工作台 ----------
void App::openInventory(bool withTable) {
    invOpen = true;
    invOpenTable = withTable;
    heldId = -1; heldCount = 0;
    glfwSetInputMode(win, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    haveMouse = false;
    audio.play(mytm::Sfx::Click);
    if (withTable) notice("已靠近工作台：可合成木/石剑、镐、斧");
}

void App::returnHeld() {
    if (heldId >= 0 && heldCount > 0) inv.add(heldId, heldCount);
    heldId = -1; heldCount = 0;
}

void App::closeInventory() {
    returnHeld();
    invOpen = false;
    invOpenTable = false;
    glfwSetInputMode(win, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    haveMouse = false;
    audio.play(mytm::Sfx::Back);
}

void App::invClickSlot(int idx) {
    if (idx < 0 || idx >= Inventory::SLOTS) return;
    ItemSlot& s = inv.slot(idx);
    if (heldId < 0 || heldCount <= 0) {
        if (!s.empty()) {
            heldId = s.id; heldCount = s.count;
            s.clear();
            audio.play(mytm::Sfx::Click);
        }
        return;
    }
    if (s.empty()) {
        s.id = heldId; s.count = heldCount;
        heldId = -1; heldCount = 0;
        audio.play(mytm::Sfx::Click);
        return;
    }
    if (s.id == heldId) {
        int maxS = mytm::itemMaxStack(heldId);
        int k = std::min(heldCount, maxS - s.count);
        if (k > 0) {
            s.count += k; heldCount -= k;
            if (heldCount <= 0) { heldId = -1; heldCount = 0; }
            audio.play(mytm::Sfx::Click);
        }
        return;
    }
    std::swap(s.id, heldId);
    std::swap(s.count, heldCount);
    audio.play(mytm::Sfx::Click);
}

void App::doCraft(int idx) {
    const auto& rs = mytm::recipes();
    if (idx < 0 || idx >= (int)rs.size()) return;
    const Recipe& rc = rs[idx];
    if (rc.needTable && !(mytm::craftingTableNear(world, player.pos))) {
        notice("需要靠近工作台：先合成工作台并放在身边（4 格内）");
        audio.play(mytm::Sfx::Error);
        return;
    }
    if (!mytm::recipeCraftable(rc, inv)) {
        notice("材料不足：" + mytm::recipeNeedsText(rc));
        audio.play(mytm::Sfx::Error);
        return;
    }
    for (int i = 0; i < rc.nIn; ++i) inv.take(rc.in[i], rc.inCount[i]);
    int added = inv.add(rc.out, rc.outCount);
    notice(std::string("合成 ") + mytm::itemName(rc.out) + " ×" + std::to_string(added));
    audio.play(mytm::Sfx::Success);
}

void App::saveInventoryToCurrent() {
    currentSave.inventory = inv.serialize();
    currentSave.hunger = hunger;
    currentSave.food = food;
    currentSave.health = std::max(0, player.health);
}

void App::uiInventory() {
    using namespace mytm::Bk;
    r.uiBegin();
    rect(r, 0, 0, w, h, {0.0f, 0.0f, 0.0f}, 0.55f);
    float pw = 1040.0f, ph = 600.0f;
    float px = (w - pw) * 0.5f, py = (h - ph) * 0.5f;
    box(r, px, py, pw, ph, PanelDark, Border, 0.98f);
    rect(r, px + 2, py + 2, pw - 4, 44, Header);
    text(r, px + 18, py + 12, 2.4f, "背包与合成", White);
    bool table = mytm::craftingTableNear(world, player.pos);
    std::string tstate = table ? "工作台已连接：可合成剑 / 镐 / 斧" : "靠近工作台可解锁工具合成";
    text(r, px + 236, py + 18, 1.6f, tstate, table ? GreenHover : Muted);
    button(r, px + pw - 140, py + 7, 124, 34, "关闭 E", 0, false, true, 1.6f);
    addZone(px + pw - 140, py + 7, 124, 34, CA_InvClose);

    // 左：配方列表（点击合成）
    float lx = px + 16, lw = 464.0f;
    section(r, lx, py + 54, lw, "合成配方（点击即可合成）");
    const auto& rs = mytm::recipes();
    for (int i = 0; i < (int)rs.size(); ++i) {
        const Recipe& rc = rs[i];
        float ry = py + 92 + i * 52.0f;
        bool have = mytm::recipeCraftable(rc, inv);
        bool tableOk = !rc.needTable || table;
        bool can = have && tableOk;
        r.uiRect(lx, ry, lw, 48, can ? 0.24f : 0.17f, can ? 0.26f : 0.17f, can ? 0.24f : 0.18f, 0.96f);
        r.uiRect(lx, ry, 4, 48, can ? 0.36f : 0.30f, can ? 0.85f : 0.30f, can ? 0.28f : 0.30f, 0.95f);
        drawItemIcon(r, lx + 12, ry + 7, 34, rc.out, can ? 1.0f : 0.55f, 1.0f);
        text(r, lx + 56, ry + 6, 1.8f, std::string(mytm::itemName(rc.out)) + " ×" + std::to_string(rc.outCount),
             can ? White : Muted);
        text(r, lx + 56, ry + 28, 1.3f, mytm::recipeNeedsText(rc), Muted);
        std::string st = !tableOk ? "需要工作台" : (have ? "可合成" : "材料不足");
        float sw = textWidth(st, 1.4f);
        mytm::Color stc = !tableOk ? mytm::Color{0.90f, 0.50f, 0.34f}
                                   : (have ? mytm::Color{0.62f, 0.90f, 0.55f} : mytm::Color{0.62f, 0.62f, 0.62f});
        text(r, lx + lw - sw - 12, ry + 17, 1.4f, st, stc);
        addZone(lx, ry, lw, 48, CA_InvCraft, i);
    }
    text(r, lx, py + ph - 42, 1.5f, "4 木板 → 工作台；工作台放在身边 4 格内即可合成工具。", Muted);

    // 右：背包 27 格 + 快捷栏 10 格
    float rx = px + 496, rw = 528.0f;
    section(r, rx, py + 54, rw, "背包（27 格）");
    const float bs = 52.0f, bgap = 4.0f;
    float bx0 = rx + (rw - (9 * bs + 8 * bgap)) * 0.5f;
    auto drawSlot = [&](int idx, float x, float y, float cs, bool hot) {
        const ItemSlot& s = inv.slot(idx);
        r.uiRect(x, y, cs, cs, 0.06f, 0.06f, 0.07f, 0.96f);
        r.uiRect(x + 2, y + 2, cs - 4, cs - 4, 0.24f, 0.24f, 0.26f, 0.96f);
        r.uiRect(x + 2, y + 2, cs - 4, 2, 0.42f, 0.42f, 0.44f, 0.65f);
        if (!s.empty()) {
            drawItemIcon(r, x + 7, y + 7, cs - 14, s.id, 1.0f, 1.0f);
            if (s.count > 1) {
                std::string ct = std::to_string(s.count);
                float tw = textWidth(ct, 1.3f);
                text(r, x + cs - tw - 5, y + cs - 18, 1.3f, ct, {1.0f, 1.0f, 1.0f});
            }
        }
        if (hot && idx == inv.selected) {
            r.uiRect(x - 2, y - 2, cs + 4, 2, 0.36f, 0.85f, 0.28f, 1.0f);
            r.uiRect(x - 2, y + cs, cs + 4, 2, 0.36f, 0.85f, 0.28f, 1.0f);
            r.uiRect(x - 2, y - 2, 2, cs + 4, 0.36f, 0.85f, 0.28f, 1.0f);
            r.uiRect(x + cs, y - 2, 2, cs + 4, 0.36f, 0.85f, 0.28f, 1.0f);
        }
        addZone(x, y, cs, cs, CA_InvSlot, idx);
    };
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 9; ++col)
            drawSlot(Inventory::HOTBAR + row * 9 + col,
                     bx0 + col * (bs + bgap), py + 90 + row * (bs + bgap), bs, false);

    float hy = py + 90 + 3 * (bs + bgap) + 6;
    section(r, rx, hy, rw, "快捷栏（游戏内按 1-0 或滚轮选中）");
    const float hs = 46.0f, hgap = 4.0f;
    float hx0 = rx + (rw - (10 * hs + 9 * hgap)) * 0.5f;
    for (int i = 0; i < Inventory::HOTBAR; ++i)
        drawSlot(i, hx0 + i * (hs + hgap), hy + 38, hs, true);

    float fy = hy + 94;
    std::string heldTxt = (heldId >= 0 && heldCount > 0)
        ? ("手中：" + mytm::itemName(heldId) + " ×" + std::to_string(heldCount) + "（点击格子放下或交换）")
        : "点击物品格：拿起 / 放下 / 合并 / 交换";
    text(r, rx, fy, 1.6f, heldTxt, heldId >= 0 ? Gold : Muted);
    button(r, rx, fy + 30, 220, 40, "放回手中物品", 0, false, heldId >= 0, 1.8f);
    addZone(rx, fy + 30, 220, 40, CA_InvDrop);
    button(r, rx + 236, fy + 30, 260, 40, "领取全套方块与工具", 1, false, player.mode == mytm::GameMode::Creative, 1.8f);
    addZone(rx + 236, fy + 30, 260, 40, CA_InvGive);
    text(r, rx, fy + 84, 1.5f, "创造模式：可领取全套方块与工具；生存模式：砍树、挖矿收集材料。", Muted);
    text(r, rx, fy + 108, 1.5f, "工具用途：斧头砍树更快，镐子挖石更快，剑伤害更高。", Muted);

    // 手中物品跟随鼠标
    if (heldId >= 0 && heldCount > 0) {
        drawItemIcon(r, mx - 20, my - 20, 40, heldId, 1.0f, 0.95f);
        if (heldCount > 1) text(r, mx + 4, my + 8, 1.4f, std::to_string(heldCount), {1.0f, 1.0f, 1.0f});
    }
    r.uiEnd();
}

// ---------- 画质档位与天空细节 ----------
void App::applyQuality() {
    r.setGrade(gradeAmt());
    static const float nearD[4] = {16.0f, 20.0f, 24.0f, 28.0f};
    static const float farD[4]  = {52.0f, 68.0f, 86.0f, 105.0f};
    int q = std::max(0, std::min(3, quality));
    r.setFog(nearD[q], farD[q]);
}

// 2D 天空层（3D 之前绘制）：渐变 + 云层 / 日月 / 星空 / 晨昏暖光
void App::drawSkyPic(float sr, float sg, float sb) {
    if (w <= 0 || h <= 0) return;
    r.uiBegin();
    const int bands = 20;
    for (int i = 0; i < bands; ++i) {
        float t = (float)i / (bands - 1);
        r.uiRect(0, (float)h * i / bands, (float)w, (float)h / bands + 1.0f,
                 sr * (0.72f + 0.42f * t), sg * (0.80f + 0.30f * t), sb * (0.88f + 0.18f * t));
    }
    int detail = skyDetail(quality);
    float a = timeOfDay * 2.0f * PI;
    float elev = std::sin(a);
    float day = elev > 0.0f ? elev : 0.0f;
    float night = elev < 0.0f ? -elev : 0.0f;
    // 晨昏暖光（日出日落时地平线泛橙）
    if (detail >= 2 && std::fabs(elev) < 0.45f) {
        float warm = 1.0f - std::fabs(elev) / 0.45f;
        for (int i = 0; i < 5; ++i) {
            float t = (float)i / 5.0f;
            float y = h * (0.62f + 0.09f * i);
            r.uiRect(0, y, (float)w, h * 0.1f + 1.0f, 0.98f, 0.55f + 0.18f * t, 0.25f + 0.2f * t, 0.20f * warm * (1.0f - t * 0.7f));
        }
    }
    // 日月（方块风格）
    if (detail >= 2) {
        float arc = std::fmod(timeOfDay + 0.25f, 1.0f);       // 0..1 东升西落
        float cx = w * (0.12f + 0.76f * arc);
        float cy = h * (0.34f - 0.22f * std::sin(arc * PI));
        if (day > 0.02f) {
            float s = 46.0f;
            r.uiRect(cx - s * 0.5f - 8, cy - s * 0.5f - 8, s + 16, s + 16, 1.0f, 0.92f, 0.55f, 0.16f * day);
            r.uiRect(cx - s * 0.5f, cy - s * 0.5f, s, s, 1.0f, 0.90f, 0.42f, 0.95f * day);
            r.uiRect(cx - s * 0.5f + 6, cy - s * 0.5f + 6, s - 12, s - 12, 1.0f, 0.97f, 0.70f, 0.95f * day);
        } else if (night > 0.02f) {
            float s = 38.0f;
            r.uiRect(cx - s * 0.5f, cy - s * 0.5f, s, s, 0.88f, 0.90f, 0.96f, 0.92f * night);
            r.uiRect(cx - s * 0.5f + 8, cy - s * 0.5f + 9, 10, 10, 0.72f, 0.75f, 0.82f, 0.85f * night);
            r.uiRect(cx + 4, cy - 2, 8, 8, 0.72f, 0.75f, 0.82f, 0.85f * night);
            r.uiRect(cx - 4, cy + 8, 6, 6, 0.76f, 0.79f, 0.86f, 0.80f * night);
        }
        // 星空
        if (night > 0.25f) {
            for (int i = 0; i < 48; ++i) {
                unsigned hsh = (unsigned)i * 2654435761u + 97u;
                float sx = (float)(hsh % 1000u) / 1000.0f * w;
                float sy = (float)((hsh >> 10) % 1000u) / 1000.0f * h * 0.62f;
                float tw = 0.55f + 0.45f * std::sin(menuT * 1.6f + i * 1.3f);
                float sz = (i % 5 == 0) ? 3.5f : 2.5f;
                r.uiRect(sx, sy, sz, sz, 0.95f, 0.96f, 1.0f, night * (0.35f + 0.55f * tw));
            }
        }
    }
    // 云层（方块云，随时间缓慢飘动）
    if (detail >= 1) {
        float drift = menuT * 3.2f;
        for (int i = 0; i < 9; ++i) {
            float cw = 90.0f + (i % 3) * 46.0f;
            float x = std::fmod(i * 197.0f + drift, w + cw * 2.0f) - cw;
            float y = h * (0.07f + 0.045f * (i % 4));
            float al = day > 0.05f ? 0.55f : 0.20f;
            r.uiRect(x, y, cw, 20.0f, 1.0f, 1.0f, 1.0f, al);
            r.uiRect(x + 18, y + 20, cw * 0.62f, 14.0f, 1.0f, 1.0f, 1.0f, al * 0.85f);
            r.uiRect(x + cw * 0.35f, y - 10, cw * 0.42f, 12.0f, 1.0f, 1.0f, 1.0f, al * 0.9f);
        }
    }
    r.uiEnd();
}

void App::rebuildWorld() {
    for (auto& m : chunkMeshes) r.destroyMesh(m);
    chunkMeshes.clear();
    int mode = meshMode();
    for (int cz = 0; cz < World::CZ; ++cz)
        for (int cx = 0; cx < World::CX; ++cx)
            chunkMeshes.push_back(r.createMesh(Mesher::buildChunk(world, cx, cz, mode)));
}

// 真实游戏画面预览：按当前种子实际生成世界、建筑与生物，用同一套渲染管线实时出图
void App::ensurePreview() {
    if (previewBuilt && previewSeed == createSeed && previewStruct == createStructSpawn &&
        previewMobsOn == createMobSpawn && previewExp == createExpStructures) return;
    previewBuilt = true;
    previewSeed = createSeed;
    previewStruct = createStructSpawn;
    previewMobsOn = createMobSpawn;
    previewExp = createExpStructures;
    for (auto& m : previewMeshes) r.destroyMesh(m);
    previewMeshes.clear();
    previewWorld = World(createSeed, true);
    if (createStructSpawn || createExpStructures) generateStructures(previewWorld, createSeed);
    if (createExpStructures) generateStructures(previewWorld, createSeed * 2654435761u + 91u);
    int mode = meshMode();
    for (int cz = 0; cz < World::CZ; ++cz)
        for (int cx = 0; cx < World::CX; ++cx)
            previewMeshes.push_back(r.createMesh(Mesher::buildChunk(previewWorld, cx, cz, mode)));
    previewMobs = createMobSpawn
        ? spawnMobs(previewWorld, createSeed ? createSeed + 77u : 77u, rules.mobSpawn,
                    createExpMobs ? 22 : 14)
        : std::vector<Mob>{};
}

void App::drawPreview3D(float px, float py, float pw, float ph) {
    int ix = (int)px, iy = (int)py, iw = (int)pw, ih = (int)ph;
    if (iw <= 0 || ih <= 0) return;
    glEnable(GL_SCISSOR_TEST);
    glScissor(ix, h - (iy + ih), iw, ih);
    glViewport(ix, h - (iy + ih), iw, ih);
    float sr = 0.53f, sg = 0.72f, sb = 0.95f;
    r.setLight(1.0f);
    r.setSky(sr, sg, sb);
    glClearColor(sr, sg, sb, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    // 以出生点为中心、从高处俯瞰真实地形
    Vec3 sp = previewWorld.findSpawn();
    Vec3 eye(sp.x - 9.0f, sp.y + 15.0f, sp.z + 21.0f);
    Vec3 target(sp.x, sp.y - 3.0f, sp.z);
    Mat4 proj = Mat4::perspective(58.0f * PI / 180.0f, pw / ph, 0.2f, 180.0f);
    Mat4 vp = proj * Mat4::lookAt(eye, target, Vec3(0, 1, 0));
    Mat4 id = Mat4::identity();
    for (auto& m : previewMeshes) r.drawMesh(m, atlasTex, id, vp);
    for (const Mob& m : previewMobs) {
        Mat4 base = Mat4::translate(m.pos) * Mat4::rotateY(PI - m.yaw);
        auto it = mobMeshes.find(m.species);
        if (it == mobMeshes.end()) continue;
        std::vector<AnimPose> poses(7);
        float sw = std::sin(menuT * 2.2f + (float)(m.seed % 17) * 0.4f) * 0.32f;
        poses[2].rx = sw; poses[3].rx = -sw;
        poses[4].rx = -sw * 0.9f; poses[5].rx = sw * 0.9f;
        poses[6].rx = std::sin(menuT * 1.7f + (float)(m.seed % 11)) * 0.2f;
        drawParts(it->second, mobTex, base, vp, poses);
    }
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, w, h);
}

// 存档真实截图缩略图：读取 / 缓存 / 退出时抓帧
void App::loadThumbs() {
    for (auto& kv : thumbTex) glDeleteTextures(1, &kv.second);
    thumbTex.clear();
    for (const auto& s : saves) {
        std::string path = std::string(mytm::SaveStore::dir()) + "/" +
                           mytm::SaveStore::safeName(s.name) + "/thumb.png";
        int tw = 0, th = 0, comp = 0;
        unsigned char* data = stbi_load(path.c_str(), &tw, &th, &comp, 4);
        if (!data) continue;
        thumbTex[s.name] = r.createTexture(data, tw, th);
        stbi_image_free(data);
    }
}

void App::captureThumb(const std::string& saveName) {
    if (w <= 0 || h <= 0) return;
    std::string dir = std::string(mytm::SaveStore::dir()) + "/" + mytm::SaveStore::safeName(saveName);
    std::error_code ec;
    fs::create_directories(dir, ec);
    int tw = 320, th = 180;
    std::vector<unsigned char> pix((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pix.data());
    std::vector<unsigned char> small((size_t)tw * th * 3);
    for (int y = 0; y < th; ++y) {
        int sy = (int)((long)(th - 1 - y) * h / th);   // 第 0 行 = 画面顶部
        for (int x = 0; x < tw; ++x) {
            int sx = (int)((long)x * w / tw);
            size_t s = ((size_t)sy * w + sx) * 3;
            size_t d = ((size_t)y * tw + x) * 3;
            small[d] = pix[s]; small[d + 1] = pix[s + 1]; small[d + 2] = pix[s + 2];
        }
    }
    stbi_write_png((dir + "/thumb.png").c_str(), tw, th, 3, small.data(), tw * 3);
    if (thumbTex.count(saveName)) { glDeleteTextures(1, &thumbTex[saveName]); thumbTex.erase(saveName); }
    std::vector<unsigned char> rgba((size_t)tw * th * 4);
    for (int i = 0; i < tw * th; ++i) {
        rgba[i * 4] = small[i * 3]; rgba[i * 4 + 1] = small[i * 3 + 1];
        rgba[i * 4 + 2] = small[i * 3 + 2]; rgba[i * 4 + 3] = 255;
    }
    thumbTex[saveName] = r.createTexture(rgba.data(), tw, th);
}

void App::refreshSaves() {
    auto list = mytm::SaveStore::list();
    if (list.empty()) {
        mytm::SaveInfo def;
        def.name = "默认世界";
        def.seed = 20261227u;
        def.mode = mytm::GameMode::Survival;
        mytm::SaveStore::create(def);
        list = mytm::SaveStore::list();
    }
    saves = list;
    loadThumbs();
}

void App::refreshPicker() {
    pickerFiles.clear();
    pickerDir = std::string(mytm::ModManager::dataDir()) + "/inbox";
    std::vector<std::string> dirs = {pickerDir, ".", "examples", "assets/skins",
                                     std::string(mytm::ModManager::dataDir()) + "/skins",
                                     std::string(mytm::ModManager::modsDir()),
                                     std::string(mytm::ModManager::loadersDir())};
    for (const auto& d : dirs) {
        std::error_code ec;
        if (!fs::exists(d, ec)) continue;
        for (auto& e : fs::directory_iterator(d, ec)) {
            if (!e.is_regular_file()) continue;
            if (mytm::ModManager::extOf(e.path().string()) != pickerExt) continue;
            std::string p = e.path().string();
            if (std::find(pickerFiles.begin(), pickerFiles.end(), p) == pickerFiles.end())
                pickerFiles.push_back(p);
        }
    }
    std::sort(pickerFiles.begin(), pickerFiles.end());
    pickerSel = std::min(pickerSel, std::max(0, (int)pickerFiles.size() - 1));
}

void App::startSave(const mytm::SaveInfo& s) {
    currentSave = s;
    mods.setExperimental(s.expLoader);   // 实验性玩法：放开高开放度模组键
    audio.setPcmGain(s.expVoice ? 1.65f : 1.0f);
    mods.setEnabled(s.mods);
    applyRules();
    world = World(s.seed, true);
    sites = s.structureSpawn ? generateStructures(world, s.seed) : std::vector<StructureSite>{};
    if (s.expStructures) {
        // 实验性玩法：额外生成一组自然建筑
        auto more = generateStructures(world, s.seed * 2654435761u + 91u);
        sites.insert(sites.end(), more.begin(), more.end());
    }
    for (const auto& d : s.edits) world.setBlock(d.x, d.y, d.z, d.block);
    rebuildWorld();
    mobTarget = s.mobSpawn ? (s.expMobs ? 24 : 16) : 0;
    mobs = s.mobSpawn ? spawnMobs(world, s.seed ? s.seed + 77u : 77u, rules.mobSpawn, mobTarget)
                      : std::vector<Mob>{};
    mobRespawnT = 8.0f;
    // 背包与快捷栏：读取存档中的 37 格物品；新存档按模式给初始物品
    inv.clear();
    bool invEmpty = true;
    if (!s.inventory.empty()) {
        inv.deserialize(s.inventory);
        for (int i = 0; i < Inventory::SLOTS; ++i)
            if (!inv.slot(i).empty()) { invEmpty = false; break; }
    }
    if (invEmpty) {
        if (s.mode == mytm::GameMode::Creative) {
            // 创造：全套方块与工具，随意建造
            for (int id = 1; id < BLOCK_COUNT; ++id) inv.add(id, 64);
            for (int id = BLOCK_COUNT; id < mytm::ITEM_COUNT; ++id) inv.add(id, 1);
        } else {
            // 生存新存档：给 4 个原木，可合成木板 → 工作台 → 木棍与工具
            inv.add(WOOD, 4);
        }
    }
    inv.selected = 0;
    heldId = -1; heldCount = 0;
    invOpen = false; invOpenTable = false;
    food = s.food > 0 ? s.food : 3;
    hunger = s.hunger > 0.0f ? s.hunger : 20.0f;
    regenT = 0.0f; hungerHurtT = 0.0f; breakT = 0.0f; breakX = -1;
    xp = 0;
    player = Player();
    player.mode = s.mode;
    player.cheatFly = s.cheats && s.flyInCheats;
    player.health = s.health > 0 ? s.health : 20;
    player.walkAmpScale = rules.playerWalkAmp;
    player.speedScale = rules.playerSpeed;
    player.jumpVel = rules.playerJump;
    player.gravity = rules.playerGravity;
    player.pos = world.findSpawn();
    player.yaw = 0.9f;
    player.pitch = -0.12f;
    thirdPerson = false;
    chatOpen = false;
    chatBuf.clear();
    state = 2;
    glfwSetInputMode(win, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    haveMouse = false;
    notice(std::string("已进入：") + s.name + " · " + mytm::modeName(s.mode), 3.5f);
    audio.play(mytm::Sfx::Success);
    // 进入世界的真实画面即作为存档缩略图（隐藏 HUD 抓纯场景）
    thumbMode = true;
    render();
    captureThumb(s.name);
    thumbMode = false;
}

void App::drawParts(const std::vector<AnimPart>& parts, unsigned tex, const Mat4& base,
                    const Mat4& vp, const std::vector<AnimPose>& poses) {
    for (size_t i = 0; i < parts.size(); ++i) {
        Mat4 m = base;
        if (i < poses.size()) {
            AnimPose& a = (AnimPose&)poses[i];
            if (a.rx != 0.0f || a.ry != 0.0f || a.rz != 0.0f)
                m = base * pivotPose(parts[i].pivot, a);
        }
        r.drawMesh(parts[i].mesh, tex, m, vp);
    }
}

void App::render() {
    r.setViewport(w, h);
    zones.clear();
    if (state == -1) { uiLoading(); return; }
    if (state == 60) uiGate();
    else if (state == 0) uiMenu();
    else if (state == 1) uiSettings();
    else if (state == 3) uiLan();
    else if (state == 6) uiSkins();
    else if (state == 10) uiSaves();
    else if (state == 11) uiCreateSave();
    else if (state == 20) uiMods();
    else if (state == 21) uiModDetail();
    else if (state == 30) uiLoaders();
    else if (state == 31) uiLoaderDetail();
    else if (state == 40) uiTutorial();
    else if (state == 41) uiPicker();
    else if (state == 50) { uiGame(); uiPause(); }
    else uiGame();
    if (state == 2 && invOpen) uiInventory();
}


// ---------- OLKM 登录入口 ----------
void App::checkAccount() {
    if (state == 60 && account.loginState() == 3) {
        state = 0;
        guestMode = false;
        notice(std::string("OLKM 登录成功：") + account.nickname() + "，已解锁永久游玩", 5.0f);
        audio.play(mytm::Sfx::Success);
    }
}

void App::flushGuest() {
    if (guestAccMs > 0.0) {
        account.addGuestMs(guestAccMs);
        guestAccMs = 0.0;
    }
}

void App::uiGate() {
    using namespace mytm::Bk;
    r.setLight(1.0f);
    r.clear(0.06f, 0.10f, 0.07f);
    r.uiBegin();
    for (int i = 0; i < 20; ++i) {
        float t = i / 19.0f;
        r.uiRect(0, (float)h * i / 20.0f, (float)w, (float)h / 20.0f + 1.0f,
                 0.05f + 0.04f * t, 0.10f + 0.10f * t, 0.06f + 0.04f * t);
    }
    r.uiEnd();
    r.uiBegin();
    textCShadow(r, w * 0.5f, 56, 8.0f, "MYTM", White);
    textCShadow(r, w * 0.5f, 132, 2.2f, "MOUSTACHE STUDIO", {0.95f, 0.95f, 0.95f});
    float cw = 680.0f, cx = w * 0.5f - cw * 0.5f, cy = 172.0f;
    panel(cx, cy, cw, 326.0f, 0.80f);
    rect(r, cx, cy, cw, 2, Green, 0.9f);
    textC(r, w * 0.5f, cy + 16, 2.6f, "OLKM 账号登录", White);
    textC(r, w * 0.5f, cy + 58, 1.7f, "登录 OLKM 账号后永久游玩 · 游客模式仅可试玩 5 分钟", Muted);
    bool waiting = (account.loginState() == 1 || account.loginState() == 2);
    float bw = 460.0f, bx = w * 0.5f - bw * 0.5f;
    button(r, bx, cy + 96, bw, 56, waiting ? "等待浏览器授权…" : "使用 OLKM 账号登录", 1, waiting, true, 2.4f);
    addZone(bx, cy + 96, bw, 56, CA_GateLogin, 0);
    double remain = account.guestRemainMs() - guestAccMs;
    bool ex = remain <= 0.0;
    std::string gl = ex ? std::string("游客试玩已用完")
                        : ("游客试玩（剩余 " + mytm::Account::fmtRemain(remain) + "）");
    button(r, bx, cy + 166, bw, 48, gl, 0, false, true, 2.0f);
    addZone(bx, cy + 166, bw, 48, CA_GateGuest, 0);
    std::string st;
    mytm::Color sc{0.80f, 0.86f, 0.80f};
    if (account.loginState() == 1) st = "已打开浏览器，请在浏览器中完成 OLKM 登录授权后返回游戏";
    else if (account.loginState() == 2) st = "正在向 OLKM 验证登录…";
    else if (account.loginState() == 4) { st = "登录失败：" + account.loginError(); sc = {1.0f, 0.56f, 0.48f}; }
    if (!st.empty()) textC(r, w * 0.5f, cy + 236, 1.6f, clipText(st, cw - 30.0f, 1.6f), sc);
    else textC(r, w * 0.5f, cy + 236, 1.5f, "OLKM 付费应用 ¥6.50：在 OLKM 授权页输入兑换码即可解锁", Muted);
    textC(r, w * 0.5f, cy + 268, 1.4f, "登录一次后永久有效 · 游客已用时长会累计，重启不会清零", Muted);
    if (hudMsgT > 0 && !hudMsg.empty())
        textC(r, w * 0.5f, cy + 298, 1.5f, clipText(hudMsg, cw - 30.0f, 1.5f), {0.98f, 0.84f, 0.34f});
    rect(r, 0, h - 44, w, 44, Border, 0.78f);
    rect(r, 0, h - 44, w, 2, Green, 0.70f);
    text(r, 24, h - 31, 1.8f, mytm::kCopyright, White);
    textC(r, w * 0.5f, h - 31, 1.5f, "Enter 登录 · S / 空格 游客试玩 · 也可鼠标点击", Muted);
    r.uiEnd();
}

// ---------- 主界面（基岩版石砖全景 + 居中描边按钮） ----------
void App::uiMenu() {
    using namespace mytm::Bk;
    float sr, sg, sb;
    sky(sr, sg, sb);
    r.setLight(1.0f);
    r.clear(sr, sg, sb);
    // 全景天空渐变
    r.uiBegin();
    for (int i = 0; i < 20; ++i) {
        float t = i / 19.0f;
        r.uiRect(0, (float)h * i / 20.0f, (float)w, (float)h / 20.0f + 1.0f,
                 sr * (0.66f + 0.38f * t), sg * (0.76f + 0.28f * t), sb * (0.86f + 0.16f * t));
    }
    r.uiEnd();
    // 方块世界全景 + 玩家与多种生物
    Mat4 proj = Mat4::perspective(46.0f * PI / 180.0f, (float)w / h, 0.1f, 60.0f);
    Mat4 view = Mat4::lookAt(Vec3(0.0f, 2.6f, 8.8f), Vec3(-0.6f, 0.85f, 0.0f), Vec3(0, 1, 0));
    Mat4 vp = proj * view;
    r.drawMesh(pedestal, atlasTex, Mat4::identity(), vp);
    Mat4 pbase = Mat4::translate(Vec3(-3.2f, 0.0f, 0.3f)) * Mat4::rotateY(menuT * 0.45f + 0.4f);
    drawParts(playerParts, skinTex, pbase, vp, player.pose());
    const Species show[4] = {Species::Sheep, Species::Pig, Species::Cow, Species::Chicken};
    const float sx[4] = {2.35f, 3.45f, 4.55f, 5.05f};
    const float sz[4] = {-0.7f, 0.45f, -0.85f, 0.75f};
    for (int i = 0; i < 4; ++i) {
        float bob = std::sin(menuT * 2.0f + i) * 0.03f;
        Mat4 b = Mat4::translate(Vec3(sx[i], bob, sz[i])) * Mat4::rotateY(std::sin(menuT * 0.6f + i) * 0.5f + 2.6f);
        float sw = std::sin(menuT * 3.0f + i * 1.7f) * 0.45f;
        std::vector<AnimPose> poses(7);
        if (show[i] == Species::Chicken) {
            poses[2].rx = std::sin(menuT * 7.0f + i) * 0.35f;
            poses[3].rx = -poses[2].rx;
            poses[4].rx = sw; poses[5].rx = -sw;
        } else {
            poses[2].rx = sw; poses[3].rx = -sw;
            poses[4].rx = -sw; poses[5].rx = sw;
            poses[1].rx = std::max(0.0f, -sw) * 0.6f;
        }
        poses[6].rx = std::sin(menuT * 2.4f + i) * 0.22f;
        drawParts(mobMeshes[show[i]], mobTex, b, vp, poses);
    }

    r.uiBegin();
    // 中央标题（基岩版大号粗体带阴影）
    textCShadow(r, w * 0.5f, 34, 8.0f, rules.menuTitle, White);
    textCShadow(r, w * 0.5f, 102, 2.0f, rules.menuSubtitle, {0.95f, 0.95f, 0.95f});
    {
        std::string acct = account.loggedIn()
            ? ("OLKM 已登录：" + account.nickname() + "（永久游玩）")
            : ("游客试玩 · 剩余 " + mytm::Account::fmtRemain(std::max(0.0, account.guestRemainMs() - guestAccMs)));
        text(r, w - textWidth(acct, 1.6f) - 20, 14, 1.6f, acct, account.loggedIn() ? GreenHover : White);
    }
    // 中央竖排按钮列
    const char* items[8] = {
        "开始游戏", "局域网联机", "模组管理", "自定义加载器",
        "自定义皮肤（导入）", "设置", "教程与关于", "退出游戏",
    };
    float bx = w * 0.5f - 230.0f, bw = 460.0f;
    for (int i = 0; i < 8; ++i) {
        float by = 148 + i * 56.0f;
        bool sel = menuSel == i;
        button(r, bx, by, bw, 48, items[i], i == 0 ? 1 : 0, sel, true, 2.7f);
        if (i == 4) {
            // 皮肤导入入口加醒目金色角标
            r.uiRect(bx + bw - 58, by + 14, 46, 20, 0.80f, 0.62f, 0.18f, 0.96f);
            r.uiRect(bx + bw - 58, by + 14, 46, 2, 0.98f, 0.86f, 0.42f, 0.95f);
            textC(r, bx + bw - 35, by + 18, 1.3f, "NEW", mytm::Color{0.12f, 0.10f, 0.08f});
        }
        addZone(bx, by, bw, 48, CA_Menu, i);
    }
    // 底部版权条
    rect(r, 0, h - 44, w, 44, Border, 0.78f);
    rect(r, 0, h - 44, w, 2, Green, 0.70f);
    text(r, 24, h - 31, 1.8f, mytm::kCopyright, White);
    textC(r, w * 0.5f, h - 31, 1.6f, "W/S 选择   Enter 确认   也可鼠标点击", Muted);
    const mytm::LoaderInfo* ld = mods.activeLoader();
    std::string info = std::string("加载器: ") + (ld ? ld->name : "FHL") +
                       " · 模组 " + std::to_string((int)mods.enabled().size()) +
                       " · " + qualityName(quality);
    text(r, w - textW(info, 1.6f) - 24, h - 31, 1.6f, info, Muted);
    if (hudMsgT > 0) {
        box(r, w * 0.5f - 280, h - 92, 560, 38, PanelDark, Border, 0.94f);
        textC(r, w * 0.5f, h - 83, 1.9f, hudMsg, Gold);
    }
    r.uiEnd();
}

// ---------- 设置（基岩版左侧分类 + 右侧分组） ----------
void App::uiSettings() {
    using namespace mytm::Bk;
    r.setLight(1.0f);
    r.clear(0.14f, 0.14f, 0.14f);
    r.uiBegin();
    titleBar(r, 0, 0, w, "设置");
    addZone(12, 10, 44, 34, CA_Back);
    float sy = 56, sh = h - 56;
    rect(r, 0, sy, 290, sh, Sidebar);
    const char* tabs[4] = {"视频与显示", "声音", "游戏", "关于与版权"};
    const int icons[4] = {2, 12, 0, 9};
    for (int i = 0; i < 4; ++i) {
        float ty = sy + i * 64;
        tabButton(r, 0, ty, 290, 64, icons[i], tabs[i], settingsSel == i);
        addZone(0, ty, 290, 64, CA_SettingsRow, i);
    }
    float rx = 306, rw = w - 322;
    if (settingsSel == 0) {
        section(r, rx, sy + 12, rw, "画面");
        settingRow(r, rx, sy + 56, rw, "画质档位", "流畅 / 均衡 / 精细 / 极致：影响渲染距离、天空云日星空与调色");
        button(r, rx + rw - 310, sy + 58, 296, 40,
               std::string("画质: ") + qualityName(quality), 0, false, true, 2.0f);
        addZone(rx + rw - 310, sy + 58, 296, 40, CA_SettingsToggle, 0);
        settingRow(r, rx, sy + 120, rw, "光线追踪", "开启柔和反射与雾效（性能开销较高）");
        toggle(r, rx + rw - 90, sy + 130, 62, 28, raytrace);
        addZone(rx + rw - 120, sy + 120, 110, 48, CA_SettingsToggle, 1);
        settingRow(r, rx, sy + 184, rw, "视野角度", "第一人称可见角度");
        segmented(r, rx + rw - 380, sy + 190, 366, 40, {"60", "70", "80", "90"}, fovIdx);
        for (int i = 0; i < 4; ++i) addZone(rx + rw - 380 + i * 92, sy + 190, 88, 40, CA_SettingsToggle, 10 + i);
        section(r, rx, sy + 256, rw, "视角");
        settingRow(r, rx, sy + 300, rw, "默认第一人称", "游戏中可随时按 F5 或点击右上角按钮切换视角");
        button(r, rx + rw - 270, sy + 306, 256, 40, thirdPerson ? "第三人称" : "第一人称", 0, false, true, 2.0f);
        addZone(rx + rw - 270, sy + 306, 256, 40, CA_HudView);
    } else if (settingsSel == 1) {
        section(r, rx, sy + 12, rw, "音量");
        settingRow(r, rx, sy + 56, rw, "主音量", "脚步、挖掘、放置、聊天与语音提示音");
        int volStep = (int)std::lround(audio.volume() * 4.0f);
        segmented(r, rx + rw - 460, sy + 60, 446, 40, {"0%", "25%", "50%", "75%", "100%"}, volStep);
        for (int i = 0; i < 5; ++i) addZone(rx + rw - 460 + i * 90, sy + 60, 86, 40, CA_SettingsToggle, 20 + i);
        settingRow(r, rx, sy + 130, rw, "麦克风聊天", "游戏中按住 V 通过局域网广播语音");
        button(r, rx + rw - 270, sy + 134, 256, 40, "按住 V 测试麦克风", 0);
    } else if (settingsSel == 2) {
        section(r, rx, sy + 12, rw, "操作提示");
        const char* tips[7] = {
            "移动 / 视角：W A S D  +  鼠标",
            "跳跃 / 疾跑：空格  /  Shift",
            "挖掘 / 放置：鼠标左键 / 右键",
            "视角切换：F5 或游戏内右上角按钮",
            "聊天栏：T    麦克风按住说话：V",
            "模式切换 / 暂停菜单：F / ESC",
            "时间快进：P",
        };
        for (int i = 0; i < 7; ++i)
            text(r, rx + 16, sy + 64 + i * 44, 2.0f, tips[i], White);
    } else {
        section(r, rx, sy + 12, rw, "关于 MyTM");
        text(r, rx + 16, sy + 64, 3.4f, "MYTM v0.7", GreenHover);
        text(r, rx + 16, sy + 110, 2.2f, mytm::kCopyright, White);
        text(r, rx + 16, sy + 146, 2.2f, mytm::kLanHud, Muted);
        text(r, rx + 16, sy + 190, 1.9f, "多方块生物 · 自然建筑 · FHL 模组 · .MY / .MH", Muted);
        text(r, rx + 16, sy + 222, 1.9f, "生存 / 创造 · 背包与合成 · 工作台 · 工具与砍树 · 自定义皮肤", Muted);
        text(r, rx + 16, sy + 254, 1.9f, "画质四档与天空细节 · 基岩风加载条 · 实验性玩法 · 作弊 · 局域网联机", Muted);
    }
    rect(r, 0, h - 30, w, 30, Border, 0.8f);
    text(r, 20, h - 24, 1.6f, mytm::kCopyright, Muted);
    r.uiEnd();
}

// ---------- 局域网联机 ----------
void App::uiLan() {
    using namespace mytm::Bk;
    r.setLight(1.0f);
    r.clear(0.14f, 0.14f, 0.14f);
    r.uiBegin();
    titleBar(r, 0, 0, w, "局域网联机");
    addZone(12, 10, 44, 34, CA_Back);
    float sy = 56, sh = h - 86;
    rect(r, 0, sy, 290, sh, Sidebar);
    button(r, 16, sy + 16, 258, 48, lan.isHost() ? "关闭房间" : "创建房间", 1, false, !lan.isHost(), 2.4f);
    addZone(16, sy + 16, 258, 48, CA_LanHost);
    button(r, 16, sy + 76, 258, 48, "刷新房间", 0);
    addZone(16, sy + 76, 258, 48, CA_LanHost + 1);
    button(r, 16, sy + 136, 258, 48, "进入世界", 0, false, lan.isActive());
    addZone(16, sy + 136, 258, 48, CA_LanHost + 2);
    button(r, 16, sy + h - 150, 258, 48, "返回主菜单", 0);
    addZone(16, sy + h - 150, 258, 48, CA_Back);

    float rx = 306, rw = w - 322;
    section(r, rx, sy + 12, rw, "同一局域网内的房间");
    auto peers = lan.peers();
    std::string status = lan.isHost() ? "主机已创建 · 在线 " + std::to_string(lan.connectedCount()) + " 人"
                       : lan.isClient() ? (lan.isConnected() ? "已加入房间 · 在线 " + std::to_string(lan.connectedCount()) + " 人" : "连接已断开")
                       : "点击「创建房间」或选择下方房间加入";
    text(r, rx + 14, sy + 56, 1.8f, status, GreenHover);
    if (lan.isHost() || lan.isClient()) {
        button(r, rx + 14, sy + 100, rw - 28, 58, "ENTER  进入游戏", 1);
        addZone(rx + 14, sy + 100, rw - 28, 58, CA_LanHost + 2);
        text(r, rx + 14, sy + 180, 2.0f, "游戏中按 T 打开聊天栏 · 按住 V 麦克风说话", White);
        text(r, rx + 14, sy + 214, 1.8f, "ESC 关闭房间并返回主菜单", Muted);
    } else if (peers.empty()) {
        text(r, rx + 14, sy + 112, 2.0f, "未找到房间，请确认设备位于同一 Wi-Fi 下", White);
        text(r, rx + 14, sy + 148, 1.8f, "或点击左侧「创建房间」由本机担任主机", Muted);
    } else {
        for (size_t i = 0; i < peers.size() && i < 7; ++i) {
            float y = sy + 98 + i * 62;
            bool sel = (int)i == lanSel;
            listRow(r, rx + 8, y, rw - 16, 56, sel, peers[i].name, "LAN", peers[i].addr, sel);
            addZone(rx + 8, y, rw - 16, 56, CA_SavesRow, (int)i);
        }
    }
    if (hudMsgT > 0) text(r, rx + 14, sy + sh - 60, 1.8f, hudMsg, Gold);
    rect(r, 0, h - 30, w, 30, Border, 0.8f);
    text(r, 20, h - 24, 1.6f, mytm::kLanCopyright, Muted);
    r.uiEnd();
}

// ---------- 存档管理 ----------
void App::uiSaves() {
    using namespace mytm::Bk;
    r.setLight(1.0f);
    r.clear(0.14f, 0.14f, 0.14f);
    r.uiBegin();
    titleBar(r, 0, 0, w, "选择世界");
    addZone(12, 10, 44, 34, CA_Back);
    float sy = 56, sh = h - 86;
    float lw = w - 410.0f;
    rect(r, 0, sy, lw, sh, PanelDark);
    section(r, 0, sy, lw, "我的世界（" + std::to_string((int)saves.size()) + "）");
    if (saves.empty()) {
        text(r, 30, sy + 100, 2.3f, "还没有存档，点击右侧「创建新世界」", White);
        text(r, 30, sy + 140, 1.8f, "默认生存模式，无需任何设置即可直接开始", Muted);
    }
    for (size_t i = 0; i < saves.size() && i < 8; ++i) {
        float y = sy + 44 + i * 66;
        bool sel = saveSel == (int)i;
        if (sel) { rect(r, 0, y, lw, 64, {0.32f, 0.32f, 0.32f}); rect(r, 0, y, 5, 64, Green); }
        // 真实游戏截图缩略图（退出/进入世界时自动抓取）；没有截图时回退图标
        rect(r, 12, y + 3, 108, 58, {0.08f, 0.08f, 0.08f});
        auto it = thumbTex.find(saves[i].name);
        if (it != thumbTex.end()) {
            r.uiImage(14, y + 4, 104, 56, it->second);
        } else {
            icon(r, 52, y + 16, 28, 0);
        }
        text(r, 134, y + 9, 2.2f, saves[i].name,
             {sel ? 0.98f : 0.92f, sel ? 0.98f : 0.92f, sel ? 0.98f : 0.92f});
        std::string sub = std::string(mytm::modeName(saves[i].mode)) + " · " + saves[i].created +
                          " · 模组 " + std::to_string((int)saves[i].mods.size()) +
                          (saves[i].cheats ? " · 已开启作弊" : "");
        text(r, 134, y + 36, 1.6f, sub, Muted);
        rect(r, 8, y + 63, lw - 16, 1, Divider);
        addZone(0, y, lw, 64, CA_SavesRow, (int)i);
    }
    float rx = lw + 16, rw = w - rx - 16;
    button(r, rx, sy + 16, rw, 56, "创建新世界", 1, false, true, 2.8f);
    addZone(rx, sy + 16, rw, 56, CA_SavesNew);
    button(r, rx, sy + 84, rw, 48, "进入所选世界", 0, false, !saves.empty(), 2.4f);
    addZone(rx, sy + 84, rw, 48, CA_SavesPlay);
    button(r, rx, sy + 142, rw, 48, "删除所选世界", 3, false, !saves.empty(), 2.4f);
    addZone(rx, sy + 142, rw, 48, CA_SavesDelete);
    section(r, rx, sy + 210, rw, "说明");
    text(r, rx + 14, sy + 256, 1.8f, "生存：采集、生命与跌落", Muted);
    text(r, rx + 14, sy + 286, 1.8f, "创造：飞行、瞬破与无限放置", Muted);
    text(r, rx + 14, sy + 316, 1.8f, "创建时可自由选模组，也可不选", Muted);
    rect(r, 0, h - 30, w, 30, Border, 0.8f);
    text(r, 20, h - 24, 1.6f, std::string("存档目录: ") + mytm::ModManager::savesDir(), Muted);
    r.uiEnd();
}

// ---------- 创建世界（基岩版：左侧一排一排小按钮 + 顶部预览 + 绿色创建） ----------
static int mytmCreateRowCount(int tab, size_t modCount) {
    switch (tab) {
        case 0: return 4;                       // 名称 / 模式 / 难度 / 种子
        case 1: return 1 + (int)modCount;       // 不选模组 + 模组逐行
        case 2: return 7;                       // 画质/光追/视野/音量/坐标/生物/建筑
        case 3: return 4;                       // 实验性玩法
        case 4: return 4;                       // 作弊
        default: return 0;
    }
}

void App::uiCreateSave() {
    using namespace mytm::Bk;
    r.setLight(1.0f);
    r.clear(0.14f, 0.14f, 0.14f);
    r.uiBegin();
    titleBar(r, 0, 0, w, "创建新世界");
    addZone(12, 10, 44, 34, CA_CreateBack);

    float sy = 56, sh = h - 86;
    const float sideW = 340.0f;
    rect(r, 0, sy, sideW, sh, Sidebar);
    rect(r, sideW - 2, sy, 2, sh, Divider);

    // 真实游戏内预览：按当前种子实际生成世界、建筑和生物，用同一套 3D 渲染管线实时出图
    const float px = 12, py = sy + 12, pw = sideW - 24, ph = 154;
    r.uiEnd();
    ensurePreview();
    drawPreview3D(px, py, pw, ph);
    r.uiBegin();
    // 预览边框与真实画面角标
    rect(r, px - 2, py - 2, pw + 4, 2, Border);
    rect(r, px - 2, py + ph, pw + 4, 2, Border);
    rect(r, px - 2, py - 2, 2, ph + 4, Border);
    rect(r, px + pw, py - 2, 2, ph + 4, Border);
    rect(r, px + 2, py + ph - 22, pw - 4, 20, {0.05f, 0.05f, 0.05f}, 0.72f);
    text(r, px + 8, py + ph - 18, 1.5f,
         "实时画面 · 种子 " + createSeedText, White);

    // 醒目草绿「创建世界」按钮：无需配置即可直接创建（默认生存）
    button(r, 12, sy + 178, sideW - 24, 62, "创建世界", 1, false, true, 3.2f);
    addZone(12, sy + 178, sideW - 24, 62, CA_CreateGo);
    textC(r, sideW * 0.5f, sy + 246, 1.5f, "ENTER 直接创建 · 默认生存模式", Muted);

    // 左侧一排一排的小按钮
    const char* tabNames[5] = {"游戏", "模组", "设置", "实验性玩法", "作弊"};
    const int tabIcons[5] = {0, 1, 2, 3, 4};
    for (int i = 0; i < 5; ++i) {
        float ty = sy + 272 + i * 58;
        tabButton(r, 0, ty, sideW, 58, tabIcons[i], tabNames[i], createTab == i);
        addZone(0, ty, sideW, 58, CA_CreateTab, i);
    }
    text(r, 16, sy + sh - 20, 1.4f, mytm::kCopyright, Muted);

    // 右侧配置面板
    float rx = sideW + 16, rw = w - sideW - 32;
    auto avail = mods.availableMods();
    int rows = mytmCreateRowCount(createTab, avail.size());
    createRow = std::max(0, std::min(createRow, std::max(0, rows - 1)));
    const char* secTitles[5] = {"游戏", "行为包 / 资源包", "设置", "实验性玩法", "作弊"};
    section(r, rx, sy + 12, rw, secTitles[createTab]);

    float ry = sy + 56;
    const float rowH = 74.0f;
    auto drawRowBg = [&](int i, float y) {
        bool sel = createRow == i;
        if (sel) { rect(r, rx, y, rw, rowH, {0.31f, 0.31f, 0.31f}); rect(r, rx, y, 4, rowH, Green); }
        else rect(r, rx, y, rw, rowH, PanelDark);
        rect(r, rx + 8, y + rowH - 1, rw - 16, 1, Divider);
        addZone(rx, y, rw, rowH, CA_CreateRow, i);
    };

    if (createTab == 0) {
        // 名称
        drawRowBg(0, ry);
        textField(r, rx + 14, ry + 10, rw - 28, 50, "世界名称", createName, createEditField == 0);
        addZone(rx + 214, ry + 10, rw - 228, 50, CA_CreateToggle, 100);
        // 模式
        drawRowBg(1, ry + rowH);
        settingRow(r, rx, ry + rowH, rw - 410, "默认游戏模式", "生存可采集与生命；创造可飞行、瞬破与无限放置");
        segmented(r, rx + rw - 396, ry + rowH + 14, 380, 44, {"生存", "创造"},
                  createMode == mytm::GameMode::Creative ? 1 : 0);
        addZone(rx + rw - 396, ry + rowH + 14, 188, 44, CA_CreateToggle, 101);
        addZone(rx + rw - 204, ry + rowH + 14, 188, 44, CA_CreateToggle, 102);
        // 难度
        drawRowBg(2, ry + rowH * 2);
        settingRow(r, rx, ry + rowH * 2, rw - 510, "难度", "影响生物攻击与饥饿速度（一般：标准体验）");
        segmented(r, rx + rw - 496, ry + rowH * 2 + 14, 480, 44,
                  {"和平", "简单", "一般", "困难"}, createDiff);
        for (int i = 0; i < 4; ++i)
            addZone(rx + rw - 496 + i * 121, ry + rowH * 2 + 14, 117, 44, CA_CreateToggle, 110 + i);
        // 种子
        drawRowBg(3, ry + rowH * 3);
        float seedY = ry + rowH * 3 + 10;
        textField(r, rx + 14, seedY, rw - 28 - 140, 50, "世界种子",
                  createSeedText, createEditField == 1);
        button(r, rx + rw - 140, seedY, 126, 50, "随机 R", 1, false, true, 2.0f);
        addZone(rx + 214, seedY, rw - 368, 50, CA_CreateToggle, 103);
        addZone(rx + rw - 140, seedY, 126, 50, CA_CreateToggle, 104);
        // 提示
        text(r, rx + 14, ry + rowH * 4 + 18, 1.9f,
             "无需再设置任何内容，点击左侧绿色「创建世界」或按 Enter 立即开始", GreenHover);
        text(r, rx + 14, ry + rowH * 4 + 50, 1.6f, "也可按 1-5 切换左侧分类，按 N 编辑世界名称", Muted);
    } else if (createTab == 1) {
        for (int i = 0; i < rows; ++i) {
            float y = ry + i * 58.0f;
            if (y > h - 80) break;
            if (i == 0) {
                listRow(r, rx, y, rw, 54, createNoMods, "不选模组，直接创建", "",
                        "原版材质包默认装载，不在列表中显示", createRow == 0);
            } else {
                const auto& m = avail[i - 1];
                bool on = !createNoMods &&
                          std::find(createMods.begin(), createMods.end(), m.id) != createMods.end();
                listRow(r, rx, y, rw, 54, on, m.name, modTypeName(m.type),
                        clipText(m.desc, rw - 160, 1.6f), createRow == i, !createNoMods);
            }
            addZone(rx, y, rw, 54, CA_CreateToggle, i);
        }
        text(r, rx + 14, h - 62, 1.6f, "I 系统文件选择导入 .MY    O 内置列表导入    模组目录 mytm_data/mods/", Muted);
    } else if (createTab == 2) {
        auto segRow = [&](int i, const std::string& label, const std::string& desc,
                          const std::vector<std::string>& opts, int active) {
            float y = ry + i * rowH;
            drawRowBg(i, y);
            settingRow(r, rx, y, rw - 460, label, desc);
            auto bx = segmented(r, rx + rw - 446, y + 14, 430, 44, opts, active);
            for (size_t k = 0; k < opts.size(); ++k)
                addZone(bx[k * 4], bx[k * 4 + 1], bx[k * 4 + 2], bx[k * 4 + 3],
                        CA_CreateToggle, 200 + i * 10 + (int)k);
        };
        auto togRow = [&](int i, const std::string& label, const std::string& desc, bool on) {
            float y = ry + i * rowH;
            drawRowBg(i, y);
            settingRow(r, rx, y, rw - 120, label, desc);
            toggle(r, rx + rw - 90, y + 22, 62, 28, on);
            addZone(rx + rw - 120, y, 110, rowH, CA_CreateToggle, 400 + i);
        };
        segRow(0, "画质档位", "四档：渲染距离、天空与调色", {"流畅", "均衡", "精细", "极致"}, quality);
        togRow(1, "光线追踪", "柔和雾效与反射，性能开销较高", raytrace);
        segRow(2, "视野角度", "第一人称可见视角", {"60", "70", "80", "90"}, fovIdx);
        segRow(3, "音效音量", "脚步、挖掘、放置与提示音", {"0%", "25%", "50%", "75%", "100%"},
               (int)std::lround(audio.volume() * 4.0f));
        togRow(4, "显示坐标", "在屏幕左上角显示 XYZ 坐标", createShowCoords);
        togRow(5, "生成生物", "按群系自然生成羊、猪、牛、鸡", createMobSpawn);
        togRow(6, "生成建筑", "按种子生成木屋、营地与石遗迹", createStructSpawn);
    } else if (createTab == 3) {
        struct ExpRow { const char* name; const char* desc; bool* val; int ic; };
        ExpRow er[4] = {
            {"多方块生物模型", "逐方块拼装的羊 / 猪 / 牛 / 鸡与独立四肢动画", &createExpMobs, 0},
            {"自然生成建筑", "木屋、营地与遗迹按地形与种子生成", &createExpStructures, 1},
            {"麦克风语音聊天", "按住 V 通过局域网广播语音（需设备支持）", &createExpVoice, 12},
            {"高开放度加载器", "允许 .MH 自定义加载器修改更多世界规则", &createExpLoader, 6},
        };
        for (int i = 0; i < 4; ++i) {
            float y = ry + i * rowH;
            drawRowBg(i, y);
            icon(r, rx + 14, y + 24, 24, er[i].ic, GreenHover);
            settingRow(r, rx + 48, y, rw - 168, er[i].name, er[i].desc);
            toggle(r, rx + rw - 90, y + 22, 62, 28, *er[i].val);
            addZone(rx + rw - 120, y, 110, rowH, CA_CreateToggle, 500 + i);
        }
        text(r, rx + 14, ry + rowH * 4 + 18, 1.6f, "实验性内容为测试功能，未来版本可能调整", Muted);
    } else {
        // 作弊页：死亡不掉落等必须先开启作弊
        float y0 = ry;
        drawRowBg(0, y0);
        settingRow(r, rx, y0, rw - 120, "启用作弊", "总开关；开启后可使用下方作弊项，且本世界无法获得成就");
        toggle(r, rx + rw - 90, y0 + 22, 62, 28, createCheats);
        addZone(rx + rw - 120, y0, 110, rowH, CA_CreateToggle, 600);

        struct CheatRow { const char* name; const char* desc; bool* val; };
        CheatRow cr[3] = {
            {"死亡不掉落", "死亡重生后保留生命与进度（需开启作弊）", &createKeepInventory},
            {"作弊飞行", "生存模式下也可自由飞行（需开启作弊）", &createFly},
            {"瞬破方块", "挖掘瞬间破坏任意方块（需开启作弊）", &createInstaBreak},
        };
        for (int i = 0; i < 3; ++i) {
            float y = ry + (i + 1) * rowH;
            bool locked = !createCheats;
            drawRowBg(i + 1, y);
            icon(r, rx + 14, y + 24, 24, locked ? 15 : 14, locked ? Muted : GreenHover);
            settingRow(r, rx + 48, y, rw - 168, cr[i].name,
                       locked ? "需要开启作弊才能启用" : cr[i].desc, !locked);
            toggle(r, rx + rw - 90, y + 22, 62, 28, *cr[i].val && !locked, !locked);
            addZone(rx + rw - 120, y, 110, rowH, CA_CreateToggle, 601 + i);
        }
        text(r, rx + 14, ry + rowH * 4 + 18, 1.6f,
             createCheats ? "作弊已开启：可在游戏内按 F 切换模式" : "提示：先打开「启用作弊」，「死亡不掉落」才能点击", Muted);
    }
    rect(r, 0, h - 30, w, 30, Border, 0.8f);
    text(r, 20, h - 24, 1.6f, "W/S 选择行   A/D 或 Enter 切换   1-5 切分类   Enter 直接创建   ESC 返回", Muted);
    r.uiEnd();
}

// ---------- 模组管理（基岩版：左侧操作栏 + 右侧逐行模组） ----------
void App::uiMods() {
    using namespace mytm::Bk;
    r.setLight(1.0f);
    r.clear(0.14f, 0.14f, 0.14f);
    r.uiBegin();
    titleBar(r, 0, 0, w, "模组管理 · FHL");
    addZone(12, 10, 44, 34, CA_Back);
    float sy = 56, sh = h - 86;
    rect(r, 0, sy, 290, sh, Sidebar);
    button(r, 16, sy + 16, 258, 50,
           mods.officialEnabled() ? "卸载 FHL 官方加载器" : "装载 FHL 官方加载器",
           mods.officialEnabled() ? 2 : 1);
    addZone(16, sy + 16, 258, 50, CA_ModsToggle);
    button(r, 16, sy + 78, 258, 48, "系统导入 .MY", 0);
    addZone(16, sy + 78, 258, 48, CA_ModsToggle + 1);
    button(r, 16, sy + 136, 258, 48, "内置列表导入", 0);
    addZone(16, sy + 136, 258, 48, CA_ModsToggle + 2);
    button(r, 16, sy + 194, 258, 48, "查看详情与配置", 0);
    addZone(16, sy + 194, 258, 48, CA_ModsToggle + 3);
    button(r, 16, sy + 252, 258, 48, "删除所选模组", 3);
    addZone(16, sy + 252, 258, 48, CA_ModsToggle + 4);
    button(r, 16, sy + sh - 64, 258, 48, "返回主菜单", 0);
    addZone(16, sy + sh - 64, 258, 48, CA_Back);

    float rx = 306, rw = w - 322;
    section(r, rx, sy + 12, rw, "FHL 官方加载器 · 行为包 FD / 资源包 FS");
    text(r, rx + 14, sy + 56, 1.7f,
         mods.officialEnabled() ? "已装载官方 FHL（限制较多，仅加载固定基础能力）"
                                : "已卸载官方 FHL：不再查找任何模组",
         mods.officialEnabled() ? GreenHover : Red);
    const mytm::LoaderInfo* ld = mods.activeLoader();
    text(r, rx + 14, sy + 82, 1.6f,
         std::string("当前加载器: ") + (ld ? ld->name : "FHL") + " · 开放度 " + (ld ? ld->openness : "low"), Muted);
    auto avail = mods.availableMods();
    if (avail.empty()) {
        text(r, rx + 14, sy + 140, 2.0f, "暂无可用模组；按左侧「系统导入 .MY」或「内置列表导入」", White);
        text(r, rx + 14, sy + 176, 1.7f, "官方加载器卸载后不会扫描模组目录", Muted);
    } else {
        for (size_t i = 0; i < avail.size() && i < 7; ++i) {
            float y = sy + 118 + i * 62;
            if (y > h - 80) break;
            const auto& m = avail[i];
            bool on = mods.isEnabled(m.id);
            bool sel = modSel == (int)i;
            listRow(r, rx + 8, y, rw - 16, 58, on, m.name, modTypeName(m.type),
                    clipText(m.desc, rw - 140, 1.6f), sel);
            addZone(rx + 8, y, rw - 16, 58, CA_ModsRow, (int)i);
        }
    }
    if (hudMsgT > 0) text(r, rx + 14, sy + sh - 60, 1.8f, hudMsg, Gold);
    rect(r, 0, h - 30, w, 30, Border, 0.8f);
    text(r, 20, h - 24, 1.6f,
         std::string("路径: ") + mytm::ModManager::modsDir() + "/*.MY   后缀必须是 .MY   原版材质包默认装载不在此显示", Muted);
    r.uiEnd();
}

void App::uiModDetail() {
    using namespace mytm::Bk;
    r.setLight(1.0f);
    r.clear(0.14f, 0.14f, 0.14f);
    r.uiBegin();
    titleBar(r, 0, 0, w, "模组详情与配置");
    addZone(12, 10, 44, 34, CA_Back);
    box(r, 40, 80, w - 80, h - 140, PanelDark, Border);
    wrapText(64, 100, w - 128, 1.9f, detailText, White.r, White.g, White.b, 26);
    button(r, w * 0.5f - 130, h - 54, 260, 40, "返回", 0);
    addZone(w * 0.5f - 130, h - 54, 260, 40, CA_Back);
    r.uiEnd();
}

// ---------- 自定义加载器 ----------
void App::uiLoaders() {
    using namespace mytm::Bk;
    r.setLight(1.0f);
    r.clear(0.14f, 0.14f, 0.14f);
    r.uiBegin();
    titleBar(r, 0, 0, w, "自定义加载器 · .MH");
    addZone(12, 10, 44, 34, CA_Back);
    float sy = 56, sh = h - 86;
    rect(r, 0, sy, 290, sh, Sidebar);
    button(r, 16, sy + 16, 258, 50,
           mods.officialEnabled() ? "卸载官方 FHL" : "装载官方 FHL",
           mods.officialEnabled() ? 2 : 1);
    addZone(16, sy + 16, 258, 50, CA_ModsToggle);
    button(r, 16, sy + 78, 258, 48, "系统导入 .MH", 0);
    addZone(16, sy + 78, 258, 48, CA_ModsToggle + 1);
    button(r, 16, sy + 136, 258, 48, "内置列表导入", 0);
    addZone(16, sy + 136, 258, 48, CA_ModsToggle + 2);
    button(r, 16, sy + 194, 258, 48, "查看介绍与配置", 0);
    addZone(16, sy + 194, 258, 48, CA_ModsToggle + 3);
    button(r, 16, sy + 252, 258, 48, "卸载自定义加载器", 3);
    addZone(16, sy + 252, 258, 48, CA_ModsToggle + 4);
    button(r, 16, sy + sh - 64, 258, 48, "返回主菜单", 0);
    addZone(16, sy + sh - 64, 258, 48, CA_Back);

    float rx = 306, rw = w - 322;
    section(r, rx, sy + 12, rw, "加载器列表（默认装载官方 FHL）");
    const auto& ls = mods.loaders();
    for (size_t i = 0; i < ls.size() && i < 7; ++i) {
        float y = sy + 62 + i * 72;
        if (y > h - 80) break;
        const auto& l = ls[i];
        bool cur = mods.activeLoaderId() == l.id;
        bool sel = loaderSel == (int)i;
        listRow(r, rx + 8, y, rw - 16, 66, cur, l.name,
                cur ? "已装载" : ("开放度 " + l.openness).c_str(),
                clipText(l.desc, rw - 140, 1.6f), sel);
        addZone(rx + 8, y, rw - 16, 66, CA_LoaderRow, (int)i);
    }
    if (hudMsgT > 0) text(r, rx + 14, sy + sh - 60, 1.8f, hudMsg, Gold);
    rect(r, 0, h - 30, w, 30, Border, 0.8f);
    text(r, 20, h - 24, 1.6f,
         std::string("路径: ") + mytm::ModManager::loadersDir() + "/*.MH   后缀必须是 .MH   开放度 low/medium/high", Muted);
    r.uiEnd();
}

void App::uiLoaderDetail() {
    using namespace mytm::Bk;
    r.setLight(1.0f);
    r.clear(0.14f, 0.14f, 0.14f);
    r.uiBegin();
    titleBar(r, 0, 0, w, "加载器详情与配置");
    addZone(12, 10, 44, 34, CA_Back);
    box(r, 40, 80, w - 80, h - 140, PanelDark, Border);
    wrapText(64, 100, w - 128, 1.9f, detailText, White.r, White.g, White.b, 26);
    button(r, w * 0.5f - 130, h - 54, 260, 40, "返回", 0);
    addZone(w * 0.5f - 130, h - 54, 260, 40, CA_Back);
    r.uiEnd();
}

// ---------- 教程 ----------
void App::uiTutorial() {
    using namespace mytm::Bk;
    r.setLight(1.0f);
    r.clear(0.14f, 0.14f, 0.14f);
    r.uiBegin();
    titleBar(r, 0, 0, w, "教程与关于 · MOUSTACHE 工作室");
    addZone(12, 10, 44, 34, CA_Back);
    box(r, 40, 76, w - 80, h - 150, PanelDark, Border);
    static const int kTutorialPages = 4;
    static const char* pages[kTutorialPages] = {
        "【模组路径与导入】\n"
        "数据根目录：mytm_data/（可用环境变量 MYTM_HOME 指定）\n"
        "模组目录：mytm_data/mods/   后缀必须是 .MY（大写）\n"
        "加载器目录：mytm_data/loaders/   后缀必须是 .MH\n"
        "内置示例：examples/ 下的 FHL_*.MY 与 MYTM_PLUS.MH\n"
        "导入方式：主菜单 → 模组管理/自定义加载器 → 系统导入，\n"
        "或内置列表选择；导入后列表显示名称、类型与介绍。\n"
        "原版材质包默认装载，不在模组列表中显示。\n"
        "\n"
        "【官方加载器 FHL 与 FD / FS】\n"
        "FHL 限制较多，仅加载固定基础能力；可卸载，卸载后不再查找模组。\n"
        "FD = 行为包：改生物速度/生成、玩家步幅/跳跃/速度，也可作前置包；\n"
        "FS = 资源材质包：改生物染色、音效风格、添加新物品与加载关系。\n"
        "一个 .MY 可同时含 [FD] 与 [FS]，也可只含其中一种。\n"
        "META 中 fdRequires= 指定 FD 前置，load_after= 指定 FS 加载顺序。\n"
        "\n"
        "【.MY 示例】\n"
        "[META]\nname=云朵羊群\ndesc=蓝羊毛与慢步伐\nversion=1.0\ntype=FD+FS\n"
        "requires=\nload_after=\n[FD]\nmob.sheep.speed=0.85\n[FS]\n"
        "texture.mob.sheep=176,214,248\nitem.blue_wool=蓝绒|176,214,248",

        "【自定义加载器 .MH】\n"
        "默认装载官方加载器 FHL；导入 .MH 后可在列表中装载并显示名称/介绍。\n"
        "openness 决定开放度：\n"
        "  low    = 仅官方 FHL 白名单键\n"
        "  medium = 额外允许改主菜单标题、副标题与主题\n"
        "  high   = 再开放世界参数与模组扩展键\n"
        "independent=1 时即使卸载官方加载器也能自行查找模组。\n"
        "\n"
        "【.MH 示例】\n"
        "[META]\nname=MYTM 自由工坊\ndesc=高开放度加载器\nversion=1.0\n"
        "openness=high\nindependent=0\n[CONFIG]\nmenu.title=MYTM\n"
        "menu.subtitle=MOUSTACHE STUDIO · 自由工坊\nmenu.theme=gold\n"
        "可选主题：gold / teal / violet\n"
        "\n"
        "【自定义加载器说明】\n"
        "加载器也是文本配置型（.MH 后缀，UTF-8）；导入后在「自定义加载器」\n"
        "列表里可查看名称、介绍、开放度并切换装载；卸载后不再查找模组。\n"
        "官方 FHL 默认装载且限制较多；实验性玩法开启后官方模组扩展键生效。",

        "【创建世界】\n"
        "创建世界默认进入「游戏」页，模式默认生存，直接点绿色「创建世界」即可开始。\n"
        "左侧一排一排小按钮：游戏 / 模组 / 设置 / 实验性玩法 / 作弊；\n"
        "左上角为真实游戏画面预览，随种子、建筑、生物开关实时重建。\n"
        "「难度」影响生物攻击与饥饿速度；「世界种子」可输入数字或点「随机」。\n"
        "「模式」可选生存或创造，创建后游戏中按 F 也能随时切换。\n"
        "\n"
        "【实验性玩法与作弊】\n"
        "实验性玩法：更多生物（最多 24 只）、更多自然建筑、语音增益、高开放度加载器；\n"
        "开启后官方 FHL 模组的扩展键也会被允许。\n"
        "作弊页需先打开「启用作弊」，才能启用：\n"
        "  死亡不掉落 —— 死亡重生后保留背包与经验；\n"
        "  生存可飞行 —— 生存模式下按空格上升、Shift 下降；\n"
        "  瞬间破坏 —— 徒手瞬间挖掉方块，不受采集耗时限制。\n"
        "\n"
        "【第一 / 第三人称】\n"
        "电脑端按 F5、点击游戏内右上角视角按钮，或在 ESC 暂停菜单点「视角」切换；\n"
        "手机端点击右上角视角按钮切换，第一/第三人称均有对应按钮。\n"
        "手机主菜单与暂停菜单同样提供视角切换按钮。\n"
        "\n"
        "版权：© 2026 MOUSTACHE 工作室 · 版权所有",

        "【生存与建造】\n"
        "移动：W A S D；跳跃：空格；疾跑：Shift；视角：鼠标。\n"
        "左键采集 / 攻击（工具伤害与效率更高），右键放置方块；\n"
        "按 E 打开背包与合成栏：左侧点配方合成，右侧 27 格背包 + 10 格快捷栏；\n"
        "对着工作台右键，或靠近工作台（4 格内）打开背包，可合成工具与武器。\n"
        "1~0 或滚轮选快捷栏；Q 吃苹果回饱食；F 切生存/创造；F5 切换视角。\n"
        "4 木板 → 工作台 → 木剑 / 木镐 / 木斧；石制工具需要圆石；\n"
        "对着树干按住左键可整棵砍倒（斧头更快）；木镐挖石头更快。\n"
        "饥饿过低会扣血，饱食较高缓慢回血；死亡重生，未开「死亡不掉落」清空背包。\n"
        "\n"
        "【自定义皮肤 · 启动加载条 · 画质四档】\n"
        "主菜单「自定义皮肤（导入）」：3D 预览 + 系统选择导入 64×64 PNG，\n"
        "导入后复制到 mytm_data/skins/ 并立即应用，也可从目录选择或恢复默认。\n"
        "启动加载条：深色背景 + 立体标题 + 旋转加载点 + 白框进度条 + 百分比 +\n"
        "阶段文字 + 顶部加载提示，按真实加载步骤推进（桌面与移动端一致）。\n"
        "画质：流畅 / 均衡 / 精细 / 极致，影响渲染距离、云层、日月星空与调色。\n"
        "\n"
        "【移动端操作（Android / iOS）】\n"
        "主菜单：开始游戏 / 加入局域网 / 皮肤切换 / 退出游戏，同样带启动加载条。\n"
        "游戏内：左侧摇杆移动，右侧滑动转视角；右下为采/攻、跳跃、放置、\n"
        "蹲下、吃苹果与「背包」按钮；右上为视角、暂停、聊天、麦克风。\n"
        "背包面板同样提供配方列表、27 格背包与 10 格快捷栏。\n"
        "\n"
        "版权：© 2026 MOUSTACHE 工作室 · 版权所有",
    };
    tutorialPage = std::max(0, std::min(tutorialPage, kTutorialPages - 1));
    wrapText(64, 94, w - 128, 1.9f, pages[tutorialPage], White.r, White.g, White.b, 26);
    button(r, w * 0.5f - 250, h - 52, 230, 40, "上一页 (A)", 0, false, tutorialPage > 0);
    button(r, w * 0.5f + 20, h - 52, 230, 40, "下一页 (D)", 0, false, tutorialPage + 1 < kTutorialPages);
    addZone(w * 0.5f - 250, h - 52, 230, 40, CA_TutorialPage, 0);
    addZone(w * 0.5f + 20, h - 52, 230, 40, CA_TutorialPage, 1);
    textC(r, w * 0.5f, h - 92, 1.5f, "第 " + std::to_string(tutorialPage + 1) + " / " +
          std::to_string(kTutorialPages) + " 页 · A / D 翻页", Muted);
    r.uiEnd();
}

// ---------- 内置文件选择器 ----------
void App::uiPicker() {
    using namespace mytm::Bk;
    r.setLight(1.0f);
    r.clear(0.14f, 0.14f, 0.14f);
    r.uiBegin();
    titleBar(r, 0, 0, w, pickerExt == ".PNG" ? "选择皮肤 PNG（64×64）" : ("导入 " + pickerExt + " 文件"));
    addZone(12, 10, 44, 34, CA_Back);
    box(r, 40, 76, w - 80, h - 150, PanelDark, Border);
    section(r, 42, 78, w - 84, "扫描: " + pickerDir + " 及 assets/skins、examples/");
    if (pickerFiles.empty()) {
        text(r, 64, 140, 2.0f, "未找到 " + pickerExt + " 文件，请点击「系统文件选择」", White);
    } else {
        for (size_t i = 0; i < pickerFiles.size() && i < 9; ++i) {
            float y = 122 + i * 50;
            bool sel = pickerSel == (int)i;
            listRow(r, 56, y, w - 112, 46, false, fs::path(pickerFiles[i]).filename().string(),
                    "", fs::path(pickerFiles[i]).parent_path().string(), sel);
            addZone(56, y, w - 112, 50, CA_SavesRow, (int)i);
        }
    }
    button(r, 56, h - 52, 280, 40, "系统文件选择 (I)", 1);
    button(r, w - 336, h - 52, 280, 40, "导入所选文件 (Enter)", 0, false, !pickerFiles.empty());
    button(r, w * 0.5f - 100, h - 52, 200, 40, "刷新 (R)", 0);
    addZone(56, h - 52, 280, 40, CA_ModsToggle + 1);
    addZone(w - 336, h - 52, 280, 40, CA_SavesPlay);
    addZone(w * 0.5f - 100, h - 52, 200, 40, CA_LanHost + 1);
    r.uiEnd();
}

// ---------- 暂停菜单（含第一/第三人称切换按钮） ----------
void App::uiPause() {
    using namespace mytm::Bk;
    r.uiBegin();
    rect(r, 0, 0, w, h, {0.02f, 0.02f, 0.02f}, 0.62f);
    textCShadow(r, w * 0.5f, 110, 5.6f, "游戏已暂停", White);
    textC(r, w * 0.5f, 170, 1.9f,
          currentSave.name + " · " + mytm::modeName(player.mode) +
          (currentSave.cheats ? " · 已开启作弊" : ""), Muted);
    std::string items[4] = {"继续游戏",
                            std::string("视角: ") + (thirdPerson ? "第三人称" : "第一人称") + "  (F5)",
                            "设置", "返回主菜单"};
    float bx = w * 0.5f - 230.0f, bw = 460.0f;
    for (int i = 0; i < 4; ++i) {
        float by = 224 + i * 60;
        button(r, bx, by, bw, 52, items[i], i == 0 ? 1 : 0, pauseSel == i);
        addZone(bx, by, bw, 52, CA_Pause, i);
    }
    textC(r, w * 0.5f, h - 56, 1.7f, "W/S 选择 · Enter 确认 · ESC 继续游戏", Muted);
    textC(r, w * 0.5f, h - 30, 1.6f, mytm::kCopyright, GreenHover);
    r.uiEnd();
}

// ---------- 游戏内画面 ----------
void App::uiGame() {
    float sr, sg, sb;
    sky(sr, sg, sb);
    r.setLight(lum());
    r.setSky(sr, sg, sb);
    r.clear(sr, sg, sb);
    drawSkyPic(sr, sg, sb);
    cam.eye = player.eyePos();
    cam.yaw = player.yaw;
    cam.pitch = player.pitch;
    cam.fovY = fovOf(fovIdx) * PI / 180.0f;
    float aspect = (float)w / h;
    Mat4 vp;
    if (thirdPerson) {
        Vec3 e = cam.eye - cam.forward() * 4.2f;
        vp = cam.projMatrix(aspect) * Mat4::lookAt(e, cam.eye, Vec3(0, 1, 0));
    } else {
        vp = cam.projMatrix(aspect) * cam.viewMatrix();
    }
    Mat4 id = Mat4::identity();
    for (auto& m : chunkMeshes) r.drawMesh(m, atlasTex, id, vp);

    // 多方块物种生物渲染
    for (const Mob& m : mobs) {
        Mat4 base = Mat4::translate(m.pos) * Mat4::rotateY(PI - m.yaw);
        float sw = std::sin(m.phase) * 0.62f;
        std::vector<AnimPose> poses(7);
        poses[1].rx = std::sin(m.phase) * 0.07f;
        poses[6].rx = std::sin(m.phase * 1.2f) * 0.18f;
        if (m.species == Species::Chicken) {
            float flap = std::sin(m.phase * 2.4f) * 0.35f;
            poses[2].rx = flap; poses[3].rx = -flap;
            poses[4].rx = sw; poses[5].rx = -sw;
        } else {
            poses[2].rx = sw; poses[3].rx = -sw;
            poses[4].rx = -sw * 0.9f; poses[5].rx = sw * 0.9f;
            poses[1].rx += std::max(0.0f, -sw) * 0.25f;
        }
        auto it = mobMeshes.find(m.species);
        if (it != mobMeshes.end()) drawParts(it->second, mobTex, base, vp, poses);
    }
    // 联机远端玩家
    struct NameTag { float x, y; std::string text; };
    std::vector<NameTag> tags;
    if (lan.isActive()) {
        for (const auto& rp : lan.remotePlayers()) {
            float sw = std::sin(walkPhase * 1.3f + rp.slot * 1.9f) * 0.7f;
            Mat4 base = Mat4::translate(Vec3(rp.x, rp.y, rp.z)) * Mat4::rotateY(PI - rp.yaw);
            unsigned tex = skinTex;
            auto it = skinTextures.find(rp.skin);
            if (it != skinTextures.end()) tex = it->second;
            std::vector<AnimPose> poses(12);
            poses[0].rx = sw; poses[1].rx = std::max(0.0f, -sw) * 0.6f;
            poses[2].rx = -sw; poses[3].rx = std::max(0.0f, sw) * 0.6f;
            poses[5].rx = -sw * 0.75f; poses[6].rx = -0.16f;
            poses[7].rx = sw * 0.75f; poses[8].rx = -0.16f;
            drawParts(playerParts, tex, base, vp, poses);
            Vec3 head(rp.x, rp.y + 2.2f, rp.z);
            Vec3 clip = vp.transformPoint(head);
            float cw = vp.m[3] * head.x + vp.m[7] * head.y + vp.m[11] * head.z + vp.m[15];
            if (cw > 0.2f) {
                float sx = (clip.x / cw * 0.5f + 0.5f) * w;
                float sy = (0.5f - clip.y / cw * 0.5f) * h;
                if (sx > 20 && sx < w - 140 && sy > 10 && sy < h - 40)
                    tags.push_back({sx, sy, rp.name});
            }
        }
    }
    // 第三人称玩家（12 部件完整骨骼姿态）
    if (thirdPerson) {
        Mat4 base = Mat4::translate(Vec3(player.pos.x, player.pos.y + player.bob, player.pos.z)) *
                    Mat4::rotateY(PI - player.yaw);
        drawParts(playerParts, skinTex, base, vp, player.pose());
    }

    Theme th = theme();
    if (thumbMode) return;   // 抓真实缩略图时只保留纯场景画面
    r.uiBegin();
    r.uiRect(w / 2 - 1, h / 2 - 9, 2, 18, 1, 1, 1);
    r.uiRect(w / 2 - 9, h / 2 - 1, 18, 2, 1, 1, 1);
    // 采集进度条（准星下方，按当前手持工具的采集耗时计算）
    if (breakX >= 0 && breakT > 0.0f && player.mode == mytm::GameMode::Survival) {
        float need = mytm::itemMiningTime(inv.selectedId(), world.getBlock(breakX, breakY, breakZ));
        if (need < 0.05f) need = 0.05f;
        float pr = std::max(0.0f, std::min(1.0f, breakT / need));
        r.uiRect(w / 2 - 26, h / 2 + 16, 52, 8, 0.05f, 0.05f, 0.05f, 0.80f);
        r.uiRect(w / 2 - 24, h / 2 + 18, 48 * pr, 4, 0.32f, 0.80f, 0.26f, 1.0f);
    }
    for (const auto& t : tags) {
        float tw = textWidth(t.text, 1.6f);
        r.uiRect(t.x - tw * 0.5f - 6, t.y - 4, tw + 12, 18, 0.04f, 0.06f, 0.11f, 0.68f);
        label(t.x - tw * 0.5f, t.y, 1.6f, t.text, 1.0f, 0.95f, 0.65f);
    }
    // 左上状态栏
    std::string st = std::string("模式: ") + mytm::modeName(player.mode) +
                     (player.mode == mytm::GameMode::Creative ? " · 飞行" : "");
    if (lan.isActive()) st += "   在线 " + std::to_string(lan.connectedCount()) + " 人";
    if (currentSave.cheats) st += " · 作弊";
    if (currentSave.expMobs || currentSave.expStructures || currentSave.expVoice || currentSave.expLoader)
        st += " · 实验";
    bool surv = player.mode == mytm::GameMode::Survival;
    float panelW = std::max(520.0f, 34.0f + textWidth(st, 1.7f));
    float panelH = surv ? 74.0f : 30.0f;
    if (currentSave.showCoords) panelH += 20.0f;
    r.uiRect(8, 8, panelW, panelH, 0.04f, 0.04f, 0.04f, 0.55f);
    r.uiRect(10, 10, panelW - 4, 1, 0.30f, 0.72f, 0.20f, 0.70f);
    label(18, 15, 1.7f, st, 1, 1, 1);
    if (surv) {
        // 生命
        for (int i = 0; i < 10; ++i) {
            bool on = i * 2 < player.health;
            r.uiRect(18 + i * 14, 44, 10, 10, on ? 0.88f : 0.22f, 0.20f, 0.22f, 0.95f);
            r.uiRect(18 + i * 14, 44, 10, 2, 1.0f, 0.66f, 0.66f, on ? 0.42f : 0.10f);
        }
        label(168, 42, 1.5f, std::to_string(std::max(0, player.health)), 1, 1, 1);
        // 饥饿
        for (int i = 0; i < 10; ++i) {
            bool on = i * 2 < (int)(hunger + 0.5f);
            r.uiRect(206 + i * 12, 44, 9, 10, on ? 0.78f : 0.20f, on ? 0.44f : 0.18f, 0.18f, 0.95f);
            r.uiRect(206 + i * 12, 44, 9, 2, 1.0f, 0.80f, 0.50f, on ? 0.45f : 0.10f);
        }
        label(332, 42, 1.5f, "饱食 " + std::to_string((int)(hunger + 0.5f)), 0.96f, 0.86f, 0.68f);
        // 食物与经验
        r.uiRect(18, 60, 10, 10, 0.82f, 0.22f, 0.20f, 0.95f);
        float fx = 34;
        std::string foodTxt = "苹果 ×" + std::to_string(food) + "  Q 进食";
        label(fx, 59, 1.5f, foodTxt, 0.96f, 0.86f, 0.68f);
        fx += textWidth(foodTxt, 1.5f) + 20;
        std::string xpTxt = "经验 " + std::to_string(xp);
        label(fx, 59, 1.5f, xpTxt, 0.72f, 0.95f, 0.80f);
        fx += textWidth(xpTxt, 1.5f) + 20;
        if (currentSave.keepInventory) label(fx, 59, 1.5f, "死亡不掉落", 0.50f, 0.86f, 0.42f);
    }
    if (currentSave.showCoords) {
        char cb[96];
        std::snprintf(cb, sizeof(cb), "XYZ: %.1f / %.1f / %.1f", player.pos.x, player.pos.y, player.pos.z);
        label(18, surv ? 78 : 40, 1.5f, cb, 0.78f, 0.78f, 0.78f);
    }
    // 右上角基岩版风格 HUD 按钮：视角切换 / 背包 / 聊天 / 麦克风
    float hbW = 210, hbX = w - hbW - 12;
    {
        std::string vlabel = std::string("[F5] 视角: ") + (thirdPerson ? "第三人称" : "第一人称");
        Bk::button(r, hbX, 10, hbW, 34, vlabel, 0, false, true, 1.7f);
        addZone(hbX, 10, hbW, 34, CA_HudView);
        Bk::button(r, hbX, 50, hbW, 34, "[E] 背包与合成", 0, invOpen, true, 1.7f);
        addZone(hbX, 50, hbW, 34, CA_HudInv);
        Bk::button(r, hbX, 90, hbW, 34, "[T] 聊天栏", 0, chatOpen, true, 1.7f);
        addZone(hbX, 90, hbW, 34, CA_HudChat);
        Bk::button(r, hbX, 130, hbW, 34, micOn ? "[V] 正在说话" : "[V] 麦克风", micOn ? 1 : 0, micOn, true, 1.7f);
        addZone(hbX, 130, hbW, 34, CA_HudMic);
    }
    // 聊天历史
    int n = (int)chatLog.size();
    int show = std::min(n, chatOpen ? 7 : 5);
    if (show > 0) {
        float baseY = (chatOpen ? h - 140.0f : h - 70.0f) - show * 21.0f;
        r.uiRect(8, baseY - 5, 620, show * 21.0f + 8, 0.02f, 0.02f, 0.02f, 0.62f);
        for (int i = 0; i < show; ++i) {
            const auto& s = chatLog[n - show + i];
            bool mine = s.rfind("[我]", 0) == 0;
            label(18, baseY + i * 21.0f, 1.7f, clipText(s, 590, 1.7f),
                  mine ? th.ar : 0.92f, mine ? th.ag : 0.95f, mine ? th.ab : 0.98f);
        }
    }
    // 聊天输入栏（位于快捷栏上方）
    if (chatOpen) {
        Bk::box(r, 8, h - 116, 620, 46, {0.06f, 0.06f, 0.06f}, Bk::Green, 0.93f);
        label(20, h - 108, 2.0f, "> " + chatBuf + "_", 1, 1, 1);
        label(20, h - 82, 1.3f, "Enter 发送  ESC 取消  支持中文输入", 0.70f, 0.70f, 0.70f);
    }
    // 底部快捷物品栏（10 格，数字键 / 滚轮切换；显示方块与工具图标）
    {
        const float cell = 46.0f, gap = 4.0f;
        const float total = HOTBAR * cell + (HOTBAR - 1) * gap;
        const float bx0 = (w - total) * 0.5f;
        const float by = h - cell - 14.0f;
        for (int i = 0; i < HOTBAR; ++i) {
            float cxi = bx0 + i * (cell + gap);
            bool sel = inv.selected == i;
            const ItemSlot& sl = inv.hotbar[i];
            r.uiRect(cxi, by, cell, cell, 0.03f, 0.03f, 0.03f, 0.82f);
            r.uiRect(cxi + 2, by + 2, cell - 4, cell - 4, 0.22f, 0.22f, 0.24f, 0.90f);
            if (!sl.empty()) {
                int cnt = sl.count;
                float dim = (player.mode == mytm::GameMode::Survival && cnt <= 0) ? 0.42f : 1.0f;
                drawItemIcon(r, cxi + 5, by + 5, cell - 10, sl.id, dim, 1.0f);
                if (player.mode == mytm::GameMode::Survival) {
                    std::string ct = std::to_string(cnt);
                    label(cxi + cell - 5 - textWidth(ct, 1.3f), by + cell - 17, 1.3f, ct,
                          cnt > 0 ? 1.0f : 0.55f, cnt > 0 ? 1.0f : 0.55f, cnt > 0 ? 1.0f : 0.55f);
                }
            }
            label(cxi + 4, by + 2, 1.1f, i == 9 ? "0" : std::to_string(i + 1), 0.86f, 0.86f, 0.86f);
            if (sel) {
                r.uiRect(cxi - 2, by - 2, cell + 4, 2, 0.36f, 0.85f, 0.28f, 1.0f);
                r.uiRect(cxi - 2, by + cell, cell + 4, 2, 0.36f, 0.85f, 0.28f, 1.0f);
                r.uiRect(cxi - 2, by - 2, 2, cell + 4, 0.36f, 0.85f, 0.28f, 1.0f);
                r.uiRect(cxi + cell, by - 2, 2, cell + 4, 0.36f, 0.85f, 0.28f, 1.0f);
            }
        }
        label(bx0, by - 17, 1.35f,
              "E 背包/合成 · 1-0/滚轮 切换 · 左键 采集/攻击 · 右键 放置/工作台 · Q 进食", 0.90f, 0.90f, 0.90f);
    }
    // 麦克风状态
    if (guestMode && !account.loggedIn()) {
        double rem = std::max(0.0, account.guestRemainMs() - guestAccMs);
        std::string gt = "游客试玩剩余 " + mytm::Account::fmtRemain(rem);
        float gw = textWidth(gt, 1.8f) + 28;
        Bk::box(r, w * 0.5f - gw * 0.5f, 46, gw, 34, mytm::Color{0.35f, 0.10f, 0.06f}, Bk::Border, 0.92f);
        Bk::textC(r, w * 0.5f, 55, 1.8f, gt, {1.0f, 0.86f, 0.42f});
    }
    if (micOn) {
        Bk::box(r, w * 0.5f - 130, 10, 260, 32, Bk::Red, Bk::Border, 0.90f);
        Bk::textC(r, w * 0.5f, 18, 1.7f, "麦克风已开启 · 正在广播", Bk::White);
    } else if (voiceFlash > 0 || voiceHeard) {
        Bk::box(r, w * 0.5f - 130, 10, 260, 32, Bk::GreenDark, Bk::Border, 0.90f);
        Bk::textC(r, w * 0.5f, 18, 1.7f, voiceWho + " 正在讲话", Bk::White);
    }
    if (hudMsgT > 0) label(18, 96, 1.7f, hudMsg, 0.96f, 0.80f, 0.30f);
    Bk::text(r, w - textWidth(mytm::kLanHud, 1.5f) - 16, h - 24, 1.5f, mytm::kLanHud, Bk::GreenHover);
    r.uiEnd();
}

// ---------- 输入与状态机 ----------
void App::handleInput(float dt) {
    if (hudMsgT > 0) hudMsgT -= dt;
    voiceFlash = std::max(0.0f, voiceFlash - dt);
    bool enter = kEnter.edge(win, GLFW_KEY_ENTER);
    bool esc = kEsc.edge(win, GLFW_KEY_ESCAPE);
    bool up = kW.edge(win, GLFW_KEY_W);
    bool down = kS.edge(win, GLFW_KEY_S);
    bool left = kA.edge(win, GLFW_KEY_A);
    bool right = kD.edge(win, GLFW_KEY_D);
    bool ikey = kI.edge(win, GLFW_KEY_I);
    bool okey = kO.edge(win, GLFW_KEY_O);
    bool xkey = kX.edge(win, GLFW_KEY_X);
    bool rkey = kR.edge(win, GLFW_KEY_R);
    bool space = kSpace.edge(win, GLFW_KEY_SPACE);
    int numKey = 0;
    if (k1.edge(win, GLFW_KEY_1)) numKey = 1;
    if (k2.edge(win, GLFW_KEY_2)) numKey = 2;
    if (k3.edge(win, GLFW_KEY_3)) numKey = 3;
    if (k4.edge(win, GLFW_KEY_4)) numKey = 4;
    if (k5.edge(win, GLFW_KEY_5)) numKey = 5;
    if (k6.edge(win, GLFW_KEY_6)) numKey = 6;
    if (k7.edge(win, GLFW_KEY_7)) numKey = 7;
    if (k8.edge(win, GLFW_KEY_8)) numKey = 8;
    if (k9.edge(win, GLFW_KEY_9)) numKey = 9;
    if (k0.edge(win, GLFW_KEY_0)) numKey = 10;
    int tabKey = (numKey >= 1 && numKey <= 5) ? numKey : 0;
    bool qkey = kQ.edge(win, GLFW_KEY_Q);
    bool ekey = kE.edge(win, GLFW_KEY_E);

    double cx, cy;
    glfwGetCursorPos(win, &cx, &cy);
    mx = (float)cx; my = (float)cy;
    clickDown = glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    bool clicked = clickDown && !prevClickDown;
    prevClickDown = clickDown;
    // 菜单状态支持鼠标点击按钮（从后往前命中，后绘制的在上层）；背包打开时同样可点击格子与配方
    if (clicked && (state != 2 || invOpen) && !chatOpen) {
        for (int i = (int)zones.size() - 1; i >= 0; --i) {
            const auto& z = zones[i];
            if (Bk::hit(mx, my, z.x, z.y, z.w, z.h)) {
                triggerClick(z.act, z.arg);
                return;
            }
        }
    }

    if (state == 60) {
        if (enter) triggerClick(CA_GateLogin);
        else if (down || space) triggerClick(CA_GateGuest);
        return;
    }
    if (state == 0) {
        if (up) menuSel = (menuSel + 7) % 8;
        if (down) menuSel = (menuSel + 1) % 8;
        if (enter) triggerClick(CA_Menu, menuSel);
        if (esc) glfwSetWindowShouldClose(win, GLFW_TRUE);
        return;
    }
    if (state == 1) {
        if (up) settingsSel = (settingsSel + 3) % 4;
        if (down) settingsSel = (settingsSel + 1) % 4;
        if (left || right) triggerClick(CA_SettingsRow, (settingsSel + (right ? 1 : 3)) % 4);
        if (enter) triggerClick(CA_SettingsToggle, settingsSel == 0 ? 0 : 1);
        if (esc) state = 0;
        return;
    }
    if (state == 3) {
        auto peers = lan.peers();
        if (up && lanSel > 0) lanSel--;
        if (down && lanSel + 1 < (int)peers.size()) lanSel++;
        if (rkey) triggerClick(CA_LanHost, 1);
        if (kC.edge(win, GLFW_KEY_C)) triggerClick(CA_LanHost, 0);
        if (enter) triggerClick(CA_LanHost, 2);
        if (esc) { lan.stop(); hudMsgT = 0; state = 0; }
        return;
    }
    if (state == 10) {
        if (up && saveSel > 0) saveSel--;
        if (down && saveSel + 1 < (int)saves.size()) saveSel++;
        if (kN.edge(win, GLFW_KEY_N)) triggerClick(CA_SavesNew);
        if (xkey) triggerClick(CA_SavesDelete);
        if (enter) triggerClick(CA_SavesPlay);
        if (esc) state = 0;
        return;
    }
    if (state == 11) {
        auto avail = mods.availableMods();
        int rows = mytmCreateRowCount(createTab, avail.size());
        if (tabKey >= 1 && tabKey <= 5) triggerClick(CA_CreateTab, tabKey - 1);
        if (up) { applySeedText(); createRow = std::max(0, createRow - 1); createEditField = -1; }
        if (down) { applySeedText(); createRow = std::min(std::max(0, rows - 1), createRow + 1); createEditField = -1; }
        int step = right ? 1 : -1;
        if (kN.edge(win, GLFW_KEY_N)) { applySeedText(); createTab = 0; createRow = 0; createEditField = 0; }
        if (rkey) {
            createSeed = (unsigned)(std::rand() % 90000000u) + 1000000u;
            createSeedText = std::to_string(createSeed);
            notice("已生成新种子：" + std::to_string(createSeed));
        }
        if (left || right || space) {
            if (createTab == 0) {
                if (createRow == 1) triggerClick(CA_CreateToggle, createMode == mytm::GameMode::Survival ? 102 : 101);
                else if (createRow == 2) triggerClick(CA_CreateToggle, 110 + (createDiff + step + 4) % 4);
            } else if (createTab == 2) {
                if (createRow == 0) triggerClick(CA_CreateToggle, 200 + (quality + step + 4) % 4);
                else if (createRow == 1) triggerClick(CA_CreateToggle, 401);
                else if (createRow == 2) triggerClick(CA_CreateToggle, 200 + 10 + (fovIdx + step + 4) % 4);
                else if (createRow == 3) {
                    int v = (int)std::lround(audio.volume() * 4.0f);
                    triggerClick(CA_CreateToggle, 200 + 30 + (v + step + 5) % 5);
                } else triggerClick(CA_CreateToggle, 400 + createRow);
            } else triggerClick(CA_CreateToggle, (createTab == 3 ? 500 : 600) + createRow);
        }
        if (kC.edge(win, GLFW_KEY_C)) triggerClick(CA_CreateGo);
        if (enter) {
            if (createEditField != -1) { applySeedText(); createEditField = -1; }
            else triggerClick(CA_CreateGo);
        }
        if (esc) {
            if (createEditField != -1) { applySeedText(); createEditField = -1; }
            else state = 10;
        }
        return;
    }
    if (state == 20) {
        auto avail = mods.availableMods();
        if (up && modSel > 0) modSel--;
        if (down && modSel + 1 < (int)avail.size()) modSel++;
        if (kF.edge(win, GLFW_KEY_F)) triggerClick(CA_ModsToggle, 0);
        if (enter && !avail.empty()) {
            const auto& m = avail[modSel];
            auto v = mods.enabled();
            auto it = std::find(v.begin(), v.end(), m.id);
            if (it == v.end()) { v.push_back(m.id); notice("已启用 " + m.name); }
            else { v.erase(it); notice("已禁用 " + m.name); }
            mods.setEnabled(v);
            applyRules();
            audio.play(mytm::Sfx::Click);
        }
        if (kD.edge(win, GLFW_KEY_D)) triggerClick(CA_ModsToggle, 3);
        if (ikey || okey) triggerClick(CA_ModsToggle, ikey ? 1 : 2);
        if (xkey) triggerClick(CA_ModsToggle, 4);
        if (esc) state = 0;
        return;
    }
    if (state == 21) { if (esc) state = 20; return; }
    if (state == 30) {
        const auto& ls = mods.loaders();
        if (up && loaderSel > 0) loaderSel--;
        if (down && loaderSel + 1 < (int)ls.size()) loaderSel++;
        if (enter && !ls.empty()) triggerClick(CA_LoaderRow, loaderSel);
        if (kF.edge(win, GLFW_KEY_F)) triggerClick(CA_ModsToggle, 0);
        if (kD.edge(win, GLFW_KEY_D)) triggerClick(CA_ModsToggle, 3);
        if (ikey || okey) triggerClick(CA_ModsToggle, ikey ? 1 : 2);
        if (xkey) {
            if (!ls.empty()) {
                if (ls[loaderSel].official) notice("官方加载器只能卸载其启用开关（按 F）");
                else if (mods.removeLoader(ls[loaderSel].id)) { loaderSel = 0; applyRules(); notice("已卸载自定义加载器"); }
            }
        }
        if (esc) state = 0;
        return;
    }
    if (state == 31) { if (esc) state = 30; return; }
    if (state == 40) {
        if (left && tutorialPage > 0) { tutorialPage--; audio.play(mytm::Sfx::Click); }
        if (right && tutorialPage < 3) { tutorialPage++; audio.play(mytm::Sfx::Click); }
        if (esc) state = 0;
        return;
    }
    if (state == 6) {
        // 自定义皮肤页：↑↓ 选择皮肤，Enter 应用，I 系统选择 PNG，O 从目录选择
        if (up && skinSel > 0) skinSel--;
        if (down && skinSel + 1 < (int)skinFiles.size()) skinSel++;
        if (enter && !skinFiles.empty()) { applySkin(skinSel); }
        if (ikey) triggerClick(CA_SkinPick);
        if (okey) triggerClick(CA_SkinList);
        if (rkey) nextSkin();
        if (esc) state = 0;
        return;
    }
    if (state == 41) {
        if (up && pickerSel > 0) pickerSel--;
        if (down && pickerSel + 1 < (int)pickerFiles.size()) pickerSel++;
        if (rkey) refreshPicker();
        if (enter) triggerClick(CA_SavesPlay);
        if (ikey) triggerClick(CA_ModsToggle, 1);
        if (esc) state = (pickerExt == ".MY") ? 20 : (pickerExt == ".MH" ? 30 : 6);
        return;
    }
    if (state == 50) {
        if (up) pauseSel = (pauseSel + 3) % 4;
        if (down) pauseSel = (pauseSel + 1) % 4;
        if (enter) triggerClick(CA_Pause, pauseSel);
        if (esc) triggerClick(CA_Pause, 0);
        return;
    }

    // ===== 游戏状态 =====
    // 背包 / 合成界面打开时：E 或 ESC 关闭，其余输入暂停（画面仍然渲染）
    if (invOpen) {
        if (ekey || esc) closeInventory();
        return;
    }
    InputState in;
    if (chatOpen) {
        scrollDelta = 0.0;
        if (enter) {
            if (!chatBuf.empty()) {
                if (lan.isActive()) lan.sendChat(chatBuf);
                else chatLog.push_back("[系统] 未加入局域网房间，消息仅在本地显示");
                chatLog.push_back("[我] " + chatBuf);
                if ((int)chatLog.size() > 30) chatLog.erase(chatLog.begin(), chatLog.begin() + 5);
                audio.play(mytm::Sfx::Chat);
            }
            chatBuf.clear();
            chatOpen = false;
            glfwSetInputMode(win, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
            haveMouse = false;
        }
        if (esc) {
            chatOpen = false;
            chatBuf.clear();
            glfwSetInputMode(win, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
            haveMouse = false;
        }
    } else {
        if (kT.edge(win, GLFW_KEY_T)) {
            chatOpen = true;
            glfwSetInputMode(win, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            audio.play(mytm::Sfx::Click);
        }
        if (ekey) {
            openInventory(mytm::craftingTableNear(world, player.pos));
            return;
        }
        if (glfwGetKey(win, GLFW_KEY_W) == GLFW_PRESS) in.moveZ += 1;
        if (glfwGetKey(win, GLFW_KEY_S) == GLFW_PRESS) in.moveZ -= 1;
        if (glfwGetKey(win, GLFW_KEY_D) == GLFW_PRESS) in.moveX += 1;
        if (glfwGetKey(win, GLFW_KEY_A) == GLFW_PRESS) in.moveX -= 1;
        in.jump = glfwGetKey(win, GLFW_KEY_SPACE) == GLFW_PRESS;
        in.sneak = glfwGetKey(win, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS;
        player.speedScale = in.sneak && player.mode == mytm::GameMode::Survival ? 1.0f :
                            (glfwGetKey(win, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ? 1.6f : rules.playerSpeed);
        double mx, my;
        glfwGetCursorPos(win, &mx, &my);
        if (haveMouse) { in.lookDX = (float)(mx - lastX); in.lookDY = (float)(my - lastY); }
        lastX = mx; lastY = my; haveMouse = true;

        // 快捷栏：数字键 1-9/0 选择，滚轮切换
        if (numKey >= 1 && numKey <= 10) {
            inv.selected = (numKey == 10) ? 9 : numKey - 1;
            audio.play(mytm::Sfx::Click);
        }
        if (scrollDelta != 0.0) {
            inv.selected = (inv.selected + (scrollDelta < 0.0 ? 1 : HOTBAR - 1)) % HOTBAR;
            scrollDelta = 0.0;
            audio.play(mytm::Sfx::Click);
        }
        // Q 进食（生存）
        if (qkey) {
            if (player.mode == mytm::GameMode::Survival) {
                if (food <= 0) { notice("没有食物了，击倒生物可获得食物"); audio.play(mytm::Sfx::Empty); }
                else if (hunger >= 19.5f) notice("现在还不饿");
                else {
                    food--;
                    hunger = std::min(20.0f, hunger + 6.0f);
                    audio.play(mytm::Sfx::Eat);
                    notice("吃下苹果，饱食度回升");
                }
            }
        }
        if (kF5.edge(win, GLFW_KEY_F5)) thirdPerson = !thirdPerson;
        if (kP.edge(win, GLFW_KEY_P)) timeOfDay = std::fmod(timeOfDay + 0.25f, 1.0f);
        if (kF.edge(win, GLFW_KEY_F)) {
            player.mode = (player.mode == mytm::GameMode::Survival) ? mytm::GameMode::Creative
                                                                     : mytm::GameMode::Survival;
            notice(std::string("已切换至") + mytm::modeName(player.mode) + "模式");
            audio.play(mytm::Sfx::Click);
        }
    }

    // 麦克风按住说话（V）
    bool vDown = glfwGetKey(win, GLFW_KEY_V) == GLFW_PRESS && !chatOpen;
    if (vDown && !micOn) {
        if (mic.start()) {
            micOn = true;
            audio.play(mytm::Sfx::VoiceOn);
        } else {
            notice("麦克风不可用，请检查设备权限");
            audio.play(mytm::Sfx::Error);
        }
    } else if (!vDown && micOn) {
        micOn = false;
        mic.stop();
        audio.play(mytm::Sfx::VoiceOff);
    }
    if (micOn) {
        auto pcm = mic.read();
        if (!pcm.empty()) lan.sendVoice(pcm.data(), pcm.size(), mytm::MicCapture::kRate);
    }

    player.update(in, world, dt);
    // 音效：跳跃 / 落地
    if (player.justJumped) audio.play(mytm::Sfx::Jump);
    if (player.justLanded) audio.play(mytm::Sfx::Land);
    float hsp = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
    if (player.onGround && hsp > 0.6f) {
        double period = player.speedScale > 1.2f ? 0.28 : 0.36;
        if (player.walkCycle * period > stepClock + 0.5) {
            stepClock = player.walkCycle * period;
            int gx = (int)player.pos.x, gz = (int)player.pos.z;
            uint8_t g = world.getBlock(gx, (int)player.pos.y - 1, gz);
            audio.play(g == GRASS || g == SAND ? mytm::Sfx::StepGrass : mytm::Sfx::StepStone);
        }
    }
    // 生存饥饿：活动消耗饱食度，过低扣血；较高时缓慢回血
    if (player.mode == mytm::GameMode::Survival) {
        float drain = hsp > 3.2f ? 0.16f : (hsp > 0.4f ? 0.07f : 0.03f);
        hunger = std::max(0.0f, hunger - dt * drain);
        if (hunger <= 0.01f) {
            hungerHurtT -= dt;
            if (hungerHurtT <= 0.0f) {
                player.health -= 1;
                hungerHurtT = 2.5f;
                player.hurt = true;
            }
        } else if (hunger > 16.0f && player.health < 20) {
            regenT += dt;
            if (regenT >= 4.0f) { player.health = std::min(20, player.health + 1); regenT = 0.0f; }
        } else {
            regenT = 0.0f;
        }
    }
    if (player.hurt) audio.play(mytm::Sfx::Hurt);
    if (player.health <= 0) {
        if (player.mode == mytm::GameMode::Survival) {
            bool keep = currentSave.keepInventory;
            if (!keep) inv.clear();
            hunger = 20.0f;
            notice(keep ? "死亡不掉落已生效：重生并保留物品" : "你倒下了，已在出生点重生（物品已清空）");
        } else {
            notice("已回到出生点");
        }
        player.health = 20;
        player.pos = world.findSpawn();
        breakT = 0.0f; breakX = -1;
    }
    for (auto& m : mobs) {
        float ss = 1.0f;
        auto it = rules.mobSpeed.find(speciesName(m.species));
        if (it != rules.mobSpeed.end()) ss = it->second;
        m.update(dt, world, ss, 1.0f);
    }
    // 被击倒的生物过一段时间自然补充
    mobRespawnT -= dt;
    if (mobTarget > 0 && (int)mobs.size() < mobTarget && mobRespawnT <= 0.0f) {
        mobRespawnT = 7.0f;
        auto extra = spawnMobs(world, (unsigned)(std::rand() % 900000u) + 31u, rules.mobSpawn, 1);
        if (!extra.empty() && length(extra[0].pos - player.pos) > 9.0f) mobs.push_back(extra[0]);
    }
    mobCryT -= dt;
    if (mobCryT <= 0 && !mobs.empty()) {
        const Mob& m = mobs[0];
        if (length(m.pos - player.pos) < 14.0f) audio.play(mytm::Sfx::MobCry);
        mobCryT = 5.0f + (float)(m.seed % 5);
    }

    netT += dt;
    if (lan.isActive() && netT >= 0.1) {
        netT = 0.0;
        std::string sk;
        if (!skinFiles.empty()) sk = fs::path(skinFiles[skinIndex]).filename().string();
        lan.sendPlayer(player.pos.x, player.pos.y, player.pos.z,
                       player.yaw, player.pitch, sk);
    }
    std::vector<BlockEdit> edits;
    lan.poll(edits);
    for (const auto& e : edits) world.setBlock(e.x, e.y, e.z, e.block);
    if (!edits.empty()) rebuildWorld();

    std::vector<ChatMessage> chats;
    lan.pollChat(chats);
    for (const auto& c : chats) {
        if (c.name == lan.name()) continue;   // 主机自己发的消息已以 [我] 显示，避免重复
        chatLog.push_back(c.name + ": " + c.text);
        audio.play(mytm::Sfx::Chat);
    }
    std::vector<VoicePacket> voices;
    lan.pollVoice(voices);
    for (const auto& v : voices) {
        if (!v.pcm.empty()) audio.playPcm(v.pcm.data(), v.pcm.size(), v.rate);
        voiceWho = v.name;
        voiceFlash = 0.9f;
    }
    if ((int)chatLog.size() > 30) chatLog.erase(chatLog.begin(), chatLog.begin() + (chatLog.size() - 30));

    cam.eye = player.eyePos();
    cam.yaw = player.yaw;
    cam.pitch = player.pitch;

    if (!chatOpen) {
        bool L = glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
        static bool prevL = false;
        bool leftEdge = L && !prevL;
        bool R = glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
        static bool prevR = false;
        bool rightEdge = R && !prevR;
        bool attacked = false;
        // 左键点按优先攻击近处生物（受击逃跑、击倒掉落食物）
        if (leftEdge) {
            int bi = -1;
            if (raycastMob(mobs, cam.eye, cam.forward(), 4.5f, bi)) {
                Mob& m = mobs[bi];
                attacked = true;
                int dmg = (player.mode == mytm::GameMode::Creative)
                              ? 100 : mytm::itemAttackDamage(inv.selectedId());
                m.health -= dmg;
                m.flee = 4.0f;
                m.fleeFrom = player.pos;
                Vec3 push = m.pos - player.pos;
                push.y = 0.0f;
                float pl = length(push);
                if (pl > 0.01f) m.pos = m.pos + push * (0.45f / pl);
                audio.play(mytm::Sfx::Attack);
                breakT = 0.0f; breakX = -1;
                if (m.health <= 0) {
                    food += 1;
                    xp += 2;
                    notice(std::string("击倒 ") + speciesName(m.species) + " · 获得食物 ×1");
                    audio.play(mytm::Sfx::MobDie);
                    mobs.erase(mobs.begin() + bi);
                    mobRespawnT = std::min(mobRespawnT, 6.0f);
                } else {
                    audio.play(mytm::Sfx::MobHurt);
                }
            }
        }
        // 按住左键采集方块：创造/瞬破即时，生存按方块硬度计时，采到后物品入栏
        if (L && !attacked) {
            RayHit h = raycastBlock(world, cam.eye, cam.forward(), 6.0f);
            bool instant = (player.mode == mytm::GameMode::Creative) ||
                           (currentSave.cheats && currentSave.instaBreak);
            if (h.hit) {
                if (breakX != h.x || breakY != h.y || breakZ != h.z) {
                    breakX = h.x; breakY = h.y; breakZ = h.z; breakT = 0.0f;
                }
                bool done = instant;
                if (!instant) {
                    breakT += dt;
                    uint8_t blk = world.getBlock(h.x, h.y, h.z);
                    float need = mytm::itemMiningTime(inv.selectedId(), blk);
                    if (need < 0.05f) need = 0.05f;
                    done = breakT >= need;
                }
                if (done && (instant || h.y > 1)) {
                    uint8_t old = world.getBlock(h.x, h.y, h.z);
                    if (old == WOOD) {
                        // 砍树：从这块原木出发，把整棵连通的树干一起砍倒
                        std::vector<std::array<int, 3>> logs;
                        mytm::collectTreeLogs(world, h.x, h.y, h.z, logs, 48);
                        int n = 0;
                        for (const auto& c : logs) {
                            world.setBlock(c[0], c[1], c[2], AIR);
                            lan.sendBlock(c[0], c[1], c[2], AIR);
                            mytm::SaveStore::appendEdit(currentSave.name, {c[0], c[1], c[2], AIR});
                            ++n;
                        }
                        if (n > 0) {
                            rebuildWorld();
                            audio.play(mytm::Sfx::Dig);
                            if (player.mode == mytm::GameMode::Survival) {
                                int gotN = inv.add(WOOD, n);
                                xp += n;
                                notice("砍倒一棵树 · 获得 原木 ×" + std::to_string(gotN));
                                audio.play(mytm::Sfx::Pickup);
                            } else {
                                notice("砍倒一棵树（" + std::to_string(n) + " 块原木）");
                            }
                        }
                    } else {
                        world.setBlock(h.x, h.y, h.z, AIR);
                        rebuildWorld();
                        lan.sendBlock(h.x, h.y, h.z, AIR);
                        mytm::SaveStore::appendEdit(currentSave.name, {h.x, h.y, h.z, AIR});
                        audio.play(mytm::Sfx::Dig);
                        if (player.mode == mytm::GameMode::Survival) {
                            uint8_t got = blockDropOf(old);
                            if (got > 0 && got < BLOCK_COUNT) {
                                inv.add(got, 1);
                                xp += 1;
                                notice(std::string("获得 ") + blockChineseName(got) + " ×1");
                                audio.play(mytm::Sfx::Pickup);
                            }
                        }
                    }
                    breakT = 0.0f; breakX = -1;
                }
            } else {
                breakT = 0.0f; breakX = -1;
            }
        } else if (!L) {
            breakT = 0.0f; breakX = -1;
        }
        prevL = L;
        // 右键：对着工作台打开合成界面；否则放置快捷栏选中的方块（生存消耗库存，创造无限）
        if (rightEdge && !attacked) {
            RayHit h = raycastBlock(world, cam.eye, cam.forward(), 6.0f);
            if (h.hit && world.getBlock(h.x, h.y, h.z) == CRAFTING_TABLE) {
                openInventory(true);
                return;
            }
            int selId = inv.selectedId();
            if (h.hit) {
                if (!mytm::isBlockItem(selId)) {
                    notice("当前手持的不是方块：按 E 打开背包选择要放置的方块");
                    audio.play(mytm::Sfx::Empty);
                } else {
                    uint8_t sel = (uint8_t)selId;
                    bool can = (player.mode == mytm::GameMode::Creative) || inv.selectedSlot().count > 0;
                    int px = h.x + h.nx, py = h.y + h.ny, pz = h.z + h.nz;
                    if (!can) {
                        notice(std::string("没有") + blockChineseName(sel) + "，先左键采集或按 F 切创造");
                        audio.play(mytm::Sfx::Empty);
                    } else if (world.getBlock(px, py, pz) == AIR) {
                        world.setBlock(px, py, pz, sel);
                        rebuildWorld();
                        lan.sendBlock(px, py, pz, sel);
                        mytm::SaveStore::appendEdit(currentSave.name, {px, py, pz, sel});
                        if (player.mode == mytm::GameMode::Survival) {
                            ItemSlot& hs = inv.selectedSlot();
                            if (hs.count > 0) hs.count--;
                            if (hs.count <= 0) hs.clear();
                        }
                        audio.play(mytm::Sfx::Place);
                        if (sel == CRAFTING_TABLE)
                            notice("工作台已放置：靠近后按 E 或右键工作台即可合成工具");
                    }
                }
            }
        }
        prevR = R;
    }
    if (esc) {
        pauseSel = 0;
        state = 50;
        glfwSetInputMode(win, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        audio.play(mytm::Sfx::Click);
    }
}

void App::shot(const std::string& name) {
    std::vector<unsigned char> pix((size_t)w * h * 3), flip((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pix.data());
    for (int y = 0; y < h; ++y)
        std::memcpy(&flip[(size_t)y * w * 3], &pix[(size_t)(h - 1 - y) * w * 3], (size_t)w * 3);
    std::string path = demoDir + "/" + name;
    stbi_write_png(path.c_str(), w, h, 3, flip.data(), w * 3);
    std::printf("[shot] %s\n", path.c_str());
}

int main(int argc, char** argv) {
#ifdef __APPLE__
    {
        // macOS .app 包：切换工作目录到 Contents/Resources，使 assets/skins 与 examples 可按相对路径找到
        char exeBuf[4096];
        uint32_t exeSz = sizeof(exeBuf);
        if (_NSGetExecutablePath(exeBuf, &exeSz) == 0) {
            std::error_code ec;
            std::filesystem::path res = std::filesystem::path(exeBuf).parent_path().parent_path() / "Resources";
            if (std::filesystem::exists(res, ec)) std::filesystem::current_path(res, ec);
        }
    }
#endif
    App app;
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--demo" && i + 1 < argc) {
            app.demo = true;
            app.demoDir = argv[++i];
        }
    }
    if (!app.init()) return 1;
    g_app = &app;

    if (app.demo) {
        // 启动加载画面截图（真实加载到第 4 步时的中间状态）
        app.loadStep(); app.loadStep(); app.loadStep(); app.loadStep();
        app.loadShown_ = 0.47f;
        app.loadBlink_ = 0.55f;
        app.render(); app.shot("00_loading.png");
        while (app.loadStep_ < App::LOAD_STEPS) app.loadStep();
        app.finishLoading();
        app.menuT = 0.6f;
        app.render(); app.shot("01_menu.png");
        app.state = 1; app.render(); app.shot("02_settings.png");
        app.state = 11; app.createTab = 0; app.createRow = 1; app.render(); app.shot("09_create_save.png");
        app.createTab = 1; app.createRow = 1; app.render(); app.shot("14_create_mods.png");
        app.createTab = 2; app.createRow = 0; app.render(); app.shot("17_create_settings.png");
        app.createTab = 3; app.createRow = 0; app.render(); app.shot("15_create_exp.png");
        app.createTab = 4; app.createRow = 1; app.render(); app.shot("16_create_cheats.png");
        // 换一个种子：左上角预览会立即重建为对应种子的真实游戏画面
        app.createTab = 0; app.createRow = 3;
        app.createSeed = 20261228u; app.createSeedText = "20261228";
        app.render(); app.shot("19_create_seed.png");
        app.createSeed = 20261227u; app.createSeedText = "20261227";
        app.createTab = 0; app.createRow = 0;
        app.state = 20; app.mods.setEnabled({"FHL_CLOUD_SHEEP", "FHL_LIGHT_STEP"});
        app.applyRules(); app.render(); app.shot("10_mods.png");
        app.state = 30; app.render(); app.shot("11_loaders.png");
        app.state = 40; app.tutorialPage = 0; app.render(); app.shot("13_tutorial.png");
        app.tutorialPage = 1; app.render(); app.shot("13_tutorial_2.png");
        app.tutorialPage = 2; app.render(); app.shot("13_tutorial_3.png");
        app.tutorialPage = 3; app.render(); app.shot("13_tutorial_4.png");
        app.tutorialPage = 0;
        app.state = 0;

        mytm::SaveInfo s;
        s.name = "默认世界";
        s.mode = mytm::GameMode::Survival;
        app.startSave(s);
        InputState none;
        for (int i = 0; i < 90; ++i) app.player.update(none, app.world, 1.0f / 60.0f);
        app.player.yaw = 0.9f; app.player.pitch = -0.12f;
        // 演示背包装有采集到的方块、工具与生存状态
        app.inv.clear();
        app.inv.add(GRASS, 12); app.inv.add(DIRT, 24); app.inv.add(STONE, 8); app.inv.add(WOOD, 16);
        app.inv.add(PLANKS, 20); app.inv.add(SAND, 4); app.inv.add(COBBLE, 18); app.inv.add(BRICK, 3);
        app.inv.add(LEAVES, 18); app.inv.add(SNOW, 2);
        app.inv.add(CRAFTING_TABLE, 1); app.inv.add(mytm::ITEM_STICK, 6);
        app.inv.add(mytm::ITEM_WOOD_PICK, 1); app.inv.add(mytm::ITEM_STONE_AXE, 1);
        app.inv.selected = 0;
        app.hunger = 14.0f; app.food = 2; app.xp = 7;
        app.render(); app.shot("03_game.png");

        // 工作台与背包 / 合成栏界面（把工作台放在脚边，处于「已连接工作台」状态）
        {
            int tx = (int)std::floor(app.player.pos.x) + 1;
            int tz = (int)std::floor(app.player.pos.z);
            int ty = app.world.columnSurface(tx, tz);
            if (ty > 0) {
                app.world.setBlock(tx, ty + 1, tz, CRAFTING_TABLE);
                app.rebuildWorld();
            }
            app.invOpen = true; app.invOpenTable = true;
            app.render(); app.shot("20_inventory.png");
            app.invOpen = false; app.invOpenTable = false;
        }

        // 自定义皮肤页（左侧皮肤列表 + 右侧 3D 预览 + 导入按钮）
        {
            app.state = 6; app.skinSel = app.skinIndex;
            app.render(); app.shot("21_skins.png");
            app.state = 2;
        }

        app.raytrace = true; app.rebuildWorld();
        app.render(); app.shot("04_raytrace.png");
        app.raytrace = false; app.rebuildWorld();

        InputState fwd; fwd.moveZ = 1;
        for (int i = 0; i < 34; ++i) {
            app.player.update(fwd, app.world, 1.0f / 60.0f);
        }
        app.thirdPerson = true;
        app.render(); app.shot("05_third_person_walk.png");
        app.thirdPerson = false;

        // 四只不同物种同框展示多方块模型
        if (app.mobs.size() >= 4) {
            float fx = std::sin(app.player.yaw), fz = -std::cos(app.player.yaw);
            float mx = app.player.pos.x + fx * 3.4f;
            float mz = app.player.pos.z + fz * 3.4f;
            int mh = app.world.columnSurface((int)mx, (int)mz);
            if (mh > 0) {
                const Species sps[4] = {Species::Sheep, Species::Pig, Species::Cow, Species::Chicken};
                for (int i = 0; i < 4; ++i) {
                    app.mobs[i].species = sps[i];
                    app.mobs[i].pos = Vec3(mx - 1.2f + i * 0.8f, (float)mh + 1.0f, mz - (i % 2) * 0.6f);
                    app.mobs[i].yaw = app.player.yaw + PI;
                    app.mobs[i].phase = 0.7f + i * 0.4f;
                }
                app.player.pitch = -0.22f;
                app.render(); app.shot("06_mob.png");
            }
        }
        // 聊天栏与语音状态
        app.chatLog.push_back("MOUSTACHE_HOST: 欢迎来到局域网世界");
        app.chatLog.push_back("[我] 这套多方块生物真可爱");
        app.chatOpen = true;
        app.chatBuf = "来一起建造木屋吧";
        app.voiceWho = "MOUSTACHE_HOST";
        app.voiceFlash = 1.0f;
        app.render(); app.shot("12_chat.png");
        app.chatOpen = false;

        app.state = 3; app.lan.host("MOUSTACHE_HOST");
        app.render(); app.shot("07_lan.png");
        app.lan.stop();
        app.state = 50; app.pauseSel = 1; app.render(); app.shot("18_pause.png");
        // 存档列表：显示刚才进入/退出时抓取的真实游戏截图缩略图
        app.state = 10; app.saveSel = 0; app.render(); app.shot("08_saves.png");
        glfwTerminate();
        return 0;
    }

    double last = glfwGetTime();
    while (!glfwWindowShouldClose(app.win)) {
        double now = glfwGetTime();
        float dt = (float)(now - last);
        last = now;
        if (dt > 0.1f) dt = 0.1f;
        app.menuT += dt;
        app.timeOfDay += dt * 0.004f;
        if (app.timeOfDay > 1.0f) app.timeOfDay -= 1.0f;
        app.account.poll();
        app.checkAccount();
        // 游客试玩累计计时：游戏内 5 分钟到点强制踢回登录入口
        if (app.state == 2 && app.guestMode && !app.account.loggedIn()) {
            app.guestAccMs += (double)dt * 1000.0;
            app.guestFlushT += dt;
            if (app.guestFlushT >= 2.0f) { app.guestFlushT = 0.0f; app.flushGuest(); }
            if (app.account.guestRemainMs() - app.guestAccMs <= 0.0) {
                app.flushGuest();
                app.guestMode = false;
                app.state = 60;
                app.notice("游客试玩 5 分钟已结束，请登录 OLKM 账号后永久游玩", 6.0f);
                glfwSetInputMode(app.win, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            }
        } else if (app.state != 2 && app.guestAccMs > 0.0) {
            app.flushGuest();
        }
        if (app.state == -1) {
            app.loadingTick(dt);
        } else {
            app.handleInput(dt);
        }
        app.render();
        glfwSwapBuffers(app.win);
        glfwPollEvents();
    }
    if (app.micOn) app.mic.stop();
    app.lan.stop();
    glfwTerminate();
    return 0;
}
