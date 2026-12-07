# Changelog

## 1.0.2 (unreleased)

- The code that finds the game folder, `local_paths.json`, Documents and `UIXL.ini` is now shared with ItemXL (`folders.cpp`), as are the Python helpers for paths and the game update check
- `tools\paths.py` finds the game the way `uixl-cli` does: by `content\content0`, and under all three GOG IDs
- `tests\run_all.py` also runs when only `uixl-cli.exe` is built (`build.bat cli`)
- A GitHub release of an older version is built with the current build files, so any version can still get its release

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
