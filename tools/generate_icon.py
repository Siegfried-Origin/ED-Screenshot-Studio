#!/usr/bin/env python3
"""Generates the application icon (src/resources/icon.ico and icon.png).

The icon is a four-pointed star on a dark rounded tile. The very same
geometry is drawn at runtime in the title bar by drawAppIcon(), see
src/app/AppIcon.cpp: keep both in sync when changing the design.

Requires Pillow. Usage: python tools/generate_icon.py
"""

import math
from pathlib import Path

from PIL import Image, ImageDraw

# Geometry, relative to the icon size (same values as in AppIcon.cpp).
TILE_ROUNDING = 0.22
STAR_RADIUS   = 0.40

# The outline of the star is a superellipse, |x|^p + |y|^p = 1: the lower
# the exponent, the thinner the points.
STAR_EXPONENT = 0.55
STAR_SEGMENTS = 64

# Colors (same values as in AppIcon.cpp).
TILE_COLOR = (18, 21, 28, 255)
STAR_COLOR = (255, 122, 0, 255)

# Sizes embedded in the .ico: 16 to 48 pixels at 100% to 200% scaling, then
# the large sizes used by the Explorer.
ICO_SIZES = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]
PNG_SIZE = 256

# Each size is rendered on its own, supersampled, rather than downscaled from
# the largest one.
SUPERSAMPLING = 8

OUTPUT_DIR = Path(__file__).resolve().parent.parent / "src" / "resources"


def render(size):
    full = size * SUPERSAMPLING

    image = Image.new("RGBA", (full, full), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)

    # Tile
    draw.rounded_rectangle(
        (0, 0, full - 1, full - 1),
        radius=TILE_ROUNDING * full,
        fill=TILE_COLOR,
    )

    # Star
    center = 0.5 * full
    radius = STAR_RADIUS * full
    points = []

    for i in range(STAR_SEGMENTS):
        angle = 2.0 * math.pi * i / STAR_SEGMENTS
        c = math.cos(angle)
        s = math.sin(angle)

        points.append((
            center + radius * math.copysign(abs(c) ** (2.0 / STAR_EXPONENT), c),
            center + radius * math.copysign(abs(s) ** (2.0 / STAR_EXPONENT), s),
        ))

    draw.polygon(points, fill=STAR_COLOR)

    return image.resize((size, size), Image.Resampling.LANCZOS)


def main():
    OUTPUT_DIR.mkdir(parents=True, exist_ok=True)

    images = [render(size) for size in ICO_SIZES]

    # Pillow picks, for each requested size, the matching appended image.
    images[-1].save(
        OUTPUT_DIR / "icon.ico",
        sizes=[(size, size) for size in ICO_SIZES],
        append_images=images[:-1],
    )

    render(PNG_SIZE).save(OUTPUT_DIR / "icon.png")

    print(f"Generated icon.ico and icon.png in {OUTPUT_DIR}")


if __name__ == "__main__":
    main()
