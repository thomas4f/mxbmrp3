# mxbmrp3_fontgen - a portable PiBoSo `.fnt` bitmap-font generator

A cross-platform, drop-in replacement for PiBoSo's Windows-only `fontgen.exe`.
It rasterizes a TrueType/OpenType font and writes the exact `.fnt` binary the
PiBoSo games (MX Bikes / GP Bikes / KRP / WRS) load - so the output works both
in-game and in this plugin's companion-window software renderer.

Build it in Visual Studio (the `mxbmrp3_fontgen` target in the generated
`build/msvc/mxbmrp3.sln`, x64) or
cross-platform with `build.sh`:

```bash
tools/fontgen/build.sh                      # builds tools/fontgen/mxbmrp3_fontgen

# Auto-normalise: drop a .ttf/.otf in and get a normalised, drop-in .fnt.
# Sizes the cell to 90px, width-normalises digits to the plugin's column, and
# centres the digit band - the whole "make it match the others" pipeline.
tools/fontgen/mxbmrp3_fontgen MyFont.ttf             # -> MyFont.fnt
tools/fontgen/mxbmrp3_fontgen MyFont.ttf out.fnt

# Config path (full control / manual tweaks):
tools/fontgen/mxbmrp3_fontgen myfont.cfg out.fnt
```

## Why not just use `fontgen.exe`?

| | `fontgen.exe` | `mxbmrp3_fontgen` |
|---|---|---|
| Platform | Windows 32-bit only (needs Wine + `wine32:i386` on Linux) | Linux / macOS / Windows, native |
| Cell size | opaque auto-fit; `scale` is an inverse *area* knob (2.0 → **smaller** cell) | you set `cell_height` in **pixels**, or omit it for auto-fit |
| Vertical placement | baked from the font, no control | `center` / `voffset` to fix off-centre fonts |
| High-range glyphs | CP1252 | correct CP1252 (bytes `0x80–0x9F` mapped to the right Unicode glyphs), plus the Turkish letters in CP1252's six unused bytes |

It reproduces `fontgen`'s packing algorithm faithfully - at a given `cell_height`
the glyph widths, atlas packing, and advance follow the same rules (`test.sh`
asserts a regenerated `RobotoMono-Regular.fnt` is structurally identical to its
baseline fixture, `testdata/RobotoMono-Regular.fontgen-baseline.fnt`).

## The vertical-centering fix

`fontgen` sizes the glyph cell to the **actual ink bounding box** of the whole
character range (topmost ascender to bottommost descender). For a font with deep
descenders relative to its caps - e.g. **Tiny5** - the cell reserves descender
room that the digits/caps don't use, so on a number plate the digits float
off-centre (~7% of the cell). `fontgen` has no way to correct this.

`mxbmrp3_fontgen` adds these knobs:

- `center = 1` - shift the baseline so the **digit band** is centred in the
  cell. Fixes the plate case automatically (Tiny5 goes from ~7% off to centred).
  The band is the union of the digit boxes, and digits only, because that is the
  measurement `LayoutMetrics::inkCenterRatio` names and `test_font_metrics.cpp`
  asserts of every shipped atlas. Averaging caps in as well agrees with it on
  regular faces and diverges badly on handwritten ones, whose digits need not
  share the cap band.
