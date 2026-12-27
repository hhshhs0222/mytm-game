# MyTM — 自研体素引擎（类《我的世界》）

MOUSTACHE 工作室 · v0.7

纯 C++17 自研体素引擎，五端适配：**Windows / macOS / Linux / Android / iOS**。
桌面三端共用 GLFW + OpenGL 3.3 core，手机两端共用 GLES 3.0 + 触摸输入；桌面与移动端共用同一套玩法核心（`gameplay.h` / 生物 / 世界 / 存档规则），界面与触控各自适配。

---

## v0.7 新功能总览

| 模块 | 说明 |
| --- | --- |
| **基岩版风启动加载条** | 启动先进入加载画面：深色渐变背景 + 立体像素 `MYTM` 标题 + `MOUSTACHE STUDIO`、8 点旋转加载点与「正在加载…」、白框深槽白色进度条 + 百分比 + 当前阶段文字、顶部轮换「加载提示」、底部版权条。桌面端与移动端都在**真实分步加载**（图集/生物贴图/皮肤/玩家模型/生物模型/世界/存档/主界面）时推进进度，而非假动画 |
| **画质四档与天空细节** | 「流畅 / 均衡 / 精细 / 极致」：渲染距离与雾距（16/20/24/28 ~ 52/68/86/105）、天空条带数量、晨昏暖光、方块太阳与月亮、夜晚 48 颗闪烁星星、9 朵方块飘动云、全景调色，设置页与创建世界页都可切换 |
| **通用背包与合成栏** | `Inventory` 37 格（10 快捷栏 + 27 背包）：`E` 打开「背包与合成」，点格拿起/放下/合并/交换，9 条配方（木板 / 木棍 / 工作台 / 木剑镐斧 / 石剑镐斧），背包内容写入存档 `inventory=` 并随存档恢复 |
| **工作台方块** | 4 块木板即可自行合成工作台（无需工作台），放置后靠近 4.5 格或右键工作台即可解锁工具与武器配方；工作台自带贴图与中文名 |
| **工具与整棵砍树** | 木棍、木剑/木镐/木斧、石剑/石镐/石斧各有 16×16 像素图标与效果：斧头砍木 ×0.50、镐挖石更快、剑伤害更高（石剑 > 木剑 > 徒手）；**徒手也能砍树**，命中原木后沿 6 邻接把整棵连通树干一起砍倒（上限 48 块）并全部入包 |
| **自定义皮肤（醒目入口）** | 主菜单「自定义皮肤（导入）」按钮带金色 `NEW` 角标：左侧皮肤列表（缩略图）、右侧实时 3D 预览（可旋转视角的展示台）、「系统文件选择导入 64×64 PNG（`I`）/ 从目录选择（`O`）/ 恢复默认 / 换下一个（`R`）」；导入后复制到 `mytm_data/skins/` 并立即应用，配置写入 `mytm_data/config/player.ini` |
| **移动端同步** | `MobileGame` 同样带加载画面、背包与合成面板、工作台、工具/砍树、皮肤列表循环切换（截图 `m00_loading.png` ~ `m12_menu_after.png` 验证） |
| **v0.6 延续** | 真实 3D 创建预览与存档缩略图、生存玩法（饥饿/回血/经验/死亡清包）、近战与掉落、实验性玩法、基岩版风格全套界面、多方块生物与自然建筑、FHL/FD/FS/`.MY`/`.MH` 模组与加载器、局域网联机与聊天/语音 |

---

## v0.6 历史功能总览（保留）

