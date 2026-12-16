"""The build at game start: uixl-cli build on test mods, the game from tools/paths.py.

Checks: the hooked file is in the output bundle and reads back with the runtime and the mods' code (read through
uixl-cli itself, as a mod folder of its own); a second build without changes keeps the output (and is fast); a
changed YAML rebuilds; "*" goes into every file that defines the class; a mod's whole copy of the file is the base;
with no hooks left the output has no content.
"""
import ctypes
import os
import shutil
import stat
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, ROOT)
sys.path.insert(0, HERE)
from tools import paths  # noqa: E402
import test_cases  # noqa: E402
import test_redswf  # noqa: E402



def wrapped_in_game(ws: str) -> list[str]:
    """every @wrapMethod(Class) function Name of uixl.ws: the game's scripts have the class, with Name in its file"""
    import re
    root = os.path.join(paths.GAME, "content", "content0", "scripts")
    if not os.path.isdir(root):
        return []
    texts = {}
    for d, _, files in os.walk(root):
        for n in files:
            if n.endswith(".ws"):
                texts[os.path.join(d, n)] = open(os.path.join(d, n), encoding="utf-8", errors="replace").read()
    p = []
    for cls, name in re.findall(r"@wrapMethod\((\w+)\)\s*\n\s*(?:timer\s+)?function\s+(\w+)", ws):
        hit = [t for t in texts.values() if re.search(r"\bclass\s+" + cls + r"\b", t)]
        if not hit:
            p.append(f"uixl.ws wraps {cls}.{name}: the game has no class {cls}")
        elif not any(re.search(r"(event|function)\s+" + name + r"\s*\(", t) for t in hit):
            p.append(f"uixl.ws wraps {cls}.{name}: not in the file of class {cls}")
    return p


def locked(path: str):
    """the file open so that others can read it, but neither write nor replace it; closed with CloseHandle"""
    k = ctypes.WinDLL("kernel32", use_last_error=True)
    k.CreateFileW.restype = ctypes.c_void_p
    h = k.CreateFileW(path, 0x80000000, 1, None, 3, 0, None)   # GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING
    if h in (None, ctypes.c_void_p(-1).value):
        raise ctypes.WinError(ctypes.get_last_error())
    return lambda: k.CloseHandle(ctypes.c_void_p(h))


def cpu_seconds(p: subprocess.Popen) -> float:
    """the processor time an ended process used: unlike the time on the clock, it does not grow with the other tests
    that run at the same time"""
    times = [ctypes.c_ulonglong() for _ in range(4)]   # created, ended, kernel, user; in units of 100 ns
    if not ctypes.windll.kernel32.GetProcessTimes(ctypes.c_void_p(int(p._handle)), *map(ctypes.byref, times)):
        raise ctypes.WinError()
    return (times[2].value + times[3].value) / 1e7


def build(mods: str, out: str, force: bool = False, settings: str = "", modio: str = "") -> tuple[subprocess.CompletedProcess, float]:
    args = [paths.CLI, "build", "--mods", mods, "--out", out] + (["--force"] if force else [])
    args += ["--settings", settings] if settings else []
    args += ["--modio", modio or os.path.join(paths.WORK, "build", "no-modio")]
    p = subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    out_text, err_text = p.communicate()
    return subprocess.CompletedProcess(args, p.returncode, out_text, err_text), cpu_seconds(p)


def classes_from_output(out: str, file: str = "hud") -> str:
    """the classes of a file of the output, read as the game would (the output as the only mod)"""
    check = os.path.join(paths.WORK, "build", "check")
    shutil.rmtree(check, ignore_errors=True)
    shutil.copytree(os.path.join(out, "content"), os.path.join(check, "modOutput", "content"))
    r = subprocess.run([paths.CLI, "classes", file, "--mods", check], capture_output=True, text=True)
    return r.stdout + r.stderr


