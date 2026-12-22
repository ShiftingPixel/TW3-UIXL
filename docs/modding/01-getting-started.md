# Getting started

This page takes you from nothing to a working UIXL mod: a line of text in the pause menu. It assumes you can install
Witcher 3 mods by hand and have written a little code before. You do not need Adobe Animate, REDkit or a copy of
the game's UI files.

## What you need

- The Witcher 3 Remastered, game version 5.0 or later
- [TW3SE](https://www.nexusmods.com/witcher3/mods/13837), The Witcher 3 Script Extender, 1.2.0 or newer
- `UIXL.dll` in `<game>\bin\x64_dx12\tw3se\plugins\`
- [`uixl-cli.exe`](11-cli.md): to look up the game's UI code, start a hook, compile and check a mod. Download it
  from GitHub, see [Getting the CLI](#getting-the-cli)
- [JPEXS FFDec](https://github.com/jindrapetrik/jpexs-decompiler) (free, needs Java): compiles your ActionScript and
  lets you read the game's
- A text editor. [VS Code](12-vscode.md) is recommended: UIXL gives it a schema with completion and checks.

Players of your mod need TW3SE, UIXL and your mod folder. They do not need FFDec or the CLI.

## Getting the CLI

Download `uixl-cli.exe` from the [latest release](https://github.com/ShiftingPixel/TW3-UIXL/releases/latest) on
GitHub. GitHub builds it from the release's source code. Its SHA-256 is next to it, and
`gh attestation verify uixl-cli.exe --repo ShiftingPixel/TW3-UIXL` checks that it was built there.

The CLI finds the game through Steam or GOG, or when `uixl-cli.exe` is somewhere inside the game folder. If the game is
elsewhere, pass its folder with `--game`. FFDec is passed with `--ffdec`. You can also put both paths into a
`local_paths.json` next to `uixl-cli.exe` or in the folder you run it from:

```json
{
  "GAME": "D:/Games/The Witcher 3",
  "FFDEC": "C:/Tools/ffdec/ffdec-cli.exe"
}
```

To build it yourself instead:

1. Install Python 3 and the C++ compiler with `python -m pip install --user ziglang` and clone the
   [repository](https://github.com/ShiftingPixel/TW3-UIXL).
2. In the repository, run `py tools\paths.py`. It finds the game, prints what it found and writes
   `local_paths.json`. Put the path of `ffdec-cli.exe` into its `FFDEC` and correct `GAME` if needed.
3. Run `plugin\build.bat cli`. It writes `uixl-cli.exe` into `plugin\out\`, which reads the same `local_paths.json`.

[Building and testing](../contributing/01-building-and-testing.md) has the details, for when you want to change UIXL
itself.

## 1. Make the mod folder

A UIXL mod is an ordinary Witcher 3 mod folder with a `uixl` folder inside. You can make it by hand or let
[`uixl-cli new`](11-cli.md#new) make it with a first
hook (step 3 shows how). It looks like this:

```
<game>\Mods\
  modMyFirst\
    uixl\
      myfirst.yaml              # the hooks: which method of which game class calls which function
      myfirst.swf               # the mod's compiled ActionScript 3 ($code in the YAML)
    src\
      mods\myfirst\Myfirst.as   # the sources; not read by the game or UIXL, keep them anywhere
    content\scripts\local\      # optional: a WitcherScript side
```

The folder name has to start with `mod`, as for every Witcher 3 mod. Every `*.yaml` file in `uixl\` and its
subfolders is read. If you use a mod manager, the same layout goes into the mod it installs.

## 2. Find the method

The game's interface is a set of Flash files (`hud`, `panel_inventory`, `panel_ingamemenu`, ...), each with its
ActionScript classes. A hook names a file, a class and a method. The CLI finds them:

```powershell
uixl-cli list                       # every UI file and where it comes from
uixl-cli search IngameMenu          # classes and members whose name contains the text
uixl-cli classes panel_ingamemenu   # the classes of one file
uixl-cli show panel_ingamemenu red.game.witcher3.menus.mainmenu.IngameMenu
```

`show` prints the members with the key a YAML file uses for each, their visibility and signature:

```
red.game.witcher3.menus.mainmenu.IngameMenu < red.core.CoreMenu   in panel_ingamemenu (from game)
  key                                kind     access               signature
  menuListModule                     var      public               :SimpleListModule
  txtVersion                         var      public               :TextField
  configUI                           method   protected  override  ():void
  ...
```

Almost every menu and module of the game builds itself in `configUI`. A hook that runs after it finds everything in
place, which makes it the usual starting point.

To see what a method does, read its code. UIXL does not ship game code. Decompile it on your machine:

```powershell
uixl-cli unpack panel_ingamemenu panel_ingamemenu.swf
ffdec-cli -selectclass red.game.witcher3.menus.mainmenu.IngameMenu -export script out panel_ingamemenu.swf
```

`unpack` writes the file as the game reads it, including a mod's copy if one replaces it. You can also open the
`.swf` in FFDec's window and browse it under `scripts`.

## 3. Make the skeleton

```powershell
uixl-cli new panel_ingamemenu red.game.witcher3.menus.mainmenu.IngameMenu configUI --kind after --out Mods\modMyFirst
```

This writes two files, named after the mod folder. `uixl\myfirst.yaml`:

```yaml
$code: myfirst.swf
swf:
  panel_ingamemenu:
    class:
      red.game.witcher3.menus.mainmenu.IngameMenu:
        configUI: !after mods.myfirst.Myfirst.afterConfigUI
```

and `src\mods\myfirst\Myfirst.as` with an empty function of the right signature. Run `new` again for more hooks:
the function is added to the `.as` file, and for an existing YAML file it prints the line to add. `self` is the menu
object. The method's arguments follow it (`configUI` has none).

## 4. Write the code

Fill in the function. This one puts a line of text under the menu's list, in the font of the menu's version line:

```actionscript
package mods.myfirst
{
    import flash.display.DisplayObjectContainer;
    import flash.text.TextField;
    import flash.text.TextFieldAutoSize;

    import uixl.Place;
    import uixl.style.Game;

    public class Myfirst
    {
        // !after IngameMenu.configUI: the menu is built
        public static function afterConfigUI(self:Object):void
        {
            var menu:DisplayObjectContainer = self as DisplayObjectContainer;
            if (!menu || !self.menuListModule) return;   // another mod changed the menu: do nothing

            var line:TextField = new TextField();
            line.autoSize = TextFieldAutoSize.LEFT;
            line.selectable = false;
            Game.textLike(line, self.txtVersion);        // the game's font, size and colour
            line.text = "Hello from UIXL";
            menu.addChild(line);
            Place.below(line, self.menuListModule, 20, Place.START);
        }
    }
}
```

Three habits are worth taking from the start:

- **Use game objects untyped**, because your code cannot import the game's classes. `self` is an `Object`
  ([Writing AS3](05-writing-as3.md)).
- **Leave quietly when something is missing**, because another mod may have changed the same menu.
- **Place relative to the game's elements** (`uixl.Place`), not at fixed numbers: resolutions, aspect ratios and
  other mods move them ([The runtime](08-runtime.md#drawing-and-placing)).

## 5. Compile

```powershell
uixl-cli compile Mods\modMyFirst\src Mods\modMyFirst\uixl\myfirst.swf --ffdec "<path>\ffdec-cli.exe"
```

FFDec compiles the sources. UIXL's own classes (`uixl.*`) are known to it. Instead of `--ffdec`, you can set the
environment variable `UIXL_FFDEC` or put FFDec into a folder `ffdec` next to `uixl-cli.exe`. Errors name the file and
line. The Harman AIR SDK (`mxmlc`) works too. UIXL only needs a `.swf` with the mod's classes.

## 6. Check

```powershell
uixl-cli check Mods\modMyFirst
```

runs every check of the game's build against the game and the mods next to it, without writing anything: missing
files, classes and methods (with suggestions for typos), wrong function signatures, locked packages, conflicts with
other mods. It ends with exit code 1 if an error or a conflict names your mod.

## 7. Start the game

UIXL runs when the game starts. It notices that a mod changed, puts every mod's hooks into the UI files they name
and writes the result into its own output mod, `Mods\mod00000_UIXL`. The game then loads those files instead of its
own. If nothing changed since the last start, UIXL keeps the output. That check takes less than a second. A
build after a change takes a few seconds, about 2 s for the seven example mods on a laptop processor with 16 threads.

Open the pause menu. Under the menu's list is the line your mod adds in step 4, "Hello from UIXL".

## 8. Read the report

Open `Mods\mod00000_UIXL\uixl_report.txt`. Your file and hook are listed:

```
mods with UIXL files, chain order (winner first): modMyFirst

files written: 1
  panel_ingamemenu  gameplay\gui_new\swf\mainmenu\panel_ingamemenu.redswf  (base: the game)
    red.game.witcher3.menus.mainmenu.IngameMenu.configUI
      modMyFirst  !after  mods.myfirst.Myfirst.afterConfigUI
```

Further down it lists conflicts, errors and warnings. In the game, the TW3SE console (F2, Console tab) shows the same
with `/uixl report`. If your function throws, the TW3SE log (`<game>\bin\x64_dx12\tw3se\tw3se.log`) has a
`[UIXL] [runtime]` line with the mod, the function and the error, and the game's code goes on. See
[Report and console](10-report-and-console.md).

## Where to go next

- [Concepts](02-concepts.md) explains what UIXL does with your files, which helps when something does not work.
- [Hooks](04-hooks.md) and [Writing AS3](05-writing-as3.md) cover everything a hook can do.
- [WitcherScript](06-witcherscript.md) shows how a mod talks to the game's scripts.
- [Examples](14-examples.md) lists small, complete mods in this repository to read and build on.
