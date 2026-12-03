> Working note kept as the source that docs and code comments cite. Paths starting `scratch/`,
> `ico-dumps/` or `ico-pc-wt/` name the maintainer's local work files, frame dumps and
> worktrees, which are not in the repository (dumps hold disc content; logs describe testers'
> devices). The numbers quoted from them here are the record.

# MEMCULL hand-back (v0.11.6): the record sized from need, the memory line, and the exact-cull measurement

Worktree ico-pc-wt/MEMCULL, branch wt/MEMCULL, base 2ce8b2bdc (int/v0116 with WIRE2).

**Nothing of the project was configured or built.** Checks run: hand-compiled pure tests under
asan/ubsan (listed below), syntax-only compiles, format, check_no_rom, check_docs, and read-only
lavapipe replays with the existing replay tool under the replay lock. Part B used a host-only tool
built from the int-linux-x64 build's existing objects plus one replaced source file in the design
folder (`scratch/v0116/design/cull/`); no product code was changed for it.

## Commits

- 745412e73 rd_early_plan.c/.h, rd_vu_rec_early.c/.h, rd_replay_vu.c, rd_dump.c, attempt_ledger.c/.h, stall_coincide.c/.h, sys_cell.h, window_stall.c/.h, window_lines.c, rd_early.cmake, rd_vu_env_ab.cmake, tests: the VU record made at start-up at the run's need, and the memory line that says how the process's memory is held
- 740b1c3de ANDROID_DIAGNOSTICS.md, RENDER.md, TESTING_PROGRAMS.md, TESTING_PROGRAMS_RENDER.md, RELEASE_NOTES_v0.11.6.md: the VU record sized from need, the memory line's swap and record figures and how to read a swing


## Merge regex

`^(rd_early_plan|rd_vu_rec_early_ab|rd_vu_rec_early_ab_compute|rd_vu_rec_early_ab_targets|rd_vu_rec_size_ab|rd_vu_rec_size_ab_mali|rd_vurecord_ab|rd_vurecord_ab_compute|rd_vu_flat0_ab.*|rd_vuprepass_selftest.*|rd_vuprepass_min_ab|rd_vustage_ab.*|attempt_ledger|stall_coincide|sys_cell|core_share|rd_state|rd_loss.*|docs_check)$`

- New tests: `rd_vu_rec_size_ab`, `rd_vu_rec_size_ab_mali` (port/render/rd_early.cmake, lavapipe, the
  new list `tools/vu_rec_size_dumps.txt`, LIST_STRICT).
