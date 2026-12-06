# The renderer's performance records, continued further

The renderer's performance records continued from [RENDER_PERF_2.md](RENDER_PERF_2.md) (the repo
keeps every file under 256 KiB): stage 40's lists 7-9 accounted, the aura's paste in floats,
per-pixel integer arithmetic accounted, and the render thread's CPU a picture (the walk and the
interpolation) accounted, with the zero cut's sprite test from a footprint table, and AURA_WORK's
clear-only pass with the fault that kept its cut off.

## Stage 40's lists 7-9, accounted

**What was measured on the phone.** The Pixel 4 XL's floor rows on stage 40's deja vu picture (an
aura object drawn; Enhanced, 3040x1440, motion blur and softening off): the picture 39.2 ms; lists
0-2 with the reduction and the present 13.6; the shadows 7.4; lists 4-6 and the fog 7.8; the crack
fill 1.8; what the step "lists 3-9 and the crack fill: + the aura" adds is about 8.6 ms, with 7
passes more, 21.4 MB more loaded and 36.2 MB more stored. The same run's traffic line names the
passes (MB loaded/stored, colour then depth): aura AURA_WORK 0.0/16.7 and 20.9/0.0, WORK0
0.2/0.2, FEED128 0.1/0.1, SCENE 0.0/16.7, FEED128 0.1/0.1, ROWBOX 0.0/2.2, FEED128 0.1/0.1;
the crack fill's own pass on SCENE before them 0.0/16.7.

**How it was counted.** `rd_replay_tool` replays the dump at the phone's setting (the tile
columns forced by their `ICO_RD_*` words, `ICO_VK_FAKE_VENDOR=0x5143`, `ICO_VK_FAKE_ADRENO=1`,
and `ICO_VK_FAKE_NO_DST=1`: the phone has no local read, so the paste reads SCENE through the
swap, as on the phone; without that word lavapipe takes another path for the aura's passes),
`--enhanced --present 3040x1440 --full-height --full-pixel --game-selftests`, under a Vulkan layer
that counts per draw the fragment shader invocations and the occlusion samples and prints each
pass's attachments with their load and store ops. The pass list matches the phone's traffic line
pass for pass (19 passes).

**The account** (lists 7 and 9 draw nothing on this picture: no glow, no list 9 command; every
pass below is list 8's; "shaded" is fragment shader invocations on lavapipe):

| pass | target, area | load / store (phone MB) | draws: entry, shaded | reads a fragment | integer texel arithmetic |
|---|---|---|---|---|---|
| crack fill (held to list 8) | SCENE (the swap) 3042x1440 | none / colour 16.7 | crack_straight_22_ps 4 353 624; crack_fill_ps 4 x 4 302-9 126 | its reach | yes (the crack fill's row, not this account's) |
| aura AURA_WORK | AURA_WORK 3042x1440, SCENE's depth | clear / colour 16.7; depth 20.9 / none | 8 VU draws (vu_np_lean_nd_ps, _a_ps, vu_early_lean_b_ps): 95 635 | 1 | no (the VU entries' own) |
| aura WORK0 | WORK0 408x128 | 0.2 / 0.2 | fx_aura_alpha_ps 45 696 | 126 (9 x 14) | weights in integers |
| aura FEED128 | FEED128 204x128 | 0.1 / 0.1 | fx_paste_ps 26 112 | 4 | yes |
| aura SCENE (the paste) | SCENE (the swap) 3042x1440 | none / colour 16.7 | fx_straight_aura_ps 4 367 206; fx_blend_ps 6 084 + 7 190 | 5 (4 FEED128, 1 SCENE) | yes: U and V, the bilinear, MODULATE, the As blend |
| aura FEED128 | FEED128 204x128 | 0.1 / 0.1 | fx_plain_ps 3 264 (rows 112-127) | 0 | no |
| aura ROWBOX | ROWBOX 204x1440 (RGBA16_UINT) | none / 2.2 | fx_aura_rows16_ps 293 760 | 16 | yes: 16 weighted taps and a division |
| aura FEED128 | FEED128 204x128 | 0.1 / 0.1 | fx_aura_sum_ps 22 848 | 13-14 | yes |

By the phone's known cost drivers:
- **Full-size fragments with integer arithmetic**: the paste, 4.37 M texels through
  fx_straight_aura_ps (the crack fill's 4.35 M is its own row). Everything else in lists 7-9 is
  under 0.3 M fragments a draw; the rows' pass reads every SCENE texel once (16 loads at each of
  its 0.29 M texels).
- **Full-size passes**: AURA_WORK's (16.7 MB stored, 20.9 MB of depth loaded) and the paste's
  (16.7 MB stored); the crack fill's pass (16.7 MB stored) is the crack fill's row.
- **Loads or stores nothing reads**: none. AURA_WORK's colour is read by the WORK0 sprite (its
  alpha), its depth load is the VU draws' Z test and is not stored; ROWBOX, WORK0 and FEED128 are
  each read by the next pass; FEED128 is read by the next picture.
- **Draws that change no pixel**: none found. Every draw of list 8 writes texels (the one with a
  single fragment shaded, vu_early_lean_b_ps, passes the early test on 1 308 samples).

On this picture the aura paste unit (`rd_aura_paste`) is on but draws the paste whole: its
`--stats` line says "0 split ..., 1 drawn whole (its source not proven alpha 0)", since the object
leaves alpha in rows all over AURA_WORK.

**A second stage 40 picture, no aura object drawn** (the opening run's deja vu capture at frame
11507; 81 draws, 19 passes, 2 copies). AURA_WORK holds only its clear, so the clear skip takes its
pass and WORK0 is drawn by fx_const_ps (45 696 shaded, alpha only); FEED128's paste (fx_paste_ps
26 112), the rows 112-127 clear (fx_plain_ps 3 264), ROWBOX (fx_aura_rows16_ps 293 760) and the
sum (fx_aura_sum_ps 22 848) are as above. The paste's source is now proven alpha 0 outside an
11-row band, so `rd_aura_paste` splits it: "1 split (1429 rows as the alpha alone, 11 band
rows)". The band is copied out of SCENE (3042x11), and the aura's SCENE pass loads and stores
SCENE with three draws: fx_sprite_ps 33 462 (the band through its copy), fx_const_ps 3 042 and
fx_const_straight_ps 4 343 976 (alpha only, colour write mask alpha). The crack fill's swap pass
before it is crack_straight_22_ps 4 353 624. No paste reaches fx_straight_aura_ps here. The phone takes the split through the band because its profile's
tile class sets `RdProfile.auraBand`; lavapipe needs `ICO_RD_AURA_PASTE=band` as well as
`ICO_VK_FAKE_NO_DST=1` to take the same path (without it lavapipe draws the paste whole, "no local
read and no band's snapshot here"). On this picture the full-size cost in list 8 is
fx_const_straight_ps's alpha-only fill: no texel read, no integer arithmetic. No load or store
that nothing reads, and no draw that changes no pixel, was found here either.

## The aura's paste in floats (retired)

`fx_aura_lean_ps` drew the inside of the aura's paste (drawn whole by fx_straight_aura_ps, 4.37 M
texels on the stage 40 picture) with the texel's arithmetic in exact floats, behind
fx_straight_aura_ps's own start-up self-test. The Pixel 4 XL priced its bench pair as no gain:
on worst-40-11867 its rows read -0.35 ms and +0.24 ms in one run, inside the run-to-run
noise. Its entry, its unit, its switch, its rows and its tests were removed
to free the fragment slot that the sheets' zero-term discard took ("The zero-term discard"
below). The paste is drawn by fx_straight_aura_ps again, as before it.

## What is left in lists 7-9 without an exact cut here

- **The rows' pass in floats** (fx_aura_rows16_ps: 16 weighted taps and an integer division at
  each of 293 760 texels). Exact in floats (the weighted sum stays under 2^24; the division by a
  reciprocal with a one-step fix-up), unbuilt: every fragment slot is taken, so it needs another
  entry retired first.
- **AURA_WORK's pass**: 16.7 MB stored and 20.9 MB of depth loaded for 95 635 fragments. The
  pass area cannot shrink it: the VU draws' coverage is known only to the GPU, and the clear
  covers the target. An exact smaller form needs a CPU bound of the aura object's draws.
- **The paste's rows outside the aura object**: where FEED128's alpha is 0 the paste writes SCENE's
  RGB unchanged and alpha 0 (`rd_aura_paste.c` draws those rows as the alpha alone when no aura
  object is drawn). With an object drawn, which rows hold alpha 0 is known only to the GPU.

## Per-pixel integer arithmetic, accounted

**Why.** On the Pixel 4 XL the one cut that gained in every scene was the reduction's integer
texel arithmetic written in exact float (`rd_reduce_float.h`). This account lists which fragment
entries bound at the phone's setting do integer arithmetic per pixel, and how many fragments each
shades.

**Method.** rd_replay_tool at the phone's setting: the fake Adreno, Enhanced at 3040x1440, Full
pixel, `ICO_VK_FAKE_NO_DST=1` (the phone has no local read) and `ICO_RD_AURA_PASTE=band` (its band
split). A Vulkan layer counts each draw's fragment shader invocations on lavapipe, for the last
replay of each frame. "Integer per pixel" means uint or int arithmetic on per-pixel data in the
entry's SPIR-V. Work on uniform words alone does not count, and neither do the loads' addresses.
Fragments are in millions. The columns are the boat (worst-42-4436), the lamps (worst-1-1151),
the hall (worst-43-6148) and stage 40 (worst-40-11867).

| entry | piece | worst-42-4436 | worst-1-1151 | worst-43-6148 | worst-40-11867 | integer per pixel |
|---|---|---|---|---|---|---|
| vu_np_pmfix_nd_ps | lists 4-6 sheets (premultiplied, FIX) | 23.18 | 0.00 | 1.29 | 13.19 | no |
| sprite_straight_date_gt_ps | shadow composites | 0.02 | 8.61 | 1.44 | 2.49 | yes: MODULATE, alpha test |
| vu_np_lean_nd_ps | lists 0-2 (and 4-6) meshes | 3.82 | 6.16 | 5.98 | 2.71 | no |
| vu_early_pmfix_s_ps | lists 4-6 sheets (premultiplied, FIX) | 6.05 | 0.10 | 0.00 | 0.00 | no |
| vu_early_lean_b_ps | lists 0-2 meshes (alpha test) | 0.00 | 4.61 | 0.02 | 0.89 | alpha byte compare |
| fx_const_straight_ps | glow constant / aura band (full size) | 4.34 | 4.41 | 4.34 | 0.00 | uniform words only |
| date_snap_ps | DATE snapshot | 1.43 | 4.38 | 4.38 | 4.38 | no |
| sprite_straight_flat_ps | fog offset (untextured sprite) | 4.38 | 4.38 | 4.38 | 0.00 | conversions only |
| reduce_float_fades_ps | reduction | 4.38 | 4.38 | 4.38 | 4.38 | no (float already) |
| blit_copy_ps | present | 4.38 | 4.38 | 4.38 | 4.38 | no |
| fx_aura_lean_ps | aura paste whole (stage 40) | 0.00 | 0.00 | 0.00 | 4.37 | no (float already) |
| fx_paste_lean_ps | glow paste (full size) | 0.00 | 4.36 | 0.00 | 0.00 | address only (products to 2^32) |
| crack_straight_22_ps | crack fill | 4.35 | 4.35 | 4.35 | 4.35 | test booleans only |
| vu_np_lean_s_ps | lists 0-2 meshes | 3.98 | 3.79 | 1.96 | 3.16 | no |
| fog_straight_ps | fog | 3.94 | 0.19 | 1.32 | 2.62 | yes: GS Z bits, table lerp, dither |
| vu_np_lean_a_ps | lists 0-2 meshes (alpha test) | 0.00 | 3.56 | 0.66 | 1.21 | alpha byte compare |
| vu_np_pm_fba_s_ps | lists 4-6 sheets (premultiplied, FBA) | 2.25 | 0.00 | 0.00 | 0.00 | FBA bit only |
| vu_np_lean_nd_fba_ps | lists 0-2 meshes (FBA) | 0.08 | 0.00 | 2.00 | 0.86 | FBA bit only |
| vu_early_lean_s_ps | lists 0-2 meshes | 0.71 | 0.35 | 0.00 | 0.00 | no |
| vu_np_lean_s_fba_ps | lists 0-2 meshes (FBA) | 0.00 | 0.00 | 0.50 | 0.00 | FBA bit only |
| shadow_count_straight5_ps | shadow count | 0.01 | 0.37 | 0.21 | 0.35 | yes (34 reads) |
| vu_np_pmfix_lod_nd_ps | lists 4-6 sheets (levels) | 0.01 | 0.00 | 0.00 | 0.00 | level select |
| date_clear_ps | shadow volumes (stencil, no colour) | 0.00 | 0.00 | 0.00 | 0.00 | no (no fragment shader work) |

The shadow volumes (`date_clear_ps`, colour writes off) run no fragment shader work on lavapipe.
Their cost is the stencil test.

**What the table says.**
- The sheets of lists 4-6 have no integer arithmetic per pixel: `vu_np_pmfix_nd_ps` shades 23.2 M
  fragments on the boat and 13.2 M on stage 40, and `vu_early_pmfix_s_ps` 6.1 M on the boat.
  These entries already compute in float (the `_f` helpers in `vu_common.hlsli`). Their only
  integer step is a uniform word's test on a fused kick's pixel. List 0-2's lean entries are the
  same, apart from the alpha test's byte compare (`_a`, `_b`) and FBA's bit (`_fba`).
  For these entries the cost is the fragments themselves (overdraw and the blend), so a float
  body has nothing to remove and no twin was built.
- The crack fill (`crack_straight_22_ps`) has no texel arithmetic. Its integers are the tests'
  booleans and the run's small offsets.
- The glow's full-size paste (`fx_paste_lean_ps`) already computes its colour in float. Its
  integers are the texel's position, `(X - x0) (u1 - u0)` divided by `x1 - x0`, with products up
  to 2^32, so float cannot be exact there.
- The untextured sprites (`sprite_straight_flat_ps`) only convert the colour to an integer and
  back.
- Only two entries have integer texel arithmetic over a large share of the picture. The shadow
  composites (`sprite_straight_date_gt_ps`) shade 8.6 M fragments on the lamps. The fog
  (`fog_straight_ps`) shades 3.9 M on the boat. The shadow count (`shadow_count_straight5_ps`)
  also does, but on at most 0.37 M.

## The shadow composites and the fog in float

**Why.** On the Pixel 4 XL the shadows (list 3) and the fog are among the largest pieces of the
three heaviest bench frames, and the composites cost far more per rasterised fragment than a
plain fill although most of their fragments are discarded (81 to 88 % on the hall and stage 40
frames below). The reduction's draw gained when
its integer texel arithmetic was written in exact float. These are the same kind of cut for list
3's entries and the fog.

**Method.** rd_replay_tool at the phone's setting, as for the account above, under a Vulkan layer
that records each draw's fragment shader invocations, occlusion samples and scissor, for the last
replay of each frame. Rasterised = the draw's scissor area inside its pass (each of these sprites
covers its target). Kept = lavapipe's fragment shader invocations, which for a discarding entry
count the fragments that were not discarded. The per-fragment work is read from each entry's HLSL
and its SPIR-V (cross-compiled to GLSL to read). Frames: the hall (worst-43-6148), the lamps
(worst-1-1151), stage 40 (worst-40-11867), and the boat (worst-42-4436) for the fog.

### Account, list 3 and the fog

