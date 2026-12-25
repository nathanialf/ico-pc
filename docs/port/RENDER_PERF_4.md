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
  become dispatches outside any render pass. These two switch the run's record to a mode that the
  run's start-up self-test never judged, so they are offered only where ROWS names the family, not
  in the default sweep (`rd__ppr_default_offer`). On the Pixel 4 XL the compute row's warm-up in a
  full sweep (the deja vu frame, stores the run's mode) ended in a SIGSEGV inside the Vulkan driver
  in two runs, while the same row named alone had run clean;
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

## Full-screen layers, counted

On the Pixel 4 XL a full-size pass with one full-screen draw costs about 2.1 ms and list 3's pass on the
lamps frame (the shadow composites, the fog and its tint) about 10.8 ms over the same pass with nothing
drawn, while triangle count, draw calls and shader weight price near nothing (the rows above and in
RENDER_PERF_3). So the count that matters is the full-screen layers: the pixels each draw writes or
blends, divided by the picture's 3040 x 1440 = 4,377,600.

**The report.** `rd_replay_tool <dump> <png> ... --layers` is `--traffic` plus, for the analysed
picture, one line a draw and the totals by unit (`port/render/tools/rd_replay_layers.c`; the records in
`port/rhi/rhi_ledger.h`). While the report is armed, each rasterising draw of that picture sits in an
occlusion query of its own, begun and ended by the RHI's draw forwarders around the backend's draw
(`rhi_backend.c`); the tool reads the counts when the frame slots come round, before the next picture.
A line gives the pass's piece label, the list being replayed, the fragment shader's name, the vertex
count, whether the draw blends or writes (or writes no colour), the depth and stencil tests, the scissor
within the render area ("box", and its share of the picture) and the samples that passed ("passed": the
pixels written or blended after the depth and stencil tests and the discards). The unit comes from the
piece label, the fragment shader and the list (`rd_layers_unit`). Totals: per unit the layers written
or blended and the layers of the boxes; the frame's colour total leaves out the shadow volumes (stencil
only, no colour) and the VU pre-pass (no raster).

