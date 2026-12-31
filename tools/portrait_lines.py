"""What portrait.py draws line by line: the pencil drawing, her eyes, lips, skin and hair, stars and sparks.

Places are pixels of the painting. Colors are blue, green and red, from 0 to 1.
"""
import math
from typing import NamedTuple

import cv2
import numpy as np

import trailer

W, H = 3840, 5720
MOON_X, MOON_Y, MOON_R = 1905, 1190, 1000
LIGHT = np.float32([0.15, 0.55, 0.30])  # how bright blue, green and red are
PENCIL = "33241f"


class Stroke(NamedTuple):
    brush: str
    size: float
    opacity: float
    color: str | None  # a brush that blends has none
    places: list       # x, y, and how hard the pen presses


class Eye(NamedTuple):
    upper: list  # the edge of the upper lid, from left to right
    lower: list  # that of the lower lid, from right to left
    fold: list   # the fold above it
    iris: tuple  # its middle and its radius
    nose: int    # the side where the nose is: 1 is right, -1 is left


EYES = [
    Eye(upper=[(1443, 1339), (1462, 1322), (1482, 1311), (1502, 1303), (1522, 1299), (1542, 1299), (1562, 1302), (1582, 1309), (1600, 1320),
               (1614, 1333), (1625, 1346)],
        lower=[(1625, 1346), (1612, 1353), (1592, 1356), (1570, 1358), (1545, 1361), (1520, 1361), (1496, 1357), (1474, 1349), (1443, 1339)],
        fold=[(1444, 1322), (1456, 1300), (1476, 1285), (1506, 1275), (1540, 1272), (1575, 1277), (1605, 1290), (1630, 1310), (1642, 1330)],
        iris=(1560, 1319, 42), nose=1),
    Eye(upper=[(1806, 1338), (1830, 1324), (1858, 1311), (1884, 1301), (1906, 1295), (1930, 1292), (1955, 1293), (1980, 1298), (2005, 1307),
               (2030, 1317), (2062, 1326)],
        lower=[(2062, 1326), (2030, 1339), (2002, 1346), (1972, 1353), (1940, 1358), (1910, 1360), (1880, 1357), (1852, 1351), (1828, 1344),
               (1806, 1338)],
        fold=[(1818, 1318), (1835, 1295), (1860, 1277), (1890, 1267), (1925, 1265), (1960, 1272), (1995, 1287), (2022, 1304), (2046, 1320)],
        iris=(1943, 1319, 42), nose=-1),
]
BROWS = [([(1625, 1259), (1590, 1242), (1543, 1230), (1493, 1234), (1447, 1254), (1413, 1277)], -1),
         ([(1790, 1250), (1832, 1226), (1886, 1213), (1948, 1214), (2014, 1229), (2087, 1257)], 1)]
MOUTH = [(1580, 1777), (1602, 1783), (1632, 1789), (1662, 1795), (1692, 1799), (1722, 1800), (1760, 1802), (1792, 1800), (1822, 1795), (1846, 1787),
         (1864, 1774)]  # where both lips meet
UPPER_LIP = [(1580, 1776), (1612, 1769), (1648, 1763), (1682, 1759), (1704, 1764), (1728, 1761), (1764, 1762), (1804, 1764), (1840, 1767), (1864, 1773)]
LOWER_LIP = [(1580, 1778), (1614, 1815), (1650, 1836), (1700, 1843), (1750, 1841), (1792, 1829), (1832, 1806), (1864, 1775)]
# The tip of a finger and its way in degrees, how far behind the tip its joints are, and half the width and half the length of its nail
FINGERS = [((2214, 4836), 35, (112, 262), 24, 33), ((2136, 5034), 41, (120, 292), 25, 34), ((2004, 5064), 31, (104, 250), 21, 28)]

# Her hair falls to both sides of the parting. Each pair is a place at its outer and one at its inner border, from the top down.
HAIR = [
    [((1770, 548), (1700, 780)), ((1650, 585), (1600, 790)), ((1540, 660), (1500, 833)), ((1440, 790), (1428, 900)), ((1340, 946), (1392, 1000)),
     ((1280, 1066), (1384, 1110)), ((1266, 1180), (1380, 1230)), ((1262, 1310), (1380, 1360)), ((1242, 1430), (1388, 1480)),
     ((1240, 1570), (1404, 1600)), ((1242, 1710), (1434, 1730)), ((1246, 1850), (1494, 1850)), ((1258, 1990), (1580, 1966)),
     ((1262, 2130), (1620, 2090)), ((1250, 2280), (1590, 2240)), ((1236, 2430), (1510, 2400)), ((1240, 2580), (1462, 2540)),
     ((1262, 2730), (1440, 2690)), ((1300, 2850), (1420, 2830))],
    [((1770, 548), (1700, 780)), ((1920, 540), (1850, 782)), ((2080, 560), (1970, 800)), ((2230, 605), (2060, 880)), ((2350, 695), (2130, 975)),
     ((2460, 830), (2188, 1090)), ((2540, 980), (2224, 1210)), ((2585, 1130), (2240, 1340)), ((2612, 1300), (2242, 1480)),
     ((2632, 1470), (2238, 1610)), ((2655, 1640), (2220, 1740)), ((2680, 1820), (2200, 1860)), ((2696, 1990), (2210, 1980)),
     ((2690, 2130), (2272, 2090)), ((2660, 2280), (2290, 2220)), ((2610, 2430), (2314, 2360)), ((2560, 2570), (2334, 2500)),
     ((2510, 2700), (2326, 2640)), ((2450, 2830), (2310, 2790))],
]
HAIR_SHADE, HAIR_BODY, HAIR_SHINE = np.array([0.014, 0.013, 0.024]), np.array([0.038, 0.066, 0.145]), np.array([0.30, 0.45, 0.66])


