"""The two mods whose code the automatic tests hook into the game's files: tests/mods/modHookA and modHookB.

modHookA.abc and modHookB.abc were compiled by uixl-cli 1.1.1, which left entries of every runtime class in a mod: the
tests that use them also check that such mods still load. Compile them again only when their code has to change.

<mod>/src is the code, <mod>/uixl/hooks.yaml a UIXL file for it, and tests/mods/<mod>.abc the compiled code. The .abc
files are in git, so only a change to the code needs FFDec:

    python tests/hookmods.py        compiles both again
"""
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, ROOT)
from tools import as3build, paths  # noqa: E402

MODS = os.path.join(HERE, "mods")
A, B = "modHookA", "modHookB"
HASHES = os.path.join(MODS, "sources.sha256")


def src(mod: str) -> str:
    return os.path.join(MODS, mod, "src")


def abc(mod: str) -> str:
    return os.path.join(MODS, mod + ".abc")


def swf(mod: str) -> bytes:
    with open(abc(mod), "rb") as f:
        return as3build.swf_with_abcs([(mod, f.read())])


def make(mod: str, mods_dir: str) -> str:
    """the mod as a player has it: its YAML and .swf in <mods_dir>/<mod>; returns the .swf"""
    uixl = os.path.join(mods_dir, mod, "uixl")
    shutil.copytree(os.path.join(MODS, mod, "uixl"), uixl)
    out = os.path.join(uixl, mod[3:].lower() + ".swf")
    with open(out, "wb") as f:
        f.write(swf(mod))
    return out


def hashes() -> str:
    return "".join(f"{as3build.sources_hash(src(m))}  {m}\n" for m in (A, B))


def check() -> list[str]:
    """the .abc files belong to the sources"""
    with open(HASHES, encoding="utf-8") as f:
        return [] if f.read() == hashes() else ["tests/mods: the code changed; run python tests/hookmods.py (needs FFDec)"]


if __name__ == "__main__":
    for m in (A, B):
        with open(abc(m), "wb") as f:
            f.write(as3build.compile_mod(src(m), paths.FFDEC))
    with open(HASHES, "w", encoding="utf-8", newline="\n") as f:
        f.write(hashes())
    print("compiled", A, B)
