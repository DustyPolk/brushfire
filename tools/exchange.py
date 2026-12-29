#!/usr/bin/env python3
"""Each app opens the drawings that the other one wrote: exchange.py [--drive PATH] FOLDER...

The folders are those of compare.py, with blood/ and cpp/ in them. A drawing that is opened and written again by the other
app has to hold the same as before, and both have to export the same picture of it.
"""
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import bloodraw_files  # noqa: E402

args = sys.argv[1:]
ours = ROOT / "build" / "gcc" / "drive"
if args[:1] == ["--drive"]:
    ours, args = Path(args[1]).resolve(), args[2:]
BLOOD = ROOT / "reference" / "drive-blood"


def open_and_write(driver, drawing, to):
    # `open` fits the view to nothing: it is a part of the file. So all of it has to come back.
    script = to / "script.txt"
    script.write_text(f"size 1280 800 1\nopen {drawing}\nclock\ndump again.bloodraw\nexport again.png\n")
    done = subprocess.run([driver, script], cwd=to, env=dict(os.environ, SDL_VIDEODRIVER="offscreen", HOME=str(to), XDG_STATE_HOME=str(to)),
                          capture_output=True, text=True, timeout=60)
    return done.returncode == 0 and "Could not" not in done.stderr, done.stderr.strip()


def check(job):
    drawing, reader = job
    with tempfile.TemporaryDirectory() as a, tempfile.TemporaryDirectory() as b:
        a, b = Path(a), Path(b)
        for driver, folder in ((reader, a), (ours if reader == BLOOD else BLOOD, b)):
            good, told = open_and_write(driver, drawing, folder)
            if not good:
                return f"{drawing}: {driver.name} says {told}"
        for x, y in ((drawing, a / "again.bloodraw"), (a / "again.bloodraw", b / "again.bloodraw")):
            found = list(bloodraw_files.differences(bloodraw_files.read(x), bloodraw_files.read(y)))
            # A picture is only written if there is paint.
            if found:
                return f"{drawing}: {found[:2]}"
        pictures = [f / "again.png" for f in (a, b)]
        if pictures[0].exists() != pictures[1].exists():
            return f"{drawing}: only one exports it"
        if pictures[0].exists():
            raw = [subprocess.run(["magick", p, "-depth", "8", "rgba:-"], capture_output=True, check=True).stdout for p in pictures]
            if raw[0] != raw[1]:
                return f"{drawing}: other pictures"


jobs = []
for folder in args:
    for p in sorted(Path(folder).resolve().glob("blood/*.bloodraw")):
        jobs.append((p, ours))
        jobs.append((p.parent.parent / "cpp" / p.name, BLOOD))
with ThreadPoolExecutor(max(2, (os.cpu_count() or 4) * 2 // 3)) as pool:
    bad = [r for r in pool.map(check, jobs) if r]
print("\n".join(bad[:20] + [f"{len(jobs)} drawings opened by the other app, {len(bad)} with a difference"]))
sys.exit(1 if bad or not jobs else 0)
