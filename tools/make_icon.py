#!/usr/bin/env python3
"""make_icon.py -- the launcher's icon, taken from the game's own APK.

    python3 tools/make_icon.py [--apk PATH] [--size N] [--background black]

The launcher NRO carries a 256x256-or-so JPEG as its HOME-menu icon
(`nroasset` wants a square JPEG). This port uses the game's own
`res/drawable/icon.png`: Sam Fisher's face with the "Tom Clancy's / HD /
Splinter Cell Conviction" lettering, 170x170 RGBA with the corners punched
out. JPEG has no alpha, so the transparent corners are composited onto black --
which is what the sibling ports' icons look like on the HOME menu -- and the
upscale is sharpened a little, because 170 px is small for 512.

Needs Pillow:  pip install pillow

The resulting file is checked in (`launcher/icon.jpg`), so a build works
without Pillow; only regenerating it needs the module.
"""
import argparse
import io
import os
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = os.path.dirname(HERE)

DEFAULT_SOURCES = [
    os.path.join(PORT, "work", "apk", "res", "drawable", "icon.png"),
    os.path.join(PORT, "work", "apk.zip", "res", "drawable", "icon.png"),
]
ICON_ENTRY = "res/drawable/icon.png"


def find_png(apk, path):
    """The icon's bytes, from the extracted APK, the zip, or the APK itself."""
    if path:
        if not os.path.exists(path):
            sys.exit("make_icon.py: %s not found" % path)
        if path.lower().endswith((".png", ".apk")):
            if path.lower().endswith(".png"):
                return open(path, "rb").read()
            with zipfile.ZipFile(path) as z:
                return z.read(ICON_ENTRY)
        return open(path, "rb").read()
    for cand in DEFAULT_SOURCES:
        if os.path.exists(cand):
            return open(cand, "rb").read()
    # The APK itself, extracted or not.
    for name in os.listdir(PORT):
        if name.lower().endswith(".apk"):
            with zipfile.ZipFile(os.path.join(PORT, name)) as z:
                try:
                    return z.read(ICON_ENTRY)
                except KeyError:
                    continue
    sys.exit("make_icon.py: no %s found; run the APK extraction first "
             "(tools/make_icon.py --apk <the game's.apk>)" % ICON_ENTRY)


def parse_colour(text):
    text = text.strip()
    if text == "black" or not text:
        return (0, 0, 0)
    if text == "white":
        return (255, 255, 255)
    if text.startswith("#") and len(text) == 7:
        return (int(text[1:3], 16), int(text[3:5], 16), int(text[5:7], 16))
    sys.exit("make_icon.py: bad --background %r (black, white or #rrggbb)" % text)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--apk", help="the game's APK (or its extracted icon.png)")
    ap.add_argument("--size", type=int, default=512, help="the square's side (default 512)")
    ap.add_argument("--background", default="black",
                    help="what the transparent corners become: black, white or #rrggbb")
    ap.add_argument("--out", default=os.path.join(PORT, "launcher", "icon.jpg"))
    ap.add_argument("--quality", type=int, default=92)
    args = ap.parse_args()

    try:
        from PIL import Image, ImageFilter
    except ImportError:
        sys.exit("make_icon.py: Pillow is not installed (pip install pillow)")

    data = find_png(args.apk, args.apk and not args.apk.lower().endswith(".apk")
                    and args.apk or None)
    im = Image.open(io.BytesIO(data)).convert("RGBA")
    w, h = im.size

    # A square canvas of the game's own size, the icon centred on it, then the
    # upscale: the icon is square already (170x170), so this only guards a
    # drawable that is not.
    side = max(w, h)
    flat = Image.new("RGB", (side, side), parse_colour(args.background))
    flat.paste(im, ((side - w) // 2, (side - h) // 2), im)

    big = flat.resize((args.size, args.size), Image.LANCZOS)
    # 170 px upscaled needs its edges back; a light unsharp mask does that
    # without the halos a stronger one leaves on the lettering.
    big = big.filter(ImageFilter.UnsharpMask(radius=2, percent=60, threshold=3))
    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    big.save(args.out, "JPEG", quality=args.quality, optimize=True)
    print("%s: %dx%d from %dx%d, %d bytes" % (args.out, args.size, args.size, w, h,
                                              os.path.getsize(args.out)))


if __name__ == "__main__":
    main()
