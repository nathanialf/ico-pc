> Working note kept as the source that docs and code comments cite. Paths starting `scratch/`,
> `ico-dumps/` or `ico-pc-wt/` name the maintainer's local work files, frame dumps and
> worktrees, which are not in the repository (dumps hold disc content; logs describe testers'
> devices). The numbers quoted from them here are the record.

# The old bridge's stability (stage 6, st17a), rc8-rc11

The owner's report on rc11: "old bridge is not exactly stable". This file covers what that is in
numbers, why it happens, and what to change. It is based on the Pixel 10 Pro Fold logs in
`scratch/v0115/evidence/rc8..rc11/ico-pc.log` (rc1-rc7 are used for contrast) and on the code
on `int/v0115` in `ico-pc-wt/W10` at f9be7a9bd. I built nothing and ran nothing.

Notation. `rc11:1012` means line 1012 of `rc11/ico-pc.log`. Each 10 s block's numbers come from its
`perf scene` line plus the lines printed just before it in the same print: the presents line, the
`game thread:` line and the `step rule: in 10 s` sum line (e.g. rc11:1007/1009/1010 belong to the
block at rc11:1012). The slow-replay lines printed right after a perf scene line belong to the NEXT
block. **[inf]** marks an inference: something the logs or code support but do not prove.

---

## (a) The numbers

Settings in every run: Enhanced preset at 2364x1080, vsync off, frame rate uncapped, mailbox
present mode (rc11:221-222), 120 Hz display. That puts the pacer on the timer path, "as made"
(rc11:922 `vsync off, uncapped: pictures as made (2 in flight at most ...)`). The game ran at
30.0 of 30.0 in every block below. 0 presents were skipped in every block, and no present call
took over 20 ms in any bridge block.

