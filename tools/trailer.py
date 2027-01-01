#!/usr/bin/env python3
"""Makes the trailer of the README: trailer.py [FOLDER]

Writes a script for `drive` with every stroke and every view, films the window with it, and puts it into a frame with words
below. Without a folder, all of it goes to out/trailer/. Copy trailer.mp4 and trailer.webp from there to docs/.

It needs the release build, numpy, ImageMagick, FFmpeg 7 or later, and Noto Sans. Places are those of the canvas. As long as
nobody zooms, they are the pixels of the window as well, so a stroke must not begin on the bar or on an open panel.
"""
import math
import os
import random
import subprocess
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
DRIVE = ROOT / "build" / "release" / "drive"
FONTS = ["/usr/share/fonts/noto/NotoSans-{}.ttf", "/usr/share/fonts/truetype/noto/NotoSans-{}.ttf"]  # on Arch Linux, on Debian and Ubuntu
FONT = next((f for f in FONTS if Path(f.format("Bold")).exists()), FONTS[0])

W, H, SCALE, FPS = 1600, 900, 1.25, 60
INK, PENCIL, MARKER, AIR, ERASER, BLEND = range(1, 7)
NEVER = 1e12  # a pace at which nothing is filmed

DARK = "#0d0610"
SKY = [(0, "#0a0f2b"), (0.3, "#1c1b4d"), (0.55, "#4b2262"), (0.75, "#9a2f55"), (0.9, "#e35a2e"), (1, "#ffb14a")]
FLAME = [(0, "#a3161f"), (0.3, "#e23a1c"), (0.6, "#ff8a1e"), (0.85, "#ffc63a"), (1, "#ffe27a")]
MOON, MOON_R, MOON_COLOR = (985, 512), 62, "#ffe6ae"
UP = (1096, 312)  # where the moon goes

R = random.Random(7)


class Film:
    """The script for `drive`, and the words for each part of the film."""

    def __init__(self):
        self.lines = [f"size {W} {H} {SCALE}", "pen on"]
        self.pictures = 0
        self.captions = []  # from which picture on, the large line, the small line
        self.pace = 40.0    # ms of the hand between two pictures
        self.passed = 0.0   # ms since the last one
        self.look(W / 2, H / 2 + 30, 1.0)

    def say(self, *words):
        self.lines.append(" ".join(str(round(w, 3)) if isinstance(w, float) else str(w) for w in words))

    def keys(self, *names):
        for name in names:
            self.say("key", name)

    def shoot(self):
        self.say("film")
        self.pictures += 1

    def caption(self, large, small):
        self.captions.append((self.pictures, large, small))

    def look(self, x, y, zoom, turn=0.0):
        self.view = (x, y, zoom, turn)
        self.say("look", *map(float, self.view))

    def brush(self, tool, size, color=None, opacity=1.0, hard=1.0):
        self.say("brush", tool, float(size), float(opacity), 0.0, float(hard), 1.0)
        if color:
            self.color(color)

    def color(self, color):
        self.say("color", color.lstrip("#"))

    def stroke(self, points):
        """Through places with how hard the pen presses, 1 ms each."""
        for i, (x, y, press) in enumerate(points):
            self.say("at", float(x), float(y), float(press))
            if i == 0:
                self.say("down")
                continue
            self.passed += 1
            if self.passed >= self.pace:
                self.passed -= self.pace
                self.shoot()
        self.say("up")

    def dot(self, x, y, wide=0.4):
        self.stroke([(x, y, 1.0), (x + wide, y, 1.0)])

    def hold(self, seconds):
        for _ in range(round(seconds * FPS)):
            self.say("wait", 14)
            self.shoot()

    def quiet(self):
        """Lets what the app says at the bottom go away, which is not filmed."""
        self.say("gone")
        self.say("wait", 7000)

    def fly(self, seconds, x, y, zoom, turn=0.0):
        """To another view, slowly at both ends."""
        x0, y0, zoom0, turn0 = self.view
        n = round(seconds * FPS)
        for i in range(1, n + 1):
            u = i / n
            u = u * u * u * (u * (6 * u - 15) + 10)
            z = math.exp(math.log(zoom0) + (math.log(zoom) - math.log(zoom0)) * u)
            # What is looked at goes along with the zoom, so that it does not run away while far in.
            v = u if abs(zoom0 - zoom) < 1e-6 else (1 / zoom0 - 1 / z) / (1 / zoom0 - 1 / zoom)
            self.look(x0 + (x - x0) * v, y0 + (y - y0) * v, z, turn0 + (turn - turn0) * u)
            self.say("wait", 14)
            self.shoot()


