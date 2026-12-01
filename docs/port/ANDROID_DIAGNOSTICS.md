# Android diagnostics

What the Android build adds to the log so a stutter's cause can be read off one log (issue 123):
the kernel GPU driver's state sampled around each present that blocked, and the thermal state and
screen recording the app's Java side reports. The window's lines that use them are in
[DISPLAY.md](DISPLAY.md#the-stats-lines); the watchdog and the heartbeat are in
[PLATFORM.md](PLATFORM.md#diagnostics). Nothing here runs on other platforms.

| File | What it holds |
| --- | --- |
| `port/platform/gpu_sysfs.c`, `gpu_sysfs.h` | the kernel GPU driver's nodes, the pure part: the parser, the devfreq entry's name rule, the sample ring with the CPU cores' clocks, the block and around reductions, the lines (`gpu_sysfs_test`, every platform) |
| `port/platform/android/gpu_sysfs_android.c`, `gpu_sysfs_android.h` | the probe (KGSL, else the GPU's devfreq entry, else the candidates' paths; the cores' `scaling_cur_freq`), the sampler thread and the ring's lock |
| `port/platform/thread_stat.c`, `thread_stat.h` | a thread's time on a core and waiting for one from the kernel's `schedstat` (`thread_stat_test`; Linux and Android) |
| `port/platform/cpu_place.c`, `cpu_place.h` | the game thread's CPU time (`cpu_place_thread_cpu_ns`) and the threads line (`cpu_place_threads_format`; `cpu_place_test`) |
| `port/platform/thermal_text.c`, `thermal_text.h` | the thermal status names and the thermal and screen recording lines (`thermal_text_test`, every platform) |
| `port/platform/android/host_android.c` | `ico_host_thermal`, `ico_android_battery` (the battery where its sysfs files are not readable) and the two native methods the Java listeners call |
| `port/platform/window_stall.c`, `window_stall.h` | the window's side: the open line, the block lines, the around lines, the present stall lines |
| `port/platform/present_stall_block.c`, `present_stall_block.h` | the present stalls per 10 s block and per run (`present_stall_block_test`, every platform) |
| `port/render/rd_perf_clock.c`, `rd_perf_clock.h` | a replay's GPU clock against the CPU's and the `rd: GPU clock` line (`rd_perf_clock_test`, every platform; [Issue 123: what the GPU did during a stall](#issue-123-what-the-gpu-did-during-a-stall)) |
| `port/rhi/vk/vk_tsclock.c`, `vk_range.c` | the slot's clock (submit times, calibrated timestamps, the polled wait's trace) and the ranges robust access does not cover (`rhi_vk`) |
| `android/app/src/main/java/com/defnf/icopc/IcoActivity.java` | the thermal getters, the battery getter (`batteryState`) and the two listeners |
| `port/platform/attempt_ledger.c`, `attempt_ledger.h` | the attempt ledger's rows and lines, in `ico_thread` so the renderer and the window both count into it (`attempt_ledger_test`, every platform; [The attempt ledger](ANDROID_DIAGNOSTICS_LEDGERS.md#the-attempt-ledger)) |
| `port/platform/present_latency.c`, `present_latency.h` | the present's latency in a block (`present_latency_test`, every platform; [The present latency line](ANDROID_DIAGNOSTICS_LEDGERS.md#the-present-latency-line)) |
| `port/render/rd_perf_sub.h` | a replay's submissions as its record carries them (the per-stall line's, issue 123) |
| `port/platform/stall_coincide.c`, `stall_coincide.h` | what a stall coincided with: the pass medians, the rule, the classes, the parsers of `/proc/pressure/memory` and `/proc/self/status`, the lines (`stall_coincide_test`, every platform; [What a stall coincided with](ANDROID_DIAGNOSTICS_LEDGERS.md#what-a-stall-coincided-with)) |
| `port/platform/thermal_read.c`, `thermal_read.h`, `window_thermal.c` | the phone's heat and clocks: the NDK thermal API looked up at run time, the thermal zones, the CPU clusters' clocks (`thermal_read_test`, every platform but Windows; [The phone's heat and clocks](ANDROID_DIAGNOSTICS_LEDGERS.md#the-phones-heat-and-clocks)) |
| `port/render/rd_perf_where.c`, `rd_perf_where.h` | where the time went, one table a perf scene block (`rd_perf_where_test`, every platform; [Where the time went](ANDROID_DIAGNOSTICS_LEDGERS.md#where-the-time-went)) |
| `port/platform/stall_coincide.c` (the table), `power_read.c`, `vmstat_read.c` | the stalls against the pieces' shares and every stall's row; the battery's and `/proc/vmstat`'s parsers and lines (`stall_coincide_test`, `power_read_test`, `vmstat_read_test`, every platform; [Every stall in a table](ANDROID_DIAGNOSTICS_LEDGERS.md#every-stall-in-a-table-the-gpus-speed-the-battery-and-the-memory-events)) |
| `port/render/rd_perf_more.c`, `rd_perf_more.h` | the cost counters' block sums and the costs and compare lines (`rd_perf_more_test`, every platform; [The cost counters](ANDROID_DIAGNOSTICS_LEDGERS.md#the-cost-counters)) |
| `port/render/rd_perf_hooks.c`, `rd_perf_hooks.h` | the cost counters' increments: SCENE's pass breaks, the two-pass blend, the screen boxes by list, the triangles drawn again by a draw's later passes and the shadow volumes' triangles by list |

## The kernel GPU driver's sampler

On Android a small thread of its own (`ico-gpu-sysfs`) reads the kernel GPU driver's nodes every
250 ms (`GPU_SYSFS_PERIOD_MS`) under `/sys/class/kgsl/kgsl-3d0/` (the clock from `gpuclk`,
`clock_mhz` or the devfreq node's `cur_freq`, `gpu_busy_percentage`, `reset_count`,
`thermal_pwrlevel`, `temp`; on a phone without KGSL the GPU's devfreq entry and the candidates
below), and the CPU cores' clocks beside them, each read by open, read and close as `ico_diag_device_memory` reads
`/proc/meminfo`, into a ring of 64 samples on the monotonic clock the renderer's records use
(`port/platform/android/gpu_sysfs_android.c`, `port/platform/gpu_sysfs.h`). The window probes the
nodes once at its open (`window_stall_gpu_open`), writes which were readable (some devices' SELinux
policy denies apps these nodes: `not readable (EACCES)`), and starts the thread only when a sampled
node or a CPU clock is readable; it stops and joins it at its close (`window_stall_gpu_close`, also on an open that
fails after the probe) and starts it again at a later open. While the app is in the background (the
watchdog paused, `ico_diag_watchdog_paused`) the thread reads nothing. The window reads the ring on
its own thread under a lock held only for the copy. The lines are in
[DISPLAY.md](DISPLAY.md#the-stats-lines). Nothing is sampled elsewhere.

The reads are not on the watchdog's thread ([PLATFORM.md](PLATFORM.md#diagnostics)) on purpose: a
node that blocks (a KGSL or devfreq node behind a lock the driver holds through a fault's snapshot
and recovery, or a hung GPU, the moments the sampler is there to watch) would stop the GPU hang
limit and the Main-tick limit while it blocked, and a block over the watchdog's 5 s sleep gap would
then be taken as system sleep and subtracted from both. On its own thread such a block only delays
the samples; the window's lines then show the gap, and the window's close waits for the read
before it joins the thread.

### A phone without KGSL, and the CPU clocks

Issue 179's phone (Motorola G24 Power: MediaTek Helio G85, Mali-G52 MC2) logged only `window:
kernel GPU driver: /sys/class/kgsl/kgsl-3d0 not present`: KGSL is Qualcomm's. Without it the
probe takes the `/sys/class/devfreq` entry whose name says it is the GPU's
(`gpu_sysfs_devfreq_name_rank`: one holding `mali` first, else one holding `gpu` but not `bw` nor
`bus`, since Qualcomm's `gpubw` is the bus's bandwidth; any case; the lowest name on a tie) and
reads its `cur_freq` (Hz) and `load` every sample and its `max_freq` (Hz) once. On any phone
without KGSL it also tries three candidate paths: the Mali driver's
`/sys/class/misc/mali0/device/utilization` and MediaTek GED's
`/sys/kernel/ged/hal/gpu_utilization` (busy, their first number) and
`/sys/kernel/ged/hal/current_freqency` (the kernel's spelling; its last number read as kHz). The
clock comes from the first readable of `cur_freq` and GED's, busy from the first of `load`, the
Mali node and GED's. **None of these names or formats is verified on a device**: the open line
says for every node `readable`, `not readable (EACCES)` or `not present`, and quotes the first text
read of `load` and of the three paths, so the first log from such a phone says what it has:

```
window: kernel GPU driver: /sys/class/devfreq/13040000.mali: readable cur_freq, max_freq; not present load, /sys/class/misc/mali0/device/utilization, /sys/kernel/ged/hal/gpu_utilization, /sys/kernel/ged/hal/current_freqency; the fastest clock 950 MHz; CPU clocks of cores 0-7 sampled with it; sampled every 250 ms
window: kernel GPU driver: /sys/class/kgsl/kgsl-3d0 not present, no GPU entry in /sys/class/devfreq; not present /sys/class/misc/mali0/device/utilization, ...; CPU clocks of cores 0-7 sampled every 250 ms
```

The CPU cores' clocks (`/sys/devices/system/cpu/cpuN/cpufreq/scaling_cur_freq`, kHz, cores 0 to
15) are sampled with the GPU's nodes on every phone, KGSL's too, and the sampler runs for them
alone where no GPU node is readable (`CPU clocks not readable (EACCES)` once where cpu0's is
denied). The block line ends with them by speed class (the cores of one `cpuinfo_max_freq`, the
`window: cores:` line's classes): `; CPU clocks: cores 0-5 1000-1800 MHz (average 1500), cores 6-7
1600-2000 MHz (average 1900)`, and the around line with the core the game thread was on as the
blocked present's record popped: `; CPU core 6 (the game thread's): 2000 MHz before, 1600 MHz
during, 2000 MHz after`.

## Issue 179's lines: what each decides

These lines answer the questions issue 179's logs left open (a Mali phone's scenes at a few
pictures a second), with nothing for the player to switch on. Each line, how to read it, and the
question it decides:

- **The step's CPU time** (`window: game thread: step 38.4 ms (CPU 12.1 ms of it; closing a frame
  ...` in the 10 s block, `window: slow step 64.1 ms (CPU 9.8 ms of it) at vsync ...` on each slow
  step; `cpu_place_thread_cpu_ns`, the game thread's own clock read at the end of one pace and at
  the start of the next). A step far longer than its CPU time waited (for the render thread, a
  present, a core); one near it was busy computing. Decides whether a long step is the game's own
  work or a wait.
- **Ran and waited for a core** (the end of the 10 s game-thread line: `; ran / waited for a core:
  game 3.9 s / 0.4 s, render 2.1 s / 1.8 s, submit 0.0 s / 0.0 s`; the kernel's
  `/proc/self/task/<tid>/schedstat`, `thread_stat.h`; once `schedstat not readable (EACCES)` where
  the phone denies it). Over a 10 s block: a thread that waited for a core about as long as it ran
  was held off its cores by other threads, the scheduler's doing, and the two-core pin (the game
  and render threads kept to cores 6-7 on the Helio G85) is the question; a thread that ran little
  and waited little waited on something else (the GPU, a present, a lock). Decides the pin.
- **The threads and their cores** (`window: threads: 31; kept to cores 6-7: ico_pc (the game
  thread), ico-render; on 0-7: ico-submit, mali-cmar-backend, mali-utility-wo, mali-mem-purge,
  ico-gpu-sysfs and 24 more`; once after the game thread's pin, again at a 10 s block when the
  text changed; `cpu_place_threads_format` over `/proc/self/task/*/comm` and `status`'s
  `Cpus_allowed_list`). Says which threads share the kept cores (the driver's own threads among
  them or not), beside the ran/waited numbers.
- **The GPU's clock and load and the CPU clocks** (above). A GPU clock at its top with load near
  100 % through a scene is the GPU at its limit (the vertex work below decides what to cut); a
  clock well under `the fastest clock` with the long frames is the GPU's governor not raising it;
  the game thread's core's clock low during a stall is the CPU side throttled.
- **The GPU's work against the vertex invocations** (the 10 s `window: VU: ...` line gains `; GPU work
  51.8 ms a replay, 16.0 ms + 0.17 ms a thousand vertex invocations (R^2 0.81, 70 replays)`: the
  block's timed replays' GPU work, the span less the display wait and the present (the slow-scene
  rule's quantity), fitted by least squares to the invocations the VU line counts: the pre-pass's
  vertices with it on, 9 a triangle with it off; `window_scene_vu_fit`). It replaced the line of
  list 0 against the triangles: on a Mali the stamps trade work between the stretch before list 0
  and list 0 at a constant sum, so list 0 alone measures where a stamp landed (issue 179's log:
  `uploads` 7.9 and list 0 83.3, then 55.9 and 33.2). Read it as: each thousand invocations cost
  the second number of ms of GPU work, and the first number is the rest (pixels, passes). A high
  R^2 (0.7 and over) with a large slope says the vertex work sets the GPU's time; the same line
  with the pre-pass on (the invocation count then smaller) says what the pre-pass bought. The fit
  needs 3 timed replays whose largest count is at least twice the smallest above 0 (a replay with no VU work, a keep frame or a menu, does not count as the smallest); with fewer replays the mean alone (`(2 replays)`), and with a narrower spread (a cutscene: issue 179's `-64.0 ms + 2.42 ms (R^2 0.07)` was noise read as a cost) the mean and `; fit: not enough spread (x N..M thousand vertex invocations)`.
- **Before list 0** (the replays line's GPU part and the top passes on a tile-based GPU: `before
  list 0 2.1` where other devices print `uploads 2.1`; the passes CSV's `kind` stays `uploads`).
  The stretch up to the first scene list's stamp: the uploads and the GPU's work still in flight.
  On a Mali it moves against list 0 at a constant sum, so read the span and the GPU work line,
  not that figure.
- **The acquire line** (`window: acquire: the display's image was free at the present's submit in
  41 of 60 pictures`, once a 10 s block, Vulkan only; the acquire's fence, asked at the submit of
  the present's list). All or nearly all: the presentation engine returns the image before the
  picture needs it, so the wait on the display's image is not what holds the pictures (issue 179's
  Mali: a wait of 0.06 to 0.15 ms and the GPU idle 0.0 to 0.1 ms between pictures). A low share:
  the pictures wait for the display's image. Absent: not Vulkan, or every acquire was made ahead.
  The replays line's GPU part also says `VU pre-pass off` where the GPU line showed `0.00` for an
  off pre-pass.
- **The VU pre-pass's verdict** (start lines; [PIPELINES.md](PIPELINES.md#the-vertex-and-triangle-pre-passes)).
  A tile-based GPU takes the pre-pass as any other device, and the start-up self-test judges
  it. Read, in order: `rd: VU pre-pass: on: each mesh and grid vertex and triangle
  and each sprite evaluated once before the lists ...` (the device and the settings allow it; `off
  by the settings ...` or `off on this device (its colour targets hold 32 bytes ...)` say why not);
  then the self-test's `rd: VU pre-pass: on (self-test: ... byte for byte over 4 replays in both
  frame slots, ...) ... in <t> ms` or `rd: VU pre-pass: off (self-test: <reason>) ...`, the reason
  naming the first replay that differed, its frame slot, its first differing texel and the colour
  it drew against the one it should have (`the pictures differ: in replay 2 of 4 (frame slot 1),
  ...`: a record read stale or across two pictures differs from replay 2 on; replay 1 says the
  record is wrong within one picture), or `a pipeline could not be made (replay <k> of 4: ...)`;
  the summary line repeats it (`VU pre-pass on (self-test: ok; record stores)`). In play: `rd: VU pre-pass: the
  record holds N slots (R rows, K KB a frame slot)` each time the record grows (the scene's
  memory for it, twice: one a frame slot), the 10 s `window: VU: ...` line's `(pre-pass: each
  vertex once)` in place of `(pre-pass off: 9 a triangle)`, and the per-replay line's `VU pre-pass
  N vertices in N draws (F draws the old way)`: F above 0 in a scene says commands left the record
  (past its 1,024 rows, a missing pipeline, a state mismatch; each logged once as `rd: VU pre-pass:
  ...`). Decides whether the record path draws the Mali's scenes, and at what cost (the VU line's
  slope and the span against issue 179's log of 9 a triangle).
- **The record's write** ([PIPELINES.md](PIPELINES.md#the-vertex-and-triangle-pre-passes), the
  record's two writes). Issue 179's Mali log spent 34 ms of the boat's 130 in the pre-pass itself:
  three 16-byte render targets a point (48 bytes a pixel) and six texture-to-buffer copies a replay
  (`14 copies` in the per-replay line). Where the driver offers vertex stores, the pre-pass's
  vertex shaders store the record into its buffer themselves. Read, in order: the start line's end,
  `...; the record stored by the vertex shaders into the frame slot's record buffer: no render
  targets, no copies (...)`, or `the record drawn into 3 RGBA32_UINT render targets and copied ...
  (no vertex stores: the device has no vertexPipelineStoresAndAtomics ...)`, with the Vulkan
  backend's own `no vertexPipelineStoresAndAtomics: the VU record is not stored by the vertex
  shaders (...)` before it (the driver does not offer the feature: compute or the targets); the self-test's
  verdict ending `, record stores` (or a line `rd: VU pre-pass: the record stored by the vertex
  shaders failed the self-test (<reason, first texel>) ...` and the verdict ending `, record
  targets, the stores failed the self-test`: the driver stores wrong, the targets were judged
  instead); the summary's `VU pre-pass on (self-test: ok; record stores)`. In play: the per-replay
  line's `copies` 6 fewer a replay than with the targets (8 where that log's boat had 14); the GPU
  top passes' two `VU pre-pass record 1024xN ... ms` entries (pass V and pass T: their sum against
  that log's 7 to 13 ms each is what the stores bought); the 10 s `window: VU: ...` line, which
  ends `; record stores`, its fit's first number (the fixed cost: 21.5 ms in that log against 15.2
  without the triangle pass) and its slope. With `[dev] vu_prepass_min` set, the same line's `;
  pre-pass skipped N frames under M slots` says how many frames drew the old way for being small.
  Decides whether the stores are the faster write on the phone, and whether a floor for small
  frames is worth setting.
- **The record by compute dispatches** ([PIPELINES.md](PIPELINES.md#the-vertex-and-triangle-pre-passes),
  the record's three writes; [RHI.md](RHI.md#compute-dispatch-the-vu-record)). Issue 179's log
  of 2026-11-09 (stage 3 cutscene) showed the Mali-G52 MC2 (r32p1) without vertex stores (`no vertex
  stores: the device has no vertexPipelineStoresAndAtomics` on the start line): the record stayed
  in the targets, `VU pre-pass record 1024x103 ... 7.14 ms` in the top passes, 14.6 ms of 64 ms GPU
  a replay. There the record is now written by compute dispatches. The lines to read in the next
  Mali log, in order: the Vulkan backend's `compute record stores: offered (queue compute yes,
  vertex stores no)` (or `not offered: <why>`: the targets stay); the start line's end `...; the
  record stored by compute dispatches into the frame slot's record buffer: no render targets, no
  copies (no vertex stores: ...)`; `rd: VU pre-pass: the record holds N slots (... stored by
  compute dispatches)` as the record grows; the self-test's verdict ending `, record compute` (or
  `rd: VU pre-pass: the record stored by compute dispatches failed the self-test (<reason, first
  texel>) ...` and `, record targets, the compute failed the self-test`: the driver's compute builds
  store wrong, the targets were judged instead; a compute pipeline that could not be made is a
  `pipeline rd vu pre-pass (compute): ...` line from the backend with the driver's error); the
  summary's `VU pre-pass on (self-test: ok; record compute)`; the display line's `VU pre-pass on
  (record compute)`. In play: the per-replay counts' `copies` 6 fewer and `passes` 2 fewer a replay
  than with the targets, `dispatches` the pre-pass's draws (`rd_replay_tool --stats`: `..., N
  copies, D dispatches; ...`); the GPU top passes' two `VU pre-pass record 1024xN ... ms` entries
  (the two dispatch runs: their sum against the 14.6 ms of that log is what the compute write
  bought); the 10 s `window: VU: ...` line ending `; record compute`. A start that ends in the
  driver's compile of a compute build, or a crash or device loss in one, takes the restart's
  targets rung first ([PIPELINES.md](PIPELINES.md#the-record-stores-restart-rung)): `[dev]
  vu_record = "targets"` in `config.toml` after two such ends. Decides whether the compute
  write runs on the phone, draws right, and how much of the 64 ms it saves.
- **What holds a picture behind the one before** ([RHI.md](RHI.md#buffer-barriers-scopes)).
  Issue 179's log of 2026-11-10 (stage 3: list 0 about 20 ms against about 15 before the compute
  record, the pre-pass about 3 ms against 13) raised the question whether the record's dispatches
  waited for the picture before's pixels: its bracket's barrier, the mesh uploads' copies and every
  command list's opening barrier all named a fragment-side stage beside the copy or compute stage,
  and on a tile-based GPU such a barrier keeps a picture's uploads, record and vertex work from
  running beside the previous picture's fragment work. They name only the stages that can touch the
  buffer. The `GPU between replays` line's `0 begun before the one before ended` cannot answer
  it: every Vulkan stamp is bottom-of-pipe, so a replay's first stamp waits for the replay before on
  a driver that keeps the rule ([DISPLAY.md](DISPLAY.md)), and that 0 is what the line reads on any
  such driver. Read instead, in the next Mali log:
  - `rhi_vk: barriers: one holds every later vertex, compute and copy command (the next picture's
    too) behind the fragment work before it: SITE (first scope 0xS, second 0xD, ...); K of this
    kind at this site` and its twin `one holds every later copy (vertex and compute work only
    through a copy's own barrier)` (each site and kind's first 8 only), and in every 10 s block the
    `window: CPU walk ms ...` line's `barriers holding fragment work per replay: V before vertex or
    compute work, C before copies only (vertex/copy by site: ...)`. A site whose per-replay count
    stays above 0 in play is a barrier that still serialises the pictures: a texture upload over a
    sampled texture (`a render pass's or copy's own barrier`, first scope 0x80, second 0x1000) is
    expected where textures stream; `the barriers held back for the next command` with a first
    scope holding 0x80 (the fragment shader) or 0x400 (colour output) and a second holding 0x800
    (compute) or 0x8 (vertex shader) would be the record or a pass's vertex work held. No such
    lines in a play block say no barrier holds the next picture's vertex and compute work behind
    the picture before's pixels.
  - The texture uploads and the fog's table are recorded after the VU pre-pass since this
    version (`port/render/rd_upload_late.h`: a texture upload over a sampled texture waited for
    the picture before's fragment work, and every later copy with it, the mesh uploads the record
    reads among them); their time still counts as `uploads` (a stamp of its own between the
    pre-pass and list 0, `RD_PERF_TS_LATE`), so the figures read as before, but for a pass-timed
    replay's pieces, where the `VU pre-pass record` piece now holds them (a piece of their own
    would change every pass count). Whether the record now
    overlaps the picture before is a hypothesis this log decides.
  - The pre-pass's own GPU time (`VU pre-pass X` in the replays line, the `VU pre-pass record`
    entries of the top passes): both its stamps are bottom-of-pipe, the first written once the
    mesh uploads and the picture before are done, so a record that ran during the picture before's
    fragment work shows as a pre-pass near 0 and a GPU span a replay that is not longer. A pre-pass
    that stays near its cost in that log (2.99 ms in its stage 3 block) with no hold lines says the
    driver ran it after the picture before anyway (or writes its stamps late); with hold lines,
    the site they name.
  - The span a replay and the presented rate against that log's (stage 3 play: GPU 49.6 ms a
    replay) decide whether anything was gained.
  Decides whether the barriers were what held the record behind the picture before, and which
  barrier to look at next.
- **DATE without ending the scene's pass** ([RHI.md](RHI.md#local-read), the subpass read;
  [RENDER.md](RENDER.md), DATE through the stencil bit). Issue 179's Mali-G52 (Vulkan 1.1.177,
  `render passes legacy`, `local read no`) drew DATE through the R8 snapshot: `passes per replay
  20.0 (render passes 13, VU pre-pass 2, DATE snapshot 3, present 1)` in its stage 3 block, each
  snapshot a store and reload of SCENE's 912x512 colour and D32S8 depth; list 3 cost 9-12 ms in
  play and 25-33 ms in the cage. The `VkRenderPass` path can read the pass's own colour as an
  input attachment of its subpass; the device decides it at its start by its class and, where the
  class runs the probe, from a verdict its first-start probe keeps per device and driver
  ([RENDER.md](RENDER.md#the-subpass-reads-probe), [RHI.md](RHI.md#the-subpass-reads-probe)). This
  release only the Intel driver row's devices (Windows desktops) run the probe. On the Mali-G52 and
  on Qualcomm's own driver it is off by default (both lost the device before; it saves one pass a
  picture): the device line says `rhi_vk: render passes: the subpass read off by default (off on this
  driver this release: a new kind of GPU work at start-up on a driver that lost the device before;
  one pass a picture; device and driver ...)` and the attempt ledger `subpass read off by default
  (...)`, nothing of it is made, and DATE takes its R8 snapshot as before. A reporter who sets
  `subpass_read = true` under `[dev]` forces it (no probe; DATE's self-test still decides). Read, in a
  log where it runs:
  - The device line `rhi_vk: render passes: the subpass read: ... (no verdict for this device and
    driver yet: on for this start's probe ...; device and driver 13b5:...)` on the probe's start;
    `(kept by the probe of an earlier start (probe: the read X vs the snapshot Y ms, a plain pass Z
    vs W ms without the shape); ...)` after it; or `the subpass read off (...)` with why: `refused by
    the probe of an earlier start (...)`, `refused for good: the start that probed it ended before
    its verdict (...)` (a loss, a GPU hang, a crash or the app ended inside it: the read stays off
    on that driver), `no GPU timestamps ...` (the PowerVR B-Series), `[dev] subpass_read = off`.
  - On the probe's start, after the start-up set: `rd: DATE: stencil path (self-test: stencil ok 5,
    snapshot ok 5)` and `rd: subpass read: kept (probe: ...)` or `refused (probe: the read slower,
    ...)`, `refused (probe: a plain pass slower with the shape, ...)` (the shape cost an ordinary
    pass, the framebuffer compression a driver may drop), `refused (DATE's self-test on the read:
    stencil fail ...)` (the driver read the colour wrong: the samples are what to send on), with
    `rd: profile: DATE stencil off (probe)` for the rest of that start. The four times are the
    measurement to quote; the next start's device line repeats them.
  - The attempt ledger's `subpass read on (...)` at the start and `subpass read on N DATE set-ups in
    the pass` in each 10 s block (0 in a picture without shadow volumes); the `DATE snapshots` cost
    clause near 0 and `SCENE's pass ended mid-picture` fewer by the DATE breaks.
  - A device loss, GPU hang or end while the probe's start runs (from the renderer's start to the
    verdict) is the probe's: the next start logs `ico_pc: the previous run (version V) ended while
    the subpass read's probe was running: its end is not counted on the loss ladder, the robust step
    or the watchdog's mark ...`, takes no loss step (no robust start, no pre-pass off, no loss bisect;
    the desktop game starts again as a fresh start), and the device line says `refused for good`.
  - The issue's four dumps replayed on lavapipe at its setting (`rd_subpass_ab`): 1 DATE snapshot
    to 0 and one pass fewer a picture with volumes (the one DATE set-up already took the other two),
    every target byte for byte. The gain on the phone is not measured.
  - `rhi_vk: render pass: a local-read barrier in a pass without the subpass read ...` or `... the
    subpass read's class ... begun without its input attachment ...` should never print: either
    is a fault to report. `[dev] date_path = "snapshot"` in `config.toml` goes back to the
    snapshot (the probe then does not run: `rd: subpass read: not probed at this start`); `[dev]
    subpass_read = false` removes the shape.
  Decides whether the scene's pass now stays open through DATE on the phone, whether the driver
  draws it right, and what it saves.
- **Images in use** (the 10 s first line's `present mailbox (images: 10, in use 1)`;
  `RhiStats.swapAcquired`, Vulkan only). The swapchain's images and those the game holds
  (acquired, not yet presented) as the block ends; while the render thread is busy, the count at
  its last hand-over. It counts only the game's own: images the compositor holds after a present
  are not visible to an app, so a compositor holding images shows as the image wait (the replays
  line's `acquire`) with `in use` at 0 or 1, not here.
- **The display wait** (the replays line's GPU part `uploads 2.1, lists 0-10 55.2, 11-12
  1.0, display wait 38.4, present 2.0`, the per-replay counts' `submits 2.0`, the start line `rd:
  present: the present's pass is a list of its own, submitted after the scene's; only its submit
  waits for the display's image ...`; [RENDER.md](RENDER_PERF.md#the-presents-own-list)). The issue's last
  log, with a picture in one list, showed the GPU's wait for the window's image inside the first scene pass that wrote colour
  (uploads 38.8 to 84.5 ms, 52 to 59 % of every stage-42 picture, L658 and L707 of the evidence):
  the acquire's semaphore held the whole picture's one list. Now only the present's own list waits.
  How to read the next log: uploads back at 2 to 5 ms and list 0 at its own cost say the scene no
  longer waits; the wait itself shows as `display wait`, or, on a GPU whose timestamps run ahead of
  the wait as the Mali's did (its first stamp came before the wait), as a `present` far above the
  1.7 to 3.5 ms it took there. The span (`GPU N ms`) still holds it, and the picture rate then says
  whether the scene's work filled the wait: a GPU time a picture near the scene's own (stage 42:
  about 64 ms against 132) is the fix working; an unchanged span with the wait moved into the
  present says the presentation engine's hold was our own backlog, not the compositor's. Decides
  whether the image wait was the limit of the scenes.
- **The slow-scene file** (`window: slow scene: the block's GPU work 50.3 ms a replay (bound 40;
  display wait 3.1, present 2.0, span 55.4) in a scene layout: frame 4812 (its vertex work 682.1
  thousand against the block's mean 598.0 thousand) written to logs/slow-20261106-120000.zip (dump
  2 of 3 this run); attach it with the log`; `slow_scene_check`, `slow_scene_poll` and
  `slow_scene_write` in `window_host.c`, the rule in
  `window_scene.h` (`window_slow_scene_due`, `window_slow_scene_pick`)). A cutscene cannot be
  dumped by hand (no pause menu, F12 needs the keyboard), and the issue's cage scene (stage 40)
  spent 22 to 35 ms in list 3 for 103 to 132 draws with no frame to look at. At the end of a 10 s
  block the game arms a dump when a window is up, no movie is playing, the block's steps were
  mostly in a scene layout, at least 8 replays were timed, the mean GPU work a replay (the span
  less the display wait and less the present pass, so the wait for the screen's image does not
  trigger it even on a driver whose stamps run ahead of that wait and put it in the present
  figure, as the Mali's do) is over `[dev] slow_scene_dump_ms` (default 40, the Original rate's
  period; 0 is off) and the run is 30 s old. The first block over the bound arms the first dump;
  a later block arms another when its work is at least 1.5 times the work of the block of
  the last dump, or when it is the first block over the bound in a stage other than the last
  dump's block's (the line then reads `in a scene layout (the first slow block of stage 40): frame
  ...`; `window_slow_scene_new_stage`), up to three a run (the issue 179 run's cage, stage 40 at
  90.9 ms after the boat's 99.7 ms, was refused by the 1.5 times rule alone and so its list 3,
  36 % of its picture, was never dumped) (the issue's run wrote one dump, for the first block over 40 ms, a
  44.9 ms stage, and none of the 112 to 144 ms boat blocks after it). An armed dump waits for the
  first replay after the block whose CPU-side vertex work (the VU line's quantity: the pre-pass's
  vertices with it on, the triangles times 9 with it off) is at or above the block's mean of it a
  replay, and writes that replay's frame. The renderer notes a replay's counts as it ends it
  (`rd_perf_last_replay_work`) and the window looks at the note every vsync, while the frame is
  still the last closed or the one before (the two the renderer keeps); a GPU span cannot pick
  it, as a replay's timestamps come two or more replays later, after the ring has dropped its
  frame. A replay whose frame has left the ring by the next look is passed over for the next one
  (`window: slow scene: frame F had left the renderer's ring before it was looked at: ...`, the
  first 8 times and every 100th). While armed, the heaviest replay seen whose frame the renderer
  held is kept as a stand-in (a heavier one replaces it, and any held one does once its frame has
  left the ring; `port/platform/slow_arm.c`), so an arm still on at the next block's end (the
  next block lighter than the slow one, as after issue 179's first boat block) takes the stand-in
  when the ring still holds it: `window: slow scene: no replay after the slow block reached its
  mean vertex work (N looked at, the heaviest X thousand against the mean Y thousand): frame F
  (Z thousand), the heaviest seen that the renderer still holds, is taken at the block's end`, a
  dump counted as every other. Otherwise it is dropped there with its reason, the first 8 and
  every 100th: `window: slow scene: the armed dump is dropped at the block's end: no replay
  reached the slow block's mean vertex work (...) and none seen is still held (n dropped so far)`
  or `... no replay finished while it was armed (...)`; the rule runs again there. A frame that
  has left the ring cannot be taken (the renderer keeps the last three). The file is that one frame and a copy of the log,
  `logs/slow-<date>-<time>.zip`, pruned to the newest three, and the newest goes into a crash or
  hang report and the rc share menu's set. Written in releases. What to send: the log and the
  zips; replay one with `rd_replay_tool` as a loss dump (the frame is the zip's first
  `.rddump`). The line's work and span against the block's `GPU` line say whether the frame is
  the cost or the wait; the frame number matches the replays after it, and the line's vertex work
  against the block's mean says how heavy the picked replay was. When three files exist, the
  last is the heaviest block of the run (each needed 1.5 times the one before). Decides what the
  cage's list 3 draws are, and what the boat scene's 109 to 144 ms are.
- **The cull on a phone** (a tile-based profile defaults to `frustum`: the start line says `rd: cull: frustum (...; the profile's default: ...)`, the profile line ends `cull frustum (the profile: ...)`, and the 10 s cull line ends `(profile default)` instead of `([dev] cull)` with no `; occlusion:` part; `[dev] cull = full` turns the test on). **gpu_robust in the log:** `ico_pc: [dev] keys kept from an earlier start: gpu_robust = true` followed (after the config line) by `ico_pc: robust access turned off ([dev] gpu_robust = true in <config.toml> had no gpu_robust_by mark: ...)` says the key had no mark (left by a game that wrote none, or set by hand) and was removed at that start, robust access off from it (the device line then says `robust access off (the default; ...)`; the line is said once, as the key is gone after it); with the mark (`gpu_robust_by = "losses; <version>; <clean starts>; <run or ->"`) the game's own lines `robust access on (set by the game ...): N clean starts of 3` and `robust access turned off ...` say where it is.
- **The occlusion test's cost** (the 10 s line's cull part, `; cull: N of M scene draws skipped a
  replay (F frustum, O occluded), T ms (occlusion H) ([dev] cull)`, now followed by `; occlusion:
  collect C ms (settle S, alpha A, vertices V ms for Nv vertices, Nt triangles kept of Na; cache Hc
  of Dc draws), raster R ms (Nc cells), test X ms (Nd draws tested); occluders used U, refused:
  state/chain/target/bound/program/alpha/small/no-tri a/b/c/d/e/f/g/h; past the budget B`, each
  figure the mean a replay; [RENDER.md](RENDER_PERF.md#culling)). The issue's log showed 14.4 to 16.1
  ms of cull a picture on the render thread, 12.8 to 14.7 of it the occlusion test, for 0 draws
  occluded in its scene blocks (L596, L634, L678 and L727 of the evidence log); the code says the
  cost was the collect's vertex pass (every vertex of every candidate occluder projected in full
  before nearly all its triangles were dropped as too small). The collect now leaves those
  triangles before projecting them, and keeps a draw's triangles from one picture to the next while
  nothing it reads changed, with the same occluders and verdicts (`rd_cull_ab`,
  `rd_vis_hiz_corpus`). How to read the next log: `C` against `R` and `X` says which part of `H` is
  left; `V` most of `C` with `Nv` large against `Na` says the screen boxes left little (the vertex
  pass across threads is the next step); `S` large says the texture decodes were behind, not the
  test (it is in `T`, not in `H`); `Hc` near `Dc` on a still scene says the cache holds. Decides
  whether the occlusion test still costs the render thread a share of the 40 ms Original cap in
  the scenes.
- **The occlusion test measured in play** (issue 230, any device whose default is `full`; the rule
  is [RENDER_PERF.md](RENDER_PERF.md#culling)'s). The 10 s cull part goes on with the rule's state
  at the block's end: `; occlusion test: on in stage S (last measured C ms against V ms saved; K of
  2 costly windows in a row)`, `; occlusion test: left out in stage S (last measured ...; measured
  again after N more windows of play)` or `; occlusion test: measured again in stage S (left out;
  ...)`. A decision that changes is its own line: `rd: cull: the occlusion test left out in stage S:
  it cost more than 10 times what it saved in 2 windows of play in a row; in the last it took C ms
  of the render thread a picture and hid H draws, worth about V ms (G ms a draw of the GPU's list 0
  and pre-pass, W of the render thread's walk); kept for the run, measured again after 18 windows of
  play in this stage`, `rd: cull: the occlusion test back on in stage S: measured again it took ...:
  within 5 times what it saves`, `rd: cull: the occlusion test back on: stage T is another stage
  (stage S keeps its verdict, left out, for the run), measured again`. Each stage keeps its verdict
  for the run: back in a stage it was left out in, `rd: cull: the occlusion test left out in stage S
  again, the verdict kept from earlier in the run: when it was made it took C ms ...; measured again
  after N more windows of play` gives the numbers the verdict was made from, and the 10 s state
  shows `; kept for the run: left out in K other stages`. A change of the scene's resolution, the
  preset, the anti-aliasing or the scene's size, a renderer made again, a lost device or a GPU
  reset, and a loaded save state forget them all: `rd: cull: the occlusion test's verdicts forgotten
  (the preset changed): it was left out in N stages; every stage measured again from the next
  window`. A stage number of 128 or more is decided as before the table (`measured again in another
  stage or after 18 windows of play`; `back on: stage T is another stage (it was left out in stage
  S)`; a window that went over another stage and back, `rd: cull: the occlusion test back on: the
  window went over another stage and back to stage S (it was left out there), measured again`) (the
  summary line, written as the window opens, says nothing of it). How to read
  it: in a block whose state is `left out`, `(occlusion H)` is 0.00 and `O occluded` 0, and the
  render thread's CPU a picture on the window's replays line is lower by about the `C` of the
  blocks before; `G` and `W` are this device's own price of a list-0 draw. A stage that should keep
  it (many draws hidden behind walls) shows `on` with `V` near `C`. Decides whether the test's cost
  or the draws it hides were what bound a slow block.

### The barrier scopes and the submission wait (issues 179 and 211)

A Mali-G52 MC2 (Arm's driver) and an Adreno 710 (Qualcomm's driver) lost the graphics device at the
first pictures of the first 3D scene, three starts in a row each, on the release that narrowed the
buffer barriers and brought the polled submission wait. The Mali ran the release before there
without a loss (its log); there is no log of the Adreno 710 on the release before. Every tile-based
phone GPU (every Android GPU, iOS through MoltenVK: [DEVICE_TABLE.md](DEVICE_TABLE.md)) now runs the wide barrier scopes, the texture
uploads before the VU pre-pass and the single submission wait (RHI.md "Barrier scopes and the
submission wait"), but for Imagination's GPUs on Android, which run the narrow scopes and the
uploads after the pre-pass with the single wait (the device table's `NARROW_SCOPES`, row
`powervr-android`; the wide scopes again on a start after a lost one; whether the record then runs
beside the picture before's fragment work is the `window: VU pre-pass: the record of K of M
replays ended before the one before ended` line, [RENDER_PERF.md](RENDER_PERF.md#the-split-lines));
Macs and desktops keep the narrow scopes and the polled wait. The start of a log says which ran
and why, one line each:

    rhi_vk: barriers: wide (a tile-based phone GPU, Arm, vendor 0x13B5): every buffer barrier waits for ...
    rhi_vk: submission wait: single (a tile-based phone GPU, Arm, vendor 0x13B5): one wait without a time limit for a frame slot, ...
    rhi_vk: timestamps: ...; calibrated with the CPU's clock: off (the single submission wait: single (tile-based phone)) ...

and the summary's profile words end `, barriers wide (tile-based phone), submission wait single
(tile-based phone)`. The other changes of that release to a phone's GPU work in that scene run as
before it too: the VU record's store passes begin without an attachment (the throwaway targets only
on the Intel driver row or with the subpass read on: `rd: VU pre-pass: the store passes begin without
an attachment ...`), and the skin check issues no ring stamp, no stamp clear value and none of its
own compiles after a memory stop (`... not compiled in the background (<why>; a tile-based phone GPU:
none, ...)`). What still differs on a phone, all CPU work: the range checks, the hold notes and
pass crumbs, the timestamp bookkeeping, the SPIR-V scan, the skin check's copy search, and the loss
keep's gate (one progress read a frame; a copy only after a slot wait blocked 100 ms or more). How
to read the next log:

- Both lines `wide` / `single` and no loss: one of the two changes (or the store passes' targets,
  or the skin check's stamps on the Adreno) was the cause, or set off the driver's fault. Nothing
  tells them apart by a setting (there is none); nothing to ask for.
- Both lines present and the device still lost: none of them was; the loss dump's lines (below)
  and the stall lines (issue 123's sections) are the evidence then, and the next start draws
  without the VU pre-pass (the ladder below).
- `narrow (not a tile-based phone GPU)` or `polled (...)` on a phone: the GPU was not taken for a
  phone's (the reason's words say why); `(ICO_VK_FAKE_SCOPES=..., a test)` only ever in a test.
- With the single wait the stall diagnostics measure less: a stalled replay's `rd: GPU clock`
  line has no trace (which of its stamps were written while the CPU waited, the longest stretch
  with nothing new, its first list's second run), and its start is placed from its wait's end,
  not on the CPU's clock. Its counter restarts, unwritten stamps and the wait's own time are kept,
  and a wait of 100 ms or more gets the line without a trace, with the time from the replay's last
  submit to the wait's return: `waited 340.0 ms for it from 38.0 ms after its last submit (no
  trace: the single submission wait reads nothing of its work while it runs); its work done about
  378.0 ms after its last submit (the wait's end)` (`rd_perf_clock.c`; the CPU's clock read around
  the wait the backend makes anyway, nothing of the slot read while it runs).

The loss ladder, never written to the settings. On a phone a start after one lost start draws with
every attempt off (the index compaction, the zero-area cull, the discard-free twins, the fast pixel
build, the one-pass blend, the rate card: each reads `ICO_LOSS_ROW` itself) and keeps the VU
pre-pass; a start after two or more lost starts in a row (`RHI_TILE_PREPASS_ROW`: the start with
every attempt off lost the device too) draws without the VU pre-pass as well (the scopes and the
wait are already the wide and single ones; the Adreno 740's device-table row does the same; OpenGL
ES changes nothing):

    ico_pc: loss ladder: 1 start in a row lost the graphics device before this one: on Vulkan every attempt is off this start, the VU pre-pass kept (a tile-based phone GPU; ...); nothing is written to the settings
    rhi_vk: VU pre-pass: kept on a tile-based phone GPU after a lost start (Arm, vendor 0x13B5; the loss ladder takes every other attempt off this start and the pre-pass only after 2 starts in a row lost the device; nothing written to the settings)
    ico_pc: loss ladder: 2 starts in a row lost the graphics device before this one: on Vulkan every attempt is off this start, the VU pre-pass too (a tile-based phone GPU; ...); nothing is written to the settings
    rhi_vk: VU pre-pass: off for this start on a tile-based phone GPU (Qualcomm, vendor 0x5143; 2 starts in a row lost the graphics device; nothing written to the settings): ...
    rd: VU pre-pass: off by the loss ladder (a tile-based phone GPU; 2 starts in a row lost the graphics device: this start only; [dev] vu_prepass = true draws with it anyway): ...

A loss inside another attempt's start-up test (the index compaction on, the device lost in the
discard-free twins' self-test) therefore leaves the next start with the pre-pass, which is worth
about 11-14 ms a picture in issue 179's phone's first room.

On a desktop's Vulkan the rungs are the wide scopes after one lost start and the single wait too
after two (`... on Vulkan this start runs the wide barrier scopes and the single submission wait
...; Direct3D and OpenGL change nothing`). The row is the lost starts in a row, in its own slot of the
activity file's `-ends.txt` (`loss_row <n>`): until this fix a `gpu_robust = true` in the settings (by
hand, or written by the game after two lost starts) set it back to 0 every start, and the start that
wrote it did too, so both reports said `starts in a row that lost the graphics device: 1` start after
start. The row now counts on (`ico_pc: the previous start lost the graphics device (2 in a row);
nothing is written to <path>: robust access is as the settings say ([dev] gpu_robust)`); a start
that ran robust without a loss ends it while the robust step's own count goes on (`... lost the
graphics device: 1 (2 counted for robust access)`). A desktop's restarts after a loss count in it too
(`loss_chain <n>`, `... before this one (this game's restarts after a loss): ...`). The start-up
loss bisect replays the lost frame under the row the lost start ran; on a phone it skips its
overlap step (a loss it reproduced could end the start).

Issue 211's logs (the Adreno 710, two runs) against what the narrowing release changed on
Qualcomm's path: in each run three replays in a row stalled 270-400 ms with "9 of 66 written (the
last: the start of piece 4 of 39, list 0)" (the scene's first list, right after the VU pre-pass's
record), each with a timestamp counter restart and the kernel's reset count moving during the
third (`resets 645705` to `645706`); the skin check's readbacks of those replays came back
unwritten ("the GPU did not run them"), and the next submission, an unnumbered one after the last
numbered replay finished (`the GPU reached 447; no wait failed`), failed with `VkResult -4`, then
the photo's capture failed the same way. A failed `vkQueueSubmit` with `VK_ERROR_DEVICE_LOST` is the
device's, not the submission's (every later call may fail; the second failure here shows it), so
the backend cannot tell a capture's lost submission from the picture's and keep running; the
skin-check capture and the frame dump it asks for are CPU work on the frame record, and the photo
a readback after the loss had already happened. The stalls themselves are issue 123's shape (the
Adreno 740 showed them without a loss, with the VU pre-pass off by its device row; the 710 has no
row and draws through the pre-pass, so after two lost starts in a row the ladder turns it off). Whether the
changes above keep the 710 from losing the device is what its next log says by the lines above.

### The first 3D scene's allocations made at start-up (issues 179 and 211)

Both losses (issues 179 and 211) came in the first pictures after the VU pre-pass's record grew in play (issue
179: 16 to 256 rows at `report/ico-pc.log:378`; issue 211: 16 to 128 to 256 rows at
`report/ico-pc.log:530` and `:535`), each growth a new buffer for every frame slot, beside the mesh
arena's first 32 MB chunk (the third of `3 allocations, 3 buffers` in the slow-replay line of the
first 3D picture). Not proven as the cause; the start-up loss bisect, which makes the record at its
full size at once, never lost the device. Both are made before the game runs, after the start-up
set, in one line:
`rd: start-up: made before play in T ms: the VU pre-pass's record at R rows (S slots, M MB over
the 2 frame slots; ...), the mesh arena's first chunk (32 MB); N MB in all; the bound: at most half
of the A MB above the free-memory floor (V MB available, floor F MB); the system: ...`. The record's
own line then ends `; made at start-up, before play)`, and a later growth in play
`; grown in play past the R rows made at start-up)`. With the numbers of the two reports: the Mali
(815 MB available, floor 641 MB) gets 512 rows and the chunk (80 MB), the Adreno 710 (968 MB,
floor 908 MB) 256 rows (24 MB, what its first scene grew to) and no chunk. Under the floor or
after the system's low-memory signal nothing is made (`kept at 16 rows (...)`, the bound's words
say which) and play grows the record as before. What to read: no `the record holds` line between
the first 3D picture and a loss means the growth was not there; a loss in the same place with it
gone rules the growth out.

What else play makes is named from the start of play on (`rd: made in play outside the key cache
in replay R (WHERE): pipeline "NAME" (...)` and `... buffer "NAME" of S KB (...)`, the first of
each name, then its first 8 and every 100th; the run's end line counts every name;
[RENDER_POST.md](RENDER_POST.md#start-up)): the pipelines a slow replay counts with no
`made on first use` line beside it (issue 179's 5 at replay 1, issue 211's 3 at replay 47) and
the buffers of the first 3D pictures (`rd ring` is the upload ring growing; the VU record's and the
mesh arena's carry their own names). Whatever a phone's next log names there is what the start-up
could make before play.

### The performance lines (issues 179, 211 and 123)

The tile-based phones run the wide barrier scopes and the single wait again, so their next log is
the measurement the next speed work is chosen from. Five lines in each 10 s block (and the run's
profile) say where a picture's time goes, which side holds the rate back, and rank the candidate
savings from the block's own numbers, keyed by scene so one log covers the menus, play, the boat
and the cage apart (`port/render/rd_perf_rank.c`, `port/platform/window_perf_rank.c`). Nothing is
asked of the GPU for them: no query, timestamp, barrier or read beyond the timestamps every
picture writes and the replays already timed pass by pass (one every 250 ms), read where they were
read before; the attachment bytes are counted on the CPU from each pass's description
(`port/rhi/rhi_traffic.c`, at `rhi_cmd_begin_render_pass` and the texture copies, a lock and a
hash lookup a pass). The scene is the block's dominant layout with the stage number and the game's
name of the stage on every kind once a stage is loaded (`stage 4 play (st04a (...))`, `stage 4
scene (...)`, `stage 1 other (...)`: the logo's, the attract's and a cutscene's other layouts are told apart by
their stage; `title` before any stage), the vibration choice, the memory card's file list,
the Continue screen's file list, the load and the save's confirmation each with a word of its own
(`vibration setting`, `memory card files`, `Continue files`, `loading`, `save done`; `window_scene_key`,
`port/platform/window_scene.c`), `(keep frames)` when most of its pictures were keep frames. The
figures below are the unit test's made-up block of stage 3 play's shape (`rd_perf_rank_test`), not
a phone's.

- `window: perf scene: stage 3 play, 168 pictures (0 keep frames): 16.8 of 25.0 fps (the game 25.0
  of 25.0), GPU-bound; the GPU's work 59.0 ms a picture of the 59.5 ms between presents (99 %); the
  render thread's own CPU 13.3 ms (walk 9.2, submit 1.7, uploads 2.0, binds 0.4, interpolation
  0.0), its waits for the GPU 27.5 ms, its present calls 25.8 ms; the game step's CPU 2.9 ms of its
  40.0 ms tick; a picture's work done 61.0 ms after its last submit (longest 61.0), the slot wait
  blocked 168 times (27.0 ms on average, longest 27.0); passes asked a picture: 20.0 passes, colour
  8.0 MB loaded 9.0 MB stored, depth and stencil 4.0 MB loaded 2.0 MB stored, 3.0 MB cleared, 6.00
  Mpx of area, copies 1.0 MB (each copy once: as many read as written; uncompressed; 1.0 passes with an attachment of no known format, at 4
  bytes a texel); 360 draws, 329 pipeline and 458 bind group binds, 46k vertex invocations, 1826 KB
  uploaded (1.0 textures), 3.0 DATE snapshots; GPU a picture: span 60.0 ms, ...; the pictures' GPU
  work median 59.5 ms, worst 63 ms`. Decides the limiting side, from the block alone: below 95 %
  of the target rate (Frame rate Original: the game's 25 or 30; with interpolation the display's
  refresh) or the game under its own rate, the GPU when its work (the span less the display wait)
  fills 80 % of the time between presents; else the render thread when its own CPU (interpolation,
  uploads, walk, binds, and the submit only where the render thread submitted itself: not its
  waits) does; else the game thread when its step's CPU
  fills 80 % of its tick; else `bound by waits elsewhere` (the present calls, the slot waits).
  With the submit thread on (`RdPerfRecord.presentThread`), its submit and present calls are
  named apart and are not the render thread's CPU: `the render thread's own CPU 42.4 ms (walk 40.0,
  uploads 2.0, binds 0.4, interpolation 0.0), its waits for the GPU 27.5 ms; the submit thread's
  submit 1.7 ms and present calls 25.8 ms (100 of the 100 pictures)`. The replays line `window: N replays: CPU ...` sums
  every phase of a replay whichever thread ran it; with the submit thread on it says so after the
  fence waits: `(fence waits 15.95; the CPU adds the submit thread's submit and present in 277 of
  277 replays)`.
  `a picture's work done N ms after its last submit` is the single wait's own return against the
  picture's last submit: the GPU's latency for a picture where the wait blocked (an upper bound
  where the work had finished first). The bytes are what the passes ASK for (LOAD loads, STORE
  stores, at the format's bytes a texel times the samples over the render area): Arm's AFBC or
  Qualcomm's UBWC move fewer, and a store nothing reads may be dropped by the driver, so they are
  the ceiling of the tile-memory traffic and the counters a saving scales with.
- `rd_replay_tool --stats` prints one picture's figures of the same kind for a dump A/B: `<dump>:
  stats: traffic: colour 50.70 MB loaded 120.50 MB stored, depth and stencil 12.50/24.70 MB
  loaded/stored, 70.30 MB cleared, 9.90 MB copied (each copy counted once: as many MB read as
  written), 36 passes (1 with an attachment of no known format, at 4 bytes a texel)` (the example's
  figures are made up to the shape of a Pixel stage 4 picture).
- `window: perf classes a picture (12 timed replays): list 3 22.40 ms: 1.0 passes, 61 draws, 61
  binds, colour 1.8/3.6 MB, depth 1.8/0.0 MB loaded/stored, 0.0 MB cleared, 0.47 Mpx; list 0 20.10
  ms: ...; DATE snapshots 3.60 ms: 3.0 passes, ... (6 of 9 classes; all 59.90 ms)`: the timed
  pieces by class (a list, an effect, the shadow count, the DATE snapshots, the copies, the
  pre-pass, the uploads, the present), each with what its time scales with. Two blocks of the same
  scene that differ in a counter (another camera, another room) are a free A/B: ms over the
  counter's change. On a tile-based GPU a pass's stamps can carry the earlier passes' tile work
  (the top passes line says so): read a class against its own counters, the scene line for the
  picture.
- `window: perf rates (this device, from the block's own pictures): the DATE snapshots and passes
  with no draw 0.10 ms a pass + 0.40 ms a MB loaded or stored (R^2 1.00, 36 pieces); copies 0.25
  ms a MB (24.0 MB in 6.0 ms); the GPU's work 36.0 ms + 0.500 ms a thousand vertex invocations
  (R^2 1.00, 168 pictures without keep frames, 40.0k to 52.0k invocations; not used for an
  estimate); the estimates use the byte-bound passes' fit (0.40 ms a MB); the copies' rate is never
  used for attachment traffic`: this device's constants with no extra work: a least-squares fit
  over the pieces whose time is their bytes (the DATE snapshots, the passes with no draw: a fixed
  cost a pass and a cost a MB moved), the copies' and snapshots' ms a MB, and the vertex fit (the
  GPU's work against the vertex invocations, keep frames left out, with the invocations' range).
  The estimates take this block's fit's ms a MB where it holds (8 pieces, a spread in their bytes,
  R^2 0.3 or over), else the last fit that held earlier in the run (`the estimates use the rate of
  an earlier block of this run (0.10 ms a MB)`), else none (`the estimates use no rate (no fit in
  this block or an earlier one of the run: the traffic estimates left out)`: the MB are still in
  the scene and classes lines). Never the copies' rate: on a tile-based GPU a copy's piece carries
  the flush of the pass before it (a Pixel 10 Pro Fold's log read 0.01 ms a MB from the copies against
  0.05 to 0.16 from the same phone's fits, five to fifteen times low). `no fit (N, or no spread in
  their bytes)` where every snapshot moved the same bytes. The copies' MB count each copy once (the bytes read, as many
  written).
- `window: perf slowest picture: replay 4821 (frame 4820), GPU span 63.1 ms over 20 pieces: list 3
  912x512 24.10 ms (70 draws, 66 binds; loads 4.1 MB, stores 4.1 MB), ... (the top 5 by GPU time;
  GPU time by pipeline is not measured)`: the block's slowest timed picture's costliest pieces.
- `window: perf ranked: stage 3 play: 16.8 of 25.0 fps (the game 25.0 of 25.0), GPU-bound (the
  GPU's work 59.0 ms a picture of the 59.5 ms between presents): 1. list 3 22.4 ms measured (1.0
  passes, 61 draws, 61 binds; loads 3.6 MB, stores 3.6 MB, 0.47 Mpx); 2. list 0 20.1 ms measured
  (...); 3. DATE breaks est. 7.9 ms (3.0 a picture: 3.6 ms measured for the snapshots + 10.8 MB
  reloaded after them); no vertex work estimate (the invocations (40.0k to 52.0k a picture) are
  under the 2x spread the fit needs) (each saving alone, they overlap; est. = this block's counters
  times its own rates)`:
  only in a block below the rate. The three largest candidates for the limiting side: for the GPU
  each class's measured time (its own ceiling), `tile loads est.` (the MB loaded a picture times
  the rate), `depth stores est.` (the depth and stencil stored), `pass count est.` (the passes
  times the fit's fixed cost a pass), `DATE breaks est.` (the snapshots' measured time plus the MB
  a scene pass loads again after each), `vertex work est.` (the invocations times the vertex fit's
  slope, only from a fit of R^2 0.8 or over whose largest invocation count is twice its smallest,
  the rule of the VU line, keep frames left out; with the VU pre-pass on no more than the measured
  `VU pre-pass` class, `; capped at the measured VU pre-pass`), the uploads; for the render thread
  its phases with their draws and binds; for the game thread its step. Without a vertex estimate the
  line says why: `no vertex work estimate (the fit's R^2 0.27 is under 0.80, the invocations (23.0k
  to 36.6k a picture) are under the 2x spread the fit needs)` (a weaker rule once ranked a 24.8 ms
  vertex estimate first from an R^2 0.12 fit in a 31 ms picture whose pre-pass measured 1.5 ms). Every
  class and estimate is a candidate (34 classes can qualify; the table holds 48 and drops only the
  smallest past that). Decides the next release's work: the first entry is the largest measured or
  estimated saving on this phone in this scene.
- `window: performance profile (every 300 s of the run, 4 scenes, profile 1 of the run):` then one
  line a scene, `window: performance profile: stage 3 play: 18 blocks (180 s, 3024 pictures); a
  picture's GPU work median 47.5 ms, worst 109 ms; presented fps median 16.9, lowest block 12.4,
  of 25.0; GPU-bound in 18 blocks; the worst block: 12.4 of 25.0 fps ... 1. ...; 2. ...; 3. ...`,
  every 300 s of blocks, at the run's end, and as the app goes to the background or ends (`(the app
  going to the background, ...)`, `(the app ending, ...)`: the lifecycle's step before the log's
  flush, `window_lifecycle.c`; not twice within a second, so one swipe away writes one). Those
  three add the block in progress, which no 10 s line has yet: `window: performance profile: stage
  4 play (st04a (...)) (the block in progress): 10.0 s, 277 pictures (1 keep frames) not yet in a 10
  s block; a picture's GPU work median 31.5 ms, worst 38 ms; presented fps about 27.7 of 120.0,
  GPU-bound: 1. glow 11.6 ms measured (...); 2. ...; 3. ...` (the rate from its records' starts;
  `(the target rate not known before the first 10 s block)` in a run swiped away before one). The
  bug report's `report.txt` has a section `the performance lines by scene (the latest ranking and
  profile of each)` built from the log, so one zip carries the ranking of every scene: 16 scenes,
  the one seen longest ago giving its place to a new one (the run's latest 16).

What the lines cannot size, and why: overdraw (no fragment count without a query: the area
texels a pass covers are its floor), GPU time by pipeline or draw (no stamps inside a pass beyond
the lists' own), the robust-access cost (a `gpu_robust` without the mark is removed at the start, so the next log's
blocks against the last log's with it on are the only comparison), whether the pre-pass overlaps the picture before on the GPU (the stamps are written
once the work before them is done), the GPU's clock steps on a Mali whose kernel nodes are closed
(the kernel GPU driver line says which are readable; the thermal line gives the app's headroom).

### The glow's light plan

At every scale the glow's chain is not drawn where it adds no light
([RENDER_POST.md](RENDER_POST.md#the-glow-where-it-adds-light)). The 10 s block says how each
glow picture was drawn: `window: glow: light (every scale): 412 dark (3 passes in their chains), 0 lamps (mask not drawn), 37 whole
(37 the sun's fans on the picture); lazy clears drawn: 0` (a lazy clear drawn in play means
something read a glow buffer the plan left undrawn: the targets are named): the passes in the dark chains are WORK1's zero draws after a
picture that drew the chain (0 a picture in a steady dark room); the dark ones skip the mask's full-frame pass, the paste and the
small passes (on the PowerVR phone 11.6 ms of a 32 ms picture in the measured room), the lamps
ones the mask's pass; the whole ones name their reason (`a grey fill (the bloom)`, `the sun's
fans on the picture`, `SCENE's alpha read before it is rewritten`, `WORK1, WORK2 or WORK3 read
outside the chain`, `the chain not in its known form`, `anti-aliasing (MSAA)`, `the sun's tint or
glare with light in the chain`, `off since a frame read a planned frame's alpha`), at 1x as at
any other scale. A block of play whose glow rooms say whole for any reason but the fans or
the bloom names a form the scan did not expect: the once lines `rd: glow: light plan: the chain
drawn whole: <reason> (<detail>; frame N; ...)` say which command, and the player's F12 dump
replays it (`rd_replay_tool --stats` prints `glow: light plan on: <plan> (<reason>)`). The
`perf classes` line's glow class shows what the plan saved; the first dark frame is logged once
(`rd: glow: light plan: at every scale nothing in frame N puts light into the glow ...`).

### The late passes on SCENE

On a tile-based phone the crack fill of a glow room whose glow draws nothing (the dark plan above)
is drawn in the aura's paste pass instead of a pass of its own, and in a lamps room in the glow's
paste pass
([RENDER_POST.md](RENDER_POST.md#the-late-passes-on-scene)). The start line `rd: late pass: on (a
tile-based GPU's default): ...` (or `off (<why>)`) says whether it is in force; the 10 s block's
`window: late pass: N crack fills held into the aura's paste pass, G into the glow's, M drawn early
in a pass of their own (K <why>, ...); D glow pastes in the aura's paste pass, E drawn early; J
list 11 draws joined the open pass without SCENE's depth (P passes not begun)` counts the pictures it saved a pass in (N), those where something between the glow and the
aura drew on SCENE first (M, by reason: `a draw`, `a command on SCENE`, `the aura's paste pass could
not take it`, `SCENE's snapshot taken again`, ...), and the paused or menu pictures whose list 11
draws went into the aura's pass instead of a pass of their own (P, one a paused picture; a few texels of the menu's
text may land a shade apart, DIVERGENCES.md VD-31); its last clause, `N fills not
held (no paste in the frame takes them)`, counts the pictures of a room without the aura (the
opening) whose fill is drawn where it is due, with its snapshot by the swap. The crack fill's own 10 s
line then shows its `after the glow's alpha` count falling and `in the aura's paste pass` rising by
N, and `held past SCENE's border repeat` where the frame's outer columns are repeated; the `perf
classes` line's crack fill class loses its pass (its colour copy stays). Dark rooms with many
`drawn early` say a command the hold did not expect; the player's F12 dump replays it
(`rd_replay_tool --stats` prints `late pass on: N crack fills held ..., M drawn early (<why>)`).

### The lamps' glow for less

In a lamps room (the title's castle; `window: glow: light: ... L lamps`) the pass that draws the
lamps into WORK2 takes only the lamps' tiles and those the picture before lit, and WORK2_PAD's band
is no pass of its own ([RENDER_POST.md](RENDER_POST.md#the-lamps-glow-for-less)). The start lines
`rd: lamps: area on (self-test passed); band lazy on: ...` and `rd: lamps: area self-test passed:
...` say it is in force (`area off (not the PowerVR or a desktop class ...)` on the Arm, Qualcomm
and Apple phones, where only the band is; `area off (its self-test not passed)` with the
self-test's line naming the texel). The 10 s block's `window: lamps: N lamps passes on WORK2 with
an area (P % of their texels loaded and stored; X MB not cleared, ...), M whole (<why>); B bands
left lazy` counts the pictures that saved the traffic (N) and those drawn whole by reason (`the
WORK2 an earlier frame left not known`: the first lamps picture after a whole or other one, about
one a room entry; `a lamp whose screen box is not known`: its part in the line's last clause,
`boxes not known: k <why>` (`a vertex at or behind the eye`, `not a mesh or a screen prim`, `clip
mode none ...`), and once a part `rd: lamps: a lamp's screen box not known: <why> (command type
T at ordinal O, mesh "N" of V vertices, program P code C clip mode M, B vertices behind the eye;
frame F)` naming the draw; `another command writes WORK2 in the frame`; `the lamps and the lit region cover WORK2`).
Many whole pictures for one of the last three in a steady lamps room name a frame the player's F12
dump can replay (`rd_replay_tool --stats` prints `stats: lamps ...`). The `perf classes` line's
glow class shows the change: its depth loaded and colour cleared and stored fall by about the
share of WORK2 outside the lamps' tiles. The same line counts the round-3 cuts: `B bands left lazy` (lamps and
whole pictures), `O WORK0 alpha sprites owed (dark pictures: a pass fewer each)`, `F blur passes of
two pairs (a pass fewer each), P pairs drawn alone (k <why>)` (about one `the chain's last pair
next` a chain is expected; any other reason says what kept two pairs apart); the start lines `rd:
blur fold: two pairs a pass: self-test passed (...)` (or `failed at texel N` / `not run (...)`,
then one pair a pass) say whether that fold is in force. It is off by default: on the
PowerVR phone (2026-11-12) it made the lamps pictures 28.3 to 30.9 ms against 25.7 to 26.0 without (`GPU top
passes`: `glow WORK0 424x128 9.0 passes 9 draws 8.80 ms` against 12 passes in 3.2 ms). Under the
tests' `ICO_RD_LAMPS=...+lowres` a line of its own follows: `window: lamps low resolution: N
pictures with WORK2 WxH under SCENE SWxSH, D draws into WORK2 on its own depth, F depth fills
(depth_down_ps), X draws without a depth; H pictures whose lamps let the crack fill's hold pass
(fillhold); P WORK2 passes with 4 samples resolved in the pass, Q single-sampled (lowresms)` (on the PowerVR phone by default: P about one a lamps picture, Q 0 in a lamps room, a once-line naming the draw of any single-sampled pass; the start line `rd: lamps: low resolution on (the build's default; RD_LAMPS_MS_DEFAULT 1, ...): ... 4 samples resolved in the pass (lowresms)` and `rd: lamps: low resolution with 4 samples: self-test passed (...)`; fillhold off by default; WxH the GS frame's size, 848x448 at the phone's Auto; X is 0 in a healthy run, the
once line `rd: lamps: low resolution: a draw into WORK2 ... drawn without a depth (<why>)` names
the reason; with H the late pass's `N crack fills held ... into the glow's` rises by about one a
lamps picture and `glow WORK2 ...` in `GPU top passes` falls to the GS size).

Where the glow's blur in two passes is in force (the default, `RD_GLOW_BLUR_DEFAULT` 1,
or the tests' word `glowblur`; [RENDER_POST.md](RENDER_POST.md#the-glows-blur-in-two-passes), VD-33): the
start line `rd: glow blur: on: ...`, once `rd: glow blur: the glow's 10 blur pairs drawn as two
passes on WORK0 424x128 (...)` on the phone's Auto, and the 10 s `window: glow blur: N pictures
with the glow's blur in two passes (P pairs, about Q passes fewer), R chains drawn as recorded
(<counts by why>)`: N about the lamps and whole pictures of the block, R 0 there (a reason named
with its count otherwise, and once in the log). In `GPU top passes` `glow WORK0 424x128 N passes`
falls from about 12 to about 3 a lamps picture (the reduction, the down pass, the alpha sprite),
`glow WORK1 ...` stays at one (the across pass); the saving to expect is nine small passes, about
2 ms against the lamps pictures' 23 to 25.5 ms, less the two passes' own cost, which those lines
show.

### The crack fill's snapshot by the swap

The crack fill's start-up check prints `rd: crack fill: swap: on (self-test: 256 levels a channel
...)` where the phone keeps colours exactly through the fill's shader, else `swap: off (self-test
failed at texel N: ... for ...)` and the fill copies SCENE as before
([RENDER_POST.md](RENDER_POST.md#the-crack-fills-snapshot-by-the-swap)). The 10 s crack fill line's
`; N snapshots by the swap, M copied (K <why>)` says how often the copy was saved; in a dark glow
room the late pass holds the fill and the copy stays (`the draw held past the snapshot`).

### The crack fill in list 11's pass

Off by default in this release (the start line says `off (the default in this release: ...)`):
with it on (`ICO_RD_FILL11=1`), the crack fill of a picture with no glow and no aura (the
title's dark pictures) is drawn as the first draw of list 11's pass, over a scratch depth, instead
of a pass of its own ([RENDER_POST.md](RENDER_POST.md#the-crack-fill-in-list-11s-pass)). The start
line `rd: crack fill: with list 11: on (self-test passed: ...; the PowerVR class)` (or `off
(<why>)`: `not the PowerVR or a desktop class` on the Arm and Qualcomm phones, where it is off this
release, or the self-test's failure) says whether it is in force; once `rd: crack fill: with list
11: the scratch depth made (...)` and `rd: crack fill: drawn as the first draw of list 11's pass
...`. The 10 s line `rd: crack fill: with list 11: N drawn in list 11's pass over the scratch depth
(X MB of colour not loaded and as many not stored), K held and drawn in a pass of their own after
all (<why>), J kept in their own pass (<why>); S merged passes ended by a draw that uses SCENE's
depth` counts the pictures it saved a pass in (N), those where something before list 11 touched
SCENE after the fill was held (K: `a command that reads or writes SCENE`, `SCENE's depth bound,
written or DATE`, `SCENE's border repeat`, `list 11's pass holding a part of the picture`, `a later
draw of list 11 that uses SCENE's depth`, ...) and those not held at all (J: `the next command
reads or writes SCENE`, the usual reason in gameplay, `due after list 11`, ...). S is 0 unless a
draw the look ahead did not expect came into the merged pass. With it on, the `perf classes` line's
crack fill class loses the title's fill pass and list 11's class keeps one pass on SCENE; the
crack fill's own 10 s line still counts the fills (`after the glow's alpha`, `snapshots by the
swap`). The player's F12 dump replays it (`rd_replay_tool --stats` prints `crack fill with list 11
on|off (self-test ...): N drawn in list 11's pass ...`).

### The aura's paste as its constant part

In a room with no aura object on screen the aura's paste is drawn as the alpha alone over all but a
band of SCENE's bottom rows ([RENDER_POST.md](RENDER_POST.md#the-auras-paste-as-its-constant-part)).
The 10 s block's `window: aura paste: P drawn as the alpha alone (B band rows each), K read whole
(why)` says how often (B about 18 at the phone's 1080 rows); `read whole` names why the proof did not
hold (`its source not proven alpha 0`: an aura object on screen, the usual reason in the aura's own
rooms; `no local read`: a device that reads the paste's destination by a copy). The `perf classes`
line's aura class shows the shading it saved.

### DATE's passes without the depth (issues 179 and 123)

On a phone with `DATE snapshot` in its profile line (Arm, Qualcomm without the in-pass read) the
shadow's three composites end SCENE's pass three times a picture, and the passes after the first
two snapshots begin without SCENE's depth and stencil ([WORK_BUFFERS.md](WORK_BUFFERS.md#dates-passes-without-the-depth)).
What the log shows:

- once at the first replay: `rd: DATE cut: on: a DATE snapshot's pass whose draws neither test nor
  write the depth begins without it (the same picture)`, or `off (...)` with why (the stencil path
  or the shader's read in force: no pass ends for DATE there);
- once at the first such pass: `rd: DATE cut: SCENE's pass after a DATE snapshot begun without its
  depth (frame F, list 3) ...`;
- in each 10 s block's `window: per replay` line, after `stores:`: `; DATE: 2.0 passes a replay
  begun without the depth their draws never touch (up to M MB of depth and stencil loads and as many
  stores not asked), 0.0 begun again with it; snapshots 3.0 a replay taken (the first 1.0, another
  target 0.0, an alpha write since 2.0, an area not held 0.0, the copy used elsewhere 0.0), 0.0
  reused` in a block of play with the shadow on screen. 2.0 passes and M near 4.5 at the Mali's 1x
  (912 x 512 x 5 bytes, twice) say the cut fired in every picture; `begun again` above 0 names a
  frame whose prediction failed (a pass more each, the same picture: the line `rd: DATE cut: a draw
  that needs SCENE's depth after its pass began without it (frame F, list L)` names it, the first
  8 then every 100th);
- the `perf classes` line's list 3: its depth MB loaded and stored fall by about two thirds (two of
  its three SCENE passes) at the same passes; its ms against the last log's at the same scene is
  this device's price of that many MB (issue 179's rates line had no fit for it).

### The shadow tiles

Off by default on every device ([RENDER_POST.md](RENDER_POST.md#the-shadow-tiles): the owner's
PowerVR phone measured it slower). What the log shows:

- once at start, after the stencil's line: `rd: shadow tiles: off (not measured to help on a
  tile-based GPU; ICO_RD_SHADOW_TILE=1 turns it on for the tests)` (or `DATE by the snapshot
  here`, `the shaders are not on this backend`); with the tests' switch, `rd: shadow tiles: on
  (ICO_RD_SHADOW_TILE=1; self-test ok: SCENE the same bytes over N texels, L of M mask texels
  live)`, and then:
- once: `rd: shadow tiles: the first composite over the tile mask (command N, SHADOWk WxH, mask
  WxH, the set-up over WxH texels)`;
- a composite drawn whole: `rd: shadow tiles: a composite drawn whole: <why>`, the first 8 then
  every 100th;
- in each 10 s block's `window: per replay` line, after the shadow box's clause: `; shadow tiles:
  2.9 composites a replay over the tile mask (2.9 masks), 0.0 whole` with the shadows on screen;
  the `perf classes` line's list 3 shows what it saved. The live tiles are not counted on the
  device: `rd_replay_tool --stats` on the player's F12 frame prints them.

### The shadows over the volumes' box

On every device the shadow count's one draw and the three shadow composites are drawn over the
volumes' box alone ([WORK_BUFFERS.md](WORK_BUFFERS.md#the-shadows-over-the-volumes-box)). What the
log shows:

- once, at the first boxed composite: `rd: shadow box: on: the shadow count and its composites
  drawn over the volumes' box (the first: command N, GS pixels ...); the same bytes`;
- a count or composite drawn whole: `rd: shadow box: drawn whole: <why> (command N; ...)`, the
  first 8 then every 100th: `the count by the seven draws` (a device whose count is the seven
  draws: no box anywhere), `the count in the MSAA epoch`, `the source holds no box` (another write
  to a level, a level not drawn), `the draw's form`;
- in each 10 s block's `window: per replay` line: `; shadow box: 1.0 counts and 3.0 composites a
  replay over the volumes' box (B % of their picture), 0.0 whole` in a block with the shadows on
  screen; B is the share of the composites' texels still drawn; the `perf classes` line's list 3
  shows what it saved.

### The CPU phases

Every 10 s block has, after the late passes' and the aura paste's lines, `window: CPU phases ms a
picture over N pictures (R a tick): interp copy ..., index ... (Q pairings made for Y blended
pictures), blend ..., ...; upload cull ...,
...; walk pre-pass ..., late uploads ..., lists ...; per picture P pipeline look-ups (H hits), B
uniform blocks looked up (Z hits); 22.0 clock reads a picture`
([RENDER_PERF.md](RENDER_PERF.md#the-cpu-phases)). It says where the CPU line's interp, upload and
walk go on the device: on the owner's phone the cage's 4.4 ms of interp and 5.3 ms of walk were
not split before. The look-ups say how many DrawCB blocks and pipeline keys a picture hashes (the
hash is 8 bytes a step since this release). Q against Y says the pairing ran once a tick pair: Q is
about the ticks blended in the block, Y every picture that blended, and Y less Q the pictures that
took a kept pairing ([RENDER.md](RENDER.md#what-a-tick-pair-keeps)).

### A shadow window with no volume

Off by default on every device in this release (the PowerVR phone flickered black with it on,
cause not found: [RENDER_POST.md](RENDER_POST.md#a-shadow-window-with-no-volume)); with it on a
shadow window with no volume keeps SCENE's pass open and the count and levels are written as zero
clears. What the log shows:

- once a renderer, at the first replay with a window: `rd: shadows: no volume: off (the default in
  this release: the PowerVR phone flickered black with it on, cause not found): ...` (with it on:
  `on (the PowerVR or MoltenVK class, RD_NO_VOLUME_DEFAULT 1)`, `on (ICO_RD_NO_VOLUME=1)`; refused:
  `off (the composites' DATE by the R8 snapshot or the shader's read)`, ...);
- once: `rd: shadows: no volume: frame F, the window at commands R..S has no volume: its count
  (the reduced count) and levels owed as zero clears, SCENE's pass kept open (the same bytes;
  reported once)`;
- a window not taken: `rd: shadows: no volume: a window not taken in frame F (reset at command
  N): <why>`, the first 8 then every 100th;
- in each 10 s block's `window: per replay` line, after the shadow tiles' clause: `; no volume:
  0.0 windows a replay without a volume kept SCENE's pass open (...), 0.1 with volumes, 0.9 not
  taken (class 0.9)` at the title by default (the windows it would take counted under `class`).
  With it on, a release candidate's title block read `1.0 windows a replay ... kept SCENE's pass open (1.0 with it
  open, up to 42.9 MB ...)`, the pause menu's `0.8`.

The break mode (`RD_NO_VOLUME_BREAK_DEFAULT` 1: on by default on the PowerVR D-Series
DXT-48-1536, whose title and pause menu two phone release candidates showed clean with it; off by
default on the rest of its class) takes the same windows with SCENE's pass ended at the resolve as before
([RENDER_POST.md](RENDER_POST.md#a-shadow-window-with-no-volume)): its gate line reads `rd: shadows:
no volume: on with SCENE's pass ended at the resolve (...)`, and the 10 s clause above ends `, 1.0
with SCENE's pass ended at the resolve (C zero clears, H targets holding zero already)` (on the
title, picture after picture, C near 0 and H near 4: the count and the levels already hold the
zeros).

### One DATE set-up for the shadow composites, the empty composites

On every device ([RENDER_POST.md](RENDER_POST.md#one-date-set-up-for-the-shadow-composites)): the
second and third shadow composites use the first one's DATE snapshot (the Mali, Qualcomm's driver,
the PowerVR B class, Direct3D 11, OpenGL) or stencil set-up (the Pixel, the Adreno 710), and a
composite with nothing to draw (no volume) is skipped with its set-up. What the log shows:

- once a renderer: `rd: DATE one set-up: on: the shadow composites share one DATE snapshot or
  stencil set-up where none can set the alpha's top bit (...)` and `rd: shadows: empty composites:
  on: ...`; once each: `rd: DATE one set-up: the first shared (frame F, command C with command P's
  snapshot)` and `rd: shadows: empty composites: the first skipped (command C, ...)`;
- a composite kept to its own set-up (the stage-setting debug menu's 128 x 128 is the one retail
  way): `rd: DATE one set-up: a composite could write alpha 128 (level alpha up to L x vertex alpha
  A, frame F, command C): ...` or `rd: DATE one set-up: command C retakes its set-up as before:
  <why>`, the first 8 then every 100th;
- in each 10 s block's `window: per replay` line, after the DATE clause: `; DATE one set-up: 2.0
  composites a replay shared the set-up before them, 0.0 kept their own` in pictures with volumes
  (the DATE clause's snapshots then read about 1.0 a replay, `an alpha write since` near 0, where
  each composite taking its own reads 3.0 and 2.0); after the shadow box's clause: `; empty composites: 3.0 a replay
  skipped (3.0 with their DATE set-up)` in pictures with no volume.

### The stencil outside the shadow window (the PowerVR phone)

On the PowerVR class with the fog's local read (`fog local on` in the profile line, `rd: fog: depth
path local`) the stencil of SCENE's depth is loaded and stored only inside the shadow window once a
start-up self-test passed; every other class keeps it with the depth on every pass
([WORK_BUFFERS.md](WORK_BUFFERS.md#the-stencil-outside-the-shadow-window)). What the log shows:

- once at start, after the fog's and the shadow count's self-test lines: `rd: stencil: loaded and
  stored inside the shadow window only (self-test ok); 8 texels the GS's and the forced replay's;
  the fog by the local read, ...; fog path local, SCENE WxH texels`, or `rd: stencil: loaded and
  stored with the depth (<why>)`: `an Adreno GPU: ...`, `not the PowerVR class: ...`, `the fog reads
  a copy of the depth`, `self-test failed at SCENE sample N: <got> for <want> (...)` (with `rd:
  profile: stencil outside the shadow window off (self-test)` before it), `self-test error: ...`;
  on the desktop's in-place path `(the fog reads the depth in place: the desktop's path, never
  forced)`;
- a later fog path change that changes it: `rd: stencil: now loaded and stored ... (...; fog path P;
  N changes)`, the first 8 then every 100th;
- in each 10 s block's `window: per replay` line, after `stores:`: `; stencil: S stores and L loads
  a replay not asked with the depth's (X/Y MB), loaded and stored inside the shadow window only`.
  On the phone at 2364 x 1080 each such pass is 2.4 MB: S near the passes that keep SCENE's depth
  outside the window (list 3's and after) says the cut fired; no `; stencil:` clause says it is off
  (the clause is printed only where the cut is on);
- the `perf classes` line's list 3: its depth MB loaded and stored fall by a fifth (1 byte of the
  5 a texel) at the same passes.

A fog drawn at full strength on near geometry on such a phone (the Adreno 710's symptom) with the
cut's line in the log is this cut's: the self-test passed and the game's frames still read the
depth as far.

## Issues 123 and 163's lines: the skin check on an Adreno

On an Adreno (Qualcomm's own driver and Turnip alike) the skinned draws' check
([VU_SKIN_CHECK.md](VU_SKIN_CHECK.md)) watches every skinned draw
of every picture and captures its first failure by itself; nothing is asked of the player. The
lines and what each decides:

- **The start line** (`rd: VU skin check: on (every skinned draw twinned in its own pass through
  its own pipeline ...; thinned to one a picture ... after 2000 replays with none differing ...; one
  probe a present (every 100 ms once thinned)` on Turnip, `one probe every 100 ms` on Qualcomm's own
  driver): the twins run; the probe's interval is the only difference between the two drivers.
- **What the check costs** (the 10 s line `window: VU: D draws, T triangles, V vertex invocations
  (...); twins N draws, W vertex invocations a picture; GPU work ...`): N and W the twins' own
  draws and vertex invocations a picture (9 a triangle). Several dozen draws a picture with the
  GPU work near the frame's budget says the check's share; once thinned (`rd: VU skin check: twins
  thinned to one a picture after P clean replays ...`, the 10 s block's `, thinned to one a picture`)
  N falls to 1 to 3 a picture. On a phone the twins start there (`rd: VU skin check: twins on (...)
  at one skinned draw a picture from the start (a tile-based phone GPU: ...)`), so a first start's
  3D scene carries one twin a picture, not every skinned draw for 2000 replays (issue 211's report
  had them all on when its device was lost). `rd: VU skin check: twins re-armed by a twin event ...` says a fault
  came back and every draw is watched again; the 10 s block's `every skinned draw (P of 2000 clean
  replays to thin)` how far the run is from thinning.
- **The 10 s block** (`rd: VU skin check: P checks, W wrong, ...; T twins, D differ (first at frame
  F), N not drawn ...`): T near the skinned draws of the block's pictures (up to 128 a picture) says
  every draw was watched; D 0 over a run in which the player saw Yorda flicker says the fault is not
  a read that depends on the bone block's place in the pass (a wrong read at every offset shows in
  the probe's lines instead); N above 0 for long says the twins of draws without the attachment
  read waited for their pipeline. Its `P checks past the probe's 1024 rows (Q boxed over every
  batch)`: checks of a command longer than the probe's rows (Ico's 1,448-vertex model in nearly
  every scene, the horse's, Yorda's 3,744 on some frames), whose box check is made over every batch
  the command draws on the CPU (said once a run: `rd: VU skin check: frame F command L:I mesh M #N
  (V vertices): past the probe's 1024 rows ...`). Before this the box of such a command held only
  its first batches, so a box event on Ico's model could be false; Q below P is a check whose box
  was not drawn (its pass, a vertex behind the eye, or batches it could not read).
- **`twins differ`** (`rd: VU skin check: frame F command L:I mesh testmodel #65641 (763
  vertices): twins differ: A ... N samples, B ... M samples; through FS with the draw's attachment
  read (its own pipeline); the probe of this command: ...; reads as: ...`): the same bytes drew
  different samples at the draw's bone offset and at a fresh one, inside the scene pass, through the
  draw's own pipeline. `the probe ...: wrong at address 200` names the bone (and its next line
  whether the read was zeros or non-finite: `reads as non-finite / dropped`); `right` says the fault
  is the scene pass's execution, not the bone read (the binning pass, the pipeline's link).
- **The capture** (`rd: VU skin check: captured .../logs/vu-skin-fail-F-L-I.bin and asked for a
  frame dump`, then `window: VU skin check: the capture: ... and the frame dump ...zip (...png)`):
  the sidecar (the bytes, the probe's rows, the twins' counts) and F12's dump of the next present
  with the sidecar in its zip, once a run. The files a report needs are those two and the log.
- **Which bytes the GPU read** ([VU_SKIN_CHECK.md](VU_SKIN_CHECK.md#the-trace)): a
  stamp line `rd: VU skin check: frame F command L:I replay R (...): the readback was not written by
  this replay's copies (the probe target's clear stamp: replay Q's ...)` says the replay's copies
  never landed (the check's wrong vertices are then an earlier replay's, not a bone read); `... the
  copies ran ... but the ring's stamp reads replay Q's` says the GPU saw the upload ring as an
  earlier replay left it. After a line whose copy differs, `rd: VU skin check: frame F command L:I
  the GPU's copy of the bone block (frame slot S's ring, offset O ...): WHERE` names the block it
  holds (the slot's readback as before, a block checked in replay Q, a block in a ring now, all
  zeros) or `other memory`. Compare R with the `a present blocked ... (replay R ...)` and `rd: GPU
  timestamps: the clock went back ... at replay R` lines: the one failure of issue 123's report was recorded in the
  replay whose present blocked 340 ms. Where the start-up set stopped for memory on Qualcomm's own
  driver the box check and the twins are now compiled carefully (`rd: VU skin check: its box check,
  its twins' pipelines and its c2 variant are compiled carefully (...)`), one at a time above the
  floor; that report's run had neither. There the twins start at one skinned draw a picture and a
  twin event twins every skinned draw for 30 replays only, at most 4 times a run (`rd: VU skin
  check: twins on (...) at one skinned draw a picture from the start (the careful rule: ...)`;
  [VU_SKIN_CHECK.md](VU_SKIN_CHECK.md), the thinning), so the check costs that GPU-bound phone no
  more than one twin a picture outside those stretches.
- **The ring read beside the picture** (the variants line's `(c3) the bones through the ring:
  right | wrong`, the event line's `C (ring read) K samples`, the 10 s block's `ring twins differ E
  (of R read)`): where the program entries are the plain set (Turnip's), the same bones read through
  the ring, a storage buffer. `c3 right` where the probe is wrong, or C equal to B where A differs,
  says the ladder's step 1 clears the fault; C differing too says it does not.
- **The ladder** ([VU_SKIN_CHECK.md](VU_SKIN_CHECK.md#the-ladder)): `window: VU bones: [dev] vu_bones
  = ring is written (the skin check saw N twin events at bone address A over P presents); ...; in
  force from the next picture`, `window: VU bones: switching to the ring read now (the renderer made
  again in place, ...)` and `window: the renderer made again in place on vulkan (...)` (step 1 in
  the same run), then `rd: VU bones: through the ring (storage buffer) on the skinned entries
  ([dev] vu_bones = ring, written by the skin check at <version> frame F; ...)` from the new
  renderer and at every later start with `window: VU skin check ladder: step 1 of 2 (the ring read)
  for this start ...`; its twins' event
  lines end `A and B read the bones through the ring: step 1 of the ladder in force`, and the run
  ends with `rd: VU skin check: the ring read: healed (0 of T ...) | not healed (D of T ...)`. Still
  differing on a Turnip package: `window: VU skin check ladder: step 2 of 2 (TU_DEBUG=nobin) for the
  next start (the driver library is loaded once a process): ...`, then at that start `gpu driver: TU_DEBUG=nobin set before
  libvulkan_freedreno.so loads ...` and `window: VU skin check ladder: step 2 of 2 (TU_DEBUG=nobin)
  for this start; step 1 (ring read) did not clear the twins (D of T)`; still differing there:
  `window: VU skin check ladder: both tried, neither cleared the twins (...); [dev] turnip_debug =
  off is written ... and the ladder stops`. Step 2 takes 8 twin events under step 1, not one.
  Healed under step 2 with step 1 in force writes the re-test (`window: VU skin check ladder: step 2
  (TU_DEBUG=nobin) healed the twins with step 1 (ring read) beside it: ...; [dev] turnip_debug =
  retest is written ...`); the next start runs without nobin (`gpu driver: TU_DEBUG=nobin not set at
  this start ([dev] turnip_debug = retest ...)`, `window: VU skin check ladder: the re-test of step 2
  at this start: ...`), and ends with `... the re-test without TU_DEBUG=nobin kept the twins equal:
  ...; [dev] turnip_debug is removed from ...` or `... the twins differ again (D of T); [dev]
  turnip_debug = nobin is written ..., marked needed`. A `turnip_debug = nobin` an older ladder
  wrote (no word trial or needed in its mark) is re-tested the same way at the next start. A
  record draw's twins (the VU pre-pass on) say `the program's own vertex entry's ring build: the
  draw read the pre-pass record ...` and end `A and B read the bones through the ring, as the
  pre-pass record did`: the read the picture took. `healed` over 2,000 presents says the step in force
  holds; whether `TU_DEBUG` reaches the driver through the package loader is not verified, so the
  twins' counts under it are the answer. The kept-keys start line (`ico_pc: [dev] keys kept from an
  earlier start: ... vu_bones = ring, vu_bones_by = ...`) shows the chain in a reporter's log.

## Issue 123's GPU hang: the loss dump's lines

A GPU hang (the watchdog's `ico_pc: WATCHDOG: the GPU: submission N not finished after 15 s`)
writes the pass ring and then the loss dump from the watchdog's thread
([RENDER.md](RENDER.md#the-loss-dump)). Each slow step is logged and the log flushed before it
begins, so the last line says which one a hang of the handler itself is in:

- `window: loss dump: the lost submission is replay R, frame F (<how the backend named it>; wait
  failed on frame W, first open frame O, newest numbered frame N); the frame before it is B; held
  now: frames A..Z (n, c of them copies in memory, K KB)` and `window: loss dump: copies in
  memory: ...`: which frame the loss belongs to and what the renderer still held. The ring holds
  the last three frames only; a frame the GPU had not finished when the ring reused its slot is
  copied to memory first while a slot wait has blocked 100 ms or more (`rd: loss keep: frame N
  copied to memory ...`, the first eight and every hundredth), at most 4 copies of at most 16 MiB,
  at most 4 tries in any 64 frames, nothing in steady play. On Vulkan, for a frame behind an
  older unfinished one, only the part of the wait the GPU's current picture has run counts (a
  wait queued behind the picture before is counted once in the 10 s line `rd: loss keep: in 10.0
  s: ...` as `slot waits of 100 ms or more not counted as stalled`, not copied); the frame the
  GPU is on counts the whole wait, so a hang of it is copied, and the copy goes into a block
  the dump worker made, else into one allocation of the frame's measured size ([RENDER.md](RENDER.md#the-loss-dump)). So the lost frame is held only when a
  stall came before the loss (as in both reports); otherwise the frames the ring holds are written,
  as before. `copies in memory: not used` says a copy in progress did not finish in time. A dump taken from the ring alone, for a loss at frame 129, held frames 132 and 131 and
  so replayed the wrong frame in the next start's bisect; a line `the lost frame F is not held any more ... writing
  frame X instead ... it is NOT the frame whose submission failed` says the true frame is gone,
  and the closing line says `NOT the lost one`;
- `window: loss dump: writing frame N, the lost one (replay R), to .../logs/loss-<stamp>-lost.rddump`
  (`the best guess at the lost one` when the failed submit was outside a picture, as on the Adreno 710),
  then `... writing frame M (the one replayed before it) to ...-before.rddump`: the frames' writes
  (the CPU's copies of the commands, texels and meshes, onto the phone's shared storage);
- `window: loss dump: zipping K MB (the two frames and the log) at store level`: the zip, stored
  (no deflate), K the files' size together;
- `window: loss dump: frames N (the lost one) and M (the one before) written to <zip> in T s`:
  done, T from the first step; then the prune line (`n loss zips ... : d deleted (names)`). The
  zip just written is never deleted: `the name order alone would have deleted this zip (the clock
  went back or the zone changed ...); it was kept` says it would have been.

The start after a loss replays the lost frame pass by pass (`ico_pc: loss bisect: ...`). On a
desktop, if that runs clean, it replays the frame before it and the lost one back to back with no
wait for the GPU between them, four times each, as the game's pictures overlap: `window: loss
bisect: overlap step: ...` says that it ran and whether the device was lost. On a phone the line is
`overlap step not run (a phone: a loss it reproduced could end this start, ...)`: a driver that
makes no second device after a loss would end the start at a message box, and a phone cannot start
the game again by itself. When the zip cannot be read the line says which of
`cannot open <zip>: <errno text> (errno N)`, `<zip> is not a zip: N bytes, ...` and `<zip> is a zip
(...) with no frame number 1 (.rddump) inside; it holds: ...` it is.

Issue 123's hang log had none of these lines (the zip was deflated then) although the game thread
went on for 10 s (`0 presents ... 300 game frames`), so the write or the deflate on the watchdog's
thread held the run's end; which one is what the next such log says. The report's `ico_pc: the last
start-up step:` line is `window: start: up in T s; the game runs` once the start is over, not the
fog self-test's step.

## The upscaler's pictures in a phone's bug report

FSR 3.1 runs on a phone's Vulkan driver too (Adreno, Mali, Xclipse with Vulkan 1.2). With it in
force, Settings > Save a picture for a bug report also writes, beside `-present.png` in the dumps
folder, `-scene.png` (the picture before the upscaler, render size), `-velocity.png` (the motion
vectors), `-depth.png` (the depth the upscaler received, a 24-bit step in R, G, B; not written
where the driver cannot read depth back, which the line says) and `-composite.png` (the upscaler's
output, before the game's 2D layer), each halved until at most 2560 wide, and adds them to the
report's zip while it stays under 24 MB (in an rc build Share a bug report offers the zip; a release build has no such row, so the zip is taken from the `dumps` folder). Lines:
`upscale capture: frame N: ...` (the sizes, or why a picture is missing) and `window: bug report:
the upscaler's pictures: ... K of 4 in <zip>`. Reading them: a flaw in `-scene.png` is the port's;
one only in `-composite.png` is the upscaler's. The upscaler runs in full precision by default on
every device; `[dev] fsr3_fp16 = on` in the config's `[dev]` table opts into its half-precision
speed path (the display line then says `fp16 on (dev)`). The 10 s line `upscale point: 10 s: the N pictures dispatched
held: ...` names the effects the upscaled frames held ([DISPLAY.md](DISPLAY.md#fsr-31-upscaling),
"The upscaler's pictures").

## Issue 123's freezes: the start-up set and the GPU's time

The issue's log of 2026-11-09 (Adreno 740 on Qualcomm's driver 512.676.1, Custom 3x, 3048x2032 at
120 Hz) had two
causes in it, each on its own lines. The lines to read, in the log's order:

- `ico_pc: the previous start stopped preparing the graphics when the system ran low on memory
  (...); this start resumes them where it stopped`, then `window: start-up set: resumed at pipeline
  N of M after the low-memory stop of <date> (batches of B, stop K in a row; ...; the pipeline cache
  file <n> bytes, loaded by the renderer: yes|no)` and `rd: pipelines: the start-up set resumes at
  pipeline N of M ...`: the set is made before play again after an earlier start stopped it
  ([PIPELINES.md](PIPELINES.md#stop-and-resume)). The reporter's log read "this start prepares
  them as the game needs them" there, then `rd: pipelines: no start-up set (the previous start's
  set stopped when the system ran low on memory)`: every pipeline was compiled in play.
- `window: pipelines: the start-up set stopped for memory at pipeline N of M (batches of B, stop K
  in a row): memory <process> MB (most <peak> MB); device <avail> MB available of <total> MB;
  (memory budget: ...); ... the next start resumes at pipeline N in batches of B/2`: a start that
  still cannot finish the set, with the process's and the device's memory and the place; `stop K`
  counts the starts in a row (each halves the batch, never under 4).
- `rhi_vk: pipeline cache <path> is from another driver for this GPU (the driver's cache id
  differs: ...)`, `... is for another device (vendor ... device ...)`, `... is not a cache this
  driver reads`, or `rhi_vk: pipeline cache: the shader set changed with this version (N older
  files dropped): the cache starts empty once`: why the cache started empty (the reporter's log
  read "for another device or driver", one line for the first two). The reporter's previous run
  named no compiler in its batches (`compiler unnamed by the driver`) and built the VU pre-pass's
  record modules, which this start's driver does not (the device table turns the pre-pass off on
  Qualcomm's driver 512.676.1): that run was under another driver (one picked in the app's driver
  list: which one the log does not say), so its cache file was refused.
- `rd: pipelines: compiled lazy batch B, pipelines ...; slowest ...; by family vu 17, program 12;
  27 of them in the start-up set`: in a run without the set, the families compiled in play and how
  many of them a set made before play would have made.
- `rd: slow walk T ms (replay R, frame F): pipelines made P ms (N), ...` and `window: slow replay
  ... walk W, ... N pipelines created`: a picture that compiled pipelines in its walk (the
  reporter's freeze: 29 pipelines, 1311.9 of 1359.6 ms).
- The 10 s presents line's end: `; the GPU takes 37.7 ms a picture at this resolution (3x): 2x
  would fit the game's rate (37.7 ms = 3.8 ms of vertex work by the fit (R^2 0.94) + 33.9 ms that
  scales with the pixels: 3.8 + 33.9 x (2/3)^2 = 18.8 ms, under 30.0 ms, 0.9 of the 33.3 ms step at
  30.0 game fps; a hint: nothing changes by itself)` (`by the fit (the work flat)` where the work
  did not vary), written only when the block presented fewer pictures
  than the game made, skipped presents (late ones and, at frame rate Original, those the render
  thread's busy picture left out: `frames not presented N: ..., the render thread busy N`; the
  Mali-G52 run of issue 179 had only busy ones and no hint printed) and the GPU's time is over the
  step (`port/platform/window_scene.c` `window_scene_gpu_hint_text`). That time is the block's mean
  GPU work, the VU line's `GPU work ... a replay`, not the presents line's `GPU span` (the median of
  the last 8 timed replays, which issue 179's log had at 7.9 ms against 26.7 ms a replay): the vertex part is the block's VU
  fit's slope times its mean invocations (the `window: VU: ...` line's fit), the rest is taken to
  scale with the pixels, and the step is the largest offered Resolution step whose estimate is at
  most 0.9 of the step. At a scale that is not a Resolution row's (Window, Auto, or an upscaler's
  render scale such as 3.02) no row is named: `; the GPU takes 40.0 ms a picture at this render
  scale (2.5x, not a Resolution row's: Window, Auto or an upscaler): a lower Resolution (or
  Upscaling quality) would fit the game's rate at a render scale of 2x or under (...)`. Without a fit line (under 3 timed replays, or the block's invocations not
  spread by a factor of 2, which the fit needs) or with one under R^2 0.80 (the ranked lines' own
  floor, `rd_perf_rank.h`; `fit: R^2 0.79, under 0.80`) no step is named, since a vertex-bound block would
  read as pixels: `; GPU-bound at 3x (the GPU takes 37.7 ms a picture, the step 33.3 ms at 30.0 game
  fps): no resolution hint (fit: not enough spread)`; the reporter's heavy blocks (370k-382k
  invocations) read that way. A hint only: the resolution never changes by itself (the owner's rule).
  The reporter's blocks at 3x: 25.6-25.8 presented fps against 30.0 game fps, 210-218 late skips,
  GPU span 35.5-38.0 ms; the fit `34.4 ms + 0.01 ms a thousand vertex invocations` over 376k
  (R^2 0.05: the invocations hardly varied in that scene, so the slope is small and uncertain; a
  block of play read `3.5 ms + 0.10 ms`, R^2 0.94, over 159k).

## The dump worker, the report's bundle and the clock-back words (issues 123 and 179)

- **Who writes the automatic dumps.** The skin check's capture and the slow-scene
  dump are written by a worker; the cost the game paid for them was the issue 123 run's "the
  game step was late by 818 ms" after the capture and the issue 179 run's resyncs dropping 890 /
  1460 / 841 ms, the file write, the log flush and the zip on the game thread. The game thread now copies the frame (and the tick before) into
  memory (`rd_dump_frame_mem`, `rd_dump_retained_frame_mem`: a memory copy and the wait for the
  render thread every dump has, at most 192 MiB) and hands it to one worker thread
  (`port/platform/dump_auto.c`), which builds the zip, adds the skin check's sidecar, prunes the
  slow zips to the newest three and notes the result; the game thread prints it at its next vsync.
  F12 and the Settings bug-report picture (user actions) are unchanged.
- **The line.** `window: slow-scene dump: 3.1 ms on the game thread, 912 ms on the worker (7234408
  bytes of frame into slow-20261110-120000.zip)` (and `skin-check capture` the same), then the
  existing text line. Read the game-thread figure against the "late by" lines: it is the whole cost
  the game paid. `window: <tag>: zip not written: <why> (...; the .rddump is kept)` keeps the frame
  as a loose file in `logs/`. A job offered while one is written is dropped, never queued:
  `window: slow-scene dump: dropped, the worker is still writing the one before (N dropped so far;
  one dump is written at a time)` (the first 8, then every 100th). The skin check's capture waits
  for the worker instead (once a run). The worker is joined when the window closes; a crash while it
  writes can leave a partly written zip.
- **The bug report brings the run's zips.** The Settings picture's zip also holds the newest three
  of this run's automatic zips that are still on disk (stored, within 12 MiB together) and
  `automatic-captures.txt` naming every one: its size and `included` or why it was left out (`left
  out: gone` for one that could not be read as the report was made: the others still go in). The log
  says the same: `window: bug report: 3 of 5 automatic captures added (...)`, or `no automatic
  capture of this run is still on disk`. The 179 reporter attached the report zip while three
  slow-scene zips stayed on the phone.
- **"the GPU's timestamp clock went back N ms".** The stall line's old words were `begun 20699.4 ms
  before the one before ended`: the first stamp of the stalled replay was 14-36 s before the last
  stamp of the replay before it, about the time since the previous stall (replays 785, 1572, 2021 at
  30 a second are 26 s apart, the figures were 20.7, 26.2, 14.9 s). A replay cannot begin before
  the one before it began, so the clock was not read wrong: the Adreno's timestamp counter was
  restarted at the stall, and the figure was how long it had run since its last restart. The gap is
  now not measured in that case (`rd_perf_gap_step_ex`): the stall line reads `the GPU's timestamp
  clock went back 20699.4 ms since the replay before (a counter restart: no gap to measure)` and the
  log gets `rd: GPU timestamps: the clock went back 20699.4 ms at replay 785 (restart 1 of the run;
  ...)` (first 8, then every 100th). A restart at every stall is more evidence for a power-state
  change of the GPU at the stall (a hypothesis; the kernel nodes are unreadable there).

## The opening's frames in a release candidate

An rc build (`ICO_RC_TOOLS`, on Android alone; [BUILDING.md](../BUILDING.md#release-candidate-tools))
saves frames of the game's opening by itself, because the opening plays for about 80 s before the
title menu and cannot be paused, so the player cannot ask for a bug-report picture there. A release
has none of this. The build's `WINDOW_CAPTURE_DEFAULT` is 0 (the phone's frames are in): the capture is compiled in and does nothing, and the start prints `window: capture: off
(WINDOW_CAPTURE_DEFAULT 0: the opening's frames are not saved by themselves in this build)`; a later
round that needs new frames builds a variant with it 1, which prints the lines below.

- **When.** In the opening alone: `stage_no` 1 with the disc's scene layout in front
  (`ico_region_cur()->layout_scene`: the log's `menu screen 7 -> 55` on the European disc, 51 or 52
  on the others). Each replay's record (`rd_perf_pop`, read on the window's thread in `perf_drain`)
  carries its glow light plan (`RdPerfRecord.glowLight`, the 10 s line's `window: glow: light (every
  scale): N dark, L lamps, K whole`). Three moments, each once a run: **the lamps picture**, the
  first LAMPS picture after at least 60 LAMPS pictures in a row; **the sun picture**, the first WHOLE
  picture after at least 20 in a row (the sun's fans); **the later picture**, the first DARK picture
  after at least 60 DARK pictures in a row counted after the lamps picture was taken. A picture with
  no plan of the same frame as the one before (a later present of that tick) is passed over; of a
  new frame, or a picture outside the opening, it ends the count. The rc logs show about 38 replays
  a second in the opening, so 60 in a row is about 1.6 s.
- **How.** A moment arms the dump; the window's next pump takes it (`window_capture_due` at the top
  of `report_picture_pump`), so the picture that met the moment is drawn as usual and the dump is of
  the last closed frame at that pump. It waits while an earlier picture's presented PNG is still
  owed, and is dropped (to be armed again) if the opening ended first. Dumps are at least 2 s apart,
  counted from the end of the one before; at most 3 a run; a dump that fails is logged and not tried
  again.
- **What is written.** The Settings bug-report picture's dump (`frame_dump(2)`): `frame-<stamp>-
  v<vsync>.zip` in the dumps folder with the frame's `.rddump`, the tick before's `-prev.rddump`,
  the log, the next present's `-blended.rddump` when it is drawn between the ticks, and the
  presented picture (`-present.png`, at most 1920 px wide), added at the next presents as for the
  Settings picture. It does not carry the run's slow-scene or skin-check zips (the Settings
  picture's bundle; Share a bug report sends the newest slow-scene zip itself). The whole-frame PNG
  `frame-<stamp>-v<vsync>.png` and the `-present.png` stay loose in the folder, as for every
  Settings picture. **Share a bug report** sends every zip of the run (up to four).
- **The lines.** Once at the start: `window: capture: on (a release candidate): frames of the opening
  are saved by themselves (a lamps picture, a sun picture, a later picture) into the dumps folder
  and sent with "Share a bug report"`. For each dump, after the Settings picture's own `window: F12
  at vsync ...` and `window: bug report: ...` lines: `window: capture: the lamps picture (dump 1 of 3
  this run, after 60 lamps pictures in a row): frame 1234, frame-20261112-101010-v900.zip` (`the
  sun picture ... after 20 sun pictures (the glow drawn whole) in a row`, `the later picture ...
  after 60 dark pictures in a row after the lamps picture`; the count is the run when the moment was
  met). A dump whose zip is not in the dumps folder: `... frame N not saved (no zip; the lines above
  say why); the capture goes on`. No line names a moment that never came (a run with no WHOLE
  stretch has no sun picture); the 10 s glow line says which plans the run had.
- **Size.** The one phone dump on the build machine (a pause-menu picture,
  `frame-20261111-194104-v9031.zip`) is 5,808,167 bytes: three frames of 15,366,089 bytes each
  (the frame, the tick before, the blended present), a 646,832-byte log and the 5,052,850-byte
  presented picture, 51.8 MB unpacked. The opening's frames are not measured; the same order (about
  6 MB a zip, about 18 MB for three, plus the loose PNGs) is expected. Nothing prunes the dumps
  folder, so each rc run adds its three.
- **Cost.** The dump is the Settings picture's, on the game thread. In that phone's run the dump was
  followed by `the game step was late by 738 ms ... the sound was held back for 648 ms`, and the
  presented picture and the blended frame going into the zip a few presents later by `late by 722
  ms ... 848 ms`: about 1.5 s of hitches a dump, the sound held back with them. The frame saved is
  the one before the hitch, and the next moment cannot be met within 2 s of the dump's end, so no
  saved frame follows a hitch directly.

## The bench in a release candidate

An rc build (`ICO_RC_TOOLS`, on Android alone; [BUILDING.md](../BUILDING.md#release-candidate-tools))
can measure what each part of a picture costs on the phone itself. The phone's 10 s lines cannot:
on a tile-based GPU a pass's timestamps carry deferred work of the passes before it, two app starts
differ by about 1 ms, and the opening's views change every few seconds. Only a whole picture's time
is trustworthy, and only against the same picture in the same run. So the bench keeps a few frames
and draws each again and again, as play draws it, with each candidate change in turn. The build's
`WINDOW_BENCH_DEFAULT` is 1: every rc build runs it with nothing to set, and prints `window: bench:
on (a release candidate): the candidates' bench. Frames kept: ...` (the whole rule in the line); a
variant that sets it to 0 keeps nothing and prints `window: bench: off (WINDOW_BENCH_DEFAULT 0: no
frame is kept or measured in this build)`. A release has none of it (`port/platform/window_bench.c`, `bench_plan.c`,
`port/render/rd_bench_run.c` in the program inside `if(ICO_RC_TOOLS AND ANDROID)` alone;
`port/render/rd_bench.c` in the renderer, linked only by them; the package scripts' string check
looks for the marks `window: bench: ` and `bench: frame ` in a release's program).

- **The frames kept** (`bench_plan.h` `ico_bench_pick_picture`, `window_bench.c` `keep`). In the
  opening (the capture's test: stage 1, the disc's scene layout), from each replay's record: **a lamps
  picture with a shadow volume** and **one without** (a LAMPS picture after more than 60 LAMPS
  pictures in a row, told apart by `RdPerfRecord.noVolumeWith`), **a dark picture** (more than 60
  DARK in a row) and **a sun picture** (more than 20 WHOLE in a row), each once a run. A moment arms
  the keep; the window's next pump copies the frame's dump bytes (`rd_dump_retained_frame_mem`, the
  slow-scene dump's memory copy, on the game thread) while the renderer still holds that frame, and a
  later picture of the same kind moves the arm to its frame. And **the paused picture**: a pause
  menu held for 1 s keeps the last closed frame (the scene with the menu over it; the pause menu is
  not a keep frame), once a run. And four frames of the new game's scenes (`ico_bench_pick_stage`,
  by the European disc's stage numbers mapped onto the disc in play, `ico_region_stage`): **the
  boat** (stage 42): after 600 pictures of the stage, the first whose VU triangles are at least the
  most of any picture of the stage so far (a heavy second); **the hall cutscenes** (stages 43 and
  45): after 60 pictures, the first held frame that draws the statue or a guard (the meshes named
  `sekizo*` and `sinkan*`, `rd_frame_retained_named`: the models the clear cut was seen drawing
  wrong), with `window: bench: frame 9001 of stage 43 draws the statue 60 times and the guards 32
  times: kept for the bench`; **the first room** (stage 3): the first after 300 pictures. While an
  arm waits for a frame the renderer still holds, later pictures of the stage move it (the boat's
  only at nine tenths of the stage's most triangles or more); leaving the stage drops it. And **a
  play picture with the effects** the switches let the game draw, checked on its own commands; an
  arm whose frame left the renderer's ring takes the newest it holds; the first room in play and the
  effects' frame run first and frames the cap leaves unbegun wait for the next pause: all in
  [ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md). At most 12 frames a run, at most
  64 MiB each and 192 MiB held (about 80 MB in practice).
- **When it runs.** The title menu held for 2 s after the opening runs the opening's frames; a pause
  menu held for 1 s runs the paused picture and every scene's frame kept since (the boat, the halls,
  the first room and the play picture with the effects come after New Game, so the first pause
  after them runs them). Nothing else is
  asked of the player: play the opening to the title, start or load a game and pause. It holds the
  screen about 15 s a frame (the timed blocks, then the picture check's 9 s at most), so about 60 s
  at the title and up to about 75 s at the pause, never over 300 s; a tap skips the rest. The bench holds the window's pump while it
  runs (the game steps no tick, the game thread's state is not touched), pauses the sound and the
  watchdog, marks the run's phase as `the bench (a release candidate's measurement)`
  (`ico_diag_set_probe`: a device loss or GPU hang inside it is not counted on the loss ladder), and
  draws a line over the picture: `Measuring the picture (a test build's bench)`, `Measuring the
  picture: frame 2 of 4, 37 %`, `Tap to skip it; the game goes on after it`. A new tap, key or
  button press skips the rest: one whose own moment (the event's timestamp) is half a second or more
  after the bench began (`bench_plan.c` `ico_bench_input_verdict`). A press from before it (the touch
  on the on-screen control that opened the pause), one inside its first half second and a held
  key's repeat are taken and passed over, and said once at its end: `window: bench: 1 press passed
  over, not taken as a skip (the first: a finger down from before the bench, -0.31 s from the start;
  a skip is a new press 0.5 s or more after the start)`; a skip says what it was, `ended (skipped by
  a tap: a tap: a finger down 3.12 s after the start)`. The app leaving the screen, a quit or a size
  change stops it with those events left for the pump. After it every switch is put back, the frames' resources destroyed,
  the pacer moved past the time as for a swapchain rebuilt, and the game goes on at the title or the
  pause.
- **How a frame runs** (`rd_bench_run.c`). The kept bytes are loaded again into the renderer
  (written to `bench-frame.rddump` beside the settings, read by `rd__load_frame`, removed), the frame
  numbered 2^30 + its own (so the game's own records are never taken for the bench's). Its commands
  are classified once by the perf classes' own walk (`rd_bench.c` `rd_bench_classify`). Every
  variant is drawn once untimed (its pipelines and uploads made before any timed replay); Then each
  row runs beside the baseline in 3 alternations of two halves, ABBA ([the paired
  schedule](ANDROID_DIAGNOSTICS_BENCH.md#the-paired-schedule)): a half is W = 2 replays passed over
  after the switch and K = 4 timed ones (the tool's `--bench`: 2 rounds of blocks of W = 1
  and K, a baseline block after every 4), each
  posted one a present as play posts them (`rd__replay_frame_async`, the same passes, pipelines,
  waits and present; no picture between ticks). The present mode is the run's (mailbox and
  uncapped on the Pixel); the bench never rebuilds the swapchain and says the mode. Three baseline
  replays at the end bring the last records in. The whole bench stops at 300 s.
- **What each replay gives** (its `RdPerfRecord`): the picture time (its replay's start less the
  start of the replay before, both of the block: present to present), the GPU span (first stamp to
  last), the render thread's wait for the GPU, the passes, draws and VU triangles executed, and the
  cuts that fired (the glow plan, the no-volume windows taken, the empty composites skipped, the
  volumes merged into SCENE's pass, the crack fills, SCENE presented). A replay that made a pipeline
  or was not presented is left out.
- **The candidates** (`rd_bench.c` `rd_bench_candidates`, the phone's set). The baseline, then the
  release's candidate changes, each switched by the renderer between replays with the threads idle
  and put back after it, and each offered only where it can change something. **Exact** (the picture
  must be the baseline's, so the picture check runs on them): the barrier scopes wide (where the
  device runs the narrow ones: the Pixel's row; the other way, narrow where a device runs wide, is
  never offered, as those scopes lost the device on a Mali-G52 and an Adreno 710; `rhi_bench_scopes`
  sets the Vulkan backend's scopes, which every barrier reads as it is recorded); AURA_WORK's clear
  pended at its first touch (the clear cut, off in the product, the tests' `ICO_RD_CLEAR_DUE`; where
  the clear skip runs and the frame has the aura; `rd__clear_due_bench_force`); the per-pass timing
  stamps the other way (`[dev] perf_passes`: about 25 bottom-of-pipe stamps a picture; `rd__set_perf_passes`); the
  occlusion test the other way (`[dev] cull`, `rd__vis_set_mode`); the two-pass runs each drawn
  whole, not pass by pass (where the device has no dual-source blending and the joins are on,
  `rd__dj_bench_force`), and the descriptor sets bound one a call, not together (Vulkan, where they
  are on, `rhi_bind_join_force`), so one bench run prices each draw join on the phone
  ([VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-two-pass-runs-drawn-pass-by-pass)); the VU passes'
  DrawCBs filled every time, not kept by their inputs (where the memo is on,
  `rd__walk_keep_bench_force`: [RENDER_PERF.md](RENDER_PERF.md#the-walks-cpu)); the shadow levels' tent
  in one pass, not the default two, and their first step with its columns once (where the frame
  has levels above 1x, `rd__shadow_fine_tent_bench_force`, `rd__shadow_fine_step_bench_force`;
  [WORK_BUFFERS.md](WORK_BUFFERS.md#the-shadow-levels-tent-the-empty-skip-and-two-passes)); the crack
  fill's early leave off (every tap of its runs read, the same verdict:
  `rd__crack_bench_early_off`, on a frame with the fog); the crack fill's early test by two gathers
  the other way (where the fill shader's own self-test passed: `rd__crack_bench_gather`); the
  reduction above 1x by `sprite_ps` (not its own entry, where its self-test passed:
  `rd__reduce_hw_force`); the scene without dual-source blending, alone and with each of its three
  ways (a Vulkan device that has the feature:
  [RENDER_PERF.md](RENDER_PERF_2.md#the-scene-without-dual-source-blending-on-the-bench)). **Priced** (they change the picture
  by design and do not ship on; the bench only times them): the shadow levels at the PS2's sizes
  (`rd__shadow_fine_bench_force`, the tests' `ICO_RD_SHADOW_FINE=0`), the shadow levels at the
  scene's scale above the cap of 3 (where the frame's count is above it, as on the Pixel 4 XL's
  3.73 x 3.21: what drawing the shadow at the picture's scale there costs;
  `rd__shadow_fine_uncap_force`, the tests' `ICO_RD_SHADOW_FINE=uncap`), the crack fill off, the crack
  fill's taps off (every fill at a reach of 0, no texel a crack: its pass and copy alone, so the
  fill's cost splits into its taps and the rest; `rd__crack_bench_no_taps`), the present from SCENE,
  and the motion blur's and the softening's cost split (`rd__post_cost_force`: each part taken
  away in a row of its own, two of them exact;
  [RENDER_PERF.md](RENDER_PERF.md#the-benchs-splits-of-the-motion-blur-and-the-softening)). The tests add a fake (`ICO_RD_BENCH_FAKE=1`): marked exact, it knocks the first list
  with actions out at every second application, so the check must catch it in some rounds and not
  all. Each candidate's timed line is followed, after the picture check, by its verdict (below).
- **The lamp frames' undoings** (`rd_bench_pipes.h`, `rd_bench_undo.c`; exact, each, on a frame
  with the lamps' meshes on WORK2): what changed under the lamp scene between two release
  candidates on the PowerVR phone, each undone on the frame so one bench run times each against
  the baseline. The frame's pipelines made again without the driver's pipeline cache (every bind
  whose pipeline is the renderer's cached one for its key binds a pipeline made at the key's first
  bind in the variant, on the drawing thread, from the same description, by `rhi_bench_pipeline`
  with no `VkPipelineCache`: the binaries a start with no cache file compiles), and through the
  cache (a new object of the binary the cache holds: the control), Vulkan alone; the lamps'
  4-sample pipelines alone (`rd__lamps_ms_keys`, in the start-up set since the native draw's live
  check; before it a lamps draw made them at first use on a cache that did not hold them), made at
  first use without the cache, where the 4-sample pass runs; the frame's meshes where the arena
  placed them before its retired spans (every retired span freed at once and the frame's meshes
  let go with the GPU idle, so the next upload places them by first fit in the frame's order; a
  rewrite in its blocks is written in place, the old write; put back, the meshes return to the
  exact places they had and are written there again: the same bytes either way); and the bytes
  the live check holds through the bench held once more and written (the window's count,
  `rd_bench_held_bytes`; the tests' `ICO_RD_BENCH_HELD_MB`), where it holds any. Each variant's
  pipelines are kept for the frame's run (no timed replay makes one) and destroyed with the frame;
  the why's conditions leave them out. After the frame's tables, one line each: `bench: frame 1 |
  the frame's pipelines made again without the driver's cache | made again: 23 pipelines (without
  the driver's cache asked: 0 made through it, 23 without it; 0 failed, 0 keys past the bound) in
  812.4 ms on the drawing thread (the longest 120.3 ms); binds 410: 398 to a pipeline made again,
  12 as they were (12 not the cache's pipeline for their key)` (the lamps' variant adds `, N
  outside the lamps' K keys`); `bench: frame 1 | the frame's meshes where the old arena placed them
  (written in place) | placed by the old arena's rule: 120 meshes (every retired span free at once
  first: 4 spans, 8 KB), 3 in another place than the fix had them (1 in another chunk); put back
  where they were after it 120, not 0; written again in its blocks 0 meshes, 0 in place` (0 in
  another place: the frame's meshes lay where the old arena would have put them, so that variant
  times only the old write); `bench: frame 1 | the live check's held bytes held once more | held
  once more: 80384 KB written of 80384 KB asked (the bytes the live check holds)`.
- **The parts** (`rd_bench_variants`, `rd_replay_tool --bench` alone now). The baseline. Knock-outs, each commands made NOPs in the bench's copy of the
  lists (as `rd_replay_tool --nop`): each list with an action; the shadow volumes' draws; the shadow
  window (its reset, volumes, count and levels); the shadow levels; the shadow composites; the fog
  (and the crack fill it arms); the lamps' set-up (WORK2's clears and the depth fill); the lamps'
  meshes; the glow mask; the blur chain; the glow paste; the glow's other draws; the aura; the
  motion blur; the depth of field; the softening; the reduction (DISPLAY not drawn); the crack fill
  (its switch off); list 0 without its alpha-tested and blended draws; list 0 without its draws over
  a quarter of the picture (the culler's box under the draw's VU matrix). Switches, each the
  renderer's own and put back after it: the no-volume break mode the other way; the open no-volume
  mode (SCENE's pass not ended; its pictures are thrown away); DATE's shared set-up the other way;
  the shadow volumes in a pass of their own; the lamps' pass at 1 sample; the lamps' target at full
  size; the texture filter trilinear against anisotropic; the present from SCENE; the shadow volumes by `sprite_ps` against the stencil-only entry, the glow paste by `fx_frame_ps` against its own entry and the shadow composites by `sprite_ps` against their own entry (each the other way, only where its self-test passed). The shadow chain a draw at a time (not in the parts' sum): the count's draw alone (the levels then read the count as an earlier replay left it), each level, each composite by its source, DATE's stencil set-ups left out, the shadow box off, and the volumes left out with the box off (the composites drawn over the whole picture, every fragment discarded: the volumes' knock-out alone takes the composites with it, as the empty composites are skipped) ([RENDER_POST.md](RENDER_POST.md#the-shadow-composites-by-their-own-entry)). A variant whose
  class has no command in the frame, or whose switch cannot change here, is not run. A part left
  out changes what later passes see (no volumes make the composites empty); each line's executed
  passes, draws and cuts say what ran. What cannot be separated: the count's pass from the
  draw's (its row leaves the draw out, the levels reading the count an earlier replay left), the crack fill from the
  fog (the fog's knock-out takes the fill with it; the fill's own switch takes the fill alone), and
  any part from the passes it ends or begins.
- **The lines** (`bench_plan.c`, `window: bench: ...`). Per frame (the tool's; the window's:
  [paired](ANDROID_DIAGNOSTICS_BENCH.md#the-paired-schedule)): `bench: frame 2 of 4: a lamps
  picture without a shadow volume (frame 1234, 1500 commands, 9000 KB): 31 variants, 2 rounds of 3
  warm-up and 10 timed replays each, a baseline after every 4; present mode mailbox; GPU stamps
  yes` (written after the frame's run: `no` where the baseline's timed replays came back without
  GPU times, `not known (no replay was timed)` where the run ended before any); one line a variant, `bench: frame 2 | without the glow paste | 14 passes, 500 draws, 25000
  triangles | picture 18.00 ms (17.90-18.20, n 20) | GPU 17.00 ms (16.90-17.10) | wait 6.00 ms |
  -2.50 ms against the baselines (rounds -2.40 to -2.60) | removed 1 | cuts: plan lamps, no volume
  0, composites skipped 3, volumes merged 0, crack fills 1, SCENE presented 0` (the delta: the
  variant's block median less the mean of the baseline blocks before and after it, averaged over
  the rounds); the baseline's drift, `bench: frame 2: the baseline over 18 blocks: first 20.10 ms,
  last 20.30 ms, from 19.90 to 20.40 ms (drift 0.50 ms)`; the ranking, `bench: frame 2: what removing
  each part saves (the picture 20.10 ms): without the glow paste 2.50 ms, ...`; and the sum check,
  `bench: frame 2: the lists' savings add up to L ms of the picture's M ms (P %), the parts' (...) to
  Q ms (P %); what neither holds is ...`. Around it: `window: bench: kept a lamps picture with a
  shadow volume: frame 1234, 15366089 bytes, 41.0 ms on the game thread (frame 1 of at most 5 this
  run)`, `window: bench: starts at the title: 4 frames, present mode mailbox; ...` and `window: bench:
  ended (done) after 74.2 s: 4 of 4 frames, 120 of 120 variants with a timed replay; the tables in
  bench-20261113-101010.csv; every switch put back, the game goes on`.
- **The picture check** (`bench_pic.h`, `rd_bench_run.c` `picPhase`). After a frame's timed
  blocks, so no timed replay is touched: rounds of the baseline and of every exact candidate, each
  as one warm-up replay and one replay posted right behind it (submitted while the warm-up may still
  be on the GPU, as play submits); with the threads idle the read replay's DISPLAY target (the
  picture the present scales; the overlay and the present's scaling are left out, and no exact
  candidate changes them) is read back and hashed (64-bit FNV-1a). The baseline's first picture is
  the reference; every later picture, the baseline's own included, is compared with it, and one
  whose bytes differ is compared pixel by pixel for the box and the count. The rounds: up to 24, cut
  from the first round's time to keep the check near 9 s a frame, never under 4. Each variant's
  first difference a run (at most 4 a run) is saved by the window as
  `logs/bench-pictures-<stamp>-<n>.zip`: `frame.rddump` (the kept frame), `baseline.png`,
  `variant.png` and `note.txt` (the variant, the repeat, the box, the hashes); the earlier runs'
  zips are removed at the first save, and **Share a bug report** sends the newest 4. The lines:
  `bench: frame 1: the picture check: 9 rounds of the baseline and 4 exact variants, each picture
  the DISPLAY target 2364x1080 read back after a warm-up replay; the reference hash
  00000000deadbeef` (or `the picture check not run: <why>`); `bench: frame 1 | baseline | the
  baseline against itself: compared 8, differing 0` (a frame that does not reproduce its own picture
  is a driver or ordering fault with no variant involved, or a feedback effect such as the motion
  blur); and per candidate `bench: frame 1 | <name> | candidate: picture 17.40 ms against the
  baseline's 18.00 ms (its quartiles 17.80-18.30; -0.60 ms: outside them, every round the same
  sign), GPU 14.10 ms against 14.70 ms (14.50-14.90; outside) | pictures compared 9, differing 2
  (first at repeat 3, box 100,200-300,400, 5000 pixels; most 6000 pixels)` (a time is outside when
  the candidate's median lies outside the baseline's quartiles and every round's delta has one
  sign: a 0.6 ms claim inside them is not shown by this run; a priced candidate reads `pictures not
  compared (it changes the picture by design)`). A save says `window: bench: frame 1 | <name> | the
  first difference saved in bench-pictures-20261127-101010-1.zip (the frame with it, both pictures
  2364x1080, repeat 3, box 100,200-300,400, 5000 pixels)`, and the run's end line gains `N pictures
  compared and K differing, S differences saved this run`. [REPORT_READING.md](REPORT_READING.md)'s
  section 10 reads them.
- **The check's history.** The targets the frame reads before it writes them (DISPLAY, FEED128)
  are read back before the check and written back before each compared replay: `bench: frame 2 |
  the picture check's history: ...` (`rd_bench_run.c`, `rd_bench_hist_ab`).
- **Why: the condition** (`rd_bench_run.c` `whyPhase`). For each exact variant (the baseline's own
  check included) with a difference, right after the check: its read replays again, 6 rounds a
  factor, with one factor changed at a time (each other exact candidate's switch the frame has: the
  barrier scopes wide, the clear cut, the per-pass stamps, the occlusion test), each picture
  compared with the reference. Said after that variant's verdict, its own verdict first: `bench:
  frame 1 | <name> | why (which condition, 2 differing of 9 as it ran): the condition: the
  barrier scopes wide (not the narrow ones) (it takes the differences to 0); with the barrier
  scopes wide (not the narrow ones): 0 of 6 differ; with the occlusion test on: 2 of 6 differ`
  (a cut list ends in `...`); else `no factor takes the differences to 0: the condition is not
  among them` or `N factors each take the differences to 0: no single condition`. At most the
  exact variants times the factors times 6 rounds of two replays (with 4 exact candidates about
  5 x 3 x 12 = 180 replays, about 4 s at the Pixel's times, only on a frame with a difference); a
  tap skips it with the rest.
  Which pass and draw first differ, and whether the draw's inputs differ: the next two steps
  ([Why: the pass, the draw and its inputs](#why-the-pass-the-draw-and-its-inputs)).
- **What it cannot see.** A replay of a kept frame runs with the game's threads quiet: no game tick
  recording the next frame, no uploads of a new frame's meshes and textures, no picture between
  ticks, the hand-over to the submit thread only the bench's own. A fault that needs the game's live
  timing between those threads does not happen here. Such a case shows as a wrong picture the owner
  sees in play while every exact candidate's line reads `differing 0` on a frame of that scene and
  the baseline reproduces itself; the live picture check ([below](#the-live-picture-check)) is the
  line that measures that gap.
- **The CSV.** The same tables, one row a variant, in `logs/bench-<stamp>.csv` beside the log;
  **Share a bug report** sends the newest (`share_report.c`).
- **How long.** With the candidates (up to 8 variants with the baseline), 2 rounds of blocks of 13
  replays at the Pixel's 18-21 ms: about 6 s a frame timed, plus the picture check's 9 s at most,
  plus each variant's pipelines the first time. At most 150 s.
- **The tool's twin.** `rd_replay_tool <dump> - <setting> --present WxH --bench K` runs the parts'
  loop on a dump (W 1, one round) and checks the picture before and after it (`rd_bench_ab`);
  `--bench-candidates DIR` runs the candidates with the picture check (4 rounds), each variant's
  first difference written as `DIR/bench-f1-v<switch>-ref.png` and `-pic.png` (`rd_bench_pic_ab`: on
  lavapipe every exact candidate's picture is the baseline's, and the tests' fake is caught in some
  rounds, boxed and saved).

## The live picture check

The bench redraws kept frames with the game's threads quiet, so a fault that needs play's own
timing does not happen there. The live picture check compares a picture exactly as play drew it
with the same frame drawn again quietly. It runs in the rc builds with the bench (the same
`WINDOW_BENCH_DEFAULT`, Android alone; `port/platform/window_live.c`, `bench_live.c`,
`port/render/rd_bench_live.c` in the program's rc block alone; `port/render/rd_live_pic.c` in the
renderer, armed only by them); a release has none of it.

- **The picture.** In play (not at the title or a pause), at the spacing below, the window arms
  the next presented picture (`rd_live_pic.h`): a tick's own, or one between ticks, whose blended
  frame (the frame it drew: the tick's commands with the blended payload, scratch meshes and the
  ticks' cameras, as F12's blended dump writes it) is copied as a dump at the picture's record on
  the render thread, so the quiet redraw loads it as an ordinary frame and draws it as drawn (an
  uncapped frame rate presents almost only such pictures); not a keep frame, not one whose replay
  made a pipeline or left a VU draw to the old path. Where the reduction was not drawn (the present
  from SCENE, [RENDER_POST.md](RENDER_POST.md#the-present-from-scene-off-by-default-until-measured)),
  DISPLAY is drawn from SCENE first in the present's list, as a read of DISPLAY gets it (the bytes
  the reduction stores, which the quiet redraw reads too), and the present reads it. Its DISPLAY target (the picture the present scales: the window
  build cannot read the screen's image, so the present's scaling and the overlay are left out) is
  copied into a readback buffer in its present's own list and read when its frame slot's fence has
  been waited for by the replay that reuses it, as the state picture is read: no new wait. Then
  the window copies the frame's dump bytes while the renderer still holds it (the bench's keep).
  What was in flight is kept with it: the gap in numbers' figures of its replay
  ([RENDER_PERF.md](RENDER_PERF.md#the-gap-in-numbers): the picture before running or finished at
  its record and at its hand-over, its writes over a running reader and the time to that reader's
  end), its uploads and the barrier scopes in force. Vulkan only (elsewhere `not offered`).
- **The spacing, from the cost.** A picture costs play the frame's copy on the game thread (the
  bench's keep line reads about 41 ms on the Pixel: a hitch), the picture's copy out of the
  readback on the render thread (about 10 MB) and one texture-to-buffer copy on the GPU. The quiet
  redraw would cost more in play (the threads held and the GPU drained, then a replay and a
  readback: two pictures at least), so it is never made there: it is made at the next title or
  pause, inside the bench's held screen. So the copy's hitch sets the spacing: one picture every 3
  s in a stage's first 10 s (none in its first second, while its pipelines are made), every 30 s
  after, at most 2 taken a stage visit; in a cutscene (the game's cutscene layout) one every 2 s
  from its first second, at most 3 a cutscene. A picture taken counts against those bounds whether
  it is kept or not (the hitch is paid at the take), and a full set does not stop the takes. The
  PowerVR phone's log reads 16 to 27 ms for the bench's keeps of 3.9 to 13.6 MB frames, so a
  cutscene has at most one such hitch every 2 s. Each kept picture's line says what it cost (a
  picture between ticks: its alpha and its blended frame's copy on the render thread).
- **The kept set covers the run** (`bench_live.c` `ico_live_place`). 16 pictures are held until the
  next check. A picture costs its DISPLAY copy (width x height x 4 bytes: 10.2 MB at 2364x1080)
  and its frame's dump (15 KB to 15.3 MB in the PowerVR phone's kept lines), about 26 MB at most
  there, so 16 are about 410 MB at most; the held bytes are bound by 512 MB and by a quarter of the
  phone's free memory read at each keep (128 MB where it cannot be read), both in the kept line.
  When the set is full: a picture of a stage that holds none always takes a place (a picture of
  the stage holding the most gives way; when each stage holds one, the stage kept longest ago
  gives way, so the newest stages are never starved by earlier ones); a picture of a stage that
  holds some takes one from a stage holding two more than it, or else the place of its own
  stage's lowest-ranked picture when it ranks above it. The rank: 8 for a flicker jump's picture
  ([below](#the-flicker-watch)), 4 for mesh ranges written again
  over a running reader (the picture before unfinished), 2 for mesh ranges written again at all
  (the in-flight words' `mesh ranges again N`), 1 for a cutscene, summed; a tie gives way oldest
  first. The stages seen in play since the last check are followed, and why one holds no picture
  (none taken there: under 1 s of play in it; its armed picture passed over until play left it;
  its frame let go by the renderer before its copy; over the held bytes' bound; given way to a later stage's;
  taken for a flicker jump and let go).
- **The quiet redraw** (`rd_bench_live.c`). At the title or pause, after the bench's frames and
  inside its cap (and at most 40 s of its own: a fixed bound, not one that grows with the pictures
  held), the pictures are taken in the check's order (`ico_live_order`: each stage's best first,
  the stage taken most recently first, then the rest by rank), so the bound cuts the stages'
  second pictures before any stage's first. Each picture's frame is loaded again and drawn
  three times, each time with the render and submit threads idle and the GPU drained first, posted
  alone, its DISPLAY read back. The first follows another frame, the next two the frame itself.
  Before each of them (and before every other redraw of that picture: the why's, the native
  draw's, the reference's, the bisect's) the **held targets' bytes** its picture read are written
  back (`rd_live_held.c`): a picture between ticks after its tick's first starts from `FEED_HELD`
  (the aura's `FEED128` as that first picture found it; also `DISPLAY_HELD`, `WORK3_HELD`,
  `PRE_HELD`), and a tick's first picture copies `FEED128` into `FEED_HELD` at its head and reads
  `FEED128` as the picture before left it. A frame's dump carries no target's bytes, so without
  them every quiet redraw reads whatever those targets hold at the check (a release candidate's
  phone: the aura's bottom 8 rows of 1080, the rows whose paste reaches `FEED128`'s rows
  112-127, `rd_aura_paste.c`, differed in 6 of 11 pictures). They are copied in the picture's
  present's list beside DISPLAY, after every scene list of the picture: no command of the frame
  after its head writes them, so the copy holds the bytes play's picture read (`FEED_HELD`: W / 4
  x 128 texels, 106 KB at 848 GS columns, one GPU copy and one memory copy out at the slot's
  recycle, counted in the held bytes' bound and named in the `kept picture` line: `; 1 held
  target's bytes kept with it (FEED_HELD first, 106 KB, 0.03 ms copying them out)`). At the
  check they are written into the held target (and, for a tick's first picture, into the target
  its head copy reads) at the head of every replay while the picture is checked: `bench: live N
  | written back before each quiet redraw: 1 held target's bytes its picture read (FEED_HELD
  212x128, 106 KB in all)`. Then the first against the second differing means the picture
  depends on the picture before through a target that was not kept, named (`bench: live N |
  carried from the picture before, not kept: WORK0`): not compared; the second against the third
  differing means the frame does not reproduce its own picture: not compared; a picture whose
  held bytes could not be kept or written back (a held target written after the frame reads it,
  a target made again, the memory) is not compared, with `bench: live N | the held target it
  reads: FEED_HELD, at list 0 command 0, before any command of the frame writes it; its bytes not
  written back: <why>`; else the second against the live picture, byte for byte, with the box
  and count of the pixels that differ.
- **A difference** is saved as a `bench-pictures-*.zip` (the frame, the quiet redraw as
  `baseline.png`, the live picture as `variant.png`, a note; at most 2 a run, within the bench's 4,
  sent by **Share a bug report**) and its why is run: the condition, each exact candidate's switch
  and the frame posted right behind a picture still on the GPU, 3 rounds each, every redraw against
  the live picture: a condition whose redraw is the live picture is named; none means the
  difference needs the live timing (the game's threads, a new frame's uploads, the pictures between
  ticks) that a quiet redraw does not have.
- **The native draw against the reference** ([NATIVE_DRAW.md](NATIVE_DRAW.md#the-live-check-against-the-reference)).
  Where the native draw is on, each picture's frame is drawn once more quietly with the native draw
  held for every command (the reference path), and the live picture and the native quiet redraw
  are held to the native draw's gate against it, both redraws from the held bytes written back
  (the native quiet redraw alone where they could not be, both redraws reading the same stale
  bytes; neither for a picture that depends on the picture before through a target not kept,
  whose every redraw starts from what the one before it left). A
  picture outside it is saved as above
  (`baseline.png` the reference, `variant.png` the live picture; at most 2 a run) and, where the
  native quiet redraw is outside it too, bisected quietly down to one command (at most 12 redraws,
  each with the threads idle and the GPU drained, never in play), whose mesh, kind, code, form and
  gate numbers are logged.
- **The lines.** At the start: `window: bench: live check: on (a release candidate): ...` (the
  rule above in the line). A kept picture: `window: bench: live check: kept picture 7 of at most
  16: frame 1234 (stage 43, a cutscene, replay 5678), 2364x1080, read 2 pictures later (35.1 ms
  after its record); 3.20 ms on the render thread copying it out, 41.0 ms on the game thread for
  the frame's 8123456 bytes; rank 7, in place of frame 1100's (stage 43, rank 1): it ranks above
  its stage's lowest-ranked picture; held 118 MB of at most 512 MB (the phone's free memory 2853
  MB); in flight: the picture before running on the GPU at its record and running on the GPU at
  its hand-over; uploads 1200 KB (mesh ranges again 3, 48 KB, over a running reader, its end 2.10
  ms after the write's submission; textures in place 0; the VU record written); the barrier scopes
  narrow` (the `in place of` part only where it took a place; its reason one of `its stage held
  none, so a picture of the stage holding the most gave way (when each holds one, the stage kept
  longest ago)`, `a stage holding two more pictures than its stage gave one up`, `it ranks above
  its stage's lowest-ranked picture`); one not kept: `window: bench: live check: the picture of
  frame N not kept: <why> (N so far)`, the why one of `the renderer has let its frame go or
  could not copy it`, `over the held bytes' bound`, `its stage's pictures held rank as high and
  the places are full`. At the run: `window: bench: live check: 3 pictures kept in play, each drawn again quietly
  ...`, per picture `window: bench: live 1 of 3: frame 1234 (stage 43, replay 5678, 2364x1080):
  the same bytes as its quiet redraw; in flight: ...` (or `differs from its quiet redraw: box
  x0,y0-x1,y1, P pixels`, or one of the `not compared: ...` reasons), a difference's `window:
  bench: live 1 | why (which condition gives the live picture, 3 rounds each): none of them gives
  the live picture: ...; the barrier scopes wide (not the narrow ones): 0 of 3 the live picture;
  ...; posted right behind a picture still on the GPU: 0 of 3 the live picture` and its
  save line, and the end, `window: bench: live check: done: 3 of 3 compared (2 the same, 1
  differing), 0 not compared, 1 differences saved; stages with a picture checked: 43, 41, 1; seen
  with none: 2 (its picture gave way to a later stage's: more stages than the 16 places), 42 (its
  pictures not reached before the check's end: stopped at the bench's time cap), 44 (no picture
  taken there: under 1 s of play in it, or none could be armed)` (the stages in the check's order;
  `seen with none: none` when every stage seen holds a picture checked; the other reasons `its
  armed picture was passed over`, `its picture was taken but the renderer had let its frame go`, `its
  picture was over the held bytes' bound`, `its picture, taken for a flicker jump, was let go (the
  jump did not return, or the picture came after its return)`). A check with no picture held is not run, and its
  stages stay followed until the next one. [REPORT_READING.md](REPORT_READING.md)'s section 10
  reads them.
- **The tool's twin.** `rd_replay_tool <dump> - <setting> --present WxH --render-thread on
  --live-check DIR` posts the frame six times back to back with the threads on, takes the live
  picture of one and compares it with the quiet redraws, a difference written as
  `DIR/live-f1-quiet.png` and `-live.png`. `rd_live_pic_ab`: on lavapipe the live picture is the
  quiet redraw's bytes, and the tests' fake (`ICO_RD_LIVE_FAKE=1`: a 16x16 block of the live
  picture inverted at a third of its width and height) is caught with exactly that box, saved,
  and its why names no condition. `rd_live_held_ab`: the tests' held sequence (`ICO_RD_LIVE_HELD`=`held`,
  `carried`, with `-skip` or `-wrong`): the frame given a tick's head copy and, at list 12's end,
  `FEED_HELD` copied into DISPLAY (so the picture shows the held bytes whatever the scene draws),
  its held input written with a pattern before the posts and the inverted pattern after the
  picture. The test first holds the dependence itself (the picture with the inverted pattern
  differs from the live one in at least half the copied pixels), then: with the bytes kept and
  written back the quiet redraw is the live picture byte for byte, with none written back or
  another sample's it differs.

## The flicker watch

The live picture check samples one picture every few seconds, so a fault that lasts a few
pictures is almost never among the kept ones, and nothing is logged when it happens (a release
candidate's phone showed a couple of the knight's triangles missing for a few pictures in
the cutscene of stage 43, with the native draw on, and no kept picture held it). The flicker
watch looks at every presented picture of play in the rc builds, logs each fault-shaped
change the moment it is known, and arms the live check's picture for it, so the check at the
next pause judges a picture taken inside the fault (`port/render/rd_live_flick.c`, the rule
`port/platform/flick_watch.c`, the window's side in `port/platform/window_live.c`).

- **The picture, read on the GPU.** At the end of each presented picture's scene list
  (`rd_submit.c`, before the present's own list, so it never waits for the window's image),
  DISPLAY (Full pixel's guard columns left out, as the live picture) is read in one render pass
  straight into the tile target, one texel a tile (`flick_tiles_ps` in `blit.hlsl`, behind
  `blit_vs`; in the rc program its module and pipeline are made with the start-up set, so
  nothing compiles in play; in `rd_replay_tool` on the watch's first picture; never in a
  release program): each
  tile is the mean of 4 x 4 bilinear taps on a fixed grid, each tap the mean of the 2 x 2
  texels from an even texel (`ico_flick_tap` places the same taps on the CPU). The grid has
  16 rows of square tiles (35 x 16 at 2364x1080, tiles of 67.5 pixels; 8 to 40 columns), so a
  tile is the same share of the screen at every resolution. A picture costs, by construction,
  one pass that stores the tile target's bytes (2240 at 2364x1080, at most 2560), reads 35840
  texels of DISPLAY's 2.55 million (at most 40960 at any size), one fragment a tile, and a
  copy of the 2240 bytes into the frame slot's readback, read at that slot's recycle, the live
  check's own place: no wait. DISPLAY is left in the shader-read state the present's blit
  wants. Where the reduction was not drawn and the present samples SCENE
  ([RENDER_POST.md](RENDER_POST.md#the-present-from-scene-off-by-default-until-measured)),
  the same pass reads SCENE as the present does: the same tiles and taps over DISPLAY's place,
  each tap moved by the whole offset and put through the reduction's steps (the same texels a
  picture); the 10 s line counts the pictures read from each. The 10 s line carries the pass's own counters (the RHI's traffic counters around it,
  a picture: passes, draws, bytes stored and loaded, texels read) and its GPU time by the
  device's per-pass timing (its own piece, with the piece before it beside it, since a
  tile-based GPU can book one's work to the other). The first form of the watch, two box
  passes (DISPLAY read whole into 280 x 128 texels, then 35 x 16), cost the PowerVR phone 4 to
  7 ms of GPU a picture: its per-pass timing booked it to the reduction just before (1.1 to 1.3
  ms a picture before the watch, 5.6 to 7.8 with it, at the same 1 pass and 9.7 MB stored,
  DISPLAY's own 2366 x 1080 store), and the watch's own piece read 0.1 to 1.4 ms. On the render
  thread the rule (measured and logged a picture) and the 2.2 KB read. Vulkan only.
- **The rule** (`flick_watch.h`), per tile and colour channel over the last 16 pictures, from
  first principles: a few triangles that vanish and come back are a tile mean that steps one
  way and, a few pictures later, steps back to exactly where it was, while its surroundings do
  not move; camera motion moves every tile, a cut does not come back, a fade ramps, a moving
  thing moves its neighbours. Every step is taken beside the picture's own (less the median
  tile's step in that channel: a fade or a drift of the whole picture moves every tile alike).
  A jump, at its first picture s: a step of at least 6 levels plus twice the motion (the median
  size of the last 8 steps) of the tile and its eight neighbours, and that motion at most 1
  level a picture: the tile and its surroundings were still; in 1 to an eighth of the tiles
  while the median tile stepped at most 2 levels. An event, k pictures later (1 to 8): a
  pending jump at s, its tiles' newest step the other way, the smaller of the two still the
  jump's size, back to within 2 levels of the value before s, and every step between at most 2
  levels (the patch stayed as it was while missing); no tile beside them stepping by 6 or more
  at one edge alone (a spark crossing a tile a picture makes its neighbour jump as it enters
  it). So an event's first picture is always a jump, whose picture was asked for there. The
  shortest k is the event. Where the median tile moved more than 2 levels no tile is looked at
  (no event can end there), and a change over the whole picture that comes back (a lightning
  flash, a flash cut, a fade out and in) is counted as a whole-picture change, never an event.
  What the rule leaves out is counted on the 10 s line: pictures with a jump-sized step on a
  moving tile, and returns that came back the other way but not to where they were.
- **The smallest fault every placement shows.** A patch of 19 x 19 pixels at 2364x1080 covers
  one tap's four texels whole wherever it lies (the taps' largest gap is 18 texels), which
  moves its tile by its contrast over 16: 96 levels in one channel give the 6 of the rule on a
  still tile (8 on a tile moving 1 level a picture). `flick_watch_test` sweeps it over every
  offset of two tiles each way, and shows that 18 pixels at full contrast can move no tile by
  6. A larger or brighter patch moves more; a smaller one only where it covers a tap.
- **Where the numbers come from.** The jump of 6 levels: the native draw's planted fault on
  the PowerVR phone's frame (fx-drops-4657 at 2364x1080, 37475 pixels wrong) moves its largest
  tile by 17 levels as a full box mean, 9 tiles by 6 or more, and through the taps by 22, 10
  tiles by 6 or more, so 6 sees it with room; against that, the game's opening (PCSX2's
  pictures of it, 6 ticks apart) moves the median tile 4 levels a step and the 90th percentile
  tile 19, about 0.3 and 1.3 a picture at the phone's 2.2 to 2.6 pictures a tick (stage 43: 65
  to 79 pictures a second against the game's 30). The median tile's 2 levels: that 0.3 a
  picture with a margin of six. The 8 pictures: "a few frames" at those rates is up to about
  three ticks. The stillness (1 level) and the exact return (2 levels, the two roundings):
  the 94 events of a release candidate's run through the opening on the PowerVR phone, which
  showed nothing wrong to its owner: 1 or 2 tiles of cutscenes and the title, jumps of 8 to 50
  levels on tiles whose own motion was up to 4 levels a picture, back after 1 to 4 pictures,
  every jump of the eight printed at a tick's first picture; under the first rule's return
  (to within half the jump) and its motion allowance a moving or changing patch passed.
- **The keep.** A jump arms the live check's picture (`rd_live_pic.h`) when the watch's
  pictures held and armed are under 4, its stage visit has armed fewer than 2 (a jump that does
  not return gives its arm back), the last arm was 5 s or more ago and the live check's copy
  is free; the copy is a hitch, so these bound it to one every 5 s at most. The jump's first
  picture is read two pictures late, so the picture taken is the jump's third: a fault of three
  pictures or more shows in it, a shorter one is over first (its event line says it lasted N
  pictures). The window keeps it at rank 8 (above every other mark), and lets it go when the
  jump does not return within 8 pictures or the picture came after the jump's last picture. At
  the check (the pause or the title) the event's picture is drawn again quietly as every kept
  picture is, with the native draw against the reference and its bisect where it applies. An
  event therefore ends with its picture kept and a verdict at the check, or its line says why
  not: shorter than three pictures, the bound that held its arm back (the arm that did, by its
  replay), its picture not taken in time, or not held by the live check (its keep line says
  why). Under the first rule a run through the opening had 94 events and none kept: the arms
  went to jumps that never came back (32 of 41 jumps in one stage 43 block), the events found
  their arm spent or 5 s from the last, and most events' first pictures had not passed the
  jump's stricter test.
- **What it cannot see.** A fault that does not come back within 8 pictures, or lasts until a
  change that is not a return (a triangle missing from a tick's first picture until the next
  tick, whose own change hides the return); a fault under a tile's sensitivity (above); a fault
  on a moving tile or beside one (more than 1 level a picture: an animated character, a pan
  the median tile does not show), while most of the picture moves (a pan, a fade), or over
  more than an eighth of the tiles (a whole-picture change); one or two pictures long (the
  event is logged, its picture comes after it); and the pictures not watched (the title, a
  pause, a menu, the bench's replays, DISPLAY not drawn, the first picture after any of them).
- **What it may flag wrongly.** The game's own short changes in place on a still picture: a
  lightning bolt, a muzzle flash, a light that blinks a tick or two where it is, the vision's
  noise in stage 40. The event line says where the jump and the return fall against the
  ticks: at a tick's first picture, half way between two ticks (where a 2D draw of one tick
  switches), or inside one tick pair (an in-between picture is a continuous function of its
  alpha there, so no change of the game's begins there). The pause's verdict is the judge: the
  same bytes as its quiet redraw and inside the native gate means the frame drew it so.
- **An exact count instead: not built.** A per-draw count that the two paths share (Vulkan's
  pipeline statistics of primitives leaving the clipper or fragments) would need no picture
  analysis, but the start lines `rhi_vk: pipeline statistics: ...` read `not offered` on the PowerVR
  D-Series DXT-48-1536, the Mali-G52 MC2 and the Apple A17 Pro (offered on Adreno, AMD and
  llvmpipe), so it cannot run where the fault was seen. Occlusion counts are offered but are
  not invariant between pictures of one tick pair (the geometry moves with alpha), and at the
  pause the gate already compares the two paths' pixels.
- **A release has none of it.** `rd_live_flick.c` and `flick_watch.c` are in the renderer's
  static library, reached only through the hooks `rd_live_pic.c` holds (a pointer that
  `rd_live_flick_on` alone sets: the rc program's window and `rd_replay_tool`), so a release
  program links neither and its pictures meet three tests of an unset pointer; its shader's
  blob is in the embedded table but never made (`rd__gpu_init` leaves `RD_FS_FLICK_TILES`
  alone outside the rc program); the frame-window fault of `rd_native.c` is the tests' and off unless the tool sets
  it. `tools/check_rc_text.py`'s
  absent check looks for the watch's line mark (`flicker watch: `) in every release program
  (`rc_tools_binary`).
- **The lines.** At the first picture of play: `window: flicker watch: on (a release
  candidate): ...` (the pass, the rule and the bounds in the line). Each event (the first 32 a
  run, then every 100th): `window: flicker watch: event 2: frame 4567 (replay 8910, stage 43, a
  cutscene), tiles 16,6-20,11 of 35x16 (pixels 1080,405-1350,742 of 2364x1080), 20 tiles, a
  jump of 17 levels (their own motion at most 0 levels a picture), back after 3 pictures
  (replay 8913); its jump inside one tick pair (no change of the game's begins there), its
  return at a tick's first picture; its picture: kept (replay 8912, in the jump: the picture
  shows it) (2 events said so far)`, the picture part one of `kept (...)`, `taken at replay N,
  after the jump's last picture (let go)` with ` (it lasted 2 pictures: its picture is drawn 2
  pictures after its first, when the readback shows the jump)` for a short one, `armed at
  replay N, not taken within 12 pictures (<the live check's last pass reason>)`, `not armed:
  <the bound>` with ` (replay N's, 5 s apart)` for the spacing. Every stage visit's events, at
  the visit's end and before a check: `window: flicker watch: stage 43's visit: 61 events:
  jumps of 8 to 50 levels, 2 tiles at most, back after 1 to 4 pictures, their own motion at
  most 4 levels a picture; their jumps at a tick's first picture 61, half way between ticks 0,
  inside one tick pair 0; their pictures: 0 kept in the jump, 12 let go (5 of the events
  shorter than 3 pictures), 49 not armed, 0 armed and not taken`. Every 10 s in play:
  `window: flicker watch in 10.0 s: 812 pictures watched (35x16 tiles, 2240 bytes read back a
  picture, 0.020 ms of the render thread a picture), 3 not watched; 2 jumps (1 armed, 1 past
  the bounds), 1 events, 1 pictures kept in the jump, 0 let go, 1 jumps that did not return, 0
  whole-picture changes, 0 things that moved across the tiles; left out: 4 pictures with a
  jump on a moving tile, 1 returns not exact; 0 events shorter than 3 pictures; its pass a
  picture: 1.0 render passes, 1.0 draws, 2240 bytes stored, 0 loaded, 35840 texels read (of
  DISPLAY 800 pictures, of SCENE through the reduction's steps 12); on the GPU 0.031 ms measured (the device's per-pass timing over 40 timed pictures; the piece
  before it, reduction 2366x1080, 1.210 ms)` (or `not measured (...)` without a timed
  picture). The kept line reads `(stage 43, a cutscene, a flicker jump's, replay 8912)`; a
  let-go picture `the picture of frame N not kept: taken for a flicker jump that did not
  return: let go`. At the check, after the picture's own lines: `bench: live 1 | flicker
  event: event 2: ...; its picture against its quiet redraw: the same bytes (the frame draws
  it so) | differs: box x0,y0-x1,y1, P pixels (play's timing drew it) | not compared (<why>);
  the native draw against the reference path: inside the gate | OUTSIDE the gate in the live
  picture alone (its quiet redraw holds it: the difference needs play's timing) | OUTSIDE the
  gate in its quiet redraw too: the command: list 0 command 636, ...`, and the end line gains
  `; flicker events: 3 seen in play, 2 with a picture kept, 2 with a verdict`. The differing
  pairs are saved into the Share zip as every live check's are.
  [REPORT_READING.md](REPORT_READING.md)'s section 10 reads them.
- **Tests.** `flick_watch` (`port/platform/test/flick_watch_test.c`): made-up sequences of
  tile means at 35 x 16: a jump and return fires with its box, size, length and jump, also in
  a drift of the whole picture; steady motion of a part of the picture, a moving edge, a cut, a
  flash cut, a fade, lightning over the picture or its sky and a spark crossing the tiles do
  not; a bolt and a muzzle flash fire and are placed against the ticks; every threshold's edge
  (the jump, the stillness of the tile and of its neighbours, the exact return, the plateau,
  the locality, the median tile, the length); 1000 pictures through the ring; a picture not
  watched; the taps inside their tiles for 11 sizes with and without the guard column, the
  texels and bytes a picture, the smallest patch's sweep, and a fault drawn into pictures and
  read through the taps (a 60-pixel patch and the 19-pixel one at 96 levels) firing; the words.
  `flick_watch_mutant`: the same checks over the rule built without its return
  (`ICO_FLICK_MUTANT_NO_RETURN`) pass only when the checks the return decides fail.
  `rd_flick_ab` (`port/render/test/rd_flick_ab.cmake`): `rd_replay_tool --render-thread on
  --live-check DIR` with `ICO_RD_LIVE_FLICK=fault` or `clean` posts fx-drops-4657 21 times at
  the phone's setting with the native draw on; with the native draw's fault (a native draw of
  64 triangles or more draws nothing) in pictures 7 to 9 alone, by frame number so the kept
  picture's quiet redraws carry it, one event at the fault's first frame, back after 3, its
  picture kept inside the jump, the verdict naming the command, the pair saved and the end
  line's counts; without it no jump; the fault again with `ICO_RD_PRESENT_SCENE=1`: more than
  half the pictures read from SCENE and the fault caught alike (none from SCENE in the other
  two); all at 35 x 16 tiles and 2240 bytes a picture, the pass one render pass and one draw a
  picture storing 2240 bytes, loading none and reading 35840 texels.

## The cut watch

A side of the picture wrong for a few pictures at a cut, which the flicker watch leaves out,
and the release candidate's bisect of this release's changes: [ANDROID_DIAGNOSTICS_CUTS.md](ANDROID_DIAGNOSTICS_CUTS.md).

## Why: the pass, the draw and its inputs

Two runs of a kept frame are compared (`port/render/rd_bench_why.c`): A, the baseline (the
live check: its quiet redraw) and B, the variant that differed (the live check: the condition
that gave the live picture). They run in the bench's why for at most 3 variants a frame, each in
its own time budget (below), after the condition step, and in the live check where a condition gave the live picture;
a tap skips them. The tests' fake that knocks a list out at every second application is left
out (no two runs of it are alike).

- **Does it come back.** Both drawn whole, one at a time with the threads idle and the GPU
  drained, 3 times; when they never differ, each posted right behind a whole replay of its own
  still on the GPU, 3 times. Neither: `<head>where: the difference did not come back ...: it
  needs the timing it was seen with`.
- **Step 1, where.** The replay's pass window (the loss bisect's: passes 1 .. k drawn, the walk
  stopped at pass k + 1) for k = 1, 2, ...: each run's pass k's own target read back and hashed;
  a pass with no target of its own (the VU pre-pass) is passed over. The first pass whose target
  differs; inside it the draw window halved on its draw count (a pass already different before its
  first draw says so). The draw is named from the frame: the model (the mesh's name), or a
  sprite's command and texture, and its pipeline key: `<head>where (A baseline, B <name>; each
  drawn one at a time with the GPU drained): pass 9 of 41, list 0, pipeline ..., 812 draws
  differs first, its draw 37 of 812 first: the model sinkan_a_model (list 0 command 1234, a
  skinned draw, 2310 indices), pipeline ...`.
- **Step 2, inputs.** For that draw in both runs: its mesh range's upload in the replay (its bytes
  in the upload ring, the source of the arena's copy), its texture (read back), its uniform
  block (the VuCB the CPU wrote), the depth before it (read back; not where the store plan drops
  that depth, since a read keeps its stores from then on), its pipeline. The arena's and the VU
  record's device bytes are not read back: their buffers are made without the copy-source use,
  and adding it would change what the GPU is given in play. An input that differs is named with
  what wrote it and, for an upload, when it was submitted against the picture before's end (the
  gap in numbers' figures, [RENDER_PERF.md](RENDER_PERF.md#the-gap-in-numbers)); a pipeline that
  differs is said so; equal inputs with a different output: `the driver executed equal inputs
  differently`. Back to back adds `the condition: it differs only when posted right behind a
  picture still on the GPU`.
- **Bound.** At most 4 x 3 + 7 + 2N + 2 log2(D) probes (N passes, D draws in the pass), a probe
  one replay one at a time and two back to back, each with its readbacks. The steps size their own
  time budget from the time their replays took so far (the worst case of probes left, half as much
  again and 2 s), at most 120 s, and say when it is spent; the bench goes on. A first difference
  in pass 33 of a 2000-draw pass back to back: about 220 replays, 2 s on a Pixel (8 ms a
  picture), 24 s on a Mali-G52 (90 ms), 90 s on lavapipe at 2364x1080.
- **Tests.** `rd_why_ab`: planted faults (`ICO_RD_WHY_FAKE=upload|state|overlap`,
  `port/render/rd_why_fake.c`) on a mesh drawn once, on the picture, that the draws after it
  cover least (its box through its draw's matrix against theirs): a corrupted upload (its
  positions four times as far from the model's origin), one draw's blend made subtractive, and
  the corrupted upload only when the picture before is unfinished (planted, not timed: every
  replay after the first since the bench drained the GPU counts as posted behind one);
  the steps must name the pass and draw of that mesh and the upload, the pipeline or the condition.

## The test build for one report

Issue 179's test build (the `diag179` package variant) is described in
[ANDROID_DIAGNOSTICS_TEST_BUILD.md](ANDROID_DIAGNOSTICS_TEST_BUILD.md#the-test-build-for-one-report).

## Issue 123's present stalls: what the mechanisms predict

The reporter's run (Adreno 740, Qualcomm's own driver, Frame rate Original, a 120 Hz display that
never changed) has seven presents of 336-344 ms inside `vkQueuePresentKHR`, 5-69 s apart; the
run before (Frame rate Uncapped, a 37 ms GPU span) one of 404 ms in 150 s. What the two logs
settle:

- **The GPU completed nothing for the whole stall.** After every stall the next replay's wait for
  GPU completion (`fence` in the after line) is the stall's own length (341.4, 344.0, 340.9, 341.6,
  338.8, 337.1, 337.9 ms; 405.5 in the earlier run), while the present call held the submit
  thread: two threads blocked on the GPU for the same time. The swapchain lock and the surface poll
  were 0.0 ms and the display's image was free in every picture. So it is not the present queue
  alone (a display that holds buffers would leave the GPU completing work) and not a wait of the
  port's own around the present.
- **The GPU's timestamp counter restarted between two replays.** In six of the seven stalls the
  stalled replay's first stamp is earlier than the replay before's first (the restart words); its
  whole span is coherent, so the restart came before the stalled replay's first command, after
  the replay before's last. Its commands ran (all its stamps were written): none were dropped.
- **The clock was low after it.** Five stalled replays ran 85-91 ms against 27.5 (every pass
  about 3x), one ran 72 ms, and replay 1572 ran 30.9 ms (normal): the 3x is not universal; the
  replays after ran 30-71 ms, then normal.
- **The stall's length is nearly constant** (336-344 ms in one run whatever the content), which
  points at a timeout or a fixed recovery cost in the driver more than at work.
- **No device loss and no error**, and stalls never came 3 in 3 s.

Candidate mechanisms, against those facts:

1. **Slumber (the kernel driver's idle power-down).** The driver re-arms an idle timer each time
   the GPU goes idle and powers the GPU down when it expires; the default is 80 ms
   (`QCOM_KGSL_IDLE_TIMEOUT`). A wake starts the clocks low and the counter restarts (the counter
   is in the GX power domain, below). It needs the GPU idle 80 ms. At 30 pictures a second the
   replays were 33 ms apart in every stalled block but the first (replay 785 came after the 818 ms
   step of the skin check's dump), so slumber explains at most the first stall, and a wake is
   milliseconds, not 340. The new `the replay before began N ms earlier` figure settles it per
   stall: under 80 ms the GPU cannot have idled 80 ms.
2. **Inter-frame power collapse (IFPC).** The GMU collapses the GX domain between frames after a
   hysteresis of tens to hundreds of microseconds, well inside the 6 ms the GPU idles before almost
   every replay, so by those values it would happen on ordinary frames too, without a stall or
   a counter restart; a stall is not simply an IFPC. A failed or
   slow IFPC exit that the driver recovers from would look like mechanism 3.
3. **A GPU fault or hang and the driver's reset and replay.** Qualcomm's hardware-scheduler path
   restarts the GMU and the GPU and resubmits the in-flight submissions; a context that is not
   invalidated sees no error; the older dispatcher invalidated a context only after 3 recoveries
   in 3 s. This fits every fact: the GPU completes nothing for a fixed time (detection, snapshot,
   restart), the counter restarts (the GX domain is power-cycled), the replayed work runs at the
   restart's low clock, nothing is lost, no error. It is the best fit and it is not proven: the
   reset count is in the kernel's sysfs, which the app cannot read on that phone (EACCES), and the
   device offers no fault report (`VK_EXT_device_fault` not offered, the log's loss diagnostics
   line). What faulted is not known; the skin check's bone block that the GPU copied differently
   from the CPU's bytes in the first stall's replay is the one sign of a fault in the port's own
   work, and it was seen once.
4. **The present path (the window's buffer queue).** By default a Vulkan producer on Android is
   throttled at the present until the consumer has done with the buffer before; that makes a
   present wait for earlier work, which is what the 340 ms is, but it does not restart the GPU's
   counter or hold the GPU's other completions. Killed as the cause; it is how the stall reaches
   the present.
5. **Something the port submits around the present.** Killed by the split (lock 0.0, poll 0.0,
   call 340) and by the render thread's fence wait of the same length.

What the next log will say on its own (`present stalls:` per block, `present stalls this run:` at
exit, [DISPLAY.md](DISPLAY.md#the-refresh-rate-and-the-frame-rate-pin)): per stall the CPU-side
interval since the replay before (mechanism 1 needs 80 ms or more), the time the present held
past the replay's GPU span (mechanism 3: about the stall's length; mechanism 1: a few ms) and
whether the counter restarted, the display's rate, and at exit the counts of each kind and the
stalls a minute by display rate and by the block's GPU span band. Not done: a check that the
picture after a stall is the right picture (the skin check is the only GPU-side content check)
and the kernel's reset count (unreadable).

Sources: the kernel driver's idle timeout default (`QCOM_KGSL_IDLE_TIMEOUT` 80; `idle_timer`
re-armed with `jiffies + interval_timeout` when the GPU goes idle): Qualcomm's graphics-kernel
`kgsl_pwrctrl` in vendor trees, e.g.
https://git.evolution-x.org/Evolution-X-Devices/kernel_oneplus_8750-modules/src/branch/bka/qcom/opensource/graphics-kernel/kgsl_pwrctrl.h;
the counter's power domain: "CP_ALWAYS_ON counter falls under GX domain which is collapsed during
IFPC" (drm/msm "Switch to GMU AO counter",
https://lkml.indiana.edu/hypermail/linux/kernel/2507.2/09476.html); the IFPC hysteresis (about
78 us on a6xx, `GMU_PWR_COL_HYST`; about 300 us for the long hysteresis on a6xx-a8xx, drm/msm "Add
support for IFPC", https://lkml.indiana.edu/hypermail/linux/kernel/2507.2/09496.html); the reset
and replay ("Restart the gmu and gpu" and replay in-flight commands, `a6xx_hwsched_reset_replay` /
`gen7_hwsched_reset_replay`, Qualcomm graphics-kernel `adreno_gen7_hwsched.h`; resubmission after
hwsched recovery,
https://gitlab.e.foundation/e/devices/android_kernel_fairphone_fp5/-/commit/44ed382d7f42d2b8da5ef5850a12e80a5fff5e5a);
the fault throttle (3 recoveries in 3000 ms, the older `adreno_dispatch.c`,
https://android.googlesource.com/kernel/msm/+/4b39d42e9b31b3cded28ba71d1d979a8ea70de37/drivers/gpu/msm/adreno_dispatch.c);
the producer throttling ("vkQueuePresentKHR() calls will stall the CPU until the GPU is done
processing the previous frame", `ANativeWindow_setProducerThrottlingEnabled`,
https://developer.android.com/ndk/reference/group/a-native-window). These are vendor and
upstream kernel sources, not the Xiaomi kernel the phone runs; its values may differ.

## Issue 123: what the GPU did during a stall

These lines ask the one question the earlier ones could not answer: during the ~340 ms the GPU
finished nothing, did it not begin the stalled replay, or did it run part of it, stop, and run it
again? The second is the driver's reset and replay of the work in flight that the section above
ranks first; the first puts the cause outside the replay. Each answer is a line of its own.

What the two reporter logs settle (build-host/tmp/v0113/evidence/123/ico-pc-20261110.log, the latest;
build-host/tmp/v0112/evidence/123/ico-pc-v0111.log, the run before):

- **Nothing in the stalled replay's own work differs from its neighbours'.** Every one of the eight
  stalls (785, 1572, 2021, 3097, 3242, 5289, 5639; the run before's 2994) is in stage 12, and each stalled
  replay's line reads like the 300 around it: 2 textures and 6 meshes (57 KB) uploaded (12 meshes,
  143 KB in the run before), 0 pipelines created, 0 allocations, 0 buffers and 0 textures created, 3 DATE
  snapshots, the upload 1.3-1.5 ms, the walk 3.6-4.8 ms, the submit 0.2-0.3 ms. They come 145-2047
  replays apart with no period. Only 785 follows an event of the port's own (the skin check's
  capture and its 818 ms step). So no rare piece of the port's work (a creation, a cache write, a
  dump) lines up with them.
- **The present held 253-313 ms past the replay's own GPU span** (340 - 87.1, 344 - 30.9, ...; 404 -
  93.0 = 311 in the run before), and the replay after began 0.7-1.7 ms after it ended: for a quarter of a
  second the GPU ran none of the replay (or ran it and threw the result away).
- **The slow replays are slow by pass kind, not by a constant**: shadow count 5.1x, glow WORK2 5.6x,
  list 0 2.8x, the display wait 1.3x (replay 2021). A timestamp clock running at another rate would
  scale every pass alike, so the stamps are right; the bandwidth-bound passes slowing most fits a
  GPU and memory restarted at low clocks.

The port's own timestamps, checked against the specification
(https://docs.vulkan.org/spec/latest/chapters/queries.html):

- One pool per frame slot, reset at the start of the slot's first list on every use, after the
  slot's last submission was waited for (`vk_cmd.c` `rhi_begin_commands`, `vkr_recycle_frame`); the
  reset "defines an execution dependency between other query commands that reference the same
  query", in submission order (Query Operation), so the stamps of the slot's later lists and
  submissions follow it; each index written once a use (`rhi_ts_has`), as "all queries used by the
  command must be unavailable" asks; read once the slot's last submission finished, with the
  availability bit and no wait bit ("may return VK_NOT_READY if there are queries in the
  unavailable state"). No read races a reset in flight and none blocks; the occlusion pool is used
  the same way (indices past the range reset are dropped, `rhi_cmd_begin_occlusion`).
- The restart is not the port's: a pool reset clears availability, never the device's counter;
  the stalled replay's stamps are ordered among themselves; and each restart's figure is the time
  since the stall before (20.7 s since the counter's earlier start, then 26.2 s from 785 to 1572,
  14.9 s from 1572 to 2021): the counter starts again from about zero at each stall.
- Without `VK_KHR/EXT_calibrated_timestamps` the specification orders only timestamp writes "in the
  same submission"; with either enabled "this extends to timestamp writes across all submissions
  on the same logical device" (Timestamp Queries). The renderer compares the scene's list with the
  present's and one replay with the next, so a restart between submissions was legal driver
  behaviour all along. The backend enables the extension where offered and places the stamps
  on the CPU's clock.

On lavapipe, under the validation layer with synchronisation validation (the replay tool, serial,
on the two Adreno dumps of /primary/dev/ico-dumps/163 at 3x and 3048x2032, the Adreno branch faked,
robust access on, the plain VU set, the pre-pass off, the submit thread on, 4 replays each, the
skin check and every pass timed; once in lavapipe's own shape and once with the tile-based
profile's paths forced: aura box, pass area, the three pass cuts, the shadow volumes in the scene's
pass, glow fold off, UINT views off, fog copy, DATE snapshot): 0 errors and 0 warnings, and with
the slot clock and the range checks in the RHI the same pictures byte for byte and no command past its resource. Not covered there:
the profile class itself (chosen by the vendor id), the VkRenderPass path (the phone renders
dynamically) and pre-rotation (the phone's swapchain reports the identity transform, 0x1).

The new lines:

- **`rd: GPU clock: replay R: ...`** (`port/render/rd_perf_clock.c`, from the slot's clock,
  [RHI.md](RHI.md#vulkan)) when the CPU's wait for the replay blocked 100 ms or more, its first list
  ran twice, a stamp came back unwritten (a stalled replay: the first 32, then every 10th, ending
  `(stall line K of the run)`), or the counter restarted alone (the first 8, then every 100th, on
  its own count, ending `(restart line K of the run)`; start-up's idle restarts never use up
  the stalls' lines). A stamp that came back unwritten is named with the last one written before it
  (`(the first: list 0's end; the last written: the start of piece 5 of 35, list 0 SCENE 1728x1344
  (0 draws before it, 236 in it))`); a piece's name carries its target, size and the draws of the
  pieces before it. With it, on a stall, the hung list's pipelines (see
  [The stall and logging lines](#the-stall-and-logging-lines-issues-123-and-179)):

      rd: GPU clock: replay 2021: its first stamp 254.6 ms after its first submit (the calibrated
      clocks, within 2.5 us), the counter at 5.0 ms then (it went back 14936.7 ms since the replay
      before: a restart); 2 submissions; waited 300.0 ms for it from 38.0 ms after its last
      submit: at +50.0 ms 31 of 47 written (the last: the start of piece 30 of 46, glow SCENE
      1728x1344), none of its submissions finished; nothing changed for 230.0 ms from +50.0 ms
      with 31 written; its written stamps fell from 31 at +280.0 ms: its queries were reset again,
      its first list ran a second time (a reset and replay of the work in flight); points 31@+50.0
      0@+280.0 4@+284.0 ...; all 47 recorded stamps written

  How to read it:

  | The line says | Then |
  | --- | --- |
  | the first point "the previous use's", nothing changed for ~250 ms, no fall, the start ~250 ms after the submit | the GPU had not begun the replay: it was held by something before it, the GPU's own power path or another context's work (the compositor, another app); the replay's commands are not the cause |
  | the replay's own k stamps, nothing changed with k, the stamps fell and were written again | the replay's first list ran twice: a reset and replay. The piece after "the last" was in flight when the GPU stopped: the candidate for the fault |
  | stamps that "came back unwritten after its work was signalled finished" | the GPU skipped part of the replay (a driver skips the work that faulted): the first one named is where |
  | "its first stamp N ms after its first submit" with N a few ms | the GPU began at once: the stall is after the work (the present's queue) |

  The start comes "(the calibrated clocks)" where the device offers them (`rhi_vk: timestamps: ...;
  calibrated with the CPU's clock: on`) and the pair was read: at the first recycle, at a recycle
  whose wait blocked past 50 ms and at the few after it (not every replay), else "about ... (from
  its wait's end)", taken from when the CPU's wait returned, good to the wait's wake-up. "M of T
  recorded stamps came back unwritten" counts only the stamps of command lists that were submitted;
  a list recorded and never submitted is said apart (`N of the slot's lists with stamps were
  recorded and not submitted (left out)`). On a driver whose query read waits for the GPU
  (lavapipe does) the trace has one point, after the work.
- **The stall's entry** in `window: present stalls:` adds `the GPU began it N ms after its submit`
  and `its first list ran twice (a reset and replay)`, and the run's line adds `the GPU began the
  replay A-B ms after its submit (K placed), M whose first list ran twice`.
- **`rhi_vk: a command past its resource: ...`** (`port/rhi/vk/vk_range.c`): an indexed draw whose
  indices, or a copy whose buffer range or texture region, reaches past what it names. Robust
  access covers the shaders' reads and the vertex input ("access to vertex input data is bounds
  checked against the bound vertex buffer range", Robust Buffer Access,
  https://docs.vulkan.org/spec/latest/chapters/shaders.html), not the index fetch or a transfer,
  which a GPU may fault on. Any such line in a reporter's log is a port bug and the fault source
  to fix first; none was seen on lavapipe.

What remains unproven: which of the mechanisms above is the stall. Nothing in the port's code or
its lavapipe replays is a fault source; the code the audit did not read pass by pass is covered on
the device by the range checks, and descriptors cannot outlive their views (bind groups come from
the slot's own pools, reset after its fence; destroyed objects wait for their slot's next fence).
The next log's `GPU clock` line on a stalled replay decides between "not begun" and "run twice",
and in the second case names the piece in flight.

## The performance hints

The window tells Android each picture's work against its time budget through a performance hint
session ([PLATFORM.md](PLATFORM.md#performance-hints-android) has the mechanism). Three lines are
read together, from the same 10 s block:

- `window: performance hints: N reports (actual CPU a ms / GPU g ms of the D ms target; over target
  in K), the report calls c ms in all (longest l ms), target changed J times`: N should be about
  the block's presented pictures (the `window: N replays` line's count, less the replays that
  presented nothing); `a` is the render and submit threads' work a picture without their waits,
  `g` the GPU's (on API 35; the last timed picture's for the pictures between: the `GPU this
  picture's own in X of N` part says how many were their own), D the pacer's planned time a picture.
  K close to N says the session asked for more speed all block (expected while GPU-bound at
  uncapped: 19 ms against 7.81 ms); K at 0 lets the system lower the clocks. `c` and `l` are what
  the calls cost the hint thread (never the game or render thread); `failed (error 32)` is EPIPE
  (the system service gone), `error 22` EINVAL. J counts the frame-rate or refresh changes passed
  on.
- `window: kernel GPU driver: N samples; CPU clocks: cores 0-1 ..., cores 2-6 ..., core 7 ...`: the
  measure. With hints the cores the session's threads run on should stay higher for the same scene
  (on the Pixel 10 Pro Fold one run had core 7 at 2342 MHz throughout and the others 530-880 MHz;
  see below for why).
- `window: N replays: CPU ...: interp, upload, walk, ...`: the phases the clocks act on (the walk
  was 1.3 ms in the run with core 7 and 4.1 ms in the next in the same scene); the picture time
  follows the GPU line where the GPU is the limit.
- `window: render CPU: the culler T ms a picture over N pictures, its bounds C corners worked out a
  picture of the full test's F (L left out after a kept verdict); the render thread on core K at M
  MHz in the block; performance hints on (...) | off (no session: ...)`: the culler's own cost (the
  CPU phases line's `upload cull`) with the render thread's clock beside it, every block, with or
  without a session. T against an earlier log's `upload cull` at a like clock is the early verdict's
  saving ([RENDER_PERF.md](RENDER_PERF.md#culling)); C over F is the work it kept. A clock well
  under the cluster's allowed most (the `thermal in the block` line) with the render thread busy a
  small part of the picture is the governor reading a thread that mostly waits for the GPU.
  The walk's clauses follow ([RENDER_PERF.md](RENDER_PERF.md#the-walks-cpu)); among them `the VU
  plans P a picture, K of them kept from an equal key; the cut rule's bound A looked up a picture
  (S M loop steps left out)`: P the VU draws' plans a picture and K those taken from the memo
  (its share of the walk's per-command work saved), A the code 36 cut rule's look-ups (none where
  the native draw is off) and S the loop steps the closed form left out, in millions. `the VU
  blocks' copies outside the ring` gives the uniform blocks' bytes copied a picture. `the
  commands' VuCB copies C a picture of the copying form's F` counts the VuCB copies the walk still
  makes between a command's source and its draws' blocks against those it made before they were
  left out. `the VU DrawCBs D a picture, R in the memo's reach, K of them kept from an equal key`:
  D the VU passes' DrawCBs, R those the memo can keep (a VU pixel shader's pass over no texture or
  an image) and K those taken from it; a start line `VU DrawCBs kept: off for this run (the
  start's check: ...)` means a kept DrawCB differed from the one filled at the start, a fault to
  report, and the pictures stayed the filled ones'.

Where the render thread runs matters for the clock line. On the Pixel 10 Pro Fold the render
thread asks for core 7 alone, and in six of the owner's seven runs on it
the kernel said yes and kept it to cores 2-7 (`window: render thread: ... could not be kept to the
fastest core 7 alone: the system said yes and keeps it to cores 2-7`; `window: threads: ...; kept
to cores 2-7: ico render`); one run kept it on core 7 (`kept to core 7: ico render`). The placement code did not
change between those builds. So core 7's clock is the render thread's clock only in a run whose
threads line says `kept to core 7`; in the others the render thread's clock is that of cores 2-6,
which ran at 650-850 MHz on average in those runs' blocks. Read
the threads line first, then the cores the session's threads are on. The keeper asks
for core 7 again after the start ([below](#the-threads-cores-after-the-start)): its block line
says where the threads were.

The start line says which calls the phone has (`API N`, `GPU durations reported yes|no`), the
threads' ids (the same ids the `window: threads:` line counts), the target and its basis, the game
mode, and the system's update rate; `off (...)` names why there is no session (an Android 12 or
older phone, a phone without hint support), and then the port runs exactly as before.

## One picture a tick and the worst second (the owner's Pixel)

The owner's Pixel 10 Pro Fold (a release candidate, Enhanced, Uncapped, 120 Hz) showed "slow down on
movement of objects like the cage". Its log held the game at 30.0 of 30.0 in every cage block, but
two 10 s blocks fell to exactly one picture a tick (30 a second, no picture between ticks):
`window: 307 presents ... 30.7 presented fps, 30.0 game fps` and `window: 300 presents ... 30.0
presented fps`, with `CPU phases ms a picture over 307 pictures (1.0 a tick)`. The mechanism, from
the code and those lines:

- **The step rule holds every second picture at those costs, by design.** A picture's reads hold
  the renderer's state and the next closing step's first renderer call waits for them
  ([DISPLAY.md](DISPLAY.md#further-presents-and-the-game-step)). In a frame of two 16.68 ms steps
  the closing step (planned at 12.5 ms in those blocks: `the steps planned at 12.5 ms closing a
  frame`), the frame's own picture's reads and a further picture's reads must fit before the next
  closing step's slack ends: `S + 2R <= 3P - S - 2 ms`, so with S = 12.5 ms a further picture fits
  only while R <= 11.52 ms. The slow blocks' reads were 16.8 and 17.3 ms (`the asks' means: ...
  reads 16.8 ms`), so the rule held 411 of 548 and 424 of 522 asks (`411 the next step's start past
  its slack`); the neighbouring cage blocks' reads of 8-10 ms gave about two a tick. One a tick is
  the rule's answer at those costs, not a hysteresis or a lock (`clock_trap_test` asserts the rate
  at 8 to 30 ms of reads, to the nanosecond at the bound).
- **The costs doubled for the same pictures because the clocks fell.** The render thread's own CPU
  a picture was 15.7 ms in both slow blocks against 7.8-9.2 ms in the cage blocks either side, its
  CPU time a second the same (47-55 % of a core: fps times own CPU), the cores 2-6 clock (the
  render thread's core 6 and the game thread's core 5) averaged 884 and 896 MHz against 997-1277,
  and the GPU's work rose from 13.2-16.2 to 20.6-21.4 ms a picture while its busy share fell from
  82-97 % to 63-64 %. The governors saw the same load in both states: two steady states, two
  pictures a tick at the higher clocks, one at the lower, and nothing in the port moved the
  system from the lower one. Thermal headroom stayed 0.69 (status none).
- **The performance hint could not tell the two apart.** Its target is the pacer's present gap
  (7.81 ms at 120 Hz); its reports were 9-10 ms in the good blocks and 22.6-23.3 ms in the slow
  ones, over target in nearly every report either way (`over target in 294`, `in 555`). It never
  said "early" (the 33.3 ms a tick the brief suspected is not the target), but it says "late" all
  the time, so it carries no news when the clocks drop.

**The clock lift, taken out.** The second release candidate told the system of each second at
one picture a tick (`APerformanceHint_notifyWorkloadIncrease`, at most every 2 s). On the phone
every call written was taken (`window: clock lift: ... taken`, its log's :4234 to :4416; past
the eighth they are not written) and the 16 traced seconds after them stayed at 1.00-1.03 pictures
a tick with a picture's CPU 19-24 ms; the recovery came some 20 s into the calls (:4441), as the
cage log's run had recovered with no call at all (:4318). The call is documented to act for
one cycle and not to be sent for an ongoing heavy load (developer.android.com, the NDK's
`APerformanceHint_notifyWorkloadIncrease`); AOSP's Pixel power HAL holds its vote for two target
durations (`power-libperfmgr` `PowerHintSession.cpp`, `CPU_LOAD_UP`: 15.6 ms at the 7.81 ms
target). It and its ledger row were taken out.

What else the logs say about the stuck state:

- **It came with the render thread pinned to one core either way**: core 6 alone in the cage log
  (`now on 6 alone`), core 7 alone (`now on 7 alone (the ideal)`) in the first candidate's (:5321,
  :5415) and the second's (:4249-:4457); the game thread on 5 or 6 alone. No cage block of the
  keeper's logs had the render thread on several cores.
- **Every cluster was low in the stuck seconds, not only the render thread's**: over the 16 traced
  stuck seconds (the second candidate's :4237-:4422, 64 samples each) the medians were cores 0-1 729, cores 2-6 688,
  core 7 883 MHz (core 7 at 883 in 43 samples, 800 in 10), against core 7 at 1305-2342 in the
  seconds it recovered (:4441-:4452). There was no faster-clocked core for a free thread to move
  to.
- **A utilisation floor reached the render thread and did not lift its core**: its clamps read
  `480-1024` in the slowest block (:4363, 10 of 10 seconds at one a tick, core 7 at 883 MHz
  in all four samples of its worst second; the hint's own boost or the workload notice's, not told
  apart) and after each focus gain, `0-1024` at the other reads.
- **Not decided by the cutscene alone**: the stretches overlap the cage's cutscenes (`menu screen
  54 -> 55`), but four other cutscenes of the same run (:2616, :2944, :3917, :4123) stayed at
  about two a tick.

**The attempt (on where three or more cores are faster than the slowest; the ledger's `pins let go
at one picture a tick`).** Android's guidance is that a game should not set its threads' cores
(the Performance Hint API and the thread scheduling pages on developer.android.com), and the logs
cannot say whether a scheduler free to place the threads would leave the stuck state. The
single-core pin was measured to help on this phone (core 7 alone against 2-7, [below](#the-threads-cores-after-the-start)),
so it is not taken away: a stuck second (one a tick behind the step rule, as above, with its
picture's CPU at least 1.25 times the blocks' median: `clock_trap_cpu_raised`) lets the render,
game and submit threads run on every allowed faster core and every other thread on every allowed
core (`port/platform/pin_release.c`; the keeper's `RELEASED` sets, `cpu_keep.c`, within a second);
10 judged seconds without one a tick (a stuck one starts the count again; seconds under 20 game
frames count neither way) take the pins again, the ideal asked first. The few-cores rule's phones
keep their pins. Nothing changes a picture, the step rule or the frame rate.

The lines:

- `window: pins let go: 30 pictures for 30 game frames in a second (one a tick) with a picture's
  CPU 21.3 ms against 8.5 (the blocks' median): the render and game threads may run on any faster
  core until 10 seconds pass without one picture a tick; 1 this run` and `window: pins taken
  again: 10 seconds without one picture a tick; let go for 14 s, 3 of them at one a tick; 1 this
  run` (the first 8, then every 100th); the keeper's try line `window: render thread cores: the
  pins let go; the process may run on 0-7; the render thread on 2-7 (kept), ...; the game thread on
  2-7 (kept), the submit thread on 2-7 (kept), every other thread on 0-7; why: the pins let go at
  one picture a tick`, its block line `now on the faster cores 2-7 (the pins let go), ...`, and
  `why: the pins taken again` on the try that pins them again;
- each stuck second, each second let go and the 5 after the pins come back (at most 300 a run):
  `window: pin trace (let go, second 1): 30 pictures for 30 game frames (1.00 a tick), a picture's
  CPU 21.3 ms; the step rule held 35 of 46 further pictures asked; the CPU clocks in that second (4
  samples, MHz): cores 0-1 ..., cores 2-6 ..., core 7 ...; the render thread on core 6 10, core 7 10
  (core changes 1), may run on 2-7; the game thread on core 5 20 (core changes 1), may run on 2-7;
  their cores' clocks in that second (MHz): core 6 898 608 760 1209, core 7 1305 1305 883 1305,
  core 5 898 608 760 1209` (`pinned, at one a tick` and `pinned again, second N of 5` for the
  others). The cores are the game thread's samples, one a drained picture: the render thread's core
  at its last picture and the game thread's own; a core change is a sample on another core than
  the one before. The clocks are each such core's own 250 ms samples, so the render thread's core
  is not hidden in the cluster's mean;
- every 10 s block, on every platform: `window: worst second of the block: 30 pictures for 30 game
  frames (1.00 a tick), ...; 9 of 10 seconds at one a tick behind the step rule; the render
  thread's cores: 7 78 % (1180 MHz), 6 22 % (clock not sampled), core changes 2; the game thread's:
  6 60 % ..., core changes 1; pins let go 1, taken again 0, let go for 6 s of the block (at one a
  tick 1 s pinned, 1 s let go)` (`; pins not let go here (the few-cores rule keeps its pins), at one
  a tick N s` on those phones);
- at the end of the ranked line (`window: perf ranked: ...`), only for a block at or near one
  picture a tick (at most 1.5 pictures a game frame) whose picture CPU is 1.25 times the median of
  the blocks before or more (at least two with a CPU known): the clusters whose block average is
  under 80 % of the median of the six blocks before (at least two of them, at least 8 samples),
  `; the CPU clocks under their level: cores 2-6 averaged 884 MHz against 1197 (the median of the
  6 blocks before; 74 %); the performance hint's target 7.81 ms a picture, its reports 22.56 ms CPU /
  20.73 ms GPU (over target in 294 of 300)`, or `; the CPU clocks not under their level (no cluster
  under 80 % of its median before)`, then `; at 1.00 pictures a tick with a picture's CPU 22.6 ms
  against 9.5 (the median of the 6 blocks before); the render thread on core 6 averaged 870 MHz in
  the block, its cluster cores 2-6 at 1197 before (73 %)` (`clock_trap.c clock_trap_due`).

What to look for in the next log from the phone: where a block falls toward one a tick, `pins let
go` within a second of the first stuck second, then the `pin trace (let go, ...)` lines: the
pictures a tick, the cores the threads ran on and those cores' clocks second by second. Recovery
within a few seconds of the release, against the 10-30 s stretches pinned, says the pins held the
state; the same stretches let go say they did not (then the clocks are the system's, out of the
port's reach). The block lines compare the two states in one run.

The first release candidate's `the GPU's time would pace them to 7.0 a step` (a block line on the
as-made path) is the arithmetic of the block's last step: the step's GPU time (a stage switch's
fade, 2.4 ms a picture) into the 16.7 ms period (`pace_policy.c pace_budget_paced_tenths`, kept at
each step). On the as-made path nothing is held by it; it says how many pictures a step the GPU
alone would allow at that last step, so a block that ends in a fade or a load shows a large number.

### The draws left at their tick's position, by name

The interpolation's 250-frame lines count the keyed draws it could not blend and say nothing of
which objects they were (in the owner's log 0.1-0.5 % of keyed draws in the cage, as in stage 3).
After its first line, `rd: interp names: draws left at their tick's position over 250 frames (348
presents): unmatched 9 (cage 5, ico part 2 3, a screen prim 1); mismatched 0; jumped 2 (cage 2);
turn snapped 0; unkeyed 812 (a screen prim 700, ...); stair-steppers (matched, still this tick after
moving the tick before) 30 (cage part 2 15, ...); names past the table 0` names the top five of each
reason by the mesh's name (the model's name the game gave the packet) or the draw's kind
(`port/render/rd_inames.c`, `rd_inames_live.c`; hooks in `rd_interp.c`), counted at each frame's
first present as the interpolation's own line counts its draws (the first release candidate
counted every present, twice the interpolation line's numbers at two pictures a tick).

A stair-stepper is a matched mesh draw placed in the world that the interpolation would draw still
this tick while it moved at the tick before against the one before that. "Still" is the
interpolation's own still bound (`rd_interp.c stillRows`, 2^-17): the tick before's model rows
carried to this tick's view against this tick's, the screen's X, Y and W. Each name carries its
cadence over the window, `chain4 40 [moved 120 of 245, alternating 118]`: the ticks its draws moved
in of those judged, and of them the ticks in a run of every other tick (the last four judged ticks
moved, still, moved, still). An object the game moves every other tick shows about half its ticks
moved and nearly all of them alternating; one that pauses now and then, few.

The first release candidate's stair-steppers were the test's own error, not the game's: it
compared the model's origin in the world (through the inverse of the frame's view) at a millionth
of its size, and the view's depth lane (about 10^9) puts the float rounding of a still object at
1.4e-7 to 2.0e-6 of its size there. In seven stage 4 dump pairs of the owner's phone (the camera
moving) the cage, its chain, the torches (`taimatsu1`, `taimatsu2`) and `sekizo01` did not move
between the ticks (their screen places 0.00004-0.0002 GS pixels apart in the three measured:
rounding), yet the origin test said "moved" for the cage in all seven and for its chain in three
of six; with the camera moving such objects moved and stopped at random, which is how `taimatsu1
432` (stage 4's cutscene) and `chain4 754`, `pot 690` (stage 5) read. Carried in the rows the same
objects sit at 0.1-1.1 % of the 2^-17 bound and Ico's moving parts at 90 to 24000 times it. The
interpolation itself judges with the rows (a replay of one of those pairs at 0.5: 255 still draws,
0 unmatched), so those objects were drawn still between the ticks. No dump of stage 5 was at hand:
whether `chain4` and `pot` there move at all is for the next log's cadence to say.

A name in `unmatched` (no draw of the tick before) is drawn at its tick's position through the
blended camera. For the stage's own parts (`st13c_p1`, `st13d_p3`: drawn at the world's origin, the
model rows the view's) that is exactly what a blend would draw: they come and go with the game's box
cull as the camera turns and cost nothing on screen. For a moving object it is one tick without
in-between motion: in the first release candidate's log `cage 48` in two windows (12 parts on two
pictures of each of two ticks: `114 not drawn the tick before`), the cage coming into view.

## The threads' cores after the start

The start pins the render thread to the fastest core alone (`window: render thread: the high
priority granted ...; kept to the fastest core 7 alone ...` or `could not be kept ...: the system
said yes and keeps it to cores 2-7`, [PLATFORM.md](PLATFORM.md#the-render-thread)). On the owner's
Pixel 10 Pro Fold (`0-1 2.2 GHz, 2-6 3.1 GHz, 7 3.8 GHz`) the kernel read back 2-7 in 20 of 25
starts; in the four starts that kept core 7 the old bridge's reads were
6.0-6.4 ms and it ran 67-71 fps with no back-off, against 8.3-8.6 ms and 48-59 fps otherwise. In
one of those (core 7 kept) the cage's slow steps were the game thread's own, 9-14 ms with the camera
moving, on whichever of cores 2-6 it landed, shared with the submit thread.

So the keeper (`port/platform/cpu_keep.h`, driven by `render_thread.c` from the log thread's
once-a-second tick) keeps three threads apart after the start, by the cores' top speeds only:

| on the Pixel | render thread | game thread (`ico-main`) | submit thread | every other thread of the game's |
|---|---|---|---|---|
| core 7 kept (the ideal) | 7 alone | 6 alone | 2-5 | 0-5 |
| core 7 refused alone | 6 alone | 5 alone | 2-4, 7 | 0-4, 7 |
| 7 not allowed (cpuset 0-6) | 6 alone | 5 alone | 2-4 | 0-4 |
| one-core pins widened (the pair) | 6-7 | 5 alone, or 0-5 when every one-core pin is widened | 2-4 | 0-4 |
| a pair widened too (the start's rule) | 2-7 | 0-7 | 2-6 | 0-7 |

The rule above needs three or more cores faster than the slowest (`CPU_KEEP_MIN_FAST`): the
Pixel's six, a 4 + 3 + 1 phone's four (7, 6, 4-5), 4 bigs over 4 littles. With one or two
(`cpu_keep_few`; a Helio G85, `0-5 1.8 GHz, 6-7 2.0 GHz`, issue 179's moto g24 power) the keeper
runs the few-cores rule instead. Before it the start's placement stood alone (game and
render threads both on 6-7, nothing kept after), and every thread the game thread made afterwards
inherited 6-7: issue 179's log's threads line read `kept to cores 6-7: ico-main (the game
thread), ico render, AudioTrack, SDLAudioP15`, the game and render threads each waited 0.2-1.0 s a
block for a core (the submit thread, free, 0.0-0.2 s), and the six slow cores held everything
else, the driver's threads too. The picture there is GPU-bound (97-100 % busy, the render
thread's CPU 16-21 ms of a 110 ms picture), so the two fast cores go to the two threads that
feed the GPU, one each, and everything else goes to the slow cores:

| 2 + 6 (Helio G85) | render thread | game thread | submit thread | every other thread of the process |
|---|---|---|---|---|
| the ideal | 7 alone | 6 alone | 0-5 | 0-5 |
| 7 refused alone | 6 alone | 6-7 | 0-5 | 0-5 |
| the game thread's 6 refused | 7 alone | 6-7 | 0-5 | 0-5 |
| one-core pins widened (the pair) | 6-7 | 6-7 | 0-5 | 0-5 |
| a pair widened too (the start's rule) | 6-7 | 6-7 | 0-7 | 0-7 |

With one faster core (1 + 7) the render thread is alone on it, the game thread on every core as
before, the rest on 0-6. "Every other thread of the process" is the audio threads (SDL's device
thread, which runs the mixing and the sound chip, and AAudio's `AudioTrack` thread), the log
thread, the workers, the driver's threads (`mali-cmar-backend` and its kin) and any thread made
later: the system's and the driver's threads are made where nothing of the game's puts them
back, so once a second the log thread moves every thread it finds on the render or game thread's
fast cores to the others' (`cpu_keep_held`, `cpu_place_sweep`: the process's thread ids from
`/proc/self/task`, each one's cores by `sched_getaffinity`). Android's UI thread (the process's
own id) is left to the system, as everywhere. The alternative, no pin at all, has no log on this
class; the nearest one (render and submit threads on the two, the game thread free) had the game's
step on the slow cores 15-62 % of the samples, and it would leave the audio threads free to take
the fast cores. Under the rule for three or more faster cores the pins are let go while the game
is stuck at one picture a tick ([One picture a tick](#one-picture-a-tick-and-the-worst-second-the-owners-pixel));
the few-cores rule keeps them. The start says:

```
window: cores after the start: kept (2 cores faster than the slowest): the render thread on 7 alone, the game thread on 6 alone, the submit thread and every other thread of the process on 0-5 (the audio threads, the log thread, the workers, the driver's threads and those made later: the log thread moves a thread found on 6-7 there once a second; Android's UI thread is left to the system); where the system widens a one-core pin, the render and the game thread share 6-7
```

The keeper's try and block lines are those below; under the few-cores rule the block line ends
`, N moved to 0-5 by the few-cores rule once a second since the start (M refused)`, and the
threads line should read `kept to core 6: ico-main (the game thread); kept to core 7: ico render;
kept to cores 0-5: ...` once the first second has passed. The game thread line's run-queue part
names the two audio threads too (every phone, found by name in the thread list every 10 s):
`ran / waited for a core: game 2.6 s / 0.7 s, render 1.2 s / 0.3 s, submit 0.2 s / 0.0 s, SDL
audio 0.4 s / 0.1 s, system audio 0.1 s / 0.0 s`. Under the few-cores rule the game and render
threads' waits are the ones to read: near 0 means the rule holds; still 0.2-1.0 s means threads
outside the process (the system's) share the two cores. The 10 s block's keeper text on a phone
with every core of one speed reads `off (no core faster than the slowest)`. The game thread is SDL's `ico-main` thread, not Android's UI
thread: the touches, keys and the activity's lifecycle arrive on the UI thread, which is never
moved, and are queued for the game thread to take. Threads the game or render thread makes start
on their creator's cores (pthread_create(3)); the workers put themselves back on the others' cores
at their entry and are moved when those change, and a thread found on the render or game thread's
core alone (a driver's thread: `kept to core 7: ico render (2)` in the threads line) is moved off it
at the next thread list (every 10 s).

The keeper reads, once a second: the process's cores (`sched_getaffinity` of the process id), the
render thread's cpuset (`/proc/self/task/<tid>/cpuset`, its cores from `/dev/cpuset<set>/cpus`),
its utilisation clamps (`sched_getattr`), and the render and game threads' cores. It asks again
(the render thread's ideal core first, never a core the process or the cpuset forbids) at the
start, when a 3D scene begins, on focus gained, back from the background, when the cpuset or the
allowed cores change, when the system changed a thread's cores, when the submit thread starts,
and every 10 s while the render thread is not on the ideal core alone. Each pin is judged by the
cores read back after it.

When a try's outcome differs from the last one written (the first 32 such lines, then every
100th):

```
window: render thread cores: asked 7, read back 2-7, cpuset /top-app (cores 0-7), clamps 0-1024, the process may run on 0-7; re-pin refused (the system said yes and keeps it to cores 2-7); on 6 alone instead (kept); the game thread on 5 alone (kept), the submit thread on 2-4, 7 (kept), every other thread on 0-4, 7; why: the start
```

Every 10 s block:

```
window: render thread cores: in 10 s: now on 7 alone (the ideal), the game thread on 6 alone, the submit thread on 2-5, every other thread on 0-5; read back as set at 10 of 10 reads; tries in the block 1 (the ideal kept in 1), since the start 3 (kept in 1); changed by the system 0 times in the block, 1 since the start (the last: the render thread's from 7 to 2-7); cpuset /top-app (cores 0-7), clamps 0-1024; threads moved off the kept cores 9 since the start (0 had ended); the game thread's step 4.6 ms (CPU 4.1 ms of it) (the log thread's, up to 1 s old)
```

and the game thread line's cores part gains each thread's samples by core (one a step, a picture,
a submit job, from the thread's own `getcpu`): `the samples by core: G 6:100 %, R 7:100 %, S 2:24
3:26 4:25 5:25 %`.

How to read them:
- `re-pin kept` at the start and `now on 7 alone (the ideal)` in every block: the pin holds; the
  step rule's reads should be those of the starts that kept core 7 (6-7 ms on the bridge).
- `re-pin refused (the system said yes and keeps it to cores 2-7)` with `why: the start` and later
  `re-pin kept` with `why: a 3D scene began`, `focus gained` or `back from the background`: the
  widening depends on the moment (the cpuset's or the window's state); the `cpuset` part of both
  lines says whether the set changed between them (`/foreground` to `/top-app`).
- Refused at every try with the same cpuset and `the 10 s retry` counting up: the kernel widens a
  one-core pin to core 7 whatever the moment (a vendor rule); the render thread is then on 6
  alone, which the next `samples by core` part shows as `R 6:100 %`.
- `changed by the system N times`, with `the last: the render thread's from 7 to 2-7`: the pin held
  and the system widened it later. Read the start lines and the `window: performance hints:` line
  around it (the session's `setThreads`, a cpuset move) for what happened then.
- `clamps` other than `0-1024`: the system (the hint session, a game mode) set a utilisation
  clamp on the render thread.
- `cpuset not readable (errno 13)`: SELinux keeps the cpuset file from the app; the keeper still
  works from the process's cores.
- The game thread's step beside its cores: a step that stays long (9-14 ms in the cage) on its
  own core is the game's work at that core's clock, not a shared core.

## The step rule's back-off: outlier misses and its end

When the rate swings between two levels for seconds at a time on an unchanged scene (the owner's
Pixel 10 Pro Fold on the old bridge: 59 and 48 presented fps in turn), read the step rule's lines.
The rule ([DISPLAY.md](DISPLAY.md#further-presents-and-the-game-step)) holds a picture between
frames only when it would make a game step miss its period. A miss the plan made widens its margin,
and the third within 300 steps plans the whole period for at most 120 steps (the back-off).

- `window: step rule: the margin widened by L ms to W ms after a miss the pictures caused (...; K
  counted toward the back-off in the last 300 steps): ...; whether it counts is judged in 2 steps,
  by the GPU's times of the pictures around it; ...`: a miss of 2 ms or more.
- Two steps later one of these two follows:
  - `window: step rule: an outlier miss, not counted toward the back-off: the miss 2 steps ago
    (late by L ms) came with a picture the GPU took X ms against a typical Y ms (over 7/4 of the
    median of the 8 before it, ...)`: the GPU, not the plan. X far over Y on an unchanged scene is
    the hardware's slow picture (the old bridge on that phone: 26-39 ms against 13.5).
  - `window: step rule: the miss 2 steps ago (late by L ms) counted toward the back-off (the GPU's
    longest picture around it X ms against a typical Y ms: no outlier); K counted in the last 300
    steps (the third begins it)`: the plan's own doing. Without GPU timestamps the part reads `the
    GPU's times around it not known`, and every miss counts, as before this judging.
- `window: step rule: back-off of at most 120 steps after the third miss the pictures caused within
  300 steps, each counted (...): 2 steps ago late by L ms (the GPU's longest picture around it X ms
  against a typical Y ms), N steps ago ..., M steps ago ...: ...`: the three misses that began it.
- Its end is one of two lines:
  - `window: step rule: back-off ended after N steps: the pictures between frames fitted in 15
    consecutive frames (half a second of 33.4 ms frames); ...`: while backed off, the normal plan
    would have handed over each frame's first picture between frames for half a second. N near 30
    (the run itself) says the miss was a passing one.
  - `window: step rule: back-off ended at its limit of 120 steps (the pictures between frames
    fitted in the last K consecutive frames of the 15 needed); ...`: the pictures do not fit two a
    frame at this picture time. That is the scene or the GPU's speed, and the rate follows it.
- In the game thread's 10 s line, the clause `steps that missed their period: N (P the pictures': S
  under 2 ms, W widened the margin (B counted toward the back-off, C outliers at X ms against a
  typical Y ms), F the third in 300 steps; ...; Y steps planned at the whole period after the
  pictures' (back-offs ended: E by the pictures between frames fitting, M at the limit of 120
  steps))`. Y is the block's steps under the back-off (with the doubled back-off before this, up to
  480 in a row: 590 of a block's 600 on the old bridge). C with B near 0 says the misses were the
  GPU's slow pictures. B steady with M at its count says the pictures do not fit two a frame there.

Each line is rate-limited (the first 8, then every 100th). The counts in the 10 s clause are
complete.

## The evenness line on a 120 Hz phone

The owner's report on the Pixel 10 Pro Fold (120 Hz, uncapped, mailbox, 45 to 73 pictures a
second): motion "not always as smooth as the number suggests". The 10 s `window: evenness in 10
s: ...` line ([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#the-evenness-line)) separates the
two causes the logs before it could not:

- **The glass grid.** At 67 pictures a second on 120 Hz the GPU's ends fall 1 or 2 refreshes apart
  in a mix. When the `1 refresh` and `2 refreshes` classes carry about the same mean content step,
  the 1-refresh pictures move about twice as far a refresh as the 2-refresh ones: the speed on the
  glass jumps picture to picture although the clock steps evenly. Many 1-refresh gaps with equal
  steps while the rate is high is this cause; a frame rate that divides 120 (60) puts nearly every
  gap at 2 refreshes.
- **The clock.** `back K times` above 0, `resets ... K back`, a wide `deviation` of every step, or
  many clamps at 0 with large amounts are the present clock moving the content unevenly by itself.
  The clock never moves the content back within a frame pair ([DISPLAY.md](DISPLAY.md) "The
  alpha"; the clock's `held` count says how often it would have), so a step back is one across
  frames.
- **The latency.** The `alpha's sample to the GPU's end` spread (10th to 90th) is how much the time
  from a picture's content to its GPU end varies; the drain before the hand-over is its first part
  (about 1.6 ms before a tick's first picture and 7 ms before a further one on the owner's phone,
  the game thread's `slot waits` split).

Read it beside the presented rate and the step rule's lines: a block whose rate swings with the
back-off (the section above) is the rate's unevenness, not the glass grid's.

With pictures as made (vsync off, uncapped) the alpha is taken at the hand-over less the mean
drain, not from the present clock: the `re-based` clause's `content's moment to the hand-over`
should spread about a ms, where `at the sample` shows the clock's own error (18 to 20 ms of spread on
the owner's phone with the clock's alpha, which reset at up to a fifth of the presents and clamped a
quarter of them at 0). The `content drawn against the hand-overs` clause counts the repeats (the
picture before shown again) and the step's ratio to its real gap: repeats near 0 and ratios near 1
are content following real time.

Two other rules are computed beside the hand-over's at every picture as made: the picture's
predicted GPU end less the mean latency (the evenness line's last clause, `the GPU's predicted end:
...`; drawn only with `ICO_RD_PACE_GPU=1`) and an own timer (drawn by default on Android where the
screen's rule does not place the picture; `ICO_RD_AS_MADE_TIMER=0|1`); [DISPLAY.md](DISPLAY.md)
"The alpha" has both and why the first is off
(the owner's phone felt it more sped up; the alpha drawn clamped at 0 at a tick's first picture in
the opening, and the model's queue ran away in scenes of keep frames). Reading a log for "sped up":

- The `interp: alpha of the N presents: Z at 0 (C clamped from below, lowest X)` line counts the
  alpha drawn. A clamp at 0 shows the end of the pair before and makes the next step long; tens a
  line, or a lowest under -0.1, is visible. The evenness line's `alpha clamped` counts are the
  present clock's, which runs in every mode but is not drawn with pictures as made: they stay at
  tens a block whatever rule is drawn.
- The `on the glass` line ([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#the-on-glass-line)),
  where the display's times come back: the drawn rule's speed above 1.25 and 1.5 and its deviation
  are what the eye sees; the rules not drawn beside it say which would have been evener in the same
  run. Compare two runs with different rules drawn by those figures and the clamps.
- The evenness line's `every step` and its last clause put the content against the GPU's ends,
  which the display need not follow: a rule better there was worse on the owner's phone.
- A fourth rule, the screen's predicted refresh (drawn by default on Android only, elsewhere reported only; `ICO_RD_PACE_SCREEN=0|1` for the tests; [DISPLAY.md](DISPLAY.md) "The alpha"), draws each picture for the time the screen will show it. The `on the glass` line gives it a measure of its own (`by the screen's predicted refresh`) and a clause after the rules, `the screen's predicted refresh: N pictures placed by it, M drawn as otherwise (REASON K, ...)`, with its holds, its score and its fits. Read the score first: `the refresh predicted against the one shown over S pictures: H on it (P %), L one late, E one early, F further`. Hits near 100 % with a speed still uneven says the rule or its lag is wrong; many one late and one early in about equal numbers says the GPU end's prediction is a ms or so off (its spread is the `the prediction's spread` figure, and the evenness line's `predicted against the measured end` deviation should be close to it); one late far more often than one early, or `further` above a few, says the display latched later than the fit (a compositor that changed its lead, a frame held): compare the latch's two offsets, `+ X ms` from the predicted end and `after the exact GPU end + Y ms` (on Android both clocks are `CLOCK_MONOTONIC`, so Y is the compositor's own lead: a picture is shown at a refresh when its GPU work ended Y ms or more before it). `the display's grid: a refresh of R ms measured (Q reported)` is the true period (the phone reports 8.35 ms); `not one grid` there, or the reason `the display's times off one refresh grid`, is a changing refresh rate. `held at the frame's close` should stay at 0 to a few a block: tens there is the failure the GPU-end rule had, and the alpha line (`interp: alpha of the N presents`) shows it as clamps at 0 when the rule is drawn. The display's own figures for the same pictures (`present margin`, `earliest present ... before the time shown`) are printed as the driver reports them and are not used.
- The even cadence (off by default: three phone release candidates did not land pictures on their refresh; `ICO_RD_PACE_EVEN=1`; [DISPLAY.md](DISPLAY.md) "The alpha"; off, it has no clause) shows every picture for the same N refreshes and lowers the pictures a second to the refresh rate over N. Its clause on the `on the glass` line: `the even cadence: N refreshes a picture (the last; F a second), C changes; A pictures aimed (...), L late for their refresh at the hand-over; ...; shown off their refresh O of S (L later, E earlier)`. Read it with the drawn measure: deviation near 0 and above 1.5 near 0 % with `shown off their refresh` a few a block is the cadence working; `late ... at the hand-over` in tens says the pacer could not hand over in time (the game's step, the step rule's hold: N then goes up, `C changes` counts it); `shown off their refresh` mostly `later` says the GPU took longer than its model or the compositor's latch moved; `not aimed: the screen's grid or latch not fitted` in tens after a scene change is the screen's fit refilling. Compare F with the block's `presented fps`: the cadence's cost in pictures a second.

## The refresh rate under Uncapped

The owner's Pixel 10 Pro Fold ran four release candidates under Uncapped: two at 120 Hz and two at
60 Hz (`window: display refresh: 60.00 Hz, 2364x1080 "1"` from the first line to the last), because
Uncapped asked the system for nothing. Under Uncapped the game now asks for the highest rate the
display lists at its current size ([DISPLAY.md](DISPLAY.md#the-refresh-rate-and-the-frame-rate-pin)).
How to read a log:

- `window: frame rate pin: asked 120 Hz (fixed source; the display's highest of 60, 120 at
  1080x2364; the Frame rate row is Uncapped) with ANativeWindow_setFrameRateWithChangeStrategy:
  returned 0`: the ask, the rates it chose from (the display's own list at the current mode's
  physical size, so it can read 1080x2364 where SDL's line reads 2364x1080) and the call's return.
  `(refused)` after a return other than 0 is followed by `Uncapped asks for no rate: the system
  refused the ask (returned R), so it is not made again this run`.
- `window: frame rate pin: Uncapped asks for no rate: <reason>; the system chooses the refresh rate
  as before`: today's behaviour, once per reason: an Android 11 phone (no seamless-only call), the
  list could not be read, no mode at the current size, or one rate only. `Uncapped's ask waits for
  the window's focus`: no new ask while the window has no focus; the next 10 s block asks.
- `window: display refresh changed: 60.00 Hz -> 120.00 Hz, ...` after the ask: the panel switched.
  Its rate comes from the activity's display listener (`IcoActivity` `startDisplayWatch`), not
  from SDL, whose Android side reads the rate only when the surface changes size; no Android log
  in the evidence folders from before this listener holds a change line. Under Uncapped the
  `display refresh:` 10 s lines and every pacing figure read that rate; under a number or Original
  they read SDL's, as before the listener, so a numbered row's log is read as it always was.
- An ask with no change line after it, and the 10 s line still at 60 Hz: the system did not grant
  it (an ask is a vote; battery saver, a thermal limit or a vendor's own policy can keep the panel
  lower; nothing in the log can tell which). A change line with no ask before it: the system
  changed the rate by itself.
- What to compare: the presented rate in the 10 s block against the refresh. Under Uncapped with
  vsync on, presents are one a refresh at most, so at 60 Hz the rate cannot pass 60.

## The thermal state and screen recording

The thermal state and screen recording come from the app's Java side (issue 123;
`port/platform/thermal_text.h`, `port/platform/android/host_android.c`,
`android/app/src/main/java/com/defnf/icopc/IcoActivity.java`). Two static Java methods answer the
native side's asks (`ico_host_thermal`, modeled on `ico_host_vibrate`: cached method ids, one failed
lookup remembered, local references deleted, exceptions cleared): `thermalHeadroom()`
(`PowerManager.getThermalHeadroom(0)`, Android 11; NaN otherwise or when the system is asked too
often, so the native side asks it at most once a second and reuses that answer for the lines
written in between) and `thermalStatus()` (`getCurrentThermalStatus`, Android 10; -1 otherwise). Two listeners
push the changes into `SDL_AtomicInt`s and log them at once, on the activity's thread
(`nativeThermalStatus`, an `OnThermalStatusChangedListener`; `nativeScreenRecording`, on Android 15
and later `WindowManager.addScreenRecordingCallback` with the `DETECT_SCREEN_RECORDING` permission,
a normal one). Both are added in `onStart` and removed in `onStop`, every API behind
`Build.VERSION.SDK_INT`, every native call wrapped as `nativeTrimMemory` is. The getters must run on
SDL's main thread, which is where the window writes its block and around lines. The around
lines come only where the kernel GPU driver's nodes are sampled (above), so on a phone that denies
them the thermal and recording words are in the block line and the change lines only. A Java side without
the methods costs one failed lookup; the block line then says `thermal: not available (...)` once.
What the bridge cannot read: SurfaceFlinger's composition type (whether the system composites the
window or scans it out directly) and the overlays some vendor builds (HyperOS) add are not available
to an app, so a recorder or overlay that does not announce itself through the Android 15 callback
shows nowhere in the log. Lines: `ico_pc: thermal status changed: MODERATE (2) -> SEVERE (3) (run
time 212.4 s)` (the first one, at registration, is from `UNKNOWN (-1)`), `ico_pc: screen recording:
visible (run time 40.1 s)`, and the window's, in [DISPLAY.md](DISPLAY.md#the-stats-lines).

## Issue 123: the hang detector and the pass path

What the issue 123 tablet's logs (Adreno 740, Qualcomm's driver 512.676; the newest with 12 stalls
in 308 s) and issue 211's (Adreno 710, 512.800) say together, and the attempt that follows from
them. The analysis with every row is `build-host/tmp/v0116/design/ADRENO123_v0116.md` (not in the
repository).

- **The stall's length fits the kernel driver's hardware hang detector.** Qualcomm's kernel GPU
  driver arms the hang interrupt on the Adreno 7xx with `hang_detect_cycles = 0xcfffff`, units of
  16 cycles (`gen7_start()`, adreno_gen7.c, and adreno-gpulist.h in
  android.googlesource.com/kernel/msm-modules/graphics): 218,103,792 cycles. At the 710's 1010 MHz
  (its `kernel GPU driver` line before the hang) that is 216 ms; its polled trace measured "nothing
  changed for 211.8 ms" and "208.0 ms". The 740's stalls are 336-415 ms, nearly constant within one
  log at any load; its clock is not readable. The other detectors do not fit: the dispatcher's soft
  timer looks every 200 ms, a preemption that never completes is caught at 10 s
  (`ADRENO_PREEMPT_TIMEOUT`, adreno.h). So the GPU itself stops making progress inside the pass and
  the kernel resets it, skipping the rest of that submission (an inference with a measured fit on
  the 710).
- **Where.** Inside list 0's pass, 12 of 12 in the newest log (`the first: list 0's end`, with a
  later stamp written each time), in stage 12 and in stage 1's opening alike, with a list 0 of 3
  prelit pipelines as with stage 12's full one, no pipeline rare in its block, nothing created, in two
  of them nothing uploaded before it. Every such run began that pass with `vkCmdBeginRendering`,
  with robust access on or off, the VU pre-pass on (the 710) or off (the 740). So the hang follows
  the scene's first pass of a submission, not what it draws or the load.
- **The attempt (on for this class).** On Qualcomm's own driver every render pass is a
  `VkRenderPass` object (`rhi_pass_row.h` `rhi_vk_pass_row_qualcomm`; [RHI.md](RHI.md#vulkan),
  **Render passes**): the same attachments, ops, layouts, barriers and waits, the same picture
  (`rd_pass_objects_ab`), the driver's oldest way of beginning a pass in place of dynamic rendering's.
  Another hypothesis stays untouched: a power transition at the start of the first heavy pass after
  the GPU's idle gap before each replay, which no app can change.
- **Reading the next log.** The device line says `render passes legacy (Qualcomm's own driver
  ...)` and the start line `rhi_vk: render passes: VkRenderPass objects, not dynamic rendering:
  Qualcomm's own driver (...)`. Then the stalls (`rd: GPU clock: ... (stall line N of the run)`,
  `window: present stalls:`, the attempt ledger's `stalls N in the block`) against the newest log's
  12 in 308 s: about as many with the same `list 0's end` says the pass path is not the trigger; none
  in a comparable session says it was; a different first unwritten stamp says the hang moved with
  the path. `RhiStats.passObjects` (the passes begun as `VkRenderPass` objects) and
  `RhiLimits.passObjectsRow` (the row's reason) are the attempt's counter and state for the ledger.
- **The second attempt (taken off).** The tablet's log with the first attempt on (13 stalls with
  the reset sign in about 325 s, every one with `list 0's end` first unwritten) showed the
  `VkRenderPass` path in every block and robust access off: neither changed the stalls. The
  hypothesis tried next: the system's compositor preempts the game's GPU work inside list 0's
  binned pass and the switch hangs; the game's queue was created at high global priority on
  Qualcomm's own driver under Android. It was granted on both Adreno 740 logs that came back and
  changed nothing: the tablet's 15 hangs (waits of 382-412 ms) kept their class and place (`list 0's end`
  first unwritten), its reporter saw the whole tablet slow down while the game ran, and it was one
  of the few things new on the issue 215 handheld (Adreno 740, driver 512.676.53, Android 13), which
  now ends at every start with its GPU reset count rising (47 to 66 across two runs). It was taken
  off on every device (issues 215 and 123): no queue is asked a global priority, and the
  `VkRenderPass` path stays on as it was. Preemption by the compositor is neither shown nor ruled
  out: the granted priority did not move the hangs.
- **Reading the next log for it.** At the start `rhi_vk: queue priority: the driver's default
  (medium), not asked: global queue priority KHR and EXT offered (the game's queue family 0's
  priorities: 3: low, medium, high); the game asks no device for a global priority (...)` (the
  device's offer, read only), and the attempt ledger's `Qualcomm queue at high priority removed
  (...)`. The block's stalls are counted on the `VkRenderPass` row's second count (`Qualcomm passes
  as VkRenderPass objects on N passes (S stalls in the block)`, left out where the row is not
  applicable) and in the clause `; stalls S in the block (a present over 100 ms or a pass over 8
  times its block median and 40 ms; the Adreno attempt on)`: the stall lines' count, not the GPU
  gap line's presents blocked over 50 ms. On the issue 215 handheld: whether the run still ends at the
  start, and the GPU reset count at the start and in the run, against the two runs with the
  priority granted. On the tablet: the hangs (`H of them hangs` summed over the blocks) against the
  15 with it granted, and whether the rest of the tablet still slows down.
- **Which submission hangs (diagnostics only).** A presenting picture is two submissions
  (`rd_submit.c`): the scene's list (the uploads, the VU pre-pass where it runs, lists 0-12 and
  their pieces) and the present's own list, which signals the present's semaphore. The renderer
  keeps each submission's submit time, its lists and the stamps it recorded (`rhi.h`
  `RhiTimestampClock.sub`: stores at each submit, no Vulkan call), and the per-stall line names
  them: `the submissions around it (from the stall's start): replay 2074's 1 of 2 (lists 0-12, 23
  pieces; 25 stamps, 20 unwritten; it holds the first unwritten stamp) submitted at -21.5 ms,
  signalled at or before +365.4 ms (its replay's last's; not seen apart); replay 2074's 2 of 2 (the
  present's list, its replay's present waits on it; 5 stamps, all written) submitted at -21.1 ms,
  signalled at +365.4 ms (the slot's wait's end); ...; in flight at the stall's start: S seen, U not
  known`. What stays unknown: no submission's own signal is read (that would be a Vulkan call on the
  hot path); the slot's last submission's is the recycle wait's end where it blocked, an earlier
  one's is only bounded by it (the port's counter is reached in submission order), and the GPU's
  own start of each is not seen on the single submission wait (no trace there). So the line says
  which submission held the unwritten stamps and whether the present's own list ran after it (its
  stamps written), not when the hung one gave up. If the hung submission is always the scene's,
  the next release can split list 0 into a submission of its own (not shipped: the owner's
  decision, 2026-11-14) and this line says where the next hang lands.

## The stall and logging lines (issues 123 and 179)

What the logs of issues 123 (Adreno 740) and 179 (Mali-G52) on the barrier and wait defaults could
not say, and the hitches they showed. Every line is automatic (no setting), rate-limited, and costs
counters in the hot path.

- **The clock line's two limiters** (`port/render/rd_perf_clock.c` `rd_perf_clock_due`): a stalled
  replay (a slot wait of 100 ms or more, a second run of its first list, a stamp unwritten after its
  work was signalled finished) is written the first 32 times, then every 10th; a counter restart
  alone (an idle GPU's counter going back, everything written, nothing waited for) the first 8,
  then every 100th, each on its own count. Issue 123's start-up had seven idle restarts, which used
  up the old shared "first 8" and left its second and third stalls without a line.
- **The hung list's pipelines** (`port/render/rd_perf_rare.c`, kept by `rd_perf.c`): every pipeline
  list 0 asks for (`rd__get_pipeline`, through the pass ring's note) is kept per replay with its
  lookups, the window's 10 s block counts the replays each was seen in, and a stalled replay's
  clock line is followed by:

      rd: GPU clock: replay 2417's list 0 (the stalled replay): 41 pipelines in 236 lookups; seen in
      under 5 % of the block's 349 replays: pipeline 812 (vu_skin_vs/vu_ps) 3 lookups, in 2
      replays; the most used: pipeline 12 (vu_prelit_vs/vu_ps) 60 lookups, in 349 replays, ...
      (stall line 2 of the run)

  A draw that is drawn rarely and hangs the GPU when it is shows as the rare pipeline common to
  every such line. CPU data only; vertex counts are not in it (they are the draw code's).
- **The automatic captures' game-thread time split** (`port/platform/window_dump_auto.c`,
  `dump_auto.c` `ico_dump_auto_game_text`): the capture line gives the game thread's wait apart from
  the frame's own bytes. The slow-scene dump waits only for the reads of the pictures handed over
  (`rd_thread_reads_wait`; `rd_dump.c` `dumpFrame`'s reads-only mode): `window: slow-scene dump:
  10.3 ms on the game thread (copy 5.8 ms, reads wait 4.5 ms), 2361 ms on the worker (...)`. The
  skin check's capture still drains the render and submit threads: `window: skin-check capture:
  156.1 ms on the game thread (the render thread's work in flight 120.4 ms of it, the frame's bytes
  35.7 ms), ...`. The frame is serialised on the game thread because the ring frame names
  textures, meshes and targets the game thread changes from its next call on; the zip and the file
  writes are the worker's. Issue 179's reporter showed both costs: the frame's bytes at 47.1-56.0
  ms (8.6-10.3 MB) once, and later the drain behind a stalled picture's GPU work (68.8 and 258.6
  ms of 74.6 and 263.2 ms), which the reads' wait does not include.
- **The slow-scene dump in two steps** (`port/render/rd_dump_mem.h`, `dump_auto.h`
  `ico_dump_auto_prepare`): the copy itself cannot leave the game thread (the frame's textures are
  written in place by its next calls, its meshes and targets freed, its ring slot reused), but the
  block it went into was grown on the game thread by doubling from 1 MiB, every page of every
  block touched there for the first time. Now the game thread first measures the frame
  (`rd_dump_retained_frame_bytes`: the same walk, nothing copied), the worker allocates a block of
  that size plus an eighth and 1 MiB and touches its pages, and at a later vsync, once the worker
  says it is made, the game thread copies the frame into it in one pass
  (`rd_dump_retained_frame_into`: exactly the dump's bytes, no allocation of the block, no file,
  no compression) and hands the job back for the zip. The frame is the one picked while the ring
  still holds it, else the next replay at or above the block's mean (the pick's own rule); the
  bytes are those of the old copy for the same frame. The game-thread figure is both steps (the
  measure and the copy, each with its wait for the reads), the worker figure the block's making
  and the zip. Lines of their own: `window: slow-scene dump: frame F had grown past
  the worker's block of N bytes: copied into a block made here instead` (the old way, once: the
  frame measured and written into one allocation of its size since the loss keep's change; the
  line's words are older),
  `window: slow-scene dump: not written: the worker could not make a block of N bytes`, and
  `window: slow-scene dump: not written: no frame of the scene could be copied in 10000 ms (the
  worker's block of N bytes given up)`, each ending `; not counted, the next slow block arms one again` (the dump is not counted as made, the dump before's work and stage restored, `window_dump_auto_slow_lost`; at most three such re-arms a run, after which `; counted (the run's re-arms used up)`), and `... not written: frame F could not be copied; ...` when the copy into a block made here failed too. The skin check's capture is unchanged.
- **The logging's own cost** (`port/platform/log_cost.c`, `window_lines.c`, the log thread's
  counts in `port/platform/android/host_android.c`), once a 10 s block:

      window: logging: 8.0 KB written to the log in the block (every thread's); the window thread's
      10 s lines 1.25 ms (formatting and writing; 0 during a present that blocked, 0 during a late
      game step); the log thread's file writes 42 in 14.5 ms, the longest 9.0 ms (from "rd: GPU
      clock"), 2 of 8 ms or more (1 during a present that blocked, 1 during a late game step);
      logcat 1.5 ms; the pipe at most 2 of 64 KB waiting (never full: no writer waited); captures 1:
      30.8 ms on the game thread (the longest 30.8 ms), 550 ms on the worker (0 during a present
      that blocked, 1 during a late game step); 1 presents blocked, 1 late game steps in the block

  The window thread's time is split into its parts, `(formatting and writing; of it the block's
  records D, the kernel GPU and thermal reads K, the memory reads M, the performance lines P, the
  other lines R; ...)`: the block's last record drain (with `[dev] perf_log`/`perf_passes` the
  CSVs are flushed there), the kernel GPU sampler's block and the thermal state (a JNI ask of
  `PowerManager` at most once a second), `/proc/self/status` and `/proc/meminfo`, the `perf`
  lines' fits and texts, the rest. Formatting the whole block is about 760 numbers (15 KB on the
  owner's Pixel), well under a millisecond on a phone core (0.16 ms on the test machine).

  How the log is written: on Android stdout and stderr are a pipe; each `fprintf` is one `write`
  into it (a copy into the kernel's pipe buffer) and the `ico-log` thread writes the file and
  logcat, so a slow file write (the app's external folder is FUSE-backed) holds the log thread, not
  the game, render or submit thread, until the pipe is full. "never full: no writer waited" is the
  proof for the block; "full" names the one case where logging can hold a game thread. The file is
  never synced; on a hard kill what is lost is what the pipe still held (normally nothing). On Linux
  and macOS each line is one `write` on its own thread; on Windows the streams are buffered and
  flushed once a vsync. A late game step is one 10 ms or more past its period; the overlaps say
  whether a slow write or a capture coincided with a stall, not that it caused it.
- **The piece before each top pass** (`window: GPU top passes:`, `rd_perf.c`
  `rd_perf_pass_agg_text_ex`; `perf classes`, `rd_perf_rank.c`): each entry is followed by the
  piece before it and how often that piece was a full-size render pass, e.g. `shadow count 576x448
  1 draws 3.46 ms after list 0 SCENE 1728x1344 (the last seen; the piece before was full size in 349 of 349)` and, in the classes line,
  `; after list 0 1728x1344 (the last seen; the piece before was full size in 349 of 349)`. On a tile-based GPU a stamp after a
  full-size pass may carry that pass's tile work (issue 123's 3.46 ms for one 576x448 draw), so a
  piece that always follows one and shrinks where it does not is carrying it.
- **Before list 0 and list 0 as one on a tile-based GPU**: the stamp that ends the uploads lands
  inside list 0's work there (the two trade at a constant sum: issue 179's picture with 128.38 ms
  "before list 0" beside a 6.06 ms list 0), so `perf classes`, `perf ranked` and `GPU top passes`
  give `before list 0 + list 0` (the split stays in the CSV), and the ranked line never names
  `uploads` as a saving there. The histogram's top bin prints as `worst 256 ms or more`.
- **The every-replay pass timing, bounded** (`port/platform/window_stall.c`): a present that
  blocks over 50 ms still arms it (`window: every replay timed pass by pass from here on ...`), but
  it now ends at the end of the block in which a stalled replay's passes were compared, or after 3
  blocks with no present blocking: `window: pass timing: back to one replay every 250 ms (the
  stalled replay compared; N times of the run); a present that blocks arms it again`. Issue 179's
  and issue 123's logs had it armed for the rest of the run (19-46 stamps a picture). While both
  kinds of picture are in a block, its cost is measured from the pictures themselves:
  `window: pass timing's cost: GPU span median 67.4 ms with every pass stamped (37 pictures), 64.1
  ms with the list stamps only (111 pictures); against the pictures beside each without pass
  timing: +3.3 ms (the median of 30 pairs)`.
- **What the device offers** (`port/rhi/vk/vk_device.c` `vkr_offer_line`, once at the device's
  start, read-only queries, nothing enabled):

      rhi_vk: offered (read only, nothing enabled for it): calibrated time domains KHR: device,
      CLOCK_MONOTONIC, CLOCK_MONOTONIC_RAW; global queue priority KHR offered, its query too (the
      game's queue family 0's priorities: 4: low, medium, high, realtime); the game's one queue made
      at priority 1.0 with no global priority asked (the driver's default, medium); display timing:
      VK_GOOGLE_display_timing yes, VK_EXT_present_timing no, VK_KHR_present_id yes,
      VK_KHR_present_wait yes

  Whether the compositor could preempt the game's queue (issue 123's T2) and whether a stall could
  be placed on the CPU's clock if the polled wait were used again. The queue clause
  says what the queue was made with: `with no global priority asked (the driver's default,
  medium)` on every device ([RHI.md](RHI.md#vulkan), **Queue priority**; the line after it,
  `rhi_vk: queue priority: ...`, says the same with the offer). The calibrated domains are
  listed whatever the submission wait; they are enabled only with the polled wait, as before. The
  display timing clause (the values above an example) says which of the means of learning when a
  picture reached the screen the device offers, for the evenness line's next step
  ([the evenness line on a 120 Hz phone](#the-evenness-line-on-a-120-hz-phone)); none is enabled
  for it (the present wait is enabled only with `ICO_VK_PRESENT_WAIT=1`). On Android the first
  frame rate pin line is followed by `window: display timing on Android (read only, nothing
  called): AChoreographer frame callbacks reachable (AChoreographer_getInstance yes,
  AChoreographer_postFrameCallback64 yes, AChoreographer_postVsyncCallback yes)`: whether
  libandroid.so has those functions (`dlsym` only; `port/platform/window_display_rate.c`,
  `display_rate.c` (`display_choreo_text`)).
- **The pause picture without its wait** (`port/render/rd_shot_late.h`, `rd_present.c`): on
  Vulkan on a tile-based GPU the pause menu's state picture is copied by the present's own list
  into a readback buffer and read when that frame slot's fence has been waited for by the replay
  that reuses it, as the skin check reads its readbacks. Issue 179's log had each pause's read-back
  hold the render thread 77-79 ms (`rd: state picture: ... read back in 77.6 ms`), a one-shot
  submission and a wait for the queue, after which the GPU idled 56.9 ms. Now: `rd: state picture:
  1612x720 from the 1612x720 output (the box at 0,0), read at its slot's recycle 2 pictures later,
  no wait (63.0 ms after its present)`. No new wait of any kind; a photo, a second request while one
  is pending, and the other backends keep the old read.
- **The thermal and memory asks off the game thread** (`port/platform/window_stall.c`,
  `sys_cell.c`, the log thread's tick in `host_android.c`): the owner's Pixel measured the 10 s
  print's kernel GPU and thermal part at 1.6-2.8 ms: two JNI calls into PowerManager
  (binder calls) on the game thread each block. The log thread, which every Android start has
  (`ico-log`; the GPU sampler runs only where a node is readable, the hints' thread only from API
  33), now asks the thermal state and reads `/proc/self/status` and `/proc/meminfo` once a second
  (not while the app is in the background), outside the mirror's lock, into lock-free last-value
  cells; the 10 s lines read the last answers. `window: the thermal state and the memory figures
  are asked once a second on the log thread; the 10 s lines read the last answers` at the start,
  the thermal line ends `(asked 0.4 s before on the log thread)`. Without the log thread they are
  asked on the game thread as before (never on both: `ico_host_thermal` keeps statics). At the
  start `window: device: Android R (API N), <manufacturer> <model> (<device>)`, from the system
  properties.
- **The other lines named, and the per-thread reads off the game thread**: the logging line's
  `the other lines R` is followed by its parts in order, `(the presents and layout lines a, the
  hold line b, the game thread line's parts, the audio line c, the display and slow scene lines d, the replays
  and VU lines e, the acquire and present lines f, the hints and display rate lines g, the GPU
  lines h, the passes, walk and pixel lines i, the rest j)`, and by `; the log thread's asks N (the
  thermal state T ms, the memory figures M ms the last time)`. Read formatter by formatter, those
  lines only format, except the game thread line's three `/proc/self/task/<tid>/schedstat` reads
  (and the thread list's scan of `/proc/self/task`, about 100 file reads every block): those were
  the bucket's cost on the owner's Pixel, 2.5 ms of the game thread line where every other family
  took 0.01-0.4 ms. They now run on the log thread's tick (`render_thread.c`
  `ico_render_thread_tick`: the three threads' schedstat into cells every second, the thread list
  every tenth second); the game thread line ends `(the threads' run times as the log thread read
  them up to N ms before)`, its deltas running between the log thread's reads, so up to a second
  more or less than the block. Its marks: `the hold line`, `the game thread line's cores and run
  times`, `the game thread line`, `the thread list`. Without the log thread they are read on the
  game thread as before.

## The picture-health report (issue 179)

`port/render/rd_health.h` (the rule, `rd_health.c`) and `rd_health_live.c`. It reports; it switches
nothing off. The Mali-G52 MC2 of issue 179 (driver v1.r32p1) drew a black picture with the release
that brought the index compaction: from the first 3D picture on, every picture's GPU work stopped
after `list 0's start` or `the VU pre-pass's start` (`rd: GPU clock: replay N: ... 16 of 19
recorded stamps came back unwritten after its work was signalled finished (the first: list 0's
end; the last written: list 0's start)` at every replay from 149 on in both of its logs, 410 and
6800 such replays), its timestamp counter restarted (at least 8 and 1200 times), and the fences
still signalled. The same phone's log of the release before had none of either. Lavapipe draws the
reporter's loss dumps the same with the compaction on and off and a bounds audit of the record and
the index lists found nothing out of range, so the cause is not proven; on the Mali-G52 the
compaction now has its own form, every list written by the CPU first and only the fillers by the
GPU, tried by its own start-up test, which reads the lists back and fails on this very sign, and
kept off on the install by its mark after a bad end
([PIPELINES.md](PIPELINES.md#the-mali-g52s-form)).

**The rule.** On Vulkan (the slot clock's stamps). A judged picture is a presented one with VU
draws (a 3D picture; the start-up self-tests present nothing). It is unfinished when its record
carries the GPU's own sign of a reset (`rd_perf_clock.h rd_perf_reset_counted`: recorded stamps
unwritten after its work was signalled finished, its first list run twice, or the timestamp
counter restarted with work queued; a restart after a span with no GPU work, the app away, a pause
or a capture, is not one). 16 of the last 32 judged pictures unfinished meet it, once a run. The
cost: a shift, a 32-bit count and a compare a collected record (`rd_perf.c
rd__perf_collect_gpu`). Checked against the four logs: the Mali-G52's two runs meet it at replay
164 (the 16th unfinished 3D picture, about 0.6 s of 3D at 25 fps); its run of the release before
has no unwritten stamp and no restart (its 110 stall lines are waits of 100 ms or more, which are
no sign); the Adreno 740's two runs (issue 123) have 12 and 13 isolated hangs in about 5 minutes,
the closest 3 within 6 replays, and at most 4 restarts in a 10 s block: never 16 of 32.

The lines:

- Once, when the rule is met: `rd: picture health: 3D pictures are coming back unfinished from
  the GPU: 16 of the last 16 (replay 164, frame 139: 16 of its recorded stamps unwritten after its
  work was signalled finished, the first: list 0's end; 16 of 16 3D pictures in the run); the
  picture is probably black; on for this device: VU record sized from need, flat outputs at the
  provoking corner, one DATE set-up, empty composites skipped, the shadow volumes by the
  stencil-only entry; robust access off (the default; gpu_robust = true turns it on)` (the GPU
  attempts whose attempt ledger rows are on, and the device's robust access). The bug report's
  `report.txt` carries it first among `the log's key lines`.
- Every block, the attempt ledger's row: `picture health on N 3D pictures with stamps unwritten (M
  GPU clock restarts)`; at the start `picture health on (counting: 16 of 32 3D pictures
  unfinished are said once)`, or `not applicable here (only Vulkan's GPU stamps say a picture came
  back unfinished)`.

A loss found at the lifecycle's wait for the GPU as the app goes to the background (`rhi_vk:
vkDeviceWaitIdle(g_vkr.device) failed (VkResult -4)` after `window: lifecycle: will enter
background`) is counted as a lost start at once: `ico_pc: the graphics device was lost at the GPU
wait as the app went to the background; counted now as a start that lost it (the system may end
the app there before the game notices; the next start takes the loss steps)`
([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md)). The reporter's 5-minute run lost the device
there and was ended in the background before the main loop's loss path ran, so its next start
said `no lost start`.

## Ranking the costs and the attempts (issues 179 and 123)

The issue ledger, the attempt ledger and the cost counters are in [ANDROID_DIAGNOSTICS_LEDGERS.md](ANDROID_DIAGNOSTICS_LEDGERS.md).
