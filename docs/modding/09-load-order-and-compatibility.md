# Load order and compatibility

UIXL exists so that UI mods can work side by side. This page explains how hooks of several mods combine, how UIXL
builds on whole-file UI mods, what the output mod needs from `mods.settings`, how it works with and without a mod
manager, what happens when two mods cannot work together, and what happens after a game update.

## The load order

When two mods change the same thing, their order decides. UIXL starts from the game's load order, so the result matches
what players expect from their mod order. UIXL reads the order. It never writes or changes it.

- Only folders whose names start with `mod` are mods. A mod manager that disables a mod by renaming it (`~modFoo`)
  disables it for UIXL too. The same goes for any other name that does not start with `mod` (`_modFoo`). A bundle
  without a `metadata.store` next to it is not read.
- Mods with a section in `mods.settings` (`Documents\The Witcher 3\mods.settings`) come first. `Enabled=0` or
  `Enabled=false` leaves out the mod.
- Among them, a lower `Priority` comes first when both mods have one; otherwise the folder names decide. A
  section without a valid `Priority` (none or a negative number) still counts as listed.
- Mods without a section follow, sorted by folder name, as the game does without `mods.settings`.

These rules come from [Smooth UI Remastered](https://github.com/exscape/SmoothUIRemastered), used with the author's
permission.

UIXL reads `mods.settings` the way the game does: only the keys spelled `Enabled` and `Priority` count; when a
section appears twice, its first values count; and the game stops reading the file at a line it cannot parse (a
header without `]` or with a space in the name, a line starting with `=` or text before the first header), so
the game ignores everything below such a line. UIXL does the same, and the report warns so that you can fix
the line.

In the game's order, the mod at the **top** of the list wins: the lowest `Priority` or the first folder name. The
game reads it first, and a file it brings hides the same file of every mod below it.

UIXL turns this list around and applies the mods from the bottom up, so the mod that wins in the game is applied
**last** and wins in UIXL too. `$after` works in this order of applying: `$after: [modX]` in a mod's YAML makes UIXL
apply the mod after modX, so it wins over modX, whatever their places in the game's list. It is the tool for a mod
that builds on another one: a patch, an addon or the outer of two wraps that share data. It changes only UIXL's
order, not the game's `mods.settings`.

The report prints the result at the top, winner first: "mods with UIXL files, chain order (winner first)". Each
`$after` has an `[after]` line.

## The output mod and `mods.settings`

The game has to read UIXL's result (`Mods\mod00000_UIXL`) instead of the files it was built from. Without
`mods.settings`, the game sorts the mods by name, case ignored:

| Place | Mod | Made by |
|---|---|---|
| 0 | `mod00000_ItemXL` | [ItemXL](https://github.com/ShiftingPixel/TW3-ItemXL), if you use it |
| 1 | `mod00000_TW3SE_Files` | TW3SE, only when you use its loose files (`tw3se\files\`) |
| 2 | `mod00000_UIXL` | UIXL |
| 3 | `mod0000_MergedFiles` | Script Merger |
| 4+ | every other mod | |

- **Script Merger** can be used as usual. It merges scripts, not UI files. UIXL does not read `mod0000_MergedFiles`.
- **TW3SE's loose files** come before UIXL's result. Do not put UI files there, because the game would read them
  instead of the hooked ones.

This order is enough when no mod is listed in `mods.settings`. But a mod that **is** listed comes before the mods that
are not. When such a mod replaces a UI file that UIXL writes and `mod00000_UIXL` is not listed before it, the game reads
that mod's file, and none of the hooks in it run. The report warns and names the mod:

```
modOtherMenu replaces gameplay\gui_new\swf\mainmenu\panel_ingamemenu.redswf and is listed in mods.settings
before mod00000_UIXL: the game reads that mod's file, not UIXL's result. ...
```

When a listed mod with the same file has no valid `Priority`, it is not known which of the two the game reads, and the
report warns as well.

UIXL does not change `mods.settings`. The fix is an entry for the output mod with a `Priority` below every other mod's
and a `Priority` for every mod listed there:

```
[mod00000_UIXL]
Enabled=1
Priority=0
```

A mod manager that writes `mods.settings` itself must give `mod00000_UIXL` the same place. At the very first start the
output mod does not exist yet, so the mod manager cannot list it. Close the game once after the first start, check the
load order and start the game again.

## With and without a mod manager

UIXL needs nothing from a mod manager. It reads what the game itself sees when it starts: the folders in
`<game>\Mods` and `Documents\The Witcher 3\mods.settings`. It writes its result into `<game>\Mods\mod00000_UIXL`.

- **Without a mod manager,** mods are folders in `<game>\Mods`, and `mods.settings` is written by hand or not at all.
  Nothing else is needed.
- **A mod manager that copies or links the mods into `<game>\Mods`** works the same way: UIXL sees the deployed
  folders.
- **A mod manager with a virtual file system** shows the game and UIXL a `Mods` folder put together from its mods. UIXL
  reads that folder like a real one. Where the files UIXL writes end up is up to the manager. They must be there again
  at the next start, or UIXL builds them again.

In every case the game has to read `mod00000_UIXL` before the mods it was built from (above). Reading through a
virtual file system can be slow. See [Changes while the game runs](10-report-and-console.md#changes-while-the-game-runs).

## Mods that hook the same method

Hooks on one method form a **chain**. The mod that wins the load order comes first: its `!wrap` is the outermost,
its `!before` runs first, its `!after` runs first after the method. Every `!before`, `!after` and `!wrap` of every mod
runs.

Two mods, A winning over B, both hooking `populateItemData`:

```
A !before
B !before
A !wrap  ─┐  calls original
B !wrap   ├─┐  calls original
          │ │  the game's method
B !wrap   ├─┘  returns
A !wrap  ─┘  returns
A !after
B !after
```

Two mods can use this on purpose. `modItemValue` works out a value for an item tooltip, and `modShowValue` shows
it. Both wrap `populateItemData`. `modItemValue` says `$after: [modShowValue]`, so its wrap is the outer one: it
computes the value, puts it into the tooltip's data and calls `original`. That runs the inner wrap of
`modShowValue`, which finds the value there.

Only one `!replace` per method can run. Two mods that replace the same method are a **conflict**, and the report
names the winner. The other mods' `!before`, `!after` and `!wrap` still run around it. Prefer `!wrap`, which
combines.

Hooks inside a method combine the same way. Two mods setting one constant to different values (`!set`) are a
conflict. The first in the load order wins.

## Mods that replace whole files

A mod that replaces a whole `.redswf` is the **base**: UIXL hooks that mod's copy, so both
work. The report names the base of every file:

```
panel_inventory  gameplay\gui_new\swf\inventory\panel_inventory.redswf  (base: modOtherInventory)
```

If that copy changed a method a hook names, the report warns: the hook acts on the mod's version of the method.

```
modMyMod: uixl\mymod.yaml: panel_inventory red.game.witcher3.menus.inventory_menu.MenuInventory.configUI: the
base of panel_inventory (modOtherInventory) changed this method; modMyMod's hook acts on that mod's version
```

Read the base's version of the method (`uixl-cli unpack` with the mods installed, then FFDec) and check that your
hook still does what you mean.

A whole-file mod may also bring members the game does not have, or lack members the game has. Write hooks that leave
quietly when something is missing ([Writing AS3](05-writing-as3.md#game-objects)), and use
[`$if`](03-yaml-format.md#if) for a document that only makes sense with or without a certain mod.

`uixl-cli where <class>` shows which files define a class and which of their copies are equal.

## Classes in several files

Each UI file has its own copy of the classes it uses. A hook under one file name changes only that file's copy. The
report warns when the class is defined in other files too:

```
modMyMod: uixl\mymod.yaml: red.game.witcher3.menus.inventory_menu.MenuInventory is defined in 36 other file(s)
too (first: panel_alchemy); only panel_inventory's copy is hooked. ...
```

That is right when only that menu matters (the inventory, not the alchemy menu that shares the class). Where the
class should change everywhere, put it under `"*"` ([YAML format](03-yaml-format.md#swf-files)).

## Mods that cannot work together

UIXL combines what it can. Where two mods still exclude each other, it says so in two ways:

- **Two `!replace` on one method** are a conflict ([above](#mods-that-hook-the-same-method)). The report names both
  mods and the winner. The notice after loading a save counts the conflicts.
- **An author who knows that their mod does not work with another one** writes
  [`$incompatible: [modOther]`](03-yaml-format.md#incompatible). When both are installed, the mod is left out, and the
  notice in the game names both mods: "UIXL: modMyMod does not work with modOther and is left out. Remove or disable one
  of them."

## mod.io

Files from mod.io load before every mod in `Mods`, so a UI file of theirs hides UIXL's. UIXL cannot hook those copies.
The report warns.

## Game updates

UIXL keeps a fingerprint of every hooked method (`uixl.fingerprints` in the output). When a patch or a new version of a
whole-file mod changes one, the report warns and names the mods whose hooks to check. A hook on a method that no longer
exists is an error. That mod is left out of the build with all its hooks (the report lists it under "left out"), the
other mods still go in.

Hooks on whole methods survive most updates. Hooks inside a method (`call`, `const`, `read`, `write`) depend on the
method's insides and break more easily ([Hooks](04-hooks.md#inside-a-method-only-when-nothing-else-will-do)).

## Script mods

A mod's WitcherScript side uses annotations and combines with other script mods without a merge. UIXL's own script
(`mod00000_UIXL\content\scripts\local\uixl.ws`) needs no merge either.

## Mods that build on other mods

- Name the other mod in [`$requires`](03-yaml-format.md#requires) when your file makes no sense without it, and use
  [`$if`](03-yaml-format.md#if) for parts that only apply when it is installed.
- If both mods hook the same method, decide which one is the outer one with [`$after`](03-yaml-format.md#after) instead
  of telling players to sort their mods.

Next: [Report and console](10-report-and-console.md).