| 模块 | 说明 |
| --- | --- |
| **真实 3D 创建预览** | 创建世界页左上角不再是静态图：随**种子 / 建筑开关 / 生物开关**实时重建真实的世界、生物与玩家 3D 画面（与进入游戏后的世界一致） |
| **存档真实缩略图** | 进入/创建/退出世界时抓取真实游戏画面存为 `saves/<世界>/thumb.png`，存档列表显示真实缩略图；无缩略图的旧存档自动回退到 3D 预览 |
| **生存玩法补完** | 10 格快捷栏（`1~0` / 滚轮 / 点选）、右键放置消耗物品、采集耗时分级（软质 0.35s / 石木 0.62s / 矿石 0.95s）与采集进度条、草方块掉泥土、`Q` 吃苹果回复饱食度、饥饿过低扣血、饱食较高缓慢回血、死亡清空背包并在出生点重生、经验值（采集与击败生物获得） |
| **近战与掉落** | 左键近战命中 4.5 格内最近生物（生存 4 伤害 / 创造 100 伤害），受击生物逃跑 4 秒并击退；击杀掉落苹果并 +2 经验；新增 6 个程序化音效（攻击 / 生物受伤 / 生物死亡 / 进食 / 拾取 / 空挥） |
| **实验性玩法** | 创建世界「实验性玩法」页：更多生物（目标 16→24 只）、更多自然建筑、语音增益、高开放度加载器；开启后官方 FHL 下模组扩展键同样生效；与作弊项一样写入存档 |
| **半透明 UI 修复** | 渲染器此前从未开启 `GL_BLEND`，所有半透明面板实为不透明；现已正确开启混合（不透明体素绘制时关闭），桌面与移动端的半透明遮罩、提示条、HUD 面板才真正生效 |
| **移动端共享核心** | 新增 `MobileGame`（约 950 行）：主菜单真实 3D 展示台、生存/创造、触控摇杆与视角、采/攻/放/跳/蹲/吃苹果、10 格快捷栏、聊天短语面板、麦克风、暂停菜单、局域网房间、饥饿/生命/经验全部可在 Android / iOS 上运行 |
| **移动端平台壳** | Android：NativeActivity + EGL + GLES3 + OpenSL ES 原生音频 + 软键盘输入 + `android_native_app_glue`；iOS：UIKit + EAGL + GLES3 + AudioQueue 原生音频 + 弹窗输入 + 多点触控；前后台自动暂停，厂商/桌面同一套渲染器 |
| **原生音频直通** | `AudioEngine::setPcmSink()` 允许平台注入原生 PCM 回调（Android OpenSL ES / iOS AudioQueue），移动端程序化音效与麦克风语音不再依赖 ALSA / winmm |
| **模组规则修复** | 修复官方 FD 规则键名与运行期物种名不一致（`mob.sheep.speed` 曾存为 `mob.sheep` 而运行期按「羊」查找导致不生效）；修复中文输入退格 `popUtf8` 残留 UTF-8 首字节的问题 |
| **基岩版风格全套界面（v0.5 延续）** | 中性灰 + 草绿、描边按钮、分段选择、方块开关、左侧一排排小按钮（游戏 / 模组 / 设置 / 实验性玩法 / 作弊）；默认生存、啥都不配即可创建；作弊项需先开作弊；底部常驻 `© 2026 MOUSTACHE 工作室 · 版权所有` |
| **多方块生物 / 建筑 / 骨骼（v0.5 延续）** | 羊、猪、牛、鸡 4 物种各 7 个动画部件、20~35 个小方块；木屋 / 营地 / 石遗迹自然生成；玩家 12 部件屈膝摆臂、跳跃收腿、待机呼吸 |
| **模组与加载器（v0.5 延续）** | 官方 FHL（FD 行为包 + FS 资源包）、自定义 `.MH` 加载器、`.MY` 模组、`.MH` 后缀校验、系统文件选择器导入 |
| **局域网联机与聊天（v0.5 延续）** | 局域网发现 + TCP 同步玩家 / 方块 / 聊天 / 语音；`T` 聊天栏、`V` 按住说话；聊天回显去重；版权标识 `© MOUSTACHE 工作室 · LAN` |

---

## 路径与导入教程

数据根目录默认为程序运行目录下的 **`mytm_data/`**，可用环境变量 `MYTM_HOME` 覆盖：

```
mytm_data/
  mods/          # 模组包 *.MY（后缀必须大写 .MY）
  loaders/       # 自定义加载器 *.MH（后缀必须大写 .MH）
  saves/         # 存档目录，每存档含 save.ini、edits.txt 与 thumb.png（真实游戏缩略图）
  inbox/         # 内置文件选择器扫描目录
  config/        # 配置目录（player.ini 记录当前皮肤）
  skins/         # 玩家导入的自定义皮肤 PNG（64×64）
examples/        # 随源码附带的官方示例模组与加载器（首次启动自动复制到 mytm_data）
assets/skins/    # 64×64 皮肤 PNG（default.png / alt_red.png）
```