- `voffset = <px>` - manual nudge, `+` = down. Use when you want a specific shift.
- `mono_advance = <ratio>` - **width-normalise**: size the font so the average
  digit advance / cell height equals `<ratio>`, at a fixed cell. Different fonts
  otherwise render numbers at very different widths (measured digit-advance/cell
  ranged 0.43–0.69 across the shipped fonts), so a 3-digit race number overflows
  the standings number plate in some (EnterSansman) and floats tiny in others
  (FuzzyBubbles). Set `mono_advance = 0.489` (RobotoMono's value, the plugin's
  monospace column assumption) and every font's digits land the same width and
  overall size. Ink taller than the cell (some letters' ascenders/descenders) is
  cropped to the cell - digits, which have neither, are unaffected. The atlas
  auto-grows (up to 2048²) if the larger scale needs it.
- `tabular_digits = 1` - **fixed-width digits**: every digit advances the
  widest digit's width, ink centred, the way a font's `tnum` feature lays them
  out. With `mono_advance` the font is then sized by that widest digit.

## The Turkish slots

With `code_page = 1252` the six bytes CP1252 leaves unused carry Ğ ğ İ ı Ş ş
(the table is `mxbmrp3/core/font_codepage.h`, shared with the plugin's text
conversion). A font without one of them gets it composed from its plain letter
and the font's own accent mark (breve, dot above, cedilla), placed with the
font's own gap between `x` and the mark and held inside the cell; a font with
no mark gets the plain letter. A missing dotless ı is the font's `i` with
everything above the top of `x` cut off, when that `i` has a dot apart from
its stem (an LCD face's bar-shaped `i` is drawn whole). The slots are left out
of the cell's ink box, so adding them changed no other glyph of a shipped font.

## Config format

A superset of PiBoSo `fontgen`'s config - existing configs work unchanged. Keys:

```ini
[config]                                 # section header optional
name        = Roboto Mono Regular        # font name stored in the .fnt
filename    = RobotoMono-Regular.ttf     # source .ttf/.otf (path relative to cwd)
code_page   = 1252                        # 1252 (the plugin's CP1252 + Turkish slots) or anything else = Latin-1
char_start  = 32                          # first byte (0..255)
char_end    = 255                         # last byte
spacing     = 13                          # px gap between glyphs in the atlas (mip-safe; normalised default)
bitmap_x    = 512                         # atlas width
bitmap_y    = 512                         # atlas height
cell_height = 90                          # NEW: cell height in px (omit = auto-fit)
center      = 0                           # NEW: 1 = centre the digit band
voffset     = 0                           # NEW: manual vertical nudge in px (+ = down)
mono_advance = 0                          # NEW: >0 = width-normalise digit advance to this ratio
tabular_digits = 0                        # NEW: 1 = every digit advances the widest digit's width
normalize   = 0                           # NEW: 1 = apply the standard defaults below
```

## Normalisation (automatic)

`normalize = 1` (and the bare-`.ttf` invocation) applies the standard defaults to
any field you didn't set - so different fonts render at a **consistent size,
width, and vertical position** in-game:

| field | normalised default | why |
|---|---|---|
| `cell_height` | 90 | same on-screen size across fonts, and enough resolution for the largest standard text at 4K. Must be a multiple of 45 so the digit advance stays a whole pixel (`kRefCellHeight`). The shipped fonts pin a 2048x640 atlas (`regen_shipped.sh`) |
| `mono_advance` | 0.489 | RobotoMono's digit-advance/cell = the plugin's monospace column, so numbers fit the plate the same in every font |
| `center` | on | centre the digit band (fixes off-centre bakes like Tiny5) |
| `tabular_digits` | on | fixed-width digits, like a font's `tnum` feature (which display faces such as Tomorrow, Chakra Petch and Quantico lack): 0-9 all advance the widest digit's width with their ink centred, so a running clock does not jiggle and right-aligned numbers line up. `mono_advance` then sizes the font by that widest digit, so a proportional font's text comes out 4-23% smaller than it would sized by the average digit; a font whose digits are already fixed-width is unchanged |
| `spacing` | 13 | mip-safe inter-glyph gap. The games render the atlas with mipmaps; at the small sizes most HUD text is drawn (~20-40px, far below the 90px cell) the mip chain box-averages neighbouring cells together, so too small a gap makes the next glyph bleed across as a faint bar hugging the edge (the "green bar to the right of the K"). 13px keeps the neighbour out of the mip footprint; padding changes only atlas packing, not glyph widths/advances (on-screen layout is unchanged) |

Any field you set explicitly wins, so `normalize = 1` with `center = 0` (or a
custom `voffset` / `cell_height`) keeps your manual tweak. Every shipped font
is generated this way.

**`cell_height` is a quality/memory knob, NOT a performance one.** Both the
in-game and companion text renderers iterate the *destination* pixels of each
glyph and sample the atlas (`scale = size × screenH / cellH` cancels the cell
resolution), so per-frame text cost tracks the **on-screen** text size (pixel
area), not the atlas resolution. Measured on the software rasterizer across cell
48→270 at a fixed on-screen size: ~30µs/string, **flat within noise** (the small
atlas was no faster, the large one no slower); the same text at 0.012→0.030
on-screen size went 15→75µs/string (∝ area). So pick `cell_height` for crispness
when a HUD scales text *up* (and mind the atlas memory/load), never for speed -
the levers for text render cost are on-screen size and character count.

`scale` from the old format is accepted but ignored - use `cell_height` instead
(it is predictable; `fontgen`'s `scale` is not).

## Glyphs drawn as artwork, not as a font (`outlines2ttf.py`)

A number-plate digit set that exists only as vector outlines (an Illustrator
`.ai`, a PDF, or an SVG - one filled shape per glyph in a row) goes through
`outlines2ttf.py` first, which writes a `.ttf` the generator above takes as-is:

```bash
python3 -m pip install -r tools/requirements.txt          # pymupdf + fonttools, once
python3 tools/fontgen/outlines2ttf.py numbers.ai --chars 1234567890 -o NeonNumbers.ttf
tools/fontgen/mxbmrp3_fontgen NeonNumbers.ttf              # -> NeonNumbers.fnt
```

`--base <font.ttf>` borrows every character the artwork does not draw from
another font, scaled to the artwork's digit height - so a digits-only face still
renders `P1`, `#12` and `1/24`. Without it, undrawn characters are blank but
keep a digit's advance, so a stray character leaves a hole rather than closing
up. How glyphs are picked off the sheet, how the baseline and advances are
derived and why it is a separate step from the generator are in the script's
header; `test_outlines2ttf.sh` is its test.

## `.fnt` binary format

Specified once, at the top of `mxbmrp3_fontgen.cpp` - the writer, so it is the
copy that cannot drift from what is actually emitted. `tools/hud_window/README.md`
covers the reader's side: decompression, caching, and why the atlas cell height
makes the on-screen metrics exact.

## Test

`test.sh` builds the tool, regenerates `RobotoMono-Regular.fnt`, and asserts the
result is structurally identical to the baseline fixture in `testdata/` (cell height, glyph widths,
advance, atlas dimensions) and that the atlas round-trips through inflate.
