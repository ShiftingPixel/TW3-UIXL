# Architecture

UIXL is one C++17 core compiled into two programs, the TW3SE plugin `UIXL.dll` and the command-line tool
`uixl-cli.exe`, plus an ActionScript 3 runtime (package `uixl`) that UIXL puts into every hooked UI file. Everything
that writes output happens in `build()` (`build.cpp`). The plugin and the CLI set its options and show its result.

## Plugin start

TW3SE calls `TW3SE_PluginLoad` (`plugin.cpp`) on the game's main thread before the engine starts up, so the build is
done before the game reads its mods. The plugin finds the game folder, the `Mods` folder and `mods.settings`, registers
the console command `uixl` and the native `UIXL_Log`, runs `build()`, logs one line with the timings and starts the
thread that watches the mods' files. A failed build never stops the game, which then starts with the last output that
was written.

## The build

```
stamp ─▶ mods ─▶ index of the UI files ─▶ classes ─▶ checks ─▶ hooks per file ─▶ write
```

1. **Stamp:** `build()` lists the game's bundles, every mod's bundles and `uixl` folder, `mods.settings`, UIXL's own
   binary and the runtime, all with sizes and times. The files in the output's `content` are on the list too. If the
   list equals `uixl.stamp` in the output, nothing changed and the build ends. Each folder is listed once. The lists are
   reused below.
2. **Mods:** Each mod's YAML files are read in load order (`modlist.cpp`, `yaml.cpp`) and turned into hooks
   (`mods.cpp`), with `$requires`, `$incompatible`, `$if` and `$after` resolved, and the `.swf` files of `$code`
   loaded.
3. **Index:** UIXL finds out which copy of each UI file the game reads, the game's or a mod's (`browse.cpp`). That
   copy is the base of every file a mod hooks. Only the files that are hooked are read and unpacked.
4. **Classes:** The ABC of each hooked file is parsed (`abc.cpp`) to find classes, members and signatures, and the
   other files that define the same classes (for the "defined in N other files" warning).
5. **Checks:** Every hook is checked against its base. The class and the member have to exist, the kind has to fit the
   member, and the function's signature has to take what the hook passes. A locked package and an `!add` whose name is
   taken are errors; two `!replace` on one method are a conflict. UIXL also notices when the base changed a hooked
   method (fingerprints, `abc_code.cpp`). A mod with an error is left out with all its hooks; the
   others are built. Every hook is checked, so the report lists all errors at once.
6. **Hooks:** Each file gets trampolines in the hooked methods, hooks inside methods and accessors for `uixl.Access`
   (`hooks.cpp`, `inner.cpp`), the runtime and the mods' code as DoABC tags of their own, and the mods' symbols
   (`graphics.cpp`) and textures (`texture.cpp`). The SWF is written again (`swf.cpp`), compressed (`deflate.cpp`) and
   put back into the `.redswf` (`redswf.cpp`).
7. **Write:** The output is written into `<output>.tmp` first and then moved file by file into `mod00000_UIXL`. It
   consists of `blob0.bundle` and `metadata.store` (`pack.cpp`), the report, the stamp, the fingerprints and `uixl.ws`
   (`script.cpp`). A file that cannot be moved is copied. If a file of the output is locked, none is replaced
   (`move_output`). Stale files of older builds are removed only after that succeeded. With no hook at all the output
   has no content.

The UI files are independent of each other, so steps 4 to 6 read, check and patch them on several threads
(`parallel_for` in `util.cpp`, one per logical processor). Each thread fills only its own file's slot, and the results
are taken in the same order as with one thread: the output is the same, byte for byte. The check while the game runs
(below) uses one thread.

## The trampoline

A hooked method M of class C:

1. The trait M is renamed `uixl$orig$<C>$M`, in a private namespace of its own, without `override` and with dispatch
   id 0. Its body stays byte for byte. The class is part of the name (dots become `_`) because base and derived class
   can both be hooked: a player that compares private namespaces by name would otherwise call the derived class's
   original for both, and its `super` call would never end.
2. A new method with M's signature goes in under the old name, with the old trait's attributes. It pushes the chain
   (a string naming the hooks), `this`, the bound original and the arguments as an array, and calls
   `uixl.Hooks.call`. It returns what that returns, coerced to M's return type.

A chain with only `!before` and `!after` and no `...rest` takes a shorter way: the trampoline calls `Hooks.before`,
the original directly and `Hooks.after`, without binding the original.

No existing bytecode is decoded or changed for a trampoline. Constructors get an `!after` call before each of their
returns. `override <name>` adds a method that calls `super` and then hooks it like any method.

## Hooks inside a method

`inner.cpp` replaces single instructions of a method: a call with a fixed name, a read or write of a field, a
constant. Each place becomes a short sequence that stores the operands in two new registers and calls
`uixl.Hooks.site` (calls) or `uixl.Hooks.filter` (fields). Constants are replaced by the new value without the
runtime. The places are found in the method as it is before UIXL changes it. `#n` picks one of them.

## The runtime

`runtime\src\uixl` is ActionScript, compiled by `tools\build_runtime.py` into `runtime\uixl.abc` and embedded in the
plugin (`runtime_abc.cpp`). UIXL adds it to every hooked file as a DoABC tag of its own.

`uixl.Hooks` parses a chain once and keeps it. Wraps run one after the other by their level, with one record per
running wrap on a stack, so there is no closure per call. Errors of a mod's function are reported and never stop the game's code;
if a wrap or replace failed before the original ran, the original runs then. The other classes (`Access`, `State`,
`Data`, `Log`, `Pixel`, `Place`, `Input`, `Control`, `Focus`, ...) are helpers for mods. Each stands alone.

