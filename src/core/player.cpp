#include "core/player.h"
#include "core/world.h"
#include "core/block.h"
#include <algorithm>
#include <cmath>

void Player::applyLook(const InputState& in) {
    const float sens = 0.0025f;
    yaw += in.lookDX * sens;
    pitch -= in.lookDY * sens;
    const float lim = 1.55f;
    if (pitch > lim) pitch = lim;
    if (pitch < -lim) pitch = -lim;
}

bool Player::collides(const World& w, const Vec3& p) const {
    float minX = p.x - HALF_W, maxX = p.x + HALF_W;
    float minY = p.y, maxY = p.y + HEIGHT;
    float minZ = p.z - HALF_W, maxZ = p.z + HALF_W;
    int x0 = (int)std::floor(minX), x1 = (int)std::floor(maxX - 1e-4f);
    int y0 = (int)std::floor(minY), y1 = (int)std::floor(maxY - 1e-4f);
    int z0 = (int)std::floor(minZ), z1 = (int)std::floor(maxZ - 1e-4f);
    for (int y = y0; y <= y1; ++y)
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x)
                if (isSolid(w.getBlock(x, y, z))) return true;
    return false;
}

void Player::update(const InputState& in, const World& w, float dt) {
    if (dt <= 0) return;
    if (dt > 0.1f) dt = 0.1f;
    applyLook(in);
    wasOnGround = onGround;
    justLanded = false;
    justJumped = false;
    hurt = false;

    float sy = std::sin(yaw), cy = std::cos(yaw);
    Vec3 fwd(sy, 0, -cy), right(cy, 0, sy);
    Vec3 wish = fwd * in.moveZ + right * in.moveX;
    float wl = length(wish);
    if (wl > 1.0f) wish = wish * (1.0f / wl);
    float spd = WALK_SPEED * speedScale * (in.sneak && mode == mytm::GameMode::Survival ? 0.55f : 1.0f);
    vel.x = wish.x * spd;
    vel.z = wish.z * spd;

    bool creative = (mode == mytm::GameMode::Creative) || cheatFly;
    if (creative) {
        // 创造模式：空中自由飞行（空格上升，Shift 下降），无重力与跌落伤害
        flying = true;
        vel.y = in.jump ? 6.8f : (in.sneak ? -6.8f : 0.0f);
        if (in.jump) justJumped = true;
    } else {
        flying = false;
        vel.y += gravity * dt;
        if (in.jump && onGround) {
            vel.y = jumpVel;
            onGround = false;
            justJumped = true;
            fallPeak_ = pos.y;
        }
        if (!onGround && pos.y > fallPeak_) fallPeak_ = pos.y;
    }

    // X
    float step = vel.x * dt;
    pos.x += step;
    if (collides(w, pos)) { pos.x -= step; vel.x = 0; }
    // Z
    step = vel.z * dt;
    pos.z += step;
    if (collides(w, pos)) { pos.z -= step; vel.z = 0; }
    // Y
    onGround = false;
    step = vel.y * dt;
    float oldY = pos.y;
    pos.y += step;
    if (collides(w, pos)) {
        if (step < 0 && !creative) {
            pos.y = std::floor(pos.y) + 1.0f;
            if (collides(w, pos)) pos.y = oldY + 0.001f;
            onGround = true;
            if (!wasOnGround) {
                justLanded = true;
                float drop = fallPeak_ - pos.y;
                if (drop > 4.5f) {
                    health -= std::max(1, (int)(drop - 4.0f) * 2);
                    hurt = true;
                }
                fallPeak_ = pos.y;
            }
        } else if (step > 0) {
            pos.y = oldY;
        }
        vel.y = 0;
    } else if (creative && in.sneak && wasOnGround && pos.y <= oldY) {
        onGround = true;
    }
    if (creative && wasOnGround && !in.jump && !in.sneak) onGround = true;

    // 步态与骨骼动画状态
    float hsp = std::sqrt(vel.x * vel.x + vel.z * vel.z);
    bool sprint = speedScale > 1.2f && hsp > 0.4f;
    float targetSprint = sprint ? 1.0f : 0.0f;
    sprintBlend += (targetSprint - sprintBlend) * std::min(1.0f, dt * 8.0f);
    walkCycle += hsp * dt * (sprint ? 2.65f : 2.15f);
    float target = (hsp > 0.45f && (onGround || creative)) ? 1.0f : 0.0f;
    walkBlend += (target - walkBlend) * std::min(1.0f, dt * 9.0f);
    breath += dt * 2.4f;
    bob = std::sin(walkCycle * 2.0f) * 0.035f * walkBlend;
    landDip = std::max(0.0f, landDip - dt * 1.8f);
    if (justLanded) landDip = 0.14f;
}

std::vector<AnimPose> Player::pose() const {
    std::vector<AnimPose> out(12);
    float amp = walkBlend * walkAmpScale * (1.0f + sprintBlend * 0.25f);
    float stride = std::sin(walkCycle) * 0.85f * amp;
    float kneeR = std::max(0.0f, -std::sin(walkCycle - 0.55f)) * 0.90f * amp;
    float kneeL = std::max(0.0f, -std::sin(walkCycle + PI - 0.55f)) * 0.90f * amp;
    float armSwing = stride * 0.78f;

    // 0 右大腿, 1 右小腿
    out[0].rx = stride;
    out[1].rx = kneeR;
    // 2 左大腿, 3 左小腿
    out[2].rx = -stride;
    out[3].rx = kneeL;
    // 4 身体：左右倾 + 冲刺前倾 + 落地缓冲
    out[4].rz = std::sin(walkCycle) * 0.045f * amp;
    out[4].rx = -0.09f * sprintBlend - landDip * 0.7f;
    // 5 右上臂, 6 右前臂
    out[5].rx = -armSwing;
    out[6].rx = -0.16f - std::max(0.0f, std::sin(walkCycle)) * 0.32f * amp;
    // 7 左上臂, 8 左前臂
    out[7].rx = armSwing;
    out[8].rx = -0.16f - std::max(0.0f, -std::sin(walkCycle)) * 0.32f * amp;
    // 9 头：反向微转 + 呼吸起伏 + 步频轻点
    out[9].rx = -0.02f + std::sin(breath) * 0.014f + std::sin(walkCycle * 2.0f) * 0.02f * amp + landDip * 0.4f;
    out[9].ry = std::sin(walkCycle) * 0.055f * amp;
    // 10, 11 肩饰随上臂轻动
    out[10].rx = out[5].rx * 0.35f;
    out[11].rx = out[7].rx * 0.35f;

    // 跳跃 / 滞空姿态：收腿、抬臂
    if (!onGround && mode != mytm::GameMode::Creative && vel.y > 0.3f) {
        out[0].rx -= 0.35f; out[1].rx += 0.70f;
        out[2].rx -= 0.35f; out[3].rx += 0.70f;
        out[5].rx -= 0.45f; out[7].rx -= 0.45f;
    }
    return out;
}
