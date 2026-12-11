#!/usr/bin/env python3
"""Render 320x240 UI mockups for docs/rich-ui.

This is a documentation artifact, not firmware code. It approximates the
LVGL layout with Pillow so reviewers can see the intended screens.
"""

from PIL import Image, ImageDraw, ImageFont, ImageFilter
import os

S = 2  # 2x render for readability
W, H = 320 * S, 240 * S
OUT = os.path.join(os.path.dirname(__file__), "ui-scenes.png")

# palette
BG_TOP = (16, 26, 46)
BG_BOTTOM = (7, 10, 20)
PANEL = (18, 26, 43)
STROKE = (30, 41, 59)
TEXT = (248, 250, 252)
TEXT2 = (148, 163, 184)
TEXT3 = (100, 116, 139)
MINT = (94, 234, 212)
INDIGO = (129, 140, 248)
CORAL = (251, 113, 133)
AMBER = (251, 191, 36)
SUCCESS = (52, 211, 153)
WHITE = (255, 255, 255)
DARK = (11, 18, 32)
HEAD = (248, 250, 252)
HEAD_STROKE = (203, 213, 225)
BODY = (30, 41, 59)

CN = "C:/Windows/Fonts/msyh.ttc"
CNB = "C:/Windows/Fonts/msyhbd.ttc"
NUM = "C:/Windows/Fonts/segoeui.ttf"
NUMB = "C:/Windows/Fonts/segoeuib.ttf"


def font(path, size, index=0):
    return ImageFont.truetype(path, size * S, index=index)


F12 = font(CN, 12)
F14 = font(CN, 14)
F16 = font(CN, 16)
F18 = font(CN, 18)
F20 = font(CN, 20)
F12N = font(NUM, 12)
F16N = font(NUM, 16)
F20N = font(NUM, 20)
F28N = font(NUMB, 28)
F48N = font(NUMB, 48)


def p(v):
    return int(round(v * S))


def rrect(d, box, r, fill=None, outline=None, width=1):
    d.rounded_rectangle([p(box[0]), p(box[1]), p(box[2]), p(box[3])], radius=p(r),
                        fill=fill, outline=outline, width=max(1, p(width)))


def text(d, xy, s, f, fill=TEXT, anchor="la"):
    d.text((p(xy[0]), p(xy[1])), s, font=f, fill=fill, anchor=anchor)


def center_text(d, cx, y, s, f, fill=TEXT):
    d.text((p(cx), p(y)), s, font=f, fill=fill, anchor="ma")