The table leaves out the arrival blocks that contain keep frames (rc8:1018, rc9:845, rc10:919,
rc11:850 on the bridge; rc8:1500, rc9:1120, rc10:1108, rc11:1106 for the cage's load).

Column key:
- **pics/tick**: fps / 30.
- **gap**: 1000 / fps, the mean time between presents in ms.
- **GPU mean/med/worst**: the GPU's time a picture, from the perf scene line.
- **GPU idle before**: the mean and longest wait before a replay, from `GPU between replays`. The
  overlap is 0 in every block (`0 begun before the one before ended`).
- **reads**: what the step rule planned the render thread's reads at, with the interpolation's
  share in brackets, from the `step rule: in 10 s` means.
- **held/asked**: further presents held by the step rule / further presents asked.
- **whole-period steps**: steps planned at the whole period after a back-off, of the block's 600.
- **R core**: where the render thread ran, from the `game thread:` line.
- **hints over**: performance-hint reports over target / reports.

| run | line | room | fps | pics/tick | gap ms | GPU mean / med / worst | GPU idle before (mean / longest) | reads (interp) | held / asked | whole-period steps | R core | hints over |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| rc8 | 1092 | bridge | 49.9 | 1.66 | 20.1 | 16.0 / 13.5 / 35 | 4.1 / 29.5 | 8.9 (3.4) | 489 / 913 | 354 | 2-7 (R:6) | (no hints) |
| rc8 | 1165 | bridge | 55.1 | 1.84 | 18.1 | 15.0 / 13.5 / 40 | 3.1 / 24.4 | 7.7 (2.8) | 479 / 962 | 410 | 2-7 | - |
| rc8 | 1237 | bridge | 47.4 | 1.58 | 21.1 | 16.8 / 15.5 / 40 | 4.3 / 25.1 | 9.1 (3.3) | 496 / 842 | 396 | 2-7 | - |
| rc8 | 1315 | bridge | 64.3 | 2.14 | 15.5 | 14.8 / 14.5 / 28 | 0.7 / 16.3 | 6.7 (2.2) | 257 / 1118 | 0 | 2-7 | - |
| rc8 | 1411 | bridge | 39.5 | 1.32 | 25.3 | 17.6 / 14.5 / 37 | 7.8 / 27.8 | 11.1 (3.5) | 543 / 746 | 480 | 2-7 | - |
| rc8 | 1574 | cage | 35.9 | 1.20 | 27.9 | 20.0 / 16.5 / 45 | 7.9 / 27.1 | 11.6 (3.6) | 560 / 691 | 452 | 2-7 | - |
| rc8 | 1646 | cage | 41.2 | 1.37 | 24.3 | 17.6 / 15.5 / 39 | 6.5 / 29.1 | 11.4 (4.1) | 510 / 766 | 416 | 2-7 | - |
| rc8 | 1722 | cage | 43.3 | 1.44 | 23.1 | 17.5 / 15.5 / 38 | 5.6 / 26.1 | 10.5 (3.7) | 471 / 827 | 262 | 2-7 | - |
| rc9 | 931 | bridge | 71.2 | 2.37 | 14.0 | 13.4 / 13.5 / 29 | 0.6 / 13.6 | 6.4 (2.4) | 255 / 1141 | 0 | **7 alone** | 620/620 |
| rc9 | 1026 | bridge | 69.9 | 2.33 | 14.3 | 13.9 / 14.5 / 29 | 0.4 / 13.3 | 6.0 (2.0) | 230 / 1122 | 0 | **7** | 560/560 |
| rc9 | 1200 | cage | 67.0 | 2.23 | 14.9 | 13.8 / 14.5 / 35 | 1.1 / 21.6 | 6.4 (1.7) | 305 / 1077 | 120 | **7** | 580/603 |
| rc9 | 1284 | cage | 66.7 | 2.22 | 15.0 | 12.9 / 13.5 / 35 | 2.1 / 30.3 | 6.8 (2.1) | 323 / 1161 | 56 | **7** | 584/598 |
| rc10 | 1016 | bridge | 61.1 | 2.04 | 16.4 | 14.7 / 14.5 / 28 | 1.6 / 21.7 | 7.0 (2.7) | 353 / 1067 | 120 | **7** | 525/525 |
| rc10 | 1200 | cage | 58.9 | 1.96 | 17.0 | 13.2 / 12.5 / 29 | 3.7 / 48.1 | 6.7 (1.7) | 491 / 1072 | 441 | **7** | 485/503 |
| rc11 | 927 | bridge | 59.3 | 1.98 | 16.9 | 14.5 / 13.5 / 28 | 2.4 / 29.5 | 8.3 (3.1) | 325 / 1065 | 32 | 2-7 (R:5) | 533/533 |
| rc11 | 1012 | bridge | 48.3 | 1.61 | 20.7 | 15.8 / 13.5 / 39 | 4.8 / 26.8 | 8.6 (3.2) | 457 / 852 | 394 | 2-7 (R:6) | 442/442 |
| rc11 | 1185 | cage | 64.2 | 2.14 | 15.6 | 13.6 / 12.5 / 27 | 2.0 / 21.5 | 7.0 (1.8) | 427 / 1132 | 356 | 2-7 | 595/596 |
| rc11 | 1266 | cage | 71.3 | 2.38 | 14.0 | 13.0 / 12.5 / 30 | 1.0 / 20.0 | 6.5 (1.5) | 208 / 1241 | 30 | 2-7 | 663/671 |

Sources for the bridge rows of rc11:
- 927: rc11:922, 924, 925, 927, 938 and 941.
- 1012: rc11:1007, 1009, 1010, 1012, 1023 and 1026.

The other rows come from the same set of lines in each block. The render core comes from each run's
start line `window: render thread: ... kept to the fastest core 7 alone` (rc9:232, rc10:234) or
`could not be kept to the fastest core 7 alone: the system said yes and keeps it to cores 2-7`
(rc8:250, rc11:235), and from each block's `on cores ... R:7 (100 %)` against `R:5/R:6 (~25 %)`.

### What the logs do not give
The logs have no distribution of the intervals between presents. There is no histogram. The
presents line gives only counts, plus `longest replay` (a CPU time). `present calls` counts the
driver call's time over 20/50/100/300 ms, and none of those buckets is reached in any bridge block.
The spread can be read only indirectly, in three places:

1. **The alphas.** The 250-frame `rd: interp: alpha of the N presents` histogram.
   - rc11:1090: `76 at 0 (76 clamped from below, lowest -0.2944), by tenths 31 65 103 73 57 95 41 43 50 19, 17 at 0.999`. That is 11 % of the presents at a clamped 0, with peaks at 0.2-0.3 and 0.5-0.6.
   - rc9's bridge histogram is flat: `76 at 0, ... 56 86 100 104 98 92 91 66 70 57`.
2. **The holds.** The step rule's held/asked counts.
3. **The slow-replay lines.** These give single pictures' frame numbers and alphas. For example,
   rc11:1036-1043 show:
   - replay 2953: frame 1491, alpha 0.24
   - 2954: frame 1492, alpha 0.24
   - 2955: frame 1492, alpha 0.57
   - 2956: frame 1493, alpha 0.00 (clamped)
   - 2957: frame 1494, alpha 0.32

   So frame 1493 got one picture, at a clamped 0. Content time moved +0.33, +0.43 and +1.32 ticks
   between successive pictures. Likewise rc11:950-955: frame 1192 at 0.14, 0.63 and 0.62 (the
   content went back 0.01 of a tick), then frame 1193 at 0.00 and 0.24.

### "Not stable", in numbers
- **On the bridge in rc11, the rate swings between two regimes.**
  - 59.3 fps, about 2.0 pictures a tick (rc11:927). Here 32 of 600 steps were under the strict
    back-off.
  - 48.3 fps, 1.6 pictures a tick (rc11:1012). Here 394 of 600 steps were under the back-off. The
    back-off fell 480 steps (8 s) at rc11:979; before it, at rc11:806 (480 steps), the arrival
    block's steps were 590 of 600 strict (rc11:847).
- **So a tick gets 1 picture or 2 (and 3 in the cage).** The mean interval is 16.9 or 20.7 ms, but
  single pictures land 8-25 ms apart.
- **Inside a tick the alphas are uneven.** They cluster near 0.25 and 0.55, 11 % are clamped at 0,
  and the content step from one picture to the next varies from about -0.01 to +1.3 ticks
  (rc11:950-955, 1036-1043).
- **The GPU's time a picture is bimodal.**
  - The median is 13.5 ms in both rc11 bridge blocks, but the mean is 14.5 or 15.8 ms and the
    worst 28 or 39 ms.
  - Single pictures take 26-38 ms: replay 2754 at 38.3 ms (rc11:1015), 2013 at 27.3 ms (rc11:930),
    and 2953 and 2957 at 26.9 and 26.2 ms (rc11:1036, 1043).
  - Every picture has the same content: 36.2k-36.5k vertex invocations and 254 draws (rc11:1014,
    1030). So the slow ones are the hardware's, not the scene's.

### Is the bridge different from the cage, and from itself before the hints?
- **Same run, render thread on cores 2-7 (rc11).** The bridge's reads are 8.3-8.6 ms (interpolation
  3.1-3.2) against the cage's 6.5-7.0 (1.5-1.8). The bridge runs 48-59 fps and the cage 64-71.
