#!/usr/bin/env python3
"""Generate Magic Lantern bitmap cropmarks for the Video OS HUD.

The 720x480 BMPs use ML palette indices directly: index 0 is transparent and
index 8 is COLOR_RED. The active picture frame is a plain solid red rectangle.
Standard 90% action-safe and 80% title-safe frames sit inside it.

ML's 8-bit BMP path has only binary transparency; it cannot alpha-blend a
palette colour. The safe frames therefore approximate 25% opacity with a
periodic dither: exactly one red pixel in four along each axis.

Run from this repository root with a Python that has Pillow and numpy.
"""

from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw


ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "data" / "cropmks_videoos"
PALETTE_SOURCE = ROOT / "data" / "cropmks" / "CrssMtr2.bmp"

W, H = 720, 480
RED = (233, 39, 0, 255)  # ML palette index 8, COLOR_RED
MASK_INDEX = 0
RED_INDEX = 8
SAFE_PERCENTAGES = (90, 80)  # action-safe, title-safe


def safe_rect(rect, percent):
    """Return a centred percent-sized copy of an inclusive rectangle."""
    left, top, right, bottom = rect
    width = right - left + 1
    height = bottom - top + 1
    new_w = round(width * percent / 100)
    new_h = round(height * percent / 100)
    x = left + (width - new_w) // 2
    y = top + (height - new_h) // 2
    return (x, y, x + new_w - 1, y + new_h - 1)


def cropmarks(rect):
    """Solid red picture-frame rectangle plus dithered red safe frames."""
    fg = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    draw = ImageDraw.Draw(fg)
    draw.rectangle(rect, outline=RED, width=2)

    # Build a one-pixel mask for both safe frames, then apply the 25% dither.
    safe = Image.new("L", (W, H), 0)
    safe_draw = ImageDraw.Draw(safe)
    for percent in SAFE_PERCENTAGES:
        safe_draw.rectangle(safe_rect(rect, percent), outline=255, width=1)

    fg_px = fg.load()
    safe_px = safe.load()
    for y in range(H):
        for x in range(W):
            if safe_px[x, y] and (x - y) % 4 == 0:
                fg_px[x, y] = RED
    return fg


def to_ml_palette(rgba):
    """Convert RGBA art to an index-0-transparent BMP using ML palette indices."""
    palette = Image.open(PALETTE_SOURCE).convert("P").getpalette()
    rgba = np.asarray(rgba)
    indices = np.zeros((H, W), dtype=np.uint8)
    indices[rgba[:, :, 3] > 0] = RED_INDEX
    image = Image.frombytes("P", (W, H), indices.tobytes())
    image.putpalette(palette)
    return image


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    specs = [
        ("Academy", (31, 0, 689, 479)),
        ("Cinemascope", (0, 89, 719, 390)),
        ("Square", (120, 0, 599, 479)),
        ("Vertical", (225, 0, 494, 479)),
        ("Widescreen", (0, 38, 719, 442)),
    ]
    for name, rect in specs:
        image = to_ml_palette(cropmarks(rect))
        path = OUT / f"{name}.bmp"
        image.save(path, format="BMP")
        print(f"{path}  {image.size[0]}x{image.size[1]}  8-bit indexed")


if __name__ == "__main__":
    main()
