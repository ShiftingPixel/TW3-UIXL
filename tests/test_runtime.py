"""UIXL's runtime (plan phase 7): built from the current sources, embedded as built, and shaped as the trampolines
and mods expect it. Its behaviour in the game is checked by the game tests (phase 8)."""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
sys.path.insert(0, ROOT)
from tools import abcfile, build_runtime, paths  # noqa: E402

# class -> static functions and their parameter counts the rest of UIXL relies on
EXPECTED = {
    "uixl.Hooks": {"call": 4, "added": 3},
    "uixl.Access": {"get": 2, "set": 3, "call": 2},
    "uixl.State": {"of": 1},
    "uixl.Log": {"report": 2},
}


def run() -> tuple[list[str], str]:
    problems = build_runtime.check()
    out = os.path.join(paths.WORK, "runtime.abc")
    os.makedirs(paths.WORK, exist_ok=True)
    r = subprocess.run([paths.CLI, "runtime", out], capture_output=True, text=True)
    if r.returncode:
        return problems + [f"uixl-cli runtime: {r.stderr.strip()}"], ""
    with open(out, "rb") as f:
        embedded = f.read()
    with open(build_runtime.ABC, "rb") as f:
        stored = f.read()
    if embedded != stored:
        problems.append("the runtime in uixl-cli differs from runtime/uixl.abc (build the plugin again)")
    a = abcfile.parse(stored)
    for cls, functions in EXPECTED.items():
        try:
            k = a.class_index(cls)
        except KeyError:
            problems.append(f"{cls} missing")
            continue
        statics = {a.mn_name(t.name): t for t in a.classes[k].traits if t.kind == abcfile.METHOD}
        for name, params in functions.items():
            t = statics.get(name)
            if t is None:
                problems.append(f"{cls}.{name} missing")
            elif a.mn_full(t.name) != name or a.namespaces[a.multinames[t.name].ns][0] != abcfile.PACKAGE_NS:
                problems.append(f"{cls}.{name} is not public")
            elif len(a.methods[t.index].params) != params:
                problems.append(f"{cls}.{name} takes {len(a.methods[t.index].params)} parameters, expected {params}")
    return problems, r.stdout.strip()
