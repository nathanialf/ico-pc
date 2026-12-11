# The bench's frames and cost rows (release candidates)

Part of [ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#the-bench-in-a-release-candidate) (its own
file: that one is at the repository's file size cap). The bench itself, its rows and its picture
check are described there; this file holds how its frames are chosen on a slow device and the
rows that split list 3, list 0 and the glow.

## The play picture with the effects

After 60 pictures of play, the first whose record began passes under each effect the switches let
the game draw is armed (`port/platform/bench_plan.c` `ico_bench_pick_effects`, `ico_bench_fx_need`:
the aura always, the softening where Screen softening is on and the motion blur where Motion blur
is on, in Options > Effects; the record's `RdPerfRecord.passEffects`). The frame kept is checked by
the bench's own classes of its commands (`port/render/rd_bench_fx.c`
`rd_frame_retained_effects`: `RD_BENCH_C_MOTION_BLUR`, `_SOFTEN`, `_AURA`), so the rows for those
effects apply to the frame they are timed on. With Motion blur Off the game draws no motion blur at
all (the switch gates the game's own pass), so no frame can hold it and the motion blur's rows
cannot run: a Pixel 4 XL log whose `video: Enhanced preset` line says `motion blur off` has no
motion blur pass in any block. The bench says at its start, and again
when a switch changes, what the picture must hold and what to do:

`window: bench: the play picture with the effects: the first after 60 of play holding the
softening, the aura, kept and run first at the next pause; the motion blur left out: Motion blur is
Off in Options > Effects, so the game draws none and the bench's motion blur rows cannot run (set
it to Original, play a moment and pause for them)`

Its keep: `window: bench: frame 4790 of stage 3 holds the softening, the aura (its commands'
classes; needed: the softening, the aura): kept for the bench's rows of those effects`. A frame
whose commands lack an effect needed is not kept, and the next record arms the pick again.

## The first room in play

The new game's cutscenes count as play to the effects' pick, so on the Pixel 4 XL its play
picture with the effects was a frame of the boat (stage 42), and the first room's frame the
letterboxed camera shot before play. A kind of its own is taken only in real play
(`port/platform/bench_plan.c` `ico_bench_pick_play`, `ICO_BENCH_PLAY3`): the game in its play
layout with no movie (`window_bench.c` `in_play`: `layout_play`, the layout the pause menu opens
from and the one the touch controls' scene fade does not key on, `window_scene.c`
`SCENE_PLAY`; a scene's camera shot is the scene layout), in the first room's stage, after 60
such pictures in a row (about two seconds after the player has control; anything else starts the
count anew and drops its arm), holding the motion blur where Motion blur is on (checked again on
the kept frame's commands). Its keep: `window: bench: frame 15210 of stage 3 is play in the first
room (the play layout, 63 pictures of it in a row; it holds the motion blur, the softening, the
aura): kept, run first at the next pause`. It runs first at a pause, before the play picture
with the effects; the other kinds are kept as before.

## The deja vu scene and the opening's lamps

The deja vu scene (stage 40) is a kind of its own (`ICO_BENCH_DEJA`, `ico_bench_stage_kind`'s fifth
scene): on the Pixel 4 XL its slowest blocks (up to 112 ms a picture) are those where a Shadow is
drawn into the aura's buffer, which keeps the aura's paste from being proven empty, so the paste is
drawn over the whole picture. After 60 pictures of the stage the first held picture is armed and
kept only where its own commands draw an aura object (`rd_bench_fx.c`
`rd_frame_retained_aura_objects`: a VU draw into AURA_WORK), the arm moving on with the later
pictures until one does: `window: bench: frame 10463 of stage 40 draws 16 aura objects (VU draws
into AURA_WORK): kept for the bench`. It runs at the next pause.

The opening's two lamps kinds are kept only where the frame's own commands draw the lamps' meshes
into the glow's WORK2 (the class `RD_BENCH_C_LAMPS`): an arm that followed to a frame of another
moment is let go and the next lamps picture arms it again, once said a kind: `window: bench: a
lamps picture with a shadow volume: frame 627 draws no lamps into the glow's WORK2 (its commands'
classes): not kept, the next lamps picture armed in its place (said once a kind)` (the frame number illustrative: the Pixel 4 XL's kept lamps frames held the
lamps; the check is for an arm that follows to another moment's frame).

## An arm whose frame left the ring

The renderer holds the last two closed frames (`rd_frame_retained`), and a replay's record reaches
the window only after its GPU time is read, the frames in flight later. On a GPU-bound device that
is several frames after the frame closed: the Pixel 4 XL at Enhanced (about 11 pictures a second
while the game steps 18) kept no frame of the opening or of the scenes in four release candidates in a
row (`window: bench: starts at the title: 0 frames`), while the owner's faster phone kept them all with
the same build. Every arm waited on a frame already gone, silently, and the first room's arm, never
kept, held off the effects' arm (one arm at a time), so the paused picture was the only frame.

An armed frame the ring has let go is replaced by the newest frame it holds
(`ico_bench_pick_follow`; never the paused picture's arm, which is the pump's own), said once a
kind:

`window: bench: the first room (stage 3): frame 3954 had left the renderer's ring (the last two
frames) before its record reached the bench (6 frames later): frame 3960, the newest it holds,
taken in its place (said once a kind; 1 moved so far)`

The hall's frame is still checked for the statue or a guard and the effects' frame for its effects.
An opening frame taken so may differ in its glow plan from the record that armed it; its run line
lists what it holds (`bench: frame 1 of 2: ... holds ...`), and every row is offered only where the
frame has the class the row acts on.

## The order and the cap

A run takes the first room in play first, then the play picture with the effects, then the deja
vu scene, then the opening's lamps pictures (`ico_bench_run_order`), then the rest as kept. The run is capped at 300 s; on the Pixel 4 XL a
frame's 64 variants took about 150 s, so a run times about two frames. The frames the cap leaves unbegun (`RdBenchRunOut.begun`, the cap also checked
before each frame is loaded) are held for the next pause, not let go:

`window: bench: 1 frame not begun before the cap (the first: the paused picture, frame 4798): held
for the next pause; to time it, resume, play a moment and pause again`

The ended line says how many wait and their variants, counted by loading each once more after the
cap: `window: bench: ended (stopped at the bench's time cap) after 300.4 s: 2 of 5 frames, 128
of 128 variants with a timed replay, 106 pictures compared and 0 differing, 0 differences saved
this run; 3 frames and 192 variants (their baselines included) wait for the next pause (counted
by loading each, 1.4 s); the tables in ...` (the figures illustrative).

A tap that skips the bench, a device loss or the app leaving still lets every held frame go.

## The cost split's rows

`port/render/rd_cost_split.c` (`rd_cost_split.h`). The log's per-piece GPU times mis-assign the
work on a tile-based GPU (a stamp lands inside work already queued), so what list 3, list 0 and
the opening's glow spend their time on is priced by bench rows instead: each times the kept frame
with one part left out or changed against the baseline, on the phone. Every row changes the
picture: priced, timed only. A row is offered only where the frame has what it acts on, never on a
start after a lost one (the loss ladder, `ICO_LOSS_ROW`), and is put back after its variant. A row
that is a mode logs once a frame when it changed something: `rd: cost split: <row> (the rc bench's
row; replay R; reported once a frame)`; a row that leaves commands out shows them in its bench
line (`removed N`), and a row of the glow's commands also logs `rd: cost split: <row>: N commands
made NOPs`.

**List 3, the shadow** (the bench's classes, `rd_bench.h` `RD_BENCH_C_*`):
- `list 3: the shadow window off: no reset, volumes, count, levels or composites (priced)`: every
  command of the shadow passed over at the walk (pinned, below), list 3's upper bound with every
  scan's plan the baseline's (so the plans' own work for them stays: SCENE's pass in list 0 still
  stores its stencil for the count);
- `list 3: the shadow volumes' stencil draws not drawn, their box kept (priced)`: the strips' draws
  left out in `doShadowStripIn` after the box took their vertices, so the count reads 0 and the
  composites are drawn over the same box, failing their alpha test everywhere;
- `list 3: the shadow volumes' stencil draws under a one-pixel scissor (priced)`: every strip's
  vertices and draws kept, the scissor set to the target's top-left pixel in `doShadowStripIn`, so
  the row's change is the volumes' fill alone and what is left against the baseline is their vertex,
  binning and draw cost;
- `list 3: the shadow count's pass not drawn, its box and window kept (priced)`: the count's passes
  (the one draw's GS-size pass, the full-size pass, the seven draws, the box reduce) left out at
  their own sites; the box, the stencil window's close, the levels' bookkeeping, the scans and so
  the composites' shared DATE set-up are as drawn. As a knock-out of the resolve (until this form)
  it read +8.4 to +18.5 ms on the Pixel 4 XL: with the resolve a NOP the scan found no source, so
  the composites were drawn over the whole picture without the empty composites' skip, each took
  its own DATE snapshot (three R8 passes and two more ends and reloads of SCENE), the stencil
  window stayed open (every later pass on SCENE's depth loaded and stored the stencil, the DATE
  cut refused) and the count target's clear was drawn;
- `list 3: the shadow levels' passes not drawn, their boxes kept (priced)`: every screen draw on
  SHADOW0 to 2 and every pass of the levels at the scene's scale (`rd_shadowres.c` `drawPassIn`)
  left out, the boxes and the chain's state as drawn. As a knock-out it read +4.7 to +11.8 ms: the
  composites lost their box and the shared DATE set-up the same way;
- `list 3: the DATE snapshots' copies not drawn, the one held read (priced)`: on the snapshot path
  (no DATE through the stencil bit), each DATE draw of list 3 reads the snapshot held
  (`rd_date_cut.c` `rd__date_snapshot` returns it while it is readable, after ending the open
  pass as for the copy): the R8 copies alone left out. Offered only where the frame's base
  replay, drawn untimed before the rows are planned (`rd_bench_run.c`), copied the snapshot at
  least once (`rd__date_snapshot_copies`): a frame whose composites draw nothing (no volume, the
  composites' knock-out changing no pass and no draw) reaches no copy, so the row could leave
  nothing out and would price noise; there the log says `cost split: list 3: the DATE
  snapshots' copies row not offered on frame N: its base replay copied no DATE snapshot (its
  composites drew none)`;
- `list 3: the three shadow composites not drawn (priced)`: the composites knocked out;
- `list 3: SCENE's pass ended and begun once more after the composites (priced)`: from the first
  composite on, the first draw on SCENE inside SCENE's open pass that is not a DATE draw ends the
  pass first (`rd_replay.c` `replayCmd`), so the draw begins it again with its colour and depth
  loaded: one end and one reload more, once a replay. Its delta is what one reload of SCENE costs
  there; the log line says where it was taken.

**List 0, the scene's per-fragment parts** (list 0's draws alone):
- `list 0: textures trilinear, not anisotropic (priced)` where the filter is anisotropic,
  `list 0: textures bilinear on their first level, no mips (priced)`, `list 0: textures nearest on
  their first level (priced)`: `rd_replay.c` `texSampler` takes the sampler of the table for that
  filter, and a texture with the game's own levels is drawn on its first level
  (`rd__cost_split_gs_levels`: no GS level for the draw);
- `list 0: its alpha-tested and blended draws not drawn (priced)` and `list 0: its draws over a
  quarter of the picture not drawn (priced)`: the classes `RD_BENCH_C_L0_ALPHA` and
  `RD_BENCH_C_L0_LARGE` knocked out. On the committed play and paused frames every VU draw of
  list 0 is in the first class: the alpha test GREATER 0x60 with AFAIL FB_ONLY and the Z write
  (`TEST` 0x5140D's form), a few blended at LERP As, so that row takes list 0's world away, not a
  subset of it;
- `list 0: its alpha test off, one pass a draw without discard (priced)`, `list 0: its alpha
  test's failing pass not drawn, AFAIL KEEP (priced)`, `list 0: its blending off (priced)`: list
  0's `TEST` commands with the alpha test off, or with AFAIL KEEP (an FB_ONLY draw with the Z
  write is two passes, `rd_pipeline.c` `rd__plan_screen_draw_ex`: the passing fragments with
  their Z, then the failing ones without it, each with the discard; KEEP leaves the second out),
  or its `BLEND` and `ABE` commands with blending off, in the bench's copy of the frame (the next
  variant's mask copies them back); each where list 0 holds such a command, its line `cost
  split: <row>: N state commands of list 0 changed`. Where the alpha plan proves a draw's alpha
  passes everywhere it is already one pass without the test (`rd_alpha_plan.c`, the log's "pixel
  diet ... alpha plan N one-pass, M opaque");
- `list 0's alpha-test splits by depth first: the passing pixels' depth, every pixel's colour
  without the discard, then the failing pixels (the same bytes)` (exact; `rd_zfirst.c`, where its
  start-up self-test passed): each split without blending drawn as three passes, B without the
  discard ([RENDER_PERF.md](RENDER_PERF_2.md#the-alpha-test-split-by-depth-first)); and `the alpha
  plan off: no draw made one pass by its As range (priced)`: what the alpha plan's proofs save,
  its draw count against the baseline's the draws they take;
- `list 0's no-planes passes by vu_np_ps (not the lean entries vu_np_lean_ps and
  vu_np_lean_nd_ps)` (exact; `rd_vu_lean.c`, where its start-up self-test passed): every pass the
  lean entries take drawn by `vu_np_ps` again, their worth; and `list 0's one-pass native draws by
  vu_np_lean_ps (not the discard-free vu_np_lean_nd_ps: their depth tested after shading)` (exact):
  the nd entries' passes by the s entries, early depth's worth alone
  ([RENDER_PERF_2.md](RENDER_PERF_2.md#the-scenes-own-fragments-by-lean-entries));
- `the early twins vu_early_*_ps off: the VU passes with a discard that write no depth by their lean entries, the depth test after the pixel (list 2's splits, lists 4-6)` (exact; `rd_vu_early.c`, where its start-up self-test passed and the frame draws
  such a pass on SCENE): every pass the early twins take drawn by its entry without the early-tests
  declaration (on the title list 2's split passes b and lists 4-6's `s` passes), the declaration's
  worth on the device; nothing beyond noise if the driver tests them early already
  ([RENDER_PERF_2.md](RENDER_PERF_2.md#the-premultiplied-passes-depth-test-before-their-pixels));
- `lists 4-6's zero work drawn: FIX 0 meshes, particle sprites and texels that add nothing, drawn
  whole (not left out where SCENE's alpha is dead)` (exact; `rd_zero_cut.c`, where its start-up
  self-test passed and the frame has a list 4-6 command on SCENE it may take): every such command
  drawn whole, what leaving its zero work out is worth
  ([RENDER_PERF_2.md](RENDER_PERF_2.md#lists-4-6s-zero-work-not-drawn));
- `lists 4-6's draws wholly hidden by depth left out` and `lists 4-6's triangles wholly hidden by
  depth left out (marked hidden in their meshes as the content table marks)` (exact; `rd_zhide.c`,
  `rd_zhide_model.c`, where the frame has a list 4-6 VU mesh): what the fragments that SCENE's
  depth hides cost on the device, priced before any culler is built for them. At the row's apply,
  once a frame, the CPU draws SCENE's depth as a lower bound from the draws before (a draw that
  may not write a texel, alpha-tested, DATE or clipped, never raises it; a depth writer it does
  not draw ends the choice), takes its least within 2 texels, and tests each list 4-6 VU mesh
  under GEQUAL fragment by fragment with the culler's margin (4096 + Z / 2^17). The first row
  leaves out every draw whose every triangle is hidden (at `rd_replay_vu.c` `doVuDraw`); the
  second marks each triangle hidden in every command of its mesh as the content table marks the
  triangles it hides (`ICO_VU_MARK_HIDE`, every draw path's rule; the mesh's marks uploaded once,
  its shared list made again, put back at the restore; merged draws stay merged), so its vertex
  work stays and its fragments go (built, not offered: on lavapipe's stage 40 sandstorm frame its
  marks changed the picture from before list 5 and the baselines after it, while on the boat it
  was exact). Each counts what it left out (`rowReplaced`: draws, or
  triangles), so a row that left out nothing is flagged; the log has one line a frame, `bench:
  hidden by depth (SCENE WxH, CPU): N list 4-6 candidates, F fragments; draws hidden D (F
  fragments); triangles hidden T (F fragments), marked P (F fragments) ...`. `rd_replay_tool
  --sheet-tris WxH` prints the same choice on the CPU ("the bench rows' choice");
- `list 0: the Hi-Z test on (tile profile)` and `list 0: the Hi-Z test off (the frustum skip
  alone)` (exact; `rd_vis.c` `rd__vis_bench_row`, where the frame has a list 0 VU draw): what the
  port's occlusion test (frustum and Hi-Z, list 0's draws wholly behind the depth the opaque draws
  before them wrote) is worth on a tile-based GPU, whose profile runs the frustum skip alone. The
  first row sets the test on, so its CPU time and the draws it leaves out are both in the row's
  time; the second sets the frustum skip alone, the tile-based profile's way, for the GPUs whose
  profile has the test on. The first counts the list 0 draws the test left out in each picture,
  the second the draws the test leaves out on the frame (worked out once, at the row's apply, by
  the test run on the CPU), which it draws (`rowReplaced`). The test itself is the play path's,
  so a play-time form exists already (`[dev] cull = full`); the rows price it.
  `rd_replay_tool --l0-fill WxH` counts list 0's fill on the CPU for a frame: fragments, those
  passing the depth test in draw order, what an ideal occlusion test and the Hi-Z test leave out,
  and the passes under the front to back orders;
- `the crack fill's snapshot by a copy of SCENE, its pass loaded (not the swap)` (exact, where the
  swap's self-test passed and the swap is on; `the crack fill's snapshot by the swap: ...` where it
  is off): the swap's worth ([RENDER_PERF_2.md](RENDER_PERF_2.md#the-crack-fills-snapshot-on-the-bench));
- `list 0: SCENE's pass ended and begun once more at its middle (priced)`: the extra break as
  list 3's, armed from list 0's middle command.
- `list 0: SCENE's pass broken at its middle, depth and stencil not stored or loaded (priced)`,
  `list 0: SCENE's pass broken at its middle, nothing loaded after it (priced)` and `list 0:
  SCENE's pass broken at its middle, its depth and stencil not loaded after (priced)`: the same
  break with its attachments' bytes taken out step by step (`rd__cost_split_break_ops`, at the
  pass's begin: the second half's loads made DONT_CARE, a clear kept; for the third also the
  first half's depth and stencil stores), each op changed counted in the row's replaced count:
  a boundary's own price against its loads and stores
  ([RENDER_PERF_3.md](RENDER_PERF_3.md#where-the-gpus-time-sits-by-pass)). Planned after the
  glow's rows, so the 32-row table drops these first, the last named first (the lamps frame
  1-1151 keeps the first two on lavapipe).
A row drawing list 0 into a smaller target is not built (it would price a different picture, not
a part of this one). The scene's pixel shaders have no fog or specular term to leave out: the fog
is a pass of its own after the scene (its rows are the bench's fog rows) and the GS has no
specular term.

**The glow** (the frames of the opening, run at the title): each of its passes not drawn, a pass
being a run of the glow's commands (the bench's glow classes) on one target from one source, in
the order the frame draws them: `the glow: the fill of WORK2 not drawn (priced)`, `the glow: the
mask of SCENE into WORK2 (the bright pass) not drawn (priced)`, `the glow: the lamps' meshes into
WORK2 not drawn (priced)`, `the glow: the reduction of WORK2 into WORK0 not drawn (priced)`, `the
glow: its paste onto SCENE not drawn (priced)` and the other runs by target and source (`the glow:
its draws into WORK3 from WORK0 not drawn (priced)`, a second run of the same words numbered
`pass 2`). The blur's pairs (WORK0 into WORK1, WORK1 into WORK0): `the glow: its blur, N passes as
recorded, not drawn (priced)`; where the blur is drawn as two passes (`rd_glow_blur.h`, on by
default) `the glow: its blur's across pass not drawn (priced)` and `... down pass ...`
(`rd_glow_blur.c` leaves that pass out), else each pair alone (`the glow: its blur pair 2 of 10
not drawn (priced)`). At most 32 rows a frame, 96 commands a row.

These rows keep the frame's glow plan (`rd_glow_light.c`, "The glow where it adds light" in
[RENDER_POST.md](RENDER_POST.md)). The plan is chosen from the frame's commands, and a command
left out changes what it chooses: with the lamps' meshes left out a lamps frame (WORK2's fill as
(0, 0, 0, 0), the mask not drawn, the lamps the only light) becomes a dark one, where none of the
chain is drawn, and with the fill, the mask, the blur, the eye blur, WORK0's sprite or the paste
left out the chain is not in its known form and is drawn whole, its grey fill and the mask's
full-size pass among it. So on the Pixel 4 XL's opening lamps frame (a picture of 88.4 ms)
the lamps' row's -18.9 ms was the whole chain, and the rows of the mask (+8.1), the fill's second
pass (+9.3), the draws into WORK3 (+9.7) and WORK0 (+9.5), the paste (+4.5) and the blur (+4.0)
came out slower because each drew the chain whole. Now, while a glow row is in force, the plan of
the frame's last replay without one (the baseline's) is kept with its chain as scanned then
(`rd__cost_split_glow_pin`), and the row leaves out its own pass and nothing more; where that
plan differs from what the row's own scan would choose the log says so once: `rd: glow: light
plan: the rc bench's glow row keeps frame 427's plan, lamps (the mask not drawn), where its own
scan would draw dark (the chain not drawn) (reported once)`. A row whose pass the plan does not
draw (the mask in a lamps frame) then prices nothing. The chain as a whole is a row of its own,
`the glow: none of it drawn (priced)` (every glow command left out, no plan kept).
The plan kept, one more choice still read the row's commands: the glow blur's two passes
(`rd_glow_blur.c`) take the chain only where the eye blur follows its last pair, so `the glow: its
draws into WORK3 from WORK0 not drawn (priced)` drew the chain as recorded (rc38's lamps frame:
31 passes against the baseline's 23, +4.7 ms: the two passes' worth, not the eye blur's). Now,
while a glow row is in force, the eye blur's command left out (a NOP of the same kind) counts as
the chain's end (`rd_replay_tiler.c` `rd__replay_blur_chain`), so that row leaves out the eye
blur alone.

Where the lamps are drawn, `the lamps' pass on WORK2 over its area (the PowerVR's form)` (exact)
draws their pass over the 32 x 32 tiles of their screen boxes and of the region the frame before
lit, the rest of WORK2 holding the fill's (0, 0, 0, 0) already (`rd_lamps.c` `RD_LAMPS_AREA`; the
Qualcomm, Arm and Apple classes leave it off). It is offered where that form's start-up self-test
passed; a release candidate runs that self-test also on those classes, for this row alone
(`rd__lamps_area_force`), and nothing else turns the area on there. A frame with a lamp whose
screen box is not known (a vertex at or behind the eye: `window: lamps: ... boxes not known`) is
drawn whole either way.

**Rows a refresh apart.** On the opening's lamps frame several rows came out 15.8 to 16.7 ms slower
with the same passes as the baseline or fewer draws: the motion blur by `fx_sprite_ps` (+15.8),
list 0's alpha-tested draws not drawn (+15.8), the shadow count's pass not drawn (+16.4), the
extra break in list 0 (+16.7, against +2.4 to +2.9 on the other frames). One period of the 60
pictures a second the bench's replays run at is 16.7 ms, and a row that takes work away cannot
cost a reload's worth of time; so these deltas are read as the replay moving by one refresh, not
as the work of the row (not proven: a row that times the replay without the present's wait would
say it).

**What a frame is offered.** Each frame says how many variants it was offered and what no variant
holds: `bench: frame 2 | the variants: 64 offered, the baseline and 63 rows (the bench holds 128);
0 left out`. A row is left out where the bench's variants are full (`ICO_BENCH_VARIANTS`, 128),
past the cost split's 32 rows (`RD_CS_ROWS`), where a commands row needs more than 96 commands
(`RD_CS_CMDS`), or for the glow's passes past its table of 40 (`GLOW_GROUPS`); each is named with
why (`3 left out: the glow: its draws into WORK3 from WORK0 not drawn (priced) (past the cost
split's 32 rows a frame, RD_CS_ROWS), ...`). The Pixel 4 XL's `64 of 64 variants` on every play
frame of one run was the count those frames are offered (the same 64 names on each, list 3's and
list 0's rows the cost split's last), not a bound: the title's frame of the same run had 67.

**The traffic by piece.** One baseline replay of each frame is noted piece by piece
(`rd_perf_hooks.c`: every piece of GPU work begins there) with the attachment bytes the RHI
counted for its load and store ops as it began (`rhi_traffic.h`) and the bytes copied, and the
bench says it once at the frame's end (the form; the figures here are not measured):

`bench: frame 1 | traffic a picture by piece (the baseline, one replay; MB loaded/stored, colour
then depth, as the RHI counted each pass's load and store ops): 1 uploads none 0; 2 list 0 SCENE
colour 0.0/16.7 depth 0.0/20.9; 3 list 3 count colour 0.0/0.4 depth
0.0/0.0; ... all: loaded
54.2 (colour 34.4, depth 19.8), stored 120.3 (colour 70.0, depth 50.3), copied 0.1`

With a break row's delta (the ms a reload of SCENE costs) and the MB a reload moves from this
line, a reader can multiply out what the other reloads of the frame cost. The pieces' times in the same
order come from the baseline's replays timed piece by piece (one every 250 ms, as every replay of
the bench is; `port/render/rd_pass_order.h`), once a frame (the form; no phone figure yet):

`bench: frame 1 | passes in order (the baseline's replays timed piece by piece, one every 250
ms): 41 timed replays, the span's median 38.50 ms; each piece: its median GPU ms (its share of the
span), draws, MB colour loaded/stored, depth loaded/stored, cleared: 1 before list 0 none 0x0 0.06
(0 %) 0 draws; ...; 4 list 0 SCENE 3042x1440 ... c 0.0/16.7 d 0.0/20.9 clr 37.6; ...; the medians
summed N ms`

`tools/phone_report.py passes LABEL` prints it as a table a frame (and the window's 10 s line
`window: GPU passes in order: ...` a scene); the traffic line alone where a build has no times. Test: `rd_cost_split_ab`
([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).


**List 0's price rows** (`port/render/rd_l0_price.c`, `rd_l0_price.h`): four priced rows of the
scene family, `ROWS=lean_passes`, offered where the frame has list 0's actions, the lean entries
are on and the device blends with two outputs. Each replaces the fragment entry of every pass of
lists 0 to 2 that a lean entry (or its early twin) draws by a price entry with the row's DrawCB
word: the lean pixel as it is (the control), a constant colour (the texel's alpha read only where
the alpha test is on), a constant texel (no texture read), and no side band test and no integer
rounding. Each adds the passes it turned to the record's replaced count and logs once a frame
`rd: l0 price: <row>: lists 0-2's lean passes by vu_np_price_nd_ps, vu_np_price_ps and
vu_np_price_early_ps with the word W (turned so far: N, D, E; two-pass passes left T, unmade U)
(the rc bench's row; replay R; reported once a frame)`, or once `rd: l0 price: the rows not
offered: <why>`. Read the other three against the control
([RENDER_PERF_3.md](RENDER_PERF_3.md#list-0s-fragment-work-priced)).

**The experiment rows** (`port/render/rd_try_rows.c`, `rd_try_rows.h`): priced rows of the adreno
family alone, run where `ROWS` names them (`ROWS=tryrev`: every name begins "tryrev:"; offered first then, ahead of the bench's cap of variants). Most change
the picture; none is on in play. The aura's work buffer at the game's size (where the frame has a
list 8 command above 1x: AURA_WORK made again at the GS frame's size with a depth of its own,
taken down from SCENE's once a replay by `depth_down_ps`), list 11's fade folded into the
reduction past the fades fold's two-step refusal (where the frame has a list 11 command), the
scene at 0.85 and at 0.75 of its size each way (every named target made again at the scale;
the present draws the smaller picture over the same window), and the glow's WORK2 at the game's
size (the lamps' LOWRES in force, WORK2 made again). Each adds what it changed to the record's
replaced count (the draws moved onto AURA_WORK, the sprites folded, a replay drawn at the row's
size) and logs once `rd: try rows: <what> (... reported once)`. Each row's measured picture
difference is in [RENDER_PERF_3.md](RENDER_PERF_3.md#experiments-priced-by-rows).

**This release's experiment rows** (the same files): priced rows of the adreno family alone,
`ROWS=v124` (every name begins "v124:"), each saying what it removes or adds. "the shadow volumes
under a half-width half-height scissor (priced)", offered where list 3 has actions: the volumes'
draws under a scissor of half SCENE's width and height at its centre, beside the cost split's
one-pixel row, so the two give the volumes' price at three areas (information only: the shadows are
wrong). Each replay it adds 1 to the replaced count and logs once `rd: try rows: <row>: the volumes'
scissor WxH at x,y made wxh at x,y (replay R, reported once)`. "the glow paste and the crack fill
not drawn together (priced)", offered above 1x where list 7 has actions: the glow's paste knocked
out by the bench (its commands NOPs) and the crack fill off for the row, the glow's light plan held
at the baseline's, so the row prices the two passes the paste and the fill cost on top of the glow
chain; it adds 1 to the replaced count each replay and logs once `rd: try rows: <row>: the paste's
commands knocked out by the bench, the crack fill off, the glow's light plan the baseline's
(reported once)`. "the fog's flat tint not drawn (priced)", offered above 1x where list 4 has
actions: the untextured full-frame sprite the fog draws after its table sprite (the fog's colour at
its offset alpha over every pixel) left out; it adds 1 to the replaced count for each sprite left
out and logs once `rd: try rows: <row>: list 4's flat tint at command C not drawn (replay R,
reported once)`. "list 0's pass with one draw kept under a one-pixel scissor, the rest not drawn
(priced)", offered where list 0 has actions, and "list 3's pass with one draw kept under a one-pixel
scissor, the rest not drawn (priced)", offered where list 3 has actions: SCENE's first (second) pass
of the replay, counted as the vertex price rows count them (below), with its first GPU draw drawn
under the scissor (0, 0, 1, 1) and every other draw left out, so the pass is not empty and its clear
or load and its store stay; each adds 1 to the replaced count for each draw it turned and logs once
`rd: vtx price: SCENE's pass P of the replay with one draw kept under a one-pixel scissor, the rest
not drawn (the rc bench's try row; replay R, reported once a row)`. "the fog by the depth test on
(exact)" and "the fog by the depth test off (exact)", offered above 1x where list 4 has actions and
the fog's Z test by the depth test passed its start-up check
([RENDER_PERF_4.md](RENDER_PERF_4.md#the-fog-by-the-depth-test)): the unit forced on or off for the
row; exact both ways, so the bench holds each to the baseline's picture; on adds 1 to the replaced
count for each fog drawn by the depth test, off for each fog it kept that the unit would have taken.
"the shadow volumes counted on depth fail: every strip (exact)" and "...: the strips the count
favours (exact)", offered where list 3 has actions: the shadow volumes' strips whose prisms are all
closed drawn with the stencil op on depth fail and the sign swapped (the same stencil, exact, so the
bench holds each to the baseline's picture; behind its start-up self-test, which a release candidate
runs for them), every such strip, or those whose last measured failing samples were fewer than their
passing ones (Vulkan's occlusion queries; elsewhere none); each adds 1 to the replaced count a strip
so drawn and logs `rd: shadow volumes on depth fail: ...`
([RENDER_PERF_4.md](RENDER_PERF_4.md#the-shadow-volumes-counted-on-depth-fail)). "the shadow
composites over the last shadow box (priced: the picture can change)", offered where list 3 has
actions: the levels' and composites' box cut to the box of the count read back a frame slot earlier
plus 8 GS pixels; it adds 1 a count so cut and logs once `rd: shadow composites over the last shadow
box: on (...)` (not exact:
[RENDER_PERF_4.md](RENDER_PERF_4.md#the-shadow-composites-over-the-last-shadow-box)). The plain
"list 3: the three shadow composites not drawn (priced)" row is the cost split's (above). Four rows
turn list 0's passes with a discard, offered where list 0, 1 or 2 has actions, in SCENE's first
pass of the replay as the vertex price rows count it (below); a "ZW pass" is a GPU draw bound to a
lean entry with a discard that writes depth (`vu_np_lean_s_ps`, `vu_np_lean_a_ps` and their FBA
forms: the alpha-test split's first pass and the one-pass alpha-tested draw). "list 0: the
alpha-tested passes that write depth drawn twice, the repeat late (exact)" draws each ZW pass and at
once again with its colour, depth and stencil writes off by the same entry (a discard keeps the
depth test after the pixel on the Adreno, so the repeat shades every fragment it rasterises); "...
the repeat early (exact)" the same with the repeat by the entry's early twin (`vu_early_lean_*_ps`,
the depth test before the pixel, so it shades only the fragments at the depth the draw left; a draw
whose twin's module is not made is drawn as it is and not counted). Nothing is written by a repeat,
so the bench holds both to the baseline's picture; the late row less the early row is the price of
shading the ZW passes' fragments that fail the depth test, with nothing downstream changed. Each
adds 1 to the replaced count a draw repeated. "list 0: the alpha-tested passes that write depth not
drawn (priced)" leaves every ZW pass out (the bound of their whole cost; their depth is then not
written, so later depth-tested work grows: on the lamps' worst frame in the phone's setting the
volumes' passing samples rise from 88.6 to 126.6 M on lavapipe), and "list 0: the alpha-test
splits' second passes not drawn (priced)" every draw bound to the split's second pass (the b form,
early tested, no depth written: nothing downstream changes); each adds 1 a draw left out. Each of
the four logs once `rd: vtx price: <row>: a draw of list 0's pass bound to ENTRY[, depth written,]
left out | drawn again writing nothing by ENTRY (the rc bench's try row; replay R, reported once a
row)`; none acts inside a start-up check
([RENDER_PERF_4.md](RENDER_PERF_4.md#list-0s-pass-on-the-lamps-accounted)). "the shadow prisms that hold no scene
point left out, measured on the frame (exact)", offered where list 3 has actions and the unit's
start-up self-test passed (which a release candidate runs for it): each volume strip seen in an
earlier replay of the frame is measured once against the volumes' depth read back, and drawn from
then on without its closed prisms whose every face lies wholly in front of that depth or wholly
behind it at every texel it may cover (the same stencil, exact, so the bench holds it to the
baseline's picture); it adds 1 to the replaced count a strip so drawn and logs once `rd: shadow
prisms that hold no scene point: first measure, frame F: ...` and `...: first strip drawn without
them, frame F: ...`
([RENDER_PERF_4.md](RENDER_PERF_4.md#the-shadow-prisms-that-hold-no-scene-point)).

**The vertex price rows** (`port/render/rd_vtx_price.c`, `rd_vtx_price.h`): nine rows of the scene
family, `ROWS=vertex_price` (every name ends "(vertex price)"), offered where the frame has list
0's actions. They change SCENE's first render pass of the replay (list 0's: lists 0 to 2 and the
shadow volumes) or its second (list 3's: the composites, the fog, lists 4 to 6), at the GPU draw
itself (`rd_occlusion.c`'s two draw wrappers; a merged run is one GPU draw); a mesh draw is one
whose bound vertex shader draws a VU mesh, grid or skinned command. List 0's pass: its opaque
mesh draws (blending off, no stencil, no destination read) drawn twice, the same draw again
(exact); every mesh draw drawn twice, the repeat with colour and depth writes off; every other
mesh draw left out; each mesh draw's first half of its triangles alone; each mesh draw of 6 or
more triangles split in two draws in order (exact); nothing drawn (its clear and store alone).
List 3's pass: nothing drawn (its load and store alone); its mesh draws drawn twice, blended
ones too (priced); its mesh draws drawn twice with the repeat writing nothing. Each adds the GPU draws it
changed to the record's replaced count and logs once a frame `rd: vtx price: <row>: SCENE's pass
P of the replay (the rc bench's row; replay R; reported once a frame)`. How to read them:
[RENDER_PERF_3.md](RENDER_PERF_3.md#the-vertex-and-binning-side-of-the-big-passes-priced).
## Rows that keep the baseline's plans

A knock-out row made its commands NOPs in the bench's copy of the frame, so every scan before the
walk saw the frame without them and planned the rest anew. Three rows measured more than their
name on the Pixel 4 XL: `list 11 not drawn` let the softening fold into the reduction (the pause
menu's draws onto SCENE refuse that fold, `rd_soft_fold.c`), so the row also took the softening's
composite pass away; `list 3: the shadow count's pass not drawn` came out 3 passes and 6 draws
above the baseline (the volumes' merge, the count target's clear and the shadow box planned
without the resolve); `list 0: its alpha-tested and blended draws not drawn` read 15.9 ms slower
with 17 draws fewer on the lamps frame.

A row whose commands are a part of the picture without a plan of their own is now pinned
(`rd_bench.c` `rd_bench_pins`, `RdBenchVariant.pin`): a list whole, list 0's classes (its
alpha-tested and blended draws, its large draws) and list 3's (the volumes, the window, the count,
the levels, the composites, each alone). Its commands stay in the frame for every scan, and the
walk passes over them (`port/render/rd_bench_skip.h`, one test a command in `rd_replay.c`): every
plan is the baseline's, the row's draws are not drawn. What stays is the plans' own work for them:
a pass held open for them, a store a later read of theirs asked for, the vertex pre-pass of their
meshes. Of the cost split's list 3 rows, the window and the three composites are pinned; the
volumes', the count's and the levels' rows, the DATE copies and the extra break are modes read at
their own sites (above), which keep every scan's plan as well and also keep the shadow box. Where
the shadow count or a level is passed over by a pinned knock-out (the parts set's rows,
`rd_replay_tool --bench`), the shadow box has no count of this replay to bound the composites by
(`rd_shadow_box.c` `rd__shadow_box_count_done` runs with the count's draw), so the composites after
it are drawn whole: those rows still hold that much of the composites' work.

An effect's knock-out is not pinned: the fog, the glow's classes, the aura, the motion blur, the
softening and its parts, the reduction. Their plans are their own work (the softening's fold into
the reduction, the glow's light plan as a whole); the glow's single passes keep the frame's light
plan by their own pin (`rd__cost_split_glow_pin`, above).

Three rows change a plan that is not theirs by what they are, and say it in their names:
`the present from SCENE, the softening then in its own pass (priced: the picture changes)` (where
the softening folds into the reduction: the fold refuses the present from SCENE,
`rd_soft_fold.c`, so the row also draws the softening's composite pass again; the Pixel 4 XL's
row read one pass and two draws more, as the softening's own-pass row);
`list 0: SCENE's pass ended and begun once more at its middle (the volumes' merge lost; priced)`
(where the volumes are merged into SCENE's pass: the pass begun again loads its stencil, so the
merge, which wants a pass begun with its stencil cleared, refuses it and the volumes take a pass
of their own, `rd_shadow_merge.c`; the Pixel 4 XL's rows read "volumes merged 0" against the
baseline's 1 and two passes more); and the knock-out of every glow class, `the glow: none of it
drawn (priced)`, which is the whole chain with its plan.

The folds' own latch is the bench frame's, not the game's. The fades fold and the softening's fold
turn themselves off for the rest of a run when a planned fold is not taken (the reduction took
another way). A row that passes over or leaves out the reduction (floor E, a list whole) never
reaches it, and its priming replay latched the fades fold off before every timed replay: the
baseline and every later row then drew list 11's last sprites into SCENE in a pass of their own and
the softening in its own pass, which play does not; the floor's last column measured that picture
(the phone's log: "the fold is off from now on" at the floor E row's priming). A bench frame now holds both
latches (`rd__fold_bench_hold`, `rd_bench_run.c` from the frame's first replay to its restore):
such a row lacks the folded sprites in its own replays alone, said once a frame (`rd: fades fold: a
bench row's walk did not take the planned fold ...`).

The last step's rows, where list 11 draws and the self-test passed ([WORK_BUFFERS.md](WORK_BUFFERS.md#the-last-step-without-scenes-dead-depth)):
`the last step's dead Z writes drawn and SCENE's depth attached (not left out)` (exact) draws lists
10 to 12's screen draws on SCENE as before, the letterbox's bars with their Z write by `sprite_ps`
and their passes with the depth loaded; `the last step's passes with SCENE's depth attached (its
dead Z writes off)` (exact) keeps the depth attached with the writes off, so the two rows apart
price the attachment and the writes each. Where SCENE's depth is read after the step instead (the
upscale point, an effects program), `list 11 in SCENE's pass with its depth
loaded and stored (not in a pass without SCENE's depth or with it read-only)` (exact) draws the
pause menu's list as before list 11 had a pass of its own; where that pass is off, the row reads `list
11 in a pass without SCENE's depth (or with it read-only where a draw tests it), not with the depth
loaded and stored` and turns it on. Each prices the 20.9 MB depth load and store at the Pixel 4 XL's
SCENE, measured only on a frame whose list 11 draws (the pause).

## What each row changed

Every row's line and CSV row say what it changed beside its time, so a row that measures more than
its name shows it. Each timed replay's record gives the passes, draws and VU triangles, and the
attachments' megabytes loaded and stored by the passes' load and store ops (colour and depth,
`RdPerfRecord.colorLoadBytes` ... `depthStoreBytes`, as `rhi_traffic.h` counts them) and the
passes' render areas in megapixels (`passTexels`: the texels each pass covers, not fragments
shaded; no fragment count exists). A row's line ends with each against its baselines:

`... | cuts: ... | against its baselines: passes +1, draws +0, loaded +16.7 MB, stored +0.0 MB,
pass area +0.00 Mpx | paired +3.00 ms (IQR +3.00 to +3.00, n 12; alternations +2.80 to +3.10, 3)
| pinned: its commands passed over at the replay, every plan the baseline's | FLAGGED, not what
its name says: passes_up+loaded_up+slower` (the figures illustrative)

Each difference is the median of the row's timed replays less its alternation's baseline replays
at the same place (the paired schedule below). A row that leaves work out (`RdBenchVariant.removes`:
a knock-out, a cost split row but the extra breaks, the crack fill off or without its taps, the
motion blur's and the softening's parts left out, DATE's set-ups left out) is flagged
(`bench_plan.h` `ICO_BENCH_FLAG_*`) where its passes rose (`passes_up`), its loaded megabytes rose
by more than 0.25 MB (`loaded_up`), or its picture came out slower outside the noise (`slower`);
any row whose alternations' range spans 0 is `inside_noise`. A row that replaces draws by a body
of its own (`RdBenchVariant.replaces`: the reduction rows among them) counts the draws it replaced in each
timed replay (`RdPerfRecord.rowReplaced`); its line adds `| replaced 9 draws by its own body in 6
of 6 timed replays`, and it is flagged `replaced_none` where no timed replay replaced a draw (the
row did not apply: its time is the baseline's) or `replaced_part` where some did not. A flagged
row is mislabelled until the code explains it.

The CSV keeps its first 30 columns as they were (tools read the frame at 0, the name at 3, the
picture at 9 and the delta at 18) and adds after them: `loaded_mb, stored_mb, area_mpx` (the row's
medians), `d_passes, d_draws, d_loaded_mb, d_stored_mb, d_area_mpx` (against its baselines),
`pair_ms, pair_q1_ms, pair_q3_ms, pair_n, pair_lo_ms, pair_hi_ms, pair_runs` (the paired times),
`removes, pinned, families, flags` (the flags' words joined by `+`, `none` for none).

## The paired schedule

The rounds' schedule timed each row as one block of 10 replays in each of 2 rounds, against the
mean of the baseline blocks before and after it, a baseline block after every 4 rows. On the
Pixel 4 XL (two runs of one build and one run of the next, the same eight kinds of frame):

- within one frame, the baseline's single replays spread 1.1 to 4.6 ms between their quartiles,
  and its block medians drifted 0.6 to 4.1 ms over a run (6.6 and 9.3 ms in one run of the first
  room's play frame);
- a row's two rounds differed by 0.2 to 0.8 ms at the median of a frame's rows, 0.6 to 2.1 ms at
  their 90th percentile (5.3 and 12.1 ms in that run), and 5 to 23 of a frame's 14 to 70 rows
  timed in both rounds had rounds on both sides of 0;
- the same row on the same kind of frame in the two runs of one build differed by 0.2 to 0.6 ms at
  the median of the rows and 0.5 to 1.8 ms at their 90th percentile, but by up to 18 ms on single
  rows (the shadow levels above the cap on the hall's frame; list 11 not drawn on the dark frame,
  whose two runs kept different pictures 7 ms apart), and by 2.8 ms at the median on the first
  room's play frame in the run whose baseline drifted 9.3 ms.

The window now times each row beside its own baseline (`bench_plan.h`
`ico_bench_schedule_pairs`): 3 alternations a row of a baseline half and the row's half, ABBA (the
first alternation the baseline first, the second the row first, the third the baseline first), so
a drift slower than a half cancels in each alternation and a linear one over two; a half is 2
replays passed over after the switch (the first after the threads were idle times the idle gap,
the second the render thread's walk before the frames in flight are full; the pipelines are made
in the untimed pass before) and 4 timed. A row's paired differences are its timed replays less
the baseline half's at the same place (12 a row), their median and quartiles printed; each
alternation's median gives the range the noise flag reads. That is 36 replays a row where the
rounds' schedule took about 32.5 (its 26 and a quarter of a baseline block's 13 in each round);
the baseline's own replays come from every row's halves. The old delta (column 18) is still
computed on the same blocks: each row's half against its alternation's baseline half. Which of
the two is tighter on the phone is not known until a run prints both.

**Picture time and GPU time.** The paired differences are picture times: the wait for the
picture, which a stall on the CPU side moves as much as the GPU's work. `tools/phone_report.py
rows` prints each row's GPU delta beside them (the `GPU ms` column: the row's `gpu_ms` less the
frame baseline's, the device's timestamps around the picture's work) and the baseline's GPU ms in
the frame's head line; the verdicts still read the picture time. Price a GPU cut by the GPU
column. On the Pixel 4 XL one kept lamps frame's baseline took 71.27 ms of picture time and
40.69 ms of GPU, so every row on it read about 30 ms faster in picture time; in the GPU column
the glow not drawn was -5.25 ms and lists 4-6's zero work drawn whole -0.16 ms.

**The 10 s line's per-list figures are spans.** `where: GPU a picture` books each list the GPU
time between its timestamps. On a tile-based GPU that span also holds stores and resolves the
pass before it caused, so it is not what leaving the list's work out saves. The reduction (list
12) spans 3.0 to 4.8 ms in every scene on the Pixel 4 XL. Where the present from SCENE did not
draw it (three kept first-room frames), the picture took 0.84 to 0.92 ms more GPU, not less. A
cut is priced by its bench row, not by the span.

## The untimed pass

Every variant is drawn once untimed before the first timed replay, and again while a replay of it
still makes pipelines (up to four more), so its timed replays draw through what it makes.

The shadow count's form above 1x is held for the whole run (`rd_shadow_count.c`
`rd__shadow_count_bench_hold`): every count takes the form in force when the run begins (the tests'
switch, the run's choice, the stencil step once the check passed, else the full-size pass), and no
check is armed and no trial turn taken until the run ends; play then goes on with its own rule. The
check at the first shadowed picture and the trial of the three forms draw another form than the
replays around them (the full-size pass: a pass and a draw more than the stencil step; the seven
draws: a pass and seven draws more) on the replays the perf lines time pass by pass, one every 250
ms of wall time, so a row's single timed replay could hold a pass and one or seven draws more than
its other replays (the host's `rd_nodual_bench_ab_local` on `fx-mali-loss`: the one-pass row timed
at 33 passes and 219 draws, seven more than on the nearly same frame `fx-mali-loss-before`, and the
alpha drop's at 33 and 257, one more), or make a pipeline in it (`rd_cost_split_ab`,
`rd_aura_cost_ab` and `rd_post_cost_ab`: the row of the shadow levels above the cap, whose check ran
at its first untimed replay, "1 made a pipeline" in its one timed replay). A row with no timed
replay kept says why under its line: `bench: frame F | NAME: its timed replays: C came back, P made
a pipeline (M pipelines), U not presented, Z with no picture time`.

## Rows chosen by the host

The run's cap times about two frames of 70 rows on the Pixel 4 XL. The remote's `bench-run ROWS`
([ANDROID_REMOTE.md](ANDROID_REMOTE.md)) names the rows each kept frame times beside its baseline
(`port/platform/bench_rows.h`): one word of items joined by `+` or `,`, each a family (`effects`:
the motion blur, the softening, the aura, the fog and the crack fill (the fog alone, lists 4-6
without the fog, the fog's table sprite apart from its offset sprite, the sheets reduced where the tests ask it), the reduction and the present, the pause
menu; `scene`: list 0 and the scene's draw paths; `shadows`: list 3 and its units' rows (the count's window and box, the
shadow rectangles, the snap tiles, the DATE snapshot's area); `glow`:
the glow's chain, lamps, mask and paste; `nodual`: the scene without dual-source blending and its
helpers; `floor`: the floor's account of the picture, [below](#the-floor), run only when named;
`adreno`: one mechanism of a tile-based GPU a row, [below](#the-adreno-rows), run only when named;
`vfetch`: the vertex stage's reads, [below](#the-vertex-fetch-rows), run only when named;
`all`: every row but the floor's, the adreno and the vertex fetch rows) or a part of a row's name with `_` for a space, matched without case
(`motion_blur_off`). Each frame then says `bench: frame 1 | the rows chosen by the host (effects,
rows named like "list 3: the shadow count"): 21 of the 69 offered rows run, the baseline with
them`, and the window `window: bench: the rows chosen by the remote (bench-run
effects+list_3:_the_shadow_count): ...` (the figures illustrative). `tools/phone_run.py run ...
--rows ROWS` sends it; rd_replay_tool's bench takes the tests' `ICO_RD_BENCH_ROWS=ROWS` and
`ICO_RD_BENCH_PAIRED=N` (no config key).

## The floor

The rows above price the frame's pieces one at a time. On the Pixel 4 XL's play frames they add
up to about 20 ms of a picture of about 48 ms, and what the rest is had not been measured. The
floor's rows (`port/render/rd_floor.c`, `rd_floor.h`) take the picture apart from the top: each
is the kept frame with layers of it left out, every one built on the one below, so the
difference of two neighbours is what the upper one adds. `bench-run floor` (the family `floor`)
times these rows alone, beside the baseline, on every kept frame; the run takes the first room
in play first, as always (`ico_bench_run_order`). They run only where ROWS names them (the family
or a part of a floor row's name, `bench_rows.h` `ico_bench_rows_offer`): a run without ROWS, or
with `all`, leaves them out and keeps its length. Each row is offered where the frame has what it
acts on, none on a start after a lost one, and logs once a frame what it did: `rd: floor:
<row>: <what> (the rc bench's row; replay R; reported once a frame)`.

**The picture, the bottom up.** Rows A and those above it are pinned (`rd_bench_skip.h`): their
actions are passed over at the walk, every scan's plan is the baseline's, and what stays is the
plans' own work for what they pass over (a store the plan asked for, the fog's depth copy planned
early, the vertex pre-pass of the meshes left out), as for every pinned row.

- `floor A: lists 0-2, the reduction and the present; the rest passed over (priced)`: every
  action of lists 3 to 12 but the reduction's two sprites (list 12) passed over, the crack fill
  off and the softening not folded into the reduction (`rd_soft_fold.c`), the two effects of the
  lists that are not commands;
- `floor A less list 0's draws, its passes kept (priced)`, `floor B: A less the draws of lists
  0-2, their passes kept (priced)`, `floor C: B less the reduction's draws, DISPLAY's pass kept
  (priced)`: A with those draws left out at the RHI (`rhi_native.h` `rhi_bench_draw_gate`: a draw
  is not recorded where its command, the screen run's opener or the command replayed, is one
  the row leaves out; a clear command's own draws are kept), so every pass is still begun,
  loaded, cleared and stored: C is the frame's skeleton under the scene and the present;
- `floor A with list 3, the shadows (priced)`, `... with lists 3-6, the shadows and the fog`,
  `... with lists 3-6 and the crack fill`, `... with lists 3-7 and the crack fill: + the glow,
  the motion blur`, `... with lists 3-9 and the crack fill: + the aura`, `... with lists 3-10,
  the crack fill and the softening's fold` (the last is the baseline less lists 11 and 12).

**The passes.** `floor D: every list's draws left out, every pass kept, the present (priced)`
(every draw of the walk left out at the RHI, a clear command's kept; the copies and the vertex
pre-pass's dispatches stay) and `floor E: every list's actions passed over, no pass of theirs;
the present (priced)` (pinned: no pass of the lists is begun; the uploads, the vertex pre-pass and
the present remain). E, D over E (the passes' loads, clears and stores against their contents)
and the baseline over D (every draw) are a second stack.

**The staircase.** `tools/phone_report.py stair LABEL` prints these rows of a run as one table a
frame, read from the run's own CSVs: E (the present), D (every pass), A (+ lists 0-2), then each
`floor A with ...` row (+ the shadows, + lists 4-6, + the crack fill, + the glow, + the aura, +
the softening's fold) and the baseline, each the baseline plus its row's paired median
([Reading the runs](ANDROID_REMOTE.md#reading-the-runs)).

**List 0's work**, on A and on the baseline: `... list 0 untextured: no texture, alpha test or
blending (priced)` (list 0's state at the walk with TME, the alpha test and ABE off, put back at
list 1: its pixels the vertex colour alone, every covered pixel written where the alpha test
discarded some; the vertices, raster and depth test as drawn) and `... list 0 depth-only: its
colour writes masked (priced)` (FRAME.FBMSK all ones for list 0: the pipelines' write mask 0; the
pixel shader still runs where it can discard). Against A and the baseline these two price the
scene's fragment shading against its vertices, raster and depth.
`floor A, list 0 under a one-pixel scissor: its vertices and draws, no pixel (priced)` (on A
alone) sets list 0's scissor at the walk to one GS pixel at its first corner inside the target
(after each SCISSOR and TARGET command of list 0, put back at list 1): every draw of list 0 is
recorded, bound and drawn as before, its vertices shaded and its triangles binned, and almost
none of its pixels are drawn. A less this row prices list 0's raster, depth test and pixels; this
row less `floor A less list 0's draws` prices its draws, state changes, vertices and binning.

**Lists 1 and 2's work**, on A, each against A. Lists 1 and 2 are drawn after list 0 in its
pass on SCENE, with no pass of their own: the characters' blended parts (list 1) and the
scenery's blended cards and the sky (list 2), nearly every draw under the alpha test's split
(a pass that writes Z where the alpha test passes, then a pass that does not where it fails). On
the opening's lamps frames they rasterise about 30 M fragments a picture at the Pixel 4 XL's
size (counted on lavapipe at its setting), of which the depth test keeps about 7 M; on the
halls' frames about 0.1 M. The rows:
`floor A less list 1's draws, its passes kept (priced)` and `... list 2's draws ...` (left out at
the RHI as floor B's); `floor A, list 1 under a one-pixel scissor: its vertices and draws, no
pixel (priced)` and list 2's (list 0's scissor row on that list alone); `floor A, list 1
untextured: no texture, alpha test or blending (priced)` and list 2's (so drawn once, not split);
`floor A, lists 1-2 with neither depth test nor Z write: every fragment shaded (priced)` (what the
depth test saves them: about nothing if the GPU pays for a fragment the test rejects as for one
it keeps); and `floor A, lists 1-2 without their Z write, the test kept (priced: the picture
changes)` (their passes that discard and write Z drawn without the write: what testing those
fragments after the pixel costs, against testing them before it). Each form is forced from the
list's start, carried into list 2 for the two-list rows, and the lists' own state is put back at
the first list past them. A less the scissor row prices the list's raster, depth test and
pixels; the scissor row less the draws-left-out row its draws, vertices and binning.

**The loads and stores**, against the baseline: `floor: one pass more loading and storing
SCENE's colour, nothing drawn` and `... SCENE's colour, depth and stencil` (exact: their
pictures go through the picture check) begin one render pass more on SCENE after the walk's
last, LOAD and STORE on each attachment, and end it: with the row's `loaded` and `stored` MB
against the baseline (the CSV's `d_loaded_mb`, `d_stored_mb`) they give this GPU's milliseconds
per megabyte loaded and stored. `floor: SCENE's passes over their draws' boxes, meshes and DATE
draws too (priced)` (where the pass area is on: the tile-based classes) widens the pass area
(`rd_pass_area.c`, [WORK_BUFFERS.md](WORK_BUFFERS.md#the-pass-area)). The pass area covers a
pass on a target with its own depth (SCENE) whose draws are all flat sprites and shapes with a
known place or the aura's sprite; it keeps whole every pass begun with a clear and every pass
holding a 3D draw, the fog, a post sprite or a flat draw under DATE, or whose draws cover the
picture (the Pixel 4 XL's 10 s lines: about one pass a replay for each of a clear as its load, a
post sprite, a flat draw under DATE and draws covering the picture). The row gives a mesh draw
(RDC_MESH under a region test) the culler's bound of its triangles under its VU matrix (`rd_vis.h`
`rd__vis_hiz_screen_box`) and a flat draw under DATE the box of its own vertices in its scissor,
so those passes take an area where their draws leave tiles untouched; skinned meshes, grids,
particles, the shadow volumes, the fog and the post sprites keep a pass whole as before. Its
line says how many mesh boxes the scan gave.
`floor: SCENE's depth not copied for the fog, the copy the replay before took read (priced)`
(where the frame fogs) leaves out every depth copy of the walk (`rd_core.c`
`rd__depth_copy_take`: the fog's, taken at the pass begun after the shadow window or at the fog
on the copy path) once a copy of the right size is there, and the pass samples the copy an earlier
replay took: the bench replays one frame, so it holds the same depth. A copy is no draw, so floor D
keeps it; this row prices it against the baseline. Its line says how many copies it left out and
how many it took (none to read yet).

**The account.** At each frame's end, after its tables and traffic line, the bench prints the
floor's account (`port/platform/bench_plan.h` `ico_bench_floor_line`), a line a layer: the
picture from the bottom up, each layer what it adds over the nearest layer below it the run has
(its row's paired median against the baseline less that one's, the spread from the two rows'
quartiles, and the running total), closed by the baseline; then the passes (E, D, the
baseline's draws), list 0's forms against A or the baseline, the loads and stores against
the baseline, and lists 1 and 2's rows against A; each line with the passes, draws and MB loaded and stored the layer moved. The
form (the figures illustrative, not measured):

`bench: frame 1 | floor | the picture: + list 3, the shadows (A3) | adds +6.00 ms over A (+4.00
to +8.00) | 34.00 ms of 48.00 so far | passes +4, draws +23, loaded +38.0 MB, stored +40.1 MB`

Test: `rd_floor_ab` ([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

## The adreno rows

On the Pixel 4 XL (Adreno 640, SCENE 3040 x 1440) a row that drew one blended full-target draw
where SCENE's pass is open (the motion blur by the constant blend, the aura's paste in the open
pass) priced 31 to 48 ms slower than the baseline, where the floor prices each effect stage at 2
to 7 ms and a pass loading and storing SCENE with nothing drawn at nothing measurable. Those rows
change three things at once: the pass, the fixed-function blend and the pixel module (both draw
through `fx_frame_ps`, the largest pixel module of the frame, where the swap's motion blur draws
through a straight-line entry). The adreno rows (`port/render/rd_adreno_rows.c`,
`rd_adreno_rows.h`) change one thing each. `bench-run adreno` (the family `adreno`) runs them
alone beside the baseline on every kept frame; they are never in a run without ROWS or under
`all`.

| row | what it changes | exact |
| --- | --- | --- |
| the motion blur by `fx_frame_ps` in its swap's pass | the module alone: the swap's draw through `fx_frame_ps` (the same bytes as `fx_sprite_ps` for the motion blur's words) | yes |
| the constant form's motion blur, its blend off | the constant form with the fixed-function blend off: against the constant blend's own row the blend's worth | priced |
| one full-target draw in a pass of its own: a constant colour, one point load, one bilinear tap (blend on) | a pass after the walk's last on SCENE's colour, loaded and stored, one draw through `adreno_probe.hlsl` reading DISPLAY | yes |
| the same, one point load, blend off; with SCENE's depth attached | the blend's destination read; the depth attachment (test ALWAYS, no write) | priced; yes |
| one full-target draw in SCENE's open pass: constant, point, bilinear (blend on); point, blend off | the same draws in SCENE's pass open with its depth at the first of lists 4 to 7's starts that has one | yes; priced |
| LRZ ended at list 0's first draw by an empty draw | a draw writing no fragment under the depth test ALWAYS with Z write on before list 0's first draw: the frame without the low-resolution depth test in SCENE's first pass | yes |
| the same empty draw at list 2's end | its own cost (LRZ then past its use) | yes |
| lists 0-2's blended draws without their Z write | a blended draw writing Z stops the low-resolution depth's writes for the rest of the pass | priced |
| 4 layers failing the depth test at list 2's end | four full-target draws at the far plane under the depth test GREATER with no Z or colour write in SCENE's open pass: what rejecting 17.5 M fragments costs with the low-resolution depth as lists 0-2 left it | yes |
| the 4 failing layers after the LRZ-ending empty draw | the same after the empty draw of the row above: their rejection one pixel at a time | yes |
| the 4 failing layers before lists 0-2's first blended draw with Z write | the same layers just before the draw from which on the low-resolution depth takes no more writes by the rules: whether it grew after that draw | yes |
| lists 0-2's blended draws without Z write, then the 4 failing layers | the blended draws' row with the layers: what the low-resolution depth would hold had they not written Z | priced |
| the motion blur's draw by a constant colour in its pass | the motion blur's draws (its inside and four edge rects) replaced, in its own pass after its swap, by one full-target draw of a constant colour: the pass with a minimal draw | priced |
| the motion blur's draw by one load of DISPLAY; four loads of DISPLAY; one load of its snapshot | the same place, one draw through `adreno_probe.hlsl` reading the motion blur's source (DISPLAY: the picture before, at constant offsets) or its snapshot (the target before the sprite, written by the pass just before); the one-of-each probe was retired for the list 0 price entries' slots | priced |
| the motion blur's draw by its arithmetic at fixed offsets; with DISPLAY as its snapshot (the no-lerp probe retired for the list 0 price entries' slots) | the motion blur's sums (the GS bilinear of four DISPLAY texels, the lerp with the snapshot by FIX / 128) with constant offsets and weights, no position or table read; the same writing the bilinear alone; the same with DISPLAY bound in the snapshot's place (no second full-size image) | priced |
| the motion blur's inside alone, its edge rects left out | the motion blur's own entries, the four rects beside its inside not drawn (their texels not written) | priced |

"Blend on" in the probe draws is the constant blend ONE / ONE_MINUS_CONSTANT with the constant 0
over an output of 0 and the alpha masked: the destination read and written back unchanged. The
probe modules are one block each (no loop, branch or discard), made at their first draw. So a
probe row in the open pass less the same row in a pass of its own is what the open pass adds to
that work; the point load less the constant colour a texture read a pixel; the bilinear tap less
the point load the filter; the unblended row less the blended one the destination read.

The motion blur's rows price what is left of its draw's cost on the Pixel (3.5 to 4.5 ms for its
draws: its "draw not drawn, its swap kept" row takes one pass, a colour store of 16.7 MB, 5 draws
and 4.38 Mpx away, and the bench's pass and megabyte columns read the same for that row and the
motion blur off), each against the "not drawn" row and the others on the same frame: the constant
colour the pass with a minimal draw; one load of DISPLAY less that a read; four less one three
more at constant offsets; the snapshot's one load against DISPLAY's the image the pass just before
wrote against the picture before; the arithmetic at fixed offsets against
the baseline the motion blur's position and table reads and its edge draws; the arithmetic
less the same with DISPLAY as its snapshot
the second full-size image; the baseline against the inside alone the edge draws.

Lines, once a frame each: `rd: adreno: <row>: <what> (the rc bench's row; replay R; reported
once a frame)`, for example `rd: adreno: adreno: one full-target draw in a pass of its own, one
point load (blend on): adreno_point_ps drawn over SCENE 3040x1440 in a pass of its own after the
walk (list -1), DISPLAY 3040x1440 read (...)`, or `no draw: <why>` where the frame had no place
for it (SCENE's pass with its depth not open at lists 4 to 7's starts, DISPLAY not readable
inside the open pass, the walk's target not SCENE with its depth). The motion blur's probes say
`adreno_mb_d4_ps drawn over 3040x1440 in the motion blur's pass (colour alone) in place of its
draws: its source read four times (the source 3040x1440, FIX 36)`, and its inside alone `the
motion blur's inside drawn alone, 4 edge rects beside it left out (their texels not written)`.

The sheet fold's price rows (`port/render/rd_sheet_price.c`) are in the same family and run the
same way (ROWS `sheet_fold`): on the frame's longest run of stacked additive sheets (the boat's 21
fog sheets) the run not drawn, the run drawn with a 1 x 1 texture, and with its blend off; all
priced. The probe rows of one full-target draw of N taps are retired, and so is the fold they
priced, with its own rows (every form a measured loss on the Pixel 4 XL:
[RENDER_PERF_3.md](RENDER_PERF_3.md#the-boats-stacked-sheets-folded)). Lines: `rd: sheet price:
<row>: <what> (the rc bench's row; replay R; reported once a frame)`. What they decide:
[RENDER_PERF_3.md](RENDER_PERF_3.md#the-boats-stacked-sheets-priced).

Test: `rd_adreno_ab` ([TESTING_PROGRAMS_2.md](TESTING_PROGRAMS_2.md#portrendertest)).
## The vertex fetch rows

On the Pixel 4 XL the title's late phase (about 34k triangles in about 290 draws a picture) costs
more GPU time a picture on OpenGL ES than on Vulkan, where the same `vu_main_vs` reads the same
record by the same gather. The vertex fetch rows (`port/render/rd_vfetch_rows.c`,
`rd_vfetch_rows.h`, `port/shaders/vfetch_probe.hlsl`) price the ways a vertex stage can read
those words, one way a row, on a synthetic scene of their own that is the same in every row:
34220 triangles in 290 draws of 118, each draw a run of a 145 x 118 grid of quads over the target
(depth 0.5 under GEQUAL with Z write), drawn in a pass of its own after the walk on a scratch
target of SCENE's size with a depth of its own (both cleared and stored, so a tiler bins and draws
it as it does SCENE's pass). `bench-run vfetch` (the family `vfetch`) runs them alone beside the
baseline; they are never in a run without ROWS, under `all` or under `adreno`.

| row | how the vertex stage gets its words | what it prices |
| --- | --- | --- |
| `vfetch a` | the three planes as plain vertex attributes, no buffer or texture read | the floor |
| `vfetch b` | `vu_main_vs`'s reads from two storage blocks by the vertex index: the verdict word and the corner's three planes, the six flat words on corner 0 | b less a: the gather over plain attributes |
| `vfetch c` | b's reads with the record's block read through a buffer texture (`texelFetch` on `usamplerBuffer`) | c against b: the buffer texture form |
| `vfetch d` | every word of the triangle as 16 per-instance attributes (3 vertices an instance, divisor 1), the vertex buffer's offset rebound before each draw (OpenGL ES 3.2 has no base instance) | d against b: the attribute form |
| `vfetch e` | a's attributes with b's two storage blocks declared and bound, their reads behind a uniform word that is 0 at run time | e less a: a storage block's presence; b less e: the reads |
| `vfetch f` | b's reads with `vu_main_vs`'s ten outputs (three noperspective, seven flat, all highp) in place of one colour | f less b: the outputs |

Row c is offered on OpenGL ES alone and only where the start took `ICO_RHI_GL_RECORD_TEX=1`
(`port/rhi/gl/gl_es_fall.c`): the switch reads every block of the record's type through a buffer
texture, the game's own record included, so in that run the baseline and every row read the
game's record that way too. A run without it times rows a, b, d, e and f; Vulkan offers the same
five. The attribute forms carry the words as 32-bit float attributes, every word a finite float's
bits, read back unchanged.

The rows are exact: the frame's picture is the baseline's (the scratch target is never shown).
Each row's scratch picture is also read back once and hashed; every row's must be row a's (the
same triangles and colours by construction). Pipeline statistics are not read (the RHI has no such
query and OpenGL ES 3.2 has none): the vertices are said by construction, 102660 a row.

Lines, once a frame each: `rd: vfetch: <row>: <what>: 290 draws of 118 triangles (34220 triangles,
102660 vertices submitted by construction; pipeline statistics not read) in a pass of its own
after the walk on a WxH scratch target with a depth (both cleared and stored) (the rc bench's row;
replay R; reported once a frame)`, and `rd: vfetch: <row>: picture: the scratch target's WxH hash
H, N of N texels drawn (the same as row a's)`. After the frame's rows one line ranks them by the
GPU time a picture (the median of the whole picture's stamps, the row line's GPU column), least
first, each against the baseline and against row a: `bench: frame F | vfetch: the rows by GPU time
(the whole picture's stamps) a picture (median; the baseline B ms), least first: a ... ms (+x over
the baseline), e ... ms (+x over the baseline, +y over a), ... | pictures: 5 the same as row a's, 0
differing, 0 not read | 34220 triangles, 290 draws, 102660 vertices submitted a row (pipeline
statistics not read)`. Without the GPU's stamps it ranks by the picture time and says so.

What the rows priced on the Pixel 4 XL (the first room in play's kept frame, every row's picture
the same as row a's), GPU ms a picture over row a:

| row | OpenGL ES | Vulkan |
| --- | --- | --- |
| `vfetch e` (blocks bound, reads dead) | +0.01 | +0.21 |
| `vfetch d` (per-instance attributes) | +1.66 | +1.72 |
| `vfetch c` (buffer texture) | +2.78 | not offered |
| `vfetch b` (the gather) | +2.80 | +3.76 |
| `vfetch f` (the gather, ten outputs) | +4.26 | +4.42 |

The gather costs about the same on both APIs, the buffer texture the same as the storage block,
and a declared block nothing: the read form is not why the vertex pre-pass was slower on OpenGL
ES. The per-instance attribute form is priced and not built: about 1.1 ms less than the gather on
OpenGL ES (2.0 ms on Vulkan) a picture of 34k triangles, for a rewrite of `vu_main_vs`'s inputs
and every draw's vertex binding.

Test: `rd_vfetch_ab`, `rd_gles_vfetch_ab`
([TESTING_PROGRAMS_2.md](TESTING_PROGRAMS_2.md#portrendertest)).

## The reduction's per-pixel work

On the Pixel 4 XL the reduction's sprite (SCENE into DISPLAY at one texel a pixel, 4.38 M pixels
at 3042x1440) cost 4.1 to 4.7 ms where the present's plain copy over the same pixels cost 0.7 ms.
Five rows in the effects family split that work by suspect
(port/render/rd_reduce_rows.c, port/shaders/reduce_rows.hlsl). Each replaces only the reduction's
draw (by whichever entry today's bind is) on a device with dual-source blending; everything else in
the picture is the baseline's.

| Row | The reduction's draw by | Prices |
|---|---|---|
| the present's plain copy | one sample at the interpolated uv, no tint, no fold, no blend, every channel written | the floor |
| the plain copy in the reduction's pipeline state | the same body with its blend, dual source and write mask | the state |
| the plain copy by Load | the texel read by Load at the pixel plus the whole offset | the dependent read |
| the tint and fold in float | the texel by Load, the fades fold's steps and the tint in float alone | the candidate (exact: the bench checks its picture) |
| the fades draw by sprite_straight_tex_ps | today's entry with the fold's steps left out, the tint alone in integers | the fold's steps |
| under a one-pixel scissor | today's entry with a 1x1 scissor set at its bind; its pass begun and ended, SCENE bound and made readable as today | the pass and what the driver does to SCENE before it is read |
| one constant texel | the plain copy in the reduction's state, every pixel sampling one constant SCENE texel | the spread of the reads |
| a constant colour | the plain copy's outputs in the reduction's state with no texture read | the fill and DISPLAY's store alone |

Every row changes the picture (priced) but the tint and fold in float. The rows are offered where the frame
has the reduction and the straight-line entries' self-test passed. Each row's line counts the
draws it replaced (`replaced_none` where it replaced none).

How a row finds the draw: the reduction's sprite (rd_replay.c doBlurSpriteDraw) opens a window
around its own draw (rd_present_scene.c rd__reduce_nearest_begin and _end). Inside it the
sprite's DrawCB is noted (rd_pixel_plan.c rd__fill_draw_cb_extra), and the bind that later draws
that key is turned to the row's body in rd_pipeline.c rd__set_pipeline, after every other entry
turn, so the row takes the draw whichever entry today's bind is (the key's own module, the
reduction's own entry sprite_reduce_ps or a straight-line entry). The window is the reduction's
sprite whether it is read by nearest or by linear; the two rows that read by Load need the
nearest read (one SCENE texel a pixel at a whole offset).

Each row logs once that it took the draw: `reduction rows: <row>: the reduction's draw by
reduce_row_float_ps in place of a straight-line entry (case 9, read by nearest; replay N; reported
once a row)`, and once the first reason it kept today's entry: `... kept today's entry: <why>
...`. Every way a forced row can miss the draw says one: the reduction's sprite filled no DrawCB
(drawn another way), its key not sprite_ps's, a key without dual-source blending, read by linear
for a Load row, a DrawCB of neither straight-line case, a draw noted and never bound with its key,
noted and bound in different replays, a fades row on a draw without the fold, the module or
pipeline not made. A row that replaced nothing and logged no line at all never saw the
reduction's sprite (the frame drew none while it was in force).

The float form's arithmetic (port/shaders/reduce_float.hlsli): a step of the fades fold is
`cd + floor((A - cd k) / 128)` with `A = cs k + r` (r 0 or 64), the tint `min(floor(t c / 128),
255)`. Every product is below 2^24 (texels and colours at most 255, k at most 0x80 by the fold's
gate), and division by 128 is exact in binary floating point, so the float results are the
integer ones. A step applies by a factor of 0 or 1 from `step()` on the count and on the bars'
rows, so the body has no loop and no branch.

Since the float form drew the same bytes on the phone, it draws the reduction in play
(port/render/rd_reduce_float.c; [RENDER_PERF_2.md](RENDER_PERF_2.md#the-reductions-texel-function-in-float)),
so the rows above now measure against it where its self-test passed (a row's taken line names
the entry it replaced). The effects row `the reduction's draw by today's entry (not its float
bodies: Load and g in float, the identity's plain copy)` (on by default; off: `the reduction's
draw by its float bodies: ... (not today's entry)`) prices it, exact, offered where the
reduction is drawn and its self-test passed; its draws count in the CSV's replaced column (the
off row counts the draws the float bodies would have taken).

## The glow's clean-up left out

Two rows in the effects family (and the glow family) price a cut of the glow in a lamps picture
([RENDER_PERF_2.md](RENDER_PERF_2.md#the-glows-clean-up-skipped-in-a-lamps-picture)): the glow's
clean-up (two sprites of SCENE's alpha alone) left out (port/render/rd_glow_cleanup.c), offered
where the frame has the glow's paste:

| Row | The glow |
|---|---|
| the glow's clean-up (...) left out in a lamps picture whose paste rewrites the alpha: on | the clean-up's two sprites not drawn, past the self-test's verdict |
| the glow's clean-up left out in a lamps picture: off (drawn) | the clean-up drawn, as before |

Each row is exact (the cut's self-test proves the bytes on the device). Each counts what it turned
in each timed replay (`RdPerfRecord.rowReplaced`): the on row a sprite left out where the run drew
it, the off row a sprite drawn where the run left it out. A row that turned none is flagged
`replaced_none`: on a release candidate whose self-test passed the on row turns nothing (read the
off row), and a frame that is not a lamps picture turns nothing in either.

## AURA_WORK's clear pended at its first touch

Two rows in the effects family price the clear-only pass of AURA_WORK (a full-size colour pass
that clears and stores AURA_WORK with no draw, in every hall and boat picture without an aura
object): the clear the clear skip left undrawn pended at the target's first touch, where the aura's
black sprite's own clear replaces it (port/render/rd_pass_cut.c, [WORK_BUFFERS.md](WORK_BUFFERS.md)
"The clear skip"), offered where the clear skip is on and the pending's start-up self-test passed:

| Row | AURA_WORK's clear |
|---|---|
| AURA_WORK's clear pended at its first touch (no clear-only pass): on | pended at the first touch, past the self-test's verdict |
| AURA_WORK's clear pended at its first touch: off (drawn at the replay's start) | its own pass at the replay's start, as with the pending off |

Each row is exact (the self-test proves the bytes on the device). Each counts the clears it moved
in each timed replay (`RdPerfRecord.rowReplaced`): the on row a clear pended, the off row a clear
drawn at the replay's start that the pending would have taken. A frame whose replay has no lazy
clear of AURA_WORK at its start (no clear-only pass to remove) turns nothing in either. The single row beside them
(`AURA_WORK's clear drawn at the replay's start (not pended at its first touch)` or `... pended at
its first touch (the clear cut on)`) is the run's own default turned the other way.

## Frame files: every build timed on the same frames
A kept frame is a different picture from run to run (the play frame's number, the scene's
moment), so a baseline change between two runs mixes the build with the picture, and a frame
whose baseline spreads 11 ms makes its rows unreadable. A frame file puts every build on the same
bytes: `bench-save` makes the bench write each frame it keeps (by itself or by `bench-keep`) to
`remote/frames/<kind>-<frame>.rddump`, and `frame-save NAME` writes the newest frame the renderer
holds ([ANDROID_REMOTE.md](ANDROID_REMOTE.md#the-commands)); `bench-file KIND NAME` times such a
file later, on any build that reads its dump version. `tools/phone_run.py run frames-capture` takes
a set from one play-through with nothing skipped, and `run frames-bench --frames DIR` times every
frame of a set ([The host's tool](ANDROID_REMOTE.md#the-hosts-tool)). Frame files hold game data
(textures): they stay on the build host's scratch space, never in the repository
(`tools/check_no_rom.sh`).
**What a file frame is the same as.** The bench never replays a kept frame from memory: it writes
the kept bytes to `bench-frame.rddump` beside the settings, loads it as a fresh frame
(`rd_bench_frame_load`, `rd__load_frame`) and removes it. `bench-file` hands the file's bytes to
the same path (`window_bench_keep_bytes`), so a file frame is timed exactly as the frame the
bench kept when it was captured; its CSV rows carry the dump's own frame number (read from the
dump's header). The kind given to `bench-file` is the CSV's label alone: the rows a frame is
offered come from its own commands (`bench: frame 1 of 1: <kind> holds <effects> (commands of
each)`).
**What it is not.** The game's own work on the frame (the CPU's part, a live frame's uploads) is
not in it. A dump holds no target's contents (`rd_dump.c`: "Target contents are not"): the motion
blur reads DISPLAY (the picture before), the aura FEED128 or FEED_HELD, and a frame file starts
from whatever the game left in them, as a kept frame does. Each timed replay then draws over what
the replay before it left, so the motion blur's and the aura's draws do their whole work (a
full-target read and blend) on every timed replay of a file frame as of a kept one, their inputs
the frame's own earlier replays after the untimed first ones; the picture check writes the held
targets back before each compared replay ([the picture check's
history](ANDROID_DIAGNOSTICS.md#the-bench-in-a-release-candidate)) for both alike. What differs
from the game's live picture is the history's content (the frame's own picture, not the picture
before it in play). The motion blur's gather entry branches on its constants and the pixel's place,
not on the values it reads (`port/shaders/fx_mblur_gather.hlsl`), so the content changes what it
computes, not how much; the aura's entries were not read for this, so no row is marked either way.

## Held frames: the slow moments of a play-through
The bench's own picks keep one frame a scene by a fixed rule, and on the Pixel 4 XL those frames
were not where the slow seconds of a play-through were (the deja vu scene's slowest seconds ran 57
to 60 ms of GPU time a picture some 200 to 400 ticks after its kept frame). The held frames keep exactly the
moments asked for, without changing the bench: `held-at STAGE:TICK,...` keeps the frame at named
Main ticks of named stages, and `held-worst` keeps each stage's slowest picture so far, its score
the median GPU time of three pictures in a row ([Held frames](ANDROID_REMOTE.md#held-frames):
the rules, which frame the copy takes when the measured one has left the renderer's ring, what a
copy costs and when it is made, the memory bound). They are held in memory, written by `held-save`
to `remote/frames/` with `held.tsv`, and timed later as frame files (above). A held frame is not one
of the bench's kept frames: the bench's 13 frames a process, its 192 MB, its rows a frame and its
300 s cap are its own. `tools/phone_run.py run worst-capture` plays the whole play-through with the
worst mode on and pulls the frames with a `manifest.tsv` that `frames-bench` reads; `--at-from RUN`
on it or on `frames-capture` turns a run's slowest seconds into moments; `tools/phone_report.py
under RUN --frames DIR` lists a run's seconds under 30 pictures a second by stage and the frame
that covers each ([Reading the runs](ANDROID_REMOTE.md#reading-the-runs)).

## The calibration pass

**How the GPU time is measured.** A replay's GPU time (`RdPerfRecord.gpuMs`, the rows' `GPU`
and the CSV's `gpu_ms`) is the span from its first timestamp (`RD_PERF_TS_BEGIN`, after the frame
slot's wait) to its last in the order written (`RD_PERF_TS_PRESENT`, after the present's blits),
read RHI_FRAMES_IN_FLIGHT replays later (`rd_perf.c` `rd__perf_collect_gpu`). Between them each
list's end and each effect's change writes a stamp, and a replay timed piece by piece (one every
250 ms of wall time, or every replay under `[dev] perf_passes`) writes one before every render
pass (`rd__perf_pass`), so passes are bracketed only in those replays; the bench's rows read the
whole span. It is wall time on the GPU's counter: the same work run at a lower clock reads
longer, and work taken out may leave the span as it was if the clock drops with it.

**The pass.** While the bench runs a kept frame, every replay (warm-ups, timed halves, the
picture check's) ends its walk with one render pass of its own (`port/render/rd_gpuclock.c`,
called from `rd_replay.c` after the walk's last pass and the rows' passes there, before the
present's pass and the submit): a 2048 x 2048 RGBA8 scratch target cleared at its load and now stored (an earlier phone run read 0.06 ms for the unstored 1024 x 1024 form, too small to judge),
16 full-target draws of the adreno rows'
`adreno_bilinear_ps` behind `fx_rect_vs` (one bilinear tap of the renderer's 1 x 1 dummy texture
a pixel, the constant blend whose output is the target's own colour: every layer shaded and
blended), the same work every replay of every row. Two timestamps of its own bracket it (the two
indices above the pieces', outside the order the span is read from); their difference is the
replay's calibration time (`gpuCalMs`), and the picture's `gpuMs` and display wait (the stretch
from the last list's stamp to the present's list, which holds the pass) are given without it.
The pass adds one pass and 8 draws to every replay's counts, the baseline's too, so the rows'
differences are as before. In a replay timed piece by piece the walk's last piece holds it (no
piece of its own). Said once a run:

`rd: bench: calibration: every replay of the bench ends its walk with one pass of its own on a
2048x2048 scratch target (cleared and stored, so a tiler cannot drop it): 16 full-target draws of adreno_bilinear_ps (one
bilinear tap of a 1 x 1 texture a pixel, the constant blend that keeps the target's colour),
timed by two GPU timestamps of its own and taken out of the picture's GPU time (said once a run)`

Each row's line adds `| calibration 0.912 ms (0.905-0.920, n 12) |` after its wait (the figures
illustrative), and the CSV the columns `cal_ms, cal_q1_ms, cal_q3_ms, cal_n` after `flags`. A
device without timestamps, or a pass still open at the walk's end, says once why it was not
drawn.

**Reading it.** The calibration is a fixed amount of work. If the GPU's clock follows its load,
a row that leaves work out times it slower than the baseline on the same frame (the clock fell
with the load) and a row that adds work faster; if not, every row times it within the baseline's
own spread. `tools/phone_report.py rows` prints each row's `cal ms` and a line a frame:
`calibration: largest 1.500 ms (the glow not drawn (priced)), smallest 0.980 ms (one extra pass
break): ratio 1.53 over 3 rows with the baseline, the baseline 1.000 ms (IQR 0.990-1.010); GPU
clock 427-585 MHz` (illustrative). A ratio near 1 with the baseline's IQR covering every row: the
clock held; a ratio well above the baseline's spread with the knock-out rows on the slow side:
the governor absorbed the work taken out, and those rows' GPU deltas understate what they save
at a fixed clock (at the baseline's clock the row's work is about its GPU time divided by its
calibration time's ratio to the baseline's; the baseline's GPU time less that is what it saves).

**The clock's files.** At the bench's start (once a process) the app opens the kgsl files from
its own process and logs what each answered, the value or the error:

`rd: GPU clock files from inside the app: /sys/class/kgsl/kgsl-3d0/gpuclk permission
denied (errno 13); /sys/class/kgsl/kgsl-3d0/devfreq/cur_freq ...; ... the bench cannot read the
clock: the calibration draw's time stands for it (Android gives an app no API that names the
GPU's clock)` (the answers illustrative: the phone's are not known yet). Where `gpuclk` or
`devfreq/cur_freq` reads, every replay samples it when posted (`rd_bench_run.c` `post`), and
`gpu_busy_percentage` where that reads; the row line adds `| GPU clock 585 MHz | GPU busy 80 % |`
(medians) and the CSV `gpu_mhz, gpu_busy` (-1 not read). The sample is the clock while the GPU
runs the replays before the one posted (two in flight), so it is the row's neighbourhood, not
the replay itself.

**Off.** On by default in the window's bench; rd_replay_tool's bench draws it only with
`ICO_RD_BENCH_CAL=1` (the host's lavapipe runs keep their length), and `ICO_RD_BENCH_CAL=0` turns
it off in both (tests only: no config key). Test: `rd_gpuclock_ab`
([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)), `rd_gpuclock`
([TESTING_PROGRAMS_RENDER.md](TESTING_PROGRAMS_RENDER.md)). Why and what an app can do about the
clock: [RENDER_PERF_3.md](RENDER_PERF_3.md#does-the-gpus-clock-follow-its-load).

## Platform switches for one start

Switches below the renderer (the swapchain, its images, the depth format) need a fresh start: the
swapchain and the device are made once. The phone tool selects them with `run ... --env
NAME=VALUE` ([ANDROID_REMOTE.md](ANDROID_REMOTE.md#the-hosts-tool)): the game takes them from
`<files>/remote/env.txt` before the renderer starts, for that start alone, a line each in the log.
They are measurements, not settings (no config key). A price is two runs of one plan on one build,
one with the switch and one without, at one thermal state (the gate), compared by the picture
rate and the GPU lines in play (`tools/phone_report.py`); the bench's rows do not see them, since
both halves of a row run on the same swapchain.

| `--env` | What it changes | The picture | The log says |
| --- | --- | --- | --- |
| `ICO_VK_PREROTATE=0` | the swapchain in identity: the compositor turns every image (the phone held sideways reports a turned surface) instead of the present's last pass turning the picture into images made in the surface's own turn (the default) | the same | `rhi_vk: surface transform 0x2 (offered 0x...): presenting with identity, the compositor rotates ([dev] prerotate = false, ICO_VK_PREROTATE=0)` and the swapchain line's `pre-transform 0x1` |
| `ICO_VK_SWAP_FIFO=1` | FIFO at the fewest images from the first swapchain (as the FIFO fallback), whatever vsync and the mailbox preference ask | the same picture; the pacing may differ | the swapchain line's `present mode fifo (vsync on, fifo asked (ICO_VK_SWAP_FIFO=1))` |
| `ICO_VK_SWAP_USAGE=attach` | the swapchain's images made with the colour attachment usage alone (not the two copy bits), while the picture is turned into them (no copy reads or writes them then); Android turns the usage into the buffers' gralloc usage, which the driver may read to pick their layout | the same; a copy asked of one is refused with a line instead (a state picture or photo from an unturned output) | the surface facts line's `the images' usage 0x10 (the colour attachment alone: ICO_VK_SWAP_USAGE=attach)`; a refusal `rhi_vk: a texture copy refused: the swapchain's images have the colour attachment usage alone ...` |
| `ICO_RHI_GL_SWAP=0` | OpenGL and OpenGL ES with Vsync On: the swaps at interval 0, the port's own pacing as on Vulkan's mailbox (the present reported as mailbox, the fence waits not counted as the display's) | the same pictures; they may tear where the driver takes the 0 (the EGL config's range line says whether it can) | `rhi_gl: ICO_RHI_GL_SWAP=0: swap interval 0 asked with vsync on in the settings, the port's own pacing (presents reported as mailbox, the fence waits not the display's); the interval the driver took 0` |
| `ICO_PACE_GL_SWAP_GPU=0` | OpenGL and OpenGL ES: the swap's wait read as the presents behind again (half a refresh or more holds the further presents on the paced path and plans the next picture's reads after the picture before's fence), not as the GPU's wait on the picture before that the slot ahead's plan holds; the pull-back of the pipe's newer GPU end stays | the same pictures; the pacing may differ | `window: step rule: ICO_PACE_GL_SWAP_GPU=0 (a release candidate's switch): OpenGL's swap's wait read as the presents behind, as before (...); the pipe's newer GPU end still pulled back at each idle ask` |
| `ICO_RHI_GL_L3_DEPTH=invalidate` | OpenGL and OpenGL ES: at every render pass's end, the depth and stencil the pass loaded and none of its draws wrote invalidated, so a tile-based GPU does not store them back (list 3's pass is the one it is for) | may change: the invalidated contents are undefined to a later reader on a driver that drops them; priced only | `rhi_gl: ICO_RHI_GL_L3_DEPTH=invalidate: a pass's depth and stencil, loaded and not written by its draws, invalidated at its end (...); N passes so far (depth D, stencil S; the first, then every 1000th)` |
| `ICO_RHI_GL_TEXTURES_FIRST=1` | OpenGL and OpenGL ES: the texture uploads and the fog's table recorded before the meshes and the VU pre-pass, the order Vulkan takes on a tile-based phone | the same (the pre-pass reads no texture) | `rd: ICO_RHI_GL_TEXTURES_FIRST=1: the texture uploads and the fog's table recorded before the meshes and the VU pre-pass on OpenGL, the wide scopes' order (the same bytes drawn; reported once)` |
| `ICO_RD_GL_LEAN=0`, `=paste`, `=volumes`, `=composites` (comma-separated) | OpenGL and OpenGL ES: the lean entries Vulkan takes (the glow's paste by `fx_paste_ps`, the shadow volumes by `date_clear_ps`, the shadow composites by `sprite_comp_ps`, all three the default there, each behind its own start-up self-test) named instead; `=0` (`off`, `none`) none, the A/B of the default; each unit alone in any build by `ICO_RD_PASTE_SPEC=0`, `ICO_RD_VOLUME_FS=0`, `ICO_RD_COMP_SPEC=0` | the same bytes where each self-test passes (it refuses the unit otherwise) | `rd: gl lean: OpenGL ES makes the lean entries made under Vulkan for: ... (ICO_RD_GL_LEAN=0; each behind its own start-up self-test)`, then each unit's state line and its 10 s line (`window: shadow volumes: ...`, `window: composites: ...`, `window: paste: ...`) |
| `ICO_RD_TWEEN_SHADOW=skip` | the pictures between ticks (not a tick's first) draw no shadow window: list 3's reset, volumes, count, levels and composites not drawn | no shadows on those pictures; priced only (the most keeping the shadow between ticks could save) | `rd: ICO_RD_TWEEN_SHADOW=skip: frame F's picture between ticks drawn without list 3's shadow window (N actions: ...)` once, and the perf ticks line's pricing clause (below) |
| `ICO_RD_TWEEN_SHADOW=hold` (`hold-any`, `hold-sabotage`) | the later pictures of a tick whose camera is the first picture's to the bit composite the shadow levels the tick's first picture drew: list 3's reset and volumes not drawn, the count and the three level sprites skipped at the replay, the composites drawn as ever with the first picture's boxes and rectangles ([RENDER_PERF_4.md](RENDER_PERF_4.md#the-pictures-between-ticks-the-held-shadow-levels-and-the-stub-warp)); `hold-any` on every later picture, the camera moving too; `hold-sabotage` the self-test's held levels taken as empty, so it must refuse. The blind test flips `hold` (row `tweenhold`) and `hold-any` (row `tweenholdany`) at run time, a flip taken at the next tick's first picture ([PICTURE_GATE.md](PICTURE_GATE.md#the-blind-test)) | the same bytes where nothing casting moved; a moving caster's shadow is the tick's first picture's (with `hold-any` under a moving camera every shadow lags); behind its start-up self-test | `rd: tween hold: self-test passed: ...` (or `failed: ...; the hold refused for the run`), `rd: tween hold: frame F's picture between ticks drew the shadow levels of the tick's first picture (replay R): ...` once, the first refusal's reason once, the 10 s clause `interp: between ticks; tween hold: N pictures between ticks with the tick's shadow levels, M drew the window (no record ..., camera ..., window ..., self-test ..., blind arm A ...), K first pictures; self-test passed`, and the perf ticks line's pricing clause |
| `ICO_RD_VOLUME_PAIRS=all` | every shared pair of the shadow volumes' side quads left out (the form release candidates drew before the exact one: pairs cut along different diagonals left out too), instead of the exact pairs alone (`port/render/rd_volume_pairs.h`) | not the same bytes: the stencil differs in the slivers where the stored depth lies between the two quads' depths (298 samples on one lamps frame, [RENDER_PERF_4.md](RENDER_PERF_4.md#the-shared-side-quads-made-exact)); behind its start-up self-test's bound, else drawn as the exact form. The blind test flips it at run time (row `pairsall`; with `hold-any` together, row `v124pic`) | `rd: shadow volumes' shared side quads: on (ICO_RD_VOLUME_PAIRS=all, every shared pair, not exact; self-test passed: ... every shared pair (N left out): T texels apart across (the bound B), 0 in front or behind, within)`, `... first strip cut, frame F: ...` once, and the 10 s `window: volume pairs: ... every shared pair, not exact ...` |
| `ICO_RD_TWEEN_WARP=stub` | a tick's first picture copies SCENE's colour and depth at list 11's start (its pass ended there); its later pictures replay lists 0-10 as nothing and draw SCENE from the copy by one full-size pass that re-projects it by the camera's change (`tween_warp_ps`), then lists 11-12 | wrong wherever something but the camera moved (a price): no object's motion, the fog's sheets, halos and particles as the first picture drew them, disocclusions not filled, list 11's depth not the scene's | `rd: tween warp: frame F's first picture: SCENE's colour and depth copied at list 11's start ...` and `rd: tween warp: frame F's picture between ticks: lists 0-10 not replayed, SCENE drawn from the tick's first picture's copy by one full-size pass ...` once each, the 10 s clause `...; tween warp: N first pictures copied SCENE, M pictures between ticks drawn by the warp, K replayed (no copy ..., no pipeline ...)`, and the perf ticks line's pricing clause |
| `ICO_VK_FAKE_D24S8=1` | the scene's depth-stencil as D24_UNORM_S8_UINT (4 bytes a pixel) instead of D32_SFLOAT_S8_UINT (a float depth and a stencil plane); the sampled depth (the fog) then reads a copy first (`rd_core.c` `rd__sampled_depth`), work the default does not have | may change: 24-bit depth has less precision than the float depth the game's depth is compared in; priced only | `rhi_vk: depth-stencil: D24S8 in use (ICO_VK_FAKE_D24S8) ...` and the facts line's `(in use D24S8)` |
| `ICO_RD_GLASS_PACED=1` | the display's times chained (each present an id and a desired time of 0, any time) and read back in every present mode, not only with pictures as made, so the on-glass line ([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#the-on-glass-line)) measures the paced pictures too (Frame rate 60 with vsync on: the drawn rule `the present clock`): how many refreshes each picture was on screen and the content's speed there | the same; nothing aimed or held | `rd: ICO_RD_GLASS_PACED=1 (a release candidate's switch): the display's times chained (any time) and read back in every present mode, ...` once, then the 10 s `window: on the glass in 10 s: ...` line after the evenness line |
| `ICO_RD_PIN_COMPAT=default` | the frame rate pin's ask (`window_display_rate.c`) made with the default compatibility instead of as a fixed source. The Pixel 4 XL kept its panel at 90 Hz under the 60 Hz ask: its surfaceflinger dump in play shows the game's layer voting `60.00fps ExactOrMultiple OnlySeamless` with the display's primary range `[90.00fps 90.00fps]`, and Android 12's refresh rate selector lets only a focused layer's ExplicitDefault or ExplicitExact vote score a rate outside a primary range of one rate (`RefreshRateConfigs.cpp`, `getBestRefreshRateLocked`); the fixed source votes ExactOrMultiple | the same pictures; the panel may run at the asked rate while the pacing keeps the rate SDL read at the start | `window: frame rate pin: ICO_RD_PIN_COMPAT=default (a release candidate's switch): each ask made with the default compatibility, not as a fixed source` once, and in every 10 s block `window: display refresh as Android reports it: 60.00 Hz (ICO_RD_PIN_COMPAT=default, a release candidate's switch)`; the run's surfaceflinger dump says the mode and the layer's vote |
| `ICO_RD_PACE_EVEN_PROBE=1` | with the even cadence on (`ICO_RD_PACE_EVEN=1`, pictures as made: Frame rate Uncapped, vsync off), N held makes the GPU's clocks go down in the idle it leaves, and the GPU's time measured there does not fit N - 1 refreshes, so N never comes down: the Pixel 4 XL on a 90 Hz panel held three refreshes a picture (30 a second) the whole run, the first room's GPU work 25.2 ms a picture against 18.8 ms in the same room as made or paced, where two refreshes need 22.3 ms. Where the GPU's time is within 1.40 times N - 1 refreshes, N - 1 is tried for 1 s after 4 s at N; kept where the GPU's time then fits, else N again and the next trial twice as far off (at most 64 s) (`port/render/rd_pace_even.h` `RD_PE_PROBE_SHARE`) | the same pictures, shown for fewer refreshes each where the trial is kept; a trial that goes back shows its pictures late for up to 1 s | `rd: ICO_RD_PACE_EVEN_PROBE=1 (a release candidate's switch): the even cadence tries one refresh fewer a picture ...` once, and the on-glass line's even cadence clause `; one refresh fewer tried T times (ICO_RD_PACE_EVEN_PROBE=1), kept K, gone back B` with its `N refreshes a picture (the last; F a second)` |
| `ICO_RD_PANEL_RATE=1` | under a number (Frame rate 60) the game paces by the rate Android reports where it is the rate the frame rate pin asked (`display_refresh_pick_pinned`), not SDL's start rate: the Pixel 4 XL's panel moved to 60 Hz under the pin's ask (its surfaceflinger dump `Current mode: ... fps=60.00`, the display's refresh read back 16.70 ms) while the game paced and logged 90 Hz. A rate the ask did not name (a touch boost) keeps SDL's; the vsync lock and the present mode stay as decided when the settings were applied | the same pictures; the pacing's period and the logs' refresh the panel's | `window: frame rate pin: ICO_RD_PANEL_RATE=1 (a release candidate's switch): ...` once, the 10 s `window: display refresh: 60.00 Hz ...` line, and the on-glass line's gaps clause without the game's refresh (named only where it is off the display's) |

Every start also logs the surface's facts once (and again when the images' usage changes), read
only:

`rhi_vk: surface facts (read only): composite alpha offered 0x8 (inherit only (the system's window
decides whether the picture is opaque)), asked 0x8; the images' usage 0x13 (colour attachment and
both copies), offered 0x9f; images 5 (the surface's least 2, most 64); current extent 3040x1440,
transform 0x2 (offered 0x10f); offered: VK_QCOM_render_pass_transform no, VK_KHR_incremental_present
yes, VK_KHR_shared_presentable_image yes, VK_EXT_swapchain_maintenance1 no; depth-stencil D32S8
attachment yes sampled yes, D24S8 attachment yes sampled yes (in use D32S8); lazily allocated
memory yes` (the figures illustrative: the phone's are not known yet).

The compositor's side (whether the game's layer reaches the display as an overlay plane or is
drawn by the compositor's GPU) is read by `phone_run.py surfaceflinger` and, once in play, by
new-game-through ([ANDROID_REMOTE.md](ANDROID_REMOTE.md#the-hosts-tool)). Why each switch and what
the code does today: [RENDER_PERF_3.md](RENDER_PERF_3.md#the-platform-below-the-renderer).

## The rate loop's lines: the tick split and the OpenGL ES swap interval

Three lines (the first with its pricing clause under a pricing form) a play-through at 45 shown of 30 ticks is read by, on Vulkan and OpenGL ES alike
(the figures illustrative):

| line | where, when | what it decides |
| --- | --- | --- |
| `window: perf ticks: stage 3 play: a tick's first pictures 300 (GPU work 30.1 ms a picture, median 30.05 ms, 298 timed; picture time 33.4 ms, median 33.35 ms, 299 with one), the pictures between ticks 150 (...); 0 shown with no alpha (...) left out; ...` | `rd_perf_tick.c` through `window_perf_rank.c`, once a 10 s block after its split lines; none in a block with no picture with an alpha ([RENDER_PERF.md](RENDER_PERF.md#the-tick-split-line)) | a tick's first picture against the pictures between ticks: GPU ms (span less the display wait) and picture ms (start to the next shown picture's) apart, so a cut on the pictures between ticks is priced at its share; `tools/phone_report.py rate` sums it per scene |
| `...; the pricing forms between ticks: 150 of the pictures between ticks without list 3's shadow window, 0 drawn as the stub, 0 with the tick's shadow levels held; 0 of a tick's first pictures took the stub's copy; picture time spread: a tick's first pictures 10th percentile 30.05 ms, 90th 36.65 ms; the pictures between ticks 10th percentile 15.05 ms, 90th 25.05 ms` | the perf ticks line's end, in a block where a picture took a pricing form (`ICO_RD_TWEEN_SHADOW=skip` or `hold`, `ICO_RD_TWEEN_WARP=stub`; `RdPerfRecord.tweenPrice`) | how many pictures between ticks took the form (and how many first pictures paid the stub's copy), and each side's picture time spread, against a run without it: an even alternation of a dear first picture and a cheap one between shows as two narrow spreads |
| `window: OpenGL ES swap interval range of the EGL config: min 0, max 1 (EGL_MIN_SWAP_INTERVAL, EGL_MAX_SWAP_INTERVAL); the interval in force 1` | `window_gles.c`, once each time an OpenGL ES context comes up (the start, a switch); `eglGetConfigAttrib` through SDL's EGL loader. `... swap interval range: not read (<why>); the interval in force N` where the context is not through EGL, SDL names no config or the attributes are refused | whether the driver offers an interval of 0 (no vsync) at all: a 0 asked of a config whose min is 1 is held at 1 |
| `rhi_gl: swap interval 1 asked: taken; the interval in force 1` | `gl_swapchain.c`, after each `SDL_GL_SetSwapInterval` (a swapchain made, vsync changed) whose interval asked, answer or interval read (`SDL_GL_GetSwapInterval`) differs from the last line's; `... not taken; ...` or `the interval in force not read (<SDL's error>)` | the interval the swaps run at after the change: with Vsync off in the settings it says whether 0 was taken |
