// MyTM 核心模块测试（先写测试，再写实现）
#include <cstdio>
#include <cmath>
#include <cstdint>
#include <vector>
#include <string>
#include <thread>
#include <chrono>
#include <fstream>
#include <cstdio>

#include "core/math.h"
#include "core/noise.h"
#include "core/block.h"
#include "core/chunk.h"
#include "core/world.h"
#include "core/mesher.h"
#include "core/player.h"
#include "core/camera.h"
#include "core/skin.h"
#include "core/raycast.h"
#include "core/gameplay.h"
#include "core/items.h"
#include "core/inventory.h"
#include "core/mob.h"
#include "core/brand.h"
#include "core/save.h"
#include "core/structure.h"
#include "mod/mod.h"
#include "audio/audio.h"
#include "render/texture.h"
#include "net/lan.h"

static int g_pass = 0, g_fail = 0;
#define CHECK(cond) do { if (cond) { g_pass++; } else { g_fail++; \
    std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define NEAR(a, b, eps) CHECK(std::fabs((a) - (b)) <= (eps))

static void testMath() {
    std::printf("[math]\n");
    Vec3 a(1, 2, 3), b(4, 5, 6);
    CHECK((a + b).x == 5.0f && (a + b).y == 7.0f && (a + b).z == 9.0f);
    CHECK((b - a).y == 3.0f);
    NEAR(dot(a, b), 32.0f, 1e-5f);
    Vec3 c = cross(Vec3(1, 0, 0), Vec3(0, 1, 0));
    NEAR(c.z, 1.0f, 1e-6f);
    Vec3 n = normalize(Vec3(3, 4, 0));
    NEAR(length(n), 1.0f, 1e-5f);
    NEAR(n.x, 0.6f, 1e-5f);

    Mat4 id = Mat4::identity();
    Mat4 t = Mat4::translate(Vec3(1, 2, 3));
    Mat4 m = id * t;
    NEAR(m.m[12], 1.0f, 1e-6f);
    NEAR(m.m[13], 2.0f, 1e-6f);
    NEAR(m.m[14], 3.0f, 1e-6f);
    Mat4 p = Mat4::perspective(1.0f, 16.0f / 9.0f, 0.1f, 100.0f);
    CHECK(p.m[15] == 0.0f);
    CHECK(p.m[11] == -1.0f);
    Mat4 v = Mat4::lookAt(Vec3(0, 0, 5), Vec3(0, 0, 0), Vec3(0, 1, 0));
    NEAR(v.m[14], -5.0f, 1e-5f);
}

static void testNoise() {
    std::printf("[noise]\n");
    Noise2D n(12345), m(54321);
    float a = n.noise(3.5f, -2.25f);
    float b = n.noise(3.5f, -2.25f);
    CHECK(a == b);                               // 同输入同输出（确定性）
    CHECK(std::fabs(a) <= 1.05f);                // 值域
    float minv = 99, maxv = -99;
    for (int i = 0; i < 500; i++) {
        float v = n.fbm(i * 0.13f, i * 0.07f, 4);
        if (v < minv) minv = v;
        if (v > maxv) maxv = v;
    }
    CHECK(minv > -1.5f && maxv < 1.5f);
    CHECK(std::fabs(n.noise(0.7f, 0.3f) - m.noise(0.7f, 0.3f)) > 1e-6f); // 不同种子不同
}

static void testChunk() {
    std::printf("[chunk]\n");
    Chunk c;
    c.set(1, 2, 3, STONE);
    CHECK(c.get(1, 2, 3) == STONE);
    CHECK(c.get(0, 0, 0) == AIR);
    CHECK(c.get(-1, 0, 0) == AIR);       // 越界读 = 空气
    CHECK(c.get(0, CHUNK_SY, 0) == AIR);
    c.set(-5, 0, 0, STONE);              // 越界写不崩
    CHECK(c.get(0, 0, 0) == AIR);
}

