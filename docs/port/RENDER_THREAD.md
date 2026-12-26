# The render thread

The render thread, the submit thread and their order on the GPU: a part of [PLATFORM.md](PLATFORM.md)
kept on its own page (the file cap of `tools/check_no_rom.sh`).

The window build has two threads that draw. The game thread runs the host loop (the step, the
event pump, `ico_window_pace`), records the frames and keeps the pacing; the render thread
(`port/platform/render_thread.c`) makes every picture: the present whole, the interpolation
between the two retained frames included, the fence wait, the acquire, the uploads, the walk with
its binds and lazy pipelines, the submit, the present and the capture's finish
(`port/render/rd_thread.h` (`rd_present_post`); `port/platform/window_present.c`
(`present_once`)). It runs with every backend: with OpenGL the context is the render thread's for
its jobs, and with Direct3D 11 its immediate context is used by one thread at a time. With Vulkan
and Direct3D 12 a third thread, the submit thread, takes the end of a picture handed over: the
list's end, its submit and the present (`port/render/rd_submit_thread.h`; the rule below). The
texture decode workers, the disc reader, the present-wait thread and the watchdog stay as they
are.

The rules (`port/render/rd_thread.h` and `port/platform/render_thread.h`, header comments):

- The hand-over (texLock). A picture handed over without waiting owns the renderer's state (the
  retained frames, the textures, the meshes, the targets, the settings) until its reads end with
  the walk and the present's pass (`rd__reads_done`, from `port/render/rd_submit.c`
  (`rd__submit_frame`)). Until then every game-thread call that changes that state waits first
  (`rd__texlock_wait`: the texture, mesh and temporary-target calls, `rd_begin_frame`,
  `rd_end_frame`, the texture cache's stores, ticks and `rdtex_settle`). So the render thread reads
  exactly the state the game thread had when it posted, and the pictures are the bytes they were
  with the thread off; what overlaps the game's step is the submit, the present and the GPU's and
  the display's time after the walk. The game records its next frame across the steps between its
  ticks, so a step that changes a texture or a mesh while a picture is being walked waits for that
  walk (the 10 s line's read waits). Nearly every step changes that state (`rdtex_find` for each
  textured draw, `rd_draw_vu_mesh`, `rdtex_frame_tick`, `rd_begin_frame`), so a step that starts
  inside a picture's reads waits for them at its first such call, whichever it is; the later calls
  find them ended (one wait a picture at most). The ownership is handed over on the game thread
  itself as it posts (`handOver` in `rd_present_post` / `rd__replay_frame_async`, the render thread
  drained first), and only the game thread's calls wait for it, so a call that waited for one
  picture has run before the next picture's reads can begin: a wait is one picture's reads, never
  two (`rd_tex_test`'s `threadFair`).
- Frame rate Original's hand-over. With no interpolation the frame `rd_end_frame` closes is
  handed over the same way when the window's gate is set (`port/render/rd_core.c`
  (`originalPicture`), `port/render/rd_thread.c` (`rd__replay_frame_post`)): the overlay's layers
  collected on the game thread on its host stack, the walk on the render thread, the submit and
  the present on the submit thread; the game's step waits only for the hand-over and, at its next
  renderer call, the picture's reads. The gate runs on the game thread before the post with the
  busy input (`rd__thread_picture_busy`: the posted picture's job not ended, or a submit-thread
  job unfinished) and skips the frame while busy (`port/platform/pace_policy.h`
  (`pace_original_gate`)): the swapchain's lock is held through the driver's present call and the
  next acquire takes it, so a picture posted then would wait for that present inside its reads.
  A keep frame is never skipped; while busy it waits for the picture before and its present first
  (`rd_thread_drain`'s two parts), counted. The replay stays inside the step, as a job the game
  thread waits for, without the gate (tests, tools), with the render thread off, parked or in sync,
  for a picture that waits (a capture, the blended dump, `rd_submit_hold`) and under `[dev]
  original_async = false` (`ICO_RD_ORIGINAL_ASYNC=0`). The pictures' bytes are those of the replay
  inside the step (the same replay, the same submit; `rd_tex`'s `threadOriginal`). The interpolated
  presets' path is not touched. The lines: [DISPLAY.md](DISPLAY.md#pacing) path 1.
- The next frame. At Original the game opens its next frame (`rd_begin_frame`) and records its head
  right after the close, so a picture handed over at the close held the game's whole next tick for
  its walk: with a step of 23 to 30 ms of a 33.3 ms frame and a walk of 34 to 50 ms, 1.3 to 5
  pictures a second with the GPU idle (issue 253). The close now keeps the picture back
  (`rd__picture_held`), and `rd_frame_go`, called by the game's scheduler once the next frame is
  open (`ico2/common/src/main.c`, after `gsb_UpdateGSSystem`), hands it over; the tick then records
  beside the walk. Taking the next frame's slot and its temporary targets waits for the reads alone
  (`rd__texlock_own`); any call that changes what the picture reads hands the picture over first,
  then waits (`rd__texlock_wait`), so changes and pictures keep the game's order. Beside the walk
  the recording writes the open frame alone; a bind that finds its texture (`rdtex_find`) and a
  mesh's draw read what only the game thread writes; a mesh rewritten is copied and written at the
  next wait (`rd_mesh.c`, up to 256 rewrites and 4 MB, past that the call waits). Still waited for:
  a new texture or mesh, a texture store, a render-to-texture block (`rd_block_target`: the water's
  targets), `rd_end_frame` of the next frame for what is left of the walk, and `rd_frame_go` for the
  job before (its fence wait included). The close then comes at the walk's very end when the walk is
  the longer of the two, and the picture's job is not over yet: its list's post, the slot ahead, the
  submit and the present had the whole tick to end in when the tick came after the walk. Asked at
  once, the gate left out every second picture (walk 35 ms, tick 3 ms: 15 a second for 26), so while
  the picture is busy the gate asks again (`RD_GATE_WAIT`, `port/platform/pace_policy.h`
  (`pace_original_ask`)) until its reads ended one tick ago or the step is a period late, whichever is
  first. A frame with time to spare waits longer, for as long as the next close stays on time if the
  reads and the tick take as long again: the
  frame less the longer of the last picture's reads and the tick (`roomNs`). It is for pictures that
  take the GPU a little longer than a frame (38 ms for 33.4) where the present returns at the end of
  the picture before (OpenGL ES): that end comes a few ms after a close, and a frame left out there
  leaves the GPU without work until the next close. On a phone with 38.2 ms of GPU a picture: 23.3 a
  second without this wait, 23.7 with the picture handed over at the close, 25.7 with it, of the 26.2
  the GPU could make. The wait ends as soon as the picture before does. It is not made where a job
  as long as the last ended one (`jobNs`) would end after it: that wait only made the next close late
  (a 66 ms job beside a tick of 20: 15.0 pictures a second, 13.1 with it). A close that used its wait
  up counts as the render thread busy, not as the step late, so a GPU that cannot keep up is named as
  the cause. Nor is it
  made where the GPU stays fed without it (`pace_original_gpu`): the GPU goes on for one picture's time
  after the last job's end, where that job held no GPU work of its own, and if the next close's
  picture reaches the GPU before that ends, a picture shown now would only queue behind it and put an
  older frame on the screen for no more pictures. Without a GPU time or a job's length it waits.
  The cost is latency where a picture takes the GPU a little longer than a frame: a picture that
  would have been left out queues behind the one before. In the model of that phone (its present,
  walk and tick, NTSC), against no wait, what the screen shows is older by about 4 ms at 36 ms of GPU,
  5 at 38.2 and 10 at 42, for 1.3 to 1.4 more pictures a second; by 9 at 45 and 12 at 50 for none, where the next picture and
  the GPU's end nearly meet; from 55 up by nothing. Where the whole job of a picture fits in the frame nothing
  waits and nothing is later. The tick is measured from the frame
  shown before to the close, without the pace's sleeps and the waits for reads. `pace_rate_test`
  (`testOriginalBeside`, `testOriginalGpuBound`) and `rd_next_frame_test` hold the pictures and the game's speed against the
  order before, for walks of 2 to 300 ms and ticks of 3 to 30. A picture that waits (a
  capture, a dump run) or a run without the gate keeps the old order. `rd_next_frame_test` holds
  the bytes and the step's time.
  A display change between two frames hands a kept picture over before it makes a target or runs a
  check (`rd_reset_scene`), and its time, behind the progress screen or not, is a pause to the pace
  (`rd_display_change_take_ns`, `window_change_paused`): the frame closed after it is shown and not
  left out as late, and it is no part of the tick the gate waits by (`rd_display_checks_test`,
  `pace_policy_test`).
  All of this is Original's alone. At 60 and Uncapped the picture's reads include the interpolation,
  which makes meshes of its own on the render thread and, with the mesh registry full, frees game
  meshes not drawn lately, so nothing may be looked up beside them: a texture's hit, a target's view,
  a mesh's draw and rewrite and the sweep of stale meshes wait first and look up after
  (`rd__texlock_first`), as before. Under Original a call that does wait looks up again after it.
  `rd_next_frame_test` holds both by flags, without the clock.
- The window and the slot ahead. A present's job runs the interpolation (reads the retained
  frames), its wait for its frame slot (`rd__wait_frame`: the submit thread's jobs of that slot and
  the GPU's fence of the picture two before; reads nothing the game thread changes), the ring, the
  acquire (reads nothing the game changes: the settings change only with the render thread
  drained), the uploads and the walk (read the textures, meshes and targets), then the present's
  pass and `rd__reads_done`. The fence wait was inside the hand-over: a PowerVR phone at its native size had
  `read waits 76 (1285.7 ms, longest 33.0 ms)` with 7.6-10 ms of reads a picture, the slow replays
  `wait 23.4 (fence 22.9)`. Now a picture handed over ends its job by waiting for the next
  picture's slot (`port/render/rd_thread.c` (`slotAhead`): after `rd__reads_done` and the list's
  post to the submit thread, the slot's submit-thread jobs, `rhi_wait_frame`, the bind groups'
  epoch); the next `rd__wait_frame` takes that slot without waiting (`rd__slot_ahead_take`, true
  once while the current slot is that one; on any other thread after the render thread's drain).
  So the hand-over spans the interpolation, the acquire, the uploads and the walk only, and the
  fence wait overlaps the game's step. The game thread sees nothing new between the reads' end and
  the next picture's: the slot ahead touches only the frame slot (the retained frames are
  immutable once closed, the destroys are deferred to the retire list and `rdtex_frame_tick`'s
  "two frames later"), and a game-thread graphics call waits for that job through the call guard
  as for any job. The same calls are made on the render thread, the slot's wait earlier, so the
  pictures' bytes are unchanged. Not done: with the submit thread on and the frame slots one at a
  time (the wait would be the submit thread's whole job on this picture), for the pictures that
  wait (the vsync lock's, sync, captures), and under `ICO_RD_SLOT_AHEAD=0`; there the picture waits
  inside its reads as before. The acquire stays inside (0.0-0.1 ms in that phone's slow replays; an image
  acquired ahead would be held across the step and across a swapchain change). Where a post finds
  the render thread still in its slot ahead, the post's drain waits for the rest of it (a slot wait,
  the present's cost, which the further-present rules see through the heartbeat: the slot ahead is
  part of the picture's job and of `takes`), not the step's first call. The line at each start:
  `rd: render thread: the next picture's frame slot is waited for at the end of the picture before,
  outside the hand-over (...)` (with `ICO_RD_SLOT_AHEAD=0`: `the next picture waits for its frame
  slot inside its reads (...)`).
- The display's wait ahead. With no submit thread (Direct3D 11, OpenGL) the acquire ran inside the
  hand-over, and on Direct3D 11 the acquire is the waitable swap chain's frame latency wait for room
  in the present queue: the game thread's calls waited through the display as read waits, which the
  vsync lock's step rule does not excuse (it excuses the present's own display wait only,
  `port/platform/pace_policy.c` (`pace_budget_step`)). Issue 126's GTX 750 Ti at the capsule escape:
  `read waits 301 (4238.7 ms)` in 10 s, the slow replay `interp 1.08`, `acquire 10.05`, `walk 2.73`,
  the game step 8.5 ms mean against 1.1-1.7 ms with the replays on the game thread (`docs/port/evidence/perf/analysis.md`
  section 3). Now a picture handed over that presented ends its job, after its submit and present
  (made in that job with no submit thread) and the slot ahead, by making the next acquire's wait
  (`port/render/rd_thread.c` (`roomAhead`), `rhi_wait_present_room`: once a present, the acquire
  after it then does not wait, [RHI.md](RHI.md#direct3d-11)). The game thread's calls go on
  meanwhile; the next post's drain waits for what is left of it, the present's own wait, which
  `present_once` counts as the display's (`rd_submit_waited_ns`), so the lock's excuse applies to
  it as it did before the render thread. The pictures' bytes are unchanged (the same calls, the
  wait earlier). `rd__room_ahead_take` (`rd__present_acquire`) takes the record and counts a picture
  handed over whose acquire found none made where the backend has the wait. Not done: with the
  submit thread on (Vulkan, Direct3D 12: the present is that thread's, after the job), for a picture
  that presented nothing, for the pictures that wait, and under `ICO_RD_ACQUIRE_AHEAD=0` (`[dev]
  acquire_ahead = false`). Vulkan's acquire is the wait itself and OpenGL's acquire makes none (its
  FIFO wait is in the next frame slot's fence, which the slot ahead already waits outside the
  reads): `rhi_wait_present_room` answers false there and nothing changes. The lines: at each start
  `rd: render thread: the next picture's wait for room in the present queue (Direct3D 11's frame
  latency wait) is made at the end of the picture before, after its present, outside the hand-over
  (...)` (with the switch: `the next picture waits for room in the present queue inside its reads
  (...)`); the first such wait on a host `rd: render thread: the display's wait for room in the
  present queue made at the end of a picture, after its present (X ms): ...`; the 10 s line's
  clause below. `pace_loop`'s `testRoomOffGame` models it at 60 Hz (about 14 ms a picture off the
  game thread, the period kept), `rd_tex`'s `threadRoomAhead` checks the threading.
- Further presents held only when a step would miss its period (the step-deadline rule;
  [DISPLAY.md](DISPLAY.md#further-presents-and-the-game-step) has it in words). On the timer path
  a further present of a frame already shown is held when it would make a game step miss its own
  period, not whenever its reads would touch the next step (`port/platform/window_present.c`
  (`rt_further_hold`); `port/platform/pace_policy.h` (`pace_rt_further_ask`,
  `pace_rt_step_miss`)). Posted once the picture in progress is done, its reads may end past the
  next step's due time by the step's slack, `period - (step + 2 ms)`: that step's first renderer
  call waits for them and it still ends inside its period; before a closing step whose step
  between frames waited for no picture, by the frame's, `2 periods - (step + step between + 2 ms)`
  (the frame planned whole, `pace_step_frame_planned`). The render thread's plan
  (`ico_render_thread_plan`) counts a picture posted and not yet taken as in progress from its
  post (`picPending`, `picPostAt`; `pace_rt_plan_since`) and reads the slot ahead with
  `rd_thread_slot_ahead_on`, which answers on any thread. The step after it, behind the next new
  frame's own picture (never held), must also start within its slack, unless it would start as
  late without the further picture. The step is its own time (the window's step less its read
  waits, `rd_thread_read_wait_ns`), estimated by its kind's typical time (`PaceStepTyp`: a decaying
  mean and half its deviation, as the render thread's times are, `PaceRtTyp`), and a step that ended past its
  deadline because of the pictures makes it the whole period for 120 steps (so the reads must end
  by the due time, the rule before), 240 at the next such miss and so on to 1920, halved by 1920
  steps without one. A miss is the pictures' (`pace_step_by_pictures`) when the presents' run past
  the step's start (`pace_step_start_late`: past the later of its due time and the step before's
  end, less 0.5 ms for the pacer's wake and the pump, `PACE_STEP_WAKE_NS`) plus its waits for a
  picture's reads is at least its lateness: without them it would have ended inside its period.
  Every other miss is the game's own (a long step, a load, a pipeline compile, a bug report's
  capture, the disc, or the lateness a long step carries into the next start) and arms nothing,
  since the further presents' plan cannot help it, and arming on every miss kept a phone's
  whole session on the rule before (515-600 steps of every 10 s block planned at the period). The 2
  ms margin (`PACE_RT_STEP_MARGIN_NS`) is what the step's own time does not see: the pump between
  steps, the pacer's wake, the audio callback and other threads taking the game thread's core,
  the present's post (0.1-0.5 ms each in a PowerVR phone's log). The reads are predicted
  from the presents handed over (`PaceRtPipe`): the interpolation (no graphics call), then the
  submit thread's job on the picture before, then the slot fence on the picture two before it
  (`RHI_FRAMES_IN_FLIGHT` 2; the picture before when the presents wait for the GPU, the
  driver's back-pressure), the GPU finishing a picture every GPU span (the window's median), then
  the render thread's own reads (its reads less the fence, submit-thread and acquire waits,
  `rd_thread_take_reads_parts`), and never less than the reads as measured with their waits; the
  estimates are the render thread's (`port/platform/render_thread.c` (`ico_render_thread_plan`):
  after each picture handed over, the reads, the whole job, the present call's wait, the reads of
  its own, the interpolation, `rd_thread_submit_take_job_ns`, each by `pace_rt_estimate`). With
  no GPU time (no timestamps) no fence is predicted and the back-off is what bounds a wrong
  estimate. A new frame's present is never held: every frame is shown. Not under the vsync lock,
  not in `sync` or `off` (the present's cost is the whole picture there), not before the first
  picture handed over. No step and no frame's bytes change: only which in-between pictures are
  made. The rule before (`pace_rt_further_late`: the reads by the next step's due
  time) refused the phone's second picture a frame by about 1 ms (reads 11.5-12.5 ms, a 4.5 ms
  step, 30 presented fps); `pace_loop_test` (`testStepRule`) gives 52-60 there.
- Further presents held while the presents wait. With vsync on and mailbox, or a frame rate cap
  with vsync off (the presents paced by the GPU's time, `pace_budget_paced_mode`), a further
  present is also held, before the rule above, while the render thread's picture in progress has
  run as long as its estimate or longer (`PACE_RT_OVERRUN`: when it ends is not known, so neither
  is the drain of a present posted now: a present blocked, a pipeline compiled in the walk) and
  while the present call's own wait, estimated as the other times (`rd_thread_take_present_ns`:
  rd_submit.c's present time and the submit thread's, the backend's present call and a capture's
  finish), is half a refresh or more (`PACE_RT_BEHIND`, `PACE_RT_BEHIND_DIV`: the display or the
  GPU is behind; one more picture only deepens the GPU's backlog, its present waits as long, and
  the next new frame's present waits for it). A phone's log at a stage change shows why: a
  PowerVR driver's mailbox present blocked 17-34 ms behind 21-35 ms GPU pictures (its fence waits
  0.0 ms: the present call waits for the GPU's earlier pictures), and 511 pictures for 300 frames
  left `slot waits 88 (1003.2 ms), read waits 51 (533.3 ms, longest 16.6 ms)`. Under FIFO a
  present waits for the display by design, so only the step rule holds there. `PACE_RT_BEHIND`
  holds only with the submit thread off (`PaceRtAsk.submitNs` 0 and `submitOn` false, as
  `pace_rt_pipe_behind` reads them): with it on the present's wait blocks the submit thread, not
  the render thread, and the next picture's first graphics call already waits for that job (or,
  with the frame slots apart, for its own slot's fence), which the step rule's pipe predicts.
  Before, the hold read the submit thread's present wait as the render thread's: Android's
  defaults on a 120 Hz screen (vertical sync on, frame rate 60: no vsync lock, a mailbox, the
  paced path) held every further present on the PowerVR phone, whose presents wait half a refresh
  or more in most asks, so it showed about 30 pictures a second for 30 game frames
  ([DISPLAY.md](DISPLAY.md#further-presents-and-the-game-step), `pace_loop_test`
  `testDefaults`).
- Pictures as made with vsync off and the frame rate uncapped (`pace_rt_as_made`: the timer path,
  no FIFO lock, the render thread on). The player expects pictures as fast as they are made, as on
  a PC with vsync off, so neither the [present allowance](DISPLAY_ALLOWANCE.md#the-rule) (kept
  as a measurement: its 10 s part reads `vsync off, uncapped: pictures as made (2 in flight at
  most, the GPU's time would pace them to N.N a step)`) nor `PACE_RT_BEHIND` holds a further
  present there. With the submit thread a blocking present costs the render thread nothing, and
  the GPU's own back-pressure is the limit: the render thread's next picture waits at the slot
  fence (`rd__wait_frame`, at most `RHI_FRAMES_IN_FLIGHT` 2 pictures in flight) or for the submit
  thread inside its reads, which the step rule sees in its prediction. `PACE_RT_OVERRUN` stays:
  the post's drain would hold the game thread for a render-thread job whose end is not known (a
  pipeline compiled in its walk, a present blocked on the render thread with OpenGL or Direct3D
  11), which the fences do not bound. On the PowerVR phone, whose vsync off is a mailbox whose
  present blocks behind the GPU at a door, the block lands on the submit thread and the render
  thread waits for it: the player sees about the GPU's rate (`testStepRule`: 26 ms GPU pictures,
  32 a second of the GPU's 38, the rest held by the step rule), the GPU, not a rule. The
  mailbox's one present a refresh (`pace_present_gap`) stays: the display shows no more. With
  vsync on (the lock, the grid, FIFO, mailbox) and at Frame rate Original nothing changes. The
  window logs the mode's start and end (`window: vsync off, uncapped: pictures between frames as
  the render thread and the GPU make them (2 in flight at most); ...`).
- One picture at a time. A picture waits for the one before it to finish (its wait counted as the
  present's display wait, `rd_submit_waited_ns`). A picture whose capture or blended dump is armed
  (F12, a save state's picture) and every picture while the vsync lock uses the display's timing
  (`rd_submit_hold`) wait for their end. A new frame's present can only wait for the end of the
  picture before it, never for its reads: the frame's close (`rd_end_frame`) already waited for
  those. So that wait is the picture's submit and present call, and on a driver whose present
  blocks behind the GPU's earlier pictures, the GPU's backlog.
- The submit thread (`port/render/rd_submit_thread.h`, `rd_submit_thread.c`, its queue
  `rd_submit_queue.h`). A picture handed over without waiting keeps its last list open at the
  walk's end (`rd__submit_defer`, from `rd__submit_frame` before the reads end; a presenting
  picture's scene list is ended there and its present's own list kept,
  [RENDER.md](RENDER_PERF.md#the-presents-own-list)), and the render thread's job posts it at its end
  (`rd__submit_post_pending`, from `port/render/rd_thread.c` (`runTramp`)): the submit thread ends
  and submits the lists in order and presents the image. The render thread
  is then free for the next picture as soon as its walk ends, and the game thread's next present
  waits for that much only (`rd_present_post`'s drain is the render thread's alone). With
  Vulkan's frame slots apart (`RhiLimits.slotOverlap`: the timeline sync; RHI.md, "Frame slots and
  the submit thread") each job carries its list's slot and the submit thread installs the slot
  guard (`rhi_set_slot_guard`): the render thread's next picture waits only for the jobs of the
  slot its fence wait recycles, the picture two before (`rd__submit_drain` ->
  `rd_thread_submit_wait_slot`), and its recycle, acquire, uploads and walk run while the picture
  before is ended, submitted and presented, every slot call (`rhi_wait_frame`,
  `rhi_begin_commands`, `rhi_create_bind_group`, the buffer maps, the timestamp and occlusion
  reads, `rhi_acquire_backbuffer`) passing the call guard when no job of its slot is queued or
  running. The acquire may come before the present of the picture before when the swapchain has
  an image to spare (one over the surface's minimum, as made: never under the FIFO fallback or FIFO from the start, which ask for the minimum),
  else it waits; a present on the submit thread that finds the swapchain out of date, another size
  or the surface lost leaves the rebuild to the next acquire. Every other call that changes the
  device's state (a texture or a pipeline made or destroyed, a readback, a submit, a rebuild)
  waits for the submit thread as below, so the queue's submits and presents keep their order.
  With Direct3D 12, Vulkan's fence ring or `ICO_RD_SUBMIT_OVERLAP=0` the backend runs on one
  thread at a time: the render thread's next call that changes the device's state (its next
  picture's fence wait, `rd__wait_frame`, comes first) waits for the submit thread (the call
  guard's busy on the render thread is `rd_thread_submit_busy`, its wait
  `rd_thread_submit_drain`), and every other thread's call waits for both; what overlaps the
  submit and the present there is the next picture's interpolation (no graphics call) and the
  game's step (Direct3D 12 keys the frame slot, the acquired image and the submit's counters on one
  frame index, `port/rhi/d3d12/d3d12_cmd.c`). In both modes a slot's command pool is reset only
  after its list was submitted and its fence passed. A list kept open when a call of the render thread's own needs the backend
  before the job ends (a readback, a pipeline) is ended, submitted and presented there first, after
  what the submit thread had (counted as `submitted on the render thread`); the background
  pipelines' step after a picture (`rd__pipe_finish_tick`) waits for the next picture's fence wait
  instead (`rd__submit_pipe_tick`), one picture late. Only a picture handed over without waiting
  and with no capture to finish goes there: the pictures that wait for their end (`sync`,
  `rd_submit_hold`, a capture, the blended dump, `rd__replay_frame`) and the pictures made on the
  game thread (parked, no host) end, submit and present where they are made, as before, so a
  picture's bytes do not change. The queue holds at most two (`RD_SUBMIT_DEPTH`; with the rule
  above one) pictures submitted and not presented, so the GPU's backlog stays the present
  allowance's. A job's submit and present times go into its replay's record when a thread that
  waited for it takes them (`rd__perf_submit_times`, with the present timed apart: the lock, the
  driver's call, the poll, its end; issue 123): the replays line keeps its columns, one
  picture late. The thread runs at SDL's high priority (`RdThreadHost.submitBegin`). OpenGL and
  Direct3D 11 have none (`RhiLimits.singleThreadCommands`); `[dev] submit_thread = false`
  (`ICO_RD_SUBMIT_THREAD=0`, [CONFIG.md](CONFIG.md)) turns it off, for the tests' other arm and for
  issue 123's A/B (the presents on the render thread, one picture fewer queued between the walk
  and the screen, against `[dev] render_thread = off`, everything on the game thread with no slot
  overlap: a present stall whose length or spacing changes with either is in the port's queue of
  pictures, one that does not is below the port); `[dev] render_thread = off` or `sync` has none
  either. Park waits for
  it after the render thread parks (the surface goes after the last present), the stop ends it
  with the host, and the heartbeat counts its job as the last picture's when the render thread has
  none in progress (a present that hangs there ends the run through the GPU hang's path).
- The overlay. The UI's layers of a picture the game thread posts (the popups, photo mode's HUD,
  the touch controls, the frame rate counter: `port/ui/ui_host.c` (`hostOverlay`,
  `hostOverlayTop`)) are collected on the game thread before the post (`port/render/rd_present.c`
  (`rd__overlay_hand_over`)), because their callbacks share port/ui's font state and its glyph
  and strip caches with the game's own text (`port/ui/font.c` (`ui_begin_overlay`)); the
  picture's present draws the batches collected after its deferred text. The callbacks run on
  the render thread only inside a call the game thread waits for (the replay with the
  interpolation off, a movie's present).
- Calls between pictures. `rd__on_host`'s calls (the targets made again, the fog's probe, a
  movie's present, the replay with the interpolation off) run on the render thread with the game
  thread waiting (`rd__render_call`), as do `rd_read_display` (a save's picture, F11's PNG),
  `rd_resize_output` and every replay through `rd__replay_frame`. Every GPU call the game's fiber
  causes therefore moves with no change where it is made. A display change's pipelines are the
  exception: they are made on the game thread, on its host stack, with the render thread idle
  (`port/render/rd_core.c` (`onGameHost`)), because their "Changing the display" screen
  (`rd_set_display_progress`; `port/platform/window_host.c` (`display_progress`)) pumps the
  window's events, which SDL allows on the main thread only, and a background event it takes parks
  the render thread; the screen's pictures are posted to the render thread as any of the game
  thread's, and the pipeline calls wait for it through the call guard (inside a batch, after its
  wait function, `rhi_call_guard_settle`: with OpenGL the context comes back to the game thread
  before the batch's next pipeline).
- The retire list. A GPU texture destroyed on the game thread (`rd_destroy_texture`, a temporary
  target's textures, a depth copy) is destroyed by the render thread at its next job, after the
  submit of the list that may still use it (`rd__retire_texture`).
- One thread in the backend at a time. Any RHI call another thread makes that changes the device's
  state first waits for the render thread (`port/rhi/rhi.h` (`rhi_set_call_guard`);
  `port/rhi/rhi_backend.c` (`RHI_GUARD`)); `rhi_get_stats` then gives the counters as they were
  at the hand-over (`rhi_call_guard_snapshot`). With OpenGL such a call also takes the context
  over (`gl_take`: the render thread lets it go, the calling thread makes it current) and the
  render thread's next job takes it back; the render thread lets it go while parked.
- The counts. `rd_get_stats` gives the record's counts live and the replays' as the render thread
  left them at its last reads' end (`rd__stats_here`, `rd__thread_stats`); `rd_perf`'s records
  and pass tables are taken under a lock; `rd_last_present_info` is behind a sequence lock
  (`port/render/rd_present_info.c`).
- Save states. The pause picture is a deferred answer the state host takes on the game thread
  (`rd_capture_shot_arm`, `rd_capture_shot_take`; `port/game/state_host.c` (`shot_poll`)), read
  without a wait on any thread that draws (`port/render/rd_shot_late.h`); a
  load waits for the render thread before the renderer's textures and meshes go.
- Device loss: `rhi_device_lost` is atomic; `device_lost_quit` waits for the render thread before
  it reads the pass ring and the frames (`port/platform/window_host.c` (`device_lost_quit`)).
- The swapchain's acquire, present and rebuilds hold a lock of their own in each backend
  (`port/rhi/vk/vk_swapchain.c` (`vkr_swap_lock`), `port/rhi/d3d12/d3d12_swapchain.c`
  (`dx_swap_lock`); recursive: a present that rebuilds resizes inside it).
- Start and stop. `ico_window_open` starts the thread after the start-up set, the self-tests and
  their screens; Options > Graphics > Apply stops it before `rd_suspend` and starts it again after
  `rd_resume` (`ico_window_reopen`); `ico_window_close` stops it first. The thread has an 8 MB
  stack (the walk's) and runs at SDL's high priority (`SDL_SetCurrentThreadPriority`), against a
  phone's scheduler moving it to a little core.
- Park. The lifecycle table parks the thread before the GPU idles and the surface goes, and lets it
  go on after the surface is made again on the game thread ([Window lifecycle](PLATFORM.md#window-lifecycle));
  while parked the pictures are made on the game thread as without it.
- The heartbeat. The watchdog's thread reads the picture in progress without a lock
  (`ico_diag_set_render_heartbeat`) and counts one picture that does not finish as it counts a
  wait for the GPU: at the GPU hang limit the run ends through the GPU hang's path
  ([Diagnostics](PLATFORM.md#diagnostics)); not while an effects program is loaded, not for a call between
  pictures, and started again by every pipeline the driver begins or ends.

`[dev] render_thread` (config.toml, or `render_thread` in `ico-pc.ini`) picks it: `auto` (the
default) and `on` run it, `off` makes every picture on the game thread as before, `sync` runs it
with the game thread waiting for each picture (the A/B: the same pictures in the same order as
`off`) (`port/platform/frame_mailbox.c` (`fm_mode_choose`)). In `sync` no picture is handed over:
each is posted as one that waits (`RdThreadHost.sync`), so `rd_submit_async` stays false and the
window paces it by the present's own blocked time, as with the thread off. The start says which:

```
window: render thread: on (interpolation, walk, submit and present off the game thread; [dev] render_thread = off keeps them on it; Vulkan, [dev] render_thread = auto)
window: render thread: on (...; OpenGL, [dev] render_thread = auto; every graphics call on the render thread)
window: render thread: sync (interpolation, walk, submit and present on the render thread, [dev] render_thread = sync: the game thread waits for each picture)
window: render thread: off ([dev] render_thread = off)
rd: submit thread: on (the pictures handed to the render thread are submitted and presented on a thread of their own, Vulkan; [dev] submit_thread = false (ICO_RD_SUBMIT_THREAD=0) keeps them on the render thread)
rd: submit thread: off (this graphics API takes every call on one thread: the render thread submits and presents its pictures)
rd: submit thread: the frame slots apart (the render thread's next picture records while the one before is submitted and presented, and waits only for its own slot's picture two before; ICO_RD_SUBMIT_OVERLAP=0 keeps the submit thread's work and the render thread's graphics calls one at a time)
rd: submit thread: the frame slots one at a time (this graphics API keys its frame slot on one index: the render thread's next picture's first graphics call waits for the submit thread)
rd: submit thread: with Frame rate Original each picture's GPU work may be waited for before its present, outside the swapchain's lock (the next picture walked, acquired and recorded meanwhile, handed over instead of skipped as busy, submitted after that present: the GPU holds one picture at a time): decided from the first 16 Original presents whose driver's call lasts 2.0 ms or more and begins with the picture before's GPU work still running, on where 14 or more of them returned at the end of GPU work (after each such call one wait for the picture before's GPU work, found ended within 1.0 ms: a driver whose present waits for the GPU); shorter calls are only timed, and every 256 timed presents without a verdict the counts start again (a driver whose present returns early keeps the presents as they are); android, issue 179
```

The last only on Android, followed by the first 8 samples' lines and the verdict's line once 16 presents are counted (the device table's `PRESENT_FREE`; `port/render/rd_submit_thread.h` "the
GPU's end first", [PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#issue-179s-judging-lines)).

**One picture on the GPU at a time on Arm's GPUs on Android** (the device table's `ONE_AT_A_TIME`,
row `arm-android`; `port/render/rd_submit_thread.h` "one picture on the GPU at a time"). Every log of
the Mali-G52 with two pictures queued (six releases' logs: four with the present returning at the
picture before's end, two with the ahead order) shows single render passes stalling at 13-44 times
their median, the mean GPU span 87-90 ms against medians of 47-66, where the two logs with one at a
time do not: a correlation, not a proven cause, and the Mali-G52's logs alone. So the rule holds on
Arm's GPUs on Android only; every other device (the other phones' GPUs, Macs through MoltenVK,
Linux arm boards, desktops) keeps the order it had before the rule (no wait at the hand-over, the
ahead order where the verdict is on), where the next picture's vertex work and, on a
Mac, MoltenVK's encode at the submit overlap the picture before's GPU work. Where it holds, the
ahead order is held off (its start line: `the next picture is not submitted ahead this start (one
picture on the GPU at a time on this device, the device table's row arm-android: ...)`), and
without the GPU's end first each job's hand-over to the GPU waits for the picture before's GPU end
(one wait on its submission, woken by that end; its own start line `submit thread: one picture on
the GPU at a time: on (the device table's row arm-android: ...)`), counted alone for the gate; the
verdict's samples keep the order they had. The next picture's CPU work still runs beside the GPU's.
The gate does not skip a frame for a job alone in its present call (`rd_thread_submit_present_alone`,
a mailbox swapchain; a job posted behind it ends that): issue 179's skip kept a picture's reads from
waiting behind a present that held the swapchain's lock while it waited for GPU work; one at a time
no present call has earlier GPU work to wait for, so the call holds the lock for the driver's own
1.5-1.8 ms and the hand-over waits for it on the game thread before it posts. On every device the
10 s line's submit part ends with `; the pictures on the GPU at each hand-over to it: 0 in A, 1 in
B, 2 in C; W waited for the picture before's GPU end first, X ms on average` (`rd__sq_hand_text`;
nothing in a block without one), counted at the submit itself (after the wait where one was made),
then `; N not known (a read of the pictures before that the backend could not answer)` where the
backend cannot tell (the fence sync); W counts only waits the backend made. On an Arm GPU whose backend cannot read the GPU's progress (the fence sync, no timeline
semaphore) the rule is not put in force, and its start line says so: `submit thread: one picture on
the GPU at a time: asked for by the device table's row arm-android: ..., not possible on this
driver: no timeline semaphore (the fence sync ...`; the order there is the one before the rule. The
fence ring's own wait is not used in its place: the ring is the recording thread's state, the frame
slots are never apart without a timeline semaphore, so such a wait would hold the next picture's
acquire and recording behind it (not the rule's order, and no log of such a device shows the stall
the rule answers). The backend's kind tells that apart (`RhiLimits.progressRead`, Vulkan with the
timeline sync): with the timeline sync but the frame slots one at a time (`ICO_VK_SLOT_OVERLAP=0`;
the backend's wait for one picture's end is the slots-apart one) the line reads `not possible this
start: the frame slots one at a time ...`; where it can read the progress but the read fails at the
start (a lost device, the counter's read), the rule is not put in force either and the line reads
`not possible this start: the GPU's progress could not be read at the start (the timeline
semaphore's counter read failed, or the device is lost) ...`. One at a time it reads
`0 in N`; anywhere else two pictures queued show as `1 in`.

the line `rd: submit thread: the render thread's picture waited X ms for frame slot S's picture two
before to be submitted and presented (N such waits so far)` (the first 8, then every 100th), and
its end `rd: submit thread: ended (N pictures ended, submitted and presented there in all; P
pictures of the render thread began while the one before was still being submitted, W waited for
their own slot's picture two before, T ms in all)`. How to read a phone's log with the slots apart:
`the render thread waited for it N times` small (those are the slot waits and the calls that are
not slot calls), `takes` about the reads, and the end's `began while the one before was still
being submitted` near the pictures' count.

Every 10 s block adds the two threads' line: the game thread's mean step and, inside it, its own
cost of closing a frame (`rd_end_frame` after its wait for a picture's reads: the frame's walk for
its end state; `port/render/rd.h` (`rd_frame_close_take`)), its mean pump, its waits for the
render thread (the slot waits: whole pictures, with their time, split by whose: a new frame's
present, a further present's, the rest (a graphics call's, a settings change's, a load's); the
read waits: a change of the renderer's state that waited for a picture's reads, with their time and
the longest, then split by what the render thread was doing as each began: `; the render thread as
each began: the hand-over (the picture not yet begun there) N (X ms), the interpolation N (X ms),
its frame slot's fence N (X ms), the acquire N (X ms), the ring and the uploads N (X ms), the walk
N (X ms)` (`rd_thread_read_waits_text`; the phase set at the hand-over and by `rd__thread_phase`
in `rd__wait_frame`, `rd__present_acquire` and at the walk's start), and the slot ahead's `; the
next picture's frame slot waited for at the end of the one before N times (X ms in all, longest Y
ms), P pictures waited for their slot inside their reads`, and where the backend has a display's
wait to make ahead (Direct3D 11 with no submit thread) the display's share: `; the display's wait for
room in the present queue made at the end of the picture before N times (X ms in all, longest Y ms;
the presents waited for it D times, Z ms, as the display's wait), P pictures waited for it inside
their reads`), then the render thread's CPU time a picture (the replays line's), its share of the
block with no picture to do, its longest wait for one, its longest picture (the heartbeat's
longest gap), and per picture its interpolation, its uploads and walk, its submit and present and
the GPU's and the display's waits inside them, the textures it destroyed for the game thread, and
the further presents the rules above held back, by why (they would have made the step miss its
period, a picture ran past its estimate, the presents waited for the display or the GPU), with the
estimates as the block ends (the reads, of them its own and the interpolation, the rest being its
waits for the GPU and the submit thread (RENDER.md, the render thread), the whole job, the present's wait, the submit thread's part, the step planned), the steps
whose first renderer call waited for a picture's reads (`steps started late by the pictures`, the
longest) and the steps that missed their period (how many the pictures' and how many the game's own,
the latest, and the steps the back-off planned at the whole period after the pictures'), then the
submit thread's clause: its submit and present a picture
(the pictures it finished, the longest), the most pictures queued and running at once, the render
thread's waits for it (its next picture's first graphics call) and the other threads' (a drain),
and the lists the render thread submitted itself (`; submit thread: off` without it). With the
submit thread the render thread's `submit` is that thread's time, and `takes` (the whole picture)
is the render thread's job, which ends with the walk. The line ends with the cores each thread
ran on most (`on cores G:4 (78 %) R:7 (64 %) S:5 (90 %)`: one sample a step on the game thread,
a picture on the render thread, a job on the submit thread, `port/platform/cpu_place.h`) and,
where the cores differ in speed, each thread's share on the slowest ones (`, on the slowest cores
(0-3) G 0 % R 12 % S 3 %`), so a render thread kept on a phone's little cores shows, and on Linux
and Android with each thread's time on a core and waiting for one in the block, from the kernel's
`/proc/self/task/<tid>/schedstat` (`port/platform/thread_stat.h`; the game thread's id taken at
`place_init`, the render and submit threads' at their start; a thread first read in the block
left out until the next): `; ran / waited for a core: game 3.9 s / 0.4 s, render 2.1 s / 1.8 s,
submit 0.0 s / 0.0 s` (once `schedstat not readable (EACCES)` where the system denies it). A
thread that waited for a core about as long as it ran was held off its cores by other threads.
The step's mean opens the line with the game thread's own CPU time inside it (`step 38.4 ms (CPU
12.1 ms of it; closing a frame ...`; `cpu_place_thread_cpu_ns`: `CLOCK_THREAD_CPUTIME_ID`, or
`GetThreadTimes` on Windows, read at the end of one pace and the start of the next; left out where
not known). After the block's lines, and once at the start after the game thread's pin, the
process's threads by the cores they may run on (`cpu_place_threads_format` over
`/proc/self/task/*/comm` and `status`'s `Cpus_allowed_list`: the narrowest set first, `on` the
widest, a repeated name with its count, five names a group then `and N more`; written again only
when the text changed, the first 8 changes then every 100th; Linux and Android only):
`window: threads: 31; kept to cores 6-7: ico_pc (the game thread), ico-render; on 0-7: ico-submit,
mali-cmar-backend, mali-utility-wo, mali-mem-purge, ico-gpu-sysfs and 24 more`. How these decide
issue 179's open questions is in
[ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#issue-179s-lines-what-each-decides). The line:

```
window: game thread: step 3.1 ms (closing a frame 0.4 ms of it, longest 1.2 ms, 300 frames), pump 0.4 ms, slot waits 12 (8.2 ms; 9 (7.9 ms) by a new frame's present, 2 (0.3 ms) by a further present's, 1 other), read waits 290 (610.4 ms, longest 6.9 ms); render thread: CPU 9.3 ms a picture, idle 21 %, waited for a frame 14.2 ms, heartbeat max 13.9 ms (590 pictures); interp 3.8 ms, walk 3.9 ms, submit 2.6 ms, GPU and display waits 1.2 ms a picture; 40 textures destroyed for the game thread; 12 further presents held back (12 would have made the step miss its period, 0 while a picture ran past its estimate, 0 while the presents waited for the display or the GPU; a picture holds the renderer for 4.1 ms (3.6 ms of its own, 3.0 ms of it the interpolation; the rest its waits for the GPU and the submit thread), takes 4.2 ms, its present waits 0.3 ms, the submit thread's part 3.4 ms; the steps planned at 3.9 ms closing a frame and 3.9 ms between frames (their typical time, 0.0 ms of it the margin widened after a miss; 0 long steps of the game's own left out)); steps started late by the pictures: 290 (longest 6.9 ms); steps that missed their period: 0 (0 the pictures', 0 the game's own; latest 0.0 ms past it; 0 steps planned at the whole period after the pictures'); submit thread: 3.4 ms a picture (submit 2.7, present 0.7; 590 pictures, longest 12.6 ms), queue depth max 1, the render thread waited for it 41 times (22.3 ms), the others 3 times (0.4 ms, longest 2.1 ms), 0 submitted on the render thread; on cores G:4 (97 %) R:6 (88 %) S:5 (91 %), on the slowest cores (0-3) G 0 % R 2 % S 1 %
```

The slot waits are the game thread's waits for the render thread to finish everything posted
(`ico_render_thread_drain`): a present's wait for the picture before it (`rd__thread_picture_begin`,
counted as the present's display wait) and a game-thread RHI call's (the call guard's); there is no
ring of frame slots behind them (`RD_FRAME_RING` is 3 and the render thread pins none: it reads the
frames only inside a hand-over the game thread's frame calls wait for). The line splits the
present's share by whose (a new frame's or a further one's) and leaves the rest as `other`. A phone's log at a
stage change (`slot waits 102 (1193.8 ms), read waits 63 (562.3 ms, longest 17.2 ms)` over 596
presents for 300 frames, 9.3 ms of render-thread time a picture) is the pattern the plan removes:
a further present posted late in a step, whose reads ran into the next step and whose end the next
frame's present waited for. A later log's (`slot waits 88 (1003.2 ms)`, `411 further presents
held back`) is the presents waiting for the GPU, which the holds above remove. At a stage change
the slow replay lines name the rest: the one picture that makes the new stage's textures (`upload
13.3`, `71 textures uploaded (7819 KB)`, `71 allocations`; up to 31.1 ms for 80) holds the
renderer that long, once, and a pipeline compiled in the walk the first time a build draws a room
(`rd: slow walk 2213.1 ms (...): pipelines made 2206.5 ms (3)`, read waits `longest 2216.8 ms`)
holds it for the compile: the walk reads the state the step changes, so the step waits for both.

A PowerVR phone's log at a door into a new stage shows what is left once the further presents are held:
`slot waits 119 (1642.7 ms), read waits 75 (741.0 ms, longest 23.6 ms)` for 377 pictures and 300
frames, 356 further presents held, the render thread idle 37 %, its CPU 16.8 ms a picture of which
the present call 7.8 (the replays line's `present 7.82`, `longest present 40.1`) and GPU pictures
of 20-42 ms (`GPU span 22.8 ms`). In play the same phone has 0 and 0: one picture a frame, the
GPU's 26 ms inside the frame's 33 ms, the present 0.7 ms. At the door some GPU pictures take
longer than a frame of the game, the driver's present blocks behind them, and the next new
frame's present waits for that picture's end (a slot wait); the frame's picture then starts late,
and its reads cross the next step's first call that changes the state (a read wait). Neither is
the frame ring: `RD_FRAME_RING` 3 is enough because the frame calls wait for the reads, and a
present that did not wait for the picture before would only move the wait into the next step
(its picture's reads still follow that picture's end): a model of the timer path with the step's
calls a few ms into it gave the same latest step and the same sum of waits either way
(`docs/port/evidence/pacing/doorwait/dw_sim.py`). What would take these waits off the game
thread is state the walk reads in versions of its own, so the step never waits for a picture's
reads:

- the frames: `RD_FRAME_RING` 4 with a pin a slot (the render thread pins the two frames of its
  picture from the post to its reads' end; `rd_begin_frame` waits only on a pinned slot, counted
  as a slot wait): the two being blended, the one just closed whose picture is queued, the one
  recorded; a picture not started when a newer frame closes is replaced by the newer one's (the
  mailbox's latest-wins), so four stay enough;
- the textures: two tables. The game thread's (ids and generations, the CPU pixels, the texture
  cache) is never read by the render thread; each create, update, level change and destroy is
  added to the recording frame's change list (the pixels by reference, copied on the next write
  while a change still holds them); the render thread's table (the GPU objects, their upload
  state, the dirty count, the alpha scan's flags) is its own and takes a frame's list before that
  frame's first picture. The ids stay the game thread's (`texAlloc`'s first free slot), so they
  are the same with the thread off, where the list is taken at once on the game thread;
  `texDirtyCount` is the render thread's alone, which answers the lost-create objection of the
  first try. A GPU object is destroyed once no pinned frame is older than the destroy;
- the VU meshes: the same, a stream version a frame (the interpolation already pairs streams by
  version);
- the decode workers' results and `rdtex_settle` feed the game thread's table only.

That work spans rd_core.c's texture calls, rd_upload.c, rd_tex.c, rd_mesh.c and the walk's
texture reads in rd_replay.c and rd_interp.c (both at their size caps), and is not built yet. The
split slot waits say on the next log how many of a door's waits are a new frame's (the GPU's
backlog) and how many a further present's (the pacing).

`window: render thread: parked (...)` and `window: render thread: goes on` mark a park (the first
16 of each); `window: render thread: a picture handed over was not presented (N so far): taken out
of the block's present count` says a picture `rd_present_post` handed over failed on the render
thread, known at the next present's drain (`rd_thread_failed_presents`; the first 8, then every
100th: the frame rate counter and the vsync lock's slot keep it as presented); at the start `window: cores: 0-3 1.8 GHz, 4-6 2.6 GHz, 7 3.1 GHz; the game thread at nice 0 (not
changed), may run on cores 0-7` gives the cores' top speeds (`cpufreq/cpuinfo_max_freq`, Linux and
Android; `not known` elsewhere), and one line for each of the render and the submit thread says the
high priority it asked for (`SDL_SetCurrentThreadPriority(HIGH)`) and what the kernel then has
(`window: render thread: the high priority granted, nice -10; kept to the faster cores 4-7 ([dev]
big_cores = false leaves the placement to the system); may run on cores 4-7`, or `refused (...)`,
or `placed by the system (only on Android)`). Both threads ask for it: the render thread's next
picture waits on the submit thread; the texture decode workers keep their priority as made and the
background pipeline workers ask for the low one (both run on every core: see below). On Android the two threads keep themselves to the
cores faster than the slowest (`sched_setaffinity`), since a priority alone does not move a thread
off a little core there. Where the fastest speed is one core's alone and other cores are faster
than the slowest (a phone with `0-1 2.2 GHz, 2-6 3.1 GHz, 7 3.8 GHz`, whose log had core 7 used by no thread),
the render thread keeps to that core alone and the submit thread to the other faster ones
(`cpu_place_split`): the render thread's 14-20 ms of CPU a picture is the ceiling the step rule
plans by, and the prime core's clock is 20 % above the next. With two fastest cores or more, or the
fastest the only one above the slowest, both keep to the faster cores as before; the game thread
is left to the system. The cores line then ends `; the render thread to the fastest core 7 alone,
the submit thread to the next faster cores 2-6, the game thread left to the system`, and the
threads' lines say `kept to the fastest core 7 alone` and `kept to the next faster cores 2-6`.
A pin is judged by the cores read back after it (`cpu_place_pin_checked`, `CpuPinResult`), not by
the call's answer: that phone's kernel said yes to core 7 alone and kept the render thread to 2-7
in 20 of 25 starts (why is not known from the code: a vendor's scheduler hook on
`sched_setaffinity` the likely one). The start then keeps it to the faster cores and says so:
`could not be kept to the fastest core 7 alone: the system said yes and keeps it to cores 2-7;
kept to the faster cores 2-7 instead` (a refused call names its errno). The keeper asks again
after the start, at a 3D scene, focus, a return and every 10 s, and gives the game thread a fast
core of its own (`cpu_keep.h`, the log thread's tick; `[dev] big_cores = false` turns it off with
the rest): the starts that kept core 7 ran the old bridge evenly at 67-71 fps, the others at 48-59
with back-offs ([the lines](ANDROID_DIAGNOSTICS.md#the-threads-cores-after-the-start)).
While the game is stuck at one picture a tick (a second at one a tick behind the step rule with a
picture's CPU at 1.25 times the blocks' median or more) the keeper lets those single-core pins go:
the render, game and submit threads on every allowed faster core, every other thread on every
allowed core, no ideal asked and no 10 s retry (`cpu_keep_release`, the `RELEASED` sets); after 10
judged seconds without one a tick it takes them again, the ideal asked first (`pin_release.c`,
driven by `window_clock_trap.c` at each second's close, the wish an atomic in `render_thread.c`
the keeper's next tick reads). The owner's Pixel fell into such stretches with the render thread on
core 7 alone and on core 6 alone, all three clusters' clocks low, and Android's guidance is that
a game should not set its threads' cores; the pin's measured gain (core 7 alone against 2-7) is
why it is let go only in that state, so one log compares the two
([the lines](ANDROID_DIAGNOSTICS.md#one-picture-a-tick-and-the-worst-second-the-owners-pixel)).
The few-cores rule keeps its pins.
With exactly two cores faster than the slowest (a Helio G85: `0-5 1.8 GHz, 6-7 2.0 GHz`, whose
game thread, saturated, ran on the slow cores in 15-62 % of the samples while the render and
submit threads held both fast ones) the game thread and the render thread both keep to those two
cores and the submit thread is not kept to any (`cpu_place_plan`, `CPU_PLAN_TWO_FAST`); with one
faster core the render thread keeps to it alone and the other two are left to the system. A start
line says which: `window: big cores: 2 fast of 8: game and render threads on them (6-7), the submit
thread free; the game thread kept` (or `NOT kept: the system keeps it to cores ...`, or the
refused call's errno); with three or more the line reads `big cores: N fast of M: render and submit
threads on them, the game thread free`. That is the start's placement; from the log thread's first
tick the keeper's few-cores rule takes over on such phones (`cpu_keep_few`): the render thread on
the best faster core alone, the game thread on the other alone (with one faster core, on every core
as before), and the submit thread and every other thread of the process on the slow cores, the
audio and driver threads included, which the log thread moves off the two cores once a second
when it finds them there (`cpu_keep_held`, `cpu_place_sweep`;
[the lines](ANDROID_DIAGNOSTICS.md#the-threads-cores-after-the-start)). A new thread starts with the cores of the thread that
makes it (pthread_create(3): it "inherits ... CPU affinity mask"; bionic's `pthread_create` goes
through clone(2), which copies it the same way), so a pin on the game thread would hold the
submit thread and every worker the game thread makes afterwards to the same two cores, and a pin
on the render thread (alone on a prime core) every worker it makes to that one core. Before any
pin the game thread keeps the process's cores (`cpu_place_keep_free`), and every thread the rule
leaves free puts itself back on them at its entry (`cpu_place_thread_free`): every
`ico_thread_create` thread in `ico_thread.c` (the submit thread, the texture decode pool, the
save-state writers, the achievements writer, the disc reader), the RHI's threads through
`rhi_set_thread_begin` (Vulkan's pipeline workers and present-wait thread, OpenGL's compile
thread), and the SDL-made pack loader, texture export, backup, GPU sysfs sampler and driver
install threads. The start line says it: `window: big cores: kept to the faster cores: the game
and the render thread; every other thread the game makes runs on every core it may (0-7)`; the
submit thread's line under the two-core rule reads `free (the game and render threads have the
two faster cores): on the process's cores 0-7`; the 10 s line's cores part ends `, threads put
back on every core N (M could not be)`, and a failed reset says `cpu: a worker thread could not
be put back on cores ...` (the first 8, then every 100th). The 10 s line's cores per thread are
unchanged.
`[dev] big_cores = false` leaves them where the system puts them. It is a
diagnostic escape, not a performance switch; `window: render thread: the game thread took the OpenGL context for its own calls (N
times; ...)` (the first 8, then every 100th) counts OpenGL's take-overs, and `... could not be
made current on the render|game thread (...)` a failed one.

The replay tool runs the same jobs on a thread of the renderer's own, without SDL
(`rd_replay_tool --render-thread off|sync|on`; `rd_thread_local_start`), for the `rd_thread_ab`
test.

## Reads longer than a step

Issue 248. The step after a hand-over waits at its first
renderer call for the picture's reads (texLock), so a walk longer than a step makes that step
late by about the walk. Vulkan's walk only records commands (2.6 ms of a 142 ms picture on
llvmpipe), but an OpenGL driver may do the GPU's work inside the walk's own calls: on llvmpipe
the walk was the whole picture (139.4 ms of 141.9 in the issue's log, 2 cores, X11), each step
after a hand-over 128-219 ms late, past `RESYNC_NS`, and each dropped lag was game time lost:
6.4 game fps at 5.9 pictures a second, where Vulkan on the same machine kept 30.0 at 6.1 (60
resyncs dropping 7918 ms a 10 s block). The lag a step's wait for a picture's reads left is now
owed, not dropped: each pace passes the game thread's read waits since the last one
(`rd_thread_read_wait_ns`) and a picture's typical reads (the render thread's estimate) to
`pace_owed_resync` (`port/platform/pace_policy.h`), which drops a lag only when it is over the
limit and the owed part together; the steps behind then skip their pictures by the
late arm and run the lag off, so the game keeps its rate and the pictures come about `1000 /
(walk + present + a frame interval)` a second. A wait over twice the typical reads (a pipeline
made inside the walk, a stage's textures, the first pictures after a Graphics API switch, before
any picture is timed) owes nothing and its lag is dropped as before; the owed part never exceeds
the lag nor one picture's reads (the longest waited for since the lag was last within the limit, or
the typical ones), and a step on time
owes nothing. Without that bound, and with the late skip leaving out every second frame at most, the
frame rates over Original owed up to 18 s on the same kind of machine (issue 243;
[Pictures longer than a game frame](DISPLAY.md#pictures-longer-than-a-game-frame)). The same rule holds on the timer path (`RESYNC_NS`) and
under the vsync lock (`PACE_LOCK_DEBT_VSYNCS` periods, `PaceLock.owed`). Its count is in the
10 s line's `N resyncs dropping D ms (K kept: behind by the pictures' reads, at most X ms over the
limit, run off, not dropped)`. A step still waits for its picture's reads, so where they pass the
audio's 120 ms lead the sound pauses for the rest at each picture
([AUDIO.md](AUDIO.md#the-outputs-clock)): on llvmpipe at 2 cores with OpenGL ES and 200 to 300 ms
reads, 3 to 5.5 s of silence a 10 s block, where the rule before left 8 to 9 s (the game at 4 fps
held the sound back with it). `pace_rate_test`
(`testOriginalSlowReads`) holds it: walks of 20 to 300 ms with a 20 ms present, PAL and NTSC,
the game at its rate within 0.5 % with no lag dropped and the pictures at least 0.9 of `1000 /
(walk + present + a frame)`; the rule before held the game under 0.6 of its rate from 139 ms
(11.2 of 29.97 at NTSC), and a single 3 s stall is still dropped.

What the step waits for there (issue 243: 2 cores, the title menu on OpenGL at Frame rate Original):
the read wait is the walk, block by block (133 to 191 ms each against a walk of 133 to 190), and 1.1
to 3.4 s of a 10 s block are silent; in play the walk is 95 to 115 ms and 0 to 0.9 s are. Vulkan's
walk of 6 to 8 ms leaves an 8 ms read wait and no silence at 155 to 240 ms a picture, since lavapipe
draws on its queue's thread. Where an OpenGL walk's time goes was measured on llvmpipe (Mesa 25.0.7,
two cores, a committed fixture of 222 draws and 21 passes, about 160 ms a picture): 90 to 110 ms
inside the draw calls and 25 to 40 in the clears, of which the thread's own CPU time is 57 ms (the
vertices and the binning run on the calling thread, the rest is the driver waiting inside the call
for its rasterizer), and 13 to 16 ms in the two `glFinish` of the read order (`gl_read_order`).
Leaving those two out saves nothing: the copy after them waits as long in `glReadPixels`. Mesa's own
command thread (`mesa_glthread=true`) changed none of it. So the wait is not for something the step
could do without in the walk's order: the walk reads the renderer's state between draws that block.
Ending it needs the OpenGL backend's commands recorded in the walk and issued after the state is
given back, as Vulkan's are, with every upload and buffer the calls read kept until then. A longer
lead would only delay the sound effects.

The pacing it changes is [DISPLAY.md](DISPLAY.md#pacing)'s (Frame rate Original, item 1; the timer
path; the vsync lock's resync).
