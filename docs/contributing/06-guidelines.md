# Guidelines

## Before a pull request

- `py tests\run_all.py --build` passes. For changes to formats, textures, the examples or the CLI's author tools also `--full`.
- A change of the runtime (`runtime\src`) comes with a new `runtime\uixl.abc` and `runtime_abc.cpp`
  (`py tools\build_runtime.py`), and a new runtime `VERSION` when mods can see the change.
- A change of the runtime must not break existing mods, see [The runtime](#the-runtime). Its build fails when a name in
  `runtime\api.txt` is gone. Parameters and behavior are not checked.
- A new feature has a test (a case in `tests\cases`, or a check in the test group that covers its area) and a
  section in the [modding documentation](../README.md#for-modders).
- Anything that depends on how the game loads or plays UI files was checked in the game, and
  [Game behavior](05-game-behavior.md) says so.

## Code

- Follow the [design rules](02-architecture.md#design-rules). A change that breaks one needs a good reason in the
  pull request.
- C++17, no dependencies beyond the standard library and, for the plugin only, the TW3SE header.
- Each source file starts with a comment on what it does and the formats it handles. Keep it current.
- Trailing comments of a block start in one column.
- A change to [shared code](02-architecture.md#shared-code) goes into
  [ItemXL](https://github.com/ShiftingPixel/TW3-ItemXL) as well, word for word.
- The version is set only in `plugin\src\version.hpp`; the runtime's in `Hooks.VERSION`,
  raised by one in a release that changes what mods can use of the runtime.

## The runtime

- Existing mods run with every newer runtime without being compiled again. So before you change a function, ask what they
  will get:
  - The same result (the function is faster or a bug is fixed): just change it.
  - The same result, but the function can do more (a new optional parameter, for example): change it and set its number
    in `runtime\api.txt` to the new runtime version. From then on, every newly compiled mod that uses the function needs
    this version, even if it does not use the new part.
  - A different result (a parameter is removed or means something else): keep the old function and add the new behavior
    under a new name or as an option that is off by default. A higher number in `api.txt` does not help here. It only
    stops new mods from running with an old UIXL, not old mods from running with a new one.
- Each class stands alone and has no look of its own. `style` is the only place for the game's look.
- A call that runs on every hook (`Hooks`) allocates nothing it can avoid: no closure per call, chains parsed once.
- Everything a mod passes in can be missing or of the wrong kind: check and leave quietly.
- Code must run in Scaleform, not only in Ruffle: a missing member is `undefined` there, not an error.

## Text

- Code, comments, documentation and report messages are in English.
- Report messages name the mod, the file, the class and the member, and say what happens next ("this document is
  skipped", "the original runs").
- Nothing in the repository refers to one machine or one mod setup: no personal paths, no third-party mods in tests
  or examples, no game code. Tests make what they need from the installed game.

## Documentation

- Pages follow the order of the [index](../README.md). Link related pages where a topic continues and end each page
  with a link to the next.
- Each page shows working YAML and AS3. Class and member names in examples are real ones of the game, checked with
  `uixl-cli show` or clearly invented ones (`mods.mymod.MyMod`).
- Output in examples (report lines, CLI output) is copied from a real run, not written by hand.
- What only the game shows is marked as tested in the game; what is derived from code is not presented as tested.

Next: [After a game update](07-game-updates.md).
