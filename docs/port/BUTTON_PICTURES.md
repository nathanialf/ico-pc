# Button pictures

How the port draws a pad's buttons in the menus, the hints and the game's own words. The rest of the menus is
[UI.md](UI.md)'s.

The menus draw the disc's own PlayStation button pictures. For other controllers the port carries
pictures of its own (issue 187): `port/assets/buttons/<set>/<button>.svg`, each named by the
PlayStation 2 button whose place it takes (`cross`, `circle`, `square`, `triangle`, `l1`, `r1`,
`l2`, `r2`, `l3`, `r3`, `select`), so the art follows the button's position: `nintendo/cross.svg` is the B
letter (the south button), `xbox/cross.svg` the A. Each set has the files its controller has a
picture for:

| Set (`IcoPadGlyphStyle`, config word) | Files |
|---|---|
| Xbox (`xbox`) | all eleven (L3 and R3 the LS and RS letters, Select the Xbox 360 Back) |
| Nintendo (`nintendo`) | all eleven (the same LS and RS files, Select the Minus) |
| Wii Classic Controller (`wii_classic`) | the eight and Select (the Minus), no stick buttons (L1 and R1 the pressed L and R, the same files as `stages/l_full.svg` and `r_full.svg`: that controller's L and R are analog triggers whose click at the end of the pull is the shoulder button, as the GameCube's; L2 and R2 the lower-case Zl and Zr) |
| GameCube (`gamecube`) | the faces (A south, X east, B west, Y north), R1 the Z, L2 and R2 the Nintendo L and R letters |
| Sideways Joy-Con (`joycon`) | the faces (four dots, the place's dot lit), L1 SL, R1 SR, L3 the stick button |
| Ouya (`ouya`) | the faces (O south, A east, U west, Y north); L1 .. R3 the Xbox set's LB, RB, LT, RT, LS and RS files (the same layout) |
| Dreamcast (`dreamcast`) | the faces (A south, B east, X west, Y north), L1 C, R1 Z, L2 and R2 the L and R letters (the Nintendo set's L1 and R1 files), Select D; no stick buttons |
| First Xbox (`first_xbox`) | all eleven: the Xbox faces, L1 White, R1 Black, the Xbox LT, RT, LS and RS, Select the first Xbox controller's Back |
| PSP/Vita (`psp_vita`) | L1 and R1 (the shoulder L and R) |
| Wii Remote + Nunchuk (`wii_remote`) | the faces (A south, B east, 1 west, 2 north), L1 the Nunchuk C, L2 the Nunchuk Z, Select the Minus |
| Wii Classic Controller Pro (`wii_classic_pro`) | the eight and Select (the Minus), no stick buttons: the Wii Classic Controller's files with the plain L and R on L1 and R1 (its shoulders are all digital); SDL reports both controllers alike, so this set is chosen by hand |
| Nintendo 64 (`n64`) | the eight and Select, no stick buttons: A south, C-Down east, B west, C-Left north, L1 Z, R1 R, L2 C-Up, R2 C-Right, Select L (R and L the Nintendo set's R1 and L1 files); chosen by hand (SDL has no Nintendo 64 gamepad type) |
| Xbox One / Series (`xbox_one`) | all eleven: the Xbox set's ten files, Select the View; chosen by hand (Auto shows the Xbox set for every Xbox pad) |
| Stadia (`stadia`) | the faces (A south, B east, X west, Y north: the Nintendo set's white A, B, X and Y files, `nintendo/circle.svg`, `cross.svg`, `triangle.svg` and `square.svg`), Select Options; Auto's for the Stadia controller by its ids (`18d1:9400`) |
| Amazon Luna (`luna`) | all eleven: the Xbox set's ten files, Select the action button; Auto's for the Luna controller by its ids (`1949:0419` over USB, `0171:0419` over Bluetooth, `1949:041a`) |
| Amazon Fire (`fire`) | the faces (A south: `nintendo/circle.svg`; B east blue, X west red, Y north green, the Dreamcast letters' outlines), Select Back; chosen by hand (no id of the Fire TV game controller is known to SDL) |
| PlayStation 4 / 5 (`ps4`) | Select the touchpad alone (the other ten are the disc's own); Auto's for SDL's PS4 and PS5 gamepad types while the touchpad is one of Select's controller sources in the bindings in force (`settings_pads.c` `touchpadIsSelect`; a kept `select = "back"` gets the PlayStation set, logged in the set's line); a PS3 pad keeps the PlayStation set |
| NVIDIA SHIELD (`shield`) | all eleven: the Xbox set's ten files, Select the SHIELD controller's Back (a return arrow and the word); Auto's for the SHIELD controller by its ids (`0955:7210`, `0955:7214`, `0955:b400`) |

The places follow SDL's gamepad positions for that controller, corrected by the contributor
on 12 December 2026 (issue 187: the Wii Classic Controller's pressed L and R and the Pro set, the
Dreamcast's C, Z, L, R and D, the Ouya's Xbox layout); the Select pictures (the Minus, the Xbox
Back and View) are the contributor's of 14 December 2026, the Nintendo 64 set and its layout of
17 December 2026, the Stadia, Amazon Luna, Amazon Fire and PlayStation 4 / 5 files of 18 and 19
December 2026 (the places the owner chose: the Stadia and Fire faces reuse the Nintendo white
letters, the Luna set the Xbox files), the NVIDIA SHIELD Back and the first Xbox Back of 20
December 2026 (the SHIELD set the Xbox files, as the contributor said). The sideways Joy-Con set has no Select file: it serves the right Joy-Con too,
which has no Minus. A button a set has no file for
shows what the PlayStation set shows there: the disc's picture for the eight (the PSP/Vita faces,
the GameCube's L1), the word for L3, R3 and Select; `tools/check_button_pictures_allow.txt` gives
each missing file's reason. The stick presses are
pieces 8 and 9 (`PAD_GLYPHS_L3`, `PAD_GLYPHS_R3`) and Select piece 10 (`PAD_GLYPHS_SELECT`,
`PAD_GLYPHS_PIECES` 11), after the eight
`PAD_GLYPHS_REQUIRED` ones that share `LtExtGlyph`'s numbers; the disc has no picture for them,
so the PlayStation set keeps the words, and `layout_ext.c` maps only the eight (its 8 and 9 are
the menu arrows). The three share the atlas's third row; the stick presses share one group fit
and Select has its own (`groupFit`: the Back and View are about four times as wide as tall, the
Stadia Options about six, and
in the stick presses' group they would draw the Xbox LS and RS at under half their size). `pad_glyphs_has(glyph)` says whether the set in force has a picture, and is 0
for a piece `pad_glyphs_set_absent` marks: `settings_pads.c` marks L1 and R1 while Auto shows the
Sideways Joy-Con set for a single Joy-Con whose SDL mapping has no left and right shoulder buttons
(`ICO_PAD_KIND_JOYCON_NO_SHOULDERS`, `pad_kind.c ico_pad_kind_of_sdl`: SDL 3.4.18's mapping for a
single Joy-Con without HIDAPI, which Android uses, puts SL and SR on paddles, which the game does
not read; with HIDAPI and Linux's `hid-nintendo` mapping they are the shoulders), so those places
show the disc's pictures; the change line then ends `without L1 and R1 (the Joy-Con's SL and SR
are not shoulder buttons in its mapping: the disc's pictures)`. The
prompts (`layout_ext.c`), photo mode (`photo_ui.c`) and the touch buttons (`touch_ui.c`
`drawGlyphs`: the set's art on the zones it has a piece for, the disc's picture on the others)
ask it per piece. The stick presses are
drawn on the touch screen's L3 and R3 buttons (`touch_ui.c` `artPieceOf`, the stick presses'
own group fit inside the button's circle) and in photo mode's panel, in the word's place (the
word's width, the L1 picture's height, so the panel lays out as with the word: `photo_ui.c`
`hudPiece`, `UiHudIcon.piece`); Select the same way, on the touch screen's Select key and on photo
mode's Reset line. Everywhere else L3, R3 and Select are words for every set, as the other
buttons are there: the Remap controls rows (every button's name a word) and the option notes'
sentences.
`port/assets/buttons/CREDIT.txt` credits the artist. `port/ui/pad_glyphs.c` reads, draws and caches
them; the Button pictures setting chooses the set in force (`pad_glyphs_set_style`, its Auto from
the controller pressed last, [INPUT.md](INPUT.md#devices) `ico_input_last_pad_kind`), and the glyph
rows ask for the picture they show (`pad_glyphs_texture`).

Two more pictures belong to a controller **source**, not to a set (issue 236):
`port/assets/buttons/stages/l_full.svg` and `r_full.svg`, a trigger pulled all the way (the
full-pull stage of [INPUT.md](INPUT.md) Trigger stages, the sources `lefttrigger_full` and
`righttrigger_full`), on any controller: an L or R letter with a burst over its foot. They are not
an `IcoPadGlyphStyle` and never a Button pictures choice; `PAD_GLYPHS_SRC_L_FULL` and
`PAD_GLYPHS_SRC_R_FULL` name them (`PAD_GLYPHS_SRC_NONE` none). **The override**
`pad_glyphs_set_source_override(glyph, src)` puts one in a piece's place, whatever the style in
force, PlayStation included: `pad_glyphs_texture`, `pad_glyphs_aspect`, `pad_glyphs_height`,
`pad_glyphs_fit_box` and `pad_glyphs_fit_circle` then answer for that glyph from the source
picture, with any style argument, and the fit is that picture's alone (the group's other pieces
keep the set's group fit). `pad_glyphs_draws(glyph)` is 1 when the override's picture is valid or
`pad_glyphs_has(glyph)`, so a caller that returned early on `pad_glyphs_active()` asks it instead;
`pad_glyphs_draw_key(glyph)` is `pad_glyphs_style() * 16 + glyph` without an override and
`(ICO_PAD_GLYPHS_COUNT + src) * 16 + glyph` with one, so a draw key never mixes the two;
`pad_glyphs_source_override(glyph)` reads it back. `pad_glyphs_has` is unchanged, and every caller
that draws through `pad_glyphs_texture` draws the override. `ui_settings_pads_frame` sets it once a
frame by its rule ([The setting](#the-setting)); the prompts (`layout_ext.c`) and photo mode
(`photo_ui.c`) draw it, and the touch buttons, the screen's own PS2 buttons, do not: `touch_ui.c`
clears the overrides around its art draw and puts them back after it (`artOverridesHold`,
`artOverridesBack`). The Remap page shows words and draws no picture. A source picture refused at
start is never drawn (the piece keeps its set's picture, one line the first time it is asked
for). Each source picture is measured by itself: its ink is one lettering height tall
(`pad_glyphs_height` 1).

**Embedding.** `port/ui/pad_glyphs.cmake` turns the files into C arrays at build time
(`embed_font.cmake`, `ui_pad_<set>_<button>_svg`; `_ui_pad_glyph_sets` lists the sets and each
set's `_ui_pad_glyph_set_<set>` the buttons it has a file for, the lists
`tools/check_button_pictures.py` reads; `pad_glyphs.c`'s `s_embedded` and `s_srcEmbedded` name
the same files, which the checker holds both ways: a listed file no table takes, or a table entry
no list embeds, fails;
`_ui_pad_glyph_source_pictures` lists the source pictures one entry a line as
`<dir>/<file>:<controller source>`, `stages/l_full:lefttrigger_full` and
`stages/r_full:righttrigger_full`, embedded as `ui_pad_stages_l_full_svg` and
`ui_pad_stages_r_full_svg`), part of every program that compiles `pad_glyphs.c` (`_ui_sources`,
`pad_glyphs_test`). Configure stops with a message naming the file when a listed one is
missing.

**The reader.** A file may hold exactly what the contributed files use, and anything else refuses
the piece: an `<?xml?>` line and comments; one root `<svg>` with a `viewBox` (required, each side
1 to 1000 and at most six times the other, `PG_MAX_ASPECT`: the Stadia Options is 142 x 24; `version`,
`xmlns`, `width`, `height`, `id`); `<g>` with an `id` only (no `transform`); one `<style>` with one
to six rules (`PG_MAX_RULES`) `.<class> { ... }` of `fill` (`#rgb`, `#rrggbb`, `none` or
`url(#<id>)`), `stroke` (`#rgb`, `#rrggbb` or `none`), `stroke-width`, `stroke-miterlimit`,
`paint-order`, `stroke-linecap` (`butt`, `round` or `square`) and `stroke-linejoin` (`miter`
alone); and one to eight `<path>`s
(`PG_MAX_LAYERS`: `id`, `class` naming a rule, a rule may be named by several paths and each rule
by at least one, `d`, `fill-rule` `nonzero` or `evenodd`) whose data uses `M L H V Q C Z` in their
absolute and relative forms with implicit repeats; a subpath may be left open (the Ouya's A, U and
Y are open strokes, the Amazon Fire Back's arrow open filled subpaths): its fill is closed back to
its start, as SVG fills it, and its stroke keeps its two ends with their caps. A `fill:
url(#<id>)` names the one gradient a file may have: `<defs>` (no attributes, a child of the root)
holding one `<radialGradient>` (`id`; `cx`, `cy` and `r` over 0, required) or one
`<linearGradient>` (`id`; `x2` required, its default being a percentage; `x1`, `y1`, `y2` 0 when
left out; a vector of some length: the PlayStation 4 / 5 touchpad), either with
`gradientUnits="userSpaceOnUse"`, required, and `gradientTransform` of exactly one
`matrix(a,b,c,d,e,f)` that can be inverted, optional, holding 2 to 4 `<stop>`s (`offset` a number
from 0 to 1, never below the one before; `stop-color` `#rgb` or `#rrggbb`); a linear gradient's
colour at a point is its projection on the vector, clamped to the two ends. Another element (a
`circle`), a percentage, a radial attribute on the linear gradient or the other way round, attribute,
property or path command (`opacity` among them), a `stroke-linejoin` other than `miter` (the
join the reader draws, SVG's default), `objectBoundingBox` units, a ninth path or seventh rule, a path
without a rule when there are several, a line cap other than the
three, a rule or gradient nothing uses, a `url` no gradient answers, descending or out-of-range offsets, a
transform that is not one invertible matrix, an attribute on `<defs>`, an entity, more than 8192
bytes, more than 512 path commands a path or nesting deeper than 8 refuses it, each with a named
reason; the reader's buffers are bounded by those limits and by 16384 flattened points a path.

**The ink, not the viewBox.** The contributed files do not place their letters alike: the
viewBoxes are 24 x 24 (the face letters, the Nintendo and Wii Classic L and R), 40 x 24 (LB, RB,
LT, RT, ZL, ZR) and 24 x 32 (the Wii Classic b, a, y, x), and inside them the letters have
different bearings and heights (the capitals' outlines are 19.10, 19.54 or 20.00 units tall; the
lower case sit at x height or hang a descender). Fitted by its viewBox, a Wii letter came out 3/4
the size and a two-letter piece in a square box 3/5. So each piece's **ink box** is measured once
when it is read (`pgInk`): the bounds of every polygon its raster draws (the fill, the stroke's
bands, caps and miter joins, flattened finely, of every path: the union of the layers), clipped to the
viewBox; the stroke's 4 units belong to the ink. Each piece then has a **lettering height** in its file's units (`pgRefs`, per set): a
capital or ascender letter (its outline's top within a quarter of its own height of the viewBox's
top) is its own ink height, so every capital of every set fills the same height whatever its
file's units; a short letter (the Wii Classic a, x and y: their outlines start 7.63 and 7.98 units
down) takes the lettering of the set's first capital on a viewBox of its size (the b), so it keeps
its size against it (the a and x about 0.78 and 0.76 of it, the y, ascender to descender, 1.0015).
`pad_glyphs_aspect` is the ink's width over its height, `pad_glyphs_height` its height in
lettering heights; a raster, a cell and its texel rectangle are the ink box at the lettering
height asked for.

**Drawing.** A piece is rasterised at the lettering height it is drawn at (its ink box at that
size, each side rounded up to whole texels, the box's corner at the first texel's), as a browser
draws the file: the curves flattened into segments of about
2 pixels; the fill by the file's rule; the stroke built as outlines, a band of the stroke width
along every segment and a join piece at every vertex on the outer side of the turn, a miter up to
`stroke-miterlimit` and a bevel past it (SVG's `stroke-linejoin` default; the files' limit of 100
gives miters at every corner they have); an open subpath's two ends get their cap (`butt` none,
`square` a half-width square, `round` a half disc flattened as the curves are);
`paint-order: stroke` puts the fill over the stroke;
everything clipped to the viewBox (the ink box, which is the same clip). An edge within
1/65536 pixel of vertical or horizontal is made exactly so first (`polysLevel`, `PG_FLAT_EPS`):
the rasteriser's branch for an edge crossing several pixels in one scanline fails its own check
on a slope blown up by float rounding (the RS at 36, 72 .. 192 rows), and over the other 24
pictures at every height from 1 to 400 rows it moved 10 texel bytes of 8 rasters by one step.
The tolerance is a fixed one, so a raster is asked for only at the heights checked: 1 to 256 rows,
the largest atlas (`PG_MAX_PX`; `pad_glyphs_test` rasterises the stick presses at every one of
them and the rest at the nine atlas heights). A larger height is refused (the Xbox RB's outline
tripped the rasteriser's check at 981 rows).
Both layers go through stb_truetype's own scanline rasteriser
(`font.c` `ui__raster_polys`, around `stbtt__rasterize`, the step of `stbtt_Rasterize` after its
curve flattening, so the points stay floats). That rasteriser sums each polygon's signed area over
a pixel and takes its magnitude, clamped (`k = scanline[i] + sum; fabs(k) * 255`): polygons of one
orientation unite and opposite ones cancel. So every stroke piece is given one orientation, and
an `evenodd` fill's contours are turned by how deeply each lies inside the others (even depths
one way, odd ones the other), which empties a hole inside an outline: the even-odd result for
outlines that do not cross, as the letters' holes (A, B, R, a, b) are. A `nonzero` fill keeps the
file's own orientations, which is the non-zero rule for windings of one sign.
A file of several paths is as many **layers** (`PgLayer`), each drawn as above with its rule's
paint, then composited bottom to top in straight colour (each path over the ones before, as a
browser paints them in document order). A gradient fill takes its colour at each texel's centre: the
point in user units taken back through the inverse of the gradient's matrix, `t` its distance from
(`cx`, `cy`) over `r`, clamped to 0 .. 1 (SVG's default `pad`), and the two stops around `t`
interpolated in bytes. A file of one path is layer 0 alone and is drawn with the arithmetic it
always had: `pad_glyphs_test` holds every Xbox, Nintendo and Wii Classic piece's raster at 24 and
96 rows to the hash it had before the reader took gradients and more paths (the Wii Classic L2 and
R2 to the hashes of their present files; the Wii Classic L1 and R1, the pressed L and R since
December 2026, to the full-pull pictures' texels; the Wii Classic Controller Pro's eight, the plain
L and R among them, to the hashes the Wii Classic pieces had before that).

**The texels.** RGBA8, straight colour (not premultiplied), the alpha at the GS's scale (0x80
opaque: coverage 255 is 0x80), uploaded with `rd_create_texture(..., RD_TEXA_80_80)` and drawn
through `ui__draw_tex_quads` (modulate, the texture's alpha, the blend `RD_BLEND_LERP_AS`), so a
vertex colour of 0x80 draws the art as it is. A transparent texel carries the stroke's colour (the
fill's without a stroke), so bilinear filtering at the outline brings in no other colour; in a
picture of several layers a transparent texel takes the colour of its most opaque neighbour of eight
(`bleedEdges`), so the burst's edge brings in the burst's own colour.

**The cache.** One atlas per set and lettering height holds the set's pictures, the four face
buttons on one row, the four shoulders on the next and the stick presses on a third where the set
has them (a row of buttons the set has no file for is left out, and a button it lacks has no
cell), each cell its ink rounded up to whole texels
with two transparent texels around it; a request of a `pixelH` lettering is drawn from the first of
16, 24, 32, 48, 64, 96, 128, 192 and 256 at or above it (`pad_glyphs_bucket`). Each row is as tall
as its tallest cell, and an atlas whose height would be a power of two gets one more row, so the
texture filter gives it no mip chain to average cells together (`rd_upload.c` `rd__tex_chain_levels`). The
texel rectangle a caller gets is the ink's own (its right and bottom edges are not whole texels).
A stick press (L3, R3) that does not rasterise at an atlas's height is left out of that atlas
alone: its cell is cleared, `pad_glyphs_texture` gives no texture for it there (the caller draws
its word), and the eight others stay; only one of the eight failing drops the atlas, so those
pictures fall back to the disc's.
It is made
inside `pad_glyphs_texture` the first time a set and height are asked for, on the thread that
draws the menus, as the menu font's pages are. Six atlases live at most: a full cache drops the
one drawn least recently once no frame of the last four can name it, else the nearest height of
the set stands in. An atlas of another set than the one in force goes once those four frames have
passed, at the next `pad_glyphs_texture` or `pad_glyphs_set_style`; `ui_font_forget_textures`
forgets them (rd started again) and `ui_font_shutdown` destroys them, through
`ui__set_pad_glyph_hooks`, the pair beside the menu font's. A failed upload is logged once and
not tried again for that set and height until the textures are forgotten.
The source pictures have their own atlas per height in the same cache (`PG_SRC_KEY`;
`pad_glyphs_source_atlas_cpu`): one row, the L picture's cell then the R's, two transparent texels
around each, not a power of two tall; a picture that does not rasterise is left out of it (the
override then shows the set's picture or the word). It goes once no piece is overridden and the
four frames have passed.

**The completeness gate.** A set is complete when every one of the eight required pieces it has a
file for was read, and it has at least one file (`pad_glyphs_set_complete`; PlayStation always
is: the disc's own); a button it has no file for is missing, not refused, and does not count
against it; the stick presses and Select are not needed for it (a refused one leaves the set
complete without that picture, its word shown). A set's group fit (`pad_glyphs_fit_box`,
`pad_glyphs_fit_circle`) takes only the pieces it has; a missing one has no fit (0). A set that is not complete can
never be in force: `pad_glyphs_set_style` sets PlayStation instead (one line per refused set), and
`pad_glyphs_active` checks completeness again at every call. The start-up line names each set:

```
ui: button pictures: Xbox complete, Nintendo complete, Wii Classic Controller complete without l3 r3, GameCube complete without l1 l3 r3 select, Sideways Joy-Con complete without l2 r2 r3 select, Ouya complete without select, Dreamcast complete without l3 r3, First Xbox complete, PSP/Vita complete without cross circle square triangle l2 r2 l3 r3 select, Wii Remote + Nunchuk complete without r1 r2 l3 r3, Wii Classic Controller Pro complete without l3 r3, Nintendo 64 complete without l3 r3, Xbox One / Series complete, Stadia complete without l1 r1 l2 r2 l3 r3, Amazon Luna complete, Amazon Fire complete without l1 r1 l2 r2 l3 r3, PlayStation 4 / 5 complete without cross circle square triangle l1 r1 l2 r2 l3 r3, NVIDIA SHIELD complete; PlayStation: the disc's own
```

(`without` lists the buttons the set has no file for; a refused stick press adds `(l3 refused)`),
and a refused piece has its own line before it, e.g. `ui: button pictures: xbox/cross.svg refused:
the element <circle>`, the set then `Xbox incomplete, cannot be chosen (7 of 8)` (of the eight it
has files for). A refused style:
`ui: button pictures: Xbox (1) asked for, not a complete set: PlayStation's drawn`.
The source pictures have a line of their own after it:

```
ui: button pictures: the full-pull pictures (any controller): stages/l_full read, stages/r_full read
```

a refused one its reason before it (`ui: button pictures: stages/l_full.svg refused: ...`, then
`stages/l_full refused`), and an override asking for it, once: `ui: button pictures:
stages/l_full.svg asked for but refused at start (...): the button's own picture stays`.

**The API** (`port/ui/pad_glyphs.h`): `pad_glyphs_init`, `pad_glyphs_set_complete`,
`pad_glyphs_set_style`, `pad_glyphs_style`, `pad_glyphs_active`, `pad_glyphs_has`, `pad_glyphs_style_name`,
`pad_glyphs_aspect` (the ink's width over its height), `pad_glyphs_height` (the ink's height in
lettering heights: 1 for a capital), `pad_glyphs_bucket`, `pad_glyphs_texture` (the atlas, the
ink's texel rectangle, the aspect, for a lettering height); for tests and tools, CPU only:
`pad_glyphs_raster_size`, `pad_glyphs_raster` (a piece into the caller's RGBA buffer, the atlas
cell's texels exactly), `pad_glyphs_ink_box` (the ink box in the file's units),
`pad_glyphs_piece_valid`, `pad_glyphs_piece_error`,
`pad_glyphs_test_source` (a piece read from given text instead of its file),
`pad_glyphs_atlas_cpu` (the atlas's texels, cells and ink exactly as the texture holds them; the
upload is the only part left to `ICO_RD`), `pad_glyphs__test_fail_raster` (a piece's raster taken
as failed) and `pad_glyphs_atlas_count`. Without `ICO_RD` no texture is made (`pad_glyphs_texture` returns 0).
The source pictures: `PAD_GLYPHS_SRC_*`, `pad_glyphs_set_source_override`,
`pad_glyphs_source_override`, `pad_glyphs_draws`, `pad_glyphs_draw_key`, `pad_glyphs_source_name`;
for tests and tools, CPU only, as the set pieces' entries: `pad_glyphs_source_valid`,
`pad_glyphs_source_error`, `pad_glyphs_source_ink_box`, `pad_glyphs_source_raster_size`,
`pad_glyphs_source_raster`, `pad_glyphs_source_atlas_cpu` and `pad_glyphs_test_source_picture`.

## The setting

Options > Controls > **Button pictures** (`UI_OPT_BUTTON_PICTURES`, after Vibration and Light bar and before
Hold type, on the title and the pause menu, every disc and platform; note
`UI_STR_BUTTON_PICTURES_NOTE`) holds `[input] button_pictures` (`port/game/options.h`
`ico_opt_button_pictures`: -1 Auto, else the style's number). Its logic is `port/ui/settings_pads.c`
(settings.c has its case lines only):

- `ui_settings_pads_frame` resolves the style in force and calls `pad_glyphs_set_style` with it on
  every call (cheap; it lets another set's atlases go): the chosen set, or under Auto the kind of
  the controller pressed last (Xbox, Nintendo, GameCube, Sideways Joy-Con for a single Joy-Con,
  else PlayStation; keyboard, mouse and touch give PlayStation; Wii Classic, Ouya, Dreamcast,
  First Xbox, PSP/Vita, Wii Remote + Nunchuk, Wii Classic Controller Pro, Nintendo 64 and Xbox One
  / Series only by hand). `port/ui/ui_host.c` calls it from `ui_host_vsync`, at the
  frame's quiescent point after the pump read the pads and before the next step draws the menus and
  prompts and the next present draws the photo and touch overlays, and once from `ui_host_init` for
  the first frame; so a style chosen by hand or by Auto is in force before the frame's first
  picture, in play as in Options. A change of the style or of where it came from logs `controls:
  button pictures: Xbox (Auto, the last pad used), change 2` (the first 8, then every 100th).
- Then the full-pull pictures, each of the eleven pieces (Cross, Circle, Square, Triangle, L1, R1,
  L2, R2, L3, R3, Select): the piece shows the full-pull L (R) picture (`pad_glyphs_set_source_override`) when
  all hold: Trigger stages is On (`[input] trigger_stages`), the last press came from a pad
  (`ico_input_last_press_from_pad`, [INPUT.md](INPUT.md#devices): a key, a mouse button or a touch
  ends it, a pad's press brings it back) and the first gamepad source of the piece's PS2 button
  (`ico_bindings_pad_first_source`) is `lefttrigger_full` (`righttrigger_full`); whatever the style
  in force, PlayStation included, and whatever the pad. Otherwise the override is cleared. A change
  logs `controls: button pictures: R1 shows the full-pull R picture (righttrigger_full is its first
  controller button, Trigger stages On), change 1`, and its end, with why, `controls: button
  pictures: R1 shows its own picture again, not the full-pull R picture (Trigger stages Off),
  change 2` (or `its first controller button is no full pull`, or `the keyboard, the mouse or the
  touch screen was used last`), the first `UI_PADS_FULL_LOG_FIRST` (16) changes, then every
  `UI_PADS_FULL_LOG_EVERY`-th (100). ctest `settings_stages` (over the `ICO_PAD_FAKE` fake), `ui`
  (a prompt row draws the source picture, its own draw key) and `settings_render` (the prompt line,
  photo mode's panel, the touch buttons unchanged; `settings_pad_glyphs_r_full.png`).
- A set `pad_glyphs_set_complete` refuses reads as Auto (`ui__pads_choice`; `controls: button
  pictures: Xbox is not a complete set: Auto`, once a set), and the row's stepping skips it
  (`ui__pads_step`: Auto, PlayStation, Xbox, Nintendo, Wii Classic Controller around).
- The value text is the set's name (names, not translated) or `Auto (Xbox)` with the set Auto
  picked (`ui__pads_text`); the key is written in memory at each step and saved with the page.

Not covered: button names in sentences and on the Remap page, and pictures for Start, Select, the
sticks and the d-pad.

## Where the pictures are drawn

While a set is in force (`pad_glyphs_active`), the art takes the place of the disc's picture of the
eight buttons wherever the port or the game draws one; the two menu arrows (the Options values')
stay the disc's, and with PlayStation in force nothing changes at all, except a button that shows a
full-pull picture ([The setting](#the-setting)): the callers ask `pad_glyphs_draws(glyph)`, so that
one button is drawn as the art is under any style, with its own draw key (`pad_glyphs_draw_key`).

**The menus' rows** (`port/ui/layout_ext.c`). A row shows a button when it is a port glyph row of
one (`lt_ext_add_glyph`: the prompt lines of `ui_hint.c`, the model viewer's among them, and the
Settings pages' prompts), or a game row whose texture file (`texFileNo`) and texel rectangle are
those of the running disc's source row for that button (`port/core/region_<slug>.c`, `.glyph`): so
the save prompts, Button Configuration's columns and every copy of their rectangles are found on
each disc from the disc's own tables, with no list of rows per disc. The tables are loaded from the
disc at run time, so the match is made from them at each call (`lt_ext_glyph_of_row`, eight
comparisons) and never goes stale. Such a row is a text row (`lt_ext_is_text_row`), and the
layout's text hook (`lt_ext_draw_text_row`, and `lt_ext_draw_row`'s glyph branch for a port row)
draws the art in the box `display_texture` gives the disc's sprite (`lt_ext_art_fit`;
`lt_ext_glyph_box` and every row's place stay the disc's). **The rule, everywhere a picture is
drawn:** the piece's ink box is fitted inside the button it stands on (as large as fits, its shape
kept) and centred on it, and nothing of it lies outside that button. The size follows the button,
never the text beside it. The four face pictures of a set are fitted by one scale, and the four
shoulder pictures by another (`pad_glyphs_fit_box` / `pad_glyphs_fit_circle`: the largest scale
at which every one of the four fits a button of this shape and size), so on same-sized buttons
the A is not bigger than the B. The files allow that for every set; the Wii Classic Controller's
face letters are lower case, so at one scale its a and x come out x height against its b and y.
Because the scale is set by the group's tightest piece, the others are a little under their own
largest fit: the two-letter shoulder pieces (RB is the widest, 1.7 times as wide as tall) set it
for the shoulders, so a Nintendo L or R is drawn at ZR's lettering.

| Where | The button |
|---|---|
| Menu rows: the prompts, Button Configuration's columns (game rows) | the disc picture's sprite box (`display_texture`'s; on the PAL disc 31 x 28 units for a face, 39 x 28 for a shoulder) |
| The prompt lines (port glyph rows, `ui_hint.c`: Settings, the gallery, the model viewer) | the glyph row's box (`lt_ext_glyph_box`) |
| Photo mode's panel (`photo_ui.c` `hudArt`) | the disc picture's box at the panel's size |
| The touch buttons (`touch_ui.c`) | a round button: a circle of `UI_TOUCH_ART_ROUND` (0.8) of its radius, the ink box's corners inside it; a key: a box of `UI_TOUCH_ART_KEY_W` x `UI_TOUCH_ART_KEY_H` (0.8 x 0.7) of its size; each also a pixel inside the ring or frame |

The touch margin: the ring is 0.4 of the layout unit thick; a face's radius is 5.5 units times the
editor's scale (0.7 to 3.0), so the ring is 10.4 % of the smallest face's radius and 2.4 % of the
largest's, and the 0.8 circle keeps the stroke 9.6 % to 17.6 % of the radius off the ring (keys:
7.9 % of the smallest key's height and 5.2 % of its width). As shares of the button, the
picture scales with the size setting, the editor's per-button scale and the output's resolution:
half the button, half the picture.

The colour is the sprite's as the game computed it (the fade, the half colour of a row another
item dims, the reduction), the game's blend for the label pass, and the glow passes additive in
the stretched box as the glow sprite. The 2001 builds' inset sprite box is fitted the same way. The
art is rasterised at the size it has in the row's own box at the picture's scale (the GS
frame's lines per y unit times the scene's scale, as the menu text's strips), for the label and
glow passes alike, so a glow is the same picture stretched. A game row's texture is
still transferred, as for the menu text table's rows. When no atlas can be made the row keeps the
disc's path (`lt_ext_is_text_row` asks for the texture first).

**Photo mode's panel** (`photo_ui.c`) and **the touch overlay** (`touch_ui.c`) draw on the output:
the art fitted and centred on its button there (the table above), rasterised at the size it is
shown at in output pixels.
`lt_ext_glyph_available` (a set in force or a full-pull picture, `pad_glyphs_draws`, or the disc's
texture there) decides whether the panel
shows a picture or the button's name; the touch overlay needs no sheet in its slot for the art.
Touch input itself counts as PlayStation under Auto, so the touch overlay shows another set only
when the player picked one.
