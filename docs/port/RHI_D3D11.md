# The Direct3D 11 backend

The Direct3D 11 backend of the render hardware interface ([RHI.md](RHI.md)); moved out of that
file, which had grown past the size the repository check allows for one document.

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
`d3d11-warp-logs`. On a Windows machine, `rhi_d3d11_test.exe` ([RHI.md](RHI.md#tests)) is the first
thing to run, and the game with `ICO_D3D11_DEBUG=1` once the Graphics Tools optional feature is
installed (the debug layer's first error goes to the log).

**Test extras** (`port/rhi/d3d11/rhi_d3d11.h`): the debug layer's error count, whether it is active,
whether the device runs on WARP, and the feature level.
