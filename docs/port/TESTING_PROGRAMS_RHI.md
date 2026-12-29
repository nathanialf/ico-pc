# Test programs: port/rhi/test

The graphics layer's test programs (the RHI, `port/rhi`), one entry each: what it checks and its
ctest names. This is the `port/rhi/test` section of [TESTING_PROGRAMS.md](TESTING_PROGRAMS.md) in a
file of its own (the repo keeps every file under 256 KiB); the entries read as that page's do
([Reading the entries](TESTING_PROGRAMS.md#reading-the-entries)). The framework, labels, shards and
the suites per backend are [TESTING.md](TESTING.md)'s.

- `rhi_test_common.c` (every backend's run, after the `rhi_create_pipelines` batch): the same eight descriptions through `rhi_create_pipelines_begin` with 2 threads at low priority and `rhi_create_pipelines_end` not waited until it is done: on Vulkan the seven made, the uncreatable one alone failed (time 0), on 1 or 2 threads, ids none of the batch's pipelines has; on the other backends NULL and an end of NULL false.
- `rhi_test_common.c` (every backend's run): the thread submit cell (`threadSubmitCell`): a
  list recorded on the test's thread and ended and submitted on another reads back byte for byte
  as the same list submitted on the test's thread, and the readback after it waited for the other
  thread through the call guard (`rhi_set_call_guard`); skipped where the backend takes every call
  on one thread (OpenGL, Direct3D 11). Its sibling for the submit thread (`threadRecordCell`):
  the list recorded on a thread A, ended and submitted on a thread B, read back on the test's
  thread equal row by row to the same list made there and to the fill rule's squares, the readback
  waiting for B through the guard. The frame slots apart (`threadSlotsCell`, after it): a list of
  one slot ended and submitted on a thread B while the test's thread recycles the other slot,
  begins its list there and records it (B ends once that list has begun), with a test slot guard
  (`rhi_set_slot_guard`) freeing the test thread's slot calls while B's job is of the other slot:
  no guard wait while recycling, recording and ending the second list (the end is a slot call),
  one at its submit, and both targets
  equal row by row to the same two lists made one after the other and to their squares (red and
  green, and a blue one); skipped where the slots are not apart (`thread slots cell skipped`:
  Direct3D 12, OpenGL, Direct3D 11, and Vulkan's fence ring: `ICO_VK_FAKE_API=1.0`, `1.0bare` and
  `1.1`, which hide the timeline semaphores). The validation layers' thread checks see the two threads' use
  of the two slots' command pools and the queue (`rhi_vk`).
- `rhi_vk_test.c`: the exact-texel RHI checks on Vulkan, a hazard cell, the render-area check (a
  pass larger than its attachments clamped with no validation error, `passAreaCell`), a pass with
  a render area inside its target (`renderAreaCell`, under every switch: on a 16x16 target cleared
  blue, a pass loaded with the area (4, 6) 5x3 draws a quad over the whole target in red after a
  scissor set to the whole target, and a third with the area (10, 0) cut to 6x2 clears to green:
  15 red and 12 green texels, every other one still blue, no validation message; the specification
  applies the load and store operations inside the render area only), the
  pipeline cache file, and the pipeline pool filled: `RHI_PIPELINE_POOL_MAX` pipelines alive at
  once, none refused, the 1025th and the last drawn with, one more refused and counted
  (`poolCell`, once, not under the fake switches) (`rhi_vk`, `rhi_vk_nodual`, `rhi_vk_d24s8`,
  `rhi_vk_mali`); the occlusion queries (`occlusionCell`, under every switch: on an 8x8 target with
  the depth cleared to 0 and GEQUAL with writes, a quad at 0.5, the same quad behind it at 0.25 and
  in front at 0.75 count 64, 0 and 64 samples, read once the slot is recycled; a begin outside a
  pass dropped, the read saying 3 indices; two frames, the first making and resetting the pool at
  its first begin, the second resetting it in the slot's first list; a frame without queries reads
  none; then again under `ICO_VK_DEPTH_ALWAYS=1`: 64, 64, 64; then with the pools made
  beforehand for 4 queries (`rhi_occlusion_prepare`, twice): the same counts, and a query past the
  4 dropped, not read); the adapter cell (`adapterCell`: `rhi_set_adapter_wanted` with a name no device
  has still starts, on the device a plain start picks, one `rhi_adapter_list` entry current and
  automatic; the plain start's own name picks it again; NULL is automatic); the clock cell
  (`clockCell`, issue 123, `rhi_read_timestamp_clock`: a slot's second use with its first list
  held on the host 150 ms by `vkr_test_hold_next_submit`, so the recycle's wait blocks: the trace
  (on lavapipe one point after the work, the use's own; a driver whose query read does not wait,
  the previous use's stale stamps first and the still stretch theirs), no second run, two
  submissions and their times, both stamps, the calibrated pair after the wait with stamp 0 placed
  after the release; on the fence path no hold, the rest checked); the range cell (`rangeCell`,
  `port/rhi/vk/vk_range.c`: no indexed draw or copy of the cells before it past its resource, and
  each check at the edge and one past it, 16- and 32-bit indices, buffer copies without wrap,
  texture regions and mips, a copy's buffer rows, BC1 blocks); the sync cell (`syncCell`) checks the fence ring under `ICO_VK_FAKE_API=1.1`
  and `1.0`, and under `1.0` the device's version (1.0), the `VkRenderPass` path and the UINT
  views' usage structure (`VK_KHR_maintenance2`) (`rhi_vk_vk11`, `rhi_vk_vk10`); under `1.0bare` (a
  1.0 loader without `VK_KHR_get_physical_device_properties2`, review finding 5) the same, the device
  made with no extended queries (`rhi_vk_vk10bare`); the D32F cell (`d32fCell`) checks
  `RhiLimits.depth32Attachment` against `ICO_VK_FAKE_NO_D32F_ATTACHMENT` (`rhi_vk_vk10_nod32f`).
  Every run ends with the vertex stores' cell (`rhi_test_stores.c`, `rhi_test_vertex_stores`; alone
  with the argument `stores`: `rhi_vk_stores`, `rhi_vk_stores_vk11` under `ICO_VK_FAKE_API=1.1`,
  `rhi_vk_stores_global` under `ICO_VK_GLOBAL_BARRIERS=1`): 64 points of `vs_store` (each writes
  its four words at its element) through a pipeline with no fragment shader, no target and
  `noRaster`, in a pass without attachments, inside `rhi_cmd_buffer_store_begin` / `_end`; a copy
  over the buffer, the stores again, a copy out to a readback buffer, every word read back, no
  validation message (synchronisation validation on); 77 where the device reports no
  vertex stores, after checking that the bracket refuses (`rhi_vk_nostores`, the argument
  `nostores` under `ICO_VK_FAKE_NO_VERTEX_STORES=1`, passes only on that refusal). Then the
  compute stores' cell (`rhi_test_compute.c`, `rhi_test_compute_stores`; the VU record's
  dispatches, issue 179; alone with the argument `compute`: `rhi_vk_compute`, `_vk11`
  (`ICO_VK_FAKE_API=1.1`), `_global` (`ICO_VK_GLOBAL_BARRIERS=1`), `_novs` (no vertex stores: the
  dispatches alone, as on the Mali-G52)): one group of 64 invocations of `cs_store` (`vs_store`'s
  words) through a compute pipeline (`RhiPipelineDesc.compute`) inside
  `rhi_cmd_buffer_compute_begin` / `_end`, over a copy's fill, a fill again and a second dispatch,
  a copy out, every word read back, the dispatches counted (`RhiStats.dispatches`); with vertex
  stores too, the bind-point rule: one layout (u0 to the vertex and compute stages), a store draw
  into A, a dispatch into B, A refilled, a store draw into B: B holds the stores and A the fill
  (a bind cache that skipped B's second bind would leave the graphics bind point on A); no
  validation message; 77 where the device reports no compute stores, after checking that the
  bracket refuses, a dispatch counts nothing and a reason is given (`rhi_vk_nocompute`, the
  argument `nocompute` under `ICO_VK_FAKE_NO_COMPUTE_STORES=1`, passes only on that refusal).
  Then the buffer barriers' scopes (`rhi_vk_scope.c`, `rhi_vk_scope_cell`; issue 179; alone with
  the argument `scopes`: `rhi_vk_scopes`, `_vk11` (`ICO_VK_FAKE_API=1.1`, label vk11), `_global`
  (`ICO_VK_GLOBAL_BARRIERS=1`), `_novs` (no vertex stores), each with the layer's shader access
  analysis on, `VK_KHRONOS_VALIDATION_SYNCVAL_SHADER_ACCESSES_HEURISTIC=true`: without it the
  synchronisation checks see no shader's buffer read; every `rhi_vk*` and
  `rhi_native*` run has it): eight lists, each submitted and waited for,
  counted by `RhiStats.fragmentHolds` (the barriers whose first scope holds fragment work and whose
  second the vertex, compute or copy stages): "a picture" (a mesh upload into an index and storage
  buffer, the record's dispatch and store pass in their brackets, a colour pass, a texture upload),
  then "the next picture" (the same: 0 holds), a texture upload over the sampled texture (1), the
  record's held-back end with a transition out of `SHADER_READ` before a pass (1, 0 under the
  global barriers), a texture upload over the sampled texture, a mesh upload and the record, then
  in the same list the mesh upload, the record and the texture upload (the texture's hold recorded
  before the record in the old order, 1, none in the renderer's order, 0;
  `port/render/rd_upload_late.h`), a fragment shader that declares a storage buffer made (`rhi_vk_ps_storage.h`)
  and the upload and dispatch again (2: the copy and the bracket now wait for fragment work), a
  draw whose fragment shader reads the arena and a copy over it (1, no write after read), the
  record read back word for word; no validation message. `ICO_TEST_SCOPE_WANT` (`wide` or
  `narrow`) names the scopes the device must run (`RhiLimits.wideBarriers`, `port/rhi/rhi_tile_rule.h`;
  `rhi_vk_scopes`: narrow, lavapipe is not a tile-based phone GPU); under the wide ones (issues 179
  and 211) every list holds fragment work (the next picture's at least 2: the opening barrier's
  colour output reaching the transfer stage, the mesh upload's wait naming the fragment stage), the
  same lists clean under the synchronisation checks and the record read back word for word:
  `rhi_vk_scopes_arm` on Arm's phone GPU faked (`ICO_VK_FAKE_VENDOR=0x13B5`: the tile rule),
  `rhi_vk_scopes_wide` the wide scopes faked on lavapipe (`ICO_VK_FAKE_SCOPES=wide`, a test-only
  switch), `rhi_vk_scopes_arm_narrow` Arm faked with the narrow scopes faked
  (`ICO_VK_FAKE_SCOPES=narrow`: the override rules, the narrow counts), and `rhi_vk_scopes_mac`
  MoltenVK faked off iOS (`ICO_VK_FAKE_LIMITS=moltenvk`: a Mac, narrow); the device table's
  `NARROW_SCOPES`: `rhi_vk_scopes_powervr` Imagination's phone GPU faked
  (`ICO_VK_FAKE_VENDOR=0x1010`: narrow, the next picture's list holding no fragment work),
  `rhi_vk_scopes_powervr_loss` the same after a lost start (`ICO_LOSS_ROW=1`: wide) and
  `rhi_vk_scopes_qualcomm` Qualcomm's phone GPU faked (`ICO_VK_FAKE_VENDOR=0x5143`: wide). Every one but the global
  run then traces three lists' barriers (`rhi_vk.h` `vkr_test_barrier_trace`) and checks them field
  for field: a mesh upload alone (the wide scopes: exactly the opening barrier, the copy's wait,
  its visibility and the closing barrier, each with the masks of the release before the narrowing), a texture copied into the
  arena (the copy's wait the shader stages and vertex input alone, no transfer stage, no memory
  barrier), and texture copy, buffer copy, texture copy (the second's barrier with a buffer barrier:
  the hazard record kept; narrow: none); the narrow runs the narrow closing barrier. `rhi_vk_offer` (the same `clock` run, passing on the device start's `rhi_vk: offered (read only, nothing enabled for it): calibrated time domains ...; global queue priority ... offered` line, issue 123). `rhi_vk_pipeline_stats` (the same run, passing on the device start's `rhi_vk: pipeline statistics: offered|not offered (read only, nothing enabled` line, issue 179). `rhi_vk_offer_timing` (the same run, passing on that line's `display timing: VK_GOOGLE_display_timing yes|no, VK_EXT_present_timing yes|no, VK_KHR_present_id yes|no, VK_KHR_present_wait yes|no` clause: nothing enabled for them). `rhi_vk_clock_arm` (the argument `clock`: the clock cell alone) on Arm faked with
  `ICO_TEST_POLLED_WANT=0`: the single wait, a held wait of 150 ms with no trace point, no
  calibrated pair and no fall (`RhiLimits.polledWait` false); every other run asserts the polled
  wait's trace as before. `rhi_vk_budget` and `rhi_vk_budget_phone` (the argument `budget`):
  `rhi_get_stats`' video memory read twice (`VK_EXT_memory_budget`): the free part the budget less
  the use, never above the budget, the two reads in a moment equal; on Arm's phone GPU faked
  (`ICO_TEST_BUDGET_WANT=0`) all three 0 (not asked).
  Then a pass's own colour read in it with a depth target bound (`rhi_vk_subpass.c`,
  `rhi_vk_subpass_cell`; issue 179; alone with the argument `subpass`, each with the shader access
  analysis on: `rhi_vk_subpass` through dynamic rendering's local read, `_vk11`
  (`ICO_VK_FAKE_API=1.1`), `_vk10` (`=1.0` with `ICO_VK_FAKE_NO_DYNAMIC=1`, label vk10) and
  `_mali_vk11` (with `ICO_VK_FAKE_LIMITS=mali`) through the `VkRenderPass` path's subpass read
  ([RHI.md](RHI.md#local-read)), each with `ICO_VK_SUBPASS_READ=1` (the read is an experiment, off
  by default); `_vk11_off` the 1.1 profile as shipped (the read off, no local read, the cell not
  run); `_legacy` (`ICO_VK_LEGACY_PASSES=1`: the Intel row's path, no subpass read, the cell not
  run) and `_legacy_on` (with `ICO_VK_SUBPASS_READ=1`); `ICO_TEST_SUBPASS_WANT=1` / `0` makes the
  cell fail unless the read is on / off as the row says; labels vk11 for the 1.1 rows): a 16x16
  RGBA8 target cleared, then in a pass with a D32F_S8 depth a draw of A
  over the left half, the COLOR barrier, a draw through `ps_subpass` over all of it (the GS LERP of
  its colour over the colour it reads), the BACK barrier, a draw over the bottom rows; a
  colour-only readable pass with a COLOR barrier (skipped and counted on the subpass read); a
  second RGBA8 target made without the input usage drawn with the same pipeline and the depth.
  Every texel exact, the subpass read's counts (2 passes with it, 1 barrier skipped, 0 misfits),
  no validation message. Without the self-dependency the layer reports
  `VUID-vkCmdPipelineBarrier-None-07889` (checked by hand).
  Then the driver's recording time (`rhi_vk_drvtime.c`, `rhi_vk_drvtime_cell`; alone with the
  argument `drivertime`: `rhi_vk_driver_time` through dynamic rendering, `_mali_vk11`
  (`ICO_VK_FAKE_API=1.1` with `ICO_VK_FAKE_LIMITS=mali`, label vk11) through `VkRenderPass`
  objects; [RHI.md](RHI.md#the-drivers-recording-time)): 25 pictures, each one list of a barrier,
  a pass over a 16x16 target, three empty descriptor sets and ten draws through two pipelines in
  turn. The first picture after the device's start is timed (one of one seen, 16 timer spans) and
  its calls by kind are the backend's own counts of it: the draws `RhiStats.draws`, the pipeline
  binds `pipelineBinds`, two pass calls a render pass, the set calls at most `bindGroupBinds` (one
  at least), a barrier at least, some time; its list's end on the timing thread adds the closing
  barrier. Pictures 2-8 are not timed (no call counted, each seen); picture 9 is, and its list
  ended and submitted on another thread adds nothing; picture 17 under the tests' mutation
  (`vkr_test_drv_drop(RHI_DRV_DRAW)`: the draws made, not counted) fails the same check, and
  picture 25 with it off passes it; the target reads back drawn; no validation message.
- `rhi_d3d12_test.c`: the same checks on D3D12, a Windows GUI program that writes a log and shows
  a message box (`rhi_d3d12`).
- `rhi_d3d11_test.c`: the same checks on Direct3D 11 (WARP; WARP again with
  `ICO_D3D11_FAKE_NO_PARTIAL_CB=1`, the upload buffers' constant buffers mapped as on a device
  without partial constant buffer updates; the upload ring's written mark on WARP, where a submit
  must write exactly the bytes under the mark that its copy reads, 4096 of 8192, then 1024 in the
  next frame, 2064 for marks 512, 2050 and 1000 in one frame, and all 8192 of a buffer never noted,
  each read back byte for byte; the video memory fields of `RhiStats` on WARP: a budget, no more
  to reserve than the budget, two reads inside 250 ms equal; the hardware adapter, the swapchain on
  a hidden window, after each present the frame latency wait made ahead of the acquire
  (`rhi_wait_present_room`) asked twice with the same answer and false with a backbuffer acquired,
  Vulkan for comparison), the cells' shaders compiled at run time from
  `rhi_test_hlsl.h`; a Windows GUI program that writes `rhi_d3d11_test.log` and shows a message box
  (`rhi_d3d11`, registered on a native Windows build only). The `win-x64` and `win-x64-clang`
  cross builds build it; CI's `windows` job runs it with `--console` on WARP
  ([below](TESTING.md#the-render-suite-on-direct3d-11-warp)).
- `rhi_test_common.c` (every backend's run, after the dynamic state cell): the bind cache cell
  (`bindCacheCell`, [RHI.md](RHI.md#the-bind-cache)): one list recorded twice, every bind once and
  then each bind and state set three times in a row; the pictures equal and exact, the recorded
  pipeline and bind group binds equal, and the second run's `RhiStats` skips exactly 6 pipeline, 8
  bind group and 16 state more (two for each repeated call); a group bound again at another
  dynamic offset draws that offset's value (not skipped), a second pass binding the first pass's
  texture group draws the texture (Direct3D 11 unbinds shader resources at a pass's start), and a
  pipeline destroyed inside the list with a new one made in its pool slot (same index, new id)
  draws with the new one's write mask, not the old one's (`rhi_vk` and its variants, `rhi_gl`,
  `rhi_gl_nodual`, `rhi_d3d12`, `rhi_d3d11`; the line `<label>: bind cache cell passed`). The
  dynamic state cell's two repeats count every command of their groups in `stateSetsSkipped`.
  `rhi_vk_nobindcache` and `rhi_gl_nobindcache` run the same cells under `ICO_RHI_BIND_CACHE=0`
  (the bind cache off, [RHI.md](RHI.md#the-bind-cache)): the bind cache cell then wants no skip,
  the repeats' pipeline binds recorded (6 more) and the group binds the same, the same exact
  pictures; the dynamic state cell's repeats send every command again (none counted) and the
  dual-source leftover cell counts 3 commands and no leftover. `rhi_vk_serial` runs them under
  `ICO_VK_FAKE_SERIAL=1` (one compile at a time, issue 188): `RhiLimits.serialPipelines` set, the
  batch and the background set on one thread each, and a pipeline made on the test's thread while
  the background set compiles (the lock taken by both).
- `rhi_d3d12_plan_test.c`: the D3D12 backend's state and barrier bookkeeping on the CPU
  (`rhi_d3d12_plan`), with the external-compute cases (the storage grant by format, the capability
  answer, what the external end puts back).
- `rhi_native_test.c`: `rhi_native.h` on Vulkan (lavapipe): the device handles, textures granted
  storage, the storage barriers, the external begin/end bracket and a two-pass picture identical
  with and without it, and the FidelityFX extensions (`RhiComputeCaps.externalExts`: true on a
  Vulkan 1.2 device in an `ICO_FFX` build, false without the upscaler) (`rhi_native`; exit 77 without
  a device). `rhi_test_native.c` runs inside the
  common cells of every backend: the handles where offered, "not offered" on Direct3D 11 and OpenGL.
- `rhi_d3d11_shader_plan_test.c`: the Direct3D 11 backend's shader route on the CPU
  (`port/rhi/d3d11/d3d11_shader.c`): the macros text and its malformed forms, the include lookup,
  the flat-register rule on hand-made sources, on `rhi_test_hlsl.h` (which must equal
  `rhi_test.hlsl`: run `gen_shaders.sh` after editing it) and on the game's sources (the embedded
  ones, else `port/shaders` read from the source tree), the cache key's inputs and its distinctness
  over the shader table, the cache file's round trip in a folder of the build directory and the
  wrong key, changed byte, short, long and non-DXBC files it refuses, the failure log's limit and
  the counters (`rhi_d3d11_shader_plan`). The compile itself runs only on Windows; the
  `shaders_d3d11_check` build target is the build hosts' check of the D3D11 preprocessing
  ([SHADERS.md](SHADERS.md#direct3d-11-run-time-compile)).
- `rhi_gl_test.c`: the same checks on OpenGL with the driver's debug output on (any error or
  undefined-behaviour message fails), then the copies the cells do not make (a colour region into a
  device buffer the vertex stage reads and on into a readback buffer, a D32F_S8 depth as floats, an
  RGBA32_UINT target as words, each at a row pitch wider than the region; a target made after one
  whose framebuffer was dropped) and six swapchain frames on an SDL offscreen window with a resize
  (`rhi_gl`, and `rhi_gl_nodual` under `ICO_GL_FAKE_NO_DUAL=1`). ctest runs both on Mesa's llvmpipe
  (`LIBGL_ALWAYS_SOFTWARE=1`, `SDL_VIDEO_DRIVER=offscreen`); they skip (77) without an OpenGL
  context. On llvmpipe the destination-read cells skip (no fragment shader interlock; GLSL has no
  attachment read). `rhi_gl_stores` (the argument `stores`) is `rhi_vk_stores`' twin: it skips (77)
  while the OpenGL backend reports no vertex stores, having checked that its bracket refuses;
  `rhi_gl_compute` (the argument `compute`) is `rhi_vk_compute`'s: 77 while it reports no compute
  stores, having checked that its compute bracket refuses and a dispatch counts nothing.
  `rhi_gl_gl42` runs the cells on llvmpipe held to OpenGL 4.2 and GLSL 4.20
  (`MESA_GL_VERSION_OVERRIDE=4.2`, `MESA_GLSL_VERSION_OVERRIDE=420`) with
  `ICO_GL_EXPECT_CONTEXT=4.2` (exit 3 unless the 4.2 context was made after the 4.3 request was
  refused) and no skip code; `rhi_gl_gl42_refused` (`test/rhi_gl42_refused.cmake`) the same driver
  without `GL_ARB_shader_storage_buffer_object` (`MESA_EXTENSION_OVERRIDE`): exit 77 and the lines
  of the 4.3 refusal, the 4.2 context made and the refusal naming the extension, or it fails.
  `rhi_gl` fails on any line of the 4.2 context (`FAIL_REGULAR_EXPRESSION`): on the driver's own
  version that path never runs ([BACKENDS.md](BACKENDS.md#opengl-42)).
- `rhi_gl_upload_test.c`: when the OpenGL backend's texture uploads move from the unpack buffer to
  client memory (`port/rhi/gl/gl_upload.h`), on made-up times: a driver that waits 6 to 68 ms at each
  call moves; one whose two forms both wait, or that does not wait however quick client memory is,
  stays; the start's rounds with a 20 ms outlier in either form and with a 300 ms first round;
  the watch in play with the project's replica of ChromeOS's Linux as measured (idle: no
  trial; the title: client memory within 12 pictures; an area change by itself), quick drivers with
  calls held up, a wait that is the first upload's whatever its form, one upload a picture, a kept
  form that begins to wait, a run that uploads almost nothing, more sizes than its table holds;
  a trial made while the queue was full (14.121 against 16.990 ms), undone in play within 5 s of
  uploads, and within 40 s after five minutes of such trials; the figures forgotten after a check,
  desktop's from the start not; client memory that waits 17 ms in 0 to 100 % of the pictures, from
  either form over ten minutes: the uploads within 1.1 times the cheaper form's time, at most 0.5 %
  of the pictures over 8 ms and the trials within a tenth of the uploads' time;
  the trials' price for a device that gains nothing (1 % at most over ten minutes); OpenGL ES's first
  trial, also with 300 ms in any one of its calls; the 10 s line's words by form and texture, and with more textures than its table;
  OpenGL ES's block formats kept on the unpack buffer (`rhi_gl_upload`).
- `rhi_gl_sync_wait_test.c`: the OpenGL backend's fence wait with a limit on the CPU
  (`port/rhi/gl/gl_sync_wait.c`, `gl_device.c` `gl_wait_sync`) over a stub fence and a fake clock: one
  that never signals ends at the 15 s limit in 300 slices of 50 ms, the pump between them, the 2 s
  line once; one signalling in the third slice returns with neither; a failed wait returns failed;
  no limit waits out a 100 s fence in 1 s slices; the limit's own
  rule (`port/rhi/rhi_patience.c`, the hang limit 15 s): the hang limit without evidence of a slow and
  alive driver, 60 s on a device that compiles at a first draw (a fence signalling after 25 s is no
  loss, one that never does ends at 60 s), longer after a longer wait came back, and that evidence gone
  after 300 quick pictures, the start and the device; the numbers of the calls the watchdog counts;
  a 3 ms and a 5 ms wait reported as such while the limit's clock moves in 15.6 ms steps, a sleep that
  only the reporting clock counts no hang; a dead fence moves the switch's watch only with that evidence
  (`rhi_gl_sync_wait`).
- `rhi_gl_swap_note_test.c` (`rhi_gl_swap_note`): what a window's swap waited for
  (`port/rhi/gl/gl_swap_note.c`), told by the frame slots' fences before and after it: a short swap
  not judged, the window system, the picture before, its own, neither, a fence not read; the line.
- `rhi_gl_swap_interval_test.c` (`rhi_gl_swap_interval`, `rhi_gles_swap_interval` on SDL's offscreen
  driver; `rhi_gl_swap_interval_x11`, `rhi_gles_swap_interval_x11` in an X server of their own): the
  swap interval vsync asks for read back as in force after both compile threads' contexts, a texture
  read by the compile thread, vsync off and on, the surface made again and a second device; set again
  at the next check in play once something else changed it. A first swap that fails (the context
  current on another window) leaves the check at its period and the first present's line to the next.
  GLX in Xvfb takes no interval on Mesa's software driver: one line says so after three tries, and a
  second compile thread's context refused there is named by its own error.
  `rhi_gl_swap_interval_wayland`, `rhi_gles_swap_interval_wayland` (SDL's video driver named Wayland to
  the backend, `ICO_GL_FAKE_VIDEO_DRIVER`; no Wayland desktop runs): vsync on is interval 0 there, put
  back when something sets 1, the present mode mailbox, the reason logged once a device; vsync off
  immediate; a device on another driver 1 and FIFO.
- `rhi_gl_swap_watch_test.c` (`rhi_gl_swap_watch`): the swap interval's check in play
  (`port/rhi/gl/gl_swap_watch.c`) on a stand-in for the driver: a driver that keeps its own is asked
  three times in an hour of play, with one line, and a later change of its number has one more; whole
  pictures at any interval on SDL's Wayland driver alone (`gl_swap_whole_pictures`).
- `rhi_gl_first_draw_test.c`: a pipeline's first draw made when the pipeline is
  (`port/rhi/gl/gl_warm.c`) on llvmpipe, headless, each first draw held past the GPU hang limit
  (`ICO_GL_FAKE_LATE_COMPILE_MS`): no loss, the batch's wait function after each pipeline, the window's
  pump meanwhile, an open pass left as it was (its pixels read back), a driver that never signals lost
  in bounded time (`rhi_gl_first_draw`).
- `rhi_gl_glsl_test.c`: the OpenGL backend's GLSL inflate on the CPU (`port/rhi/gl/gl_glsl.c`, miniz):
  a deflated text round-trips NUL-terminated; a wrong text length, a corrupt or truncated stream and
  no stream give none; then the version line for a 4.2 context (`rhi_gl_glsl_for_version`): each
  construct's extension found (a storage block, an array of arrays as a declarator, as a type and
  as a block's instance, `imageSize`, `textureQueryLevels`, `textureSamples`) and none for the look-alikes (a vector
  of an array or a matrix indexed twice, after `return`, `else` or a closing brace, a word in a
  comment or a preprocessor line, a name that starts like a type or a keyword); the rewritten text
  word for word, a `#version 450` text too; on 4.3 to 4.6 (and 5.0, 3.3) the same pointer and
  bytes; another first line kept
  (`rhi_gl_glsl`).
- `rhi_gl_glsl_es_test.c`: the OpenGL ES column's text on the CPU (`port/rhi/gl/gl_glsl.c`): an ESSL
  3.20 text round-trips through `rhi_gl_inflate_glsl_es` and a desktop text is refused; `precise`
  and the sample variables found, nothing for a word in a comment, on a preprocessor line or inside
  a longer name; on an ES 3.1 context `#version 310 es`, the extension lines in order, then the rest
  byte for byte; on 3.2, 3.3, 4.0, 3.0 the same pointer and bytes; another first line kept; then
  `gl_es_bind.h`: t0, t4, t5 and u6 at 0 to 3, one register a point, every other register without
  one (`rhi_gl_glsl_es`).
- `rhi_gl_cache_note_test.c` (`rhi_gl_cache_note`): the OpenGL start's shader cache line
  (`port/rhi/gl/gl_cache_note.c`): Mesa with no program binary format (its on-disk cache off, the
  variables named as found, the program cache off with it), Mesa with one, another driver with
  formats and without, the query not read, a short buffer.
- `rhi_gl_bincache_test.c` (`rhi_gl_bincache`): the OpenGL program cache's file and rules
  (`port/rhi/gl/gl_bincache.c`, [RHI_GL_COMPILES.md](RHI_GL_COMPILES.md)), CPU only: the key (a
  changed text, a changed binding of the text, a changed link word each give another, and find
  nothing kept), a file read back whole, another build's file loaded whole with every entry found,
  the entries that neither a build nor the one before it used dropped, a file of the format before
  (keyed by the build as well) read once and written as this format, every truncation and every
  flipped byte of a file of either format dropped, files sealed whole but wrong inside (the magic,
  the version, the counts, an entry's size, an entry's build number, bytes after the last entry, two
  entries of one key, a zero byte in the driver text), 2000 fuzzed files, a driver change naming
  the line that changed (the renderer, the version, the vendor, the profile), an entry of a binary
  format the driver does not list dropped, another file's entries merged, the oldest-unused eviction, the
  file's paths (one name whatever the shader set), the write through `.tmp` and the files of the
  name before listed.
- `rhi_gl_bincache_run_test.c` (`rhi_gl_bincache_run`, `rhi_gles_bincache_run`): the program
  cache on llvmpipe, eleven devices in one process on each profile: no file (every program compiled
  and kept), the next start (every one loaded from the file, the same bytes drawn), a window with
  the wait hooks (loaded through the compile thread and the after-the-start thread), one binary
  damaged in a sealed file (refused by the driver and compiled instead), the start after it (the
  replaced entry loaded), the file as another build wrote it (every program still loaded), one
  fragment shader's text changed under the same name (its programs compiled, its pipeline's picture
  the new text's, the other pictures unchanged), the text before again (loaded), the format and the
  name before at the window's path (every program loaded from it, `programs.glcache` or
  `programs.glescache` written, the old file and its `.tmp` removed), the file as written two
  builds ago (the entries nothing used since dropped at the write), the start after it (this
  build's programs alone); four programs on OpenGL, six on OpenGL ES (the padded pairs).
- `rhi_gl_current_test.c`: how an OpenGL compile thread's context goes current
  (`port/rhi/gl/gl_current.c`, [RHI_GL_COMPILES.md](RHI_GL_COMPILES.md)) on a fake of SDL's
  make-current that keeps SDL's one flag (set by an EGL context, never cleared) and whose GLX
  driver counts a NULL window as the fault: a GLX context made after an OpenGL ES one goes
  current on its window and is never asked without a surface, an EGL context with the
  surfaceless form goes current without one, an EGL driver that says yes and releases the
  context falls to the window, the EGL version and extension list are read as whole words
  (`rhi_gl_current`).
- `rhi_gl_cpu_clock_test.c`: the OpenGL compile limit's progress rule
  (`port/rhi/gl/gl_cpu_clock.c`, [RHI_GL_COMPILES.md](RHI_GL_COMPILES.md)) on made-up clocks: a compile on the
  CPU never given up on, a blocked one given up on at the limit, also while the process's other
  threads use 0.9 of a core (the other compile thread, the game) or 0.1 (the sound) and while the
  waiting thread itself is busy, a stall after 5 s of work given up on at about 20 s, no thread
  clock (the other threads at a full core) and no clocks the wall time; then the real
  clocks of a spinning and a sleeping thread (`rhi_gl_cpu_clock`).
- `rhi_gl_compile_hold_test.c`: OpenGL's compile thread on a real window with the wait hooks set
  (the limit 3 s) and `ICO_GL_COMPILE_TEST_HOLD` holding one compile
  ([RHI_GL_COMPILES.md](RHI_GL_COMPILES.md)): busy, 7 s on the CPU, made, its last progress the
  compile thread's CPU, no `no progress` line, the `moved` hook called 4 times or more
  (`rhi_gl_compile_hold_busy`); blocked, 8 s asleep, given up on after 3 s with the stalled hook
  called and `moved` never, then after `rhi_shutdown` the window's pump
  (`rhi_release_leftovers`) until the abandoned compile returns and its thread is reaped (context,
  own window, library load), then OpenGL again on the same window (`rhi_gl_compile_hold_blocked`);
  the after-the-start queue: a module made through a pipeline, one queued behind a module held 7 s
  asleep given up on after 3 s, then the held one's pipeline failing with the "left inside the
  driver" line (its job the left thread's, never freed under it: a free there is a
  heap-use-after-free under the address sanitizer when the driver returns),
  `rhi_left_in_driver` 1 while it is held and 0 after the reap, then OpenGL again and a module
  held 6 s asleep given up on after 3 s while a thread of the test spins on a core
  (`rhi_gl_compile_hold_later`); a start-up compile held 8 s asleep given up on after 3 s while the
  after-the-start thread spends 9 s on the CPU (`rhi_gl_compile_hold_others`); a texture's read by
  the compile thread's context held until the test removes a file while the caller goes on, a shader wanted at once meanwhile made by the caller,
  one read dropped inside it (`rhi_gl_compile_hold_read`; `rhi_gles_compile_hold_read` on OpenGL ES,
  where a module queued after the start is not held behind the read either); on OpenGL ES
  (SDL's offscreen driver, EGL), a module queued after the start from the wait's pump during a
  2 s start-up compile begins only after it, its pipeline made 0.4 s or more after the start-up
  shader, with the held line (`rhi_gles_compile_hold_order`).
  Under `xvfb-run` with SDL's x11 driver where it is found at configure time (a skip there is a
  failure), else SDL's offscreen driver; the backend's lines go to a log file in the build folder
  that the test reads back.
- `rhi_driver_version_test.c`: the driver version text of the adapter line
  (`port/rhi/rhi_driver_version.c`) for each vendor's packing, the Qualcomm and MoltenVK rules and
  the colour bytes a pixel of each Apple GPU family (`rhi_metal_color_bytes`), and the Mesa version out of
  a driver's name and `driverInfo` (`rhi_mesa_version_parse`: `Mesa 25.3.0-devel (git-bbdd688)` and the
  issue 163 tablet's `Mesa 26.3.0-devel (git-a995eaeda4)` as devel, a release, a distribution's `25.0.7-2`
  as no devel, a release candidate (`-rc` with a number), `mesa-25.1`, `MESA v24.2.8-DEVEL`, a bare version under a Mesa name, a Mesa word with
  no number then one with it; Qualcomm's compiler text, NVIDIA's version, empty, a lone major and NULL give
  none; a short buffer), `rhi_text_one_line` (Qualcomm's driver text with newlines on one line, issue 123) and
  `rhi_driver_compiler_serial` (issue 188: the issue 188 log's PowerVR B-Series text at Vulkan 1.1
  and the driver name alone at 1.3 give `PowerVR B-Series`; a Rogue text at 1.1, the D-Series
  DXT-48's text at 1.4, an unknown version, Qualcomm naming a B-Series and Mali give none)
  (`rhi_driver_version`).
 `rhi_adapter_match_test.c`: the `[video] adapter` rules (`port/rhi/rhi_adapter.c`): the exact
  name's index, the first of two equal names, no match for another case, a part of a name, a
  longer name, `""`, NULL or a NULL entry; the device-list text with and without scores, the
  unsuitable reasons, a short buffer cut; issue 243: Automatic's refusal of a software pick
  (`rhi_adapter_refuse_software`: a software-only list's pick refused under the switch, not with
  the switch off, not for a device named, not past the list; beside a graphics chip the chip
  picked and kept), the software renderer names (`rhi_soft_name`: llvmpipe, softpipe, lavapipe,
  SwiftShader in any case, WARP's and GDI's; not Intel, virgl or Adreno), the passed-over note
  taken once and the device's note (`rhi_adapter_match`; links `rhi_start_note.c`).
- `rhi_backend_select_test.c`: the dispatcher's backend selection (`port/rhi/rhi_backend.c`) over
  fake backend tables, CPU only, compiled with every backend's table (`rhi_backend_select`) and
  with OpenGL ES's alone (`rhi_backend_select_es_only`): the names in order with `opengles` last,
  every kind's log name and `rhi_backend_is_gl`, `opengles`/`gles` in any case setting the OpenGL
  library's ES profile and `opengl`/`gl` setting it back, no automatic path to OpenGL ES (the
  first call without a selection, no name and `""` after ES was chosen, `ICO_RHI_BACKEND` naming
  nothing linked; with ES alone the default is refused), unlinked names changing nothing, and
  the failed-start note `OpenGL ES: it did not start.`
- `rhi_gl_profile_test.c` (`rhi_gl_profile`, where the build lists OpenGL ES): the real library's
  ES profile through the real dispatcher without a context: `opengles` listed last, `gles` giving
  `RHI_BACKEND_OPENGL_ES`, `rhi_init` on SDL's dummy video driver failing at the context's window
  (`rhi_gl: headless: no hidden window for the context on SDL's dummy driver`, not a refusal of the
  profile) and the start note, `opengl` giving the desktop kind again.
- `rhi_gl_es_needs_test.c` (`rhi_gl_es_needs`, CPU): the OpenGL ES requirement lines and verdicts
  (`port/rhi/gl/gl_es_needs.c`) on made-up devices: a full 3.2 device modelled on an Adreno 640, a
  3.1 device with every extension, each hard item missing alone, no vertex storage blocks,
  `GL_OES_gpu_shader5` alone through the 3.1 rewrite; each colour format's read-back plan and the
  CPU narrowing (`gl_es_pixels.c`); the varyings' parse, comparison and padding (`gl_es_iface.c`).
- `rhi_gl_loader_es_test.c` (`rhi_gl_loader_es`, CPU): the loader's ES column against a resolver
  that answers any name (as Mesa's EGL does): the 3.2 core names, the EXT, OES and KHR names on
  3.1, no doubled suffix, nothing fetched of the desktop-only rows, a missing core entry failing
  the load.
- `rhi_gl_test.c` on the ES profile (`ICO_RHI_BACKEND=opengles`): `rhi_gles` (llvmpipe's OpenGL ES
  3.2), `rhi_gles_depth_draw` (`ICO_GL_FAKE_NO_EXT=GL_NV_read_depth`: the depth read by the draw,
  the cell checking the draw ran), `rhi_gles_31` (`MESA_GLES_VERSION_OVERRIDE=3.1`),
  `rhi_gles_swap_peek` (`ICO_RHI_GL_SWAP_PEEK=6,0`, `test/rhi_gles_swap_peek.cmake`: the swapchain
  cell's six presents read as sent to the swap, `gl_swapchain.c`, each line its frame's colour and
  one luma over the 64x36 cells, the steps between presents; the last reads logged at the
  surface's end); its ES cells
  are the provoking vertex (the last on ES, the first on desktop), the depth read-back of D32F and
  D32F_S8 bit for bit, and every colour format's read-back and copy to a buffer at a wide pitch
  (R8 and R16 also at 5 texels a row, rows that are no whole number of words).
  Its read order cell (every profile) copies a column out of a target cleared after a pass
  sampled it, with another target's pass between, eight rounds, and wants each round's colour
  (on llvmpipe without the backend's wait every round reads the picture from before the clear).
  Its storage after copy cell (every profile) draws a storage block's word into a target, copies
  that target into a read-back buffer, and draws again with the same pipeline and bind group in
  the same list: both targets and the copy must hold the word (on OpenGL ES the copy is the
  compute dispatch, which binds the draws' storage point 0; the second draw read zeros while the
  command code's shadow kept the point as bound).
  Its stencil view cell (every profile) makes a sampled D32F_S8 texture and checks
  `RhiLimits.stencilView` against the start's probe; `rhi_gles_stencil_view_refused`
  (`ICO_GL_FAKE_STENCIL_VIEW=refused`, a driver that refuses the view) checks the limit on from
  the start through the texture's own stencil mode with no debug output error, and
  `rhi_gles_stencil_view_refused_mode_off` (`ICO_RHI_GL_STENCIL_MODE=0` with it) the limit off. `rhi_gles_gl_calls` (`ICO_GL_FAKE_CALLS_MS=0`, the GL
  calls' line at every picture) wants the swapchain cell's presents to write the render thread's
  GL calls by class with a read-back counted, and a second device's counts to start at 0; `rhi_gles_gl_binds` (the same run) the draws' binds
  line beside it, with pipelines that share another's program pipeline and another's VAO;
  `rhi_gles_gl_swaps` (the same run) the swaps' line with every fence read, and passes and submits
  counted in the calls' line.
  `rhi_gles_storage_read` wants the storage read
  self-test's line at the first present "the same" (`gl_es_read.c`: three rounds of 4096 values
  written through a persistent coherent mapping and read by the vertex stage from a storage block,
  the third after a fence on the wrapped segment); `rhi_gles_storage_read_stale`
  (`ICO_GL_FAKE_STORAGE_STALE=1`) wants round 3 named with the stale values.
  `rhi_gles_record_copy` wants the record copy self-test's line at the first present the same in
  both arms (`gl_es_read.c`: eight pictures in a row, each an RGBA32UI target drawn in two
  invalidated row passes, copied into one of two buffers by `glReadPixels` into a pixel pack buffer
  and read by the vertex stage from a storage block; without a barrier and with
  `glMemoryBarrier(GL_ALL_BARRIER_BITS)` after each copy); `rhi_gles_record_copy_stale`
  (`ICO_GL_FAKE_RECORD_STALE=1`) wants the first arm's picture 3 named with picture 1's value and
  the barrier taken for the run.
  `rhi_gles_read_copy` (`ICO_GL_FAKE_CALLS_MS=0`) wants the read copy self-test's line at the
  device's start "the same as the texels written" (`gl_es_readcopy.c`: a 37x23 RGBA8 texture's
  29x17 region copied by a compute dispatch into a persistently mapped buffer at byte 20, rows 128
  bytes apart, the bytes around it untouched), the first copy so taken (the read format cell's
  RGBA8 copy, whose bytes the cell itself checks), the read-backs by source texture beside the
  GL calls' line, the depth self-test's "the same", and the read format cell's R8 and R16 rows of
  5 and 10 bytes uploaded and read back byte for byte after both self-tests (its line: they shear
  when a self-test leaves `GL_UNPACK_ALIGNMENT` at 4, as it did, 4 failures), and the storage
  after copy cell's line (the draw after the dispatch read its block's word); `rhi_gles_read_copy_bad` (`ICO_GL_FAKE_READ_COPY_BAD=1`) wants the self-test to
  name byte 20 and keep `glReadPixels`, with no copy by the dispatch.
  `rhi_gles_read_copy_depth` wants the depth copies' self-test line "the same as the floats
  written" (a 37x23 D32F_S8 texture's 29x17 region by the depth's dispatch) and the copy cell's
  whole depth into a read-back buffer taken by it (its first copy's line, 8x4 at byte 1024),
  the cell still reading 0.375 at every texel; `rhi_gles_read_copy_depth_bad`
  (`ICO_GL_FAKE_READ_COPY_BAD=depth`) wants the depth's self-test to name byte 20 and refuse, the
  colour's to pass, and no depth copy by the dispatch. About 0.5 s each.
  The MSAA cell is skipped on ES (its resolve shader has no ES text).
- `rhi_gles_refused.cmake` (`rhi_gles_refused`): `rhi_gl_test` on the ES profile with
  `GL_EXT_clip_control` and `GL_NV_shader_noperspective_interpolation` read away: exit 77, the
  requirement line's two MISSING items and the refusal line naming both.
- `rhi_gl_shaders_es_test.c` (`shaders_glsl_es`): every embedded entry with an ES text compiled and
  linked on the ES profile with the debug output on (exit 77 for a table without the ES column).
- `rhi_vk_pass_row_test.c`: the render pass driver row (`port/rhi/rhi_pass_row.c`), pure: Intel's
  Windows driver (driver id 5, or no id on a Windows build) at Vulkan 1.3.215 (the issue 123
  report's HD 530 on 101.2125), 1.3.200 and 1.2.182 takes `VkRenderPass` objects; 1.3.216, 1.3.289
  and 1.4, Mesa's ANV on the same GPU, an Intel GPU on a non-Windows build without an id, NVIDIA,
  AMD and Qualcomm keep dynamic rendering; the reason names the driver and `vkCmdBeginRendering`;
  the `[dev] legacy_passes` words (`1`, `true`, `on`, `yes` in any case; `0`, `false`, `off`, `no`;
  anything else, empty and NULL none) (`rhi_vk_pass_row`). Qualcomm's row (issue 123): vendor 0x5143
  with Qualcomm's driver id (8) or no id takes `VkRenderPass` objects on an Android build (not elsewhere: both ids with `android` 0 keep dynamic rendering); Turnip's id (18) and another id
  on the same vendor, Qualcomm's id on Arm's vendor, Arm, Intel and Imagination with no id keep
  dynamic rendering; neither row answers for the other's driver; the reason names Qualcomm, the issue
  and `vkCmdBeginRendering`. On lavapipe (`rhi_vk_test`): `rhi_vk_qcom_passes` every cell with the
  device put on the row alone (`ICO_VK_FAKE_PASS_ROW=qualcomm`), failing if the device line says
  `render passes dynamic;`; `rhi_vk_qcom_passes_off` the clock cell with `ICO_VK_LEGACY_PASSES=0`
  over the row, failing if it says `render passes legacy`. `rhi_vk_draw_clock` every cell on the
  row with the draw clock at every picture it is free for (`ICO_VK_FAKE_DRAW_CLOCK=1`,
  [BACKENDS.md](BACKENDS.md#the-draw-clock-on-vulkan)), through `test/rhi_gles_fall_run.cmake`: exit 0 (the cells'
  bytes and the validation layer's count as without the clock), its line with the slowest draws,
  the sums by fragment shader and the passes' loads and stores, and no picture dropped.
- `rhi_qprio_source.cmake` (ctest `rhi_vk_qprio_source`, a CMake script, every target): no
  code path asks a global queue priority (the high priority asked on Qualcomm's own driver under
  Android for issue 123 was taken off, issues 215 and 123): every C, C++ and Objective-C source and
  header under `port/` is scanned for `DeviceQueueGlobalPriorityCreateInfo` and
  `DEVICE_QUEUE_GLOBAL_PRIORITY_CREATE_INFO` (the structure and its sType, KHR and EXT), and fails
  on any; it prints the files scanned and fails when `port/rhi/vk/vk_device.c` is not among them.
  Its lavapipe twin `rhi_vk_qprio_none` (`rhi_vk_test clock` on Qualcomm's row,
  `ICO_VK_FAKE_PASS_ROW=qualcomm`) passes on the read-only start line `rhi_vk: queue priority: the
  driver's default (medium), not asked: global queue priority ... offered (the game's queue family
  N's priorities: ...); the game asks no device for a global priority` and fails on `asked and
  granted`, `asked and refused` or `with global priority high`.
- `rhi_device_table_test.c` (ctests `rhi_device_table`, `rhi_device_table_docs`): the device table
  (`port/rhi/rhi_device_table.c`, [DEVICE_TABLE.md](DEVICE_TABLE.md)), pure: unique row ids, every
  setting's evidence, release and revisit condition, a row sets a choice once, rows read only the
  derived facts resolved before what they set, every override link names a row it shares a choice
  with, the start-up header and the summary clause of the Mali-G52 MC2, the Adreno 740 on
  Qualcomm's driver, the PowerVR DXT-48-1536, the Intel HD 530 and an RTX 3090 word for word (and
  the `mali-g52` row's line, an overridden setting's and a fake's words), the clause with every
  row in force and cut at a small buffer, the noted clause, a row's value by id, the header of
  WARP on Direct3D 12 (`vendor-unknown`), a GTX 750 Ti on Direct3D 11 and llvmpipe on OpenGL
  through `rhi_device_table_start`, and the summary's room: the issue 123 tablet's summary
  of the last release (1810 bytes before the clause), grown by the longest GPU name and driver text of the
  logged devices and the clause with every row in force, leaves at least 128 of the summary's
  2047 bytes; the longest header (every row, the longest name) fits `report.c`'s key line and each
  row's line the start lines' 2048-byte buffer with the same margin (it prints the three sizes);
  `NARROW_SCOPES` on Imagination's GPUs on Android under Vulkan alone (row `powervr-android`; not
  on Linux, under OpenGL, on any Mali, Adreno, Xclipse, iPhone or desktop, `TILE_PHONE` unchanged
  on each) and `ICO_VK_FAKE_VENDOR`'s Android value (lavapipe faked as Imagination's narrow, as
  Arm's or Qualcomm's not, a real PowerVR faked as Arm's not, an Adreno faked as Imagination's
  narrow, each faked from the row). `rhi_device_table_docs` runs it with
  `--check-docs docs/port/DEVICE_TABLE.md`: the list between the markers must be what `--docs`
  prints.
- `rhi_device_table_equiv_test.c` (ctest `rhi_device_table_equiv`): the device table changes no
  behaviour, pure. `rhi_device_table_ref.inc` keeps a copy of every rule the table replaces (each
  naming its source lines) and the test compares each choice, value and words byte for byte, as the
  call sites compose it, over about 1.4 million identities: the vendors that sent a log and the
  rest of the tile-based list, the Adreno device ids beside the 740's, the GPU names the rows read,
  driver ids 0, 1, 3 to 9, 13, 14 and 18, fourteen driver texts (Qualcomm's, Turnip's, PurpleVK's,
  the B-Series in any case, Mesa's, none), the Vulkan versions around 1.3.215 on Intel and vendor
  0, every OS and backend, MoltenVK, a driver package; on the logged devices every combination of
  `ICO_VK_FAKE_VENDOR`, `_PASS_ROW`, `_ADRENO`, `_SERIAL`, `_NO_PREPASS`,
  `ICO_RD_VU_COMPACT_ARM` and `ICO_VK_FAKE_LIMITS=moltenvk`, and the profile's run inputs. It links
  `rhi_pass_row.c`, `rhi_driver_version.c`, `rhi_tile_rule.c`, `memory_floor.c` and
  `present_fallback.c` and compares each with its copy over the matrix (those files' predicates read
  the table, so the copies prove the moved predicates; also `rhi_tile_phone` on
  every combination, `rhi_tile_vendor`, the serial rule at any Vulkan version). The Vulkan call
  sites' reads are the library's functions the test calls too: the fakes' parse
  (`rhi_device_fakes_parse`), the two pass rows, the subpass class with every way Qualcomm's row
  can apply, the VU rows and the serial rule's reason. On the logged devices on
  every backend, OS, MoltenVK and driver package, the one-choice read (`rhi_device_table_choice`)
  and the backends' evaluation (`rhi_device_table_start`) equal the whole evaluation. It fails
  The renderer's reads (`port/render/rd_device_rows.c`, linked in): every renderer call site's
  composition of its choices (the class, its Adreno and PowerVR tests, the tile class and
  columns, the blur fold, the lamps' three classes with and without a device, the crack fill's and
  the shadow tiles' classes, the stencil cut's words and want, the VU record's class and measured
  device, the no-volume window and its break, the compaction's DXT, the skin check's default and
  phone rule, the VU set's kind, words and side bands, the tile-based limits and orders) against
  the old rules' copies on every identity of the matrix and with the fakes; again on every logged
  GPU of `DEVICES.md` (the NVIDIA, AMD, Intel, Apple, Arm, Qualcomm and Imagination ones) at each
  Vulkan version of the matrix's edges with the profile's run inputs; and with no device (the
  zeroed limits) on every backend, whatever evaluation an earlier device left; and
  `rd__driver_is_turnip`, `rd__profile_vendor_adreno` and `rd__vu_class_measured` against their
  copies. The platform's reads (`port/platform/attempt_ledger.c` linked in too): on every vendor,
  driver id and driver text of the matrix, `ico_present_fallback_gate` on every combination of
  vsync, mailbox, backend and mode, `ico_present_fallback_start` on every mode, build and vsync,
  the window's swapchain question (`window_present_fallback.c` `fifo_start_now`) and the Android
  build's stock driver hint (`gpu_driver_android.c` `on_stock_qualcomm`) as those call sites
  compose them, against copies taken before they read the table; and the attempt ledger's four
  phrases where no row holds (`rhi_device_choice_na_words`), from the table and as
  `ico_attempt_decide_no_volume_break`, `_pass_objects`, `_vu_compute` and `_compaction` write
  them, byte for byte. It fails when a row is in force on no identity, an override link decides none, or two
  matching rows differ without a link. The queue's high priority, taken off (issues 215 and 123),
  is the one change since the copies: its rule's copy (`ref_qprio_row`) stays and the identities it
  asked on are counted and printed (`N where the old rule asked the queue's high priority (none now)`;
  none fails), and a choice whose name holds `PRIORITY` fails. About 19 s at -O2, about 2.5 minutes under the address and
  undefined-behaviour sanitizers at -O1 (hand-measured).
- `rhi_subpass_verdict_test.c`: the subpass read's decision at a Vulkan start and its verdict file
  (`port/rhi/rhi_subpass_verdict.h`), pure: every branch of `rhi_subpass_decide` in its order
  (`[dev] subpass_read = off`, `ICO_VK_FAKE_NO_DST` with and without the key, `= on` over a refusal
  and over Arm's class, local read, no file, no timestamps before the class, the classes' defaults
  this release (Arm, Qualcomm and the others off by default with their words, nothing written
  whatever the file holds; the Intel row probed; `ICO_VK_SUBPASS_PROBE_CLASS=1` over Arm's, `=0` over
  Intel's), `kept`, `refused`, `probing` asking for the refusal to be written, none asking for the
  mark), the key's text, the file beside a pipeline cache path (`/`,
  `\`, none, empty, too long), the line's parse (another key or format, an unknown state, a key's
  prefix, a why cut to its buffer, the line's end) and a write, read, overwrite and remove of a file
  in the test's folder (`rhi_subpass_verdict`). On lavapipe, `rhi_vk_subpass_verdict`
  (`test/rhi_vk_subpass_verdict.cmake`, `rhi_vk_test subpass` at `ICO_VK_FAKE_API=1.1` with
  `ICO_VK_SUBPASS_VERDICT`): lavapipe's class and the Arm fakes' off by default with their words and
  no file written; then with `ICO_VK_SUBPASS_PROBE_CLASS=1`: no file, the read on for the probe and the mark taken away at the clean
  shutdown; a `kept` verdict on, the file unchanged; a `probing` mark off and rewritten `refused`
  for good; a refusal off; another driver's verdict, the probe again.
- `rhi_vk_tile_rule_test.c`: the barrier scopes and the submission wait a Vulkan start runs
  (`port/rhi/rhi_tile_rule.c`, pure; issues 179 and 211): which devices are tile-based phone GPUs
  (`rhi_tile_phone`: the Android branch whatever the vendor, iOS through MoltenVK, a faked
  tile-based vendor; not a desktop, Macs and Qualcomm desktops included); the wide scopes and the
  single wait on a phone, the narrow scopes and the polled wait elsewhere, the reasons and the
  summary's tags word for word; the loss ladder on a desktop (one lost start: the wide scopes, the
  wait still polled and its reason saying a second gives the single wait; two and nine: both, never
  the pre-pass rung) and on a phone (one: the VU pre-pass kept, `prepassKept`; two or more: the VU pre-pass off, its reason the loss's words),
  the reasons saying this start only and nothing written; the tests' `ICO_VK_FAKE_SCOPES` (`wide`, `narrow`)
  picking the scopes alone on any device, another value or an empty one no override; the device
  table's `NARROW_SCOPES` on a phone (Imagination's: the narrow scopes with the single wait and
  the pre-pass as every phone's, the reason and tag word for word; after one and two lost starts
  exactly what a phone without the row runs, the reason word for word; Qualcomm's phone without
  it wide; the fakes over it both ways; not read off a phone); the vendor
  table (Qualcomm, Arm, Imagination, Samsung, Apple, Broadcom; not lavapipe, AMD, NVIDIA, Intel or
  0) and `ICO_LOSS_ROW`'s parse (not a number 0, at most 9) (`rhi_vk_tile_rule`).
- `rhi_ledger_test.c`: the traffic ledger (`port/rhi/rhi_ledger.c`, the replay tool's `--traffic`;
  RENDER_PERF_3.md, "The traffic ledger") over nine made-up passes: a colour store read by a later
  pass's blend, a depth store sampled by a read-only pass's draw, a stencil left untouched there and
  loaded but never tested or stored after (no reader), a depth load read by a depth test, a store
  carried through a pass that loads and stores it without reading and then sampled, a load kept
  for its pass's store's reader, a load over half the target nothing reads (no reader, its bytes
  halved), the window's image presented, a partial render area's CLEAR passing the bytes and a
  whole one killing them, the byte counts (D32F_S8 as depth 4 and stencil 1) (`rhi_ledger`).
- `rhi_traffic_test.c`: the attachment bytes each render pass asks a tile-based GPU to move and
  the texture copies' bytes (`port/rhi/rhi_traffic.c`, pure; issue 179's performance lines): the
  bytes a texel by format and aspect (RGBA8 4, R8 1, RGBA16F 8, RGBA32_UINT 16, a block format 0,
  D32F_S8's depth 4 and stencil 1); a scene pass at 912x512 loading and storing its colour and its
  depth-stencil, the same cleared with the depth not stored, a read-only depth never stored, a
  render area clamped to the size, MSAA 4x, attachments the table does not know (4 bytes, the depth
  as D32F, untracked), a pass with no attachment; the handle table over 3000 handles with every
  third deleted (the backward shift keeps the rest reachable), forget; the sums in `RhiStats`
  through the pass and copy calls (a copy counted once: its texels times the aspect's bytes, the
  bytes read, as many written), the window's image counted untracked (`rhi_traffic`).
- `rhi_vk_spirv_scan_test.c`: `port/rhi/vk/vk_spirv_scan.c`, pure: the RHI tests' ten modules
  (every `ps_*` a fragment module without a storage buffer, `vs_store` and `cs_store` with one,
  `vs_main` neither), `rhi_vk_ps_storage.h`'s fragment shader (a StructuredBuffer: BufferBlock)
  found and its `vs_tri` not; hand-built modules (the StorageBuffer class on a pointer and on a
  variable, PhysicalStorageBuffer, the buffer device address capability, BufferBlock as a member
  decoration, a Fragment entry among two, a uniform block not a storage buffer); a module without
  the magic, a short header, an instruction of length 0 or past the end, NULL: refused with
  nothing found; `vkr_spirv_opaque` (the stores of an image or sampler): six of the tests' modules
  with none (`ps_tex` with its three image and sampler types, `ps_rov` with one), a store through a
  Function variable of an image and one through an access chain into a Private array of samplers
  each found with its variable, a float store beside an image only read not counted, an id past
  the header's bound, a truncated module and NULL refused (`rhi_vk_spirv_scan`).
- `rhi_cache_seal_test.c`: the pipeline cache file's seal (`port/rhi/rhi_cache_seal.c`), pure:
  FNV-1a's published vectors (the empty string, "a", "foobar"); a sealed 4 KB blob read back with
  its size; refused with its own reason and no size: the data alone (no seal), a file shorter than
  a seal, NULL, a byte of the data cut, a byte added before the seal, a byte of the data changed
  (in the header and past it), the seal's hash changed; an empty blob's seal reads as size 0;
  every reason has words (`rhi_cache_seal`).
- `rhi_vk_pass_crumb_test.c`: the render pass breadcrumb the crash report prints
  (`port/rhi/rhi_pass_crumb.c`), pure: none before a pass; a pass stored is inside the driver's
  begin until marked begun, then ended; the `VkRenderPass` path's two phases before the begin
  (making its objects; not begun when they could not be made), word for word; the line word for word for the crack fill's shape at 2x (one
  colour, no depth, dynamic rendering) and for two colours with one view missing and a read-only
  D32S8 on a `VkRenderPass`; the attachment-less record pass; a short buffer cut and terminated with
  the full length returned; the reset; the last commands' ring: no line when empty, the compute
  record's bind, sets and dispatch word for word newest first, a submission the driver did not
  return from as the newest, the oldest gone past 8, a short buffer cut, the reset
  (`rhi_vk_pass_crumb`).
- `rhi_vk_enum_test.c`: every `rhi.h` enumeration has a Vulkan mapping, `RGBA32_UINT` among them
  (`rhi_vk_enum`).
- `rhi_vk_present_mode_test.c`: the present-mode choice over the sets drivers offer, and FIFO
  over every set and preference under the FIFO fallback (Android's mailbox and FIFO with vsync off,
  Mesa's four modes, vsync on with mailbox preferred, FIFO latest ready asked), and the turned
  swapchain's choice (`vkr_prerotate_turns`: 90, 270 and 180 at issue 179's 1612x720; identity, a
  mirrored turn, a turn not offered, `[dev] prerotate = false` and images past the surface's largest
  keep identity) (`rhi_vk_present_mode`).
- `ffx_link_test.c`: the FidelityFX FSR 3.1 upscaler (`port/rhi/ffx`, `ICO_FFX`) linked into a C
  program and run through raw Vulkan calls (volk, not the RHI): the first Vulkan 1.2 device with
  the features the FFX backend reads enabled where present (16-bit floats, subgroup size control,
  synchronization2, non-uniform storage buffer indexing); the Quality render size at 1280x960
  (853x640); the backend and an upscale context for a 640x480 render and a 1280x960 output; its
  provider (3.1.x) and a non-zero GPU memory figure; the context destroyed; then the upscale
  dispatch with the textures the port hands it (`port/render/rd_fsr3.c`): an RGBA8 colour, a
  `D32_SFLOAT_S8_UINT` depth read through its depth aspect (moved from the RHI's read-only depth
  layout to `SHADER_READ_ONLY_OPTIMAL` around the dispatch, as rd_fsr3.c does) and an RGBA16F
  motion, 640x480, into an RGBA8 storage image at 960x720, a context with the port's flags
  (inverted depth, auto exposure) and the debug checks, four frames of FSR's jitter (phase count
  18), each frame's output read back: not black, its centre the flat input's colour; no FFX
  message. Any validation error or warning fails it (the layer's sync validation on). Skipped (77) without a loader, a Vulkan 1.2 device or a device it can make
  (`ffx_link_test`).
- `rhi_vk_swapchain_test.c`: the window path without a display, on SDL's offscreen driver;
  `swapAcquired` per frame; the acquire's wait with the list that uses the image (issue 179,
  `acquireWaits` through `vkr_test_submit_waits`: a list of off-screen work before it waits for
  nothing, the image's list on the acquire at `COLOR_ATTACHMENT_OUTPUT`, a dropped acquire drained
  by one empty batch at `ALL_COMMANDS`; on the fence ring in `rhi_vk_swapchain_vk11`; and the
  acquire's fence: the image's list counts one picture in `acquireReadyAtSubmit` or
  `acquireNotReady` (which one depends on the machine), a dropped acquire counts none)
  (`rhi_vk_swapchain`).
- Helpers: `rhi_test_common.c`/`.h` (the shared cells, seven of whose pipelines come from one
  `rhi_create_pipelines` call with a failing description among them, and the fill-rule cell:
  edges through pixel centres under the top-left rule on every backend; and the dynamic state
  cell, `dynamicCell`, whose last case, `dualLeftoverCell`, draws an opaque quad after a SRC1
  lerp on one dynamic-blend pipeline and wants exactly 2 dynamic commands for it, `blendEqOffSets`
  and `dualLeftovers` 1 each and its colour exact at an even and an odd column, skipped without
  dual-source blending or dynamic blend, as under `rhi_vk_nodual` and `rhi_gl_nodual`), `shaders/`
  (`rhi_test.hlsl`, its compiled headers and `gen_shaders.sh`), and `compare_backends.cmd` with
  `compare_png.ps1`, which render every dump on Vulkan and D3D12 on Windows and compare the PNGs
  within 1 LSB.
