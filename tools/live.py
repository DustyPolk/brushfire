#!/usr/bin/env python3
"""Runs the real program with real windows, clicks and keys: live.py [--app PATH] x11|wayland [FOLDER]

Everything happens on a screen of its own (Xvfb, or sway without a monitor) with a home folder of its own, so the desktop of
whoever runs this is left alone. `zenity` is a stand-in that writes down how it was called and answers with what the test says.
Prints what happened, one line each; the same lines have to come from both apps.
"""
import ctypes
import json
import os
import shutil
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import brushfire_files  # noqa: E402

NAME = "Brushfire"  # of the app, or that of the old one with --app

ZENITY = """#!/bin/sh
printf '%s\\n' "$@" -- >> "$HOME/calls"
[ -f "$HOME/answer" ] || exec sleep 60
cat "$HOME/answer"; rm "$HOME/answer"
"""
# Something else that owns the clipboard, as a browser or a file manager would.
OWNER = """
import sys, gi
gi.require_version('Gtk', '4.0')
from gi.repository import Gdk, GLib, Gtk
Gtk.init()
parts = [Gdk.ContentProvider.new_for_bytes(t, GLib.Bytes.new(open(f, 'rb').read())) for t, f in zip(sys.argv[1::2], sys.argv[2::2])]
print(Gdk.Display.get_default().get_clipboard().set_content(Gdk.ContentProvider.new_union(parts)), flush=True)
GLib.MainLoop().run()
"""


def until(what, test, seconds=8.0):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        got = test()
        if got:
            return got
        time.sleep(0.02)
    raise SystemExit(f"waited in vain: {what}")