# Lines and colors

def way(corners, step, press=lambda t: 1.0):
    """Places at even distances on a smooth line through some corners. `press` tells how hard, by the part of the way."""
    p = np.array(corners, float)
    d = np.r_[0, np.cumsum(np.hypot(*np.diff(p, axis=0).T))]
    n = max(2, int(d[-1] / step) + 1)
    t = np.linspace(0, d[-1], n)
    if len(p) > 2:
        k = np.searchsorted(d, t, "right").clip(1, len(d) - 1) - 1
        slope = np.gradient(p, d, axis=0)
        h = (d[k + 1] - d[k])[:, None]
        u = ((t - d[k]) / h[:, 0])[:, None]
        q = ((2 * u**3 - 3 * u**2 + 1) * p[k] + (u**3 - 2 * u**2 + u) * h * slope[k]
             + (-2 * u**3 + 3 * u**2) * p[k + 1] + (u**3 - u**2) * h * slope[k + 1])
    else:
        q = p[0] + (p[1] - p[0]) * (t / d[-1])[:, None]
    return [(x, y, press(i / (n - 1))) for i, (x, y) in enumerate(q)]


def round_way(mid, rx, ry, angles, press):
    return [(mid[0] + rx * math.cos(a), mid[1] + ry * math.sin(a), press) for a in angles]


def ramp(stops, t):
    """The color at a part of the way through some of them."""
    for (p, a), (q, b) in zip(stops, stops[1:]):
        if t <= q:
            u = (t - p) / (q - p)
            pairs = ((int(a[i:i + 2], 16), int(b[i:i + 2], 16)) for i in (1, 3, 5))
            return "#" + "".join(f"{round(c + (d - c) * u):02x}" for c, d in pairs)
    return stops[-1][1]


def swell(t):
    return math.sin(3.14 * t)


def ridge(base, height, seed, slope=0.0):
    """How far down the edge of a hill is, by x."""
    r = random.Random(seed)
    waves = [(r.uniform(0.0015, 0.004) * 2**k, r.uniform(0, 6.3), height / 1.9**k) for k in range(6)]
    return lambda x: base + slope * (x - 800) + sum(a * math.sin(f * x + p) for f, p, a in waves)


FAR, MID, FRONT = ridge(585, 34, 3), ridge(640, 30, 12, 0.02), ridge(748, 26, 5, -0.045)


# Things in the picture

def hill(f, line, color, deep):
    f.brush(INK, 26, color)
    f.stroke(way([(x, line(x) + 13) for x in range(-320, 1940, 14)], 11))
    size = 90
    f.brush(MARKER, size, color)
    y, to_right = 6 + size / 2, True
    while y < deep:
        flat = y / deep / 1.5  # the further down, the less it follows the edge
        row = [(x + R.uniform(-8, 8), line(x) * max(0, 1 - flat) + line(800) * min(1, flat) + y)
               for x in np.linspace(-320 - R.randrange(30), 1930 + R.randrange(30), 46)]
        f.stroke(way(row if to_right else row[::-1], 16))
        to_right = not to_right
        y += size * 0.62


