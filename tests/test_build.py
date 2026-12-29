"""The build at game start (uixl-cli build): what it writes, when it builds again, which copy of a UI file is the base, "*",
damaged and locked files, and the script it writes. The report's texts for the mods' errors are in tests/cases."""
import ctypes
import glob
import os
import re
import shutil
import stat
import subprocess
import time

import hookmods
import test_cases
import test_graphics
import test_redswf
from cli import cli, missing, pack_ui, paths, read, write
from tools import as3build

WORK = os.path.join(paths.WORK, "build")
MODS, OUT = os.path.join(WORK, "Mods"), os.path.join(WORK, "out")
CONTENT = os.path.join(OUT, "content")
BUNDLE, STORE = os.path.join(CONTENT, "blob0.bundle"), os.path.join(CONTENT, "metadata.store")
SCRIPT = os.path.join(CONTENT, "scripts", "local", "uixl.ws")
HOOKS = os.path.join(MODS, "modBeta", "uixl", "hooks.yaml")
SAME = "nothing changed"


def build(*more: str, mods: str = MODS, out: str = OUT) -> subprocess.CompletedProcess:
    return cli("build", "--mods", mods, "--out", out, "--modio", os.path.join(WORK, "no-modio"), *more)


def run() -> tuple[list[str], str]:
    shutil.rmtree(WORK, ignore_errors=True)
    shutil.copytree(test_cases.make("order", os.path.join(WORK, "case")), MODS)
    p = missing("the first build", build(), "files written: 1", "(base: the game)")
    if p:
        return p, ""
    for part in (output, several_swfs, again, locked_files, base, every_file, popup_hints, script, no_hooks):
        p += part()
    return p, "output, several .swf of a mod, when to build again, the base, \"*\", locked and damaged files, uixl.ws"


def output() -> list[str]:
    """read as the game would: the output as the only mod"""
    check = os.path.join(WORK, "check")
    shutil.copytree(CONTENT, os.path.join(check, "modOutput", "content"))
    p = missing("classes of the output", cli("classes", "hud", "--mods", check),
                "from modOutput", "uixl.Hooks", "mods.hooka.HookA", "mods.hookb.HookB", "red.game.witcher3.hud.Hud ")
    return p + [f"the output lacks {f}" for f in ("uixl.stamp", "uixl_report.txt") if not os.path.isfile(os.path.join(OUT, f))]


def several_swfs() -> list[str]:
    """a mod with two .swf in $code, the first with two code blocks: all are in the file, each under a name of its own"""
    mods, out = os.path.join(WORK, "SwfMods"), os.path.join(WORK, "swfs")
    uixl = os.path.join(mods, "modTwoSwfs", "uixl")
    write(os.path.join(uixl, "hooks.yaml"), "$code: [a.swf, b.swf]\nswf:\n  hud:\n    class:\n      red.game.witcher3.hud.Hud:\n"
          "        configUI: [!after mods.hooka.HookA.afterHudConfig, !after mods.hookb.HookB.afterHudConfig]\n")
    code = []
    for mod in (hookmods.A, hookmods.B):
        with open(hookmods.abc(mod), "rb") as f:
            code.append(f.read())
    for name, blocks in (("a.swf", [code[0], as3build.stub_abc(["mods.extra.Extra"])]), ("b.swf", [code[1]])):
        with open(os.path.join(uixl, name), "wb") as f:
            f.write(as3build.swf_with_abcs([("same", b) for b in blocks]))
    p = missing("a mod with two .swf", build(mods=mods, out=out), "files written: 1", "ERRORS: 0")
    check, swf = os.path.join(WORK, "check_swfs"), os.path.join(WORK, "swfs.swf")
    shutil.copytree(os.path.join(out, "content"), os.path.join(check, "modOutput", "content"))
    p += missing("the output with two .swf", cli("unpack", "hud", swf, "--mods", check))
    if p:
        return p
    with open(swf, "rb") as f:
        names = [t[4:t.index(0, 4)].decode() for c, t in test_graphics.tags_of(f.read()) if c == 82]
    if "modTwoSwfs" not in names or len([n for n in names if n.startswith("modTwoSwfs")]) != 3 or len(set(names)) != len(names):
        p.append(f"the code blocks of a mod with two .swf are named {names}, expected three different names of modTwoSwfs")
    return p


def cpu_seconds(args: list[str]) -> float:
    """the processor time of a command: unlike the time on the clock, it does not grow with the tests beside it"""
    process = subprocess.Popen(args, stdout=subprocess.DEVNULL)
    process.wait()
    times = [ctypes.c_ulonglong() for _ in range(4)]   # created, ended, kernel, user; in units of 100 ns
    ctypes.windll.kernel32.GetProcessTimes(ctypes.c_void_p(int(process._handle)), *map(ctypes.byref, times))
    return (times[2].value + times[3].value) / 1e7


