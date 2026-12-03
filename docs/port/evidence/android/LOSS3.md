> Working note kept as the source that docs and code comments cite. Paths starting `scratch/`,
> `ico-dumps/` or `ico-pc-wt/` name the maintainer's local work files, frame dumps and
> worktrees, which are not in the repository (dumps hold disc content; logs describe testers'
> devices). The numbers quoted from them here are the record.

# LOSS3: the Pixel 4 XL's three device losses (rc50, rc57, rc58)

Branch wt/LOSS3 (from wt/SET8 at 856fb678d), worktree ico-pc-wt/LOSS3, tree clean. Nothing configured, built or run (single-file syntax checks only). The worktree had no .venv, tools/toolchain or build-host/tmp; I made the symlinks (ignored by git).

Commits:
- a1c00833e rhi_device_table, vk_pipeline: pipeline compiles one at a time on the Pixel 4 XL (row adreno-640-qualcomm, Qualcomm's driver on device 0x06040001)
- 33f7afb9a rd_perf_rare, rd_perf, rd_pipeline: a stalled replay names the pipelines new to it in every list, with the list and how each was made
- bee42f889 RELEASE_NOTES_v0.11.17.md: one Fixed line, "an attempted fix"

Verdict: root cause NOT proven. Best-supported mechanism (inferred): on Qualcomm's driver 512.490 a pipeline object made while other pipeline creations run on other threads is occasionally bad, and the GPU hangs (no progress) at its first draws. Containment built: every pipeline creation on this phone runs alone (the existing COMPILER_SERIAL rule, issue 188's). Log line added that settles it at the next hang.

## 1. The three losses side by side

Sources: rc50 = $V/phone-runs/rc50-loss/loss/ico-pc.log + loss-*-system-log.txt (and LOSS50.md); rc57 = $V/phone-runs/rc57-first/at-failure/ico-pc.log (the lost run's OWN log, 343 lines; the brief's "rc57-effects/at-failure" does not exist, rc57-effects/ico-pc.log is the next start) + rc57-loss/system-log-previous.txt; rc58 = rc58-loss/ico-pc-previous.log (= rc58-effects/at-failure/ico-pc.log) + rc58-loss/system-log-previous.txt.

| | rc50 (2nd start) | rc57 (1st start after install) | rc58 (3rd start, frames bench) |
| --- | --- | --- | --- |
| first fault | 1.34 s into the log | about 1.2 s (the system log kept from the fault on) | 17.35 s |
| previous process ended | 0.7 s before | 1.7 s before (installPackageLI) | 10.3 s before |
| phase | VU pre-pass self-test | the same self-test (phase line says "start-up set 149 of 1009": written after the loss) | play, stage 1, the title right after "Skip the opening" (16.58 s) |
| hung submissions | replay 4, replay 5 (13 of 16 stamps unwritten, last written list 0's start) | replay 4, replay 5: identical | replays 331-334 = frames 160-164: list 0 done, first unwritten list 3's end (333: list 4's end); 334 pass by pass: last written the start of piece 10 of 18, list 3's SCENE pass (24 draws, first pipeline 1048661 crack_fill; the pass also holds lists 4-6) |
| what was new in it | pipelines 7, 8, 9, 10 (vu_prelit_vs, vu_lit_vs, vu_skin_vs, vu_particle_vs with vu_np_ps): replay 4 was their FIRST draw (replays 2-3 were gathering replays, which draw nothing: rd_vuprepass_selftest.c:720-727) | the same | the premultiplied lean entries' first draws: vu_np_pm_s at frame 158, pm_nd 159, pmfix_lod_nd / pmfix_lod_s / pmfix_s at frame 160 (the first hung replay), pmfix_nd 161 (lines 1043-1049; "frame N" there is g_rd.replayCounter, the skin check's "replay 500" = frame 160). The pm passes are additive VU passes: lists 4-6, inside the hung pass |
| how those were made | 14-key batch on 7 threads at once from the cache (16.9 ms), waited, GPU idle (rhi_wait_idle before) | the same (21.7 ms) | by the twins' queue: background batches on up to 4 workers (rd_pipeline.c twinBegin, rhi_create_pipelines_begin), beside the render thread's own first-use creations (lazy batch 3: 30 pipelines over 0.7 s, ending just before; lazy batch 4 during the stall) |
| start-up set / background compile in flight | none (the set starts after the self-tests) | none | none (set stopped for memory at 16 of 939: "not in the background") |
| memory free / floor | 886 / 929 MB | 1025 / 929 MB | 769 / 929 MB |
| pipeline cache | warm, 3241339 bytes, written by rc50's first start | warm (2290 KB) | warm (3311 KB), sealed |
| kernel lines (Adreno-GSL) | errno 71 at 13.134, 13.557; errno 35 x2 at 14.409 | errno 71 at 19.671, 20.093; errno 35 x2 at 20.949 | errno 71 at 00.954, 01.379, 01.836; errno 35 x2 at 02.257; then IOCTL_KGSL_TIMESTAMP_EVENT errno 22 and a syncobj create failure |

Kernel: every errno-71 line is followed by "panel.gpuSnapshotPath is not set. not generating user snapshot"; no line names a fault type or a command, and dmesg is closed to the app. The faults are 0.42 to 0.46 s apart on every loss: two of KGSL's 200 ms soft-fault polls (LOSS50's reading of adreno_dispatch.c), i.e. hangs where the GPU made no progress, not page faults reported at once (inferred from the spacing). In each loss every NEXT picture of the same kind hung again (2 or 3 in a row), then the context was invalidated.

