// MyTM 移动端共享游戏核心实现（Android / iOS 共用）
// 玩法规则与桌面端 main.cpp 保持一致：真实地形、多方块生物、生存/创造、快捷栏、饥饿、聊天与联机。
#include "platform/mobile_game.h"
#include <cstdio>
#include "render/gl_common.h"
#include "core/gameplay.h"
#include "core/block.h"
#include "core/brand.h"
#include "core/raycast.h"
#include "core/skin.h"
#include "core/structure.h"
#include "render/ui.h"
#include "render/texture.h"
#include "render/item_draw.h"
#include "mod/mod.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace Bk = mytm::Bk;
using mytm::Color;
using mytm::blockBreakTime;
using mytm::blockChineseName;
using mytm::blockDropOf;
using mytm::blockHudColor;
using mytm::raycastMob;
using mytm::drawItemIcon;

namespace {

const char* const kPhrases[6] = {"你好！", "集合", "小心！", "谢谢", "干得漂亮", "需要帮助"};

Mat4 pivotPose(const Vec3& p, const AnimPose& a) {
    Mat4 t1 = Mat4::translate(p);
    Mat4 t2 = Mat4::translate(Vec3(-p.x, -p.y, -p.z));
    Mat4 rot = Mat4::rotateX(a.rx) * Mat4::rotateY(a.ry) * Mat4::rotateZ(a.rz);
    return t1 * rot * t2;
}

// 按逻辑宽度截断文本并追加省略号
std::string clipTo(const std::string& s, float maxW, float scale) {
    float w = 0.0f;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        size_t n = c < 0x80 ? 1 : ((c & 0xE0) == 0xC0 ? 2 : ((c & 0xF0) == 0xE0 ? 3 : 4));
        float cw = n == 1 ? 6.0f * scale : 17.0f * std::max(1.0f, scale * 7.0f / 16.0f);
        if (w + cw > maxW) return s.substr(0, i) + "...";
        w += cw;
        i += n;
    }
    return s;
}

}  // namespace

MobileGame::MobileGame() : world_(20261227u, true) {}
MobileGame::~MobileGame() { shutdown(); }

// ---------- 生命周期 ----------

void MobileGame::init(Renderer* r) {
    if (!r || r_) return;
    r_ = r;
    audio_.init();
    account_.load();
    // 所有重型资源在启动加载画面中分步构建（进度条真实反映加载阶段）
    loadStep_ = 0;
    loadShown_ = 0.0f;
    loadT_ = 0.0f;
    loadBlink_ = 0.0f;
    loadTip_ = 0;
    loadStep();   // 第 0 步：方块图集与生物贴图（立即开始，首帧即可显示进度）
    ++loadStep_;
    state_ = State::Loading;
}

// 启动加载步骤：每一步完成一项真实初始化工作
void MobileGame::loadStep() {
    switch (loadStep_) {
        case 0: {
            std::vector<uint8_t> atlas = makeBlockAtlas();
            atlasTex_ = r_->createTexture(atlas.data(), 256, 256);
            auto mt = makeMobTexture({});
            mobTex_ = r_->createTexture(mt.data(), 128, 128);
            break;
        }
        case 1:
            loadSkins();
            break;
        case 2:
            for (const auto& p : buildPlayerParts()) {
                AnimPart ap;
                ap.mesh = r_->createMesh(p.mesh);
                ap.pivot = p.pivot;
                playerParts_.push_back(ap);
            }
            break;
        case 3:
            for (int sp = 0; sp < (int)Species::Count; ++sp) {
                std::vector<AnimPart> parts;
                for (const auto& p : buildMobParts((Species)sp)) {
                    AnimPart ap;
                    ap.mesh = r_->createMesh(p.mesh);
                    ap.pivot = p.pivot;
                    parts.push_back(ap);
                }
                mobMeshes_[sp] = parts;
            }
            break;
        case 4:
            generateStructures(world_, 20261227u);   // 自然生成建筑（木屋 / 营地 / 遗迹）
            rebuildWorld();
            mobs_ = spawnMobs(world_, 20261227u + 77u, {}, 16);
            player_ = Player();
            player_.mode = mytm::GameMode::Survival;
            player_.pos = world_.findSpawn();
            player_.yaw = 0.9f;
            player_.pitch = -0.12f;
            break;
        case 5: {
            // 主菜单展示：复制真实世界，在出生点上方搭一个草地展示平台（木柱撑到地面），
            // 玩家与 4 种生物站在平台上，镜头从前方俯视，背景是天空与远处地形。
            Vec3 sp = world_.findSpawn();
            menuWorld_ = world_;
            int py = (int)std::max(sp.y + 9.0f, 36.0f);
            if (py > 46) py = 46;
            int cx = (int)std::floor(sp.x), cz = (int)std::floor(sp.z) + 3;
            for (int x = cx - 8; x <= cx + 8; ++x)
                for (int z = cz - 5; z <= cz + 5; ++z)
                    for (int y = py + 1; y < menuWorld_.sy(); ++y)
                        menuWorld_.setBlock(x, y, z, AIR);
            for (int x = cx - 7; x <= cx + 7; ++x) {
                for (int z = cz - 4; z <= cz + 4; ++z) {
                    bool edge = (x == cx - 7 || x == cx + 7 || z == cz - 4 || z == cz + 4);
                    menuWorld_.setBlock(x, py, z, edge ? PLANKS : GRASS);
                    menuWorld_.setBlock(x, py - 1, z, edge ? WOOD : DIRT);
                }
            }
            const int px[4] = {cx - 7, cx + 7, cx - 7, cx + 7};
            const int pz[4] = {cz - 4, cz - 4, cz + 4, cz + 4};
            for (int i = 0; i < 4; ++i) {
                int ground = menuWorld_.columnSurface(px[i], pz[i]);
                for (int y = ground + 1; y < py - 1; ++y) menuWorld_.setBlock(px[i], y, pz[i], WOOD);
            }
            for (auto& m : menuMeshes_) r_->destroyMesh(m);
            menuMeshes_.clear();
            for (int mz = 0; mz < World::CZ; ++mz)
                for (int mx = 0; mx < World::CX; ++mx)
                    menuMeshes_.push_back(r_->createMesh(Mesher::buildChunk(menuWorld_, mx, mz, 1)));
            menuPlatform_ = Vec3((float)cx + 0.5f, (float)py + 1.0f, (float)cz + 0.5f);

            showMobs_.clear();
            const Species spp[4] = {Species::Sheep, Species::Pig, Species::Cow, Species::Chicken};
            const float ox[4] = {-0.2f, 1.0f, 2.2f, 3.4f};
            const float oz[4] = {-1.9f, -1.6f, -2.0f, -1.5f};
            for (int i = 0; i < 4; ++i)
                showMobs_.emplace_back(Vec3(menuPlatform_.x + ox[i], menuPlatform_.y, menuPlatform_.z + oz[i]),
                                       PI + 0.12f * (float)(i - 1), 17u + (unsigned)i * 13u, spp[i]);
            menuPlayerPos_ = Vec3(menuPlatform_.x - 2.6f, menuPlatform_.y, menuPlatform_.z - 1.15f);
            break;
        }
        case 6:
            lan_.host("MOUSTACHE_MOBILE");   // 默认开启主机房间，桌面端可扫描加入
            loadTip_ = (int)(std::rand() % 12);
            break;
        default: break;
    }
}

// 加载推进：每个步骤至少停留一小段时间，进度条平滑追赶目标百分比，完成后进入主菜单
void (*g_mobileLogHook)(const char* msg) = nullptr;

static void mobileLog(const char* fmt, int a) {
    if (!g_mobileLogHook) return;
    char buf[128];
    std::snprintf(buf, sizeof(buf), fmt, a);
    g_mobileLogHook(buf);
}

void MobileGame::loadingTick(float dt) {
    loadBlink_ += dt;
    if (loadStep_ < LOAD_STEPS) {
        loadT_ += dt;
        if (loadT_ >= 0.16f) {
            loadT_ = 0.0f;
            mobileLog("loadstep begin %d", loadStep_);
            loadStep();
            mobileLog("loadstep end %d", loadStep_);
            ++loadStep_;
        }
    }
    float target = (float)loadStep_ / (float)LOAD_STEPS;
    loadShown_ += (target - loadShown_) * std::min(1.0f, dt * 8.0f);
    if (loadShown_ > target) loadShown_ = target;
    if (loadStep_ >= LOAD_STEPS) {
        loadShown_ = std::min(1.0f, loadShown_ + dt * 1.8f);
        if (loadShown_ >= 0.999f) {
            loadShown_ = 1.0f;
            state_ = account_.loggedIn() ? State::Menu : State::Gate;
        }
    }
}

// ---------- 皮肤（内置 assets/skins + 用户 mytm_data/skins） ----------

std::string MobileGame::currentSkinName() const {
    if (skinFiles_.empty() || skinIndex_ < 0 || skinIndex_ >= (int)skinFiles_.size()) return "default.png";
    const std::string& p = skinFiles_[skinIndex_];
    size_t s = p.find_last_of("/\\");
    return s == std::string::npos ? p : p.substr(s + 1);
}

void MobileGame::loadSkins() {
    namespace fs = std::filesystem;
    std::vector<std::string> files;
    std::vector<std::string> scan = {"assets/skins", std::string(mytm::ModManager::dataDir()) + "/skins"};
    for (const auto& d : scan) {
        std::error_code ec;
        if (!fs::exists(d, ec)) continue;
        std::vector<std::string> tmp;
        for (auto& e : fs::directory_iterator(d, ec)) {
            if (!e.is_regular_file()) continue;
            std::string p = e.path().string();
            std::string ext = e.path().extension().string();
            for (char& ch : ext) ch = (char)std::tolower((unsigned char)ch);
            if (ext != ".png") continue;
            Skin test;
            if (!test.loadPNG(p)) continue;   // 只接受 64×64 PNG 皮肤
            tmp.push_back(p);
        }
        std::sort(tmp.begin(), tmp.end());
        for (const auto& p : tmp)
            if (std::find(files.begin(), files.end(), p) == files.end()) files.push_back(p);
    }
    // default.png 排第一
    for (size_t i = 0; i < files.size(); ++i) {
        size_t sl = files[i].find_last_of("/\\");
        std::string nm = sl == std::string::npos ? files[i] : files[i].substr(sl + 1);
        if (nm == "default.png" && i > 0) { std::swap(files[0], files[i]); break; }
    }
    skinFiles_ = files;
    skinIndex_ = 0;
    skin_ = Skin::makeDefault();
    if (!skinFiles_.empty()) {
        Skin s;
        if (s.loadPNG(skinFiles_[0])) skin_ = s;
    }
    if (skinTex_) glDeleteTextures(1, &skinTex_);
    skinTex_ = r_->createTexture(skin_.rgba.data(), 64, 64);
}

void MobileGame::applySkin(int idx) {
    if (skinFiles_.empty()) return;
    if (idx < 0 || idx >= (int)skinFiles_.size()) idx = 0;
    Skin s;
    if (!s.loadPNG(skinFiles_[idx])) {
        notice("皮肤读取失败（需要 64×64 PNG）");
        audio_.play(mytm::Sfx::Error);
        return;
    }
    skin_ = s;
    skinIndex_ = idx;
    if (skinTex_) glDeleteTextures(1, &skinTex_);
    skinTex_ = r_->createTexture(skin_.rgba.data(), 64, 64);
    audio_.play(mytm::Sfx::Click);
    notice("已切换皮肤：" + currentSkinName());
}

