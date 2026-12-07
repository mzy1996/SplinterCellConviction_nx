#!/usr/bin/env python3
"""hud_measure.py -- find the HUD's cyan controls in a screenshot.

    python3 tools/hud_measure.py <screenshot.png> [engineWxH]

The game draws its touch controls in one cyan, so a screenshot says exactly
where each control is. The screenshot is the window (1280x720) and the engine
renders 854x480, so a centre divides by the scale. The output is the data
config.ini [controls] is filled from.
"""
import sys
from collections import deque

import numpy as np
from PIL import Image


def mask_of(img):
    a = np.asarray(img.convert("RGB")).astype(int)
    r, g, b = a[:, :, 0], a[:, :, 1], a[:, :, 2]
    # The controls are a desaturated cyan (samples: 75,165,187 and 31,112,134);
    # the night scene is a darker blue with far less green over red.
    return (b > 100) & (g > 95) & (g - r > 52) & (b - r > 45) & (b >= g - 6)


def label(mask, step=4):
    """Connected components on a coarse grid; returns (n, x1, y1, x2, y2)."""
    h, w = mask.shape
    seen = np.zeros((h, w), dtype=bool)
    out = []
    for y0 in range(0, h, step):
        for x0 in range(0, w, step):
            if seen[y0, x0] or not mask[y0, x0]:
                continue
            q = deque([(x0, y0)])
            seen[y0, x0] = True
            x1 = x2 = x0
            y1 = y2 = y0
            n = 0
            while q:
                x, y = q.popleft()
                n += 1
                if x < x1: x1 = x
                if x > x2: x2 = x
                if y < y1: y1 = y
                if y > y2: y2 = y
                for dx in (-step, 0, step):
                    for dy in (-step, 0, step):
                        nx, ny = x + dx, y + dy
                        if 0 <= nx < w and 0 <= ny < h and not seen[ny, nx] and mask[ny, nx]:
                            seen[ny, nx] = True
                            q.append((nx, ny))
            out.append((n, x1, y1, x2, y2))
    # merge boxes that overlap or nearly touch: one control is often split by
    # its own dark interior
    merged = True
    while merged:
        merged = False
        for i in range(len(out)):
            for j in range(i + 1, len(out)):
                n1, ax1, ay1, ax2, ay2 = out[i]
                n2, bx1, by1, bx2, by2 = out[j]
                if ax1 - 5 <= bx2 and bx1 - 5 <= ax2 and ay1 - 5 <= by2 and by1 - 5 <= ay2:
                    out[i] = (n1 + n2, min(ax1, bx1), min(ay1, by1), max(ax2, bx2), max(ay2, by2))
                    del out[j]
                    merged = True
                    break
            if merged:
                break
    out.sort(reverse=True)
    return out


def main():
    path = sys.argv[1]
    ew, eh = 854, 480
    if len(sys.argv) > 2 and "x" in sys.argv[2]:
        ew, eh = map(int, sys.argv[2].split("x"))
    img = Image.open(path)
    W, H = img.size
    sx, sy = ew / W, eh / H
    print("%dx%d -> engine %dx%d (x%.4f)" % (W, H, ew, eh, sx))
    print("%7s %-18s %-16s %-14s" % ("px", "screenshot c", "engine c", "size (engine)"))
    for n, x1, y1, x2, y2 in label(mask_of(img)):
        if n < 120:
            continue
        cx, cy = (x1 + x2) / 2.0, (y1 + y2) / 2.0
        print("%7d (%4d,%4d)      (%4d,%4d)       %dx%d" %
              (n, cx, cy, cx * sx, cy * sy, (x2 - x1) * sx, (y2 - y1) * sy))


if __name__ == "__main__":
    main()