Side finding (not fixed, not this package's): rc58's loss box (SDL_ShowSimpleMessageBox from the native thread) aborted the Java runtime ("No pending exception expected: java.lang.StackOverflowError: stack size 31MB", system log line 98), so that run's end was recorded as a crash (signal 6), not a quit.

## 2. Census of GPU hangs (every log under $V/phone-runs, 57 files)

"the run before's GPU driver lines" since rc54: rc54-effects, rc54-first, rc56-first, rc58-first, rc58-floor, rc58-effects' run: "no GPU fault ... recovered"; rc57-effects: rc57's loss (2 + 2, at 0.00, 0.42; refused at 1.28); rc58: rc58's loss (3 + 2 at 17.35, 17.78, 18.23; 18.66). No recovered fault without a loss since rc54.

Older hangs (clock restarts and unwritten stamps, all logs since rc36):
- rc42 (play-through, 2 recovered events): replays 21459-21460 and 36553, list 0, both during the bench's "without dual-source blending" rows; the stall lines name pipelines first used in that very replay (vu_native_skin_vs 0x1002xx "in 1 replay"). How they were made is not in the log. Memory 100 MB free at the first.
- rc47-floor (recovered): replay 2, the skin probe at start-up, whose 3 pipelines were just made by rhi_create_pipelines on 3 threads (rd_vu_skin_check.c probesMake); the probe read zeros ("in 469.6 ms").
- rc50, rc57, rc58: the losses above.
No other start or play-through shows a restart or an unwritten stamp.

Rate: before rc50 three hang events in about 25 logged starts, none lost; from rc50 three in about 13, all lost. The counts do not establish a change of rate; the kind predates rc50 (rc42, rc47). What rc50 added on the third loss's path: rd_vu_pm (70ce50596), whose entries are made by the twins' queue in play beside drawing, and rc58's hang began at the frame its pmfix entries were first drawn; LAMP6 (merged before rc51) begins the queue's next batch in the same step (more back-to-back worker batches).

## 3. Mechanisms, ranked

1. **A pipeline made beside other creations on other threads is occasionally bad on this driver; the GPU hangs at its first draws (inferred, best fit).** For: all six hang events came at the first draws of pipelines made just before; every one whose making the log names (rc50, rc57, rc58, rc47) was made on several threads at once; FIXCHK2 found this driver's batch-made objects drawing wrong pixels where objects of the same description made one at a time drew right; the hang persists while the object is reused (2-3 pictures in a row), which a transient would not. Against: thousands of worker-made pipelines draw right every start (an intermittent defect, as FIXCHK2's was); no hang with a pipeline known to be made alone has been logged, but few such first draws are logged at all. Our trigger: vk_pipeline.c's worker threads (rhi_create_pipelines up to 7, rhi_create_pipelines_begin for the twins' queue and the finisher, 4) running vkCreateGraphicsPipelines concurrently with each other and with the render thread's first-use creations.
2. **Fresh GPU memory read at the first draws after a buffer is made or grown (inferred, weak).** The VU record was made (16 rows) just before rc50/rc57's hung replays and grown 32 -> 64 rows just before rc58's. Against: rc58-floor grew it at the same frame and drew cleanly; rc50/rc57's hung replays are the references without the pre-pass (whether they read the record was not checked).
3. **Background start-up-set compiles while the picture draws: refuted for all three** (none in flight at any first fault).
4. **The previous process's teardown (LOSS50's lead): refuted** by rc58 (10.3 s after it, the tool already waiting for the pid).
5. **Memory pressure: not separating** (rc57 lost above the floor at 1025 MB; rc48-effects ran cleanly at 645 MB).
6. **One draw's content: refuted** (three different sites; the same frames draw cleanly in rc58-floor and every other start).

