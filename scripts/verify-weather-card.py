"""Measure the weather card's vertical text bands against the card box.

Usage: python tmp/verify-weather-card.py <capture.jpg>

Prints the ink bands inside the weather card, their distance from the card's
top and bottom edges, and whether the top and bottom margins are balanced.
"""
import sys

from PIL import Image

path = sys.argv[1] if len(sys.argv) > 1 else "tmp/captures/ambient-fix-03.jpg"
im = Image.open(path).convert("RGB")
px = im.load()
w, h = im.size

CARD_X0, CARD_X1 = 197, 306


def lum(p):
    return 0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2]


def is_stroke(p):
    r, g, b = p
    return r < 90 and 30 < g < 100 and 40 < b < 130 and b > g > r


# locate the card's top and bottom border rows in the card's x band
rows = []
for y in range(h):
    c = sum(1 for x in range(CARD_X0, CARD_X1) if is_stroke(px[x, y]))
    if c > 20:
        rows.append(y)
top_edge, bottom_edge = rows[0], rows[-1]
print(f"card border rows: top={top_edge} bottom={bottom_edge} h={bottom_edge - top_edge + 1}")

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

inner_h = CARD_Y1 - CARD_Y0 + 1
for b in bands:
    print(f"  ink abs {b[0]:3d}..{b[1]:3d}  top margin {b[0] - CARD_Y0:3d}  "
          f"bottom margin {CARD_Y1 - b[1]:3d}")

if bands:
    first = bands[0][0] - CARD_Y0
    last = CARD_Y1 - bands[-1][1]
    print(f"\ntop margin={first}px  bottom margin={last}px  "
          f"imbalance={abs(first - last)}px  (card inner height {inner_h})")
    print("BALANCED" if abs(first - last) <= 3 else "NOT BALANCED")
    gaps = [bands[i + 1][0] - bands[i][1] - 1 for i in range(len(bands) - 1)]
    print("gaps between bands:", gaps)
