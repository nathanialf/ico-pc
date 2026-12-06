# Render performance, part 4

The sequel of [RENDER_PERF_3.md](RENDER_PERF_3.md), which reached the file cap.

## The VU pre-pass's passes

**Why.** The Pixel 4 XL's passes-in-order table for the lamps scene (the window's 10 s line in a
release candidate's log, `tools/phone_report.py passes`) listed 13 pieces named "VU pre-pass" on targets
"record 1024xN" (N from 7 to 141), 0.07 to 1.87 ms each, 7.56 ms summed, all before list 0. Read
as 13 passes a picture that would have been the largest piece of the picture not yet priced.

**What the 13 pieces are.** Two passes a picture, not 13. The pre-pass (`port/render/
rd_replay_vu.c` `vuPrepassRun`) runs once a replay, before list 0: every mesh, grid and particle
command the native draw does not take is evaluated once into the frame slot's record buffer, in
pass V (a point draw a batch of entries: their vertices, then the sprites) and pass T (the
triangle stages over pass V's records; T reads V's slots, so a barrier sits between them). Each
pass is a timing piece of 1024 x the rows it fills (`rd__perf_pass(..., RD_PERF_ID_RECORD,
ICO_VU_REC_W, usedV)` and `usedT`). The table told pieces apart by their size, so each picture's
row counts made a piece of their own: the line's own words say "in 17 of 33", "in 9 of 33", ...
and the 13 pieces' replay counts add to 66, two a replay over the block's 33 timed replays.
Weighted by the replays each was in, the 13 pieces are 0.81 ms a picture, which is the 0.8 ms the
same log's `window: compare:` line gives for "pre-pass" in that scene (the logo picture 0.2 ms;
its vertex invocations 11 k a picture in the lamps scene, 2.8 k in the logo).

What bounds the count: two passes a replay always (pass T only where a triangle slot is used).
What they load, clear and store: nothing. On the Pixel the record is written by the vertex
shaders' stores (the log: "the record stored by the vertex shaders into the frame slot's record
buffer: no render targets, no copies"; "the store passes begin without an attachment"), so each
pass is a render pass without an attachment (`recStorePassOpen`): the table's bytes for them are
0.0 loaded, stored and cleared. The record is one buffer for both passes (pass V's slots from row
0, pass T's from row `rowsV`), so the requested atlas already exists: one target, row ranges.
Who reads it: the draws of the commands left in the pre-pass, through `vu_main_vs`, which reads
its corners from the record at t4 (`vu_common.hlsli` `vu_rec_buf`, a `StructuredBuffer<uint4>`):
a storage buffer read, not a texture sample, so the phone's vertex-stage texture price does not
apply to it.

**What the pre-pass records on the Pixel.** The same log's native draw line (cumulative over the
run; its "a replay" figures at the lamps scene): about 26 entries and 9,300 vertices a replay;
the reasons the native draw did not take them: prelit 12 entries, 5,700 vertices "region" (code 32
without the proof that every vertex is inside the region window: the region test is a triangle's,
it needs the three corners, which pass T gives and a vertex shader does not have), and skinned 13
entries, 3,700 vertices "skin": every skinned command is kept in the pre-pass while the VU skin
check is on (`rd_replay_vu.c`: `c->type == RDC_SKINNED && rd__vu_skin_check_on() ?
RD_NATIVE_NO_SKIN`), because the check picks its command at the draw (at most one every 100 ms,
`rd_vu_skin_check.c` `rd__vu_skin_pick`); the check is on by itself on an Adreno with a window
(issue 163's device table row), so on the Pixel every skinned command of every picture is drawn by
`vu_main_vs` from the record rather than by the native draw. That is most of the 33 `vu_main_vs`
draws of list 0 on the lamps frame. The tool's replay of the lamps frame (no window, so the check
off) records 1 entry of 838 vertices (the region refusal) in its two passes.

**The cuts asked for, checked.**
- (a) every record in one pass on one target: there is one target (the record buffer) and two
  passes, held apart by pass T's read of pass V; nothing to merge on this path.
