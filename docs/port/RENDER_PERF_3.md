# The renderer's performance records, continued further

The renderer's performance records continued from [RENDER_PERF_2.md](RENDER_PERF_2.md) (the repo
keeps every file under 256 KiB): stage 40's lists 7-9 accounted, the aura's paste in floats,
and per-pixel integer arithmetic accounted.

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
to free the fragment slot that the sheets' zero-term discard takes ("The zero-term discard"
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

## The zero-term discard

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
