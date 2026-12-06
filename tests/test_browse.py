"""Browsing the game's UI files (plan phase 6): list, classes, show, search, where. The game alone (--mods none)."""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
from tools import paths  # noqa: E402


def cli(*args) -> subprocess.CompletedProcess:
    return subprocess.run([paths.CLI, *args, "--game", paths.GAME, "--mods", "none"], capture_output=True, text=True)


def expect(problems: list, what: str, r: subprocess.CompletedProcess, *texts: str, code: int = 0):
    out = r.stdout + r.stderr
    if r.returncode != code:
        problems.append(f"{what}: exit code {r.returncode}, expected {code}\n{out[:400]}")
        return
    for t in texts:
        if t not in out:
            problems.append(f"{what}: missing {t!r}\n{out[:400]}")


def run() -> list[str]:
    if not paths.GAME:
        return ["the game was not found (tools/paths.py)"]
    p: list[str] = []
    expect(p, "list", cli("list"), "hud ", "game", "125 files")
    expect(p, "classes", cli("classes", "hud"), "red.game.witcher3.hud.Hud < red.core.CoreHud")
    expect(p, "show", cli("show", "hud", "red.game.witcher3.hud.Hud"),
           "configUI", "protected", "override", "():void", "get hudName", "moduleManager")
    expect(p, "show private", cli("show", "hud", "red.game.witcher3.hud.HudModuleManager"), "entriesDic", "private")
    expect(p, "show by depot path", cli("show", r"gameplay\gui_new\swf\hud\hud.redswf", "red.game.witcher3.hud.Hud"),
           "configUI")
    expect(p, "misspelled file", cli("classes", "minimap"), "no UI file minimap", "hud_minimap2", code=1)
    expect(p, "missing class", cli("show", "hud", "red.game.witcher3.hud.Nope"), "has no class", code=1)
    expect(p, "search", cli("search", "handleSkillAction"), "panel_character_dupe",
           "red.game.witcher3.menus.character_menu.MenuCharacterDupe  handleSkillAction")
    # the same class in 31 HUD files, one copy (debug information is ignored)
    expect(p, "where", cli("where", "red.game.witcher3.hud.modules.HudModuleBase"), "31 files, 1 different copy")
    p += mods()
    return p


def mods() -> list[str]:
    """Load order: two mods with hud.redswf. Without mods.settings the first by name wins; with it, the lowest
    Priority. The game's own copy comes last."""
    import shutil
    import test_redswf
    p: list[str] = []
    root = os.path.join(paths.WORK, "browse")
    shutil.rmtree(root, ignore_errors=True)
    hud = test_redswf.extract_sample()
    for mod in ("modAlpha", "modBeta"):
        loose = os.path.join(root, "loose", mod, "gameplay", "gui_new", "swf", "hud")
        os.makedirs(loose)
        shutil.copy(hud, loose)
        r = subprocess.run([paths.CLI, "pack-content", os.path.join(root, "loose", mod),
                            os.path.join(root, "Mods", mod, "content")], capture_output=True, text=True)
        if r.returncode:
            return [f"pack-content {mod}: {r.stderr}"]
    mods_dir = os.path.join(root, "Mods")

    def listing(*extra):
        r = subprocess.run([paths.CLI, "list", "--game", paths.GAME, "--mods", mods_dir, *extra],
                           capture_output=True, text=True)
        return next((l for l in r.stdout.splitlines() if l.startswith("hud ")), r.stdout + r.stderr)

    line = listing()
    if "modAlpha" not in line.split()[1] or "modBeta, game" not in line:
        p.append(f"load order by name: {line}")
    settings = os.path.join(root, "mods.settings")
    with open(settings, "w", encoding="utf-8") as f:
        f.write("[modAlpha]\nEnabled=1\nPriority=5\n\n[modBeta]\nEnabled=1\nPriority=0\n")
    line = listing("--settings", settings)
    if "modBeta" not in line.split()[1] or "modAlpha, game" not in line:
        p.append(f"load order with mods.settings: {line}")
    # the game's rules for mods.settings (game 5.02, as Smooth UI Remastered's mods_settings.py found them)
    for text, winner, why in [
        ("[modAlpha]\nEnabled=false\n", "modBeta", "Enabled=false disables"),
        ("[modBeta]\nEnabled=1\n", "modBeta", "a section without Priority loads before mods without one"),
        ("[modAlpha]\nPriority=0\n[modBeta]\nPriority=-1\n", "modAlpha", "a negative Priority is no priority"),
        ("[modBeta]\nPriority=0\n[modAlpha]\nPriority=5\n[modBeta]\nPriority=9\n", "modBeta",
         "a section twice: the first value counts"),
        ("[modAlpha]\nPriority=5\n[bad name]\n[modBeta]\nPriority=0\n", "modAlpha",
         "the game stops reading at a header with a space"),
        ("; a comment\n[modBeta]\nPriority=0\n", "modAlpha", "a line before the first header: the file is ignored"),
        ("[modBeta]\npriority=0\n[modAlpha]\nPriority=5\n", "modAlpha",
         "only Priority spelled so counts (then the names decide)"),
    ]:
        with open(settings, "w", encoding="utf-8") as f:
            f.write(text)
        line = listing("--settings", settings)
        if line.split()[1].rstrip(",") != winner:
            p.append(f"mods.settings, {why}: {line}")
    # folders not named mod* and bundles without metadata.store are not loaded
    shutil.copytree(os.path.join(mods_dir, "modBeta"), os.path.join(mods_dir, "_modAaa"))
    shutil.copytree(os.path.join(mods_dir, "modBeta"), os.path.join(mods_dir, "modAaa"))
    os.remove(os.path.join(mods_dir, "modAaa", "content", "metadata.store"))
    line = listing()
    if line.split()[1].rstrip(",") != "modAlpha":
        p.append(f"a folder not named mod*, or without metadata.store, is not loaded: {line}")
    shutil.rmtree(os.path.join(mods_dir, "_modAaa"))
    shutil.rmtree(os.path.join(mods_dir, "modAaa"))
    r = subprocess.run([paths.CLI, "show", "hud", "red.game.witcher3.hud.Hud", "--game", paths.GAME, "--mods", mods_dir],
                       capture_output=True, text=True)
    if "(from modAlpha)" not in r.stdout:
        p.append(f"show reads the winner's copy: {r.stdout[:200]}")
    return p
