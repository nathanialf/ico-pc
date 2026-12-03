> Working note kept as the source that docs and code comments cite. Paths starting `scratch/`,
> `ico-dumps/` or `ico-pc-wt/` name the maintainer's local work files, frame dumps and
> worktrees, which are not in the repository (dumps hold disc content; logs describe testers'
> devices). The numbers quoted from them here are the record.

# PERF hand-back (v0.11.17): the frame rate collapse (issues 179 and 230)

Worktree ico-pc-wt/PERF, branch wt/PERF from c56ec2d54. Commits:

- `88af1307f` pace_policy.c/.h, window_present.c/.h, render_thread.c, rd_thread.c/.h, pace_rate_test.c: the step rule plans a frame whole, the render thread's plan counts a picture posted as in progress from its post, the slot ahead read on any thread (plus rd_tex_test check, CMake, ci_costs, DISPLAY.md, PLATFORM.md, TESTING_PROGRAMS_2.md, release notes)
- `1eadfdbe1` window_present.c: the frame-level miss judgement only with interpolation on (Frame rate Original judged as before)

## Verdict

**The two collapses have different causes.**

- **Steam Deck (issue 230), timer path, 2x: the collapse is in our pacing. I reproduced it.** The step rule acted as a quantizer. When a picture's reads ran a little past what the rule plans for, it held every in-between picture. The rate then fell from 2 pictures per game frame to 1: 60 → 30 per second at reads of about 19 ms against a 5 ms closing step. The model drives pace_policy.c's own rule at the log's numbers and reproduces the log's slow seconds (30-44 per second) and the blocks of 47-48. Fixed (below).
- **Mali-G52 boat (issue 179), Frame rate Original: not our pacing. The hypothesis is dead as stated.** In every slow block of every version (v0.11.5 to v0.11.16), the presented rate equals 1000 / (the GPU's mean span per picture) within 1-5 %. In each of those blocks the GPU is 93-99 % busy, and no picture's timestamps overlap another's ("0 begun before the one before ended" in every block). Our gate, slot ahead and ahead order deliver 1/G. The model of that path gives 18.4 per second at a steady 54 ms and 1/(mean) for the log's own spread of spans. The phone's 10.8 per second is its GPU taking 87-90 ms per picture on average. The per-second medians are 47-66 ms, so the gap is a heavy tail of 100-240 ms pictures. That tail is GPU time; the logs cannot say from what. No pacing change ships for it.

## 1. The state machine (from the code, c56ec2d54)

### A. Frame rate Original (rd_core.c `originalPicture`, rd_thread.c, rd_submit_thread.c)

Inputs: vsync period V (PAL 20 ms, NTSC 16.683). A game frame closes every 2 vsyncs, so T = 2V. C is the render thread's walk. G is the GPU's time per picture. p is the driver's present call once the GPU work has ended (1.5-1.8 ms on the Mali). There are 2 frame slots.

1. At each frame close (`rd_end_frame`), the gate on the game thread asks `rd__thread_picture_busy`. The answer is busy (RD_BUSY_RENDER / RD_BUSY_SLOT) while the render thread's job for the picture before has not ended. That job includes the slot ahead: at its end it waits for the next picture's frame slot, which means the jobs of the picture two before (its GPU end and present) and that slot's fence. With the ahead order on, the submit thread's work never counts as busy. One at a time, it counts unless the job is in its GPU wait with nothing behind it (RD_BUSY_SUBMIT). Also `pace_original_gate`: skip when the step is a whole period late. **Busy or late means the frame is not presented.**
2. Hand-over: the render thread walks (C), posts the job to the submit thread, then runs the slot ahead. So the render thread is free at max(reads end, the picture before's job end, its GPU end).
3. Submit thread: the GPU's end first (the verdict, Mali only) plus the ahead order. Each job is submitted as soon as it is posted. The GPU starts it at max(submit, the previous picture's GPU end). A waiter thread waits for the held job's GPU end, then presents it (p) and takes the next. The GPU therefore holds at most 2 pictures: 1 running and 1 queued, never more. One at a time: submit, wait for the GPU end, present; the next job is submitted after that present. Plain (verdict off): submit and present at once, bounded by the 2 slots' fences.
4. The game's steps never wait for the picture (only a keep frame waits).

So the rate is min(1/T, 1/max(G, C + ...)). With the ahead order, the GPU idles only when the tick phase plus C plus p exceeds the time it has left on the current picture.

### B. The timer path with interpolation (window_present.c `window_present_pace`)

Inputs: P = 16.683 ms per step. A frame is 2 steps: the closing step S (it records the frame; its first renderer call waits for the reads of any picture in progress) and the step between B (0.2 ms, no renderer call in play). R is a picture's reads (interpolation + uploads + walk; it holds the renderer's state). G is the GPU. The cap gives a gap of 16.67 ms (Frame rate 60) or 0 (uncapped, vsync off). Mailbox, 2 slots, submit thread with the slots apart.

