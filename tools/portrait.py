#!/usr/bin/env python3
"""Paints the Mona Lisa of the README and films it: portrait.py [FOLDER]

No hand drew her. This works like a painter who looks at a model: it looks at what is on the canvas, plans strokes where that differs from the
model, and the app paints them with its own brushes. Wide ones come first, then the Blend brush, soft layers of the airbrush, and at last single
lines for lashes and hair (portrait_lines.py). Without a folder, all of it goes to out/portrait/. Copy mona-lisa.mp4, mona-lisa.avif and
portrait.jpg from there to docs/. Stages that are painted already are used again. Delete stages/ in the folder to paint them anew.

The model is tools/portrait/model.webp. It was made from a scan of Leonardo's painting, which is in the public domain: without the cracks, in other
colors, and with a moon and fires behind her. Her irises are in eyes.webp. In maps.png, red is skin, green is hair, and blue is all of her.

It needs what trailer.py needs, and OpenCV for Python. Places are those of the canvas. She is 3840 by 5720 pixels large.
"""
import math
import os
import pickle
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from typing import NamedTuple

import cv2
import numpy as np

import portrait_lines as lines
import trailer
from portrait_lines import H, LIGHT, MOON_R, MOON_X, MOON_Y, W, Stroke, calm, hexa, line, smooth
from trailer import DRIVE, FPS, NEVER, ROOT, Film, run

DATA = Path(__file__).resolve().parent / "portrait"
EYES_AT = (1430, 1260)

ALL = (1920, 2870, 0.1445)     # views: the place in the middle, and the zoom
BESIDE = (3460, 2870, 0.1445)  # with room for the library
BUST = (1900, 2100, 0.262)
HEAD = (1880, 1560, 0.432)
FACE = (1800, 1560, 0.50)
DRESS = (1900, 4350, 0.425)
LAST = (1850, 1490, 0.44)
HOOK, FADE = 1.4, 0.3          # s of the last view that come before everything else, and how long that goes over into the beginning
SLOW = 7                       # the first strokes that blend, which the film shows slowly


def blur(picture, radius):
    return cv2.GaussianBlur(picture, (0, 0), radius) if radius > 0.15 else picture


def wider(area, by):
    return cv2.dilate(area, np.ones((by, by)))


def narrower(area, by):
    """An area without its border. That of the painting does not count as one."""
    return cv2.erode(area, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (by | 1, by | 1)))


class Model:
    """What she should look like, and what is where."""

    def __init__(self):
        self.picture = cv2.imread(str(DATA / "model.webp")).astype(np.float32) / 255
        eyes, (x, y) = cv2.imread(str(DATA / "eyes.webp")).astype(np.float32) / 255, EYES_AT
        self.detailed = self.picture.copy()
        self.detailed[y:y + eyes.shape[0], x:x + eyes.shape[1]] = eyes
        self.calm = blur(self.picture, 8)
        maps = cv2.resize(cv2.imread(str(DATA / "maps.png")), (W, H), interpolation=cv2.INTER_CUBIC).astype(np.float32) / 255
        self.figure, self.hair, self.skin = (np.clip(m, 0, 1) for m in cv2.split(maps))

        x, y = np.arange(W, dtype=np.float32)[None], np.arange(H, dtype=np.float32)[:, None]

        def box(x0, y0, x1, y1):
            return np.clip(np.minimum(np.minimum(x - x0, x1 - x) / 40, np.minimum(y - y0, y1 - y) / 40), 0, 1)

        def yes(area):
            return area.astype(np.float32)

        near = wider(self.skin, 13)
        bare = np.clip(1 - 1.6 * self.hair, 0, 1)
        self.face, self.hands = yes(near * (y < 3200) > 0.3), yes(near * (y > 4000) > 0.3)
        self.cloth, self.land = yes(wider(self.figure, 9) - self.skin > 0.4), yes(self.figure < 0.6)
        self.features = np.maximum.reduce([box(1400, 1210, 2120, 1420), box(1560, 1560, 1840, 1740), box(1540, 1730, 1900, 1870)])
        self.rich = np.maximum.reduce([box(1150, 2780, 2120, 3500), box(1400, 3300, 2000, 4040), box(1700, 2560, 3300, 3700),
                                       box(360, 3880, 1240, 4760), box(1960, 4440, 3060, 5140)])  # gathers, gauze and silk
        busy = blur(np.abs(self.picture - blur(self.picture, 40)).max(-1), 20)
        self.cheeks = self.face * bare * (busy < 0.045)      # wide and smooth, so that it can be blended
        self.palms = narrower(self.hands, 55) * (busy < 0.07)  # not at the border: the Blend brush would pull skin over the cloth
        self.even_skin = self.face * bare * (busy < 0.060) * (1 - self.features)
        self.inner_skin = narrower(yes(self.skin > 0.5), 81)
        off = np.hypot(x - MOON_X, y - MOON_Y) - MOON_R
        self.moon = np.clip(-off / 20, 0, 1) * self.land
        self.rim = np.clip(2 - np.abs(off) / 24, 0, 1) * self.land
        self.edges = np.maximum.reduce([wider(a, 61) * wider(1 - a, 61) for a in (yes(self.figure > 0.5), yes(self.skin > 0.5), yes(self.hair > 0.3))])
        self.locks = yes(wider(self.hair, 25) > 0.15)


