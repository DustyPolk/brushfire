#!/usr/bin/env python3
"""Rescue copies of both apps: rescue.py [--drive PATH]

A driver paints and ends as if it crashed (`die`) or as if the session ended (`leave`), and is started again to bring the
drawing back. Both apps have to give the same drawing, the same names of files but for the ending, and the same notes.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import brushfire_files  # noqa: E402

OURS = Path(sys.argv[2]).resolve() if sys.argv[1:2] == ["--drive"] else ROOT / "build" / "gcc" / "drive"
APPS = {"blood": ROOT / "reference" / "drive-blood", "cpp": OURS}
SIZE = "size 1280 800 1\n"
ENDING = {"blood": ".bloodraw", "cpp": ".brushfire"}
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
    (folder / "script.txt").write_text(SIZE + script.replace("NEW_LAYER", NEW_LAYER[app]).replace(".brushfire", ENDING[app]))
    env = dict(os.environ, SDL_VIDEODRIVER="offscreen", HOME=str(folder), XDG_STATE_HOME=str(folder))
    done = subprocess.run([APPS[app], folder / "script.txt"], cwd=folder, env=env, capture_output=True, text=True, timeout=60)
    if done.returncode:
        raise SystemExit(f"{app}: ended with {done.returncode}: {done.stderr}")
    return re.sub(r"\d+ pictures.*?ms; ", "", done.stderr.replace("Wish.", "")).replace(str(folder), "").replace(ENDING[app], ".brushfire").splitlines()


def names(folder):
    """The names of the copies, with P for the number and the start of a process."""
    return sorted(re.sub(r"\d+-\d+", "P", p.name).replace(ENDING["blood"], ".brushfire") for p in (folder / "state").glob("*"))


def same(what, a, b):
    global bad
    found = list(brushfire_files.differences(brushfire_files.read(a), brushfire_files.read(b)))
    if found:
        bad += 1
        print(f"  {what}: {found[:3]}")


def equal(what, results):
    global bad
    if len(set(map(str, results.values()))) != 1:
        bad += 1
        print(f"  {what} differs:", *(f"\n    {k}: {v}" for k, v in results.items()))


def both(name, scenario):
    """Runs a scenario with each app. What it gives back has to be the same for both."""
    results = {}
    with tempfile.TemporaryDirectory() as base:
        for app in APPS:
            folder = Path(base) / app
            folder.mkdir()
            results[app] = scenario(folder, app)
        equal(name, results)
    print(f"{name}: {next(iter(results.values()))}")


def crash(folder, app):
    told = run(app, folder, "rescue state\n" + PAINT + "wait 11000\ndump before.brushfire\ndie\n")
    left = names(folder)
    told += run(app, folder, "rescue state\nclock\ndump after.brushfire\ndie\n")
    same(app, folder / f"before{ENDING[app]}", folder / f"after{ENDING[app]}")
    return told, left, names(folder)


def crash_while_resting(folder, app):
    # The second stroke comes within 10 seconds, so it is not in the copy.
    run(app, folder, "rescue state\nto 200 200\ndown\npath 50 400 300\nup\ndump first.brushfire\nto 300 500\ndown\npath 50 600 300\nup\ndie\n")
    told = run(app, folder, "rescue state\nclock\ndump after.brushfire\ndie\n")
    n = len(brushfire_files.read(folder / f"after{ENDING[app]}")["layers"][0]["tiles"])
    return told, n


def session(folder, app):
    # In the middle of a stroke, which is a part of the drawing.
    told = run(app, folder, "rescue state\n" + PAINT + "to 100 100\ndown\npath 50 500 700\nleave before.brushfire\n")
    left = names(folder)
    told += run(app, folder, "rescue state\nclock\ndump after.brushfire\nleave last.brushfire\n")
    same(app, folder / f"before{ENDING[app]}", folder / f"after{ENDING[app]}")
    return told, left, names(folder)


def of_a_file(folder, app):
    told = run(app, folder, "rescue state\nto 200 200\ndown\npath 50 400 300\nup\nsave cat\nclock\n" + PAINT + "wait 11000\ndump before.brushfire\ndie\n")
    # It comes back with its file, and saving goes there. After that there is no copy any more.
    told += run(app, folder, "rescue state\nclock\ndump after.brushfire\nsave cat.brushfire\nclock\nwait 100\ndie\n")
    same(app, folder / f"before{ENDING[app]}", folder / f"after{ENDING[app]}")
    same(f"{app}, saved", folder / f"before{ENDING[app]}", folder / f"cat{ENDING[app]}")
    return told, names(folder)


def tried(folder, app):
    # An app that ends right after it brought the drawing back leaves a copy with two names. It is not tried again.
    run(app, folder, "rescue state\n" + PAINT + "wait 11000\ndie\n")
    copy = next((folder / "state").glob("*"))
    copy.rename(copy.with_name("4000001-1.4000002-1" + ENDING[app]))
    told = run(app, folder, "rescue state\nclock\ndump after.brushfire\n")
    left = names(folder)
    told += run(app, folder, f"rescue state\nopen {folder}/state/4000001-1.4000002-1.brushfire\nclock\ndump opened.brushfire\ndie\n")
    return told, left, len(brushfire_files.read(folder / f"opened{ENDING[app]}")["layers"])


def damaged(folder, app):
    run(app, folder, "rescue state\n" + PAINT + "wait 11000\ndie\n")
    copy = next((folder / "state").glob("*"))
    copy.write_bytes(copy.read_bytes()[:5000])
    return run(app, folder, "rescue state\nclock\ndie\n"), names(folder)


for name, scenario in [("a crash", crash), ("a crash 10 seconds after no copy", crash_while_resting), ("the end of the session", session),
                       ("a drawing with a file", of_a_file), ("a copy that was tried", tried), ("a damaged copy", damaged)]:
    both(name, scenario)
print(f"{bad} differences")
sys.exit(1 if bad else 0)
