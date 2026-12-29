#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
"""Plays an autorun.txt of a test build (components/scummvm/port/autorun.h)
with a ScummVM for the PC, on a virtual X screen, and keeps its pictures.

    autorun_pc.py --scummvm ./scummvm --game-dir path/to/game --out shots/
        [--data dists/engine-data] [--preload heapcount.so] autorun.txt

Needs Xvfb, xdotool and ImageMagick's import.
"""
import argparse
import os
import shutil
import signal
import subprocess
import sys
import time

KEYS = {"UP": "Up", "DOWN": "Down", "LEFT": "Left", "RIGHT": "Right", "HOME": "Home", "PAGEUP": "Prior",
        "RETURN": "Return", "ESC": "Escape", "SPACE": "space", "TAB": "Tab", "F1": "F1", "F2": "F2",
        "F5": "F5", "F7": "F7"}
SCREEN_W, SCREEN_H = 1024, 768


def main():
    p = argparse.ArgumentParser()
    p.add_argument("script")
    p.add_argument("--scummvm", required=True)
    p.add_argument("--game-dir", required=True)
    p.add_argument("--out", required=True)
    p.add_argument("--data")
    p.add_argument("--preload")
    p.add_argument("--display", default=":87")
    p.add_argument("--size", default="320x200", help="the game's picture")
    p.add_argument("--opt", action="append", default=[], help="an extra option for scummvm")
    a = p.parse_args()
    out = os.path.abspath(a.out)
    shutil.rmtree(out + "/home", ignore_errors=True)
    os.makedirs(out + "/home/saves")
    # No question before a game that ScummVM calls unstable.
    with open(out + "/home/scummvm.ini", "w") as f:
        f.write("[scummvm]\nenable_unsupported_game_warning=false\n")
    gw, gh = map(int, a.size.split("x"))

    # -noreset: without it the pointer goes back to the middle when xdotool,
    # the only client so far, leaves.
    xvfb = subprocess.Popen(["Xvfb", a.display, "-screen", "0", f"{SCREEN_W}x{SCREEN_H}x24", "-nolisten", "tcp", "-noreset"],
                            stderr=subprocess.DEVNULL)
    game = None
    try:
        for _ in range(50):
            time.sleep(0.2)
            if subprocess.run(["xdotool", "getdisplaygeometry"], env=dict(os.environ, DISPLAY=a.display),
                              capture_output=True).returncode == 0:
                break
        env = dict(os.environ, DISPLAY=a.display, SDL_VIDEODRIVER="x11", SDL_AUDIODRIVER="dummy", HOME=out + "/home",
                   XDG_CONFIG_HOME=out + "/home", XDG_DATA_HOME=out + "/home")
        env.pop("WAYLAND_DISPLAY", None)
        cmd = [os.path.abspath(a.scummvm), f"--config={out}/home/scummvm.ini", f"--savepath={out}/home/saves",
               f"--path={os.path.abspath(a.game_dir)}", "--auto-detect", "--gfx-mode=opengl", "--no-fullscreen", "--stretch-mode=stretch", *a.opt]
        if a.data:
            cmd.insert(1, f"--extrapath={os.path.abspath(a.data)}")
        if a.preload:
            env["LD_PRELOAD"] = os.path.abspath(a.preload)
        # OpenGL (Mesa's, in software): the surfacesdl mode often stops at the
        # start with "SDL_BlitSurface failed", before a game has a cursor.
        # The pointer waits outside the window.
        subprocess.run(["xdotool", "mousemove", str(SCREEN_W - 1), str(SCREEN_H - 1)],
                       env=dict(os.environ, DISPLAY=a.display), check=False)
        log = open(out + "/log.txt", "w")
        game = subprocess.Popen(cmd, env=env, stdout=log, stderr=subprocess.STDOUT)

        def x(*args):
            subprocess.run(["xdotool", *args], env=dict(env, LD_PRELOAD=""), check=False)

        # The window takes the size of the game's picture, in the corner.
        time.sleep(4)
        found = subprocess.run(["xdotool", "search", "--name", "."], env=dict(env, LD_PRELOAD=""), text=True,
                               capture_output=True).stdout.split()
        for window in found:
            size = subprocess.run(["xdotool", "getwindowgeometry", window], env=dict(env, LD_PRELOAD=""), text=True,
                                  capture_output=True).stdout
            if f"{gw}x{gh}" in size:
                x("windowmove", window, "0", "0")
                continue
            x("windowsize", window, str(gw), str(gh))
            x("windowmove", window, "0", "0")

        for line in open(a.script):
            f = line.split(None, 2)
            if not f or not f[0].isdigit():
                continue
            time.sleep(int(f[0]) / 1000)
            what, arg = f[1], f[2].strip() if len(f) > 2 else ""
            if game.poll() is not None:
                print(f"scummvm ended with {game.returncode} before: {line.strip()}")
                return 1
            if what in ("key", "down", "up"):
                name = KEYS.get(arg, arg)
                x({"key": "key", "down": "keydown", "up": "keyup"}[what], name)
            elif what == "power" and arg == "1":
                x("key", "ctrl+F5")  # ScummVM's menu, as the power button on the badge
            elif what == "move":
                mx, my = map(int, arg.split())
                x("mousemove", str(mx), str(my))
            elif what in ("click", "rclick"):
                x("click", "1" if what == "click" else "3")
            elif what == "shot":
                subprocess.run(["import", "-window", "root", "-crop", f"{gw}x{gh}+0+0", "+repage", f"{out}/{arg}.png"], env=dict(env, LD_PRELOAD=""))
            elif what == "quit":
                break
        return 0
    finally:
        if game and game.poll() is None:
            game.send_signal(signal.SIGTERM)
            try:
                game.wait(10)
            except subprocess.TimeoutExpired:
                game.kill()
        xvfb.terminate()


if __name__ == "__main__":
    sys.exit(main())
