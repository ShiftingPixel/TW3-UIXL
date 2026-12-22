"""The example mods (examples/): built from their sources and together against the game. Then a hooked method that has
changed since the last build (its fingerprint edited by hand) must give one warning that names the mods."""
import os
import shutil
import subprocess
import sys

from cli import cli, missing, paths, read, write

EXAMPLES = os.path.join(paths.ROOT, "examples")
METHOD = "red.game.witcher3.hud.Hud.configUI"


def run() -> tuple[list[str], str]:
    r = subprocess.run([sys.executable, os.path.join(EXAMPLES, "build_examples.py"), "--no-check"], capture_output=True, text=True, errors="replace")
    if r.returncode:
        return missing("build_examples.py", r), ""
    work = os.path.join(paths.WORK, "examples")
    shutil.rmtree(work, ignore_errors=True)
    mods, out = os.path.join(work, "Mods"), os.path.join(work, "out")
    shutil.copytree(EXAMPLES, mods, ignore=shutil.ignore_patterns("src", "*.py", "__pycache__"))

    def build():
        return cli("build", "--mods", mods, "--out", out, "--settings", "none", "--force")
    p = missing("the examples together", build(), "CONFLICTS: 0", "ERRORS: 0")
    fingerprints = os.path.join(out, "uixl.fingerprints")
    lines = [l.rsplit(" ", 1)[0] + " 0000000000000000" if l.startswith(f"hud {METHOD} ") else l for l in read(fingerprints).splitlines()]
    write(fingerprints, "\n".join(lines) + "\n")
    changed = f"{METHOD} has changed since the last build"
    warning = next((l for l in build().stdout.splitlines() if changed in l), "")
    if "modUIXLExampleKeys" not in warning:
        p.append(f"a changed method: no warning that names the mods that hook it: {warning!r}")
    if changed in build().stdout:
        p.append("a changed method: the warning comes again although nothing changed")
    return p, f"{len(os.listdir(mods))} mods, the warning for a changed method"
