# The render hardware interface

The [RHI](ARCHITECTURE.md#terms) is the thin interface under [rd](ARCHITECTURE.md#terms) that the
Vulkan, Direct3D 12 and OpenGL backends implement; macOS and iOS run the Vulkan backend over
MoltenVK. This
document covers the interface, how several backends share one build, each backend's device,
swapchain and diagnostics switches, and the tests. The shaders are [SHADERS.md](SHADERS.md); how the
window paces and presents is [DISPLAY.md](DISPLAY.md).

## Files

| path | what it holds |
| --- | --- |
| `port/rhi/rhi.h` | the interface: handles, formats, resources, bind groups, pipelines, passes, commands, stats, timing, backend selection |
| `port/rhi/rhi_native.h` | the native handles external compute needs (device, texture, command list, the external begin/end bracket, compute capabilities), [Native handles for external compute](#native-handles-for-external-compute) |
| `port/rhi/rhi_pipeline_pool.h` | the pipeline pool's size, which both backends and the renderer's cache read |
| `port/rhi/rhi_backend.h` | the backend table (`RHI_BACKEND_FUNCS`, `RhiBackendTable`, `RHI_BACKEND_DEFINE`) |
| `port/rhi/rhi_backend_names.h` | the renaming of every entry point to `rhi_<prefix>_*` inside a backend |
| `port/rhi/rhi_backend.c` | the real `rhi_*` functions, forwarding to the selected table; the layer classifiers |
| `port/rhi/rhi_driver_version.h`, `rhi_driver_version.c` | a Vulkan `driverVersion` decoded the way its vendor writes it, for the adapter log line |
| `port/rhi/rhi_pass_row.h`, `rhi_pass_row.c` | the render pass driver rows (Intel's Windows driver at Vulkan 1.3.215 or older, and Qualcomm's own driver, issue 123, take `VkRenderPass` objects) and the `[dev] legacy_passes` override's words, pure ([Vulkan](#vulkan), **Render passes**) |
| `port/rhi/rhi_tile_rule.h`, `rhi_tile_rule.c` | the barrier scopes, the submission wait and the phones' pre-pass rung a Vulkan start runs (a tile-based phone GPU, `rhi_tile_phone`; the loss ladder; the tests' `ICO_VK_FAKE_SCOPES`) and their lines' words, pure ([Barrier scopes and the submission wait](#barrier-scopes-and-the-submission-wait)) |
| `port/rhi/rhi_device_table.h`, `rhi_device_table.c`, `vk/vk_device_table.c` | the device table: the hardware rows that set renderer-internal choices, pure, and the Vulkan backend's one evaluation of the picked device (with the tests' fakes) and its start-up lines ([DEVICE_TABLE.md](DEVICE_TABLE.md)) |
| `port/rhi/rhi_traffic.h`, `rhi_traffic.c` | the attachment bytes each render pass asks to load, store and clear and the texture copies' bytes, counted on the CPU in `rhi_backend.c`'s forwarders (a table of the textures' formats by handle), summed into `RhiStats.pass*Bytes`, pure ([ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#the-performance-lines-issues-179-211-and-123)) |
| `port/rhi/rhi_fold.h`, `rhi_fold.c` | the tests' fold of the recorded commands and of the bytes written into the upload buffers, under `ICO_RHI_FOLD=1` alone ([The tests' command fold](#the-tests-command-fold)) |
| `port/rhi/rhi_pass_crumb.h`, `rhi_pass_crumb.c` | the render pass the backend last began, stored before the driver's begin call and printed by the crash report (library `ico_pass_crumb`; [Device loss](#device-loss), **The crash report's pass**) |
| `port/rhi/rhi_adapter.h`, `rhi_adapter.c` | the `[video] adapter` name match and the device-list line's text, linked by the Vulkan and Direct3D backends |
| `port/rhi/CMakeLists.txt` | the libraries, SDL3's prefix per target, the tests |
| `port/rhi/vk/rhi_vk.h` | Vulkan extras for tests and tools only |
| `port/rhi/vk/vk_device.c` | instance, device pick, features, limits, validation, the `ICO_VK_*` switches, handle pools |
| `port/rhi/vk/vk_present_mode.c` | the present mode and the present-wait decision, pure |
| `port/rhi/vk/vk_swapchain.c` | the swapchain on SDL3's surface, the present-wait thread, the surface poll |
| `port/rhi/vk/vk_pipeline.c` | bind group layouts, bind groups, pipelines, the pipeline cache file |
| `port/rhi/vk/vk_cmd.c` | frames, command lists, submission, barriers, passes, draws, copies, readback |
| `port/rhi/vk/vk_native.c` | `rhi_native.h` on Vulkan: the device, a texture's `VkImage` and layouts, the `VkCommandBuffer`, the capability answer |
| `port/rhi/vk/vk_resource.c` | buffers, textures, samplers, shaders, deferred destruction |
| `port/rhi/vk/vk_spirv_scan.c`, `vk_spirv_scan.h` | whether a SPIR-V module is a fragment shader that declares a storage buffer (the buffer barriers' first scopes), pure |
| `port/rhi/vk/vk_tsclock.c` | the recycled slot's clock (`rhi_read_timestamp_clock`): submit times, calibrated timestamps, the polled wait's trace |
| `port/rhi/vk/vk_range.c` | the indexed draws' and copies' ranges against their resources (what robust access does not cover), logged |
| `port/rhi/vk/vk_enums.h`, `vk_internal.h` | the enum tables; the backend's shared state |
| `port/rhi/vk/vk_surface_android.c` | the window surface on Android |
| `port/rhi/ffx/CMakeLists.txt`, `ffx/sc/CMakeLists.txt` | the FidelityFX FSR 3.1 upscaler built from the fetched SDK (`ICO_FFX`): the host shader compiler `ico_ffx_sc`, the Vulkan permutation headers, `ico_ffx_upscaler`, `ffx_link_test` ([BUILDING.md](../BUILDING.md#fidelityfx-upscaler-fsr-31)) |
| `port/rhi/ffx/ico_ffx_compat.h`, `ico_ffx_provider.cpp` | the MSVC library names the SDK calls, forced into its sources; ffx-api's provider table with the FSR 3.1 upscaler alone |
| `port/rhi/d3d12/rhi_d3d12.h` | D3D12 extras for tests only |
| `port/rhi/d3d12/d3d12_device.c` | runtime loading, adapter pick, device, debug layer, heaps, limits, the stats entry points |
| `port/rhi/d3d12/d3d12_plan.h`, `d3d12_plan.c` | the bookkeeping that needs no D3D12 header |
| `port/rhi/d3d12/d3d12_native.c` | `rhi_native.h` on D3D12: the device and queue, a texture's resource and states, the command list, the capability answer |
| `port/rhi/d3d12/d3d12_swapchain.c` | the DXGI flip-model swapchain, the waitable object, frame statistics |
| `port/rhi/d3d12/d3d12_cmd.c`, `d3d12_pipeline.c`, `d3d12_resource.c` | commands and fences; root signatures and pipeline states; committed resources |
| `port/rhi/d3d12/d3d12_enums.h`, `d3d12_internal.h` | the enum tables; the backend's shared state |
| `port/rhi/gl/rhi_gl.h` | OpenGL extras for tests only |
| `port/rhi/gl/gl_internal.h` | the OpenGL backend's shared state, its records and which file defines which entry point |
| `port/rhi/gl/gl_loader.h`, `gl_loader.c` | the OpenGL entry points, fetched through `SDL_GL_GetProcAddress` |
| `port/rhi/gl/gl_device.c` | the context, the version and extension checks, the debug output, limits, frames, timestamps, the stats entry points |
| `port/rhi/gl/gl_compile.c` | the shader compiles: the compile thread with a context of the device's share group, the window's pump between the waits, the limit and the abandoned compile, the parallel-compile poll |
| `port/rhi/gl/gl_start_screen.c` | the progress screen while the start-up shaders compile: scissored clears of the window's framebuffer, no shader, its block letters |
| `port/rhi/gl/gl_sync_wait.h`, `gl_sync_wait.c` | the fence wait held to a limit in slices, apart from GL for its test |
| `port/rhi/gl/gl_resource.c` | buffers, textures, samplers, separable programs, bind group layouts and bind groups, deferred deletes, readback |
| `port/rhi/gl/gl_swapchain.c` | the backbuffer texture, its blit to the window and the swap |
| `port/rhi/gl/gl_pipeline.c` | pipelines: program pipeline objects, vertex array objects, the fixed-function state; the enum maps |
| `port/rhi/gl/gl_cmd.c` | command lists, submission, barriers, render passes and the framebuffer cache, draws, copies, resolves |
| `port/rhi/gl/gl_glsl.h`, `gl_glsl.c` | the shader table's deflated GLSL inflated, and its OpenGL ES column's ([SHADERS.md](SHADERS.md#the-opengl-es-column)) |
| `port/rhi/gl/gl_es_bind.h` | the OpenGL ES column's storage binding points, read by `tools/spirv_to_glsl.py --es` too |
| `port/rhi/gl/gl_es_needs.h`, `gl_es_needs.c` | the OpenGL ES profile's requirements, their line and the refusal ([BACKENDS.md](BACKENDS.md#opengl-es)) |
| `port/rhi/gl/gl_es_read.c`, `gl_es_pixels.h`, `gl_es_pixels.c` | OpenGL ES read-backs: depth by `GL_NV_read_depth` or a draw, colour formats narrowed on the CPU |
| `port/rhi/gl/gl_es_iface.h`, `gl_es_iface.c` | OpenGL ES varyings matched between the stages by added declarations |
| `port/rhi/gl/gl_es_fall.c` | the OpenGL ES replacements for a device without noperspective varyings, enough vertex storage blocks or buffer storage: the shader texts rewritten (`gl_glsl.c` `rhi_gl_glsl_es_fall`), the vertex textures, the buffers' CPU copies ([BACKENDS.md](BACKENDS.md#opengl-es)) |
| `port/rhi/d3d11/d3d11_shader.h`, `d3d11_shader.c` | the Direct3D 11 backend's run-time HLSL compile through `d3dcompiler_47.dll` and its DXBC cache file ([SHADERS.md](SHADERS.md#direct3d-11-run-time-compile)) |
| `port/rhi/d3d11/d3d11_internal.h`, `rhi_d3d11.h` | the Direct3D 11 backend's shared state and the contract between its files; its test extras |
| `port/rhi/d3d11/d3d11_device.c` | runtime loading, adapter pick, device, debug layer, limits, frame slots, submission, timestamps, the DXBC cache folder |
| `port/rhi/d3d11/d3d11_resource.c`, `d3d11_swapchain.c` | buffers with their upload shadows, textures, samplers, shaders, bind groups, readback; the DXGI flip-model swapchain |
| `port/rhi/d3d11/d3d11_pipeline.c` | the Direct3D 11 pipelines: shaders compiled on the workers, input layouts, the shared blend, depth-stencil and rasterizer state objects, the pool |
| `port/rhi/d3d11/d3d11_cmd.c` | the Direct3D 11 command path on the deferred contexts: passes, bindings, draws, copies, the upload ranges each list reads |
| `cmake/IcoMoltenVK.cmake` | the MoltenVK slice an Apple build links |
| `tools/fetch_moltenvk.sh` | MoltenVK and the Apple SDL3 build |
| `port/rhi/test/` | the backend tests and their shaders |

## The interface

`rhi.h` keeps the surface small: fourteen shader files, a reachable set of a few hundred to about
1150 pipelines (held under `RD_PIPELINE_REACHABLE_MAX`, 2048, `port/render/rd_state.h`), about twenty render
targets, ring buffers for per-frame data and one compute use, the VU record's dispatches
([Compute dispatch (the VU record)](#compute-dispatch-the-vu-record)). Its rules for additions: nothing
Vulkan-only (no input attachments, no framebuffer feedback loops, no push descriptors; anything
added must be expressible in D3D12 and Metal); explicit state transitions (`rhi_cmd_barrier`: the
caller knows the frame graph and records every texture transition; a backend adds none of its own
for textures, though D3D12 keeps a record of each texture's state to fill in a transition from
UNDEFINED, and orders buffer copies and same-state copies itself); opaque 32-bit handles with a
generation, 0 being null; byte layouts fixed by rd and shared with the shaders through
`port/shaders/shader_consts.h` (`port/rhi/rhi.h`, header comment). The destination read's input
attachment (`RHI_BIND_INPUT_ATTACHMENT`, Vulkan only) sits behind its own limits bit (below).

**Handles and frames.** `RhiBuffer`, `RhiTexture`, `RhiSampler`, `RhiShader`, `RhiPipeline`,
`RhiBindGroupLayout`, `RhiBindGroup`, `RhiCommandList`, `RhiFence`. `RHI_FRAMES_IN_FLIGHT` is 2;
`rhi_wait_frame` blocks until the frame submitted two frames ago is done and is the frame boundary
(command lists and transient bind groups of that slot recycled); `rhi_frame_slot` names the slot for
per-frame resources outside the RHI. `rhi_wait_idle` idles the GPU; `rhi_collect_garbage_now` also
carries out every deferred destroy (`port/rhi/rhi.h`, commands).

**Threads.** A list may be recorded on one thread and ended, submitted and presented on another
(the window's render thread, [PLATFORM.md](PLATFORM.md#the-render-thread)) on Vulkan and Direct3D 12;
OpenGL and Direct3D 11 run each call at once on one context and set
`RhiLimits.singleThreadCommands`: there the render thread makes every call, the OpenGL context
moved to a game-thread call's thread through the call guard and back at the render thread's next
job. Two threads never run in the backend at once: with a call guard
set (`rhi_set_call_guard`) every entry point that changes the device's state waits while the other
thread works, the queries listed in `rhi.h` do not, and `rhi_get_stats` then answers with the
counters the hand-over left (`rhi_call_guard_snapshot`) (`port/rhi/rhi_backend.c` (`RHI_GUARD`)).
A callback a backend makes in the middle of an entry point (`RhiPipelineBatch.wait`) may hand work
to the other thread (a display change's progress screen presents through it), so the renderer's
wait function makes the guard's wait again before the batch goes on (`rhi_call_guard_settle`;
`port/render/rd_pipeline.c` (`preWait`)): with OpenGL that takes the context back.
The swapchain's acquire, present and rebuilds also hold a recursive lock of their own
(`port/rhi/vk/vk_swapchain.c` (`vkr_swap_lock`), `port/rhi/d3d12/d3d12_swapchain.c`
(`dx_swap_lock`)), and `rhi_device_lost` reads an atomic flag. Without a guard every call runs at
once, as the tests and the tools have it.

**Frame slots and the submit thread.** With `RhiLimits.slotOverlap` (Vulkan with the timeline sync;
`ICO_VK_SLOT_OVERLAP=0` turns it off, and Direct3D 12, Vulkan's fence ring, OpenGL and Direct3D 11
keep one call at a time) the frame slots are apart: the submit thread
([PLATFORM.md](PLATFORM.md#the-render-thread), `port/render/rd_submit_thread.h` "the slots") ends and
submits picture N's list of slot A and presents its image while the render thread recycles slot B,
acquires B's image and records B's list. The device line is followed by `rhi_vk: frame slots: apart
(...)` or `one call at a time (<why>)`. The partition (`port/rhi/vk/vk_cmd.c`, header comment):

| state | written by | how it stays apart |
| --- | --- | --- |
| `frameIndex`, slot B's command pool, lists, descriptor pools, sets, deferred destroys, query pools, submit tag, acquire record | the recording thread | a list's handle tag names its slot (`VkrFrame.gen`, `vkr_get_cmd`), the list carries it (`VkrCmdList.slot`); nothing of the submit thread asks for the current frame (`vkr_cur_frame`) |
| slot A's lists (their end, unless the recording thread ended one before the hand-over), `waitValue` and acquire record (`VkrAcquire`) | the submit thread | the slot guard lets the recording thread recycle slot A only when no job of A is queued or running |
| `hzEpoch`, `stats`, `tsResult`, `occResult`, the textures' and buffers' tracking state | the recording thread | the submit thread's end, submit and present touch none of them |
| the counters an end, a submit and a present add | either | `VkrState.late`, atomic adds; `rhi_get_stats` adds them in, so the recording thread reads live counters while the submit thread works |
| the submission counter `timelineValue`, the submit history | the submit thread (any thread while it is idle) | the counter stored and read with `__atomic`; the history read only by the loss report |
| the queue (`vkQueueSubmit`, `vkQueuePresentKHR`, `vkDeviceWaitIdle`) | the submit thread while it works | every call that submits or waits idle is a call the guard holds until the submit thread is idle; `rhi_cmd_begin_occlusion`'s first use (its reset submit) waits for the guard first |
| the swapchain's acquire and present | the recording thread's acquire, the submit thread's present | the swapchain's lock (`vkr_swap_lock`); the present on the submit thread leaves a rebuild, a size change, the surface poll's size and a lost surface to the next acquire (`VKR_DEFER_*`, `vkr_take_deferred`, after the guard's wait), with the line `a present on the submit thread found <what>: the swapchain made again at the next acquire (N times so far)` (first 8, then every 100th) |
| the wait before the present (`rhi_wait_submitted`: the submit thread's job waits for its submissions to finish on the GPU before it presents, Frame rate Original on Android, `port/render/rd_submit_thread.h` "the GPU's end first", issue 179) | the submit thread | outside the swapchain's lock, so the recording thread's acquire runs beside it; the timeline sync only (`vkWaitSemaphores` and the counter read need no lock); it writes a progress pair of its own (`progPresentFor`; `rhi_gpu_progress` gives the older of it and the recording thread's fence wait, so the GPU hang limit counts it), `progFinished` by compare and swap, never `stats`; a failure logs `rhi_vk: the wait before the present waited S s for submission N (sync timeline); the GPU reached M` and is noted as any wait's loss; the other backends answer false; the verdict's samples before it read `rhi_submitted_finished` for the previous present job's number just before each call and, after a call of 2 ms or more that began with it still running (or the read failed), wait with `rhi_wait_value_ns` (one unbounded `vkr_sync_wait` for the previous present job's `rhi_last_submitted` number, never the job's own, no counter read first, the same progress pair; 0, `RHI_WAIT_NONE` on the fence ring and the other backends: the rule never decides there, or the wait's VkResult) and log `rhi_submitted_finished` (the timeline counter, read once, no wait) in their first 8 lines only |
| the object pools, the pipeline cache, the framebuffer and render pass caches | the recording thread | read only by the submit thread (a swapchain image's entry); a creation or destroy is not a slot call |

The slot calls the guard lets through (`rhi.h` `rhi_set_slot_guard`, `port/rhi/rhi_backend.c`
`RHI_GUARD_SLOT`): `rhi_wait_frame` (for the slot it recycles), `rhi_begin_commands`,
`rhi_end_commands` (the renderer ends a picture's scene list before it begins the present's own,
[RENDER.md](RENDER_PERF.md#the-presents-own-list); an end touches only its list's command buffer, of
its own slot's pool, and the atomic late counters, so it waits only while the other thread has a
job of its slot; `threadSlotsCell` ends a list beside the other thread's end and submit of the
other slot without a wait, and its submit, not a slot call, waits once), `rhi_create_bind_group`, `rhi_map_buffer`, `rhi_unmap_buffer`, `rhi_read_timestamps`,
`rhi_read_timestamps_busy`, `rhi_read_occlusion` and `rhi_acquire_backbuffer`, each when the slot
guard's `free` says the calling thread is the render thread, keeps no list of its own for the submit
thread and the submit thread has no job of that slot. Every other call that changes the device's
state waits as before. The acquire may come before the present of the picture before while the
swapchain has an image to spare (the spec's limit for an acquire without a timeout: no more images
acquired than `swapImageCount - minImageCount`, `vkr_acquire_ahead_ok`), else it waits for the
guard (`rhi_call_guard_settle`). Ahead it does not wait for an image (a timeout of 0, so it never
holds the swapchain's lock, and with it the present before, while the presentation engine frees
one); when none is free it waits for the guard and acquires again (`rhi_vk: an acquire beside the
submit thread found no image free: it waits for the present before (N times so far)`, first 8,
then every 100th). The present shows the oldest image acquired, and an image a failed
replay gave up in a slot with no job is taken over by the next acquire with its semaphore
(`vkr_acquire_backbuffer`). The invariants: the queue receives picture N's list and present before
anything of picture N+1 (the render thread submits nothing beside the submit thread), so every
picture's bytes are those of one thread; a slot is recycled only after its own jobs were submitted
and its fence passed; a command buffer is used by one thread at a time (recorded by the render
thread, ended by the submit thread after the hand-over's lock, or by the render thread before it
hands the list over). Tests: `rhi_test_common.c`
`threadSlotsCell` (`rhi_vk*`), `rd_submit_queue`, `rd_thread_ab` (`--repeat 3`), and the TSan
tree's `rd_tex_test`.

**Formats** (`RhiFormat`): RGBA8 UNORM (alpha holds raw [GS](ARCHITECTURE.md#terms) alpha, 0x80 =
1.0), RGBA8 UINT (the exact integer blend's targets), R8 UNORM and UINT, R16 UINT, RGBA16F, D32F,
D32F_S8 (the scene's depth-stencil; the Vulkan backend may back it with D24S8,
`RhiLimits.depthStencilFormatName`), BGRA8 (the swapchain), BC1/2/3/7 (texture packs, only with
`RhiLimits.bcTextures`, copy-destination and sampled only), R32 UINT (the scene depth's bits for the
fog), RGBA32 UINT (the VU vertex pre-pass's record planes, a colour target and copy source: a
colour attachment and sampled on every Vulkan device by the specification's required format
support, a render target at Direct3D 12 feature level 11_0; D3D12 makes it typeless, viewed UINT,
[RENDER.md](PIPELINES.md#the-vertex-and-triangle-pre-passes)), RGBA16 UINT (the aura's row sums,
ROWBOX, `port/render/rd_aura_box.c`: a colour target and sampled with Load, never blended; Vulkan's
required format support, Direct3D 11 and 12 typeless viewed UINT, OpenGL `GL_RGBA16UI`, which
OpenGL 3.0 and OpenGL ES 3.0 render to; [WORK_BUFFERS.md](WORK_BUFFERS.md#the-auras-feedback-read)). Vertex formats are F32x1..4, U8x4 UNORM and UINT, U16x2 UINT, U32x1 (`port/rhi/rhi.h`,
formats).

**Resources.** Buffers have a usage mask and a memory kind: DEVICE (static meshes), UPLOAD (the
per-frame ring, persistently mapped) or READBACK. Textures take a size, mip levels, a format, a
usage mask and a sample count (2, 4 or 8 from `RhiLimits.msaaCounts`: multisampled targets are never
copied or read back, only resolved by `rhi_cmd_resolve_color` or read by a shader). **The in-pass
resolve** (`RhiLimits.resolveInPass`): a colour attachment's `resolve` texture (single-sampled, its
format and size) takes the mean of each pixel's samples at the pass's end, inside the pass, so the
multisampled one can be `RHI_STORE_DONT_CARE`; `RHI_TEX_TRANSIENT` makes an attachment that lives in
its passes only (never loaded, stored, sampled, copied or read back). `RHI_TEX_DEPTH_ALONE` on a
`D32F_S8` copy destination whose stencil nothing reads makes `rhi_cmd_copy_texture` into it copy the
source's depth aspect alone (Vulkan: `VkImageCopy`'s aspect mask `DEPTH` on both sides), the stencil
left undefined; the other backends copy both aspects
([WORK_BUFFERS.md](WORK_BUFFERS.md#the-depth-copied-without-its-stencil)). Vulkan with dynamic rendering
and 4 samples: `VkRenderingAttachmentInfo.resolveMode` AVERAGE, `VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT`
in lazily allocated memory where the device has it (`vk_resource.c`); the VkRenderPass path (no
resolve attachments), OpenGL, Direct3D 11 and 12 say false (the caller asks for neither there).
`RhiLimits.standardSampleLocations` is Vulkan's `standardSampleLocations`. Used by the lamps'
`lowresms` alone ([RENDER_POST.md](RENDER_POST.md#the-lamps-glow-for-less)); the scene's MSAA is
unchanged. STORAGE and
INPUT_ATTACHMENT usages exist for the destination read and the [local read](#local-read).
`rhi_buffer_note_written(b, hi)` tells the backend that the CPU wrote nothing at or past byte `hi`
of an UPLOAD buffer since the frame slot began (the frame's first call sets the mark, later ones
raise it); the renderer's ring calls it from every allocation (`rd__ring_alloc`). Direct3D 11 writes
only the bytes under the mark from its CPU copy at a submit ([Direct3D 11](#direct3d-11), **The
written mark**); Vulkan, Direct3D 12 and OpenGL read the mapped memory itself and ignore it. Create
and destroy are not frame-safe:
destruction is deferred until the frames that may use the handle have retired (`port/rhi/rhi.h`,
resources).

**Views** (`RhiViewAspect`, a sampled-texture binding's `aspect`): COLOR the texture's own view;
DEPTH a depth-stencil's depth (the fog, the crack filler, the MSAA resolves); UINT the RGBA8_UINT
view of an `RHI_TEX_UINT_VIEW` texture (`RhiLimits.uintView`); STENCIL a single-sampled sampled
D32F_S8's stencil as unsigned integers (HLSL `Texture2D<uint4>`, read with `Load`, the texture in
DEPTH_READ), where `RhiLimits.stencilView`: Vulkan a `VK_IMAGE_ASPECT_STENCIL_BIT` view made with
the image beside its depth-only view (`vk_resource.c`), the depth-stencil read-only layout as the
depth's; Direct3D 12 an SRV of plane 1 of the `R32G8X24_TYPELESS` resource as
`X32_TYPELESS_G8X24_UINT` (`d3d12_pipeline.c`); Direct3D 11 the same format's SRV made with the
texture (`D11Texture.srvStencil`); OpenGL a `glTextureView` of the `GL_DEPTH32F_STENCIL8` storage
whose `GL_DEPTH_STENCIL_TEXTURE_MODE` is `GL_STENCIL_INDEX` (`GlTexture.stencilView`; the texture
itself keeps the depth mode), bound without a sampler object. The value arrives in red on Vulkan
and OpenGL and in green on Direct3D (`RhiLimits.stencilViewChannel` 0 or 1); a shader takes the
channel from its constants. The shadow count's one draw is the only reader
([WORK_BUFFERS.md](WORK_BUFFERS.md#the-shadow-count-in-one-draw)).

**States** (`RhiState`): UNDEFINED, RENDER_TARGET, DEPTH_WRITE, DEPTH_READ (test without write, also
sampleable; a stencil-only writer uses DEPTH_WRITE with `depthWrite` false), SHADER_READ, COPY_SRC,
COPY_DST, PRESENT, STORAGE and RENDER_TARGET_READ. A barrier is needed only when a texture changes
state: two writes in the same state are ordered by the backend. STORAGE is the exception on every
backend: fragment shader stores are ordered within a pass (the interlock or ROV) and by the barrier
that takes the texture out of STORAGE, not across two passes that leave it there (the Vulkan hazard
tracking records attachment and transfer writes only; OpenGL's `glMemoryBarrier` and D3D12's
transition go at that barrier), so two storage passes on one texture have a barrier out of STORAGE
between them, which the renderer's `endPass` always records (`port/rhi/rhi.h`, commands;
`port/render/rd_replay.c` (`endPass`)). Buffers have no barriers: a buffer
copy is made visible to every later read and waits for every earlier read of its destination, and
so is a texture-to-buffer copy into a device buffer a shader reads (one made for vertex, index,
uniform or storage reads: the pre-pass's record buffer). The Vulkan backend folds that copy's wait
into the copy's own hazard barrier and holds its visibility back as a memory barrier the next pass,
copy or command issues with its own (`VkrCmdList.pendMemDst`); D3D12 moves the buffer to
COPY_DEST and back to GENERIC_READ around the copy (`port/rhi/rhi.h`, commands
(`rhi_cmd_copy_texture_to_buffer`); `port/rhi/vk/vk_cmd.c` (`vkr_hz_copy`, `vkr_flush_barriers`)).
The one other buffer write is a vertex shader's store into a buffer made with
`RHI_BUF_STORAGE_WRITE` and bound as `RHI_BIND_STORAGE_BUFFER_RW` (the VU record written by the
pre-pass's vertex shaders, [PIPELINES.md](PIPELINES.md#the-vertex-and-triangle-pre-passes), the record's two writes), only where
`RhiLimits.vertexStores`; the passes that store are bracketed by `rhi_cmd_buffer_store_begin` (the
stores after every earlier read, copy and store of the buffer) and `rhi_cmd_buffer_store_end` (the
stores visible to every later vertex, index, uniform, storage and copy read). On Vulkan each is a
memory barrier held back with the list's deferred barriers (`pendMemDst`, with
`VK_ACCESS_SHADER_WRITE_BIT` in `pendMemSrc`), so the end of one store pass and the begin of the
next go out as one barrier with the next pass's own; the first scope of a pipeline barrier holds
every command submitted before it, so the other frame slot's reads are ordered too. D3D12,
Direct3D 11 and OpenGL report `vertexStores` false in this release and their bracket returns false
(Direct3D 11 for good: feature level 11_0 has no vertex shader UAVs; D3D12 would need the buffer's
UNORDERED_ACCESS transitions and UAV barriers, OpenGL `glMemoryBarrier`) (`port/rhi/rhi.h`, commands
(`rhi_cmd_buffer_store_begin`); `port/rhi/vk/vk_cmd.c` (`rhi_cmd_buffer_store_begin`)).
`RhiLimits.validationLayer` says the Khronos validation layer is loaded (Vulkan only), for the
ordering only its synchronisation checks need (the record's draws each in a pass of their own,
its dispatches each in a bracket of their own,
[PIPELINES.md](PIPELINES.md#the-vertex-and-triangle-pre-passes)). The same record written by
compute dispatches where the vertex shaders cannot store has the compute twin of this bracket,
below.

### Barrier scopes and the submission wait

Issues 179 and 211: a Mali-G52 MC2 (Arm's driver r32p1) and an Adreno 710 (Qualcomm's driver
512.800.80) lost the graphics device at the first pictures of the first 3D scene, three starts in
a row each, on the release that narrowed the buffer barriers and brought the polled submission
wait. The Mali ran the release before without a loss (its log); there is no log of the Adreno 710
on the release before. No cause is proven. Those two changes are each a switch, chosen once a
device is picked and before it is made (`vk_device.c` `vkr_tile_rule_apply`, the pure rule in
`rhi_tile_rule.c`):

- **The barrier scopes** (`VkrState.tile.wide`, `RhiLimits.wideBarriers`). `narrow` is the next
  section's: each buffer barrier names only the stages that can touch the buffer, the opening
  barrier only attachments, the copies' half of the order between lists in the closing barrier,
  and the renderer's texture uploads and fog table after the VU pre-pass. `wide` is the order
  before the narrowing, field for field: every buffer barrier's earlier and later stages are
  vertex input, the vertex and fragment shaders, the compute shader where the compute record
  exists and the transfer stage, with every read access and the transfer's writes
  (`vkr_buf_wide_stages`, `VKR_BUF_WIDE_ACCESS`), a buffer copy's wait always holds the transfer
  stage, a copy into a buffer shaders read waits at the shader stages and vertex input alone
  (`vkr_hz_copy`; the transfer stage only for a hazard of the list), a buffer copy keeps the list's
  texture-copy hazard record (a later texture copy of either buffer makes its own buffer barrier),
  the opening barrier holds colour output, the depth tests and the transfer stage on both sides
  with their writes and reads, the closing barrier the host's read alone, and the renderer records
  the texture uploads and the fog's table before the meshes and the pre-pass
  (`port/render/rd_upload_late.h`, `rd__upload_late_reserve`). `rhi_vk_scope.c` checks the wide
  barriers field for field through the tests' barrier trace (`rhi_vk.h`
  `vkr_test_barrier_trace`). The picture is the same either way (ordering only; `rd_scope_ab`,
  `rd_scope_ab_tiler`).
- **The submission wait** (`VkrState.tile.polled`, `RhiLimits.polledWait`). `polled`: a frame
  slot's recycle wait that blocks past 50 ms becomes 4 ms timed waits reading the slot's query
  results and the submission counter while its work is in flight (`vk_tsclock.c`, the trace of
  issue 123's stalls), and `VK_KHR`/`VK_EXT_calibrated_timestamps` enabled where offered.
  `single`: one wait without a time limit, nothing of the slot read while its work runs, the
  extension not enabled (`vkr_tsclock_pick`; `ICO_VK_CALIBRATED_TIMESTAMPS=0` still turns it off
  alone). What the stall diagnostics lose with it: the `rd: GPU clock` line of a stalled replay has
  no trace (which of its stamps were written while the CPU waited, the longest stretch with
  nothing new, a second run of its first list), and the replay's start is placed from its wait's
  end instead of on the CPU's clock. The CPU's times of the wait, the counter restarts and the
  unwritten stamps are still measured.

There is no setting: both are `wide` and `single` on every tile-based phone GPU
(`rhi_tile_phone`: every Android GPU, and iOS through MoltenVK; the device table's `TILE_PHONE`,
rows `android` and `ios`, [DEVICE_TABLE.md](DEVICE_TABLE.md)) and `narrow` with the polled wait
elsewhere, Macs (MoltenVK on macOS, whatever the GPU) and Qualcomm or Turnip desktops included.
One phone exception, the scopes alone: Imagination's GPUs on Android run the narrow scopes (the
device table's `NARROW_SCOPES`, row `powervr-android`; the wait stays single), because the owner's
Pixel 10 Pro Fold is bound by its GPU in the boat scene with the VU pre-pass and the uploads held
behind the picture before's fragment work, and the two phones that lost the device under the
narrow scopes were a Mali-G52 and an Adreno 710; every Mali and Adreno keeps the wide ones. A
start after a lost one there runs exactly what every other phone GPU runs after one (the wide
scopes, the single wait, the VU pre-pass off). The gain is measured by the VU pre-pass's
compute-stage line ([RENDER_PERF.md](RENDER_PERF.md#the-split-lines)). The
loss ladder (`ICO_LOSS_ROW` from `port/platform/diag_host.c`, the line `ico_pc: loss ladder:
...`; never written to the settings): on a desktop a start after a lost one runs the wide scopes,
after two lost starts in a row the single wait too; on a phone, whose scopes and wait are those
already, a start after one lost start keeps the VU pre-pass with every other attempt off
(`RhiTileRule.prepassKept`; each attempt reads `ICO_LOSS_ROW` itself, the index compaction in
`rd_vu_compact.c` `lossRowOff`), and one after `RHI_TILE_PREPASS_ROW` (2) or more lost starts in a
row draws without the VU pre-pass too (`RhiTileRule.noPrepass`, `RhiLimits.vuPrepassLoss`, what the Adreno 740's device-table row does;
the renderer's `rd: VU pre-pass: off by the loss ladder (...)`; `[dev] vu_prepass = true` written
in the file passes it, as it passes the table). Direct3D 11, Direct3D 12 and OpenGL (ES) change
nothing. The start-up loss bisect replays under the lost start's row (one less than this start's;
`window_host.c`). The lines, at the device's start, that the reporter's next log is read by:

    rhi_vk: barriers: wide (a tile-based phone GPU, Arm, vendor 0x13B5): every buffer barrier waits for ...
    rhi_vk: submission wait: single (a tile-based phone GPU, Arm, vendor 0x13B5): one wait without a time limit for a frame slot, ... (a stalled replay's start is placed from its wait's end, not on the CPU's clock)
    rhi_vk: timestamps: 48 valid bits, ...; calibrated with the CPU's clock: off (the single submission wait: single (tile-based phone)) ...
    rhi_vk: VU pre-pass: kept on a tile-based phone GPU after a lost start (Arm, vendor 0x13B5; the loss ladder takes every other attempt off this start and the pre-pass only after 2 starts in a row lost the device; nothing written to the settings)
    rhi_vk: VU pre-pass: off for this start on a tile-based phone GPU (Arm, vendor 0x13B5; 2 starts in a row lost the graphics device; nothing written to the settings): ...

(the last only after a lost start; on a desktop after a lost start: `wide (the previous start lost
the graphics device: this start only, nothing written to the settings)`; on Imagination's phone
GPUs `narrow (a tile-based phone GPU, Imagination, vendor 0x1010: the device table's
NARROW_SCOPES, Imagination's GPUs on Android; every other phone GPU keeps the wide scopes)`, the
summary's words `narrow (the phone's row)`, and after a lost start there `wide (a tile-based phone
GPU, Imagination, vendor 0x1010; the previous start lost the graphics device: the device table's
narrow scopes not taken this start, nothing written to the settings)`), and the summary's
profile words end `, barriers wide (tile-based phone), submission wait single (tile-based
phone)`. With both present and no loss, one of the two was the cause. The tests alone pick a path:
`ICO_VK_FAKE_VENDOR=<id>` (`0x13B5`) makes the device that vendor's phone GPU for this rule alone,
nothing else, and `ICO_VK_FAKE_SCOPES=wide` or `narrow` the scopes alone (the wait stays the
device's) (`rhi_vk_scopes_arm`, `rhi_vk_scopes_wide`, `rhi_vk_scopes_arm_narrow`,
`rhi_vk_scopes_mac`, `rhi_vk_clock_arm`, `rd_scope_ab`, `rd_scope_ab_tiler`,
`rd_vuprepass_selftest_lossrung`; `ICO_VK_FAKE_VENDOR=0x1010` gives Imagination's phone GPU and
its narrow scopes: `rhi_vk_scopes_powervr`, `rhi_vk_scopes_powervr_loss` with `ICO_LOSS_ROW=1`,
`rhi_vk_scopes_qualcomm` the wide scopes on Qualcomm's).

`RhiLimits.tilePhone` carries the phone decision to the renderer, whose other changes of the
narrowing release in that scene also run as the release before ran them there: the VU skin check issues no ring stamp, no stamp clear
value and no careful compiles ([VU_SKIN_CHECK.md](VU_SKIN_CHECK.md)). `RhiLimits.storePassTarget`
(the Intel driver row, `rhi_pass_row.h`, or the subpass read on) is where the VU record's store
passes begin on their throwaway target (`port/render/rd_vu_rec_sink.h`); elsewhere, phones
included, they begin without an attachment, as before.

### Buffer barriers' scopes

The narrow scopes (where the GPU is not a tile-based phone GPU, and on Imagination's phone GPUs
by the device table's `NARROW_SCOPES`;
[the section above](#barrier-scopes-and-the-submission-wait)): every Vulkan buffer barrier names
only the stages that can have touched that buffer, and a command list's opening barrier only the
attachment stages (issue 179). A pipeline barrier's
first scope is every command recorded or submitted before it at the stages its source mask names,
whatever they used, and its second scope holds every later command at its destination stages: a
fragment-side stage in the first and a vertex, compute or transfer stage in the second make all
later vertex, compute and copy work, the next picture's included, wait for every pixel before it.
On a tile-based GPU that is the overlap of a picture's uploads, VU record and vertex work with the
picture before's fragment work. With the fragment stage in the compute bracket's begin and in a
buffer copy's wait, and colour output and the transfer stage on both sides of one opening barrier,
each would join the two: on the Mali-G52 of issue 179 the record's dispatches and every vertex
after them would wait for the previous picture's last pixel.

- **Earlier uses** (a copy's wait, a bracket's begin; `vkr_buf_earlier_stages`): vertex input for a
  buffer made as a vertex or index buffer; the vertex shader (and the compute shader where
  `computeStores`) for a uniform or storage buffer; the fragment shader for a uniform buffer, and for
  a storage buffer only once a fragment module that declares one has been made
  (`VkrState.fragmentStorage`, set by `rhi_create_shader` through `vk_spirv_scan.c`, before the
  module can be in any pipeline; the line `buffer barriers: fragment shader NAME declares a storage
  buffer: from here ...`); the transfer stage once a copy has touched the buffer
  (`VkrBuffer.copied`). Binding a buffer as any of those needs its usage bit (`VkrBuffer.vkUsage`),
  and a shader reaches a storage buffer only through a resource its module declares. None of
  `port/shaders`' 105 fragment modules declares one (they read the frame's and the draw's uniform
  blocks; the VU programs hand the record's planes to the pixel side as flat varyings), so the mesh
  arena and the VU record are reached by vertex input, the vertex and the compute shaders alone. The
  uniform ring and the bone ring are host-written mapped memory per frame slot: no GPU barrier is
  theirs.
- **Later uses** (a copy's or a bracket end's visibility; `vkr_buf_later_stages`): the usage's,
  fragment shader included (a later module may read the buffer); a fragment stage there holds only
  later fragment work.
- **A buffer copy's wait** (`rhi_cmd_copy_buffer`) holds the transfer stage only when a copy between
  a texture and either buffer is pending in the list (its hazard record), and always on the global
  barrier path (`ICO_VK_GLOBAL_BARRIERS=1`, which keeps no hazard record): an earlier buffer copy's
  own second barrier holds the transfer stage, the stores' bracket end holds it, and earlier lists
  end with it. That alone does not keep a copy from waiting for earlier fragment work: an execution
  dependency covers every command in its scopes, so a barrier with the fragment shader in its first
  scope and the transfer stage in its second (a texture upload over a sampled texture,
  `SHADER_READ` to `COPY_DST`) holds every later copy of the list, and the copy's own second barrier
  passes the wait on to the vertex and compute work that reads its destination. So the renderer
  records the mesh uploads and the VU pre-pass before its texture uploads and the fog's table
  (`port/render/rd_upload_late.h`; `rhi_vk_scopes`' list G: that hold recorded before the record in
  the old order, none in the new). What can still hold the record: the closing barrier of the list
  before orders its copies before this list's transfers, so a copy out of a render target at the
  end of the picture before (its own barrier waits for colour output) holds the mesh copies, and the
  record after them, behind that pass's fragment work; the hold lines name such barriers. The gain
  on the Mali of issue 179 is a hypothesis until its log shows it.
- **Between lists**: attachment writes and reads are ordered by the opening barrier (colour output
  and the depth tests on both sides), transfer writes and reads by the barrier every list ends with
  (`rhi_end_commands`: the transfer stage on both sides beside the host read; not counted in
  `barriers`, as before). The barrier counts are unchanged (`rd_perf`'s exact counts).
- **The count** (`RhiStats.fragmentHolds`, `vk_cmd.c` `vkr_hold_note`): every `vkCmdPipelineBarrier`
  whose first scope holds a fragment-side stage (or a mask holding all) and whose second holds a
  stage before them. Counted where each barrier is recorded, a few dozen a picture, none a draw,
  by kind and site (`RhiStats.holdSites`): the kind `RHI_HOLD_KIND_VERTEX` when the second scope
  holds the top of the pipe, indirect, vertex input, a pre-rasterisation shader or compute (the
  picture's VU record and vertex work wait), `RHI_HOLD_KIND_COPY` when it holds the transfer stage
  alone (later copies wait; vertex work only where a copy's own barrier passes it on; every copy out
  of a render target is one). Each site and kind logs its first 8, then nothing, with the masks:
  `rhi_vk: barriers: one holds every later vertex, compute and copy command (the next picture's
  too) behind the fragment work before it: SITE (first scope 0xS, second 0xD, N image barriers); K
  of this kind at this site (the first 8 of each said; the counts in the 10 s summary)`, or `... one
  holds every later copy (vertex and compute work only through a copy's own barrier) ...`; the 10 s
  summary's `window: CPU walk ms ...` line ends with `; barriers holding fragment work per replay: V
  before vertex or compute work, C before copies only (vertex/copy by site: the passes' and copies'
  own 0.00/1.00, ...)` (`port/render/rd_perf.c`, only sites with any). The sites:
  the opening barrier, the held-back barriers sent before a command, a pass's or copy's own barrier,
  a buffer copy's wait, the global barriers, the external compute's bracket. Expected ones: a
  texture upload over a sampled texture (the copy waits for the sampling), the copies of a snapshot
  or readback after a pass, FidelityFX's bracket (`ALL_COMMANDS` on both sides). One to read with
  care: the held-back bracket end joined in one call to a transition out of `SHADER_READ` (the
  pass's barrier then holds both); the renderer keeps the record's end apart with the timestamp it
  writes before list 0 (`RD_PERF_TS_LISTS` sends the held-back barriers), so it appears only on a
  device without timestamps. On a device with vertex stores the second store pass's barrier also
  joins the bracket to the throwaway target's attachment hazard (colour output to colour output,
  `rd_vu_rec_sink.c`): a hold there each replay with one target, so the store passes take two
  throwaway targets in turn (no store pass of a list begins on a target written before in it: a
  release replay makes two, pass V and pass T). Measured on lavapipe under the validation layer
  (`rd_display_change_2x`, six replays after its 2x switch, four store passes a replay there: the
  layer's runs give each record draw a pass of its own): 33 holds with one target, 25 with two, 17
  with four; the release run's two passes need two.
- **Validation.** The layer's synchronisation checks with their default settings (layer 1.4.309)
  take no shader's buffer read into account: a copy over a buffer a fragment shader read, with no
  barrier at all, passes. `rhi_vk_scopes*` run with `VK_KHRONOS_VALIDATION_SYNCVAL_SHADER_ACCESSES_HEURISTIC=true`,
  under which that write after read is reported (checked with the fragment stage taken out of the
  copy's wait) and the narrowed scopes are clean.

(`port/rhi/vk/vk_cmd.c` ("Buffer barriers", `vkr_open_barrier`, `rhi_end_commands`,
`rhi_cmd_copy_buffer`, `vkr_store_open`, `vkr_hold_note`); `vk_resource.c`
(`vkr_note_fragment_storage`); `vk_spirv_scan.c`; `port/rhi/test/rhi_vk_scope.c`.)

### Compute dispatch (the VU record)

The RHI's one compute use (issue 179: the Mali-G52 MC2 under driver r32p1 offers no
`vertexPipelineStoresAndAtomics`, so the record stores above never engaged there and the record
went on through three `RGBA32_UINT` targets and six copies, 14.6 of 64 ms GPU a picture). A
compute shader's storage writes need no feature bit, and the pre-pass's entries have no vertex
input, so the same entries run as compute entries and store the same words
([PIPELINES.md](PIPELINES.md#the-vertex-and-triangle-pre-passes), the record's three writes).

- **The pipeline.** `RhiPipelineDesc.compute` (a shader made with `RHI_STAGE_COMPUTE`) makes a
  compute pipeline from the same description, layouts alone (every fixed-function field left
  zero): the same `RhiPipeline` handle, pool, cache file and debug name as a graphics one, so the
  renderer's pipeline cache, `rhi_create_pipelines*` and the crash notes need nothing new. Vulkan:
  `vkCreateComputePipelines` under the same compile lock, `VkrPipeline.bindPoint` COMPUTE;
  `vkr_pipeline_fits` counts the compute stage's descriptors for it and refuses one without
  `computeStores` (`computeStores` in the log's limit name).
- **Bind slots.** `RhiBindSlot.stages` may name `1 << RHI_STAGE_COMPUTE`; Vulkan maps it to
  `VK_SHADER_STAGE_COMPUTE_BIT`; Direct3D 12 (`dx_visibility` masks the vertex and fragment bits),
  Direct3D 11 (`d11_bind_entry` binds by those bits) and OpenGL (no stages) ignore it. The
  renderer's group 0 and the pre-pass's group 1 name it beside the vertex stage, so one layout
  serves both kinds.
- **The bind point.** Vulkan binds pipelines and descriptor sets per bind point, and the list's
  bind cache is one per list: `rhi_cmd_set_pipeline` marks every group dirty when the bind point
  changes (else the first graphics draw after the record would find the graphics bind point's sets
  as they were before it), descriptor binds and `rhi_cmd_external_end`'s rebind use the pipeline's
  bind point, and a draw with a compute pipeline bound is skipped. `rhi_test_compute.c` checks it
  (a store draw after a dispatch must store into its own group's buffer).
- **The dispatch.** `rhi_cmd_dispatch(cl, gx, gy, gz)` outside render passes, the list's deferred
  barriers and dirty groups flushed first; refused (logged, the first 8) inside a pass or without
  a compute pipeline; counted in `RhiStats.dispatches` (not in `draws`).
- **The bracket.** `rhi_cmd_buffer_compute_begin` / `_end` are the store bracket with the compute
  shader as the writing stage, held back the same way (the first dispatch or `set_pipeline` flushes
  the begin; V's end and T's begin go out as one call). Wherever the compute stores are offered the
  stages that can touch a uniform or storage buffer include the compute shader ([Buffer barriers'
  scopes](#buffer-barriers-scopes), `vk_cmd.c` `vkr_buf_earlier_stages`): the compute builds read
  the arena's stream (t0) and the ring (t5), and their stores are read by the next vertex shaders.
- **The offer.** `RhiLimits.computeStores` (with `computeStoresOff`, why not): Vulkan where the
  graphics queue's family takes compute work, never gated on the external compute's
  `RhiComputeCaps.ok` (subgroups and storage image formats are not needed here);
  `ICO_VK_FAKE_NO_COMPUTE_STORES=1` reports it absent; the device table's `COMPUTE_RECORD_OFF`
  (`vk_device.c` `vkr_vu_plain_only`) is the hook for a driver whose compute builds misbehave (no row).
  The device line: `compute record stores: offered (queue compute yes, vertex stores no)` or `not
  offered: <why> (...)`. Direct3D 12, Direct3D 11 and OpenGL report false in this release (their
  bracket refuses, a dispatch is a no-op logged once: D3D12 compute pipelines and UAV barriers,
  Direct3D 11 CS 5.0 and OpenGL 4.3 compute are later work; the renderer never asks there).

(`port/rhi/rhi.h` (`RhiPipelineDesc.compute`, `RhiLimits.computeStores`, `rhi_cmd_dispatch`);
`port/rhi/vk/vk_pipeline.c` (`vkr_pipe_prepare`), `vk_cmd.c` (`rhi_cmd_set_pipeline`,
`rhi_cmd_dispatch`, `rhi_cmd_buffer_compute_begin`), `vk_device.c` (`vkr_compute_stores`).)

**Bind groups.** One fixed slot model for every program: group 0 the per-frame uniforms (b0), group
1 the per-draw uniforms (b1; the VU programs' b2, b3), the VU vertex stream (t0) and the vertex
pre-pass's record (t4), group 2 the
textures t1..t4 and samplers s1..s4. Backends map these onto descriptor sets or root parameters; rd
never sees the mapping. Binding types: uniform buffer, storage buffer, sampled texture, sampler, a
dynamic uniform buffer whose offset is given at bind time (`rhi_cmd_set_bind_group_offsets`, at most
`RHI_MAX_DYNAMIC_OFFSETS` (4) a layout, so one group serves every draw reading a block of one size
from one buffer), storage texture, input attachment, and a storage buffer vertex shaders write
(`RHI_BIND_STORAGE_BUFFER_RW`, a u register: Vulkan a storage buffer descriptor at binding 48 +
slot, D3D12 a UAV range, OpenGL the SSBO binding 16 + slot, where `tools/spirv_to_glsl.py` moves the
SPIR-V's 48 + u; Direct3D 11 refuses the layout). Bind groups are transient: valid for the
current frame only (`port/rhi/rhi.h`, bind groups).

**Pipelines and passes.** `RhiPipelineDesc` carries the two shaders, the layouts, vertex bindings
and attributes, topology (triangle list or strip, line list, point list), up to
`RHI_MAX_COLOR_TARGETS` (3: the VU vertex pre-pass draws its record's three planes; every other
pass one target) blend states with dual-source factors (`RHI_BF_SRC1_*`, only with
`RhiLimits.dualSourceBlend`), the depth-stencil state (depth grows with GS Z: GS GEQUAL is GEQUAL),
colour and depth formats, a sample count and `dstRead`: NONE, STORAGE (the target bound as a
rasterizer-ordered storage texture, no colour target) or ATTACHMENT (colour attachment 0 read as an
input attachment in rasterization order, Vulkan only), and `noRaster`: no rasterization, no
fragment shader and no colour target, the vertex shader's stores the pipeline's whole work (Vulkan
`rasterizerDiscardEnable`, OpenGL `GL_RASTERIZER_DISCARD` while it is bound and off again at the pass's end, since it makes `glClear` a no-op, ignored by D3D12 and
Direct3D 11, which never report vertex stores; OpenGL ES reports them where the vertex stage takes
3 storage blocks, its store bracket a `glMemoryBarrier` with the storage bit at the begin and every
read's bit at the end), drawn in a pass without attachments (a size and
nothing else; the legacy path's subpass without attachments) or in one whose colour target the
pipeline names with a write mask of 0 (the renderer's store passes: `port/render/rd_vu_rec_sink.h`,
no pass of its begins without an attachment). Culling is always off: the GS has none. A
render pass names its colour and depth attachments with load ops (LOAD, CLEAR, DONT_CARE) and store
ops (STORE, or DONT_CARE so a tile-based GPU can skip the write-back) (`port/rhi/rhi.h`, pipelines,
passes), its size, and optionally an area inside it (`RhiRenderPassDesc.area`, x, y, w, h; w or h 0,
a zeroed desc, is the whole size): the part the pass loads, draws and stores. On Vulkan it is the
render area (below); every draw of the pass must lie inside it, the default scissor is the area,
every scissor set in the pass is cut to it, and the default viewport stays the whole size. D3D11,
D3D12 and OpenGL ignore it (no tiles to spare; the caller's draws lie inside it anyway), so a
CLEAR load with an area clears the area on Vulkan and the whole target elsewhere: the renderer
gives no area to a pass that clears ([WORK_BUFFERS.md](WORK_BUFFERS.md#the-pass-area)).

**Several pipelines at once.** `rhi_create_pipelines(descs, n, out, batch)` creates a set of
pipelines with the driver's compiles on worker threads: the logical cores less one, at least one, at
most `RHI_PIPELINE_THREADS_MAX` (8), each with an 8 MB stack. What the backend keeps in its own
tables (the pool slots, Vulkan's pipeline layouts, D3D12's root signatures) is made on the calling
thread before the workers start and filled in after they finish, so the workers call nothing but
`vkCreateGraphicsPipelines`, through the one `VkPipelineCache` (which the Vulkan specification makes
internally synchronised), or `ID3D12Device::CreateGraphicsPipelineState` (the device is free
threaded). Vulkan's workers are SDL threads (a backend built without SDL compiles on the calling
thread); D3D12's are Win32 threads. `out[i]` is `descs[i]`'s pipeline or 0, each failure logged
as `rhi_create_pipeline` logs it, and the call returns the count made. The optional
`RhiPipelineBatch` takes a wait function, which the calling thread calls about every
`RHI_PIPELINE_WAIT_MS` (50) with the number finished; it may use the RHI meanwhile (the renderer's
start-up screen presents frames from it), since the workers touch nothing but the driver. It hands
back each pipeline's compile time as the worker measured it around the driver call, and the threads
used; its `maxThreads` (0: the count above) caps the workers on both backends, the renderer's
careful start-up set taking 1 ([RENDER.md](PIPELINES.md#the-start-up-set)). `rhi_create_pipeline` stays the single creation, the same three steps on the calling thread
(`port/rhi/rhi.h` (`rhi_create_pipelines`); `port/rhi/vk/vk_pipeline.c`,
`port/rhi/d3d12/d3d12_pipeline.c`).

**One compile at a time.** On a driver whose compiler is not thread-safe
(`rhi_driver_compiler_serial` in `port/rhi/rhi_driver_version.c`, the device table's row
`powervr-b-series`, [DEVICE_TABLE.md](DEVICE_TABLE.md): Imagination's PowerVR, vendor
0x1010, whose driver text names the B-Series, at any Vulkan version; issue 188,
Moto G54 with a BXM-8-256 on driver 1.15@6133110, where Imagination's answer on that driver is to
keep shader module and pipeline creation off two threads at once) Vulkan compiles on one thread
(`vkr_pipe_threads_for`: the start-up set, the careful set and the background finisher alike) and
holds one SDL mutex around every `vkCreateShaderModule` (`vk_resource.c`) and
`vkCreateGraphicsPipelines` (`vk_pipeline.c` `vkr_pipe_compile`), so a pipeline a draw makes on
first use on its own thread waits for a background compile in flight instead of running beside
it; the compile time logged is the call's own, not the wait. The pipeline cache object is the
compiles' too, so its reads (`vkGetPipelineCacheData` in `rhi_pipeline_cache_save`, the exit's write
and `rhi_pipeline_cache_size`) take the same lock when it is free and are left out when a compile
holds it, never waiting for one (the lazy tick and the set's end save again; the size is the last
one read): `rhi_vk: pipeline cache: not written now, a pipeline is being compiled (one at a time
on this driver; N times)`, the first 8, then every 100th. `RhiLimits.serialPipelines` names the
reason (NULL elsewhere and on the other backends), and the device's start logs `rhi_vk: pipelines:
one at a time (PowerVR B-Series: the driver's compiler is not thread-safe)`; the window then gives
the driver 60 s per creation before the game starts ([PLATFORM.md](PLATFORM.md#diagnostics)).
`ICO_VK_FAKE_SERIAL=1` takes the rule on any Vulkan device (`rhi_vk_serial`). The D-Series DXT-48
(driver 26.1, Vulkan 1.4) keeps the parallel compiles.

The same rule holds on one Adreno: the row `adreno-640-qualcomm` (Qualcomm's own driver by its id
on device 0x06040001, the owner's Pixel 4 XL on driver 512.490). There the cause is inferred, not
proven: its three device losses and three recovered GPU hangs were GPU hangs of about 0.42 s with
no progress at the first draws of pipelines made just before, and those the log can name were made
on several threads at once (the VU pre-pass self-test's batch of 14 on 7 threads, the twins'
queue's background batches beside the drawing thread's own creations, the skin probe's 3); the same
driver's cold-start checks drew wrong pixels through batch-made pipelines where pipelines of the
same description made one at a time drew right. Its start line: `rhi_vk: pipelines: one at a time
(Adreno 640 on Qualcomm's driver: the device table's row: this driver's GPU hung at the first draws
of pipelines made on several threads at once (inferred); every pipeline creation runs alone, the
start-up batches and the background queue on one worker, a first use on the drawing thread waits
for a creation in flight)`. A GPU hang's stall lines then name every pipeline the hung picture bound
that is new to the 10 s block and how each was made
([CRASH_LOGS.md](CRASH_LOGS.md)), which settles the cause at the next hang: a hang
through pipelines made alone or on 1 thread refutes it.

**Several pipelines while the caller goes on.** `rhi_create_pipelines_begin(descs, n, maxThreads,
lowPriority)` makes on the calling thread what `rhi_create_pipelines` makes there before its workers
start, starts the workers (at most `maxThreads`, each at `SDL_THREAD_PRIORITY_LOW` with
`lowPriority`) and returns at once; `rhi_create_pipelines_end(jobs, wait, out, ms, threads)`, on
the thread that began, returns false at once while any compile goes on (`wait` false), else waits
for the workers, fills the pipelines in as `rhi_create_pipelines` does after its workers (`out`
NULL destroys them), frees the jobs and returns true. Only Vulkan offers it (a build without SDL, or
no worker started, compiles at the begin and the end finds them done); Direct3D 12, Direct3D 11 and
OpenGL return NULL and false. The renderer's background finisher uses it
([PIPELINES.md](PIPELINES.md#the-background-finisher)); a begun set is ended before the device goes
(`rd__pipeline_cache_clear`).

**Commands.** Begin, end and submit a list; barriers; begin and end a render pass; viewport,
scissor, pipeline, bind groups, vertex and index buffers, stencil reference, blend constant; draw
and draw indexed; buffer, buffer-to-texture, texture and texture-to-buffer copies (outside passes,
the textures in COPY_SRC or COPY_DST); colour resolve; debug labels; checkpoint markers and the
submit tag of the [device-loss report](#device-loss). `rhi_readback_texture` reads a
whole texture synchronously for dumps and tests (`port/rhi/rhi.h`, commands, verification helpers).

**Limits** (`RhiLimits`): the uniform alignment (256 on D3D12), the largest texture and render
target, dual-source blending (optional: without it rd blends in two passes), `depth32Attachment` (D32F can be a depth attachment; false on a Vulkan driver without the bit), depth readback and
sampling of the depth-stencil format, copy pitch and offset alignment (D3D12 256 and 512, Vulkan 1
and 4), mips and anisotropy, dynamic uniforms and the storage range, BC textures, `tiler` (a
tile-based phone GPU: Qualcomm, ARM, Imagination, Samsung, Apple, Broadcom or any Android device,
the device table's `TILER`, [DEVICE_TABLE.md](DEVICE_TABLE.md); false on D3D12), the MSAA counts every renderer target supports and sample-rate shading, and the
destination read's three bits: `fragmentInterlock` (Vulkan), `rov` (D3D12) and
`rasterOrderAttachment` (Vulkan), and `rasterOrderOff`, why the attachment read is off on a device
that has it (`attachment read off: Qualcomm driver <version>`, NULL otherwise), and
`colorBytesPerPixel`, the bytes one pixel of a pass's colour targets may take together: 0 (no
bound) on D3D12 and Vulkan, under MoltenVK the Apple GPU's Metal implicit image block (below),
`dynamicDepth` and `dynamicBlend` ([Dynamic state](#dynamic-state)), and the device table's two
reasons (Vulkan, its `adreno-740-qualcomm` row, read by `vkr_vu_plain_only` in `port/rhi/vk/vk_device.c`; NULL elsewhere and on D3D12):
`vuFallbackPlain`, why the renderer's VU fallback takes the plain program entries on this device,
and `carefulPipelines`, why its start-up set is made under the careful policy
([RENDER.md](PIPELINES.md#the-fallback-entries), [RENDER.md](PIPELINES.md#the-start-up-set)),
and `serialPipelines`, why its compiles run one at a time (Vulkan, `rhi_driver_compiler_serial`;
**One compile at a time**, above) (`port/rhi/rhi.h` (`RhiLimits`)).

**Device and swapchain.** Each Vulkan swapchain creation that changes the mode, image count or size logs one `rhi_vk: swapchain` line (extent, images asked and got, present mode, surface format and colour space, composite alpha, pre-transform, the window's pixel size, SDL's video driver) and the first also a `rhi_vk: surface formats` line, so a driver-side mismatch reads from a log alone; the device report keeps the latest of the swapchain line. `rhi_init` takes an `SDL_Window` (NULL: headless, no swapchain),
[vsync](ARCHITECTURE.md#terms), debug layers and the app name. `rhi_device_lost` turns true once the
device is gone; the backend logs the reason and its [loss report](#device-loss) once and the window
ends the session.
`rhi_resize_swapchain`, `rhi_swapchain_size` (the backend rebuilds on its own at the surface's size,
and the renderer follows it at each acquire), `rhi_swapchain_rotation` (the quarter turns the
images are in: Vulkan on a surface the system shows turned makes its swapchain in that turn, the
images `rhi_swapchain_size` turned, and the renderer turns its picture into them last; 0 on every
other surface and backend; a headless Vulkan device answers `ICO_VK_FAKE_TRANSFORM`'s for the
tests; [DISPLAY.md](DISPLAY.md#the-turned-swapchain)), `rhi_acquire_backbuffer` (id 0: rebuild needed),
`rhi_present`, `rhi_present_shown` (false after a [present](ARCHITECTURE.md#terms) that did nothing
or a D3D12 present the OS reported occluded), `rhi_wait_present_room` (the wait for room in the
present queue the next acquire would make, made now: Direct3D 11's frame latency wait, which the
render thread makes at the end of a picture so the next picture's reads do not hold it,
[PLATFORM.md](PLATFORM.md#the-render-thread); false and nothing done on the other backends), and the
Android lifecycle's `rhi_release_surface` and `rhi_recreate_surface` (`port/rhi/rhi.h`, device).

**Stats** (`RhiStats`) are cumulative since `rhi_init`; the caller takes differences. The `*Ns`
fields are CPU time blocked in the backend: `fenceWaitNs` on GPU completion (`rhi_wait_frame`,
`rhi_wait_idle`, readbacks), `acquireNs` in the swapchain acquire, `presentNs` in the present call.
`swapchains` counts swapchains made, so the window can tell the first present on a new one. On
Vulkan `acquireNs` is `vkAcquireNextImageKHR` and `presentNs` `vkQueuePresentKHR`; on D3D12
`acquireNs` is the wait on the frame latency object, `presentNs` is `Present` and `fenceWaitNs` is
`dx_wait_fence`. D3D12 keeps its counts in `DxState.counts`: `draws` per draw call, `renderPasses`
per pass begun, `pipelineBinds` per pipeline change, `barriers` per `ResourceBarrier` call, `copies`
per copy, resolve or texture-to-buffer call of the RHI, `submits` per executed command list of a
frame (a readback's one-shot list is not counted, as Vulkan does not count its readback's submit:
`port/rhi/vk/vk_cmd.c` (`rhi_readback_texture`), `port/rhi/d3d12/d3d12_cmd.c`
(`rhi_readback_texture`)), `waitIdles`, `readbacks`, and the buffers and textures made and
destroyed, at the same points as Vulkan. The bind groups count differently: `bindGroups` counts
every group made, which on D3D12 includes the null group it makes for a slot a pipeline reads and
the caller left unbound (`port/rhi/d3d12/d3d12_pipeline.c` (`dx_null_bind_group`)), and
`bindGroupBinds` counts each slot `dx_flush` sets at a draw: every slot marked dirty, all of the
root signature's slots after a root-signature change (D3D12 resets the root arguments with it),
null groups included, where Vulkan counts only the slots it binds a caller's group to
(`port/rhi/vk/vk_cmd.c` (`vkr_flush_bind_groups`)). So for the same draws D3D12's two bind group
figures read higher than Vulkan's.
Both backends fill the pipeline pool's fields ([The pipeline pool](#the-pipeline-pool)).
`uploadWriteBytes` is Direct3D 11's and OpenGL ES's replacements': the bytes Direct3D 11's submits
wrote from upload buffers' CPU copies into their GPU buffers ([Direct3D 11](#direct3d-11), **The
written mark**), and on OpenGL ES the bytes its buffer copies sent and its vertex textures were
filled with ([BACKENDS.md](BACKENDS.md#opengl-es), Replacements); 0 elsewhere.
`videoMemBudget`, `videoMemUsage` and `videoMemAvailable` are Direct3D 11's and 12's: the adapter's
local video memory segment as `IDXGIAdapter3::QueryVideoMemoryInfo` gives it (the budget Windows
grants this process, its current usage, and what it can still reserve), in bytes. The backends ask
at most every 250 ms (`d11_video_memory`, `dx_video_memory`: the query is a kernel call, and
`rhi_get_stats` runs every replay); the adapter is queried for `IDXGIAdapter3` once at start, and
when it is not offered (or answers a budget of 0) the fields read 0 and the init log says
`video memory budget: not reported by this adapter`. On Vulkan the same three come from
`VK_EXT_memory_budget` where the device offers it (enabled for nothing else; vk_device.c
`vkr_budget_read`): the budget and the use of the device-local heaps summed, the free part the
budget less the use, read at most every 250 ms (a physical-device query, not after a loss); not
asked on a tile-based phone GPU (`RhiLimits.tilePhone`; the device table's `MEMORY_BUDGET_OFF`), whose device is made as before and whose
free memory is the system's own measure. One line at the device's start: `rhi_vk: memory budget:
VK_EXT_memory_budget: the device-local heaps' budget B MB, U MB in use, F MB free: ...`, or `...:
not asked (a tile-based phone GPU: ...)` / `not offered (...)`. 0 on OpenGL. The window prints them
in the 10 s `window: memory:` line, in `window: slow replay` lines whose fence wait is over 50 ms,
and once a block when the usage reaches 90 % of the budget (`port/platform/window_lines.c`;
[WORK_BUFFERS.md](WORK_BUFFERS.md#the-upload-ring-shrinks) for the other half of issue 126's
memory finding).
The Vulkan-only fields read 0 on D3D12: the memory gauges (live and peak allocations, their bytes,
the device's limit), `memoryAllocs`, `memoryFrees`, `memoryFallbacks`, `orderBarriers`,
`fragmentHolds` ([Buffer barriers' scopes](#buffer-barriers-scopes))
(`port/rhi/rhi.h` (`RhiStats`); `port/rhi/vk/vk_swapchain.c` (`rhi_acquire_backbuffer`,
`rhi_present`); `port/rhi/d3d12/d3d12_device.c` (`rhi_get_stats`); `port/rhi/d3d12/d3d12_cmd.c`
(`dx_wait_fence`, the draw, pass, bind and copy calls)). `createNs` is the CPU time in
`rhi_create_buffer` and `rhi_create_texture`, the memory allocation and the object's creation, on
both backends (`port/rhi/vk/vk_resource.c`, `port/rhi/d3d12/d3d12_resource.c`); the renderer's
slow-walk line reads it ([RENDER.md](PIPELINES.md#the-start-up-set)). `window: per replay N draws, ...` therefore
reads real numbers on both backends.

**Timestamps.** `RHI_MAX_TIMESTAMPS` (256) a [frame slot](ARCHITECTURE.md#terms): the
renderer's list and effect stamps take the first 32 and a replay timed pass by pass one more per
pass ([RENDER.md](RENDER_PERF.md#the-per-pass-timing)); a pool or heap of 256 is 2 KB a slot. The
indices written are bit sets of `RHI_TIMESTAMP_WORDS` words (`rhi_ts_has`, `rhi_ts_add` in
`port/rhi/rhi.h`), and Vulkan reads a slot's results only up to the highest index written
(`port/rhi/vk/vk_cmd.c` (`vkr_collect_timestamps`)).
`rhi_read_timestamps` hands back the slot `rhi_wait_frame` last recycled, so reading never waits.
`RHI_TIMESTAMP_KEEP_BARRIERS` keeps the held-back image barriers held (D3D12 holds none back and
ignores it). Vulkan uses query pools. D3D12 has a timestamp query heap of `RHI_MAX_TIMESTAMPS`
entries and a readback buffer per frame slot (`port/rhi/d3d12/d3d12_cmd.c`): `rhi_cmd_write_timestamp`
is an `EndQuery`, the list that wrote the stamps resolves them (`ResolveQueryData`) into the slot's
readback buffer as it closes, and `rhi_wait_frame` reads them once the slot's fence has passed (the
slot is recycled, so the GPU is not writing it), converting ticks with
`ID3D12CommandQueue::GetTimestampFrequency`. A list that is not executed (a failed `Close`, a lost
device) leaves its stamps unread. `rhi_timestamps_supported` is true when the queue reports a
frequency and every slot got its heap and buffer; otherwise the device log says why once
(`rhi_d3d12: GPU timestamps: off (...)`) and the calls do nothing. `rhi_init` logs
`rhi_d3d12: GPU timestamps: on (<Hz> Hz, 256 per frame slot)`. `ICO_DX_FAKE_NO_TIMESTAMPS=1` turns
them off for a test of the fallback.

**Occlusion queries.** `RHI_MAX_OCCLUSION` (8192) a frame slot, a count of their own beside the
timestamps', for the replay tool's hidden-draw measurement ([RENDER.md](RENDER_PERF.md#culling);
`port/render/rd_occlusion.c`). `rhi_cmd_begin_occlusion(cl, i)` and `rhi_cmd_end_occlusion(cl, i)`
around draws inside one render pass count the samples that passed the depth and stencil tests;
one query is open at a time, each index once a slot; a begin outside a pass, a second begin of an
index or one past the count is dropped with its end, and a pass that ends with a query open ends
it first. `rhi_read_occlusion` hands back the slot `rhi_wait_frame` last recycled, as
`rhi_read_timestamps` does: the count, or `RHI_OCCLUSION_NONE` for an index the frame did not
write; it returns 1 + the highest index written. Vulkan only (`port/rhi/vk/vk_cmd.c`
(`vkr_occ_make`, `vkr_collect_occlusion`)): a `VK_QUERY_TYPE_OCCLUSION` pool a slot made at the
first begin of the run, or by `rhi_occlusion_prepare(count)` outside any recording (the skin
check's start-up probe on an Adreno, [VU_SKIN_CHECK.md](VU_SKIN_CHECK.md): 80; elsewhere the game
never asks for one, so it pays nothing), the current slot's pool reset by a one-time submit then
and every slot's in its first command list from then on, over the range in use: `count` queries
after a prepare (a later call widens it; a begin past a slot's reset range is dropped, logged once
`rhi_vk: occlusion queries: query I is past the N reset a frame: dropped; ...`, and the whole pool
is reset from each slot's next use), the whole pool after a first begin;
`VK_QUERY_CONTROL_PRECISE_BIT` where the device has `occlusionQueryPrecise` (enabled at device
creation; without it a count is exact only as zero or not zero, which is all the measurement
reads). The pools' making logs `rhi_vk: occlusion queries: on (8192 a frame slot, N of them reset a
frame, precise sample counts|not precise: ...)`. Direct3D 12, Direct3D 11 and OpenGL report `rhi_occlusion_supported`
false, the calls do nothing and the read is 0 (their forms would be an occlusion query heap
resolved like the timestamps, `D3D11_QUERY_OCCLUSION`, `GL_SAMPLES_PASSED`).

**Present mode and timing.** `rhi_prefer_mailbox` asks for mailbox with vsync from the next
swapchain (D3D12: not offered); `rhi_present_mailbox` and `rhi_present_mode_name` say what the
swapchain has. `rhi_present_fifo_fallback(true)` makes every later swapchain FIFO whatever vsync
and the mailbox preference ask, with the surface's minimum image count; the flag is kept across
`rhi_init` like the preference and `rhi_present_fifo_fallback_on` returns it (Vulkan only; D3D12,
D3D11 and OpenGL ignore it). The window sets it when presents keep blocking under mailbox
([DISPLAY.md](DISPLAY.md#the-fifo-fallback)). `rhi_present_fifo_start(fn)` gives the Vulkan
backend a question (`fn(vendorId, driverText)`, kept across `rhi_init`, NULL asks nothing): with
vsync off a swapchain whose device answers yes is FIFO at the fewest images from the first one
(Qualcomm's own driver, the device table's `FIFO_FROM_START`, row `qualcomm-text-android`, [DEVICE_TABLE.md](DEVICE_TABLE.md); the window asks only on Android; the other backends ignore it). `RhiStats.swapImages` is the current swapchain's
image count (Vulkan; 0 elsewhere). `rhi_present_timing`, `rhi_present_timing_use`, `rhi_present_last_id` and
`rhi_present_timing_next` are the display's timing of presents (Vulkan's present wait, below; D3D12:
false, nothing, 0, -1).
`rhi_present_statistics(&presentCount, &presentRefresh, &syncRefresh, &syncNs)` is the swapchain's
own count of the pictures it showed, read after each present: D3D12's `GetFrameStatistics`, with the
last vblank's QPC time moved onto `SDL_GetTicksNS`'s clock; false on Vulkan, before the first
picture, without a window or while DXGI calls the counts disjoint (`port/rhi/rhi.h`;
`port/rhi/d3d12/d3d12_swapchain.c` (`dx_frame_stats`)).

**Other entry points.** `rhi_set_pipeline_cache_path` (Vulkan's cache file, below; OpenGL's
program cache file beside it, [RHI_GL_COMPILES.md](RHI_GL_COMPILES.md); D3D12 ignores it), `rhi_set_vulkan_loader` (a `vkGetInstanceProcAddr` the Android build loaded itself; MoltenVK
builds reject another loader), `rhi_injector_name` ("ReShade" or "vkBasalt") and `rhi_overlay_name`
("Steam overlay" or "Mesa overlay"), with the pure classifiers `rhi_injector_from_layer_name`,
`rhi_overlay_from_layer_name` and `rhi_layer_switched_on`, which reads a layer's enable and disable
variables as the loader does (`port/rhi/rhi.h`; `port/rhi/rhi_backend.c`).

### The pipeline pool

Each backend keeps its pipelines in a handle pool of `RHI_PIPELINE_POOL_MAX` slots
(`port/rhi/rhi_pipeline_pool.h`; `port/rhi/vk/vk_device.c` and `port/rhi/d3d12/d3d12_device.c`
(`rhi_init`)), 4192: `RHI_PIPELINE_POOL_CACHE` (4096), the renderer's whole pipeline cache
(`port/render/rd_state.h` (`RD_PIPELINE_CACHE_MAX`) is that number), and
`RHI_PIPELINE_POOL_HEADROOM` (96) for what the renderer holds outside the cache at once: one batch
of the start-up set's or a replay's gathered keys (`RD_PIPE_BATCH`, 32: their ids are held until
the batch ends and its duplicates are destroyed), the COLCLAMP 0 pipelines (`RD_WRAP_PIPES`, 16),
Motion blur: Smooth's two, the movie's three (`port/render/rd_video.c`: two outputs, the field
pipeline) and the skin check's 33 (`RD_VU_SKIN_PIPES`: the probe's three, c2's three, column 3's
three, 16 box checks and twin C's 8; [VU_SKIN_CHECK.md](VU_SKIN_CHECK.md)), 86 in all; a
static assert in `port/render/rd_pipeline.c` holds the sum under the headroom and the cache plus
the headroom to the pool. So no pipeline the renderer's cache can keep is refused by the pool. A
handle indexes `2^20 - 1` slots (`port/rhi/vk/vk_internal.h` (`VKR_INDEX_BITS`),
`port/rhi/d3d12/d3d12_plan.h` (`D3DP_INDEX_BITS`), 20 bits each, the 12 above them the
generation), far above the pool. A slot costs the pipeline's record and 7 bytes of bookkeeping (the
generation, the live flag, the free list's entry): 79 bytes on 64-bit Vulkan (`VkrPipeline`, 72),
95 on 64-bit D3D12 (`DxPipeline`, 88), so the pool is about 321 KB and 386 KB, allocated at
`rhi_init`.

A slot freed by `rhi_destroy_pipeline` is taken again before the pool's never-used part, so the
pool's first never-used index (`VkrPool.next`, `D3dpPool.next`) is also the most pipelines alive at
once. `RhiStats` reads the pool on both backends: `pipelinePoolSize`, `pipelinesLive` and
`pipelinesPeak` (gauges), `pipelinePoolFull` (creations the full pool refused, the pool's own
count), `pipelineFailures` (creations that failed otherwise: the driver's error, or a description
the backend refused with its own line) and `pipelineLastError` (the driver's error of the last such
failure that had one, a `VkResult` or an `HRESULT`; 0 when the last was the description's). The
renderer reads them around a creation to name the failure's reason in its line
([RENDER.md](PIPELINES.md#the-start-up-set), "The set against the pool"). A full pool's line is written the first 8 times
and then every 100th, with the running count (Vulkan `vkr_pool_alloc`, any pool; D3D12 at the
pipeline's allocation, `dx_pipe_finish`):

    rhi_vk: pipeline pool full (4192); 9 refused so far
    rhi_d3d12: pipeline pool full (4192); 100 refused so far

the 8th ending `; from here every 100th is written`. The window's 10 s `memory:` line ends with the
pool's numbers (`port/platform/window_host.c` (`perf_log`); [PLATFORM.md](PLATFORM.md#diagnostics)):
`; pipelines <live> alive (most <peak> of the pool's <size>), <f> creations failed (<p> for a
full pool)`, `<f>` counting both kinds. `rhi_vk_test`'s `poolCell` makes `RHI_PIPELINE_POOL_MAX`
pipelines on one device (lavapipe in the container), the first 1100 one at a time and the rest in
batches of 32, none refused, every id distinct, draws with the 1025th and the last and reads their
colours back, has one more refused and counted in `pipelinePoolFull`, and finds none alive after
they are destroyed ([Tests](#tests)).

### Dynamic state

A pipeline whose `RhiPipelineDesc.dynamic` has `RHI_DYN_DEPTH` leaves the depth test, write and
compare to the draw, one with `RHI_DYN_BLEND` the blend enable, the blend equation and the colour
write mask of its one colour target, where the limits say the device takes them
(`RhiLimits.dynamicDepth`, `dynamicBlend`; a bit the device lacks, or blend on a pipeline with other
than one colour target, is dropped and the description's value is static). The description's values
are the draw's until a set: `rhi_cmd_set_depth_state(cl, test, write, cmp)` and
`rhi_cmd_set_blend_state(cl, &blend)` after the bind give the next draws their own (a set on a
pipeline without that group does nothing). D3D12 has neither: its limits say false and the sets are
no-ops (`port/rhi/d3d12/d3d12_cmd.c`). On OpenGL both groups are plain state, so both limits are
true and `dynamicSets` counts what Vulkan would record ([OpenGL](#opengl)).

Vulkan (`port/rhi/vk/vk_device.c` (`vkr_create_device`), `vk_pipeline.c` (`vkr_pipe_prepare`),
`vk_cmd.c` (`vkr_flush_dynamic`)): depth is Vulkan 1.3's core states, or on a 1.2 device
`VK_EXT_extended_dynamic_state` with `extendedDynamicState`; blend is
`VK_EXT_extended_dynamic_state3` with `extendedDynamicState3ColorBlendEnable`,
`extendedDynamicState3ColorBlendEquation` and `extendedDynamicState3ColorWriteMask`, only those
enabled. A pipeline's dynamic states are the four always dynamic (viewport, scissor, stencil
reference, blend constants) and `VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE`, `DEPTH_WRITE_ENABLE`,
`DEPTH_COMPARE_OP` and `COLOR_BLEND_ENABLE_EXT`, `COLOR_BLEND_EQUATION_EXT`,
`COLOR_WRITE_MASK_EXT` for its groups; the commands are found through `vkGetDeviceProcAddr` (the
core names on 1.3, the EXT ones otherwise). The sets keep the values the next draw needs; the draw
records only what differs from the values the command buffer holds, and every command of a group
after the bind of a pipeline with that group static (that bind replaced them). So binds of two
dynamic pipelines with the same values record nothing more, and a draw gets exactly the values a
static pipeline of its state would have given it. The blend equation is one of those values with
blending off too: a draw without blending wants the zeroed equation (zero factors, adds;
`vk_pipeline.c` `vkr_blend_state`), and it is recorded whenever it differs from the one held, not
only while blending: an equation left by an earlier blended draw must not stay on the draws without
blending. RADV on Mesa 25 (25.2.8 and 25.3-devel read) decides dual-source blending
from the factors alone on the dynamic path, whatever the enable (`radv_cmd_buffer.c`
`radv_emit_color_blend` and the pixel shader epilog state; the static path checks the enable first,
and Mesa 26.2.4 and later do on both, `radv_is_dual_src_enabled`). On RDNA3 (Radeon RX 7000, GFX11) the pixel
shader epilog then swaps the two exports between horizontally neighbouring pixels, so a one-output
shader after a SRC1 blend (the renderer's LERP and DST_FIX sprites) left every other column
undefined: issues 146 and 154, the whole picture striped black with bright dots from the title on.
The equation is now always the draw's own, on every driver. `RhiStats.dynamicSets` counts the
commands recorded; of them `blendEqOffSets` the equations recorded for draws with blending off, and
of these `dualLeftovers` those that replaced an equation with a SRC1 factor (one for each run of
draws without blending that would otherwise keep a dual-source equation). The replay tool's `--stats` line shows both (`<n> dynamic state sets (...) (<a> for draws
without blending, <b> of them replacing a dual-source one)`). A draw on a dynamic pipeline whose sets were not made since its bind takes the
pipeline's own values and is logged once (`rhi_vk: dynamic state: a draw with its pipeline's depth
left unset since the bind ...`). The device's line: `rhi_vk: dynamic state: depth test, write and
compare yes (Vulkan 1.3); blend enable, equation and write mask yes
(VK_EXT_extended_dynamic_state3)` (or `no`, with why). On a tile-based GPU (the device table's
`DYNAMIC_STATE_OFF`) the depth's `no` also says whether the driver offers it (`no (tile-based GPU;
the driver offers it, ...)` or `... the driver does not offer it: no Vulkan 1.3, no
VK_EXT_extended_dynamic_state with its feature)`). `ICO_VK_FAKE_NO_DYNAMIC=1` reports both
false, `=blend` the blend alone, for an A/B of the same frames; `[dev] dynamic_state = false` or
`depth` exports them ([CONFIG.md](CONFIG.md#dev)), and the line then says `no ([dev] dynamic_state =
false, ICO_VK_FAKE_NO_DYNAMIC=1)` or `no ([dev] dynamic_state = depth, ICO_VK_FAKE_NO_DYNAMIC=blend)` (`rhi_vk_test`'s dynamic cell draws
the renderer's depth tests, blends and masks static and dynamic, texel-equal, then an opaque draw
after a SRC1 lerp on one dynamic-blend pipeline: exactly 2 commands for it (the enable and the
equation), `blendEqOffSets` and `dualLeftovers` 1 each, and its colour exact on an even and an odd
column; [Tests](#tests)). OpenGL counts the equation the same way, in Vulkan's terms
(`gl_cmd.c` `gl_count_dynamic`); it already sent the blend function whenever it changed, whatever the
enable.

### The bind cache

Every backend remembers, per command list, what the list has bound and returns at once from a bind
or a state set that asks for what is already in force (issue 126's Direct3D 11 log showed
743 pipeline binds and 2836 bind group binds for 945 draws in one 10 s window, issue 179's Mali log
pipeline binds about equal to draws with a 14 to 33 ms walk). What is remembered, and how it is
compared:

- the pipeline, by its RHI id (`rhi_cmd_set_pipeline`). Not by the backend's object: a pipeline
  destroyed and another made at once takes the freed pool slot (the pools hand slots back last in,
  first out), so the slot's pointer is the same while the id is not (the slot's generation, bumped
  at the release: `vk_device.c` `vkr_pool_release`, `d3d12_plan.c` `d3dp_pool_release`). Compared
  by pointer, such a new pipeline would be taken for the bound one and its bind skipped; a new
  pipeline found in the bound one's slot binds every group (Vulkan) and every vertex buffer view
  (Direct3D 12) again, since its layout and strides are its own.
- each bind group slot: the group's id and its dynamic offsets
  (`rhi_cmd_set_bind_group_offsets`). The ids are the frame's (a transient group lives one frame),
  so an id never names two groups inside one list. A skipped bind keeps the slot's dirty bit as it
  was: a group still waiting for the next draw (after a pass's start on Direct3D 11, after a
  pipeline change on Vulkan) is still bound then.
- the viewport and the scissor (as recorded: on Vulkan the scissor cut to the pass's area), each
  vertex buffer binding (the buffer's id and offset; Direct3D 12 the view's address and size), the
  index buffer (id, offset and type; Direct3D 12 the view), the stencil reference and the blend
  constant. Compared bit for bit (`memcmp`), so a -0.0 against a 0.0 is a change.
- the dynamic depth and blend state (Vulkan and OpenGL): skipped per command at the draw
  ([Dynamic state](#dynamic-state)); the bind cache counts the commands a set since the last draw
  asked for and found in force.

Byte-identical by construction: a skipped call is one that would have set what the list holds.
When the memory is forgotten:

- the list's start (`rhi_begin_commands`): everything (each backend also zeroes it at the frame
  slot's recycle). Vulkan and Direct3D 12 command lists start with nothing bound; Direct3D 11's
  deferred context is cleared by `FinishCommandList(FALSE)`; OpenGL forgets every binding at a
  list's start already (`gl_forget_bindings`).
- a pass's start (`rhi_cmd_begin_render_pass`): the viewport and scissor, which the pass then sets
  to the whole target, recorded. Nothing else: Vulkan's pipeline, descriptor sets, vertex and index
  buffers and dynamic state are command buffer state that a render pass does not reset, as are
  Direct3D 12's (`OMSetRenderTargets` leaves them) and OpenGL's. Direct3D 11 unbinds the shader
  resources the list bound at a pass's start and before its compute copy (`d11_unbind_srvs`: a
  texture about to be a target must not stay a shader resource), which marks every group slot dirty,
  so the next draw binds them again whether the caller's bind was skipped or not.
- Direct3D 11's registers: the backend binds a group as registers of one flat namespace (b, t and s
  per stage; the shaders keep them distinct across groups, `port/shaders/reg.hlsli`). Each slot
  keeps the registers its last flush wrote (`D11CmdState.groupRegs`); a flush that writes one of
  another slot's marks that slot stale (`groupStale`, `d3d11_cmd.c` `d11_group_regs_note`), and a
  stale slot's group bound again is flushed again, as any changed bind is.
- a pipeline change on Vulkan: the descriptor sets from the first set whose layout differs on (the
  new pipeline's `setLayoutIds` against the old one's, `vk_cmd.c` `vkr_groups_disturbed`). Vulkan
  keeps a set bound for every later pipeline whose layout is compatible for that set: the same set
  layouts up to it and the same push constants (none here). Each pipeline has its own
  `VkPipelineLayout`: comparing those would bind every group again at every pipeline change, while
  the renderer's pipelines share their set layouts, so a change binds only the groups whose own
  binds changed (on the 179 log's Mali every draw changed the pipeline).
- a pipeline's destruction: nothing to forget, its id is never given again inside a list (the
  generation wraps after 4096 releases of one slot).

Direct3D 11 also sets only the objects of a pipeline change that differ from those the context holds
(`rhi_cmd_set_pipeline`): the input layout, the topology, the two shaders, the rasterizer state, the
blend state with the blend constant and the depth-stencil state with the stencil reference; the
pipelines of one shader pair share their shaders and input layout, and the state tables their
rasterizer, blend and depth-stencil objects. Its constant buffers, shader resources and samplers
were already set per register only when they changed (`d11_set_cb`, `d11_bind_entry`), and OpenGL's
units per binding point (`gl_bind_groups`); the bind cache spares the walk of a group whose bind
changed nothing.

`RhiStats.pipelineBindsSkipped`, `bindGroupBindsSkipped` and `stateSetsSkipped` count the calls
that recorded nothing (state: the six setters, the dynamic commands found in force, and Direct3D
11's pipeline objects already bound); `pipelineBinds` and `bindGroupBinds` still count what was
recorded. The window's 10 s line shows them per replay (`window: per replay N draws, P passes, A
pipeline and B bind group binds (repeats skipped: X pipeline, Y bind group, Z state), ...`), the
replay tool's `--stats` (`<dump>: stats: bind cache: X pipeline, Y bind group and Z state repeats
skipped`) and `--time` (`<dump>: time: bind cache: X pipeline, Y bind group and Z state repeats
skipped a replay`) too. The cells' bind cache check ([Tests](#tests)) records one list twice, every
bind once and then each three times, and wants the same pictures, the same binds recorded and
exactly two more skips for each repeated call.

`[dev] bind_cache = false` (`ICO_RHI_BIND_CACHE=0`; `rhi_bind_cache.c` `rhi_bind_cache_enabled`
reads it once, at the backend's start line, and every backend library compiles the file, so the
replay tool and the tests read the same switch) turns every skip off, on every backend: each bind
and state set is recorded as given; a Vulkan pipeline bind marks every descriptor set dirty
whatever the layouts share (`vkr_groups_disturbed` is not consulted), and the dynamic depth and
blend commands are all sent at every draw (`vkr_flush_dynamic`, `gl_count_dynamic`: `all`);
OpenGL binds the program pipeline, the VAO and its buffers again at each draw, walks every entry
of a dirty group past its unit shadows and applies the whole raster state (`gl_flush`,
`gl_bind_groups`, `gl_apply_raster`); Direct3D 11 sets all seven objects of a pipeline change and
every register of a flushed group (`d11_set_cb`, `d11_bind_entry`); Direct3D 12 sets the root
signature (so every root argument) and the topology at every draw (`dx_flush`). The pictures are
the same; the `*Skipped` counts are 0. It is the bisect for a device whose driver mishandles a
kept binding (a descriptor set kept across a pipeline-layout change is the risk the cache took on
without such a device to try), not a mode to play in. The backend's start line says
`bind cache: on` or `bind cache: off ([dev] bind_cache = false, ICO_RHI_BIND_CACHE=0)`
(`rhi_bind_cache_words`: Vulkan's after its `dynamic state:` line, OpenGL's after `GPU timestamps:`,
Direct3D 11's before its device line, Direct3D 12's after the video memory budget).
`rhi_vk_nobindcache` and `rhi_gl_nobindcache` run the cells under it ([Tests](#tests)): the bind
cache cell wants no skip, the repeats' pipeline binds recorded (two more at each of its three
sites) and the group binds the same (a repeated set marks the slot dirty once); the dynamic state
cell wants every command of its repeats sent again and none counted, and the dual-source leftover
cell 3 commands with no leftover (nothing is kept to be left over).

**The sets bound together (Vulkan).** At a draw the descriptor sets whose slots changed since the
last draw are bound against the pipeline's layout (`vk_cmd.c` `vkr_flush_bind_groups`). Each run of
consecutive changed slots goes in one `vkCmdBindDescriptorSets`: `firstSet` the run's first slot,
its sets in slot order, their dynamic offsets one set's after the other's. Vulkan defines that call
as the calls one a set, so the sets and offsets in force at the draw are the same and the picture is
the same byte for byte; what goes is the driver's work for the calls saved (a draw that changes its
texture group and its per-draw offsets, the renderer's sets 1 and 2, is one call). `RhiStats` counts
the calls in `bindGroupCalls` beside the sets in `bindGroupBinds`, and in `bindGroupOffsetBinds`
the binds of a set the slot already held, with other dynamic offsets alone (the binds that per-draw
words passed another way, push constants, would leave out; counted, not built). The other backends
count neither (0). The switch (`rhi_bind_cache.c` `rhi_bind_join_enabled`, read once): on, unless
`ICO_RHI_BIND_JOIN=0` (also `false`, `off`, `no`: the tests' A/B, one call a set) or a start after
one that lost the graphics device (`ICO_LOSS_ROW` above 0, the loss ladder: nothing written to the
settings); the rc bench's candidate `the descriptor sets bound one a call (not together)` turns it
off for its replays (`rhi_bind_join_force`). `ICO_RHI_BIND_JOIN=sabotage` is the tests' mutation:
on, and a draw's call of two sets or more from slot 0 gives slot 0's dynamic offsets as 0 (the
renderer's FrameCB read from the ring's start, a picture that must differ). The start line after
the bind cache's: `descriptor sets bound together: on (consecutive changed sets in one call)`, or
`off (ICO_RHI_BIND_JOIN=0: one call a set)`, `off for this start (the loss ladder: 1 start in a
row before this one lost the graphics device or hung its driver, ICO_LOSS_ROW 1; nothing written
to the settings)`. The window's 10 s clause and the replay tool's line with the counts are the
draw joins' ([VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-two-pass-runs-drawn-pass-by-pass)).
`rd_drawjoin_ab` holds it to today's pictures on the Mali reporters' frames, and the bench's
picture check holds its candidate to the baseline's on lavapipe (`rd_bench_pic_ab`).

### The driver's recording time

The render thread's walk calls `rhi_cmd_*`, and the Vulkan backend turns each into the driver's
`vkCmd*` calls at once, on the list's command buffer, on the same thread. Part of the walk's time is
those calls; the rest is the port's own (the bind cache, the hazard record, the range checks, the
counts). Only the first part could leave the render thread with a thread of its own for the
driver's recording: no `vkCmd*` call answers anything, so a worker could make the same calls in the
same order while every cache stays on the walk. The backend measures that part on the player's own
pictures (`port/rhi/vk/vk_drv_time.h`, `vk_drv_time.c`):

- Every `vkCmd*` call of `vk_cmd.c`, `vk_renderpass.c` and `vk_crumb.c` goes through `VKR_DRV`: each
  `vkCmd*` name is a macro over volk's function pointer of the same name (C does not expand a macro
  again inside its own expansion, so the pointer is what is called), and the calls through the
  device's own pointers (`g_vkr.cmdBeginRendering`, the dynamic depth and blend sets, the
  checkpoint) are wrapped where they are made. The call is made with the same arguments in the same
  order whether timed or not: the driver and the GPU see nothing different.
- One frame slot in `VKR_DRV_EVERY` (8) is timed, the first after each `rhi_init` among them
  (`rhi_wait_frame` -> `vkr_drv_frame`). In a timed slot each call on the thread that began it is
  timed with two `vkr_now_ns` reads and kept by kind in `RhiStats.driverNs` and `driverCalls`
  (`RHI_DRV_*`: draws, pipeline binds, descriptor sets, state, passes, barriers, copies, other); in
  any other slot a call costs one relaxed load and a branch.
- A call on another thread is never timed: the slot's token is the timing thread's own
  (`vkr_drv_mine`), so the submit thread's end of a list (its closing barrier, the held-back
  barriers), which may run beside the timed slot, neither counts nor races on the sums.
- Each timed slot also takes `VKR_DRV_TIMER_SPANS` (16) empty spans, two clock reads back to back
  (`driverTimerNs`, `driverTimerSpans`): what the timer itself costs a call, which the readers take
  off each call.

The 10 s block's `window: CPU walk ms per replay ...` line says it, after the barriers that held
fragment work (`port/render/rd_drv_share.c`; `rd__drv_note` at each replay's end, `rd__drv_block`
at the block's):
`; the driver's recording on the render thread 6.10 ms a picture (timed on 21 of 172 pictures; 3912
calls a picture, 1.51 us a call, the timer's own 0.05 us a call taken off): draws 2.95 (722 calls),
pipeline binds 1.20 (674), descriptor sets 0.90 (890), state 0.40 (902), passes 0.35 (33), barriers
0.20 (18), copies 0.05 (6), other 0.05 (10); what a thread of its own for the driver's recording
would take off the render thread` (the numbers show the fields, not a measurement), or `...: none
of the N pictures timed`. Nothing on the other backends. `rd_replay_tool --stats` prints the same
words for the run's timed pictures (`stats: the driver's recording on the render thread ...`).

What a recording thread would need beyond the calls, should the line show the share worth moving:
the slot's two lists share one command pool, which Vulkan makes the caller hold for every
`vkCmd*`, begin and end on its buffers, so the worker would make the begins and ends too and a
list's end would wait for the worker to pass that list's last call; every call that is not a
record of the open list (the external compute's bracket, a readback, lists recorded interleaved, a
wait for idle) would wait for the worker first; and the worker would run where the keeper puts
every other thread (on the phones of the few-cores rule, the slow cores:
[PLATFORM.md](PLATFORM.md#the-render-thread)).

Tests: `rhi_vk_driver_time` and `_mali_vk11` ([Tests](#tests)); `rd_drv_share` (the words).

### Local read

Where `RhiLimits.localRead` is true a pass's fragment shaders can read its own attachments as
input attachments (`RHI_BIND_INPUT_ATTACHMENT`; Vulkan `VK_KHR_dynamic_rendering_local_read`; D3D12
has none and its limits say false). The texture is made with `RHI_TEX_INPUT_ATTACHMENT` (a colour
target or a depth-stencil; asked of a device without local read it is ignored) and the pass begins
it readable: `RhiColorAttachment.readable` or `RhiDepthAttachment.readable`, the texture in
`RHI_STATE_RENDER_TARGET_READ` (Vulkan `RENDERING_LOCAL_READ`; for a depth-stencil texture the
barrier's scope is the depth tests' stages and accesses with the fragment shader's input read,
`vk_cmd.c` (`vkr_state_scope`)). A readable depth is never read-only. The binding names the
texture: a colour target's view, or a depth-stencil's depth-only view (`RHI_ASPECT_DEPTH`; the
image gets that view when made with either use). The shader declares a colour attachment with
`[[vk::input_attachment_index(0)]]` and the depth without an index, the mapping Vulkan gives
without `VkRenderingInputAttachmentIndexInfoKHR`; the binding is the t register's slot + 16, as
every texture's.

Between the pass's writes and a read, and between the read and the next writes of the same pixel,
`rhi_cmd_local_read_barrier(cl, mask)` records one by-region memory barrier inside the pass
(`vkCmdPipelineBarrier` with `VK_DEPENDENCY_BY_REGION_BIT`, counted in `RhiStats.barriers`):
`RHI_LOCAL_READ_COLOR` colour attachment output and its writes to the fragment shader's input
attachment reads, `RHI_LOCAL_READ_DEPTH` the early and late fragment tests and their depth-stencil
writes to the same reads, `RHI_LOCAL_READ_BACK` those reads to the next draws' depth-stencil and
colour writes. Outside a pass, or without local read, it records nothing.

**The subpass read** (`RhiLimits.localReadSubpass`; `port/rhi/vk/vk_renderpass.c`, header comment;
issue 179). **Decided per device class and driver at the device's start** ([The subpass read's
probe](#the-subpass-reads-probe) below): its shape costs every `RGBA8_UNORM` render target of the
device `GENERAL` and the input-attachment usage, which a driver may answer by keeping its framebuffer
compression off, so it is on only where an earlier start's probe kept it, or for the start that
probes it; elsewhere none of it exists (no usage, no layout, no self-dependency, DATE through its
snapshot). `[dev] subpass_read = on` (`ICO_VK_SUBPASS_READ=1`, [CONFIG.md](CONFIG.md)) forces it
without the probe, `= off` forces it off. With it on, on the
Vulkan `VkRenderPass` path (a device without dynamic rendering, the Mali-G52 of
issue 179 at Vulkan 1.1) `RhiLimits.localRead` is the same read through Vulkan 1.0's input
attachments, for the colour of a pass with one `RGBA8_UNORM` colour target, single-sampled, and a
depth target: such a pass's subpass names its colour attachment 0 also as input attachment 0 (the
shaders' `[[vk::input_attachment_index(0)]]`), both references in `GENERAL`, and has one
self-dependency, subpass 0 to 0, `BY_REGION`, between the framebuffer-space stages (early and late
fragment tests, the fragment shader, colour output) with the colour and depth-stencil writes and the
input attachment read on both sides, the superset of every `rhi_cmd_local_read_barrier` recorded in
it. The Vulkan specification's rules it follows: an in-pass `vkCmdPipelineBarrier` needs a
self-dependency whose scopes contain its own and whose `BY_REGION` matches
(`VUID-vkCmdPipelineBarrier-None-07889`, `-07891`; `VUID-VkSubpassDependency-srcSubpass-02243`,
`-06809`); an input attachment's reference must not be `COLOR_ATTACHMENT_OPTIMAL`
(`VUID-VkSubpassDescription-attachment-06912`) and one attachment's references share their layout
(`VUID-VkSubpassDescription-layout-02519`), so `GENERAL`; the framebuffer's image needs the
input-attachment usage (`VUID-VkFramebufferCreateInfo-pAttachments-00879`); the descriptor's view is
the framebuffer's (the chapter "Fragment Input Attachment Compatibility"); and the Render Pass
chapter's "Synchronization Options": "A vkCmdPipelineBarrier inside a subpass can synchronize prior
attachment writes in the subpass with subsequent input attachment reads". Input attachment
references and dependencies are part of render pass compatibility ("Render Pass Compatibility"), and
a pipeline knows only its formats and sample count, so the class decides: every pass of one
`RGBA8_UNORM` colour target with a depth target has the shape, readable or not, and every
single-sampled `RGBA8_UNORM` render target that is not a swapchain image is made with the
input-attachment usage and sits in `GENERAL` as a render target (`VkrTexture.subpassRead`,
`vkr_texture_layout`; `RHI_STATE_RENDER_TARGET_READ` is `GENERAL` too). A swapchain image is never
drawn with a depth target; a pass of the class on a texture outside it is begun without the input
attachment and logged (`rhi_vk: render pass: the subpass read's class ... on a colour swapchain
image ...: begun without its input attachment; the class's pipelines do not match it (N so far)`,
none by construction; the probe's plain twin, made with `RHI_TEX_NO_SUBPASS_READ`, is a texture
outside it that is never drawn with a depth target). Colour-only passes and other formats keep the
old shape, so
`rhi_cmd_local_read_barrier` in one is skipped (no self-dependency there):
`rhi_vk: render pass: a local-read barrier in a pass without the subpass read (no depth target, or
not one RGBA8 colour): skipped, and a read after it is not ordered (N so far)` (first 8, then every
100th). A readable depth is refused on it (`a readable depth target without local read (the subpass
read reads the colour only), or read-only`): the fog's depth read stays dynamic rendering's (its
shader's input attachment has no index, which only dynamic rendering's mapping gives it). On a
`VkRenderPass` path (the device's own, the Intel driver row's, Qualcomm's row's, `[dev]
legacy_passes`') without local read the probe's verdict decides, the rows' fixes unchanged; `[dev]
subpass_read = on` (`ICO_VK_SUBPASS_READ=1`) turns it on on any of them, not under
`ICO_VK_FAKE_NO_DST`. The device line on that path says which and why, with the device and driver's
key: `rhi_vk: render passes: the subpass read off (refused by the probe of an earlier start (probe:
the read slower, ...); device and driver 13b5:72120000:80200000): a read of a pass's own colour ends
the pass for a copy (DATE's snapshot)` (or `([dev] subpass_read = off (ICO_VK_SUBPASS_READ=0); ...)`,
`(no GPU timestamps: the probe cannot time it, so DATE keeps its R8 snapshot; ...)`, and on a class
off by default `the subpass read off by default (off on this driver this release: ...; ...)`), or `rhi_vk:
render passes: the subpass read: a pass of one RGBA8 colour target and a depth target names its colour
as its subpass's input attachment 0, in GENERAL, with a by-region self-dependency (Vulkan 1.0), so a
read of the pass's own colour (DATE's stencil setup) does not end the pass (kept by the probe of an
earlier start (probe: the read 0.412 vs the snapshot 0.530 ms, ...); device and driver ...)` (or
`(no verdict for this device and driver yet: on for this start's probe ...)`, `([dev] subpass_read =
on (ICO_VK_SUBPASS_READ=1): no probe, DATE's self-test still decides)`), and at the first pass made with it `rhi_vk: render passes: the first with the subpass read:
its colour (format 37) also input attachment 0, ...`. The renderer uses it for DATE's stencil setup
alone, and only where DATE's self-test passes on the device ([RENDER.md](RENDER.md), the device
profile). Checked on lavapipe (`rhi_vk_subpass*`): without the self-dependency the layer reports
`VUID-vkCmdPipelineBarrier-None-07889`; without the barrier the layer's synchronisation checks
report nothing (they do not model a read of an input attachment after a write in the same subpass),
so the barrier rests on the specification alone. The exact blend's
attachment read (`RHI_DST_READ_ATTACHMENT`) reads the colour in rasterization order instead and
needs no barrier between draws, nor between the triangles of one draw (the order guarantees a
fragment's read sees every earlier fragment's write of the pixel, primitive by primitive); the
rasterization order covers fragment writes, not the pass's load op, so a pass begun with its
colour `RHI_LOAD_CLEAR` and read that way gets one `RHI_LOCAL_READ_COLOR` barrier right after it
begins (the renderer's GS state as shader data, which takes a pending clear as the load op of a
readable pass: [PIPELINES.md](PIPELINES.md#gs-state-as-data); `port/render/rd_replay.c`
(`beginPass`)) (`port/rhi/rhi.h` (`rhi_cmd_local_read_barrier`); `port/rhi/vk/vk_cmd.c`
(`rhi_cmd_begin_render_pass`, `rhi_cmd_local_read_barrier`); `port/rhi/vk/vk_pipeline.c`
(`rhi_create_bind_group`); `port/rhi/vk/vk_resource.c` (`createTexture`)). The renderer reads the
fog's depth and DATE's alpha this way ([RENDER.md](RENDER.md#the-replay)).

### The subpass read's probe

The subpass read's shape is the device's for the whole run (render pass compatibility puts it in
every pipeline of the class), so it is decided when the device is made
(`port/rhi/vk/vk_device.c` (`vkr_subpass_read_decide`), `port/rhi/rhi_subpass_verdict.h`), on a
`VkRenderPass` path without local read (`RhiLimits.subpassRoute`), in this order:

| what | decision |
| --- | --- |
| `[dev] subpass_read = off` / `ICO_VK_FAKE_NO_DST` / `= on` | off / off / on without a probe (DATE's self-test still decides) |
| local read on the device | off (not its route) |
| no verdict file (no pipeline cache file: the tools and the tests, unless `ICO_VK_SUBPASS_VERDICT` names one) | off |
| no GPU timestamps on the game's queue (the PowerVR B-Series) | off: the probe cannot time it |
| the device's class this release (`RHI_SUBPASS_PROBE_INTEL_DEFAULT` 1, `_ARM_DEFAULT` 0, `_QCOM_DEFAULT` 0, `_OTHER_DEFAULT` 0; `ICO_VK_SUBPASS_PROBE_CLASS=1\|0` the tests' override) | the Intel driver row: on to the verdict below; Arm (vendor 0x13B5, the Mali-G52) and Qualcomm's own driver: off by default, `off on this driver this release: a new kind of GPU work at start-up on a driver that lost the device before; one pass a picture` (both lost the device before); any other: off by default, `probed on the Intel driver row only this release`. No probe, no shape, the file neither read nor written |
| the file's verdict for this device and driver: `kept` / `refused` | on / off, its words quoted in the device line |
| `probing` (the start that probed it ended before its verdict: a device loss, a GPU hang, a crash, the system ending the app) | off, and the file rewritten `refused` for good |
| none (no file, another device or driver, another format) | on for this start's probe: the mark `probing` written and flushed to the disc first |

The file is `ico-subpass-read.txt` beside the pipeline cache file (Android: the app's cache folder;
a cache the system empties loses the verdict, and the next start probes again), one line `v1
<vendor:device:driverVersion> <state>: <words>`; a driver update probes again. The renderer's probe
(`port/render/rd_subpass_probe.c`, [RENDER.md](RENDER.md#the-subpass-reads-probe)) writes `kept` or
`refused` over the mark after DATE's self-test; a clean shutdown of a start that made the shape for
its probe and never reached it takes the mark away (`rhi_vk: render passes: the subpass read's probe
did not run at this start (no verdict): its mark taken away, the next start probes`), and a shutdown
after a device loss keeps it. A GPU hang inside the probe is ended by the watchdog's GPU hang limit
(half its timeout, 15 s by default: `port/platform/gpu_hang.h`), which ends the process without a
shutdown, so the mark stays. `RHI_TEX_NO_SUBPASS_READ` makes a render target without the shape while
the device has it (the probe's plain twin; never drawn with a depth target). The run's loss bookkeeping knows the
probe as a named phase (the renderer's hook `rd_set_probe_fn`, the window's
`ico_diag_set_probe` in `port/platform/diag_host.h`): from the renderer's start on a probe's start
until the verdict, a device loss, GPU hang or end counts on no loss step (not on the loss ladder,
Android's robust start or the watchdog's mark; the desktop game starts again as a fresh start), and
the next start logs `ico_pc: the previous run (version V) ended while the subpass read's probe was
running: ...`. Tests:
`rhi_subpass_verdict` (the decision's order, the file's line, its path, a write, read and remove, no
device), `rhi_vk_subpass_verdict` (the decision on lavapipe's 1.1 profile from each state of the
file).

## Native handles for external compute

The RHI's own compute is the one use above (the VU record's dispatches, where the vertex shaders
cannot store); everything else that brings compute pipelines (AMD
FidelityFX through its Vulkan and Direct3D 12 backends) works from the RHI's native objects instead,
recorded into the RHI's own command list. `port/rhi/rhi_native.h` is additive: a caller that never
asks sees every texture, barrier and pipeline exactly as before.

What is exposed (every call answers false and writes zeros on Direct3D 11 and OpenGL, and on a
device without the feature):

| call | gives |
| --- | --- |
| `rhi_native_device` | Vulkan: `VkInstance`, `VkDevice`, `VkPhysicalDevice`, the graphics `VkQueue` and its family, the API version, `vkGetInstanceProcAddr` and `vkGetDeviceProcAddr`. D3D12: `ID3D12Device*` and the direct `ID3D12CommandQueue*`. Borrowed until `rhi_shutdown`. |
| `rhi_native_texture` | the `VkImage` (a `uint64_t`) and `VkFormat`, or the `ID3D12Resource*` and the resource's `DXGI_FORMAT` (typeless for the colour formats); the extent, mips and samples; `storage` (the texture was granted `RHI_TEX_STORAGE`); `nativeState[RhiState]`, the layout or resource state of each RHI state; D3D12 also `state`, the state recorded after the barriers recorded so far (Vulkan keeps no layouts: `stateTracked` is false) |
| `rhi_native_command_list` | the `VkCommandBuffer` or `ID3D12GraphicsCommandList*` an `RhiCommandList` records into, until it is submitted |
| `rhi_cmd_external_begin`, `rhi_cmd_external_end` | the bracket around external recording, below |
| `rhi_device_compute_caps` | what the device offers external compute, below |

`RHI_TEX_STORAGE` is the destination read's and external compute's: it is accepted on any single-sampled
RGBA8, RGBA16F or D32F texture the device can use as a storage image, with or without the
fragment interlock or ROV (Vulkan `VK_IMAGE_USAGE_STORAGE_BIT` where the format has the storage
feature; D3D12 `ALLOW_UNORDERED_ACCESS` for RGBA8 and RGBA16F). D32F is accepted but never granted
on D3D12, where a depth-stencil resource takes no UAV, and on most Vulkan devices (the grant
follows the format's storage feature); `RhiNativeTexture.storage` says what was granted. A bind
group's `RHI_BIND_STORAGE_TEXTURE` stays the destination read's RGBA8 view. A texture made without
the flag is made as before.

**The state contract.** The renderer transitions every input texture to `RHI_STATE_SHADER_READ` and
the output to `RHI_STATE_STORAGE` with `rhi_cmd_barrier` before the external dispatch, and back
after it. The external code is given those native states (`nativeState[RHI_STATE_SHADER_READ]`,
`nativeState[RHI_STATE_STORAGE]`; for FidelityFX they go in `FfxApiResource.state`) and must leave
every texture in the state it was given. `RHI_STATE_STORAGE` is the Vulkan `GENERAL` layout and the
D3D12 `UNORDERED_ACCESS` state; its Vulkan barrier scope now includes the compute stage (stage
`COMPUTE_SHADER`, accesses `SHADER_READ|SHADER_WRITE`) where the graphics queue takes compute
work, so a compute dispatch can read and write between two of the RHI's barriers (D3D12's
`UNORDERED_ACCESS` and `SHADER_READ` already cover every shader stage). Vulkan's `SHADER_READ`
barrier scope stays fragment-only; `rhi_cmd_external_begin`'s memory barrier carries the compute
read.

**The external bracket.** `rhi_cmd_external_begin(cl)` is refused (false, a log line, the first 8
and none after) inside a render pass, when already open, or on a device without compute
capabilities. Between begin and `rhi_cmd_external_end(cl)` the caller records anything into the
native list; the RHI records nothing and tracks nothing for it.

- Vulkan begin: the RHI's pending image barriers go out, then one memory barrier from every
  earlier stage's writes to the compute stage's reads and writes. End: one memory barrier from
  every stage to every stage, then the cached bindings are lost (the bind cache's viewport,
  scissor, index buffer, stencil reference, blend constant and vertex buffer knowledge, the dynamic
  depth and blend state, every descriptor set marked dirty) and the graphics pipeline bound at
  that point is bound again. Both barriers are counted in `RhiStats.barriers`. The next render
  pass records its own viewport and scissor; the next draw binds the sets and dynamic state its
  pipeline uses, so the draw after the pair needs no set call the draw before did not.
- D3D12 begin and end: the cached root signature, topology, root arguments, vertex buffer views,
  viewport, scissor and index buffer are forgotten (the next draw sets them); end sets the two
  descriptor heaps again (the external code sets its own) and the pipeline state again (one slot
  serves graphics and compute). The resource barriers are the caller's own `rhi_cmd_barrier`
  calls, already in the list.

**Capabilities.** `rhi_device_compute_caps` fills `RhiComputeCaps` (`ok` is the conjunction; `why`
names the first missing part). Vulkan: an API version of 1.1 or later (the one the RHI uses, so
`ICO_VK_FAKE_API` lowers it), a graphics queue family that takes compute work, subgroup basic and
arithmetic operations in compute shaders, `RGBA16F` and `RGBA16 UNORM` as storage images, and
`shaderStorageImageReadWithoutFormat` and `...WriteWithoutFormat`, which the device is now made with
where they are offered. `float16` reports `shaderFloat16` as offered (Vulkan 1.2 features); the
device is made with it only with the FidelityFX extensions below. D3D12: shader model 6.2 or later (asked down from 6.7), `WaveOps`, typed
UAV loads of `R16G16B16A16_FLOAT` and `_UNORM` (`TypedUAVLoadAdditionalFormats` and the formats' own
bits); `float16` is `Native16BitShaderOpsSupported` at 6.2 or later. The answer is logged once at
device creation (`external compute: offered|not offered...`), the log line to read from a
reporter's log. The renderer reads it before offering anything built on external compute.

**The FidelityFX extensions.** FidelityFX's Vulkan backend decides what to use from the device's
extension *list* (`vkEnumerateDeviceExtensionProperties`), not from what the device was made with,
and calls the entry points of what it finds: a listed `VK_KHR_dedicated_allocation` left off made
it call a NULL `vkGetBufferMemoryRequirements2KHR` (FFXFETCH's finding). So in a build with the
upscaler (`ICO_FFX`, `port/rhi/ffx/CMakeLists.txt` defines it for `ico_rhi_vulkan`) the device of a
Vulkan 1.2 or later driver is made with each extension of the set it acts on that the driver
lists, with the one feature the upscaler uses from it:

| extension | feature enabled with it |
| --- | --- |
| `VK_KHR_shader_float16_int8` | `shaderFloat16` (through `VkPhysicalDeviceVulkan12Features`) and the base feature `shaderInt16`: the backend reads `shaderFloat16` from the physical device, not from what was enabled, and then builds its 16-bit shader permutations, whose SPIR-V declares the Int16 capability as well |
| `VK_EXT_subgroup_size_control` | `subgroupSizeControl` |
| `VK_KHR_synchronization2` | `synchronization2` |
| `VK_EXT_descriptor_indexing` | `shaderStorageBufferArrayNonUniformIndexing` (through `VkPhysicalDeviceVulkan12Features`) |
| `VK_KHR_dedicated_allocation`, `VK_KHR_get_memory_requirements2` | none |
| `VK_AMD_buffer_marker` | none |
| `VK_AMD_device_coherent_memory` | `deviceCoherentMemory` |

The list read is the driver's own, not the one `ICO_VK_FAKE_API` shortens (the backend would see
the extension anyway; a faked 1.1 or 1.0 device takes none of the set); an extension the RHI already enabled for itself is not named
twice. `RhiComputeCaps.externalExts` is true when the set is whole; a driver listing
`VK_KHR_dedicated_allocation` without `VK_KHR_get_memory_requirements2` leaves it false, and so
does one reporting `shaderFloat16` without `shaderInt16` (the upscaler is then not offered: its
16-bit shaders could not be made). The RHI's own pipelines use none of these. One line at device
creation names what was enabled: `external compute extensions: enabled KHR_shader_float16_int8,
... (features: float16 on, int16 on, ...)`, and the `external compute:` line ends with `the FidelityFX
extensions enabled yes|no`. Builds without the upscaler (`ICO_FFX` off: Android, macOS, iOS,
arm64 Linux, the clang presets) make the device as before. `rhi_native_test` checks the set is
whole on a 1.2 device in an `ICO_FFX` build and absent otherwise.

**MoltenVK.** The Vulkan code path is the same; Metal has compute, storage images and subgroup
operations, but FidelityFX's Vulkan backend has not run on MoltenVK anywhere: may work; unverified.
The capability check above is the gate; a macOS test has to confirm it before anything relies on it there.

(`port/rhi/rhi_native.h`; `port/rhi/vk/vk_native.c`, `vk_cmd.c` (`rhi_cmd_external_begin`,
`rhi_cmd_external_end`, `vkr_state_scope`), `vk_device.c` (`vkr_probe_compute`, the FidelityFX
extensions in `vkr_create_device`), `vk_resource.c`
(`rhi_create_texture`); `port/rhi/d3d12/d3d12_native.c`, `d3d12_cmd.c`, `d3d12_device.c`
(`dx_probe_compute`), `d3d12_plan.c` (`d3dp_storage_texture_ok`, `d3dp_compute_caps`,
`d3dp_external_rebind`).)

## Backends in one build

Each backend library is compiled with `RHI_BACKEND_PREFIX` set to its short name (`vk`, `d3d12`,
`gl`).
`rhi.h` then includes `rhi_backend_names.h`, whose macros rename every entry point the backend
defines to `rhi_<prefix>_*`, so the backend's sources keep the plain names. The backend registers
its functions once with `RHI_BACKEND_DEFINE` (`rhi_backend_vk` at the end of `vk_device.c`,
`rhi_backend_d3d12` at the end of `d3d12_device.c`, `rhi_backend_gl` at the end of `gl_device.c`); `RHI_BACKEND_FUNCS` lists every entry point in
table order and types each field from `rhi.h`'s declaration (`port/rhi/rhi_backend.h`, header
comment; `port/rhi/rhi_backend_names.h`). Callers never include `rhi_backend.h`.

`rhi_backend.c` defines the real `rhi_*` functions as forwarders to the selected table. The linked
backends are listed by `ICO_RHI_HAVE_VK`, `ICO_RHI_HAVE_D3D12` and `ICO_RHI_HAVE_GL`, Vulkan
first. `rhi_create_backend(name)` takes "vulkan" (or "vk"), "d3d12" or "opengl" (or "gl"),
case-insensitive; NULL or "" takes
`ICO_RHI_BACKEND` when it names a linked backend, else the first linked one. It refuses a backend
not in the build and any change while a device is up; `rhi_backend_name(i)` lists the linked ones
(`port/rhi/rhi_backend.c` (`find`, `defaultBackend`, `rhi_create_backend`)). The window passes
`[video] backend` (default "vulkan"); after a graphics driver crash at start the relaunch's retry
step may name "d3d12" instead when the player chose none (`STARTUP_RETRY_ENV`,
`startup_retry_parse`); a name the build lacks logs
`window: renderer backend "<name>" is not in this build; using vulkan` and takes Vulkan.
`ICO_RHI_BACKEND` reaches only callers that pass no name (`port/platform/window_host.c`
(`ico_window_open`); [DISPLAY.md](DISPLAY.md#the-window-host)).

`port/rhi/CMakeLists.txt` builds `ico_rhi_vulkan` (option `ICO_RHI_VULKAN`, on), `ico_rhi_d3d12`
(`ICO_RHI_D3D12`, on for 64-bit Windows), `ico_rhi_opengl` (`ICO_RHI_OPENGL`, on except for
Android and Apple targets, built where SDL3 is found; it compiles `d3d12/d3d12_plan.c` for the
handle pools and the layout rules and links `ico_miniz` for the GLSL) and `ico_rhi` (the
forwarders, linking the backends);
`ico_rhi_vk` is what `port/render` and the shader tests link. `ICO_RHI_MOLTENVK` (on for Apple
targets) links the Vulkan backend to MoltenVK instead of compiling volk (`cmake/IcoMoltenVK.cmake`).
Vulkan-Headers and volk come from `tools/fetch_deps.sh` (the backend loads the Vulkan library at run
time); without SDL3 the backends are headless-only. The D3D12 backend uses mingw-w64's own headers
and loads `d3d12.dll` and `dxgi.dll` at run time (`port/rhi/CMakeLists.txt`, header comment).

The Direct3D 11 backend (`ICO_RHI_D3D11`, on for 64-bit Windows; [Direct3D 11](#direct3d-11))
compiles its shaders at
run time: `RhiShaderDesc` brings it the HLSL file, the entry, the macros and the embedded sources
rather than a blob, and `d3d11_shader_compile` (`port/rhi/d3d11/d3d11_shader.c`) turns them into
DXBC with `d3dcompiler_47.dll`, cached on disk per shader. The route, the cache file, its key and
its log lines are in [SHADERS.md](SHADERS.md#direct3d-11-run-time-compile).

### Wait hooks

`rhi_set_wait_hooks(&hooks)` (the dispatcher's, kept across `rhi_create_backend` as the wanted card
is) gives every later `rhi_init` the window's part in a driver call that may take long
(`RhiWaitHooks`, handed over as `RhiDeviceDesc.waits` when the caller leaves it NULL): `pump(ctx,
what, heldNs)` about every 50 ms while the calling thread waits, `stalled(ctx, what, heldNs)` once
when the call passed `limitNs` and the backend gave up on it, `made(ctx)`, which the dispatcher
calls after every `rhi_create_shader` and `rhi_create_pipeline` on every backend, and `moved(ctx)`
(the struct's last field), which OpenGL calls between two slices of a compile's wait when its
compile thread used the CPU in a window since the last call (the progress rule `limitNs` is judged
by, `gl_cpu_clock.h`). Only OpenGL waits
this way: its shader compiles and its fence waits ([OpenGL](#opengl)); the Vulkan and Direct3D
backends read nothing of it. The window sets them once before its first `rd_init`
(`port/platform/window_switch.c` (`ico_window_switch_wait_hooks`)): the pump takes the window's
events with `SDL_PumpEvents` when the waiting thread is the window's own (the render thread's waits
take none), `stalled` keeps the shader's name for the switch's box, `made` and `moved` are progress
for the switch's watchdog limit ([PLATFORM.md](PLATFORM.md#diagnostics)), and `limitNs` is the GPU hang
limit (`ico_diag_gpu_hang_limit`: half `watchdog=`, 15 s by default, 0 none). The tests and tools
set none, so their OpenGL compiles run on the calling thread.

`rhi_set_create_hook(fn)` (the dispatcher's, every backend) calls `fn(kind, debugName, bytes)` after
every `rhi_create_pipeline` and `rhi_create_buffer` that made one, on the thread that made it
(`RHI_CREATE_PIPELINE`, `RHI_CREATE_BUFFER`; a buffer's size, 0 for a pipeline); the batches
(`rhi_create_pipelines`, `_begin`) do not call it. The renderer sets it at `rd_init` to name what
play makes outside its key cache ([RENDER_POST.md](RENDER_POST.md#start-up)); NULL is none.

**The start-up shader set** (`rhi_plan_shaders`, `rhi_plan_progress`, `rhi_plan_end`; the
dispatcher's). `rhi_init` starts a device with no plan. The renderer counts the shaders
`rd__gpu_init` is about to make before its loops (`port/render/rd_shader_plan.c` `rd__shader_plan`:
the vertex entries, the fragment entries with their `_nodual` and destination-read twins, each name
`rd__make_shader` would hand over in this backend's form) and adds the parts decided later (the VU
policy's ten plain modules, the pre-pass's batch builds, the draw merge's modules) where they are
decided; `rd_init` ends the set after `rd__gpu_init` (`rhi_plan_end`), and the first
`rhi_begin_commands` ends one left open. While it is open the dispatcher numbers each
`rhi_create_shader` (`RhiShaderDesc.planIndex` from 1, `planTotal` the count so far, never below
the number made) for the backend's progress screen (OpenGL's, below), and `rhi_plan_progress`
gives the window's made hook the count of shaders the backend returned a handle for (its
`window: shaders:` steps, [DISPLAY.md](DISPLAY.md)); a shader asked for and refused is not counted
as made (a log once read "29 of 116 made" with 4 compiled: the count was of those asked for). The
end calls the made hook once more with the count at 0 and 0. A count apart from the number planned
writes `rhi: the start-up shader set ended with N asked for of the M planned, K made (...)`: the
renderer's start stopped early, or the screens counted wrong.

### Choosing the device

`rhi_adapter_list(out, max)` (a table entry) copies the devices the backend's last `rhi_init`
looked at, at most `RHI_MAX_ADAPTERS` (8), each a `RhiAdapterInfo`: the name, `suitable`
(hardware that can run the renderer; a software renderer, lavapipe's CPU device or WARP, is
listed unsuitable), `current`, `automatic` (the one the automatic rule picks), Vulkan's score (0 on
Direct3D, -1 for a device that cannot run) and the reason it is unsuitable. The device taken is,
in order (`port/rhi/rhi.h` (`rhi_set_adapter_wanted`)):

1. the backend's variable when set: `ICO_VK_DEVICE`, `ICO_D3D12_ADAPTER`, `ICO_D3D11_ADAPTER`
   (an index or a part of the name, or `warp` on Direct3D);
2. `[video] adapter`, the name the player picked, matched byte for byte among the runnable
   devices, the first of equal names (`rhi_adapter_match`); the dispatcher keeps it across
   `rhi_create_backend` (`rhi_set_adapter_wanted`, `rhi_adapter_wanted`, `port/rhi/rhi_backend.c`)
   and hands it to the selected backend at each `rhi_init` (the table's `set_adapter_wanted`);
   the window sets it from the config before `rd_init` and before each in-process switch
   (`ico_window_open`; `port/platform/window_switch.c` (`ico_window_switch_backend`)); a name no
   runnable device has logs `rhi_vk: [video] adapter "<name>" is not among the devices; automatic
   pick` (`rhi_d3d12:`, `rhi_d3d11:` the same) and takes step 3;
3. automatic: Vulkan's highest score ([Vulkan](#vulkan)), Direct3D's first suitable adapter in the
   high-performance order, else WARP.

One line lists them all and says which was taken and why (`rhi_adapter_list_text`):
`rhi_vk: devices: 0 <name> (suitable, score 1065) 1 <name> (unsuitable: a software renderer; score
165); picked 0 (automatic|[video] adapter "<name>"|ICO_VK_DEVICE=<v>)`; on Direct3D the same
without scores, `picked WARP (...)` for the software device. OpenGL lists the one `GL_RENDERER`
names and ignores the name (the system's driver picks the device). Windows' per-app graphics
preference does not reach the pick: Vulkan's score reads the device type and Direct3D asks for
`DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE`, so Automatic is the same on every start and the Options
row ([OPTIONS.md](../OPTIONS.md#choosing-the-graphics-card)) is how a player picks another card.

After the device line the Vulkan backend evaluates the device table once for the picked device,
with the tests' fakes (`vk_device_table.c`, `g_vkr.devTable`: the tile rule, the dynamic state, the
memory budget, the driver rows, the subpass class, the attachment read, the robustness ask, the VU
rows and the serial compiles read it), and prints its lines: the rows in force
out of the table's count, then one line a row with what it sets, its issue, the release it came in
and the condition to revisit it. OpenGL, Direct3D 11 and Direct3D 12 print the same lines after
theirs (no row is keyed on them). The renderer's summary ends with the rows' count; the header names
them, and is a key line of `report.txt`
([DEVICE_TABLE.md](DEVICE_TABLE.md#the-start-up-lines-and-the-summary)).

## Vulkan

**Device** (`port/rhi/vk/vk_device.c`). The loader may be Vulkan 1.0 (issue 158: Android 8's loader
has no `vkEnumerateInstanceVersion`, so volk reports 1.0): when it offers
`VK_KHR_get_physical_device_properties2` the extension is enabled on the instance and its KHR queries
stand in for the core ones, `vkr_features2` and `vkr_props2` (the log says `Vulkan 1.0 loader:
VK_KHR_get_physical_device_properties2`); a 1.0 loader without it (a driver older than the
extension) is taken too, the device then made without the extended queries and the optional
features off, as a 1.0 device on a newer loader (`vkr_has_props2`; review finding 5; the line
`Vulkan 1.0 loader without VK_KHR_get_physical_device_properties2: the device is used without the
extended queries (the optional features off)`; `ICO_VK_FAKE_API=1.0bare` and ctest
`rhi_vk_vk10bare`). The instance asks
for the loader's version at most 1.3, and a device is used at its own version at most the
instance's (`vkr_effective_api`; an instance at 1.3 leaves a 1.4 device its 1.4 outside MoltenVK).
A device needs Vulkan 1.1 at that version, or 1.0 with `VK_KHR_maintenance1` (the negative-height
viewport, `vk_cmd.c` `rhi_cmd_set_viewport`, and the transfer format features), which is enabled
with `VK_KHR_maintenance2` when offered (the UINT views' `VkImageViewUsageCreateInfo`,
`VkrState.viewUsage`; without it the view keeps the image's usages, `vk_resource.c`); a 1.0 device
takes the `VkRenderPass` path (dynamic rendering needs 1.1's multiview and render pass 2), logs
`Vulkan 1.0 device: VK_KHR_maintenance1; VK_KHR_maintenance2 yes|no; extended queries yes|no`, and
without the extended queries (a 1.0 device on a 1.1 loader) every optional feature is off and the
device is made without `VkPhysicalDeviceFeatures2`. Every device needs the swapchain extension on a window, a graphics queue
that can present, and RGBA8, RGBA8 UINT, R8 and D32F_S8 or D24S8 formats (D32F alone as a depth attachment is optional: some 1.0 drivers lack it, `RhiLimits.depth32Attachment` is then false and the effects depth is off, the device line saying `depth D32F attachment: yes|no (the effects depth is off)`); dynamic rendering
(core 1.3 or `VK_KHR_dynamic_rendering`) and timeline semaphores are not required (without them
`VkRenderPass` objects, [Render passes](#vulkan), and the fence ring,
[Bindings and synchronisation](#vulkan); `VKR_LEGACY_PASSES` 0 in `vk_internal.h` makes dynamic
rendering required again). Devices score discrete 1000,
integrated 500, virtual 200, CPU 100, plus 10 for core 1.3, 10 for core 1.1, 5 for dual-source blending, 20 for
dynamic rendering and 20 for timeline semaphores (`vkr_rate_device`). Below 1.2 the core 1.2 parts
are taken by their KHR names when offered: `VK_KHR_create_renderpass2` and
`VK_KHR_depth_stencil_resolve` (which `VK_KHR_dynamic_rendering` needs there),
`VK_KHR_timeline_semaphore`, `VK_KHR_driver_properties` (without it the driver is unnamed and its
`VkDriverId` 0) and `VK_KHR_image_format_list` (without it the UINT views' images are only mutable);
on a 1.1 device, or one without dynamic rendering, below 1.3 the first of
`VK_KHR_load_store_op_none`, `VK_EXT_load_store_op_none` and `VK_QCOM_render_pass_store_ops`
offered (`VkrState.storeOpNone`). Local read needs 1.3. The device line ends `; render passes
dynamic|legacy; sync timeline|fences` (and `; ICO_VK_FAKE_API=<profile>` under the switch). The
adapter line gives the PCI vendor and device ids (`device 10de:1b80`) and
the driver's name and version, decoded by
`rhi_driver_version_text`: NVIDIA's own driver as major 10 bits, minor 8, a third part 8 and a
fourth 6, Intel's Windows driver as major 18 bits and minor 14, every other driver in the Vulkan
version packing; `VkDriverId` decides, and the vendor id alone when it is 0
(`port/rhi/rhi_driver_version.h`; `port/rhi/vk/vk_device.c` (`vkr_driver_text`)). Only the features
used are enabled; the destination read takes `VK_EXT_fragment_shader_interlock` or
rasterization-order attachment access with `VK_KHR_dynamic_rendering_local_read`. Local read
itself (`RhiLimits.localRead`: a pass's own attachments read as input attachments after
`rhi_cmd_local_read_barrier`) is enabled wherever the device offers it, whatever the destination
read: `VK_KHR_dynamic_rendering_local_read`, or on a Vulkan 1.4 device without the extension
`VkPhysicalDeviceVulkan14Features.dynamicRenderingLocalRead` (`vkr_effective_api`: under MoltenVK
the instance's at most, 1.3, so there that branch waits for the instance to ask for 1.4), and the
device line ends `; local read yes|no` (`yes (Vulkan 1.4)` for the core feature) (`port/rhi/vk/vk_device.c`
(`vkr_create_device`)). `ICO_VK_FAKE_NO_DST` leaves it off too. D3D12 reports none. The attachment
read is not offered on Qualcomm's own Adreno driver (vendor 0x5143, `VkDriverId`
`QUALCOMM_PROPRIETARY` or unknown; not Mesa's Turnip): its reads return wrong colours (issue 89,
Adreno 830 on driver 512.800.72), and the device line says `rasterization-order attachment read off
on this driver (Qualcomm driver <version>: wrong results on Adreno; ICO_VK_ATTACHMENT_READ=1 tries
it)` (`port/rhi/rhi_driver_version.h` (`rhi_driver_is_qualcomm_proprietary`); the device table's
`ATTACHMENT_READ_OFF`, row `qualcomm`, [DEVICE_TABLE.md](DEVICE_TABLE.md);
[RENDER.md](RENDER.md#destination-reads-and-blend-paths)). The scene's
depth-stencil is D32_SFLOAT_S8_UINT, or D24_UNORM_S8_UINT when only that has the sampled and
transfer features (`vkr_choose_depth_stencil`).

| variable | effect |
| --- | --- |
| `ICO_VK_VALIDATION` | 1 adds `VK_LAYER_KHRONOS_validation` and debug utils; 0 keeps them off |
| `ICO_VK_DEVICE` | an index or a substring of the device name forces the pick (it wins over `[video] adapter`, [Choosing the device](#choosing-the-device)) |
| `ICO_VK_FAKE_LIMITS` | `mali` clamps the limits to a Mali-G68's (4 descriptor sets, 128 bytes of push constants, 16 sampled images a stage, 4096 allocations, ...); `min` holds the alignment, texture, render target, dynamic uniform, storage range and anisotropy limits to 256, 4096, 4096, 8, 2^27 and 16 |
| `ICO_VK_FAKE_LIMITS=moltenvk` | no limit clamped: the device is reported as MoltenVK (`RhiLimits.moltenvk`) without the attachment read (`rd_blend_selftest_moltenvk_storage`) |
| `ICO_VK_FAKE_D24S8` | 1 takes D24S8 where the device has it |
| `ICO_VK_FAKE_NO_DUAL` | 1 leaves dual-source blending off |
| `ICO_VK_FAKE_NO_VERTEX_STORES` | 1 leaves `vertexPipelineStoresAndAtomics` off (`RhiLimits.vertexStores` false: the VU record by compute dispatches or render targets) |
| `ICO_VK_FAKE_NO_COMPUTE_STORES` | 1 reports no compute stores (`RhiLimits.computeStores` false, `computeStoresOff` names it; the line `compute record stores: not offered: ICO_VK_FAKE_NO_COMPUTE_STORES (...)`): the compute bracket refuses, a dispatch records nothing ([Compute dispatch (the VU record)](#compute-dispatch-the-vu-record); `rhi_vk_nocompute`, `rd_vuprepass_selftest_nocompute_fallback`) |
| `ICO_VK_FAKE_NO_D32F_ATTACHMENT` | 1 hides the D32F depth-attachment bit: the device is still picked, `RhiLimits.depth32Attachment` is false (`rhi_vk_vk10_nod32f`) |
| `ICO_VK_FAKE_NO_DYNAMIC` | 1 leaves the dynamic depth and blend state off, `blend` the blend alone ([Dynamic state](#dynamic-state)) |
| `ICO_VK_FAKE_NO_MSAA` | 1 reports single sampling only |
| `ICO_VK_FAKE_NO_DST` | 1 reports no destination read and no local read |
| `ICO_VK_FAKE_ADRENO` | 1 takes the Qualcomm driver's branch: the attachment read not offered |
| `ICO_VK_FAKE_API` | `1.1` uses the device as a stock Vulkan 1.1 driver (Adreno 618 class): the instance and the device held to 1.1 (the KHR and EXT names of what is core later), and `VK_KHR_timeline_semaphore`, `VK_KHR_dynamic_rendering_local_read`, `VK_KHR_driver_properties`, `VK_KHR_image_format_list`, `VK_KHR_load_store_op_none`, `VK_EXT_load_store_op_none` and `VK_QCOM_render_pass_store_ops` reported absent (`vkr_fake_hidden`): the fence ring ([Bindings and synchronisation](#vulkan)), no dynamic rendering local read (the [subpass read](#local-read) instead), the driver unnamed; `VK_KHR_dynamic_rendering` is hidden too (`VKR_LEGACY_PASSES`), so the passes are `VkRenderPass` objects ([Render passes](#vulkan)) and the device line says `render passes legacy`; the line `ICO_VK_FAKE_API=1.1: the device is used as a Vulkan 1.1 driver without timeline semaphores, dynamic rendering, local read, driver properties, image format list or store op none`. `1.1ext` holds the versions to 1.1 and hides nothing (a 1.1 driver with the extensions: the timeline through `VK_KHR_timeline_semaphore`, dynamic rendering through `VK_KHR_dynamic_rendering`), local read off (it needs 1.3). `1.0` (issue 158) creates the instance at Vulkan 1.0 with `VK_KHR_get_physical_device_properties2`, as a 1.0 loader would, uses the device at 1.0 with `VK_KHR_maintenance1` and `VK_KHR_maintenance2`, hides what `1.1` hides, and clears volk's core 1.1 entry points after the instance and the device are made (`vkr_fake_10_entry_points`: the system's loader still hands out the instance-level ones at 1.0, so a core 1.1 call left unguarded stops the test at a NULL call); the line `ICO_VK_FAKE_API=1.0: the device is used as a Vulkan 1.0 driver (a 1.0 instance with VK_KHR_get_physical_device_properties2) without ...` (`rhi_vk_vk10`, `rhi_vk_swapchain_vk10`, the render twins `rd_*_vk10`, all with `ICO_VK_FAKE_NO_DYNAMIC=1` as on Android, label `vk10`: [TESTING.md](TESTING.md#the-render-suite-on-a-vulkan-10-driver)). `1.0bare` is `1.0` on a loader without `VK_KHR_get_physical_device_properties2`: the instance is made without it and the device without the extended queries (`rhi_vk_vk10bare`, review finding 5). All compose with `ICO_VK_FAKE_LIMITS=mali`; the device line ends `; ICO_VK_FAKE_API=<profile>`; another value is logged and hides nothing (`rhi_vk_vk11`, `rhi_vk_swapchain_vk11`, the render twins `rd_*_vk11` and `rd_pixel_vk11ext`, `rd_present_vk11ext`, label `vk11`: [TESTING.md](TESTING.md#the-render-suite-on-a-vulkan-11-driver)) |
| `ICO_VK_ATTACHMENT_READ` | 1 offers the attachment read on Qualcomm's driver too; ico-pc.ini `attachment_read` |
| `ICO_VK_LEGACY_PASSES` | 1 records the render passes as `VkRenderPass` objects on any device (the Intel driver row's path, `rd_display_change_2x_legacy`), 0 keeps dynamic rendering on a device of the row; unset, the row; ico-pc.ini `[dev] legacy_passes` ([Vulkan](#vulkan), **Render passes**) |
| `ICO_VK_FAKE_PASS_ROW` | tests only: `qualcomm` puts the device on Qualcomm's driver row alone (its passes `VkRenderPass` objects, `RhiLimits.passObjectsRow` set; nothing else of the driver faked): `rhi_vk_qcom_passes`, `_off`, `rd_pass_objects_ab` ([Vulkan](#vulkan), **Render passes**) |
| `ICO_VK_SUBPASS_READ` | `[dev] subpass_read`: 1 turns [the subpass read](#local-read) on without its probe on any `VkRenderPass` path (the device's own, the driver rows' and `[dev] legacy_passes`': `rhi_vk_subpass_vk11`, `_legacy_on`); 0 off; unset, [the probe's verdict](#the-subpass-reads-probe) decides |
| `ICO_VK_SUBPASS_PROBE_CLASS` | tests only: 1 runs [the subpass read's probe](#the-subpass-reads-probe) on a class off by default this release (Arm's under `ICO_VK_FAKE_VENDOR=0x13B5`, lavapipe's own), 0 keeps it off on any class: `rhi_vk_subpass_verdict`, `rd_subpass_probe_*` |
| `ICO_VK_SUBPASS_VERDICT` | tests only: the subpass read's verdict file (the game's is `ico-subpass-read.txt` beside its pipeline cache file; without either the read is off): `rhi_vk_subpass_verdict`, `rd_subpass_probe_*` |
| `ICO_VK_STORAGE_BARRIERS` | 1 puts the by-region barrier before a destination-read draw that only the validation layer needs |
| `ICO_VK_GLOBAL_BARRIERS` | 1 records a global barrier before every render pass and copy (`vk_cmd.c`) |
| `ICO_VK_DEPTH_ALWAYS` | 1 makes every depth test compare `ALWAYS`, static and dynamic (`vk_pipeline.c`, `rhi_cmd_set_depth_state`), with the line `ICO_VK_DEPTH_ALWAYS: every depth test passes (...)`: the occlusion measurement's run without the depth ([RENDER.md](RENDER_PERF.md#culling)); the picture is not the game's |
| `ICO_VK_PRESENT_WAIT` | 1 uses `VK_KHR_present_id` and `VK_KHR_present_wait` where offered (off otherwise) |
| `ICO_VK_FIFO_LATEST_READY` | 1 uses `VK_PRESENT_MODE_FIFO_LATEST_READY_EXT` where FIFO would be taken, when offered |
| `ICO_VK_POLL_SURFACE` | 1 polls the surface size after presents, as Android always does (`vk_swapchain.c`) |
| `ICO_GPU_ROBUST` | 1 enables `robustBufferAccess`, and `robustImageAccess2` and `nullDescriptor` where `VK_EXT_robustness2` offers them; 0 or unset: off, on every platform ([Device loss](#device-loss)); ico-pc.ini `gpu_robust`; the loss order's `robust` step sets 1 for its run |
| `ICO_GPU_CHECKPOINTS` | 1 enables `VK_NV_device_diagnostic_checkpoints` and `VK_EXT_device_address_binding_report` where offered ([Device loss](#device-loss)); ico-pc.ini `gpu_checkpoints` |

(`port/rhi/vk/vk_device.c` (`vkr_fake_limits`, `vkr_choose_depth_stencil`, `vkr_pick_device`);
`port/rhi/vk/vk_cmd.c`; `port/rhi/vk/vk_swapchain.c` (`vkr_poll_surface_on`)).

**Present mode** (`port/rhi/vk/vk_present_mode.c`, pure so its test compiles it alone). Under the
FIFO fallback (`forceFifo`, `s_fifoFallback` in `port/rhi/vk/vk_swapchain.c`, which also asks for exactly `minImageCount` images, two at least, and adds `, fifo fallback` to the `rhi_vk: swapchain` line): FIFO; the same from the first swapchain when `rhi_present_fifo_start`'s question says yes for the device with vsync off (`, fifo from the start` on that line): FIFO. With vsync:
mailbox when preferred and offered; FIFO latest ready when asked for and offered; else FIFO. Without
vsync: immediate wherever offered (the picture tears where the compositor lets it), then mailbox,
then FIFO (`vkr_choose_present_mode`). `vkr_present_wait_wanted` is true only when
`ICO_VK_PRESENT_WAIT` is set to anything but "" or "0", the device offers both extensions and SDL
can run the thread.

**Swapchain** (`port/rhi/vk/vk_swapchain.c`). BGRA8 UNORM (else RGBA8) in sRGB-nonlinear colour
space, so the game's colours are written as they are; `minImageCount + 1` images, held to the
surface's maximum; on a surface whose current transform is ROTATE_90, 180 or 270 (an Android phone
held sideways) that transform as the preTransform, the images the extent turned and
`VkrState.swapTurns` the quarter turns (`vkr_prerotate_turns`; `[dev] prerotate = false`,
`ICO_VK_PREROTATE=0`, keeps identity), else the identity transform where offered (the compositor
rotates; [DISPLAY.md](DISPLAY.md#the-turned-swapchain)). A rebuild keeps
the old swapchain until the first present on the new one succeeds, so the screen keeps its last
picture (`vkr_swapchain_create`). An out-of-date acquire returns id 0 and the presenter rebuilds; a
lost surface makes a new surface and swapchain. On Android (or with `ICO_VK_POLL_SURFACE=1`) the
surface's size is polled at every present for 15 s after a swapchain is made, then once a second,
since the driver can go on returning success while the surface changes size (`vkr_poll_surface`); the
poll and Android's suboptimal present also rebuild when the surface's turn changed (the phone turned
over, `vkr_swap_differs`).

**The display's times read back.** On Android alone (the screen's rule and the on-glass line, which use the times, are Android's; on the desktop and the Mac the extension is not enabled, the start line says `off (not on this platform: ...)` and the driver's present path is the one without the extension), where the device offers `VK_GOOGLE_display_timing` on a window,
the extension is enabled and, while the renderer presents pictures as made (`rhi_present_glass_use`, set by `rd_present_as_made`: vsync off, Frame rate Uncapped, the render thread on; an atomic flag each present reads once, its id saying which way it went), every present chains a `VkPresentTimeGOOGLE` with an id and a
`desiredPresentTime` of 0 (the specification: zero "specifies that the presentation engine may
display the image at any time"), so which pictures are shown and when is as without it, in every
present mode (in every other mode nothing is chained and nothing read: capped and vsync presents are made as without the extension); after each present that carried an id, on the presenting thread under the swapchain's lock,
`vkGetPastPresentationTimingGOOGLE` (no wait: it returns what the driver has) fills a 256-time ring
and `vkGetRefreshCycleDurationGOOGLE` gives the refresh for each new swapchain and again every second (a rate pin or an LTPO screen changes it without a new swapchain; a failed read keeps the period known before and is tried again 100 ms later, `display timing (read back): the display's refresh could not be read (VkResult R, N ns; failure K): ...`; a change is logged, `display timing (read back): the display's refresh is now P ms (was Q ms; change K)`, both the first 8 then every 100th, and the screen's model starts its grid and latch again from the first sample with the new period, counted on the on-glass line); `rhi_present_glass`
gives the calling thread's last present's id and takes the times (`port/rhi/vk/vk_glass.c`; the
start line `rhi_vk: display timing (read back): VK_GOOGLE_display_timing on (read only: ...)` or
`off (...)`). A swapchain made again by the present itself is not read after it is destroyed.
`VK_EXT_present_timing` is not used. OpenGL and Direct3D give none. The renderer's on-glass line
reads it ([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#the-on-glass-line)). The one exception to the desired time of 0: `rhi_present_desire(ns)` sets the calling thread's next present's `desiredPresentTime` (then 0 again), on the clock of `actualPresentTime` (the display's own: the extension's times are in ns of a monotonic clock, `CLOCK_MONOTONIC` on Android, the same the read-back gives, so no mapping is made); only the even cadence calls it, off by default, so no present asks a time in a default build ([DISPLAY.md](DISPLAY.md#interpolation-between-ticks)). Elsewhere it does nothing.

**The present-wait thread.** With `ICO_VK_PRESENT_WAIT=1` a thread waits on each present's id in
turn (`vkWaitForPresentKHR`, 4 ms a wait) and notes when it returned on `SDL_GetTicksNS`'s clock in
a 64-note ring. Ids go only to presents made while the window uses the timing (under its vsync
lock). A wait that returned at once found the present on the screen already: its time is the note
before when that was under half a millisecond earlier, else not known. Before the swapchain is made
again or destroyed the thread is held out of its waits for at most 100 ms (`vkr_pw_pause`); a thread
still in a wait then stops the timing and the swapchain goes on; at shutdown a thread that does not
end is left to end on its own (`port/rhi/vk/vk_swapchain.c`, the display's timing).

**Pipeline cache.** The window sets `pipelines-<key>.vkcache` in the [user folder](ARCHITECTURE.md#terms)
(Android: the app's cache folder), where `<key>` is 16 hex digits of a 64-bit hash of what the
driver's pipelines are made from, not of the build: every module of the embedded shader table
(`g_icoShaders`) by its name, stage, length and the XXH3-64 of its SPIR-V, in the table's order,
and `RD_PIPELINE_CACHE_FORMAT`, a number raised by hand when a change must not reuse the caches
written before it (`port/render/rd_cache_name.h`, `rd_pipeline.c` (`rd_pipeline_cache_file`),
`port/platform/window_host.c` (`ico_window_open`)). The driver's data holds its compiled pipelines,
each found by the driver's own hash of the whole creation (the modules and every state), so a
build whose shaders are the same as the last one's reads the file the last one wrote and starts
warm, and a state that changed only makes new pipelines in it; the header check below keeps the
data per device and driver. A build that changed any module names another file. The key's source
is logged once a run, `pipeline cache pipelines-<key>.vkcache (keyed by the shader set and the
pipeline format, not the build: a build with the same shaders starts warm)`. `rhi_init`
first removes every other `pipelines*.vkcache` and `pipelines*.vkcache.tmp` in that folder (the current
file and its `.tmp` stay, files of other names stay, a folder that cannot be listed logs
`pipeline cache: could not list <dir>; no other cache dropped` and goes on, a missing one nothing), one
line each: `pipeline cache: dropped <name> (made for other shaders, or named after a build)`, the build-named `pipelines-<commit>.vkcache` files among them
(`port/rhi/vk/vk_pipeline.c` (`vkr_cache_drop_others`); not done for a path whose file name does
not start `pipelines` and end `.vkcache`). It then loads the file when the file is 32 bytes to 64 MB, its
seal holds ([The pipeline cache's seal](#the-pipeline-caches-seal)) and its
header (`VkPipelineCacheHeaderVersionOne`: header size, version one, vendor id, device id,
`pipelineCacheUUID`) names this device; anything else starts empty with the part that differs
(issue 123): "is not a
cache this driver reads (header N bytes, version V)", "is for another device (vendor 0x.. device
0x..; this one 0x.. 0x..)", or, the same GPU with another cache id, "is from another driver for
this GPU (the driver's cache id differs: a driver update, or another driver picked; the shader set
is the same)"; data the driver refuses starts empty too. When no file of this shader set is there
and the drop removed an older set's, `pipeline cache: the shader set changed with this version (N
older files dropped): the cache starts empty once` follows the `starting empty` line. Every pipeline is created through it, and
`rhi_shutdown` writes it back to `<path>.tmp` and renames it over the file, not synced to the disk
(`pipeline cache: N bytes written to <path> at exit in T ms`), and not at all when its data's size
is the one this run loaded or last wrote (`pipeline cache unchanged, not written (N bytes in
<path>)`: a run that made no new pipeline; a 21 MB cache took seconds on a USB stick).
`rhi_pipeline_cache_save` writes it the same way while the device is up, flushed to the disk
before the rename, keeping the cache, and logs
`pipeline cache: N bytes written to <path> in T ms` (data of the size the file already holds is not
written again); the window calls it after the start-up set, so the file holds the set when a run
never reaches `rhi_shutdown` (a phone's system ends the app, or the device is lost). Nothing is
written after a device loss. D3D12 writes nothing (`port/rhi/vk/vk_pipeline.c` (`vkr_cache_load`,
`vkr_pipeline_cache_init`, `vkr_cache_write`, `rhi_pipeline_cache_save`,
`vkr_pipeline_cache_shutdown`)). `rhi_pipeline_cache_loaded` says whether a file was loaded; the
window passes it to the crash diagnostics, whose start-up retry deletes the file first
(`port/platform/window_host.c` (`ico_window_open`)).

### The pipeline cache's seal

The name says which shader set and pipeline format a cache file is for, and the data's header
which device and driver, but neither says the bytes after the header are the ones the driver gave.
Every write (`vkr_cache_write`, at a save and at exit) appends a seal after the driver's data:
the eight bytes `ICOPSEAL`, the data's size and its 64-bit FNV-1a hash, both little-endian (24
bytes; `port/rhi/rhi_cache_seal.c`, `rhi_cache_seal.h`). `vkr_cache_load` checks the seal before
the header and hands the driver only the part before it, and only when the seal's size is that
part's size and its hash that part's hash; otherwise the cache starts empty and one line says why:
`pipeline cache <path> not handed to the driver: <reason> (N bytes): starting empty`, the reason
"no seal at its end (a file this game's seal never closed: written without one, or cut short)",
"its seal's size is not the file's (a file cut short or grown after its write)" or "its bytes are
not the ones sealed (a file changed after its write)". A file written without a seal starts the
cache empty once, and the next write seals it. A loaded file says so:
`pipeline cache: N bytes from <path> (its seal held: the driver's own bytes as written, whole)`,
N the driver's part. So whatever the driver reads back at a start is exactly what that driver
wrote for this shader set on this device, or nothing (ctest `rhi_cache_seal`).

**Bindings and synchronisation.** A layout slot is a descriptor binding at the slot plus its type's
shift (`port/rhi/vk/vk_enums.h` (`vkr_bindTypeMap`): b 0, t 16, s 32, u 48, the shifts DXC compiles
with). Each frame slot owns a command pool, descriptor pools and the objects destroyed while it
recorded; every submit takes the next number of the port's counter (`VkrState.timelineValue`), which
`rhi_wait_frame` waits for; the first submit of a slot after its acquire waits on the slot's
semaphore and the present on the image's `renderDone` ([Frame slots and the submit
thread](#the-interface)) (`port/rhi/vk/vk_pipeline.c`; `port/rhi/vk/vk_cmd.c`, header comment). The
submission sync behind the counter (`port/rhi/vk/vk_sync.c`, `VkrSyncKind`) is one timeline semaphore
whose value is the number (Vulkan 1.2), or on a device without timeline semaphores a ring of 8
fences, number n signalling the fence at slot n % 8: one queue signals in submission order, so the
newest fence found signalled gives the newest number finished exactly, and a submit whose slot still
holds an unfinished number waits for it first (`rhi_vk: submission sync: submission N waits for
submission M, the fence ring's 8 slots all in flight (logged once)`). The fence path starts with
`rhi_vk: submission sync: a ring of 8 fences (no timeline semaphores...)`; it leaves out the empty
present batch's wait for the previous number (the semaphore signal already covers every earlier
submission on the queue), and the timeline path's submits are as before, field for field. The
watchdog and the loss report read the counter on both paths (`vkr_sync_init`, `vkr_sync_submit`,
`vkr_sync_reached`, `vkr_sync_wait`; `rhi_vk_vk11`'s sync cell: 24 submissions three times around
the ring, the last clear read back, every one seen finished).

**The recycled slot's clock (issue 123).** `rhi_read_timestamp_clock` (rhi.h) hands back, with the
stamps of the slot `rhi_wait_frame` recycled, what the CPU saw of that slot's GPU work
(`port/rhi/vk/vk_tsclock.c`): its submissions' CPU times (`vkr_tsclock_note_submit`, from
`vkr_submit_batch`); the recycle's wait, when it blocked; the indices recorded and those that came
back available; and, where `VK_KHR_calibrated_timestamps` or `VK_EXT_calibrated_timestamps` is
offered with the device's and the CPU's time domains (CLOCK_MONOTONIC, the performance counter on
Windows; both need `VK_KHR_get_physical_device_properties2` or Vulkan 1.1), one calibrated pair read
at the recycle: at a device's first recycle, at one whose wait blocked past `RHI_TS_TRACE_AFTER_MS`
and at the `RHI_FRAMES_IN_FLIGHT + 1` recycles after it (the replays in flight through the stall,
among them the one whose counter restarted: every restart in issue 123's logs came with such a
stall), not at every recycle (the driver call each replay was not needed by any line).
`recorded` holds the stamps of the slot's submitted lists only, so a list recorded and never
submitted cannot read as unwritten stamps; such lists are counted in `listsUnsubmitted` (the
`GPU clock` line's `N of the slot's lists with stamps were recorded and not submitted`). Enabling the extension also orders timestamps across submissions: without it the
specification orders only writes "in the same submission" ("Timestamp Queries"), and the renderer
compares the scene's and the present's lists and replay with replay. A recycle's wait that blocks
past `RHI_TS_TRACE_AFTER_MS` (50 ms) becomes timed waits of `RHI_TS_TRACE_STEP_MS` (4 ms) between
which the slot's query results are read without the wait bit (allowed: "may return VK_NOT_READY if
there are queries in the unavailable state", "Query Operation"), one trace point at each change:
which recorded stamps were available, whether they were still the slot's previous use's (its reset,
the first command of its first list, had not run: the GPU had not begun it), how far its submissions
had finished; the longest stretch with no change; and `again` when the available count fell after
the slot's own results had begun to come (its queries reset a second time: its first list ran
again, which a driver's reset and replay of the work in flight does). The wait returns when the
same number finishes as before, nothing is recorded, the picture is the same (the 123 dumps
replay byte-identical on lavapipe). Device line: `rhi_vk: timestamps: 64 valid bits, 52.083 ns a
tick; calibrated with the CPU's clock: on (VK_KHR_calibrated_timestamps, the device and
CLOCK_MONOTONIC)` or `...: not offered (a slow replay's start is placed from its wait instead)`;
`ICO_VK_CALIBRATED_TIMESTAMPS=0` keeps the extension off. On lavapipe a query read waits for the
queue, so its trace has one point, after the work; a phone's driver need not. The renderer's use:
[ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#issue-123-what-the-gpu-did-during-a-stall).

**What robust access does not cover (issue 123).** Robust buffer access bounds shader reads and the
vertex input ("access to vertex input data is bounds checked against the bound vertex buffer
range", "Robust Buffer Access"); the index fetch and the transfer commands are valid-usage rules
only, which a driver may fault on. `port/rhi/vk/vk_range.c` checks every indexed draw's
`(firstIndex + indexCount) * index size` against the bound index buffer's bytes from its offset,
every buffer copy's source and destination, every buffer-to-texture and texture-to-buffer copy's
buffer rows (the last row its own texels; BC blocks) and texture region, and every texture copy's
regions against their mip; one past them is recorded as before and logged: `rhi_vk: a command past
its resource: an indexed draw's indices reaches 68 of 64 (replay R, frame F; N such commands this
run): robust access does not cover it, a GPU may fault on it` (the first 8, then every 100th). Every
device; nothing changes where nothing is past.

Every buffer and
texture has its own `VkDeviceMemory` (`port/rhi/vk/vk_resource.c`, header comment). Each memory kind
tries an ordered list of memory types, and a type the driver refuses (a full heap) passes the
allocation to the next: uploads go to a device-local, host-visible type first, but one whose heap is
under 1 GB (the PCIe BAR window without resizable BAR) takes uploads of up to 16 MB only, and once it
refused an allocation it is tried last, so uploads go through system memory
(`port/rhi/vk/vk_memory.c`, `vkr_memory_candidates`).

**Render passes** (`port/rhi/vk/vk_renderpass.c`, header comment). `rhi_cmd_begin_render_pass`
describes the pass once (`VkrPassDesc`: per attachment the view, format, samples, the layout the
state tracking put it in, the load and store ops, the clear; the area and the framebuffer's size),
issues the hazard barriers from it and records it with `vkr_pass_begin`: with dynamic rendering the
`VkRenderingInfo` it always recorded, field for field; on a device without it
(`VkrState.legacyPasses`, the device line's `render passes legacy`) `vkCmdBeginRenderPass` with a
cached `VkRenderPass` (one subpass, no dependency but [the subpass read](#local-read)'s, every
attachment's initial, subpass and final layout the one it is already in, so the pass makes no
transition and the barriers before it order it; a pass without attachments a subpass without them)
and a cached `VkFramebuffer`. The path is
also taken by a device of the driver row (`port/rhi/rhi_pass_row.h`: Intel's own Windows driver,
vendor 0x8086 with `VK_DRIVER_ID_INTEL_PROPRIETARY_WINDOWS` or no driver id on a Windows build, at
Vulkan 1.3.215 or older, the final drivers for 6th to 10th gen graphics, whose `vkCmdBeginRendering`
crashed in the first picture after a live switch from 1x to 2x: issue 123's Intel HD 530 report,
`igvk64.dll+0x5cfab9` reading 0x68, and other ports' reports on the same drivers) and by any device
with `[dev] legacy_passes = true` (`ICO_VK_LEGACY_PASSES=1`); `legacy_passes = false` (`0`) keeps
dynamic rendering wherever the device offers it (`vk_device.c` (`vkr_pass_row_apply`)). Both rows
are the device table's `PASS_OBJECTS` (`intel-windows-1.3.215` and `qualcomm-android`,
[DEVICE_TABLE.md](DEVICE_TABLE.md)). A second
row (`rhi_vk_pass_row_qualcomm`, issue 123; on Android alone, its evidence's platform: on Windows on Snapdragon the driver keeps dynamic rendering and the device start says `render passes: dynamic rendering on Qualcomm's own driver: its row (VkRenderPass objects, issue 123) is Android's alone, ...`) takes it on Qualcomm's own driver (vendor 0x5143 with
`VK_DRIVER_ID_QUALCOMM_PROPRIETARY` or no driver id; every Adreno, every version; Turnip keeps
dynamic rendering): the Adreno 740 of issue 123 and the Adreno 710 of issue 211 hang inside a pass
about once in 500 pictures, every such run on dynamic rendering, and the `VkRenderPass` path removes
that path as a cause with the same attachments, ops, layouts and barriers, so the same picture
(`rd_pass_objects_ab`: 0 bytes differ on the stage 12, opening and Mali dumps; the analysis in
[ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#issue-123-the-hang-detector-and-the-pass-path)).
Unlike the Intel row it leaves the VU record's store passes without an attachment
(`RhiLimits.storePassTarget` stays the Intel row's and the subpass read's); `RhiLimits.passObjectsRow`
holds its reason while it holds the device's passes and `RhiStats.passObjects` counts the passes
begun as `VkRenderPass` objects (on any `VkRenderPass` path), for the attempt's line
(`rd_replay_tool --stats`: `render passes: N begun, M as VkRenderPass objects`, M = N under a
row, 0 with dynamic rendering; `rd_pass_objects_ab` holds both). Its line:
`rhi_vk: render passes: VkRenderPass objects, not dynamic rendering: Intel's Windows driver at
Vulkan 1.3.215 or older (...); [dev] legacy_passes = false (ICO_VK_LEGACY_PASSES=0) gives dynamic
rendering`, and the device line's `render passes legacy (<the reason>)`. Such a 1.3 device keeps
everything else of 1.3 (the timeline, `STORE_OP_NONE`, the dynamic depth state); dynamic
rendering's local read is off on that path (those Intel drivers offer none), and so is the subpass
read unless `[dev] subpass_read = on` asks for it (off by default everywhere). Before either path's
driver call `vkr_pass_begin` stores the pass's shape for the crash report ([Device
loss](#device-loss)); the dynamic path's `pColorAttachments` is NULL when the pass has no colour
target and its attachment array is zeroed. `rhi_cmd_begin_render_pass` refuses a target without an
attachment view before any barrier or driver call, the pass's draws skipped (`rhi_vk: render pass:
target without an attachment view (colour 0, WxH, format F; the pass's draws are skipped; N so
far)`, the first 8 then every 100th; nothing in the RHI makes such a texture today). A read-only
depth stores with `STORE_OP_NONE` at 1.3 or where `VK_KHR_load_store_op_none`,
`VK_EXT_load_store_op_none` or `VK_QCOM_render_pass_store_ops` gave it (`storeOpNone`), else with
`STORE` (dynamic rendering keeps its 1.3 check). A pipeline on that path names the render pass of
its compatibility class (formats and sample count, fixed ops and layouts; `vkr_renderpass_compat`,
looked up in `vkr_pipe_prepare` on the calling thread) instead of chaining
`VkPipelineRenderingCreateInfo`; the device chains no dynamic rendering feature and leaves
`cmdBeginRendering` unset. The caches: 128 render passes, never evicted (when full a pass is made
for one use and its destroy deferred: `rhi_vk: render pass cache full (128): further render passes
are made for one use`), and 256 framebuffers keyed by the compatible pass, the views and the size
(when full the least recently used is deferred: `rhi_vk: framebuffer cache full (256): ...`).
`rhi_destroy_texture` defers its view's framebuffers before the views (`VKR_GARBAGE_FRAMEBUFFER`;
a later view may reuse the handle), a swapchain image's release destroys them at once (the device
idle), and `vkr_release_all_objects` destroys both caches first. The first pass made logs `rhi_vk:
render passes: VkRenderPass objects (no dynamic rendering), the first with N colour target(s)...;
read-only depth stored with STORE_OP_NONE|STORE (no store op none)`; a pass whose objects could not be
made is not begun (`rhi_vk: render pass: no VkRenderPass or framebuffer for ...`).

**A read-only depth sampled by its own pass** (`RhiLimits.depthSampledReadOnly`, `rhi.h`
`RhiDepthAttachment.readOnlyDepth`): until this capability the rule was "a depth tested without
write and the same texture bound for sampling is not allowed; use a copy", from the RHI's first
headers with no reason given. Vulkan sets it where the read-only depth's store op is NONE (core
1.3 on dynamic rendering; `storeOpNone` on a VkRenderPass, the same test `rhi_cmd_begin_render_pass`
makes): the attachment and the sampled image both in `DEPTH_STENCIL_READ_ONLY_OPTIMAL`, both
aspects loaded and stored with NONE, so the pass writes nothing and may sample the depth aspect
(the registry's `VUID-vkCmdDraw-None-06886`, `-06887`, `-10796`, `-10797`, `-12339`, `-12340`).
The caller loads both aspects (`RHI_LOAD_LOAD`) and binds no pipeline that writes depth or
stencil. OpenGL (a texture attached to the bound framebuffer and sampled is a feedback loop), D3D11
and D3D12 leave it false: the caller samples a copy there (`rd_fog_ro.c`,
[RENDER_PERF.md](RENDER_PERF_2.md#the-fogs-depth-read-in-place)).

**Queue priority.** The game's one queue is made at the driver's default global priority on every
device: no `VkDeviceQueueGlobalPriorityCreateInfo` is chained and no global priority extension is
enabled. The previous release asked high on Qualcomm's own driver under Android (issue 123's
second attempt); it was taken off (issues 215 and 123: the issue 123 tablet's hangs did not change
and its reporter saw the whole tablet slow down while the game ran, and it was new on the issue 215
handheld that ends at every start). A read-only start line keeps the device's offer in the log:
`rhi_vk: queue priority: the driver's default (medium), not asked: global queue priority KHR and
EXT offered (the game's queue family 0's priorities: 3: low, medium, high); the game asks no device
for a global priority (the high priority asked on Qualcomm's own driver under Android taken off,
issues 215 and 123)`, beside the offer line's `the game's one queue made at priority 1.0 with no
global priority asked (the driver's default, medium)`. The ctests `rhi_vk_qprio_none` (lavapipe on
Qualcomm's row, passing on that line) and `rhi_vk_qprio_source` (no source under `port/` names the
structure) hold it.

**Android surface.** With a driver the app loaded itself the instance belongs to another loader, so
`vk_surface_android.c` makes the surface through the `vkGetInstanceProcAddr` given to volk instead
of SDL's; the surface is NULL while the app is in the background and the caller tries again
(`port/rhi/vk/vk_surface_android.c`, header comment).

**Render area.** A render pass larger than one of its attachments would draw past the image's end:
`rhi_cmd_begin_render_pass` logs the first such pass with the sizes, asserts in a Debug build,
counts it and clamps the area, viewport and scissor to the smallest attachment, and every scissor set
while the pass is open is cut to that area, so the renderer's own full-target scissor cannot reach
past it; a pass that fits is untouched (`port/rhi/vk/vk_cmd.c` (`vkr_pass_area_fits`,
`rhi_cmd_set_scissor`)). Inside that size the pass's own area (`RhiRenderPassDesc.area`, cut to
it; one that leaves nothing is the whole size, Vulkan wanting an extent above zero) is the
`renderArea` offset and extent of `VkRenderingInfo` and of `VkRenderPassBeginInfo` (the legacy
path's framebuffer stays the attachments' size, `vk_renderpass.c`); the default scissor is the
area, the default viewport the whole size, and every scissor set while the pass is open is the
intersection of the asked one and the area (an empty one keeps its offset, extent 0): the
specification asks that all rendering stay inside the render area and restricts the load, store
and resolve operations to the pixels inside it (`VkRenderPassBeginInfo`), so the pixels
outside keep their contents on every device (`rhi_vk`'s `renderAreaCell`). The D3D12 backend clamps its default
viewport and scissor the same way (`port/rhi/d3d12/d3d12_cmd.c` (`dx_pass_area_check`)).

**Test hooks** (`port/rhi/vk/rhi_vk.h`): the validation error count, a forced present result
(suboptimal, surface lost, out of date), swapchain creation and retirement counts, a stand-in for
`vkWaitForPresentKHR` (and one that hangs), the last limit a creation reached, a texel ceiling
that makes texture creation fail as out of memory, and the count of render passes clamped to their
attachments (with a switch that keeps the Debug build's assert quiet).

## Direct3D 12

**Device** (`port/rhi/d3d12/d3d12_device.c`). `d3d12.dll` and `dxgi.dll` are loaded at run time, so
the Vulkan path of the same executable never depends on them. A module loaded from outside the
system directory (ReShade's `dxgi.dll` beside the program) makes `rhi_injector_name` "ReShade".
Adapters are enumerated discrete first (`EnumAdapterByGpuPreference`); a software adapter or one
without feature level 11_0 is skipped; with none the device runs on WARP (`dx_pick_adapter`). Each
enumerated adapter logs `rhi_d3d12: adapter N: <name>`, followed by
`(unsuitable: a software adapter, or no feature level 11_0)` for one it skips, then the devices
line ([Choosing the device](#choosing-the-device)), and the device line
is `rhi_d3d12: <adapter> (D3D12, feature level 11_0[, WARP][; driver version a.b.c.d])[, headless]`,
the user-mode driver's version in four 16-bit parts (`dx_driver_text`, `rhi_init`).

| variable | effect |
| --- | --- |
| `ICO_D3D12_DEBUG` | 1 the debug layer and the DXGI debug factory; 0 off |
| `ICO_D3D12_ADAPTER` | `warp`, an adapter index or a substring of its name (it wins over `[video] adapter`) |
| `ICO_DX_FAKE_NO_DST` | 1 reports no destination read (no ROVs) |
| `ICO_DX_FAKE_NO_TIMESTAMPS` | 1 turns GPU timestamps off (`rhi_timestamps_supported` false) |
| `ICO_D3D12_FRAME_LATENCY` | the swapchain's frame latency (below) |

The debug layer's info queue keeps corruption, errors and warnings and drops the clear-value
performance notes (`port/rhi/d3d12/d3d12_device.c` (`dx_setup_info_queue`)). A failed call logs
`rhi_d3d12: <call> failed (HRESULT 0x...) at <file>:<line>`; a lost device (removed, reset, hung,
driver internal error) is logged once with the removed reason; later failures are counted, not
logged (`port/rhi/d3d12/d3d12_device.c` (`dx_check`)).

**Frames and fences** (`port/rhi/d3d12/d3d12_cmd.c`). One `ID3D12Fence` on the direct queue: every
`rhi_submit` executes its list and stores the next signalled value in the current frame slot
(`dx_signal`); `rhi_wait_frame` moves to the next slot, waits for that slot's value and then resets
its command allocators, descriptor rings and deferred destroys (`dx_recycle_frame`,
`dx_wait_fence`); `rhi_wait_idle` signals and waits at once. Each wait is counted into `fenceWaits`
and `fenceWaitNs`.

**Bookkeeping** (`port/rhi/d3d12/d3d12_plan.h`), header-free so it is tested on every host: the
`RhiState` to `D3D12_RESOURCE_STATES` table (depth SHADER_READ and DEPTH_READ are one state, PRESENT
is COMMON) and the barrier plan (UNDEFINED takes the tracked state); buffer tracking for copies
(COMMON at a list's start, COPY_DEST, then GENERIC_READ); same-state copy ordering (a second copy
into a texture in one list goes through COPY_DEST, COMMON, COPY_DEST); the descriptor rings (one
shader-visible heap per type, split into a region per frame slot, the sampler heap keeping one
persistent descriptor per sampler); bind group layouts as up to two descriptor tables in register
space `<group>` with each dynamic uniform a root CBV; constant buffer view sizes; the DXBC input
signature reader; the handle pools. Every resource is committed (`d3d12_resource.c`); textures are
created typeless and viewed typed (`d3d12_enums.h`).

**Swapchain** (`port/rhi/d3d12/d3d12_swapchain.c`). `DXGI_SWAP_EFFECT_FLIP_DISCARD` on the SDL
window's HWND, `DX_SWAP_BUFFERS` (3) BGRA8 buffers, stretch scaling, DXGI's Alt+Enter turned off.
`DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING` is set when DXGI 1.5 offers it, and
`DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT` when a frame latency is wanted; the same flags
go to `ResizeBuffers`, since DXGI refuses a change of the waitable flag (`dx_swap_flags`).
`ICO_D3D12_FRAME_LATENCY` "0" makes no waitable object (Present blocks on a full queue), "1" to "3"
that latency (1 serialises the CPU and the GPU), anything else 2, which logs
`ICO_D3D12_FRAME_LATENCY=<v> is not 0..3: frame latency 2` (`dx_frame_latency_wanted`). After
creation `SetMaximumFrameLatency` and `GetFrameLatencyWaitableObject`: a failed
`SetMaximumFrameLatency` logs `frame latency N not set: no waitable object` after the `DX_CHECK`
line, a missing object `no frame latency waitable object: Present waits for the display`; either way
the swapchain goes on without the wait (`dx_frame_latency_open`). Creation logs
`swapchain WxH, 3 buffers, frame latency N (waitable)` or `..., no waitable object`
(`dx_swapchain_create`). While the object exists, `rhi_acquire_backbuffer` waits on it before each
acquire, skipped after an occluded Present; the wait comes before the
[replay](ARCHITECTURE.md#terms) records and is timed into `acquireNs`, so `Present` returns at once,
the picture is drawn after the wait rather than before it, and the wait for the display lands in the
replay's "acquire" phase; the first acquire waits too. `rhi_present` calls `Present(1)` with vsync
and `Present(0)` without (`DXGI_PRESENT_ALLOW_TEARING` where allowed), times it into `presentNs`,
treats `DXGI_STATUS_OCCLUDED` as not shown, reads the frame statistics (`PresentCount`,
`PresentRefreshCount`, `SyncRefreshCount`, `SyncQPCTime`) after a shown present, and resizes the
buffers when the window's pixel size changed, as DXGI has no out-of-date result.
`rhi_resize_swapchain` calls `rhi_wait_idle` before `ResizeBuffers` and returns false for a zero
size (minimised), which the caller retries at the next resize. `rhi_present_mode_name` reports
`fifo` with vsync, `immediate` without vsync where tearing is allowed, else `mailbox`. The surface
calls do nothing: a DXGI swapchain stays on its window (`port/rhi/d3d12/d3d12_swapchain.c`).

**Not implemented on D3D12**: mailbox with vsync, the display's timing of presents, the pipeline
cache file, and the Vulkan-only stats (the memory gauges and counts above; `port/rhi/d3d12/d3d12_device.c`). On Windows
the vsync lock takes the display's vblanks from the window's own clock thread on
`IDXGIOutput::WaitForVBlank`, outside the RHI and for both backends
(`port/platform/display_clock_win.c`; [DISPLAY.md](DISPLAY.md#the-vblank-clock)).

**Test extras** (`port/rhi/d3d12/rhi_d3d12.h`): the debug layer's error count, whether it is active,
and whether the device runs on WARP.

## Direct3D 11

The Direct3D 11 backend (`port/rhi/d3d11/`, prefix `d3d11`, `rhi_backend_d3d11`) is for cards and
drivers that have neither Vulkan nor Direct3D 12. It compiles in the `win-x64` and `win-x64-clang`
cross builds. CI's `windows` job runs the renderer's tests on it through WARP, Microsoft's software
adapter, with the debug layer on ([TESTING.md](TESTING.md#the-render-suite-on-direct3d-11-warp));
all of them pass there with no debug-layer error, and the rules the debug layer named are in the
**Debug layer rules** paragraph below. No hardware device has been seen drawing with it (issue 126:
on a GTX 750 Ti at feature level 11_0 both start-up self-tests read back their cleared target and
the screen stayed black; the cause found on WARP, the uniform updates the runtime dropped, is fixed
but not confirmed on that card). The fog probe's log line reads `z=n/a idx=n/a` here: a depth
texture is copied only into a readback buffer, so the probe has no depth texels, and
`rd_fog_selftest.cmake` accepts that only when the log has `rhi_d3d11:` lines.
`port/rhi/d3d11/d3d11_internal.h` holds the shared state and states which file provides what.

**Device** (`port/rhi/d3d11/d3d11_device.c`). `d3d11.dll` and `dxgi.dll` are loaded at run time and
an injector beside the program is named as on D3D12. Adapters are enumerated discrete first; one is
suitable when `D3D11CreateDevice` takes it at feature level 11_1 or 11_0 (a list with 11_1 that the
runtime answers `E_INVALIDARG` is tried again without it); with none, or with
`ICO_D3D11_ADAPTER=warp`, the device is made on `D3D_DRIVER_TYPE_WARP` (`d11_pick_adapter`,
`d11_create_device`). The device needs the Direct3D 11.1 interfaces (`ID3D11Device1`,
`ID3D11DeviceContext1`: Windows 8 and later) and `ConstantBufferOffsetting`; without them `rhi_init`
fails with `rhi_d3d11: Direct3D 11.1 is needed (...)` (`d11_require_11_1`). Each adapter logs
`rhi_d3d11: adapter N: <name>` as on D3D12, and the device line is

`rhi_d3d11: <adapter> (D3D11, feature level 11_1|11_0[, WARP][; driver version a.b.c.d]); 11.1
interfaces yes, partial constant buffer updates yes|no (upload constant buffers mapped: discard,
then no-overwrite)|no (upload constant buffers mapped: discard under the written mark), command
lists by the driver|emulated by the runtime; tearing yes|no|n/a; debug layer on|off|asked for, not
installed; shader cache <dir>|none[; headless]`

(the two `no` forms: the device has `MapNoOverwriteOnDynamicConstantBuffer` or not, **Upload
buffers** below)

| variable | effect |
| --- | --- |
| `ICO_D3D11_DEBUG` | 1 the debug layer (`D3D11_CREATE_DEVICE_DEBUG`, its info queue drained into the log as `rhi_d3d11 debug <severity> (id N): <text>`) and the DXGI debug factory; 0 off |
| `ICO_D3D11_ADAPTER` | `warp`, an adapter index or a substring of its name (it wins over `[video] adapter`) |
| `ICO_DX_FAKE_NO_TIMESTAMPS` | 1 turns GPU timestamps off, as on D3D12 |
| `ICO_D3D11_FAKE_NO_PARTIAL_CB` | 1 takes the path of a device without partial constant buffer updates (the upload buffers' constant buffers mapped) on any device; logs `rhi_d3d11: partial constant buffer updates: off (ICO_D3D11_FAKE_NO_PARTIAL_CB)` (`rhi_d3d11_test`'s section 1b) |
| `ICO_D3D11_FRAME_LATENCY` | the swapchain's frame latency, as `ICO_D3D12_FRAME_LATENCY` |

A failed call logs `rhi_d3d11: <call> failed (HRESULT 0x...) at <file>:<line>`; a lost device is
logged once with its removed reason and the last eight submissions (`d11_check`).

**Driver text (Vulkan).** `vkr_driver_text` reads VK_KHR_driver_properties into the device line
(`; device vvvv:dddd; driver <name> <info>, version <v>`) and, for a Mesa driver, appends `, Mesa
25.3.0-devel`: the Mesa version `rhi_mesa_version_parse` finds in `driverInfo` (`Mesa 25.3.0-devel
(git-bbdd688)`; tolerant of case, `-`, `_` and `v` after the word; `RhiMesaVersion` in
`rhi_driver_version.h` holds major, minor, patch and a devel flag for `-devel`). The summary line carries
the same text. `RhiLimits` also holds `driverName`, `driverVersion`, `driverId`, `apiMajor`, `apiMinor`
and `mesa` for the Android Graphics driver page's last-seen line and the profile line's `turnip:` note;
the other backends leave them empty. No behaviour reads the Mesa version yet (the plain VU set stays
for every Turnip, `rd__vu_set_choose`).

**Limits** (`d11_fill_limits`). As D3D12's except: `copyRowPitchAlign` 1 and `copyOffsetAlign` 4
(uploads to textures are `UpdateSubresource` from the CPU copy), `maxDynamicUniforms` 4, `rov`
false (Direct3D 11.3 has rasterizer-ordered views; they stay off, untested), and
`colorBytesPerPixel` 0 (no bound: eight RGBA32 targets at feature level 11_0), so the VU vertex
pre-pass is on as on the other backends (`port/render/rd_replay_vu.c`), its record copied into its
storage buffer by the compute shader below; below feature level 11_0 (which `rhi_init` never
takes) it would be 32 with the line `rhi_d3d11: feature level below 11_0: no compute shader for
the texture-to-buffer copy: the VU vertex pre-pass stays off`. The sample counts come from `CheckMultisampleQualityLevels` over RGBA8 UNORM and UINT
and D32S8, logged as `rhi_d3d11: multisampling: sample counts 0x..`.

**Frames** (`d3d11_device.c`). Each frame slot has eight command lists, each a deferred context made
on first use and kept. `rhi_begin_commands` hands out the next one; `rhi_end_commands` calls
`FinishCommandList` (the deferred context's state is cleared); `rhi_submit` first writes the upload
ranges the list read (below), then `ExecuteCommandList` on the immediate context in submit order,
releases the executed `ID3D11CommandList` at once (a list kept alive still references the swapchain
buffer it drew into, and `ResizeBuffers` returns `DXGI_ERROR_INVALID_CALL` while one is; the
deferred context is kept), and marks the slot's `D3D11_QUERY_EVENT` pending. `rhi_wait_frame` ends
the event of the slot it leaves once, after all of that slot's work (a query is read before it is
ended again, rule 4 below), moves to the next slot and polls its event
(`GetData`, which also flushes; `Sleep(0)`, then `SwitchToThread`, between polls), then releases the
slot's unsubmitted command lists, garbage and bind groups (`d11_recycle_frame`). `rhi_wait_idle` ends an event
of its own and waits for it. A wait past 5 s logs
`rhi_d3d11: a wait for the GPU has taken over 5 s; still waiting (once)`.

**Upload buffers** (`d3d11_resource.c`). `rhi_map_buffer` of an `RHI_MEM_UPLOAD` buffer hands back
a CPU copy (the shadow) whose address never changes, as the renderer keeps the pointer. A buffer is
up to three D3D11 buffers, one per bind class its usage asks for (vertex and index; constant, which
Direct3D 11 binds alone; structured shader resource, which cannot carry the vertex or index flag),
`D3D11_USAGE_DEFAULT` (the constant one `D3D11_USAGE_DYNAMIC` on a device without partial updates,
below). The command path notes each range a list reads from an upload buffer,
per class (`d11_cmd_touch`: bind group uniforms and storage ranges, vertex and index ranges with
their draws' extents, copy sources); `rhi_submit` writes each noted range from the shadow into that
class's buffer with `UpdateSubresource1` before the list executes (`d11_buffer_flush`), so a list
sees what the CPU wrote before its submit. Constant buffers take a partial update with
`D3D11_COPY_NO_OVERWRITE` where the driver offers `ConstantBufferPartialUpdate` (rule 1 below).

**The written mark.** The renderer's ring is VERTEX|INDEX|UNIFORM|STORAGE upload memory
(`rd_upload.c` `newRing`), so it is three D3D11 buffers. Each list's notes are one span per buffer
and class, the lowest to the highest byte it read. The VU draws' bind group (`rd_replay_vu.c`
`vuGroup`, cached per buffer) binds the ring as storage from byte 0 to its whole size (or
`maxStorageRange`) and passes the stream's start in a uniform, so the storage class's note is the
whole bound range; an indexed draw's vertex note runs to the buffer's end. Written as noted, every
`rhi_submit` with a VU draw would copy the ring's full capacity (4 MB at first, grown and never
shrunk; about 11 MB on issue 126's GTX 750 Ti, hundreds of MB after a stage change with many pack
replacements) into the structured buffer, plus the uniform and vertex spans. So the renderer says
which bytes a frame wrote: `rd__ring_alloc` calls
`rhi_buffer_note_written(ring, end)` with the end of what it has handed out (`port/render/rd_replay.c`;
the ring is append-only within a replay, every write lands at an offset it handed out, and the
other backends' hook is a no-op). The buffer keeps the mark with the frame it was noted in
(`D11Buffer.written`, `writtenFrame`: the frame's first note sets it, later ones raise it), and
`rhi_submit` cuts each noted range at the mark before writing it (`d11_buffer_written_end`): the
storage note of the whole ring becomes the bytes the frame wrote. The cut is made at the submit,
not when the range is noted, because a group bound once (the storage view) serves draws whose
bytes were allocated after its bind. A byte past the mark is one this frame did not write, so no
list reads it as this frame's data; a buffer never noted is written over every noted range as
before. `d11_buffer_flush` still rounds each range out to 16 bytes inside the buffer, so the
structured part's writes stay whole elements (rule 2 below) at a mark on any byte. The written
bytes a submit makes are counted in `RhiStats.uploadWriteBytes` (`RdPerfRecord.backendWriteBytes`;
the window's `uploaded KB per replay` line ends `; Direct3D 11 submits wrote N KB to the GPU`,
[DISPLAY.md](DISPLAY.md#the-stats-lines); the replay tool's `--stats` and `--time` print a line
of them on Direct3D 11). The first note logs `rhi_d3d11: upload writes: a submit writes the ranges
its lists read under the renderer's written mark (the first: N of the ring's M bytes); constant
buffers by range (partial updates)|mapped, ...|written whole (logged once)`.

**Constant buffers without partial updates.** A device without `ConstantBufferPartialUpdate`
(possible at feature level 11_0) cannot take a box on a constant buffer, so `UpdateSubresource1`
would write the whole constant buffer at every submit. An upload buffer's constant part is there a
`D3D11_USAGE_DYNAMIC` buffer (`D11Buffer.cbMapped`; only beside another part; a copy reads the
first part, `d11_first_part`, which is this one for a buffer with constant and storage parts but no
vertex or index part: legal, a DYNAMIC buffer is readable by the GPU, and no such upload buffer
exists today) that `rhi_submit` maps on the immediate context and fills with the noted range from the
shadow (`d11_cb_map_write`): a frame's first map of it is `D3D11_MAP_WRITE_DISCARD` (a fresh copy,
so the lists of earlier frames still in flight keep theirs), later maps in the frame
`D3D11_MAP_WRITE_NO_OVERWRITE` when the device has `MapNoOverwriteOnDynamicConstantBuffer`. That
writes no byte a list already submitted may still read with other values: within a frame the ring
only grows, so a range two lists read is written again with the same bytes, as rule 1 already
relies on for `UpdateSubresource1`. Without `MapNoOverwriteOnDynamicConstantBuffer` every map is a
`DISCARD` that writes everything the frame wrote, from 0 to the written mark (or the whole buffer
when never noted). A buffer whose DYNAMIC part cannot be made logs `rhi_d3d11: buffer <name>: no
DYNAMIC constant buffer of N bytes: written whole at each submit instead (logged once)` and keeps
the whole-buffer write; a failed map logs once and leaves that submit's constants stale. Issue 126's
card reports partial updates, so it never takes this path; `ICO_D3D11_FAKE_NO_PARTIAL_CB=1` takes it
on any device (`rhi_d3d11_test` section 1b runs the cells so on WARP under the debug layer). Uniform
bindings are windows into the
constant buffer (`VSSetConstantBuffers1` and `PSSetConstantBuffers1`, first constant = offset / 16,
whole 256-byte blocks); storage bindings are structured SRVs of 16-byte elements, eight kept per
buffer. `RHI_MEM_DEVICE` buffers are filled by copies; an `RHI_MEM_READBACK` buffer is a staging
buffer plus the shadow, refreshed at `rhi_map_buffer`, and a `rhi_cmd_copy_texture_to_buffer` into
one goes through a staging texture whose rows are written into the shadow at the map
(`d11_readback_texture_target`). Textures are typeless with typed views as on D3D12, each with its
RTV, writable and read-only DSV and SRV made at creation. Shaders are recorded at
`rhi_create_shader` and compiled the first time a pipeline needs them (`d11_shader_compiled`, on the
pipeline workers, once per shader).

**Pipelines** (`d3d11_pipeline.c`). A pipeline is the vertex and pixel shader, the input layout,
three state objects, the topology and the strides. `rhi_create_pipelines` works in the D3D12
backend's three steps: on the calling thread the checks and the state objects; on the Win32 workers
(`RHI_PIPELINE_THREADS_MAX`, `maxThreads` obeyed, `CreateThread` taken from kernel32 by address as
on D3D12) the shaders (`d11_shader_compiled`: `d3d11_shader_compile` through the DXBC cache, then
`CreateVertexShader` or `CreatePixelShader`, once per shader, a failure kept and not retried) and
`CreateInputLayout` from the vertex shader's DXBC, its RHI locations matched to the input
signature's elements by register order (`d3dp_location_element`, as on D3D12); on the calling thread
again the pool slot. The blend (independent per target, the dual-source `SRC1` factors on target 0,
`*_COLOR` factors in the alpha equation replaced by their alpha twins as on D3D12, blending off on
an integer target), depth-stencil (the caller's compare: reversed depth is `GEQUAL`; stencil only
on a format with stencil) and rasterizer (no culling, depth clip and scissor on, multisampling per
the pipeline's sample count) objects are shared: a table per kind keyed by the description's bytes
holds one reference each until `rhi_shutdown` (`d11_pipelines_release`); Direct3D 11 keeps at most
4096 of a kind, and past that a pipeline is not created
(`rhi_d3d11: pipeline: 4095 distinct <kind> states, the most Direct3D 11 keeps; ...`, once). The
pool is `RHI_PIPELINE_POOL_MAX` with the other backends' line
(`rhi_d3d11: pipeline pool full (4192); N refused so far`, the first 8 then every 100th); a
pipeline whose shader failed logs `rhi_d3d11: pipeline <name> not created: vertex|pixel shader
<name>: <reason> (N so far)` on the same schedule and counts in `pipelineFailures`
(`pipelineLastError` the `CreateInputLayout` HRESULT where that failed, else 0). A destroyed
pipeline's shader and layout references are released with its frame slot.

**Command path** (`d3d11_cmd.c`). Every `rhi_cmd_*` call records on the list's deferred context;
the deferred context starts each recording with nothing bound. Barriers record nothing (Direct3D 11
orders every read after every write itself). A render pass unbinds every SRV the list bound
(a texture must not be a shader resource and a target at once), sets the RTVs and the writable or
read-only DSV, clears (`ClearRenderTargetView`, integer targets with the integer value as on D3D12;
`ClearDepthStencilView` unscissored) or discards (`DiscardView` for a `DONT_CARE` load: a colour
target, or a depth target whose aspects are both `DONT_CARE`, only when the pass covers the whole
texture, since `DiscardView` drops the whole view), and sets the viewport and scissor to
the pass (clamped to the smallest attachment, logged once, as on D3D12); its end unbinds the
targets so a later pass can sample them. `rhi_cmd_set_pipeline` sets the input layout, topology,
shaders and the three state objects, the blend constant and stencil reference with them;
`rhi_cmd_set_stencil_ref` and `rhi_cmd_set_blend_constant` set the bound pipeline's object again
with the new value. At a draw each dirty bind group of the pipeline's layouts binds its entries to
their own registers in the stages the slot names (both when it names none): uniforms as constant
buffer windows (`VSSetConstantBuffers1`/`PSSetConstantBuffers1`, first constant = (offset +
dynamic offset) / 16, the window whole 256-byte blocks; `d11_set_cb`: a window equal to the one the
register holds is not set again, and where the runtime emulates command lists (`command lists
emulated by the runtime` in the device line) the same buffer with another window is unbound first,
the workaround Microsoft documents in the `VSSetConstantBuffers1` remarks ("Calling
VSSetConstantBuffers1 with command list emulation") for the emulation dropping a call naming the
bound buffer with only its offset or size changed; a driver that records command lists itself takes
the new window alone (one call a stage for a changed window, not two); every draw's
uniforms are windows of the one ring buffer), storage buffers and textures as SRVs,
samplers (the point/clamp default for an empty slot), each SRV and sampler register set only when
it does not already hold that view or sampler (`D11CmdState.srvSet`, `smpSet`, per stage; a pass's
start clears the SRVs with their record); the destination read's storage texture is
never bound (`rov` false). `rhi_cmd_set_depth_state` and `rhi_cmd_set_blend_state` log once and do
nothing (`dynamicDepth`/`dynamicBlend` false). Every range a list reads from an upload buffer is
noted with `d11_cmd_touch` as it is recorded: the uniform window and storage range of each bound
entry, the vertex range of each draw (`[first, first + count)` vertices of a per-vertex binding,
the instances of a per-instance one; an indexed draw's from the binding's offset to the buffer's
end, the indices being unknown there), the index range of each indexed draw, and the source of a
buffer copy. Copies: `rhi_cmd_copy_buffer` is `CopySubresourceRegion` into every part of a device
buffer (the structured part in whole 16-byte elements, rule 2 below), or into a readback buffer's
staging buffer; `rhi_cmd_copy_buffer_to_texture` (from an
upload buffer only, logged once otherwise) reads the shadow when it is recorded, with
`UpdateSubresource1` and a box (BC regions rounded up to whole blocks as on D3D12), except where the
driver leaves command lists to the runtime (`command lists emulated by the runtime` in the device
line), whose deferred `UpdateSubresource` applies a box's offset to the source too: there the rows
become a texture of their own (created with them as its contents) copied in on the GPU;
`rhi_cmd_copy_texture` is `CopySubresourceRegion` (depth formats whole only);
`rhi_cmd_resolve_color` is `ResolveSubresource`; `rhi_cmd_copy_texture_to_buffer` goes into a
readback buffer through its staging texture (`rd_crack_fill.c`'s count copy), and into a
storage-only device buffer through the compute copy below (the VU vertex pre-pass's record,
`rd_replay_vu.c` `vuRecPassCopy`); anything else is refused (the fog paths, `rd_fog_path.c`: the
buffer path's depth copy, the fog probe and the edge probe, are gated off on Direct3D 11).

**The compute copy** (`d3d11_cmd.c` `d11_copy_texture_to_storage`). Direct3D 11 has no copy from a
texture into a buffer on the GPU, and the pre-pass needs one between two passes of one list: its
three RGBA32_UINT planes into the frame slot's record buffer, read by the next pass's vertex
shaders and the main ones as `StructuredBuffer<uint4> vu_rec_buf`. The backend's own compute
shader (`cs_5_0`, HLSL embedded in `d3d11_cmd.c`, compiled at the first such copy through the
same `d3dcompiler_47.dll` as the game's shaders, `d3d11_shader_compile_text`, no cache) runs a
thread a texel, 64 a group: `Texture2D<uint4>.Load` of texel (x + i, y + j) into element
`dstOffset / 16 + j * rowPitch / 16 + i` of a `RWStructuredBuffer<uint4>`; its 32-byte constant
buffer (the region, the first element, the pitch) is written with `UpdateSubresource` on the list's
deferred context before each dispatch. The resources: an RGBA32_UINT texture made with
`RHI_TEX_COPY_SRC` (single-sampled) gets `D3D11_BIND_SHADER_RESOURCE` and its SRV; a storage-only
device buffer (`RHI_BUF_STORAGE_READ | RHI_BUF_COPY_DST`, no vertex, index or uniform use) gets
`D3D11_BIND_UNORDERED_ACCESS` on its structured part and a UAV over the whole part (a device that
refuses them gets the plain part, logged once, and its copies are refused). Before the dispatch
every SRV the list bound is unbound (a buffer cannot be a UAV and an SRV at once; the bind groups
are bound again at the next draw, as at a pass's start); after it the copy's SRV and UAV are
unbound (the texture becomes a target again in the next pass). The runtime orders the dispatch
after the draws that read the buffer before it and before every later read. Its limits, each
refused with `rhi_d3d11: rhi_cmd_copy_texture_to_buffer: <why>; skipped (N so far)` (the first 8,
then every 100th): an RGBA32_UINT single-sampled source, a storage-only device destination,
`dstOffset` and `rowPitch` in whole 16-byte elements (the structured part's rule), the region inside
the texture and the rows inside the buffer, outside a render pass. Its lines:

```
rhi_d3d11: texture-to-buffer copies into storage buffers: a compute shader (cs_5_0, 64 texels a group, made in <t> ms; the VU vertex pre-pass's record)
rhi_d3d11: texture-to-buffer copy by the compute shader: the first, <w>x<h> texels at (<x>,<y>) into byte <offset>, rows <pitch> bytes apart (logged once)
rhi_d3d11: texture-to-buffer copies into storage buffers: the compute shader could not be made (<the compiler's message>): every such copy is skipped, and the VU vertex pre-pass's start-up self-test turns the pre-pass off
```

A copy the shader could not serve leaves the record's words zero, so the renderer's start-up
self-test (`rd_vuprepass_selftest.c`) finds the pictures different and turns the pre-pass off for
the run, followed on Direct3D 11 by `rd: VU pre-pass: self-test failed on Direct3D 11; its last
draw: ...`.

A pass whose colour target and depth target differ in size logs `rhi_d3d11: render pass: colour
target WxH with a depth target WxH: Direct3D 11 binds a depth-stencil view only with targets of its
size (the first 8 reported)`: Vulkan and D3D12 draw where both are, while Direct3D 11's
`OMSetRenderTargets` refuses a depth-stencil view whose dimensions are not the targets' (the debug
layer names it), which would leave the pass with no target; the line is a diagnostic, nothing
changes. Each draw keeps a copy of its state (viewport, scissor, target and depth sizes and format,
topology, whether a pixel shader and an input layout are bound, the vertex buffers, the b0..b3
windows per stage, the pipeline's state objects), made into one line only when asked:
`RhiStats.lastDrawText` (a function, NULL on the other backends), which the blend and fog
self-tests append when they fail (`rd: blend: self-test failed on Direct3D 11; its last draw:
draw N (plain|indexed, V x I): viewport x,y wxh depth a..b; scissor l,t..r,b; target WxH format F,
depth WxH[ read-only]; topology T, pixel shader yes|none, input layout yes|none (vertex buffers
0x.. bound 0x..); blend on|off S/D op O, mask 0x.; depth on|off write W func F, stencil on|off ref
R; cull C, scissor test on|off, depth clip on|off; constants vertex b0 N@F ..., pixel ...; feature
level 11_1|11_0, constant buffer offsets yes, partial updates yes|no, command lists by the
driver|emulated by the runtime`, and the same after `rd: fog: self-test failed on Direct3D 11`).

**Swapchain** (`d3d11_swapchain.c`). As D3D12's (three BGRA8 buffers, the frame latency waitable
object, tearing without vsync, the frame statistics, the resize at a present after the window's
size changed, the same `rhi_present_mode_name` rule), with `FLIP_SEQUENTIAL` where `FLIP_DISCARD`
is refused (Windows 8 and 8.1), logged as `rhi_d3d11: FLIP_DISCARD refused (HRESULT 0x...):
FLIP_SEQUENTIAL`; where that is refused too while it asks for the frame latency waitable object
(a Windows 8.1 flag, so on Windows 8.0), the swapchain is made without it (`rhi_d3d11: FLIP_SEQUENTIAL with the frame
latency waitable object refused (HRESULT 0x...): without it`) and Present waits for the display. Under the flip model buffer 0 is always the one to draw, so it is the one RHI
texture; its RTV is made again after every `ResizeBuffers`. Creation logs
`rhi_d3d11: swapchain WxH, 3 buffers, flip discard|flip sequential, frame latency N (waitable)` or
`..., no waitable object`. The frame latency wait (up to 50 ms, in `acquireNs`) is made once a
present: by the acquire, or ahead of it by `rhi_wait_present_room` after the present
(`frameLatencyWaited`, then the acquire does not wait again; a new waitable object clears it); none
after a present that queued nothing (failed or occluded) or with a backbuffer still acquired. The
WARP job's swapchain run (`rhi_d3d11_test` part 3) asks it twice after each present (the same
answer) and once with a backbuffer acquired (false).

**The shader cache folder** (`d3d11_device.c`, `d11_cache_setup`). The window's pipeline cache path
`<pref>/pipelines-<key>.vkcache` becomes the folder `<pref>/pipelines-<key>.d3d11`, one DXBC
file per shader, keyed with `<key>` and the HLSL sources themselves among the rest
([SHADERS.md](SHADERS.md#direct3d-11-run-time-compile)), so a source change the SPIR-V does not show
still compiles again; another key's `pipelines-*.d3d11` folder (a build-named one among them) is
removed at `rhi_init` with
`rhi_d3d11: shader cache: dropped <name> (another version of the game)`. Any other path (a test's)
gets `<path>.d3d11`, nothing dropped. A folder that cannot be made logs
`rhi_d3d11: shader cache folder <dir> could not be made: the shaders are compiled at every start`.
`rhi_pipeline_cache_loaded` is true once a shader came from the folder, `rhi_pipeline_cache_save`
logs the counts (`rhi_d3d11: shader cache <dir>: N hits, M compiles, K failed`; also at the first
`rhi_wait_idle` after a compile, and at `rhi_shutdown`), `rhi_pipeline_cache_size` is the folder's
DXBC bytes.

**Timestamps**. Per frame slot a `TIMESTAMP_DISJOINT` query begun at the slot's first submit and
ended when `rhi_wait_frame` leaves it, around 256 `TIMESTAMP` queries the lists end; read when the
slot comes round again, every query the slot ended, also when the stamps are dropped (rule 4
below). A disjoint frame's stamps are dropped (`rhi_d3d11: GPU timestamps: a frame's clock was
disjoint ...`, once).

**Debug layer rules**. What the debug layer requires of this backend, each rule with the message
id it reports when broken (`rhi_d3d11 debug <severity> (id N)` in the log). Where the debug layer
reports an error, the runtime drops the call, with or without the debug layer, so a broken rule
draws less than it should and nothing else says so.

1. A partial update of a constant buffer (`UpdateSubresource1` with a box) passes
   `D3D11_COPY_NO_OVERWRITE` or `D3D11_COPY_DISCARD`, and only on a device that reports
   `ConstantBufferPartialUpdate` (error 288). Without the flag every uniform window the renderer
   writes is dropped: the shaders read zeros, nothing reaches the targets, and the start-up
   self-tests read back their clear colour. `d11_buffer_flush` passes `NO_OVERWRITE`, which is the
   upload buffers' contract (the CPU writes a range no submitted list still reads, as Vulkan's
   mapped memory requires); `DISCARD` would drop the rest of the buffer. The other parts take no
   flag.
2. A copy into a structured buffer covers whole elements of its stride, 16 bytes here (error 280,
   "the width of the source box is not a multiple of the destination resource structure stride").
   The mesh arena's copies (`rd_upload.c`) end at a mesh's last index, on any 4-byte boundary. The
   structured part takes the 16-byte-aligned range around the copy from a part of the same buffer
   the copy has just written (`d11_copy_into_structured`; the parts hold the same bytes, so the
   bytes around the range stay the buffer's own); a storage-only buffer takes the aligned range
   from the source and logs `rhi_d3d11: rhi_cmd_copy_buffer: N bytes into M of a storage-only
   buffer cover part of a 16-byte element: the whole elements are copied from the source (logged
   once)`.
3. A pixel shader that writes `SV_Target1` with one target bound (warning 3146081, "The Pixel Shader
   expects a Render Target View bound to slot 1, but none is bound") is valid: the second output is
   discarded. The renderer's dual-output shaders (`common.hlsli` `DualOut`) are used with blending
   that does not read `SRC1` as well (blending off, the premultiplied and destination-alpha forms);
   with the `SRC1` factors the blend state consumes the output and the warning is not reported
   (`rhi_d3d11_test`'s dual-source cells draw without it). The warning stays.
4. A query is read with `GetData` (an `S_OK` answer) before it is begun or ended again (warnings 408
   and 410; valid, the earlier results are abandoned). The slot's event is ended once per slot use,
   at `rhi_wait_frame`, and polled when the slot comes round; every timestamp query and the disjoint
   query a slot ended are read when it comes round, with `D3D11_ASYNC_GETDATA_DONOTFLUSH` for the
   stamps (the slot's event has passed, so nothing waits).

**Not implemented on Direct3D 11**: the destination read, the
`gpu_checkpoints` breadcrumbs, mailbox with vsync, the display's timing of presents, and the
memory gauges.

**Unverified**, all of it, and these first: the upload ranges each list notes (a range left out
draws stale data), the written mark's cut (a read past the ring's written end would draw stale
data; CI's render suite on WARP draws through it), the mapped constant buffers of a device without
partial updates (a `DYNAMIC` buffer mapped on the immediate context and read by command lists
recorded on deferred contexts; WARP has partial updates, so only `ICO_D3D11_FAKE_NO_PARTIAL_CB=1`
reaches it), the single window bind on a driver that records command lists, the constant buffer windows' offsets, the order of the deferred lists against
the uploads at submit, `UpdateSubresource1` with a box on a deferred context of a driver that
records command lists itself and the texture-and-copy route where it does not,
`CopySubresourceRegion` into a constant buffer part of a device buffer, the compute copy on a
real card (WARP runs it in `rhi_d3d11_test`'s section 1f and the pre-pass checks of the render
suite), FXC's acceptance of every game entry under `vs_5_0`/`ps_5_0`, the input layouts against FXC's input signatures, the
flip-model resize, the first `rhi_init` on a real card. CI's `windows` job (WARP, the debug layer
where the runner can add it) is the first evidence on any of these; its logs are the artifact
`d3d11-warp-logs`. On a Windows machine, `rhi_d3d11_test.exe` (below, [Tests](#tests)) is the first
thing to run, and the game with `ICO_D3D11_DEBUG=1` once the Graphics Tools optional feature is
installed (the debug layer's first error goes to the log).

**Test extras** (`port/rhi/d3d11/rhi_d3d11.h`): the debug layer's error count, whether it is active,
whether the device runs on WARP, and the feature level.

## OpenGL

OpenGL 4.3 core with `ARB_clip_control` and `ARB_buffer_storage` (both core in 4.5), or a 4.2
core context with every 4.3 feature the backend uses as an extension and the shaders' version line
rewritten ([BACKENDS.md](BACKENDS.md#opengl-42) lists them), on Windows and Linux. The backend links no GL library: SDL3 makes the context and `SDL_GL_GetProcAddress` gives
every entry point (`port/rhi/gl/gl_loader.h` `GL_FUNCS`: 141, the 4.3 core ones required, clip
control, buffer storage, texture barrier, multi bind and `glMaxShaderCompilerThreadsKHR` optional), called as `glf.Name` (not `gl`, the
backend's `RHI_BACKEND_PREFIX`).

**Context** (`port/rhi/gl/gl_device.c` (`gl_create_context`)). With a window, the window must have
been made with `SDL_WINDOW_OPENGL`, else `rhi_init` fails with
`rhi_gl: the window was made without SDL_WINDOW_OPENGL; no OpenGL context on it`. Headless
(`sdlWindow` NULL), the backend starts SDL's video when nothing has (the `offscreen` driver as a
hint, so `SDL_VIDEO_DRIVER` still picks another; it makes its contexts through EGL without a
display) and makes a hidden 1x1 `SDL_WINDOW_OPENGL` window of its own: double-buffered, no depth or
stencil, no sRGB. Either way the context asks for 4.3 core (a driver gives its newest compatible
version) with the debug flag under `debugLayers`. A failure logs `rhi_gl: no OpenGL 4.3 core
context (<SDL's error>); asking for an OpenGL 4.2 core context`, and the 4.2 core request follows;
when it fails too, a context of the driver's own choosing is made only to log its version, vendor
and renderer. `rhi_gl: driver: OpenGL version "<GL_VERSION>", vendor "...", renderer "...", GLSL
"..."; context made: OpenGL M.m core (asked for 4.3 core[, refused, then 4.2 core])` follows every
context made. The checks then refuse a driver below 4.2, a 4.2 context without one of its
extensions (`rhi_gl: OpenGL 4.2 context: refused: the driver lacks N of the extensions ...`, each
named), or one without clip control or buffer storage, with `rhi_gl: OpenGL 4.3 with
ARB_clip_control is needed; this driver offers <GL_VERSION> (<GL_RENDERER>)` (or `... with
ARB_buffer_storage ...`), and name every entry point missing (`rhi_gl: the driver has no glName
(OpenGL 4.3 core; on a 4.2 context its extension)`). Each refusal also notes the box's line
(`rhi_start_note.h`, [BACKENDS.md](BACKENDS.md#when-no-backend-starts)). The device line is
`rhi_gl: <renderer> (OpenGL M.m core|compatibility, <GL_VERSION>; GLSL <version>)[, headless];
index values up to N`, followed by `rhi_gl: limits: uniform align N, dual-source yes|no, MSAA
1|2|4|8, interlock yes|no (image units N), texture barrier yes|no, BC yes|no, anisotropy N, max
texture N, entry points 141 (N optional missing), debug output on|off, clip origin lower left (vertex
y negated)`. With a window, `rhi_gl: creating the OpenGL 4.3 core context on the window` comes
before the context is asked for, and these start lines (the context's failure lines too) are
written out at once (`GL_LOG_DIRECT`: stderr is fully buffered on Windows and flushed by the host
loop, so a hang in the driver's start would keep them).

**Clip space** (`gl_defaults`). `glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE)` with every vertex
program's `gl_Position.y` negated after its `main` (`gl_resource.c` `gl_flip_vertex_y`: a
`#define main ico_gl_vertex_main` after the `#version` line and a `main` of the backend's own at the
end, so every return is covered) gives OpenGL the renderer's D3D-style conventions: depth 0 to 1
(reversed-Z GEQUAL as on the other backends), row 0 of every target and texture at the top,
`gl_FragCoord` from the top left, viewports and scissors in the same coordinates. The viewports,
scissors, uploads and readbacks pass through unflipped. `GL_UPPER_LEFT` would give the same rows
without the negation, but not the same fill rule: an edge through pixel centres is a tie (every GS
sprite and screen edge is one, the GS sampling rules in [RENDER.md](RENDER.md)), and Mesa's
drivers (llvmpipe, radeonsi, iris) flip their rule under `GL_UPPER_LEFT`, so a framebuffer object
takes the bottom edge's row and leaves the top edge's: every sprite one row low, its first row left
at what was there (`rd_tex_gl` "PSMT8 sprite: 16 pixels differ"). At `GL_LOWER_LEFT` a framebuffer
object keeps Direct3D's and Vulkan's top-left rule in memory rows, which the common cells'
fill-rule cell checks on every backend. OpenGL leaves the rule to the driver, so another vendor's
driver may still differ; the limits line ends `clip origin lower left (vertex y negated)`. Only the
window's framebuffer 0 has its row 0 at the bottom, so the swapchain is a texture blitted upside
down at present (below). The other fixed state: no dithering, no
`GL_FRAMEBUFFER_SRGB`, the vertex shader's point size, no culling, no depth clamp, no primitive
restart, the first vertex's flat attributes (`glProvokingVertex(GL_FIRST_VERTEX_CONVENTION)`, the
D3D and Vulkan rule), the scissor test on, pixel rows packed at 1 byte.

**Bindings** (`gl_internal.h` `gl_bind_point`; the GLSL's side in [SHADERS.md](SHADERS.md)): uniform
block `b` at binding `b`; storage buffer `t` at `16 + t`; sampled texture `t` at texture unit
`16 + t`; storage image `u` at image unit `u` (the translation step takes the SPIR-V's 48 off: OpenGL 4.3 guarantees only 8 image units). GLSL has combined samplers only, so a bind
group's sampler goes to the unit of each texture it samples: the group's sampler slot with the
texture's number, else its lowest one. Integer textures, the RGBA8_UINT view and multisampled
textures get no sampler object (OpenGL filters none of them; an integer texture under a filtering
sampler is incomplete and reads zeros): every texture carries point sampling, clamping and its
level range as its own state. A bind group is a run of entries in its frame slot's arena, each ready
for one bind (`GlBindEntry`); a uniform or storage slot without a usable binding gets a 64 KiB zeroed
buffer, as D3D12 binds a null view, after one line a binding type:
`rhi_gl: bind group: slot N (type T): <why> (reported once a type)` (`gl_resource.c`
(`gl_make_entry`)). Dynamic uniforms are `glBindBufferRange` at the base plus the bind-time offset;
`uniformAlign` is `GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT`, at least 16.

**Resources** (`port/rhi/gl/gl_resource.c`). Buffers are immutable storage: UPLOAD mapped for
writing and READBACK for reading, both persistent and coherent, once at creation (the stable
pointer of `rhi_map_buffer`); DEVICE buffers are written only by copies. Textures are immutable
storage in every RHI format (`gl_format`): D32F_S8 is `GL_DEPTH32F_STENCIL8` ("D32S8"), BC1, BC2 and
BC3 the S3TC formats and BC7 `GL_COMPRESSED_RGBA_BPTC_UNORM`, BGRA8 stored as RGBA8 and moved as
`GL_BGRA`; an `RHI_TEX_UINT_VIEW` texture gets its `GL_RGBA8UI` view (`glTextureView`) at creation.
A shader is a separable program of its stage (`glCreateShaderProgramv`), so a pipeline pairs two
programs in a program pipeline object without a link of its own; the GLSL is the table's deflated
text inflated (`rhi_gl_inflate_glsl`), or plain text starting `#version` with `textSize` 0 (the RHI
tests). A vertex program without its own `gl_PerVertex` block gets one (`gl_Position`,
`gl_PointSize`), which strict drivers want for separable programs. A failed compile logs
`rhi_gl: shader <name>: <the compiler's log>` (the first 8, then every 100th) and returns a null
handle. Destroys are deferred to the frame slot's recycle: OpenGL keeps an object alive for the
commands queued with it but may hand its name out again at once, and a bind group made earlier in
the frame holds names. `rhi_readback_texture` waits with `glFinish` and reads level 0 through a
scratch framebuffer with `glReadPixels` (depth as 32-bit floats), the rows from the top.

**Shader compiles and the start screen** are in [RHI_GL_COMPILES.md](RHI_GL_COMPILES.md): the
compile thread on a context of its own (`port/rhi/gl/gl_compile.c`), the limit that follows the
compile's progress (`gl_cpu_clock.c`), the modules compiled after the start
(`port/render/rd_later.c`), an abandoned compile's end, the tests' hold, the program cache that
keeps the linked programs between runs (`gl_binprog.c`, `gl_bincache.c`: program binaries in
`pipelines-<key>.glcache`, or `.glescache` on OpenGL ES), the lines, and the backend's own
"Preparing graphics for OpenGL" screen (`gl_start_screen.c`).

**Frames** (`gl_device.c`). Command lists execute while they are recorded; `rhi_submit` places the
slot's fence (`gl_frame_fence`: `glFenceSync`, then `glFlush`). `rhi_wait_frame` moves to the next
slot, waits for its fence (`glClientWaitSync`, counted into `fenceWaits` and `fenceWaitNs` when it
blocks; after 2 s it logs `rhi_gl: a frame's fence has not signalled after 2.0 s; still waiting`).
The wait is held to the hooks' `limitNs`, else `ICO_GPU_HANG_LIMIT`'s seconds where set, else none
(the tests), in 50 ms slices with the pump between them where the hooks are set (1 s slices
otherwise; `gl_sync_wait_limited`); past the limit the device counts as lost (`rhi_device_lost`,
the window's loss path, or an OpenGL switch going back when it happens during its start), no wait
is made again and `rhi_wait_idle`'s and `rhi_shutdown`'s `glFinish` are skipped: `rhi_gl: a frame's
fence has not signalled after N s (the limit N s, the GPU hang limit): the GPU or its driver
stopped; the device counts as lost from now on (replay R, frame F)`. Then it runs the slot's deletes, resets its bind group arena and reads its timestamps. A
`glFenceSync` that fails (`rhi_gl: glFenceSync failed (N so far): the frame slot waits with
glFinish`) leaves the slot without a fence; unless a later submit of the slot places one, its
recycle waits with `glFinish` (`GlFrame.needFinish`). GPU timestamps
are `glQueryCounter(GL_TIMESTAMP)` on a query object per index and slot, made at its first use,
read once the fence has passed (`rhi_gl: GPU timestamps: on (glQueryCounter, 256 per frame slot;
in the replays timed pass by pass each stamp's issue time is read ...)`). `rhi_wait_idle` is
`glFinish`.

**The busy clock** (`rhi_read_timestamps_busy`, `gl_device.c` `gl_collect_busy`). A list executes
while it is recorded, so when the walk is slower than the GPU the GPU idles between the commands
and the span between two stamps counts that wait. A `GL_TIME_ELAPSED` query would read the same span (ARB_timer_query: its timer starts and stops
when the earlier commands have completed). A stamp written with `RHI_TIMESTAMP_ISSUE_TIME` also
reads `glGetInteger64v(GL_TIMESTAMP)`, the GL time once the stamp and everything before it were
handed over (the extension's own latency example); the slot's clock starts at its first stamp
and each stretch from stamp a to stamp b adds `max(0, ts[b] - max(ts[a], issued[b]))`, the span
less the part before the stretch's last command arrived. That is a lower bound of the GPU's own
time: work it ran while the CPU was still handing the stretch over does not count, so on a GPU
that keeps up with a slow walk the busy time reads low. The get may hold the CPU until a threaded
driver has taken the commands before it, so the renderer asks for it only in the replays it
times pass by pass (one every 250 ms, `rd_perf.c`); a slot with a stamp without the flag has no
clock. The renderer keeps the timed replay's busy time beside its GPU time
(`RdPerfRecord.gpuBusyMs`) and each piece's (`RdPerfPass.gpuBusyUs`); the window's 10 s line
`window: GPU top passes:` gives each entry's `N ms (busy N)` and ends `...; GPU busy N ms, span N
ms a timed replay)`, the pieces' busy time and the span of the same pieces. Vulkan, Direct3D 12
and Direct3D 11 read no clock (their lines are unchanged). `rhi_gl_test`'s busy cell checks the
clock against the timestamps, `rd_perf_gl` each timed record and piece.

**Pipelines** (`port/rhi/gl/gl_pipeline.c`). A pipeline is a program pipeline object holding the
two separable programs (`glUseProgramStages`), a vertex array object holding the vertex layout
(`glVertexAttribFormat`, `glVertexAttribIFormat` for the integer formats, `glVertexAttribBinding`,
`glVertexBindingDivisor` for per-instance bindings: `ARB_vertex_attrib_binding`, core in 4.3; the
attribute's location is the RHI's, which is the GLSL's `layout(location = N)`), the strides per
binding, and the fixed-function state kept in the RHI's terms for the draws. OpenGL compiles
nothing at this point (the programs are linked; a driver may still specialise at the first draw),
so `rhi_create_pipelines` makes its batch on the calling thread (`threads` 1), calling the wait
function about every `RHI_PIPELINE_WAIT_MS`. Mesa's llvmpipe compiles a shader variant for each
program and state at its first draw and keeps it in Mesa's disk cache (`MESA_SHADER_CACHE_DIR`), so
on a cold cache the first replays that meet new variants log `rd: slow walk N ms ... the rest N ms`
(a first run on this machine logged 22 to 30 s replays; `rd_gsbase_test` whole takes about
20 s with an empty cache and 2 to 6 s warm on a shared 4-core machine, Vulkan about 2 s). The walk
times of llvmpipe's OpenGL also hold its vertex shading and binning, which run inside the draw
calls (on lavapipe the same work lands in the frame's fence wait): `rd_perf_gl`'s steady replay is
about 22 ms of walk and no wait, Vulkan's about 0.4 ms of walk and 47 ms of wait. The refusals and
their lines are the other backends':
`rhi_gl: pipeline <name>: invalid description`, `... destination read N not available` (the
attachment read always; the storage image without `fragmentInterlock` or with a colour target),
`... no vertex shader`, and `... dual-source blend factors without dual-source blending`; a GL
error at creation gives `rhi_gl: pipeline <name> not created: GL error 0x....` with the error in
`pipelineLastError`; a full pool `rhi_gl: pipeline pool full (4192); N refused so far` (the first 8,
then every 100th). A vertex shader input that no attribute feeds (OpenGL would read (0, 0, 0, 1))
is logged, not refused: `rhi_gl: pipeline <name>: the vertex shader reads location N, which no
vertex attribute feeds (N so far)` (the first 8, then every 100th). As on Vulkan, `RHI_DYN_DEPTH`
stays only with a depth target and `RHI_DYN_BLEND` only with one colour target. `rhi_destroy_pipeline`
defers the deletes of both objects.

**Command lists** (`port/rhi/gl/gl_cmd.c`). A list executes while it is recorded: every
`rhi_cmd_*` call makes its OpenGL calls at once, which the RHI's rule that lists are recorded and
submitted in order allows; `rhi_submit` places the slot's fence. What a list sets (pipeline, bind
groups with their offsets, vertex and index buffers, stencil reference, dynamic depth and blend) is
kept in its `GlCmdList` and given to OpenGL at the next draw: the program pipeline and the vertex
array object when they change, the vertex buffers into that VAO (`glBindVertexBuffer` with the
pipeline's stride; the element array buffer is the VAO's too, bound after it), the bind groups
whose id or offsets changed (`glBindBufferRange` for uniform and storage buffers, the dynamic
uniforms at their base plus the bind-time offset; `glActiveTexture` + `glBindTexture` +
`glBindSampler` at the texture's unit; `glBindImageTexture` for the storage image), and the
fixed-function state. A group is dirty at almost every draw (the frame's groups are made per draw
and the dynamic offsets move) while most of its entries bind what the draw before bound, so the
binding points below 64 are shadowed (`gl_bind_groups`: the buffer, offset and size per uniform
and storage point, the texture with its target and the sampler per unit, the image per image
unit) and an entry the point already holds is skipped: `RhiStats.entryBinds` counts the entries,
`entryBindsSkipped` those skipped (0 on the other backends), and the `GPU top passes` line of a
timed replay adds `; group entries N a timed replay, N already bound`. The shadow is forgotten
(`gl_forget_units`) at every `rhi_begin_commands` and every deferred delete of a buffer, texture
or sampler (OpenGL unbinds a deleted object and may hand its name out again); nothing else binds
those points (creates, copies, readbacks and the present use texture unit 0 and the non-indexed
buffer targets). The fixed-function state is shadowed (`GlRaster`): a draw calls only what differs from what
OpenGL holds (`glEnablei`/`glDisablei(GL_BLEND)`, `glBlendFuncSeparatei`,
`glBlendEquationSeparatei`, `glColorMaski` per draw buffer, the depth test, `glDepthMask`,
`glDepthFunc`, the stencil test, `glStencilFuncSeparate` with the list's reference,
`glStencilOpSeparate`, `glStencilMaskSeparate`); a new list starts from nothing known. A read-only
depth pass keeps both depth and stencil writes off with the depth-stencil still attached. Dynamic
depth and blend are plain OpenGL state (`dynamicDepth` and `dynamicBlend` true): the sets keep the
draw's values, and `dynamicSets` counts the commands the Vulkan backend would record for them
([Dynamic state](#dynamic-state)). Draws are `glDrawArrays` or `glDrawElementsBaseVertex` (the
instanced forms above one instance), the index offset in bytes from the list's index buffer; a draw
outside a pass, in a pass without a framebuffer, without a pipeline or (indexed) without an index
buffer is skipped with `rhi_gl: a draw skipped: <why> (N so far)`. A command on another list than
the last one sets that list's bindings, viewport, scissor and framebuffer again.

**Render passes.** A pass binds a framebuffer object from a cache keyed by the attachments' texture
names (a pass without attachments, the storage destination read's, by its size, made with
`GL_FRAMEBUFFER_DEFAULT_WIDTH` and `_HEIGHT`); colour attachments in `glDrawBuffers` order, a
D32F_S8 target at `GL_DEPTH_STENCIL_ATTACHMENT`. The cache holds 256 and drops the least recently
used when full (`rhi_gl: framebuffer cache full (256): the least recently used one deleted (N so
far)`); a texture's deferred delete drops the framebuffers holding its name first
(`gl_fbo_forget_texture`), so a name OpenGL hands out again never meets a stale framebuffer. An
incomplete one logs `rhi_gl: render pass: framebuffer incomplete (status 0x...; N colour,
depth|no depth, WxH); the pass draws nothing (N so far)`. `RHI_LOAD_CLEAR` is
`glClearBufferfv` (`glClearBufferuiv` with the integer per channel for integer targets,
`glClearBufferfi` for depth and stencil together) with the scissor test off and the write masks
opened first, since OpenGL's clears honour both (as D3D12's clear, which covers the whole attachment);
`RHI_LOAD_DONT_CARE` is `glInvalidateFramebuffer`; the store ops are not acted on (OpenGL keeps
both aspects, which `RHI_STORE_DONT_CARE` allows). A read-only depth target is not cleared
(`rhi_gl: render pass: a read-only depth target cannot be cleared; clear ignored`). The pass sets
the viewport and scissor to its area, clamped to the smallest attachment as on the other backends
(`rhi_gl: render pass WxH is larger than an attachment ...`, once). Its end opens the colour write masks
again, so the blits between passes (a resolve, the present) never meet a closed one. Viewports are
`glViewportIndexedf` and `glDepthRangef`, scissors `glScissor`, unflipped (clip control).

**Barriers and copies.** OpenGL orders rendering, clears, copies and texture fetches within its
context itself, so `rhi_cmd_barrier` has no layouts to change; a texture leaving or entering
`RHI_STATE_STORAGE` (image loads and stores) takes one `glMemoryBarrier(GL_ALL_BARRIER_BITS)` per
call (the narrower bits do not name `glCopyImageSubData`, which `rhi_cmd_copy_texture` uses), counted
in `barriers`. No
`glTextureBarrier`: the RHI never samples a texture its pass draws into. `rhi_cmd_local_read_barrier`
does nothing (`localRead` is false). Copies run outside passes on the scratch binding points:
`rhi_cmd_copy_buffer` is `glCopyBufferSubData` (an upload buffer as the destination is refused);
`rhi_cmd_copy_buffer_to_texture` binds the buffer as `GL_PIXEL_UNPACK_BUFFER` and calls
`glTexSubImage2D` with `GL_UNPACK_ROW_LENGTH` from the row pitch (row by row for a pitch that is no
whole number of texels), BC formats `glCompressedTexSubImage2D` by whole block rows;
`rhi_cmd_copy_texture` is `glCopyImageSubData` (depth and stencil together); the texture to buffer
copy (the VU vertex pre-pass's record, the fog's depth words, dumps) reads through the texture's
own framebuffer from the render passes' cache (its colour at attachment 0, or its depth alone), so
no copy attaches or detaches anything, and calls `glReadPixels` into the buffer bound as
`GL_PIXEL_PACK_BUFFER` with `GL_PACK_ROW_LENGTH` (the depth aspect as
`GL_DEPTH_COMPONENT`/`GL_FLOAT`, integer formats as integers). No `glMemoryBarrier` follows, also
into a buffer the shaders read: `glReadPixels` is not a shader write, OpenGL orders a command's
buffer writes before the later commands' reads, and the barrier is for the writes of shaders (the
`glMemoryBarrier` reference page); a source the shaders wrote as a storage image took its barrier
at its `RHI_STATE_STORAGE` transition. `rhi_cmd_resolve_color` is `glBlitFramebuffer` from the
source's cached framebuffer to the destination's, `GL_NEAREST`, the scissor test off. Both leave
framebuffer 0 bound; an incomplete framebuffer logs `rhi_gl: <entry point>: framebuffer
incomplete (...); nothing copied|nothing resolved (N so far)`. The scratch framebuffers remain for
`rhi_readback_texture` and the present's blit. A refused copy logs `rhi_gl: <entry
point>: <why> (N so far)` (the first 8, then every 100th).

**Swapchain** (`port/rhi/gl/gl_swapchain.c`). The backbuffer is an RGBA8 texture at the window's
pixel size (so `rhi_swapchain_format` is `RHI_FMT_RGBA8_UNORM`); `rhi_present` blits it upside down
into framebuffer 0 (stretched with linear filtering if the window's size has changed since) and
leaves framebuffer 0 bound for read and draw, read buffer `GL_BACK`, through the swap (a capture
hook such as OBS's game capture reads the bound read framebuffer's `GL_BACK` at the swap; the last
pass's framebuffer, whose texture is top-down, came out upside down; every pass begin and copy binds
its own framebuffer), then `SDL_GL_SwapWindow`, timed into `presentNs`, and follows the window's size afterwards as the other
backends do. The swap interval is the vsync (1, or 0): `rhi_present_mode_name` says `fifo` or
`immediate`. `rhi_present_shown` is false for a minimised or hidden window. `rhi_release_surface`
drops the backbuffer and keeps the context; `rhi_recreate_surface` makes the same context current on
the window again, so nothing made on it is lost. Creation logs
`rhi_gl: swapchain WxH: an RGBA8 texture blitted to the window, swap interval N`.

**Limits**: dual-source blending where `GL_MAX_DUAL_SOURCE_DRAW_BUFFERS` is at least 1;
`msaaCounts` the counts `glGetInternalformativ` gives for RGBA8, RGBA8UI and `GL_DEPTH32F_STENCIL8`
together, within `GL_MAX_SAMPLES`, `GL_MAX_INTEGER_SAMPLES` and the texture sample limits;
`fragmentInterlock` with `ARB_fragment_shader_interlock` and the image unit the translated
shaders name (`u`, within the 8 OpenGL 4.3 guarantees; the extension is absent on llvmpipe); `bcTextures` with S3TC and BPTC; `uintView`,
`dynamicDepth` and `dynamicBlend` true (plain OpenGL state); `maxDynamicUniforms` 4; texture-to-buffer
copies at a row pitch of 16 and an offset of 4, so the VU vertex pre-pass stays on
(`colorBytesPerPixel` 0); `vendorId` from the vendor and renderer text; `driverText` the renderer
and the version; `robustText` "off (OpenGL)". OpenGL 4.3 lets a driver keep 8 storage buffer
bindings and no vertex shader storage blocks; below the shaders' needs (storage buffer bindings up
to 21, texture bindings up to 20, three storage blocks in one VU vertex shader: the stream, the
record and the upload ring the pre-pass's batch builds read) `rhi_init` logs `rhi_gl: this
driver's limits are below the shaders' bindings: storage buffer bindings N (22 needed), vertex
shader storage blocks N (3 needed), texture units N (21 needed); the draws that use them will fail`.

| variable | effect |
| --- | --- |
| `ICO_GL_DEBUG` | 1 the debug output (a debug context, `KHR_debug`) whatever `debugLayers` says; 0 off |
| `ICO_GL_FAKE_NO_DUAL` | 1 reports no dual-source blending (also `rhi_gl_fake_no_dual`) |
| `ICO_GL_FAKE_NO_DST` | 1 reports no fragment interlock |
| `ICO_GL_FAKE_NO_MSAA` | 1 reports single sampling only |
| `ICO_GL_FAKE_NO_TIMESTAMPS` | 1 turns GPU timestamps off |
| `ICO_GL_FAKE_NO_HIDDEN_WINDOW` | 1: the compile threads make no hidden window (as Android's SDL makes one window): OpenGL ES takes the EGL context |
| `ICO_GL_FAKE_VENDOR_ID` | OpenGL ES: a hex vendor id in place of the driver's (`5143`: Qualcomm's tile-based rows on llvmpipe) |
| `ICO_GL_FAKE_INVALIDATE` | `clear`: a pass's DONT_CARE stores cleared to values no picture holds instead of invalidated |
| `ICO_GL_FAKE_STENCIL_VIEW` | `refused`: the stencil view asked in a colour format, which the driver refuses as a driver without views of a depth-stencil storage does (the start's probe and a texture's creation) |
| `ICO_GL_FAKE_DUAL_LOST` | OpenGL ES: the named fragment modules (comma-separated, `*` every one) write their first output as their second, so the blend reads the first output's colour as the second source, as the Adreno 640's driver drew the flat self-test's reference draw (`rd_blend_selftest_gles_dual_lost`) |
| `ICO_GL_FAKE_VERSION_STRICT` | OpenGL ES: 1 validates every pipeline at its first draw (the release candidates' pipeline check) and refuses every draw of a pipeline whose stages' `#version` lines differ with `GL_INVALID_OPERATION`, as the Adreno 640's driver does (`rd_vuprepass_gles_stores_strict`) |
| `ICO_GL_FAKE_STORE_DRAW_DROP` | OpenGL: 1 leaves every draw of a pipeline without rasterization (the VU record's store draws) out and raises `GL_INVALID_OPERATION` (a program pipeline name never made bound), for the store draw check and the stores' self-test failure (`rd_vuprepass_gles_stores_dropped`) |
| `ICO_GL_FAKE_NO_VERTEX_STORES` | OpenGL ES: 1 reports no vertex stores (`RhiLimits.vertexStores` false, `vertexStoresOff` naming the fake): the VU record drawn into render targets (`rd_vuprepass_gles_no_stores`) |
| `ICO_GL_FAKE_UPLOAD_TRIAL` | OpenGL ES: the texture uploads' measured form from this present on, over 8 uploads in place of 64 (`rd_gles_ab_upload`) |
| `ICO_GL_FAKE_INVALIDATE=clear-loads` | OpenGL ES and OpenGL: a pass's DONT_CARE loads cleared to values no picture holds instead of invalidated, as a tile-based GPU leaves the pixels no draw writes |
| `ICO_GL_FAKE_RECORD_STALE` | OpenGL ES: 1 leaves out one picture's copies in the record copy self-test's arm without a barrier, so it reads an older picture's values and the run takes the barrier (`rhi_gles_record_copy_stale`) |
| `ICO_GL_FAKE_STORAGE_STALE` | OpenGL ES: 1 leaves out the storage read self-test's third round of writes, so it reads the wrapped segment's older values (`rhi_gles_storage_read_stale`) |
| `ICO_GL_FAKE_TEX_BUSY` | OpenGL ES: 1 takes every texture used in the frames in flight as busy, so its uploads go into another storage (`rhi_gles_tex_busy`, [BACKENDS.md](BACKENDS.md)) |
| `ICO_GL_FAKE_DRAW_CLOCK` | OpenGL ES: 1 takes the draw clock on in any build, at every frame slot's turn (`rhi_gles_draw_clock`, [BACKENDS.md](BACKENDS.md)) |
| `ICO_RHI_GL_DRAW_CLOCK` | OpenGL ES: 0 turns the release candidates' draw clock off; `flush` takes it on and calls `glFlush` after each sampled draw (`rhi_gles_draw_clock_passes`, [BACKENDS.md](BACKENDS.md)) |
| `ICO_RHI_GL_STENCIL_MODE` | OpenGL ES: 0 keeps the stencil read off where there is no texture view (the seven draws of the shadow count), in place of the texture's own stencil mode (`rhi_gles_stencil_view_refused_mode_off`, [BACKENDS.md](BACKENDS.md)) |
| `ICO_GL_FAKE_BUSY_WAIT_MS` | OpenGL ES: each upload kept in place into a busy texture waits this many ms, the device's wait (`rhi_gles_tex_busy_off`) |
| `ICO_RHI_GL_TEX_RENAME` | OpenGL ES: 0 keeps every upload into a busy texture in place (a release candidate's A/B of `gl_tex_rename`) |
| `ICO_GL_FAKE_CALLS_MS` | OpenGL ES: the period of the GL calls' line in ms in place of 10 s, 0 a line at every picture (`rhi_gles_gl_calls`) |
| `ICO_GL_START_SCREEN` | 0: no start screen while the start-up shaders compile, the window black as before ([The start screen](#opengl)) |
| `ICO_GL_COMPILE_THREAD` | 0 makes no compile thread with the window's hooks set: the parallel-compile poll where offered, else the compile blocks ([Shader compiles](#opengl)) |
| `ICO_GL_EXPECT_CONTEXT` | tests: `4.2` ends the process with exit code 3 unless the context made is OpenGL 4.2 after the 4.3 request was refused (`4.3`: 4.3 at the first request) ([BACKENDS.md](BACKENDS.md#opengl-42)) |

The debug output counts the driver's errors and undefined-behaviour messages
(`rhi_gl_debug_error_count`) and prints `rhi_gl: debug: <type> #N (id 0x...): <message>` for the
first 8 and every 100th; the other messages of low severity or above likewise, without the count;
notifications are off; `rhi_shutdown` logs `rhi_gl: debug output: N errors, M other messages`.
Labels are debug groups, only with the debug output.

**Not implemented on OpenGL**: mailbox presents, exclusive fullscreen control, the display's timing
of presents and frame statistics (OpenGL has none of them); device loss (no robust
context is asked for, so `rhi_device_lost` stays false); the memory gauges; the input-attachment
shaders (GLSL cannot express them: `localRead` and `rasterOrderAttachment` are false).

**Test extras** (`port/rhi/gl/rhi_gl.h`): `rhi_gl_fake_no_dual`, the debug output's error count and
whether it was on, and the program cache's counts of the last device (`rhi_gl_bincache_counts`:
the entries its file gave, the programs loaded from them, compiled, refused by the driver and not
kept, the file's writes and bytes).

## Device loss

When the driver gives up on the device (Vulkan `VK_ERROR_DEVICE_LOST`; D3D12 a removed, reset or hung
device) the backend prints one report, at the first failing call, and the window prints the
renderer's [pass ring](RENDER.md#the-pass-ring) after it, before the message box
([PLATFORM.md](PLATFORM.md#diagnostics)). `rhi_wait_idle` is such a call too: Vulkan checks
`vkDeviceWaitIdle`'s result and D3D12 the device's removed reason after the wait, so the
[loss bisect](RENDER.md#the-loss-bisect), which waits there after each replay, sees the loss
(`port/rhi/vk/vk_cmd.c`, `port/rhi/d3d12/d3d12_cmd.c` (`rhi_wait_idle`)). The report's parts:

- **The last submissions.** Each backend keeps its last 8 submissions with the timeline (fence) value
  each signals, the replay and frame numbers `rhi_set_submit_tag` set before it, and on Vulkan its
  command lists and whether it signalled a present; the report marks each finished or not against
  the value the GPU reached, or "state unknown" when that value cannot be read (a failed Vulkan
  counter read; a removed D3D12 device's fence, which reads `UINT64_MAX`); the Vulkan header line
  names the submission sync (`sync timeline` or `sync fences`). `rhi_gpu_progress` hands the same history
  to the renderer (issue 179): `lostReplay`/`lostFrame` the tag of the submission whose wait failed and
  `openReplay`/`openFrame` the tag of the first of the newest seven above the finished count (the
  eighth slot is the one a submit in progress overwrites, never read; the seven read again when the
  count moved during the read), which the loss dump takes to name the lost frame ([The loss dump](RENDER.md#the-loss-dump)); a `vkQueueSubmit`
  that fails has no number yet, so neither names it (Vulkan only; the other backends track nothing).
  A Vulkan wait that fails first logs
  how long it waited, the submission it waited for, the last one submitted, the sync and the one the
  GPU reached; once the device is lost no wait is
  made again (`port/rhi/vk/vk_cmd.c` (`vkr_wait_value`, `vkr_note_submit`); `port/rhi/vk/vk_device.c`
  (`vkr_lost_report`, `vkr_report_submits`); `port/rhi/d3d12/d3d12_device.c` (`dx_lost_report`)).
- **The driver's fault report** (Vulkan). `VK_EXT_device_fault` is enabled whenever the driver offers
  it; `vkGetDeviceFaultInfoEXT` gives a description, the faulting addresses (each with its kind:
  invalid read, write or execute, instruction pointer; and its precision) and the vendor's entries.
  Each address is matched to a resource through the allocation table: every `VkDeviceMemory` alive
  with the buffer or image bound to it, its size and debug name, kept by `vkr_allocate` and
  `vkr_free_memory`, and with `gpu_checkpoints` the object's GPU address range from
  `VK_EXT_device_address_binding_report` (a debug-utils messenger of its own, no validation layer;
  a report naming the buffer or image, or the memory itself for a driver that reports at
  allocation, which comes before the table has the entry and is kept until `vkr_alloc_note` adds
  it);
  the report names the resource holding the address, or the nearest below it
  (`port/rhi/vk/vk_resource.c` (`vkr_alloc_note`, `vkr_alloc_bound`, `vkr_alloc_nearest`);
  `port/rhi/vk/vk_device.c` (`vkr_report_fault`, `vkr_bind_callback`)).
- **The crash report's pass** (Vulkan). A crash is not a device loss: the driver can fault inside a
  command's recording (issue 123's Intel HD 530 report: an access violation in `igvk64.dll` inside
  `vkCmdBeginRendering`, the stack naming nothing). `vkr_pass_begin` stores the pass it is about to
  begin (`port/rhi/rhi_pass_crumb.h`: its number on this device, the last marker
  `rhi_cmd_checkpoint` was given, kept with the checkpoints off too, which is the renderer's pass
  ring sequence number; each colour target's format and size, the depth's format and layout, stencil
  and read-only, a target without a view, the area and the framebuffer, the path), marks it begun
  after the call and ended at `vkr_pass_end`; on the `VkRenderPass` path its phase is first
  `making its VkRenderPass or framebuffer (a crash here is in vkCreateRenderPass or
  vkCreateFramebuffer, before the begin)`, then inside the begin, and `not begun: no VkRenderPass
  or framebuffer could be made (its draws skipped)` when they could not be made; the crash block prints it (`ico_pc: the last render
  pass begun: #N (the renderer's pass ring M), dynamic rendering (vkCmdBeginRendering), 1 colour
  (format 37 1024x896), no depth, area 0,0 1024x896, framebuffer 1024x896; inside the driver's begin
  call (a crash here is in the begin)`) and the renderer's last 16 pass ring entries after it
  (`port/platform/diag_host.c` (`report_gpu_passes`); [RENDER.md](RENDER.md#the-pass-ring)).
- **Checkpoints** (`gpu_checkpoints`). `rhi_cmd_checkpoint(cl, marker)` records
  `vkCmdSetCheckpointNV` where `VK_NV_device_diagnostic_checkpoints` is offered; the renderer gives
  every render pass, copy, snapshot, exact blend, upload batch and present a marker, the pass ring's
  sequence number. On the loss `vkGetQueueCheckpointDataNV` gives the last marker the GPU started
  (top of pipe) and finished (bottom of pipe): "pass #N" in the ring printed next. On D3D12 the same
  switch turns DRED on before the device is made (auto-breadcrumbs, breadcrumb contexts, page faults,
  through `ID3D12DeviceRemovedExtendedDataSettings1`, else the first settings interface), the marker
  is a `SetMarker` string ("pass #N") DRED keeps as a breadcrumb context, objects are named for its
  page-fault report, and the report prints every command list not finished (its operations from the
  one it stopped at, and the last marker before it) and the faulting address with the allocations
  alive or lately freed there (`port/rhi/vk/vk_cmd.c` (`rhi_cmd_checkpoint`);
  `port/rhi/vk/vk_device.c` (`vkr_report_checkpoints`); `port/rhi/d3d12/d3d12_device.c`
  (`dx_dred_enable`, `dx_report_breadcrumbs`); `port/rhi/d3d12/d3d12_cmd.c` (`rhi_cmd_checkpoint`)).

**A device that hangs without a loss.** A driver may also never return from a wait and never
report the device lost. `rhi_gpu_progress` gives another thread the GPU's progress as the
submitting thread last saw it, without a call into the driver: the newest submission's number
(the counter's, on either sync path), when it was made and its `rhi_set_submit_tag` replay and frame, the newest value seen
finished (a wait that returned, a counter read before one, `rhi_wait_idle`), and the value a wait
in progress blocks on with how long it has blocked, and with a wait in progress above the newest
seen finished, how long ago a finish was last seen (`headKnown`, `headNs`: the time
`vkr_progress_finished` last raised the value, stamped after the raise so a reader between the two
sees a head time too long, never too short; unknown before the first finish and on the other
backends), which the renderer's loss keep counts instead of a wait queued behind the picture
before ([RENDER.md](RENDER.md#the-loss-dump)). The submitting thread stores them with
`__atomic` stores in `vkr_note_submit`, `vkr_wait_value` and `rhi_wait_idle`; a wait in progress
for a value above the newest seen finished is work the GPU has not finished. The watchdog reads it
to tell a GPU hang from a freeze ([PLATFORM.md](PLATFORM.md#diagnostics)). Three other
`vkDeviceWaitIdle` calls are not marked as waits, so a hang inside one stays a freeze: the surface's
release and the swapchain's resize (`port/rhi/vk/vk_swapchain.c` (`rhi_release_surface`,
`rhi_resize_swapchain`)) and a full deferred-destroy list (`port/rhi/vk/vk_resource.c`
(`vkr_defer_sized`)). D3D12 does not track it
(`rhi_gpu_progress` returns false): its driver reports a hung device as `DXGI_ERROR_DEVICE_HUNG`, a
loss (`port/rhi/rhi.h` (`RhiGpuProgress`); `port/rhi/vk/vk_cmd.c` (`vkr_progress_wait`,
`vkr_progress_finished`); `port/rhi/vk/vk_device.c` (`rhi_gpu_progress`);
`port/rhi/d3d12/d3d12_cmd.c` (`rhi_gpu_progress`)).

The checkpoints cost one GPU write per pass (about 430 a replay) and the binding report a callback
per resource, so they stay off unless asked for; the fault report costs nothing until a loss.
**Robust access** (`gpu_robust`, Vulkan): `robustBufferAccess`, plus `robustBufferAccess2` and
`robustImageAccess2` where `VK_EXT_robustness2` offers them, so an access out of a buffer's or
image's range reads zero and writes nothing instead of reaching other memory; an A/B switch for a
loss that an out-of-range access could explain. It is off by default on every platform: a Mali GPU
reads storage buffers through plain pointers, so an out-of-range read there loses the device
instead of reading zero (issue 95), but the VU path's reads that went out of range are gone since
its index values are dense (marks in the stream), and the bounds checks cost every
StructuredBuffer read of that path. `gpu_robust = true` turns it on with `nullDescriptor`; the
device-loss order's `robust` step (`port/platform/startup_retry.h`) exports `ICO_GPU_ROBUST=1` for
its run, which only a platform that can start the game again reaches, and only a run whose caller
sets `StartupRetryRun.robustOffDefault`. One start-up line says what is on:
`rhi_vk: loss diagnostics: fault report on|not offered; checkpoints ...; resource addresses ...;
robust access ...; hang limit ...` (`off (the default; gpu_robust = true turns it on)`, `off (gpu_robust)`, or `on,
buffers (robustness2) and images (robustness2) (gpu_robust)`, `(the restart after the graphics card
stopped responding)` at the robust step; the hang limit `15 s`, `off (watchdog = 0)`, or `not set
(the watchdog's own limits)` in a tool: the GPU hang limit the host exports as
`ICO_GPU_HANG_LIMIT`, [PLATFORM.md](PLATFORM.md)) (`port/rhi/vk/vk_device.c` (`vkr_create_device`)). Both switches come from the
environment (`ICO_GPU_CHECKPOINTS`, `ICO_GPU_ROBUST`) or ico-pc.ini's `[dev]` keys
([CONFIG.md](CONFIG.md#dev)).

## MoltenVK

Apple builds link MoltenVK's static XCFramework instead of loading a Vulkan driver (iOS apps cannot
load one): `cmake/IcoMoltenVK.cmake` picks the `ios-arm64` or `macos-arm64_x86_64` slice under
`tools/toolchain/deps/moltenvk/<platform>/MoltenVK`, links Metal, Foundation, QuartzCore,
CoreGraphics, IOSurface and UIKit or AppKit and IOKit, and exports `vkGetInstanceProcAddr` so SDL
finds it with `dlsym`; the iOS package has the device slice only (`cmake/IcoMoltenVK.cmake`).
`tools/fetch_moltenvk.sh [ios|macos]` (on macOS with Xcode) fetches MoltenVK v1.4.2 against a pinned
SHA-256, the licences of the libraries compiled into it, and builds a static SDL3 for the target
(iOS 15.0, macOS 12.0 minimum), then runs `tools/fetch_deps.sh --game-only`
(`tools/fetch_moltenvk.sh`). `rhi_init` rejects a different Vulkan loader on these builds
(`port/rhi/rhi.h` (`rhi_set_vulkan_loader`)).

`RhiLimits.moltenvk` is true on MoltenVK (`rhi_driver_is_moltenvk`: `VK_DRIVER_ID_MOLTENVK`, or
vendor 0x106B with the id unknown under `ICO_RHI_MOLTENVK`) and is logged as `; MoltenVK` on the
`rhi_vk:` device line. The renderer's device profile reads it for the Apple / MoltenVK class
([RENDER.md](RENDER.md#the-device-profile)); the blend is the fixed-function one there as
everywhere ([RENDER.md](RENDER.md#destination-reads-and-blend-paths)).

`RhiLimits.colorBytesPerPixel` under MoltenVK is the Metal family's "Maximum implicit image block
size, per pixel, per sample, when using multiple color render targets" (Metal Feature Set Tables)
for the Apple GPU the device name gives (`rhi_metal_color_bytes`: `Apple A9 GPU` and `Apple A10 GPU`
32 bytes, A11 to A13 64, A14 and later and the M-series 128; an Intel or AMD GPU of a Mac 0, no
bound), so the renderer leaves the VU vertex pre-pass (48 bytes a pixel) off on an A9 or A10
([RENDER.md](PIPELINES.md#the-vertex-and-triangle-pre-passes); `port/rhi/rhi_driver_version.c`;
`port/rhi/vk/vk_device.c` (`vkr_fill_limits`)).

## Tests

| test | checks |
| --- | --- |
| `rhi_test_common.c`, `rhi_test_common.h` | headless rendering on any backend, texel by texel: a 64x32 target in eight cells (dual-source blending, stencil wrap, reversed depth, colour mask, a copied texture drawn indexed), the fill rule (`fillRuleCell`: two quads with every edge through pixel centres, the top and left edges' pixels taken and the bottom and right ones left, the shared edge's row once), an RGBA8 UINT target, R8 copies and same-state ordering, a device-local buffer, depth readback, three frames; seven of the cells' pipelines come from one `rhi_create_pipelines` call with an uncreatable description among them (only that one fails, the ids are distinct, the finished count never goes back); the dynamic state cell (`dynamicCell`: sixteen cells of the renderer's depth tests, Z writes, blends and masks drawn with every state static, from one `rhi_create_pipelines` batch with `maxThreads` 1 on one thread, then with the device's dynamic groups set after each bind: texel-equal, three commands a group after each static bind, none for a repeat; skipped but for the static pass without dynamic state; then `dualLeftoverCell`, an opaque draw after a SRC1 lerp on one dynamic-blend pipeline: 2 commands, `blendEqOffSets` and `dualLeftovers` +1, the colour exact on an even and an odd column; skipped without dual-source blending or dynamic blend; the repeats' sets counted in `stateSetsSkipped`, every command of their groups); the bind cache cell (`bindCacheCell`, [The bind cache](#the-bind-cache)): one list recorded with every bind once, then with each bind and state set given three times in a row: the same exact pictures, the same `pipelineBinds` and `bindGroupBinds`, and exactly 6 pipeline, 8 bind group and 16 state skips more; in both, the group bound again at another dynamic offset draws that offset's value, a second pass binding the first pass's texture group draws the texture, and a pipeline destroyed in the list with a new one made in its pool slot (a new id) draws with the new one's write mask; with the bind cache off (`ICO_RHI_BIND_CACHE=0`: `rhi_vk_nobindcache`, `rhi_gl_nobindcache`) no skip counted, the repeats' pipeline binds recorded, the same pictures, and the dynamic state cells' repeats sent again |
| `rhi_vk_test.c` | the common cells on Vulkan, a hazard-tracking cell, the render-area check (a pass wider than its colour target, one taller than its depth: each clamped and counted, no validation error; a fitting pass untouched), and the pipeline cache file (written while up by `rhi_pipeline_cache_save` and at shutdown, read back, another device's or garbage ignored; the drop of other builds' cache files in a temporary folder: the current file, its `.tmp` and unrelated names stay), and the pipeline pool filled (`poolCell`, [The pipeline pool](#the-pipeline-pool); not under the fake switches); ctest `rhi_vk`, and `rhi_vk_nodual`, `rhi_vk_d24s8`, `rhi_vk_mali` under the fake switches, `rhi_vk_nobindcache` with the bind cache off ([The bind cache](#the-bind-cache)) |
| `rhi_vk_subpass.c` | a pass's own colour read in it with a depth target bound, DATE's setup's shape ([Local read](#local-read)): a draw, the COLOR barrier, a draw through `ps_subpass` reading what it covers, the BACK barrier, a draw; a colour-only readable pass's barrier (skipped and counted on the subpass read); a target made without the input usage drawn with the same pipeline; every texel exact, 0 validation errors with the shader access analysis; through dynamic rendering's local read or the subpass read, whichever the device has; also inside `rhi_vk`'s run; ctests `rhi_vk_subpass`, `_vk11`, `_vk10`, `_mali_vk11`, `_legacy` (the Intel row's path: not run), `_legacy_on` |
| `rhi_vk_drvtime.c` | the driver's recording time ([The driver's recording time](#the-drivers-recording-time)): 25 pictures of one list (a pass, three empty sets, ten draws through two pipelines in turn); the first and every eighth timed, the calls by kind as the backend's own counts of the picture (draws, pipeline binds, two pass calls a pass, set calls at most the set binds), the list's end on the timing thread counted and on another thread not, the tests' mutation (`vkr_test_drv_drop`: the draws made, not counted) caught by the same check, the target drawn; 0 validation errors; also inside `rhi_vk`'s run; ctests `rhi_vk_driver_time`, `_mali_vk11` |
| `rhi_vk_scope.c` | the buffer barriers' scopes ([Buffer barriers' scopes](#buffer-barriers-scopes)): seven lists under synchronisation validation with the shader access analysis, counted by `RhiStats.fragmentHolds`: a picture's mesh upload, VU record (compute and stores) and pass after the picture before's hold no fragment work (0), a texture upload over a sampled texture 1, the bracket's held-back end joined to a transition out of `SHADER_READ` 1 (0 on the global path), and after a fragment shader that declares a storage buffer the copy and the bracket wait for fragment work (2) and a copy over a buffer that shader read is clean; the record read back word for word; also inside `rhi_vk`'s run; ctests `rhi_vk_scopes`, `_vk11`, `_global`, `_novs` |
| `rhi_vk_spirv_scan_test.c` | `vk_spirv_scan.c` over the tests' modules, a fragment shader that reads a storage buffer (`rhi_vk_ps_storage.h`, with its vertex shader) and hand-built and unreadable modules, and `vkr_spirv_opaque`'s stores of an image or sampler over the tests' modules and hand-built ones; ctest `rhi_vk_spirv_scan` (the game's own modules: `shaders_opaque_store`, [SHADERS.md](SHADERS.md#tests)) |
| `rhi_cache_seal_test.c` | `rhi_cache_seal.c` ([The pipeline cache's seal](#the-pipeline-caches-seal)): FNV-1a's published vectors, a sealed blob read back whole, and each failing file refused with its own reason and no size (no seal, shorter than a seal, a byte cut, a byte added, a byte of the data or of the seal's hash changed); ctest `rhi_cache_seal` |
| `rhi_native_test.c`, `rhi_test_native.c` | `rhi_native.h`: `rhi_test_native.c` runs inside the common cells on every backend (Vulkan and D3D12 hand out a device, a queue and, with a device-level loader or the command list, the handles; Direct3D 11 and OpenGL answer "not offered" with zeroed outputs, a reason for the capability query, and refuse a null and a real texture and list); `rhi_native_test.c` on Vulkan (lavapipe): the device handles, a vkCmdPipelineBarrier recorded through the `getDeviceProcAddr` handed out, RGBA16F and RGBA8 textures granted storage with their image, format, extent and layouts (a texture without the flag reports none, D32F with it is accepted), the storage barriers passing the layer's synchronisation checks, the external begin refused inside a pass and twice, and a two-pass picture byte-identical without the pair, around an empty stretch and around a native barrier (the second pass drawing with no pipeline or vertex buffer call after the pair), the pair counting two barriers; ctest `rhi_native` (exit 77 without a device; a validation message fails it) |
| `rhi_vk_swapchain_test.c` | the window path on SDL's offscreen driver: frames, readback order, surface release and recreation, suboptimal and lost presents, resizes, the surface poll, submits per frame, the present-wait stand-in and a hanging wait; the display's times read back by the stand-in (`vkr_test_fake_glass`: ids one apart, 8 times of 12 presents, a refresh of 8333333 ns) and by the driver where it offers `VK_GOOGLE_display_timing` (ids one apart, times oldest first with presented ids and a desired time of 0, no validation error); ctest `rhi_vk_swapchain` |
| `rhi_vk_present_mode_test.c` | `vkr_choose_present_mode` over the mode sets drivers offer, and `vkr_present_wait_wanted`; ctest `rhi_vk_present_mode` |
| `rhi_vk_enum_test.c` | every `rhi.h` enumeration has a Vulkan mapping; the layer classifiers and `rhi_layer_switched_on`; ctest `rhi_vk_enum` |
| `rhi_driver_version_test.c` | the driver version text of each vendor's encoding; ctest `rhi_driver_version` |
| `rhi_adapter_match_test.c` | the `[video] adapter` name match and the device-list text; ctest `rhi_adapter_match` |
| `rhi_d3d12_plan_test.c` | `d3d12_plan.c` on every host (the storage grant by format and sample count, the states a dispatch is told, the barrier plan around an external dispatch, the capability answer for each missing part, what the external end puts back); with the shader table, every vertex shader's DXIL inputs against its SPIR-V locations and every DXIL blob signed; ctest `rhi_d3d12_plan` |
| `rhi_d3d11_shader_plan_test.c` | `d3d11_shader.c`'s portable part on every host: the macros text, the include lookup, the flat-register rule over the game's sources and `rhi_test_hlsl.h` (checked against `rhi_test.hlsl`), the cache key over every table entry, the cache file's round trip and the corrupt files it refuses, the failure log's limit; ctest `rhi_d3d11_shader_plan` |
| `rhi_gl_test.c` | the common cells on OpenGL with the driver's debug output failing the run, the copies the cells do not make (a colour region into a vertex-read device buffer and on into a readback buffer, a D32F_S8 depth as floats, RGBA32_UINT words, each at a wider row pitch; a target made after one whose framebuffer was dropped), and six swapchain frames on SDL's offscreen driver with a resize; ctest `rhi_gl`, and `rhi_gl_nodual` under `ICO_GL_FAKE_NO_DUAL=1`, both on llvmpipe (`LIBGL_ALWAYS_SOFTWARE=1`, `SDL_VIDEO_DRIVER=offscreen`), skipped without a context |
| `rhi_d3d12_test.c` | Windows, double-clickable: the cells on WARP, on the hardware adapter, the swapchain on a hidden window, then Vulkan for comparison; writes `rhi_d3d12_test.log` and shows a message box (`--console` for ctest); ctest `rhi_d3d12` |
| `rhi_d3d11_test.c` | Windows, double-clickable, as `rhi_d3d12_test.c` on Direct3D 11 (the cells' shaders compiled at run time from `rhi_test_hlsl.h` through a one-source table; the destination-read cell skipped by the limits; section 1f the compute copy into a storage buffer: every element of three copies where it belongs and 0xEE elsewhere, a pixel shader reading the buffer before and after a copy in one list, three refusals that write nothing, the copies counted); writes `rhi_d3d11_test.log`; ctest `rhi_d3d11` on a native Windows build only; CI's `windows` job runs it with `--console` (WARP; the hardware and Vulkan sections skip on the runner) |
| `compare_backends.cmd`, `compare_png.ps1` | Windows: every dump in `dumps\` rendered by `rd_replay_tool` on both backends, DISPLAY and the presented picture, each pair compared texel by texel and passing within 1 LSB (DISPLAY is expected identical) |
| `shaders/rhi_test.hlsl`, `gen_shaders.sh` | the tests' shaders, committed as `rhi_test_spv.h` and `rhi_test_dxil.h` so the tests build without DXC, and as `rhi_test_hlsl.h` (the text as a C string, its registers flat under `ICO_D3D11`) for a run-time compile |

The Vulkan tests exit 77 (skipped) without a device; under the fetched validation layer `rhi_vk`
fails on any validation error (`port/rhi/CMakeLists.txt`; `port/rhi/test/*`, header comments).

### The tests' command fold

Under `ICO_RHI_FOLD=1` (read once at the first `rhi_init`; a test word, nothing in the settings)
the forwarders of `rhi_backend.c` fold every recorded command into a 64-bit FNV-1a with its
arguments by value: a handle by its id, a description field by field (so no padding byte is
read), a float by its bits. A pipeline is folded only by whether it exists, since the pipelines
are made by worker threads in no fixed order and their ids differ from run to run; the renderer
folds what names it (`rd__set_pipeline`: its key, through `rhi_fold_words`). Each list's end folds
the bytes of every upload buffer the frame said it wrote (`rhi_buffer_note_written`: the
renderer's ring, which holds the uniform blocks, the VU blocks, the streams and the lists) up to
the highest byte said; an upload buffer made under the word starts zeroed, so its unwritten bytes
fold alike in every run. `rd_replay_tool --stats` prints `stats: command fold H over N calls,
bytes fold B over M bytes`: two runs of a frame that record the same commands over the same bytes
print the same line (`rd_cmd_skip_ab`). Under the word the replay tool times every replay pass by
pass (`ICO_RD_PERF_PASSES=1`, said in a `note:` line): otherwise a replay is timed once 250 ms of
the clock have passed since the last timed one, and its pass stamps would land in whichever
picture the clock picked, a fold that follows the clock. With the word unset each forwarder reads one bool and
nothing is folded; nothing changes what is recorded either way. Single-threaded use only (the
replay tool): the fold has no lock.
`ctest --test-dir <build> -R '^rhi_'` runs them;
[TESTING_PROGRAMS_RHI.md](TESTING_PROGRAMS_RHI.md) lists every test of the tree.
