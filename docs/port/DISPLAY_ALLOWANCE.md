# The present allowance

How many pictures between the game's frames a step may make: a part of [DISPLAY.md](DISPLAY.md)'s
pacing kept on its own page (the file cap of `tools/check_no_rom.sh`). The log lines are in
[DISPLAY_STATS.md](DISPLAY_STATS.md).

## The rule

On the timer path and under the lock a step's presents of a frame already shown (the in-between
ones; a new frame's present is always made) are held to an allowance (not with vsync off and the
frame rate uncapped with the render thread on: [there it only measures](DISPLAY.md#further-presents-and-the-game-step)), so the simulation, whose clock
the audio follows, is never held below real time by presents nobody needs
(`port/platform/pace_policy.h` (`PaceBudget`); `port/platform/pace_policy.c` (`pace_budget_*`)).
On the timer path it is the last term of the refusal after the cost guard of [the pacing](DISPLAY.md#pacing), which stays as it
was: a further present of a frame already shown is refused once the step has made as many presents
(the new frame's included) as the allowance (`pace`). The timer path's allowance starts unbound
(`PACE_ALLOW_NONE`, `pace_budget_reset_unbound`), so nothing is refused before its first drop; under the lock it runs inside `pace_lock_vsync` after the late-present
skip and before the skip guard, a refused slot passing as a skipped one does, so the next present's
alpha stays the grid's.

- **Late**: a step that ends (the next step's start) half a period or more past its due time.
  Only a late step that made at least one in-between present arms the allowance; a late step of new
  frames only (a hitch's catch-up, a load) is not the in-betweens' doing and arms nothing.
- **Excused**: the last present waited a quarter of a refresh or more for the display (the acquire
  and the present: FIFO's full queue; not the fence waits, which are the GPU behind) and the step is
  less than a refresh late, the skip guard's exception restated. `present_once` takes the two waits
  from the backend's counts (`RhiStats`: `acquireNs` and `presentNs` against `fenceWaitNs`); where
  the backend times nothing the whole present counts as the display's. A present handed to the
  [render thread](PLATFORM.md#the-render-thread) (`rd_submit_async`) returns before its own
  picture is made: its display wait is its wait for the render thread's picture before it
  (`rd_submit_waited_ns`: that one's walk, acquire and present, FIFO's full queue), its GPU wait
  the fence waits counted by then, its cost the game thread's time in it; the pacing rules read them as before
  (`pace_loop`'s `testAsyncLock` and `testAsyncRates`). With no submit thread (Direct3D 11) the
  wait for room in the present queue (the frame latency wait the next acquire would make) is made
  at the end of the picture before, after its present, outside its reads
  ([PLATFORM.md](PLATFORM.md#the-render-thread), the display's wait ahead): the game's step no
  longer waits through it as a read wait, which nothing excuses; what is left of it when the next
  present is posted is that present's wait for the render thread, the display's wait above
  (`pace_loop`'s `testRoomOffGame`: at 60 Hz about 14 ms a picture on the render thread, no read
  wait in the step, the period kept; made in the acquire instead, about 4.2 ms of every step's
  time is the display's as read waits). A backend whose fence waits
  hold the display's wait sets `RhiStats.fenceWaitsHoldDisplay` and the whole wait is the
  display's (`pace_display_wait`): OpenGL. Its swap may return at once while the driver waits for
  FIFO's queue inside the next `glClientWaitSync`, or wait itself. Not on Wayland, where vsync on
  presents at interval 0 and nothing waits for the display
  ([RHI.md](RHI.md#opengl), "Swapchain"): the fence waits are the GPU's there (issue 126: a GTX 750 Ti under the n = 1 lock
  logged `waited 8.3 ms for the GPU and 0.1 ms for the display` with 3.6 ms of GPU a replay; the
  GPU's wait alone would have held it to the game's 30 on those cheap scenes). Only with vsync on:
  with it off the fence waits are the GPU's alone. Vulkan, D3D12 and D3D11 keep the
  display's wait in the acquire (D3D11 and D3D12: the frame latency wait) and the present, and
  their fence waits are the GPU's.
- **Excused by the disc**: the game thread waited for a disc read in the step (the step profile's
  `cdWaitMs`: a read on the game thread, or one on the disc reader thread not finished by the
  vsync that completes it; [DATA.md](DATA.md#the-disc-reader-thread)) and the step ended no later
  than that wait and half a refresh (`pace_budget_step`'s `discWaitNs`; `PaceLock.discWaitNs` under
  the lock, both from `port/platform/window_disc.c` (`window_disc_wait_ns`)). A step later than
  that is late as any other. `PaceBudget.discExcused` counts the late steps it excused, for the
  10 s disc line (`window: disc: ... 3 late steps excused by disc waits`). Issue 126's D3D11
  playthrough (the lock, n = 1) had 477 steps over 16 ms, nearly all with one disc read of 16 to
  896 sectors on a slow drive, mean 27 ms and at most 123 ms; each pair of them within 60 steps
  held the presents to 0 a step for at least 120 steps, so the streaming rooms never climbed back
  (36-42 fps with 9 ms of GPU). The drop line names the dropping step's disc wait when it had one
  (`; GPU span G ms a replay, disc wait D ms)`). `pace_policy_test` (`testBudgetDiscWait126`: 100
  ms late with 100 ms of disc wait drops nothing, with none or 20 ms it drops to 0, the edge, the
  timer path paced by the GPU, the drop line) and `pace_loop_test` (`testDiscWait126`: every 150th
  step 100 ms long waiting for the disc drops nothing).
- **Not counted under the lock: the wait for the picture before.** A present first waits for the
  render thread to finish the picture before, a period past the step's end at the latest
  (`pace_present_until`; then it is left out,
  [RENDER_THREAD.md](RENDER_THREAD.md)). That limit is a time on the lock's grid, so the lateness such
  waits leave never adds up and costs the game no speed. The step is judged by the rest: its
  lateness less what those waits left, the step before's among it while the lock catches up, and
  never more than the one period the limit can leave (`pictureLimitNs`; a longer wait ran inside the
  step first, which is no lateness)
  (`PaceBudget.pictureWaitNs`, which `window_present.c`'s `lock_io_present` adds the measured wait
  to, `ico_render_thread_present_waited_ns`; `pictureLateNs`). It is the measured wait, not a fixed
  allowance: an in-between that takes the game thread's own time counts from half a period as
  before, and so does every wait without a limit (the render thread off or in step with the game,
  `ICO_RD_DECOUPLE=0`, a captured picture, the submit thread's own job), because only the wait with
  the limit is noted.

  Judged whole, a step held by a slow picture ended a period and the wake late, 16.7 to 16.9 ms at
  60 Hz, always just past the excuse of less than a refresh. Two of them within a second, or one in
  a probe's 60 steps, held Frame rate 60 at the game's own 30 on a Chromebook replica whose
  pictures came 57 a second before the drop and 57 to 60 with Uncapped, the game at its full speed
  all along (issue 243). Pictures that need 25 ms cannot come 60 a second, but 40 of them can. The
  price: where the device cannot make the rate, steps begin up to one refresh late, and later by an
  in-between's own time on the game thread while that is under half a period, so the input is
  up to that much older and the pictures come unevenly at their own rate, not evenly at 30.
  `pace_rate_test` `testLockBounded`: pictures of 15.1 ms with spells of 20, of 18, 20 and 25 ms at
  60 Hz, of 12 and 20 at 120: at least 0.95 of what their times allow, the game at its speed, no
  step begun later than the limit and its own time; the same with the waits not told, which must be
  held; an in-between that takes 28 ms of the game thread, or 12 or 16 behind pictures of 20 and 25,
  is still held and the game's new frames are shown. `pace_policy_test`
  `testBudgetPictureWait`: the pair of steps from the log, the catching up, the half period to the
  nanosecond, the disc beside it, the lines' words.
- **Armed, then dropped**: the first late step (with an in-between) only arms the allowance for
  `PACE_ALLOW_HOLD` (60) steps; a second late step while armed drops it to one below that step's
  presents, at most its ceiling (below), held 60 steps and armed again. The second may be, under the
  lock and paced by the GPU, a step of new frames only (the GPU still behind the in-betweens that armed it: the new frame's present
  waits for it), and then the drop is to one below the arming step's presents, when that lowers the
  allowance. One hitch (issue 130: an uncapped RTX 4090 held at one present a step, 60 a second, after a single
  late step) only arms and expires; a machine late every step drops at its second late step.
- **The climb is a probe** wherever the presents are not paced by the GPU (below): under the lock
  and on the timer path without a mailbox (OpenGL and OpenGL ES, Direct3D 11 and 12, Vulkan's
  FIFO). `PACE_PROBE_WAIT` (120) steps on time after a drop (the 60-step hold among them) the
  allowance goes straight back to where it started (n under the lock, unbound on the timer path)
  whatever the GPU figure says, and is watched. A drop while watched (a failed probe) doubles the
  wait before the next (240, 480, then `PACE_PROBE_WAIT_MAX`, 960 steps, 16 s at 60), unless a burst
  ended it after a clean run (below); a probe that
  holds sets it back to 120. An isolated late step while held pauses the count to the probe and
  does not start it again (a drop does)
  (`pace_rate_test` `testFifoHeldHitches`: held at one a step with the wait at 16 s and a hitch
  every 5 s, back at the scene's 120 a second within 20 s).
- **A failed probe's drop** back to the level held before it leaves nothing armed: a hitch in the
  second after it takes no further present (`testLockHitches`: the lock at two a step with a second
  present too slow and a hitch every 75 to 299 steps stays at 60 a second).
- **The lock's probe** is watched 60 steps and starts armed: one late step fails it.
- **The timer path's probe** is watched 960 steps, because presents a little too slow need seconds
  to end a step half a period late (0.1 ms a step: 80 steps), and takes the usual two late steps,
  or one in its first 4 steps when the probe before failed.
- **Late steps of new frames only, on the timer path**, are the in-betweens' when the step's own
  present made it half a period later (its lateness against the step before's plus its own time
  less a period) within 60 steps of an in-between: the new frame waited for the GPU behind it
  (`pace_policy_test` `testBudgetBacklog`: 30 to 33 ms a picture under a hand-over that blocks the
  game thread, 0.2 to 11 % of the steps half a period late against 44 to 50 without the
  allowance). Then they arm and confirm as the in-between's own would. Else they are the game's
  long step or what an earlier step left: they count neither against the presents nor as on time.
- **A late step with no wait of its presents in it is not held against them while it is rare, on
  the timer path's whole-number allowance**: `present_once` adds up what the step's presents are
  measured to have held the game thread (`PaceBudget.heldNs`, `pace_present_held_ns`): handed over,
  the call's waits for the picture before, the display, the GPU and a picture's reads, and its
  renderer calls' waits for the render thread (`ico_render_thread_guard_ns`: the UI's layers
  collected before the hand-over); made on the game thread, or waited for whole as a captured
  picture is, all of the present. What made a step half a period or more late past that is not
  known: a late wake from the pace's sleep and a processor lost in a hand-over that waited for
  nothing read the same, and so would the two waits not measured (OpenGL's context let go before
  the hand-over, locks held for a moment). It counts neither against the presents nor as on time,
  with two bounds:
  - never at 100 ms late or more, the pace's resync limit (`RESYNC_NS`, given in as
    `PaceBudget.resyncNs`): that lateness is dropped from the game's time, and the game's speed is
    a requirement as the pictures' rate is (`pace_rate_test` `testStallsGameSpeed`: 1 in-between
    in 10 holding the thread 120 ms unseen, the game at 29.6 a second, 22.7 without the bound);
  - not once a quarter of the last 32 steps with an in-between (`PACE_OWN_LATE_MOST` of
    `PACE_OWN_LATE_OF`) were such: then the in-betweens' own work keeps the thread off its
    processor, and the arm, the drop and the probe go as above.

  Lateness that presents a little too slow build up over steps passes half a period by less than
  their holds, so it counts as before.

  The price is a known choice: a drop takes nine such steps where two measured waits take it (one,
  in the first steps after a failed probe), so a machine whose in-betweens make 1 step in 50 to 1
  in 10 late unseen keeps them, and the late steps with them. In-betweens of which 1 in 20 holds the
  thread 90 ms unseen: 5677 of 35964 steps half a period late in ten minutes where 542 were, 52.7
  pictures a second shown where 32.2 were, the game at its speed either way. Such steps cost
  evenness and no game time, and their count alone cannot tell them from a processor lost now and
  then.

  A two-processor Chromebook (OpenGL ES on a virtual graphics device) showed why: every drop its logs named, 43 in three runs,
  ended 8.4 to 53 ms late after one present that had waited 0.0 ms for the GPU and 0.0 ms for the
  display; the call took 0.0 to 3 ms in 17 of them, and up to 17.6 ms with nothing waited for in
  the rest. Two such steps within a second failed one probe
  after another, the wait went to 16 s, and play stood at the game's own 30.0 a second for whole
  10 s blocks whose pictures' times (20.6 ms of GPU, 8.8 ms of the render thread, 6.4 ms of game
  steps a frame) allowed 48.5. A swap interval of 1 or 0 made no difference. The model
  (`pace_rate_test` `testFewCores`: the thread off its processor 9 to 17 ms in 1 step in 40):

  | GPU, render thread, game steps a frame (ms) | allows | read as the presents' | now |
  |---|---|---|---|
  | 20.5, 9.0, 6.5 | 48.8 | 33.8 | 48.7 |
  | 20.5, 10.0, 7.0 | 48.8 | 33.0 | 48.6 |
  | 22.0, 16.5, 6.0 | 45.5 | 34.6 | 45.1 |
  | 23.0, 17.5, 8.5 | 42.6 | 32.2 | 41.1 |
  | 26.5, 15.0, 9.0 | 37.7 | 32.9 | 37.7 |
  | 24.0, 19.5, 7.5 | 39.8 | 31.9 | 38.8 |

  In-betweens that each keep the thread off its processor 28 ms are still held
  (`testFewCoresOverload`: 679 of 35964 steps half a period late in ten minutes, 12600 to 13400
  without the allowance, the rate's changes once every 16 s at most after the first waits). It
  holds for every display queue without a mailbox (OpenGL and OpenGL ES, Direct3D, Vulkan and Metal
  with vertical sync on), and on the other paths while the GPU's time is not known.

  **Paced by the GPU's time** (a mailbox, OpenGL and OpenGL ES on Wayland, vsync off) a step with an
  in-between is judged the same way: counted, two such steps within a second hold the pictures at
  the game's own 30 for the next 60 steps. A late step of new frames only confirms an armed drop
  there as before, unless it is late past its presents' own holds and not by what a step held
  against them left. A late step still leaves the balance of GPU time at 0. The climb there is
  straight home after 60 steps, with no probe and no doubled wait to keep in-betweens that hold
  the thread away, so a drop decided by the quarter makes the rule strict (`PaceBudget.ownStrict`):
  after it two such steps within 60 drop again, as before, until 32 steps with an in-between, the
  dropping one among them, have gone by (`pace_rate_test` `testUnwaitedFewCores`: the thread off its processor in 1 step in 40 and
  in 20, 0.96 of the rate with none lost and no time held; in-betweens that each keep it 28 ms, seen
  or unseen by the window, no more late steps than with nothing excused but a tenth and 32;
  `pace_policy_test` `testBudgetOwnLatePaced`).

  The price: under a quarter nothing is ever counted, so up to 7 in 32 steps with an in-between can
  end half a period or more late, under the 100 ms at which game time is dropped, and the steps
  after them that catch up, for as long as it lasts. In a model of the rule (not a device), 1 in-between in 10 keeping the thread 90 ms unseen,
  pictures of 20 ms: 5540 of 35,964 steps late where counting them all gave 2459, for 42.8 pictures a
  second where that gave 35.3, the game at its full speed in both. The test has that cell too, and
  requires the game's speed and no lag dropped. A step's wait for a picture's reads is not compared,
  here or on the whole-number path: such a step can be read as the game's own while it is rare.

  The lock judges such steps as before. The 10 s line
  counts the steps not counted (`N steps half a period late past their presents' own waits`), the
  latest one's lateness and its presents' calls, and how many had calls of half a period or more (a
  long hand-over; the rest woke late or stepped long); a drop's line
  says what its step's presents held and what decided it, and `held under the times` names the rule that kept a block
  under its times ([DISPLAY_STATS.md](DISPLAY_STATS.md)).
- **A load on the timer path**: a probe that fails with a step of the game's own of a period or
  more (its time less its waits for a picture's reads) within 60 steps of its late steps, and three
  or more in-betweens on time between the two, is made again after the same wait, and the GPU
  figure keeps its trust. Eight times in a row at most: then the wait doubles. Presents that block
  beside long steps do not read so, the next in-between being late as well
  (`testFifoOverloadLong`: every closing step 17 or 20 ms, or one of 20 ms every 45 steps, 40 rate
  changes in ten minutes as without them).
- **A probe that a burst ended after a clean run is made again soon**: 60 steps on time after it
  (`PACE_PROBE_SOON`, the hold alone, one second) and not twice the wait. All of these must hold:
  - the drop was decided by a quarter of the last 32 steps late past the presents' own waits, not by
    waits the window measured nor by lost game time;
  - of all the probe's steps before its last 32, those with no in-between too, at most 1 in 20 ended
    half a period late (`PACE_PROBE_CLEAN`), and there were 60 of them or more
    (`PACE_PROBE_CLEAN_MIN`). A long stall leaves the steps after it late, and those are given no
    in-between: counted by the steps with one, a stall looks cheap;
  - no step with an in-between ended 100 ms late or more (game time lost) in the last 1920 steps
    (`PACE_PROBE_LOST_FOR`, 32 s: the longest wait and a whole probe), or none since a probe held.
    It ends because under bursts every few seconds no probe ever holds: one stop at a stage's load
    would keep the doubled waits for the rest of the play. In 756 mixes of bursts and stops that only the
    in-betweens make, the game loses 0.51 frames a second at worst with 960 steps, 0.12 with 1920
    and with no end; of 12 cells of bursts after one stop all 12 gain, 2 with no end. The drop's
    line says when this alone refused the quick probe (`but game time lost 9.2 s before`).

  In every other case the wait doubles to 16 s as before. The first drop after quiet play is not a
  probe's: its probe comes after 120 steps, 2 s, as before. What drops the in-betweens is unchanged
  but for one thing: the probe after a clean run's burst has a wait under 120 steps, so it does not
  start with the rule that one late step in its first 4 drops it; it takes two, or the quarter, as
  a first probe does. It is judged where the presents' waits are measured, which the window always does on the timer
  path; not under the lock, nor paced by the GPU.

  Why: a probe is watched 16 s, so another program's burst of a second fell in most of them, each
  doubled the wait, and play stood at 30 for 16 s after a second's trouble. The model
  (`pace_rate_test` `testTwoCores`: two processors, G 13 to 25 ms, five minutes; the ranges are over
  five picture times; before: each failed probe doubles the wait):

  | What holds the game thread now and then | pictures shown, of those with no allowance: before | now | time held at 30: before | now | longest hold: before | now |
  |---|---|---|---|---|---|---|
  | bursts of 0.5 s every 9 s | 57 to 80 % | 95 to 98 % | 82 to 88 % | 12 % | 16 to 25 s | 2.1 s |
  | bursts of 1 s every 13 s | 70 to 85 % | 96 to 98 % | 62 % | 11 % | 17 s | 2.5 s |
  | the same and two stops of 200 ms every 40 s, whatever is drawn | 70 to 85 % | 96 to 98 % | 62 % | 11 % | 17 s | 2.5 s |

  The range: the gain is largest with bursts 5 to 20 s apart. Closer together (2 to 3 s) most
  probes meet a burst within their first second or two, and long holds mostly remain; further apart
  a probe outlasts the space between two and the doubled waits were rare already. A burst of six
  seconds is an overload while it lasts: the longest hold is 4.9 s, as before. No log shows how far
  apart such bursts come on a player's machine.

  What it may not cost, against the doubled waits (`testTrySweep`, ctest `pace_sweep`: 324 cells of
  four minutes; in-betweens held unseen or by measured waits, 1 in 20 to 1 in 2, bursts, stops,
  mixes): a freeze (50 ms or more between two pictures), game speed, or more than 40 late steps a
  minute, 60 where the in-betweens hold the thread 12 ms (the mean of ten draws where one is over). A late step is the worse harm, a hold at 30 the lesser. In-betweens that hold the thread
  themselves are late all through a probe, or by waits the window measures, so their cells give the
  doubled waits' numbers. The exceptions: where 1 in 5
  to every one of the in-betweens holds the thread 12 ms unseen, at 13 ms a picture, the late steps
  come in clusters with clean runs between, which reads as bursts: 67 to 88 late steps a minute
  where 26 to 52 were, with no freeze, for 55 to 60 pictures a second where 38 to 60 were; and 1 in
  5 holding it 28 ms, at 25 ms a picture, 159 where 123 were.

  Stops of 0.1 s and more: when they come whatever is drawn (a buffer replaced, another program), the
  game's speed is the same with any wait, and with none. When only an in-between makes them, each
  one tried costs game time, and holding at 30 is what keeps the speed: that is why lost game time
  keeps the doubled waits for 32 s or until a probe has held. (With such stops of 500 ms every 7 s a quick probe
  gave 26.3 steps' worth a second where the doubled waits give 28.8.)
- **The GPU figure decides no climb.** It overstates the cost (the timed replay's stamp span holds
  the GPU's idle waits for the CPU), and a picture need not fit in one step: the GPU draws while
  the game steps. A gate on it (`K x G + step < period`) held issue 126's GTX 750 Ti (12 to 15 ms,
  598 of 601 presents waiting for the display) at 30 under the lock, and the Pixel 4 XL under
  OpenGL ES on the timer path: two late steps at the logo, then exactly 30.0 a second in every
  scene of 17.7 to 26.6 ms, where starts without the hitch ran 52 to 36. That hitch
  drops nothing by the timer path's own rule for late steps (above), and a load's run of them
  holds the presents until 3 s after the last (up to 16 s when probes had failed before it, or in
  a load of more than about 20 s)
  (`testFifoHitch`: at least 0.95 of the rate without them and of `min(60, 1000 / G)`).
  The figure only brings the timer path's probe forward, to every 60 steps on time while the wait
  is doubled, when the most presents a late step of the drop made fit the period by it (a scene
  that became light), until such a probe fails.
- Presents that truly do not keep up cost a few late steps a probe and, on the timer path, change
  the rate once every 16 s at most after the first waits, the game's own 30 in between
  (`testFifoOverload`: in-betweens that block 28 ms, 17 of 7193 steps half a period late, about
  2000 without the allowance; `testFifoSlowOverrun`: 0.05 to 0.3 ms too slow a step for ten
  minutes, 34 to 39 drops and under 1 step in 200 late). Under the lock a probe that holds its 60
  steps sets the wait back, so a lateness slower than that comes back sooner. The ceiling of a drop
  is n, or `PACE_ALLOW_MAX` (8) on the timer path.
- A resync does not reset it; a new lock, a frame rate change, leaving the lock, the pace reset
  (back from the background) and a display change (the GPU times with it:
  [run-time changes](DISPLAY.md#video-options-and-presets)) do.
- **Paced by the GPU** (issue 130; the timer path where a present never waits for the display:
  vsync off (immediate) or the swapchain in mailbox mode, `pace_budget_paced_mode` with
  `rhi_present_mailbox`, so never on D3D12 with vsync on and not where the surface keeps FIFO;
  Uncapped and numeric rates, the mailbox clamp above the refresh included). A whole number a step cannot say "between 1 and 2":
  an RTX 4090 at 16x needing 11-17 ms a picture was held to 1 a step, 60 a second, by the climb
  gate (`2 x 12 + step` is over the period), where the uncapped presents without an allowance had
  been 60-89 a second; a PowerVR phone with vsync off needing 20 ms a picture was held to the
  game's own 30 (the first paced rule, `2 x G + step <= period + carry`, needed 47 ms in at most
  33.4) where the GPU could draw 50 a second. With G known the budget is a signed running balance
  of GPU time, `balance`, within one period either way: every present, the new frame's (always
  made) too, owes G, every step pays a period, and an in-between present may start while
  `balance - (presents so far this step + 1) x G >= -period` (`pace_budget_allows_paced`): the
  GPU's backlog never passes one period, the latency bound. At the step's end (`pace_budget_step`)
  `balance = clamp(balance - presents x G + period, -period, max(period, G))`, then 0 after a late step
  (the safety net's lateness: half a period or more, not excused) and a positive balance halved
  by a step that ended past its due time by less, and by more than the pacer's wake
  (measured on the device; the next item). There is no step term: the simulation step
  runs while the GPU draws. The presents a step then average `period / G`, the GPU's own pace;
  with a game frame every two steps 12 ms pictures give 83 a second (1, 1, 2 a step), 9 ms 111,
  17 ms 58, 20 ms 50, 25 ms 40 (one in-between every six steps), 29 ms 34.5 (a picture's time
  kept in hand; a period in hand gave the new frames only, 30), 1 ms ones bind
  nothing. A new frame the GPU cannot keep up with is still made; the balance stops at a period
  owed, so a lighter scene gets its in-betweens back within a few steps. The arm, drop and hold
  stay as the safety net (the held allowance binds as well as the budget); the climb after the
  hold is straight home at its last step (no probe: the budget is the gate). With no GPU
  time (no timestamps, or not timed yet) the whole-number rule and its probe are as above.
- **A step late by the pacer's wake alone is on time.** The window ends a step by sleeping to its
  due time (`SDL_DelayPrecise`) and reads the clock after it (`window_present_pace`'s
  `pace_budget_step` call), so a step whose presents held nothing still ends a little past its due
  time. Halved on every such step, the balance had a ceiling. With a game frame every two steps and
  G over a period, the new frame's step leaves `b1 = (b0 - G + P) / 2` and the step between
  `b0 = (b1 + P) / 2`, which settle at `b1 = (3P - 2G) / 3`; the in-between in the step between
  needs `b1 - G >= -P`, `b1 >= G - P`, which holds only while `G <= 6P / 5`: 20.0 ms at NTSC's
  16.68 ms period, 24 ms at PAL's 20. From there on no in-between came at all and the shown rate was
  the game's own (30 or 25 a second) whatever the GPU allowed, and under it fewer than the GPU
  allowed (45.3 a second at 18 ms where it allows 55.6). The owner's phone (a 90 Hz panel, mailbox,
  Frame rate 60, vsync on) showed exactly that: 30.0 a second in every 10 s block of the first room
  where its log said the pictures' times allowed 37.8 (`GPU span 26.5 ms`, `presents paced to 0.6
  a step (... 313 refused ...)`, `step late max 4.1 ms`). A step past its due
  time by no more than the pacer's wake counts as on time and keeps the balance; a step later than
  that still halves it, and one half a period late still zeroes it and arms the drop. The same wake
  is taken off a step's late start before it is counted as the presents' (`pace_step_start_late`),
  and a step between frames that waited less than it for a picture's reads did not wait.
- **The pacer's wake is the device's own, measured.** How far a sleep overshoots depends on the
  device: the owner's phone's 10 s blocks put it at 0.03 to 0.25 ms (each block's `step late max`
  is the step that wrote the block before's 10 s lines plus the wake; the lines' own time, `the
  window thread's 10 s lines X ms`, is in the next block's latest step), a PowerVR phone's at 0.1
  ms; little cores, a thermal state or a coarse timer give more. The window measures it
  (`pace_policy.h` `PaceWake`): every step whose pace ended by sleeping to its due time (nothing
  else held it, so its lateness is the wake alone) is noted (`pace_wake_note`), and the allowance
  is the second latest of the last 64 such steps, a high percentile (about the 97th: one outlier
  passes, a wake the device keeps showing is taken). Three documented limits bound it: a floor of
  0.05 ms (the clock's read and the pump's least cost after a wake; a measure under it is noise),
  a ceiling of 4 ms (a quarter of a 60 Hz step: past it a step is late whatever the sleeps show, so
  the allowance never hides a quarter step's overrun), and a start value of 0.5 ms until 16 steps
  have been noted (a start's first quarter second). No setting changes them. The 10 s part says
  the allowance in force and where it came from (`; the balance halved by H steps late, W steps
  past their due time by the wake alone (at most M ms), the wake allowance A ms (the second latest
  of the last 64 sleeps' wakes)`, or `(the floor: the sleeps' R ms)`, `(the ceiling: the sleeps'
  R ms)`, `(the start value: N of 16 sleeps measured)`; [DISPLAY_STATS.md](DISPLAY_STATS.md)).
  The model (`pace_rate_test`'s `testPhone`: the timer path's decision order with each sleep waking
  late and that wake passed as the step's lateness and measured as the window measures it, the
  pictures counted as shown on the display's refresh grid, 60 and 90 Hz, Frame rate 60 and
  Uncapped with vsync on, NTSC and PAL, the render thread's reads 12 and 17 ms, for wakes drawn 0
  to 0.5 ms (the phone), 0 to 0.05 ms (a precise timer), 0 to 1 ms and 0 to 1.5 ms (slow devices))
  gives, NTSC 90 Hz Frame rate 60 with 12 ms reads and the phone's wake, before the step late by
  the wake alone counted as on time and after:

  | GPU a picture | allows | before | after |
  |---|---|---|---|
  | 18 ms | 55.6 | 45.3 | 55.2 |
  | 21 ms | 47.6 | 30.4 | 47.4 |
  | 22.2 ms | 45.0 | 30.0 | 44.6 |
  | 24 ms | 41.7 | 30.0 | 41.3 |
  | 26 ms | 38.5 | 30.0 | 38.2 |
  | 30 ms | 33.3 | 30.0 | 33.1 |

  Every one of its 96 cells a wake is at 0.9 of `min(asked, 1000 / G)` or more after (asked: 60 at
  Frame rate 60, the refresh's rate Uncapped) and the game's rate within 0.5 %, for each of the
  four wakes (the lowest cell 0.94, 0.94, 0.94 and 0.94 of it); before, every NTSC cell from 21 ms
  and every PAL cell from 24 ms failed. Under the fixed 0.5 ms allowance the rule had before the
  measure, a wake of 0 to 1.5 ms halves the balance on the steps past it: 31.0 at 26 ms, 0.81 of
  what the GPU allows, and every NTSC 90 Hz cell under 0.9 (the test's sabotage, which must fall
  short). At 40 ms
  (no in-between fits) the game's rate is kept with or without game hitches of 25 ms; there the
  idle ask and the late skip keep it, and the halving changes nothing in the model.
- **A step that ended in the idle ask's wait ended asleep.** The pace has a second way to end
  besides its own sleep: the idle ask's wait for the render thread
  (`ico_render_thread_wait_idle(deadline)`), not idle by the deadline. That wait sleeps to the
  deadline itself (whole-millisecond condition waits, then `SDL_DelayPrecise`) and returns past it
  by its wake, the condition's and the mutex's on top of the sleep's. The window counted only a
  sleep of its own after the wait (`if (after < s_deadline)`), which never ran once the wait had
  reached the deadline, so every step that ended not idle read its wake as lateness, past the
  measured allowance, and halved the balance. A wait begun before the deadline now ends the step
  as a sleep does (`pace_idle_wait_slept`): its wake is noted with the others and the allowance
  covers it; a wait begun at or past the deadline slept nothing and its lateness stays the
  step's. The owner's phone at Frame rate 60 (a test build's run, a 90 Hz mailbox, Enhanced) showed five scenes
  under its own times: the halls of two cutscenes 41.0 and 42.3 a second where their GPU times
  allow 45.2 and 48.3, a third cutscene 37.9 of 42.7, the first room letterboxed 38.5 of 43.9 and
  the pause menu 39.0 of 42.9 (0.86 to 0.91). The refresh grid takes none of that: a picture is
  shown at the first refresh after its GPU end, and two GPU ends are a picture's time apart, 18
  ms or more against the 11.1 ms refresh, so every picture has a refresh of its own and the most a
  90 Hz grid shows is `1000 / G` (the report's allowed figure; 45 a second needs a mean picture
  time of 22.2 ms, a steady two refreshes a picture needs every picture under it). The loss is the
  GPU's idle time: every block's pictures equal the 10 s less the `GPU between replays` idle,
  over the span (the pause menu's block: `the GPU idle before 173 of them (8.4 ms on average)`,
  1.45 s, 368 pictures at 23.2 ms against its 370; the in-play blocks at the GPU's rate idle 0
  ms). That block's presents line, `237 refused ... the balance halved by 171 steps late, 394
  steps past their due time by the wake alone (at most 0.11 ms), the wake allowance 0.08 ms`,
  with `steps that missed their period: 0`, `steps started late by the pictures: 18` and `285
  not idle by the step's deadline`: no step late by its own work, 171 halved. The halvings and
  the idle time go together in the pause menu's four blocks (96 and 171 halved with 1.54 and
  1.45 s idle, 10 and 11 with 0.50 and 0.62 s). The figures, the script that reads them and the
  reasoning are in [rc26_finding.txt](evidence/pacing/pace7/rc26_finding.txt). The model
  (`pace_rate_test`'s `testPhoneSlots`) runs the phone as it is: the submit thread with the frame
  slots one at a time (a picture's reads wait after its interpolation for the submit thread's job
  on the picture before and for the slot fence, the picture two before's GPU end, so the slot
  ahead is off), a present that returns at the picture before's GPU end, 90 Hz, NTSC, the game's
  closing step 8.1 ms, the reads 11 and 13.4 ms, G 20.7, 22.1, 22.8 and 23.4 ms, a sleep's wake
  of 0 to 0.25 ms and the not-idle wait's return 0 to 1 ms past the deadline (an assumption: the
  log gives no distribution, only that about half of the 285 returns passed 0.08 ms), with no
  game hitch, a 14 ms closing step every third frame and an 18 ms one every fourth, Frame rate 60
  and Uncapped. Frame rate 60, before and after (shown a second, of `1000 / G`):

  | GPU a picture | allows | no hitch, before | after | 18 ms every 4th, before | after |
  |---|---|---|---|---|---|
  | 20.7 ms | 48.3 | 44.0 | 47.9 | 42.9 | 45.3 |
  | 22.1 ms | 45.2 | 41.2 | 44.9 | 40.1 | 44.3 |
  | 22.8 ms | 43.9 | 39.7 | 43.5 | 38.9 | 42.9 |
  | 23.4 ms | 42.7 | 38.7 | 42.4 | 38.0 | 41.7 |

  (reads 11 ms). Before, 0.87 to 0.91 of `1000 / G` over the 48 cells, 15 under 0.9; after, 0.94
  to 0.99, the game's rate within 0.5 % and no lag dropped in every cell. The earlier phone cells
  (`testPhone`, the slot ahead on) modelled the idle wait as a sleep, which is why they did not
  show this. Not explained by the model and left: the pause menu's blocks with few halvings still
  idle the GPU 0.5 to 0.6 s (157 and 159 refused, the step rule's 138 and 106 held, 100 and 31 of
  them by the slot fence), and the cutscene blocks after the pictures' misses plan the steps at
  the whole period (the back-off: 178 and 315 steps in the two hall blocks that idled the GPU 0.92
  and 2.27 s, none in the one at 0.98 of `1000 / G`).
- **A present owes its own GPU time** (`pace_budget_settle`). A step's end charges each present the
  GPU figure in force, the median of the last 8 timed replays, but a scene's pictures are not all
  alike: keep frames and re-presents (a picture made again from the frame before) cost the GPU
  about a millisecond. The owner's phone at Frame rate 60 after the fix above (a test build's run,
  Enhanced) still showed the pause menu at 40.4 a second where the report allowed 43.5 to 46.3: its
  block, `404 pictures (31 keep frames)`, a mean span of 22.71 ms (`GPU between replays`) against
  per-second medians of 24.7, and charged 24.7 a present the balance allows 16.68 / 24.7 = 0.675
  presents a step, 405 in 600 steps; the block presented 404, `190 refused`, the GPU idle 0.82 s.
  When a presented picture's record comes (`perf_drain`, two pictures late) the charge less its
  own time goes back into the balance, within its bounds of the step that charged it; at most 8
  presents wait unsettled, a record with none charged settles nothing, an untimed one settles at
  the charge. On the allowance alone with the pause menu's pictures (`pace_policy_test`'s
  `testBudgetSettle`: new frames every other step, the in-betweens while it allows, the records
  two late) the presents go from 405 to 433 in 600 steps, of the 437 their mean allows. In the
  whole model (`pace_rate_test`'s `testPhoneKeep`: the phone's slots, the pause menu as G 24.4 ms
  with 7.7 % keep frames of 1.2 ms, the letterboxed first room and a cutscene hall with their own
  shares) the refusals fall from 253 to 76 but the pause menu stays at 0.93 of `1000 / the mean`:
  the next limit is the step rule's plan of a keep frame (the item below). Every other pacing cell
  moved by 0.4 a second at most. The losses of
  the five short scenes, block by block, are in
  [rc27_finding.txt](evidence/pacing/pace8/rc27_finding.txt) (with `lost_pictures.py` and its
  output): the pause menu's 160 lost pictures are 155 of GPU idle that the keep frames' cheapness
  and the charge account for (the log cannot tell those two apart), and the cutscenes' remaining
  idle tracks the step plan's back-off (blocks without back-off steps lose under 8 pictures to
  anything else; blocks with 44 to 380 of them lose 6 to 76). That back-off is the outlier rule's
  gap below (a picture's own reads far over their typical). The 10 s line's allowance part now carries the ledger that splits the idle
  time (`charged C s for N presents, their own O s (T timed), L s lost at its ceiling in S steps (R
  s where the step rule held, B s of it backed off)`; [DISPLAY_STATS.md](DISPLAY_STATS.md)); before, a
  256-byte buffer cut that part off, losing its GPU figure. B, the part lost in steps planned at
  the whole period, and the `GPU between replays` line's idle after keep frames split the
  cutscenes' idle between the back-off and the fades (`docs/port/evidence/pacing/pace9/`).
- **The GPU's idle after a keep frame is a stage load's held picture, not a hold** (`pace_rate_test`
  `testPhoneFade`). The phone's fade blocks idle the GPU about 10 to 15 ms a keep frame (one
  play-through's log at Enhanced, Frame rate 60: hall 43 99 keep frames of 397 pictures and 1.95 s
  idle in a block, hall 45 55 and 2.30 s, stage 40 38 and 1.41 s, the letterboxed room 163 and
  1.87 s). Each of those blocks holds a stage switch (its `stage switch request` line), and the game
  keeps the picture from the request to the load's end (`ico2/common/src/StageManager.c`: `fbKeep`
  1 at the request, 0 once the stage is loaded): 54, 32, 28 and 81 ticks, 1.8, 1.7, 1.4 and 2.0
  keep frames a tick. So a fade's keep frames come in one run: every present of those frames is a
  keep frame's (lists 11 and 12 over the picture held, about a millisecond of GPU; a tick's later
  presents draw the held picture again through the present chain), two a frame at Frame rate 60,
  and the GPU has nothing else to draw for the rest of each 16.7 ms. The cell models it (54 of every
  300 frames a load's, the other pictures 23.5 ms, reads 11.3 ms, the phone's slots, 90 Hz): the
  loads' frames presented at 59.0 a second of the 59.9 asked, the rest at 42.2 of the 42.4 their
  pictures allow, 15.7 ms of idle after each keep frame; nothing
  holds the picture after a keep frame there. The phone report's yardstick, 1000 / the pictures'
  mean GPU time, mixes the load's 1 ms pictures with the full ones and asks 0.83 of it where the
  pacing is at 0.99 of the two weighted by their time; a block with a load reads under 0.9 whatever
  the pacing does. Keep frames among full pictures (a quarter at random, the pause menu's form) are
  where the pacing held the next picture: the allowance charged a keep frame's present the scene's
  figure until its record came two pictures later, and refused further presents after it while the
  GPU ran dry (35 in the cell, 11.7 ms of idle after a keep frame, 47.2 presented a second).
  Charging a keep frame's present the keep frames' own typical instead was built and taken out
  again: the cell's refusals fell to 11, and on the Pixel 4 XL the pictures then overlapped on the
  GPU (the letterboxed room's GPU time 30.4 ms with the change, 21.6 ms with it reverted on the same
  head), so the allowance still charges the scene's figure. What it leaves is what the slots and
  the frames' arrival force: the picture after a keep
  frame records after the picture before the keep frame ends on the GPU (two frame slots, the calls
  one at a time) and, two times in three, after its own frame's closing step. The order designed
  against the slots (a third frame slot and the keep frame's present made as the next picture's job
  begins; its costs: every per-slot buffer one and a half times, one more picture in flight, the
  keep frame shown 18.4 ms later on average) leaves 10.1 ms of the 11.7 at random and nothing in a
  load, where there is nothing to draw: not built. Skipping a load's repeated presents (the panel
  holds the picture) gives the GPU no time it could use, halves the shown count against the rate
  asked and the present clock's cadence: not built. The `GPU between replays` 10 s line's
  `N after a keep frame (R of them keep frames too), the GPU idle before I of them (T s in all, TR s
  before the K keep frames')` tells the load's idle (before keep frames) from the idle before a
  full picture after one.
- **A keep frame's picture is planned by the keep frames' own GPU time** (`pace_rt_post_gpu_ns`,
  `PaceRtAsk.postGpuNs`). What a keep frame is on this path: a game frame closed with the keep flag
  (`rd_end_frame`'s keep: the game drew lists 11 and 12, a menu or a fade, over the picture held),
  whose first present draws those lists over DISPLAY and whose later presents show DISPLAY again (an
  empty keep frame, `rd_present`); both cost the GPU about a millisecond on the phone. With the frame
  slots one at a time (the submit thread on and no timeline semaphore: the Pixel 4 XL's
  `submit thread: the frame slots one at a time`) the picture after a keep frame waits, at its
  first graphics call, for the submit thread's job on the keep frame, whose present returns when
  the picture before the keep frame ends on the GPU, and for its own frame slot's fence, which is
  that same picture's (two frame slots: the slot's command lists, bind groups and upload rings are
  still the GPU's until then). Both waits protect what the GPU or the submit thread still uses, so
  they stay; the GPU, done with the keep frame in a millisecond, then idles for that picture's
  reads (about C less the keep frame's time). But the step rule's pipe gave the keep frame the
  scene's GPU figure (24.4 ms in the pause menu), so it saw the next picture's slot two pictures
  later than it came, and held further presents the GPU had time for: in the model the GPU idled 60
  ms a second, 40 of it after a keep frame. The window knows the frame it presents is a keep frame
  (`rd_last_frame_keep`), and the keep frames' presented records give their own typical
  (`perf_drain`'s `keepTyp`, a `PaceRtTyp`); a keep frame's picture is planned by that typical
  (only when it is under the scene's figure, and once one was timed). `pace_rate_test`'s
  `testPhoneKeep` asserts 0.95 of `1000 / the mean`: the pause menu 0.94 to 0.97 (Frame rate 60)
  and 0.94 to 0.96 (Uncapped), the GPU's idle 60 to 35 ms a second (40 to 30 after a keep frame,
  the slots' own part), the letterboxed room 0.96 to 0.99, the cutscene hall 0.99 either way (the
  cell prints the plan before beside it). On the refresh grid the pause menu shows 0.90: a keep
  frame that ends within the same refresh as the picture before it replaces that picture on a
  mailbox. Re-shown presents (`[dev] still_represent`, on by default: a between-tick present
  whose frame would draw the same bytes) are as cheap but not known before the render thread
  decides; they are still planned at the scene's figure.
- **FIFO keeps the whole-number rule** (vsync on without mailbox, the cap equal to the refresh,
  and the lock): a present there blocks until the display takes it, so the display's refresh, not
  the GPU, sets the pace; an in-between costs a whole refresh of the step's time whatever the GPU
  needs, and a balance of GPU time would allow presents the display then makes the step wait for.
  The display-wait excuse above already keeps that wait from counting against the GPU.

## Slow pictures under the lock

While a picture's typical reads are longer than a game frame
([DISPLAY.md](DISPLAY.md#pictures-longer-than-a-game-frame)) the lock presents no in-between. Such a
slot counts as refused (`PaceBudget.refused`), and the allowance stands still (`PaceBudget.idle`): a
step arms, confirms or drops nothing, is not counted toward a probe, and a probe under way neither
holds nor fails, since there is no in-between to judge. It goes on where it was once the pictures fit
a game frame again (`pace_rate_test` `testSlowRules`). Without that, a late step with no present
confirms an armed drop under the lock, as any late step does there, and fails a probe that made no
in-between.

A step whose new frame the late skip left out is judged as any other: on the timer path, with no
present, it arms nothing and is not a step on time; under the lock it arms nothing either, but
confirms a drop an in-between's late step armed before it.

## The tests

Presents that keep up never end a step half a period late, and then the whole-number allowance
binds nothing: the presents are those of the rule before (`pace_policy_test` (`testBudgetTimerLoop`): a GPU of 4 or 12 ms a
picture at 120 a second, and back-to-back presents of 1 ms (Uncapped without vsync, about 13 a
step), the same presents to the one; `testBudgetUnbound`: 15 presents a step on time are never
refused). At 120 Hz under the lock with the fence (a
replay waits for the GPU's picture two before, `RHI_FRAMES_IN_FLIGHT` 2) and 12 ms of GPU a
picture, the rule before ends steps up to 20 ms late with the skip guard dropping about one present
in three; the allowance holds the in-betweens to one a step, its probes failing back to one with
no step a period late (`pace_loop_test` (`test120Budget`), which prints both). On the timer path at 120 a second the rule
before keeps up to about 16 ms of GPU a picture in that model (the cost guard holds the presents to
the GPU's pace); at 20 ms 34 of 600 steps end up to 11.6 ms late, and with the allowance the probes' own 4 do. A GPU-bound phone (20 ms a picture at 60 Hz, n = 1) presents about its new frames only, 30 a
second and under 33 with the probes' pictures, where the rule before presented 50 a second with steps up to 32 ms late; the
allowance may reach 0 under the n = 1 lock. The reporters' sequences are replayed in
`pace_policy_test`: issue 130's one late step among 6 presents a step leaves it unbound, two within
60 steps hold it to 1 and 120 steps later it is unbound again
(`testBudgetHitch130`); the item-3 case (cap 120, two presents a step 9 ms late) at 1 and issue
139's GPU-bound lock (19 ms of GPU, 4x supersampling) at 0, the game's own 30 with two failed
probes in 600 steps (`testBudgetSustained`); issue 126's OpenGL wait excused where Vulkan's same
numbers drop and come back, and its GPU-bound OpenGL blocks at 0 (`testBudgetGlWait126`); the
drop, probe, failed probe and 10 s words on those sequences (`testBudgetLines`, with the lock's
clock part, `pace_lock_timing_text`, and the paced words). The lock's probe as rates: issue 126's
D3D11 sequence (a step 21.2 ms late, the next 20.6 ms, a 15 ms span and a 3 ms step that the old
gate refused) back at 1 a step 120 steps after the drop and 600 presents in the next 600 steps,
60 a second (`testBudgetProbe126`); failed probes waiting 240, 480, 960 and 960 steps with the
new frames only between them, and a probe that holds setting the wait back to 120
(`testBudgetProbeWait`). The paced budget: `testBudgetPaced` (vsync off
and mailbox paced, FIFO not; the 12, 9, 17, 20, 25, 29 and 1 ms rates above over 120 steps with
the lowest balance each ends a step with, never past a period owed; a new frame every step on a
29 ms GPU holds the balance at a period owed, no in-between; no timestamps as before; the safety
net, the straight climb and the halving) and `testBudgetPacedLoop` (the timer path's fake clock,
back to back with a 3 ms step and a game frame every two steps: at 12, 9, 17, 20 and 25 ms no
step a quarter of a period late, no drop, no picture queued behind more than one picture of GPU
time, at least `600 x period / G - 5` presents in 600 steps and never more GPU time than there
was, 29 ms too; 1 ms the rule before's presents to the one).

Limits: D3D12 has no mailbox and may lack timestamps (as may OpenGL without `ARB_timer_query` and
Direct3D 11 where its timestamp queries cannot be made): no figure brings a probe forward there.
The Steam
Deck at a cap of 90 is the FIFO timer path with `pace_fifo_hold`; its present that returns on a
vblank up to a refresh past the deadline is the display's wait and is excused.
