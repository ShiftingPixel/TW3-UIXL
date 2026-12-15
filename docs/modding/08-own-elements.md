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
| `uixl.Text` | fits a text into its field, centers it on whole pixels, and gets a text in the player's language |
| `uixl.TextEntry` | typing a text into a field, with the player's keyboard layout |
| `uixl.Frame` | work on the next frames ([Writing AS3](05-writing-as3.md#later-uixlframe)) |
| `uixl.style.Game` | optional: the game's look (frames, bands, buttons, fonts), every value changeable |

`uixl.TextEntry`, `Focus.join`, `Focus.onEnter`, `Place.follow`, several references in `Place`, `Pixel.keep`, `Input.isPad`, `Input.onDevice` and
`Text.loc` are new in UIXL 1.1.0: a mod that uses them should name that version as a requirement.

## `uixl.Pixel`: sharp lines

The game lays its menus out 1920 units wide and scales them to the screen. A line of one unit then lands between screen
pixels: blurred, or thicker on one side. `Pixel` works out how many screen pixels one unit of an object is (x and y
apart) and draws rectangles whose edges fall on whole pixels:

```actionscript
import uixl.Pixel;

var px:Pixel = Pixel.of(button);   // after the button is on the stage
var g:Graphics = button.graphics;
g.clear();
px.fill(g, 0, 0, px.w(155), px.h(42), 0x1A1A1A, 0.9);
px.frame(g, 0, 0, px.w(155), px.h(42), px.lineX(1), 0x8C7A5B);
Pixel.snap(bar);                   // the bar's own position on whole pixels
```

Coordinates of `fill`, `frame` and `rect` are screen pixels from the object's origin (integers); `w` and `h` turn
units into pixels, `ux` and `uy` pixels back into units. Every call is a fill of its own, so overlapping pieces never
cancel each other out.

Give the thickness of a line in units as well, through `lineX` or `lineY`: they turn it into whole pixels, at least one,
so the line grows with the resolution. `px.lineX(1)` is 1 pixel on a screen 1920 pixels wide and 2 on one 3840 pixels
wide. A plain `1` stays one pixel everywhere and looks finer the higher the resolution is.

For an object that is scaled differently in x and y, `frameXY` takes both: `lineX` for the left and right side, `lineY`
for top and bottom.

Scale and rotation of the object and its parents count. Lines of an object turned by anything but 90, 180 or 270
degrees are slanted, so they are never on whole pixels.

A drawing is right for the scale it was made at. `Pixel.keep` draws it when the object is on the stage, and again when
its scale on the screen has changed and stands still. During a large change it also draws in between:

```actionscript
Pixel.keep(panel, function(px:Pixel):void {
    panel.graphics.clear();
    px.frame(panel.graphics, 0, 0, px.w(400), px.h(60), px.lineX(1), 0x8C7A5B);
});
```

It returns a function that ends it. All kept drawings share one check per frame. A [`Control`](#uixlcontrol-a-button)
does this by itself.

The stage's own size is not the resolution: `stageWidth` is 1920 on a 2560 × 1600 screen. `Pixel` asks UIXL's
WitcherScript for the real one.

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

`Place.follow` does the same and keeps the element there while the game moves, scales, shows or hides the reference:

```actionscript
Place.follow(badge, self.mcHubMapPinPanel, Place.BELOW, 12);
Place.follow(badge, list, Place.RIGHT, 8, {align: Place.START, masked: true,
    onShown: function(shown:Boolean):void { badge.visible = shown; }});
```

The side is `Place.BELOW`, `ABOVE`, `RIGHT` or `LEFT`. The options are `align`, `fading`, `masked` and `onShown`,
which is called at once and whenever the reference begins or stops to show something. `follow` works while your element
is on the stage and returns a function that ends it. It is cheap: per frame it only compares where the reference is. Its
content is measured four times a second, so a change there (a longer list) is followed within a quarter of a second.

Several elements count as one when you pass an array, as in `Place.above(bar, [tab1, tab2, tab3], 10, Place.CENTRE)`. This
works with `bounds`, `below` and the others, but not with `follow`.

What a mask hides counts as visible, unless you pass `masked` as `true` (the last argument of `bounds`, `below` and the
others): then only the part inside masks and `scrollRect`s counts, for example of a list that scrolls behind a mask. A
mask counts with its box, whatever its shape. Masks of layers in the game's timelines cannot be read.

`Place.visibleIn(d, top)` and `Place.shown(d)` tell whether an element and its parents are visible.

Limits: a rotated element counts with the box around it. Of a container, `bounds` counts what its children draw, not a drawing of its own next to them; the game's drawings are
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
| `pad` | from the gamepad. A press of the D-pad comes twice: with `nav` null and its own `navCode` (`dpad_up`, ...), then as the arrow key with `pad` false. Act on `nav` and it counts once, as in `Focus` |
| `code` | the key code (keyboard) |

`Input.consume(e)` stops the event, so the game does not act on it. Other helpers:

| Function | Use |
|---|---|
| `listenFor(d, fn)` | like `listen`, for as long as `d` is on the stage (also when it gets there later) |
| `capture(fn)` | every input event before anything of the game sees it, for typing (below) |
| `char(i)`, `isBackspace(i)` | the character a key types (below), Backspace |
| `capsLock` | whether Caps Lock is on, as far as UIXL knows (below) |
| `isPad` | whether the player uses the gamepad now |
| `onDevice(d, fn)` | `fn(pad)` at once and whenever the player changes between gamepad and keyboard or mouse, while `d` is on the stage |
| `clickOutside(d, fn)` | a mouse click outside `d`, for closing a popup |

`listen`, `listenFor`, `capture`, `onDevice` and `clickOutside` each return a function. Call it to stop listening, as
`stop` in the examples.

### Typing

[`TextEntry`](#uixltextentry-typing-a-text) is made for this. It is built on `Input.capture(fn)`, which gives `fn` every
key of the UI file before anything of the game:

```actionscript
var stop:Function = Input.capture(function(e:Object):void {
    var i:Object = Input.read(e);
    Input.consume(e);
    if (i.down && i.nav == Input.BACK) stop();
});
```

- A menu is more than one UI file: its frame (`panel_common`) gets every key too and passes the actions of its input
  hints to WitcherScript (Space typed into a name would equip the selected item). So while a capture runs, UIXL's script
  (`uixl.ws`) turns off `OnInputHandled` of the common menu, the inventory and popups, the common menu's hotkeys and the
  menu's navigation, until `stop` or the menu closes.
- `stop()` waits for the release of the keys pressed during the capture, because the game acts on the release (Escape
  that ended the name would close the menu); meanwhile it consumes everything and no longer calls `fn`. `stop(true)`
  ends at once, for example when the element leaves the stage.
- `Input.char(i)` reads the key code the game gives, which follows the keyboard's layout only for letters: letters,
  digits, number pad, space, minus, no umlauts. Use it for single keys, not for text. Check it before `nav`: the game
  gives Space the meaning of Enter. `Input.capsLock` counts the presses of Caps Lock during captures, from off.

All gamepad buttons are taken in some menus (in the
inventory and the skill menu every button has a use); plan a mod's pad controls around what is free, or enter your
elements from the game's own navigation (below).

## `uixl.Control`: a button

`Control` keeps the state of a button-like element and handles mouse, keyboard and gamepad; the mod draws it. The
draw function is called whenever the state or the control's scale on the screen changes:

```actionscript
import uixl.Control;
import uixl.Pixel;

var c:Control = new Control(sprite, function(c:Control):void {
    var px:Pixel = Pixel.of(c.sprite);
    var g:Graphics = c.sprite.graphics;
    g.clear();
    px.fill(g, 0, 0, px.w(150), px.h(40), c.hover || c.focused ? 0x30405A : 0x101820, 0.9);
    px.frame(g, 0, 0, px.w(150), px.h(40), px.lineX(1), c.active ? 0xFFD060 : 0x6080A0);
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

While the group has the focus it takes the arrows (or W, A, S, D), A/Enter and B/Escape before the game; everything else passes on.
Arrows move between visible, enabled controls. Past an edge the group is left in that direction if `leaveAt` allows
it (otherwise the arrow is used up), B or Escape leave with `Input.BACK`, and the group leaves with `"closed"` when
its controls leave the stage.

`f.onEnter` is called when the group gets the focus, also through `Focus.join`. Use it to play a sound, or to begin with
another control: `f.set(i)`.

### From a list of the game into the group

`Focus.join` connects a group with one of the game's lists, in the inventory or the skills for example:

```actionscript
var stop:Function = Focus.join(list, Input.DOWN, f);
```

A press down that finds nothing more in the list goes into the group, before the menu changes the module or closes with
it. The list has no selection meanwhile. When the group is left (up here, B or Escape, or `leave()`), the list gets its
selection back. `Input.UP`, `LEFT` and `RIGHT` work the same way, and several lists may lead to one group.

| Option | Meaning |
|---|---|
| `at` | the index of the control that gets the focus first. Default: the first one that can be used |
| `park` | Normally the list has no selection while the group has the focus. `false` keeps it, for a list whose selection shows something, like the text of the selected quest |
| `when` | `function():Boolean`, called before the group is entered. When it returns `false`, the game gets the key as usual |
| `edge` | `function(list):Boolean`, needed for lists that jump from the last entry to the first. It returns `true` when the selection is at the edge where the player should get into the group. Use `Focus.atTop` or `Focus.atBottom` |

- `join` works with every list that has a `selectedIndex`. The map has none, it has a free cursor: call `enter` and
  `leave` yourself there.
- Some lists jump from the last entry to the first (the journal's quests, the skill slots up and down). They have no
  edge of their own, so they need `edge`, as in `Focus.join(socketsList, Input.UP, f, {edge: Focus.atTop})`.
- The skill tree on the left of the skills tab is no such list and moves with the stick's angle: call `enter` yourself.
- A menu is made of modules, and one of them has the focus. Only a list in that module leads into the group.
- A key that is held down stops at the edge; the next press goes on.
- When another mod takes the key at the same edge, the group is not entered.

`Focus.atBottom(list)` and `Focus.atTop(list)` tell whether the selection of a slot list is in its last or first row.

## `uixl.TextEntry`: typing a text

Lets the player type a line into a text field of yours, in a menu:

```actionscript
import uixl.TextEntry;

TextEntry.start(label, {max: 30, onDone: function(text:String, ok:Boolean):void {
    if (ok) rename(text);
}});
```

The field keeps its look. UIXL takes the characters from Windows, so typing follows the player's keyboard layout, with umlauts, AltGr,
dead keys and Caps Lock. There is a caret, a selection (Shift with the arrows, Home and End, Ctrl+A), Ctrl+C, X and V,
and Ctrl with the arrows or Backspace goes by words. A text wider than the field scrolls along with the caret.

Enter, A or a click elsewhere takes the text (when the field is in a `uixl.Control`, a click outside the control); Escape or B brings the old one back. The game gets no keys meanwhile.

| Option | Meaning |
|---|---|
| `text` | the text in the field at the start. Default: what the field shows already |
| `max` | the maximum number of characters. Default: 100 |
| `allow` | `function(c:String):Boolean`, called for every character typed or pasted. `false` leaves the character out |
| `onChange`, `onDone` | `function(text)` after every change; `function(text, ok)` once at the end, with `ok` `false` when the old text came back |
| `color`, `selection` | the color of the caret, and the one behind selected text |

`start` returns the entry. Its `end(true)` takes the text from your code, `end(false)` brings the old one back.

Limits: it works in menus, not on the HUD, and a character only shows when the field's font has it. Chinese, Japanese
and Korean cannot be typed, only pasted (Ctrl+V), because their input methods are not supported. Other layouts without
Latin letters, such as Cyrillic or Arabic, are untested.

## `uixl.Text`: labels

```actionscript
import uixl.Text;

label.text = name;
Text.fit(label, 20, 12);   // size 20, smaller down to 12 until it fits the field's width
Text.centre(label, Pixel.of(btn), px.w(155), px.h(42), 4);
```

Set the look first (font, colour; `Game.textLike` below). `fit` shrinks the font until the text fits, `centre` puts
the field in the middle of a box on whole pixels.

### Texts in the player's language

Put texts into a `.w3strings` file per language, as any mod does. A field whose whole text is `[[key]]` shows the text
of the key. The game replaces it only when it draws, though: `textWidth`, `Text.fit` and `Text.centre` go by the key's
length. For a label that is measured, get the text first:

```actionscript
label.text = Text.loc("mymod_save");   // the key itself when there is no such text
Text.fit(label, 20, 12);
```

## `uixl.style.Game`: the game's look

An optional set that draws elements like the game's, in whole screen pixels. Every value can be changed per call
(`opts`), so a mod can start from the game's look and make it its own.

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
| `slot`, `slotDraw` | the frame of the skill menu's slots, with the white marker when hovered, focused or active |
| `band` | the frame of the world map's region name |
| `button` | a whole control as that band for every state, with its label and the white marker when hovered or focused |
| `textLike(field, model, opts)` | copies font, size and colour of a game text field; `{font: "$NormalFont"}` names a game font, `size` and `color` override |

The constants (`Game.BUTTON_TEXT`, `Game.SLOT_OUTER`, ...) show what is used.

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
