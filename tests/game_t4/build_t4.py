r"""Builds game test T4 (member kinds, WitcherScript part) as mods into <WORK>\game_t4 or the folder given:

    modUIXLT4\mods\modUIXLT4\uixl\t4.yaml + t4.swf   hooks on a getter, a setter, a static method and two
                                                     constructors of game classes, and one that fails on purpose;
                                                     !override and places inside a method
    modUIXLT4Bad\mods\modUIXLT4Bad\uixl\bad.yaml     a YAML error: the build reports it, uixl.ws shows a hint

Needs UIXL.dll (mod UIXL) and FFDec.

The layout is Mod Organizer 2's (one folder per mod); without MO2, copy each mods\<mod> into <game>\Mods.

    python tests/game_t4/build_t4.py [<out folder>]
"""
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, ROOT)
from tools import as3build, paths  # noqa: E402

YAML = """# Game test T4 (tests/game_t4/build_t4.py)
$code: t4.swf
swf:
  hud:
    class:
      red.game.witcher3.hud.Hud:
        configUI: [!after mods.uixlt4.T4.afterHudConfig, !after mods.uixlt4.T4.failOnPurpose]
        get hudName: !after mods.uixlt4.T4.afterHudName
        override toString: !wrap mods.uixlt4.T4.wrapToString
        override onCoreInit: !after mods.uixlt4.T4.afterCoreInit
        configUI call dispatchEvent: !before mods.uixlt4.T4.beforeDispatch
        configUI write enableHoldEmulation: !filter mods.uixlt4.T4.filterHold
      red.game.witcher3.utils.FiniteStateMachine:
        constructor: !after mods.uixlt4.T4.afterFsmNew
        set pauseOnStateChangeIfFunc: !before mods.uixlt4.T4.beforeSetPause
      red.game.witcher3.utils.CommonUtils:
        static strTrim: !after mods.uixlt4.T4.afterTrim
      red.game.witcher3.hud.modules.HudModuleBase:
        constructor: !after mods.uixlt4.T4.afterModuleNew
"""
BAD = """# Game test T4: an error on purpose (a hook without $code), for the hint after loading
swf:
  hud:
    class:
      red.game.witcher3.hud.Hud:
        configUI: !after mods.uixlt4bad.Nope.nothing
"""


def main() -> int:
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(paths.WORK, "game_t4")
    shutil.rmtree(out, ignore_errors=True)
    with open(os.path.join(ROOT, "plugin", "src", "version.hpp"), encoding="utf-8-sig") as f:
        version = next(l.split('"')[1] for l in f if "#define UIXL_VERSION " in l)
    for mod, files in (("modUIXLT4", {"t4.yaml": YAML}), ("modUIXLT4Bad", {"bad.yaml": BAD})):
        base = os.path.join(out, mod, "mods", mod, "uixl")
        os.makedirs(base)
        for name, text in files.items():
            with open(os.path.join(base, name), "w", encoding="utf-8", newline="\r\n") as f:
                f.write(text)
        with open(os.path.join(out, mod, "meta.ini"), "w", encoding="utf-8") as f:
            f.write(f"[General]\ngameName=witcher3\nmodid=0\nversion={version}\n")
    swf = os.path.join(out, "modUIXLT4", "mods", "modUIXLT4", "uixl", "t4.swf")
    r = subprocess.run([paths.CLI, "compile", os.path.join(HERE, "modUIXLT4"), swf, "--ffdec", paths.FFDEC],
                       capture_output=True, text=True)
    if r.returncode:
        print(r.stdout + r.stderr)
        return 1
    # the build against the game alone: modUIXLT4 has no errors, modUIXLT4Bad its one
    check = os.path.join(out, "check", "Mods")
    shutil.copytree(os.path.join(out, "modUIXLT4", "mods"), check)
    r = subprocess.run([paths.CLI, "check", os.path.join(check, "modUIXLT4")], capture_output=True, text=True)
    shutil.rmtree(os.path.join(out, "check"))
    if r.returncode:
        print(r.stdout[-2500:])
        return 1
    print(f"wrote {out}; check modUIXLT4: OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
