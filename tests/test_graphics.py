"""Graphics from a mod's .swf (plan phase 14): uixl-cli patch puts a mod's definitions and symbols into a file.

The mod's .swf is made here: a bitmap (DefineBitsLossless2), a shape filled with it (DefineShape3), a solid shape
(DefineShape), a font that is only a name ($NormalFont, DefineFont3 without glyphs), a text field with it
(DefineEditText), a two-frame sprite placing them (DefineSprite, PlaceObject2) and SymbolClass linking the sprite to
rmodg.MyIcon. The base file has its own shapes with the same ids (1 to 3), so UIXL has to give the mod's new ones.

Checks: the ids in the result are unique and the base's are unchanged; Ruffle plays it (new MyIcon(), its frames,
size, children and text, tests/runtime_logic/gfx_mod); an embedded font and an import are refused.
"""
import os
import struct
import subprocess
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, ROOT)
sys.path.insert(0, HERE)
from tools import as3build, paths  # noqa: E402
import test_runtime_logic  # noqa: E402

HOOKS = ["ggame.GfxMain.show=after:modG:rmodg.GfxMod.afterShow",
         "ggame.GameClip.frame2=after:modG:rmodg.GfxMod.afterFrame2"]   # a frame script (phase 16)
DEFINES = {2, 6, 7, 10, 11, 14, 20, 21, 22, 32, 33, 34, 35, 36, 37, 39, 46, 48, 60, 75, 83, 84, 87, 90, 91}


class Bits:
    def __init__(self):
        self.bits = []

    def ub(self, n, v):
        self.bits += [(v >> (n - 1 - i)) & 1 for i in range(n)]

    def sb(self, n, v):
        self.ub(n, v & ((1 << n) - 1))

    def align(self):
        while len(self.bits) % 8:
            self.bits.append(0)

    def data(self) -> bytes:
        self.align()
        return bytes(int("".join(map(str, self.bits[i:i + 8])), 2) for i in range(0, len(self.bits), 8))


def nbits(*vals) -> int:
    return max(1, *(abs(v).bit_length() + 1 for v in vals))


def rect(b: Bits, x1, y1):
    n = nbits(x1, y1)
    b.ub(5, n)
    for v in (0, x1, 0, y1):
        b.sb(n, v)
    b.align()


def tag(code: int, payload: bytes, long: bool = False) -> bytes:
    if len(payload) < 0x3F and not long:
        return struct.pack("<H", code << 6 | len(payload)) + payload
    return struct.pack("<HI", code << 6 | 0x3F, len(payload)) + payload


def rect_shape(code: int, cid: int, w: int, h: int, fill: bytes) -> bytes:
    """a w x h twips rectangle with one fill style (bytes after the count)"""
    b = Bits()
    rect(b, w, h)
    head = struct.pack("<H", cid) + b.data() + bytes([1]) + fill + bytes([0])
    b = Bits()
    b.ub(4, 1)
    b.ub(4, 0)
    b.ub(1, 0)
    b.ub(5, 0b00011)          # fill style 0, move to
    b.ub(5, 2)
    b.sb(2, 0)
    b.sb(2, 0)
    b.ub(1, 1)                # fill style 1
    n = nbits(w, h)
    for dx, dy in ((w, 0), (0, h), (-w, 0), (0, -h)):
        b.ub(1, 1)
        b.ub(1, 1)
        b.ub(4, n - 2)
        b.ub(1, 0)
        b.ub(1, 1 if dy else 0)
        b.sb(n, dy or dx)
    b.ub(1, 0)
    b.ub(5, 0)
    return tag(code, head + b.data())


def bitmap_fill(bitmap: int) -> bytes:
    b = Bits()
    b.ub(1, 1)                # scale: one pixel = 20 twips
    b.ub(5, 23)
    b.sb(23, 20 << 16)
    b.sb(23, 20 << 16)
    b.ub(1, 0)
    b.ub(5, 0)
    return bytes([0x41]) + struct.pack("<H", bitmap) + b.data()


def font(cid: int, name: str, glyphs: int = 0) -> bytes:
    p = struct.pack("<HBB", cid, 0, 0) + bytes([len(name)]) + name.encode() + struct.pack("<H", glyphs)
    if glyphs:
        p += b"\0" * (4 * glyphs + 2)
    return tag(75, p)


def edit_text(cid: int, font_id: int, text: str, outlines: bool = False) -> bytes:
    b = Bits()
    rect(b, 2000, 400)
    p = struct.pack("<H", cid) + b.data() + bytes([0x80 | 0x04 | 0x01, 0x01 if outlines else 0x00])
    p += struct.pack("<HH", font_id, 240) + bytes([0, 0, 0, 255]) + b"\0" + text.encode() + b"\0"
    return tag(37, p)


def place(char: int, depth: int) -> bytes:
    return tag(26, struct.pack("<BHH", 0x02, depth, char))


def swf(tags: list[bytes]) -> bytes:
    body = bytes([0x00]) + struct.pack("<HH", 30 << 8, 1) + tag(69, struct.pack("<I", 0x08)) + b"".join(tags)
    body += tag(1, b"") + tag(0, b"")
    return b"FWS" + bytes([15]) + struct.pack("<I", 8 + len(body)) + body


def doabc(name: str, abc: bytes) -> bytes:
    return tag(82, struct.pack("<I", 1) + name.encode() + b"\0" + abc)


def symbols(entries) -> bytes:
    p = struct.pack("<H", len(entries))
    for i, n in entries:
        p += struct.pack("<H", i) + n.encode() + b"\0"
    return tag(76, p)


