r"""The example mods and the Gwent test mods as MO2 mods, into the MO2 instance given (only while the game is not
running). FFDec runs only for sources that changed.

    py tests\game_t5\build_t5.py "<MO2-W3A>"

MO2 mods written: "UIXL Example <Name>" (each mods\<mod>\ with uixl\ and, for Script, content\scripts\local\),
"UIXL T5 Gwint", "UIXL T5 Gwint Script".
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, ROOT)
from tools import as3build, paths  # noqa: E402

EXAMPLES = os.path.join(ROOT, "examples")


def game_running() -> bool:
    r = subprocess.run(["tasklist", "/FI", "IMAGENAME eq witcher3.exe"], capture_output=True, text=True, errors="replace")
    return "witcher3.exe" in r.stdout.lower()


def main() -> int:
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    mo2 = sys.argv[1]
    if game_running():
        print("the game is running: nothing written")
        return 1
    r = subprocess.run([sys.executable, os.path.join(EXAMPLES, "build_examples.py")], text=True)
    if r.returncode:
        return 1
    with open(os.path.join(ROOT, "plugin", "src", "version.hpp"), encoding="utf-8-sig") as f:
        version = next(l.split('"')[1] for l in f if "#define UIXL_VERSION " in l)

    for mod in sorted(m for m in os.listdir(EXAMPLES) if m.startswith("modUIXLExample")):
        name = "UIXL Example " + mod[len("modUIXLExample"):]
        dest = os.path.join(mo2, "mods", name)
        shutil.rmtree(dest, ignore_errors=True)
        shutil.copytree(os.path.join(EXAMPLES, mod), os.path.join(dest, "mods", mod), ignore=shutil.ignore_patterns("src"))
        with open(os.path.join(dest, "meta.ini"), "w", encoding="utf-8") as f:
            f.write(f"[General]\ngameName=witcher3\nmodid=0\nversion={version}\n")
        print("wrote", dest)

    # Gwent: a hook in the match (modUIXLT5Gwint) and the script side of effects of mods (modUIXLT5GwintScript)
    gw = os.path.join(HERE, "modUIXLT5Gwint")
    swf = os.path.join(gw, "uixl", "gwint.swf")
    key = as3build.sources_hash(os.path.join(gw, "src")) + as3build.sources_hash(os.path.join(ROOT, "runtime", "src"))
    fresh = not (os.path.isfile(swf) and os.path.isfile(swf + ".hash") and open(swf + ".hash").read() == key)
    r = subprocess.CompletedProcess([], 0) if not fresh else subprocess.run([paths.CLI, "compile", os.path.join(gw, "src"), os.path.join(gw, "uixl", "gwint.swf"),
                        "--ffdec", paths.FFDEC], capture_output=True, text=True)
    if r.returncode:
        print(r.stdout + r.stderr)
        return 1
    if fresh:
        with open(swf + ".hash", "w") as f:
            f.write(key)
    for mod, name in (("modUIXLT5Gwint", "UIXL T5 Gwint"), ("modUIXLT5GwintScript", "UIXL T5 Gwint Script")):
        dest = os.path.join(mo2, "mods", name)
        shutil.rmtree(dest, ignore_errors=True)
        shutil.copytree(os.path.join(HERE, mod), os.path.join(dest, "mods", mod), ignore=shutil.ignore_patterns("src"))
        with open(os.path.join(dest, "meta.ini"), "w", encoding="utf-8") as f:
            f.write(f"[General]\ngameName=witcher3\nmodid=0\nversion={version}\n")
        print("wrote", dest)
    if not fresh:
        return 0   # unchanged since its last check
    check = tempfile.mkdtemp()
    try:
        shutil.copytree(os.path.join(mo2, "mods", "UIXL T5 Gwint", "mods"), os.path.join(check, "Mods"))
        r = subprocess.run([paths.CLI, "check", os.path.join(check, "Mods", "modUIXLT5Gwint")], capture_output=True,
                           text=True, errors="replace")
        print("check modUIXLT5Gwint:", "OK" if r.returncode == 0 else "FAILED\n" + r.stdout[-2000:])
        if r.returncode:
            return 1
    finally:
        shutil.rmtree(check, ignore_errors=True)

    return 0


if __name__ == "__main__":
    sys.exit(main())
