# File formats

UIXL reads and writes five nested formats: the bundle that holds a UI file, the `.redswf` container, the SWF inside
it, the ABC bytecode inside the SWF, and the textures next to the SWF. This page summarises each as far as UIXL uses
it; the comment at the top of each source file has the byte layout.

```
blob0.bundle                           # the archive: bundle.cpp, pack.cpp
└─ gameplay\gui_new\swf\...\x.redswf   # a CR2W resource: redswf.cpp
   ├─ CSwfResource                     # the SWF: swf.cpp
   │  ├─ tags                          # shapes, sprites, ...: graphics.cpp
   │  └─ DoABC                         # ActionScript bytecode: abc.cpp, abc_code.cpp
   └─ CSwfTexture × n                  # DXT textures: texture.cpp
```

## Bundles

The game keeps its files in `.bundle` archives (`POTATO70`): a header, a table with one entry per file (name, offset,
sizes, CRC, compression), then the data. Two table layouts occur (game 4.x/5.x and classic `wcc_lite`); the one whose
entries all fit into the file is the right one. Compression is none, zlib or LZ4 block.

UIXL writes its output as `blob0.bundle` with the files stored uncompressed (the game reads that), and
`metadata.store`, the index the game reads first. The `metadata.store` part was matched byte for byte against the
output of W3Bundle.

## `.redswf`

A CR2W resource (the game's general resource format) with one `CSwfResource` chunk (the SWF) and zero or more
`CSwfTexture` chunks:

| Offset | Content |
|---|---|
| 0 | header, 40 bytes: `CR2W`, version, flags, timestamp, build, file size, buffer size, header CRC, unknown |
| 40 | 10 table slots, 12 bytes each: offset, count, CRC32 of the table |
| 160 | the tables in use, packed in slot order: strings, names, unknown, exports (one per chunk) |
| then | the chunks, back to back, in export order |

A chunk is a 0 byte, its properties (`u16` name, `u16` type, `u32` size counting itself, value), `u16 0`, then the
class's own body. The `CSwfResource` body is `u32` length, the SWF, a trailer. The only absolute offsets are in the
exports table: replacing the SWF rewrites that table (offsets, sizes, CRCs), the two size fields of the header and the
header CRC (CRC32 of the first 160 bytes with the CRC field set to `0xDEADBEEF`). Versions 162 and 163 have the same
layout and are written as 164.

## SWF

The game's SWF files start with `CFX` (zlib compressed) or `GFX` (uncompressed), Scaleform's names for `CWS` and
`FWS`; the rest is a normal SWF: version, length, frame rectangle, rate, count, then tags. The game's files have
padding after the `End` tag, past the stated length; UIXL drops it.

A tag header is `u16 (code << 6 | length)`, with length `0x3F` meaning a `u32` length follows. The long form is kept
as read, so unchanged tags write the same bytes. `DefineSprite` (39) holds its own tag list. Unknown tags, Scaleform's
own (1000 and up) included, pass through unchanged.

UIXL writes the hooked SWF compressed again (`deflate.cpp`: LZ77 with fixed Huffman codes, a little larger than zlib's
best but simple; the game reads any valid stream).

### Scaleform's tags

| Code | Tag | Use |
|---|---|---|
| 1009 | `DefineExternalImage2` | an image that lives outside the SWF: `u16` image id, `u16` character id, `u16` format (14), `u16` width, `u16` height, export name, file name (= the texture's `linkageName`) |
| 1008 | `DefineSubImage` | a piece of an atlas: `u16` character, `u16` image id, `u16` x1, y1, x2, y2 |

## ABC

The AVM2 bytecode of a `DoABC` tag (AVM2 overview, chapter 4): version, constant pools (int, uint, double, string,
namespace, namespace set, multiname; each stored as count + 1 with an implicit entry 0), methods, metadata, instances
and classes, scripts, method bodies. Integers are variable-length `u30`/`s32`.

`abc.cpp` keeps everything, so an unchanged file writes the same bytes. One exception the format allows: a `u30`
written with more bytes than needed reads correctly and is written in its short form; the reader counts those, so the
roundtrip test can tell them apart from real differences. Metadata entries store their keys first, then their values
(as Flash writes them; the AVM2 overview says pairs).

UIXL changes the game's ABC only by adding: new methods, traits, pool entries, and renamed traits for the originals.
The runtime and every mod's code go in as `DoABC` tags of their own.

### The chain string

Each trampoline hands the runtime one string, the **chain string**. It names the hooked member and lists its hooks
in chain order:

```
<target>;<kind>|<mod>|<function>;<kind>|<mod>|<function>...
```

`kind` is `b` (before), `w` (wrap), `r` (replace), `a` (after) or `f` (filter); `function` is
`package.Class.function`. `;s` marks a chain with `stats` on. The runtime parses a chain once and keeps it.

## Textures

`CSwfTexture`: properties `width`, `height`, `compression` (`TCM_DXTAlpha` for DXT5, `TCM_DXTNoAlpha` for DXT1),
`textureGroup`, `linkageName` (the `.dds` name the SWF refers to); then the body: `u32 0`, `u32 1`, width, height,
pitch, data size, the DXT data (one mip), and a 4-byte tail.

**The DXT data is not in DDS order.** In each 8-byte half of a block (the alpha half of DXT5, the color half) the two
32-bit words are swapped: the indices come first, then the end points. `dxt_swap_order` swaps them, the same way in
both directions; `uixl-cli textures --export` writes DDS order, and every replacement is swapped into the game's
order. Tools that read the raw data as DDS see a recognisable outline (the alpha blocks partly line up) but garbled
colours.

The SWF refers to a texture with `DefineExternalImage2`; an atlas has `DefineSubImage` tags that cut pieces out of it
by position, which is why a replacement of an atlas must keep its size.

PNG reading (8-bit gray, gray + alpha, RGB, RGBA and palette, not interlaced) and DXT encoding (by the bounding box of
each 4×4 block's colors) are written in `texture.cpp`, without outside code.

## The output's own files

| File | Format |
|---|---|
| `uixl.stamp` | text: what the last build was made from (files with sizes and times, UIXL's binary, the runtime) |
| `uixl.fingerprints` | text: one line per hooked method, `<file> <class>.<key> <hash>` (`abc_code.cpp`) |
| `uixl_report.txt` | text ([Report and console](../modding/10-report-and-console.md)) |
| `content\scripts\local\uixl.ws` | WitcherScript, written by `script.cpp` |

Next: [Game behavior](05-game-behavior.md).
