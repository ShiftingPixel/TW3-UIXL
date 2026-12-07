"""What UIXL relies on in the game, against tests/game_baseline.txt (the game version UIXL was last checked with).

After a game update this says what changed, sorted by what it means for UIXL (docs/contributing/
07-game-updates.md says what to do for each part):

  [game]           witcher3.exe's file version (not the patch number the game's menu shows); informational
  [witcherscript]  the game's functions uixl.ws wraps, as the game declares them; a wrap whose arguments no longer
                   match the game's is an error on its own (the game's scripts would not compile)
  [runtime]        the game's classes UIXL's runtime names (runtime/src: "red....", "scaleform...."), with their
                   members as uixl-cli show prints them
  [ui classes]     every class of the game's UI files: the hashes of its copies, in how many files, the first file

    python tests/test_game.py            compare; the new snapshot and a diff go to the work folder
    python tests/test_game.py --update   after checking a game update: make the current game the baseline
"""
import ctypes
import difflib
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, ROOT)
from tools import paths  # noqa: E402

BASELINE = os.path.join(HERE, "game_baseline.txt")


def cli(*args) -> str:
    r = subprocess.run([paths.CLI, *args, "--game", paths.GAME, "--mods", "none"], capture_output=True,
                       encoding="utf-8", errors="replace")
    return r.stdout


def exe_version() -> str:
    exe = os.path.join(paths.GAME, "bin", "x64_dx12", "witcher3.exe")
    try:
        size = ctypes.windll.version.GetFileVersionInfoSizeW(exe, None)
        buf = ctypes.create_string_buffer(size)
        ctypes.windll.version.GetFileVersionInfoW(exe, 0, size, buf)
        p, n = ctypes.c_void_p(), ctypes.c_uint()
        ctypes.windll.version.VerQueryValueW(buf, "\\", ctypes.byref(p), ctypes.byref(n))
        ms, ls = ctypes.cast(p, ctypes.POINTER(ctypes.c_uint32))[2:4]
        return f"{ms >> 16}.{ms & 0xFFFF}.{ls >> 16}.{ls & 0xFFFF}"
    except (OSError, AttributeError, ValueError):
        return "unknown"


def wraps(ws: str) -> list[tuple[str, str, str]]:
    """(class, function, its arguments) of every @wrapMethod in uixl.ws"""
    return re.findall(r"@wrapMethod\((\w+)\)\s*\n\s*(?:timer\s+)?function\s+(\w+)\s*\(([^)]*)\)", ws)


def arg_types(args: str) -> list[str]:
    return [a.split(":")[1].strip().lower() for a in args.split(",") if ":" in a]


def witcherscript(problems: list[str]) -> list[str]:
    root = os.path.join(paths.GAME, "content", "content0", "scripts")
    texts = []
    for d, _, files in os.walk(root):
        for n in files:
            if n.endswith(".ws"):
                with open(os.path.join(d, n), encoding="utf-8", errors="replace") as f:
                    texts.append(f.read())
    lines = []
    for cls, name, args in wraps(cli("uixl-ws")):
        decl = None
        for t in texts:
            m = re.search(r"\bclass\s+" + cls + r"\b", t)
            if m:
                d = re.search(r"((?:\w+\s+)*(?:event|function)\s+" + name + r"\s*\([^)]*\)[^{;\n]*)", t[m.start():])
                if d:
                    decl = " ".join(d.group(1).split())
                    break
        if decl is None:
            problems.append(f"uixl.ws wraps {cls}.{name}, which the game's scripts no longer have")
            lines.append(f"{cls}.{name}: (missing)")
            continue
        game_args = re.search(r"\(([^)]*)\)", decl).group(1)
        if arg_types(game_args) != arg_types(args):
            problems.append(f"uixl.ws wraps {cls}.{name}({args.strip()}), the game now declares {decl}")
        lines.append(f"{cls}.{name}: {decl}")
    return sorted(set(lines))


def runtime_classes() -> list[str]:
    names = set()
    for d, _, files in os.walk(os.path.join(ROOT, "runtime", "src")):
        for n in files:
            if n.endswith(".as"):
                with open(os.path.join(d, n), encoding="utf-8") as f:
                    names.update(m.replace("::", ".") for m in re.findall(r'"((?:red|scaleform)\.[\w.:]+)"', f.read()))
    return sorted(names)


