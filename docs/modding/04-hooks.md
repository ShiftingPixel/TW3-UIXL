# Hooks

A hook says when a function of your mod runs: before, after, around or instead of a method of the game, or as a new
method. This page covers every kind of hook, every kind of key and the hooks inside a method.

## Kinds

| Kind | The mod's function gets | Runs |
|---|---|---|
| `!before` | `(self, args...)` | before the game's method |
| `!after` | `(self, args...)` | after it |
| `!wrap` | `(self, original, args...)` | instead of it; calls `original(args...)` itself |
| `!replace` | `(self, args...)` | instead of it; only one mod per method |
| `!add` | `(self, args...)` | a new public method of the class |

`self` is the object whose method runs. `args` are the method's arguments, in order and with their types. The
function's signature must take them, or the build reports an error ("takes N argument(s), !after passes M").
Optional arguments of the game's method may be optional in your function too.

### `!before` and `!after`

The everyday hooks. They see the arguments, can read and change the object, and cannot stop the method:

```actionscript
// !after MenuInventory.configUI: the menu is built, add our element
public static function afterConfigUI(self:Object):void
{
    if (!self.mcPlayerInventory) return;
    // ...
}
```

A `!before` may change an argument object (an array, a data object) before the game reads it; plain values
(numbers, strings) it gets as copies. An `!after` cannot see the method's result. Use `!wrap` for that.

### `!wrap`

The mod's function runs instead of the method and decides when, whether and with which arguments the game's method
runs:

```actionscript
// !wrap TooltipInventory.populateItemData(statUpdateOnly)
public static function wrapPopulate(self:Object, original:Function, statUpdateOnly:Boolean = false):void
{
    var data:Object = self.data;
    if (data) data.Description += "<br/>A line of my own";   // change the data ...
    original(statUpdateOnly);                                // ... then let the game draw it
}
```

`original` is the next function in the chain: another mod's wrap or the game's method. Call it at most once, during
the wrap; kept and called later it does nothing and returns `undefined`. Return what it returns when the method has a
result (`return original(args)`) or a value of your own.

A wrap is the strongest hook that still combines with other mods. Prefer it over `!replace`.

### `!replace`

