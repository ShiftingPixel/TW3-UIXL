r"""All UIXL tests in one run.

    python tests/run_all.py            the quick run after a change: hooks, runtime, cases, build, graphics, examples
    python tests/run_all.py --full     also roundtrip, browse, author, textures, fuzz (before a release, after a game
                                       update); FFDec compiles are cached by the sources' hash in both
    python tests/run_all.py --build    builds the plugin and the CLI first (plugin/build.bat)

Steps:
  1. build     (with --build) plugin/build.bat; a failed build stops the run, so no test runs against an old binary
  2. version   uixl-cli reports the version from plugin/src/version.hpp
  3. yaml      the C++ reader against PyYAML, every YAML file of the tests (test_yaml.py)
  4. roundtrip-redswf, roundtrip-swf, roundtrip-abc, pack-redswf   container, SWF, tags and ABC against every
               file of the game; roundtrip-abc-files: ABC compiled by FFDec (test_redswf.py)
  5. browse    list, classes, show, search, where on the game's files (test_browse.py)
  6. runtime   runtime/uixl.abc built from the current sources, embedded, with the expected API (test_runtime.py)
  7. runtime-logic  uixl.Hooks, State, Log played in Ruffle: chain order, error cases (test_runtime_logic.py);
               skipped without Ruffle or FFDec
  8. hooks     trampolines, blocks, error cases, FFDec check (test_hooks.py)
  9. cases     loading the mods' YAML and .swf: order, $after, mods.settings, $if, $requires, errors (test_cases.py)
 10. build     the build at game start: output, stamp, base from a mod, "*", no hooks (test_build.py)
 11. author    uixl-cli compile, new, check, schema (test_author.py); skipped without FFDec
 12. graphics  a mod's shapes, bitmap, text, sprite and SymbolClass in a file, played in Ruffle (test_graphics.py)
 13. textures  list, export, replace with DDS or PNG, errors, two mods, build (test_textures.py)
 14. fuzz      damaged .redswf, SWF, ABC, YAML, bundles: no crash, no hang, a message (test_fuzz.py)
 15. game      what UIXL relies on in the game against tests/game_baseline.txt (test_game.py)

Steps 4 to 11 run side by side in groups (each writes its own work folder); the results print in this order.
"""
import os
import re
import struct
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, ROOT)
sys.path.insert(0, HERE)

from tools import paths  # noqa: E402
import test_author  # noqa: E402
import test_browse  # noqa: E402
import test_build  # noqa: E402
import test_cases  # noqa: E402
import test_fuzz  # noqa: E402
import test_game  # noqa: E402
import test_graphics  # noqa: E402
import test_hooks  # noqa: E402
import test_redswf  # noqa: E402
import test_runtime  # noqa: E402
import test_runtime_logic  # noqa: E402
import test_textures  # noqa: E402
import test_yaml  # noqa: E402

results: list[tuple[str, list[str]]] = []
_last = [time.time()]


def show(name: str, problems: list[str], note: str, took: float | None) -> None:
    results.append((name, problems))
    print(f"{'ok  ' if not problems else 'FAIL'} {name}" + (f"  ({note})" if note else "") +
          (f"  [{took:.1f}s]" if took is not None else ""))
    for p in problems:
        print("     " + p.replace("\n", "\n     "))


def step(name: str, problems: list[str], note: str = "") -> None:
    now = time.time()
    took, _last[0] = now - _last[0], now
    show(name, problems, note, took)


def build() -> None:
    r = subprocess.run(["cmd", "/c", os.path.join(ROOT, "plugin", "build.bat")], cwd=os.path.join(ROOT, "plugin"), capture_output=True, text=True)
    out = (r.stdout + r.stderr).strip()
    problems = [] if r.returncode == 0 else [out or "build.bat failed"]
    if r.returncode == 0 and ("warning" in out.lower() or "error" in out.lower()):
        problems.append("the build printed warnings:\n" + out)
    step("build", problems)
    if r.returncode != 0:
        sys.exit(1)