| entry | piece | target | hall rasterised / kept | lamps rasterised / kept | stage 40 rasterised / kept |
|---|---|---|---|---|---|
| date_clear_ps | the volumes (stencil only, colour writes off, in list 0's SCENE pass) | SCENE | 20 draws, 5.18 M samples | 10 draws, 43.50 M samples | 8 draws, 26.50 M samples |
| shadow_count_straight5_ps | the count | 816x448 | 0.20 M / 0.20 M | 0.37 M / 0.37 M | 0.33 M / 0.33 M |
| sprite_straight_tex_ps | the levels' filters (three draws) | 408x256, 204x128, 102x64 | 0.137 M / 0.137 M | 0.137 M / 0.137 M | 0.137 M / 0.137 M |
| date_snap_ps | the DATE snapshot (its own pass) | SCENE | 4.38 M / 4.38 M | 4.38 M / 4.38 M | 4.38 M / 4.38 M |
| sprite_straight_date_gt_ps | the composites | SCENE | 15 draws, 11.60 M / 1.44 M (87.6 % discarded) | 3 draws, 13.14 M / 8.61 M (34.4 %) | 4 draws, 13.10 M / 2.49 M (81.0 %) |
| fog_straight_ps | the fog | SCENE | 4.38 M / 1.32 M (69.9 %) | 4.38 M / 0.19 M (95.6 %) | 4.38 M / 2.62 M (40.1 %) |
| sprite_straight_flat_ps | the fog's offset sprite (lists 4-6) | SCENE | 4.38 M / 4.38 M | 4.38 M / 4.38 M | none |

The boat: composites 19 draws, 2.37 M / 0.02 M; fog 4.38 M / 3.94 M (10.0 % discarded).

Per fragment, from the entries:

- **The composites** (`sprite_straight_date_gt_ps`, sprite_straight.hlsl SS_IN 2): two reads, the
  level's bilinear `Sample` and the R8 snapshot's `Load` at the pixel. The texel and the vertex
  colour are converted to uint (8 conversions), the alpha's MODULATE is an integer multiply, shift
  and min; then one discard for the OR of DATE (the snapshot's MSB) and GREATER (As at or below the
  reference). The RGB MODULATE (3 integer multiplies, shifts and mins) lies past the discard in the
  SPIR-V. **A discarded fragment today pays both reads**, the conversions and the alpha's integer
  MODULATE: the discard sits after all of them, and the snapshot read is made whether or not the
  level texel is empty.
- **The fog** (`fog_straight_ps`): the depth's address (its size, a floor and a clamp) and one
  `Load` of the depth, then the Z test against the sprite's Z (a uniform) as one branch and
  discard. Past it: the GS Z as a uint (the top band or the linear branch), min with the sprite's
  Z, the index and fraction by shifts and masks, two table `Load`s, the Bayer cell (about 12
  integer bit operations) and four channels of two integer multiplies, adds, a shift and a min.
  The discard is already early: a discarded fragment pays the address, the depth read and the
  compare.
- **The snapshot** (`date_snap_ps`): one `Load` and a float compare, no integer arithmetic.
- **The levels' filters** (`sprite_straight_tex_ps`): a bilinear `Sample` and an integer MODULATE,
  no discard, on 0.137 M fragments a frame in all: about 1 % of the composites' rasterised
  fragments. No twin built.
- **The count** (`shadow_count_straight5_ps`): 4 reads and integer arithmetic, at 816x448, 0.20 to
  0.37 M fragments. Not built (not asked; the smallest of the pieces with integer work).
- **The volumes** (`date_clear_ps`, colour writes off): no fragment shader work; their cost is the
  stencil test.
- **The offset sprite** (`sprite_straight_flat_ps`): the colour to uint and back, no reads.

### What was built

The fog's twin (`fog_float_ps`, below) has since been retired: on the Pixel 4 XL its bench row
pair priced no gain, and its fragment slot went to the rc bench's price of a sheet fold
(`adreno_fold_ps`, "The boat's stacked sheets, priced" below), and from that to the fold itself
(`sheet_fold_ps`, "The boat's stacked sheets folded" below). Its rows, its switch
`ICO_RD_FLOAT_FOG`, its self-test arm and its host checks went with it. The composite's twin
(`sprite_float_date_gt_ps`) has been retired as well: its bench row pair priced no gain on the
Pixel 4 XL, and its slot went to the rc bench's list 0 price entries ("List 0's fragment work,
priced" below). Its rows, its switch `ICO_RD_FLOAT_SHADOW`, its self-test arm in the sprite
straight test, its host test (`rd_float_shadow_test`) and `rd_float_shadow.c` went with it.
What follows describes both as they were built.

`rd_float_shadow.c` (`rd_float_shadow.h`): two twins, made by their straight-line entries' own
self-tests and turned at the bind after those entries' turns (`rd__sstr_turn`,
`rd__fog_straight_pipe`), on by default where the self-test passed, dual-source only. Slots
`RD_FS_FSH_COMP` and `RD_FS_FSH_FOG` (the two the present fold's removal freed: 224 of 224 again).

- **`sprite_float_date_gt_ps`** (sprite_float.hlsl) for `sprite_straight_date_gt_ps`:
  the empty-texel test first. The level's `Sample`, the alpha's MODULATE in float
  (min(floor(t c / 128), 255), t c below 2^16: exact) and GREATER as a branch and discard; only
  then the snapshot's `Load` and DATE as a second branch and discard; then the RGB MODULATE in
  float. The two discards of today's entry are one OR, so testing them one after the other keeps
  the same fragments. A fragment discarded on the alpha test does not read the snapshot, and no
  uint arithmetic is left on the texel. The lavapipe counter counts kept fragments only, so how
  many fragments fail the alpha test before DATE is not measured here.
- **`fog_float_ps`** (fog_float.hlsl) for `fog_straight_ps`: the GS Z, which a float cannot hold,
  as two floats h = Z >> 16 and l = Z & 0xFFFF; min(Z, Zs) as the pairs' order; the index and the
  fraction as floors of quotients by powers of two; the channel below 2^24 everywhere, so its float
  sum and the floor of its quotient by 32768 are the integers; the Bayer cell from the position
  modulo 8. The Z's work is placed past the Z test's discard, which reads the depth alone.
- Self-tests: the composite's twin runs the sprite straight test's two cases (3040x1440 and 2x)
  with its case drawn by the twin, byte for byte against `sprite_ps`; the fog's runs a third arm
  of the fog straight test's frame (a ramp of 29 table entries across each cell), byte for byte
  against `fog_lut_ps`. A failure keeps today's entry and logs the first texel.
- Switches (tests only): `ICO_RD_FLOAT_SHADOW` and `ICO_RD_FLOAT_FOG` =0|1|sabotage
  ([TESTING.md](TESTING.md)).
- rc bench rows (effects family), each counting the draws it turned or kept in `rowReplaced`:
  "the shadow composites' arithmetic in float (sprite_float_date_gt_ps): on" and "...: off
  (sprite_straight_date_gt_ps)"; "the fog's arithmetic in float (fog_float_ps): on" and "...: off
  (fog_straight_ps)".

### Proof

- Host (`rd_float_shadow_test`): with `--all`, 1,480,350,256 cases, 0 failures (the linear Z at
  every float pattern up to the clamp's top, every float of the top band, 4 million drawn pairs
  for min(Z, Zs), the channel over every f, mul and dither with lo and hi at their edges plus 4
  million drawn, the Bayer cell, MODULATE over every byte pair, and the composite's discards in the
  twin's order against today's over every texel alpha, colour alpha, reference and snapshot bit:
  7,492,697 of 33,554,432 kept by both). The ctest's sampled form: 168,581,176 cases, 0 failures,
  1.5 s. The sabotage (the channel's floor made a rounding): 44,861,706 of 108,857,600 differ,
  caught.
- Lavapipe, the phone's setting, both twins off then on (the default), the presented picture:
  - the lamps (where the composites carry most): `sprite_float_date_gt_ps` 3 draws, 13,141,440
    fragments rasterised, 8,614,917 kept (the same as today's entry); `fog_float_ps` 4,380,480 /
    194,484; the PNGs the same bytes. Self-tests: "5295104 texels the same as sprite_ps at 3040x1440
    and 2x, 4 draws by sprite_float_date_gt_ps"; "97344 texels of SCENE the same as fog_lut_ps, a
    ramp of 29 table entries across each of 16 cells".
  - the boat (where the fog carries most): `fog_float_ps` 4,380,480 rasterised, 3,942,894 kept (the
    same as today's); the PNGs the same bytes.
- The bench rows on the lamps, `ICO_RD_BENCH_ROWS=arithmetic_in_float`: 5 of 5 variants ran, each
  row "replaced 3 draws" (the composites) or "replaced 1 draws" (the fog), the picture check 19
  compared, 0 differing. Lavapipe times are not quoted: the phone prices the rows.

### Left

- The composites still rasterise every fragment of their rectangles; the live-cell form
  (a mask of the cells where a level texel has alpha above 0, each cell's draw collapsed where it is 0) is not built.
- The count (`shadow_count_straight5_ps`) in float: not built.
- The levels' filters: no weight on these frames (0.137 M fragments).

## The boat's sheets, accounted

**Why.** On the Pixel 4 XL the boat cutscene (stage 42) runs at 34.9 pictures a second, and
lists 4-6 with the fog are 15.4 ms of the bench frame's ladder. The question here: of the
sheets' fragments, how many change nothing.

**Method.** rd_replay_tool at the phone's setting (the fake Adreno, Enhanced at 3040x1440, Full
pixel, `ICO_VK_FAKE_NO_DST=1`, `ICO_RD_AURA_PASTE=band`) on lavapipe, through a Vulkan layer that
counts each draw's fragment shader invocations on the last replay. It is run twice: as built, and
with the premultiplied entries built with `ICO_VU_ZERO_KILL` (vu_common.hlsli: a discard where
`Cs F >> 7` is 0 in R, G and B, so the blend's ONE, ONE adds or takes away 0). The difference in
invocations is the fragments whose colour term is 0. `rd_replay_tool --no-device --sheet-tris`
prints each sheet's texture (size, the corners' UV range, the share of texels whose term is 0 at
the draw's largest vertex colour and FIX, and the others' bounding box). Fragments are in
millions.

| frame | premultiplied sheets shaded (not FBA) | colour term 0 | picture with the discard |
|---|---|---|---|
| worst-42-4436 | 26.32 | 10.00 (38 %) | the same bytes |
| at-42-4443 | 30.28 | 10.91 (36 %) | the same bytes |
| worst-41-3023 | 1.56 | 0.63 (40 %) | 930 pixels differ (rows 1249-1256, up to 33 levels and more) |

On the boat almost all of it is the `fog1` sheets (a 64x64 texture, UV 0 to 1, 8 triangles each,
FIX 8 to 68): 41 % to 74 % of its texels give a term of 0 at the sheets' vertex colour 63 and
their FIX, and the texels that do not fill a box of 0.05-0.98 of the texture (0.14-0.84 at
FIX 8). A full-screen `fog1` sheet at FIX 50 has no zero fragment at all (bilinear filtering
lifts the zero texels between bright ones), the low-FIX sheets lose most of theirs (for one,
0.90 M shaded and 0.81 M of term 0). The clouds of list 5 (three 256x256 `cloud` draws) are shaded
for 0 fragments: the depth test before the shader takes them.

**What it says.**
- The colour term alone does not make a fragment a no-op: the sheet still stores its alpha.
  On stage 41 the discard changed the picture, from the premultiplied As draws of lists 0-2,
  whose stored alpha is read later. On the boat frames the sheets' alpha is overwritten (the
  aura's paste of list 8) before anything reads it, so the picture stays the same there. An
  exact cut needs the alpha proof per draw (rd_alpha_drop.h's scan, with the crack fill
  modelled as a reader of colour and depth only) and binds the discard entries only where it
  holds.
- A discard saves only the blend and the write: the texel is sampled and the term computed
  before it. Plain fill on the phone costs 0.1 to 0.16 ns a fragment and these sheets 0.36 ns,
  so the share the discard can save is the phone's to price (a bench row pair).
- Trimming each sheet to its texture's non-zero box saves rasterising as well, but the boxes
  cover 50 % to 93 % of the texture, and new edges give new attribute values (not the same
  bytes): not built.
- No fragment of the sheets is hidden by a later opaque write on SCENE (the only one after list
  6 is the crack fill, which copies colour into gaps).
## The render thread's CPU a picture, accounted

At Enhanced, Frame rate 60, on the Pixel 4 XL the render thread was the limit in two kinds of
cutscene shot. Its 10 s lines (`perf scene`, `CPU walk ms per replay by list`, `CPU phases`,
`zero cut`) of one release candidate's play-through give, a picture:

| shot (game frames) | own CPU | walk | of it list 6 | interpolation (of it the blend) | particle commands cut / not drawn by the zero cut |
|---|---|---|---|---|---|
| stage 45, the cutscene's heavy shot (about 9600-9880) | 28.0 | 22.7 | 14.99 | 3.4 (3.02) | 454 / 146 in 10 s |
| stage 45, an earlier shot (about 8230-8530) | 17.8 | 9.1 | 0.00 | 6.7 (6.28) | none |
| stage 43 (about 4410-4670) | - | - | 21.51 | - | 1381 / 200 |
| stage 1, the opening (about 440-720) | - | - | 15.99-16.37 | - | 33-89 / 12-62 |
| play (first room) | 10.2-10.6 | - | 0.00 | 2.4-3.8 | none |

The list 6 walk is large exactly in the blocks where the zero cut cut particle commands, and
nowhere else. The rest of the walk is list 0 (1.3-4.0 ms) and list 3 (1.6-3.9 ms), spread over
their 300-500 draws (about 600-1200 pipeline look-ups a picture, every one a hit).

**The walk's list 6: the zero cut's sprite test.** `rd_zero_cut.c` tests every sprite of a cut
candidate (`rd_zc_sprite_cut`) by reading each 2 x 2 footprint its texels reach: four texels,
sixteen compares and up to four wrap divisions a footprint. A sprite drawn smaller than its
texels on a texture with generated levels reads the whole image: 65 536 footprints of a 256 x 256
puff, for each of a command's sprites (up to 256). On the host (`rd_replay_tool --time`, the
phone's setting, RelWithDebInfo -O2, measured on the hall 45 frame 9857 dump `worst-45-9858` of
the slowest-frame set, used for measuring only) the walk took 9.55 ms a picture (the quickest
6.59), list 6 5.55 of it; a sampling profile of the main thread's CPU clock over 59 replays put
`rd_zc_live_box`, `rd_zc_live`, `mod7` and `wrapIdx` at 2.65 ms of the 7.75 ms sampled a replay.
Nothing of it depends on the picture beyond the image's bytes and the sprite's grey, alpha and
texel range: the image's footprints are the same at every picture of a run.

**The interpolation.** `rd__interp_frame`'s phases on the host, on the two consecutive ticks
an F12 zip keeps (another release candidate's play-through: stage 1 frame 1401 and stage 45 frame
7038, alpha 0.5, 80 pictures each): copy 0.26 / 0.58 ms, the pairing's index 0.02 / 0.07, the
blend 3.03 / 7.69, morph 0.01, the rest 0.31 / 0.03 (the quickest whole interpolation 1.84 / 2.61
ms). The blend's samples by source file on stage 45: `rd_interp.c` 0.84 ms a picture, the C
library 1.26 (its local symbols not resolved by the profile; the blend's copies are the likely
part: each matched VU draw copies 576-byte blocks up to five times, cur's, cur's as recorded, both
re-based, prev's lights; not measured apart), the shadow prisms'
alignment (`selectMedian`, `prismsOf`, `prismCost`), the camera algebra (`rdcb_mul4d`,
`rdcb_invert4d`, `camRebase`) and the re-projection (`reprojUnproject`) about 0.1-0.2 ms each: no
function holds a fifth of it. What depends on the tick pair alone is already kept from the pair's
first blended picture (`rd_interp_pair.h`: the pairing and the skinned bones' decompositions), and
`camOf` keeps its last answer. In the render-bound stage 45 shot the phone made 296 pairings for
330 blended pictures (1.1 pictures a tick): a render thread at its limit draws about one picture a
tick, so a further cache keyed by the tick pair is used about once and pays almost nothing there.
The blend's cost is per picture by nature (every draw's block at the picture's alpha); no exact
cut of it was built here.

## The zero cut's sprite test from a footprint table

`port/render/rd_zc_fast.c`, `rd_zc_fast.h`. The same answers as `rd_zc_sprite_cut` from two things
worked out once:

- the image's footprint table: for every footprint origin class under the image's wrap (CLAMP's
  origins left of 0 read column 0 twice and right of the last column the last twice; REPEAT's are
  the origin modulo the size) the largest of R, G, B (fc) and the largest A (fa) of its four
  texels, and over the whole image's origins the largest fa of each fc;
- the rule's thresholds at the sprite's grey and alpha: `thr[c]`, the least fa whose footprint of
  fc = c adds a level (256: none). `rd_zc_live` is non-decreasing in both maxima (min((a b) >> 7,
  255) is), so a footprint is live exactly when fa >= thr[fc]: a staircase of at most 512 tests.

A live box is then two bytes a footprint and the whole image's test 256 compares. The tables are
kept (eight, the least recently used replaced) with a copy of the texels each was made from, and
one is used again only while the image's bytes, size and wrap compare equal byte for byte (at each
command): exact by construction, no switch. `ICO_RD_ZC_FAST=0` (a test word) takes the reference
at every sprite, `sabotage` halves every footprint's maxima.

Proof: `rd_zc_fast` (the thresholds against `rd_zc_live` at every (mtc, mta) for 400 rules; 120 000
box and sprite answers over random images of 1 x 1 to 40 x 40, REPEAT and CLAMP, minified sprites,
sprites past four repeats and the sabotage's pad, all the same; the kept tables found again only
for the same bytes), `rd_zc_fast_sabotage` (1761 answers differed), `rd_zc_fast_ab` (the five zero
cut fixtures: the pictures byte for byte and the zero cut's words the same with the reference at
every sprite; 15 tables used), `rd_zc_fast_ab_sabotage` (the words differ on four fixtures).

Host, the same dump and flags before and after (30 replays each, the quickest in brackets):
the walk 9.55 (6.59) -> 7.08 (3.20) ms a picture, list 6 5.55 -> 1.85; the picture the same
bytes. `rd_zc_fast`'s own case, 64 minified sprites over a 256 x 256 puff: 61.7 -> 0.19 ms (the
table found again). These are host measurements only. The phone prices it with figures it already
logs: `CPU walk ms per replay by list` (list 6) and the `window: zero cut:` line, which now ends
`| footprint tables: K made, F found` (a table made where an image's bytes changed or it was
evicted; found, a command that used a kept one).

What is left in list 6 on the host (1.85 ms): the live boxes still scanned footprint by footprint
(`rd_zc_live_box_fast` 0.49 ms a replay in the profile) and the runs' choice (`rd_zc_runs`, cubic
in a command's live sprites in the worst case).


## The shadow volumes, accounted

**Why.** On the Pixel 4 XL (Adreno 640, Enhanced at 3040x1440) the shadows cost 9.8 ms a picture on the lamps frame (worst-1-1151), 7.4 on stage 40 (worst-40-11867) and 6.0 on the hall (worst-43-6148). The composites take 5 to 7 of that (above); the rest is the volumes' stencil draws, which the account above counted at 43.50 M samples passing the depth test on the lamps, 26.50 M on stage 40 and 5.18 M on the hall, on a 4.38 M texel target. This section asks which of those samples do anything, and which exact cut could remove the ones that do not.

**Method.** The replay tool at the phone-matched setting of the account above, with a measurement patch (`docs/port/evidence/shadow/volumes/volume_probe.patch`, not in the sources) that writes every volume strip as it is drawn (after the shared side quads' cut, which a release candidate makes) and reads back the depth the strips test against (lists 4 to 12 made NOPs, so the depth at the end of the replay is the depth at the volumes). `volume_account.c` in the same folder rasterises each strip's triangles on the CPU with Vulkan's rules and tests each fragment GEQUAL against that depth. Its passing counts match lavapipe's occlusion queries of the same draws within 2 % a draw and 0.1 to 0.8 % a frame (lamps 43,481,504 against 43.50 M, stage 40 26,333,773 against 26.50 M, hall 5,144,976 against 5.18 M). The per-draw outputs are `worst-1-1151-account.txt`, `worst-40-11867-account.txt` and `worst-43-6148-account.txt` there.

**What the draws are.** Each `RDC_SHADOW_STRIP` command is one call of `Shadow.c`'s volume strip (one caster mesh, a prism of eight triangles per caster triangle, tagged by `rd_shadow_tris`), replayed as two draws in SCENE's open pass of list 0 (`rd_replay.c` `doShadowStripIn`): the increments, then the decrements. Every triangle is in exactly one of the two lists, so no face is drawn twice; the lamps' 10 draws are 5 strips, stage 40's 8 are 4, the hall's 20 are 10. All strips were in the tagged form. Pipeline state (the drawtrace layer's records): depth test GEQUAL, no depth write, colour write mask 0, stencil test on with compare ALWAYS, pass op `INCR_WRAP` or `DECR_WRAP` under write mask `0x3F`, fail and depth-fail ops KEEP, the scissor the whole target, one sample a texel. The fragment stage is `date_clear_ps` (`port/shaders/sprite.hlsl`: an empty body, no output, no discard); lavapipe ran it 0 times, and the phone's log says the volumes were drawn by it.

**The account.** Rasterised = samples the triangles cover; passing = those passing the depth test (each a stencil write); changed = samples whose stencil the strip leaves different (its signed sum mod 64 not 0); cancelling = passing less the net count's size at each sample (writes that undo each other); all-pass = passing samples at texels where every fragment of the strip passes (the strip wholly in front of the scene there).

| frame | strip | triangles (inc / dec) | rasterised a list | passing (inc / dec) | changed | cancelling | at all-pass texels | box (texels) |
|---|---|---|---|---|---|---|---|---|
| lamps | 0 | 231 / 369 | 22,309,136 | 11,620,672 / 10,162,494 | 1,353,387 | 20,324,988 | 14,523,248 | 0,0-3041,1439 |
| lamps | 1 | 161 / 367 | 6,085,499 | 2,062,474 / 1,833,673 | 208,118 | 3,667,346 | 3,101,298 | 1263,0-3041,1439 |
| lamps | 2 | 265 / 383 | 10,355,355 | 5,792,798 / 4,465,836 | 1,210,641 | 8,931,672 | 6,993,806 | 302,0-3041,1439 |
| lamps | 3 | 294 / 390 | 7,576,623 | 3,845,260 / 2,500,444 | 1,065,045 | 5,000,872 | 4,037,996 | 0,0-2384,1439 |
| lamps | 4 | 301 / 371 | 2,777,137 | 642,308 / 555,545 | 80,093 | 1,111,090 | 954,548 | 1715,26-3041,1439 |
| stage 40 | 0 | 251 / 257 | 16,638,791 | 9,447,468 / 9,090,693 | 338,317 | 18,181,226 | 14,043,402 | 222,0-3041,1439 |
| stage 40 | 1 | 68 / 76 | 8,196,395 | 3,933,428 / 3,845,966 | 86,105 | 7,691,932 | 5,754,386 | 1118,0-2779,1439 |
| stage 40 | 2 | 436 / 432 | 824,549 | 7,798 / 4,239 | 2,996 | 8,478 | 1,884 | 1845,390-2413,1108 |
| stage 40 | 3 | 87 / 97 | 91,535 | 2,605 / 1,576 | 924 | 3,152 | 2,554 | 1925,374-2380,798 |
| hall | 0 | 28 / 32 | 779,643 | 271,191 / 40,199 | 205,964 | 80,398 | 39,372 | 579,328-1369,1439 |
| hall | 1 | 20 / 36 | 501,562 | 45,221 / 1,522 | 36,178 | 3,044 | 2,196 | 1270,382-1611,1439 |
| hall | 2 | 22 / 26 | 98,368 | 83,907 / 82,586 | 1,321 | 165,172 | 165,156 | 1309,478-2388,724 |
| hall | 3 | 160 / 176 | 97,469 | 0 / 0 | 0 | 0 | 0 | 969,1005-1166,1241 |
| hall | 4 | 32 / 36 | 7,190 | 0 / 0 | 0 | 0 | 0 | 1041,963-1111,1205 |
| hall | 5 | 328 / 360 | 95,142 | 1,303 / 990 | 265 | 1,980 | 1,928 | 895,633-1021,999 |
| hall | 6 | 434 / 426 | 135,386 | 0 / 0 | 0 | 0 | 0 | 1026,606-1145,997 |
| hall | 7 | 337 / 335 | 1,785,679 | 1,380,861 / 1,322,338 | 51,265 | 2,644,676 | 2,510,268 | 1318,550-2445,1439 |
| hall | 8 | 401 / 435 | 1,357,380 | 826,035 / 800,653 | 19,599 | 1,601,232 | 1,562,193 | 2003,720-3041,1439 |
| hall | 9 | 96 / 100 | 148,810 | 144,713 / 143,457 | 1,095 | 286,914 | 286,350 | 2058,718-3041,1086 |

(Where a strip's two lists differ in rasterised samples by a few, the table gives the increments'; the outputs have both.)

| frame | triangles | rasterised | passing | changed (strips summed) | cancelling | final stencil not 0 | failing |
|---|---|---|---|---|---|---|---|
| lamps | 3,132 | 98,207,454 | 43,481,504 | 3,917,284 | 39,035,968 (89.8 %) | 2,534,042 texels | 54,725,950 |
| stage 40 | 1,704 | 51,502,552 | 26,333,773 | 428,342 | 25,884,788 (98.3 %) | 415,959 | 25,168,779 |
| hall | 3,820 | 10,013,175 | 5,144,976 | 315,687 | 4,783,416 (93.0 %) | 314,048 | 4,868,199 |

So 90 to 98 % of the stencil writes undo each other, and of those, 76 % (lamps), 77 % (stage 40) and 95 % (hall) lie at texels where the whole strip passes: the volume ends in front of the scene there. By triangle: the side quads (prism triangles 0-1, 3-4, 6-7) carry 90 to 96 % of the rasterised samples, the caps the rest (lamps: sides 91.6 M, caps 6.6 M); no side quad left after the cut shares its four corners with one of another strip (0 on all three frames).

**Pure waste, by kind.**
- Wholly behind all depth: whole strips on the hall (3, 4 and 6: 480,012 samples rasterised, none passing). By triangle, those whose every sample fails: 4,996,509 samples on the lamps (435 triangles), 2,396,421 on stage 40 (867), 1,713,762 on the hall (2,179).
- Wholly in front, cancelling: per texel above; whole triangles that pass everywhere: 4,151,087 samples on the lamps (60 triangles), 1,534,356 (63) on stage 40, 1,148,394 (438) on the hall. Such a triangle alone is not removable: only a closed set of them (its signed sum 0 at every sample) is.
- Front and back faces cancelling everywhere: identical triangles with opposite signs, 2 pairs (3,388 samples) on the lamps, 16 (8,956) on stage 40, 58 (32,386) on the hall.
- Repeats: 4, 12 and 40 triangles repeated exactly; no strip drawn twice.
- Triangles that rasterise nothing (zero area, off the target or between sample centres): 1,500 of 3,132 on the lamps (332 of zero area), 103 on stage 40, 106 on the hall.

**What the device does with them.** Three rows priced on the Pixel 4 XL decide which samples cost:
- `adreno: the same empty draw at list 2's end in SCENE's open pass` (LRZ ended before the volumes; a release candidate's adreno rows): +3.61 ms on lamps frame 1150, +1.14 and +4.90 on the other two lamps frames, +1.44 on stage 40 (11866), +0.77 on the hall (6147). With LRZ the samples the depth test fails are dropped before the per-sample test, so they are nearly free; without it they are paid.
- `the shadow volumes drawn whole (not their closed groups under the depth bounds)` (a release candidate's shadows rows, before the shared side quads): -0.13, -1.53 and +2.06 ms on the three lamps frames, -3.53 on stage 40, -0.23 on the hall; later runs scatter the same way about 0. The depth bounds leave out stencil writes of samples that pass the depth test, not the samples, and that did not pay.
- `list 3: the shadow volumes' stencil draws under a one-pixel scissor (priced)` against `... not drawn, their box kept (priced)` (a later release candidate's shadows rows, with the shared side quads): the one-pixel row saves as much or more (-4.90 against -2.85 on the lamps, -3.25 against -1.17 on stage 40, -1.54 against -0.81 on the hall). The vertices, binning and draws cost about nothing; the fill is the cost.

So the cost is the samples that pass the depth test, written or not, and the waste is the cancelling ones: 39.0 M on the lamps, 25.9 M on stage 40, 4.8 M on the hall.

**The candidate cuts, checked.**
- (a) Two-sided stencil in one draw: no face is drawn twice (each triangle is in one list by its sign), so one draw a strip in place of two removes no sample; the draws cost nothing measurable (the one-pixel row). Not built.
- (b) A CPU cull of volumes outside the view or whose composite is refused: the triangles off the target already rasterise nothing (the rasterizer clips them); none of the three frames has a refused composite. Removes no sample. Not built.
- (c) A depth-bounds range or scissor from the volume's own screen box: the triangles rasterise only their own area, so a scissor at their box removes nothing; the depth bounds are already built for closed groups (`rd_volume_bounds.c`) and priced as above. Not built.
- (d) No fragment stage: `date_clear_ps` has no output and no discard and was run 0 times on lavapipe; nothing is left to remove that a measurement could show. Not built.
- (e) Front and back faces that cancel, proven on the CPU: the CPU has no depth of the scene at the volumes but the culler's lower bound (`rd_vis_hiz.c`), which proves only "behind". A triangle whose samples all fail can be left out exactly (a failing fragment writes nothing), but even with the true depth's least over each triangle's box (grown by the culler's 4 texels, a better bound than the culler's) that proves 1,553,352 samples on the lamps (217 triangles, 1.6 % of rasterised), 326,043 on stage 40 and 859,751 on the hall, all of them samples the depth test fails, which LRZ already drops. Not built. "In front" needs an upper bound of the depth at every texel from every draw that writes it (none exists), and then only closed sets can go: the whole triangles that pass everywhere are 4.2 %, 3.0 % and 11.5 % of the rasterised samples.
- The z-fail form of a closed group (its writes on the samples that fail, exact by the same closure as the depth bounds) moves the writes onto the failing samples (54.7 M against 43.5 M on the lamps, 25.2 M against 26.3 M on stage 40, 4.9 M against 5.1 M on the hall), and with a depth-fail write LRZ cannot drop them. Not built.

**What is left.** The cancelling samples, 39.0 M, 25.9 M and 4.8 M a picture, are per texel: inside triangles that both pass and fail, where the volume reaches in front of the scene and ends before it. No exact cut from what the CPU knows reaches them; leaving them out needs the scene's depth at each texel before the volumes are rasterised (a GPU pass over the depth, which ends SCENE's pass on this tile-based GPU) or a change to the shapes drawn (not exact).
## The floor's passes, accounted

**Why.** On the Pixel 4 XL (Adreno 640, Enhanced 3040x1440) the rc bench's floor rows put about
13 ms of every scene in "lists 0-2, the reduction and the present". This account lists every render
pass of a picture with its attachments and their load and store operations, the bytes they move,
and the work lists 0-2 do, to find what a pass boundary or an unused load or store costs there.

**Method.** rd_replay_tool at the phone's setting (the fake Adreno, Enhanced at 3040x1440, Full
pixel, `ICO_VK_FAKE_NO_DST=1`, `ICO_RD_AURA_PASTE=band` and the bench's pass-cut words) on the bench
frames worst-1-1151 (the opening's lamps), worst-43-6148 (the hall) and worst-42-4436 (the boat),
under a Vulkan layer that logs each `vkCmdBeginRendering` (attachments, load and store operations)
and each draw's pipeline statistics, for the last picture. Bytes are the render area times the
texel's bytes (RGBA8 4, R8 1, a D32F_S8 depth 4 and its stencil 1). MB are 10^6 bytes. SCENE is
3042x1440 (4.38 M texels): its colour is 17.52 MB, its depth 17.52 MB and its stencil 4.38 MB.
LOAD, CLEAR and DC (don't care) are load operations; STORE, DC and NONE (read-only, nothing written
back) store operations.

**The passes of the lamps picture (worst-1-1151), in order.** Every pass is begun from its own
`rd_replay.c` `beginPass` or the unit named; none resumes another without a reader between.

| # | pass | attachments: load / store | draws | fragments (M) | MB loaded | MB stored | why the boundary before it |
|---|---|---|---|---|---|---|---|
| 0, 1 | VU pre-pass record | none | 6 | 0 | 0 | 0 | records vertices for list 0 |
| 2 | list 0 SCENE (lists 0-2, list 3's volumes) | colour CLEAR/STORE, depth CLEAR/STORE, stencil CLEAR/STORE | 143 | 18.46 shaded | 0 | 39.42 | the scene's start |
| 3 | shadow count 816x448 | colour CLEAR/STORE | 1 | 0.37 | 0 | 1.46 | reads SCENE's stencil as a texture |
| 4-6 | shadow levels SHADOW0-2 | colour LOAD/STORE | 3 | 0.14 | 0.55 | 0.55 | each reads the level before |
| 7 | DATE snapshot (R8) | colour DC/STORE | 1 | 4.38 | 0 | 4.38 | reads SCENE's colour (alpha) |
| 8 | list 3 SCENE (composites, fog, lists 4-6) | colour LOAD/STORE, depth LOAD/NONE, stencil LOAD/NONE | 7 | 13.37 | 39.42 | 17.52 | reads the levels and the snapshot |
| 9 | crack fill, SCENE into its swap target | colour DC/STORE | 5 | 4.38 | 0 | 17.52 | reads SCENE's colour and depth around each texel |
| 10 | glow: the lamps into WORK2 | colour CLEAR/STORE, depth LOAD/DC, stencil DC/DC | 6 | 0.03 | 17.52 | 17.52 | another target |
| 11-16 | glow chain (ROWBOX, WORK0, WORK1, WORK3) | colour (small) | 6 | 0.51 | 1.26 | 3.61 | each reads the one before |
| 17 | glow paste into SCENE | colour LOAD/STORE | 3 | 4.38 | 17.52 | 17.52 | reads WORK3 |
| 18 | reduction into DISPLAY | colour CLEAR/STORE | 1 | 4.38 | 0 | 17.52 | reads SCENE |
| 19 | present (its own command list) | colour CLEAR/STORE | 1 | 4.38 | 0 | 17.51 | reads DISPLAY; waits for the display's image |

A picture loads 76.27 MB and stores 154.54 MB; no full-target copy, blit or resolve. The hall and
the boat have the same shape with the aura in place of the glow: a clear-only pass of AURA_WORK
first (17.52 MB stored, no draw; see below), list 0's pass (39.42 MB stored), the same shadow
passes, list 3's pass (39.42 MB loaded, 17.52 stored; 1 draw on the hall, 60 on the boat), the aura's
small passes, the crack fill (17.52 stored), an 11-row copy of the swap target back into SCENE
(0.13 MB), the aura's paste into SCENE (17.52 each way), the reduction and the present: 58.02 MB
loaded and 152.63 (hall) or 149.68 (boat) stored.

**Each boundary.** No two neighbouring passes on one target can be one: list 0's and list 3's passes
on SCENE have the shadow count (the stencil as a texture), the levels and the DATE snapshot (SCENE's
alpha) between them, and the phone has no local read; the crack fill reads SCENE's colour and depth
a texel around each one, so it cannot draw in list 3's pass; the fill and the glow's paste on the
swap target have the lamps' pass between them, whose lamps write SCENE's depth (`zw 1` in that pass),
which the fill reads, so the fill cannot wait for the paste (the late pass's own refusal: `the hold
ended without a paste ... writing SCENE's depth`); the reduction and the present: the present fold
that joined them was priced as a loss and removed ([RENDER_PERF_2.md](RENDER_PERF_2.md#the-present-fold-removed)).

**Each load and store.** Read later: list 0's colour (the DATE snapshot, list 3's pass), depth (list
3's pass, the lamps, the crack fill) and stencil (the shadow count); list 3's colour (the crack fill);
the lamps' depth load (their Z test); the swap target's (the paste, the reduction); DISPLAY's (the
present). List 3's pass also loads SCENE's stencil (4.38 MB, all three frames) although no draw of
that pass tests or writes it (the layer's per-draw stencil test is on only for list 0's volumes)
and no pass after it reads it: the fog samples SCENE's depth in place in that pass (`rd_fog_ro.c`),
and a read-only depth pass sampled by its own shaders must load both aspects (`rhi.h`
`readOnlyDepth`: a CLEAR or DONT_CARE load is a write; `rd__fog_ro_pass` loads both). Measured: with
the stencil outside the shadow window cut (`ICO_RD_STENCIL_PACKED=0`, the store plan's poison on)
the read-only pass found its stencil load not LOAD, turned itself off for the run, and the fog took
a copy of the depth instead: depth and stencil 33.42 MiB loaded and 37.60 stored with 16.71 copied,
against 37.60, 20.89 and 0 (lamps; the hall the same shape), the picture the same bytes. A load
operation of NONE (VK_EXT_load_store_op_none) would leave the stencil unread in a read-only pass;
the Pixel 4 XL's driver is Vulkan 1.1.128 and does not offer it.

Not read: the hall's and the boat's AURA_WORK clear at the replay's start (17.52 MB stored). The
clear skip leaves the aura's clear undrawn (nothing reads it), and its lazy clear is pended at the
next replay's first touch only where `rd_clear_due.c`'s self-test passed. On the phone and on
lavapipe that self-test fails (`failed at WORK0 after the first half sprite, texel 0: 08101840 for
04280C60`), so the lazy clear is drawn as a pass of its own at every replay's start. The failing
case is the self-test's own half-width sprite into AURA_WORK, whose WORK0 read takes the pended
clear's colour (the pended clear, then a sprite over part of the target, then a read that takes the
target as one colour); the game's frames draw the full black sprite there. Not fixed here.

**Lists 0-2 (list 0's pass), per fragment entry.** Shaded = fragment shader invocations, passed =
occlusion samples (above the shaded count for the early twins, a counter's semantics), vertices =
indices drawn; every entry reads one texture, no vertex stage reads a texture.

| frame | entry | draws | vertices | VS invocations | shaded M | passed M | Z-writing draws | blended draws |
|---|---|---|---|---|---|---|---|---|
| lamps | vu_np_lean_nd_ps | 13 | 18369 | 10295 | 6.16 | 6.16 | 13 | 5 |
| lamps | vu_early_lean_b_ps | 55 | 27384 | 17088 | 4.61 | 7.22 | 0 | 55 |
| lamps | vu_np_lean_s_ps | 9 | 13287 | 13287 | 3.79 | 3.79 | 9 | 1 |
| lamps | vu_np_lean_a_ps | 55 | 27384 | 17088 | 3.56 | 3.56 | 55 | 55 |
| lamps | vu_early_lean_s_ps | 1 | 1656 | 1656 | 0.35 | 0.35 | 0 | 1 |
| lamps | date_clear_ps (volumes) | 10 | 9396 | 9396 | 0 | 43.50 | 0 | 0 |
| hall | vu_np_lean_nd_ps | 82 | 48648 | 27827 | 5.98 | 5.98 | 80 | 20 |
| hall | vu_np_lean_nd_fba_ps | 31 | 5025 | 4051 | 2.00 | 2.00 | 31 | 0 |
| hall | vu_np_lean_s_ps | 40 | 9129 | 8985 | 1.96 | 1.96 | 40 | 1 |
| hall | vu_np_lean_a_ps / vu_early_lean_b_ps | 78 + 78 | 11694 each | 5754 each | 0.66 / 0.02 | 0.66 / 0.66 | 78 / 0 | 39 / 39 |
| hall | vu_np_lean_s_fba_ps | 17 | 3588 | 3588 | 0.50 | 0.50 | 17 | 0 |
| hall | date_clear_ps (volumes) | 20 | 11460 | 11460 | 0 | 5.18 | 0 | 0 |
| boat | vu_np_lean_s_ps | 4 | 10980 | 10836 | 3.98 | 3.98 | 4 | 1 |
| boat | vu_np_lean_nd_ps | 74 | 107604 | 84298 | 3.82 | 3.82 | 73 | 20 |
| boat | vu_np_pm_fba_s_ps | 3 | 15771 | 15771 | 2.25 | 2.25 | 0 | 3 |
| boat | vu_early_lean_s_ps | 2 | 6954 | 6954 | 0.71 | 0.71 | 0 | 2 |
| boat | the rest (nd_fba, a/b, pm_fba_nd) | 68 | 32607 | 21513 | 0.08 | 0.08 | 40 | 53 |
| boat | date_clear_ps (volumes) | 18 | 14952 | 14952 | 0 | 0.33 | 0 | 0 |

Draws and binds: the lamps' pass 143 draws under 133 pipeline binds, the hall's 346, the boat's
169. The fragments rasterised without the depth test (the earlier lamps and hall counts in
[RENDER_PERF_2.md](RENDER_PERF_2.md#list-0s-raster-and-depth-cost)): lamps lists 0, 1, 2 14.47,
4.83 and 25.54 M; hall 18.96, 0.06 and 0.06 M; the boat's list 0 pass 24.13 M (23.65 M of it
lists 0-2: vu_np_lean_nd_ps 10.31, vu_np_lean_s_ps 4.86, vu_early_lean_s_ps 4.68, vu_np_pm_fba_s_ps
3.24), against 10.84 M shaded.

**What the phone's floor rows already say** (the rc bench, GPU ms a picture, frames 1150 / 4435 /
6147): floor A (lists 0-2, the reduction and the present) 16.78 / 12.73 / 12.78; A less list 0's
draws 18.52 / 9.51 / 5.64; floor B (A less the draws of lists 0-2, their passes kept) 5.05 / 5.82 /
4.55; floor C (B less the reduction's draws) 2.99 / 2.98 / 2.47; floor E (the present alone) 2.13 /
2.15 / 1.65. On the hall, list 0 untextured 12.42, depth-only 12.30 and under a one-pixel scissor
5.48 against A's 12.78: list 0's 7 ms there is its pixels' raster and depth test, not its shading,
textures or vertices. "One pass more loading and storing SCENE's colour" (16.71 MB each way, no
draw) read -0.43 and -0.18 ms, and with the depth and stencil (37.60 MB each way) -1.15 and +0.15:
within the rows' noise. A pass with no draw may be skipped by the driver, so those rows bound the
pass's own cost, not the bytes' cost inside a drawn pass.

**Cuts built.** None. The one load of the floor's frames that nothing reads (list 3's stencil) is
required by its read-only pass on this driver, and the one pass that writes what nothing reads (the
aura frames' AURA_WORK clear) waits on its own unit's failing self-test.

**What is left.** The floor's time is list 0-2's raster and depth test (about 0.37 ns a rasterised
fragment on the hall, against 0.1 to 0.16 for a plain fill) and the two full-target passes
(the reduction about 2.1 ms, the present about 2.1 ms on the lamps). Neither is a load or a store
that nothing reads. The AURA_WORK clear-only pass in the aura's frames waits on `rd_clear_due.c`'s
self-test.

## LRZ in list 0's pass

**Why.** On the Pixel 4 XL (Adreno 640, Enhanced 3040x1440, D32F_S8 depth, GEQUAL as on the PS2)
lists 0-2 cost about 0.37 ns a rasterised fragment on the hall, against 0.1 to 0.16 for a plain
fill, and they rasterise far more than they shade (above). The question: is the GPU's low-resolution
depth test (LRZ, a per-block early rejection) off or starved for much of list 0's pass because of
our state?

**The rules.** Two public sources. The open driver for this GPU family is Mesa's turnip; what the
phone runs is Qualcomm's own driver (Vulkan 1.1.128), which may differ. Mesa is cited at commit
d2ae4da1934822f2e486e1a69127f6d1c67f23c3 (gitlab.freedesktop.org/mesa/mesa).

| rule | open driver (turnip) | Qualcomm's list | list 0's pass |
|---|---|---|---|
| LRZ exists in a pass only where the pass clears the depth (no GPU direction tracking before a650; the Adreno 640 is `a6xx_gen2`, which lacks `has_lrz_dir_tracking`) | `src/freedreno/vulkan/tu_lrz.cc` 241-256 (`tu_lrz_init_state`); `src/freedreno/common/freedreno_devices.py` 174-187 (`a6xx_gen2`), 461 (`GPUId(640)`); `docs/drivers/freedreno/hw/lrz.rst` 33-39 | - | the pass clears depth and stencil (`L1`): LRZ valid at its start |
| a Z write under ALWAYS or NOT_EQUAL, or under a compare of the other direction, ends LRZ (test and write) until the next clear; without a Z write it is off for that draw | `tu_lrz.cc` 1413, 1456 (`tu6_calculate_lrz_state`) | "Test and Write Disabled Until the Next Clear" | none: every draw of the pass compares GEQUAL, the volumes included |
| a mid-pass depth clear (`vkCmdClearAttachments`) ends LRZ | `src/freedreno/vulkan/tu_clear_blit.cc` 5312 | - | none in the pass |
| a Z write with blending, a partial colour mask, or (after a coloured depth-tested draw) no colour write stops LRZ writes for the rest of the pass; the test goes on against what was written | `tu_lrz.cc` 1525, 1535; `src/freedreno/vulkan/tu_pipeline.cc` 3248-3292 (`tu6_calc_blend_lrz`) | "Write Disabled Until Next Clear": fixed-function blending or a colour-masked write, then a depth write in the same draw | yes: the first blended draw with Z write (below) |
| a shader with a discard writes no LRZ in that draw (test kept) | `src/freedreno/vulkan/tu_shader.cc` 3819-3820 (`has_kill`), `tu_lrz.cc` 1329-1331 | "Disabled for the Current Draw Only": a fragment shader that uses discard; and "Early Z-rejection is disabled if ... Discard shader instruction is used" | every lean entry but `_nd_` discards (`vu_np_lean_s/a`, `vu_early_lean_b/s`, `vu_np_pm_*_s`) |
| stencil that may kill a fragment stops LRZ writes for the pass; a stencil write tied to the depth test that is not the REPLACE tagging form stops them too; a stencil write on depth fail turns the test off for that draw | `tu_lrz.cc` 1489, 1498, 1245-1287 | "any stencil operation (reads or writes) in almost any situation" | the shadow volumes (stencil ALWAYS, INCR/DECR on pass, KEEP on fail): the pass's last draws, so no world draw comes after them |

Qualcomm's list: "Adreno GPU on Mobile: Best Practices", docs.qualcomm.com/bundle/publicresource/80-78185-2/topics/mobile_best_practices.md,
sections "Test and Write Disabled Until the Next Clear", "Write Disabled Until Next Clear",
"Disabled for the Current Draw Only" and "Early Z Rejection" (which also says Adreno rejects
occluded pixels "at up to 4x the drawn pixel fill rate").

**The break points.** `docs/port/evidence/lrz/lrzscan.py` walks list 0's pass of a draw trace
(the draw layer's per-draw state and counts, lavapipe, the phone's setting as in "The floor's
passes, accounted", the last picture) under the open driver's rules; rasterised = fragments with
the depth test off (the second trace), world = lists 0-2 without the volumes.

| frame | draws (world + volumes) | world rasterised M | LRZ ended (ALWAYS, direction, clear) | LRZ writes stop for the pass at | world rasterised after it M | world draws that write LRZ (rasterised M) | first discard draw with Z write (world rasterised after M) | volumes from draw (rasterised M) |
|---|---|---|---|---|---|---|---|---|
| hall worst-43-6148 | 326 + 20 | 19.08 | never | draw 82, `vu_np_lean_nd_ps` blended with Z write | 17.30 | 6 (0.62) | draw 3, `vu_np_lean_a_ps` (18.47) | 326 (10.06) |
| lamps worst-1-1151 | 133 + 10 | 44.84 | never | draw 16, `vu_np_lean_nd_ps` blended with Z write | 36.74 | 8 (3.34) | draw 5, `vu_np_lean_s_ps` (41.76) | 133 (98.29) |
| boat worst-42-4436 | 151 + 18 | 23.65 | never | draw 64, `vu_np_lean_nd_ps` blended with Z write | 8.15 | 61 (10.64) | draw 57, `vu_np_lean_s_ps` (20.01) | 151 (0.48) |

So by the open driver's rules LRZ is never ended in this pass but is written by few draws: on the
hall 6 draws (0.62 M of 19.08 M rasterised) write it before draw 82 stops its writes for the rest
of the pass, and the discard forms before that write none. The world fragments after draw 82 are
tested against that sparse LRZ and otherwise rejected one by one by the depth test. Whether
Qualcomm's driver does the same is what the rows below measure.

**What the phone already said** (rc bench rows, GPU ms against the baseline, the adreno family's
first run): "LRZ ended at list 0's first draw by an empty draw" +1.75 / +1.89 / +2.75 on the hall
(6147 / 6184 / 6275), +0.66 on the boat (4435), +4.52 on the lamps (1150); "the same empty draw at
list 2's end" (LRZ ended before the volumes only) +0.77 / +0.34 / +1.25, +0.39, +3.61. The
difference, what LRZ is worth to lists 0-2, is 1.0 to 1.5 ms on the hall, 0.3 on the boat, 0.9 on
the lamps. "Lists 0-2's blended draws without their Z write" (which would lift the write stop)
read -0.22 / -1.28 / -0.43 on the hall, -0.18 on the boat and +3.34 on the lamps: inside or near
the rows' noise, and the picture changes with it.

**Rows built** (the adreno family, `port/render/rd_adreno_rows.c`, run with `bench-run adreno` or
ROWS naming them; [ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md)). A second walk of
list 0 under GREATER would also price pure rejection, but it needs the replay's list walk run twice
(its store plan, culler and vertex pre-pass indices); four full-target layers do the same job with
no walk change. Each layer is `RD_VS_FX_RECT`'s triangle at depth 0.0 (the far end under GEQUAL)
through `adreno_const_ps` with the depth test GREATER (LRZ's own direction), Z and colour writes
off and the blend off: every fragment fails, nothing can be written, and by both rule sets the
draw neither ends LRZ nor stops its writes. Where LRZ holds a block above 0.0 (a block that
LRZ-writing draws covered) it rejects the layer's fragments per block; elsewhere the depth test
rejects them one by one. Each row adds its draws to `g_rdPerf.rowReplaced`.

- `adreno: 4 layers failing the depth test at list 2's end (LRZ as lists 0-2 left it)` (exact)
- `adreno: the 4 failing layers after the LRZ-ending empty draw at list 2's end (no LRZ)` (exact)
- `adreno: the 4 failing layers before lists 0-2's first blended draw with Z write` (exact: drawn
  before the first draw whose walk state is blended with Z write on SCENE with its depth)
- `adreno: lists 0-2's blended draws without Z write, then the 4 failing layers (priced)`

On lavapipe (the hall, the phone's setting) all four ran and took effect; the three exact rows'
pictures were the baseline's (4 compared, 0 differing each); the picture after the bench the one
before. `rd_adreno_rej_ab` holds this on `fx-adreno` (106.5 s here).

**What the phone must show.** Read each against the baseline and against "the same empty draw at
list 2's end" (that row's own cost: the empty draw ends LRZ for the volumes too):
- the layers' price without LRZ = "after the LRZ-ending empty draw" less "the same empty draw at
  list 2's end"; with LRZ as the pass left it = "at list 2's end" less the baseline.
- LRZ starved (the hypothesis): the two prices nearly equal, both near 17.5 M fragments at the
  depth test's own rate. LRZ full: "at list 2's end" near nothing.
- the write stop at the first blended draw with Z write: "before ... first blended draw" priced as
  "at list 2's end" (LRZ did not grow after that draw; the depth did) says the phone's driver stops
  LRZ writes there as turnip does; "at list 2's end" clearly cheaper says it kept writing.
- the stop lifted: "without Z write, then the layers" clearly cheaper than "at list 2's end" says
  the blended draws' Z write is what starves LRZ.
- the discard forms (no LRZ write of their own, no early Z by Qualcomm's list): not isolated by a
  new row; the scene family's "one-pass native draws by vu_np_lean_ps (not the discard-free nd)"
  already prices the discard on the nd draws.

**The cuts each would allow (not built).**
- Write stop at the first blended draw with Z write: move each such draw (and its alpha split's
  second pass with it) after the opaque Z-writing draws that follow it, where provably
  order-independent. Moving a blended Z-writing draw B past an opaque Z-writing GEQUAL draw C is
  exact when their boxes (two texels grown) are apart, or when C's Z range lies strictly in front
  of B's (old order: C overwrites B; new: B fails where C wrote). `rd_f2b.c`'s apart test and its
  units are the machinery; the units here are blended, which `rd_f2b` refuses today. On the hall the
  first such draw is 82 of 326 and the opaque nd draws after it rasterise most of the 17.30 M.
  A second form: the blend off where the draw's As is 0x80 at every fragment (the blend then
  writes the source alone), proven by the alpha plan's range; how many of the 19 (hall) blended
  `nd` draws qualify is not counted here.
- Discard draws with Z write: the per-triangle alpha proof (`rd_zhide_model.c`) could move proven
  triangles to the discard-free entry; a pipeline-state change only, but a mesh split.
- Shadow volumes: last in the pass, so they break nothing for the world; their own LRZ use is
  already shown by the phone (above). No cut.
- Direction, ALWAYS with Z write, mid-pass depth clears: none in the pass. No cut.

## The zero-term discard

The zero-term discard has since been retired: on the Pixel 4 XL its bench row pair priced no
gain, and its fragment slot went to the rc bench's experiment rows ("Experiments priced by rows"
below). Its entry, its unit, its rows, its switch `ICO_RD_ZERO_KILL`, its start-up self-test and
its host and fixture tests went with it. What follows describes it as it was built.

`port/render/rd_zero_kill.c` (`rd_zero_kill.h`), the entry `vu_zk_pmfix_s_ps` (vu_prelit.hlsl,
`vu_early_pmfix_s_ps`'s defines with `ICO_VU_ZERO_KILL`).

**Why.** The account above: on the boat's two pictures 10.0 M and 10.9 M of the premultiplied
sheets' fragments add a colour term of 0, yet each still stores its alpha. A discard of them gave
the same bytes on the boat and 930 differing pixels on stage 41, where a premultiplied As draw of
list 0 stores an alpha that is read later.

**The rule.** Per pass a premultiplied entry draws, the discard entry is bound only where all of
these hold (`rd_zk_rule`); elsewhere the pass keeps today's entry and the reason is counted:
- The blend is Cs F + Cd (ONE, ONE, ADD) or Cd - Cs F (ONE, ONE, REVERSE_SUBTRACT), F = FIX or As.
  The entry discards where its term `min(floor(Cs F / 128), 255)` is 0 in R, G and B; the
  blender then computes Cd + 0 or Cd - 0, the destination byte itself (0 is exact in every
  format, so no rounding enters, with or without COLCLAMP).
- No PABE (its unblended arm writes Cs), no DATE, no FBA.
- The Z write off and no stencil test or write: a discarded fragment writes no depth.
- Dual-source blending (the entry is that build), no occlusion measurement armed.
- The alpha it would store is unobservable: the pass's colour write mask leaves alpha out, or
  the store plan's scan proves SCENE's alpha is written whole again before anything reads it.
  The scan (`rd__zk_scan_*`) runs over every command after the pass with
  `rd_alpha_drop.h`'s classifier: a blend that reads Ad, DATE's top bit, SCENE as a texture or a
  post sprite's source, the fog, an action on SCENE the scan does not know, a pass window and the
  replay's end (the present) before an overwrite all refuse. The crack fill is not one of its
  commands: it chooses each texel by depth alone and moves alpha with the colour (its texel's own
  or its end's), so an alpha that is dead before it is dead after it.

The entry is `vu_early_pmfix_s_ps` with the discard. It takes the passes of
`vu_np_pmfix_nd_ps` too: those are exact commands, so the s form's side-band discard keeps
nothing back (the fallback `rd_vu_pm.c` already uses). Early fragment tests are sound because
nothing writes depth or stencil. Only one fragment slot was free (the aura's float entry,
retired above), so one entry serves both forms.

**Proof.**
- Host (`rd_zero_kill`, under 1 s): the shader's float test against `(Cs F) >> 7 == 0` over every
  Cs and F (65 536 cases), the blend of a 0 term over every Cd, each condition of the rule on its
  own, and 200 000 random command sequences classified by the scan's classifier and run through
  a one-pixel model twice (the candidate's fragment drawn, then discarded). Where the rule took
  the candidate (48 353 sequences) every byte read later is the same; 151 647 were refused. The
  sabotage twin (`rd_zero_kill_sabotage`: the rule does not look at the alpha) takes 166 587, and
  94 941 of those read different bytes: caught.
- Device, at the start (`RD_CHECK_ZERO_KILL`): SCENE cleared, a ramp texture of 256 x 4 whose rows
  give R, G or B the largest value in turn, twelve FIX values from 2 to 255 in the nd and s forms,
  add and subtract, so each ramp crosses its FIX's boundary between a term of 0 and 1; before
  them four passes whose alpha a Cs Ad + Cd draw reads, which must be refused; then cleanUpFB's
  alpha sprite. The frame is drawn without, with and without the twin and every byte is
  compared. On lavapipe: "passed: the same bytes on 3042x1440 texels, 2841917 drawn, 12 nd and
  12 s passes by the twin over 12 FIX ramps, 4 refused for the read alpha".
- Lavapipe, the phone's setting (`ICO_VK_FAKE_NO_DST=1`, `ICO_RD_AURA_PASTE=band`), the unit on
  against `ICO_RD_ZERO_KILL=0`, the fragment counts from the trace layer's FS invocations (a
  discarded fragment is not counted):

| frame | passes by the twin | their fragments off | kept on | discarded | picture |
|---|---|---|---|---|---|
| worst-42-4436 | 26 (20 nd, 6 early s) | 26 315 072 | 16 322 494 | 9 992 578 | the same bytes |
| at-42-4443 | 29 (23 nd, 6 early s) | 30 278 211 | 19 369 689 | 10 908 522 | the same bytes |

The other frames, the same setting, without the trace layer (the tool's `--stats` counts passes
in the last replay; the pictures compared with `cmp`):
- worst-41-3023: 3 passes by the twin (list 4's early s passes, which shade nothing there), the
  same bytes. The passes that differed under BOAT42's unconditional discard are list 2's Cs As + Cd
  passes; the rule now refuses each of them: commands 1355 and 1364 of list 2 for the Z write,
  commands 1373 and 2126 of list 2 because the shadow composites' DATE in list 3 reads their
  alpha's top bit. (They have no twin either: the As forms are counted, never turned.)
- worst-43-6148 (a hall): 33 passes by the twin, 20 refused (list 4 passes before the fog, whose
  draws read SCENE's alpha), the same bytes.
- worst-40-11867 (stage 40): 21 passes by the twin, 3 refused (list 4, before the fog), the same
  bytes.

**Rows.** The rc bench offers a pair where the self-test passed and the frame has a premultiplied
FIX pass: "the premultiplied FIX passes' fragments of colour term 0 discarded where their alpha is
never read (vu_zk_pmfix_s_ps): on" and "the premultiplied FIX passes' zero-term discard: off
(vu_np_pmfix_nd_ps, vu_early_pmfix_s_ps)" (`RD_BENCH_S_ZKILL_ON`, `_OFF`, the effects family). Each
counts the passes it turned or kept in `rowReplaced`. On lavapipe on worst-42-4436 both rows
"replaced 31 draws by its own body", and the picture check compared 11 pictures with 0 differing.
A discard saves only the blend and the write; the texel is still sampled and the term computed.
Whether that gains on the Adreno 640 is the phone's to price.

**Lines.** Once a run: `rd: zero kill: the premultiplied FIX passes' fragments whose colour term
is 0 discarded by vu_zk_pmfix_s_ps where their alpha is never read: on (self-test passed: ...)`
(or `held ...`, `off for the run, today's entries (self-test failed: N of WxH texels differ, the
first at texel T (x X, y Y): ...)`), and `rd: zero kill: a premultiplied FIX pass drawn by
vu_zk_pmfix_s_ps in place of vu_np_pmfix_nd_ps, frame F (command C; reported once)`. The 10 s
line: `window: zero kill: N passes by vu_zk_pmfix_s_ps, kept: <reason> n, ...`. The tool's
`stats: zero kill on|off (self-test ...): the last replay N passes by vu_zk_pmfix_s_ps, kept:
...; refused commands: command C of list L: <reason>, ...; the run ...`.

**Whole triangles on the CPU (examined, not built).** A triangle whose every reachable texel
(its UV box widened by the bilinear neighbour, at the vertex colour's largest) gives a term of 0
could be left out of the draw before rasterising. `rd_replay_tool --sheet-tris` prices it: the
triangles whose bound `(Cs FIX + 64) >> 7` is 0 (a stricter test than a term of 0: Cs FIX < 64
against < 128) cover 2.28 M fragments on worst-42-4436, 2.27 M on at-42-4443 and 1.84 M on
worst-41-3023; those whose bound is at most 1 (which takes in every term-0 triangle) 2.35 M, 2.35 M
and 1.91 M. It is over 1 M, so it is worth building, but those fragments are already among the
ones the discard throws away; what it adds is their rasterisation and texel reads. It needs a
per-mesh index list without those triangles, cached by mesh, texture contents, FIX and vertex
colour bound, in the VU draw path. Whole sheets: none on the boat's two pictures (no sheet's
per-draw bound is 0 or 1; 41 % to 74 % of the fog1 texels give a term of 0, never all).

## The paused picture, accounted

**Why.** On the Pixel 4 XL (Adreno 640, Enhanced 3040x1440, Frame rate 60) the paused first room
shows about 41 pictures a second at 22 to 24 ms of GPU work a picture, against about 20 ms for the
same room in play. While the game is paused the world does not move, yet every picture draws the
whole scene again and then the pause menu (list 11) over it. The paused scene's hold
([RENDER.md](RENDER.md#the-paused-scenes-hold)) already draws lists 11-12 alone over a copy of SCENE
taken at list 11 when the scene is the one the last full picture drew; this account says why it
held no picture on the phone and what the hold does now.

**The phone's paused blocks** (a release candidate before this, Enhanced, Frame rate 60; the window's 10 s lines). Each paused
block: `window: still scene: 0 pictures from the held scene (0 under a menu), 386 replayed (38 lists
differ, 0 feedback not settled, 348 first, ...); copies of SCENE at list 11: 40 taken, 346 left out
while the scene moved`; the other three paused blocks 335, 394 and 354 replayed with 0 held. The
held copy was made and freed ("the pause ended; 0 pictures held over it") 143 times in the run
while the game stayed paused (the heartbeat's `pause 1`). The interpolation's lines of the same
blocks: `250 frames, 339 presents: 250 blended`, `still re-present ...: 28 of 339 presents shown
again without a replay`, `kept from an earlier present ...: 534 of 2034 comparisons of two ticks'
mesh streams, ..., 678 of 678 shadow volumes' prism pairs, 0 of 0 bones' polar decompositions`: no
bone and no shadow volume moved, yet about 6 meshes a tick were written anew.

**Two causes, both in the port, neither in the picture.**

1. *The picture shown again ended the pause.* A between-tick present whose frame would draw the
   bytes of the tick's last rendered present is re-shown (`rd_reshow.c`): its replay is a keep frame
   with no command (`shown.keep = 1`; `paused` never set). The hold took any keep frame as the game
   not paused (`rd_hold.c` decide: `in->paused = f->paused && !keep`) and freed the copy and the
   chain ("the pause ended"). At Frame rate 60 every second present of a still tick is such a
   picture, so no chain lived past its first take and every next picture was `first`.
2. *The scratch meshes keyed by their serial.* A mesh the game writes every tick (`rd_update_vu_mesh`;
   which meshes they are on the phone the new line below names) keeps the version each tick drew
   (`rd_mesh.c` `keepVersion`); a present then draws that version through the interpolation's
   scratch mesh (`rd_interp.c` `morphDraw`: the kept version is not the live stream, so a scratch
   is used even where the two ticks' shapes are the same), whose stream is copied in again at every
   present with a new serial (`scratchFor`, `rd__mesh_stream_written`). The lists key mixed that
   serial in (`rd_hold_key.c` cmdKey), so no two pictures keyed alike while such a mesh was drawn:
   `lists differ` and, through the copy-while-moving rule, `first` at nearly every picture.

**What a paused picture holds** (PAUSE7's account of the paused dump; the list numbers are
`rd_replay.c`'s). Lists 0-10: the world, the shadows, the fog, the sheets, the aura and the glow,
the softening; list 11: the pause menu, its first draw a full-frame untextured dim (blend 4), two
bands, the menu's text from two font sheets and a full-frame brightness sprite (which the fades fold
applies in the reduction); list 12: the reduction into DISPLAY; then the present. No draw of list 11
tests or writes SCENE's depth. SCENE's colour holds the picture just before list 11 begins; it is
not kept across pictures (the next picture clears it), so the hold copies it into a texture of its
own (`rd held scene`, SCENE's size and format: 3042x1440, 16.7 MB) made at the first take and freed
when the pause ends. The frame slots' readbacks of the carried targets (FEED128, FEED_HELD,
WORK3_HELD) settle the chain (`rd__hold_collect`). DISPLAY is written by list 12 at every picture.
Original and the display layer: the copy is of SCENE at list 11 in every preset; the device rules
refuse a temporal upscaler, the present from SCENE, MSAA, the exact blend and Motion blur: Smooth.
The motion blur at Original reads DISPLAY in list 7 and is refused by the frame's rules (the scene
reads the picture before); the softening is kept in SCENE in a take and a held replay
(`rd__hold_active`). Screenshots and dumps are side replays (no present): never held.

**What the hold does now.** (a) A keep frame with no command in any list is left out of the hold: no
picture counted, the copy, the chain and the keys before kept (`rd_hold.c` `emptyKeep`). It replays
no list, so it writes no target of the scene. A keep frame with a command is counted as before.
(b) A scratch mesh is keyed by what a draw reads from it (`rd__hold_scratch_key`: its stream,
indices, batches, marks and the counts and flags beside them), not its serial. (c) Measuring only:
each paused picture's key is made with its parts and compared with the picture before's
(`rd_hold_moved.c`); the 10 s `still scene` line gains `; the lists key moved N times from the paused
picture before (A a command, B a scratch mesh's bytes, C a list's length, ...)` and the first 8 moves
are named (`rd: still scene: the lists key moved at frame F: <part> at list L command I (type T, mesh
"NAME")`). The rule itself is unchanged: a held picture comes from a chain whose lists key, state
key and change counters equal the take's, settled, and the run's first held picture is drawn twice
(held, then in full) with SCENE and DISPLAY compared byte for byte on the device.

**The keep frames of a stage load.** They are not the paused scene's redrawing: a keep frame
replays lists 11-12 over DISPLAY (its later presents the present chain alone, `rd_interp.c`), so
lists 0-10 are not drawn already and the hold has nothing of theirs to skip. Read from the code, not
measured apart: their 4 to 10 ms on the phone are list 11's fade over DISPLAY at full size and the
present. No change here, so their cost is as before.

**The next phone run: still 0 held, every paused picture `first`.** Three runs with the measuring
lines (Enhanced, Frame rate 60, the paused first room) give the same blocks: `0 pictures from the
held scene (0 under a menu), 372 replayed (0 lists differ, 0 feedback not settled, 372 first, ...);
copies of SCENE at list 11: 0 taken, 372 left out while the scene moved; 36 pictures shown again
beside them ...; the lists key moved 372 times from the paused picture before (372 a command, 0 a
scratch mesh's bytes, ...; list 0 the most, 372)`. `first` is the decision's "no take": a take sets
the chain's take only once its copy is made, and the copy is left out while the key differs from the
picture before's and that one from the one before it (`rd__hold_motion_step`), so with a new key at
every picture no copy was ever taken and every next picture was `first` again. The first 8 moves
name two places, the same in all three runs:

    rd: still scene: the lists key moved at frame 13452: a command at list 0 command 1842 (type 24, mesh "boymodel") ...
    rd: still scene: the lists key moved at frame 13453: a command at list 0 command 1842 (type 24, mesh "boymodel") ...
    rd: still scene: the lists key moved at frame 13453: a command at list 0 command 0 (type 22) ...
    rd: still scene: the lists key moved at frame 13454: a command at list 0 command 0 (type 22) ...

1. *Command 0, an RDC_COPY: the interpolation's head copy.* The aura writes FEED128, so every present
   of a tick begins with a copy at list 0's head (`rd_interp.c` `feedback`): FEED128 into FEED_HELD
   at the tick's first present, FEED_HELD into FEED128 at the later ones. The two moves at frame
   13453 are its first and its in-between picture; the move at 13454 is the next tick's first against
   that in-between one. The re-present's own hash leaves the copy out ("before the head copies,
   which differ between a tick's first present and the later ones"); the hold's key did not.
2. *Command 1842, an RDC_SKINNED of "boymodel": a morph part's two packets.* In the paused dump the
   draw is list 0 command 1841 (key `003c010aeb400308`, 60 vertices, 2 batches, ABE off; the phone's
   1842 is the same draw after the head copy); two dumps of the paused room 38 ticks apart hold every
   list 0 command and payload byte the same. A part with morphs is drawn from `grp->packets` on odd
   frames and from `grp->morph` on even ones (`RegistPacket.c`, `buffer_ID = frame_count & 1` in
   `GsBase.c`), each packet its own mesh with the same bytes while paused: the mesh id in the command
   changes at every tick, the picture does not (the interpolation's "0 mesh streams kept or blended";
   534 of 2034 stream comparisons kept, the rest, about 6 a tick, made again).

**What the hold does now.** A mesh draw is keyed by the bytes it reads from its mesh (stream,
indices, batches, marks, the counts and flags beside them), kept per mesh id until its stream is
written again, not by the id; the head copy of the feedback pair is keyed as one copy in either
direction, and a chain whose lists copy the pair settles only where FEED128 and FEED_HELD read back
as the same bytes at list 11 (either copy then writes a target with its own bytes), with the line
`rd: still scene: the feedback repeats but FEED128 and FEED_HELD differ at list 11 (take T of the
chain): ...` where they do not. The first held picture's byte-for-byte self-test and every other
rule are unchanged. On the host, `rd_hold_test` drives the phone's order through `rd__interp_frame`
(a tick picture, an in-between picture and a picture shown again each tick, the aura's head copy,
a morph part from two meshes in turn) and the chain's rules: before, `24 pictures: 0 held, 22
first, 2 lists differ; keys equal to the picture before's 0 of 23`; now `23 held, 1 first; 23 of
23`. With the mesh id back in the key, 12 held; with the copy's direction back, 0 held.

**The next run must show** (Enhanced, Frame rate 60, the paused first room) `window: still scene: H
pictures from the held scene (H under a menu)` with H most of the block's paused pictures, copies of
SCENE at list 11 a few taken and few left out, the self-test `equal ... the hold on for the run`, the
lists key's clause absent or small, no `FEED128 and FEED_HELD differ` line, and the `perf scene`
line's GPU work a picture well under the 21 ms before (a held picture draws lists 11-12 and the
present).

**Why paused showed 0.86 of what its times allow.** The block's rate line: `rate: shown 40.9 a
second, the pictures' times allow 47.3 (the lower of 1000 / G 21.1 ms and ...); keep frames: 59 of
the 409 timed pictures, their GPU work 0.6 ms a picture; the pictures drawn anew 24.6 ms a picture`.
G averages the 59 pictures shown again (0.6 ms) with the 350 drawn anew (24.6 ms); 350 x 24.6 ms is
8.6 s of the 10 s, so the GPU was idle about 1.4 s: `the GPU idle before 181 of them (7.6 ms on
average)`, `59 after a keep frame ..., the GPU idle before 59 of them (0.65 s in all)`, and the
pacing line's `1.35 s lost at its ceiling in 90 steps (0.83 s where the step rule held)`. The step
rule: `480 further presents asked of the rule, 296 held by a step's period (296 the next step's start
past its slack, by 12.7 ms on average ...); the held ones' reads ended by ... the GPU's slot fence
296`. The pictures are held back by the step rule, whose estimate of a further present's reads is
set by the GPU slot fence at 24.5 ms a picture over a 16.7 ms period, and the GPU waits behind each
picture shown again because the next picture drawn anew is held for the next step. That is the
pacing's, not the hold's or the keep frame's path, and is left to the pacing work; a held picture
(lists 11-12 alone) changes that rule's inputs, so it is to be measured again once the hold holds.


## The paused picture: the shadow count's id and the still camera

**The next phone run.** The Pixel 4 XL with the morph part and head copy keyed (Enhanced, Frame rate
60, the paused first room) still held 0: `0 pictures from the held scene (0 under a menu), 57
replayed (4 lists differ, 0 feedback not settled, 52 first, ...); copies of SCENE at list 11: 4
taken, 52 left out while the scene moved; ... the lists key moved 54 times from the paused picture
before (54 a command, ...; list 3 the most, 54)`, its first 8 moves all `rd: still scene: the lists
key moved at frame 13457: a command at list 3 command 0 (type 15)`, one a frame. Its fully paused
blocks: `346 replayed (... 346 first ...); ... moved 346 times (300 a command, ... 46 the camera,
...; list 3 the most, 300)`: 300 ticks in 10 s, each tick's first picture moved by list 3, and 46
more pictures, a tick's in-between ones, moved by the camera.

**List 3's first command: the shadow count's new id.** Type 15 is RDC_TARGET. Two dumps of the paused
room 38 ticks apart differ in lists 0-10 in three commands alone, list 3's two RDC_TARGETs and its
RDC_TEXTURE: colour `0x109b0015` then `0x10a80014`, the texture `0x00200092` then `0x00de0091`. That
target is the shadow count (`rd_shadow.c` `rd_shadow_count_target`, `rd_temp_target(gsW, gsH, 0,
0)`), a temporary target made for one frame: `rd__temp_target_alloc_ex` takes the first free slot
and a new generation (`return (t->gen << 16) | (uint32_t)(pick + 1)`), and the frame's reset frees
it (`rd__frame_reset`). Its id is new at every tick, its texture view made again with it; what it
holds is not: it is cleared at its first replay (`clearPending`) and written by the frame's own
commands. The host test and lavapipe did not see it: `rd_hold_test` recorded no temporary target,
and `rd_replay_tool --repeat` replays one loaded frame, whose temporaries are made once at load.

**The camera: a still view blended.** The interpolation blends the view through `rd__blend_affine`
and an inverse (`rd_interp.c` `camSetup`) at every alpha but 0, and writes the frame's view from it.
With both ticks' view the same, the paused room's recorded view (in `rd_hold_test` word for word)
came back with `view[4]`, 0 recorded, at -1.4e-17 for one alpha and -4.2e-17 for another (on the
host, 3 of 15 alphas from 0.01 to 0.99 in steps of 0.07 gave the first value, 0.22, 0.43 and 0.57,
the rest the second), so the camera in the key moved between a tick's first picture and its
in-between one.

**What the hold does now.** A frame's own temporaries (keepAcrossFrames 0, the block targets) are
keyed in the lists and the start state by the order the frame names them in and the sizes, format,
depth and block flag they were made with, their views by that number and the view
(`rd_hold_key.c` `tempId`, `texId`); a target kept across frames, a named one and the display
layer's keep their ids. The start state's texture is left out where no draw can read it (none
before the frame's first RDC_TEXTURE with texturing on at the start, no post stub): the tick
before's last texture, the shadow count's view, keyed a later picture apart in the test. The
interpolation keeps a still view to its bits at every alpha, as at alpha 0 (`camSetup`). The first
held picture's byte-for-byte self-test and every refusal are unchanged. The moved line now names
what moved: `(type 15; u[0] 0x109b0015 then 0x10a80014)` for a command's first field that differs,
`its fields the same: ...` when only what it names moved, `the camera (view[4] 00000000 (0) then
a43ffb15 (-4.2e-17))`, `the start state (tex at byte 28: ...)`.

**Host test.** `rd_hold_test`'s phone sequence now records list 3 as the paused dump has it (the
shadow count set with SCENE's depth, reset, resolved, read as a texture) and the room's recorded
camera, its tick and in-between pictures at alpha 0.43 and 0.92. Before the fix: `the first move at
tick 0 picture 1: the camera`, `24 pictures: 0 held, 22 first, 2 lists differ, 0 feedback; keys
equal to the picture before's 0 of 23` (5 failures, the camera not blended to its own bits among
them); with the camera kept and the temporaries by id: `the first move at tick 1 picture 0: a
command at list 3 command 0 (type 15)`, `12 held, 1 first, 11 lists differ; 12 of 23`; after: `23
held, 1 first, 0 lists differ, 0 feedback; 23 of 23`. Sabotage: the temporaries keyed by id again,
12 held and the twin `two temporaries recorded again: the same key` fails; the still camera blended
again, 0 held, 22 first. New twins: another size, one temporary for two, and a target kept across
frames made again key apart.

**Other movers looked for.** On fx-mobile-164 at the phone's env (fake Adreno, no destination
read, the aura paste in bands, the pass-cut and clear units on), `--repeat 16` with every tick
paused: `11 pictures from the held scene (11 under a menu), 5 replayed (0 lists differ, 4 feedback
not settled, 1 first, ...)`, no key move, the self-test equal, the picture the same bytes with the
hold off. The two paused phone dumps differ in no list 0-10 command but the three above; the
interpolation of the one from the other could not be held on lavapipe (that build's dump keeps the
game's motion blur, list 7 reading DISPLAY, so the rule refuses it before the key; with those
commands made NOPs, `--presents` draws through the reshow path, not the hold). Not seen there: a
mover the game makes only on the phone; the next log's moved lines name it with its field.

**The next run must show** (Enhanced, Frame rate 60, the paused first room): `window: still scene:
H pictures from the held scene (H under a menu)` with H most of the block's paused pictures; few
copies left out while the scene moved; the self-test `equal ... the hold on for the run`; the
moved clause absent or small, and where present its first lines naming the field
(`rd: still scene: the lists key moved at frame F: ... (type T; FIELD A then B)`, `the camera
(view[K] ...)`, `the start state (... at byte B: ...)`).

## The paused picture: the uploads the scene does not read

**The next phone run.** The Pixel 4 XL with the shadow count and the camera keyed (Enhanced, Frame
rate 60, the paused first room): the key held (`0 lists differ`, a copy taken at every picture) but
the hold still drew nothing from the copy, for another reason: `window: still scene: 0 pictures
from the held scene (0 under a menu), 145 replayed (0 lists differ, 2 feedback not settled, 2 first,
0 settings, 140 uploads, 1 lists 11-12 the hold cannot keep, ...); copies of SCENE at list 11: 144
taken, 0 left out`, the fully paused blocks `299 replayed (... 299 uploads ...); ... 299 taken`, and
later blocks 44 of 47 and 32 of 37. The same blocks: `0.0 textures and 4.6 meshes uploaded` a
replay, `uploaded KB per replay: textures 0, meshes 63`, each tick's first picture `0 textures and 6
meshes (83 KB) uploaded`. The paused room drew at 39.5 pictures a second against 40.6 in the run
before, the copy now taken at every picture and never used.

**What "uploads" was.** `rd__hold_why` refused a take's chain when either of two counters had moved
since its first take, or when any texture waited for its upload: `in->meshGen != in->refMeshGen ||
in->texGen != in->refTexGen || in->texWaiting`, the counters bumped at every texture made, given new
texels, its levels made again, a text page baked again, or destroyed, and at every mesh made, freed
or rewritten with other bytes. Every texture change but the destroy marks the texture for upload, and
the block uploaded none; a destroy uploads nothing. The shadow count's view (list 3's RDC_TEXTURE,
`0x00200092` then `0x00de0091` in the two paused dumps 38 ticks apart, the dumps' only differing
texture: each dump holds one frame and no history of uploads) is destroyed with its temporary at
every tick (`rd__temp_target_free`: `rd_destroy_texture` of each view), so the texture counter moved
at every tick. That every picture was refused, the in-between ones too, fits the game thread
recording the next tick (and freeing the tick before's temporaries) while the render thread draws a
tick's in-between picture (inferred from the counts, not seen in a line). The mesh counter
may have moved too (6 meshes uploaded at each tick's first picture: the morph path rewrites the
part's packet at every tick, `rd_update_vu_mesh`, which bumps the counter only where the bytes
differ); the log cannot tell the two counters apart, and the change below takes both out of the way.

**What the hold does now.** An upload refuses only where lists 0-10 read it (`rd_hold_key.c`
`rd__hold_upload_facts`). Each texture slot keeps the serial and kind of its last change; the
decision reads the highest serial among the image textures lists 0-10 name (every RDC_TEXTURE there,
and the start state's where a draw reads it) and whether one of them waits for its upload, so the
menu's own textures (lists 11-12, drawn at every picture anyway) and a freed temporary's view never
refuse, and a write of the same texels was never a change (`rd_update_texture` and
`rd_update_texture_rect` compare the bytes first). A texture the scene reads that changes refuses,
named: `rd: still scene: refused for an upload at frame F: a texture lists 0-10 read changed:
"NAME" (id 0xID, WxH, list L command I): new texels (...)`. A mesh made, freed or its stream
rewritten is the lists key's (a draw's mesh by its stream's bytes) and is counted apart; the mesh
changes the key does not read (the content table's switches, a facing table, the bench's hidden
triangles) still refuse. The 10 s line counts the block's texture changes by kind and the mesh
writes, and names the last refusal.

**The copy once a chain.** A take copied SCENE (16.7 MB at 3042 x 1440) at every take of a chain,
while the carried feedback settled too; only the copy of a take after it settled is ever drawn
from. On the phone the copy taken at every picture cost what the block's own lines show: `copies
13.1 MB` a picture over 395 pictures (95 of them shown again, which copy nothing), against `copies
0.2 MB` before; at the block's own measured copy rate, `copies 0.09 ms a MB`, about 1.5 ms of GPU
work a drawn picture; the drawn pictures' GPU work was 25.5 ms in that block, and about 24.7 ms in
the run before (its 21.1 ms a picture over 406 pictures less 60 keep frames at 0.6 ms). SCENE is
now copied once a chain: at its first take where nothing is carried, else at its first take after
the feedback settled; the takes before draw the lists to settle the feedback and copy nothing, and
a held picture reads only its own chain's copy. On fx-mobile-164 at the tablet's setting, 10 ticks
paused: `5 pictures from the held scene (5 under a menu), 5 replayed (0 lists differ, 4 feedback not
settled, 1 first, ...); copies of SCENE at list 11: 2 taken, 0 left out while the scene moved, 3 left
out while the feedback settled`, the self-test `equal (SCENE 2736x1536, 0 bytes apart; DISPLAY
2736x1536, 0 bytes apart)` (the second copy is the self-test's full picture, itself a take).

**Host test.** `rd_hold_test`'s phone sequence now reads the upload facts as the decision does
(`rd__hold_upload_facts`), with the pause menu's page (list 11 alone) given new texels at every tick
and the device's upload marked done after each tick. Before: `24 pictures: 12 held, 1 first, 0
lists differ, 0 feedback, 11 uploads` (the test records a tick and then draws its two pictures, so
only each tick's first picture saw the counters move; on the phone the next tick is recorded
during the in-between picture). After: `24 pictures: 23 held, 1 first, 0 lists differ, 0 feedback,
0 uploads`. The sabotage twin, a room texture list 0 reads given new texels at tick 4 and at every
tick from 8 and the same texels at the others: `18 held, 1 first, 5 uploads`, refused at exactly
those ticks' first pictures, named `a texture lists 0-10 read changed: "room wall" (id 0x00020003,
8x8, list 0 command 12): new texels`; with the scene's textures left out of the facts, 0 uploads and
the twin fails (6 failures).

**The other refusals in the same lines.** `first` (1 to 3 a block) and `lists 11-12 the hold cannot
keep` (1 or 2 a block) fall at the pause's start and end, a picture each. `feedback not settled` (0
to 2 a block) were chains' second takes, never reached while every picture started a new chain;
with chains living, each chain spends its first takes settling the aura's feedback (FEED128, and on
the phone the head copy's FEED_HELD with it): on lavapipe 4 takes a chain. Whether the phone's pair
settles is not known: the log has neither `the feedback settled` nor `FEED128 and FEED_HELD differ`
(no chain reached a second take). If it never settles, `feedback not settled` will take the
uploads' place, now without a copy at each picture.

**The next run must show** (Enhanced, Frame rate 60, the paused first room): `window: still scene:
H pictures from the held scene (H under a menu)` with H most of the block's paused pictures, `0
uploads` or few (and where any, `rd: still scene: refused for an upload ...` naming the texture
lists 0-10 read), `rd: still scene: the feedback settled (...)` once a chain, copies of SCENE taken a
handful a block (once a chain) with the rest left out while the feedback settled, the self-test
`equal ... the hold on for the run`, and the line's changes the hold did not refuse for (textures
destroyed about one a tick) beside them.

## The paused picture: the self-test's two pictures and the game thread's tick

**The phone run.** With the uploads out of the way (the Pixel 4 XL, Adreno 640, Enhanced
3040x1440, Frame rate 60, the paused first room, the phone's unit set: no dual-source, no local
read, snapshots, the fog's read-only pass, the read-only stencil's layout form, fog early, clear due
and the rest on) a chain reached its held picture for the first time: `rd: still scene: the feedback
settled (2 targets, 208896 bytes the same at takes 1 and 2 of the chain)`, `the held copy made:
SCENE 3042x1440, 16.7 MB`, then `the lists key moved at frame 13458: a command at list 3 command 0
(type 15; its fields the same: the bytes or the target, mesh or texture it names)`, then `self-test:
the first held picture against the same picture in full: different (SCENE 3042x1440, 6946674 bytes
apart; DISPLAY 3042x1440, 6911195 bytes apart); the hold off for the run; it cost one extra replay
and two read-backs, 268.8 ms`. Between the last two lines, for the first time in the run's 810 s
(each line is said once a run): `shadow command without a depth-stencil target of the colour
target's size: skipped` and `draw with a destroyed or unknown texture: untextured`. On lavapipe
with the phone-matched settings the self-test was equal.

**What differed.** The self-test makes the held picture and then the full one in one job of the
render thread (`rd__replay_frame_here`: the held replay without a present, its read-back, the full
replay, its read-back). Each replay ends its submit with `rd__reads_done`, which ends the
hand-over (`rd_thread.h`): from there the game thread's calls that change the renderer's state go
on. So the held picture's end let the game thread run its next tick (the paused game still steps:
`rd_begin_frame` resets the slot after the last closed frame, freeing that frame's temporaries;
meshes and textures written) during the held picture's read-back, and the full picture drew that
state, not the one the game thread posted: the frame's shadow count target (a temporary, list 3
command 0's RDC_TARGET) and the start state's texture (the tick before's temporary's view) gone,
hence the two once-lines and the shadow count skipped; the lists key moved at list 3 command 0 with
its fields the same because `rd_hold_key.c` `tempId` keys a live temporary by its number and the
freed one by its raw id. A whole-picture difference fits the shadows and every texture the next
tick wrote. Not the pictures' kind (the held and full replays are the same frame and tick), not a
channel nothing reads (the new words name the channels at the next refusal), not the device's
arithmetic: the replay tool hands nothing over (its own replays run where they are made), so
lavapipe could not see it.

**The candidates the code rules out.** The in-between or a different tick's picture: both
replays take the same `RdFrame` pointer in one call. The present's deferred text (a held replay
without a present draws the text quads the present would draw): `rd_set_deferred_text_fn` has no
caller in the game (only `rd_present_test`), so `g_rd.deferText` is false in both. Work after list
11 that the hold skips or does twice: `rd_hold_ab` holds every target and the presented picture
byte for byte at the tablet's, the late pass's and the desktop's paths, and the phone-matched run
below is equal. Frame-number noise, a jittered probe, the fog's edge read every 32nd replay: the
replay tool's runs repeat one frame number at successive replay numbers and stay equal; any left
would show in the new words.

**The fix.** `rd__reads_hold(true)` at `rd__hold_selftest_due` keeps the reads open past the held
picture; `rd__hold_selftest_mid` turns it off after the held picture's read-back, so the full
picture's `rd__reads_done` ends the hand-over as any picture's does; a job's end always ends it
(the render thread's job runner clears it before its own `rd__reads_done`), so no path leaves the
game thread waiting. The game thread waits through the full picture and both read-backs once a run
(the 268.8 ms above, against a 33 ms tick).

**The reproduction.** `rd_replay_tool` with `--render-thread on` hands its pictures to the render
thread; `ICO_RD_HOLD_FAKE_TICK=1` (a test fake) stands for the tick: another thread writes every
image texture lists 0-10 read (36 on fx-mobile-164) and is released between the self-test's two
pictures (`rd__hold_selftest_between`); the replaying thread waits for its write or 150 ms. Before
the fix on fx-mobile-164 at the desk setting, 8 ticks paused: `hold tick: the game thread's write
ran between the self-test's two pictures`, `different (SCENE 1824x1024, 34090 bytes apart; DISPLAY
1824x512, 20145 bytes apart)`, `SCENE: 15429 pixels apart; bytes apart R 8450, G 15052, B 10588, A
0; the largest difference R 12, G 56, B 25, A 0; the box 586,0 to 1275,721; 15429 of them in the 4:3
centre, 0 beside it`. After: `hold tick: the game thread's write waited for the self-test's reads
(150 ms)`, `equal (SCENE 1824x1024, 0 bytes apart; DISPLAY 1824x512, 0 bytes apart)`. At the
phone-matched settings (the fake Adreno and no dual-source, the band paste, the legacy passes,
anisotropic filtering, the read-only stencil's layout form, fog early, clear due, glow rows, the
fog's read-only pass), Enhanced 3040x1440, the same: the write waits, `equal (SCENE 3042x1283, 0
bytes apart; DISPLAY 3042x1283, 0 bytes apart)`. `rd_hold_ab`'s tick arm (with the desk setting,
in `rd_hold_ab_late`) asserts the wait and the equal self-test; with the hold left out it fails
(`self-test 'different'`).

**The words at a refusal.** The self-test's line is as before; after it, on a refusal only, a line
a target: the pixels apart, per channel the bytes apart and the largest difference, the box, the
pixels apart in the 4:3 centre and beside it, the first four differing pixels with both values, and
three PNGs beside the log (the held picture, the full one and their difference, 4x smaller). An
equal self-test costs its memcmp.

**The next run must show** (Enhanced, Frame rate 60, the paused first room): `self-test: ...:
equal (SCENE 3042x1440, 0 bytes apart; DISPLAY 3042x1440, 0 bytes apart); the hold on for the
run`, no `shadow command without a depth-stencil target ...` or `draw with a destroyed or unknown
texture` line beside it, no `lists key moved` line at the self-test's frame, then `window: still
scene: H pictures from the held scene (H under a menu)` with H most of the block's paused pictures.
If it still refuses, the two `self-test: SCENE: ...` and `DISPLAY: ...` lines name the channels, the
box and the first pixels, and the three files in the log's folder show where.

## AURA_WORK's clear-only pass, and why its self-test refused

**Why.** On the Pixel 4 XL (Adreno 640, Enhanced at 3040x1440) every hall and boat picture without
an aura object begins with a pass that clears AURA_WORK and stores it (3042x1440 RGBA8, 17.52 MB
stored, no draw), the clear the clear skip left undrawn in the replay before
([WORK_BUFFERS.md](WORK_BUFFERS.md) "The clear skip"). Nothing reads it as cleared content: the
aura's black sprite clears AURA_WORK again before WORK0's sprite reads it. The pending at the first
touch (`port/render/rd_pass_cut.c` `rd__clear_skip_due`) removes it by folding it into that black
sprite's clear, but its start-up self-test (`port/render/rd_clear_due.c`) refused on every device
it ran on, so it stayed off: in every test build's log on the Pixel 4 XL from the first that
had it (`rd: pass cut: the lazy clear pended at the first touch: off for the run (self-test
failed at WORK0 after the first half sprite, texel 0: 08101840 for 04280C60)`) and on lavapipe the
same.

**The cause.** The self-test's half frame: the pending, a sprite over AURA_WORK's left half (the
target's first touch, so the pended clear goes just before it), then WORK0's sprite reading all of
AURA_WORK. The constant read (`port/render/rd_const_read.c`) draws a sprite in a cleared source's
colour when the clear was the action just before the sprite. `pendClear` notes every clear for it
with the actions walked so far, and the list loop pends the due clear after counting the touching
command, so the clear was noted as of the half sprite. WORK0's sprite, the next action, then took
AURA_WORK as the clear's colour (kLazy 10203040 through the grey sprite's MODULATE: 08101840),
where reading it gives the half sprite's green and the clear (04280C60). The pending's own
arithmetic was right (AURA_WORK the same bytes both ways); the constant read was wrong. It came in
with the pending itself (e40a9eed8, the clear skip's lazy clear pended before the first touch,
2026-11-26); the self-test (33caf3074) was the first case with a partial sprite at the touch, so it
refused from its first run.

**The fix.** A clear pended before an action is noted as of the action before it
(`rd__const_note_before`, called by the list loop after the due clear's `pendClear`): the next
action is the touch itself, so a read after a partial draw is not the next action and reads the
target. A clear made by its own action (an RDC_CLEAR, a black sprite the walk makes a clear) is
noted as before. `rd_pass_cut` 2d holds it (the half frame after three aura frames, the pending off
and on: no constant read either way, WORK0 the same bytes); before the fix it failed (`the half
frame's constant reads 0 off, 1 on; WORK0 texel 0 00400080 off, 08101840 on`), and
`rd_pass_cut_const_sabotage` (`ICO_RD_CONST_BEFORE=sabotage`, the note as of the touch again) must
see it fail.

**Pictures outside the self-test.** The wrong note needs the due clear's `pendClear`, which runs
only where the pending is on: never in a release, never where the self-test refused (every run so
far), and in the rc bench's variant row that forces it on. In the game's frames the first touch is
the aura's black sprite, which the walk makes a clear of AURA_WORK, so its own `pendClear` notes
the clear again as of its own action and the wrong note never reaches a read. Measured on
lavapipe at the phone's setting (the drawtrace3 layer, the same flags as the floor's account
above), the build before the fix with the pending forced on (`ICO_RD_CLEAR_DUE=1`) against off: 0
of 17,510,400 bytes differ on worst-43-6148, worst-42-4436 and worst-40-11867. On the phone the
bench row with it forced on differed on 1 pixel in four runs, at the same box as every other
exact row of the same frame in that run (1507,307 or 1456,968): the frame's own intermittent
pixel, not this row.

**Proof after the fix** (lavapipe, the phone's setting, two replays a run, the last picture's
passes from the drawtrace3 layer):

| Frame | Self-test | Passes | Loaded MB | Stored MB | Clear-only passes | Picture against the pending off |
|---|---|---|---|---|---|---|
| worst-43-6148 (hall), on | passed | 18 | 58.02 | 135.11 | 0 | 0 of 17,510,400 bytes differ |
| worst-43-6148, off (`ICO_RD_CLEAR_DUE=0`) | | 19 | 58.02 | 152.63 | 1 | |
| worst-42-4436 (boat), on | passed | 18 | 58.02 | 132.16 | 0 | 0 differ |
| worst-42-4436, off | | 19 | 58.02 | 149.68 | 1 | |
| worst-40-11867 (stage 40), on | passed | 19 | 58.02 | 152.63 | 0 | 0 differ |
| worst-40-11867, off | | 19 | 58.02 | 152.63 | 0 | |

On the hall and the boat the clear-only pass is gone: one pass and 17.52 MB stored fewer a picture,
nothing more loaded. Stage 40's picture has no clear-only pass either way (its replay has no lazy
clear of AURA_WORK at the start), so nothing changes there. The pictures are also the same bytes as
the build before the fix (the pending off by its refused self-test). The self-test's line:
`rd: pass cut: the lazy clear pended at the first touch: on (self-test passed: AURA_WORK 3042x1440
and WORK0 the same bytes after two sequences of the aura's frames replayed back to back both ways,
5 clears pended at the black sprite; a release candidate's default)`. Nothing is priced in time yet: the phone's rows are the
measure.

The rc bench prices it on the phone with a pair in the effects family, forced on and off past the
run's default, each counting the clears it moved in `RdPerfRecord.rowReplaced`
([ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md) "AURA_WORK's clear pended at its first
touch"). It is on in a release candidate where its self-test passes and off in a release until the
owner rules (`RD_CLEAR_DUE_RC_DEFAULT`).
## The letterboxed first room, accounted

**Why.** On the Pixel 4 XL (Adreno 640, Enhanced 3040x1440, Frame rate 60) the first room (stage 3,
"st13b") costs about 20 ms of GPU work a picture in play but 25.5 to 27.2 ms while its opening
cutscene shows the letterbox's bars, against the 22.2 ms that 45 pictures a second allow. The bars
hide 116 of the GS's 448 rows (the game's `gsb_scissorOnDemo`, `ico2/seki/src/GsBase.c`: two
58-line black bars, LERP FIX at the bars' level, which eases to 128 at 2.5 a frame), so the question
was whether the scene under them is drawn and then covered, and whether leaving it out is exact.

**The phone's own figures** (a release candidate's log at Enhanced, Frame rate 60; the window's 10 s
`compare` lines, GPU ms a picture; the letterboxed block had 6 keep frames of 379, the play block
none):

| piece | letterboxed | in play | difference |
|---|---|---|---|
| span | 25.9 | 20.0 | +5.9 |
| list 0 (with the passes before it) | 8.3 | 7.0 | +1.3 |
| list 3 (shadows, fog) | 7.4 | 5.3 | +2.1 |
| list 11 | 3.0 | 0.0 | +3.0 |
| aura | 2.2 | 2.3 | -0.1 |
| reduction | 1.1 | 2.0 | -0.9 |
| crack fill | 2.0 | 1.9 | +0.1 |
| present | 0.6 | 0.7 | -0.1 |
| VU pre-pass | 0.8 | 0.4 | +0.4 |

The same blocks' `perf classes` lines: list 0 134 draws and 13.14 Mpx of pass area letterboxed
against 236 draws and 11.87 Mpx in play; list 3 20 draws against 12; list 11 0.9 passes a picture,
3 draws, 14.5 MB of SCENE's colour loaded and 14.5 MB stored, 3.79 Mpx; `compare`: 18k triangles and
192 draws a picture against 29k and 276, the pre-pass's vertex invocations 10k against 6.4k. The
first letterboxed block (the one holding the stage load, 160 keep frames of 423) has list 11 at 2.1
ms. Every picture of that cutscene logs `rd: fades fold: list 11's last sprites are drawn into
SCENE: two steps between levels on one row after the hardware filter (above 1x)`.

**The pictures on lavapipe** (the phone's capture of the same room: a letterboxed picture with the
fade on, frame 12275; a letterboxed one after it, 12516; one in play, 12621; the phone-matched
setting with `ICO_VK_FAKE_NO_DST=1` and `ICO_RD_AURA_PASTE=band`, drawtrace3's counts of the last
replay; FS = fragment shader invocations; MB = 10^6 bytes):

| pass | letterboxed, fade on | letterboxed, no fade | in play |
|---|---|---|---|
| VU pre-pass, vertices | 13,977 | 8,687 | 3,659 |
| list 0 SCENE (c, d, s CLEAR/STORE, 39.42 MB stored) | 94 draws, 15.29 M FS, 20.29 M passed | 176, 10.99 M, 16.18 M | 201, 6.32 M, 6.74 M |
| shadow count 816x448 | 201,576 FS | 51,304 | 12,944 |
| DATE snapshot (R8) | 3042x1440, 4.38 M | 1219x1440, 1.76 M | 949x1145, 1.09 M |
| list 3 SCENE (loads 39.42, stores 17.52 MB) | 10 draws, 8.68 M FS | 19, 9.39 M | 13, 7.11 M |
| crack fill, aura (paste, FEED128, ROWBOX) | the same in all three: 4.38 M + 4.38 M FS, 17.52 MB stored each | | |
| list 11 SCENE (colour LOAD/STORE 17.52/17.52 MB) | 4 draws, 14.27 M FS | none (folded) | none (folded) |
| reduction, present | 4.38 M FS each, 17.52 MB stored each | | |
| loaded / stored a picture | 75.54 / 170.15 MB, 20 passes | 58.02 / 150.01, 19 | 58.02 / 149.34, 19 |

List 11 in the letterboxed pictures holds the game's last sprites (`rd_replay_tool --list` prints
each screen draw's colour): a full-frame black lerp at As 0 (the dim, Z write on), the brightness
step (white, As 7), the cutscene's fade (black, As 94, in the 12275 picture only) and the two bars
(black, LERP FIX 128, two 58-line bars at the top and the bottom of 448; drawn at this size over 370 of the 1440 rows, 1.13 M texels).
The fades fold (`rd_fades_fold.c`) applies such a run in the reduction where a row has at most one
step between levels above 1x; with the fade on there are two (the fade and the brightness), so the
run is drawn into SCENE in a pass of its own, after the aura's read of SCENE into FEED128 (which
ends the pass before it). That pass is list 11's 3.0 ms on the phone; the reduction is 0.9 ms
cheaper there because it does not apply the steps. Without the fade (12516) the run folds.

**Why the letterboxed room costs more, by piece:**
- list 11's own pass (+3.0 ms on the phone): the fade beside the brightness refuses the fold, so
  SCENE's colour is loaded and stored once more and 14.27 M fragments are drawn (three full-frame
  lerps and the bars);
- list 3 (+2.1 ms): the cutscene's camera puts more shadow on screen: the shadow count 15.6 times
  play's fragments, the DATE snapshot over the whole picture (4.38 M against 1.09 M), the
  composites' and fog's 8.68 M against 7.11 M;
- list 0 (+1.3 ms) with fewer draws (94 against 201): the cutscene's close camera covers the
  picture with large near surfaces, 15.29 M fragments shaded against 6.32 M (2.4 times);
- the VU pre-pass (+0.4 ms): 3.8 times the vertices (the characters close to the camera);
- the reduction (-0.9 ms): the folded steps are not applied there.
The bars themselves save nothing: every pass before list 11 draws all 1440 rows.

**The scene under the bars cannot be left out exactly.** Every pass before list 11 runs over the
bars' rows, which list 11 then covers with black. Leaving those rows out (a scissor, a smaller render
area) would change what the aura reads: its paste reads FEED128, which holds the picture before's
SCENE (all 448 GS rows read into 128, `docs/port/ANDROID_DIAGNOSTICS.md` "the held targets") and is
carried from picture to picture, so the rows under the bars reach the rows next to them through the
paste's bilinear reach, further each picture. The aura runs in every picture of this room (2.2 ms
in play and letterboxed alike), so the cut would hold in no picture here; it is not built. The shadow
levels (SHADOW2 at an eighth of the GS rows, bilinear) and the crack fill also read across the bars'
edges, a margin of about 10 GS rows.

**Folding the fade too is not exact.** The fold applies each step after the reduction's sample;
under the default fixed-function blend that is the blender's level within one (VD-27 in
[DIVERGENCES.md](DIVERGENCES.md)), and VD-27 takes one step between levels a row for that reason. Two
would be a wider divergence: an owner's decision, not built here.

## List 11's dead last sprites

**What.** Where the fades fold is refused and list 11's run is drawn, its first sprite in these
pictures is the dim at As 0: a lerp of factor 0 leaves SCENE's colour as it was
(`(Cs - Cd) * 0 >> 7 + Cd = Cd` under the GS's floor, `Cs * 0 + Cd * 1` under the blender) and
writes SCENE's alpha, which the brightness, drawn over every row right after it, writes again. It
is drawn for nothing: 4.38 M fragments in list 11's pass.

**The rule** (`rd_fold_dead.c` `rd__fold_dead_mask`, on the run as the fold's plan read it: each
sprite into SCENE, untextured, one colour, a lerp of factor at most 0x80, the colour mask whole, no
alpha test that can fail, no DATE, no AA1, no Z test, the scissor the whole target, every row or a
bar of the one height; a Z write only where the fold's own rule makes it dead): a sprite is dead
when its factor is 0 (or a later sprite of the run at 0x80 covers its rows) and a later sprite of
the run covers its rows (it writes their alpha again; the run's sprites take the source's alpha or
FIX, none reads SCENE's). The plan (`rd__fades_fold_plan`) fills the dead sprites' ordinals on a
rounding refusal; `rd__fades_fold_skip` leaves them out of the walk and of the store plan's scan.
On by default; `ICO_RD_FOLD_DEAD=0` draws them and `=sabotage` takes every factor-0 sprite (tests
only, no config key). Log: `rd: fold dead: N of list 11's last sprites left out where the fades fold
was refused ...` (once), the 10 s `window: fold dead: D of list 11's last sprites left out over R
runs the fades fold refused; drawn: A (its colour changes SCENE), B (no later sprite writes its
rows' alpha again)`, and `rd_replay_tool --stats`' `fold dead on: ...`.

**Proof.** `rd_fold_dead_test`: 400,000 random runs (up to 8 sprites, factors 0, 0x80 and between,
full-frame and bars) applied to a texel on each kind of row under the GS's floor and the blender's
nearest level, whole and without the dead sprites: 263,127 runs with dead sprites (688,564
sprites), 0 differ, in 0.2 s; the cutscene's own run (dim, brightness, fade, bars) gives the dim
alone. The sabotage twin (`--sabotage`: every factor-0 sprite taken) differs in 136,453 runs. On
lavapipe in the phone-matched setting, on against `ICO_RD_FOLD_DEAD=0`: the letterboxed picture
with the fade (12275) the same PNG bytes, list 11's pass 3 draws and 9.89 M fragments against 4
and 14.27 M (4.38 M fewer, the same 17.52 MB loaded and stored); the in-play picture (12621) the same
bytes, nothing taken (its run folds). The rc bench offers a row pair where the frame's list 11 has a
factor-0 lerp on SCENE: `list 11's dead last sprites (...) left out where the fades fold is refused:
on` and `...: off (drawn)`, each adding the dead sprites it left out or kept to rowReplaced. On the 12275 picture (lavapipe, `--bench 1 --bench-candidates`) both rows ran: 138 draws on against 139 off, each "replaced 1 draws by its own body", the picture check 4 pictures compared and 0 differing. No phone price yet.

**Left.** List 11's pass itself (SCENE loaded and stored, the brightness, the fade and the bars)
stays while the fade is on; lists 0 and 3 and the pre-pass are the cutscene's own content (more of
the room near the camera, more shadow), with no unread work found in this account.

## The boat's stacked sheets, accounted for a fold

**Why.** On the boat (stage 42) the premultiplied sheets of lists 4-6 shade 26 to 30 M fragments
a picture on the 4.38 M pixel target ("The boat's sheets, accounted" above), and neither cutting
their per-fragment work (float, the zero-term discard) nor leaving faint ones out moved the
phone's time. What is left is the number of layers. The question here: can consecutive sheets
be drawn as one draw whose fragment adds all of their terms at once, and how much of the stack
would that take.

**Method.** `rd_replay_tool --no-device --sheet-tris 3042x1440` (the CPU model of
`rd_replay_sheettri.c`: each candidate's triangles through the VU's CPU oracle to SCENE texels
with the GPU's fill rule, and SCENE's depth from lists 0-3's writers) groups the candidates into
runs: consecutive in the command stream, one texture and texture function, one program and list,
and no action between them that the account does not take (state deltas only). Per run it
prints the fragments, those passing GEQUAL on the CPU depth, the union of the footprints, the
pixels where some layers pass and some fail, and the layers a pixel; per member its vertex
colours, its corners' w and GS Z, and how far its triangles' UV maps miss one affine map.

**The account** (worst-42-4436 / at-42-4443; fragments rasterised, before the depth test):
- One run holds almost all of it: the 21 `fog1` sheets, commands 5:212 to 5:432, one 64x64
  texture, MODULATE, with only state deltas between them (the blend's FIX changes per sheet: 50
  24 52 68 64 38 13 21 8 21 24 24 36 52 68 64 38 13 21 8 21 on 4436). 30.71 M / 30.94 M
  fragments, 26.15 M / 27.04 M passing GEQUAL; their union is the whole target, 4,380,480 pixels
  (the first sheet covers it). Layers a pixel that pass, 4436: 2 478,469; 3 419,282; 4 519,908;
  5 747,990; 6 352,991; 7 543,216; 8 or more 1,318,624 (a mean of 5.97; 6.17 on 4443).
- The depth splits the stack: on 1.74 M / 1.78 M pixels (11.5 M fragments) some layers pass
  and some fail. Each `fog1` sheet lies at one GS Z with its corners at one w (a plane facing
  the camera), so a layer passes exactly where its Z is at least the stored depth.
- The other runs are small or hidden: the window fog (9 sheets, 0.20 M, about 5 k passing),
  `st24a_bub` (0.75 to 0.89 M, 25 to 40 k passing), and the three `cloud` sheets (10.7 to 10.9 M,
  none passing: the depth test before the shader takes them). On the horsemen's worst-41-3023
  the only run is the clouds (12.4 M, none passing); on stage 40's worst-40-11867 the largest
  runs (`st13_deja5` 8.76 M, `rain` 4.91 M) pass nowhere and the passing ones are single
  sheets. A fold is a boat measure.

**The arithmetic is exact.** The premultiplied entries (vu_common.hlsli `vu_dual_out_f`,
DF_PREMUL) compute each channel's term as the integer `p = min(floor(Cs FIX / 128), 255)` and
the blend ONE, ONE adds `p / 255` to the 8-bit target: an integer add, clamped at 255. A fold
that sums the passing layers' integer terms and adds the sum once ends at
`min(d + sum, 255)`, and the layers one by one end at the same value for every stack: every term
is at least 0, so once a step clamps every later one stays at 255 (`min(min(a + b, 255) + c,
255) = min(a + b + c, 255)` for b, c >= 0). The clamp needs no model of the destination and no
group has to be refused for it. Summing the real products and rounding once instead would
differ by up to n - 1 levels for n layers with truncation (each layer's lost fraction is below
1) and up to ceil(n / 2) rounding to nearest; the fold avoids that by keeping each layer's floor.
`rd_sheet_fold.h` is this model, with its unit test and sabotage twin (`rd_sheet_fold`,
`rd_sheet_fold_sabotage`: 200,000 random stacks, the same bytes; the single rounding caught,
up to 18 levels apart).

**The attributes are not.** Each layer's Cs is the texture's bilinear sample at the UV the GPU
interpolates across that layer's own triangle, times the vertex colour interpolated and rounded
to an integer. The account shows both vary across a sheet: the vertex colours differ (the
largest 63), and the UV maps of one sheet's 8 triangles miss a single affine map by up to 0.024
texels (the corners are snapped to the GS's 1/16 pixel, the UVs are not), about one SCENE pixel
at this scale. A fold must therefore evaluate each layer per triangle (its edge functions, its
UV and colour planes), and even then its float arithmetic is not the rasteriser's: where an
interpolated UV sits at a filter weight's step or a colour at a rounding step, the term can
differ by a level, and at a sheet's edge the fold's inside test is not the rasteriser's fill
rule (the `fog1` variants at FIX 64 to 77 have non-zero texels at the border). Byte identity
cannot be proved on the CPU, so the fold is the bounded form: a reversible item, allowed where
the measured picture differs from today's by at most 2 levels everywhere.

**The depth in the fold.** With the stored depth, each layer's test is one compare per pixel
against its Z. The fog's read-only depth pass (`rd_fog_ro.c`: SCENE's pass begun with its depth
read-only, the fog sampling it in place, the draws after the fog staying in that pass) is the
place: the fold samples the depth there and draws at the run's largest Z with GEQUAL, so the
early test still drops pixels that every layer fails. Without it a fold could take only the
pixels where every layer passes, which on the boat leaves out 1.74 M to 1.78 M pixels and needs
a depth bound the runtime does not have; that form is not proposed.

**What a fold would take** (counts, not times): on 4436 one draw of up to 4,380,480 fragments
in place of 19 draws of 30.71 M rasterised and 26.15 M shaded; the texture reads stay about the
same (one per passing layer a pixel), the blends and fragment launches fall to one a pixel.
Whether the phone gains depends on what the 0.36 ns a fragment is spent on, which the zero-term
discard (blend and write saved, no gain) narrows but does not settle: the phone prices it.

**The fold's form, chosen by reads a fragment.** `rd_replay_tool --sheet-tris` prints, for each
run of 4 or more sheets, a `fold design` line per form (`port/render/tools/rd_replay_folddesign.c`,
CPU raster and CPU depth as above, 3042 x 1440). A fold that tests each layer's depth before its
tap reads the texture once a passing layer whatever its form; the forms differ in the layers a
fragment visits, the fragments shaded and the blended passes. On the run 5:212..432:

| Form | worst-42-4436 | at-42-4443 |
|---|---|---|
| ideal (taps = passing layers), mean / max | 5.97 / 14 | 6.17 / 13 |
| taps a 64-lane wave issues (8 x 8 blocks, the branch skipping failing layers) | 6.02 / 14 | 6.22 / 13 |
| (a) tiles 64 x 64: loop mean / max, draws | 7.37 / 14, 1104 | 7.43 / 14, 1104 |
| (a) tiles 128 x 128 | 7.74 / 14, 288 | 7.83 / 14, 288 |
| (a) tiles 256 x 256 | 8.44 / 14, 72 | 8.63 / 14, 72 |
| (b) sub-runs of 6: loop, blended passes a texel | 20.65 / 21, 3.89 | 20.82 / 21, 3.94 |
| (c) per-texel mask: loop (+1 mask read) | 7.01 / 14 | 7.06 / 13 |

Histograms (4436, taps a wave issues): 2: 471,040, 3: 413,824, 4: 510,912, 5: 741,472, 6:
351,712, 7: 541,504, 8: 547,456, 9 or more: 802,560 fragments. The branch costs almost nothing
(6.02 against 5.97: a layer's depth edge is coherent over a block). Sub-runs (b) lose: each
sheet's box spans most of the target, so every sub-run's box is the whole target (4 blended
full-target passes at K = 6, a loop of 20.65). A per-texel mask (c) visits the fewest layers but
needs a 4.38 M texel mask a picture from the CPU. The form chosen is (c) at tile grain: one draw
over the run's box, one read a fragment of a small table (a 32-bit layer mask a 64 x 64 tile,
48 x 23 texels at 3040 x 1440) built on the CPU from the layers' screen boxes, the loop over the
mask's set bits (7.37 a fragment), a depth compare a layer before its tap (6.02 taps a wave).
Per the phone's rows ("priced" below) a full-target draw of 6 taps with the depth read gained 4.2
and 6.0 ms and 12 taps came out inside noise; no time is predicted for this form.

**The gate (CPU, no depth).** The renderer knows a run's layers and their screen boxes, not the
depth. The rule: at least 8 layers, the boxes' summed area at least 4 times their union's, and
the union at least half the target. Measured inputs: 4436 21 layers, 8.30 (union the whole
target): taken; 4443 21 layers, 8.53: taken; at-42-4534's longest run (the bubble sheets, 32 or
more layers) 1.97 over 1.38 M texels: left as today (its passing layers a texel 0.09, the phone's
knock-out gained nothing there); the window fog run (9 layers) 1.64: left; worst-41-3023 has no run
of 4 or more (the clouds are 3 sheets): nothing to take.

**Exactness.** The arithmetic is exact (the model above). The inputs are not: the fold computes a
layer's UV and colour from planes the CPU makes from its corners, the rasteriser interpolates
them itself, and a rounding step (the colour's `floor(c + 0.5)`, a filter weight) can land on the
other side for one layer at one texel. A conservative bound counts one level a layer where that
can happen: with 6 passing layers that is 6 levels, above the 2-level budget, so a strictly
conservative CPU bound refuses every group of more than 2 layers. The fold can therefore only be
held to the measured picture (lavapipe against the sequential draws on the boat frames, a device
self-test on a synthetic stack), an owner's ruling.

**Not built.** The GPU fold (its entry, the per-triangle planes, the tile mask, its self-test,
its bench rows) is not in the tree; the account, the design measure, the model and its tests are.

## The boat's stacked sheets, priced

**Why.** A GPU fold of the boat's 21 `fog1` sheets ("The boat's stacked sheets, accounted for a
fold" above) cuts the fragments from 26 to 27 M to 4.4 M a picture but makes each fragment do up
to 21 texture reads and a depth read. On the Pixel 4 XL per-fragment arithmetic and discards
priced as free and vertex-stage reads as ruinous; nothing measured says what 21 reads a pixel
cost there. Building the fold is large, so its cost is bracketed on the phone first by rows that
change the picture (priced, never a default).

**The rows** (`rd_sheet_price.c`, `rd_sheet_price.h`; the adreno family of the rc bench, run only
where the host's ROWS names them: `bench-run ROWS=sheet_fold`, or `ICO_RD_BENCH_ROWS=sheet_fold`
on `rd_replay_tool --bench`). Each acts on the frame's longest run of stacked additive sheets,
found by rule from the frame's state walk: consecutive list 4-6 MESH draws on SCENE drawn as Cs
FIX + Cd (ABE, no PABE, no DATE, no PRIM.AA1, COLCLAMP, textured) of one list, one texture and
one texture function, with only state commands between them, at least 4 of them. On
worst-42-4436 that is 5:212..432, the 21 `fog1` sheets. Each row counts in `rowReplaced` the
run's members it replaced or changed (20 on worst-42-4436: one member is left out before the row's hook by a rule ahead of it in the
VU draw, the zero cut's or the additive sheets'; which one was not pinned).

| row | what it draws in the run's place | prices |
|---|---|---|
| "sheet fold: the run of stacked sheets not drawn" | nothing | all the run costs: the upper bound of any gain |
| "... one full-target draw of 1 bilinear tap" | one draw over SCENE through `adreno_fold_ps`, N = 1 | a full-target draw's own cost in that place |
| "... 6 / 12 / 21 bilinear taps summed" | the same, N = 6, 12, 21 | the cost a tap a pixel |
| "... one draw of 6 / 21 taps, SCENE's depth and 6 / 21 compares" | N = 6, 21 plus one load of SCENE's depth and N compares | the depth read and the per-layer tests |
| "sheet fold: the run drawn with a 1 x 1 texture" | the 21 draws as today, their texture the renderer's 1x1 dummy | the texture read's share of today's cost |
| "sheet fold: the run drawn with its blend off" | the 21 draws as today with ABE off | the blend's share (the draws take the unblended entries' keys) |

The fold's draw (`adreno_fold_ps` in `adreno_probe.hlsl`, the slot `fog_float_ps` freed) is
made at the run's first member, in the pass that member draws in, SCENE's depth attached with
the test ALWAYS and no write, blended ONE / ONE. Per layer it takes one bilinear tap of the
run's texture at its own affine map of the pixel (computed in the fragment stage, the texture spanning about
the whole target once, as the run's first sheet does), the term min(floor(T C / 128), 255) then
floor(term FIX / 128) as the premultiplied entries floor it, and sums them, clamped once; the
depth rows read SCENE's depth once and select each layer's term by Z_i >= D, every tap still
made. The loop is over a run-time count, as a fold over a layer list would be. No vertex-stage
read.

**The depth.** The depth rows sample SCENE's depth inside its pass, which the fog's read-only
depth pass (`rd_fog_ro.c`) allows: there the depth is bound read-only and may be sampled. On
worst-42-4436 the boat's list 5 runs inside that pass (the fog's "here" form at command 18:
nothing between the fog and the run ends it). On the phone the same build's start says "fog in
place: on (self-test passed ...)", but its "here" line is said once a run and on the phone's
rc logs it was said before the boat's picture was benched, so the phone's logs do not show the
boat's list 5 in that pass; the row's own line does (`in the fog's read-only depth pass`, or
`no draw: the pass at command 5:212 is not the fog's read-only depth pass`, with the run still
left out, so that row then reads as the knock-out).

**Lavapipe** (worst-42-4436, PIXELCOST's phone-matched setting with `ICO_VK_FAKE_NO_DST=1` and
`ICO_RD_AURA_PASTE=band`, `--bench 1`): 10 of 10 variants ran, each row's line said what it drew
("adreno_fold_ps with 21 taps, SCENE's depth and the compares drawn over SCENE 3042x1440 in place
of the run 5:212..432 (21 sheets, texture the run's 64x64), in the fog's read-only depth pass"),
each counted 20 draws replaced, the picture after the bench the same bytes as before it.
Lavapipe's times are not the phone's and are not quoted.

**What the phone's numbers will mean** (B the baseline, K the knock-out, F_N and Z_N the fold
rows, T and A the 1x1 texture and blend-off rows; each a GPU time from the same run):
- B - K is what the run costs today and bounds every gain; a fold saves B - K less its own cost.
- F_1 - K is one full-target draw's fixed cost in that pass; (F_21 - F_1) / 20 the cost a tap a
  pixel; Z_N - F_N the depth read and N compares.
- The fold the boat needs is the depth form: a layer passes only where its Z is at least the
  stored depth, and 1.74 M of the pixels have layers on both sides. Over the whole target with
  every layer in the loop that is 21 layers a pixel: Z_21. The probe does less than the real
  fold (no edge tests or per-triangle UV and colour planes, one affine map a layer) and more
  (every tap made where the real one could skip a failing layer's read), so Z_21 is its price
  within that difference, not a bound either way.
- With a per-tile layer list: the CPU knows each layer's triangles, so for each tile of the
  target (say 64x64 SCENE texels, 48 x 23 tiles) it can make a mask of the layers whose
  triangles touch the tile, passed as a small R32_UINT texture (or a buffer) read once per
  fragment; the loop then walks the set bits, the same count for every pixel of a tile (no
  divergence within a tile). Its extra cost is one integer load a fragment from a table of about
  a thousand texels (cached) and a bit walk; its layer count is the tile's, at least the pixels'
  rasterised count, which on worst-42-4436 averages 7.0 (30.71 M over 4.38 M; 5.97 passing). So
  its price lies near Z_6 to Z_12 plus that load, not Z_21.
- T and A split today's B - K: if B - T is most of B - K the texture reads carry the run, and a
  fold that makes as many reads (or more: 21 at every pixel against about 6 to 7 today) cannot
  gain; if neither T nor A moves much, the cost is the fragments themselves (launch, raster,
  depth test), which is what a fold removes.

**The decision rule** (no time predicted; "clearly below" means outside the baseline's quartiles
with every round the same sign, as the bench line reports it):
1. If K is not clearly below B, the run costs nothing measurable: no fold.
2. If Z_21 is clearly below B, the whole-target fold pays; build it as designed above (the
   per-triangle form, its self-test within 2 levels).
3. Else if Z_6 is clearly below B (and Z_12 at most near B), only the per-tile fold can pay:
   build that form, its layer mask from the CPU's triangle boxes, and price it on its own row
   before anything else.
4. Else (Z_6 at or above B) a fold of this kind does not pay on this GPU; the remaining cost is
   in the layers' own reads or the target's pass, which T, A and K - F_1 say.

Tests: `rd_sheet_price` (the run finder on synthetic streams and the rows' words). The rows are
priced, so no picture is compared; the lavapipe run above is by hand.
## The glow's paste over its rows

**Account.** In a lamps picture (the opening's lamps, the light plan's LAMPS form,
`rd_glow_light.c`) the glow is a chain of eight passes after list 3; on the Pixel 4 XL's setting
(Enhanced, 3042 x 1440, lavapipe with the phone's limits and no dual-source blending, the pass
area on as on a tiler) on the worst opening picture (frame 1151 of the rc's worst run):

| pass | target, size | load / store | fragments | bytes the pass changes |
|---|---|---|---|---|
| lamps | WORK2 3042 x 1440 (colour CLEAR, depth LOAD) | 17.52 / 17.52 MB | 34,018 (6 draws) | rows 0 to 583, columns 112 to 2982: 33,836 texels not 0 |
| reduction rows | ROWBOX 408 x 1440 | CLEAR / 2.35 MB | 248,064 | the lamps' band (the glow band's) |
| reduction sum, blur pairs, eye blur, alpha | WORK0, WORK1, WORK3 408 x 128 | 0.21 to 0.42 MB each | 52,224 each | WORK0 rows 0 to 38 (1,499 texels); WORK3 rows 0 to 38, columns 12 to 291 (1,634 texels) |
| paste | SCENE 3042 x 1440 | 17.52 / 17.52 MB | 4,380,480 (3 draws) | RGB: rows 0 to 440, columns 84 to 2179, 145,396 texels; alpha: every texel |

The other two pictures: frame 952, WORK2 rows 0 to 809, WORK0 0 to 71, WORK3 0 to 72, the paste
changing SCENE's RGB on rows 0 to 824 (779,890 texels); frame 1196, WORK2 rows 0 to 1181, WORK0 0
to 106, WORK3 0 to 107, SCENE rows 0 to 1220 (625,304 texels). So the paste, the chain's largest
pass, loads and stores the whole of SCENE and runs a fragment on every texel for a glow that lies in
the rows around the lamps. The eye blur WORK0 -> WORK3 has no blend (ABE 0): it writes all of
WORK3, which is not a running average of earlier pictures.

**The rule** (`rd_glow_rows.c` `rd__glow_rows_bound`, on the CPU before the paste's pass begins,
from the commands alone): WORK2 is cleared and the lamps draw only inside their screen boxes
(`rd__lamps_lit_rows`), so every other row of WORK2 is 0. Each stage's sprite writes a row from
the source rows its UVs reach over that row, one GS texel more on each side (the above-1x box and
the bilinear read inside it): the reduction from WORK2, the glow blur's down pass from the rows of
its taps as uploaded (`rd_glow_blur.c`'s table; the two rows around each tap, with 1/64 of a texel
of slack unless WORK0's and WORK1's heights are powers of two, where every coordinate is exact; a
tap past WORK0's rows reads WORK1's own rows and makes its row lit), the eye blur from WORK0, the
paste from WORK3 with SCENE's rows widened by one each side. CLAMP clamps a window to the source's
rows; REPEAT does the same where the window stays inside one period of the TEX0 height (the
reduction reads WORK2's 1440 rows under a period of 1646), else the source counts as lit. Zero in
gives zero out at every stage (the blur's `max(sum * gain - loss - lc, 0)`), and the paste adds
`Cs * 128 >> 7` to SCENE, so outside the bound SCENE's RGB is as it was. The paste also writes
SCENE's alpha everywhere (WORK3's, 0); in the LAMPS form no command reads SCENE's alpha after the
paste (the light plan's scan refuses the plan otherwise), and the next frame's list 0 clears SCENE,
so the alpha left outside is never read. It is not rewritten on the port's own output either: a
pass dump at the end of frame 1151 shows SCENE's alpha below the area as list 3 left it (4) where
the whole paste leaves 0 (2,140,160 texels, rows 736 to 1439), every other target and every RGB
byte the same. The bound becomes the paste pass's render area
(`rd_pass_area.c`, every column, tile-aligned), where the pass area is on (the tile classes); the
RHI cuts the scissor to it, so the rows outside are neither drawn, loaded nor stored. Refused, the
pass whole and counted: not a LAMPS picture or WORK2's rows unknown, a stage of another form (a
scale on WORK0 or WORK3, a rect short of its target's rows), the blur pairs not drawn by the glow
blur, the paste deferred, the bound every row, and the pass's other draws reaching every tile
row (list 11's dim or fade drawn in the same pass: the pass area's union; counted when the pass
begins). On by default; `ICO_RD_GLOW_ROWS=0` keeps the pass
whole and `=sabotage` drops the first half of the bound's rows (tests only, no config key). Log: `rd: glow
rows: the glow's paste over SCENE's rows A to B of N alone ...` (once), the 10 s `window: glow
rows: T of N glow pastes over their rows (K of A SCENE rows kept), W whole (... off, ... not a
lamps picture, ... form, ... blur, ... late, ... every row, ... its pass)`, and `rd_replay_tool --stats`' `glow
rows on: ...`.

**Proof.** `rd_glow_rows_test`: the bound against a row model of the chain (the reduction's box
over each row's footprint, the taps with stale WORK1 rows, the bilinear at each pixel's centre and
corners, CLAMP and REPEAT) on 3000 synthetic lamp sets: every model-lit SCENE row inside the bound,
1613 cases with rows left out, 1387 whole; the sabotage twin (every window one source texel
narrower, no slack) caught in 1548 of 1548 cases where it could be; under a second. On lavapipe in
the phone-matched setting, on against `ICO_RD_GLOW_ROWS=0`:

| picture | the bound (SCENE rows) | the paste's area | its fragments, on / off | its load + store, on / off | removed | the picture |
|---|---|---|---|---|---|---|
| 1151 | 0 to 730 (glow changes 0 to 440) | 3042 x 736 | 2,238,912 / 4,380,480 | 17.92 / 35.04 MB | 2,141,568 fragments, 17.12 MB | the same bytes |
| 952 | 0 to 956 (changes 0 to 824) | 3042 x 960 | 2,920,320 / 4,380,480 | 23.36 / 35.04 MB | 1,460,160 fragments, 11.68 MB | the same bytes |
| 1196 | 0 to 1340 (changes 0 to 1220) | 3042 x 1344 | 4,088,448 / 4,380,480 | 32.70 / 35.04 MB | 292,032 fragments, 2.34 MB | the same bytes |

Pass dumps of 1151, on against off: every target the same bytes but SCENE's alpha below the
area (above). Every other pass is unchanged (the same draws, passes and fragments); the picture's total goes from
76.27 MB loaded and 154.54 MB stored to 67.70 and 145.97 (1151), 70.43 and 148.70 (952), 75.10 and
153.37 (1196). Each pass's numbers are from a draw trace of the replay (the pass's area, its
fragments and its attachments' load and store); the pictures were compared byte for byte, on
against off and against the build before the change.

`rd_glow_rows_ab` (the fixtures of `lists/glow_rows.txt` at the Pixel 4 XL's setting, the pass
area on; the opening's fixture with list 11's dim and fade left out, `--nop 11:26,11:61`, so
the paste's pass ends at the paste: drawn, they reach every tile row and the title's pass stays
whole, counted as its pass) finds every pass-dump PNG and the picture byte for byte (SCENE in RGB) and the same passes and draws;
`rd_glow_rows_sabotage` finds a picture apart. The rc bench offers a row pair in the glow family
where the frame has a paste on the glow chain: `the glow's paste onto SCENE over the rows its glow
can reach in a lamps picture (...): on` and `the glow's paste over its rows: off (the pass whole)`,
each adding to rowReplaced the pastes it turned (on: a pass begun over the bound; off: a paste
with a bound, kept whole). No phone price yet.

**Left.** The lamps' own pass on WORK2 over its area (`RD_LAMPS_AREA`) stays off on the Qualcomm
class by its own rule; ROWBOX's clear stays whole; the chain's small passes on WORK0, WORK1 and
WORK3 (0.2 to 0.4 MB each) are not cut. The bound is in rows only: the paste's columns (84 to
2179 of 3042 on frame 1151) are not cut, and its rows are the chain's reach, wider than the rows
the glow changes (0 to 730 kept for 0 to 440 changed on frame 1151).

## The shadow chain's passes over the volumes' box (not built)

**The question.** On the Pixel 4 XL the shadows cost 5 to 7.5 ms a picture in the lamps scene; a
tiler pays a full-target pass for its tile loads and stores and full-screen layers. Would the
shadow chain's passes, each limited to the tile-aligned box where it can change anything (known on
the CPU from the same picture's commands before the passes are drawn), load, store and rasterise
less?

**The passes as drawn** (the replay tool on lavapipe at the phone's setting: Enhanced, 3042 x
1440, the Qualcomm profile with no dual-source blending, the shadow volumes in the scene's pass,
the shadow box, rects, DATE area and pass area on; the last of two replays, each pass's render area
and load and store ops and each draw's scissor and occlusion count from a Vulkan layer). On every
frame the chain is the same seven passes:

| pass | target, size | render area | load / store | fragments |
|---|---|---|---|---|
| list 0 (the volumes drawn at its end) | SCENE 3042 x 1440, colour RGBA8, depth D32F, stencil S8 | whole | colour, depth and stencil CLEAR / STORE (17.52, 17.52 and 4.38 MB stored) | the volumes' stencil draws (accounted in "The shadow volumes, accounted") |
| the count | 816 x 448 RGBA8 | whole | CLEAR / STORE 1.46 MB; SCENE's stencil read as a texture (4.38 MB) | 18,496 to 365,568 |
| the levels | SHADOW0-2: 408 x 256, 204 x 128, 102 x 64 | whole | LOAD / STORE 0.42, 0.10, 0.03 MB | 137,088 |
| the DATE snapshot | R8 3042 x 1440 | whole on every frame below | DONT_CARE / STORE 4.38 MB; SCENE's colour read as a texture (17.52 MB) | 4,380,480 |
| the composites (with lists 4-6) | SCENE | whole (the fog and lists 4-6 share the pass) | colour, depth, stencil LOAD (17.52, 17.52, 4.38 MB) / colour STORE | below |

The volumes have no pass of their own: they are drawn at the end of list 0's pass, whose stencil
clear is part of that pass's CLEAR (no extra load or store). The two shadow-only full-target passes
are therefore the DATE snapshot's (one byte a texel) and, as a break, the end of SCENE's pass for
the count and the snapshot and its second begin for the composites.

**The boxes.** The count's box is the volumes' triangles clipped to the picture
(`rd_shadow_box.c`, `rd_sb_extent_add_tri`: from the strips' vertices the replay already
converts on the CPU, the same picture, exact; nothing is read back), on the count's 816 x 448:

| frame | count's box (GS pixels) | share of the target | composites: rasterised / kept | their rects' hull | hull of the rects with a kept fragment | rasterised in rects with none kept |
|---|---|---|---|---|---|---|
| lamps, 1151 | 0..815 x 0..447 | 100 % | 13,141,440 / 8,614,917 | whole | whole | 0 |
| lamps, 952 | 0..815 x 0..447 | 100 % | 13,141,440 / 3,815,537 | whole | whole | 0 |
| lamps, 1196 | 0..815 x 0..447 | 100 % | 13,141,440 / 7,753,540 | whole | whole | 0 |
| hall 43, 6148 | 151..815 x 97..447 | 64 % | 11,603,046 / 1,442,007 | whole | 0..3042 x 231..1440 (84 %) | 1,761,474 |
| hall 45, 9858 | 9..749 x 65..447 | 78 % | 9,145,380 / 211,282 | whole | 0..2121 x 0..1440 (70 %) | 1,447,215 |
| hall 43, 6185 | 140..815 x 95..447 | 65 % | 11,814,240 / 1,501,427 | whole | 0..3042 x 206..1440 (86 %) | 1,768,650 |
| hall 45, 9908 | 122,507 GS pixels | 34 % | 4,656,509 / 29,184 | whole | 831..2924 x 0..1440 (69 %) | 2,052,558 |
| stage 40, 11867 | 50..815 x 0..447 | 94 % | 13,098,240 / 2,489,753 | whole | whole | 116,640 |

Kept = lavapipe's fragment shader invocations of the composites' entry, which count the
fragments not discarded (every composite draw's count equals its occlusion samples). On the lamps pictures the volumes cover the whole
target, and on stage 40 94 % of it (the count's box reaching its top, bottom and right edges): every volume strip's own box there runs to the picture's edges ("The shadow volumes,
accounted": strip 0's box is 0,0-3041,1439). So in the scene where the shadows cost most, every
shadow pass already covers exactly the box where it can change anything, and a render area or
scissor cuts nothing.

On the halls the count's box is 34 % to 78 % of the target, but the composites' rects' hull is the
whole target: the count's box reaches the count's last row (447) and the levels and composites
read under REPEAT, so the box's margin (`RD_SB_TEX_MARGIN`, three source texels, to cover the
bilinear taps, the B-spline's and the above-1x snap in every mode) wraps over the edge and maps a
copy of the box to the top and left of the picture. Those rects keep no fragment on these frames
(the taps there weigh texels that are 0). Their DATE snapshot (`rd_date_area.c`) takes the
composites' box, so it stays whole too.

**What an exact cut would remove, at most.** On the halls only: the composites' rects that keep
nothing (1.45 M to 2.05 M rasterised fragments of 4.66 M to 11.81 M; 0.12 M on stage 40, 0 on the
lamps) and the DATE snapshot's tiles outside the hull of the rects that keep something (at most 14
% to 31 % of its 4.38 MB store and 4.38 M fragments). Both need a footprint tighter than the three-texel margin that is still
proven for every mode the margin covers. The phone has priced the whole snapshot pass inside
noise ("list 3: the DATE snapshot's pass not drawn", +0.10 hall 43, -0.59 hall 45, -1.72 stage 40,
on the phone's bench), so its tiles are not where the shadows' milliseconds are. Nothing was
built.

**What would cut the shadow passes instead.**
- The break. SCENE's pass ends at the volumes because the count reads the stencil and the DATE
  snapshot reads SCENE's alpha as textures, and begins again for the composites: SCENE's colour
  and depth stored and loaded again (17.52 + 17.52 MB each way) and its stencil stored for the
  count and loaded again (4.38 MB each way) though the composites do not test it. The phone's row
  "list 3: SCENE's pass ended and begun once more after the composites (priced)" (+1.11, +2.35,
  +5.20 picture on hall 43, hall 45 and stage 40 on the phone's bench) prices one such break. Removing it
  needs the count and the DATE test inside the open pass (a local read the Adreno 640's profile
  does not have: "local read no"), so it is not a render-area cut.
- The second pass's stencil load: the composites' pass loads SCENE's stencil and stores it with
  STORE_OP_NONE; where nothing in that pass tests the stencil its load could be DONT_CARE (4.38
  MB a picture). Not checked here which later draws of lists 4-6 test it.
- The composites' layers on the lamps pictures: three whole-target layers (13.14 M rasterised
  fragments, 29 to 66 % kept) by construction of the game's three levels; the one-draw form was
  priced with no gain ("A shadow's three composites as one draw").

**Not checked here.** Original, desktop and Mali's single passes were not replayed: the account
stops at the boxes, which do not depend on the device.

The probe rows of one full-target draw of N taps (`adreno_fold_ps`, with and without the depth
read) are retired: the fold itself ("The boat's stacked sheets folded" below) took their
module's slot, and its own row pair prices it. The knock-out, 1x1 texture and blend-off rows
stay, with the run finder, which the fold shares.

## The boat's stacked sheets folded

**What.** `port/render/rd_sheet_fold_draw.c` (`rd_sheet_fold_draw.h`) draws the frame's longest
run of stacked additive sheets (the price rows' finder above) as one draw through
`sheet_fold_ps` (`port/shaders/sheet_fold.hlsl`, the slot `RD_FS_ADR_FOLD`). (This paragraph
describes the earlier form, now the bench's TABLE variant; the default is "The lean form" below.)
Before the replay's
passes (with the ring's estimate, uploaded with the late uploads) the CPU builds a table
(`RGBA32_UINT`, 131 x 96 texels): per folded layer its GS Z, FIX, depth test and texture
function, its GS box and an anchor, and per triangle (the corners through
`vu1ref_region_position` on the 12.4 grid, as the VU programs place them) its three edge
functions with the top-left rule's bits and its colour and STQ planes, all in GS pixels from the
layer's anchor; after the layers, a 32-bit layer mask per tile of 16 GS pixels (doubled until the
grid fits) naming the layers whose box touches the tile. At the first folded member the replay
reaches, the fold is drawn once over the members' scissor, blended ONE / ONE, test ALWAYS, no
write. A fragment finds its GS position as the VU pixel side places the planes' corners, reads
the mask of the tile its 2 x 2 quad's first texel lies in (each box widened up and left by two
texels in the mask for it), and for each layer named: the layer's box, its depth test against
SCENE's depth (`gs_depth` of its one Z, as the members' corners have it), the triangle that holds
the pixel, the colour's integer from its plane, one tap of the run's texture through the members'
sampler at S/Q, T/Q, MODULATE (or DECAL) and the GS's premultiplied term; the terms are summed
and the sum clamped once (`rd_sheet_fold.c`: the same bytes as the terms added one by one). The
tap is an implicit `Sample`, taken for every layer the quad's mask names whether or not the pixel
passes (the term is added only where it does), so the four texels of a quad walk the same layers
and the tap's derivatives are the quad's own: the level of a generated chain and the anisotropic
filter are the device's own, as for the members' taps. An explicit gradient would not do on every
device: lavapipe's `SampleGrad` takes no anisotropy where its implicit tap does (the self-test's
frame under the anisotropic filter: the fold by `SampleGrad` gave the same bytes as through the
trilinear sampler, while the members' own taps moved by up to 13 levels from their trilinear
ones, so the fold failed its self-test by 13 levels).

**Which members.** A member is folded where it is a prelit mesh in the region or no-test clip
mode, every corner of every triangle it draws has its GS position (else the GPU clips it: on
worst-42-4436 the run's first and third sheets, drawn as today), one GS Z, at most 16 triangles,
the run's texture and sampler (a game image with its level 0 alone or the chain the Enhanced
filter generates from it; no TIM2 levels, no pack replacement, not the Original preset's GS
levels), every colour
channel written, and its alpha test leaves its colour written at every pixel and no depth (Z
write off, or AFAIL FB_ONLY / RGB_ONLY: the boat's sheets test alpha GREATER with FB_ONLY and Z
write off). A member that may write depth refuses the whole run (the later members test against
it). The order does not matter: the terms are non-negative and clamped at 255.

**The depth.** The fold samples SCENE's depth, legal only where the pass has it bound
read-only. On the boat's frames the fog reads the depth in place at command 1532 (list 4, held
from fog early's copy point) and the run's first member is at 1765 (list 5): the fog's read-only
pass reaches the run, so the fold is drawn in it and SCENE's passes are the same on and off. On a
replay where the fog's own probe (the first fogged replay after the start or a new scene size) or
its edge check (every 32nd fogged replay) reads the depth, `doFog` ends the open pass for that
copy; the next pass on the depth is begun read-only again (`rd__fog_ro_resume`, `rd_fog_ro.c`:
the plan that held the pass holds on, nothing has written the depth since), not writable, so the
run is still in a read-only pass there (a plain replay of worst-42-4436 is such a replay: before
the resume it took a break of SCENE of the fold's own, 22 passes against 21). Where neither is
open the fold begins one itself (the open pass ended, the next begun read-only: the fog's "here"
form, `rd__fog_ro_here`), and where `rd_fog_ro.c` refuses that the run is drawn as today.

**The Pixel's refusals.** The phone's first bench run of the rows took the fold nowhere (every
row `replaced_none`): the run's texture was refused as "not one plain image level" (the Pixel plays
with the anisotropic filter, so fog1's 64 x 64 image carries the 7 levels `rd_upload.c` generates
for it; lavapipe replays had taken the filter off); the start-up self-test's frame had no fog, so
`rd__fog_ro_here` refused its read-only pass ("not open and cannot be begun here": the plan's
verdict needs a fog in the frame), and the unit stayed held. `--filter anisotropic` on the replay
tool reproduces the first, the self-test's frame without a fog the second.

**The gate** (`rd_sfd_gate`): at least 8 folded layers, their GS boxes (clipped to the target)
summing to at least 4 times their union, and the union (the mask's tiles any box touches) at
least half the target. worst-42-4436: 19 layers, boxes 2,960,715 GS px^2 over a union of
365,568 (8.10 times), the whole target: taken.

**The picture** (lavapipe, PIXELCOST's phone-matched setting with `ICO_VK_FAKE_NO_DST=1` and
`ICO_RD_AURA_PASTE=band`, the additive sheets unit off both ways so that only the fold differs;
`tools/png_level_diff.py`):

| frame | taken | largest difference | pixels differing | over 2 levels |
|---|---|---|---|---|
| worst-42-4436 | yes, 19 of 21 sheets | 1 | 73 of 4,377,600 | 0 |

At the Pixel's form (the same setting with render passes as VkRenderPass objects,
`ICO_VK_LEGACY_PASSES=1`, and `--filter anisotropic`; the start-up checks fog early's alone so
the fog reads in place; the sheet add off both ways), the fold forced off and on, one replay each:

| frame | taken | SCENE's passes off / on | draws off / on | largest difference | pixels differing |
|---|---|---|---|---|---|
| worst-42-4436 | yes, 19 of 21, in the fog's read-only pass | 21 / 21 | 234 / 217 | 1 | 56 |
| at-42-4443 | yes, 19 of 21, in the fog's read-only pass | 21 / 21 | 235 / 217 | 1 | 93 |
| at-42-4534 | no: boxes under 4 x union | 21 / 21 | 179 / 179 | 0 | 0 (the same bytes) |
| worst-41-3023 | no: no run of 4 | 16 / 16 | 152 / 152 | 0 | 0 (the same bytes) |
| worst-40-11867 | no: under 8 layers | 23 / 23 | 184 / 184 | 0 | 0 (the same bytes) |

The bench's rows at that form (`--bench 1`, ROWS `as_one_draw`) on worst-42-4436 and at-42-4443:
`replaced 19 draws by its own body in 1 of 1 timed replays` on both rows, passes +0, draws -17
and -18 on the on row (lavapipe's times not quoted). With the fold's begun pass before the
resume, the plain replay of worst-42-4436 took 22 passes against 21.

**Self-test** (`RD_CHECK_SHEET_FOLD`, `rd_sheet_fold_check.c`): SCENE cleared, a flat sprite
writing the largest Z over its left quarter, the fog reading SCENE's depth in list 4 (on a device
that reads it in place the run then follows in the fog's read-only pass, the boat's form), and in
list 5 ten prelit sheets over the whole of SCENE at FIX 2 to 20 (the sum mostly under 255, so a
layer's difference is not hidden by the clamp), one 8 x 8 ramp texture, corner colours that
differ, UV offsets per sheet, the odd sheets' UVs repeated hundreds of times (minified: the levels
the device's filter setting generates, read trilinear or anisotropic); drawn layer by layer,
folded, and layer by layer again; passed where the two unfolded draws agree byte for byte, the
fold was drawn, and every colour byte lies within 2 levels; otherwise the unit stays off for the
run with the reason in its line. The passed line names the form it ran in: `on (self-test passed:
10 sheets folded in N draws of the split form (loop-free, a draw a region) in the fog's read-only
depth pass, the run's texture of 4 levels through the anisotropic sampler, D of T colour bytes
differ by up to W levels (the bound 2), in X ms)` (the form's words from `rd__sfd_last_form`). `rd_sheet_fold_phone` (`port/render/test/rd_sheet_fold_phone.cmake`) runs it at the
Pixel's form on lavapipe (VkRenderPass objects, the Adreno fakes, the anisotropic filter, the
read-only pass's stencil by the device's form and by the Vulkan 1.1 layout form) and fails unless
it passes in that form: 6,721 of 2,332,800 bytes differ there, by up to 1 level, the split form as
the lean and the earlier one (2 draws), in 11.4 s.

**Switches.** A reversible item, off by default in a release candidate and in a release
(`RD_SHEET_FOLD_DEFAULT`): on the Pixel 4 XL, with its self-test passed, the fold took the boat's
two heavy frames to 156.9 and 161.4 ms a picture where the run drawn as today took 33 to 34 ms
(the off row -105.5 and -108.7 ms); see "The fold on the Pixel: 157 ms" below.
`ICO_RD_SHEET_FOLD=0|1|held` is the tests' switch (1 on without the self-test, `held` on behind
its start-up self-test; a form's word, `loop`, `split`, `split8`, `split32`, `s19`, `s19branch`,
`s19box`, `s19boxtile` or `s19boxlevel`, on in that form without the self-test); no config key. The rc bench's pair in the scene family,
`sheet fold: the run of stacked sheets as one draw: on` and `...: off (drawn)` (ROWS
`as_one_draw`), forces it either way and counts the run's members folded or drawn in
`rowReplaced`; the variant rows are under "The loop-free forms" below. Lines: `rd: sheet fold: the run
5:212..432 (21 sheets, 19 folded, 0 left as today for the form) drawn through sheet_fold_ps (form
2: the split form (loop-free, a draw a region)) in the fog's read-only depth pass: boxes 2960715 GS px^2, union 365568
(8.10 x), mask 51x28 tiles of 16 GS px naming 8.37 layers a pixel; one UV map a layer, its largest
miss 0.0068 texels; texel reads a fragment: the lean form's 9.11 (largest 15: the depth and a tap
a layer whose box holds it), with taps behind the tests at most 7.20 (largest 14), the earlier
form's 278.20 (largest 464: the depth, the mask, 8.37 taps and the table); outline against the
triangles: 0 of 740773 samples differ; 13 draws; the split: 8 regions naming 10.00 layers a region
(largest 15), taps a fragment 10.40 (largest 15; at 16 rectangles 9.45, largest 14, 27 draws; at 32
8.85, largest 14, 51 draws); outlines: 0 boxes, 0 turned rectangles, 19 others (152 edges)
(reported once a run)` (or "in a read-only depth pass begun
for it"); `rd: fog in place: the read-only pass begun again after
the fog's own read of the depth for its probe or edge check (command 1532; reported once)`;
a refusal once a run by reason (`rd: sheet fold: a run drawn as today: <reason> (...)`); the
10 s line `window: sheet fold: R runs folded into one draw (S sheets) | drawn as today: <reason
counts>`.
### The fold on the Pixel: 157 ms

The phone's rows run (Pixel 4 XL, Adreno 640, the rc's rows on the boat scene) showed the fold
engaged and its self-test passed on the device (`on (self-test passed: 10 sheets folded into one
draw in the fog's read-only depth pass, the run's texture of 4 levels through the anisotropic
sampler, 69643 of 13132800 colour bytes differ by up to 2 levels (the bound 2), in 505.2 ms)`),
and a loss: with the fold on, the two heavy boat frames took 156.9 and 161.4 ms a picture; the
row `sheet fold: the run of stacked sheets as one draw: off (drawn)` read -105.5 and -108.7 ms
against it. Drawn as today those frames take 33 to 34 ms. The stand-in rows priced before
(bilinear taps from a plain image, no table) read: 6 taps -3.4 to -4.9 ms, 6 taps with the depth
read and compares -4.2 to -6.0 ms, 12 taps inside noise, 21 taps +3 to +6 ms. The fold is off by
default in every build since.

**What made it dear (by reasoning; the phone's rows below decide).** The stand-in read no table;
the fold's fragment read its layer table as `RGBA32_UINT` texels, and walked every triangle of
every layer its tile named. Counted on the CPU over the run's box (the run's line above): a
fragment of the earlier form makes 278.2 texel reads on worst-42-4436 and 286.1 on at-42-4443
(largest 464): the depth, the tile's mask, and per layer named (8.37 and 8.61 a pixel) its header,
box and anchor, the three edges of each of its 8 triangles (the loop runs to the end, it does not
stop at the triangle that holds the pixel) and the hit triangle's five planes, 32 texels of 16
bytes a layer, plus the layer's tap. That is about 30 times the stand-in's 6 to 21 reads, and of
the order of the phone's loss. The anisotropic sampler is not a likely cause on the boat: each
sheet maps its 64 x 64 texture once over about 830 GS pixels (4.75 target pixels a GS pixel), some
0.016 texels a target pixel, a magnification by about 60, where the filter is the magnification
filter (one bilinear footprint) and the anisotropy plays no part. The depth read is one a
fragment (the stand-in's depth rows priced it as cheap).

### The lean form

The fold's default form since. Each layer's constants are in the draw's uniform block after
DrawCB's 128 bytes (`rd_replay.c rd__draw_group_n`: DrawCB's dynamic slot with a longer block;
`common.hlsli` takes the shader's own words through `ICO_DRAWCB_TAIL`), 15 vec4 a layer, 32
layers, 7.8 KB: its GS Z, FIX, depth test, anchor and box; one UV map (S/Q, T/Q by least squares
over its corners, refused past 1/16 texel at a corner: the boat's largest miss 0.0068 and 0.0094
texels); one colour plane (refused where a corner is off it by 0.001: the boat's sheets have one
colour, 47 58 62); and the outline of its triangles (`rd_sfd_lean`): the edges one triangle alone
holds, a loop of at most 8, each with its own triangle's coefficients and top-left bit, so the
test at a pixel is the one the per-triangle walk made. The boat's sheets are squares turned about
35 degrees, a 3 x 3 grid of corners on the 12.4 grid, so a side's middle corner is snapped off the
side's line by up to 1/32 GS pixel: a side is two edges, and where their corner is reflex the
region there is the union of the two half-planes (the groups intersected); at a corner itself the
union's top-left rules are its inner edges', so up to two corners where the edges alone answer
otherwise are held as points where the answer is turned. On the CPU the outline's test and the
triangles' union agree at every sample of the boat's runs (740773 and 761310, every second GS
pixel) and in `rd_sheet_fold_draw` at every half GS pixel and every sixteenth near the corners of
one of the boat's sheets (5,715,480 samples; 343 differ once the reflex unions are dropped). A
member whose layer is not one outline, one colour plane and one UV map is drawn as today (on the
boat none: 19 of 19 folded).

A fragment walks the layers in order (the loop uniform over the draw, the constants read as
uniforms), and a layer whose box its 2 x 2 quad nears takes one implicit tap through the members'
sampler in the quad's uniform flow and adds its term where the pixel passes the box, the depth
test and the outline. Its texel reads: SCENE's depth and the taps, no table: 9.11 a fragment on
worst-42-4436 (largest 15) and 9.33 on at-42-4443 (largest 14), against the earlier form's 278.2
and 286.1. The picture against the run drawn as today, lavapipe in the Pixel's form
(`--filter anisotropic`, `ICO_VK_LEGACY_PASSES=1`, the phone-matched settings, the sheet add off):

| frame | the lean form | each layer's tap at its level (LEVEL) | the earlier form (TABLE) |
|---|---|---|---|
| worst-42-4436 | 5638 pixels differ, largest 2 | 244167, largest 3 (4 pixels over 2) | 56, largest 1 |
| at-42-4443 | 8178, largest 2 | 285105, largest 3 (5 over 2) | 93, largest 1 |

at-42-4534, worst-41-3023 and worst-40-11867 are the same bytes with the fold on (no run, or the
run refused). Passes 21 on and off on both boat frames, draws 234 / 235 to 217.

**Why the tap stays implicit.** The brief's first candidate was a `SampleLevel` at each layer's
level (one number a layer: the members' level from the one UV map, Vulkan's rho and, through the
anisotropic sampler, its probe count, `lodOf`), behind the layer's tests so a failing layer takes
no tap. On lavapipe that form leaves the bound by one level at a few pixels (the LEVEL column): its
explicit-level taps filter apart from its implicit ones by a level here and there even where both
are magnifications at level 0 (the same counts through the trilinear, the anisotropic and the
one-level sampler, with a negative level, and with `SampleGrad` at the map's exact gradients), and
up to 8 layers' differences add. What lavapipe's anisotropy does: its implicit `Sample` through
the anisotropic sampler takes the anisotropic footprint (the self-test's minified sheets moved by
up to 13 levels from the trilinear ones), its `SampleGrad` does not (SHEETFOLD4's finding above);
what it does not tell is the Adreno's filter precision on either path, which only the device's
self-test measures. So the lean form keeps the members' own implicit tap and is held to the 2-level
bound on lavapipe; the explicit tap is a priced variant.

**Rows.** The lean form's rows (on, off, LEVEL, TABLE) are replaced by the loop-free forms' rows
below ("The loop-free forms"): the lean form keeps a priced row of its own, the LEVEL and TABLE
forms are retired (both priced as losses on the Pixel: +30.7 and +113.3 ms on the heavy boat frame
against the 35.0 ms baseline, the lean form +37.1).

### The loop-free forms

**What the phone said.** The Pixel's rows run of the lean form (Adreno 640, the
heavy boat frame, baseline 35.0 ms): the lean form +37.1 ms, its LEVEL variant +30.7, the earlier
TABLE form +113.3. The stand-in rows on the same run (one full-target draw, N fixed bilinear taps at
N fixed affine maps of the pixel's position, no loop, no branch, summed): 6 taps -3.4 to -4.9 ms,
6 taps with one depth read and 6 compares -4.2 to -6.0, 12 taps inside noise, 21 taps +3 to +6.
Straight-line code with fixed taps is cheap on this GPU; the lean form's fragment (9.1 reads)
differs from the stand-in's by its loop over the layers, its branches on the pixel (the quad near
the box, the layer live), its per-layer constants read from the block by the loop's index, and its
outline of up to 8 edges. Which of these costs is what the rows below isolate.

**The forms** (`sheet_fold.hlsl`, one module, the form in `g_mode.w`; `rd_sheet_fold_draw.h`
`RD_SFD_FORM_*`). In every loop-free form a layer is one weight, inside its box x its depth test x
its outline (or its box alone), each compare a float (`float(a >= b)`) multiplied in, so no branch
and no select on the pixel; its tap is always taken (an implicit `Sample` in uniform flow: the
members' level and filter, one UV map a layer so its derivatives are the members'), and its term is
multiplied by the weight. The straight-line code is written out by the preprocessor
(`SF_REP8`, `SF_REP19`): DXC's SPIR-V keeps an `[unroll]`ed loop as a loop with an unroll hint and
a variable index (checked: the first build's `[unroll]` forms left 8 loops in the SPIR-V and every
block read by a computed index). Written out, the SPIR-V (`spirv-cross` back to GLSL) has 3,807
block reads by a literal index (`g_sfL[285u]`) and 56 by a variable one, all in the lean form's
loop; the loop-free forms have no loop, and their only branches are on uniform values (the frame's
Z scale and the layer's Z inside `gs_depth`, the layer's DECAL bit in its term).

- SPLIT (the default, the on row): the run drawn as a few draws by screen region. The CPU
  (`rd_sfd_split`) cuts the union's texels into at most 8 rectangles at the layers' box edges (each
  box widened by half a GS pixel), greedily, the cut that lowers the taps summed over the pixels
  (area x layers) most, until 8 or no cut lowers it; each region names the layers whose box meets
  it, and its draw (scissor the region) holds them in slots 0..K-1 of the block (a region past 8
  layers drawn twice: the terms add under ONE / ONE, the same sum by `rd_sheet_fold.h`). The shader
  takes slot j behind a branch on j < K, uniform over the draw. The RHI has no specialization
  constant and the slots are full (224 of 224), so K is a uniform.
- SPLIT8: SPLIT with every slot evaluated (a slot past K a zero layer, its weight 0, its tap at
  texel 0): the uniform branch apart.
- SPLIT32: SPLIT at 32 rectangles: the regions' count apart.
- S19: one draw, 19 layers straight (a run of fewer padded by zero layers, more drawn as today):
  the loop and the branches apart.
- S19_BRANCH: one draw, the 19 written out with the lean form's body (its branches: the tap behind
  the quad's nearness, the term behind live): the indices literals with the branches kept, so
  against LOOP the indexing, against S19 the branches.
- S19_BOX: S19 with each outline its box (4 compares): the outline's cost. Exact only where a
  sheet's outline is its box; wrong in the picture elsewhere.
- S19_BOX_TILE: S19_BOX times the layer's bit of the tile mask (one table `Load` a fragment): the
  mask as a multiply.
- S19_BOX_LEVEL: S19_BOX with each tap `SampleLevel` at the layer's level through the members'
  sampler: the implicit tap against the explicit one.
- LOOP: the lean form, unchanged.

**Counts on the boat** (the run's line, the CPU's: worst-42-4436 / at-42-4443). The split at 8
rectangles: 13 draws (5 of the 8 regions name more than 8 layers and are drawn twice), 10.00 /
10.25 layers a region (largest 15), taps a fragment 10.40 / 10.66 (area-weighted mean; largest
15). At 16 rectangles 9.45 / 9.66 (27 draws), at 32 (SPLIT32) 8.85 / 8.91 (largest 14, 51 draws).
The per-pixel floor, a tap for each layer whose box holds the pixel, is the lean form's 8.11 /
8.33 (its 9.11 / 9.33 reads less the depth). So by the stand-in's measure (12 fixed taps inside
noise) the split sits below break-even on taps alone; what its per-layer ALU (the 8-edge outline,
the depth and box weights, the term) costs on the Adreno only its row says. SPLIT8 takes 8 taps a
draw (16 at a pixel of a region drawn twice). The straight 19-layer forms take 19 taps a fragment,
near the stand-in's 21-tap loss: their rows isolate constructs, they are not candidates.

Outlines: of the boat's 19 folded layers none is its box and none a turned rectangle
(`rd_sfd_outline_kind`): every one is the turned square of 8 edges with 2 reflex corners (152 edges
in all), its side's middle corner snapped off the line by up to 1/32 GS pixel. A turned-rectangle
test (two edge pairs, 4 dot products) would be exact everywhere but in those slivers; the box
test (S19_BOX) is wrong over a large area (below).

**Pictures** (lavapipe in the Pixel's form, against the run drawn as today):

| form | worst-42-4436 | at-42-4443 | draws (234 / 235 off) |
|---|---|---|---|
| SPLIT (on) | 5638 pixels differ, largest 2 | 8178, largest 2 | 229 / 229 |
| SPLIT32 | 5638, 2 | 8178, 2 | 267 / 267 |
| SPLIT8 | 5638, 2 | 8178, 2 | 229 / 229 |
| S19, S19_BRANCH, LOOP | 5638, 2 | 8178, 2 | 217 / 217 |
| S19_BOX, S19_BOX_TILE | 1051284, largest 12 (457228 over 2) | 1238407, largest 13 (403038 over 2) | 217 |
| S19_BOX_LEVEL | 1208309, 12 (460888 over 2) | 1383695, 13 (409267 over 2) | 217 |

Every exact form gives the lean form's bytes (the same weights, the same taps). at-42-4534,
worst-41-3023 and worst-40-11867 are the same bytes with the split form on (no run, or the run
refused: boxes under 4 x union, under 8 layers). The self-test in the split form: `10 sheets folded
in 2 draws of the split form (loop-free, a draw a region) in the fog's read-only depth pass, the
run's texture of 4 levels through the anisotropic sampler, 6721 of 2332800 colour bytes differ by
up to 1 levels (the bound 2)`, the lean form's count; `rd_sheet_fold_phone` passes in 11.4 s.

**Rows** (scene family, ROWS `as_one_draw` selects the ten; on lavapipe `bench: done; every
variant ran: 11 of 11` on both boat frames, every fold row `replaced 19 draws by its own body in 1
of 1 timed replays`; lavapipe times are not quoted):
- `sheet fold: the run of stacked sheets as one draw: on`: SPLIT;
- `sheet fold: the run of stacked sheets as one draw: off (drawn)`;
- `..., the lean form's loop over the layers (priced)`: LOOP;
- `..., by region with every slot evaluated (priced)`: SPLIT8 (against on: the uniform branch);
- `..., by 32 regions (priced)`: SPLIT32 (against on: fewer taps for more draws);
- `..., 19 layers straight, every test a weight (priced)`: S19 (against LOOP: the loop, the
  indexing and the branches together);
- `..., 19 layers unrolled with the loop's branches (priced)`: S19_BRANCH (against LOOP: the
  indexing; against S19: the branches);
- `..., 19 layers straight, each outline its box (priced, wrong where a sheet is not its box)`:
  S19_BOX (against S19: the outline);
- `..., 19 layers straight, each outline its box, the tile mask a weight (priced)`: S19_BOX_TILE
  (against S19_BOX: one table read a fragment, its weight a multiply);
- `..., 19 layers straight, each outline its box, the taps at their level (priced)`:
  S19_BOX_LEVEL (against S19_BOX: the implicit tap against `SampleLevel`).
All forms are one module, so every row pays the register footprint of the module's largest path
(the SPIR-V is 765 KB: 19 written-out layers in five forms); the slot count is unchanged (224 of
224). D3D11, GL and Metal not run. The run's line adds `D draws; the split: R regions naming L
layers a region (largest M), taps a fragment T (largest M; at 16 rectangles ..., at 32 ...);
outlines: B boxes, Q turned rectangles, O others (E edges)`.
## The shadow break's stencil

**Why SCENE's pass breaks for the shadows.** In every profile the shadow chain ends SCENE's pass
after the volumes and begins it again for the composites and lists 4-6 (the replay tool on
lavapipe at the Pixel 4 XL's setting: Enhanced 3042 x 1440, the Qualcomm profile with no
dual-source blending and no local read, the fog read in place, the last of two replays; the
passes as "The shadow chain's passes over the volumes' box" lists them). Two reads need SCENE's
attachments in memory, so the pass that wrote them must end first:

- the count (`shadow_count_straight*_ps`, or the seven stencil-tested draws) reads SCENE's
  stencil as a texture. Each of its 816 x 448 GS pixels sums the overlap of 3.73 x 3.21 stencil
  texels (`rd_count_straight.h`): a window of texels around the pixel, not the pixel's own, which
  no attachment read inside a pass can give (an input attachment or a local read reads the
  fragment's own texel only). This holds on every device: with a local read, the subpass read or
  none;
- the DATE snapshot (`date_snap_ps`, R8 over the whole target) reads SCENE's colour as a texture
  for its alpha's top bit. On a profile with a read of the pass's own colour (the local read,
  rasterization-order access) the composites could test the alpha in the pass instead; the Adreno
  640's profile has none ("local read no", the subpass read off on Qualcomm's driver), and the
  count needs the break anyway;
- the composites need the count's levels (the 3-texel taps of the bilinear and B-spline over
  SHADOW0-2), so they cannot be drawn before the count: one Vulkan pass is open at a time, so the
  volumes' stencil, the count and the levels cannot be produced "beside" SCENE's open colour pass.

**The options weighed (bytes a picture at 3042 x 1440; the break moves colour 17.52 MB, depth
17.52 MB and stencil 4.38 MB each way).**

| option | what it would remove | why built or not |
|---|---|---|
| (a) the volumes, count and levels in a side chain while SCENE's colour pass stays open | 35.04 + 8.76 MB (the whole break) | not possible: the volumes test list 0-2's whole depth (complete only at the end of SCENE's pass) and another pass cannot run while SCENE's is open; a depth pre-pass would draw lists 0-2 twice and still leave the DATE snapshot needing the colour stored |
| (b1) the second pass's stencil not loaded | 4.38 MB load | built (below): nothing in the read-only pass reads the stencil |
| (b2) the first pass's depth or colour not stored | none | the composites and lists 4-6 blend onto the colour and test the depth (GEQUAL), the fog samples the depth in place, the snapshot reads the colour |
| (b3) the volumes into a stencil of the count's 816 x 448 against a reduced depth | 4.38 MB store and the count's 4.38 MB read, the volumes' fragments | not exact: the count is the coverage of 3.73 x 3.21 full-size stencil texels a GS pixel, so the stencil's full-size information reaches the picture as each shadow edge's partial coverage ("shadows scale with resolution and keep their look") |
| (c) the DATE snapshot by a form without its pass | 4.38 MB store and 17.52 MB colour read, 4.38 M fragments | a form that keeps the alpha's bit in the same pass needs the composites to read their own target (not on this profile) or every draw of lists 0-2 to write a second R8 target (every pipeline of the scene changed, more tile memory a pixel on the tiler); the phone priced the whole snapshot pass inside noise ("list 3: the DATE snapshot's pass not drawn", +0.10, -0.59, -1.72) |

So the break stays on every profile; what the read-only pass after it loads can be cut.

**The account.** The pass after the break is the fog's read-only pass where the fog reads the
depth in place (`rd_fog_ro.c`, the Pixel 4 XL's log: "the fog read SCENE's depth in its read-only
pass"): colour LOAD / STORE, depth LOAD / NONE, stencil LOAD / NONE. Under the read-only layout
the stencil cannot be DONT_CARE (a DONT_CARE load is a write); it was loaded for nothing: the
shadow window closed at the count (`rd__stencil_close`), no draw of the read-only pass tests the
stencil (every draw that writes it, DATE's stencil bit, the shadow tiles' marks, PRIM.AA1, ends
the pass, `rd__fog_ro_breaks`, and the tests of those bits read a bit written in the same pass),
and the next shadow reset clears it.

**What was built** (`rd_ro_stencil.c`). The rule: a read-only pass on a depth whose shadow window
is closed leaves its stencil untouched (`RhiDepthAttachment.stencilUntouched`: Vulkan
`VK_ATTACHMENT_LOAD_OP_NONE` and `STORE_OP_NONE`, no access, the bytes in memory kept), where the
device has the load op (`RhiLimits.loadOpNone`: Vulkan 1.4, or `VK_KHR_load_store_op_none` or
`VK_EXT_load_store_op_none`; `VK_QCOM_render_pass_store_ops` has the store op alone). The guard
(`rd__ro_stencil_bind` from `rd__set_pipeline`): a pipeline with a stencil mode bound in a pass
the backend began so (its breadcrumb's `stencilNone`) is counted and logged once. The fog's
read-only self-test draws its read-only pass the same way, so a device that mishandles the form
fails that self-test and keeps the fog's copy. On by default (exact); `ICO_RD_RO_STENCIL=0|1|
sabotage` is the tests' switch.

**Passes, loads and stores a picture, before and after** (the eight shadow frames: lamps 1151,
952, 1196, stage 40 11867, hall 43 6148 and 6185, hall 45 9858 and 9908; on dynamic rendering and
on the VkRenderPass path, `ICO_VK_LEGACY_PASSES=1`): the same passes and draws; the read-only pass's
stencil LOAD (4,380,480 texels, 4.38 MB) becomes NONE on every frame (the layer's trace: stencil
load op 1000400000, `VK_ATTACHMENT_LOAD_OP_NONE`); every other load and store unchanged; the
presented picture byte for byte the same.

**Proof.** `rd_ro_stencil` (CPU, the rule against a model of the stencil's users, the sabotage
twin caught) and `rd_ro_stencil_ab` (`fx-shadow-wide` at the Pixel 4 XL's setting on the
VkRenderPass path: every target byte for byte, no guard hit, the path ran).
The fog's read-only A/B (`rd_fog_ro_ab`) now runs its read-only arm with the stencil untouched.

**The rc bench's rows** (the shadows family, each counting the passes it turned in
`rowReplaced`): "SCENE's read-only pass after the shadow break: its stencil (the count's, read
already) neither loaded nor stored: on" and "SCENE's read-only pass after the shadow break: its
stencil loaded: off". The 10 s line: `window: ro stencil: P read-only passes left their stencil
untouched (T stencil texels not loaded), K loaded (reasons); G guard`.

**The form for a Vulkan 1.1 driver.** The Pixel 4 XL's driver (Qualcomm 512.490) reports Vulkan
1.1.128 and offers `VK_QCOM_render_pass_store_ops` but neither `VK_KHR_load_store_op_none` nor
`VK_EXT_load_store_op_none` (the phone's `cmd gpu vkjson`), so the load op NONE is not there. The
form built for such a device: the read-only pass's depth-stencil attachment in
`VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL` (Vulkan 1.1 core, or
`VK_KHR_maintenance2`), the depth aspect read-only and loaded as before, the stencil aspect a
writable attachment so its load can be `DONT_CARE` (not loaded), its store `NONE` (the store op the
read-only depth already needs: `depthSampledReadOnly` requires it). `RhiDepthAttachment.stencilDiscard`
asks for it, `RhiLimits.stencilAttachRo` says the device has it. The texture stays in
`DEPTH_STENCIL_READ_ONLY_OPTIMAL` (`RHI_STATE_DEPTH_READ`) outside the pass; the backend takes it to
the mixed layout with one barrier before the pass and back with one after (`vk_cmd.c
vkr_mix_transition`), on the VkRenderPass path (whose attachment description holds the mixed layout
as its initial, subpass and final layout, as every attachment holds its own) and on dynamic
rendering (the depth and stencil attachments both in the mixed layout).

Why it is legal (the Vulkan specification's text, Vulkan-Docs main as of this change):

- the layout: "`VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL` specifies a layout for
  depth/stencil format images allowing read and write access to the stencil aspect as a stencil
  attachment, and read only access to the depth aspect as a depth attachment or in shaders as a
  sampled image, combined image/sampler, or input attachment" (`VkImageLayout`);
- the fog's descriptor: VUID-vkCmdDraw-imageLayout-00344 asks the descriptor's layout to match "as
  defined by the image layout matching rules", and those say "Descriptors referring just to the
  depth aspect of a depth/stencil image only need to match in the image layout of the depth aspect,
  thus `VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL` and
  `VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL` are considered to match". The fog
  binds the depth through its depth-aspect view (`RHI_ASPECT_DEPTH`, `VkrTexture.depthView`;
  VUID-VkDescriptorImageInfo-imageView-01976 requires one aspect anyway), so the descriptor's
  `DEPTH_STENCIL_READ_ONLY_OPTIMAL` (`vkr_sampled_layout`) matches the pass in either form: the
  descriptor follows the pass's form without a second layout;
- the draws: VUID-vkCmdDraw-None-06886 (depth writes disabled under a read-only depth layout: every
  pipeline of the read-only pass has depth write off), VUID-vkCmdDraw-None-10797 (a stencil
  attachment written by the load or store operations "must not be accessed in any way other than as
  an attachment": nothing samples the stencil in the pass), VUID-vkCmdDraw-None-10796 and -12339
  (the depth attachment, read through a descriptor, is not written: depth LOAD and store NONE,
  depth write off); the stencil test is off in every draw of the pass (the guard, 0 on every run);
- the specification's own example ("Depth/Stencil and Input Attachments"): "to read from depth
  while writing stencil, the attachment must be in
  `VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL` (or equivalent), and depth write
  enable must be `VK_FALSE`";
- the render pass: `VkRenderPassCreateInfo` refuses the mixed layout only with a depth CLEAR load
  (VUID-VkRenderPassCreateInfo-pAttachments-01566; the depth is LOAD), and `VkRenderingInfo` only
  as a colour attachment's or a depth resolve's layout (VUID-VkRenderingInfo-colorAttachmentCount-
  06096, -pDepthAttachment-06098).

One clause stands against it on a strict reading: the load and store operations' text says "For
depth/stencil images, if `separateDepthStencilAttachmentAccess` is `VK_FALSE`, writes to one aspect
may also result in read-modify-write operations for the other aspect" (`VK_KHR_maintenance7`'s
property; a Vulkan 1.1 driver has no maintenance7, so it is false there). The stencil's `DONT_CARE`
load counts as a write, so on that reading it could rewrite the depth aspect's bytes (with the
values it read) while the fog samples them, which VUID-vkCmdDraw-None-10796 forbids. The stencil's
store is `NONE` (no write), so only the load is in question. This form relies on the driver not
writing the depth aspect for a `DONT_CARE` stencil load (a tile-based GPU does not load the tile's
stencil at all), and the fog's read-only self-test runs its read-only pass in the form the device
takes, so a driver that breaks the depth fails that self-test and keeps the fog's copy.

**The stencil's contents afterwards.** In the load op NONE form the stencil's bytes in memory are
kept; in this form they are undefined after the pass (a `DONT_CARE` load). That is the same
picture only because the shadow window is closed when the pass begins: `rd__ro_stencil_rule`
leaves the stencil unloaded only where `rd__stencil_live` is false (the count read it), and the
stencil's next reader is the next reset's volumes after the reset's clear over the whole depth
(`rd_pass_area.c` gives no area to a pass that clears the stencil); DATE's bit and the shadow
tiles' bit are written before they are tested within one pass (the unit test's model, which must
find no untouched pass with a stencil test and catches the sabotage twin that leaves a live window
unloaded).

**The selection** (`rd__ro_stencil_form`): the load op NONE where the device has it (Vulkan 1.4,
`VK_KHR_load_store_op_none` or `VK_EXT_load_store_op_none`), else this layout where the device has
Vulkan 1.1 or `VK_KHR_maintenance2` (with the read-only depth's store op), else off (the stencil
loaded). The start line names the form taken, e.g. `ro stencil: a read-only pass's stencil (the
shadow count's, read before it) not loaded (the same picture): on (the build's default); form
layout (DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL, the stencil's load DONT_CARE: its contents
discarded, no later reader before the next shadow reset's clear)`; the backend's line `rhi_vk: load
op none: not offered (no VK_KHR or VK_EXT_load_store_op_none) (a read-only pass's stencil can be
left unloaded in the layout DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL, its contents discarded)`;
the `--stats` line ends `; form load op none|layout|none`. The rc bench's two rows are offered
where the device has either form. `ICO_RD_RO_STENCIL=layout` forces this form where the device has
it (the tests: lavapipe has the load op NONE).

**Proof of the layout form** (lavapipe, which has both forms, so the layout is forced):
`rd_ro_stencil_ab` runs a third arm, `ICO_RD_RO_STENCIL=layout`, on `fx-shadow-wide` at the Pixel 4
XL's setting on the VkRenderPass path: every pass-dump PNG and the picture byte for byte against the
stencil loaded, the same passes and draws, guard 0, the form "layout". The eight shadow frames on
the VkRenderPass path (`ICO_VK_LEGACY_PASSES=1`, `ICO_RD_RO_STENCIL=0` against `=layout`): the
presented picture byte for byte the same on all eight, the same draws and passes (e.g. lamps 1151:
183 and 20), one read-only pass a frame with its stencil not loaded (4,380,480 texels), guard 0,
the backend's line naming the mixed layout on a VkRenderPass; hall 43 6148 on dynamic rendering the
same (the picture byte for byte, the line naming dynamic rendering). Lavapipe does not model a tiler's load operations or layouts,
so this proves the replay's side (the same draws, no stencil reader) and the backend's commands
being accepted, not the phone's driver; the fog's self-test on the phone is the device's check.
**Left.** Whether the Pixel 4 XL's driver (Qualcomm 512.490, Vulkan 1.1.128) offers either load op
extension is not known: the start line `rhi_vk: load op none: ...` says it in the next log. Without
it the stencil stays loaded there; the form for such a device is the layout
`DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL` (Vulkan 1.1: depth read-only, stencil writable, so
its load can be DONT_CARE), which needs the fog's depth binding in that layout too (the backend's
sampled-depth layout is fixed today): not built.

## List 0's fragment work, priced

**Why.** On the Pixel 4 XL (Adreno 640, Enhanced 3040x1440) the opening's lamps picture costs
33 ms of GPU a picture in play and 38 to 42 ms in the bench, against 22.2 ms needed. The phone's
rows on the worst lamps frame (GPU ms against the baseline): list 0's no-planes passes by the
full `vu_np_ps` instead of the lean entries +10.65 (a loss: the one row where list 0's shader
weight moved the frame); list 0's blending off -2.56; SCENE's pass ended and begun once more in
list 0's middle +5.52; the whole glow not drawn and its paste over half the target inside noise.
Earlier rows: depth-failed fragments nearly free, hidden-draw culling and Hi-Z no gain,
per-fragment float and discard changes no gain. How much of what is left is the lean entries'
own fragment work, and in which part, had not been priced.

### The account of list 0 (CPU)

`rd_replay_tool --no-device --l0-fill 3042x1440` prints, after its `l0 fill` line, the account
of list 0 by state (`tools/rd_replay_l0acct.c`, over `rd_zhide.h` `rd_zhide_l0_opt`: the culler's
model raster of list 0's VU draws on SCENE). A fragment "may pass" against the model's depth
bound. Every list 0 draw of these frames is alpha-tested with the AFAIL FB_ONLY split, whose depth
write the model cannot prove, so the account brackets the passing count: the upper bound is the
alpha tests as drawn (no depth bound written: every fragment may pass); the lower bound takes
every alpha test as passing (each draw writes its depth at every fragment it rasterises). List 0
alone (lists 1 and 2 not counted; the GPU table above, "Lists 0-2 (list 0's pass), per fragment
entry", has the lamps' and the hall's shaded fragments by entry, lists 0-2 together).

| frame | draws | rasterised M | may pass M | blended draws (rasterised M) | texture 256 or 512 (rasterised M) | overdraw a covered texel, rasterised / passing lower bound | lower bound today / front to back exact / by depth alone M |
|---|---|---|---|---|---|---|---|
| lamps 1-1151 | 45 | 15.51 | 12.40..15.51 | 29 (6.78) | 32 (12.81) | 3.88 / 3.10 | 12.40 / 10.22 / 9.67 |
| lamps 1-952 | 54 | 9.06 | 6.61..9.06 | 36 (3.60) | 27 (5.91) | 3.27 / 2.39 | 6.61 / 5.74 / 5.35 |
| lamps 1-1196 | 44 | 13.82 | 9.57..13.82 | 29 (9.70) | 31 (12.69) | 3.90 / 2.70 | 9.57 / 8.85 / 8.57 |
| hall 43-6148 | 366 | 17.64 | 10.68..17.64 | 50 (0.29) | 211 (12.95) | 4.03 / 2.44 | 10.68 / 9.44 / 6.16 |
| stage 40 11867 | 94 | 11.19 | 6.61..11.19 | 11 (0.07) | 35 (3.26) | 2.55 / 1.51 | 6.61 / 6.61 / 5.22 |

- Every draw writes Z, every sampler is linear for magnification and minification (with the
  Enhanced mips and the anisotropic upgrade on the GPU), every draw is textured, every draw but
  stage 40's 12 (another AFAIL) is the FB_ONLY split (on the GPU the alpha plan makes some one
  pass by their As range, the rest the a and b passes).
- Programs (the lights are per vertex): lamps 1-1151 prelit 16 draws 8.73 M, skin with
  specular 29 draws 6.78 M; hall prelit 258 draws 15.82 M, lit 74 draws 1.58 M, skin 34 draws
  0.24 M; stage 40 prelit 69 draws 7.28 M, lit 15 draws 3.84 M.
- Fog: none per fragment in the lean entries (list 3's own pass draws it).
- Overdraw (texels of SCENE by fragments): lamps 1-1151 rasterised 384,074 none, 514,053 one,
  764,673 two, 679,621 three, 768,941 four, 1,111,799 five to eight, 155,906 nine to 16, 1,413
  more; the passing lower bound 650,406 / 1,040,247 / 977,208 / 549,198 / 754,638 / 24,709 / 0.
  Hall: rasterised 1,150,341 / 57,426 / 1,267,490 / 245,081 / 1,340,596 / 314,855 / 4,691.
- The order: under the lower bound the exact front to back order (the boxes and depth ranges
  rule) leaves 82 %, 87 %, 92 %, 88 % and 100 % of today's passing fragments; front to back by
  depth alone (not exact) 78 %, 81 %, 90 %, 58 % and 79 %. The renderer's own exact order
  (`rd_f2b.c`, below) takes fewer draws: it needs the alpha test proven passing.

### The rows

Scene family; `ROWS=lean_passes` (`ICO_RD_BENCH_ROWS=lean_passes` in rd_replay_tool's bench with
`--bench-candidates DIR`) names the four new ones. Each is priced (the picture changes; the
control is the same bytes on lavapipe, below, not proven on the phone) and adds every pass it
turned to `rowReplaced`. They replace the fragment entry of every pass of lists 0 to 2 that a
lean entry or a lean entry's early twin draws by a price entry (`rd_l0_price.c`, `vu_common.hlsli`
`vu_pixel_price`), which reads the row's word from the DrawCB (`g_aux1.x`):

| row | word | what changes |
|---|---|---|
| `list 0's lean passes by the price entries as they are, the price rows' control (priced)` | 0 | nothing: the lean pixel, with FBA and the alpha test's words read at run time and the word's branch (the other rows are read against this one) |
| `list 0's lean passes writing a constant colour, the texel's alpha only where tested (priced)` | 1 | (a) a constant colour; the texture read only for the alpha where the alpha test is on (it decides coverage); same depth |
| `list 0's lean passes with a constant texel, no texture read (priced)` | 2 | (b) no texture read: MODULATE with a constant texel |
| `list 0's lean passes without the side band's test and the integer rounding (priced)` | 3 | (d) no side band test (`vu_pixel_in_picture`), no `vu_col_int`, `vu_texel_int` or MODULATE floor and clamp; the lean entries compute no fog and no lighting term per fragment, so these are the per-fragment terms left beside the texel |

The entries keep each pass's form: `vu_np_price_nd_ps` (no discard, early fragment tests) for
the discard-free entries, `vu_np_price_ps` for the s, a and b entries, `vu_np_price_early_ps`
for their early twins. Dual-source builds only (the Pixel blends so); a two-pass pass is left as
it is and counted. Slots: three, freed by retiring `sprite_float_date_gt_ps` (above) and the
adreno motion blur probes `adreno_mb_d1s1_ps` and `adreno_mb_nolerp_ps` (never run on the phone;
their rows went with them): 224 of 224.

The other parts of the list are rows already built and priced on the phone (lamps worst,
GPU ms): (c) `list 0: textures bilinear on their first level, no mips (priced)` -0.09 and
`list 0: textures nearest on their first level (priced)` +0.04; (e) `list 0's opaque draws
nearest first where the order cannot change a byte (the same bytes)` -0.07 and the farthest
first +0.09 (`rd_f2b.c`, exact); (g) `list 0: its alpha test off, one pass a draw without discard
(priced)` +0.14; all inside noise. (f), list 0 drawn depth-only first and then in colour with
depth-equal, is not built: the existing pre-pass machinery forces it only for the alpha-tested
splits (`list 0's alpha-test splits by depth first ...`, rd_zfirst.c, +0.93 inside noise), and a
whole-list depth-only walk needs a second walk of list 0 in rd_replay.c (at its file cap; the
LRZ package's finding); the floor rows' "list 0 depth-only" costs about what list 0 costs.

**Lavapipe** (lamps 1-1151, the phone-matched setting with `ICO_VK_FAKE_NO_DST=1` and
`ICO_RD_AURA_PASTE=band`, `--bench 1`): `bench: done; every variant ran: 8 of 8` with the four
new rows and (c), (e) and (g); every new row's line, each replay turning 17 discard-free, 64
discarding and 56 early passes (`turned so far` rising by 17, 64, 56 a replay); the picture
after the bench the same bytes. The control marked exact for one run (not committed): 7
pictures compared, 0 differing. The exact (e): 4 compared, 0 differing; with `ICO_RD_F2B=1` it
moved 33 draws in 16 runs over 149 replays of the lamps frame and 32 over the hall's (its own
`--stats` line: of list 0's draws, 323 and 355 blended, 217 and 445 not bounded, 25 and 172
alpha test not proven). Lavapipe times are not quoted.

### The decision rule

The phone's rows feed this rule; no saving is predicted. "Clearly below" is outside the
baseline's quartiles with the same sign every round (the bench's own verdict), read against the
control row for the new rows and against the baseline for the old.

1. Control against the baseline: equal is the precondition for reading the others; a control
   clearly above says the price entries' run-time words or branch cost, and the rows are read
   against the control alone.
2. CONST not clearly below the control: list 0's pixel work is not where the frame's time is;
   no leaner entry is pursued, and the remaining list 0 time is raster, depth and blend (the
   blend row's -2.56 stands as the one priced part).
3. CONST clearly below the control: the weight is in the pixel. Then:
   - TEXEL clearly below the control: the texture read carries it. A texture format or mip change
     is allowed only within 2 levels of the picture: the rows (c) (inside noise) already say the
     filter and mips are not the cost, so the next step is a measured read of the texture
     formats' bandwidth (RGBA8 at 256 and 512 on these frames), not a format change;
   - TERMS clearly below the control: the integer rounding and side band test carry it; a leaner
     entry that drops the side band test where the CPU proves no triangle is beside the picture,
     and keeps the rounding (exact), is the cut to build and price;
   - neither: the weight is in the colour arithmetic and output; CONST less TEXEL less TERMS
     bounds it, and a leaner entry is designed from that remainder.
4. (e) priced inside noise on both lamps frames: the front to back order stays off by default;
   the account says the exact rule moves few draws there because the alpha tests are not proven,
   and only by depth alone (not exact) does the passing lower bound fall by 10 to 42 %, which no
   exact cut can take. No sort is turned on.

## Does the GPU's clock follow its load?

**Why.** On the Pixel 4 XL (Snapdragon 855, Adreno 640) the opening's lamps picture takes about
33 ms of GPU work in play and 38 to 42 ms in the bench. Nearly every bench row that leaves work
out prices inside the noise (the whole glow not drawn, a full-target pass at half its area, list
0's fragments writing a constant colour), while rows that add work cost about what they add (list
0 by the full shader, one pass break more, 21 taps a pixel). One explanation that fits: the GPU's
clock follows its load (the kgsl devfreq governor, `msm-adreno-tz`), so work taken out is paid
back by a lower clock. The bench's GPU time is the span between the picture's first and last
timestamps on the GPU's counter: wall time, not work at a known clock. The phone's log names the
system as `Android 12 (API 31), Google Pixel 4 XL (coral)` (`window: device:` line).

**The test.** The rc bench's calibration pass
([ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md#the-calibration-pass),
`port/render/rd_gpuclock.h`): the same fixed work at the end of every replay of every row, timed
by its own two stamps. A knock-out row whose calibration times slower than the baseline's on the
same frame shows the clock fell with the load; every row within the baseline's spread shows it
held. `tools/phone_report.py rows` prints the ratio of the largest to the smallest a frame. The
app also opens the kgsl clock files from its own process once and logs each answer; where the
clock reads, each row carries its median MHz. Not run on the phone yet.

**The governor (sources).** The Pixel 4's kernel (`android-msm-coral-4.14-android13`,
`drivers/devfreq/governor_msm_adreno_tz.c`,
https://android.googlesource.com/kernel/msm/+/refs/heads/android-msm-coral-4.14-android13/drivers/devfreq/governor_msm_adreno_tz.c)
adds up the GPU's busy time and total time, decides nothing until at least 5 ms of total and
1 ms of busy time have built up, jumps to the highest level when more than 50 ms of busy time
built up, and otherwise passes the level, total, busy and context count to TrustZone, whose
algorithm is not public, for the level's change. So the clock is driven by utilisation; its
thresholds cannot be read. Arm's general description of mobile GPU power management (the clock
scaled to the workload, the lowest frequency that holds the rate:
https://developer.arm.com/community/arm-community-blogs/b/mobile-graphics-and-gaming-blog/posts/energy-efficiency-in-gpu-applications-part-1)
says the same of GPUs in general; no Android or Qualcomm document found says it of the present
mode or idle gaps.

**What an app can do (sources), and what the port does.**

| Means | What it does | GPU clock | The port |
| --- | --- | --- | --- |
| Performance hint sessions (ADPF): Java `PerformanceHintManager` API 31; NDK `APerformanceHint_*` API 33, `setThreads` 34, the report with the GPU's time 35, `notifyWorkload*` 36 (https://developer.android.com/ndk/reference/group/a-performance-hint, https://android.googlesource.com/platform/frameworks/native/+/refs/heads/main/include/android/performance_hint.h) | a target and actual work durations for a group of threads; AOSP documents it as for "CPU clock speed and core type" (https://source.android.com/docs/core/perf/performance-hint-api) | not documented before API 35/36. The Pixel power HAL on Android 13 sets per-thread `uclamp.min` alone (https://android.googlesource.com/platform/hardware/google/pixel/+/refs/heads/android13-release/power-libperfmgr/aidl/PowerHintSession.cpp); its main branch adds a GPU vote only where a device's ADPF profile turns it on. `createHintSession` answers unsupported where the device has no ADPF profile (`Power.cpp`, same tree), and the Pixel 4's `powerhint.json` has none (https://android.googlesource.com/device/google/coral/+/refs/heads/android13-release/powerhint.json): a session is not expected on this phone | the NDK session from API 33 with the GPU time from 35 (`port/platform/perf_hint.h`, `port/platform/android/perf_hint_android.c`): off on the phone (`performance hints: off (API level 31 ...)`). On API 31 and 32 the Java manager is now asked once whether it makes a session (`IcoActivity.hintProbe`, logged by `window_perf_hint.c`); nothing is reported through it, since the documentation gives it no GPU effect there |
| Game Mode: `android:appCategory="game"`, the `android.game_mode_config` meta-data (`supportsPerformanceGameMode`, `supportsBatteryGameMode`, `allowGameDownscaling`, `allowGameFpsOverride`), API 33 and some Android 12 devices (https://developer.android.com/games/optimize/adpf/gamemode/gamemode-api) | the player picks the mode (Game Dashboard, an OEM app); the documented interventions are downscaling, a frame rate cap and ANGLE (https://developer.android.com/games/optimize/adpf/gamemode/gamemode-interventions) | none documented | declared (`android/app/src/main/AndroidManifest.xml`, `res/xml/game_mode_config.xml`), the mode read for the log (`IcoActivity.gameMode`): `game mode unsupported` on the phone |
| `GameManager.setGameState` (API 33) | Android 13's framework sends the power HAL `GAME_LOADING` only while the player has the game in Performance mode; `GAME` for a foreground game from Android 14 (`GameManagerService.java`, https://android.googlesource.com/platform/frameworks/base/+/refs/heads/android13-release/services/core/java/com/android/server/app/GameManagerService.java); the Pixel 4's `powerhint.json` has no action for either | none on the Pixel 4 | told once, in play (`IcoActivity.gameStatePlay`); not on the phone (API 31) |
| `Window.setSustainedPerformanceMode` (API 24; https://developer.android.com/reference/android/os/PowerManager) | a consistent level for a long time | on the Pixel 4 it caps the GPU at 427 MHz of 585 and the CPU's cores lower (`powerhint.json` above): a ceiling, never a floor | read only, never asked (`IcoActivity.gameStatePlay`) |
| `Surface.setFrameRate` / `ANativeWindow_setFrameRate` (API 30; https://developer.android.com/media/optimize/performance/frame-rate) | picks the display's refresh | none documented | the frame rate pin (`port/platform/display_rate.c`) |
| Thermal headroom and status (API 30, 29) | read only | none | logged every block (`IcoActivity.thermalHeadroom`, `thermalStatus`) |
| Vulkan global queue priority (`VK_EXT/KHR_global_priority`; https://docs.vulkan.org/refpages/latest/refpages/source/VK_KHR_global_priority.html) | the driver may favour the higher-priority queue's work | not documented to touch clocks | offered on the phone, not asked (taken off after a tablet slowed and a device ended at start, `port/rhi/vk/vk_device.c`) |
| `VK_QCOM_*` extensions | tiling, transforms, store ops | none found that touches the frequency | none for this |
| The Pixel 4 power HAL's GPU hints: LAUNCH (5 s at launch), EXPENSIVE_RENDERING (GPU min 427 MHz, raised by SurfaceFlinger itself during costly client composition: `Output.cpp`, https://android.googlesource.com/platform/frameworks/native/+/refs/heads/android13-release/services/surfaceflinger/CompositionEngine/src/Output.cpp) | system-internal | the only floors the HAL writes | no public API reaches them |
| Qualcomm's own boosts: QAPE `boost_gpu` ("intended only for OEM use. There is no third-party support": https://docs.qualcomm.com/bundle/publicresource/80-PK177-134/topics/qape_boost_gpu.md); `android.util.BoostFramework` / perflock (a vendor class outside the SDK, absent on Pixel) | | | not usable: OEM only, or a non-SDK class by reflection |
| The kgsl sysfs files (`gpuclk`, `devfreq/cur_freq`, `gpu_busy_percentage`) | the clock and the load | read only | AOSP forbids untrusted apps the default `sysfs` label (`app_neverallows.te`, https://android.googlesource.com/platform/system/sepolicy/+/refs/heads/android13-release/private/app_neverallows.te) and the Pixel 4 labels `devfreq` as `sysfs_msm_subsys` (https://android.googlesource.com/device/google/coral-sepolicy): refused reads are expected; the bench opens them once from the app and logs the answer (`rd_gpuclock.c`) |

So on this phone no public API raises the GPU's floor: the one app-reachable writer of the GPU's
limits lowers its ceiling. If the calibration shows the clock following the load, the bench's
knock-out rows understate their saving at a fixed clock, and a cut's worth on this device is read
from the picture rate in play (when the load stays above the governor's lowest step), not from the
GPU span alone.

## The platform below the renderer

The Vulkan swapchain, the surface and the formats below the renderer were read for what a tiled
phone GPU and Android's compositor charge, against the Pixel 4 XL's log at Enhanced (3040x1440,
landscape on a portrait panel, the VkRenderPass path). Each item: what the code does, what was
built, how the phone selects it ([ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md#platform-switches-for-one-start)),
whether the picture changes.

**Pre-rotation: already done, now priced.** Android's guidance: a swapchain whose `preTransform`
is not the surface's `currentTransform` makes the compositor rotate every image, and on a Pixel 4
XL SurfaceFlinger then "regularly preempts the application's work, causing 1-3ms hits to
frametimes" and runs the GPU at a boosted clock; the fix is `preTransform = currentTransform`,
the identity extent, and the rotation applied in clip space
(https://developer.android.com/games/optimize/vulkan-prerotation). The port does this:
`port/rhi/vk/vk_swapchain.c` `vkr_swapchain_create` takes the current transform as the
preTransform with the extent's sides swapped (`vkr_prerotate_turns`, `vk_present_mode.c`), and the
phone's log shows `swapchain 3040x1440 pre-rotated 90 (the surface's transform 0x2 ...): images
1440x3040`. The turn costs no pass of its own on the phone: the present's own pass draws the
picture, the scaled box blit and the overlay turned straight into the image (`rd: present: turn
all: the 3040x1440 picture drawn turned into the image in one pass, with the overlay (no turn
pass ...)`, `port/render/rd_turn_all.h`). Touch needs no change: SDL gives touches in the window's
own coordinates, which the swapchain's turn does not touch. What was missing was a price: the
existing `ICO_VK_PREROTATE=0` (identity: the compositor rotates) is now selectable on the phone
for one start (`phone_run.py run ... --env ICO_VK_PREROTATE=0`). The picture is the same.

**Composition.** Android 12's loader offers `VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR` alone and never
reads the swapchain's `compositeAlpha`: "window composition is a WindowManager property"
(`vulkan/libvulkan/swapchain.cpp`,
https://android.googlesource.com/platform/frameworks/native/+/refs/heads/android12-release/vulkan/libvulkan/swapchain.cpp),
which is why the phone's line says `composite alpha 0x8`. The window's layer decides opacity:
SDL's `SDLSurface` is a `SurfaceView` that never calls `setFormat` (the SDL Java sources the
build copies), so it keeps `SurfaceView`'s default `PixelFormat.RGB_565`, and `updateOpaqueFlag`
sets `SurfaceControl.OPAQUE` for a format without alpha (`core/java/android/view/SurfaceView.java`,
https://android.googlesource.com/platform/frameworks/base/+/refs/heads/android12-release/core/java/android/view/SurfaceView.java);
the Vulkan loader then sets the buffers to RGBA_8888 for the swapchain's format, which does not
change the layer's flag. So the game's layer is already opaque and full screen at the panel's
size (no scaling: the swapchain is the window's size). Whether the hardware composer takes it as
an overlay plane (`DEVICE`) or the compositor draws it with the GPU (`CLIENT`), and whether any
other layer (the rounded corners' overlays, the system bars) forces GPU composition, is the
compositor's answer: `phone_run.py surfaceflinger` and new-game-through now keep `dumpsys
SurfaceFlinger` in the run's folder and print each layer's composition type. The window is left as it
is: no evidence yet that composition costs anything.

**Swapchain images, present mode, format.** Android's loader makes `max(the system's minimum
undequeued buffers + 2, minImageCount)` buffers and changes nothing else for MAILBOX against FIFO
but the swap interval (0 against 1) (`swapchain.cpp` above): the phone's `images asked 3 got 5`
is the loader's, and asking fewer cannot lower it. The present mode is mailbox with vsync on
(`vk_present_mode.c` `vkr_choose_present_mode`, the pacing's preference); `ICO_VK_SWAP_FIFO=1`
(new) prices FIFO for one start. The images' usage is the colour attachment and both copy bits
(`vk_swapchain.c`, the create info); Android turns the usage into the buffers' gralloc usage
through the driver (`vkGetSwapchainGrallocUsage2ANDROID`), which may decide their layout or
compression, so `ICO_VK_SWAP_USAGE=attach` (new, `vkr_swap_usage`) makes them with the colour
attachment alone while the picture is turned into them (the present's pass is then their only
writer); a copy asked of one is refused with a line (`vk_cmd.c` `vkr_swap_copy_refused`). Whether
Qualcomm's driver chooses differently for the copy bits is not documented; the run says. The
format is R8G8B8A8_UNORM in sRGB non-linear (37/0, the first offered), 4 bytes a pixel: no sRGB
or 10-bit format is taken. RGB565 (offered as 4/0) would halve the image's bytes but band the
picture and needs a renderer format the RHI does not have: not built.

**Render target formats.** SCENE and DISPLAY are RGBA8 (format 37); the scene's depth-stencil is
D32_SFLOAT_S8_UINT (130), sampled by the fog (`vk_device.c` `vkr_choose_depth_stencil`, `rd: image
SCENE ... format 130, usage 0x25`). D24_UNORM_S8_UINT is 4 bytes a pixel against D32S8's float
depth and stencil plane, but the game's depth compares are made in the float depth the port keeps
exact, and on D24S8 the fog samples a copy of the depth (`rd_core.c` `rd__sampled_depth`), work
the default does not do: not an exact cut, so a priced row only, through the existing
`ICO_VK_FAKE_D24S8=1` now selectable on the phone. The new surface facts line says whether the
640 has D24S8 as an attachment and sampled. The RGBA16F targets in the renderer belong to effects
off at the measured settings (motion blur Smooth, the upscalers' capture) and to start-up
self-tests; none is on the phone's measured path.

**What a tiler punishes, in the backend (read, nothing found to fix).**

| Pattern | The backend |
| --- | --- |
| `vkCmdClearAttachments` inside passes | none in `port/rhi/vk/`: clears are load operations |
| `vkQueueWaitIdle`, `vkDeviceWaitIdle` in a picture | no `vkQueueWaitIdle`; `vkDeviceWaitIdle` only at a swapchain rebuild (`vk_swapchain.c` `rhi_resize_swapchain` and its neighbour), `rhi_wait_idle` (tests, the loss bisect: `vk_cmd.c`), a full deferred-destroy list (`vk_resource.c`, logged) and shut-down (`vk_device.c`) |
| fence waits | the frame slot's wait (`vk_sync.c`), one per picture of `RHI_FRAMES_IN_FLIGHT` 2, the tiler's single submission wait (logged) |
| transient attachments in lazily allocated memory | supported (`vk_resource.c` `rhi_create_texture`, `RHI_TEX_TRANSIENT`: the attachment usages alone with `TRANSIENT_ATTACHMENT`, lazily allocated memory where offered); used by the lamps' multisampled targets; the scene's depth is sampled by the fog, so it cannot be transient |
| stores of attachments nothing reads | store `DONT_CARE` / `NONE` through the renderer's store plan and `VK_QCOM_render_pass_store_ops` where offered (`vk_device.c`); the read-only pass's stencil discarded (the read-only stencil cut) |
| descriptor and pipeline churn | the bind cache and the consecutive sets bound in one call are on (the phone's `bind cache: on`, `descriptor sets bound together: on`) |

**The driver's own transform.** `VK_QCOM_render_pass_transform` lets a render pass be drawn in
the unrotated coordinates into a pre-rotated swapchain image, the driver turning the
rasterization (renderArea, viewports and scissors in the unrotated system; renderArea at offset 0
and, transformed, the framebuffer's size: https://docs.vulkan.org/refpages/latest/refpages/source/VK_QCOM_render_pass_transform.html,
https://docs.vulkan.org/refpages/latest/refpages/source/VkRenderPassBeginInfo.html). With turn
all already drawing the present turned in one pass, it would save no pass; it would only replace
the port's turned vertices. Not built; the facts line says whether the phone's driver offers it.

**What the phone must show.** The facts line and a `surfaceflinger.txt` from one plain run (the
game's layer `DEVICE`, no `CLIENT` layer expected); then new-game-through pairs on one build,
each switch against a plain run at one thermal state: the in-play picture rate and GPU lines for
`ICO_VK_PREROTATE=0` (expected slower if the compositor's turn costs what Google measured),
`ICO_VK_SWAP_USAGE=attach`, `ICO_VK_SWAP_FIFO=1` and `ICO_VK_FAKE_D24S8=1` (the last may change
the picture: compare its pictures before reading its time). No figure here is a measurement.
## Where the GPU's time sits by pass

**Why.** On the Pixel 4 XL (Adreno 640, VkRenderPass path, Enhanced 3040 x 1440) the lamps picture
takes about 33 ms of GPU work a picture in play, the boat 27.5, stage 40 25.5, against the 22.2 ms
that 45 pictures a second need. Rows that knock out whole effects price inside the noise, while
the extra break of SCENE at list 0's middle prices +5.5 ms on the lamps frame. One reading: the
time sits in the passes' boundaries (a tiler bins each pass's geometry, then loads and stores each
attachment of each pass), not in what the passes draw. This section puts the phone's own numbers
per pass in one table, lists the passes of the frames in order, and adds what the logs lacked.

### What the phone's logs give

The window's 10 s summary times one replay every 250 ms piece by piece (`port/render/rd_perf.c`
`rd__perf_pass`: one stamp at the start of each render pass, copy, snapshot or present, written
outside any pass). It prints the five most expensive pieces (`window: GPU top passes:`) and six
classes (`window: perf classes a picture`), not every pass; the rc bench prints the baseline's
attachment traffic by piece without times (`bench: frame F | traffic a picture by piece`). The
piece times also carry a tiler's offset: a stamp lands where the GPU was, so a piece holds part of
the binning of the pass after it or the resolve of the one before (the window's own words: "the
last scene pass carries the earlier passes' tile work"). Read with `tools/phone_report.py passes
LABEL` from two release candidates' in-play runs on the phone (run A the earlier, run B the later,
the same Enhanced settings; run B's boat blocks held 83 ms pictures, so the boat
and the others come from run A), the scenes' largest pieces (median over the scene's blocks; share of the scene's median
GPU work; "list 3" and "fog" are SCENE's second pass under the two names it takes, whichever
effect was in force when it began):

| scene (run, blocks, GPU median) | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| lamps: stage 1 scene (8 blocks, 33.15 ms; run B) | list 0 10.90 (33 %) | fog 8.06 (24 %, 5 of 8 blocks) | list 3 7.71 (23 %) | crack fill 2.50 (8 %) | reduction 2.10 (6 %) |
| boat: stage 42 scene (5, 27.60 ms; run A) | list 0 7.96 (29 %) | list 3 7.47 (27 %) | fog 3.53 (13 %, 2 of 5) | reduction 2.05 (7 %) | crack fill 1.96 (7 %) |
| stage 40 scene (6, 25.75 ms; run A) | list 3 7.96 (31 %) | list 0 6.50 (25 %) | fog 3.44 (13 %, 4 of 6) | aura SCENE 2.75 (11 %, 2 of 6) | reduction 2.12 (8 %) |
| hall: stage 43 scene (4, 22.40 ms; run A) | list 0 8.01 (36 %) | list 3 5.62 (25 %) | list 11 2.59 (12 %, 1 of 4) | reduction 2.02 (9 %) | crack fill 1.89 (8 %) |
| first room in play: stage 3 play (3, 19.90 ms; run A) | list 0 7.01 (35 %) | list 3 5.26 (26 %) | reduction 2.07 (10 %) | crack fill 1.89 (9 %) | - |

(list 0 is "before list 0 + list 0": the uploads' stretch joined to it on a tiler.) What kind of
cost each is, from the traffic lines of the same build (stage 40's bench frame 11866, run B) and
the floor's pass table above:

- list 0: the big target's first pass, cleared, its colour, depth and stencil stored (16.7 + 20.9
  MB), every scene draw (143 to 366 draws);
- list 3 / fog: the big target's second pass after the shadow break, its colour, depth and stencil
  loaded (16.7 + 16.7 MB plus the stencil), its colour stored (16.7 MB), few draws (the composites,
  lists 4-6, the fog);
- crack fill, reduction, present, the glow's paste, aura SCENE: a big-target pass each (one store
  of 16.7 to 17.0 MB, the paste and aura loading too), one to five draws;
- small-target passes (the shadow count and levels, the glow's and the aura's chains): each under
  0.2 ms in the top lists, but the aura's ROWBOX 204x1440 at 1.07 to 1.09 ms where it is drawn.

Nothing in these logs says what share of a big pass is its boundary (binning, loads, stores) and
what share its draws. The existing rows that touch boundaries: `floor: one pass more loading and
storing SCENE's colour, nothing drawn` (-0.43 / -0.18 ms) and `... colour, depth and
stencil` (-1.15 / +0.15 on the floor rows' run): noise, but an empty pass may be skipped by the driver; `list 3: SCENE's
pass ended and begun once more after the composites (priced)` (+1.11 / +2.35 / +5.20); `list 0:
SCENE's pass ended and begun once more at its middle (the volumes' merge lost; priced)` (+5.5 on
the lamps frame): that row's second half begins loaded, so the shadow volumes lose their merge into
it and take a pass of their own (`port/render/rd_cost_split.c`): it prices one break and two passes
more, not one boundary.

### What is built

- **Every piece in order, with its median** (`port/render/rd_pass_order.c`, `rd_pass_order.h`):
  each piece of the replays timed piece by piece, told apart by what it is and by its rank among
  the like in its replay (the glow's chain draws WORK0 three times), with its median GPU time, its
  share of the span's median, its draws and the attachment bytes its passes asked for. The window
  prints it every 10 s after the top passes:
  `window: GPU passes in order: 37 timed replays, the span's median 33.70 ms; each piece: ...: 1
  before list 0 none 0x0 0.06 (0 %) 0 draws; 2 VU pre-pass record 1024x18 0.40 (1 %) 2 draws; 3
  list 0 SCENE 3042x1440 ... c 0.0/16.7 d 0.0/20.9 clr 37.6; ...; the medians summed N ms`
  (the form; no phone figure yet). The rc bench prints it once a frame from the baseline's own
  replays timed piece by piece (the one every 250 ms that every replay of the bench already
  takes, so the baseline's timing is not changed):
  `bench: frame F | passes in order (the baseline's replays timed piece by piece, one every 250
  ms): ...`. The bench's timestamp budget is not touched: the pieces use RD_PERF_PASS_MAX's
  indices as before, the calibration its own two. `tools/phone_report.py passes LABEL` reads both
  (per scene, the median of the blocks' medians; per bench frame its line), and older logs from
  their top passes, classes and traffic lines.
- **A boundary priced apart from its bytes**: three cost split rows beside list 0's break, each the
  same break with the attachments' bytes taken out step by step at the pass's begin
  (`rd__cost_split_break_ops`, called from `rd__pass_area_begin`; each op changed counted in the
  row's replaced count; every one changes the picture: priced):
  `list 0: SCENE's pass broken at its middle, its depth and stencil not loaded after (priced)`,
  `list 0: SCENE's pass broken at its middle, nothing loaded after it (priced)`,
  `list 0: SCENE's pass broken at its middle, depth and stencil not stored or loaded (priced)`.
  Against the break row itself: the first gives the depth and stencil reload's share, the second
  the whole reload's, the third the depth and stencil's store and reload; what is left in the
  third is the boundary itself (the binning of a second pass over list 0's second half, the
  colour's store and load, the volumes' own pass). Scene family (the names begin `list 0:`),
  planned after the glow's rows so the 32-row table keeps those first. A small target has no
  pass of more than one draw on these frames (the shadow count and levels, the glow's and the
  aura's chains: one draw a pass), so no break can be put inside one; their passes are priced
  by the existing rows that leave each out (the levels, the blur pairs, the glow's passes).

The rows on lavapipe (lamps 1-1151 at the phone-matched setting, `rd_replay_tool --bench 1` with
`ICO_RD_BENCH_ROWS=pass_broken_at_its_middle,ended_and_begun_once_more_at_its_middle`; times not
meaningful there, the counts are): every variant ran (4 of 4), the picture after the bench the
same bytes; each row 22 passes against the baseline's 20 (the break and the volumes' own pass);
against the baseline, the break row loads +50.1 MB and stores +71.0 MB; `depth and stencil not
stored or loaded` +33.4 / +54.3 MB (`replaced 2`: the first half's depth store, the second half's
depth load; the stencil is loaded and stored inside the shadow window only, so neither is a LOAD
or STORE here); `nothing loaded after it` +16.7 / +71.0 MB (`replaced 2`: the colour and depth
loads; what it still loads is the volumes' own pass). The third row, `its depth and stencil not
loaded after`, ran in the first run (+33.4 / +71.0 MB) and is the one this frame's 32-row table
leaves out now (it is planned last).

### The passes of the frames, in order

`rd_replay_tool --pass-times` (lavapipe at the phone-matched setting: the fake Adreno profile,
no subpass read, the aura's band paste, VkRenderPass objects, anisotropic filtering, Enhanced
3040x1440 Full pixel; the last of two replays). Render passes begun (`stats: render passes`),
then the pieces in order (`>` a full-size pass, 3042x1440 or the window):

| frame | render passes | order |
|---|---|---|
| lamps 1-1151, 1-952, 1-1196 | 20, 20, 20 | VU pre-pass x2; >list 0 SCENE; shadow count 816x448; SHADOW0-2; >DATE snapshot (R8); >list 3 SCENE; >crack fill (SCENE's swap); >glow WORK2 (the lamps); glow ROWBOX 408x1440, WORK0, WORK1, WORK0, WORK3, WORK0; >glow paste SCENE (its rows' area: 736, 960, 1344 of 1440 rows); >reduction DISPLAY; >present |
| boat 42-4436 | 18 | VU pre-pass x2; >list 0; count; SHADOW0-2; DATE snapshot 1519x939; >list 3 (60 draws); aura WORK0, FEED128; >crack fill; snapshot copy 3042x11; >aura SCENE; aura FEED128, ROWBOX 204x1440, FEED128; >reduction; >present |
| stage 40 11867 | 19 | VU pre-pass x2; >list 0; count; SHADOW0-2; >DATE snapshot; >list 3 (22 draws); >crack fill; >aura AURA_WORK (8 draws); aura WORK0, FEED128; >aura SCENE; aura FEED128, ROWBOX, FEED128; >reduction; >present |
| hall 43-6148 | 18 | as the boat's, list 0 346 draws, list 3 32, the DATE snapshot whole |

Full-size passes a picture: lamps 8, boat 6 (its snapshot over a box), stage 40 8, hall 7. The
phone's own floor rows price two of them alone: the reduction (B less C) 2.06 ms and the present
(floor E) 2.13 ms, one full-target draw each.

### The merges asked for, checked

- **(a) A pass ended and begun again on the same target with no reader between.** None on these
  six frames: every boundary has a reader of what the pass before wrote (list 0 | list 3: the
  shadow count reads the stencil, the DATE snapshot SCENE's alpha; list 3 | crack fill: the fill
  reads SCENE's neighbours; crack fill | glow or aura paste: their chains read the filled SCENE
  (the glow's mask, the aura's band); paste | reduction: the reduction reads SCENE; reduction |
  present: the present reads DISPLAY). The window's break counter names the rest on the phone
  (`window: costs a picture: SCENE's pass ended mid-picture ...`): "the same state" 0.0 to 1.0 a
  picture is the shadow break begun again after its chain, "a unit's own pass" the crack fill's (under
  the crack fill 1.0), "another depth" a SCENE pass begun with another depth attachment (0.5,
  under the lists); none is a pass ended for no reader.
- **(b) The side chains moved out of SCENE's passes.** The shadow chain (count, three levels,
  the snapshot) needs list 0's complete stencil and colour and feeds list 3's composites: it can
  only sit in the shadow break, which is required on this profile (no local read; the
  [shadow break's stencil](#the-shadow-breaks-stencil) section). The glow's chain reads the
  filled SCENE (its mask) and feeds the paste: it can run neither before the fill nor after the
  paste. The aura's chain is split around the fill (WORK0 and FEED128 before it, the rest
  after); that unit is the aura's (not built here).
- **(c) Clear-only passes.** None in these traces. The phone's traffic line shows AURA_WORK's
  pass with draws on stage 40 (8 draws, 16.7 MB stored, 20.9 MB of depth loaded); its clear-only
  form on the halls is [AURA_WORK's clear-only pass](#aura_works-clear-only-pass-and-why-its-self-test-refused).
- **(d) The present.** Two passes on this profile: the reduction into DISPLAY (cleared, stored)
  and the present into the window (one draw). No 2D layer adds a pass on these frames (list 11's
  draws are in SCENE's passes; the present draws one sprite). The one form that removes a pass,
  the reduction folded into the present, was measured on the phone as a loss (+1.0 to +3.4 ms;
  [RENDER_PERF_2.md](RENDER_PERF_2.md#the-present-fold-removed)) and removed.
- **(e) A boundary's unit price.** The three break rows above; with the floor rows (an empty
  pass more: noise, so the driver may skip it) and the two existing breaks.

No exact merge was found to build: every pass on these frames is held by a reader of the pass
before it, a data dependency of a chain, or the profile's lack of a local read. Whether the
boundaries are the cost is the break rows' question; the passes-in-order line gives each big
pass's share in play. What the phone prints next: the 10 s line `window: GPU passes in order:`
per block, `bench: frame F | passes in order (...)` per bench frame, and the three break rows
in the scene family on every frame with list 0's draws (`ROWS=pass_broken_at_its_middle`).
## Experiments priced by rows

**Why.** The Pixel 4 XL misses 22.2 ms a picture on the lamps, the boat, stage 40, hall 43 and
the letterboxed first room. Every reversible idea on the decision table that had no phone price
is built here as an rc bench row (`port/render/rd_try_rows.c`, `rd_try_rows.h`; ROWS=tryrev, the
adreno family alone, so a run without ROWS keeps its length), so the phone prices it; what ships
is decided from the prices. Most rows change the picture: none is on in play, and each row's
difference against today's picture was measured on lavapipe at the phone's setting
(`rd_replay_tool` with the fake Adreno words, `ICO_VK_FAKE_NO_DST=1`, `ICO_RD_AURA_PASTE=band`,
`ICO_VK_LEGACY_PASSES=1`, `--enhanced --present 3040x1440 --full-height --full-pixel
--game-selftests --filter anisotropic`; the row by the tests' word `ICO_RD_TRY_ROW=k`), by
`tools/png_level_diff.py` (the largest level difference over R, G and B, and the pixels more
than 2 levels apart, of 4,377,600).

| row (selection name, ROWS=tryrev) | what it changes | lavapipe frame | largest level / pixels over 2 (of 4,377,600) / differ at all | replaced on that frame (bench) |
|---|---|---|---|---|
| `tryrev: the aura's work buffer at the game's size (priced: the picture changes)` | AURA_WORK drawn at the GS frame's size (816x448) instead of 3042x1440, with a depth of its own taken down from SCENE's by `depth_down_ps` once a replay (a pass more, the lamps' `lowresFill`); the WORK0 sprite reads it as at 1x | stage 40 worst-40-11867 | 10 / 5,822 (0.133 %) / 37,391 | 15 draws moved; 21 passes against 19 |
| `tryrev: list 11's fade folded into the reduction (priced: the picture changes)` | the fades fold's rounding refusal ("two steps between levels on one row after the hardware filter") not made: the run's steps applied after the reduction's sample, list 11's pass gone (DIVERGENCES VD-27 wider) | letterboxed first room with the fade on (a phone capture, frame 12359) | 2 / 0 / 2,073,277 | 5 sprites folded; 22 passes against 23 |
| `tryrev: the scene at 0.85 of its size, upscaled (priced: the picture changes)` | every named target made again at 0.85 of the scale each way (2584x1224), the present drawing it over the same 3040x1440 window | lamps worst-1-1151 | 214 / 186,748 (4.27 %) / 1,604,844 | a replay at the size (1) |
| `tryrev: the scene at 0.75 of its size, upscaled (priced: the picture changes)` | as above at 0.75 (2280x1080). Below 3x the shadow levels take the scene's scale (9 passes a shadow, `rd_shadowres.c`), so this row also prices that chain | lamps worst-1-1151 | 212 / 288,511 (6.59 %) / 1,751,791 | a replay at the size (1) |
| `tryrev: the glow's WORK2 at the game's size (priced: the picture changes)` | the lamps' LOWRES in force (`rd_lamps.h`): WORK2 at the GS frame's size with its own depth, the glow chain one level smaller | lamps worst-1-1151 | 63 / 63,242 (1.45 %) / 78,084 | a replay with WORK2 at the size (1); 21 passes against 20 |
| `tryrev: the fog at half size, a depth-aware upsample (priced: the picture changes)` | the fog's colour and factor drawn by its own entry with the blend off into a small target of its own (half of SCENE each way, 1521x720) in a pass of its own at the begin of the pass that holds the fog (where SCENE's pass is ended anyway, its depth source ready), from the fog draw's words kept at the replay before (the bench replays one frame); the fog's draw then turned to `try_fog_up_ps` with its own key and blend: four loads of the small target (none fogged: discarded before any depth read), the fog's Z test at the pixel, the bilinear mean where the four texels' depths lie within 2 % of the pixel's, else the texel of nearest depth (`rd_try_fog_half.c`) | lamps worst-1-1151; boat worst-42-4436; stage 40 worst-40-11867; hall worst-43-6148 | 197 / 10,088 (0.230 %) / 29,378; 37 / 1,943 (0.044 %) / 187,751; 8 / 173 (0.004 %) / 164,967; 2 / 0 / 20,899 (each against a two-replay baseline: the row draws from the replay before's words) | 1 fog draw turned on the lamps and the hall; 21 passes against 20 (lamps), 19 against 18 (hall): the small pass |
| `tryrev: the fog at quarter size, a depth-aware upsample (priced: the picture changes)` | as above at a quarter each way (761x360) | the same four frames | 195 / 12,217 (0.279 %) / 31,167; 41 / 2,427 (0.055 %) / 192,591; 13 / 1,484 (0.034 %) / 169,385; 3 / 12 / 21,425 | 1 fog draw turned on the lamps and the hall; 21 against 20, 19 against 18 |

**Rows already on the bench (not built again).** The crack fill off ("the crack fill off
(priced: the picture changes)") and its taps off ("the crack fill's taps off (its pass and copy
alone; ...)"), the fog alone not drawn, the shadow window off (the whole shadow chain), the three
shadow composites not drawn, the glow not drawn, the aura not drawn, and lists 4-6's sheets at
full size against the reduced form: these re-anchor the ladder as they are.

**Not built in this batch, and why.**
- The aura's chain with one pass fewer: no two neighbouring passes of the chain share a target
  (AURA_WORK, WORK0, FEED128, SCENE, FEED128, ROWBOX, FEED128), and each reads the one before, so
  joining two needs a new fragment entry doing both steps and a fragment slot retired for it. The
  bound is "the aura not drawn".
- The crack fill only over the cells where seams lie: it keeps the fill's pass and its copy and
  removes taps, so "the crack fill's taps off" is its bound as it stands.
- The fog at half size is built (the two rows above). Where it can go on this profile: the fog draws inside SCENE's open pass after the shadow break, and the profile cannot read that pass's own attachments; the small target is a texture of its own, so the fog's draw may sample it, and its pass sits where SCENE's pass is ended anyway (the begin of the pass that holds the fog, rd_fog_ro.c `rd__fog_early_take`). No full-target pass is added: the rows add one small pass (21 passes against 20 on the lamps) and keep one full-target draw, so what they can save is the fog entry's per-pixel work over the discarded and kept pixels, not a pass. On these frames at the phone's setting the fog was drawn by `fog_lut_ps` (the straight entry's gate kept it), so the small pass draws `fog_lut_ps` with the blend off; stage 40's picture also differs from itself between runs (its aura feeds back picture to picture), so part of its difference is not the row's.
- The shadow composites from a half-size result in one full-target draw (not built). The form: in the shadow break (list 0's colour complete, so SCENE's alpha is the DATE snapshot's input), one small pass evaluates every composite layer's level read, GREATER and DATE at half size and folds the layers into one colour and one factor (Cd T + P: T the product of the layers' (1 - As), P their sum each weighted by the layers after it); one full-target draw in list 3's pass applies it with the composites' blend, and the three layers and the DATE snapshot's own pass are skipped. It needs two fragment entries (the small evaluator and its upsample: the fog's upsample reads the fog's table and Z words, not the levels), while one slot was freed here, and the skip of the composite draws and the snapshot sits in the replay's screen draws and `rd_replay.c` (at its cap: 406 bytes left after this batch's hook). Next with another retired slot.
- The second SCENE pass's fixed work in one draw (the fog and the composites by one blend; not built, it rests on the form above). It cannot be exact: two blends one after the other store an 8-bit value between them, one combined blend does not. Measured over 2,000,000 random (destination, two colours, two factors in 128ths) with each store rounded half up: 248,373 (12.4 %) differ, by 1 level at most. So it is an experiment row whatever its form.
- The crack fill inside the reduction's shader (not built). Its test reads SCENE's depth (`crack_test.hlsli` `crack_at` on the depth copy), so the reduction would need SCENE's depth kept to its pass (today the last store may drop it, `ICO_RD_LAST_STORE`), and a new reduction entry (a slot). What lies between the fill and the reduction reads the filled SCENE: on the lamps the glow's WORK2 mask and its paste into SCENE, on the boat and stage 40 the aura's band and paste, then lists 7 to 11; a fill moved to the reduction leaves those reading the unfilled seams (the picture changes there) and fills seams the pastes have already drawn over. The existing pair "the crack fill off" and "the crack fill's taps off" bounds it: what the fill's own pass and copy cost is what the reduction form could save at most.
- The cut-out cards split by cell: the draw split belongs in the VU replay, which is at its file
  cap; the earlier count found 0.078 M of 28.8 M fragments in empty cells and the opaque-cell
  share is not counted.
- The shadow composites as one draw: removed before as no gain, and its form has not changed.
- FSR 1 on the scale rows: FSR 1 is in force only where the picture has fewer texels than the
  window at 1x or after Downsampling; the scale rows use the present's own upscale.

**The letterboxed first room and the paused room on the bench.** The 16-frame bench set has neither. A second frames folder for `tools/phone_run.py frames-bench --frames DIR` holds the phone's captures of the first room's letterboxed shot with the fade on (room3-shot, frame 12359) and the paused first room (pause, frame 12791), with a manifest.tsv in the capture's own form (name, kind, stage, number, effects, bytes, SHA-256, build, commit, settings, source; kinds room3 and pause). `frames_of` reads both (their SHA-256 checked), and the lavapipe bench loads and runs both: room3-shot 23 passes, pause 20 passes, every variant ran (3 of 3 each), the baseline against itself 0 differing. The folder lives on the build host beside the other bench frames (dumps are not committed).

**Reading the scale rows.** The two scale rows say how the picture's time follows its pixel
count on the device: 0.85 keeps 72 % of the texels, 0.75 keeps 56 %. A picture whose time falls
in step with the texels is bound by fill; one that hardly moves is bound elsewhere (vertices,
passes, the clock). On lavapipe a scale row's first replays after the targets are made again run
the start-up checks again; they fall in the warm-up on the bench.

## The vertex and binning side of the big passes, priced

**Why.** On the Pixel 4 XL (Adreno 640, a binning tiler: a pass's vertex work runs once to bin
and again to render) the phone's piece times put list 0's pass at 10.90 ms on the lamps picture,
7.96 on the boat, 8.01 on the hall and 7.01 in the first room, and SCENE's second pass (list 3's:
the shadow composites, the fog, lists 4 to 6) at 5.26 to 7.96 ([Where the GPU's time sits by
pass](#where-the-gpus-time-sits-by-pass)). List 0's whole fragment work is worth about 3 ms
([List 0's fragment work, priced](#list-0s-fragment-work-priced)) and a one-draw full-size pass
floors at about 2.1 ms (the reduction 2.06, the present 2.13). What is left of list 0 was the
question: the vertex shaders, the binning, the draw calls and state, or the pass's clear and store.

### The account (CPU and lavapipe)

Two counts, both on the frames' dumps:
- `rd_replay_tool --no-device --l0-fill 3042x1440` now prints `l0 geometry:` lines after the
  account (`tools/rd_replay_l0acct.c`, `rd_zhide.h` `RdZhideGeo`, counted in `rd_zhide_model.c`
  `zhGeo` on the model's raster of list 0's VU draws on SCENE): by VU program and in all, the
  draws, the triangles drawn (each a kick, not hidden by its mark) and their indices, the distinct
  vertices they name, and each triangle by what reaches the raster: a corner without a GS position
  (the GPU clips it), every corner placed but its box off SCENE, on SCENE but holding no texel
  centre (zero area or a sliver), and the rest by their winding on SCENE.
- `rd_replay_tool ... --stats` now prints `vtx price: SCENE pass N of the last replay` lines
  (`rd_vtx_price.c`, armed by `--stats`): SCENE's first render pass of the replay (list 0's) and
  its second (list 3's), each with its GPU draws, the indices or vertices submitted and the
  instances by bound vertex shader (a merged run of the native draw is one GPU draw), and the
  pipeline changes between its draws.

List 0 on the CPU (`l0 geometry:`, every program; the six frames, phone-matched SCENE 3042x1440):

| frame | draws | triangles | vertices named | a corner clipped | off SCENE | on SCENE, no sample | with samples |
| --- | --- | --- | --- | --- | --- | --- | --- |
| lamps 1-1151 | 45 | 16,214 | 28,158 | 1,201 | 11,036 | 32 | 3,945 (24 %) |
| lamps 1-952 | 54 | 17,157 | 29,411 | 1,258 | 6,653 | 120 | 9,126 (53 %) |
| lamps 1-1196 | 44 | 16,161 | 28,039 | 1,603 | 11,043 | 27 | 3,488 (22 %) |
| boat 42-4436 | 133 | 44,155 | 103,753 | 337 | 2,236 | 9,895 | 31,687 (72 %) |
| hall 43-6148 | 366 | 29,136 | 55,288 | 1,459 | 10,089 | 1,299 | 16,289 (56 %) |
| stage 40 11867 | 94 | 27,063 | 53,315 | 719 | 22,076 | 324 | 3,944 (15 %) |

By program on the lamps frame: prelit 16 draws, 6,741 triangles (1,330 with samples), skin spec 29
draws, 9,473 (6,836 off SCENE, 2,615 with samples); the boat: prelit 80 draws, 32,237 triangles,
lit 19 draws 2,594, skin spec 34 draws 9,324 (5,203 of them on SCENE without a sample: small
far triangles). The windings split about evenly on every frame (lamps 1,950 clockwise, 1,995
counter-clockwise) because a strip's triangles alternate their order: a back-face test would need
each strip's parity, which the account does not model. So list 0 submits 16,000 to 44,000
triangles a picture (48,000 to 132,000 indices), and three quarters of the lamps' and four fifths
of stage 40's are clipped or off SCENE before the raster: what they cost is their vertex and
binning work alone.

The GPU draws on lavapipe (`--stats`, the phone-matched setting with ICO_VK_FAKE_NO_DST=1,
ICO_RD_AURA_PASTE=band, ICO_VK_LEGACY_PASSES=1 and `--filter anisotropic`; the native draw on
after its start-up check):

- lamps 1-1151, list 0's pass: 144 GPU draws, 97,479 indices, 33 pipeline changes between draws:
  `vu_native_prelit_vs` 43 draws 9,231 indices, `vu_main_vs` 33 draws 26,664 (the record path:
  the commands the native draw does not take), `vu_native_prelit_marks_vs` 12 draws 3,624,
  `vu_native_skin_vs` 41 draws 48,177, `vu_native_lit_vs` 4 draws 384, `sprite_world_vs` 10 draws
  9,396 vertices (the shadow volumes), `blit_vs` 1 draw. List 3's pass: 4 draws, 24 vertices
  (`sprite_world_vs` 3, `sprite_ui_vs` 1): the composites and the fog, no mesh draw, so its 7.71 ms
  on the phone is fill and its load and store, and the list 3 repeat rows have nothing to repeat
  on the lamps frames.
- boat 42-4436, list 0's pass: 177 GPU draws, 188,892 indices, 40 pipeline changes:
  `vu_native_prelit_vs` 58 draws 89,541, `vu_native_skin_vs` 58 draws 39,822,
  `vu_native_prelit_marks_vs` 5 draws 22,215, `vu_main_vs` 3 draws 11,250, `vu_native_lit_vs` 18
  draws 9,126, `vu_native_lit_marks_vs` 2 draws 1,578, `vu_native_grid_vs` 7 draws 384,
  `sprite_world_vs` 18 draws 14,952 vertices, `blit_vs` 8 draws. List 3's pass: 24 draws, 1,464
  indices: `sprite_world_vs` 19 draws 114 vertices, `vu_native_lit_vs` 4 draws 1,344 (its only
  mesh draws), `sprite_ui_vs` 1.

So list 0's pass binds a pipeline about once every four draws and submits 97,000 (lamps) to
189,000 (boat) indices; the native draw takes all but 3 to 33 of its mesh draws. Instancing: none
(one instance a draw). Index reuse: the native draw's shared lists name a strip's vertices once
(rd_vu_share.h), so its invocations are about the vertices named (the CPU's count above), the
record path's (`vu_main_vs`) three a triangle.

### The rows

Nine rows of the scene family (`port/render/rd_vtx_price.c`, `rd_vtx_price.h`; block
`RD_BENCH_S_VTXP0` .. `RD_BENCH_S_VTXP_LAST` at the end of `rd_bench.h`'s enum), every name ending
"(vertex price)", so `ROWS=vertex_price` takes them all (`rd_replay_tool`:
`ICO_RD_BENCH_ROWS=vertex_price` with `--bench 1 --bench-candidates DIR`); a word of a name takes
fewer (`drawn_twice` the four repeats, `nothing_drawn` the two empty passes). They act at the GPU
draw itself (`rd_occlusion.c` `rd__replay_draw`, `rd__replay_draw_indexed`), in SCENE's first or
second render pass of the replay (noted at `rd_pass_area.c` `rd__pass_area_begin`); a mesh draw is
one whose bound vertex shader (`rd_drawjoin.c` `rd__dj_bound`) draws a VU mesh, grid or skinned
command. Each adds the GPU draws it changed to `g_rdPerf.rowReplaced`.

| row | what it prices |
| --- | --- |
| `list 0's opaque mesh draws drawn twice, the same draw again (vertex price)` (exact) | the marginal vertex, binning, raster and fragment cost of list 0's opaque mesh draws: each draw with blending off, no stencil and no destination read is drawn again at once (under GEQUAL or GREATER the repeat writes what the draw wrote: the bench's picture check holds the bytes) |
| `list 0's mesh draws drawn twice, the repeat writing nothing (vertex price)` | the same with no colour output: the repeat with colour and depth writes off (its depth test kept): vertex, binning, raster and depth test |
| `list 0's every other mesh draw left out (vertex price)` | half the draws (and about half the triangles) |
| `list 0's mesh draws with their first half of triangles alone (vertex price)` | half the triangles at the same draw count: read against the one above, the draws' share against the triangles' |
| `list 0's mesh draws each split in two, the same triangles in order (vertex price)` (exact) | twice the draw calls at the same work: the cost of a draw call (draws of 6 triangles or more) |
| `list 0's pass with nothing drawn, its clear and store alone (vertex price)` | the pass's floor on this frame (the shadow volumes in it left out too, so the shadow count reads an empty stencil after it) |
| `list 3's pass with nothing drawn, its load and store alone (vertex price)` | the same for list 3's pass (its composites, the fog and lists 4-6 not drawn) |
| `list 3's pass's mesh draws drawn twice, the same draw again, blended too (vertex price)` | every mesh draw of lists 4-6 drawn again at once, blended ones too (no mesh draw of list 3's pass has blending off on the boat, stage 40 or the lamps: a blended repeat adds its colour again, so it is priced, not exact) |
| `list 3's pass's mesh draws drawn twice, the repeat writing nothing (vertex price)` | the second row's form over lists 4-6's mesh draws |

Each logs once a frame `rd: vtx price: <row>: SCENE's pass P of the replay (the rc bench's row;
replay R; reported once a frame)`. Rows not built, and why:
- a pass-through vertex shader with CPU positions (the brief's (a)): the phone has priced the
  vertex form already. The native draw off (the record path: the vertex pre-pass and `vu_main_vs`
  three times a triangle, the heaviest vertex form the port has) read on the lamps picture of one
  release candidate's bench +0.95 ms of GPU (44.28 to 45.23, outside the quartiles) and +0.47 ms
  of picture on another lamps frame; and the hall's floor rows put lists 0-2's draws under a
  one-pixel scissor (every vertex, binning and draw kept, no pixel) at 0.93 ms above the same
  passes with no draws (5.48 against 4.55 ms). A leaner vertex entry can save only part of what
  the vertex stage costs, so it waits for the repeat rows; a CPU form reusing the culler's
  positions is not the GPU's bytes (the culler's model rounds its own way: `rd_zhide_model.c`
  `zhVertex` uses `vu1ref_region_position` and a float divide, where the native draw's position
  is the vertex shader's), so it would need the native draw's gate, not a byte check;
- the off-screen and back-facing triangles removed by rebuilt index lists: the GPU clips them
  before the raster, so what is left is their vertex and binning share, which the repeat rows and
  the half-triangle row bracket; a culled list would change the shared vertices' lists
  (`rd_vu_share.h`) and the native draw's marks forms, which no bench row may do lightly;
- consecutive draws merged: the native draw already merges consecutive draws of one state into
  one GPU draw through its merge build (`docs/port/NATIVE_DRAW.md`); the split row prices what one
  more draw call costs instead.

**Lavapipe** (the phone-matched setting above, `--bench 1 --bench-candidates DIR`; times
meaningless there, counts and bytes only):
- lamps 1-1151, `ROWS=drawn_twice`: `bench: done; every variant ran: 3 of 3`; `list 0's opaque
  mesh draws drawn twice, the same draw again` replaced 16 draws (draws +16: only 16 of list 0's
  133 mesh draws have blending off), pictures compared 4, differing 0; `... the repeat writing
  nothing` replaced 133 (draws +133); the picture check 7 compared, 0 differing; the picture after
  the bench the same bytes.
- lamps 1-1151, `ROWS=left_out,first_half,split_in_two,nothing_drawn` (16 variants, the other
  rows those words name among them): every variant ran 16 of 16; `list 0's every other mesh draw
  left out` replaced 66 (draws -66); `... first half of triangles alone` replaced 133 (draws +0);
  `... each split in two` replaced 114 (draws +114: the mesh draws of 6 triangles or more),
  pictures compared 4, differing 0; `list 0's pass with nothing drawn` replaced 144 (draws -144:
  every GPU draw of the pass, the volumes' included); the picture check 31 compared, 0 differing;
  the picture after the bench the same bytes.
- boat 42-4436, `ROWS=load_and_store_alone,drawn_twice`: list 0's opaque repeat replaced 71
  (draws +71), pictures compared 4, differing 0; list 0's repeat writing nothing replaced 151;
  `list 3's pass with nothing drawn` replaced 60 (draws -60); list 3's repeat writing nothing
  replaced 39 (its mesh draws: lists 4-6's sheets, every one blended); `list 3's pass's opaque mesh
  draws drawn twice` in its first, opaque-only form replaced 0 (no mesh draw of the boat's list 3
  pass has blending off; stage 40 the same), so the row now repeats the blended ones too. The
  picture check 11 compared, 0 differing; the picture after the bench the same bytes.
- boat 42-4436, `ROWS=same_draw_again,blended_too`: `list 3's pass's mesh draws drawn twice, the
  same draw again, blended too` replaced 39 (draws +39); every variant ran 3 of 3; the picture check
  7 compared, 0 differing; the picture after the bench the same bytes.
The bench lists its variants up to a cap of 160, and on the lamps frame these rows sat past it
(`... (past the bench's 160 variants)`), so a run naming them by ROWS was never offered them. Now,
where the host's ROWS name rows by words alone (no family word), a row they do not name is not
listed (`rd_bench.c` `put`, through `rd_bench_variants_rows` from `rd_bench_run.c`), so the cap
counts the named rows; a run without ROWS, or naming a family, lists as before.

### The decision rule

No ms predicted; "clearly" is outside the baseline's quartiles with the same sign every round.
0. Read the repeat writing nothing first: it doubles every mesh draw (133 on the lamps frame,
   151 on the boat), where the opaque repeat doubles only the draws with blending off (16 of 133
   on the lamps frame, 71 of 151 on the boat).
1. `list 0's pass with nothing drawn` against the baseline gives the pass's floor on the frame
   (list 0's piece time less the row's saving). If the floor is most of list 0's piece (near the
   2.1 ms of a one-draw full-size pass or above it), the cost is the pass itself: its clear and its
   store of colour, depth and stencil (39.42 MB on the lamps frame). List 3 loads all three and the
   fog reads the depth, so the store cannot go; what can change is the depth format: the pass
   stores D32F_S8 (4 bytes of depth and 1 of stencil a texel); a D24S8 target would store 3 of
   depth. Whether a 24-bit depth holds every GS Z these frames draw in the same order is not
   checked here (it needs the depth's mapping proved for 24 bits), so it is a candidate for its
   own check, not an exact cut.
   The same reading for `list 3's pass with nothing drawn`.
2. If the floor is small and `... the repeat writing nothing` is clearly above the baseline, the
   vertex, binning and raster side is real: then the split row says whether draw calls carry it
   (clearly above: fewer draws, longer merged runs) and the half rows whether triangles do (the
   half-triangle row clearly below and the every-other-draw row no further below: triangles; the
   other way: draws). A triangle-carried cost with most triangles off SCENE (the account) points
   at a CPU cull of whole batches off SCENE before the draw; a vertex-carried one at a leaner
   native entry. A CPU-side transform for drawing would have to give the native draw's bytes (it
   does not today: the note under the rows), so it is the gate's form, not an exact cut.
3. If the repeat writing nothing is inside noise and `... the same draw again` is clearly above,
   the repeat's own cost is its fragments and writes (the fragment price rows' side), not the
   vertices.
4. Neither repeat clearly above and the floor small: list 0's time is its raster and depth test of
   the pixels (the hall's one-pixel scissor already says so there), not its vertices or draws.

## The traffic ledger

On the Pixel 4 XL (Adreno 640, a binning tiler) a picture's time follows its big targets' load and store
megabytes, not its draws or shader weight (the vertex price rows above). `rd_replay_tool --traffic` prints
every render pass of a frame in order with, per attachment (colour, depth, stencil), its load op and MB,
its store op and MB, and for each load and store the first later reader of those bytes: a draw that blends
over them, depth- or stencil-tests against them or samples them, a copy, the presentation, or none
(`port/rhi/rhi_ledger.h` for the rules; recorded beside the RHI forwarders only when the tool turns it
on). A pass that loads and stores bytes without reading them carries them to the next reader; a load no
draw of its pass reads is kept for its store's reader (a draw's coverage is not known, so a draw never
kills bytes). MB are 2^20 bytes, as the phone's `GPU passes in order` line.

The phone's form on lavapipe: `ICO_VK_FAKE_VENDOR=0x5143 ICO_VK_FAKE_ADRENO=1 ICO_VK_FAKE_NO_DST=1
ICO_RD_AURA_PASTE=band ICO_VK_LEGACY_PASSES=1 ICO_RD_RO_STENCIL=layout`, the pixel cost runs' switches
(`ICO_RD_GLOW_FOLD=0 ICO_RD_UINT_VIEW=0 ICO_RD_AURA_BOX=1 ICO_RD_PASS_AREA=1 ICO_RD_SHADOW_MERGE=1
ICO_RD_CLEAR_CARRY=on ICO_RD_CLEAR_SKIP=on ICO_RD_LAST_STORE=on ICO_RD_LATE_PASS=1 ICO_RD_DEPTH_COPY=0
ICO_RD_DATE_AREA=1 ICO_RD_DEPTH_ALONE=1 ICO_RD_FOG_EARLY=1 ICO_RD_SHADOW_RECTS=1 ICO_RD_TAIL_DEPTH=1
ICO_RD_VU_EARLY=1 ICO_RD_ZERO_CUT=1`), `--enhanced --present 3040x1440 --full-height --full-pixel
--game-selftests --filter anisotropic`. Each frame's whole ledger is in
`docs/port/evidence/traffic/ledger-<frame>.txt` (the lamps one: [ledger-worst-1-1151.txt](evidence/traffic/ledger-worst-1-1151.txt)).

| frame | passes | full-size | MB loaded | MB stored | MB a picture | with no reader |
|---|---|---|---|---|---|---|
| lamps 1-1151 | 20 | 7 | 60.4 | 141.5 | 201.8 | 0 |
| lamps 1-952 | 20 | 7 | 63.0 | 144.1 | 207.0 | 0 |
| lamps 1-1196 | 20 | 7 | 67.4 | 148.5 | 216.0 | 0 |
| boat 42-4436 | 18 | 6 | 51.2 | 127.2 | 178.3 | 0 |
| stage 40 11867 | 19 | 8 | 51.2 | 146.7 | 197.8 | 0 |
| hall 43-6148 | 18 | 7 | 51.2 | 130.0 | 181.1 | 0 |
| letterboxed room (room3) | 23 | 9 | 68.4 | 168.4 | 236.7 | 0 |
| paused room | 20 | 8 | 68.2 | 162.7 | 230.8 | 0 |

The phone's bench prints the lamps 1-1151 baseline at 21 passes, 64.57 MB loaded and 157.45 stored, one
full-size store more than here. The same frame at the build's own defaults (only the device fakes and
`ICO_RD_RO_STENCIL=layout`) is 22 passes and 318.4 MB, and with `ICO_RD_FOG_EARLY=0` alone 318.8 MB: the
fog early unit is worth 117 MB on this frame and the phone's form above has it.

**What it found: no load or store without a reader on any of the eight frames.** The store plan, the
read-only stencil and the pass cuts already removed every unread store. The suspects named from the
phone's in-play table, one by one:
- The glow's lamps pass on WORK2: loads SCENE's depth (16.7) for the lamps' GEQUAL test, its stencil
  DONT_CARE, its depth not stored (the store plan); its colour (16.7) is read by the rows pass into ROWBOX.
  The in-play depth store and the second and third WORK2 passes are not in these frames.
- The fog's own pass: in this form the fog is drawn inside SCENE's second pass ("list 3": 7 draws on
  1-1151, the fog's draw sampling the read-only depth). The in-play table's separate `fog` and `list 3`
  pieces are that pass named by the effect in force when it began; the phone's own count (`fog early:
  776 fogs in SCENE's open pass ... of 961`) agrees. Both orders are priced by the fog early row.
- The crack fill's store (16.7) is sampled by the glow's paste (lamps), the motion blur (room3, paused)
  or the aura's paste; the glow's paste (lamps, already over its rows: 8.5 / 11.1 / 15.6 MB each way) is
  read by the reduction; the reduction's store by the present; the present's store is presented.
- List 11 loading depth: not in these frames (the late join puts list 11's draws in the aura's pass).
- Loads of a target every pixel of which an opaque draw rewrites: only small targets (the shadow levels,
  the glow's and the softening's blur targets, FEED128), 0.7 to 1.2 MB a frame in all; every big pass's
  load is read (list 3 blends over SCENE, the aura's alpha-only paste keeps RGB).
- Depth-stencil attached and never used: none (every depth load is read by a test or a sampler).

**Structural candidates (not built: none is exact and contained).**
- The glow's paste joined to the crack fill (lamps): one full-size pass and the paste's area each way
  (17.0 / 22.2 / 31.2 MB on 1151 / 952 / 1196). The glow chain between them writes SCENE's depth in the
  lamps' pass with its store DONT_CARE, and the fill reads SCENE's depth; a store op NONE keeps memory
  only where the pass writes nothing, so moving either past the other reads other depths.
- The motion blur's and the aura's paste passes on SCENE (room3, paused): 33.4 MB (one store, one load)
  if they were one pass; between them the 3042x11 border rows are copied from the blurred SCENE for the
  paste to sample, so a break stays.
- The reduction straight into the window's image: DISPLAY's 16.7 MB store and the present's read of it;
  DISPLAY is what the presenter shows again between pictures, so it stays (the present fold, which
  removed it with heavier shaders, was a measured loss).
- D24S8 for SCENE's depth: list 0's stencil store (4.2 MB) and the D32F depth's 4 bytes a texel become 4
  together, priced on the phone apart.
- SCENE's stencil out of loads that need the depth alone: nothing left (the read-only pass and the lamps'
  pass load it DONT_CARE already).