The function stands in for the method, and the game's method does not run. Only one `!replace` per method can be active.
Two mods that replace the same method are a
[conflict](09-load-order-and-compatibility.md#mods-that-hook-the-same-method), and only the winner's runs. `!before`,
`!after` and `!wrap` of other mods still run around it.

Use it when the game's method must not run at all and a wrap that never calls `original` would mislead readers.

### `!add`

Adds a new public method to the class. Its name is the key:

```yaml
red.game.witcher3.menus.mainmenu.IngameMenu:
  mymodSetTitle: !add mods.mymod.MyMod.setTitle
```

```actionscript
public static function setTitle(self:Object, title:String):void { ... }
```

Other code calls it like any method of the class: WitcherScript through `GetMemberFlashFunction`
([WitcherScript](06-witcherscript.md#calls-into-the-menu-add)), your own code as `self.mymodSetTitle("...")`. A
member of that name in the class or its base classes is an error ("!add makes a new method, but ... has a member").
Give added methods a prefix of your own, so they do not clash with another mod's.

## Keys

The key under a class names the member. `uixl-cli show <file> <class>` prints the key of every member:

| Key | Hooks | The mod's function gets |
|---|---|---|
| `name` | a method; frame scripts (`frame1`, ...) are methods too | as in the table above |
| `get name` | a getter | `(self)`; `!wrap`: `(self, original)` |
| `set name` | a setter | `(self, value)` |
| `static name` | a static method | `(the class, args...)` |
| `constructor` | the end of the constructor, `!after` only | `(self, args...)` |
| `override name` | a method the class inherits but does not define itself | as for a method |

### Getters and setters

```yaml
get hudName: !after mods.mymod.MyMod.afterHudName
set pauseOnStateChangeIfFunc: !before mods.mymod.MyMod.beforeSetPause
```

A getter with `!wrap` can change what it returns:

```actionscript
public static function wrapTitle(self:Object, original:Function):String
{
    return original() + " (modded)";
}
```

### Static methods

`self` is the class itself. Static methods often are helpers used everywhere (`CommonUtils`), so a hook there runs
often. Keep it small.

### Constructors

`constructor: !after` runs at the end of the constructor, when the object's fields are set. Only `!after` is
possible, because there is no object yet before the constructor ran. An object made by the timeline (a clip placed in the
file) runs its constructor when its frame is reached. For those, `configUI` or another method that runs later is
usually the better place.

### `override`

A class often inherits a method without defining it: `Hud` has `toString` from `Object`. A plain key would find no
method in the class. `override toString` adds a method to the class that calls the inherited one (`super`), and then
hooks it as usual:

```yaml
override toString: !replace mods.mymod.MyMod.replaceToString
```

The hook acts only for objects of that class and its subclasses, not for every class that inherits the method.

## Inside a method (only when nothing else will do)

These keys change one place inside a method. They depend on how the method is written inside, so they are the most
fragile hooks. If a whole-file mod in the load order rewrites the method, the place may be gone (the build then
reports it) or mean something else. Prefer a hook on the whole method. Use these only when the change cannot be made
from outside the method, and never as a replacement for a few lines of `!wrap`.

| Key | Hooks | Kind | The mod's function gets |
|---|---|---|---|
| `<method> call <name>` | each call of `name` in the method | `!before`, `!after`, `!wrap`, `!replace` | `(self, target, args...)`; `!wrap`: `(self, target, original, args...)` |
| `<method> const <value>` | each place the method uses the constant (`30`, `'text'`, `true`) | `!set` | no function: `!set <new value>` of the same type |
| `<method> read <name>` | each read of the field `name` | `!filter` | `(self, target, value)`, returns the value to use |
| `<method> write <name>` | each write of the field `name` | `!filter` | `(self, target, value)`, returns the value to write |

`<method>` is any key from the table above except `override`. `self` is the object whose method runs, `target` the
object the call or field belongs to (`null` for a name read without one). Add `#n` to pick the n-th place only
(`configUI call dispatchEvent#2`). Without it every place is hooked, and the report says how many.

Examples:

```yaml
red.game.witcher3.hud.Hud:
  configUI call dispatchEvent: !before mods.mymod.MyMod.beforeDispatch
  configUI write enableHoldEmulation: !filter mods.mymod.MyMod.filterHold
  "configUI const 'OnConfigUI'": !set 'OnConfigUI2'
```

```actionscript
// !filter: gets the value about to be written, returns the value to write
public static function filterHold(self:Object, target:Object, value:*):*
{
    return value;   // unchanged; return something else to change it
}
```

Several mods may hook the same place. Their functions run in the load order. Two mods setting one constant to
different values are a conflict: the first in the load order wins. A key with a quote needs quotes around it in YAML.

## Methods that run often

Some methods run many times per frame: `validateNow`, `draw`, enter-frame handlers, a slot's `updateData` in a long
list. `uixl-cli check` and the report warn when a hook is on one of them. A hook there costs time on every call. Keep
it minimal or hook a method that runs once per change instead (`populateData` of the list rather than `draw` of each
slot). `stats=1` in `UIXL.ini` shows what the hooks of a frame cost ([Settings](10-report-and-console.md#settings)).

## Finding the right method

- Start from what you see: `uixl-cli search` with a word from the element (`Tooltip`, `QuestTracker`), then
  `uixl-cli show` the classes it finds.
- Read the method in FFDec ([Getting started](01-getting-started.md#2-find-the-method)) before you hook it: what it
  sets, what it calls, whether it runs once or on every frame.
- For a layout, `uixl-cli where-set <file> <name>` names the methods that set the element's position, size,
  visibility or alpha. Hook the last one that runs, with `!after`.
- `debug=1` in `UIXL.ini` logs every call of every hook: whether yours runs at all and how often.

Next: [Writing AS3](05-writing-as3.md).
