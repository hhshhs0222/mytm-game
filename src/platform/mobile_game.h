// MyTM 移动端（Android / iOS）共享游戏核心
// 与桌面端一致的真实地形、多方块生物、生存/创造玩法、快捷栏、饥饿、聊天、局域网联机与触控操作。
// 平台壳只负责：创建 GL 上下文、转发触摸/文本输入、提供原生 PCM 输出。
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "core/block.h"
#include "core/account.h"
#include "core/inventory.h"
#include "core/items.h"
#include "core/world.h"
#include "core/player.h"
#include "core/camera.h"
#include "core/skin.h"
#include "core/mob.h"
#include "audio/audio.h"
#include "net/lan.h"
#include "render/renderer.h"

// 平台诊断日志钩子（iOS 壳用它把启动/卡死位置写到文件）
extern void (*g_mobileLogHook)(const char* msg);

class MobileGame {
public:
    MobileGame();
    ~MobileGame();

    // GL 上下文就绪后调用一次；r 需已 init() 且生命周期长于本对象
    void init(Renderer* r);
    // 销毁 GL 资源与网络连接（GL 上下文销毁前调用）
    void shutdown();
    void resize(int w, int h);

    void tick(float dt);     // 每帧逻辑更新（平台帧循环调用）
    void render();           // 每帧绘制（3D 场景 + 2D HUD）

    // 触摸事件：action 0 按下 / 1 移动 / 2 抬起；坐标为绘制像素，左上原点
    void touch(int id, int action, float x, float y);
    // 平台输入弹窗提交聊天文本 / 加入房间地址（IP 或 IP:端口）
    void submitChat(const std::string& text);
    // OLKM 登录：iOS 不支持回环（应用在后台会被挂起），平台壳设为 false 走 mytm://oauth/callback
    void setLoopbackLogin(bool on) { loopbackLogin_ = on; }
    mytm::Account& account() { return account_; }
    // 刘海 / 灵动岛 / 底部指示条安全区（绘制像素）：界面与按钮自动避开
    void setSafeArea(int l, int t, int r, int bter);
    bool guestMode() const { return guestMode_; }
    bool requestJoin(const std::string& addr);
    void startGame();
    void backToMenu();
    void togglePause();

    int state() const { return (int)state_; }   // 0 主菜单 / 1 游戏中 / 2 暂停 / 3 加载中 / 4 登录入口
    int loadStepIndex() const { return loadStep_; }
    int width() const { return w_; }
    int height() const { return h_; }
    bool wantsQuit() const { return quit_; }
    bool chatOpen() const { return chatOpen_; }
    bool inGame() const { return state_ == State::Play || state_ == State::Paused; }
    bool loading() const { return state_ == State::Loading; }
    mytm::AudioEngine& audio() { return audio_; }
    LanSession& lan() { return lan_; }
    const mytm::GameMode& mode() const { return player_.mode; }

    // 平台壳回调：平台需要弹出系统输入框时回调
    std::function<void()> onRequestChatInput;
    std::function<void()> onRequestJoinInput;
    std::function<void()> onQuit;

private:
    enum class State { Menu = 0, Play = 1, Paused = 2, Loading = 3, Gate = 4 };
    enum Act {
        A_None = 0,
        A_Jump, A_Crouch, A_Attack, A_Place, A_Eat, A_View, A_Chat, A_Mic, A_Pause,
        A_MenuStart, A_MenuJoin, A_MenuQuit, A_MenuSkin,
        A_GateLogin, A_GateGuest,
        A_PauseResume, A_PauseView, A_PauseMode, A_PauseEat, A_PauseMenu,
        A_Hotbar, A_ChatPhrase, A_ChatInput, A_ChatClose,
        A_Inv, A_InvSlot, A_InvCraft, A_InvClose, A_InvDrop, A_InvGive,
    };
    struct Btn {
        float x, y, w, h;   // 逻辑坐标（高 720）
        int act = A_None, arg = 0;
    };
    struct AnimPart {
        GpuMesh mesh;
        Vec3 pivot;
    };
    struct NameTag {
        float x, y;          // 绘制像素
        std::string text;
    };

    static constexpr int HOTBAR = 10;

    // OLKM 账号与游客试玩
    mytm::Account account_;
    bool loopbackLogin_ = true;
    bool guestMode_ = false;
    double guestAccMs_ = 0.0;
    float guestFlushT_ = 0.0f;
    void drawGate();
    void checkAccountState();
    void flushGuestTime();
    void kickGuest();
    // 安全区（像素原始值 + 逻辑坐标）
    int safeLpx_ = 0, safeTpx_ = 0, safeRpx_ = 0, safeBpx_ = 0;
    float insL_ = 0.0f, insT_ = 0.0f, insR_ = 0.0f, insB_ = 0.0f;

    // 渲染
    Renderer* r_ = nullptr;
    int w_ = 0, h_ = 0;
    float scale_ = 1.0f;     // 绘制像素 / 逻辑像素
    float wL_ = 1280.0f;     // 逻辑宽度（逻辑高度固定 720）
    State state_ = State::Menu;
    std::vector<Btn> buttons_;