## 4. What changed

**(a) Containment, a1c00833e.** Device table row `adreno-640-qualcomm` (Vulkan, vendor 0x5143, device 0x06040001 under the full mask, Qualcomm's own driver by its id): `COMPILER_SERIAL` = yes, reason "Adreno 640 on Qualcomm's driver". It reuses issue 188's rule unchanged (vk_pipeline.c): one compile thread for every batch (the start-up set, the self-tests' gathered batches, the finisher, the twins' queue) and one lock around every vkCreateShaderModule / vkCreateGraphicsPipelines, so a first use on the drawing thread waits for a creation in flight; the window's pre-game pipeline limit becomes 60 s. Automatic, no setting, no [dev] key. Start lines:
- `rhi_vk: device table: Adreno (TM) 640 (device 5143:6040001; driver ID 8, version 512.490.0; Vulkan 1.1.128; Android): 13 of the table's 30 rows: ..., adreno, adreno-640-qualcomm, stock-qualcomm-android, tile-classes; overridden here: other-tiler`
- `rhi_vk: pipelines: one at a time (Adreno 640 on Qualcomm's driver: the device table's row: this driver's GPU hung at the first draws of pipelines made on several threads at once (inferred); every pipeline creation runs alone, the start-up batches and the background queue on one worker, a first use on the drawing thread waits for a creation in flight)` (the B-Series line keeps its old words)
- `ico_pc: the pipeline limit before the game starts: 60 s (Adreno 640 on Qualcomm's driver: its compiles run one at a time), ...`
- every batch line then says "on 1 thread".
Cost, from the logs' own compile times (sum of the per-pipeline times against the wall time; an upper bound, the times were taken under 7-way contention): warm start (rc58-first) the VU self-test batch of 14 at 0.00-0.01 s each, about +0.1 s; whole warm start at most about +4.5 s where the start-up set runs (it stops at the memory floor on most of this phone's starts); cold first start after a shader-set change (rc50-first) the self-test batch 14 x 0.41 s = 5.7 s against 1.7 s (+4.0 s), the whole cold start at most about +18 s. In play: the twins' queue drains on one worker (the lean and premultiplied entries arrive later after a cold start; warm they are cache hits). No picture changes, no GPU work changes, so the speed rows stay measurable.
Host tests: rhi_device_table (new testAdreno640Serial: the phone with driver id 8 and 0 -> on with the row and reason; Turnip, OpenGL, Adreno 740, a device 0x06050001, the id on Arm -> off; the B-Series row unchanged), rhi_device_table_equiv (0x06040001 added to the Qualcomm devices of the matrix; ref_compiler_serial gains the row's rule), rhi_device_table_docs (DEVICE_TABLE.md's generated block written by hand to the generator's format: please check this one first, I could not run --docs). Row counts 29 -> 30 in rhi_device_table_test.c, rhi_device_table.h and DEVICE_TABLE.md: another package adding a row will conflict on those counts.

**(b) The settling line, 33f7afb9a.** Every pipeline bind (rd__set_pipeline, after its turns: the object the GPU runs, every list and the pre-passes) is kept per replay with the list it was first bound in, and the run keeps each pipeline's first-bound replay (8192-slot table, 64 KB). After the existing list 0 stall line comes:
`rd: GPU clock: replay 331's pipelines new to it (every list): 2 of the 31 it bound in 296 binds first bound in it or the 2 replays before: pipeline 1048700 (vu_main_vs/vu_np_ps) first bound in replay 331, here first in list 5, 3 binds, made in the twins' queue's batch of 7 on 1 thread in 0.0 ms; ... (stall line 1 of the run)` (the origin words are FIXCHK2's rd__cdiag_origin_text, or "outside the pipeline cache (a unit's own object)"; shaders are the key's, "no key" where the bind has none). Cost: a hash insert per bind, CPU only. Host test: rd_perf_rare (testFirst, testNewText: rc58's shape word for word, none new, numbers without names, a short buffer). Docs: CRASH_LOGS.md "The hung replay's new pipelines", RHI.md "One compile at a time" paragraph.

## ctest regex

`^(rhi_device_table|rhi_device_table_docs|rhi_device_table_equiv|rhi_vk_serial|rhi_vk|rd_perf_rare|rd_perf|docs_check|test_paths_check|region_literals_check|rc_tools_binary|cmake_policy_check)$`

The five mandatory checks: I ran tools/check_docs.py (0 findings), tools/check_test_paths.py (0 problems), tools/check_region_literals.py (ok), tools/check_cmake_policy.py (0 problems), tools/check_no_rom.sh (ok); rc_tools_binary needs a build (not run). Syntax checks (int-linux-x64 compile_commands, -fsyntax-only -Werror): rhi_device_table.c, rhi_device_table_test.c, rhi_device_table_equiv_test.c, vk_pipeline.c, rd_pipeline.c (256611 bytes, cap 262144), rd_perf.c, rd_perf_rare.c, rd_perf_rare_test.c (gcc and clang-19). No new ctest, so no ci_costs line. No ico2 edit.

## Premises the logs or code contradicted

- LOSS50: "pipeline 7 had already run once in an earlier replay without a stall": the earlier replays were gathering replays that draw nothing; replay 4 was its first draw.
- Brief: "rc57 at the start-up set: pipeline 149 of 1009, 2.4 s in": that phase line was written after the loss; the hang was the VU pre-pass self-test's replay 4, the same replay as rc50's.
- Brief: "rc57-effects/at-failure": absent; the lost run's own log is rc57-first/at-failure/ico-pc.log.
- Brief: "background compiles on several threads while the render thread draws ... in flight at each fault": none was in flight at any of the three (start-up set); rc58's in-play worker creations were the twins' queue's.

## Unverified

Every test (not run). That the twins' queue made the pmfix entries rc58 first drew at frame 160 (the code path says so: rd_vu_pm keys go through rd__pipeline_twin; the log has no per-batch line). Whether rc42's hung pipelines were worker-made. Whether serial creation stops the hangs (only the next starts can say).

## What to run first on the phone, and what it must show

1. Install an rc with these commits; first start (cold or warm). The log must show the header with `13 of the table's 30 rows` naming `adreno-640-qualcomm`, the `pipelines: one at a time (Adreno 640 on Qualcomm's driver: ...)` line, the 60 s pre-game limit line, every "compiled ... batch" line "on 1 thread", and the self-test time ("the blend and VU pre-pass self-tests took N ms") within about 0.2 s of rc58-first's 3856 ms on a warm cache.
2. Then rc58's sequence (first, floor, effects frames bench, at least ten starts in all, with the tool's wait). Each next start must say `the run before's GPU driver lines: no GPU fault the kernel driver recovered and no submission it refused`. Any stall line must be followed by the new "pipelines new to it" line: if a hang comes with every new pipeline "alone" or "on 1 thread", mechanism 1 is refuted and the line names the pipelines to look at next; if no hang in ten starts, the row stands as containment until the owner rules.