def again() -> list[str]:
    p = missing("a build without changes", build(), SAME)
    secs = cpu_seconds(build().args)
    if secs > 1:
        p.append(f"a build without changes used {secs:.2f}s of processor time (goal: under 1s)")
    write(os.path.join(MODS, "mod00000_ItemXL", "content", "blob0.bundle"), "x")   # written anew at each of ItemXL's builds
    p += missing("a new bundle of ItemXL", build(), SAME)
    os.remove(BUNDLE)
    p += missing("a file of the output is gone", build(), "files written: 1")
    os.utime(HOOKS, (time.time() + 5, time.time() + 5))
    return p + missing("a changed YAML", build(), "files written: 1")


def locked(path: str):
    """the file open so that others can read it, but neither write nor replace it; returns the end of it"""
    k = ctypes.WinDLL("kernel32", use_last_error=True)
    k.CreateFileW.restype = ctypes.c_void_p
    h = k.CreateFileW(path, 0x80000000, 1, None, 3, 0, None)   # GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING
    if h in (None, ctypes.c_void_p(-1).value):
        raise ctypes.WinError(ctypes.get_last_error())
    return lambda: k.CloseHandle(ctypes.c_void_p(h))


def locked_files() -> list[str]:
    def times():
        return [os.stat(f).st_mtime_ns for f in (BUNDLE, STORE)]
    old, free = times(), locked(STORE)
    p = missing("a locked file of the output", build("--force"), "Nothing was changed", code=1)
    free()
    if times() != old:
        p.append("a locked file left a mix of old and new files")
    os.chmod(BUNDLE, stat.S_IREAD)
    p += missing("a read-only file of the output", build("--force"))
    if times()[0] == old[0]:
        p.append("a read-only file of the output was not replaced")
    free = locked(os.path.join(OUT, "uixl_report.txt"))   # does not hold back the output, but the next start builds again
    p += missing("a locked report", build("--force"), "cannot write 1 file")
    free()
    p += missing("the build after a locked report", build(), "files written: 1")
    write(os.path.join(WORK, "blocked"), "x")             # a file in the way of the output folder, with and without hooks
    os.makedirs(os.path.join(WORK, "NoMods"))
    for mods in (MODS, os.path.join(WORK, "NoMods")):
        p += missing("an output that cannot be written", build(mods=mods, out=os.path.join(WORK, "blocked", "out")), "cannot write", code=1)
    return p


