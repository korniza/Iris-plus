#!/usr/bin/env python3
"""Rasterize native/packaging/qrq-delta.svg into the shipped icon formats.

    tools/gen_icons.py

    qrq-delta.ico     Windows: the .exe resource (qrq-delta.rc.in) and NSIS
    qrq-delta.icns    macOS: Contents/Resources, named by CFBundleIconFile
    icons/*.png    freedesktop hicolor sizes (Linux menus, AppImage)

and the FM app's Android launcher icons (native/android-app/android-fm).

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
    write("qrq-delta")
    for density, size in ANDROID_SIZES.items():
        (ANDROID_FM / f"mipmap-{density}").mkdir(parents=True, exist_ok=True)
        render("qrq-delta", size).save(ANDROID_FM / f"mipmap-{density}" / "ic_launcher.png", optimize=True)
    print(f"wrote icons under {PKG}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
