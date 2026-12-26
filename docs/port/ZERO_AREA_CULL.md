# The zero-area cull and the discard-free twins

Two of the [triangle pre-pass](PIPELINES.md#the-vertex-and-triangle-pre-passes)'s parts on their own
page: the triangles without area dropped, with its timing in play, and the twins of the pixel
shaders that discard nothing.

## The zero-area cull

A triangle whose closed edges hold no sample point of its target draws nothing: no fragment, no
depth, no stencil. The rule stage's zero builds (`port/shaders/vu_tri.hlsl` with `ICO_VU_ZERO=1`:
`vu_tri_rule_zero_pre_vs` and its batch, store and compute builds, the vertex shader id
`RD_VS_VU_TRI_RULE_ZERO`) mark such a triangle `VU_TF_HIDDEN | VU_TF_ZERO` in its slot A, and every
reader of the slot culls it as a hidden triangle (`vu_tri_verdict`: the early return of [The drop
verdict first](PIPELINES.md#the-drop-verdict-first), the index compaction's filler). No vertex feeding
changes; a culling entry's draws take the mesh's original index list (below). `port/render/rd_vu_zero.c`, `rd_vu_zero_run.c` and `rd_vu_zero_selftest.c` hold
the CPU's side (`rd_vu_zero.h` says it all), `port/platform/vu_zero_mark.c` the install's mark.

Nothing of it reaches a device that does not try it:
- Every module of the build without the cull is the same module byte for byte (`ICO_VU_ZERO` 0
  leaves `vu_tri.hlsl`'s statements as they were). The zero builds have names of their own, are
  left out of the start's modules (`rd__gpu_init`, the record's and the batches' sets, the shader
  plan) and of the pipeline cache file's name, so a device keeps the cache it had.
- The renderer makes one zero build, the one its record mode and batches take, and its one
  pipeline, only when it tries the cull: in the start-up self-test, before the start-up set, never
  inside a picture. The record buffers are copyable only while the self-test reads them back
  (made again at the self-test's small size before and after it, before the play record is made).

The test, exact by construction:
- The sample points are the target's texel centres. The exact viewport (`rd__frame_group_ex`,
  `setViewport`) puts them on the GS's 1/16 grid at a whole-number scale: in sixteenths of a
  texel, `U = gx * sx + kx` and `V = gy * sy + ky` are multiples of 16 there. The CPU works the
  offsets out from the target, its scale, the Full pixel crop, the field's half line and the
  viewport's power of two (`rd_vu_zero_word`); the zero build's draw gets them in `vu_tri.w`. While
  the cull is on every entry's rule stage takes the zero build (an entry without a word skips the
  test), so the pre-pass's batches, draws and dispatches are the ones it had; the one pipeline more
  is the draw pattern tables' only change (`mali`, `desktop`: `pipelines` + 1).
- The test runs where every corner is drawn at its GS position: clip mode none without the wrap,
  the region rule's exact verdict, the scissor mode's code 1, the exact viewport, the GS grid
  (not `ICO_RD_VU_OFFGRID`), no jitter.
- The triangle is grown by 2 sixteenths of a texel each way (`ICO_VU_ZERO_GROW`): more than a
  GPU's sub-pixel snap moves a corner (at least 4 bits on every API) plus the viewport's float
  steps. The closed, grown triangle holds every point the GPU's own triangle can cover under any
  fill rule. A triangle of no area is tested by its grown box alone; a box of more than 4 sample
  points a side is kept untested.
- Integers only, every product exact, within the vertex-shader envelope (no loop: the 16 points
  are written out; signed tests as `>=` and `==`).

An entry gets a word only where every reader of its slots is a draw on its own target,
single-sampled: not with an MSAA setting, not on WORK2 (the lamps' pass there may be
multisampled), not a skinned entry (the skin check's twins), not one the velocity pass reads, not
a probe; and only where the mapping is proven (a whole-number scale from 1 to 15, no jitter, the
GS grid). Its draws keep the mesh's original list: a value of the shared vertices' list is drawn
for other triangles too (counted, `shared lists given up`). A draw of a marked entry in a
multisampled pass all the same turns the cull off for the run and writes "failed".

The ways back, each logged, none written to the settings:
- The install's mark (`logs/vu-zero-mark.txt`, `port/platform/vu_zero_mark.h`, a record), each word with
  the version that was running: "trying" is written and synced before the zero build is made,
  "counting" when the self-test passed, "on" after 250 pictures drawn with the cull, "failed" when
  the zero build could not be made, the self-test refused it or a culling draw met a multisampled
  pass. A refusal by the settings (no
  lattice for SCENE: MSAA, a scale that is not a whole number, jitter, the vertices off the grid)
  comes first and writes nothing: the cull is not tried in that run and a later run whose settings
  allow it tries. The mark is a record of the run, never a gate: the next start logs one line
  (`ico_pc: the previous run: zero-area cull: ...: a record of that run, not a gate: tried
  again`), removes the file and the cull runs its self-test again, whatever the stage, the
  version or how the run before ended ([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md)).
- The start-up self-test, after the pre-pass passed its own: a mesh of cases at SCENE's own
  sample points (inside a cell in both windings, a corner on a point, an edge through one, no area
  between points and through one, a big one, one within the margin, a sliver too wide, the
  target's left and top edges) drawn at codes 34 and 32. The GPU's flag of every triangle slot must
  equal the CPU's answer, the culled count the CPU's from the corners it placed, and the picture
  with the cull the picture without it byte for byte. Anything else, the zero build missing, an
  answer not read back or a device error: off for the run (still off when the renderer is made
  again in the process), the mark "failed", the module and its pipeline released and the record
  buffers made again as without it.
  `rd: VU zero-area cull: on (self-test: C of S triangle slots culled as the CPU answers, code
  34 and code 32, pictures byte for byte; lattice 0x11100) on SCENE 688x512 at 688x512 texels in
  T ms`, or `off for the run (self-test: <reason>)`; then `rd: VU zero-area cull: on|off, N modules
  of it made, P of its pipelines alive`.
- A start after one that lost the graphics device or whose driver hung: off for this start, on
  every device (`ICO_LOSS_ROW`; on a phone that start keeps the VU pre-pass, which goes only from
  the second lost start in a row). A
  watchdog end turns off the cull alone (the mark above), never the pre-pass.
- No record is read back in play: once the self-test passed, nothing new runs on the GPU but the
  zero build where the build without it ran.

The 10 s VU line's clause (`rd_vu_zero_text`): `; zero-area cull: D draws a picture culling, T
triangles in culling draws (how many it removed is not measured); refused a picture: velocity a,
...; shared lists given up a picture: g`, or `; zero-area cull held|off (why)`: T counts the
triangles the culling draws carry, not the ones the cull removed. `rd_replay_tool --stats`: `stats: VU zero-area cull on|held|off
(why): C of S triangle slots culled over P pictures checked, M differ; D draws culling (T
triangles, G shared lists given up); refused: ...; zero-area modules made N`. The tests' switches:
`ICO_RD_VU_ZERO` and `ICO_RD_VU_ZERO_SABOTAGE` ([TESTING.md](TESTING.md#environment-switches)).
Whether a GPU spends time on triangles that cover no sample point depends on its tiler, which no
test here measures: the device measures it itself, below.

## The zero-area cull timed in play

The cull is exact, but its cost is the device's: its rule-stage build is larger than the build
without it, and a culling entry's draws give up the shared vertices' list. Once the cull is on
(its self-test passed, its mark allows it), the game times it once a session, early in play, and
keeps the faster arm for the whole session (`port/render/rd_ab.c` the judge, pure;
`rd_ab_run.c` the renderer's side; `rd_ab.h` and `rd_ab_run.h` say it all). The judge takes
subjects: the cull is the first (`RD_AB_ZERO`), the discard-free twins' proven classes the
second (`RD_AB_NODISCARD`, [below](#the-discard-free-twins)), the fast pixel build the third
(`RD_AB_FASTPS`), the twins' camera rule class the fourth (`RD_AB_ND_CAMERA`, below); one is on
trial at a time, the others at their verdict (or with it, before their own). The registry has
room for five (`RD_AB_SUBJECTS`); a subject is one row of `rd_ab_run.c` `k_subj` (its name, its
ledger row, whether it may be tried) and its value in `rd_ab_run.h`.

- **Two arms, both paths the device already runs.** With the cull (the arm "on", the default) or
  without it ("off"): a replay at the off arm gives no entry a lattice word (refused for the
  `trial`, counted in the 10 s VU line's refusals) and its rule stage takes the build without the
  cull for every entry, so its draws keep the shared vertices' list. Nothing new reaches the
  GPU: the build without the cull and its pipeline are the ones the pre-pass ran before the cull's
  self-test, and the picture is the same on both arms (the cull is exact; `rd_ab_zero_ab` shows it
  byte for byte).
- **The arm is chosen when the replay's record starts** (`rd__perf_begin`) and kept in the
  record (`RdPerfRecord` `abTrial`, `abSeq`, `abStage`, `abOff`, `abUsed`), so its GPU span, read
  back frames later (`rd__perf_collect_gpu`), is judged as the arm it was recorded with however
  many pictures are in flight.
- **One verdict a subject a run, timed in scenery.** A trial starts after 2 s of game scenery in a
  stage (the scene ledger's stage switch gives the stage; the scenery's start, past the fade and
  the stage's first pictures, starts the 2 s), once the subject had work in that stage (the cull: a
  target with a lattice word) and only while it has no verdict this run, the subject with the
  fewest trials begun this run first (the registered order among equals), so a subject with no
  trial yet goes before the retry of one that had one; at most 12 trials a run, a trial the
  scenery ended not counted.
  Scenery is the window's layout kind (`port/platform/window_scene.h` `SceneKind`, the perf scene
  line's words): `play` or `scene` (a cutscene's layout; a movie, also `scene`, has no work for
  either subject), passed by `window_perf_rank_step` through `rd_ab_scenery` into the pure judge
  (`rd_ab_set_scenery`); the title, the logo (`other`), the pause and options menus and the memory
  card's pages never time. The boot logo and title's stage (`region.h` `stage_title`, the stage
  the perf lines name `logo`) never times whatever its layout (`rd_ab_scenery_of`): with Skip the
  opening on it sits on the scene layout for about 2 s, and issue 179's report showed the cull
  timed there. When the scenery ends during a trial (a menu, a movie, back to the title) the trial
  ends with no verdict, whatever its pairs, and no mark for the stage; the subject is timed again
  2 s into the next stretch of scenery (the same stage too) while trials are left. Such a trial
  does not count toward the 12, so pauses during trials never use the cap up and keep the
  subjects registered last untimed; what bounds the retries is the 2 s of unbroken scenery each
  one waits for again, one trial at a time, so a stretch of play or a cutscene starts at most one.
  The subject's own trial count (the stats line, the ledger's `trials run`) still counts it. On a new game the first timed stage is the opening's cutscene (stage
  41, `scene (op2)` in issue 179's report, about 46 s long), so the answer is in before the boat
  (stage 42); on a loaded save it is the save's stage once it plays (stage 11 `play (st04a ...)`
  in the owner's Pixel log). The twins have work only in some scenery: their one trial is
  the first scenery stage where they have work, which may come later than the cull's.
  Its replays, keep frames left out, alternate with, without, without, with (a drift of the
  content cancels).
- **A pair** is the trial's replays 2k and 2k+1, both read back with GPU times, both with the
  cull's work, their pre-pass vertices and VU triangles within 10 % of each other; a pair with a
  span over twice the trial's running median (the last 64 spans, the stage's own before the trial
  included, at least 8) is dropped and counted: the boat scene's stalls run at about half the
  rate of the stretches between. Its measure is `ln` of the scene's GPU work over the work with
  the cull, against the same without it. The scene's GPU work is the record's span less the
  present's pass and the display wait before it (`rd_ab_scene_ms`: `gpuMs - gpuDisplayWaitMs -
  gpuPresentMs`): on a Mali the wait for the window's image shows inside the present pass, so a
  picture that finishes sooner would wait longer there and the saving would vanish from the whole
  span. Both arms write the same stamps (the arm changes the pre-pass and the lists' draws, never
  which stamps a replay writes), so the measure is the same quantity on either; a replay with no
  scene work left is not measured.
- **The verdict**: at 8 pairs all one way with the median at least 2 % that way (the early
  verdict: a clear difference costs at most 8 pictures on the worse arm); else at 32 pairs, on when
  the median pair is 2 % or more cheaper with the cull and 22 of the 32 are cheaper with it, off
  otherwise (no difference: off, the path without the cull). It is the run's one answer: every
  stage after it takes that arm and the subject is never timed again in the session. Before it,
  the subject runs with it. No verdict: fewer than 16 pairs after 600 trial replays (no more
  trials in that stage), or the stage ended or the subject was turned off before a verdict: not
  an answer, so the subject is timed again in the next stage of scenery while trials are left;
  with 16 to 31 pairs at either end, the verdict on those pairs (22 of 32 scaled).
- **The cost of a trial** is bounded: at most 300 replays without the cull (half of 600), eight
  with a clear difference. A picture at the off arm is not one drawn with the cull for the mark's
  count, and a verdict "off" writes nothing to the mark.
- **The ways back**: the cull's own self-test, and in play its one fault (a culling
  entry's draw in a multisampled pass, `rd__vu_zero_fault_msaa`; nothing is read back in play),
  still decide whether it is used at all, and a cull that is held or off is never put on trial. A device lost
  at a replay's start, or a record with the GPU's own sign of a reset (`rd_perf_clock.h`
  `rd_perf_reset_why`: stamps of finished work unwritten, a picture's first list run twice, or its
  clock begun again while it had work, but on a virtual graphics device), stops every trial and leaves every subject at its off arm for the
  run, logged once. A hang or watchdog end ends the run; the next start's loss ladder and the
  mark take it from there.
- **A renderer made again** (a Graphics API switch, the one path that makes it again: `rd_resume`
  from `ico_window_reopen`; `rd__ab_renderer` from `rd__vu_prepass_init`, the second renderer of
  the process on; Android's background does not make it again): a trial running ends
  unjudged, every verdict is forgotten (another backend or device is another answer), each subject
  is timed once more by the same rule, and a record the earlier renderer drew is not measured (the
  record's `abEpoch`). The trials already run still count toward the 12. Logged: `A/B: the
  renderer was made again (a Graphics API switch): every verdict forgotten, each attempt with it
  until it is timed once again on this renderer`.

The rate requirement (`rd_ab` test, a GPU-bound stream at a 40 ms tick, 60 s; pictures of 33,
37.5, 48 and 60 ms; the cull saving or costing 3, 5 or 10 %; one stage, four stages of one
effect, and four stages whose effect changes sign each stage), restated for one verdict a run:
the rule's target is the arm the two fixed-arm runs show faster in the first stage (where both
present alike there, the arm the judge chose), kept for every stage. The judge's pictures are at
least the target's less the pictures its undecided time cost (its pictures on the other arm
before the verdict and in the trial, at the two controls' rates), less 1; after the verdict the
same as the target's over the same span, within 1; and, for the streams of one sign, at least
the worse fixed arm's. A stream that flips sign makes the two fixed arms all but equal over the
60 s, and the rule keeps the first stage's faster arm everywhere, which there can be the worse
fixed arm less its own trial (48 ms, +10 % first: 1245 against the fixed arms' 1250 and 1262);
the target bound holds it. The bound is not a constant: a cull that costs 10 % at 48 ms gives up
5 pictures, all of them in the first timed stage.

The lines (`rd: ` before each):
- At the start, after the cull's own line: `A/B: the in-play judge; may try: zero-area cull; each
  attempt timed once a run, in the first stage of play or a cutscene (not the title, the logo, a
  menu or a movie) where it has work, 2.0 s into it, ...` with every constant, or `not tried (off
  here): zero-area cull`.
- One a trial: `A/B: zero-area cull, stage 42: 32 pairs, with it 1.62 ms, without 1.55 ms of
  the scene's GPU work (the present and its display wait left out) a thousand vertices and
  triangles (the median pair 4.3 % dearer with it, 25 of 32 cheaper without), 3 dropped by a
  long picture, 0 by unequal work: off for the rest of the run, every stage` (`8 pairs (all one
  way: the early verdict)` for the early one), or `A/B: zero-area cull, stage 42: no verdict (600
  replays, 11 pairs; 30 dropped by a long picture, 4 by unequal work, 120 replays not measured):
  with it until it is timed again in another stage` (`the stage ended`, `the attempt was turned
  off`: `... in the next stage of play`; `the scenery ended`: `... in the next stretch of play or
  a cutscene`).
- `A/B: every trial stopped for the run (the graphics device was lost): each attempt at its off
  arm from here (zero-area cull)`; `A/B: 12 trials run, the most a run: an attempt not timed yet
  stays with it`.
- The attempt ledger's row, the run's totals in every block: `the zero-area cull timed in play on
  N verdicts with it so far (M without it; T trials run)` (one verdict a run, so N and M are 0 or 1
  but after a renderer made again); the window's compare line counts the
  block's pictures drawn at an off arm: `(K keep frames; J without an attempt, timed)`.
- `rd_replay_tool --stats`: `stats: A/B (the judge|on|off|alt): zero-area cull: N replays with it,
  M without (T trials, S stages on, F off)`.

The tests' switches ([TESTING.md](TESTING.md#environment-switches)): `ICO_RD_AB` (`on` every
replay with the cull, `off` every replay without it, `alt` every replay with, without, without,
with from the first, no trial; unset the judge) and `ICO_RD_AB_FAKE_LOSS`. The replay tool has no
stage, so without `ICO_RD_AB` it runs no trial and draws as before.

## The discard-free twins

On a device without dual-source blending every VU pass draws through `vu_ps_nodual` or
`vu_texa_ps_nodual` (the [two-pass blend](PIPELINES.md)), and both hold `discard`: the clip plane's, the
side bands', DATE's and the alpha test's (`vu_common.hlsli` `vu_pixel_tests`, `vu_pixel`,
`vu_pixel_texa`). Arm's published guidance for its GPUs says a fragment shader that may discard
updates the depth late and loses the hidden-pixel kill; whether that costs anything on issue 179's
Mali-G52 is not known, so the twins are timed in play as the cull is and kept only where they are
faster. Under the floor rule below (clip mode none alone), 2 % and 6 % of the triangles of lists
0-2 in that phone's two boat captures are in passes a twin may serve. Where the device's clipper
check (below) measured clean, the camera rule's passes of the forms the check draws (prelit code
32 and 36) take one too: at most 63 % and 73 % there (step 0 on the two captures; the skinned code
24 passes, 24 % and 17 %, the lit code 32 ones, 3 %, and the lit grids are not drawn by the check
and keep the floor). The captures do not show which draws are mirrored or seen between two ticks,
which are refused too, so both are upper bounds. On any device, without the clipper check, a pass
of those forms whose draw the CPU proves wholly in front of the eye takes one too (below,
"Proven in front of the eye"): in the two captures 8 and 10 such draws, 22 % and 14 % of the
class's triangles, 3.5 % and 6.1 % of lists 0-2's shaded fragments as the depth test's
rejected ones (OVERDRAW's measurement; the floor's 1.1 % and 1.8 % besides).
`port/render/rd_nodiscard.h` says it all.

- **The twins** `vu_ps_nodual_nd` and `vu_texa_ps_nodual_nd` are the same entries built with
  `ICO_VU_NODISCARD=1`: no discard, every other statement the same
  ([SHADERS.md](SHADERS.md#the-families)). The key carries them as a second bit of
  `RdPipelineKey.nodual` (`RD_NODUAL_NODISCARD`, with `RD_NODUAL_ON`): the key's size and every
  key without the bit are unchanged; `pipelineDesc` takes the twin's module (`rd__nd_module`) for
  the bit.
- **Eligible, at the draw's key** (`rd_nd_eligible`, `rd_replay_vu.c` `vuDraw` after its
  pipelines are found; refusing when unsure): a vu_ps or vu_texa_ps pass through its *_nodual
  build with no destination read; no chain plane (`ICO_DF_PLANE`); no DATE (the snapshot's
  `ICO_DF_DATE`, nor the stencil bit's); no side band (the draw has `ICO_VU_NO_BESIDE`, or is clip
  mode none, or particles; under `[dev] region_rule = ps2` on a frame wider than 4:3 almost nothing
  is eligible); the alpha test off in the pass (DrawCB mode.z bit 8 clear: the test off in the
  state, ATST ALWAYS, the AFAIL merge's one draw, or the alpha plan's proof); not particles; and
  clip mode none (code 34) on every device; or a form the check draws and compares
  (`rd_nd_checked_form`, a positive list: the prelit program at code 32 or 36, under the camera
  rule with a facing table (`ICO_VU_CAMERA`), one-sided, not mirrored, not photo mode's free
  camera, not seen through the ticks' cameras) whose draw the CPU proved wholly in front of the
  eye (on every device, counted apart as "proven in front of the eye") or, without that proof,
  once the device's clipper check measured clean (counted apart as "by the clipper check");
  else `box` for that form (no proof, no clean verdict), `clipped` for every other form, or
  `form` for every other form on a clean device (lit, skinned, grids, drops kept, two-sided,
  mirrored, free camera, ticks). At draw time three more reasons are counted: `not made yet` (the twin's pipeline),
  `timed without them` (the judge's off arm) and `entry not tested` (the entry's own self-test case
  drew nothing through it).
- **Proven in front of the eye** (`rd_vis.c` `rd__vis_gs_proof`, `rd__vis_mesh_gs_proof`; asked
  in `rd_replay_vu.c` per prelit mesh draw of a clip mode other than none while the twins are on).
  The culler's box of the mesh's whole stream (every vertex any of its draws reads, kept per
  stream version) goes through the draw's own matrix (VU memory 16..19; w = 1, or under code 36
  the stream's pos.w range and 1): h is linear in the position, so the 8 (or 16) corners' extremes
  bound every vertex. The proof holds when every vertex keeps its GS position (`vu_gs_ok`): w above
  0 by twice the float tolerance (RD_VIS_TOL, 2^-18, of the sum of the absolute products, as the
  culler's planes), h.z at least its tolerance over 0 (GS Z not negative, so no cut at GS Z 0),
  and |h.xyz| / w below 2^26 (half of where ftoi4 saturates). w > 0 alone is not enough: a corner
  below GS Z 0 is cut at the depth plane, where an edge along a view ray gives Mesa the same 0 / 0
  with every w above 0. With every corner at its GS position each triangle is drawn at w 1 with a
  depth in 0..1 (`vu_triangle_out_pos`: `vu_vtx_position`, or `vu_corner_cut_position` returning
  it for a corner that has one), the case of clip mode none's proof below, so a twin draws what
  the *_nodual build draws on any device, whatever the clipper check measured. Anything not
  finite, an empty box, no mesh record or a skinned, grid or particle draw: no proof.
- **Why clip mode none.** The *_nodual build discards a pixel in the picture's columns whose band
  flag is not below 0.5, a NaN included (added for Mesa's clipper: its noperspective factor at a
  corner it adds behind the eye comes from the corners' divided x or y and is not finite where
  they coincide). The vertex stage writes the flag as the literal 0.0 or 1.0 at every corner, so a
  non-finite flag can only come from a clipper's arithmetic; what a phone's clipper does across
  w = 0 is not known and is not assumed. A clip mode none corner is always a GS position: w = 1
  and a depth in 0..1 (`vu_tri_verdict`, `vu_corner_position`, `vu_gs_position`,
  `gs_z_to_depth`'s clamp), so no clip against the depth range and every corner equal in w: any
  clipper's factor for an edge crossing a side of the frame is finite and a flag of 0 stays 0, so
  the *_nodual build's band test cannot fire and a twin writes what it writes. Every other clip
  mode can hand the GPU corners at or behind the eye (the camera rule's clipped drops, code 36's
  flagged corners): no proof covers them, so they take a twin only on the clipper check's
  measurement (below); without a check (the tests' `=1`, a `not clean` device) they are refused.
- **The clipper check: measured on the device, not assumed.** After the code 34 cases pass, the
  self-test draws 13 camera rule cases whose triangles cross the eye plane (an edge nearly on the
  centre view ray; on view rays with the divided x alike and the divided y alike; nearly on an
  off-centre one; a corner at w = 0, at w = -0.001 and at w = -1290, the dock's depth; two corners
  behind; every w above 0 clipped at GS Z 0, with and without an edge nearly on a view ray; a
  corner saturated in X; a sliver; a large triangle across the frame), each at code 32 and code 36
  in both windings, untextured
  (vu_ps_nodual_nd) and textured under TEXA (vu_texa_ps_nodual_nd), each a frame of its own with
  a depth probe after it (a code 34 quad at GS Z 0, Z write off: a depth the twin wrote and the
  build did not shows in the colour), through the twins and without them. The corners are sized
  to the frame at run time: each by its screen direction, a fraction of the frame's half-size, and
  its depth (`caseCorners`). A triangle with an edge on a view ray has its plane through the eye
  and draws nothing on any device; one with an edge near one draws a sliver as wide as the offset
  (a quarter of the half-size). Every frame runs whatever an earlier one found, and each case logs
  a line: the texels it should cover (`expectedTexels`: the vertex stage's clip at GS Z 0 and
  projection, an estimate), the texels each of its four frames drew through the ordinary entry
  against the probe alone, the texels code 32 drew without the probe and without the facing table
  against the clear, and the texels each frame differs by with the twins. A frame that drew
  nothing tests nothing: `not clean (drew nothing (not tested): case N at 32, 32t, ...)`, every
  such frame named. Only a frame whose case drew counts its passes, and each entry must have drawn
  a case's own pass through its twin (the depth probe, code 34, does not count). All drawn and
  byte for byte: `clean`, and the camera rule's passes (no plane, no DATE,
  `ICO_VU_NO_BESIDE`, the alpha test off, not particles) take a twin too, counted apart. Any difference: `not
  clean`, the first differing case logged, clip mode none alone; not a fault (the mark is not
  `failed`), the verdict kept on the mark's second line and said at the next start. It is evidence
  for these corners, not a proof for every triangle: geometry the cases miss, other states (MSAA,
  other targets), a driver's size thresholds and anything time-dependent are not covered, and the
  in-play judge and the mark stay the way back; a wrong pixel would show as specks on geometry that
  crosses the camera's plane, which neither the judge (time only) nor the mark (crashes and losses
  only) sees. What is known: lavapipe is `not clean`. Its clipper makes the band flag NaN on
  triangles crossing the eye plane with no side band: case 2 (an edge on a view ray, x / w
  alike) and case 5 (a corner at w = 0) lose texels through the ordinary entry (case 5 all of
  them) that the twins draw; the other eleven cases are byte for byte. At such a texel the
  twin's other noperspective varyings (`col`, `stq`) come from the same factor and are NaN too
  (a triangle with a corner behind the eye has no attribute planes, so `vu_pixel_attrs` takes the
  interpolated ones): by the shader the twin writes a colour made from NaN (0 under Vulkan's
  NaN-to-UNORM conversion, or what a clamp makes of it) at the triangle's depth (the position is
  clipped by the plane distances, not that factor). That is inferred, not measured: the check
  logs both entries' RGBA at each differing case's first texel (`the clipper check, case K at F,
  the first differing texel X,Y: the ordinary entry R G B A, the twins R G B A`), which shows it.
  Either way it is not the triangle's picture, where the ordinary entry leaves a hole; so on a `not clean` device the camera rule's class stays off.
  `rd_nodiscard_clean`'s four fixtures hold no such triangle: with the verdict taken as clean
  their camera rule draws through the twins are byte for byte. History: the check said `clean`
  on lavapipe until the second review's run 3 because no case had drawn a triangle crossing the
  eye plane. An earlier case set in model units had five cases covering no pixel; the next set's
  first case (an edge 0.25 model units off the centre view ray) drew nothing at 912 x 512 where
  the CPU expected about 47 texels. The cause was the check's own set-up, not the GPU: its
  prelit meshes had no facing table, so their draws kept the PS2's drops (`rd_replay_vu.c`
  `vuDropMode`, `RD_DROPS_KEPT`), and a triangle with a corner behind the eye that reaches the
  picture was dropped by the region rule (`vu_region_rule_cut`) before any clipper saw it; its
  "code 36" frames were drawn under the region test, not the scissor. Every triangle with a
  corner at w <= 0 drew nothing, every one wholly in front drew (the second review's run 2). The
  check's meshes now carry a facing table (`rd__mesh_set_facing`, none against its normals, as the
  disc's prelit parts do) and code 36 is the scissor; the frame without the probe uses a copy
  without the table, so the log shows the drop. `ICO_RD_VU_NODISCARD_TRACE=1` (its tests) adds
  per case the draw as the replay set it up, the culler's reasons and the rule stage computed on
  the CPU. A frame is `not tested` only when neither entry drew it (the ordinary entry can lose
  a whole case to the NaN). Code 32's expected texels are the uncut triangle where every corner
  passes the region test (it does not test Z: `EXACT`, drawn at the GS positions as the PS2 draws
  it, cases 9 and 10), code 36's are cut at GS Z 0 (the scissor flags it). The check's positive
  controls show it says `not clean` when a case differs (`ICO_RD_VU_NODISCARD_SABOTAGE=clipper`)
  and when a case draws nothing (`=empty`). The floor's two cases through a twin (plain,
  textured) are shown to draw the same way: the frame without each must differ.
  The check's pipelines: every frame's keys are gathered in one gathering around all 52 frames
  and made on the workers before the measured replays (`rd__pipeline_gather(true)` empties the
  gathered list, so a gathering per frame would make only the last frame's keys). On a device
  with every state in the pipeline keys (no dynamic depth or blend state: every Android GPU, the
  issue 179 reporter's Mali-G52) code 36's cut pass (ABE forced on) and the probe (Z write off)
  have twin keys of their own; when only the last frame's keys were made, those frames drew
  through the ordinary build on both sides, compared a build with itself, and the missing
  pipeline was reported as `not clean (case 1 at 36: no pipeline of its twin)`. A measured frame
  whose pass still finds its twin's pipeline not made has the twins' queue made and waited for
  (`rd__pipeline_twin_tick(true)`, the twins on for the self-test's frames) and is drawn once
  more. Still without it, the frame compared nothing: it is left out of every count (drawn
  through the twins, differing, the class's draws), logged on its own line, and with no
  difference or undrawn frame measured elsewhere the verdict is `not checked`: no verdict, clip
  mode none alone (as for `not clean`), nothing kept on the mark's second line, nothing written
  as failed, the check run again at the next start. A difference or an undrawn frame measured
  elsewhere still makes it `not clean`, the unchecked frames named after. A twin's pipeline the
  device could not make during the check turns the twins off for the run, as in play. The
  cost line counts the twin pipelines the check made and the frames drawn again, so a log shows
  the twins were really drawn. `ICO_RD_VU_NODISCARD_SABOTAGE=unmade` (every twin the check's
  frames ask for taken as not made) shows the third outcome.
- **Never waited for.** A pass whose twin's pipeline is not made draws through its *_nodual build
  and asks for the twin (`rd_pipeline.c` `rd__pipeline_twin`: queued once). Between pictures
  (`rd__pipe_finish_tick`, the background finisher's slot) the queue's next batch is begun on the
  workers at low priority and taken once its compiles have ended; none is begun while the
  finisher's hold is in force (a late game step, a slow picture) or while the finisher runs, and
  one background set is in flight at a time. A backend without background creation makes the batch
  there, between pictures. The tests' `ICO_RD_VU_NODISCARD=1` makes the whole queue at the next
  replay's start, a batch at a time, and waits (play: one batch between pictures).
- **The ways back** (each logged, none written to the settings):
  - the install's mark `logs/nodiscard-mark.txt` (`port/platform/nodiscard_mark.h`), the cull's
    stages and table: `trying` written and synced before the two modules are made, `counting` when
    the self-test's floor cases passed (before the clipper check, which never writes `failed`),
    `on` after 250 pictures drawn with a twin, `failed` when a module could not be made or the
    self-test refused them; a record for the next start's line and the report, never a gate (the
    next start tries them again whatever it says);
  - the start-up self-test (`rd_nodiscard_selftest.c`, after the cull's on the pre-pass that
    passed): a plain code 34 mesh and a textured one under TEXA 7F/81 AEM with a linear filter
    (given vu_ps_nodual_nd and vu_texa_ps_nodual_nd), one under an alpha test that can fail, the
    textured one under the same test, one under a chain plane and a code 32 mesh under the camera
    rule with a corner of each triangle behind the eye (all refused: the clipper is not measured
    yet), and a prelit code 32 strip under the camera rule with a facing table, wholly in front of
    the eye and past the region test's right edge (drawn clipped at its GS positions), which must
    take its twin by the proof alone (`proven in front of the eye`, before any clipper verdict); each entry's twin is used in play only if its own case drew through it here (`entry not
    tested` otherwise, logged `discard-free twins: vu_texa_ps_nodual_nd drew nothing in the
    self-test: not used in play`); the side band and DATE, which the camera rule's frame cannot
    draw, are checked on the rule itself. Drawn with the twins and without: the pictures byte for
    byte, a pass through a twin counted, the pass in front of the eye through its twin by the
    proof, the alpha, plane and eye-plane cases refused, no twin
    pipeline missing, else off for the run with the modules and pipelines released and the mark
    `failed`; then the clipper check (above). Either way every
    pipeline the self-test made is released after it (`rd__pipeline_forget_since`): the run's set is
    the one it had before (the draw pattern gate's counts unchanged), and the twins' pipelines are
    made in the background as play asks for them;
  - the loss ladder (`ICO_LOSS_ROW`): off for this start; a twin pipeline the background could not
    make: off for the run, the mark unchanged (nothing written on the render thread);
  - the in-play judge (`RD_AB_NODISCARD`, the second subject): its off arm is the *_nodual build,
    the path the device ran before; once judged off for the run, every stage draws without the
    twins. A replay is timed
    for the twins only when every eligible pass of it had its twin made (one "not made yet" takes
    the replay out, `rd_nd_use_counts`), so no trial starts and no pair counts while a stage's twin
    pipelines are still being made, and no verdict rests on a partial share.
  - **The background set's bounds:** at most 8 pipelines a batch on at most 4 workers at low
    priority, one batch in flight (the finisher's or the twins'), none begun under the finisher's
    hold (a late game step, a slow picture) or while the finisher runs; the free-memory floor is
    not asked. Its cost goes in the 10 s clause: `; their pipelines made in the background: P in B
    batches, M ms from begin to taken`.
  Until the self-test passes nothing of the twins exists on the device, and on a device with
  dual-source blending they are never tried (`rd__nd_applicable`), also where the blend's
  self-test fell back to the two-pass blend there (`rd_blend_selftest.c`): every shader and
  pipeline is the build's without them.

The lines (`rd: ` before each):
- `discard-free twins: trying them: vu_ps_nodual_nd and vu_texa_ps_nodual_nd made (2 modules;
  ...)`, then `discard-free twins: on (self-test: 3 passes through them (1 proven
  in front of the eye), 2 through vu_ps_nodual_nd and 1 through vu_texa_ps_nodual_nd, the alpha test's, the clip plane's and the
  eye-plane crossing's refused (2, 1 and 1), the side band and DATE refused by the rule, pictures
  byte for byte; its N pipelines released) on SCENE WxH at TWxTH texels in T ms` or `discard-free twins: off for the run (self-test: <why>; its N pipelines released)
  ...`, then the start line `discard-free twins: on|held|off, N modules of them made, P of their
  pipelines alive`; `off for this start (the loss ladder: ...)`,
  `off for the run (self-test not run: not applicable here: the device blends with two outputs,
  ...)` or `(... not applicable here: the device has dual-source blending (the two-pass blend is
  its fallback): the twins are for a device without it)`.
- `discard-free twins: the clipper check: clean (13 cases crossing the eye plane at codes 32 and
  36, untextured and textured under TEXA, N passes through both twins, the colours byte for byte,
  a depth written by one entry and not the other shown through the probe): the camera rule's
  passes take them too`, or `... not clean (case 1 differs
  at 32, the first at texel X,Y): clip mode none alone takes them (a property of this device,
  not a fault: nothing written as failed)` (`not clean (drew nothing (not tested): case 1 at 32,
  32t, 36, 36t; case 4 at 36)` when frames drew nothing through either entry, the differing
  cases after it; `not clean (no
  case of its frames drew through vu_texa_ps_nodual_nd)` when an entry drew none); before it one
  line a case, `discard-free twins: the clipper check, case K of 13 (<name>) on SCENE WxH at
  TWxTH texels: expected about E32 texels at code 32 and E36 at code 36; drawn D32, D32t, D36,
  D36t through the ordinary entry and T32, T32t, T36, T36t through the twins (codes 32, 32
  textured, 36, 36 textured, against the probe alone), B without the probe or a facing table
  (code 32, against the clear); differing with the twins F32, F32t, F36, F36t`; on lavapipe
  `not clean (case 2 differs at 32, 32t, 36, 36t, the first at texel X,Y; case 5 differs at ...)`;
  under `ICO_RD_VU_NODISCARD_CLIPPER=clean` the verdict taken as clean with what was measured:
  `clean (ICO_RD_VU_NODISCARD_CLIPPER; measured not clean: ...)`). After the case lines, its
  cost: `discard-free twins: the clipper check's cost: N replays (52 frames gathered, each
  through the twins and without them, each case's without the probe, the probe's and the clear's
  alone) on SCENE WxH at TWxTH texels in T ms; M twin pipelines made for it, R frames drawn
  again once the twins' queue was made, U of them still without a twin's pipeline (not
  checked)`; a frame still without one, `discard-free twins: the clipper check, case K at F: not
  checked (N passes found no pipeline of their twin after the twins' queue was made and the
  frame drawn again): the frame compares nothing` (its case line ends `; not checked at F, ...
  (no twin's pipeline)`), and when nothing else was measured the verdict `discard-free twins:
  the clipper check: not checked (no pipeline of their twin after a retry: case K at F, ...):
  clip mode none alone takes them (no verdict: nothing kept on the mark, nothing written as
  failed; the check runs again at the next start)`; the whole self-test's time is on the `on
  (self-test: ...) ... in T ms` line. The queued twin keys of the self-test's frames are
  forgotten at its end (`rd__pipeline_twin_forget_queued`).
- The 10 s VU line's clause: `; discard-free twins: D draws a picture through them (P proven by
  clip mode none, F proven in front of the eye, C by the clipper check (clean|not clean|not
  checked)) (R refused a picture: plane p, DATE d, band b, alpha a, clipped c, form f, box x, not
  made yet u, timed without them t, entry not tested e)`, then `; their
  pipelines made in the background: P in B batches, M ms from begin to taken` in a block that took
  a batch (`, some failed`); nothing while held or off from the start, `; discard-free twins off (why)` once they were on.
- `discard-free twins: 250 pictures drawn with them since their self-test: their mark says on`;
  `discard-free twins: off for the run: a twin's pipeline (program P blend B vs V fs F) could not
  be made in the background (...) (the mark is not changed: a background compile that failed once
  is this run's; the next start tests them again)`.
- The judge's lines and the attempt ledger's row `the discard-free twins timed in play` as the
  cull's (above); at the next start `the previous run: discard-free twins: ...`.
- **The camera rule class is timed on its own.** The judge's twins subject (`RD_AB_NODISCARD`)
  times the proven classes alone (clip mode none, proven in front of the eye); the passes taken on
  the device's clean clipper check (`RD_ND_BY_CLIPPER`, the bulk of the boat and the cage) are a
  subject of their own (`RD_AB_ND_CAMERA`, `discard-free twins, camera rule`): its "used" bit is
  set only by those passes (`rd__nd_pass`, its own `RdNdUse`), its off arm and its verdict turn
  only that class to the `*_nodual` builds, and the twins' verdict turns only the proven classes.
  So a verdict taken where one class has little work does not decide for the other. It may be
  tried where the twins may and the clipper check was clean (`rd__nd_triable` and
  `rd__nd_class_on`), first in the first stage of scenery where those passes drew. The 10 s clause's
  `timed without them t` adds `(c of them the camera rule's)` when that class's off arm ran; the
  attempt ledger's row `the discard-free twins' camera rule class timed in play on N verdicts
  with them so far (M without them; T trials run)`; the judge's lines `A/B: discard-free twins,
  camera rule, stage 42: ...`.
- `rd_replay_tool --stats`: `stats: discard-free twins on|held|off (why): N draws through them (P
  proven by clip mode none, F proven in front of the eye, C by the clipper check (verdict));
  refused: plane p, DATE d, band b, alpha a, clipped c, form f, box x, not made yet u, timed without them t, entry not tested e; M modules of them made, P of their pipelines alive` (with `(not applicable here: ...)` on a device
  with dual-source blending). The self-test's own draws (the floor's and the clipper check's) are
  not counted: the hold's end puts the counts back (`rd__nd_hold_end`).

The tests' switches ([TESTING.md](TESTING.md#environment-switches)): `ICO_RD_VU_NODISCARD`,
`ICO_RD_VU_NODISCARD_SABOTAGE` and `ICO_RD_VU_NODISCARD_CLIPPER`. What they gain on a phone is
measured there alone.