What "passed" is not: a discarded fragment is not counted, so a draw that discards most of what it
rasterises (the shadow composites, the fog) shows its box as its rasterised count and "passed" as what
it wrote; both are printed. A full-screen sprite's box is its rasterised count (every one here is drawn
over the whole target or its scissor). Mesh draws' boxes are their scissors, not their coverage. The
counts are lavapipe's, in the phone's form (the traffic ledger's environment above, `--filter
anisotropic`), the last of three replays.

**The eight frames** (layers written or blended; the composites' and the fog's rasterised layers in the
second table):

| frame | list 0 | lists 1-2 | count+levels+DATE snap | shadow composites | fog+tint | lists 4-6 sheets | crack fill | aura | glow | motion blur | softening | list 11 | reduction | present | volumes (stencil) | colour total |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| lamps 1151 | 2.89 | 1.92 | 1.12 | 1.97 | 1.05 | 0.04 | 1.00 | - | 0.64 | - | - | - | - | 1.00 | 9.94 | 11.62 |
| lamps 952 | 1.86 | 3.49 | 1.12 | 0.87 | 1.28 | 0.16 | 1.00 | - | 0.86 | - | - | - | - | 1.00 | 9.35 | 11.63 |
| lamps 1196 | 2.61 | 2.95 | 1.12 | 1.77 | 1.13 | 0.23 | 1.00 | - | 1.17 | - | - | - | - | 1.00 | 8.16 | 12.97 |
| boat 4436 | 1.80 | 0.68 | 0.36 | 0.00 | 1.90 | 6.01 | 1.00 | 1.09 | - | - | - | - | - | 1.00 | 0.08 | 13.85 |
| stage 40 11867 | 1.62 | 0.68 | 1.11 | 0.57 | 0.60 | 3.01 | 1.00 | 1.11 | - | - | - | - | - | 1.00 | 6.05 | 10.70 |
| hall 43 6148 | 2.67 | 0.02 | 1.08 | 0.33 | 1.30 | 0.30 | 1.00 | 1.09 | - | - | - | - | - | 1.00 | 1.18 | 8.78 |
| room 3 (letterboxed) | 2.05 | 0.67 | 1.05 | 0.29 | 1.89 | 0.01 | 1.00 | 1.09 | - | 1.00 | 2.17 | 2.26 | 1.00 | 1.00 | 0.77 | 15.47 |
| pause | 1.47 | 0.07 | 0.25 | 0.01 | 1.72 | 0.00 | 1.00 | 1.02 | - | 1.00 | 2.17 | 1.57 | 1.00 | 1.00 | 0.03 | 12.27 |

| frame | composites: draws, rasterised (boxes) / written | fog + tint: rasterised / written | lists 4-6: draws, boxes / written |
|---|---|---|---|
| lamps 1151 | 3, 3.00 / 1.97 | 2.00 / 1.05 | 2, 2.00 / 0.04 |
| lamps 952 | 3, 3.00 / 0.87 | 2.00 / 1.28 | 4, 4.00 / 0.16 |
| lamps 1196 | 3, 3.00 / 1.77 | 2.00 / 1.13 | 2, 2.00 / 0.23 |
| boat 4436 | 19, 0.54 / 0.00 | 2.00 / 1.90 | 39, 39.03 / 6.01 |
| stage 40 11867 | 4, 2.99 / 0.57 | 1.00 / 0.60 | 17, 17.01 / 3.01 |
| hall 43 6148 | 15, 2.65 / 0.33 | 2.00 / 1.30 | 15, 15.01 / 0.30 |
| room 3 (letterboxed) | 7, 1.98 / 0.29 | 2.00 / 1.89 | 3, 3.00 / 0.01 |
| pause | 6, 0.37 / 0.01 | 2.00 / 1.72 | 3, 3.00 / 0.00 |

Read across: every frame pays three full layers by construction (the DATE snapshot, the crack fill's
copy and fill into SCENE's next texture, the present), the fog's flat tint is a whole layer on every frame
but stage 40 (list 4's first sprite: `rgba 223,219,205,4` on the lamps, `0,0,0,50` on the boat, `52,52,52,25`
in the hall, `57,68,74,15` in the first room and the pause; a LERP by As over every pixel), and the rest
is the scene's own: list 0 and lists 1-2 (2.5 to 5.4 layers), the boat's and stage 40's list 5 sheets (6.0
and 3.0), the first room's softening and list 11 (4.4).

**What the phone has already priced of these layers** (the rc bench's knock-out rows, GPU ms, the
medians of the earlier phone runs the pixel cost account gathered, on lamps 1196 / 952 / boat 41-2816): the three
shadow composites with the DATE snapshot's pass 5.60 / 3.85 / -1.82; the fog's table sprite (the fog
draw) 3.36 / 3.51 / 1.61; the fog's offset and clean-up sprites (the flat tint among them, 13.14 M
fragments) 1.02 / 1.11 / 2.74. So a full-screen layer is not one price: a flat sprite
blended over SCENE costs a third of a millisecond or less, a textured layer that reads a second
texture and discards costs several. And the composites' one-draw form (RENDER_PERF_2, "The shadow
composites as one draw": three rasterised layers to one, within 2 levels) priced -2.1 to +0.5 ms over
sixteen frames, nothing measurable: the composites' price is not their rasterised layers.

### The candidates, examined

(a) **The shadow composites** (3 draws a level set, 15 in the hall with the volumes' rectangles).
Each is `sprite_straight_date_gt_ps`: a bilinear tap of its level (SHADOW2, 1, 0), MODULATE, DATE by the
R8 snapshot's top bit and the alpha test GREATER 0 (`discard`), then a LERP by As (`(Cs - Cd) As >> 7 +
Cd`, fixed-function dual-source on the phone), black at vertex alpha 120 / 80 / 40 on the lamps (As the level's alpha times that, >> 7). Not a multiply.
The three LERPs round to 8 bits one after another into SCENE; one fixed-function blend applies one
rounded `Cs F + Cd G`, and the composition of three rounded LERPs is not one rounded affine map of
Cd, so one draw can give the same bytes only by reading Cd. The phone has no destination read (the
profile's "local read no"). The one exact one-draw form is therefore: the DATE snapshot's pass, which
already samples SCENE whole, writes SCENE's RGBA (16.7 MB stored instead of the R8's 4.2 MB), and one
draw in list 3's pass reads that copy and the three levels (4 taps, no loop) and writes the three
LERPs' integer result with the blend off; byte-identical only where the fixed-function LERP equals the
integer form, which the blend self-test checks on the device for the forest tint (`rd_blend_selftest.c`,
row 0) and not for every As and Cd. The form priced on the phone was the dual-source fold within 2
levels (still one draw, no copy); no integer one-draw form was ever on the phone. Not built: it moves
12.5 MB a picture into the snapshot's store to remove two rasterised layers whose removal (in the
fold) priced nothing measurable, and its exactness on the phone needs a self-test of every As the
composites take.

(b) **The crack fill's 5 draws**: four border strips (3 texels wide, `crack_fill_ps`, 0.006 of a layer
in all) and one interior draw (`crack_straight_22_ps`, 3036 x 1434, 0.995). It is one full layer
because it writes SCENE's next texture whole (the copy and the fill in one draw, DONT_CARE load):
there is no separate copy/fill pair to collapse. Writing only the cracks in place would read
neighbours of the texel being written (a feedback the phone has no read for).

(c) **List 11.** The first room's (letterboxed cutscene) list 11 run is drawn in the softening's
pass: the white brightness sprite (`rgba 255,255,255,7`, LERP As 7, 1.00 layer), the black dim
(`0,0,0,52`, 1.00) and the two bars (`0,0,0,128` at FIX 128, 0.26). The dim at As 0 (11:26) is already
left out (`rd_fold_dead.c`); neither remaining fade is a no-op, so they do not fold (two roundings).
Under the bars both fades are dead (the bars store Cs and As whatever was there; the run's Z writes
are dead by the fades fold's own rule): scissoring the two fades to the rows between the bars removes
0.52 of a layer on that frame alone, two flat sprites of the kind the phone prices at a third of a
millisecond a whole layer. Not built (value below a bench row's noise; the screen draw's scissor hook
lives in `rd_replay.c`, at its size cap). The pause's list 11 has a dim at As 76 and the brightness at
7, both real, and textured menu sprites.

(d) **Full-screen sprites whose blend leaves the target unchanged**: none in the eight frames. Every
full-screen sprite was checked from `--list`: the fog's flat tint has As 4 to 50 on every frame that
has it, the composites' alpha test discards where As is 0 already (the `discard` is the no-op), the
fades are 7, 52 and 76, the only As 0 sprite (the first room's 11:26) is left out today, and the
boat's and stage 40's list 5 sheets are additive at FIX 4 to 8 over textures with texels above
`128 / FIX` (the zero cut, `rd_zero_cut.c`, already leaves out FIX 0 meshes and zero particle sprites).

(e) **Clears drawn as full-screen draws**: none. The passes whose first draw is opaque and full-mask
(the shadow count, the levels, the DATE snapshot, the reduction, the present) are copies or filters
that read another texture, not clears.

(f) **List 0 backdrops**: no list 0 sprite on any frame (every list 0 draw is a VU mesh). The largest
single mesh draws write 0.44 of a layer (lamps 1151's first draw, 72 indices) and 0.91 (the boat's sea,
9273 indices); later opaque draws overwrite part of them. Their order is the front-to-back unit's
question (`rd_f2b.c`, exact by its rule, priced inside noise, off by default); no CPU proof of a whole
draw hidden exists on these frames (RENDER_PERF_2, "List 0's overdraw, counted on the CPU": the Hi-Z
test leaves out 0 to 1 draws).

(g) **The glow's and the aura's pastes.** The glow's paste on the lamps is limited to its rows by the
pass area (box 3042 x 734 at row 2 on 1151) but not its columns. A column bound by the same rule (the lamps' box columns
through the reduction, the across taps, the eye blur and the paste) was written and dropped before
its tests: the lamps' union box spans WORK2's columns 31 to 800 of 816 on 1151 and 0 to 815 on 952
(`--pass-dump` at 816 x 448, WORK2's lit texels), so the bound is every column on the frames that
pay for the glow.
The aura's paste (boat, hall, stage 40, first room, pause) writes 0.99 to 1.00 of SCENE: on the boat
and the hall `fx_const_straight_ps` over 3042 x 1428 (the band form's interior, alpha-only), on stage
40 `fx_straight_aura_ps` over 3037 x 1438; its rows and columns are the whole picture because the
aura's feedback covers it: the aura's box unit (`rd_aura_box.c`, on in this form) leaves the paste
at 0.99 of SCENE on these frames.

### Cuts built, and the layers after

None. No full-screen layer in the eight frames is a no-op or dead for its whole extent; the dead
parts found (the first room's fades under its bars, 0.52 of a layer of flat sprites) are below a
bench row's noise by the phone's own price of a flat layer, and the composites' exact one-draw form
needs a copy the phone does not make today and replaces a fold that priced nothing. The layers after
are the layers above. What the counts point at instead: the layers with a price are the textured,
discarding ones (the composites with their snapshot, the fog's draw) and the boat's and stage 40's
list 5 sheets (6.0 and 3.0 layers of additive FIX 4 to 8 meshes; the sheet fold, a loss on the phone in
every form, is RENDER_PERF_3's), not the flat ones.

## The shared side quads made exact

**Why the earlier form was not exact.** The shadow volumes' shared side quads
(`rd_volume_pairs.c`, [RENDER_PERF_2.md](RENDER_PERF_2.md#the-shadow-volumes-shared-side-quads))
left out every pair of side quads with the same four corners, one in the increments and one in the
decrements. On lavapipe at the phone's setting (Enhanced 3040x1440, full height, full pixel,
anisotropic filter, the phone-matched fakes) the stencil after the volumes on the worst lamps frame
(lamps 1151) differs at 298 samples between that form and every quad drawn. Each differing sample
was traced to the pairs whose quads cover it, with each quad's depth there by its own two triangles
(the GS position times the scale 3.75 x 3.214 about the target's centre, plus the half texel) and the
stored depth: 297 lie strictly inside the depth gap of a pair whose two quads are cut along different
diagonals, the last within 3 float steps of one such pair's edge of the gap; none lies under a pair
cut along the same diagonal, and none outside every pair. So the cause is (a), the diagonal: the four
corners are equal bit for bit, but the two triangulations interpolate different depths inside the
quad (the snapped corners are not coplanar), and where the scene's depth lies between them one quad
passes and the other fails. The other candidates explain nothing there: the pairing key holds all
four corners with z, so no pair has different far corners (d, e); every corner is inside the
no-clip limit (b); the two draws differ only in the stencil's pass op (c); every differing sample is
inside some pair (f).

Why the diagonals differ: Shadow.c emits each caster triangle's prism as one strip (vertex order
0 1 3 4 5 1 2 0 5 3), so a side quad's diagonal follows from the side's place in its caster triangle.
Two triangles that walk their shared edge in opposite directions (a consistently wound mesh) get
different diagonals except where one side is the strip's middle quad; there the two quads are the
same triangles with the corners reversed. Where two caster triangles of opposite winding walk the
edge the same way from the same place, the two quads are the same two triangles in the same order.
On lamps 1151: 673 pairs, 541 on different diagonals, 25 on the same diagonal with the corners
reversed, 107 the same two triangles in the same order.

**The rule.** A pair is left out only when its two quads are the same two primitives: each triangle
of one is a triangle of the other with the same three corners, x, y and z bit for bit, in the same
order (`rd_volume_pairs_plan.c` `sameQuad`, the form `RD_VP_EXACT`). The two draws then share the
vertex shader, the positions, the depth test and the target, and differ only in the stencil's pass
op; Vulkan's invariance rules (the specification's appendix "Invariance": rule 1, and rule 2 with its
corollary 1, fragment generation independent of the stencil parameters) give both the same samples
and the same depths, so the +1 and the -1 meet at the same samples, and the stencil's ops (wrapping
under the mask 0x3F) commute. No convexity or clipping argument is needed. Matched pairs that are not
the same primitives are drawn and counted in the 10 s line (the other diagonal; the same diagonal in
another vertex order). The start-up self-test now has three arms: every quad drawn, the exact pairs
left out (the count must be the same byte for byte in front of, across and behind the cleared
depth), and every shared pair left out (the earlier form's bound); its mesh turns a third of the
caster triangles clockwise so exact pairs exist.

**Measured (lavapipe, the phone's setting).** Lamps 1151: the stencil after the volumes is the same
bytes with the exact pairs left out and with every quad drawn (the earlier form: 298 samples apart).
Per frame, the volumes' passing stencil samples from `rd_replay_tool --layers` with every quad drawn,
the exact pairs left out and every shared pair left out, and the share of the earlier form's saving
the exact form keeps; the stencil and the presented picture the same bytes with the exact pairs left
out and drawn:

| frame | stencil, picture | passing: drawn | exact | every pair | kept |
|---|---|---:|---:|---:|---:|
| lamps 1196 | same, same | 78,833,137 | 70,885,641 | 35,722,401 | 18 % |
| lamps 952 | same, same | 47,209,427 | 46,217,799 | 40,944,658 | 16 % |
| stage 41 2816 | same, same | 0 | 0 | 0 | - |

**What it keeps.** About a sixth of the earlier form's saving on the lamps frames: little. It is
exact, so it is on in every build. What else would cancel volume samples exactly: SHADOWVOL's account
(RENDER_PERF_3, "The shadow volumes, accounted") puts 90 to 98 % of the volumes' passing samples at
texels whose count ends where it started; leaving those out needs the scene's depth per texel before
the volumes (a pass that ends SCENE's pass on the tiler) or a CPU bound on the scene's depth from
above, which nobody has; whole interior volumes whose every sample cancels need the same. Not built.

**Rows.** The rc bench's shadows family: "the shadow volumes' exact shared side quads left out (the
same primitives; exact)", "the shadow volumes' shared side quads all drawn (exact)" and "the shadow
volumes' shared side quads all left out, the release candidates' earlier form (priced: within its
bound)", each counting in its replaced column the pairs it left out or the strips it drew whole.
`ICO_RD_VOLUME_PAIRS=all` selects the earlier form in a test or an A/B.

## Shadow volumes wholly in front or behind, counted

**The question.** A closed shadow volume counted where its faces pass the depth test adds 0 at a
sample where every one of its faces passes there (it lies wholly in front of the scene's depth) and
0 where every one fails (wholly behind). So a closed volume whose whole extent lies in front of the
nearest scene depth over its screen box, or behind the farthest, could be left out exactly; and in
a finer form, the part of a volume inside a screen tile where it lies wholly in front or behind,
by drawing it under scissor rectangles that leave such tiles out. Counted before anything was built.

**The facts the rule rests on.**
- Grouping. Each `RDC_SHADOW_STRIP` is one Shadow.c call (5 on the lamps frames, 10 on hall 43, 4
  on stage 40) and holds one prism per caster triangle: eight triangles (two caps and three side
  quads of two triangles), tagged 8 p + 1 .. 8 p + 8 in their colour (`rd_shadow_tris`), drawn as
  two lists, increments then decrements (`rd_volume_bounds_plan.h`). Every prism has both caps:
  the strips' prisms are closed (`rd_vb_closed`'s edge chain; 0 prisms of the frames below lack a
  triangle as Shadow.c sends them). The exact pairs' cut (above) removes faces, so after it a
  closed unit is the set of prisms joined by cut pairs.
- The count. Stencil pass op `INCR_WRAP` or `DECR_WRAP` by the face's facing, fail and depth-fail
  `KEEP`, write mask 0x3F, Z `GEQUAL` without a Z write, no colour (`rd_shadow.c`; RENDER_PERF_3,
  "The shadow volumes, accounted"): the depth-pass form. A sample cancels by passing when the
  volume is in front (written, the cost) and by failing when it is behind (dropped by the
  Adreno's low-resolution depth test, nearly free there: RENDER_PERF_3's rows).
- Clipping. The corners are GS screen positions with a GS Z, drawn at w = 1 with a depth in
  0..1: the GPU cuts nothing at a near or far plane, and inside 8000 texels of the target's origin
  (`rd_volume_bounds.c`'s gate) nothing at the viewport either. Shadow.c drops a whole prism when
  any of its six corners leaves the guard band or lies behind the eye (`volumeVertsOutOfRange`),
  and slides projected edge ends onto its screen box (`clipVolumeEdge`), which moves corners that
  every face of the prism shares: the prism stays closed. No plane opens a volume on screen.
- The CPU's depth bounds at the volumes. The culler's record (`rd_vis_hiz.c`) holds, per cell of
  2 x 2 GS pixels, a lower bound of the depth (tiles of 8 x 8 cells keep their least cell), made
  from list 0's opaque occluder triangles (codes 32 and 36 under the exact region rule, the largest
  first within 12000 a picture) and reset at list 0's head, at a target change, a clear, a copy or
  a draw that may lower the depth. It holds one direction only: nothing bounds the depth from
  above. It is a bound, not the GPU's depth. It serves list 0's own draws, while the volumes are in
  list 3 after lists 1 and 2. And it is off on a tile-based GPU by default (`[dev] cull`'s profile
  default is `frustum` there: [CONFIG.md](CONFIG.md)), so on the phone no record exists. A lower
  bound can prove only "behind", the samples the phone already drops cheaply.

**The count.** A probe of the replay tool (`docs/port/evidence/shadow/volumes/volcull_probe.patch`,
never in the sources) wrote each frame's strips as Shadow.c sent them, the volumes' depth target
read back with the lists after the volumes made NOPs, and every command before the first strip that
may write that depth with the culler's GS bound of each mesh batch where its proof gives one;
`volcull_model.c` beside it rasterises the prisms with the GPU's rules against that depth
(lavapipe, the phone's setting: Enhanced 3040x1440, full height, full pixel, anisotropic filter, the
phone-matched fakes as in the side quads' runs above, with `ICO_VK_FAKE_NO_DST=1`,
`ICO_RD_AURA_PASTE=band`, `ICO_VK_LEGACY_PASSES=1` and `ICO_RD_RO_STENCIL=layout`). Samples are stencil samples of the volumes as drawn after the exact pairs' cut;
"in front by tile" uses the true depth's largest value in each tile and each closed unit's least
depth, so it is the most any CPU bound could prove; the last column is a conservative CPU bound
from above (the largest of the depth clears and of every depth writer's GS Z bound over the tiles
its box touches, a writer without a bound setting every tile to the top):

| frame | prisms | rasterised (after the exact pairs) | passing | whole prism in front (passing) | whole prism behind (rasterised) | in front by tile 16 (passing, true depth) | tile 32 | tile 64 | behind by tile 16 (rasterised) | in front by the CPU bound | depth writers without a bound |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| at-1-1196 | 645 | 211,926,784 | 70,948,112 | 0 prisms, 0.0 % | 0.2 % | 55.7 % | 49.5 % | 41.7 % | 48.0 % | 0 | 34 mesh batches 42 skinned; 100 bounded batches |
| at-1-952 | 656 | 97,608,164 | 46,126,819 | 2 prisms, 0.0 % | 1.1 % | 85.1 % | 80.3 % | 72.4 % | 45.4 % | 0 | 28 mesh batches 52 skinned 5 grid; 231 bounded batches |
| at-41-2816 | no volume |
| at-41-3555 | 751 | 0 | 0 | - | - | - | - | - | 216 mesh batches 48 skinned 5 grid |
| at-42-4443 | 810 | 1,316,536 | 993,813 | 0 prisms, 0.0 % | 7.4 % | 76.3 % | 68.0 % | 54.6 % | 11.4 % | 0 | 165 mesh batches 48 skinned 5 grid; 586 bounded batches |
| at-42-4534 | 543 | 5,009,656 | 385,124 | 0 prisms, 0.0 % | 0.0 % | 51.0 % | 29.0 % | 0.0 % | 85.7 % | 0 | 323 mesh batches 48 skinned 5 grid; 441 bounded batches |
| at-43-6185 | 847 | 31,201,026 | 14,559,782 | 0 prisms, 0.0 % | 3.6 % | 72.5 % | 68.1 % | 56.9 % | 41.2 % | 0 | 168 mesh batches 48 skinned 5 grid; 717 bounded batches |
| at-43-6276 | 842 | 24,231,702 | 5,012,563 | 0 prisms, 0.0 % | 5.6 % | 42.0 % | 29.4 % | 19.7 % | 56.8 % | 0 | 168 mesh batches 48 skinned 5 grid; 717 bounded batches |
| at-45-7857 | 282 | 66,103,986 | 16,838,740 | 0 prisms, 0.0 % | 0.0 % | 60.5 % | 55.0 % | 45.1 % | 36.9 % | 0 | 483 mesh batches 48 skinned 5 grid; 175 bounded batches |
| at-45-9908 | 249 | 1,278,662 | 23,392 | 0 prisms, 0.0 % | 3.3 % | 0.0 % | 0.0 % | 0.0 % | 87.1 % | 0 | 545 mesh batches 16 skinned 5 grid; 560 bounded batches |

Frames not in the table were not yet run when this was written.

**What it says.** Whole volumes: none of them lies wholly in front over its box on any of these
frames, and those wholly behind hold 0 to 7 % of the rasterised samples and none of the passing
ones; the prisms are long and cross the floor somewhere in their box. The whole-volume cut
qualifies under 10 % on the lamps frames, so it was not built. The per-tile form with the true
depth would prove half to four fifths of the passing samples on the lamps frames, but no bound the
CPU holds proves any of them: every frame has depth writers with no GS bound (mesh batches whose
box proof fails, skinned and grid draws), and each sets its whole screen to the top.

**What a finer rule would need.**
- A bound of the scene's depth from above per tile at the volumes: the largest of the clears and
  of every depth writer's Z over the tile (under any depth test, the depth left at a sample is a
  value some writer wrote or the clear's). Every writer of lists 0 to 3 has to be bounded: per
  triangle, with the near plane's cut, for the mesh batches whose box crosses the eye's plane (the
  culler's occluder path does this for its 12000 triangles at a measured 6.8 ms of a Mali-G52's CPU
  a picture), per bone box for the skinned draws, per strip for the grids.
- Closed units after the exact pairs' cut: the prisms joined by cut pairs, with the unit's least
  depth (the table's columns already use them; they keep what per prism would prove).
- The draw: one scissor rectangle per draw, so a closed unit's tiles drawn as rectangles, or the
  strip drawn once per screen region with the units not proven zero there. Each drawn tile must
  hold every face of the unit there (the scissor cuts samples, not faces, so any closed unit stays
  exact per sample).
- The per-sample GPU form of the same rule exists: the depth bounds unit drops a closed group's
  fragments where the stored depth lies outside its range ([RENDER_PERF_2.md](RENDER_PERF_2.md#the-shadow-volumes-depth-bounds)).
  It leaves out stencil writes, not rasterisation, and priced at noise on the phone (RENDER_PERF_3);
  it skips a strip whose exact pairs were cut (`rd__volume_bounds_out`).

## The shadow volumes counted on depth fail (removed)

A pricing unit, built and priced, then taken out of the build; the reasoning and the counts stay
here as history.

**The rule.** The count adds a face's sign s where its depth test passes, so a sample gains
P = the sum of s over the faces that pass. Drawn with the op on depth fail and the sign swapped
(two stencil modes of their own, with their depth bounds twins) a
face adds -s where its test fails, so the sample gains F = -(the sum over the faces that fail).
P - F = S, the sum of s over every face covering the sample; the two forms leave the same
stencil (mod 64 under the write mask 0x3F) exactly where S = 0 at every sample. S = 0 is what
`rd_vb_closed` checks for a prism: every triangle present, wide enough that the snap cannot
change it, and the signed edge chain zero, on the converted GS positions (z plays no part). The
other premises are the ones the section above lists: corners at w = 1 with a depth in 0..1 and
inside the 8000-texel limit, so nothing is clipped, and Shadow.c dropping or sliding whole prisms
(`volumeVertsOutOfRange`, `clipVolumeEdge`). The exact pairs' cut leaves out two copies of one
primitive with opposite signs, so S is unchanged; the depth bounds test drops a sample only where
every face passes (both forms add 0) or every face fails (F = -S = 0). The count's readers (the
seven draws, the one draw's stencil read, DATE's bit 6 and the tiles' bit 7) read only the
stencil.

**Where it breaks, and the unit.** S is not 0 at a sample of an open prism (a sign flipped, a
triangle missing, a thin triangle whose facing the snap decides, a corner past the limit), so a
strip with one is drawn on depth pass, whole. A closed strip may mix the forms prism by prism
while no pair was cut; once the cut left out a pair shared by two prisms, each is short of a
quad and only the two together are closed, so the unit is the whole strip: every prism closed by
`rd_vb_plan` on the strip as Shadow.c sent it (before the cut). Strips whose tags are not
Shadow.c's, and those outside the depth bounds unit's gates (Z `GEQUAL` or `GREATER`, a 32-bit
Z, one sample, a depth target of 0.5 texels a GS pixel or more), stay on depth pass. A CPU test
checked all of it with a rasterizer of the GPU's rules over 300 random strips of mixed winding:
every closed strip the same byte for byte, cut or not; an open prism, a cut pair split between the
forms and the ops the wrong way round differed.

**What it costs.** A stencil written on depth fail stops the Adreno's low-resolution depth test
from dropping the failing samples, which the depth-pass form had nearly free, so the form pays
for a strip's failing samples where today it pays for its passing ones. The host counts of the
passing samples per strip (the replay tool's `--layers`, the phone's setting, the side quads'
fakes, depth bounds not offered on lavapipe), with the frames' rasterised totals from the table
above:

| frame | passing per strip | passing | rasterised | failing |
|---|---|---:|---:|---:|
| worst-1-1151 | 21,823,699 / 11,668,365 / 32,981,610 / 18,453,144 / 3,672,095 | 88,598,913 | not measured | not measured |
| at-1-952 | 37,920,333 / 2,233,977 / 1,451,842 / 1,485,348 / 3,126,133 / 166 | 46,217,799 | 97,608,164 | 51,390,365 |
| at-1-1196 | 21,286,613 / 16,757,856 / 23,887,102 / 4,220,178 / 4,733,892 | 70,885,641 | 211,926,784 | 141,041,143 |

(The table above's own run counted 70,948,112 and 46,126,819 passing, within 0.2 % of these.)
On both lamps frames with a total the frame fails on more samples than it passes, so every strip
on depth fail writes more than today; which strips fail on fewer was not measured (the strips'
rasterised samples need the measurement below).

**What was built, and why it went.** Off by default: every proven strip on depth fail, or (Vulkan
with precise occlusion counts alone) the strips whose last measured failing samples were fewer than
their passing ones, behind a start-up self-test (a closed mesh of mixed winding in front of the
depth, across it and behind it, and an open strip that had to be refused), with two rc bench rows
held to the baseline's picture. On the Pixel 4 XL's Vulkan bench over the three lamps frames both
rows priced inside the noise (every strip 1.08 ms less on 1150, between 0.78 and 1.29; noise on the
other two), so the unit was taken out with its rows, self-test, tests and switch: the shadow strips
are drawn on depth pass alone, as before it.

## The shadow composites over the last shadow box (removed)

**The idea** (a candidate of the shadow's review): the count and its composites are drawn over
the volumes' box (`rd_shadow_box.c`), the volumes' triangles' extent, which on the lamps frames
is the whole picture. The box of the count's non-zero texels is smaller, but it is known only
after the count is drawn, on the GPU. A box from the volumes' triangles of an earlier picture
cannot be smaller than this picture's own (it is the same rule), so the measured box has to be
read back.

**What was built, and why it went.** A release candidate's pricing unit, not exact: after the
count's one draw its target was copied into a readback buffer of the frame slot; when the slot came
round the box of its non-zero texels was read, and the next count's levels and composites were cut
to it grown by 8 GS pixels each side (the count itself still drawn whole). On the Pixel 4 XL
(Vulkan) its bench row took 1.3, 2.2 and 2.6 ms off the three lamps frames with a wide spread, and
in play the read-back box cost the render thread 31 to 35 ms of CPU a picture (14 without it), 20
to 28 pictures a second. It was taken out of the build with its row and switch.

## The units held back on Mali

The owner's question before a release: from how Mali phones (and the weaker Adrenos) failed
before, which of the release's units could lose the device on a Mali, and which to hold back
there. No Mali ran any of them: the project has no Mali device, and the host's Mali release gate
(`rd_release_mali_gate`) is lavapipe with a Mali's limits faked, which shows the pictures and the
pass counts, not a driver's faults. So this is a reading of the history, and each decision below
that holds a unit back is a guess from it, not a fault seen.

### The failures on record

No failure below has a proven root cause; each mechanism is the leading account, said as such.

| Device | Released in, contained in | What happened | Mechanism (as far as known) | Kind of change | What was done |
| --- | --- | --- | --- | --- | --- |
| Mali-G52 MC2 (Arm r32p1, Vulkan 1.1), issue 179 | presents in the step; fixed the next release | presents blocked 100 to 300 ms and stalled the game | established: the present ran inside the game's step; the FIFO fallback lengthened the blocks | the present path | the present moved off the step; the FIFO fallback kept to Qualcomm's driver (row `qualcomm-text`) |
| Mali-G52 MC2, issue 179, and Adreno 710, issue 211 | the release with narrow barrier scopes; contained the next | device lost (`VK_ERROR_DEVICE_LOST` at the submission wait) at game frames 124 to 130 of the first 3D scene, three starts in a row | unproven: narrower barrier scopes with uploads after the pre-pass, or the polled wait; later the VU record growing next to the mesh arena's first chunk | the work of the first 3D scene changed (barriers, waits, allocations) | row `android` `TILE_PHONE` (the wide scopes and single wait back); the record and arena made at start-up |
| Mali-G52 MC2, issue 179 | the index compaction on; held off the next release | every picture black from the first 3D picture (GPU work stopping in list 0's pass), a loss when backgrounded | unproven: index lists written by a compute pass, read by the driver as it sizes or fetches; robust access removed in the same release | a compute-written index buffer at the first 3D scene | row `mali-g52` `COMPACTION_DEFAULT` no |
| Adreno 710, issue 217 | two releases; an attempt the next | three of four runs lost the device at the first 3D scene | a hypothesis that fits all four runs: the skin check's own pipelines compiled and drawn | new pipelines drawn first in the first 3D scene | row `tile-phone` `SKIN_AS_BEFORE` |
| Mali-G52 MC2, issue 179 | the one-pass blend; removed three releases later (the reporter: "The texture glitches have been fixed") | exploded triangles ("graphical glitches everywhere") | unproven: the leading guess is the near-clip (code 36) pairs left unfused; the self-test never drew one | which blend pairs are drawn in one pass | the one-pass blend removed, back later in a narrower form (outside code 36, every corner at w = 1) |
| Mali-G52 MC2, issue 179 | the compaction's own form; held off the next release (the one this follows) | device lost on the first start, in a start-up self-test's replay (replay 28: 14 of 21 stamps unwritten) right after the compaction passed its own test | not found; narrowed to the shape of the compacted lists (a first index not a multiple of 4, draws of fillers alone) | a start-up self-test replaying a new form | `RD_VU_COMPACT_ARM_DEFAULT 0` |
| Mali-G52 MC2, issue 179 | several releases; contained by one picture at a time | single passes stalling at 13 to 44 times their median (no loss) | a correlation: the stalls come with two pictures queued | more than one picture in flight | row `arm-android` `ONE_AT_A_TIME`; the reporter's next log: no loss, 24 to 26 of 25 fps |
| Adreno 740, issues 93, 107, 123 | several releases | a frozen device compiling the VU shaders; a hang at the title's first 3D frame; hangs inside list 0's pass | unproven: the VU pre-pass and robust access live in both hangs; the hang follows the scene's first pass of a submission | shader constructs, the first 3D frame's passes | rows `adreno-740-qualcomm` (plain VU set, careful set, pre-pass off), `qualcomm-android` (`VkRenderPass` objects) |
| Adreno 740, issue 215 | three releases | silent ends and device restarts in the start-up set | a hypothesis: the kernel driver's memory near 4.4 GB, 20 to 24 MB a pipeline | memory | the start-up set stops at a kernel-memory limit |
| Adreno 640 (the owner's Pixel 4 XL) | release candidates only | three losses, three recovered hangs, each at the first draws of pipelines made just before | inferred: pipelines made on several threads at once occasionally bad on this driver | pipelines made in parallel | row `adreno-640-qualcomm` `COMPILER_SERIAL` |

Sources: the device table's settings (their evidence column, [DEVICE_TABLE.md](DEVICE_TABLE.md)),
[ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md) (issue 179's sections, the issue 123 hang's),
[evidence/android/ROOT179.md](evidence/android/ROOT179.md),
[evidence/android/I179.md](evidence/android/I179.md),
[evidence/android/LOSS3.md](evidence/android/LOSS3.md),
[evidence/android/DEVICES.md](evidence/android/DEVICES.md).

The pattern: the losses come (1) at the first draws after the GPU's work changes, in the first 3D
scene above all; (2) from index buffers the GPU wrote; (3) in start-up self-tests whose replays
draw a new form, and at the first draws of newly made pipelines. The one glitch came from changing
which pairs are drawn in one pass. Nothing on record traces a failure to a render area smaller than
the target (the pass area, pass cut and local reads where offered have been on for every
tile-based class, Mali included, for many releases) or to a read-only depth form (no Mali log
shows one running).

### What the Mali profile already turns off

The subpass read (row `arm`, a precaution: it had never run on a device), the blur fold (row
`mali`, the G52 bound by its ALU), the index compaction (row `mali-g52`), the narrow barrier scopes
and polled wait (row `android`), the skin check's own pipelines (row `tile-phone`), dynamic state and the
occlusion cull (row `tiler`), the ahead order (row `arm-android`). Dual-source blending is no row:
the G52 lacks it, so the two-pass blend applies, the one-pass blend chosen by its own device check
and held to "no pair back to two passes" by the gate. The lamps' render area (`LAMPS_AREA`) is set
by the PowerVR row and the desktop classes' default alone, the classes it was measured on; a Mali,
like Qualcomm's driver, keeps the lamps' pass whole by that rule, which is a rule of where it was
measured, not of a fault. The fog's read-only pass is **not** turned off by any Mali row: it runs
where `RhiLimits.depthSampledReadOnly` holds, which on a Vulkan 1.3 Mali (the r38p1 G52 a
reporter has) is dynamic rendering's own, and on issue 179's Vulkan 1.1 G52 depends on the driver
offering a store op NONE extension, which no log of it records.

### The release's units that reach a Mali, ranked

Ranked by how closely each resembles the record above and how much of its kind's history it
touches. Gains are the Pixel 4 XL's (no Mali priced any).

| Rank | Unit | Resembles | How closely | Exact | Gain measured | On a Mali |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | the reduction drawn into the window's image (`rd_reduce_window.c`) | the present path (blocked presents); a new shader drawn first | close: a new entry drawing into the swapchain's image under the pre-rotation (the device's surface turned 90 degrees), the present's pass changing form, and no start-up self-test of its own (it rests on the float reduction's) | yes (host) | 0.6 ms | **off** (row `mali-held`) |
| 2 | fog early, with the fog's depth read in place riding it (`rd_fog_early.c`, `rd_fog_ro.c`) | the first 3D scene's work changed; a self-test's replays of a new form | close: it moves SCENE's depth copy and the fog into other passes in every fogged 3D scene from the first, adds a start-up self-test of replays, and where the device offers it opens SCENE's depth read-only while the fog samples it | yes | fog in place 2.3 to 3.1 ms | **off** |
| 3 | the read-only pass's stencil forms (`rd_ro_stencil.c`) | a new attachment form at the first 3D scene | middling: `LOAD_OP_NONE`, or the layout `DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL` with a `DONT_CARE` stencil load, which the specification lets a driver without `separateDepthStencilAttachmentAccess` turn into a write of the depth the fog is sampling; the pass it acts on in a release is fog early's | yes (host) | inside noise | **off** |
| 4 | AURA_WORK's clear pended (`rd_clear_due.c`) | the clear skip's family (wrong textures or geometry on a PowerVR phone, cause not found); a pass removed | middling: one pass fewer where the aura draws, on a tile-based class alone | yes | inside noise | **off** |
| 5 | the paused scene's hold (`rd_hold.c`, its fixes) | a self-test's replays; a copy kept in memory | weak: the pause alone (not the first 3D scene), existing pipelines and a copy of SCENE; the game thread waits once a run through its self-test, a CPU wait, not a GPU form | yes (its self-test compares) | paused 40.6 to 59.5 fps | on |
| 6 | the float reduction's entries, the lean entries, the aura's lerp entry (`rd_reduce_float.c`, `rd_sprite_straight.c`, `rd_aura_lerp.c`) | new pipelines drawn first | weak: plain arithmetic entries of the start-up set, each behind its device self-test; the failures of fresh pipelines were Qualcomm's driver's (parallel creation) and the skin check's own pipelines on an Adreno 710 | yes | 2.3 to 3.4 ms (float); noise (lean) | on |
| 7 | the glow's paste over its rows (`rd_glow_rows.c`) | a render-area pass | weak: the existing pass area's render area on one more pass, a mechanism every tile-based class has run for many releases without a failure on record | yes | not on a phone | on |
| 8 | the additive sheets within 2 levels, the glow clean-up skip, the dead list 11 sprites, the zero cut's table, the shared side quads' exact form, the volume depth bounds, the NEAREST reads at one texel a pixel, the pacing changes | none | none: draws left out, CPU work, a sampler, a test the device offers or not | all but the sheets (2 levels) and the NEAREST reads (the bleed) | GPU: inside noise; CPU: 3.7 ms (the zero cut's table) | on |

### The decisions

- **Off on a Mali** (row `mali-held`, the start lines say so; behaviour automatic, no setting): the
  reduction into the window, fog early with the fog's depth read in place, the read-only pass's
  stencil forms, AURA_WORK's pended clear. Each changes the passes or the present path where the
  history says a Mali is sensitive, and its gain on a Mali is unmeasured. Where the history gave no
  basis either way (the stencil forms, the pended clear), the rule taken was to hold back what
  changes pass structure or the present path. These are guesses.
- **On**, as on every device: everything else in the table. The render-area unit stays on because
  the history has the pass area running on the class without a failure; the hold because it is the
  pause's alone and uses existing work; the new entries because each has its device self-test and
  no Mali failure on record came from an entry of that kind.
- **Every other device keeps them**: the row matches Arm's GPUs under Vulkan alone; the Adreno 640
  holds none back, so the Pixel 4 XL's numbers do not change (`rhi_device_table_test` checks it).
- **The gate**: `rd_release_mali_gate`'s base arm turns off every switch new since the last
  release's units (now with the reduction into the window, the stencil forms, the glow rows, the
  hold, the fog read in place, the float and NEAREST reductions, the own-run entry, the dead
  sprites, the zero cut's table, the depth bounds and the aura's lerp), and its exact, release and
  gated arms carry the four held units off as the device has them.
- **Bringing one back**: each setting's revisit condition: a Mali log from a release candidate
  with it on, without a loss.

## The lean entries on OpenGL and OpenGL ES

Three lean entries were made on Vulkan alone, each behind a start-up self-test that draws it and its general entry through the RHI and compares every byte: the glow's paste (`fx_paste_ps`), the shadow volumes' stencil-only entry (`date_clear_ps`) and the shadow composites' entry (`sprite_comp_ps`). The rule was never a missing feature: each module has OpenGL ES text in every build's shader table, and each self-test uses backend-neutral calls. `port/render/rd_gl_lean.c` says which units the OpenGL library's backends (OpenGL and OpenGL ES) make; Vulkan makes all three as before, Direct3D none.

**The glow's paste: on by default.** The Pixel 4 XL's OpenGL ES draw clock (one picture every 10 s, GPU stamps after each draw) put 32.5, 33.2 and 37.6 ms on the paste's pass, one full-size draw by `fx_frame_ps`, in the lamps pictures that drew the glow, against 2.6 to 5.3 ms on the same pass by `fx_paste_ps` under Vulkan on the same phone and build. Adreno's OpenGL stamps land late, so a stamp can hold earlier work; here the passes before the paste are the glow's small passes (each under 0.4 ms on both APIs) and the crack fill's (2.0 to 2.9 ms on both), so the paste's own draw is the difference. `fx_frame_ps`'s OpenGL ES text is 127 KB with five loops and fifteen texel loads; `fx_paste_ps`'s is 11 KB with none. The same bytes by its self-test; `ICO_RD_PASTE_SPEC=0` is the phone's A/B in any build.

**The volumes and the composites: on by default.** On the same draw clock the first draw of list 3's pass (the first composite, after the volumes in the scene's pass) held 13 to 39 ms on OpenGL ES (`sprite_ps`) against 8 to 12 ms on Vulkan (`sprite_straight_date_gt_ps`) in the lamps; 20 to 35 against 7 to 19 ms in the cutscenes. That stamp holds the volumes' and the DATE set-up's work too, so it did not split them. The phone's whole play-through under OpenGL ES on one build, with all three units against the paste alone, by scene (pictures a second, then the GPU's work a picture, medians): the lamp-lit opening (stage 1) 22.1 to 27.6 (49.4 to 36.4 ms), stage 41 34.5 to 36.0 (25.4 to 23.8), stages 42, 43 and 45 28.2 to 32.6 (37.3 to 33.7), 25.8 to 33.4 (34.6 to 26.5) and 29.2 to 35.7 (32.8 to 23.9), stage 40 25.1 to 34.0 (36.9 to 25.0), the first room letterboxed 25.6 to 35.2 (37.3 to 24.8) and in play 33.6 to 37.7 (24.6 to 21.9); paused 56.5 and 56.2. On its Adreno 640 every unit's self-test passed (the volumes' count the same under Z ALWAYS and Z GEQUAL; the composites' SCENE the same at 4377600 texels), and in every 10 s block after the start-up every volume draw went by `date_clear_ps` and every composite and level the gate takes by `sprite_comp_ps` (the untextured ones stay `sprite_ps`'s by the gate). So all three are OpenGL's and OpenGL ES's default (`RD_GL_LEAN_DEFAULT`), each behind its own self-test, which refuses the unit and logs it where the device's bytes differ; each unit's own switch (`ICO_RD_PASTE_SPEC`, `ICO_RD_VOLUME_FS`, `ICO_RD_COMP_SPEC`) still turns it off in any build. `ICO_RD_GL_LEAN` (read in a release candidate's build alone, no config key) names the units taken there instead (`paste`, `volumes`, `composites`, `all`, comma-separated); `0`, `off` or `none` takes all three away (the way back for a phone A/B); a word naming no unit leaves the default.

**What a lean entry cannot do: make a wrong blend right.** Each self-test compares the lean entry with the general entry it replaces, on the device, so a unit draws no other picture than `sprite_ps` (or `fx_frame_ps`) would. The flat entry (`sprite_flat_ps`, untextured screen draws) fails its self-test on the Adreno 640's OpenGL ES: there its reference arm, `sprite_ps`, blended with the second source equal to the first output (the dim kept the destination's colour; the other two LERP bands match that reading within one level on llvmpipe under `ICO_GL_FAKE_DUAL_LOST=sprite_ps`), while the blend self-test, the a1x, soft and straight-line entries' self-tests passed through the same `sprite_ps`. So on OpenGL ES the untextured screen draws (the pause menu's dim, the letterbox's bars, the fog's offset sprites, the shadow pass's untextured sprites, which `sprite_comp_ps`'s gate leaves to `sprite_ps` on Vulkan too) keep `sprite_ps`, where Vulkan takes `sprite_flat_ps` and then `sprite_straight_flat_ps`: the same draws and passes (the twin changes the fragment module alone), a longer fragment shader. The phone's picture check of those draws in the game: the pause menu over the first room, taken on OpenGL ES and on Vulkan from one build, differs by more than 8 levels at 0.057 % of the pixels and by more than 2 at 1.76 % (the dim, the bars and the held scene match by eye); a pair in play was not comparable (the camera moves after the pause ends). The screen-softening fold's start-up check fails there too, by the same sign and size, and keeps the softening's own pass (off in the measured runs). With the composites on, `rd_gl_lean_gles_selftest_sabotage` draws `sprite_comp_ps` with its second output lost: its self-test refuses it.

**Lines.** Once, at the first ask on OpenGL or OpenGL ES, and again at the first ask after a Graphics API switch to the library's other backend (the line names the backend in use):

```
rd: gl lean: OpenGL ES makes the lean entries made under Vulkan for: the glow's paste the shadow volumes the shadow composites (the build's default; each behind its own start-up self-test)
rd: gl lean: OpenGL ES makes the lean entries made under Vulkan for: the glow's paste (ICO_RD_GL_LEAN=paste; each behind its own start-up self-test)
```

(a release candidate's default line ends `(the build's default; ICO_RD_GL_LEAN=0 takes them away; each behind its own start-up self-test)`), and each unit's own state line (`rd: paste: ...`, `rd: shadow volumes: the stencil-only entry ...`, `rd: composites: ...`) and 10 s line as above. Tests: `rd_gl_lean`, `rd_gl_lean_gl_selftest`, `rd_gl_lean_gles_selftest`, `rd_gl_lean_gles_selftest_sabotage`, `rd_gl_lean_gles_paste_sabotage` (the paste's self-test sabotaged on OpenGL ES, `ICO_RD_PASTE_SPEC=sabotage`: refused, the paste left to `fx_frame_ps`), `rd_paste_spec_gl`, `rd_paste_spec_gles`, `rd_volume_fs_gles`, `rd_comp_spec_gles` ([TESTING_PROGRAMS_RENDER.md](TESTING_PROGRAMS_RENDER.md)).

## The fog by the depth test

A test switch, off by default in every build: it priced inside the noise on the Pixel 4 XL on Vulkan
and on OpenGL ES and is untried on other GPUs (a Mali among them), so the fog is drawn by
`fog_straight_ps`'s discard as before. `ICO_RD_FOG_ZTEST=1` turns it on behind its start-up self-test.

**Why.** Inside SCENE's open pass (the fog held or here, [RENDER_PERF.md](RENDER_PERF.md)'s "The fog
inside SCENE's pass") the fog draws with SCENE's depth bound read-only, its test ALWAYS and no write,
and its entry tests Z itself: `fog_straight_ps` loads the depth texel under the pixel and discards
where the stored depth is nearer than the sprite's (ZFog.c's GEQUAL). So every pixel of the picture is
rasterised and shaded before the discard: on lamps 1151 the fog and its tint rasterise 2.00 layers and
write 1.05 ("Full-screen layers, counted" above), the tint 1.00 of them, so the fog keeps about 0.05 of
the layer it shades.

**What** (`port/render/rd_fog_ztest.c`, `rd_fog_ztest.h`; `port/shaders/fog_straight.hlsl`,
`FOG_ZTEST`): the same draw with the pipeline's depth test GEQUAL on the depth already bound (no write)
and `fog_straight_zt_ps`, `fog_straight_ps` without the discard. A pixel the test rejects is not shaded,
and with no discard and no depth write the test can run before the shader (early Z). The compare is the
same one: the sprite's depth is `gs_z_to_depth` of its Z at the FrameCB's scale (the sprite vertex
shader's `gs_depth`), the entry's `ds` is `gs_z_to_depth` of the same Z and scale, and both are compared
GEQUAL with the stored depth the entry reads (the copy taken after the last write, or the same depth in
place). The bound `z = min(z, zs)` stays in the entry. Its key is `fog_straight_ps`'s twin with the slot
`RD_FS_FOG_ZTEST` and the test GEQUAL, turned in `rd__fog_straight_pipe` after that entry's own turn; the
start-up set makes it beside the early form's keys. A new fragment slot took the table past 224
entries: `RD_LIST_DRAWS_FS` (the list draws' fragment count) is 232.

**Where it does not apply** (today's form kept, each named in the gate's reasons): the fogs
`fog_lut_ps` draws (at 1x, a 24-bit depth, another test or form: its Z test is a run-time word over
several forms, the 24-bit steps' rounding of both sides, GREATER's bound and the sabotage of the reads,
so no entry of this form is built for it); the fog in its own pass (no depth bound: fog early off, the
MSAA epoch, the exact blend); the local read (`fog_lut_local_ps`, the depth its input attachment); the
buffer path; the crack fill in the fog's pass.

**Exact.** A start-up self-test (`rd__fog_zt_selftest`, the table's last check, after the fog's own
entry and the fog inside SCENE's pass, again at a new SCENE size) replays a frame of its own on SCENE at
its real size and scale twice, `fog_straight_ps` with its discard and then the depth test: cells in
front of the fog's Z (ramps across the table), at it (0xFFFFFF: equal, kept), one step behind it
(0x1000000), one step in front (0xFFFFFE), in the float depth's top band (0xFFFF8000) and at 0xFFFF00,
with gaps at the clear's depth, compared byte for byte over a band of SCENE; the second replay must
draw the form. Off by default: not asked, the check does not run, nothing of it is made, no key of
it joins the start-up set and the fog's draw is left as it came; asked (`ICO_RD_FOG_ZTEST=1`), on
where it passed, off for a start after a lost one (`ICO_LOSS_ROW`).
`ICO_RD_FOG_ZTEST=sabotage` draws the second replay's test GREATER, so the cell at the fog's Z is not
fogged and the check refuses. `rd_fog_ztest_ab` holds it to the bytes of the form without it on
fx-lightning-0300 at a 960x672 window (1.5x, full height: above 1x as on the Pixel 4 XL) and without
dual-source blending.

**Lines.** The state: `rd: fog ztest: the fog's Z test by the depth test GEQUAL on SCENE's depth bound in
its pass (fog_straight_zt_ps: ...) in place of fog_straight_ps's discard: off (the build's default, off
in every build: a test switch, ICO_RD_FOG_ZTEST=1 asks for it; self-test not run yet)` by default, and
`...: on (ICO_RD_FOG_ZTEST=1; self-test passed: N texels of SCENE the same, M fog draws by the depth
test)` where asked; the check's
own line `rd: fog ztest: self-test of fog_straight_zt_ps against fog_straight_ps: ...`; the first fog
drawn so, once; a fog kept for a reason other than off or the check, once a reason; every 10 s with fogs
seen `window: fog ztest: T of S fogs by the depth test, K kept (N reason, ...)`.

**Price.** The rc bench's pair "v124: the fog by the depth test on (exact)" and "off (exact)"
([ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md)) on the Pixel 4 XL's Vulkan bench over
the three lamps frames priced inside the noise, and it measured inside the noise on OpenGL ES on the
same phone too; it is untried on other GPUs. So it is off by default in every build: a test
switch, with the bench's pair offered where `ICO_RD_FOG_ZTEST=1` ran its check.

## List 0's pass on the lamps, accounted

**Why.** On the Pixel 4 XL (Adreno 640, Vulkan, Enhanced 3040x1440) the rc bench's row "list 0's pass
with one draw kept under a one-pixel scissor, the rest not drawn" took 16.3, 11.7 and 14.1 ms of GPU off
the three lamps frames (1150, 951, 1195; baselines 55.2, 53.6 and 57.4 ms with the phone warm, so read as
shares: 30 %, 22 % and 25 %), the largest piece of the picture; list 3's pass the same way 4.9, 7.5 and
7.5. SCENE's first pass holds lists 0 to 2 and the shadow volumes (the vertex price rows' account above),
so the row takes all of them, and the volumes under a half scissor took 5.0, 2.5 and 3.7 of it.

**What the pass draws** (the replay tool in the phone's setting on lavapipe, the three frames; passing
samples by the draw layer's `--layers`, rasterised fragments by a probe layer with an empty fragment
stage and no depth test; M = millions):

| frame | list 0 nd (Z, early) | s and a with Z (late) | b (early twin, no Z) | the alpha-test pairs: rasterised a pass / a's fragments failing depth | volumes' passing stencil samples |
|---|---|---|---|---|---|
| 1150 | 13 draws, 6.16 M passing | 8 s + 55 a + 1 s, 7.35 M passing | 55, 7.23 M passing | 28.79 M / 19.12 M | 88.60 M |
| 951 | 23, 4.34 M | 7 s + 72 a + 1 s, 6.59 M | 72, 10.61 M | 27.81 M / 13.83 M | 46.22 M |
| 1195 | 9, 4.52 M | 7 s + 48 a + 2 s, 7.26 M | 48, 11.73 M | 35.19 M / 20.25 M | 70.89 M |

The pairs are the alpha-test splits (`TEST GREATER 0x60`, `AFAIL FB_ONLY`, the Z write on): the a pass
draws the passing pixels with the depth write and a discard, the b pass the failing ones without it.
Every b pass already takes its early twin; every a and s pass with the Z write keeps the depth test after
the pixel, because the Qualcomm guide's "Early Z Rejection" rule turns early rejection off for a shader
with a discard (and Vulkan's early fragment tests would write the depth of a discarded fragment). So an a
pass shades every fragment it rasterises: on 1150 the pairs' a passes rasterise 28.79 M of which 19.12 M
fail the depth test, and they are shaded all the same. The phone's 10 s lines over the bench's replays of these
frames say the same: 47.5 a passes and 10.1 s passes a picture by the late entries, 47.5 b passes by
the early twin.
82 to 89 % of the pairs' fragments lie in triangles whose texels are both above and below the reference
(1150: 25.63 of 28.79 M; 1195: 28.89 of 35.19 M), so a per-triangle alpha proof reaches about a tenth.

**Earlier findings on the same pass** (closed, each by the measurement named): the lean entries' whole
fragment work is about 2.5 to 3.5 ms on these frames ("List 0's fragment work, priced": a constant texel
saves that much, a constant colour nothing); the filter and mips, the alpha test off, the exact
front-to-back order and the alpha-test split by depth first all priced inside the noise there; LRZ is
worth about 0.9 ms to lists 0 to 2 on the lamps and failing fragments are nearly free with or without it
("LRZ in list 0's pass"); the per-draw Hi-Z test drops no list 0 draw on 1150 and the exact order moves 9
("List 0's overdraw, counted on the CPU", RENDER_PERF_2); the depth as D24S8 priced no gain; the volumes'
waste is per texel, with no exact cut from what the CPU knows ("The shadow volumes, accounted"); the
cut-out cards over their non-empty cells were stopped at a count that took only the a passes' fragments
passing the depth test (1.8 M on 1150), which assumed the a passes' failing fragments cost nothing; the
VU pre-pass is two record passes of about 0.8 ms ("The VU pre-pass's passes"). The vertex price row
"list 0's mesh draws drawn twice, the repeat writing nothing" cost about what the draws cost: the repeat
writes nothing and fails the depth test almost everywhere, so its cost is the shading the late test
keeps.

**The rows that priced the late test** (four rc bench rows, since removed). A ZW pass is a draw bound
to a lean entry with a discard that writes depth.
- "the alpha-tested passes that write depth drawn twice, the repeat late (exact)" and "... the repeat
  early (exact)": each ZW pass is drawn and at once again with no colour, depth or stencil written, by
  the same entry or by its early twin. Nothing is written, so both are the baseline's picture (the
  tool's A/B on the three frames: the same bytes) and the bench holds them to it. Late less early is the
  price of the shading the late test spends on fragments that fail it, with nothing downstream changed.
- "the alpha-tested passes that write depth not drawn (priced)": their whole cost as a bound; later
  depth-tested work grows without their depth (1150 on lavapipe: the volumes' passing samples 88.6 to
  126.6 M, the fog's 0.19 to 2.44 M, lists 4-6 0.18 to 3.23 M).
- "the alpha-test splits' second passes not drawn (priced)": the same area through the early twin, no
  depth written, nothing downstream changed: the comparison.
If the late row cost clearly more than the early one, the ZW passes' hidden fragments would be where
list 0's time sits on the Adreno. On the Pixel 4 XL's Vulkan bench (baselines 53.6 to 57.4 ms; frames
1150, 951 and 1195) the late repeat cost 3.0, 4.7 and 5.2 ms, the early one 3.0, 3.4 and 3.2, their
spreads overlapping: the late depth test is not a large price there, and the ZW passes cost about 3 to
5 ms of the picture. The ZW passes left out cost 2.5, 1.2 and 3.3 ms more (later work grows without
their depth); the splits' second passes left out saved 3.6, 4.1 and 3.2. The rows were taken out of
the bench.

**The cut that would have followed (not built: the rows above put it at a part of 3 to 5 ms).** An a pass draws nothing at a pixel where its alpha test
fails, so it may be drawn under a scissor that leaves out screen tiles where the test fails at every
fragment the draw can put there (the texels each tile's footprint can read, with the filter's margin,
times the vertex alpha's range, below the reference): the same fragments everywhere else, no new
vertex, so the same bytes. Its size is not counted: the cards' empty 16x16 texel cells hold 6.57 M of
the 28.79 M a-pass fragments on 1150 (the cards count above), and a screen tile's footprint is smaller
than a cell where a card is magnified. The CPU needs each draw's projected triangles and texture
coordinates (the alpha plan and the narrowing's per-triangle texel bounds hold the parts); a start-up
self-test with a sabotage arm (a tile kept out where one fragment passes) and a byte compare would hold
it.

## The shadow prisms that hold no scene point (removed)

**The question.** On the Pixel 4 XL the lamps' shadow window is about a third of the picture's GPU
time (the volumes and the composites about equally), and the volumes' cost follows the samples they
fill (RENDER_PERF_3, "The shadow volumes, accounted": the one-pixel scissor row saves as much as the
volumes not drawn). Which exact cut of the volumes' samples is left, after the cuts already closed?

**The candidates, checked** (lavapipe at the phone's setting, the three lamps bench frames
worst-1-1151, at-1-952 and at-1-1196, the volumes as drawn after the exact pairs' cut):
- *The extrusion cut at the far bound of what can receive the shadow* (each prism ended at a plane
  past every receiver along the light, closed by a cap there). The volumes are drawn at w = 1, so the
  depth test looks along the GS Z at every texel: a sample of the volume passes where the volume lies
  between the scene's surface and the eye's side of the depth range. Take the half-space H on the
  receivers' side of the cut plane. When every surface the depth holds lies in H and the eye's side of
  the range does too (the camera on the receivers' side of the plane, as in every scene with the
  light from above), the segment from a surface point to the eye's side lies in H (a half-space is
  convex), so the part of a prism beyond the plane lies behind every surface at every texel: the cut
  can remove only samples that fail the depth test, never one that passes, and the Adreno's
  low-resolution depth test already drops those cheaply (the LRZ row above). A cut that does reach
  passing samples has to end a prism where the surface behind it lies beyond the plane, which only
  the depth itself can tell; no bound the CPU holds proves it ("Shadow volumes wholly in front or
  behind, counted": every frame has depth writers with no bound). Not built as a cut.
- *A scissor or depth bounds per volume*: closed (RENDER_PERF_3 (c): the triangles rasterise only
  their own area; the depth bounds unit is priced at noise and skips a strip whose pairs were cut).
- *Volumes in pixels the composites never read*: closed (the count's box is the whole picture on the
  lamps frames, RENDER_PERF_3 "The shadow chain's passes over the volumes' box"; whole prisms behind
  every surface over their box hold 0 to 7 % of the rasterised samples and no passing one, above).
- *Front and back faces that cancel wholly*: the exact pairs' cut takes the shared side quads; the
  identical triangles of opposite sign left are 3,388 samples on the lamps (RENDER_PERF_3).
- *Draws against samples*: the one-pixel row saves as much as or more than the volumes not drawn
  (RENDER_PERF_3), so the cost is the fill, not the draws.

**What is left: prisms that hold no scene point.** A prism adds, at a texel, the winding of the scene
point there (the surface the depth holds) about the prism: 0 wherever that point lies outside it. So
a prism that contains no scene point at any texel adds 0 everywhere and can be left out exactly; so
can its far part beyond the last point it contains (the per-prism form of the extrusion cut above,
with the true depth). Counted with a CPU rasterizer of the GPU's rules against the depth read back
at the volumes (the prism compared texel by texel, as drawn whole and as cut or left out; the
model's whole-strip totals equal the table's above on the two frames it holds, and lavapipe's own
per-strip passing counts within 2.2 %, the model placing the corners half a texel from the device):

| frame | prisms | drawn: rasterised / passing | each prism at its least exact far cut | the prisms that hold no scene point left out | one cut a strip |
|---|---:|---|---|---|---|
| worst-1-1151 | 728 | 218,548,898 / 88,642,870 | 183,213,774 / 79,024,498 (-16.2 % / -10.9 %) | 390 prisms: 181,997,252 / 78,391,436 (-16.7 % / -11.6 %) | 0 / 0 |
| at-1-952 | 656 | 97,608,164 / 46,126,819 | 39,948,788 / 19,594,155 (-59.1 % / -57.5 %) | 456 prisms: 49,841,904 / 24,030,381 (-48.9 % / -47.9 %) | -0.8 % / +0.1 % |
| at-1-1196 | 645 | 211,926,784 / 70,948,112 | 129,150,358 / 51,036,772 (-39.1 % / -28.1 %) | 456 prisms: 136,232,840 / 53,973,002 (-35.7 % / -23.9 %) | 0 / 0 |

(The cuts at a 1/32 step of the extrusion; a strip's prisms are cut separately, the pairs between
them cut again where they still match. One cut for a whole strip, the form that keeps every shared
quad the same primitive, removes nothing: each strip holds a prism that reaches its receiver.) Most
of what any exact far cut can take is the prisms that hold no point at all.

**What was built: the measure on the frame, a pricing unit** (off by default, since removed). The CPU cannot know which prisms are empty without the depth
the volumes test, and that exists on the GPU after lists 0 to 2. So a strip seen in an earlier
replay (every vertex byte the same) is recorded when it is drawn again; when the pass that held the
volumes ends, the volumes' depth is copied into a readback buffer; when the frame slot comes round,
the CPU marks the prisms that hold no scene point; and a strip with a mask is drawn without them
(before the exact pairs' cut, the prisms left numbered again so the cut pairs what remains). A
prism is marked only when it is closed (`rd_vb_closed`) and every texel any of its faces may cover
(the face grown by one texel, for the device's snap and placement) shows all its faces in front of
the stored depth or all behind it by 2^-18 plus the face's slope over the growth; one undecided texel, or two faces disagreeing at one, keeps it. The bench's kept frames are
replayed unchanged, so there the unit is exact on the frame and prices what an exact choice of
prisms would save; a moving picture's strips are never seen twice and are drawn whole. Measured on
lavapipe (the replay tool, `--repeat 6`, the passing samples of the volumes' draws by `--layers`;
the picture byte for byte the baseline's on all three frames):

| frame | closed prisms | marked | volumes' passing samples | the measure's CPU time (host) |
|---|---:|---:|---|---:|
| worst-1-1151 | 364 of 728 | 155 | 88,598,913 to 83,924,955 (-5.3 %) | 160 ms |
| at-1-952 | 437 of 656 | 254 | 46,217,799 to 33,491,865 (-27.5 %) | 278 ms |
| at-1-1196 | 236 of 645 | 146 | 70,885,641 to 63,861,081 (-9.9 %) | 441 ms |

The marked prisms are fewer than the empty ones of the count above: half the prisms are open in
`rd_vb_closed`'s sense (a face too thin for its facing to survive the snap), and the margins keep
prisms that pass near a surface.

**Why it went.** Its start-up self-test (single closed prisms wholly in front of a cleared depth,
across it and behind it, drawn with the unit off and on through the real depth copy, the count read
back) failed on the Pixel 4 XL (Vulkan): the count differed at 8674 of 262144 texels with 8 prisms
left out, so the unit refused itself and its bench row was never offered; there is no device price.
Even exact, it acts only on a frame replayed unchanged (a play form would need the GPU to choose the
prisms, not designed), and it takes 5 to 28 % of the volumes' samples where the half-scissor row,
about three quarters of them, priced 5 to 9 % of the picture. It was taken out of the build with its
row, self-test, tests and switch.

## The pictures between ticks: the held shadow levels and the stub warp (removed)

Two pricing units, built and priced, then taken out of the build; the account and the prices stay
here as history.

**The account.** At 45 pictures shown of 30 ticks a second, two ticks (66.7 ms) hold three pictures:
a tick's first picture twice (T) and one picture between ticks (B), so the GPU's work for the pair
is 2T + B. The Pixel 4 XL's Vulkan play-through at Enhanced (motion blur and softening off, Frame
rate 60), from the 10 s `perf ticks` and `step rule` lines, the blocks' GPU work a picture (mean,
the median of the blocks' medians in brackets):

| scene | T ms | B ms | B / T | B a second | shown | 2T + B ms |
|---|---|---|---:|---:|---:|---:|
| lamps (stage 1) | 31.1 (33.50) | 25.4 (26.45) | 0.82 | 3.2 | 32.1 | 87.6 |
| stage 42 | 26.4 (28.15) | 20.4 (27.35) | 0.77 | 9.0 | 39.6 | 73.2 |
| stage 40 | 25.3 (24.75) | 20.7 (20.65) | 0.82 | 11.1 | 40.9 | 71.3 |
| the first room, letterboxed | 24.7 (25.15) | 23.4 (23.45) | 0.95 | 8.5 | 43.0 | 72.8 |
| stage 43 | 22.7 (22.10) | 22.1 (21.90) | 0.97 | 11.9 | 43.4 | 67.5 |
| stage 45 | 21.6 (20.90) | 19.4 (19.75) | 0.90 | 16.1 | 46.2 | 62.6 |
| stage 41 | 21.0 (20.10) | 19.7 (20.00) | 0.94 | 16.7 | 48.0 | 61.7 |
| the first room in play | 18.7 (18.75) | 18.6 (18.65) | 0.99 | 21.3 | 52.4 | 56.0 |

Every block of those scenes is GPU-bound (the `perf scene` line), and the step rule's held
pictures between ticks were held by the GPU's pipe (the submit thread busy with the picture before,
or the GPU's slot fence), almost never by the measured reads or the interpolation: the rule holds a
picture between ticks because the GPU cannot fit it before the next tick, not one it could show.
The scenes under 45 are those whose 2T + B passes 66.7 ms. B is nearly as dear as T because a
picture between ticks replays the whole frame (rd_interp.c): only the glow can be held (Original's
Glow between frames), and the shadow window alone priced 0.7 to 3.8 ms of B
(a release candidate's switch, since removed, that drew no shadow window between ticks, against its
twin: stage 43 22.2 to 18.6, stage 45 19.2 to 16.2,
the letterboxed room 23.5 to 19.7, stage 40 21.0 to 19.0, stage 42 20.4 to 19.1, play 18.7 to
17.7).

**The held shadow levels** (off by default, since removed).
A tick's first picture drew list 3's window as ever and noted each level's box, reason and
rectangles as it drew them; the fine levels above 1x stayed in their own textures. A later picture of the tick whose camera (its view and projection) is
the first picture's to the bit drew a copy of the frame with list 3's reset and volumes as RDC_NOP;
at the replay the count did nothing, each level sprite drew nothing and left the first picture's
box and rectangles at its own ordinal, and the composites drew as ever over those boxes, reading
the levels the first picture left. Refused, the window drawn, without the first picture's record of this tick or with
another replay since it, under a camera that moved, in a frame with more than one window or a level
written outside list 3, and where the self-test failed. A second form held under a moving camera too
(the measure of what a moving camera would show: every shadow then lags the camera by the
picture's share of a tick; a moving camera would need the levels re-projected, which they cannot
be from a screen-space blur, or the window drawn).

A start-up self-test (a frame of its own drawn as a tick's first picture, then held, SCENE compared
byte for byte, with a sabotage arm) stood behind it. At the phone's setting (3040x1440,
`tools/png_flip.py` at 110.70 pixels a degree, every second pixel), the last picture between ticks
against the window drawn: the phone's second play pair of fixtures after its tick before (the camera
still, casters moving) mean 0.0002, 99th percentile 0.0006, max 0.4915, 0.046 % of pixels over 0.1;
`fx-gate` after its tick before with the moving-camera form mean 0.0004, 99th percentile 0.0027, max
0.6422, 0.109 % over 0.1 (the fixtures' textures are patterns, not the game's). On the Pixel 4 XL's
Vulkan play-through the still-camera hold changed nothing (stage 42 39.8, stage 43 43.9, stage 45
46.6 shown a second against 39.6, 43.4 and 46.2) and the moving-camera form gave about one more
(stage 43 44.5, stage 45 47.2); no blind test was run.

**The stub warp** (a price, the picture wrong wherever something but the camera moved; since
removed). A tick's first picture ended SCENE's pass at list 11's start and copied SCENE's colour and
depth (`rd__depth_copy_take`); a later picture of the tick replayed lists 0-10 as RDC_NOP and drew
SCENE from the copy by one full-size pass: each pixel read the copy's depth at its own place, went
through this picture's world-to-GS-screen matrix back to the world and through the copy's to the
copy, and sampled the copy's colour there; then lists 11-12 and the present as ever. On a still tick the warp reads the copy
where each pixel is and the pictures are the bytes of the replay. On `fx-gate` after its tick before
(the camera moving), the last picture between ticks against the replay: FLIP mean 0.0018, 99th
percentile 0.0488, max 0.8033, 0.476 % over 0.1; on the phone's second play pair (the camera
still, objects moving) mean 0.0030, 99th percentile 0.0849, max 0.9067, 0.842 % over 0.1. The first picture paid
the pass's end and the two copies, more than the cheap picture between ticks saved: on the Pixel 4
XL's Vulkan play-through every scene was slower (shown a second, without it in brackets: lamps 26.5
(32.1), stage 41 38.5 (48.0), stage 42 32.2 (39.6), stage 43 35.2 (43.4), stage 45 37.4 (46.2),
stage 40 32.5 (40.9), the letterboxed room 35.7 (43.0), the first room in play 41.9 (52.4)).

What a shippable warp would still need, none of it built or priced: the objects' own motion (per
draw, rd_velocity.c's pairs give it, a forward splat or a motion-vector pass); the fog's sheets,
the halos and the particles drawn fresh over the warped scene rather than re-projected with what
lies behind them; disocclusion filled (the pixels the copy never saw: a second layer, or the
previous tick's picture, or redrawing those tiles); the depth read where the point was, not where
the pixel is (the backward warp's error at depth edges); SCENE's depth for list 11's draws that
test it; the Full pixel crop and the extended frame's columns in the screen mapping; the 2D layer
already drawn fresh on top (lists 11-12 are replayed as now).

## What was priced on the phone, and what came of it

One round of pricing on the Pixel 4 XL (Adreno 640) aimed at 45 pictures a second on Vulkan and on
OpenGL ES, the lamp-lit opening first. Every play-through below is the same route at the Enhanced
preset (the window's 3040x1440, Frame rate 60, vertical sync on, Motion blur and Screen softening
off), read by `tools/phone_report.py rate`: pictures shown a second, the mean of the scene's 10 s
blocks, the phone at thermal status 0 or 1. A picture-changing candidate was to pass
[the picture gate](PICTURE_GATE.md); none was judged by it, so every unit on by default below is
exact.

**OpenGL ES: what shipped, step by step.** The first column is a build with only the release
candidates' own read-back cost removed (the flicker watch's `glReadPixels`, which release builds
never link: [BACKENDS.md](BACKENDS.md)), so it stands for the drawing before this round. Each later
column adds the units named above it, on by default, each behind its own start-up self-test:

| scene | before | + the glow's paste by `fx_paste_ps`, the GPU end pulled back, the fog by the depth test | + the lean volumes and composites, the swap's wait read as the GPU's | + the fog edge probe's depth read by a dispatch | at the end |
|---|---:|---:|---:|---:|---:|
| the lamp-lit opening (stage 1) | 20.1 | 22.1 | 28.4 | 28.9 | 29.2 |
| stage 41 | 31.1 | 34.5 | 40.1 | 41.8 | 41.5 |
| stage 42 | 26.6 | 28.2 | 33.4 | 34.4 | 34.0 |
| stage 43 | 24.6 | 25.8 | 36.1 | 37.4 | 37.4 |
| stage 45 | 26.2 | 29.2 | 39.0 | 40.4 | 39.9 |
| stage 40 | 21.3 | 25.1 | 36.7 | 37.9 | 37.3 |
| the first room, letterboxed | 22.0 | 25.6 | 37.5 | 38.4 | 38.2 |
| the first room in play | 29.7 | 33.6 | 43.3 | 44.7 | 44.5 |
| paused | 30.0 | 56.5 | 57.2 | 57.1 | 56.8 |

The fog by the depth test was on in the builds of the second column on; it priced inside the noise and
is off by default now ([the fog by the depth test](#the-fog-by-the-depth-test)). The sections: [the
lean entries](#the-lean-entries-on-opengl-and-opengl-es), [the fog by the depth
test](#the-fog-by-the-depth-test), the pacing rules in [DISPLAY.md](DISPLAY.md) and the read copies
in [BACKENDS.md](BACKENDS.md). The lean volumes and composites alone, against the paste alone on one
build, are the lean entries' section's numbers; the second pacing rule took the first room in play
from 37.7 to 43.3 with them. At the end OpenGL ES reaches 45 nowhere but on the pause menu, and
Vulkan on the same phone stays ahead in every scene (below).

**OpenGL ES: priced and closed** (each against the same build's defaults on the same route):
- swap interval 0 (`ICO_RHI_GL_SWAP=0`): taken by the driver, no change (the first room in play
  29.8);
- the VU pre-pass on with the textures uploaded first: no gain (the opening 19.6, play 29.8); the
  pre-pass alone on a later build: worse in the opening and the cutscenes (the opening 17.9 against
  28.9, stage 41 22.9 against 41.8, the render thread 33 to 43 ms a picture), no better in play;
- list 3's depth invalidated at every OpenGL pass's end (`ICO_RHI_GL_L3_DEPTH=invalidate`): no
  gain (the opening 20.1);
- DATE by the snapshot (`ICO_RD_DATE_PATH=snapshot`): worse (play 40.0 against 44.7, stage 45 34.7
  against 40.4);
- the local read off (`ICO_RHI_GL_LOCAL_READ=0`): worse (play 41.2, stage 45 37.4).

**Vulkan: nothing changed by default.** The end build had the fog by the depth test on, which priced
inside the noise and is off by default now. The play-through at the start and at the end: the opening 31.9 and 32.5, stage 41 47.9 and
48.1, stage 42 39.1 and 39.6, stage 43 42.7 and 44.0, stage 45 45.5 and 46.8, stage 40 39.3 and
41.1, the first room letterboxed 41.9 and 43.0, in play 51.4 and 52.4, paused 59.2 and 59.9:
differences of the size that builds with no change to Vulkan's drawing show between them (stage 43
41.5, 43.4 and 44.0, stage 40 40.4, 40.9 and 41.1 on three such builds), so no gain is claimed. The lamps hold one picture a tick (2292 tick-first pictures
against 257 between ticks in a play-through), so 45 there needs about 10 ms out of a tick's own
32.6 ms picture; no exact cut of that size was found. Priced on Vulkan:
- the glow held between ticks at Enhanced (`ICO_RD_GLOW_REDRAW=0`, the play-through): no gain (the
  opening 30.9 against 31.9, every scene within the noise); Enhanced's Glow between frames stays
  Smooth;
- the rc bench's rows over the three lamps frames (GPU ms off a 53.6 to 57.4 ms picture): list 0's
  pass with one draw kept 16.3, 11.7 and 14.1 and list 3's 4.9, 7.5 and 7.5 (accounts:
  [list 0](#list-0s-pass-on-the-lamps-accounted)); the volumes under half a scissor 5.0, 2.5 and 3.7
  (information only: a reduced-size effect is not allowed); the glow's paste and the crack fill
  not drawn 2.5, 4.1 and 4.6 (a bound: no exact join of the two exists, [the traffic
  ledger](#the-traffic-ledger)); the fog by the depth test, the fog's flat tint not drawn and the
  volumes on depth fail inside the noise; the late depth test of list 0's alpha-tested passes
  inside the spread of its early twin's (3.0 to 5.2 against 3.0 to 3.4);
- the composites over the last shadow box: 1.3, 2.2 and 2.6 off on the bench, but in play its
  read-back cost the render thread 31 to 35 ms of CPU a picture (20 to 28 a second): removed;
- the prisms that hold no scene point: refused by its own self-test on the Adreno, no price:
  removed;
- the shadow window not drawn between ticks (a price only): stage 43 and stage 45 2.4 more a
  second, play 1.2, the opening none; the held shadow levels built from it: no change with the
  camera still, about one more a second in stages 43 and 45 with the camera moving (picture-changing,
  no blind test): removed;
- the stub warp between ticks: slower in every scene (the opening 26.5 against 32.1): removed;
- every shared pair of the volumes' side quads left out (`ICO_RD_VOLUME_PAIRS=all`): about one more
  a second, picture-changing: off, a bench and test word alone.

**Pacing for even motion** (Vulkan, Frame rate Uncapped with vertical sync off): the content drawn
for the refresh predicted to show it was less even in play than the defaults and slower in the
cutscenes (stage 42 30.4 and stage 43 32.4 a second against 39.6 and 43.4); the even cadence held
three refreshes a picture, about 30 a second everywhere. The owner turned that direction down; the
release candidates' switches stay off ([DISPLAY.md](DISPLAY.md)).

## The five exact units on in a release

The owner's ruling for lamps of 2026-12-12, "Dig, ship what is proven", for six units that were
the release candidates' default alone.

**The measurement.** Pixel 4 XL (Adreno 640), Vulkan, a release candidate, the Enhanced preset with
Motion blur and Screen softening off, no cool-down, one run each. With the six units off, the
lamps bench picture took 53.52 ms and the run's mean was 40.6 pictures a second. With them on, the
picture took 50.81 ms and the mean was 42.7. The bench's noise bound was 2.09 ms, so the 2.71 ms
gap is outside it. This one pair of runs is the evidence. No unit was priced alone in it.

**Promoted.** Five of the six are on in every build. Each is exact: the bytes are the same, each
unit's A/B checks that on the host, and its sabotage arm proves the A/B can see a change. Each is
held until its start-up self-test passes, and each refuses itself for the run where that
self-test fails:
- the VU passes' early twins (`rd_vu_early.c`, [RENDER_PERF_2.md](RENDER_PERF_2.md)); also off
  without dual-source blending, and off where the premultiplied entries are off;
- the shadows over the volumes' rectangles (`rd_shadow_rects.c`);
- the DATE snapshot's pass over its area (`rd_date_area.c`, Vulkan alone);
- the depth copied without its stencil (`rd_depth_alone.c`, Vulkan alone);
- the last step without SCENE's dead depth (`rd_tail_depth.c`).

All five are also off for a start after a lost one (`ICO_LOSS_ROW`). Their sections are in
[WORK_BUFFERS.md](WORK_BUFFERS.md). `rd_release_on_default` holds them to the build's default.

**Not promoted.** The shadow count's clip to the box of its clipped triangles (`rd_shadow_box.c`)
stays on in release candidates alone. It is exact by construction and has its own A/B
(`rd_shadow_clip_ab`). But it has no start-up self-test, no state line and no point where it
refuses itself, so it does not meet the form the others meet.

**Start-up.** Each self-test's time is in the start-up checks' times line. On the phone's run with
the units on, the self-tests took:

| self-test | time | made for it |
|---|---:|---|
| the depth alone | 1.6 ms | |
| the last step's depth | 488.7 ms | 9 pipelines, 4 buffers |
| the VU early twins | 524.2 ms | 69 pipelines, 24 modules |
| the shadow rectangles | 115.6 ms | 2 pipelines |
| the DATE area | 2.7 ms | |

The start-up checks took 12571.7 ms in all, against 12269.2 ms in the run with the units off.
The last step's self-test runs again when SCENE's size changes. No unit adds a key to the start-up
set.

**The draw pattern** ([TESTING.md](TESTING.md#the-draw-pattern-gate)). The promotion moved two
counts of the gate's tables on every profile, and nothing else moved them: with the five units'
words at 0 every count of every fixture is the tables' of before, under each of the four profiles.

- `draws`, the shadows over the volumes' rectangles alone (its word at 0 gives the old count). A
  shadow count over two bands is two scissored draws where it was one: one more draw in the
  count's pass on `fx-pattern-mali-slow541`, `fx-mobile-164` and `fx-phone-2199`. A composite over
  n rectangles is n draws of the same vertices where it was one, in list 3's pass on SCENE: one
  more draw on `fx-pattern-mali-slow541`, three more on `fx-mobile-164` and `fx-phone-2199`, and
  six more on those two under the Mali profile, where the two-pass blend draws each rectangle in
  both of its passes. `fx-pattern-mali-frame`, whose count is one band and whose composites take
  one rectangle each, has no more draws. The passes, the VU draws, the merge, code 36's pairs
  and the VU draws drawn twice by the two-pass blend are the same.
- `pipelines`, two self-tests that keep the pipelines they draw through (the early twins'
  self-test releases its own). The last step's draws the pause menu's bands with SCENE's depth
  attached: `sprite_ui_vs` with `font_sheet_ps`, `menu_tex_ps` and `menu_sheet2_ps` to
  `menu_sheet4_ps`, 5 pipelines under the desktop and PowerVR profiles, 11 under the Adreno's
  (those and `sprite_ps`, in up to three blend states), 16 under the Mali's (the `_nodual`
  builds). The shadow rectangles' draws its two-caster frame: `sprite_world_vs` with
  `sprite_flat_ps` and `sprite_ps` or `sprite_straight_date_gt_ps`, 2 pipelines under the
  desktop and PowerVR profiles, 3 under the Adreno's, 4 under the Mali's (the `_nodual` builds,
  and `sprite_straight_date_gt_asf_ps`'s). So 7, 7, 14 and 20 more on every fixture of the
  desktop, PowerVR, Adreno and Mali profiles. They are made at the start, inside the two
  self-tests' times above, and not in play: the pipelines alive after each replayed frame are
  those of before and these.

What to watch on a device nobody here owns: a Mali without dual-source blending, an Adreno on
Qualcomm's own driver and a PowerVR draw each shadow count once a band and each shadow composite
once a rectangle from this change on. Their next logs answer for it by the lines `shadow rects:
on (self-test passed: ...)` and `tail depth: on (self-test passed: ...)`, or the refusal each
prints in their place, and their pictures by the shadows in a room with two or more casters
apart; `ICO_RD_SHADOW_RECTS=0` draws the one box as before.

Across the 57 distinct Pixel 4 XL start-up lines in the logs of the release candidates before this change,
the three slow self-tests took these times, by the graphics API each log names first. Three Vulkan
starts in which the early twins' test took over 3 s are set apart (two of them the first start
after a switch to Vulkan):

| self-test | the three slow Vulkan starts | other Vulkan starts (30) | OpenGL ES starts (24) |
|---|---:|---:|---:|
| the last step's depth | 512.9 to 517.9 ms | 473.5 to 614.4 ms | 510.1 to 552.3 ms |
| the VU early twins | 3514.2 to 3657.9 ms | 369.7 to 594.1 ms | 224.1 to 748.0 ms |
| the shadow rectangles | 126.4 to 131.9 ms | 103.5 to 157.7 ms | 52.3 to 113.8 ms |
| the start-up checks in all | 29397.6 to 31751.9 ms | 12179.0 to 18632.9 ms | 12099.0 to 17079.9 ms |

**Once per key** (`rd_check_record.h`). Those three self-tests run once per key, as the rate card
measures once per key. The verdict is written to `checks.txt` in the user folder (`ICO_CHECKS_FILE`,
beside `config.toml`; not in `logs`, which a player may empty between two starts and then paid for
every self-test again, issue 253), and a later start with the same key takes it in place of the test. The log
then says `rd: tail depth: on (self-test passed on 2026-12-12 22:55 under <version> (commit ...), not
rerun)`.

The key holds:
- the device as the rate card names it (the adapter, the driver and its version, the graphics API);
- the build (the version and its commit);
- the unit's own inputs (SCENE's size, the blend's form, the lean, premultiplied, native draw and
  menu lean units its frame draws through);
- a digest of the results of the start-up checks run before it in the same start.

A recorded failure is kept too: the unit stays off and is not tried again until the key changes.

The test runs again:
- where the key differs;
- where the run before ended badly (`ICO_RATECARD_SKIP`, the platform's own signal). The record
  is not taken, the line says why, and the new verdict is written;
- on a start after a lost device (`ICO_LOSS_ROW` above 0). The record is not taken, the line says
  why, and nothing is written (`rd__ckr_store`): the units the loss ladder turns off leave the
  record as it was;
- wherever the unit's tests' word is set (A/B, sabotage and held runs test the unit itself and
  write nothing).

The line that says a record was not taken: `rd: <unit>: its recorded self-test (passed|failed on
<date>) not taken: <why>; the test runs`, the why one of `the tests' word NAME=value asks for the
test`, the platform's words for the bad end, or `the loss ladder: ICO_LOSS_ROW N`. A test that
could not run ("not run") is not recorded. Without a record file (`ICO_CHECKS_FILE` not set, as
in the tests' tools) every test runs and nothing is written; a file that cannot be written is
said (`rd: <unit>: its self-test's record <file> could not be written`).

Each start says once what it did with the record (`rd__ckr_line`): `rd: start-up checks: the kept
results (<file>): found, 17 taken from it, 1 checks run: vu pm (kept for another driver, build or
size)`, or `no file there yet: the first start, or it was removed`.

The file is text, one line a verdict, the newest first: the unit, `passed` or `failed`, the date,
a detail the unit reads back (the entries that drew, the forms' verdicts, the guard's level) and
the key, tab-separated. The key reads `<device> | <version> | <inputs>, checks before <digest>`.
There is no setting and no config key. The recorded units and the tests' words that make each
run its test (`rd_check_record.c` `rd_ckr_units`, 18):

| unit | words |
|---|---|
| vu lean | `ICO_RD_VU_LEAN`, `ICO_RD_VU_LEAN_NODUAL` |
| vu pm | `ICO_RD_VU_PM` |
| shadow count | `ICO_RD_SHADOW_ONE`, `ICO_RD_SHADOW_SABOTAGE` |
| shadow volumes | `ICO_RD_VOLUME_FS` |
| reduce above 1x | `ICO_RD_REDUCE_HW` |
| soft | `ICO_RD_SOFT_HW` |
| flat | `ICO_RD_FLAT_HW` |
| mblur | `ICO_RD_MBLUR_SPEC` |
| a1x | `ICO_RD_A1X_HW` |
| mblur forms | `ICO_RD_MBLUR_DIRECT`, `ICO_RD_MBLUR_TWO`, `ICO_RD_MBLUR_ONE` |
| mblur gather | `ICO_RD_MBLUR_GATHER` |
| sprite straight | `ICO_RD_SPRITE_STRAIGHT` |
| reduce float | `ICO_RD_REDUCE_FLOAT` |
| menu lean | `ICO_RD_MENU_LEAN` |
| mblur axis | `ICO_RD_MBLUR_AXIS` |
| tail depth | `ICO_RD_TAIL_DEPTH`, `ICO_RD_L11_NODEPTH` |
| vu early | `ICO_RD_VU_EARLY` |
| shadow rects | `ICO_RD_SHADOW_RECTS` |

A word set to any value counts, 0 too.

Each unit keeps up to 8 keys (`RD_CKR_PER_UNIT`; the file 144 lines, all 18 units', `RD_CKR_LINES`; the straight
sprites keep one a test, four a blend form; the units
run again at a new SCENE size keep that size's beside the first). The depth alone (1.6 ms) and the
DATE area (2.7 ms) keep their test on every start: a record would save nothing measurable there.
A ninth key pushes out the unit's oldest line, but never one this run's start took or wrote
(`rd_ckr_put_held`): a player who tries many sizes loses the keys of an earlier size, not those the
next start asks for.

### The checks of a display change

A new resolution, aspect, preset or sample count asks again the checks whose verdict holds at one
SCENE size alone, and the first change above 1x the ones that waited for it. All of them run after
the change's pipelines, in the start's order, inside the change's progress screen, one step a check
(`rd__checks_display_run`), and before any frame is drawn at the new targets: no path is used on a
verdict of another size. Before, the ones of a new size ran as the targets were made, ahead of the
screen, on a still picture.

A preset, aspect or height change brings new settings and a new GS size together: the game's flip
calls `rd_reset_scene` with the settings still waiting. It takes them there (`applySettings`), so
the targets, the pipelines and the checks are made once, at the size that will be drawn. Leaving
them to `rd_begin_frame` ran every check twice, first at the new GS size under the old scale.
Leaving the checks alone to it is no way out: between the two the flip closes its frame
(`rd_end_frame`), which Frame rate Original replays there and then, at a size nothing was checked at.

The screen's last progress call closes it and never draws ([DISPLAY.md](DISPLAY.md#a-display-change)
has the rule). A check is named to `last-run.txt` when it is about to run (`rd__check_will_run`), not
when a kept result is taken. The disk confirms two writes a change that runs any: "the start-up
checks of a display change, from X on" before the first, and their end after the last. The names in
between are plain writes (`last_run_late_check`): the next start reads the name after a run that
ended inside a check, and a process that crashed or hung leaves its plain writes with the system.
Only a machine that went down whole can lose them, and then the confirmed words still say a change's
checks were running. After a lost device the name stays until a renderer is made again.
A confirmed write for each cost 10 to 20 ms a check on a hard disk.
On a run without a start-up set whose rest is made in the background, that list is made again after
the verdicts (`rd__pipelines_background_again`), so it has the pipelines they reach.

Within a run each such verdict is kept in memory (`rd_check_kept.h`) under the check, the targets'
sizes and scales, the settings its drawing reads, and the verdicts in force of the checks before it
(`rd__checks_digest`). A change back to a size already checked takes them; the pipelines are made
already, so it needs no work and shows no screen. The digest holds verdicts, not the history of runs: with the
history in it 1x, 2x, 1x asked everything three times. Nothing kept this way outlives the renderer:
a start, a renderer switch or another device begins with none, and what `checks.txt` hands to the
next start has the driver and the build in its key. The blend's, the fog's and the shadow count's
own self-tests are kept the same way, and so is the word of a check that found nothing to do ("not
run: the fog's depth path is local"). 512 results are held, so a session through many sizes keeps
its first ones. The lines `checks.txt` gets are held back and written once a change.

The second-source guard's level (below) counts for the checks it can change alone. A check that drew
no pass without a depth that blends by the second source (`RhiStats.dualNoDepthPasses`) has the same
verdict at every level, and is kept, and written to `checks.txt`, as such. Any other's verdict is
kept under the level in force when it ended, since the check itself may have raised it; the flat
check's line that a raise writes meanwhile is no result of the check that raised. Without this
the motion blur's check (judged at level 1) and the soft fold's (which raised it to 4) ran again at
the first way back to the start's size on the Adreno 640's OpenGL ES.

A change of DISPLAY's size or scale alone (its rows) asks for the five checks that draw at it (the
table below), which run once there and are kept; any other change that leaves SCENE's size (the texture
filter) asks for none: the verdicts in force stay. Whether such a verdict is also kept for the new state, so that coming back to
it from another size does not run the check, is asked of each check by what its frame looks at
(`rd_check_state.h` `rd__cs_carries`; the table with its reasons is in `rd_check_state.c`):

| check | its verdict depends on |
|---|---|
| every one | SCENE's size, scale and left edge, the disc's shadow step, the two-pass blend, the destination read's form, the fog's local read, the verdicts of the checks before it |
| reduce, mblur, mblur forms, mblur gather, mblur axis | and DISPLAY's size and scale (a case from or at DISPLAY's own size) |
| aa0 pairs, aa0 quads | and AA0's |
| fog fill, fog straight, fog ztest | and the preset, the fog's depth path, and whether MSAA is held off |
| fog | and the preset, the scene's samples, the path, MSAA held off |
| the shadow count under MSAA | and the samples, MSAA held off, WORK2's size and scale |
| blend, shadow count, paste, soft fold, const, mask, count straight, tail depth, glow box, volume bounds, volume pairs | nothing more |
| a check without a row | everything |

The preset is in the fog's rows because a fog on SCENE above 1x has the store plan ask whether the
crack fill reads its depth again (`rd__crack_fill_may`). The others draw sprites, shadow strips and
clears, no VU geometry and no fog. The texture filter is in no row but the last: their textures have
one level, or are drawn nearest. A verdict that depends
on a part that differs is not kept for the new state: its check runs when that state comes back, and
the change is expected to take its time. A verdict judged in the new state earlier in the run stays
its own; the one brought along never replaces it, nor a line of `checks.txt`. One line says it:
`display change: N kept results stand for this state too, which differs in the fog's depth path 0
-> 1; to run again when it comes back: fog fill, fog straight`.

States are compared exactly, a scale to its last bit: a unit's step or window can turn over between
any two (the glow's rows go from 16 texels to 24 at one). A state that is new at a size already used
is named with every digit (`display change: a state new to this run at a size it used; from the nearest
one: SCENE's scale 2.8125 x 2.41071 -> ...`), so a check that runs again there has its reason in the
log. `checks.txt`'s keys hold the sizes in texels alone.

The scale is therefore worked out in one rounding whichever thread asks. The host's thread makes the
renderer at the start and rounds to nearest; the game's thread applies every change after it and
rounds toward zero ([MATH.md](MATH.md)): 1080 rows over 448 lines are 2.41071439 in the one and
2.41071415 in the other, so the start's verdicts were for a scale play did not have, and the first
return to the window's size ran its checks once more. `rd__apply_display` (`rd_present.c`),
`rd__target_scale_of` and the reading of `ICO_RD_SCENE_SCALE` (`rd_core.c`) take the game's rounding
and give the caller's back (`port/platform/fpenv_scope.h`), and so does the start's frame width
(`window_host.c` `window_start_frame`). A new value that both threads derive belongs under it too
(`rd_play_scale`, `rd_display_checks_play`).

The texels a target has for its GS pixels come from the scale in one function, `rd__texels`
(`rd_core.c`), in the same rounding: the texture (`rd__target_scale_of`), the draws' mapping to it
(`rd_replay.c` `rd__frame_group_ex`), the layer before the upscaler (`rd_layer.c`), the soft fold's
check and the log's sizes. Half of an odd height is a tie, so it matters there: with Full-height
picture Off in a window 1437x811 DISPLAY has 224 x 1.81 = 405.5 rows,
rounded to 405 for both. Two counts apart (405 and 406) put DISPLAY's draws up to a row off its
texture, so the picture at such a height is only right, and the same after the start and after a
change of size, with one. The same holds at full rows where the scale was halved (MSAA's budget on a
tile-based GPU, or too little memory) and the height is odd; at every other size either rounding
gives the same count. A target whose draws are mapped for another size is logged once (`frame map: a
target of ... texels has its draws mapped for ...`), which no run should show.

A change names what it ran, with the reason where a kept result was not taken, and each one's time:
`display change: the checks that ran: const 45.1 ms, ...; 9 taken from kept results, 3 with nothing
to run`. A change back to a size already checked runs none and writes no such line.

One line a change, written once its first picture was drawn (`rd_change_line.c`): the sizes, the
whole time, the targets' share, the pipelines made, the checks run and kept with the longest named,
and the time to the picture.

**The other slow self-tests.** The other units on in a release whose self-tests took over 300 ms
on the phone's run (the start-up checks' times line, its own ms each) take the same record, the
same key rules and the same reruns, with the log lines in the same form (`rd: mblur: on (self-test
passed on <date> under <version>, not rerun)`, `rd: vu lean: ...: off for the run (self-test failed
on ..., not rerun)`, the straight sprites' one a test: `rd: sprite straight: the fold entries: on
(self-test passed on ...)`). What each verdict depends on, and so what its key holds besides the
device, the build and the checks before it:

| self-test | phone's run | its key's own inputs | a taken pass leaves |
|---|---:|---|---|
| vu lean | 516.4 ms | SCENE's size and scale, the blend's form, and the units its frame draws through whose checks are bracketed (outside the digest): the VU pre-pass and its record, the zero-area cull, the discard-free twins, the fast pixel build, the one-pass blend, the destination read's form, depth first, the native draw | its modules made, the entries that drew (and a release candidate's two-pass arm's) from the record's detail |
| vu pm | 344.0 ms | as the lean entries' | its modules made, the entries that drew |
| shadow count | 621.4 ms | SCENE's sizes, the disc's step, whether `[dev] shadow_one` keeps the one draw | the stencil read kept (gathers or loads); a recorded failure turns the one draw off as a failed test does |
| shadow volumes | 358.5 ms | SCENE's sizes, the disc's step, the count's resolve in force (the shadow count's verdict) | passed |
| flat | 366.2 ms | the blend's form (fixed cases) | passed |
| mblur | 384.1 ms | SCENE's and DISPLAY's sizes (its own-size case), the blend's form | passed |
| mblur forms | 749.2 ms | as the motion blur's, and the arms drawn (the forms asked for in a release) | each form's verdict from the record's detail |
| mblur gather | 384.0 ms | as the motion blur's | passed |
| sprite straight | 923.7 ms | the test's entries, the blend's form (fixed cases) | its modules made |
| menu lean | 551.4 ms | the blend's form (fixed cases) | its modules made |
| mblur axis | 553.3 ms | as the motion blur's (SCENE's scale decides which cases its CPU proves) | its module and table texture made |

None of these verdicts changes with a setting the player can switch in play: MSAA is held off
inside each test that draws SCENE, and a preset or resolution change reaches them as a new SCENE
size, which is in the key of every test that draws at SCENE's size. The motion blur's four units
and the shadow count run again at a new SCENE size within a run, as before, under that size's key.
Every one of them guards against a driver's mistake, so the driver's version is in the key: on
Vulkan through the device words the rate card uses ("Adreno (TM) 640 (Qualcomm Technologies Inc.
Adreno Vulkan Driver 512.490.0, Vulkan)"). Those words carry no version on OpenGL ES and Direct3D
11 ("driver ?"), so the record's key adds the driver's own words there (OpenGL's renderer and
`GL_VERSION`, Direct3D 11's driver version) and a driver update tests again. The checks whose
verdicts later checks read keep working: a taken verdict returns what the test returned, so the
digest of the checks before each later unit is the same as after a test.

Left without a record:
- vu lean two-way (1017.9 ms): a release candidate's diagnosis (or its test word's); it runs in no
  release and keeps no verdict.
- native draw (493.5 ms): its run also decides the shared vertices, the position-only stream and
  the one-pass blend's native pairs, and gives its verdict to the attempts' ledger; a record would
  have to stand for all four.

On the phone's run (`ico-pc.log` of the release candidate with the six units on) the eleven newly
recorded self-tests took 5752.2 ms of the start's checks and 1083.7 ms more at the second SCENE
size (the motion blur's four and the shadow count again); with the first three (1128.5 ms, and the
last step's 918.9 ms at the second size) the recorded tests took 8883.3 ms of that start. A taken
pass of the VU entries, the straight sprites, the menu's entries and the motion blur's inside still
makes their modules, so that sum is not what a later start saves; what a later start costs is not
measured on the phone. Measured on lavapipe (`rd_check_record_runs`, 640x448, the twelve units
asked in a release build): those tests took 6970.1 ms on the start that wrote the record and 6.8 ms
on the start that took it. The motion blur's gathers and its inside by a table are asked in a
release candidate alone.

**The CPU renderer's start (issue 243).** On a Chromebook drawing with Mesa's software renderer
(llvmpipe on two Celeron N4500 cores) the start-up checks took 71.7 to 140.9 s, the
phone-sized cases (3040x1440, 2366x1080, 2x) most of it. Four more units with fixed cases keep
their verdict the same way: the reduction above 1x (`rd_reduce_hw.c`, 2249.3 ms in that log), the
softening's composite (`rd_soft_hw.c`, 2214.4 ms), the screen draws above 1x (`rd_a1x_hw.c`,
765.9 ms) and the reduction's float bodies (`rd_reduce_float.c`, 1400.4 ms): 6630.0 ms of that
start's checks, each a test whose cases do not depend on SCENE, so the key's own input is the
blend's form alone, as the flat draws'. A taken pass leaves the unit on as a passed test does
(their modules and pipelines are made before their turn, at the renderer's start); a recorded
failure keeps it off. Measured here on lavapipe held to the Chromebook's shape (two threads,
128-bit vectors, two cores, an i7-7700 host, the title frame at a 960x720 window): a second start's
checks took 4384.1 ms with the four verdicts taken and 6598.5 ms without, and the main gate frame's picture
was the same bytes. Left without a record
for now: the softening's forms (`rd_a1x_form.c`: five verdicts and an OpenGL ES retry with rebuilt
modules), the column over its rows (`rd_aa0_rows.c`), the straight-line effects entries
(`rd_fx_straight.c`, `rd_glow_straight.c`, `rd_post_lean.c`: their modules made inside the test)
and the VU pre-pass's own test.

**Untried.** None of the five has run on a Mali, an Adreno 710 or 740, or a PowerVR phone. Every
log with them on comes from the Pixel 4 XL. The Mali gate (`rd_release_mali_gate`) turns all five
off in its base arm.

## The lamps' shadow strips and list 0's layers, by object

Host work on the three lamps bench frames (worst-1-1151, at-1-952, at-1-1196), lavapipe in the
phone's setting of "The traffic ledger" above (Enhanced 3040x1440, full height, full pixel,
anisotropic filter, the phone-matched fakes), each picture the third replay (`--repeat 3`); an A/B
compares two runs with the same arguments (the first replay and the third of one frame differ at
up to 3 levels, so a picture is never compared across replay counts). A level difference is the
largest of R, G and B at a pixel.

**The first strip names an object.** A strip's key is Shadow.c's `RD_KEY(object, 0, 0)`: the
caster's object record (`Sub15C`) shifted up by 16 bits. On at-1-952 the first strip's key is the
key of a list 2 mesh draw named `komorebi` ("light through the leaves"): its one texture has alpha
0 at every texel, drawn under ATE GREATER 0x60 with the blend Cs As + Cd (1 - As), so it changes
no colour and no depth; it is there for its shadow, and it does write SCENE's alpha
([below](#the-lamps-exact-cuts-looked-for-and-the-opengl-es-gap)). On the two other frames the first strip's object has no mesh
draw, and its record sits between `bright_line02`'s and `horse_mud`'s, 0xCE0 bytes from each, the
records the stage animation lays out in the stage-animation object table's order (the ELF's
`stage-anim` and `stage-anim-model` tables, `port/data/gen/*/table_desc.c`): the opening's camera
cuts (`d1_c1_cam.bga` and its siblings) place fog1, fogs, bright_line02, komorebi, horse_mud and
step_grass1_base in that order. Model 1506 (`model-path`) is `st26a/model/komorebi.p2o` with the
shadow model `st26a/model/komorebi_sd.p2s`: the first strip is the forest canopy's dappled shade.
Its prisms (75, 95 and 74 caster triangles on the three frames) reach far past the view on every
side (corners from x -1521 to 4563 across the 3042 texels of SCENE, y -720 to 2160 across 1440) and
their corners' depth reaches 0.079, 0.022 and 0.113 against the nearest scene depth of 0.016,
0.0095 and 0.028 (larger is nearer): the canopy hangs in front of every surface and its prisms run
down through the whole view.

**Where its shadow lands** (`--nop 3:15`, the strip's command, against the baseline):

| frame | volumes' passing samples | pixels that change | largest level | over 8 levels | where |
|---|---|---:|---:|---:|---|
| worst-1-1151 | 88.60 M to 66.78 M | 655,738 (15.0 %) | 57 | 148,552 | the near horses' legs at the left and the right, the trunk and ground between them, patches of the grass bank; every changed pixel brighter |
| at-1-952 | 46.22 M to 8.30 M | 838,911 (19.2 %) | 103 | 501,903 | the near horse, the boy and the priest, leaves at the right |
| at-1-1196 | 70.89 M to 49.60 M | 1,046,702 (23.9 %) | 103 | 300,162 | dapples over the horses and riders in the middle and the right, the ground at the lower left |

It changes the picture on all three frames, clearly: it stays.

**Where its samples go.** A CPU rasterizer of the GPU's rules (8 subpixel bits, top-left ties,
GEQUAL against the volumes' depth read back after lists 0 to 2; its per-strip passing totals within
0.2 % of the device's) counted each strip's passing samples by the texel's count:

| frame | strip 0's passing samples | at texels its own count leaves 0 | at texels shadowed or not the same without it | texels its count leaves non-zero (alone) |
|---|---:|---:|---:|---:|
| worst-1-1151 | 21.79 M | 80.0 % | 91.6 % | 1,353,119 (704,069) |
| at-1-952 | 37.89 M | 88.1 % | 89.2 % | 1,054,254 (916,215) |
| at-1-1196 | 21.38 M | 74.6 % | 88.2 % | 1,715,110 (1,038,348) |

1.3, 3.6 and 13.6 % of its samples lie over the depth's clear (the sky), where its count always
ends 0; the rest of the cancelling samples are the canopy prisms' front and back faces both in
front of the surface they cross (+1 and -1 at the same texel), the class "The shadow
volumes, accounted" (RENDER_PERF_3) found at 90 to 98 % of the volumes' samples, whose exact cuts
need the scene's depth per texel before the volumes ("Shadow volumes wholly in front or behind,
counted"; "The shadow prisms that hold no scene point", whose measure on the device failed its
self-test). No caster outside the view, under the floor or behind the eye: Shadow.c keeps the
canopy's prisms because they cross the view, and their shade is the picture above.

**The other strips, briefly.** The same two measures for each strip (`--nop` on its command; the
casters named from their keys and the frame's mesh draws as above: the priest is `sinkan_a`, the
horses `uma`, the boy `boymodel` with his horns `bmd-tuno`):

| frame | strip | caster | its passing samples | at texels its count leaves 0 | at texels shadowed or not the same without it | pixels that change | largest level | over 8 levels |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| worst-1-1151 | 1 | priest | 11.67 M | 84.2 % | 92.8 % | 113,762 | 69 | 54,029 |
| worst-1-1151 | 2 | horse | 32.98 M | 70.5 % | 94.2 % | 183,075 | 48 | 38,972 |
| worst-1-1151 | 3 | horse | 18.45 M | 71.0 % | 86.4 % | 359,988 | 103 | 116,024 |
| worst-1-1151 | 4 | horse | 3.67 M | 79.5 % | 79.5 % | 103,809 | 103 | 53,019 |
| at-1-952 | 1 | boy | 2.23 M | 93.8 % | 100.0 % | 1,351 | 13 | 8 |
| at-1-952 | 2 | boy's horns | 1.45 M | 99.3 % | 100.0 % | 1,023 | 37 | 172 |
| at-1-952 | 3 | priest | 1.49 M | 90.7 % | 100.0 % | 2,135 | 16 | 186 |
| at-1-952 | 4 | horse | 3.13 M | 96.2 % | 98.4 % | 19,377 | 67 | 6,168 |
| at-1-952 | 5 | horse | 164 samples | 99.4 % | 99.4 % | 0 | 0 | 0 |
| at-1-1196 | 1 | priest | 16.76 M | 83.1 % | 100.0 % | 45 | 2 | 0 |
| at-1-1196 | 2 | horse | 23.89 M | 70.5 % | 93.8 % | 54,949 | 72 | 10,878 |
| at-1-1196 | 3 | horse | 4.22 M | 85.7 % | 99.1 % | 5,995 | 11 | 54 |
| at-1-1196 | 4 | horse | 4.73 M | 88.4 % | 90.1 % | 101,083 | 101 | 32,276 |

Every strip but one changes pixels when dropped. The one that does not (at-1-952's last horse)
passes 164 samples, too few to matter. at-1-1196's priest is the costly near miss: 16.76 M passing
samples for 45 pixels at up to 2 levels, its shade almost wholly inside the others' (texels its
count leaves non-zero are shadowed anyway by another strip). A pixel is "shadowed" by the union of
all the strips' counts, so whether a strip adds anything depends on the other strips' counts at the
same texel: there is no rule on one strip's own geometry that drops it byte-identically, and none
was built.

**The blended second passes at a strict test: not exact.** The alpha-test split's second pass keeps
exactly the fragments its first pass rejected (`rd_pipeline.c`'s fail pass, the alpha test's split
2: `vu_np_lean_b_ps` "the failing ones kept"), so a strict GREATER in place of GEQUAL changes only
second-pass fragments at exactly the stored depth: the first pass's own kept texels (discarded by
the second pass's shader either way, the work it would save) and alpha-failing fragments over a
surface written earlier at the same depth (a coplanar or crossing surface of the same draw or of
one before it), which GEQUAL blends today and GREATER would drop. Whether such a sample exists
depends on the depth buffer itself, so no rule a renderer evaluates per picture makes it exact;
nothing was built.

**The command on each layers line.** `rd_replay_tool --layers` ends each draw's line with
`, command L:I`, the list and index of the command that drew it as `--list` numbers them
(`port/render/tools/rd_layers_tag.h`: the walk's ordinal recorded with the draw; `L:end` for a draw recorded
after the list's last command, `-` outside the lists). With the VU draw merge on, a merged run is
drawn when the walk reaches the command after it and carries that command; under
`ICO_RD_VU_MERGE=0` every draw carries its own.

**Lists 0 to 2's layers by object.** Each frame replayed once more with the VU draw merge and the
port-side culler off (`ICO_RD_VU_MERGE=0 ICO_RD_CULL=0`, the picture byte-identical to the
baseline on all three), so every list 0 to 2 command makes one draw, or two for an alpha-test split
(an a pass then a b pass of the same index count). Walking `--layers` beside `--list` in order
gives one draw group a command on every list of the three frames (45, 13 and 53 commands on worst-1-1151, 54, 22 and 51 on at-1-952),
every pair under a split command; the join is by sequence and index count, not by the command
column above, which these runs predate. Passing samples by mesh name (the `--list` mesh of the
command; `st26a_near` is the stage's near geometry, `uma_model` the horses), with each row's share
of all the passing samples of that list and pass (nd: native exact, s: no alpha test, a and b: the
split's two passes):

| mesh | list | pass | worst-1-1151 | at-1-952 | at-1-1196 |
|---|---:|---|---:|---:|---:|
| st26a_near | 2 | b | 3.56 M (78 %) | 8.79 M (100 %) | 3.73 M (51 %) |
| st26a_near | 0 | nd | 3.13 M (51 %) | 3.75 M (86 %) | 1.56 M (34 %) |
| st26a_near | 0 | s | 3.79 M (100 %) | 0.76 M (100 %) | 1.97 M (100 %) |
| st26a_near | 2 | a | 1.08 M (97 %) | 3.63 M (100 %) | 1.16 M (89 %) |
| uma_model | 0 | a | 1.68 M (100 %) | 1.50 M (83 %) | 3.00 M (100 %) |
| uma_model | 0 | nd | 2.88 M (47 %) | none | 2.79 M (62 %) |
| uma_model | 0 | b | 1.03 M (100 %) | 1.00 M (81 %) | 1.93 M (100 %) |
| uma_model | 1 | b | 1.59 M (99 %) | 0.36 M (63 %) | 2.36 M (96 %) |
| uma_model | 1 | a | 0.75 M (98 %) | 0.15 M (41 %) | 0.90 M (91 %) |
| horse_mud | 2 | b | 1.03 M (22 %) | none | 3.61 M (49 %) |
| sky_bg | 2 | s | 0.35 M (100 %) | 1.65 M (88 %) | 0.81 M (100 %) |
| komorebi | 2 | s | none | 0.21 M (12 %) | none |
| the priests and the boy (every mesh of theirs), every pass | 0 to 2 | | 0.19 M | 1.54 M | 0.36 M |

Passing samples a pass in all: list 0 nd 6.16, 4.34 and 4.52 M; s 3.79, 0.76 and 1.97 M; a 1.68,
1.81 and 3.00 M; b 1.03, 1.24 and 1.93 M; list 1 a 0.76, 0.37 and 0.98 M, b 1.61, 0.56 and 2.46 M;
list 2 a 1.12, 3.63 and 1.30 M, b 4.59, 8.81 and 7.34 M, s 0.35, 1.87 and 0.81 M. The largest
single contributor on every frame is the near stage geometry's split second pass in list 2 (the
foliage and grass cards' alpha-failing texels blended over what is behind), then the same mesh's
list 0 passes and the horses' split passes in lists 0 and 1. A strict test on those second passes
is not exact (above). The `komorebi` mesh of at-1-952 (list 2, every texel alpha 0, AFAIL FB_ONLY
with no depth write, blend `(Cs - Cd) As + Cd`, 0.21 M passing samples, 1.5 % of list 2 there)
looked like an exact prospect and is not one: it leaves colour and depth as they were and writes
alpha 0 into SCENE, which list 3 reads
([below](#the-lamps-exact-cuts-looked-for-and-the-opengl-es-gap)).

## The lamps: exact cuts looked for, and the OpenGL ES gap

A second pass over the lamps pictures for cuts that leave every byte as it was, on the same
captured frames (three of the kind `lamps-volume`: worst-1-1151, at-1-952, at-1-1196; one of the
kind `lamps`: lamps-438), replayed on lavapipe at the Pixel 4 XL's setting. No unit came of it:
each candidate below fails its proof or has no draw that qualifies. What was built is one bench
row for OpenGL ES (the last part).

**The all-alpha-0 draw is not droppable.** at-1-952 with `komorebi`'s list 2 draw knocked out
gives the same final picture, byte for byte. SCENE taken straight after list 2, with the draw and
without it, has the same R, G and B at every pixel and a different alpha at 17,544 of 365,568
pixels (816x448): 16,108 go from 128 to 0. The draw's alpha test fails everywhere, AFAIL FB_ONLY
keeps the colour write, and its mask has A: As is 0, so RGB is kept by the blend and A becomes 0.
List 3's three shadow composites test that alpha's top bit (DATE), and the draws of lists 0 to 2
write As up to 0x80 without FBA, so the draw clears the bit the shadow reads. That the final
picture was equal on one frame proves nothing for another; a cut needs SCENE's alpha dead after
the draw, and with list 3's composites it never is (0 draws qualify on the four frames). No depth
and no stencil are written. The alpha plan (`rd_alpha_plan.c`) already draws it as an alpha-only
write with the blend off where the device has dynamic blend state, and already drops a pass whose
mask is empty and which writes no depth; the lamps frames have none of the second kind.

**List 2's blended second passes do work that cannot be folded.** Passing samples of the
alpha-test split's two passes in list 2 (a: the texels that pass, with depth; b: the texels that
fail, blended, alpha written, no depth):

| frame | pairs | a | b | pairs whose a passes nothing |
|---|---|---|---|---|
| lamps-438 | 40 | 2.04 M | 8.59 M | 9 |
| at-1-952 | 41 | 3.63 M | 8.81 M | 13 |
| worst-1-1151 | 37 | 1.12 M | 4.59 M | 18 |
| at-1-1196 | 32 | 1.30 M | 7.34 M | 19 |

Pass b is the foliage and grass cards' soft edges and their see-through texels, blended over what
is behind. A see-through texel at As 0 still writes alpha (the case above). The two passes cannot
become one: in the two-pass form every a fragment of the draw has written its depth before any b
fragment is tested, and one pass in triangle order differs wherever two triangles of one draw
overlap. Both back ends already blend each pass once by dual-source blending, so neither pays a
pass for the blend; the two passes are the alpha test's. A pair whose a pass passes nothing costs
its vertices only. OpenGL ES misses no unit here.

**Lists 4 to 6 without the fog: nothing hidden, nothing that adds zero.** lamps-438 has 28 sheet
draws, 20.54 M passing samples (4.69 layers of the picture): 21 `fog1` sheets (12.87 M), the
`fogs` mesh (6.24 M), 3 `bright_line02` (1.29 M), `cloud` (0.15 M); one `fog1` sheet and three
particle commands pass nothing. All add (Cs FIX + Cd, FIX 21 to 79), pass the alpha test
everywhere and leave depth alone. `fog1`'s texture is 64x64 with three GS levels; 59.1 % of level
0 is black, as a border around the blob, and no triangle lies wholly in it, so no draw or
triangle adds zero. The sheet add unit and the zero cut leave textures with GS levels alone, and
a sheet's largest addition is 1 to 2 levels, so only a change to the picture is left there. The
volume frames have 4 to 6 such draws (4.76 to 6.29 M), none passing nothing.

**No texture is one colour.** Of the textures of six frames (44, 52, 37 and 34 on the four above,
54 and 65 on a second `lamps-volume` and a `dark` frame) none has one RGBA value at every texel;
1 to 3 a frame have one RGB with varying alpha, 9 to 26 one alpha with varying RGB, which the
alpha plan's ranges already use. A constant-texel path would take 0 draws.

**Why OpenGL ES is slower here.** The phone's two bench runs of one build, one on each back end
(median picture ms, OpenGL ES against Vulkan): `lamps` 57.82 against 52.87, `lamps-volume` 47.06
against 41.78, `dark` 58.87 against 54.44, `hall45` 42.34 against 33.02, `room3` 49.00 against
41.10. The rows that take the same work out on both say where the gap sits on `lamps` (Vulkan,
then OpenGL ES): the fog alone not drawn -4.32 and -7.68 ms; list 11 not drawn -1.68 and -5.39;
the fog's table sprite not drawn with the crack fill kept -0.47 and -2.45; list 11's dead last
sprites drawn +0.15 and +2.19. The fog and list 11 cost 7 ms more there, and they are the passes
whose untextured sprites the flat entry takes (`rd_flat_hw.c`: the fog's offset sprite, list 11's
dims, fades and bars). In those runs the entry was off on OpenGL ES: every start's log on that
back end had `flat: off` with its self-test failed at the first texel, list 11's pass without the
depth check refused, and the soft fold's check failed (28 of 28 logs; Vulkan passed all in 38 of
38). With the guard below the three pass there and the entry draws. The
failure is the one of [the lean entries on OpenGL ES](#the-lean-entries-on-opengl-and-opengl-es):
the self-test's reference draw by `sprite_ps` blends with the second source read as the first
output, the entry's own draw gives the GS's arithmetic. On Vulkan the same condition is a row,
"untextured sprites (the fog's offset, the pause dim) by sprite_ps (not their own entry)": +5.01
ms on `lamps` there, against a gap of 4.95 ms. That is a match in size, not a proof: OpenGL ES
also runs without the VU pre-pass (slower with it there) and reads the fog's depth by framebuffer
fetch.

**The row built: the entry over its refused self-test.** "v125: untextured sprites by
sprite_flat_ps where its self-test refused it (exact)" (`rd_try_rows.h`
`RD_TR_V125_FLAT_REFUSED`; `rd_flat_hw.c` `rd__flat_hw_refused`) is offered where list 4 or 11
has a draw and the flat entry's self-test ran and failed by its bytes. In force, the entry draws
every untextured screen draw its gate takes; outside the row nothing changes and the entry stays
refused. It is an exact row, so the bench's picture check holds the game's own draws by the entry
against the baseline's by `sprite_ps`: the check answers whether the refusal is the self-test's
reference alone (pictures equal: the game's `sprite_ps` draws are sound and the entry is too) or
the game's draws too (pictures differ), and the row's time is the entry's price on that back end.
The row is offered only while the self-test stands refused: where the probe and the guard below
find the device's first-pass fault and a remedy for it, the self-test passes, the entry draws, and
the row to read is the ordinary "untextured sprites (the fog's offset, the pause dim) by sprite_ps
(not their own entry)". The check can tell the two
apart: on llvmpipe's OpenGL ES with the tests' fake of that fault on every `sprite_ps` draw
(`ICO_GL_FAKE_DUAL_LOST=sprite_ps`) the self-test fails with the phone's bytes (32252B4C for
7B5A694C) and the row's SCENE differs from the baseline's at 378,105 of 379,904 pixels on a play
fixture, so a fault that reached the game's draws would show. Test `rd_flat_hw_row`: the
self-test refused by the tests' sabotage on lavapipe, the row drawing every untextured draw by
the entry, every target byte for byte against the entry off.

**What the three refusals have in common.** Each failing arm is `sprite_ps` drawing an untextured
sprite through a blend that reads the second source, and each reads the first output there:

- The flat entry: bands 0 to 2 (LERP As, LERP As with PABE, LERP FIX with FBA) differ at 623,200,
  626,240 and 626,221 texels of the 3040x1440 case; the bands that read no second source are the
  same. Band 0's first texel: the destination 7B5A69C6, `sprite_ps` 7B5A694C (the colour kept, As
  written), `sprite_flat_ps` 32252B4C, which is black at As 76 over that destination within the
  blender's rounding. The entry is right and its reference is wrong.
- List 11's pass without the depth: both arms are `sprite_ps`; the dim over the whole target is
  605E4F4C with a depth attached (right) and ECE6C24C without one (the destination kept). The
  refusal keeps a wrong picture out of play: with it list 11 draws with the depth attached.
- The softening's fold: 70 % of the channels apart, the fold darker by 6.9 levels in the mean
  (233 against 58 at one texel). The line does not say which arm is right.

What it is not, by the same logs: the GL blend state (read back at each such form's first draw:
enabled, the SRC1 factors, the mask 0xF, as set); the outputs' declaration (both modules end in
the same two assignments, and the driver lists location 0 index 0 and index 1 for `sprite_ps`);
precision (highp in both); a new program pipeline (the reference arm's had drawn that blend
form before: the audit writes no new line for it, and the blend self-test's tint through
`sprite_ps` was right earlier in the same start). Other entries' self-tests pass against
`sprite_ps` in passes without a depth (the straight-line sprite entries, the composites), and
the tail depth's own check passes its three arms, the dim without a depth among them. So neither
"a pass without a depth" nor "a pipeline's first draw with the second source" alone explains it.
It is the driver's; the probe below found the condition.

**The probe.** Where the flat self-test runs and fails by its bytes it draws the failed case
four more ways and logs each, then its verdict (`rd_flat_hw.c` `fhProbe`; never under the tests'
sabotage, never where a kept verdict stands):

```
rd: flat: self-test probe, the twins' arm drawn first: bands 0 to 2 apart at A, B and C texels, the first texel apart T; band 0's first: sprite_ps X, the twin Y
rd: flat: self-test probe, every band with a depth attached: the two arms the same at every texel
rd: flat: self-test probe, each arm drawn twice, the second read: ...
rd: flat: self-test probe, after a list of its own not waited for: ...
rd: flat: self-test probe: the first pass's fault (it moved with the arm drawn first, and each arm drawn twice is the same): the device's, both entries' alike
rd: flat: self-test probe: not the first pass's fault alone: the entry stays refused
```

The first says whether the fault stays with `sprite_ps` or with the arm drawn first; the second
whether a depth attachment (play's list 11) removes it; the third whether it is a first drawing's
alone; the fourth whether a wait before the list is part of it (the self-test's list drawn
straight after another list that was submitted and not waited for). The verdict is "the first
pass's fault" where, with the twins' arm first, the same three bands are apart at the same counts
with band 0's two values changed places, and each arm drawn twice is the same at every texel;
only then is the guard below asked for. Any other outcome leaves the entry refused, as a fault
that follows one module does. The OpenGL ES audit's line for a blend that reads the second
source names the fragment module and whether the pipeline's pass has a depth, for the first 96
forms of a run (`state audit: a dual-source blend's first draw ...`). The probe runs where the
test runs: a build's first start on OpenGL ES, since the verdict is recorded
([once per key](#the-five-exact-units-on-in-a-release)) and later starts take it. Test
`rd_flat_hw_gles_probe` (llvmpipe's OpenGL ES with the second source lost in every `sprite_ps`
draw: the four lines, each apart, and the entry refused).

**The trigger, from the phone's probe.** With the twins' arm drawn first the same three bands
were apart at the same counts and the two arms' values had changed places (`sprite_ps` 32252B4C,
the twin 7B5A694C); with a depth attached to every band's pass the arms were the same; with each
arm drawn twice and the second read they were the same; with the self-test's list drawn after a
list of its own that was not waited for they were apart as in the plain run (`sprite_ps`
7B5A694C, the twin 32252B4C). So the fault is not `sprite_ps`'s, not a pipeline's and not a
wait's: it is a command list's first render pass where that pass has no depth attachment. In it
a blend that reads the second source reads the first output instead, whichever module draws; the
same pass with a depth is right, and in the flat self-test's three sizes and list 11's check a
later pass of the same list is right too. The three refused checks each drew one arm in such a
pass: the flat self-test its first arm; list 11's check its arm without the depth (each arm has
a list of its own; the arm with the depth is not such a pass); the fold's check its reference's
first composite. The checks that passed drew both arms in such a pass, each in a list of its
own, alike. llvmpipe's OpenGL ES with that rule faked (`ICO_GL_FAKE_FIRST_PASS_DUAL=1`: the SRC1
factors set as their SRC twins in such a pass) gives the phone's lines: the flat bands' counts,
the fourth arm apart, list 11's ECE6C24C for 605E4F4C, the fold's largest difference of 201 and
its mean of -6.9 levels.

One result the rule does not cover: the fold's check, run again with each list's passes made
twice, held its gate at SCENE's own size (3060 x 1440) and not at the two smaller cases (1521 x
720: the mean -3.35 levels, about half the first run's). Those second passes are not a list's
first, so on that driver a pass without a depth can blend by the first output later in a list
too; what decides it there is not known. With a scratch depth on every such pass the fold's
check passed on the phone at all three cases (150991 of 24561360 channels apart, the largest by
2), so that failure was the same fault.

**Play.** Second-source blends are the game's draw keys' (`rd_pipeline.c`'s GS blend keys;
`rd_sheet_half.c`), and the present's pass draws with them too: the overlay's prims and the
deferred text are drawn in step 2's pass on the window's image (`rd_present.c`), which has no
depth and is the first pass of the present's own list. The guard's lines on the phone named the
passes it met in play: the window's image (pass 1 of its list), SCENE (a later pass of the
scene's list: the last step's draws without its dead depth, `rd_tail_depth.c`), WORK2 and the
snap's target. So the present's pass is exactly the case the probe found, in every build that
drew the overlay or the deferred text by OpenGL ES on that phone; wrong, a draw there blends by
its own colour in place of its coverage or its alpha (a black dim or outline leaves the picture
as it was; the flat band's 7B5A694C for 32252B4C). No picture of it from a released build was
taken; the rc bench's row without the guard has its picture checked against the guarded one.

**The guard.** `rhi_guard_dual_no_depth(level)` (`rhi.h`; the OpenGL backend's alone,
`gl_cmd.c`). The remedies, cheapest first:

| level | what the back end does |
|---|---|
| 1 | before a list's first pass, where that pass has no depth, a 16 x 16 framebuffer of its own is cleared and invalidated, so the real pass is not the list's first |
| 2 | a list's first pass without a depth takes a scratch depth (`GL_DEPTH_COMPONENT16`) at its start: not cleared, invalidated at the start and the end, so nothing of it is loaded or stored |
| 3 | every pass without a depth that blends by the second source takes that depth: at the first such draw of the first pass on a colour target, at the start of that target's later passes |
| 4 | level 3 with a D32F depth cleared at its attachment |

The draws' pipelines have no depth format, so nothing tests or writes the scratch depth at any
level. The first form of the guard attached a cleared D32F depth at the first second-source
draw of every such pass, which changed the framebuffer in the middle of the present's pass
(after the picture's draw, before the overlay's): the pass ends and begins again there, which
on a tile-based GPU is a store and a load of the whole image every picture. Whether that was
the time that form cost on the phone is for the rows to say. From level 3 a target seen once
takes the depth at its pass's start, so only a target's first such pass is split.

The flat self-test asks for the guard where its probe found the device's fault: each level from
1 is set and the three cases are drawn once; the first level under which they are the same
bytes stays on (the verdict is recorded with it and asks again on later starts); with none the
guard is off and the test is left to each arm drawn twice. The checks after it run under that
level. Levels 1 and 2 change a list's first pass alone, and play's list 11 and the fold's
passes are not their list's first; so under a guard list 11's check and the fold's check draw
each list's passes twice from the start and judge the second, a pass placed as play's is. Where
one of them fails, the guard is raised (`rd__flat_hw_guard_raise`) to level 3, then 4, never to
2, each only where the flat cases still hold, and the check runs again. The raised level is
kept under the flat check's own record key, so the next start asks for it at the flat check's
turn; and the level in force is part of the checks' digest (`rd__checks_digest`), so
no later unit's recorded verdict is taken under another level than the one it was reached
under, unless its check drew nothing the guard can change. On the phone the flat cases held under level 1, and whether a later pass without a depth
is right there is what these two checks now say: the fold's check drawn twice without a guard
had failed at its two smaller cases. No setting; a device without the fault never asks, and draws as
before. No time is given here for any level: the rc bench's rows "v125: second-source guard
level N ..." and "v125: no second-source guard ..." price each against the level in force on the
device ([ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md)).

**The checks' second way.** Where no level of the guard makes a check right (or the back end has
no guard), each of the three checks that draw such a pass judges the same work drawn a second way,
by the same bytes or the same gate; no gate is loosened:
- the flat self-test, where its probe's verdict was the first pass's fault: the three cases with
  each arm filled and drawn twice in its list and the second drawing read; the same at every texel
  passes (`self-test passed: ... each arm drawn twice ...`);
- list 11's check without the depth (`rd_tail_depth.c`): after a mismatch, its cases with each arm
  drawn twice and the second read (`tail depth: list 11's own pass without the depth: drawn once,
  apart at texel T of case C: ...; each arm drawn twice and the second read: the same at every
  texel (the first pass's, not the depth's)`);
- the softening's fold's check (`rd_soft_fold.c`): after a failure, its cases with each list's
  passes made twice and the second read, under the same gate of 2 levels and a mean of 0.5
  (`soft fold: start-up check drawn once: failed in case C: ...; run again with each list's passes
  made twice and the second read`). This check keeps no record, so on such a device it runs
  twice at every start.

The tests' sabotage runs no second way and raises no level. Lines:

```
rhi_gl: second-source guard: level N: ...
rd: flat: second-source guard on at level N: under it the cases drawn once are the same bytes (T texels at 3040x1440, 2366x1080 and 2x); it stays on for the run, the game's draws too
rd: flat: second-source guard: level N does not make it right: case C is still apart (texel T)
rd: flat: second-source guard raised from level M to level N: CHECK failed under level M (...); that check runs again
rd: flat: second-source guard off: no level of it makes the cases drawn once the same (or the back end has none): the test is left to each arm drawn twice
rd: flat: the back end's second-source guard asked for again at level N (the kept self-test passed under it): on
rhi_gl: second-source guard: level N's first pass: the depth attached at ..., the pass on NAME (WxH, pass P of its list)
rhi_gl: second-source guard, level N, a picture's mean: A passes given the scratch depth (B at their start, C at a draw, D of those after earlier draws: the pass split), E scratch passes; on NAME WxH n, ...; M scratch depths made so far
```

The last is the 10 s line, written where the guard did anything in the 10 s.

Test `rd_first_pass_gles` (llvmpipe's OpenGL ES in five arms: the fault with the fold's small
cases wrong below level 3, the guard on at level 1 and raised by the fold's check; no level
curing, the guard off and each arm drawn twice; no fault, no guard line; the last two again as
the game starts at 1x, the fold's check waiting; the same final pictures; about 40 s). The 10 s line and the bench's rows are not run by a test on a device.
