# Troubleshooting

Start with the [report](10-report-and-console.md): most problems are named there. The TW3SE log
(`<game>\bin\x64_dx12\tw3se\tw3se.log`) has UIXL's `[UIXL]` lines and the script compiler's messages.

## Nothing seems to happen at game start

- Is `UIXL.dll` in `<game>\bin\x64_dx12\tw3se\plugins\` and TW3SE installed? The TW3SE log lists loaded plugins.
- If nothing changed, UIXL keeps the last output on purpose. To force a build, delete the folder
  `Mods\mod00000_UIXL` and start the game.
- Does the TW3SE log say `cannot write ...`? UIXL could not write its output: it has no permission to write to the game
  folder, the disk is full or a program blocks it (a virus scanner, Windows' controlled folder access). The game then
  starts with the last good output. If that is no longer complete, UIXL turns it off and writes this to the log.

## My YAML file is not in the report

- Is the YAML file in `Mods\<mod>\uixl\` and does it end in `.yaml` or `.yml`?
- Is the mod enabled in `mods.settings`?
- A syntax error skips the whole file: look under `ERRORS` for the file name and line. A typical one is a key
  indented under the wrong class or a tag without a space (`!after`, then the function).
- A `$requires` that does not hold skips the document with an error; an `$if` that does not hold shows as `[if]`.

## The report has an error

| Error | Cause and what to do |
|---|---|
| `has no class ...`, `no such member ...` | the name or the key is wrong (`get name`, `set name`, `static name`); the report adds "did you mean ...?" |
| `takes N argument(s), !after passes M` | the function's signature does not match: `(self, args...)`, a wrap `(self, original, args...)` |
| `needs a newer UIXL (...)` | the mod was made for a newer version. Update UIXL |
| `!add makes a new method, but ... has a member ...` | choose another name, with a prefix of your own |
| a locked package | your classes must be in `mods.<modname>`, not in `uixl`, `red`, `flash`, ... |

A mod with an error is left out with all its hooks; the others are built. Fix the error, and the next start builds
the mod in.

## The hook does nothing

- Does the report warn that another mod "is listed in mods.settings before mod00000_UIXL"? Then the game reads that
  mod's file, not UIXL's. See
  [the output mod and mods.settings](09-load-order-and-compatibility.md#the-output-mod-and-modssettings).
- Is the hook listed in the report under the file you expect? The menu may be in another file than you think. The
  class may be defined in several files, and the game uses another copy (`uixl-cli where <class>`; a warning
  "defined in N other file(s) too"). Put the class under `"*"` to be sure.
- Does the TW3SE log say the function was not found? The `.swf` is older than the YAML: compile again. The function
  must be `public static`.
- Does the method run at all? `debug=1` in `UIXL.ini` logs every hook call. The method may not be the one that does
  the work. Read the code with FFDec.
- Does your function leave early? A member that is missing reads as `undefined` in Scaleform, so a check like
  `if (!self.mcSomething) return;` may stop it quietly. Log what you find with `uixl.Log.report` while you develop.
- Does the log say `Error #1065`? The code names a class, function or variable that the game does not find there. Compile
  with a current `uixl-cli`, which reports most of these names. The class may also not be in this UI file
  (`uixl-cli where <class>`).
- Is the base a whole-file mod with another version of the method? The report warns ("the base of X (modY) changed
  this method").

## A change made while the game runs does not show

The game takes a change at its next start. While it runs, UIXL only checks the changed files and logs the result
(`live: ...`). A new file or mod is not watched until `/uixl reload`. If the log says "live: watching off for this
session", a look at the files took too long. `/uixl reload` still checks.

## An element of my mod looks wrong

| What you see | Cause and what to do |
|---|---|
| Blocks instead of letters | the field has no game font, which is the case for every new `TextField`, or its font lacks the letters. Take the font of a game text field (`uixl.style.Game.textLike`) or set `$NormalFont` |
| An empty text where a game field was the model | the model field was empty when you copied its format. `textLike` then takes its default format or name the font |
| Blurry or uneven lines | draw in whole screen pixels (`uixl.Pixel`), and snap the element's position (`Pixel.snap`) |
| In the wrong place on other resolutions | place it relative to the game's elements (`uixl.Place`) or the visible screen (`uixl.Screen`), not at fixed numbers |
| Off the screen | the reference element was hidden or had no size when you placed it, and the fallback put it at the origin of a module that sits at a screen edge. Check `Place.below`'s result. For a hidden element read its `getBounds` yourself |
| Placed before the game laid out | the game lays out a frame later: hook the method that does it or use `uixl.Frame` |
| Not shown at all | added to a clip that is hidden, or at alpha 0 while the panel fades in. Check the parents |

## Before a release

Use the mod in the game for a while, with mouse and keyboard and also with a gamepad. If it places
elements of its own, look at them in different resolutions and aspect ratios. You do not have to test it with every other UI mod. It is
enough that your mod does nothing when an element of the game is missing.

## A layout of the game is off

`uixl-cli where-set <file> <name>` names the methods that set the element's size or place: hook the last one that
runs, with `!after`. Measure before you fix anything. The bounds of a frame and of its children often differ from what a
screenshot suggests.

## Input does not reach my element

- Use `uixl.Input.listen` on the stage, because the game's input arrives at the focused component, not at your sprite.
- A menu that takes every gamepad button leaves none free; enter your elements from the game's own navigation
  (`Focus.join`) instead of a button of their own.
- While a `uixl.Focus` group has the focus, the game sees no arrows, A or B. Leave the group (`leave()`) when your
  element closes.

## The texture is wrong

- Garbled: a DDS of another format than the texture (DXT1 against DXT5). Export the texture with
  `uixl-cli textures <file> --export` and edit that, or use a PNG.
- Pieces in the wrong place: an atlas must keep its size and layout.
- No change: another mod replaces the same texture and wins (warning in the report), or the image you see is in
  another texture of the file.

## A log line of my mod never arrives

The sender was not on the screen and no other sender of that UI file had been before (see
[Messages](08-runtime.md#uixllog-messages)). Send with `self` of the menu or of a component on it.

## The game stutters in a menu

`stats=1` in `UIXL.ini` logs slow frames with the hooks in them. A hook on a method that runs many times per frame
(`validateNow`, `draw`, a slot's `updateData`) should be minimal. Move the work to a method that runs once per
change.

## The game ends right after loading scripts

A script does not compile. The TW3SE log has "compiler ERROR" with the file and line. Common causes:

- An event wrapped with a return type. Events always return `bool` implicitly. Write
  `@wrapMethod(CR4Player) function OnHolsteredItem(category : name, slotName : name)` without `: bool`.
- An event without a `return` on every path or with an empty `return;`.
- A write through a call's result (`GetSomething().field = x`) or an array method on it (`GetList().Size()`):
  WitcherScript needs a local variable first.
- Two mods define the same field or method.

## The game crashes

See [After a crash](10-report-and-console.md#after-a-crash): the call stack tells whether the UI was at work. Disable
UIXL mods one by one to find the one that causes it, or remove `UIXL.dll` and `mod00000_UIXL` together to test without
UIXL.

Next: [Examples](14-examples.md).
