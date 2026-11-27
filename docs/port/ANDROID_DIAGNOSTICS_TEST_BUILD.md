# Android diagnostics: the test build for one report

Issue 179's test build, moved here from [ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md) (the
bench and the stall diagnostics it builds on are there).

## The test build for one report

Issue 179's reporter's phone (a Mali-G52) loses the device on some starts and runs slowly on
others; the candidates' bench (above) only ever ran on the owner's phone. The test build is a
variant of an Android release candidate made for that one report: it plays the opening by
itself, measures one switch at a time against the safest settings the phone ever ran, and ends
on a screen with one file to attach. It is never a release.

- **The build.** CMake `ICO_DIAG179=ON`, only with `ICO_RC_TOOLS=ON` on Android (refused
  otherwise), from Gradle `-PicoDiag179=true`, which `tools/package_android.sh` passes for
  `ICO_PKG_VARIANT=diag179` alone: `dist/ico-pc-<label>-android-diag179.apk`, the same package
  name and signing as the candidates (it installs over them and keeps the player's saves and
  settings). `tools/check_rc_text.py --diag present|absent` checks its marks are in that package
  alone. Every new file is compiled under `ICO_DIAG179` alone, and every hook in an existing file
  is inside `#if ICO_DIAG179`, so the normal candidate and the release build the same objects as
  before.
- **The calls.** `window_diag179.c` takes the bench's three calls in place of the bench
  (`window_bench_start`, `_picture`, `_pump`); its start-time settings are set by
  `window_diag179_env`, which `ico_window_switch_wait_hooks` calls right before `rd_init`; robust
  access is asked for in `main_android.c` before anything reads it. The run is one named probe
  (`ico_diag_set_probe`): a device loss inside it counts on no loss step, starts no robust step
  and its loss dump is not replayed, so nothing is written into the settings for it. The
  build's own settings are environment words and the renderer's own switches, in memory alone;
  the new game it plays is never saved.
