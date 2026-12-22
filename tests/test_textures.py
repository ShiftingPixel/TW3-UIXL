"""Textures: uixl-cli textures, replacing a texture of the game's hud.redswf with a DDS or a PNG.

Checks: textures lists the HUD atlas; --export writes the game's DXT data as a DDS, and that DDS put back gives the
same data; a PNG of the same size is encoded as DXT5 close to its pixels (decoded here); errors for another size of an
atlas, an unknown name and a DXT1 DDS; two mods on one texture: the first wins with a warning; uixl-cli build with a
mod that has only a texture (no $code).
"""
import os
import re
import shutil
import struct
import zlib

import test_redswf
from cli import cli, missing, paths, write

# the .dds name has a {...} of the game's export that changes with a patch: read from the listing
NAME, W, H = "Mouse_LeftBtn.png", 988, 592


def png(w: int, h: int, pixel) -> bytes:
    """an RGBA PNG; the rows use the five filters in turn"""
    rows, prev = b"", bytes(w * 4)
    for y in range(h):
        cur = bytes(c for x in range(w) for c in pixel(x, y))
        f = y % 5
        out = bytearray()
        for i, v in enumerate(cur):
            a = cur[i - 4] if i >= 4 else 0
            b = prev[i]
            c = prev[i - 4] if i >= 4 else 0
            if f == 1:
                v -= a
            elif f == 2:
                v -= b
            elif f == 3:
                v -= (a + b) // 2
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                v -= a if pa <= pb and pa <= pc else b if pb <= pc else c
            out.append(v & 0xFF)
        rows += bytes([f]) + bytes(out)
        prev = cur

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def pixel(x, y):
    return (x * 255 // W, y * 255 // H, (x + y) % 256, 255 if (x // 64 + y // 64) % 2 else 96)


def texture_data(redswf: bytes) -> tuple[int, int, bytes]:
    """width, height and DXT data of the first CSwfTexture chunk"""
    so, sc = struct.unpack_from("<II", redswf, 40)
    no, nc = struct.unpack_from("<II", redswf, 52)
    names = []
    for k in range(nc):
        o = struct.unpack_from("<I", redswf, no + 8 * k)[0]
        names.append(redswf[so + o:redswf.index(b"\0", so + o)].decode())
    eo, ec = struct.unpack_from("<II", redswf, 40 + 4 * 12)
    for k in range(ec):
        cls, _, _, size, off = struct.unpack_from("<HHIII", redswf, eo + 24 * k)
        if names[cls] != "CSwfTexture":
            continue
        p = off + 1
        while struct.unpack_from("<H", redswf, p)[0]:
            p += 4 + struct.unpack_from("<I", redswf, p + 4)[0]
        p += 2
        *head, w, h, _, n, last = struct.unpack_from("<7I", redswf, p)
        if head != [0, 1] or last != 16 or p + 28 + n != off + size:   # as in every texture of the game
            raise ValueError(f"texture body: {head}, {last}, {off + size - p - 28 - n} bytes after the data")
        return w, h, redswf[p + 28:p + 28 + n]
    raise ValueError("no texture")


def dxt5_pixel(data: bytes, w: int, x: int, y: int):
    b = data[((y // 4) * ((w + 3) // 4) + x // 4) * 16:][:16]
    i = (y % 4) * 4 + x % 4
    a0, a1 = b[0], b[1]
    ai = (int.from_bytes(b[2:8], "little") >> (3 * i)) & 7
    pal = [a0, a1] + ([((7 - k) * a0 + k * a1) // 7 for k in range(1, 7)] if a0 > a1 else
                      [((5 - k) * a0 + k * a1) // 5 for k in range(1, 5)] + [0, 255])
    c0, c1 = struct.unpack_from("<HH", b, 8)
    e = [((c >> 11 & 31) * 255 // 31, (c >> 5 & 63) * 255 // 63, (c & 31) * 255 // 31) for c in (c0, c1)]
    cols = e + [tuple((2 * p + q) // 3 for p, q in zip(*e)), tuple((p + 2 * q) // 3 for p, q in zip(*e))]
    ci = (struct.unpack_from("<I", b, 12)[0] >> (2 * i)) & 3
    return (*cols[ci], pal[ai])


def run() -> tuple[list[str], str]:
    p: list[str] = []
    work = os.path.join(paths.WORK, "textures")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    hud = test_redswf.extract_sample()
    with open(hud, "rb") as f:
        _, _, original = texture_data(f.read())

    r = cli("textures", hud, "--export", work)
    m = re.search(r"hud\{[0-9a-f]+\}_i3\.dds", r.stdout)
    DDS = m.group(0) if m else ""
    if r.returncode or not DDS or f"{W} x {H}" not in r.stdout or "DXT5" not in r.stdout or NAME not in r.stdout:
        return [f"textures hud: {r.stdout}{r.stderr}"], ""
    dds = os.path.join(work, DDS)
    with open(dds, "rb") as f:
        exported = f.read()[128:]
    if exported != original:
        p.append("the exported DDS does not have the game's DXT data")

    def patch(*textures):
        out = os.path.join(work, "out.redswf")
        if os.path.exists(out):
            os.remove(out)
        args = ["patch", hud, out]
        for t in textures:
            args += ["--texture", t]
        return cli(*args), out

    # the exported DDS put back: the same data; the file reads back
    r, out = patch(f"{NAME}=modT:{dds}")
    if r.returncode or not os.path.isfile(out):
        return p + [f"patch with the exported DDS: {r.stdout}{r.stderr}"], ""
    with open(out, "rb") as f:
        w, h, data = texture_data(f.read())
    if (w, h, data) != (W, H, original):
        p.append("the exported DDS put back does not give the game's texture")
    if cli("tags", out).returncode:
        p.append("the file with a replaced texture does not read back")

    # a PNG: DXT5 close to its pixels
    image = os.path.join(work, "atlas.png")
    with open(image, "wb") as f:
        f.write(png(W, H, pixel))
    r, out = patch(f"hud_i3.dds=modT:{image}")   # by the .dds name without the {...} the game's export changes with a patch
    if r.returncode:
        p.append(f"patch with a PNG: {r.stdout}{r.stderr}")
    else:
        with open(out, "rb") as f:
            w, h, data = texture_data(f.read())
        err, n = 0, 0
        for y in range(0, H, 7):
            for x in range(0, W, 5):
                got, want = dxt5_pixel(data, W, x, y), pixel(x, y)
                err += sum(abs(a - b) for a, b in zip(got, want))
                n += 4
        if (w, h) != (W, H) or err / n > 6:
            p.append(f"the PNG as DXT5: {w} x {h}, mean error {err / n:.1f} per channel (want below 6)")

    # errors and the conflict
    small, dxt1 = os.path.join(work, "small.png"), os.path.join(work, "dxt1.dds")
    with open(small, "wb") as f:
        f.write(png(64, 32, lambda x, y: (1, 2, 3, 255)))
    with open(dds, "rb") as f:
        data = bytearray(f.read())
    data[84:88] = b"DXT1"
    with open(dxt1, "wb") as f:
        f.write(data)
    for what, texture, wanted in (("another size of an atlas", f"{NAME}=modT:{small}", ["keep its size"]),
                                  ("an unknown name", f"Nope.png=modT:{image}", ["no such texture"]),
                                  ("a DXT1 DDS for a DXT5 texture", f"{NAME}=modT:{dxt1}", ["DXT1", "PNG"])):
        p += missing(what, patch(texture)[0], *wanted, code=1)
    r, out = patch(f"{NAME}=modA:{dds}", f"{NAME}=modB:{image}")
    if r.returncode or "warning: texture" not in r.stdout or "modA's image is used" not in r.stdout:
        p.append(f"two mods on one texture: expected a warning, got {r.stdout.strip()}")
    else:
        with open(out, "rb") as f:
            if texture_data(f.read())[2] != original:
                p.append("two mods on one texture: the first one's image is not the one used")

    # a mod with only a texture, no code
    mods = os.path.join(work, "Mods")
    write(os.path.join(mods, "modTex", "uixl", "tex.yaml"), f"swf:\n  hud:\n    texture:\n      {NAME}: atlas.png\n")
    shutil.copy(image, os.path.join(mods, "modTex", "uixl"))
    p += missing("build with a texture mod", cli("build", "--mods", mods, "--out", os.path.join(work, "out"), "--force"),
                 "files written: 1", "ERRORS: 0", f"texture {NAME}")
    return p, "textures, export, DDS and PNG, errors, two mods, build"
