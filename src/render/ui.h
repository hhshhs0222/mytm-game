// 基岩版风格 UI 控件库：描边按钮 / 分段选择 / 方块开关 / 列表行 / 像素图标
#pragma once
#include "render/renderer.h"
#include <string>
#include <vector>

namespace mytm {

struct Color {
    float r, g, b;
};

namespace Bk {
// 基岩版经典中性灰 + 草绿配色
extern const Color Border;
extern const Color Panel;
extern const Color PanelDark;
extern const Color Sidebar;
extern const Color Section;
extern const Color Header;
extern const Color Btn;
extern const Color BtnHover;
extern const Color Green;
extern const Color GreenHover;
extern const Color GreenDark;
extern const Color White;
extern const Color DarkText;
extern const Color Muted;
extern const Color Divider;
extern const Color Red;
extern const Color Gold;

void rect(Renderer& r, float x, float y, float w, float h, Color c, float a = 1.0f);
void box(Renderer& r, float x, float y, float w, float h, Color fill, Color border, float a = 1.0f);
void text(Renderer& r, float x, float y, float s, const std::string& t, Color c);
void textC(Renderer& r, float cx, float y, float s, const std::string& t, Color c);
void textShadow(Renderer& r, float x, float y, float s, const std::string& t, Color c);
void textCShadow(Renderer& r, float cx, float y, float s, const std::string& t, Color c);
float textW(const std::string& t, float s);

// 顶部浅灰标题条（带可选返回箭头）
void titleBar(Renderer& r, float x, float y, float w, const std::string& title, bool back = true);

// 基岩版立体按钮：type 0 浅灰 1 草绿 2 深灰 3 红
void button(Renderer& r, float x, float y, float w, float h, const std::string& label,
            int type = 0, bool active = false, bool enabled = true, float scale = 2.6f);

// 左侧一排一排的导航小按钮
void tabButton(Renderer& r, float x, float y, float w, float h, int icon,
               const std::string& label, bool selected, bool enabled = true);

// 一行分段选择按钮，返回选中索引对应的矩形（便于点击）
std::vector<float> segmented(Renderer& r, float x, float y, float w, float h,
                             const std::vector<std::string>& labels, int active,
                             bool enabled = true);

// 方块开关（右侧），返回开关矩形
void toggle(Renderer& r, float x, float y, float w, float h, bool on, bool enabled = true);

// 分组标题条
void section(Renderer& r, float x, float y, float w, const std::string& title);

// 设置行：左标签 + 灰字说明，右侧留给控件
void settingRow(Renderer& r, float x, float y, float w, const std::string& label,
                const std::string& desc, bool enabled = true);

// 输入框
void textField(Renderer& r, float x, float y, float w, float h, const std::string& label,
               const std::string& value, bool focused, bool enabled = true);

// 模组/加载器列表行：勾选框 + 名称 + 类型徽章 + 介绍
void listRow(Renderer& r, float x, float y, float w, float h, bool checked,
             const std::string& name, const std::string& badge, const std::string& desc,
             bool selected, bool enabled = true);

// 像素图标：0 草方块 1 箱子 2 齿轮 3 烧瓶 4 剑 5 模组 6 加载器 7 地球
//            8 皮肤 9 书 10 电源 11 眼睛 12 麦克风 13 聊天 14 勾选 15 锁
void icon(Renderer& r, float x, float y, float sz, int kind, Color tint = {0.97f, 0.97f, 0.97f});

// 简易矩形命中测试
bool hit(float mx, float my, float x, float y, float w, float h);

}  // namespace Bk
}  // namespace mytm
