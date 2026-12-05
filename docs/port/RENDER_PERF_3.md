# The renderer's performance records, continued further

The renderer's performance records continued from [RENDER_PERF_2.md](RENDER_PERF_2.md) (the repo
keeps every file under 256 KiB): stage 40's lists 7-9 accounted, the aura's paste in floats,
per-pixel integer arithmetic accounted, and the render thread's CPU a picture (the walk and the
interpolation) accounted, with the zero cut's sprite test from a footprint table.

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
before it is crack_straight_22_ps 4 353 624. The aura lean below takes 0 of 0 here: no paste
reaches fx_straight_aura_ps. The phone takes the split through the band because its profile's
tile class sets `RdProfile.auraBand`; lavapipe needs `ICO_RD_AURA_PASTE=band` as well as
`ICO_VK_FAKE_NO_DST=1` to take the same path (without it lavapipe draws the paste whole, "no local
read and no band's snapshot here"). On this picture the full-size cost in list 8 is
fx_const_straight_ps's alpha-only fill: no texel read, no integer arithmetic. No load or store
that nothing reads, and no draw that changes no pixel, was found here either.

## The aura's paste in floats

`port/render/rd_aura_lean.c` (`rd_aura_lean.h`), `port/shaders/post_lean.hlsl`
`fx_aura_lean_ps` (POST_LEAN=3, the ICO_FX_BLEND build).

**Why.** The account above leaves one full-size draw in lists 7-9 with integer texel arithmetic:
the paste drawn whole by fx_straight_aura_ps over 4.37 M texels. On the same phone the reduction's
draw lost about 3 ms when the same kind of integer arithmetic was written in floats
(`rd_reduce_float.h`). The lean entries of `rd_post_lean.c` cover the glow's paste and the motion
blur only for RGBAQ 128 (MODULATE the identity); the aura's paste draws RGBAQ 64 64 64 128 with
the As blend.

**What.** fx_aura_lean_ps keeps fx_straight_aura_ps's statements for the texel's position and
computes the GS bilinear, MODULATE with TCC by any RGBAQ, the blend `((Cs - Cd) As >> 7) + Cd`
with COLCLAMP, PABE and FBA in floats. Each step is exact: every value is an integer or a fraction
with a power-of-two denominator whose numerator is at most 65 025, and `floor` is the arithmetic
shift's rounding for either sign. `rd_fx_straight.c` still draws the split (the inside under a
scissor, fx_blend_ps beside it); only the inside's pipeline is swapped (`rd__aura_lean_pick`), so
the passes, the draws and the texels drawn are the same.

**Exact.** The start-up self-test is fx_straight_aura_ps's own (`rd__fx_straight_check_inside`):
the sprite drawn three times into one random destination (fx_blend_ps whole, the split with
fx_aura_lean_ps inside, fx_blend_ps whole again) at 3.75x3.214 and 2x, three forms (RGBAQ 64 64
64 128 with both clamps, PABE over REPEAT with As 200, FBA with As 77), every byte compared. On by
default where it passed; off for a start after a lost one (ICO_LOSS_ROW). `ICO_RD_AURA_LEAN=0|1|
sabotage` is the tests' word (no config key); sabotage gives the split's first band another RGBAQ,
so the check must refuse.

**Proof on the stage 40 picture** (lavapipe, the setting above): with ICO_RD_AURA_LEAN=0 and =1
the replay draws 191 draws in 19 passes both ways; the paste's pass shades 4 367 206 fragments by
fx_straight_aura_ps, then the same 4 367 206 by fx_aura_lean_ps, its two strips beside by
fx_blend_ps (6 084 and 7 190) both ways; the presented picture is byte for byte the same. The
module is 1 880 SPIR-V words against fx_straight_aura_ps's 2 042. Its price on the phone is not
measured yet: the rc bench's pair "the aura's paste drawn whole with its inside's arithmetic in
floats (fx_aura_lean_ps): on" and "...: off (fx_straight_aura_ps)" (`RD_BENCH_S_AURA_LEAN_ON`,
`_OFF`, the effects family, each counting the insides it drew in `rowReplaced`) is the measure.

