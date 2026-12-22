# UIXL

UIXL is a modding framework for the interface of The Witcher 3. Mods hook methods of the game's UI code (ActionScript
3 in the `.redswf` files) through YAML files and bring their own code, graphics and textures. UIXL puts every mod's
hooks into the UI files when the game starts, so mods do not need to replace whole UI files and can change the same
menu side by side.

UIXL runs as a plugin for the [Witcher 3 Script Extender (TW3SE)](https://www.nexusmods.com/witcher3/mods/13837).
It does for the interface what [ItemXL](https://github.com/ShiftingPixel/TW3-ItemXL) does for items, abilities,
recipes and loot.

## Download and installation

### Players

Download the compiled UIXL plugin from [Nexus Mods](https://www.nexusmods.com/witcher3/mods/15943) and follow the
installation instructions on that page.

### Mod authors and developers

To get the source code, open this GitHub repository's **Code** menu and choose **Download ZIP**. Extract the source,
then follow [Building and testing](docs/contributing/01-building-and-testing.md) to install the build requirements and
compile UIXL with `plugin\build.bat`.

The source ZIP does not contain the compiled plugin or the TW3SE SDK. This SDK must be placed in `third_party\TW3SE-SDK`
before building: either the SDK that comes with TW3SE or the source of the
[TW3SE repository](https://github.com/MaximdeWinter/TW3SE), which has the same `include` and `tools` folders. You do not
need Git to download or build the source this way.

## What UIXL does

- Hooks any method of the game's UI classes: before, after, around (`!wrap`) or instead of it, also getters, setters,
  constructors, static and private methods, and single places inside a method.
- Adds new methods that WitcherScript can call, and passes data both ways between WitcherScript and Flash.
- Takes graphics from the mod's `.swf` and replaces the game's UI textures with PNG or DDS images.
- Builds on top of whole-file UI mods instead of replacing them.
- Gives mods a runtime of small helpers: private members, state of their own, sharp lines in the scaled menus,
  placing next to the game's elements, keyboard and gamepad input, buttons, focus groups and text fields, the game's
  look.
- Reports conflicts, errors and hooked methods that changed after a game update. A mod can name mods it does not
  work with, and the notice in the game tells the player which two clash.
- Watches the mods' files while the game runs: when you save a YAML or `.swf` in your editor, UIXL checks it and
  logs the errors at once, without waiting for the next game start.
- Includes a command-line tool for looking up the game's UI code, starting a hook, compiling and checking a mod, and a
  VS Code schema.

UIXL writes its result into its own output mod (`Mods\mod00000_UIXL`). It does not modify the installed game files,
and it never rewrites the game's code. Hooks are added next to it.

## Example

```yaml
$code: mymod.swf
swf:
  panel_ingamemenu:
    class:
      red.game.witcher3.menus.mainmenu.IngameMenu:
        configUI: !after mods.mymod.MyMod.afterConfigUI
```

```actionscript
package mods.mymod
{
    import flash.text.TextField;

    import uixl.Place;
    import uixl.style.Game;

    public class MyMod
    {
        public static function afterConfigUI(self:Object):void
        {
            var line:TextField = new TextField();
            Game.textLike(line, self.txtVersion);
            line.text = "Hello from UIXL";
            self.addChild(line);
            Place.below(line, self.menuListModule, 20);
        }
    }
}
```

## Documentation

The [documentation](docs/README.md) has three parts:

- **For modders:** from [your first mod](docs/modding/01-getting-started.md) to hooks, WitcherScript,
  [the runtime's classes](docs/modding/08-runtime.md) and troubleshooting.
- **For authors of classic UI mods:** how a whole-file mod
  [maps to UIXL](docs/classic-ui-mods/01-from-whole-file-mods.md) and what differs in Scaleform.
- **For contributors:** [building and testing](docs/contributing/01-building-and-testing.md), architecture, file
  formats and what was confirmed in the game.

The [example mods](docs/modding/14-examples.md) are small, commented mods to learn from.

What changed in each version: [Changelog](CHANGELOG.md).

## Limitations

- Timelines of the game's existing sprites (animations) are not changed.
- Files from mod.io always win over normal mods. UIXL cannot hook those copies.
- A change to a mod reaches the game at its next start. While the game runs, UIXL checks changed files and logs the
  result.
- UIXL does not decompile or ship the game's code. To read it, decompile it on your machine with FFDec.

## Use of AI

Parts of UIXL, its code and documentation, were written with the help of AI tools. The results were checked with the
automated tests and by hand in the game.

## Acknowledgements

UIXL was inspired by Cyberpunk 2077 modding, where most interface mods hook the game's UI scripts with redscript and
build new elements in code instead of replacing whole UI files. It builds on what
[Smooth UI Remastered](https://github.com/exscape/SmoothUIRemastered) (MIT) found out about the game's `.redswf` files.

Thanks to [MaximDeWinter](https://www.nexusmods.com/profile/MaximDeWinter) for creating and maintaining the
[Witcher 3 Script Extender](https://github.com/MaximdeWinter/TW3SE).
