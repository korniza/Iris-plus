#!/usr/bin/env python3
"""Rasterize native/packaging/data2g.svg (HF) and iris-plus.svg (FM) into the shipped icon formats.

    tools/gen_icons.py [data2g|iris-plus]...

    data2g.ico     Windows: the .exe resource (data2g.rc.in) and NSIS
    data2g.icns    macOS: Contents/Resources, named by CFBundleIconFile
    icons/*.png    freedesktop hicolor sizes (Linux menus, AppImage)

and the same for iris-plus, plus its Android launcher icons (native/android-app/android-fm).

Committed, so a build needs neither librsvg nor Pillow. Not a CI gate:
rasterizer output is not byte-stable across librsvg versions. Each size is
rendered from the vector rather than downscaled (SSTVAE's lesson: a 16 px
reduction of a large render is a blur).

Needs rsvg-convert and Pillow.
"""

import subprocess
import sys
from io import BytesIO
from pathlib import Path

from PIL import Image

PKG = Path(__file__).resolve().parent.parent / "native" / "packaging"
ANDROID_FM = PKG.parent / "android-app" / "android-fm" / "res"
ANDROID_SIZES = {"mdpi": 48, "hdpi": 72, "xhdpi": 96, "xxhdpi": 144, "xxxhdpi": 192}
PNG_SIZES = (16, 24, 32, 48, 64, 128, 256, 512)
ICO_SIZES = (16, 24, 32, 48, 64, 128, 256)
ICNS_SIZES = (16, 32, 64, 128, 256, 512, 1024)


def render(name, size):
    png = subprocess.run(["rsvg-convert", "-w", str(size), "-h", str(size), str(PKG / f"{name}.svg")],
                         check=True, stdout=subprocess.PIPE).stdout
    return Image.open(BytesIO(png)).convert("RGBA")


def write(name):
    images = {s: render(name, s) for s in sorted({*PNG_SIZES, *ICO_SIZES, *ICNS_SIZES})}
    (PKG / "icons").mkdir(exist_ok=True)
    for s in PNG_SIZES:
        images[s].save(PKG / "icons" / f"{name}-{s}.png", optimize=True)
    images[256].save(PKG / f"{name}.ico", sizes=[(s, s) for s in ICO_SIZES],
                     append_images=[images[s] for s in ICO_SIZES])
    images[1024].save(PKG / f"{name}.icns", append_images=[images[s] for s in ICNS_SIZES[:-1]])


def main():
    for name in sys.argv[1:] or ("data2g", "iris-plus"):
        write(name)
    for density, size in ANDROID_SIZES.items():
        (ANDROID_FM / f"mipmap-{density}").mkdir(parents=True, exist_ok=True)
        render("iris-plus", size).save(ANDROID_FM / f"mipmap-{density}" / "ic_launcher.png", optimize=True)
    print(f"wrote icons under {PKG}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
