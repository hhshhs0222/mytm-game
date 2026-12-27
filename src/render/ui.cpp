// 基岩版风格 UI 控件库实现
#include "render/ui.h"
#include <algorithm>
#include <cmath>

namespace mytm {
namespace Bk {

const Color Border    = {0.04f, 0.04f, 0.04f};
const Color Panel     = {0.25f, 0.25f, 0.25f};
const Color PanelDark = {0.19f, 0.19f, 0.19f};
const Color Sidebar   = {0.17f, 0.17f, 0.17f};
const Color Section   = {0.31f, 0.31f, 0.31f};
const Color Header    = {0.84f, 0.84f, 0.84f};
const Color Btn       = {0.80f, 0.80f, 0.80f};
const Color BtnHover  = {0.92f, 0.92f, 0.92f};
const Color Green     = {0.24f, 0.62f, 0.17f};
const Color GreenHover= {0.30f, 0.73f, 0.21f};
const Color GreenDark = {0.15f, 0.40f, 0.10f};
const Color White     = {0.98f, 0.98f, 0.98f};
const Color DarkText  = {0.08f, 0.08f, 0.08f};
const Color Muted     = {0.70f, 0.70f, 0.70f};
const Color Divider   = {0.10f, 0.10f, 0.10f};
const Color Red       = {0.72f, 0.18f, 0.16f};
const Color Gold      = {0.96f, 0.80f, 0.30f};

void rect(Renderer& r, float x, float y, float w, float h, Color c, float a) {
    r.uiRect(x, y, w, h, c.r, c.g, c.b, a);
}
void box(Renderer& r, float x, float y, float w, float h, Color fill, Color border, float a) {
    rect(r, x, y, w, h, border, a);
    rect(r, x + 2, y + 2, w - 4, h - 4, fill, a);
}
float textW(const std::string& t, float s) {
    float w = 0;
    for (size_t i = 0; i < t.size();) {
        unsigned char c = (unsigned char)t[i];
        if (c < 0x80) { w += 6.0f * s; ++i; }
        else {
            w += 17.0f * std::max(1.0f, s * 7.0f / 16.0f);
            i += (c & 0xE0) == 0xC0 ? 2 : ((c & 0xF0) == 0xE0 ? 3 : 4);
        }
    }
    return w;
}
void text(Renderer& r, float x, float y, float s, const std::string& t, Color c) {
    r.uiText(x, y, s, t.c_str(), c.r, c.g, c.b);
}
void textC(Renderer& r, float cx, float y, float s, const std::string& t, Color c) {
    r.uiText(cx - textW(t, s) * 0.5f, y, s, t.c_str(), c.r, c.g, c.b);
}
void textShadow(Renderer& r, float x, float y, float s, const std::string& t, Color c) {
    text(r, x + 1.0f, y + 1.0f, s, t, Border);
    text(r, x, y, s, t, c);
}
void textCShadow(Renderer& r, float cx, float y, float s, const std::string& t, Color c) {
    textShadow(r, cx - textW(t, s) * 0.5f, y, s, t, c);
}

void titleBar(Renderer& r, float x, float y, float w, const std::string& title, bool back) {
    rect(r, x, y, w, 56, Border);
    rect(r, x + 2, y + 2, w - 4, 50, Header);
    rect(r, x + 2, y + 52, w - 4, 2, {0.60f, 0.60f, 0.60f});
    textCShadow(r, x + w * 0.5f, y + 15, 3.6f, title, DarkText);
    if (back) {
        box(r, x + 12, y + 10, 44, 34, Btn, Border);
        rect(r, x + 26, y + 24, 16, 3, DarkText);
        rect(r, x + 24, y + 26, 4, 3, DarkText);
        rect(r, x + 24, y + 21, 4, 3, DarkText);
        // 小箭头
        rect(r, x + 24, y + 25, 3, 5, DarkText);
        rect(r, x + 27, y + 23, 3, 3, DarkText);
        rect(r, x + 27, y + 29, 3, 3, DarkText);
    }
}

void button(Renderer& r, float x, float y, float w, float h, const std::string& label,
            int type, bool active, bool enabled, float scale) {
    Color fill = type == 1 ? (active ? GreenHover : Green)
               : type == 2 ? Panel
               : type == 3 ? Red
               : (active ? BtnHover : Btn);
    if (type == 0 && active) fill = BtnHover;
    Color bevel = type == 1 ? GreenDark
                : type == 2 ? Divider
                : type == 3 ? Color{0.40f, 0.09f, 0.08f}
                : Color{0.55f, 0.55f, 0.55f};
    if (!enabled) { fill = {0.42f, 0.42f, 0.42f}; bevel = {0.30f, 0.30f, 0.30f}; }
    rect(r, x, y, w, h, Border);
    rect(r, x + 2, y + 2, w - 4, h - 4, fill);
    // 顶部与左侧高光
    rect(r, x + 2, y + 2, w - 4, 2, {0.95f, 0.95f, 0.95f}, enabled ? 0.40f : 0.12f);
    rect(r, x + 2, y + 2, 2, h - 4, {0.95f, 0.95f, 0.95f}, enabled ? 0.30f : 0.10f);
    // 底部与右侧立体边
    rect(r, x + 2, y + h - 5, w - 4, 3, bevel);
    rect(r, x + w - 5, y + 2, 3, h - 4, bevel);
    if (active) {
        rect(r, x, y, 5, h, Green);
        rect(r, x + 6, y + h - 8, w - 12, 2, White, 0.90f);
    }
    Color tc = (type == 0 || type == 1 || type == 3 || !enabled) ? White : White;
    float tw = textW(label, scale);
    float tx = x + (w - tw) * 0.5f;
    float ty = y + (h - 7.0f * scale) * 0.5f;
    textShadow(r, tx, ty, scale, label, tc);
}

void tabButton(Renderer& r, float x, float y, float w, float h, int ic,
               const std::string& label, bool selected, bool enabled) {
    if (selected) {
        rect(r, x, y, w, h, {0.26f, 0.26f, 0.26f});
        rect(r, x, y, 5, h, Green);
        rect(r, x + w - 2, y, 2, h, Divider);
    } else {
        rect(r, x, y, w, h, Sidebar);
        rect(r, x, y + h - 2, w, 2, Divider);
    }
    Color tc = !enabled ? Color{0.48f, 0.48f, 0.48f}
             : selected ? GreenHover : White;
    icon(r, x + 16, y + (h - 22) * 0.5f, 22, ic,
         selected ? GreenHover : Color{0.80f, 0.80f, 0.80f});
    text(r, x + 50, y + (h - 7.0f * 2.3f) * 0.5f, 2.3f, label, tc);
}

std::vector<float> segmented(Renderer& r, float x, float y, float w, float h,
                             const std::vector<std::string>& labels, int active,
                             bool enabled) {
    std::vector<float> boxes;
    int n = (int)labels.size();
    if (n <= 0) return boxes;
    float gap = 4, bw = (w - gap * (n - 1)) / n;
    for (int i = 0; i < n; ++i) {
        float bx = x + i * (bw + gap);
        bool on = i == active && enabled;
        rect(r, bx, y, bw, h, Border);
        Color fill = !enabled ? Color{0.40f, 0.40f, 0.40f}
                   : on ? Green : Btn;
        rect(r, bx + 2, y + 2, bw - 4, h - 4, fill);
        rect(r, bx + 2, y + 2, bw - 4, 2, White, enabled ? 0.30f : 0.10f);
        rect(r, bx + 2, y + h - 4, bw - 4, 2, on ? GreenDark : Color{0.55f, 0.55f, 0.55f});
        if (on) rect(r, bx + 6, y + h - 6, bw - 12, 3, White);
        textCShadow(r, bx + bw * 0.5f, y + (h - 7.0f * 2.1f) * 0.5f,
                    2.1f, labels[i], White);
        boxes.push_back(bx);
        boxes.push_back(y);
        boxes.push_back(bw);
        boxes.push_back(h);
    }
    return boxes;
}

void toggle(Renderer& r, float x, float y, float w, float h, bool on, bool enabled) {
    rect(r, x, y, w, h, Border);
    rect(r, x + 2, y + 2, w - 4, h - 4, enabled ? (on ? Green : Color{0.42f, 0.42f, 0.42f})
                                               : Color{0.34f, 0.34f, 0.34f});
    float sz = h - 8;
    float tx = on ? (x + w - sz - 4) : (x + 4);
    rect(r, tx, y + 4, sz, sz, enabled ? White : Color{0.62f, 0.62f, 0.62f});
    rect(r, tx + 2, y + 6, sz - 4, sz - 4, enabled ? Color{0.88f, 0.88f, 0.88f} : Color{0.55f, 0.55f, 0.55f});
    rect(r, tx + 3, y + 7, sz - 6, 2, White);
}

void section(Renderer& r, float x, float y, float w, const std::string& title) {
    rect(r, x, y, w, 34, Section);
    rect(r, x, y, w, 2, {0.45f, 0.45f, 0.45f});
    rect(r, x, y + 32, w, 2, Divider);
    text(r, x + 14, y + 9, 2.0f, title, White);
}

void settingRow(Renderer& r, float x, float y, float w, const std::string& label,
                const std::string& desc, bool enabled) {
    Color lc = enabled ? White : Color{0.50f, 0.50f, 0.50f};
    Color dc = enabled ? Muted : Color{0.40f, 0.40f, 0.40f};
    text(r, x + 14, y + 6, 2.2f, label, lc);
    if (!desc.empty()) text(r, x + 14, y + 28, 1.6f, desc, dc);
    rect(r, x + 8, y + 52, w - 16, 1, Divider, 0.65f);
}

void textField(Renderer& r, float x, float y, float w, float h, const std::string& label,
               const std::string& value, bool focused, bool enabled) {
    text(r, x, y + 6, 2.2f, label, enabled ? White : Muted);
    float fx = x + 200;
    float fw = w - 200;
    box(r, fx, y, fw, h, enabled ? Color{0.10f, 0.10f, 0.10f} : Color{0.25f, 0.25f, 0.25f},
        focused ? Green : Border);
    if (focused) box(r, fx - 2, y - 2, fw + 4, h + 4, {0.10f, 0.10f, 0.10f}, Green);
    std::string v = value;
    if (focused) v += "_";
    text(r, fx + 10, y + (h - 7.0f * 2.1f) * 0.5f, 2.1f, v, enabled ? White : Muted);
}

void listRow(Renderer& r, float x, float y, float w, float h, bool checked,
             const std::string& name, const std::string& badge, const std::string& desc,
             bool selected, bool enabled) {
    if (selected) {
        rect(r, x, y, w, h, {0.32f, 0.32f, 0.32f});
        rect(r, x, y, 4, h, Green);
    } else {
        rect(r, x, y, w, h, PanelDark);
    }
    // 勾选方块
    box(r, x + 14, y + (h - 22) * 0.5f, 22, 22,
        checked && enabled ? Green : Color{0.12f, 0.12f, 0.12f}, Border);
    if (checked && enabled) {
        rect(r, x + 19, y + (h - 22) * 0.5f + 10, 4, 7, White);
        rect(r, x + 23, y + (h - 22) * 0.5f + 13, 4, 4, White);
        rect(r, x + 27, y + (h - 22) * 0.5f + 6, 4, 7, White);
    }
    Color nc = !enabled ? Color{0.48f, 0.48f, 0.48f} : selected ? White : Color{0.93f, 0.93f, 0.93f};
    text(r, x + 48, y + 7, 2.1f, name, nc);
    if (!badge.empty()) {
        float bx = x + 48 + textW(name, 2.1f) + 12;
        box(r, bx, y + 7, 18 + textW(badge, 1.5f), 18,
            badge.find("FD") != std::string::npos ? Color{0.22f, 0.42f, 0.68f} : Color{0.56f, 0.34f, 0.68f}, Border);
        text(r, bx + 8, y + 10, 1.5f, badge, White);
    }
    if (!desc.empty()) text(r, x + 48, y + 29, 1.6f, desc, enabled ? Muted : Color{0.40f, 0.40f, 0.40f});
    rect(r, x + 8, y + h - 1, w - 16, 1, Divider, 0.7f);
}

// 12x12 像素图标：. 透明 a 主色 b 暗色 c 亮色 d 强调色
struct IconDef {
    const char* rows[12];
    Color a, b, c, d;
};

static const IconDef ICONS[16] = {
    // 0 草方块
    {{
        "............",
        ".cccccccccc.",
        ".ccacccaccc.",
        ".cacccccacc.",
        ".cccccccccc.",
        ".bbbbbbbbbb.",
        ".bdbbbbbbdb.",
        ".bbbbbbbbbb.",
        ".bbbbdbbbbb.",
        ".bbbbbbbbbb.",
        ".bdbbbbbbdb.",
        "............",
    }, {0.30f,0.66f,0.20f},{0.48f,0.34f,0.22f},{0.44f,0.80f,0.28f},{0.34f,0.23f,0.15f}},
    // 1 箱子
    {{
        "............",
        "..dddddddd..",
        ".dccccccccd.",
        ".cbbbbbbbbc.",
        ".cbaaaaaabc.",
        ".cbbbbbbbbc.",
        ".cbbbadabbc.",
        ".cbbbadabbc.",
        ".cbbbbbbbbc.",
        ".cbbbbbbbbc.",
        ".dddddddddd.",
        "............",
    }, {0.62f,0.42f,0.22f},{0.42f,0.27f,0.14f},{0.78f,0.56f,0.30f},{0.95f,0.80f,0.28f}},
    // 2 齿轮
    {{
        ".....aa.....",
        "..a..aa..a..",
        ".aaa.aa.aaa.",
        "..aaaaaaaa..",
        "....abba....",
        "aaab.bb.baaa",
        "aaab.bb.baaa",
        "....abba....",
        "..aaaaaaaa..",
        ".aaa.aa.aaa.",
        "..a..aa..a..",
        ".....aa.....",
    }, {0.78f,0.78f,0.78f},{0.25f,0.25f,0.25f},{0.95f,0.95f,0.95f},{0.95f,0.80f,0.30f}},
    // 3 实验烧瓶
    {{
        "....cccc....",
        ".....aa.....",
        ".....aa.....",
        ".....aa.....",
        "....aaaa....",
        "...a.aa.a...",
        "..a.aaaa.a..",
        ".a.aaaaaa.a.",
        ".a.bbbbbb.a.",
        "..bbbbbbbb..",
        "...bbbbbb...",
        "............",
    }, {0.70f,0.92f,0.98f},{0.34f,0.78f,0.92f},{0.95f,0.95f,0.95f},{0.86f,0.32f,0.82f}},
    // 4 剑
    {{
        ".........cc.",
        "........ccc.",
        ".......ccc..",
        "......ccc...",
        ".....ccc....",
        "....ccc.....",
        "...ccc......",
        ".bbcc.......",
        "..bb........",
        ".aab........",
        ".aa.........",
        "............",
    }, {0.52f,0.34f,0.20f},{0.92f,0.78f,0.30f},{0.92f,0.94f,0.96f},{0.92f,0.78f,0.30f}},
    // 5 模组包裹
    {{
        "..aaaaaaaa..",
        ".aabbbbbbaa.",
        ".abccccccba.",
        ".abcddddcba.",
        ".abcdccdcba.",
        ".abcdccdcba.",
        ".abcddddcba.",
        ".abccccccba.",
        ".aabbbbbbaa.",
        "..aaaaaaaa..",
        "............",
        "............",
    }, {0.46f,0.52f,0.92f},{0.30f,0.34f,0.68f},{0.72f,0.78f,1.00f},{0.96f,0.80f,0.30f}},
    // 6 加载器芯片
    {{
        "...a....a...",
        "...a....a...",
        ".aaaaaaaaaa.",
        ".aabbbbbbaa.",
        ".abccccccba.",
        "a.abccccba.a",
        "a.abccccba.a",
        ".abccccccba.",
        ".aabbbbbbaa.",
        ".aaaaaaaaaa.",
        "...a....a...",
        "...a....a...",
    }, {0.85f,0.55f,0.25f},{0.25f,0.25f,0.28f},{0.45f,0.85f,0.52f},{0.95f,0.80f,0.30f}},
    // 7 地球（联机）
    {{
        "...cccccc...",
        ".ccaaaaaacc.",
        ".caaaaaaaacc",
        "caabaaabaaac",
        "caabaaabaaac",
        "caaaaaaaaaac",
        "caaaabbaaaac",
        "ccaaaaaaaac.",
        ".ccaaaaaaac.",
        "..ccaaaccc..",
        "...cccccc...",
        "............",
    }, {0.20f,0.50f,0.82f},{0.32f,0.72f,0.32f},{0.48f,0.76f,0.98f},{0.95f,0.80f,0.30f}},
    // 8 皮肤/人物
    {{
        "....aaaa....",
        "...aaaaaa...",
        "..aaaaaada..",
        "..aabaaaba..",
        "..aaaaaaaa..",
        "...aa.aa....",
        "..cccccccc..",
        ".cccaaaaccc.",
        ".cccaaaaccc.",
        "...caaaac...",
        "...bb..bb...",
        "............",
    }, {0.92f,0.72f,0.56f},{0.34f,0.24f,0.20f},{0.28f,0.48f,0.84f},{0.20f,0.16f,0.16f}},
    // 9 书
    {{
        "............",
        ".dddddddddd.",
        ".dccccccccd.",
        ".dcaaaaaaad.",
        ".dccccccccd.",
        ".dcaaaaaaad.",
        ".dccccccccd.",
        ".dcaaaaaaad.",
        ".dccccccccd.",
        ".dddddddddd.",
        "............",
        "............",
    }, {0.78f,0.72f,0.58f},{0.52f,0.42f,0.30f},{0.95f,0.92f,0.82f},{0.62f,0.40f,0.24f}},
    // 10 电源
    {{
        ".....aa.....",
        "....aaaa....",
        "...aa..aa...",
        "..aa....aa..",
        ".aa......aa.",
        ".aa......aa.",
        ".aa......aa.",
        "..aa....aa..",
        "...aa..aa...",
        "....aaaa....",
        ".....aa.....",
        "............",
    }, {0.86f,0.86f,0.86f},{0.4f,0.4f,0.4f},{1,1,1},{0.86f,0.24f,0.20f}},
    // 11 眼睛（视角）
    {{
        "............",
        "...cccccc...",
        ".ccaaaaaac..",
        "caaabbbbaaac",
        "caabbccbbaac",
        "caabbccbbaac",
        "caaabbbbaaac",
        ".ccaaaaaac..",
        "...cccccc...",
        "............",
        "............",
        "............",
    }, {0.92f,0.92f,0.92f},{0.20f,0.20f,0.24f},{0.40f,0.40f,0.44f},{0.30f,0.70f,0.95f}},
    // 12 麦克风
    {{
        "....aaaa....",
        "...abbbba...",
        "...abbbba...",
        "...abbbba...",
        "...abbbba...",
        "....aaaa....",
        ".....aa.....",
        "...aaaaaa...",
        "..aa....aa..",
        "............",
        "............",
        "............",
    }, {0.82f,0.82f,0.86f},{0.42f,0.42f,0.48f},{0.95f,0.95f,0.95f},{0.88f,0.28f,0.28f}},
    // 13 聊天
    {{
        ".aaaaaaaaaa.",
        ".abbbbbbbba.",
        ".abaaaaaaaba",
        ".abaaaaaaaba",
        ".abaaaaaaaba",
        ".abbbbbbbba.",
        ".aaaaaaaaaa.",
        "...aaaa.....",
        "..aa..aa....",
        "............",
        "............",
        "............",
    }, {0.90f,0.90f,0.90f},{0.20f,0.20f,0.24f},{0.36f,0.36f,0.40f},{0.95f,0.80f,0.30f}},
    // 14 勾选
    {{
        "............",
        ".........cc.",
        "........ccc.",
        ".......ccc..",
        "cc....ccc...",
        ".ccc.ccc....",
        "..ccccc.....",
        "...ccc......",
        "....c.......",
        "............",
        "............",
        "............",
    }, {0.24f,0.62f,0.17f},{0.15f,0.40f,0.10f},{0.95f,1.00f,0.92f},{1,1,1}},
    // 15 锁
    {{
        "............",
        "...aaaaaa...",
        "..aa....aa..",
        "..aa....aa..",
        "..aabbbbaa..",
        ".aaabbbbaaa.",
        ".aaaddddaaa.",
        ".aaaddddaaa.",
        ".aaabbbbaaa.",
        ".aaaaaaaaaa.",
        "............",
        "............",
    }, {0.78f,0.78f,0.80f},{0.42f,0.42f,0.46f},{0.94f,0.94f,0.94f},{0.94f,0.78f,0.28f}},
};

void icon(Renderer& r, float x, float y, float sz, int kind, Color tint) {
    if (kind < 0 || kind >= 16) return;
    const IconDef& d = ICONS[kind];
    float px = sz / 12.0f;
    Color pal[4] = {tint,
                    {tint.r * 0.62f, tint.g * 0.62f, tint.b * 0.62f},
                    {std::min(1.0f, tint.r * 1.18f + 0.08f),
                     std::min(1.0f, tint.g * 1.18f + 0.08f),
                     std::min(1.0f, tint.b * 1.18f + 0.08f)},
                    d.d};
    for (int row = 0; row < 12; ++row)
        for (int col = 0; col < 12; ++col) {
            char ch = d.rows[row][col];
            if (ch == '.') continue;
            int idx = ch == 'a' ? 0 : ch == 'b' ? 1 : ch == 'c' ? 2 : 3;
            Color c = pal[idx];
            // 草方块与箱子等保留自带配色
            if (kind == 0 || kind == 1 || kind == 3 || kind == 5 || kind == 6 ||
                kind == 7 || kind == 8 || kind == 9) {
                c = idx == 0 ? d.a : idx == 1 ? d.b : idx == 2 ? d.c : d.d;
            }
            rect(r, x + col * px, y + row * px, px + 0.35f, px + 0.35f, c);
        }
}

bool hit(float mx, float my, float x, float y, float w, float h) {
    return mx >= x && mx <= x + w && my >= y && my <= y + h;
}

}  // namespace Bk
}  // namespace mytm
