#!/usr/bin/env python3
"""Runs scripts through the present app's driver and through ours, and compares all that comes out.

    compare.py [--drive PATH] [--keep] SCRIPT...
    compare.py [--drive PATH] [--keep] --random FROM TO       with scripts made up by random_script.py
    compare.py [--drive PATH] [--keep] --pieces FROM TO       the same, mostly about taking up parts of a layer
    compare.py [--drive PATH] [--keep] --opened FROM TO       the same without any painting, on drawings of the present app

Since the brushes work like those of Photoshop, only the last kind has to come out the same: strokes, shapes and fills look
different on purpose, and the panels are at other places, so that clicks of the other scripts miss what they aimed at.

Drawings and exported pictures have to hold the same pixels. The present app has math functions of its own, whose last bit
is another one than glibc's for some numbers: so places may differ by a billionth, and pixels by 1 of 255. That is counted
as "rounding", apart from what is the same. Screenshots (files named shot*) may differ a little at the
edges of letters. What `clock` tells has to be the same, but for the times. The files go to out/compare/NAME/{blood,cpp};
those of random scripts only stay there if something differs, or with --keep.
"""
import os
import re
import shutil
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(HERE))
import bloodraw_files  # noqa: E402
import random_script  # noqa: E402
import shots  # noqa: E402

OUT = ROOT / "out" / "compare"
BLOOD = ROOT / "reference" / "drive-blood"


def run(driver, script, folder):
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    env = dict(os.environ, SDL_VIDEODRIVER="offscreen", HOME=str(folder), XDG_STATE_HOME=str(folder))
    try:
        done = subprocess.run([driver, script], cwd=folder, env=env, capture_output=True, text=True, timeout=100)
    except subprocess.TimeoutExpired:
        return ["it did not end"]
    told = done.stderr.replace("wish Wish.", "wish ")
    told = re.sub(r"[\d.]+ ms each, the longest [\d.]+ ms", "T", told)
    return told.splitlines() + ([f"ended with {done.returncode}"] if done.returncode else [])


def picture(path):
    head = open(path, "rb").read(26)
    w, h, _, color = struct.unpack(">IIBB", head[16:26])
    raw = subprocess.run(["magick", path, "-depth", "8", "rgba:-"], capture_output=True, check=True).stdout
    return {"kind": "png", "w": w, "h": h, "parts": 4, "color": color, "pixels": np.frombuffer(raw, np.uint8).reshape(h, w * 4)}


def unpacked(png):
    size = struct.unpack(">II", png[16:24])
    return size, subprocess.run(["magick", "png:-", "-depth", "8", "rgba:-"], input=png, capture_output=True, check=True).stdout


def rounding(x, y):
    """Makes y the same as x where only rounding is between them, and tells how much that was."""
    seen = []

    def near(a, b):
        return a != b and len(a) == len(b) and all(abs(p - q) <= 1e-9 * max(1, abs(p)) for p, q in zip(a, b))

    def pixels(a, b, what):
        if a.shape != b.shape or (a == b).all():
            return b
        p, q = (np.frombuffer(v.tobytes(), np.uint8).astype(int) for v in (a, b))
        if np.abs(p - q).max() > 1:
            return b
        seen.append(f"{what}: {(a != b).sum()} pixels by 1 of 255")
        return a

    if x["kind"] != y["kind"]:
        return seen
    if x["kind"] == "png":
        y["pixels"] = pixels(x["pixels"], y["pixels"], "picture")
        return seen
    if near(x["camera"], y["camera"]):
        seen.append("camera")
        y["camera"] = x["camera"]
    for i, j in zip(x["refs"], y["refs"]):
        if near(i["pose"], j["pose"]):
            seen.append("pose")
            j["pose"] = i["pose"]
    for i, j in zip(x["layers"], y["layers"]):
        for key in i["tiles"].keys() & j["tiles"].keys():
            j["tiles"][key] = pixels(i["tiles"][key], j["tiles"][key], f"tile {key}")
    return seen


def compare_files(a, b, small):
    if "shot" in a.name or "window" in a.name:
        text, blocks = shots.compare(a, b, a.parent.parent / ("both-" + a.name))
        return [f"{text}, first at {blocks[0][0]}, {blocks[0][1]}"] if blocks else []
    if a.suffix == ".png":
        x, y = picture(a), picture(b)
        small += [f"{a.name}: {t}" for t in rounding(x, y)]
        return ([f"color type {x['color']} and {y['color']}"] if x["color"] != y["color"] else []) + list(bloodraw_files.differences(x, y))
    if a.suffix == ".bloodraw":
        x, y = bloodraw_files.read(a), bloodraw_files.read(b)
        # An image from a file that is not compressed is kept as a PNG, which the apps pack in other ways.
        for i, j in zip(x["refs"], y["refs"]):
            if i["image"] != j["image"] and i["image"][:4] == j["image"][:4] == b"\x89PNG":
                i["image"], j["image"] = unpacked(i["image"]), unpacked(j["image"])
        small += [f"{a.name}: {t}" for t in rounding(x, y)]
        return list(bloodraw_files.differences(x, y))
    return []


