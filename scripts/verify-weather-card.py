"""测量天气卡内各行文字的纵向墨迹带，并与卡片边框对比。

用法：python scripts/verify-weather-card.py <capture.jpg> [--expect-height 184]

输出天气卡内的墨迹带、它们距卡片上沿和下沿的距离，以及上下余量是否均衡。

卡片是靠 x=197..306 这条带里的 1 px 描边找到的，所以脚本量到的其实是恰好落在
那里的任意一个盒子。如果别的对象占了这条带——最常见的是快捷面板，它会画在
环境场景之上——那么报出来的「卡片」根本不是天气卡。这种情况曾给出过一次
自信但毫无意义的 "NOT BALANCED"，所以这里把高度与预期的 184 px 核对，
不符就直接中止，而不是给出一个结论。
"""
import sys

from PIL import Image

EXPECTED_H = 184
args = [a for a in sys.argv[1:] if not a.startswith("--")]
path = args[0] if args else "tmp/captures/card-head-ambient-182450-1.jpg"
for i, a in enumerate(sys.argv):
    if a == "--expect-height" and i + 1 < len(sys.argv):
        EXPECTED_H = int(sys.argv[i + 1])

im = Image.open(path).convert("RGB")
px = im.load()
w, h = im.size

CARD_X0, CARD_X1 = 197, 306


def lum(p):
    return 0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2]


def is_stroke(p):
    r, g, b = p
    return r < 90 and 30 < g < 100 and 40 < b < 130 and b > g > r


# 在卡片的 x 带内定位上下两条边框所在的行
rows = []
for y in range(h):
    c = sum(1 for x in range(CARD_X0, CARD_X1) if is_stroke(px[x, y]))
    if c > 20:
        rows.append(y)

if not rows:
    sys.exit(f"FAIL: no stroke rows in x={CARD_X0}..{CARD_X1}; "
             f"is this an ambient-mode frame at all? ({path})")

top_edge, bottom_edge = rows[0], rows[-1]
card_h = bottom_edge - top_edge + 1
print(f"card border rows: top={top_edge} bottom={bottom_edge} h={card_h}")

if card_h != EXPECTED_H:
    sys.exit(
        f"FAIL: box height {card_h} px, expected {EXPECTED_H} px.\n"
        f"      Something other than the weather card occupies x={CARD_X0}..{CARD_X1} "
        f"-- the quick panel draws over the ambient scene, and a toast or the "
        f"standby scene can also land here.\n"
        f"      Check /state (quick_panel_open must be false, scene must be "
        f"ambient) and re-capture before trusting any measurement.\n"
        f"      Pass --expect-height N if a different card size is intended."
    )

CARD_Y0, CARD_Y1 = top_edge, bottom_edge

bands = []
cur = None
for y in range(CARD_Y0 + 1, CARD_Y1):
    n = sum(1 for x in range(CARD_X0, CARD_X1) if lum(px[x, y]) > 55)
    if n:
        cur = [y, y] if cur is None else [cur[0], y]
    elif cur:
        bands.append(cur)
        cur = None
if cur:
    bands.append(cur)

for b in bands:
    print(f"  ink abs {b[0]:3d}..{b[1]:3d}  top margin {b[0] - CARD_Y0:3d}  "
          f"bottom margin {CARD_Y1 - b[1]:3d}")

if not bands:
    sys.exit("FAIL: card box found but it contains no ink at all.")

first = bands[0][0] - CARD_Y0
last = CARD_Y1 - bands[-1][1]
print(f"\ntop margin={first}px  bottom margin={last}px  "
      f"imbalance={abs(first - last)}px  (card inner height {card_h})")
print("BALANCED" if abs(first - last) <= 3 else "NOT BALANCED")
gaps = [bands[i + 1][0] - bands[i][1] - 1 for i in range(len(bands) - 1)]
print("gaps between bands:", gaps)
