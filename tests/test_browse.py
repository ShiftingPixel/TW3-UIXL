"""Browsing the game's UI files (list, classes, show, search, where) and which mod's copy of a file counts."""
import os
import shutil

import test_redswf
from cli import cli, missing, pack_ui, paths, write

HUD = "red.game.witcher3.hud."


def run() -> tuple[list[str], str]:
    p: list[str] = []
    for args, code, wanted in [
        (("list",), 0, ["hud ", "125 files"]),
        (("classes", "hud"), 0, [f"{HUD}Hud < red.core.CoreHud"]),
        (("show", "hud", f"{HUD}Hud"), 0, ["configUI", "protected", "override", "():void", "get hudName", "moduleManager"]),
        (("show", r"gameplay\gui_new\swf\hud\hud.redswf", f"{HUD}HudModuleManager"), 0, ["entriesDic", "private"]),
        (("classes", "minimap"), 1, ["no UI file minimap", "hud_minimap2"]),
        (("show", "hud", f"{HUD}Nope"), 1, ["has no class"]),
        (("search", "handleSkillAction"), 0, ["red.game.witcher3.menus.character_menu.MenuCharacterDupe  handleSkillAction"]),
        (("where", f"{HUD}modules.HudModuleBase"), 0, ["31 files, 1 different copy"]),   # debug information is ignored
    ]:
        p += missing(" ".join(args), cli(*args, "--mods", "none"), *wanted, code=code)
    return p + mods(), "list, classes, show, search, where; the copy that counts"


def mods() -> list[str]:
    """the game reads the copy of the first mod in load order, only from folders named mod* with a metadata.store"""
    root = os.path.join(paths.WORK, "browse")
    shutil.rmtree(root, ignore_errors=True)
    folder = os.path.join(root, "Mods")
    pack_ui(test_redswf.extract_sample(), os.path.join(folder, "modAlpha", "content"), os.path.join(root, "loose"))
    for copy in ("modBeta", "modAaa", "_modAaa"):
        shutil.copytree(os.path.join(folder, "modAlpha"), os.path.join(folder, copy))
    os.remove(os.path.join(folder, "modAaa", "content", "metadata.store"))
    settings = write(os.path.join(root, "mods.settings"), "[modBeta]\nPriority=0\n")
    p = []
    for more, first, second in (("none", "modAlpha", "modBeta"), (settings, "modBeta", "modAlpha")):
        r = cli("list", "--mods", folder, "--settings", more)
        line = next((" ".join(l.split()) for l in r.stdout.splitlines() if l.startswith("hud ")), r.stdout + r.stderr)
        if not line.startswith(f"hud {first} ") or f"(also: {second}, game)" not in line:
            p.append(f"copies of hud, expected {first}, {second}, game: {line}")
    return p + missing("show with mods", cli("show", "hud", f"{HUD}Hud", "--mods", folder, "--settings", "none"), "(from modAlpha)")
