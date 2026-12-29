# The stats lines

The window's log lines that describe the display, the pacing and the presents, every 10 s and on
events: a part of [DISPLAY.md](DISPLAY.md) kept on its own page (the file cap of
`tools/check_no_rom.sh`). The words below are the lines as the code writes them.

Every 10 s of real time (every second for 30 s after F11) the window logs a block of lines, in both
presentation modes (`port/platform/window_host.c` (`window_pace_log`); `port/platform/hotkeys.h`
(`ico_stats_period_ns`)).

**The first line** (`window: N presents, ...`): the presents, the movie presents (and how many
failed), the game frames shown and the frame numbers (which also count the frames the game dropped
unshown, so a gap between the two is not a slowdown), the block's seconds, presented and game frames
a second, the vsyncs and the simulated rate, the resyncs and the lag they dropped (and in brackets
the paces over the limit kept because the lag was the steps' waits for the pictures' reads, with
the longest lag over the limit among them, run off instead: [RENDER_THREAD.md](RENDER_THREAD.md#reads-longer-than-a-step)), the new frames
the late-present skip left unpresented (`skipped N presents (late L, slow S)`: by arm, the timer
path's and the lock's together, the lock having the late arm only, [Pacing](DISPLAY.md#pacing)); at Frame
rate Original `steps late N (frames not presented M)`, the steps that ended past their period and
the frames its late skip left out ([Pacing](DISPLAY.md#pacing), item 1), then the present
allowance of the path in use (`presents held to A a step (lowest L, R refused, D drops, C climbs,
probes held H, failed F)`, or `presents paced to N.N a step (...)` while the timer path's allowance is
unbound and [paced by the GPU](DISPLAY_ALLOWANCE.md#the-rule) at under 8 a step (N.N the budget's presents
a step, `period / G`), or `presents not held (...)` while it is unbound otherwise, or `vsync off,
uncapped: pictures as made (2 in flight at most[, the GPU's time would pace them to N.N a step])
(...)` with vsync off, the frame rate uncapped and the render thread on, where the allowance only
measures ([Further presents and the game step](DISPLAY.md#further-presents-and-the-game-step)), and
`lowest not held` when it was unbound all block: the allowance now and its lowest in the block, the
in-between presents it refused and its drops and climbs in the block, the probes back that held and failed in it (a
probe on the timer path has held 16 s after its climb), and on the paced
timer path (not as made) `; the balance halved by H steps late, W steps past their due time by the
wake alone (at most M ms), the wake allowance A ms (from); charged C s for N presents, their own
O s (T timed), L s lost at its ceiling in S steps (R s where the step rule held, B s of it backed off)` before the closing parenthesis (the ledger of
the GPU's time is described below): the
steps that ended past their due time by more than the pacer's wake and less than half a period and
halved a balance in hand, the steps past it by the wake alone, taken as on time, with the latest of
them, and the wake allowance in force, measured on the device (the second latest of the last 64
steps that slept to their due times, within a floor of 0.05 ms and a ceiling of 4 ms, 0.5 ms
until 16 are noted) and where it came from (`the second latest of the last 64 sleeps' wakes`,
`the floor: the sleeps' R ms`, `the ceiling: the sleeps' R ms`, `the start value: N of 16 sleeps
measured`; [the wake](DISPLAY_ALLOWANCE.md#the-rule)); a block of 600 steps that slept to their
due times reads about 600 of them and 0 halvings, and halvings in every block mean the presents
make the steps late or the device's wake runs past the ceiling. The ledger: `charged C s for N
presents` is the GPU time the steps' ends took from the balance (each present the GPU figure in
force), `their own O s (T timed)` the presented pictures' own GPU times as their records came in
the block (two pictures late), and `L s lost at its ceiling in S steps` the time in hand the
balance could not keep (a step that ended with more than its ceiling: the in-betweens were held by
another rule while the GPU had the time; `R s` the part of it in steps whose in-betweens the step
rule held, its back-off included). Over a block, the GPU's idle time is about the time lost
at the ceiling, the halvings' and the late steps' losses, and C less O; the line was cut at 256
bytes before it held the ledger, losing the GPU figure below. Then `GPU span G ms
(the median of the last 8 timed replays)`, the median of the last 8 timed presented replays' GPU time (`perf_drain`,
`pace_hist_add`) that the timer path's allowance, the paced budget and the step rule's pipe read,
not the block's mean: it is the value at the block's end, so a block that ends on a stage's loading
pictures reads low (a phone at the Original preset: `GPU span 1.9 ms` where the block's replays
averaged 14.76 ms and the step rule's asks read 13.4 on average, its sum line's `the GPU 13.4 ms a
picture`). It is the replay's stamp span on every backend (`RdPerfRecord.gpuMs`, the first stamp to
the present's end: the GPU's waits for the CPU's submissions are in it), hence `span`; a busy
time would read `GPU busy` (`pace_budget_block_text`'s `gpuIsSpan`), and OpenGL's busy clock is
only in the replays line's pass-timed replays and the sprite check's trials (the replays line's `GPU` is the mean over the block's replays: issue 130's log had this
field at 14.1 ms, then named `a presented replay`, beside a block mean of 1.44 ms), or `no
GPU timestamps` where the backend has none, or `GPU not timed yet`;
[The present allowance](DISPLAY_ALLOWANCE.md#the-rule); under the vsync lock `; N late steps not
counted: without the wait for the picture before under half a period late (that wait at most M ms of
it, its limit L ms)` inside the brackets after `failed F` when there were any (the steps the rule
would have counted: not those the display's own wait already excused; L how late that wait can
leave a step, one step's period);
on the timer path `; N steps half a period late past their presents' own waits
(at most M ms, its presents' calls C ms; K with calls of half a period or more) not counted` inside the
brackets, after `failed F` or after the paced part, when there were any; a block shown under 0.9 of what its times allow, or
with the allowance dropped in it, has a line of its own after the perf scene line, `held under the
times: 30.0 a second shown where the times allow 48.5 (18.5 under) over 10.0 s; the present
allowance was dropped for 10.0 s of it (100 %); steps with no picture: 295 by the present allowance (2.95 s
left in them), 5 by the step rule (0.05 s), 0 with the picture before not done by the step's end
(0.00 s), 0 by the slow present's guard (0.00 s); most by the present allowance`, then the block's
drops by what decided them (`; 3 drops: 2 by a quarter of the steps late, 1 by game time lost`) and
the last drop, of this block or before it, with its numbers (`; the last drop, 4.0 s before, by 9 of
the last 32 steps with a further picture late past the presents' waits (22.2 ms late, waits 0.0 ms
of the presents' calls 8.9 ms, pictures of 24.5 ms; of the try's first 277 steps 2 late: a burst
after a clean run); tried again after 1.0 s on time`; the try's steps before its last 32, and how
many of them ended half a period late; `, but game time lost 9.2 s before` when that alone kept
the doubled wait),
`port/platform/further_held.c` (`further_held_text`), the steps of the timer path alone), the longest [replay](ARCHITECTURE.md#terms) and the replay count with how many
were over their interval (the larger of the refresh and the picture interval in force), the slow
steps, the frame rate option (with `(held to the display's X Hz)` while a cap above the refresh
presents once a refresh, [the present gap](DISPLAY.md#pacing)), the present mode with, on Vulkan, the
swapchain's images and those the game holds as the block ends (`present mailbox (images: 10, in use
1)`: acquired and not yet presented, `RhiStats.swapAcquired`; the hand-over's count while the
render thread is busy; images the compositor holds are not visible to an app), the display's refresh with presents a refresh, the
window's pixel size, "step late max" (the latest a simulation step started against when it was due),
"pump max" (the longest window event pump, [PLATFORM.md](PLATFORM.md#diagnostics)) and the lock's
state (`window_pace_log`), one of:

```
lock held (grid G ms, n presents a step, mailbox|fifo, audio rate xR, CLOCK,
           W waited for the display, S skipped)
```

(one line)

- the line above (S: the lock's further presents of a frame already shown that it skipped, the
  skip guard's rule; its new frames left unpresented are in the first line's `late`), CLOCK one of
  `display clock vblank (output NAME, measured T ms, slot +P ppm, phase +F ms)` (the slot against
  the report, positive when longer, and the step's offset after the last vblank),
  `display clock vblank (output NAME, measuring)`, `display clock stopped`,
  `display clock left (its interval was off the report)`,
  `display timing on: K presents timed, phase nudge +M ms, L late, E early`,
  `display timing stopped|left (...)`, or `display clock off`;
- `no lock (fifo, steps on the game's own timer)`: a cap equal to the refresh with no whole
  multiple;
- `lock off`.

**Event lines.** The present allowance writes three, each one line, the first 8 then every 100th (failed probes counted
apart from the drops)
(`ico_log_limited`; `port/platform/window_present.c` (`budget_lines`), the words from
`port/platform/pace_policy.c` (`pace_budget_event_text`, unit-tested word for word)):

- a drop: `window: presents held to A a step: the step ended L ms late after P presents, K steps
  after one Lx ms late after Px (the last present C ms, waited F ms for the GPU and D ms for the
  display[ or the picture before[, the step's presents B ms for it]][, the fence waits included:
  OpenGL]; GPU span G ms a replay); back to H after W steps
  on time: a probe` (D is the last present's wait, one figure for
  both, `or the picture before` under the lock where the step waited for the render thread's; B those
  waits of all the step's presents, where they are more than D; K and Lx, Px: the late step that armed it; H `not held` on the timer
  path, `n a step` under the lock; the OpenGL words where the display's wait is the whole wait,
  below; W the [probe's wait](DISPLAY_ALLOWANCE.md#the-rule)); on the timer path what decided it follows, `; dropped by ...`
  (`pace_budget_drop_text`): `2 late steps within 60 that the presents' waits or slow build-up
  account for`, `N of the last 32 steps with a further picture late past the presents' waits`, `a
  step 100 ms late or more, game time lost`, or `a late step in the first 4 of a new try`, each with
  the lateness, the waits, the calls, the GPU's time a picture and when it is tried again;
- a failed probe: `window: presents held to A a step: the step ended L ms late after P
  presents, the probe failed after K steps (the last present ...; GPU span G ms a replay); next
  probe after W steps[ (a burst after a clean run: not doubled)|
  (read as a load: not doubled)|, sooner if the GPU has the time]` (K
  steps since the probe's climb, W the wait, doubled but for the first of the last words; both on
  the timer path, the second while the GPU's figure is trusted);
- a climb: `window: presents back to H (where they started) after S steps: a probe (GPU span G ms
  a replay, step T ms, period P ms)` (S steps since the drop; the GPU figure reported only). An
  older log's timer path judged the climb by the GPU figure: `... (GPU span G ms x K + step T ms
  under the period P ms)`, `window: presents stay at A a step: ...` for one refused, and `climbs
  refused X` after the climbs in the 10 s line;
- the paced budget (the timer path with vsync off or mailbox), when its value rounded to a tenth
  changes:
  `window: presents paced by the GPU: N.N a step|not held (GPU span G ms a picture, period P ms)`
  (`not held` at 8 a step or more).

The GPU span G these lines and the allowance read is a timed replay's span less its display
wait (`rd_perf_pace_gpu_ms`): the present's own list waits for the window's image between the
scene's stamps and the present's ([RENDER.md](RENDER_PERF.md#the-presents-own-list)), and that wait is
the display's, not the GPU's work, so under vsync it does not make the GPU look slower.

Paced with the GPU's time known, the drop ends `back to paced by the GPU after 60 steps on time`
and its climb reads `window: presents back to paced by the GPU (where they started) after S steps
(GPU span G ms a picture, step T ms, period P ms)`.

A late step that only armed the allowance is not logged (the 10 s line's `step late max` has it).
A present whose present call (the replay's `present` phase: `vkQueuePresentKHR`, `Present`, the
swap) took over 250 ms writes `window: a present blocked M ms in the driver's present call (replay
R; API on ADAPTER, DRIVER; present MODE, framerate X)` (the first 8,
then every 100th; `present_blocked`), and the replays line is followed, in a block with any present
call over 50 ms, by `window: present blocked N times over 50 ms, longest M ms (mode MODE, framerate
X)` (`perf_log`; issue 123: the Adreno 740 on Qualcomm's driver spent 363-583 ms inside
`vkQueuePresentKHR`). Both read the replay records' present time (`perf_drain`); nothing new is
timed. Under mailbox with vsync off the 10 s line ends with the [FIFO fallback](DISPLAY.md#the-fifo-fallback)'s
count, `; k of 3 over 200 ms in 30 s toward FIFO`, and after its switch with `; K since presents went
FIFO N s ago` (K: the presents over 50 ms since).

The blocked line goes on past its parenthesis with the present timed apart (issue 123;
`rhi_present_split`, Vulkan and OpenGL; `RdPerfRecord.presentLockMs`, `presentCallMs`, `presentPollMs`,
carried from the submit thread's job, `RdSubmitJob`) and the replay's GPU numbers: `: inside
vkQueuePresentKHR 351.6 ms, the swapchain lock 0.0 ms, the surface poll 0.0 ms, other 0.2 ms; the
replay's GPU span 71.3 ms against the block's 27.0 ms so far, the GPU idle 0.4 ms before it`
(`present_split_text`; `other` is the present's time outside the three: the present-signal submit,
a retired swapchain's destruction, a rebuild). When the lock was taken but no present call followed
(no slot, or the present-signal submit failed: `RhiPresentSplit.called` false, `presentSplit` 2) it
reads `no present call made: the swapchain lock 351.5 ms, other 0.5 ms`, so a lock stall still
shows. On OpenGL the first part is `inside SDL_GL_SwapWindow 351.6 ms, the copy to the window before
it 0.4 ms`. Elsewhere it reads `the call not timed apart on this graphics API`; a replay without timestamps `the replay's GPU span not timed`; the first timed replay of a
block `(the block's first timed replay)`; a first stamp written before the replay before ended
`begun X ms before the one before ended`. The record popped after a present of 250 ms or more
writes `window: after the present that blocked (replay N, 352 ms): replay N+1 waited 0.3 ms for its frame
slot (fence 0.2), acquired its image in 298.7 ms, GPU span 26.9 ms, the GPU idle 301.2 ms before
it` (the first 8, then every 100th; `present_after_text`, `port/platform/window_stall.c`). The
after, around and stalled-replay lines start at 250 ms (`PRESENT_STALL_LINE_MS`,
`present_stall_lines`), the blocked line's own size, so the presents of 50 to 250 ms (17 in 110 s of
a reporter's log) do not spend each line's first 8 before the real stalls; a present over 50 ms
still arms the per-pass timing, counts in the 10 s lines and adds its gap to the stall gaps. Read
together: the call holding the whole time with the lock and the poll near 0 puts the wait inside
the driver; a stalled replay's GPU span far over the block's is the GPU running slow while the
present waited (a clock drop, another GPU client); a GPU idle about as long as the stall before the
next replay is the queue draining behind the present, the driver waiting on something other than
this replay's work.

On Android the kernel GPU driver's state is sampled every 250 ms on a thread of its own ([ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md);
`port/platform/gpu_sysfs.h`, `port/platform/window_stall.c`), and three lines come from it. At the
window's open, once a run: `window: kernel GPU driver: /sys/class/kgsl/kgsl-3d0: readable gpuclk,
gpu_busy_percentage, reset_count (3 so far), thermal_pwrlevel, ...; not readable temp (EACCES); not
present clock_mhz, devfreq/cur_freq; the fastest clock 905 MHz, power levels 0 (fastest) to 8;
sampled every 250 ms`, or `... kgsl-3d0: not readable (EACCES)` (every node denied: nothing
sampled); on a phone without KGSL (not a Qualcomm GPU) the GPU's devfreq entry and the candidate
paths, each node's state said and the unverified texts quoted (`window: kernel GPU driver:
/sys/class/devfreq/13040000.mali: readable cur_freq, max_freq; not present load, ...; the fastest
clock 950 MHz; CPU clocks of cores 0-7 sampled with it; sampled every 250 ms`, or `...
/sys/class/kgsl/kgsl-3d0 not present, no GPU entry in /sys/class/devfreq; not present ...`;
[ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#a-phone-without-kgsl-and-the-cpu-clocks)). Each
10 s block, after the `present calls` line: `window: kernel GPU driver: clock 285-905 MHz (average
612) over 40 samples, busy 71 % on average, resets 0 in the block (3 in all), thermal power level
at most 0` (a temperature where `temp` is readable), then the CPU cores' clocks by speed class
(`; CPU clocks: cores 0-5 1000-1800 MHz (average 1500), cores 6-7 1600-2000 MHz (average
1900)`). For every present that blocked 250 ms or more, once the sample after it came (or a
second passed): `window: kernel GPU driver around the present that blocked (replay N): 0.12 s
before: clock 905 MHz, busy 74 %, resets 3, thermal power level 0; 1 during: clock 285 MHz, busy 9
%, resets 3; 0.03 s after: clock 285 MHz, busy 12 %, resets 3, thermal power level 0; CPU core 6
(the game thread's): 2000 MHz before, 1600 MHz during, 2000 MHz after` (the first 8, then every
100th; the parts whose node is not readable left out; the core the game thread was on as the
record popped). Nothing is written on other platforms.

The app's own words on the phone's thermal state and screen recording (issue 123;
[ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#the-thermal-state-and-screen-recording) has the Java bridge) come as `ico_pc: thermal status changed:
MODERATE (2) -> SEVERE (3) (run time 212.4 s)` and `ico_pc: screen recording: visible (run time 40.1
s)` the moment the system reports a change, and in the window's lines: each 10 s block, after the
kernel GPU driver's line, `window: thermal: headroom 0.72 (1.0 is the throttling point), status
MODERATE (2); screen recording not visible` (a headroom of 1.0 or more is the throttling point;
the status runs NONE 0, LIGHT 1, MODERATE 2, SEVERE 3, CRITICAL 4, EMERGENCY 5, SHUTDOWN 6; a part
the phone does not report is left out; `window: thermal: not available (...)` once when it reports
none), and at the end of each `kernel GPU driver around the present that blocked` line,
`; thermal headroom 0.98, status SEVERE; screen recording visible`. The screen recording state exists
from Android 15 and shows only recordings the system announces; on older phones a recorder is not
visible to the log. Thermal status SEVERE or worse, or a headroom near or above 1.0, beside a
clock drop is the phone throttling; a visible recording beside the first pass grown alone is the
recorder holding the image. How the lines tell the stall's causes apart, from one log:

| Reading | the GPU's clock or a thermal step | another GPU client | a GPU fault's recovery | the driver's present path | the screen recorder |
| --- | --- | --- | --- | --- | --- |
| clock before / after the stall | drops (905 to 285 MHz), thermal level above 0 | unchanged | unchanged | unchanged | unchanged |
| busy during | high | high | any | low | low to moderate |
| resets | none | none | one more per stall | none | none |
| the stalled replay's passes | all about 3x | one or a few grown | one by hundreds of ms | mildly, alike | mildly |
| the stalled replay's first pass against the others (`the first pass X ms (the block's Y: it waits for the display's image), the other N timed passes Z ms`) | the others grown too | the others grown in places | one later pass grown by hundreds of ms | the first pass grown alone: the display held the image | the first pass grown alone |
| the GPU idle before the next replay | small | small | large | about the stall | about the stall |
| the present's split | the call holds it | the call holds it | the call holds it | the call, lock and poll near 0 | the call holds it |
| `[dev] render_thread` / `submit_thread` = off | unchanged | unchanged | unchanged | the stall's length or period changes | unchanged |

A numeric cap above the display's refresh in mailbox mode writes `window: frame rate N
is above the display's X Hz: presenting once a refresh (mailbox)` once after each settings change
(`port/platform/window_present.c` (`pace`)).

**The display line** (`window: display: ...`, under the lock only): the vblanks taken in the block,
their mean interval with its minimum and maximum and the rate, the refresh SDL reports, the
difference in ppm (`pace_ppm`: positive when the measured refresh is longer) and the wake-ups the
clock thread missed; then the presents' returns (mean, minimum, maximum interval, how many came a
refresh or more late), the presents that waited for the display and the longest wait; with D3D12 the
swapchain's own counts, `DXGI: P pictures shown over R refreshes, X repeated`. Without a clock the
first part reads `no display clock`, `display clock on, no vblanks yet` or `display clock stopped`
(`port/platform/window_host.c` (`disp_log`); `port/platform/pace_policy.h` (`PaceIntervals`,
`PaceShown`)). An interval under half a slot is dropped as not a new refresh; one of about k slots
(k 2 or 3) counts as k refreshes; a longer one is missed and left out of the mean
(`port/platform/pace_policy.c` (`pace_intervals_add`)). `pace_shown_add` counts the DXGI repeats as
the refreshes minus the pictures between two samples when positive, starting again on a count that
went back or a gap over `PACE_SHOWN_GAP` (240) refreshes (`port/platform/pace_policy.c`
(`pace_shown_add`)).

**The replays line**:

```
window: N replays: CPU A ms (max M): interp, wait, acquire, upload, walk, bind, submit, present,
        readback (fence waits); longest: ...; GPU ...; simulation step ...; strip verdicts S
        strips, T triangles, C ms a step
```

It gives the replays' mean CPU time by phase, then `longest:` with each phase's maximum in the block
(wait, acquire, upload, walk, bind, submit, present), so a log says which phase made the slowest
replay slow; the GPU times when the backend has timestamps (uploads, [lists](ARCHITECTURE.md#terms)
0-10, lists 11-12, display wait, present: `GPU 64.0 ms (max 70.1): uploads 2.1, lists 0-10 55.2,
11-12 1.0, display wait 3.4, present 2.0`; the display wait is the stretch from the scene's list
to the present's own, [RENDER.md](RENDER_PERF.md#the-presents-own-list)), else `no GPU timestamps`; the simulation step's mean and maximum;
and a step's mean of the region rule's card verdicts the CPU decided while the draws were recorded
(the strips and triangles tested, the time;
[VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-card-test)) (`perf_log`; `port/platform/perf_block.h`
(`perf_block_max_text`); `port/render/rd.h` (`rd_vu_card_counts`)). The phases are the replay's own:
`wait` the [frame slot](ARCHITECTURE.md#terms)'s fence (`rhi_wait_frame`), `upload` the ring and the
uploads, `acquire` the backbuffer, `walk` recording the VU vertex pre-pass and the lists less `bind`,
`submit`, `present`; `interp` the presenter's blend between the ticks
([RENDER.md](RENDER.md#performance-records));
`fence waits` is the backend's blocked time inside wait and readback (`port/render/rd_replay.c`
(`replayFrame`); `port/render/rd.h` (`RdPerfRecord`)). Further lines give the GPU time per list and
per picture effect, the per-replay counts (draws, passes, binds, barriers, uploads) with the block's
creations, the MSAA samples and resolves, and the graphics allocations against the device's limit
with the process's memory and the device's available and total memory (`perf_log`;
`ico_diag_device_memory`, [PLATFORM.md](PLATFORM.md#diagnostics)). Three lines come from the per-pass timing
([RENDER.md](RENDER_PERF.md#the-per-pass-timing)): `window: GPU top passes: ...` (the most expensive
passes of the block's timed replays, each timed between stamps outside the render passes, with
the count of passes a replay and of those under 0.05 ms; only with GPU timestamps),
`window: passes per replay N: render passes R (lists L, <effect> E, ...), <kind> K, ...` (what a
replay begins, by kind, every replay) and `window: CPU walk ms per replay by list 0-12: ...;
uploaded KB per replay: textures T, meshes M (interpolated I), uniform blocks U, VU streams S,
other O[; Direct3D 11 submits wrote W KB to the GPU]` (`perf_log`, `perf_passes_add`; on OpenGL ES
with a replacement that uploads, `; OpenGL ES's replacements uploaded W KB a replay (buffer copies
and vertex textures), R KB/s` instead, [BACKENDS.md](BACKENDS.md#opengl-es)). The
uploaded KB are what the replay wrote into the upload ring (the uniform blocks part counts each
distinct block once: the VU draws' DrawCBs share copies through the content cache, so equal blocks
count once); the last part, on Direct3D 11 only, is
what that backend's submits then copied from the ring's CPU copy to the GPU
(`RdPerfRecord.backendWriteBytes`, `RhiStats.uploadWriteBytes`; the block's mean from
`port/render/rd_perf.c` (`rd_perf_backend_text`)): the ranges the lists read, cut at
the ring's written end ([RHI.md](RHI.md#direct3d-11), **The written mark**). On the other backends
the GPU reads the ring itself and the part is left out. Every backend's line ends with the store
plan's means per replay, `; stores: N depth and M colour stores dropped a replay of P passes
(planned; [dev] store_plan)` (`every store kept` with the plan off;
[WORK_BUFFERS.md](WORK_BUFFERS.md#the-store-plan)). On Vulkan it also says how much of the render
thread's time a picture is spent inside the driver's own recording calls, by kind, timed on one
picture in 8 (`; the driver's recording on the render thread 6.10 ms a picture (timed on 21 of 172
pictures; ...): draws 2.95 (722 calls), pipeline binds 1.20 (674), ...`): the part a thread of
its own for the driver's recording would take off the render thread
([RHI.md](RHI.md#the-drivers-recording-time)).

**Reading the lines for a speed report.** Four lines carry the evidence, with the start's
`ico_pc: summary:` and `rhi_vk:` device lines (`port/platform/window_host.c` (`perf_log`,
`log_summary`); `port/render/rd_perf.c` (`rd_perf_pass_kinds_text`, `rd_perf_pass_agg_text`)):

- `window: passes per replay N: render passes R (lists L, <effect> E, ...), <kind> K, ...`: N is
  every piece of GPU work a replay begins, by kind (`uploads`, `VU pre-pass`, `render pass`,
  `copy`, `snapshot`, `DATE snapshot`, `fog depth read`, `exact blend`, `MSAA resolve`,
  `stencil clear`, `present`); the render passes split into the lists' (L) and each picture effect's.
  On a tile-based phone each pass has a fixed cost of about 0.05 to 0.15 ms
  (`RD_PERF_PASS_SMALL_US`), so N above about 45 at Original 1x says the pass structure is where the
  time goes. On a tile-based profile `DATE snapshot` and `fog depth read` read 0 where the local read
  is on (the profile's `DATE stencil` and `fog local on`). The fog early's copy of SCENE's depth
(`port/render/rd_fog_early.h`, taken where SCENE's pass is ended anyway, mostly right after list
3's DATE snapshot) counts as a `fog depth read` of its own, timed apart, so the DATE snapshot's piece holds the
snapshot alone and not the copy's 16.7 MB at 3042x1440 (`port/render/rd_replay.c`
`fogEarlyTake`). The title frame's glow passes are 26 with
  the blur fold on (every class but Mali; 35 without: each folded pair's one pass is begun and timed as the glow's, as its
  pass 2 was, `port/render/rd_replay_tiler.c` (`rd__replay_blur_fold`)). A storage-path count in the hundreds is the exact blend
  (the opt-in), not the default.
- `window: GPU top passes: <label> <target> WxH [N passes] D draws X.XX ms, ... (K of P passes a
  replay, T timed replays; passes under 0.05 ms: S a replay, Y ms)`: the five most expensive passes
  of the timed replays, a replay's mean, each timed between stamps outside the render passes. S
  times about 0.08 ms is the fixed cost of the small passes. A `list 0` `SCENE` entry with hundreds
  of draws is geometry; a SCENE entry with few draws and a millisecond or more at its native size is
  a pass broken by a load or store (a copy or a read of the target in the middle of the list); `glow
  WORK1 256x128` with its pass count is the blur chain. On OpenGL an entry reads `X.XX ms (busy
  B.BB)` and the parenthesis ends `; group entries N a timed replay, M already bound; GPU busy B ms,
  span X ms a timed replay`: OpenGL runs the commands while the replay records them, so X also
  counts the graphics card waiting for the CPU, and B is what it ran once the work was handed over
  (a lower bound of its own time, [RHI.md](RHI.md#opengl), the busy clock). X well above B with a
  long walk in the replays line is the CPU feeding the card too slowly, not the card; M is the
  binds the backend skipped as already made. A timed pass carries the list it began in, also in
  the passes CSV's `list` column (`port/render/rd_perf.c` (`rd__perf_pass`)): a render pass the
  replay keeps open across lists is labelled by its first one, so on the title and in the menus the
  last `list 3` `SCENE` entry, which begins after the shadow composite's three DATE snapshots, holds
  lists 4 to 11 and the port's menu text with them. A large `list 3` entry with the menus up is
  the menu as much as the scene; the bisect is a replay with list 11's draws turned off
  (`rd_replay_tool --nop 11:A-B`, [RENDER.md](RENDER.md#dumps-and-the-replay-tool)).
- `window: GPU ms per replay: lists 0-12 ...; effects: ...; present ...; VU pre-pass ...` and the
  replays line's GPU part: the per-list and per-effect times. On a tile-based GPU the work of a pass
  is done where the pass ends, not where its commands were recorded, so a list's or an effect's time
  there is where the work ended and not its own cost ([RENDER.md](RENDER_PERF.md#the-per-pass-timing));
  the top passes line and the total are the numbers to compare, and a reporter on such a device
  should not be asked to explain the lists' split. The GPU ms per replay and top passes lines end with that sentence on a tile-based GPU, and say that the present's own list alone waits for the display's image and that the stretch before list 0 (named `before list 0` there, `uploads` elsewhere; the passes CSV's `kind` stays `uploads`) is the uploads and the GPU's work still in flight: on the Mali that stamp and list 0's trade at a constant sum, so neither is read alone. The Vulkan acquire's wait (`COLOR_ATTACHMENT_OUTPUT`) holds every colour write of the batch it is attached to, not only the window's image; with a picture in one list and one submit the wait held the scene's off-screen passes too and landed in uploads when new targets were cleared first and otherwise in list 0's first pass (a phone at the Original preset in play: uploads 0.53 ms, list 0 6.91 of 14.76; issue 179's Mali in its boat scene: 38 to 84 ms of 88 to 143 ms pictures). The present's pass is a list of its own, and only its submit takes the wait (`port/rhi/vk/vk_cmd.c` `vkr_submit_batch`, [RENDER.md](RENDER_PERF.md#the-presents-own-list)), but that does not free the picture's other work: every list begins with a global barrier whose first scope is every earlier command on the queue, picture N's present list included, so picture N+1's colour and transfer work queues behind picture N's acquire wait and only its vertex work runs free. On issue 179's Mali the wait is 0.06 to 0.15 ms and the GPU idles 0.0 to 0.1 ms between pictures, so it is not that GPU's limit; the barrier stays (scoping it with an event would still have the display's SHADER_READ to RENDER_TARGET transition wait for the present's reads, for a gain of lists 0 to 10 on a 0.1 ms wait). The replays line's `display wait` is the stretch between the two lists, and where the GPU holds only colour output for the wait (the Mali) the wait shows in `present` instead.
- `window: GPU between replays: N timed replays after the one before: the GPU idle before I of them (A ms on average, the longest L ms), K begun before the one before ended (by O ms on average: their spans count that end too); the GPU's time a replay past the one before's end E ms, its span S ms`, then `; K2 after a keep frame (R of them keep frames too), the GPU idle before I2 of them (T s in all, TR s before the IR keep frames')` where any timed replay came after a keep frame's (`pace_gpu_gap_keep`: the record before it had keep set; R and TR the replays that are a keep frame's themselves, a stage load holding the picture, where the GPU has nothing else to draw; T less TR the idle before a full picture after a keep frame, what the slots and the frame's arrival leave): each replay's first stamp against the replay before's last (`RdPerfRecord.gpuGapNs`, the same GPU clock; `PaceGpuGap`, `pace_gpu_gap_text`). Every Vulkan stamp is bottom-of-pipe, written once the earlier commands are done, so K is 0 on a driver that keeps the rule and a span then holds its replay's whole GPU time, any wait inside the replay (the display's image) included: that is the time from the replay's start on the GPU to its fence, what the step rule's pipe needs. K above 0 is a driver that writes the first stamp early: the spans count the replay before's end too and E is the GPU's own time a replay, the one to compare with the span the rule reads. I is the GPU waiting for the CPU's submissions. A replay's gap is measured from the timed replay before it across any replays without timestamps between (their GPU work then inside it; refused only past 60 s), and when any were, the line goes on `; C of them timed across untimed replays`; the gaps of the replays right after a present that blocked over 50 ms are listed too, `; after the 3 presents blocked over 50 ms: the GPU was idle 301.2, 298.0, 310.5 ms before the next replay` (the stall lines' stalls are another count, the attempt ledger's) (the first 8 of a block, `after the first 8 of the 11 presents blocked over 50 ms` past them; a negative one is a replay begun before the stalled one ended) (issue 123; `rd_perf_gap.h`, `pace_gpu_gap_stall`, `port/platform/window_stall.c`). A gap about the stall's length is a GPU that sat idle while the present blocked: the wait was not this picture's GPU work. From the first such present on Vulkan (never OpenGL or Direct3D) every replay is timed pass by pass until a stalled replay's passes are compared or 3 blocks pass with none, and a stalled replay gets `window: stalled replay N (...)` ([RENDER.md](RENDER_PERF.md#the-per-pass-timing)).
- `window: per replay ...`: the counts (draws, passes, pipeline and bind group binds, barriers,
  copies, `submits 2.0` (the queue submits a replay: a presenting picture's two lists, the scene's
  and the present's own, [RENDER.md](RENDER_PERF.md#the-presents-own-list)), uploads, DATE snapshots). After the binds, `(repeats skipped: X pipeline, Y bind group, Z
  state)`: the binds and state sets the RHI found already in force and recorded nothing for
  ([RHI.md](RHI.md#the-bind-cache)); the binds before it are what was recorded. Its exact-blend fields (`exact blends`, `destination-read
  draws`, `storage passes`, `pass switches for the exact blend`) are 0 unless the player opted into
  an exact blend with `[dev] blend`; nonzero ones on a log without that setting are a defect.
  `pipelines created` in the block should be 0 once the set is made (a pipeline made while playing
  is a hitch).
- `window: pixel diet per replay ...`: how many draws a replay took the pixel diet's steps for (the
  alpha plan's one-pass and opaque draws, the post sprites drawn by the constant fold, the
  premultiplied forms and the local read, the 3D passes drawn without the planes), each 0 where its
  flag is off ([RENDER.md](RENDER.md#performance-records); the flags are in the `rd: profile:` line).

The device class and its flags are in `ico_pc: summary:` (`profile <class>: fog local on|off, DATE
stencil|snapshot, depth stores planned|kept, blur fold on|off, local read yes|no, uint views ...`, a
`([dev])` or `(self-test)` mark on a flag a key set or a self-test turned off) and in the one
`rd: profile:` line; the blend is in `blend fixed-function (self-test: ...)`. A speed report is
worth acting on with the `rhi_vk:` device line, the summary, these four lines from one block at
the slow setting and one at 1x, and the log's start-up lines for the mechanisms (`rd: DATE:`,
`rd: blur fold:`, `rd: blend:`).

**The slow replay line**
(`window: slow replay T ms (replay R, frame F, alpha A, about vsync V): ...`) is logged for a replay
over the larger of the display's refresh and the picture interval in force
([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#issue-179s-judging-lines)), at most `SLOW_REPLAY_LINES` (5) a block: its phases with the fence wait
inside `wait`, its uploads, pipeline creations, allocations, buffers and textures created and DATE
snapshots, and its GPU time. When the cap kept the block's longest replay out, its line is written
at the block's end, before the first stats line, ending `; the block's longest, past its 5 lines`
(`slow_replay_longest`), so a stall never goes unexplained behind five earlier lines. The records
arrive two replays late, so the vsync is the one the record was drained at
(`port/platform/window_host.c` (`slow_replay`, `perf_drain`)). A walk over 500 ms also gets the
renderer's `rd: slow walk` line ([RENDER.md](PIPELINES.md#the-start-up-set)). `[dev] slow_step_ms`
(default 8, 0 off, scaled by that interval over the refresh) logs up to 5 `slow step` lines a block for simulation steps over it, split into
the step's parts and the pump's, with the step's own card verdicts next to the game threads' time
(`slow_step`). After the step's time, the game thread's own CPU time over the same span
(`window: slow step 64.1 ms (CPU 9.8 ms of it; 54.3 ms off the CPU: the thread waited or was not scheduled) at vsync ...`; `cpu_place_thread_cpu_ns` read at
the end of one pace and the start of the next, left out where the system has no thread clock, and
when none was counted in a step under `SLOW_JUDGE_CPU_ALWAYS_MS`, 100 ms: Windows counts it in
15.6 ms ticks; a longer step with none counted says `CPU 0.0 ms of it`): a
step far longer than its CPU time waited (a present, the render thread, a core), one near it
computed (issue 179). Its texture decodes and pipelines created, the late step's (`window: the
game step was late by ...`) and the 10 s block's frame numbers are counts since the span's start;
the renderer's counters start again from 0 when it is made again (Options > Graphics > Apply), so
a counter found below the span's start counts from 0 (`ico_count_since`,
`port/platform/count_since.h`; the unsigned difference read `4294965789 texture decodes`). The game threads' part names where that time went: `game threads 199.3 in 39
switches (longest Main 171.2 ms; on core 2)` is the longest single fiber switch of the step (one
resume of a game thread until it next yields, the thread named as the thread lines name it: Main,
the sound thread, the stage's), its time, and the core the game thread was on at the step's end
(`ico_sched_switch_max`: two clock reads a switch in `ico_sched_run`; the core left out where it is not
known). A step with the usual 38 or 39 switches and one long switch is script or disc work on that
thread; many switches and none long, or a long one on a thread that waits, with a picture whose GPU
span and present blocked beside it, is the system holding the whole process (issue 179). The
words are `window_scene.c` (`window_scene_threads_text`).

The slow-scene file's arming (a block over `[dev] slow_scene_dump_ms`, the first slow block of each
new stage as well as a block 1.5 times heavier, three a run) is in
[ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md).

**The layout line** (`window: layout: play 6.2 s, scene 3.1 s, pause 0.7 s`), after the first
line: the block's simulation steps' time by the game's layout when each step ended: `play` (the
game's play layout), `scene` (a scene's empty layout, or any layout while a movie plays), `title`
(the two title layouts), `pause` (the pause menu), `settings` (the game's options and button
configuration) and `other` (the port's pages, the memory card's), those with any time only, in that
order, in seconds (`window: layout: no steps` when the game did not run). The layout ids are the
running disc's (`port/core/region.h`: `layout_play`, `layout_scene`, `layout_title_*`,
`layout_pause`, `layout_options`, `layout_key_config`). It reads a cutscene out of one log: the
blocks with `scene` time are the scene, whatever the stage (`window_scene.c`, `scene_note_step`).

**The VU line** (`window: VU: 1182 draws, 61k triangles, 550k vertex invocations (pre-pass off: 9 a
triangle)`), right after the `N replays:` line: a replay's average of the VU draws the walk issued
(`vuDraw`, before any merge: the cut and the kick of a fan count one each), the triangles in them
(index lists in threes) and the vertex invocations the picture costs: with the vertex pre-pass off
(tilers) 9 a triangle (every triangle shades 3 corners, three times each, no index reuse), with it
on the vertices it recorded (`pre-pass: each vertex once`). The title's pictures are 250 to 340
draws, the cutscenes of issue 179 1182 to 1473 (`RdPerfRecord.vuDraws`, `vuTris`). With GPU
timestamps it ends with the GPU's work (the span less the display wait and the present) over the block's timed replays and a
least-squares line of it against their vertex invocations (the line's own number): `; GPU work 51.8 ms a replay, 16.0 ms +
0.17 ms a thousand vertex invocations (R^2 0.81, 70 replays)` (`window_scene_vu_fit`; the mean alone with
fewer than 3 replays or one invocation count, no R^2 when the work did not vary). A high R^2 with a
large slope is the vertex work setting the GPU's time, the question the VU pre-pass answers on a
tiler ([ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#issue-179s-lines-what-each-decides)).
After the VU figures it says `; shared vertices: T triangles, S vertex invocations saved (P % of the
draws')` a picture: the triangles drawn with a strip's shared vertices and the shader runs that saved, out of
the draws' three a triangle ([PIPELINES.md](PIPELINES.md#shared-vertices-for-clip-mode-none)),
then `; shared vertices kept (triangles a picture): form a, chain b, marks c, other d, entry e,
region f, no verdict g`: the mesh draws' triangles that kept the original list, by reason.
On Vulkan the block adds `window: acquire: the display's image was free at the present's submit in N
of M pictures` (once a block; `RhiStats.acquireReadyAtSubmit`/`acquireNotReady`: each frame slot's
acquire is given a fence, and the submit of the present's list asks it; an acquire made ahead of
the submit thread is counted too: its timeout of 0 only means it does not wait for an image to be
handed out, and the image it gets may still be in the presentation engine's hands, its semaphore and
fence signalled later; no line on the other backends). N of M near M
says the presentation engine hands the image back before the picture needs it, the wait is not the
limit; N well under M says the pictures wait for the display's image.
The GPU ms per replay line prints `VU pre-pass off` when the pre-pass is off (it read `0.00`, which
looked like a cost).

## A long call and a window not selected

`port/platform/long_call.c`, `window_long_call.c`; any graphics API, on the window's thread from the
replays' records.

- `window: long call: the swap 912.4 ms (typical 0.6, over 100.0; replay 5120), with the window
  selected; the last window event: system theme changed, 0.31 s before it; the game thread
  meanwhile: 54 steps, 870 ms in them (longest 41.0), 2 ms in the window's events, 40 ms between;
  the replay's own work: 3 textures and 412 KB uploaded, 1 pipelines created`: one call of the
  renderer that took far longer than it usually does. The calls: the swap (the driver's present
  call; on OpenGL `SDL_GL_SwapWindow`), the present before it, the wait for the window's image, the
  wait for the GPU, a read of the GPU's memory, the uploads, recording the draws (with the pipelines
  they needed) and handing them over. The limit is five times the median of the run's last 64 calls
  of that kind, never under six of the display's refreshes; the swap's usual time is kept apart for
  a window selected and not. At most three lines a block, then the count:
  `window: long calls: 4 in the block, 3 written: the swap 3 (longest 912.4 ms), ...`.
  - The game thread's part: steps that went on through the call mean the game ran and only the
    picture stood; one step as long as the call means the game waited for it; most of it `between`
    means the game thread was waiting for its next step's time. The last 256 steps and event reads are
    kept (about 2 s); a longer call ends with `(its first 440 ms not known)`.
  - `the present before the swap` with no swap beside it: the present's lock was waited for and the driver's
    call not made.
  - A swap that long is the window system or the driver behind it: SDL's own wait is 50 ms at most.
- `rd: a present held the thread that draws 900.0 ms (number 1 this run): the copy to the window 0.2,
  the swap 0.1, the calls after it 0.2; the pictures kept or written after it 899.5, 880.0 of them
  reads of the GPU's memory` and `rd: a read of the GPU's memory held the thread that draws 880.0 ms:
  rd__capture_finish (rd_present.c:2700), 1600x900 (number 1 this run)` (`port/render/rd_present_parts.c`): what a present
  or a read of over 50 ms waited in, the first 8 of each and every 100th, counted
  apart at three stages of the run: up to the first present of a frame of the game's (the start-up screen
  and the start-up checks), from there on (the logos, the title, the opening), and from the first present
  of a frame that closed in play on, a menu over play too. So the checks' waits keep none after them out
  of the log, and the opening's none in play; the stages and their
  counts start again with the renderer (another graphics API, a restart after a lost device). The
  reads are counted by place as well, each call in the source one, with its file and line in the line
  (the figures above, the source line among them, are only an example).
  The number counts all of its kind in the run, over such restarts too, so a gap in it is lines left out. A long present with no such
  read in it was the window's copy, the swap or the driver's calls after it, by the figures. Presents
  made by the submit thread are not in it.
- `window: not selected for 6.2 s of the block's 10.0 s (covered 0.0, minimised 0.0, hidden 0.0):
  the swap while selected 210 calls, 0.4 ms average, longest 3.1; while not 118 calls, 50.9 ms
  average, longest 52.0`: only in a block with such time. Swaps much longer while the window is not
  selected are the desktop slowing the window down, not the port. With OpenGL on Wayland the swaps
  run at interval 0 and wait for no word of the desktop's ([RHI.md](RHI.md#opengl), "Swapchain"); at an
  interval of 1 SDL waits there up to 50 ms a swap, and something that set 1 in play has its own line
  (`rhi_gl: swap interval read 1 in play with 0 asked: set again`). Swaps
  as short as the selected ones there say the desktop does not, and a slow block has another cause.
- `window: system event: focus lost at vsync 5120 (the window: not selected, covered)`: the focus and
  visibility events with the window's state after them. `window: uncovered at vsync N (...)`:
  the end of a covered window, which has no event of its own.