def flame(f, x, y, tall, lean, size):
    start, bends = R.uniform(0, 6.3), R.uniform(0.5, 1.1)
    corners = [(x + lean * t * t * tall + math.sin(start + t * 5 * bends) * tall * 0.09 * (0.3 + t), y - tall * t) for t in np.linspace(0, 1, 9)]
    f.brush(INK, size)
    f.stroke(way(corners, 5, lambda t: max(0.0, (1 - t) ** 0.8 * min(1, 0.55 + t * 3))))


def fire(f):
    f.brush(AIR, 420, "#ff6a1f", opacity=0.55, hard=0)
    f.stroke(way([(180, MID(180) - 30), (470, MID(470) - 90), (900, MID(900) - 20)], 22))
    f.brush(AIR, 240, "#ffb03a", opacity=0.7, hard=0)
    f.stroke(way([(260, MID(260) - 10), (480, MID(480) - 50), (850, MID(850))], 18))
    for color, count, tall, size in (("#a81f1c", 42, 190, 40), ("#ee4a1b", 46, 150, 32), ("#ff8c1c", 44, 112, 24),
                                     ("#ffc93c", 38, 74, 17), ("#fff2b3", 26, 42, 11)):
        f.color(color)
        places = [R.gauss(470, 170) if R.random() < 0.78 else R.gauss(860, 62) for _ in range(count)]
        for x in sorted(places, key=lambda _: R.random()):
            if not 110 < x < 1010:
                continue
            heat = math.exp(-((x - 470) / 250) ** 2) + 0.55 * math.exp(-((x - 860) / 110) ** 2) * (x > 700)
            flame(f, x, MID(x) + 16, tall * (0.35 + 0.75 * heat) * R.uniform(0.65, 1.25), R.uniform(0.08, 0.34), size * (0.55 + 0.5 * heat))


def branch(f, x, y, angle, length, size, forks):
    """With all that grows out of it. Gives the places it goes through."""
    corners, bend = [(x, y)], R.uniform(-0.25, 0.25)
    for _ in range(6):
        angle += bend / 6 + R.uniform(-0.07, 0.07)
        x += math.cos(angle) * length / 6
        y -= math.sin(angle) * length / 6
        corners.append((x, y))
    f.brush(INK, size, DARK)
    f.stroke(way(corners, 5, lambda t: 1 - 0.42 * t))
    if forks > 0:
        for k in range(2 if forks > 1 else 3):
            side = 1 if k % 2 else -1
            start = corners[-1] if k < 2 else corners[R.randrange(3, 6)]
            branch(f, *start, angle + side * R.uniform(0.28, 0.62), length * R.uniform(0.62, 0.8), size * 0.6, forks - 1)
    return corners


def tree(f):
    """With a branch for the owl. The seed is one that leaves room around that."""
    R.seed(1)
    trunk = branch(f, 1400, FRONT(1400) + 30, 1.6, 200, 40, 5)
    (x, y), top = trunk[4], trunk[6]
    f.brush(INK, 20, DARK)
    f.stroke(way([(x, y), (top[0] - 40, top[1] - 25), (1250, 462), (1150, 434), (1035, 428)], 4, lambda t: 1 - 0.68 * t))
    for a, b in (((1230, 455), (1172, 405)), ((1185, 443), (1128, 470)), ((1090, 430), (1046, 404)), ((1300, 488), (1262, 425))):
        f.brush(INK, 8, DARK)
        f.stroke(way([a, ((a[0] + b[0]) / 2 - 6, (a[1] + b[1]) / 2 + 4), b], 3, lambda t: 1 - 0.85 * t))