void MobileGame::shutdown() {
    stopMic();
    if (r_) {
        for (auto& m : chunkMeshes_) r_->destroyMesh(m);
        chunkMeshes_.clear();
        for (auto& m : menuMeshes_) r_->destroyMesh(m);
        menuMeshes_.clear();
        for (auto& p : playerParts_) r_->destroyMesh(p.mesh);
        playerParts_.clear();
        for (auto& kv : mobMeshes_)
            for (auto& p : kv.second) r_->destroyMesh(p.mesh);
        mobMeshes_.clear();
        if (atlasTex_) { glDeleteTextures(1, &atlasTex_); atlasTex_ = 0; }
        if (skinTex_) { glDeleteTextures(1, &skinTex_); skinTex_ = 0; }
        if (mobTex_) { glDeleteTextures(1, &mobTex_); mobTex_ = 0; }
        r_ = nullptr;
    }
    lan_.stop();
    invOpen_ = false;
    invOpenTable_ = false;
    heldId_ = -1;
    heldCount_ = 0;
    state_ = State::Menu;
}

void MobileGame::resize(int w, int h) {
    w_ = w;
    h_ = h;
    if (w <= 0 || h <= 0) { w_ = h_ = 0; return; }
    scale_ = (float)h / 720.0f;      // 逻辑高度固定 720，逻辑宽度随屏幕比例变化
    if (scale_ < 0.25f) scale_ = 0.25f;
    wL_ = (float)w / scale_;
    insL_ = safeLpx_ / scale_;
    insT_ = safeTpx_ / scale_;
    insR_ = safeRpx_ / scale_;
    insB_ = safeBpx_ / scale_;
    if (r_) r_->setViewport(w, h);
}

void MobileGame::setSafeArea(int l, int t, int r, int b) {
    safeLpx_ = l; safeTpx_ = t; safeRpx_ = r; safeBpx_ = b;
    float sc = scale_ > 0.01f ? scale_ : 1.0f;
    insL_ = l / sc; insT_ = t / sc; insR_ = r / sc; insB_ = b / sc;
}

// ---------- OLKM 账号 / 游客试玩 ----------

void MobileGame::flushGuestTime() {
    if (guestAccMs_ > 0.0) {
        account_.addGuestMs(guestAccMs_);
        guestAccMs_ = 0.0;
    }
}

void MobileGame::kickGuest() {
    flushGuestTime();
    guestMode_ = false;
    stopMic();
    releasePointers();
    chatOpen_ = false;
    invOpen_ = false;
    state_ = State::Gate;
    notice("游客试玩 5 分钟已结束，请登录 OLKM 账号后永久游玩", 6.0f);
}

void MobileGame::checkAccountState() {
    if (state_ == State::Gate && account_.loginState() == 3) {
        state_ = State::Menu;
        guestMode_ = false;
        notice(std::string("OLKM 登录成功：") + account_.nickname() + "，已解锁永久游玩", 5.0f);
        audio_.play(mytm::Sfx::Success);
    }
    if (state_ == State::Menu && account_.loggedIn()) guestMode_ = false;
}

void MobileGame::rebuildWorld() {
    if (!r_) return;
    for (auto& m : chunkMeshes_) r_->destroyMesh(m);
    chunkMeshes_.clear();
    for (int cz = 0; cz < World::CZ; ++cz)
        for (int cx = 0; cx < World::CX; ++cx)
            chunkMeshes_.push_back(r_->createMesh(Mesher::buildChunk(world_, cx, cz, 1)));
}

// ---------- 逻辑坐标绘制辅助 ----------

void MobileGame::addBtn(float x, float y, float w, float h, int act, int arg) {
    buttons_.push_back({x, y, w, h, act, arg});
}

void MobileGame::rectL(float x, float y, float w, float h, float r, float g, float b, float a) {
    r_->uiRect(x * scale_, y * scale_, w * scale_, h * scale_, r, g, b, a);
}

void MobileGame::textL(float x, float y, float s, const std::string& t, float r, float g, float b) {
    r_->uiText(x * scale_, y * scale_, s * scale_, t.c_str(), r, g, b);
}

float MobileGame::textWL(const std::string& t, float s) const {
    return Bk::textW(t, s * scale_) / scale_;
}

void MobileGame::textCL(float cx, float y, float s, const std::string& t,
                        float r, float g, float b) {
    float px = cx * scale_ - Bk::textW(t, s * scale_) * 0.5f;
    r_->uiText(px, y * scale_, s * scale_, t.c_str(), r, g, b);
}

void MobileGame::buttonL(float x, float y, float w, float h, const std::string& label,
                         int type, bool active, float fontSize, int act, int arg) {
    Bk::button(*r_, x * scale_, y * scale_, w * scale_, h * scale_, label, type, active,
               true, fontSize * scale_);
    addBtn(x, y, w, h, act, arg);
}

bool MobileGame::hitL(float lx, float ly, const Btn& b) const {
    return lx >= b.x && ly >= b.y && lx <= b.x + b.w && ly <= b.y + b.h;
}

// ---------- 3D 渲染 ----------

void MobileGame::drawSky(float sr, float sg, float sb) {
    r_->setLight(1.0f);
    r_->setSky(sr, sg, sb);
    r_->clear(sr, sg, sb);
    r_->uiBegin();
    for (int i = 0; i < 12; ++i) {
        float t = (float)i / 11.0f;
        r_->uiRect(0, (float)h_ * (float)i / 12.0f, (float)w_, (float)h_ / 12.0f + 1.0f,
                   sr * (0.72f + 0.42f * t), sg * (0.80f + 0.30f * t), sb * (0.88f + 0.18f * t));
    }
    r_->uiEnd();
}

void MobileGame::drawParts(const std::vector<AnimPart>& parts, unsigned tex, const Mat4& base,
                           const Mat4& vp, const std::vector<AnimPose>& poses) {
    for (size_t i = 0; i < parts.size(); ++i) {
        Mat4 m = base;
        if (i < poses.size()) {
            const AnimPose& a = poses[i];
            if (a.rx != 0.0f || a.ry != 0.0f || a.rz != 0.0f)
                m = base * pivotPose(parts[i].pivot, a);
        }
        r_->drawMesh(parts[i].mesh, tex, m, vp);
    }
}

void MobileGame::drawMob(const Mob& m, const Mat4& vp, bool menuPose) {
    auto it = mobMeshes_.find((int)m.species);
    if (it == mobMeshes_.end()) return;
    float yaw = m.yaw;
    float ph = m.phase;
    if (menuPose) {
        ph = menuT_ * 2.0f + (float)(m.seed % 17) * 0.35f;
        yaw = PI + std::sin(menuT_ * 0.6f + (float)(m.seed % 9)) * 0.28f;
    }
    Mat4 base = Mat4::translate(m.pos) * Mat4::rotateY(PI - yaw);
    std::vector<AnimPose> poses(7);
    float sw = std::sin(ph) * (menuPose ? 0.26f : 0.62f);
    poses[1].rx = std::sin(ph) * 0.07f;
    poses[6].rx = std::sin(ph * 1.2f) * 0.18f;
    if (m.species == Species::Chicken) {
        float flap = std::sin(ph * 2.4f) * 0.35f;
        poses[2].rx = flap;
        poses[3].rx = -flap;
        poses[4].rx = sw;
        poses[5].rx = -sw;
    } else {
        poses[2].rx = sw;
        poses[3].rx = -sw;
        poses[4].rx = -sw * 0.9f;
        poses[5].rx = sw * 0.9f;
        poses[1].rx += std::max(0.0f, -sw) * 0.25f;
    }
    drawParts(it->second, mobTex_, base, vp, poses);
}

void MobileGame::drawMenu3D() {
    drawSky(0.53f, 0.72f, 0.95f);
    Vec3 c = menuPlatform_;
    float a = 0.24f + std::sin(menuT_ * 0.12f) * 0.17f;
    Vec3 eye(c.x + std::sin(a) * 8.8f, c.y + 2.7f, c.z + std::cos(a) * 8.8f);
    Vec3 tgt(c.x + 0.1f, c.y + 1.06f, c.z - 1.0f);
    float aspect = (float)w_ / (float)h_;
    Mat4 vp = Mat4::perspective(46.0f * PI / 180.0f, aspect, 0.2f, 140.0f) *
              Mat4::lookAt(eye, tgt, Vec3(0, 1, 0));
    Mat4 id = Mat4::identity();
    for (auto& m : menuMeshes_) r_->drawMesh(m, atlasTex_, id, vp);
    Mat4 pb = Mat4::translate(menuPlayerPos_) * Mat4::rotateY(PI - (PI + 0.16f));
    drawParts(playerParts_, skinTex_, pb, vp, player_.pose());
    for (const Mob& m : showMobs_) drawMob(m, vp, true);
}

void MobileGame::drawScene3D() {
    drawSky(0.53f, 0.72f, 0.95f);
    cam_.eye = player_.eyePos();
    cam_.yaw = player_.yaw;
    cam_.pitch = player_.pitch;
    cam_.fovY = 70.0f * PI / 180.0f;
    float aspect = (float)w_ / (float)h_;
    Mat4 vp;
    if (thirdPerson_) {
        Vec3 e = cam_.eye - cam_.forward() * 4.2f;
        vp = cam_.projMatrix(aspect) * Mat4::lookAt(e, cam_.eye, Vec3(0, 1, 0));
    } else {
        vp = cam_.projMatrix(aspect) * cam_.viewMatrix();
    }
    Mat4 id = Mat4::identity();
    for (auto& m : chunkMeshes_) r_->drawMesh(m, atlasTex_, id, vp);

    for (const Mob& m : mobs_) drawMob(m, vp, false);

    nameTags_.clear();
    if (lan_.isActive()) {
        for (const auto& rp : lan_.remotePlayers()) {
            float sw = std::sin(menuT_ * 5.0f + rp.slot * 1.9f) * 0.7f;
            Mat4 base = Mat4::translate(Vec3(rp.x, rp.y, rp.z)) * Mat4::rotateY(PI - rp.yaw);
            std::vector<AnimPose> poses(12);
            poses[0].rx = sw;
            poses[1].rx = std::max(0.0f, -sw) * 0.6f;
            poses[2].rx = -sw;
            poses[3].rx = std::max(0.0f, sw) * 0.6f;
            poses[5].rx = -sw * 0.75f;
            poses[6].rx = -0.16f;
            poses[7].rx = sw * 0.75f;
            poses[8].rx = -0.16f;
            drawParts(playerParts_, skinTex_, base, vp, poses);
            Vec3 head(rp.x, rp.y + 2.2f, rp.z);
            Vec3 clip = vp.transformPoint(head);
            float cw = vp.m[3] * head.x + vp.m[7] * head.y + vp.m[11] * head.z + vp.m[15];
            if (cw > 0.2f) {
                float sx = (clip.x / cw * 0.5f + 0.5f) * w_;
                float sy = (0.5f - clip.y / cw * 0.5f) * h_;
                if (sx > 20 && sx < w_ - 140 && sy > 10 && sy < h_ - 40)
                    nameTags_.push_back({sx, sy, rp.name});
            }
        }
    }

    // 第三人称玩家（12 部件完整骨骼姿态）
    if (thirdPerson_) {
        Mat4 base = Mat4::translate(Vec3(player_.pos.x, player_.pos.y + player_.bob, player_.pos.z)) *
                    Mat4::rotateY(PI - player_.yaw);
        drawParts(playerParts_, skinTex_, base, vp, player_.pose());
    }
}

