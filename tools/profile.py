#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
"""Turn a debug build's /sd/scummvm/profile.bin into a list of functions.

profile.bin holds the addresses core 0 (ScummVM's) was running, 1000 a
second, as little-endian 32-bit words (components/scummvm/port/profiler.c).
Addresses from 0x48000000 are in the engine plugin that was loaded: give its
.plg.elf with --plugin.

    tools/profile.py profile.bin build/tanmatsu/application.elf \
        --plugin build/tanmatsu/plugins/zvision.plg.elf [--top 40]
"""
import argparse
import collections
import os
import struct
import subprocess
import sys

ADDR2LINE = os.path.expanduser(
    "~/.espressif/tools/riscv32-esp-elf/esp-14.2.0_20241119/riscv32-esp-elf/bin/riscv32-esp-elf-addr2line")
PLUGIN_BASE = 0x48000000
PLUGIN_SIZE = 4 * 1024 * 1024


def names(elf, addrs):
    """Function name for each address, from addr2line."""
    if not addrs:
        return {}
    out = subprocess.run([ADDR2LINE, "-f", "-C", "-e", elf] + [hex(a) for a in addrs],
                         capture_output=True, text=True, check=True).stdout.splitlines()
    return {a: out[2 * i] for i, a in enumerate(addrs)}


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("profile")
    p.add_argument("app_elf")
    p.add_argument("--plugin", help="the .plg.elf of the engine that ran")
    p.add_argument("--top", type=int, default=40)
    a = p.parse_args()

    data = open(a.profile, "rb").read()
    samples = struct.unpack("<%dI" % (len(data) // 4), data[:len(data) // 4 * 4])
    counts = collections.Counter(samples)
    in_plugin = [x for x in counts if PLUGIN_BASE <= x < PLUGIN_BASE + PLUGIN_SIZE]
    in_app = [x for x in counts if x not in set(in_plugin)]
    where = names(a.app_elf, in_app)
    if a.plugin:
        where.update({x: "[plugin] " + n for x, n in names(a.plugin, in_plugin).items()})
    else:
        where.update({x: "[plugin]" for x in in_plugin})

    by_function = collections.Counter()
    for x, n in counts.items():
        by_function[where.get(x, "??")] += n
    total = len(samples)
    print("%d samples, %.1f s" % (total, total / 1000.0))
    for name, n in by_function.most_common(a.top):
        print("%6.2f%%  %6d  %s" % (100.0 * n / total, n, name))


if __name__ == "__main__":
    sys.exit(main())