def version() -> None:
    with open(os.path.join(ROOT, "plugin", "src", "version.hpp"), encoding="utf-8-sig") as f:
        want = re.search(r'#define UIXL_VERSION "([^"]+)"', f.read()).group(1)
    out = subprocess.run([paths.CLI, "version"], capture_output=True, text=True).stdout.strip()
    p = [] if out == f"UIXL {want}" else [f"uixl-cli version says {out!r}, version.hpp says {want}"]
    # the version resource (Windows: Properties > Details): VS_FIXEDFILEINFO starts with the signature 0xFEEF04BD
    note = want
    for exe in ("UIXL.dll", "uixl-cli.exe"):
        if exe == "UIXL.dll" and not os.path.isfile(paths.DLL):
            note += ", no UIXL.dll (built without the TW3SE SDK)"   # build.bat cli: the tests need only the CLI
            continue
        with open(os.path.join(ROOT, "plugin", "out", exe), "rb") as f:
            data = f.read()
        at = data.find(struct.pack("<I", 0xFEEF04BD))
        if at < 0:
            p.append(f"{exe}: no version resource")
            continue
        ms, ls = struct.unpack_from("<II", data, at + 8)
        got = f"{ms >> 16}.{ms & 0xFFFF}.{ls >> 16}"
        if got != want.split("-")[0]:   # the resource has only the numbers ("1.0.1" for "1.0.1-dev")
            p.append(f"{exe}: version resource {got}, version.hpp says {want}")
    step("version", p, note)


def g_roundtrip():
    problems, summary = test_redswf.roundtrip()
    abc_problems = [p for p in problems if "ABC:" in p or "ABC " in p or "pool" in p or "class " in p]
    tag_problems = [p for p in problems if p not in abc_problems and ("tags" in p or "DoABC" in p or "symbol" in p)]
    rest = [p for p in problems if p not in abc_problems and p not in tag_problems]
    out = [("roundtrip-redswf", rest, summary[1] if len(summary) > 1 else ""),
           ("roundtrip-swf", tag_problems, summary[2] if len(summary) > 2 else ""),
           ("roundtrip-abc", abc_problems, summary[3] if len(summary) > 3 else ""),
           ("roundtrip-abc-files", *test_redswf.loose_abc())]
    if paths.GAME:
        out.append(("pack-redswf", *test_redswf.pack(test_redswf.extract_sample())))
    return out


def g_browse():
    return [("browse", test_browse.run(), "list, classes, show, search, where")]


def g_runtime():
    return [("runtime", *test_runtime.run()), ("runtime-logic", *test_runtime_logic.run())]


def g_hooks():
    return [("hooks", test_hooks.run(), "patch hud.redswf with the mods of tests/mods; error cases; FFDec")]


def g_cases_build():
    out = [("cases", test_cases.run(), f"{len(test_cases.cases())} cases in tests/cases")]
    if paths.GAME:   # uses the work folder of the case "order": after the cases
        out.append(("build", test_build.run(), "uixl-cli build: output, stamp, base, \"*\", no hooks"))
    return out


def g_graphics():
    return [("graphics", *test_graphics.run())]


def g_textures():
    return [("textures", *test_textures.run())]


def g_fuzz():
    return [("fuzz", *test_fuzz.run())]


def g_examples():
    import test_examples
    return [("examples", test_examples.run("--full" in sys.argv), "the example mods built and checked against the game")]


def g_game():
    return [("game", *test_game.run())]


def g_author():
    return [("author", *test_author.run())]


def timed(fn):
    t = time.time()
    out = fn()
    return out, time.time() - t


def main() -> int:
    if "--build" in sys.argv:
        build()
    if not os.path.isfile(paths.CLI):
        print(f"missing {paths.CLI}; run with --build")
        return 1
    version()
    diffs = test_yaml.run()
    step("yaml", diffs, f"{len(test_yaml.files())} files")
    full = "--full" in sys.argv
    if paths.GAME and full:
        test_redswf.extract_sample()   # once, before the groups that read it run side by side
    groups = [g_runtime, g_hooks, g_cases_build, g_graphics]
    if paths.GAME and paths.FFDEC:
        groups.append(g_examples)
    if full:
        groups = [g_roundtrip, g_browse] + groups + ([g_author, g_textures, g_fuzz, g_game] if paths.GAME else [])
    t0 = time.time()
    with ThreadPoolExecutor(max_workers=len(groups)) as pool:
        done = list(pool.map(timed, groups))
    for out, secs in done:
        for k, (name, problems, note) in enumerate(out):
            show(name, problems, note, secs if k == 0 else None)
    print(f"(groups side by side: {time.time() - t0:.1f}s; [s] is each group's own time)")
    failed = [n for n, p in results if p]
    print("\nall green" if not failed else "\nfailed: " + ", ".join(failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
