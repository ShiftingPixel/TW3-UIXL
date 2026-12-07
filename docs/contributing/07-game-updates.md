# After a game update

`tests/game_baseline.txt` records everything UIXL relies on in the game version it was last checked with.
`tests/test_game.py` compares the installed game with it.

UIXL has to keep working for every UI mod after an update. For the game's UI files this means two things:

- UIXL must still read, patch and write every UI file. The test suite checks this on all of the game's files.
- Each mod's author must learn when the game changed a method their mod hooks. UIXL does this for every mod at the build:
  it compares each hooked method with its fingerprint and reports the ones that changed. Fixing the mod is up to the author.

## 1. Does UIXL still load?

Nearly every patch changes `witcher3.exe`, and TW3SE then needs an update. Install the TW3SE version for the new game,
start the game and check UIXL's log. Its first line names UIXL's version, the TW3SE version and the game build. If UIXL
still does not load, rebuild the plugin against the new TW3SE SDK (`plugin\build.bat`).

## 2. What changed?

```
python tests/test_game.py
```

If it says `nothing UIXL relies on changed`, run `python tests/test_game.py --update`, commit the new baseline, and you
are done. Small patches usually end here.

Otherwise it prints one line for each part that changed, with what to do:

| Part | What changed | What to do |
|---|---|---|
| `[witcherscript]` | A game function that `uixl.ws` wraps has a new declaration or no longer exists. The game cannot compile its scripts with UIXL until this is fixed. | Change the wrap in `plugin/src/script.cpp` to match the new declaration, and check that the wrapped code still does what UIXL needs. |
| `[runtime]` | A game class that the runtime uses (`runtime/src`) has different members or no longer exists. | Update the places in `runtime/src` that use it. |
| `[ui classes]` | Classes in the game's UI files changed, are new, or are gone. | Run the full test suite (below). Copy the list of classes from `WORK\game\ui_classes.txt` into `CHANGELOG.md`, so that mod authors can see whether a class they hook changed. |

The full diff is in `WORK\game\game.diff`.

## 3. Test everything

```
python tests/run_all.py --build --full
```

This checks every UI file of the game and builds the examples against it. In the game, open the panels the example mods
change and check the report for errors. If a changed part affects something in [Game behavior](05-game-behavior.md),
check that too.

## 4. Make the new game the baseline

```
python tests/test_game.py --update
```

Commit the new baseline together with the fixes, and note the game version in `CHANGELOG.md`.

Next: back to the [documentation index](../README.md).