Messages of the runtime (`uixl.Log`) go to WitcherScript as the event `OnUixlLog` of the sending UI object.
`uixl.ws`, written by every build, catches that event on the HUD, its modules, menus and popups, and writes the text
to the TW3SE log through the native `UIXL_Log` of the plugin. It also takes `OnUixlCapture` of `uixl.Input.capture`:
while a capture runs, the menus' `OnInputHandled`, the common menu's hotkeys and the menu's navigation are off.
A popup (`CR4PopupBase`) counts its captures itself, because it can be open without a menu.
The glossary's menus are in a second frame with keys of its own (`panel_glossary_main`): when a mod
takes keys (`Input.capture`, `TextEntry`, `Focus`, `KeyHints`), the build adds a hook of UIXL's own there
(`uixl.Input.frame`). It consumes the keys that `uixl.ws` names in the frame's field `uixlCapture`: all during a
capture, else those of the mods' hints.
`OnUixlText` and `OnUixlKeyboard` serve `uixl.TextEntry`: the plugin's native `UIXL_Typing` reads the keyboard through a
message hook while an entry runs, and the answers go into a text field of the runtime. The messages of input methods
(Chinese, Japanese, Korean) are taken by a window procedure in front of the game's. It is there during every entry,
whatever the keyboard language is, because the player may switch to an input method at any time. The game leaves input
methods turned off, so UIXL turns them on when an entry starts and after such a switch.
`OnUixlKeyHint` and `OnUixlKeyHints` bring the hints of `uixl.KeyHints`: `uixl.ws` shows them in the frame's bar, instead
of the menu's or with them, in a wrap of `UpdateInputFeedback`. One rule (`UixlHasHint`) decides which of the menu's
hints are left out and which ones `OnInputHandled` ignores, so the bar never shows a key that does nothing.
A popup has its bar in its own file. When a mod that takes keys hooks a popup, the build adds two hooks of UIXL's own to
that file's `ModuleInputFeedback`: `uixl.KeyHints.barList` changes what the bar shows, not its lists, so the popup may
refill them at any time. `uixl.KeyHints.barAction` keeps the bar from acting on the mods' keys.
`uixl.Focus` takes its keys from the frame with hints without text.
`OnUixlScreen` asks for the screen's resolution (`uixl.Pixel`): the answer is the position of a child the runtime adds
to the movie's root for the question, so it is there when the event returns.

## Checks while the game runs

After the start's build, the plugin starts a thread at the lowest priority. It lists no folder and only asks once a
second for the size and date of exactly the files the start's build read. When one changed and stayed the same for a
moment, it runs the build's checks with nothing written and logs the result (`live: ...`). That check reads and
patches only the UI files the changed mods hook (`BuildOptions::only_mods`), on the watching thread alone. All files
on one thread of low priority would take a minute while the game runs. Three looks in a row that
each use more than 50 ms of the thread's CPU time turn off the watching for the session. The time on the clock does
not count, because a thread of the lowest priority waits while the game is busy. `UIXL.ini` `live=0` keeps the
watching off from the start. `/uixl reload` lists the folders once, so new files are seen.

The game's UI files are not replaced while the game runs, because the game keeps them open. Changes take effect at the next
start.

## Plugin and command-line tool

| | `UIXL.dll` | `uixl-cli.exe` |
|---|---|---|
| entry | `plugin.cpp` | `cli.cpp` |
| build | at game start | `uixl-cli build`, `uixl-cli check` |
| extra | console command, log through TW3SE, checks while the game runs | browsing (`list`, `show`, `where`, ...), `new`, `compile` (`author.cpp`), `schema`, format helpers for tests |

Only `plugin.cpp` includes the TW3SE header. Everything else builds without the SDK.

## Shared code

These files are shared by ItemXL and UIXL:

| File | What |
|---|---|
| `util.cpp` | strings, hashes, files, threads |
| `bundle.cpp` | reading the game's bundles |
| `yaml.cpp` | YAML |
| `cr2w.cpp` | the CR2W resource format |
| `pack.cpp` | writing a bundle with its `metadata.store` |
| `modlist.cpp` | the mod folders and the load order as the game reads them |
| `folders.cpp` | the game folder, `local_paths.json`, Documents, `.ini` files, the finished build into the output |
| `tools/local_paths.py` | `local_paths.json` and finding the game, for the tests and tools |
| `tests/gamecheck.py` | the game's version and what our script uses of the game's, comparing with `tests/game_baseline.txt` |

They are kept the same in both repositories, comments included. Only the namespace and the project's header
(`itemxl.hpp`, `uixl.hpp`) differ. A change to one of them is made in both, word for word. Both test suites run before
it is committed.

Each project keeps its own plugin (`plugin.cpp`: the names, the console command, what it watches while the game
runs), its CLI commands, its tests and test cases, its documentation and its release workflow. These look alike in
both, and a change that fits both is made in both, but they are not kept word for word.

## Design rules

- The game's files are never changed; output goes only into `mod00000_UIXL`.
- The game's bytecode stays as it is: hooks are added next to it, never by rewriting a method's body (hooks inside a
  method replace single instructions, nothing else).
- The result depends only on the inputs and their order; the same inputs give the same bytes.
- A broken mod must not break the others: errors are collected, the build goes on.
- A mod's error at run time must not break the game's code: the runtime catches it.
- What the game does with a file is confirmed in the game before code relies on it
  ([Game behavior](05-game-behavior.md)).

Next: [Source tour](03-source-tour.md).
