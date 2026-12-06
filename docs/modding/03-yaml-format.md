# YAML format

A mod's YAML files tell UIXL which methods of which UI files it hooks, which function of the mod's code runs there,
and which textures it replaces. This page covers the layout of a file and every key. The hooks themselves are on the
next page, [Hooks](04-hooks.md).

## Files and documents

UIXL reads every `*.yaml` and `*.yml` file in the mod's `uixl` folder and its subfolders. The file names are free;
split a mod into files by topic if it grows. A file may hold several **documents**, separated by a line `---`. Each
document stands alone: its own `$code`, its own conditions.

```yaml
# document 1: always
$code: mymod.swf
swf:
  hud:
    class:
      red.game.witcher3.hud.Hud:
        configUI: !after mods.mymod.MyMod.afterHudConfig
---
# document 2: only with another mod installed
$requires: [modOtherMod]
$code: mymod.swf
swf:
  panel_inventory:
    class:
      red.game.witcher3.menus.inventory_menu.MenuInventory:
        configUI: !after mods.mymod.MyMod.afterInventoryConfig
```

## A document

```yaml
$code: mymod.swf                                       # the mod's compiled code, relative to this YAML; a list for several files
$requires: [modOtherMod]                               # optional: skip this document unless these mods are installed
$incompatible: [modOtherMenu]                          # optional: leave this mod out when one of these is installed
$if: {mod: modOtherMod}                                # optional: skip it unless the condition holds
$after: [modOtherMod]                                  # optional: this mod comes after these in the load order (wins over them)
swf:
  hud:                                                 # a UI file by name (uixl-cli list)
    class:
      red.game.witcher3.hud.Hud:                       # a class of that file (uixl-cli classes hud)
        configUI:                                      # several hooks on one method: a list
          - !before mods.mymod.MyMod.beforeConfigUI
          - !after mods.mymod.MyMod.afterConfigUI
        get hudName: !after mods.mymod.MyMod.afterHudName
    access: [red.game.witcher3.hud.HudModuleManager]   # optional: more classes for uixl.Access
    texture:                                           # optional: images of the game replaced
      Mouse_LeftBtn.png: my_mouse.png
  "*":                                                 # every UI file that defines the class
    class:
      red.game.witcher3.slots.SlotBase:
        updateData: !after mods.mymod.MyMod.afterSlotData
```

| Key | Meaning |
|---|---|
| `$code` | the `.swf` with the mod's classes; needed for hooks with a function and for `access` |
| `swf` | the UI files the document changes, by name; `"*"` for every file that defines a class |
| `class` | classes of the file, each with its keys (methods) and hooks ([Hooks](04-hooks.md)) |
| `access` | classes that `uixl.Access` should reach although no hook names them (a base class, a component) |
| `texture` | the file's textures by export or `.dds` name, each with an image next to the YAML ([Graphics and textures](07-graphics-and-textures.md)) |
| `$requires` | mod folder names; when one is missing or disabled, the document is skipped with an error |
| `$incompatible` | mod folder names; when one is installed and enabled, the mod is left out with an error that the notice in the game names |
| `$if` | a condition; when it does not hold, the document is skipped |
| `$after` | mod folder names this mod must follow in the load order |

## `$code`