- **Nothing of the player's written.** Every file the build writes is under `logs/diag179/`:
  `ico_host_logs_dir` names that folder (so the log, the run before's log, the start-up activity
  file, the marks, the last-run record, the loss and slow-scene dumps, the bench's tables and
  pictures and the progress file all go there), and `ico_fs_diag179_root` (host_fs.h, set first
  thing in `main_android.c`) refuses every other write, move, remove and folder through the
  port's file layer (said on stderr, counted). `ico_config_save` and the first run's settings
  file write nothing. The Vulkan pipeline cache is a file of the build's own in `logs/diag179`
  (`window_diag179_env` names it before the device): the first start seeds it from the game's
  cache file (read only), each later start is warm from the one before, and a start that ended
  inside a part's start drops it (as the release drops its cache after a driver crash while it
  built a pipeline, `diag_host.c` `driver_crash_plan`; after a device loss the release keeps its
  cache and writes no more of it, `vk_pipeline.c` `vkr_cache_write`, so a file a loss leaves is
  the release's own case). A driver crash while a pipeline is built in any step drops it too:
  the build names its own cache to the crash handler (`ico_diag_set_pipeline_cache`), whose rule
  (`diag_host.c` `driver_crash_plan`, the activity's "creating ... pipelines" note) deletes the
  named file. The player's `config.toml`, saves, states, the game's pipeline cache
  and the game's own `logs/` stay byte for byte (`diag179_fs`).
- **Starting again by itself.** Between parts, and after a loss the process survives (the
  window's loss and hang handlers call `ico_gpu_driver_android_device_lost` first; this build
  marks the step in flight lost with its breadcrumbs, saves the progress and goes on from there),
  the app starts itself again: `DiagRestart.java` (in `android/app/src/diag179/java`, which
  Gradle adds for this variant alone) starts the launch intent in a new, cleared task and ends
  the process (`Process.killProcess`, not `Runtime.exit`: no native exit handler runs while the
  render thread may wait on the driver). A process the system killed outright cannot restart
  itself: the player opens the app again.
- **The starts.** A start the app makes itself costs the player nothing and counts on its own
  bound, 32 (`ICO_D179_SELF_RESTARTS`: the build marks it in the progress file before it
  restarts, `restartAsked`); a start by hand (a process the system ended outright, a restart
  that did not come) counts on the cap of 8 (`ICO_D179_RESTARTS`). The 32 holds the worst case of
  a phone that loses the device at every risky step and survives it: stage 1's end, and the
  losses G4 2 (its start and its run with the breadcrumbs), G3 17 (base_self4 1, c_aligned and
  c_unaligned 2 each, six halves 2 each: the bisection's deepest path), G1r 2 (the narrow scopes
  and their run with them), G2 5 (each judge's subject), G2b 1, 28 (a part whose last step is
  lost has no part end of its own; the dry-run package's two steps add 2); a part's own start
  lost closes its risky steps, fewer. A
  start that asks first (it stopped unexpectedly) and goes on into a part with its own start-up
  tests starts the app again, one start by the app more. With the starts by hand alone, what
  answers first comes first in the run's order (part 4's start, part 5's start with c_none,
  c_one, c_aligned and c_unaligned, right after stage 1), and a breadcrumbs' second run is made
  only beyond the starts by hand those still need (`ico_d179_hand_reserve`); stage 1 is never cut
  for them. G1's base is always the first start's. A loss in the last start the test may make ends the run
  there, its answers written and zipped before the loss box, and a start past either bound shows
  the end screen at once. `diag179_plan_test` runs every risky step lost (survived: every part
  completes; by hand: G1's base, part 4 and part 5's start answer, the rest says why not) and
  the deepest bisection lost and survived (within the 32).
- **The parts.** The steps run in start groups, each a process start with its own start-time
  settings (`diag179_plan.h`): the first is the safe base, the configuration of the start that
  ran with every attempt off after a lost one (the loss ladder's second row, `ICO_LOSS_ROW=2`, whose first now keeps the pre-pass: no vertex pre-pass,
  no zero-area cull, twins, fast pixel build or one-pass blend, no index compaction, no in-play
  judge; robust access on). Between parts the screen asks the player to open the app again (an
  Android app cannot start itself again from the background); it asks at most 8 times in all.
- **The two stages.** Stage 1 is part 1 and the lean pre-pass part: every step that cannot lose the
  device (the safe base, the costs, the picture checks and one live configuration, the release's
  own pacing; its answers zipped at the part's end for the between-parts screen's Share button;
  then the vertex pre-pass by the compute record with every speed-up off, robust access off, no
  start-up test, no compaction and no one-pass blend, the form
  an earlier release ran on this phone for ten minutes without a loss, its baseline and the live phase). At its end the
  screen says "Part 1 is finished. Please tap Share now and attach the file."; stage 2 begins
  after the share menu opened and two taps on the top half ("Did the file go?"), or two taps
  without sharing,
  and a start that finds stage 2 next with neither shows that screen again on the safe settings
  (`ico_d179_gate_open`, `ico_d179_gate_mark`; the results say which). Stage 2 runs the known loss
  triggers by what each answers for its risk: part 4's reproduction of the release's start, the
  compaction (its start, `base_self4`, `c_none`, `c_one`, `c_aligned`, `c_unaligned`, then the
  bisection), the narrow scopes (on the safe settings, a part of their own), the vertex pre-pass's
  part and the start-time forms. In the owner's dry-run package its two steps are a part of their
  own first in stage 2. The labels (1) to (5) below name the parts; the run's order is (1), (4),
  (5), the narrow scopes, (2), (3).
- **The results on the disc at every step.** `logs/diag179/diag179-results.txt` is the answers so
  far (`ico_d179_summary`), rewritten whole at each change of a step (its begin, its end, a stop:
  written beside, synced, then moved into place, so it is never half a file). While a step runs
  its first lines name it ("about to run <id> (...)"), so a run that stops at any point, the
  phone with it, has lost only that step and the file says which. The first lines also say the
  stages' state and the gentle rules' numbers.
- **The Share button.** The lower half of every still screen (the first, between parts, the
  stopped-unexpectedly screen, stage 1's end, the end) zips what exists now and opens the share
  menu (`share_now`); the screen's clocks stop while the app is behind it.
- **A start that stopped unexpectedly.** Every start first writes "start reached" (the progress
  file, `window: diag179: start reached: ...`), and every designed end writes its end
  (`ico_d179_mark_ended`: a part's end, the app's own restart, a loss's handler, the end screen).
  A start that finds the end missing runs nothing on the part's settings: on the safe settings it
  shows "The last run stopped unexpectedly at: <step>." (one tap on the top half goes on, two
  stop; no tap in 30 s, the share screen, which never goes on by itself:
  `ico_d179_stopped_choice`), at every start until answered. A changed boot id
  (`last_run_boot_now`): the phone restarted or was switched off; the step in flight says so,
  and a risky one's risky kind in its part is not run (`ico_d179_set_boot`, `ico_d179_resume`).
- **The run's settings.** Before the renderer takes its settings (`window_diag179_video`, in
  memory alone), the scene is put at a whole-number scale at or below the window's (a
  window-sized or fractional scale gives the zero-area cull's start-up test no lattice, so its
  step would say "refused"), and anti-aliasing and upscaling go off; the player's glow, frame
  rate, aspect, height, texture filter and motion blur are kept, and the results' head says
  which answers depend on them. A switch that cannot apply on the device says so with its reason
  (`rd_bench_d179_not_here`): the one-pass blend on a GPU with dual-source blending (no pair is
  drawn in two passes), the clear carry while the lamps' 4-sample pass holds it on. Costs are
  judged by the GPU's time where its stamps are valid (`ico_d179_res_by_gpu`; on the owner's
  phone its quartile range was 0.03-0.15 ms against the picture's 0.4-3.2 ms), else by the
  picture's. Before the app's own restart the run writes its clean end (`last_run_end_clean`), so
  the next start reads the restart as one and not as an unexplained kill.
- **The gentle rules** (`diag179_plan.h`, tested). The GPU busy at most half the measuring
  (`ICO_D179_DUTY`): each kept picture's replays are followed by an idle gap as long
  (`ico_d179_gap_ms`, `ico_d179_dir_rested`). A bench step runs one kept frame a pump
  (`ICO_D179_DO_BENCH_FRAME`); the gaps and the heat waits are the director's holds, so the game
  keeps presenting, input and the app's lifecycle are served and the watchdog is fed: no wait
  holds the game thread but a frame's own run and, on a lost device alone, the 10 s for the app's
  own restart; each frame's
  untimed replays and each block's warm-up come after the gap, alike for base and variant, and a
  5 s still screen ends each part. A kept frame is read for its own run alone, only when three
  times its bytes and two readbacks fit in a quarter of `MemAvailable` (`ico_d179_frame_fits`;
  else left out, said in the note and the results); the readbacks are freed with each frame and
  the share zip is written as it goes. No step begins at Android's thermal status moderate or
  above (`window_thermal_now`, `ico_d179_hold`): it waits for light, 3 minutes at most, then the
  part's steps left are not run; the waits are in the results. No step draws more than the game
  does at the player's settings (`ico_d179_step_load_ok`: not the lamps at full size, the other
  picture size only where smaller, as fast as it goes only where the player plays so or the chip
  is already busy all the time). Every step's worst case is the app's own
  (`ico_d179_step_worst`); no step makes the GPU hang.
