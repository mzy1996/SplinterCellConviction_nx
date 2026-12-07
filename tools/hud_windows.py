#!/usr/bin/env python3
"""hud_windows.py -- measure one HUD control per screenshot region.

    python3 tools/hud_windows.py <screenshot.png>

Each control is looked for in a window around where it is expected, and the
cyan pixels inside that window give its centre and size. The window keeps a
busy night scene out of the measurement, which a whole-frame cluster cannot.

Output is what config.ini [controls] is filled from: screenshot pixels and the
engine pixels they map to (the engine renders 854x480 into a 1280x720 window).
"""
import sys

import numpy as np
from PIL import Image

# name, window centre, window half-size (screenshot pixels)
WINDOWS = [
    ("stick",   190, 565, 90),
    ("weapon", 1200,  45, 90),
    ("grenade", 1155, 172, 80),
    ("crouch",   40, 675, 70),
    ("sprint",  810, 690, 80),
    ("aim",    1245, 690, 70),
]


def main():
    path = sys.argv[1]
    ew, eh = 854, 480
    img = Image.open(path).convert("RGB")
    a = np.asarray(img).astype(int)
    H, W = a.shape[:2]
    sx, sy = ew / W, eh / H
    print("%dx%d -> %dx%d" % (W, H, ew, eh))
    for name, cx, cy, half in WINDOWS:
        x0, x1 = max(0, cx - half), min(W, cx + half)
        y0, y1 = max(0, cy - half), min(H, cy + half)
        win = a[y0:y1, x0:x1]
        r, g, b = win[:, :, 0], win[:, :, 1], win[:, :, 2]
        m = (g - r > 40) & (b > 90) & (g > 80) & (b >= g - 10)
        n = int(m.sum())
        if n < 40:
            print("%-8s window (%4d,%4d) +-%d: only %d cyan px" % (name, cx, cy, half, n))
            continue
        ys, xs = np.nonzero(m)
        mx, my = xs.mean() + x0, ys.mean() + y0
        bx0, bx1 = xs.min() + x0, xs.max() + x0
        by0, by1 = ys.min() + y0, ys.max() + y0
        print("%-8s %5d px  centre (%4d,%4d) -> engine (%4d,%4d)   bbox %3dx%3d -> %2dx%2d" %
              (name, n, mx, my, mx * sx, my * sy, bx1 - bx0, by1 - by0,
               (bx1 - bx0) * sx, (by1 - by0) * sy))


if __name__ == "__main__":
    main()
