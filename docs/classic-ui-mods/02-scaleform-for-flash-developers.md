# Scaleform for Flash developers

The game's UI runs in Scaleform GFx, not in Adobe's Flash Player. It plays ActionScript 3 and most of the Flash API,
but a few things differ, and the game adds its own component set (CLIK) and conventions. This page lists what matters
for a UIXL mod. Most of it was found in the game; the [game behavior](../contributing/05-game-behavior.md) page of the
contributor documentation keeps the full list.

## The language and the API

| In Flash Player | In the game |
|---|---|
| a missing member throws a `ReferenceError` | it reads as `undefined`; nothing throws. Check what you read |
| `trace` goes to the debugger | `trace` reaches no log; use `uixl.Log.report` |
| `Proxy` works | not supported; UIXL's `Access` uses generated accessors instead |
| `hasOwnProperty` sees declared fields | returns `false` for fields the game's classes declare; read the field itself (`self.mcSomething`) and check it for `undefined` |
| any font on the system | only the game's fonts, by name (`$NormalFont`, `$BoldFont`, ...); a field without one shows blocks |
| a `Shape` on the timeline is a `flash.display.Shape` | shapes of the timeline are not `Shape` objects; do not test with `is Shape` |
| `scale9Grid` on any clip | applied only to the clip that is scaled itself, not to its children; a `scale9Grid` set at run time is taken |

## The files

- A UI file is a `.redswf`: the game's resource format around a SWF and its textures. UIXL reads and writes it; you
  work with the SWF that `uixl-cli unpack` gives you.
- The game's textures are DXT1 or DXT5 inside the file, not bitmaps inside the SWF; the SWF refers to them by name
  ([Graphics and textures](../modding/07-graphics-and-textures.md#textures)).
- Every file has its own copy of the classes it uses ([Concepts](../modding/02-concepts.md#classes-and-copies)).

## CLIK and the game's components

The game builds its menus on CLIK, Scaleform's component framework, and on its own classes on top of it
(`red.core.CoreMenu`, `red.core.CoreComponent`, `red.game.witcher3.*`):

- **Building.** Components build themselves in `configUI` and draw in `draw`, called through `validateNow` or on the
  next frame after `invalidate`. Hook `configUI` to add, `draw` or the method that sets the data to change what is
  shown. Methods that run on every draw run often; keep hooks there small.
- **Data.** Menus get their data from WitcherScript through bindings (`GameEvent.REGISTER` in the game's code;
  `uixl.Data.bind` for a mod).
- **Input.** Keyboard and gamepad arrive as CLIK input events (`InputEvent`) through the input delegate, the focus
  handler, the focused component and then the stage. A listener on your own sprite sees nothing; `uixl.Input`
  listens where the events really pass ([Your own elements](../modding/08-own-elements.md#uixlinput-keyboard-and-gamepad)).
- **Lists.** Slot grids and lists (`SlotsListGrid`, `SlotsListBase`) create their renderers and select them
  themselves; ask them (`getRendererAt`, `selectedIndex`) rather than walking their children.

## Layout

- The menus are drawn for 1920 × 1080 and scaled to the screen; a unit is rarely a whole pixel. `uixl.Pixel` draws in
  whole screen pixels.
- On other aspect ratios the 16:9 area sits in the middle; `uixl.Screen` gives the whole screen.
- A module that fades in starts at alpha 0. Lay out by `visible`, not by alpha.
- The game often sets a position or a size one frame after the method you hook. Hook the method that does it, or wait
  with `uixl.Frame`.

## Tools

- **FFDec** reads the game's code and compiles yours. It does not understand several variables in one declaration
  (`var a:int, b:int`).
- **Ruffle** plays SWF files on the desktop and is useful for testing logic outside the game; it throws where
  Scaleform reads `undefined`, so code that relies on that behaves differently.
- **Adobe Animate** or the **AIR SDK** make symbols for your `.swf`.

Next: back to the [documentation index](../README.md).
