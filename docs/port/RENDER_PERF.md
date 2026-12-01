# The renderer's performance records

The per-replay performance record, its GPU timestamps, the 10 s lines built from it and the measurements kept from the phones. The rest of the subject is [RENDER.md](RENDER.md)'s.

A record (`RdPerfRecord`) is filled while a replay runs (its CPU phases and counts), closed with the
RHI's counters, and then waits in a slot per frame in flight until its GPU timestamps can be read
without waiting. The timestamps carry the effect whose work they end, so the record has a GPU time
per list, for the uploads, for the VU vertex pre-pass (`gpuPrepassMs`, from `RD_PERF_TS_PREPASS`
after the uploads to list 0: its passes and, under the render targets, its copies; under the
vertex stores the passes alone; both stamps are bottom-of-pipe, so the first waits for the
replay before as well, and a record that ran beside the replay before's fragment work, which the
barriers allow, shows as a pre-pass near 0: [RHI.md](RHI.md#buffer-barriers-scopes);
`RD_PERF_TS_LISTS` also sends the barriers held back from the record, so its end does not join
list 0's first pass barrier), for the present, and per picture effect
(`RD_PERF_POST_*`: reduction,
fog, motion blur, aura, glow, depth of field, softening, CRT, MSAA resolve, crack fill)
(`port/render/rd_perf.c`; `port/render/rd.h` (`RdPerfRecord`, `rd_perf_pop`)). An effect is the
one the colour target in force belongs to (the softening's and the aura's targets) or the one the
last post sprite names, and a post sprite's ends with its list: the next list starts with its
target's effect, so the motion blur, list 7's last sprite, is the sprite alone and lists 8 to 11
are no effect's (`port/render/rd_replay.c` (`perfTargetPost`, `Replay.perfTargetEffect`, the list
loop)). The same effect (`Replay.perfPost`) also decides what counts as a glow pass (`glowPasses`,
below) and labels each pass in the device-loss pass history (`passPush`), so both follow that
rule too: a pass begun in a later list is counted and labelled by its target's effect, not by the
last post sprite of an earlier list. Nothing drawn depends on it. The window sums them
into its 10 s statistics line, and `[dev] perf_log` writes one line per replay
([DISPLAY.md](DISPLAY.md#the-perf-csv)). The [replay tool](ARCHITECTURE.md#terms)'s `--stats` prints
the same record.

The record also carries the GPU's time before its replay (`gpuGapNs`: its first stamp less the
last stamp of the timed replay before it, the same GPU clock) and, issue 123, how many replays
without timestamps came between (`gpuGapSkipped`: a record whose slot was recycled before its stamps
were read is queued without them, and those are the stall's neighbours); the gap is kept across
them, then holding their GPU work too, and refused only past 60 s either way (`rd_perf_gap_step`,
`port/render/rd_perf_gap.h`; a new device starts it again). A replay whose first stamp is before the
first stamp of the replay before it is not a gap but a restarted clock (the Adreno's counter at a
stall, issue 123: the stall lines printed the counter's run time as "begun 20699.4 ms before the one
before ended"): no gap is measured and `gpuGapBackNs` holds how far back it went
(`rd_perf_gap_step_ex`). The present is timed apart where the
backend can (`presentSplit`: 1 with the driver's call, 2 the lock's wait only, no present call
made; `presentLockMs`, `presentCallMs`, `presentPollMs`: the swapchain
lock's wait, `vkQueuePresentKHR`, the surface poll, `rhi_present_split` on Vulkan) with its end on
the renderer's monotonic clock (`presentEndMs`, the clock of `startMs` and of the window's kernel
GPU driver samples), carried from the submit thread's job (`RdSubmitJob`, `rd__perf_submit_times`)
or filled by the render thread's own present (`rd__present_split_take`). The window's lines around
a present that blocked read them ([DISPLAY.md](DISPLAY.md#the-stats-lines)).

A present's interpolation time (`interpMs`) is measured around `rd__interp_frame` by `rd_present`
and charged to the replay that follows (`port/render/rd_perf.c` (`rd__perf_interp_ms`);
`port/render/rd_interp.c` (`rd_present`)); every present does all of its work at its alpha.

The record also counts the exact blend's cost and the glow's passes (issue 103): `dstDraws`, the
draws recorded through a destination-read shader (`dstBind`); `storagePasses`, the passes begun
without the colour attached; `dstSwitches`, the passes ended and begun again on the same targets
to change between a storage pass and one with the colour (`dstPassMode`; 0 on the attachment read
and the fixed-function blend); `glowPasses`, the render passes begun while the glow (flare, bloom,
the sun's eye blur) draws; `snapshots` and `snapSwaps`, target snapshots copied and the staticBlur
sprites' swaps ([above](RENDER_POST.md#post-passes)); `a1xDraws`, the draw passes that took the above-1x kernels
(the box, the B-spline, the fog's table between its entries: [Above 1x](RENDER_POST.md#above-1x); each planned
pass of a draw counts, so a draw split in two by the AFAIL split or the two-pass blend counts
twice, and the line's "draws resampled above 1x" are such passes), 0 at scale 1. The
window's per-replay line carries them after the exact blends:

```
window: per replay 1803 draws, 61 passes, ..., 0.0 DATE snapshots, 0.0 exact blends, 412 destination-read draws, 28 storage passes, 27 pass switches for the exact blend, glow 40 passes, 6.0 snapshots copied and 4.0 swapped, 3.0 draws resampled above 1x, VU pre-pass 5120 vertices in 180 draws (0.0 draws the old way); in the block ...
```

(the numbers there show the fields, not a measurement). The GPU line before it carries the glow,
fog and the other effects' milliseconds; the two together say what a slow card spends its replay
on. `--stats` prints the counts as a second line, `<dump>: stats: D destination-read draws, S
storage passes, P pass switches for the exact blend; glow N passes; snapshots C copied, W swapped;
A draws resampled above 1x`, and the VU vertex and triangle pre-passes as a third, `<dump>: stats:
VU pre-pass on: 2 passes, V vertices in D draws; F mesh and grid draws the old way; S sprites, T
triangle slots; K VU draws with the ticks' cameras` (`vuPrePasses`, `vuPreVertices`, `vuPreDraws`,
`vuPreFallbacks`, `vuPreSprites`, `vuTriSlots`, `vuTickDraws`: the draws a frame blended between
two ticks draws under the ticks' cameras, `port/render/rd_replay_vu.c` (`doVuDraw`);
[The vertex and triangle pre-passes](PIPELINES.md#the-vertex-and-triangle-pre-passes)), with the
record's write after it, `<dump>: stats: VU record stores: stored by the vertex shaders into the
frame slot's record buffer: ...; pre-pass skipped N frames under M slots (the largest L)` (`targets`
and its words under the render targets, `compute` and its words under the compute dispatches; the
skips are `[dev] vu_prepass_min`'s, `port/render/rd_vu_record.c`); the first stats line counts the
replay's compute dispatches after its copies (`..., C copies, N dispatches; screen prims ...`:
`RdPerfRecord.dispatches`, `RhiStats.dispatches`, the record's under the compute dispatches, 0
otherwise);
the GPU line (`window: GPU ms per replay: ...`) ends with `; VU pre-pass <ms>`, as `--stats`'s
`gpu:` line does
(`port/render/rd.h` (`RdPerfRecord`); `port/platform/window_host.c` (`perf_log`)).

The pixel diet's six counts are in the record too: `alphaOnePass` and `alphaOpaque` (draws the alpha plan
drew in one pass where the plan had two, and without the test and the blending), `fxConstant`,
`fxAdditive` and `fxLocal` (the post sprites drawn by the constant fold with the black sprite's clear, the
premultiplied forms and the local read: [Post passes](RENDER_POST.md#post-passes)) and `vuNoPlanes` (the VU passes drawn
through the no-planes pixel shaders: [Screen planes](RENDER.md#screen-planes)). Each is 0 with its flag off or where
its mechanism does not apply. `rd_replay_tool --stats` prints one line, `<dump>: stats: pixel diet: alpha plan
N one-pass, M opaque; fx plan C constant, A additive, L local; vu no-planes D`, and the 10 s block prints
`window: pixel diet per replay: alpha plan N one-pass, M opaque; fx plan C constant, A additive, L local; vu
no-planes D` after the `window: per replay` line, every block
(`port/render/rd.h` (`RdPerfRecord`); `port/render/tools/rd_replay_tool.c`; `port/platform/window_host.c`
(`perf_log`)). With the profile line (`rd: profile: ... alpha plan on; fx plan on; fx local read ...; VU
planes ...`) the two say from a log alone which of the steps a device took.

### The per-pass timing

The list and effect stamps are written where a list or an effect changes, which is often inside
an open render pass (a pass on SCENE runs on across lists 0 to 2 and into list 4). A GPU that
draws a pass's pixels after the pass ends (a tile-based phone GPU; lavapipe) then puts that work
in the stretch where the pass ends, not where it was recorded (and a driver may end the pass at
the stamp and begin it again, loading and storing the target once more). Measured on lavapipe with the
issue 102 Mac frame at Original 1x: the fog effect reads 39.6 ms, while removing the fog's command
(`--nop 4:17`) leaves the frame's total where it was (248.6 against 248.7 ms) and removing it with
the sprite after it (`--nop 4:17 --nop 4:23`) takes 6.8 ms off; the list-4 stretch still reads
33.4 ms with both gone. So a list's or an effect's time on such a GPU is not its own cost.
`[dev] perf_list_stamps = false` (`ICO_RD_PERF_LIST_STAMPS=0`) writes only the stamps outside
every pass (the replay's start, the pre-pass's, the lists' start, the present's end), logging
`rd: GPU list and effect timestamps: off ...` once: the lists' and effects' times read 0 while the
GPU total of a present and the per-pass timing stay, so a phone's `window: N replays: ... GPU N
ms` with and without it says what the stamps inside passes cost there (`port/render/rd_perf.c`
(`stamp`)).

The per-pass timing measures each piece of GPU work between stamps written outside any render
pass. The replay names each piece as it begins it (`rd__perf_pass`, before the piece records
anything): the uploads at the head (`uploads`), the VU vertex pre-pass and its copies
(`VU pre-pass`), every render pass of the lists (`render pass`: `beginPass`, a clear's own pass,
the COLCLAMP 0 wrap's, the shadow count's one draw and its reduction above 1x, both named
`shadow count WxH` in the lists below, not the count target's `list 3 temporary`:
`RD_PERF_ID_SHADOW_COUNT`, [WORK_BUFFERS.md](WORK_BUFFERS.md#the-shadow-count-in-one-draw)), a target copied into another
(`copy`, `doCopy`), a target copied into its snapshot (`snapshot`, `takeSnap`), the DATE
snapshot's pass (`DATE snapshot`, `dateSnapshot`), the fog's depth read made ready (`fog depth
read`: the copy path's copy, the buffer path's transfers, the table's upload, before the fog's
pass), the exact blend (`exact blend`, `doExact`), the MSAA epoch's spreads and resolves (`MSAA
resolve`, `msaaUpsample`, `msaaEnd`), a shadow reset's stencil clear as a pass of its own
(`stencil clear`) and the present (`present`: DISPLAY onto the window and the CRT filter), with
the display wait before it (`display wait`, at the window's size: no pass, the stretch from the
scene list's last command to the present's own list's first, [below](#the-presents-own-list))
(`port/render/rd.h` (`RD_PERF_PASS_*`, `RdPerfPass`); `port/render/rd_replay.c`,
`port/render/rd_replay_vu.c` (`rd__vu_prepass`)). Every replay counts its pieces by kind and its
render passes by effect (`RdPerfRecord.passKinds`, `passEffects`). A timed replay also writes a
timestamp at each piece's start, `RD_PERF_TS_PASS0` (32) plus the piece's index, keeping the
barriers the backend holds back held (so the barriers recorded are an untimed replay's), and one
after the last piece (`rd__perf_pass_end`, before the last list ends); a piece's GPU time is its stamp
to the next one's, so it includes the barriers before its first command and nothing of another
piece. Its draws and pipeline binds are the RHI's counters between the two, its CPU time the
replay's recording of it. Each frame slot has 256 timestamps (`RHI_MAX_TIMESTAMPS`,
[RHI.md](RHI.md#the-interface)), so a replay times up to 222 pieces; a replay that begins more times
the rest with the last and says so (`passPartial`). The pieces wait for their times with the
record and then in a queue of 8 replays for `rd_perf_passes_of` (`port/render/rd_perf.c`, "the
passes").

Which replays are timed: every replay with `[dev] perf_passes = true` (`ICO_RD_PERF_PASSES=1`,
[CONFIG.md](CONFIG.md)); otherwise the first replay at least 250 ms after the last timed one
(`RD_PERF_PASS_EVERY_MS`), at most 40 in a 10 s block, for the window's summary, until the first
present that blocks over 50 ms on Vulkan (issue 123): from then on every replay is timed until a
stalled one is compared or 3 blocks pass with none (`rd_perf_passes_arm`, no CSV; the window says so once, `window: every replay
timed pass by pass from here on Vulkan (a present blocked 359 ms at replay 2941): the next stalled
replay's passes are compared with the block's`), so the next stalled replay has its pieces. Only a
record that carries the present split arms it (`rd_perf_passes_arm_backend`: the Vulkan backend,
MoltenVK included): never on OpenGL, where every stamp of a timed replay reads the GL clock
(`glGetInteger64v(GL_TIMESTAMP)`, which may hold the CPU until the driver has taken the commands
before it), nor on Direct3D. Not on iOS (as the effect stamps). At start the renderer says which:

```
rd: GPU pass timing: one replay every 250 ms, each pass timed apart, for the 10 s summary; [dev] perf_passes = true times every replay
rd: GPU pass timing: every replay, each pass timed apart ([dev] perf_passes = true, ICO_RD_PERF_PASSES=1; the window writes ico-pc-passes.csv)
rd: GPU pass timing: off (no GPU timestamps)
```

The window's 10 s block has three lines from it, after the `GPU ms per replay` line
(`port/platform/window_host.c` (`perf_log`, `perf_passes_add`); `port/render/rd_perf.c`
(`rd_perf_pass_agg_text`, `rd_perf_pass_kinds_text`)):

```
window: GPU top passes: list 0 SCENE 848x448 420 draws 4.12 ms, glow WORK1 256x128 10.0 passes 10 draws 1.21 ms, ... (5 of 47.0 passes a replay, 16 timed replays; passes under 0.05 ms: 31.0 a replay, 0.62 ms)
window: passes per replay 47.0: render passes 32.0 (lists 9.0, reduction 1.0, fog 1.0, glow 17.0), uploads 1.0, VU pre-pass 1.0, copy 15.0, snapshot 0.5, DATE snapshot 1.5, fog depth read 1.0, present 1.0
window: CPU walk ms per replay by list 0-12: 1.10 0.05 ... 0.20; uploaded KB per replay: textures 57, meshes 27 (interpolated 20), uniform blocks 820, VU streams 30, other 61
```

(the numbers show the fields, not a measurement). A timed replay whose present blocked 250 ms or more
also gets, before its pieces join the block's, `window: stalled replay 2941 (present 352 ms, GPU
71.3 ms against the block's 27.0): the first pass 52.1 ms (the block's 1.2: it waits for the
display's image), the other 46 timed passes 27.0 ms (the block's 25.8); list 0 SCENE 3048x2032 52.1
ms (the block's 1.2), ...; 31 of
45 passes over 2x their block mean, the rest within 1.3x; 2 under 0.05 ms left out (16 timed
replays in the block so far)` (the first 8, then every 100th; `rd_perf_pass_grow_text`,
`rd_perf_pass_agg_mean`; `port/platform/window_stall.c`): its display wait apart (`the display
wait 38.4 ms (the block's 20.1), the other 46 timed passes ...`: the present's own list alone waits
for the window's image), or in a record without one its first render pass, since the GPU's wait
for the display's image (the acquire's semaphore at the first colour write) landed inside that
pass's stamps before the present had a list of its own, against the other timed pieces summed with the sum of their block means (the
first pass grown alone is the display holding the image, not a slow GPU), then its five most
expensive pieces each with
the block's mean of a piece like it (`(new to the block)` for one the block has none like), then
how many of its pieces with a block mean of 0.05 ms or more took over twice that mean, and the
largest ratio of the rest. Every piece grown about alike is the GPU running slow as a whole (its
clock, another client between its passes); one or a few grown by hundreds of ms is one piece of
work the GPU stopped in (a fault's recovery); none grown with the replay's span long is time
outside the pieces, before the first (the display's image) or after the last. The top passes are the timed replays' pieces
summed by what they are (label, target, size; the label is the effect for a render pass of one,
`list N` for another render pass, else the kind), the five most expensive, each per timed replay
with its passes (where it is not one a replay) and draws; the tail says how many pieces a replay
has and how many of them took under 0.05 ms, the size of a tile-based GPU's fixed cost of a pass.
The second line is the count by kind for every replay (no timestamps needed), from which the
fixed part of a tiler's frame can be worked out. The third splits the walk's CPU time by list
(each list from the lists' start or the list before to its end, binds included:
`RdPerfRecord.walkListMs`) and the upload ring's bytes by what they carry (`uploadTextureBytes`,
`meshUploadBytes` and of it `uploadInterpBytes`, the interpolation's scratch meshes,
`uploadUniformBytes`: every DrawCB, VuCB, VuBoneCB and FrameCB written (`uniformGroup`,
`rd_replay_vu.c` `cbCopy`), `uploadStreamBytes`: the VU streams without a mesh and the grids'
index lists; other: the screen prims' vertices, the fog's table, alignment). With `[dev]
perf_passes` the window also writes every piece of every replay to `ico-pc-passes.csv`
([DISPLAY.md](DISPLAY.md#the-perf-csv)). The replay tool's `--pass-times` (with `--stats`) times
the warm replay pass by pass and prints one line a piece, `<dump>: pass N: <label> <target> WxH,
list L, D draws, B pipeline binds, GPU <us> us, CPU <us> us`, then `<dump>: gpu top passes: ...`
and `<dump>: passes ...` as the window has them (`port/render/tools/rd_replay_tool.c`).

#### The present's own list

A presenting replay records two command lists: the scene's (the uploads, the pre-pass, lists 0
to 12) and the present's pass alone (`port/render/rd_submit.c` `rd__submit_frame`). The scene's
list ends on the render thread (`rhi_end_commands` is a slot call,
[RHI.md](RHI.md#the-interface), "Frame slots and the submit thread") before the present's begins, and both go to
the submit thread's job (`RdSubmitJob.cl`, `cl2`), whose tail ends and submits them in that order
and then presents (`rd_submit_queue.h` `rd__sq_tail_steps`; the inline path runs the same steps).
On Vulkan the acquire's semaphore is waited on by the submit of the list that uses the window's
image only (`port/rhi/vk/vk_cmd.c` `vkr_submit_batch`, `VkrCmdList.swapImage`): a semaphore wait
holds `COLOR_ATTACHMENT_OUTPUT` for every command of its batch, so with one list the scene's
off-screen passes waited for the presentation engine too, and on issue 179's Mali that wait was
38 to 84 ms of every 88 to 143 ms scene picture, in whichever pass wrote colour first. Now the
scene's passes run while the presentation engine still holds the image, and only the present's
pass waits. Direct3D and OpenGL submit the two lists as they come (two submits a picture were
already normal there). The pixels are those of one list: the second list's opening barrier orders
it after the first, the DATE and MSAA epochs closed before, and the present reads DISPLAY through
barriers of its own. At start the renderer says so:

```
rd: present: the present's pass is a list of its own, submitted after the scene's; only its submit waits for the display's image (Vulkan: the acquire semaphore at COLOR_ATTACHMENT_OUTPUT)
```

and, should the backend have no list left for the second (`VKR_MAX_CMD_LISTS` a frame slot),
`rd: present: no command list left for the present's own list (N times so far): this picture is
not presented` (the first, then every 100th; its image is the next acquire's). The display wait is
`RdPerfRecord.gpuDisplayWaitMs`: from the scene list's last stamp to the present's list's first
(`RD_PERF_TS_PRESENT_BEGIN`), inside the replay's span (`gpuMs`; the pace policy reads the span less this wait,
`rd_perf_pace_gpu_ms`, so the wait for the screen's image does not count against the GPU:
[DISPLAY.md](DISPLAY.md)), and the `display wait` piece of a timed replay
(`display wait window WxH N ms` among the top passes). It holds the wait where the GPU writes that
stamp only once its batch's wait is over (a driver that waits whole batches); where the wait holds
colour output alone, as issue 179's Mali log shows (its first stamp came before the wait, which
sat in the uploads piece when the picture was one list), the stamp is early and the wait shows in the `present` figure instead:
a present far above its usual 2 to 4 ms there is the display's image. The window's replays line
carries both (`... 11-12 1.0, display wait 38.4, present 2.0`), the per-replay counts the queue
submits (`submits 2.0`: the two lists), the CSV `gpu_display_wait_ms` and `submits`
([DISPLAY.md](DISPLAY.md#the-perf-csv)), and the replay tool's `gpu:` line `display wait` before
`present`. Without the list stamps (`[dev] perf_list_stamps = false`) the present's list's stamp
is not written and the display wait reads 0 (the present figure keeps the lists, as before).

### The split lines

Three lines of the 10 s block split a figure the others give whole (`port/render/rd_perf_split.c`,
added by `port/platform/window_perf_rank.c` with the perf lines; pure, `rd_perf_split_test`; the
report reader's section 9, [REPORT_READING.md](REPORT_READING.md)):

    window: VU pre-pass: the record of 0 of 510 replays ended before the one before ended (its end stamped at the compute stage; a driver that writes that stamp at the pipeline's end reads 0 of 510)
    window: shadow levels a picture (510 timed replays, 509 with the levels; GPU ms, each pass timed apart): SHADOW0 step 1.20 ms, tent 2.24 ms; SHADOW1 step 0.31 ms, tent 0.35 ms; SHADOW2 step 0.08 ms, tent 0.09 ms; all 4.27 ms in 6.0 passes
    window: stores a picture by target (510 timed replays; MB of colour/depth each piece's render passes stored, by its class and colour target, the largest first): list 0 SCENE 9.7/12.2, before list 0 15.5/0.0, ... (8 of 14; all 86.9/22.2 MB)

- **The VU pre-pass's end at the compute stage.** On Vulkan under the narrow barrier scopes
  (`RhiLimits.wideBarriers` false: desktops, Imagination's phone GPUs; never under the wide ones,
  whose lists stay as they were), with the pre-pass's record by compute and some of it
  dispatched, the replay writes one more stamp just before the one that
  ends the pre-pass (`RD_PERF_TS_LATE` or `RD_PERF_TS_LISTS`): `RD_PERF_TS_PREPASS_STAGE`, the
  slot's last index, at `VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT` (`RHI_TIMESTAMP_COMPUTE_STAGE`)
  where every other stamp is at the pipeline's end. It is written once every command before it
  has finished its compute work, so it can land before the picture before's fragment work ends;
  it orders nothing (the barriers held back stay held back) and joins no stretch: the GPU figures
  and the slot's clock line do not read it. `RdPerfRecord.gpuStageLeadNs` is the timed replay
  before's last stamp less it, taken only when that replay was timed right before this one;
  over 0 the record ended before that replay ended, which no stamp at the pipeline's end can
  show (the `0 begun before the one before ended` of the `GPU between replays` line is 0 by
  construction). Under the wide barrier scopes every buffer barrier holds the record behind
  the earlier fragment work, so the stamp is not written there and the line is absent; under the narrow scopes
  ([RHI.md](RHI.md#barrier-scopes-and-the-submission-wait), the device table's `NARROW_SCOPES`
  on Imagination's phone GPUs) a count over 0 is the overlap, and its lead how much. A driver
  may write a stage's stamp at the pipeline's end; 0 then says nothing either way, and the
  `VU pre-pass` figure and the GPU span decide.
- **The shadow levels by pass.** Each level's step (from the count or the level before) and its
  tent (the blur across and down, the cuts' one pass, or the clear of an empty count) is a piece
  of its own; `rd_shadowres.c` marks it (`RdPerfPass.sub`, `RD_PERF_SUB_SR_STEP` or `_TENT`,
  through `rd__perf_pass_sub`), so the top passes' `SHADOW0 ... 2.0 passes` splits into the two.
  The shadow count's check passes on SHADOW0 carry no mark. A pass whose stamp is missing is
  counted with no time. The share of the step's texels that took the empty-area early-out is not
  in a line: it needs a replay of a dump (`--fine-check`).
- **The stores by target.** The timed pieces' colour and depth stores (the bytes their render
  passes ask a tile-based GPU to write back, [The per-pass timing](#the-per-pass-timing)) by the
  piece's label (the classes line's names: `list 0`, an effect, `before list 0` for the uploads'
  stretch on a tile-based GPU, which holds the new targets' clears) and its colour target, eight
  at most with the count kept; the whole is every piece's. A piece's render passes all count for
  its own target: a pass begun without a piece of its own (the new targets' clears) counts for the
  piece it falls in.

### The gap in numbers

One line of the 10 s block says how far the pictures overlap on the GPU, from the CPU's side
(`port/render/rd_overlap.c`, the pure rule, `rd_overlap_test`; `rd_overlap_live.c`, the
renderer's own; printed by `port/platform/window_perf_rank.c` after the split lines; the report
reader's section 11, [REPORT_READING.md](REPORT_READING.md)):

    window: the gap in numbers (600 pictures; the CPU's monotonic clock: each picture's first submit call against the end of the picture before as the CPU saw it, by the frame slot's wait that blocked until it in 590, by the first counter read that found it done in 8 (a bound: at most that read late), not seen in 2): recorded while the picture before was unfinished 598 (of them 10 not yet handed to the GPU), submitted while it was unfinished 560; written while an earlier picture that reads the same buffer was unfinished: mesh ranges again 12 of 30 pictures (480 of 1200 KB), textures in place 3 of 4 (64 of 96 KB), the VU record 0 of 600; from such a write's submission to that picture's end: shortest 0.42 ms, median 3.10 ms (15 writes, 14 of them against an end seen by a blocked wait); mesh ranges written again in place while an earlier picture that may read them through the vertex stage was unfinished 0 of 0 pictures (0 of 0 KB)

- **Why not the stamps.** Every GPU stamp is written at the bottom of the pipe, so a picture's
  first stamp waits for all the work before it: the `GPU between replays` line's `0 begun before
  the one before ended` is 0 by construction. This line uses one clock, the CPU's monotonic one
  (`rd__now_ms`), on both sides.
- **A submission's time** is the picture's first submit call (the hand-over: the submit thread's
  `gpuHandOver`, or `rd_submit.c` where the render thread submits itself).
- **An end's time** is when the CPU saw the picture's last submission done. The frame slot's
  wait (`rhi_wait_frame`, `rd__wait_frame` and the render thread's slot ahead) that blocked
  for 0.2 ms or more (`RD_OV_BLOCKED_MS`) gives the newest picture it finds done the wait's
  return: the end plus the wake-up. Every other end is the first read of the submission counter
  (`rhi_submitted_finished`, no wait: at every hand-over, every record's start and after every
  frame slot's wait) that found it done, so at most the time since the read before late: a
  bound. `not seen` counts pictures dropped from the eight followed at once before an end was read.
- **Recorded while the picture before was unfinished**: at the replay's start (after its frame
  slot's wait) the picture before was not yet handed to the GPU (queued on the submit thread) or
  was read running. **Submitted while it was unfinished**: the hand-over's read found it running.
- **The writes.** A mesh the arena already held, written again (`rd_upload.c`
  `rd__upload_meshes`: a morph's new vertices, into a fresh range of the same buffer since
  [NATIVE_DRAW.md](NATIVE_DRAW.md#the-arenas-rewrites); the arena is one buffer every picture's VU
  draws read); a texture written in place (an image that already existed: earlier pictures sample it);
  the VU record (one buffer a frame slot). A picture's writes of a kind are over an unfinished
  reader when, at its hand-over, the newest earlier picture that reads that buffer (the arena:
  one with VU draws; a texture: any; the record: the last one of the same frame slot that wrote
  its record) was read running. A first upload into a range the arena reuses is not counted.
- **The samples**: each such kind's writes of a picture give one: its submission to that reader's
  end. The shortest and the median of a block's (the median over the first 512), and how many
  against an end seen by a blocked wait (the others are bounds, too long by at most the time
  between reads). The VU record's count is 0 where the frame slot's wait orders it (the wait for
  the slot's last picture comes before its record); a count over 0 there is a third picture in
  flight.
- **In place.** The last part counts the mesh writes into a range a picture not yet past its
  frame slot's fence drew from (the arena's in-place writes): the pictures with such writes, of
  them those whose reader was read running at the hand-over, and their bytes. A rewrite goes to a
  fresh range, so this is `0 of 0` but under the tests' `ICO_RD_ARENA_IN_PLACE=1`.
- **Not known.** Where the backend cannot read a submission's end without a wait (the fence ring
  of a Vulkan 1.1 driver, OpenGL, Direct3D: `rhi_submitted_finished` -1): `window: the gap in
  numbers: not known (N pictures; the backend cannot read a submission's end without waiting for
  it)`.
- **Its cost.** A few counter reads a picture (the hand-over count's own kind of read, which the
  submit thread already makes) and a spin lock: no wait, nothing recorded into a command list.
  An rc build's bench ([ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#the-bench-in-a-release-candidate))
  is drawn through the same path, so its replays are counted too; its live picture check
  ([ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#the-live-picture-check)) keeps these figures
  for the picture it takes.

### The pixel cuts' records

The [integer forms](SHADERS.md#integer-forms) (REPEAT's mask, `fx_sprite_ps`'s division and its
coverage at scale 1) give the same bytes and shorten the executed path of `fx_sprite_ps`,
`sprite_texa_ps`, `vu_texa_ps` and the GS-mipmapped sprite entries. Their timings, from
`rd_replay_tool DUMP out.png --stats` on lavapipe (Mesa 25.0.7, `ICO_RD_BLEND=fixed`): the issue 95
title frame (`loss-20261015-100428-lost.rddump`, Original 1x 4:3) and the issue 102 Mac frame
(`frame-20261015-161933-v4251.rddump`, 688x448 16:9). The tool without the cuts (8c97d3cd8) and the
tool with them ran interleaved, three pairs per setting on the same host, the fastest of each: a
lavapipe timing is wall time on shared cores, so only an interleaved pair is comparable (a first
"after" run taken beside other work came out 2.4 times slower than its "before" on the Mac frame).
GPU milliseconds a replay; lists 0, 3, 4, 7 and 11; the effects glow and fog. The motion blur's
effect time is not comparable across the pair: without the cuts it took lists 8 to 11 with it
(the attribution ended at the next TARGET, [above](RENDER.md#performance-records)); list 7 holds the
sprite on both sides.

| frame, setting | without the cuts: total; lists 0, 3, 4, 7, 11; glow, fog | with the cuts |
| --- | --- | --- |
| title, Original 1x | 131.9; 43.6, 11.4, 8.6, 60.6, 2.0; 53.4, 8.5 | 123.2; 48.1, 11.6, 5.3, 50.6, 1.9; 44.4, 5.2 |
| title, Original 1x, `ICO_RD_NO_DUAL=1` | 158.4; 56.0, 16.8, 10.6, 62.9, 4.2; 55.1, 10.5 | 150.5; 59.8, 20.4, 9.8, 48.5, 4.7; 42.7, 9.8 |
| title, `--enhanced --resolution 2x --present 1376x896` | 467.9; 47.1, 55.5, 30.1, 308.3, 8.2; 277.9, 30.0 | 416.0; 45.4, 63.2, 24.2, 257.2, 7.4; 234.3, 24.2 |
| Mac, Original 1x | 284.9; 77.6, 15.3, 67.9, 68.4, 36.3; 57.3, 67.9 | 247.0; 90.4, 14.8, 39.6, 51.0, 36.7; 43.2, 39.6 |
| Mac, `--enhanced --resolution 2x --present 1376x896` | 809.2; 89.5, 70.7, 120.2, 343.1, 141.3; 303.1, 120.2 | 686.6; 74.7, 75.0, 72.1, 290.6, 132.8; 250.3, 72.0 |
| Mac, the same with `--glow-original` (those tools' work buffers at their GS sizes) | 771.8; 77.5, 71.6, 124.0, 322.7, 135.1; 283.6, 123.9 | 666.7; 79.6, 77.0, 70.2, 260.4, 134.4; 229.2, 70.1 |

On this proxy the glow chain (list 7) runs 16 to 25 percent shorter, the fog's list 4 (the fog
sprite and the depth copy's read) 20 to 45 percent, the whole frame 5 to 15 percent; the 3D
lists 0 and 3 move inside the run-to-run spread (no vertex shader changed; list 0's draws are
the same). The alpha-test merge (the AFAIL split under [Pipelines](RENDER.md#pipelines)) is in the "with" column
too: 9 fewer draws on the title frame, 42 on the Mac frame, the pictures byte for byte the same.

The module sizes (`tools/check_spirv.py --sizes`, words / instructions / blocks):
`fx_sprite_ps` 8,536 / 2,058 / 350 without the cuts, 9,323 / 2,260 / 390 with them;
`sprite_texa_ps` 10,181 / 2,401 / 378 and 11,501 / 2,761 / 468; `vu_texa_ps` 10,346 / 2,443 /
384 and 11,666 / 2,803 / 474; `sprite_ps` 7,548 / 1,792 / 269 and 7,812 / 1,864 / 287. The
modules grow (each REPEAT coordinate keeps both forms behind its branch) while a pixel runs
fewer instructions: no `OpSDiv` in `fx_sprite_ps` (a division is 19 straight-line instructions,
one of them a float divide), no `OpSRem` on a power-of-two size, no float divide at scale 1.

The two per-draw lookups hash 8 bytes a step (`port/render/rd_hash.c` `rd__hash_words`: the
uniform blocks' cache, `rd_replay.c` `uniformOffset`, every DrawCB of 144 bytes; the pipeline
index, `rd_pipeline.c` `keyHash`, every draw's key): a 64-bit multiply and xorshift a word where
FNV-1a took a multiply a byte, 18 dependent steps for a DrawCB in place of 144. The hash only picks
a slot (a hit is still `memcmp` or `keyEqual`), so the bytes every draw reads are the same on every
device; which blocks share a slot moves, so a replay may write a repeated block to the ring once
more or once less (`uploadUniformBytes`, the ring's bytes). No `DIVERGENCES.md` row. Its saving is
an estimate (about 0.3 to 0.7 ms a picture in the cage at the phone's 700-800 MHz, the design's
C.2) until the CPU phases' line below measures the walk.

The lamps' pass on WORK2 under the glow's lamps plan ([RENDER_POST.md](RENDER_POST.md#the-lamps-glow-for-less))
loads, clears and stores only the lamps' tiles and those the frame before lit. Its records: the
10 s `window: lamps: N lamps passes on WORK2 with an area (P % of their texels loaded and stored;
X MB not cleared, Y MB of colour and Z MB of depth not stored, W MB of depth not loaded), M whole
(why); B bands left lazy`, `RdPerfRecord.lampsAreas`, `lampsWhole`, `lampsWhy`, `lampsPads`, the
area (`lampsAreaX`, `Y`, `W`, `H`, `lampsAreaTexels` of `lampsTexels`) and the bytes it saved
(`lampsSavedClear`, `lampsSavedColorStore`, `lampsSavedDepthLoad`, `lampsSavedDepthStore`:
`rhi_traffic_pass_sum` of the pass whole less of the pass with its area, the figures the `perf
scene` line's traffic sums), and `rd_replay_tool --stats` `stats: lamps ...`. On the boot corpus's
title frame (`rd-00400`, 512 x 512 GS at the phone's 2364 x 1080, replayed on lavapipe by the
int-built tool of 2026-11-12 before this change) the lamps lit 14,550 texels of WORK2, in 240 of
its 2,516 tiles, all in rows 0 to 363: the bounding box of those tiles is 888 tiles (35 %), a
lower bound of the area the code takes (its boxes are the meshes' bounds, not their coverage).
At that share a lamps picture moves about 65 % less of WORK2's 9.74 MB clear and 9.74 MB store and
of SCENE's 9.74 MB depth load, about 19 MB, before the measurement on the phone.

### The CPU phases

The 10 s line `window: N replays: CPU ...` splits a picture's render-thread time into interp, upload,
walk, bind and submit; `port/render/rd_cpu_phase.c` splits the first three further, for the next
CPU cuts to choose among (the design's C.3), in one line after the late passes' and the aura
paste's (`rd_cpu_phase_line`, `port/platform/window_host.c` `perf_log`):

```
window: CPU phases ms a picture over N pictures (R a tick): interp copy C, index I (Q pairings made for Y blended pictures), blend B, morph M, unmatched U, hash H (K of the pictures hashed), the rest F; upload cull X, ring G, acquire and begin A, join J, meshes E, scans: layer L, fades D, the store plan's walk S, present plan P, clears K; walk pre-pass V, late uploads T, lists W; per picture P pipeline look-ups (H hits), B uniform blocks looked up (Z hits); 22.0 clock reads a picture
```

- interp (`rd_interp.c` `rd__interp_frame`): copy is `copyFrame`, the snap test and the keyed draws'
  count; index `rd__pair_begin` (`rd_interp_pair.c`: the pairing's tables, `buildIndex` and
  `indexCur`, made at a tick pair's first blended picture, the kept answers taken up at its later
  ones; Q the pairings made, Y the pictures that blended, so Y less Q replayed a kept pairing:
  [What a tick pair keeps](RENDER.md#what-a-tick-pair-keeps)); blend the cameras' set-up and
  every draw's `matchOf` and blend (the pairing's per-draw half is inside blend: splitting it would
  take a clock read a draw); morph the other mesh draws' streams; unmatched `unmatchedPass`; hash
  `outHash` on a still picture (K: how many took it); the rest `feedback`, the held glow and the
  velocity's attach;
- upload (`rd_replay.c` `replayFrame`): cull `rd__vis_frame`; ring the overlay's collection and the
  ring's size; acquire and begin the present's acquire, the command list and the late uploads'
  reserve; join `rd__join_parts`; meshes `rd__upload_meshes`; the scans `rd__layer_scan`,
  `rd__fades_fold_scan` and the store plan's one walk with every consumer (pass area, pass cut, the
  glow's fold and light plan, DATE's cut, the shadow box, the window with no volume, the late
  pass, the volumes' merge); present plan `rd__present_scene_begin`; clears
  `rd__clear_new_targets`;
- walk: pre-pass `rd__vu_prepass`'s recording, late uploads `rd__upload_late`, lists the lists to
  `rd__store_plan_end` (bind time inside them, as in the CPU line);
- the per-draw look-ups: `rd__get_pipeline`'s index probes and hits, `uniformOffset`'s cached
  blocks (256 bytes or less) and hits; R is pictures over the distinct frames replayed.

The cost of the timers: a clock read (`rd__now_ms`: `clock_gettime(CLOCK_MONOTONIC)`,
`QueryPerformanceCounter` on Windows) at each group's start and each phase's end: 8 an
interpolated picture, 11 an upload, 3 a walk, the line's last figure; none a draw. A read is tens of
nanoseconds on the phones' vDSO clocks [not measured here], so under a microsecond a picture; the
look-ups are a plain increment each, folded into the 10 s atomics once a picture.

A shadow window with no volume ([RENDER_POST.md](RENDER_POST.md#a-shadow-window-with-no-volume))
fills `noVolumeKept`, `noVolumeOpen` (with the open pass's `noVolumePassW` x `noVolumePassH` and
`noVolumePassDepth`), `noVolumeClears`, `noVolumeLevelTexels`, `noVolumeSkipped`, `noVolumeWith`
and `noVolumeWhy[]` (`RD_NV_WHY_*`, `port/render/rd_no_volume.h`); the window's `; no volume:` clause
and the tool's `stats: no volume ...` line read them. On the corpus title frame rd-00400 at the
phone's recipe the window it takes is 4 passes and about 44 MB of attachment traffic a picture in
the design's `--nop` measurement (a pass less with the four zero clears the code records: see the
section). Off by default in this release (the PowerVR phone flickered with it on, cause not
found); its saving on the phone was not measured.

### The walk's CPU

Cuts of the render thread's own CPU that leave the commands the GPU gets the same (the same draws,
pipelines, bind groups, ring bytes and offsets, in the same order) are counted in clauses of the
10 s `window: render CPU:` line ([Culling](#culling); `port/render/rd_walk_cost.h`), after the
culler's:

```
; the pre-pass 1.85 ms a picture over 172 pictures: entries 0.60, pipelines 0.05 (120 looked up, 2145 from the memo), items 0.70, sort 0.10, batch draws 0.40; the VU blocks' copies outside the ring 760 KB a picture of the stack form's 3270 KB (962 sources, 54 with a VuBoneCB, 860 merge takes); the VU plans 1240 a picture, 1105 of them kept from an equal key; the cut rule's bound 60 looked up a picture (1.20 M loop steps left out); the pipeline look-ups 2416 a picture, 1300 of them answered by the last hit's entry (no hash); the commands' VuCB copies 1100 a picture of the copying form's 3900; the VU DrawCBs 1900 a picture, 1850 in the memo's reach, 1700 of them kept from an equal key
```

- *The pre-pass's parts.* The VU pre-pass's recording (`rd_replay_vu.c` `vuPrepassRun`, the CPU
  phases' `walk pre-pass`) split by its steps: entries (every mesh, grid and particle command's
  source, its rows, the record made), pipelines (the slots and each entry's record stages looked
  up), items (passes V and T: each stage's VuCB into the ring and its group 1) less the batches'
  sort and batch draws (`preBatchesDraw`). Four clock reads a pre-pass and three a batched pass,
  none an entry. The clause is there only in a block where the pre-pass recorded.
- *The record stages' pipelines once a tuple.* An entry's record stage keys (`vuPreKeys`: its
  pre-pass entry, the rule stage, the tick stage under the masks R and G with ticks, the planes
  stage; the sprite stage for a particle command) are a function of its pre-pass entry, the rule
  stage's shader and whether it has ticks; every other field is the renderer's state, which none
  of the look-ups changes. So within one pre-pass the first entry of each such tuple looks its keys
  up as before (each made on its first use, gathered while the start-up set gathers, a failed one
  named once), and every later entry takes that answer from a memo (`rd_pre_memo_made`): whether
  all of them were made, and the last found pipeline, which it hands the pass ring as the look-up's
  hit would (`rd__pipeline_hit_note`: outside the lists that is all a hit does besides its count).
  The pipelines made, their order and every draw are the same; the CPU phases' pipeline look-ups
  fall by the memo's figure (the record stages' 3 to 5 a mesh or grid entry, 1 a particle one).
- *The VU blocks built where they are kept.* A VU command's VuCB is built in its source
  (`vuSource`), which is zeroed whole first, not on the stack and copied in; a VuBoneCB (a skinned
  draw's bones, a draw's card verdicts) is built where the ring holds it, at the offset `cbCopy`
  gave it: the bones, zeros after them, the card verdicts over the zeros, the same 3840 bytes; a
  draw the merge holds (`vuRunTake`) is built in the run's next slot when it may join the run (its
  slot is under the merge's 16 there), or in the new run's first after the flush, copied from its
  slot only when it may join and does not (its range past the device's). The ring's bytes, their
  allocations, order and offsets are the same. The clause gives the bytes these wrote outside the
  ring a picture against what the form through the stack wrote (a VuCB zeroed and copied a source,
  a VuBoneCB zeroed, filled and copied, a held draw built and copied a take), counted a replay and
  handed over at the next one's pre-pass.
- *A VU draw's plan kept by its inputs* (`port/render/rd_cmd_skip.h`). Every VU draw plans its
  passes (`rd_replay_vu.c` `vuPlan`: the screen planner, the alpha plan under the command's As
  range, the VU keys and the pixel side at a fractional scale, the exact blend's and the two-pass
  blend's expansion), a code 36 batch twice (its cut draw and its kick draw), and each code 36
  command with ABE off plans its cut and kick twice more in the fuse verdicts: about five plans a
  VU command in the Mali fixtures, of 72 to 102 distinct states, programs and clip planes a
  picture. The plan is a pure function of the words it reads, every one of them in its key
  (`RdPlanKey`): the draw state and, under TME, the texture's record (kind, format, source format,
  pack replacement, GS levels); the program, the vertex shader, the clip plane, the As range; the
  colour target's format and scale and the depth format; the renderer's (the profile's alpha plan
  and fractional-scale planes, the preset, the exact blend's mode, GS state as shader data and its
  premultiplied and DATE words, the device, the no-planes and attachment-read twins made, no
  dual-source blending, the storage pass merge, the pass's samples, dynamic blend, the alpha test's
  merge) and the replay's (the pass open, readable, a storage pass, DATE by the stencil bit, the
  shadow tiles' test, the open pass's colour target's format and usage). A call whose key equals a
  kept plan's takes its passes and the counts its planner adds (the alpha plan's one-pass and
  opaque draws); any other plans and is kept, 256 plans in slots picked by the key's words. The key
  is the words themselves, compared whole: no counter, epoch or serial stands for any of them, so a
  write it did not see cannot make it answer for other words. An R8 or sheet texture, whose pixel
  shader reads more of its record, is planned every time. The same passes reach every caller, so
  the commands and bytes are the same. The clause gives the plans asked and kept a picture.
- *The cut rule's bound in closed form.* A code 36 command the native draw takes is held to its
  gate by the lerp's worst difference over the command's As range (`rd_native.c`
  `rd__native_lerp_worst`: at one As the maximum over every Cs - Cd of the GS's rounding, which is
  255 at As 0 and 2 |As - 128| at every other As). The loop over every As and every difference
  took up to 130,816 steps a call, once or twice for each code 36 command the scissor proof does
  not take, every picture; the closed form takes the range's two ends (the worst falls to As 128
  and rises after it), the same integer for every range (`rd_native_proof` compares the two at
  every As and every range). The clause gives the look-ups a picture and the loop steps they
  leave out.
- *The last hit before the hash.* `rd__get_pipeline` keeps the calling thread's last hit: its
  cache entry, compared with the key (after the draw's own normalisation) before the hash and the
  probe. Entries never move until the cache is emptied or cut (`s_used` falls with them, so an
  entry past it is never read), and a key goes in only where the probe found none, so an entry
  holding the key is the one the probe finds; a draw that asks for the key the one before it asked
  for is answered without the hash. The hit does all else a hit does (its count, the pass ring,
  the list draws' note), so the pipelines bound are the same. The clause gives the look-ups a
  picture (the CPU phases' figure) and those the last hit answered.
- *The commands' VuCB copies left out.* A VU command's VuCB is read where its source holds it
  (`rd_replay_vu.c` `doVuDraw`), copied only where the pre-pass's record words go over it
  (`vuPreRecord`); each draw of the command hands `vuDraw` the flags its own draw word takes (a
  code 36 batch's cut or kick, the once draw's two, a fused run's), which `vuDraw` adds to the one
  copy it makes for the draw's block (and the velocity note to its own). The command's copy and
  the once, fused, cut and kick draws' copies the walk made before are gone; every block the draws
  read holds the same bytes. The clause `; the commands' VuCB copies 1100 a picture of the copying
  form's 3900` counts the copies made against those the copying form made, a replay, handed over
  at the next one's pre-pass.
- *A VU pass's DrawCB kept by its inputs* (`port/render/rd_walk_keep.h`). Every pass of every VU
  draw fills a DrawCB (`fillDrawCB`), two a draw without dual-source blending: about 1900 a
  picture in the phone's first room, of a few hundred distinct states. For a pass of the VU pixel
  shaders (`vu_ps`, `vu_texa_ps` and their twins without the planes) over no texture or an image
  texture (no render target, no font or sheet, no Full pixel crop) the DrawCB is a pure function
  of the words in its key (`RdCbKey`): the draw state from the blend to TME (the TEST fields and
  FBMSK are not read: the pass carries its own alpha test), the texture's id and TEX1's mipmap
  fields; under TME the texture's record (kind, format, source format, pack replacement, GS levels,
  generated levels, whether it holds the GS's own levels); the draw's setup (textured, mipmapped,
  pack replacement, GS levels, TEXFMT, size); the pass's pixel shader, flags, modeZ, aref, FIX and
  Cs alone; the preset and the filter's upgrade. A pass whose key equals a kept DrawCB's takes it,
  the counts `fillDrawCB` adds (the GS grid's and the TEXA filter's draws) and the notes it makes
  (`rd__fill_draw_cb_extra`, run again on the kept DrawCB, which they leave as it is); any other
  fills and is kept, 1024 in slots picked by the key's words, across pictures. The start's check
  fills the first 64 kept DrawCBs again and compares them: one differing turns the memo off for
  the run (`VU DrawCBs kept: off for this run (the start's check: ...)`); a debug build fills every
  16th kept DrawCB again as it goes. A start the loss ladder marks (`ICO_LOSS_ROW` above 0) runs
  without it. The clause `; the VU DrawCBs 1900 a picture, 1850 in the memo's reach, 1700 of them
  kept from an equal key` gives the DrawCBs asked, those in the memo's reach and those kept; the rc
  bench prices it ("the VU passes' DrawCBs filled every time (not kept)", exact).
- *Not kept: a command's VuCB between the pictures of one tick.* With interpolation every present
  replays a blended frame, and between a blended picture and its tick's own every VU command's VU
  block differs (the matrices re-based onto the blended camera: qwords 12 to 15 in every command,
  most of 16 to 30) and every command draws through the ticks' cameras, whose two matrices in VuCB
  are the blended camera's too; only the payload's fixed part (and so the draw, batch, mark and
  strip words) stays (the three blended fixture pairs, `fx-gate`, `fx-gate2`, `fx-adreno`). Keeping
  the rest would mean a VuCB split into a block a tick and a block a picture, a change of the
  programs' uniform layout on every backend; at Frame rate Original every picture is its own tick.

### Performance notes

**The render thread's reads.** On the PowerVR phone a picture's interpolation, upload and walk took
10.8 ms (4.24, 0.99 and 5.53 in its 10 s line), more than the second picture a frame leaves them.
Sampled on lavapipe (the replay tool's main thread, 300 replays of the phone's F12 dumps at its
profile), five things a picture redid that its inputs had not
changed are kept or made once, each giving the same bytes:

- **One walk before the replay.** The store plan, the pass area and the passes cut each walked the
  replayed lists with their state; `rd__store_plan_scan` now applies each command's state once and
  hands the command to `rd__pass_area_scan_cmd` and `rd__pass_cut_scan_cmd` beside its own notes
  (each begun by its `_begin`, false when off or in a pass window, and closed by its `_end`;
  `rd__pass_area_scan` and `rd__pass_cut_scan` are the three parts over a frame, for the tests).
  The fades fold still plans first: the others read its sprites. These walks are timed in the
  record's `upload`, not its `walk` (`replayFrame`: the upload phase ends after
  `rd__clear_new_targets`); together they were about 0.06 ms of lavapipe's 0.27 ms upload.
- **A stream's serial.** Every write of a mesh's stream (its creation, `rd_update_vu_mesh`, the
  interpolation's scratch copy and its blend) gives the mesh a new `RdMeshRec.streamSerial`
  (`port/render/rd_mesh.c` (`rd__mesh_stream_written`)), and what is computed from the stream
  alone is kept while the serial holds. The alpha plan's span of a mesh (`rd_alpha_plan.c`
  `meshSpanMemo`, a cache line a vertex) was read at every replay: 0.28 ms of lavapipe's 1.8 ms
  walk. A skinned mesh's bone pivots (`rd__interp_skin_pivots`) were made at every present: 0.12
  ms. A record with no serial (a test's own) keeps the old rule.
- **The same shape.** `morphDraw` compared a matched mesh's two stream buffers whole at every
  present; the answer is kept by both meshes, serials and buffers (`rd__interp_streams_same`). The
  replay tool loads each dump's meshes on their own, so its `--interp` compares two copies of the
  same bytes for every matched mesh (0.28 ms a present on lavapipe); the game shares one mesh
  between ticks where it did not change and compares only a morphing part's twins.
- **The shadow volumes' pairs.** The part of `blendPrisms` that t does not change (the two ticks'
  prisms by tag, their medians, the banded alignment, the world shift: `prismSet`) is kept with a
  copy of its inputs, and a later present of the tick whose inputs are the same bytes copies the
  pairs back (`prismSetKept`): 0.35 ms a present on lavapipe.
- **The draw-merge count.** `vuMergeNote` (counting only) compares the last VU draw's DrawCB byte
  for byte instead of a 64-bit FNV made one byte a step at every VU draw: 0.12 ms a replay.

The interpolation's summary says how much of that work an earlier present's served
(`port/render/rd_interp_mesh.c` (`rd__interp_keeps_log`), from `presentLog`; the spans counted
since the line before). It is one of the `rd: interp:` lines that `presentLog` writes every 250
interpolated game frames (`RD_INTERP_LOG_FRAMES`, after the `presents drew a mixed picture` line),
not a part of the window's 10 s block, and it is written with zeros too; with interpolation off
(Frame rate Original) there is no such summary and the spans' counts wait for the next one. A
phone's log has it at each summary: `204 of 3000 comparisons of two ticks' mesh streams,
2273 of 9244 skinned meshes' pivots, 67 of 979 shadow volumes' prism pairs; the replays' mesh
alpha spans: 46190 of 54853 kept`:

```
interp: kept from an earlier present (the rest made again): A of B comparisons of two ticks' mesh streams, C of D skinned meshes' pivots, E of F shadow volumes' prism pairs; the replays' mesh alpha spans: G of H kept
```

The blends' per-vertex loops (`lerpFloats`) are vectorised by the Android build's clang at `-O2`
(four lanes, `-Rpass=loop-vectorize`). What is left of the walk on lavapipe is mostly the driver's
command recording (lavapipe's own code on the main thread); the phone's driver is another, so the
phone's share of these cuts is not lavapipe's.

**The UINT views of the RGBA8 targets.** `fx_sprite_ps` reads each texel as a float and turns
it back into an integer (`floor(x * 255 + 0.5)` a channel, `fx_load`), which gives the stored byte
for every byte. A target made with `RHI_TEX_UINT_VIEW` has an `RGBA8_UINT` view of the same image
as well (Vulkan: `VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT` with the two formats listed and a second,
sampled-only view, `port/rhi/vk/vk_resource.c` (`vkr_create_uint_view`); D3D12: the RGBA8 resources
are typeless already and the view is a UINT SRV, `port/rhi/d3d12/d3d12_pipeline.c`), bound with
`RHI_ASPECT_UINT`. `RhiLimits.uintView` is true on Vulkan and false on D3D12: the D3D12 view is
implemented but has not run on a Windows machine (the CI only cross-compiles it), so no D3D12 target
has it and `[dev] uint_view` asks for it there in vain (`port/rhi/d3d12/d3d12_device.c`
(`dx_fill_limits`)). Which targets have it is the
profile's (`port/render/rd_core.c` (`rd__target_create_gpu`)): the work class under
`RdProfile.uintViewWork`, the scene class under `uintViewScene` (a tiler's driver may give up its
compression on a mutable-format image, so a frame-sized target takes it only where the profile
says), the snapshot as its target (`port/render/rd_replay.c` (`snapEnsure`)). A staticBlur sprite
whose every texture has the view draws through `fx_sprite_u_ps` (`ICO_UINT_SRC=1`: `Texture2D<uint4>`
loads), the same bytes (`port/render/rd_replay.c` (`doBlurSpriteDraw`, `blurUintGroup`);
`port/render/rd_pipeline.c` (`rd__blur_key`, whose six enumerated keys get their twins while a
target can have the view)). The start line `rd: UINT view: work targets on|off, scene targets
on|off (the profile); the device's view and fx_sprite_u_ps present|absent` says what is in force,
`--stats` counts the sprites (`... staticBlur sprites through the UINT views`), and `rd_blur`'s
u case and `rd_pixel`'s uint case check the bytes against the CPU model with the views on.

**The blur sprite's per-draw constants.** `fx_sprite_ps` takes its UV step's divides from the
reciprocals the CPU rounds once a draw (`gs_div_trunc_rcp`, [SHADERS.md](SHADERS.md#integer-forms))
and `fx_texel`'s wrap size as integers (`DrawCB.aux1`, `port/render/rd_replay.c` (`blurAux1`)), the
same values the shader computed per pixel.

**The heavy stage 6 room and the title menu on the PowerVR phone.** The phone's log of 2026-11-02
(Resolution at the window's 2366 x 1080, the Enhanced preset) put the stage 6 room with Yorda at
21 ms of GPU work a picture (top passes `list 3 SCENE 51 draws 6.20 ms`, `aura SCENE 2 draws 4.64`,
`list 0 SCENE 280 draws 3.54`, `list 11 SCENE 2 draws 1.30`, `list 3 temporary 8 draws 1.18`) and
the title menu at 10 ms (`list 3 SCENE 7 draws 2.00`, `glow WORK2 1 draw 1.23`, `list 11 SCENE 1
draw 1.16`, `list 0 136 draws 1.06`, the present 0.97). The lists' and effects' times overlap (list
8 is the aura; a pass's time carries the tile work of the draws before it), so the passes are the
measure. Replayed on lavapipe at the phone's profile (its F12 dump of that room,
`build-host/tmp/v098/evidence/gpuround/accounting-heavy.csv` on the maintainer's machine: each
pass's draws, loads and stores), the room moves about 240 MB a picture through the tiles: list 0's
pass stores SCENE's colour and depth (20 MB), the volumes' pass loaded and stored the depth again
(23 MB), the pass after the shadow count loads and stores colour and depth (41 MB) and holds the
three shadow composites, the fog, lists 4-6 and the stencil setups of DATE, the crack fill's copy
of the colour (20 MB), the aura's paste pass (20 MB, with the fill's reads), the aura's feedback
read of the whole picture (10 MB), list 11's pass (20 MB), the reduction (20 MB) and the present
(20 MB). At about 16 MB a millisecond (list 11's two flat full-screen sprites, 20 MB in 1.30 ms)
that is most of the 21 ms: the room is bandwidth-bound, and list 0's 280 draws are a small part of
its 3.54 ms (the culling measurement below: not worth a culler). Two of those passes and a clear
are cut: the shadow volumes are drawn in list 0's pass and the count target's new-target clear is
left undrawn ([WORK_BUFFERS.md](WORK_BUFFERS.md#the-shadow-volumes-in-the-scenes-pass): the
volumes' pass, about 1.2 ms, and 9.7 MB written, the same picture) and the brightness step is applied by the
reduction above 1x too ([the fades fold](RENDER_POST.md#the-fades-fold): list 11's pass in every
frame of play and on the menus, about 1.2-1.3 ms, within a level at the phone's resolution). What
was looked at and left:

- The aura's paste (`aura SCENE`): in that room AURA_WORK holds only its clear in every frame (the
  constant read's count, 1.0 a replay), so the paste's alpha is 0 and it leaves the colour as it
  is; it still writes SCENE's alpha (0), which the reduction carries into DISPLAY, and its pass
  holds the crack fill, so dropping it saves only its shading (a texel of FEED128 a pixel), not a
  pass. The feedback read after it feeds the next frame's paste.
- The pass after the shadow count (`list 3 SCENE`) cannot join list 0's: the count reads the
  stencil as a texture into a target of its own size, which ends the pass. Its composites are
  full-frame sprites whose alpha test (A > 0) keeps them to the shadow; drawn over the shadow's
  box only they would shade fewer pixels but move the same bytes.
- The title menu's glow mask (`glow WORK2`, 10 MB written and SCENE read at full size): folding the
  mask into the reduction that reads it is exact but needs a shader that takes the mask's own
  bilinear and alpha test inside the box ([the glow's passes](RENDER.md#the-glows-passes)), not done here.

Measured or worked out, not done:

- **The depth as D24S8 on every device** (measured, not done). A D24S8 depth would take 4 bytes a
  texel to load or store against D32F_S8's 5 to 8 (a full-size load or store at 2366 x 1080 from
  12.8-20.4 MB to 10.2 MB). It is not the same picture: every ZBUF the game writes is PSMZ32
  (`port/render/rd.h` (`RdZFormat`), `ico2/seki/src/GsBase.c` (`gsb_SetFrame`): the PSM nibble 0),
  and the game's Z spans far more than 24 bits (its Z row, `port/shaders/vu_common.hlsli`'s note
  on `gsb_SetVSMatrixSub`: GS Z the ftoi4 of zf / z + zn, zf about 1.07e9, so about 2^24 some 1000
  units from the eye, 2^28 at 64 and saturating at 0x7FFFFFFF within about 8; the UI at 0xFFFFFF9B
  and 0xFFFFFFFF). The float depth holds z
  exactly below 2^24 and to 24 significant bits above (`gs_z_to_depth`, GS_ZSCALE_32F); a 24-bit
  integer depth holds 2^24 steps over the whole range, so `rd__target_z_scale`'s 2^-32 on D24S8
  steps 256 GS units everywhere (the layers the Queen's mist and hair needed apart, the comment of
  `gs_z_to_depth`), and no linear scale both keeps 1 GS unit below 2^24 and reaches the near
  geometry and the UI band (the homogeneous clip form needs it linear). Measured on lavapipe with
  the existing fallback (`ICO_VK_FAKE_D24S8=1`, main's replay tool against the stored pass dumps
  of the corpus, `build-host/tmp/v098/evidence/cheap/ab.sh d24`): at Original 4:3, 25 of 30 dumps
  change, SCENE on 0.002 to 0.17 % of its pixels by up to 214 levels, DISPLAY up to 120 (objects
  showing through what should hide them, the Z test's outcome turned); at the PowerVR phone's
  Resolution Auto (its profile's fakes, the eight wide dumps) the present on 0.007 to 0.04 % of its
  pixels by up to 107 levels, the shadow levels too (the volumes' Z test). The D24S8 fallback stays
  for devices without D32F_S8 (`port/rhi/vk/vk_device.c`), with that picture.
- **One pass for a constant-alpha lerp without dual-source blending.** On such a device a LERP
  is two passes (`rd__expand_no_dual`). Where As is the same over the draw (untextured;
  textured with TCC RGB; a mesh whose vertex alphas are all equal) the blend factors could be
  `RHI_BF_CONSTANT` and `RHI_BF_ONE_MINUS_CONSTANT` with the constant As / 128 (FIX / 128,
  or 1.0 and 0 for a PABE-unblended draw): one pass, the same bytes where the blender holds the
  constant at the fragment alpha's precision, which a phone's driver need not, so it would ship
  behind a switch, off, until a Mali device shows the same bytes both ways. It needs a blend in
  `RdPipelineKey`, `pipelineDesc`, a per-pass constant, the mesh's alpha scan at upload, and
  about a hundred more keys in the set without dual-source blending.
- **The CRT's triad gain at a large output.** Under x curvature `crt_ps` scans `2 k0 + 1` box
  pixels a pixel (`triadGain`, `k0 = ceil(box / grid) + 1`): at the 6016-pixel box of a 5K
  display over the 682-column grid of a 16:9 frame, 21 warps for the 9 that fall in the pixel's
  source column. `warpOf`'s x is affine in the box x along a row (its factor depends on y
  alone), so the columns of one source pixel are one run whose ends can be solved for; a scan
  from one before the run to one after it would visit the same hits in about half the steps.
  Not done: the ends' float rounding needs its own proof that no hit falls outside them.
- **The crack fill's pass break on a tile-based GPU** (measured, then changed: the fill is drawn
  after lists 4-6, [Crack filling above 1x](RENDER_POST.md#crack-filling-above-1x)). Before the change, on the
  fog's local path the fill ended the scene's pass for its two copies and began it again with
  SCENE's colour and depth loaded. The PowerVR phone's perf CSV (`[dev] perf_passes`), Resolution
  Auto, SCENE 2366 x 1080, 2079 replays with the fill
  (`build-host/tmp/v098/evidence/perf/crack-pass-summary.py`): list 3's last SCENE pass 2.08 ms
  median, the copies (`snapshot`) 1.10 ms, the pass begun again (labelled `fog`: the fill, the fog
  and lists 4-6, 32 draws median) 4.10 ms; the break added the store of colour and depth at list
  3's end (10.2 + 20.4 MB at 8 bytes a depth texel), the copies (61 MB read and written) and the
  load of both again (30.7 MB). The move is not the same bytes: the fog above 1x dithers by the
  pixel's own position (`port/shaders/fog_lut.hlsl`, the `gs_bayer8` index from `i.pos`) and lists
  4-6 Z-test and blend against the filled texel; the difference is measured (the section above,
  [DIVERGENCES.md](DIVERGENCES.md) VD-20). Not done, by reading: conservative rasterisation
  instead of the fill (`VK_EXT_conservative_rasterization`: overestimation grows every edge,
  silhouettes included, extrapolates UVs and depth there and blends a shared edge twice) and the
  fill's copy from the reduced SCENE copy (the half-texel offset found when it was tried). The
  colour swap (SCENE's colour swapped with its snapshot as `blurSwapTarget` does, the fill
  writing every texel) needs that every texel make an RGBA8 round trip through a
  float output, which the Vulkan specification lets round to either neighbour, so it is taken
  only where a start-up self-test of all 256 levels passes on the device itself, else the copy stays
  ([The crack fill's snapshot by the swap](RENDER_POST.md#the-crack-fills-snapshot-by-the-swap)).
  `build-host/tmp/v098/evidence/perf/crack-pass.sh` measures the pass structure with and without
  the fill on lavapipe under the PowerVR and the Qualcomm-driver profiles.
- **The crack fill in list 11's pass** (the same bytes,
  [RENDER_POST.md](RENDER_POST.md#the-crack-fill-in-list-11s-pass)). The PowerVR phone's title
  (the owner's log of 2026-11-12, stage 1: 333 of 505 pictures under the glow's DARK plan) drew the fill in its own
  pass (1.0 a picture, 1.23 ms, 9.6 MB stored) and list 11 in another (2.69 ms, 9.6 MB loaded and
  9.8 stored). Where nothing between touches SCENE the fill's draw is held to list 11's first pass,
  drawn there over a scratch depth: one pass and about 19.5 MB of colour (the fill's store, list
  11's load) fewer a DARK title picture at 2366 x 1080, and list 11's depth load. Not measured on
  the phone (no dump of its current title on this machine; the corpus title's motion blur draws
  into SCENE before list 11); `rd_fill11_ab` asserts the passes and bytes on lavapipe from the
  code. Off by default in this release: on the PowerVR phone the build with it alone on (the
  no-volume shadow window off) drew the bottom right quarter of the picture wrong (cause not found
  by reading); the black flicker of the title's right part in the earlier candidates was the
  no-volume shadow window's, not this ([RENDER_POST.md](RENDER_POST.md#the-crack-fill-in-list-11s-pass)).
- **The fog's cost per frame.** On lavapipe the fog of the Mac frame costs several times the
  title frame's at under three times the pixels; the fog pass count (`rd__fog_plan`) and its
  depth source (`rd__fog_source`) are where to look before its shader, which is about 60
  instructions a pixel.

**On a tile-based GPU** the times per list and per effect are where the work ended, not where it
was drawn: a tiler renders a pass's geometry when the pass ends, so the time lands on the timestamp
after the pass break. The fog shows it (issue 95, the Galaxy A12's log, Mali-G52, `fog: depth
path copy at start (tile-based GPU)`): it is one RD_POST_FOG a fogged frame (list 4; the title
frame's `4:42`), one draw, and on the copy path one whole copy of SCENE's depth (512 x 448 D32S8,
about 1.8 MB), after `endPass` closes the scene's pass (`port/render/rd_replay.c` (`doFog`);
`port/render/rd_core.c` (`rd__sampled_depth`)). The log's fog time equals list 4's time in every
line, and it swings with the scene, not the fog: 8.8-9.3 ms, then 70-172 ms, then 0.00 when the
scene has no fog, while lists 3 and 11 and the glow climb to 150-330 ms in the same lines: the
pass break moved, and the scene's tiles are paid at the next one. The fog's own work is a
full-screen sprite and the copy, a few MB of traffic. The copy and in-place paths break the pass
there (in place must end the pass to sample the depth too; the copy adds only the transfer). The
local path keeps the depth on the tile: the fog draws in the scene's pass and reads the depth as an
input attachment (dynamic rendering local read), with no pass break and no copy ([the fog's local
read](RENDER.md#the-replay)). The profile takes it wherever the device has local read: every tile-based
class and desktop Vulkan after its probe (`port/render/rd_profile.c` (`rd__profile_init`:
`fogLocal`)); the PowerVR phone's log says `fog: depth path local (self-test: local ok 1,
...)`. A device whose driver offers no local read takes the copy: Qualcomm's own driver (issue
177's Adreno: `local read no`, `fog local off`, `fog: depth path copy`), and D3D12, D3D11 and
OpenGL, which have none. Above 1x under Enhanced the crack filler is drawn after lists 4-6: its
neighbourhood reads need a copy of SCENE's colour, made where the scene pass ends anyway, and its
own pass holds SCENE's colour alone, or it is the first draw of the aura's paste pass
([Crack filling above 1x](RENDER_POST.md#the-fills-place-after-list-7)). On a
tiler, compare the sum of the
lists, not one list or effect (the log's GPU top passes and GPU ms per replay lines now say so).

### The lamps' glow on the PowerVR phone

What was tried for the issue 163 rooms' lamps (`port/render/rd_lamps.c`, [RENDER_POST.md](RENDER_POST.md#the-lamps-glow-for-less)) and what the owner's PowerVR phone measured (lamps pictures, GPU ms, 25 to 26.5 without):

| form | phone | state |
| --- | --- | --- |
| the lamps' area on WORK2 (`area`) | no measurable gain | on on the PowerVR class (exact) |
| two blur pairs a pass (`fold4`) | 28.3 to 30.9: slower (a small pass costs about 0.27 ms, the folded shader's 64 loads a texel more) | off |
| WORK2 at the GS size (`lowres`) | 22.8 to 24.5, but the glow shimmers | off |
| the crack fill's hold past the lamps (`fillhold`) | a loss: flushed by a later draw, the snapshot copy back | off |
| WORK2 at the GS size from 4 samples resolved in the pass (`lowresms`) | 22.7 to 24.0, no shimmer seen | on on the PowerVR class (VD-32) |
| the crack fill drawn in the paste's pass (`fillpaste`) | not measured | on on the PowerVR class under Vulkan where the 4-sample lamps form is on (`RD_LAMPS_FILLPASTE_DEFAULT` 1): under the lamps plan the fill's snapshot is taken where it lands, by the swap, so the fill, the paste and list 11's draws are one SCENE pass that loads nothing; exact |
| a WORK2 pass that loads WORK2 drawn with 4 samples after a copy and a spread draw | not built | the next release: some pictures on the phone split the lamps over two WORK2 passes (a pass beginning at a lamp in 80 of 418 pictures of one 10 s block; cause not found, no dump); designed, not shipped: untested for the lamp case, and it costs every mask-begun pass |

### The rate card

`port/render/rd_ratecard.h`, `rd_ratecard.c` (the arithmetic, the block, the results file's
decision), `rd_ratecard_run.c` (the frames). Issue 179's Mali-G52 exposes no clock or load, so at
start-up, after the fog self-test (`window_host.c`, and again after a Graphics API switch: the
backend is in its key), the device times small synthetic frames through the game's own builds and
logs its unit costs once. A diagnostic: nothing in play reads it; the window's where table
multiplies its vertex, triangle and pass units by each list's counts ([Where the time
went](ANDROID_DIAGNOSTICS_LEDGERS.md#where-the-time-went)).

**The frames.** Each on SCENE at its real size and scale, cleared, Z GEQUAL with Z written, ABE
off, prelit code 34 meshes under the twins' self-test's screen matrix: the twins' floor's state, so
every pipeline it makes is one that start already made on this device (`vu_ps` or
`vu_ps_nodual`, `vu_texa_ps` or `vu_texa_ps_nodual` under TEXA 7F/81 AEM with a linear filter, the
twin `vu_ps_nodual_nd` where the twins are on, and the blended layer's LERP As pass, the two-pass
blend on a device without dual-source blending: in the start-up set, `rd_mesh.c`
`enumerateVuDraws`, Z GEQUAL with Z write off under LERP As); no new format, no read-back but
the timestamps. The two layers of a frame are consecutive draws the VU merge draws as one through
`vu_merge_main_vs`: its keys with `vu_texa_ps_nodual` and the twin are not in the start-up set and
are made by the card on first use, as play makes them (seen in the Arm fakes' run on lavapipe),
and released after it with the rest.
`E` the clear alone; `L2` two full-target layers at one depth; `L2t` the same textured; `L1` one
layer; `H2` a near layer then a far one, every fragment of which fails depth; `Bl` one blended
layer (Z not written); `V` 8 draws of 2048 triangles 100 GS pixels wide left of the target (kept by
the zero-area cull: their boxes are wider than its 4 samples); `S` and `B` 8 draws of a 64x64 GS
pixel square at the centre in 2x2 cells (2048 triangles) or in 2. The twins' frames are `L2`,
`L1` and `H2` again under the twins' hold (`rd__nd_hold`), the others with it off, checked by the twins'
own counts (a twin frame drew through them, the others did not). Every frame's pipelines are made
first, untimed and outside the budget (gathered and made on the workers; the fast build's by a
plain replay that asks for them and the twins' queue made at once), their time logged (`rate card:
the pipelines of its N frames made in T ms before the timed frames ...`); then each frame's 5 timed
replays; their GPU times from their
timestamps (`rd__perf_gpu_ms_of`, first stamp to last), read right after each frame once 2 more
replays of `E` brought them in (`rd_perf.c` keeps the last 64 records, fewer than a card's whole
run: a frame whose time did not come in says so). Its pipelines are released after it (`rd__pipeline_forget_since`), its draws not counted
as the twins', SCENE starts from its clear after it. Sized to SCENE: at the reporter's 688x512 and
a chip that needs 25 ns a fragment, about 70 replays of at most 2 layers, under 1 s (an estimate).
The budget, 1.5 s from the end of the pipelines' making, is checked before each timed frame: a
frame begun under it runs to its end (5 timed replays and 2 more of `E`), so the card can run
past it by one frame, about 0.15 s at those figures (an estimate; the pipelines' compiles are not
in it); the items left say why it stopped; the head line prints the time it took. **No card on a
start after a bad end or a device loss:** `ICO_RATECARD_SKIP` (from `ratecard_env.c`: the run
before ended with a crash, an ANR, a signal other than 9, a device loss, a GPU hang or the
watchdog, as the cull's mark step classed it) or `ICO_LOSS_ROW` above 0: `rate card: not measured
this start (...)`. **A bad end inside the card is the card's:** the attempts' marks (the zero-area
cull's, the twins', the fast build's) read `logs/ratecard.txt`'s `measuring` before the card's own
start rewrites it, and an attempt that was counting or on is tried again (`...: the rate card was
being tried then (its mark): tried again`); the card writes `blocked` and skips itself until its key
changes.

**The rates** (each the median of 5; beside it the measured frame's least and largest time against
the subtracted frame's median, so one slow replay of the subtracted frame does not widen it, and a
ratio's the numerator's least and largest over the divisor's median; "not measured (why)" where it
cannot be isolated, and "not measured (a difference not above 0)" where the two frames' medians
differ by nothing or less: a cost is not below nothing), and how to read a scene's GPU time with
the 10 s line's counts:

| rate | from | multiply by |
|---|---|---|
| a shaded fragment, the ordinary build and the textured one | (`L2` - `E`) / (2 texels) | the fragments a list shades (OVERDRAW: lists 0-2 shade 6-7 times the target) |
| a shaded fragment through the twin | the same under the hold | the twins' share of them |
| a fragment hidden by depth, with discard and through the twin | (`H2` - `L1`) / texels, the hold off and on (both frames under it: the visible layer subtracted costs what `H2`'s own does) | the fragments the depth test rejects (about half of lists 0-2 in the boat); the difference is what a twin buys a hidden fragment: whether discard costs this chip its early depth test |
| a vertex | (`V` - `E`) / its corners (the VU pre-pass on or off, said): with the pre-pass on a corner holds one pre-pass vertex and one draw invocation (the card's corners are all distinct), with it off three of the programs' own invocations | a list's corners, 3 a triangle each pass (the 10 s VU line's `the draws' vu_main_vs N more`, the two-pass blend's second pass added), never the pre-pass's `vertex invocations`; an estimate, not a bound (the assumptions that would make it one: [Where the time went](ANDROID_DIAGNOSTICS_LEDGERS.md#where-the-time-went)); never added to the triangle's figure, which holds its corners |
| a triangle binned | (`S` - `B`) / (2046 x 8) | the triangles a list submits (most cover no pixel: OVERDRAW's 64-71 %) |
| the 2x2-quad factor | (`S` - `E`) / (`B` - `E`): the small triangles' cost a covered texel over the large ones' | the lanes small triangles waste |
| a pass with nothing drawn | `E`: a replay's whole span with one cleared SCENE pass | the passes a picture makes (the 10 s line's pass count) |
| a MB loaded or stored | not measured: at one target size the load and store are not separable from the pass's own cost | |
| a blended fragment, and over an opaque one | (`Bl` - `E`) / texels | the blended fragments (the two-pass blend's second pass included) |
| a shaded fragment on the fast pixel build's form, through the ordinary build, the fast build and its discard-free form | (`L2r` - `E`) / (2 texels): `L2r` two full-target layers textured with an RGBA32 texture under MODULATE with TCC and a linear filter (the form the fast build takes, [PIPELINES.md](PIPELINES.md#the-fast-pixel-build)), with the fast build's hold off, on (`vu_ps_nodual_fast`), and on with the twins' hold too (`vu_ps_nodual_fast_nd`); the last two only where the build (and the twins) are on, each checked by the build's own counts | the fragments of that form a list shades (the boat: 98-100 % of the VU ones); the difference between the first two is what the build buys a fragment on this chip |

A chip that kills overdrawn fragments itself (Arm's forward pixel kill) shows less for the layers
drawn over: the card measures what the chip does, not a fragment's shader cost alone.

**Lines** (`rd: ` before each): `rate card: <adapter> (<driver> <version>, <backend>) on SCENE WxH
at TWxTH texels, <what it was sized to>; the median of 5 timed replays a frame (min, max beside
it); T ms in all`, then one line a rate, `rate card: <rate>: <median> <unit> (min <least>, max
<largest>)` or `rate card: <rate>: not measured (<why>)`; at a later start `... (from the run of
<date>)` after each (the head's words for the spread: `(min, max beside it: the frame's least and
largest against the subtracted frame's median)`); `rate card: skipped (the run of <date> ended while measuring it on this
device: not measured again until the device, driver, backend, size or version changes)`; `rate
card: not measured (no GPU timestamps ...)`.

**Once a device.** The results file `logs/ratecard.txt` (`ICO_RATECARD_FILE` from `diag_host.c`,
with `ICO_RATECARD_VERSION`): `measuring <date>` and `key <device, driver, backend> | <SCENE texels>
| <version>` written and synced before it runs; `done <date>`, the key and the block after. A start
with the same key reprints the block; one after a run that ended while it measured skips it and
writes `blocked`, until the key changes. `rd_rate_card_get` gives the card of this start (measured
or read back) to a later reader. No setting. The tests' switches: `ICO_RD_RATECARD=1` (run without
a results file, the budget lifted: lavapipe draws on the CPU), `ICO_RD_RATECARD_SABOTAGE=end` (the
start ends inside it, exit 87). The tests: [TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md).

### Culling

**What the game culls.** Each object's box, then each part's box, goes through `gsb_ClipBox` against
the camera's frustum (`ico2/seki/src/RegistPacket.c` (the object at :606, every part at :1165),
`ico2/seki/src/GsBase.c` (`gsb_ClipBox`, :3107-3156)): the eight corners through the current matrix,
and a box is dropped only when every corner is outside one plane by the drop margin
(`gsbHostDropFlags`, :2892). The planes tested are +x, -x, +y, -y and the near side (`all & 0x2F`,
:3143: bit 4, the far side, is not in the mask), so nothing is dropped for its distance. A packet's
own box picks its clip program but never drops it: a packet wholly outside the view is drawn through
the clipping program and the GPU clips it away (`reg_clipPacketBoundingBox`, `RegistPacket.c`
:422-477). There is no occlusion test, no room, portal or visibility set, and one stage is resident.

**What the measurement finds.** `rd_replay_tool --occlusion` (below; `port/render/rd_occlusion.c`)
puts every GPU draw of list 0 inside an occlusion query of its own ([RHI.md](RHI.md#the-interface),
"Occlusion queries") during the picture's replay and maps each query to the command that drew it:
`g_rdStoreOrd`, the command the walk replays (its index in list 0, which the walk takes first), or
for a screen-prim run's draw, which `flushScreenRun` records after its command, the command that
opened the run (`ScreenRun.ord`, `g_rdDrawOwner`). The measurement runs under `ICO_RD_VU_MERGE=0`,
`ICO_RD_BLEND=fixed` and the screen-prim runs off (`rd__set_screen_merge`), so each draw command
makes its own GPU draws. A draw command (screen prims, mesh, skinned, grid, particles) whose draws
all passed 0 samples was hidden when it drew: left out of the replay (`--nop`) it changes no pixel,
the saving a culler that tests against the depth drawn so far could make. Hidden includes what draws
nothing for another reason: a packet outside the view (above), off the scissor, or with every
fragment discarded. The same measurement under `ICO_VK_DEPTH_ALWAYS=1` (every depth test passes,
[RHI.md](RHI.md#vulkan)) hides only those, so the commands hidden as drawn and not under the switch
are the ones the depth hid, the share an occlusion culler can take; `tools/occlusion_corpus.py`
separates the two from the tool's `--occlusion-csv` tables. Draws of other commands in list 0 (a
clear drawn as a quad, a fill) are counted apart and are not candidates. Only list 0 is measured:
the passes after it (the fog, glow, aura, fades, shadows and the present) draw the whole frame and
no test against the scene's depth leaves them out.

**The sweep.** The cull of every stage on the disc, not only st18a, is measured by `gsb_cull_test
--sweep` (ctest `gsb_cull_sweep.*`, main only: it needs the disc image): per stage and aspect, the
parts the box cull leaves out of a picture between the ticks, what the blend span saves, and the
triangles the region rule does not draw at the ticks and between them, against the stored counts
of `tools/sweep_baseline.txt` ([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md), `gsb_cull_test.c`).

**The gate and the numbers.** `tools/occlusion_corpus.py` runs the dumps of
`tools/occlusion_corpus.txt` at Original 4:3 1x and Enhanced 4:3 2x: the measurement as drawn and
without the depth, then the plain replay and the replays with the hidden commands left out (`--nop`
`@FILE`) under `--pass-dump` (every target byte for byte) and `--stats --gpu-repeat K` (list 0's GPU
median of K warm replays on lavapipe). A culler of list 0 is built only when the median share the
depth hid is at least 15 % of the list-0 draws and 10 % of the list-0 triangles over the gameplay
dumps and leaving those commands out takes at least 10 % off list 0's GPU time, with every compared
pass dump identical. The report, a row a dump and setting with the medians and the verdict, is
written beside the run's logs (`--out`, by default under
`build-host/tmp/<release>/evidence/perf/occlusion.md` on the maintainer's machine).

**What it found.** The corpus run (33 dumps of the list, each
at both settings: 66 rows, every one timed and every compared pass dump identical) failed the gate
by far. The median share of list 0's draw commands the depth hid was 1.6 % (1.9 % at Original, 1.5 %
at Enhanced 2x) and of its triangles 0.7 %; leaving those commands out took a median 1.3 % off list
0's GPU time (0.5 % and 3.4 %), inside lavapipe's noise (the 8-draw title dumps, which hide nothing,
move from -20 % to +25 % between replays). On the gameplay dumps of 368 to 1802 draws (the phone's
three, issues 164, 163, 173, 102, 91 and 146, the sandstorm sheets') the depth hid 0 to 4.9 % of the
draw commands and 0 to 18.8 % of the triangles (the 18.8 % is five commands of one dump, issue 163's,
9600 triangles); the godrays sequence's dumps 0 to 12.7 % and 0 to 9.7 %. Most of what draws nothing is hidden for another
reason: a median 54.2 % of the commands and 41.9 % of the triangles draw nothing under every depth
test too (outside the view, since the game drops only whole objects and parts and lets the GPU clip
the rest, above; off the scissor; or every fragment discarded), which a test against the depth
cannot save. On lavapipe those draws cost little (judged on that share the gate fails as well: no
measured GPU gain), but a tile-based GPU pays each draw's vertex and binning work whatever it
covers: 60 to 150 us a draw of list 0 on a Mali-G52, about 12 on the PowerVR phone, and issue 179's
frame (a Mali-G52 MC2) has 1068 of its 1381 list-0 draws (77 %) and 70 % of its triangles outside
the view. That share is the visibility test's below, on the CPU. The scene draws its far side
little, so an occlusion query or a depth pre-test per command would cost more than the 1-2 % the
depth hides; the measurement (`--occlusion`, `tools/occlusion_corpus.py`) is the ceiling any
occlusion test is judged against.

**The port's visibility test.** `port/render/rd_vis.c` (`rd_vis.h`) tests every mesh, skinned and
grid command of lists 0 to 10 on the CPU once a picture, before anything else reads the frame
(`replayFrame`, after `rd__diag_frame`: `f = rd__vis_frame(f, keep)`), and leaves out of the replay
those whose every vertex lies wholly beyond one side of the bound target or behind the eye, so they
cost no pre-pass entry, no VU draw, no ring bytes and no GPU work.

- *The bound.* A mesh's positions are qword 0 of each vertex of its stream (the `RD_VU_QW_*`
  layouts). The box of every vertex of the stream (the draws' batches and a sheet's tiles all lie in
  it) and the range of the w lane are kept per mesh by its id, its stream serial
  (`RdMeshRec.streamSerial`, new at every write of the stream: creation, `rd_update_vu_mesh`'s
  morphs, the interpolation's scratch copies and their blend), its vertex count and layout; a record
  whose serial is 0 is bounded at every draw. A skinned stream keeps a box per bone slot (the qwords
  `vu_skin.hlsl` reads for a weight's VU address, `min(a - 16, 236)`), only when every weight lies in
  [0, 1], with the largest `|w0 + w1 - 1|`. A grid's vertices are in the command's payload (the
  frame's copy of the Mesh3D buffer: per strip the VIF qword, the tag and the colour, the vertices,
  MSCNT), bounded at every draw.
- *The test.* Every program gives a vertex the homogeneous position `h = M (x, y, z, w)` in the VU's
  order (`vu_mat`; `M` VU memory 16..19, `w` 1, or `pos.w` under code 36; cluster
  `mem[4..7] (w0 B0 (p, 1) + w1 B1 (p, 1), 1)`), linear in the position, so every vertex's `h` is a
  convex combination of the box's corners' (8, or 16 over code 36's w range and 1), computed in
  double. The target's rectangle is its GS extent in the programs' coordinates: XYOFFSET
  (`2048 - gsW / 2`, `2048 - gsH / 2`, `frameRefresh`) to XYOFFSET plus the larger of the state's
  size and the target record's, a row more down for the frame head's half pixel. A side is passed
  when two planes through the eye, at 2 and at 1 GS pixel beyond the edge (left:
  `h.x - (x0 - 2) h.w` and `h.x - (x0 - 1) h.w`), are both negative at every corner by more than
  2^-18 of the sum of the absolute products (the shader's float rounding of `h` and of the
  clip-space mapping, with room for a GPU whose sums round to within an ulp); behind the eye when
  `h.w` is. For a skinned draw a corner is a slot's box corner through its bone and then `mem[4..7]`,
  and a vertex whose weights sum to `s` lies `1 - s` of the way to the blend's origin, so a plane's
  bound is `(1 - e) m + e |c|` (`m` the corners' largest value, `c` the plane at `mem[7]`, `e` the
  largest `|w0 + w1 - 1|`, kept below 0.5).
- *The early verdict.* A plane's largest value over the corners only grows as corners are added,
  and a plane whose largest value is not negative can never be passed. So once every side has a
  corner on the inner side of one of its two planes (and, outside code 36, a corner in front of the
  eye), or a corner is not finite, the draw is kept whatever the other corners give, and the test
  stops there (`accKept` in `rd_vis.c`). A skinned draw's corners come first, bone slot by bone
  slot, and its tolerance pass over the slots after them, only when no early verdict was reached:
  a bone not finite keeps the draw on either path. A draw inside the frame is decided at its first
  corner instead of its 8 or 16, a skinned one at its first slot's instead of 8 for each slot it
  reads. Skipped draws still take every corner. The verdicts are the full test's by construction;
  `rd_vis_cost_test` holds them equal on random draws (`rd__vis_every_corner` is its form with
  every corner, the tests' alone) and `rd_cull_ab` holds the pictures and the skip counts.
  The 10 s line `window: render CPU: the culler 0.45 ms a picture over 172 pictures, its bounds 2134
  corners worked out a picture of the full test's 11820 (9686 left out after a kept verdict); the
  render thread on core 7 at 905 MHz in the block; performance hints off (no session: the start's
  line says why)` (`rd_vis_cost.h`) says what the culler cost and what the early verdict left out on
  the player's frames, beside the render thread's clock and the hints in force; `the culler did not
  run in the block` when the cull is off or nothing was replayed, `its clock not sampled here` off
  Android, `performance hints on (actual CPU ... / GPU ... ms of the ... ms target over N reports)`
  with a session, `no performance hints on this system` off Android.
- *The box proof once a draw.* The discard-free twins and the one-pass blend each ask, for a prelit
  mesh draw of a clip mode other than none, whether every vertex keeps its GS position
  (`rd__vis_mesh_gs_proof`, the box under the draw's own matrix). It is one pure function of the
  command's mesh, matrix and clip mode, so `doVuDraw` works it out once where both ask and gives
  each its answer. The render CPU line ends `; the box proofs 140 of 280 asked worked out a
  picture` where any draw asked.
- *Why nothing it skips draws a pixel.* A corner the GPU gets at its GS position (every corner of a
  triangle drawn exactly, and a clipped triangle's corner in front of the eye with X and Y not
  saturated, `vu_vtx_position`) has `w > 0`: the region test needs `0 < w` (cluster: `mem[0].w < w`,
  and a draw whose `mem[0].w` is negative is not skipped), the GS position and the extended snap
  need `w > 0`, and code 36 is skipped only with every corner in front of the eye. So its `x / w`
  is left of `x0 - 2`, its ftoi4 X within 1/16 of that (a saturated X keeps its side), and it lies
  beyond the second plane. A corner in the homogeneous form (behind the eye, saturated, or below GS
  Z 0, `vu_homogeneous_position`) is `h` through a linear map: beyond the second plane at any `w`.
  The GPU draws the points of the clip-space triangle with `w > 0`, convex combinations of its
  corners, so left of `x0 - 1`, a pixel and more from the target's first sample (GS `x0` on the
  pixel-centre convention, `x0 - 0.5 / scale` at worst under MSAA or without the half-pixel origin).
  Behind the eye every vertex has `w < 0`: no GS position, and every homogeneous corner is clipped
  away. The chain plane, the later mark's depth bias, the card test, the tick cameras' rule and the
  content table only leave out or move depth, never a position. So the verdict depends only on the
  target's GS size and the payload, the same at every preset, scale and aspect.
- *The batches' box.* A draw reads the batches `firstBatch` to `firstBatch + batchCount - 1` of its
  mesh (all of them when `batchCount` is 0, as `doVuDraw` does), and a batch's indices lie in its
  own vertices (`RdVuBatchRec`). A draw of part of a mesh whose whole stream's box reaches the
  target is tested again with the union of its batches' boxes (kept per batch on the mesh's entry,
  made again with the stream's serial); a mesh carrying a sheet's tiles (`tiledFrom`, which a draw
  out of the box reads too) or a batch outside the stream keeps the whole stream's verdict. The
  same test on a subset of the vertices, so the same argument. `ICO_RD_CULL_RANGE=0` turns it off
  for a comparison (`rd_cull_ab` runs with it on).
- *Code 34.* A mesh or grid draw under clip mode none (X and Y wrap to 16 bits) is never skipped by
  the plane test. Under `full` it is a candidate for the occlusion test like any other mesh or grid
  draw, as an occludee (its box must lie in front of the eye and inside the GS region 1 to 4094,
  so no wrap can happen) and as an occluder (`rd__vis_hiz_mesh` admits it: a triangle counts only
  with all three corners accepted by the same vertex rule as code 32, which keeps them inside the
  region where the wrap changes nothing and the program draws them at their GS positions). A skinned
  draw under it stays exempt.
- *Not tested.* Particles; a skinned draw under code 34; code 36 behind the eye
  (its triangles without a clip flag are drawn at their GS positions whatever `w` is); a draw with
  no target, a payload or a layout the test does not read, or a bound not finite; lists 11 and 12;
  a pass window (the bisect's and the tool's `--passes`: the passes as recorded) and a frame never
  recorded (number 0: the self-tests' frames).
- *Under MSAA.* With samples in force (`rd_aa_samples(rd__aa_mode()) > 1`) a draw whose state could
  close [the MSAA epoch](MSAA.md#where-the-epoch-closes) where the replay of every draw closes it is replayed as
  recorded (`rd__vis_msaa_may_close`; the reason `kept: may close the MSAA epoch` in the tool's
  `cull why`): DATE on (the snapshot reads SCENE), a texture that is a view of SCENE (texturing on
  or off), or a colour and depth pair touching SCENE other than SCENE's own pair (SCENE's colour with
  another depth, SCENE's depth with another colour). A NOP has no pass and no transition, so
  skipping such a draw would keep the epoch open past it and multisample the draws up to the real
  close, which the replay of every draw draws single-sampled (other edge pixels after the
  covered-majority resolve). The rule holds whether the epoch is open at that draw or not
  (conservative). `rd_vis` checks it on a recorded frame; `rd_cull_ab` compares byte for byte under
  MSAA 4x on the first fixture of its list and on the lines marked `msaa` (issue 102's gate, whose
  epoch closes at list 3 by a read of SCENE: no frame of the 2026-11-04 corpus closed it inside
  lists 0 to 2).
- *Under either region rule.* The argument above is about what the GPU draws of a triangle,
  exactly or clipped, so it holds for the triangles the camera rule draws where the PS2 dropped
  them ([VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-camera-rule)): they are clipped triangles of the same
  draw, and a draw wholly beyond a side of its target or behind the eye draws none of them. The
  occlusion test's occluders are the exactly drawn triangles alone, which the rule does not change.
  The game's own box cull (above) is the camera's frustum and stays the visibility authority of
  whole objects and parts under either rule.
- *The shadow frame.* The skipped commands are left out as the replay tool's `--nop` leaves them:
  the type becomes `RDC_NOP` and every other field, every index and so every ordinal
  (`g_rdStoreOrd`, the pre-pass entries' commands) stays. `rd__vis_frame` returns a copy of the
  frame whose lists with a skipped command are copies (the payload and the other lists shared), and
  every scan of the lists after it (the store plan, the passes' areas and cuts, the crack fill's
  place, the ring's estimate, the meshes' upload, the vertex pre-pass, the blur fold, the constant
  reads, the list loop) treats an `RDC_NOP` as nothing. What decides across draws or across replays
  reads the frame as recorded (`rd__vis_source`, `rd__vis_culled`): the strip joining over a part's
  packets (`rd_join.c`: a skipped packet's strips still join the others', so the card verdicts are
  those of every replay), the fades fold's plan (its reads of SCENE's depth before the clear) and
  the store plan's carried read (a skipped draw's read of a depth before its clear keeps the stores
  from then on, as it does when the draw is replayed).
- *The occlusion test* (`[dev] cull = full`; `port/render/rd_vis_hiz.c`, whose header holds the
  argument). In list 0, after the frustum test, a mesh or grid draw whose every sample lies behind
  what the opaque draws before it wrote to its depth buffer fails its GEQUAL test at every sample
  and writes nothing (colour, depth, alpha, stencil), so it is skipped too. The measured ceiling is
  small (the depth hides a median 1.6 % of list 0's draws over the occlusion corpus, "What it
  found" above); the test is built exact, and is cheap only against what it could save (below).
  - *The record.* Cells of 2 x 2 GS pixels over the bound target (4 GS pixels round it), each a
    lower bound of the GS Z the depth buffer holds at every sample in it (0 nothing known; larger is
    nearer), in tiles of 8 x 8 cells keeping their least cell (worked out again when one of theirs
    rose). Larger is nearer and GEQUAL only raises the depth, so the bounds hold until something
    may lower it: the record starts at 0 at the head of list 0, and is reset to 0 (always a lower
    bound) when the colour target, the depth target or the frame size changes, at every clear,
    copy, exact blend, shadow command and post stub, and at every draw that writes Z under a test
    other than GEQUAL, GREATER or NEVER (ZTE off is ALWAYS). Only a PSMZ32 depth buffer (the 24-
    and 16-bit formats clamp at their top); off under `ICO_VK_DEPTH_ALWAYS`.
  - *The occluders.* An RDC_MESH of the prelit or lit program (codes 32 and 36) the frustum test
    keeps, with Z write on, Z test GEQUAL or ALWAYS, no blending, no DATE, no PABE, every colour
    channel written (`colorMask` 0xF, FBMSK 0), no chain plane, and an alpha test that passes at
    every pixel: none, ALWAYS, or the alpha plan's range of As for the draw (`rd_alpha_plan.c
    rd__alpha_range_of_draw`, what `doVuDraw` plans the same draw's passes with: the texture's
    alpha over every level the device holds, the function and every vertex's alpha) passing the
    test whole. The scene's opaque meshes draw under ATE GREATER 0x60 with AFAIL FB_ONLY (a
    failing pixel writes its colour but not its depth; every VU draw of list 0 in the corpus dumps
    v1700, v10103 and v5836), so without the range there would be no occluder; with it 63 of the
    65 prelit and lit code-32/36 meshes of v1700's list 0 and 99 of v5836's 132 have a texture
    whose alpha stays above it (`rd_replay_tool --list`). The walk runs before the replay's
    uploads (`replayFrame`: `rd__vis_frame`, then `rd__upload_dirty_textures`), so a texture not
    uploaded yet (dirty: every texture of a dump's first replay, a texture new or changed this
    picture in the game) has no scan for the plan; the occluder test then settles the decodes in
    flight (`rdtex_settle`, which the ring's estimate does right after anyway) and takes the scan the
    upload will make from the CPU copy (`rd__vis_hiz_pending_scan`: level 0 whole and the GS levels;
    a box chain's alpha stays inside level 0's range, the kept alpha coverage, `rd__mip_boost`,
    refused), composed with the vertices' range as the plan composes it, and the vertices' range
    itself as well (a failed upload draws untextured). Of
    its triangles in the index ranges `doVuDraw` draws, those drawn exactly in every state: all
    three vertices inside the program's region test (code 32: `0 < x, y < 4094`, `0 < w <
    16777214`; code 36: no clip flag in `mem[20..23]`'s space) with a margin the float rounding
    cannot cross, in front of the eye, GS Z inside ftoi4's range; not hidden by the content table,
    not raised by the later mark, not a sheet's tile. Such a triangle is `VU_RULE_EXACT` at its GS
    positions in every state: each corner lies within `r` of `x / w - 1/32` on each axis (ftoi4's
    truncation, the float product's error, the GPU's snap: 1/8 GS pixel covers a 4-bit sub-pixel
    grid on texels up to two GS pixels). A cell counts as covered when its square, grown by a GS
    pixel each way (a sample's depth may come from a sample up to a GS pixel away: a texel's
    samples about its centre, which the MSAA epoch loads from the scene and resolves into it, the
    epoch closing in the middle of list 0 when something reads SCENE) and by half a GS pixel more
    up and down (a draw with the frame head's half line puts a sample half a pixel lower in GS
    terms than one without), lies inside the triangle for every placement of its corners
    within `r` and by 0.25 GS pixel more: then the GPU rasterises every pixel or MSAA sample in it,
    at every scale (no face culling anywhere in the port). The cell rises to `floor(least corner
    Z) - 1` (the triangle's depth there interpolates its corners'). Only triangles whose screen box
    covers a 64th of the frame count, the largest first within `ICO_RD_CULL_HIZ_TRIS` (12000 a
    picture), inside the draw's scissor. A wall under ALWAYS resets the record first and counts
    only when every triangle it draws is exact, each cell at the least bound of them all (a sample
    holds whichever triangle came last).
  - *The occludees.* A mesh (prelit, lit, specular or reflection) or grid draw of list 0 under
    GEQUAL whose stream's bound (above) has every corner in front of the eye: every vertex is a
    convex combination of the corners, so its `x / w` and its `Z = 16 z / w` lie between the
    corners' (the mediant), and so do the GPU's points (exact corners within 1/16 plus the snap,
    homogeneous ones exactly, clipped points convex combinations). The corners' box, grown by
    those amounts, holds every sample the draw can touch, inside `(0, 4094)`; `Zmax` bounds every
    depth it can write, below 0xFFFF0000. It is hidden when every cell the box touches holds more
    than `Zmax + 4096 + Zmax / 2^17` (the depth buffer's steps: 256 GS Z units on D24, 2^-24 of the
    value on D32F; the interpolation's float error either way), with `max(Zmax / 256, 1024)` more
    for a mesh with the later mark (`vu_later_bias`'s cap). Then at every sample `depth >= cell >
    Zmax + margin`: GEQUAL fails at any rounding inside the margin. A coplanar decal or second pass
    is kept (strict compare and margin), and so is a draw touching a cell no single triangle covered
    whole (a cell is never the union of two triangles: a seam's samples may be neither's). Skinned
    draws and particles are not tested.
  - *Order and cost.* Before the walk, list 0 is read once for the occluders' triangles (the budget's
    sort over the whole list); the walk then tests each kept draw of list 0 against the record and
    puts its own triangles in after. The reset touches only the tiles written. The test's time is
    its own figure in the lines below (its target: 0.4 ms a picture on a phone's big core).
  - *Where the time goes, and the cheaper collect* (issue 179). Issue 179's Mali-G52 phone
    logged 14.4 to 16.1 ms of cull a picture, 12.8 to 14.7 of it the occlusion test, for 0 draws
    occluded in its scene blocks (the 10 s lines at L596, L634, L678 and L727 of the evidence
    log). The test's own split: the collect ran once a picture over every
    mesh draw of list 0, and for each candidate that passed the state, target, bound, program,
    alpha and box rules projected every vertex of the range it draws through
    `rd__vis_hiz_vertex` (in double: 32 multiplies and 6 divides a vertex, 32 more for code 36's
    clip matrix) and only then dropped nearly every triangle at the 64th of the frame; the
    rasterisation of the few kept and the occludees' tests are small beside it. On this machine
    the plain pass over the occlusion corpus (lavapipe, x86, the replay tool's `--stats`) takes a
    median 2.9 ms of cull a picture on a dump's first replay (2.1 the occlusion test; the textures
    not uploaded yet are scanned for the alpha proof) and 0.9 (0.75) on its third. With
    `ICO_RD_CULL_HIZ_FAST` on (the default; `0` the plain pass, a comparison) the collect makes
    the same occluders at less cost, each step exact:
    - *A batch's screen box.* For each batch of the draw, `rd__vis_hiz_screen_area` bounds the
      screen box of any triangle whose three corners lie in the batch's vertices and are accepted:
      the batch's box (kept per batch on the mesh's entry, as the frustum test's batches' box)
      through the matrix, every corner in front of the eye by the tolerance, so a vertex's exact
      `x / w` lies between the corners' (the mediant); the accepted corner `x = p - 1/32` is
      within 2^-32 of `p`'s exact value (its `w` and `x` clear their tolerances of 2^-18), far
      inside the 1/1024 GS pixel of room, and inside the region test's bounds, to which the box is
      cut. A batch whose box area is under `minArea` marks its vertices, and a triangle with all
      three corners in one marked batch is left unprojected: its own box lies in the batch's, each
      side at most the batch's and rounding monotone, so its area is under `minArea` too. A batch
      with a corner behind the eye is not marked; a sheet's tiles (`tiledFrom`) and a record of
      serial 0 have no batch boxes.
    - *A triangle's screen box.* Before the full projection, the corners' `x` and `y` exactly as
      `rd__vis_hiz_vertex` makes them (the same products in the VU's order, the same divide and
      offset: the same bits, under `-ffp-contract=off` and without excess precision,
      `cmake/IcoFlags.cmake`) and the area as `rd__vis_hiz_tri` takes it: under `minArea` the
      triangle is left, as the full pass would leave it at the area. Equal by construction, so no
      bound is needed. A later-marked triangle or a sheet's tile, never kept, is left unread too.
      A draw under Z test ALWAYS reads `lbAll` and whether every triangle is exact, so it takes
      the full pass.
    - *The walk's verdicts.* `cmdVerdict` of an occluder candidate in the collect is kept (its
      verdict, reason, counts and bound) and the walk takes it for the same command instead of
      working it out again (the same state at that command, the entries kept by stream version).
    - *The pending scans.* A texture not uploaded yet is scanned for the alpha proof once a
      collect, not once a draw (`rd__vis_hiz_scan_memo`). The decodes' settle before the collect
      (`rdtex_settle`, a wait for the decode workers) is timed apart, outside the occlusion
      figure.
    - *The collect cache* (`rd_vis_hiz_fast.c`). A draw's occluder triangles are a function of
      the mesh's stream, index list, batches and marks (new only with a new stream serial), the
      sheet's tile bounds, the draw's batch range and clip mode, VU memory 16..23, `minArea`, the
      extended state and the pass; a draw whose key is all of these byte for byte takes the
      triangles kept from an earlier picture (a still camera, a paused or re-shown picture): 512
      sets of 4 entries, at most 32768 triangles kept in all (past it the entries no draw of the
      picture read go).
    `ICO_RD_CULL_HIZ_CHECK=1` works out in full every triangle the fast collect leaves and every
    cache hit, and counts a difference. The proof: `rd_vis_hiz` (random meshes, cameras and frames
    against the plain pass, field for field), `rd_vis_hiz_corpus` (every row of the occlusion
    corpus at three settings, the third the cache's: the same 26 counts as the plain pass and the
    table, no check wrong) and `rd_cull_ab` on Vulkan and OpenGL (every picture byte for byte).
    Not taken: a triangle's box as the cells it covers (claims cells it does not), `1 / w`
    multiplies (other bits), coarser cells or fewer occluders (culls less), the vertex pass on
    other threads (measure first: the line below says what is left).
- *The numbers and the default.* Over the corpus of the gate (`rd_cull_ab`, 2026-11-03: 33 dumps,
  every run of them) the frustum test left out 3137 of 12470 scene draws, 25 % of them, and the
  occlusion test 3 more; 2838 targets of those runs equal the off run's byte for byte. The skipped
  share is the draws that put nothing on the screen (above: a median 54 % of the commands of list 0,
  77 % of the frame of issue 179: they cost a tile-based GPU 60 to 150 us each on a Mali-G52, whatever
  they cover), so the saving is the CPU's per-draw walk, the vertex pre-pass and the GPU's vertex and
  binning work of draws that cover nothing; it is largest on a phone that is draw-bound, and
  unmeasured on one until a phone log with the test on sits beside one with `[dev] cull = off`:
  `tools/cull_log_compare.py` reads list 0's GPU ms and the walk's ms from the two. The occlusion
  test is far smaller and costs more: after the alpha proof of the occluders (a texture not
  uploaded yet is scanned from the CPU copy), the replay tool's second replay on this machine
  (lavapipe, x86) found 0 to 1 draw hidden a dump, at 0.5 to 2.3 ms a picture, above the 0.4 ms a
  phone's big core can spare. The default is `full` on an immediate-mode GPU (the maintainer's call: the occlusion test
  ships on). The phone's log decided the other half (issue 179, a Mali-G52: the cull cost 7.49 ms of
  CPU a replay, 6.80 of it the occlusion test, for 0 occluded in the block): a tile-based
  profile (`RdProfile.tiler`) defaults to `frustum`; `[dev] cull = full` keeps the test there. The pictures
  are the same either way (the test only skips what the depth hides: `rd_cull_ab`, `rd_vis_hiz_corpus`;
  `rd_vis` checks the default per class). If it must pay, the next steps are
  a union rule over adjacent triangles (a cell is covered today only by one triangle whole, so the
  cells on a wall's internal diagonals never count) and the occludee's box per batch.
- *Measured in play: left out where it does not pay* (issue 230; `port/render/rd_occ_pay.h`,
  `rd_occ_pay.c` the decision, pure, `rd_occ_pay_run.c` the renderer's side). Under the default
  `full` (no `[dev] cull` set: a mode set by hand is kept as it is) the test is judged on the device
  that runs it. The Steam Deck's log at the Waterfall's bridge had it at 3.02 ms of the render
  thread a picture for 6 draws hidden, with the render thread at 17.4 ms against a 16.7 ms period;
  over that log's 648 blocks in play the test took 0.6 to 4.3 ms a picture and hid 0 to 56 draws
  (56 in the elevator, at most 17 elsewhere).
  - *The window* is the 10 s performance block: the records `rd_perf_pop` hands the window
    (`rd__occ_pay_add`), closed where the block's backend text is written
    (`rd_perf_backend_text`: `rd__occ_pay_block`). A window is measured when every replay in it
    was under the rule and began in play (the game's play layout: `rd_occ_pay_play` from
    `window_perf_rank.c`'s step, kept in the record, `RdPerfRecord.occPay`), all of one stage
    (`abStage`), the test ran in at least 30 of them and in three quarters of them, and some had
    GPU times with list 0 drawing.
  - *The measure*, over the replays the test ran in: the cost is its render-thread time a replay
    (`cullHizMs`: the collect, the raster and the occludees' test; the decodes' settle is not in
    it, the upload waits for them anyway); the saving is the draws it hid a replay
    (`cullOccluded`) times what a list-0 draw costs in this window on this device: list 0's and
    the VU pre-pass's GPU time over the timed replays divided by their list-0 VU draws drawn
    (`occList0Kept`), plus the render thread's walk of list 0 over every replay divided by its
    list-0 draws. The whole pre-pass and every command of list 0 are put on its VU draws, so the
    rate is if anything too high and the rule errs toward keeping the test. No device name and no
    table: every figure is the window's own.
  - *The rule.* A window costs when the cost is over 10 times the saving, pays at 5 times or
    under, and is even between (no change either way): the per-draw rate is an average, and a
    hidden draw may be a large one. A stage not left out earlier in the run starts with the test on. On: 2 costly windows of
    play in a row leave it out in that stage (the line); a paying or even window ends the row, a
    window not measured neither adds to it nor ends it. Left out: after 18 windows of play in the
    stage (3 minutes; a pause's windows do not count) it runs for one window again (no line); if
    that window pays it is back on (the line), else it is left out again and the count starts
    over; a measure window not measured goes on into the next.
  - *Each stage's verdict is kept for the run* (`RdOccPay.kept`, a fixed table of 128 rows by stage
    number, no allocation and no file). The window that sees another stage writes the stage left
    into its row (left out, the windows of play towards its next measure, the measure it was made
    from) and the new stage takes its own: one left out earlier in the run is left out again at
    once (a line with the numbers it was made from), its count towards the next measure going on
    from where it was, so it is still measured every 18 windows of play in it and a verdict cannot
    go stale; a measure that was due when the stage was left is taken in its first window back.
    A stage never left out starts on with every count from 0, as a stage never seen. The render
    thread reads each stage's word (`rd__occ_pay_runs` with the replay's stage: the decision's
    stage and a bit for each kept stage, published at each window's end), so a stage taken again
    is left out from its first replay. A window over two stages that ends in the decision's stage
    (22, 23, 22) changes nothing. A stage number outside the table (128 and over; the discs have 104
    or 106) keeps nothing: it is decided as before the table, its decision forgotten when the stage
    changes and put back on by a window over two stages.
  - *What forgets every verdict* (`rd__occ_pay_forget`: the render thread runs the test in every
    stage from its next replay; at the next block's end every row is cleared, the decision is on
    with every count from 0, that block's window is not measured, and a line names the change when
    a stage was left out): the scene's resolution (the targets' scale changed, or brought down when
    they did not fit the GPU) and the preset or the anti-aliasing changed (`rd_core.c`
    `rd_begin_frame`), the scene's size changed (`rd_reset_scene`), a renderer made (`initCommon`:
    the start, a Graphics API switch, the device made again after a failed switch), the device lost
    or the GPU reset after a hang (`rd_ab_run.c`), and an exact save state loaded (`rd_mesh.c`
    `rd_drop_vu_meshes`, the load's renderer half). A save state continued from its checkpoint goes
    through the game's own load: its stages reach the rule as stage changes and keep their
    verdicts.
  - *No oscillation.* While on, a change needs 2 costly windows in a row, so windows that
    alternate cost and pay never leave it out; while left out, the only way back in a stage is a
    measure, at most one every 19 windows; so in one stage the decision changes at most twice in
    any 21 windows in a row (`rd_occ_pay` checks it over 20000 random windows, and over 20000
    windows of three stages visited at random with their verdicts kept: a verdict taken again is
    not a change, and a stage's count goes on over its visits).
  - *The picture.* Left out, the walk is the frustum mode's: the same NOPs in the shadow, the same
    reasons; every draw the test would have hidden is drawn and writes nothing (`rd_vis` compares
    the shadow byte for byte, `rd_cull_ab` the frustum mode's and the test's targets with every
    draw replayed). What reads the result beyond the shadow are counters: the 10 s lines, the
    scene ledger's occluded rows, `stats: cull why`. The interpolation pairs the frames as recorded,
    before the culler; the store plan, the strip joining and the fades fold read the frame as
    recorded where they must (above).
  - *What the reporter's log says it would do* (the block lines read again with the rule's sums,
    list 0's draws taken as the cull's kept draws over every list, which makes the saving smaller
    than the rule's): of the 648 blocks in play 6 are at 10 times or under (the elevator's, 56
    draws hidden for 2.85 ms at about 6.6 times) and none at 5 or under, so on that device the
    test would be left out in every stage after its first two windows, the elevator too (its
    blocks of 0 to 3 hidden draws make the row of two), and measured again every 3 minutes. Over
    that log's blocks, fed in order through the decision itself, the test runs in 197 to 201 of the
    648 blocks in play (30 to 31 %) when a stage change forgets the verdict, and in 84 to 87 (13 %)
    with each stage's verdict kept: what is left is each stage's first two windows and its
    measures, 20 of them (11 when a stage change forgot the count).
  - *Tile-based phones* keep the profile's default (`frustum`: the test never runs, so the rule
    never applies). The rule could stand in for it, but on the Mali-G52 the test cost 6.8 ms a
    replay: two windows at the start of every stage and one window every 3 minutes at that cost is
    what the profile's default avoids, so the profile's rule stays.
- *The gate.* `rd_cull_ab` ([TESTING.md](TESTING.md)) replays the fixtures of
  `test/fixtures/lists/cull.txt` (frames whose list 0 is placed by `@scene place`:
  [TESTING_FIXTURES.md](TESTING_FIXTURES.md#the-placement-rules-opt-in)) with the test off, frustum and
  full at Original 4:3, Enhanced 4:3 2x, Enhanced 2x at a wide frame's own aspect and once with MSAA
  4x: every target's PNG of both byte for byte the off run's, the full run's frustum count the
  frustum run's, each fixture's declared frustum and occluded counts, and draws skipped and hidden
  over the list. The A/B is meant to run on both lavapipe backends, Vulkan and OpenGL (the OpenGL run waits on a
  fix to the cull path under that backend, to be written up when it lands). `rd_vis` holds the
  bounds, the planes under random cameras and the VU references (`vu1_ref`) as the oracle, and the
  occlusion test's vertex and occludee bounds against the float product, the rasterisation's
  inner rule against every corner placement, its verdicts and the frame cases.
- *The key and the lines.* `[dev] cull = off | frustum | full` (`ICO_RD_CULL`; full by default:
  the frustum skip with the occlusion test; frustum by default on a tile-based profile, where the start
  line adds `the profile's default: ...`, the profile line `cull frustum (the profile: ...)` and the 10 s
  line `(profile default)` in place of `([dev] cull)`). The start line `rd: cull: full ([dev] cull, ICO_RD_CULL): ...`
  (under full a second, `rd: cull: the occlusion test: up to N occluder triangles a picture
  (ICO_RD_CULL_HIZ_TRIS), cells of 2 GS pixels`), the summary's `cull frustum`, the backend's 10 s
  line `; cull: N of M scene draws skipped a replay (F frustum, O occluded), T ms (occlusion H)
  ([dev] cull)` and `rd_replay_tool --stats`'s `stats: cull frustum: N of M scene draws skipped (F
  frustum, O occluded), T ms; not tested: E exempt, U unbounded; skipped beyond the left ...;
  occlusion: K occluder triangles (B past the budget), C cells, D draws tested, R resets, H ms`
  (`--cull off|frustum|full` sets the variable; `--occlusion` replays with it off). Where the
  occlusion test ran, the 10 s line goes on after `([dev] cull)` (so `tools/cull_log_compare.py`'s
  `CULL_RE` reads the part before as it did), each figure the mean a replay: `; occlusion: collect
  C ms (settle S, alpha A, vertices V ms for Nv vertices, Nt triangles kept of Na; cache Hc of Dc
  draws), raster R ms (Nc cells), test X ms (Nd draws tested); occluders used U, refused:
  state/chain/target/bound/program/alpha/small/no-tri a/b/c/d/e/f/g/h; past the budget B`. `H` is
  `C + R + X` (and the walk's bookkeeping around them); `S` is the decodes' settle before the
  collect, in neither `H` nor `C` (in `T`); `A` the occluders' alpha proofs and `V` the vertex
  pass, both inside `C`; `Nv` the vertices projected (in full and for the screen box alone), `Na`
  the triangles read and `Nt` those kept as occluders before the budget; `Hc of Dc` the occluder
  draws that took their triangles from the collect cache of those that reached the vertex pass;
  `R` the rasterisation of the walk's occluders and `X` the occludees' tests; then the occluder
  candidates by the rule that refused them (`stats: cull occlusion:`'s names). A collect costing
  most of `T` with `V` most of it says the vertex pass is still the cost (`Nv` against `Na`: how
  much the screen boxes left); `S` large says the decode workers were behind; `Hc` near `Dc` on a
  still scene says the cache holds. `rd_replay_tool --stats` prints the same parts after the
  reasons: `stats: cull occlusion cost: collect C ms (settle S, alpha A, vertices V ms: F in full,
  B for the screen box alone; N triangles read, K kept, L left by their batch's box, M by their
  own; cache Hc of Dc draws), raster R ms, test X ms; fast on|off, check: N checked, W wrong`.
  Under the default `full` the 10 s line then gives the in-play rule's state (above) at the
  block's end: `; occlusion test: on in stage S (last measured C ms against V ms saved; K of 2
  costly windows in a row)`, `; occlusion test: left out in stage S (...; measured again after N
  more windows of play)` or `; occlusion test: measured again in stage S (left out; ...)`
  (`not measured yet` in place of the figures before a window was measured). A change of the
  decision is a line of its own: `rd: cull: the occlusion test left out in stage 22: it cost more
  than 10 times what it saved in 2 windows of play in a row; in the last it took 3.02 ms of the
  render thread a picture and hid 6.0 draws, worth about 0.044 ms (0.0036 ms a draw of the GPU's
  list 0 and pre-pass, 0.0037 of the render thread's walk); kept for the run, measured again after
  18 windows of play in this stage`, `rd: cull: the occlusion test back on in stage S: measured again it
  took ...: within 5 times what it saves`, `rd: cull: the occlusion test back on: stage T is
  another stage (stage S keeps its verdict, left out, for the run), measured again`, `rd: cull: the
  occlusion test left out in stage S again, the verdict kept from earlier in the run: when it was
  made it took C ms of the render thread a picture and hid H draws, worth about V ms (...); measured
  again after N more windows of play` (or `measured again in its next window of play`, with `; then
  the occlusion test back on in stage S: ...` when that window's measure pays), and `rd: cull: the
  occlusion test's verdicts forgotten (the preset changed): it was left out in N stages; every stage
  measured again from the next window`. A stage number of 128 or more keeps the words of before the
  table: `measured again in another stage or after 18 windows of play`, `back on: stage T is another
  stage (it was left out in stage S)`, and for a window that went over another stage and back, `rd:
  cull: the occlusion test back on: the window went over another stage and back to stage S (it was
  left out there), measured again`. The 10 s state gains `; kept for the run: left out in K other
  stages` while other stages keep a verdict. The summary's `cull full` says
  nothing of it: that line is written once, as the window opens, before any window is measured.
- *The skin check.* `rd_replay_tool --skin-check` checks every skinned command of the dump
  through the skinned draws' bone-block check and prints `<dump>: skin check: ...`
  ([VU_SKIN_CHECK.md](VU_SKIN_CHECK.md#switches)).
- *Why each command was or was not skipped.* `rd_replay_tool --stats` follows that line with
  `stats: cull why: <reason> <count>; ...`: one reason a scene draw command, the counts summing to
  M (`rd_vis.h`, `RD_VIS_WHY_*`). Skipped: by the stream's box, by the batches' box (what only the
  batches' box took). Not tested: particles, the 2D lists (11, 12), no target, a skinned draw under clip none (code 34).
  Occluded: by the occlusion test. A mesh or grid under code 34 is `code 34 reaches`.
  Not bounded: no payload, clip unknown, no mesh (no record, a program the layout does not fit, a
  batch range outside it), no bound (none or not finite), skinned refused, grid refused. Replayed
  because the bound reaches the target: skinned, grid, scissor mesh (code 36, which is never
  skipped behind the eye), mesh of several batches (a whole-mesh box too loose for the draw's
  packets where the batches' box does not help), one-batch mesh (the draw is partly or wholly in
  the rectangle, or its triangles are, through the box, outside it). `stats: cull occlusion:` follows
  (`RD_VIS_HZ_*`): list 0's mesh commands as occluder candidates by the first rule that refused
  them (state, chain plane, no PSMZ32 depth, skipped or unbounded, program, alpha test not proven,
  box under a 64th of the frame, no exact triangle) or `occluder used`, and the list-0 draws the
  frustum test kept by their outcome (occluded; not a mesh or grid under GEQUAL; no record; no
  occluder yet; box refused; box outside the record; a cell uncovered; within the margin).
  `tools/cull_corpus.py` runs
  the corpus under `--cull off|frustum|full` with `--occlusion`'s count of the draws that put no
  sample on the screen beside it, and writes `build-host/tmp/v0101/evidence/perf/cull.md`
  ([TESTING.md](TESTING.md)).

## The reduction by its own entry

On by default (`RD_REDUCE_SPEC_DEFAULT` 1 in `port/render/rd_reduce_spec.h`) on every class under
Vulkan whose start-up self-test passes; the same bytes.

At scale 1 (the Original preset at 1x) the reduction (list 12: SCENE into DISPLAY, two SCENE rows
a DISPLAY row at half height) is one draw of `fx_sprite_ps`, the GS sprite model
(`port/render/rd_replay.c` `doBlurSpriteDraw`; above 1x it is the hardware sprite, see [the present
from SCENE](RENDER_POST.md#the-present-from-scene-off-by-default-until-measured)). That module holds every staticBlur sprite's path: the above-1x kernel's two
loops, the destination read, DATE, the integer blend and the alpha test, chosen at run time from
DrawCB words. On the Mali-G52 MC2 at half height that one draw over 0.18 Mpx is 2.27 ms a picture
(the reporter's first room). Its sample: corners a quarter pixel before pixel 0 and U, V from half a
texel, so the GS bilinear takes a quarter of the next column and, at half height, half of the next
row: four taps a texel, which stay.

`fx_reduce_ps` is the same source built with `ICO_FX_REDUCE` (`port/shaders/fx_sprite.hlsl`), as
`fx_paste_ps` is for the paste:

| word | in `fx_reduce_ps` |
| --- | --- |
| flags: TEXTURED | set |
| flags: ABOVE1X, ABE, PABE, DATE, DATM, DST (and the frame-size forms, never in the default build) | clear (their branches and loads not in the module) |
| flags: TFX, TCC, LINEAR, CLAMP_S, CLAMP_T, FBA, FOLD | read from `g_mode.x` (FOLD: the fades fold's steps on the bilinear's taps, [The fades fold](RENDER_POST.md#the-fades-fold)) |
| TEXFMT | RGBA32 (SCENE's colour) |
| the alpha test | off |
| the source's scale and crop | 1 and none (SCENE at 1x) |
| the colour, the fold's words, the rect, the UVs, TEX0's size, the target's scale and origin | run-time values, as in `fx_sprite_ps` |

**Exact.** `port/render/rd_reduce_spec.c` draws a reduction through `fx_reduce_ps` only when its
DrawCB holds the constants' values and its key is the start-up set's (`fx_sprite_ps` at Z ALWAYS
without the Z write, no depth, RGBA8, the colour mask whole, single-sampled; not the UINT twin
`fx_sprite_u_ps`, which the desktop classes draw it with and the tile-based classes do not have):
`rd__reduce_spec_why`, pure, with a reason for each refusal. A start-up self-test
(`rd__reduce_spec_selftest`, beside the paste's) draws reductions both ways from a random source
over a random destination and compares every byte: at DISPLAY's own size from a source of SCENE's
(where both are made at scale 1), at 1x full height (one source row a row), 1x half height (two),
half height with the half-line offset and a 2x target, each in five bands of rows with five DrawCB
forms (the reduction itself, the fades fold's two steps with its rounding bit, nearest DECAL with
FBA and REPEAT, HIGHLIGHT with a clamp on one axis and an ignored TEXA and alpha test word,
HIGHLIGHT2 with four fold steps). Any difference keeps `fx_sprite_ps` for the run. Made on Vulkan
alone; off for a start after a lost one (the loss ladder's `ICO_LOSS_ROW`, said in its state line).
Its one pipeline key is in the start-up set wherever the module is made.

What it removes, in counts: nothing the GPU is handed changes but the module of that one draw a
picture (the same pass, the same four taps a texel, the same bytes); the module loses the
above-1x kernel's loops and the destination, blend and alpha-test paths. What that saves on the
phone is not measured: the rc bench's row `the reduction by fx_sprite_ps (not its own entry)`
prices it.

**Switch and lines.** The tests' `ICO_RD_REDUCE_SPEC=0` (off), `1` (on whatever the build's
default; the module and the self-test still decide) and `sabotage` (the self-test's own
`fx_reduce_ps` draw given another tint, so it must refuse). No setting. Lines:

```
rd: reduce: the reduction by its own entry (fx_reduce_ps, fx_sprite_ps's reduction path alone at scale 1): on (the build's default; self-test passed: 213760 texels the same at 688x256, DISPLAY's own size, and at 1x full and half height, the half-line and a 2x target)
rd: reduce: the reduction by its own entry (fx_reduce_ps; self-test: 213760 texels the same at 688x256 and four more cases, five DrawCB forms each): the same bytes
rd: reduce: self-test failed at texel N (x, y) of case half (96x56): RRGGBBAA for RRGGBBAA: fx_sprite_ps draws the reduction
rd: reduce: the reduction drawn by fx_reduce_ps, frame F (SCENE into DISPLAY at scale 1, flags 0x79; reported once)
rd: reduce: a reduction kept fx_sprite_ps: <why> (frame F, flags 0x..., TEXA word 0x...; reported once for this reason)
window: reduce: R reductions by fx_reduce_ps of S at scale 1, K kept on fx_sprite_ps (counts by why)
```

## The reduction above 1x by its own entry

`port/render/rd_reduce_hw.c` (`rd_reduce_hw.h`). Above 1x the reduction's textured sprite (list
12, SCENE into DISPLAY) is the hardware sprite (`rd_replay.c` `doBlurSpriteDraw`,
`rd_blur.c` `rd__blur_screen_fallback`), a screen sprite drawn by `sprite_ps`, the screen family's
one module: DATE, the above-1x kernel's loops and B-spline and the GS's levels are in it besides the
reduction's path, chosen at run time. On the PowerVR phone at 2366 x 1080 that one draw is 0.6 to
1.4 ms a picture in every stage, where the present's two window passes (twice the stores, five
times the shaded pixels with the blit shaders) take 0.37 to 0.46 ms.

`sprite_reduce_ps` (and `sprite_reduce_ps_nodual` for a device without dual-source blending) is
`sprite.hlsl` built with `ICO_SPRITE_REDUCE`: `sprite_ps` with the code of DATE, the above-1x kernel
and the GS's levels left out, every other word read at run time as `sprite_ps` reads it (the
nearest or the sampler's sample, TEXA's expansion, the fades fold, the texture function, the alpha
test, the outputs). The draw takes it only for a DrawCB without `DF_DATE`, `DF_DATM`,
`DF_DATE_DST`, `DF_ABOVE1X`, `DF_GS_LOD`, `DF_GS_BILINEAR_GRID`, the plane and AA1 flags
(`RD_REDUCE_HW_HELD`) and a key of the reduction's form (`sprite_ps`'s plain build or its `_nodual`
pass, no blend, the colour mask whole, no depth or stencil, RGBA8): so each value is the one
`sprite_ps` computes, in the same statements. The hook: `doBlurSpriteDraw` opens a window around the
hardware sprite (`rd__reduce_hw_begin`, `_end`), `rd_pixel_plan.c` `rd__fill_draw_cb_extra` notes
the draw with its final DrawCB (`rd__reduce_hw_note`) and `rd_pipeline.c` `rd__set_pipeline` binds
the twin (`rd__reduce_hw_turn`, after the shadow composites' own entry's turn). The twins of every
start-up key of the form are in the start-up set (`rd__reduce_hw_keys`).

A start-up self-test (`rd__reduce_hw_selftest`, from `rd__lamps_selftest`) draws the sprite both
ways over random sources and random destinations through the screen planner's own key of the
reduction's state (under the two-pass blend its passes), its UVs a whole texel from each texel's
own, and compares every byte: the Pixel's 2366 x 1080 at 2.812 x 2.411 with the sample one texel
to the right, 2x and 3x (one texel right and down), each in five bands of rows with five DrawCB
forms (the reduction, the fades fold's two steps with its rounding bit and bars at a third and
two thirds of the rows, nearest DECAL with FBA, an alpha test with a TEXA word, the fold's four
steps with PABE and FBA). Any difference keeps `sprite_ps` for the run. On every backend whose
shader table holds the module; off for a start after a lost one (`ICO_LOSS_ROW`).

**Switch and lines.** `RD_REDUCE_HW_DEFAULT` 1; the tests' `ICO_RD_REDUCE_HW=0`, `1` and
`sabotage` (the self-test's own draw of the entry given FBA in its first band). No setting. The rc bench's
exact row `the reduction above 1x by sprite_ps (not its own entry)` prices it on the phone.

```
rd: reduce: the reduction above 1x by its own entry (sprite_reduce_ps, sprite_ps without DATE, the above-1x kernel and the GS's levels): on (the build's default; self-test passed: 6501312 texels the same at 2366x1080 2.812x2.411, 2x and 3x, five DrawCB forms each)
rd: reduce: above 1x: self-test failed at texel N (x, y) of case pixel (2366x1080): RRGGBBAA for RRGGBBAA: sprite_ps draws the reduction
rd: reduce: the reduction above 1x drawn by sprite_reduce_ps, frame F (SCENE into DISPLAY by the hardware sprite; reported once)
window: reduce: R reductions above 1x by sprite_reduce_ps of S, K kept on sprite_ps (counts by why)
```

Tests: `rd_reduce_hw` (CPU), `rd_reduce_hw_ab` and `rd_reduce_hw_sabotage`
([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

## The motion blur by its own entry

`port/render/rd_mblur_spec.c` (`rd_mblur_spec.h`). `staticBlur.c` `MotionBlur` (list 7) draws
DISPLAY (PSMCT24, TEXA's alpha) over the whole of SCENE with one sprite, ALPHA LERP FIX
(`motionBlurAlpha`), the GS bilinear, every picture the effect is on (Options > Effects > Motion
blur, on in every preset; Original's form). Where the pass cannot read its own colour (no local
read: Adreno, the Mali class, llvmpipe) the sprite is drawn from SCENE's snapshot through
`fx_sprite_ps`, whose module holds the above-1x kernel's two loops, the fades fold, DATE and the
alpha test besides this path. On the Pixel 4 XL (Adreno 640) that one draw is 22 to 30 ms a
picture at 3042 x 1440 (4.38 Mpx: 5 to 7 ns a fragment) and 1.1 ms at Original's 512 x 448 (0.23
Mpx: 4.8 ns), where the crack fill's one full-target draw is about 1 ns a fragment.

`fx_mblur_ps` is `fx_sprite.hlsl` built with `ICO_FX_MBLUR`: TEXTURED, ABE and DST held set,
ABOVE1X, DATE, DATM and FOLD clear, no alpha test; every other word read at run time (TFX, TCC,
LINEAR, CLAMP_S, CLAMP_T, PABE, FBA, the TEXA word, the blend's register, FIX and COLCLAMP, the
source's scale and crop). The blend stays the shader's integer arithmetic on the snapshot, so it
is one module and one draw on every device, with or without dual-source blending. The draw takes
it only for a DrawCB of those values and `fx_sprite_ps`'s plain key (`rd__mblur_spec_why`): so each
value is the one `fx_sprite_ps` computes, in the same functions in the same order. A start-up
self-test (`rd__mblur_spec_selftest`) draws motion blurs both ways from random sources over random
destinations, the destination read from a copy as from the snapshot, and compares every byte:
SCENE's own size and scale with DISPLAY's, 1x with DISPLAY at half its rows, the Pixel 4 XL's
3042 x 1440 at 3.728 x 3.214 with DISPLAY's rows at full height, and 2x, five DrawCB forms each.
Any difference keeps `fx_sprite_ps` for the run. On every backend whose shader table holds the
module; off for a start after a lost one (`ICO_LOSS_ROW`). Where SCENE and DISPLAY have the
RGBA8_UINT view (the desktop classes) the motion blur would take `fx_sprite_u_ps`; with the entry
on, `doBlurSpriteDraw` keeps the UNORM views for it instead (`fx_sprite_u_ps` writes
`fx_sprite_ps`'s bytes), so the one lean entry draws it on every device without local read.
Where the profile reads destinations by local read (`fxDstLocal`: the PowerVR class, a tile class
on a driver that offers it) the frame-size post sprites' plan (`rd_fx_plan.c`) draws the motion
blur in SCENE's open pass through `fx_local_ps` before `doBlurSpriteDraw`'s snapshot path, so this
entry is not reached there and the line counts no motion blur: its twin on the local read is the
next section's.

The motion blur covers SCENE and writes every channel, so it draws into SCENE's snapshot texture,
which becomes SCENE's colour (`rd_replay.c` `blurSwapTarget`, issue 103). The pass begun for it
then loaded that texture's old bytes, which the sprite overwrites at every texel: that pass now
begins with its colour DONT_CARE (outside the MSAA epoch). On the Pixel 4 XL that is 16.7 MB of
loads a picture at 3042 x 1440. `ICO_RD_SWAP_LOAD=1` (the tests' A/B) loads as before.

**Switch and lines.** `RD_MBLUR_SPEC_DEFAULT` 1; the tests' `ICO_RD_MBLUR_SPEC=0`, `1` and
`sabotage` (the self-test's own draw of the entry given another FIX in its first band). No
setting. The rc bench's exact row `the motion blur by fx_sprite_ps (not its own entry)` prices it.

```
rd: mblur: the motion blur by its own entry (fx_mblur_ps, fx_sprite_ps without the above-1x kernel, the fades fold, DATE and the alpha test): on (the build's default; self-test passed: N texels the same at 3042x1440, SCENE's own size, and at 1x, 3042x1440 3.728x3.214 and a 2x target)
rd: mblur: self-test failed at texel N (x, y) of case p4xl (3042x1440): RRGGBBAA for RRGGBBAA: fx_sprite_ps draws the motion blur
rd: mblur: the motion blur drawn by fx_mblur_ps, frame F (flags 0x..., TEXA word 0x..., FIX 64; reported once)
window: mblur: M motion blurs by fx_mblur_ps of S, K kept on fx_sprite_ps (counts by why)
```

Tests: `rd_mblur_spec` (CPU), `rd_mblur_spec_ab` and `rd_mblur_spec_sabotage`
([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

## The motion blur by its own entry on the local read

`port/render/rd_mblur_local.c` (`rd_mblur_local.h`). Where the profile reads destinations by local
read (the owner's PowerVR phone: "fx local read on") the motion blur is drawn in SCENE's open pass
by the local form (`rd_fx_plan.c` `fxDraw`, `FX_LOCAL`) through `fx_local_ps`, the general local
twin of `fx_sprite_ps` with the above-1x kernel's loops, the fades fold, DATE and the alpha test in
the module. `fx_local_mblur_ps` is the same source built with `ICO_FX_MBLUR` and
`ICO_FX_DST_LOCAL`: the previous section's constants (`TEXTURED`, `ABE` and `DST` set; `ABOVE1X`,
`DATE`, `DATM`, `FOLD` clear; no alpha test) on `fx_local_ps`'s bindings (`layoutLocal`: slot 1 the
input attachment, slot 2 the texture). The local form's draw asks `rd__mblur_local_pipe`: a motion
blur whose DrawCB holds those values on `fx_local_ps`'s key is drawn through the same key with the
twin's module. One draw in the same pass, the same bindings, no blend state: the same on every
device with the local read. The SPIR-V is 5,429 words against `fx_local_ps`'s 8,569 (DXC here).

**Exact.** Every value the twin computes is `fx_local_ps`'s from the same words. The start-up
self-test (`rd__mblur_local_selftest`, from `rd_fog_selftest` after the aura's; in
`rd_replay_tool` where `ICO_RD_MBLUR_LOCAL` is set) replays `rd_mblur_pass.c`'s frame (cells into
DISPLAY and SCENE, list 7's MotionBlur at FIX 36) with the twin off and on and compares every byte
of SCENE; both replays must have drawn the motion blur by the local read, the second through the
twin. `ICO_RD_MBLUR_LOCAL=sabotage` gives the twin's draw FIX 37 there: it must refuse.

**Switch and lines.** The pattern of the fog inside SCENE's pass: on in release candidates
(`RD_MBLUR_LOCAL_RC_DEFAULT`, `ICO_RC_TOOLS`) on every device with the local read, held until the
self-test passes; a release reads the device table's `MBLUR_LOCAL`, which no row sets; off for a
start after a lost one; not applicable without the local read. `ICO_RD_MBLUR_LOCAL=0|1|sabotage`
is the tests' word ([TESTING.md](TESTING.md)), no setting. The rc bench's exact row `the motion
blur on the local read by fx_local_ps (not its own entry)` (or the other way) prices it.

```
rd: mblur local: asked, held until its start-up self-test passes (a release candidate's default): the motion blur on the local read by its own entry (fx_local_mblur_ps: fx_local_ps without the above-1x kernel, the fades fold, DATE and the alpha test), the same bytes as fx_local_ps by its start-up self-test
rd: mblur local: on (self-test passed: every texel of 2364x1080 the same bytes, FIX 36 by the local read)
rd: mblur local: off for the run (self-test failed at texel X, Y of WxH (N texels differ): RRGGBBAA for RRGGBBAA; ICO_RD_MBLUR_LOCAL=sabotage): fx_local_ps draws the motion blur
rd: mblur local: the motion blur drawn by fx_local_mblur_ps in the open pass, frame F (flags 0x..., TEXA word 0x..., FIX 36; reported once)
window: mblur local: M motion blurs on the local read by fx_local_mblur_ps of S, K kept on fx_local_ps (counts by why)
<dump>: stats: mblur local on (self-test passed: ...): 1 of 1 motion blurs on the local read by fx_local_mblur_ps; the run: 1 of 1
```

Tests: `rd_mblur_local` (CPU), `rd_mblur_local_ab` and `rd_mblur_local_sabotage`
([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

## The softening's composite by the lean sprite entry

`port/render/rd_soft_hw.c` (`rd_soft_hw.h`). `gsb_antiAlias`'s second half (`rd_post.c`
`postAaComposite`, list 10) draws AA1 and then AA0, work buffers at the PS2's size, over the whole
of SCENE, each a LERP FIX sprite (FIX the room's softening level, PABE 0, Z ALWAYS without a
write) through `sprite_ps`. On the Pixel 4 XL at 3042 x 1440 that pass is 16 to 20 ms a picture
for its two whole-target draws (8.76 Mpx, about 2 ns a fragment), the largest part of the
softening's 30 to 63 ms (the rest: SCENE into AA0 by the above-1x box, about 10 ms, and AA0 into
AA1).

The composite takes none of the code `sprite_reduce_ps` leaves out (a work buffer is never
resampled above 1x, the AA targets have no levels, TEST 0x30000 has no DATE), so it is drawn by
that module (`rd_reduce_hw.c` makes it and its `_nodual` twin). The blend stays where the screen
planner puts it, the twin changing only each pass's fragment module: dual-source where the device
has it, the two-pass blend's pair (`sprite_reduce_ps_nodual`) where it has not. The gate
(`rd__soft_hw_key_ok`, `rd__soft_hw_flags_why`) takes `sprite_ps`'s keys of the composite's form
(any fixed-function blend, no depth or one neither tested nor written, the colour mask whole or,
under the plain `_nodual` entry, the two-pass blend's colour pass (RGB) and alpha pass (A), RGBA8,
no stencil, DATE or AA1, single-sampled) and DrawCBs without `RD_REDUCE_HW_HELD`; the draw is the
composite's where the replay's pass is the softening's, on SCENE, its texture AA0 or AA1. Without
dual-source blending each composite draw is those two passes, each counted and each drawn by the
twin (`gs_dual_out` reads the pass from the DrawCB in both modules). A note waits for the bind of
the command that drew it, keyed by its pass's key: a screen run binds after the next command was
noted, and a pair binds its two keys in turn.
A start-up self-test (`rd__soft_hw_selftest`) draws the composite both ways through the planner's
passes for the LERP FIX state on the device from random sources at scale 1 over random scaled
destinations, and compares every byte: 3042 x 1440 from 408 x 256, 2366 x 1080 from 421 x 256,
and 2x, five FIX and DrawCB forms each. It is on where that and the module's own self-test pass.

**Switch and lines.** `RD_SOFT_HW_DEFAULT` 1; the tests' `ICO_RD_SOFT_HW=0`, `1` and `sabotage`
(the twin's arm given FBA in its first band). No setting. The rc bench's exact row `the
softening's composite by sprite_ps (not the lean entry)` prices it.

```
rd: soft: the softening's composite by the lean sprite entry (sprite_reduce_ps, sprite_ps without DATE, the above-1x kernel and the GS's levels): on (the build's default; self-test passed: N texels the same at 3042x1440, 2366x1080 and 2x, five FIX and DrawCB forms each)
rd: soft: the softening's composite drawn by sprite_reduce_ps, frame F (AA0 or AA1 over SCENE; reported once)
window: soft: C softening composites by sprite_reduce_ps of S, K kept on sprite_ps (counts by why)
```

Tests: `rd_soft_hw` (CPU), `rd_soft_hw_ab` and `rd_soft_hw_sabotage`
([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

## Untextured screen draws by their own entry

`port/render/rd_flat_hw.c` (`rd_flat_hw.h`). The pause menu is list 11: a sprite over the whole
frame, untextured, black at As 76 through LERP As (the dim), the menu's words as small textured
sprites, and the brightness step at the list's end. The fades fold
([RENDER_POST.md](RENDER_POST.md#the-fades-fold)) takes the list's last run of full-frame lerp
sprites into the reduction: in play that is the whole list (the dim at As 0 and the step), so list
11 draws nothing; on the pause menu the run is the step alone (the words come after the dim), so
the dim and the words are drawn, in a pass on SCENE of their own. A release candidate's bench on
the Pixel 4 XL (a paused picture, 73.6 ms) priced list 11 not drawn at 29.5 ms: its draws, its
pass on SCENE with SCENE's depth, and the softening's composites, which the softening's fold into
the reduction cannot take while list 11 draws on SCENE after them. On the same bench one
full-target draw through `sprite_ps` cost 11.9 ms (the reduction) and 14.0 ms (the softening's
composite) more than through `sprite_reduce_ps`. The fog's offset (`ZFog.c` `fog_DrawFog`, where
the stage's `fogOffsetA` is above 0) is another such draw, in every picture of a fogged room: list
4, after the fog, one sprite over the whole frame in the stage's fog colour at As `fogOffsetA`
through LERP As, Z ALWAYS without a write (the committed play frames `fx-phone-4657`,
`fx-opening-sun`, `fx-cards-189`, `fx-gate`).

`sprite_flat_ps` (`sprite.hlsl` `ICO_SPRITE_FLAT`, and `sprite_flat_ps_nodual`) is `sprite_ps`'s
untextured path alone: the vertex colour rounded, the alpha test and the outputs (`gs_dual_out`),
each on the same run-time words. For a DrawCB without `DF_TEXTURED` and without
`RD_REDUCE_HW_HELD` (DATE, the above-1x kernel, the GS's levels, the planes, AA1) those are the
statements `sprite_ps` runs, in its order. The gate (`rd__flat_hw_key_ok`,
`rd__flat_hw_flags_why`) takes `sprite_ps`'s keys of the softening composite's form (any
fixed-function blend or none, no depth or one neither tested nor written, the colour mask whole or
the two-pass blend's pair, RGBA8, no stencil, DATE, AA1 or AFAIL split, single-sampled) and
untextured DrawCBs; the twin changes only each pass's fragment module, so the blend stays the
screen planner's. Every list: the dim and the fog's offset are the draws it is for, and any other
untextured screen draw of the form is the same statements. A note waits for the bind of the command that drew it, keyed by
its pass's key, as the softening composite's. A start-up self-test (`rd__flat_hw_selftest`) draws
five untextured forms both ways through the planner's passes for each on the device over random
destinations and compares every byte: the dim (black at As 76, LERP As), LERP As with PABE and the
corners' colours apart (As across and above 0x80), LERP FIX 0x30 with FBA, the premultiplied add
`Cs As + Cd`, and no blend with the alpha test GREATER 0x40; at 3040 x 1440, 2366 x 1080 and 2x.
It is on where that passes. The draw draws over every column and row of SCENE as before: the
pass, its loads and stores and the softening's composites are as they were.

**Switch and lines.** `RD_FLAT_HW_DEFAULT` 1, every device and backend where the module is made,
off on the loss ladder's rung (`ICO_LOSS_ROW`); the tests' `ICO_RD_FLAT_HW=0`, `1` and `sabotage`
(the twin's arm given FBA in its first band). No setting. The rc bench's exact row `untextured
sprites (the fog's offset, the pause dim) by sprite_ps (not their own entry)`, offered on a frame
with the fog or an action in list 11, prices it.

```
rd: flat: untextured screen draws (the pause menu's dim) by their own entry (sprite_flat_ps, sprite_ps's untextured path alone): on (the build's default; self-test passed: N texels the same at 3040x1440, 2366x1080 and 2x, five untextured forms each)
rd: flat: an untextured screen draw drawn by sprite_flat_ps, frame F (command C; reported once)
rd: flat: an untextured screen draw kept sprite_ps: <why> (frame F, command C; reported once for this reason)
window: flat: T untextured screen draws by sprite_flat_ps of S, K kept on sprite_ps (counts by why)
<dump>: stats: flat hw on (self-test passed: ...): 1 untextured screen draws by sprite_flat_ps of 1; the run: 1 of 1
```

Tests: `rd_flat_hw` (CPU), `rd_flat_hw_ab` and `rd_flat_hw_sabotage`
([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

## The glow's mask by its own entry

`port/render/rd_mask_spec.c` (`rd_mask_spec.h`). The glow's first step (`makeMaskPatternToWork2`,
list 7) draws SCENE's alpha into WORK2: MODULATE with RGBAQ's RGB 0 and no blend. WORK2 has SCENE's
size, scale and crop, so above 1x it is a full-size target (3040 x 1440 on the Pixel 4 XL). Where
the glow fold is off (the tile-based class, the Pixel 4 XL among it) the fx plan draws it in the
open pass as the alpha alone (`RD_FXF_ALPHA_ONLY`) through `fx_frame_ps`, the largest module of the
fx family (18,110 SPIR-V words on the integration build): it holds the above-1x box and B-spline
kernels, the glow fold's `fx_glow_texel`, the texture function, the destination read, DATE and the
blend besides the alpha's own loads. The mask is drawn in every picture whose glow's light plan
draws the chain whole (the opening's sun and lamps).

`fx_mask_ps` (`fx_sprite.hlsl` built with `ICO_FX_FRAME` and `ICO_FX_MASK`) is `fx_frame_ps` with
TEXTURED and ALPHA_ONLY held set and ABOVE1X, ABE, DATE, DATM, DST, OUT_PREMUL, FOLD, GLOW_MASK,
GLOW_KEPT and AS_FACTOR held clear; every other word is read at run time as `fx_frame_ps` reads it,
so the paths the mask never takes are not in the module. For a DrawCB whose first word is exactly
those set bits plus TFX, TCC, LINEAR, the clamps, PABE and FBA, every value is `fx_frame_ps`'s, in
the same statements: the coverage test against the rect, U and V, `fx_alpha_only`, and
`fx_sprite_out`'s alpha test and FBA. The gate (`rd__mask_spec_why`) takes `fx_frame_ps`'s keys
(RGBA8, no destination read, single-sampled) and such DrawCBs; the hook is `rd_fx_plan.c` `fxDraw`'s
alpha alone. A start-up self-test (`rd__mask_spec_selftest`) draws the mask both ways from a random
source over a random destination at SCENE's own size and scale, 1x, 2x and 2.812 x 2.411, five
DrawCB forms each (the mask's own; nearest with FBA and the alpha's clamp; RGBAQ's alpha alone with
both clamps; the alpha test GREATER 0x40 with the unread TFX and PABE bits; a rect inside the frame
by fractions of a pixel), and compares every byte.

**Switch and lines.** `RD_MASK_SPEC_DEFAULT` 1, every backend where `fx_frame_ps` and the module
are made, off on the loss ladder's rung; the tests' `ICO_RD_MASK_SPEC=0`, `1` and `sabotage` (the
twin's arm at another alpha in its first band). No setting. The rc bench's exact row `the glow's
mask by fx_frame_ps (not its own entry)`, offered on a frame with the glow's chain, prices it.

```
rd: mask: the glow's mask by its own entry (fx_mask_ps, fx_frame_ps's alpha alone without the kernels, the blend and DATE): on (the build's default; self-test passed: N texels the same at 3040x1440, SCENE's own size, and at 1x, a 2x target and 2.812x2.411, five DrawCB forms each)
rd: mask: the glow's mask drawn by fx_mask_ps, frame F (flags 0x4019, alpha 128; reported once)
window: mask: M glow masks by fx_mask_ps of S, K kept on fx_frame_ps (counts by why)
<dump>: stats: mask spec on (self-test passed: ...): 1 glow masks by fx_mask_ps of 1; the run: 1 of 1
```

Tests: `rd_mask_spec` (CPU), `rd_mask_spec_ab` and `rd_mask_spec_sabotage`
([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

## Screen draws above 1x by their own entry

`port/render/rd_a1x_hw.c` (`rd_a1x_hw.h`). The softening's first sprite (`gsb_antiAlias`,
`rd_post.c` `postAaDownsample`, list 10) reads SCENE into AA0, a work buffer at the PS2's size, by
`sprite_ps`'s above-1x kernel (`sprite.hlsl` `sprite_above1x`: the area box, its x axis by
bilinear pairs under `DF_A1X_PAIRS` where `rd_aa0_pairs.c` turns them on). On the Pixel 4 XL's
release-candidate bench that draw not drawn took 7.9 ms off a 73.6 ms paused picture. The
reduction's and the softening composite's lean entry (`sprite_reduce_ps`) leaves the kernel out,
so it never took this draw.

`sprite_a1x_ps` (`ICO_SPRITE_A1X`, and `sprite_a1x_ps_nodual`) is `sprite_ps` with DATE, the GS's
levels (`gs_sample`'s `DF_GS_LOD` branches) and the fades fold left out; the kernels, the pairs,
TEXA, the texture function, the alpha test and the outputs are kept, each on the same run-time
words, so the loads form and the pairs form alike are `sprite_ps`'s statements. The gate
(`rd__a1x_hw_key_ok`, `rd__a1x_hw_flags_why`) takes `sprite_ps`'s keys of the softening
composite's form and DrawCBs with `DF_TEXTURED` and `DF_ABOVE1X` and none of `RD_A1X_HW_HELD`
(DATE, DATM, the destination's DATE, the GS's levels and grid, the fades fold, the planes, AA1);
the note and the turn are the softening composite's. A start-up self-test (`rd__a1x_hw_selftest`)
draws five forms both ways through the planner's passes from a random source at 3040 x 1440 into
408 x 224 and from 1696 x 896 into 424 x 224, and compares every byte: the box by loads with PABE
and the clamps (postAaDownsample's), the same with the pairs, nearest DECAL with FBA, the B-spline,
and an alpha test with a TEXA word over a LERP As blend.

**Switch and lines.** `RD_A1X_HW_DEFAULT` 1, every device and backend where the module is made,
off on the loss ladder's rung; the tests' `ICO_RD_A1X_HW=0`, `1` and `sabotage` (FBA on the twin's
first band). No setting. The rc bench's exact row `the softening's SCENE into AA0 by sprite_ps
(not its own entry)` prices it.

```
rd: a1x: screen draws above 1x (the softening's SCENE into AA0) by their own entry (sprite_a1x_ps, sprite_ps without DATE, the GS's levels and the fades fold): on (the build's default; self-test passed: N texels the same from 3040x1440 and 1696x896, five forms each, the box by loads and by pairs among them)
window: a1x: T screen draws above 1x by sprite_a1x_ps of S, K kept on sprite_ps (counts by why)
<dump>: stats: a1x hw on (self-test passed: ...): 1 screen draws above 1x by sprite_a1x_ps of 1; the run: 1 of 1
```

Tests: `rd_a1x_hw` (CPU), `rd_a1x_hw_ab` and `rd_a1x_hw_sabotage`
([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

## Sprites without a blend by their own entry

`port/render/rd_fx_plain.c` (`rd_fx_plain.h`). The glow's second step reads WORK2 into WORK0 at
the PS2's size. Where the glow fold is off (the tile-based class) WORK2 has SCENE's size and scale,
so the sprite is drawn by `fx_sprite_ps`'s above-1x area box, about 7 x 13 WORK2 texels a WORK0
texel on the Pixel 4 XL, in every glow picture of the opening; the eye blur's first sprite and the
aura's FEED128 copy are the same kind of draw: a staticBlur sprite that neither blends nor reads
its destination, drawn by `rd_replay.c` `doBlurSpriteDraw`'s own path.

`fx_plain_ps` (`fx_sprite.hlsl` `ICO_FX_PLAIN`) is `fx_sprite_ps` with ABE, DST, DATE, DATM and FOLD
held clear; every other word (TEXTURED, TFX, TCC, LINEAR, the clamps, PABE, FBA, ABOVE1X, the TEXA
and alpha test words, the source's scale and crop) is read at run time as `fx_sprite_ps` reads it,
so the kernels stay and the destination read, the GS blend's arithmetic, DATE and the fades fold
leave the module. The gate (`rd__fx_plain_why`) takes `fx_sprite_ps`'s UNORM keys (RGBA8, no
destination read, single-sampled; not the UINT twin) and DrawCBs whose first word holds only those
bits; the hook follows the reduction's and the motion blur's own entries in `doBlurSpriteDraw`. A
start-up self-test (`rd__fx_plain_selftest`) draws five forms both ways from a random source at
3.75 x 3.214 and at 2x into targets at scale 1 (the area box with TCC and the GS bilinear, nearest
with FBA and the clamps, the B-spline with DECAL, the box with an alpha test and a TEXA word,
untextured with FBA) and compares every byte.

**Switch and lines.** `RD_FX_PLAIN_DEFAULT` 1, every backend where the module is made, off on the
loss ladder's rung; the tests' `ICO_RD_FX_PLAIN=0`, `1` and `sabotage` (another RGBAQ on the twin's
first band). No setting. The rc bench's exact row `the glow's WORK2 into WORK0 and other unblended
sprites by fx_sprite_ps (not their own entry)` prices it, and `the glow fold on (the mask computed
in its reduction)` prices the fold on the tile-based class, where its profile keeps it off
([RENDER_POST.md](RENDER_POST.md#the-glows-mask-in-its-reduction): its rules and why it is off on
a tiler): the same bytes on
DISPLAY, WORK2's own bytes not the mask after a folded picture (the next picture's fill covers
them).

```
rd: plain: the sprites without a blend or a destination read by their own entry (fx_plain_ps, fx_sprite_ps without the destination read, the blend, DATE and the fades fold): on (the build's default; self-test passed: N texels the same from sources at 3.75x3.214 and 2x, five forms each)
window: plain: T sprites without a blend by fx_plain_ps of S, K kept on fx_sprite_ps (counts by why)
<dump>: stats: fx plain on (self-test passed: ...): 3 sprites without a blend by fx_plain_ps of 3; the run: 3 of 3
```

Tests: `rd_fx_plain` (CPU), `rd_fx_plain_ab` and `rd_fx_plain_sabotage`
([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

## The fog inside SCENE's pass

`port/render/rd_fog_early.c` (`rd_fog_early.h`). On a device without the local read the fog
(list 4, `rd_replay.c` `doFog`) reads SCENE's depth through a copy (the copy path,
[The fog path and its self-test](RENDER_POST.md#the-fog-path-and-its-self-test)): the walk
ended SCENE's pass to copy the depth, drew the fog in a pass of SCENE's colour alone, and the
next draw that needs the depth (the rest of list 4, lists 5 and 6) began SCENE's pass again. On
the Pixel 4 XL at 3042 x 1440 those are the breaks `copies` (52.8 MB a picture) and one of the
three `again` of its 10 s cost line: two full-target passes a fogged picture.

**Held.** In a fogged room with shadows SCENE's pass is ended already by the shadow count (it
reads the stencil as a texture: without a read of the tile it cannot be inside the pass), and
on every committed fixture with a fog and a shadow window nothing between the window's resolve
and the fog writes SCENE's depth: the composites and list 4's draws before the fog run under
ZWRITE off. The scan (`rd__fog_early_scan_step`, pure, from the store plan's walk) finds the
last command before the frame's first fog that may write SCENE's depth (a draw or post sprite
on SCENE's depth with ZWRITE on, a clear of its depth, a copy, an exact blend, an upscale point
or a command it does not know) and its list. At the first pass on SCENE's depth begun in a
later list and not after the fog (`rd_replay.c` `beginPass`, with no pass open, the depth
loaded), the depth is copied into the fog's copy texture. A list's end flushes the screen run
and the VU merge, so every draw of the write's list is recorded before that pass. The depth
cannot change between that copy and the fog, so the fog draws in the open pass from it, with
SCENE's depth still bound (not sampled: the copy is another texture), the depth test ALWAYS
and no write (`fog_lut_ps` tests Z itself, as on the local read). Neither the pass before the
fog nor the one after it ends.

**Here.** Where no such pass began (the write in the fog's own list, or no break since it) the
copy is taken at the fog as before, and the fog draws in a pass with SCENE's depth bound, so the
draws after it stay in its pass: one pass fewer where a draw on SCENE's depth follows the fog
before SCENE's pass ends anyway, none where nothing does.

**The probe and the edge read.** The fog's probe (the run's first fogged picture and each new
scene size) and its edge read (every 32nd fogged picture, `rd_fog_path.c`) read back after the
fog and end the pass after it, so in those pictures the pass after the fog is begun again as
before: a held fog saves its own pass alone there, a fog drawn here none. `rd_fog_early_ab`
therefore counts the passes of a second replay of each fixture (`--repeat 2`).

**Exact.** The same depth bytes in the copy, the same fog draw (shader, blend, DrawCB, the
two-pass blend's pair without dual-source blending); only the pass it lies in differs. Not
taken: on the local read (the fog is in the scene pass already), the buffer path, the depth
sampled in place, the MSAA epoch, the exact blend or GS state as shader data, a fog whose
colour and depth are not SCENE's one target. Counted by reason.

**Where.** Every backend and class whose fog reads a copy. On by default in a release
candidate (`ICO_RC_TOOLS`) behind its start-up self-test; in a release where the device table's
`FOG_EARLY` says so, which no row does: off until the owner rules
([DEVICE_TABLE.md](DEVICE_TABLE.md)). Off for a start after a lost one (`ICO_LOSS_ROW`).
`ICO_RD_FOG_EARLY=0|1|sabotage` is the tests' switch ([TESTING.md](TESTING.md)); no setting.

**The self-test** (`rd__fog_early_selftest`, from `rd_fog_selftest`'s first run after the
depth path is chosen; in `rd_replay_tool` where `ICO_RD_FOG_EARLY` is set): a frame of its own
on SCENE at its real size and scale: list 0 an 8 x 8 grid of cells, each with its own colour and
GS Z, the depth written, with a sprite into AA1 between the top four rows and the bottom four
(SCENE's pass begun again with its depth loaded); list 3 a sprite into AA1 (SCENE's pass ends, as the shadow count ends
it); list 4 a sprite over SCENE's top left quarter with the depth bound and not written, then
the fog with a table whose every entry differs; list 5 a sprite over the bottom right quarter.
Replayed with the path off and on, MSAA held off, SCENE read back at a 16 x 16 grid of texels:
the same bytes both ways, the fog held on and drawn as before off. Neither replay takes the
fog's first probe, so both read the fog's table alike (the probe's replay reads the exact entry,
any other replay above 1x reads between entries). Anything else keeps the fog's own pass for the
run. The targets owed their first clear are owed it again afterwards. `ICO_RD_FOG_EARLY=sabotage` takes
the copy at the first pass on SCENE's depth begun with it loaded, before the bottom four rows of
cells: the fog reads the clear's depth there, so it must refuse.

**What it saves (an estimate).** On the Pixel 4 XL's play frame about 107 MB of attachment
loads and stores a fogged picture (SCENE's colour and depth stored and loaded again at the
copy, the fog's own pass's colour), about 10 ms at the log's 0.10 ms a MB; on the Mali-G52 at
688 x 512 about 6 MB in a fogged room. The copy itself is the same 20.9 MB, moved earlier.

Lines:

```
rd: fog early: asked, held until its start-up self-test passes (a release candidate's default): ...
rd: fog early: on (self-test passed: SCENE the same at 256 texels of 3042x1440 both ways, the fog drawn in the open pass from the depth copied at list 4's pass)
rd: fog early: off for the run (self-test failed at texel N of 256 (D differ): RRGGBBAA for RRGGBBAA): the fog's pass as before
rd: fog early: the fog drawn inside SCENE's open pass from the depth copied at an earlier pass's begin (command C, 3042x1440; up to two full-target passes fewer: the fog's own, and the one begun again after it where a draw on SCENE's depth follows; reported once)
rd: fog early: the fog drawn with SCENE's depth bound after its copy (command C, 3042x1440; no pass on SCENE's depth began after its last write: up to one full-target pass fewer, the one begun again after it where a draw on SCENE's depth follows; reported once)
window: fog early: H fogs in SCENE's open pass from the depth copied at an earlier pass's begin, E with the depth bound after its copy, K as before (reasons), of N; at most P full-target passes fewer (M Mpx of WxH not loaded and stored again)
```

The 10 s line is said only where a fog was drawn in the pass or kept for a reason other than
the path being off. `rd_replay_tool --stats`: `stats: fog early on|off (self-test <words>): I of
N fogs in SCENE's pass (H held, E with the depth bound after its copy), K as before[, the last:
<why>]; the run: ...`. The rc bench has a variant each way (`the fog in its own pass (not inside
SCENE's pass)`), exact.

Tests: `rd_fog_early` (CPU), `rd_fog_early_ab` and `rd_fog_early_sabotage`
([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

## The present drawn turned in one pass

`port/render/rd_turn_all.c` (`rd_turn_all.h`). On a turned swapchain (every Android phone held
sideways, [DISPLAY.md](DISPLAY.md)) the present draws its picture upright into a texture of
the window's size and one more full-window pass turns it into the swapchain image: on the Pixel
4 XL at 3040 x 1440, 17.5 MB written and read again a picture. The turn in the present's blit
(`rd_turn_fold.c`, [RENDER_POST.md](RENDER_POST.md)) draws the box blit turned into the image
itself, but only exactly: it refuses a box blit that is not one texel a pixel (every 1x present,
every Enhanced window whose scene is not the window's size) and any present that draws the
port's overlay or the deferred text (the touch controls are drawn in every picture of play on a
phone), so on a phone it never takes the turn away. This takes both refusals away, held to a
measured gate:

- **the box blit scaled**: drawn turned by `blit_vs`'s own turn of its source position (the
  turn fold's mechanism). A linear tap's weight then comes from a position the GPU interpolates
  over other vertices, so a byte may move by one level where it lies within the interpolator's
  rounding of a 1/256 step;
- **the overlay and the deferred text**: each batch's vertices, expanded as before
  (`rd_replay.c` `rd__overlay_draw`), turned in 12.4 by the picture's size (`rd__turn_xy16`:
  the pixel (x, y) to the image's (h - 1 - y, x) for a quarter turn, the turn pass's table), the
  viewport, the scissors and FrameCB the image's. A rotation keeps each triangle's colours and
  texture coordinates; what can move is the interpolator's last bit (one level), and a pixel
  centre exactly on an edge (a 12.4 coordinate at a half pixel). The device's fill rule gives
  such a tie to one side of each framebuffer axis, and a turn reverses one axis (90 and 270
  degrees) or both (180), so unmoved a turned sprite edge's tie goes to the other side: a pixel
  line lost at one edge and one gained at the other, for every overlay sprite on half pixels (the
  self-test's own sprites: 85 of 1440 pixels at 180 degrees, past the gate). The self-test
  therefore first measures the rule (an opaque sprite at half-pixel corners into an 8 x 8
  target: which column and row the ties cover), and the turned overlay's FrameCB moves the
  drawing 1/32 pixel along each image axis whose rule would give a tie the other side, toward
  the side the upright picture gives it (`rd__turn_all_nudge`, `rd__turn_all_frame`). 1/32 is
  below the 12.4 grid's step, so no other edge crosses a pixel centre, and above a sub-pixel
  snap of 5 bits (every device the port knows reports 8; a coarser one fails the self-test).
  Moving the drawing moves where its interpolated texture coordinates are read at each pixel
  centre by the same 1/32 pixel, and a linear tap's weights with it: on lavapipe the test
  overlay's textured sprites then differed by up to 14 levels along their edges (2696 to 4673
  pixels, past the gate, while the self-test's flat sprites passed). So each turned triangle's
  texture coordinates are moved back along its own plane by the nudge (a line's along it,
  `rd__turn_all_shift_attrs`): at every pixel centre they read what the unmoved primitive gave,
  and only the coverage at a tie moves. Vertex colours (8 bits) are not moved: a shaded overlay
  changes by its gradient over 1/32 pixel, under a level below 32 levels a pixel.
  Every sprite edge then covers what the turn pass shows; a slanted edge's tie can still move.

**The gate** (`rd__turn_all_gate`; the A/B test's `tools/png_dirs_diff.py --gate` with the same
numbers from `rd_turn_all.h`): a pixel's difference is its largest channel difference; beyond
1 level a pixel is wide; at most 500 ppm of the picture (or 64 pixels) wide and never a 2 x 2
block of wide pixels; at most 2000 ppm differing at all (or 128 pixels, the self-test's small
pictures).

**Refused** (the turn pass kept, counted by reason): the CRT filter, the effects depth, the box
blit from SCENE, a capture, a shot or the icon hold, the overlay on the CRT filter's grid, an
overlay vertex the turn would put outside 12.4's range, the image's format not the self-test's.
Where the turn fold is on and takes a present exactly, it keeps it.

**The self-test** (`rd__turn_all_selftest`, from `rd_fog_selftest`'s first run beside the turn
fold's; in `rd_replay_tool` where `ICO_RD_TURN_ALL` is set): a 48 x 30 picture, for each quarter
turn and two cases (an 11 x 7 pattern into a 23 x 15 box linear mirrored, into a 17 x 13 box
nearest with a scissor inset), with four overlay sprites at whole, quarter and half pixel corners,
opaque and half alpha, after the fill rule's measure: the blit and sprites upright then the turn
pass, against the blit and sprites drawn turned; each held to the gate. `ICO_RD_TURN_ALL=sabotage`
turns the sprites the wrong way, so it must refuse.

**Where.** On by default in a release candidate (`ICO_RC_TOOLS`) on every device with a turned
swapchain, behind its self-test; in a release where the device table's `TURN_ALL` says so (no
row sets it: off until the owner rules, [DEVICE_TABLE.md](DEVICE_TABLE.md)); off for a start
after a lost one. `ICO_RD_TURN_ALL=0|1|sabotage` is the tests' switch ([TESTING.md](TESTING.md)).

**What it saves (an estimate).** One full-window pass a picture: on the Pixel 4 XL about 35 MB
of traffic, 1 to 1.5 ms; on the Mali-G52's 1612 x 720 window about 1.5 ms of its 3.5 ms present
(PIXPASS's measured present).

Lines: `rd: present: turn all: asked, held until its start-up self-test passes (...)`; `rd:
present: turn all: on (self-test passed: 6 cases, at most N of 1440 pixels differ, the largest by
L, W wide: ...)` or `... off for the run (self-test failed at D degrees: ...)` (or `failed before
its cases: ...`: the rule not measured); once: `rd: present: turn all: the 3040x1440 picture drawn
turned into the image in one pass, the box blit scaled, with the overlay (no turn pass; reported
once)`; each reason once; the 10 s line `window: turn all: F presents drawn turned in one pass (S
with the box blit scaled, O with the overlay), K kept the turn pass (reasons); F full-window
passes fewer (M Mpx of WxH not written and read again)`; `rd_replay_tool --stats`: `stats: turn
all on|off (self-test <words>): F presents turned in one pass, K kept the turn pass[, the last:
<why>]`. The rc bench: `the present with its turn pass (not turned in one pass)`, priced.

Tests: `rd_turn_all` (CPU), `rd_turn_all_ab` and `rd_turn_all_sabotage`
([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

## The motion blur inside SCENE's pass

`port/render/rd_mblur_pass.c` (`rd_mblur_pass.h`). The motion blur (staticBlur.c MotionBlur,
list 7: DISPLAY over SCENE, ALPHA LERP FIX) reads SCENE. Where the pass cannot read its own
colour (no local read: every Adreno, the Mali class) it read SCENE from a swap: SCENE's pass
ended, the sprite drew the whole target in a pass of its own, and list 8 began SCENE again. On
the Pixel 4 XL that is one full-target pass and one end and begin of SCENE a picture (its
"again" break, about 33 MB at 3042 x 1440).

**What it does.** The blend's factor is one constant, FIX / 128, so the fixed-function blender
does it: `fx_frame_ps` writes the source term premultiplied as the GS floors it, (Cs FIX) >> 7
(`FXF_OUT_PREMUL`; and As with FBA), its blend and destination read taken off its flags, and
the pipeline adds Cd (1 - k), k the blend constant FIX / 128 (the key's `RD_NODUAL_CONSTLERP`
bit: ONE / ONE_MINUS_CONSTANT; alpha ONE / ZERO). No dual-source blending and no local read: the
same frame structure on every device. The first form, Cs k + Cd (1 - k) by CONSTANT /
ONE_MINUS_CONSTANT, failed its start-up check on lavapipe by 2 levels: an 8-bit blender holds k
at 8 bits and rounds each product (Cs 250, Cd 5, FIX 36: 71 + 4 = 75 where the GS gives 73);
the shader's source term is an exact level, so only Cd's term is rounded. The intent was that
the sprite draws in SCENE's open pass, which goes on to list 8; it does not on any committed
frame (see "Where it draws" below). With the local read `fx_local_ps` already draws it in the
open pass exactly, and that form keeps it.

**Not exact, held to a gate.** The GS floors ((Cs - Cd) FIX >> 7); the form takes Cs's term at
the GS's floor and the blender rounds Cd's term to the nearest level, so a pixel may be one level
either side of the GS's. Across the table of blender models of the unit test (the constant exact
or at 10, 12 or 16 bits with exact, half or single floats, an 8-bit constant with single floats,
and lavapipe's 8-bit fixed point with each product rounded) every Cs, Cd and FIX from 1 to 64 is
within one level, FIX 0 and 128 exact. An 8-bit constant with half floats reaches 2 levels at
FIX 60 and is left out of the table; a device's own blender is checked by the start-up check at
FIX 36. No other FIX is exact, so `rd_onepass`'s check (a product the blender rounds once) does
not apply.
DISPLAY feeds the next picture's motion blur, so an error goes round: e' <= ceil(e FIX / 128) +
1 through the reduction and the bilinear (averages: an integer shift of their inputs shifts
their outputs by the same), so it stays within ceil(128 / (128 - FIX)): 2 levels for FIX up to
64. FIX above 64 keeps the swap (the bound is 8 at 112, and an 8-bit constant with half-float
arithmetic reaches 2 levels a picture above 64). The committed frames' motion blurs are FIX 24,
32 and 36. The gate: every channel within 1 level in a picture, within 2 in the steady state.

**The self-test** (`rd__mblur_pass_selftest`, from `rd_fog_selftest`; in `rd_replay_tool`
where `ICO_RD_MBLUR_PASS` is set): its own frame at SCENE's size, bright cells into DISPLAY,
dark cells into SCENE, list 7's motion blur at FIX 36, replayed with the swap and with the
blend; SCENE read at 256 texels: the blend must have drawn it and every channel be within the
gate, on SCENE and on the shown picture after a later effect (each texel both ways through the
reduction's tint at 156/128, `RD_MP_SHOWN_TINT`, the largest the A/B's fixtures carry, as the
GS's MODULATE floors it). `ICO_RD_MBLUR_PASS=sabotage` draws Cs not premultiplied (Cs + Cd
(1 - k)), at least 140 levels off on the cells, so it must refuse.

**Its gate does not hold on the shown picture.** The form's error is +1 where the source is
above the destination (a trail is), one-sided, and the effects after it scale it: the glow's
bright pass, the aura, the softening, the reduction's tint (up to 156/128 on these fixtures).
`rd_mblur_pass_ab` measured the presented picture of `fx-cards-189` and `fx-lightning-0300` at
the Pixel 4 XL's setting up to +3 (B always brighter), `fx-title-dark-0300` byte for byte. The
self-test's shown case refuses it for that reason (under every blender model of the unit test
its cells are within a level on SCENE and 2 apart after the tint), so the device table's
`MBLUR_PASS` must not turn it on for any device; the rc bench's priced row still draws it where
SCENE alone held the gate. Its lines: `rd: mblur pass: off for the run (self-test failed on the
shown picture: N of 256 texels beyond 1 level after the tint 156/128, the largest by L, first at
texel T RRGGBB for RRGGBB; SCENE within the gate, the largest by 1): every motion blur keeps its
swap; the form's one-sided level grows through the effects after it, so its gate does not hold
on the shown picture (a release candidate's bench may still price it)`, and the start line says
the gate does not hold on the shown picture.

**Where.** Off by default on every device and build: in a release where the device table's
`MBLUR_PASS` says so (no row sets it, [DEVICE_TABLE.md](DEVICE_TABLE.md)); off for a start after
a lost one. A release candidate (`ICO_RC_TOOLS`) runs its self-test with the path off, so the
bench's priced row "the motion blur by the constant blend in the open pass (not its swap)" can
draw it the other way. Refused (the swap kept, counted by reason): FIX above 64, not the motion
blur's state (LERP FIX, no PABE, DATE or alpha test), the exact blend, GS state as shader data,
the MSAA epoch, no `fx_frame_ps`. `ICO_RD_MBLUR_PASS=0|1|sabotage|bench` is the tests' switch
([TESTING.md](TESTING.md)). The 10 s line: `window: mblur pass: N motion blurs drawn inside
by the constant blend in place of the swap, K kept the swap (reasons) (WxH)`, which claims no
passes (below); `--stats`: `stats: mblur pass on (self-test
...): 1 of 1 motion blurs in SCENE's open pass by the constant blend; the run: ...`. A rc bench
row prices it the other way.

**With the softening in the reduction.** That fold reads SCENE after list 10 and writes DISPLAY
in the end pass; this draws list 7 inside SCENE's pass from the DISPLAY the last picture left.
In one picture: SCENE's pass (lists 3 to 8, this sprite among them), then the end pass
(softening and reduction into DISPLAY), whose DISPLAY the next picture's sprite reads.

**What the phone measured.** On the Pixel 4 XL (Adreno 640, no local read) the rc bench's row
the other way, the swap in place of this form, took a kept frame from 127.6 to 84.5 ms: this form
was 42.8 ms slower a picture there. Its draw did not land in an open pass: the log's classes give
the motion blur 1.0 passes of its own with SCENE's colour loaded and stored (16.7 MB each way),
48.2 ms, where the swap's pass (not loaded) measured 22 to 30 ms.

**Where it draws.** The key has no depth (Z ALWAYS, no write: `rd__blur_key` binds none), and
SCENE's open pass at list 7 binds SCENE's depth (the draws of lists 4 to 6 test it), so
`bindDrawEx` (the pass's depth must be the draw's) ends that pass and the sprite begins one of
SCENE's colour alone, as the swap did, and list 8 begins SCENE again with its depth: the same
passes. `rd_mblur_pass_ab` measured it on lavapipe at the Pixel 4 XL's setting: 44, 46 and 53
passes both ways on its three fixtures. Only an open pass on SCENE without its depth would take
the sprite, which no committed frame has at list 7, so the form saves no pass; the 10 s line and
the once line say so and claim none. (A source not in its sampled state would end the open pass
too, `endPassFor`.)

## The aura at the shadow break

`port/render/rd_aura_move.c` (`rd_aura_move.h`). The aura (staticBlur.c auraInspireBefore and
auraInspireAfter, list 8) draws the AURA_WORK fill under SCENE's Z test (AURA_WORK bound with
SCENE's depth), AURA_WORK into WORK0, WORK0 into FEED128 over the last picture's FEED128, then
the paste of FEED128 over SCENE (LERP As: `((Cs - Cd) As >> 7) + Cd`, As each FEED128 texel's
alpha) and SCENE into FEED128 for the next picture. Where the pass cannot read its own colour
SCENE's pass ends at the first of the small passes and begins again for the paste: one end and
begin of SCENE a picture with an aura (about 32.5 MB at 3042 x 1440).

**The move.** Before the walk the plan (`rd__aura_move_plan`, `rd__aura_move_scan`) reads the
frame with its state: the last break of SCENE's pass before list 8, a shadow resolve or a `TARGET`
binding SCENE again after a draw on another target (SCENE's pass ended there for the small
passes); from there to list 8 no draw writing SCENE's depth and nothing naming AURA_WORK, WORK0,
FEED128 or AURA_TAP (a target bound, a texture, a clear, a copy); list 8's commands up to its first `TARGET`
on SCENE only the aura's sprites on those targets (SCENE's depth or none, no DATE: an aura
object's VU meshes refuse); the paste after it LERP As with no PABE, FBA, DATE or alpha test. The
plan records the state block the walk will have at list 8's start. The walk then replays those
commands right after the resolve (the shadow break: SCENE's pass ended there anyway, its depth
and stencil stored) through its own command step (`rd_replay.c` `replayCmd`, `auraMoveRun`)
with that state, at their own ordinals (their lazy clears and store plans as in place), and
restores its state, its effect and its fold list after; at list 8 it applies those commands'
state and draws nothing of them (`auraMovedState`). The same commands on the same inputs: the
same bytes in AURA_WORK, WORK0 and FEED128. A fold reading past the range takes those commands
too, and the paste then draws as before (logged).

**The glow's break.** The glow (list 7: WORK2 from SCENE, WORK0 and WORK1 twelve times, WORK3,
cleanUpFB's alpha of 128 into all of WORK0, then SCENE again for its paste) uses WORK0 after the
shadow resolve, and the aura reads it: 8:39 blends AURA_WORK over WORK0's rows 0 to 111 (`Cs As +
Cd` with RGBAQ's RGB 0: WORK0's RGB kept, its alpha the sprite's) and 8:47 reads all 128 rows into
FEED128, so FEED128's rows 112 to 127 take the alpha the glow's last sprite left. Drawn at the
shadow break, before the glow, they would take the last picture's: the reason the glow frames
were refused. The range now runs at the last break instead, which in those frames is the glow's
own (the `TARGET` on SCENE after its last small pass, 7:314 in `fx-adreno`): after the glow, as
in place, so WORK0 holds what the glow left, FEED128 and AURA_WORK hold the last picture's, and
SCENE's depth is list 8's (no depth write after it). The same bytes; the glow's paste and list 8's
paste were meant to draw in the one SCENE pass begun after the glow's passes (they do not: the
paste begins its own, below). On the committed fixtures 44
of the 50 frames with an aura qualify (build-host evidence `auramove2_scan.py`; the 6 left draw an
aura object's meshes in the range), every Adreno play frame among them. Lines: once a kind `rd:
aura move: the aura's small passes drawn at the break of SCENE's pass by small passes (SCENE bound
again after them: the glow's) (after list 7 command 314; reported once for each kind)` (or `at the
shadow break`), and `--stats`' clause `; the range after list L command I (small passes|the
resolve)`.

**The paste.** The paste draws without reading SCENE (meant to draw in SCENE's open pass; on
every committed frame it begins its own pass, as with its break: FEED128, the range's last
target, is still an attachment at the paste, so `fxDraw` ends the open pass to make it readable,
and above 1x the crack fill's own pass comes before the paste; `rd_aura_move_ab` measured 53, 48,
50 and 50 passes both ways on lavapipe, the Pixel 4 XL's bench 20 both ways, so the move
saves no pass and its lines claim none):
`fx_frame_ps` with `RD_FXF_AS_FACTOR` writes the source term premultiplied as the GS floors it,
`(Cs a') >> 7` with `a' = min(As, 128)`, and the factor `a = a' / 128` as its alpha, and the
pipeline (`rd_onepass.h`'s one-pass key, `RD_NODUAL_ONEPASS`, with `RD_NODUAL_CONSTLERP`) adds
`Cd (1 - a)` (ONE / ONE_MINUS_SRC_ALPHA) and stores alpha as `a` times the blend constant's alpha
128/255 (`rd__op_bind`): `As / 255`, the GS's stored As. (The first form, `Cs a + Cd (1 - a)` by
SRC_ALPHA / ONE_MINUS_SRC_ALPHA, failed its start-up check on lavapipe by 2 levels, as the motion
blur's did.) One draw, no dual-source
blending, no local read. The destination alpha is written: SCENE into FEED128 copies it, and
FEED128's alpha is the next picture's factor in the rows the feedback sprite leaves.

**The gate.** Not exact: the GS floors `(Cs - Cd) As >> 7`, the form rounds Cd's term alone, so
one level either side at most (0 and 128 exact; `rd_aura_move_test` over every Cs, Cd and As
and the blender models, lavapipe's 8-bit fixed point among them). SCENE feeds FEED128, whose
texel the next paste takes through MODULATE by its RGBAQ (the game's 64: half the texel), so an
error goes round at a gain of at most a half: after 12 pictures within 2 levels for every As up
to 128 on the CPU loop (with RGBAQ 128 it would reach 7 for As 97 to 127, so a paste whose
RGBAQ's RGB is above 64 keeps its break); the A/B holds the fixtures' twelfth picture to
`RD_AM_DRIFT_LEVELS` (4). An As above 128 (a factor above one) is drawn at one. [DIVERGENCES.md](DIVERGENCES.md) VD-38.

**The self-test** (`rd__aura_move_selftest`, from `rd_fog_selftest`; in `rd_replay_tool` where
`ICO_RD_AURA_MOVE` is set): a frame of its own (cells of alpha 0 to 128 into DISPLAY, dark cells
into SCENE, an aura paste of DISPLAY over SCENE) replayed off and on, SCENE read at 256 texels:
on must draw the paste by the form, off must not, every channel within 1 level.
`ICO_RD_AURA_MOVE=sabotage` draws without the factor output (Cs whole, not premultiplied): it
must refuse.

**Switch.** Off by default on every device and build: a release reads the device table's
`AURA_MOVE`, which no row sets; off for a start after a lost one. A release candidate
(`RD_AURA_MOVE_BENCH`, `ICO_RC_TOOLS`) runs its self-test with the path off, so the bench's priced
row "the aura at the shadow break and its paste in the open pass (not with its break)" can draw it
the other way. Lines: `rd: aura move: off (its self-test still run for the bench's priced row)
(the build's default: it priced slower than its break on the Adreno 640): ...`, `rd: aura move:
off by default, the bench's priced row may draw it (self-test passed: N of 256 texels of WxH
differ, the largest by 1 level; As 0 to 128, the gate 1)` (`on (self-test ...` where asked), once `rd: aura move: the aura's small passes drawn at the shadow break and its paste by
the one-pass blend (WxH; the paste begins its own pass on SCENE, FEED128 made readable there: the
passes are its break's; reported once)`, the 10 s line `window: aura move: N auras with the small
passes at the shadow break and the paste by the one-pass blend, K kept the break (reasons)
(WxH)`, `--stats` `stats: aura move on (self-test ...): 1 of 1 auras moved to the shadow break;
the run: ...`, the rc bench's row (priced). Tests: `rd_aura_move`, `rd_aura_move_ab`,
`rd_aura_move_sabotage` ([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

**What the phone measured.** On the Pixel 4 XL (Adreno 640, no local read) the rc bench's row the
other way, the aura with its break, took a kept frame from 115.8 to 76.1 ms: this form was 40.3 ms
slower a picture there, about what the motion blur's constant blend in the open pass cost (above).
With the aura moved, the motion blur's constant blend added 0.7 ms more: the two do not add. On
the committed fixtures 44 of the 50 frames with an aura qualify (the glow's break above); the
frames with an aura object's meshes in the range keep the break.

## The softening in the reduction

On by default in a release candidate's build and off in a release (`RD_SOFT_FOLD_DEFAULT`,
`port/render/rd_soft_fold.h`: the owner checks its pictures on his phone first), on every device
and backend where its start-up check passes, off after a lost start (`ICO_LOSS_ROW`).
`ICO_RD_SOFT_FOLD=0|1|sabotage` is the tests' switch ([TESTING.md](TESTING.md)), no config key.
Not byte for byte: [DIVERGENCES.md](DIVERGENCES.md) VD-37 holds its gate.

**What it saves.** The screen softening (`gsb_antiAlias`, `rd_post.c` `postAaComposite`) ends
list 10 with AA1 and then AA0 composited over the whole of SCENE, each a LERP FIX sprite: a pass of
its own on SCENE, SCENE loaded and stored, two whole-target draws. On the Pixel 4 XL's Enhanced
window (SCENE 3042 x 1440) that is 8.76 Mpx of fragments and 35 MB of traffic a picture, the
largest part of the softening's cost in its log. Where the reduction reads SCENE texel for texel
(above 1x at a scale that is not whole, full height: [The present from
SCENE](RENDER_POST.md#the-present-from-scene-off-by-default-until-measured)'s map, `rd__present_scene_axis`),
DISPLAY(x, y) is g(soften(SCENE(x + dx, y + dy))), and one pass computes it: `soft_fold_ps`
(`port/shaders/blit.hlsl`) loads SCENE's texel, samples each composite's AA texel where its sprite
puts that texel (the sprite's line as `rd_replay.c` draws it: `snapAxis`'s corners, its sample
shift, FrameCB's half texel: `rd__soft_fold_axis`), applies the composite's texture function and
lerp in the blender's arithmetic (the factor FIX / 128 held as an 8-bit level F, then Cs F + Cd
(1 - F) to the nearest level, `soft_fold_blend_ch`; the alpha the source's), then the reduction's own steps (the fades fold's, at SCENE's rows, and the tint). The
composites are not drawn (`rd__soft_fold_skip`, through `rd__fades_fold_skip`, so every scan and
the walk read them as the fades fold's sprites), and the reduction's hardware sprite is drawn by
`soft_fold_ps` instead, in DISPLAY's pass under its own scissor. No blend at all: one pass on every
device, dual-source blending or not. Group 2 of the module holds three textures and one sampler
(t1 SCENE, s1, t2 and t3 the AA targets: `g_rd.layoutTex3`, made by `rd__gpu_init` on every
backend, [RHI.md](RHI.md)'s group 2 of t1..t4 and s1..s4; a backend that refuses it leaves the
fold off).

**Where it applies** (`rd__soft_fold_plan`, the frame read before the walk, after the fades fold's
plan): one or two composites in list 10 (a full-frame sprite of UVs from AA0 or AA1 at the PS2's
size, LERP FIX at most 0x80, PABE 0, nothing masked or tested, no Z write, bilinear, every SCENE
texel covered); nothing between them and the reduction touches SCENE or an AA target but the fades
fold's sprites (the menus' sprites, a copy or a clear keep the pass); the reduction's textured
sprite of the form [The present from SCENE](RENDER_POST.md#the-present-from-scene-off-by-default-until-measured)
reads (any flat tint) and its map; nothing after it in the frame touches SCENE. Kept, each with its
reason counted: MSAA, the exact blend, GS state as shader data, a temporal upscaler (the display
layer), the present from SCENE, the paused scene's hold (its take and its held replays), the open
border's repeated columns at the exact width, a pass window, Original and 1x (the reduction's GS
sprite model), a whole scale (2x: the reduction's sample between two texels).

**SCENE's readers.** SCENE holds the picture without the softening after a folded frame. The
reduction and the fades fold's sprites are folded; list 11's other draws, list 12's after the
reduction, the present from SCENE, the hold and the border's strips refuse the fold. A later replay
that reads SCENE before clearing it (a keep frame's lists 11-12) gets SCENE's softening drawn first
in its list (`rd__soft_fold_begin`: SCENE copied, `soft_fold_ps` from the copy back into SCENE
with no offset and the identity for g); one that clears SCENE first drops it. A read outside a
replay (`rd_readback.c` `rd__read_target`: the F12 dump, a save state's picture, the tools' PNGs)
gets the same in a frame of its own. The motion blur and the keep sprite read DISPLAY, which holds
the folded picture.

**The motion blur in the same pass: not built.** The motion blur (list 7) mixes DISPLAY's
history into SCENE, and the aura (list 8) and the softening's own downsample (list 10) read that
SCENE before the reduction: every play frame with the softening or the aura needs SCENE as the GS
has it after the motion blur, so the mix cannot move into the reduction there, whatever the swap
(`rd_mblur_spec.c`) arranges for reading DISPLAY as history and target.

**The gate.** The fixed-function blender holds the factor FIX / 128 at the attachment's 8 bits
(FIX 64 is 128 / 255, not a half) and rounds Cs F + Cd (1 - F) in its own precision; `soft_fold_ps`
takes the same 8-bit factor and one rounding of the sum. The first form took the exact quotient
FIX / 128: on the Pixel 4 XL and the owner's Pixel the check failed in the owner's Pixel's case
(the largest by 3; 638379 and 667177 of 6935760 channels apart, mean +0.0495 and +0.0550 level),
and a model of the blender with the 8-bit factor gives 607373 apart and +0.0504 on the check's own
sources, the exact quotient's 0 and 0.0000 (a CPU model, not a device). What stays: a blender that
rounds each product (lavapipe) or works at more bits, and the composite's AA texel sampled at the
map's coordinate where the sprite took the rasterizer's interpolation of the same line. The start-up check (`rd__soft_fold_selftest`) draws the composites and
the reduction through the screen planner's own passes and the fold through `soft_fold_ps` from the
same random sources at the Pixel 4 XL's and the owner's Pixel's play scales (3.728 x 3.214 and
2.790 x 2.411 at half their SCENE sizes), every case run, two bands each (the
identity; a tint under 0x80 with two fold steps, one on bars), and holds DISPLAY to at most 2 levels a channel
(`RD_SOFT_FOLD_GATE_LEVELS`) with a mean signed difference of at most half a level
(`RD_SOFT_FOLD_GATE_BIAS256`); otherwise the softening keeps its pass for the run. DISPLAY is the
reduction's tint scales the softened texel's difference on DISPLAY: up to 156 / 128 in the
fixtures, 3 levels (`RD_SOFT_FOLD_TINT_LEVELS`, the A/B's bound). DISPLAY is the motion blur's
history: an error e a picture decays by the history's weight h (FIX / 128) at each later picture,
so the picture's distance stays under (3 + 1) / (1 - h), 6 levels at the fixtures' FIX 36
(`RD_SOFT_FOLD_DRIFT_LEVELS`, measured by `rd_soft_fold_drift` over twelve replays).

```
rd: soft fold: the screen softening applied in the reduction (soft_fold_ps; its own pass on SCENE not drawn): on (a release candidate's default; start-up check passed: N of M channels apart, the largest by L levels, the mean +m level at 3.728x3.214 and 2.790x2.411, two composites and two bands each)
rd: soft fold: start-up check: the composites and the reduction against soft_fold_ps with dual-source blending: N of M channels apart, the largest by L (the gate 2), the mean +m level (the gate 0.50); case p4xl at 3.728x3.214: N of M apart, the mean +m, the largest by L at texel (X, Y) G: the two passes V, the fold W; case pixel at 2.790x2.411: ...
rd: soft fold: start-up check failed in case <case>: N of M channels apart, the largest by L (the gate 2), the mean +m level (the gate 0.50): the softening keeps its pass; case p4xl at 3.728x3.214: ...; case pixel at 2.790x2.411: ...
rd: soft fold: the softening applied in the reduction, frame F (2 composites, FIX 39 then 38; DISPLAY reads SCENE 3042x1440 at a whole offset (1, 0); the composites' pass on SCENE not drawn; reported once)
rd: soft fold: a picture's softening drawn in its own pass on SCENE: <why> (frame F; reported once for this reason)
rd: soft fold: SCENE's softening drawn on demand (<why>; frame F's; the first 8, then every 100th: N so far)
window: soft fold: N pictures with the softening applied in the reduction of M with it, K drawn in its own pass (<n why>, ...); S owed softenings of SCENE drawn
```

the last every 10 s where a picture had the softening; `rd_replay_tool --stats` `stats: soft fold
on|off (start-up check ...): N softenings applied in the reduction of M; the run: ...`; the rc
bench's row `the softening applied in the reduction (priced: within two levels)` (or the other way
where it is on). Tests: `rd_soft_fold` (the map, the lerp, the gate, the plan on recorded frames),
`rd_soft_fold_ab`, `rd_soft_fold_sabotage`, `rd_soft_fold_drift`, `rd_soft_fold_gl`
([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

## The crack fill's early test by gathers

`port/render/rd_crack_fill.c` (CRACKGATHER; `port/shaders/blit.hlsl` `crack_at`). At a reach of
at most 2 on both axes the fill's early leave (`g_mode.x` bit 2) reads the texel and its four
neighbours; with bit 3 (GATHER) the four neighbours come from two gathers of SCENE's depth (the
2x2 quads whose corners are the texel's top left and bottom right), away from the target's edges,
where the sampler's clamp is not `crack_depth`'s 0 outside. A gather returns the texels' own
values, so the verdict is the same. **On by default** (`RD_CRACK_GATHER_DEFAULT` 1) wherever the
self-test below passed: the Pixel 4 XL's bench priced the gathers at -0.46 to -0.91 ms a picture on
four play frames, its picture check 0 differing on every frame whose baseline reproduced itself.
The rc bench's exact row `the crack fill's early test by its loads (not gathers)` prices it the
other way. `ICO_RD_CRACK_GATHER=0|1` is the tests' switch.

The fill shader's own start-up self-test (`tapSelftest`, from `rd__crack_swap_selftest`): a 96 x 64
depth of three kinds of texel (a near surface in blocks, a farther one with its own small slope,
depth 0), a random colour snapshot, and the fill with COPY at the reaches 1x1, 2x2, 3x2 and 3x3,
drawn by its full path, with the early leave, and at a reach of at most 2 with the gathers too,
compared byte for byte. The depth is an RGBA16F texture read through the fill's `Texture2D<float>`
(fp16-exact values), so the self-test holds the shader's arithmetic; a gather of a real depth
format is held by the bench's picture check. A failed early leave is off for the run (the full
path draws every fill); failed gathers stay off. Lines: `rd: crack fill: early leave: self-test
passed (96x64 texels at reaches 1x1, 2x2, 3x2 and 3x3 the same bytes as the full path); the
gathers: passed (reaches 1x1 and 2x2), on (the same bytes; the rc bench prices them off)`, or `... failed
at texel N (x, y, reach block B): the early leave off for the run ...`; the crack fill's 10 s line
`; N with the early leave (...), G of them by two gathers`; `--stats`: `early leave on|off: T draws
(self-test S); gathers on|off (self-test S): G draws`. Tested by `rd_crack_work_ab` (arm 1 with the
gathers on: every target the same bytes, at least one fill by them over the list).

`rd_replay_tool --stats`: `stats: reduce spec on|off (self-test <words>): R reductions by
fx_reduce_ps of S; the run: ...`. Tests: `rd_reduce_spec`, `rd_reduce_spec_ab`,
`rd_reduce_spec_sabotage` ([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

## The constant fold by its own entry

On by default (`RD_CONST_SPEC_DEFAULT` 1 in `port/render/rd_const_spec.h`) on every class and
backend whose shader table holds `fx_const_ps` and whose start-up self-test passes; the same bytes.

The constant fold (`port/render/rd_fx_plan.c` `fxConstantDraw`, `fxAuraSplit`, `fxAuraSplitSnap`)
draws an untextured staticBlur sprite without its blend and destination read: the aura's paste
over the rows of SCENE proven to read only alpha 0 ([The aura's paste as its constant
part](RENDER_POST.md#the-auras-paste-as-its-constant-part)) and cleanUpFB's two sprites after the
fog, each the colour mask A alone over the whole target. On the Mali-G52 of the reporter's first
room the aura's split takes every row of SCENE, so that one sprite is 0.35 Mpx a picture at 1x half
height, every picture. It draws through `fx_sprite_ps`, whose module holds every staticBlur
sprite's path (the above-1x kernel's loops, the GS bilinear, TEXA, the fades fold, the destination
read, DATE, the integer blend, the alpha test); of that code such a sprite runs the coverage test
and RGBAQ with FBA's bit.

`fx_const_ps` is the same source built with `ICO_FX_CONST` (`port/shaders/fx_sprite.hlsl`):

| word | in `fx_const_ps` |
| --- | --- |
| flags: TEXTURED, ABE, DST, DATE | clear (the texture's, the blend's, the destination's and DATE's code not in the module) |
| flags: FBA | read from `g_mode.x` |
| every other flag (TFX, TCC, LINEAR, the clamps, PABE, DATM, ABOVE1X, FOLD, the frame-size forms) | not read: `fx_sprite_ps` reads them only inside the paths above |
| the alpha test | off (the CPU also takes ATE with ATST ALWAYS, which passes every alpha) |
| the colour, the rect, the target's scale, origin and Full pixel crop | run-time values, as in `fx_sprite_ps` |

**Exact.** `port/render/rd_const_spec.c` draws a sprite through `fx_const_ps` only when its DrawCB
holds the constants' values and its key is `fx_sprite_ps`'s of the colour mask A alone (RGBA8, no
destination read, single-sampled; any depth state): `rd__const_spec_why`, pure, with a reason for
each refusal. The start-up set holds the twins of `rd__fx_enumerate`'s seven alpha-alone keys (Z
ALWAYS, GEQUAL or GREATER with the Z write on or off, and the Z ALWAYS key with the open pass's
depth attached and unused); a draw by another key of the form has its twin made at its first use,
as its `fx_sprite_ps` pipeline is. A start-up self-test (`rd__const_spec_selftest`, beside
the reduction's) draws the alpha alone both ways over a random destination and compares every
byte: at SCENE's own size and GS frame (where made), a 1x frame, the half-line offset, a 2x target
and the Pixel's 2.812 x 2.411 scale, each in five bands of rows with five DrawCB forms (the aura's
alpha 0; FBA; every unread flag and word set; a rect that leaves texels out on every side by
fractions of a pixel; ATE with ATST ALWAYS). Any difference keeps `fx_sprite_ps` for the run. Off
for a start after a lost one (the loss ladder's `ICO_LOSS_ROW`, said in its state line).

What it removes, in counts: nothing the GPU is handed changes but the module of those draws (the
same passes, pipelines of the same state, the same bytes). What that saves is not measured: the rc
bench's row `the alpha alone by fx_sprite_ps (not its own entry)` prices it.

**Switch and lines.** The tests' `ICO_RD_CONST_SPEC=0` (off), `1` (on whatever the build's
default; the module and the self-test still decide) and `sabotage` (the self-test's own
`fx_const_ps` draw given another alpha in its first band, a byte the colour mask writes and the
readback holds, so it must refuse). No setting. Lines:

```
rd: const: the constant fold's alpha alone by its own entry (fx_const_ps, fx_sprite_ps's coverage test and colour alone): on (the build's default; self-test passed: 517104 texels the same at 688x512, SCENE's own size, and at 1x, the half-line, a 2x target and 2.812x2.411)
rd: const: the constant fold's alpha alone by its own entry (fx_const_ps; self-test: 517104 texels the same at 688x512 and four more cases, five DrawCB forms each): the same bytes
rd: const: self-test failed at texel N (x, y) of case 1x (96x56): RRGGBBAA for RRGGBBAA: fx_sprite_ps draws the constant fold
rd: const: a constant fold's alpha alone drawn by fx_const_ps, frame F (flags 0x70, alpha 0; reported once)
rd: const: a constant fold's alpha alone kept fx_sprite_ps: <why> (frame F, flags 0x..., alpha test word 0x...; reported once for this reason)
window: const: T alpha-alone sprites by fx_const_ps of S, K kept on fx_sprite_ps (counts by why)
```

`rd_replay_tool --stats`: `stats: const spec on|off (self-test <words>): T alpha-alone sprites by
fx_const_ps of S; the run: ...`. Tests: `rd_const_spec`, `rd_const_spec_ab`,
`rd_const_spec_sabotage` ([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

## The composites' alpha passes not drawn

On by default (`RD_ALPHA_DROP_DEFAULT` 1 in `port/render/rd_alpha_drop.h`) on every device without
dual-source blending, every backend and scale; the same bytes in every target.

Without dual-source blending each shadow composite of list 3 is two passes (`rd__expand_no_dual`):
the colour pass (mask RGB) and the alpha pass (mask A), each over the composite's box. In the
reporter's first room the box is the whole picture, so the three composites' six draws are 2.11 Mpx
of pass 6 at 1x. The alpha pass stores As in SCENE's alpha. Where a later command of the same
replay writes SCENE's alpha at every texel whatever it held, and nothing between reads it, that
stored alpha is never read, and `port/render/rd_alpha_drop.c` draws the pair as its colour pass
alone: three draws and 1.06 Mpx fewer a picture there.

**The proof**, per replay, in the store plan's scan (`port/render/rd_store_plan.c`, after the shadow
box's, whose roles name the composites), over every command after each composite with the state the
walk will have:

| command (on SCENE unless said) | effect |
| --- | --- |
| a post sprite (not the fog) with the colour mask's A, FBMSK's alpha bits 0, no DATE, no alpha test that keeps the destination (off, ALWAYS or AFAIL FB_ONLY), no failing Z test, the scissor whole and its rect over every GS pixel from either half-line origin | the overwrite: the composites before it are proven (the aura's paste of list 8, as the alpha alone or whole; cleanUpFB's first sprite) |
| a draw or post sprite with DATE | reads the top bit alone: harmless where the composite has DATE with DATM 0, no FBA and As at most 127 (its fragments are drawn where the bit is 0 and its As keeps it 0, so the bit is the same either way); else refused |
| a blend that reads Ad (`RD_BLEND_*_AD`) | reader: refused |
| SCENE as a texture of any command or a post sprite's source (the feedback read, the reduction, the glow's mask) | reader: refused |
| the fog | refused (its draw paths and its crack fill are not modelled here) |
| a shadow resolve into SCENE, the upscaler's point, an action of another type | refused |
| the replay's end, a pass window (targets read mid-frame) | refused |

The one-pass blend (`rd_onepass_comp.c`) runs first: a composite it takes has no alpha pass left,
counted as "already in one pass". With dual-source blending a composite is one draw and nothing is
dropped. Off for a start after a lost one (the loss ladder's `ICO_LOSS_ROW`). No start-up
self-test: the change only leaves a draw out, and what it relies on is the CPU's proof over the
replay's commands, the same on every device; a device self-test cannot see that proof, the host
A/B holds it.

**Switch and lines.** The tests' `ICO_RD_ALPHA_DROP=0` (every alpha pass drawn), `1`, `sabotage`
(the alpha passes the proof refused not drawn: some target must differ). No setting. The rc bench's
exact row `the shadow composites' alpha passes all drawn`. Lines:

```
rd: alpha drop: a shadow composite's alpha pass not drawn, frame F (command N: SCENE's alpha written again before any read; reported once)
window: alpha drop: 750 shadow composites' alpha passes not drawn of 750 (0 already in one pass; drawn: none)
stats: alpha drop on: 3 of 3 composites' alpha passes not drawn (0 already in one pass); the run: 3 of 3 (0 already in one pass; drawn: none)
```

Tests: `rd_alpha_drop`, `rd_alpha_drop_ab`, `rd_alpha_drop_sabotage`
([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

## The fog in one pass

For a tile-based GPU without the local read (the Adreno 640 of the Pixel 4 XL: its driver has no
`VK_KHR_dynamic_rendering_local_read`; every tile-based phone whose driver lacks it). The fog of
SCENE cost three passes over the whole picture there: the depth copied into a texture of its own
(`port/render/rd_core.c` `rd__depth_copy_take`, the copy path the tile-based order took first),
the fog in a pass of SCENE's colour alone, and above 1x the crack fill in a pass of its own after
lists 4-6 ([Crack filling above 1x](RENDER_POST.md#crack-filling-above-1x)). Two parts take two of
them away (`port/render/rd_fog_one.h` says what and why).

**1. The depth read in place first.** The tile-based order without the local read is inplace,
copy, buffer (`port/render/rd_fog_path.c` `platformOrder`), not copy, inplace, buffer: the fog
samples SCENE's depth where it is (`RHI_STATE_DEPTH_READ` in a pass that binds no depth: Vulkan's
`DEPTH_STENCIL_READ_ONLY_OPTIMAL`, Direct3D 11's shader resource view of a depth no view binds,
OpenGL's depth texture no framebuffer holds), so no copy is made. The same bytes: a copy holds the
depth's bits, and the fog's start-up self-test still takes the first path that passes, so a device
whose in-place read fails keeps the copy. The stencil stays loaded and stored with the depth on a
tile-based GPU reading in place (`port/render/rd_stencil_selftest.c`): the Adreno 710 that read
the depth as far in place did so with the stencil cut, and the crack fill's own in-place read has
run with the stencil kept on these GPUs all along. The tests' `ICO_RD_FOG_TILER=0` and a start
after a lost one (`ICO_LOSS_ROW`) keep the copy first. On by default, every build.

**2. The crack fill in the fog's own pass.** Where the fog of SCENE reads SCENE's own depth in
place or through its copy (not by the local read, in the MSAA epoch or through the buffer path)
and arms the crack fill (Enhanced, above 1x), `port/render/rd_replay.c` `doFog` asks
`rd__fog_fill_take`: SCENE's colour is swapped with its snapshot texture at the fog (the scene pass
has ended there on this path anyway), the fog's own pass begins without a load, the fill is its
first draw (`crack_fill_ps` over every texel from the picture before the fog,
`port/render/rd_crack_fill.c` `rd__crack_fill_at_fog`) and the fog its second, through
`fog_crack_ps` (`port/shaders/fog_lut.hlsl` with `FOG_CRACK`): `fog_lut_ps`'s arithmetic where the
fill copied the texel, and at a texel the fill gave its nearer end's colour (the same test on the
same depth, `port/shaders/crack_test.hlsli`, so the same texels) the end's depth texel and dither
cell, so the crack is drawn what the end is drawn. The fill then has no pass of its own after
lists 4-6, and the fog's pass loads nothing. Without dual-source blending the fog's two passes both
draw `fog_crack_ps_nodual`; nothing here needs dual-source blending.

Not byte for byte: the crack takes its end's colour before lists 4-6 rather than after them, and
is found on the depth before lists 4-6 write theirs. A texel that is no crack is the same bytes (the
same arithmetic over the same colour), and so is a crack whose end lists 4-6 leave alone. Held to:

- a start-up self-test on the device (`rd__fog_fill_selftest`, after the fog's own self-test and
  again at each new SCENE size): a frame of its own on SCENE at its real size and scale, seventeen
  columns of cells drawn as triangles apart by sixteen slits 2/16 GS pixel wide, each placed around
  a texel centre (`rd__fog_fill_slit`: texel i's centre is GS (i + ox) / sx, FrameCB's half texel
  putting GS integers on texel centres, Full pixel's ox left-out texels included; cracks of depth 0
  between drawn texels at any scale above 1x, checked by `rd_fog_one` at the phones' start and play
  scales and every sixteenth up to 16 with crops; sprites would not
  do: a sprite on a scaled target has its corners snapped to whole GS pixels, which closes such a
  slit), the fog after them and nothing between the fog and
  the fill, replayed with the fill where it is due, with the fill in the fog's pass and without any
  fill: a band of SCENE across every slit must be the same bytes in the first two, and differ in the
  third (cracks were there). A second case, the play frame's situation: the same frame with list 5
  drawing a blended rectangle (LERP As, As one half) that writes the depth in front of the cells
  over the right half of the band's slits, replayed with the fill where it is due and in the fog's
  pass: the band must be the same bytes. The form fails it on every device (below), so the self-test
  refuses it ("failed with a draw after the fog"); Where the fog reads SCENE's depth by the local read inside SCENE's
  pass, or through the buffer path, the fill does not apply (it saves a pass only where the fog
  has a pass of its own): the self-test says "not applicable" and every fog is counted under the
  depth path's reason, not the self-test's (`rd__fog_fill_gate` takes the path before the test).
  Anything else keeps the fill's own pass for the run, said;
- a measured gate per fixture (`rd_fog_one_ab`, `port/render/rd_fog_one.h`
  `RD_FOG_FILL_GATE_*`, `tools/png_dirs_diff.py --gate`): at most 2 levels a pixel but for wide
  pixels at most 500 a million (or 16) of a work target and 2,189 of a shown one (500 a million of
  3040 x 1440), none in a 2 x 2 block, at most 500 a million differing at all.

**Why it is off: the host A/B is outside its gate.** On `fx-phone-4657` (`rd_fog_one_ab`, the
Pixel 4 XL's setting) the fill in the fog's pass differs from its own pass on 14 SCENE pixels, the
largest by 118 levels, two of them a 2 x 2 block, while the self-test's first case passed. The
cause, from the code and the A/B's PNGs: a crack the fill coloured in the fog's pass is still a
crack to the depth test of lists 4-6 (the fill writes no depth), so a later draw that blends over
it blends over the end's colour; the fill drawn after lists 4-6 finds no crack where that draw
wrote the depth, and leaves its blend over the crack's own fogged colour. At (1010, 630) the fill
in its own pass keeps a draw's dark 899194 over the crack, the fill in the fog's pass white; the
difference is the contrast between the end and what lay in the crack, not a level. The 2 x 2
block: at the Pixel 4 XL's play scale (3.73) the fill's reach is 2 texels
(`rd__crack_fill_reach`, ceil(scale / 2)), so cracks of 2 texels on both axes are the fill's own
case, where the gate assumed a crack under a texel wide. The self-test's first frame had nothing
after the fog, so it could not show this; its second case is built from this situation. Which of
the frame's draws after the fog wrote those depths is not read here (the decisive run: the dump's
lists 4-6 replayed with `--pass-dump` after each list).

Off by default in every build (`RD_FOG_FILL_DEFAULT` 0). A release candidate (`RD_FOG_FILL_BENCH`
follows `ICO_RC_TOOLS`) still runs the self-test and makes `fog_crack_ps`'s pipelines, and where the
first case passed the rc bench's priced row `the crack fill first in the fog's own pass (priced:
the cracks' colour)` draws the form for its timing (the picture is not held there). The tests'
`ICO_RD_FOG_FILL=0|1|sabotage|bench` (`bench`: drawn as the bench's row draws it, the A/B's arm);
off for a start after a lost one.

What the two parts remove on the Pixel 4 XL's play frame at Enhanced (SCENE 3042 x 1440, 4.38 Mpx),
in counts: the depth copy (a transfer of SCENE's depth and stencil, D32F_S8: about 22 MB each way), the fill's
own pass (a 4.38 Mpx pass that read the snapshot and stored SCENE, 17.5 MB) and the fog pass's
colour load (17.5 MB). The fill and the fog are one pass of 8.76 Mpx of fragments (two draws), as
before in two passes. What that saves in milliseconds is not measured: the phone's next log and
the bench rows say.

**With the fog inside SCENE's pass.** Where the fog is drawn inside SCENE's open pass (the
section above's held form) this part is refused and the fill keeps its own pass after lists 4-6.
No exact form puts the fill inside the open pass: it reads SCENE's depth along its row and column
(up to 3 texels each way) and the colour of the crack's nearer end as lists 4-6 left them, and a
draw without the local read reads no other texel of its own target, so a copy of both after list
6 is needed, which exists only where SCENE is stored after list 6. On the Pixel 4 XL's play frames
the first such store is the glow's break in list 7 (after the motion blur and cleanUpFB) or, without
the glow, the end pass (after lists 7 to 10): a fill drawn from either puts the end's colour after
draws that blend over the cracks (the motion blur's history, the glow's and the aura's pastes, the
softening), not after lists 4-6. The early depth copy is no help either: it is taken at the shadow
break, before list 5's Z writes. Over that span the fog inside SCENE's pass with the fill's own
pass is two passes, the fill in the fog's pass without it three (the fog's own pass cannot bind
the depth it reads, so lists 4-6 begin another), so the fog inside SCENE's pass is the better of
the two; the fill's pass costs about 33 MB of colour traffic a fogged picture at 3042 x 1440 (its
store and the next pass's load; its fragments would move, not go).

**Lines.**

```
rd: fog: depth path inplace at start (tile-based GPU)
rd: fog: the tile-based order without the local read: the depth read in place first, the copy after it (no copy of the depth, no pass of its own; the stencil kept with the depth)
rd: fog: depth path inplace (self-test: inplace ok 0, copy not tried, buffer not tried) on SCENE 816x448 at 3042x1440 texels
rd: fog fill: the crack fill as the first draw of the fog's own pass (fog_crack_ps after it; no pass of its own after lists 4-6, the fog's pass not loaded): off (a release candidate's default: off, its self-test run for the bench's priced row; self-test failed with a draw after the fog: N of 97344 texels differ, the largest by L, first at texel T; without it the same bytes, C cracks)
rd: fog fill: self-test failed with a draw after the fog: N of 97344 texels of the band differ, the largest by L, the first at (X, Y of the band from row R): RRGGBBAA for RRGGBBAA, over K cracks a blended draw of list 5 covers (a crack the fill coloured in the fog's pass is still a crack to the depth test of lists 4-6, so a draw that blends over it blends over its end's colour; drawn after lists 4-6 the fill finds no crack where that draw wrote the depth); without the draw the same bytes, C cracks: the crack fill keeps a pass of its own (a release candidate's bench may still price it)
rd: fog fill: self-test: the fill first in the fog's pass gives the bytes of the fill drawn after the fog (97344 texels of SCENE, N of them cracks, K under a draw after the fog, at 3042x1440 texels)
rd: fog fill: self-test failed at texel N (x, y of the band from row R, Wx32 texels): RRGGBBAA for RRGGBBAA: the crack fill keeps a pass of its own
rd: fog fill: not applicable: the fog reads SCENE's depth by the local read inside SCENE's pass, where the crack fill has no pass of its own to save
rd: crack fill: drawn as the first draw of the fog's own pass (SCENE's colour swapped with its snapshot at the fog, the pass not loaded; the fog after it through fog_crack_ps), not in a pass of its own after lists 4-6 (reported once)
rd: fog fill: the crack fill kept out of the fog's pass: <why> (replay R; reported once for this reason)
window: fog fill: T fogs drew the crack fill first in their own pass of S, K without (counts by why)
```

`rd_replay_tool --stats`: `stats: fog fill on|off (self-test <words>): T fogs with the crack fill
in their pass of S; the run: ...; fog depth path <path>`. Tests: `rd_fog_one`, `rd_fog_one_ab`,
`rd_fog_one_sabotage` ([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

## What a full-target post draw reads

What one post draw over the whole of SCENE samples, and with which sampler, read from the code
(the Pixel 4 XL's figures are the target sizes its log names: SCENE 3042 x 1440 for a GS frame
of 816 x 448, DISPLAY 3040 x 1440, AA0 408 x 256, AA1 204 x 128). What each part costs on a
device is measured by the rc bench's rows, never worked out from these counts
([The bench's splits of the motion blur and the softening](#the-benchs-splits-of-the-motion-blur-and-the-softening)).

**The samplers.** `port/render/rd_replay.c` makes four sets of sixteen samplers at start-up.
Set 0 is the one every post pass binds (`rd__sampler`, whatever the filter and wrap): maximum
anisotropy 1, the mip filter nearest, minimum and maximum LOD 0, no LOD bias; the Vulkan backend
(`port/rhi/vk/vk_resource.c` `rhi_create_sampler`) turns anisotropy on only for a description
above 1, so set 0's samplers have it off. Sets 1 and 2 (trilinear, anisotropic: the Enhanced
filter's) and 3 are taken only by `texSampler` and `gsLodSampler` for an image texture with more
than one level; a target read as a texture has neither (`resolveTexture` leaves `mipmapped` 0
for it, `drawGsLevels` returns 0 for anything but an image), so it is sampled through set 0.
Every target is made with one level (`rd__target_create_gpu`). So no post pass inherits the
scene's anisotropic or trilinear filter, and the "texture filter anisotropic" a log's settings
line names reaches the game's own textures alone. There is nothing to fix here.

**What each draw fetches.**
- The motion blur (list 7, DISPLAY over SCENE): `fx_sprite_ps`, `fx_mblur_ps` or `fx_frame_ps`
  read with `Load` (a texel fetch: no sampler state applies). DISPLAY maps onto SCENE one texel
  to one (`blurAbove1xSteps`: 32 32nds of a texel a texel on both axes), so no above-1x kernel:
  the GS's bilinear, four loads of DISPLAY a fragment, integer weights. In its swap form one
  load of SCENE's old colour (the snapshot) as well. RGBA8 both.
- The softening's composites (list 10, AA1 and AA0 over SCENE): `sprite_reduce_ps` (or
  `sprite_ps`) takes one hardware bilinear `Sample` at LOD 0 a fragment from a work buffer
  (never above 1x: `rd__sprite_above1x` refuses a work buffer), AA0 magnified about 7.5 x 6.4,
  AA1 about 15 x 13. One fetch a fragment: no kernel to trade for the hardware's filter.
- The softening's decimation (SCENE into AA0): the above-1x area box (`sprite.hlsl`
  `sprite_above1x`), an AA0 texel spanning about 7.46 x 6.43 SCENE texels: 8 or 9 by 7 or 8
  loads a fragment (56 to 72) over AA0's 104,448 texels. AA0 into AA1 is at scale 1: one
  bilinear `Sample`.
- The reduction (SCENE into DISPLAY): one hardware bilinear `Sample` a fragment, near one to one.

**The passes' loads.** Of the softening's three passes only the composites' loads SCENE: its
draws blend over the picture (LERP FIX reads Cd). The AA0 and AA1 passes load their own targets
(the log's 17.2 MB loaded is SCENE's 16.7 and the two work buffers' 0.5). The motion blur in its
swap form begins its pass on the swapped colour without a load (`swapLoadCut`); drawn by the
constant blend it draws over SCENE's own colour, which the pass must load.

**Not settled by the code.** Why one such draw costs 20 to 60 ms on the Adreno 640 where the
fog's costs 0.2: the attachment traffic's rate there (the rate the log's perf rates line
estimates with, 0.34 ms a MB, against 0.03 ms a MB it measured for copies), the dual-source blend of the softening's composites, a pass
whose first draw covers the target with blending, and the per-piece stamps on a tile-based GPU
(written inside passes the driver bins) are each possible and none is shown. The bench's rows
split the cost on the device.

## The bench's splits of the motion blur and the softening

`port/render/rd_post_cost.c` (`rd_post_cost.h`). On the Pixel 4 XL the log measured the motion
blur's one full-target draw at 22 to 30 ms in its swap form and the softening at about 60 ms a
picture, where the fog's draw is 0.2 ms, and a lean shader for either changed little. The code
does not say where that time goes ([What a full-target post draw reads](#what-a-full-target-post-draw-reads)),
so the rc bench's candidates split each effect into parts the device prices one at a time on a
kept frame: each row takes one part away, and the differences between rows name the cost. A row
is a mode of `rd__post_cost_force`, set by the bench alone and put back after each variant; the
first draw a mode changes logs `rd: post cost: <what> (the rc bench's row; replay R; reported
once)`. No setting, no config key.

**The motion blur** (list 7, DISPLAY over SCENE by LERP FIX), on a frame with it. Where it takes
the swap (no local read, the constant blend off, no exact blend: `rd__post_cost_mblur_swaps`):
- "the motion blur's draw not drawn, its swap kept": the swap is taken (SCENE's pass ended, its
  colour and snapshot change places), the draw and its pass are not; the next pass on SCENE loads.
  Against the baseline: the draw's pass (its fragments, its store, its load where not cut);
- "the motion blur by a copy of SCENE into its snapshot (not the swap)": exact, the form
  `ICO_RD_SNAP_SWAP=0` draws (a copy of the whole of SCENE, then the draw into SCENE loaded);
- "the motion blur's pass after its swap loaded (not DONT_CARE)": exact, the load of SCENE's
  colour the swap's pass skips. Where the baseline's pass is loaded already (the Pixel 4 XL's
  log counts its motion blur's colour as loaded, 16.6 MB, in the swap form) it shows nothing;
Wherever the frame has it:
- "the motion blur off: no swap, no draw": the whole effect. Against the row without the draw:
  the swap's break of SCENE's pass alone (a store and a load of SCENE);
- "the motion blur reading DISPLAY nearest, 1 load not 4": the GS's nearest texel, one load a
  fragment for the bilinear's four;
- "the motion blur without DISPLAY's read: its four loads left out" and "the motion blur without
  SCENE's read: the snapshot's load left out" (where `fx_mblur_forms_ps`'s self-test passed,
  [The motion blur's forms](#the-motion-blurs-forms)): the draw as it is, its swap, pass and
  entry kept, the shader leaving DISPLAY's four loads out (RGBAQ for Cs) or the snapshot's load
  (Cd 0). Before, these rows changed the draw's state: untextured, the draw went to
  `fx_sprite_ps` (`fx_mblur_ps` refuses an untextured draw); without the blend, to `fx_plain_ps`
  (a module holding the above-1x kernels: `rd_fx_plain.c` takes a blur sprite without a blend or
  a destination read) and without the swap, in a pass of its own on SCENE loaded. So the Pixel 4
  XL's +15.8 ms for "DISPLAY alone" priced that entry and that pass, of the size the row
  "the motion blur by fx_sprite_ps" prices (+15.5 to +19.6), not SCENE's read.
With the constant blend's self-test passed (a release candidate runs it with the path off): "the
motion blur by the constant blend in the open pass (not its swap)", priced, the other form whole
([The motion blur inside SCENE's pass](#the-motion-blur-inside-scenes-pass)).

**The softening** (list 10: SCENE into AA0, AA0 into AA1, then AA1 and AA0 over SCENE), on a
frame with it. Its commands are classed by part (`rd_bench.c` `softBit`: a command whose target
is AA0, one whose target is AA1, one onto SCENE reading AA0 or AA1) and knocked out by class:
- "the softening not drawn": all of it;
- "the softening's AA0 decimation not drawn", "the softening's AA1 pass not drawn" (where the
  frame draws AA1), "the softening's composites onto SCENE not drawn": one part each (the parts
  after a missing one read what an earlier replay left);
- "the softening's AA0 read of SCENE by one bilinear tap": the decimation without the above-1x
  area box (`rd__sprite_above1x` gives no `DF_ABOVE1X` for a draw into AA0), one hardware
  bilinear tap a texel as at 1x where the box takes 8 or 9 by 7 or 8 loads on the Pixel 4 XL.
The composites take one hardware bilinear sample a fragment already, so there is no shader
kernel to trade for the hardware's filter there. Of the softening's three passes only the
composites' loads SCENE (their LERP FIX reads Cd); that pass's figure in the log (the "GPU top
passes" line's softening pass on SCENE) against the knock-out rows says whether the composites'
draws or the pass around them cost it.

Every row but the copy and the loaded pass changes the picture: priced, timed only. Test:
`rd_post_cost_ab` ([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

## The aura's move and list 11 on the Adreno 640

On the Pixel 4 XL (Adreno 640, no local read, SCENE 3042 x 1440) the rc bench's row "the aura with its break" took the paused picture of stage
3 from 115.8 to 76.1 ms: the aura's move ([The aura at the shadow break](#the-aura-at-the-shadow-break))
was the slower form by 40.3 ms. The log's per-piece timing gave the moved aura 41 ms in 3 passes
with SCENE's colour loaded and stored (17.0 MB each way), and list 11 (the pause menu) 37 ms
for 3 draws in one pass loading and storing 16.7 MB; an earlier run gave the aura with its break
1.2 to 3.5 ms in 5.5 passes with about the same traffic.

**What the code shows** (each a fact of the code or of that run's bench lines):
- Both forms give that frame the same pass and draw counts: the bench's lines say 20 passes and
  241 draws for the baseline (moved) and for "the aura with its break". The move takes the break
  at list 8's small passes away, but on this device the crack fill draws in a pass of its own
  just before the paste (the log's `crack fill: the aura's paste cannot take the fill as its
  pass's first draw ...: its own pass before the paste`), and the paste's source, FEED128, is
  still an attachment when the paste comes (nothing between the moved range and the paste makes
  it readable), so `fxDraw` ends the open pass for its read (`rd__replay_end_pass_for`) and the
  paste begins a pass of its own on SCENE, loaded. The paste never lands in the pass of lists 4
  to 7 on this frame, in either form.
- The draw differs. With its break, the paste is split by rows (`rd_fx_plan.c`
  `fxAuraSplitSnap`, the log's `aura paste: ... rows 0-1428 as the alpha alone ..., as the paste
  over the other 11 rows`): 1429 of the 1440 rows are the alpha alone, untextured, the colour
  mask A alone; 11 rows sample FEED128. Moved, `fxPlanDraw` takes the move's form before the
  split is reached: every row of SCENE through `fx_frame_ps`, FEED128 sampled by the above-1x
  kernel at every texel and blended (ONE, ONE_MINUS_SRC_ALPHA, the alpha by the blend constant).
  So the move turned 11 textured rows into 1440.
- The motion blur's constant blend (slower by 42.8 ms in the release candidate before) is the
  same kind of draw: one full-target draw through `fx_frame_ps` with a blend constant, in a pass
  of its own after the crack fill's. This run's row of that form measured nothing: the paused
  frame has no motion blur (its lines give it the baseline's 20 passes and 241 draws, the
  effect's GPU time 0.00), and that row was offered without asking whether the frame has one.
  So the two costs are not shown to overlap.
- List 11's three draws are screen prims that bind SCENE's depth (`rd_replay.c` `prepareDrawEx`),
  so they begin a pass of their own after the softening's; the join into the open pass without
  the depth is refused where the fx plan does not read by the local read (the log's `late pass:
  list 11's draws not joined to the open pass on this device`). The store plan keeps no depth
  there (0 MB loaded and stored). The code does not say why that pass costs what the log gives it.

**Not settled by the code.** Which of the textured rows (FEED128 sampled at every texel), the
above-1x kernel's arithmetic, the blend (its constant, its read of Cd) or list 11's pass of its
own the time is spent on: the bench's rows below price each on the device.

**The bench's rows** (`port/render/rd_aura_cost.c`, `rd_aura_cost.h`), one a hypothesis each (the move forced on for the first three, `rd__aura_move_force`;
a mode of `rd__aura_cost_force` each, set by the bench alone and put back after each variant;
the first draw a mode changes logs `rd: aura cost: <what> (the rc bench's row; replay R;
reported once)`):
- the time is the textured rows: "the aura at the shadow break, its paste split by rows (the
  alpha alone where FEED128 is 0)" draws the moved paste as its break draws it, the alpha alone
  over the proven rows and the move's blend over the band's (the same bytes as the move: a' is 0
  there, so the blend keeps Cd and stores alpha 0). Near "the aura with its break" if so;
- the time is the above-1x kernel's loads and arithmetic: "the aura at the shadow break, its
  paste by the GS's own taps (no above-1x kernel, priced)", the GS's bilinear, four loads;
- the time is the blend (its constant, its read of Cd): "the aura at the shadow break, its paste
  unblended (priced: the picture changes)", the premultiplied term written over SCENE;
- list 11's time is its pass: "list 11 joined to the open pass without SCENE's depth (priced:
  the join's bound)", `rd__late_pass_join` taken where the fx plan does not read by the local read
  (offered where no loss step is set; it joins only where the pass open before list 11 has no
  depth, and its line says when it did), against "list 11 not drawn (the pause menu, priced:
  the picture changes)", the list's whole cost.
A row "the paste's source made readable before it" was not built: on this frame the crack fill's
own pass comes between, so the paste would still begin a pass.

Every row changes the picture against the baseline (the move is off there): priced, timed only.
The move's rows are offered where the frame has the aura and the move's self-test passed (a
release candidate runs it with the path off; a start after a lost one does not). Test:
`rd_aura_cost_ab` ([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

## The softening's decimation by bilinear pairs

`port/render/rd_aa0_pairs.c` (`rd_aa0_pairs.h`), `port/shaders/sprite.hlsl` `sprite_above1x`
(`DF_A1X_PAIRS`). The softening's first sprite draws SCENE (W x 512 GS) into AA0 (W/2 x 256, at
scale 1). Above 1x that draw takes the area box (`DF_ABOVE1X`): at the Pixel 4 XL's 3.75 x 3.214
texels a GS pixel an AA0 texel covers 7.5 x 6.43 of SCENE's texels, 8 or 9 taps across by 7 or 8
down, each loaded, its weight in 32nds of a texel and the rows rounded in integers (per row
R' = (16 R + Dx / 2) / Dx, then (sum(wy R') + 8 Dy) / (16 Dy)). The rc bench measured the step at
10.0 ms a picture there (not drawn) and 9.6 ms by one bilinear tap (the picture changes).

**The form.** Inside a row every tap but the two ends weighs 32, so two neighbours of weight 32
add 32 (a + b): one hardware bilinear tap at their shared edge returns their mean, and 510 times
it is a + b. Pairs are taken along x alone: a 2 x 2 tap would add two rows before each row's own
rounding, which the box does not, so the quarter of the fetches a 2 x 2 form would take is not
the same sum. On the build host's model (random bytes, every fifth and third phase) a texel at the
Pixel 4 XL's steps takes 41 fetches by pairs where the box takes 63 loads. TEXFMT RGBA32 only, a
pair inside the texture on a row inside it; every other tap loaded as before.

**Exact only where the filter is.** The sum is the box's when the filter returns the pair's mean
to better than half an 8-bit level. Vulkan leaves the filter's arithmetic to the device; a filter
that rounds the mean to 8 bits gives a + b - 1 or + 1 for an odd sum, and the CPU model
(`rd_aa0_pairs`) bounds that at one level of AA0 on every channel (each row's R' moves by at most
16 x 32 x pairs / Dx, under 8.5 of its 16ths). So it is gated: the start-up self-test draws a
frame of its own (SCENE in stripes about a texel wide, each its own colour, then the decimation
into AA0 at their real sizes) with the pairs off and on and reads AA0 whole: on must draw the
pairs, off must not, every channel within 1 level (`RD_A0P_GATE_LEVELS`).

**Where.** On in a release candidate (`RD_AA0_PAIRS_RC_DEFAULT`, `ICO_RC_TOOLS`), held until the
self-test passes; a release reads the device table's `AA0_PAIRS`, which no row sets
([DEVICE_TABLE.md](DEVICE_TABLE.md)); off for a start after a lost one. `ICO_RD_AA0_PAIRS=0|1` is
the tests' switch ([TESTING.md](TESTING.md)). Lines: `rd: aa0 pairs: asked, held until its start-up
self-test passes (a release candidate's default): ...`, `rd: aa0 pairs: on (self-test passed: N of
WxH texels of AA0 differ, the largest by 1 level; SCENE WxH at SxS, the gate 1)` or `rd: aa0
pairs: off for the run (self-test failed at texel ...)`, once `rd: aa0 pairs: the softening's SCENE
into AA0 (WxH) drawn with the box's whole-weight neighbours on x by bilinear pairs (reported
once)`. The rc bench prices it the other way: "the softening's AA0 read of SCENE by loads alone
(not bilinear pairs)". Tests: `rd_aa0_pairs`, `rd_aa0_pairs_ab`

## The softening's decimation by bilinear quads

`port/render/rd_aa0_quads.c` (`rd_aa0_quads.h`), `port/shaders/sprite.hlsl` `sprite_a1x_quads`
(`sprite_a1x_ps` alone: `sprite_ps` is unchanged). What a fragment of the softening's SCENE into AA0
fetches at the Pixel 4 XL's setting (3.75 x 3.214 texels a GS pixel, an AA0 texel 7.5 x 6.43 of
SCENE's texels): the area box by loads, 62.8 loads on average (8 or 9 across by 7 or 8 down, each
TEXA'd and weighted in 32nds); with the x pairs above, about 41 fetches. The rc bench priced the
step at -5.7 ms a picture (not drawn), -5.4 ms by one bilinear tap (the picture changes) and +2.2
ms by loads instead of pairs.

**The form.** Inside the box every texel but the end rows' and columns' weighs 32 on both axes.
Where two rows of weight 32 are inside the texture they are summed together: a 2 x 2 block of
whole-weight texels by one hardware bilinear tap at its centre corner (1020 times its value the
four's sum), an end column's two texels by one tap between the rows (510 times it their sum), the
rest loaded; a row alone keeps the x pairs. The two rows' sum is rounded once,
(16 (R0 + R1) + Dx / 2) / Dx, where the box rounds each row (R0' + R1'). About 28 fetches an AA0
texel at the phone's steps (the CPU model), against 63 loads and 41 by pairs.

**Within a level, not the box's bytes.** One rounding for two rows is within a sixteenth of a
level of two, and a filter that rounds a quad's mean to a level moves the four's sum by up to 2.
The CPU model (`rd_aa0_quads`) holds every channel within one level of the box at every phase of
the phones' steps and a sweep, on random images and single-texel stripes of 0 and 255, with the
mean exact, floored, ceiled or rounded and with each axis's lerp truncated or rounded in turn (an
8-bit fixed-point filter); about one texel in 400 is apart with the exact mean, one in four with a
rounded one. AA0 is then blurred into AA1, magnified and laid over SCENE at LERP FIX, so a level
of AA0 is at most a level of the composites' source. Gated as the pairs are: the start-up
self-test draws the same frame of its own with the quads off (the box by loads, the pairs off) and
on, AA0 read whole: on must draw the quads, off must not, every channel within 1 level
(`RD_A0Q_GATE_LEVELS`). It needs `sprite_a1x_ps` to draw the decimation; `sprite_ps` reads the
word for nothing and keeps the pairs or the loads.

**Where.** On in a release candidate (`RD_AA0_QUADS_RC_DEFAULT`), held until the self-test passes;
a release reads the device table's `AA0_QUADS`, which no row sets ([DEVICE_TABLE.md](DEVICE_TABLE.md));
off for a start after a lost one. `ICO_RD_AA0_QUADS=0|1|sabotage` is the tests' switch
([TESTING.md](TESTING.md)). Lines: `rd: aa0 quads: asked, held until its start-up self-test passes
(a release candidate's default): ...`, `rd: aa0 quads: on (self-test passed: N of WxH texels of AA0
differ, the largest by D level; SCENE WxH at SxS, the gate 1)` or `rd: aa0 quads: off for the run
(self-test failed at texel ...)`, once `rd: aa0 quads: the softening's SCENE into AA0 (WxH) drawn
with the box's whole-weight 2 x 2 blocks by bilinear quads (reported once)`. The rc bench prices
it the other way: "the softening's AA0 read of SCENE without bilinear quads (pairs and loads)".
Tests: `rd_aa0_quads`, `rd_aa0_quads_ab`, `rd_aa0_quads_sabotage`.

**Forms not built.** A separable two-pass box through a narrow target (as the aura's
`rd_aura_box.c`: the box's row sums into a target AA0's width by SCENE's height, then AA0 summing
them) is the box's bytes, but at these steps its first pass reads every SCENE row for every AA0
column, about 408 x 1440 x 8.5 loads (5.0 million) plus 408 x 256 x 7.4 (0.8 million), more than
the 4.3 million of the pairs' single pass and the 2.9 million of the quads': fewer fetches only
against the loads alone. The hardware's own downsample (a linear blit, in stages) takes 2 x 2
texels an output texel at each stage: at 3.75 x 3.214 no chain of such stages is the box, and a
detail one texel wide is counted at full weight, halved or missed by where it falls, so no level
bound holds on AA0 for every picture; it would fail a one-level gate by construction.

**The softening's composites and AA1.** A composite onto SCENE (`sprite_reduce_ps`, or the fold
into the reduction where it applies) takes one hardware bilinear sample of AA0 or AA1 a fragment,
and AA0 into AA1 is at scale 1 (one sample a fragment): one fetch a fragment each, nothing to
take away by a kernel. The rc bench priced the composites at -1.2 to -2.4 ms (not drawn) and
AA1's pass at +0.2 to -0.6 ms.

## The motion blur's forms

`port/render/rd_mblur_forms.c` (`rd_mblur_forms.h`), `port/shaders/fx_sprite.hlsl`
`ICO_FX_MB_FORMS` (`fx_mblur_forms_ps`; `fx_mblur_ps` itself is unchanged).

**What a fragment of the motion blur does** (`fx_mblur_ps`, the Pixel 4 XL's setting: SCENE
3040x1440, DISPLAY 3040x1440 at 3.725 x 6.43 texels a GS texel, the sprite's flags 0x1099: MODULATE
with RGBAQ 128, TCC, LINEAR, REPEAT, ABE, the destination read; TEXA word 0x100, FIX 36): the
coverage test (two float divides by the scale); U and V by the GS's divide (`gs_div_trunc_rcp`,
twice); the GS bilinear's four taps, each column and row addressed by `fx_axis`, which under
REPEAT with the TEX0 size at the scale no power of two (1024 x 3.725 = 3815 across, 512 x 6.43 =
3291 down) is two integer modulos an axis call, eight a fragment, and a clamp each; four Loads of
DISPLAY, four TEXA expansions, `gs_bilerp`; the texture function; one Load of the snapshot (the
swap's old colour) at the fragment's own texel; the GS's LERP FIX blend in integers; the write.
Five fetches. The rc bench on the Pixel 4 XL: the draw not drawn (its swap kept) -11.0 ms, DISPLAY read nearest
(one load, not four) -3.65 ms (-2.0 and -2.4 on two other frames), the general entry
(`fx_sprite_ps`) +15.5 to +19.6 ms.

**The forms**, per draw by DrawCB `aux0[0]` (`RD_MBF_*`), each for the fragments whose four taps
are inside the texture and the TEX0 size (every texel of the motion blur at the phone's setting
but its last column and row; the others take `fx_mblur_ps`'s own path):
- **Direct taps** (`RD_MBF_DIRECT`): `fx_axis` is the identity there under CLAMP and REPEAT alike,
  so the eight modulos and the clamps are left out; the same four Loads. Exact by construction;
  on by default wherever the module is made and its self-test passed. Five fetches.
- **Two hardware taps** (`RD_MBF_TWO`): each of the two rows by one bilinear tap at the row's centre
  and x + 0.5 + fu / 16: the exact lerp a + (b - a) fu / 16 has a fraction that is a whole number of
  sixteenths, so its floor after 1/32 of a level is the GS's step `a + (((b - a) fu) >> 4)`
  wherever the device's filter is within 1/32 of a level of it; the down step in integers as the
  GS's. The same bytes where that precision holds, which the self-test checks byte for byte (its
  gate is 0 levels). Two fetches of DISPLAY (one where fv is 0) and the snapshot's: three. On in a
  release candidate behind the self-test; a release reads the device table's `MBLUR_TWO_TAPS`,
  which no row sets.
- **One hardware tap** (`RD_MBF_ONE`): the four taps by one bilinear tap at x + fu / 16, y + fv /
  16. The GS truncates each of its three steps, so its value lies in (r - 2, r] of the exact r;
  floor(r - 0.375) is within a level of it, and where a fraction is 0 the floor after 1/32 of a
  level is the GS's own; with the texture function and the blend the gate admits (RGBAQ at most
  128, LERP FIX at 128 or less, no PABE over an RGBA32 alpha) a level of the texel is a level of
  SCENE at most. Within one level (`RD_MBF_ONE_GATE_LEVELS`), held by the self-test. One fetch of
  DISPLAY and the snapshot's: two. Off by default: the rc bench's priced row.
Both hardware forms need an alpha that filters (TEXFMT RGBA32, or RGB24 under a TEXA without AEM:
TA0 on every tap) and LINEAR.

**Not built, and why.**
- The snapshot's read against the copy the swap makes: the swap makes no copy (SCENE's colour and
  its snapshot change places), and the GS's `((Cs - Cd) FIX >> 7) + Cd` needs Cd at the fragment.
  Without the local read Cd reaches the fragment only from the snapshot or through the
  fixed-function blend, which rounds where the GS floors: that form exists (`rd_mblur_pass.c`,
  the constant blend in the open pass), fails its gate on the shown picture after the later
  effects, and priced +43.8 to +49.6 ms on the Pixel 4 XL.
- The draw restricted to where the history differs, or to the GS draw's own pixels: the game's
  sprite covers the whole frame (corners a quarter pixel before pixel 0), and in the swap form the
  swapped colour holds nothing until the draw writes every texel, so no texel can be left out; in
  the copy form a fragment that writes Cd unchanged still runs to know it.
- Per-fragment work that a vertex or a constant could hold: U, V and their fractions depend on each
  texel's GS coordinate through floors (not linear across the triangle), so a vertex cannot
  interpolate them exactly; the direct taps take the addressing's modulos out, the largest
  integer work.

**The bench's rows.** "the motion blur by fx_mblur_ps (not fx_mblur_forms_ps: its taps by their
general addressing, four loads)" (exact), "the motion blur's DISPLAY by four loads (not two
hardware taps)" or "... by two hardware taps, one a row (the same bytes)" (exact: the picture check
holds it), "the motion blur's DISPLAY by one hardware bilinear tap (priced: within a level)".
Lines: `rd: mblur forms: the motion blur's forms by fx_mblur_forms_ps: direct taps on (...);
two hardware taps on (...); one hardware tap off (...)`, `rd: mblur forms: self-test at WxH
(SCENE's own size) and three more cases, five bands each: direct taps passed: N of M texels apart,
the largest by 0, the gate 0; ...`, once a form `rd: mblur forms: the motion blur drawn by
fx_mblur_forms_ps with two hardware taps of DISPLAY, frame F (flags 0x1099, TEXA word 0x100, FIX
36, form word 0x3; reported once a form)`; 10 s `window: mblur forms: N motion blurs by
fx_mblur_forms_ps of M by fx_mblur_ps (T with two hardware taps of DISPLAY, O with one)`;
`--stats`: `stats: mblur forms direct on (self-test ...), two taps on (self-test ...), one tap off
(self-test ...): R motion blurs by fx_mblur_forms_ps of S; the run: ...`. Tests:
`rd_mblur_forms`, `rd_mblur_forms_ab`, `rd_mblur_forms_sabotage`.

## The scene without dual-source blending on the bench

`port/render/rd_nodual_bench.c` (`rd_nodual_bench.h`). Every device should draw the same lean
form, and that form must not depend on dual-source blending. A device with the feature (the
Pixel 4 XL's Adreno 640, the Pixel 10 Pro Fold's PowerVR) draws the scene's blended draws and the
shadow composites in one pass through it; a device without it (the Mali-G52) draws each LERP and
Cd*FIX + Cs in two passes (`rd_pipeline.c` `rd__expand_no_dual`: a colour pass, then an alpha pass)
and has three ways of its own to draw fewer of them: the one-pass blend
([PIPELINES.md](PIPELINES.md#the-one-pass-blend)), the composites' alpha passes not drawn
([above](#the-composites-alpha-passes-not-drawn)) and the fast pixel build
([PIPELINES.md](PIPELINES.md#the-fast-pixel-build)). None of these was ever timed on a GPU other
than the reporter's. The rc bench's candidates (`rd_bench.c` `rd_bench_candidates`; every rc
build runs the bench with nothing to set) hold six rows that draw the kept frame in the two-pass
form on a device that has the feature, each timed on the same frame against the dual-source
baseline:
- "the scene without dual-source blending: two passes, every alpha pass drawn": the two-pass
  blend alone (every pair in two passes, every composite's alpha pass drawn, every VU pass through
  `vu_ps_nodual`);
- "... the one-pass blend on": with the one-pass blend's plain class and the shadow composites in
  one pass (`rd_onepass_comp.h`);
- "... the alpha passes not drawn where proven": with the alpha drop;
- "... the fast pixel build on": with the fast pixel build;
- "... the one-pass blend, alpha drop and fast build on": the three together, the form the Mali
  draws where its checks pass;
- "... the one-pass blend on without the screen draws' and the fog's pairs": the one-pass row with
  those pairs in two passes ([PIPELINES.md](PIPELINES.md#the-one-pass-blend),
  `rd_onepass_screen.h`): its row against the one-pass row prices them.
Each way is priced on and off under the two-pass blend (its row against the first), and the whole
form against the baseline. Every row is exact: the two forms are made to give the same bytes, so
the picture check holds each row to the baseline's picture, and a row that differs on a real GPU
is a finding (its count, box and both pictures in the bench's folder).

**What a row sets**, between replays with the render and submit threads idle as every bench
switch: `g_rd.noDual` (the planner splits the pairs, the command memo keys on it, every key turns
to its `*_nodual` entry), the twins' applicability (`rd__nd_bench_nodual`, so the fast build's
pass rule runs on a device with the feature), each way on or off, and once a run the one module a
start leaves out on such a device, `sprite_reduce_ps_nodual` (the reduction's and the softening's
own entry), where the dual-source build was made. Every other `*_nodual` module is made at every
start; the composites' own entry keeps `sprite_ps_nodual` on every class but the Mali's, as a
device of that class without the feature would. The pipelines are made by the bench's untimed
replay of each variant and its warm-ups (the one-pass blend's in the draw, the fast build's at the
next replay's start, waited for), never in a timed replay. After the row every state is the one it
found (a background fault in between leaves that way off for the run, as play's).

**What is not as on a device without the feature.** The three ways run without their start-up
checks (as the tests' `ICO_RD_ONEPASS=plain` and `ICO_RD_VU_FASTPS=1`): the picture check on the
frame is their check. No mark is written, no probation counted, and the in-play judge and its
ledger rows never see the rows. The reduction's two-pass build draws under the self-test its
dual-source build passed. The discard-free twins stay as the run has them (off on such a device:
their clipper check measures the device's clipper at the start, which no bench row repeats), and
the native draw's pairs go to one pass under the one-pass rows without the native draw's own
check's one-pass arm (as under `ICO_RD_ONEPASS=plain`).

**Never drawn on hardware before the rows** (each is first drawn by the rows on the owner's
phones): the two-pass blend on an Adreno or a PowerVR GPU; the two-pass blend with the local read
(the PowerVR phone, "fx local read on": the fog, the motion blur and the aura read SCENE in its open
pass while the pairs before them draw in two passes); the one-pass blend, the one-pass composites,
the alpha drop and the fast pixel build on either; `sprite_reduce_ps_nodual` on either. The host
test draws each of them on lavapipe.

**Offered** on a Vulkan device whose features have dual-source blending, with the fixed-function
blend and the two-pass blend not already in force (a device that fell back to it after the blend's
self-test has nothing to compare); never on a start after a lost one (the loss ladder,
`ICO_LOSS_ROW`, logged once: `rd: bench rows without dual-source blending: not offered for this
start (the loss ladder: ...)`); each way's row only where that way may run in this start (not off
for the run, not switched off by its test switch). The first row applied logs `rd: bench rows
without dual-source blending: the two-pass blend of a device without the feature drawn on this
one, which has it (...)`; the fast build's modules `rd: fast pixel build: trying it: ... for the rc
bench's rows without dual-source blending (no mark)`.

**Reading it.** Each row's timed line is `bench: frame F | <row> | P passes, D draws, T triangles
| picture ... ms | GPU ... ms | ... | +X ms against the baselines (...)`, and after the picture
check `bench: frame F | <row> | candidate: picture ... against the baseline's ... | pictures
compared N, differing M`. The draws column says how many draws the two-pass blend added and each
way took back; the picture and GPU columns are what the device measured. When a row ends, its
counts a replay (`rd_nodual_count.h`) are said once a row and frame, again where they change:
`rd: bench rows without dual-source blending: <row>: R replays, a replay: D draws (two-pass
entries: colour passes C, alpha passes A, one-pass carries O, single passes S; other modules X);
pairs: VU P (in one pass Q, N of them native draws'; kept two-pass: fused f, ...), shadow
composites ..., screen draws ..., the fog ...; composites' alpha passes not drawn K of L (...);
modules: vu_np_ps_nodual colour c alpha a one o single s, ...`. The pairs are counted where the row
has the one-pass blend off too (by their proof's reason, a pair it would take as "class not in
use"), so the plain row says what the two-pass form drew and the other rows what each way took
back and why the rest stayed; the modules are the ten that drew the most draws a replay, each
by role. `rd_replay_tool --stats` prints the run's as `stats: two-pass blend in force: the run:
...`. The draws counted are those recorded through `rd__replay_draw` after a bind through
`rd__set_pipeline` (every pipeline bind goes through it). What the rows cannot say: the Mali's own
cost (another GPU) and the twins' share. Test:
`rd_nodual_bench_ab_local`, `rd_nodual_bench_ab_plain`
([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

## The alpha-test split by depth first

`port/render/rd_zfirst.c` (`rd_zfirst.h`). Every VU draw of list 0 is drawn under the game's state
for its world: the alpha test GREATER 0x60 with AFAIL FB_ONLY, Z GEQUAL and the Z write. Where the
alpha plan ([above](#performance-notes), `rd_alpha_plan.c`) cannot prove a draw's alpha on one
side of the reference, the planner draws it as two passes, each with the discard
(`rd_pipeline.c` `rd__plan_screen_draw_ex`): pass 1 the passing pixels with the depth test, the Z
write and the colour; pass 2 the failing pixels with the depth test and the colour, no Z write. pass 1
discards and writes Z, so the GPU tests its depth after the pixel shader and shades every pixel the
triangle covers, hidden or not.

**The form.** The same draw as three passes: A, pass 1 with its colour masked (the passing pixels'
depth alone: the same entry, discard and Z write); B, pass 1 without the alpha test and without the Z
write (every pixel's colour where the depth test passes against the depth A left, no discard, so
the depth can be tested before the pixel is shaded); C, pass 2 as it is. B's pipeline is pass 2's; A's is
pass 1's with the colour mask 0.

**Why the bytes are the same**, for a draw with no blending, ZTST GEQUAL or ALWAYS and the same
colour mask in both passes (FB_ONLY): A writes the depth pass 1 writes (Zf). Under GEQUAL every passing
fragment is at Zf or behind it; the last passing fragment at Zf passes every test before it, and
after it no fragment passes, so it is pass 1's last writer. B tests against Zf: of the passing
fragments only those at Zf pass, in the same order, so the same one is B's last. B also writes the
failing fragments at Zf or nearer; C, after B as pass 2 after pass 1, writes them again against the same
Zf in the same order, so where one passes C's last write is the pixel's in both forms, and where
none does B wrote none. Under ALWAYS pass 1's last writer is the last passing fragment, pass 2's the last
failing one; B writes every fragment and C the failing ones again: the same. `rd_zfirst_test`
models a pixel over every sequence of up to four fragments at four depths and every start depth
(18720 sequences): no difference under GEQUAL or ALWAYS; under GREATER (a tie at Zf keeps pass 1's
first writer, B's last) and without C, differences. Refused, each counted: a blended split (B
would blend the failing pixels twice), masks that differ (RGB_ONLY, ZB_ONLY), another depth test,
a destination read, the exact blend's modes, the GS state as shader data, DATE. A and B rasterise
the same triangles twice through the same vertex entry, so their depths must be the same at every
pixel: the start-up self-test draws that on the device.

**Without dual-source blending** the form takes only splits without blending, which are one pass
each there too, so the same three passes; B has no alpha test, so the discard-free twins
([PIPELINES.md](PIPELINES.md#the-discard-free-twins)) may take it where their other conditions
hold. A blended split there is four passes (each of pass 1 and pass 2 a colour and an alpha pass,
`rd__expand_no_dual`), which the form leaves as they are.

**The count**, on every device with the form on or off: each VU draw's plan says whether it is an
alpha-test split, why (its As range not known, 0..255; or known and on both sides of the
reference) and whether the form takes it. The 10 s line `window: alpha splits: S of D VU draws
split in two by the alpha test (U with As not known (0..255), B with As known on both sides of the
reference); depth first off: T drawn by it, E it takes (the rc bench's row) (refused: blended b,
RGB or Z only on failing f, depth test z, path p)`; `rd_replay_tool --stats`: `stats: alpha splits
...`. On the real frames kept on the build machine (32 dumps, 2238 VU draws of list 0, read
offline) the alpha plan's arithmetic proves 2029 of them one pass and leaves 209 split, every one
by a texture whose own alphas lie on both sides of 0x60; the line says what the phone's frames do.

**The self-test** (`rd_vuprepass_selftest.c`, after the native draw's check): SCENE at its start
size cleared; the world's state with an 8 x 8 RGBA32 texture of random colours whose alphas lie in
0..128; two prelit meshes in both windings whose triangles overlap each other and themselves at
several depths, one pair coplanar, one tilted through the others; then an untextured quad over the
target at a depth between them with the Z write off, so a depth one arm wrote and the other did not
shows in the colour. Drawn with the form off and on, SCENE read whole: the same bytes, the on
arm's splits taken, the off arm's none. Its pipelines are released after it.

**Defaults**: off in play; in a release candidate the self-test runs at start-up and the rc bench
prices the form by an exact row, "list 0's alpha-test splits by depth first: ..." (the picture
check holds it to the baseline's bytes), offered where the self-test passed and the frame has list
0's alpha-tested draws. Off and not tested on a start after a lost one (`ICO_LOSS_ROW`).
`ICO_RD_ZFIRST=0|1|sabotage` (the tests' word, no setting). The bench also prices the alpha plan
off ("the alpha plan off: no draw made one pass by its As range (priced)"): what its proofs save,
and by the row's draw count how many draws they take on the phone's frames; priced because the
native draw's forms read the same As range and some are held to a gate, not to the bytes.

**Not built**: one draw whose fragment writes colour for every pixel and depth for the passing
ones. A depth write controlled per fragment cannot leave the stored depth where the fragment fails
(the shader would need the stored depth, a read of the depth attachment this path does not have),
and a depth that fails the test drops the colour too; sample-mask and alpha-to-coverage forms are
not the GS's arithmetic. The bench's "list 0: its alpha test off" row bounds what any one-draw form
could save. A depth pass through an entry of its own that computes the texture's alpha alone (A
without the colour arithmetic) is the next step where the form's row shows A's cost.