# Here an area can be selected where nothing can be taken up, so what is said then is not the same.
NOTHING_UP = re.compile("“[^”]*” is locked, so nothing on it can be moved|There is nothing of “[^”]*” in there")


def without_notes(blood, cpp):
    if len(blood) != len(cpp):
        return blood, cpp
    bare = [[re.sub('note ".*"', "note", x) for x in pair] if NOTHING_UP.search(pair[0]) else pair for pair in zip(blood, cpp)]
    return [a for a, _ in bare], [b for _, b in bare]


def compare(name, script, driver, throwaway):
    base = OUT / name
    shutil.rmtree(base, ignore_errors=True)
    base.mkdir(parents=True)
    kept = base / "script.txt"
    kept.write_text(script)
    told = [run(d, kept, base / side) for d, side in ((BLOOD, "blood"), (driver, "cpp"))]
    told = without_notes(*told)
    problems, small = [], []
    problems += [f"stopped: {t[-2:]}" for t in told if t and (t[-1].startswith("ended with") or t[-1] == "it did not end")]
    if told[0] != told[1]:
        at = next((i for i, (a, b) in enumerate(zip(*told)) if a != b), min(map(len, told)))
        problems.append(f"told line {at + 1}: {told[0][at:at + 1]} and {told[1][at:at + 1]}")
    files = [{p.relative_to(base / side) for p in (base / side).rglob("*") if p.is_file()} for side in ("blood", "cpp")]
    # Copies of what is not saved are named after the process.
    files = [{p for p in f if p.suffix in (".png", ".bloodraw") and "rescue" not in p.parts} for f in files]
    for p in sorted(files[0] ^ files[1]):
        problems.append(f"{p}: only from {'the present app' if p in files[0] else 'ours'}")
    for p in sorted(files[0] & files[1]):
        problems += [f"{p}: {d}" for d in compare_files(base / "blood" / p, base / "cpp" / p, small)[:3]]
    if not problems and throwaway:
        shutil.rmtree(base)
    return len(files[0] & files[1]), len(told[0]), problems, small


def main():
    args = sys.argv[1:]
    driver, keep = ROOT / "build" / "gcc" / "drive", False
    while args and args[0] in ("--drive", "--keep"):
        if args.pop(0) == "--keep":
            keep = True
        else:
            driver = Path(args.pop(0)).resolve()
    shared = OUT / "shared"
    if not (shared / "photo.jpg").exists():
        random_script.make_pictures(shared)
    for script, drawing in (("tour", "tour"), ("layers", "moved")):
        if not (shared / f"{drawing}.bloodraw").exists():
            told = run(BLOOD, ROOT / "scripts" / f"{script}.txt", OUT / "made" / script)
            shutil.copy(OUT / "made" / script / f"{drawing}.bloodraw", shared)
    kinds = {"--random": random_script.script, "--pieces": random_script.piece_script, "--opened": random_script.opened_script}
    if args and args[0] in kinds:
        make = kinds[args[0]]
        jobs = [(f"{args[0][2:]}-{n}", make(n), not keep) for n in range(int(args[1]), int(args[2]))]
    else:
        jobs = [(Path(p).stem, Path(p).read_text(), False) for p in args]
    if not jobs:
        sys.exit(__doc__)
    files = lines = bad = rounded = 0
    with ThreadPoolExecutor(max(2, (os.cpu_count() or 4) * 2 // 3)) as pool:
        for (name, _, _), (n, told, problems, small) in zip(jobs, pool.map(lambda j: compare(j[0], j[1], driver, j[2]), jobs)):
            files, lines, bad = files + n, lines + told, bad + bool(problems)
            rounded += bool(small) and not problems
            if small:
                print(f"{name}: rounding: {'; '.join(small[:3])}")
            if problems:
                print(f"{name}: DIFFERS")
                for p in problems[:8]:
                    print("   ", p)
            elif len(jobs) <= 20:
                print(f"{name}: same, {n} files and {told} lines of clock")
    print(f"{len(jobs)} scripts: {len(jobs) - bad - rounded} the same to the last bit, {rounded} but for rounding, {bad} differ; {files} files and {lines} lines of clock compared")
    sys.exit(1 if bad else 0)


main()