def mod_swf(abc: bytes, extra: list[bytes] = ()) -> bytes:
    sprite = struct.pack("<HH", 6, 2) + place(2, 1) + tag(1, b"") + place(3, 2) + place(5, 3) + tag(1, b"") + tag(0, b"")
    pixels = zlib.compress(bytes([255, 255, 0, 0]) * 4)
    return swf([tag(36, struct.pack("<HBHH", 1, 5, 2, 2) + pixels, long=True),
                rect_shape(32, 2, 2000, 1000, bitmap_fill(1)),
                rect_shape(2, 3, 400, 400, bytes([0, 255, 0, 0])),
                font(4, "$NormalFont"), edit_text(5, 4, "hi"), tag(39, sprite), *extra,
                doabc("modG", abc), symbols([(6, "rmodg.MyIcon")])])


def tags_of(data: bytes):
    body = data[8:]
    p = (5 + 4 * (body[0] >> 3) + 7) // 8 + 4
    while p + 2 <= len(body):
        h = struct.unpack_from("<H", body, p)[0]
        p += 2
        code, n = h >> 6, h & 0x3F
        if n == 0x3F:
            n = struct.unpack_from("<I", body, p)[0]
            p += 4
        yield code, body[p:p + n]
        p += n
        if code == 0:
            break


def run() -> tuple[list[str], str]:
    if not paths.RUFFLE or not os.path.isfile(paths.RUFFLE):
        return [], "skipped: Ruffle not found"
    if not paths.FFDEC or not os.path.isfile(paths.FFDEC):
        return [], "skipped: FFDec not found"
    work = os.path.join(paths.WORK, "graphics")
    os.makedirs(work, exist_ok=True)
    src = os.path.join(HERE, "runtime_logic")
    rt = os.path.join(ROOT, "runtime", "src")
    try:
        game = as3build.compile_folder(os.path.join(src, "gfx_game"), paths.FFDEC, rt)
        mod = as3build.compile_folder(os.path.join(src, "gfx_mod"), paths.FFDEC, rt)
    except RuntimeError as e:
        return [f"compiling the test: {e}"], ""
    base = os.path.join(work, "base.swf")
    clip = struct.pack("<HH", 4, 2) + place(1, 1) + tag(1, b"") + place(2, 2) + tag(1, b"") + tag(0, b"")
    with open(base, "wb") as f:   # the base's own characters 1 to 3
        f.write(swf([rect_shape(2, 1, 200, 200, bytes([0, 0, 0, 255])), rect_shape(2, 2, 200, 200, bytes([0, 0, 0, 255])),
                     rect_shape(2, 3, 200, 200, bytes([0, 0, 0, 255])), tag(39, clip), doabc("ggame", game),
                     symbols([(0, "ggame.GfxMain"), (4, "ggame.GameClip")])]))
    p: list[str] = []

    def patch(mod_bytes: bytes, out: str) -> subprocess.CompletedProcess:
        m = os.path.join(work, "mod.swf")
        with open(m, "wb") as f:
            f.write(mod_bytes)
        return subprocess.run([paths.CLI, "patch", base, out, "--mod", "modG", m] + [x for h in HOOKS for x in ("--hook", h)],
                              capture_output=True, text=True)

    out = os.path.join(work, "patched.swf")
    r = patch(mod_swf(mod), out)
    if r.returncode or not os.path.isfile(out):
        return [f"patch with the graphics mod: {r.stdout}{r.stderr}"], ""
    with open(out, "rb") as f:
        tags = list(tags_of(f.read()))
    ids = [struct.unpack_from("<H", t)[0] for c, t in tags if c in DEFINES]
    if len(ids) != len(set(ids)) or len(ids) != 10:
        p.append(f"character ids in the result: {ids} (expected 10 unique)")
    if ids[:4] != [1, 2, 3, 4]:
        p.append(f"the base's ids changed: {ids[:4]}")
    links = [t for c, t in tags if c == 76 and b"rmodg.MyIcon" in t]
    if not links or struct.unpack_from("<H", links[0], 2)[0] not in ids[4:]:
        p.append("no SymbolClass entry for rmodg.MyIcon on one of the mod's new ids")
    if "timelines" in r.stdout:
        p.append("a frame-rate warning for the same frame rate: " + r.stdout.strip())
    # another frame rate (Smooth UI's 60 fps files, phase 18): the symbol's timeline plays at the file's rate
    fast = bytearray(mod_swf(mod))
    struct.pack_into("<H", fast, 9, 60 << 8)
    r2 = patch(bytes(fast), os.path.join(work, "fast.swf"))
    if "made at 60 fps, the file plays at 30 fps" not in r2.stdout:
        p.append("no frame-rate warning for a 60 fps mod in a 30 fps file: " + (r2.stdout + r2.stderr).strip())
    problems, n = test_runtime_logic.play(out)
    p += problems
    if n != 8:
        p.append(f"{n} cases ran in Ruffle, expected 8")

    # refused: an embedded font, an import of another file's symbols
    for what, extra, want in (("an embedded font", [font(7, "MyFont", glyphs=1)], "embeds a font"),
                              ("an import", [tag(71, b"other.swf\0\x01\x00\x00\x00\x00\x00")], "import")):
        r = patch(mod_swf(mod, extra), os.path.join(work, "bad.swf"))
        if r.returncode == 0 or want not in r.stdout + r.stderr:
            p.append(f"{what}: expected an error with {want!r}, got {(r.stdout + r.stderr).strip()}")
    return p, f"{n} cases in Ruffle; ids, SymbolClass, refused font and import"


if __name__ == "__main__":
    probs, note = run()
    print(note)
    for x in probs:
        print("FAIL " + x)
    sys.exit(1 if probs else 0)
