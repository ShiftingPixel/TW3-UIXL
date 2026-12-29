# Writing AS3

A mod's code is ActionScript 3, compiled into the mod's `.swf`. It runs inside the game's UI file, next to the
game's code, in Scaleform. This page covers what is different from ordinary Flash: game objects you cannot
import, text, errors and compiling. It also covers the frame rate, which every mod should respect, and which class of UIXL's
runtime helps with what.

## A mod's class

Every hook function is a `public static` function of a class in your own package:

```actionscript
package mods.mymod
{
    import flash.display.DisplayObjectContainer;

    public class MyMod
    {
        // !after MenuInventory.configUI
        public static function afterConfigUI(self:Object):void
        {
            var menu:DisplayObjectContainer = self as DisplayObjectContainer;
            if (!menu) return;
            // ...
        }
    }
}
```

Hook functions are static because the game may build a menu several times in a session, and two menus of the same kind
may exist at once. What belongs to one menu goes onto that menu
([`uixl.State`](08-runtime.md#uixlstate-fields-of-your-own)), not into static fields of your class.
Static fields are fine for constants and for things that really are shared.

## Game objects

The mod's code cannot import the game's classes. They are not in your `.swf`, and the compiler does not know them.
Use game objects untyped, as `Object` or `*`:

```actionscript
public static function afterConfigUI(self:Object):void
{
    self.mcSomething.visible = false;   // a public member
    var list:DisplayObject = self.menuListModule as DisplayObject;
    if (!list) return;                  // another mod changed the menu: do nothing
}
```

Flash's own classes (`flash.display.*`, `flash.text.*`, `flash.events.*`) are available as usual. Cast to them
(`as DisplayObject`) where you need their members typed.

A member that does not exist reads as `undefined` in Scaleform. It does not throw, as it would in a desktop Flash
player. Check what you need and leave quietly when it is missing, so a mod that changes the same menu does not break
yours.

A class you need by name comes through `getDefinitionByName`, which finds it in the UI file at run time:

```actionscript
import flash.utils.getDefinitionByName;

var cm:Object = getDefinitionByName("red.game.witcher3.menus.gwint.CardManager").getInstance();
var MapContextEvent:Class = getDefinitionByName("red.game.witcher3.events.MapContextEvent") as Class;
```

Two habits help with the game's objects:

- **Read declared fields directly** (`self.mcCommonMapMask`) instead of testing with `hasOwnProperty` whether the
  game's object has them. In the game it returns `false` for fields the class declares
  (`self.hasOwnProperty("mcCommonMapMask")` gave `false` although the field was there). A missing field is `undefined`,
  and in a `try` nothing breaks either way.
- **Look at the real file**, because the players' UI files may come from a whole-file mod (a minimap mod, for example)
  with other members. `uixl-cli unpack <file> <out.swf>` writes the file as the game reads it with mods installed.

## Time instead of frames

Never use a number of frames as a measure of time. The game's UI files run at a low frame rate, and the popular mod
Smooth UI Remastered raises it. Code that counts frames then runs too fast. Every mod should follow these rules:

- Wait and animate with `Frame.after` and `Frame.until` ([`uixl.Frame`](08-runtime.md#uixlframe-later)), and measure time
  with `getTimer()`.
- For animations, the game's `GTween` works too. Its duration is in seconds, unless `useFrames` is set.
- Call `gotoAndPlay` and `gotoAndStop` with frame labels, not frame numbers. Mods that raise the frame rate may add
  frames to a timeline, which changes the numbers but not the labels.
- Do not count frames in `ENTER_FRAME` or `EXIT_FRAME` listeners, in frame scripts (`addFrameScript`) or with
  `currentFrame` and `totalFrames`.
- Use `Frame.next` only to wait for the layout, not as a delay.

UIXL itself does not change the frame rate or the timelines of the files it hooks. If your mod's own symbols have
timelines and the file has another frame rate than your `.swf`, the report warns that they play faster or slower.

## Which runtime class to use

UIXL brings ready-made classes for tasks that many mods have. They are in the package `uixl` and part of every hooked
file, so your mod does not have to bring them along. Each class works alone, so take only what you need:

| You want to | Use |
|---|---|
| reach a private or protected member | [`Access`](08-runtime.md#uixlaccess-private-and-protected-members) |
| keep a value of your own on a game object | [`State`](08-runtime.md#uixlstate-fields-of-your-own) |
| exchange data with WitcherScript | [`Data`](08-runtime.md#uixldata-to-and-from-witcherscript) |
| write to the log | [`Log`](08-runtime.md#uixllog-messages) |
| wait, animate or split a long task | [`Frame`](08-runtime.md#uixlframe-later) |
| do something on every frame | [`Ticker`](08-runtime.md#uixlticker-on-every-frame) |
| draw sharp lines | [`Pixel`](08-runtime.md#uixlpixel-sharp-lines) |
| put an element next to one of the game's | [`Place`](08-runtime.md#uixlplace-next-to-the-games-elements) |
| use the whole screen, also outside the 16:9 area | [`Screen`](08-runtime.md#uixlscreen-the-visible-screen) |
| fit a text into its field | [`Text`](08-runtime.md#uixltext-labels) |
| make an element look like the game's | [`style.Game`](08-runtime.md#uixlstylegame-the-games-look) |
| react to keys and gamepad buttons | [`Input`](08-runtime.md#uixlinput-keyboard-and-gamepad) |
| make a button | [`Control`](08-runtime.md#uixlcontrol-a-button) |
| let the player reach buttons with keyboard or gamepad | [`Focus`](08-runtime.md#uixlfocus-keyboard-and-pad) |
| show your own button prompts at the bottom of the screen | [`KeyHints`](08-runtime.md#uixlkeyhints-button-hints) |
| let the player type a text | [`TextEntry`](08-runtime.md#uixltextentry-typing-a-text) |

If the game has a method you can hook for the right moment, prefer that to `Frame` and `Ticker`. How each class works is
on the page [The runtime](08-runtime.md).

## Objects as tables

AS3 objects used as a table have keys of their own: `said["constructor"]` is `Object`'s constructor, never
`undefined`. Give such keys a prefix (`said["k:" + name]`) or use a `flash.utils.Dictionary`.

## Text

A new `TextField` has no font of the game, and Scaleform draws letters without a font as blocks. Take the font of a
text field of the game or name one of the game's fonts:

```actionscript
import uixl.style.Game;

Game.textLike(field, self.txtVersion);                         // font, size, colour of a game field
Game.textLike(field, null, {font: "$NormalFont", size: 20});   // the game's font by name
```

An empty model field (one the game has not filled yet) gives its default format. More on text:
[`uixl.Text`](08-runtime.md#uixltext-labels).

## Errors

An error in a hook function is caught and reported (TW3SE log) with the mod and the function. The game's code goes
on:

| Where | What happens |
|---|---|
| `!before`, `!after` | reported, the hook is skipped |
| `!wrap`, `!replace` that fails before the original ran | reported; the original runs now, with the same arguments |
| a function that is not in the mod's `.swf` | reported once, skipped |
| the game's own method | passes through as it would without UIXL. Inside a `!wrap` it reaches the wrap's function first, and if that does not catch it, it is reported as the wrap's error |

An error that repeats, for example in a hook that runs every frame, is not logged every time: only the first three times,
then the 10th, 100th, 1000th time and so on, with the count.

The first of these errors in a game session is also shown as a notification in the game, once a save is loaded. The
others are only in the TW3SE log.

## Compiling

`uixl-cli compile src uixl\mymod.swf` ([Getting started](01-getting-started.md#5-compile)). The runtime's classes
(`uixl.*`) are known to the compiler and resolve at run time to the runtime in the file. The game's classes are not
known, which is why they are used untyped. The command also prints the runtime version your mod needs. Name the matching
UIXL version as a requirement of your mod ([Versions](08-runtime.md#versions)).

A name that nothing defines, such as a typo or a class whose `import` is missing, is an error of the command
(`mods.mymod.MyMod.show: getTimer is not defined`). In the game it would be `Error #1065` when that line runs. A class of
another package than yours, `uixl` and `flash` is a warning: the game finds it only if the UI file has it. The names of
`flash.*` and names given as text to `getDefinitionByName` are not checked.

FFDec does not understand several variables in one declaration (`var a:int, b:int`). Declare them one by one.

Next: [WitcherScript](06-witcherscript.md).
