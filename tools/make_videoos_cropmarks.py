#!/usr/bin/env python3
"""Generate Magic Lantern bitmap cropmarks for the Video OS HUD.

The 720x480 BMPs use ML palette indices directly. Index 0 is transparent;
indices 1/2 are warm white/black and 62 is gray. Each guide is the familiar
pro-monitor pattern: frame rectangle, centre crosshair and centre-edge nubs.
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
GRAY = (152, 152, 152, 255)

# ML's palette entries for colors we deliberately use.
MASK_INDEX = 0
WHITE_INDEX = 1
BLACK_INDEX = 2
GRAY_INDEX = 62


def label_pill(fg, shadow, xy, name, ratio, font):
    """Name in white, ratio in gray, with a black halo."""
    draw_fg = ImageDraw.Draw(fg)
    draw_sh = ImageDraw.Draw(shadow)
    gap = 7
    name_w = round(draw_fg.textlength(name, font=font))
    ratio_xy = (xy[0] + name_w + gap, xy[1])

    # A solid black halo keeps both text colors legible over bright shots.
    for part, pos, color in ((name, xy, WHITE), (ratio, ratio_xy, GRAY)):
        draw_sh.text(pos, part, font=font, fill=BLACK, stroke_width=2, stroke_fill=BLACK)
        draw_fg.text(pos, part, font=font, fill=color)

def cropmarks(name, rect, title, ratio):
    left, top, right, bottom = rect
    fg = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    shadow = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    df = ImageDraw.Draw(fg)
    ds = ImageDraw.Draw(shadow)

    # Full active-frame boundary: high-contrast hairline over a black halo.
    ds.rectangle((left, top, right, bottom), outline=BLACK, width=3)
    df.rectangle((left, top, right, bottom), outline=WHITE, width=1)

    # Standard pro-monitor centre marks: a crosshair and a short inward nub at
    # the midpoint of every frame edge.
    cx, cy = W // 2, H // 2
    nub = 16
    centre_marks = [
        ((cx, top), (cx, top + nub)),
        ((cx, bottom - nub), (cx, bottom)),
        ((left, cy), (left + nub, cy)),
        ((right - nub, cy), (right, cy)),
        ((cx - 18, cy), (cx + 18, cy)),
        ((cx, cy - 18), (cx, cy + 18)),
    ]
    for draw, color, width in ((ds, BLACK, 4), (df, WHITE, 2)):
        for start, end in centre_marks:
            draw.line([start, end], fill=color, width=width)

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
        (152, 152, 152),  # index 62: gray ratio
    ], dtype=np.int32)
    colors = np.array([WHITE_INDEX, BLACK_INDEX, GRAY_INDEX], dtype=np.uint8)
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
        ("Vertical", (225, 0, 494, 479), "VERTICAL", "9:16"),
        ("Widescreen", (0, 38, 719, 442), "HD WIDESCREEN", "16:9"),
    ]
    for name, rect, title, ratio in specs:
        image = to_ml_palette(cropmarks(name, rect, title, ratio))
        path = OUT / f"{name}.bmp"
        image.save(path, format="BMP")
        print(f"{path}  {image.size[0]}x{image.size[1]}  8-bit indexed")


if __name__ == "__main__":
    main()