def gradient_bg(img):
    d = ImageDraw.Draw(img)
    for y in range(H):
        t = y / (H - 1)
        c = tuple(int(BG_TOP[i] * (1 - t) + BG_BOTTOM[i] * t) for i in range(3))
        d.line([(0, y), (W, y)], fill=c)
    glow = Image.new("RGBA", img.size, (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    gd.ellipse([p(-40), p(-50), p(150), p(130)], fill=MINT + (18,))
    gd.ellipse([p(210), p(140), p(380), p(300)], fill=INDIGO + (20,))
    glow = glow.filter(ImageFilter.GaussianBlur(p(28)))
    img.alpha_composite(glow)


def new_scene():
    img = Image.new("RGBA", (W, H), (0, 0, 0, 255))
    gradient_bg(img)
    return img


def status_bar(d, city=None, offline=False, small_time=True):
    # left dot + brand/city
    d.ellipse([p(12), p(11), p(19), p(18)], fill=(OFFLINE if offline else MINT))
    label = city if (city and not small_time) else "小智"
    text(d, (24, 6), label, F16, TEXT)
    if city and small_time:
        text(d, (58, 7), city, F14, TEXT2)
    # right
    if small_time:
        text(d, (270, 9), "21:35", F16N, TEXT2, anchor="ra")
    # wifi arcs
    cx, cy = p(286), p(18)
    for r in (4, 8, 12):
        d.arc([cx - p(r), cy - p(r), cx + p(r), cy + p(r)], 225, 315,
              fill=TEXT2 if not offline else OFFLINE, width=p(1.6))
    d.ellipse([cx - p(1.5), cy - p(1.5), cx + p(1.5), cy + p(1.5)], fill=TEXT2 if not offline else OFFLINE)
    # battery
    rrect(d, (302, 10, 313, 19), 2, outline=TEXT2, width=1)
    d.rectangle([p(313), p(13), p(315), p(16)], fill=TEXT2)
    d.rectangle([p(304), p(12), p(309), p(17)], fill=SUCCESS)


OFFLINE = (100, 116, 139)


def avatar(d, x, y, k=1.0, mood="neutral", mouth_open=0.0, eyes_closed=False):
    """Draw the mascot at base 150x160, scaled by k."""
    def X(v): return x + v * k
    def Y(v): return y + v * k
    def box(v0, v1, v2, v3): return [X(v0), Y(v1), X(v2), Y(v3)]
    def rr(v0, v1, v2, v3, r, fill, outline=None, width=1):
        rrect(d, box(v0, v1, v2, v3), r * k, fill, outline, width * k)

    # body / shoulders (behind head)
    rr(35, 118, 115, 154, 18, BODY)
    # scarf
    rr(43, 111, 107, 118, 3, INDIGO)
    # chest light
    d.ellipse([X(71), Y(130), X(79), Y(138)], fill=MINT)
    # ears
    rr(3, 50, 17, 84, 6, (30, 41, 59))
    rr(133, 50, 147, 84, 6, (30, 41, 59))
    # antenna
    d.rectangle([X(73), Y(1), X(76), Y(17)], fill=(51, 65, 85))
    d.ellipse([X(68), Y(-3), X(80), Y(9)], fill=(244, 114, 182))
    # head
    rr(17, 16, 133, 120, 36, HEAD, HEAD_STROKE, 1)
    # visor
    rr(29, 40, 121, 98, 26, DARK)
    # eyes
    eye_h = 6 if eyes_closed else 26
    eye_w = 18
    ey = 54 + (26 - eye_h) / 2
    for ex in (48, 84):
        if mood == "happy":
            # happy eyes: short wide bars
            rr(ex, 68, ex + 18, 76, 4, MINT)
        elif mood == "sleepy":
            rr(ex, 70, ex + 18, 74, 2, MINT)
        else:
            rr(ex, ey, ex + eye_w, ey + eye_h, 9, MINT)
            # highlight
            d.ellipse([X(ex + 4), Y(ey + 5), X(ex + 7), Y(ey + 10)], fill=WHITE + (150,))
    # cheeks
    d.ellipse([X(38), Y(86), X(48), Y(92)], fill=CORAL + (110,))
    d.ellipse([X(102), Y(86), X(112), Y(92)], fill=CORAL + (110,))
    # mouth
    if mood == "happy":
        rr(65, 84, 85, 91, 4, MINT)
    elif mood == "sad":
        d.arc([X(66), Y(87), X(84), Y(99)], 200, 340, fill=MINT, width=p(1.4))
    elif mood == "surprised":
        d.ellipse([X(70), Y(84), X(80), Y(94)], fill=MINT)
    elif mouth_open > 0:
        h = 4 + mouth_open * 12
        rr(68, 85, 82, 85 + h, 3, MINT)
    else:
        rr(71, 86, 79, 90, 2, MINT)


def sun(d, cx, cy, r=14):
    d.ellipse([p(cx - r), p(cy - r), p(cx + r), p(cy + r)], fill=AMBER)
    for dx, dy in ((0, -1), (0, 1), (-1, 0), (1, 0), (-.7, -.7), (.7, -.7), (-.7, .7), (.7, .7)):
        d.line([p(cx + dx * (r + 4)), p(cy + dy * (r + 4)),
                p(cx + dx * (r + 9)), p(cy + dy * (r + 9))], fill=AMBER, width=p(2))


def cloud(d, cx, cy, scale=1.0, fill=(226, 232, 240)):
    rr = 10 * scale
    d.ellipse([p(cx - 18 * scale), p(cy - 4 * scale), p(cx + 2 * scale), p(cy + 14 * scale)], fill=fill)
    d.ellipse([p(cx - 4 * scale), p(cy - 14 * scale), p(cx + 18 * scale), p(cy + 10 * scale)], fill=fill)
    d.ellipse([p(cx + 8 * scale), p(cy - 2 * scale), p(cx + 26 * scale), p(cy + 14 * scale)], fill=fill)
    d.rounded_rectangle([p(cx - 18 * scale), p(cy + 4 * scale), p(cx + 26 * scale), p(cy + 16 * scale)],
                        radius=p(6 * scale), fill=fill)


def weather_icon(d, cx, cy, size=64, kind="partly"):
    # size is nominal 64; scale
    sc = size / 64.0
    if kind == "sunny":
        sun(d, cx, cy, 15 * sc)
    elif kind == "partly":
        sun(d, cx - 10 * sc, cy - 10 * sc, 11 * sc)
        cloud(d, cx + 4 * sc, cy + 4 * sc, 0.9 * sc)
    elif kind == "cloudy":
        cloud(d, cx, cy, 1.0 * sc)
    elif kind == "rain":
        cloud(d, cx, cy - 4 * sc, 0.95 * sc)
        for i in (-10, 0, 10):
            d.line([p(cx + i * sc), p(cy + 14 * sc), p(cx + i * sc - 4 * sc), p(cy + 26 * sc)],
                   fill=(96, 165, 250), width=p(2 * sc))
    elif kind == "snow":
        cloud(d, cx, cy - 4 * sc, 0.95 * sc)
        for i in (-10, 0, 10):
            d.ellipse([p(cx + i * sc - 2 * sc), p(cy + 18 * sc), p(cx + i * sc + 2 * sc), p(cy + 22 * sc)],
                      fill=WHITE)
    else:
        cloud(d, cx, cy, 1.0 * sc)


def view_standby():
    img = new_scene()
    d = ImageDraw.Draw(img, "RGBA")
    status_bar(d)
    avatar(d, 26, 38, 1.0, "neutral")
    text(d, (184, 52), "嗨，我在", F20)
    text(d, (184, 84), "说“你好小智”", F16, TEXT2)
    text(d, (184, 104), "就能唤醒我", F16, TEXT2)
    text(d, (184, 138), "21:35", F28N)
    text(d, (184, 174), "12月11日 周四", F14, TEXT2)
    rrect(d, (184, 198, 310, 230), 12, PANEL, STROKE, 1)
    weather_icon(d, 198, 214, 22, "partly")
    text(d, (216, 207), "多云", F16)
    text(d, (272, 207), "25°", F16N, MINT)
    return img


def view_ambient():
    img = new_scene()
    d = ImageDraw.Draw(img, "RGBA")
    status_bar(d, city="广州", small_time=False)
    text(d, (16, 36), "21:35", F48N)
    text(d, (16, 102), "12月11日 周四", F16, TEXT2)
    avatar(d, 18, 146, 0.48, "neutral")
    rrect(d, (100, 152, 188, 196), 14, PANEL, STROKE, 1)
    text(d, (107, 160), "我在这儿", F14)
    # weather panel
    rrect(d, (196, 34, 308, 218), 20, PANEL, STROKE, 1)
    weather_icon(d, 252, 68, 64, "partly")
    center_text(d, 252, 106, "25°", F28N, TEXT)
    center_text(d, 252, 138, "多云", F16, TEXT)
    center_text(d, 252, 162, "最高 28°", F12, AMBER)
    center_text(d, 252, 182, "最低 20°", F12, TEXT2)
    center_text(d, 252, 200, "湿度 72%", F12, TEXT3)
    text(d, (160, 226), "轻触屏幕 或 说“你好小智”", F12, TEXT3, anchor="ma")
    return img


def view_listening():
    img = new_scene()
    d = ImageDraw.Draw(img, "RGBA")
    status_bar(d)
    # rings
    for r, a in ((74, 44), (86, 28), (98, 16)):
        d.ellipse([p(93 - r), p(98 - r), p(93 + r), p(98 + r)],
                  outline=MINT + (a,), width=p(1.5))
    avatar(d, 18, 36, 1.0, "neutral")
    text(d, (184, 54), "我在听…", F20)
    text(d, (184, 88), "请讲，我在记录", F14, TEXT2)
    # waveform
    bars = [10, 20, 28, 18, 12]
    for i, h in enumerate(bars):
        x = 190 + i * 10
        d.rounded_rectangle([p(x), p(120 - h / 2), p(x + 4), p(120 + h / 2)], radius=p(2), fill=MINT)
    # user bubble
    rrect(d, (14, 176, 306, 228), 16, PANEL, STROKE, 1)
    text(d, (24, 184), "你", F12, MINT)
    text(d, (24, 202), "今天广州天气怎么样？", F16, TEXT)
    return img


def view_thinking():
    img = new_scene()
    d = ImageDraw.Draw(img, "RGBA")
    status_bar(d)
    avatar(d, 18, 40, 1.0, "thinking")
    text(d, (184, 60), "让我想想…", F20)
    text(d, (184, 94), "正在组织回答", F14, TEXT2)
    for i in range(3):
        cx = 224 + i * 24
        d.ellipse([p(cx - 5), p(124 - 5), p(cx + 5), p(124 + 5)], fill=MINT + (160,))
    rrect(d, (14, 176, 306, 228), 16, PANEL, STROKE, 1)
    text(d, (24, 184), "你", F12, MINT)
    text(d, (24, 202), "今天广州天气怎么样？", F16, TEXT)
    return img


def view_speaking():
    img = new_scene()
    d = ImageDraw.Draw(img, "RGBA")
    status_bar(d)
    avatar(d, 22, 38, 1.0, "neutral", mouth_open=0.8)
    text(d, (184, 52), "小智", F16, MINT)
    bars = [8, 18, 26, 16, 10]
    for i, h in enumerate(bars):
        x = 186 + i * 10
        d.rounded_rectangle([p(x), p(88 - h / 2), p(x + 4), p(88 + h / 2)], radius=p(2), fill=MINT)
    rrect(d, (14, 158, 306, 228), 16, PANEL, STROKE, 1)
    text(d, (24, 166), "小智", F12, TEXT2)
    text(d, (24, 184), "今天广州多云，最高 28 度，", F16, TEXT)
    text(d, (24, 206), "最低 20 度。", F16, TEXT)
    return img


def view_boot():
    img = new_scene()
    d = ImageDraw.Draw(img, "RGBA")
    # orbit dots
    cx, cy = 160, 86
    for i, ang in enumerate((0, 120, 240)):
        import math
        a = math.radians(ang)
        x = cx + 26 * math.cos(a)
        y = cy + 26 * math.sin(a)
        d.ellipse([p(x - 3), p(y - 3), p(x + 3), p(y + 3)], fill=MINT if i == 0 else TEXT2)
    center_text(d, 160, 118, "小 智", F20, TEXT)
    center_text(d, 160, 148, "XIAOZHI  BOX  3", F12N, TEXT2)
    center_text(d, 160, 174, "v2.6.0", F12, TEXT3)
    rrect(d, (100, 198, 220, 202), 2, STROKE)
    rrect(d, (100, 198, 156, 202), 2, MINT)
    return img


def compose():
    scenes = [
        ("S0 Boot 启动", view_boot()),
        ("S3 StandbyActive 待机", view_standby()),
        ("S4 Ambient 环境模式", view_ambient()),
        ("S5 Listening 聆听", view_listening()),
        ("S6 Thinking 思考", view_thinking()),
        ("S7 Speaking 回答", view_speaking()),
    ]
    gap = 24
    label_h = 34
    cols, rows = 2, 3
    pw, ph = W, H
    out = Image.new("RGB", (cols * pw + (cols + 1) * gap,
                            rows * (ph + label_h) + (rows + 1) * gap), (5, 7, 14))
    od = ImageDraw.Draw(out)
    for idx, (title, scene) in enumerate(scenes):
        c = idx % cols
        r = idx // cols
        x = gap + c * (pw + gap)
        y = gap + r * (ph + label_h + gap)
        out.paste(scene.convert("RGB"), (x, y + label_h))
        od.text((x, y + 4), title, font=font(CN, 16), fill=TEXT)
    out.save(OUT)
    print("wrote", OUT, out.size)


if __name__ == "__main__":
    compose()
