"""Measure the weather card's vertical text bands against the card box.

Usage: python scripts/verify-weather-card.py <capture.jpg> [--expect-height 184]

Prints the ink bands inside the weather card, their distance from the card's
top and bottom edges, and whether the top and bottom margins are balanced.

The card is found by its 1 px stroke in the x band x=197..306, so the script
measures whatever box happens to be there. If a different object occupies that
band -- the quick panel is the common case, it draws over the ambient scene --
the reported "card" is not the weather card at all. That produced a confident
but meaningless "NOT BALANCED" once, so the height is checked against the
expected 184 px and the run aborts instead of reporting a verdict.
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


# locate the card's top and bottom border rows in the card's x band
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