### 导入方式

1. **系统文件选择器**：主菜单 →「模组管理」或「自定义加载器」→ 按 **`I`**，调起系统文件对话框选择 `.MY` / `.MH`。
2. **内置列表导入**：同页面按 **`O`**，扫描 `mytm_data/inbox/`、当前目录、`examples/` 等位置，按 `W/S` 选择、`Enter` 导入。
3. 导入后列表立即显示**名称、类型、开放度与介绍**；原版材质包默认装载，不在模组列表显示。
4. **自定义皮肤**：主菜单 →「自定义皮肤（导入）」→ 按 **`I`** 用系统文件选择一张 64×64 PNG（或按 **`O`** 从目录列表选择，`R` 换下一个，Enter 应用）；也可直接把 PNG 放进 `mytm_data/skins/` 后重新打开该页。

### 官方加载器 FHL 与 FD / FS

- **FHL** 默认装载，限制较多：仅允许固定的基础能力白名单，不支持任意代码；按 **`F`** 可卸载，**卸载后不再查找任何模组**（除非装载了 `independent=1` 的自定义加载器）。
- **FD = 行为包**：修改生物速度/生成权重、玩家步幅/速度/跳跃/重力，可作单独**前置包**供 FS 提供必要组件。
- **FS = 资源材质包**：修改生物染色、音效风格、添加新物品与加载关系。
- 一个 `.MY` 可以**同时含 FD+FS**，也可以**只有其中一种**；`[META]` 中 `requires=` 声明 FD 前置包，`load_after=` 声明 FS 加载顺序，加载器按依赖拓扑排序后依次应用。
- 创建世界 →「实验性玩法」开启后，官方 FHL 也会放开模组扩展键（例如未在白名单内的 `mob.wolf.speed`）。

#### `.MY` 文件格式（UTF-8 纯文本）

```ini
[META]
name=云朵羊群
desc=让绵羊放慢步伐并换上晴空蓝羊毛，附带一件新物品「蓝绒」。
version=1.0
type=FD+FS          # FD / FS / FD+FS
requires=           # FD 前置包 id（逗号分隔）
load_after=         # FS 加载顺序依赖（逗号分隔）

[FD]
mob.sheep.speed=0.85
mob.sheep.spawn=1.6
player.walk.amp=1.15
player.jump=9.2
player.speed=1.0
player.gravity=-26.0

[FS]
texture.mob.sheep=176,214,248
sound.profile=retro
item.blue_wool=蓝绒|176,214,248
```

官方白名单键：

| 段 | 键 |
| --- | --- |
| `[FD]` | `mob.{sheep,pig,cow,chicken}.speed`、`mob.{...}.spawn`、`player.walk.amp`、`player.speed`、`player.jump`、`player.gravity`、`mob.sound.gain` |
| `[FS]` | `texture.mob.{sheep,pig,cow,chicken}`、`sound.profile`、`item.<id>=名称\|R,G,B` |

### 自定义加载器（`.MH`）

默认装载 FHL；导入 `.MH` 后可装载并显示名称与介绍。`openness` 决定**开放度**：

| openness | 可修改范围 |
| --- | --- |
| `low` | 仅官方 FHL 白名单 |
| `medium` | 额外允许修改主菜单标题、副标题与主题色 |
| `high` | 再开放世界参数与模组扩展键 |

`independent=1` 表示即使卸载官方加载器也能自行查找模组；`menu.theme` 可选 `gold` / `teal` / `violet`。

```ini
[META]
name=MYTM 自由工坊
desc=高开放度自定义加载器：可修改主菜单标题、副标题与主题色。
version=1.0
openness=high
independent=0

[CONFIG]
menu.title=MYTM
menu.subtitle=MOUSTACHE STUDIO · 自由工坊
menu.theme=teal
```

内置示例：`examples/FHL_CLOUD_SHEEP.MY`、`FHL_LIGHT_STEP.MY`、`FHL_RETRO_PACK.MY`、`MYTM_PLUS.MH`。