# Lines

def hexa(color):
    return "".join(f"{round(255 * min(1.0, max(0.0, float(v)))):02x}" for v in color[::-1])


def step(x, a, b):
    """From 0 at a to 1 at b, slowly at both ends."""
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def smooth(corners, distance):
    """Places at even distances on a smooth line through some corners."""
    return np.array([p[:2] for p in trailer.way(corners, distance)])


def calm(places, k):
    """A line without its small bends: the mean of each place and k on both sides. Both ends stay."""
    places = np.asarray(places, float)
    k = min(k, (len(places) - 1) // 2)
    if k < 1:
        return places
    longer = np.pad(places, ((k, k), (0, 0)), mode="reflect", reflect_type="odd")
    total = np.cumsum(np.vstack([[0, 0], longer]), 0)
    return (total[2 * k + 1:] - total[:-2 * k - 1]) / (2 * k + 1)


def swell(n, power=1.0, first=0.05, last=0.95):
    """How hard the pen presses along a line of n places: most in the middle."""
    return np.sin(math.pi * np.linspace(first, last, n))**power


def line(brush, size, opacity, color, places, press):
    return Stroke(brush, float(size), float(opacity), color, [(float(x), float(y), float(p)) for (x, y), p in zip(places, press)])


def dot(brush, size, opacity, color, x, y):
    return line(brush, size, opacity, color, [(x, y), (x + 0.8, y)], (1, 1))


def ahead_and_across(places):
    """The way of a line at each place, and the way across it."""
    d = np.gradient(places, axis=0)
    d /= np.hypot(*d.T)[:, None] + 1e-6
    return d, np.c_[-d[:, 1], d[:, 0]]


# The pencil drawing

def chains(edges, least):
    """The lines in a picture of edges. Each begins at one of its ends if it has any."""
    left = np.pad(edges, 1)
    around = [(-1, 0), (0, 1), (1, 0), (0, -1), (-1, -1), (-1, 1), (1, 1), (1, -1)]
    count = sum(np.roll(left, (-a, -b), (0, 1)).astype(int) for a, b in around)
    out = []
    for y, x in sorted(zip(*np.nonzero(left)), key=lambda p: count[p]):
        if not left[y, x]:
            continue
        places, was = [], (0, 0)
        while True:
            left[y, x] = False
            places.append((x - 1, y - 1))
            open_ways = [(abs(a - was[0]) + abs(b - was[1]), a, b) for a, b in around if left[y + a, x + b]]
            if not open_ways:
                break
            was = min(open_ways)[1:]
            y, x = y + was[0], x + was[1]
        if len(places) >= least:
            out.append(np.array(places, float))
    return out


def hatching(inside, tone, angle, gap, distance, size, hard, r):
    """Lines side by side at one angle, pressed harder where the tone is dark. `inside` and `tone` are a quarter of the painting's size."""
    ahead, across = np.array([math.cos(angle), math.sin(angle)]), np.array([-math.sin(angle), math.cos(angle)])
    far, out = math.hypot(W, H) / 2, []
    for off in np.arange(-far, far, gap):
        p = np.array([W / 2, H / 2]) + across * (off + r.normal(0, gap * 0.16)) + ahead * np.arange(-far, far, distance)[:, None]
        p = p[(p[:, 0] > 8) & (p[:, 0] < W - 8) & (p[:, 1] > 8) & (p[:, 1] < H - 8)]
        if not len(p):
            continue
        x, y = (p / 4).astype(int).T
        dark = np.where(inside[y, x] > 0.5, tone[y, x], 0)
        begin = 0
        while begin < len(p):
            if dark[begin] <= 0.03:
                begin += 1
                continue
            end = begin
            while end < min(len(p), begin + int(r.integers(6, 15))) and dark[end] > 0.03:
                end += 1
            n = end - begin
            if n >= 3:
                ends = np.clip(np.minimum(np.arange(n) + 1, n - np.arange(n)) / 2.5, 0, 1)
                press = np.clip(dark[begin:end]**0.8 * hard, 0.02, 1) * (0.35 + 0.65 * ends)
                out.append(line("soft-dark-pencil", size * r.uniform(0.85, 1.2), 0.8, PENCIL, p[begin:end] + r.normal(0, 0.3 * size, 2), press))
            begin = end
    return out


def pencil(model):
    """The whole drawing: lines that build her up, outlines where the model has edges, her hair, and hatching for the shade."""
    r = np.random.default_rng(5)
    out = []

    def pen(corners, size, opacity, shake, times=1):
        p = smooth(corners, 30)
        for _ in range(times):
            q = p + calm(r.normal(0, 2.2 * shake, p.shape), 5) + r.normal(0, 0.5 * shake, 2)
            out.append(line("soft-dark-pencil", size, opacity, PENCIL, q, 0.3 + 0.6 * swell(len(q), 0.5) * r.uniform(0.8, 1)))

    def ring(x, y, wide, tall, first, last):
        return [(x + wide * math.cos(a), y + tall * math.sin(a)) for a in np.linspace(first, last, 44)]

    pen(ring(1812, 1390, 480, 720, -1.9, 4.6), 12, 0.45, 9, 2)          # the egg of her head, and the lines for eyes, nose and mouth
    pen([(1690, 640), (1704, 1300), (1722, 1790), (1740, 2150)], 11, 0.45, 5)
    pen([(1240, 1338), (1740, 1322), (2380, 1318)], 11, 0.45, 5)
    pen([(1330, 1664), (1780, 1656), (2290, 1650)], 10, 0.38, 5)
    pen([(1390, 1822), (1740, 1812), (2160, 1806)], 10, 0.35, 5)
    pen([(600, 3300), (1200, 2760), (2000, 2660), (2900, 2820), (3400, 3500)], 12, 0.4, 10)  # shoulders and arms
    pen([(420, 4200), (1300, 4640), (2300, 4620), (3300, 4700)], 12, 0.4, 10)
    pen(ring(MOON_X, MOON_Y, MOON_R, MOON_R, 2.55, 2 * math.pi + 0.55), 14, 0.6, 7, 2)
    for corners in ([(0, 1290), (240, 1120), (420, 1180), (620, 1300), (800, 1240), (1000, 1420), (1160, 1480)],
                    [(2660, 1180), (2830, 1000), (2960, 1090), (3100, 1200), (3240, 1500), (3500, 1420), (3840, 1180)],
                    [(0, 2440), (260, 2430), (520, 2300), (760, 2360), (1000, 2360), (1190, 2560)],
                    [(2900, 2500), (3200, 2480), (3500, 2400), (3840, 2390)],
                    [(300, 3060), (560, 2960), (780, 2900), (560, 2820), (420, 2700)], [(3140, 2670), (3260, 2630), (3400, 2650)]):
        pen(corners, 13, 0.7, 9, 2)  # her land

    def quarter(picture):
        return cv2.resize(picture, (W // 4, H // 4), interpolation=cv2.INTER_AREA)

    def soft(picture, radius):
        return cv2.GaussianBlur(picture, (0, 0), radius)

    light = quarter(model.picture @ LIGHT)
    skin, hair, figure = quarter(model.skin), quarter(model.hair), quarter(model.figure)
    even = np.log(light + 0.03) - np.log(soft(light, 15) + 0.03)
    even = np.clip((even + 1.1) / 2, 0, 1)  # as if the light were the same everywhere
    y, x = np.mgrid[:H // 4, :W // 4] * 4
    drawn_later = np.zeros(light.shape, bool)  # eyes and mouth, and the shadow of the hair on her forehead
    for x0, y0, x1, y1 in ((1380, 700, 2240, 1200), (1400, 1200, 1710, 1430), (1770, 1190, 2150, 1430), (1530, 1735, 1910, 1880)):
        drawn_later[y0 // 4:y1 // 4, x0 // 4:x1 // 4] = True
    near_figure = cv2.dilate(figure, np.ones((7, 7))) > 0.5
    near_skin = near_figure & (cv2.dilate(skin, np.ones((15, 15))) > 0.3) & (hair < 0.35)
    for radius, low, high, inside, size, opacity, least, distance in ((3.6, 16, 40, near_figure, 15, 0.92, 34, 34),
                                                                      (1.5, 34, 84, near_skin, 10, 0.85, 16, 22)):
        edges = cv2.Canny((soft(even, radius) * 255).astype(np.uint8), low, high, L2gradient=True) > 0
        for places in chains(edges & inside & ~drawn_later, least):
            p = smooth(calm(places, 5)[::4] * 4 + 2, distance)
            if len(p) < 4:
                continue
            long = min(1, len(p) * distance / 420)
            out.append(line("soft-dark-pencil", size * r.uniform(0.8, 1.15), opacity, PENCIL, p + calm(r.normal(0, 3, p.shape), 3),
                            0.18 + (0.35 + 0.42 * long) * swell(len(p), 0.6)))

    locks = [s for s in strands(r)[0] if s.layer in (1, 2)]
    for k in r.choice(len(locks), 190, replace=False):
        p = locks[k].places[::10]
        press = (0.12 + 0.6 * swell(len(p), 0.7)) * r.uniform(0.5, 1)
        out.append(line("soft-dark-pencil", r.uniform(6, 11), 0.62, PENCIL, p + r.normal(0, 3, 2), press))

    for eye in EYES:
        for corners, size, opacity in ((eye.upper, 9, 0.95), (eye.lower, 4.5, 0.5), (eye.fold, 5, 0.5)):
            p = smooth(corners, 16)
            out.append(line("soft-dark-pencil", size, opacity, PENCIL, p + r.normal(0, 1, p.shape), 0.25 + 0.7 * swell(len(p), 0.6)))
        cx, cy, radius = eye.iris
        out.append(line("soft-dark-pencil", 5, 0.7, PENCIL, ring(cx, cy, radius - 3, radius - 3, -0.35, math.pi + 0.35), [0.6] * 44))
        out.append(line("soft-dark-pencil", 26, 0.95, PENCIL, [(cx - 6, cy - 3), (cx + 6, cy + 2), (cx - 4, cy + 6), (cx + 5, cy - 2)], [1] * 4))
    for corners, size, opacity, hard in ((MOUTH, 9, 0.95, 1), (LOWER_LIP, 5, 0.45, 0.6), (UPPER_LIP, 4.5, 0.45, 0.5)):
        p = smooth(corners, 16)
        out.append(line("soft-dark-pencil", size, opacity, PENCIL, p + r.normal(0, 0.8, p.shape), hard * (0.25 + 0.6 * swell(len(p), 0.5))))

    shade = soft(np.clip(1.25 - 1.55 * light, 0, 1), 2)
    flesh, cloth = soft(np.float32((skin > 0.5) & (hair < 0.4)), 1.5), soft(np.float32((figure > 0.5) & (skin < 0.4) & (hair < 0.4)), 1.5)
    out += hatching(flesh, np.clip((shade - 0.30) / 0.70, 0, 1), 2.15, 17, 26, 9, 0.62, r)
    out += hatching(flesh, np.clip((shade - 0.56) / 0.44, 0, 1), 2.75, 21, 26, 8, 0.55, r)
    # Her dress stays open: lines only in the deep folds, fewer and fewer on the way down
    deep = soft(np.log(light + 0.03), 3.5)
    deep = 2.4 * np.clip(soft(deep, 22) - deep, 0, 1) + 0.16 + 0.30 * np.clip((x - 1900) / 1500, 0, 1)
    deep = np.clip(deep * np.clip(1.35 - (y - 2400) / 2500, 0, 1), 0, 1)
    out += hatching(cloth, np.clip((deep - 0.20) / 0.80, 0, 1), 2.10, 40, 38, 13, 0.62, r)
    out += hatching(cloth, np.clip((deep - 0.52) / 0.48, 0, 1), 1.45, 64, 38, 12, 0.5, r)
    # Eyes, nose and mouth in fine lines, close together
    parts = np.zeros(light.shape, np.float32)
    for x0, y0, x1, y1 in ((1420, 1250, 1690, 1405), (1800, 1235, 2110, 1405), (1570, 1575, 1835, 1725), (1545, 1745, 1895, 1860)):
        parts[y0 // 4:y1 // 4, x0 // 4:x1 // 4] = 1
    fine = np.clip(1.18 - 1.75 * quarter(model.detailed @ LIGHT), 0, 1)
    out += hatching(parts, np.clip((fine - 0.16) / 0.84, 0, 1), 2.2, 7, 9, 4.2, 0.66, r)
    out += hatching(parts, np.clip((fine - 0.60) / 0.40, 0, 1), 2.9, 7, 9, 4.0, 0.72, r)
    return out


# Eyes, brows, lips and skin

def irises(model):
    """Fine lines from the pupil outward in the colors of the model, a dark ring and the pupil. Then the light that both eyes mirror."""
    out, lights = [], []
    for number, eye in enumerate(EYES):
        r = np.random.default_rng(30 + number)
        cx, cy, radius = eye.iris
        upper, lower = smooth(eye.upper, 1.2), smooth(eye.lower, 1.2)

        def seen(p, above=0.0, below=0.0):  # what the lids do not cover
            return (p[:, 1] > np.interp(p[:, 0], *upper.T) + above) & (p[:, 1] < np.interp(p[:, 0], *lower[::-1].T) - below)

        for angle in r.permutation(np.linspace(0, 2 * math.pi, 170, endpoint=False)):
            for first, last in ((0.42, 0.74), (0.62, 0.97)):
                q = np.linspace(first, last, 6)
                a = angle + 0.05 * np.sin(9 * q)
                p = np.c_[cx + radius * q * np.cos(a), cy + radius * q * np.sin(a)]
                p = p[seen(p, 1.5, 1)]
                if len(p) >= 3:
                    color = np.mean([model.detailed[int(y), int(x)] for x, y in p], 0) * r.uniform(0.85, 1.25)
                    out.append(line("pointed-brush", 4.2, 0.9, hexa(color), p, 0.25 + 0.75 * swell(len(p), 1, 0.15, 0.9)))
        a = np.linspace(0, 2 * math.pi, 80)
        p = np.c_[cx + 0.985 * radius * np.cos(a), cy + 0.985 * radius * np.sin(a)]
        free = np.nonzero(seen(p))[0]
        for part in np.split(free, np.nonzero(np.diff(free) > 1)[0] + 1):
            if len(part) > 3:
                out.append(line("soft-line", 6, 0.55, "0d0705", p[part], [1] * len(part)))
        out.append(dot("ink", 0.76 * radius, 1, "040303", cx, cy))
        shadow = upper[30:-30:8]
        out.append(line("airbrush", 26, 0.45, "050304", shadow, [1] * len(shadow)))  # of the upper lid
        x, y = cx - 0.30 * radius, cy - 0.30 * radius
        lights += [dot("airbrush", 26, 0.22, "ffe9cf", x, y), dot("ink", 10.5, 1, "fffaf2", x, y)]
        x, y = cx + 0.42 * radius, cy + 0.52 * radius
        lights.append(line("airbrush", 13, 0.40, "e08a3c", [(x - 7, y + 4), (x, y), (x + 6, y - 6)], (1, 1, 1)))
        for a, b in ((0.18, 0.32), (0.45, 0.59), (0.72, 0.86)):  # the wet edge of the lower lid
            p = lower[::-1][int(a * len(lower)):int(b * len(lower)):4] - [0, 1.2]
            lights.append(line("soft-line", 2.6, 0.45, "ffe6d4", p, swell(len(p), 1, 0.1, 0.9)))
    return out, lights


def lashes():
    """The dark edge of the upper lids, and every lash of both."""
    out = []
    for number, eye in enumerate(EYES):
        r = np.random.default_rng(50 + number)
        upper, lower = smooth(eye.upper, 1.2), smooth(eye.lower, 1.2)
        press = 0.35 + 0.65 * swell(len(upper))
        out.append(line("soft-line", 6.5, 0.8, "150b0a", upper[::4], press[::4]))
        out.append(line("pointed-brush", 5, 0.8, "0b0606", upper[::4] - [0, 0.6], press[::4]))
        hairs = []
        for i in range(58):
            t = r.uniform(0.03, 0.97)
            if i % 5 == 0:  # more of them at the outer corner
                t = 0.5 * t + (0.5 if eye.nose < 0 else 0)
            out_there = 1 - t if eye.nose > 0 else t
            x, y = upper[int(t * (len(upper) - 1))]
            lean = -eye.nose * (1.55 * out_there - 0.35) + r.normal(0, 0.16)
            long = (10 + 17.7 * out_there**0.8) * r.uniform(0.65, 1.15) * (1 - 0.35 * step(out_there, 0.93, 1))
            q = np.linspace(0, 1, 9)
            p = np.c_[x + 0.8 * long * lean * (0.35 * q + 0.65 * q * q),
                      y - 1.2 - long * (1.12 * q - 0.30 * q * q) * (0.42 + 0.30 * out_there) + 2.2 * np.sin(math.pi * q)]
            hairs.append((x, line("pointed-brush", 2.9, 0.92, "0c0707", p, 1 - 0.82 * q)))
        for _ in range(34):
            x, y = lower[int(r.uniform(0.08, 0.92) * (len(lower) - 1))]
            t = (x - upper[0, 0]) / (upper[-1, 0] - upper[0, 0])
            out_there = 1 - t if eye.nose > 0 else t
            long, lean = (6 + 10 * out_there) * r.uniform(0.7, 1.15), -eye.nose * (1.25 * out_there - 0.30) + r.normal(0, 0.18)
            q = np.linspace(0, 1, 7)
            p = np.c_[x + 0.35 * long * lean * (q + q * q), y + 3.9 + 0.8 * long * (0.95 * q - 0.25 * q * q)]
            hairs.append((x, line("pointed-brush", 2.0, 0.55, "2a1610", p, 1 - 0.82 * q)))
        out += [s for _, s in sorted(hairs, key=lambda h: h[0])]
    return out


def brows():
    """Fine hairs that hardly show, as in the painting."""
    r = np.random.default_rng(5)
    out = []
    for corners, side in BROWS:
        middle = smooth(corners, 4)
        for _ in range(230):
            t = r.beta(1.25, 1.35)
            x, y = middle[int(t * (len(middle) - 1))]
            off = 12.7 * r.uniform(-1, 1) * (1 - 0.72 * t)
            long = r.uniform(15, 29) * (1 - 0.25 * t)
            q = np.linspace(0, 1, 6)
            angle = -1.05 + 1.05 * min(1, 1.5 * t) + 0.30 * t + r.normal(0, 0.14) + 0.026 * off + 0.25 * q * q
            p = np.c_[x + side * long * q * np.cos(angle), y + off + long * q * np.sin(angle)]
            opacity = 0.27 * r.uniform(0.4, 1) * (1 - 0.45 * (2 * t - 1)**2)
            out.append(line("pointed-brush", 2, opacity, "44291a", p, np.interp(q, [0, 0.4, 1], [0.4, 1, 0.15])))
    return out


def lips(model):
    """The line between them, fine creases with light beside them, and the shine of the lower lip."""
    r = np.random.default_rng(9)
    middle, low, high = smooth(MOUTH, 1.7), smooth(LOWER_LIP, 1.7), smooth(UPPER_LIP, 1.7)
    out = [line("soft-line", 5, 0.5, "2a0f0d", middle[::5], 0.25 + 0.75 * swell(len(middle[::5])))]
    for k in range(150):
        x = r.uniform(1598, 1848)
        y, lower = np.interp(x, *middle.T), k % 3 > 0
        end = y + (np.interp(x, *(low if lower else high).T) - y) * r.uniform(0.3, 0.9)
        q = np.linspace(0, 1, 6)
        p = np.c_[x + 0.14 * (x - 1716) * q * q + r.normal(0, 0.6), y + (end - y) * q + (1 if lower else -1)]
        tone, dark = model.picture[int(p[3, 1]), int(p[3, 0])], r.random() < 0.62
        opacity, color = (0.15, tone * 0.60) if dark else (0.12, tone * 1.18 + 0.05)
        out.append(line("pointed-brush", 2.6, opacity, hexa(color), p, 0.2 + 0.8 * swell(6, 1, 0.12, 0.96)))
    for x, y, wide, opacity in ((1690, 1821, 44, 0.25), (1766, 1823, 26, 0.16), (1668, 1815, 20, 0.15)):
        out.append(line("airbrush", 11, opacity, "ffd9c8", [(x - wide, y - 1), (x, y + 1), (x + wide, y - 1)], (0.5, 1, 0.5)))
    return out


def grain(model, inside, size, spread, seed):
    """The texture of skin with a spray brush. A darker and a lighter stroke always share a place, so no wide area gets darker or lighter."""
    r = np.random.default_rng(seed)
    out = []
    distance = 0.55 * size
    for y in np.arange(0, H, distance):
        for x in np.arange(0, W, distance):
            px, py = x + r.uniform(-0.5, 0.5) * distance, y + r.uniform(-0.5, 0.5) * distance
            if not (0 <= px < W and 0 <= py < H) or inside[int(py), int(px)] < 0.85:
                continue
            color = model.calm[int(py), int(px)]
            angle = r.uniform(0, math.pi)
            half = size / 2 * np.array([math.cos(angle), math.sin(angle)])
            far = np.clip(((1 - color) / np.maximum(color, 0.05)).min(), 0.025, spread) * r.uniform(0.7, 1.1)  # nothing is lighter than white
            places = [(px, py) - half, (px, py), (px, py) + half]
            pair = [line("fine-mist", size, 0.15, hexa(color * (1 + by)), places, (1, 1, 1)) for by in (far, -far)]
            out.append(pair if r.random() < 0.5 else pair[::-1])
    r.shuffle(out)
    return [s for pair in out for s in pair]


def pores(model, inside, seed=77):
    """Tiny shadows with a light below each, most of them on the nose, the cheeks and the forehead."""
    r = np.random.default_rng(seed)
    out = []
    while len(out) < 18000:
        x, y = r.uniform(1390, 2230), r.uniform(800, 2060)
        often = sum(k * math.exp(-0.5 * (((x - a) / wide)**2 + ((y - b) / tall)**2)) for a, b, wide, tall, k in (
            (1660, 1560, 70, 110, 1), (1500, 1520, 110, 110, 0.9), (1950, 1540, 120, 110, 0.9), (1720, 1950, 110, 60, 0.7), (1720, 1000, 280, 120, 0.5),
            (1720, 1480, 60, 160, 0.7)))
        if inside[int(y), int(x)] < 0.9 or r.random() > 0.12 + 0.88 * min(1, often):
            continue
        color, size, strong = model.picture[int(y), int(x)], r.uniform(2.2, 3.6), r.uniform(0.5, 1)
        out.append(dot("ink", size, 0.065 * strong, hexa(0.55 * color), x, y))
        out.append(dot("ink", 0.9 * size, 0.06 * strong, hexa(1.16 * color + 0.06), x + 0.3, y + 0.75 * size))
    return out


def on_nails():
    """Where the nails are."""
    area = np.zeros((H, W), np.float32)
    for (x, y), degrees, _, wide, long in FINGERS:
        a, back = math.radians(degrees), long + 9
        middle = round(x - back * math.cos(a) + 5 * math.sin(a)), round(y - back * math.sin(a) - 5 * math.cos(a))
        cv2.ellipse(area, middle, (long + 2, wide + 2), degrees, 0, 360, 1, -1)
    return area


def nails(model):
    """What the soft layers leave out on three fingers: the outline of each nail, the light on it, and the creases over the joints."""
    r = np.random.default_rng(3)
    out = []
    for (tip_x, tip_y), degrees, joints, wide, long in FINGERS:
        a = math.radians(degrees)
        ahead, aside = np.array([math.cos(a), math.sin(a)]), np.array([-math.sin(a), math.cos(a)])

        def place(s, t):  # so far ahead of the middle of the nail, and so far beside it
            return np.array([tip_x, tip_y]) + np.multiply.outer(s - long - 9, ahead) + np.multiply.outer(t - 5, aside)

        def tone(back):  # of the skin so far behind the tip
            return model.calm[int(tip_y - back * ahead[1]), int(tip_x - back * ahead[0])]

        for side in (-1, 1):  # from the skin behind the nail to its tip
            q = np.linspace(math.pi, 0.55, 22)
            p = place(long * np.sign(np.cos(q)) * np.abs(np.cos(q))**0.75, side * wide * np.sin(q)**0.8)
            out.append(line("soft-line", 3.6, 0.34 if side > 0 else 0.22, hexa(0.42 * tone(0.7 * long)), p, 0.35 + 0.65 * swell(22, 0.6)))
        q, lit = np.linspace(-0.6, 0.5, 9), min(1, 3 * float(tone(0.7 * long).mean()))
        for size, opacity in ((14, 0.13), (5, 0.17)):
            out.append(line("airbrush", size, opacity * lit, "ffdccb", place(long * q, np.full(9, -0.34 * wide)), swell(9)))
        for joint in joints:
            for i in (-1, 0, 1):
                t = np.linspace(-24 + 6 * abs(i), 15 - 5 * abs(i), 9) - 5 * i
                s = long + 9 - joint + i * r.uniform(10, 14) - 0.010 * (i + 0.3) * t * t + r.normal(0, 0.6, 9)
                out.append(line("soft-line", 2.8, 0.26 if i == 0 else 0.15, hexa(0.52 * tone(joint)), place(s, t + 5), swell(9)))
    return out


# Hair

class Strand(NamedTuple):
    places: np.ndarray
    down: np.ndarray    # how far down the hair each place is, 0 to 1
    across: np.ndarray  # how far from the outer to the inner border, 0 to 1
    lit: np.ndarray     # how much light each place gets
    shine: np.ndarray   # how much of it goes to the eye
    layer: int          # 0 is the lowest
    side: int
    tone: float
    wide: float


def borders(side, n=520):
    """The outer and the inner border of one side as smooth lines of n places."""
    out = []
    for p in np.array(side, float).transpose(1, 0, 2):
        t = np.linspace(0, len(p) - 1, n)
        k = np.minimum(t.astype(int), len(p) - 2)
        u, slope = (t - k)[:, None], np.gradient(p, axis=0)
        q = ((2 * u**3 - 3 * u**2 + 1) * p[k] + (u**3 - 2 * u**2 + u) * slope[k] + (3 * u**2 - 2 * u**3) * p[k + 1] + (u**3 - u**2) * slope[k + 1])
        out.append(calm(calm(calm(q, 15), 15), 15))
    return out


def light_on(places, toward):
    """A strand shines where it lies square to the middle between the light and the eye. Her head is taken for a ball."""
    d, _ = ahead_and_across(places)
    nx, ny = (places[:, 0] - 1872) / 789, np.clip((places[:, 1] - 1349) / 866, -1, 0.12)
    nz = np.sqrt(np.clip(1 - nx**2 - ny**2, 0.10, 1))
    way = np.c_[d, toward - (d[:, 0] * nx + d[:, 1] * ny) / nz]
    way /= np.linalg.norm(way, axis=1)[:, None]
    light = np.array([-0.46, -0.66, 0.59])
    middle = light + [0, 0, 1]
    return np.sqrt(np.clip(1 - (way @ light)**2, 0, 1)), np.clip(1 - (way @ middle)**2 / (middle @ middle), 0, 1)**13


def strands(r):
    """All strands in four layers. They lie in groups, and the lower half has waves. Between two groups it is dark: these are ways of their own."""
    out, gaps = [], []
    for number, side in enumerate(HAIR):
        outer, inner = borders(side)
        t = np.linspace(0, 1, len(outer))
        low = step(t, 0.30, 0.60)
        for layer, each in enumerate((16, 18, 20, 9)):
            groups = (13, 22)[number]
            for group in range(groups):
                middle, wide = (group + r.uniform(0.1, 0.9)) / groups, r.uniform(0.7, 1.3) / groups
                phase, swing, waves = 4.2 * middle + 1.3 * number + r.normal(0, 0.4 + 0.3 * layer), r.uniform(0.7, 1.4), r.uniform(6.5, 8.5)
                end, tone = 1 - 0.36 * r.beta(1.1, 2.0), r.normal(0, 0.24)

                def waved(across, turn):
                    p = outer + (inner - outer) * across[:, None]
                    wave = low * (1 - 0.55 * step(t, 0.8, 1)) * 21.6 * swing * np.sin(turn) + 5 * low * np.sin(2.9 * turn)
                    return p + ahead_and_across(p)[1] * wave[:, None]

                if layer in (1, 2):
                    beside = np.clip(middle + 0.62 * wide * (1 - 0.62 * step(t, 0.5, 1)), 0.08, 0.86)
                    gaps.append(waved(beside, waves * 2 * math.pi * (t - 0.30) + phase)[int(r.uniform(0.24, 0.40) * len(t)):int(0.92 * end * len(t))])
                for i in range(each):
                    s = float(np.clip(middle + wide * r.normal(0, 0.42), 0, 1))
                    loose = abs(r.normal(0, 0.010)) * (s > 0.93) - abs(r.normal(0, 0.012)) * (s < 0.05)
                    across = s + 0.62 * (middle - s) * step(t, 0.5, 1) + r.normal(0, 0.010) * np.sin(6 * t + i) + loose * (1 - step(t, 0.3, 0.5))
                    turn = waves * 2 * math.pi * (t - 0.30) + phase + 0.22 * r.normal()
                    p = waved(across, turn)
                    off = 2.7 * np.sin(8 * t + i) + (r.normal(0, 6.2) * np.sin(5 * t + i) if layer == 3 else 0)
                    p = p + ahead_and_across(p)[1] * off[:, None]
                    first = int(len(t) * (r.uniform(0, 0.015) if r.random() < 0.45 else r.uniform(0.02, 0.60)))
                    last = int(len(t) * min(1, end * r.uniform(0.93, 1.05)))
                    if last - first < 50:
                        continue
                    lit, shine = light_on(p, 0.95 * low * swing * np.cos(turn + 0.4))
                    k = slice(first, last)
                    out.append(Strand(p[k], t[k], across[k], lit[k], shine[k], layer, number, tone + r.normal(0, 0.10), r.uniform(1.45, 3.45)))
    return out, gaps


def hair():
    """Every strand is a dark stroke, and light ones follow where it shines. The round ink brush does not steady the line, so waves stay waves."""
    r = np.random.default_rng(12)
    out = []

    def stroke(layer, size, opacity, color, places, press, brush="ink"):
        out.append((layer, line(brush, max(1.8, size), opacity, hexa(color), places, press)))

    every, gaps = strands(np.random.default_rng(11))
    for places in gaps:  # the shadow between two locks
        stroke(2.5, r.uniform(22, 40), 0.42, HAIR_SHADE * 0.8, places[::6], (0.05 + 0.95 * swell(len(places), 1, 0, 0.90))[::6], "airbrush")
    for side, toward in zip(HAIR, (-1, 1)):  # the shadow of her hair on neck and chest
        inner = borders(side)[1][int(0.50 * 520):int(0.95 * 520)]
        for off, size, opacity in ((14, 80, 0.16), (6, 42, 0.22)):
            p = inner + ahead_and_across(inner)[1] * off * toward
            stroke(-1, size, opacity, np.array([0.055, 0.09, 0.22]), p[::6], swell(len(p), 1, 0.10, 0.97)[::6], "airbrush")
    for s in every:
        n, x, y = len(s.places), *s.places.T
        deep = (0.36, 0.66, 1.0, 1.15)[s.layer]
        shade = 1 - 0.62 * step(y, 1867, 2213) * step(s.across, 0.45, 1)  # beside the neck
        shade = shade * (1 - 0.35 * np.exp(-(s.down / 0.05)**2))          # at the parting
        if s.side == 1:
            shade = shade * (1 - 0.28 * step(x, 2225, 2630))  # the side away from the light

        def color(lit, shine):
            return HAIR_SHADE + (HAIR_BODY * (0.18 + 0.95 * lit) * (1 + s.tone) + 0.55 * HAIR_SHINE * shine * (1 + 0.8 * s.tone)) * deep

        edge = min(1, 1.6 * float((step(s.across, 0.90, 1) * (1 - step(s.down, 0.25, 0.42))).mean()))  # thin at the forehead
        q = np.linspace(0, 1, n)
        press = 0.10 + 0.90 * np.clip(np.minimum(q / 0.06 + 0.25, (1 - q) / 0.30), 0, 1)**0.8
        dark = color(float((s.lit * shade).mean()), 0.35 * float((s.shine * shade).mean()))
        stroke(s.layer, s.wide * (1.9 if s.layer == 0 else 1.15) * (1 - 0.35 * edge), 0.92 - 0.45 * edge, dark, s.places[::3], press[::3])
        if s.layer == 0:
            continue
        light = s.shine * shade * (1 + s.tone)
        bright = np.nonzero(light > 0.16 + 0.10 * r.random())[0]
        for part in np.split(bright, np.nonzero(np.diff(bright) > 1)[0] + 1):
            if len(part) < 8:
                continue
            a, b, high = max(0, part[0] - r.integers(0, 10)), min(n, part[-1] + 1 + r.integers(0, 10)), float(light[part].max())
            if r.random() < 0.30 + 0.75 * high:
                shiny = color(float(s.lit[part].mean()), min(1.25, high * r.uniform(0.65, 1.20)))
                press = 0.08 + 0.92 * swell(b - a, 1.3, 0, 1)
                stroke(s.layer, s.wide * r.uniform(0.5, 0.9), np.clip(0.25 + 0.60 * high, 0, 0.85), shiny, s.places[a:b:3], press[::3])

    for number, side in enumerate(HAIR):  # short ones at the forehead, where hair begins
        inner = borders(side)[1]
        ahead, across = ahead_and_across(inner)
        for _ in range(900):
            i = int(r.uniform(0.004, 0.46) * len(inner))
            down = across[i] * (1 if number else -1)
            w = np.linspace(0, 1, 11)[:, None]
            long = r.uniform(23, 100)
            p = inner[i] + r.normal(0, 4.2, 2) - down * r.uniform(3.9, 13.5) + ahead[i] * long * w + down * (0.55 * long * r.beta(1.2, 3.5)) * w**1.4
            stroke(4, 1.8, r.uniform(0.25, 0.70), np.array([0.040, 0.058, 0.115]) * r.uniform(0.6, 1.5), p, np.linspace(1, 0.05, 11))

    outer = [borders(side)[0] for side in HAIR]
    for _ in range(190):  # fine ones that stand off, some of them dark in front of the moon
        number = int(r.random() < 0.55)
        i = int(r.uniform(0.04, 0.86) * len(outer[number]))
        p = outer[number][i:i + int(r.uniform(30, 130))]
        w, t = np.linspace(0, 1, len(p)), np.arange(i, i + len(p)) / len(outer[number])
        off = -6 + r.gamma(1.6, 12) * np.sin(math.pi * np.minimum(1, w * r.uniform(0.6, 1.1)))**1.2
        off = off + step(t, 0.28, 0.55) * r.uniform(8, 20) * np.sin(r.uniform(38, 57) * t + r.uniform(0, 6.3)) + r.normal(0, 3) * np.sin(7 * w)
        p = p + ahead_and_across(p)[1] * (off * (1 if number == 0 else -1))[:, None]
        before_moon = math.dist(p[len(p) // 2], (MOON_X, MOON_Y)) < MOON_R - 23
        color = np.array([0.05, 0.07, 0.14]) if before_moon and r.random() < 0.6 else np.array([0.21, 0.33, 0.56]) * r.uniform(0.45, 1)
        stroke(4, r.uniform(1.8, 2.2), r.uniform(0.35, 0.75), color, p[::3], (0.15 + 0.85 * swell(len(p), 1, 0.06, 0.98))[::3])
    return [s for _, s in sorted(out, key=lambda o: o[0])]


# Stars and sparks

def stars_and_sparks(model):
    """Stars around the moon, and what flies up from the fires."""
    r = np.random.default_rng(5)
    y, x = np.mgrid[:H // 8, :W // 8] * 8
    moon = np.hypot(x - MOON_X, y - MOON_Y) < MOON_R + 20
    taken = cv2.dilate(np.maximum(cv2.resize(model.figure, (W // 8, H // 8)), np.float32(moon & (y < 1500))), np.ones((5, 5))) > 0.1
    out = []
    for _ in range(170):
        x, y = r.uniform(10, W - 10), 1500 * r.random()**1.3
        if not taken[int(y) // 8, int(x) // 8]:
            out.append(dot("ink", r.choice([3, 4, 4, 5, 7, 9]), r.uniform(0.4, 1) * (1 - y / 2000), "fff4dc", x, y))
    for _ in range(300):
        x, y = r.uniform(0, 1150) if r.random() < 0.5 else r.uniform(2750, W - 1), 2560 - 1700 * r.random()**1.7
        size, angle, long = float(r.choice([5, 6, 7, 9, 12])), r.uniform(-2.3, -0.8), r.uniform(6, 46)
        if taken[int(y) // 8, int(x) // 8]:
            continue
        if size > 8:
            out.append(dot("airbrush", 7 * size, 0.35, "ff7a24", x, y))
        p = [(x + long * t * math.cos(angle), y + long * t * math.sin(angle)) for t in (0, 0.35, 0.7, 1)]
        out.append(line("pointed-brush", size, 1, str(r.choice(["ffc93c", "ff8a1e", "ffe9a8", "ff6a1f"])), p, (0.9, 0.65, 0.4, 0.2)))
    return out