    // 世界与模型
    World world_;                                           // 游戏世界
    World menuWorld_;                                       // 主菜单展示世界（真实地形 + 展示平台）
    std::vector<GpuMesh> menuMeshes_;
    Player player_;
    Camera cam_;
    Skin skin_;
    std::vector<Mob> mobs_;
    std::vector<Mob> showMobs_;                     // 主菜单展示用生物（4 物种）
    std::vector<GpuMesh> chunkMeshes_;
    std::vector<AnimPart> playerParts_;
    std::map<int, std::vector<AnimPart>> mobMeshes_;
    unsigned atlasTex_ = 0, skinTex_ = 0, mobTex_ = 0;
    Vec3 menuPlayerPos_;                                   // 主菜单展示玩家站位
    Vec3 menuPlatform_;                                    // 主菜单展示平台顶面中心
    std::vector<NameTag> nameTags_;                        // 联机远端玩家名牌（像素坐标）
    int layoutState_ = -1;                                 // buttons_ 对应的界面状态
    bool layoutChat_ = false;
    bool layoutInv_ = false;

    // 启动加载条（基岩版风格）
    int loadStep_ = 0;
    float loadShown_ = 0.0f, loadT_ = 0.0f, loadBlink_ = 0.0f;
    int loadTip_ = 0;
    static constexpr int LOAD_STEPS = 8;
    void loadingTick(float dt);
    void drawLoading();

    // 皮肤（支持 mytm_data/skins 与 assets/skins 下的 64×64 PNG）
    std::vector<std::string> skinFiles_;
    int skinIndex_ = 0;
    std::string currentSkinName() const;
    void loadSkins();
    void applySkin(int idx);

    // 玩法状态（与桌面端保持一致：通用 37 格物品栏 + 工作台合成）
    mytm::Inventory inv_;
    bool invOpen_ = false, invOpenTable_ = false;
    int heldId_ = -1, heldCount_ = 0;
    void drawInventory();
    void openInventory(bool withTable);
    void closeInventory();
    void returnHeld();
    void invClickSlot(int idx);
    void doCraft(int idx);
    int food_ = 3;
    float hunger_ = 20.0f;
    float regenT_ = 0.0f, hungerHurtT_ = 0.0f;
    float breakT_ = 0.0f;
    int breakX_ = -1, breakY_ = -1, breakZ_ = -1;
    float mobRespawnT_ = 8.0f;
    float mobCryT_ = 6.0f;
    int xp_ = 0;
    float stepClock_ = 0.0f;
    bool keepInventory_ = false;
    float menuT_ = 0.0f;
    std::string hudMsg_;
    float hudMsgT_ = 0.0f;
    bool thirdPerson_ = false;
    bool quit_ = false;

    // 触控
    int joyPtr_ = -1, lookPtr_ = -1;
    float joyOX_ = 0.0f, joyOY_ = 0.0f;
    float joyX_ = 0.0f, joyY_ = 0.0f;
    float lastLX_ = 0.0f, lastLY_ = 0.0f;
    float lookDX_ = 0.0f, lookDY_ = 0.0f;
    int jumpPtr_ = -1, crouchPtr_ = -1, attackPtr_ = -1, micPtr_ = -1;
    bool attackEdge_ = false, placeEdge_ = false, eatEdge_ = false;

    // 聊天 / 语音 / 联机
    bool chatOpen_ = false;
    std::vector<std::string> chatLog_;
    bool micOn_ = false, micFail_ = false, voiceHeard_ = false;
    std::string voiceWho_;
    float voiceFlash_ = 0.0f;
    double netT_ = 0.0;
    mytm::AudioEngine audio_;
    mytm::MicCapture mic_;
    LanSession lan_;

    // 内部实现
    void rebuildWorld();
    void drawParts(const std::vector<AnimPart>& parts, unsigned tex, const Mat4& base,
                   const Mat4& vp, const std::vector<AnimPose>& poses);
    void drawMob(const Mob& m, const Mat4& vp, bool menuPose);
    void drawScene3D();
    void drawMenu3D();
    void drawHud();
    void drawMenu();
    void drawPause();
    void drawSky(float sr, float sg, float sb);
    void loadStep();

    // 逻辑坐标绘制辅助（内部自动乘 scale_）
    void addBtn(float x, float y, float w, float h, int act, int arg = 0);
    void rectL(float x, float y, float w, float h, float r, float g, float b, float a = 1.0f);
    void textL(float x, float y, float s, const std::string& t, float r, float g, float b);
    void textCL(float cx, float y, float s, const std::string& t, float r, float g, float b);
    void buttonL(float x, float y, float w, float h, const std::string& label, int type,
                 bool active, float fontSize, int act, int arg = 0);
    float textWL(const std::string& t, float s) const;
    bool hitL(float lx, float ly, const Btn& b) const;

    // 行为
    void notice(const std::string& s, float t = 3.5f);
    void sendChat(const std::string& text);
    void updateBreaking(float dt, bool instant);
    void doPlace();
    void doEat();
    void startMic();
    void stopMic();
    void releasePointers();
    void onButton(int act, int arg);
};