---

## 操作

### 桌面端（Windows / macOS / Linux）

| 操作 | 按键 / 鼠标 |
| --- | --- |
| 菜单导航 / 确认 / 返回 | W/S、Enter、Esc，**或直接鼠标点击按钮** |
| 创建世界分类 | `1`~`5` 切游戏/模组/设置/实验性玩法/作弊，`W/S` 选行，`A/D` 改值，`Enter` 直接创建 |
| 移动 / 视角 | W A S D + 鼠标 |
| 跳跃 / 疾跑 | 空格 / 左 Shift（创造模式 Shift 为下降） |
| 采集 / 攻击 / 放置 | 鼠标左键 / 鼠标右键（右键工作台可直接打开合成） |
| 背包与合成 | **`E`** 打开/关闭「背包与合成」；点配方合成，点格子拿起/放下/合并/交换；靠近工作台或放好工作台后解锁工具配方 |
| 合成工作台 | 4 块木板 → 工作台；拿在手中右键放置；按 `E` 或靠近 4.5 格自动连接工作台 |
| 快捷栏 | `1`~`0` 或滚轮，10 格快捷栏（与背包通用） |
| 自定义皮肤 | 主菜单 →「自定义皮肤（导入）」；`I` 系统选择 PNG / `O` 目录选择 / `R` 换下一个 / Enter 应用 / `Esc` 返回 |
| 吃苹果（生存） | `Q` |
| 第一/第三人称切换 | `F5`、游戏内右上角视角按钮、`ESC` 暂停菜单「视角」按钮 |
| 暂停菜单 | `ESC` 打开（继续/视角/切换模式/吃苹果/返回主菜单） |
| 切换生存/创造 | `F` |
| 时间快进 | `P` |
| 聊天栏（中文输入） | `T` 打开，Enter 发送，Esc 取消，退格删字（UTF-8 安全） |
| 麦克风说话 | 按住 `V` |
| 联机大厅 / 创建 / 刷新 | 主菜单 →「局域网联机」，按钮或 `C` / `R` |
| 模组管理 / 官方开关 / 系统导入 | 主菜单 →「模组管理」，按钮或 `F` / `I` / `O` / `D` / `X` |
| 加载器 / 导入 | 主菜单 →「自定义加载器」，按钮或 `I` / `O` / `D` / `X` |
| 画质切换 | 主菜单 →「设置」→ 画质档位；或创建世界 →「设置」页，四档循环切换 |

### 移动端（Android / iOS）

| 操作 | 触摸方式 |
| --- | --- |
| 主菜单 | 启动先显示基岩风加载画面（真实分步加载 + 进度条/百分比/阶段/提示）；随后点「开始游戏 / 加入局域网 / 皮肤：…（点此切换） / 退出游戏」，背景为实时 3D 场景（玩家 + 羊/猪/牛/鸡 + 草地木平台） |
| 移动 / 视角 | 左半屏按下滑动摇杆 / 右半屏滑动转视角；低头抬头均可 |
| 采集 / 攻击 | 右下 102×102「采/攻」按钮，**长按**连续采集（带进度条），点按攻击生物；斧头/镐/剑加成与整棵砍树同桌面端 |
| 放置 / 跳跃 / 蹲下 / 吃苹果 | 右下「放置」「跳跃」「蹲下」「吃苹果」触摸按钮 |
| 背包与合成 | 右下「背包」按钮打开「背包与合成」面板：点配方合成、点格拿放/合并/交换、放回手中物品、创造模式领取全套；靠近工作台后解锁工具配方 |
| 快捷栏 | 底部 10 格快捷栏点选 |
| 第一/第三人称 | 右上「视角」按钮；暂停菜单内也有「切换视角」按钮 |
| 聊天 | 右上「聊天」按钮打开面板，含 6 个常用短语 +「自定义输入…」调起系统输入框/软键盘 |
| 麦克风 | 右上「麦克风」按钮开关语音采集 |
| 暂停 | 右上「暂停」按钮或系统返回键，含继续/视角/模式/吃苹果/返回主菜单 |
| 加入局域网 | 主菜单「加入局域网」输入 `IP` 或 `IP:端口`（默认 TCP 28961） |

