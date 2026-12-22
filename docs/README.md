# UIXL documentation

UIXL lets mods change The Witcher 3's interface by hooking methods of the game's UI code through YAML files. The
build at game start puts every mod's hooks into the UI files, so mods do not need to replace whole UI files and can
change the same menu side by side. The pages below explain the whole framework. Pick the part that matches what you
already know.

## For modders

Start here if you want to build mods with UIXL. The pages build on each other. Read them in order the first time.

| Page | What it covers |
|---|---|
| [Getting started](modding/01-getting-started.md) | Your first UIXL mod: folder, finding the method, the skeleton, code, compiling, checking, the report |
| [Concepts](modding/02-concepts.md) | The game's UI files, classes and copies, hooks, the base, the build at game start, the output mod, the runtime |
| [YAML format](modding/03-yaml-format.md) | Files and documents, `$code`, `swf`, `class`, `access`, `texture`, `$requires`, `$incompatible`, `$if`, `$after` |
| [Hooks](modding/04-hooks.md) | `!before`, `!after`, `!wrap`, `!replace`, `!add`; getters, setters, static methods, constructors, `override`; hooks inside a method |
| [Writing AS3](modding/05-writing-as3.md) | A mod's class, game objects, time instead of frames, which runtime class to use, text, errors, compiling |
| [WitcherScript](modding/06-witcherscript.md) | `Data.bind`, `!add`, `Data.call`, annotations, a round trip |
| [Graphics and textures](modding/07-graphics-and-textures.md) | Symbols from the mod's `.swf`, replacing the game's textures |
| [The runtime](modding/08-runtime.md) | For looking up: how each class of the runtime works, with all its functions and options |
| [Load order and compatibility](modding/09-load-order-and-compatibility.md) | Chains, conflicts, `mods.settings`, whole-file mods, classes in several files, game updates |
| [Report and console](modding/10-report-and-console.md) | The report, the TW3SE log, console commands, changes while the game runs, settings, crashes |
| [Command-line tool](modding/11-cli.md) | Every `uixl-cli` command, with examples |
| [VS Code](modding/12-vscode.md) | Completion and checks while you type |
| [Troubleshooting](modding/13-troubleshooting.md) | Common problems and what causes them |
| [Examples](modding/14-examples.md) | The example mods in this repository |
| [AI tools](modding/15-ai-tools.md) | Writing mods with AI assistants: what to give them, how to check the result |

## For authors of classic UI mods

For modders who made UI mods that replace whole `.redswf` files and for Flash developers new to the game. Read
[Getting started](modding/01-getting-started.md) first.

| Page | What it covers |
|---|---|
| [From whole-file mods](classic-ui-mods/01-from-whole-file-mods.md) | What changes, concepts side by side, moving a mod over, building on a whole-file mod |
| [Scaleform for Flash developers](classic-ui-mods/02-scaleform-for-flash-developers.md) | What differs from Flash Player, CLIK and the game's components, layout, tools |

## For contributors

How UIXL works inside, for anyone who wants to change or improve the code.

| Page | What it covers |
|---|---|
| [Building and testing](contributing/01-building-and-testing.md) | Requirements, paths, building the plugin and the runtime, the test suite, test cases |
| [Architecture](contributing/02-architecture.md) | The build from game start to output, the trampoline, hooks inside a method, the runtime |
| [Source tour](contributing/03-source-tour.md) | Every source file and runtime class and what it does |
| [File formats](contributing/04-file-formats.md) | Bundles, `.redswf`, SWF, ABC, textures |
| [Game behavior](contributing/05-game-behavior.md) | What was confirmed in the game and what the code relies on |
| [Guidelines](contributing/06-guidelines.md) | Conventions for changes and pull requests |
| [After a game update](contributing/07-game-updates.md) | What to check after a patch of the game, with `tests/test_game.py` |

## Outside this documentation

- The script extender UIXL runs on: [TW3SE](https://www.nexusmods.com/witcher3/mods/13837).
- The same approach for items, abilities, recipes and loot: [ItemXL](https://github.com/ShiftingPixel/TW3-ItemXL).
- Reading and compiling ActionScript: [JPEXS FFDec](https://github.com/jindrapetrik/jpexs-decompiler).
- The ActionScript 3 language and the Flash API: Adobe's ActionScript 3.0 reference; the AVM2 overview for the
  bytecode.
