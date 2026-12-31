#!/usr/bin/env python3
"""Paints the Mona Lisa of the README and films it: portrait.py [FOLDER]

No hand drew her. Before each pass, this looks at what is on the canvas, compares it with a model, and plans strokes where the two differ. The app
paints them with its own brushes, the widest first. Then come the hair, the gold thread, stars and sparks, and around her a wall and a frame.
Without a folder, all of it goes to out/portrait/. Copy mona-lisa.mp4, mona-lisa.webp and portrait.jpg from there to docs/. framed.jpg is the last
view without the window, for other uses.

The model is tools/portrait/model.webp. Its face follows a photo of Leonardo's painting, which is in the public domain. The colors are those of the
first trailer, and the rest is made up. In maps.png beside it, red tells what a place is, green how much detail it needs, and blue how far it is
from the outline of the hair (0) to the face (1).

It needs what trailer.py needs, and OpenCV for Python. Places are those of the canvas. She is 2190 by 2580 pixels large.
"""
import math
import os
import subprocess
import sys
from pathlib import Path
from typing import NamedTuple

import cv2
import numpy as np

import trailer
from trailer import DRIVE, FLAME, FPS, NEVER, ROOT, Film, letters, ramp, run, way

DATA = Path(__file__).resolve().parent / "portrait"
W, H = 2190, 2580
FACE = (948, 1035)
BACK, CLOTH, HAIR, SKIN = range(4)  # what a place is

HAIR_COLORS = [(0, "#1a0b20"), (0.2, "#3a1430"), (0.45, "#7a2a33"), (0.7, "#c4502e"), (0.9, "#f08a42"), (1, "#ffc27a")]
GROUND = ["2b1b4f", "3a1f57", "4b2262", "6b2a5c", "8f3553", "b1453f", "8a3148", "4a1c40", "2b1230"]
HEM = [(492, 2103), (558, 2172), (660, 2229), (795, 2271), (960, 2289), (1140, 2277), (1320, 2241), (1458, 2193), (1566, 2121)]

BESIDE = (2240, 1290, 0.31)   # the view with room for the library
FRAMED = (2375, 1290, 0.25)   # the last one, with room for the name
HOOK, FADE = 1.4, 0.3         # s of the last view that come before everything else, and how long that goes over into the beginning


class Stroke(NamedTuple):
    brush: str
    size: float
    opacity: float
    color: str
    places: list  # x, y, and how hard the pen presses


class Pass(NamedTuple):
    brush: str
    size: float
    grid: float      # the distance between two strokes, in parts of the size
    off: float       # how far the canvas may be from the model before a place gets a stroke, 0 to 1
    longest: int     # places of a stroke at most
    shake: float     # how much the colors differ from the model
    thin: bool = False        # lighter at both ends
    fine_only: bool = False   # only where much detail is needed


PASSES = [
    Pass("flat-bristle", 170, 0.45, 0.045, 5, 0.035),
    Pass("round-bristle", 92, 0.5, 0.05, 6, 0.03),
    Pass("round-oil-brush", 50, 0.55, 0.042, 7, 0.025),
    Pass("matte-gouache", 28, 0.6, 0.036, 8, 0.02),
    Pass("round-bristle", 16, 0.65, 0.034, 9, 0.02),
    Pass("round-bristle", 9, 0.75, 0.036, 10, 0.015, thin=True),
    Pass("round-bristle", 5.5, 0.8, 0.036, 9, 0.01, thin=True, fine_only=True),
]


class Model:
    """What she should look like, and what is where."""

    def __init__(self):
        self.picture = cv2.imread(str(DATA / "model.webp")).astype(np.float32) / 255
        what, detail, strand = cv2.split(cv2.imread(str(DATA / "maps.png"))[..., ::-1])
        self.what = cv2.resize(what, (W, H), interpolation=cv2.INTER_NEAREST) // 80
        self.detail = cv2.resize(detail, (W, H)).astype(np.float32) / 150
        self.strand = cv2.GaussianBlur(cv2.resize(strand, (W, H)).astype(np.float32) / 255, (0, 0), 7)


# The painting