---

## 目录结构

```
MyTM/
  CMakeLists.txt
  README.md
  assets/skins/        default.png / alt_red.png（64×64 皮肤）
  examples/            官方示例 .MY 模组与 .MH 加载器
  src/core/            引擎核心（平台无关）
    math.h / noise.* / block.h / chunk.* / world.* / mesher.*
    items.h           物品/工具/配方定义（木棍、木/石剑镐斧、9 条配方、工作台判定）
    inventory.h       37 格通用背包（10 快捷栏 + 27 背包、堆叠、序列化、合成）
    player.* / camera.h / skin.* / raycast.* / mob.*      多方块生物与骨骼姿态
    gameplay.h        桌面与移动端共享玩法规则（方块中文名/采集耗时/掉落/整棵砍树/近战命中/UTF-8 编辑）
    save.*            存档（生存/创造、饥饿/食物、方块差量、背包、实验性/作弊项）
    structure.*       自然生成建筑
    brand.h           MOUSTACHE 工作室版权标识常量
  src/net/lan.*        局域网 UDP 发现 + TCP 玩家/方块/聊天/语音同步
  src/mod/mod.*        FHL / FD / FS / .MY / .MH 模组与加载器
  src/audio/audio.*    程序化音效（21 种）+ ALSA/winmm + 原生 PCM sink + 麦克风采集
  src/render/          renderer.* / ui.*（基岩版控件库）/ texture.* / cn_font.h / gl_common.h
    item_draw.h       物品/工具 16×16 像素图标绘制（快捷栏、背包、配方共用）
  src/platform/
    mobile_game.*     移动端共享核心（加载/菜单/游戏/暂停、背包合成、触控、HUD、聊天短语、局域网）
    android_main.cpp  NativeActivity + EGL + GLES3 + OpenSL ES + 软键盘输入
    ios_main.mm       UIKit + EAGL + GLES3 + AudioQueue + 弹窗输入 + 多点触控
  src/main.cpp         桌面入口（GLFW，Windows/macOS/Linux 通用）
  tests/test_core.cpp  核心单测（217 项）
  third_party/         stb_image.h / stb_image_write.h / android_native_app_glue/
  tools/               gen_skins.py / gen_cn_font.py（自动扫描源码与示例中文生成点阵字库）
  android/             Android 工程壳（含 RECORD_AUDIO 权限）
  ios/                 iOS Info.plist（含麦克风与局域网用途说明）
  docs/                设计文档 / 任务清单
  shots/               --demo 自动产出的验证截图
```

## 构建

### Linux（本机验证环境）

```bash
sudo apt-get install -y cmake libglfw3-dev libgl1-mesa-dev libgles-dev libegl-dev libasound2-dev fonts-wqy-zenhei
python3 tools/gen_cn_font.py              # 改动中文文案后重新生成点阵字库
cmake -S . -B build && cmake --build build -j4
./build/mytm                              # 需要显示器；无显示器用 xvfb-run
xvfb-run -a ./build/mytm --demo shots     # 自动产出验证截图
./build/mytm_tests                        # 217 passed, 0 failed
```

### Windows / macOS

与原流程一致：Windows 用 CMake + VS2022 + vcpkg glfw3（winmm 音频）；macOS 用 `brew install glfw cmake`；桌面构建同时会编译 `src/platform/mobile_game.cpp` 做语法与行为检查。

### Android

用 Android Studio 打开 `android/`（NDK + CMake，`versionName 0.7.0`）。CMake 的 Android 目标 `mytm` 已包含：
`src/platform/android_main.cpp`、`src/platform/mobile_game.cpp`、`third_party/android_native_app_glue/android_native_app_glue.c`，链接 `log / EGL / GLESv3 / android / OpenSLES`。
`third_party/android_native_app_glue/` 已随源码附带，无需另外下载。

### iOS

用 CMake 生成 Xcode 工程（`-G Xcode`，目标 `mytm`，`MACOSX_BUNDLE` 自动配好 `ios/Info.plist`，版本 0.7.0，含麦克风与本地网络用途说明）。iOS 目标已包含 `ios_main.mm`、`mobile_game.cpp`，链接 `UIKit / QuartzCore / OpenGLES / AudioToolbox`。

