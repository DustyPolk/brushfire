#!/usr/bin/env python3
"""Rescue copies of both apps: rescue.py [--drive PATH]

One driver paints and ends as if it crashed (`die`) or as if the session ended (`leave`), and the other one, or itself, brings
the drawing back. All four pairs have to give the same drawing, the same names of files and the same notes.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import bloodraw_files  # noqa: E402

OURS = Path(sys.argv[2]).resolve() if sys.argv[1:2] == ["--drive"] else ROOT / "build" / "gcc" / "drive"
APPS = {"blood": ROOT / "reference" / "drive-blood", "cpp": OURS}
SIZE = "size 1280 800 1\n"
NEW_LAYER = {"blood": "1086 594", "cpp": "1086 628"}  # where the button is
PAINT = """key 3
to 200 200
down
path 100 400 300 700 220
up
to NEW_LAYER
down
up
to 300 400
down
path 100 420 300 380 520
up
key ,
"""
bad = 0


def run(app, folder, script):
    (folder / "script.txt").write_text(SIZE + script.replace("NEW_LAYER", NEW_LAYER[app]))
    env = dict(os.environ, SDL_VIDEODRIVER="offscreen", HOME=str(folder), XDG_STATE_HOME=str(folder))
    done = subprocess.run([APPS[app], folder / "script.txt"], cwd=folder, env=env, capture_output=True, text=True, timeout=60)
    if done.returncode:
        raise SystemExit(f"{app}: ended with {done.returncode}: {done.stderr}")
    return re.sub(r"\d+ pictures.*?ms; ", "", done.stderr.replace("Wish.", "")).replace(str(folder), "").splitlines()


def names(folder):
    """The names of the copies, with P for the number and the start of a process."""
    return sorted(re.sub(r"\d+-\d+", "P", p.name) for p in (folder / "state").glob("*"))


def same(what, a, b):
    global bad
    found = list(bloodraw_files.differences(bloodraw_files.read(a), bloodraw_files.read(b)))
    if found:
        bad += 1
        print(f"  {what}: {found[:3]}")


def equal(what, results):
    global bad
    if len(set(map(str, results.values()))) != 1:
        bad += 1
        print(f"  {what} differs:", *(f"\n    {k}: {v}" for k, v in results.items()))


def both(name, scenario):
    """Runs a scenario with all pairs of apps. What it gives back has to be the same for all of them."""
    results = {}
    with tempfile.TemporaryDirectory() as base:
        for first in APPS:
            for second in APPS:
                folder = Path(base) / f"{first}-{second}"
                folder.mkdir()
                results[f"{first}, then {second}"] = scenario(folder, first, second)
        equal(name, results)
    print(f"{name}: {next(iter(results.values()))}")


def crash(folder, first, second):
    told = run(first, folder, "rescue state\n" + PAINT + "wait 11000\ndump before.bloodraw\ndie\n")
    left = names(folder)
    told += run(second, folder, "rescue state\nclock\ndump after.bloodraw\ndie\n")
    same(f"{first}, {second}", folder / "before.bloodraw", folder / "after.bloodraw")
    return told, left, names(folder)


def crash_while_resting(folder, first, second):
    # The second stroke comes within 10 seconds, so it is not in the copy.
    run(first, folder, "rescue state\nto 200 200\ndown\npath 50 400 300\nup\ndump first.bloodraw\nto 300 500\ndown\npath 50 600 300\nup\ndie\n")
    told = run(second, folder, "rescue state\nclock\ndump after.bloodraw\ndie\n")
    n = len(bloodraw_files.read(folder / "after.bloodraw")["layers"][0]["tiles"])
    return told, n


def session(folder, first, second):
    # In the middle of a stroke, which is a part of the drawing.
    told = run(first, folder, "rescue state\n" + PAINT + "to 100 100\ndown\npath 50 500 700\nleave before.bloodraw\n")
    left = names(folder)
    told += run(second, folder, "rescue state\nclock\ndump after.bloodraw\nleave last.bloodraw\n")
    same(f"{first}, {second}", folder / "before.bloodraw", folder / "after.bloodraw")
    return told, left, names(folder)


def of_a_file(folder, first, second):
    told = run(first, folder, "rescue state\nto 200 200\ndown\npath 50 400 300\nup\nsave cat\nclock\n" + PAINT + "wait 11000\ndump before.bloodraw\ndie\n")
    # It comes back with its file, and saving goes there. After that there is no copy any more.
    told += run(second, folder, "rescue state\nclock\ndump after.bloodraw\nsave cat.bloodraw\nclock\nwait 100\ndie\n")
    same(f"{first}, {second}", folder / "before.bloodraw", folder / "after.bloodraw")
    same(f"{first}, {second}, saved", folder / "before.bloodraw", folder / "cat.bloodraw")
    return told, names(folder)


def tried(folder, first, second):
    # An app that ends right after it brought the drawing back leaves a copy with two names. It is not tried again.
    run(first, folder, "rescue state\n" + PAINT + "wait 11000\ndie\n")
    copy = next((folder / "state").glob("*"))
    copy.rename(copy.with_name("4000001-1.4000002-1.bloodraw"))
    told = run(second, folder, "rescue state\nclock\ndump after.bloodraw\n")
    left = names(folder)
    told += run(second, folder, f"rescue state\nopen {folder}/state/4000001-1.4000002-1.bloodraw\nclock\ndump opened.bloodraw\ndie\n")
    return told, left, len(bloodraw_files.read(folder / "opened.bloodraw")["layers"])


def damaged(folder, first, second):
    run(first, folder, "rescue state\n" + PAINT + "wait 11000\ndie\n")
    copy = next((folder / "state").glob("*"))
    copy.write_bytes(copy.read_bytes()[:5000])
    return run(second, folder, "rescue state\nclock\ndie\n"), names(folder)


for name, scenario in [("a crash", crash), ("a crash 10 seconds after no copy", crash_while_resting), ("the end of the session", session),
                       ("a drawing with a file", of_a_file), ("a copy that was tried", tried), ("a damaged copy", damaged)]:
    both(name, scenario)
print(f"{bad} differences")
sys.exit(1 if bad else 0)
