"""What UIXL relies on in the game, against tests/game_baseline.txt (the game version UIXL was last checked with).

After a game update this says what changed, sorted by what it means for UIXL (docs/contributing/
07-game-updates.md says what to do for each part):

  [game]           witcher3.exe's file version (not the patch number the game's menu shows); informational
  [witcherscript]  the game's functions and variables uixl.ws wraps or uses, as the game declares them, with a hash of
                   the function's body; a wrap whose arguments no longer match the game's is an error on its own (the
                   game's scripts would not compile)
  [runtime]        the game's classes UIXL's runtime names (runtime/src: "red....", "scaleform...."), with their
                   members as uixl-cli show prints them
  [ui classes]     every class of the game's UI files: the hashes of its copies, in how many files, the first file

The parts ItemXL shares are in tests/gamecheck.py.

    python tests/test_game.py            compare; the new snapshot and a diff go to the work folder
    python tests/test_game.py --update   after checking a game update: make the current game the baseline
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gamecheck  # noqa: E402
from cli import cli, paths  # noqa: E402

BASELINE = os.path.join(HERE, "game_baseline.txt")

# what uixl.ws (plugin/src/script.cpp) uses of the game besides its wraps, with the class that declares it; "" for a
# global function
USES = [
    ("", "GetHoldLabel"),
    ("", "Sleep"),
    ("CEntity", "AddTimer"),
    ("CGame", "GetCurrentViewportResolution"),
    ("CHud", "GetHudFlash"),
    ("CInputManager", "CloseVirtualKeyboard"),
    ("CInputManager", "IsVirtualKeyboardActive"),
    ("CInputManager", "OpenVirtualKeyboard"),
    ("CMenu", "GetMenuFlash"),
    ("CPopup", "GetPopupFlash"),
    ("CR4CommonMenu", "GatherBindersArray"),
    ("CR4CommonMenu", "SetMenuNavigationEnabled"),
    ("CR4CommonMenu", "m_GFxBindings"),
    ("CR4CommonMenu", "m_contextBindings"),
    ("CR4CommonMenu", "m_defaultBindings"),
    ("CR4Game", "GetGuiManager"),
    ("CR4GuiManager", "GetCommonMenu"),
    ("CR4GuiManager", "ShowNotification"),
    ("CR4MenuBase", "GetCommonMenu"),
    ("CR4MenuBase", "GetParentMenu"),
    ("CR4MenuBase", "OnUpdateGFxButtonsList"),
    ("CR4MenuBase", "SetMenuNavigationEnabled"),
    ("CR4MenuBase", "m_flashValueStorage"),
    ("CScriptableState", "OnEnterState"),
    ("CScriptedFlashSprite", "GetChildFlashSprite"),
    ("CScriptedFlashSprite", "GetChildFlashTextField"),
    ("CScriptedFlashSprite", "SetPosition"),
    ("CScriptedFlashTextField", "SetText"),
    ("CScriptedFlashValueStorage", "CreateTempFlashArray"),
    ("CScriptedFlashValueStorage", "SetFlashArray"),
    ("IScriptable", "GotoState"),
    ("SKeyBinding", "Gamepad_NavCode"),
    ("SKeyBinding", "HoldDuration"),
    ("SKeyBinding", "IsHold"),
    ("SKeyBinding", "IsLocalized"),
    ("SKeyBinding", "Keyboard_KeyCode"),
    ("SKeyBinding", "LocalizationKey"),
    ("SVirtualKeyboardConfig", "defaultStr"),
    ("SVirtualKeyboardConfig", "titleStr"),
]


def game(*args) -> str:
    """uixl-cli on the game alone"""
    return cli(*args, "--game", paths.GAME, "--mods", "none").stdout


def witcherscript(problems: list[str]) -> list[str]:
    texts = gamecheck.script_texts(paths.GAME)
    return gamecheck.check_script("uixl.ws", game("uixl-ws"), USES, texts, problems)


def runtime_classes() -> list[str]:
    names = set()
    for d, _, files in os.walk(os.path.join(paths.ROOT, "runtime", "src")):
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
        show = game("show", file, cls).splitlines()
        lines.append(f"{cls} ({len(hashes.split(','))} copies, members of {file}'s)")
        lines += ["  " + " ".join(l.split()) for l in show[2:] if l.strip()]
    return lines


def snapshot(problems: list[str]) -> str:
    classes = game("game-classes").splitlines()
    problems += [f"a UI file of the game cannot be read: {l[2:]}" for l in classes if l.startswith("! ")]
    classes = [l for l in classes if not l.startswith("! ")]
    by_name = {l.split()[0]: l.split()[1:] for l in classes}
    out = ["# What UIXL relies on in the game (tests/test_game.py). Made from the game alone, no mods.", "",
           "[game]", f"witcher3.exe {gamecheck.exe_version(paths.GAME)}", "",
           "[witcherscript]", *witcherscript(problems), "",
           "[runtime]", *runtime(problems, by_name), "", "[ui classes]", *classes]
    return "\n".join(out) + "\n"


def run(update: bool = False) -> tuple[list[str], str]:
    problems: list[str] = []
    now = snapshot(problems)
    return gamecheck.compare(
        "UIXL", BASELINE, now, problems, os.path.join(paths.WORK, "game"), update,
        {"witcherscript": "change uixl.ws in plugin/src/script.cpp to the game's new declarations; where only the body of a "
                          "function changed, check that uixl.ws still does what it should",
         "runtime": "update the places in runtime/src that use the changed classes"},
        ("ui classes", "ui_classes.txt",
         "python tests/run_all.py --build --full must pass (UIXL reads and writes every UI file); copy the list for "
         "mod authors from {listing} into CHANGELOG.md. Players' mods are checked by their hooks' fingerprints at "
         "the build"))


if __name__ == "__main__":
    problems, summary = run("--update" in sys.argv)
    print(summary)
    print("\n".join(problems) or "ok")
    sys.exit(1 if problems else 0)