## 测试

`tests/test_core.cpp`：**217 项断言**，覆盖数学、噪声、地形、网格、玩家物理与骨骼姿态、12 部件玩家模型、4 物种多方块生物、皮肤与生物贴图、建筑与生物自然生成、生物逃跑与数量上限、存档读写（含饥饿/食物/背包往返）、FHL 白名单与实验性玩法放开、`popUtf8`/`appendUtf8` 中文编辑、采集耗时/掉落/近战命中、`AudioEngine::setPcmSink` 原生输出回调、局域网同步与聊天/语音协议、程序化音效（21 种全部非空）、版权常量，以及 v0.7 新增的**物品/工具/配方**（9 条配方、工作台解锁、工具效率与伤害、背包堆叠/序列化/合成）与**工作台与整棵砍树**（4.5 格判定、6 邻接连通原木、树叶不起砍、上限 48 块）。

## 验证截图（`--demo shots`）

`00_loading.png`（基岩风启动加载条：立体标题 + 旋转点 + 白框进度条 + 百分比 + 阶段 + 提示 + 版权）、`01_menu.png`（主界面，自定义皮肤按钮带 `NEW` 角标）、`02_settings.png`（含画质档位）、`03_game.png`（生存 HUD：生命/饱食/快捷栏图标/经验）、`04_raytrace.png`、`05_third_person_walk.png`、`06_mob.png`、`07_lan.png`、`08_saves.png`（真实缩略图存档列表）、`09_create_save.png`（创建世界·游戏页，左上角真实 3D 预览）、`10_mods.png`、`11_loaders.png`、`12_chat.png`、`13_tutorial.png` ~ `13_tutorial_4.png`（教程 4 页）、`14_create_mods.png`、`15_create_exp.png`、`16_create_cheats.png`、`17_create_settings.png`（画质四档）、`18_pause.png`、`19_create_seed.png`、`20_inventory.png`（背包与合成，工作台已连接）、`21_skins.png`（自定义皮肤页，左侧列表 + 右侧 3D 预览 + 导入按钮）。

## 已知限制

- 本机已验证 **Linux 桌面端**（编译、217 项单测、25 张截图）与 **移动端共享核心 `MobileGame`**（在 Linux 下用 GLFW 模拟触摸跑完主菜单/进游戏/背包合成/移动/选格/暂停切模式/返回主菜单/皮肤切换/加入房间全流程，共 13 张截图，含 `m00_loading.png` 加载画面）。Android / iOS 平台壳代码与 CMake 配置已完成并做了语法/接口审查，但本环境没有 NDK 与 Xcode，**需要在对应环境实际编译出包**；壳层在加载态（`state()==3`）期间不会触发暂停/键盘弹窗。
- Android 中文输入法依赖按键 Unicode 事件，长句与候选词输入可能只收到单字（聊天面板有常用短语与系统弹窗输入兜底）；iOS 使用 `UIAlertController` 弹窗输入，整句可靠。
- 移动端暂未接入系统文件选择器导入皮肤：可把 64×64 PNG 放进 `mytm_data/skins/` 后在主菜单点皮肤按钮循环切换（或替换 `assets/skins/default.png`）；桌面端已有完整的系统文件选择导入与 3D 预览页。
- 移动端为单会话运行：退出即重置，尚未接入存档列表与模组管理页面（桌面端完整）；主菜单自动开房，可用「加入局域网」连接其他设备。
- 移动端音频走原生 sink（OpenSL ES / AudioQueue），桌面走 ALSA / winmm；无音频设备时自动静音降级。
- 桌面模组为文本配置型（FHL 限制多，只开放固定基础能力），不执行任意脚本；高开放度 `.MH` 或实验性玩法可放宽键范围。
- 软件渲染（Xvfb / llvmpipe）下帧率较低，真机与独显会快很多。

## 协作流程

千问Go 写代码 + 自查 bug → 用户 → 腾讯助手（全面检查 + 补充玩法）→ 豆包（终检）→ 打包上线。