// ---------- 2D 界面 ----------

// 启动加载画面（基岩版风格）：深色背景 + 立体标题 + 旋转加载点 + 白框进度条 + 百分比 + 顶部提示
void MobileGame::drawLoading() {
    static const char* tips[12] = {
        "提示：用合适的工具劳作更快——斧头砍树远快于徒手，镐子挖石头更省力。",
        "提示：对着树干按住采/攻，砍倒一棵树可以一次收获整棵原木。",
        "提示：4 个木板可以合成一个工作台，放在身边后就能合成工具与武器。",
        "提示：点右上角「背包」打开背包与合成栏，点击配方即可制作物品。",
        "提示：木剑、木镐、木斧需要靠近工作台才能合成。",
        "提示：主菜单「皮肤」按钮可以切换皮肤；把 64×64 PNG 放进 mytm_data/skins/ 可添加新皮肤。",
        "提示：点右上角「视角」按钮，随时切换第一 / 第三人称视角。",
        "提示：打破方块、拾取资源，使用合成栏制作有用的物品——尽情合成吧！",
        "提示：饥饿度过低会扣血，击败生物可以获得苹果。",
        "提示：局域网联机时，点「聊天」发送消息，按住「麦克风」可以语音说话。",
        "提示：创造模式下打开背包可一键领取全套方块与工具。",
        "提示：本作品版权归 MOUSTACHE 工作室所有。",
    };
    static const char* stages[8] = {
        "正在生成方块贴图…", "正在加载玩家皮肤…", "正在搭建玩家模型…", "正在生成多方块生物…",
        "正在构建方块世界…", "正在搭建主界面场景…", "正在连接局域网房间…", "正在准备主界面…",
    };
    r_->setLight(1.0f);
    r_->setGrade(0.0f);
    r_->clear(0.105f, 0.098f, 0.110f);
    r_->uiBegin();
    for (int i = 0; i < 12; ++i) {
        float t = (float)i / 11.0f;
        rectL(0, 720.0f * i / 12.0f, wL_, 720.0f / 12.0f + 1.0f,
              0.125f - 0.03f * t, 0.118f - 0.03f * t, 0.132f - 0.03f * t);
    }
    // 顶部加载提示
    {
        std::string tip = clipTo(std::string("加载提示  ") + tips[loadTip_ % 12], wL_ - 60.0f, 1.3f);
        textCL(wL_ * 0.5f, 24.0f, 1.3f, tip, 0.78f, 0.78f, 0.80f);
    }
    // 立体标题
    Bk::textCShadow(*r_, wL_ * 0.5f * scale_, 186.0f * scale_, 8.4f * scale_, "MYTM", Bk::White);
    textCL(wL_ * 0.5f, 152.0f, 1.7f, "MOUSTACHE STUDIO", 0.80f, 0.80f, 0.83f);
    // 旋转加载点
    {
        float cx = wL_ * 0.5f, cy = 388.0f, rad = 13.0f;
        int head = (int)(loadBlink_ * 7.0f) % 8;
        for (int i = 0; i < 8; ++i) {
            float a = (float)i / 8.0f * 2.0f * PI;
            float x = cx + std::sin(a) * rad, y = cy - std::cos(a) * rad;
            int lag = (head - i + 8) % 8;
            float br = 0.94f - lag * 0.10f;
            rectL(std::round(x) - 3.0f, std::round(y) - 3.0f, 6.0f, 6.0f, br, br, br);
        }
    }
    {
        int dots = (int)(loadBlink_ * 2.2f) % 4;
        std::string ld = "正在加载";
        for (int i = 0; i < dots; ++i) ld += ".";
        textCL(wL_ * 0.5f, 424.0f, 1.6f, ld, 0.96f, 0.96f, 0.96f);
    }
    {
        float bw = std::min(620.0f, wL_ * 0.62f), bh = 16.0f;
        float bx = (wL_ - bw) * 0.5f, by = 468.0f;
        rectL(bx - 3.0f, by - 3.0f, bw + 6.0f, bh + 6.0f, 0.90f, 0.90f, 0.92f, 0.95f);
        rectL(bx, by, bw, bh, 0.115f, 0.11f, 0.12f, 1.0f);
        float fw = std::max(0.0f, std::min(1.0f, loadShown_)) * bw;
        if (fw > 0.5f) {
            rectL(bx, by, fw, bh, 0.95f, 0.95f, 0.95f, 1.0f);
            rectL(bx, by, fw, 3.0f, 1.0f, 1.0f, 1.0f, 1.0f);
            rectL(bx, by + bh - 3.0f, fw, 3.0f, 0.78f, 0.78f, 0.80f, 1.0f);
        }
        int pct = (int)std::lround(loadShown_ * 100.0f);
        if (pct > 100) pct = 100;
        textCL(wL_ * 0.5f, by + bh + 12.0f, 1.6f, std::to_string(pct) + "%", 0.96f, 0.96f, 0.96f);
        int st = std::min(loadStep_, 7);
        textCL(wL_ * 0.5f, by + bh + 42.0f, 1.3f, stages[st], 0.62f, 0.62f, 0.66f);
    }
    rectL(0, 680.0f - insB_, wL_, 40.0f + insB_, 0.08f, 0.075f, 0.09f, 1.0f);
    rectL(0, 680.0f - insB_, wL_, 2.0f, 0.30f, 0.72f, 0.20f, 0.65f);
    textL(14.0f + insL_, 691.0f - insB_, 1.2f, mytm::kCopyright, 0.92f, 0.92f, 0.92f);
    textL(wL_ - textWL(mytm::kLanHud, 1.1f) - 14.0f - insR_, 692.0f - insB_, 1.1f, mytm::kLanHud, 0.72f, 0.86f, 0.72f);
    r_->uiEnd();
}


void MobileGame::drawGate() {
    r_->setLight(1.0f);
    r_->setGrade(0.0f);
    r_->clear(0.07f, 0.10f, 0.07f);
    r_->uiBegin();
    for (int i = 0; i < 12; ++i) {
        float t = (float)i / 11.0f;
        rectL(0, 720.0f * i / 12.0f, wL_, 720.0f / 12.0f + 1.0f,
              0.05f + 0.04f * t, 0.10f + 0.10f * t, 0.06f + 0.04f * t);
    }
    Bk::textCShadow(*r_, wL_ * 0.5f * scale_, (30.0f + insT_) * scale_, 7.2f * scale_, "MYTM", Bk::White);
    textCL(wL_ * 0.5f, 104.0f + insT_, 2.0f, "MOUSTACHE STUDIO", 0.95f, 0.95f, 0.95f);

    // 中间登录卡片
    float cw = std::min(660.0f, wL_ - 48.0f - insL_ - insR_);
    float cx = (wL_ - cw) * 0.5f, cy = 150.0f + insT_;
    rectL(cx, cy, cw, 320.0f, 0.03f, 0.04f, 0.03f, 0.74f);
    rectL(cx, cy, cw, 2.0f, 0.30f, 0.72f, 0.20f, 0.90f);
    textCL(wL_ * 0.5f, cy + 12.0f, 1.9f, "OLKM 账号登录", 0.95f, 0.98f, 0.92f);
    textCL(wL_ * 0.5f, cy + 46.0f, 1.25f, "登录 OLKM 账号后永久游玩 · 游客模式仅可试玩 5 分钟",
           0.82f, 0.86f, 0.80f);

    float bw = std::min(440.0f, cw - 48.0f), bx = (wL_ - bw) * 0.5f;
    bool waiting = (account_.loginState() == 1 || account_.loginState() == 2);
    buttonL(bx, cy + 82.0f, bw, 58.0f, waiting ? "等待浏览器授权…" : "使用 OLKM 账号登录",
            1, waiting, 2.1f, A_GateLogin);

    double remain = account_.guestRemainMs() - guestAccMs_;
    bool exhausted = remain <= 0.0;
    std::string gLabel = exhausted ? "游客试玩已用完"
                                   : ("游客试玩（剩余 " + mytm::Account::fmtRemain(remain) + "）");
    buttonL(bx, cy + 150.0f, bw, 50.0f, gLabel, 0, false, 1.9f, A_GateGuest);

    std::string status;
    float sr = 0.80f, sg = 0.86f, sb = 0.80f;
    if (account_.loginState() == 1) {
        status = "已打开系统浏览器，请在浏览器中完成 OLKM 登录授权后返回游戏";
    } else if (account_.loginState() == 2) {
        status = "正在向 OLKM 验证登录…";
    } else if (account_.loginState() == 4) {
        status = "登录失败：" + account_.loginError();
        sr = 1.0f; sg = 0.56f; sb = 0.48f;
    } else if (account_.loginState() == 3) {
        status = "OLKM 登录成功";
    }
    if (!status.empty()) {
        textCL(wL_ * 0.5f, cy + 210.0f, 1.3f, clipTo(status, cw - 28.0f, 1.3f), sr, sg, sb);
    } else {
        textCL(wL_ * 0.5f, cy + 210.0f, 1.15f,
               "OLKM 付费应用 ¥6.50：在 OLKM 授权页输入兑换码即可解锁", 0.72f, 0.76f, 0.72f);
    }
    textCL(wL_ * 0.5f, cy + 242.0f, 1.1f, "登录一次后永久有效 · 游客已用时长会累计，重启不会清零",
           0.66f, 0.70f, 0.66f);
    if (hudMsgT_ > 0 && !hudMsg_.empty()) {
        textCL(wL_ * 0.5f, cy + 274.0f, 1.25f, clipTo(hudMsg_, cw - 28.0f, 1.25f),
               0.98f, 0.84f, 0.34f);
    }

    rectL(0, 680.0f - insB_, wL_, 40.0f + insB_, 0.04f, 0.04f, 0.04f, 0.78f);
    rectL(0, 680.0f - insB_, wL_, 2.0f, 0.30f, 0.72f, 0.20f, 0.75f);
    textL(14.0f + insL_, 691.0f - insB_, 1.2f, mytm::kCopyright, 0.96f, 0.96f, 0.96f);
    textCL(wL_ * 0.5f, 692.0f - insB_, 1.1f, "MOUSTACHE 工作室 · OLKM 统一身份", 0.78f, 0.78f, 0.78f);
    textL(wL_ - textWL(mytm::kLanHud, 1.1f) - 14.0f - insR_, 691.0f - insB_, 1.1f, mytm::kLanHud,
          Bk::GreenHover.r, Bk::GreenHover.g, Bk::GreenHover.b);
    r_->uiEnd();
}

