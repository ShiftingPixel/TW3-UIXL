# From whole-file UI mods

Most Witcher 3 UI mods so far replace whole `.redswf` files. The author decompiles a file with FFDec, edits the
ActionScript or the graphics, packs the file again and ships it in a bundle. UIXL keeps most of that work and changes
how it reaches the game. This page compares the two and shows how to move a mod over.

## What changes

| Whole-file mod | UIXL mod |
|---|---|
| ships the whole `.redswf`, with the game's code and graphics | ships a YAML file and a small `.swf` with only its own code and symbols |
| two mods for the same file: only one works, unless someone merges them | any number of mods hook the same file; only two `!replace` on one method conflict |
| a game update that changes the file: the mod must be rebuilt from the new file | the hooks go into the new file at the next start; the report names hooks whose methods changed |
| works on top of another mod's file only by shipping a merged copy | builds on the copy of a whole-file mod (the **base**) automatically |

The ActionScript you write stays ActionScript, and FFDec stays the tool for reading the game's code. What you learn
about a menu in a whole-file mod carries over.

## Moving a mod over

1. **List your changes** by comparing your file with the game's. FFDec can export both, and a diff of the exported
   scripts shows every changed method. Each changed method becomes one hook.
2. **Choose the kind of each hook:** Use `!after` for lines added at the end and `!before` for lines at the start. If
   arguments or the result change, use `!wrap`, which calls `original(...)` with what you choose and returns what you
   choose. For a method rewritten from scratch, use `!replace`, or better a `!wrap` if part of the old method can stay.
   A new method that WitcherScript calls needs `!add`. To change one value inside a long method, use a hook inside the
   method (`"method const 30": !set 40`), but only as the last resort
   ([inside a method](../modding/04-hooks.md#inside-a-method-only-when-nothing-else-will-do)).
3. **Move the code:** Each hook is a `public static` function that gets `self` and the method's arguments. Code that
   used `this` uses `self`; members of the game's classes are reached untyped (`self.menuListModule`), private ones
   through `uixl.Access.get(self, "_name")`. New fields of a game class go into `uixl.State.of(self).mymodField`.
4. **Move the graphics:** A new element drawn in Animate becomes a symbol in your mod's `.swf` or is drawn in code
   with `uixl.Pixel`. A changed image of the game becomes a `texture:` entry with a PNG or DDS
   ([Graphics and textures](../modding/07-graphics-and-textures.md)). Changes to the timelines of the game's existing
   sprites cannot be moved. Redo them in code where possible.
5. **Check and test** the result with `uixl-cli compile` and `uixl-cli check`, then in the game with and without the
   other UI mods your players use.

Once moved, the mod works on top of other UI mods, including whole-file ones that stay as they are.

## Building on a whole-file mod

A UIXL mod can extend a whole-file mod without touching it: UIXL hooks the copy that wins the load order. If your mod
needs members only that mod has, write a document with `$if: {mod: modTheirMod}` for it and another without, or check
the members at run time and leave quietly when they are missing.

## Credits and licences

Code you take from another mod keeps its licence. Do not ship the game's decompiled code in a mod. A UIXL mod has
no need for it.

Next: [Scaleform for Flash developers](02-scaleform-for-flash-developers.md).