- **Render thread on core 7 alone (rc9).** The bridge's reads drop to 6.0-6.4 ms. It runs 70-71 fps
  with 0 back-off steps, GPU idle 0.4-0.6 ms, and mean equals median (13.4/13.5, 13.9/14.5): no
  slow tail. The bridge is then as good as the cage (67 fps).
- **Before the hints (rc8, render on 2-7).** The bridge ran 39.5-64.3 fps (mean of the five blocks
  51.2) with the same pattern: reads 6.7-11.1 ms, 0-480 strict steps, GPU mean 14.8-17.6 against
  a median of 13.5-15.5.

  With the hints and the same placement (rc11), it runs 48.3 and 59.3. The hints changed this
  little. **[inf]** The rc9 improvement credited to the hints (memory note of 2026-11-11 22:15Z)
  coincides with rc9 being one of the three runs of 25 logs where the core-7 pin held (see cause 1).

Across the 18 blocks of the table:
- reads against fps: r = -0.96.
- strict steps against fps: r = -0.80.
- GPU idle before a replay against the GPU's mean: r = 0.88.
- GPU idle against the slow tail (mean minus median): r = 0.90.
- reads against GPU idle: r = 0.95.

(These are computed from the table with Python's `statistics.correlation`.)

---

## (b) The causes

### 1. The render thread's reads are too long, because the core-7 pin usually fails (strong evidence)
**What the code does.** It plans to put the render thread on the fastest core alone
(`port/platform/render_thread.c` `place_thread_begin`, rc11:224). The system "said yes and keeps it
to cores 2-7" in 20 of the 25 Pixel logs under `evidence/`. It kept it on core 7 only in v0.11.5-rc1,
rc9 and rc10 (and in the v0.11.4 Adreno log). I checked this by grepping each log's
`window: render thread: the high priority` line.

**What placement costs.** When refused, the render thread shares cores 2-6 with the submit thread
and the game thread (`on cores G:4 R:6 S:3`, rc11:1009), while core 7 averages 748-789 MHz
(rc11:936, 1021), that is, mostly idle. When kept (rc9), core 7 averages 1106-1198 MHz and the
bridge's reads are 6.0-6.4 ms, against 8.3-8.6 ms. These are the same code and the same scene: rc9
to rc11 changed only logging (`git log 2912ab698..f9be7a9bd`: the DIAG rounds 5 and 6).

**Why reads decide the rate.** The rule that holds further pictures (`pace_rt_further_hold`, DISPLAY.md
"Further presents and the game step") lets one through only when its reads end inside the next
step's slack. The closing step takes 9.0 ms (rc11:1009 `its mean 9.0 ms`), so at reads of 8.5 ms
the second picture of a tick is at the edge of what fits. Hence held/asked of 325/1065 and
457/852, against 230-255 of 1122-1141 on core 7.

**[inf] Why there is no core-run-queue effect.** `ran / waited for a core: render 4.3 s / 0.0 s`
(rc11:1009). The cost is the core's speed (the mid cores are 3.1 GHz against 3.8, and their
governor runs them lower), not waiting for a core.