void MobileGame::drawMenu() {
    drawMenu3D();
    r_->uiBegin();
    Bk::textCShadow(*r_, wL_ * 0.5f * scale_, (34.0f + insT_) * scale_, 7.2f * scale_, "MYTM", Bk::White);
    Bk::textCShadow(*r_, wL_ * 0.5f * scale_, (104.0f + insT_) * scale_, 2.1f * scale_,
                    "MOUSTACHE STUDIO", Color{0.95f, 0.95f, 0.95f});

    // 房间状态
    std::string room = std::string("局域网房间已开启 · 在线 ") +
                       std::to_string(lan_.connectedCount()) + " 人";
    if (lan_.isClient()) room = std::string("已加入房间 · 在线 ") +
                              std::to_string(lan_.connectedCount()) + " 人";
    textCL(wL_ * 0.5f, 150.0f + insT_, 1.35f, room, 0.96f, 0.98f, 0.94f);
    {
        std::string acct = account_.loggedIn()
            ? ("OLKM 已登录：" + account_.nickname() + "（永久游玩）")
            : ("游客试玩 · 剩余 " + mytm::Account::fmtRemain(std::max(0.0, account_.guestRemainMs() - guestAccMs_)));
        textCL(wL_ * 0.5f, 174.0f + insT_, 1.25f, clipTo(acct, wL_ - 24.0f - insL_ - insR_, 1.25f),
               account_.loggedIn() ? 0.62f : 0.98f, 0.95f, account_.loggedIn() ? 0.66f : 0.80f);
    }

    float bw = 420.0f, bx = (wL_ - bw) * 0.5f;
    buttonL(bx, 408.0f, bw, 58.0f, "开始游戏", 1, false, 2.3f, A_MenuStart);
    buttonL(bx, 472.0f, bw, 46.0f, "加入局域网", 0, false, 1.9f, A_MenuJoin);
    buttonL(bx, 524.0f, bw, 46.0f,
            "皮肤：" + currentSkinName() + "（点此切换）", 0, false, 1.55f, A_MenuSkin);
    buttonL(bx, 576.0f, bw, 46.0f, "退出游戏", 3, false, 1.9f, A_MenuQuit);

    rectL(wL_ * 0.5f - 250.0f, 632.0f, 500.0f, 26.0f, 0.03f, 0.03f, 0.03f, 0.42f);
    if (hudMsgT_ > 0 && !hudMsg_.empty()) {
        textCL(wL_ * 0.5f, 638.0f, 1.25f, clipTo(hudMsg_, wL_ - 40.0f, 1.25f),
               0.98f, 0.84f, 0.34f);
    } else {
        textCL(wL_ * 0.5f, 638.0f, 1.15f, "触屏操作 · 手机 / 平板 · 默认生存模式",
               0.90f, 0.92f, 0.94f);
    }

    rectL(0, 680.0f - insB_, wL_, 40.0f + insB_, 0.04f, 0.04f, 0.04f, 0.78f);
    rectL(0, 680.0f - insB_, wL_, 2.0f, 0.30f, 0.72f, 0.20f, 0.75f);
    textL(14.0f + insL_, 691.0f - insB_, 1.2f, mytm::kCopyright, 0.96f, 0.96f, 0.96f);
    textCL(wL_ * 0.5f, 692.0f - insB_, 1.1f, "MOUSTACHE 工作室 · 移动端", 0.78f, 0.78f, 0.78f);
    textL(wL_ - textWL(mytm::kLanHud, 1.1f) - 14.0f - insR_, 691.0f - insB_, 1.1f, mytm::kLanHud,
          Bk::GreenHover.r, Bk::GreenHover.g, Bk::GreenHover.b);
    r_->uiEnd();
}

void MobileGame::drawPause() {
    r_->uiBegin();
    rectL(0, 0, wL_, 720.0f, 0.02f, 0.02f, 0.02f, 0.64f);
    Bk::textCShadow(*r_, wL_ * 0.5f * scale_, 64.0f * scale_, 5.2f * scale_, "游戏已暂停", Bk::White);
    std::string sub = std::string(mytm::modeName(player_.mode)) + "模式 · " +
                      (lan_.isActive() ? "在线 " + std::to_string(lan_.connectedCount()) + " 人" : "离线");
    textCL(wL_ * 0.5f, 132.0f, 1.6f, sub, 0.74f, 0.74f, 0.74f);

    float bw = 440.0f, bx = (wL_ - bw) * 0.5f;
    buttonL(bx, 176.0f, bw, 52.0f, "继续游戏", 1, false, 2.1f, A_PauseResume);
    buttonL(bx, 238.0f, bw, 52.0f,
            std::string("切换视角: ") + (thirdPerson_ ? "第三人称" : "第一人称"),
            0, false, 1.7f, A_PauseView);
    buttonL(bx, 300.0f, bw, 52.0f,
            std::string("切换模式: ") + (player_.mode == mytm::GameMode::Survival ? "生存 → 创造" : "创造 → 生存"),
            0, false, 1.7f, A_PauseMode);
    buttonL(bx, 362.0f, bw, 52.0f, "吃苹果（+6 饱食）", 0, false, 1.7f, A_PauseEat);
    buttonL(bx, 424.0f, bw, 52.0f, "返回主菜单", 3, false, 1.8f, A_PauseMenu);

    textCL(wL_ * 0.5f, 500.0f, 1.25f, "返回主菜单后世界会保留，可再次点击「开始游戏」继续",
           0.80f, 0.80f, 0.80f);
    if (hudMsgT_ > 0 && !hudMsg_.empty()) {
        textCL(wL_ * 0.5f, 532.0f, 1.4f, clipTo(hudMsg_, wL_ - 60.0f, 1.4f),
               0.98f, 0.84f, 0.34f);
    }
    textCL(wL_ * 0.5f, 690.0f - insB_, 1.2f, mytm::kCopyright, 0.90f, 0.90f, 0.90f);
    r_->uiEnd();
}

