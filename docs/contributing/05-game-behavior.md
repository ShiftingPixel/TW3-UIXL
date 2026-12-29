# Game behavior

UIXL relies on how the game loads and plays its UI files. Where that is not documented, it was tested in the game.
This page lists what was confirmed and what the code does because of it. When you change one of these areas, test it
in the game again. Passing tests (`tests\run_all.py`) are not enough, because they cannot show what the game does
with a file.

## Loading

| Behavior | Consequence in the code |
|---|---|
| TW3SE runs plugins on the main thread before the engine starts up and reads mods | the build at plugin load is in time for the same game start |
| The game reads a UI file from the first bundle in the load order that has it: folders named `mod*` with a `metadata.store`; mods with a `mods.settings` section first (lower `Priority` first when both have a valid one, else by name), then the others by name, then the game. `mods.settings` is read as `modlist.cpp` describes (Enabled=false, first value of a repeated section, a bad line where the game stops reading: the rest is ignored and the report warns) | `modlist.cpp` orders the mods the same way and `browse.cpp` finds the base from it. The output is named `mod00000_UIXL` so that it sorts first. The build warns when a listed mod would win over it |
| Files from mod.io load before every mod in `Mods` | UIXL cannot hook those copies. The report warns |
| An uncompressed SWF in a `.redswf` and a bundle with uncompressed entries are read | the output's bundle stores files uncompressed. The SWF is compressed again only to keep files small |
| Loose files written into the game folder while it runs were packed by TW3SE into a mod of its own, which then won over UIXL's output | nothing is written while the game runs; changes wait for the next start |
| Under a mod manager's virtual file system, `GetPrivateProfileIntW` did not see `UIXL.ini` | the settings file is read as a normal file |

## Hooks

| Behavior | Consequence |
|---|---|
| Every kind of hook was confirmed in the game: before, after, wrap, replace, add, getter, setter, static, constructor, override, hooks inside a method | the trampolines and the runtime are built as described in [Architecture](02-architecture.md) |
| Private methods can be hooked | no restriction on a member's visibility |
| WitcherScript can call a method added with `!add` through `GetMemberFlashFunction`, and a mod's `Data.call` reaches an event added with `@addMethod` | the two directions of [WitcherScript](../modding/06-witcherscript.md) |
| A Gwent card effect of a mod's own, numbered from 1000 after the game's effects, passes through the game's code harmlessly | mods may extend the game's number ranges where the code only compares |

## Scaleform

| Behavior | Consequence |
|---|---|
| A missing member reads as `undefined` and does not throw (Ruffle throws) | `Access` treats `undefined` as "try the base class". The logic tests in Ruffle cannot rely on it |
| `Proxy` is not supported | `Access` uses generated accessors |
| `trace` reaches no log | `uixl.Log` sends messages to WitcherScript as an event, which writes them to the TW3SE log |
| An event only reaches WitcherScript from an object on the screen | `Log` replaces a sender off the screen with the last one of the same file that was on it |
| `hasOwnProperty` has been seen to miss declared fields of the game's classes | examples read fields directly |
| A new `TextField` without a game font draws blocks. `getTextFormat` of an empty game field gives no font | `style.Game.textLike` takes the field's `defaultTextFormat` and can set a font by name |
| A `scale9Grid` applies only to the clip that is scaled itself, not to a child; one set at run time works | documented for mods. Layout fixes pass the scale to the child that has the grid |
| Shapes of the timeline are not `flash.display.Shape` objects | `Place.bounds` counts leaves of any kind |
| A module that fades in has alpha 0 when it is laid out | `Place` has `fading`; layout checks use `visible` |
| The menus are scaled to the resolution; a unit is rarely a whole pixel | `uixl.Pixel` |
| `[[key]]` in a text field is replaced when it is drawn; `textWidth` stays that of the key, `text` gives the translation | `Text.loc` reads it back from a field |
| The game's window is an ANSI window: its `WM_CHAR` has no characters outside the system's code page. Flash has no clipboard | `typing.cpp` asks the keyboard layout and reads the clipboard |
| The game does nothing for input methods (Chinese, Japanese, Korean), and its input context starts closed: after a switch to one, it types Latin letters until it is turned on. Input methods that are on take the keys, also from raw input. Windows draws the unfinished word in the window's corner. The fonts only have the characters of the game's text language | `typing.cpp` turns them on at the start of an entry and after a switch, it takes their messages and text, `uixl.TextEntry` draws them |
| A menu's lists get a key at the stage with priority 0, the menu itself with -10 (next module, close). Only the module with `focused` 1 acts. The lists of the others keep their `selectedIndex` | `Focus.join` looks in between, with -9 |
| The stage is 1920 units wide on 16:9 and 16:10, whatever the resolution (1920 × 1200 on a 2560 × 1600 screen) | `uixl.Pixel` gets the resolution from WitcherScript |

## Input (CLIK)

