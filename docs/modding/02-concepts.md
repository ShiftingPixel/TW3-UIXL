# Concepts

This page explains what UIXL does with your files. Knowing it makes the report and most problems easy to understand.

## The game's interface

The menus, the HUD and the popups of The Witcher 3 are Flash movies played by Scaleform, a Flash player built into
the engine. Each is a **UI file**: a `.redswf` in the game's bundles (`gameplay\gui_new\swf\...`) that holds a SWF
with its graphics and its ActionScript 3 code, plus the textures the SWF uses. `uixl-cli list` names them by their
short name:

| Name | What it is |
|---|---|
| `hud` | the HUD frame; its modules are files of their own (`hud_minimap2`, `hud_quests`, `hud_wolfstatbars`, ...) |
| `panel_inventory`, `panel_character`, `panel_worldmap`, `panel_meditation_clock`, `panel_glossary_*`, ... | the menus |
| `panel_ingamemenu`, `panel_mainmenu` | the pause menu and the main menu |
| `popup_loot`, `popup_message`, `popup_item_selection`, ... | the popups |
| `gwint_game`, `deck_builder` | Gwent |
| `loadingscreen`, `panel_loading_*`, `fonts_*`, ... | loading screens, fonts and other files |

WitcherScript drives these files: it opens a menu, sends it data, and receives its events. The ActionScript side
draws, lays out, and handles the mouse, keyboard and gamepad. UIXL works on the ActionScript side and gives it a
simple way to talk to WitcherScript ([WitcherScript](06-witcherscript.md)).

## Classes and copies

The game's ActionScript lives in classes with long names, such as `red.game.witcher3.hud.Hud` or
`red.game.witcher3.menus.inventory_menu.MenuInventory`. Each UI file carries **its own copy** of every class it uses.
`SlotBase`, the class of one inventory slot, exists in dozens of files, and the copies are not always the same:
a menu built later may have a newer version.

A hook therefore names the file and the class:

```yaml
swf:
  panel_inventory:                        # the file
    class:
      red.game.witcher3.slots.SlotBase:   # the class, in that file only
        updateData: !after mods.mymod.MyMod.afterSlotData
```

When a class should change wherever it is used, the file name `"*"` hooks every file that defines it.
`uixl-cli where <class>` lists the files and which of their copies are equal.

## Hooks instead of whole files

A classic UI mod replaces a whole `.redswf`. Of two such mods for the same file, the game reads only one, and a game
update that changes the file breaks the mod until it is rebuilt.

A UIXL mod names only the methods it changes, in a YAML file, and brings its own code in a small `.swf`. UIXL puts
the hooks of all mods into the file the game would load. Two mods only collide when both **replace** the same method
(`!replace`); everything else combines: `!before`, `!after` and `!wrap` of any number of mods run one after the other
in a **chain** ([Load order and compatibility](09-load-order-and-compatibility.md)).

A hook is one line of YAML: a method of a game class, the **kind** of hook, and the **function** of the mod that
runs. The function is a `public static` function in the mod's code; it gets the game object (`self`) and the method's
arguments:

```yaml
configUI: !after mods.mymod.MyMod.afterConfigUI
```

```actionscript
public static function afterConfigUI(self:Object):void { ... }
```

The kinds are `!before`, `!after`, `!wrap`, `!replace` and `!add` (a new method); [Hooks](04-hooks.md) has all of
them and the keys for getters, setters, constructors, static methods and single places inside a method.

## The base: building on other mods

Whole-file UI mods are common, and many players use them: Smooth UI, Community GUI Enhancements and Restorations,
minimap mods. UIXL does not replace them. For each UI file it hooks, it takes the copy the game would load without
UIXL, the **base**: the game's own file, or the copy of the whole-file mod that wins the load order.
The hooks go into that copy, so the whole-file mod and the UIXL mods work together.

The report names the base of every file it writes:

```
panel_inventory  gameplay\gui_new\swf\inventory\panel_inventory.redswf  (base: modOtherInventory)
```

