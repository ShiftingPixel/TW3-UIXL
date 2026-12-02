# Writing mods with AI tools

AI assistants and coding agents can write UIXL hooks and their ActionScript. They know YAML and AS3 well, but they do
not know the game's UI code: its file names, class names, members and how a menu builds itself. Most mistakes come
from there: a method that sounds right but does not exist, or a member the tool assumes because a similar Flash
project had it. Give the tool the facts, and check its result with UIXL.

## What to give the tool

1. **This documentation.** Especially [YAML format](03-yaml-format.md), [Hooks](04-hooks.md),
   [Writing AS3](05-writing-as3.md), and for WitcherScript [WitcherScript](06-witcherscript.md); for elements of its
   own [Your own elements](08-own-elements.md).
2. **The classes you work with**, as the game has them:

   ```powershell
   uixl-cli show panel_inventory red.game.witcher3.menus.inventory_menu.MenuInventory
   uixl-cli where-set panel_worldmap mcBackground
   ```

   Paste the output into the chat. With it the tool sees the real member names, their keys and signatures.
3. **The code of the methods you hook**, decompiled on your machine with FFDec
   ([Getting started](01-getting-started.md#2-find-the-method)). A tool that sees what `configUI` does writes a hook
   that fits it. Do not publish the game's code with your mod.
4. **An example mod** close to what you want ([Examples](14-examples.md)): the tool copies its habits.

Tell the tool to use only names it found in what you gave it, and to ask instead of guessing.

## Checking the result

Never put generated code into a mod without checking it:

```powershell
uixl-cli compile src uixl\mymod.swf
uixl-cli check Mods\modMyMod
```

`compile` catches AS3 mistakes with file and line; `check` catches wrong files, classes, members and signatures,
with suggestions. Paste both outputs back into the chat and let the tool fix its files. [VS Code](12-vscode.md)
with the schema underlines wrong names in the YAML while you look at it.

## Things AI tools often get wrong

- **Importing the game's classes.** `import red.game.witcher3...` does not compile; game objects are used untyped
  ([Game objects](05-writing-as3.md#game-objects)).
- **Instance methods as hook functions.** Hook functions are `public static` and get `self` first.
- **Ignoring the arguments.** A function must take the method's arguments after `self` (and `original` for a wrap).
- **Expecting errors for missing members.** Scaleform reads a missing member as `undefined`; code that waits for an
  exception never sees one.
- **`hasOwnProperty` checks** on the game's declared fields, which can be `false` in the game; read the field.
- **A new `TextField` without a font,** which show blocks in the game ([Text](05-writing-as3.md#text)).
- **Fixed positions** taken from a screenshot instead of `uixl.Place` and `uixl.Pixel`.
- **WitcherScript events** with an empty `return;`, or without a return on every path.
- **Replacing whole UI files** or game scripts, the habit of classic UI mods: a UIXL mod names methods, and its script
  side uses annotations.

The game itself is the last check: test the mod in a save, with mouse, keyboard and gamepad, before you publish it.

Next: back to the [documentation index](../README.md).
