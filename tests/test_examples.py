"""The example mods (examples/): built from their sources and checked together against the game; then one build of
all of them, and a second one after a hooked method's fingerprint was changed by hand: the report must warn."""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, ROOT)
from tools import paths  # noqa: E402


def run(full: bool = True) -> list:
    """full: also the fingerprint warning (two more builds)"""
    p = []
    r = subprocess.run([sys.executable, os.path.join(ROOT, "examples", "build_examples.py"), "--no-check"], capture_output=True,
                       text=True, errors="replace")
    if r.returncode:
        return ["examples: " + (r.stdout + r.stderr)[-1500:]]
    tmp = tempfile.mkdtemp()
    try:
        mods = os.path.join(tmp, "Mods")
        for m in os.listdir(os.path.join(ROOT, "examples")):
            if m.startswith("mod"):
                shutil.copytree(os.path.join(ROOT, "examples", m), os.path.join(mods, m), ignore=shutil.ignore_patterns("src"))
        out = os.path.join(tmp, "out")
        build = [paths.CLI, "build", "--mods", mods, "--out", out, "--settings", "none", "--force"]
        r = subprocess.run(build, capture_output=True, text=True, errors="replace")
        fp = os.path.join(out, "uixl.fingerprints")
        if r.returncode or not os.path.isfile(fp) or "CONFLICTS: 0" not in r.stdout or "ERRORS: 0" not in r.stdout:
            return ["build of the examples: " + (r.stdout + r.stderr)[-800:]]
        if not full:
            return p
        lines = open(fp, encoding="utf-8").read().splitlines()
        hud = [l for l in lines if l.startswith("hud red.game.witcher3.hud.Hud.configUI ")]
        if not hud:
            return ["fingerprints: no line for hud Hud.configUI"]
        changed = [(l.rsplit(" ", 1)[0] + " 0000000000000000") if l in hud else l for l in lines]
        open(fp, "w", encoding="utf-8").write("\n".join(changed) + "\n")
        r = subprocess.run(build, capture_output=True, text=True, errors="replace")
        report = open(os.path.join(out, "uixl_report.txt"), encoding="utf-8", errors="replace").read()
        if "red.game.witcher3.hud.Hud.configUI has changed since the last build" not in report:
            p.append("fingerprints: no warning after a changed fingerprint")
        elif not any("has changed since the last build" in l and "modUIXLExampleKeys" in l for l in report.splitlines()):
            p.append("fingerprints: the warning does not name the mods that hook the method: " +
                     " | ".join(l for l in report.splitlines() if "has changed" in l))
        r = subprocess.run(build, capture_output=True, text=True, errors="replace")
        report = open(os.path.join(out, "uixl_report.txt"), encoding="utf-8", errors="replace").read()
        if "has changed since the last build" in report:
            p.append("fingerprints: the warning comes again although nothing changed")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    return p
