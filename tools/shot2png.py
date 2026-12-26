#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes a PNG of a shot-<name>.565 of a test run (port/autorun.h).

    shot2png.py shot-title.565 [...]
"""
import struct
import sys

from PIL import Image

for name in sys.argv[1:]:
    data = open(name, "rb").read()
    w, h = struct.unpack_from("<HH", data)
    if len(data) != 4 + w * h * 2:
        sys.exit(f"{name}: {len(data)} bytes, not a {w}x{h} picture")
    rgb = bytearray()
    for (p,) in struct.iter_unpack("<H", data[4:]):
        rgb += bytes((p >> 11 << 3, (p >> 5 & 63) << 2, (p & 31) << 3))
    Image.frombytes("RGB", (w, h), bytes(rgb)).save(name.rsplit(".", 1)[0] + ".png")