def along(picture, size):
    """The way of the lines of equal brightness, as two parts of a unit vector for each place."""
    light = cv2.GaussianBlur(picture @ np.float32([0.15, 0.55, 0.30]), (0, 0), max(1.0, 0.35 * size))
    gx, gy = cv2.Sobel(light, cv2.CV_32F, 1, 0), cv2.Sobel(light, cv2.CV_32F, 0, 1)
    xx, xy, yy = (cv2.GaussianBlur(t, (0, 0), max(2.0, 0.8 * size)) for t in (gx * gx, gx * gy, gy * gy))
    angle = 0.5 * np.arctan2(2 * xy, xx - yy) + np.pi / 2
    return np.cos(angle), np.sin(angle)


def follow(x, y, wanted, now, dx, dy, how, inside, turn):
    """The places of one stroke. It ends where the canvas is better than its color, or where the color would be another one."""
    first, dx0, dy0 = wanted[int(y), int(x)], float(dx[int(y), int(x)]), float(dy[int(y), int(x)])
    places, ox, oy = [(x, y)], 0.0, 0.0
    for n in range(how.longest):
        j, i = int(y), int(x)
        if n >= 2:
            miss = np.abs(wanted[j, i] - first).sum()
            if miss > 0.30 or np.abs(wanted[j, i] - now[j, i]).sum() < miss:
                break
        vx, vy = float(dx[j, i]), float(dy[j, i])
        if n == 0:
            vx, vy = vx * turn, vy * turn
        else:
            ahead = 1 if ox * vx + oy * vy >= 0 else -1
            vx, vy = ox + ahead * vx, oy + ahead * vy
        size = max(1e-6, math.hypot(vx, vy))
        ox, oy = vx / size, vy / size
        x, y = x + 0.9 * how.size * ox, y + 0.9 * how.size * oy
        if not (0 <= x < W and 0 <= y < H) or not inside[int(y), int(x)]:
            break
        places.append((x, y))
    if len(places) == 1:
        (x, y), k = places[0], 0.3 * how.size
        places = [(x - k * dx0, y - k * dy0), (x + k * dx0, y + k * dy0)]
    return places


