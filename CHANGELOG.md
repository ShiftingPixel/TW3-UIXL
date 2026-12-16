# Changelog

## 1.1.1

- `uixl.TextEntry`: the key that opens the game's console can no longer open it while the player types
- `uixl.TextEntry` and `uixl.Input.capture`: while the player types in a menu of the glossary, Escape (B on gamepad) no longer closes the glossary, and LT and RT no longer change the tab
- `uixl-cli unpack <name>` also works when the current folder has a folder of that name
- When a file of `mod00000_UIXL` is locked by another program, UIXL keeps the last output as a whole. Before, it could leave a mix of new and old files
- Read-only files in `mod00000_UIXL` are replaced correctly
- A full disk while UIXL writes its output is now noticed correctly

## 1.1.0

- UIXL now needs TW3SE 1.2.0 or newer
- The runtime (the `uixl.*` classes mods use) is now version 2, with the following new functions and improvements:
- `uixl.TextEntry` lets the player type into a text field of a menu, with the player's keyboard layout, a caret, selection, copy and paste
- `uixl.Focus.join` connects one of the game's lists (inventory, skills) with a mod's own buttons: at the edge of the list, the arrow goes on to the buttons, and back to the list from there
- `uixl.Place.follow` keeps an element next to one of the game's, also when that one moves, changes its size, appears or disappears
- `uixl.Pixel.keep` draws an element again when its size on the screen changes, for example after a change of the resolution. `uixl.Control` does so by itself
- `uixl.Input.isPad` tells whether the player uses the gamepad, and `uixl.Input.onDevice` calls a function when that changes
- `uixl.Focus.onEnter` is called when a group of buttons gets the focus, for example to play a sound or to begin with another button
- `uixl.Place` can also place an element next to several of the game's at once, for example above all tabs of a menu
- `uixl.style.Game.textLike` embeds a game font given by name (`$NormalFont`), so `embedFonts` no longer has to be set
- `uixl.Text.loc` gets a text in the game's language
- Fixed blurry lines of `uixl.Pixel` on screens that are not 1920 pixels wide. A line of 1 pixel is now 1 pixel of the screen at every resolution, so it is thinner than before on larger screens. For a line that grows with the resolution, give its thickness in units with `lineX` and `lineY`.
- Fixed darker spots at the corners of `uixl.Pixel.frame` and `frameXY` on elements that are not on whole screen pixels
- `uixl.Pixel` and `uixl.Place` also work with rotated elements, and `uixl.Place` can leave out what a mask hides (`masked`)
- Fixed the position `uixl.Place` gives an element that draws something itself and has a hidden child
- `uixl.style.Game` now matches the game's UI files: `slot` and `slotDraw` have the lines, spacing and color of the real skill slots, no fill, and the white fading marker when hovered, focused or active. `button` uses the text color of the map's region name, and when hovered or focused the white fading marker of the map's pin category. Before, these values were not the exactly game's, so mods that use them look slightly different
- `uixl.Focus` also takes W, A, S and D as arrows. An arrow that is held down while it leaves the buttons no longer moves on in the game's list
- `uixl.Input.read`: `pad` is true for everything on the gamepad except the arrow keys the D-pad sends. Before, only for the left stick
- `uixl.Access`, which reads and changes private members of the game's classes, costs much less time per call. This helps hooks that run every frame
- The game starts faster with many mods: UIXL reads their folders and bundles only once and on several threads
- When a file of `mod00000_UIXL` is missing, UIXL builds again at the next start. Before, it only did so when a mod had changed
- When UIXL cannot write its output, for example because a virus scanner blocks it, the log says so. Before, it could report a build that was never written
- An error that keeps coming, for example in a hook that runs every frame, no longer fills the log: after the first three, only the 10th, 100th, 1000th and so on are logged
- `tools\paths.py` finds the game the same way as `uixl-cli`, and `tests\run_all.py` also runs when only the CLI is built
- Docs: how to use the new functions (Your own elements), how UIXL works together with Script Merger and TW3SE's loose files, what to check after the first start, mods that build on other mods, more help when UIXL seems to do nothing or a script does not compile, and `uixl-cli version`

## 1.0.1

- The load order follows the game's rules exactly (taken over from Smooth UI Remastered, with its author's permission): folders whose names do not start with `mod` (such as `~modFoo`, disabled by a mod manager) are ignored, `Enabled=false` disables a mod, a section without a valid `Priority` still counts as listed, and a repeated section keeps its first values. Before, a disabled mod could become the base of a UI file
- Bundles without a `metadata.store` next to them are ignored, as the game does
- The report warns about `mods.settings` sections the game ignores, and when it is unknown whether the game reads UIXL's result
- `"*"`: a key that does not fit some files (the member is missing there) leaves only those files out, with a `[*]` line in the report. It is an error only when it fits none of them
- `uixl-cli` reads `GAME` and `FFDEC` from `local_paths.json`
- `tools\paths.py` prints what it found and writes `local_paths.json` when there is none
- `uixl-cli.exe` is on every GitHub release, built by GitHub from the release's source, with its SHA-256 and a build attestation
- `plugin\build.bat cli` builds only the CLI, which needs no TW3SE SDK
- `uixl-cli new` can also create hooks inside a method: `before`, `after`, `wrap` and `replace` on a call, `filter` on a read or write, and `set` on a constant
- `uixl-cli compile` names the file when its package or class does not match its path (case included), instead of only "compile errors"; it also names a reserved word in a package name and a second public class in a file, and accepts classes after the package block
- `uixl-cli new` no longer makes a package from a reserved word (a mod folder named modNew made `mods.new`)
- `tests/test_game.py` compares what UIXL relies on in the game (the functions `uixl.ws` wraps, the classes the runtime uses and every UI class) with the game version UIXL was last checked with. After a game update, it says what to check. It is part of `run_all.py --full`. Checked with game version 5.02
- Docs: After a game update (contributing); how to get the CLI (Getting started), `uixl-cli new`, writing code that works at any frame rate

## 1.0.0

- Initial Release