- **The parts and their steps.** (1) The safe base: the opening played and kept, the baseline
  against itself, then each of the per-pass stamps, the occlusion test, DATE's shared set-up, the
  DATE set-ups' cost, the volumes' stencil-only entry and own pass, the shadow box, the glow's
  paste entry and the lamps' sample count and size, the AURA_WORK clear cut, the crack fill, the
  present from SCENE and the three pass cuts (each the other way, `rd__pass_cut_force`), then
  the live phase. The barrier scopes narrow (the form of the first loss on this phone; the
  uploads' order follows the scopes) run in stage 2 on the same settings, a part of their own
  after the compaction. (2) The vertex pre-pass by the compute record,
  the speed-ups' own start-up tests run but none drawn in play: its start (a step: a loss in it
  is found at the next start, and that part then runs lean, without the tests), the baseline,
  and each of the in-play judge's subjects at its on arm alone (`rd__ab_bench_force`: the
  zero-area cull, the twins' two classes, the fast pixel build, the one-pass blend's small form).
  (3) Every corner read and the one-pass blend's whole form: the
  baseline (its pictures against part 2's, the flat outputs' answer) and the whole form's step.
  The vertex stores are not offered on this GPU, MSAA is a setting that makes the targets anew
  and is not switched, and every other attempt-ledger row is named with why it is not run here
  (`ico_d179_cover`; a new row without its entry does not build).
