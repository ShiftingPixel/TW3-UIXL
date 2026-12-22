# Report and console

UIXL tells you what it did in three places: the report after each build, the TW3SE log and the TW3SE console. This
page explains each of them, the settings for finding problems and what to do after a crash.

## The report

Every build writes `<game>\Mods\mod00000_UIXL\uixl_report.txt`. From top to bottom:

```
UIXL 1.2.0 (runtime 3) build 2026-12-22 12:00:00  (2.56s: stamp 0.01  mods 0.00  index 0.34 ...)
TW3SE 1.4.8 (interface 31), game build 6b070671

mods with UIXL files, chain order (winner first): modMyMod, modItemValue, modShowValue
[after] modItemValue after modShowValue

files written: 55
  panel_inventory  gameplay\gui_new\swf\inventory\panel_inventory.redswf  (base: modOtherInventory)
    red.game.witcher3.tooltips.TooltipInventory.populateItemData
      modItemValue  !wrap  mods.itemvalue.ItemValue.wrapPopulate
      modShowValue  !wrap  mods.showvalue.ShowValue.wrapPopulate
  ...

CONFLICTS: 0

ERRORS: 0

WARNINGS: 2
  ...
```

| Part | Content |
|---|---|
| first lines | UIXL, runtime, TW3SE and game versions, the time of the build and of each step |
| chain order | the mods with UIXL files in the order their hooks run (winner first); an `[after]` line for each `$after` and an `[if]` line for each document that was left out because its `$if` did not hold |
| files written | every UI file UIXL wrote, with its base (the game or the mod whose copy was hooked), each hooked member and its hooks in chain order; textures and `access` classes too |
| `CONFLICTS` | two mods replace the same method or set one constant to different values. The winner is named |
| `ERRORS` | something could not be done; the mod is left out with all its hooks, the other mods are built |
| `WARNINGS` | probably a mistake or worth a look |

### Errors

Typical errors and what they mean:

| Error | Cause |
|---|---|
| `has no class ...`, `no such member ...` | a name or key is wrong (`get name`, `set name`, `static name`); "did you mean ...?" suggests the closest name |
| `takes N argument(s), !after passes M` | the function's signature does not match: `(self, args...)`, a wrap `(self, original, args...)` |
| `is a getter`, `is a var` ... | the key names a member of another kind |
| `!add makes a new method, but ... has a member ...` | the name of an added method is taken |
| `needs modX (not installed or disabled)` | a `$requires` does not hold; the document is skipped |
| `needs a newer UIXL (...)` | the mod was made for a newer version. Update UIXL |
| a locked package, a class two mods define | the mod's classes must live in a package of their own ([YAML format](03-yaml-format.md#function-names)) |
| YAML errors | a broken YAML file, with its line |

### Warnings