- Changed expectations: `rd_early_plan` (new cases), `attempt_ledger` (the new row in seven
  classes and its texts), `stall_coincide` (VmSwap), `sys_cell` (16 values),
  `rd_vu_rec_early_ab*` (ENV_B gains `ICO_RD_EARLY_ROWS=1024` so it still compares against 1024
  rows; without it the run's need would make 512 and REQ_B would fail).
- Touched through hooks: everything that replays VU commands (rd_replay_vu.c: one note call per
  pre-pass, one count in recEnsure), the loss keep (rd_dump.c: one atomic store per copy and free).
- Asan twins, please: rd_early_plan, attempt_ledger, stall_coincide, sys_cell (tsan too:
  sys_cell's reader/writer test).
- `rd_vu_env_ab.cmake` gained an optional `FORBID_B`; its other users pass none, so unchanged.

## Part A

### 1. The VU record's size

**How the rows are chosen today** (rd_replay_vu.c):
- `vuPrepassRun` step 2 (:2834-2863) sums pass V's slots (a vertex 1, 2 under the velocity's
  second record, a sprite 2) and pass T's (a triangle 2, 3 under the tick cameras), stops adding
  commands where both would pass `RD_VU_REC_ROWS_MAX` = 1024 rows (the rest drawn the old way,
  logged once: today's overflow path, unchanged), and grows the record by powers of two from 16 at
  the start of the replay, before any draw: new buffers for every frame slot, the old ones
  destroyed deferred past the frames that read them (`recEnsure` :176-228). No wait.
- v0.11.4's start-up preparation (`rd_vu_rec_early.c`, `rd_early_plan.c`) made the record before
  play at the largest power of two within half the free memory above the floor. On the Mali at
  v0.11.5's start (1175 MB available, floor 641 MB) that was 1024 rows, 96 MB (evidence/179 L:233).

**The need, measured** (the existing replay tool's own `the record holds` lines and `--stats`
pre-pass counts, 57 dumps: every `ico-dumps` dump including maingate, phone, rc4,
v0115-opening, v0116-mali179, the build-host corpus dumps (boot, lightning, plain, puddle, queen,
ripple) and the evidence frames of the vustage list; script scratch/tmpdir/memcull/need.sh,
output need_orig.txt):
- Largest: `scratch/corpus/dumps/plain/rd-00300.rddump`, 84,649 vertices and 168,322
  triangle slots (84,161 triangles), no sprite: 83 + 165 = 248 rows (grown to 256).
- Mali dumps: stage 42 `slow-195541` 72,802 vertices, 145,192 slots = 214 rows; the others 143-190.
- Opening dumps: 128-256 rows. No dump in the set needs more than 256 rows at their own settings
  (no tick cameras, no velocity in any of them).
- v0.11.2's Mali log grew to 512 rows in stage 42 (v0113/evidence/179/zip/ico-pc.log:792), so live
  pictures there exceeded 256 rows at least once.

**What was built.** `rd_early_start_rows` (pure, rd_early_plan.c): the corpus's largest record in
the run's slot rule, rounded up to the power of two the record grows by, then doubled (one growth
step's margin, which also covers v0.11.2's live 512):
- Original frame rate, no velocity: 248 rows, 256, so **512**.
- Presents interpolated (Uncapped / Smooth: `rd_interpolation_active`): 83 + 247 = 330, so 1024.
- Velocity (FSR 3.1's record): 166 + 165 = 331, so 1024; both 413, so 1024.
The plan makes `min(the bound's largest, the need)` (`RdEarlyPlan.boundRows` keeps the bound's).
Growth on demand already exists at a picture's start with no wait, so nothing new is added there;
a picture past the start size grows the record exactly as every device whose bound allowed less
does today (the Adreno 710's 256 rows, any device under its floor). Overflow past 1024 is
unchanged. Test-only switch `ICO_RD_EARLY_ROWS=N`.

**Bytes saved, derived from the code** (`rd__vu_rec_row_bytes`: 48 KB a row a frame slot,
RHI_FRAMES_IN_FLIGHT 2, plus the targets' three textures, 48 KB a row, under the targets write):
| Device class | Before | After | Saved |
|---|---|---|---|
| Mali-G52 (compute record, Original frame rate, bound 1024 at start) | 1024 rows, 96 MB | 512 rows, 48 MB | **48 MB** |
| a phone or desktop at the Original frame rate, bound >= 1024, stores or compute | 96 MB | 48 MB | 48 MB |
| the same under the targets write | 144 MB | 72 MB | 72 MB |
| interpolated presents (the Pixel's Uncapped) or FSR 3.1 | 1024 rows | 1024 rows | 0 |
| bound under 512 (v0.11.3's Mali numbers 512, the Adreno 710 256) | the bound's | the same | 0 |
| under the floor at start (the Adreno 740 tablet: 1650-1716 against 1947 MB) | nothing made | nothing made | 0 |

The Mali's settings are Original frame rate (v112 log :16 "framerate original"; the v0.11.5 log's
`perf scene` shows 25 fps game rate); whether `rd_interpolation_active()` is false there at the
moment `window_pipe_early` runs is inferred from the settings, not seen in a log.

**Exactness.** The slots are placed from texel 0 whatever the size; only the plane stride
(rows x 1024) changes, and every reader takes it from the buffer's rows. Checked here with the
existing tool (it cannot force 512, so the bracket was used): the 8 dumps of
`tools/vu_rec_size_dumps.txt` under the Mali fakes and the compute record, record grown by the
frame (64-256 rows) against made at 1024 rows: **270 targets equal over 8 dumps at Original 4:3 1x
and Enhanced 16:9 2x**. The new `rd_vu_rec_size_ab(_mali)` compares 512 against 1024 directly and
needs the new build. `rd_vurecord_ab`, `rd_vurecord_ab_compute` and `rd_vu_flat0_ab` are in the
regex; not run here.

**Lines** (made up from the code, format exact):
- `rd: start-up: made before play in 21.3 ms: the VU pre-pass's record at 512 rows (524288 slots, 48 MB over the 2 frame slots; play grows it only past this), the mesh arena's first chunk was made already; 48 MB in all; the bound: at most half of the 534 MB above the free-memory floor (1175 MB available, floor 641 MB); the run's need 512 rows (the largest recorded scene's, doubled), the bound alone 1024 rows: the need's size made; the system: 1175 MB available of 3773 MB, floor 641 MB (the start-up set's floor)`
- `window: VU record memory: 512 rows held (48 MB over the frame slots; 512 rows made at start-up); a picture of the block needed at most 214 rows (248 in the run); 0 growths in play in the run; the upload rings 128 MB` (unit test, every block, every platform)
- Attempt ledger: `VU record sized from need on (made at the run's need, less than the memory bound allowed)`; block: `VU record sized from need on 0 growths in play`.

### 2. The swing (538-1067 MB resident, graphics steady at 335 MB)

**Not attributable from the v0.11.5 log.** The `window: memory:` line has only VmRSS; the device's
available memory stayed 538-726 MB while VmRSS moved by ~500 MB between blocks (L:559-1878).
An allocation of that size by the process would have taken MemAvailable down with it; it did not.

**What the code allocates** (read across port/data, port/render, port/platform, port/audio,
port/fmv; file:line in the Explore report kept in this session): the game data is read with
`fread` in 64 KB chunks and never mapped (only `vm_reserve.c` mmaps: the 40 MB EE arena, fiber
stacks); the largest host allocations are the 40 MB arena, the frame ring (3 frames of 7-13 MB,
grown to their high water and never shrunk: `RD_FRAME_RING` 3, rd_core.c), the interpolation's
output frame, the renderer's per-texture and per-mesh CPU copies (a stage's), the loss dump's frame
copies (at most 4 x 16 MiB, rd_dump.c:1398-1399; taken when a slot wait blocks >= 100 ms, which the
Mali logged 8 times before its limiter, L:498-1136, 8-13 MB each), the slow-scene block (~10-13 MB,
at most 3 a run), the driver's pipeline compilers (~70 MB a thread during a batch; on the Mali the
start-up set stopped at the low-memory signal, L:167, so the rest are made on first use), and a
texture pack's cache (up to RAM/8 = ~462 MB here) **which the reporter does not have** (L:291
"no texture pack"). None of the port's own paths moves hundreds of MB within a block.

**Inference (unverified):** the kernel moving the process's pages: anonymous pages to zram (VmRSS
falls, VmSwap rises, the memory still allocated) and file-backed pages (libmain.so, the Mali
driver's libraries) dropped and faulted back. That fits a resident size that swings while
MemAvailable stays flat under the floor.

**Built (no behaviour change):**
- The `memory in the block` line (DIAG2's) **could never print**: its 14 values went through a
  `SysCell` of `SYS_CELL_VALUES` 6 (`sys_cell_put` cuts n to 6, the reader asked for 14 and got 6, so
  `window_stall_memory_block` always returned false). `SYS_CELL_VALUES` is 16 now (every other cell
  uses at most 5). This is a premise the code contradicted: DIAG2's hand-back describes the line as
  done.
- The line gains `; swapped out a-b MB (VmSwap: still allocated)` (or `swapped out not read`) and
  `, the loss dump's frame copies N MB` (an atomic mirror of rd_dump.c's keep bytes,
  `rd_loss_keep_held_bytes`). `/proc/self/status` is read into 4 KB (was 1 KB; VmSwap sits after
  the Groups line, which can be long on Android).
- The VU record line above (rows held, need, growths, upload rings).
- Still not counted apart: the renderer's texture and mesh CPU copies, the frame ring, audio
  buffers, the driver's own CPU memory. The next Mali log's anonymous / file-backed / swapped-out
  split decides which way to look.

Cuts on a device under its floor: only item 1's 48 MB. I found nothing else held for no use whose
removal is exact and invisible: the upload ring already shrinks to half after 300 replays needing
under a quarter (`RD_RING_SHRINK_REPLAYS`, rd_upload.c rd__ensure_ring); the frame ring's 3 frames
are the interpolation's and the dumps'; the slow-scene block is held at most 10 s.

### 3. What the port does under the floor today, and proposals

Existing (each with its line):
- The start-up pipeline set stops at the system's low-memory signal and makes the rest on first use
  (L:167); on Qualcomm's own driver the background finisher is never started (issue 161).
- The background pipeline finisher waits 5 s whenever MemAvailable is under the floor
  (memory_floor.h); the skin check's background compiles wait likewise.
- The start-up preparation makes nothing under the floor or after the low-memory signal
  (rd_early_plan.c).
- The texture pack's cache is dropped on the system's low-memory event (texpack.c
  `texpack_low_memory`, window_host.c).
- The upload ring shrinks after 300 low-need replays (any device).

Proposed, not built (none changes a picture or a frame rate; each is diagnostics or memory only):
1. The loss keep (up to 64 MiB of frame copies) could skip its copies while the device is under its
   floor and say so. It changes only what a loss dump can contain. Not built: it weakens the loss
   dump on exactly the phone class that lost the device before; the owner should choose.
2. The record could shrink back to the run's need at a stage change after a growth in play (the
   same deferred destroy). Not built: no log shows a growth in play on a phone with the new start
   size yet; the `growths in play` count will.
3. The frame ring's frames (grown to their high water, never shrunk) could be trimmed to their
   last need at a stage change under the floor. Not built: 7-13 MB each, small against the swing;
   measure with the new line first.

## Part B: what an exact triangle cull would remove

Full write-up, method, the per-kind counts and the build brief: `docs/port/evidence/cull/CULLMEASURE.md`.
Tool and outputs: `scratch/v0116/design/cull/` (`build.sh`, `cull_region.c`, `run.sh`, `out/`).

List 0, triangles drawn today (after the culler's own skips), exact classes:

| dump | drawn | drop (game's own) | outside | same | exact in all | batches wholly outside | batches wholly exact |
|---|---|---|---|---|---|---|---|
| Mali stage 42 | 22169 | 15.2 % | 29.1 % | 44 | **44.5 %** | **9.1 %** | 27.9 % |
| Mali stage 43 | 24138 | 6.9 % | 20.4 % | 29 | 27.4 % | 8.6 % | 16.6 % |
| Mali stage 45 | 30742 | 33.8 % | 19.7 % | 73 | 53.7 % | 11.2 % | 51.0 % |
| Mali stage 3 | 24618 | 23.6 % | 26.8 % | 38 | 50.6 % | 9.7 % | 34.0 % |
| Pixel lamps v746 | 6757 | 0.2 % | 37.4 % | 0 | 37.6 % | 15.2 % | 15.5 % |
| Pixel dark v1545 | 18425 | 0 | 58.2 % | 18 | 58.3 % | 45.4 % | 45.4 % |
| Pixel sun v2278 | 10105 | 0.7 % | 81.1 % | 0 | 81.8 % | 63.7 % | 64.4 % |

Verdicts:
- **(a) order-preserving index compaction in the compute record: build**, behind its own
  self-test and off on the Mali-G52 class until a device log confirms it (new GPU work on a driver
  that lost the device). 44.5 % of stage 42's list 0 triangles, 27-54 % over the Mali dumps. It
  saves vertex (position) work only: these triangles already draw no pixel and never enter the tile
  lists. How much of list 0's 47-77 ms that is cannot be measured on the Mali.
- **(b) per-batch cull in rd_vis.c: do not build.** Its upper bound on the Mali is 8.6-11.2 % of
  list 0 (9.1 % in stage 42), a box test finds less, and it cannot see the game's own drops. Not
  worth the risk.

Validation of the host tool: its region lines are byte-identical to the stock tool's on stage 42;
every one of the 299 commands the culler skips over the seven dumps read 100 % outside or dropped
by the tool's own test (`CULL_CHECK=1`). The outside class is a host approximation (the bound
target's GS frame grown by 1 pixel); the build brief asks the shader to use the GPU's own clip
volume instead.

## Unverified (I could not build or run the product)

- Every run-time behaviour: the start size on any device, the new lines' numbers, VmSwap on the
  Mali's kernel, that `rd_interpolation_active()` is set by the time `window_pipe_early` runs (from
  reading window_host.c: `rd_init` with the settings at :2287 before `window_pipe_skin_check` at
  :2567), and that the Mali's live pictures stay under 512 rows (v0.11.2 grew to 512 there, never
  to 1024).
- `rd_vu_rec_size_ab(_mali)` and the CMake registration (modelled on `rd_vu_rec_early_ab`, same
  `_env` pattern) were not configured or run; the bracket check above used the existing tool.
- That a growth in play is harmless on the Mali-G52: v0.11.2 grew there without a loss and v0.11.3's
  losses came after growths; the v0.11.4 diagnosis did not name the growth as the cause (EARLY's
  hand-back: "one suspect among A/B"). With 512 rows and the measured need the Mali should not
  grow; if it does, the attempt ledger's count and the record's own line say so.
- The swing's cause (Part A item 2): an inference until a log carries the new fields.
- Mali's index-driven vertex shading running the varying part only for surviving triangles: Arm's
  published description of IDVS, not checked in this repo or on the device.

## Premises the code contradicted

- DIAG2's `memory in the block` line was described as done; it could never print (14 values
  through a 6-value cell). Fixed here.
- "Grow on demand at a picture boundary" did not need building: the record already grows only at
  a replay's start (`vuPrepassRun` step 2, before any draw), with a deferred destroy and no wait;
  the start-up preparation had only made growth rare by taking the largest size.
- "The record's high-water over the run is or can be counted": not counted before; now it is.
- The log's "52-77k triangles" in stage 42 is the draws' index counts over every GPU draw (scissor
  commands drawn twice as a fused pair); per command once the dump's list 0 holds 22-31k drawn
  triangles.

## Files outside the brief's list

- port/platform/sys_cell.h (the 6 to 16 fix the memory line needs) and its test.
- port/platform/stall_coincide.c/.h, window_stall.c/.h, window_lines.c (DIAG2's memory line, as the
  brief asks).
- port/render/test/rd_vu_env_ab.cmake (optional FORBID_B).
- port/render/tools/rd_replay_tool.c: untouched; rd_replay.c untouched; window_host.c untouched.

## Open items

- The compaction build (CULLMEASURE.md's brief).
- The three proposals of item 3, once the next Mali log shows the swing's parts.