Each step: step_note (the step's own time, miss or not, estimates, back-off), then the pace loop until the deadline:

1. **Late skip** (`pace_late_skip`): a new frame a whole period late is left unpresented, never 2 in a row.
2. **The idle ask** (`pace_rt_fill`): a further present is asked only with the render thread idle (`ico_render_thread_plan().sinceNs == 0`). Otherwise wait for idle up to the deadline. Not idle by then: none this step.
3. **Guard + step rule** (`rt_further_hold` → `pace_rt_further_trace`): `pace_rt_pipe_idle` first corrects the pipe by the last job's end. Hold if the further picture's predicted reads end (post + R, or after the interpolation the slot fence, then the rest) passes the next step's start plus its slack `P - (S_plan + 2 ms)`. When the next step closes a frame, also hold if the step after (between), placed behind the new frame's picture's reads, would start past its own slack (TEST_AFTER). With the slot ahead on, the GPU test (TEST_GPU) applies as well.
4. **Present allowance** (`pace_budget_allows_paced`; not when as made).
5. **Gap** (`pace_next_present`).
6. **present_once**: the hand-over drains the render thread's previous job (slot ahead included), then posts. The render thread reads (R) and posts to the submit thread. The GPU starts at max(submit, previous end). The job ends with the slot ahead: the GPU end of the picture before.

The coupling that matters: **the closing step waits for the further picture's reads**. The game step and the pictures' reads run in series. The most the CPU chain allows is 2 pictures per frame while S + 2R ≤ 2P, else (2P - S)/R per frame.

**Where it quantized:** the step-by-step slack lets a further picture push the closing step's start late by at most `P - S_plan - 2`. After one held picture, the next further is asked once the new frame's reads end, at S + R - 2P before the next closing due. Its reads end at S + 2R - 2P. Once that exceeds the slack (S + 2R + S_plan + 2 > 3P), every further is held, permanently: 30 per second. DISPLAY.md said so itself ("The rate is not proportional to the cost: it steps at the bound"). TEST_AFTER adds the same cliff by assuming the step between waits for the new frame's reads.

## 2. Reproduction (model vs log)

Model: scratch/v01117/PERF/sim/pace_sim.c, built against the worktree's real pace_policy.c (`sim/` and `bin/`; outputs in `out/`). The same models, cleaned, are the new ctest `pace_rate`.

### B, the Deck (v0.11.14 log, ico-pc-previous.log, stage 22)

Per block (my table, `scripts/deck_blocks.py`). Reads and GPU are the step rule's asks' means. Closing step mean and deviation are from the game thread line.

| block | reads | GPU | log fps | model today (no read spikes) | model today, 5 % reads ×1.6 |
|---|---|---|---|---|---|
| prev:7233 | 8.0 | 13.2 | 59.9 | 60.0 | 60.0 |
| prev:6444 | 8.9 | 11.7 | 57.2 | 60.0 | 60.0 |
| prev:7094 | 11.1 | 14.0 | 56.1 | 60.0 | 59.9 |
| prev:6543 | 12.3 | 13.4 | 55.6 | 60.0 | 59.1 |
| prev:9391 | 13.9 | 14.5 | 58.1 | 59.9 | 57.4 |
| prev:6695 | 14.1 | 14.6 | 48.1 | 56.7 | 53.0 |
| prev:6618 | 14.7 | 14.7 | 47.3 | 54.0 | 46.7 |
| prev:7171 | 17.6 | 15.9 | 42.5 | 44.7 | 39.1 |

The block means hide two regimes. prev:6618's seconds are 48 43 44 38 30 32 57 60 60 60. The 30-32 seconds have pictures of 17-20 ms (the slow replays at :6542-:6616: interpolation 7.9-8.8, upload 4.5-5.1, walk 5.2-5.4). The model's sweep at the Deck's closing step (5.0 ms, deviation 1.7) and GPU (14.7 ms):

| reads | today's rule | most the CPU chain allows ((2P-S)/R) | frame planned whole (fix) |
|---|---|---|---|
| 14 | 57.6 | 59.9 | 59.0 |
| 16 | 48.6 | 53.1 | 52.3 |
| 17 | 42.8 | 50.0 | 49.3 |
| 18 | 36.3 | 47.2 | 46.7 |
| 19 | 30.6 | 44.7 | 44.0 |
| 20+ | 30.0 | 42.5 | 42.0 |

**What the model proves:** given the code's own rule, the Deck's numbers produce the collapse (30 per second at reads ≥ 19-20, 43-48 in the mixed blocks). The game step and the reads in series, plus the rule's per-step slack, are enough to produce it. The CPU or GPU being too slow is not needed. **What it does not prove:** the Deck's per-picture read distribution. I calibrated the spikes; they were not measured. The block-level match depends on that assumption, and the per-second regimes match qualitatively.

**Premises the log contradicted (the brief's reading of prev:7174):**
- "386 of 767 in-between presents HELD": these are asks, not presents. Most are made in the microseconds right after a hand-over, for a picture the gap would never have let through.
- "the GPU's slot fence 215": these holds are artifacts of the same race. Every traced hold has "the picture in progress done in 0.0 ms". Its fence equals the just-posted picture's (or the one before's) predicted GPU end. Example: hold 9 at prev:6668 has its fence at +3.2, the just-posted picture's predicted end is +3.1, and the pipe's "submit thread free" equals now.
- "CPU + GPU in series": not the mechanism. The GPU idles 6.5 ms per picture because the CPU chain (closing step + 2 reads) is the limiter. The GPU idle is a consequence.

### A, the Mali (v0.11.15 log, v01116/evidence/179/unz/ico-pc.log)

| GPU per picture | model (ahead order, C 17, T 40) | 1000/G | log |
|---|---|---|---|
| 38 steady | 25.0 | 26.3 | 24.9-25.0 at 36-37 ms medians |
| 41 | 23.9 | 24.4 | |
| 45 | 21.3 | 22.2 | |
| 54 steady | 18.4 | 18.5 | (no steady 54 ms block exists) |
| 90 steady | 11.1 | 11.1 | |
| the boat's spread (108 calls: 23 < 50, 45 of 50-100, 40 > 100 ms) | 9.4 (mean 103) | 9.7 | 10.8 (mean span 90.6) |

Log arithmetic, every slow boat block (fps vs 1000/mean span): v0.11.15 :1382 10.8/11.0, :1559 11.4/11.5, :1660 11.0/11.4; v0.11.14 :1250 9.5/9.6, :1486 8.8/8.9, :1394 15.4/15.5; v0.11.16 second start :1519 11.9/12.5, :1596 11.4/12.0; v0.11.13 :868 19.4/21.2, :931 16.9/18.6 (one at a time, its GPU gap). **What it proves:** the pacing turns the GPU's time into pictures at 1/G. No queue grows past 1 picture waiting behind the one running. **What it does not prove:** why the GPU's time has the tail.

Facts about the tail, from the logs (not a cause):
- The per-second median span is 47-66 ms at 52-82k triangles while the block mean is 87-90. The stalls (single passes at 13-44 times their median) land in pieces roughly in proportion to their share of GPU time (list 0: 71-77 % of stalls against 64-73 % of time), **except the VU pre-pass: 0 stalls in ~120 at 6-9 % of the time**. Only render passes stall; the compute pass never does.
- Same boat positions (same triangle counts per second): v0.11.16's second start (pre-pass off, ahead off, robust on) gives steady pictures of 70-104 ms with the longest present interval ≈ the span + 7 ms. v0.11.15 (pre-pass on, ahead on) gives medians of 47-66 with intervals of 150-470 ms.
- Across versions: a heavy tail (longest present calls 2.5-8× the median, tens over 100 ms per block) appears in v0.11.5/7/10/12 (present returning at the picture before's GPU end, so 2 pictures queued) and v0.11.14/15 (ahead order, 2 queued). It is absent or rare in v0.11.13 and v0.11.16's second start, both 1 picture at a time. **This is a correlation with confounds** (other renderer changes between versions; v0.11.13 covered only 3 boat blocks; v0.11.16's second start also had the pre-pass off). It is the one candidate on our side, and it is not proven.
- The flat 28-40 ms span from 16k to 52k triangles: at 50k in the boat the span is 33-42 ms (v0.11.15) against 70 ms with the pre-pass off at the same positions. The pre-pass saves about 30 ms there.

## 3-5. The fix (B) and the rate table

1. **The frame planned whole** (`pace_step_frame_planned`, `PaceRtAsk.afterBetween`, `pace_step_end_by_ns`). The window asks this before a closing step whose step between waited for no picture's reads last time. In that case the closing step may start up to `2P - (S + B + 2 ms)` late, so the closing step plus the step between share the frame's 2 periods. TEST_AFTER reads the new frame's hand-over alone. step_note judges that closing step by the frame's end less B (interpolation on only). A step between that waited plans the next frame step by step, exactly as before. Every further present the rule passed before still passes, since the frame's slack is the larger.
2. **The plan counts a picture posted as in progress from its post** (render_thread.c `picPending`/`picPostAt`, `pace_rt_plan_since`). Before, the ask right after every hand-over read the render thread as idle. It planned a further picture as if posted at once and moved the pipe's reads end back (the Deck: 598 asks corrected by 15.7 ms each). In the model this matters most at uncapped: with the race, the variant had 24-48 steps late per 10 s.
3. **`rd_thread_slot_ahead_on()` on any thread** (rd_thread.c). It asked `rd_thread_submit_apart()`, which is true only on the render thread. On the game thread it was false on every Vulkan device with the submit thread, so the slot ahead's pipe corrections and TEST_GPU never ran where the slot ahead runs. Model effect at these loads: none measurable. It is a correctness fix to the plan's input.

Requirement used: rate ≥ 0.9 × the most the stages allow = min(60, 1000/G, (2P-S)/C pictures per frame). **The brief's line with C alone (1000/max(G, C)) cannot be met under this architecture above C ≈ 16 ms.** The closing step waits for the reads by design (the renderer's state is held), so the most is (2P - S)/C. Reaching 1000/C would need the game step to overlap a picture's reads, which is a change to the renderer's ownership. That is not plain and not in this package.

Rate table, 2x NTSC, closing step 4 ms ±30 %, reads C ±10 %, GPU ±10 %. Today → fixed, presents per second (the full rows are in out/pace_rate_test.out and out/pace_rate_test_today.out):

| G \ C | Frame rate 60: 5 | 12 | 17 | uncapped: 5 | 12 | 17 |
|---|---|---|---|---|---|---|
| 9 | 60.0→60.0 | 60.0→60.0 | 47.0→51.2 | 110.6→110.6 | 71.7→72.2 | 47.0→51.2 |
| 12 | 60→60 | 60→60 | 47.0→51.2 | 83.0→83.0 | 71.1→71.7 | 47.0→51.2 |
| 17 | 58.5→58.5 | 58.5→58.6 | 46.9→51.2 | 58.6 | 58.5→58.6 | 47.0→51.2 |
| 20 | 49.7 | 49.4→49.5 | 45.0→49.0 | 49.8→49.7 | 49.6→49.8 | 45.0→49.2 |
| 25 | 35.2* | 35.5* | 32.8→35.5* | 39.8 | 39.7→39.8 | 34.9→39.7 |
| 30 | 30.0* | 30.0* | 30.0* | 33.1 | 33.1 | 30.0→33.1 |
| 36-90 | 1/G, unchanged | | | 1/G, unchanged | | |

`*` = below 0.9 × the most, in both: the present allowance at Frame rate 60 with a GPU between 1 and 2 periods per picture (its documented "29 ms the new frames only"). That rule is unchanged and not asserted; it is an open item.

The Deck's waterfall (S 5 ms ±1.7, reads 17/18/19/20/25, G 14.7): today 43.2/36.7/31.1/30.7/30.2 → fixed 49.3/46.7/44.2/42.2/33.7 (most 50.0/47.2/44.7/42.5/34.0). Steps start at most 12.5 ms late, 0 steps miss the frame, the game holds 29.97.

Frame rate Original (A), PAL and NTSC, ahead order and plain: ≥ 0.9 × min(the tick's rate, 1000/max(G, C)) in every cell, today and fixed (nothing changed there).

**The test fails on today's code:** `pace_rate_test.c` built against c56ec2d54's pace_policy.c (the new helpers stubbed to today's window: step by step, the step's own deadline, the plan blind to a pending post) fails 16 checks. Those are the Deck's waterfall cells and uncapped G 25/30 at C 17. Built against the fix it passes (gcc -O2 -Werror, 0.21 s). pace_loop_test, pace_policy_test and clock_trap_test pass unchanged against the fix, built here with gcc. Their asks leave afterBetween false, so they model the step-by-step plan. The window now plans the frame whole when the step between was quiet; those tests' documented cells describe the step-by-step plan.

The same in both arms of the model, not changed by this package: in the 2x case with G ≥ 65 ms, the game's rate suffers. A lag is dropped now and then at 65 ms, and at 90 ms the game runs at 18.9 frames per second. The late skip presents a new frame at least every other frame, and its hand-over waits for the GPU through the slot ahead. Open item.

Steady case: every cell where today holds nothing gives the same presents (the table's unchanged cells). That is proven in the model only. On a device it is unverified.

### ctest regex

`^pace_rate$|^pace_loop$|^pace_policy$|^clock_trap$|^rd_tex$|^test_paths_check$|^docs_check$`

`rd_tex` is a device test (lavapipe). Its `threadSlotAhead` gains the check that fails on today's code: `rd_thread_slot_ahead_on()` asked on the game side equals the render thread's slot ahead.

### Log lines (changed or new)

- The 10 s step rule line gains: `; 812 asked with the frame planned whole (the step between after the next step waited for no picture: the closing step and it share the frame's two periods), 40 of them held`. This is the test's own text check; the counts here are illustrative.
- A hold's trace for such an ask: `...; the next step closes a frame, planned at 5.8 ms, the step between after it at 0.2 ms (it waited for no picture) and the 2.0 ms margin, the frame planned whole: it may start 25.4 ms late; held: its start past that by 12.1 ms; ...`
- Unchanged lines whose numbers change: "asked with the render thread idle: ..., the pipe's ends corrected by what had ended in N asks (X ms on average)" should drop from ~600 asks at 15-24 ms toward the real corrections. The "steps started late by the pictures ... (longest L ms)" figure will rise to about 12-14 ms where the frame is planned whole. "steps that missed their period" now counts a closing step against the frame's end.

### Checks run

- Compile checks (`-c -o /dev/null`, -O2 -Wall -Wextra -Werror -Wformat-truncation, script `PERF/scripts/cc_check.py`): pace_policy.c (gcc int-linux-x64, NDK clang android-arm64, gcc linux-x64-window), window_present.c and render_thread.c (gcc linux-x64-window), rd_thread.c (gcc int + window), the three existing pacing tests (gcc and NDK clang).
- rd_tex_test.c compiles with its own flags. With the extra -Werror it fails on ico2's typedef.h strict prototypes, the same as without my change.
- tools/format.sh --check, check_docs.py, check_test_paths.py and check_no_rom.sh all pass.
- Not checked: window_present.c and render_thread.c with the Android or Windows compilers (no compile database here has them).
- Not built, not run on a device.

## 6. Bringing the boat's GPU work under 40 ms (list only, not built)

From the v0.11.15 boat blocks (:1382 64k triangles, :1559 57k, :1660 76k; fast :1468 50k). Ranked by measured ms per picture:

1. **The tail: about 30-35 ms per picture on average** (mean span 87-90 against steady medians of 47-66 at the same positions). This is the largest single item. It is not work: single render passes stall, and the compute pre-pass never does. The cause is not known. The one candidate on our side is keeping 1 picture on the GPU at a time (the ahead order off on this phone). The cross-version correlation above supports it but does not prove it. Its cost would be the GPU gap of about 4-6 ms per picture (v0.11.13: GPU idle 4.8-9.2 ms before each picture). It needs no new GPU work, and I did not build it: switching the ahead order off is the owner's decision, and the brief forbids self-switching. The phone's next log would show whether the tail goes.
2. **list 0 (the scene): 58-64 ms mean, about 25-35 ms steady** (19.7 ms at 50k in the fast block; 243-395 draws, 0.35 Mpx, 3 MB stored, the tiler's pass holding the earlier passes' tile work). It includes the two-pass blend's doubled vertex work: 259-483 draws drawn twice (13-18k triangles' vertex work twice, ":1393" / ":1479"). The one-pass blend that would remove it glitched on this phone (v0.11.8-v0.11.10, removed in v0.11.11; its small form's mark failed with v0.11.16's loss), so it is not a safe path. Nothing else measured in list 0 can be removed without a new kind of GPU work.
3. **list 3: 4-12 ms** (steady 4-5, the fast block 5.2; 20-65 draws after the DATE snapshot, 3.5 MB loaded and stored). The rest of it is tail.
4. **VU pre-pass: 5-8 ms** (compute, 70-117k vertex invocations). It is already the cheaper path (about 30 ms saved at 50k).
5. **aura 3.8-5.8 ms, list 8 3.8-5.8 ms, present 2.6-3.6 ms (1612x720, 10.2 MB stored), reduction 2.6-3.0 ms, list 12 2.6-3.0 ms.** The present pass could draw at the scene's size if the output did not need its full 1612x720 pass, which is a picture change. Each of these is under about 3 ms of real saving.

Without the tail, the steady work at 57-76k is about 50-60 ms. No safe change on this list brings it under 40 ms. Removing the tail would turn about 11 per second into about 16-18 (1/55), not 25.

## Premises the code or the logs contradicted

- The brief's A hypothesis ("a pass's stamps include the time it waited behind the picture before"): no replay's first stamp is ever before the previous replay's last ("0 begun before the one before ended" in every block), and the GPU idle times are measured. The stalls are inside a picture's own stamps.
- "the GPU span is FLAT ... does not grow with triangles" and "crosses the 40 ms tick at about 52k": the same 72.4k triangles gave a 42 ms span in one block (v0.11.15 :1799) and 55-159 ms in another (:1402). Triangles alone do not set it.
- B, prev:7174 "386 of 767 in-between presents HELD": asks, not presents. Most are the race's asks right after a hand-over.
- B, "the GPU's slot fence 215": the race's artifact (see above).
- B, "CPU + GPU in series": the series is the closing game step plus the 2 pictures' reads. The GPU idle follows from it.
- The brief's pointer "window_host.c's step rule and pacing": the step rule is in window_present.c and pace_policy.c. window_host.c only feeds the GPU records (perf_drain, pace_step_est_gpu).
- DISPLAY.md's "the further pictures planned with two pictures in flight ... the slot ahead" (the idle ask's design, d14cae2e3, 2026-11-12): on Vulkan with the submit thread the slot ahead never reached the plan (rd_thread_slot_ahead_on read false on the game thread).

## Files

- Model: scratch/v01117/PERF/sim/pace_sim.c (both paths; `variant/` = the frame-level rule before it went into the repo), scripts/deck_blocks.py, scripts/mali_secs.py, scripts/mali_blocks.py (log tables, python -I), scripts/cc_check.py.
- Outputs: out/pace_rate_test.out (fixed), out/pace_rate_test_today.out (today's rule: 16 failures), out/table_today.txt, out/table_fixed.txt, out/atable.txt.

## Open items for the owner

1. The Mali tail: try 1 picture on the GPU at a time on this phone (ahead order off) as a plain default for the verdict-on driver, judged from the next log? This is your call; it is not built.
2. The present allowance at Frame rate 60 with a GPU of 25-30 ms per picture gives 30-35.8 per second where 36-40 are possible. This is the same quantizer pattern ("29 ms the new frames only").
3. The 2x preset with a GPU over about 2 frames per picture (≥ 65 ms) slows the game itself (18.9 frames per second at 90 ms in the model).
4. Frame rate Original one at a time (the fallback after a loss, as in v0.11.16's second start) quantizes in the model. The gate counts the job's present call after its GPU end as busy: NTSC G 20 C 12 gives 17.5 per second where 30 is possible. It is not fixed. It touches the swapchain-lock reasoning of issue 179, and that change would need its own review.
5. The brief's rate line with C alone (1000/C) needs the game step to overlap a picture's reads. That is a renderer ownership change and is not proposed here.

## Unverified

Everything here is model and log arithmetic. Nothing was built as a project or run on a device. The model's per-picture variance for the Deck was calibrated (5 % spikes), not measured. The fix's gain on the Deck (30 → about 44 per second at reads of 19 ms) is the model's figure. The race's real wake latency on each OS is assumed shorter than the game thread's path from the post to the next ask; the log's corrections say it usually was.