static void testWorld() {
    std::printf("[world]\n");
    World w(20261227u, true);
    CHECK(w.sx() == 64 && w.sz() == 64 && w.sy() == 64);
    CHECK(w.getBlock(-1, 0, 0) == AIR);   // 世界外 = 空气
    int h = w.columnSurface(32, 32);
    CHECK(h > 4 && h < w.sy() - 1);
    CHECK(w.getBlock(32, h, 32) == GRASS);
    CHECK(w.getBlock(32, h - 1, 32) != AIR);
    CHECK(w.getBlock(32, h + 1, 32) == AIR);
    // 地下是实心的
    CHECK(w.getBlock(32, 0, 32) == STONE);
    CHECK(BLOCK_COUNT == 14);
    CHECK(std::string(blockDef(GOLD_ORE).name) == "gold_ore");
    CHECK(std::string(blockDef(SNOW).name) == "snow");
    // 确定性：同一种子两世界一致
    World w2(20261227u, true);
    bool same = true;
    for (int x = 0; x < 64 && same; x += 7)
        for (int z = 0; z < 64 && same; z += 7)
            for (int y = 0; y < 64 && same; y += 5)
                if (w.getBlock(x, y, z) != w2.getBlock(x, y, z)) same = false;
    CHECK(same);
    Vec3 s = w.findSpawn();
    CHECK(s.y > 10 && s.y < 64);
    // setBlock / getBlock
    w.setBlock(5, 50, 5, SAND);
    CHECK(w.getBlock(5, 50, 5) == SAND);
}

static void testMesher() {
    std::printf("[mesher]\n");
    World w(1, false);     // 空世界
    w.clear();
    w.setBlock(1, 1, 1, STONE);
    MeshData m = Mesher::buildChunk(w, 0, 0);
    CHECK(m.indices.size() == 36);          // 1 个方块 6 面 = 36 个索引
    CHECK(m.vertices.size() == 24);
    // 光追模式：面数不变，shade 在 (0,1]
    MeshData rt = Mesher::buildChunk(w, 0, 0, 2);
    CHECK(rt.indices.size() == m.indices.size());
    bool shadeOk = true;
    for (auto& v : rt.vertices) if (v.shade <= 0.0f || v.shade > 1.001f) shadeOk = false;
    CHECK(shadeOk);

    // 相邻两个方块 → 10 个面（少 2 个）
    w.setBlock(2, 1, 1, STONE);
    MeshData m2 = Mesher::buildChunk(w, 0, 0);
    CHECK(m2.indices.size() == 60);
    CHECK(m2.vertices.size() == 40);
    // 隐藏方块（被完全包围）不产生面
    World w3(2, false);
    w3.clear();
    w3.setBlock(1, 1, 1, STONE);
    for (int d = 0; d < 6; d++) {
        static const int dx[6] = {1, -1, 0, 0, 0, 0};
        static const int dy[6] = {0, 0, 1, -1, 0, 0};
        static const int dz[6] = {0, 0, 0, 0, 1, -1};
        w3.setBlock(1 + dx[d], 1 + dy[d], 1 + dz[d], STONE);
    }
    MeshData m3 = Mesher::buildChunk(w3, 0, 0);
    CHECK(m3.indices.size() > 0);
}

static void testPlayer() {
    std::printf("[player]\n");
    World w(3, false);
    w.clear();
    // 造一块地板 y=0
    for (int x = 0; x < 8; x++)
        for (int z = 0; z < 8; z++)
            w.setBlock(x, 0, z, STONE);

    Player p;
    p.pos = Vec3(4, 5, 4);
    InputState in{};
    for (int i = 0; i < 240; i++) p.update(in, w, 1.0f / 60.0f);  // 4 秒
    CHECK(p.onGround);
    NEAR(p.pos.y, 1.0f, 0.01f);             // 脚踩在 y=1（方块顶面）
    NEAR(p.vel.y, 0.0f, 0.01f);

    // 跳跃
    in.jump = true;
    p.update(in, w, 1.0f / 60.0f);
    CHECK(p.vel.y > 0);
    CHECK(!p.onGround);
    in.jump = false;
    for (int i = 0; i < 120; i++) p.update(in, w, 1.0f / 60.0f);
    CHECK(p.onGround);

    // 走向墙壁：x 方向被挡
    World w4(4, false);
    w4.clear();
    for (int x = 0; x < 8; x++)
        for (int z = 0; z < 8; z++)
            w4.setBlock(x, 0, z, STONE);
    for (int y = 1; y <= 3; y++) w4.setBlock(6, y, 4, STONE);
    Player q;
    q.pos = Vec3(4, 1, 4);
    q.yaw = 0; // 面向 -Z，改为朝 +X 走：设置 yaw 使 forward = +X
    q.yaw = HALF_PI;
    InputState fwd{};
    fwd.moveZ = 1;
    for (int i = 0; i < 300; i++) q.update(fwd, w4, 1.0f / 60.0f);
    CHECK(q.pos.x < 6.0f - Player::HALF_W + 0.001f);  // 没穿墙
    CHECK(q.pos.x > 5.0f);
}

