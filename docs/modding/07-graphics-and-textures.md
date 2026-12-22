# Graphics and textures

A mod can bring graphics of its own, and it can replace the images the game's UI files use. The two work
differently. New graphics are symbols in the mod's `.swf`, the game's images are textures inside the UI file.

## Graphics of your own

### Drawn in code

Most elements of a mod need no graphics file. Lines, frames, fills and gradients are drawn with
`flash.display.Graphics` in the mod's code. UIXL's runtime helps to draw them sharp in the scaled menus (`uixl.Pixel`)
and in the game's look (`uixl.style.Game`). See [Drawing and placing](08-runtime.md#drawing-and-placing).

### Symbols in the mod's `.swf`

The mod's `.swf` may carry symbols as well: shapes, sprites (with their own timelines), texts, buttons and bitmaps. UIXL
copies them into each UI file the mod hooks, gives them new character ids and keeps the SymbolClass links. A class of
your code linked to a sprite makes that sprite:

```actionscript
package mods.mymod
{
    import flash.display.MovieClip;

    /** linked to a sprite of mymod.swf (SymbolClass) */
    public class MyIcon extends MovieClip {}
}
```

```actionscript
var icon:MyIcon = new MyIcon();
menu.addChild(icon);
```

Rules:

- Use the game's fonts by name (`$NormalFont`, `$BoldFont`, ...): a font that is only named is fine, an embedded
  font (with glyphs) is refused.
- Not taken: morph shapes, video, imports of other files' symbols, `DefineBits` JPEGs without their own tables.
- Each symbol is copied into every UI file the mod hooks. Keep large bitmaps in the documents that need them, or
  in a `.swf` of their own named only there.

### Making the `.swf`

`uixl-cli compile` makes code only. To bring symbols:

- Make them with any SWF tool (Adobe Animate, the AIR SDK with `[Embed]`, a script that writes SWF tags), then put
  the compiled code into the same `.swf` as a DoABC tag next to the symbols, with a SymbolClass entry for each linked
  class.
- Or compile everything with the AIR SDK (`mxmlc`), symbols and code in one step.

A symbol needs little: a shape, a sprite that places it and a SymbolClass entry with the class name. A short script
can write these tags next to the DoABC tag that `uixl-cli compile` made.

## Textures

The game's UI images are textures inside the `.redswf`, next to the SWF, in the format DXT1 (no alpha) or DXT5 (with
alpha). Most of them are **atlases**: one image holds many icons, and the SWF cuts out each icon by its position. A mod
replaces a texture with the key `texture` under the file. The image lies next to the YAML. A mod with
only textures needs no `$code`.

```yaml
swf:
  hud:
    texture:
      Mouse_LeftBtn.png: my_hud_atlas.png   # the export name or the .dds name from uixl-cli textures
```

### Finding the texture

```powershell
uixl-cli textures panel_meditation_clock
```

```
gameplay\gui_new\swf\meditation\panel_meditation_clock.redswf (from game): 5 textures
  panel-meditation-clock{0d2d314e}_i1.dds   1012 x 400   DXT5  ICO_Switch_Share.png (atlas, 32 pieces)
  panel-meditation-clock{0d2d314e}_i11.dds  1016 x 1008  DXT5   (atlas, 113 pieces)
  panel-meditation-clock{0d2d314e}_ifd.dds  1196 x 964   DXT5   (atlas, 1 pieces)
  ...
```

Each line is one texture: its `.dds` name, size, format and the image names the SWF gives it. Either name works as the
key in the YAML. Leave out the `{...}` of the `.dds` name (`panel-meditation-clock_ifd.dds`): the game's export adds it,
and it changes when a patch changes the file. UIXL compares names without it. "atlas" means that the SWF cuts pieces out
of the texture. "1 pieces" is a single picture.

To see which texture holds what, export them and open the `.dds` files in an image tool:

```powershell
uixl-cli textures panel_meditation_clock --export textures
```

The export is a normal DDS that tools such as GIMP, Paint.NET or `texconv` read.

### The replacement

- A **PNG** (8-bit, not interlaced, any colour type) is encoded by UIXL into the texture's format.
- A **DDS** (DXT1 or DXT5, the same format as the texture) is taken as it is. Its first mip is used.
- An atlas has to keep its size, because its pieces are cut out by position. Draw over the exported image and keep the layout. A
  single picture may change its size.
- Two mods replacing the same texture: the one that wins the load order is used, with a warning in the report.

### New images

New images need no texture. Put them into the mod's `.swf` as bitmaps or shapes (above). Replace textures only to
change what the game itself shows.

Next: [The runtime](08-runtime.md).
