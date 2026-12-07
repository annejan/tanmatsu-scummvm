#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
"""Takes the classic game out of a Special Edition or Remastered data file.

The Special Editions of Monkey Island 1 and 2 (Monkey1.pak, monkey2.pak)
and Day of the Tentacle Remastered (tenta.cle) are Double Fine "KAPL"
files. They hold the classic game in classic/en/. ScummVM can read the
whole file, but that is 0.5 to 2.7 GB; the classic files are 5 to 280 MB.
The format is the one ScummVM reads in engines/scumm/file_engine.cpp,
ScummPAKFile::readIndex().

    tools/pak.py list    Monkey1.pak [prefix]
    tools/pak.py extract Monkey1.pak classic/ /path/to/monkey1
    tools/pak.py extract tenta.cle   classic/ /path/to/tentacle
    tools/pak.py extract tenta.cle   maniac/  /path/to/tentacle/maniac

The last line gives the Maniac Mansion that Day of the Tentacle runs on
Ed's computer: put it in a folder "maniac" in the game's folder.
File names are written in lower case, without their folder.
"""
import os
import struct
import sys


def read_index(f):
    header = f.read(40)
    if header[:4] != b"KAPL":
        sys.exit("Not a Double Fine pak file (no KAPL tag)")
    _version, _index_start, entries_at, names_at, data_at, _index_size, entries_size = struct.unpack_from(
        "<7I", header, 4)
    f.seek(names_at)
    names = f.read(1 << 24)
    entries = []
    pos = 0
    for i in range(entries_size // 20):
        f.seek(entries_at + i * 20)
        start, _name_at, length = struct.unpack("<3I", f.read(12))
        end = names.index(b"\0", pos)
        entries.append((names[pos:end].decode("latin-1"), start + data_at, length))
        pos = end + 1
    return entries


def main():
    if len(sys.argv) < 3 or sys.argv[1] not in ("list", "extract"):
        sys.exit(__doc__)
    mode, pak = sys.argv[1], sys.argv[2]
    prefix = sys.argv[3].lower() if len(sys.argv) > 3 else ""
    with open(pak, "rb") as f:
        entries = [e for e in read_index(f) if e[0].lower().startswith(prefix)]
        if mode == "list":
            for name, _start, length in entries:
                print(f"{length:11d} {name}")
            return
        if len(sys.argv) < 5:
            sys.exit("extract needs a prefix and a destination folder")
        dest = sys.argv[4]
        os.makedirs(dest, exist_ok=True)
        for name, start, length in entries:
            out = os.path.join(dest, name.rsplit("/", 1)[-1].lower())
            f.seek(start)
            with open(out, "wb") as o:
                left = length
                while left:
                    chunk = f.read(min(left, 1 << 20))
                    o.write(chunk)
                    left -= len(chunk)
            print(f"{length:11d} {out}")


if __name__ == "__main__":
    main()
