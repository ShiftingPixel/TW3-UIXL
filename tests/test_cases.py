"""What uixl-cli makes of the mods' UIXL files: order, $after, mods.settings, $if, $requires, every error and warning.

A case: <case>/Mods/<mod>/uixl/*.yaml, optionally <case>/mods.settings, <case>/swfs.txt (the .swf files to make
from tests/mods/<name>.abc: "<path below Mods> = <name>"), and <case>/expected.txt, the output uixl-cli must print.
With <case>/build.txt the case is also built against the game (uixl-cli build) and the report
(without its first line: time and date) is part of the output.

    python tests/test_cases.py [--update]     --update writes expected.txt from the current output (check the diff)
"""
import difflib
import os
import shutil
import sys

import hookmods
from cli import cli, paths, read, write

CASES = os.path.join(os.path.dirname(os.path.abspath(__file__)), "cases")
# the game's rules for mods.settings (from Smooth UI Remastered's mods_settings.py): the mod that loads first of
# modAlpha and modBeta
SETTINGS = [
    ("", "modAlpha", "without a file the names decide"),
    ("[modAlpha]\nEnabled=1\nPriority=5\n\n[modBeta]\nEnabled=1\nPriority=0\n", "modBeta", "the lowest Priority"),
    ("[modAlpha]\nEnabled=false\n", "modBeta", "Enabled=false disables"),
    ("[modBeta]\nEnabled=1\n", "modBeta", "a section without Priority loads before mods without one"),
    ("[modAlpha]\nPriority=0\n[modBeta]\nPriority=-1\n", "modAlpha", "a negative Priority is no priority"),
    ("[modBeta]\nPriority=0\n[modAlpha]\nPriority=5\n[modBeta]\nPriority=9\n", "modBeta", "a section twice: the first value counts"),
    ("[modAlpha]\nPriority=5\n[bad name]\n[modBeta]\nPriority=0\n", "modAlpha", "the game stops reading at a header with a space"),
    ("; a comment\n[modBeta]\nPriority=0\n", "modAlpha", "a line before the first header: the file is ignored"),
    ("[modBeta]\npriority=0\n[modAlpha]\nPriority=5\n", "modAlpha", "only Priority spelled so counts (then the names decide)"),
]


def cases() -> list[str]:
    return sorted(d for d in os.listdir(CASES) if os.path.isdir(os.path.join(CASES, d, "Mods")))


def make(case: str, work: str) -> str:
    """the case in the folder work, with its .swf files; returns its Mods folder"""
    shutil.rmtree(work, ignore_errors=True)
    shutil.copytree(os.path.join(CASES, case), work)
    for line in read(os.path.join(work, "swfs.txt")).splitlines():
        if line.strip() and not line.startswith("#"):
            path, name = (x.strip() for x in line.split("="))
            with open(os.path.join(work, "Mods", *path.split("/")), "wb") as f:
                f.write(hookmods.swf(name))
    return os.path.join(work, "Mods")


def output(case: str) -> str:
    work = os.path.join(paths.WORK, "cases", case)
    mods = make(case, work)
    settings = os.path.join(work, "mods.settings")
    more = ["--settings", settings] if os.path.isfile(settings) else []
    r = cli("mods", mods, *more)
    out = f"{r.stdout}exit {r.returncode}\n{r.stderr}"
    if os.path.isfile(os.path.join(work, "build.txt")):
        r = cli("build", "--mods", mods, "--out", os.path.join(work, "out"), "--force", *more)
        out += f"--- build: exit {r.returncode}\n" + read(os.path.join(work, "out", "uixl_report.txt")).partition("\n")[2]
    return out


def settings_rules() -> list[str]:
    work = os.path.join(paths.WORK, "cases_settings")
    mods, p = make("order", work), []
    for text, winner, why in SETTINGS:
        order = cli("mods", mods, "--settings", write(os.path.join(work, "mods.settings"), text) if text else "none").stdout
        if not order.startswith(f"order: {winner},"):
            p.append(f"mods.settings, {why}: {order.partition(chr(10))[0]}")
    return p


def run(update: bool = False) -> tuple[list[str], str]:
    p = settings_rules()
    for case in cases():
        got, path = output(case), os.path.join(CASES, case, "expected.txt")
        if update:
            write(path, got)
        elif got != read(path):
            diff = difflib.unified_diff(read(path).splitlines(), got.splitlines(), "expected", "got", lineterm="")
            p.append(f"{case}:\n" + "\n".join(list(diff)[2:]))
    return p, f"{len(cases())} cases, {len(SETTINGS)} rules for mods.settings"


if __name__ == "__main__":
    problems, note = run("--update" in sys.argv)
    print("\n".join(problems + [note]))
    sys.exit(1 if problems else 0)