**Lines.** Once a run: `rd: aura lean: self-test of fx_aura_lean_ps inside fx_straight_aura_ps's
split against fx_blend_ps whole: passed: N texels the same, M of them inside, ...`, the state line
`rd: aura lean: the aura's paste drawn whole with fx_straight_aura_ps's inside by fx_aura_lean_ps
(...): on (...)` and `rd: aura lean: the aura's paste's inside drawn by fx_aura_lean_ps in place
of fx_straight_aura_ps (N texels), frame F (reported once)`; the 10 s line `window: aura lean: T
of S of the aura's paste's insides by fx_aura_lean_ps (N texels), K kept by fx_straight_aura_ps
(why)`; the tool's `stats: aura lean on|off (self-test ...): T of S lean, N texels by
fx_aura_lean_ps`.

**Tests.** `rd_aura_lean` (CPU): every float step against the integers it stands for over every
value (the bilinear step over 256 x 256 x 16, MODULATE over 256 x 256, the blend over 256 x 256 x
256, PABE and FBA), the switch's words, the slot, the module in the table. `rd_aura_lean_ab`
(lavapipe): fx-vu-3086 (an aura object drawn, so the paste is drawn whole) at the Pixel 4 XL's
setting without the local read, the entry off, on and under sabotage: the same passes, draws and
bytes in every target the replay writes, every inside lean when on, none under sabotage with the
self-test refused.

## What is left in lists 7-9 without an exact cut here

- **The rows' pass in floats** (fx_aura_rows16_ps: 16 weighted taps and an integer division at
  each of 293 760 texels). Exact in floats (the weighted sum stays under 2^24; the division by a
  reciprocal with a one-step fix-up), unbuilt: the last fragment slot went to fx_aura_lean_ps, so
  it needs another entry retired first.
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
present). Not read:
- list 3's pass loads SCENE's stencil (4.38 MB, all three frames): no draw of that pass tests or
  writes the stencil (the layer's per-draw stencil test is on only for list 0's volumes) and no pass
  after it reads it. It is loaded because on an Adreno every pass keeps the stencil with the depth
  (`rd__stencil_cut_forced`: an Adreno 710 read the depth sampled in place as far without it,
  [WORK_BUFFERS.md](WORK_BUFFERS.md#the-stencil-outside-the-shadow-window)).
- the hall's and the boat's AURA_WORK clear at the replay's start (17.52 MB stored): the clear skip
  leaves the aura's clear undrawn (nothing reads it), and its lazy clear is pended at the next
  replay's first touch only where `rd_clear_due.c`'s self-test passed; on the phone and on lavapipe
  it fails (`failed at WORK0 after the first half sprite, texel 0: 08101840 for 04280C60`), so the
  lazy clear is drawn as a pass of its own at every replay's start. The self-test's failing case is
  its own half-width sprite into AURA_WORK, whose WORK0 read takes the pended clear's colour; the
  game's frames draw the full black sprite there. Not fixed here.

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

**The cut the account supports, built.** The stencil outside the shadow window, priced by a row
pair: `SCENE's stencil outside the shadow window neither loaded nor stored (the PowerVR's form)`
and `SCENE's stencil loaded and stored with the depth on every pass` (`RD_BENCH_S_STENCIL_CUT_ON`,
`_OFF`; `rd__stencil_cut_bench` in `port/render/rd_stencil_selftest.c` over the device's decision),
offered where that decision keeps the stencil with the depth (every Adreno). Each counts, in
`g_rdPerf.rowReplaced`, the passes' stencil loads and stores the cut leaves out where the window is
not open (`rd__stencil_cut_ops`: the load where the depth is loaded, the store where the depth is
stored and not read-only): 2 a lamps picture (list 3's pass, the lamps' pass). Bytes: 4.38 MB loaded
a picture fewer on all three frames (list 3's pass; the lamps' pass already loads none). The proof
is the cut's own: nothing outside the window reads the stencil
([WORK_BUFFERS.md](WORK_BUFFERS.md#the-stencil-outside-the-shadow-window)), ctest `rd_stencil_ab`
(byte for byte with the poison on its fixtures), and the bench's picture check on the device. It is
not on by default on the Adreno: the Adreno 710's depth read as far is unexplained, and the default
stays until it is.

**What is left.** The floor's time is list 0-2's raster and depth test (about 0.37 ns a rasterised
fragment on the hall, against 0.1 to 0.16 for a plain fill) and the two full-target passes
(the reduction about 2.1 ms, the present about 2.1 ms on the lamps). Neither is a load or a store
that nothing reads. The AURA_WORK clear-only pass in the aura's frames waits on `rd_clear_due.c`'s
self-test.
