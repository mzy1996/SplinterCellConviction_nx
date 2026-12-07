#!/usr/bin/env python3
"""hud_dump.py -- the HUD control records of a Gameloft .array layout.

    python3 tools/hud_dump.py <HUD1.array> [name-filter]

The layouts are Gameloft's serialized arrays: length-prefixed ASCII names
followed by int32 fields. The tail of a record carries the control's position,
so the port's touch mapping can be derived from the data instead of guessed
from a screenshot.

The design space differs per game (Modern Combat 2's is 1024x600); this port's
data is authored for the Xperia Play's 854x480, which is also the size the
engine is told it renders at, so a position here is a pixel the engine knows.
MIT.
"""
import struct
import sys

DESIGN_W, DESIGN_H = 854, 480


def records(data):
    """Every length-prefixed printable name with the int32s that follow it."""
    out = []
    i, n = 0, len(data)
    while i + 8 < n:
        ln = struct.unpack_from("<I", data, i)[0]
        if 3 <= ln <= 40 and i + 4 + ln + 64 <= n:
            name = data[i + 4:i + 4 + ln]
            if all(0x20 <= c <= 0x7E for c in name):
                vals = list(struct.unpack_from("<16i", data, i + 4 + ln))
                out.append((name.decode("ascii"), vals))
                i += 4 + ln
                continue
        i += 1
    return out


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else "gameloft/games/GloftR6HP/data/menus/HUD1.array"
    want = sys.argv[2].lower() if len(sys.argv) > 2 else None
    data = open(path, "rb").read()
    recs = records(data)
    print("%d records in %s" % (len(recs), path))
    for name, vals in recs:
        if want and want not in name.lower():
            continue
        x, y = vals[13], vals[14]
        ok = 0 <= x <= DESIGN_W and 0 <= y <= DESIGN_H and (x or y)
        print("%-28s %s  x=%-4d y=%-4d   %s" %
              (name, " ".join("%d" % v for v in vals), x, y, "POS" if ok else ""))


if __name__ == "__main__":
    main()
