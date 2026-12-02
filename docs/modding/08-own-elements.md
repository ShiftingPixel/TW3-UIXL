# Your own elements

A mod that adds a button, a panel or a line of text to a menu meets the same troubles every time: the menus are
scaled, so lines blur; the game's elements move with the resolution and with other mods; the gamepad and the keyboard
reach the game first. UIXL's runtime has a helper for each of these. None of them has a look of its own: what is drawn
is the mod's. Each one works alone; take only what you need.

| Class | What it does |
|---|---|
| `uixl.Pixel` | draws rectangles and frames in whole screen pixels, so lines stay sharp in the scaled menus |
| `uixl.Place` | puts an element next to a game element, read at run time |
| `uixl.Screen` | the visible screen in an object's units, also outside the 16:9 area |
| `uixl.Input` | the game's keyboard and gamepad input, where it really arrives, in one shape |
| `uixl.Control` | the state of a button-like element: hover, focus, press, hold, disabled, active |
| `uixl.Focus` | a group of controls for keyboard and pad |
| `uixl.Text` | a label that shrinks to fit and sits on whole pixels |
| `uixl.Frame` | work on the next frames ([Writing AS3](05-writing-as3.md#later-uixlframe)) |
| `uixl.style.Game` | optional: the game's look (frames, bands, buttons, fonts), every value changeable |

## `uixl.Pixel`: sharp lines

The game draws its menus for 1920 × 1080 and scales them to the screen. A line of one unit then lands between screen
pixels: blurred, or thicker on one side. `Pixel` works out how many screen pixels one unit of an object is (x and y
apart) and draws rectangles whose edges fall on whole pixels:

```actionscript
import uixl.Pixel;

var px:Pixel = Pixel.of(button);   // after the button is on the stage
var g:Graphics = button.graphics;
g.clear();
px.fill(g, 0, 0, px.w(155), px.h(42), 0x1A1A1A, 0.9);
px.frame(g, 0, 0, px.w(155), px.h(42), 1, 0x8C7A5B);
Pixel.snap(bar);                   // the bar's own position on whole pixels
```

Coordinates of `fill`, `frame` and `rect` are screen pixels from the object's origin (integers); `w` and `h` turn
units into pixels, `ux` and `uy` pixels back into units. `frameXY` takes different thicknesses for x and y. Every
call is a fill of its own, so overlapping pieces never cancel each other out.

Measure with `Pixel.of` when the object is on the stage, and again when the scale changes ([`Screen.onResize`](#uixlscreen-the-visible-screen)).
Only scale and position count; a rotated or skewed object is measured by its scale alone.

## `uixl.Place`: next to the game's elements

```actionscript
import uixl.Place;

if (!Place.below(panel, self.mcHubMapPinPanel, 12)) Place.at(panel, 100, 200);   // in MapMenu
Place.rightOf(icon, self.tfItemName, 8, Place.CENTRE);                           // in TooltipInventory
```

`below`, `above`, `leftOf` and `rightOf` put an element next to the **visible** part of a game element, with a gap in
units of the element's parent, and snap it to whole pixels. The other axis stays as it is, or is aligned with
`Place.START`, `Place.CENTRE` or `Place.END`. They return `false` and leave the element alone when the game element
shows nothing; what to do then is the mod's choice, usually `Place.at` with a fixed fallback.

"Visible" matters. A game panel's `getBounds` counts hidden children and the whole box of its text fields, which is
often wider than the text. `Place.bounds(d, space)` adds up only visible children with something drawn; text fields
count only with `includeText`. A panel that fades in is at alpha 0 when it is laid out: pass `fading` as `true` to
count it anyway. Your own element may still be hidden when you place it; it counts with its own drawing and text
fields, but without hidden children.

`Place.visibleIn(d, top)` and `Place.shown(d)` tell whether an element and its parents are visible.

Limits: masks and `scrollRect` are not taken into account (what a mask hides still counts), nor rotation. Of a
container, `bounds` counts what its children draw, not a drawing of its own next to them; the game's drawings are
shapes, so this matters only for your own sprites as a reference. A hidden element (`visible = false`), such as the
minimap's mask, counts as showing nothing; read its `getBounds` yourself if you want it.

## `uixl.Screen`: the visible screen

```actionscript
import uixl.Screen;

var r:Rectangle = Screen.bounds(menu);               // the whole screen, in menu's units
var a:Number = Screen.aspect(menu);                  // 1.78 on 16:9, 2.37 on 21:9
var stop:Function = Screen.onResize(menu, layout);   // layout(menu) now and whenever the window changes
```

The game lays out its menus in a 16:9 area in the middle of the screen. On 21:9 and 32:9 the strips left and right
of it stay empty, unless an aspect ratio mod moves parts of the UI out there. A mod that wants to use those strips,
or must stay on the screen whatever the ratio, reads the real size from `Screen` instead of assuming 1920 × 1080.

## `uixl.Input`: keyboard and gamepad

The game's input is CLIK's `InputEvent`, and it travels a long way: the input delegate, the focus handler, the
focused component, then the stage. A listener in the wrong place sees nothing, or sees it after the game has acted.
`Input.listen` hangs one listener on the stage for the capture phase and one for the target phase, so every event
arrives once, before the game's own listeners:

```actionscript
import uixl.Input;

var stop:Function = Input.listen(menu.stage, function(e:Object):void {
    var i:Object = Input.read(e);
    if (i.nav == Input.BACK && i.up) { Input.consume(e); close(); }
});
```

`Input.read(e)` gives every event the same shape, whatever the device:

| Field | Meaning |
|---|---|
| `nav` | `Input.LEFT`, `RIGHT`, `UP`, `DOWN`, `PRESS` (A, Enter, Space), `BACK` (B, Escape) or `null`; the raw code is in `navCode` |
| `down`, `up`, `repeat` | pressed now, let go, held and repeated by the game |
| `pad` | from the gamepad |
| `code` | the key code (keyboard) |

`Input.consume(e)` stops the event, so the game does not act on it. Other helpers:

| Function | Use |
|---|---|
| `listenFor(d, fn)` | like `listen`, for as long as `d` is on the stage (also when it gets there later) |
| `capture(fn)` | every input event before anything of the game sees it, for typing (below) |
| `char(i)`, `isBackspace(i)` | the character a key types (below), Backspace |
| `capsLock` | whether Caps Lock is on, as far as UIXL knows (below) |
| `clickOutside(d, fn)` | a mouse click outside `d`, for closing a popup |

Every function returns a function that stops listening.

### Typing

`Input.capture(fn)` gives `fn` every key of the UI file before anything of the game. A menu is more than one UI file:
its frame (`panel_common`) gets every key too and passes the actions of its input hints to WitcherScript (Space typed
into a name would equip the selected item). So while a capture runs, UIXL's script (`uixl.ws`) turns off
`OnInputHandled` of the common menu, the inventory and popups, the common menu's hotkeys and the menu's navigation,
until `stop` or the menu closes.

```actionscript
var stop:Function = Input.capture(function(e:Object):void {
    var i:Object = Input.read(e);
    Input.consume(e);
    if (!i.down && !i.repeat) return;
    var c:String = Input.char(i);
    if (c != null) text += c;                           // Space too
    else if (Input.isBackspace(i)) text = text.substr(0, text.length - 1);
    else if (i.nav == Input.PRESS) { done(true); stop(); }    // Enter, A
    else if (i.nav == Input.BACK) { done(false); stop(); }    // Escape, B
});
```

- Check `char` before `nav`: the game gives Space the meaning of Enter (`nav` is `PRESS`); `char` makes it `" "`.
  Navigation checks only `nav`, so Space still presses buttons elsewhere.
- `stop()` waits for the release of the keys pressed during the capture, because the game acts on the release (Escape
  that ended the name would close the menu); meanwhile it consumes everything and no longer calls `fn`. `stop(true)`
  ends at once, for example when the element leaves the stage.
- `char` reads the key code of a US layout: letters, digits, number pad, space, minus; no umlauts, Y and Z as on a US
  keyboard. Letters are capital with Shift or Caps Lock, not both. Scaleform's `Keyboard.capsLock` gives nothing, so
  `Input.capsLock` counts the presses of Caps Lock during captures, from off: if Caps Lock was on before, or pressed
  while nothing captured, the case is the wrong way round until it is pressed again during a capture.

All gamepad buttons are taken in some menus (in the
inventory and the skill menu every button has a use); plan a mod's pad controls around what is free, or enter your
elements from the game's own navigation (below).

## `uixl.Control`: a button

`Control` keeps the state of a button-like element and handles mouse, keyboard and gamepad; the mod draws it. The
draw function is called whenever the state changes:

```actionscript
import uixl.Control;
import uixl.Pixel;

var c:Control = new Control(sprite, function(c:Control):void {
    var px:Pixel = Pixel.of(c.sprite);
    var g:Graphics = c.sprite.graphics;
    g.clear();
    px.fill(g, 0, 0, px.w(150), px.h(40), c.hover || c.focused ? 0x30405A : 0x101820, 0.9);
    px.frame(g, 0, 0, px.w(150), px.h(40), 1, c.active ? 0xFFD060 : 0x6080A0);
});
c.onClick = function(c:Control):void { /* a short press: mouse, A, Enter */ };
c.onHold = function(c:Control):void { /* held for holdMs */ };
c.holdMs = 1000;
```

| State | Meaning |
|---|---|
| `hover` | the mouse is over it |
| `focused` | chosen by keyboard or pad ([`Focus`](#uixlfocus-keyboard-and-pad)) |
| `pressed` | held down now; `holdProgress()` is 0..1, for a fill or a bar |
| `disabled` | set by the mod; no clicks, drawn as the mod likes |
| `active` | the mod's own "selected" or "on" |

Callbacks: `onClick`, `onHold`, `onRightClick`, `onHover` (the mouse comes or goes). With `onHold` set, a press let go
after `clickMs` counts as a hold that was given up, not as a click. `data` holds anything of the mod's.

## `uixl.Focus`: keyboard and pad

```actionscript
import uixl.Focus;

var f:Focus = new Focus([c1, c2, c3]);   // one row; new Focus(items, n) for n columns
f.leaveAt = {up: true, down: false, left: false, right: false};
f.onLeave = function(f:Focus, how:String):void { /* give the game its selection back */ };
f.enter();                               // e.g. when "down" leaves the game's lowest slot
```

While the group has the focus it takes the arrows, A/Enter and B/Escape before the game; everything else passes on.
Arrows move between visible, enabled controls. Past an edge the group is left in that direction if `leaveAt` allows
it (otherwise the arrow is used up), B or Escape leave with `Input.BACK`, and the group leaves with `"closed"` when
its controls leave the stage.

How the pad gets from the game's elements into a group depends on the menu: each tells its selection differently.
That part stays with the mod. `Focus.atBottom(list)` and `Focus.atTop(list)` tell whether the selection of one of the
game's slot lists is in its last or first row:

```actionscript
Input.listen(menu.stage, function(e:Object):void {
    var i:Object = Input.read(e);
    if (i.down && i.nav == Input.DOWN && !focus.active && Focus.atBottom(list)) {
        Input.consume(e);
        focus.enter(0);
    }
});
```

## `uixl.Text`: labels

```actionscript
import uixl.Text;

label.text = name;
Text.fit(label, 20, 12);   // size 20, smaller down to 12 until it fits the field's width
Text.centre(label, Pixel.of(btn), px.w(155), px.h(42), 4);
```

Set the look first (font, colour; `Game.textLike` below). `fit` shrinks the font until the text fits, `centre` puts
the field in the middle of a box on whole pixels.

## `uixl.style.Game`: the game's look

An optional set of the game's own looks, rebuilt in whole screen pixels. The values were measured from the game's UI
files; every one can be changed per call (`opts`), so a mod can start from the game's look and make it its own.

```actionscript
import uixl.style.Game;

var c:Control = new Control(sprite, Game.slotDraw(155, 42));   // a button that looks like a skill slot
Game.band(g, Pixel.of(panel), 0, 0, px.w(400), px.h(60));      // the frame of the map's region name
new Control(sprite, function(c:Control):void {
    Game.button(c, 155, 42, {label: field, text: "Load"});     // the band as a whole button, every state
});
Game.textLike(myField, self.tfItemName);                       // the font of one of the game's text fields
```

| Function | Draws |
|---|---|
| `slot`, `slotDraw` | the frame of the skill menu's slots: outer line, inner frame with stepped corners |
| `band` | the frame of the world map's region name |
| `button` | a whole control as that band for every state, with its label in gold capitals |
| `textLike(field, model, opts)` | copies font, size and colour of a game text field; `{font: "$NormalFont"}` names a game font, `size` and `color` override |

The colours of hover, active and hold are not the game's (its band has no such states); the constants
(`Game.BUTTON_TEXT`, `Game.SLOT_OUTER`, ...) show what is used.

## Checking a mod's elements

- Test at 16:9, 16:10 and 21:9, and with the interface frame made smaller: the game's options can shrink the frame
  the HUD and the menus are laid out in (horizontal and vertical frame scale).
- Test with mouse, keyboard and gamepad. Switching between them in the menu is a common source of trouble.
- Test with other popular UI mods installed. Mods that replace a whole UI file may move the game's elements your
  mod places against, or remove them. Where an element moved, your mod's elements should follow it; where one is
  missing, your mod should skip what depends on it, without an error and without drawing anything in a wrong place.

A mod that uses a runtime class its UIXL does not have yet (an older `UIXL.dll`) is not loaded; the report and the
notice after loading a save name the classes and say to update UIXL.

Next: [Load order and compatibility](09-load-order-and-compatibility.md).
