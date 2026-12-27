// 第一人称相机
#pragma once
#include "core/math.h"

struct Camera {
    Vec3 eye;
    float yaw = 0, pitch = 0;         // 弧度
    float fovY = 70.0f * PI / 180.0f; // 垂直视场

    Vec3 forward() const {
        float cy = std::cos(yaw), sy = std::sin(yaw);
        float cp = std::cos(pitch), sp = std::sin(pitch);
        return Vec3(sy * cp, sp, -cy * cp);
    }
    Vec3 right() const { return Vec3(std::cos(yaw), 0, std::sin(yaw)); }
    Mat4 viewMatrix() const { return Mat4::lookAt(eye, eye + forward(), Vec3(0, 1, 0)); }
    Mat4 projMatrix(float aspect) const { return Mat4::perspective(fovY, aspect, 0.1f, 300.0f); }
};
