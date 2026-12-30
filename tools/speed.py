#!/usr/bin/env python3
"""Measures the speed goals of section 1.4 with both drivers, one after the other: speed.py [ROUNDS] [--shots]

Each case is a script at 2560x1440. What `clock` tells at its end is counted: how long the pictures took to make, on average
and at most. The two apps take turns, so that whatever else the computer does hits both. Of all rounds the median counts.
Without the old app, which is not in the repository, only the present one is measured.
"""
import os
import re
import statistics
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OLD = ROOT / "reference" / "drive-blood"
APPS = ({"old app": OLD} if OLD.exists() else {}) | {"C++": ROOT / "build" / "release" / "drive"}
WAY = "900 300 1300 1000 1700 400 2100 1100"
PAINT = "key 4\nto 300 300\ndown\npath 200 900 900 1500 300 2100 1000\nup\nkey 3\nto 400 1100\ndown\npath 200 1200 200 2000 900\nup\n"
WIDE = PAINT + "key 6\nto 262 17\ndown\nto 330 17\nup\n"  # the slider for the size, all the way
# A box of 2000 by 2000 places, painted full, and taken up as a whole.
BOX = "to 1280 720\nwheel -3\nkey 1\nkey r\nto 700 140\ndown\npath 100 1857 1297\nup\nkey enter\nkey g\n"
# The same frame with a gap in its right side.
OPEN = "to 1280 720\nwheel -3\nkey 1\n" + "".join(
    f"key n\nto {a} {b}\ndown\npath 60 {c} {d}\nup\nkey enter\nkey n\n"
    for a, b, c, d in ((700, 140, 1857, 140), (1857, 140, 1857, 600), (1857, 800, 1857, 1297), (1857, 1297, 700, 1297), (700, 1297, 700, 140))) + "key g\n"
PIECE = BOX + "to 1200 700\ndown\nup\nkey m\nkey a ctrl\n"
CASES = {
    # name: (the goal's mean and longest, what comes before, what is measured)
    "Ink stroke": (0.21, 6.6, "key 1\nto 300 700\ndown\n", f"path 2000 {WAY}\n"),
    "Airbrush": (0.30, 2.5, "key 4\nto 300 700\ndown\n", f"path 2000 {WAY}\n"),
    "Painting in a turned view": (0.21, 2.5, PAINT + "key ,\nkey ,\nkey 1\nto 300 700\ndown\n", f"path 2000 {WAY}\n"),
    "Turning the view": (1.6, 1.8, PAINT + "to 1900 720\nhold shift\ndown middle\n", "path 1500 1280 1300 700 720 1280 200 1900 700\n"),
    "Blend, 500 px wide": (1.8, 3.9, WIDE + "to 500 700\ndown\n", f"path 3000 {WAY}\n"),
    "Blend, 500 px wide, fast": (4.4, 7.0, WIDE + "to 500 700\ndown\n", f"path 500 {WAY}\n"),
    "Moving a piece of 2000x2000": (4.4, 11.6, PIECE + "to 1200 700\ndown\n", "path 1500 1500 900 1000 500 1300 800\nup\nwait 100\n"),
    "Resizing that piece": (5.4, 8.6, PIECE + "to 1870 1310\ndown\n", "path 1500 1500 1000 2100 1400 1600 1100\nup\nwait 100\n"),
    "Turning that piece": (7.1, 23, PIECE + "to 1278 101\ndown\n", "path 1500 1900 500 1800 900 1700 400\nup\nwait 100\n"),
    "Fill of a large place": (None, 29, BOX + "to 1200 700\n", "down\nup\n"),
    "Finding out that a place is open": (None, 19, OPEN + "to 1200 700\n", "down\nup\n"),
}


def measure(app, before, what, shot=None):
    with tempfile.TemporaryDirectory() as folder:
        script = Path(folder) / "script.txt"
        script.write_text(f"size 2560 1440 1\n{before}clock\n{what}clock\n" + (f"shot {shot}\n" if shot else ""))
        done = subprocess.run([APPS[app], script], cwd=folder, env=dict(os.environ, SDL_VIDEODRIVER="offscreen"), capture_output=True, text=True, check=True)
    found = re.findall(r"(\d+) pictures, ([\d.]+) ms each, the longest ([\d.]+) ms", done.stderr)[-1]
    return int(found[0]), float(found[1]), float(found[2])


def main():
    rounds = next((int(a) for a in sys.argv[1:] if a.isdigit()), 7)
    if "--shots" in sys.argv:
        for i, (name, (_, _, before, what)) in enumerate(CASES.items()):
            for app in APPS:
                measure(app, before, what, ROOT / "out" / f"speed-{i}-{app.replace(' ', '-')}.png")
        return
    names = " | ".join({"old app": "Present app"}.get(a, a) for a in APPS)
    print(f"| {'What':32} | Pictures | Goal | {names} | Goal, longest | {names} |\n|" + " --- |" * (4 + 2 * len(APPS)))
    for name, (mean, longest, before, what) in CASES.items():
        got = {app: [] for app in APPS}
        for _ in range(rounds):
            for app in APPS:
                got[app].append(measure(app, before, what))
        middle = {app: [statistics.median(v[k] for v in runs) for k in range(3)] for app, runs in got.items()}
        n = [int(middle[a][0]) for a in APPS]
        assert len(set(n)) == 1, n
        means = [f"{middle[a][1]:.2f}" if mean else "" for a in APPS]
        print(f"| {name:32} | {n[0]} | {mean or ''} | {' | '.join(means)} | {longest} | {' | '.join(f'{middle[a][2]:.1f}' for a in APPS)} |", flush=True)


main()