# How strokes are planned

class Pass(NamedTuple):
    brush: str
    size: float
    opacity: float
    grid: float         # the distance between two strokes, in parts of the size
    off: float          # how far the canvas may be from the model before a place gets a stroke, 0 to 1
    longest: int        # steps of a stroke at most, each half the size
    loose: float        # how much the color may change along a stroke
    shake: float = 0.0  # how much the colors differ from the model


def air(size, off):
    """A soft layer. The smaller the brush, the more it covers and the further apart its strokes are."""
    opacity, grid, longest, loose = {150: (0.50, 0.30, 8, 0.25), 80: (0.55, 0.32, 8, 0.22), 42: (0.60, 0.36, 10, 0.20), 24: (0.70, 0.45, 10, 0.18),
                                     13: (0.80, 0.60, 12, 0.16), 7.5: (0.90, 0.75, 12, 0.15), 5: (0.95, 0.80, 12, 0.15)}[size]
    return Pass("airbrush", size, opacity, grid, off, longest, loose)


def smaller(picture, k):
    return picture if k == 1 else cv2.resize(picture, (round(W / k), round(H / k)), interpolation=cv2.INTER_AREA)


def along(picture, size):
    """The way of the lines of equal brightness, as two parts of a unit vector for each place."""
    light = blur(picture @ LIGHT, max(1.0, 0.35 * size))
    gx, gy = cv2.Sobel(light, cv2.CV_32F, 1, 0), cv2.Sobel(light, cv2.CV_32F, 0, 1)
    xx, xy, yy = (blur(t, max(2.0, 0.8 * size)) for t in (gx * gx, gx * gy, gy * gy))
    angle = 0.5 * np.arctan2(2 * xy, xx - yy) + np.pi / 2
    return np.cos(angle), np.sin(angle)


def follow(x, y, ways, distance, longest, goes_on, turn):
    """Places along the lines of equal brightness, for as long as it goes on."""
    dx, dy = ways
    out, ox, oy = [], 0.0, 0.0
    for n in range(longest):
        a, b = float(dx[int(y), int(x)]), float(dy[int(y), int(x)])
        if n > 0:
            turn = 1 if a * ox + b * oy >= 0 else -1
        a, b = turn * a, turn * b
        size = max(1e-6, math.hypot(a + ox, b + oy))
        ox, oy = (a + ox) / size, (b + oy) / size
        x, y = x + distance * ox, y + distance * oy
        if not goes_on(x, y):
            break
        out.append((x, y))
    return out


