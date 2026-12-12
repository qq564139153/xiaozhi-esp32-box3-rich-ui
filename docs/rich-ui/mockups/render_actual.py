#!/usr/bin/env python3
"""Render the UI that the *current code* actually draws, for comparison.

`render_mockups.py` draws the **target** design from `02-ui-spec.md`.
This file draws the **actual** layout read straight out of
`main/display/rich_ui/rich_ui_display.cc` and `avatar.cc`. The source line that
each block comes from is noted in a comment, so a reviewer can diff the drawing
against the code.

Outputs (all under `mockups/`):
  ui-target-vs-actual.png   side-by-side sheet: spec / code / real device
  actual/*.png              individual renders

Documentation artifact only - no firmware code depends on it.
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from PIL import Image, ImageDraw, ImageFont  # noqa: E402

from render_mockups import (  # noqa: E402
    CN, NUM, NUMB, W, H, center_text, font, p, rrect, text,
    view_ambient, view_listening, view_speaking, view_standby,
)

HERE = os.path.dirname(os.path.abspath(__file__))
ACTUAL_DIR = os.path.join(HERE, "actual")
OUT = os.path.join(HERE, "ui-target-vs-actual.png")

# --- values copied verbatim from main/display/rich_ui/ui_theme.h -------------
K_BG_TOP = (0x10, 0x1A, 0x2E)
K_BG_DEEP = (0x07, 0x0A, 0x14)
K_PANEL = (0x12, 0x1A, 0x2B)
K_PANEL_RAISED = (0x18, 0x22, 0x38)
K_PANEL_STROKE = (0x26, 0x34, 0x4B)
K_TEXT_PRIMARY = (0xF8, 0xFA, 0xFC)
K_TEXT_SECONDARY = (0xA8, 0xB4, 0xC7)
K_TEXT_TERTIARY = (0x64, 0x74, 0x8B)
K_MINT = (0x5E, 0xEA, 0xD4)
K_INDIGO = (0x81, 0x8C, 0xF8)

CONTENT_Y = 26          # kStatusBarHeight
LINE_H_20 = 28          # font_noto_sans_basic_20_4.c: .line_height = 28

F12 = font(CN, 12)
F14 = font(CN, 14)
F16 = font(CN, 16)
F16N = font(NUM, 16)
F48N = font(NUMB, 48)


def new_canvas():
    img = Image.new("RGBA", (W, H), (0, 0, 0, 255))
    d = ImageDraw.Draw(img)
    # root_ style: vertical gradient kBgTop -> kBgDeep (rich_ui_display.cc:131)
    for y in range(H):
        t = y / (H - 1)
        d.line([(0, y), (W, y)],
               fill=tuple(int(K_BG_TOP[i] * (1 - t) + K_BG_DEEP[i] * t) for i in range(3)))
    return img


def status_bar_actual(d, status_text=None):
    """BuildStatusBar(): network icon left, status text center, mute/battery right."""
    cx = 20
    for r in (4, 8, 11):
        d.arc([p(cx - r), p(13 - r), p(cx + r), p(13 + r)], 225, 315,
              fill=K_TEXT_SECONDARY, width=p(1.6))
    d.ellipse([p(cx - 1.5), p(13 - 1.5), p(cx + 1.5), p(13 + 1.5)], fill=K_TEXT_SECONDARY)
    # IsCompactScene() hides status_label_ in standby/ambient/talk scenes (cc:598)
    if status_text:
        center_text(d, 160, 5, status_text, F16, K_TEXT_PRIMARY)


def avatar_actual(d, x, y, k=1.0, eyes_closed=False, speak_open=False):
    """avatar.cc Create(): head 116x88 @ (0,30) no visor; body 88x38 @ (14,105)."""
    def X(v):
        return x + v * k

    def Y(v):
        return y + v * k

    def rr(v0, v1, v2, v3, r, fill, outline=None, width=1):
        rrect(d, [X(v0), Y(v1), X(v2), Y(v3)], r * k, fill, outline, width)

    rr(14, 105, 102, 143, 18, K_PANEL_RAISED, K_PANEL_STROKE, 1)      # body_
    rr(0, 30, 116, 118, 30, K_PANEL_RAISED, K_MINT, 2)                # head_ + mint 2 px border
    d.ellipse([p(X(54)), p(Y(22)), p(X(62)), p(Y(30))], fill=K_MINT)  # antenna_
    eye_h = 2 if eyes_closed else 16
    for ex in (30, 74):                                               # eyes 12x16, radius 6
        rr(ex, 30, ex + 12, 30 + eye_h, 6, K_TEXT_PRIMARY)
    mh = 16 if speak_open else 8                                      # mouth_ 34x8, bottom-mid -16
    mc = K_INDIGO if speak_open else K_MINT
    rr(58 - 17, 86, 58 + 17, 86 + mh, 4, mc)


def scene_standby_actual():
    img = new_canvas()
    d = ImageDraw.Draw(img, "RGBA")
    status_bar_actual(d, "待命")                      # STANDBY -> status_label_ center
    avatar_actual(d, 16, CONTENT_Y + 46)              # BuildAvatar(parent, 16, 46)
    text(d, (146, CONTENT_Y + 24), "待命", F16, K_TEXT_PRIMARY)             # main_title (146,24)
    text(d, (146, CONTENT_Y + 62), "你好，我是小智", F16, K_TEXT_SECONDARY)  # main_detail (146,62)
    text(d, (160, CONTENT_Y + 190), "按 BOOT 或说「你好小智」", F16, K_TEXT_TERTIARY, anchor="ma")
    return img


def scene_ambient_actual():
    img = new_canvas()
    d = ImageDraw.Draw(img, "RGBA")
    status_bar_actual(d)
    # ambient_clock_label_: created (18,10) width 170 centered, 16 px subset font,
    # then transform_scale 512 (cc:292). Measured on a live capture the digits are
    # 33 px tall (16 px x 2) and centred at x~=192, i.e. scaled about the label's
    # LEFT edge, which pushes them right into the weather card. Spec wants a plain
    # 48 px Montserrat clock at (16,38) with no transform.
    d.text((p(192), p(40)), "11:11", font=font(NUMB, 34), fill=K_TEXT_PRIMARY, anchor="ma")
    # Measured live: date band centred at label centre 18+85=103, y 106..130.
    center_text(d, 103, CONTENT_Y + 86, "2026 / 12 / 12", F16, K_TEXT_SECONDARY)
    center_text(d, 214 + 44, CONTENT_Y + 18, "广州", F16, K_TEXT_SECONDARY)  # (214,18)
    cx, cy = 192, CONTENT_Y + 42                       # ambient_weather_card_ 116x104
    rrect(d, (cx, cy, cx + 116, cy + 104), 14, K_PANEL, K_PANEL_STROKE, 1)
    # WeatherIconWidget at 30 px, pos (8,10) inside card
    d.ellipse([p(cx + 14), p(cy + 16), p(cx + 40), p(cy + 38)], fill=(226, 232, 240))
    d.ellipse([p(cx + 30), p(cy + 20), p(cx + 44), p(cy + 34)], fill=(226, 232, 240))
    center_text(d, cx + 42 + 34, cy + 10, "19°C", F16, K_TEXT_PRIMARY)       # (42,10) w=68
    center_text(d, cx + 8 + 50, cy + 47, "毛毛雨", F16, K_TEXT_SECONDARY)     # (8,47) w=100
    center_text(d, cx + 8 + 50, cy + 70, "13/22  71%", F16, K_TEXT_SECONDARY)  # (8,70) w=100
    mx, my = 320 - 18 - 44, CONTENT_Y + 214 - 18 - 34   # mini avatar, bottom-right 44x34
    rrect(d, (mx, my, mx + 44, my + 34), 12, K_PANEL_RAISED, K_MINT, 1)
    rrect(d, (mx + 11, my + 10, mx + 16, my + 17), 3, K_TEXT_PRIMARY)
    rrect(d, (mx + 28, my + 10, mx + 33, my + 17), 3, K_TEXT_PRIMARY)
    rrect(d, (mx + 15, my + 24, mx + 29, my + 28), 2, K_MINT)
    text(d, (18, CONTENT_Y + 178), "Tap weather to refresh", F16, K_TEXT_TERTIARY)  # cc:364
    for i in range(8):                                  # rain particles (RAIN_SNOW_FX)
        px, py = 8 + (i * 31) % 168, CONTENT_Y + 15 + (i * 23) % 172
        rrect(d, (px, py, px + 2, py + 8), 2, K_INDIGO if i % 2 == 0 else K_TEXT_SECONDARY)
    return img


def bubble(d, x, y, w, h):
    rrect(d, (x, y, x + w, y + h), 12, K_PANEL, K_PANEL_STROKE, 1)


def scene_listening_actual():
    img = new_canvas()
    d = ImageDraw.Draw(img, "RGBA")
    status_bar_actual(d, "聆听中...")                       # Lang::Strings::LISTENING
    rrect(d, (7, CONTENT_Y + 69, 141, CONTENT_Y + 173), 34, None, K_INDIGO, 2)  # pulse_ring_
    avatar_actual(d, 16, CONTENT_Y + 46)
    text(d, (146, CONTENT_Y + 24), "聆听中...", F16, K_TEXT_PRIMARY)
    text(d, (146, CONTENT_Y + 62), "请说话", F16, K_TEXT_SECONDARY)
    for i, h in enumerate((20, 32, 12, 28, 16)):            # wave_bars_ x=160+i*16, y=126-h
        bx = 160 + i * 16
        rrect(d, (bx, CONTENT_Y + 126 - h, bx + 7, CONTENT_Y + 126), 4,
              K_MINT if i % 2 == 0 else K_INDIGO)
    bubble(d, 10, CONTENT_Y + 138, 300, 66)                 # subtitle_box_ 300x66 @ (10,138)
    text(d, (20, CONTENT_Y + 146), "你：今天广州天气怎么样？", F16, K_TEXT_SECONDARY)
    return img


def scene_speaking_actual():
    """Reproduces the live defect: user + assistant labels share a 66 px bubble."""
    img = new_canvas()
    d = ImageDraw.Draw(img, "RGBA")
    status_bar_actual(d, "说话中...")                        # Lang::Strings::SPEAKING
    rrect(d, (7, CONTENT_Y + 69, 141, CONTENT_Y + 173), 34, None, K_MINT, 2)
    avatar_actual(d, 16, CONTENT_Y + 46, speak_open=True)
    for i, h in enumerate((24, 14, 30, 18, 10)):             # wave bars, mint/indigo
        bx = 160 + i * 16
        rrect(d, (bx, CONTENT_Y + 126 - h, bx + 7, CONTENT_Y + 126), 4,
              K_MINT if i % 2 == 0 else K_INDIGO)
    bx, by, bw, bh = 10, CONTENT_Y + 138, 300, 66            # subtitle_box_
    bubble(d, bx, by, bw, bh)
    # user_text_label_: align TOP_LEFT(0,0), pad 6 -> starts at by+6, LINE_H_20 = 28
    text(d, (bx + 6, by + 6), "你：对呀，人有只有一。", F16, K_TEXT_SECONDARY)
    # assistant_text_label_: align BOTTOM_LEFT(0,0), height 42 -> top at by+66-6-42 = by+18
    # That is 12 px above the user label's second line -> the overlap seen on device.
    text(d, (bx + 6, by + 18), "每个人都是独一无二的，", F16, K_TEXT_PRIMARY)
    text(d, (bx + 6, by + 18 + 24), "都有自己的人生", F16, K_TEXT_PRIMARY)
    return img


SCENES = [
    ("S3 StandbyActive", view_standby, scene_standby_actual, ["live-standby.jpg"]),
    ("S4 Ambient", view_ambient, scene_ambient_actual, ["live-ambient.jpg"]),
    ("S5 Listening", view_listening, scene_listening_actual, ["live-listening.jpg"]),
    ("S7 Speaking", view_speaking, scene_speaking_actual,
     ["live-speaking-1.jpg", "live-speaking-2.jpg"]),
]


def placeholder(title):
    img = Image.new("RGBA", (W, H), (10, 13, 22, 255))
    d = ImageDraw.Draw(img)
    center_text(d, 160, 104, title, F14, K_TEXT_TERTIARY)
    center_text(d, 160, 126, "未取得实机截图", F12, K_TEXT_TERTIARY)
    return img


def compose():
    gap, label_h, head_h = 20, 30, 44
    cols = 3
    out_w = gap + cols * (W + gap)
    out_h = head_h + len(SCENES) * (label_h + H + gap) + gap
    out = Image.new("RGB", (out_w, out_h), (5, 7, 14))
    od = ImageDraw.Draw(out)
    fh, fl = font(CN, 15), font(CN, 16)
    heads = ["目标规范（02-ui-spec §5）", "代码实际（HEAD 实现）", "实机截图（320×240）"]
    for c, head in enumerate(heads):
        od.text((gap + c * (W + gap), 12), head, font=fh, fill=K_TEXT_PRIMARY)
    os.makedirs(ACTUAL_DIR, exist_ok=True)

    for r, (title, target_fn, actual_fn, live_names) in enumerate(SCENES):
        y = head_h + r * (label_h + H + gap)
        actual = actual_fn()
        tag = title.split()[0].lower()
        actual.convert("RGB").save(os.path.join(ACTUAL_DIR, f"actual-{tag}.png"))
        if target_fn is not None:
            target = target_fn()
            target.convert("RGB").save(os.path.join(ACTUAL_DIR, f"spec-{tag}.png"))
        else:
            target = placeholder("规范未单列此场景")
            target.convert("RGB").save(os.path.join(ACTUAL_DIR, f"spec-{tag}.png"))
        live_path = next((os.path.join(ACTUAL_DIR, n) for n in live_names
                          if os.path.exists(os.path.join(ACTUAL_DIR, n))), None)
        live = (Image.open(live_path).convert("RGB").resize((W, H))
                if live_path else placeholder(title).convert("RGB"))
        od.text((gap, y + 4), title, font=fl, fill=(255, 255, 255))
        for c, im in enumerate((target.convert("RGB"), actual.convert("RGB"), live)):
            out.paste(im, (gap + c * (W + gap), y + label_h))
    out.save(OUT)
    print("wrote", OUT, out.size)


if __name__ == "__main__":
    compose()