def plan(model, now, how, number):
    """The strokes of one pass, in the order in which they are painted."""
    r = np.random.default_rng(number + 1)
    inside = model.detail > 0.85 if how.fine_only else np.ones((H, W), bool)
    wanted = cv2.GaussianBlur(model.picture, (0, 0), max(0.6, 0.22 * how.size))
    away = np.sqrt((((wanted - now) * np.float32([0.7, 1.1, 1.0]))**2).mean(-1)) * inside
    if number:
        away *= model.detail
    dx, dy = along(wanted, how.size)
    cell = max(2, round(how.grid * how.size))
    rows, columns = H // cell, W // cell
    cells = away[:rows * cell, :columns * cell].reshape(rows, cell, columns, cell).transpose(0, 2, 1, 3).reshape(rows, columns, -1)
    worst, mean = cells.argmax(-1), cells.mean(-1)
    out = []
    for j, i in zip(*np.nonzero(mean > how.off)):
        x, y = float(i * cell + worst[j, i] % cell), float(j * cell + worst[j, i] // cell)
        color = wanted[int(y), int(x)] * (1 + how.shake * r.normal()) + 0.35 * how.shake * r.normal(size=3)
        blue, green, red = (np.clip(color, 0, 1) * 255).round().astype(int)
        places = follow(x, y, wanted, now, dx, dy, how, inside, r.choice((-1, 1)))
        n = len(places) - 1
        press = [min(1.0, 0.35 + 1.6 * min(k, n - k) / n) if how.thin else 1.0 for k in range(n + 1)]
        if number < 2:  # from the sky down to the dress
            when = y / H + 0.22 * r.random()
        else:           # what is far, her clothes, her hair, and then her face
            when = (0.0, 0.45, 0.75, 1.05)[model.what[int(y), int(x)]] + 0.55 * r.random() - 0.25 * math.dist((x, y), FACE) / H
        out.append((when, Stroke(how.brush, how.size, 1.0, f"{red:02x}{green:02x}{blue:02x}", [(*p, q) for p, q in zip(places, press)])))
    return [s for _, s in sorted(out, key=lambda t: t[0])]


def ground():
    """Wide strokes in the colors of the night, as nobody paints on white."""
    out = []
    for i, color in enumerate(GROUND):
        places = [(-60 + (W + 120) * k / 8, 60 + 310 * i + 26 * math.sin(1.3 * k + i), 1.0) for k in range(9)]
        out.append(Stroke("flat-bristle", 430, 1.0, color, places if i % 2 == 0 else places[::-1]))
    return out


def run_script(f, folder):
    """What was said, without a film."""
    (folder / "pass.txt").write_text("\n".join(f.lines) + "\n")
    env = dict(os.environ, SDL_VIDEODRIVER="offscreen", HOME=str(folder))
    subprocess.run([DRIVE, "pass.txt"], cwd=folder, env=env, check=True)


def paint_her(model, folder):
    """All strokes of the painting, one list for the ground and one for each pass."""
    state, seen = folder / "her.brushfire", folder / "her.png"
    state.unlink(missing_ok=True)
    passes = []

    def paint(strokes):
        f = Still()
        if state.exists():
            f.say("open", state)
        f.look(-9000, -9000, 1.0)
        f.play(strokes, 1)
        f.say("dump", f"{state}.new")
        f.say("export", seen, 0, 0, W, H)
        run_script(f, folder)
        os.replace(f"{state}.new", state)
        passes.append(strokes)
        print(f"{strokes[0].brush}, {strokes[0].size:g} px: {len(strokes)} strokes", flush=True)

    paint(ground())
    for number, how in enumerate(PASSES):
        paint(plan(model, cv2.imread(str(seen))[..., :3].astype(np.float32) / 255, how, number))
    return passes


# The last touches

def pointed(size, color, places, opacity=1.0):
    return Stroke("pointed-brush", float(size), float(opacity), color, places)


def dot(brush, x, y, size, color, opacity=1.0):
    return Stroke(brush, float(size), float(opacity), color, [(x, y, 1.0), (x + 0.6, y, 1.0)])


def swelling(t):
    """How hard the pen presses along a lock of hair: soon a lot, and almost nothing at the end."""
    return 0.05 + 0.95 * math.sin(math.pi * min(1.0, 0.2 + 0.8 * t))


def long_strands(model, r):
    """Lines that follow the hair, and its waves further down."""
    y, x = np.mgrid[:H, :W].astype(np.float32)
    low = np.clip((y - 975) / 570, 0, 1)
    down, right = np.gradient(model.strand + 0.05 * low * low * (3 - 2 * low) * np.sin(0.025 * y + 0.375 + 2 * (x > 990)))
    ys, xs = np.nonzero(model.what == HAIR)
    out = []
    for k in r.integers(len(xs), size=230):
        x, y = float(xs[k]), float(ys[k])
        light = float(model.picture[ys[k], xs[k]] @ (0.15, 0.55, 0.30))
        places = [(x, y)]
        for _ in range(r.integers(12, 46)):
            dx, dy = -down[int(y), int(x)], right[int(y), int(x)]
            size = math.hypot(dx, dy)
            if size < 1e-6:
                break
            if dy < 0 or abs(dy) < 0.25 * size and dx * (x - 945) < 0:
                size = -size
            x, y = x + 13 * dx / size, y + 13 * dy / size
            if not (0 <= x < W and 0 <= y < H) or model.what[int(y), int(x)] != HAIR:
                break
            places.append((x, y))
        n = len(places) - 1
        if n < 6 or places[0][1] > 2050:
            continue
        color = ramp(HAIR_COLORS, float(np.clip(2.6 * light + r.normal(0.10, 0.13), 0.02, 1)))
        out.append((places[0][1], pointed(r.uniform(4, 9), color, [(*p, 0.12 + 0.85 * math.sin(math.pi * min(1, (i + 0.4) / n))**0.8)
                                                                   for i, p in enumerate(places)], r.uniform(0.55, 0.95))))
    return out


def loose_strands(r):
    """Thin ones that stand off from her outline on both sides."""
    out = []
    for side, ys, xs in ((-1, (921, 1005, 1161, 1395, 1620, 1833), (528, 525, 489, 495, 480, 408)),
                         (1, (915, 1146, 1395, 1590, 1773, 1857), (1620, 1647, 1677, 1701, 1788, 1875))):
        for _ in range(16):
            y = r.uniform(975, 1620)
            x = np.interp(y, ys, xs) - 9 * side
            long, wide = r.uniform(120, 260), r.uniform(12, 46)
            places = [(x + side * wide * math.sin(2.4 * t) + 6 * math.sin(9 * t + y), y + long * t, 0.7 * (1 - t) + 0.05)
                      for t in np.linspace(0, 1, 14)]
            out.append((y + 3000, pointed(r.uniform(4, 7), "1c0c22" if r.random() < 0.7 else "5a2030", places, 0.9)))
    return out


def curls(r):
    """Short ones over both tips of the hair, and locks that end in points."""
    out = []
    for x0, x1, y0, y1, n in ((510, 696, 1740, 1989, 58), (1296, 1668, 1710, 2001, 84)):
        for _ in range(n):
            y, mid = r.uniform(y0, y1), (x0 + x1) / 2
            x = mid + (r.uniform(x0, x1) - mid) * (1 - 0.5 * (y - y0) / (y1 - y0))
            long, wide, turn = r.uniform(70, 190), r.uniform(8, 22), r.uniform(0, 6.3)
            t = 0.75 * float(r.beta(1.4, 3.2))
            places = [(x + 0.35 * (mid - x) * q * q + wide * (math.sin(turn + 5.2 * q) - math.sin(turn)), y + long * q, swelling(q) * (1 - 0.5 * q))
                      for q in np.linspace(0, 1, 16)]
            out.append((y + 1500, pointed(r.uniform(5, 13) if t < 0.3 else r.uniform(4, 7), ramp(HAIR_COLORS, t), places, 0.95)))
    for tip, spread, phase, n in ((612, 90, 0.0, 26), (1476, 156, 1.9, 40)):
        for _ in range(n):
            x, y = tip + spread * r.uniform(-1, 1), r.uniform(1785, 1971)
            long, wide, lean = r.uniform(2013, 2151) - y, r.uniform(12, 30), r.normal(0, 20)
            turn, waves = phase + r.normal(0, 0.45), r.uniform(6.2, 8.2)
            t = 0.75 * float(r.beta(1.2, 3.4))
            places = [(x + (tip - x) * q * (1 - 0.35 * q) + lean * q * q + wide * (0.35 + q) * (math.sin(turn + waves * q) - math.sin(turn)),
                       y + long * q, swelling(q)) for q in np.linspace(0, 1, 26)]
            out.append((y + 1700, pointed(r.uniform(9, 17) if t < 0.22 else r.uniform(4, 7), ramp(HAIR_COLORS, t), places, 0.95)))
    return out


def hair(model):
    r = np.random.default_rng(11)
    return [s for _, s in sorted(long_strands(model, r) + loose_strands(r) + curls(r), key=lambda t: t[0])]


def folds():
    """The gathers of her dress, which fan out from the neckline."""
    r = np.random.default_rng(21)
    hem = way([(x, y + 48) for x, y in HEM], 6)
    out = []
    for k in np.linspace(18, len(hem) - 40, 46):
        x, y, _ = hem[int(k + r.uniform(-4, 4))]
        angle = math.atan2(y - 1185, x - 1050) + r.normal(0, 0.03)
        long, sway = min(r.uniform(120, 420), 0.98 * (H - y)), r.uniform(-14, 14)
        places = [(x + long * t * math.cos(angle) + sway * math.sin(3 * t), y + long * t * math.sin(angle), swelling(t))
                  for t in np.linspace(0, 1, 12)]
        if r.random() < 0.45:
            out.append(pointed(r.uniform(7, 15), str(r.choice(["7a2f5c", "94344a", "5e2247", "a8455a"])), places, 0.55))
        else:
            out.append(pointed(r.uniform(9, 20), str(r.choice(["140919", "1d0c24", "260f2e"])), places, 0.7))
    return out


def braid():
    """Gold thread along the neckline: two waves that cross, a line on both sides, and beads. All of it closes at both ends."""
    p = np.array([(x, y) for x, y, _ in way([(x, y + 21) for x, y in HEM], 6)])
    ahead = np.gradient(p, axis=0)
    ahead /= np.hypot(*ahead.T)[:, None]
    side = np.c_[-ahead[:, 1], ahead[:, 0]]
    s = 6.0 * np.arange(len(p))
    ends = np.clip(np.minimum(s, s[-1] - s) / 170, 0, 1)**0.6
    out = []
    for off in (-25, 25):
        out.append(pointed(5, "c9782a", [(x, y, 0.1 + 0.7 * e) for (x, y), e in zip(p + side * (off * ends)[:, None], ends)]))
    for turn, color in ((0, "e8902e"), (math.pi, "ffc64a")):
        wave = p + side * (15 * ends * np.sin(s / 13.5 + turn))[:, None]
        out.append(pointed(8, color, [(x, y, (0.75 + 0.2 * math.sin(0.9 * i)) * (0.3 + 0.7 * e)) for i, ((x, y), e) in enumerate(zip(wave, ends))]))
    return out + [dot("ink", x, y, 6.5, "fff0b8") for x, y in p[3:-3:7]]


def glints():
    """Light in her eyes."""
    return [dot("ink", 794, 960, 7.5, "ffe9c8", 0.85), dot("ink", 1091, 959, 7.5, "ffe9c8", 0.85),
            dot("ink", 816, 983, 13, "a8452f", 0.55), dot("ink", 1114, 982, 13, "a8452f", 0.55)]


def stars_and_sparks(model):
    """Stars around the moon, and what flies up from the fires on both sides of her."""
    r = np.random.default_rng(5)
    near = cv2.dilate(cv2.resize((model.what != BACK).astype(np.uint8), (W // 8, H // 8)), np.ones((9, 9)))
    out = []
    for _ in range(120):
        x, y = r.uniform(10, W - 10), 1000 * r.random()**1.4
        if math.dist((x, y), (1116, 933)) > 862:
            out.append(dot("ink", x, y, r.choice([4, 4, 5, 7, 10]), "fff4dc", r.uniform(0.45, 1)))
    for _ in range(130):
        x = r.uniform(0, 640) if r.random() < 0.55 else r.uniform(1640, W - 1)
        y = 1950 - 1250 * r.random()**1.6
        size, angle, long = float(r.choice([4, 5, 6, 8, 11])), r.uniform(-2.3, -0.8), r.uniform(4, 30)
        if near[int(y) // 8, min(int(x) // 8, W // 8 - 1)]:
            continue
        if size > 7:
            out.append(dot("airbrush", x, y, 6 * size, "ff7a24", 0.45))
        places = [(x + long * t * math.cos(angle), y + long * t * math.sin(angle), 0.9 - 0.7 * t) for t in (0, 0.35, 0.7, 1)]
        out.append(pointed(size, str(r.choice(["ffc93c", "ff8a1e", "ffe9a8", "ff6a1f"])), places))
    return out


# What is around her

def line(a, b, n=16):
    return [(a[0] + (b[0] - a[0]) * i / n, a[1] + (b[1] - a[1]) * i / n) for i in range(n + 1)]


def spray(size, color, opacity, places):
    return Stroke("airbrush", size, opacity, color, [(x, y, 1.0) for x, y in places])


def in_turns(rows):
    """Rows one after the other, there and back."""
    return [p for i, row in enumerate(rows) for p in (row if i % 2 == 0 else row[::-1])]


def glow(color, opacity, x, y, rx, ry, n):
    """Light that gets weaker with the distance: ovals, one inside of the other."""
    out = []
    for k in range(n):
        a, b = rx * (1 - 0.85 * k / n), ry * (1 - 0.85 * k / n)
        rows = []
        for dy in np.arange(-b, b + 1, 150):
            wide = a * math.sqrt(max(0.0, 1 - (dy / b)**2))
            rows.append(line((x - wide, y + dy), (x + wide, y + dy), max(2, int(wide / 60))))
        out.append(spray(500, color, opacity, in_turns(rows)))
    return out


def wall():
    out = []
    for i, y in enumerate(range(-420, 3200, 330)):
        row = [(x, y + 14 * math.sin(0.002 * x + i), 1.0) for x in range(-1000, 5801, 170)]
        out.append(Stroke("stone-wall", 500, 1.0, "4d3f5c", row if i % 2 == 0 else row[::-1]))
    return out


def light():
    """The fire of the name, a lamp above her, the night in the corners, and the shadow of the frame."""
    out = glow("ff8a3c", 0.055, 4080, 1230, 1500, 1050, 6) + glow("ffb070", 0.05, 1095, -260, 1500, 520, 4)
    for opacity, a, b in ((0.62, (-950, 3000), (5700, 3000)), (0.55, (5650, 3000), (5650, -450)), (0.5, (-900, -450), (-900, 3000)),
                          (0.45, (5700, 2720), (-900, 2720)), (0.35, (-900, -480), (5700, -480))):
        out.append(spray(500, "0a0612", opacity, line(a, b, 24)))
    for size, opacity in ((300, 0.55), (170, 0.6)):
        out.append(spray(size, "050208", opacity, line((2470, -120), (2470, 2850)) + line((2470, 2850), (-140, 2850))))
    return out


def leaves():
    r = np.random.default_rng(3)
    top = [(x, -430 + 30 * math.sin(0.004 * x), 1.0) for x in range(2750, 5751, 100)]
    out = [Stroke("dense-leaves", 230, 1.0, "27471b", top)]
    for x, long, dark, bright in ((5250, 900, "2f5420", "56802e"), (4700, 480, "35602a", "5d8a32"), (3900, 300, "2f5420", "56802e"),
                                  (5560, 1500, "2c4d1e", "4b7429"), (3150, 220, "35602a", "5d8a32")):
        n = max(6, long // 60)
        hang = [(x + 60 * math.sin(0.7 * k + x) * k / n + r.uniform(-20, 20), -470 + long * k / n, 1.0) for k in range(n + 1)]
        out.append(Stroke("dense-leaves", 190, 1.0, dark, hang))
        out.append(Stroke("dense-leaves", 130, 1.0, bright, [(a + 24, b - 30, 1.0) for a, b, _ in hang]))
    return out + [Stroke("dense-leaves", 150, 1.0, "5d8a32", [(x, y - 10, 1.0) for x, y, _ in top[::-1]])]


class Portrait(Film):
    """A film that plays planned strokes in a given time."""

    def play(self, strokes, seconds, view=None):
        """All strokes in so many seconds, on the way to another view."""
        self.pace, self.passed = sum(len(s.places) - 1 for s in strokes) / (seconds * FPS), 0.0
        begin, first, shown, last = self.view, self.pictures, -1, None
        self.say("quick", "on")
        for s in strokes:
            if view and self.pictures != shown:
                shown = self.pictures
                self.between(begin, view, min(1.0, (shown - first) / (seconds * FPS)))
            if last != s[:3]:
                last = s[:3]
                self.say("brush", s.brush, s.size, s.opacity, 0.0, 0.0 if s.brush == "airbrush" else 1.0, 1.0)
            self.color(s.color)
            self.stroke(s.places)
        if view:
            self.look(*view)
        self.say("quick", "off")

    def stroke(self, points):
        """One that begins on the bar would move its sliders. So it is made in the middle of the window, and no picture is taken meanwhile."""
        x, y, _ = points[0]
        if (y - self.view[1]) * self.view[2] + 480 > 64:
            super().stroke(points)
            return
        view, pace = self.view, self.pace
        self.look(x, y, view[2])
        self.pace = NEVER
        super().stroke(points)
        self.look(*view)
        self.pace = pace

    def between(self, a, b, t):
        """A view on the way from one to another. Its middle goes along with the zoom."""
        t = t * t * (3 - 2 * t)
        zoom = a[2] * (b[2] / a[2])**t
        u = t if abs(a[2] - b[2]) < 1e-6 else (1 / a[2] - 1 / zoom) / (1 / a[2] - 1 / b[2])
        self.look(a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u, zoom)

    def quiet(self):
        self.say("quick", "on")
        super().quiet()
        self.say("quick", "off")

    def point(self, x, y, seconds, begin=None):
        """Moves the pointer over the panels, and drags what it holds."""
        x0, y0 = begin or self.pointer
        n = round(seconds * FPS)
        for i in range(1, n + 1):
            t = i / n
            t = t * t * (3 - 2 * t)
            self.say("to", x0 + (x - x0) * t, y0 + (y - y0) * t)
            self.say("wait", 14)
            self.shoot()
        self.pointer = (x, y)

    def click(self, x, y):
        self.say("to", x, y)
        for what in ("down", "up"):
            self.say(what)
            self.shoot()

    def drag(self, y, *stops):
        """A slider to one place after the other, and a look at what that did."""
        self.point(stops[0], y, 0.35)
        self.say("down")
        for x in stops[1:]:
            self.point(x, y, 0.75)
            self.hold(0.4)
        self.say("up")

    def area(self, corners):
        """Paint only goes into this one from now on."""
        self.pace = NEVER
        self.keys("m")
        self.stroke([(x, y, 0.5) for x, y in corners])
        self.keys("m")
        self.quiet()

    def around_her(self):
        """The area of all that is outside of the picture: a rectangle, turned inside out."""
        self.pace = NEVER
        self.keys("m")
        self.say("key", "m", "shift")
        self.stroke([(0, 0, 0.5), (W / 2, H / 2, 0.5), (W, H, 0.5)])
        self.say("key", "i", "ctrl")
        self.say("key", "m", "shift")
        self.say("key", "m", "shift")
        self.keys("m")
        self.quiet()

    def frame(self, seconds):
        """Four sides of hammered gold between two pipes, and a rivet on each corner."""
        a, b, mid, far = 215, 14, 100, 275  # how far the frame goes out and in, its middle, and where strokes begin and end
        (x0, y0, x1, y1), (u0, v0, u1, v1) = (-a, -a, W + a, H + a), (b, b, W - b, H - b)
        sides = [((0, 1), (-far, -mid), (W + far, -mid), [(x0, y0), (x1, y0), (u1, v0), (u0, v0)]),             # at the top
                 ((-1, 0), (W + mid, H + far), (W + mid, -far), [(x1, y0), (x1, y1), (u1, v1), (u1, v0)]),      # at the right
                 ((0, -1), (-far, H + mid), (W + far, H + mid), [(x0, y1), (u0, v1), (u1, v1), (x1, y1)]),      # at the bottom
                 ((1, 0), (-mid, H + far), (-mid, -far), [(x0, y1), (x0, y0), (u0, v0), (u0, v1)])]             # at the left
        for (dx, dy), begin, end, corners in sides:
            def row(inward):
                return line((begin[0] + dx * inward, begin[1] + dy * inward), (end[0] + dx * inward, end[1] + dy * inward), 40)

            def metal(brush, size, color, inward):
                return Stroke(brush, size, 1.0, color, [(x, y, 1.0) for x, y in row(inward)])

            self.area(corners + corners[:1])
            self.play([metal("hammered-metal", 330, "d9a23c", 0)], seconds / 8)
            self.play([spray(120, "2a1003", 0.55, row(-38)), spray(110, "2a1003", 0.6, row(62)),
                       metal("steel-pipe", 62, "e0a83f", -78), metal("steel-pipe", 46, "e6b04a", 84)], seconds / 8)
            self.say("key", "d", "ctrl")
        self.play([dot("rivets", x, y, 110, "e6b04a") for x in (22 - a, W + a - 22) for y in (22 - a, H + a - 22)], 0.1)

    def name(self):
        """BRUSHFIRE in the colors of a flame, on the glow that it gives off."""
        left, wide, top = 2760, 2640, 1050
        loops, tall = letters("BRUSHFIRE", left, top, wide)
        mid = top + tall / 2
        self.play([spray(500, "ff6a1f", 0.34, line((left + 60, mid), (left + wide, mid), 28)),
                   spray(300, "ff8a2a", 0.42, line((left + wide - 60, mid), (left, mid), 28))], 0.5)
        self.keys("m")
        self.pace = NEVER
        for is_hole, places in loops:
            key = "alt" if is_hole else "shift"  # takes away from the area, or adds to it
            self.say("hold", key)
            self.stroke(places)
            self.say("let", key)
            for _ in range(1 if is_hole else 3):
                self.shoot()
        self.keys("m")
        self.quiet()
        rows = []
        for i in range(6):
            y = top + 28 + (tall - 56) * i / 5
            row = line((left - 150, y), (left + wide + 150, y), 39)
            rows.append(spray(190, ramp(FLAME, i / 5), 1.0, row if i % 2 == 0 else row[::-1]))
        self.play(rows, 1.1)
        self.say("key", "d", "ctrl")
        self.say("gone")


class Still(Portrait):
    """The same without a film, in a small window."""

    def __init__(self):
        super().__init__()
        self.lines[0] = "size 320 240 1"

    def shoot(self):
        self.pictures += 1


# The film

def studio(f):
    """The stone brush in the studio: what light and shade do to it, and larger stones."""
    f.color("8a7a96")
    f.say("studio", "stone-wall")
    f.say("wait", 400)
    f.hold(0.5)
    f.point(60, 251, 0.35, (800, 500))
    f.click(60, 251)  # the section for the grain
    f.hold(0.4)
    f.drag(617, 553, 207, 455)
    f.drag(308, 435, 482)
    f.point(1548, 30, 0.35)
    f.click(1548, 30)
    f.hold(0.2)


def film(model, passes):
    f = Portrait()
    f.say("save", "Mona-Lisa.brushfire")
    f.quiet()
    f.look(*BESIDE)
    f.caption("From a white canvas", "Every stroke is made with the brushes of the app")
    f.hold(0.75)
    f.keys("b", "c", "l")
    f.hold(0.15)
    f.say("name", "Lisa")
    f.play(passes[0], 0.7)
    f.play(passes[1], 2.1)
    f.caption("102 brushes in eleven sets", "And yours from Procreate, Photoshop and GIMP")
    f.say("key", "b", "shift")
    f.hold(0.45)
    f.click(935, 323)  # the set for painting
    f.hold(0.7)
    f.play(passes[2], 2.1)
    f.caption("Paint that mixes on the canvas", "Wet brushes take along what lies below")
    f.click(935, 355)  # the set for wet paint
    f.hold(0.45)
    f.play(passes[3], 2.2)
    f.say("key", "b", "shift")
    f.hold(0.1)
    f.play(passes[4], 2.7, (1095, 1130, 0.42))
    f.caption("Down to the last hair", "Brushes from 1 to 500 pixels wide, that follow your pen")
    f.play(passes[5], 2.7, (1010, 1040, 0.60))
    f.play(passes[6], 2.6, (950, 985, 0.95))
    f.play(passes[7], 1.9, (950, 975, 1.45))
    f.play(glints(), 0.25)
    f.say("gone")
    f.hold(0.7)
    f.play(folds() + hair(model), 2.8, (1095, 1290, 0.32))
    f.play(braid(), 0.8)
    f.play(stars_and_sparks(model), 0.8)
    f.say("gone")
    f.hold(0.9)
    f.say("export", "portrait.png", 0, 0, W, H)
    f.quiet()
    f.caption("Make your own brushes", "About a hundred settings, and a pad that shows at once what they do")
    studio(f)
    f.caption("Textures with light and shade", "33 brushes for stone, metal, wood, leaves and more")
    f.say("gone")
    f.fly(0.8, *FRAMED)
    f.say("layer", "Wall")
    f.around_her()
    f.play(wall(), 1.7)
    f.play(light(), 1.0)
    f.say("key", "d", "ctrl")
    f.say("layer", "Frame")
    f.frame(2.4)
    f.say("layer", "Leaves")
    f.play(leaves(), 1.2)
    f.caption("Brushfire", "Free and open source  ·  github.com/DustyPolk/brushfire")
    f.say("layer", "Name")
    f.name()
    f.hold(3.2)
    f.say("export", "framed.png", -825, -390, 5575, 2970)
    return f


def finish(f, folder):
    """The film in its frame with the words, and the pictures for the web. The last view comes first as well: where only one picture is shown, it is
    the one with her."""
    trailer.draw_frame(folder)
    captions = [(0, "Meet Brushfire", "A fast painting app for Linux")] + [(HOOK + start / FPS, large, small) for start, large, small in f.captions]
    steps = (f"[0:v]settb=AVTB,fps={FPS}[a];[1:v]settb=AVTB,fps={FPS}[b];[a][b]xfade=duration={FADE}:offset={HOOK},pad=1920:1080:160:32[v];"
             "[v][2:v]overlay=format=gbrp" + trailer.words(captions, HOOK + f.pictures / FPS + 9, folder))
    run("ffmpeg", "-v", "error", "-y", "-sseof", -(HOOK + FADE), "-i", "raw.mkv", "-i", "raw.mkv", "-i", "frame.png",
        "-filter_complex", steps + ",format=yuv420p[out]", "-map", "[out]", "-c:v", "libx264", "-preset", "slow", "-crf", 24,
        "-color_primaries", "bt709", "-color_trc", "bt709", "-colorspace", "bt709", "-movflags", "+faststart", "mona-lisa.mp4", cwd=folder)
    run("ffmpeg", "-v", "error", "-y", "-i", "mona-lisa.mp4", "-vf", "fps=20,scale=960:-2:flags=lanczos",
        "-c:v", "libwebp_anim", "-q:v", 60, "-compression_level", 4, "-loop", 0, "-an", "mona-lisa.webp", cwd=folder)
    run("magick", "portrait.png", "-quality", 92, "portrait.jpg", cwd=folder)
    run("magick", "framed.png", "-resize", "50%", "-quality", 90, "framed.jpg", cwd=folder)


if __name__ == "__main__":
    folder = Path(sys.argv[1] if len(sys.argv) > 1 else ROOT / "out" / "portrait").resolve()
    folder.mkdir(parents=True, exist_ok=True)
    model = Model()
    f = film(model, paint_her(model, folder))
    trailer.shoot(f, folder)
    finish(f, folder)
    print(f"{HOOK + f.pictures / FPS:.1f} s: {folder / 'mona-lisa.mp4'}, and mona-lisa.webp, portrait.jpg and framed.jpg beside it")
