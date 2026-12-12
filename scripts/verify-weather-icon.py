"""Compute the ink box of every WeatherIconWidget kind at a given size.

Mirrors the integer arithmetic in main/display/rich_ui/weather_icon.cc so the
numbers quoted in comments and docs are measured, not guessed.

Usage: python tmp/measure_weather_icon.py [size]
"""
import sys

size = int(sys.argv[1]) if len(sys.argv) > 1 else 56


def cdiv(a, b):  # C++ integer division for non-negative operands
    return a // b


def sun(s):
    d = cdiv(s * 2, 5)
    return [(cdiv(s, 8), cdiv(s, 10), d, d)]


def cloud(s):
    y = cdiv(s, 2)
    return [
        (cdiv(s, 7), y, cdiv(s * 3, 5), cdiv(s, 5)),
        (cdiv(s * 2, 5), y - cdiv(s, 8), cdiv(s, 3), cdiv(s, 3)),
        (cdiv(s, 4), y - cdiv(s, 10), cdiv(s, 3), cdiv(s, 3)),
    ]


def rain(s):
    y = cdiv(s * 7, 10)
    return [(cdiv(s, 3) + i * cdiv(s, 6), y, cdiv(s, 16), cdiv(s, 5)) for i in range(3)]


def snow(s):
    dot = cdiv(s, 9)
    y = cdiv(s * 7, 10)
    return [(cdiv(s, 3) + i * cdiv(s, 6), y, dot, dot) for i in range(3)]


def fog(s):
    y = cdiv(s * 3, 4)
    h = max(2, cdiv(s, 24))
    return [(cdiv(s, 6) + i * cdiv(s, 12), y + i * cdiv(s, 12), cdiv(s * 2, 3), h)
            for i in range(3)]


def thunder(s):
    x = cdiv(s, 2)
    y = cdiv(s * 2, 3)
    return [(x, y, cdiv(s, 8), cdiv(s, 4)),
            (x - cdiv(s, 12), y + cdiv(s, 5), cdiv(s, 5), cdiv(s, 8))]


def unknown(s):
    d = cdiv(s, 3)
    return [(d, d, d, d)]


KINDS = [
    ("kSunny", sun(size)),
    ("kPartlyCloudy", sun(size) + cloud(size)),
    ("kCloudy", cloud(size)),
    ("kFog", cloud(size) + fog(size)),
    ("kDrizzle", cloud(size) + rain(size)),
    ("kRain", cloud(size) + rain(size)),
    ("kSnow", cloud(size) + snow(size)),
    ("kThunder", cloud(size) + thunder(size)),
    ("kUnknown", unknown(size)),
]

print(f"size={size}  (x2/y2 are exclusive, matching TrimToInk)")
tallest = 0
for name, parts in KINDS:
    x1 = min(p[0] for p in parts)
    y1 = min(p[1] for p in parts)
    x2 = max(p[0] + p[2] for p in parts)
    y2 = max(p[1] + p[3] for p in parts)
    tallest = max(tallest, y2 - y1)
    print(f"  {name:16s} ink x {x1:3d}..{x2:3d} y {y1:3d}..{y2:3d}   "
          f"trimmed {x2 - x1:3d} x {y2 - y1:3d}")
print(f"tallest trimmed height = {tallest}")
