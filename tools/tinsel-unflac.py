#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
"""Turns the FLAC speech of Discworld 1 back into the original form.

Some copies of Discworld 1 have their ENGLISH.smp compressed with
ScummVM's compress_tinsel. This build has no FLAC, so the game has no
speech. The original form is raw 8-bit PCM at 22050 Hz; the FLAC data of
these copies is 8-bit too, so nothing is lost.

    tinsel-unflac.py GAME_DIR OUT_DIR

reads ENGLISH.idx and ENGLISH.smp in GAME_DIR and writes the new ones in
OUT_DIR. Needs ffmpeg.
"""
import os
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor


def decode(blob):
    return subprocess.run(
        ["ffmpeg", "-v", "error", "-f", "flac", "-i", "pipe:0",
         "-f", "u8", "-ac", "1", "-ar", "22050", "pipe:1"],
        input=blob, capture_output=True, check=True).stdout


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    src, dst = sys.argv[1:]
    idx = open(os.path.join(src, "ENGLISH.idx"), "rb").read()
    count = len(idx) // 4
    index = list(struct.unpack("<%dI" % count, idx[:count * 4]))
    if index[0] != 0x43414C46:  # "FLAC"
        sys.exit("ENGLISH.idx does not say FLAC: nothing to do")
    smp = open(os.path.join(src, "ENGLISH.smp"), "rb").read()

    # Each sample is a 32-bit length and the data; the index holds offsets.
    offsets = sorted(set(index[1:]))
    def sample(offset):
        length = struct.unpack_from("<I", smp, offset)[0]
        return decode(smp[offset + 4:offset + 4 + length])
    with ThreadPoolExecutor(os.cpu_count() or 4) as pool:
        pcm = list(pool.map(sample, offsets))

    out = bytearray()
    moved = {}
    for offset, data in zip(offsets, pcm):
        moved[offset] = len(out)
        out += struct.pack("<I", len(data)) + data
    index = [0] + [moved[o] for o in index[1:]]

    os.makedirs(dst, exist_ok=True)
    open(os.path.join(dst, "ENGLISH.smp"), "wb").write(out)
    open(os.path.join(dst, "ENGLISH.idx"), "wb").write(struct.pack("<%dI" % count, *index))
    print("%d samples, %d minutes of speech" % (len(offsets), sum(map(len, pcm)) // 22050 // 60))


if __name__ == "__main__":
    main()