def plan(model, now, how, inside, detail=None, seed=1):
    """The strokes of one pass, each in the mean color of its way. They are planned on a smaller picture if the brush is wide."""
    r = np.random.default_rng(seed)
    k = max(1.0, how.size / 12)
    size = how.size / k
    if how.size >= 20:
        inside = narrower(inside, int(1.2 * how.size))  # so that a wide brush stays inside. A soft one reaches further than its size tells
    want, have = blur(smaller(model.picture, k), max(0.35, 0.14 * size)), smaller(now, k)
    inside = np.float32(smaller(inside, k) > 0.5)
    h, w = want.shape[:2]
    gap = want - have
    away = np.sqrt(((blur(gap, 0.18 * size) * np.float32([0.7, 1.1, 1.0]))**2).mean(-1)) * inside
    if detail is not None:
        away *= smaller(detail, k)
    ways = along(want, size)
    cell = max(1.0, how.grid * size)
    rows, columns = int(h / cell), int(w / cell)
    ys, xs = (np.arange(rows + 1) * cell).astype(int), (np.arange(columns + 1) * cell).astype(int)
    edge = 0.42 * size  # so much of the brush may not reach over the border of the painting
    out = []
    for j, i in zip(*np.nonzero(cv2.resize(away, (columns, rows), interpolation=cv2.INTER_AREA) > how.off)):
        part = away[ys[j]:ys[j + 1], xs[i]:xs[i + 1]]
        y, x = np.unravel_index(part.argmax(), part.shape)
        x, y = min(w - 1 - edge, max(edge, float(x + xs[i]))), min(h - 1 - edge, max(edge, float(y + ys[j])))
        first, sign = want[int(y), int(x)], np.sign(gap[int(y), int(x)].sum())

        def goes_on(u, v):
            if not (edge <= u <= w - 1 - edge and edge <= v <= h - 1 - edge) or not inside[int(v), int(u)]:
                return False
            return np.abs(want[int(v), int(u)] - first).sum() <= how.loose and np.sign(gap[int(v), int(u)].sum()) == sign

        there, back = (follow(x, y, ways, size / 2, how.longest // 2, goes_on, turn) for turn in (1, -1))
        places = back[::-1] + [(x, y)] + there
        if len(places) == 1:
            a, b = 0.2 * size * float(ways[0][int(y), int(x)]), 0.2 * size * float(ways[1][int(y), int(x)])
            places = [(x - a, y - b), (x + a, y + b)]
        color = np.mean([want[min(h - 1, max(0, int(v))), min(w - 1, max(0, int(u)))] for u, v in places], 0)
        if how.shake:
            color = color * (1 + how.shake * r.normal()) + 0.35 * how.shake * r.normal(size=3)
        out.append(Stroke(how.brush, how.size, how.opacity, hexa(color), [((u + 0.5) * k, (v + 0.5) * k, 1.0) for u, v in places]))
    r.shuffle(out)
    return out


def blends(model, inside, size, seed=1):
    """Short strokes with the Blend brush all over an area, so that the rough ones run into each other."""
    r = np.random.default_rng(seed)
    k = size / 12
    ways, inside = along(blur(smaller(model.picture, k), 3.5), 12), smaller(inside, k)
    h, w = inside.shape

    def goes_on(x, y):
        return 0 <= x < w and 0 <= y < h and inside[int(y), int(x)] > 0.5

    out = []
    for y in np.arange(0, h, 6):
        for x in np.arange(0, w, 6):
            u, v = x + r.uniform(-2.4, 2.4), y + r.uniform(-2.4, 2.4)
            places = [(u, v)] + follow(u, v, ways, 6, 5, goes_on, r.choice((-1, 1))) if goes_on(u, v) else []
            if len(places) > 2:
                out.append(line("blend", size, 0.5, None, (np.array(places) + 0.5) * k, [1] * len(places)))
    r.shuffle(out)
    return out


def slow_blends(model, size=88):
    """The first strokes with the Blend brush, long and to and fro, as a hand would make them."""
    k = size / 12
    ways, inside = along(blur(smaller(model.picture, k), 3.5), 12), smaller(model.cheeks, k)

    def goes_on(x, y):
        return inside[int(y), int(x)] > 0.5

    out = []
    for x, y, long in ((1690, 930, 12), (1790, 1040, 10), (1960, 1610, 10), (2040, 1620, 12), (2110, 1700, 12), (2030, 1890, 10), (1930, 2230, 12)):
        back, there = (follow(x / k, y / k, ways, 6, long, goes_on, turn) for turn in (-1, 1))
        p = smooth(np.array(back[::-1] + [(x / k, y / k)] + there) * k, 16)
        side, t = lines.ahead_and_across(p)[1], np.linspace(0, 1, len(p))[:, None]
        p = calm(np.vstack([p - 22 * side * (1 - t), (p + 34 * side * (1 - t))[::-1], p + side * (34 + 26 * t)]), 4)
        out.append(line("blend", size, 0.55, None, p, [1] * len(p)))
    return out


def wash():
    """One long stroke around the border and then to and fro. A stroke does not add up where it crosses itself, so the tone is even."""
    r = np.random.default_rng(2)
    x0, y0, x1, y1 = 250, 250, W - 250, H - 250
    corners = [(x0, y0), (x1, y0), (x1, y1), (x0, y1), (x0, y0)]
    for i in range(15):
        row = [(x0 + (x1 - x0) * q, y0 + 372 * i + 60 * (q - 0.5) * (1 if i % 2 else -1) + r.normal(0, 14)) for q in np.linspace(0, 1, 9)]
        corners += row if i % 2 else row[::-1]
    places = [p for a, b in zip(corners, corners[1:]) for p in np.linspace(a, b, 8)[:-1]]
    return [line("matte-gouache", 500, 0.62, "9c6a47", np.clip(places, (x0, y0), (x1, y1)), [1] * len(places))]


def in_turn(layers, when, lag, seed):
    """The strokes of many layers in one order: each layer goes over the area as `when` tells, and the next one follows at a distance."""
    r = np.random.default_rng(seed)
    out = []
    for i, strokes in enumerate(layers):
        for s in strokes:
            x, y, _ = s.places[len(s.places) // 2]
            out.append((when(x, y) + lag * i + 0.03 * r.random(), s))
    return [s for _, s in sorted(out, key=lambda o: o[0])]


# The painting

class Easel:
    """The painting after each stage, as a file of the app and as a picture. `strokes` has those of each stage."""

    def __init__(self, model, folder):
        self.model, self.folder = model, folder / "stages"
        self.folder.mkdir(exist_ok=True)
        self.strokes, self.last, self.now = {}, None, None

    def paint(self, strokes, begin, end):
        """Paints on what `begin` left, and gives a picture of it."""
        f = Still()
        if begin:
            f.say("open", self.folder / f"{begin}.brushfire")
        f.look(-9000, -9000, 1.0)
        f.play(strokes, 1)
        f.say("dump", self.folder / f"{end}.brushfire")
        f.say("export", self.folder / f"{end}.png", 0, 0, W, H)
        (self.folder / "script.txt").write_text("\n".join(f.lines) + "\n")
        env = dict(os.environ, SDL_VIDEODRIVER="offscreen", HOME=str(self.folder))
        subprocess.run([DRIVE, "script.txt"], cwd=self.folder, env=env, check=True)
        return self.seen(end)

    def seen(self, name):
        return cv2.imread(str(self.folder / f"{name}.png")).astype(np.float32) / 255

    def stage(self, name, make):
        """`make` gives the strokes, from what is on the canvas. A stage that is there already is not painted again."""
        kept = self.folder / f"{name}.strokes"
        if kept.exists():
            self.strokes[name], self.now = pickle.loads(kept.read_bytes()), self.seen(name)
        else:
            self.strokes[name] = make()
            self.now = self.paint(self.strokes[name], self.last, name)
            kept.write_bytes(pickle.dumps(self.strokes[name]))
        off = 255 * float(np.abs(self.now - self.model.picture).mean())
        print(f"{name}: {len(self.strokes[name]):,} strokes, now off by {off:.1f} of 255", flush=True)
        self.last = name

    def rough(self, *passes):
        """Passes all over an area, the next one planned from what the one before has left."""
        out, now, begin = [], self.now, self.last
        for i, (how, inside) in enumerate(passes):
            strokes = plan(self.model, now, how, inside, seed=i + len(self.strokes) * 10)
            out += strokes
            now, begin = self.paint(strokes, begin, "try"), "try"
        return out

    def layered(self, passes, when, lag, before=(), after=()):
        """Passes that follow each other over an area, so that rough, half done and finished parts lie side by side while it is painted."""
        layers, now, begin = [list(before)], self.now, self.last
        if before:
            now, begin = self.paint(before, begin, "try"), "try"
        for i, (how, inside, detail) in enumerate(passes):
            layers.append(plan(self.model, now, how, inside, detail, seed=i + len(self.strokes) * 10))
            now, begin = self.paint(layers[-1], begin, "try"), "try"
        return in_turn(layers + [list(after)], when, lag, len(self.strokes))


def paint_her(model, folder):
    easel = Easel(model, folder)
    everywhere = np.ones((H, W), np.float32)
    face, hands, cloth, land, rich = model.face, model.hands, model.cloth, model.land, model.rich

    easel.stage("sketch", lambda: lines.pencil(model))
    easel.stage("wash", wash)
    easel.stage("flat", lambda: easel.rough((Pass("flat-bristle", 260, 1, 0.42, 0.045, 8, 0.40, 0.035), everywhere),
                                            (Pass("round-bristle", 140, 1, 0.48, 0.045, 9, 0.36, 0.03), everywhere)))
    easel.stage("form", lambda: easel.rough((Pass("round-oil-brush", 76, 1, 0.52, 0.040, 10, 0.32, 0.025), everywhere),
                                            (Pass("matte-gouache", 42, 1, 0.58, 0.034, 12, 0.30, 0.02), everywhere)))
    easel.stage("near", lambda: easel.rough((Pass("matte-gouache", 24, 1, 0.62, 0.034, 12, 0.26, 0.015), np.maximum.reduce([face, hands, rich])),
                                            (Pass("matte-gouache", 13, 1, 0.65, 0.034, 12, 0.22, 0.01), model.features)))
    easel.stage("blend", lambda: slow_blends(model) + blends(model, model.cheeks, 64))

    # Her face: soft layers from the forehead down
    easel.stage("soft", lambda: easel.layered(
        [(air(150, 0.007), face, None), (air(80, 0.007), face, None), (air(42, 0.0085), face, None), (air(24, 0.010), face, None),
         (air(13, 0.011), face, None), (air(7.5, 0.011), face, None), (air(5, 0.012), model.features * face, None)],
        lambda x, y: (y - 760) / 2400 + 0.06 * (x - 1300) / 1000, 0.075))
    easel.stage("skin", lambda: lines.grain(model, model.even_skin, 90, 0.14, 7) + lines.pores(model, model.even_skin))
    easel.stage("lips", lambda: lines.lips(model))
    irises, lights = lines.irises(model)
    easel.stage("eyes", lambda: irises + lines.lashes() + lines.brows() + lights)

    # What she wears, from the neckline to both sides, and then her hands from left to right. Wide strokes cover all that is left of the rough ones.
    base, fold = Pass("airbrush", 80, 0.8, 0.8, 0.0001, 8, 0.30), 0.72 + 0.28 * rich
    easel.stage("cloth", lambda: easel.layered(
        [(base, cloth, None), (air(80, 0.013), cloth, None), (air(42, 0.013), cloth, fold), (air(24, 0.013), cloth, fold),
         (air(13, 0.014), cloth, fold), (air(7.5, 0.015), cloth * rich, None), (air(5, 0.018), cloth * rich, None)],
        lambda x, y: (y - 2100) / 3600 + 0.25 * abs(x - 1900) / 1900, 0.08))
    easel.stage("hands", lambda: easel.layered(
        [(air(80, 0.008), hands, None), (air(42, 0.009), hands, None), (air(24, 0.010), hands, None), (air(13, 0.011), hands, None),
         (air(7.5, 0.011), hands, None), (air(5, 0.016), hands, None)],
        lambda x, y: (x - 880) / 1350, 0.10, blends(model, model.palms, 60, 9), lines.grain(model, hands * model.inner_skin, 60, 0.10, 8)))
    easel.stage("nails", lambda: lines.nails(model))

    # What is behind her, from the ground up to the moon, and then all edges
    far = 0.55 + 0.45 * model.moon
    easel.stage("land", lambda: easel.layered(
        [(base, land, None), (air(150, 0.012), land, None), (air(80, 0.011), land, None), (air(42, 0.011), land, far), (air(24, 0.013), land, far),
         (air(13, 0.015), land, far), (air(7.5, 0.017), land, far), (air(5, 0.016), land * model.moon, None)],
        lambda x, y: (3300 - y) / 3300 if y < 3300 else (y - 3300) / 24000, 0.09))
    free = (1 - wider(model.features, 9) * face) * (1 - model.inner_skin) * (1 - lines.on_nails())
    near = np.maximum(np.clip(0.62 + 0.38 * model.edges + 0.38 * model.locks + 1.2 * model.rim, 0, 1.8), 2.4 * model.skin)
    easel.stage("edges", lambda: easel.layered([(air(24, 0.026), free, near), (air(13, 0.026), free, near), (air(7.5, 0.028), free, near)],
                                               lambda x, y: y / H, 0.12))
    easel.stage("hair", lines.hair)
    easel.stage("sparks", lambda: lines.stars_and_sparks(model))
    return easel


# The film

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
                self.say("brush", s.brush, float(s.size), float(s.opacity), 0.0, 0.0 if s.brush == "airbrush" else 1.0, 1.0)
            if s.color:  # to pick a color would put away a brush that blends
                self.color(s.color)
            self.stroke(s.places)
        if view:
            self.look(*view)
        self.say("quick", "off")

    def stroke(self, points):
        """One that begins on the bar would move its sliders. So it is made in the middle of the window, and no picture is taken meanwhile."""
        x, y, _ = points[0]
        if (y - self.view[1]) * self.view[2] + 480 > 66:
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
            self.point(x, y, 0.70)
            self.hold(0.35)
        self.say("up")


class Still(Portrait):
    """The same without a film, in a small window."""

    def __init__(self):
        super().__init__()
        self.lines[0] = "size 320 240 1"

    def shoot(self):
        self.pictures += 1


def sketch(f, strokes):
    f.look(*ALL)
    f.caption("It begins with a sketch", "A soft pencil: a few lines to build her up, then outlines and hatching")
    f.hold(0.35)
    f.play(strokes["sketch"], 2.8, BUST)
    f.hold(0.25)


def flat_colors(f, strokes):
    f.look(*BUST)
    f.caption("102 brushes in eleven sets", "And yours from Procreate, Photoshop and GIMP")
    f.play(strokes["wash"], 0.7, BESIDE)
    f.say("key", "b", "shift")
    f.hold(0.4)
    f.click(935, 323)  # the set for painting
    f.hold(0.5)
    f.play(strokes["flat"], 2.3)
    f.say("key", "b", "shift")
    f.hold(0.2)


def studio(f, _):
    """The oil brush in the studio: with less paint of its own it shows more of what lies below, and then it drags that further along."""
    f.look(*BESIDE)
    f.caption("Make your own brushes", "About a hundred settings, and a pad that shows at once what they do")
    f.color("fff1d2")
    f.say("studio", "round-oil-brush")
    f.say("wait", 400)
    f.hold(0.4)
    f.point(60, 331, 0.35, (800, 500))
    f.click(60, 331)  # the section for wet paint
    f.hold(0.35)
    f.drag(166, 477, 250)
    f.drag(276, 516, 592)
    f.point(1548, 30, 0.35)
    f.click(1548, 30)


def rough_shapes(f, strokes):
    f.look(*BESIDE)
    f.caption("Rough shapes first", "Wide brushes for light and shadow, and then smaller ones")
    f.play(strokes["form"], 2.5, BUST)
    f.play(strokes["near"], 1.3, HEAD)


def blending(f, strokes):
    f.look(*HEAD)
    f.caption("Then blend", "The Blend brush pushes the paint around like a finger")
    f.fly(0.8, 1800, 1290, 0.80)
    f.play(strokes["blend"][:SLOW], 4.4, (1860, 1800, 0.80))
    f.play(strokes["blend"][SLOW:], 1.8, HEAD)


def soft_light(f, strokes):
    f.look(*HEAD)
    f.caption("Soft light, layer by layer", "An airbrush, from 150 pixels wide down to 5")
    f.play(strokes["soft"], 4.8, (1800, 1640, 0.50))


def skin_and_lips(f, strokes):
    f.look(1800, 1640, 0.50)
    f.caption("The texture of skin", "A spray brush, and creases as thin as a hair")
    f.play(strokes["skin"], 1.9, (1730, 1660, 1.15))
    f.play(strokes["lips"], 1.1)
    f.hold(0.35)


def eyes(f, strokes):
    f.look(1730, 1660, 1.15)
    f.caption("Down to the last eyelash", "Every line of the iris is a stroke of its own")
    f.fly(0.7, 1752, 1330, 1.55)
    f.play(strokes["eyes"], 3.7)
    f.hold(0.2)
    f.fly(0.9, *FACE)
    f.hold(0.4)


def velvet_and_silk(f, strokes):
    f.look(*FACE)
    f.caption("Velvet, silk and gold", "Strokes follow the folds")
    f.fly(0.7, 1900, 3050, 0.425)
    f.play(strokes["cloth"], 3.2, DRESS)


def both_hands(f, strokes):
    f.look(*DRESS)
    f.caption("From rough to finished", "Her hands are blended, shaded and sprayed in one go")
    f.fly(0.7, 1640, 4560, 0.58)
    f.play(strokes["hands"], 2.7)
    f.play(strokes["nails"], 1.2, (2000, 4880, 1.20))
    f.hold(0.2)


def night(f, strokes):
    f.look(2000, 4880, 1.20)
    f.caption("A moon and burning hills", "Our own night behind her")
    f.fly(0.8, 1900, 2750, 0.425)
    f.play(strokes["land"], 3.2, (1900, 1250, 0.425))
    f.play(strokes["edges"], 0.7, (1900, 1300, 0.425))


def strands(f, strokes):
    f.look(1900, 1300, 0.425)
    f.caption(f"{len(strokes['hair']) // 1000},000 strokes of hair", "Dark strands first, and then the light on them")
    f.play(strokes["hair"], 4.0, (1800, 1700, 0.50))


def ending(f, strokes):
    f.look(1800, 1700, 0.50)
    f.caption(f"{sum(map(len, strokes.values())) // 1000},000 strokes", "All of them made with the brushes of the app")
    f.fly(1.0, *ALL)
    f.play(strokes["sparks"], 0.7)
    f.say("gone")
    f.hold(0.8)
    f.say("export", "portrait.png", 16, 16, W - 16, H - 16)
    f.quiet()
    f.caption("Brushfire", "Free and open source  ·  github.com/DustyPolk/brushfire")
    f.fly(2.6, *LAST)
    f.hold(2.0)


# Each scene, and the stage whose end is its beginning
SCENES = [(sketch, None), (flat_colors, "sketch"), (studio, "flat"), (rough_shapes, "flat"), (blending, "near"), (soft_light, "blend"),
          (skin_and_lips, "soft"), (eyes, "lips"), (velvet_and_silk, "eyes"), (both_hands, "cloth"), (night, "nails"), (strands, "edges"),
          (ending, "hair")]


def shoot(easel, number, folder):
    """Films one scene in its own folder."""
    make, stage = SCENES[number]
    folder = folder / f"scene-{number:02d}"
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir()
    f = Portrait()
    if stage:
        shutil.copy(easel.folder / f"{stage}.brushfire", folder / "Mona-Lisa.brushfire")
        f.say("open", "Mona-Lisa.brushfire")
    else:
        f.say("save", "Mona-Lisa.brushfire")
    f.quiet()
    f.keys("b", "c", "l")  # closes the panels
    f.quiet()
    make(f, easel.strokes)
    trailer.shoot(f, folder)
    print(f"{make.__name__}: {f.pictures / FPS:.1f} s", flush=True)
    return f


def finish(scenes, folder):
    """The film in its frame with the words, the same as a picture that moves, for a web page, and her portrait. The last view comes first as
    well: where only one picture is shown, it is the one with her."""
    trailer.draw_frame(folder)
    captions, pictures = [(0, "Meet Brushfire", "A fast painting app for Linux")], 0
    for f in scenes:
        captions += [(HOOK + (pictures + start) / FPS, large, small) for start, large, small in f.captions]
        pictures += f.pictures
    names = [f"scene-{i:02d}/raw.mkv" for i in range(len(scenes))]
    (folder / "scenes.txt").write_text("".join(f"file '{name}'\n" for name in names))
    steps = (f"[0:v]settb=AVTB,fps={FPS}[a];[1:v]settb=AVTB,fps={FPS}[b];[a][b]xfade=duration={FADE}:offset={HOOK},pad=1920:1080:160:32[v];"
             "[v][2:v]overlay=format=gbrp" + trailer.words(captions, HOOK + pictures / FPS + 9, folder) +
             f",split[all][half];[all]{trailer.film_colors('yuv420p')}[film];[half]fps=30,{trailer.film_colors('yuv420p10le')}[page]")
    # GitHub serves a picture of 15 MB as a plain file, and one below 10 MB as a picture.
    run("ffmpeg", "-v", "error", "-y", "-sseof", -(HOOK + FADE), "-i", names[-1], "-f", "concat", "-i", "scenes.txt", "-i", "frame.png",
        "-filter_complex", steps,
        "-map", "[film]", *trailer.COLORS, "-c:v", "libx264", "-preset", "slow", "-crf", 17, "-movflags", "+faststart", "mona-lisa.mp4",
        "-map", "[page]", *trailer.COLORS, "-c:v", "libsvtav1", "-preset", 5, "-crf", 27, "-svtav1-params", "tune=0", "-loop", 0, "mona-lisa.avif",
        cwd=folder)
    run("magick", f"scene-{len(scenes) - 1:02d}/portrait.png", "-filter", "Lanczos", "-resize", "2560x", "-quality", 92, "portrait.jpg", cwd=folder)
    return HOOK + pictures / FPS


if __name__ == "__main__":
    folder = Path(sys.argv[1] if len(sys.argv) > 1 else ROOT / "out" / "portrait").resolve()
    folder.mkdir(parents=True, exist_ok=True)
    easel = paint_her(Model(), folder)
    print(f"{sum(map(len, easel.strokes.values())):,} strokes")
    with ThreadPoolExecutor(3) as crew:
        scenes = list(crew.map(lambda number: shoot(easel, number, folder), range(len(SCENES))))
    print(f"{finish(scenes, folder):.1f} s: {folder / 'mona-lisa.mp4'}, and mona-lisa.avif and portrait.jpg beside it")
