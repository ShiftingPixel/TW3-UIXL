# The runtime

This page is for looking things up. It explains how each class of the runtime works in detail, and you do not have to
read all of it. [Writing AS3](05-writing-as3.md#which-runtime-class-to-use) says in short what the runtime offers and
when to use which class.

- **[Game objects, data and messages](#game-objects-data-and-messages):**
  [`Access`](#uixlaccess-private-and-protected-members), [`State`](#uixlstate-fields-of-your-own),
  [`Data`](#uixldata-to-and-from-witcherscript), [`Log`](#uixllog-messages)
- **[Time](#time):** [`Frame`](#uixlframe-later), [`Ticker`](#uixlticker-on-every-frame)
- **[Drawing and placing](#drawing-and-placing):** [`Pixel`](#uixlpixel-sharp-lines),
  [`Place`](#uixlplace-next-to-the-games-elements), [`Screen`](#uixlscreen-the-visible-screen),
  [`Text`](#uixltext-labels), [`style.Game`](#uixlstylegame-the-games-look)
- **[Input](#input):** [`Input`](#uixlinput-keyboard-and-gamepad), [`Control`](#uixlcontrol-a-button),
  [`Focus`](#uixlfocus-keyboard-and-pad), [`KeyHints`](#uixlkeyhints-button-hints),
  [`TextEntry`](#uixltextentry-typing-a-text)

## What all classes have in common

- `d` is the element a function works on or the one it belongs to.
- Functions that keep running, such as `Frame.until` or `Place.follow`, return a function. Call it to end them early.
- An error in a function you pass is caught and written to the log. The game's code goes on.
- What came after UIXL 1.0.0 has its version next to it.

## Versions

The runtime has its own version number, shown in the first line of the report:

| Runtime | UIXL |
|---|---|
| 3 | 1.2.0 |
| 2 | 1.1.0 |
| 1 | 1.0.0 |

`uixl-cli compile` finds out which version a mod needs, prints it and writes it into the mod's `.swf`. The mod then works
with this version and every newer one, without being compiled again. Name the matching UIXL version as a requirement of
your mod.

If the player's UIXL is older, the mod is not loaded. The report and a notice in the game tell the player to update UIXL.

The runtime itself is not part of the mod's `.swf`.

## Game objects, data and messages

How to use game objects in general is in [Writing AS3](05-writing-as3.md#game-objects).

### `uixl.Access`: private and protected members

AS3 does not let a mod reach private, protected or internal members. `Access` does:

```actionscript
import uixl.Access;

var pin:int = Access.get(self, "_closestPinIndex");
Access.set(self, "_visible", true);
Access.call(self, "UnselectPin", false);
```

| Function | What it does |
|---|---|
| `get(self, name)` | returns the member's value |
| `set(self, name, value)` | changes it |
| `call(self, name, ...args)` | calls the method and returns its result |

- Public members need no `Access`: `self.name` works.
- It works for every class a mod hooks, for its base classes in the same file, and for the classes under `access:` in the
  YAML ([YAML format](03-yaml-format.md#access)).
- The object's own class is tried first, then its base classes.
- `get` and `call` throw an error when the member is missing or its value is `undefined`.

### `uixl.State`: fields of your own

The game's objects cannot get new fields. `State` keeps them for you, like `@addField` in WitcherScript:

```actionscript
import uixl.State;

State.of(self).mymodButtons = bar;
var bar:Sprite = State.of(self).mymodButtons as Sprite;
```

| Function | What it does |
|---|---|
| `of(object)` | returns a plain object for your fields, always the same one for the same game object |

- The fields are gone when the game object is.
- All mods share them. Use names with a prefix of your own: `mymodButtons`, not `buttons`.

### `uixl.Data`: to and from WitcherScript

The script side of both functions is on the page [WitcherScript](06-witcherscript.md).

```actionscript
import uixl.Data;

Data.bind(self, "mymod.status", show);       // calls show(text) whenever the script sets the key
Data.call(self, "OnMyModSaved", "slot 1");   // calls the event of the menu's script class
```

| Function | What it does |
|---|---|
| `bind(menu, key, fn)` | calls `fn(value)` whenever the script sets the key |
| `call(menu, event, ...args)` | calls an event of the menu's script class. Returns `false` if it could not be sent |

- `menu` is the hooked menu or one of its components. It must be on the menu's display list.
- Bind once, usually in the menu's `configUI`. It stays bound while the menu lives.
- Use keys and event names with a prefix of your own, so they do not clash with the game's or another mod's.
- The game ignores an event its script does not have. `call` still returns `true` then.
- Do not register with the game's `GameEvent.REGISTER` and a function of your own: the game expects a method of an
  object. `bind` makes such an object.

### `uixl.Log`: messages

```actionscript
import uixl.Log;

Log.report("found " + n + " slots", self);   // in tw3se.log: [UIXL] [runtime] found 12 slots
```

| Function | What it does |
|---|---|
| `report(text, from)` | writes a line to the TW3SE log. `from` is the menu or a component that sends it |
| `lines` | the last messages of this UI file, at most `LIMIT` (200) |

- The sender must be on the screen. If it is not (a static method's class, a `FiniteStateMachine`, a Gwent
  `CardInstance`, the stage), UIXL uses the last sender of the same UI file that was. If there was none yet, the line is
  lost.
- `trace` reaches no log in the game.
- Use it while you develop. A released mod should stay quiet.

## Time

### `uixl.Frame`: later

The game often lays out a list, moves a selection or fades a panel in one frame after the method you hook. Code that
reads the result must wait:

```actionscript
import uixl.Frame;

Frame.next(menu, function():void { ... });                // once, on the next frame
Frame.repeat(menu, 5, function(n:int):Boolean { ... });   // on each of the next 5 frames; true stops
```

For a delay or an animation, use time instead of frames ([why](05-writing-as3.md#time-instead-of-frames)):

```actionscript
Frame.after(menu, 500, function():void { ... });    // once, after half a second
Frame.until(menu, 300, function(ms:int):Boolean {   // on every frame for 0.3 seconds; true stops
    panel.alpha = ms / 300;
    return false;
});
```

If a task takes too long for one frame, the game stutters. `work` splits it over several frames:

```actionscript
Frame.work(menu, function(count:int):int {
    var part:Array = items.splice(0, count);
    for each (var item:Object in part) add(item);
    return part.length;   // how many were done; 0 ends it
}, 300, 5, 200);          // at most 300 items per second and 5 per frame, after 0.2 seconds
```

| Function | What it does |
|---|---|
| `next(d, fn)` | calls `fn()` on the next frame |
| `repeat(d, frames, fn)` | calls `fn(n)` on each of the next frames, with `n` counting from 0. `true` stops |
| `after(d, ms, fn)` | calls `fn()` once when the time is over. Since UIXL 1.2.0 |
| `until(d, ms, fn)` | calls `fn(ms)` on every frame with the time since the start. `true` stops. Since UIXL 1.2.0 |
| `work(d, fn, perSecond, most, pause)` | calls `fn(count)`, which does up to `count` items and returns how many it did. `0` ends it. Since UIXL 1.2.0 |

| Setting of `work` | Meaning | Default |
|---|---|---|
| `perSecond` | items per second | 300 |
| `most` | the most items in one frame, so slow frames do not get slower | 5 |
| `pause` | milliseconds before the first items | 0 |

- `d` is usually the menu. `after`, `until` and `work` end by themselves when it leaves the stage.
- The last call of `until` always gets the full time, so the fade above ends at exactly 1.
- All mods share one frame listener for `after`, `until` and `work`, so they cost very little.
- If the game has a method you can hook instead, do that. `Frame` is for cases without one.

### `uixl.Ticker`: on every frame

For something you have to watch all the time:

```actionscript
import uixl.Ticker;

var stop:Function = Ticker.on(panel, function(first:Boolean):void { ... });
```

| Function | What it does |
|---|---|
| `on(d, fn)` | calls `fn(first)` on every frame while `d` is on the stage. Since UIXL 1.1.0 |

- `fn` also runs at once or as soon as `d` gets on the stage. `first` is `true` then.
- All functions passed to `on` share one frame listener, but each still runs on every frame. Keep yours short.
- For positions use [`Place.follow`](#uixlplace-next-to-the-games-elements) and for drawings
  [`Pixel.keep`](#uixlpixel-sharp-lines). They only act when something has changed.

## Drawing and placing

### `uixl.Pixel`: sharp lines

The game lays its menus out 1920 units wide and scales them to the screen. A line of one unit then lands between screen
pixels: blurred or thicker on one side. `Pixel` draws rectangles whose edges fall on whole pixels:

```actionscript
import uixl.Pixel;

Pixel.keep(panel, function(px:Pixel):void {
    var g:Graphics = panel.graphics;
    g.clear();
    px.fill(g, 0, 0, px.w(400), px.h(60), 0x1A1A1A, 0.9);
    px.frame(g, 0, 0, px.w(400), px.h(60), px.lineX(1), 0x8C7A5B);
});
Pixel.snap(panel);   // the panel's own position on whole pixels
```

| Function | What it does |
|---|---|
| `Pixel.keep(d, draw)` | calls `draw(px)` when `d` is on the stage and again after its scale on the screen has changed. Since UIXL 1.1.0 |
| `Pixel.of(d)` | returns the `Pixel` for the current scale of `d`. Call it when `d` is on the stage |
| `Pixel.snap(d)` | moves `d` to the nearest whole pixel |

With the `Pixel` you draw. Positions and sizes are whole screen pixels, counted from the object's origin:

| Member | What it does |
|---|---|
| `w(units)`, `h(units)` | turn a width or a height from units into pixels |
| `ux(pixels)`, `uy(pixels)` | turn pixels back into units |
| `lineX(units)`, `lineY(units)` | turn the thickness of a line into pixels, at least 1 |
| `fill(g, x, y, width, height, color, alpha)` | draws a filled rectangle. `alpha` is optional, like below |
| `frame(g, x, y, width, height, thickness, color, alpha)` | draws a frame inside the rectangle |
| `frameXY(g, x, y, width, height, tx, ty, color, alpha)` | the same with `tx` for the left and right side and `ty` for top and bottom |
| `rect(g, x, y, width, height)` | adds a rectangle to a fill you began yourself with `beginFill` |
| `kx`, `ky` | how many screen pixels one unit is |

- Use `lineX` or `lineY` for the thickness of a line. `px.lineX(1)` is 1 pixel on a screen 1920 pixels wide and 2 pixels
  at 3840. A plain `1` is always one pixel and looks thinner at high resolutions.
- Use `frameXY` with `lineX` and `lineY` for an object that is scaled differently in x and y.
- A [`Control`](#uixlcontrol-a-button) calls its draw function again by itself. It needs no `keep`.
- All kept drawings share one check per frame.
- Lines of an object turned by anything but 90, 180 or 270 degrees are slanted, so they are never on whole pixels.
- `stageWidth` is not the resolution. It is 1920 on a 2560 × 1600 screen. `Pixel` asks UIXL's WitcherScript for the
  real one.

### `uixl.Place`: next to the game's elements

The game's elements move with the resolution and with other mods. `Place` reads where they really are:

```actionscript
import uixl.Place;

if (!Place.below(panel, self.mcHubMapPinPanel, 12)) Place.at(panel, 100, 200);   // in MapMenu
Place.rightOf(icon, self.tfItemName, 8, Place.CENTRE);                           // in TooltipInventory
Place.follow(badge, self.mcHubMapPinPanel, Place.BELOW, 12);                     // and stays there
```

| Function | What it does |
|---|---|
| `below(d, ref, gap, align, fading, masked)` | puts `d` below the visible part of `ref`, on whole pixels. Returns `false` and leaves `d` alone when `ref` shows nothing |
| `above`, `leftOf`, `rightOf` | the same on the other sides |
| `follow(d, ref, side, gap, options)` | the same and keeps `d` there when `ref` moves, scales, appears or disappears. Since UIXL 1.1.0 |
| `at(d, x, y)` | puts `d` at a position of its parent, on whole pixels |
| `bounds(d, space, includeText, fading, masked)` | returns the box around the visible part of `d` in the coordinates of `space`, or `null` |
| `shown(d)` | whether `d` is on the stage and neither `d` nor one of its parents is hidden or at alpha 0 |
| `visibleIn(d, top)` | whether `d` and its parents up to `top` are visible. Alpha does not count |

| Parameter | Meaning | Default |
|---|---|---|
| `ref` | the game's element or an array of several. `follow` takes an array since UIXL 1.2.0 | |
| `gap` | the distance, in units of the parent of `d` | 0 |
| `align` | the place on the other axis: `Place.KEEP` (as it is), `START`, `CENTRE` or `END` of `ref` | `KEEP` |
| `fading` | `true`: count parts at alpha 0, for a panel that is still fading in | `false` |
| `masked` | `true`: count only what masks and `scrollRect`s let through, for example for a list that scrolls | `false` |
| `includeText` | `true`: count text fields too. Their box is often wider than the text | `false` |
| `side` | `Place.BELOW`, `ABOVE`, `LEFT` or `RIGHT` | |

`follow` takes `align`, `fading` and `masked` as `options`, and two more:

- `onScreen: true` keeps `d` on the screen. If there is no room on the chosen side of `ref`, but on the opposite one, `d`
  goes there: above `ref` instead of below it, for example. Since UIXL 1.2.0.
- `onShown(shown)` is called at the start and whenever `ref` appears or disappears.

```actionscript
Place.follow(badge, [tab1, tab2, tab3], Place.RIGHT, 8, {align: Place.START,
    onShown: function(shown:Boolean):void { badge.visible = shown; }});
```

- Do not use `getBounds` for this: it also counts hidden children and the whole box of text fields.
- Your own element may still be hidden when you place it.
- `follow` works while `d` is on the stage. It costs little, because on each frame it only checks whether `ref` has moved.
  Changes inside `ref`, such as a list that gets longer, are noticed within a quarter of a second.
- A rotated element counts as the box around it, and a mask as a rectangle, whatever its shape. Masks of layers in the
  game's timelines cannot be read.
- If a container has children, what is drawn into its own `graphics` does not count. The game does not do this, so it
  only matters when `ref` is a sprite of your own.
- A hidden element (`visible = false`), such as the minimap's mask, counts as empty. Use its `getBounds` if you need it.

### `uixl.Screen`: the visible screen

The game lays out its menus in a 16:9 area in the middle of the screen. On 21:9 and 32:9 the strips left and right of it
stay empty, unless an aspect ratio mod moves parts of the UI there. `Screen` gives the real size:

```actionscript
import uixl.Screen;

var r:Rectangle = Screen.bounds(menu);   // the whole screen, in menu's units
Screen.onResize(menu, layout);           // calls layout(menu) now and whenever the window changes
```

| Function | What it does |
|---|---|
| `bounds(d)` | returns the whole screen in the coordinates of `d`, or `null` while `d` is not on the stage |
| `aspect(d)` | returns width divided by height: 1.78 on 16:9, 2.37 on 21:9 |
| `onResize(d, fn)` | calls `fn(d)` at once and whenever the window changes its size, while `d` is on the stage |

### `uixl.Text`: labels

```actionscript
import uixl.Text;

label.text = Text.loc("mymod_save");   // the text in the player's language
Text.fit(label, 20, 12);               // size 20, or smaller down to 12 until it fits
Text.centre(label, px, px.w(155), px.h(42));
```

| Function | What it does |
|---|---|
| `loc(key)` | returns the text of the key or the key itself when there is no text. Since UIXL 1.1.0 |
| `fit(field, max, min, margin)` | gives the text the largest font size from `max` down to `min` that fits the field's width. `margin` is the space left free, in units for both sides together. Default: 6 |
| `centre(field, px, W, H, side)` | puts the field in the middle of a box of `W` × `H` pixels at its parent's origin. `side` is the space left and right, in units. Default: 4 |

- Set the font and color first, for example with [`Game.textLike`](#uixlstylegame-the-games-look).
- `centre` centers from top to bottom. From left to right, the alignment of the field decides.
- Put your texts into a `.w3strings` file per language, as any mod does.
- A field whose whole text is `[[key]]` shows the text of the key too. But the game inserts it only when it draws, so
  `textWidth`, `fit` and `centre` still measure the key. Use `loc` if you need them.

### `uixl.style.Game`: the game's look

Draws elements like the game's, in whole screen pixels. You can change every value, so a mod can start from the game's
look and make it its own.

```actionscript
import uixl.style.Game;

Game.textLike(label, self.tfItemName);                        // the font of one of the game's text fields
new Control(sprite, function(c:Control):void {
    Game.button(c, 155, 42, {label: label, text: "Load"});    // a button in the game's look
});
new Control(icon, Game.slotDraw(64, 64));                     // a button that looks like a skill slot
```

| Function | What it does |
|---|---|
| `textLike(field, model, opts)` | gives `field` the font, size and color of a game text field and returns the format. `model` can be `null` if you name the font |
| `button(c, width, height, opts)` | draws a [`Control`](#uixlcontrol-a-button) as a button, in every state. Call it in the draw function |
| `slotDraw(width, height, opts)` | returns a draw function that makes a control look like a skill slot |
| `slot(g, px, W, H, state, opts)` | draws only the frame of a skill slot |
| `band(g, px, X, Y, W, H, opts)` | draws only the frame of the world map's region name |

`width` and `height` are in units. `X`, `Y`, `W` and `H` are in pixels, as for `Pixel`.

A hovered or focused control gets the white marker of the game's selected elements. A disabled one is half transparent.

The **options** in `opts` can always be left out. Lengths are in units:

| For | Option | Meaning |
|---|---|---|
| `textLike` | `font`, `size`, `color`, `align`, `bold`, `italic`, `leading`, `letterSpacing` | replace what comes from `model`. A font of the game begins with `$`, such as `$NormalFont` |
| `button` | `label`, `text` | the text field in the control and its text. Default: the text it has |
| | `upper` | `true`: capitals |
| | `lit` | `false`: dimmed text |
| | `editing` | `true`: gold lines and a cursor. A running [`TextEntry`](#uixltextentry-typing-a-text) in the label is noticed by itself |
| | `fontMax`, `fontMin` | the limits of the font size |
| | `holdFrom` | when the fill for a hold begins, in milliseconds. Default: the control's `clickMs` |
| | `lineHover`, `lineActive`, `textColor`, `textDim`, `holdFill`, `holdFillAlpha`, `disabledAlpha` | colors and alpha of the states |
| `band`, `button` | `fill`, `fillAlpha`, `line` | the background and the color of the lines |
| | `lineW`, `inner`, `step` | the thickness of the lines, and how far the inner line and its corners are from the edge |
| `slot`, `slotDraw` | `fill`, `fillAlpha`, `fillHover`, `fillHoverAlpha` | the background |
| | `outer`, `outerHover`, `outerActive`, `inner`, `innerLit` | the colors of the two lines |
| | `lineW`, `inset`, `step` | the thickness of the lines, and how far the inner line and its corners are from the edge |

The `state` of `slot` is an object with any of these: `hover` and `active` (`true` draws the marker), `lit` (`true` takes
`innerLit`) and `outer` (a color for the outer line).

The **constants** hold the default values, so you can use the game's colors in your own drawings:

| Constants | Used by |
|---|---|
| `BAND_FILL`, `BAND_FILL_ALPHA`, `BAND_LINE`, `BAND_LINE_W`, `BAND_INNER`, `BAND_STEP` | `band`, `button` |
| `BUTTON_TEXT`, `BUTTON_TEXT_DIM`, `BUTTON_LINE_HOVER`, `BUTTON_LINE_ACTIVE`, `BUTTON_HOLD_FILL`, `BUTTON_HOLD_FILL_ALPHA`, `DISABLED_ALPHA`, `FONT_MAX`, `FONT_MIN` | `button` |
| `SLOT_FILL`, `SLOT_FILL_ALPHA`, `SLOT_FILL_HOVER`, `SLOT_FILL_HOVER_ALPHA`, `SLOT_OUTER`, `SLOT_OUTER_HOVER`, `SLOT_OUTER_ACTIVE`, `SLOT_INNER`, `SLOT_INNER_LIT`, `SLOT_INSET`, `SLOT_STEP`; since UIXL 1.1.0 `SLOT_LINE_W` | `slot`, `slotDraw` |
| `MARKER_LINE`, `MARKER_OUT`, `MARKER_INNER`, all since UIXL 1.1.0 | the white marker |

## Input

For buttons, start with [`Control`](#uixlcontrol-a-button) and [`Focus`](#uixlfocus-keyboard-and-pad). They already use
`Input`.

### `uixl.Input`: keyboard and gamepad

The game sends its input to the focused component, not to your element. `Input` listens where every event passes, before
the game acts on it:

```actionscript
import uixl.Input;

Input.listenFor(panel, function(e:Object):void {
    var i:Object = Input.read(e);
    if (i.nav == Input.BACK && i.up) { Input.consume(e); close(); }
});
```

| Function | What it does |
|---|---|
| `listenFor(d, fn, priority)` | calls `fn(event)` for every input event while `d` is on the stage |
| `listen(stage, fn, priority)` | the same until you end it |
| `read(event)` | returns what the event says, in the fields below |
| `consume(event)` | stops the event, so the game does not act on it |
| `clickOutside(d, fn)` | calls `fn(event)` when the mouse is pressed outside `d`, for closing a popup |
| `isPad` | whether the player uses the gamepad now. Since UIXL 1.1.0 |
| `onDevice(d, fn)` | calls `fn(pad)` at once and whenever the player changes between gamepad and keyboard or mouse, while `d` is on the stage. Since UIXL 1.1.0 |
| `capture(fn, priority)` | calls `fn(event)` for every key before anything of the game gets it, for typing (below) |
| `char(i)` | the character that the key types or `null`. `i` is what `read` returned (below) |
| `isBackspace(i)` | whether the key is Backspace |
| `capsLock` | whether Caps Lock is on, as far as UIXL knows (below) |

A listener with a higher `priority` gets the event first. The default is `Input.PRIORITY` (1000), and 5000 for `capture`.
The game listens at lower ones.

`read` returns the same fields for every device:

| Field | Meaning |
|---|---|
| `nav` | `Input.LEFT`, `RIGHT`, `UP`, `DOWN`, `PRESS` (A, Enter), `BACK` (B, Escape) or `null` |
| `navCode` | the game's own name for it (such as `dpad_up`) or `null` |
| `down`, `up`, `repeat` | pressed now, let go, held and repeated by the game |
| `code` | the key code |
| `shift` | Shift is held |
| `stick` | the direction of the right stick: `Input.LEFT`, `RIGHT`, `UP`, `DOWN` or `null`. Since UIXL 1.2.0 |
| `pad` | the event is from the gamepad |

- A press of the D-pad comes twice: first with `nav` `null` and `navCode` `dpad_up`, then as the arrow key with `pad`
  `false`. Act on `nav` and it counts once.
- The game gives Space the meaning of Enter, so its `nav` is `PRESS` too.
- In some menus, such as the inventory and the skill menu, every gamepad button is already used. Let the player reach
  your elements with the arrows instead ([`Focus`](#uixlfocus-keyboard-and-pad)).

#### Typing

[`TextEntry`](#uixltextentry-typing-a-text) is made for typing. If you need something else, it is built on `capture`:

```actionscript
var stop:Function = Input.capture(function(e:Object):void {
    var i:Object = Input.read(e);
    Input.consume(e);
    if (i.down && i.nav == Input.BACK) stop();
});
```

- A menu is more than one UI file, and its frame (`panel_common`) gets every key too. Space typed into a name would
  equip the selected item. So UIXL's script turns off the keys of the menus while a capture runs, until `stop` or until
  the menu closes. Since UIXL 1.2.1 this also works in popups, such as `popup_item_selection`. `uixl-cli compile` does
  not notice that a mod needs this: name UIXL 1.2.1 as a requirement yourself.
- `stop()` waits until the keys pressed during the capture are let go, because the game acts on that: Escape would close
  the menu. Until then it consumes everything and no longer calls `fn`. `stop(true)` ends at once, for example when the
  element leaves the stage.
- `char` knows letters, digits, the number pad, space and minus, but no umlauts. Use it for single keys, not for text.
  Check it before `nav`, because of Space.
- `capsLock` counts the presses of Caps Lock during captures, beginning with off. It is wrong if Caps Lock was on before.

### `uixl.Control`: a button

`Control` handles mouse, keyboard and gamepad for a button and keeps its state. Your mod draws it:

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
c.onClick = load;   // a short press: mouse, A, Enter
c.onHold = save;    // held for a second
```

| You set | Meaning | Default |
|---|---|---|
| `draw` | `function(c)`, called whenever the state or the scale on the screen changes. Also the second argument of `new Control` | |
| `onClick` | `function(c)`, after a press | |
| `onHold` | `function(c)`, once, while the button is still held | |
| `onRightClick` | `function(c)`, after a click with the right mouse button | |
| `onHover` | `function(c, over)`, when the mouse comes (`true`) or goes (`false`) | |
| `holdMs` | how long a hold takes, in milliseconds | 1000 |
| `clickMs` | with `onHold`: the longest press that still counts as a click | 200 |
| `disabled` | `true`: no clicks. How it looks is up to your drawing | `false` |
| `blocked` | `true`: no clicks for now, for example while the player types elsewhere. It does not redraw | `false` |
| `active` | your own "selected" or "on" | `false` |
| `data` | whatever you want to keep with the button | |

| You read | Meaning |
|---|---|
| `sprite` | the button's sprite |
| `hover` | the mouse is over it |
| `focused` | chosen with keyboard or gamepad ([`Focus`](#uixlfocus-keyboard-and-pad)) |
| `pressed` | held down now |
| `holdProgress()` | how far a hold is, from 0 to 1, for a bar that fills |

| Function | What it does |
|---|---|
| `redraw()` | calls `draw`. Use it when something else changed that your drawing shows |
| `pressStart()`, `pressEnd(inside)`, `tick()` | begin a press, end it (`false`: without a click) and check a hold. Only needed if you handle the input yourself. `Focus` uses them |
| `Control.around(d)` | returns the sprite of the control that `d` is in, or `null`. Since UIXL 1.1.0 |

- With `onHold`, a press between `clickMs` and `holdMs` does nothing.
- Since UIXL 1.2.0, a mouse that rests over the button without moving no longer counts as `hover` while the player uses the gamepad
  or after `Focus` has moved. The button is hovered again once the mouse moves.

### `uixl.Focus`: keyboard and pad

`Focus` lets the player move between your buttons with the arrows, W, A, S and D, or the gamepad:

```actionscript
import uixl.Focus;

var f:Focus = new Focus([c1, c2, c3]);   // one row; new Focus(items, n) for n columns
f.onLeave = function(f:Focus, how:String):void { ... };
f.enter();
```

| You set | Meaning | Default |
|---|---|---|
| `items` | the controls, row by row. Also the first argument of `new Focus` | |
| `columns` | how many are in a row. `0`: all in one row. Also the second argument | 0 |
| `leaveAt` | which arrows may leave the group at its edge: `{up, down, left, right}` | up and down |
| `keys` | more keys for the group: the game's names of gamepad buttons, such as `gamepad_X`, and key codes of the keyboard, for example `["gamepad_X", 8]`. Set them before `enter`. Since UIXL 1.2.0 | none |
| `onKey` | `function(f, i)`, when one of `keys` is pressed (`i.down`) or let go (`i.up`). `i` is what `Input.read` returns. The game does not repeat these keys while they are held. Since UIXL 1.2.0 | |
| `sections` | in which directions the right stick changes to another section of the menu (below): `{up, down, left, right}`. The menu keeps the directions that are not `true`. Since UIXL 1.2.0 | all, if the player came through `Focus.join`, else none |
| `onEnter` | `function(f)`, when the group gets the focus: for a sound or to begin with another control (`f.set(i)`). Since UIXL 1.1.0 | |
| `onMove` | `function(f, c)`, when the focus moves inside the group | |
| `onLeave` | `function(f, how)`, when the player leaves the group. `how` is the direction, `Input.BACK`, `"mouse"` (since UIXL 1.2.0) or `"closed"` when the menu was closed | |

| Member | What it does |
|---|---|
| `enter(at)` | gives the group the focus, on the control with this index or the first one that can be used. Returns `false` if there is none |
| `leave(how)` | takes the focus away. `onLeave` is only called if you pass `how` |
| `set(at)` | moves the focus to another control |
| `active` | whether the group has the focus |
| `index`, `current` | the focused control: its index (-1 for none) and itself (or `null`) |
| `step(from, nav)` | the index of the next control that can be used in a direction or -1 |
| `onInput(event)` | handles an input event. Only needed if you pass the input on yourself |
| `Focus.join(list, dir, group, options)` | connects the group with a list of the game (below). Since UIXL 1.1.0 |
| `Focus.atTop(list)`, `Focus.atBottom(list)` | whether the selection of a slot list is in its first or last row |

- While the group has the focus, it takes the arrows, A, Enter, B and Escape before the game. Everything else passes on.
- Since UIXL 1.2.0, A, Enter, Space, B, Escape and your `keys` belong to the group alone until they are let go. Nothing
  else in the menu or the frame around it acts on them, and the menu's button hints for them disappear. Show your own
  with [`KeyHints`](#uixlkeyhints-button-hints).
- The game uses the right stick to change between the sections of a menu. Since UIXL 1.2.0, your group is a section too.
  The stick goes back to the list the player came from, or left and right to the section beside it. Turn off the
  directions in which the stick scrolls a text, as in the glossary: `f.sections = {left: true, right: true}`.
- Since UIXL 1.2.0, the group also gives up the focus when the player moves the mouse onto a list of the menu or
  another control of the group.
- Hidden and disabled controls are skipped.
- B and Escape always leave the group.
- Call `leave()` when you hide your element, or the game gets none of these keys. When the element leaves the stage, the
  group gives up the focus by itself.

#### From a list of the game into the group

`Focus.join` connects a group with one of the game's lists, in the inventory or the skills for example:

```actionscript
Focus.join(list, Input.DOWN, f);
```

When the player presses down at the end of the list, the group gets the focus. When they leave the group, the list gets
its selection back. `Input.UP`, `LEFT` and `RIGHT` work the same way, and several lists may lead to one group.

Since UIXL 1.2.0, the right stick leads into the group from every row of the list, unless the game has another section
of its own in that direction. `sections` turns this off as well.

| Option | Meaning |
|---|---|
| `at` | the index of the control that gets the focus first. Default: the first one that can be used |
| `park` | Normally the list has no selection while the group has the focus. `false` keeps it, for a list whose selection shows something, like the text of the selected quest |
| `when` | `function():Boolean`, called before the group is entered. When it returns `false`, the game gets the key as usual |
| `edge` | `function(list):Boolean`, needed for lists that jump from the last entry to the first. It returns `true` when the selection is at the edge where the player should get into the group. Use `Focus.atTop` or `Focus.atBottom` |

- `join` works with every list that has a `selectedIndex`. The map has a free cursor instead. Call `enter` and `leave` yourself
  there.
- Some lists jump from the last entry to the first (the journal's quests, the skill slots up and down). They need `edge`,
  as in `Focus.join(socketsList, Input.UP, f, {edge: Focus.atTop})`.
- The skill tree on the left of the skills tab is not a list of this kind: its selection follows the angle of the stick.
  Call `enter` yourself there.
- A menu is made of modules, and one of them has the focus. Only a list in that module leads into the group.
- The direction that leads into the group never leaves it, even if `leaveAt` allows it.
- A key that is held down stops at the edge; the next press goes on.
- When another mod takes the key at the same edge, the group is not entered.

### `uixl.KeyHints`: button hints

Since UIXL 1.2.0. Shows your own button hints at the bottom of the screen, in addition to the menu's or instead of them. For
example while your buttons have the focus:

```actionscript
import uixl.KeyHints;

var hide:Function = KeyHints.show(panel, [
    {nav: Input.PRESS, text: Text.loc("mymod_load")},
    {nav: Input.PRESS, text: Text.loc("mymod_save"), holdMs: save.holdMs},
    {nav: Input.BACK, text: Text.loc("panel_mainmenu_back")}
]);
```

`show(d, hints)` adds your hints to the menu's. If both have a hint for the same key, only yours is shown.
`show(d, hints, true)` shows only your hints, for example while the player is typing.
Both return a function that takes your hints away again. This also happens when `d` leaves the stage.

| Field of a hint | Meaning |
|---|---|
| `text` | what the key does, in the player's language. Without a text, your hint shows nothing and only removes the menu's hint for this key |
| `nav` | `Input.PRESS` for A and Enter or `Input.BACK` for B and Escape |
| `pad`, `key` | for every other key: the game's name of the gamepad button, such as `gamepad_X`, and the key code of the keyboard. If you leave one out, the hint is not shown on that device |
| `holdMs` | for a key that has to be held: how long in milliseconds, best the `holdMs` of your `Control` (`save` in the example). As in the game, the hint begins with the word for holding, and on the gamepad a circle around the button fills while it is held |

- The hints only inform the player. Your mod reacts to the keys itself, with `Focus` for example.
- The menu neither shows nor acts on its own hints for your keys, even if one of them is for holding the key.
- `Focus` removes the menu's hints for its keys by itself. You only add the ones you want to show.
- If other hints of mods are already shown, new ones are added to them or, with `true`, replace them too.
- It works in menus that have the bar with the hints at the bottom, not in the main menu or on the HUD.
- Since UIXL 1.2.1 it also works in popups with hints of their own: `popup_item_selection`, `popup_loot`, `popup_message`
  and `popup_overlay`. `popup_tutorial` has none, there nothing happens. `uixl-cli compile` does not notice that your mod
  needs this, so name UIXL 1.2.1 as a requirement.
- In `popup_item_selection` the two hints beside the title, for changing the category, always stay.
- A popup may also react to a key without its hint, for example its list to E or A. `Focus` and `Input.capture` keep the
  keys from it.

### `uixl.TextEntry`: typing a text

Lets the player type a line into a text field of yours, in a menu or, since UIXL 1.2.1, in a popup:

```actionscript
import uixl.TextEntry;

TextEntry.start(label, {max: 30, onDone: function(text:String, ok:Boolean):void {
    if (ok) rename(text);
}});
```

| Member, all since UIXL 1.1.0 | What it does |
|---|---|
| `TextEntry.start(field, options)` | begins and returns the entry or `null` if the field is not on the stage |
| `TextEntry.current` | the entry that runs now or `null`. Only one runs at a time. Another `start` accepts the text of the one before |
| `end(ok)` | ends the entry: `true` accepts the text, `false` restores the old one. Default: `true` |
| `type(text)` | types a text as if the player did |
| `field`, `text` | the text field and the text as it is now |
| `caret`, `anchor` | where the caret is and the other end of the selection. Both are the same without a selection |

| Option | Meaning | Default |
|---|---|---|
| `text` | the text at the start | what the field shows |
| `max` | the most characters | 100 |
| `allow` | `function(c:String):Boolean`, called for every character typed or pasted. `false` leaves it out | everything |
| `title` | the heading of the on-screen keyboard | |
| `onChange` | `function(text)`, after every change | |
| `onDone` | `function(text, ok)`, once at the end. `ok` is `false` when the old text was restored | |
| `onKey` | `function(i)`, for presses that the entry does not use itself: all other gamepad buttons, and up and down on the keyboard, unless an input method needs them for an unfinished word. `i` is what `Input.read` returns, with `nav` also set for the D-pad. Since UIXL 1.2.0 | |
| `color` | the color of the caret | the text's |
| `selection` | the color behind selected text | |
| `list` | the look of an input method's word list (below), an object with any of `fill`, `line` (frame and lines), `text`, `digit`, `mark` (the marked word) and `fillAlpha`. Since UIXL 1.2.0 | the game's look; `mark`: the color of `selection` |

- The field keeps its look. It must have one line. A text wider than the field scrolls with the caret.
- Typing follows the player's keyboard layout, with umlauts, AltGr, dead keys and Caps Lock.
- The usual keys work: Shift with the arrows, Home and End to select, Ctrl+A, C, X and V as well as Ctrl with the arrows
  or Backspace for whole words.
- With the gamepad, the game's on-screen keyboard opens where there is one.
- Since UIXL 1.2.0, X (Square) on the gamepad deletes the character before the caret, faster and faster while it is held.
- Enter, A or a click elsewhere accepts the text. If the field is in a `Control`, clicks on the control do not count.
  Escape or B restores the old text. The game gets no keys meanwhile.
- It works in menus and popups, not on the HUD. A character only shows when the field's font has it.
- Since UIXL 1.2.0, the player can type Chinese, Japanese and Korean with the input methods of Windows. Your mod does not
  have to do anything for it:
  - The unfinished word is underlined in the field. `text` and `onChange` only get finished words.
  - The words to choose from appear in a list next to the field. The player chooses with the keys of the input method or
    with a click. The list takes its font and size from the field, follows it and stays on the screen.
  - The input method is turned on when the entry starts and when the player switches to it.
  - The game's fonts have only the common characters of the game's text language. Others show as boxes.
- The voice typing of Windows (Win+H) works too, since UIXL 1.2.0.
- Other layouts without Latin letters, such as Cyrillic or Arabic, are untested.

## For UIXL itself

These are public because UIXL or its tests need them. Do not use them in a mod: `Hooks` (all of it), `Data.receive`,
`Log.EVENT`, `Input.frame`, `Control.clock` and `Ticker.frame`.

Next: [Load order and compatibility](09-load-order-and-compatibility.md).
