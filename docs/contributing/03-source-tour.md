# Source tour

The C++ sources are in `plugin/src/`, the runtime's ActionScript in `runtime/src/uixl/`. `uixl.hpp` declares the core
and is the best place to start reading. Every `.cpp` file opens with a comment on what it does and the formats it
handles, and every runtime class with a comment on how a mod uses it.

## Entry points

| File | Content |
|---|---|
| `plugin.cpp` | the TW3SE plugin: `TW3SE_PluginLoad` (finds the folders, runs the build, logs), the console command `uixl`, the natives `UIXL_Log` and `UIXL_Typing`, `UIXL.ini` (`debug`, `stats`, `live`), the thread that watches the mods' files while the game runs |
| `cli.cpp` | `uixl-cli`: argument parsing and one function per command (`cmd_textures`, ...). The test helpers (`unpack`, `pack`, `tags`, `roundtrip-*`, `patch`, `runtime`, `yaml`) live here too |
| `version.hpp` | the version, the only place it is set |
| `version.rc` | the version resource of `UIXL.dll` and `uixl-cli.exe` (Windows: Properties → Details), with the numbers of `version.hpp` |

## The build

| File | Content |
|---|---|
| `build.cpp` | `build()`: stamp, mods, index, classes, checks (`suggest` for "did you mean"), hooks per file, report, output |
| `mods.cpp` | `load_mods`: the mods' YAML documents, `$requires`, `$incompatible`, `$if`, `$after`, the hooks they name; `read_mod_swf` reads a mod's `.swf` (its code and its symbols) |
| `modlist.cpp` | mod folders, load order from `mods.settings` and `$after`, the build stamp |
| `folders.cpp` | the game folder (`find_game`, `game_of_process`), `local_path` (`local_paths.json`), `module_folder`, `documents_folder`, `ini_value`, `move_output` (the finished build into the output folder) |
| `browse.cpp` | `UiIndex`: which copy of each UI file the game reads (the game's or a mod's bundle); `ui_read_abcs` |
| `typing.cpp` | reads what the player types during a text entry (`uixl.TextEntry`), also through input methods (Chinese, Japanese, Korean); only in the plugin |
| `script.cpp` | the generated `uixl.ws`: the runtime's log messages, the menus' keys turned off while `Input.capture` runs, the button hints of `KeyHints`, the notice after loading a save (errors, conflicts, incompatible mods, mods that need a newer UIXL) |

## Hooks

| File | Content |
|---|---|
| `hooks.cpp` | `patch_ui_file`: everything that goes into one file. `add_trampoline`, `add_constructor_hook`, `add_method` (`!add`), `add_accessors` (`uixl.Access`), `hook_chain` (the chain string the runtime reads), `locked_package` |
| `inner.cpp` | hooks inside a method (`parse_inner_key`, `inner_places`, `add_inner_hooks`) and `override` (`add_override`, which imports the inherited signature from the base class's block) |
| `graphics.cpp` | a mod's symbols: `mod_graphics` takes shapes, sprites, texts, buttons and bitmaps; `remap_graphics` gives them new character ids and rewrites every reference |
| `texture.cpp` | the textures of a `.redswf` (`swf_textures`), PNG reading and DXT encoding, `image_as_dxt`, `texture_chunk` |

## Formats

| File | Content |
|---|---|
| `redswf.cpp` | the `.redswf` container: a CR2W resource with the SWF and its textures |
| `swf.cpp` | SWF tags, `DefineSprite` as a nested list. Unknown tags (Scaleform's own too) pass through |
| `abc.cpp` | ABC, the AVM2 bytecode of a DoABC tag: read, change, write; an unchanged file writes the same bytes |
| `abc_code.cpp` | AVM2 instructions: decoding and a hash of a class that does not depend on where its names sit in the constant pools (fingerprints, `where`); `abc_prune` leaves out what a mod's code does not use (`compile`) |
| `deflate.cpp` | zlib compression for writing compressed SWF |
| `bundle.cpp` | reading `.bundle` files and their compressions (zlib, LZ4) |
| `pack.cpp` | writing `blob0.bundle` and `metadata.store` |
| `cr2w.cpp` | CR2W, the game's resource format |
| `yaml.cpp` | the YAML subset UIXL and [ItemXL](https://github.com/ShiftingPixel/TW3-ItemXL) use (`yaml_load_all`), read like PyYAML's SafeLoader: anchors, merge keys, tags (UIXL's are in `yaml_tag_known`, `mods.cpp`), flow style; limits against hostile input |

## Tools for authors

| File | Content |
|---|---|
| `author.cpp` | `compile_mod` (FFDec over a stub SWF, with the runtime's sources known), `new_hook` (the YAML line and the AS3 function with the method's signature) |
| `cli.cpp` | browsing (`list`, `classes`, `show`, `search`, `where`, `where-set`), `textures`, `check`, `schema` |

## Helpers

| File | Content |
|---|---|
| `util.cpp` | strings, hashes (`fnv1a64`, `crc32`), files (`read_file`, `write_file`, `make_dirs`), `parallel_for` |
| `runtime_abc.cpp` | the runtime as bytes, made by `tools/build_runtime.py`. Never edit it by hand |

## The runtime (`runtime/src/uixl`)

| Class | Content |
|---|---|
| `Hooks` | the entry of every trampoline: `call`, `before`, `after`, `site`, `filter`, `added`; parses and keeps chains, runs wraps on a stack, catches and reports errors, `debug` and `stats`; `VERSION` |
| `Access` | private and protected members through the generated accessors |
| `State` | fields of a mod on game objects (a weak dictionary) |
| `Data` | `bind` (value storage → function), `call` (event to WitcherScript) |
| `Log` | messages as the event `OnUixlLog` of a UI object. A sender off the screen is replaced by the last one on it |
| `Frame` | work on the next frames or by time |
| `Pixel`, `Place`, `Screen`, `Text` | drawing and layout of a mod's own elements |
| `TextEntry` | typing into a field: caret, selection, drawing. The keys come from `typing.cpp` |
| `ImeChoices` | the list of words an input method offers during a text entry; internal, not for mods |
| `Ticker` | the one frame listener that everything watching an element shares, such as `Pixel.keep` and `Place.follow` |
| `Input`, `Control`, `Focus` | input and controls for a mod's own elements |
| `KeyHints` | a mod's button hints in the bar at the bottom, through `uixl.ws`, or in a popup's own bar |
| `style/Game` | the game's look, optional |

## Outside the sources

| Path | Content |
|---|---|
| `plugin/build.bat` | the build with Zig |
| `tools/build_runtime.py` | compiles the runtime with FFDec into `runtime/uixl.abc` and `runtime_abc.cpp`, and keeps `runtime/api.txt` (what came with which runtime version) |
| `tools/as3build.py` | compiles the runtime with FFDec, and the test mods with `uixl-cli compile` |
| `tools/abcfile.py` | an ABC reader and writer in Python, for the tests |
| `tools/paths.py` | finds the game and the tools ([Building and testing](01-building-and-testing.md#paths)) |
| `tools/local_paths.py` | `local_paths.json` and finding the game (shared with ItemXL) |
| `tests/gamecheck.py` | the parts of `test_game.py` shared with ItemXL |
| `tests/` | the test suite |
| `examples/` | the example mods and `build_examples.py` ([Examples](../modding/14-examples.md)) |

Next: [File formats](04-file-formats.md).