**Why the pin is refused is not known** (see (d)).

### 2. The strict back-off turns misses into 8-second episodes at a lower rate (strong evidence for the episodes; inferred for their size)
**The mechanism.** Three of the pictures' misses over 2 ms within 300 steps plan every step at the
whole period. That lasts 120 steps, doubling up to 480 (`pace_step_est_note`, DISPLAY.md lines
1018-1031). On the bridge in rc11 this happened at:
- rc11:806: 480 steps, 4th fall-back.
- rc11:979: 480 steps, 5th fall-back (late by 5.6 ms, 5.9 of it waiting for a picture).

It covered 590, 32 and 394 of each block's 600 steps (rc11:847, 924, 1009). rc9 had none on the
bridge (rc9:927, 1023).

**Why the strict plan cuts the rate. [inf]** Under it the closing step has no slack, so the second
picture of a tick must finish its reads by the next tick's due time. It is posted after the step
between frames, about 17.5 ms into the tick (the trace rc11:1046 asks 16.0 ms before the due time).
With reads of 8.5 ms plus a slot-fence wait that varies, it sometimes fits and sometimes does not:
1.6 pictures a tick (48.3 fps).

**Why misses happen there. [inf]** The misses that start back-offs are "waiting for a picture"
(rc11:979, 1075-1078). That fits a GPU-slow picture (cause 3) delaying the slot fence the next
picture's reads wait for.

### 3. GPU pictures at 2-3x their time, more often when the GPU has idled (medium confidence; the GPU's clock is not readable)
**What is ruled out:**
- **Overlap of two pictures on the GPU.** 0 begun before the one before ended, in every block of
  every run (e.g. rc11:941, 1026).
- **Content.** The vertex invocations and draws are constant (rc11:1014, 1030).
- **Thermal.** Headroom 0.58-0.61, status NONE (rc11:937, 1022).
- **The performance hints.** rc8 had no hints and has the same tail (rc8:1092 mean 16.0 / median
  13.5 / worst 35; rc8:1411 17.6 / 14.5 / 37).
- **The mesh uploads.** Replays 2953 and 2957 (GPU 26.9 and 26.2 ms) uploaded 12 meshes
  (143 KB), but so did 2954 and 2956 (13.5 and 16.2 ms) (rc11:1036-1043).
- **Contention for a CPU core.** Waits for a core were 0.0-0.1 s per block.

**What fits:**
- **GPU idle predicts the tail.** The tail (mean minus median) tracks the GPU's idle before a replay
  (r = 0.90). Blocks with under 1 ms of idle have no tail (rc9:931, 1026; rc8:1315). Blocks with
  4-8 ms of idle have 2-3.5 ms of tail (rc11:1012, rc8:1411, rc8:1574).
- **[inf] A clock drop after idle would explain it.** The GPU's DVFS lowers the clock during the
  idle that holds create, and the next picture runs at the lower clock. That is the usual
  utilisation-governor behaviour, and it matches "every pass slower" in replay 2754 (rc11:1015):
  - list 3: 14.99 ms against the block's 6.85 mean
  - list 0: 8.03 against 4.27
  - aura: 3.82 against 2.30
  - present: 2.87 against 1.08
