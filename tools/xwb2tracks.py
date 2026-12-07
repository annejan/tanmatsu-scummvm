#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes CD audio tracks for the classic Monkey Island 1 from the SE music.

The classic version in the Special Edition is the CD version, and its
music was CD audio. The Special Edition has that music in
audio/MusicOriginal.xwb, an XACT wave bank: 19 tracks in WMA, 6 in PCM.
ScummVM plays WMA from it in no build, so convert it once:

    tools/xwb2tracks.py MusicOriginal.xwb /path/to/monkey1

This writes track0.wav to track24.wav (about 59 MB). Put them next to
monkey1.000 and monkey1.001. ScummVM plays CD track N from trackN.wav,
and entry N of the bank is CD track N (engines/scumm/soundcd.cpp). The
files are IMA ADPCM at 22050 Hz: ScummVM reads them without any codec
library, and they are a quarter of the size of plain PCM.

Needs ffmpeg, which decodes the WMA (as xWMA).
"""
import os
import struct
import subprocess
import sys
import tempfile

# From Microsoft's xwbdump (DirectXTK): for WMA, the low 5 bits of the
# block-align field pick the block size, the high 3 bits the byte rate.
WMA_BLOCK_ALIGN = [929, 1487, 1280, 2230, 8917, 8192, 4459, 5945, 2304, 1536, 1485, 1008, 2731, 4096, 6827,
                   5462, 1280]
WMA_BYTES_PER_SEC = [12000, 24000, 4000, 6000, 8000, 20000, 2500]
CODEC_PCM, CODEC_XMA, CODEC_ADPCM, CODEC_WMA = range(4)


def read_bank(f):
    header = f.read(52)
    if header[:4] != b"WBND":
        sys.exit("Not an XACT wave bank (no WBND tag)")
    segments = [struct.unpack_from("<2I", header, 12 + 8 * i) for i in range(5)]
    f.seek(segments[0][0])
    _flags, count = struct.unpack("<2I", f.read(8))
    f.read(64)  # bank name
    entry_size = struct.unpack("<I", f.read(4))[0]
    f.seek(segments[1][0])
    entries = []
    for _ in range(count):
        e = f.read(entry_size)
        _flags_duration, fmt, offset, length = struct.unpack_from("<4I", e)
        entries.append((fmt, offset + segments[4][0], length))
    return entries


def riff(form, chunks):
    body = form + b"".join(tag + struct.pack("<I", len(data)) + data for tag, data in chunks)
    return b"RIFF" + struct.pack("<I", len(body)) + body


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    src, dest = sys.argv[1], sys.argv[2]
    os.makedirs(dest, exist_ok=True)
    tmp = tempfile.mkdtemp()
    with open(src, "rb") as f:
        for n, (fmt, offset, length) in enumerate(read_bank(f)):
            codec, channels = fmt & 3, (fmt >> 2) & 7
            rate, align, bits = (fmt >> 5) & 0x3FFFF, (fmt >> 23) & 0xFF, (fmt >> 31) & 1
            f.seek(offset)
            data = f.read(length)
            if codec == CODEC_PCM:
                width = 16 if bits else 8
                fmt_chunk = struct.pack("<HHIIHH", 1, channels, rate, rate * channels * width // 8,
                                        channels * width // 8, width)
                wave = riff(b"WAVE", [(b"fmt ", fmt_chunk), (b"data", data)])
            elif codec == CODEC_WMA:
                fmt_chunk = struct.pack("<HHIIHHH", 0x0161, channels, rate, WMA_BYTES_PER_SEC[align >> 5],
                                        WMA_BLOCK_ALIGN[align & 0x1F], 16, 0)
                wave = riff(b"XWMA", [(b"fmt ", fmt_chunk), (b"data", data)])
            else:
                print(f"track{n}: codec {codec} is not supported, left out")
                continue
            tmp_in = os.path.join(tmp, f"{n}.in")
            with open(tmp_in, "wb") as t:
                t.write(wave)
            out = os.path.join(dest, f"track{n}.wav")
            result = subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", tmp_in, "-ar", "22050", "-c:a",
                                     "adpcm_ima_wav", out], capture_output=True, text=True)
            os.remove(tmp_in)
            if result.returncode != 0:
                print(f"track{n}: ffmpeg failed: {result.stderr.strip()}")
                continue
            print(f"track{n}: {os.path.getsize(out)} bytes")
    os.rmdir(tmp)


if __name__ == "__main__":
    main()