def pine(f, x, y, tall):
    f.brush(INK, tall * 0.045 + 2, DARK)
    f.stroke(way([(x, y), (x + 1, y - tall)], 6, lambda t: 1 - 0.7 * t))
    rows = int(tall / 9)
    for i in range(1, rows):
        down = i / rows
        wide, top = tall * 0.25 * down**0.9 + 1, y - tall + tall * 0.95 * down
        f.brush(INK, 3 + tall * 0.07 * down, DARK)
        for side in (-1, 1):
            f.stroke(way([(x, top), (x + side * wide * R.uniform(0.45, 0.6), top + wide * 0.22),
                          (x + side * wide * R.uniform(0.85, 1.1), top + wide * R.uniform(0.38, 0.55))], 5, lambda t: 1 - 0.85 * t))


def grass(f):
    for _ in range(170):
        x, y = R.uniform(-10, 1610), 925 + R.uniform(-6, 12)
        tall = R.uniform(50, 150) * (1.15 - 0.35 * math.sin(x / 1600 * 3.14))
        lean = R.uniform(-0.22, 0.4)
        f.brush(INK, R.uniform(4, 9), R.choice(("#0a040c", "#0f0710", "#170a14", "#0a040c", "#4a1c1c")))
        f.stroke(way([(x, y), (x + lean * tall * 0.35, y - tall * 0.6), (x + lean * tall, y - tall)], 7, lambda t: 1 - 0.95 * t))


