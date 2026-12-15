# Writing AS3

A mod's code is ActionScript 3, compiled into the mod's `.swf`. It runs inside the game's UI file, next to the
game's code, in Scaleform. This page covers what is different from ordinary Flash work: game objects you cannot
import, private members, state of your own, timing, messages and errors.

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

Static functions have no instance of their own, and that is on purpose: the game may build a menu several times in
a session, and two menus of the same kind may exist at once. What belongs to one menu goes onto that menu
(`uixl.State`, below), not into static fields of your class. Static fields are fine for constants and for things that
really are shared.

## Game objects

The mod's code cannot import the game's classes: they are not in your `.swf`, and the compiler does not know them.
Use game objects untyped, as `Object` or `*`:

```actionscript
public static function afterConfigUI(self:Object):void
{
    self.mcSomething.visible = false;   // a public member
    var list:DisplayObject = self.menuListModule as DisplayObject;
    if (!list) return;                  // another mod changed the menu: do nothing
}
```

Flash's own classes (`flash.display.*`, `flash.text.*`, `flash.events.*`) are available as usual; cast to them
(`as DisplayObject`) where you need their members typed.

A member that does not exist reads as `undefined` in Scaleform; it does not throw, as it would in a desktop Flash
player. Check what you need and leave quietly when it is missing, so a mod that changes the same menu does not break
yours.

A class you need by name comes through `getDefinitionByName`, which finds it in the UI file at run time:

```actionscript
import flash.utils.getDefinitionByName;

var cm:Object = getDefinitionByName("red.game.witcher3.menus.gwint.CardManager").getInstance();
var MapContextEvent:Class = getDefinitionByName("red.game.witcher3.events.MapContextEvent") as Class;
```

Two habits help with the game's objects:

- **Read declared fields directly.** Do not test with `hasOwnProperty` whether the game's object has a field: in the
  game it returns `false` for fields the class declares (`self.hasOwnProperty("mcCommonMapMask")` gave `false`
  although the field was there). Read the field itself instead (`self.mcCommonMapMask`); a missing one is `undefined`,
  and in a `try` nothing breaks either way.
- **Look at the real file.** The players' UI files may come from a whole-file mod (a minimap mod, for example) with
  other members. `uixl-cli unpack <file> <out.swf>` writes the file as the game reads it with the mods installed.

## Private and protected members: `uixl.Access`

```actionscript
import uixl.Access;

Access.get(self, "_closestPinIndex");
Access.set(self, "_visible", true);
Access.call(self, "UnselectPin", false);
```

AS3 does not let a mod reach private, protected or internal members. UIXL adds accessors to every class a mod hooks,
to its base classes in the same file, and to the classes under `access:` in the YAML
([YAML format](03-yaml-format.md#access)). `Access` tries them from the object's own class up to its base classes;
the first that has the member answers. A member that is `undefined` counts as missing.

Public members need no `Access`: `self.name` works.

## Fields of your own: `uixl.State`

```actionscript
import uixl.State;

State.of(self).mymodButtons = bar;
var bar:Sprite = State.of(self).mymodButtons as Sprite;
```

`State.of(object)` gives one plain object per game object, kept as long as the object lives: the object is a weak
key, so the state goes away with it. It is the ActionScript counterpart of WitcherScript's `@addField`.

All mods share the object. Use names with a prefix of your own (`mymodButtons`, not `buttons`).

## Later: `uixl.Frame`

The game often lays out a list, moves a selection or fades a panel in one frame after the method you hook. Code that
reads the result must wait:

```actionscript
import uixl.Frame;

Frame.next(menu, function():void { ... });                               // once, on the next frame
Frame.repeat(menu, 5, function(n:int):Boolean { ...; return false; });   // on each of the next 5 frames; true stops
```

Both return a function that cancels. Errors in the function are reported, as for a hook. Prefer a hook on the method
that does the work over waiting for it; `Frame` is for what no method announces.

## Frame rate

The game's UI files play at a low frame rate, and the popular mod Smooth UI Remastered raises it. Your mod may run on such a base, and code that counts frames then runs faster than you wrote it. Write code that depends on time, not on frames:

- Measure time with `getTimer()`, and use tweens that take a duration. The game's `GTween` does: it moves by the
  time since the last frame, unless `useFrames` is set.
- Call `gotoAndPlay` and `gotoAndStop` with frame labels, not frame numbers. A mod that keeps a timeline's speed
  at a higher frame rate adds frames to it, which moves the numbers; a label moves with its frame.
- Avoid timing logic in `ENTER_FRAME` and `EXIT_FRAME` listeners, in frame scripts (`addFrameScript`), and on
  `currentFrame` or `totalFrames`. `Frame.next` is fine for "after the layout", but not for "after N frames" as
  a delay.

UIXL itself does not change the frame rate or the timelines of the files it hooks. When your mod's own symbols
have timelines and the file plays at another frame rate than your `.swf`, the report warns that they run faster or
slower.

## Messages: `uixl.Log`

```actionscript
import uixl.Log;

Log.report("found " + n + " slots", self);
```

writes a line to `tw3se.log`: `[UIXL] [runtime] found 12 slots`. The message goes to WitcherScript as an event of the
sender, and only an event of an object on the screen reaches WitcherScript. Send it with `self` of a menu or a
component. A sender that is not on the screen (a static method's class, a `FiniteStateMachine`, a Gwent
`CardInstance`, the stage) is replaced by the last sender of the same UI file that was; before there was one, the line
is lost.

`trace` reaches no log in the game. Use `Log.report` while you develop; a released mod should stay quiet.

## Objects as tables

AS3 objects used as a table have keys of their own: `said["constructor"]` is `Object`'s constructor, never
`undefined`. Give such keys a prefix (`said["k:" + name]`) or use a `flash.utils.Dictionary`.

## Text

A new `TextField` has no font of the game, and Scaleform draws letters without a font as blocks. Take the font of a
text field of the game, or name one of the game's fonts:

```actionscript
import uixl.style.Game;

Game.textLike(field, self.txtVersion);                         // font, size, colour of a game field
Game.textLike(field, null, {font: "$NormalFont", size: 20});   // the game's font by name
```

An empty model field (one the game has not filled yet) gives its default format. [Your own elements](08-own-elements.md)
has more on text and layout.

## Errors

An error in a hook function is caught and reported (TW3SE log) with the mod and the function; the game's code goes
on:

| Where | What happens |
|---|---|
| `!before`, `!after` | reported, the hook is skipped |
| `!wrap`, `!replace` that fails before the original ran | reported; the original runs now, with the same arguments |
| a function that is not in the mod's `.swf` | reported once, skipped |
| the game's own method | passes through as it would without UIXL; inside a `!wrap` it reaches the wrap's function first, and if that does not catch it, it is reported as the wrap's error |

When the same error keeps showing up, for example from a hook that runs every frame, UIXL does not log it every time: it
reports the first three, and after that only the 10th, the 100th, the 1000th and so on, with the number of times so far.

The first of these messages in a game session also shows as a notification in the game, once the save is loaded;
the rest go to the TW3SE log only.

## Compiling

`uixl-cli compile src uixl\mymod.swf` ([Getting started](01-getting-started.md#5-compile)). The runtime's classes
(`uixl.*`) are known to the compiler and resolve at run time to the runtime in the file; the game's classes are not
known, which is why they are used untyped. FFDec does not understand several variables in one declaration
(`var a:int, b:int`); declare them one by one.

Next: [WitcherScript](06-witcherscript.md).