- **Against a pure clock factor:**
  - Replay 2013 (rc11:930) is slow only in list 3 (14.75 against 6.17) and the aura. Its list 0 is
    *faster* than the mean (2.82 against 3.13) and its present is unchanged.
  - The CPU side of the slow pictures is slower too. Replay 2953 had interpolation 4.1 and submit
    7.3, against the block means 2.86 and 4.65 (rc11:1017, 1036). Replay 2957 had 4.5 and 5.9.

  Both point instead at a memory-bus clock dip or at another client of the GPU (the compositor)
  for some pictures. **[inf]** List 3 is the most bandwidth-bound piece: it loads and stores 19.5
  MB each way a picture (rc11:1015).
- **The verdict.** The logs cannot separate a GPU clock drop after idle from a shared bus or
  compositor event (see (d)). Either way the slow pictures are more frequent when the pipeline
  leaves the GPU idle, and the pipeline leaves it idle because of cause 1.

### 4. The as-made pacer posts pictures at the game step's edges, so even a steady 2 a tick is uneven (high confidence on the mechanism, from the code; the histograms agree)
**The code.**
- `port/platform/window_present.c`, `pace` loop (lines 937-1068): with vsync off and uncapped,
  `gap = pace_present_gap(...)`. That is 7.81 ms (15/16 of the 8.33 ms refresh in mailbox,
  `pace_policy.c:28-49`), and it never binds at 13.5 ms pictures.
- A further present is asked only when the game thread runs the loop, that is, after a step. The
  alpha is taken at the ask (`rd_present_clock_alpha`, window_present.c:1041). Then
  `rd_present_post` waits for the picture before (`presentDrain`, `port/render/rd_thread.c:984-1015`;
  rc11:1009 `slot waits 173 (655.1 ms ...)`, 3.8 ms a wait).

**What that does in a tick. [inf]** These numbers are from rc11:1009/1010.
- The closing step runs 0-9 ms.
- The tick's own picture is posted at about 9 ms (alpha about 0.27; the observed 0.24-0.32).
- The step between frames runs at 16.7 ms, slightly late, after that picture's reads end at about
  17.5 ms.
- The further picture is asked at about 17.5 ms (alpha about 0.53; the observed 0.57).
- A third ask at 17.5 + 7.81 = 25.3 ms is held on the bridge. In the cage, at reads of 6.5 ms, it
  sometimes passes, giving 0.76.
- So two pictures a tick are sampled about 8.5 ms apart and then about 24.8 ms apart. The GPU then
  shows them about 13.5-20 ms apart, because it works on them one after the other.
- The content step per shown picture therefore alternates between about 0.6x and 1.3x real time:
  judder at a steady 59 fps.

**What the present clock does to it.** The clock (`rd_present_clock.c`) runs at the mean interval
and pulls an eighth of the error a present. So it smooths this only partly, and it resets when the
error is over half a tick. Its value at a tick's first picture is often before the tick's close, so
11 % of presents clamp to 0 (rc11:1090; DISPLAY.md 2192-2196). A reset sets it back to the measured
time, which is how frame 1192 went from 0.63 to 0.62 (rc11:952-953).

**Even placement is possible.** Two pictures a tick 16.67 ms apart fit the step rule's normal plan
at these reads:
- The tick's own picture at about 9 ms.
- The further one at about 25.7 ms. Its reads end at about 34.2 ms, 0.9 ms past the next due time,
  inside the closing step's slack of about 5 ms.

**[inf] It does not fit the strict back-off plan** unless the reads are under about 7.6 ms. Three a
tick (90 fps) would need pictures 11.1 ms apart, which is under the GPU's 13.5 ms median, so it
does not fit at all. Two a tick is the only even cadence this phone can sustain on the bridge, and
the cage's 64-71 fps is "2 plus an occasional 3rd": uneven by construction.

### 5. Why the bridge and not the cage (medium)
**The bridge's interpolation costs twice the cage's.** It is 2.6-3.2 ms against 1.4-2.1 (rc11:932
`interp 2.63`, 1017 `2.86`, 1190 `1.56`, 1271 `1.38`). The rd keep lines show why:
- **Bridge** (rc11:969, 1001): of 21126 and 14868 skinned meshes' pivots, 29 % and 27 % were kept
  from an earlier present. Of 2264 and 1584 shadow volumes' prism pairs, 56 % and 37 %. There are
  6792 and 4752 mesh-stream comparisons.
