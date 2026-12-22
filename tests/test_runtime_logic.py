"""UIXL's runtime: up to date with its sources, and played outside the game in Ruffle (an external Flash player).

tests/runtime_logic/src is compiled like a mod (against runtime/src, which is left out of its ABC), put into a SWF
after runtime/uixl.abc (the order UIXL uses in a UI file) and played. A second SWF is patched by uixl-cli first: every
kind of hook, !add and uixl.Access at work. Each traces one line per case ("UIXLTEST ok|FAIL <case> | <details>"), then
"UIXLTEST END", and quits.

Scaleform is not Flash: what passes here still needs the game for anything that touches the game.
"""
import os
import subprocess
from concurrent.futures import ThreadPoolExecutor

from cli import cli, paths
from tools import as3build, build_runtime

HERE = os.path.dirname(os.path.abspath(__file__))
MAIN = "rtest.Main"
TIMEOUT = 30
ACCESS_HOOKS = [   # what uixl-cli patch puts into the access test
    "rgame.Target.ping=add:modR:rmod.AddMod.ping",
    "rgame.Target.boom=add:modR:rmod.AddMod.boom",
    "rgame.Target.work=wrap:modR:rmod.AddMod.wrapWork",
    "rgame.Kinds.get level=wrap:modR:rmod.AddMod.wrapLevel",          # a getter
    "rgame.Kinds.set level=before:modR:rmod.AddMod.beforeSetLevel",
    "rgame.Kinds.static twice=wrap:modR:rmod.AddMod.wrapTwice",
    "rgame.Kinds.constructor=after:modR:rmod.AddMod.afterKinds",
    "rgame.Kinds.set level write _level=filter:modR:rmod.AddMod.filterLevel",   # a place inside a method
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
        r = subprocess.run([paths.RUFFLE, "--no-gui", "--width", "640", "--height", "360", "--storage", "memory", swf],
                           capture_output=True, text=True, errors="replace", env=env, timeout=TIMEOUT)
        out = r.stdout + r.stderr
    except subprocess.TimeoutExpired as e:
        out = "".join(s if isinstance(s, str) else s.decode(errors="replace") for s in (e.stdout or "", e.stderr or ""))
        if "UIXLTEST END" not in out:
            return [f"{os.path.basename(swf)}: Ruffle did not finish in {TIMEOUT}s:\n" + out[-2000:]], 0
    lines = [l[l.index("UIXLTEST"):] for l in out.splitlines() if "UIXLTEST" in l]
    cases = [l for l in lines if l != "UIXLTEST END"]
    problems = [l[len("UIXLTEST FAIL "):] for l in cases if l.startswith("UIXLTEST FAIL")]
    if "UIXLTEST END" not in lines:
        problems.append(f"{os.path.basename(swf)}: the test did not reach its end:\n" + out[-2000:])
    return problems, len(cases)


def run() -> tuple[list[str], str]:
    problems = build_runtime.check()
    with open(build_runtime.ABC, "rb") as f:
        runtime = f.read()
    embedded = os.path.join(paths.WORK, "runtime.abc")
    cli("runtime", embedded)
    with open(embedded, "rb") as f:
        if f.read() != runtime:
            problems.append("the runtime in uixl-cli differs from runtime/uixl.abc (build the plugin again)")
    if not paths.RUFFLE or not os.path.isfile(paths.RUFFLE):
        return problems, "not played: Ruffle not found (RUFFLE in local_paths.json)"
    work = os.path.join(paths.WORK, "runtime_logic")
    os.makedirs(work, exist_ok=True)
    src = os.path.join(HERE, "runtime_logic")
    try:
        test = as3build.compile_mod(os.path.join(src, "src"), paths.FFDEC)
        game = as3build.compile_mod(os.path.join(src, "access_game"), paths.FFDEC)
        mod = as3build.compile_mod(os.path.join(src, "access_mod"), paths.FFDEC)
    except RuntimeError as e:
        return problems + [f"compiling the tests: {e}"], ""
    # 1. the runtime's logic: uixl.Hooks.call, State, Log
    logic = os.path.join(work, "runtime_logic.swf")
    with open(logic, "wb") as f:
        f.write(as3build.swf_with_abcs([("uixl", runtime), ("rtest", test)], MAIN))
    # 2. what UIXL writes into a file, played: accessors (uixl.Access), !add, a wrap
    base, patched, mod_abc = (os.path.join(work, x) for x in ("access.swf", "access_patched.swf", "modR.abc"))
    with open(base, "wb") as f:
        f.write(as3build.swf_with_abcs([("rgame", game)], "rgame.AccessMain"))
    with open(mod_abc, "wb") as f:
        f.write(mod)
    r = cli("patch", base, patched, "--mod", "modR", mod_abc, *(x for h in ACCESS_HOOKS for x in ("--hook", h)))
    if r.returncode:
        return problems + [f"uixl-cli patch on the access test: {r.stdout}{r.stderr}"], ""
    with ThreadPoolExecutor() as pool:
        played = list(pool.map(play, (logic, patched)))
    return problems + [x for p, _ in played for x in p], f"{sum(n for _, n in played)} cases in Ruffle"
