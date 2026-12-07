r"""Builds game test T2 as mods into <WORK>\game_t2 or the folder given:

    UIXL\bin\x64_dx12\tw3se\plugins\UIXL.dll              the plugin, as the release will be
    modUIXLT2A\mods\modUIXLT2A\uixl\t2a.yaml + t2a.swf     mod A: hooks, !add, uixl.Access
               ...\content\scripts\local\uixl_t2.ws        the WitcherScript side
    modUIXLT2B\mods\modUIXLT2B\uixl\t2b.yaml + t2b.swf     mod B: $requires mod A

No file is prepared: UIXL.dll builds mod00000_UIXL at game start. Needs FFDec (tools/paths.py).

The layout is Mod Organizer 2's (one folder per mod); without MO2, copy each mods\<mod> into <game>\Mods and
bin\ into the game folder.

    python tests/game_t2/build_t2.py [<out folder>]
"""
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, ROOT)
from tools import as3build, paths  # noqa: E402

META = "[General]\ngameName=witcher3\nmodid=0\nversion={v}\n"


def main() -> int:
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(paths.WORK, "game_t2")
    shutil.rmtree(out, ignore_errors=True)
    runtime = os.path.join(ROOT, "runtime", "src")
    with open(os.path.join(ROOT, "plugin", "src", "version.hpp"), encoding="utf-8-sig") as f:
        version = next(l.split('"')[1] for l in f if "#define UIXL_VERSION " in l)
    plugins = os.path.join(out, "UIXL", "bin", "x64_dx12", "tw3se", "plugins")
    os.makedirs(plugins)
    shutil.copy(paths.DLL, plugins)
    with open(os.path.join(out, "UIXL", "meta.ini"), "w", encoding="utf-8") as f:
        f.write(META.format(v=version))
    for mod, yaml, swf in (("modUIXLT2A", "t2a.yaml", "t2a.swf"), ("modUIXLT2B", "t2b.yaml", "t2b.swf")):
        abc = as3build.compile_folder(os.path.join(HERE, mod), paths.FFDEC, runtime)
        base = os.path.join(out, mod, "mods", mod)
        os.makedirs(os.path.join(base, "uixl"))
        shutil.copy(os.path.join(HERE, yaml), os.path.join(base, "uixl"))
        with open(os.path.join(base, "uixl", swf), "wb") as f:
            f.write(as3build.swf_with_abcs([(mod, abc)]))
        with open(os.path.join(out, mod, "meta.ini"), "w", encoding="utf-8") as f:
            f.write(META.format(v=version))
    scripts = os.path.join(out, "modUIXLT2A", "mods", "modUIXLT2A", "content", "scripts", "local")
    os.makedirs(scripts)
    shutil.copy(os.path.join(HERE, "uixl_t2.ws"), scripts)
    print(f"wrote {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