def runtime(problems: list[str], classes: dict[str, list[str]]) -> list[str]:
    lines = []
    for cls in runtime_classes():
        if cls not in classes:
            problems.append(f"UIXL's runtime uses {cls}, which no UI file of the game defines any more")
            lines.append(f"{cls}: (missing)")
            continue
        hashes, _, file = classes[cls]
        show = cli("show", file, cls).splitlines()
        lines.append(f"{cls} ({len(hashes.split(','))} copies, members of {file}'s)")
        lines += ["  " + " ".join(l.split()) for l in show[2:] if l.strip()]
    return lines


def snapshot(problems: list[str]) -> str:
    classes = cli("game-classes").splitlines()
    problems += [f"a UI file of the game cannot be read: {l[2:]}" for l in classes if l.startswith("! ")]
    classes = [l for l in classes if not l.startswith("! ")]
    by_name = {l.split()[0]: l.split()[1:] for l in classes}
    out = ["# What UIXL relies on in the game (tests/test_game.py). Made from the game alone, no mods.", "",
           "[game]", f"witcher3.exe {exe_version()}", "", "[witcherscript]", *witcherscript(problems), "",
           "[runtime]", *runtime(problems, by_name), "", "[ui classes]", *classes]
    return "\n".join(out) + "\n"


def sections(text: str) -> dict[str, list[str]]:
    out, cur = {}, None
    for line in text.splitlines():
        if line.startswith("[") and line.endswith("]"):
            cur = line[1:-1]
            out[cur] = []
        elif cur and line.strip():
            out[cur].append(line)
    return out


WHAT = {
    "witcherscript": "change the wraps in plugin/src/script.cpp to the game's new declarations",
    "runtime": "update the places in runtime/src that use the changed classes",
}


def run(update: bool = False) -> tuple[list[str], str]:
    if not paths.GAME:
        return [], "skipped: no game"
    problems: list[str] = []
    now = snapshot(problems)
    work = os.path.join(paths.WORK, "game")
    os.makedirs(work, exist_ok=True)
    with open(os.path.join(work, "game_now.txt"), "w", encoding="utf-8") as f:
        f.write(now)
    if update or not os.path.isfile(BASELINE):
        with open(BASELINE, "w", encoding="utf-8", newline="\n") as f:
            f.write(now)
        return problems, "baseline written: " + os.path.relpath(BASELINE, ROOT)
    with open(BASELINE, encoding="utf-8") as f:
        old = f.read()
    if old == now and not problems:
        return [], "nothing UIXL relies on changed"
    diff = list(difflib.unified_diff(old.splitlines(), now.splitlines(), "game_baseline.txt", "game_now.txt", lineterm=""))
    with open(os.path.join(work, "game.diff"), "w", encoding="utf-8") as f:
        f.write("\n".join(diff) + "\n")
    a, b = sections(old), sections(now)
    for name, todo in WHAT.items():
        before, after = a.get(name, []), b.get(name, [])
        if before != after:
            detail = "; ".join(l.strip() for l in difflib.unified_diff(before, after, lineterm="", n=0)
                               if l[:1] in "+-" and not l.startswith(("+++", "---")))[:600]
            problems.append(f"[{name}] changed: {detail}. To do: {todo}")
    ob = {l.split()[0]: l for l in a.get("ui classes", [])}
    nb = {l.split()[0]: l for l in b.get("ui classes", [])}
    changed = sorted(k for k in set(ob) & set(nb) if ob[k] != nb[k])
    new, gone = sorted(set(nb) - set(ob)), sorted(set(ob) - set(nb))
    if changed or new or gone:
        listing = os.path.join(work, "ui_classes.txt")
        with open(listing, "w", encoding="utf-8") as f:
            for title, names in (("changed", changed), ("new", new), ("gone", gone)):
                if names:
                    f.write(f"{title}:\n" + "".join(f"  {n}\n" for n in names))
        problems.append(f"[ui classes] {len(changed)} changed, {len(new)} new, {len(gone)} gone. To do: "
                        "python tests/run_all.py --build --full must pass (UIXL reads and writes every UI file); "
                        f"copy the list for mod authors from {listing} into CHANGELOG.md. Players' mods are "
                        "checked by their hooks' fingerprints at the build")
    only_version = not problems
    problems.append(f"full diff: {os.path.join(work, 'game.diff')}; once everything is done: "
                    "python tests/test_game.py --update")
    if only_version:
        return problems, "nothing UIXL relies on changed, only the game's version"
    return problems, "the game changed"


if __name__ == "__main__":
    problems, summary = run("--update" in sys.argv)
    print(summary)
    print("\n".join(problems) or "ok")
    sys.exit(1 if problems else 0)