void MobileGame::drawHud() {
    r_->uiBegin();

    // 准星
    r_->uiRect(w_ / 2.0f - 1.0f, h_ / 2.0f - 9.0f, 2.0f, 18.0f, 1, 1, 1);
    r_->uiRect(w_ / 2.0f - 9.0f, h_ / 2.0f - 1.0f, 18.0f, 2.0f, 1, 1, 1);

    // 采集进度条（准星下方，按当前手持工具的采集耗时计算）
    if (breakX_ >= 0 && breakT_ > 0.0f && player_.mode == mytm::GameMode::Survival) {
        float need = mytm::itemMiningTime(inv_.selectedId(), world_.getBlock(breakX_, breakY_, breakZ_));
        if (need < 0.05f) need = 0.05f;
        float pr = std::max(0.0f, std::min(1.0f, breakT_ / need));
        rectL(wL_ * 0.5f - 26.0f, 382.0f, 52.0f, 8.0f, 0.05f, 0.05f, 0.05f, 0.80f);
        rectL(wL_ * 0.5f - 24.0f, 384.0f, 48.0f * pr, 4.0f, 0.32f, 0.80f, 0.26f, 1.0f);
    }

    // 联机玩家名牌
    for (const auto& t : nameTags_) {
        float tw = Bk::textW(t.text, 1.5f * scale_);
        r_->uiRect(t.x - tw * 0.5f - 6.0f, t.y - 4.0f, tw + 12.0f, 18.0f * scale_, 0.04f, 0.06f, 0.11f, 0.68f);
        r_->uiText(t.x - tw * 0.5f, t.y, 1.5f * scale_, t.text.c_str(), 1.0f, 0.95f, 0.65f);
    }

    // 左上状态栏（避开刘海 / 灵动岛安全区）
    const float sx = insL_, sy = insT_;
    rectL(6.0f + sx, 6.0f + sy, 292.0f, 92.0f, 0.04f, 0.04f, 0.04f, 0.55f);
    rectL(8.0f + sx, 8.0f + sy, 288.0f, 1.5f, 0.30f, 0.72f, 0.20f, 0.75f);
    std::string st = std::string("模式: ") + mytm::modeName(player_.mode);
    if (player_.mode == mytm::GameMode::Creative) st += " · 可飞行";
    st += " · 在线 " + std::to_string(lan_.connectedCount()) + " 人";
    textL(12.0f + sx, 12.0f + sy, 1.3f, st, 1, 1, 1);
    if (player_.mode == mytm::GameMode::Survival) {
        for (int i = 0; i < 10; ++i) {
            bool on = i * 2 < player_.health;
            rectL(12.0f + sx + i * 12.0f, 32.0f + sy, 9.0f, 9.0f, on ? 0.88f : 0.24f, 0.20f, 0.22f, 0.95f);
        }
        textL(136.0f + sx, 30.0f + sy, 1.1f, std::to_string(std::max(0, player_.health)), 1, 1, 1);
        for (int i = 0; i < 10; ++i) {
            bool on = i * 2 < (int)(hunger_ + 0.5f);
            rectL(160.0f + sx + i * 10.0f, 32.0f + sy, 8.0f, 9.0f,
                  on ? 0.78f : 0.24f, on ? 0.44f : 0.20f, 0.18f, 0.95f);
        }
        textL(12.0f + sx, 48.0f + sy, 1.15f,
              "苹果 ×" + std::to_string(food_) + "    经验 " + std::to_string(xp_),
              0.96f, 0.86f, 0.68f);
        std::string hh = hunger_ <= 0.1f ? "饥饿！请吃苹果"
                       : hunger_ > 16.0f ? "饱食充足 · 正在缓慢恢复生命"
                       : "饱食 " + std::to_string((int)(hunger_ + 0.5f));
        textL(12.0f + sx, 66.0f + sy, 1.1f, hh, 0.80f, 0.82f, 0.78f);
    } else {
        textL(12.0f + sx, 32.0f + sy, 1.2f, "创造模式：方块无限 · 点击即破坏", 0.84f, 0.92f, 1.0f);
        textL(12.0f + sx, 52.0f + sy, 1.15f, "跳跃上升 / 蹲下下降 · 飞行无重力", 0.78f, 0.84f, 0.92f);
    }

    if (hudMsgT_ > 0 && !hudMsg_.empty()) {
        textL(12.0f + sx, 104.0f + sy, 1.45f, clipTo(hudMsg_, wL_ - 40.0f - sx - insR_, 1.45f), 0.98f, 0.84f, 0.34f);
    }

    // 游客试玩倒计时
    if (guestMode_ && !account_.loggedIn()) {
        double rem = std::max(0.0, account_.guestRemainMs() - guestAccMs_);
        std::string gt = "游客试玩剩余 " + mytm::Account::fmtRemain(rem);
        float gw = textWL(gt, 1.3f) + 24.0f;
        float gx = wL_ * 0.5f - gw * 0.5f, gy = 4.0f + sy;
        rectL(gx, gy, gw, 28.0f, 0.35f, 0.10f, 0.06f, 0.86f);
        rectL(gx, gy, gw, 1.5f, 0.98f, 0.70f, 0.30f, 0.85f);
        textCL(wL_ * 0.5f, gy + 5.0f, 1.3f, gt, 1.0f, 0.86f, 0.42f);
    }

    // 右上角功能按钮（避开刘海 / 圆角）
    float bR = wL_ - 94.0f - insR_, bL = wL_ - 184.0f - insR_;
    buttonL(bR, 8.0f + sy, 84.0f, 38.0f, "暂停", 0, false, 1.35f, A_Pause);
    buttonL(bL, 8.0f + sy, 84.0f, 38.0f, "视角", 0, thirdPerson_, 1.35f, A_View);
    buttonL(bR, 50.0f + sy, 84.0f, 38.0f, "聊天", 0, chatOpen_, 1.35f, A_Chat);
    buttonL(bL, 50.0f + sy, 84.0f, 38.0f, micOn_ ? "说话中" : "麦克风", micOn_ ? 3 : 0,
            micOn_, 1.35f, A_Mic);

    // 底部快捷栏（10 格，点选切换）
    const float cell = 40.0f, gap = 4.0f;
    const float total = HOTBAR * cell + (HOTBAR - 1) * gap;
    const float bx0 = (wL_ - total) * 0.5f;
    const float by = 652.0f - insB_;
    for (int i = 0; i < HOTBAR; ++i) {
        float cxi = bx0 + i * (cell + gap);
        bool sel = inv_.selected == i;
        const mytm::ItemSlot& sl = inv_.hotbar[i];
        rectL(cxi, by, cell, cell, 0.03f, 0.03f, 0.03f, 0.80f);
        rectL(cxi + 2.0f, by + 2.0f, cell - 4.0f, cell - 4.0f, 0.22f, 0.22f, 0.24f, 0.90f);
        if (!sl.empty()) {
            drawItemIcon(*r_, (cxi + 4.0f) * scale_, (by + 4.0f) * scale_, (cell - 8.0f) * scale_, sl.id, 1.0f, 1.0f);
            if (player_.mode == mytm::GameMode::Survival) {
                std::string ct = std::to_string(sl.count);
                textL(cxi + cell - 4.0f - textWL(ct, 1.05f), by + cell - 14.0f, 1.05f, ct, 1, 1, 1);
            }
        }
        textL(cxi + 3.0f, by + 2.0f, 0.95f, i == 9 ? "0" : std::to_string(i + 1), 0.88f, 0.88f, 0.88f);
        if (sel) {
            rectL(cxi - 2.0f, by - 2.0f, cell + 4.0f, 2.0f, 0.36f, 0.85f, 0.28f);
            rectL(cxi - 2.0f, by + cell, cell + 4.0f, 2.0f, 0.36f, 0.85f, 0.28f);
            rectL(cxi - 2.0f, by - 2.0f, 2.0f, cell + 4.0f, 0.36f, 0.85f, 0.28f);
            rectL(cxi + cell, by - 2.0f, 2.0f, cell + 4.0f, 0.36f, 0.85f, 0.28f);
        }
        addBtn(cxi, by, cell, cell, A_Hotbar, i);
    }
    textCL(wL_ * 0.5f, 632.0f - insB_, 1.1f,
           "左摇杆移动 · 右滑转视角 · 长按采/攻 · 背包内合成与整理 · 靠近工作台解锁工具", 0.90f, 0.90f, 0.90f);

    // 右下动作按钮（避开底部指示条与圆角）
    buttonL(wL_ - 112.0f - insR_, 580.0f - insB_, 102.0f, 102.0f, "采 / 攻", 1,
            attackPtr_ >= 0, 1.7f, A_Attack);
    buttonL(wL_ - 112.0f - insR_, 508.0f - insB_, 102.0f, 62.0f, "跳跃", 0,
            jumpPtr_ >= 0, 1.5f, A_Jump);
    buttonL(wL_ - 114.0f - insR_, 432.0f - insB_, 106.0f, 62.0f, "背包", 0, invOpen_, 1.5f, A_Inv);
    buttonL(wL_ - 206.0f - insR_, 612.0f - insB_, 92.0f, 64.0f, "放置", 0, false, 1.5f, A_Place);
    buttonL(wL_ - 206.0f - insR_, 544.0f - insB_, 92.0f, 60.0f, "蹲下", 0, crouchPtr_ >= 0, 1.4f, A_Crouch);
    buttonL(wL_ - 206.0f - insR_, 476.0f - insB_, 92.0f, 60.0f, "吃苹果", 0, false, 1.35f, A_Eat);

    // 摇杆
    if (joyPtr_ >= 0) {
        rectL(joyOX_ - 56.0f, joyOY_ - 56.0f, 112.0f, 112.0f, 1, 1, 1, 0.14f);
        rectL(joyOX_ - 58.0f, joyOY_ - 58.0f, 116.0f, 2.0f, 1, 1, 1, 0.45f);
        rectL(joyOX_ - 58.0f, joyOY_ + 56.0f, 116.0f, 2.0f, 1, 1, 1, 0.45f);
        rectL(joyOX_ - 58.0f, joyOY_ - 58.0f, 2.0f, 116.0f, 1, 1, 1, 0.45f);
        rectL(joyOX_ + 56.0f, joyOY_ - 58.0f, 2.0f, 116.0f, 1, 1, 1, 0.45f);
        rectL(joyOX_ + joyX_ * 40.0f - 22.0f, joyOY_ + joyY_ * 40.0f - 22.0f, 44.0f, 44.0f,
              1, 1, 1, 0.50f);
    }

    // 语音状态
    if (micOn_) {
        Bk::box(*r_, wL_ * 0.5f * scale_ - 110.0f * scale_, 8.0f * scale_,
                220.0f * scale_, 32.0f * scale_, Bk::Red, Bk::Border, 0.90f);
        textCL(wL_ * 0.5f, 16.0f, 1.4f, "麦克风已开启 · 正在广播", 1, 1, 1);
    } else if (voiceFlash_ > 0.0f || voiceHeard_) {
        Bk::box(*r_, wL_ * 0.5f * scale_ - 110.0f * scale_, 8.0f * scale_,
                220.0f * scale_, 32.0f * scale_, Bk::GreenDark, Bk::Border, 0.90f);
        textCL(wL_ * 0.5f, 16.0f, 1.4f, clipTo(voiceWho_ + " 正在讲话", 200.0f, 1.4f), 1, 1, 1);
    }

    // 聊天记录（未打开聊天栏时显示最近 2 条）
    int n = (int)chatLog_.size();
    if (!chatOpen_ && n > 0) {
        int show = std::min(n, 2);
        float baseY = 588.0f - insB_ - (float)show * 20.0f;
        rectL(6.0f, baseY - 4.0f, 470.0f, (float)show * 20.0f + 8.0f, 0.02f, 0.02f, 0.02f, 0.55f);
        for (int i = 0; i < show; ++i) {
            const std::string& s = chatLog_[n - show + i];
            bool mine = s.rfind("[我]", 0) == 0;
            textL(10.0f, baseY + i * 20.0f, 1.2f, clipTo(s, 458.0f, 1.2f),
                  mine ? 0.62f : 0.92f, mine ? 0.95f : 0.95f, mine ? 0.52f : 0.98f);
        }
    }

    // 聊天面板（短语 + 自定义输入）
    if (chatOpen_) {
        float pw = 610.0f, px = (wL_ - pw) * 0.5f, py = 128.0f + insT_, ph = 318.0f;
        rectL(px, py, pw, ph, 0.05f, 0.05f, 0.05f, 0.90f);
        rectL(px, py, pw, 2.0f, 0.30f, 0.72f, 0.20f);
        rectL(px, py + ph - 2.0f, pw, 2.0f, 0.30f, 0.72f, 0.20f);
        textL(px + 14.0f, py + 10.0f, 1.4f, "聊天栏 · 点选短语发送，或自定义输入", 0.95f, 0.95f, 0.95f);

        int show = std::min((int)chatLog_.size(), 4);
        for (int i = 0; i < show; ++i) {
            const std::string& s = chatLog_[chatLog_.size() - show + i];
            bool mine = s.rfind("[我]", 0) == 0;
            textL(px + 14.0f, py + 38.0f + i * 21.0f, 1.25f, clipTo(s, pw - 28.0f, 1.25f),
                  mine ? 0.62f : 0.92f, mine ? 0.95f : 0.95f, mine ? 0.52f : 0.98f);
        }
        float bw = (pw - 28.0f - 16.0f) / 3.0f;
        for (int i = 0; i < 6; ++i) {
            float bxp = px + 14.0f + (float)(i % 3) * (bw + 8.0f);
            float byp = py + 132.0f + (float)(i / 3) * 44.0f;
            buttonL(bxp, byp, bw, 36.0f, kPhrases[i], 0, false, 1.3f, A_ChatPhrase, i);
        }
        buttonL(px + 14.0f, py + 228.0f, (pw - 28.0f) * 0.62f, 42.0f, "自定义输入…",
                1, false, 1.4f, A_ChatInput);
        buttonL(px + 14.0f + (pw - 28.0f) * 0.62f + 8.0f, py + 228.0f,
                (pw - 28.0f) * 0.38f - 8.0f, 42.0f, "关闭", 2, false, 1.4f, A_ChatClose);
        textL(px + 14.0f, py + 282.0f, 1.1f,
              "我的消息带 [我] 标识 · 房间内玩家都会收到 · 点面板外关闭", 0.72f, 0.72f, 0.72f);
    }

    // 底部版权
    textCL(wL_ * 0.5f, 702.0f - insB_, 1.0f, mytm::kCopyright, 0.86f, 0.86f, 0.86f);
    textL(wL_ - textWL(mytm::kLanHud, 1.0f) - 8.0f - insR_, 702.0f - insB_, 1.0f, mytm::kLanHud,
          Bk::GreenHover.r, Bk::GreenHover.g, Bk::GreenHover.b);

    r_->uiEnd();
}

void MobileGame::render() {
    if (!r_ || w_ <= 0 || h_ <= 0) return;
    r_->setViewport(w_, h_);
    buttons_.clear();
    nameTags_.clear();
    if (state_ == State::Loading) {
        drawLoading();
    } else if (state_ == State::Gate) {
        drawGate();
    } else if (state_ == State::Menu) {
        drawMenu();
    } else if (state_ == State::Paused) {
        drawScene3D();
        drawPause();
    } else {
        drawScene3D();
        drawHud();
        if (invOpen_) drawInventory();
    }
    layoutState_ = (int)state_;
    layoutChat_ = chatOpen_;
    layoutInv_ = invOpen_;
}

// ---------- 输入 ----------

void MobileGame::releasePointers() {
    joyPtr_ = lookPtr_ = jumpPtr_ = crouchPtr_ = attackPtr_ = micPtr_ = -1;
    joyX_ = joyY_ = 0.0f;
    lookDX_ = lookDY_ = 0.0f;
    breakT_ = 0.0f;
    breakX_ = -1;
    attackEdge_ = placeEdge_ = eatEdge_ = false;
}