def owl(f, x, y):
    """It sits with its feet at the place, and is about 58 tall."""
    black = "#0b0510"
    f.brush(INK, 13, black)
    for dx in (-9, -4, 1, 6, 10):
        f.stroke(way([(x + dx * 0.55, y - 47), (x + dx * 1.25, y - 28), (x + dx * 0.9, y - 2)], 1.6, lambda t: 0.75 + 0.25 * swell(t)))
    f.brush(INK, 11, black)
    f.stroke(way([(x - 9, y - 44), (x, y - 49), (x + 9, y - 44)], 1.2))
    f.stroke(way([(x + 9, y - 38), (x, y - 36), (x - 9, y - 38)], 1.2))
    f.brush(INK, 7, black)
    for side in (-1, 1):
        f.stroke(way([(x + side * 8, y - 46), (x + side * 12, y - 53), (x + side * 13.5, y - 60)], 1, lambda t: 1 - 0.95 * t))
    f.brush(INK, 6, black)
    f.stroke(way([(x + 6, y - 8), (x + 9, y + 6), (x + 8, y + 17)], 1.2, lambda t: 1 - 0.6 * t))
    f.brush(INK, 2.4, "#e8702a")  # the light of the fire
    f.stroke(way([(x - 13.6, y - 58), (x - 12.4, y - 50), (x - 14.6, y - 40), (x - 15.8, y - 24), (x - 12, y - 6)], 1, lambda t: 0.25 + 0.75 * swell(t)))
    f.brush(INK, 1.5, "#8c3a26")
    for i in range(12):
        a, b = x - 9 + (i % 4) * 4.6 + R.uniform(-1, 1), y - 28 + (i // 4) * 7
        f.stroke(way([(a, b), (a + 1.6, b + 2.4), (a + 3.4, b)], 0.7, lambda t: 0.4 + 0.6 * swell(t)))
    for side in (-1, 1):
        eye = x + side * 6.2
        f.brush(INK, 10.5, "#ffb52e")
        f.stroke([(eye, y - 42, 1.0), (eye + 0.3, y - 42, 1.0), (eye, y - 42, 1.0)])
        f.brush(INK, 7.6, "#ffe98a")
        f.dot(eye, y - 42, 0.3)
        f.brush(INK, 5, black)
        f.dot(x + side * 6.0, y - 42, 0.3)
        f.brush(INK, 1.6, "#ffffff")
        f.dot(x + side * 6.0 - 1.2, y - 43.6, 0.1)
    f.brush(INK, 3.6, "#d98a3a")
    f.stroke(way([(x, y - 39), (x - 0.3, y - 34)], 0.6, lambda t: 1 - 0.8 * t))


def letters(text, left, top, wide):
    """The outlines of a word, first those around the letters and then those of the holes: whether it is a hole, and its places.
    And how tall the word is."""
    raw = subprocess.run(["magick", "-background", "black", "-fill", "white", "-font", FONT.format("BlackItalic"), "-pointsize", "300", "-kerning", "14",
                          f"label:{text}", "-trim", "+repage", "-bordercolor", "black", "-border", "2", "-depth", "8", "pgm:-"],
                         capture_output=True, check=True).stdout
    _, size, _, pixels = raw.split(b"\n", 3)
    w, h = map(int, size.split())
    inside = np.frombuffer(pixels, np.uint8).reshape(h, w) > 127
    # The sides of pixels with nothing beyond, each from one corner to the next, with the letter on the right.
    after = {}
    for y, x in zip(*np.nonzero(inside)):
        for beyond, a, b in ((inside[y - 1, x], (x, y), (x + 1, y)), (inside[y, x + 1], (x + 1, y), (x + 1, y + 1)),
                             (inside[y + 1, x], (x + 1, y + 1), (x, y + 1)), (inside[y, x - 1], (x, y + 1), (x, y))):
            if not beyond:
                after.setdefault(a, []).append(b)
    loops, scale = [], wide / (w - 4)
    while after:
        loop = [min(after)]
        while True:
            here = loop[-1]
            following = after[here].pop()
            if not after[here]:
                del after[here]
            if following == loop[0]:
                break
            loop.append(following)
        p = np.array(loop, float)
        is_hole = bool((p[:, 0] * np.roll(p[:, 1], -1) - np.roll(p[:, 0], -1) * p[:, 1]).sum() < 0)
        p = (np.roll(p, 2, 0) + np.roll(p, 1, 0) + p + np.roll(p, -1, 0) + np.roll(p, -2, 0)) / 5
        loops.append((is_hole, [(left + (x - 2) * scale, top + (y - 2) * scale, 0.5) for x, y in p[::3]]))
    return sorted(loops, key=lambda loop: (loop[0], min(x for x, _, _ in loop[1]))), (h - 4) * scale


# The parts of the film

def paint_sky(f):
    f.caption("Meet Brushfire", "A fast painting app for Linux")
    f.hold(0.9)
    f.keys("b", "c", "l")
    f.hold(0.2)
    f.say("name", "Sky")
    f.pace = 16
    for i in range(17):
        t = i / 16
        y = 75 + t * 605
        f.brush(AIR, 210 if t > 0.2 else 260, ramp(SKY, t), hard=0.1)
        row = way([(-330, y + R.uniform(-14, 14)), (400, y + R.uniform(-10, 10)), (1100, y + R.uniform(-10, 10)), (1950, y + R.uniform(-14, 14))], 26)
        f.stroke(row if i % 2 else row[::-1])
    f.pace = 3.6
    for _ in range(110):
        x, y = R.uniform(10, 1590), 70 + 330 * R.random() ** 1.5
        f.brush(INK, R.choice((2, 2, 2.6, 3.2, 4.4)), "#fff4dc", opacity=R.uniform(0.35, 1))
        f.dot(x, y)


def paint_moon(f):
    f.caption("Draw it rough, press S", "A clean shape, still yours to change")
    f.say("layer", "Moon")
    f.brush(INK, 7, MOON_COLOR)
    f.pace = 2.6
    rough = []
    for a in np.linspace(-1.9, -1.9 + 6.42, 130):
        r = MOON_R * (1 + 0.07 * math.sin(2 * a + 0.6) + 0.05 * math.sin(3 * a + 1))
        rough += round_way(MOON, r, r, [a], 0.8)
    f.stroke(rough)
    f.hold(0.5)
    f.keys("s")
    f.hold(1.0)
    f.keys("enter")
    f.hold(0.1)
    f.brush(INK, 34, MOON_COLOR)
    f.pace = 7
    spiral = [(MOON[0] + 1.06 * a * math.cos(a * 0.42), MOON[1] + 1.06 * a * math.sin(a * 0.42), 1.0) for a in np.linspace(0, 45, 210)]
    f.stroke(spiral + round_way(MOON, 47, 47, np.linspace(18.9, 25.3, 70), 1.0))
    f.hold(0.2)
    f.brush(AIR, 34, "#e9b877", opacity=0.5, hard=0)
    f.pace = 8
    for dx, dy, n in ((-20, -14, 7), (16, 8, 9), (-6, 24, 6), (22, -22, 5)):
        f.stroke(round_way((MOON[0] + dx, MOON[1] + dy), 6, 5, np.linspace(0, 6, n * 3), 0.8))


def paint_fire(f):
    f.caption("Six brushes that follow your pen", "Ink, Pencil, Marker, Airbrush, Eraser, Blend")
    f.keys("b")
    f.pace = 30
    f.say("layer", "Far")
    hill(f, FAR, "#5b2348", 470)
    f.say("layer", "Smoke")
    f.brush(AIR, 190, opacity=0.4, hard=0)
    for k, color in enumerate(("#3a1a40", "#5a2440", "#2b1638", "#45203f")):
        x = 440 + 60 * k
        f.color(color)
        f.stroke(way([(x, 560), (x + 40, 420), (x - 10 + 50 * k, 290), (x + 120 + 40 * k, 150), (x + 260 + 70 * k, 60)], 14, lambda t: 0.9 - 0.5 * t))
    f.brush(BLEND, 150, opacity=0.8)
    for k in range(3):
        f.stroke(way([(420 + 90 * k, 520), (520 + 90 * k, 360), (500 + 120 * k, 220), (700 + 110 * k, 100)], 16))
    f.say("layer", "Fire")
    f.pace = 26
    fire(f)
    f.pace = 30
    f.say("layer", "Mid")
    hill(f, MID, "#2c1129", 330)
    f.say("layer", "Front")
    hill(f, FRONT, "#150913", 350)
    f.keys("b")


def clip_light(f):
    f.caption("Clipping masks", "Light goes over the edge, until you press J")
    f.say("layer", "Light")
    f.keys("l")
    f.hold(0.5)
    f.pace = 6
    f.brush(AIR, 120, "#ff7a24", opacity=0.8, hard=0)
    f.stroke(way([(-10, FRONT(0) - 22), (240, FRONT(240) - 26), (480, FRONT(480) - 30), (760, FRONT(760) - 22), (1050, FRONT(1050) - 16)], 12,
                 lambda t: 1 - 0.5 * t))
    f.brush(AIR, 60, "#ffc04a", opacity=0.8, hard=0)
    f.stroke(way([(180, FRONT(180) - 12), (480, FRONT(480) - 16), (780, FRONT(780) - 10)], 9, swell))
    f.hold(0.7)
    f.keys("j")
    f.hold(1.6)
    f.keys("l")
    f.quiet()


def paint_trees(f):
    f.caption("Turn the canvas like paper", "Pressure, tilt and smoothing for every line")
    f.say("layer", "Trees")
    f.pace = 34
    f.fly(0.8, 1180, 500, 1.18, 11)
    tree(f)
    f.fly(0.8, 480, 560, 1.1, -9)
    for x, tall in ((70, 330), (165, 250), (1, 270), (232, 170)):
        pine(f, x, FRONT(x) + 24, tall)
    f.fly(0.7, 800, 480, 1)
    f.say("layer", "Grass")
    f.pace = 36
    grass(f)


def lift_moon(f):
    f.caption("Select it, move it, resize it", "Pick up any part of a layer")
    f.say("mark", "Moon")
    f.keys("m")
    f.pace = 3
    f.stroke(round_way(MOON, 92, 88, np.linspace(-2.2, 4.0, 130), 0.5))
    f.hold(0.5)
    f.say("at", *MOON)
    f.say("down")
    for i in range(1, 49):
        u = i / 48
        u = u * u * (3 - 2 * u)
        f.say("at", MOON[0] + (UP[0] - 56 - MOON[0]) * u, MOON[1] + (UP[1] - 56 - MOON[1]) * u)
        f.shoot()
    f.say("up")
    f.hold(0.15)
    f.say("corner", 2)
    f.say("down")
    for _ in range(40):
        f.say("by", 2.9, 2.9)
        f.shoot()
    f.say("up")
    f.hold(0.15)
    f.keys("enter", "m")
    f.say("gone")
    f.hold(0.6)
    f.quiet()


def paint_owl(f):
    f.caption("Zoom in for the small things", "From 5% to 3200%")
    f.say("layer", "Owl")
    f.fly(1.5, 1112, 372, 3.9)
    f.pace = 9
    owl(f, 1112, 431)
    f.say("gone")
    f.hold(0.9)


def cut_edges(f):
    """Takes away what was painted beyond the window, which is not filmed."""
    view, f.pace = f.view, NEVER
    f.look(800, 480, 0.6)
    f.keys("m")
    f.say("key", "m", "shift")
    f.stroke([(0, 62, 0.5), (800, 480, 0.5), (1600, 898, 0.5)])
    f.say("key", "i", "ctrl")
    for name in ("Sky", "Moon", "Far", "Smoke", "Fire", "Mid", "Front", "Light", "Trees", "Grass"):
        f.say("mark", name)
        f.keys("delete")
    f.say("key", "d", "ctrl")
    f.say("key", "m", "shift")
    f.say("key", "m", "shift")
    f.keys("m")
    f.say("mark", "Owl")
    f.quiet()
    f.look(*view)


def paint_name(f):
    f.caption("The canvas has no edges", "Paint as far as you like in any direction")
    cut_edges(f)
    f.fly(2.6, 800, 832, 0.34)
    f.hold(0.2)
    f.say("layer", "Name")
    f.keys("m")
    top = 1078
    loops, tall = letters("BRUSHFIRE", -1300, top, 4200)
    f.pace = NEVER
    for is_hole, places in loops:
        key = "alt" if is_hole else "shift"  # takes away from the area, or adds to it
        f.say("hold", key)
        f.passed = 0  # what is left over from the last one lets the paint below begin slowly
        f.stroke(places)
        f.say("let", key)
        for _ in range(2 if is_hole else 4):
            f.shoot()
    f.keys("m")
    f.quiet()
    f.hold(0.2)
    f.pace = 6
    for i in range(6):
        t = i / 5
        y = top + 45 + (tall - 90) * t
        f.brush(AIR, 290, ramp(FLAME, t), hard=0.2)
        row = way([(-1500, y), (-400, y + 25), (1500, y - 25), (3100, y)], 75)
        f.stroke(row if i % 2 == 0 else row[::-1])
    f.say("key", "d", "ctrl")
    f.say("gone")
    f.caption("Brushfire", "Free and open source  ·  github.com/DustyPolk/brushfire")
    f.hold(3.6)


# Out of the script and into a file

# What plays a film takes its colors for those of bt709. They must be made that way as well, or reds turn to orange.
COLORS = ["-color_primaries", "bt709", "-color_trc", "bt709", "-colorspace", "bt709"]


def film_colors(pixels):
    """The step for FFmpeg from the colors of the screen to those of a film."""
    return f"scale=out_color_matrix=bt709:out_range=tv,format={pixels}"


def run(*command, **more):
    subprocess.run(list(map(str, command)), check=True, **more)


def shoot(f, folder):
    """The bare window without any loss: raw.mkv."""
    (folder / "script.txt").write_text("\n".join(f.lines) + "\n")
    env = dict(os.environ, SDL_VIDEODRIVER="offscreen", HOME=str(folder))
    drive = subprocess.Popen([DRIVE, "script.txt"], cwd=folder, env=env, stdout=subprocess.PIPE)
    run("ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}", "-r", FPS, "-i", "-",
        "-c:v", "libx264rgb", "-preset", "ultrafast", "-qp", 0, "raw.mkv", cwd=folder, stdin=drive.stdout)
    if drive.wait() != 0:
        sys.exit("drive did not get to the end of the script")


def draw_frame(folder):
    """What is around the window, with a hole for it: frame.png."""
    run("magick", "-size", "1920x1080", "radial-gradient:#2a1622-#0c0710",
        "(", "-size", "1920x1080", "xc:none", "-fill", "#000000b0", "-draw", "roundrectangle 160,42 1759,944 14,14", "-blur", "0x18", ")", "-composite",
        "-fill", "none", "-stroke", "#ffffff30", "-strokewidth", 2, "-draw", "roundrectangle 159,31 1760,932 15,15", "-depth", 8, "ground.png", cwd=folder)
    run("magick", "ground.png", "(", "-size", "1920x1080", "xc:white", "-fill", "black", "-draw", "roundrectangle 160,32 1759,931 14,14", ")",
        "-alpha", "off", "-compose", "CopyOpacity", "-composite", "-depth", 8, "frame.png", cwd=folder)


def words(captions, end, folder):
    """The steps for FFmpeg that write each caption below the window: from which second on, the large line, the small line."""
    steps = ""
    ends = [start for start, _, _ in captions[1:]] + [end]
    for i, ((start, large, small), end) in enumerate(zip(captions, ends)):
        shows = f"min(1\\,({end:.3f}-t)/0.2)"
        if i > 0:
            shows = f"min(1\\,(t-{start:.3f})/0.25)*{shows}"
        for text, font, size, y, color in ((large, "Bold", 50, 950, "0xffd9a0"), (small, "Regular", 29, 1021, "0xd8c6cf")):
            name = f"{font.lower()}{i}.txt"
            (folder / name).write_text(text)
            steps += (f",drawtext=fontfile={FONT.format(font)}:textfile={name}:expansion=none:fontsize={size}:fontcolor={color}"
                      f":x=(w-text_w)/2:y={y}:y_align=font:enable='between(t,{start:.3f},{end:.3f})':alpha='{shows}'")
    return steps


def finish(f, folder):
    """Both of them with the words: trailer.mp4, and trailer.webp for the README."""
    draw_frame(folder)
    steps = "[0:v]pad=1920:1080:160:32[v];[v][1:v]overlay=format=gbrp"
    steps += words([(start / FPS, large, small) for start, large, small in f.captions], f.pictures / FPS + 9, folder)  # the last one stays
    run("ffmpeg", "-v", "error", "-y", "-i", "raw.mkv", "-i", "frame.png", "-filter_complex", f"{steps},{film_colors('yuv420p')}[out]",
        "-map", "[out]", *COLORS, "-c:v", "libx264", "-preset", "medium", "-crf", 20, "-tune", "animation", "-movflags", "+faststart",
        "trailer.mp4", cwd=folder)
    run("ffmpeg", "-v", "error", "-y", "-i", "trailer.mp4", "-vf", "fps=24,scale=1200:-2:flags=lanczos:out_color_matrix=bt601",
        "-c:v", "libwebp_anim", "-q:v", 84, "-compression_level", 4, "-loop", 0, "-an", "trailer.webp", cwd=folder)


if __name__ == "__main__":
    folder = Path(sys.argv[1] if len(sys.argv) > 1 else ROOT / "out" / "trailer").resolve()
    folder.mkdir(parents=True, exist_ok=True)
    film = Film()
    for part in (paint_sky, paint_moon, paint_fire, clip_light, paint_trees, lift_moon, paint_owl, paint_name):
        part(film)
    shoot(film, folder)
    finish(film, folder)
    print(f"{film.pictures / FPS:.1f} s: {folder / 'trailer.mp4'} and {folder / 'trailer.webp'}")
