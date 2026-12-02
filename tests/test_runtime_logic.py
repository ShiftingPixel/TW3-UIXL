"""The runtime's logic outside the game (external Flash runtime): uixl.Hooks, State, Log in Ruffle;
and a SWF patched by uixl-cli (accessors for uixl.Access, !add, a wrap: plan phase 12) played there too.

tests/runtime_logic/src is compiled like a mod (against runtime/src, which is left out of its ABC), put into a SWF
after runtime/uixl.abc (the order UIXL uses in a UI file) and played in Ruffle. Main traces one line per case
("UIXLTEST ok|FAIL <case> | <details>"), then "UIXLTEST END" and quits.

Scaleform is not Flash (plan S9): what passes here still needs the game for anything that touches the game.
Skipped (with a note) when Ruffle or FFDec is missing.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, ROOT)
from tools import as3build, paths  # noqa: E402

MAIN = "rtest.Main"
TIMEOUT = 30
ACCESS_HOOKS = [   # what uixl-cli patch puts into the access test (plan phase 12)
    "rgame.Target.ping=add:modR:rmod.AddMod.ping",
    "rgame.Target.boom=add:modR:rmod.AddMod.boom",
    "rgame.Target.work=wrap:modR:rmod.AddMod.wrapWork",
    "rgame.Kinds.get level=wrap:modR:rmod.AddMod.wrapLevel",          # phase 16
    "rgame.Kinds.set level=before:modR:rmod.AddMod.beforeSetLevel",
    "rgame.Kinds.static twice=wrap:modR:rmod.AddMod.wrapTwice",
    "rgame.Kinds.constructor=after:modR:rmod.AddMod.afterKinds",
    "rgame.Kinds.set level write _level=filter:modR:rmod.AddMod.filterLevel",   # phase 16b
    "rgame.Kinds.sum call helper#2=wrap:modR:rmod.AddMod.wrapHelper",
    "rgame.Kinds.sum call note=before:modR:rmod.AddMod.beforeNote",
    "rgame.Kinds.sum read bonus=filter:modR:rmod.AddMod.filterBonus",
    "rgame.Kinds.sum const 30=set:modR:60",
    "rgame.Kinds.label const 'yes'=set:modR:'YES'",
    "rgame.Target.override greet=wrap:modR:rmod.AddMod.wrapGreet",
    "rgame.Target.override inner=wrap:modR:rmod.AddMod.wrapInner",
]


def play(swf: str) -> tuple[list[str], int]:
    """plays a test SWF in Ruffle: (problems, number of cases)"""
    env = dict(os.environ, RUST_LOG="warn,avm_trace=info")
    try:
        r = subprocess.run([paths.RUFFLE, "--no-gui", "--width", "64", "--height", "64", "--storage", "memory", swf],
                           capture_output=True, text=True, errors="replace", env=env, timeout=TIMEOUT)
        out = r.stdout + r.stderr
    except subprocess.TimeoutExpired as e:
        out = ((e.stdout or b"") + (e.stderr or b"")).decode(errors="replace")
        if "UIXLTEST END" not in out:
            return [f"{os.path.basename(swf)}: Ruffle did not finish in {TIMEOUT}s:\n" + out[-2000:]], 0
    lines = [l[l.index("UIXLTEST"):] for l in out.splitlines() if "UIXLTEST" in l]
    cases = [l for l in lines if l != "UIXLTEST END"]
    problems = [l[len("UIXLTEST FAIL "):] for l in cases if l.startswith("UIXLTEST FAIL")]
    if "UIXLTEST END" not in lines:
        problems.append(f"{os.path.basename(swf)}: the test did not reach its end:\n" + out[-2000:])
    return problems, len(cases)


def run() -> tuple[list[str], str]:
    """(problems, note); a missing tool is a note, not a problem"""
    if not paths.RUFFLE or not os.path.isfile(paths.RUFFLE):
        return [], "skipped: Ruffle not found (RUFFLE in local_paths.json)"
    if not paths.FFDEC or not os.path.isfile(paths.FFDEC):
        return [], "skipped: FFDec not found"
    work = os.path.join(paths.WORK, "runtime_logic")
    os.makedirs(work, exist_ok=True)
    rt = os.path.join(ROOT, "runtime", "src")
    src = os.path.join(HERE, "runtime_logic")
    try:
        test = as3build.compile_folder(os.path.join(src, "src"), paths.FFDEC, rt)
        game = as3build.compile_folder(os.path.join(src, "access_game"), paths.FFDEC, rt)
        mod = as3build.compile_folder(os.path.join(src, "access_mod"), paths.FFDEC, rt)
    except RuntimeError as e:
        return [f"compiling the tests: {e}"], ""
    with open(os.path.join(ROOT, "runtime", "uixl.abc"), "rb") as f:
        runtime = f.read()
    # 1. the runtime's logic: uixl.Hooks.call, State, Log
    logic = os.path.join(work, "runtime_logic.swf")
    with open(logic, "wb") as f:
        f.write(as3build.swf_with_abcs([("uixl", runtime), ("rtest", test)], MAIN))
    problems, n = play(logic)
    # 2. what UIXL writes into a file, played: accessors (uixl.Access), !add, a wrap
    base, patched, mod_abc = (os.path.join(work, x) for x in ("access.swf", "access_patched.swf", "modR.abc"))
    with open(base, "wb") as f:
        f.write(as3build.swf_with_abcs([("rgame", game)], "rgame.AccessMain"))
    with open(mod_abc, "wb") as f:
        f.write(mod)
    args = [paths.CLI, "patch", base, patched, "--mod", "modR", mod_abc]
    for h in ACCESS_HOOKS:
        args += ["--hook", h]
    r = subprocess.run(args, capture_output=True, text=True)
    if r.returncode or not os.path.isfile(patched):
        return problems + [f"uixl-cli patch on the access test: {r.stdout}{r.stderr}"], ""
    p2, n2 = play(patched)
    return problems + p2, f"{n + n2} cases in Ruffle"


if __name__ == "__main__":
    probs, note = run()
    print(note)
    for p in probs:
        print("FAIL " + p)
    sys.exit(1 if probs else 0)
