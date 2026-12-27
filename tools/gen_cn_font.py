# 生成中文点阵字库头文件（16x16，文泉驿正黑）
# 自动扫描 src/ 与 examples/ 中出现的所有非 ASCII 字符，避免 UI 缺字
import glob
import os
from PIL import Image, ImageFont, ImageDraw

BASE = (
    "开始游戏设置换皮肤退出光线追踪画质中低高关视野返回主菜单选择调整"
    "©·工作室版权所有局域网联机版创建房间加入刷新搜索主机在线玩家人数"
    "断开连接状态失败成功支持同一网络广播发现同步方块等待未找到任何设备"
    "按确认空闲延迟服务器客户端仅可用已进入关闭扫描附近"
    "主界面美化存档生存创造模式名称种子删除确认取消输入发送聊天栏麦克风"
    "说话按住说话音量音效提示模组管理加载器官方自定义卸载导入启用禁用"
    "行为包资源包前置依赖介绍路径后缀格式教程文件选择系统开放度基础"
    "固定限制组件物品材质原版默认装载显示列表介绍说明配置名称版本作者"
    "羊猪牛鸡生物建筑木屋营地遗迹自然生成世界方块破坏放置飞行生命掉落"
    "历史消息正在聆听未检测到设备不可用请按撤回清空编辑重命名排序"
    "当前已启用未启用无模组无存档先创建直接创建进入世界保存退出到桌面"
    "技能任务制作物品栏快捷辅助教程帮助关于"
)
collected = []
for pattern in ("src/**/*.cpp", "src/**/*.h", "src/**/*.mm", "examples/*.MY", "examples/*.MH"):
    for path in glob.glob(pattern, recursive=True):
        try:
            with open(path, encoding="utf-8") as f:
                collected.append(f.read())
        except (OSError, UnicodeDecodeError):
            pass
ASCII = "".join(chr(i) for i in range(33, 127))
CHARS = BASE + ASCII + "".join(sorted({c for c in "".join(collected) if ord(c) > 127}))
FONT = "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc"

font = ImageFont.truetype(FONT, 16)
rows = []
seen = set()
for ch in CHARS:
    if ch in seen:
        continue
    seen.add(ch)
    img = Image.new("L", (16, 16), 0)
    d = ImageDraw.Draw(img)
    bbox = font.getbbox(ch)
    w = bbox[2] - bbox[0]
    h = bbox[3] - bbox[1]
    ox = (16 - w) // 2 - bbox[0]
    oy = (16 - h) // 2 - bbox[1]
    d.text((ox, oy), ch, font=font, fill=255)
    px = img.load()
    bits = [0] * 32
    for y in range(16):
        for x in range(16):
            if px[x, y] > 55:
                bits[y * 2 + x // 8] |= (0x80 >> (x % 8))
    rows.append((ord(ch), bits))

with open("src/render/cn_font.h", "w", encoding="utf-8") as f:
    f.write("// 自动生成：中文点阵字库 16x16（文泉驿正黑）\n#pragma once\n\n")
    f.write("struct CnGlyph { unsigned int cp; unsigned char bits[32]; };\n")
    f.write("static const CnGlyph CN_GLYPHS[] = {\n")
    for cp, bits in rows:
        f.write("    {0x%04X, {%s}},\n" % (cp, ",".join("0x%02X" % b for b in bits)))
    f.write("};\n")
    f.write("static const int CN_GLYPH_COUNT = %d;\n" % len(rows))
print("glyphs:", len(rows))
