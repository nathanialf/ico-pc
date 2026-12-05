# The renderer's performance records, continued further

The renderer's performance records continued from [RENDER_PERF_2.md](RENDER_PERF_2.md) (the repo
keeps every file under 256 KiB): the shadow composites over a mask of cells.

## The shadow composites over a mask of cells

`port/render/rd_shadow_cells.c` (`rd_shadow_cells.h`), `port/shaders/shadow_cells.hlsl`
`shadow_cells_vs`, the mask by `port/shaders/blit.hlsl` `shadow_tile_mask_ps`.

**Why.** On DATE's snapshot path a shadow's three composites into SCENE are sprites over the
volumes' rectangles; on the Pixel 4 XL they cost 5 to 7 ms a picture on the lamps and hall frames
measured, a cost that follows the fragments rasterised (9.3 to 13.1 million a picture), of which 81
to 97 % fail the composite's alpha test because the level's taps read alpha 0 there. The earlier
form of this unit ([RENDER_PERF_2.md](RENDER_PERF_2.md#the-shadow-composites-over-their-live-cells))
drew each rectangle as a grid of cells whose vertex shader decided each cell by a loop of up to
48x48 texture loads of the level: exact, but 5 to 30 ms a picture slower on that phone, and its
vertex shader failed spirv_check's envelope (a run-time loop and texture reads in the vertex stage).
The hypothesis this form tests, unproven until the phone's rows say otherwise: the loss came from
the per-vertex loops (thousands of loads a vertex, a composite, and on a tile GPU the vertex work
runs for binning as well as for rendering), not from the grid itself.

**What.** The verdicts are made once a level a replay by a small pass, and the vertex shader reads
four texels of the result:

- **The mask pass.** At the first composite of a replay the unit takes, when no pass on the
  composite's target is open (SCENE's pass is never broken for it), the pass then open (the levels'
  or the DATE snapshot's) is ended and one pass per level the replay's composites read is drawn
  (`maskDraw`): an RGBA8 target of ceil(w / B) x ceil(h / B) texels by `shadow_tile_mask_ps` (the
  shadow tiles' entry, already in the start-up set's pixel shaders), texel j 1 where any level texel
  of [j B - R, j B + B - 1 + R] on each axis holds alpha above 0, every index wrapped as REPEAT on
  both axes. Wrapping both axes is a superset of a clamped composite's texels (a clamped window
  never leaves the level), so one mask a level serves every composite of it, whatever its wrap or
  its rectangle. The mask is made with `RHI_TEX_VERTEX_READ` (its barriers wait for the vertex
  stage too); the levels are made without it.
- **B and R** (`rd_shadow_cells_mask_shape`): a cell over the level's whole span covers lw / 32
  texels across and lh / 16 down, so its window is at most w = that, plus the margin each side,
  plus three for the taps' floors; B is half of w and R the rest, so B + 2 R + 1 >= w. At the PS2
  size of the levels (408x256, 204x128, 102x64) that is B 10 R 5, B 6 R 3 and B 4 R 2: masks of
  41x26, 34x22 and 26x16 texels.
- **The vertex shader.** A cell's window [a, b] on an axis (the bilinear taps of the UVs at its
  edges, one texel wider each side, clamped on a clamped axis, left unwrapped on a repeating one)
  is covered by mask texels j0 = floor((a + R) / B) and j1 = max(j0, floor((b - R) / B)) when j1 <=
  j0 + 1: j0 B - R <= a and b <= j1 B + B - 1 + R, and two neighbouring texels' reaches join. The
  cell reads the 2x2 mask texels of its two axes, four fixed loads, no loop, no size query (the
  level's size is the composite's own DrawCB `tex`); a window no two mask texels cover, one reaching
  before the mask's first texel or past its last, or a repeating one as wide as its axis is live
  unread. A dead cell's six corners are put at one point; a live cell's are the sprite's vertex at
  its corners, as before. The arithmetic is float throughout (small integers, exact), with scalar
  comparisons and selects (the envelope's shape).
- **The binding.** The twin's pipeline takes rd's tex3 layout for group 2 (t1 the level, s1 its
  sampler, t2 the DATE snapshot, as the composite's; t3 the mask, visible to the vertex stage), so
  no new layout and no fragment-shader slot.
- **The envelope.** `tools/check_spirv.py` admits this one vertex shader by a named rule
  (`VS_MASK_READ`: `OpTypeImage` and at most four `OpImageFetch`, every image in descriptor set 2,
  still no `OpLoopMerge`; [SHADERS.md](SHADERS.md#the-envelope)). The rule is a gate change for the
  owner to rule on.

**Why the bytes are the same.** A collapsed cell: every level texel its window holds lies in the
reach of the mask texels it read, all 0, so every tap of every pixel of the cell reads alpha 0, As
is 0 after MODULATE, the composite's GREATER 0 test discards and AFAIL KEEP writes nothing. The mask
keeps a superset of the exact rule's live cells (the CPU test checks it over random levels and
sprites). A live cell is drawn by the composite's own fragment entry, blend and scissor with its UV
taken from the cell's corners, which can round otherwise than the sprite's interpolation; the
start-up self-test measures that on each device (below).

**The self-test, switch and lines.** The start-up self-test is the earlier form's (the shadow tiles'
frame at SCENE's size: drawn whole, over the cells, without the composites and once by a constant
colour over the live cells, SCENE read back each time): it passes only where the composites wrote
pixels, every pixel they wrote lies in a live cell and SCENE's bytes are equal (exact) or within one
level; the words now count the levels' mask passes. `ICO_RD_SHADOW_CELLS=0|1|sabotage` (tests only;
sabotage inverts each cell's verdict and the self-test must refuse). Off in every build
(`RD_SHADOW_CELLS_DEFAULT` 0: no device has priced it). The 10 s line: "shadow cells: N composites
over their cells (D draws, C cells issued ...), M level mask passes made, K drawn as before";
`--stats`: "shadow cells on|off: N composites over cells (D draws, C cells), M mask passes (P in
the last replay with them), K as before: <reasons>".

**The bench rows.** Two rows in the shadows family, offered where the twin's and the mask's modules
are made: "the shadow composites over cells by a mask (...): on" (past the self-test's verdict, the
mask passes with it) and "(...): off" (drawn whole). Each counts `g_rdPerf.rowReplaced`, a
composite turned each, so a row that changed nothing is flagged. The loop form's rows (on, off and
16x8) are gone.