def run() -> list[str]:
    if not paths.GAME:
        return ["the game was not found"]
    p: list[str] = []
    work = os.path.join(paths.WORK, "build")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    test_cases.output("order")   # makes the case with its .swf files in the work folder
    mods = os.path.join(work, "Mods")
    shutil.copytree(os.path.join(paths.WORK, "cases", "order", "Mods"), mods)
    out = os.path.join(work, "out")

    r, _ = build(mods, out)
    if r.returncode or "files written: 1" not in r.stdout or "(base: the game)" not in r.stdout:
        return [f"build failed: {r.stdout}{r.stderr}"]
    c = classes_from_output(out)
    for want in ("from modOutput", "uixl.Hooks", "mods.hooka.HookA", "mods.hookb.HookB", "red.game.witcher3.hud.Hud "):
        if want not in c:
            p.append(f"the output's hud.redswf lacks {want!r}")
    for f in ("uixl.stamp", "uixl_report.txt", os.path.join("content", "blob0.bundle"), os.path.join("content", "metadata.store")):
        if not os.path.isfile(os.path.join(out, f)):
            p.append(f"the output lacks {f}")

    r, secs = build(mods, out)
    if "nothing changed" not in r.stdout:
        p.append(f"a second build without changes did not keep the output: {r.stdout.strip()[:300]}")
    elif secs > 1:
        p.append(f"a build without changes used {secs:.2f}s of processor time (goal: under 1s)")

    # a file of the output is gone: built again, though the inputs are the same
    os.remove(os.path.join(out, "content", "blob0.bundle"))
    r, _ = build(mods, out)
    if "nothing changed" in r.stdout or not os.path.isfile(os.path.join(out, "content", "blob0.bundle")):
        p.append("a missing file of the output was not built again")
    r, _ = build(mods, out)
    if "nothing changed" not in r.stdout:
        p.append("after a missing file was built again, the next build did not keep the output")
    # a locked file of the output: nothing is replaced, not even the files that could be
    content = os.path.join(out, "content")
    old = {n: os.stat(os.path.join(content, n)).st_mtime_ns for n in ("blob0.bundle", "metadata.store")}
    free = locked(os.path.join(content, "metadata.store"))
    r = build(mods, out, force=True)[0]
    free()
    if r.returncode == 0 or "Nothing was changed" not in (r.stdout + r.stderr):
        p.append(f"a locked file of the output is no error: {(r.stdout + r.stderr)[-300:]}")
    if old != {n: os.stat(os.path.join(content, n)).st_mtime_ns for n in old}:
        p.append("a locked file left a mix of old and new files")
    # a read-only file is replaced
    os.chmod(os.path.join(content, "blob0.bundle"), stat.S_IREAD)
    r = build(mods, out, force=True)[0]
    if r.returncode != 0 or old["blob0.bundle"] == os.stat(os.path.join(content, "blob0.bundle")).st_mtime_ns:
        p.append(f"a read-only file of the output was not replaced: {(r.stdout + r.stderr)[-300:]}")
    # a locked report does not hold back the output, but the next start builds again
    free = locked(os.path.join(out, "uixl_report.txt"))
    r = build(mods, out, force=True)[0]
    free()
    if r.returncode != 0 or "cannot write 1 file" not in (r.stdout + r.stderr) or os.path.exists(os.path.join(out, "uixl.stamp")):
        p.append(f"a locked report: {(r.stdout + r.stderr)[-300:]}")
    build(mods, out, force=True)[0]
    # an output folder that cannot be made (a file is in its way): an error, with and without hooks
    blocked = os.path.join(work, "blocked")
    with open(blocked, "w") as f:
        f.write("x")
    none = os.path.join(work, "NoMods")
    os.makedirs(none)
    for m in (mods, none):
        r, _ = build(m, os.path.join(blocked, "mod00000_UIXL"))
        if r.returncode == 0 or "cannot write" not in r.stdout:
            p.append(f"an output that cannot be written is no error: {r.stdout[-300:]}")

    # ItemXL's output, rewritten at each of its builds, does not make UIXL build again
    ix = os.path.join(mods, "mod00000_ItemXL", "content")
    os.makedirs(ix)
    with open(os.path.join(ix, "blob0.bundle"), "wb") as f:
        f.write(b"x")
    r, _ = build(mods, out)
    if "nothing changed" not in r.stdout:
        p.append("a new mod00000_ItemXL bundle made UIXL build again")

    yaml = os.path.join(mods, "modBeta", "uixl", "hooks.yaml")
    os.utime(yaml, (time.time() + 5, time.time() + 5))
    r, _ = build(mods, out)
    if "nothing changed" in r.stdout or "files written: 1" not in r.stdout:
        p.append("a changed YAML did not rebuild")

    # a mod with its own copy of hud.redswf: that copy is the base
    whole = os.path.join(work, "loose", *r"gameplay\gui_new\swf\hud\hud.redswf".split("\\"))
    os.makedirs(os.path.dirname(whole))
    shutil.copy(test_redswf.extract_sample(), whole)
    subprocess.run([paths.CLI, "pack-content", os.path.join(work, "loose"), os.path.join(mods, "modAWholeHud", "content")],
                   capture_output=True, check=True)
    r, _ = build(mods, out)
    if "(base: modAWholeHud)" not in r.stdout:
        p.append("a mod's own hud.redswf is not the base: " + r.stdout[-400:])
    if "changed this method" in r.stdout:
        p.append("a whole-file mod with the game's own hud.redswf counts as changed")
    # that mod listed in mods.settings, UIXL's output not: the game would read the mod's file
    settings = os.path.join(work, "mods.settings")
    with open(settings, "w", encoding="utf-8") as f:
        f.write("[modAWholeHud]\nEnabled=1\nPriority=0\n")
    r, _ = build(mods, out, settings=settings)
    if "modAWholeHud replaces" not in r.stdout:
        p.append("no warning for a mod listed in mods.settings that replaces a hooked file")
    with open(settings, "a", encoding="utf-8") as f:
        f.write("[mod00000_UIXL]\nEnabled=1\nPriority=-1\n")
    r, _ = build(mods, out, settings=settings)
    if "modAWholeHud replaces" in r.stdout:
        p.append("the warning about mods.settings stays with UIXL's output listed first")
    # the same priority: the names decide, and mod00000_UIXL comes before modAWholeHud
    with open(settings, "w", encoding="utf-8") as f:
        f.write("[modAWholeHud]\nEnabled=1\nPriority=0\n[mod00000_UIXL]\nEnabled=1\nPriority=0\n")
    r, _ = build(mods, out, settings=settings)
    if "modAWholeHud replaces" in r.stdout:
        p.append("the same priority: UIXL's output should win by its name")

    # Smooth UI's merger took UIXL's output as its copy: UIXL would hook it again
    package = os.path.join(mods, "mod0000_SmoothUI_MergedPatches")
    shutil.copytree(os.path.join(out, "content"), os.path.join(package, "content"),
                    ignore=shutil.ignore_patterns("scripts"))
    with open(settings, "w", encoding="utf-8") as f:
        f.write("[mod0000_SmoothUI_MergedPatches]\nEnabled=1\nPriority=0\n")
    r, _ = build(mods, out, settings=settings)
    if "(base: mod0000_SmoothUI_MergedPatches)" in r.stdout or "Smooth UI's merger patched UIXL's output" not in r.stdout:
        p.append("the merger's copy of UIXL's output as the base is not explained: " + r.stdout[-400:])
    # a mod.io mod with hud.redswf: it loads before every mod in Mods
    modio = os.path.join(work, "modio", "123", "content")
    os.makedirs(modio)
    shutil.copy(os.path.join(package, "content", "blob0.bundle"), modio)
    shutil.rmtree(package)
    r, _ = build(mods, out, modio=os.path.join(work, "modio"))
    if "a mod.io mod changes" not in r.stdout:
        p.append("no warning for a mod.io mod with a hooked file: " + r.stdout[-300:])

    # "*": every file that defines the class
    star = os.path.join(mods, "modBeta", "uixl", "hooks.yaml")
    with open(star, "a", encoding="utf-8") as f:
        f.write("  \"*\":\n    class:\n      red.game.witcher3.hud.modules.HudModuleBase:\n"
                "        configUI: !after mods.hookb.HookB.afterHudConfig\n")
    r, _ = build(mods, out)
    n = next((int(l.split(":")[1]) for l in r.stdout.splitlines() if l.startswith("files written:")), 0)
    if n < 20 or r.returncode:
        p.append(f"\"*\" on HudModuleBase: {n} files written, expected about 30; {r.stdout[-400:]}")
    # "*": a member some copies of the class lack leaves those files out; only missing everywhere is an error
    with open(star, "a", encoding="utf-8") as f:
        f.write("      red.core.CoreMenu:\n        showAnimation: !after mods.hookb.HookB.afterHudConfig\n")
    r, _ = build(mods, out)
    if r.returncode or "ERRORS: 0" not in r.stdout or "[*]" not in r.stdout or "left out of" not in r.stdout:
        p.append(f"\"*\" with a member missing in some files: {r.stdout[-600:]}")
    with open(star, "a", encoding="utf-8") as f:
        f.write("        noSuchMethodAnywhere: !after mods.hookb.HookB.afterHudConfig\n")
    r, _ = build(mods, out)
    if "noSuchMethodAnywhere: no such member" not in r.stdout:
        p.append(f"\"*\" with a member missing in every file: expected an error; {r.stdout[-600:]}")
    with open(star, encoding="utf-8") as f:
        text = f.read()
    with open(star, "w", encoding="utf-8") as f:
        f.write(text[:text.index("      red.core.CoreMenu:")])

    # places inside a method and !override, checked against the file; errors name what is there
    inner = os.path.join(mods, "modBeta", "uixl", "inner.yaml")
    with open(inner, "w", encoding="utf-8") as f:
        f.write("$code: beta.swf\nswf:\n  hud:\n    class:\n      red.game.witcher3.hud.Hud:\n"
                "        configUI call dispatchEvnt: !before mods.hookb.HookB.beforeHudConfig\n"
                "        configUI const 12345: !set 1\n"
                "        override nope: !after mods.hookb.HookB.afterHudConfig\n"
                "        override configUI: !after mods.hookb.HookB.afterHudConfig\n")
    r, _ = build(mods, out)
    for want in ("no call dispatchEvnt in it; did you mean dispatchEvent?", "no const 12345 in it; its constants:",
                 "no base class of red.game.witcher3.hud.Hud in hud has a method nope",
                 "defines configUI itself; use the key 'configUI'"):
        if want not in r.stdout:
            p.append(f"inner checks: expected {want!r}; " + r.stdout.split("ERRORS:")[-1][:600])
    with open(inner, "w", encoding="utf-8") as f:
        f.write("$code: beta.swf\nswf:\n  hud:\n    class:\n      red.game.witcher3.hud.Hud:\n"
                "        configUI call dispatchEvent: !before mods.hookb.HookB.beforeHudConfig\n"
                "        \"configUI const 'OnConfigUI'\": !set 'OnConfigUI2'\n"
                "        override onCoreInit: !after mods.hookb.HookB.afterHudConfig\n")
    r, _ = build(mods, out)
    if r.returncode or "ERRORS: 0" not in r.stdout:
        p.append("inner: a valid call, const and override do not build: " + r.stdout[-600:])
    os.remove(inner)

    # a damaged hud.redswf as the base: an error for hud, the other files are still written
    loose = os.path.join(work, "broken", *r"gameplay\gui_new\swf\hud\hud.redswf".split("\\"))
    os.makedirs(os.path.dirname(loose))
    with open(test_redswf.extract_sample(), "rb") as f:
        data = f.read()
    with open(loose, "wb") as f:
        f.write(data[:len(data) // 2])
    subprocess.run([paths.CLI, "pack-content", os.path.join(work, "broken"), os.path.join(mods, "modABrokenHud", "content")],
                   capture_output=True, check=True)
    r, _ = build(mods, out)
    m = next((int(l.split(":")[1]) for l in r.stdout.splitlines() if l.startswith("files written:")), 0)
    if m != n - 1 or "hud" not in r.stdout.split("ERRORS:")[-1].split("WARNINGS:")[0]:
        p.append(f"a damaged base of hud: {m} files written (expected {n - 1}) and an error for hud; {r.stdout[-400:]}")
    shutil.rmtree(os.path.join(mods, "modABrokenHud"))
    build(mods, out)

    # the WitcherScript part: the native, the four UI script classes, the hint (none without errors)
    ws_path = os.path.join(out, "content", "scripts", "local", "uixl.ws")
    ws = open(ws_path, encoding="utf-8").read() if os.path.isfile(ws_path) else ""
    for want in ("import function UIXL_Log(text : string) : bool;", "@addMethod(CR4ScriptedHud)", "@addMethod(CR4Menu)",
                 "@addMethod(CR4Popup)", "@addMethod(CR4HudModuleBase)", "event OnUixlLog(text : string)",
                 'function UIXL_BuildProblems() : string { return ""; }', "event OnUixlCapture(on : bool)",
                 "event OnUixlScreen()", "event OnUixlText(command : string)",
                 "import function UIXL_Typing(command : string) : string;",
                 "@wrapMethod(CR4CommonMenu)\nfunction OnInputHandled(", "@wrapMethod(CR4InventoryMenu)\nfunction OnInputHandled(",
                 "@wrapMethod(CR4MenuPopup)\nfunction OnInputHandled(", "@wrapMethod(CR4CommonMenu)\nfunction OnHotkeyTriggered("):
        if want not in ws:
            p.append(f"uixl.ws lacks {want!r}")
    p += wrapped_in_game(ws)
    # with an error: the hint names it
    bad = os.path.join(mods, "modBeta", "uixl", "bad.yaml")
    with open(bad, "w", encoding="utf-8") as f:
        f.write("swf:\n  hud:\n    class:\n      red.game.witcher3.hud.Hud:\n        nope: !after mods.x.Y.z\n")
    build(mods, out)
    ws = open(ws_path, encoding="utf-8").read() if os.path.isfile(ws_path) else ""
    if "error(s)" not in ws:
        p.append("uixl.ws: no hint after a build with errors")
    os.remove(bad)

    # no hooks left: no hooked files, only UIXL's script
    for m in ("modAlpha", "modBeta"):
        shutil.rmtree(os.path.join(mods, m, "uixl"))
    r, _ = build(mods, out)
    if os.path.exists(os.path.join(out, "content", "blob0.bundle")):
        p.append("with no hooks left the output still has hooked files")
    if "files written: 0" not in r.stdout:
        p.append("with no hooks left: " + r.stdout[-300:])
    return p


if __name__ == "__main__":
    probs = run()
    for x in probs:
        print("FAIL " + x)
    sys.exit(1 if probs else 0)
