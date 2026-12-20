#!/usr/bin/env python3
"""Generate Magic Lantern bitmap cropmarks for the Video OS HUD.

The 720x480 BMPs use ML palette indices directly. Index 0 is transparent;
indices 1/2 are warm white/black, 10 is gray, and 19 is the Video OS orange
accent.
Run from this repository root with a Python that has Pillow installed.
"""

from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont


ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "data" / "cropmks_videoos"
PALETTE_SOURCE = ROOT / "data" / "cropmks" / "CrssMtr2.bmp"
FONT_PATH = ROOT / "modules" / "lvgl_ui" / "fonts" / "RobotoCondensed-Medium.ttf"

W, H = 720, 480
BLACK = (0, 0, 0, 255)
WHITE = (235, 235, 235, 255)
ORANGE = (232, 109, 1, 255)
GRAY = (211, 211, 211, 255)

# ML's palette entries for colors we deliberately use.
MASK_INDEX = 0
WHITE_INDEX = 1
BLACK_INDEX = 2
ORANGE_INDEX = 19
GRAY_INDEX = 10


def label_pill(fg, shadow, xy, name, ratio, font, accent=True):
    """Name in white, ratio in gray, with a black halo and an orange tick."""
    draw_fg = ImageDraw.Draw(fg)
    draw_sh = ImageDraw.Draw(shadow)
    gap = 7
    name_w = round(draw_fg.textlength(name, font=font))
    ratio_xy = (xy[0] + name_w + gap, xy[1])

    # A solid black halo keeps both text colors legible over bright shots.
    for part, pos, color in ((name, xy, WHITE), (ratio, ratio_xy, GRAY)):
        draw_sh.text(pos, part, font=font, fill=BLACK, stroke_width=2, stroke_fill=BLACK)
        draw_fg.text(pos, part, font=font, fill=color)

    if accent:
        bar_x = xy[0] - 11
        draw_sh.line([(bar_x, xy[1] + 2), (bar_x, xy[1] + 18)], fill=BLACK, width=4)
        draw_fg.line([(bar_x, xy[1] + 2), (bar_x, xy[1] + 18)], fill=ORANGE, width=2)


def cropmarks(name, rect, title, ratio):
    left, top, right, bottom = rect
    fg = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    shadow = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    df = ImageDraw.Draw(fg)
    ds = ImageDraw.Draw(shadow)

    # Full active-frame boundary: high-contrast hairline over a black halo.
    ds.rectangle((left, top, right, bottom), outline=BLACK, width=3)
    df.rectangle((left, top, right, bottom), outline=WHITE, width=1)

    # Short orange corner brackets sit just inside the white frame.
    inset = 3
    length = 24
    corners = [
        (left + inset, top + inset, 1, 1),
        (right - inset, top + inset, -1, 1),
        (left + inset, bottom - inset, 1, -1),
        (right - inset, bottom - inset, -1, -1),
    ]
    for x, y, sx, sy in corners:
        for draw, color, width in ((ds, BLACK, 5), (df, ORANGE, 2)):
            draw.line([(x + sx * length, y), (x, y), (x, y + sy * length)], fill=color, width=width)

    # Small orange centre reticle with the same black halo.
    cx, cy = W // 2, H // 2
    for draw, color, width in ((ds, BLACK, 4), (df, ORANGE, 1)):
        draw.line([(cx - 8, cy), (cx + 8, cy)], fill=color, width=width)
        draw.line([(cx, cy - 8), (cx, cy + 8)], fill=color, width=width)

    font = ImageFont.truetype(str(FONT_PATH), 18)
    if name == "Academy":
        label_pill(fg, shadow, (56, 53), title, ratio, font)
    elif name == "Cinemascope":
        label_pill(fg, shadow, (14, 100), title, ratio, font)
    elif name == "Widescreen":
        label_pill(fg, shadow, (18, 50), title, ratio, font)
    elif name == "Square":
        label_pill(fg, shadow, (135, 53), title, ratio, font)
    elif name == "Vertical":
        label_pill(fg, shadow, (214, 53), title, ratio, font)

    return Image.alpha_composite(shadow, fg)


def to_ml_palette(rgba):
    """Convert RGBA art to an index-0-transparent BMP using ML palette indices."""
    source = Image.open(PALETTE_SOURCE).convert("P")
    palette = source.getpalette()
    rgba = np.asarray(rgba).astype(np.int32)
    alpha = rgba[:, :, 3]
    rgb = rgba[:, :, :3]

    # Anti-aliased text edges are flattened to the three deliberate palette
    # colours; ML's 8-bit overlay path does not alpha-blend the bitmap.
    candidates = np.array([
        (235, 235, 235),  # index 1: warm white
        (0, 0, 0),        # index 2: black halo
        (211, 211, 211),  # index 10: gray ratio
        (232, 109, 1),    # index 19: Video OS orange
    ], dtype=np.int32)
    colors = np.array([WHITE_INDEX, BLACK_INDEX, GRAY_INDEX, ORANGE_INDEX], dtype=np.uint8)
    dist = ((rgb[:, :, None, :] - candidates[None, None, :, :]) ** 2).sum(axis=3)
    indices = colors[dist.argmin(axis=2)]
    indices[alpha < 128] = MASK_INDEX

    image = Image.frombytes("P", (W, H), indices.astype(np.uint8).tobytes())
    image.putpalette(palette)
    return image


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    specs = [
        ("Academy", (31, 0, 689, 479), "ACADEMY", "1.37:1"),
        ("Cinemascope", (0, 89, 719, 390), "CINEMASCOPE", "2.39:1"),
        ("Square", (120, 0, 599, 479), "SQUARE", "1:1"),
        ("Vertical", (200, 0, 519, 479), "VERTICAL", "2:3"),
        ("Widescreen", (0, 38, 719, 442), "HD WIDESCREEN", "16:9"),
    ]
    for name, rect, title, ratio in specs:
        image = to_ml_palette(cropmarks(name, rect, title, ratio))
        path = OUT / f"{name}.bmp"
        image.save(path, format="BMP")
        print(f"{path}  {image.size[0]}x{image.size[1]}  8-bit indexed")


if __name__ == "__main__":
    main()
