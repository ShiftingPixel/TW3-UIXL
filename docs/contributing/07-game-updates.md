# After a game update

`tests/game_baseline.txt` records everything UIXL relies on in the game version it was last checked with.
`tests/test_game.py` compares the installed game with it.

UIXL has to keep working for every UI mod after an update. For the game's UI files this means two things:

- UIXL must still read, patch and write every UI file. The test suite checks this on all of the game's files.
- Each mod's author must learn when the game changed a method their mod hooks. UIXL does this for every mod at the
  build: it compares each hooked method with its fingerprint and reports the ones that changed. Fixing the mod is up to
  the author.

Only the plugin in the running game depends on TW3SE. The command-line tool, the tests and all changes to the code do
not, so steps 1 to 4 can be done before the update of TW3SE.

## 1. What changed?

```
python tests/test_game.py
```

If it says `nothing UIXL relies on changed`, run `python tests/test_game.py --update`, commit the new baseline and go
on with step 5. Small patches usually end here, without a new version of UIXL.

Otherwise it prints one line for each part that changed, with what to do:

| Part | What changed | What to do |
|---|---|---|
| `[witcherscript]` | A game function or variable that `uixl.ws` wraps or uses has a new declaration or no longer exists. The game cannot compile its scripts with UIXL until this is fixed. | Change `uixl.ws` in `plugin/src/script.cpp` to match the new declaration and check that it still does what UIXL needs. |
| `[witcherscript]`, only `{body ...}` differs | The game changed what the function does. The scripts still compile. | Read the function in the game's scripts and check that `uixl.ws` still fits. |
| `[runtime]` | A game class that the runtime uses (`runtime/src`) has different members or no longer exists. | Update the places in `runtime/src` that use it. |
| `[ui classes]` | Classes in the game's UI files changed, are new or are gone. | Run the full test suite (below). Copy the list of classes from `WORK\game\ui_classes.txt` into `CHANGELOG.md`, so that mod authors can see whether a class they hook changed. |

The full diff is in `WORK\game\game.diff`.

When you change `uixl.ws` so that it uses something else of the game, the test asks you to add it to `USES` in
`tests/test_game.py`.

## 2. Testing

```
python tests/run_all.py --build --full
```

This checks every UI file of the game and builds the examples against it. The step `game` fails until
the baseline is new (step 3).

## 3. Make the new game the baseline

```
python tests/test_game.py --update
```

Commit the new baseline together with the fixes and note the game version in `CHANGELOG.md`.

## 4. Release the command-line tool

If the code changed, raise the version in `plugin/src/version.hpp` and push. GitHub then releases `uixl-cli.exe`, and
mod authors can check their mods against the new game with it. Keep the `UIXL.dll` of the same commit for step 5.

If the code did not change, there is nothing to release: the last `uixl-cli.exe` works with the new game too.

## 5. When TW3SE has updated

Nearly every patch changes `witcher3.exe`, and TW3SE then needs an update. TW3SE only ever adds to its plugin interface,
so `UIXL.dll` normally runs with the new version without a rebuild. Install TW3SE and `UIXL.dll`, then check in the
game:

- UIXL's log: its first line names UIXL's version, the TW3SE version and the game build
- the report: no errors
- the panels the example mods change
- typing in a text field and the button hints of a mod, with keyboard and gamepad
- everything in [Game behavior](05-game-behavior.md) that a changed part affects

If UIXL does not load, rebuild the plugin against the new TW3SE SDK (`plugin\build.bat`). Then publish the DLL you
tested, if it is a new one.

Next: back to the [documentation index](../README.md).
