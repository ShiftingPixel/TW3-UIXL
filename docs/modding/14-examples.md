# Examples

Small, complete mods in the [`examples`](../../examples) folder. They are made for learning, not as finished mods
for players: each shows a part of UIXL in working code, and together they cover most of it with little overlap. Each mod has a YAML file (`uixl\`), its AS3 code (`src\`, compiled into the `.swf` next to
the YAML) and, where it talks to the game's scripts, a WitcherScript file (`content\scripts\local\`). The code is
commented for reading: start with the YAML, then the class it names.

`py examples\build_examples.py` compiles them, makes the clock's plate and the moonlight textures from your game, and
checks them together against it. Copy a mod folder into `<game>\Mods\` to try it.

| Mod | Shows | Where to find it in the game |
|---|---|---|
| [`modUIXLExampleQuickSave`](../../examples/modUIXLExampleQuickSave/uixl/quicksave.yaml) | own elements in the game's look: `Control` (click, hold), `Focus`, `Input`, `style.Game.button`, `State`, `Place.below` with a fallback; Flash and WitcherScript both ways: `Data.call` to events added with `@addMethod`, `Data.bind` for `SetFlashString`, an `!add` method called with `GetMemberFlashFunction` | pause menu: under the list, "Quick save" (a click saves, greyed out where the game does not allow it) and "Hold: quick load" (hold for a second), with a status line under them. Down at the end of the list moves into the buttons, up or B/Escape back |
| [`modUIXLExampleClock`](../../examples/modUIXLExampleClock/uixl/clock.yaml) | a text under a game element, the game's font by name (`$NormalFont`), a symbol from the mod's own `.swf` (`new ClockPlate()`), `Frame` for a fade; WitcherScript drives Flash: `@wrapMethod` on the module's `OnTick` calls a method added with `!add` | HUD: under the minimap, on a dark plate, the game time and the time of your PC, "14:05   (real 21:37)" |
| [`modUIXLExampleLootValue`](../../examples/modUIXLExampleLootValue/uixl/lootvalue.yaml) and [`modUIXLExampleGoodLoot`](../../examples/modUIXLExampleGoodLoot/uixl/goodloot.yaml) | two mods wrap the same method in every UI file (`"*"`); `$after` decides which wrap is outside, and the outer one leaves data for the inner one | item tooltips with a main stat (damage, armour): "Value: 6.4 crowns per point" under the description; with GoodLoot, a green "(good value)" from 5 crowns per point |
| [`modUIXLExampleGwentRows`](../../examples/modUIXLExampleGwentRows/uixl/gwentrows.yaml) | a hook inside the Gwent match, the game's one shared `CardManager` (`CardManager.getInstance()`), one text field per game element kept in `State` | any Gwent match: under each row's score, in brackets, the printed strength of its cards without weather, horns, bonds or morale; bright where the score differs, dimmed where not |
| [`modUIXLExampleKeys`](../../examples/modUIXLExampleKeys/uixl/keys.yaml) | the other hooks: `!before`, `!replace`, a getter, a setter, a static method, a constructor, `override`, a call and a field write inside a method (`call`, `!filter`), `access:`, `"*"`, a second document with `$requires` and `$if` | nothing to see: the TW3SE log gets one line per kind of hook, `[UIXL] [runtime] keys: ...` |
| [`modUIXLExampleMoonlight`](../../examples/modUIXLExampleMoonlight/uixl/moonlight.yaml) | textures of the game replaced, nothing else: a mod without code | meditation: the picture and the clock in a calm blue grey instead of their warm colours |

The examples fit each other: with all of them installed the report shows no conflicts and no errors. The test group
`examples` checks that ([Building and testing](../contributing/01-building-and-testing.md)).

The test cases in [`tests/cases`](../../tests/cases) are small mods as well, each for one feature or edge case.

Next: [AI tools](15-ai-tools.md).
