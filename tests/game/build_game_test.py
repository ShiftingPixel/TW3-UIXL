r"""Builds the game test mod (tests/game/README.md) into <WORK>\game\modUIXLGameTest.

Two test mods' code (modUIXLTestA, modUIXLTestB, compiled against the runtime) hooked into the game's hud.redswf
with uixl-cli patch, in load order A, B. Needs FFDec (tools/paths.py).

    python tests/game/build_game_test.py [<out folder>]
"""
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, ROOT)
sys.path.insert(0, os.path.join(ROOT, "tests"))
from tools import as3build, paths  # noqa: E402
import test_redswf  # noqa: E402

MOD = "modUIXLGameTest"
HUD = r"gameplay\gui_new\swf\hud\hud.redswf"
H = "red.game.witcher3.hud."
A, B = "modUIXLTestA", "modUIXLTestB"
HOOKS = [   # in load order: A's hooks first
    (H + "Hud.configUI", "after", A, "mods.uixltesta.TestA.afterHudConfig"),
    (H + "HudModuleManager.FindModuleByName", "wrap", A, "mods.uixltesta.TestA.wrapFind"),
    (H + "modules.HudModuleBase.configUI", "after", A, "mods.uixltesta.TestA.afterModuleConfig"),
    (H + "Hud.configUI", "before", B, "mods.uixltestb.TestB.beforeHudConfig"),
    (H + "Hud.configUI", "after", B, "mods.uixltestb.TestB.afterHudConfig"),
    (H + "Hud.configUI", "after", B, "mods.uixltestb.TestB.doesNotExist"),
    (H + "HudModuleManager.FindModuleByName", "wrap", B, "mods.uixltestb.TestB.wrapFind"),
    (H + "HudModuleManager.FindModuleByFilename", "wrap", B, "mods.uixltestb.TestB.wrapFindFile"),
]


def main() -> int:
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(paths.WORK, "game", MOD)
    work = os.path.join(paths.WORK, "game", "build")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    args = [paths.CLI, "patch", test_redswf.extract_sample(), os.path.join(work, "hud.redswf")]
    for mod in (A, B):
        abc = os.path.join(HERE, mod + ".abc")   # kept in git: the test `hooks` uses them without FFDec
        if paths.FFDEC and os.path.isfile(paths.FFDEC):
            with open(abc, "wb") as f:
                f.write(as3build.compile_folder(os.path.join(HERE, mod), paths.FFDEC, os.path.join(ROOT, "runtime", "src")))
        args += ["--mod", mod, abc]
    for target, kind, mod, fn in HOOKS:
        args += ["--hook", f"{target}={kind}:{mod}:{fn}"]
    r = subprocess.run(args, capture_output=True, text=True)
    print(r.stdout.strip())
    # the missing function is no error for uixl-cli (it cannot see into the mod's code yet: phase 11)
    if r.returncode not in (0, 1) or not os.path.isfile(os.path.join(work, "hud.redswf")):
        print(r.stderr)
        return 1
    loose = os.path.join(work, "loose", *HUD.split("\\"))
    os.makedirs(os.path.dirname(loose))
    shutil.copy(os.path.join(work, "hud.redswf"), loose)
    shutil.rmtree(out, ignore_errors=True)
    r = subprocess.run([paths.CLI, "pack-content", os.path.join(work, "loose"), os.path.join(out, "content")],
                       capture_output=True, text=True)
    if r.returncode:
        print(r.stderr)
        return 1
    scripts = os.path.join(out, "content", "scripts", "local")
    os.makedirs(scripts)
    shutil.copy(os.path.join(HERE, "uixl_test.ws"), scripts)
    print(f"wrote {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
