# Command-line tool

`uixl-cli.exe` has the same core as `UIXL.dll`: it reads the game's UI files and the mods the same way, and its
`check` runs the same checks as the build at game start. It is the tool for looking up the game's UI code, starting
a hook, compiling and checking a mod. Run it without arguments for the list of commands.

It is on every [GitHub release](https://github.com/ShiftingPixel/TW3-UIXL/releases), built there from the release's
source, or you build it yourself with `plugin\build.bat cli` ([Getting the CLI](01-getting-started.md#getting-the-cli)).
The `UIXL.dll` on Nexus Mods is only for players.

## Options

| Option | Effect |
|---|---|
| `--game <folder>` | the game folder. Without it, the CLI looks in `local_paths.json`, then in the folders above the tool, then for GOG or Steam |
| `--mods <folder>` | the mods folder to read (default `<game>\Mods`); `none` reads the game alone |
| `--settings <mods.settings>` | the `mods.settings` that sets the load order. Without it, the mods are sorted by name |

The browsing commands read the files **as the game reads them**: mods in load order over the game. With
`--mods none` you see the game's own files, which is what a mod should expect at least.

## Browsing

### `list`

```
uixl-cli list
```

Every UI file, where it comes from (the game or a mod) and its path:

```
hud              game               gameplay\gui_new\swf\hud\hud.redswf
panel_inventory  modOtherInventory  gameplay\gui_new\swf\inventory\panel_inventory.redswf
...
```

The first column is the name you use under `swf` in a YAML file.

### `search`

```
uixl-cli search <text>
```

Classes and members whose name contains the text, with the file they are in:

```powershell
uixl-cli search QuestTracker
```

```
panel_worldmap  red.game.witcher3.menus.worldmap.HubMapQuestTracker
panel_worldmap  red.game.witcher3.menus.worldmap.HubMapQuestTracker  mcHubMapQuestTrackerQuest
...
```

### `classes`

```
uixl-cli classes <file>
```

The classes of one file, for example `hud`.

### `show`

```
uixl-cli show <file> <class>
```

The members of a class with the key a YAML file uses, their kind, visibility and signature:

```
red.game.witcher3.menus.mainmenu.IngameMenu < red.core.CoreMenu   in panel_ingamemenu (from game)
  key                                kind     access               signature
  menuListModule                     var      public               :SimpleListModule
  txtVersion                         var      public               :TextField
  configUI                           method   protected  override  ():void
```

`< red.core.CoreMenu` is the base class. Its members are inherited (`override <name>` hooks an inherited method).

### `where`

```
uixl-cli where <class>
```

Every file that defines a class and which copies are equal:

```
copy 1  [3a42cb5bbc732a89]  10 files:
  panel_character_dupe
  panel_inventory (modOtherInventory)
  ...
copy 2  [47de483c9a8d0f44]  42 files:
  panel_alchemy
  ...
```

Copies with the same hash have the same code. A hook under `"*"` reaches all of them; under one file name only that
file's.

### `where-set`

```
uixl-cli where-set <file> <name> [--class <text>]
```

The methods that set the field `<name>`, or the position, size, scale, visibility or alpha of the object read under
that name. It answers "who moves this element?", the first question of a layout fix:

```powershell
uixl-cli where-set panel_worldmap mcBackground --class QuestTracker
```

```
panel_worldmap (from game): where mcBackground is set
  red.game.witcher3.menus.worldmap.HubMapQuestTracker.setCurrentQuest sets mcBackground.width, mcBackground.x
  red.game.witcher3.menus.worldmap.HubMapQuestTrackerNewQuestRenderer.setData sets mcBackground.width, mcBackground.x
  ...
```

`--class` limits the answer to classes whose name contains the text.

### `unpack`

```
uixl-cli unpack <file> <out.swf>
```

Writes the SWF of a UI file as the game reads it, uncompressed, for FFDec. `<file>` is a name (`hud`) or the path of
a `.redswf`. Then:

```powershell
ffdec-cli -selectclass red.game.witcher3.hud.Hud -export script out hud.swf
```

### `textures`

```
uixl-cli textures <file> [--export <folder>]
```

The textures of a file: `.dds` name, size, format and the images the SWF makes of them. `--export` writes each as a
DDS that image tools read ([Graphics and textures](07-graphics-and-textures.md#textures)).

## Writing a mod

### `new`

```
uixl-cli new <file> <class> <method> [--kind after] [--mod <name>] [--out <mod folder>]
```

The YAML line and the AS3 function of a hook, with the method's signature:

```powershell
uixl-cli new hud red.game.witcher3.hud.Hud configUI --kind after --out Mods\modMyMod
```

writes `uixl\mymod.yaml` and `src\mods\mymod\Mymod.as` (named after the mod folder). Run it again for more hooks: the
function is added to the `.as` file. For an existing YAML file it prints the line to add. Kinds: `before`, `after`,
`wrap`, `replace`, `add`.

For a [place inside a method](04-hooks.md), give the whole key in quotes: `"configUI call dispatchEvent"` with
`before`, `after`, `wrap` or `replace`, `"configUI read SPEED"` or `"configUI write SPEED"` with `filter`, and
`"configUI const 30"` with `set`. `set` writes only the YAML line, with the old value to replace.

### `compile`

```
uixl-cli compile <source folder> <out.swf> [--ffdec <ffdec-cli.exe>] [--runtime <n>]
```

Compiles the mod's AS3 into its `.swf` with FFDec. UIXL's runtime classes (`uixl.*`) are known to it. FFDec is found
through `--ffdec`, the environment variable `UIXL_FFDEC`, `FFDEC` in `local_paths.json` (see
[Getting the CLI](01-getting-started.md#getting-the-cli)) or a folder `ffdec` next to `uixl-cli.exe`. Errors name the
file and the line.

The command also finds out which version of UIXL's [runtime](08-runtime.md#versions) your mod needs. It looks for the
runtime classes and members that your code uses, prints the version and stores it in the `.swf`.

The version can be too low if your code uses an object of the runtime but never names its class, for example a
`uixl.Control` in an untyped variable. In that case, set the version yourself with `--runtime <n>`.

### `check`

```
uixl-cli check <mod folder>
```

Runs every check of the build against the game and the mods next to it, without writing anything into the game. It
reads only the UI files the mod hooks, with every other mod's hooks in them. It prints the report of that build and
ends with exit code 1 if the mod has an error or a conflict, so it also works in a build script.

### `schema`

```
uixl-cli schema [<out.json>] [--vscode <folder>]
```

Writes the JSON schema for [VS Code](12-vscode.md): every UI file, class and member of your game and mods.
With `--vscode`, it goes into `<folder>\.vscode` together with a `settings.json` that uses it, unless one exists.

## The whole build

### `build`

```
uixl-cli build --mods <folder> --out <mod folder> [--force]
```

Runs the same build as UIXL does when the game starts, but without starting the game: reads the mods in `<folder>`
and writes the output into `<mod folder>`, with its report. `--force` builds even when the stamp says nothing
changed. Use it to test a set of mods or to look at the report before you start the game.

### `mods`

```
uixl-cli mods <mods folder>
```

The mods' UIXL files as UIXL reads them: their order, code, hooks and errors, without building.

## Other commands

### `version`

```
uixl-cli version
```

Prints UIXL's version.

### Commands for tests

`yaml`, `pack`, `tags`, `roundtrip-redswf`, `roundtrip-abc`, `runtime`, `patch` and `pack-content` exist for the test
suite. See [Building and testing](../contributing/01-building-and-testing.md).

Next: [VS Code](12-vscode.md).
