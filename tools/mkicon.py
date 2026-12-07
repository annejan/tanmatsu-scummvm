#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: CC0-1.0
"""Draws the app icons: a mouse pointer over a speech bubble. Original art."""
import sys
from PIL import Image, ImageDraw

def icon(size):
    s = 4  # draw large, then scale down
    n = size * s
    img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    u = n / 64
    d.rounded_rectangle([2 * u, 2 * u, 62 * u, 62 * u], radius=12 * u, fill=(20, 40, 90, 255))
    # speech bubble
    d.rounded_rectangle([8 * u, 10 * u, 56 * u, 38 * u], radius=8 * u, fill=(250, 240, 200, 255))
    d.polygon([(16 * u, 36 * u), (14 * u, 48 * u), (26 * u, 37 * u)], fill=(250, 240, 200, 255))
    for i, x in enumerate((20, 32, 44)):
        d.ellipse([(x - 3) * u, 21 * u, (x + 3) * u, 27 * u], fill=(20, 40, 90, 255))
    # pointer
    pts = [(34, 30), (34, 58), (41, 51), (46, 61), (51, 59), (46, 49), (56, 49)]
    d.polygon([(x * u, y * u) for x, y in pts], fill=(255, 255, 255, 255), outline=(0, 0, 0, 255), width=int(2 * u))
    return img.resize((size, size), Image.LANCZOS)

if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "metadata"
    for size in (16, 32, 64):
        icon(size).save(f"{out}/icon{size}.png")
