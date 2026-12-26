# The four backends as the renderer sees them

The renderer (rd) draws through one RHI and branches on the backend only where a backend's
limits or its copies differ. This document lists those places for Vulkan, Direct3D 12, OpenGL and
Direct3D 11: what each backend reports in `RhiLimits`, the policy the renderer takes from it,
the device profile's rows for the OpenGL and Direct3D 11 classes, the window each backend needs,
the order the window tries them in, and what has not been run. How each backend works inside is
[RHI.md](RHI.md) ([Vulkan](RHI.md#vulkan), [Direct3D 12](RHI.md#direct3d-12),
[OpenGL](RHI.md#opengl), [Direct3D 11](RHI.md#direct3d-11)); the device profile of every class is
[RENDER.md](RENDER.md#the-device-profile). The hardware rows behind the Vulkan classes and every
other choice keyed on the GPU, its driver or the OS are listed in [DEVICE_TABLE.md](DEVICE_TABLE.md);
every backend prints the rows it matches after its device line. No row is keyed on OpenGL, Direct3D
11 or Direct3D 12: they match only the platform's rows a vendor id of 0 or a Mesa driver gives
(`vendor-unknown`, `mesa-drivers`).

## Where the renderer branches on the backend

`rhi_backend()` (`RhiBackendKind`, `port/rhi/rhi.h`) is read in these places outside `port/rhi`;
everything else follows `RhiLimits`. The OpenGL column holds for [OpenGL ES](#opengl-es) too
wherever the behaviour is the OpenGL library's (`rhi_backend_is_gl`); the shader column is the
profile's own (`rd__shader_in_column`, `port/render/rd_shader_plan.c`), as the OpenGL ES column
of the first rows says.

| place | Vulkan | Direct3D 12 | OpenGL | OpenGL ES | Direct3D 11 |
| --- | --- | --- | --- | --- | --- |
| `rd__make_shader` (`port/render/rd_gpu_init.c`) | the SPIR-V | the DXIL | the GLSL text (deflated; an entry without one is missing: `shader X has no GLSL build`) | the ESSL text (`glsl_es`; an entry without one is missing: `shader X has no OpenGL ES build`) | the embedded HLSL, compiled by the backend |
| optional modules (`optionalBuilt`, `rd_gpu_init.c`) and the start's count (`rd__shader_plan`) | every one the table has | every one the table has | only those with GLSL | only those with ESSL (the same set as OpenGL's, and the five local-read builds where the device has the local read: `rd_gles_plan`) | every one the table has |
| the main VU shader's flat outputs (`rd__vu_flat0_init`, `port/render/rd_vu_flat0.c`) | the provoking-corner build | the provoking-corner build | the provoking-corner build | the every-corner twins (the last vertex provokes) | the provoking-corner build |
| `classOf` (`port/render/rd_profile.c`) | by vendor, tiler and MoltenVK | `PC_D3D12` | `PC_OPENGL` | as OpenGL | `PC_D3D11` |
| `rd__blend_exact_name` (`port/render/rd_dst_read.c`) | `exact (interlock)` | `exact (rov)` | `exact (interlock)` | never (no interlock, no ROV) | `exact (rov)` |
| fog buffer path, probe and edge probe depth (`depthRegionCopies`, `port/render/rd_fog_path.c`) | yes | no (a depth only whole) | yes (`glReadPixels` of the depth aspect) | yes (the depth read by `GL_NV_read_depth` or by a draw, `gl_es_read.c`) | no (a texture only into a readback buffer) |
| fog local path (`rd__fog_local_offered`) | where local read is offered | no | no | where the local read is offered (the framebuffer fetch) | no |
| late passes' default (`rd_late_pass.c`) | the tile-based class: the crack fill's hold, the deferred paste and list 11's join; else list 11's join where it applies | list 11's join where it applies | as Direct3D 12 | the tile-based class with the local read: as Vulkan's tile-based class; else as Direct3D 12 | as Direct3D 12 |
| pipeline failure text (`failReason`, `port/render/rd_pipeline.c`) | `VkResult <n> (<name>)` | `HRESULT 0x<8 digits>` | `GL error 0x<4 digits>` | as OpenGL | `HRESULT 0x<8 digits>` |
| VU pre-pass off line (`rd__vu_prepass_init`, `port/render/rd_replay_vu.c`) | the Apple A9/A10 rule (a tile-based GPU takes the pre-pass like any device) | on | on | on (the record stored by the vertex shaders where the vertex stage takes 3 storage blocks, `gl_es_vertex_stores`; else drawn into render targets) | on: the record copied by the backend's compute shader (`d3d11_cmd.c`, [RHI.md](RHI.md#direct3d-11)); off only by its start-up self-test (`off (self-test: ...)`, then `rd: VU pre-pass: self-test failed on Direct3D 11; its last draw: ...`) |
| window flags (`window_flags`, `port/platform/window_host.c`) | `SDL_WINDOW_VULKAN` | none (the HWND) | `SDL_WINDOW_OPENGL` after `window_gl_attributes` | as OpenGL | none (the HWND) |
| robust access in the summary and the profile line | `RhiLimits.robustText` (`off (the default; ...)`) | `D3D12's own` | `off (OpenGL)` (`robustText`) | `off (OpenGL ES)` (`robustText`) | `D3D11's own` |
| occlusion queries (`rhi_occlusion_supported`; `rd_replay_tool --occlusion`, [CULLING.md](CULLING.md#culling)) | a pool a frame slot, made at the first begin or `rhi_occlusion_prepare` (its range reset a frame), precise where offered | no (an occlusion query heap would be the form) | no (`GL_SAMPLES_PASSED`) | as OpenGL | no (`D3D11_QUERY_OCCLUSION`); the tool exits 77 |

The swapchain format is read from `rhi_swapchain_format` wherever it matters (`rd_present.c`,
`rd_video.c`): Direct3D 12 and Direct3D 11 report BGRA8, OpenGL RGBA8, Vulkan the surface's
format it picked (`vk_swapchain.c`). The start-up set already warms the
output keys for both formats (`rd__enumerate_reachable`, `port/render/rd_pipeline.c`), so nothing
in the renderer assumes BGRA.

## Limits and the policies they decide

| `RhiLimits` field | Vulkan | Direct3D 12 | OpenGL | Direct3D 11 | the renderer's policy |
| --- | --- | --- | --- | --- | --- |
| `tiler` | by vendor | false | false | false | the tile-based profile rows; MSAA up to 4 samples |
| `localRead` | where offered | false | false | false | fog local, DATE stencil, fx local read |
| `fragmentInterlock` / `rov` | interlock where offered | ROV where offered | interlock with `ARB_fragment_shader_interlock` | neither | the exact storage blend (`[dev] blend = storage`) offered |
| `rasterOrderAttachment` | where offered | false | false | false | the exact attachment blend offered |
| `dualSourceBlend` | where offered | true | `GL_MAX_DUAL_SOURCE_DRAW_BUFFERS` >= 1 | true | the one-pass blend, else the `_nodual` twins |
| `uintView` | true | false | true (`glTextureView`) | false | `uintViewWork`, `uintViewScene` |
| `stencilView` (`stencilViewChannel`) | where the depth-stencil is sampled: a `VK_IMAGE_ASPECT_STENCIL_BIT` view (red) | true: an SRV of plane 1, `X32_TYPELESS_G8X24_UINT` (green) | true: a `glTextureView` in `GL_STENCIL_INDEX` mode (red) | true: an SRV of `X32_TYPELESS_G8X24_UINT` (green) | `shadowOne`: the shadow count in one draw |
| `dynamicDepth`, `dynamicBlend` | where offered | false | true | false | dynamic state (`[dev] dynamic_state`) |
| `colorBytesPerPixel` | 0 (MoltenVK: the GPU's) | 0 | 0 | 0 (32 below feature level 11_0, which `rhi_init` never takes) | the VU vertex pre-pass needs 48 or 0 (no bound) |
| `msaaCounts` | the device's | the device's | `glGetInternalformativ` of RGBA8, RGBA8UI, D32F_S8 | `CheckMultisampleQualityLevels` | the MSAA values offered, with `depth_resolve_ps` made |
| `sampleRateShading` | where offered | true | true | true | the per-sample fog (`fog_lut_ms_ps`) |
| `robustDefaultOff` | where robust access is off by default | false | false | false | the loss order's `robust` step |

`depth_resolve_ps` is GLSL 4.30 like every other module: it takes the sample count from
`g_param.x` instead of asking the texture (`port/shaders/blit.hlsl`; no module of the table uses
`textureSamples`). Should a driver refuse it all the same, the start goes on (`rd__gpu_init`
does not count it as required), logs `rd: msaa: depth_resolve_ps was not made on this device (the
line above says why): no MSAA value is offered, the supersampling ones are`, and
`rd_aa_supported_mask` leaves out every MSAA value (`port/render/rd_core.c`), so the MSAA epoch
never opens and a saved MSAA setting draws as Off (`rd__aa_requested`). The settings menu shows
only the values in the mask.

On OpenGL the table has no GLSL for the input-attachment builds (`fog_lut_local_ps`,
`date_stencil_ps`, `fx_local_ps` and the `_dstatt` twins, [SHADERS.md](SHADERS.md)); the first
three are optional modules and are left out as if missing from the table, and the `_dstatt` twins
are made only for the attachment blend, which OpenGL does not offer.

Vulkan's dynamic blend on RADV (Mesa 25.2.8 and 25.3-devel) and RDNA3 (Radeon RX 7000): the driver takes a SRC1
factor in the dynamic blend equation as dual-source blending even on a draw with blending off, and
on these cards the pixel shader then pairs neighbouring pixels' outputs, so a one-output draw after
a dual-source one loses every other column (issues 146 and 154). The Vulkan backend therefore sends
the equation on every change, blending on or off, on every driver; `RhiStats.dualLeftovers` counts
the SRC1 equations replaced on draws without blending (one a run of such draws) ([RHI.md](RHI.md#dynamic-state)). OpenGL (radeonsi
was clean for reporter 154) already sent the blend function on every change; Direct3D 11 and 12
have static blend state only.

## The device profile on OpenGL and Direct3D 11

Both classes take the desktop class's values whatever the vendor; what differs from desktop Vulkan comes
from the limits above. [RENDER.md](RENDER.md#the-device-profile) has the other classes.

| flag | OpenGL | Direct3D 11 |
| --- | --- | --- |
| blend | fixed-function; `[dev] blend = storage` opts into the interlock where the driver has it | fixed-function (no ROV yet) |
| `fogLocal`, `dateStencil`, `fxDstLocal` | off | off |
| `storePlan` | off | off |
| `blurFold` | on | on |
| robust access | `off (OpenGL)` | `D3D11's own` |
| `localRead` | `no` | `n/a` |
| `uintViewWork`, `uintViewScene` | on | off (`uintView` false) |
| `carefulSet` | off | off |
| the record path (VU pre-pass) | on | on (the record's copies a compute shader; `colorBytesPerPixel` 0) |
| dynamic state | on | none |
| `alphaPlan`, `fxPlan`, `vuPlanesFrac` | on | on |
| `crackFill` | on | on |
| `shadowOne` | on (`stencilView`) | on (`stencilView`) |

The class name carries the vendor where the backend knows it and the backend's name:

```
rd: profile: immediate-mode GPU (OpenGL): blend fixed-function; fog local off; DATE snapshot; depth stores planned; blur fold on; glow fold on; robust access off (OpenGL); local read no; uint views work and scene; alpha plan on; fx plan on; fx local read off; VU planes whole scales only; shadow count one draw; shadow edges: bilinear; pipelines the start-up set
rd: profile: immediate-mode GPU (NVIDIA, D3D11): blend fixed-function; fog local off; DATE snapshot; depth stores planned; blur fold on; glow fold on; robust access D3D11's own; local read n/a; uint views off; alpha plan on; fx plan on; fx local read off; VU planes whole scales only; shadow count one draw; shadow edges: bilinear; pipelines the start-up set
```

The stencil views of the four backends (`RHI_ASPECT_STENCIL`, [RHI.md](RHI.md)) are what the
shadow count's one draw reads ([WORK_BUFFERS.md](WORK_BUFFERS.md#the-shadow-count-in-one-draw));
Vulkan's (on lavapipe) and OpenGL's (on llvmpipe, the `_gl` twins) run in the suite, Direct3D 11's
in the WARP job; Direct3D 12's has not run on a device. Every one is checked at start by the
count's self-test, which falls back to the seven draws on a wrong byte.

OpenGL's vendor comes from `GL_VENDOR` and `GL_RENDERER` (`gl_vendor_id`: NVIDIA, AMD, Intel;
llvmpipe names none), Direct3D 11's from the adapter. The `ico_pc: summary:` line names the
backend (`rhi_backend_kind_name`: `OpenGL`, `D3D11`) and carries the same class in its profile
words.

Pipeline cache: OpenGL keeps none (`rhi_pipeline_cache_loaded` false, size 0), so the crash
order's `cache` step never applies there. Direct3D 11 keeps its compiled shaders in a folder,
`pipelines-<key>.d3d11` beside where the Vulkan cache file would be, and reports it as loaded
when a start had hits ([RHI.md](RHI.md#direct3d-11)).

## What Direct3D 11 costs the CPU a picture

Direct3D 11 is the one backend whose GPU does not read the renderer's upload ring in place: each
submit copies the ranges its list reads from the ring's CPU copy into up to three D3D11 buffers
(vertex and index, constant, structured), and every bind group is set register by register on a
deferred context. On issue 126's GTX 750 Ti and two-core i3 the submit phase took about 6 ms of an
11 ms CPU picture (`window: N replays: CPU ... submit 6.1`). Three mechanisms keep that down without
changing a byte the GPU reads ([RHI.md](RHI.md#direct3d-11) has them in full):

- **The written mark.** The renderer's ring tells the backend where its writes end
  (`rhi_buffer_note_written`, called from `rd__ring_alloc`; a no-op on Vulkan, Direct3D 12 and
  OpenGL), and a submit writes no byte past it. Without the mark the VU draws' storage view over
  the whole ring makes every submit copy the ring's whole capacity (about 11 MB there) while a
  picture writes about 1.3 MB (the log's `1270 KB uploaded` a replay).
- **Two constant buffer strategies.** A device with partial constant buffer updates (issue 126's
  card, WARP) writes the uniform windows' span with `UpdateSubresource1` and a box. One without
  them maps a `DYNAMIC` constant buffer and writes the range read (`DISCARD` at a frame's first
  map, then `NO_OVERWRITE` where the device allows it on constant buffers) instead of writing the
  whole buffer at every submit; the device line names which.
- **Fewer binding calls.** An SRV or sampler register already holding the view or sampler is not
  set again, per stage, as with constant buffer windows; and a changed window on the same
  constant buffer is one call instead of a NULL bind plus the call, except where the runtime
  emulates command lists (Microsoft's workaround is for the emulation only).

The bytes a submit copies are in the window's `uploaded KB per replay` line on Direct3D 11
([DISPLAY.md](DISPLAY.md#the-stats-lines)). None of this has run on hardware; CI's WARP job with the
debug layer is the gate, and `rhi_d3d11_test` checks the mark's byte counts and runs the cells on
the mapped constant buffers (`ICO_D3D11_FAKE_NO_PARTIAL_CB=1`).

**The draw merge.** Without the VU draw merge and the fused scissor pairs (`[dev] vu_merge =
false`: `rd: VU merge: off`) a VU draw is a GPU draw: in issue 126's 1200 to 1800-draw rooms 1700 pipeline binds and 5400 bind
group binds a replay. They are on now, as on the other backends
([VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-draw-merge)); the start line says `on: ... (Direct3D 11:
compiled at their first pipeline, t5 bound)`. The VU groups bind t5, the structured part of the
ring from `s_ringBase` (the view's `FirstElement` is the offset / 16, `d11_buffer_srv`), so the
counter in the 10 s line (`Direct3D 11 submits wrote N KB to the GPU`, `rd_perf.c`) and
`rd_replay_tool --stats` (`Direct3D 11 submits wrote N bytes`) carry the VU region in the
structured part too. A list's touches of one buffer and part are one range (`d11_cmd_touch`), cut
at the written mark when the list is submitted, so a list with a VU draw that streamed nothing from
the ring writes up to (written mark - `s_ringBase`) more bytes than before, and a list that already
bound the ring as a VU stream (t0 over the whole ring) writes nothing more. With `[dev] vu_merge =
false` t5 stays unbound and the counter shows the uploads alone. `rhi_d3d11_test`'s section 1d binds one
upload buffer at t0 and t5 in one group and checks each view's elements and that byte count.

## What the bind diet cuts (OpenGL and Direct3D 11)

On issue 126's i3-2120 the OpenGL walk of the bind groups took about 8 ms a picture (`group
entries 8459 a timed replay, 5953 already bound`). Three cuts, none changing a byte the GPU reads:

- **The VU draws' DrawCB goes through the content cache.** It was copied into the ring for every
  planned pass; it now takes the offset of `rd__draw_cb_offset` (rd_replay.c, the same cache the 2D
  draws' `rd__draw_group` uses, keyed by the block's bytes), so equal blocks across draws and
  passes share one copy and b1's dynamic offset repeats, which every backend's "already bound"
  check skips. The pre-pass batch draws' DrawCBs (`aux0` carries the batch table index) keep their
  own copies. The window's `uniform blocks` KB drops by the repeats and nothing else changes.
- **OpenGL: one `glBindBuffersRange` for a run of uniform points** (`GL_ARB_multi_bind`, core in
  4.4; the limits line says `multi bind yes|no`): the group's uniforms that need a bind and sit at
  consecutive points (the VU group's b1..b3) are one call. Without it, one `glBindBufferRange`
  each as before.
- **OpenGL: a slot's group is not walked again** when it holds the same group id and offsets as the
  last walk of that slot (set to another group and back between two draws): the shadow is cleared
  with the per-point shadows (`gl_forget_units`, at every new list), and a slot's shadow is dropped
  when another slot's walk changes a point it holds. The skipped group's entries count in `group
  entries N` as already bound, so N is unchanged and M rises; N minus M is what is still bound.

Direct3D 11 needed nothing more: `d11_set_cb` skips a window already bound for the stage (both
stages are checked apart), so a repeating DrawCB offset costs no call, and the NULL-plus-set pair
happens only where the runtime emulates command lists (above).

## The window and the order the backends are tried in

`[video] backend` (`backend=` in `ico-pc.ini`, the Options > Graphics row) names `vulkan`,
`d3d12`, `opengl`, `d3d11` or `opengles` (`rhi_create_backend` also takes `vk`, `gl` and `gles`,
in any case); a name the build does not link logs `window: renderer backend "<name>" is not in
this build; using vulkan`. Empty is Automatic. Automatic starts OpenGL ES only on a Linux desktop
build and only last (step 2); it is not in the order every platform walks, no restart step names
it, and `rhi_create_backend` without a name takes the first linked backend that is not OpenGL ES
([OpenGL ES](#opengl-es)). `window: Graphics API <name> (chosen in the settings or the config file|automatic)`
says which.

1. The chosen backend, or Vulkan for Automatic.
2. Automatic, the backend did not start (SDL refused the `SDL_WINDOW_VULKAN` window, as without a
   Vulkan loader, after `window: SDL_CreateWindow: <error>`; or `rd_init` failed after
   `window: no usable vulkan device ...`): the next backend the build links is tried, once each
   (`window_fallback_backend`, the walk `ico_auto_walk_next` in `gl_switch_rule.c`): Direct3D
   12 first where it is linked (Windows: the tested one), then OpenGL (`s_fallbackOrder`), and on
   a Linux desktop build OpenGL ES after those, once (`ico_auto_last_resort`: not for a renderer
   the player chose, not on Windows, macOS or Android): Vulkan, OpenGL, OpenGL ES there, each
   tried only when the one before did not start. A first swapchain that cannot be made is a
   Vulkan that did not start (`rhi_init` gives the device up: `rhi_vk: the window's first
   swapchain (<w>x<h> pixels) could not be made; the device is given up`), so it goes on to
   OpenGL as well (`gl_switch_rule_test`'s walk case). Each step says why the one before was refused, from its note for the
   failed-start box: `window: Automatic: Vulkan did not start (no Vulkan driver was found); trying
   OpenGL next (so far 1 try that did not start, 0.21 s)`, then `ico_pc: no <failed> device; using <next>`, the window destroyed and made
   again with the flags that backend needs (`SDL_WINDOW_OPENGL` for OpenGL, the ES attributes for
   OpenGL ES), `window: Graphics API <next> (automatic, after <failed>)`, `rd_init` once more.
   When the last one does not start either: `window: Automatic: <failed> did not start (<why>);
   nothing is left to try on this system (<n> tries that did not start, <s> s)`, and the start ends as any failed start does, the box
   listing each renderer tried with its reason, in the order tried. An OpenGL ES that Automatic
   reached has no way back to Vulkan (`ico_gles_start_fallback`'s `chosen`): Vulkan was the
   first try. Options > Graphics then shows `Automatic (OpenGL ES)` (`ui__gfx_backend_text`: the
   renderer Automatic moved on to beside the word, on any platform), and no Apply. A backend this start
   already tried is skipped (`window_fallback_tried`): after a restart whose Direct3D 12 did not
   start and went on with Vulkan, a Vulkan that fails too goes on to OpenGL.
   On a Linux desktop build Automatic also passes over a software renderer (issue 243: a
   Chromebook whose Linux was not given the graphics chip took Mesa's llvmpipe Vulkan device, the
   only one listed, and drew at 2 to 4 pictures a second). Each of its tries refuses a device that
   draws with the processor (`rhi_soft_set_refused`, `ico_auto_refuse_software`): Vulkan's pick
   when it is of type CPU and was picked by the automatic rule, not by `[video] adapter` or
   `ICO_VK_DEVICE` (`rhi_adapter_refuse_software`), OpenGL's and OpenGL ES's context when its
   `GL_RENDERER` names llvmpipe, softpipe, lavapipe or SwiftShader (`rhi_soft_name`,
   `gl_device.c` `gl_software_ok`). The refusal is a start that did not happen: `rhi_vk: passed
   over device <n> (<name>): a software renderer, the processor draws every picture; Automatic
   tries the next graphics API for a graphics chip first` (`rhi_gl: passed over ...` for OpenGL),
   the note for the failed-start box, and the walk goes on as above with the first refused one
   remembered (`IcoAutoWalk.passed`). When every API was refused or did not start, the walk goes
   back to the first refused one with software allowed (`IcoAutoWalk.final`), in two lines in the
   order things happened: the last try's `window: Automatic: <API> did not start (<why>); no
   graphics API is left to try for a graphics chip (so far 3 tries that did not start, <s> s)`,
   then `window: Automatic: no graphics API found a graphics chip on this system; going back to
   <name>, drawn by the processor (the search: 3 tries that did not start, <s> s, at every start
   until a graphics API finds a graphics chip)`. So a software Vulkan with OpenGL on a chip runs OpenGL,
   and a system where all three are software runs Vulkan as before, after three passed-over
   tries. What a passed-over try makes, from the code (no device has timed it yet; the line
   above is where a log gives the time, `ico_auto_walk_spent`, each try counted from its
   window's making): Vulkan its window, instance, surface and device list, with no logical
   device, swapchain or shader (`vkr_pick_device` refuses before `vkr_create_device`); OpenGL
   and OpenGL ES each a window, one context and its `GL_RENDERER` string, with no shader
   (`gl_check_version` refuses first). Those are the cheapest answers each API gives: OpenGL
   names its renderer only through a context, and SDL makes a window of the API's own kind for
   one, so the three tries cannot share a window. The outcome is not kept between starts: what
   the notice asks the player to change (a group, a ChromeOS setting) changes the answer and
   no file the game could key a kept answer on. The cost falls only on a system that ends on
   the processor. A start with a renderer chosen never walks, and the window tests name theirs
   (`backend=vulkan` in `backend_switch.cmake` and `gl_compile_hold.cmake`, held by
   `gl_switch_rule_test`), so CI's lavapipe runs start on it at once. A machine whose
   Vulkan device is a graphics chip does no added work (the refusal is one test on the pick). The
   player's choice is never refused, and Windows (WARP, Basic Render Driver) is left as it was.
   Options > Graphics > Apply to Automatic does not walk: it starts Vulkan as a switch does.

   Whatever the start ended on, when its device draws with the processor
   (`rhi_soft_note_device`, set by both backends at device creation), `window_soft.c` logs
   `window: <backend> draws every picture with the processor (<device>, a software renderer: no
   graphics chip in use; the game will be very slow); the cause on this system: <words>; notice
   shown` and queues one popup for the run (`ui_popup_push_held`, 20 s, `soft_notice.c`): the
   cause on a Linux desktop from `gpu_access_linux.c` ([PLATFORM.md](PLATFORM.md#graphics-device-access-on-linux)),
   else a general sentence. Options > Graphics > Why is the game slow? shows that popup again
   (`window_soft_again`, the Graphics host's `softNotice`). The Graphics API row then shows `Automatic (processor)` or
   `<name> (processor)` with a note of its own (`ui__gfx_backend_text`, `ui__gfx_api_note`), and
   the `ico_pc: summary:` line's GPU field gains `, drawn by the processor` and, on Linux,
   `, graphics device access: <summary>`.
3. A restart after a crash or a loss follows the start-up retry orders
   ([PLATFORM.md](PLATFORM.md#diagnostics)): their backend steps go between Vulkan and
   Direct3D 12 only; a run on OpenGL or Direct3D 11 takes the same-backend steps, and the
   `d3d12`/`backend` steps to Direct3D 12 where the build has it. A `d3d12` restart whose
   Direct3D 12 does not start goes on with Vulkan, and then with OpenGL as in 2.

The OpenGL window gets a double-buffered pixel format without depth, stencil or sRGB and the
4.3 core context attributes before `SDL_CreateWindow` (`window_gl_attributes`), since WGL and GLX
pick the pixel format with the window; `gl_device.c` sets the context attributes again (with its
debug flag, and 4.2 core when 4.3 is refused: [OpenGL 4.2](#opengl-42)) and refuses a window made
without `SDL_WINDOW_OPENGL`. Android links Vulkan and OpenGL ES (no desktop OpenGL); iOS links
Vulkan only. An OpenGL ES window gets the ES profile's 3.2 attributes instead, and on Linux
SDL's `SDL_OPENGL_ES_DRIVER` hint, so the X11 driver makes the context through EGL with the
system's OpenGL ES library rather than an ES profile of GLX (`window_gles_attributes`,
`port/platform/window_gles.c`; [PLATFORM.md](PLATFORM.md#opengl-es-on-android)).

4. During the run, Options > Graphics > Apply switches to the row's backend in the process: the
   renderer is suspended, the window made again with the new backend's flags (`window_create`,
   `window_attach`, the start's own) and the renderer resumed; a backend that does not start
   brings back the one that ran. A switch is not a fallback: nothing else is tried. The steps,
   refusals and log lines are in [PLATFORM.md](PLATFORM.md#the-renderer-switched-from-the-menu).

## OpenGL ES

OpenGL ES is the OpenGL library (`port/rhi/gl`, `ico_rhi_opengl`) with its second profile, not a
backend of its own: `gl_device.c` defines two backend tables over the same entry points,
`rhi_backend_gl` (`opengl`) and `rhi_backend_gles` (`opengles`), and the dispatcher
(`rhi_backend.c`) tells the library which one it selected (`rhi_gl_set_profile`, `rhi_gl.h`). The
library's `rhi_backend()` then answers `RHI_BACKEND_OPENGL_ES` (5, "OpenGL ES" in the log lines)
instead of `RHI_BACKEND_OPENGL`.

- Built by `ICO_RHI_OPENGL_ES` (`port/rhi/CMakeLists.txt`): on where `ICO_RHI_OPENGL` is on by
  default, off by default on Android and Apple targets, where the `android-arm64` and
  `linux-arm64` presets and `android/app/build.gradle` turn it on with `ICO_SHADERS_GLSL_ES`
  (`tools/check_android_build.py`, ctest `android_build_check`, keeps the preset and Gradle's
  arguments the same and the manifest's `glEsVersion` feature not required); either option
  builds the library. The dispatcher
  lists the table (`ICO_RHI_HAVE_GLES`) on Linux and Android only, last; a Windows build compiles
  both tables and lists no OpenGL ES, so its Graphics API row never shows it.
- Chosen by the player, or by Automatic as its last resort on a Linux desktop (above; the reason
  it was a choice only is the cost of a wrong automatic pick: a first start on a renderer that
  compiles for minutes and may draw slower, and on Android a window that cannot be made again
  for another kind. A last resort replaces a start that would end with the failed-start box, so
  there is nothing better to lose; Android keeps the rule): `[video] backend = "opengles"` (or `gles`) or the Graphics API row,
  which shows it as `OpenGL ES` in every language (a product name, as `OpenGL`), and lists it only
  once a probe at the start found the device runs it
  ([PLATFORM.md](PLATFORM.md#opengl-es-on-android)); on Android the switch to or from it restarts
  the app. The order
  every platform walks (`s_fallbackOrder`, `window_host.c`) and the restart steps
  (`startup_retry.c`) never name it (a restart of a run that Automatic started on OpenGL ES
  starts on it again, by the run's own name, and walks the same order when it fails); `ICO_RHI_BACKEND=gles` (tests) selects it as a name does.
- Where the renderer's behaviour belongs to the library as a whole it tests
  `rhi_backend_is_gl(kind)` (`rhi.h`): the context current on one thread (the renderer's own
  thread is refused, `render_thread.c` hands the context over), the deferred VU compiles
  (`rd_later.c`), the GL error text of a failed pipeline, the merge build's failure, the fog's
  depth copies, the window's `SDL_WINDOW_OPENGL` flag and the loss inside a switch
  (`reopen_lost`). `tools/check_gl_kind.py` (ctest `gl_kind_check`) fails on a comparison with
  `RHI_BACKEND_OPENGL` alone outside `port/rhi`, a `case RHI_BACKEND_OPENGL:` with no OpenGL ES
  case beside it, or an OpenGL ES name in the fallback order; the sites that must tell the two
  apart are listed with their reasons in `tools/check_gl_kind_allow.txt` (the shader column, the
  device table's value assert); the window's attributes tell the two apart by
  `RHI_BACKEND_OPENGL_ES` first and `rhi_backend_is_gl` after (`window_create`).
- The device profile: OpenGL ES takes the OpenGL class's column (`RHI_DT_OPENGL_ES` maps to
  `RHI_DT_CLASS_OPENGL` in `rhi_device_table.c`) unless the GPU's vendor id (read from the
  driver's strings) is a tile-based vendor's: the `tile-vendors` and `other-tiler` rows match
  OpenGL ES as they match Vulkan, so a Qualcomm, Arm or Imagination GPU takes `TILER`, the `tiler`
  row's settings, the tile-based class and its columns (glow fold off, UINT views off, the aura
  box, the pass area and cut, the shadow merge), and `RhiLimits.tiler` is set from the table
  (`gl_device_table`). The lines: `rhi_gl: OpenGL ES device: vendor id 0x5143; a tile-based GPU:
  the tiler rows and the tile-based profile class apply (the device table's tile-vendors row)` and
  `rd: profile: OpenGL ES takes the tile-based class of the device table (...)`, else `... takes
  the OpenGL column of the device table (not a tile-based vendor)`. The tests' `ICO_GL_FAKE_VENDOR_ID=5143`
  gives llvmpipe a phone vendor's rows. The device table's line names the backend (`device ...;
  OpenGL ES; Android`).
- The store ops (desktop OpenGL too, where the call is a hint to an immediate-mode driver): a
  pass's `RHI_STORE_DONT_CARE` attachments are invalidated at its end
  (`glInvalidateFramebuffer`, `gl_cmd.c` `gl_pass_store_end`; a read-only depth never), as its
  `RHI_LOAD_DONT_CARE` ones are at its start and its `RHI_LOAD_CLEAR` ones cleared; the first
  pass that invalidates prints `rhi_gl: render pass stores: DONT_CARE attachments invalidated
  (glInvalidateFramebuffer) at the pass's end (the first: ...)`. The tests'
  `ICO_GL_FAKE_INVALIDATE=clear` clears them to values no picture holds instead (llvmpipe's
  invalidate keeps the bytes), so a read of a DONT_CARE store shows in the pictures.
- The read order (`gl_cmd.c` `gl_read_order`): on Mesa's llvmpipe a copy that reads a texture
  (`rhi_cmd_copy_texture`'s source, `rhi_cmd_copy_texture_to_buffer`) waits for the driver's
  queue first (`glFinish`) when the texture was an attachment of a pass begun since the last such
  wait. llvmpipe asks its scenes in their slots' order whether one writes the texture and takes
  the first that names it (`lp_setup.c` `lp_setup_is_resource_referenced`); a scene that only
  sampled it answers "read" and hides a later scene that draws into it, so the copy reads the
  texels from before those draws. OpenGL orders the copy after them, and other drivers keep that
  order themselves: no wait there. The start prints `rhi_gl: read order: ...` with the choice,
  the first wait `rhi_gl: read order: waited before <copy> out of <texture> (N waits so far)`
  (again every 1000th). `rhi_gl_test`'s read order cell makes the case every round.
- The context (`gl_create_context_es`, `gl_device.c`): an OpenGL ES 3.2 context first, then 3.1
  (`rhi_gl: creating the OpenGL ES 3.2 context`; the driver line says `asked for 3.2, refused,
  then 3.1` after a retry). On 3.1 every 3.2 entry point comes from its extension by the
  extension's suffix (`gl_loader_load_es`, the ES column of `gl_loader.h`: `R` 3.1 core, `32` 3.2
  core or its EXT/OES/KHR extension, `X` an extension only, `N` never loaded on ES). Mesa's EGL
  answers any name with a pointer, so a feature is judged by the version and the extension list,
  never by a non-NULL pointer; the shaders' `#version 320 es` is rewritten to `310 es` with an
  `#extension` line per construct (`gl_glsl.c`).
- The requirements (`gl_es_needs.c`), one line a start: `rhi_gl: OpenGL ES 3.2 requirements:
  <item> <how it is met, replacement: <what> or MISSING>; ...; verdict: <every hard requirement
  met|refused>`. Hard items (absent: the start is refused with one line naming each missing item
  and what it is for, the failed-start box saying `OpenGL ES: it did not start.`) and the ones the
  backend replaces where the device lacks them (each chosen from the device at the start, no
  setting; see Replacements below):

  | Item | Met by | Absent |
  |---|---|---|
  | precise | 3.2 core, else `GL_EXT_gpu_shader5` or `GL_OES_gpu_shader5` | hard |
  | storage bindings | `GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS` at least 4 | hard |
  | clip control | `GL_EXT_clip_control` | hard (its replacement measured, not taken: below) |
  | copy image, base vertex, indexed blend | 3.2 core, else the EXT or OES extension | hard |
  | RGBA16F targets | 3.2 core, else `GL_EXT_color_buffer_half_float` or `GL_EXT_color_buffer_float` | hard |
  | noperspective varyings | `GL_NV_shader_noperspective_interpolation` | replacement: the shaders rewritten |
  | vertex storage blocks | `GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS` at least 3 | replacement: textures for the shaders that read more |
  | buffer storage | `GL_EXT_buffer_storage` | replacement: a CPU copy per buffer |

  Optional (absent: off and said in the line): texture views, sample variables, dual-source blend,
  timestamps (`GL_EXT_disjoint_timer_query`, a disjoint result dropped), BC textures, debug output,
  anisotropy. Replaced by the backend: the depth read (`GL_NV_read_depth`, else a draw of the
  depth's bits with `floatBitsToUint` into an RGBA8 target, `gl_es_read.c`) and a fractional
  viewport (`GL_OES_viewport_array`, else whole pixels, a fraction logged once). The same on every
  ES context: the provoking vertex is the last (`RhiLimits.provokingLast`), colour read-backs read
  RGBA bytes or words or the driver's own format, else wide and narrowed on the CPU
  (`gl_es_pixels.c`), BGRA8 transfers are swapped on the CPU, depth textures sample through a
  nearest sampler (ES does not filter them), LOD bias is not applied (a non-zero bias logged once).
  `RhiLimits.vertexStorageBlocks` carries the device's count for the renderer.
- Replacements (`gl_es_fall.c`, the text rewrites in `gl_glsl.c` `rhi_gl_glsl_es_fall`), each
  said at the start in plain words (`rhi_gl: OpenGL ES replacement: <item>: ...`) and at its
  first use (`rhi_gl: OpenGL ES replacement ran: the first ...`). The shader texts are rewritten
  before `#version 320 es` becomes `310 es` and before the program cache's key is taken
  (`rhi_create_shader`), so a binary kept for one device's text is never loaded for another's.
  - noperspective varyings: the `#extension` line dropped; a vertex text's noperspective outputs
    declared without the qualifier and multiplied by `gl_Position.w` after its main, a fragment
    text's inputs read under another name and multiplied by `gl_FragCoord.w` before its main,
    each product through a `precise` temporary. With screen-space weights `b_i` of a pixel and
    clip-space `w_i` at the corners, perspective interpolation of `v*w` gives
    `(sum b_i v_i w_i / w_i) / (sum b_i / w_i)` and `gl_FragCoord.w` is `sum b_i / w_i`, so the
    product is `sum b_i v_i`, the screen-linear value noperspective gives. `v*w` is linear in clip
    coordinates (a screen-linear `v` is `a x/w + b y/w + c`), so a triangle the GPU clips keeps it
    too; the result differs from the extension's only by rounding (DIVERGENCES.md VD-39).
  - vertex storage blocks: a vertex text that names more storage blocks than the device allows
    reads each one through an RGBA32UI texture (`texelFetch`, 4096 texels wide or the largest the
    device takes, at unit 1 plus its ES storage point) and a `uint` base uniform (the bound
    range's first element) set in the pipeline's vertex program at each draw. Each buffer read so
    keeps one texture, filled from the buffer on the GPU (`glTexSubImage2D` from
    `GL_PIXEL_UNPACK_BUFFER`) over the ranges written since: copies into it, and the upload
    buffers' ranges as the draws read them. The same bytes as the storage blocks. Refused (one
    line) where the vertex stage has fewer than 4 texture units.
  - buffer storage: upload and read-back buffers are made with `glBufferData` and keep a copy in
    memory that `rhi_map_buffer` returns; before each draw and copy the ranges it reads that were
    not sent since the CPU could last write them go to the GPU (`glBufferSubData`): a bound uniform
    range, a copy's source and a draw's indices once, a storage view (which reaches past what its
    shader reads) cut at the ring's written mark and sent again where a whole read needs it (the
    late uploads' window, `rd_upload_late.h`, lies under that mark and is written after it), a
    draw's vertices each draw. A buffer noted this frame (`rhi_buffer_note_written`) is
    append-only in the frame, another is written before the command list that reads it, as
    Direct3D 11 assumes. A read-back buffer is copied out at each `rhi_map_buffer`. The same bytes.
  - The bytes both send (`RhiStats.uploadWriteBytes`) are in the 10 s line, `; OpenGL ES's
    replacements uploaded N KB a replay (buffer copies and vertex textures), M KB/s`
    (`rd_perf_backend_text`), and in `rd_replay_tool --stats`. Measured on llvmpipe at Enhanced 2x
    on `rd_gles_ab`'s three fixtures, the `--stats` line: 0.5 to 3.0 MB with the buffer copies
    alone, 5.6 to 56 MB with the vertex textures alone; per frame of `fx-vu-plain-0300` the VU
    record's texture 12.6 MB (refilled whole: the record is copied in whole each frame), the
    ring's VU blocks 2.0 MB, the stream 43 KB.
  - clip control: the replacement measured (`2z - w` written to `gl_Position.z` after each
    vertex main, `RHI_GL_ES_FALL_DEPTH_REMAP` of `gl_glsl.h`, depth then -1 to 1) moved 4 SCENE
    pixels and 1 DISPLAY pixel by one level in `rd_gles_ab`'s fixtures and failed `rd_fog`'s
    1-LSB check on 2048 pixels, so it is not used and clip control stays hard. No rewrite of the
    shaders can be exact, and the loss is in the vertex shader's output, before the driver: the
    renderer's depth is the GS Z scaled into a float depth buffer (`gs_math.hlsli`
    `gs_z_to_depth`, `GS_ZSCALE_32F`), the game's 3D depths near 2^-9, where a float steps 2^-32
    (2 GS units). For a -1 to 1 range the same depth leaves the vertex shader as `2d - 1`, near
    -1, where a float steps 2^-24: 2^-25 of depth, 128 times coarser (256 GS units, the tie the
    comment at `gs_z_to_depth` records for depths near 1). OpenGL ES has no other way to the
    range: `glDepthRangef` clamps to 0 to 1, so the point of -1 to 1 where floats are dense (0)
    maps to the middle of the depth buffer, where a float steps 2^-24 as well. Writing the depth
    from the pixel shaders is not the rasteriser's own interpolation and takes the early depth
    test from every draw. The refusal line says so in plain words and names the way out
    (`gl_es_needs.c`, the item's `why`; another Graphics API, Vulkan first). Issue 253's
    handheld (Mali-G31, driver g29p1, OpenGL ES 3.2 with every other item) is refused for this
    one item and plays on Vulkan; `rhi_gl_es_needs` holds its case, the line's words and the
    128.
  - Tests: `rhi_gl_es_needs` (the classes), `shaders_glsl_es_table` (both rewrites over every ES
    text on the CPU), `shaders_glsl_es_noperspective`, `shaders_glsl_es_vertex_blocks0` and `2`,
    `shaders_glsl_es_fall_all` (OpenGL ES 3.1 with every replacement: each text compiled, the
    backend's count of rewritten texts the test's own), `rhi_gles_buffer_copies`,
    `rhi_gles_refused` (3.1 with every hard item's extensions and the replaced ones away), the
    renderer's twins `rd_layout`, `rd_interp`, `rd_fog` `_gles_noperspective`,
    `_gles_vertex_blocks`, `_gles_buffer_copies` and with `rd_water` `_gles_fall_all`, each also
    wanting its replacement's `ran` line, and `rd_gles_ab_fall` (every replacement on the OpenGL
    ES side, the same bytes as desktop OpenGL).
- The stages' varyings (`gl_es_iface.c`, `gl_es_pair_programs` in `gl_pipeline.c`): ES requires
  the outputs of one separable program and the inputs of the next to match exactly by location,
  type and qualifiers, where desktop OpenGL allows unread outputs (OpenGL ES 3.2 section 7.4.1;
  on llvmpipe's ES context every draw of an unmatched pair failed with `GL_INVALID_OPERATION`).
  Each (vertex, fragment) pair is relinked once from the kept ES texts with the missing
  declarations added (`ico_es_pad_<location>`), cached per pair, and logged at the first:
  `rhi_gl: OpenGL ES: the stages' varyings matched by declaration (the first, pipeline ...)`. A
  pipeline without a fragment shader gets an empty fragment program padded the same way. A
  location both stages declare differently is logged, not changed.
- One `#version` for both stages of a pipeline. The Adreno 640's driver (V@0490.0, an OpenGL ES 3.2
  context) refuses every draw of a program pipeline whose stages' `#version` lines differ: its
  validation log says `shader version mismatch` and each draw fails with `GL_INVALID_OPERATION`.
  Mesa draws such a pipeline. The empty fragment program was `#version 310 es` while the shader
  table's texts are `#version 320 es` on a 3.2 context, so every draw of the VU record's store
  pipelines (no fragment shader) was refused there and the stores failed their self-test. The
  empty fragment text now takes the vertex text's `#version` line
  (`gl_es_iface_empty_fragment_for`), and `gl_es_pair_programs` refuses a pair whose texts' versions
  differ with `rhi_gl: pipeline NAME: refused: its stages' #version lines differ (vertex 320,
  fragment 310 (...))`. The table's texts are all one version (`#version 320 es`, written as
  `#version 310 es` on a 3.1 context); the hand-written test programs of `gl_es_read.c` are
  `#version 310 es` in pairs of their own.
- In a release candidate (`ICO_RC_TOOLS`) every pipeline's program pipeline is validated at its
  first draw (`glValidateProgramPipeline`): `rhi_gl: pipeline check: N pipelines validated at their
  first draw, K not valid`, and a line for each one not valid with the driver's log (at most 24).
  `ICO_GL_FAKE_VERSION_STRICT=1` does the same in any build and refuses every draw of a pipeline
  whose stages' versions differ with `GL_INVALID_OPERATION`, as that driver does
  (`rd_vuprepass_gles_stores_strict`).
- Shaders without an ES text: the compute entries, the input-attachment and interlock builds and
  `NO_GLSL_ES` ones ([SHADERS.md](SHADERS.md#the-opengl-es-column)); the
  test shader `ps_depth_resolve` has none either (ESSL has no `textureSamples`).
- The renderer on ES (`port/render/rd_gles.c`, [PIPELINES.md](PIPELINES.md#opengl-es)): every
  module from the ES column, the start set the same as desktop OpenGL's name for name; the main
  VU shader's flat outputs from the every-corner twins (the last vertex provokes); the two-pass
  blend without `GL_EXT_blend_func_extended` (a module with a second output asked for there is
  refused by the backend: `rhi_gl: shader X: refused: it has a second blend output and this
  device has no dual-source blending (the caller takes its _nodual twin)`); the UINT views and the
  stencil read only with a texture view extension. One line at the start says them:
  `rd: OpenGL ES choices: flat outputs from every corner (...); blend one pass
  (GL_EXT_blend_func_extended); UINT views on; stencil read through a view`, each part in its
  other form where the device lacks the extension (`blend in two passes (no
  GL_EXT_blend_func_extended: the _nodual twins)`, `UINT views off (no texture view extension:
  ...)`, `stencil read off (...)`).
- Test fakes (each logged at the start): `ICO_GL_FAKE_NO_EXT=<name,...>` reads extensions away
  from the driver's list (the replacements' tests read away the extension each replaces);
  `ICO_GL_FAKE_VERTEX_SSBO=<n>` replaces the vertex storage block count;
  `ICO_GL_FAKE_PROVOKING_LAST=1` (desktop OpenGL alone) takes flat attributes from the last
  vertex, as ES does, and reports `provokingLast` (`rhi_gl: ICO_GL_FAKE_PROVOKING_LAST=1: flat
  attributes from the triangle's last vertex, as OpenGL ES takes them (tests)`).
  `ICO_GL_EXPECT_CONTEXT=es3.2` or `es3.1` ends a test run on any other context.
- The state audit (`gl_cmd.c` `gl_es_state_audit`): at each pipeline's first draw, after its state
  is applied, draw buffer 0's blend enable, factors, equations and write mask, the bound program
  pipeline and the plain program are read back with `glGetIntegerv` and compared with what the
  backend set; the first 8 differences each print `rhi_gl: state audit: a pipeline's first draw
  (program pipeline N) differs from what the backend set: ...`, and `rhi_gl: state audit: N
  pipelines' first draws checked, M differed from what the backend set (blend, write mask,
  program)` follows the 32nd pipeline and every 256th. It is there for picture self-tests that
  fail on a phone driver and pass on llvmpipe (an Adreno 640's first run: the reference draw kept
  the destination's colour and wrote its alpha): no difference rules the state out and leaves the
  shader's output.
- Buffer self-tests (`gl_es_read.c`), at the first present and the 600th, one line each:
  - `rhi_gl: storage read self-test (at present N): ...` writes values through a persistent
    coherent mapping and reads them in the vertex stage from a storage block. It runs three rounds
    on a two-segment ring, the last after the ring wraps.
  - `rhi_gl: record copy self-test (at present N): ...` copies a record the way the VU pre-pass
    does on OpenGL ES:
    - eight pictures in a row with no wait;
    - each picture draws an RGBA32UI target in two row passes, invalidated at each;
    - each pass's rows are copied into one of two buffers by `glReadPixels` into a pixel pack
      buffer;
    - the vertex stage reads them from a storage block.

    It runs without a barrier, then with `glMemoryBarrier(GL_ALL_BARRIER_BITS)` after each copy.
    The specification asks for no barrier there. If the copies differ without it and match with it,
    every copy of a texture into a buffer takes the barrier from then on, logged as `rhi_gl: record
    copy: every copy of a texture into a buffer takes glMemoryBarrier(GL_ALL_BARRIER_BITS) from
    now`.
- The GL calls' lines (`gl_cmd.c` `gl_calls_picture`), every 10 s, each a picture's mean:
  - `rhi_gl: GL calls on the render thread, ...`: the draws, binds, uploads, read-backs, queries,
    fence waits and the swap, the render passes' begins and ends, the copies and resolves between
    textures and the submits (a list's fence and flush), with their CPU times.
  - `rhi_gl: GL swaps, what they waited for: ...` (`gl_swap_note.h`): the frame slots' fences read
    without a wait before each swap, and again after one of 1 ms or more. A long swap begun with
    both pictures' submitted work finished waited for the window system, or for the window's own
    blit: the present draws that after the picture's last fence, so the line cannot tell those two
    apart. One that began with the picture before unfinished and came back with it finished waited
    for the GPU, or for a window system that does. The swap's time alone does not say even that.
  - `rhi_gl: GL calls' uploads apart, ...`: the uploads split into buffer-to-buffer and
    buffer-to-texture, and the slowest single upload.
    The slowest names its texture; each texture's uploads are in [the uploads'
    line](#the-texture-uploads-form).
  - `rhi_gl: GL render passes, ...`: what a tile-based GPU pays at a pass's edges.
    - the passes begun, and those begun on the framebuffer of the pass before;
    - the attachments loaded and the bytes they restore (loaded means no clear and no
      invalidate);
    - the attachments cleared, and those invalidated at the pass's start and at its end;
    - the timestamps and texture uploads made while a pass is open.
  - `rhi_gl: GL calls' read-backs by source texture, ...` (`gl_es_readcopy.c`
    `gl_es_read_names_line`): each source texture's read-backs (copies into a buffer and reads into
    the CPU's memory) with their time on the render thread, the part of it that was the thread's own
    CPU (`CLOCK_THREAD_CPUTIME_ID`: a call that waits for the GPU inside the driver shows a time far
    above its CPU), and how many went by the compute dispatch below; then the slowest one.
- Read copies (`gl_es_readcopy.c`). An RGBA8 colour copy into a read-back buffer
  (`rhi_cmd_copy_texture_to_buffer`) is a compute dispatch on OpenGL ES, not `glReadPixels` into a
  pixel pack buffer. On the Adreno 640 the `glReadPixels` call came back only when the GPU had
  finished the picture up to it: the release candidates' flicker watch reads a picture's tile means
  this way once a presented picture, and in the first room in play the read-backs took 34.2 ms of
  the render thread's 48.3 ms walk a picture, the GPU span being 38.0 ms. The dispatch reads each
  texel with `texelFetch` and writes its four bytes, red first, through a storage block into the
  buffer's words; `glMemoryBarrier` with the client-mapped bit follows, and the buffer's persistent
  coherent mapping is read after the frame slot's fence, as on Vulkan. Nothing on the CPU waits for
  it. It is taken for an `RGBA8_UNORM` texture into a READBACK buffer that is persistently mapped
  (not the CPU copy of a device without `GL_EXT_buffer_storage`), with the offset and the row pitch
  whole words and the buffer within `GL_MAX_SHADER_STORAGE_BLOCK_SIZE`; every other copy keeps
  `glReadPixels`. The dispatch binds storage point 0 for its own block, and on OpenGL ES that is
  a draws' point too (the VU stream's): after it the command code forgets what it holds bound at
  every point and binds the next draw's groups again. Without that a VU draw after a copy in the
  same command list read an empty point 0 (with the VU pre-pass off, OpenGL ES's default: the
  fog's edge probe's depth copy darkened the VU sheets drawn after it).
  - Its self-test runs at the device's start: a 37x23 RGBA8 texture of every byte value, its 29x17
    region at (3, 2) copied into a persistently mapped buffer at byte 20 with rows 128 bytes apart.
    The region's bytes must equal the texels written and the rest of the buffer its fill. One line:
    `rhi_gl: read copy self-test: ...: the same as the texels written, ...; RGBA8 colour copies
    into a read-back buffer by a compute dispatch from now`, or the first differing byte and
    `copies into a read-back buffer keep glReadPixels`. The first copy so taken has a line of its
    own (`rhi_gl: read copy: the first RGBA8 colour copy into a read-back buffer by a compute
    dispatch: WxH from texture NAME, ...`).
  - `ICO_RHI_GL_READ_COPY=0` keeps `glReadPixels` (`rhi_gl: read copy: off
    (ICO_RHI_GL_READ_COPY=0): ...`), the A/B of a phone run; the tests' `ICO_GL_FAKE_READ_COPY_BAD=1`
    makes the dispatch write wrong bytes, which the self-test must refuse.
  - Depth copies into a READBACK buffer take a dispatch of their own, behind a self-test of their
    own that runs after the colour's has passed. The fog's edge probe (`rd_fog_path.c`
    `rd__fog_edge_record`) copies the depth of the frame's first and last 8 GS columns, every row,
    every 32nd fogged replay and reads it a few replays later. Without `GL_NV_read_depth` that copy
    was the backend's depth draw (the whole depth into an RGBA8 target of its size) and a
    `glReadPixels` of the region: on the Adreno 640 an rc's play blocks show 0.8 to 1.5 ms of
    read-backs a picture on the render thread, the slowest calls 24 to 95 ms (SCENE, 19x1440). The
    dispatch reads each texel with `texelFetch` (D32F and D32F_S8, the backend's depth formats: the
    float itself) and writes `floatBitsToUint` of it into the buffer's word, the bytes the draw and
    the desktop's `glReadPixels(GL_DEPTH_COMPONENT, GL_FLOAT)` give. Its self-test: a 37x23 D32F_S8
    texture of floats in [0, 1], its 29x17 region at (3, 2) into a persistently mapped buffer at
    byte 20 with rows 128 bytes apart; the words must be the floats' bits and the rest the fill.
    One line: `rhi_gl: read copy self-test (depth): ...: the same as the floats written, ...; depth
    copies into a read-back buffer by a compute dispatch from now`, or the first differing byte
    and `depth copies into a read-back buffer keep the depth's draw and glReadPixels`; the first
    depth copy so taken has a line of its own (`rhi_gl: read copy: the first depth copy into a
    read-back buffer by a compute dispatch: WxH from texture NAME, ...`). `ICO_RHI_GL_READ_COPY=0`
    turns both off; the tests' `ICO_GL_FAKE_READ_COPY_BAD=depth` makes the depth's dispatch alone
    write wrong bytes.
  - `rhi_gl: GL binds at the draws, ...` (`gl_cmd.c` `gl_binds_line`): the pipeline changes a
    picture, and what they bound: program pipelines, VAOs, vertex buffers, index buffers; then the
    pipelines made that share another's program pipeline and another's VAO.
- Shared program pipelines and VAOs (`gl_pipeline.c` `gl_share_ppo`, `gl_share_vao`). A program
  pipeline object is its two programs and a VAO is its vertex layout (each attribute's location,
  format, offset and binding, each binding's stride and divisor), so every pipeline with the same
  programs, or the same layout, gets the one object, counted by reference and deleted with its
  last pipeline. Pipelines that differ only in blend, depth, stencil or raster state then switch
  with no `glBindProgramPipeline`, no `glBindVertexArray` and no vertex buffer bound again (the
  VAO holds them): the same programs and layout, so the same pictures. On the build host's
  `fx-gate` at the phone's OpenGL ES path, 90 of 92 pipelines share a VAO and a replay binds 15
  VAOs for 47 pipeline changes.
- The texture uploads' form (`gl_upload.c`), measured on the device
  ([The texture uploads' form](#the-texture-uploads-form)): on OpenGL ES by the trial in play.
- Uploads into a texture an unfinished picture reads (`gl_cmd.c` `gl_tex_rename`). On the Adreno
  640's title the render thread spent about 61 ms a picture in 3 uploads into game textures that
  an earlier picture still sampled, 20.4 ms each, against 0.036 ms for the other 14:
  `glTexSubImage2D` into a texture the GPU still reads waits for it. None of them lands inside an
  open pass: the uploads come before the picture's first pass (`rd_upload.c` `rd__upload_late`),
  the order Vulkan records them in, where the copy waits behind a barrier instead. On OpenGL ES
  such an upload goes into another storage of the texture: a pool of up to frames in flight + 1
  storages a texture, each with the frame of its last use, one no unfinished picture uses taken
  (made at its first need, kept until the texture is destroyed). A one-level texture gets the
  rest of its old texels copied on the GPU (`glCopyImageSubData`, outside the rectangle); a
  texture with levels (the game's textures at Enhanced) takes level 0 whole, each level the
  caller uploads next is taken off the levels owed, and the ones still owed are copied from the
  old storage at the next render pass's start or the texture's next bind. Bind groups take a texture's name
  at the bind, so draws after the upload see the new texels and draws before it the old ones:
  the same bytes as an upload in place. Busy means used in this picture, or in an earlier one
  whose frame slot's fence has not signalled. The 10 s line, and one at the end:
  `rhi_gl: uploads into a texture an unfinished picture reads, a picture's mean: U uploads into
  textures, B of them busy (the reader this picture X, the picture before Y, older Z): R into
  another storage (A storages made, C GPU copies of the rest, K KB, L levels copied later), P
  kept in place (form, levels, region, no copy, pool, refused, switched off in the 10 s; the
  first: NAME WxH format F, N levels, level M, region x,y wxh, WHY), D of them with the reader
  done after the call; ms a call: another storage S (its making M, its copies C), busy in place
  P, not busy N`. `ICO_RHI_GL_TEX_RENAME=0` keeps every upload in place (a release candidate's
  A/B).
  On a GPU-bound run the wait moves to whichever call the driver blocks in: with this on, the
  Adreno 640's title kept about the same render-thread time in uploads that were not busy. A long
  GL call on such a run says where the thread waits, not what costs.
- The draw clock (`gl_cmd.c`, a release candidate on OpenGL ES; `ICO_RHI_GL_DRAW_CLOCK=0` turns
  it off). One frame slot's turn every 10 s gets a GPU timestamp at each render pass's start and
  after each of its draws (at most 384), read at a later turn once available, never waited for,
  and dropped when the GPU's clock was disjoint. Each draw's figure is its stamp less the one
  before in its pass: on a GPU that bins a pass the order of the work may differ, so the figures
  are the stamps' differences. The line: `rhi_gl: draw clock (...): picture P, N draws in K
  passes, S ms between the first and the last stamp; the slowest draws: pass J WxH draw I FS (C
  vertices x I, blend off|on|dual, depth test T write W) X ms; ...; by fragment shader: FS N draws
  X ms; ...`.
  A GPU that bins a pass renders its tiles where the pass's work is flushed: on the Adreno 640's
  title the stamps of 294 draws were 80.5 ms apart and their differences summed to about 14 ms,
  so most of the time lies at the passes' edges. Each pass also gets a stamp at its end (after
  its store invalidation), and a second line gives each pass's load and store ops and four spans:
  `rhi_gl: draw clock passes: picture P (flush after each draw: yes|no): pass J WxH c L/S d L/S
  s L/S, N draws: A + B + C + D ms; ...; the spans summed: start to the first draw A, the draws
  B, the last draw to the end C, the end to the next pass D ms` (A its start to its first draw,
  B its first draw to its last, C its last draw to its end, D its end to the next pass's start;
  c, d and s the colour, depth and stencil, L load, C clear, D DONT_CARE, R read-only, S store).
  `ICO_RHI_GL_DRAW_CLOCK=flush` calls `glFlush` after each sampled draw, so a driver that renders
  what a flush hands it puts each draw's tiles before the next stamp (that picture is slower for
  it).
  A stamp before the one before it, or more than 10 s after the picture's first, is taken as the
  one before and counted on the line (`N stamps out of order taken as the one before`; the Adreno
  640 gave a pass start 939971 ms before its first draw). On the Adreno 640 the stamps of a pass
  with a depth-stencil attachment land after its tiles are drawn: on its title the span from the
  VU record's last pass to list 0's start held 25.5 ms while list 0's own draws took 0.3 ms, and
  with a flush after each draw the same span was 2.6 ms and list 0's draws 18.9 ms. A piece of the
  passes' line that ends where such a pass begins holds that pass's work (the VU record's piece
  held list 0's).
- The VU record stores' barrier (`rhi_cmd_buffer_store_end`): every read's bit by default;
  `ICO_RHI_GL_STORE_BARRIER=storage` asks `GL_SHADER_STORAGE_BARRIER_BIT` alone, the draws after
  the record reading it as a read-only storage block (a release candidate's A/B; its line `rhi_gl:
  VU record stores' barrier: ...`). `ICO_RHI_GL_VERTEX_BLOCKS=0` takes the vertex shaders'
  storage blocks as 0 on a device that has them: their storage read through vertex textures and
  the VU record drawn into render targets, the tests' `ICO_GL_FAKE_VERTEX_SSBO=0` (the same
  bytes) on a phone.
- The vertex textures as buffer textures (`port/rhi/gl/gl_es_fall.c`, OpenGL ES 3.2's
  `glTexBuffer`): where the vertex storage blocks are replaced, each replaced block is read through
  a `usamplerBuffer` over the buffer itself (`texelFetch` at the bound range's first element plus
  the index; a buffer wider than `GL_MAX_TEXTURE_BUFFER_SIZE` through a window from that element):
  no copies, no stale ranges to track (`rhi_gl: OpenGL ES replacement: vertex storage blocks: ...
  through buffer textures over the buffers themselves ...`). On the Adreno 640
  (`ICO_RHI_GL_VERTEX_BLOCKS=0`) the earlier form, the written ranges copied into RGBA32UI 2D
  textures (about 13.7 MB a replay), drew wrong geometry at the title, the buffer textures the
  right pictures. A context without texture buffers (OpenGL ES 3.1, or the tests'
  `ICO_GL_FAKE_NO_TEXTURE_BUFFER=1`) keeps the 2D textures and their copies, its line naming why.
  `ICO_RHI_GL_RECORD_TEX=1` (a release candidate's A/B), where the blocks are not replaced, reads
  the VU record's block (`vu_rec_buf`) alone that way and adds `GL_TEXTURE_FETCH_BARRIER_BIT` to
  the record stores' barrier; on the Adreno 640 it changed neither the frame rate nor the GPU time
  at the title. The same bytes (`rd_gles_ab_record_tex`, `rd_gles_ab_buffer_tex`,
  `rd_gles_ab_fall` for the 2D form).
- The VU pre-pass is off by default on OpenGL ES (`gl_device.c` `gl_es_prepass_limit`, through
  `RhiLimits.vuPrepassOff`: `rd: VU pre-pass: off by the device table (OpenGL ES: off by default,
  ...)`). Measured on the Adreno 640 at the title: 26.6 fps and 37.0 ms of GPU time a picture
  without it, 19.0 fps and 51.7 ms with it, the render thread 16 ms against 47; the main draws
  that read the record cost about 29 ms in list 0 against 10 ms evaluating the VU program
  themselves, with the record read as a storage block or a buffer texture, stored by the vertex
  shaders or drawn into render targets alike. The cause is not found. `ICO_RD_VU_PREPASS=1` (a
  release candidate's measurement) draws with it; the OpenGL ES tests force it on
  (`ICO_RD_VU_PREPASS=on`) but `rd_gles_ab_prepass_default`.
- The local read (`port/rhi/gl/gl_es_local.c`, `RhiLimits.localRead`): a pass's fragment shaders
  read its own colour by `GL_EXT_shader_framebuffer_fetch` (an `inout` output 0) and its depth by
  `GL_ARM_shader_framebuffer_fetch_depth_stencil` (`gl_LastFragDepthARM`), in the shaders' ES
  texts ([SHADERS.md](SHADERS.md#the-opengl-es-column)). Only the coherent form is taken: each
  read sees every earlier primitive's write to its pixel, the draw's own included, so
  `rhi_cmd_local_read_barrier` stays a no-op and the order is Vulkan's after its by-region
  barrier; a driver with only the non-coherent forms is left without it. The Adreno 640 lists
  both coherent extensions (and `GL_QCOM_shader_framebuffer_fetch_noncoherent`, not taken). A
  start-up self-test on an 8 x 8 RGBA8 target with a D32F_S8 depth holds it: each pixel's own
  colour and depth written, two fullscreen triangles over each other in one draw each adding 1 to
  every channel by the colour read (2 above, or the second read missed the first write), the
  depth's float bits written out by the depth read; a texel apart, a program that does not link
  or an incomplete target turns it off with the first texel's values. The line: `rhi_gl: local
  read: on (...; self-test passed: ...)` or `rhi_gl: local read: off (<why>): the passes' own
  reads through snapshots and copies`. Mesa's llvmpipe reads `gl_LastFragDepthARM` as 0 when the
  depth test is off, so a pipeline whose shader reads the depth that way is drawn with the test
  on, ALWAYS and no write where it asks none (`GlPipeline.depthFetch`, `gl_cmd.c`
  `gl_want_raster`): the same draw. A bind group layout leaves its input-attachment slots out (the
  shader reads the attachment itself). With it the tile-based class takes the paths Vulkan takes
  there: the fog's depth read in the open pass (`fog_lut_local_ps`, the fog path `local`), DATE by
  the stencil bit's set-up (`date_stencil_ps`), the fx plan's destination reads in the open pass
  (`fx_local_ps`), and the late passes' default (the crack fill held into a paste pass, the glow's
  paste deferred, list 11's join). On llvmpipe as a tile-based vendor at 2x, the title's frame
  (`fx-title-0300`) took 30 passes against 33, 19.95 MB of colour loaded and 39.83 MB stored
  against 26.45 and 50.33, and 13.12 / 15.00 MB of depth and stencil loaded / stored against
  20.00 / 20.00. `ICO_RHI_GL_LOCAL_READ=0` (a release candidate's A/B) turns it off before the
  self-test; `rd_gles_local_ab` holds the pictures to the same bytes without it.
  `ICO_RHI_GL_LOCAL_READ=noncoherent` takes `GL_QCOM_shader_framebuffer_fetch_noncoherent`
  instead (the same shader texts): `GL_FRAMEBUFFER_FETCH_NONCOHERENT_QCOM` enabled for the run,
  `rhi_cmd_local_read_barrier` a `glFramebufferFetchBarrierQCOM` where Vulkan's by-region barrier
  is (a read of a sample touched earlier in the same pass is undefined until one, the Khronos
  registry's `QCOM_shader_framebuffer_fetch_noncoherent.txt`), and the self-test's two colour
  reads in two draws with a barrier before each; a driver without the extension keeps the local
  read off and names it (`rd_fog_gles_tiler_noncoherent`). Measured on the Pixel 4 XL (Adreno 640,
  a release candidate's runs): the title and the paused first room took no less GPU time a picture
  with it than with the coherent form, so the coherent form stays the default and this one stays
  behind its switch.
- The ES texts' rewrite, `ICO_RHI_GL_TEXT_FIX=fetch|mix|both` (a release candidate's A/B,
  `gl_es_fix.c`): before a text is compiled, `texelFetchOffset(s, P, lod, offset)` written as
  `texelFetch(s, (P) + (offset), lod)` and an integer `mix` by a bool vector as a function of the
  text's own selecting each component, the values the GLSL ES 3.20 specification gives either
  form (sections 8.9.2 and 8.3). A self-test that fails on a driver with the texts as written
  and passes with one of them names the construct that driver gets wrong; the first rewritten
  text and its counts are logged. `rd_gles_text_fix_ab` holds the pictures to the same bytes. On
  the Adreno 640 (Qualcomm's driver V@0490.0) the crack straight self-test failed with the texts
  as written at the same texel in every run and passed with `fetch` alone (not with `mix`): the
  constant-offset fetch is what that driver reads wrong. A module can ask for the fetch rewrite
  itself (`RhiShaderDesc.textFix`, `RHI_TEXT_FIX_FETCH`; each such text logged): the crack straight
  self-test makes its two modules again with it when it fails with the texts as written on OpenGL
  ES, and runs again (`rd_crack_straight.c` `csRefetch`; decided by the self-test on the device, not
  by the vendor); so do the self-tests of the box entries of the softening and the aura, whose texts
  load their taps at constant offsets: the fixed taps (`rd_a1x_form.c` `fmRefetch`, each entry that
  failed at a texel), the rows of the softening's box (`rd_aa0_rows.c` `arRefetch`), the aura's rows
  (`rd_aura_rows.c` `afrRefetch`) and the aura's alpha (`rd_aura_alpha.c` `aalRefetch`), each once,
  through `rd__refetch_module` (`rd_crack_straight.c`). On the Pixel 4 XL (Adreno 640) the fixed
  taps' self-test failed at texel 0 with `DF282CEF for 87639073`, the very bytes it gives on
  llvmpipe when the constant-offset fetches read the texel at P (`ICO_GL_FAKE_FETCH_OFFSET`). The tests' `ICO_GL_FAKE_FETCH_OFFSET=<name,...|*>` makes the named modules'
  remaining `texelFetchOffset` calls read the texel at P, the offset dropped, so the retry runs on
  the build host (`rd_gles_refetch_ab`).
- The tile extensions line: `rhi_gl: OpenGL ES tile extensions offered (N extensions in all):
  ...` names, yes or no, the extensions that would let a pass read its own colour, depth or
  stencil in place (the framebuffer fetch families), keep a pass in tile memory
  (`GL_QCOM_tiled_rendering`), view a depth-stencil's stencil (`GL_OES_texture_view`,
  `GL_EXT_texture_view`) or render multisampled into a single-sampled texture.
- The stencil read without a view. The shadow count's one draw reads SCENE's stencil as a
  texture (`RHI_ASPECT_STENCIL`); on OpenGL ES that takes a view of the depth-stencil storage
  (`GL_EXT_texture_view` or `GL_OES_texture_view`), which the Adreno 640's driver does not list,
  so its count took the seven stencil-tested draws, a full-size pass and its reduction. Without a
  view (or with one the driver refuses) the stencil is read through the texture itself: its
  `GL_DEPTH_STENCIL_TEXTURE_MODE` (core in OpenGL ES 3.1) is switched to `GL_STENCIL_INDEX` where
  a draw binds its stencil and back to `GL_DEPTH_COMPONENT` where a draw binds its depth, on the
  draw's own unit right before the draw (`gl_cmd.c gl_ds_mode`), held to a probe at the start
  (`gl_resource.c gl_stencil_mode_probe`). The line: `rhi_gl: stencil view: on by the texture's
  own mode (...)`. The renderer's shadow count compares its one draw with the seven draws byte
  for byte before taking it. A switch made at a pass's end instead, through another unit while
  the texture was still bound on the draw's unit, gave the next depth read other bytes on
  llvmpipe; the switch at the bind gives the view's bytes (`rd_gles_ab`'s three frames replayed
  without texture views: every target the same).
  The backend's own depth read through a draw puts the depth mode back first
  (`gl_ds_mode_depth`). `ICO_RHI_GL_STENCIL_MODE=0` keeps the seven draws (a release candidate's
  A/B).

## The draw clock on Vulkan

A release candidate's GPU clock of one picture's draws and pass boundaries (`port/rhi/vk/vk_dclock.c`;
OpenGL ES has the same clock, [OpenGL ES](#opengl-es)). The passes' line (`window: GPU
passes in order`) times each pass of the renderer whole; this one splits a pass into its loads,
its draws and its stores, and times the work between passes:

- One frame slot's use every 10 s, where the queue writes timestamps, gets a `vkCmdWriteTimestamp`
  at the bottom of the pipe before each render pass's begin (after the barriers the pass needs),
  after each of its draws and after its end, at most 384 a picture, in a query pool of the clock's
  own (`VKR_DC_MAX`). The pool is reset in the slot's first list and read when the slot is recycled
  (`rhi_wait_frame`), after the wait the recycle makes anyway: `vkGetQueryPoolResults` without the
  wait bit. A stamp not available then drops the picture (`draw clock: picture P dropped (K of N
  stamps not available at its frame slot's recycle; result R)`). Under a test's held submission
  (`vkr_test_hold_next_submit`) the read waits for the slot's next recycle: lavapipe's query read
  waits for its queue thread, which the held submission blocks.
- Only timestamps are recorded: the draws, their order and the barriers are as without the clock.
  The work is the same; its time is not, on a GPU that bins (below).
- A GPU that bins a pass runs its draws per bin, not in the stamps' order: each figure is the
  difference between two stamps, not a draw's own cost. Timestamps are ordered within one
  submission only (Vulkan, "Timestamp Queries"); a picture of two submissions (the scene's list
  and the present's) has one difference across them, the time before the present's pass.
- On a tile-based GPU the stamps change a binned pass's time, so a clocked picture is never a
  price. On the Pixel 4 XL (Adreno 640) the clock's own lines on a lamps bench frame give list 0's
  pass (102 draws) 19.1 to 22.3 ms and list 3's (30 draws) 18.1 to 20.9 ms, where the passes' line
  (`window: GPU passes in order`) gives the same frame's unclocked pictures 10.5 ms and 12.1 to
  13.7 ms for those passes; passes of 5 or 6 draws (the crack fill, the glow's paste) barely move.
  In those lines the whole of a big pass lands on its first draw, its B and E 0.00 to 0.02 ms: read
  as each stamp being written once a bin with the last bin's value kept, an inference from the
  numbers, not a documented behaviour. Read a pass's cost from the passes' line or a bench row, and
  the clock for the order of the work. The release candidate's one picture in 10 s still puts an
  outlier into about one bench picture in 30.
- On in a release candidate (`ICO_RC_TOOLS`); `ICO_RHI_VK_DRAW_CLOCK=0` turns it off; the tests'
  `ICO_VK_FAKE_DRAW_CLOCK=1` takes it on in any build at every slot use the clock is free for. At
  the device's start: `rhi_vk: draw clock: on (one picture every 10 s; at most 384 stamps a
  picture, read at its frame slot's recycle, never waited for; ICO_RHI_VK_DRAW_CLOCK=0 turns it
  off)`, or `draw clock: off (...)` with the reason.

The line: `rhi_vk: draw clock (one picture every 10 s; GPU stamps after each draw and at each
pass's begin and end, the differences in the recorded order, not the draws' own cost on a GPU that
bins): picture P, N draws in K passes, S ms between the first and the last stamp; the slowest
draws: pass J WxH draw I FS (C vertices x I, blend off|on|dual, depth test T write W) X ms; ...; by
fragment shader: FS N draws X ms; ...; by pass (...): pass J WxH c LS d LS N draws B/D/E ms; ...`.
A draw's figure is its stamp less the one before (a pass's first draw holds the pass's loads and
clears); per pass B is the time before its begin since the stamp before (the barriers, copies and
dispatches between passes), D its begin to its last draw, E its last draw to its end (its stores),
`-` without an end stamp; `c` and `d` the colour's and depth's load (`L` load, `C` clear, `X` don't
care, `N` none) and store (`S`, `X`, `N`), `-` without the attachment. The line names the 12
slowest draws, 10 shaders and 24 passes.

Test: `rhi_vk_draw_clock` ([TESTING_PROGRAMS_RHI.md](TESTING_PROGRAMS_RHI.md)).

## OpenGL 4.2

A driver that refuses the 4.3 core context (Mesa's crocus on Ivy Bridge offers 4.2 core) gets a
4.2 core request next (`gl_create_context`), and the 4.2 context is taken only when every feature
OpenGL 4.3 gave the backend is there as an extension (`s_gl42Needs`, `gl_device.c`
`gl_check_version`):

| extension | where the backend uses it |
| --- | --- |
| `GL_ARB_shader_storage_buffer_object` | the VU vertex shaders' stream, record and ring (bindings 16 + t, `gl_cmd.c`), the GLSL's `buffer` / `std430` blocks |
| `GL_ARB_vertex_attrib_binding` | the vertex formats apart from the buffers (`gl_pipeline.c`, `gl_cmd.c`) |
| `GL_ARB_texture_view` | the UINT view and the stencil view (`gl_resource.c`) |
| `GL_ARB_copy_image` | texture copies (`gl_cmd.c`) |
| `GL_ARB_invalidate_subdata` | framebuffer invalidation (`gl_cmd.c`) |
| `GL_ARB_framebuffer_no_attachments` | a pass without attachments (`gl_cmd.c`) |
| `GL_ARB_program_interface_query` | the vertex inputs' locations (`gl_pipeline.c`) |
| `GL_ARB_texture_storage_multisample` | multisampled textures (`gl_resource.c`) |
| `GL_ARB_ES3_compatibility` | `GL_MAX_ELEMENT_INDEX`, fixed-index restart off (`gl_device.c`) |
| `GL_KHR_debug` | labels and the debug output; its entry points are required by the loader |
| `GL_ARB_arrays_of_arrays` | the one array of arrays in the GLSL (`fx_blur4_ps`) |
| `GL_ARB_clip_control` | the clip origin and depth range (needed below 4.5 on any context) |
| `GL_ARB_buffer_storage` | persistent buffers (needed below 4.4 on any context) |

A 4.3 context without `GL_ARB_buffer_storage` is taken with a replacement
([OpenGL 4.3 without buffer storage](#opengl-43-without-buffer-storage)); the 4.2 table above
still requires it.

Optional on 4.2: `GL_ARB_stencil_texturing` (core in 4.3; crocus lacks it): without it
`RhiLimits.stencilView` is false and the shadow count takes the seven draws. Compute shaders are
not listed: the backend dispatches none (`computeStores` false). The loader's entry points keep
their names on 4.2 (these extensions name their functions without a suffix).

The shaders' text stays the table's `#version 430`; on a 4.2 context `rhi_create_shader` passes it
through `rhi_gl_glsl_for_version` (`gl_glsl.c`), which writes the first line as `#version 420`
followed by `#extension <name> : require` for each construct the text uses that GLSL 4.20 has only
from an extension: a storage block (`buffer`, `std430`), an array declared with two sizes
(`uint _182[6][6]` in `fx_blur4_ps`), `imageSize`, `textureQueryLevels` (the last two in no module
today). A `#version 450` text, which `tools/spirv_to_glsl.py` writes only for a module that asks a
texture for its sample count (none in the table; the RHI tests' `ps_depth_resolve` is one), is
written the same way with `GL_ARB_shader_texture_image_samples` for its `textureSamples`; a 4.2
driver without that extension refuses it as a 4.3 or 4.4 driver refuses the `#version 450` text.
The rest of the text is kept byte for byte. Every other construct of the translated
modules (`layout(binding)` on blocks and samplers, `std140`, images, `early_fragment_tests`,
`precise`, `gl_SampleID`, `textureGather`, `sampler2DMS`, the dual-source output's `index`) is
GLSL 4.20 or older. On 4.3 and later the function returns the text untouched (the same pointer,
the same bytes): nothing changes there, the same 4.3 core request first and the same shaders.

The lines (any build; the form llvmpipe held to 4.2 gives, the values in angle brackets the
driver's):

```
rhi_gl: no OpenGL 4.3 core context (<SDL's error>); asking for an OpenGL 4.2 core context
rhi_gl: driver: OpenGL version "4.2 (Core Profile) Mesa <version>", vendor "Mesa", renderer "llvmpipe (LLVM <version>, 256 bits)", GLSL "4.20"; context made: OpenGL 4.2 core (asked for 4.3 core, refused, then 4.2 core)
rhi_gl: OpenGL 4.2 context: taken from extensions: GL_ARB_shader_storage_buffer_object (storage buffers ...), ...; stencil texturing (GL_ARB_stencil_texturing, optional: without it the shadow count takes the seven draws) yes; the shaders' #version 430 is written as #version 420 with the extensions each one uses
rhi_gl: GLSL on the OpenGL 4.2 context: each shader's #version 430 written as #version 420 with an #extension line for each extension its text uses (the first, <name>: <its extensions, or none>)
```

On a 4.3 or later driver the `driver:` line ends `context made: OpenGL 4.6 core (asked for 4.3
core)`. A 4.2 driver without one of the extensions is refused, naming each:
`rhi_gl: OpenGL 4.2 context: refused: the driver lacks N of the extensions the game takes there in
place of OpenGL 4.3: GL_ARB_... (...); it offers <GL_VERSION> (<GL_RENDERER>)`. Below 4.2, or with
no core context at all, the backend makes a context of the driver's own choosing only to log
`rhi_gl: the driver's OpenGL (a context of its own choosing, made only to read this): version
"4.0.0 - Build ...", vendor "...", renderer "..."; the game needs OpenGL 4.3 core, or 4.2 core with
the extensions docs/port/BACKENDS.md lists`, then destroys it. An entry point the driver does not
give is named by the loader (`rhi_gl: the driver has no glName (OpenGL 4.3 core; on a 4.2 context
its extension)`, each one, the first 8), and the version check still runs to name the extension.

`ICO_GL_EXPECT_CONTEXT=4.2` (tests only, [TESTING.md](TESTING.md)) ends the process with exit
code 3 unless the context made is OpenGL 4.2 reached after the 4.3 request was refused (`=4.3`:
a 4.3 context at the first request), so a test held to a 4.2 driver fails instead of skipping.

## The texture uploads' form

An upload into a texture (`rhi_cmd_copy_buffer_to_texture`) takes its bytes in one of two forms
that give the same texels: the upload buffer bound as the pixel unpack buffer, or the buffer's bytes
handed over as client memory with no unpack buffer bound (the core profile forbids client memory for
vertices and indices, not for `glTexSubImage2D`, which has read the bytes when it returns).
`port/rhi/gl/gl_upload.c` chooses by timing, never by a device's name.

Through a virtual graphics device (Mesa's virgl, ChromeOS's Linux environment) an upload from the
unpack buffer waits for the work queued before it on the other side. On a two-core Chromebook on
desktop OpenGL 4.3 a call took about 6 to 14 ms: 17 uploads a picture left the title at 4.8 pictures
a second in the Original preset, and a preset change took 12 to 15.7 s. The window route's fill
test, whose 16 uploads of 64x64 texels come from client memory, took 2.69 ms for them on that machine
and API, 0.17 ms a call. In the project's replica of that environment (OpenGL 4.3, a software host)
the title's two textures took 24 ms a picture from the unpack buffer and 2.3 ms from client memory,
an area change of 85 textures 460 and 60 ms; with nothing queued the two forms cost the same there
(0.005 and 0.004 ms a call), so only the pictures the game draws tell them apart.

- Desktop OpenGL, at the device's start (`gl_upload_start`): a 32x32 texture is uploaded five times
  in each form out of a 4 MB buffer (the size of the renderer's first upload ring, so a driver that
  reads back or maps the whole buffer at each call is timed doing so), fresh bytes sent before each,
  the first of each not counted. Three are always counted, the fourth only within 250 ms. The least
  counted call of each form decides: a driver that waits at every call has no short one, and a call
  held up by something else says nothing. Client memory is kept where the unpack buffer's figure is
  1 ms or more and client memory's under half of it (`gl_upload.h` `gl_upload_start_client`);
  elsewhere nothing changes. That finds a driver that waits at every call, not one that waits for
  queued work. The line: `rhi_gl: texture uploads on OpenGL: at the start, from the
  upload buffer M ms, from client memory N ms a call (the least of 4 of each, 32x32 texels): client
  memory kept (this driver waits at each upload from the buffer)`, or `...: the upload buffer kept`,
  with `; watched in play` where the next point applies.
- In play, on OpenGL ES and on desktop OpenGL without buffer storage (`gl_upload.h` `GlUploadWatch`):
  the uploads are timed all through the run in the form kept, and no verdict is the last. A sample is
  one picture's calls, or 8 of them where a picture makes many, and its figure the mean call. When a
  picture's uploads cost 1 ms or more, a trial begins for one of two reasons:
  - two samples in a row whose call costs over twice what the other form's last did, or with the other
    form not timed yet;
  - the other form's figure is old. Each trial in a row that changes nothing doubles this wait, up to
    16 times. A change of form begins it again, from the third change on doubled once more each time.

  Neither begins one before the kept form's uploads have taken 10 times what the last trial's took, so
  all trials but the last take a tenth of the uploads' time at most.

  In a trial the forms take turns inside each picture, size by size, and which one begins alternates
  from picture to picture. After 7 samples the other form is kept if all its samples together cost
  under half of the kept form's without its dearest one, and those are worth 1 ms a picture or more.
  Else the kept form stays and the watch goes on.
  - What a form costs decides, not its usual call. With the buffer at a steady 0.6 ms a call and client
    memory at 0.1 but 17 ms more in 30 % of the pictures, a vote of the samples (6 of 7) chose client
    memory again and again: 22 % of the pictures over 8 ms and 3.6 times the buffer's time in ten
    minutes of made-up pictures. Now a wait seen once keeps the form out and one seen twice makes the
    watch leave it: 0.14 % and 1.02 times at most (`rhi_gl_upload` holds the rates for waits in 0 to
    100 % of the pictures). One call held up by something else causes no change, whichever
    form it hits.
  - Why old figures are not believed: on a Chromebook on OpenGL ES (virgl) a trial of 64 uploads made
    while the start-up checks drew said 14.121 against 16.990 ms a call. That was the run's only
    trial, and the title's 2 uploads a picture then took 28 ms for 88 minutes; the next start's trial
    said 0.620 against 0.167 ms. A figure of 17 ms would hold off every trial that waits for a
    dearer call.
  - The renderer's start-up checks are left out (`port/rhi/rhi_checks.h`, said by
    `rd_start_checks.c` around the outermost check, at the start and after a display change): the
    driver compiles there and its queue is full. Their uploads take the form kept, and what was
    measured before a check is forgotten at the first upload after it, but not desktop's figure
    from the device's start.
  - The mean, not the least or the middle call: the first call of a picture pays for the ones after
    it. A form's time is the whole upload's: where the buffer keeps a copy in memory, sending the
    bytes to it counts too.
  - A wait the first upload of a picture has in either form (a texture still in use) falls on each
    form in turn, and nothing moves.
  - A driver whose pictures upload for under 1 ms begins no trial in play, and an area change of 60 to
    120 textures is enough to decide by itself.
  - The lines, for the first 32 trials and every 100th, and for every change of form (the first 32,
    then every 100th): `rhi_gl: texture uploads on OpenGL ES: a picture's uploads from F cost M ms a
    call at present P, WHY: the two forms are measured` and `...: in play, from the upload buffer M
    ms, from client memory N ms a call (the mean of 7 samples, J and K calls,
    presents P to Q, trial T; the samples B/C B/C ...): ... kept`, B and C each sample's mean
    call in ms from the buffer and from client memory.
  - Every 10 s with an upload in them, on both APIs (`gl_upload_tally.h`): `rhi_gl: texture uploads on
    OpenGL ES: 214 in 11 of 412 pictures: from the upload buffer 34 calls, 2176 KB, 310.2 ms, longest
    21.0; from client memory 180 calls, 11520 KB, 25.4 ms, longest 1.1; the dearest picture 88.0 ms;
    the dearest textures: NAME WxH N calls, K KB, T ms; ... (four); client memory kept, 2 trials and 1
    changes so far`, and with uploads of the start-up checks in it, how many and how long. A call's
    time is the whole upload's: the bytes sent to the buffer where it keeps a copy, and on OpenGL ES
    the texture's other storage. A texture's name is the game's.
- Client memory needs an upload buffer the CPU may read: the copy in memory where there is no
  buffer storage, whose texture bytes are then not sent to the GPU's buffer either; with
  buffer storage the upload buffers are mapped readable too (`GL_MAP_READ_BIT`), only where the
  start chose client memory.
- OpenGL ES times nothing at the start and keeps the upload buffer there: `rhi_gl: texture uploads on
  OpenGL ES: the upload buffer kept at the start; watched in play (...)`. Its first trial is made of
  the first uploads after the start-up checks (and after those of a display change), whatever they
  cost, and leaves out each form's dearest sample, so one call held up does not decide it either way.
  Block formats and odd row pitches keep the unpack buffer. By device:
  - No `GL_EXT_buffer_storage` (virgl): the buffers' copies in memory are the other form, as on desktop.
  - With it (the Adreno 640): the other form reads the buffers' mapping, which is asked for writing
    alone, so only a trial and a form a trial chose read it. Its single trials said 0.05
    to 2.1 ms a call from the buffer and 0.06 to 0.12 from client memory, now the one form kept and
    now the other; a picture's uploads took under 1 ms in play in either.
  - A device with one of the [replacements](#opengl-es) for noperspective varyings or vertex storage
    blocks keeps the upload buffer for the run and tries nothing (`not
    measured`).
- Tests: `rhi_gl_upload` (the rules on made-up times), `rd_upload_form_ab` and
  `rd_upload_form_storage_ab` (the same pictures from both forms, `ICO_GL_FAKE_UPLOAD_MS`),
  `rd_upload_trial_ab` and `rd_gles_ab_upload` (the trials), `rd_upload_queue_gl`,
  `rd_upload_queue_gles` and `rd_upload_queue_storage_gles` (a buffer upload
  made to wait for what was drawn before it: the watch moves to client memory) and
  `rd_upload_queue_none_gl` and `rd_upload_queue_none_gles` (no wait: no change),
  `rd_upload_queue_checks_gles` (the waits in a start-up check: no trial until it is over),
  `rd_upload_queue_send_gles` (only the sending takes long: it counts). In the replica the game chose for itself: the start showed no wait and the
  trials in the start's checks changed nothing, the first pictures of play did (3.358 against 0.020
  ms a call, 7 of 7 samples, by present 117), and from there the title's uploads took 2.2 ms a
  picture and the 122 textures after a movie 37 ms. It has not run on a Chromebook.

## OpenGL 4.3 without buffer storage

`GL_ARB_buffer_storage` (core in 4.4) gives the backend its persistently mapped upload and
read-back buffers. A 4.3 context that does not list it is not refused (a 4.2 context still
is, by its table: [OpenGL 4.2](#opengl-42)): the start takes the
buffers' CPU copies, the replacement OpenGL ES takes without `GL_EXT_buffer_storage`
(`gl_check_version` calls `gl_es_fall_start(GL_ES_FALL_BUFFER_COPIES)`; [OpenGL ES](#opengl-es),
Replacements, "buffer storage": the same code, the same bytes), and the null binding's buffer is
made with `glBufferData`. The lines, with `OpenGL` where the ES profile says `OpenGL ES`:

```
rhi_gl: OpenGL replacement: buffer storage: no GL_ARB_buffer_storage, so no persistently mapped buffers: each upload and read-back buffer keeps a copy in memory, ...
rhi_gl: OpenGL replacement ran: the first written range sent from a buffer's copy: <n> bytes of a buffer of <size>
```

`GL_ARB_clip_control` (core in 4.5) stays required below 4.5, as on OpenGL ES (its replacement was
measured and not taken); a context without it is refused with `rhi_gl: OpenGL 4.3 context:
refused: the driver lacks GL_ARB_clip_control (...)` and the failed-start box says `the graphics
driver offers OpenGL 4.3 without an addition the game needs there (clip control; the log names
it)`.

The driver this is for is Mesa's virgl in a virtual machine whose host renders with OpenGL ES, as
ChromeOS's Linux development environment does ([ChromeOS](#chromeos)).

Tests (llvmpipe held to 4.3 with `MESA_GL_VERSION_OVERRIDE=4.3`, since its own 4.5 has the storage
in core, and the extension hidden from the backend's list with `ICO_GL_FAKE_NO_EXT`; each must
print the `ran` line, none skips): `rhi_gl_gl43_buffer_copies` (every RHI cell),
`rhi_gl_gl43_no_clip_control` (the refusal and its line, exit 77) and
`rd_layout_gl43_buffer_copies`, `rd_interp_gl43_buffer_copies`, `rd_fog_gl43_buffer_copies`
(`port/render/rd_gl43.cmake`; the twins' own picture checks against the same references).

## ChromeOS

The Linux x86-64 package runs in ChromeOS's Linux development environment: a Debian system in a
virtual machine (crosvm), its windows through the Wayland proxy sommelier (X11 programs through
Xwayland), its graphics through virtio-gpu and virglrenderer. One player has run it (issue 243:
an ASUS Chromebook CX15, a 2-core Celeron N4500, Debian 13 with Mesa 25.0.7): Linux had no
graphics chip in use, so Vulkan's only device was llvmpipe and OpenGL's renderer too, at 2 to 4
pictures a second at Original. The rest is read from the platform's sources, each named.

| Need | What the environment offers | Source |
|---|---|---|
| glibc 2.35 or newer (`tools/package_linux.sh` `glibc_floor`, [BUILDING.md](../BUILDING.md#the-linux-packages-system-floor)) | Debian 13 (glibc 2.41) where Linux was first set up on ChromeOS 147 or later, which installs the container-less image built from `trixie`; an older container stays Debian 12 (2.36), which the packages load on, or Debian 11 (2.31), which they do not | [ChromeOS developer news](https://developers.google.com/chromeos/app-development/develop/news), `vm_tools/baguette_image/src/build.sh` in [platform2](https://chromium.googlesource.com/chromiumos/platform2/), [packages.debian.org](https://packages.debian.org/trixie/libc6) |
| Vulkan, else OpenGL | No Vulkan on a graphics chip documented for this environment (Venus is given to the virtual machine only under a board's `crosvm-vulkan` build flag; Google names the Steam-capable Chromebooks), but Mesa's llvmpipe Vulkan device is installed (issue 243's logs). Automatic passes over it and tries OpenGL, then OpenGL ES, for a graphics chip ([the order](#the-window-and-the-order-the-backends-are-tried-in)) | `vm_tools/concierge/termina_vm.cc` in platform2, [Venus on ChromeOS](https://chromeos.dev/en/posts/improving-vulkan-availability-with-venus) |
| OpenGL 4.3 core, or 4.2 with its extensions | The host renderer is OpenGL ES (crosvm's `gles` defaults to true; only the Steam environment turns it off), where virglrenderer raises the guest's GLSL level to 4.30 when the host has tessellation, geometry shaders, `gpu_shader5`, separate shader objects and compute, and never higher: OpenGL 4.3 core at most, OpenGL ES 3.2 | `vrend_fill_caps_glsl_version` in `src/vrend/vrend_renderer.c` of [virglrenderer](https://chromium.googlesource.com/chromiumos/third_party/virglrenderer/), `devices/src/virtio/gpu/parameters.rs` of [crosvm](https://chromium.googlesource.com/crosvm/crosvm/), `vm_tools/concierge/vm_builder.cc` in platform2 |
| `GL_ARB_clip_control` | From the host's `GL_EXT_clip_control` | the `clip_control` row of virglrenderer's feature table |
| `GL_ARB_buffer_storage` | From the host's `GL_EXT_buffer_storage`, only when the host can map the buffers into the guest (a Mesa Intel or AMD host, no external blobs, and a guest kernel with coherent blob resources); else absent: the CPU copies above | `VIRGL_CAP_ARB_BUFFER_STORAGE` in `vrend_renderer.c`, `PIPE_CAP_BUFFER_MAP_PERSISTENT_COHERENT` in Mesa's `src/gallium/drivers/virgl/virgl_screen.c` |
| Dual-source blending (optional) | From the host's `GL_EXT_blend_func_extended`; without it `GL_MAX_DUAL_SOURCE_DRAW_BUFFERS` is 0 and the renderer takes its path without it | the `dual_src_blend` row, `max_dual_source_render_targets` |
| Program binaries (optional, the program cache) | One format where Mesa's disk cache is on, which virgl creates | `st_extensions.c`, `virgl_screen.c` in Mesa |
| A window | Xwayland with glamor where the virtual machine has a render node; sommelier maps X11 full screen to the Wayland call and offers relative pointer and pointer constraints | `cros-sommelier/sommelier-x@.service` in [cros-container-guest-tools](https://chromium.googlesource.com/chromiumos/containers/cros-container-guest-tools/), `vm_tools/sommelier/sommelier.cc` |
| Sound through PipeWire or PulseAudio | PipeWire with its PulseAudio server in a new install; PulseAudio in older containers | `vm_tools/baguette_image/src/setup_in_guest.sh`, `cros-pipe-config` |
| Controllers | sommelier's gamepad bridge is a build option that is off by default; otherwise a USB device shared to Linux in ChromeOS's settings. Bluetooth is not passed on | `vm_tools/sommelier/meson_options.txt`, `gaming.md`, the [containers FAQ](https://www.chromium.org/chromium-os/developer-library/guides/containers/containers-and-vms/) |
| The AppImage's FUSE library | Not installed (no `libfuse2`; Debian 13 has only `libfuse2t64`, not in the image's list): the tar.gz is the package for ChromeOS | `cros-guest-tools/BUILD`, `setup_in_guest.sh` |
| Memory: a 40 MB arena pinned at `ICO_ARENA_PIN_BASE`, an 80 MB fiber pool reserved without commit (`arena.h`, `fiber.h`) | The virtual machine gets the host's memory less 1 GB on a 4 GB or larger Chromebook, with a balloon | `vm_tools/concierge/vm_util.cc` |
| Processors: no count assumed (the pipeline builds use one thread less than the count, at least one: `vkr_pipe_threads_for`; `ico_thread_cpu_count`) | As many virtual processors as the host has online | `vm_tools/concierge/service.cc` |

A Chromebook whose OpenGL the game refuses goes on with OpenGL ES by itself (Automatic's last
resort on Linux, [the order](#the-window-and-the-order-the-backends-are-tried-in)).

Two causes of a Linux with no graphics chip in use have been reported there, neither seen by
the project on a device: no `/dev/dri` at all (the virtual machine was not given the GPU:
`chrome://flags#crostini-gpu-support`, off by default in Chromium's `ash_features.cc`), and a
`/dev/dri/renderD128` owned by group `render` that the user is not in (Chrome's user creation in
`crostini_manager.cc` adds no such group; one report with the same Debian and Mesa as issue
243's logs got the graphics chip with `sudo usermod -aG render $USER` and Linux started anew, which X11 needs
since the X bridge looks for the device node only when Linux starts:
`cros-sommelier/sommelier-x@.service`). From ChromeOS 147 the new container-less Linux lists
graphics acceleration as not supported: it may still work but will not be fixed
([ChromeOS developer news](https://developers.google.com/chromeos/app-development/develop/news)).
`gpu_access_linux.c` tells these apart on every Linux start
([PLATFORM.md](PLATFORM.md#graphics-device-access-on-linux)). For the first the start's notice
gives the steps; for the second the game takes a way of its own to the device, with nothing asked
of the player: a window bridge program of its own told to use the primary node, through which
OpenGL and OpenGL ES draw unchanged, accepted by a start-up check and otherwise left alone
([PLATFORM.md](PLATFORM.md#the-games-own-way-to-the-graphics-chip-on-chromeoss-linux)). With it
in use Automatic starts on the API the check accepted (OpenGL ES first: ChromeOS's side of the
virtual device is OpenGL ES; OpenGL when OpenGL ES's requirements are not met there). In Chromium's current source, `CrostiniManager::StartTerminaVm` asks for the
GPU (`set_enable_gpu`) only when `kCrostiniGpuSupport` is on, the feature is
`FEATURE_DISABLED_BY_DEFAULT`, and the current `login_manager/chrome_setup.cc` has no per-board
override for `virtio_gpu` boards (a COS mirror's copy still shows one); with it on, concierge
gives the container-less VM virgl and, on boards built with `vulkan` (dedede's Jasper Lake is),
Venus (`vm_tools/concierge/termina_vm.cc`, `vm_builder.cc`). Both steps are the player's: the
game runs no command for either cause.

The Android package is `arm64-v8a` only and does not install on an x86-64 Chromebook; Google's
guidance is that 64-bit ARM code is not translated on every Chromebook
([device support](https://developer.android.com/topic/arc/device-support)).
## The video driver

SDL's video system is started in one place, `ico_video_start` (`port/platform/video_start.c`,
`video_start.h`), for the game's window (`ico_window_open` in `window_host.c`, also when Options > Graphics > Apply
opens the window again), the disc picker's dialog (`pick_iso_sdl`) and the data progress window
(`progress_ui_open`, both `main_host.c`). The OpenGL library's own headless start
(`port/rhi/gl/gl_device.c` (`gl_make_own_window`)) is the tests' and tools' alone: it names SDL's
offscreen driver itself and runs only while no video system is up.

**The cause it answers.** SDL takes a video driver by name from the `SDL_VIDEO_DRIVER` hint, which
the environment sets: `SDL_VIDEO_DRIVER`, or SDL 2's `SDL_VIDEODRIVER`, which SDL 3 still reads
(`SDL_hints.c` (`GetHintEnvironmentVariable`)) and which Wayland desktops often export as
`wayland`. With a name in force, `SDL_VideoInit` (`SDL_video.c`) walks only the drivers of that
name (a comma-separated list is gone through in its order) and, when none starts, fails with
`<name> not available` without trying another. A library built without the Wayland driver, or a
session whose Wayland display cannot be opened, then opened no window at all.

**The rule.**

1. A driver asked for by name (either variable, or the hint) is taken as asked.
2. With nothing asked for, Linux x86-64 starts with the order `x11,wayland`
   (`ico_video_start_default_order`): X11, which on a Wayland desktop is XWayland, and Wayland when
   X11 opens no display. Every other system (Linux arm64 among them) takes SDL's own choice. SDL's
   own choice on Linux is its Wayland driver first when the compositor has the `wp_fifo_manager_v1`
   protocol, else X11, then Wayland (`SDL_video.c` `bootstrap[]`: `Wayland_preferred_bootstrap`,
   `X11_bootstrap`, `Wayland_bootstrap`; `SDL_waylandvideo.c` (`Wayland_IsPreferred`)). The x86-64
   order keeps desktops on the window system this build's window modes and pacing were checked on;
   the list below says what a Wayland desktop has yet to confirm. The order is set at SDL's
   default hint priority, which the environment outranks, and the hint is reset once SDL has read
   it, so it is never taken for a request by a later start.
   On ChromeOS's Linux environment (`gpu_access_linux.c`'s ChromeOS marks: issue 243) the order is
   `wayland,x11` instead ([below](#chromeos-wayland-first)). A start that ended while opening the
   display moves the order for the next start ([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#starts-that-end-before-their-first-picture)):
   both drivers tested in a process of their own after one end, the other driver first after two.
3. When the start fails and a name was in force (the player's, or the order of 2), the request is
   dropped for the process (both variables unset in SDL's copy of the environment and in the
   process's own, the hint reset) and SDL's own choice is tried once.
4. When that fails too, `ico_video_start_failure` holds the sentence the failed start's box and
   the report take ([below](#when-no-backend-starts)).

The lines, each once a start:

```
window: video: SDL's x11 video driver, from this build's order "x11,wayland" (nothing asked for by name; SDL_VIDEODRIVER in the environment names another)
window: video: SDL's wayland video driver, as "wayland" asked for by SDL_VIDEODRIVER in the environment
window: video: SDL's "wayland" video driver, asked for by SDL_VIDEODRIVER in the environment, did not start (wayland not available); trying again with SDL's own choice
window: video: the display opened with SDL's x11 video driver instead; the request for "wayland" is dropped for this run
window: video: this build's order "x11,wayland" opened no display (x11,wayland not available); trying again with SDL's own choice
window: video: No display could be opened (asked for: wayland: wayland not available; then tried: wayland, x11: No available video device)
```

The driver in use is also in `window: video driver D; screensaver and idle sleep ...` and in the
swapchain line.

**The Linux library.** `tools/fetch_deps.sh` builds SDL with the X11 and the Wayland drivers on
both architectures (KMSDRM too on arm64), each loaded with `dlopen` (`libX11.so.6`,
`libwayland-client.so.0`, `libwayland-egl.so.1`, `libwayland-cursor.so.0`, `libxkbcommon.so.0`,
`libdecor-0.so.0`), so `libSDL3.so.0` needs `libc` and `libm` alone and runs on a system with
either window system or both; the script and `tools/package_linux.sh` stop when a driver is missing
or linked in ([BUILDING.md](../BUILDING.md#toolchains-toolsfetch_toolchainsh)).

**What depends on the driver**, and where each stands on Wayland. "Read" is by the code and SDL's
source; none of it was run on a Wayland desktop from this repository's hosts, which have no
compositor (the tests run on SDL's dummy and offscreen drivers).

A player whose environment lists both names with Wayland first (`SDL_VIDEODRIVER=wayland,x11`, a
common setting) is on this unconfirmed path too: a library without the Wayland driver ends that
request on X11, this one on Wayland. The troubleshooting guide tells such a player how to have X11.

| place | on Wayland | standing |
| --- | --- | --- |
| Borderless (`window_video.c` (`on_wayland`, `ico_window_video_mode`, `ico_window_video_refit`)) | a frameless maximised window: a client cannot place its window | handled in code; a compositor's answer to maximise without a frame is the desktop's to show (`window: borderless on Wayland: maximised without a frame`, then the `window: mode` line) |
| Fullscreen (`ico_window_video_desktop_mode`) | SDL's Wayland driver changes no display mode (it emulates one by scaling the surface); the desktop's own mode, which is what the port asks for, is a fullscreen surface at the display's size | handled: the `window: mode` line says `desktop fullscreen` or what the window became |
| Windowed position (`remember_rect`) | a client reads and sets no position | the size comes back, the place is the compositor's |
| The window's frame | drawn by the compositor (`zxdg_decoration_manager_v1`), else by libdecor when the system has it (GNOME) | SDL's; without either a windowed window has no title bar. The log's `window: frame:` line says which the session has (`win_frame.h`); ChromeOS: [below](#the-windows-frame-on-chromeos) |
| Pixel size and scale (`SDL_WINDOW_HIGH_PIXEL_DENSITY`, `SDL_GetWindowSizeInPixels`, `SDL_GetWindowDisplayScale`) | fractional scales through `wp_fractional_scale_v1` and `wp_viewporter` | the port reads pixels from SDL everywhere and the swapchain takes the window's pixel size when the surface names no extent (`vk_swapchain.c`, `currentExtent` of `UINT32_MAX`, which is what Mesa's Wayland surfaces report); a fractional scale's picture is the desktop's to show |
| Vulkan surface (`vk_device.c`: `SDL_Vulkan_GetInstanceExtensions`, `SDL_Vulkan_CreateSurface`) | `VK_KHR_wayland_surface` (`SDL_waylandvulkan.c`) | driver-neutral in the port: nothing names an X11 or Wayland extension |
| Present modes and pacing | the driver's Wayland surface offers its own modes; FIFO waits on the compositor's frame callbacks | the mode choice (`vk_present_mode.c`) reads what is offered. A window the compositor does not show gets no frame callback, so a FIFO present can wait without end on a compositor without `wp_fifo_manager_v1`: the port presents nothing while SDL reports the window minimised, hidden or occluded (`window_present.c` (`window_off_screen`); SDL sets occluded from `xdg_toplevel`'s suspended state), and a present already waiting falls to the GPU hang limit. This is the main reason X11 stays first on x86-64 |
| The vblank clock ([DISPLAY.md](DISPLAY.md#the-vblank-clock)) | none | the same as X11: only Windows has one (`display_clock_none.c`), so Linux pacing does not change with the driver |
| OpenGL and OpenGL ES windows (`window_host.c` (`window_flags`), `window_gles.c`, `gl_device.c`) | EGL (X11: GLX for OpenGL, EGL for OpenGL ES through `SDL_HINT_OPENGL_ES_DRIVER`) | SDL's; the OpenGL compile thread's hidden window with a context of its own (`gl_make_own_window` is not that path: the thread shares the game's video system) was run on X11 (`gl_compile_hold_*`) and on the offscreen driver's EGL only |
| Sleep and screen lock (`SDL_DisableScreenSaver`) | D-Bus first (the portal or `org.freedesktop.ScreenSaver`), `zwp_idle_inhibit_manager_v1` on the window | SDL's; the `window: video driver` line says which driver took it |
| The window's icon (`app_icon_window.c`) | `xdg_toplevel_icon_v1`, on compositors that have it | [APP_ICON.md](APP_ICON.md#applying-the-icon) |
| The desktop entry's match (`desktop_entry.h`) | the window's `app_id` is the app id (`com.defnf.icopc`; on ChromeOS the entry's own id) | [APP_ICON.md](APP_ICON.md#the-applications-menu) |
| gamescope (the Steam Deck's Game Mode) | gamescope gives its games an X server | unchanged: x86-64 starts on X11 there |

### ChromeOS: Wayland first

On ChromeOS's Linux environment the game asks SDL for `wayland,x11` (`start_guard.c`
(`start_guard_base_order`); the line `window: video: ChromeOS: Wayland first (...)`), where every
other Linux x86-64 system keeps `x11,wayland`. It asks for no right and changes no setting: the
order is SDL's default-priority hint as in rule 2, which the player's `SDL_VIDEODRIVER` still
outranks, and the died-start rule above still turns it either way. Where a Wayland window would
have no title bar, X11 goes first there too, when it answers ([below](#the-windows-frame-on-chromeos)).

**Why.** Issue 243's three dud starts on a Chromebook (the first with `#crostini-gpu-support` on,
the next two after the player restarted ChromeOS, the setting's state then not stated) end inside
SDL's X11 start-up: the log stops
after SDL's `SDL revision` line, where a healthy start of the same machine prints `window: video:
SDL's x11 video driver ...` next. ChromeOS's own window bridge is a Wayland compositor: sommelier
serves Wayland clients itself on `wayland-0` and runs Xwayland for X11 clients behind it, started
with sommelier, not on a client's first connection
([`sommelier.cc`](https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/vm_tools/sommelier/sommelier.cc),
`sl_spawn_xwayland`; [`sommelier-x@.service`](https://chromium.googlesource.com/chromiumos/containers/cros-container-guest-tools/+/HEAD/cros-sommelier/sommelier-x@.service)),
and ChromeOS sets `XDG_SESSION_TYPE=wayland` for the session
([`cros-garcon.service`](https://chromium.googlesource.com/chromiumos/containers/cros-container-guest-tools/+/HEAD/cros-garcon/cros-garcon.service),
[`10-baguette-envs.sh`](https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/vm_tools/baguette_image/src/data/etc/profile.d/10-baguette-envs.sh)).
An X11 program has one more process in its path that can fail on its own: sommelier's
`sl_handle_sigchld` exits on an Xwayland that ends with a status (systemd starts it again) but
only forgets one that a signal ended, running on with no X server and no line. ChromeOS sets no
`SDL_VIDEODRIVER` (none in cros-container-guest-tools or platform2's `vm_tools`), so SDL's
choice and this build's order decide.

**What a Wayland client gets there** (read in the sources; not run on a Chromebook):

- sommelier offers `wl_drm` and, with `--enable-linux-dmabuf` (both of ChromeOS's sommelier units
  pass it), `zwp_linux_dmabuf_v1` up to version 4, when the host compositor offers dmabuf;
  `wl_drm` names the virtio-gpu render node it found by driver name (`virtgpu_channel.cc`
  `open_virtgpu`, `compositor/sommelier-drm.cc`).
- Mesa's EGL on Wayland takes the render node from dmabuf feedback (version 4) or `wl_drm`; with
  neither, `eglInitialize` falls back to its software path presenting through `wl_shm`
  ([`platform_wayland.c`](https://gitlab.freedesktop.org/mesa/mesa/-/blob/mesa-25.0.7/src/egl/drivers/dri2/platform_wayland.c)
  `dri2_initialize_wayland_drm_extensions`; [`eglapi.c`](https://gitlab.freedesktop.org/mesa/mesa/-/blob/mesa-25.0.7/src/egl/main/eglapi.c)).
  So virgl's OpenGL on Wayland draws with the graphics chip where sommelier offers those.
- Mesa's Vulkan WSI binds only `zwp_linux_dmabuf_v1` (3 or later) for a hardware driver such as
  Venus, and fails the surface without it; `wl_shm` is for the processor drivers (lavapipe)
  ([`wsi_common_wayland.c`](https://gitlab.freedesktop.org/mesa/mesa/-/blob/mesa-25.0.7/src/vulkan/wsi/wsi_common_wayland.c)).
- sommelier offers no `wp_presentation` and no `wp_fifo_manager_v1`; frame callbacks are passed
  through. The FIFO wait the table above names stays the GPU hang limit's.

#### The window's frame on ChromeOS

A Linux program's Wayland window has no title bar there, its X11 window has the system's. Read in
the sources at HEAD, and seen by a player whose windowed window could not be moved (issue 243):

- ChromeOS's compositor has xdg-decoration and draws the frame of a window that asks for it; one
  that does not ask gets none
  ([`server.cc`](https://chromium.googlesource.com/chromium/src/+/HEAD/components/exo/wayland/server.cc),
  [`xdg_shell.cc`](https://chromium.googlesource.com/chromium/src/+/HEAD/components/exo/wayland/xdg_shell.cc)
  `WaylandXdgToplevelDecoration`).
- sommelier does not pass it on. `sl_registry_handler` makes a global for its clients out of each
  of ChromeOS's that it knows by name, and xdg-decoration is not one of them. ChromeOS's own way,
  `zaura_surface.set_frame`, it keeps for itself: its clients see a `gtk_shell1`, which has no
  request for a frame
  ([`sommelier.cc`](https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/vm_tools/sommelier/sommelier.cc),
  [`sommelier-gtk-shell.cc`](https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/vm_tools/sommelier/sommelier-gtk-shell.cc)).
  SDL asks wherever the protocol is offered (`SDL_waylandvideo.c` `handle_registry_global`); there
  it has nothing to ask.
- SDL's way without the protocol, libdecor, is not in Debian's image, and the game ships none.
- For an X11 window sommelier is the window manager and asks ChromeOS for the frame itself
  ([`sommelier-window.cc`](https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/vm_tools/sommelier/sommelier-window.cc)
  `sl_window_update`).

So the game reads the session's list of globals before the order of the window systems is settled
(`win_frame.c`; the log's `window: frame:` line). Where it holds no xdg-decoration, no libdecor
draws a frame, the graphics device's render node does not open (the processor draws then on either),
and the X display answers its connection setup, the order is `x11,wayland`; the rule about died
starts goes by that order then. Where the render node opens Wayland stays first: the chip is
reached there, and whether the session's X server hands it on is not known beforehand. An X server that has ended, the case under "Why" above,
does not answer, and Wayland stays first. The price of the X11 window is sharpness: ChromeOS gives an
X11 program its screen in scaled units (1664x939 on issue 243's Chromebook) and enlarges the window's
picture, where a Wayland window has the display's own pixels, so the picture can look a little softer.
A start on the game's own way to the graphics chip opens
a Wayland window, without a title bar; its X11 form is built and held out ([PLATFORM.md](PLATFORM.md#the-games-own-way-to-the-graphics-chip-on-chromeoss-linux)).

**Where X11 first came from.** Rule 2's `x11,wayland` came with the build's Wayland driver (issue
244, `video_start.c`): this build's window modes and pacing were checked on X11 and the Wayland
path shipped unconfirmed (the table above). The ChromeOS exception is tied to ChromeOS's marks
only; every other desktop keeps X11 first.

**The harness.** The game ran on Wayland under a headless Weston 14.0.2 in a Debian 13 guest
(Mesa 25.0.7, lavapipe and llvmpipe), started with `SDL_VIDEODRIVER=wayland,x11` (ChromeOS's
order; the ChromeOS marks are files under `/` and cannot be faked without a switch in the code):
Vulkan from the title into play through the opening scene (stage 41, then 3; 30 game frames a
second), OpenGL the same (stage 45), Vulkan fullscreen at the output's 1664x939 with the
advertisement film; each closed by SIGTERM as `the quit came from a signal`. Seen on Wayland: the
OpenGL window's size read once as 1x1 right after the start (`rhi_gl: swapchain 1x1`, then `rd:
output follows the swapchain 960x720 (was 1x1)`), no visible effect; SDL's `Unable to add inotify
watch` warning, as on X11. Not run there (no input on a headless compositor): a Graphics API
switch from the menu, a window resize by hand, the mute tap and text input. The test of the rule:
`start_guard` ([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)).

Tests: `video_start_test.c` (ctest `video_start_text`, `_env_old`, `_env_new`, `_hint`, `_asked_ok`,
`_both_fail`, `_order`, `_order_retry`, `_order_yields`, `_window`; one process a case, on SDL's
dummy driver, under a second together) and the box's text in `start_box`.

## When no backend starts

Each backend that gives up notes why in the player's words (`port/rhi/rhi_start_note.h`): OpenGL
the version its driver offers against what the game needs (`the graphics driver offers OpenGL 4.0;
the game needs OpenGL 4.3, or OpenGL 4.2 with some additions the log names`, or the count of
missing extensions on 4.2), Vulkan no loader (`no Vulkan driver was found`, also when SDL refuses
the `SDL_WINDOW_VULKAN` window), no device or no suitable device (`no graphics device has what the
game needs (Vulkan 1.1, or Vulkan 1.0 with its maintenance1 extension, and a few picture formats;
the log names what each device lacks)`: `vkr_rate_device`), and the dispatcher `it did not start`
for a backend that gave none. The first note of a backend is kept. The box (`main_host.c`,
`port/platform/start_box.c`) lists them, one line a backend in the order tried, between `Could not
open the game window.` (a phone: `Could not start the game's graphics.`) and the advice; with no
note it claims no version on a computer (`The game's graphics could not start.`) and says what
Vulkan needs on a phone. The box is English, as the start's other boxes before the game's
language is read.

When SDL's video system itself did not start, no backend was tried and the advice about the
graphics driver would be wrong: the box is then `ico_start_box_display_text`'s, the first line, the
sentence of `ico_video_start_failure` (`No display could be opened (asked for: wayland: wayland not
available; then tried: wayland, x11: No available video device).`) and `The game found no desktop to
show its window on. If SDL_VIDEODRIVER or SDL_VIDEO_DRIVER is set on your system, remove it and try
again; the log says why.`, and the report's reason is `no display could be opened`
([The video driver](#the-video-driver)). On ChromeOS's Linux environment with `DISPLAY` or
`WAYLAND_DISPLAY` set, a window system should be there, so the box names the step in place of
`The game found no desktop ...` (`start_guard_no_display_step`, `start_guard_window_step`: what
is known of ChromeOS's window service for Linux apps when it does not answer, `win_bridge.h`'s
`WIN_BRIDGE_KNOWN`, with nothing to do inside Linux; also a log line `window: start: no
video driver started: ...`). Before SDL's video start the game has asked that service itself
and tried a bridge of its own ([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#chromeoss-window-service-asked-before-the-display-opens)).

## Tests

| test | Vulkan | OpenGL | Direct3D |
| --- | --- | --- | --- |
| `rd_video_window` / `rd_video_window_gl` | the out-of-date and poll rebuilds counted | the same sizes, no counts (the present follows the window) | 77 |
| `rd_present` scene fallback checks | run (`vkr_test_fail_texels_above`) | skipped | skipped |
| `rd_fog` edge probe (`checkEdgeProbe`) | run | run | only on the buffer path (never) |
| `rd_msaa` | the mask with and without `depth_resolve_ps` | the same | not run (Windows) |
| `rd_vuprepass_selftest*` | the profile names `Vulkan` | names `OpenGL`, the desktop class's values | not run (Windows) |

The OpenGL runs of the renderer's suite are the `_gl` tests ([TESTING.md](TESTING.md)). The 4.2
context runs on llvmpipe held to OpenGL 4.2 and GLSL 4.20 by Mesa's `MESA_GL_VERSION_OVERRIDE=4.2`
and `MESA_GLSL_VERSION_OVERRIDE=420`, each with `ICO_GL_EXPECT_CONTEXT=4.2` and no skip code:
`rhi_gl_gl42` (the RHI cells), `shaders_glsl_gl42` (every module compiled at GLSL 4.20, where
`#version 430` is refused), `rd_interp_gl42` and `rd_layout_gl42`, and `rd_gl42_ab` (the fixtures
of `lists/gl42.txt` replayed at the driver's version and at 4.2, every target byte for byte, each
run's context line checked). `rhi_gl_gl42_refused` masks `GL_ARB_shader_storage_buffer_object`
(`MESA_EXTENSION_OVERRIDE`) and expects the refusal naming it; `shaders_glsl_rewrite` runs the
version line's rewrite over the whole table on the CPU; `rhi_gl_glsl` its cells; `rhi_gl` and
`shaders_glsl` fail on any 4.2 line (on the driver's own version the path never runs);
`start_box` the box's text from the notes. The renderer on OpenGL ES: `rd_gles_plan` walks the
start set for an ES device on the CPU (every module the start needs has ES text, the set is
desktop OpenGL's, a module with a second blend output only with dual-source blending);
`rd_layout_gles`, `rd_fog_gles`, `rd_tex_gles`, `rd_interp_gles`, `rd_raw_gles`, `rd_msaa_gles`
and `rd_water_gles` run those tests on llvmpipe's ES 3.2 context with no skip code,
`rd_raw_gles_nodual` without `GL_EXT_blend_func_extended`, `rd_water_gles_noview` without the
texture view extensions, `rd_fog_gles_tiler` and `rd_water_gles_tiler` on a faked tile-based
vendor with the DONT_CARE stores cleared (without the local read; the `_local` twins with it); `rd_gles_ab` replays the fixtures of `lists/gles.txt` on desktop OpenGL
and on ES at Enhanced 2x, every target byte for byte. Its desktop run takes
`ICO_GL_FAKE_PROVOKING_LAST=1`: llvmpipe's interpolation of the smooth attributes rounds by the
provoking rule too, so on the first-vertex rule `fx-gate-102`'s pause-menu text (sprites with no
flat attribute, bilinear at a fraction of a texel) came out a step apart on 24 SCENE pixels,
and one pixel of `fx-vu-plain-0300`'s fog at 1440x1080 (Enhanced, the second of two replays);
the fake alone made both the same bytes. `rhi_backend_select` and `rhi_backend_select_es_only`
run the dispatcher's selection over fake tables (the names, OpenGL ES last, the aliases, the
profile, no automatic path to OpenGL ES); `rhi_gl_profile` the real library's ES profile without a context. `rhi_gl_es_needs` checks the
requirement lines, the read-back plans and the varying pairing on the CPU, `rhi_gl_loader_es` the
loader's ES column against a resolver that answers any name; on llvmpipe's OpenGL ES 3.2 `rhi_gles`
runs `rhi_gl_test`'s cells (with the provoking vertex, both depth formats' read-back and every
colour format's), `rhi_gles_depth_draw` the depth read by the draw, `rhi_gles_swap_peek` the
release candidates' read of what goes to the swap (`ICO_RHI_GL_SWAP_PEEK`,
[ANDROID_DIAGNOSTICS_FLICKER.md](ANDROID_DIAGNOSTICS_FLICKER.md#the-swap-peek)), `rhi_gles_31` the 3.1 context
(Mesa's `MESA_GLES_VERSION_OVERRIDE`), `rhi_gles_refused` the refusal with two hard extensions read
away, and `shaders_glsl_es` compiles every ES module of the table.

## Not verified

- Every desktop OpenGL path above on a real driver: only llvmpipe (Mesa, OpenGL 4.5 core, no
  fragment shader interlock) has run the backend tests (OpenGL ES on a device: below). The fog buffer path and the probes' depth copies
  on OpenGL have not been run by the renderer's tests yet.
- The fill rule on an OpenGL driver other than Mesa's: OpenGL leaves the rule for an edge through
  pixel centres to the driver; the lower-left clip origin with the vertex y negated gives Mesa's
  drivers the top-left rule the renderer's sprites need ([RHI.md](RHI.md#opengl), "Clip space"),
  and the common RHI cells' fill-rule cell is the check to run on another driver.
- The OpenGL fallback in the window: not started in the container (the game is not run there).
- OpenGL ES on devices: one phone has run it, a Pixel 4 XL (Adreno 640, Qualcomm's driver
  V@0490.0, OpenGL ES 3.2, every requirement met). No Mali or PowerVR GPU and no Linux device has
  run it; on Linux only llvmpipe has (the tests). On the Pixel 4 XL at Enhanced, a release
  candidate's runs on the same phone and build, one on each API: the opening's kept pictures
  presented at 22.6 fps on OpenGL ES against 31.1 on Vulkan, and the rc bench's baseline of a frame
  in play took 32.7 ms a picture on OpenGL ES against 25.6 ms on Vulkan (31.6 and 24.9 ms of GPU
  time). On Android the switch by a restart has run from the title both ways (Keep after the
  restart, `window: renderer trial: opengles kept after the restart`); the switch from the pause
  menu in play (the moment saved and loaded again) has not run on a device.
- OpenGL ES self-tests that fail on the Adreno 640, each path kept on its exact fallback:
  - the flat entry (`sprite_flat_ps`): the reference arm through `sprite_ps` reads back as if its
    second blend output were its first (`32252B4C for 7B5A694C` at texel 0), so the pause menu's
    dim stays on `sprite_ps`. The cause is not found.
  - the softening's fold (`soft_fold_ps`): its start-up check, which compares through dual-source
    blending, is off by a mean of about -6.9 levels (Vulkan's: under 0.001), so the softening keeps
    its pass. Taken to share the flat entry's cause (not proven).
  - the motion blur's two hardware taps: they fail on Vulkan on the same phone too; the direct taps
    pass and draw.
  - The constant-offset fetches of the crack straight, the fixed taps, the softening's rows and the
    aura's rows and alpha fail with the texts as written and pass with the rewrite (above); a
    driver that fails both keeps the fallback.
- The VU pre-pass on OpenGL ES at the title (open; it is off by default there). With it on
  (`ICO_RD_VU_PREPASS=1`) the title's texture uploads took about 25 ms of render-thread time a
  picture (17.7 to 18.7 calls) against under 1 ms with it off, on the Adreno 640; the room in
  play uploads no textures. The renderer records the uploads after the pre-pass (`rd_upload.c`
  `rd__upload_late`, the narrow-barrier order), and on OpenGL ES they are `glTexSubImage2D` from
  the ring's pixel unpack buffer, which the record's draws just before bind as a storage block.
  Not proven: that the driver waits for those draws before such an upload. Recording the uploads
  before the pre-pass, as Vulkan's wide order on the same phone does (its late uploads read 0.00
  ms), is the exact change to measure next, the pre-pass on, with against without.
- The switch from the menu (Apply): no switch between any two backends has run.
- An OpenGL 4.2 driver: only llvmpipe held to 4.2 by Mesa's overrides has run the 4.2 context
  (it keeps every extension, `GL_ARB_stencil_texturing` included, so the seven-draw shadow count
  of a driver without it is not run there). Mesa's crocus on Ivy Bridge, the driver the path is
  for, has not run it, nor has any driver below 4.2, which the start refuses.
- The equation fix on a Radeon RX 7000 card with Mesa 25 RADV: the cause is read from Mesa's
  source; lavapipe, NVIDIA and Intel have not shown the fault, so only the counters and
  the colours at an even and an odd column are checked here.
- The Intel driver row on Vulkan (`port/rhi/rhi_pass_row.h`: Intel's Windows driver at Vulkan
  1.3.215 or older takes `VkRenderPass` objects): the path itself runs on lavapipe at Vulkan 1.3
  (`rd_display_change_2x_legacy`, `ICO_VK_LEGACY_PASSES=1`), the row's choice in
  `rhi_vk_pass_row`; no Intel GPU on that driver has run it, and the crash it avoids (inside
  `vkCmdBeginRendering` after a live switch to 2x) is not reproduced anywhere here.
- The Qualcomm driver row on Vulkan (`rhi_pass_row.h` `rhi_vk_pass_row_qualcomm`, issue 123:
  Qualcomm's own driver takes `VkRenderPass` objects): the path's pictures are the dynamic
  path's byte for byte on lavapipe (`rd_pass_objects_ab`, the row faked by
  `ICO_VK_FAKE_PASS_ROW=qualcomm`), the row's choice in `rhi_vk_pass_row`; no Adreno on
  Qualcomm's driver has run it, and whether it changes the hangs it is aimed at is for the next
  reporter log to say.
- The queue's global priority on Vulkan: no device is asked one (the high priority Qualcomm's own
  driver under Android was asked for issue 123 was taken off, issues 215 and 123); the read-only
  start line runs on lavapipe on Qualcomm's row (`rhi_vk_qprio_none`). Whether the issue 215
  handheld still ends at start without it is for its next log to say.
- Direct3D 11: nothing has run on Windows; the profile text, the pre-pass line and the robust
  words are from the limits `d3d11_device.c` reports.
- The VU vertex pre-pass on Direct3D 11 on hardware: CI's WARP job runs its self-test (batched,
  one an entry, and sabotaged), `rd_vustage_ab` on `rd_pixel`'s three frames and the compute copy
  in `rhi_d3d11_test` (section 1f); that is FXC's first compile of the pre-pass modules
  (`vu_X_pre_vs`, `vu_X_batch_pre_vs`, the record stages, `vu_main_vs`, `vu_particle_main_vs`,
  `vu_pre_ps`) and of the copy's compute shader. A card's driver that draws the record wrong turns
  the pre-pass off at start with the self-test's line; the 750 Ti reporter of issue 126 is the
  first hardware measurement.
- The draw merge on Direct3D 11 on hardware: CI's WARP job compiles (FXC) and draws the prelit
  program's merge build only (`rd_pixel_vu.rddump`); the other six merge builds pass the DXC
  check under `ICO_D3D11=1` (`shaders_d3d11_check`), not FXC. A build FXC refuses on a player's
  machine turns the merge off from the next replay (`rd: VU merge: off: the driver could not
  compile ...`); only the faked failure (`rd_vumerge_fallback`) has run that path.