class X11:
    KEYS = {"ctrl": 0xffe3, "shift": 0xffe1, "Escape": 0xff1b, "Return": 0xff0d, "F11": 0xffc8, "Tab": 0xff09}

    def __init__(self, env):
        r, w = os.pipe()
        self.server = subprocess.Popen(["Xvfb", "-displayfd", str(w), "-screen", "0", "1280x800x24", "-nolisten", "tcp"], pass_fds=[w],
                                       stderr=subprocess.DEVNULL)
        os.close(w)
        self.name = ":" + os.read(r, 20).decode().strip()
        env.update(DISPLAY=self.name, SDL_VIDEODRIVER="x11", GDK_BACKEND="x11")
        self.x = ctypes.CDLL("libX11.so.6")
        self.t = ctypes.CDLL("libXtst.so.6")
        self.x.XOpenDisplay.restype = ctypes.c_void_p
        for f in ("XFlush", "XDefaultRootWindow", "XSync", "XKeysymToKeycode", "XSetInputFocus"):
            getattr(self.x, f).argtypes = None
        self.d = ctypes.c_void_p(self.x.XOpenDisplay(self.name.encode()))
        self.env = env

    def ask(self, *words):
        return subprocess.run(["xprop", *words], env=self.env, capture_output=True, text=True).stdout

    def window(self):
        root, parent, kids, n = ctypes.c_ulong(), ctypes.c_ulong(), ctypes.POINTER(ctypes.c_ulong)(), ctypes.c_uint()
        self.x.XDefaultRootWindow.restype = ctypes.c_ulong
        self.x.XQueryTree(self.d, ctypes.c_ulong(self.x.XDefaultRootWindow(self.d)), ctypes.byref(root), ctypes.byref(parent), ctypes.byref(kids), ctypes.byref(n))
        for i in range(n.value):
            if NAME in self.ask("-id", str(kids[i]), "_NET_WM_NAME"):
                return kids[i]

    def ready(self):
        time.sleep(0.3)
        w = self.window()
        self.x.XSetInputFocus(self.d, ctypes.c_ulong(w), 1, ctypes.c_ulong(0))
        self.x.XSync(self.d, 0)
        time.sleep(0.2)

    def title(self):
        w = self.window()
        # A window that was there a moment ago may be gone.
        parts = self.ask("-id", str(w), "_NET_WM_NAME").split('"', 1) if w else []
        return parts[1].rsplit('"', 1)[0] if len(parts) > 1 else ""

    def flush(self):
        self.x.XSync(self.d, 0)
        time.sleep(0.012)

    def to(self, x, y):
        self.t.XTestFakeMotionEvent(self.d, -1, x, y, ctypes.c_ulong(0))
        self.flush()

    def button(self, down):
        self.t.XTestFakeButtonEvent(self.d, 1, down, ctypes.c_ulong(0))
        self.flush()

    def key(self, name, mods=()):
        code = lambda n: self.x.XKeysymToKeycode(self.d, ctypes.c_ulong(self.KEYS.get(n) or ord(n)))  # noqa: E731
        for m in mods:
            self.t.XTestFakeKeyEvent(self.d, code(m), 1, ctypes.c_ulong(0))
        for down in (1, 0):
            self.t.XTestFakeKeyEvent(self.d, code(name), down, ctypes.c_ulong(0))
        for m in reversed(mods):
            self.t.XTestFakeKeyEvent(self.d, code(m), 0, ctypes.c_ulong(0))
        self.flush()

    def shot(self, path):
        subprocess.run(["magick", "import", "-window", "root", path], env=self.env, check=True, capture_output=True)

    def copy(self, *types_and_files):
        p = subprocess.Popen([sys.executable, "-c", OWNER, *map(str, types_and_files)], env=self.env, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
        p.stdout.readline()
        time.sleep(0.5)
        return p

    def close(self):
        self.server.terminate()
        self.server.wait()


class Devices:
    """A mouse and a keyboard for a Wayland screen that has none: wlr-virtual-pointer and virtual-keyboard, both unstable-v1."""
    CODES = {"Escape": 1, "q": 16, "e": 18, "o": 24, "Return": 28, "ctrl": 29, "s": 31, "shift": 42, "v": 47}

    def __init__(self, path):
        self.s = socket.socket(socket.AF_UNIX)
        self.s.connect(path)
        self.send(1, 1, struct.pack("<I", 2))  # wl_display.get_registry
        self.send(1, 0, struct.pack("<I", 3))  # and wl_display.sync, to know when all of it was told
        data, known, done = b"", {}, False
        while not done:
            data += self.s.recv(65536)
            while len(data) >= 8:
                to, rest = struct.unpack_from("<II", data)
                if len(data) < rest >> 16:
                    break
                body, data = data[8:rest >> 16], data[rest >> 16:]
                if to == 2 and rest & 0xffff == 0:
                    name, n = struct.unpack_from("<II", body)
                    known[body[8:8 + n - 1].decode()] = name
                done |= to == 3
        for i, kind in enumerate(("wl_seat", "zwlr_virtual_pointer_manager_v1", "zwp_virtual_keyboard_manager_v1")):
            text = kind.encode() + b"\0"
            self.send(2, 0, struct.pack("<II", known[kind], len(text)) + text.ljust((len(text) + 3) // 4 * 4, b"\0") + struct.pack("<II", 1, 4 + i))
        self.send(5, 0, struct.pack("<II", 4, 7))
        self.send(6, 0, struct.pack("<II", 4, 8))
        layout = subprocess.run(["xkbcli", "compile-keymap", "--layout", "us"], capture_output=True, check=True).stdout + b"\0"
        with tempfile.TemporaryFile() as f:
            f.write(layout)
            f.flush()
            socket.send_fds(self.s, [struct.pack("<IIII", 8, 16 << 16, 1, len(layout))], [f.fileno()])

    def send(self, to, what, body=b""):
        self.s.sendall(struct.pack("<II", to, (len(body) + 8) << 16 | what) + body)

    def now(self):
        return int(time.monotonic() * 1000) & 0xffffffff

    def to(self, x, y):
        self.send(7, 1, struct.pack("<IIIII", self.now(), x, y, 1280, 800))
        self.send(7, 4)

    def button(self, down):
        self.send(7, 2, struct.pack("<III", self.now(), 0x110, int(down)))
        self.send(7, 4)

    def key(self, name, mods):
        press = lambda n, down: self.send(8, 1, struct.pack("<III", self.now(), self.CODES[n], down))  # noqa: E731
        for m in mods:
            press(m, 1)
        self.send(8, 2, struct.pack("<IIII", ("ctrl" in mods) * 4 | ("shift" in mods), 0, 0, 0))
        press(name, 1)
        press(name, 0)
        for m in mods:
            press(m, 0)
        self.send(8, 2, struct.pack("<IIII", 0, 0, 0, 0))


class Wayland:
    def __init__(self, env):
        run = Path(env["HOME"]) / "run"
        run.mkdir(mode=0o700)
        config = Path(env["HOME"]) / "sway.conf"
        config.write_text("output * resolution 1280x800\ndefault_border none\nxwayland disable\nfocus_follows_mouse no\nseat * hide_cursor 0\n")
        env.pop("DISPLAY", None)
        env.pop("WAYLAND_DISPLAY", None)
        env.update(XDG_RUNTIME_DIR=str(run), WLR_BACKENDS="headless", WLR_LIBINPUT_NO_DEVICES="1", WLR_RENDERER="pixman", SDL_VIDEODRIVER="wayland")
        self.server = subprocess.Popen(["sway", "-c", config], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        until("sway", lambda: list(run.glob("wayland-?")) and list(run.glob("sway-ipc*")), 10)
        env.update(WAYLAND_DISPLAY=next(p.name for p in run.glob("wayland-?")), SWAYSOCK=str(next(run.glob("sway-ipc*"))))
        self.env = env
        self.devices = Devices(str(run / env["WAYLAND_DISPLAY"]))

    def say(self, *words):
        return subprocess.run(["swaymsg", *words], env=self.env, capture_output=True, text=True).stdout

    def ready(self):
        time.sleep(0.5)

    def title(self):
        def find(n):
            if n.get("pid") and NAME in (n.get("name") or ""):
                return n["name"]
            return next((t for k in n.get("nodes", []) + n.get("floating_nodes", []) if (t := find(k))), None)
        return find(json.loads(self.say("-t", "get_tree"))) or ""

    def to(self, x, y):
        self.devices.to(x, y)
        time.sleep(0.012)

    def button(self, down):
        self.devices.button(down)
        time.sleep(0.012)

    def key(self, name, mods=()):
        self.devices.key(name, mods)
        time.sleep(0.05)

    def shot(self, path):
        subprocess.run(["grim", path], env=self.env, check=True)

    def copy(self, *types_and_files):
        p = subprocess.Popen(["wl-copy", "--foreground", "-t", types_and_files[0]], stdin=open(types_and_files[1], "rb"), env=self.env, stderr=subprocess.DEVNULL)
        time.sleep(0.3)
        return p

    def close(self):
        self.server.terminate()
        self.server.wait()


class Test:
    def __init__(self, app, kind, out):
        self.home = Path(tempfile.mkdtemp(prefix="brushfire-live-"))
        (self.home / "Pictures").mkdir()
        (self.home / "bin").mkdir()
        fake = self.home / "bin" / "zenity"
        fake.write_text(ZENITY)
        fake.chmod(0o755)
        env = {k: v for k, v in os.environ.items() if not k.startswith(("XDG_", "DBUS", "HYPR", "WAYLAND", "SWAY", "DISPLAY", "SDL_"))}
        env.update(HOME=str(self.home), PATH=f"{self.home}/bin:/usr/bin")
        self.env, self.app, self.out = env, app, out
        self.screen = {"x11": X11, "wayland": Wayland}[kind](env)
        self.p = None

    def tell(self, *what):
        # The names of the old app become the ones of now. Only this app offers drawings of the other one.
        line = " ".join(map(str, what)).replace(str(self.home), "~").replace("*.brushfire *.bloodraw", "*.brushfire")
        print(line.replace("bloodraw", "brushfire").replace("Bloodraw", "Brushfire"), flush=True)

    def start(self, *args):
        self.p = subprocess.Popen([self.app, *args], env=self.env, cwd=self.home, stderr=subprocess.PIPE, text=True)
        until("the window", self.screen.title)
        self.screen.ready()

    def ended(self, how):
        code = self.p.wait(8)
        until("the window to go", lambda: not self.screen.title())
        self.tell(f"{how}: ended with {code}; {self.p.stderr.read().strip()!r}; copies left: {len(self.copies())}")

    def copies(self):
        return list((self.home / ".local/state" / NAME.lower()).glob(f"*.{NAME.lower()}"))

    def stroke(self, *places):
        s = self.screen
        s.to(*places[0])
        s.button(True)
        for a, b in zip(places, places[1:]):
            for i in range(1, 9):
                s.to(round(a[0] + (b[0] - a[0]) * i / 8), round(a[1] + (b[1] - a[1]) * i / 8))
        s.button(False)

    def titled(self, title):
        until(f"the title {title!r}, not {self.screen.title()!r}", lambda: self.screen.title() == title)
        self.tell("title:", title)

    def calls(self):
        f = self.home / "calls"
        got = until("the picker", lambda: f.exists() and f.read_text().endswith("--\n") and f.read_text())
        f.unlink()
        return got.replace("\n", " ; ")

    def answer(self, path):
        (self.home / "answer").write_text(path + "\n")

    def shot(self, name):
        time.sleep(0.3)
        if self.out:
            self.screen.shot(str(self.out / name))

    def processor_time(self):
        f = Path(f"/proc/{self.p.pid}/stat").read_text().rsplit(") ", 1)[1].split()
        return int(f[11]) + int(f[12])

    def run(self):
        s = self.screen
        self.start()
        self.titled(f"Untitled - {NAME}")
        self.stroke((200, 200), (400, 300), (600, 200))
        self.titled(f"Untitled * - {NAME}")
        until("a copy", self.copies)
        self.tell("a copy, readable by", oct(self.copies()[0].stat().st_mode & 0o777))

        self.answer(f"{self.home}/cat")
        s.key("s", ["ctrl"])
        self.tell("save:", self.calls())
        self.titled(f"cat.{NAME.lower()} - {NAME}")
        until("no copy", lambda: not self.copies())
        self.tell("no copy any more; the drawing has", len(brushfire_files.read(self.home / f"cat.{NAME.lower()}")["layers"][0]["tiles"]), "tiles")

        self.answer(f"{self.home}/cat.png")
        s.key("e", ["ctrl"])
        self.shot("what-to-export.png")
        s.key("Return")
        self.tell("export:", self.calls())
        until("the picture", (self.home / "cat.png").exists)

        s.key("o", ["ctrl"])
        self.tell("open:", self.calls())
        self.shot("away.png")
        s.key("Escape")
        until("no picker", lambda: subprocess.run(["pgrep", "-f", "sleep 60", "-P", str(self.p.pid)], capture_output=True).returncode)
        self.tell("the picker is gone")

        self.answer(f"{self.home}/cat.png")
        s.key("v", ["ctrl", "shift"])
        self.tell("reference:", self.calls())
        self.titled(f"cat.{NAME.lower()} * - {NAME}")
        self.shot("reference.png")

        # From a browser, and from a file manager.
        shared = ROOT / "out" / "compare" / "shared"
        page = self.home / "page.html"
        page.write_text("<img src=x>")
        owner = s.copy("image/png", shared / "pic.png", "text/html", page)
        s.key("v", ["ctrl"])
        self.shot("pasted.png")
        time.sleep(0.3)
        owner.kill()
        links = self.home / "links"
        shutil.copy(shared / "small.bmp", self.home / "a b ü.bmp")
        links.write_text(f"# files\r\nfile://{self.home}/a%20b%20%C3%BC.bmp\r\nfile:///none.png\r\n")
        owner = s.copy("text/uri-list", links)
        s.key("v", ["ctrl"])
        self.shot("from-files.png")
        owner.kill()
        owner = s.copy("text/plain;charset=utf-8", page)
        s.key("v", ["ctrl"])
        self.shot("nothing.png")
        owner.kill()
        s.key("s", ["ctrl"])
        self.titled(f"cat.{NAME.lower()} - {NAME}")
        refs = brushfire_files.read(self.home / f"cat.{NAME.lower()}")["refs"]
        self.tell("images:", [(r["name"], len(r["image"])) for r in refs if not r["name"].endswith(".png")], "and", sum(r["name"].endswith(".png") for r in refs))

        # Nothing happens, so nothing is done.
        time.sleep(4.5)
        before = self.processor_time()
        time.sleep(3)
        self.tell("processor time in 3 idle seconds:", self.processor_time() - before, "ticks")

        # A crash, and then another start.
        self.stroke((200, 500), (400, 600), (500, 450))
        self.titled(f"cat.{NAME.lower()} * - {NAME}")
        until("a copy", self.copies)
        time.sleep(0.5)
        self.p.kill()
        self.p.wait()
        self.start()
        self.titled(f"cat.{NAME.lower()} * - {NAME}")
        self.shot("back.png")
        # The terminal goes away, then the session ends.
        self.p.send_signal(signal.SIGHUP)
        time.sleep(0.3)
        self.tell("after SIGHUP it still runs:", self.p.poll() is None)
        self.stroke((300, 650), (700, 700))
        self.p.send_signal(signal.SIGTERM)
        self.ended("the end of the session")
        self.start(str(self.home / f"cat.{NAME.lower()}"))
        self.titled(f"cat.{NAME.lower()} * - {NAME}")
        self.shot("back-again.png")
        # Leaving asks first.
        s.key("q", ["ctrl"])
        self.shot("question.png")
        s.key("Escape")
        time.sleep(0.2)
        self.tell("after Escape it still runs:", self.p.poll() is None)
        s.key("q", ["ctrl"])
        time.sleep(0.2)
        s.key("Return")
        self.ended("saved and left")
        self.start(str(self.home / f"cat.{NAME.lower()}"))
        self.titled(f"cat.{NAME.lower()} - {NAME}")
        self.tell("tiles:", len(brushfire_files.read(self.home / f"cat.{NAME.lower()}")["layers"][0]["tiles"]))
        s.key("q", ["ctrl"])
        self.ended("left")
        # No zenity.
        (self.home / "bin" / "zenity").unlink()
        self.env = {**self.env, "PATH": f"{self.home}/bin"}
        self.start()
        s.key("o", ["ctrl"])
        self.shot("no-picker.png")
        self.p.send_signal(signal.SIGTERM)
        self.ended("nothing drawn")

    def close(self):
        if self.p and self.p.poll() is None:
            self.p.kill()
            self.p.wait()
        self.screen.close()
        shutil.rmtree(self.home, ignore_errors=True)


args = sys.argv[1:]
app = ROOT / "build" / "gcc" / "brushfire"
if args[:1] == ["--app"]:
    app, args = Path(args[1]).resolve(), args[2:]
    NAME = "Bloodraw" if "blood" in app.name else NAME
if not args:
    sys.exit(__doc__)
folder = Path(args[1]) if len(args) > 1 else None
if folder:
    folder.mkdir(parents=True, exist_ok=True)
test = Test(app, args[0], folder)
try:
    test.run()
finally:
    test.close()