If the base changed a method that a hook names, the report warns: the hook acts on that mod's version of the
method, which may differ from the game's.

## The build at game start

UIXL is a plugin of [TW3SE](https://www.nexusmods.com/witcher3/mods/13837). TW3SE loads it when the game starts,
before the game reads its mods. UIXL then:

1. Checks whether anything changed since the last start: the game's bundles, the mods' bundles and `uixl` folders,
   `mods.settings`, and UIXL itself. If nothing changed, it stops here.
2. Reads every mod's `uixl` folder in load order: the YAML files and the `.swf` each names in `$code`.
3. Finds the base of each UI file a mod hooks.
4. Checks every hook against its base: the class and the method exist, the function's signature fits, no locked
   package is used, no two mods replace the same method. A mod with an error is left out with all its hooks; the
   others are built.
5. Puts the hooks into each file: a small **trampoline** in every hooked method, UIXL's runtime, the mods' code,
   graphics and textures.
6. Writes everything into the output mod and writes the report.

A failed build never stops the game. The game then starts with the last output that was written.

## The output mod

UIXL writes its result into `<game>\Mods\mod00000_UIXL`:

| File | Content |
|---|---|
| `content\blob0.bundle`, `content\metadata.store` | the hooked UI files; the game reads these instead of their bases |
| `content\scripts\local\uixl.ws` | UIXL's WitcherScript part: the runtime's log messages, the menu's keys blocked while `Input.capture` runs, and the notice after loading a save |
| `uixl_report.txt` | the [report](10-report-and-console.md) |
| `uixl.stamp` | what the last build was made from and the files it wrote; used to skip unchanged starts |
| `uixl.classes` | the classes of the game's UI files, kept so that the next build is faster |
| `uixl.fingerprints` | a fingerprint of every hooked method; a game update that changes one is reported |

Never edit these files: the next build replaces them. Deleting the folder is safe; UIXL builds it again at the next
start. The installed game files are never changed. With no UIXL mod installed, the output has no UI files, and the
game runs as without UIXL.

The game has to read `mod00000_UIXL` before the bases it was built from. Its name sorts it first; a mod manager or
`mods.settings` can change that ([The output mod and mods.settings](09-load-order-and-compatibility.md#the-output-mod-and-modssettings)).

## The runtime

Every hooked file carries UIXL's runtime, the ActionScript package `uixl`. `uixl.Hooks` runs the hooks of a method in
chain order and keeps a mod's error from stopping the game's code. The other classes are tools for mods; each works
alone, so a mod takes only what it needs:

| Topic | Classes | Page |
|---|---|---|
| the game's objects | `Access` (private members), `State` (fields of your own), `Frame` (later frames), `Log` | [Writing AS3](05-writing-as3.md) |
| WitcherScript | `Data` (`bind`, `call`) | [WitcherScript](06-witcherscript.md) |
| your own elements | `Pixel`, `Place`, `Screen`, `Input`, `Control`, `Focus`, `Text`, `style.Game` | [Your own elements](08-own-elements.md) |

The runtime has a version. A mod that uses a class its UIXL does not have yet is not loaded; the report and the notice
after loading a save say to update UIXL.

## What UIXL does not do

- It does not change the game's UI files on disk, and it does not decompile or recompile the game's code: hooks are
  added next to it, the game's bytecode stays as it is.
- It does not change the timelines of the game's existing sprites (their animations).
- It does not change the game's scripts. A mod's WitcherScript side uses annotations, as other script mods do.
- It does not hook files from mod.io: those load before every mod in `Mods` and hide UIXL's output
  ([mod.io](09-load-order-and-compatibility.md#modio)).
- A change to a mod reaches the game at its next start. While the game runs, UIXL checks changed files and logs the
  result, but writes nothing ([Changes while the game runs](10-report-and-console.md#changes-while-the-game-runs)).

Next: [YAML format](03-yaml-format.md).