void MobileGame::touch(int id, int action, float x, float y) {
    if (w_ <= 0 || h_ <= 0 || state_ == State::Loading) return;
    float lx = x / scale_, ly = y / scale_;

    if (action == 2) {   // 抬起
        if (id == joyPtr_) { joyPtr_ = -1; joyX_ = joyY_ = 0.0f; }
        if (id == lookPtr_) lookPtr_ = -1;
        if (id == jumpPtr_) jumpPtr_ = -1;
        if (id == crouchPtr_) crouchPtr_ = -1;
        if (id == attackPtr_) { attackPtr_ = -1; breakT_ = 0.0f; breakX_ = -1; }
        if (id == micPtr_) { micPtr_ = -1; stopMic(); }
        return;
    }
    if (action == 1) {   // 移动
        if (id == joyPtr_) {
            joyX_ = std::max(-1.0f, std::min(1.0f, (lx - joyOX_) / 54.0f));
            joyY_ = std::max(-1.0f, std::min(1.0f, (ly - joyOY_) / 54.0f));
        } else if (id == lookPtr_) {
            lookDX_ += lx - lastLX_;
            lookDY_ += ly - lastLY_;
            lastLX_ = lx;
            lastLY_ = ly;
        }
        return;
    }

    // 按下：若界面状态刚变化（按钮列表还是旧界面的）先重建布局
    if (layoutState_ != (int)state_ || layoutChat_ != chatOpen_ || layoutInv_ != invOpen_) render();

    // 背包 / 合成界面打开时：只响应界面内的按钮，点面板外关闭
    if (state_ == State::Play && invOpen_) {
        for (int i = (int)buttons_.size() - 1; i >= 0; --i) {
            if (hitL(lx, ly, buttons_[i])) {
                onButton(buttons_[i].act, buttons_[i].arg);
                return;
            }
        }
        closeInventory();
        return;
    }

    if (state_ == State::Menu || state_ == State::Paused || state_ == State::Gate) {
        for (int i = (int)buttons_.size() - 1; i >= 0; --i) {
            if (hitL(lx, ly, buttons_[i])) {
                audio_.play(mytm::Sfx::Click);
                onButton(buttons_[i].act, buttons_[i].arg);
                return;
            }
        }
        return;
    }

    if (chatOpen_) {
        for (int i = (int)buttons_.size() - 1; i >= 0; --i) {
            const Btn& b = buttons_[i];
            if (b.act >= A_ChatPhrase && hitL(lx, ly, b)) {
                audio_.play(mytm::Sfx::Click);
                onButton(b.act, b.arg);
                return;
            }
        }
        chatOpen_ = false;   // 点面板外关闭聊天
        return;
    }

    for (int i = (int)buttons_.size() - 1; i >= 0; --i) {
        const Btn& b = buttons_[i];
        if (!hitL(lx, ly, b)) continue;
        switch (b.act) {
            case A_Jump: if (jumpPtr_ < 0) { jumpPtr_ = id; audio_.play(mytm::Sfx::Click); } break;
            case A_Crouch: if (crouchPtr_ < 0) crouchPtr_ = id; break;
            case A_Attack:
                if (attackPtr_ < 0) {
                    attackPtr_ = id;
                    attackEdge_ = true;
                    breakT_ = 0.0f;
                }
                break;
            case A_Place: placeEdge_ = true; audio_.play(mytm::Sfx::Click); break;
            case A_Eat: eatEdge_ = true; break;
            case A_View:
            case A_Pause:
            case A_Chat:
                onButton(b.act, b.arg);
                break;
            case A_Mic:
                if (micPtr_ < 0) { micPtr_ = id; startMic(); }
                break;
            case A_Hotbar:
                inv_.selected = b.arg;
                audio_.play(mytm::Sfx::Click);
                break;
            case A_Inv:
                openInventory(mytm::craftingTableNear(world_, player_.pos));
                releasePointers();
                break;
            default: break;
        }
        return;
    }

    // 空白区域：左侧为虚拟摇杆，右侧为视角拖动
    if (lx < wL_ * 0.36f && ly > 300.0f && ly < 648.0f) {
        if (joyPtr_ < 0) {
            joyPtr_ = id;
            joyOX_ = lx;
            joyOY_ = ly;
            joyX_ = joyY_ = 0.0f;
        }
    } else if (lookPtr_ < 0) {
        lookPtr_ = id;
        lastLX_ = lx;
        lastLY_ = ly;
    }
}

void MobileGame::onButton(int act, int arg) {
    using mytm::GameMode;
    switch (act) {
        case A_View: thirdPerson_ = !thirdPerson_; audio_.play(mytm::Sfx::Click); break;
        case A_Chat: chatOpen_ = !chatOpen_; audio_.play(mytm::Sfx::Click); break;
        case A_Pause:
            audio_.play(mytm::Sfx::Click);
            state_ = State::Paused;
            chatOpen_ = false;
            releasePointers();
            stopMic();
            break;
        case A_GateLogin:
            audio_.play(mytm::Sfx::Click);
            guestMode_ = false;
            account_.startLogin(loopbackLogin_);
            break;
        case A_GateGuest:
            audio_.play(mytm::Sfx::Click);
            if (account_.guestExhausted()) {
                notice("游客试玩时间已用完，请登录 OLKM 账号后永久游玩", 4.0f);
                audio_.play(mytm::Sfx::Error);
            } else {
                guestMode_ = true;
                state_ = State::Menu;
                notice(std::string("游客试玩：仅剩 ") +
                       mytm::Account::fmtRemain(account_.guestRemainMs()) +
                       "，登录 OLKM 后永久游玩", 5.0f);
            }
            break;
        case A_MenuStart: startGame(); break;
        case A_MenuJoin:
            if (onRequestJoinInput) onRequestJoinInput();
            else notice("当前设备不支持输入地址");
            break;
        case A_MenuQuit:
            quit_ = true;
            if (onQuit) onQuit();
            break;
        case A_PauseResume: state_ = State::Play; releasePointers(); break;
        case A_PauseView: thirdPerson_ = !thirdPerson_; break;
        case A_PauseMode:
            player_.mode = (player_.mode == GameMode::Survival) ? GameMode::Creative : GameMode::Survival;
            if (player_.mode == GameMode::Survival) player_.flying = false;
            notice(std::string("已切换至") + mytm::modeName(player_.mode) + "模式");
            break;
        case A_PauseEat:
            state_ = State::Play;
            releasePointers();
            eatEdge_ = true;
            break;
        case A_PauseMenu: backToMenu(); break;
        case A_ChatPhrase:
            sendChat(kPhrases[std::max(0, std::min(5, arg))]);
            chatOpen_ = false;
            break;
        case A_ChatInput:
            if (onRequestChatInput) onRequestChatInput();
            else notice("当前设备不支持自定义输入");
            break;
        case A_ChatClose: chatOpen_ = false; break;
        case A_MenuSkin:
            if (skinFiles_.size() > 1) {
                applySkin((skinIndex_ + 1) % (int)skinFiles_.size());
            } else {
                notice("把 64×64 PNG 放进 mytm_data/skins/ 后重新打开即可切换", 4.0f);
            }
            break;
        case A_InvClose: closeInventory(); break;
        case A_InvSlot: invClickSlot(arg); break;
        case A_InvCraft: doCraft(arg); break;
        case A_InvDrop:
            if (heldId_ >= 0 && heldCount_ > 0) {
                notice("已放回：" + mytm::itemName(heldId_) + " ×" + std::to_string(heldCount_));
                returnHeld();
            }
            audio_.play(mytm::Sfx::Back);
            break;
        case A_InvGive:
            if (player_.mode == mytm::GameMode::Creative) {
                for (int id = 1; id < BLOCK_COUNT; ++id) inv_.add(id, 64);
                for (int id = BLOCK_COUNT; id < mytm::ITEM_COUNT; ++id) inv_.add(id, 1);
                notice("已领取全套方块与工具");
                audio_.play(mytm::Sfx::Pickup);
            } else {
                notice("仅创造模式可一键领取物品");
            }
            break;
        default: break;
    }
}

void MobileGame::submitChat(const std::string& text) {
    sendChat(text);
    chatOpen_ = false;
}

void MobileGame::sendChat(const std::string& text) {
    if (text.empty()) return;
    if (lan_.isActive()) lan_.sendChat(text);
    else chatLog_.push_back("[系统] 未加入局域网房间，消息仅在本地显示");
    chatLog_.push_back("[我] " + text);
    if (chatLog_.size() > 24) chatLog_.erase(chatLog_.begin(), chatLog_.begin() + (chatLog_.size() - 24));
    audio_.play(mytm::Sfx::Chat);
}

bool MobileGame::requestJoin(const std::string& addr) {
    std::string a = addr;
    while (!a.empty() && (a.back() == ' ' || a.back() == '\n' || a.back() == '\r')) a.pop_back();
    if (a.empty()) return false;
    uint16_t port = LanSession::kTcpPort;
    size_t sep = a.find(':');
    if (sep != std::string::npos) {
        port = (uint16_t)std::atoi(a.substr(sep + 1).c_str());
        a = a.substr(0, sep);
        if (port == 0) port = LanSession::kTcpPort;
    }
    if (a.empty()) return false;
    if (lan_.join(a, port, "MOUSTACHE_MOBILE")) {
        notice("已加入局域网房间 " + a, 4.0f);
        audio_.play(mytm::Sfx::Success);
        return true;
    }
    if (!lan_.isActive()) lan_.host("MOUSTACHE_MOBILE");
    notice("加入失败，请检查地址与网络", 4.0f);
    audio_.play(mytm::Sfx::Error);
    return false;
}

void MobileGame::startGame() {
    if (state_ == State::Play) return;
    if (state_ == State::Menu) {
        // 从主菜单进入：重置玩家与背包，默认生存模式
        player_ = Player();
        player_.mode = mytm::GameMode::Survival;
        player_.pos = world_.findSpawn();
        player_.yaw = 0.9f;
        player_.pitch = -0.12f;
        food_ = 3;
        hunger_ = 20.0f;
        xp_ = 0;
        hungerHurtT_ = 0.0f;
        regenT_ = 0.0f;
        inv_.clear();
        inv_.add(WOOD, 4);   // 新生存：4 个原木，可合成木板 → 工作台 → 工具
        heldId_ = -1; heldCount_ = 0;
        invOpen_ = false; invOpenTable_ = false;
        mobs_ = spawnMobs(world_, 20261227u + 77u, {}, 16);
        mobRespawnT_ = 8.0f;
        notice("触屏操作：左摇杆移动 · 右侧滑动转视角", 4.0f);
        audio_.play(mytm::Sfx::Success);
    }
    state_ = State::Play;
    releasePointers();
    chatOpen_ = false;
}

void MobileGame::backToMenu() {
    stopMic();
    releasePointers();
    chatOpen_ = false;
    if (state_ == State::Play || state_ == State::Paused) flushGuestTime();
    if (state_ != State::Menu) state_ = State::Menu;
}

void MobileGame::togglePause() {
    if (state_ == State::Play) {
        state_ = State::Paused;
        releasePointers();
        chatOpen_ = false;
        stopMic();
    } else if (state_ == State::Paused) {
        state_ = State::Play;
        releasePointers();
    }
}

// ---------- 玩法 ----------

void MobileGame::notice(const std::string& s, float t) {
    hudMsg_ = s;
    hudMsgT_ = t;
}

void MobileGame::doPlace() {
    RayHit h = raycastBlock(world_, cam_.eye, cam_.forward(), 6.0f);
    if (!h.hit) return;
    int selId = inv_.selectedId();
    if (!mytm::isBlockItem(selId)) {
        notice("当前手持的不是方块：打开背包选择要放置的方块");
        audio_.play(mytm::Sfx::Empty);
        return;
    }
    uint8_t sel = (uint8_t)selId;
    bool can = (player_.mode == mytm::GameMode::Creative) || inv_.selectedSlot().count > 0;
    int px = h.x + h.nx, py = h.y + h.ny, pz = h.z + h.nz;
    if (!can) {
        notice(std::string("没有") + blockChineseName(sel) + "，先长按采集或切创造模式");
        audio_.play(mytm::Sfx::Empty);
        return;
    }
    if (world_.getBlock(px, py, pz) != AIR) return;
    world_.setBlock(px, py, pz, sel);
    rebuildWorld();
    lan_.sendBlock(px, py, pz, sel);
    if (player_.mode == mytm::GameMode::Survival) {
        mytm::ItemSlot& hs = inv_.selectedSlot();
        if (hs.count > 0) hs.count--;
        if (hs.count <= 0) hs.clear();
    }
    audio_.play(mytm::Sfx::Place);
    if (sel == CRAFTING_TABLE) notice("工作台已放置：打开背包即可合成工具");
}