- **Cage** (rc11:1167, 1241): 78 % and 83 % of 6768 and 8720 pivots kept.

**[inf]** The bridge's skinned meshes get a new stream serial every tick, so their per-tick work is
made again at each present. The `rd: interp` lines show more moving parts on the bridge (21969 and
16333 rotations blended, 300-465 shadow volumes moved across a topology change).

Those 1-1.5 ms of reads are what push the bridge over the step rule's edge when the render thread
is on the mid cores (cause 1), and not in the cage. The bridge's long shadow volumes are list 3 (6.85
ms a picture, the largest class, rc11:1013), which is also where the slowest pictures lose their
time (cause 3).

**Not causes:**
- the 12 meshes (143 KB) uploaded on a tick's first picture (cause 3).
- the 10 s print: `the window thread's 10 s lines 2.01 ms` (rc11:1034), on the window thread.
- the hint reports: `1.67 ms in all` in 10 s (rc11:1023), on their own thread.

---

## (c) What to change, ranked by expected effect on evenness

### 1. Make the render thread's core-7 placement hold (no rule touched; largest measured effect)
**Where:** `port/platform/render_thread.c` `place_thread_begin`, plus the 10 s block (the
`ico_render_thread_tick` path).

**Change.** When the read-back mask is not the requested core:
- try again at play time and on each 10 s block, and log each attempt;
- while refused, keep the submit thread off the render thread's cores, so the two do not share the
  mid cores that core 7 leaves idle.

**Expected.** The rc9 and rc10 bridge numbers: reads about 6.0-7.0 ms, 61-71 fps, 0-120 strict
steps, GPU idle under 1.6 ms, no slow tail.

**Proof in the log.** All of these:
- `window: render thread: ... kept to the fastest core 7 alone` (or a new re-pin line).
- `on cores ... R:7 (100 %)` in every `game thread:` line.
- The step rule's `reads` at 6-7 ms on the bridge.
- `steps planned at the whole period` near 0.

**Risk.** The refusal's cause is unknown, so a retry may also be refused. Core 7 shares with the
system's own work.

**Owner's rules.** No key and no automatic rate change.

### 2. Shorten the step rule's strict back-off, or keep slow-GPU outliers out of its count (limiter parameters; the owner decides)
**Where:** `port/platform/pace_policy.c` `pace_step_est_note`, `PaceStepEst`,
`PACE_STEP_MISS_WINDOW`; DISPLAY.md 1009-1048.

**Two alternatives:**
- (a) Cap the fall-back at 120 steps (no doubling to 480).
- (b) Do not count toward the third miss a miss whose wait was for a picture over twice its typical
  GPU time. The render times' spike rule (DISPLAY.md 967-970) already treats such a picture as a
  spike.

**Expected.** The 48 fps episodes (rc11:1012) become 59 fps (rc11:927-like). It cuts the 8 s swings,
not the judder inside a tick.

**Proof in the log.** `steps planned at the whole period after the pictures'` at 0-120 a block on
the bridge, instead of 394-590. Fewer `back-off 480 steps` lines. `step late max` stays under about
10 ms. The audio line's `held back` stays 0.

**Risk.** More steps start late by a few ms, and the game's clock trails by up to about 6 ms more.
The audio leads by 120 ms (AUDIO.md), so it is not reached.

**Owner's rules.** This is the owner's own earlier design (the doubling came from a phone log,
DISPLAY.md 1024-1031), so it is the owner's call. It remains a throughput limiter.

### 3. Even spacing inside a tick (this is the judder itself; it touches the owner's rules)
**What the code does today that makes the spacing uneven.** As made, the alpha is taken when the
game thread asks after a step (window_present.c:1041). Asks happen only between the game thread's
steps. The 7.81 ms gap never binds. Each picture's display is set by the GPU's serial queue, not by
the ask. So sample times and display times differ by an amount that varies (the drain wait 0-23 ms,
the slot wait 4.7 ms a picture (rc11:1009), the GPU 13.5-38 ms).