**On lavapipe** (the phone-matched setting of the replays, `--enhanced --present 3040x1440
--full-height --full-pixel --game-selftests`, `ICO_RD_SHADOW_CELLS=1` against `=0`; no timing is
quoted as a saving):

| frame | composites over cells | draws, cells issued | mask passes a picture | passes off / on | draws off / on | picture against off |
|---|---|---|---|---|---|---|
| hall 43's worst (worst-43-6148) | 3 | 15 draws, 7,680 cells | 3 | 21 / 24 | 407 / 410 | the same bytes (the PNGs compare equal) |
| the lamps' worst (worst-1-1151) | 3 | 3 draws, 1,536 cells | 3 | 23 / 26 | 184 / 187 | the same bytes |

The mask adds three passes a picture (one a level, each one draw) and nothing else: the pass and
draw counts grow by exactly that. How many of the issued cells collapse in play is not read back
(the vertex shader's verdict leaves no trace but the fragments it spares); the start-up self-test's
cover counts them on its own frame: 702 of 1,024 cells collapsed at the hall frame's SCENE size
(the loop form collapsed 752 of 1,024 there: the mask keeps a few more cells live, never fewer than
the exact rule), 442 of 512 in the unit's test at 640x448, where the loop form also had 442. The
self-test passed exact on lavapipe, with no validation-layer finding.

**Not known.** Whether this form is a gain on the Pixel 4 XL: only its bench rows can say. The mask
passes are three small passes a picture (about 1,066, 748 and 416 texels at the PS2 sizes), each
reading the level once for every texel's (B + 2 R)^2 window.