void MobileGame::doEat() {
    if (player_.mode != mytm::GameMode::Survival) { notice("创造模式无需进食"); return; }
    if (food_ <= 0) {
        notice("没有食物了，击倒生物可获得食物");
        audio_.play(mytm::Sfx::Empty);
    } else if (hunger_ >= 19.5f) {
        notice("现在还不饿");
    } else {
        food_--;
        hunger_ = std::min(20.0f, hunger_ + 6.0f);
        audio_.play(mytm::Sfx::Eat);
        notice("吃下苹果，饱食度回升");
    }
}

void MobileGame::updateBreaking(float dt, bool instant) {
    RayHit h = raycastBlock(world_, cam_.eye, cam_.forward(), 6.0f);
    if (!h.hit) {
        breakT_ = 0.0f;
        breakX_ = -1;
        return;
    }
    if (breakX_ != h.x || breakY_ != h.y || breakZ_ != h.z) {
        breakX_ = h.x;
        breakY_ = h.y;
        breakZ_ = h.z;
        breakT_ = 0.0f;
    }
    bool done = instant;
    if (!instant) {
        breakT_ += dt;
        uint8_t blk = world_.getBlock(h.x, h.y, h.z);
        float need = mytm::itemMiningTime(inv_.selectedId(), blk);
        if (need < 0.05f) need = 0.05f;
        done = breakT_ >= need;
    }
    if (!done) return;
    if (!instant && h.y <= 1) {   // 基岩层不可破坏
        breakT_ = 0.0f;
        breakX_ = -1;
        return;
    }
    uint8_t old = world_.getBlock(h.x, h.y, h.z);
    if (old == WOOD) {
        // 砍树：整棵连通原木一起砍倒
        std::vector<std::array<int, 3>> logs;
        mytm::collectTreeLogs(world_, h.x, h.y, h.z, logs, 48);
        int n = 0;
        for (const auto& c : logs) {
            world_.setBlock(c[0], c[1], c[2], AIR);
            lan_.sendBlock(c[0], c[1], c[2], AIR);
            ++n;
        }
        if (n > 0) {
            rebuildWorld();
            audio_.play(mytm::Sfx::Dig);
            if (player_.mode == mytm::GameMode::Survival) {
                int gotN = inv_.add(WOOD, n);
                xp_ += n;
                notice("砍倒一棵树 · 获得 原木 ×" + std::to_string(gotN));
                audio_.play(mytm::Sfx::Pickup);
            } else {
                notice("砍倒一棵树（" + std::to_string(n) + " 块原木）");
            }
        }
    } else {
        world_.setBlock(h.x, h.y, h.z, AIR);
        rebuildWorld();
        lan_.sendBlock(h.x, h.y, h.z, AIR);
        audio_.play(mytm::Sfx::Dig);
        if (player_.mode == mytm::GameMode::Survival) {
            uint8_t got = blockDropOf(old);
            if (got > 0 && got < BLOCK_COUNT) {
                inv_.add(got, 1);
                xp_ += 1;
                notice(std::string("获得 ") + blockChineseName(got) + " ×1");
                audio_.play(mytm::Sfx::Pickup);
            }
        }
    }
    breakT_ = 0.0f;
    breakX_ = -1;
}

// ---------- 背包、合成与工作台 ----------

void MobileGame::openInventory(bool withTable) {
    invOpen_ = true;
    invOpenTable_ = withTable;
    heldId_ = -1;
    heldCount_ = 0;
    audio_.play(mytm::Sfx::Click);
    if (withTable) notice("已靠近工作台：可合成木/石剑、镐、斧");
}

void MobileGame::returnHeld() {
    if (heldId_ >= 0 && heldCount_ > 0) inv_.add(heldId_, heldCount_);
    heldId_ = -1;
    heldCount_ = 0;
}

void MobileGame::closeInventory() {
    returnHeld();
    invOpen_ = false;
    invOpenTable_ = false;
    if (layoutInv_) buttons_.clear();
    audio_.play(mytm::Sfx::Back);
}

void MobileGame::invClickSlot(int idx) {
    if (idx < 0 || idx >= mytm::Inventory::SLOTS) return;
    mytm::ItemSlot& sl = inv_.slot(idx);
    if (heldId_ < 0 || heldCount_ <= 0) {
        if (!sl.empty()) {
            heldId_ = sl.id; heldCount_ = sl.count;
            sl.clear();
            audio_.play(mytm::Sfx::Click);
        }
        return;
    }
    if (sl.empty()) {
        sl.id = heldId_; sl.count = heldCount_;
        heldId_ = -1; heldCount_ = 0;
        audio_.play(mytm::Sfx::Click);
        return;
    }
    if (sl.id == heldId_) {
        int maxS = mytm::itemMaxStack(heldId_);
        int k = std::min(heldCount_, maxS - sl.count);
        if (k > 0) {
            sl.count += k; heldCount_ -= k;
            if (heldCount_ <= 0) { heldId_ = -1; heldCount_ = 0; }
            audio_.play(mytm::Sfx::Click);
        }
        return;
    }
    std::swap(sl.id, heldId_);
    std::swap(sl.count, heldCount_);
    audio_.play(mytm::Sfx::Click);
}

void MobileGame::doCraft(int idx) {
    const auto& rs = mytm::recipes();
    if (idx < 0 || idx >= (int)rs.size()) return;
    const mytm::Recipe& rc = rs[idx];
    if (rc.needTable && !mytm::craftingTableNear(world_, player_.pos)) {
        notice("需要靠近工作台：先合成工作台并放在身边（4 格内）");
        audio_.play(mytm::Sfx::Error);
        return;
    }
    if (!mytm::recipeCraftable(rc, inv_)) {
        notice("材料不足：" + mytm::recipeNeedsText(rc));
        audio_.play(mytm::Sfx::Error);
        return;
    }
    for (int i = 0; i < rc.nIn; ++i) inv_.take(rc.in[i], rc.inCount[i]);
    int added = inv_.add(rc.out, rc.outCount);
    notice(std::string("合成 ") + mytm::itemName(rc.out) + " ×" + std::to_string(added));
    audio_.play(mytm::Sfx::Success);
}

void MobileGame::drawInventory() {
    r_->uiBegin();
    rectL(0, 0, wL_, 720.0f, 0.0f, 0.0f, 0.0f, 0.55f);
    float pw = std::min(wL_ - 40.0f, 1000.0f), ph = 560.0f;
    float px = (wL_ - pw) * 0.5f, py = 84.0f;
    Bk::box(*r_, px * scale_, py * scale_, pw * scale_, ph * scale_, Bk::PanelDark, Bk::Border, 0.98f);
    rectL(px + 2.0f, py + 2.0f, pw - 4.0f, 40.0f, Bk::Header.r, Bk::Header.g, Bk::Header.b, 1.0f);
    textL(px + 16.0f, py + 11.0f, 1.9f, "背包与合成", 1, 1, 1);
    bool table = mytm::craftingTableNear(world_, player_.pos);
    textL(px + 190.0f, py + 16.0f, 1.2f, table ? "工作台已连接：可合成剑 / 镐 / 斧" : "靠近工作台可解锁工具合成",
          table ? 0.62f : 0.74f, table ? 0.90f : 0.74f, table ? 0.55f : 0.74f);
    buttonL(px + pw - 112.0f, py + 6.0f, 100.0f, 32.0f, "关闭", 0, false, 1.3f, A_InvClose);

    // 左：合成配方
    float lx = px + 14.0f, lw = pw * 0.46f - 24.0f;
    textL(lx, py + 50.0f, 1.35f, "合成配方（点一下即可合成）", 0.95f, 0.95f, 0.95f);
    const auto& rs = mytm::recipes();
    for (int i = 0; i < (int)rs.size(); ++i) {
        const mytm::Recipe& rc = rs[i];
        float ry = py + 76.0f + i * 50.0f;
        if (ry + 46.0f > py + ph - 26.0f) break;
        bool have = mytm::recipeCraftable(rc, inv_);
        bool tableOk = !rc.needTable || table;
        bool can = have && tableOk;
        rectL(lx, ry, lw, 46.0f, can ? 0.24f : 0.17f, can ? 0.26f : 0.17f, can ? 0.24f : 0.18f, 0.96f);
        rectL(lx, ry, 4.0f, 46.0f, can ? 0.36f : 0.30f, can ? 0.85f : 0.30f, can ? 0.28f : 0.30f, 0.95f);
        drawItemIcon(*r_, (lx + 10.0f) * scale_, (ry + 7.0f) * scale_, 32.0f * scale_, rc.out,
                     can ? 1.0f : 0.55f, 1.0f);
        textL(lx + 50.0f, ry + 6.0f, 1.45f,
              std::string(mytm::itemName(rc.out)) + " ×" + std::to_string(rc.outCount),
              can ? 1.0f : 0.72f, can ? 1.0f : 0.72f, can ? 1.0f : 0.72f);
        textL(lx + 50.0f, ry + 26.0f, 1.0f, clipTo(mytm::recipeNeedsText(rc), lw - 108.0f, 1.0f),
              0.70f, 0.70f, 0.70f);
        std::string st = !tableOk ? "需要工作台" : (have ? "可合成" : "材料不足");
        float sw = textWL(st, 1.05f);
        textL(lx + lw - sw - 8.0f, ry + 16.0f, 1.05f, st,
              !tableOk ? 0.90f : 0.62f, !tableOk ? 0.50f : (have ? 0.90f : 0.62f),
              !tableOk ? 0.34f : (have ? 0.55f : 0.62f));
        addBtn(lx, ry, lw, 46.0f, A_InvCraft, i);
    }
    textL(lx, py + ph - 24.0f, 1.05f, "4 木板 → 工作台；工作台放在身边 4 格内即可合成工具", 0.70f, 0.70f, 0.70f);

    // 右：背包 27 格 + 快捷栏 10 格
    float rx = px + pw * 0.46f + 6.0f, rw = px + pw - 14.0f - rx;
    textL(rx, py + 50.0f, 1.35f, "背包（27 格）", 0.95f, 0.95f, 0.95f);
    const float bs = 40.0f, bgap = 4.0f;
    float bx0 = rx + (rw - (9 * bs + 8 * bgap)) * 0.5f;
    auto drawSlot = [&](int idx, float x, float y, float cs, bool hot) {
        const mytm::ItemSlot& sl = inv_.slot(idx);
        rectL(x, y, cs, cs, 0.06f, 0.06f, 0.07f, 0.96f);
        rectL(x + 2.0f, y + 2.0f, cs - 4.0f, cs - 4.0f, 0.24f, 0.24f, 0.26f, 0.96f);
        if (!sl.empty()) {
            drawItemIcon(*r_, (x + 5.0f) * scale_, (y + 5.0f) * scale_, (cs - 10.0f) * scale_, sl.id, 1.0f, 1.0f);
            if (sl.count > 1) {
                std::string ct = std::to_string(sl.count);
                textL(x + cs - textWL(ct, 1.0f) - 4.0f, y + cs - 14.0f, 1.0f, ct, 1, 1, 1);
            }
        }
        if (hot && idx == inv_.selected) {
            rectL(x - 2.0f, y - 2.0f, cs + 4.0f, 2.0f, 0.36f, 0.85f, 0.28f);
            rectL(x - 2.0f, y + cs, cs + 4.0f, 2.0f, 0.36f, 0.85f, 0.28f);
            rectL(x - 2.0f, y - 2.0f, 2.0f, cs + 4.0f, 0.36f, 0.85f, 0.28f);
            rectL(x + cs, y - 2.0f, 2.0f, cs + 4.0f, 0.36f, 0.85f, 0.28f);
        }
        addBtn(x, y, cs, cs, A_InvSlot, idx);
    };
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 9; ++col)
            drawSlot(mytm::Inventory::HOTBAR + row * 9 + col,
                     bx0 + col * (bs + bgap), py + 78.0f + row * (bs + bgap), bs, false);

    float hy = py + 78.0f + 3 * (bs + bgap) + 8.0f;
    textL(rx, hy, 1.35f, "快捷栏（点格子拿起 / 放下 / 交换）", 0.95f, 0.95f, 0.95f);
    const float hs = 44.0f, hgap = 4.0f;
    float hx0 = rx + (rw - (10 * hs + 9 * hgap)) * 0.5f;
    for (int i = 0; i < mytm::Inventory::HOTBAR; ++i)
        drawSlot(i, hx0 + i * (hs + hgap), hy + 26.0f, hs, true);

    float fy = hy + 78.0f;
    std::string heldTxt = (heldId_ >= 0 && heldCount_ > 0)
        ? ("手中：" + mytm::itemName(heldId_) + " ×" + std::to_string(heldCount_) + "（点格子放下或交换）")
        : "点物品格：拿起 / 放下 / 合并 / 交换";
    textL(rx, fy, 1.15f, heldTxt, heldId_ >= 0 ? 0.98f : 0.72f, heldId_ >= 0 ? 0.84f : 0.72f,
          heldId_ >= 0 ? 0.34f : 0.72f);
    buttonL(rx, fy + 24.0f, 180.0f, 36.0f, "放回手中物品", 0, false, 1.25f, A_InvDrop);
    buttonL(rx + 190.0f, fy + 24.0f, 200.0f, 36.0f, "领取全套方块与工具", 1, false, 1.2f, A_InvGive);
    textL(rx, fy + 68.0f, 1.05f, "创造模式可领取全套方块；生存请砍树、挖矿收集材料。", 0.70f, 0.70f, 0.70f);
    r_->uiEnd();
}