**What the Frame rate row offers today** (`port/ui/settings.c:404-405`): Original, Uncapped, 60,
120, 144, 240. On this phone:
- **Original.** One picture a frame at 30, perfectly even.
- **60.** The timer path with a 16.67 ms gap on a grid (`pace_next_present`), the mailbox, the
  present allowance and the smoothed clock with a nominal of 16.67 ms. There is no vsync lock,
  because 60 is not the 120 Hz refresh (DISPLAY.md 1114-1115). The docs' model at this phone's
  bridge numbers gives 53.3-54.4 presented fps (DISPLAY.md 1119-1123, `testDefaults`), not 60.

  **[inf]** A 60 grid point that falls inside the closing step makes the posts alternate, early
  and late (e.g. 12.7 / 20.6 ms). The clock evens the alphas, but the display times are as uneven
  as the posts.

  None of the evidence logs ran at 60, so this is not measured on the phone.
- **120 and up.** These equal or exceed the refresh, so they take the vsync lock with 2 presents a
  step or present once a refresh. Both need pictures under 8.3 ms: not feasible here.

**Options, best first:**

- **(a) A vsync lock at half the refresh for Frame rate 60 on a 120 Hz screen.**
  - **What.** One present a step and FIFO. The grid's slot is 2 refreshes (16.67 ms, within 1 % of
    the 16.683 ms step: `pace_grid_period_ok`). The alpha is exactly `k / perFrame`, i.e. 0 and 0.5
    (`pace_lock_alpha`).
  - **Why it is even.** FIFO shows each picture on its refresh in order whatever its post time, so
    a GPU that finishes each picture within its 16.67 ms shows 2 refreshes each.
  - **Where.** `pace_policy.c` (`pace_lock_presents`, `pace_grid_period_ok`), `window_present.c`
    (`pace_locked`), `window_host.c` (`video_settings`: FIFO for this case).
  - **Owner's rules.** No key. The rate is the one the user chose (60), never changed by itself.
    It is a lock the user asked for, not a quantizer on uncapped.
  - **Proof in the log.** The alpha histogram shows two values, 0 and 0.5. `lock held` and
    `waited` on the 10 s line. 59.9-60.0 presented fps on the bridge with core 7, or a count of
    late pictures shown a refresh late (the GPU's 26-38 ms pictures).
  - **Risk.** The slow pictures still repeat a refresh, and FIFO adds up to a refresh of latency.
    It needs the reads to fit two a tick under the step rule, which they do unless the strict
    back-off is in force (cause 4, change 2).
  - **The owner decides** whether 60 on a 120 Hz phone should lock (today it deliberately does not,
    DISPLAY.md 1114).

- **(b) Uncapped as a throughput limiter at the GPU's own rate.**
  - **What.** As made, set the gap to the median GPU span the pipe already measures (`the GPU's
    time would pace them to N a step`, rc11:922) instead of 7.81 ms, on the existing grid. Posts
    then come about one GPU picture apart (e.g. 9 and 24 ms, not 9 and 17.5), and the queue and
    its waits shrink.
  - **Owner's rules.** The presented rate is what the GPU makes either way: a limiter, not a
    quantizer. It changes what "as made" means, so the owner decides.
  - **Proof in the log.** The alpha tenths flatten. `slot waits ... by a further present's` falls
    from 144/582 ms toward 0. The presented fps is unchanged within 2 %.
  - **Risk.** It loses throughput if the median overstates the GPU's time. Not when CPU-bound.

- **(c) The alpha from the predicted display time minus a constant latency.**
  - **What.** Instead of the ask time, use: the reads' end and the GPU's queue from `PaceRtPipe`,
    plus the GPU's median, minus a fixed latency. Content steps then match display steps whatever
    the post times.
  - **Where.** `window_present.c:1041`, `rd_present_clock.c`, plus a pure function in
    `pace_policy.c`.
  - **Owner's rules.** No rate is touched.
  - **Risk.** The prediction is wrong for the 26-38 ms pictures, and it needs a test against the
    replay tool's `--interp` corpus.
  - **Proof in the log.** Only with the line in (d).

- **(d) Hysteretic "N a tick" for uncapped** (2 at 60 when the GPU allows 2, 3 at 90 when it allows
  3, never a mix). This is a quantizer, and the frame rate would change by itself. It conflicts
  with both of the owner's rules. Not recommended, and not needed here, since 3 a tick never fits
  on this phone.

### 4. The performance hints' target (low expected effect on evenness; for correctness)
**Today.** The target is `pace_present_gap` for uncapped mailbox, 7.81 ms (window_perf_hint.c:175-180).
The reported total is max(GPU, CPU) (`perf_hint_total_ns`), 13-16 ms, so `over target in` is
442/442, 533/533 and so on.

**What the evidence says.** There is no sign that the permanently-over target makes the governors
oscillate:
- thermal headroom is flat at 0.58-0.61;
- the tail and the rate swings exist in rc8 without hints;
- the CPU clock samples (40 a block, every 250 ms) are no more spread in rc11 than in rc8
  (rc11:1021 against rc8's).

**[inf]** A PID that is always over target saturates; it does not oscillate.

**Change.**
- Set the target to the interval the pacer achieves: the present clock's mean step
  (`rd__present_clock_step_ms`), held between the refresh and the step period. Then a report is
  "on target" when the pacer does as well as planned.
- Report the CPU duration against it, with the GPU's duration in its own field (already sent),
  rather than a total that the GPU dominates and that CPU boosting cannot shorten.

**Proof in the log.** `of the X ms target; over target in N` at around half the reports. The reads
(step rule means) are not longer than before. Presented fps is unchanged.

**Risk.** Less CPU boost could lengthen the reads, which cause 1 says are the limit. It must be A/B
measured on the phone; this is not a guess to ship.

**Owner's rules.** No key.

**Not verified in this session.** My recollection of Android 16 (API 36) additions:
`ASessionCreationConfig` with a graphics-pipeline flag, `APerformanceHint_setNativeSurfaces`, and
`ASystemHealth_getCpuHeadroom`/`getGpuHeadroom` (the last could give the GPU headroom that sysfs
does not: rc11:19 `no GPU entry in /sys/class/devfreq`). Check them against the NDK headers before
use.

### 5. Cut the bridge's interpolation (performance, not pacing)
**Where:** `port/render/rd_interp_mesh.c` (the pivots and stream comparisons), `blendPrisms`'
`prismSetKept`.

**Change. [inf]** Work out first, with the bridge dumps (evidence/rc2-rc3 v2809/v4761) and
`rd_replay_tool --interp`, why only 27-29 % of the skinned pivots are kept on the bridge against
78-83 % in the cage. If the blend's scratch write gives a new serial at each present, the tick
pair's pivots could be keyed on the two ticks' source serials.

**Expected.** About 1 ms off the reads, bringing the bridge to the cage's level.

**Proof in the log.** `interp` at about 1.5-2 ms in `N replays: CPU`, and `kept ... skinned meshes'
pivots` over 50 % on the bridge.

**Risk.** The output must stay byte-identical (the replay-tool gate).

---

## (d) What these logs cannot decide, and the line that would

1. **Why the GPU's pictures take 2-3x.** The candidates are a clock drop after idle, a memory-bus
   dip, and another GPU client.

   **The line, one per 10 s block.** The GPU's time a picture by the idle before it, and the slow
   pictures' circumstances:

   `window: GPU time by the idle before it: under 1 ms N (median M, 90th P), 1-5 ms N (...), over 5 ms N (...); pictures over 1.6x the median: K (after an idle over 5 ms A, first of their tick B, with an upload C, list 3 the slowest piece D)`

   Slow pictures concentrated after long idles would mean DVFS: then fix causes 1 and 2 and
   consider keeping the GPU fed. Slow pictures independent of idle, with the CPU parts slow too,
   would mean the bus or the compositor.

   If API 36's `ASystemHealth_getGpuHeadroom` exists on the phone, its sample at a slow picture is
   the direct check.

2. **The judder itself (display spacing and content steps).** No line measures them today.

   **The line:** `window: shown pictures: intervals by refreshes 1 N1, 2 N2, 3 N3, 4+ N4; content step a shown picture: median S ticks, 10th-90th A-B`. The intervals would come from the GPU ends or from `VK_KHR_present_wait`, which is offered behind `ICO_VK_PRESENT_WAIT=1` (rc11:35). The content step is frame plus alpha differences.

   Every change in (c) should be judged by this line, not by the mean fps.

3. **Why the core-7 pin is refused in 20 of 25 runs.** The pin returns success, and the read-back
   then says 2-7.

   **The line, at start and at each 10 s block:** `window: render thread cores: asked 7, read back 2-7, cpuset <the task's /proc/self/task/<tid>/cpuset>, re-pin <kept|refused>`. It would show whether a cpuset move (the app's top-app transition) resets it, or whether a vendor scheduler rule forbids a single-core pin.
