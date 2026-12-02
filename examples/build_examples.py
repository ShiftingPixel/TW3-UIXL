r"""Builds the example mods: compiles each one's src into its uixl\*.swf, makes the symbol and the texture of
modUIXLExampleIcon, and checks all of them together against the game (uixl-cli check). Needs FFDec (local_paths.json)
and the game (the texture is exported from it).

    py examples\build_examples.py

Then copy a mod folder into <game>\Mods (or install it with a mod manager).
"""
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, ROOT)
sys.path.insert(0, os.path.join(ROOT, "tests"))
from tools import as3build, paths  # noqa: E402
from test_graphics import edit_text, font, place, rect_shape, swf, symbols, tag, doabc  # noqa: E402

CODE_ONLY = [("modUIXLExampleQuickSave", "quicksave.swf"),
             ("modUIXLExampleLootValue", "lootvalue.swf"), ("modUIXLExampleGoodLoot", "goodloot.swf"),
             ("modUIXLExampleGwentRows", "gwentrows.swf"), ("modUIXLExampleKeys", "keys.swf")]
CLOCK = "modUIXLExampleClock"
MOON = "modUIXLExampleMoonlight"
# the meditation clock's pictures (_i1 also has the day phases, and the button icons): exported from the game, tinted, written as the mod's own
MOON_FILE = "panel_meditation_clock"
# without the {...} of the game's export, which changes with a patch: the build matches the names without it
MOON_TEXTURES = ["panel-meditation-clock_i1.dds", "panel-meditation-clock_i11.dds", "panel-meditation-clock_ifd.dds",
                 "panel-meditation-clock_i100.dds"]


def compile_code(mod: str, out_name: str) -> None:
    out = os.path.join(HERE, mod, "uixl", out_name)
    key = as3build.sources_hash(os.path.join(HERE, mod, "src")) + as3build.sources_hash(os.path.join(ROOT, "runtime", "src"))
    stamp = out + ".hash"   # FFDec (Java, seconds per mod) only when the sources or the runtime changed
    if os.path.isfile(out) and os.path.isfile(stamp) and open(stamp).read() == key:
        return
    r = subprocess.run([paths.CLI, "compile", os.path.join(HERE, mod, "src"), out, "--ffdec", paths.FFDEC],
                       capture_output=True, text=True, errors="replace")
    if r.returncode:
        raise SystemExit(f"{mod}: compile failed\n{r.stdout}{r.stderr}")


def clock_swf(abc: bytes) -> bytes:
    """the code and one linked sprite: a dark, half transparent plate (DefineShape3, 100 x 30 units) behind the clock"""
    sprite = struct.pack("<HH", 3, 1) + place(2, 1) + tag(1, b"") + tag(0, b"")
    return swf([rect_shape(32, 2, 2000, 600, bytes([0, 0x10, 0x10, 0x10, 0x99])),
                tag(39, sprite),
                doabc(CLOCK, abc), symbols([(3, "mods.uixlexampleclock.ClockPlate")])])


def build_clock() -> None:
    abc = as3build.compile_folder(os.path.join(HERE, CLOCK, "src"), paths.FFDEC, os.path.join(ROOT, "runtime", "src"))
    with open(os.path.join(HERE, CLOCK, "uixl", "clock.swf"), "wb") as f:
        f.write(clock_swf(abc))


def moonlight(dds: bytes) -> bytes:
    """DXT5: every colour block's two end points towards a calm moonlight blue, the brightness kept. The colour
    block of DXT5 always has four colours, so the order of the end points does not matter; the alpha stays."""
    d = bytearray(dds)
    for b in range(128, len(d), 16):
        for k in (8, 10):
            v = struct.unpack_from("<H", d, b + k)[0]
            r, g, bl = ((v >> 11) & 31) / 31, ((v >> 5) & 63) / 63, (v & 31) / 31
            lum = 0.3 * r + 0.59 * g + 0.11 * bl
            # mostly the brightness in blue grey, a little of the old colour stays
            r, g, bl = lum * 0.78 + r * 0.12, lum * 0.92 + g * 0.12, min(1.0, lum * 1.15 + bl * 0.12)
            struct.pack_into("<H", d, b + k, (min(31, round(r * 31)) << 11) | (min(63, round(g * 63)) << 5) |
                             min(31, round(bl * 31)))
    return bytes(d)


def build_moonlight() -> None:
    out = os.path.join(HERE, MOON, "uixl")
    if all(os.path.isfile(os.path.join(out, n)) for n in MOON_TEXTURES):
        return   # the game's textures change only with a game update: delete the files to export them again
    tmp = tempfile.mkdtemp()
    try:
        r = subprocess.run([paths.CLI, "textures", MOON_FILE, "--mods", "none", "--export", tmp], capture_output=True,
                           text=True)
        if r.returncode:
            raise SystemExit(f"{MOON}: texture export failed\n{r.stdout}{r.stderr}")
        os.makedirs(out, exist_ok=True)
        exported = {re.sub(r"\{[^}]*\}", "", n).lower(): n for n in os.listdir(tmp)}
        for n in MOON_TEXTURES:
            with open(os.path.join(tmp, exported[n]), "rb") as f:
                dds = f.read()
            with open(os.path.join(out, n), "wb") as f:
                f.write(moonlight(dds))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def check_all() -> int:
    """every example together against the game alone: one build (a check per mod would read the game each time)"""
    tmp = tempfile.mkdtemp()
    try:
        mods = os.path.join(tmp, "Mods")
        for mod in [m for m, _ in CODE_ONLY] + [CLOCK, MOON]:
            shutil.copytree(os.path.join(HERE, mod), os.path.join(mods, mod), ignore=shutil.ignore_patterns("src"))
        r = subprocess.run([paths.CLI, "build", "--mods", mods, "--out", os.path.join(tmp, "out")],
                           capture_output=True, text=True, errors="replace")
        ok = r.returncode == 0 and "CONFLICTS: 0" in r.stdout and "ERRORS: 0" in r.stdout
        print("examples together:", "OK" if ok else "FAILED\n" + r.stdout[-3000:])
        return 0 if ok else 1
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def main() -> int:
    if not paths.FFDEC or not os.path.isfile(paths.FFDEC):
        print("FFDec not found: set FFDEC in local_paths.json")
        return 1
    for mod, name in CODE_ONLY:
        compile_code(mod, name)
    build_clock()
    build_moonlight()
    if "--no-check" in sys.argv:   # the caller builds them itself (tests/test_examples.py)
        return 0
    return 1 if check_all() else 0


if __name__ == "__main__":
    sys.exit(main())