void MobileGame::startMic() {
    if (micOn_) return;
    if (mic_.start()) {
        micOn_ = true;
        micFail_ = false;
        audio_.play(mytm::Sfx::VoiceOn);
        notice("麦克风已开启，正在广播");
    } else {
        micFail_ = true;
        notice("当前设备未接入麦克风采集（桌面端支持）");
        audio_.play(mytm::Sfx::Error);
    }
}

void MobileGame::stopMic() {
    if (micOn_) {
        micOn_ = false;
        mic_.stop();
        audio_.play(mytm::Sfx::VoiceOff);
    }
}

void MobileGame::tick(float dt) {
    if (!r_ || w_ <= 0 || h_ <= 0) return;
    if (dt <= 0.0f) return;
    if (dt > 0.1f) dt = 0.1f;
    menuT_ += dt;
    if (hudMsgT_ > 0.0f) hudMsgT_ = std::max(0.0f, hudMsgT_ - dt);
    if (voiceFlash_ > 0.0f) voiceFlash_ = std::max(0.0f, voiceFlash_ - dt);
    account_.poll();
    checkAccountState();

    if (state_ == State::Loading) {
        loadingTick(dt);
        return;
    }
    if (state_ == State::Gate) {
        player_.breath += dt * 2.0f;
        return;
    }
    if (invOpen_) {
        releasePointers();
        return;
    }
    if (state_ == State::Menu) {
        player_.breath += dt * 2.0f;   // 主菜单展示角色的呼吸动作
        return;
    }
    if (state_ == State::Paused) return;

    // ===== 游客试玩 5 分钟倒计时（累计时长持久化，重启不会清零） =====
    if (guestMode_ && !account_.loggedIn()) {
        guestAccMs_ += (double)dt * 1000.0;
        guestFlushT_ += dt;
        if (guestFlushT_ >= 2.0f) {
            guestFlushT_ = 0.0f;
            flushGuestTime();
        }
        if (account_.guestRemainMs() - guestAccMs_ <= 0.0) {
            kickGuest();
            return;
        }
    }

    // ===== 输入 → 玩家 =====
    InputState in;
    in.moveX = std::fabs(joyX_) > 0.12f ? joyX_ : 0.0f;
    in.moveZ = std::fabs(joyY_) > 0.12f ? -joyY_ : 0.0f;
    in.jump = jumpPtr_ >= 0;
    in.sneak = crouchPtr_ >= 0;
    in.lookDX = lookDX_ * 1.45f;
    in.lookDY = lookDY_ * 1.45f;
    lookDX_ = lookDY_ = 0.0f;

    player_.update(in, world_, dt);
    if (player_.justJumped) audio_.play(mytm::Sfx::Jump);
    if (player_.justLanded) audio_.play(mytm::Sfx::Land);
    float hsp = std::sqrt(player_.vel.x * player_.vel.x + player_.vel.z * player_.vel.z);
    if (player_.onGround && hsp > 0.6f) {
        if (player_.walkCycle * 0.36 > stepClock_ + 0.5) {
            stepClock_ = player_.walkCycle * 0.36;
            uint8_t g = world_.getBlock((int)player_.pos.x, (int)player_.pos.y - 1, (int)player_.pos.z);
            audio_.play(g == GRASS || g == SAND ? mytm::Sfx::StepGrass : mytm::Sfx::StepStone);
        }
    }

    // ===== 生存饥饿 =====
    if (player_.mode == mytm::GameMode::Survival) {
        float drain = hsp > 3.2f ? 0.16f : (hsp > 0.4f ? 0.07f : 0.03f);
        hunger_ = std::max(0.0f, hunger_ - dt * drain);
        if (hunger_ <= 0.01f) {
            hungerHurtT_ -= dt;
            if (hungerHurtT_ <= 0.0f) {
                player_.health -= 1;
                hungerHurtT_ = 2.5f;
                player_.hurt = true;
            }
        } else if (hunger_ > 16.0f && player_.health < 20) {
            regenT_ += dt;
            if (regenT_ >= 4.0f) {
                player_.health = std::min(20, player_.health + 1);
                regenT_ = 0.0f;
            }
        } else {
            regenT_ = 0.0f;
        }
    }
    if (player_.hurt) audio_.play(mytm::Sfx::Hurt);
    if (player_.health <= 0) {
        if (player_.mode == mytm::GameMode::Survival) {
            if (!keepInventory_) inv_.clear();
            hunger_ = 20.0f;
            notice(keepInventory_ ? "死亡不掉落已生效：重生并保留物品"
                                  : "你倒下了，已在出生点重生（物品已清空）", 4.5f);
        } else {
            notice("已回到出生点");
        }
        player_.health = 20;
        player_.pos = world_.findSpawn();
        breakT_ = 0.0f;
        breakX_ = -1;
    }

    // ===== 生物更新与补充 =====
    for (auto& m : mobs_) m.update(dt, world_, 1.0f, 1.0f);
    mobRespawnT_ -= dt;
    if ((int)mobs_.size() < 16 && mobRespawnT_ <= 0.0f) {
        mobRespawnT_ = 7.0f;
        auto extra = spawnMobs(world_, (unsigned)(std::rand() % 900000u) + 31u, {}, 1);
        if (!extra.empty() && length(extra[0].pos - player_.pos) > 9.0f) mobs_.push_back(extra[0]);
    }
    mobCryT_ -= dt;
    if (mobCryT_ <= 0.0f && !mobs_.empty()) {
        const Mob& m = mobs_[(size_t)(std::rand() % (int)mobs_.size())];
        if (length(m.pos - player_.pos) < 14.0f) audio_.play(mytm::Sfx::MobCry);
        mobCryT_ = 5.0f + (float)(m.seed % 5);
    }

    // ===== 联机同步 =====
    netT_ += dt;
    if (lan_.isActive() && netT_ >= 0.1) {
        netT_ = 0.0;
        lan_.sendPlayer(player_.pos.x, player_.pos.y, player_.pos.z,
                        player_.yaw, player_.pitch, currentSkinName());
    }
    std::vector<BlockEdit> edits;
    lan_.poll(edits);
    if (!edits.empty()) {
        for (const auto& e : edits) world_.setBlock(e.x, e.y, e.z, e.block);
        rebuildWorld();
    }
    std::vector<ChatMessage> chats;
    lan_.pollChat(chats);
    for (const auto& c : chats) {
        if (c.name == lan_.name()) continue;   // 自己发的消息已以 [我] 显示
        chatLog_.push_back(c.name + ": " + c.text);
        audio_.play(mytm::Sfx::Chat);
    }
    std::vector<VoicePacket> voices;
    lan_.pollVoice(voices);
    for (const auto& v : voices) {
        if (!v.pcm.empty()) audio_.playPcm(v.pcm.data(), v.pcm.size(), v.rate);
        voiceWho_ = v.name;
        voiceFlash_ = 0.9f;
    }
    if (chatLog_.size() > 24) chatLog_.erase(chatLog_.begin(), chatLog_.begin() + (chatLog_.size() - 24));

    if (micOn_) {
        auto pcm = mic_.read();
        if (!pcm.empty()) lan_.sendVoice(pcm.data(), pcm.size(), mytm::MicCapture::kRate);
    }

    // ===== 相机与交互 =====
    cam_.eye = player_.eyePos();
    cam_.yaw = player_.yaw;
    cam_.pitch = player_.pitch;

    if (placeEdge_) { placeEdge_ = false; doPlace(); }
    if (eatEdge_) { eatEdge_ = false; doEat(); }

    bool attackedNow = false;
    if (attackEdge_ && attackPtr_ >= 0) {
        attackEdge_ = false;
        int bi = -1;
        if (raycastMob(mobs_, cam_.eye, cam_.forward(), 4.5f, bi)) {
            Mob& m = mobs_[(size_t)bi];
            attackedNow = true;
            int dmg = (player_.mode == mytm::GameMode::Creative)
                          ? 100 : mytm::itemAttackDamage(inv_.selectedId());
            m.health -= dmg;
            m.flee = 4.0f;
            m.fleeFrom = player_.pos;
            Vec3 push = m.pos - player_.pos;
            push.y = 0.0f;
            float pl = length(push);
            if (pl > 0.01f) m.pos = m.pos + push * (0.45f / pl);
            audio_.play(mytm::Sfx::Attack);
            breakT_ = 0.0f;
            breakX_ = -1;
            if (m.health <= 0) {
                food_ += 1;
                xp_ += 2;
                notice(std::string("击倒 ") + speciesName(m.species) + " · 获得食物 ×1");
                audio_.play(mytm::Sfx::MobDie);
                mobs_.erase(mobs_.begin() + bi);
                mobRespawnT_ = std::min(mobRespawnT_, 6.0f);
            } else {
                audio_.play(mytm::Sfx::MobHurt);
            }
        }
    }
    if (attackPtr_ >= 0 && !attackedNow) {
        updateBreaking(dt, player_.mode == mytm::GameMode::Creative);
    } else if (attackPtr_ < 0) {
        breakT_ = 0.0f;
        breakX_ = -1;
    }
}