| Warning | What to do |
|---|---|
| `defined in N other file(s) too ... only X's copy is hooked` | fine if only that file matters; otherwise put the class under `"*"` |
| `the base of X (modY) changed this method` | read modY's version of the method and check that the hook still fits |
| a hooked method changed since the last build | a game update or a new version of a whole-file mod: check the named mods' hooks |
| a hook on a method that runs many times per frame | keep it minimal or hook another method ([Hooks](04-hooks.md#methods-that-run-often)) |
| a texture two mods replace | the winner is used |
| a mod listed in `mods.settings` before `mod00000_UIXL` | see [the output mod and mods.settings](09-load-order-and-compatibility.md#the-output-mod-and-modssettings) |

`uixl-cli check Mods\modMyMod` runs the same checks without the game and without writing anything.

## Notices in the game

UIXL shows these notices in the game, in English for every game language:

| Notice | When |
|---|---|
| `UIXL: <mod> does not work with <other mod> and is left out. Remove or disable one of them.` | a few seconds after a save is loaded, when a mod's [`$incompatible`](03-yaml-format.md#incompatible) names an installed mod; once per build |
| `UIXL is too old for <mod>. Please update UIXL.` | a few seconds after a save is loaded, when a mod needs a newer [runtime](08-runtime.md#versions); once per build. UIXL before 1.2.0 shows only the notice below |
| `UIXL: 1 error(s), 0 conflict(s) in the last build. Those hooks are left out. ...` | a few seconds after a save is loaded, when the last build had errors or conflicts; once per build. A mod that needs a newer UIXL counts as an error |
| `UIXL (a mod's message, see the TW3SE log): <text>` | the first message of the runtime in a game session (below), once the save is loaded |

## The TW3SE log

`<game>\bin\x64_dx12\tw3se\tw3se.log` has UIXL's lines, all starting with `[UIXL]`:

```
12:00:00.482 [UIXL] UIXL 1.2.0 (runtime 3), TW3SE 1.4.8 (interface 31), game build 6b070671
12:00:03.080 [UIXL] built: 55 files, 21 hooks, 0 conflicts, 0 errors, 3 warnings (2.56s: ...)
12:01:16.072 [UIXL] [runtime] keys: before: Hud.configUI starts; ...
```

Lines with `[runtime]` come from the runtime inside the UI files: a hook function that failed (with the mod, the
function and the error), `uixl.Log.report` of a mod and the settings below. The first of these
messages in a session is also shown as a notification in the game. The notices about the build, for example that UIXL is
too old for a mod, are separate from that and always appear ([Notices in the game](#notices-in-the-game)).

Errors of the game's script compiler are in the same log ("compiler ERROR"), which is where a mistake in a mod's
WitcherScript side shows.

## The TW3SE console

Press F2 and open the **Console** tab. A line starting with `/` is a command:

| Command | Answer |
|---|---|
| `/uixl` | summary of the last build |
| `/uixl version` | UIXL, runtime, TW3SE and game versions |
| `/uixl report` | the report's conflicts, errors and warnings |
| `/uixl rebuild` | build the output again now. The game reads it at its next start |
| `/uixl reload` | check the mods' files now, also new ones (below) |
| `/uixl live off` | stop watching for changes until the next start (`/uixl live on` turns it on again; `live=0` in `UIXL.ini` keeps it off from the start) |

Without the slash TW3SE reads the line as Lua. The game's own debug console (`~`) is a different console. UIXL's
commands are not available there.

## Changes while the game runs

UIXL watches the files in the mods' `uixl` folders while the game runs. Save one (the YAML, the mod's `.swf`, an
image), and about two seconds later UIXL has run the build's checks in the background and logged the result:
`live: checked, 0 error(s), ...` and below it each error and conflict. So a typo shows while you still have the
file open. The check reads only the UI files the changed mod hooks. With a mod that hooks many files it takes longer.

Nothing is written while the game runs, because the game has its UI files loaded and replacing them would not be safe.
The game takes the change at its next start, when UIXL builds `mod00000_UIXL` again.

The watching costs very little. It lists no folder while the game runs and only asks once a second for the size and date of
exactly the files the start's build read, in a thread of the lowest priority. A new file or a new mod is seen at the
next start or with `/uixl reload`. What counts is the CPU time a look uses, not how long it waits. While the game
loads, the thread of the lowest priority waits, and that costs the game nothing. Should three looks in a row each use
more than 50 ms of CPU time (a slow drive, a mod manager's virtual file system), the watching stops for the session
and the log says so: "live: watching off for this session, 3 looks in a row at 23 file(s) cost 62 ms of CPU time or
more. /uixl reload still builds". To keep it off from the start, set `live=0` in
[`UIXL.ini`](#settings).

## Settings

`UIXL.ini` next to `UIXL.dll`, section `[UIXL]`:

```ini
[UIXL]
debug=0
stats=0
live=1
```

| Setting | Effect |
|---|---|
| `debug=1` | the runtime reports every hook call to the log (much text; for finding out whether a hook runs at all) |
| `live=0` | no watching for changes while the game runs (above). `/uixl reload` still checks once, and `/uixl live on` starts the watching |
| `stats=1` | every frame of 40 ms or more is logged with the hooks that ran in it (calls and ms) and the rest of the frame; every 10 s a summary: frames, average and longest frame, the busiest hooks per second |

Settings are read at the game start. Leave `debug` and `stats` off for play.

## After a crash

TW3SE writes `tw3se\out\crash_report_<date>.txt` at the next start, and since TW3SE 1.4.2 the call stack is in
`tw3se.log` as well. `tools\enginemap.py` of the TW3SE SDK names the functions of an address
(`py tools\enginemap.py fn <address>`). Functions of Scaleform (`Scaleform::GFx`, `CFlashFunctionHandler`,
`CSwfResource`) in the call stack mean a UI file was at work when the game crashed: UIXL, a UI mod or the game's own
UI. Without them the crash happened outside the UI.

To narrow it down, disable UIXL mods one by one (the output is rebuilt at the next start), or remove `UIXL.dll` and
`mod00000_UIXL` together to test without UIXL.

Next: [Command-line tool](11-cli.md).
