r"""UIXL's tests. Each file test_<group>.py says what it covers.

    python tests/run_all.py                 the quick run after a change
    python tests/run_all.py --full          everything (before a release, after a game update)
    python tests/run_all.py hooks cases     only these groups
    python tests/run_all.py --build ...     builds the plugin and the CLI first (plugin/build.bat); a failed build or a
                                            warning stops the run, so no test runs against an old binary

The groups run side by side, each in its own work folder. Without FFDec or Ruffle the parts that need them are skipped,
which their line says.
"""
import os
import re
import struct
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor

import test_author
import test_browse
import test_build
import test_cases
import test_examples
import test_fuzz
import test_game
import test_graphics
import test_hooks
import test_redswf
import test_runtime_logic
import test_textures
import test_yaml
from cli import cli, paths


def version() -> tuple[list[str], str]:
    """uixl-cli, and the version resource of both files, have the version of plugin/src/version.hpp"""
    with open(os.path.join(paths.ROOT, "plugin", "src", "version.hpp"), encoding="utf-8-sig") as f:
        want = re.search(r'#define UIXL_VERSION "([^"]+)"', f.read()).group(1)
    out = cli("version").stdout.strip()
    p = [] if out == f"UIXL {want}" else [f"uixl-cli version says {out!r}, version.hpp says {want}"]
    for path in (paths.CLI, paths.DLL):
        if not os.path.isfile(path):   # build.bat cli: no plugin
            return p, f"{want}, no UIXL.dll (built without the TW3SE SDK)"
        with open(path, "rb") as f:
            data = f.read()
        at = data.find(struct.pack("<I", 0xFEEF04BD))   # VS_FIXEDFILEINFO
        ms, ls = struct.unpack_from("<II", data, at + 8) if at >= 0 else (0, 0)
        got = f"{ms >> 16}.{ms & 0xFFFF}.{ls >> 16}"
        if got != want.split("-")[0]:   # the resource has only the numbers ("1.0.1" for "1.0.1-dev")
            p.append(f"{os.path.basename(path)}: version resource {got}, version.hpp says {want}")
    return p, want


QUICK = {"version": version, "yaml": test_yaml.run, "cases": test_cases.run, "runtime": test_runtime_logic.run, "hooks": test_hooks.run,
         "build": test_build.run, "graphics": test_graphics.run}
FULL = {"roundtrip": test_redswf.run, "browse": test_browse.run, "textures": test_textures.run, "author": test_author.run,
        "examples": test_examples.run, "fuzz": test_fuzz.run, "game": test_game.run}
NEED_FFDEC = {"runtime", "graphics", "author", "examples"}


def group(name: str, run) -> tuple[str, list[str], str, float]:
    if name in NEED_FFDEC and not (paths.FFDEC and os.path.isfile(paths.FFDEC)):
        return name, [], "skipped: FFDec not found", 0
    t = time.time()
    try:
        problems, note = run()
    except Exception as e:   # the other groups' results still count
        problems, note = [f"the test itself failed: {type(e).__name__}: {e}"], ""
    return name, problems, note, time.time() - t


def main() -> int:
    names, flags = [a for a in sys.argv[1:] if a[:2] != "--"], [a for a in sys.argv[1:] if a[:2] == "--"]
    every = {**QUICK, **FULL}
    if set(names) - set(every) or set(flags) - {"--full", "--build"}:
        print("groups:", ", ".join(every), "\noptions: --full, --build")
        return 2
    if "--build" in flags:
        r = subprocess.run(["cmd", "/c", os.path.join(paths.ROOT, "plugin", "build.bat")], capture_output=True, text=True)
        if r.returncode or re.search("warning|error", r.stdout + r.stderr, re.I):
            print("FAIL build\n" + r.stdout + r.stderr)
            return 1
    if not os.path.isfile(paths.CLI) or not paths.GAME:
        print("the game was not found (tools/paths.py)" if os.path.isfile(paths.CLI) else f"missing {paths.CLI}; run with --build")
        return 1
    chosen = names or (every if "--full" in flags else QUICK)
    t, failed = time.time(), []
    with ThreadPoolExecutor(max_workers=len(every)) as pool:
        for name, problems, note, took in pool.map(lambda n: group(n, every[n]), chosen):
            print(f"{'FAIL' if problems else 'ok  '} {name}  ({note})  [{took:.1f}s]")
            for p in problems:
                print("     " + p.replace("\n", "\n     "))
            failed += [name] if problems else []
    print(f"\n{'failed: ' + ', '.join(failed) if failed else 'all green'} ({time.time() - t:.0f}s)")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
