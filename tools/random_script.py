#!/usr/bin/env python3
"""Makes up a script for the driver: random_script.py SEED. The same seed always gives the same one."""
import random
import subprocess
import sys

SIZES = [(1280, 800, 1), (1280, 800, 1), (1600, 1000, 1.25), (1000, 640, 1), (1800, 1100, 1.5), (640, 480, 1), (1300, 700, 2)]
LETTERS = "1234561234563eeikksnrotgmmnhh,,..ff[[]]]bclv"


def make_pictures(folder):
    """The same images for both apps, with colors, half see-through places and lines."""
    folder.mkdir(parents=True, exist_ok=True)
    base = ["magick", "-size", "160x120", "gradient:#d04020-#2060e0", "-fill", "#20c060", "-draw", "circle 60,50 60,20"]
    see_through = ["-alpha", "set", "-channel", "A", "-region", "60x60+90+50", "-evaluate", "set", "40%", "+region", "+channel"]
    subprocess.run(base + see_through + [str(folder / "pic.png")], check=True)
    subprocess.run(base + ["-resize", "50%", str(folder / "small.bmp")], check=True)
    subprocess.run(base + ["-resize", "1200%", str(folder / "photo.png")], check=True)
    subprocess.run(["magick", str(folder / "photo.png"), str(folder / "photo.jpg")], check=True)


def script(seed):
    # Without the JPEG file: the apps decode it a little differently, and a color that is picked from it then differs too.
    r = random.Random(seed)
    w, h, scale = r.choice(SIZES)
    lines = [f"size {w} {h} {scale}"]
    say = lines.append
    pen = False
    dumps = 0

    def place():
        # Mostly on the canvas, sometimes on a panel or the bar.
        if r.random() < 0.85:
            return r.randint(10, max(20, int(w - 220 * scale))), r.randint(int(60 * scale), h - 20)
        return r.randint(0, w - 1), r.randint(0, h - 1)

    def panel_place():
        k = r.random()
        if k < 0.35:
            return r.randint(0, w - 1), r.randint(4, int(44 * scale))
        if k < 0.9:
            return r.randint(int(w - 206 * scale), w - 4), r.randint(int(56 * scale), h - 4)
        return r.randint(int(10 * scale), int(206 * scale)), r.randint(int(56 * scale), int(260 * scale))

    def go(p):
        say(f"to {p[0]} {p[1]}")

    def click(p, button=""):
        go(p)
        say(f"down {button}".strip())
        say(f"up {button}".strip())

    def stroke(button=""):
        go(place())
        say(f"down {button}".strip())
        points = " ".join(f"{x} {y}" for x, y in (place() for _ in range(r.randint(1, 4))))
        say(f"path {r.choice([30, 80, 150, 300])} {points}")
        if r.random() < 0.08:
            say(f"key {r.choice(['s', 'h', 'escape', '3', 'e'])}")
        if r.random() < 0.05:
            say("key z ctrl")
        say(f"up {button}".strip())

    for _ in range(r.randint(40, 110)):
        k = r.random()
        if k < 0.34:
            stroke()
        elif k < 0.36:
            stroke("middle")
        elif k < 0.52:
            say(f"key {r.choice(LETTERS)}" + r.choice(["", "", "", " shift"]))
        elif k < 0.60:
            say(r.choice(["key z ctrl", "key z ctrl", "key z ctrl shift", "key y ctrl"]))
        elif k < 0.72:
            click(panel_place())
        elif k < 0.76:
            go(panel_place())
            say("down")
            x, y = panel_place()
            say(f"path {r.choice([20, 60])} {x} {y}")
            say("up")
        elif k < 0.80:
            go(place() if r.random() < 0.7 else panel_place())
            say(f"wheel {r.choice([-2, -1, -1, 1, 1, 2, 0.5, -0.3])}")
        elif k < 0.83:
            pen = not pen
            say(f"pen {r.choice(['on', 'on', 'eraser'])} {r.choice([0, 0, 30, 50, 65])}" if pen else "pen off")
        elif k < 0.86:
            say(f"wait {r.choice([10, 40, 200])}")
        elif k < 0.875:
            say(f"ref ../../shared/{r.choice(['pic.png', 'pic.png', 'small.bmp', 'photo.png'])}")
        elif k < 0.90:
            say(f"key {r.choice(['enter', 'escape', 'delete', 'backspace', 'tab', 'home', 'enter', 'escape'])}")
        elif k < 0.92:
            say(f"key {r.choice(['a', 'a', 'e', '0', 's'])} ctrl")
        elif k < 0.935:
            say(f"hold {r.choice(['shift', 'space', 'alt'])}")
            stroke()
            say(f"let {r.choice(['shift', 'space', 'alt'])}")
            say("let space")
        elif k < 0.95:
            p = panel_place()
            click(p)
            click(p)
            say(f"text {r.choice(['Ink', 'über alles', 'x'])}")
            say(f"key {r.choice(['enter', 'left', 'home', 'escape'])}")
        elif k < 0.955:
            say("key n ctrl")
            say(f"key {r.choice(['escape', 'escape', 'enter'])}")
        elif k < 0.975:
            dumps += 1
            say(f"dump d{dumps}.bloodraw")
        elif k < 0.98:
            x, y = place()
            say(f"export part{dumps}.png {r.choice(['', 'bare '])}{x - 100} {y - 100} {x + 57} {y + 80}")
        elif k < 0.985:
            say("shot shot-middle.png")
        else:
            say("clock")
    say("clock")
    say("shot shot-end.png")
    say("dump end.bloodraw")
    say("export end.png")
    say("clock")
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    print(script(int(sys.argv[1])), end="")
