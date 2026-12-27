# 生成精致的 64x64 经典布局示例皮肤 PNG
from PIL import Image

def add(a, b):
    return tuple(max(0, min(255, a[i] + b[i])) for i in range(3))

def scale(c, k):
    return tuple(max(0, min(255, int(v * k))) for i, v in enumerate(c))

def make(path, palette):
    skin, hair, shirt, pants, shoe = palette
    skin_s = scale(skin, 0.85)
    hair_hi = add(hair, (38, 28, 20))
    shirt_d = scale(shirt, 0.74)
    shirt_h = add(shirt, (36, 38, 32))
    pants_d = scale(pants, 0.72)
    sole = add(shoe, (40, 40, 38))
    img = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
    px = img.load()

    def rect(x, y, w, h, c):
        for yy in range(y, y + h):
            for xx in range(x, x + w):
                if 0 <= xx < 64 and 0 <= yy < 64:
                    px[xx, yy] = c + (255,)

    def uv_box(su, sv, w, h, d, top, side, front, bottom):
        rect(su + d, sv, w, d, top)
        rect(su + d + w, sv, w, d, bottom)
        rect(su, sv + d, d, h, side)
        rect(su + d + w, sv + d, d, h, side)
        rect(su + d, sv + d, w, h, front)
        rect(su + 2 * d + w, sv + d, w, h, side)

    # 头 8x8x8
    uv_box(0, 0, 8, 8, 8, hair, skin_s, skin, skin_s)
    rect(8, 0, 8, 8, hair)
    for x in range(9, 16, 3):
        rect(x, 0, 1, 6, hair_hi)
    rect(24, 8, 8, 6, hair)
    rect(24, 13, 8, 1, hair_hi)
    rect(0, 8, 8, 4, hair)
    rect(16, 8, 8, 4, hair)
    rect(8, 8, 8, 2, hair)
    rect(8, 10, 1, 1, hair)
    rect(15, 10, 1, 1, hair)
    rect(0, 12, 1, 1, skin_s)
    rect(23, 12, 1, 1, skin_s)
    rect(10, 11, 1, 2, (248, 248, 252))
    rect(13, 11, 1, 2, (248, 248, 252))
    rect(10, 12, 1, 1, (52, 82, 148))
    rect(13, 12, 1, 1, (52, 82, 148))
    rect(11, 13, 2, 1, skin_s)
    rect(11, 14, 2, 1, (166, 104, 94))
    rect(9, 13, 1, 1, (230, 166, 154))
    rect(14, 13, 1, 1, (230, 166, 154))

    # 身体 8x12x4
    uv_box(16, 16, 8, 12, 4, shirt_h, shirt_d, shirt, shirt_d)
    rect(22, 20, 4, 1, shirt_d)
    rect(20, 26, 8, 1, shirt_h)
    rect(23, 23, 1, 1, (76, 58, 48))
    rect(25, 23, 1, 1, (76, 58, 48))
    rect(23, 24, 2, 1, (76, 58, 48))
    rect(20, 30, 8, 1, (68, 56, 46))
    rect(23, 30, 2, 1, (214, 178, 76))
    rect(35, 22, 1, 8, shirt_d)

    # 右臂 / 左臂
    uv_box(40, 16, 4, 12, 4, shirt_h, shirt, shirt, skin)
    rect(40, 24, 16, 4, skin)
    rect(40, 23, 16, 1, shirt_d)
    uv_box(32, 48, 4, 12, 4, shirt_h, shirt, shirt, skin)
    rect(32, 56, 16, 4, skin)
    rect(32, 55, 16, 1, shirt_d)

    # 右腿 / 左腿
    uv_box(0, 16, 4, 12, 4, pants, pants, pants, shoe)
    rect(0, 16, 16, 1, (48, 40, 36))
    rect(0, 28, 16, 4, shoe)
    rect(0, 31, 16, 1, sole)
    uv_box(16, 48, 4, 12, 4, pants, pants, pants, shoe)
    rect(16, 48, 16, 1, (48, 40, 36))
    rect(16, 60, 16, 4, shoe)
    rect(16, 63, 16, 1, sole)

    img.save(path)
    print("saved", path)

make("assets/skins/default.png",
     ((226, 184, 150), (82, 54, 38), (36, 152, 178), (56, 72, 138), (52, 42, 42)))
make("assets/skins/alt_red.png",
     ((238, 200, 170), (168, 44, 44), (196, 72, 68), (66, 68, 78), (88, 34, 34)))
