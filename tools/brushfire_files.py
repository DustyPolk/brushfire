"""Reads drawings and PNG files without any code of the app, to compare what two apps wrote.

    brushfire_files.py show FILE...      what is in them, with the hashes of section 24.2
    brushfire_files.py same A B          whether two files hold the same pixels; ends with 1 and tells where if not
"""
import struct
import sys
import zlib
from compression import zstd

import numpy as np


def fnv(values, h=0xCBF29CE484222325):
    for v in values:
        h = ((h ^ v) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


class Reader:
    def __init__(self, data):
        self.data, self.at = data, 0

    def take(self, form):
        out = struct.unpack_from("<" + form, self.data, self.at)
        self.at += struct.calcsize("<" + form)
        return out if len(out) > 1 else out[0]

    def bytes(self):
        n = self.take("I")
        self.at += n
        assert self.at <= len(self.data), "it ends too early"
        return self.data[self.at - n:self.at]


NAMES = (b"BRUSHFIR", b"BLOODRAW")  # what a drawing begins with, and what one of the old app does


def drawing(path):
    data = open(path, "rb").read()
    assert data[:8] in NAMES, "no drawing"
    r = Reader(data)
    r.at = 8
    out = {"kind": "drawing", "version": r.take("I"), "camera": r.take("ddd"), "at": 0, "layers": [], "refs": []}

    def tiles():
        found = {}
        for _ in range(r.take("I")):
            key = r.take("ii")
            found[key] = np.frombuffer(zstd.decompress(r.bytes()), "<u4")
            assert found[key].size == 65536
        return found

    if out["version"] < 2:
        out["layers"].append({"flags": 1, "opacity": 1.0, "name": "Layer 1", "tiles": tiles()})
        return out
    count, out["at"] = r.take("II")
    for _ in range(count):
        flags, opacity = r.take("If")
        out["layers"].append({"flags": flags, "opacity": opacity, "name": r.bytes().decode(), "tiles": tiles()})
    if out["version"] >= 3:
        for _ in range(r.take("I")):
            flags, opacity = r.take("If")
            out["refs"].append({"flags": flags, "opacity": opacity, "pose": r.take("ddddd"),
                                "name": r.bytes().decode(), "image": bytes(r.bytes())})
    out["rest"] = len(data) - r.at
    return out


def png(path):
    data = open(path, "rb").read()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", "no PNG"
    at, packed = 8, b""
    while at < len(data):
        n, kind = struct.unpack_from(">I4s", data, at)
        body = data[at + 8:at + 8 + n]
        assert zlib.crc32(kind + body) == struct.unpack_from(">I", data, at + 8 + n)[0], "bad checksum"
        if kind == b"IHDR":
            w, h, depth, color, _, _, interlace = struct.unpack(">IIBBBBB", body)
            assert depth == 8 and color in (2, 6) and interlace == 0
        if kind == b"IDAT":
            packed += body
        at += 12 + n
    n = 3 if color == 2 else 4
    raw = np.frombuffer(zlib.decompress(packed), np.uint8).reshape(h, w * n + 1)
    out = np.zeros((h, w * n), np.uint8)
    up = np.zeros(w * n, np.uint8)
    for y in range(h):
        f, row = raw[y, 0], raw[y, 1:]
        if f == 0:
            line = row
        elif f == 1:
            line = np.cumsum(row.reshape(w, n), axis=0, dtype=np.uint8).reshape(-1)
        elif f == 2:
            line = row + up
        else:  # these depend on the pixel before, so they go one by one
            line = bytearray(row.tobytes())
            u = up.tobytes()
            for i in range(w * n):
                a, b, c = (line[i - n], u[i], u[i - n]) if i >= n else (0, u[i], 0)
                if f == 3:
                    line[i] = (line[i] + (a + b) // 2) & 255
                else:
                    p = a + b - c
                    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                    line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
            line = np.frombuffer(bytes(line), np.uint8)
        out[y] = line
        up = out[y]
    return {"kind": "png", "w": w, "h": h, "parts": n, "pixels": out}


def read(path):
    return drawing(path) if open(path, "rb").read(8) in NAMES else png(path)


def layer_hash(tiles):
    h = 0xCBF29CE484222325
    for key in sorted(tiles, key=lambda k: (k[1], k[0])):
        h = fnv([key[0] & 0xFFFFFFFF, key[1] & 0xFFFFFFFF], h)
        h = fnv(tiles[key].tolist(), h)
    return h


def show(path):
    f = read(path)
    if f["kind"] == "png":
        print(f"{path}: {f['w']}x{f['h']}, {'RGB' if f['parts'] == 3 else 'RGBA'}, hash {fnv(f['pixels'].tobytes())}")
        return
    print(f"{path}: version {f['version']}, camera {f['camera']}, layer {f['at']} marked, {f['rest']} bytes after the end")
    for l in f["layers"]:
        alpha = sum(int((t >> 24).sum()) for t in l["tiles"].values())
        print(f"  {l['name']!r}: flags {l['flags']}, opacity {l['opacity']:g}, {len(l['tiles'])} tiles, alpha {alpha}, hash {layer_hash(l['tiles'])}")
    for r in f["refs"]:
        print(f"  image {r['name']!r}: flags {r['flags']}, opacity {r['opacity']:g}, pose {r['pose']}, {len(r['image'])} bytes")


def differences(a, b):
    if a["kind"] != b["kind"]:
        yield "one is a drawing, one is a PNG"
        return
    if a["kind"] == "png":
        for what in ("w", "h", "parts"):
            if a[what] != b[what]:
                yield f"{what}: {a[what]} and {b[what]}"
                return
        off = np.argwhere(a["pixels"] != b["pixels"])
        if len(off):
            y, x = off[0]
            most = int(np.abs(a["pixels"].astype(int) - b["pixels"].astype(int)).max())
            yield f"{len(off)} parts of pixels differ by up to {most}, first at x {x // a['parts']}, y {y}"
        return
    for what in ("version", "camera", "at"):
        if a[what] != b[what]:
            yield f"{what}: {a[what]} and {b[what]}"
    if len(a["layers"]) != len(b["layers"]) or len(a["refs"]) != len(b["refs"]):
        yield f"layers {len(a['layers'])} and {len(b['layers'])}, images {len(a['refs'])} and {len(b['refs'])}"
        return
    for i, (x, y) in enumerate(zip(a["layers"], b["layers"])):
        for what in ("flags", "opacity", "name"):
            if x[what] != y[what]:
                yield f"layer {i}, {what}: {x[what]!r} and {y[what]!r}"
        if x["tiles"].keys() != y["tiles"].keys():
            yield f"layer {i}: tiles only in one of them: {sorted(x['tiles'].keys() ^ y['tiles'].keys())}"
        for key in sorted(x["tiles"].keys() & y["tiles"].keys(), key=lambda k: (k[1], k[0])):
            off = np.flatnonzero(x["tiles"][key] != y["tiles"][key])
            if len(off):
                p = int(off[0])
                yield (f"layer {i}, tile {key}: {len(off)} pixels differ, first at x {p % 256}, y {p // 256}: "
                       f"{int(x['tiles'][key][p]):08x} and {int(y['tiles'][key][p]):08x}")
    for i, (x, y) in enumerate(zip(a["refs"], b["refs"])):
        for what in ("flags", "opacity", "pose", "name", "image"):
            if x[what] != y[what]:
                yield f"image {i}, {what}: {'other bytes' if what == 'image' else (x[what], y[what])}"


if __name__ == "__main__":
    if len(sys.argv) > 2 and sys.argv[1] == "show":
        for path in sys.argv[2:]:
            show(path)
    elif len(sys.argv) == 4 and sys.argv[1] == "same":
        found = list(differences(read(sys.argv[2]), read(sys.argv[3])))
        for f in found[:20]:
            print(f)
        sys.exit(1 if found else 0)
    else:
        sys.exit(__doc__)