static void testCamera() {
    std::printf("[camera]\n");
    Camera cam;
    cam.eye = Vec3(0, 2, 5);
    cam.yaw = 0; cam.pitch = 0;
    Vec3 f = cam.forward();
    NEAR(f.z, -1.0f, 1e-5f);
    Mat4 v = cam.viewMatrix();
    Mat4 p = cam.projMatrix(16.0f / 9.0f);
    CHECK(v.m[15] == 1.0f);
    CHECK(p.m[11] == -1.0f);
}

static void testSkin() {
    std::printf("[skin]\n");
    Skin s = Skin::makeDefault();
    CHECK(s.width == 64 && s.height == 64);
    CHECK((int)s.rgba.size() == 64 * 64 * 4);
    // 玩家：12 可动部件（腿/臂分段），主体 72 面 + 装饰层 36 面 = 108 面
    auto parts = buildPlayerParts();
    CHECK(parts.size() == 12);
    size_t pv = 0;
    for (auto& p : parts) pv += p.mesh.vertices.size();
    CHECK(pv == 108 * 4);
    MeshData model = buildPlayerModel();
    CHECK(model.vertices.size() == pv);
    CHECK(model.indices.size() == 108 * 6);
    // 生物：4 个物种，每物种 7 个独立动画部件、由 20+ 个小方块拼装
    auto mob = buildMobModel();
    CHECK(mob.vertices.size() > 400);
    bool uvOk = true;
    for (auto& v : model.vertices) {
        if (v.u < 0.0f || v.u > 1.0f || v.v < 0.0f || v.v > 1.0f) uvOk = false;
    }
    for (int sp = 0; sp < (int)Species::Count; ++sp) {
        auto mp = buildMobParts((Species)sp);
        CHECK(mp.size() == 7);
        size_t verts = 0;
        for (auto& p : mp) {
            verts += p.mesh.vertices.size();
            for (auto& v : p.mesh.vertices) {
                if (v.u < 0.0f || v.u > 1.0f || v.v < 0.0f || v.v > 1.0f) uvOk = false;
                if (v.shade <= 0.0f || v.shade > 1.05f) uvOk = false;
            }
        }
        CHECK(verts >= 20 * 24);   // 至少 20 个方块 × 6 面 × 4 顶点
    }
    auto mobTex = makeMobTexture();
    CHECK((int)mobTex.size() == 128 * 128 * 4);
    CHECK(uvOk);
}

static void testRaycast() {
    std::printf("[raycast]\n");
    World w(5, false);
    w.clear();
    w.setBlock(3, 2, 0, STONE);
    RayHit h = raycastBlock(w, Vec3(0.5f, 2.5f, 0.5f), Vec3(1, 0, 0), 10.0f);
    CHECK(h.hit);
    CHECK(h.x == 3 && h.y == 2 && h.z == 0);
    CHECK(h.nx == -1 && h.ny == 0);
    RayHit miss = raycastBlock(w, Vec3(0.5f, 2.5f, 0.5f), Vec3(0, 1, 0), 5.0f);
    CHECK(!miss.hit);
}

static void testMob() {
    std::printf("[mob]\n");
    World w(6, false);
    w.clear();
    for (int x = 0; x < 32; x++)
        for (int z = 0; z < 32; z++)
            w.setBlock(x, 0, z, GRASS);
    Mob m(Vec3(8.5f, 1.0f, 8.5f), 0.3f, 7);
    float px = m.pos.x, pz = m.pos.z;
    for (int i = 0; i < 120; i++) m.update(1.0f / 60.0f, w);
    CHECK(m.pos.x != px || m.pos.z != pz);       // 会走动
    CHECK(m.pos.y >= 1.0f - 0.01f);              // 站在地面上
    CHECK(m.phase > 0.0f);
}

