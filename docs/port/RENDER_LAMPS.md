# The lamps' glow for less

A part of [RENDER_POST.md](RENDER_POST.md#post-passes), "Post passes", kept on its own page (the file
cap of `tools/check_no_rom.sh`).

## The lamps' glow for less

In a frame whose light plan is lamps (the title's castle, issue 163's rooms) the light is the
lamps' meshes: list 7 draws them into WORK2 under a GEQUAL test of SCENE's depth (writing it),
after WORK2's fill drawn as (0, 0, 0, 0). On the PowerVR phone (the opening's first three 10 s
blocks of its log, 318 of 358 glow pictures lamps) that pass is WORK2 at 2366 x 1080 with its colour
cleared (the fill: a pending clear taken as the pass's load op, 9.7 MB) and stored (9.7 MB) and
SCENE's depth loaded (9.6 MB) for a dozen small draws, and WORK2_PAD's band a pass of its own
(424 x 64, no draw). `port/render/rd_lamps.c` (file comment) cuts them, with three more cuts of the chain's
passes, the same bytes in every target:

- **the area** (`RD_LAMPS_AREA`): the lamps' pass gets a render area, the union of the lamps'
  screen boxes and of the region the last lamps frame left lit, aligned out to 32 x 32 tiles.
  A lamp's box is the hull of its stream's vertices through its matrix, each one projected
  (`rd__lamps_vertex_box`: every vertex in front of the eye by the shader's float error, its x / w
  and y / w bounded over that error; the points the GPU draws of a triangle whose corners are in
  front lie in that hull, clipped or not), widened by the occlusion test's margins and two GS
  pixels and taken through the target's texel scale and Full pixel's crop (past a budget of
  16,384 vertices a picture the occlusion test's box of the stream's bound instead; code 34's
  draws only where no corner can wrap); the RHI cuts every scissor to the area. (The first
  version took the occlusion test's box of the bound's eight corners alone: on the phone's
  opening it refused 214 to 338 lamps pictures in 10 s and took 11, a mesh across the picture
  near the eye putting a corner of its bound behind it.) A lamp whose box is not known names its
  part once (`rd: lamps: a lamp's screen box not known: <why> (command type T at ordinal O, mesh
  "N" of V vertices, program P code C clip mode M, B vertices behind the eye; frame F) ...`) and
  in the 10 s line's last clause (`boxes not known: k <why>, ...`). A lamp with a vertex at or
  behind the eye (codes 32 and 36; the phone's opening, mesh `st26a_near`, in 45 to 100 % of its
  lamps pictures) takes its box from its triangles instead (`rd__lamps_clip_box`, a budget of
  16,384 triangles a picture): each triangle of the mesh's index list in homogeneous
  coordinates, clipped in double to the four planes of the target's edges moved out by the
  corners' error (the shader's float error of h and the GS's rounding as homogeneous offsets),
  the hull of the clipped corners' interval projections (every point the GPU draws of the
  triangle on the target, its own clip at the eye's plane included, lies there; a triangle
  through the eye itself still refuses). Once `rd: lamps: a lamp's screen box from its
  triangles clipped at WORK2's edges (mesh "N" ...; K such lamps; frame F): every lamp's box
  known in this picture (reported once)`; the 10 s line ends `; every lamp's box known in K of
  N lamps pictures (C with a lamp behind the eye, its box from its triangles clipped at WORK2's
  edges)`, and `rd_replay_tool --stats` prints `stats: lamps boxes: ...` the same. Outside it WORK2 already holds (0, 0, 0, 0): the tracker
  holds the region a confirmed lamps pass may have lit (its lamps' boxes), every other texel
  stored as (0, 0, 0, 0) by that pass, and the area covers that region, so the texels it leaves
  are the fill's colour before and after. SCENE's depth outside the area is untouched by the
  lamps: the whole pass loads and stores it unchanged (or drops a store nothing reads), the area
  pass leaves it as memory holds it. The tracker forgets the region at a new renderer or WORK2
  texture, after a replay that writes WORK2 any other way (a whole frame's mask, any command
  into WORK2 but the lamps plan's fill, mask and lamps, or the dark plan's undrawn chain), at any
  other pass on WORK2's colour, and when the planned pass does not begin with the fill's clear
  to (0, 0, 0, 0) and a colour store; a dark frame keeps it (its chain draws nothing into WORK2).
  So the first lamps picture after anything else is drawn whole and the area is taken from the
  second. A clear over a render area smaller than its attachment is a form no other pass took
  (the pass area gives none to a clearing pass), so the area is on only where its start-up
  self-test passed (a 64 x 64 colour target and its depth cleared whole, then a pass over a
  32 x 32 area with the colour cleared and the depth loaded, read back: the area 0, the rest and
  the depth as the first clear left them), on the PowerVR and desktop classes under Vulkan where
  the profile's pass area is on (by default the PowerVR phone alone); off on the Arm, Qualcomm
  and Apple classes and the other tile-based phones, and on OpenGL, Direct3D 11 and 12, which
  ignore a render area;
- **the band** (`RD_LAMPS_PAD`): WORK2_PAD's band (read by nothing) is left a lazy clear, as the
  dark plan leaves it (drawn where something reads it, at a later replay's begin or a read
  outside a replay), not a pass of its own: on every class and backend, where the dark plan's
  lazy clears already run.

- **two blur pairs a pass** (`RD_LAMPS_FOLD4`, every plan that draws the chain): the blur fold
  draws each `blur(n)` pair but a chain's last as one WORK0 pass through `fx_blur2_ps`; where the
  next pair folds too, `fx_blur4_ps` (`port/shaders/fx_sprite.hlsl`) draws both as one pass: for
  a pixel of pair B's pass 2 it computes pair B's pass 1 at its four WORK1 taps, each of those
  from pair A's pass 2 at its four WORK0 taps, each of those from pair A's pass 1 at its four
  WORK1 taps from WORK0 as it was before pair A; every texel by `fx_blur2_ps`'s own functions,
  the passes' integers in their order, each evaluated once over two windows (pass 1A's texels a
  window of at most 6 x 6, pass 2A's at most 4 x 4); a WORK0 texel pass 2A does not cover keeps
  the snapshot's, as without the fold. `rd_replay_tiler.c` takes two pairs only where each folds
  as a pair does (`blurFoldPair`, `blurFoldOk`, no glow edge strip after pass 2B, the pair after
  B holding pass 1B's texels so WORK1 ends as the chain leaves it), where pair A differs from
  pair B in no more than the chain's shrink (pass 1A's x0, x1, y1, pass 2A's u0, u1, v1: packed
  in the DrawCB's blend words, which a fold does not read) and where the windows hold at every
  covered pixel (`rd__lamps_fold4_axis`, the shader's index arithmetic on the CPU). WORK1 is
  written by neither pair either way, WORK0 whole by the last pass. A chain of ten pairs at 4:3
  and 16:9 (nine fold) draws four passes of two pairs, one of one pair and the last pair as two
  passes: four render passes fewer. **Off by default on every class and backend**: on the owner's
  PowerVR phone (2026-11-12) it made the lamps pictures slower, 28.3 to 30.9 ms of GPU work
  against 25.7 to 26.0 ms without, and `GPU top passes` gave `glow WORK0 424x128 9.0 passes 9 draws
  8.80 ms` against 12 passes in 3.2 ms: a small pass costs about 0.27 ms there, and the folded
  shader's loads (about 64 a texel) cost far more than the passes it removes. `ICO_RD_LAMPS=...+fold4`
  turns it on (the tests), on Vulkan only, after its start-up self-test (two pairs of the chain's
  form on a 64 x 32 WORK0 of random bytes as two `fx_blur2_ps` passes and as one `fx_blur4_ps`
  pass, read back, every texel compared); never on the Arm, Qualcomm and Apple classes, OpenGL,
  Direct3D (the module is made on Vulkan alone). The fold measured 8 ms worse a picture on the
  PowerVR phone and kept off there is the WORK2 fold (the mask computed inside the reduction from
  SCENE's alpha: about 70 taps a WORK0 texel over a full-size source; "The glow's mask in its
  reduction" above), not the blur fold, which is on there and which this extends: `fx_blur2_ps`
  and `fx_blur4_ps` both run on the 424 x 128 WORK0 and read only WORK0's snapshot, about 32
  loads a texel for two passes of one pair (16 each) against about 64 for one pass of two at the
  chain's drift (pass 1A's window 4 x 4 typically); the phone's measurement above says the pass
  saved does not pay for those loads there. Its 1 pipeline
  key (`fx_blur4_ps` over RGBA8 at the fold's state) is in the start-up set where it is asked
  for. `ICO_RD_LAMPS_POISON=1` clears WORK0's swapped-in colour to magenta before each such pass;
- **the band under the whole plan** (`RD_LAMPS_WHOLEPAD`): WORK2_PAD's band left a lazy clear in
  whole pictures too (the sun's fans), the same argument (nothing reads it; drawn where something
  does): one small pass fewer each;
- **WORK0's alpha sprite owed** (`RD_LAMPS_OWED`, the dark plan): `pasteWork0ToFB` (Cs * 0 + Cd:
  WORK0's RGB kept, alpha A) is under the dark plan the clear (0, 0, 0, A), drawn at the chain's
  place as a small pass of its own (the aura's WORK0 sprite blends over WORK0 in play, and a lazy
  clear drawn at that sprite would flush AURA_WORK's own pending clear). Where the scan sees no
  later command of the frame touching WORK0 (the opening's frames, which have no aura), it is
  left a lazy clear of the same colour in WORK0's slot instead: drawn first by a later replay
  whose first touch of WORK0 does not cover it, or by a read outside a replay; the next frame's
  reduction covers WORK0 first and drops it. The bytes are the clear's wherever anything reads
  them. One pass fewer each dark picture of the opening; every class and backend (the dark plan's
  lazy clears run there). Under the lamps plan the sprite keeps WORK0's RGB, so it is no clear:
  drawn as before (an owed draw would need the sprite drawn outside a replay for a read there).

The lamps' writes into WORK2 make the crack fill's hold impossible in these frames (the late
passes above: the fill reads SCENE's depth at its draw and the lamps write it, so a fill moved
past them would read other depths; `rd: late pass: ... N fills not held (no paste in the frame
takes them)`), and the glow's paste already shares list 11's pass (drawn early there, list 11's
draws joined to it). Under the low resolution below the lamps write WORK2's own depth instead, so
the hold may pass them (`RD_LAMPS_FILLHOLD`, `rd__lamps_fill_hold_ok`, the word `fillhold`): the same
bytes as the fill drawn where it was due, given the low resolution (the fill reads SCENE's depth and
writes none). Off by default: on the PowerVR phone every held fill was then flushed by a later draw
before the paste's pass (the glow's paste deferred to list 11's aura pass), drawn early in a pass of
its own with the snapshot copy back (`423 drawn early in a pass of their own (423 a draw)`), a loss.

**The lamps' glow at the PS2's resolution** (`RD_LAMPS_LOWRES`, `ICO_RD_LAMPS=...+lowres`; the
owner's choice for this release: identical to the eye, not byte-identical, [DIVERGENCES.md](DIVERGENCES.md)
VD-32). Above 1x WORK2 is the GS frame's size (848 x 448 at the phone's Auto, not 2366 x 1080), a
work buffer (`rd_core.c` `sceneClass`), with a depth of its own (`namedTargetDesc`): the glow's fill,
the sun's fans, the mask (SCENE's alpha box-averaged over each GS pixel, the scene-to-work-buffer
rule of [RENDER.md](RENDER.md#the-replay)) and the lamps' meshes are drawn at the PS2's own
resolution, and the reduction WORK2 -> WORK0 is the PS2's own GS bilinear, as at 1x: the GS-size
WORK2 and its reduction are the original's, so the glow is the original's (the goal-first rule's
reference; today's above-1x box over a scaled WORK2 approximates it). The word `lowresbox`
(implying `lowres`) takes the above-1x box over each WORK0 texel's GS footprint instead
(`rd__lamps_lowres_box`, from `blurAbove1xSteps`: 2 x 4 GS texels), for the measurement. A draw
into WORK2 on SCENE's depth takes WORK2's own (`rd__lamps_lowres_depth`, from `prepareDrawEx`):
before the first such draw of a replay, and again after any draw that wrote SCENE's depth, a
depth-only pass of WORK2's size writes every texel with SCENE's depth at the texel nearest the
GS pixel's sample point less a slope bias (`depth_down_ps`, `port/shaders/blit.hlsl`; the lamps
test GEQUAL, so a smaller depth passes more). The sample point: the port draws a GS integer
coordinate on a pixel's centre at 1x and on the centre of its block's first texel on a scaled
target (`rd__frame_group_ex`, origin 0.5 / scale), so GS pixel p is SCENE texel index p x scale
less the crop, plus a jittered frame's jitter in texels (an upscaler's: SCENE's content moves by
it while WORK2 at the GS size is not jittered, `rd__lamps_lowres_gs` in `rd__frame_jitter_of`, so the
lamps keep the original's sample points). Where that is a texel's own centre on both axes (a
whole-number scale and crop, no jitter) the texel's depth is the original's test exactly (round 8:
WORK3 the Original 1x's byte for byte at 2x, 3x and 4x on issue 163's gate and the title). At a
fractional point (the phone's 2.81 x 2.41) by default SCENE's depth interpolated bilinearly there
(a plane interpolates exactly, so a lamp on its own surface compares equal but for rounding; at an
occluder's edge the taps mix two surfaces over under one SCENE texel), less `RD_LAMPS_BIAS_UNITS`
(4 GS Z units). The measurement's other forms there: `lowresbias` the nearest texel less a slope
bias (the surface's slope, the smaller of the forward and backward differences, times that
texel's distance plus `RD_LAMPS_BIAS_REACH`, 1/16 GS pixel; round 8 at the phone: the gate 290
texels from the Original, largest 4, the title 1256, largest 98, today's 1458, 69), `lowreshy`
bilinear where the texels around lie on one plane (second differences within 8 GS Z units) and
the nearest texel off it, `lowres4` the farthest of the four texels around, `lowresp` the nearest
texel everywhere (round 8 at the phone: the gate's lamp lost, 5763 texels, largest 166). With every depth test passing, the GS-size WORK2 is the Original 1x WORK2 byte for
byte (issue 163's gate at 2x and 3x): the raster is the original's, only the depth differs. Issue 163's
gate needs it: its lamp is the gate's own plane drawn again, which the original passes by the
equality of the two at the same sample points; at the scaled size the plane's depth was taken
at other points. A point sample failed every lamp pixel (190 levels on 15 % of the picture); the
smallest of the whole GS footprint let the title's small lamps through occluders (79 to 94
levels); the smallest of the four texels around the point passed the gate at 2x only (41,382 of
its 51,725 pixels; 30,367 at 2.2x, 20,641 at 2.5x, 0 at 3x and 4x): the four taps reach 0.25 GS
pixels on each side at 2x, 0 on one side at 3x and 0.125 at 4x: those forms took the sample point
at (p + 0.5) x scale - 0.5, (0.5 - 0.5 / scale) GS pixels off the true one, which a bias of
0.25 GS pixels past the half texel then covered (round 7). **Twice the GS size**
(`lowres2x`, `RD_LAMPS_LOWRES_SS_DEFAULT` for a build's default): the original's 1x raster shimmers
on thin lamps (a quarter GS pixel's move changed the title's glow by up to 134 levels at Original
1x, 26 with today's scaled raster), so WORK2 at twice the GS size (at most the scene's scale;
`rd__target_scale_of`), four samples a GS pixel by supersampling, reduced by the above-1x box as
today's scaled WORK2 is: the lamps' coverage anti-aliased as today's, its depth SCENE's at each
WORK2 texel's sample point (SCENE's texels per WORK2 texel, scale over 2). At the phone's Auto WORK2
is 1696 x 896 (6.1 MB a load or store, today's 10.2, the GS size's 1.5) with a 7.6 MB depth of its
own: about 35 MB of attachment traffic a lamps picture against today's 43, so little saving there.
A jittered frame (an upscaler's) moves WORK2 at either size by the same GS distance as SCENE
(`rd__frame_jitter_of`: the jitter in WORK2's own texels), so the sample point needs none.
Multisampling WORK2 instead is not built: the RHI resolves a multisampled colour only outside a
pass (`rhi_cmd_resolve_color`), which on a tile-based GPU stores every sample (6.1 MB at 4
samples, the supersampled size's traffic) and reads them back, the lamps' VU pipelines would need
four-sample keys, and its per-sample depth sample-rate shading: a new kind of GPU work on the
phone for no traffic below twice the GS size's (round 10). **Four samples resolved in the pass**
(`lowresms`, `RD_LAMPS_MS_DEFAULT` for a build's default): the owner saw the GS-size raster shimmer
on the phone, so WORK2 at the GS size is the resolve target of a 4-sample colour and depth that live
inside the lamps' pass only (`RHI_TEX_TRANSIENT`, `RhiColorAttachment.resolve`: tile memory on a
tiler, resolved in the pass, never stored, [RHI.md](RHI.md)): a pass on WORK2 that clears it is drawn
into the pair (`msConvert`, from `rd__lamps_pass`, before the pass begins; its pipelines with 4
samples, `rd__lamps_pass_samples`), its depth filled first per sample (`depth_down_ms_ps` at the
standard 4-sample locations, sample-rate shading, the depth forms above at each sample's point,
`rd__lamps_pass_begun`), the colour resolved into WORK2 (each pixel the mean of its 4 samples, as
today's box averages a GS pixel's scale-squared texels) and reduced by the box. A pass that loads
WORK2 or reads its destination is drawn single-sampled (counted, said once), WORK2's own depth then
filled first by `msConvert`. Under `lowresms` the single-sampled depth fill is not drawn from
`prepareDrawEx`: that pass of its own ended the open pass and flushed WORK2's pending fill clear into
a pass of its own, so the lamps' pass loaded WORK2 and stayed single-sampled (round 11: on the gate
and the title every lamp drawn so, `1 passes with 4 samples, 1 single-sampled`; on the phone 2 a
picture), and the clear carry (`rd_pass_cut.c`, exact, on on the tile class) is on wherever
`lowresms` is (`rd__pass_cut_on`): without it the mask's and SCENE's border repeat's ends of the open
pass flushed WORK2's fill clear on lavapipe's desktop class (round 12's measurement there: every lamp
still single-sampled). The once-line of a pass drawn single-sampled names the light plan's role of
its first command (the fans, the mask, a lamp). `lowresms8`: the same with 8 samples (the standard 8-sample locations; the phone reports
counts 0xf). Only where the RHI has
the in-pass resolve, sample-rate shading, the standard locations and 4 samples, on the PowerVR and
desktop classes (never the Arm, Qualcomm and Apple ones in this release: issues 123, 179, 182, 211),
the MSAA scene not blocked, and its start-up self-test passed (the lamps' pass in small: a 32 x 16
depth holding an occluder whose edge cuts a GS pixel of a 16 x 8 WORK2 in half, the per-sample fill
from it and a lamp quad under GEQUAL in a transient multisampled pass resolved in the pass, read
back against a CPU reference of each sample's test at its standard location, within a level); otherwise the lamps keep today's full-size path,
never the aliased one (`rd: lamps: low resolution with 4 samples refused: <why>`). Its 4-sample
pipelines for the lamps' and fill's draws are made at first use but the depth fill's, which is in the
start-up set. Traffic at the phone's Auto: WORK2 1.5 MB resolved, nothing loaded or stored for the
pair, the GS size's 1.9 MB single-sampled depth fill kept for the single-sampled fallback;
SCENE's depth sampled in place outside any pass, a copy only where the device cannot sample a
depth: the fog path's copy on the local read is for reads beside SCENE's own pass), so lamp against lamp and
lamp against the scene order as the PS2 orders them at its resolution. The fans' and lamps' depth
writes stay in WORK2's depth: under the lamps plan nothing reads SCENE's depth after them by value
(the store plan dropped that store), under the whole plan a later Z test of SCENE (the aura's
sprites) no longer sees the sun's fans' depth. What differs is the glow's light alone: WORK0's
texels are the PS2's reduction of a GS-size mask and lamps, not the box of a scaled one, and the
ten blur pairs, the eye blur and the paste (all unchanged) carry the difference to SCENE; the
measured bound is VD-32's (`rd_lamps_lowres_ab`). At 1x nothing changes by construction: WORK2
and SCENE are one size, the draws keep SCENE's depth, no fill is drawn (the test's 1x row, every
PNG the same bytes). The self-tests that used WORK2 as a frame-sized scratch beside SCENE (the
stencil cut's, the shadow count's under MSAA, the shadow tiles') take AURA_WORK instead. A draw
that cannot take WORK2's depth (its DATE on SCENE's stencil, no pipeline, no copy) goes without one
(counted, said once). The saving at the phone's Auto: WORK2's colour 10.2 MB each way becomes 1.5
MB, SCENE's depth (12.8 MB loaded by the lamps' pass) is sampled at 380,000 texels into WORK2's 1.9
MB depth, the mask's and lamps' fragments 6.7 times fewer; about 33 MB of attachment traffic less a
lamps picture for one small pass more (the depth fill), about 3 ms at the phone's 1 ms per 10 MB.
**What ships**: `lowresms` with 4 samples by default on the PowerVR class under Vulkan
alone, where its checks and self-test pass (`RD_LAMPS_MS_DEFAULT` 1 in `rd_lamps.h`,
`rd__lamps_default_bits`): the owner accepted it on the phone (2026-11-12: no shimmer seen, lamps pictures
22.7 to 24.0 ms against 25 to 26.5). Every other class, desktop included, keeps today's full-size
lamps (it never ran on desktop hardware); the tests' word gives any eligible class the form. The plain
`lowres` (single-sampled: it shimmers), `lowres2x` (little saving on the phone), `lowresms8` and the
depth and reduction variants stay off by default (`RD_LAMPS_LOWRES_DEFAULT` 0: 1 would turn the plain
form on everywhere). Every form is read once (`rd__lamps_lowres_on`: WORK2's size is fixed when the
target is made); the start line `rd: lamps: low resolution on|off (<who>; RD_LAMPS_MS_DEFAULT N,
RD_LAMPS_LOWRES_DEFAULT N): ...` says which form is in force or why none is. `ICO_RD_LAMPS_POISON=1` clears WORK2's depth to
0.375 before the fill writes it. Lines: once `rd: lamps: low resolution: WORK2 WxH (the GS frame's
size) under SCENE SWxSH: ...`, once `rd: lamps: low resolution: a draw into WORK2 WxH drawn without
a depth (<why>; ...)`, the 10 s `window: lamps low resolution: N pictures with WORK2 WxH under SCENE
SWxSH, D draws into WORK2 on its own depth, F depth fills (depth_down_ps), X draws without a depth;
H pictures whose lamps let the crack fill's hold pass (fillhold)`, and `rd_replay_tool --stats`
`stats: lamps lowres on|off: WORK2 WxH under SCENE SWxSH, D draws into WORK2 on its own depth, F
depth fills, X draws without a depth`.

`ICO_RD_LAMPS=0|1|area|pad|owed|wholepad|fold4|lowres|lowresbox|lowresbias|lowreshy|lowres4|lowresp|lowres2x|lowresms|lowresms8|fillhold|glowblur` (the tests only,
[TESTING.md](TESTING.md#environment-switches); words joined by `,` or `+`) turns every part off,
every part on, or the parts named on whatever the class (the self-tests still decide the area and
the fold of two pairs);
`ICO_RD_LAMPS_POISON=1` clears WORK2 to magenta before every lamps pass drawn whole, so a pass
that relied on WORK2's earlier contents where it should not would show it (`rd_lamps_ab`). Lines:
`rd: lamps: area on|off (<why>); band lazy on|off: ...` when it changes, `rd: lamps: area
self-test passed|failed|not run ...`, once `rd: lamps: WORK2's lamps pass loads, clears and
stores WxH at X,Y of TWxTH ...` and `rd: lamps: the lamps' pass on WORK2 drawn whole: <why>
(reported once for this reason)`; the 10 s `window: lamps: N lamps passes on WORK2 with an area
(P % of their texels loaded and stored; X MB not cleared, Y MB of colour and Z MB of depth not
stored, W MB of depth not loaded), M whole (counts by why); B bands left lazy (WORK2_PAD: a pass
fewer each)`; `rd_replay_tool --stats` `stats: lamps <bits> (self-test <state>): N passes with
the lamps' area (WxH at X,Y of TWxTH: A of T texels; C bytes not cleared, S colour bytes not
stored, L depth bytes not loaded, D not stored), M whole (<why>); B bands left lazy (WORK2_PAD
WxH)`.