The `.swf` your code was compiled into ([Getting started](01-getting-started.md#5-compile)), relative to the YAML
file. A list takes several files: `$code: [ui.swf, icons.swf]`. Documents of the same mod may share one `.swf` or
name different ones. The file must lie in the mod's own folder; a path that leads out of it (`..\..\other.swf`) is
an error. The same holds for the images of `texture`.

A document with only textures needs no `$code`.

## `swf`: files

The keys under `swf` are UI files by their short name, as `uixl-cli list` prints it: `hud`, `panel_inventory`,
`gwint_game`. The file must exist; a typo is an error with a suggestion.

`"*"` (quoted: a bare `*` means something else in YAML) stands for every UI file that defines the classes listed
under it. Use it when a class should change wherever the game uses it:

```yaml
swf:
  "*":
    class:
      red.game.witcher3.tooltips.TooltipInventory:
        populateItemData: !wrap mods.mymod.MyMod.wrapPopulate
```

A class is not the same in every file: some copies lack members the others have. Under `"*"`, a key that does not
fit a file only leaves that file out, and the report notes it in a `[*]` line. It is an error only when the key fits
none of the files.

Without `"*"`, only the named file's copy of the class is hooked. When the class is defined in other files too, the
report warns ("defined in N other file(s) too ... only hud's copy is hooked"): the hook does not run where the game
uses another copy. If that is what you want, the warning can stay; otherwise move the class under `"*"`.

## `class`: classes and keys

Under `class`, each key is a class's full name, as `uixl-cli classes <file>` prints it. Under the class, each key is
a member of the class and its value the hook:

```yaml
red.game.witcher3.hud.Hud:
  configUI: !after mods.mymod.MyMod.afterConfigUI     # a method
  get hudName: !after mods.mymod.MyMod.afterHudName   # a getter
  myNewMethod: !add mods.mymod.MyMod.myNewMethod      # a new method
```

`uixl-cli show <file> <class>` prints the key of every member. [Hooks](04-hooks.md) lists every kind of key and hook.

Several hooks of the same mod on one method go into a list. They run in the list's order:

```yaml
configUI:
  - !before mods.mymod.MyMod.beforeConfigUI
  - !after mods.mymod.MyMod.afterConfigUI
```

## Function names

A hook's value is a function of your code: `package.Class.function`, a `public static` function. Put your classes
into a package of your own, `mods.<modname>`:

```actionscript
package mods.mymod
{
    public class MyMod
    {
        public static function afterConfigUI(self:Object):void { }
    }
}
```

The packages `uixl`, `red`, `scaleform`, `flash`, `fl`, `com`, `mx` and `adobe` are locked. They hold the game's
classes and UIXL's runtime, so a mod may not define a class in them; doing so is an error. A class name must also be
unique across mods: if two mods define a class with the same full name, that is an error too.

## `access`

With `uixl.Access`, a mod reads and writes private and protected members
([Writing AS3](05-writing-as3.md#private-and-protected-members-uixlaccess)). This works for every class the mod hooks
and for their base classes in the same file. To reach the members of any other class, list it under `access`:

```yaml
swf:
  hud:
    access: [red.game.witcher3.hud.HudModuleManager]
```

`access` stands next to `class` under the file. A document with `access` needs `$code`.

## `texture`

Replaces the game's images in the file, key by key: the texture's name (from `uixl-cli textures <file>`) and the
mod's image next to the YAML. [Graphics and textures](07-graphics-and-textures.md#textures) has the details.

```yaml
swf:
  panel_meditation_clock:
    texture:
      panel-meditation-clock_ifd.dds: my_meditation.png   # the .dds name without its {...}
```

## Conditions

### `$requires`

```yaml
$requires: [modOtherMod]
```

The document is used only when every named mod is installed and enabled. If one is missing, the document is skipped
with an error that names the missing mod ("needs modX (not installed or disabled); this document is skipped"). As
with every error of a mod, the build then leaves the whole mod out, not only this document.

An error reaches the player: the report lists it, and the notice after loading a save counts it. Use `$requires`
only for a real dependency: a document that cannot work without the other mod, whose absence the player should fix.
For an optional patch, a document that only adds something when another mod happens to be installed, use
`$if: {mod: ...}`: it skips the document silently.

### `$incompatible`

```yaml
$incompatible: [modOtherMenu]
```

The mod does not work with the named mods. When one of them is installed and enabled, the build leaves this mod out
with an error ("does not work with modOtherMenu (installed and enabled), says its $incompatible; modMyMod is left
out. Remove or disable one of them"). The other mod is built as usual.

Unlike other errors, the notice after loading a save names both mods, so the player sees at once what to remove:
"UIXL: modMyMod does not work with modOtherMenu and is left out; remove or disable one of them."

Use it when both mods cannot work at the same time, for example when they change the same menu in ways that exclude
each other. When your mod only needs to behave differently with the other mod, use `$if` instead and keep it
working. Write it in one document of the mod; it applies to the whole mod either way.

### `$if`

```yaml
$if: {mod: modOtherMod}                  # installed and enabled
$if: {not: {mod: modOtherMenu}}          # not installed
$if: {any: [{mod: modA}, {mod: modB}]}   # at least one
$if: [{mod: modA}, {not: {mod: modB}}]   # a list: all must hold
```

Unlike `$requires`, a condition that does not hold is no error: the document is left out, and the report notes it
with an `[if]` line. Use it for optional patches and for alternatives: one document for the game's menu, another for
the menu of a mod that rebuilds it.

### `$after`

```yaml
$after: [modOtherMod]
```

UIXL applies this mod after the named mods, so it wins over them: its `!wrap` is outside theirs, its `!before` runs
first, and a `!replace` conflict is decided for it. It applies to the whole mod, not only to the document.

"After" here is UIXL's order of applying, the reverse of the game's list in `mods.settings`.
[Load order and compatibility](09-load-order-and-compatibility.md#the-load-order) explains both orders and how the
hooks of a chain run.

## YAML in UIXL files

UIXL reads YAML the way PyYAML's safe loader does: block and flow style, quoted and plain strings, comments, several
documents, anchors and aliases (`&name`, `*name`) and merge keys (`<<: *name`). Anchors save repetition when the same
hooks go into several files:

```yaml
$code: mymod.swf
swf:
  panel_inventory:
    class:
      red.game.witcher3.slots.SlotsListGrid: &grid
        populateData: !after mods.mymod.MyMod.afterPopulate
  panel_blacksmith:
    class:
      red.game.witcher3.slots.SlotsListGrid: *grid
```

The only tags are UIXL's own: `!before`, `!after`, `!wrap`, `!replace`, `!add`, `!set`, `!filter`. Other tags and
complex keys (`?`) are errors that name the line. A key with a colon or a quote needs quotes around it.

Next: [Hooks](04-hooks.md).