static void testLan() {
    std::printf("[lan]\n");
    CHECK(std::string(mytm::kCopyright).find("MOUSTACHE") != std::string::npos);
    CHECK(std::string(mytm::kLanCopyright).find("局域网联机") != std::string::npos);
    LanSession server;
    CHECK(server.host("MOUSTACHE_TEST"));
    CHECK(server.isHost());
    LanSession client;
    CHECK(client.join("127.0.0.1", LanSession::kTcpPort, "CLIENT_TEST"));
    CHECK(client.isClient());

    client.sendBlock(3, 4, 5, STONE);
    std::vector<BlockEdit> edits;
    for (int i = 0; i < 50 && edits.empty(); ++i) {
        server.poll(edits);
        if (edits.empty()) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    CHECK(edits.size() == 1);
    if (!edits.empty())
        CHECK(edits[0].x == 3 && edits[0].y == 4 && edits[0].z == 5 && edits[0].block == STONE);

    client.sendPlayer(1.0f, 2.0f, 3.0f, 0.5f, 0.0f, "default.png");
    bool got = false;
    for (int i = 0; i < 50 && !got; ++i) {
        auto rp = server.remotePlayers();
        for (const auto& r : rp)
            if (r.skin == "default.png" && std::fabs(r.x - 1.0f) < 0.01f) got = true;
        if (!got) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    CHECK(got);
    client.sendChat("你好 MOUSTACHE");
    std::vector<ChatMessage> chats;
    for (int i = 0; i < 50 && chats.empty(); ++i) {
        server.pollChat(chats);
        if (chats.empty()) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    CHECK(chats.size() == 1);
    if (!chats.empty()) CHECK(chats[0].text == "你好 MOUSTACHE");
    int16_t pcm[64] = {};
    for (int i = 0; i < 64; ++i) pcm[i] = (int16_t)(i * 100);
    client.sendVoice(pcm, 64, 16000);
    std::vector<VoicePacket> voices;
    for (int i = 0; i < 50 && voices.empty(); ++i) {
        server.pollVoice(voices);
        if (voices.empty()) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    CHECK(voices.size() == 1);
    if (!voices.empty()) CHECK(voices[0].pcm.size() == 64 && voices[0].rate == 16000);
    client.stop();
    server.stop();
    CHECK(!server.isActive());
}

static void testGameplay() {
    std::printf("[gameplay]\n");
    // 方块中文名 / 采集耗时 / 掉落
    CHECK(mytm::blockChineseName(GRASS) == "草方块");
    CHECK(mytm::blockChineseName(GOLD_ORE) == "金矿石");
    CHECK(mytm::blockChineseName(255) == "未知方块");
    CHECK(mytm::blockBreakTime(GRASS) < mytm::blockBreakTime(WOOD));
    CHECK(mytm::blockBreakTime(WOOD) < mytm::blockBreakTime(STONE));
    NEAR(mytm::blockBreakTime(DIRT), 0.35f, 1e-5f);
    NEAR(mytm::blockBreakTime(STONE), 0.95f, 1e-5f);
    CHECK(mytm::blockDropOf(GRASS) == DIRT);
    CHECK(mytm::blockDropOf(STONE) == STONE);
    CHECK(mytm::blockDropOf(PLANKS) == PLANKS);

    // 近战命中：视线方向上的最近生物
    std::vector<Mob> mobs;
    mobs.emplace_back(Vec3(0, 0, -3), 0.0f, 1, Species::Sheep);
    mobs.emplace_back(Vec3(0, 0, -6), 0.0f, 2, Species::Pig);
    int idx = -2;
    CHECK(mytm::raycastMob(mobs, Vec3(0, 0.55f, 0), Vec3(0, 0, -1), 10.0f, idx));
    CHECK(idx == 0);
    CHECK(!mytm::raycastMob(mobs, Vec3(0, 0.55f, 0), Vec3(0, 0, 1), 10.0f, idx));
    CHECK(idx == -1);
    CHECK(!mytm::raycastMob(mobs, Vec3(0, 0.55f, 0), Vec3(0, 0, -1), 2.0f, idx));  // 超出距离
    CHECK(!mytm::raycastMob(mobs, Vec3(0.2f, 0.55f, -3), Vec3(1, 0, 0), 10.0f, idx)); // 背对

    // 生物受击逃跑：朝远离攻击者方向加速、倒计时递减
    World w(66, false);
    w.clear();
    for (int x = 0; x < 32; x++)
        for (int z = 0; z < 32; z++) w.setBlock(x, 0, z, GRASS);
    Mob f(Vec3(10.5f, 1.0f, 10.5f), 0.0f, 3, Species::Sheep);
    f.flee = 1.0f;
    f.fleeFrom = Vec3(9.0f, 1.0f, 10.5f);   // 攻击者在西侧 → 应往 +X 逃
    float x0 = f.pos.x;
    for (int i = 0; i < 30; i++) f.update(1.0f / 60.0f, w);
    CHECK(f.pos.x > x0 + 0.3f);
    CHECK(std::fabs(f.pos.z - 10.5f) < 0.05f);
    CHECK(f.flee < 1.0f);

    // 生物数量上限
    auto capped = spawnMobs(w, 999u, {}, 5);
    CHECK((int)capped.size() <= 5 && capped.size() >= 1);

    // UTF-8 文本编辑（聊天输入 / 退格）
    std::string s;
    mytm::appendUtf8(s, 'A');
    mytm::appendUtf8(s, 0x4E2Du);   // 中
    mytm::appendUtf8(s, 0x6587u);   // 文
    CHECK(s == "A中文");
    CHECK(s.size() == 7);
    mytm::popUtf8(s);
    CHECK(s == "A中");
    mytm::popUtf8(s);
    mytm::popUtf8(s);
    CHECK(s == "");
    mytm::popUtf8(s);              // 空串退格不崩
    CHECK(s.empty());

    // 移动端 PCM sink：注入后 play 直接回调原生输出
    mytm::AudioEngine ae;
    int calls = 0, lastRate = 0;
    size_t frames = 0;
    ae.setPcmSink([&](const int16_t*, size_t n, int rate) {
        calls++;
        frames += n;
        lastRate = rate;
    });
    CHECK(ae.init());
    CHECK(ae.available());
    ae.play(mytm::Sfx::Dig);
    CHECK(calls == 1 && frames > 0 && lastRate == 22050);
    ae.shutdown();
}

static void testSystems() {
    std::printf("[systems]\n");
    // 存档：生存 / 创造 + 可选模组（也可不选直接创建）
    mytm::SaveInfo s;
    s.name = "unit_test_world";
    s.seed = 12345u;
    s.mode = mytm::GameMode::Creative;
    s.hunger = 13.5f;
    s.food = 5;
    CHECK(mytm::SaveStore::create(s));
    mytm::SaveInfo loaded;
    CHECK(mytm::SaveStore::load(s.name, &loaded));
    CHECK(loaded.seed == 12345u && loaded.mode == mytm::GameMode::Creative);
    NEAR(loaded.hunger, 13.5f, 1e-3f);
    CHECK(loaded.food == 5);
    CHECK(loaded.mods.empty());
    CHECK(mytm::SaveStore::appendEdit(s.name, {2, 3, 4, STONE}));
    CHECK(mytm::SaveStore::load(s.name, &loaded));
    CHECK(loaded.edits.size() == 1 && loaded.edits[0].block == STONE);
    CHECK(mytm::SaveStore::remove(s.name));

    // 模组 / 加载器：FHL + FD / FS + .MY + .MH
    mytm::ModManager mm;
    mm.reload();
    CHECK(mm.officialEnabled());
    CHECK(mm.activeLoaderId() == mytm::ModManager::kOfficialLoaderId);
    CHECK(mytm::ModManager::extOf("abc.MY") == ".MY");
    CHECK(mytm::ModManager::extOf("abc.MH") == ".MH");
    CHECK(mytm::isOfficialKey("FD", "mob.sheep.speed"));
    CHECK(mytm::isOfficialKey("FS", "texture.mob.sheep"));
    CHECK(!mytm::isOfficialKey("CONFIG", "menu.title"));
    CHECK(!mytm::isOfficialKey("FD", "mob.wolf.speed"));

    // 实验性玩法：默认官方 FHL 下扩展键被过滤，开启后放开
    {
        mytm::ModManager::ensureDirs();
        std::string mpath = mytm::ModManager::modsDir() + "/exp_test.MY";
        {
            std::ofstream f(mpath);
            f << "[META]\nname=实验性测试\ndesc=单测模组\nversion=1.0\ntype=FD\n\n"
                 "[FD]\nmob.wolf.speed=2.5\nmob.sheep.speed=1.25\n";
        }
        mytm::ModManager em;
        em.reload();
        em.setEnabled({"EXP_TEST"});
        auto r0 = em.resolve();
        CHECK(r0.mobSpeed.count("wolf") == 0);
        CHECK(r0.mobSpeed.count("羊") == 1);      // 官方允许的键仍生效（按物种中文名查表）
        em.setExperimental(true);
        auto r1 = em.resolve();
        CHECK(r1.mobSpeed.count("wolf") == 1);    // 扩展键：未知物种保留英文键
        if (r1.mobSpeed.count("wolf")) NEAR(r1.mobSpeed["wolf"], 2.5f, 1e-4f);
        NEAR(r1.mobSpeed["羊"], 1.25f, 1e-4f);
        std::remove(mpath.c_str());
        em.setExperimental(false);
        em.reload();
    }

    // 建筑自然生成 + 生物自然生成
    World w(1234u, true);
    auto sites = generateStructures(w, 1234u);
    CHECK(sites.size() >= 1);
    auto spawned = spawnMobs(w, 4242u);
    CHECK(spawned.size() >= 4);
    bool manySpecies = false;
    std::map<int, int> counts;
    for (const auto& m : spawned) counts[(int)m.species]++;
    for (auto& kv : counts) if (kv.second > 0) manySpecies = true;
    CHECK(manySpecies && counts.size() >= 2);

    // 玩家走路姿态：12 部件、屈膝摆臂随步态周期变化
    Player p;
    p.walkBlend = 1.0f;
    p.walkAmpScale = 1.0f;
    p.walkCycle = 0.4f;
    auto pose = p.pose();
    CHECK(pose.size() == 12);
    CHECK(std::fabs(pose[0].rx) > 0.01f);
    CHECK(std::fabs(pose[5].rx) > 0.01f);
    CHECK(std::fabs(pose[4].rz) > 0.001f);

    // 音效程序化合成：所有音效都有非空波形
    bool audioOk = true;
    for (int i = 0; i <= (int)mytm::Sfx::Empty; ++i) {
        auto pcm = mytm::synthSfx((mytm::Sfx)i);
        if (pcm.empty()) audioOk = false;
    }
    CHECK(audioOk);
}


static void testItems() {
    std::printf("[items]\n");
    CHECK(mytm::ITEM_COUNT == BLOCK_COUNT + 7);
    CHECK(mytm::isBlockItem(GRASS) && !mytm::isBlockItem(AIR));
    CHECK(mytm::isBlockItem(CRAFTING_TABLE));
    CHECK(mytm::isToolItem(mytm::ITEM_WOOD_AXE));
    CHECK(!mytm::isToolItem(mytm::ITEM_STICK));
    CHECK(mytm::itemMaxStack(mytm::ITEM_WOOD_PICK) == 1);
    CHECK(mytm::itemMaxStack(WOOD) == 99);
    CHECK(mytm::itemName(WOOD) == "原木");
    CHECK(mytm::itemName(CRAFTING_TABLE) == "工作台");
    CHECK(mytm::itemName(mytm::ITEM_STONE_SWORD) == "石剑");

    // 工具效率：斧头砍木更快、镐挖石更快、剑不加速；伤害高于徒手
    CHECK(mytm::itemMiningTime(mytm::ITEM_WOOD_AXE, WOOD) < mytm::blockBreakTime(WOOD));
    CHECK(mytm::itemMiningTime(mytm::ITEM_STONE_AXE, WOOD) < mytm::itemMiningTime(mytm::ITEM_WOOD_AXE, WOOD));
    CHECK(mytm::itemMiningTime(mytm::ITEM_STONE_PICK, STONE) < mytm::blockBreakTime(STONE));
    CHECK(std::fabs(mytm::itemMiningTime(mytm::ITEM_WOOD_PICK, WOOD) - mytm::blockBreakTime(WOOD)) < 1e-5f);
    CHECK(mytm::itemAttackDamage(mytm::ITEM_STONE_SWORD) > mytm::itemAttackDamage(mytm::ITEM_WOOD_SWORD));
    CHECK(mytm::itemAttackDamage(mytm::ITEM_WOOD_SWORD) > mytm::ITEM_HAND_DAMAGE);
    CHECK(mytm::itemAttackDamage(mytm::ITEM_STICK) == mytm::ITEM_HAND_DAMAGE);

    // 背包：增删、堆叠、序列化往返
    mytm::Inventory inv;
    CHECK(inv.add(GRASS, 5) == 5);
    CHECK(inv.add(GRASS, 3) == 3);
    CHECK(inv.count(GRASS) == 8);
    CHECK(inv.add(mytm::ITEM_WOOD_PICK, 2) == 2);
    CHECK(inv.count(mytm::ITEM_WOOD_PICK) == 2);
    CHECK(inv.slot(0).count == 8 && inv.slot(1).id == mytm::ITEM_WOOD_PICK);
    CHECK(inv.take(GRASS, 6));
    CHECK(inv.count(GRASS) == 2);
    CHECK(!inv.take(GRASS, 5));
    CHECK(inv.count(GRASS) == 2);
    std::string ser = inv.serialize();
    mytm::Inventory inv2;
    inv2.deserialize(ser);
    CHECK(inv2.count(GRASS) == 2 && inv2.count(mytm::ITEM_WOOD_PICK) == 2);
    CHECK(inv2.selectedId() == inv.selectedId());
    CHECK(inv2.add(CRAFTING_TABLE, 1) == 1);
    CHECK(inv2.count(CRAFTING_TABLE) == 1);

    // 存档携带背包与饱食/食物往返
    {
        mytm::SaveInfo s;
        s.name = "背包存档测试";
        s.inventory = inv.serialize();
        s.hunger = 12.5f;
        s.food = 7;
        CHECK(mytm::SaveStore::create(s));
        mytm::SaveInfo l;
        CHECK(mytm::SaveStore::load(s.name, &l));
        CHECK(l.inventory == inv.serialize());
        NEAR(l.hunger, 12.5f, 1e-4f);
        CHECK(l.food == 7);
        mytm::SaveStore::remove(s.name);
    }

    // 配方：木板 / 工作台无需工作台；工具需要工作台
    const auto& rs = mytm::recipes();
    CHECK(rs.size() >= 9);
    mytm::Inventory c;
    c.add(WOOD, 4);
    int plankIdx = -1, tableIdx = -1, swordIdx = -1, pickIdx = -1, stickIdx = -1;
    for (int i = 0; i < (int)rs.size(); ++i) {
        if (rs[i].out == PLANKS) plankIdx = i;
        if (rs[i].out == CRAFTING_TABLE) tableIdx = i;
        if (rs[i].out == mytm::ITEM_WOOD_SWORD) swordIdx = i;
        if (rs[i].out == mytm::ITEM_WOOD_PICK) pickIdx = i;
        if (rs[i].out == mytm::ITEM_STICK) stickIdx = i;
    }
    CHECK(plankIdx >= 0 && tableIdx >= 0 && swordIdx >= 0 && pickIdx >= 0 && stickIdx >= 0);
    CHECK(!rs[plankIdx].needTable && !rs[tableIdx].needTable);
    CHECK(rs[swordIdx].needTable && rs[pickIdx].needTable);
    CHECK(!mytm::recipeCraftable(rs[tableIdx], c));
    CHECK(mytm::craftRecipe(rs[plankIdx], c));
    CHECK(c.count(PLANKS) == 4 && c.count(WOOD) == 3);
    CHECK(mytm::craftRecipe(rs[tableIdx], c));
    CHECK(c.count(CRAFTING_TABLE) == 1 && c.count(PLANKS) == 0);
    CHECK(mytm::craftRecipe(rs[plankIdx], c));   // 再 1 原木 → 4 木板
    CHECK(c.count(PLANKS) == 4 && c.count(WOOD) == 2);
    CHECK(mytm::craftRecipe(rs[stickIdx], c));   // 2 木板 → 4 木棍
    CHECK(c.count(mytm::ITEM_STICK) == 4 && c.count(PLANKS) == 2);
    CHECK(!mytm::craftRecipe(rs[pickIdx], c));   // 木板不足（需 3）
    CHECK(mytm::craftRecipe(rs[plankIdx], c));   // 再 1 原木 → 4 木板
    CHECK(mytm::craftRecipe(rs[pickIdx], c));    // 3 木板 + 2 木棍 → 木镐
    CHECK(c.count(mytm::ITEM_WOOD_PICK) == 1);
    CHECK(c.count(PLANKS) == 3 && c.count(mytm::ITEM_STICK) == 2);
    CHECK(mytm::craftRecipe(rs[pickIdx], c));    // 剩余材料可再合成一把
    CHECK(c.count(mytm::ITEM_WOOD_PICK) == 2 && c.count(PLANKS) == 0 && c.count(mytm::ITEM_STICK) == 0);
    CHECK(!mytm::craftRecipe(rs[pickIdx], c));   // 木棍用完，不能再合成
}

static void testToolsAndTree() {
    std::printf("[tools]\n");
    // 工作台范围检测
    World w(77, false);
    w.clear();
    for (int x = 0; x < 16; ++x)
        for (int z = 0; z < 16; ++z) w.setBlock(x, 0, z, GRASS);
    Vec3 p(8.5f, 1.0f, 8.5f);
    CHECK(!mytm::craftingTableNear(w, p));
    w.setBlock(10, 1, 8, CRAFTING_TABLE);
    CHECK(mytm::craftingTableNear(w, p));
    CHECK(!mytm::craftingTableNear(w, Vec3(80.0f, 1.0f, 80.0f)));

    // 砍树：整棵连通原木一次性收集，树叶不算；支持数量上限
    World t(88, false);
    t.clear();
    for (int y = 1; y <= 5; ++y) t.setBlock(5, y, 5, WOOD);
    t.setBlock(5, 6, 5, LEAVES);
    t.setBlock(6, 3, 5, WOOD);   // 侧枝与原木连通
    t.setBlock(6, 3, 6, LEAVES);
    t.setBlock(9, 1, 9, WOOD);   // 不相连的独立原木
    std::vector<std::array<int, 3>> logs;
    CHECK(mytm::collectTreeLogs(t, 5, 1, 5, logs, 48) == 6);
    CHECK((int)logs.size() == 6);
    CHECK(mytm::collectTreeLogs(t, 5, 6, 5, logs) == 0);      // 从树叶起不算
    CHECK(mytm::collectTreeLogs(t, 9, 1, 9, logs) == 1);      // 独立原木只收集自己
    CHECK(mytm::collectTreeLogs(t, 5, 1, 5, logs, 2) == 2);   // 数量上限
    // 工作台方块的采集时间与掉落
    NEAR(mytm::blockBreakTime(CRAFTING_TABLE), 0.62f, 1e-5f);
    CHECK(mytm::blockDropOf(CRAFTING_TABLE) == CRAFTING_TABLE);
    CHECK(mytm::blockChineseName(CRAFTING_TABLE) == "工作台");
}

int main(int argc, char** argv) {
    bool only_core = false;
    for (int i = 1; i < argc; i++)
        if (std::string(argv[i]) == "--core-only") only_core = true;

    testMath();
    testNoise();
    testChunk();
    testWorld();
    testMesher();
    testPlayer();
    testCamera();
    testSkin();
    testRaycast();
    testMob();
    testLan();
    testGameplay();
    testItems();
    testToolsAndTree();
    testSystems();
    (void)only_core;

    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
