# Test programs: port/render/test, continued (3)

The renderer's test programs, one entry each, continued from
[TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md) (the repo keeps every file under 256
KiB): the pacing tests and the fixture runs from `rd_even_test.c` to `rd_glow_light_ab.cmake`, the
untextured screen draws' own entry (`rd_flat_hw.c`) with its bench row and its failed
self-test's probe, the OpenGL back end's second-source guard, the replay tool's layers word,
the start-up screen as the renderer draws it, the state picture read by OpenGL's compile thread
(`rd_shot_thread_test.c`), and three entries the first page has no room for
(`rd_draw_pattern.cmake`, `rd_diag_notes_test.c`, `rd_ledger_test.c`). The entries read as [TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)'s do
([Reading the entries](TESTING_PROGRAMS.md#reading-the-entries)).

- `rd_even_test.c` (`rd_even`, CPU): the pictures' evenness line (`rd_even.c`): ten made-up
  presents with GPU ends at the middles of their quarter-ms bins (1, 2, 3, 5 and under half a
  refresh of 8 ms apart, one end a bound, one present with none, a frame number that went back),
  their content steps (one back), four handed over (the sample to the GPU's end 10, 18, 20 and 28
  ms, the hand-over to it 9, 16, 19 and 27, drains of 1, 2, 1 and 1 ms) and five present-clock notes (clamps below 0 and above 0.999,
  resets forward and back): the sums and the line word for word; a short buffer cut and
  terminated; taken twice: no line; one more present with the refresh unknown, word for word; the
  hand-over's stamps taken once; the steps over gaps not on the grid (2: mean 0.375, deviation
  0.125) and two re-base notes (the shift, the hold, both spreads) in the line; five content notes (a step
  equal to its gap, two repeats in a row, a step over twice its gap: 4 pairs, 2 repeats in 1 run,
  ratios 0 to 2.125, 3 outside 0.5 to 2). Linked with `rd_pace_gpu.c` for the line's last clause
  (left out with no picture as made).
- `rd_pace_gpu_test.c` (`rd_pace_gpu`, CPU): each in-between picture drawn for its GPU work's
  predicted end (`rd_pace_gpu.c`, `rd_pace_gpu_live.c`, `rd_pace_gpu.h`, with `rd_rebase.c`): the
  share and the median; the model's edges, each figure from the code: before its windows are full
  (0), an empty queue (q 0 and the shift 0 to the bit at every picture), one a tick with a full
  queue (0), two a tick with the second queued (q 3, shift 3), the mean's sixteenth, the bound from
  the latencies 24 to 33 (4.5), the ratio hold above (to twice the gap) and below (to half of it)
  after exact ends re-anchor the chain, a bound end, the prediction's error, the four restarts and
  a frame 8 on kept; 10 s simulations at 120 Hz (a frame every 33.37 ms; the window asks when the
  render thread is free, a further picture held when its reads would end past the next closing
  step; the GPU's start the later of the first submit and the end before; each end stamped where
  the render thread's slot wait for it blocked, collected at that wait) of the cage at two a tick,
  the brief's cage pattern (0.15-0.35 and max(0.506, that + 0.29-0.45) of a tick, the GPU 14.8-15.6
  ms), stages 3 and 5 at two to three a tick, three a tick, a GPU-bound one to two, one a tick and
  an idle GPU, the moments through `rd_rebase_raw` with and without the model: the same pictures
  and hand-overs, never back, no repeat, the mean shift within 16 times q's range over the
  pictures plus the held ones, every step's, the 2-refresh class's and the GPU's ends' deviation
  under half of today's (the cage .210 to .040, the brief's .149 to .068, stages 3 and 5 .101 to
  .039, three .119 to .048, one to two .170 to .066), one a tick and an idle GPU today's moments
  to the bit; the owner's cage log's runs (lines 3846-3851, 4109-4113 and 4275-4280 of its first candidate's log) (frame, alpha and GPU ms) after
  a warm cage: today's steps the log's alphas', the uneven two under half of today's distance from
  the GPU's ends, every step within the two shifts' bounds; the queue capped at one picture's G
  over unmeasured pictures; the renderer's side: paced (not applicable), 600 measurements without
  a clock (not applicable, the clause word for word), the ring's measurements, the row off by
  default (on under `ICO_RD_PACE_GPU=1`) with the shift drawn 0 and the model's computed, the
  clause word for word with an exact end's error of -2 ms and one shift at the bound, the block
  line's counts, a full ring's drop, the start line word for word and cut; the shipped defaults
  off Android (the screen's rule and the own timer not drawn), the rules picked as `presentRebase`
  does over 600 cage pictures, once with no display times and once with them faked on (a 120 Hz
  grid, the latch 2.5 ms after the predicted end, the times back three pictures late: the screen's
  rule fits and places, its row off by default with `not Android`): the hand-over rule's value to
  the bit both times (skipped under a tests' switch or on an Android build).
- `rd_as_made_timer_test.c` (`rd_as_made_timer`, CPU): the own timer (`rd_as_made_timer.c`): its
  edges (the first picture on the target, a steady interval exactly, the quarter pull, a held
  slot taken whole, an error over half a tick, the minimum step, the restarts, the decision
  `rd_as_made_timer_decide` (on by default on Android, the hand-over rule elsewhere, the define 0,
  the tests' switch both ways, each with its words) and the switch against it); 10 s
  simulations with a 120 Hz mailbox display of the cage, the brief's cage pattern, stages 3 and 5,
  three a tick, the GPU-bound opening, one a tick, two to three a tick and back, a 200 ms stall,
  the three rules over the same pictures (every step, clamps, largest step, speed against the
  hand-overs, the GPU's ends and the display): the timer never back, no repeat, no clamp, held in
  its frame's tick at most 20 times in 10 s, within half a tick of the hand-over rule, evener than
  the hand-over wherever two or more a tick; the owner's cage log's three runs.
- `rd_glass_test.c` (`rd_glass`, CPU): the on-glass line (`rd_glass.c`): a pair per rule against the
  display's gap, its class, the hand-overs and the GPU's ends, the shares; not steps; the join of
  pictures and display times by id in either order with a present never shown; the line word for
  word; the screen's rule's measure, its score (on it, late, early, further), its ring, the display's own figures; a tick that moves between two pictures (33.3667 then 33.4667 ms at frame 6000): the step in the newer picture's tick, 1.00 where each frame number times its own tick would read 19.9 (issue 123's deviations of 84 to 1040), a's tick or the default where b's is not known.
- `rd_pace_screen_test.c` (`rd_pace_screen`, CPU): the screen's predicted refresh (`rd_pace_screen.c`): the expected time on the glass, the latch's and the grid's fits, the score; the placement's edges and fall-backs (the value drawn otherwise to the bit); 10 s simulations of the owner's phone's regimes with a display model (grid, latch lead, mailbox, late times): the four rules' speed on the glass, the holds, never back, the content's rate over the glass; the log's later regimes (kept frames in runs, the cage's slow tail, a latch or GPU time that moves) with each refinement on in turn; the even cadence (`rd_pace_even.c`): N, its band, the hold, a late hand-over, the bias, and its simulations (shown a second, deviation, N's changes); the start lines (the screen's on and off, the even
  cadence's short off line and its full on line), the clauses, the ledger's rows (the screen's on by
  default on Android); `rd_pace_screen_decide` (on by default on Android only, the define 0, the
  tests' switch both ways, each with its words) and the switch against it; the even cadence off: no
  hold, no aim, no desired time, no clause, its row never on.
- `rd_cpu_phase_test.c` (`rd_cpu_phase`, CPU): the render thread's CPU phases (`rd_cpu_phase.c`):
  two pictures of one frame folded (2 pictures, 1 tick, 1 hashed, 6 clock reads, the look-ups
  folded once and `g_rdCpu` emptied, a pairing made and one kept: 1 for 2 blended pictures), taken
  twice (empty), no line without a picture, and the line's words from a made-up window, character
  by character.
- `rd_hash_test.c` (`rd_hash`, CPU): the per-draw lookups' hash (`rd_hash.c` `rd__hash_words`,
  the uniform blocks' cache and the pipeline index): seven values on a little-endian host worked
  from its steps (no bytes under two seeds, 3, 8, 15 with a seed, a DrawCB's 144 under two seeds;
  a big-endian host skips them), the same 144 bytes at every alignment 0..7 the same value, the
  bytes past the length never read (lengths 0..40), two seeds two values.
- `rd_no_volume_test.c` (`rd_no_volume`, CPU): a shadow window with no volume (`rd_no_volume.c`):
  the scan on the corpus title frame rd-00400's list 3 (taken; the three levels and three
  composites left undrawn, nothing else), a strip in the window (a volume), a foreign reader of
  SHADOW1, a sprite of the chain the box scan named neither a level nor a composite, a clear of
  SHADOW2 and a draw into the count target after the resolve, a level into a chain target twice
  (the chain); a draw inside the window, a second window, a resolve on another target, a window
  never resolved, a resolve with no reset, a level writing a depth (the form); a composite's DATE by
  the snapshot (DATE); an unknown command after the resolve (unknown) and before the window (no
  matter); SHADOW0 or the count target cleared before the window (the chain); no window; the gate
  (the class, `ICO_RD_NO_VOLUME=0|1`, MSAA, the pass window, the exact blend, GS state as shader
  data, DATE); the 10 s clause and the `--stats` words from made-up records.
- `rd_no_volume_ab.cmake` (`rd_no_volume_ab`, `rd_no_volume_ab_gl`): the fixtures of
  `lists/no_volume.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); a listed fixture that is
  absent FAILS: `fx-boot-0400`, `fx-boot-0600` and `fx-lamps-novolume`, a window with no volume
  (declared `no_volume_kept>=1`), and `fx-boot-0200` and `fx-shadow-wide`, windows with volumes
  (`no_volume_kept=0`)) with `ICO_RD_NO_VOLUME=0` and
  `1`, `--pass-dump --stats`,
  under `ICO_RD_STORE_PLAN=1`, `ICO_RD_VU_PREPASS=0`, at the PowerVR phone's profile with its late
  passes (`ICO_VK_FAKE_LIMITS=moltenvk ICO_RD_LATE_PASS=1`, Enhanced 2364x1080, Full height and
  pixel), lavapipe at 1x (DATE by the snapshot: not taken), lavapipe at 1x with
  `ICO_RD_DATE_PATH=stencil` (taken, the count target at scale 1) and the Mali-G52's
  (`ICO_VK_FAKE_LIMITS=mali`, `ICO_VK_FAKE_NO_DST=1`: not taken); the `_gl` twin at 1x on OpenGL
  (llvmpipe: not taken). Each pair: every PNG byte for byte; `=0` off with none kept; where nothing
  is taken the same passes and traffic figures; where a window is taken, from the code: a pass less
  a window at the phone setting (the count's, the three levels' and list 3's SCENE pass not begun,
  four zero clears begun) and two at the stencil row (the reset's own stencil pass too) less one a
  window whose composites `=0` skips as empty too (its fog reads the depth outside the pass: list
  3's SCENE pass begun in neither run), the colour stored down by the kept pass's W x H x 4 (not
  for those windows), the colour loaded by that and the levels' texels x 4,
  at the phone setting the cleared up by the levels' and the depth and stencil each way down by W x
  H x 5 (the Apple class loads and stores the stencil with the depth), each within the 0.01 MB
  rounding of two printed figures; the path ran (`rd_fixture_require` on the `=1` run): the
  declared `no_volume_kept` and `shadow_volume_draws` at the phone setting and the stencil row,
  `shadow_volume_draws` at the others; a fixture no setting checked FAILS; the phone setting takes
  at least one window. No device: SKIP.
- `rd_stencil_selftest_test.c` (`rd_stencil_selftest`, `rd_stencil_selftest_poison`, lavapipe with
  `ICO_RD_FOG_PATH=local` and `ICO_RD_STENCIL_PACKED=0`, the second also `ICO_RD_STORE_POISON=1`;
  77 without a device or the local read, after its CPU cases): the stencil outside the shadow window
  (`rd_stencil_selftest.c`): the 10 s clause and the `--stats` words from a made-up record; at a
  640x448 Enhanced scale-2 Full pixel 16:9 scene, `rd_fog_selftest` on the local path, the stencil
  self-test passed (its eight texels the GS arithmetic and the forced replay's), the stencil not
  forced, the cut's replay with 2 or more stencil stores and 1 or more loads not asked (each at most
  a SCENE of texels); the decision on the desktop class: `=1` forced, unset with the local path
  forced (not the PowerVR class), the in-place path not, the copy and buffer paths forced, `=0` not;
  no validation error.
- `rd_stencil_ab.cmake` (`rd_stencil_ab`): the fixtures of `lists/stencil.txt`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); a listed fixture that is absent FAILS:
  `fx-shadow-wide`, `fx-opening-dark`, `fx-opening-sun`, `fx-mali-frame`, `fx-maingate`, `fx-phone-4657`) with `ICO_RD_STENCIL_PACKED=1` and `0`,
  `--pass-dump --stats`, under `ICO_RD_STORE_PLAN=1`, `ICO_RD_STORE_POISON=1`,
  `ICO_RD_VU_PREPASS=0`, at the PowerVR phone's profile (`ICO_VK_FAKE_LIMITS=moltenvk`, Enhanced
  2364x1080, Full height and pixel) and the Mali-G52's (`ICO_VK_FAKE_LIMITS=mali`,
  `ICO_VK_FAKE_NO_DST=1`, 1x at 1612x720). Each pair: every PNG byte for byte, the same draws,
  passes, colour and copy MB; `=1` with the depth and nothing not asked; `=0` inside the window
  only; the depth and stencil MB stored and loaded fall by exactly the `=0` run's stats (MB
  stored, MB loaded) within two hundredths, the MB cleared rise by at most its MB loaded (the
  poisoned loads); the path ran (`rd_fixture_require` on the `=0` run, each setting): the declared
  `shadow_volume_draws` and `stencil_window_stores`; each setting that compared a pair leaves out
  a stencil store. No device: SKIP.
- `rd_store_plan_ab.cmake`: the fixtures of `port/render/test/fixtures/lists/store_plan.txt` (each
  dropping a depth store under the plan at every setting it shows) three times under
  `ICO_RD_BLEND=fixed` and `ICO_RD_STORE_POISON=1` (a depth or stencil load the plan leaves
  undefined clears to 0.5 and 0x5A instead: lavapipe keeps an attachment's contents whatever its
  load and store ops say, measured on Mesa 25.0.7, so without the poison a wrong plan draws the same
  bytes there): every depth store kept (`ICO_RD_STORE_PLAN=0`), the store plan, and every depth
  store dropped (`ICO_RD_STORE_PLAN=all`, a wrong plan), at three settings: the phone's profile
  (`ICO_RD_VU_PREPASS=0`, `ICO_RD_FOG_PATH=local`, `ICO_RD_DATE_PATH=stencil`, `--enhanced
  --resolution 2x --aspect 2.189 --present 2364x1080`; a narrower dump skips it) and the record at
  Enhanced 4:3 and 16:9 2x: with the plan every named target's PNG (and `PRESENT.png`) byte for
  byte against every store kept, `store plan off` with nothing dropped, `on` and `all` with the same
  passes and passes with a depth and the same colour stores dropped (the shadow count's colour,
  poisoned to 0x5A: no named target may show it), `all` dropping every depth store, the plan dropping some over the
  whole list, and the wrong plan changing at least one target over the whole list (the poison shows
  a dropped store that a later pass reads), each fixture's declared `store_depth_dropped` on the
  planned run; each run's counts printed (`rd_store_plan_ab`;
  [WORK_BUFFERS.md](WORK_BUFFERS.md#the-store-plan)). SKIP as `rd_vustage_ab`.
- `rd_cull_ab.cmake`: the fixtures of `test/fixtures/lists/cull.txt`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md): `fx-scene-gate102`, `fx-scene-4657`,
  `fx-scene-boot0200`, made with `@scene place`, and `fx-issue91-1279` as every family makes it)
  under `ICO_RD_BLEND=fixed` with `--pass-dump --stats`
  three times, `ICO_RD_CULL=off`, `frustum` and `full`, at Original 4:3 presented at 640x480,
  Enhanced 4:3 2x, Enhanced 2x at the frame's own aspect where `--no-device --list` says it is wider
  than 4:3, and with `--aa msaa4` (Enhanced 4:3 2x) on the first fixture and on the list's lines
  with the word `msaa` (issue 102's gate, whose MSAA epoch closes at list 3 by a read of SCENE):
  the path ran: on the full run at every setting the fixture's declared `frustum_culled` and
  `occluded` (`fx-issue91-1279`'s line: `occluded=0`) and at msaa `msaa_epoch_kept=0` (the
  epoch closes at list 3, after the lists the test walks), every named target's PNG (and
  `PRESENT.png`) of the frustum and the full runs byte for byte the off run's, the off run's `cull
  off: 0 of 0`, the frustum run's `cull frustum: N of M` with N at most M, the full run's `cull
  full: N of M (F frustum, O occluded)` with the frustum run's M, F its N and N = F + O, and draws
  skipped and draws hidden over the list; each run's counts printed;
  `-DMAX_DUMPS=n` takes the first n fixtures (`rd_cull_ab`, TIMEOUT 5400, and its OpenGL twin
  `rd_cull_ab_gl`; [CULLING.md](CULLING.md#culling)). SKIP without a device.
- `rd_vis_hiz_corpus.cmake`: the rows of `test/rd_vis_hiz_corpus.txt` (the fixtures of the
  visibility test, `fx-scene-gate102`, `fx-scene-4657`, `fx-scene-boot0200`, at Original 4:3
  640x480, Enhanced 4:3 2x and Enhanced 4:3 2x with `--repeat 3`, the last replay's counts, so
  the collect cache's; expanded into the build tree) through `rd_replay_tool --cull full --stats` under `ICO_RD_BLEND=fixed`, once with
  `ICO_RD_CULL_HIZ_FAST=0` (the plain pass) and once with the fast collect and
  `ICO_RD_CULL_HIZ_CHECK=1`: the 26 counts of `stats: cull full:` (draws skipped, walked, frustum,
  occluded, occluder triangles, past the budget, cells, tested, resets) and `stats: cull
  occlusion:` (the 17 reasons) of the fast run equal to the plain run's and to the table's,
  `stats: cull occlusion cost:`'s `check: N checked, 0 wrong`, `fast off` and `fast on` as set;
  each row's cull, occlusion and collect ms of both runs printed, and their sums (the table made by
  the plain pass; made again only when the culler's rules change)
  (`rd_vis_hiz_corpus`, TIMEOUT 1800; [CULLING.md](CULLING.md#culling)). SKIP as `rd_vustage_ab`.
- `rd_thread_ab.cmake`: the fixtures of `lists/thread.txt` (the VU family's and two phone frames)
  through `rd_replay_tool --render-thread off`, `sync` and `on` (every replay, the interpolation
  and the renderer's calls on a thread of the renderer's own, `port/render/rd_thread.h`), with
  `--pass-dump --stats` at Original (640x480) and Enhanced 4:3 2x (1280x960), and for the fixture
  whose list words name the tick before's (`fx-gate prev=fx-gate-prev`; an F12 zip in a list of
  paths) the blended present at 0.5 between its two frames: every target's PNG of `sync` and `on`
  byte for byte `off`'s, the threaded runs saying `render thread: sync` / `on`, and each fixture's
  declared `prepass_vertices` on the `on` run at both settings; the blended present is
  made three times in a row in every mode (`--repeat 3`), the `on` run handing the three over
  back to back as the window does, and must say `submit thread: ended (N` with N at least 3
  (their submit and present on the submit thread, `port/render/rd_submit_thread.h`) and, where
  the device says `rhi_vk: frame slots: apart`, `submit thread: the frame slots apart` (the second
  and third recorded while the one before is submitted, RHI.md "Frame slots and the submit
  thread"); the last picture's PNG byte for byte `off`'s
  (`rd_thread_ab`; [PLATFORM.md](PLATFORM.md#the-render-thread)). SKIP as `rd_vustage_ab`.
- `rd_constant_reads_ab.cmake`: the fixtures of `lists/constant_reads.txt` (the PowerVR phone's
  three frames marked `extra`, issue 164's Mali-G52 frame and the deja vu frame: the aura with no
  aura object) twice, every post sprite reading
  its source (`ICO_RD_CONSTANT_READS=0`) and a source holding only its clear drawn as its colour, at
  four settings under `ICO_RD_BLEND=fixed`: the phone's profile (`ICO_RD_VU_PREPASS=0`) at 2x
  (`--enhanced --resolution 2x --aspect 2.189 --present 2364x1080`) and at its Resolution Auto size
  (`--resolution 2364x1080 --full-height --full-pixel`, the same aspect and present; a narrower dump
  skips both), and the record at Enhanced 4:3 and 16:9 2x: every named target's PNG (and
  `PRESENT.png`) byte for byte, `constant reads off` with none served against `on`, the same target
  reads counted by both (served plus kept against the other's kept), every phone frame served at
  both phone settings, and each fixture's declared `constant_reads_served` on every default run;
  each pair's counts printed (`rd_constant_reads_ab`;
  [WORK_BUFFERS.md](WORK_BUFFERS.md#a-cleared-source-read-as-its-colour)). SKIP as `rd_vustage_ab`.
- `rd_above1x_wait_test.c` (ctest `rd_above1x_wait`; `rd_start_1x.cmake`): the units that draw only
  above 1x (`rd_start_checks.c` `kAbove1x`): a start at Original 1x with everything
  (`ICO_RD_ABOVE1X_WAIT=0`) and one without: none of their pipelines in the start-up set and the a1x
  forms' check not run; a switch to Enhanced 2x makes those pipelines and runs the check, with the
  whole start's verdict, before the replay, which makes none; the progress screen opens once and
  counts through the pipelines and the checks to its end, and each check is named to the window's
  crash record before it runs. No device: SKIP.
- `rd_display_checks_test.c` (ctests `rd_display_checks`, `rd_display_checks_fail`; `rd_start_1x.cmake`;
  `rd_display_checks_guard_gles`, `rd_gles.cmake`): the checks a display
  change asks for, at small targets: every one begins after the progress screen opened, the screen
  moves between two of them, never goes back and ends once after the last; back at a size this run
  has checked they draw nothing (their record line, or kept in memory); under another build's name they
  draw again; new settings with a new GS size over an open frame run each check once, behind one
  screen, all decided before that frame is replayed; the same with Frame rate Original's picture still
  kept back: it is walked at its own size before the first check, the closing frame, recorded for the
  width before, is neither asked for nor walked, the checks are no busy renderer to the next frame's
  gate, and the change's time is told once to the window's pace; back at a size, the first of nine
  among them, no check of the change draws at all (the blend's and the fog's too), none is named and
  the renderer expects 0 ms of it; the time expected of a check from one and from two sizes; a fog replay that failed once is asked
  again at that size (`ICO_RD_FOG_ERROR`); a device lost in a change's third check leaves that name
  until the renderer is made again; a kept verdict leaves its unit on or off, with
  the same words, as its check did, passing and failing; a check that draws is named to the crash
  record first and a kept one is not; the background set's list holds every pipeline the verdicts
  reach (Vulkan); and a start after more sizes than a unit keeps lines for takes its own lines of
  `checks.txt`; a setting changed at SCENE's own size asks for none of its checks, and coming back to it from
  another size runs none. The `rows` run (`rd_display_checks_rows`, `rd_start_1x.cmake`, Vulkan): which
  verdicts such a change leaves for the new state, over the whole table (`rd_check_state.h`); DISPLAY's
  full rows run the reduction's and the motion blur's checks, those alone, once, said before they do;
  another depth path the fog's when the state comes back; a reduction that fails at full rows alone
  (`ICO_RD_REDUCE_SPEC=rowsabotage`) is off there on every arrival and on at half rows; a scale a
  float's last place off is another state. The `play` run (`rd_display_checks_play`): the start on a
  thread in the host's rounding, the game's first frame and the changes on one in the simulation's; the
  start's state is play's to the last bit, the first frame runs no check, and
  the first return to the start's size runs none. The `guard` run, on llvmpipe's OpenGL ES with the Adreno 640's fault faked
  (`ICO_GL_FAKE_FIRST_PASS_DUAL=1f`), has the second-source guard raised inside the start's soft fold
  check: up and back runs no check from the first time back; after a further raise the checks it can
  change run once more at each size, said before they do; a check that kept nothing while the guard was
  raised in it is to run again; the next start takes the motion blur's
  line. What a check drew is the RHI's own draw count across it. No device: SKIP.
- `rd_play_scale_test.c` (ctest `rd_play_scale`; `rd_start_1x.cmake`): the scales, every named
  target's size, scale and left edge and a scene-sized temporary's over 30 window sizes, both frame
  heights, half and full rows, worked out in the host's rounding and in the simulation's: the same
  bits, the thread's own mode unchanged after it. With a device one frame's SCENE, DISPLAY and present
  after the start and after two other sizes are the same bytes, at full and half rows, half of an odd
  height among them, and (Vulkan) where textures that do not fit halve the scale at full rows; every
  draw is mapped to the texel size of its target's texture (`rd__frame_map_off`). The hashes are
  printed; the argument `all` draws all 30 sizes at both rows, to compare two builds by.
- `rd_display_shown_test.c` (ctests `rd_display_shown`, `rd_display_shown_turned`;
  `rd_start_1x.cmake`): the output read back around a display change made with a frame open: after a
  change between Enhanced's width and Original's the screen keeps the picture before it, byte for
  byte, and the first other picture is the one a renderer started at the new state shows, at Frame
  rate Original and above it; a change of the resolution alone shows its open frame; the last picture
  shown again is the same bytes under a frame head of its own, and none of an older layout; six output sizes with the layout's size held
  show the last picture again at each, run no check and leave SCENE as it is, which follows the
  settled size. `turned`
  (`ICO_VK_FAKE_TRANSFORM=90`): a progress screen's present after a picture whose box blit drew the
  turned image itself is turned into the image too. About 20 s and 8 s. No device: SKIP.
- `rd_check_apart_test.c`, `rd_compile_sum_test.c` (ctests `rd_check_apart`, `rd_compile_sum`; CPU
  only): the words of a failed self-test's two pictures (counts by channel and level, the first
  texels, the blend's exact sum and its distance from a tie) and of the compile time by shader.
- `rd_fades_fold_idle_ab.cmake` (ctest `rd_fades_fold_idle_ab`): the fades fold's steps of factor 0
  left out of the reduction at scale 1 against the same steps run (`ICO_RD_FOLD_IDLE=0`) on
  `port/render/test/fixtures/lists/fades_fold_idle.txt`, every target byte for byte under both blends.
  `rd_fades_fold_idle_ab_gles` (`rd_gles.cmake`, labels `gl` and `gles`): the same on llvmpipe's
  OpenGL ES, as a desktop's GPU and as a phone's, where the reduction moves to `fx_plain_ps`.
- `rd_fades_fold_thin_ab.cmake`: the fades fold with the steps that change no texel left out against
  every step run (`ICO_RD_FOLD_IDLE=0`) on the frame of `lists/fades_fold_thin.txt` (the fade at rest,
  then the brightness): one step of two run, by the log's line, and every target and the present the
  same bytes, alpha too, at Original 1x, Enhanced 2x and the phone's setting on lavapipe
  (`rd_fades_fold_thin_ab`), Original 1x and Enhanced 2x on llvmpipe (`rd_fades_fold_thin_gl`,
  `rd_fades_fold_thin_gles`). SKIP without a device.
- `rd_fades_fold_ab.cmake`: the fixtures of `port/render/test/fixtures/lists/fades_fold.txt`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md): the PowerVR phone's F12 frame, issue 106's drained
  room, issue 164's paused frame, a 4:3 capture; the path ran: each fixture's declared
  `fades_folded` on every folded run), each first listed (`--list
  --no-device`: list 11's last twelve commands in the log, so it shows which dumps end with the
  fade, the letterbox or the brightness), then replayed with `--pass-dump --stats` with list 11's
  last full-frame lerp sprites drawn into SCENE (`ICO_RD_FADES_FOLD=0`, the tests' way to draw
  them as before) and with the fold (the default; its log line must name the GS's floor under the exact blend and the
  nearest level under the fixed-function one, and a reduction that did not take a planned fold
  fails), under
  `ICO_RD_BLEND=attachment` and `fixed`, at Original (`--present 640x480`), Enhanced 2x
  (`--present 1280x960`) and the phone's Resolution Auto (`--resolution 2364x1080 --full-height
  --full-pixel --aspect 2.189`, `ICO_RD_VU_PREPASS=0`; a narrower dump skips it): `fades fold off`
  with none folded against `on`; every target's PNG but SCENE's (which holds the picture without
  the sprites by design) byte for byte where nothing folded and under the exact blend where the log
  says the steps met SCENE's texels before the GS filter, elsewhere within two levels on every
  channel (the measured bound, [DIVERGENCES.md](DIVERGENCES.md) VD-27), the channels a level apart
  printed per target by `port/render/test/png_level_diff.py`;
  some fixture must fold (`rd_fades_fold_ab`; [RENDER_POST.md](RENDER_POST.md#the-fades-fold),
  [DIVERGENCES.md](DIVERGENCES.md) VD-27). SKIP as `rd_vustage_ab`.
- `rd_present_scene_ab.cmake`: the present from SCENE against the reduction drawn: the fixtures of
  `port/render/test/fixtures/lists/present_scene.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md):
  a character's shadow at 21:9, the PowerVR phone's frame, the bridge capture, and the main gate
  at 32:9, whose reduction is kept for its open border; a listed fixture that is absent fails) replayed by `--pass-dump --stats` with `ICO_RD_PRESENT_SCENE=0` and
  `=1` at the phone's Resolution Auto under its profile fakes (`ICO_VK_FAKE_LIMITS=moltenvk
  ICO_RD_VU_PREPASS=0`), a 16:9 window (1920 x 1080) and Enhanced 2x 4:3: every target's PNG but
  `PRESENT.png` byte for byte (DISPLAY drawn on demand for its read), `PRESENT.png` within two
  levels (`port/render/test/png_level_diff.py`, its counts printed), the off run `off` with none
  skipped, a run with the reduction not drawn one pass and some colour MB stored fewer, 2x kept;
  on the first fixture at the phone's setting the CRT filter, FSR 1.0, the test's temporal upscaler
  and Downsampling keep the reduction with their reasons and every PNG byte for byte, and the
  mirror takes it; the crack fill's swap as often in the on run as in the off run, and at the
  phone's setting some fixture with the reduction not drawn and the swap taken in one replay (the
  display layer's switch on, its default: the layer needs a temporal upscaler); the first fixture
  presented until the run spans 10 s (`--time 30`, then 120, then 480: the line is a clock's, a
  replay's time the machine's and its load's) prints the 10 s `present from SCENE: N a replay` line
  with N above 0; some run must leave it undrawn; the path ran: each fixture's declared
  `present_scene_skipped` on the `=1` run at the phone's setting
  (`rd_present_scene_ab`). SKIP without a device.
- `rd_present_scene_edges.cmake`: the present from SCENE against the present through DISPLAY
  column by column at the owner's Pixel's setting of release candidate 25 (the right side of the
  picture flashed there): the fixtures of `port/render/test/fixtures/lists/present_scene_edges.txt`
  presented by `rd_replay_tool <dump> <png> --enhanced --resolution 2364x1080 --full-height
  --full-pixel --aspect 2.189 --present 2364x1080 --stats` under the phone's profile fakes and
  `ICO_VK_FAKE_TRANSFORM=90` (the pre-rotated swapchain's turn pass, its twin read back), with
  `ICO_RD_PRESENT_SCENE=0` and `=1`, no target read before the present (so the on run's present is
  the window's: the box blit sampling SCENE); the path ran (the on run's `1 reductions not drawn,
  1 presents from SCENE` and `SCENE 2366x1080`, the off run's none, both turned); no column more
  than 2 levels apart (`png_level_diff.py --columns 2`, the first and last four columns' largest
  printed) (`rd_present_scene_edges`). SKIP without a device.
- `rd_crack_late_ab.cmake`: the crack fill after lists 4-6 on the fixtures of
  `port/render/test/fixtures/lists/crack_late.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); a
  fixture and its settings a line: `enh2x43`, the gate's Enhanced 2x 4:3, and `phone`, the PowerVR
  phone's Resolution Auto, 2364x1080 at 2.189 under its profile's fakes) replayed with `--pass-dump
  --stats` under `ICO_RD_BLEND=fixed ICO_RD_FADES_FOLD=0 ICO_RD_GLOW_LIGHT=0 ICO_RD_CRACK_SWAP=0
  ICO_RD_CULL=off` (and `ICO_RD_SHADOW_FINE=0`, `rd_shadowres.cmake`): the stats line says `crack fill
  on: P passes` (P 0 where the fill was the first draw of the aura's paste pass, else 1) and `1 fills
  after lists 4-6`, the fixture's declared `crack_pixels` (the path ran); every PNG the release
  before's picture of the fixture byte for byte (`lists/crack_late_goldens.txt`, `<fixture>
  <setting> <png> <sha256>`, made by the release before's `rd_replay_tool` with the same environment
  and arguments through the script's `-DMAKE_GOLDENS=FILE`; a PNG without a golden, a golden no run
  wrote, a fixture no setting replayed: each a failure). Every run is replayed again with
  `ICO_RD_CRACK_PLACE=7` (the fill at the start of list 7, the place before `rd__crack_fill_place`
  moved it after the glow's `cleanUpFB` or into the aura's paste pass): every PNG that replay's
  bytes, the run's passes no more than its, and at the phone's setting a run whose stats place the
  fill later (`1 fills in the aura's paste pass` or `1 fills after the glow's alpha`) at least one
  pass fewer. The fill against the fill before the fog on the game's own frames is the measurement of
  [DIVERGENCES.md](DIVERGENCES.md) VD-20, not this test's. No device: SKIP.
- `rd_aura_box_ab.cmake`: the fixtures of `test/fixtures/lists/aura_box.txt`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); an absent one FAILS) replayed with `--pass-dump
  --stats` under `ICO_RD_BLEND=fixed` with the aura's
  read of the picture into FEED128 in one pass (`ICO_RD_AURA_BOX=0`) and in two
  (`ICO_RD_AURA_BOX=1`, `rd_aura_box.c`), at the phone's Resolution Auto (`--enhanced --resolution
  2364x1080 --full-height --full-pixel --aspect 2.189 --present 2364x1080`,
  `ICO_RD_VU_PREPASS=0`; a narrower dump skips it) and at Enhanced 2x 4:3 (`--present 1280x960`):
  every PNG (FEED128, SCENE, `PRESENT.png` and the other named targets; ROWBOX is the renderer's
  own texture, never written) byte for byte, `aura box off: 0` against `on`, the two-pass run's
  passes and draws the other's plus one each a read in two passes; some fixture must read in two
  passes. The path ran: each fixture's declared `aura_box_reads` on the two-pass run of every
  setting it shows; a fixture no setting checked fails (`rd_aura_box_ab`). No device: SKIP.
- `rd_shadow_merge_ab.cmake`: the fixtures of `test/fixtures/lists/shadow_merge.txt`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md): the PowerVR phone's F12 frame of 2026-10-28, the
  main gate at 32:9, the bridge capture; an absent one FAILS) replayed with `--pass-dump
  --stats` under `ICO_RD_BLEND=fixed` and `ICO_RD_STORE_POISON=1` with the shadow volumes in a pass
  of their own (`ICO_RD_SHADOW_MERGE=0`) and in the scene's open pass (`=1`, `rd_shadow_merge.c`),
  at the phone's Resolution Auto under the MoltenVK fakes (a tile-based class) and at Enhanced 2x
  4:3: every PNG byte for byte (the count targets' clears the on run leaves undrawn are drawn with
  the poison's 0x5A there, so a reader would show), `shadow volumes in the scene's pass off: 0 of R
  counts, 0 passes armed; 0 count targets' clears not drawn` against `on: M of R`, the same draws,
  the on run's passes the off run's less M. The path ran: the on run of each setting shows each
  fixture's declared `shadow_volume_draws` and `shadow_merge_counts` (a reset taken, so one pass
  fewer); a fixture no setting checked fails (`rd_shadow_merge_ab`). No device: SKIP.
- `rd_pass_area_ab.cmake`: the fixtures of `test/fixtures/lists/pass_area.txt`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); the word `phone` marks the PowerVR phone's frames;
  an absent one FAILS) replayed with `--pass-dump --stats` under `ICO_RD_BLEND=fixed` with the
  passes' render areas off (`ICO_RD_PASS_AREA=0`) and on (`=1`, `rd_pass_area.c`, on whatever the
  device: lavapipe clips every draw to the area, so an area that misses a texel shows), at the
  phone's Resolution Auto (as `rd_aura_box_ab`) and at Enhanced 2x 4:3: every PNG byte for byte,
  `pass area off: 0 passes` against `on`, the same draws, the on run's passes the off run's plus
  at most its passes ended early; the phone's frames at the phone's setting must give some pass an
  area or name `its draws cover the picture` among the passes kept whole (the tool's `--stats`
  clause; the aura's paste and list 11's fades are full-frame sprites, so the stage 6 frames have
  no area to give); over the list some pass takes an area (`fx-pass-area`, the frame
  `rd_pass_area_frame` records: the game's frames measured take none). The path ran: each
  fixture's declared `pass_area_passes` and `pass_area_covered` on the on run of every setting it
  shows; a fixture no setting checked fails (`rd_pass_area_ab`). No device: SKIP.
- `rd_pass_area_frame.c` (`rd_pass_area_frame`; `rd_pass_area.cmake`, CPU, no device): records a
  frame without a device (`rd__init_record_only`, 512x448 GS) whose passes on SCENE take render
  areas by `rd_pass_area.c`'s rule: SCENE's clear taken by a full-frame flat sprite, a sprite on
  WORK0, two overlapping flat sprites on SCENE (one pass, their union's tiles), a sprite on WORK0
  again and one more on SCENE (a second pass); no texture, no art. It writes
  `rd_pass_area_frame.rddump` into its folder argument; `fx-pass-area` is made from that dump
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md)).
- `rd_glow_cheap_ab.cmake`: the glow's cheaper passes ([RENDER.md](RENDER.md#the-glows-passes):
  WORK2's fill in the mask's pass, cleanUpFB in the fog's) against the passes drawn without them:
  the fixtures of `test/fixtures/lists/glow_cheap.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md):
  three frames with the sun's fans, two without) replayed with `--pass-dump --stats` under
  `ICO_RD_BLEND=fixed ICO_RD_FADES_FOLD=0` three times: a count run (`--stats` alone) with
  `ICO_RD_FX_PLAN=0 ICO_RD_CLEAR_CARRY=0` (the post sprites' plan and the clear carry off, what the
  two cuts ride on: cleanUpFB's sprites each a pass of their own, a pending fill flushed as one; the
  plan's own pictures differ by a few levels on a frame with the fans, so this run gives the passes
  only), the before run with `ICO_RD_CLEAR_CARRY=0` (the fill's pass back), and the defaults, at
  the PowerVR phone's profile on lavapipe (`ICO_VK_FAKE_LIMITS=moltenvk ICO_RD_VU_PREPASS=0`,
  2364x1080, Full height, Full pixel, the frame's own aspect, presented at 2364x1080) and at
  Original and Enhanced 2x 4:3: every PNG of the before run the same bytes or within `-DBOUND` levels
  (0, `png_level_diff.py`), the `glow N passes` count at least two fewer than the count run's at the
  phone's setting (three on a frame without the fans, the fill's own pass, and one such run at least
  over the list) and no more at the others; each run's line prints the passes before and after
  and its largest difference. The run's own count meets the rule with the crack fill drawn (it
  is drawn after `cleanUpFB`'s two sprites, which stay in the fog's pass: [the fill's
  place](RENDER_POST.md#the-fills-place-after-list-7)), and at the phone's setting a run whose
  stats say the fill was drawn says `1 fills after the glow's alpha`. Those runs hold the glow's
  mask fold off (`ICO_RD_GLOW_FOLD=0`), and each fixture at each setting runs again with it on
  (`ICO_RD_GLOW_FOLD=1`, into `<name>-<setting>-fold`): every PNG but `WORK2.png` (which the fold
  leaves undrawn) the same bytes as the run without it, `PRESENT.png` too at the phone's setting;
  a run whose stats say `glow: WORK2 fold on: 1 folded` has at least one glow pass fewer, a kept
  one (only the lamps drawn into WORK2 after the mask may keep it: any other reason fails) as
  many; the folds reading the sun's fans' WORK2 counted; at each setting at least
  one run folded ([RENDER_POST.md](RENDER_POST.md#the-glows-mask-in-its-reduction)). Its runs
  set `ICO_RD_GLOW_LIGHT=0` (the chain drawn whole, as the cuts and the fold need it; so do
  `rd_crack_late_ab`'s). The path ran: at every setting the run at the defaults shows each
  fixture's declared `glow_passes` and the fold's run its `glow_fold_folded` (`rd_glow_cheap_ab`;
  SKIP without a device).
- `rd_glow_light_ab.cmake`: the glow's light plan
  ([RENDER_POST.md](RENDER_POST.md#the-glow-where-it-adds-light)) against the chain drawn whole
  (`ICO_RD_GLOW_LIGHT=0`) on the fixtures of `test/fixtures/lists/glow_light.txt`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md): two frames with the sun's fans, the whole plan; four
  dark ones; two lamps rooms replayed with the cull off, the list's `nocull` word, the lamps
  plan), each replayed
  twice with `--pass-dump --stats` at the PowerVR phone's profile on lavapipe
  (`ICO_VK_FAKE_LIMITS=moltenvk ICO_RD_VU_PREPASS=0`, 2364x1080, Full height, Full pixel,
  presented at 2364x1080), at Original 4:3 and at Enhanced 2x 4:3 presented at 1280x960, each pair
  with the other packages' pass-dependent switches pinned off in both runs (`ICO_RD_LATE_PASS`,
  `ICO_RD_AURA_PASTE`, `ICO_RD_CRACK_SWAP`, `ICO_RD_PRESENT_SCENE`, `ICO_RD_SHADOW_BOX`,
  `ICO_RD_STENCIL_PACKED` = 0: without the glow's chain another pass is open at list 11, so the late
  pass's join, VD-31, would apply in one run and not the other), plus the phone's setting with every
  switch at its default, where SCENE, DISPLAY and PRESENT may differ within VD-31's bound (3 levels,
  800 pixels) and every other target's RGB not at all: every
  PNG's RGB 0 levels apart (`png_level_diff.py --channels RGB`), the alpha 0 levels on DISPLAY,
  PRESENT and every target but WORK1, WORK2, WORK3, WORK3_HELD and SCENE, and on those too where
  the whole run's WORK2 holds no alpha 192 (`--count-alpha 192`: no fill the mask kept), at every
  row (Original 4:3 at 1x, Enhanced 1x at the phone's profile, Enhanced 1x under a Mali device's
  identity `ICO_VK_FAKE_VENDOR=0x13B5 ICO_VK_FAKE_LIMITS=mali`, and an Original 1x row at the
  defaults with the VD-31 bound, besides the phone's and Enhanced 2x); at least one dark run at
  every row but the defaults'; under dark the stats' `N passes in the
  chain` at most 1 (WORK1's zero draw in a fresh renderer) and `glow N passes` fewer than the
  whole run's, one fewer under lamps, no more otherwise. The path ran: at every row the plan's run
  shows each fixture's declared `glow_plan` (on the fixture or its list line), and each of the five
  pinned rows has a dark, a lamps and a whole run (`rd_glow_light_ab`; SKIP without a device).
- `rd_straight_1x_ab.cmake`: the glow's paste, its mask, the constant fold, the blur's steps, the motion
  blur and the aura's paste at Original's 1x with their inside by the straight-line entries (the defaults) against
  the entries they replace whole (`ICO_RD_GLOW_STRAIGHT=0 ICO_RD_FX_STRAIGHT=0`) on the frames of
  `lists/straight_1x.txt`: every target the same bytes, the same passes, each entry a frame's line
  names past its self-test's cases at 1x and drawing most of its sprite's texels
  (`rd_straight_1x_ab`, lavapipe as a desktop class and under a Mali identity; `rd_straight_1x_gl`,
  `rd_straight_1x_gles`, llvmpipe; SKIP without a device).
- `rd_glow_soft_ab.cmake`: the same plan where the softening is the first thing after the glow, on
  the frame of `test/fixtures/lists/glow_soft.txt` with its motion blur's sprite turned into a NOP,
  against `ICO_RD_GLOW_LIGHT=0`: the plan dark, at most one pass in its chain, at least 15 render
  passes and 13 draws fewer, DISPLAY and the present the same bytes with their alpha, every other
  target too but the alpha of WORK1, WORK2, WORK3, WORK3_HELD, AA0, AA1 and, where the reduction
  applies list 11's sprites, SCENE. Rows: Original 1x with those sprites applied and drawn,
  Enhanced 2x; on lavapipe also the phone's setting, a Mali identity, the exact blend, the motion
  blur drawn, and two that must stay whole with every byte the same: MSAA, and no brightness or
  fade to rewrite SCENE's alpha (`rd_glow_soft_ab`, lavapipe; `rd_glow_soft_gl`, `rd_glow_soft_gles`,
  llvmpipe; SKIP without a device).
- `rd_flat_hw_test.c` (`rd_flat_hw`; `rd_flat_hw.cmake`): an untextured screen draw by its own
  entry's pure parts: the key's form taken (a LERP blend, none, a depth neither tested nor written,
  the two-pass blend's colour and alpha passes), the second form (a Z write under Z ALWAYS, any
  colour mask) and each field that refuses either (another depth test, the alpha test, ...); a textured DrawCB
  and each held flag refused, the run-time words free; the twin; the start-up set's twins (the
  blended and the unblended key with a stand-in module, the blended key's pair and the unblended
  key's pass without dual-source blending, none for another key); the note (a textured draw not
  seen, an untextured one kept for want of the module, off on the loss ladder's rung, by the
  switch's 0 and by the bench's force; the second form by the bench's variant, the first not), the
  unnoted bind untouched; `ICO_RD_FLAT_HW`'s words, every reason's text; the gate of the rc
  bench's row over a refused self-test (`rd__flat_hw_refused_gate`: the module made, the unit
  wanted, the self-test run and failed by its bytes, a fresh failure's words or a kept one's
  "failed on <date>"; not a pass, a test not run or one without words), and no refusal without a
  device.
- `rd_flat_hw_ab.cmake` (`rd_flat_hw_ab`, `rd_flat_hw_sabotage`; `rd_flat_hw.cmake`): the paused
  fixtures of `test/fixtures/lists/flat_hw.txt`, `ICO_RD_FLAT_HW=0` against `=1`, at the Pixel 4
  XL's Enhanced window, Original 1x, Enhanced 2x, without dual-source blending and with the fades
  fold off (`nofold`: the letterbox's bars drawn with their Z write): every PNG the same bytes, the
  same draws and passes, arm 1 on with at least one untextured draw by `sprite_flat_ps` and none
  more than seen; the path ran (`flat_hw_seen`, `flat_hw_taken`, at `nofold` `flat_hw_ext`);
  `_sabotage` at the Pixel 4 XL's setting with and without dual-source blending: the self-test
  refuses (`failed at texel`), arm 1 off with the same bytes.
- `rd_flat_hw_row.cmake` (`rd_flat_hw_row`; `rd_flat_hw.cmake`): the rc bench's row "v125:
  untextured sprites by sprite_flat_ps where its self-test refused it (exact)" (`rd_try_rows.h`
  `RD_TR_V125_FLAT_REFUSED`; `rd_flat_hw.c` `rd__flat_hw_refused`) on `fx-phone-4657`, whose list 4
  draws the fog's offset sprite, at Original 4:3 1x through `rd_replay_tool --pass-dump --stats`
  in three arms: `ICO_RD_FLAT_HW=0` (`sprite_ps` draws it); `=sabotage` (the self-test refuses a
  sound entry by its bytes, as a driver's wrong reference draw does: off); the refusal with the
  row in force (the tests' word `ICO_RD_TRY_ROW=<the row's index>`, which `rd_flat_hw.cmake`
  holds and the script checks by the row's name). Both refused arms say `failed at texel`; the
  first two are off with 0 draws by the entry; the third is on with every untextured draw seen
  drawn by it (at least one: the path ran), the row named in force and its first draw's line; the
  same draws and passes in the three arms; every PNG of the pass dump the same bytes in the three
  ([RENDER_PERF_4.md](RENDER_PERF_4.md#the-lamps-exact-cuts-looked-for-and-the-opengl-es-gap)).
  No device: SKIP.
- `rd_flat_hw_probe.cmake` (`rd_flat_hw_gles_probe`; `rd_gles.cmake`, llvmpipe's OpenGL ES, labels
  `gl` and `gles`): the flat entry's failed self-test's probe (`rd_flat_hw.c` `fhProbe`) with the
  second source lost in every `sprite_ps` draw (`ICO_GL_FAKE_DUAL_LOST=sprite_ps`), on
  `fx-phone-4657` through `rd_replay_tool --stats` at Original 4:3 1x: the self-test fails at
  texel 0; the probe's four lines (the twins' arm drawn first, every band with a depth attached,
  each arm drawn twice with the second read, after a list of its own not waited for) each say
  bands 0 to 2 apart, since this fake follows the module whatever the order, the pass or the
  draw's turn; the verdict line says it is not the first pass's fault alone and the entry stays
  refused; the entry is off with no draw by it; the state audit's line for a dual-source blend's
  first draw names the fragment module and whether its pass has a depth. So a module's own fault
  never asks for the guard. No device: SKIP.
- `rd_first_pass.cmake` (`rd_first_pass_gles`; `rd_gles.cmake`, llvmpipe's OpenGL ES, labels `gl`
  and `gles`): a command list's first render pass blending by the first output where it has no
  depth, faked (`ICO_GL_FAKE_FIRST_PASS_DUAL`, `port/rhi/gl/gl_cmd.c`), and the back end's
  second-source guard (`rhi.h` `rhi_guard_dual_no_depth`) as the flat self-test asks for it, on
  `fx-phone-4657` through `rd_replay_tool --stats --game-selftests` at Original 4:3 1x in five
  arms. `=1f` (every level makes a list's first pass right; a pass on a target 1100 to 1600
  texels wide is wrong anywhere in its list below level 3): the flat self-test fails drawn once,
  the probe's four lines and its verdict "the first pass's fault", the guard on at level 1 with
  the cases drawn once the same bytes, the softening's fold's check failing under level 1 and the
  guard raised to level 3 (llvmpipe draws a pass that is given a depth a level apart at a few
  texels, so the flat cases do not hold under level 2 there and it is passed over), level 3's
  first pass given its depth, the entry drawing, and no second way run by the fold's check or
  list 11's. `=5` (no level makes it right): each level's "does not make it right" line, the
  guard off, the flat self-test passed with each arm drawn twice, the fold's check and list 11's
  check each run a second time. `=0`: no probe line, no guard line, the flat self-test's plain
  pass. These two are told to run the fold's check at 1x (`ICO_RD_ABOVE1X_WAIT=0`); two arms more
  run them as the game does, the check named as waiting and not run. Where it runs, the fold's check
  holds its gate; the `=5` arm's fold numbers are the
  unfaked arm's; the final pictures of all arms are the same bytes
  ([RENDER_PERF_4.md](RENDER_PERF_4.md#the-lamps-exact-cuts-looked-for-and-the-opengl-es-gap)).
  No test prints the guard's 10 s line (it needs presents) or runs the guard's bench rows on a
  device. No device: SKIP.
- `rd_layers_tag_test.c` (`rd_layers_tag`, CPU): the word `rd_replay_tool --layers` records with
  each draw (`port/render/tools/rd_layers_tag.h`: the list and the walk's ordinal of the command
  that drew it): every list 0 to 12 with ordinals 0, 1, a frame's worth and the largest the word
  holds give back their list and, with the frame's list counts, the index `--list` numbers; a
  lamps frame's list counts (398, 119, 477 and 76 commands in lists 0 to 3) put ordinal 27 at
  0:27, 398 + 16 at 1:16, 517 + 32 at 2:32 and 517 + 477 + 15 at 3:15; an ordinal at a list's
  count (a run flushed at the list's end) gives the count, printed `L:end`; a list below 0 or
  past 15 and an ordinal past the word's bits give -1, and -1 gives no list and no command; a
  replay that starts at list 11 counts from list 11, and a list before the first is refused
  ([RENDER_PERF_4.md](RENDER_PERF_4.md#the-lamps-shadow-strips-and-list-0s-layers-by-object)).
- `start_screen_present_test.c` (`start_screen_present`, lavapipe, 77 without a device; about a
  second): the start-up screen drawn by the renderer (`port/platform/start_screen_draw.c`) through
  `rd_present_blank`, its presented output read back (`rd_read_presented`). At 800x600 (4:3) and
  at 1280x576 (20:9) with a safe-area inset at the left and the bottom, the bar at a half: the
  overlay drew exactly the rectangles `start_screen_rects` gives for that layout (the ones the
  shaderless OpenGL screen clears), every pixel of the fill and of the rest of the track its
  colour, the word "ICO" lit inside the centre box, no other pixel lit. A 64 x 16 picture offered
  (`start_screen_offer_picture`) is drawn in place of the word at the place
  `start_screen_picture_rect` gives, nothing lit outside it and the bar; one offered from another
  thread (the title letters' worker's way) is drawn there at the next present; with the draw's
  clock a picture new after the word is at half its weight half of `START_PICTURE_FADE_NS` in and
  whole at the fade's end; a line under the centre is lit inside its box only; the music's
  speaker, On and Off, is lit inside its box and no pixel is lit beside it (the screen has no
  volume control); the change's look
  has its title lit inside the title box, its own bar and no word in the centre
  ([PLATFORM.md](PLATFORM.md) has the screen). The program links the music's symbol's drawer
  (`start_symbol_draw.c`) and has no case for it: `start_symbol_draw` checks the symbol on the
  CPU.
- `rd_mesh_test.c`, the `letters_disc` case (a shard of `rd_mesh`; its entry is in
  [TESTING_PROGRAMS_RENDER.md](TESTING_PROGRAMS_RENDER.md)): the start-up screen's title letters
  read from a disc image through `Packet.c`'s strip order (`port/platform/start_letters_disc.c`
  `start_letters_read_disc`): a picture comes back, within `START_LETTERS_MAX_W` by
  `START_LETTERS_MAX_H`, with some and not all of its pixels lit; the line names the pack the
  models came from and how many of the three the title's animation placed.
  `ICO_START_LETTERS_PACK` names the pack, `ICO_START_LETTERS_PNG=<path>` writes the picture.
  SKIP without a disc image.
- `rd_draw_pattern.cmake` (`rd_draw_pattern_mali`, `rd_draw_pattern_powervr`,
  `rd_draw_pattern_adreno`, `rd_draw_pattern_desktop`; `rd_draw_pattern.cmake`; issue 179): the
  draw pattern gate ([TESTING.md](TESTING.md#the-draw-pattern-gate)): the fixtures of
  `test/fixtures/lists/draw_pattern.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md)) once each
  under the profile's fakes with `rd_replay_tool --stats --game-selftests`, every count of each
  fixture's line in `test/draw_pattern/<profile>.txt` equal (the GPU draws and passes, the VU draw
  merge's draws, GPU draws, merged and alone, code 36's pairs fused, kept apart and each reason,
  under one pipeline already, the two-pass blend's draws drawn twice, their VU triangles and its
  colour pass alone, the pipelines made); a change fails with each count's old and new value and
  the sentence to update the table and name the change in the release's device checklist; a table
  marked `ungenerated` fails with the command that writes it (the target `rd_draw_pattern_tables`,
  `-DWRITE=1`). The path ran: the profile's fakes in each run's log, the game self-tests' line,
  every count's line, each fixture's declared `prepass_vertices` under `mali` and `desktop`, the
  two-pass blend's draws over the list under `mali`; SKIP without a device.

- `rd_diag_notes_test.c` (`rd_diag_notes`; `rd_diag_notes.cmake`, CPU): the display line's width
  note and the upload ring's grow words (`rd_diag_notes.c`, issue 179): the line at the start, the
  frame's width changed alone written once more with ` (written again: the frame's width changed
  from 512)`, later changes alone not, a change with another reason written without the words;
  the ring's words with no ring before, made and never used, made and used (`; the 32 MB ring it
  replaces was made 41.2 s before, last used 0.08 s before for 31 MB`), a new ring's note; short
  buffers cut and ended.
- `rd_ledger_block_test.c` (`rd_ledger_block`; `rd_ledger.cmake`, CPU; [SCENE_LEDGER.md](SCENE_LEDGER.md)):
  a block's models from made-up ledgers: a picture's triangles recorded less those left out, the largest
  first and at most six, a model wholly out of the picture or of the block before not listed, a stage's
  first block not given; the camera's eye and direction from its matrices (`rd_view_dir_math.c`).
- `rd_ledger_test.c` (`rd_ledger`; `rd_ledger.cmake`, CPU; [SCENE_LEDGER.md](SCENE_LEDGER.md)):
  the scene ledger's tally and text from synthetic scenes. A model left out by each reason in
  ten ticks, twice in each, five of them between ticks: its row reads `never drawn; left out by
  <the reason's words> in 10 ticks (5 with the cameras between ticks), 20 draws or parts` (the
  port's tests in pictures, between ticks; the whole object's box `times`), and the header's
  counts. A model built and never drawn nor left out reads `never drawn, no reason recorded, 1
  mesh built`, before the drawn rows, counted in the header; carried into the next stage it reads
  `built before the stage began` while a drawn or left out row is not carried. A drawn row reads
  back with `sscanf` as put in (831 ticks, 1662 draws, two a tick counted as one tick). The
  replay's half added into the game's (one row a name). The table full: 256 rows in order, five
  names past it counted, a known name still found, stray rows and reasons ignored; a long name cut
  to 23 bytes, no name `(no name)`. The effects line (`none`; fog's last strength, shadow
  volumes' triangles). The text's bounds: 58 rows, 48 listed and `10 more models not listed`,
  every line the ledger's and under 1500 bytes, a 40-byte buffer cut and ended, no buffer
  nothing. The kept stages: the last four, oldest first, then the stage in play. The cost: a
  draw's tally over 4 million calls under 40 ns on average or within six times a control loop of
  the same additions in the same run. One model one row from the call sites' name sources (the
  mesh's name cut to 23 bytes, a model pack's `<model> part 12` cut inside `part`, the box cull's
  and the hide's whole name, for names of 10, 18 and 30 bytes); the row cache looked up only at a
  new id or epoch. A row hidden by the game's flag reads `hidden by the game's flag (its display
  flag off) in 3 ticks` and the header counts it apart from rows with no reason; a drawn row's
  triangles hidden by the content table and drawn over an overlap; an unnamed `(a grid)` row of
  the draw filter. The rows listed (issue 221): past 60 rows the game hid, a model built in the
  stage and never drawn (10790 triangles, then one of 12) and a model left out at times are
  listed, in that order before the hidden ones, and 15 rows counted. Textures: the counts line, the failed ones by name with why, the replaced ones
  by name, the table bounded at 256. The cost of a busy tick (3000 draws of 300 meshes, 60 box
  drops, 100 skips) over 2000 ticks, printed and under 250 us.
- `rd_crack_nofog_test.c` (ctest `rd_crack_nofog`, `_gl`, `_gles`, `_tiler` on a tile-based GPU's
  limits and `_poison` with what the store plan leaves out of memory cleared to another value;
  `port/render/rd_crack_nofog.cmake`): the crack fill in a picture without fog
  ([RENDER_POST.md](RENDER_POST.md#without-fog)). Two VU meshes meet on a slanted line and share no
  corner on it, over a bright background. At Enhanced 2x without fog the background's dots along the
  line are gone with the fill, each in the colour of a texel beside it, nothing else and no depth
  changed, in one pass; after the glow's two alpha sprites the same picture; under a fog one fill,
  the fog's own, and none in that picture's bench row without the fog; none, and the bytes of the
  fill switched off, for the same pieces as one object under the draw filter (the model viewer), and
  the fill again in the room after it; none for the pieces locked to the camera over one mesh of a
  room beside a lit mesh (the ending's picture); the two triangles as one part of a room are the
  same bytes drawn as one mesh of two strips and as two meshes, with no fill in either (the picture
  does not depend on how a part is split into meshes); with a second part outside the picture, the
  same bytes and one fill with the visibility test off and on; none for the same triangles
  drawn without the VU (a film, a menu) and in a kept picture; under Original at 1x the dots stay.
  `rd_crack_nofog_checks` (the same program with `checks`): the start-up self-tests and the rate
  card in the window's order at Enhanced 2x draw no fill and say no line of it, the VU pre-pass
  check draws the pixels it draws with the fill off, and the game's first picture after them is
  filled. 77 without a device.
- `rd_switch_mem_test.c` (ctest `rd_switch_mem`, 3 s; Linux with glibc, not under a sanitizer): what
  the process holds over Graphics API switches (issue 243). The renderer made and ended on Vulkan
  (lavapipe) and OpenGL (llvmpipe) in turn, twice, with the start-up pipeline set, through the
  switch's own calls (`rhi_create_backend`, `rd_resume`, `rd_suspend`, `ico_mem_give_back`). After
  each end the allocator has no more in use than after the first (3 MB of room), and the anonymous
  resident memory is under a third of what it was with the renderer up. 77 without a software device.
- `rd_start_lost_test.c` (`rd_first_draw.cmake`): a graphics device lost in the start-up checks
  leaves nothing behind: the pre-pass's self-test on a device taken as lost, then the fog's and the
  checks after it, the rate card and the start-up set write neither results file and make no
  pipeline (`rd_start_lost_lost`); a loss inside the rate card leaves its file at `measuring`
  (`rd_start_lost_inside`); on a sound device both files hold results (`rd_start_lost_sound`).
- `rd_first_draw_layout`, `_tex`, `_fog`, `_selftest` (`rd_first_draw.cmake`): the renderer's own
  checks on llvmpipe taken as a virtual device whose driver compiles at a program's first draw, at
  OpenGL 4.3 without buffer storage: every pipeline drawn with when made, none left out, no GL error.
- `rd_upload_count_test.c` (`rd_upload_count`, `rd_upload_count_gl`; `rd_upload.cmake`): the texture
  uploads a picture makes, counted as the device's copies between settled pictures (issue 243). Two
  128x128 textures rewritten each picture in the Original preset: one upload each without
  mipmapping, four each under a TEX1 of MXL 3; the same bytes given again: none, also as a store of
  the same authored GS levels, and one for another level; the fog's table: one when it changes, none
  while it does not; another aspect, Original to Custom and back, two textures rewritten beside each
  change: those two alone; a texture stored under the TEX1 of its draws: nothing at its first draw;
  a texture bound before a mipmapped one keeps one level; levels that find no memory are none. A
  texture that changes while no draw samples it (also alone as `--hidden`): its object left out by
  the draw filter or beyond the picture's side, nothing uploaded, and nothing decoded behind the
  filter; drawn again, one upload; the filter's levels asked for meanwhile; its texels read
  meanwhile; a replay of part of a frame; SCENE after every picture byte for byte that with every
  change uploaded at once. The same for: ten changes in a row, no walk of the texture table (and none
  of the commands behind the filter), counted; a content kept, asked for only when it is drawn again;
  pictures between ticks and one shown again; the scene held while paused; the overlay as the only
  one that draws it; the camera probe's own commands; a film's picture, whose ring has room for it.
  The marks a frame's close makes (`rd__tex_need_marks`): one for 24 draws in a row with one texture,
  three for three runs, one a draw for two in turn, anew each frame, and a texture that only the last
  draw samples still goes up when it changes.
  `rd_upload_hidden_gles` is that part on OpenGL ES with the log's lines, `rd_upload_hidden_noprepass`
  and `rd_upload_hidden_nomerge` without the vertex pre-pass and without the draw merge.
  No device: 77.
- `rd_tex_phases_test.c` (`rd_tex_phases`, `rd_tex_phases_gl`, `rd_tex_phases_gles`;
  `rd_upload.cmake`): a 128x128 texture whose palette goes round in 28 states, stored a state a
  picture (or every second one) for two rounds: the first uploads each state once, the second nothing and
  copy no more than a picture at rest, and SCENE after each picture is byte for byte
  that with every change uploaded: the Original preset, the Enhanced filter's chain at 1x and 2x,
  draws that reach level 3, the TIM2's own levels, one state a texture pack's, every third state
  shown, the filter switched in the middle of a round. The bound: 675 MB available of a Chromebook's
  6580 (every state kept, in three shared allocations at most on Vulkan); 4 MB for one look (cut to 8
  states, all kept again a look later); the low-memory signal (none until a quarter more is
  available); the memory up and down at every look, 64 looks (6 cuts at most); a texture not drawn
  any more, whose states make room; a content that never comes back (given up). The renderer made
  again and the texture dropped: no state and no memory object left. The OpenGL ES run also wants the
  log's lines. CI's Windows job runs it on Direct3D 11 (WARP). No device: 77.
- `rd_ring_test.c` (`rd_upload_ring`, `_small`, each with `_gl` and `_gles`; `rd_upload.cmake`): the
  upload ring's size (`rd_ring.h`) over a synthetic scene, 60 draws of static meshes of 40 batches
  (code 32 and 36), 4 skinned ones. The estimate is at most 3 times what the picture writes and 256
  KB more: the first picture, settled ones, a stage change; no ring is made anew in settled pictures,
  at most one a frame slot at the stage change; no picture writes more than its estimate and no ring
  is made in the middle of one (the tightest is printed). `_small` (`ICO_RD_FAKE_RING=64`: the estimate's
  commands count as 64 KB): the ring grows in the middle of the picture, every draw is made, SCENE is
  that of the pictures after it, and pictures whose larger ring is refused leave no trace in the next
  that fits; it prints the longest growth's time. `_gles` runs without buffer storage and wants no
  byte sent as a buffer is made, counted at the driver's `glBufferData`.
  `rd_upload_ring_ab`, `_native` (the native draw, which reads the bones as it draws), `_gl`,
  `_gles` (`rd_upload_ab.cmake` over `lists/upload_ring.txt`): every PNG
  of the pass dump the same with a ring that grows before the pre-pass and is replaced before every
  11th command (`ICO_RD_FAKE_RING_EVERY=11`), each new ring filled with FF bytes, so a draw that reads
  a place in the ring nothing wrote again shows. `rd_upload_ring_fit` (`rd_upload_ring_fit.cmake` over
  `lists/upload_ring_fit.txt`): no picture of the fixtures writes more than its estimate, no ring is
  made in the middle of one, the tightest fixture printed. `ring_reads_check`
  (`tools/check_ring_reads.py`): no renderer source reads the ring's mapping but the diagnostics it
  lists. No device: 77, SKIP.
- `rd_upload_grow.cmake` (`rd_upload_grow`, `rd_upload_grow_gl`; `rd_upload.cmake`):
  `rd_upload_count_test --grow`, a texture drawn plain, then at MXL 1, at MXL 3, plain, at two MXL in
  one frame and rewritten, against the same with every chain made whole at once
  (`ICO_RD_FAKE_ALL_LEVELS=1`): SCENE after every frame the same bytes, each frame unlike the one
  before (its level was drawn), and the levels made growing 1, 2, 4. No device: SKIP.
- `rd_upload_ab.cmake` (`rd_upload_levels_ab`, `rd_upload_form_ab`, `rd_upload_form_storage_ab`,
  `rd_upload_trial_ab`;
  `rd_upload.cmake`): the fixtures of `test/fixtures/lists/upload.txt` in the Original preset twice,
  every PNG of the pass dump the same bytes: every mip chain whole (`ICO_RD_FAKE_ALL_LEVELS=1`)
  against the levels the draws reach, at the picture that uploads every texture and at the one after
  it, with fewer copies; the pixel unpack buffer against client memory on llvmpipe's OpenGL
  (`ICO_GL_FAKE_UPLOAD_MS`), without buffer storage (a 4.3 context) and with it, each run's line
  naming the form kept; `rd_upload_trial_ab` the same without buffer storage with desktop OpenGL's
  trial from the first upload (`ICO_GL_FAKE_UPLOAD_TRIAL=0`) and its line. No device: SKIP.
- `rd_upload_count_test --queue` (`rd_upload_queue_gl`, `rd_upload_queue_none_gl`; `rd_upload.cmake`):
  40 pictures that rewrite six textures of one size, on llvmpipe's OpenGL 4.3 without buffer storage.
  With `ICO_GL_FAKE_UPLOAD_QUEUE_MS=8` an upload from the unpack buffer counts as waiting for the
  picture drawn before it, once: the start sees no wait and the log must say client memory was kept
  in play (the rule on the least call kept the buffer, at 0.005 against 0.004 ms). At 0 none waits
  and the buffer is kept. Every time is made up, the start's too (`ICO_GL_FAKE_UPLOAD_MS`), so a
  busy machine's own waits decide nothing. On OpenGL ES: `rd_upload_queue_gles` (without
  `GL_EXT_buffer_storage`) and `rd_upload_queue_storage_gles` (with it) want client memory kept,
  `rd_upload_queue_none_gles` the buffer; `rd_upload_queue_checks_gles` (`--queue-checks`) draws the
  waiting pictures inside a start-up check, ends it, draws 40 more and wants client memory kept only
  after the end; `rd_upload_queue_send_gles` (`ICO_GL_FAKE_UPLOAD_SEND_MS=8`, no wait) wants it kept
  because sending the bytes to the buffer takes long.
- `rd_pp_judge_test.c` (`rd_pp_judge`; `rd_pp_judge.cmake`, CPU): the VU pre-pass timed in play
  ([PIPELINES.md](PIPELINES.md#the-pre-pass-timed-in-play)) on made-up pictures: it starts
  off; slower with it by 15 % it stays off, quicker it goes on and stays on in the next stage, within
  5 % the form in force stays, long pictures now and then change nothing; pictures 15 % either way at
  random turn it on in at most 10 of 1000 runs; five times slower is answered after 24 pictures with it
  at most and no other stage is timed; trials cut short are two a stage at most, a new stage has its own and one that lasts gives the
  answer; forty new stages each left early under a moving camera begin sixteen trials in all, and one
  line says that those cut short count now; after eight stages given up, or a stop, the pause menu's line is "can't be timed"; a step of
  3.94 s in any one picture of a trial changes no answer; the lines whole; the title's scene is timed, a movie or a menu
  is not, nor anything within 2 s of a loaded save state, on a device's own driver, with a pipeline
  missing or beside another attempt's; once a stage, eight a renderer; a renderer made again is timed
  anew, also after a hang's sign, and not after a device loss; what the pause menu says; the 10 s line;
  a stage given up has no answer of its own; the trial's beginning, the pictures a second in it by form and after the answer; `rd_held_make.h`: none
  in play nor in a hold's first half second, then a quarter of the hold at most.
- `rd_clock_step.cmake` (`rd_clock_step`): `ICO_GL_FAKE_CLOCK_STEP` on llvmpipe's OpenGL, one frame of
  `test/fixtures/lists/clock_step.txt` replayed 15 times, as a virtual graphics device and as one with a
  driver of its own: the time stepping back is "not taken as a reset" on the first and stops every
  trial on the second; 3.94 s ahead between two pictures or within one is in no gap and no picture's GPU
  time on the first, and is on the second. No device: SKIP.
- `rd_held_make_test.c` (`rd_held_make`): on llvmpipe's OpenGL as a virtual graphics device, the
  scenes start without the VU pre-pass: the start-up set holds none of its pipelines, the second set all
  15 stages of the record and the drawing ones, and each VU draw of the start-up set has its native
  forms there; 200 pictures of play and the start-up screen make none though three were asked
  for; a load makes the three one a picture, those of the draws with the pre-pass first, and no
  other; after an answer for on a picture with a new command, or one whose pipeline is missing, is
  drawn without the pre-pass and makes none; one eight pictures did not ask for is not waited for; a
  command left out of every picture has its planned pipeline made in a load before a picture goes
  with the pre-pass, and does not hold it off after that; another mesh in the same record whose
  alpha plans another pipeline is a new command, one that plans the same is not; no trial without GPU
  times nor of pictures with nothing for the pre-pass; a save state loaded in a trial ends it with no answer; a start-up check's replay is drawn
  with the pre-pass and not judged; a renderer made again after a hang's sign starts without it and is
  timed again. No device: SKIP.
- `rd_vu_env_ab.cmake` as `rd_pp_judge_ab`, `rd_pp_judge_alt` and `rd_pp_judge_same`, and
  `rd_pp_judge_keys.cmake` (`rd_pp_judge_keys`): the fixtures of `test/fixtures/lists/pp_judge.txt`
  on llvmpipe's OpenGL as a virtual graphics device (`ICO_GL_FAKE_LATE_COMPILE_MS`): every target the
  same bytes with the pre-pass and without it, and after replays with, without, without and with it;
  no pass recorded in the replays without it. `_keys`, the game's own start-up tests run first or not:
  every pipeline the frames draw with in the start-up set, but the entries a stand-in draws
  meanwhile and, with the pre-pass, its own. `_same` leaves the fake out: the switch
  changes nothing, the pre-pass draws. No device: SKIP.
- `rd_shot_draws_test.c`: a capture's character draws in words on made-up frames: the bones' largest
  value, ones not finite, the move since the tick before, a payload that does not hold them, the
  rows' limit, a short buffer (`rd_shot_draws`; CPU only).
- `rd_next_frame_test.c` (ctest `rd_next_frame`, about 42 s; SKIP 77 without a device; run alone): Frame
  rate Original's picture kept back until the next frame is open ([RENDER_THREAD.md](RENDER_THREAD.md),
  "The next frame"). Order: nine pictures with a mesh rewritten and a texture updated between them,
  and a cache texture stored again while the picture is held, its source overwritten right after,
  byte for byte the pictures of the render thread off, with `rd_frame_go`, without it and with it in
  the submit thread's GPU-first and ahead orders; again with
  a skinned mesh, a grid, particles, a shadow volume, a render-to-texture block and a text item's
  quads recorded beside the walk (`rd_next_frame_scene.inc`), each shown to be on the picture. Rate: a
  60 ms walk and a 45 ms game tick; kept back or handed over at the close, opening the next frame
  waits less than a quarter of the walk and a step's waits for the reads are under a quarter of the
  tick.
  Pictures: the window's gate and pace (`pace_original_ask`) on walks and ticks of 35/3, 45/3, 35/27,
  10/27, 40/25 and 50/28 ms: the pictures and the game's speed a second printed beside those of the
  picture handed over at the close, not judged (`pace_rate_test`'s `testOriginalBeside` asserts the
  rule on a simulated clock). Kept: a glow source's mesh
  rewritten in its own tick is judged by its new shape, `rd_reset_scene` hands over a picture kept
  back first, `rd_shutdown` drops the rewrites kept. By flags and not by the clock
  (`rd_next_frame_waits.inc`): a gate that answers `RD_GATE_WAIT` twice is asked three times, with
  what is busy read anew, and one picture is made; a close that asks with the picture before held in
  its walk is told the reads end now, the window's rule waits, and one picture is made; beside a held
  picture a mesh's rewrite and draw, a
  texture's hit, a target's view, the sweep of stale meshes and a pack's texture and mesh return with
  its reads open at Original and at 60, `rd_begin_frame` too, and a state load with them ended; under
  `ICO_RD_DECOUPLE=0` the first five but the rewrite go on under Original alone and the rest end the reads at both;
  with the registry full at 60, the picture's scratch meshes take no slot of the game's: the oldest
  mesh is rewritten beside it, and the next one made waits and takes its place.
- `rd_decouple_test.c` (ctest `rd_decouple`; 77 without a device): the game thread beside a picture's
  reads at 60 (`rd_beside.h`), by flags and not by the clock. Each picture is held at its
  interpolation until the next game step is whole: a mesh rewritten twice, a texture updated whole
  and in part, textures and meshes freed, made and drawn, a cache texture stored again (decoded on
  the game thread, then by two workers), a frame opened, recorded with a temporary target of a new
  size and one of a size a step before had, and closed. The step is not ordered before the picture's
  reads, so the thread sanitizer sees any record both touch. No read wait, the reads still open at the end, and every DISPLAY byte for byte the
  one made inside the step. Left out: with an idle wait that ends before the picture does, the
  presents of seven more frames are left out with no read wait, each saying so once and its wait
  counted as the display's, and the next picture is that of the newest frames. At the end nothing is kept and no texture, mesh or target of the runs is live.
- `rd_shot_thread_test.c` (`rd_shot_thread_gl` in an X server of its own, `rd_shot_thread_gles` on
  SDL's offscreen driver): the state picture read by OpenGL's compile thread while the renderer
  draws on a window with the wait hooks set (`rd_shot_late.h`), each read held until the
  test removes a file (`ICO_GL_COMPILE_TEST_HOLD_FILE`): the presents go on meanwhile, and the bytes are the
  read's with a wait; cancelled while held, never told; replaced, the first told none and the second
  has the picture; the renderer ended while held, told none. Then the lines of a present and a read
  over 50 ms (`rd_present_parts.h`): the text on made-up figures; the first read of each stage of
  the run named after 40 of the stage before, a place's after 40 of another's, and one of two calls in one
  function after 9 of the other; a read and a present at each stage of a renderer started again
  after a full count at every stage before it, their numbers going on; the present of the game's first frame, and of play's first, named after 40
  long ones before it, a start-up screen's picture moving no stage; a read of 60 ms
  (`ICO_RD_FAKE_READ_MS`) naming itself and its present, and without a compile thread the copy into
  the buffer naming itself, the same bytes through it.
- `rd_tex_zoom_test.c`: the texture level under the view's zoom (`rd_tex_zoom`, `rd_tex_zoom_gl`,
  `rd_tex_zoom_gles`; 77 without a device, after the record checks): a wall with K -148 and MMIN 3 at
  distances of level 0.5 to 0.9 is at level 0 with the smooth filter at 296 %, by one TEX1 whether
  the port or the disc's own code scaled K; at 100 % every bit of TEX1 is kept; a picture between two
  ticks has K at the zoom between theirs, and the draw of the tick before alone is put in before the
  half with its own; a texture whose levels are pictures of their own keeps the disc's K at 112 to
  296 % and between two ticks, whichever of TEX1 and the texture is recorded first, while one whose
  levels are reductions of its base is scaled; the same for a texture stored in the tick that first
  draws it, its decode still with a worker (also in the tick a zoom ends, and for new texels kept
  undecoded until a draw names them), while at 100 % the close waits for no decode; drawn, the wall enlarged has hard steps at its
  distance's level and none with the rule, and the texture with levels of its own has at 296 % the
  bytes of 100 %; under Trilinear and Anisotropic the zoom changes no byte.
