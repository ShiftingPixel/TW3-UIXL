"""Loading the mods' UIXL files (plan phase 9): uixl-cli mods on each folder of tests/cases.

A case: <case>/Mods/<mod>/uixl/*.yaml, optionally <case>/mods.settings, <case>/swfs.txt (the .swf files to make
from tests/game/<name>.abc: "<path below Mods> = <name>"), and <case>/expected.txt, the output uixl-cli must print.
With <case>/build.txt the case is also built against the game (uixl-cli build, plan phases 10, 11) and the report
(without its first line: time and date) is part of the output.
The case is copied to the work folder with its .swf files made there (no binaries in git).

    python tests/test_cases.py [--update]     --update writes expected.txt from the current output (check the diff)
"""
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, ROOT)
from tools import as3build, paths  # noqa: E402

CASES = os.path.join(HERE, "cases")


def cases() -> list[str]:
    return sorted(d for d in os.listdir(CASES) if os.path.isdir(os.path.join(CASES, d, "Mods")))


def output(case: str) -> str:
    work = os.path.join(paths.WORK, "cases", case)
    shutil.rmtree(work, ignore_errors=True)
    shutil.copytree(os.path.join(CASES, case), work)
    lst = os.path.join(work, "swfs.txt")
    if os.path.isfile(lst):
        for line in open(lst, encoding="utf-8"):
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            path, name = (x.strip() for x in line.split("="))
            with open(os.path.join(HERE, "game", name + ".abc"), "rb") as f:
                abc = f.read()
            with open(os.path.join(work, "Mods", *path.split("/")), "wb") as f:
                f.write(as3build.swf_with_abcs([(name, abc)]))
    args = [paths.CLI, "mods", os.path.join(work, "Mods")]
    if os.path.isfile(os.path.join(work, "mods.settings")):
        args += ["--settings", os.path.join(work, "mods.settings")]
    r = subprocess.run(args, capture_output=True, text=True)
    out = r.stdout + f"exit {r.returncode}\n" + r.stderr
    if os.path.isfile(os.path.join(work, "build.txt")):
        args = [paths.CLI, "build", "--mods", os.path.join(work, "Mods"), "--out", os.path.join(work, "out"), "--force"]
        if os.path.isfile(os.path.join(work, "mods.settings")):
            args += ["--settings", os.path.join(work, "mods.settings")]
        r = subprocess.run(args, capture_output=True, text=True)
        with open(os.path.join(work, "out", "uixl_report.txt"), encoding="utf-8") as f:
            report = f.read().split("\n", 1)[1]
        out += f"--- build: exit {r.returncode}\n" + report
    return out


def run(update: bool = False) -> list[str]:
    problems = []
    for case in cases():
        got = output(case)
        exp = os.path.join(CASES, case, "expected.txt")
        if update:
            with open(exp, "w", encoding="utf-8", newline="\n") as f:
                f.write(got)
            continue
        want = open(exp, encoding="utf-8").read() if os.path.isfile(exp) else "(no expected.txt)"
        if got != want:
            import difflib
            diff = difflib.unified_diff(want.splitlines(), got.splitlines(), "expected", "got", lineterm="")
            problems.append(f"{case}:\n" + "\n".join(list(diff)[2:]))
    return problems


if __name__ == "__main__":
    probs = run("--update" in sys.argv)
    for p in probs:
        print("FAIL " + p)
    print(f"{len(cases())} cases" + (", expected.txt written" if "--update" in sys.argv else ""))
    sys.exit(1 if probs else 0)