| Behavior | Consequence |
|---|---|
| Input goes input delegate → focus handler → focused component → stage. Without a focused component the stage is the target and a capture listener sees nothing | `Input.listen` uses a capture listener plus one in the target phase that acts only at the target |
| The inventory listens on the stage at priority 0, `CoreMenu.handleInputNavigate` at -10 | `Input` listens at 1000, before both |
| A menu's frame (`panel_common`) is a UI file of its own with its own input delegate and stage: it gets every key, and on a key's release its input hints call `OnInputHandled` in WitcherScript (Space typed into a name equipped the selected item; consuming on the inventory's delegate did not stop it) | `Input.capture` sends `OnUixlCapture`. `uixl.ws` makes `OnInputHandled` and the frame's hotkeys do nothing meanwhile |
| The glossary's menus are in a second frame (`panel_glossary_main`), also with its own delegate: LT and RT change the tab, B and Escape (one navigation code, `escape-gamepad_B`) close it on the press, before any script is asked | the build hooks it with `uixl.Input.frame` when a mod takes keys |
| The game's `InputManager` repeats a held key by a timer until it sees the release. A capture takes the release, so a key held since before it would repeat forever | `Input.capture` and `Input.frame` call `InputManager.reset()`, which forgets the held keys |
| The bar with the button hints (`ModuleInputFeedback` in `panel_common`) calls `OnInputHandled` when the key of a shown hint is let go. Its list comes from `CR4CommonMenu.UpdateInputFeedback` | `uixl.ws` changes the list for `KeyHints` and lets `OnInputHandled` ignore the keys of a mod's hints |
| The menus' hints for one gamepad button may name different keyboard keys (A: Space, E or Enter), and `OnInputHandled` passes both | `uixl.ws` compares the gamepad button, and the key only for hints without a button |
| The popups with button hints have a `ModuleInputFeedback` in their own file, under different names (`mcInputFeedback`, in `popup_overlay` `mcInpuFeedback`). It has two lists, one set as a whole and one filled hint by hint, and acts on B and Escape even without a hint, as action 0 | the build hooks `prepareButtonsList` and `activateButton` there, and `KeyHints` finds the bar by its class |
| A popup replaces the menu's list of button hints in the common menu, and only the game's popup for amounts restores it | `uixl.ws` lets the menu below send its list again when a popup closes |
| The right stick sends `rightStickLeft` ... when it is pushed. The sections of a list or the paperdoll take it first, then `CoreMenu` (at -10) goes to the next module for left and right | `Focus.join` takes it at -9, when nothing else has |
| Scaleform keeps an element hovered when the player goes on with the gamepad, and sends `ROLL_OVER` when an element moves under a mouse that is not moving | `Control` hovers only after the mouse has moved |
| The game gives Space the navigation code of Enter (`InputDelegate.inputToNav`) | `Input.char` gives Space as `" "`. Text entry checks it before `nav` |
| The skill slots are a ring: each slot has fixed targets (`navigationUp` ...), up from the top one is the bottom one, and the mutagens lead to each other. The skill tree on the left (`CharacterSkillsGridModule`) is no list and moves with the left stick's axis (code 1000) | `Focus.join` has `edge`. `Focus` uses the axis up while it is active |
| The game's `InputManager` tells gamepad and keyboard apart by the keys it sees. It does not see those that are taken before it, so the button hints stay with the device used before | `Input.capture` and `uixl.Focus` tell it the device of each press (`setControllerType`); the arrow key that follows a press of the D-pad does not count |
| `Keyboard.capsLock` gives nothing | `Input.capsLock` counts presses during a capture |
| `fromJoystick` is set for the left stick alone. Buttons have key codes 136 to 151, the D-pad 142 to 145 (`dpad_up` ...). The game sends a press of the D-pad twice: this code, then the arrow key, as from the keyboard. Its lists act on the arrow key only | `Input.read` takes `pad` from the codes too. `Focus` uses `dpad_...` up without a step, the arrow key moves |
| Every gamepad button has a use in the skill menu and the inventory | documented for mods: enter a mod's elements from the game's navigation |

## Textures

| Behavior | Consequence |
|---|---|
| A `.redswf` given to the running game from memory (TW3SE `FileSet`, interface 31) runs its new code, but the `CSwfTexture` images in it are missing (drawn bright green), also in a menu that was not loaded before | a changed mod takes effect at the next start; the live check only checks |
| Every UI texture is DXT1 or DXT5 with one mip | replacements are encoded the same way |
| A texture's `.dds` name carries a `{...}` of the game's export that changed with a patch (`panel_meditation_clock`: `{742eda53}`, later `{0d2d314e}`) | texture names are compared without it (`texture_key`). The docs and examples leave it out |
| An atlas is cut by position (`DefineSubImage`) | a replacement of an atlas must keep its size |

## The console

| Behavior | Consequence |
|---|---|
| TW3SE's console reads a line without `/` as Lua | UIXL's commands are `/uixl ...` |

Next: [Guidelines](06-guidelines.md).