- **The live phase (stage 1, the lean pre-pass part).** Pacing cannot be answered on kept frames.
  After that part's baseline the opening is played again to the first room (nothing kept, never paused), and the room
  is held under each configuration in turn, 2 s to settle and 15 s measured, in two rounds:
  Frame rate Original with one picture on the graphics chip at a time (the Arm row's order),
  Original with two (the release's own form: one at a time off at run time and the ahead order
  that the start held off for one at a time alone opened, so its verdict decides it as in the
  release, `rd_bench_live_one`; each line says the ahead order's state, `rd_bench_live_ahead_words`),
  uncapped (pictures in between) with one and with two, and Original with one
  at the other resolution step (1x or the window's size: the vertex against the pixel cost). The
  settings change in memory alone (`ico_video_set`, never `ico_video_save`) and are put back
  after the last. Each configuration's line (`window: diag179: live: <id>: ... ends: ...`)
  gives pictures a second, the presents' intervals (median, 95th percentile, longest, the share
  over 1.5 times the median), the GPU's time and the gap in numbers of the pictures still
  followed (`rd_overlap_now`); the 10 s rate, evenness and gap lines between its begin and end
  lines are its own. A start after a loss reaches the room again by the opening before going
  on, at most twice a start; past that, or a room not reached in the wait's bound, the live
  steps left are not applicable with the reason.
- **The start that closed the app.** (4) One start as the release that lost the device on this
  phone began: the speed-ups' start-up tests (the twins' among them) with the index compaction
  drawn from the first picture (`ICO_D179_CMP_START=1`, the gate open with every draw taken).
  Its two companions are part (2)'s start (the tests, no compaction) and part (5)'s (the
  compaction, no tests), so a loss here alone says the two together are needed. It runs before
  the bisection, its starts kept (above): it is the one start that lost the device in the
  release before this build.
- **The index compaction, last.** (5) Its own part: the Mali-G52's form tried by its own start-up
  test (`ICO_RD_VU_COMPACT_ARM=form`; no speed-up's start-up test in that start, since the loss
  that closed the app was in the twins' test with the compaction), then never drawn in play (a
  gate in `rd_vu_compact.c`), only in the steps, each a filter on the replay's planned draws
  (`ico_d179_cmp_take` after every candidate is planned in `rd__vu_compact_add`: the lists, their
  places and the keep stage's work are the full compaction's in every sub-step, and a draw the
  filter leaves out only reads its own list, `rd__vu_compact_find`; the value it reads is the
  drawn list's smallest, the call's `lo + raise`, never the source's first index, which is a
  kick times 4 plus a corner and so always a multiple of 4): the baseline with its memory layout
  (the gate shut); the lists made and kept with no draw from them (`c_none`: a loss there is
  the plan's work alone, not the compacted draws'); one draw a picture starting at a multiple
  of 4 (the only shape that ran clean on the phone); the draws whose smallest drawn index value is a
  multiple of 4, then the others (a smallest value off the multiple of 4 is the shape suspected, ROOT179's S1);
  when both ran clean, list 0's draws and the others, the draws in the first and the second half of the picture's
  lists, then every draw; then the halves by ordinal of the sub-step that lost the device, its
  first half first, the other half where that ran clean, deeper where a half lost it
  (`ico_d179_cmp_next`, up to 6). Each sub-step's most draws compacted in a picture and their
  meshes are kept with it (the halves' widths come from them). A picture whose stamps came back
  unwritten turns the compaction off for the start (its own health check): the sub-step counts
  as lost and the next one needs a new start. The answer names the narrowest sub-step that lost
  the device: its kind of draws, their ordinals, their meshes and the breadcrumbs' pass.
- **The breadcrumbs.** The Mali-G52 offers no checkpoint extension. The Vulkan backend can
  write the renderer's pass ring marker into a host-visible word on the GPU itself at each
  pass's begin and end (`vk_crumb.c`, a fill after an all-commands barrier, outside the pass);
  after a loss the words name the last pass the GPU began and the last it finished, from the
  pass ring, in the step's note before the app ends.
- **The breadcrumbs' two runs.** Their barrier orders every later copy after all the GPU's work
  before it, so a race between passes or with the uploads (the narrow scopes' whole question)
  cannot happen with them on, and their costs are not the step's. So a risky bench step and part
  4's start run first without them (the true timing; a loss is then named by the step and the
  picture alone, and the costs kept are that run's); a loss there sets the step to run again
  at the next start with them (`ico_d179_end`, `ico_d179_crumb_rerun`; the start's breadcrumbs
  from the first pass, `ICO_D179_CRUMBS_START=1`), to name the pass, said to be a different
  timing. The step stays lost (the first run's answer); its note holds both runs, "ran clean"
  saying their waits hide the cause. The second run is made where the pass is the answer still
  missing: the narrow scopes, part 4's start, and each compaction sub-step (the root cause's
  pass; the bisection goes on from the first run's loss); a judge's subject is its own answer,
  so it loses once ("the subject itself is the answer"). It is made only beyond the starts by
  hand kept for the first answers.
- **The journey.** The build presses the game's buttons itself (the pad script in memory,
  `ico_pad_script_parse`; no setting), following `port/input/pad-boot.txt`'s map of the boot:
  the boot's signs take LEFT, confirm and START in turn (each advances the sign that is up or
  does nothing there); the opening demo (layout 55) plays until its picture is kept, then START
  skips it to the title (`op.c`); the title with saves is Continue (item 49) or New Game (item
  50, the Settings row under it: `layout_action.c` `la_title_continue_or_new`), whose first
  cursor place is the disc's own data, so the build confirms where the cursor is, and on the
  Continue screen or the Settings menu goes back and tries Down, then Up; the title without
  saves (layout 13) and the vibration choice (layout 9) confirm; the New Game screen starts on
  START; the scenes from stage 41 play themselves. On the title menu the cursor is read from
  the game (`ui_mouse_d179_menu`: the layout's current item, and whether it takes a press, its
  fade over and its card check decided, as the pointer's layer reads them): nothing is pressed
  before it takes one, the cursor is moved Down (Up where a Down did not move it) until it is on
  New Game, and confirm is pressed only there; a confirm that still went the Continue way is
  Back, at most 3 times, the moves at most 12. Where the menu cannot start the new game (or no
  ride in comes in 5 minutes), the next start, once a run, enters the opening at the ride in
  itself for every part (`ICO_START_STAGE`, the developer start, `debug.c`
  `debug_TryToGetStartStage`; not the end screen's start, which starts no game; a journey keeps
  the opening's frames until those from the ride in to the first room are all kept,
  `ico_d179_scenes_kept`, and plays alone only then; the start-up tests run before any stage, so part 4's reproduction is
  the same; Main switches to that stage in place of stage 1, `debug.c` 990-1010), the still
  screen then the pause; the results say so. The other ways in were weighed: the attract runs in
  stage 1 (the title's own layouts, `window_scene.h`), not in the opening's stages; Skip the
  opening skips the logo and the demo and still needs the menu (`options.h`
  `ico_opt_skip_opening`); the build ships no save state to load. A
  press is decided from the screen alone,
  held still 0.4 s first: confirm and START only on the title menu, the vibration choice, the
  New Game screen, the title's opening and the boot signs before the menu was first seen; Back
  on the Continue path (the card check, its file lists, the load), the port's Settings and its
  quit question, and any other screen at the title once the menu was seen, so no press can load
  a save. A stage outside the opening's order (title, 41, 42, 43, 45, 40, 3) ends the journey
  (a save loaded, or past the first room). Without stage 41 after 5 minutes, or after 10
  minutes in all, the journey ends and the steps run on the pictures kept (the results say so). One frame is kept from each of the
  reporter's stages (the title's opening, the ride in, the boat, the two halls, the cage, the
  first room: `ico_d179_pick_picture`'s settle counts, the boat at its most triangles, the halls
  drawing the statue or a guard, every frame at least half its stage's most triangles), written
  as `logs/diag179/frame-<n>.rddump`, so later starts load them with no play. In the first room,
  START opens the pause, where the steps run.
- **A step.** Before it, `logs/diag179/progress.txt` is written with the step "running" and what
  is in flight (fsynced and moved into place); after it, its outcome. A start that finds a step
  still running marks it lost (the device was lost, the graphics chip hung or the app was
  closed) with what was in flight, and never runs it again; one the app was ended inside in the
  background runs again, at most twice. A bench step runs the kept frames with the baseline and
  one switch (`rd_bench.h` `RD_BENCH_SET_ONE`, `rd_bench_one_set`), timed with spread and, for an
  exact switch, picture-checked as the candidates are; the baseline's own step compares it with
  itself.
- **Time.** The measuring is bound to 15 minutes (`ICO_D179_BOUND_MS`): each bench step's time a
  frame is the bound left over the bench frames left, kept to 1.5-6 s; past the bound the bench
  and live steps left are skipped. The graphics preparation of every start still to come (one a
  part left: the last start's own, measured, else 4 minutes), the journeys and the why's
  reserve are outside it and counted in the first screen's estimate.
- **A start that cannot show its first screen.** Robust access is on only on an Arm Mali, decided
  from the chosen Vulkan device's vendor id 0x13B5 just before the device's robust choice reads
  `ICO_GPU_ROBUST` (`vk_device.c` `vkr_d179_robust_pick`), as the safe base ran it there; any
  other GPU keeps the release's choice, and the results' head says which; the window sets it
  before its own robust step from the last start's record, and the lean pre-pass part runs with
  it off. The first screen's check judges the build's own drawing, never the game's picture:
  while it runs the renderer clears two 8x8 blocks, magenta then green, into DISPLAY's top-left
  corner (`rd_d179_marker`, render passes whose area is the block, Vulkan alone), and DISPLAY is
  read back about once a second (`rd_read_display`) into `ico_d179_blank_step`: the marker seen,
  whatever the game shows, lets the run go on; ten reads over nine seconds without it record
  "the screen shows nothing of what the build draws" and show a system box ("Continue anyway" /
  "Share the log") that goes on by itself after 30 s, so this check never ends a run; failed
  reads, or a minute without a verdict, are "could not check the first screen" and the run goes
  on. A start whose first screen is not upA start whose first screen is not up
  60 s after the renderer began says so in a system message box with what it was doing
  (`ico_diag_last_step`) and the log's folder (`first_screen_watch`). A progress file that
  cannot be written shows "The test could not start: ..." with the log to share, and the app
  never starts itself again then (the counts that bound the starts are not on the disc). The
  boot before the first stage loads (stage -1) does not end the journey.
- **The owner's dry run.** `ICO_PKG_VARIANT=diag179-dry` (Gradle `-PicoDiag179Dry=true`, CMake
  `ICO_DIAG179_DRYLOSS`, only with `ICO_DIAG179`) builds the same test build with two more risky
  steps in part 1, after its safe steps: `dry_fake_loss` (the backend's own reported-loss fake,
  `rhi__test_lost_fake`, at the 4th replay of a baseline step, the breadcrumbs armed: the
  window's loss handler, the progress mark, the breadcrumbs' words of real passes, the
  self-restart and the resume) and `dry_kill` (the process ends itself, SIGKILL, mid-step: the
  stopped-unexpectedly screen and the "lost, never run again" mark of a dead process). No step
  makes the GPU itself hang: a deliberate hang can stop the phone's own screen or restart the
  phone, outside the app. Each is never run again; the results' `(dry run) the loss recovery:`
  lines name them. The reporter's package holds none of it (`check_rc_text.py --dry absent`; the
  dry package `--dry present`), and the dry package writes no install mark.
- **The sizing.** A step is sized by the samples its answer needs, not by a time budget
  (`diag179_plan.h`, the sizing; the 15 minutes are a ceiling only): on the three frames that
  matter (the boat, the hall of stage 43, the first room) each variant once untimed, the base's
  picture time, after the idle gap a warm-up of the baseline until three picture times hold
  within 5 % (0.5 s at least, 2 s at most: the GPU's clock back up), then base, variant, base,
  each block 1 warm-up and 3 timed (a second round of the frame, merged, only where the first is
  not decisive: an effect within twice its spread, `ico_d179_res_decisive`, no picture rounds
  again), and for an exact step
  4 picture rounds; an effect not beyond the larger of the base's quartile range and the rounds'
  range, every round the same sign, reads "not resolved: spread X ms against an effect of Y ms"
  (`ico_d179_resolved`); per-pass stamps a switch at a time are not in the bench's result (the
  `passes` step times every pass on the base); on the other kept frames an exact step's picture rounds alone
  (`d179PicOnly`, no timed block); a frame where the switch does not apply costs no replay.
  A part after the opening's boots at the first room (`ICO_START_STAGE`; G4 at the title as the
  release started), so the opening is played once; what is lost: the second part's pacing lines
  through the opening's stages (the first room's are measured). The live phase holds 5
  configurations 10 s each after a 2 s settle; the second round runs only for a configuration
  whose two halves disagree (`ico_d179_live_second`). The estimate is `ico_d179_model_ms`, the
  kept frames' own picture times once part 1 measured them, else the reporter's Mali-G52's.
- **No wait without a bound.** What each pump does is decided by `ico_d179_dir_tick`
  (`diag179_plan.h`, the director) from what the game shows; `window_diag179.c` only does it.
  A step waits for a still screen (the title menu or the pause, held 2.5 s): at the title the
  presses above lead to the menu, elsewhere START is pressed every 4 s to open the pause. One
  wait is bound to 90 s and a part's time away from a still screen to 3 minutes; a bound that
  runs out makes the part's bench and compaction steps left not applicable, with the stage and
  screen it was held at, and the part ends. The clocks count the app's time on the screen alone.
  A journey paused outside the first room is set playing again (START). After a lost device the
  screen says "The graphics stopped ... Close the app and open it again". A two-at-a-time live
  configuration whose ahead order has no verdict yet is held up to 15 s longer, and its line says
  how many pictures were submitted ahead and, where none, why (no verdict in the time, or the
  verdict kept it off).
  `diag179_plan_test` models the pump under games that hold the menu, stick in play or on an
  unknown screen, flicker, jump at random, go to the background, and answer the presses: every
  start ends within the director's own bounds and every run ends.
- **The screens.** Plain English: the first screen (what this is, how long, that the screen may
  go black or the app close and opening it again goes on), the step line ("Step 14 of 58: ..."),
  the reopen ask, and the end: "Finished. Tap Share and attach the file to the issue", sharing
  `logs/diag179-<date>.zip`: the answers, the progress, every start's log (each start keeps the
  one before as `start-<n>.log`; the logs are never left out), every start's exit record and
  system log before it, the newest loss and report captures, the bench's table, the
  differences' pictures and last the kept pictures that differed, under 24 MB, the pictures
  left out first. A tap skips the step on screen; two taps end the test at once, during a step too (the
  first stops it, the second ends the test, `s_benchTaps`). The screen is
  kept on as in every build.
- **The answers.** `ico_d179_summary` writes `logs/diag179/diag179-results.txt` at every step
  (above) and, at each share, the same lines into the log (`window: diag179: result: ...`), ordered as answers: (a) what loses the
  device and where (each lost step's note, the compaction's narrowest sub-step), (b) what changes
  the picture (each exact step that differed, on which pictures; a later part's baseline drawing
  a picture otherwise than the part before's; a baseline that does not reproduce itself), (c)
  each switch's cost or saving per scene against the base, with the delta's rounds and whether
  it lies outside the base's spread, (d) each live configuration's rate and evenness, (e) the
  resolution step's and the vertex pre-pass's cost, then the steps not run with why. The share
  zip holds the results, the progress file and the log first, then the run before's log, the
  bench's tables, the differences' pictures and the kept frames that differed while it stays
  under 24 MB (an issue's attachment is at most 25 MB). `tools/report_read.py` section 12 reads
  it.
- **A switch that does not take effect.** The step's switch's own state is read before every
  replay the bench posts (`rd_bench_d179_watch`: the scopes, the pass cuts, the per-pass stamps,
  the occlusion test's mode, the judge's forced subject and the draws it changed, the
  compaction's gate and the draws it compacted). A switch that applies but never took effect is
  "not applicable: the switch did not take effect", with no numbers kept. The proof for a judge's
  subject is its counter of replays that drew through it (`rd__ab_bench_used`), not the
  picture, and the subject's run line after the step (`rd_bench_d179_subject_text`, the
  `--stats` line: its draws, by class, and its refusals) is logged beside it.
- **The twins on each kept picture.** For the twins' two subjects each kept picture's line
  says its passes through them, or, where none took one, "not run on this frame: N passes
  refused for <reason> (<each reason's count>)" (`rd_bench_d179_subject_frame`): a picture where
  every pass keeps its alpha test is an answer about why that attempt pays nothing there.
- **The run's end.** Every way a run ends (nothing left at a start, the last part done, the
  cap, the player's two taps) goes through `ico_d179_finish`, and the end screen writes the
  answers; the host tool's end-screen start writes them too.
- **A subject its own start-up test refused.** A judge's subject that may not be tried in this
  start (`rd_bench_d179_refused`: the twins off after their test, the camera rule's clipper
  check not clean, the zero-area cull, the fast pixel build or the one-pass blend refused) is
  not run: "not run: refused by its start-up test: <its run line>", the clipper check's verdict
  first for the camera rule. That verdict is itself an answer (the reporter's phone passed the
  clipper check in an earlier release: a refusal now is a change on that phone).
- **The why's reserve.** A step whose picture differs runs the why's steps (up to 120 s a
  difference). Their time comes from a reserve of 120 s inside the bound
  (`ICO_D179_WHY_RESERVE_MS`): it is in the first screen's estimate and kept out of the steps'
  frame budgets, each why's ceiling is the reserve left, and a why the spent reserve cuts says
  so in its line and in the step's note. A difference never takes the run past what the first
  screen said.
- **The bound on starts.** A part's steps come from `ico_d179_step_pick` and its end from
  `ico_d179_part_end` (the window and the host tool alike), the progress written after each. A
  start opened by hand past the cap ends the run at once with its answers (`ico_d179_start`).
  `diag179_plan_test` models the whole run for every pattern of one or two losses or background
  ends and for an event at every k-th step: each start advances the steps, and every run ends
  within the cap's starts.
- **On another phone.** The same build runs on any Vulkan phone: a step whose switch changes
  nothing there (the narrow scopes on a phone already narrow, one picture at a time off the Arm
  row) is said "not applicable", nothing ends the run; the compaction's `form` makes any device
  draw the Mali-G52's form with its own start-up test.
- **Host tests** (a build folder with `ICO_DIAG179_HOST_TEST=ON` and `ICO_DIAG179=ON`, refused
  with a version label and off Linux; never a package): `rd_replay_tool --diag179 SPEC`
  (`rd_diag179_tool.c`) and `rd_diag179_forces`, `_crumbs`, `_crumbs_sync`, `_live`, `_seq`
  (`test/rd_diag179.cmake`) on lavapipe: every force against the base with the proof it was in
  force, the compaction's filters counted against the planned draws, the breadcrumbs (with
  synchronisation validation), the live toggles, and the whole run over simulated starts
  (`diag179_seq_env_test` makes each start) with planted losses, a kill and a picture fault.
- **Tests.** `diag179_plan`: the table, the file's round trip, a planted loss (the next start
  marks it, names what was in flight and goes on after it), a step ended in the background, the
  reopen cap, the time bound, the player's skip, the picks and the journey's presses, a part
  whose start was lost, the ledger's cover, the compaction's filters and the bisection's order
  (a loss in the unaligned draws narrowed by halves to five draws, the passing shape's own loss,
  every split clean with every draw lost, nothing lost), the live phase's numbers from made-up
  records and their line, and the answers' words from a planted run (a loss with its
  breadcrumbs, a picture's difference, a priced cost, a start-time form's difference, the pacing
  lines, the compaction's answer) and from an empty one; the gentle rules and the director's
  holds; a phone restart and a kill seen at the next start; the stopped screen's answers; the
  share before stage 2 and its order; `report_read` section 12. `rd_diag179_seq` checks that a
  killed start's results name its step, the next start asks, and the gate comes once.
