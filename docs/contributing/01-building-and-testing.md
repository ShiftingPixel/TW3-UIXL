# Building and testing

## Requirements

- Windows. `build.bat` is a Windows batch file, the plugin is a Windows DLL, and the tests need an installed game.
- Python 3 with the packages `ziglang` (the C++ compiler), `pyyaml` and `jsonschema` (tests):

  ```powershell
  python -m pip install --user ziglang pyyaml jsonschema
  ```

- The TW3SE SDK, unpacked into `third_party\TW3SE-SDK` (not part of this repository): the SDK that comes with TW3SE,
  or the source of the [TW3SE repository](https://github.com/MaximdeWinter/TW3SE), which has the same `include` and
  `tools` folders. Only the plugin needs its header (`include\tw3se\tw3se.h`).
- [JPEXS FFDec](https://github.com/jindrapetrik/jpexs-decompiler) (needs Java): compiles the runtime and the test
  mods, and decompiles hooked files in the tests to check them.
- Optional: [Ruffle](https://ruffle.rs/) (desktop), which plays the runtime's logic tests and the graphics tests.
  Without it those tests are skipped.
- An installed Witcher 3 for the tests.

## Paths

`tools\paths.py` finds what the tests and tools need. The game is found through Steam or GOG; everything else, and a
game in another place, is set in `local_paths.json` in the repository root or as an environment variable
`UIXL_<NAME>`:

```json
{
  "GAME": "D:/Games/The Witcher 3",
  "FFDEC": "C:/Tools/ffdec/ffdec-cli.exe",
  "RUFFLE": "C:/Tools/ruffle/ruffle.exe"
}
```

A value may be a list of paths; the first that exists counts, so one file serves several machines. `.gitignore`
excludes the file, so your paths are not committed by accident. `py tools\paths.py` prints what it found and, when there is no `local_paths.json` yet, writes one with the game it
found and empty `FFDEC` and `RUFFLE` to fill in. `uixl-cli` reads `GAME` and `FFDEC` from the same file.

## Build

```powershell
py tools\build_runtime.py
plugin\build.bat
```

The first compiles the runtime (`runtime\src\uixl`, ActionScript) with FFDec into `runtime\uixl.abc` and
`plugin\src\runtime_abc.cpp`. Both are in git, so the plugin builds without Java; both carry the hash of the sources
they were made from, and the test `runtime` fails when they are older than the sources. Build the runtime again after
every change in `runtime\src`, then the plugin.

The second builds two programs from the same sources into `plugin\out\`:

| File | Use |
|---|---|
| `UIXL.dll` | the TW3SE plugin |
| `uixl-cli.exe` | the [command-line tool](../modding/11-cli.md), also used by the tests |
| `*.pdb` | debug information; keep the ones of every released build to read crash reports |

The version is set only in `plugin\src\version.hpp`; `version.rc` takes it from there into the version resource of
both programs, which Windows shows under Properties → Details. The runtime's version is in
`runtime\src\uixl\Hooks.as` (`VERSION`): a whole number for mod authors, raised by one in a release that changes what
mods can use of the runtime.

`plugin\build.bat cli` builds only `uixl-cli.exe`, which needs no TW3SE SDK; without the SDK, `build.bat` does that
on its own.

## Releases

Versions have the form `X.Y.Z`. Between releases the version in `version.hpp` ends in `-dev` (`X.Y.Z-dev`), and
`CHANGELOG.md` collects the changes under `## X.Y.Z (unreleased)`, where `X.Y.Z` is the next release.

To release, remove `-dev` in `version.hpp` and ` (unreleased)` in the changelog, and push to `main`. The workflow
`.github\workflows\release.yml` then tags the commit (`vX.Y.Z`), builds `uixl-cli.exe` with `build.bat cli`, and
publishes a GitHub release with the exe, its SHA-256, a build attestation and the version's part of the changelog.

The workflow runs only for pushes that change `version.hpp` (or by hand: Actions → release → Run workflow). It does
nothing for a `-dev` version or one that already has a tag, and fails when the changelog has no section for the version.
It runs no tests: run them before the release. `UIXL.dll` goes to Nexus Mods by hand.

## Test

```powershell
py tests\run_all.py           # after a change, about 20 s
py tests\run_all.py --full    # before a release and after a game update, about 40 s
py tests\run_all.py --build   # builds the plugin first
```

The quick run:

| Group | Checks |
|---|---|
| `version` | `uixl-cli` reports the version of `version.hpp`, and the version resource of `UIXL.dll` and `uixl-cli.exe` has it too |
| `yaml` | the C++ YAML reader against PyYAML, for every YAML file of the tests and examples, plus broken input |
| `runtime` | `runtime\uixl.abc` matches the sources, is embedded, and has the expected API |
| `runtime-logic` | `uixl.Hooks`, `State`, `Log` played in Ruffle: chain order, wraps, error cases |
| `hooks` | trampolines and hooks inside methods put into the game's `hud.redswf`; FFDec decompiles the result to check it |
| `cases` | the mods of `tests\cases`: order, `$after`, `mods.settings`, `$if`, `$requires`, `$incompatible`, errors, the report |
| `build` | the build at game start: output, stamp, base from a mod, `"*"`, a build without hooks |
| `graphics` | a mod's shapes, bitmap, text, sprite and SymbolClass in a file, played in Ruffle |
| `examples` | the example mods built from their sources and checked together against the game; a changed fingerprint must warn |

`--full` adds:

| Group | Checks |
|---|---|
| `roundtrip` | every `.redswf` of the game read and written again: container, SWF, tags and ABC, byte for byte |
| `browse` | `list`, `classes`, `show`, `search`, `where` on the game's files |
| `author` | `uixl-cli compile`, `new`, `check`, `schema` (also `--vscode`) |
| `textures` | list, export (in DDS order), replace with DDS or PNG (decoded and compared), errors, two mods, a build |
| `fuzz` | damaged `.redswf`, SWF, ABC, YAML and bundles: no crash, no hang, a message |

Groups run side by side; the results print in order with their times, and "all green" at the end, or the failed
groups with what went wrong. FFDec compiles are cached by the hash of their sources
(`%LOCALAPPDATA%\uixl_compile_cache`), so Java only runs for changed code. The tests work in `%TEMP%\uixl-tests`.

The times above are typical for a laptop processor with 10 cores (16 threads). They vary by up to half from run to
run: the groups compete for the cores, a warm processor clocks down, and the virus scanner checks freshly built
programs and the large bundles the tests write. The first run after a build is often the slowest.

Passing tests do not prove that the game plays a file as intended. Whatever touches how the game loads or runs UI
files needs a check in the game as well; [Game behavior](05-game-behavior.md) lists what was confirmed there.

## Test cases

A case is a folder in `tests\cases` with mods and the output they must give:

```
tests\cases\order\
  Mods\modA\uixl\a.yaml   # the case's mods
  Mods\modB\uixl\b.yaml
  swfs.txt                # the .swf files to make: "<path below Mods> = <name>" (from tests\mods\<name>.abc)
  mods.settings           # optional: the load order
  expected.txt            # what uixl-cli mods must print
  build.txt               # optional: build the case against the game too; the report is part of the output
```

`py tests\test_cases.py --update` writes `expected.txt` from the current output; check the diff before you commit
it. The `.swf` files are made at test time.

The hooked code comes from two small mods in `tests\mods`. `py tests\hookmods.py` compiles them again after a change
(needs FFDec); their compiled code is in git, so the tests run without it.

Every new feature gets either a check in the examples (when an example shows it) or a small case of its own (edge
cases, conflicts, errors). Keep cases small.

## Tests in the game

When a change touches how the game plays a file, check it by hand in the game, with an example mod or a small mod of
your own. Such mods do not go into the repository; what they showed goes into [Game behavior](05-game-behavior.md).

Next: [Architecture](02-architecture.md).
