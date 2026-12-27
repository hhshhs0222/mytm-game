// 生物：多方块体素造型 + 多物种自然生成 + 独立肢体动画
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include "core/math.h"
#include "core/skin.h"

class World;

enum class Species : int { Sheep = 0, Pig = 1, Cow = 2, Chicken = 3, Count = 4 };

const char* speciesName(Species sp);
float speciesBaseSpeed(Species sp);

struct Mob {
    Species species = Species::Sheep;
    Vec3 pos;                 // 脚底
    float yaw = 0;
    float phase = 0;          // 走路动画相位
    float timer = 0;          // 转向倒计时
    float speed = 1.6f;
    float cryTimer = 3.0f;    // 叫声倒计时
    unsigned seed = 1;
    int health = 10;
    float flee = 0.0f;        // 受击后逃跑倒计时
    Vec3 fleeFrom;

    Mob() = default;
    Mob(Vec3 p, float y, unsigned s, Species sp = Species::Sheep)
        : species(sp), pos(p), yaw(y), seed(s) {
        timer = 1.0f + (float)(s % 3);
        cryTimer = 2.0f + (float)(s % 5);
        speed = speciesBaseSpeed(sp);
    }

    void update(float dt, const World& w, float speedScale = 1.0f, float spawnScale = 1.0f);
};

// 返回 7 个独立动画部件：0 躯干 1 头 2 前左腿 3 前右腿 4 后左腿 5 后右腿 6 尾/翅
std::vector<ModelPart> buildMobParts(Species sp);
// 兼容旧接口：合并版（羊）
MeshData buildMobModel();
// 按地形与群系自然生成多种生物
std::vector<Mob> spawnMobs(const World& w, unsigned seed,
                           const std::map<std::string, float>& spawnWeights = {},
                           int maxCount = 16);
