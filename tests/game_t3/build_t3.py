r"""Builds game test T3 (graphics and textures) as a mod into <WORK>\game_t3 or the folder given:

    modUIXLT3\mods\modUIXLT3\uixl\t3.yaml             a hook on Hud.configUI and the HUD atlas replaced
                               t3.swf              code (T3, T3Icon, T3Blink) and symbols: a bitmap-filled bar, a
                                                   square, a text in $NormalFont, a two-frame symbol (T3Icon) and a
                                                   30-frame blinking one (T3Blink)
                               *_negative.dds      the atlases of the health/stamina bars and of the minimap frame,
                                                   colors inverted (DXT5 end points)

Needs UIXL.dll from game test T2 (mod UIXL), FFDec and the game (the atlas is exported from it).

The layout is Mod Organizer 2's (one folder per mod); without MO2, copy each mods\<mod> into <game>\Mods.

    python tests/game_t3/build_t3.py [<out folder>]
"""
import os
import re
import shutil
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, ROOT)
sys.path.insert(0, os.path.dirname(HERE))
from tools import as3build, paths  # noqa: E402
from test_graphics import (bitmap_fill, edit_text, font, place, rect_shape, swf, symbols, tag, doabc)  # noqa: E402
import zlib  # noqa: E402

MOD = "modUIXLT3"
YAML = """# Game test T3 (tests/game_t3/build_t3.py)
$code: t3.swf
swf:
  hud:
    class:
      red.game.witcher3.hud.Hud:
        configUI: !after mods.uixlt3.T3.afterHudConfig
  hud_wolfstatbars:
    texture:
      hud-wolfstatbars_i5.dds: wolfstatbars_negative.dds
  hud_minimap2:
    texture:
      hud-minimap2_i1.dds: minimap_negative.dds
"""
TEXTURES = [("hud_wolfstatbars", "hud-wolfstatbars_i5.dds", "wolfstatbars_negative.dds"),
            ("hud_minimap2", "hud-minimap2_i1.dds", "minimap_negative.dds")]


def symbols_swf(abc: bytes) -> bytes:
    icon = struct.pack("<HH", 6, 2) + place(2, 1) + tag(1, b"") + place(3, 2) + place(5, 3) + tag(1, b"") + tag(0, b"")
    blink = struct.pack("<HH", 9, 30) + place(8, 1) + tag(1, b"") * 15 + \
        tag(26, struct.pack("<BHH", 0x03, 1, 3)) + tag(1, b"") * 15 + tag(0, b"")   # move + character: green
    pixels = zlib.compress(bytes([255, 255, 0, 0]) * 4)
    text = edit_text(5, 4, "hi", outlines=True)   # UseOutlines: the game's font by name, as the game's text fields
    return swf([tag(36, struct.pack("<HBHH", 1, 5, 2, 2) + pixels, long=True),
                rect_shape(32, 2, 2000, 1000, bitmap_fill(1)),
                rect_shape(2, 3, 800, 800, bytes([0, 40, 200, 40])),
                font(4, "$NormalFont"), text,
                tag(39, icon),
                rect_shape(2, 8, 800, 800, bytes([0, 220, 30, 30])),
                tag(39, blink),
                doabc(MOD, abc), symbols([(6, "mods.uixlt3.T3Icon"), (9, "mods.uixlt3.T3Blink")])])


def negative(dds: bytes) -> bytes:
    """DXT5: inverting both color end points inverts every color of a block"""
    d = bytearray(dds)
    for b in range(128, len(d), 16):
        for k in (8, 10):
            v = struct.unpack_from("<H", d, b + k)[0] ^ 0xFFFF
            struct.pack_into("<H", d, b + k, v)
    return bytes(d)


def main() -> int:
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(paths.WORK, "game_t3")
    shutil.rmtree(out, ignore_errors=True)
    base = os.path.join(out, MOD, "mods", MOD, "uixl")
    os.makedirs(base)
    abc = as3build.compile_folder(os.path.join(HERE, MOD), paths.FFDEC, os.path.join(ROOT, "runtime", "src"))
    with open(os.path.join(base, "t3.swf"), "wb") as f:
        f.write(symbols_swf(abc))
    with open(os.path.join(base, "t3.yaml"), "w", encoding="utf-8", newline="\r\n") as f:
        f.write(YAML)
    tmp = os.path.join(out, "export")
    for file, dds_name, target in TEXTURES:
        r = subprocess.run([paths.CLI, "textures", file, "--mods", "none", "--export", tmp], capture_output=True, text=True)
        if r.returncode:
            print(r.stdout + r.stderr)
            return 1
        # the export names keep the {...} of the game's export (it changes with a patch); the YAML leaves it out
        exported = {re.sub(r"[{][^}]*[}]", "", n).lower(): n for n in os.listdir(tmp)}
        with open(os.path.join(tmp, exported[dds_name]), "rb") as f:
            dds = f.read()
        with open(os.path.join(base, target), "wb") as f:
            f.write(negative(dds))
    shutil.rmtree(tmp)
    with open(os.path.join(ROOT, "plugin", "src", "version.hpp"), encoding="utf-8-sig") as f:
        version = next(l.split('"')[1] for l in f if "#define UIXL_VERSION " in l)
    with open(os.path.join(out, MOD, "meta.ini"), "w", encoding="utf-8") as f:
        f.write(f"[General]\ngameName=witcher3\nmodid=0\nversion={version}\n")
    # the build against the game alone: no errors
    mods = os.path.join(out, "check", "Mods")
    shutil.copytree(os.path.join(out, MOD, "mods"), mods)
    r = subprocess.run([paths.CLI, "check", os.path.join(mods, MOD)], capture_output=True, text=True)
    shutil.rmtree(os.path.join(out, "check"))
    if r.returncode:
        print(r.stdout[-2000:])
        return 1
    print(f"wrote {out}; check: OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
