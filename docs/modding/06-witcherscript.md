# WitcherScript

The game's menus are two halves: a WitcherScript class (`CR4IngameMenu`, `CR4InventoryMenu`, `CR4HudModuleMinimap2`,
...) that knows the game, and the ActionScript of the UI file that draws. They talk through a few channels. UIXL gives
a mod the same channels:

| Direction | Channel | In the mod's AS3 | In WitcherScript |
|---|---|---|---|
| script → Flash, data | the menu's value storage | `Data.bind(self, "key", fn)` | `m_flashValueStorage.SetFlashString("key", ...)` and the other `SetFlash*` |
| script → Flash, call | a method of the menu's class | a method added with `!add` | `GetMemberFlashFunction("name")`, `InvokeSelf...` |
| Flash → script | an event of the menu's script class | `Data.call(self, "OnMyEvent", args...)` | `event OnMyEvent(...)`, added with `@addMethod` |

## Data from WitcherScript: `Data.bind`

The game's scripts send data to a menu through its value storage, under a key:

```witcherscript
m_flashValueStorage.SetFlashString("mymod.status", "Saved");
m_flashValueStorage.SetFlashArray("mymod.entries", entries);
```

In the mod's code, bind a function to the key, usually once in the menu's `configUI`:

```actionscript
import uixl.Data;

Data.bind(self, "mymod.status", function(text:String):void { status.text = text; });
Data.bind(self, "mymod.entries", function(list:Array):void { /* ... */ });
```

The function runs whenever the script sets the key. `self` is the hooked menu or one of its components; it must be on
the menu's display list.

Do not register with the game's `GameEvent.REGISTER` and a function of your own: the game's binding expects a method
of an object. `Data.bind` makes such an object and keeps it while the menu lives. Errors in the function are
reported and do not reach the game.

Choose keys with a prefix of your own, so they do not clash with the game's keys or another mod's.

## Calls into the menu: `!add`

A method added with `!add` is a public method of the menu's class, and WitcherScript calls it like the game's own
Flash functions:

```yaml
red.game.witcher3.menus.mainmenu.IngameMenu:
  mymodSetTitle: !add mods.mymod.MyMod.setTitle
```

```actionscript
// !add IngameMenu.mymodSetTitle(title)
public static function setTitle(self:Object, title:String):void { ... }
```

```witcherscript
var f : CScriptedFlashFunction;
f = m_flashModule.GetMemberFlashFunction("mymodSetTitle");
f.InvokeSelfOneArg(FlashArgString("Hello"));
```

The function gets `(self, args...)`; its result is returned to the script. Arguments come as `FlashArgInt`,
`FlashArgNumber`, `FlashArgBool`, `FlashArgString` and the other `FlashArg*` of the game; `InvokeSelfOneArg`,
`InvokeSelfTwoArgs` and their siblings take one, two or more.

Where the script class gets its Flash object depends on the class: menus have `m_flashModule`, HUD modules call
`GetModuleFlash()`.

## Events to WitcherScript: `Data.call`

```actionscript
Data.call(self, "OnMyModSaved", "slot 1");
```

calls the event `OnMyModSaved` of the menu's script class, the way the game's menus call theirs, with the
arguments given. The mod adds the event to the class with an annotation:

```witcherscript
@addMethod(CR4IngameMenu)
event OnMyModSaved(slot : string)
{
    // ...
    return true;
}
```

An event returns `bool`. Every path must return a value; an empty `return;` does not compile, also inside an event
wrapped with `@wrapMethod`.

## A round trip

All three channels together, in a mod that puts a save button into the pause menu. When the menu opens, the button
asks the script whether saving is allowed now; the script answers through a method the mod added with `!add`. A click
asks the script to save, and the script answers with a status line through the value storage.

```yaml
red.game.witcher3.menus.mainmenu.IngameMenu:
  configUI: !after mods.mymod.MyMod.afterConfigUI
  mymodEnable: !add mods.mymod.MyMod.enable
```

```actionscript
// MyMod.as
public static function afterConfigUI(self:Object):void
{
    // ... make the Control `save` and the text field `line`; State.of(self).mymodSave = save
    save.onClick = function(c:Control):void {
        Data.call(self, "OnMyModSave");   // Flash -> script: please save
    };
    Data.bind(self, "mymod.status", function(text:String):void {
        line.text = text;                 // script -> Flash, data: the result
    });
    Data.call(self, "OnMyModReady");      // Flash -> script: may we save now?
}

// !add IngameMenu.mymodEnable(on): script -> Flash, call: the answer
public static function enable(self:Object, on:Boolean):void
{
    State.of(self).mymodSave.disabled = !on;
}
```

```witcherscript
// myMod.ws
@addMethod(CR4IngameMenu)
event OnMyModReady()
{
    var fn : CScriptedFlashFunction;
    fn = m_flashModule.GetMemberFlashFunction("mymodEnable");
    fn.InvokeSelfOneArg(FlashArgBool(!theGame.AreSavesLocked()));
    return true;
}

@addMethod(CR4IngameMenu)
event OnMyModSave()
{
    theGame.SaveGame(SGT_QuickSave, -1);
    m_flashValueStorage.SetFlashString("mymod.status", "Saved");
    return true;
}
```

## Script files

A mod's WitcherScript goes into `content\scripts\local\*.ws` of the mod folder, and the game compiles it at start like
any script mod. Use annotations, not replaced game scripts:

| Annotation | Use |
|---|---|
| `@addMethod(Class)` | a new function or event of a game class, for example the event `Data.call` sends |
| `@wrapMethod(Class)` | runs around a function of the game; call `wrappedMethod(...)` for the original |
| `@addField(Class)` | a new field of a game class |

Annotated scripts combine with other script mods without a merge. Write each side so that it does nothing when the
other one is missing, for example while the UI side is left out because of an error in the report: an event nobody
calls does no harm, and a `Data.bind` key nobody sets is never called.

A wrap on a method that runs every frame, such as a HUD module's `OnTick`, should do almost nothing on most frames:

```witcherscript
@wrapMethod(CR4HudModuleMinimap2)
function OnTick(timeDelta : float)
{
    wrappedMethod(timeDelta);
    // only when something changed: a call into Flash every frame is waste
    if (minute != mymodLastMinute) { ... }
}
```

UIXL's own script, `mod00000_UIXL\content\scripts\local\uixl.ws`, writes the runtime's messages to the TW3SE log,
blocks the menu's keys while `Input.capture` runs (it wraps `OnInputHandled` of `CR4CommonMenu`, `CR4InventoryMenu`
and `CR4MenuPopup`, and `OnHotkeyTriggered` of `CR4CommonMenu`; a mod's own wraps of them still work) and shows the
notice after loading a save. It uses a native function of `UIXL.dll`; removing UIXL means removing its output mod too.

Next: [Graphics and textures](07-graphics-and-textures.md).
