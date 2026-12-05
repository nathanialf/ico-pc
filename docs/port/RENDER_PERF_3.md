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