- (b) records kept across pictures: a record's words are its corners after the program's
  transform (GS positions, colours, the triangle stages' verdicts), so a record is the same only
  where its matrices, constants, frame and mesh are; under a moving camera or the between-ticks
  blend of the presents (every picture at 60 against the game's 30) the matrices change every
  picture. Counted with the content key (below).
- (c) no clear and no load: none today (no attachment on the stores; under the targets the planes
  are DONT_CARE already, `vuRecPassBegin`).
- (d) a tiny record folded into its consumer: that is the pre-pass off for the command (its draw
  evaluates the program in its own vertex shader, `vu_X_vs`, up to 52,286 SPIR-V words against
  `vu_main_vs`'s 7,133), priced by the off row.

**The rows** (`port/render/rd_vu_pp_rows.c`, `rd_vu_pp_rows.h`; rc bench, the scene family; select
them with `ROWS=VU_pre-pass`, offered first where ROWS names them; `rd_replay_tool` holds one for
the run with the tests' word `ICO_RD_PP_ROW=off|on|twice|compute|stores|skin`; each counts in the
bench's `replaced` what it turned):
- `the VU pre-pass off: every VU draw evaluates its corners in its own vertex shader (the
  record's two passes not drawn)`: the bracket's floor (counts the frame's VU commands);
- `the VU pre-pass on: its record's two passes ahead of the lists (the run's own)`: its pair;
- `the VU pre-pass recorded twice: its two passes drawn once more, the same words (what the
  passes cost)`: the passes' price (two passes more, the same picture);
- `the VU pre-pass's record written by compute dispatches (no render pass) where the vertex
  shaders store it` (and `..._stores` the reverse where compute writes it): the two passes
  become dispatches outside any render pass;
- `the VU pre-pass without the skin check's hold: the skinned commands drawn by the native draw
  where the check does not pick them (priced)`: offered where the skin check is on; a command the
  check then picks is refused by the native draw at its draw and drawn by its program's entry.

No earlier phone price: no bench csv of `build-host` phone runs names the pre-pass; the nearest is
`the native draw off (the reference path; held to the native gate)` (everything back in the
pre-pass), on the three lamps frames -1.47, +2.33 and +0.10 ms, the boat frames +3.3 to +6.0 ms.

**Lavapipe A/B** (the phone-matched setting of [RENDER_PERF_3.md](RENDER_PERF_3.md#experiments-priced-by-rows): `cmp` of the PNGs, and for the
skin row `tools/png_level_diff.py`; the skin pair with `ICO_RD_VU_SKIN_CHECK=1`, the check on as
on the Pixel):

| frame | passes (base / off / twice / compute) | off, twice, compute against base | skin row against the check on | skinned left in the pre-pass (check on / skin row) |
|---|---|---|---|---|
| lamps 1-1151 | 23 / 21 / 25 / 21 | same bytes, each | 0 pixels differ | 1 entry 668 vertices / none |
| lamps 1-952 | 23 / 21 / 25 / 21 | same bytes, each | 0 pixels differ | 2 entries 740 vertices / none |
| lamps 1-1196 | 23 / 21 / 25 / 21 | same bytes, each | 0 pixels differ | 1 entry 612 vertices / none |
| boat 42-4436 | 21 / 19 / 23 / 19 | same bytes, each | 0 pixels differ | 2 entries 677 vertices / none |
| hall 43-6148 | 21 / 19 / 23 / 19 | same bytes, each | 0 pixels differ | 2 entries 677 vertices / none |
| stage 40 40-11867 | 22 / 20 / 24 / 20 | same bytes, each | 0 pixels differ | 1 entry 432 vertices / none |

The tool's bench on the lamps frame (`ROWS=VU_pre-pass`, the check on): every row ran 1 of 1,
pictures compared 4, differing 0 for the exact rows; replaced 89 (the frame's VU commands) for
off, on, twice and compute, 27 for the skin row (lavapipe times say nothing of the phone).

**What is on by default.** Nothing changed: the record by compute dispatches is exact on six
frames but unpriced (on the Pixel the stores were taken at start for a reason of their own: the
stores are the device's first rung); the skin row is exact on six frames but changes how the skin
check's picked command is drawn (its program's entry, not the record); both wait for the phone's
price and the owner. The keys of consecutive pictures (`ICO_RD_PP_KEYS`,
`docs/port/evidence/perf/pp_keys.py`; the key over every command the pre-pass walks): the boat's
frames 4436 and 4443 (7 game frames apart) share 0 of 207, the hall's 6148 and 6185 0 of 369, the
lamps' 1151 and 1196 0 of 78; the lamps frame against itself in another run 89 of 89 (the key is
stable). A record kept across pictures finds nothing to keep on these frames: cut (b) not built.

**What is left.** The region refusal (code 32 commands whose vertices are not all proved inside
the region window: about 12 entries and 5,700 vertices a replay on the Pixel's lamps scene) is the
pre-pass's lasting work; a native form of it needs a triangle's three corners in one shader (the
record's pass T is that form). Every frame here records two passes; the phone's price of the off,
twice, compute and skin rows says whether either of the remaining choices pays.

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

## The reduction into the window

A picture ended with two full-size passes: the reduction (list 12's black and textured sprites,
SCENE into DISPLAY, 16.7 MB stored at 3042x1440) and the present (DISPLAY one texel a pixel into
the window's image with the port's overlay, turned into the pre-rotated swapchain in the same pass:
[RENDER_PERF.md](RENDER_PERF.md)'s turn in one pass). Where only the present reads DISPLAY before
DISPLAY is written again, the reduction's pass is now not begun, and in the present's own pass the
box blit's draw is replaced by one draw of `reduce_window_ps` (`port/shaders/reduce_window.hlsl`,
`port/render/rd_reduce_window.c`): at each pixel it stores what the reduction would have stored at
the DISPLAY texel the box blit reads there. The same number of draws as the present had, the
deferred text and the overlay after it in the same pass, one full-size pass fewer.

**Exact.** The box blit is one texel a pixel, read nearest, so its texel is an integer map of the
image's pixel: the turn of the swapchain undone (`rd_prerotate.c`'s table read backwards), the box's
place, the source crop (a whole texel, `snapWindow`), the mirror. The reduction's texel there is
g(SCENE(q)) with q a whole offset from it, clamped to SCENE as the reduction's CLAMP holds it. The
whole map is one integer affine (`rd__rwin_map`; DrawCB `param` and `scale.xy`), and g is the
reduction's float form (`reduce_float.hlsli`, the statements of `reduce_float_fades_ps`: the fades
fold's steps with their bars, then MODULATE with TCC by the flat tint), which
`rd_reduce_float.c`'s start-up self-test holds to `sprite_ps` on the device; the unit requires that
self-test passed. `rd_reduce_window_test` holds the map to the box blit's own read (blit_vs's
interpolated place in the turned viewport, read nearest) on 327,905,664 pixels: every quarter turn,
four picture sizes, whole and inset boxes, crops, the mirror, whole offsets; none differs, and the
turn read the wrong way round (its sabotage twin) differs on half of them.

**DISPLAY's other readers.** The unit drives [the present from SCENE](RENDER_POST.md#the-present-from-scene-off-by-default-until-measured)'s
owed DISPLAY in an exact form of its own: any flat tint (the brightness's tint was what held that
plan on the phone: `the reduction's sprites not in the form (tint not 0x80)` in every block of
play), MODULATE or DECAL with TCC, the fades fold's bars, and DISPLAY drawn on demand by the same
entry with the identity map (the reduction's own draw by Load). The readers found in the code and
how each is served:

| reader of DISPLAY | served by |
| --- | --- |
| the present (`rd_present.c rd__present_record`) | the reduction into the window, or DISPLAY drawn first where the present's own steps read it (the CRT filter, Downsampling, the doubled lines, the effects depth, FSR 1.0, a capture, the box average) or the box blit is not one texel a pixel at whole texels and rows, or the colour adjustment is on (counted by reason) |
| a present of the same picture again with no replay between (the still re-present, `rd_reshow.c`; an in-between present) | the debt kept: the present draws from SCENE again (SCENE untouched until the next replay) |
| the next replay: a keep frame's KEEP sprite, the motion blur's DISPLAY, the interpolation's held copy (`rd_interp.c feedback`), the water's block of FBP 0 | `rd__present_scene_begin`: DISPLAY drawn at the replay's start before its first pass (the cost of a reduction's pass on those pictures alone) |
| a replay that draws on SCENE first | the same: DISPLAY drawn before SCENE changes |
| reads outside a replay: `rd__read_target` (the F12 dump and its picture, a save state's picture, the paused scene's hold self-test `rd_hold.c readBoth`, the tools' PNGs), `rd_display_probe`, the quiet redraw's copy (`rd_live_pic.c`) | `rd__present_scene_readback` / `rd__present_scene_draw`: DISPLAY drawn in a frame of its own first |
| the bench's picture check | reads the presented picture (`rd_read_presented`) or DISPLAY through `rd__read_target`: both the same bytes |
| the flicker watch of a release candidate (`rd_live_flick.c`) | `rd__present_scene_watch_cb` (it skips a debt with bars: a gap in the watch, not in the picture) |
| the paused scene's hold (`rd_hold.c`) | the plan refuses a take or held replay (`a paused scene's hold`); the hold still refuses the filtered present from SCENE alone |

The replay's side refuses, each counted in `rd: present from SCENE: ...` every 10 s, where the
softening is folded into this replay's reduction (`rd_soft_fold.c`), in a paused scene's take or
held replay, where the reduction's float form is off, and with the colour adjustment, beside the
present from SCENE's own conditions. A re-show is rare on the Pixel 4 XL at Frame rate 60 (its
run of 2026-12-06): presents shown again without a replay 1,473 of 19,997 over the run (most on
the pause menu, where the hold refuses this form anyway; 0 or 1 a block in play), keep frames 26
of 1,358 pictures in play in the first room, 52 to 110 of about 2,000 in stages 40 to 43, 163 of
852 in the first room's cutscene and 1,470 of 3,078 on the pause menu.

**What was different from the present fold** ([RENDER_PERF_2.md](RENDER_PERF_2.md#the-present-fold-removed),
a loss of 1.0 to 3.4 ms a picture on the phone): the fold folded the reduction and the crack fill
into one branching present entry (`blit_fold_ps`: the strips' branch with a linear sample, the
crack fill's depth taps and test, the fades fold's loop, the colour adjustment) and its float twin,
so the present's shader did the fill's work too and grew. Here the present's entry is the
reduction's own branch-free float arithmetic with one Load and an integer map (no taps, no loop,
no depth), the crack fill stays in its own pass, and the turn stays in the present's pass.

**The A/B** (lavapipe, the Pixel 4 XL's form: PIXELCOST's environment with ICO_VK_FAKE_NO_DST=1,
ICO_RD_AURA_PASTE=band, ICO_VK_LEGACY_PASSES=1, ICO_RD_RO_STENCIL=layout, `--filter anisotropic`,
`--present 3040x1440 --full-height --full-pixel`; `ICO_RD_REDUCE_WINDOW=0` against the default),
upright and turned (`ICO_VK_FAKE_TRANSFORM=90` with the present turned in one pass,
`ICO_RD_TURN_ALL=1`: the swapchain's twin, which `rd_read_presented` turns back), the presented
picture compared byte for byte and the traffic ledger's totals:

| frame | presented picture, upright / turned | passes before / after | MB a picture before / after |
| --- | --- | --- | --- |
| lamps 1-1151 | same bytes / same bytes | 20 / 19 | 201.8 / 185.1 |
| lamps 1-952 | same / same | 20 / 19 | 207.0 / 190.3 |
| lamps 1-1196 | same / same | 20 / 19 | 216.0 / 199.2 |
| boat 42-4436 | same / same | 18 / 17 | 178.3 / 161.6 |
| stage 40 11867 | same / same | 19 / 18 | 197.8 / 181.1 |
| hall 43-6148 | same / same | 18 / 17 | 181.1 / 164.4 |
| first room, letterboxed (room3-shot) | same / same | 23 / 23 | 236.7 / 236.7 |
| pause | same / same | 20 / 20 | 230.8 / 230.8 |

On six frames DISPLAY's 16.7 MB store (and the present's read of it) is gone with its pass. The
first room and the pause have the motion blur, which reads DISPLAY (the picture before) at the next
replay's start: DISPLAY is drawn there on demand, so those pictures keep as many passes and bytes
as before (no gain, no loss; the plan could learn to refuse there and save the debt's
bookkeeping). The sabotage (the map one SCENE texel to the right) changed the turned lamps
picture.

Not checked on the host: the phone's compositor and its own swapchain image (the twin stands for
it), and the driver's lowering of `reduce_window_ps` (held by the float form's self-test on the
same statements, not by a self-test of this entry).

**Rows** (the scene family, rc bench; each counts in `rowReplaced` the reductions it left undrawn
or kept): `the reduction drawn straight into the window's image in the present's pass (DISPLAY's
pass not drawn where only the present reads it): on` and `the reduction into the window: off (into
DISPLAY, then the present)`; select with `ROWS=into_the_window`
(rd_replay_tool: `ICO_RD_BENCH_ROWS`).

Lines: once `rd: reduce window: the reduction drawn straight into the window's image where only
the present reads DISPLAY (one full-size pass fewer, the same bytes): on (the build's default)`;
`rd: reduce window: the reduction drawn into the 3040x1440 window's image turned in the present's
pass, DISPLAY not drawn (reported once)`; each present-side reason once; every 10 s `window: reduce
window: R reductions left undrawn, P presents drew the reduction into the window (that many
full-size passes fewer), K drew DISPLAY first (reasons); B reductions the bench's off row kept`.
Switch: `RD_REDUCE_WINDOW_DEFAULT` 1; `ICO_RD_REDUCE_WINDOW=0|1|sabotage` the tests' (no config
key); off for a start after a lost one. Tests: `rd_reduce_window`, `rd_reduce_window_sabotage`,
`rd_reduce_window_ab` ([TESTING_PROGRAMS_RENDER.md](TESTING_PROGRAMS_RENDER.md)).

## Other pairs of full-size passes, checked

The ledgers of the eight frames in `docs/port/evidence/traffic/`, every pair of full-size passes
with only small passes or a copy between them (MB the pair's loads and stores):

| frames | pair | between | why it stays two passes |
| --- | --- | --- | --- |
| lamps 1151 / 952 / 1196 | crack fill (16.7) and the glow's paste (17.0 / 22.2 / 31.2), both on SCENE's next colour | the lamps' pass on WORK2 (33.4) and six small glow passes (6.9) | the lamps' meshes write SCENE's depth: `rd_replay_tool --list` on 1151 shows list 7's three meshes with `zte 1 ztst 2 zwrite 0`, and `RD_ZWRITE_ON` is 0 (`rd_state.h`); the late pass unit, built for exactly this landing (`rd_late_pass.h` `RD_LATE_LAND_GLOW`), ends its hold there: `late pass: the hold ended without a paste at list 7 command 70 (type 23, into WORK2, writing SCENE's depth)`. The fill reads the depth as list 3 left it; after the lamps it would read their Z. Keeping SCENE's depth for the fill needs the lamps' pass to store it (STORE_OP_NONE keeps memory only where the pass writes nothing) or a copy of 16.7 MB each way, more than the pair's 17 to 31 MB |
| boat 42-4436, hall 43-6148 | crack fill (16.7) and the aura's paste (33.4) on the same texture | a copy of 3042 x 11 rows | the copy reads the fill's output (its store's first reader) into SCENE's other texture, which the paste samples; so the fill's store must land before the paste's pass begins. Computing those rows apart would draw the fill into the texture the fill itself samples |
| first room (letterboxed), pause | the motion blur (16.7) and the aura's paste (33.4) on SCENE | the same 3042 x 11 copy, two small aura passes (0.6) | the copy reads the motion blur's output, as above; and the motion blur samples the crack fill's output (the pair before it), so neither neighbour joins it |
| first room, pause | the aura's paste (33.4) and the softening's composite (33.4) on SCENE | the aura's ROWBOX and FEED128, the softening's AA0 and AA1 (5.5 to 8.1) | ROWBOX samples the pasted SCENE and the softening's chain samples SCENE after it: each small pass needs the first big pass's store |
| every frame | list 0 (37.6) and list 3 (50.1) on SCENE | the shadow count, the levels, the DATE snapshot | the shadow break (RENDER_PERF_3, the shadow break's stencil) |

The first room and the pause also keep the reduction's pass under the reduction into the window:
their motion blur reads DISPLAY at the next replay's start, so DISPLAY is drawn there on demand.
