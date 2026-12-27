// 玩家：生存 / 创造模式物理 + 12 部件骨骼姿态（屈膝摆臂、起伏、呼吸）
#pragma once
#include "core/math.h"
#include "core/save.h"

class World;

struct AnimPose {
    float rx = 0.0f, ry = 0.0f, rz = 0.0f;   // 绕局部 X/Y/Z 轴旋转（弧度）
};

struct InputState {
    float moveX = 0, moveZ = 0;    // -1..1，moveZ 向前为正
    bool jump = false;
    bool sneak = false;            // 创造模式下降 / 潜行
    float lookDX = 0, lookDY = 0;  // 鼠标/触摸增量（像素）
};

class Player {
public:
    Vec3 pos;      // 脚底中心
    Vec3 vel;
    float yaw = 0, pitch = 0;   // 弧度
    bool onGround = false;
    bool wasOnGround = false;
    bool justLanded = false;
    bool justJumped = false;
    bool hurt = false;
    bool flying = false;
    int health = 20;
    float speedScale = 1.0f;   // 冲刺倍率（由模组可调）
    float walkAmpScale = 1.0f; // 步幅倍率（FD 模组）
    float jumpVel = 8.4f;      // FD 模组可调
    float gravity = -26.0f;    // FD 模组可调
    mytm::GameMode mode = mytm::GameMode::Survival;
    bool cheatFly = false;   // 作弊：生存模式也可飞行

    // 步态状态
    float walkCycle = 0.0f;
    float walkBlend = 0.0f;
    float breath = 0.0f;
    float bob = 0.0f;
    float landDip = 0.0f;
    float sprintBlend = 0.0f;

    static constexpr float HALF_W = 0.3f;
    static constexpr float HEIGHT = 1.8f;
    static constexpr float EYE = 1.62f;
    static constexpr float WALK_SPEED = 4.3f;

    void update(const InputState& in, const World& w, float dt);
    Vec3 eyePos() const { return Vec3(pos.x, pos.y + EYE + bob, pos.z); }
    std::vector<AnimPose> pose() const;   // 12 部件姿态
private:
    float fallPeak_ = 0.0f;
    bool collides(const World& w, const Vec3& p) const;
    void applyLook(const InputState& in);
};