def base() -> list[str]:
    """a mod with its own hud.redswf: hooks go into the copy the game would read"""
    whole = os.path.join(MODS, "modAWholeHud", "content")
    pack_ui(test_redswf.extract_sample(), whole, os.path.join(WORK, "loose"))
    r = build()
    p = missing("a mod's own hud.redswf", r, "(base: modAWholeHud)")
    if "changed this method" in r.stdout:
        p.append("a mod's copy of the game's own hud.redswf counts as changed")
    settings = os.path.join(WORK, "mods.settings")
    replaces = "modAWholeHud replaces"      # listed there without UIXL's output, the mod's file is the one the game reads
    write(settings, "[modAWholeHud]\nEnabled=1\nPriority=1\n")
    p += missing("a mod in mods.settings that replaces a hooked file", build("--settings", settings), replaces)
    write(settings, "[modAWholeHud]\nEnabled=1\nPriority=1\n[mod00000_UIXL]\nEnabled=1\nPriority=0\n")
    if replaces in build("--settings", settings).stdout:
        p.append("the warning about mods.settings stays with UIXL's output listed first")
    # Smooth UI's merger took UIXL's output as its copy: UIXL would hook it again
    package = os.path.join(MODS, "mod0000_SmoothUI_MergedPatches")
    shutil.copytree(CONTENT, os.path.join(package, "content"), ignore=shutil.ignore_patterns("scripts"))
    write(settings, "[mod0000_SmoothUI_MergedPatches]\nEnabled=1\nPriority=0\n")
    p += missing("the merger's copy of UIXL's output", build("--settings", settings), "Smooth UI's merger patched UIXL's output", code=1)
    # mod.io's mods load before every mod in Mods
    modio = os.path.join(WORK, "modio")
    shutil.move(package, os.path.join(modio, "123"))
    p += missing("a mod.io mod with a hooked file", cli("build", "--mods", MODS, "--out", OUT, "--modio", modio), "a mod.io mod changes")
    # damaged: an error for hud
    with open(test_redswf.extract_sample(), "rb") as f:
        data = f.read()
    half = os.path.join(WORK, "half.redswf")
    with open(half, "wb") as f:
        f.write(data[:len(data) // 2])
    pack_ui(half, whole, os.path.join(WORK, "loose"))
    r = build()
    if "files written: 0" not in r.stdout or "hud" not in r.stdout.partition("ERRORS: 1")[2].partition("WARNINGS:")[0]:
        p.append("a damaged base: " + r.stdout[-600:])
    shutil.rmtree(os.path.dirname(whole))
    return p


def every_file() -> list[str]:
    """"*" goes into every file that defines the class; a member only some copies have leaves the others out"""
    own = read(HOOKS)
    write(HOOKS, own + "  \"*\":\n    class:\n"
          "      red.game.witcher3.hud.modules.HudModuleBase:\n        configUI: !after mods.hookb.HookB.afterHudConfig\n"
          "      red.core.CoreMenu:\n        showAnimation: !after mods.hookb.HookB.afterHudConfig\n")
    r = build()
    write(HOOKS, own)
    files = re.search(r"files written: (\d+)", r.stdout)
    p = missing("\"*\"", r, "ERRORS: 0", "[*]", "left out of")
    return p + ([] if files and int(files.group(1)) > 31 else [f"\"*\": {files and files.group()}, expected more than HudModuleBase's 31"])


def popup_hints() -> list[str]:
    """a mod that shows button hints in a popup: UIXL hooks the popup's bar, in this file only; without such a mod it does not"""
    bar, p = "red.game.witcher3.menus.common_menu.ModuleInputFeedback", []
    code = {}
    for name, body in (("Hints", 'KeyHints.show(self as DisplayObject, []);'), ("Plain", "")):
        src = os.path.join(WORK, "src" + name)
        write(os.path.join(src, "mods", "popups", name + ".as"), "package mods.popups\n{\n\timport flash.display.DisplayObject;\n"
              "\timport uixl.KeyHints;\n\tpublic class " + name + "\n\t{\n\t\tpublic static function after(self:Object):void\n"
              "\t\t{\n\t\t\t" + body + "\n\t\t}\n\t}\n}\n")
        code[name] = as3build.compile_mod(src, paths.FFDEC)
    for name in code:
        mods, out, check = (os.path.join(WORK, name + x) for x in ("Mods", "Out", "Check"))
        uixl = os.path.join(mods, "modPopup", "uixl")
        write(os.path.join(uixl, "hooks.yaml"), "$code: a.swf\nswf:\n  popup_item_selection:\n    class:\n"
              "      red.game.witcher3.popups.ItemSelectionPopupMenu:\n        configUI: !after mods.popups." + name + ".after\n")
        with open(os.path.join(uixl, "a.swf"), "wb") as f:
            f.write(as3build.swf_with_abcs([("a", code[name])]))
        p += missing("a mod with a popup, " + name, build(mods=mods, out=out), "files written:", "ERRORS: 0", "WARNINGS: 0")
        shutil.copytree(os.path.join(out, "content"), os.path.join(check, "modOutput", "content"))
        shown = cli("show", "popup_item_selection", bar, "--mods", check).stdout
        hooked = [m for m in ("prepareButtonsList", "activateButton") if re.search(r"uixl\$orig\$\S*" + m, shown)]
        if len(hooked) != (2 if name == "Hints" else 0):
            p.append(f"the popup's bar with the mod {name}: hooked {hooked}: {shown[-300:]}")
    return p


def script() -> list[str]:
    """uixl.ws has an event for each one the runtime calls, and names a build's errors"""
    build()
    ws = read(SCRIPT)
    calls = {e for f in glob.glob(os.path.join(paths.ROOT, "runtime", "src", "**", "*.as"), recursive=True) for e in re.findall(r'"(OnUixl\w+)"', read(f))}
    p = [f"uixl.ws has no event {e}, which the runtime calls" for e in sorted(calls) if f"event {e}(" not in ws]
    screen = ("CR4ScriptedHud", "CR4Menu", "CR4Popup")
    for event, classes in (("OnUixlScreen", screen), ("OnUixlLog", (*screen, "CR4HudModuleBase")),
                           *((e, ("CR4MenuBase", "CR4PopupBase")) for e in ("OnUixlCapture", "OnUixlText", "OnUixlKeyboard"))):
        p += [f"uixl.ws: {cls} has no {event}" for cls in classes if f"@addMethod({cls})\nevent {event}(" not in ws]
    if not calls or 'function UIXL_BuildProblems() : string { return ""; }' not in ws:
        p.append("uixl.ws has problems to show after a build without errors")
    bad = write(os.path.join(MODS, "modBeta", "uixl", "bad.yaml"), "$what: 1\n")
    build()
    os.remove(bad)
    return p + ([] if "error(s)" in read(SCRIPT) else ["uixl.ws does not name the errors of the build"])


def no_hooks() -> list[str]:
    for mod in ("modAlpha", "modBeta"):
        shutil.rmtree(os.path.join(MODS, mod, "uixl"))
    p = missing("no hooks left", build(), "files written: 0")
    return p + (["with no hooks left the output still has hooked files"] if os.path.exists(BUNDLE) else [])
