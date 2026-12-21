# Display, pacing and presentation

How a [tick](ARCHITECTURE.md#terms)'s picture reaches the screen: the
[native frame](ARCHITECTURE.md#terms) the game builds, the display options and their
[presets](ARCHITECTURE.md#terms), the SDL window, the real-time pacing of the simulated
[vsyncs](ARCHITECTURE.md#terms) (the [vsync lock](ARCHITECTURE.md#terms) and its display clocks),
the [present](ARCHITECTURE.md#terms), [interpolation](ARCHITECTURE.md#terms), the CRT filter and the
log lines that describe all of it. What the renderer draws is [RENDER.md](RENDER.md); the backends
are [RHI.md](RHI.md).

## Files

| path | what it holds |
| --- | --- |
| `port/include/ico_frame.h` | the native frame: its width for an aspect, the exact width, the TEX0 helpers |
| `port/game/video_options.h`, `video_options.c` | the `[video]` keys, the presets, Auto aspect, the frame for the options in force |
| `port/platform/window_host.h`, `window_host.c` | the SDL window, the device on it, the pacing loop, the 10 s stats lines, F11 |
| `port/platform/window_pictures.h`, `window_pictures.c` | F12, the bug report's picture, photo mode's captures |
| `port/platform/upscale_pictures.h`, `upscale_pictures.c`, `upscale_pictures_arm.c` | F12's and the bug-report row's upscaler pictures: the request, the line naming them, the zip under its cap ([FSR 3.1 upscaling](#fsr-31-upscaling), "The upscaler's pictures") |
| `port/platform/window_video.h`, `window_video.c` | window mode requests (windowed, borderless over the display, fullscreen at the desktop's mode) and their readback |
| `port/platform/video_start.h`, `video_start.c` | starting SDL's video system: the driver asked for by name, the Linux x86-64 order, the second try and the failed start's sentence ([BACKENDS.md](BACKENDS.md#the-video-driver)) |
| `port/platform/pace_policy.h`, `pace_policy.c` | the pacing decisions, free of SDL: slow presents, the gap, the vsync lock, the display's intervals, Auto resolution |
| `port/platform/present_fallback.h`, `present_fallback.c` | the FIFO fallback's decision and lines, free of SDL ([The FIFO fallback](#the-fifo-fallback)) |
| `port/platform/window_present_fallback.h`, `window_present_fallback.c` | the window's side of the FIFO fallback: the gate, the switch, the lines |
| `port/platform/display_rate.h`, `display_rate.c` | the refresh rate's log lines and the frame rate pin's decisions, free of SDL ([The refresh rate and the frame rate pin](#the-refresh-rate-and-the-frame-rate-pin)) |
| `port/platform/present_stall_block.h`, `present_stall_block.c` | the present stalls per 10 s block and per run against the GPU span band and the display's rate, free of SDL ([The refresh rate and the frame rate pin](#the-refresh-rate-and-the-frame-rate-pin)) |
| `port/platform/window_display_rate.h`, `window_display_rate.c` | the window's side: SDL's display mode in the log, the Android pin through the NDK |
| `port/platform/present_hist.h`, `present_hist.c` | the 10 s block's histogram of the driver's present call (over 20, 50, 100 and 300 ms); the texts of the lines around a present that blocked (its split, the replay after it) |
| `port/platform/window_perf_rank.h`, `window_perf_rank.c` | the window's performance lines by scene from the records and the timed pieces as they pop, the ranked line below the game's rate, the run's profile every 300 s and at the end ([ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#the-performance-lines-issues-179-211-and-123)) |
| `port/platform/window_stall.h`, `window_stall.c` | the window's lines around a present that blocked (issue 123), from the replays' records as they pop; the kernel GPU driver's lines on Android |
| `port/platform/gpu_sysfs.h`, `gpu_sysfs.c` | the kernel GPU driver's nodes, the pure part: the parser, the ring of samples, the block and around reductions, the lines ([ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md) has the sampler) |
| `port/platform/window_disc.h`, `window_disc.c` | the window's side of the disc reader: the step's disc wait for the present allowance, the 10 s disc line |
| `port/platform/window_blended.h`, `window_blended.c` | F12's blended present's frame: the arm after F12's zip (a result still to collect collected first) and the move into it |
| `port/platform/display_clock.h` | the vblank clock's interface |
| `port/platform/display_clock_win.c` | the vblank clock on Windows: a thread on the window's DXGI output |
| `port/platform/display_clock_none.c` | no vblank clock (every other platform) |
| `port/platform/perf_block.h`, `perf_block.c` | a 10 s block of replays by phase (the replays line and its maxima) |
| `port/platform/hotkeys.h`, `hotkeys.c` | F11, F12, Shift+F12 and the stats period |
| `port/render/rd_present.c` | DISPLAY to the output: the box, line doubling, the overlay, the display options as scales |
| `port/render/rd_prerotate.c` | the present into a swapchain made in the surface's own turn ([The turned swapchain](#the-turned-swapchain)) |
| `port/render/rd_interp.c` | presenting between ticks |
| `port/render/rd_present_clock.c` | the present clock (`rd_present_clock_alpha`), what it notes for `rd_present`, Motion blur: Smooth's presents a tick |
| `port/render/rd_pace_gpu.c`, `rd_pace_gpu_live.c`, `rd_pace_gpu.h` | with pictures as made, each in-between picture's moment at its GPU work's predicted end, computed and reported, drawn only with `ICO_RD_PACE_GPU=1` (the GPU queue's model, its evenness clause, its attempt ledger row; [Interpolation between ticks](#interpolation-between-ticks)) |
| `port/render/rd_as_made_timer.c`, `.h`, `rd_pace_rules.c`, `.h` | the own timer for pictures as made (drawn by default on Android only, where the screen's rule does not place a picture: `rd_as_made_timer_decide`) and the rules side by side at every picture |
| `port/render/rd_glass.c`, `rd_glass_live.c`, `.h`; `port/rhi/vk/vk_glass.c` | the content's speed on the glass: the display's own times read back (`VK_GOOGLE_display_timing`, read only) and the `on the glass` line |
| `port/render/rd_pace_screen.c`, `rd_pace_screen_live.c`, `.h` | with pictures as made, each picture's moment at the time the screen is predicted to show it (the predicted GPU end, the latch and the refresh grid fitted from the display's own times), drawn by default on Android only (`rd_pace_screen_decide`), elsewhere computed and reported (its clause on the `on the glass` line, its attempt ledger row) |
| `port/render/rd_pace_even.c`, `rd_pace_even_live.c`, `.h` | the even cadence, off by default (three phone release candidates did not land pictures on their refresh; `ICO_RD_PACE_EVEN=1` for the tests): every picture shown for the same whole number of refreshes, the window's pacer holding each hand-over (`window_present.c`, `rd_present_even_hold`) |
| `port/render/rd_crt.c`, `port/shaders/crt.hlsl` | the CRT filter |
| `port/render/rd_upscale_temporal.c`, `port/render/rd_upscale_temporal.h` | Upscaling: FSR 3.1's rows (quality ratios, exclusions, the display line's words; [FSR 3.1 upscaling](#fsr-31-upscaling)) |
| `port/render/rd_fsr3.c`, `port/render/rd_fsr3.h` | Upscaling: FSR 3.1 itself: the support answer, the context, the dispatch at the upscale point ([FSR 3.1 upscaling](#fsr-31-upscaling)) |
| `port/render/rd_fsr1.c`, `port/render/rd_fsr1.h`, `port/shaders/fsr1.hlsl`, `port/third_party/fsr1/` | Upscaling: FSR 1.0, AMD's EASU and RCAS at the present ([FSR 1.0 upscaling](#fsr-10-upscaling)) |
| `port/render/rd_tone.c`, `port/render/rd_tone.h`, `port/shaders/tone.hlsli` | the colour adjustment (Options > Picture's Gamma, Picture brightness, Contrast, Saturation; [Presentation](#presentation)) |
| `port/platform/fps_counter.h`, `fps_counter.c` | the Frame rate counter's presents per second, free of SDL and rd ([UI.md](UI.md#the-frame-rate-counter)) |
| `port/platform/test/` | `fps_counter_test.c`, `pace_loop_test.c`, `pace_policy_test.c`, `present_fallback_test.c`, `display_rate_test.c`, `settle_size_test.c`, `present_hist_test.c`, `perf_block_test.c`, `window_video_test.c`, `video_start_test.c`, `hotkeys_test.c` |

## The native frame

The game builds each tick for a [GS](ARCHITECTURE.md#terms) window as wide as the display aspect
asks, with the PS2's height and vertical field of view. The projection never changes with the
aspect: a world point lands on the same GS X at every width, about the centre 2048; only the
window's extent grows (`port/include/ico_frame.h`, header comment).

| field | meaning |
| --- | --- |
| `w` | the native GS width, `16 * ceil(32 k)` with `k = aspect / (4/3)` clamped to 1..5: 512 at 4:3, 688 at 16:9, 2560 at most |
| `h` | `ScreenHeight`: 448 NTSC, 512 PAL |
| `fbw` | `(w + 63) / 64`, the FRAME and TEX0 FBW of a frame-sized buffer |
| `wExact` | `512 k`, the visible width with Full pixel on and off; the presenter crops `(w - wExact) / 2` columns a side |
| `aspect` | the aspect the frame is built for, 4/3 exactly when `w` is 512 |

(`port/include/ico_frame.h` (`IcoFrame`, `ico_frame_width_for`, `ico_frame_make`)). The width is a
multiple of 16 so the frame's halves, quarters and eighths start their 4:3 part on a whole pixel,
and `32 k` is taken 1e-4 short of the next whole number so the float error of a listed aspect does
not round up a step. `ICO_FRAME_K_MAX` (5) makes 60:9 the widest frame and `ICO_FRAME_ASPECT_MAX`
its aspect (`port/include/ico_frame.h`). `ico_frame_x` scales a 4:3 length to the frame's width and
`ico_frame_tex0_w` gives the TBW and TW of a work buffer sized "per 512 columns"; at 4:3 these are
the PS2's own fields (`port/include/ico_frame.h` (`ico_frame_tex0_w`)).

`ico_video_frame` builds the frame from the options in force; `ico2/seki/src/GsBase.c` latches it at
each flip as `gsFrame`, which every frame extent of the next tick reads.
`port/shaders/shader_consts.h` mirrors the constants as `ICO_SH_FRAME_*`, and `rd_present_test`
asserts they agree (`port/include/ico_frame.h`, header comment; `port/game/video_options.c`
(`ico_video_frame`)).

**[Full pixel](ARCHITECTURE.md#terms)** (`[video] full_pixel`) makes the picture the window's own
pixels: the present box has the frame's exact width (`wExact / 384`), and with the "window"
resolution and a frame wider than its exact width the scene's scale is the box's width over the
exact width (2.8125 at 1080p 16:9), held to a 1/4096 step when that keeps the box's width, and the
scene-class targets hold the exact width alone, so one texel is one output pixel and nothing is
cropped; the reduction draws over its border (`port/render/rd_blur_border.c`
(`rd__blur_post_sprite`)). Where the frame is its exact width (4:3, 48:9, 2340x1080's 832 columns:
`rd__frame_cropped` false) nothing of it is cropped, so the PS2's hidden columns, GS 0, 1, W - 2 and
W - 1, would be on the screen; the game does not always draw them (issue 129: a bright band at a
phone's left edge, the fog's colour at depth 0 spread by the glow), so the reduction draws them
again as columns 2 and W - 3, bit for bit in the GS model ([RENDER_POST.md](RENDER_POST.md#post-passes), the
open border's outer columns). The glow reads SCENE before the reduction, so a fogged frame's SCENE
has those columns repeated from columns 2 and W - 3 first, wherever the border is open or the
frame cropped (issue 26: the same band at 16:9, where the present leaves the columns out but the
glow had spread them about ten GS pixels in); with the border closed (Full pixel off at 4:3 and
48:9) SCENE stays the game's (the camera's: the console's except inside triangles it dropped,
VD-29) ([RENDER_POST.md](RENDER_POST.md#post-passes), SCENE's outer
columns). The rows the reduction's scissor kept black at the top and bottom show what SCENE
holds.
Without it the picture is the same: the same box, scale, crop and replay (the host sets
`RdSettings.borderMask`, and the reduction draws over its border as with the option on,
`port/render/rd_replay.c` (`borderOpen`)), and the presenter masks the game's border over its edge at
the picture's own scale, where the PS2's reduction scissor held it black (`port/render/rd_post.c`
(`postReduction`)): 2 GS columns at each side, `round(2 k)` output pixels with `k` the box's width
over the exact width (6 at 1080p 16:9, 5.625 exactly; 11 at 4K), and `crop / (h / 2)` of the box's
height at the top and bottom, `crop` 2 rows, or 8 at 512 lines (`rd__reduction_crop`; 10 rows at
1080p, 19 at 4K, 34 at 1080p and 50 Hz), and none on the Japanese and Korean discs, whose reduction keeps every
line (`port/core/region.h` `reduction_crops_rows`), so its mask is the side columns alone. The mask is the box blit's scissor inset by the bands, the
viewport the box's, so the cleared black stays in them; the effects depth blit and the CRT filter's
last pass take the same scissor (the tube's box at its grid's scale), and the deferred text is
clipped to it (`port/render/rd_present.c` (`rd__border_mask`, `blit`, `depthBlit`, `textRegion`),
`port/render/rd_crt.c` (`compose`)). Nothing is squeezed or moved. The mask is the presenter's alone:
DISPLAY, the F12 frame `.png` and a dump have no border; the F12 `-present.png` shows it. A zeroed
`RdSettings` (the tests' PS2 models, the [replay tool](ARCHITECTURE.md#terms) without
`--border-mask`) keeps the reduction's recorded scissor instead, the GS's own DISPLAY, in the same
box. The mask and the open border apply only on a cropped frame (`rd__frame_cropped`: `gsW` over
512 and `wExact` under it, as at 16:9, 688 over 682.67, where the crop cuts the game's own border
away); at 4:3 and at aspects where the frame is exactly the picture's width (48:9 at 2048), Full
pixel off is the game's own border as before, the reduction's recorded scissor and no mask, so the
Original preset at 4:3 is the camera's: the console's except inside triangles it dropped, [DIVERGENCES.md](DIVERGENCES.md) VD-29; byte for byte the PS2's under `[dev] region_rule = ps2` (`port/render/rd_present.c`
(`rd__frame_cropped`), `port/render/rd_replay.c` (`borderOpen`)). The `rd: display:` line ends
with the frame as the options give it, `frame W GS wide (exact E: cropped|exact width), border
open (its outer two columns a side repeat their neighbours)|open (its columns left out at
present)|closed`, and `rd_log_frame_state(when)` logs the same words with the output's size, the
size asked for, the scene's scale, the aspect, how many times the outer columns were drawn as
their neighbours and how many times SCENE's were repeated: `rd: frame state (after resume): output 2340x1080 (asked 2340x1080), scene
2.8125x2.10938, aspect 2.167, frame 832 GS wide (exact 832.00: exact width), border open (...),
the outer columns drawn as their neighbours N times, repeated on SCENE after the fog M times`
(M the frames whose SCENE had its outer columns repeated). The window host calls it when the app comes
back to the foreground, after reading the window's size again (a size a few pixels off the
frame's exact width crops the frame, which hides those columns), with the line `window: after the
app came back: window WxH px, safe area x,y wxh` (`port/platform/window_host.c`
(`resume_recheck`, `window_size_recheck`); `port/render/rd_present.c` (`frameWords`,
`rd_log_frame_state`)). The box (`wExact / 384`), the UI box, the pointer, the movie's box and the CRT filter's grid are
the same with the option on and off (`port/render/rd_present.c` (`outputBox`, `rd_ui_box`,
`rd__ui_box`, `rd__apply_display`, `sourceCrop`), `port/render/rd_crt.c` (`rd__crt_crop`); the
targets: [RENDER.md](RENDER.md#frames-and-targets)).

**A draw that samples a render target** clamps at the target's edges while the border is open
(Full pixel on, or the mask on a cropped frame: `borderOpen`): the game leaves its screen-space
lookups (the mirror floors' copy of the scene, the reflections) on REPEAT, and at the frame's outer
columns they wrapped to the far side of the picture, which the PS2's border hid
(`port/render/rd_replay.c` (`drawWrap`); ctest `rd_present` (`checkFullPixelTargetWrap`)).
The clamp is for the copies of the frame read in screen space (the pool's and the queen barrier's
grids over their copies of the scene, SCENE, the work buffers): a screen prim reading a
render-to-texture block smaller than the frame keeps the game's REPEAT whatever its coordinates
(`port/render/rd_water.c` (`rd__block_keeps_repeat`);
`DrawSetup.screenPrim`). The puddle's ripples (`ico2/sugipon/src/puddle.c` (`drawRipple`)) sample
the reflection block at STs in later periods of the REPEAT, a ring often across a period's end;
clamped, those fragments took the block's edge and corner texels, so the ring's segments came out
flat and bright (issue 106: 2089 and 3014 near-white pixels in the ring areas of the reporter's
2026-10-24 dumps at their settings; a rule on the coordinates alone missed a ring across a period's
end). The puddle's copy over the frame reads the block inside its edges, the same either way. A
frame-sized block (the dark volume's) and every VU draw keep the clamp. The `--list` water line and
the F12 line name the counts: `Full pixel on, border mask off: N render-target reads clamped, M
block reads kept on REPEAT` (ctest `rd_water`, the ripples; `rd_replay_tool_ripple`,
`rd_replay_tool_ripple_447`, `rd_replay_tool_ripple_436` and its `_ps2`, `_1x`, `_1x_ps2` twins,
`rd_replay_tool_mirror_floor`: committed fixtures of the reporter's frames and the corpus's
puddle room, [TESTING_FIXTURES.md](TESTING_FIXTURES.md), each picture pinned as the release before
drew the fixture; on the two made with its water rule a replay with the block's reads clamped,
`ICO_RD_BLOCK_CLAMP=1`, must draw a different picture).

**The [scene scale](ARCHITECTURE.md#terms)** comes from the Resolution row in `rd__apply_display`:
"Nx" is the GS size times N; "WxH" that size; "window" the presentation box (only with the Enhanced
flag, so a zeroed `RdSettings` stays the GS size); otherwise the GS size. The CRT filter forces 1x.
Supersampling multiplies the scale by the factor the picture still lacks (`ceil(factor / t)`, `t`
the texels an output pixel on the sparser axis), then both axes are held to the GPU's largest render
target (4096 on a tile-based GPU) with the shape kept; MSAA on a tile-based GPU halves the scale
until the multisampled pair fits `RD_MSAA_TILER_BUDGET`. The work buffers keep the PS2's sizes
at every scale ([RENDER.md](RENDER.md#the-glow-size)). A change logs one `display: scene ...`
line (`port/render/rd_present.c` (`rd__apply_display`)).

## Video options and presets

`port/game/video_options.h` holds the `[video]` keys in one place, so the window, the game's native
frame and the Settings menu read and write the same values (`port/game/video_options.h`, header
comment). Each key's type, default and values are [CONFIG.md](CONFIG.md#video)'s; a `WxH` resolution
is 64..7680 by 64..4320 (`port/game/video_options.c` (`read_config`, `ico_video_parse_resolution`)).
"Mobile" is the Android and iOS builds (`port/game/video_options.c` (`s_android`)).
`[video] backend` picks the [RHI](ARCHITECTURE.md#terms) backend (`port/platform/window_host.c`
(`ico_window_open`)).

**The preset.** A preset is not an option but a shortcut over four rows: resolution, aspect, texture
filter and height. `ico_video_preset` derives it: Original when the rows are 1x, 4:3, original and
half; Enhanced when they are window (or auto on mobile), auto, anisotropic and full; Custom
otherwise. `ico_video_set_preset` writes the four rows; Original also turns anti-aliasing and Full
pixel off, Enhanced turns Full pixel on (`port/game/video_options.c` (`ico_video_preset`,
`set_preset`)). On reading the config only `enhanced` and `custom` take the rows as written;
`original`, no key or a misspelling puts them at the PS2's values whatever the file says, keeping a
saved Full pixel. Full pixel without its key is on when the rows add up to Enhanced
(`port/game/video_options.c` (`read_config`)). With no `config.toml` the preset is Original, so the
four rows are 1x, 4:3, original and half; an absent `resolution` key reads as `window` (`auto` on
mobile) only under `enhanced` or `custom` (`port/game/video_options.c` (`ico_video_defaults_for`,
`read_config`)). `ico_video_save` writes `original` when the rows are the PS2's, else `enhanced`
with the rows, which read back as Enhanced or Custom (`port/game/video_options.c`
(`ico_video_save`)). `ico_video_original` is the test for [out of the box](ARCHITECTURE.md#terms):
`GsBase.c`'s frame latch hands its opposite to `GifPacket.c`, and the window gives
[rd](ARCHITECTURE.md#terms) the same test as `RdSettings.preset` (`port/game/video_options.h`
(`ico_video_original`); `port/platform/window_host.c` (`video_settings`)).

**The AA lock.** `ico_video_anti_alias` returns off whenever the preset is Original, whatever the
key says; the renderer draws an MSAA count the device lacks as off (`port/game/video_options.c`
(`ico_video_anti_alias`); `port/platform/window_host.c` (`video_settings`)).

**Downsampling.** `downsample` (`"off"` or `"box"`) is read and saved outside the preset, as
`show_fps` is, and reaches the renderer as `RdSettings.downsample`; the renderer decides where it is
in force ([downsampling](#downsampling)).

**Upscaling.** `upscaling` (`"off"` or `"fsr1"`) and `upscaling_sharpness` (0..100, default 80) are
read and saved outside the preset, as `downsample` is, and reach the renderer as
`RdSettings.upscale` (`RD_UPSCALE_FSR1`) and `upscaleSharpness`; the renderer decides where FSR 1.0
is in force ([FSR 1.0 upscaling](#fsr-10-upscaling)). `"fsr3"` (FSR 3.1) is read as saved and sent as
`RD_UPSCALE_FSR3` with `upscaleQuality` (`[video] upscaling_quality`); it is drawn as off where
`rd_upscale_temporal_supported()` is false (a device or build that cannot run it) ([FSR 3.1 upscaling](#fsr-31-upscaling)); an unknown word of
either key reads as `"off"` / `"native"` with a line (`port/game/video_options.c`
(`ico_video_parse_upscale`, `ico_video_parse_upscale_quality`); `port/platform/window_host.c`
(`video_settings`)).

**Fallbacks.** A key the parser does not understand logs one `video: ... not understood` line and
takes the default (resolution, aspect, texture filter, window mode, anti-aliasing,
frame rate, CRT mode); the texture pack sizes are clamped with a line; `window_mode` absent reads the `fullscreen`
bool. Every run-time change goes through `sanitize`, which puts out-of-range values back to the
defaults and clamps the CRT values (`port/game/video_options.c` (`read_config`, `sanitize`)). A
backend that is not in the build falls back to Vulkan with a line (`port/platform/window_host.c`
(`ico_window_open`)).

**Auto aspect** is the window's width over its height clamped to 4:3 .. 60:9; with no window size
yet (0 x 0, the [headless build](ARCHITECTURE.md#terms)) it is 4:3 (`port/game/video_options.c`
(`ico_video_aspect`)). The window passes its size on open and on every resize
(`ico_video_set_window`).

**Frame rate.** `original` presents once per tick, each picture held for the tick's refreshes;
`uncapped` presents as often as the display allows and interpolates; a number does the same at most
that many times a second. It applies whatever the preset (`port/game/video_options.h`, header
comment; `port/game/video_options.c` (`ico_video_interpolate`)).

**Run-time changes.** `ico_video_set` bumps `ico_video_serial`; the window compares it at each pump
and applies the change (`video_apply`): the window mode through SDL (asked again when the option
differs from the window's state; never on a resize's
forced call, so a refused request is not made again at every size event), the rest through
`rd_set_settings` at the next frame, which recreates targets and the swapchain as needed. A change
also logs one `window: display changed:` line naming only the fields that differ
(`port/game/video_options.c` (`ico_video_changes_text`); `port/platform/window_host.c`
(`video_apply`, `video_log_changes`)).

What a display change derives again, as a fresh start at the new options would (a PowerVR
DXT-48 phone's log, below):

- **The present allowance and the GPU times** ([the present allowance](#the-present-allowance)):
  the timer path's allowance starts unbound again, a lock starts again, and the GPU time the timer
  path's climb gate reads (the median of the last 8 replays) is emptied; the `display changed` line ends
  `; the present allowance (held to N a step|not held) and GPU times start again`
  (`video_log_changes`). The phone: at Custom 2x its GPU (24-29 ms a picture) held the presents to
  0 a step; after the switch to Original the hold stayed, every replay a tick's first (the glow's
  chain drawn at each, 22 passes, none pasted between ticks), the GPU at 19.5-21 ms a presented
  replay (each pass 1.2 to 1.7 times its time in a fresh start at Original on the same menu, the
  same draws: the GPU's clock under the lighter load is the likely reason, not proven from the
  log) against the gate's period of 16.7 ms, every climb refused (`climbs refused 10` in each
  10 s block), 30 pictures a second where a fresh start at Original showed 67-88. The renderer's own counts were the fresh start's (939 against 940 draws a
  replay, the same alpha plan, no no-planes pass; the glow and fx plan counts higher by the chain
  drawn at every replay).
- **The renderer's state** (`rd_begin_frame`, `port/render/rd_core.c` (`logDerived`)): the scene
  scale and the targets, the preset's rules (the VU region rule, the planes at a fractional
  scale, GS levels at Original, the crack fill's reach) are read from the settings at each draw
  or set by `rd__apply_display`; a change of scale or preset logs them in one line, `rd: display
  change: derived: preset P, frame W GS wide, scene SxS (whole|fractional), VU planes kept|dropped
  (vu_np_ps), VU region rule the camera's[ (extended)]|the PS2's|extended (the camera's under the
  default `[dev] region_rule = camera`, [VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-camera-rule)), texture filter F, VU pre-pass on|off, fog path N;
  profile ...`, so a reporter's log after a change compares with a fresh start's lines.
- **The pipelines** (`port/render/rd_pipeline.c` (`rd__display_pipelines`)): after the settings
  apply (and after a frame-width reset, `rd_reset_scene`), the reachable set of the new state
  (`rd__enumerate_reachable`: the preset, the scale and with it the `vu_np_ps` twins of a
  fractional scale, the crack fill's and the blur fold's keys; the above-1x sprites' kernel is a
  draw constant, no key) is held
  against the cache and the keys it lacks are made as the start-up set's are: in batches on the
  driver's threads (`createKeys`), under the window's policy (a careful device's batches of 8, its
  memory budget, the system's low-memory signal), the pipeline cache written after them on a phone,
  before the frame replays. The window shows the start-up screen's change form meanwhile (the
  title "Changing the display" and a bar of its own, after 250 ms; [PLATFORM.md](PLATFORM.md#the-start-up-screen))
  and takes the window's events
  (`rd_set_display_progress`, `display_progress`); each pipeline finished counts as progress for
  the watchdog, which sees no Main tick meanwhile (`ico_diag_note_progress`). One line: `rd: display change: N pipelines of
  the new state made in M batches, X ms (K of its T keys missing, ...)` (with `0 ... (its T keys
  made already)` when the targets were made again and nothing was missing), the slowest compiles
  after it; a key that still misses is made on first use with its `made on first use` line. A run
  without a start-up set (`rd_pipelines_lazy`) stays on first use. The phone: Original -> Enhanced at
  2364x1080 (scale 2.8125 x 2.41) made the twins on first use, 640-700 ms each on the main thread;
  the heartbeat stopped advancing and the log ended without an exit line.
- **Not derived again** (no state of the old options): the blur fold's "reported once a width"
  memos are log limits, not decisions; the fold is decided per replay from the commands
  (`rd_replay_tiler.c`). The phone's log after the switch to Original has, once each, `blur fold:
  WORK1 256x256 ... pass 1 draws columns 1..255` (a fresh start at Original: `0..254`; at 2x the
  848-wide frame's pass 1 started at column 1) and `shadow command without a depth-stencil target
  of the colour target's size: skipped`, neither repeated and the replays' counts after them the
  fresh start's: read as one frame of the old width replayed on the new targets (not proven from
  the log).

**Auto resolution** (`resolution = "auto"`) starts the scene at the window's size and lowers it
while the presents take too long: every 2 s window of samples (at least 8), when the median cost is
above 70 % of the frame budget the scale steps down once: the window's size to the largest of 3x,
2x, 1x below the window's own scale (the box's height over 448), Nx to (N-1)x, anything above 3x to
3x; never below 1x, never back up (`port/platform/pace_policy.h` (`pace_auto_resolution_step`)). The
cost is a [replay](ARCHITECTURE.md#terms)'s GPU time without the uploads when the backend has
timestamps (Vulkan and D3D12: the sample is taken whenever the replay's timestamps
came back, so D3D12 under its FIFO present samples), else in mailbox mode its CPU time without
the acquire and the present; under FIFO without timestamps there is no sample. The budget is the cap's period, two fields at frame rate
Original, else 1/60 s; the rule is off under the CRT filter (`port/platform/window_host.c`
(`auto_res_sample`, `auto_res_update`, `video_settings`)). Under a temporal upscaler Auto keeps
the display at the window and its steps lower the scene's scale below it instead
([The render and display scales](#the-render-and-display-scales)).

## The window host

`ico_window_open` creates one SDL3 window titled "ICO", first 960 x 720 (4:3, three times 320 x
240), resizable and high pixel density on the desktop and always fullscreen on mobile, where
`window_mode` is ignored; a configured fullscreen mode is asked for at creation so the window
manager sees it before mapping. It picks the backend from `[video] backend`, makes the device
through `rd_init`, points the Vulkan pipeline cache at `pipelines-<key>.vkcache` in the [user
folder](ARCHITECTURE.md#terms) (the app's cache folder on Android; `<key>` the shader set's and the
pipeline format's, not the build's: [RHI.md](RHI.md#vulkan)), creates the whole reachable
pipeline set before the first frame, runs the fog's self-test and logs one start-up line with the
backend, adapter and options (`window mode M` among them, as in the summary line),
then `window: present mode M` (`port/platform/window_host.c` (`ico_window_open`, `window_flags`,
`log_summary`)). Before `rd_init` it sets the renderer's wait hooks
(`ico_window_switch_wait_hooks`, [RHI.md](RHI.md#wait-hooks)): OpenGL's shader compiles then run on
a thread of their own while the window takes its events, so the window stays responsive, and one
compile is held to the GPU hang limit. The renderer's start-up screen cannot be drawn
while the device's own shaders are made (it draws with them), so OpenGL draws the same screen
there with no shader at all (the word "ICO" in block letters and the same thin bar, from the same
layout, by scissored clears; [RHI.md](RHI.md#opengl), `port/rhi/gl/gl_start_screen.c`), the
shaders counted against the renderer's plan of the set (`rhi_plan_shaders`,
`port/render/rd_shader_plan.c`) as the start's first segment; the renderer's own screen takes over
from the self-tests with the bar where OpenGL's left it
([PLATFORM.md](PLATFORM.md#the-start-up-screen)). The made hook writes the set's steps
(`window: shaders: the start-up set begins, 1 of M`, a line at each quarter, `the start-up set is
over, N made in S s`; `ico_diag_shader_set`) on every backend. Each step of the start and of Options > Graphics > Apply's switch
writes its line at once (`ico_diag_step`), and the switch runs under its own watchdog limit
([PLATFORM.md](PLATFORM.md#the-renderer-switched-from-the-menu), the in-process switch and its log lines).

**The window modes** (`port/platform/window_video.c` (`ico_window_video_mode`,
`ico_window_video_desktop_mode`)). Three distinct modes, as in other games:

- **Fullscreen** is an exclusive fullscreen at the desktop's own mode: `SDL_SetWindowFullscreenMode`
  with `SDL_GetDesktopDisplayMode` of the window's display (one of the display's modes, so no change
  of resolution or refresh rate) before `SDL_SetWindowFullscreen`. When the desktop mode is unknown or
  SDL refuses it, the mode is NULL, SDL's borderless desktop fullscreen. The request logs `window:
  fullscreen asks the desktop's mode WxH at R Hz (exclusive)` or `window: fullscreen without a mode
  (the desktop's mode is unknown|was refused: <SDL's error>); SDL's desktop fullscreen`. The window
  is not minimised when it loses focus (`SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS` "0" before
  `SDL_CreateWindow`; SDL's "auto" minimises an exclusive mode to restore the desktop's mode, which
  here is the mode in use). Wayland,
  gamescope (the Deck's Game Mode) and macOS handle a mode as they can; the mode line below says
  what the window holds. A configured Fullscreen is asked for at creation through the window's
  flag, and the desktop mode is set right after (`port/platform/window_host.c` (`ico_window_open`)).
- **Borderless** is a frameless window moved and sized to its display's bounds (on Wayland, which
  does not let a client place its window, a frameless maximised one), and a composed window: the
  swapchain asks the driver not to take exclusive presentation (below), so programs that draw over
  the window or scale it (Lossless Scaling, overlays) can hook it.
- **Windowed** is the framed window at the rectangle it had when it last left the windowed state
  (`remember_rect`), else 960 x 720 centred. It is composed too.

Every request waits for the window system and logs what the window became: `window: mode M (window
WxH pixels)`, for Fullscreen `(window WxH pixels, the desktop's mode asked (exclusive))` or `(window
WxH pixels, desktop fullscreen)` (`SDL_GetWindowFullscreenMode`), with `; the window manager did not
follow the request` when the mode read back differs.

**The swapchain's exclusive request** (`port/rhi/rhi.h` (`rhi_set_exclusive_fullscreen`)). A stored
flag the next swapchain creation reads: allowed for Fullscreen, disallowed for Windowed and
Borderless. The window host sets it from the window mode before each mode request (`video_apply`),
at creation before `rd_init` makes the first swapchain, and when the window manager changes the
window (`window_fullscreen_event`) (`port/platform/window_host.c` (`exclusive_follow`)). The
swapchain is made again by the size event that follows a mode change; a change between Borderless
and Fullscreen at the same pixels has none, so `video_apply` makes it again itself (`window: the
swapchain made again for the M mode at WxH`). Vulkan on Windows: the instance enables
`VK_KHR_get_surface_capabilities2` (unless SDL already lists it) and the device
`VK_EXT_full_screen_exclusive` when both are offered (`port/rhi/vk/vk_device.c`
(`vkr_create_instance`, `vkr_create_device`); `VkrState.fullScreenExclusive`), and
`vkr_swapchain_create` chains a `VkSurfaceFullScreenExclusiveInfoEXT` into the
`VkSwapchainCreateInfoKHR`, `VK_FULL_SCREEN_EXCLUSIVE_DISALLOWED_EXT` or
`VK_FULL_SCREEN_EXCLUSIVE_DEFAULT_EXT`, and into the capability and present-mode queries the
swapchain is checked against (`vkGetPhysicalDeviceSurfaceCapabilities2KHR`,
`vkGetPhysicalDeviceSurfacePresentModes2EXT`, which the backend loads itself: volk declares it
only under `VK_USE_PLATFORM_WIN32_KHR`) (`port/rhi/vk/vk_swapchain.c` (`vkr_fse_chain`,
`vkr_surface_caps`, `vkr_present_modes_query`)). Without the request, the driver decides (the
extension's `VK_FULL_SCREEN_EXCLUSIVE_DEFAULT_EXT`: implementation-specific), and a driver may take
exclusive-style presentation for a frameless window that covers its monitor, which such programs
cannot hook. One line per swapchain creation whose state
differs from the last one logged: `rhi: swapchain exclusive fullscreen disallowed
(VK_EXT_full_screen_exclusive)`, `rhi: swapchain exclusive fullscreen allowed (the driver
decides)` or `rhi: swapchain exclusive fullscreen not available on this driver`
(`vkr_fse_log`). Without the extension (Linux, Android, macOS, lavapipe) nothing changes and
nothing is logged. D3D12 ignores the flag: its swapchain is DXGI's flip model in the window
(`port/rhi/d3d12/d3d12_device.c` (`rhi_set_exclusive_fullscreen`)).

After a graphics driver crash while the pipelines are built, the crash handler starts the program
again with `ICO_STARTUP_RETRY=<step>:<backend>`: `cache` deletes the loaded pipeline cache, `d3d12`
takes Direct3D 12 when the player chose no backend, `lazy` builds each pipeline when a frame first
needs it instead of before the first frame. `ico_window_open` takes the retry's backend unless the
player chose one, logs the step and skips the up-front pipeline set on `lazy`
(`port/platform/startup_retry.h`; `port/platform/window_host.c` (`ico_window_open`)).

`ico_window_pump` drains SDL's events once per vsync: the close button quits; F11, F12 and Shift+F12
are the diagnostic keys; Alt+Enter flips between Windowed and the last other mode (in memory, not
saved); a pixel size change reaches `rd_resize_output` and Auto aspect; a display change refits a
borderless window to the new display's bounds (`window: borderless refitted to its display`;
`ico_window_video_refit`), decides
the cap and present mode again and moves the vblank clock to the new
output (`port/platform/window_host.c` (`ico_window_pump`, `toggle_fullscreen`)). The window's
fullscreen state is read back from SDL, not the option, since the window manager can refuse a
request (`port/platform/window_video.h`; `port/platform/window_host.c` (`window_fullscreen_event`)).
A lost device shows one message box and ends the session (`device_lost_quit`).

**A video driver without a window manager (issue 253).** Under SDL's `kmsdrm` (a handheld with no
desktop) the window is the display, and SDL's Vulkan surface fails for a window that is not one of
the display's modes. So the start makes every try's window fullscreen at the display's own mode,
one line a start (`window: the video driver kmsdrm has no window manager, ...`), the option is
never written for it and the Window mode row shows Fullscreen and cannot be stepped. The rule goes
by the driver's name (`ico_window_display_only`, `ico_window_start_place` in
`port/platform/gl_switch_rule.c`); `port/platform/window_place.h` has the calls, the lines and the
cause in SDL's source. Tested by `gl_switch_rule` and `settings_test`; not run on such a device.

**The video driver.** SDL's video system is started by `ico_video_start`
(`port/platform/video_start.c`): the driver asked for by name, the Linux x86-64 order, the second
try and what each driver-dependent part of the window does on Wayland are in
[BACKENDS.md](BACKENDS.md#the-video-driver).

### The window's size at start

Android makes the window before the system bars are hidden and the turn to landscape is done. On
the Pixel 4 XL the window read 3040x1286 at its creation in some starts and 3040x1440 in others
with the same settings (its swapchain was 3040x1440 in every one), and every start-up check of the
renderer ran at the size read there: the checks' counts differ by size, so a check that passed at
one size said nothing about the other, and runs were not comparable. `window_settle`
(`window_settle.c`; the decision is `settle_size.c`, pure, `settle_size_test`) reads the window's
pixel size every 5 ms with its events taken, before the renderer is made, until it is settled: at
once when it is the display's size (either orientation of the display's mode), else when it has
held 250 ms without a change (a window the system keeps smaller than the display), else at 1500 ms
from the first read. One line says it:
`window: start-up size: 3040x1440 pixels (the display's size; the display 3040x1440; the first read
3040x1286, 4 reads, 1 change, in 21 ms): the renderer and its start-up checks are made at it`.
A size the window reaches while the renderer opens goes through the size event's path before the
first check (`window_size_recheck("before the start-up checks")`, then a frame begun and discarded
so the scene's targets are made at it); a size that changes later is the size event's, and the
checks that run again at a new SCENE size do (rd_fog_path.c `rd__fog_scene_remade`). Each check's
SCENE size is in the checks' round line ([RENDER_PERF_2.md](RENDER_PERF_2.md#the-start-up-checks-order)).
Elsewhere the size is read once, as before.

### The frame at start

The renderer is made at the game's first frame, so its start-up checks run at the SCENE size play
has. Before, it was made 512 x 512 GS pixels whatever the options asked, and the game's own latch
at its first step (`GsBase.c` `gsbHostFrameLatch`: the frame as wide as the display aspect asks,
448 lines at 60 Hz) made SCENE again at another size: on the Pixel 4 XL (3040x1440, aspect auto,
the window resolution, Full pixel) the start's SCENE was 3040x1440 texels for 512x512 GS pixels
at 5.9375 x 2.8125, play's 3042x1440 for 816x448 at 3.75 x 3.214 (the frame's exact width 810.67
at the window's 3040 columns and one guard texel a side, `rd__target_scale_of`), and the 23 checks
whose verdict holds at one SCENE size alone (`rd_fog_path.c` `kSceneRerun`, and the blend's) ran
again inside the game's first step, where the window's thread cannot draw the start-up screen:
3128 ms on a first start and 952 ms on a second (the recorded verdicts taken; the checks without
a record ran), measured there.

Both parts of the frame are known before the renderer is made:

- the height, from the disc and the boot's video mode (`sysconf.c` `ico_start_frame_height`): 448
  lines, or 512 on the European disc with `[video] video_mode = "pal50"`, the value the boot gives
  `systemStatus[0]` and `gsb_Init` turns into the screen's height. The disc is the one selected (a
  desktop mounts its game data before the window opens) or, on Android, the one named before its
  mount for the start-up screen's readers; with none named yet (Android's first start, `use_iso`)
  the setting alone decides, and a disc with no 50 Hz mode then makes a 448-line frame whatever
  it says;
- the width, from the display options at the window's settled size (`window_host.c`
  `window_start_frame`, through `ico_video_frame`, the function the game's latch calls), again
  after a size the window reaches while the renderer opens.

Two lines say them, and the renderer says at the game's first step that nothing ran again:

`ico_pc: start: the game's first frame is 448 lines high (60 Hz; SCES-50760): the renderer is made at it`
`window: start: the renderer's frame is the game's first, 816x448 GS pixels (aspect 2.111, the exact width 810.67, at the window's size 3040x1440 pixels): the start-up checks run at the size play has`
`rd: start-up checks: SCENE made again at 3042x1440 texels for 816x448 GS pixels, the size they ran at: none runs again`

A frame the game makes otherwise is a new SCENE size as any other, and the checks that depend on
it run again in a round of their own (`rd: start-up checks again: a new SCENE size, ...`): a disc
named only by its mount whose video mode differs from the setting, a save whose video mode differs
from the boot's, and every change in play (the resolution, the aspect, the window, the 50/60 Hz
row). What is left in the game's first step is the latch's own work: the named targets made again
at the same size and the pipelines of the scale looked up (`rd_reset_scene`); its time is not
measured. `rd_start_frame` and `rd_start_frame_base` hold both ways on lavapipe
(`rd_start_frame_test.c`).

## The stats lines

The window's 10 s and event lines (stats, pacing, presents, the step rule, the slow pictures) are
described in [DISPLAY_STATS.md](DISPLAY_STATS.md).

## Pacing

The loop runs on the game thread; with the [render thread](PLATFORM.md#the-render-thread) on, each
present it makes hands the picture over whole (`rd_present_post`: the interpolation, the walk, the
submit and the present on the render thread) after the one before it finished, so the next step
runs while the render thread makes and presents the picture; a change the step makes to the
renderer's state waits for the picture's walk. The alpha is the one the loop computed when it
posted (the present clock's value travels with the picture). Under the vsync lock with the
display's timing (present wait) each picture waits for its present, since the lock reads the
present's id right after it (`rd_submit_hold`).

`ico_window_pace(hz)` runs after every simulated vsync: it presents until the vsync's deadline (50
Hz PAL: 20 ms; NTSC: 16.683 ms) as often as the frame rate and vsync allow, then sleeps to it; more
than 100 ms behind (`RESYNC_NS`) the lag is dropped and counted instead of run off fast
(`port/platform/window_host.c` (`ico_window_pace`); `port/platform/window_present.c` (`pace`, `resync`))
but the part the pictures' reads left ([RENDER_THREAD.md](RENDER_THREAD.md#reads-longer-than-a-step)). A pacing rule is written in
`port/platform/pace_policy.c`, which has no SDL, so `pace_policy_test` and `pace_loop_test` drive it
with a fake clock and swapchain; the window only supplies its I/O (`port/platform/window_present.c`
(`pace`, `pace_locked`, the `lock_io_*` callbacks of `PaceLockIo`)). Three paths:

1. **Frame rate Original**: `rd_end_frame` makes each frame's one picture; the window only sleeps
   to the deadline (`pace`). The rule is a rate requirement: the game steps at the disc's rate (50
   or 59.94 a second) in real time whatever the GPU and the display, and the pictures float with
   their cost. With the render thread on, the picture is handed over as the other frame rates'
   are (`port/render/rd_thread.h` (`rd__replay_frame_post`), `port/render/rd_core.c`
   (`originalPicture`)): the render thread walks it, the submit thread submits and presents it,
   and the step goes on at once; its next renderer call waits only for the picture's reads (the
   walk, texLock, [PLATFORM.md](PLATFORM.md#the-render-thread)). The driver's present call holds
   the swapchain's lock (`port/rhi/vk/vk_swapchain.c` (`rhi_present`)) and the next picture's
   acquire takes it, so a picture posted while a present blocks would wait inside its reads, and
   the step with it: a Mali-G52 in a scene blocked 165-300 ms in `vkQueuePresentKHR`, and with
   the replay inside the step every second step lasted 55-230 ms and the game ran at half its rate
   (issue 179). Before a frame's picture the renderer asks the window on the game thread
   (`rd_set_replay_gate`, `orig_gate`, `port/platform/window_lines.c` (`window_orig_gate`)) with
   whether the render thread or the submit thread is still busy with the picture before
   (`rd__thread_picture_busy`): busy, the frame is neither replayed nor presented and the last
   picture stays (`port/platform/pace_policy.h` (`pace_original_gate`, `PACE_ORIG_BUSY`)). One
   present is in flight, the steps keep the disc's rate, and the pictures come about `1000 /
   (walk + present)` a second, a frame interval less at worst (a picture waits for the first
   frame closed after the one before is done). Without the render thread, parked, in sync, with a
   capture armed, or under `[dev] original_async = false` ([CONFIG.md](CONFIG.md)) the frame is
   replayed and presented inside the step, the game thread waiting. On both, a frame whose step is
   already a whole period or more past its due time at that point (the late arm of the timer
   path's skip) is neither replayed nor presented, and the last picture stays on the screen
   (`port/platform/pace_policy.h` (`pace_original_present`, `PACE_ORIG_LATE`)). A
   keep frame (a fade or a menu drawn over the picture before it) is always drawn. The skipped
   frame's step ends at once and pays back a period of the debt, so a picture of G ms against a
   period of P ms comes about `1000 / (G + step)` times a second (all of them while a step and its
   picture fit the period), the steps stay at the disc's rate, and the lag behind real time stays
   under a period plus one picture: the audio's 120 ms lead ([AUDIO.md](AUDIO.md#the-outputs-clock))
   is not reached for a picture up to about 70 ms. There is no "never two in a row": a skipped
   frame is never shown later, and a picture over two periods needs two skips to every present.
   The swapchain takes mailbox where the surface offers it, as the timer path does (`video_settings`),
   so that present never waits for the display (on the submit thread, or inside the step where the
   picture is replayed there); FIFO only without mailbox
   (Direct3D 11 and 12, OpenGL, some surfaces), where a wait for the display shows as a late step
   and the next frame's replay is the one left out. A replayed frame draws the same picture as
   before (the gate decides only whether it is replayed: Original at 4:3 1x stays the camera's
   picture, the console's except inside triangles it dropped, VD-29); the tools and tests set no gate and replay every frame inside the step. Since the gate
   skips the replay itself, not only the present (the timer path's skip still replays), an effect
   that reads the previous picture (a motion blur's history, an after-image pass) advances once per
   drawn picture, not once per game step, on a GPU too slow for every picture, and a skipped
   frame's texture uploads and decode settles wait for the next replay (review finding 7: a known
   change of look on a slow GPU, not a defect).
   A keep frame (every frame of a stage change's fade and load, the boot card check, the ending)
   that the gate presents while the render thread is busy still waits inside the step for the
   picture before, its present included, before it is handed over, so an acquire never waits
   behind a present inside a picture's reads; the 10 s line counts it in `N waited for the
   picture before`. On every Android device (the device table's `PRESENT_FREE`, row `android`,
   issue 179; with the frame slots apart) the submit thread may wait for a picture's GPU work to
   end before its present, outside the swapchain's lock (`port/render/rd_submit_thread.h` "the
   GPU's end first", `rhi_wait_submitted`): the Mali-G52's present returns at the end of GPU work
   (the picture before's), and with the lock held through it every picture of more GPU time than
   the tick made the next frame busy. It does only where the first Original presents show the
   driver's present waiting for the GPU (16 calls of 2 ms or more begun with the picture
   before running, 14 back with its work ended; the owner's Pixel's short calls never count, and its counts start again every 256). While that wait runs with no job behind it the gate is not told busy and the hand-over
   waits for nothing (a keep frame neither): the next picture is walked, acquired and recorded
   beside it and submitted after that present, so the GPU still holds one picture at a time and
   pictures of G ms over the tick come about `1000 / G` a second (`rd_tex_test`
   `threadPresentFree`). Its lines: `rd: submit thread: with Frame rate Original each picture's
   GPU work may be waited for before its present, ...: decided from the first 16 Original presents
   ...` and the verdict's `rd: submit thread: N of 16 Frame rate Original presents ...`
   ([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#issue-179s-judging-lines)). The
   lines: at each start `rd: render thread: with Frame rate Original
   each game frame's picture is handed over as the other frame rates' are: its submit and present
   run on the submit thread; ... but a kept frame (a fade, a load) still waits for the picture
   before, its present included ...` (or `... is replayed and presented inside the game step, the game
   thread waiting ([dev] original_async = false)`); the 10 s game-thread line's `(closing a frame
   ...; its picture handed over in 0.6 ms (longest 14.2 ms; 3 waited for the picture before, 31.0 ms
   in all; 12 skipped: render thread busy); presents waited inside the step: 0 (0.0 ms))`; the 10 s
   line's `steps late N (frames not presented M: the step late L, the render thread busy B;
   frames handed over while the picture before waited for its GPU work G)`; a slow
   step's `, the picture handed over 0.5 ms (0.0 ms waiting for the one before)`, `, the picture
   replayed inside the step 165.6 ms` or `, the picture not presented (...)`; a present that blocked
   `window: a present blocked N ms in the driver's present call (...; on the submit thread)` or `(...;
   inside the game step)`. `pace_policy_test`'s `testOriginalSplit` holds the hand-over's rates:
   walks of 5 to 40 ms and presents of 1 to 300 ms, the game at 50 steps a second within 2 % and no
   resync, the pictures between `1000 / (present + walk + a frame interval)` and `1000 / (present +
   walk)` a second; the same 320 ms picture inside the step resyncs. `rd_tex`'s `threadOriginal`
   checks the threading and the bytes.
   `pace_policy_test` (`testOriginalRule`, `testOriginalLoop`) holds the rates: 9 to 17 ms a
   picture at 20 ms every frame presented, no skip; 20 to 90 ms 50 steps a second of real time,
   about `1000 / (G + 1)` presents a second, no resync; without the skip a 30 ms picture ran the game
   under its rate. Issue 123's case: without the skip a 25-45 ms picture (an Adreno 740 at 3x)
   runs the game under its rate, the audio reaches its bound and holds back, and the title's sound
   comes and goes.
2. **The timer path** (any other frame rate without the lock): presents at the current alpha until
   the deadline. No further present of a frame already shown once the deadline has passed, while
   presents are slow, off the screen, (except with a cap equal to the refresh) when the last
   present's cost would end past the deadline, or past the
   [present allowance](#the-present-allowance) (`pace`). Presents are slow when the median of the
   last 8 present costs is above `max(refresh, period) + period / 2` (a refresh more with an effects
   program loaded), entering after 3 such presents in a row and leaving below 80 % of it
   (`port/platform/pace_policy.h` (`pace_slow_present`, `pace_slow_threshold`)). Presents that
   hold the next step back keep the game below real time until the pacer drops the lag, so a new
   frame found past its deadline is left unpresented (the next step runs at
   once and the next present shows the newer frame) when the next step is already a whole period
   late (the step debt: the time against its due time, as "step late max" measures it; the late
   arm) or presents are slow (the slow arm); the same frame may stay unpresented at the following
   steps while that holds, and the frame after a skipped one is always presented, so the picture
   keeps at least every other frame. A game at 30 frames a second closes a frame every second step,
   so a frame skipped at one step and presented at the next would save nothing: on a renderer whose
   presents take longer than two steps (a GPU-bound phone at 2x, 39 ms a present against 33.4 ms)
   the frames go unshown one at a time and the game keeps real time instead of falling behind until
   a resync (`pace_policy_test` (`testLateSkipLoop`)). A single late present on a renderer that keeps
   up, less than a period behind, never skips. The late arm reads the loop's own lateness, not the
   audio queue, on either audio clock, so it holds with or without sound
   (`port/platform/pace_policy.c` (`pace_late_skip`, `pace_skipped_last`), called from `pace` with
   `s_pres.skipOpen` and `s_pres.skipFrame`; any present closes the skip, the lock's too,
   `lock_io_present`). The first stats line counts the block's skips by arm.
3. **The vsync lock** (below; a frame rate equal to the display's refresh: Android's default 60 on a
   60 Hz phone takes it), with the late arm of the same skip.

**The present gap** on the timer path: "uncapped" with vsync on is a sixteenth of a refresh less
than one refresh, and in mailbox mode never fewer than sixty presents a second whatever the display
reports; a numeric cap is `1 / cap`, except a cap above the refresh in mailbox mode, which takes
"uncapped"'s gap (`pace_cap_above_refresh`: 120 on a 60 Hz screen presents once a refresh; not a cap
equal to the refresh, 60 on 59.94 or 60.00; under FIFO the cap keeps `1 / cap`): the display shows
no more pictures than its refresh, and the rest took the GPU time the shown ones need; "uncapped"
without vsync is 0 (back to back) (`port/platform/pace_policy.c` (`pace_present_gap`)). The gap counts on a grid (`pace_next_present`:
the next present is the last one's due time plus the gap, so a late wake-up does not push every
later one back; a stall restarts the grid).

**Cap versus refresh.** `pace_cap_equals_refresh` treats a numeric cap as the display's rate within
0.5 Hz, and up to 1 Hz above a whole reported rate of 100 Hz or more (Windows cuts such rates down:
a 143.9 Hz screen reads 143). SDL turns Windows' whole 29, 59 and 119 into x / 1.001, so a rate that
reads as a whole 59 is a true 59.00 Hz mode and keeps the 0.5 Hz bound
(`port/platform/pace_policy.h` (`pace_cap_equals_refresh`)). With vsync on and interpolation, a cap
equal to the refresh takes the vsync lock when it is a whole multiple n of the simulation's rate
(`pace_lock_presents`: within 1 %; 60 and 120 on 59.94, 50 and 100 on 50) and n refreshes are within
1 % of the simulation's period (`pace_grid_period_ok`). A cap equal to the refresh without a whole
multiple (144 on 59.94) presents FIFO with no gap: the blocking present is the timer, and when the
refresh is shorter than the period `pace_fifo_hold` holds back a present that would return on a
vblank past the deadline, a new frame at most once and never once the deadline has passed
(`port/platform/window_host.c` (`video_settings`); `port/platform/window_present.c` (`pace`); `port/platform/pace_policy.c`
(`pace_fifo_hold`)). Any other cap prefers mailbox (`rhi_prefer_mailbox`).

**A window smaller than the display** (Windowed) paces the same:
the lock and the present mode are decided from the display's refresh, not from how much of the
display the window covers (`video_settings`), the presenter boxes the picture into any output size
(`port/render/rd_present.c` (`rd__present_box`)), and the vblank clock is the output's
(`port/platform/display_clock.h`). When the desktop compositor composes the window a present is
shown one composition later, about one refresh more latency than a window flipped to the display; how well the lock
holds its phase there has not been measured on hardware: the 10 s `lock held` line is the check.

### Further presents and the game step

With the [render thread](PLATFORM.md#the-render-thread) on, a further present (a picture between
the game's frames, of a frame already shown) is held only when it would make a game step miss its
own period: the user's rule, "just give pictures when they can". The game steps every vsync (16.7
ms at 60 Hz), and its frame is two steps of different kinds: the step that closes a frame carries
the game's work for the next one (8-10 ms of 16.7 on the PowerVR phone: every slow step line of
its log is at the vsync that closes a frame), the step between frames under 1 ms, with no renderer
call during play (4-17 read waits a 10 s block there, although the frame's own picture's reads ran
past that step nearly every frame). A picture the render thread is making holds the renderer's
state until its reads end, and the next step's first renderer call waits for them; a step that
starts a few ms late that way still ends inside its period. So a further present may start the next
step late by up to `period - (step + 2 ms)`, the step being the typical time of its own kind
(`pace_step_plan_ns`) and 2 ms the margin for what that time does not see (the pump, the pacer's
wake, the audio callback and other threads on the core). When the next step closes a frame, the
step after it, behind that new frame's own picture (never held: every frame is shown), must fit
its own period too; when the next step is one between frames, no new frame's picture follows it
and its own slack is the whole test. The window knows which step closes a frame from the game's
frame length in steps (the last two frames' closes apart; past four, after a load or a pause, not
known: every step is then planned as one that closes a frame) (`pace_step_closes`).

Each kind's typical time is a decaying mean (an eighth of the way a step of that kind) and half
its deviation, at most a quarter of the mean (`PaceStepTyp`, `pace_step_typ_note`,
`pace_typ_share_ns`; the whole deviation planned a phone's 9 ms closing step at 9.9-12.0 ms, a
deviation of 1-3 ms; a 15 ms one among 9 ms ones now plans the next at 10.7 ms where the whole
deviation planned 11.7, back to 9.5 ms 16 steps later). A step with the game's loading work (disc reads,
texture decodes, pipelines made: what `window_hold_line` names) is left out, and so is a step over
the period whose kind's step before was not (an isolated long step: a bug report's capture, a
stall); two in a row are the scene's time and count. Before this the plan was one recent maximum
for every step (its longest lately, falling an eighth a step): on the phone 7.4-9.4 ms for the
step between frames too, so its slack looked like 5 ms instead of 14, and nearly every in-between
picture was held (30-31 presented fps where the GPU made 38-43). One mean of both kinds and its
deviation would read 8.6 ms, no better; by kind the phone's load reads about 9.2 and 0.5 ms.

The render thread's times the rule plans by are typical times too, not the longest lately
(`PaceRtTyp`, `pace_rt_typ_note`; `port/platform/render_thread.c`): a picture's reads (the
hand-over), its whole job, its reads less their waits, its interpolation and the submit thread's
job are each a decaying mean, a sixteenth of the way a picture (a picture's weight is under 2 %
after 60), and half its deviation, at most a quarter of the mean. A picture over twice the mean
whose picture before was not (a spike: a pipeline's first use, a stage's textures) counts as twice
the mean, so it raises the plan by its share only (a 100 ms picture among 10 ms ones: 11.9 ms,
back to 10.2 ms 60 pictures later); two in a row are the scene's time and count in full. The
present call's wait keeps its recent longest (`pace_rt_estimate`), since its hold is for the long
ones. Before this every one of them was its longest lately, falling an eighth a picture: on a
PowerVR phone the rule planned reads of 10.2-17.7 ms, 5.0-8.7 ms of them the interpolation,
where the same 10 s blocks' means were about 10 and 3.3-4.0, and held 529-589 pictures between
frames a block (30-32 presented fps at 24-26 ms GPU pictures). A picture that runs longer than
typical is what the back-off below is for: the floor, the widened margin, the third miss's strict
plan. The model at that phone's numbers (reads of 10 ms with a deviation of 2.5 ms, the closing
step 9 ms, the step between 1 ms, a submit of 8 ms, 24 / 25 / 26 ms GPU pictures, over 100 s)
gives 41.0 / 39.5 / 38.1 presented fps where the longest gave 34.8 / 34.4 / 34.3 (the GPU makes
41.7 / 40 / 38.5), 14 / 21 / 2 steps missing their period in 100 s (7 / 7 / 0 over the floor,
the latest 2.8 / 3.4 / 1.3 ms past it), one fall-back of 120 steps in the first 10 s while the
means learn, and the game's clock at most 7.0 ms behind, so the sound, up to 120 ms ahead, is
never held back (`pace_loop_test` `testRc11`; `docs/port/evidence/pacing/pace4/`). The 10 s
clause shows the plan's inputs: `a picture holds the renderer for R ms typically (its mean M ms and
half its deviation of D ms; ...)` and `the steps planned at X ms closing a frame (its mean M ms, its
deviation D ms) and Y ms between frames`.

Over the game's frame this is the frame's budget: the closing step may start late by its own
slack (period less its time and the margin, 5-6 ms on the phone), the step between by most of its
period. A frame's two pictures chain the closing step, the frame's own picture's reads, its submit
on the submit thread and the further picture's reads past its interpolation (on the phone 9.5 +
0.1 + 12 + 7 + 7.8 = 36.4 ms against the frame's 33.4 at 12 ms reads); the lateness that chain
leaves past the frame's period carries into the next frame until a further picture is held. So no
step ends past its period, the game's clock is never more than the closing step's slack behind
(the 10 s line's `step late max`), and the sound, which the game feeds up to 120 ms ahead
([AUDIO.md](AUDIO.md)), is never held back by it. Two stricter and looser readings were modelled
at the phone's numbers and not taken: never starting the closing step late (the frame's chain
must fit 33.4 ms with its margin: held at 12 ms reads, 30 presented fps, two pictures a frame only
at reads under about 9.3 ms with a 9 ms closing step, or a closing step under about 4.5 ms at 12
ms reads) and letting the game's clock fall up to a whole field
behind (the closing step then ends past its own period by design and the miss counts move to the
frame's end): at the phone's 25 ms GPU pictures 39.8 presented fps against the rule's 39.2, 45-54
against 40-50 where the GPU has time to spare, for up to a field more input latency and the
back-off's misses redefined (`docs/port/evidence/pacing/pace3/rc10_cells.py`, `lag_trace.py`).
Planned step by step, the rule steps at a bound instead of following the cost: two pictures a
frame while `S + 2R <= 3P - S - 2 ms` and the step after's start `2S + 3R <= 4P - B - 2 ms` (S the
closing step's plan, B the step between's, R a picture's reads), one otherwise (`clock_trap_test`:
with S = 12.5 ms 60 a second at reads of 11 ms, 30 at 12 ms). The owner's Pixel crossed it in the
cage ([ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#one-picture-a-tick-and-the-worst-second-the-owners-pixel)),
and the Steam Deck at the waterfall (issue 230: a 5 ms closing step, reads of 17-20 ms, 60 to 30 a
second; one picture more every other frame, 45 a second, kept every step inside the frame). So the
window plans **the frame whole** (`pace_step_frame_planned`, `PaceRtAsk.afterBetween`): asked
before a closing step whose step between after it waited for no picture's reads last time (in play
it makes no renderer call), the closing step may start late by `2P - (S + B + 2 ms)`, ending past its
own period while the step between still ends inside its own, and the test of the step after reads
the new frame's hand-over alone; step_note judges that closing step by the frame's end less B
(`pace_step_end_by_ns`). The rate then follows the cost to `(2P - S) / R` pictures a frame: 49, 47,
44 and 42 a second at reads of 17-20 ms there, steps starting up to 12.5 ms late, none missing the
frame (`pace_rate_test`). A step between that waited plans the next frame step by step. The 10 s
step rule line counts `N asked with the frame planned whole ..., M of them held`; a hold's trace
says `the frame planned whole: it may start X ms late`. The plan also reads a picture posted and
not yet taken by the render thread as in progress from its post (`pace_rt_plan_since`; before, the
ask right after each hand-over saw the render thread idle and moved the pipe back: the Deck's
`corrected ... in 598 asks (15.7 ms on average)`), and the slot ahead as the render thread runs it
(`rd_thread_slot_ahead_on`, any thread: it read false on the game thread with Vulkan's submit thread).
The timer path's decision order (the late skip, the FIFO hold, the idle ask, the guard, the step
rule, the allowance, the gap, the even cadence, a new frame's wait) is one pure function,
`pace_policy.c` `pace_timer_next`, that `window_present.c` calls a turn of its loop and acts on (the
waits, the counts, the per-picture rows); `pace_rate_test` drives the same function on its
simulated clock, so the rate cells test the decisions the window ships.

A new frame's hand-over waits for the render thread (its slot ahead: the GPU's end of the picture
before) only up to the step's deadline; not idle by then, the frame is not presented this step.
Before, its drain ran past the deadline and a GPU slower than two frames a picture slowed the game
itself (18.9 game frames a second at 90 ms in `pace_rate_test`'s model); now pictures are dropped.
The render thread's times say how long a picture's reads will take: its interpolation, its waits
for the submit thread and for the GPU's slot fences (2 pictures in flight at most), at the GPU's
measured time a picture, and its own reads (`port/platform/pace_policy.h` (`pace_rt_further_ask`,
`pace_rt_step_miss`, `PaceRtPipe`, `PaceStepEst`); [PLATFORM.md](PLATFORM.md#the-render-thread)).
A step that ends past its deadline anyway because of the pictures (an estimate that was wrong: a
stage's first textures, a burst of slow pictures) is answered in proportion to its lateness L
(`pace_step_est_note`, `PaceStepEst`):
- L under the floor, 2 ms (the rule's own margin, `PACE_STEP_MISS_FLOOR_NS`), changes nothing:
  it is the scheduling noise the margin is there for.
- L over it widens the margin by L: the step's time the rule plans by is its estimate plus the
  widening, so the slack is `period - (step + 2 ms + widening)` and the next pictures are held
  that much earlier; the widening falls an eighth a step (gone under 1 us), so a 15 ms miss's
  widening is under 2 ms after 17 steps.
- A miss over the floor counts toward the back-off only when it was the plan's doing. It is judged
  two steps after its own (`PACE_STEP_JUDGE_AFTER` + 1), once the GPU's records of the pictures
  around it are in (a record comes when its frame slot is used again, two pictures later;
  `pace_step_est_gpu`, from `window_host.c`'s `perf_drain`). If one of the records that came from 3
  steps before its step to 1 step after it (`PACE_STEP_JUDGE_BEFORE`, `PACE_STEP_JUDGE_AFTER`) took
  more than 7/4 of the median of the 8 records before it (the GPU's time a picture the rule plans
  the slot fences by), it is an outlier miss: a picture the GPU took far longer than the ones around
  it on the same scene, which no plan from typical times can foresee. It is not counted, and its
  widening of the margin is taken back. Otherwise it counts as before. The 7/4 lies between a real
  rise in the picture time (20 ms after 13.5 is 1.48x, and it moves the median within about 5
  records) and the slow pictures of the owner's phone log on the old bridge (26-39 ms against a
  median of 13.5: 1.9x and more). A picture whose own reads on the render thread (its job's reads
  less their waits for the slot fence and the submit thread) ran over 7/4 of their typical before
  it makes a miss around it an outlier miss the same way (`pace_step_est_reads`; `render_thread.c`
  keeps the longest such picture until the game thread's step takes it,
  `ico_render_thread_take_reads_over`): an upload or a long interpolation at a camera cut, which
  no plan from typical times can foresee either. Without it the phone's cutscenes (a test build's
  run at Frame rate 60) counted nearly every miss the pictures made (14 of 16 in a hall block, 115
  of 121 in another), their closing steps waiting 35 to 119 times a block for a picture still in its
  interpolation (15 ms on average), and planned 44 to 541 steps a block at the whole period, 6 to
  76 pictures lost a block. `pace_rate_test`'s `testPhoneCutscene` (the phone's slots, a closing
  step of 7 ms +-40 %, reads of 14 ms +-30 % a third of them the interpolation, the GPU 21.9 ms
  +-30 %, 5 and 10 % of the pictures 20 ms more reads): the rule before 0.94/0.93 and 0.86/0.88 of
  the allowed at Frame rate 60/Uncapped with 62 to 433 of 1798 steps backed off, now 0.95/0.95 and
  0.92/0.92 with none (bar 0.9; what is left is the late steps the long pictures make themselves).
  A picture that is slow often enough to raise its typical is not an outlier, and its misses count.
- Only the third counted miss within 300 steps (`PACE_STEP_MISS_WINDOW`) plans the whole period,
  the rule before it (the reads by the next step's due time), and for 120 steps at most
  (`PACE_STEP_BACKOFF_STEPS`). The back-off ends on evidence before that. While backed off, the
  first further present asked for each game frame (the one the back-off holds) is also judged by
  the normal plan, with the same reads, GPU time and margins (`pace_step_normal_fits`). Once that
  picture would have fitted for half a second of frames in a row (`PACE_STEP_FIT_NS`, counted in
  the game's frames: 15 at 30 a second, `pace_step_fit_frames`), the back-off ends
  (`pace_step_est_frame`). A frame whose picture would not have fitted (the normal plan holds it
  too, or the picture in progress ran past its estimate) starts the run again, and so does a
  counted miss. So pictures that do not fit two a frame keep it to its limit, and the rate floats
  with the picture time either way. Only the frame's first ask is judged. A later ask of the same
  frame comes only because the first was held, after the hold has drained the GPU, a state the
  normal plan never reaches. The model's sustained 20 ms overload ended 27 back-offs in 30 s by such
  asks, each followed by new misses, at 1.3 % fewer pictures than before.
- The back-off is held only while it brings the steps in on time (`PACE_STEP_END_MISS`). Its own
  steps that miss by the pictures over the floor are counted from its first start (a restart by a
  further third counted miss keeps them); the third within 300 steps, as often as the steps that
  began it, ends it, and the counted misses that began it go with it. No back-off begins again
  (`restRefused` counts the third counted misses refused) until the pictures' misses over the
  floor stop for 300 steps (`PaceStepEst.missRest`). Why: where the closing step waits for the
  frame's own picture (a render thread at 20 to 28 ms of reads a picture, the second cutscene's
  hall on the Pixel 4 XL: 372 of 600 steps backed off in one 10 s block with 65 misses of the
  pictures', stage 40's 538 with 337 missed steps) the back-off holds only the further presents,
  so its steps go on missing and it was begun again by its own misses, 120 steps each time, at a
  cost of 0.16 to 0.90 s of the GPU's time a block. The cell (`pace_rate_test`
  `testPhoneBackoff`: the phone's slots, reads 24 ms +-50 %, the GPU 27.1 ms +-15/30 %, the
  closing step 5.7 ms, the wake 0.09 ms, Frame rate 60 and Uncapped): the rule before held 1159 to
  1629 of the 1798 steps at the whole period, 0.875 to 0.893 of the lower of the rate asked,
  1000 / G and (2P - S) / C a frame; now 0 to 114, 0.927 to 0.940 (bar 0.9), the game's rate
  29.96 to 29.97, more steps late (144 to 222 against 129 to 155: the misses the back-off did not
  stop, now without its holds). Every other `pace_rate_test` cell gives the same output, and
  `pace_loop_test` the same pictures and misses (fewer steps at the whole period where a GPU over
  the period missed every step whatever the plan: 9 to 11 of 6000 against 5985 to 5992).

Before this, every miss over the floor counted, and the back-off lasted 120 steps, doubled by
each further one up to 480 (8 s) and halved by 300 steps without one. On the owner's phone on the
old bridge (stage 6, the render thread on the mid cores) that turned a few misses into 8 s
at 48 presented fps between stretches at 59: three back-offs of 480 steps covered 590, 32 and 394
of three blocks' 600 steps. Some of those misses came with single GPU pictures at 26-39 ms where
the median was 13.5, every pass slower by the same factor, on an unchanged scene
(`docs/port/evidence/opening/BRIDGE_STABILITY.md`). Now a wrong estimate costs one late step and a
few steps of a wider margin, a slow picture of the GPU's costs its own lateness, and a load that
keeps the plan's misses coming costs at most 2 s of the strict rule at a time, about half a second
once the pictures fit again. It is never the state of steps 40 ms late with the sound held back.
The model (`pace_loop_test` `testBackoffEvidence`; vsync off, uncapped, a 120 Hz mailbox, a 4.5 ms
step, 6 ms reads) gives these presents in 10 s:

| GPU time a picture | 9 ms | 12 ms | 13.5 ms | 17 ms | 20 ms | 25 ms |
|---|---|---|---|---|---|---|
| presents (the GPU makes) | 1080 (1112) | 835 (834) | 743 (741) | 590 (588) | 502 (500) | 401 (400) |
| steps at the whole period (the back-off before) | 0 (0) | 0 (0) | 0 (0) | 121 (241) | 0 (0) | 124 (484) |

The other cells of the model:
- 13.5 ms with one picture in 20 at 2.5x: 6896 presents in 100 s, what those pictures cost (6898),
  with no back-off. The back-off before gave 6052, with 5664 of the 6000 steps strict.
- Three misses the plan made: one back-off, ended after 29 steps.
- 20 ms pictures for 2 s, then 13.5 ms: the back-off ended 38 steps (0.63 s) after the overload,
  where the back-off before held 83 steps.
- 20 ms pictures from then on: every back-off ends at its limit, with the GPU's rate.
- A GPU varying from 9.1 to 19.4 ms around 13.5: 2751 presents in 40 s, where the back-off before
  gave 2529.

In every cell the game's clock is within a refresh of where it was with the back-off before. A
phone's log is why there is a floor and a count at all: with every miss of the
pictures' doubling the strict plan up to 1920 steps, misses of 0.0-0.6 ms among them, 478-600 of
every block's 600 steps ran the rule before at 30-41 presented fps where the GPU made 34-45. The
model at that phone's numbers (a 4.5 ms step, 13 ms reads,
25 ms GPU pictures, a picture 12-26 ms slower than its estimate every 250 steps) plans no step at
the whole period where the rule before planned 5819 of 6000, and gives 39-40 presented fps where it
gave 30 (`pace_loop_test` `testBackoffCause`; `docs/port/evidence/pacing/fixbackoff/`, re-run in
`docs/port/evidence/pacing/pace4/c_cells.py`).

A miss is the pictures' only when their holds on the step (the presents running past its start,
its waits for a picture's reads) are at least the floor and at least its lateness
(`pace_step_by_pictures`): misses of 0.0-0.1 ms with the presents 0.3-0.4 ms past the step's
start and no wait (that phone's log) are noise, the game's. A miss of the game's own (a long step, a load, a compile,
a bug report's capture, the disc, or the lateness a long step carries into the next start) changes
nothing (`pace_loop_test` `testBackoffCause`). The 10 s line's `game thread:` clause counts the
holds (`would have made the step miss its period`), the steps started late by the pictures (with
the longest) and the steps that missed their period: `N (P the pictures': S under 2 ms, W widened
the margin, B the third in 300 steps; G the game's own; latest L ms past it; Y steps planned at the
whole period after the pictures')`. The widened ones are followed by `(B counted
toward the back-off, C outliers at X ms against a typical Y ms)`, X being the block's slowest
outlier picture, and the steps at the whole period by `(back-offs ended: E by the pictures between
frames fitting, M at the limit of 120 steps, O by their own steps' misses; R not begun after one
so)`. Each miss names what it did (each first 8, then
every 100th):
`window: step rule: a miss the pictures caused under 2 ms (late by L ms, R ms of it waiting for a
picture, P ms the presents ran past the step's start): inside the rule's margin, nothing changed;
...`, `window: step rule: the margin widened by L ms to W ms after a miss the pictures caused (...;
K counted toward the back-off in the last 300 steps): ...; whether it counts is judged in 2 steps,
by the GPU's times of the pictures around it; ...` and `window: the game step missed its period by
... the game's own time, not the pictures' ...`. What each judging did has its own line:
`window: step rule: an outlier miss, not counted toward the back-off: the miss 2 steps ago (late by
L ms) came with a picture the GPU took X ms against a typical Y ms (...)`, or, by a picture's reads,
`... came with a picture whose own reads on the render thread took X ms against a typical Y ms
(over 7/4 of it, among the pictures from 3 steps before it to 1 after); N outlier misses so far (R
by a picture's reads), C counted`, `window: step rule: the
miss 2 steps ago (late by L ms) counted toward the back-off (the GPU's longest picture around it X
ms against a typical Y ms: no outlier); K counted in the last 300 steps (the third begins it)`,
`window: step rule: back-off of at most 120 steps after the third miss the pictures caused within
300 steps, each counted (no outlier picture around it): 2 steps ago late by L ms (the GPU's longest
picture around it X ms against a typical Y ms), ...: the pictures between frames planned at the
whole period until a frame's picture between frames would have fitted the normal plan 15 frames in
a row; ...`, and its end, `window: step rule: back-off ended after N steps: the pictures between
frames fitted in 15 consecutive frames (half a second of 33.4 ms frames); ...` or `window: step
rule: back-off ended at its limit of 120 steps (the pictures between frames fitted in the last K
consecutive frames of the 15 needed); ...` or `window: step rule: back-off ended after N steps: its
own steps missed by the pictures 3 times within 300 steps, as often as the steps that began it (the
whole period did not bring them in on time); none begins again until the pictures' misses over 2
ms stop for 300 steps; K ended so`, and a refused one `window: step rule: a third counted miss
within 300 steps began no back-off: one ended by its own steps' misses and the pictures' misses
over 2 ms have not stopped for 300 steps since; K so far`.

The rule is a rate requirement ([Pacing](#pacing)): `pace_loop_test` (`testStepRule`) asserts the
presents in 10 s for 300 game frames by the render thread's reads, at a uniform 4.5 ms step with
the submit thread: reads 10 / 12 / 13 / 15 / 17 ms give 700 / 600 / 550 / 447 / 301 (the rule before:
600 / 600 / 301 / 301 / 301); two a game frame while the reads fit the period less the step (12.18 ms
there), past it as many as keep every step inside its period, and none misses it. `testFrameShape`
asserts the frame's two kinds of step at the phone's load (12 ms reads, a 7 ms submit, the closing
step 8-10 ms, the step between 0.5 ms with no renderer call): 450 / 423 / 392 / 376 presents at
21.7 / 23 / 25 / 26 ms GPU pictures where one estimate for every step gives 390 / 389 / 376 / 374
(the GPU makes 461 / 435 / 400 / 385), and with 8 ms GPU pictures, a closing step of 8.5 / 9.5 ms
and reads 8 / 10 / 10.5 / 12 ms, 602 / 600 / 600 / 500 and 601 / 600 / 597 / 450 (one estimate:
653 / 600 / 600 / 391 and 601 / 600 / 552 / 301); no step misses its period and none starts later
than the closing step's slack. Those reads are measured with their waits for the GPU and the
submit thread, which vary from picture to picture, so their typical time is under their longest
even at a steady load (the recent longest gave 450 / 423 / 392 / 376 and 601 / 600 / 600 / 450,
601 / 600 / 596 / 400).

**The fence the pipe predicts.** A further picture's reads wait for the GPU's slot fence of the
picture two before it (2 in flight). The picture before's fence (one in flight) is predicted only
with the submit thread off and the presents behind, the present call's wait at its recent longest
half a refresh or more (`pace_rt_pipe_behind`): there a present that waits for the GPU's earlier
pictures holds the render thread's next picture. With the submit thread on, the present and its
wait are the submit thread's job, which the next picture's first graphics call already waits for,
and the GPU keeps two pictures in flight. Before this the picture before's fence was predicted
whenever the presents were behind, and on a phone in stage 6 the submit thread's present
waited 2.2 ms on average and its recent longest 4.5-7.6 ms, over half the 120 Hz refresh most of
a block: every further picture then waited in the plan for the frame's own picture's whole GPU
time (21.7 ms and more) and was held, 32.6 and 31.0 presented fps at 21.7 and 29.5 ms GPU spans
where the block with presents under half a refresh made 44.6 at 22.4 ms, the GPU's own rate. The
model at those blocks' typical times gives 30.2 / 30.1 presented fps with the presents behind all
the time, 41.0 / 46.2 / 34.0 with the fence at two in flight whatever the present waits (the GPU
makes 44.6 / 46.1 / 33.9), with no step missing its period at the two slower blocks
(`pace_loop_test` `testRc12`; `docs/port/evidence/pacing/pace5/`). With the frame slots apart
(the Vulkan backend with the timeline sync) the submit thread's job is not before the next
picture, so the render thread's plan gives it as 0 and says the thread is on beside it
(`IcoRtPlan.submitOn`, `PaceRtAsk.submitOn`); a build that read the 0 as the thread off planned
the picture before's fence again: a phone at the Original preset (512x448, the GPU 14.8 ms a
picture, the reads 8.7 ms, a 3.4 ms closing step, the presents waiting 8.4 ms at the longest)
predicted it in 595 of 770 asks, held 540 and showed 45.6 presented fps, the Enhanced preset at
848x448 45.5. The model of those blocks gives 46.0 / 45.1 with that reading and 67.1 / 65.7 with
the thread on, the GPU's own 67.6 / 68.5 (63.3 at the Original preset with the GPU's time
alternating 21 / 8.6 ms a picture, as that phone's slow replay lines show), 54.5 at 1696x896
(the GPU's 56.2) and 43.1 / 45.8 / 33.9 at the native blocks above (`pace_loop_test` `testRc13`;
`docs/port/evidence/pacing/pace6/`). The line `window: step rule: the submit thread on (the
frame slots apart|the next picture waits for its job): the further pictures planned with two
pictures in flight, ...` (or `... off: ... the picture before's fence ...`) says which reading the
rule took, once each time it changes; the sum line's `the fence of the picture before predicted
in 0: the rest the submit thread's wait` says the same per block. The pipe's GPU time a picture
is the median span (above): from the replay's start on the GPU to its fence when the spans do not
overlap (`window: GPU between replays`), which is what the pipe adds to the later of the reads'
end and the picture before's fence. If the GPU's real time were under the spans (a wait the spans
counted that did not delay the fence), the rule would hold at the spans' rate and no lower: at the
Original preset 67.7 presented fps with 2 or 8 ms GPU pictures read as 14.8
(`docs/port/evidence/pacing/pace6/overstate.py`). With the driver's
back-pressure itself (a present that returns only once the GPU finished the picture before), the
submit thread's job carries the wait and the plan sees it there (26 ms pictures: 376 presents in
10 s where the picture before's fence gave 320; the GPU makes 385; no step missing its period).

**The presents-behind hold reads the submit thread too.** On the paced path (vsync on with a
mailbox, or vsync off with a cap; not as made) a further present is also held while the present
call's wait at its recent longest is half a refresh or more (`PACE_RT_BEHIND`). That hold is for
a blocking present on the render thread, which holds the next post's drain with it, so it
applies only with the submit thread off, read as the pipe's fence reads it
(`pace_rt_pipe_behind`: `submitNs` 0 and `submitOn` false). With the submit thread on the wait
is the submit thread's job, which the next picture waits for already and the step rule predicts.
Android's defaults are vertical sync on and frame rate 60; on a 120 Hz screen 60 is not the
refresh, so there is no vsync lock: a mailbox present, the cap's gap of 1/60 s, the paced path.
The PowerVR phone's presents wait half a refresh or more in most asks (a 10 s block of its log
in stage 6 at the native picture: 703 of 1027, its present waits 5.6 ms on average, 31.8 at the
longest), so with the hold reading every present wait as the render thread's those settings
held every further present: the model of that block (the native 2364x1080 picture, the GPU 13.0 ms a replay, the reads 8.8 ms, the submit
thread's job 8.3 ms, a 5.7 ms step) gives 30.1 presented fps for 30 game frames with that
reading, 53.3 with it reading the submit thread (54.4 over 100 s, no step back-off, the fewest in
a 10 s block 533), and 56.8 as made (vsync off, uncapped: the phone showed 60.7)
(`pace_loop_test` `testDefaults`; `docs/port/evidence/pacing/fixreview2/dflt_cells.py`,
`.out`). The phone's log says which reading the hold took: `window: step rule: the submit thread
on (...): ..., the present's wait the submit thread's (none held for it)`, and in the game
thread's 10 s line `0 while the presents waited for the display or the GPU`.

**The decision trace.** Each further present the rule holds is traced in the log, the first 8 of
the run and then every 100th (`hold N` is still its number in the block; the block's summary line counts them all), with every input and intermediate of `pace_rt_step_miss`
(`pace_rt_step_trace`, `PaceRtTrace`, `pace_rt_trace_text`), every time against the next step's
due time:
`window: step rule: held (hold 3 in this 10 s block): asked 7.0 ms before the next step's due
time, the picture in progress done in 0.0 ms, posted at -7.0; its reads would end at +17.4 ms, set
by the GPU's slot fence [the measured reads +2.1, the interpolation -3.8, the submit thread free
-3.0, the fence +12.0, then 5.4 ms of its own]; the fence the picture before's: the presents wait
7.6 ms at the longest lately, at or over half a refresh; the next step closes a frame or is not
known, planned at 9.2 ms and the 2.0 ms margin: it may start 5.5 ms late; held: its start past
that by 11.9 ms; the inputs: reads 9.1 ms (8.6 its own, 3.2 the interpolation), the whole job 9.2,
the submit thread's part 7.7, the GPU 21.7 a picture, the period 16.7`. When the next step passes
and the step after it holds, the line goes on with `the step after: the next step ends at ... (...
without the further picture), the next frame's picture posted at ..., its reads end at ... [...]
(... without); the step after starts at ... against ... without, planned at ... ms: it may start
... ms past its due time ...; held: its start past that by ... ms`. After the 10 s clause a line
sums the block's asks (`PaceRtTraceSum`, `pace_rt_trace_sum_text`): `window: step rule: in 10 s N
further presents asked of the rule, H held by a step's period (F the next step's start past its
slack, by X ms on average; A the step after's, by Y ms), G passed by the rule; the held ones' reads
ended by the measured reads a, the interpolation b, the submit thread c, the GPU's slot fence d;
the presents waited half a refresh or more in K asks (the fence of the picture before predicted
in J...); the asks' means: ...`, the inputs' means over the asks. So a reporter's log says which
test held each picture, by how much, and which wait set it.

**Asked with the render thread idle.** With the render thread on, on the timer path (every
mode but the vsync lock and Frame rate Original), a further present is asked of the rule only
while no picture is in progress (`port/platform/pace_policy.h` (`pace_rt_fill`,
`PACE_FILL_DEFAULT`), `port/platform/window_present.c` (`window_present_pace`)). With a picture
in progress the pace waits for the render thread's jobs to end (`ico_render_thread_wait_idle`, at
most to the step's deadline: not idle by then, no further present that step) and asks again, so
the rule plans a post at the time it is made and the hand-over never waits in its drain. Before
this the rule planned the post at the picture in progress's typical whole job, and with the frame
slots' wait ahead (`rd_thread.c` `slotAhead`: a picture's job ends by waiting for the next
picture's frame slot, the GPU's end of the picture before it) that job is the GPU's time when the
GPU is full and the reads alone when a hold drained it: on the owner's Pixel 10 Pro Fold in the
opening (its log, not in the repository, the second one of the day; 120 Hz, vsync
off, uncapped, a GPU of 20.5-22.7 ms a picture) the typical job
was 19-23 ms, a picture was planned to start 2.9 ms past the next step's due time where the
pipe's fence said its slot was free 3.7 ms before it (that log's :814), and the presents ran up
to 12.7 ms past a step's start when a job ran longer (:820). Those misses began the back-offs:
98 to 290 of a block's 600 steps planned at the whole period (:769-:1340); the block with 98
made 42.2 presented fps with the GPU busy 94 % of the time (its rate 45), the one with 290 made
35.8 at 78 %. The parts:
- The pipe at an ask with the render thread idle (`pace_rt_pipe_idle`): what has ended is not
  predicted later. The picture before's reads ended with its job; with the slot ahead, a job that
  ended by its wait (it blocked 0.2 ms or more, `ICO_RT_FENCE_WAIT_NS`) sets the GPU's end of the
  picture before it to that time and the next one's to at least a GPU picture later
  (`IcoRtPlan.endNs`, `byFence`; `rd_thread_take_ahead_ns`). The pipe predicts by typical times
  and drifts: the log's :853 held a picture by the submit thread free at +1.7 ms with the render
  thread idle.
- The pipe's GPU time a picture is the larger of the 8 records' median and their mean
  (`pace_rt_fill_gpu_ns`): a full GPU makes its pictures at the mean, and the phone's ran over the
  median (:884: median 20.5 ms, mean 21.9, worst 37).
- With the slot ahead (`PaceRtAsk.slotAhead`, `rd_thread_slot_ahead_on`) the further picture's job
  is planned to end at the later of its reads' end and the GPU's end of the picture before it, at
  the GPU's typical time (`PaceStepEst.gpuTyp`), or at its longest lately (`pace_rt_gpu_long`,
  falling a 32nd of the way a record) when a frame's own pictures fill the GPU (two periods
  shorter than the typical picture and a slow picture's excess). A new frame's present waits for
  that job, and the next new frame's for the GPU's end of the further picture at its longest
  lately; the steps between frames after them must start within their slack, else the further
  present is held (`PACE_RT_TEST_GPU`). A GPU nearly full with the frames' own pictures otherwise
  carries a further picture into the frames after it and the next slow GPU picture lands on a
  step.
- The guard against a further present past the deadline reads the hand-over's own time, less its
  drain (`WindowPres.handCost`).

The model (`pace_loop_test` `testFill`: the opening's load, a closing step of 3.5-5.8 ms, the
step between 0.3-0.7 ms with no renderer call, reads with a deviation of 2.7 ms of which 3 ms the
interpolation, the submit thread's job 10 ms, the GPU starting 5 ms into it, the slot ahead, 100 s
on a 120 Hz mailbox, the GPU as the phone's: a mean 6 % over the median, at most 1.47 times it
in a second and 1.76 times it once in 200 pictures) gives these presented fps, now (before):

| GPU a picture | reads 6 ms | 9 ms | 12 ms | 15 ms |
|---|---|---|---|---|
| 13 ms | 70.5 (70.7) | 66.2 (64.0) | 59.6 (59.2) | 52.3 (51.9) |
| 17 ms | 55.1 (55.5) | 54.2 (54.4) | 52.0 (51.1) | 47.0 (44.9) |
| 21 ms | 44.5 (45.0) | 44.0 (44.2) | 42.9 (42.1) | 40.5 (37.2) |
| 25 ms | 37.3 (37.4) | 36.7 (36.7) | 35.3 (35.1) | 31.1 (32.7) |
| 30 ms | 31.2 (31.5) | 30.9 (31.4) | 30.4 (30.9) | 30.0 (30.2) |
| 40 ms | 23.7 (23.7) | 23.7 (23.7) | 23.7 (23.7) | 23.7 (23.7) |

At 21 ms and 9 ms reads the GPU is busy 98 % of the time either way; the steps planned at the
whole period go from 960 to 0 in 100 s, the misses over the floor from 23 to 0 and the latest step
start from 18.8 to 13.2 ms. Over the model's grid up to 30 ms (both displays, a steady and the
phone's GPU) the misses over the floor go from 534 to 161 and the steps at the whole period from
11637 to 216, and the latest start is never later than before (0.5 ms of rounding). The model
reaches the GPU's rate before too at 9 ms reads; it does not reproduce the phone's 36-42 fps,
which came with the back-offs above. Where it gives fewer pictures: 25 ms with 15 ms reads
(31.1 against 32.7, the GPU-full plan), 30 ms (up to 0.5 fewer), 6 ms reads (up to 0.5 fewer);
40 ms is unchanged. A steady GPU at 21 ms with 15 ms reads gives 44.5 where the rule before gave
39.8. The 60 Hz mailbox gives the same within 1.6 fps a cell. These figures are the pictures as
made (`fillRun` runs vsync off and uncapped, where the [present allowance](#the-present-allowance)
only measures), and the model's steps never ended past their due time by a sleep's wake: they
never held at Frame rate 60 or Uncapped with vsync on, where the paced allowance gates the
in-betweens and, until a step late by the wake alone counted as on time, pictures of 20 ms or more
gave the game's 30 a second ([the wake](#the-present-allowance), its own item). The 10 s sum line (`window: step
rule: in 10 s ...`) ends with `; N more held by the GPU's ends behind the next new frames'
pictures, by X ms on average` and `; asked with the render thread idle: W waits for it before an
ask (X ms on average; L not idle by the step's deadline, none asked), the pipe's ends corrected
by what had ended in K asks (Y ms on average)`, and a hold by the GPU test has its trace `...; its
job would end at +A (a new frame's picture after it waits for that), the GPU end it at +B at its
longest lately (G ms a picture; ...): the steps between frames after them may start by +C and +D;
held: past them by E ms` (`pace_rt_trace_text`). A build with `-DPACE_FILL_DEFAULT=0` asks as
before. On a phone the check is the block's `the GPU's work X ms a picture of the Y ms between
presents (Z %)` (93 % or more where the GPU is the limit), the presented fps near `1000 /` the
GPU's mean, the game thread's `N steps planned at the whole period` near 0 and its `steps that
missed their period` and `latest` no higher than before.

**OpenGL (no submit thread).** OpenGL's render thread hands each picture to the GPU and makes its
present, the blit and the swap, inside its own job, so the slot ahead is on and the GPU test above
runs. On OpenGL ES two rules keep its plan on the clock (desktop OpenGL paces as before):
- The newer GPU end is pulled back at every idle ask (`pace_rt_pipe_cap_ns`, inside
  `pace_rt_pipe_idle`): the newer picture went to the GPU before the job ended and the older one
  was done by then, so it ends no later than the GPU's longest picture lately after the job's end.
  Before, only the older end was corrected when the slot ahead's wait did not block, and each post
  started the next picture at the newer end. On the Pixel 4 XL under OpenGL ES that end ran 40 to
  55 s ahead of the clock after the opening's GPU-bound scenes, the GPU test held every further
  present by that much (`295 held` of `295 asked`, `held by the GPU's ends ..., by 52144.2 ms on
  average`), and the first room showed exactly 30 a second at 25 ms of GPU work a picture, at swap
  interval 1 and 0 alike; in play the lead fell by 2.5 s a 10 s block (the clock less 300 pictures
  of 25 ms), as the posts kept starting at it. The 10 s line gains `; the newer GPU end pulled back
  to the job's end and the GPU's longest picture lately in N asks (X ms on average)`.
  The pull-back is taken on OpenGL ES alone (`PaceRtAsk.backendGles`, set where `rhi_backend()` is
  `RHI_BACKEND_OPENGL_ES`, apart from the swap reading below and from its release candidate's
  switch), the backend it was proven on (the Pixel 4 XL). Desktop OpenGL, Direct3D 11 (its
  immediate context single-threaded) and Vulkan with the submit thread off
  (`ICO_RD_SUBMIT_THREAD=0`, or a failed thread start) have the same shape, no submit thread and
  the slot ahead on, and keep the newer end as before: their pacing is unchanged.
- The swap's wait is read as the GPU's on the picture before (`PaceRtAsk.presentGpu`,
  `pace_rt_present_planned`), the wait the slot ahead's plan holds already, not as the presents
  behind (`PACE_RT_BEHIND`, and the fence before in `pace_rt_pipe_behind`). In play the phone's
  swaps took 0.6 to 0.7 ms; where the GPU was the limit (37 to 103 ms a picture) they took 10 to
  70 ms, the more the longer the GPU's picture.
  The reading is taken on OpenGL ES alone, the backend it was proven on; desktop OpenGL reads its
  swap's wait as the presents behind, as every other backend and as before. Without it the phone
  under OpenGL ES read the swap's wait
  (7 to 8 ms at the longest lately, over half its 11.1 ms refresh) as the presents behind: the
  step rule planned each further picture's reads after the picture before's GPU end, 15.7 ms
  ahead in a held ask's own line (`set by the GPU's slot fence [... the fence +15.7 ...]`,
  `the fence the picture before's`), where the render thread's own slot waits took 0.05 ms a
  picture; it held 182 of 280 further presents in a 10 s block of the first room, which showed
  37.2 a second at 21.9 ms of GPU work and 14.6 ms of the render thread's own, against the 45.6
  its times allow. The start line names the backend: `window: step rule: OpenGL ES: the swap's
  wait read as the GPU's on the picture before, ...` (OpenGL ES only). A release candidate's
  `ICO_PACE_GL_SWAP_GPU=0` reads it as before.

The model (`pace_rate_test` `testPhoneGl`: no submit thread, the 90 Hz display at Frame rate 60,
the closing step 6.5 ms, G 20 to 30 ms, C 12 and 17 ms, the swap returning at once and at the
picture before's GPU end, the pipe carried 50 s ahead and not) shows at least 0.95 of the lower of
60, `1000 / G` and `(2P - S) / C` a frame in every cell (38 a second at G 25), the game's rate kept;
before, every carried cell showed 30.0, and with the swap's wait read as the presents behind 5 of
the 8 cells with the blocking swap fall under (33.2 a second at G 25, C 12). `testPhoneEsPlay`
runs the phone's own first-room play times (G 21.9 ms, C 14.6 and 15.6 ms, the closing step 6.6
ms, the swap returning at the picture before's GPU end): at least 0.95 of 45.7 a second (44.9 and
44.7), and the rule the phone ran (the swap's wait as the presents behind) under it (38.2 and
40.8; the phone showed 36.6 to 39.4). The swap's wait reading is an assumption about the driver
(the model's); the phone's play-throughs with both rules showed the first room in play at 43.3
to 44.7 a second (GPU 21.7 to 21.9 ms a picture), against 29.7 before either rule.
`testOtherBackends` runs `testPhoneGl`'s cells on a
backend not OpenGL ES (desktop OpenGL, Direct3D 11, Vulkan with the submit thread off: no submit
thread, the slot ahead on, `backendGles` and `presentGpu` false):
the pipe's GPU ends after every idle ask and post, the presents and the rates are exactly those
of the pacing before the pull-back, and the pull-back applied there (the sabotage) differs in
every cell.

**Vsync off, uncapped.** With vsync off and the frame rate uncapped (the timer path, no FIFO lock,
the render thread on: `pace_rt_as_made`) the pictures go as they are made, as on a PC with vsync
off: the [present allowance](#the-present-allowance) refuses nothing (it stays as a measurement,
its 10 s part `vsync off, uncapped: pictures as made (2 in flight at most, the GPU's time would
pace them to N.N a step)`), and the hold while the presents wait for the display or the GPU is
off. The GPU's own back-pressure is the limit: at most two pictures in flight (the slot fences),
and the render thread waits there, inside a picture's reads, which the step rule above sees. The
hold for a picture that ran past its estimate stays (the present's hand-over would hold the game
thread for the render thread's job, which the fences do not bound). `testStepRule` at 9 / 12 / 13
/ 15 / 17 / 25 ms GPU pictures, an immediate swapchain: 1080 / 834 / 770 / 668 / 587 / 400 presents
in 10 s, what the GPU makes (about `10 s / G`, two a step at most), no step missing its period. On
a phone whose vsync off is a mailbox whose present blocks behind the GPU at a door (the PowerVR
driver), the block lands on the submit thread and the render thread waits for it: the player sees
about the GPU's rate (26 ms pictures: 37.6 a second of the GPU's 38.5, the rest held by the step
rule; 32 while the plan took the picture before's fence), and that is the GPU, not a rule. A mailbox still presents once a refresh at most (the
display shows no more). With vsync on (the lock, the grid, FIFO, mailbox) and at Frame rate
Original nothing changes.

### The present allowance

On the timer path and under the lock a step's presents of a frame already shown (the in-between
ones; a new frame's present is always made) are held to an allowance (not with vsync off and the
frame rate uncapped with the render thread on: [there it only measures](#further-presents-and-the-game-step)), so the simulation, whose clock
the audio follows, is never held below real time by presents nobody needs
(`port/platform/pace_policy.h` (`PaceBudget`); `port/platform/pace_policy.c` (`pace_budget_*`)).
On the timer path it is the last term of the refusal after the cost guard above, which stays as it
was: a further present of a frame already shown is refused once the step has made as many presents
(the new frame's included) as the allowance (`pace`). The timer path's allowance starts unbound
(`PACE_ALLOW_NONE`, `pace_budget_reset_unbound`), so nothing is refused before its first drop; under the lock it runs inside `pace_lock_vsync` after the late-present
skip and before the skip guard, a refused slot passing as a skipped one does, so the next present's
alpha stays the grid's.

- **Late**: a step that ends (the next step's start) half a period or more past its due time.
  Only a late step that made at least one in-between present arms the allowance; a late step of new
  frames only (a hitch's catch-up, a load) is not the in-betweens' doing and arms nothing.
- **Excused**: the last present waited a quarter of a refresh or more for the display (the acquire
  and the present: FIFO's full queue; not the fence waits, which are the GPU behind) and the step is
  less than a refresh late, the skip guard's exception restated. `present_once` takes the two waits
  from the backend's counts (`RhiStats`: `acquireNs` and `presentNs` against `fenceWaitNs`); where
  the backend times nothing the whole present counts as the display's. A present handed to the
  [render thread](PLATFORM.md#the-render-thread) (`rd_submit_async`) returns before its own
  picture is made: its display wait is its wait for the render thread's picture before it
  (`rd_submit_waited_ns`: that one's walk, acquire and present, FIFO's full queue), its GPU wait
  the fence waits counted by then, its cost the game thread's time in it; the pacing rules read them as before
  (`pace_loop`'s `testAsyncLock` and `testAsyncRates`). With no submit thread (Direct3D 11) the
  wait for room in the present queue (the frame latency wait the next acquire would make) is made
  at the end of the picture before, after its present, outside its reads
  ([PLATFORM.md](PLATFORM.md#the-render-thread), the display's wait ahead): the game's step no
  longer waits through it as a read wait, which nothing excuses; what is left of it when the next
  present is posted is that present's wait for the render thread, the display's wait above
  (`pace_loop`'s `testRoomOffGame`: at 60 Hz about 14 ms a picture on the render thread, no read
  wait in the step, the period kept; made in the acquire instead, about 4.2 ms of every step's
  time is the display's as read waits). A backend whose fence waits
  hold the display's wait sets `RhiStats.fenceWaitsHoldDisplay` and the whole wait is the
  display's (`pace_display_wait`): OpenGL, whose swap returns at once while the driver waits for
  FIFO's queue inside the next `glClientWaitSync` (issue 126: a GTX 750 Ti under the n = 1 lock
  logged `waited 8.3 ms for the GPU and 0.1 ms for the display` with 3.6 ms of GPU a replay; the
  GPU's wait alone would have held it to the game's 30 on those cheap scenes). Only with vsync on:
  with it off the fence waits are the GPU's alone. Vulkan, D3D12 and D3D11 keep the
  display's wait in the acquire (D3D11 and D3D12: the frame latency wait) and the present, and
  their fence waits are the GPU's.
- **Excused by the disc**: the game thread waited for a disc read in the step (the step profile's
  `cdWaitMs`: a read on the game thread, or one on the disc reader thread not finished by the
  vsync that completes it; [DATA.md](DATA.md#the-disc-reader-thread)) and the step ended no later
  than that wait and half a refresh (`pace_budget_step`'s `discWaitNs`; `PaceLock.discWaitNs` under
  the lock, both from `port/platform/window_disc.c` (`window_disc_wait_ns`)). A step later than
  that is late as any other. `PaceBudget.discExcused` counts the late steps it excused, for the
  10 s disc line (`window: disc: ... 3 late steps excused by disc waits`). Issue 126's D3D11
  playthrough (the lock, n = 1) had 477 steps over 16 ms, nearly all with one disc read of 16 to
  896 sectors on a slow drive, mean 27 ms and at most 123 ms; each pair of them within 60 steps
  held the presents to 0 a step for at least 120 steps, so the streaming rooms never climbed back
  (36-42 fps with 9 ms of GPU). The drop line names the dropping step's disc wait when it had one
  (`; GPU span G ms a replay, disc wait D ms)`). `pace_policy_test` (`testBudgetDiscWait126`: 100
  ms late with 100 ms of disc wait drops nothing, with none or 20 ms it drops to 0, the edge, the
  timer path paced by the GPU, the drop line) and `pace_loop_test` (`testDiscWait126`: every 150th
  step 100 ms long waiting for the disc drops nothing).
- **Armed, then dropped**: the first late step (with an in-between) only arms the allowance for
  `PACE_ALLOW_HOLD` (60) steps; a second late step while armed drops it to one below that step's
  presents, at most its ceiling (below), held 60 steps and armed again. The second may be a step of
  new frames only (the GPU still behind the in-betweens that armed it: the new frame's present
  waits for it), and then the drop is to one below the arming step's presents, when that lowers the
  allowance. One hitch (issue 130: an uncapped RTX 4090 held at one present a step, 60 a second, after a single
  late step) only arms and expires; a machine late every step drops at its second late step.
- **Climb on the timer path**: after the hold, every `PACE_ALLOW_CLIMB_STEP` (60) steps on time,
  straight back to unbound when the GPU gate lets that many presents (`K * G + step < period`: K
  the most presents a late step of this drop made, no more than the ceiling + 1), else up by one
  when the gate lets one more (`(allow + 1) * G + step < period`), else the climb is refused and
  counted. G is the median of the last 8 presented replays' GPU time (`perf_drain`,
  `pace_hist_add`; two replays late) and step the simulation step's own time; with no GPU time
  (no timestamps) the gate passes: the climb probes, and a second late step drops it again. The
  ceiling is `PACE_ALLOW_MAX` (8), where one more climb makes the allowance unbound again. From a
  drop to unbound again takes 120 steps (2 s) when the GPU has the time.
- **Climb under the lock: a probe** (issue 126). `PACE_PROBE_WAIT` (120) steps on time
  after a drop (the 60-step hold among them) the allowance goes straight back to n whatever the GPU
  figure says, and is armed for the next 60 steps: a late step in them drops it again at once (a
  failed probe) and doubles the wait before the next probe (240, 480, then `PACE_PROBE_WAIT_MAX`,
  960 steps, 16 s at 60); a probe that lasts the 60 steps sets the wait back to 120. The figure
  decides nothing here because it overstates the cost: it is the timed replay's stamp span, which
  holds the GPU's idle waits for the CPU's submissions. The reporter of issue 126 (GTX 750 Ti,
  D3D11, Frame rate 60 with vsync) presented 601 pictures in a 10 s block at a 12.4 ms span with
  598 of them waiting for the display, yet after one late step the gate (`1 x 14 + 5` over the
  16.7 ms period) held the same rooms at 30 for 660 to 3600 steps, 32 blocks of a flat 30 in a
  3 h playthrough. A machine that truly cannot keep up pays one late step per probe, at most one
  every 16 s, and stays at the game's own 30 between them. The ceiling is n, which the allowance
  never passes.
- A resync does not reset it; a new lock, a frame rate change, leaving the lock, the pace reset
  (back from the background) and a display change (the GPU times with it:
  [run-time changes](#video-options-and-presets)) do.
- **Paced by the GPU** (issue 130; the timer path where a present never waits for the display:
  vsync off (immediate) or the swapchain in mailbox mode, `pace_budget_paced_mode` with
  `rhi_present_mailbox`, so never on D3D12 with vsync on and not where the surface keeps FIFO;
  Uncapped and numeric rates, the mailbox clamp above the refresh included). A whole number a step cannot say "between 1 and 2":
  an RTX 4090 at 16x needing 11-17 ms a picture was held to 1 a step, 60 a second, by the climb
  gate (`2 x 12 + step` is over the period), where the uncapped presents without an allowance had
  been 60-89 a second; a PowerVR phone with vsync off needing 20 ms a picture was held to the
  game's own 30 (the first paced rule, `2 x G + step <= period + carry`, needed 47 ms in at most
  33.4) where the GPU could draw 50 a second. With G known the budget is a signed running balance
  of GPU time, `balance`, within one period either way: every present, the new frame's (always
  made) too, owes G, every step pays a period, and an in-between present may start while
  `balance - (presents so far this step + 1) x G >= -period` (`pace_budget_allows_paced`): the
  GPU's backlog never passes one period, the latency bound. At the step's end (`pace_budget_step`)
  `balance = clamp(balance - presents x G + period, -period, max(period, G))`, then 0 after a late step
  (the safety net's lateness: half a period or more, not excused) and a positive balance halved
  by a step that ended past its due time by less, and by more than the pacer's wake
  (measured on the device; the next item). There is no step term: the simulation step
  runs while the GPU draws. The presents a step then average `period / G`, the GPU's own pace;
  with a game frame every two steps 12 ms pictures give 83 a second (1, 1, 2 a step), 9 ms 111,
  17 ms 58, 20 ms 50, 25 ms 40 (one in-between every six steps), 29 ms 34.5 (a picture's time
  kept in hand; a period in hand gave the new frames only, 30), 1 ms ones bind
  nothing. A new frame the GPU cannot keep up with is still made; the balance stops at a period
  owed, so a lighter scene gets its in-betweens back within a few steps. The arm, drop and hold
  stay as the safety net (the held allowance binds as well as the budget); the climb after the
  hold is straight home at its last step (no 60-step probe: the budget is the gate). With no GPU
  time (no timestamps, or not timed yet) the whole-number rule and its probing climb are as above.
- **A step late by the pacer's wake alone is on time.** The window ends a step by sleeping to its
  due time (`SDL_DelayPrecise`) and reads the clock after it (`window_present_pace`'s
  `pace_budget_step` call), so a step whose presents held nothing still ends a little past its due
  time. Halved on every such step, the balance had a ceiling. With a game frame every two steps and
  G over a period, the new frame's step leaves `b1 = (b0 - G + P) / 2` and the step between
  `b0 = (b1 + P) / 2`, which settle at `b1 = (3P - 2G) / 3`; the in-between in the step between
  needs `b1 - G >= -P`, `b1 >= G - P`, which holds only while `G <= 6P / 5`: 20.0 ms at NTSC's
  16.68 ms period, 24 ms at PAL's 20. From there on no in-between came at all and the shown rate was
  the game's own (30 or 25 a second) whatever the GPU allowed, and under it fewer than the GPU
  allowed (45.3 a second at 18 ms where it allows 55.6). The owner's phone (a 90 Hz panel, mailbox,
  Frame rate 60, vsync on) showed exactly that: 30.0 a second in every 10 s block of the first room
  where its log said the pictures' times allowed 37.8 (`GPU span 26.5 ms`, `presents paced to 0.6
  a step (... 313 refused ...)`, `step late max 4.1 ms`). A step past its due
  time by no more than the pacer's wake counts as on time and keeps the balance; a step later than
  that still halves it, and one half a period late still zeroes it and arms the drop. The same wake
  is taken off a step's late start before it is counted as the presents' (`pace_step_start_late`),
  and a step between frames that waited less than it for a picture's reads did not wait.
- **The pacer's wake is the device's own, measured.** How far a sleep overshoots depends on the
  device: the owner's phone's 10 s blocks put it at 0.03 to 0.25 ms (each block's `step late max`
  is the step that wrote the block before's 10 s lines plus the wake; the lines' own time, `the
  window thread's 10 s lines X ms`, is in the next block's latest step), a PowerVR phone's at 0.1
  ms; little cores, a thermal state or a coarse timer give more. The window measures it
  (`pace_policy.h` `PaceWake`): every step whose pace ended by sleeping to its due time (nothing
  else held it, so its lateness is the wake alone) is noted (`pace_wake_note`), and the allowance
  is the second latest of the last 64 such steps, a high percentile (about the 97th: one outlier
  passes, a wake the device keeps showing is taken). Three documented limits bound it: a floor of
  0.05 ms (the clock's read and the pump's least cost after a wake; a measure under it is noise),
  a ceiling of 4 ms (a quarter of a 60 Hz step: past it a step is late whatever the sleeps show, so
  the allowance never hides a quarter step's overrun), and a start value of 0.5 ms until 16 steps
  have been noted (a start's first quarter second). No setting changes them. The 10 s part says
  the allowance in force and where it came from (`; the balance halved by H steps late, W steps
  past their due time by the wake alone (at most M ms), the wake allowance A ms (the second latest
  of the last 64 sleeps' wakes)`, or `(the floor: the sleeps' R ms)`, `(the ceiling: the sleeps'
  R ms)`, `(the start value: N of 16 sleeps measured)`; [DISPLAY_STATS.md](DISPLAY_STATS.md)).
  The model (`pace_rate_test`'s `testPhone`: the timer path's decision order with each sleep waking
  late and that wake passed as the step's lateness and measured as the window measures it, the
  pictures counted as shown on the display's refresh grid, 60 and 90 Hz, Frame rate 60 and
  Uncapped with vsync on, NTSC and PAL, the render thread's reads 12 and 17 ms, for wakes drawn 0
  to 0.5 ms (the phone), 0 to 0.05 ms (a precise timer), 0 to 1 ms and 0 to 1.5 ms (slow devices))
  gives, NTSC 90 Hz Frame rate 60 with 12 ms reads and the phone's wake, before the step late by
  the wake alone counted as on time and after:

  | GPU a picture | allows | before | after |
  |---|---|---|---|
  | 18 ms | 55.6 | 45.3 | 55.2 |
  | 21 ms | 47.6 | 30.4 | 47.4 |
  | 22.2 ms | 45.0 | 30.0 | 44.6 |
  | 24 ms | 41.7 | 30.0 | 41.3 |
  | 26 ms | 38.5 | 30.0 | 38.2 |
  | 30 ms | 33.3 | 30.0 | 33.1 |

  Every one of its 96 cells a wake is at 0.9 of `min(asked, 1000 / G)` or more after (asked: 60 at
  Frame rate 60, the refresh's rate Uncapped) and the game's rate within 0.5 %, for each of the
  four wakes (the lowest cell 0.94, 0.94, 0.94 and 0.94 of it); before, every NTSC cell from 21 ms
  and every PAL cell from 24 ms failed. Under the fixed 0.5 ms allowance the rule had before the
  measure, a wake of 0 to 1.5 ms halves the balance on the steps past it: 31.0 at 26 ms, 0.81 of
  what the GPU allows, and every NTSC 90 Hz cell under 0.9 (the test's sabotage, which must fall
  short). At 40 ms
  (no in-between fits) the game's rate is kept with or without game hitches of 25 ms; there the
  idle ask and the late skip keep it, and the halving changes nothing in the model.
- **A step that ended in the idle ask's wait ended asleep.** The pace has a second way to end
  besides its own sleep: the idle ask's wait for the render thread
  (`ico_render_thread_wait_idle(deadline)`), not idle by the deadline. That wait sleeps to the
  deadline itself (whole-millisecond condition waits, then `SDL_DelayPrecise`) and returns past it
  by its wake, the condition's and the mutex's on top of the sleep's. The window counted only a
  sleep of its own after the wait (`if (after < s_deadline)`), which never ran once the wait had
  reached the deadline, so every step that ended not idle read its wake as lateness, past the
  measured allowance, and halved the balance. A wait begun before the deadline now ends the step
  as a sleep does (`pace_idle_wait_slept`): its wake is noted with the others and the allowance
  covers it; a wait begun at or past the deadline slept nothing and its lateness stays the
  step's. The owner's phone at Frame rate 60 (a test build's run, a 90 Hz mailbox, Enhanced) showed five scenes
  under its own times: the halls of two cutscenes 41.0 and 42.3 a second where their GPU times
  allow 45.2 and 48.3, a third cutscene 37.9 of 42.7, the first room letterboxed 38.5 of 43.9 and
  the pause menu 39.0 of 42.9 (0.86 to 0.91). The refresh grid takes none of that: a picture is
  shown at the first refresh after its GPU end, and two GPU ends are a picture's time apart, 18
  ms or more against the 11.1 ms refresh, so every picture has a refresh of its own and the most a
  90 Hz grid shows is `1000 / G` (the report's allowed figure; 45 a second needs a mean picture
  time of 22.2 ms, a steady two refreshes a picture needs every picture under it). The loss is the
  GPU's idle time: every block's pictures equal the 10 s less the `GPU between replays` idle,
  over the span (the pause menu's block: `the GPU idle before 173 of them (8.4 ms on average)`,
  1.45 s, 368 pictures at 23.2 ms against its 370; the in-play blocks at the GPU's rate idle 0
  ms). That block's presents line, `237 refused ... the balance halved by 171 steps late, 394
  steps past their due time by the wake alone (at most 0.11 ms), the wake allowance 0.08 ms`,
  with `steps that missed their period: 0`, `steps started late by the pictures: 18` and `285
  not idle by the step's deadline`: no step late by its own work, 171 halved. The halvings and
  the idle time go together in the pause menu's four blocks (96 and 171 halved with 1.54 and
  1.45 s idle, 10 and 11 with 0.50 and 0.62 s). The figures, the script that reads them and the
  reasoning are in [rc26_finding.txt](evidence/pacing/pace7/rc26_finding.txt). The model
  (`pace_rate_test`'s `testPhoneSlots`) runs the phone as it is: the submit thread with the frame
  slots one at a time (a picture's reads wait after its interpolation for the submit thread's job
  on the picture before and for the slot fence, the picture two before's GPU end, so the slot
  ahead is off), a present that returns at the picture before's GPU end, 90 Hz, NTSC, the game's
  closing step 8.1 ms, the reads 11 and 13.4 ms, G 20.7, 22.1, 22.8 and 23.4 ms, a sleep's wake
  of 0 to 0.25 ms and the not-idle wait's return 0 to 1 ms past the deadline (an assumption: the
  log gives no distribution, only that about half of the 285 returns passed 0.08 ms), with no
  game hitch, a 14 ms closing step every third frame and an 18 ms one every fourth, Frame rate 60
  and Uncapped. Frame rate 60, before and after (shown a second, of `1000 / G`):

  | GPU a picture | allows | no hitch, before | after | 18 ms every 4th, before | after |
  |---|---|---|---|---|---|
  | 20.7 ms | 48.3 | 44.0 | 47.9 | 42.9 | 45.3 |
  | 22.1 ms | 45.2 | 41.2 | 44.9 | 40.1 | 44.3 |
  | 22.8 ms | 43.9 | 39.7 | 43.5 | 38.9 | 42.9 |
  | 23.4 ms | 42.7 | 38.7 | 42.4 | 38.0 | 41.7 |

  (reads 11 ms). Before, 0.87 to 0.91 of `1000 / G` over the 48 cells, 15 under 0.9; after, 0.94
  to 0.99, the game's rate within 0.5 % and no lag dropped in every cell. The earlier phone cells
  (`testPhone`, the slot ahead on) modelled the idle wait as a sleep, which is why they did not
  show this. Not explained by the model and left: the pause menu's blocks with few halvings still
  idle the GPU 0.5 to 0.6 s (157 and 159 refused, the step rule's 138 and 106 held, 100 and 31 of
  them by the slot fence), and the cutscene blocks after the pictures' misses plan the steps at
  the whole period (the back-off: 178 and 315 steps in the two hall blocks that idled the GPU 0.92
  and 2.27 s, none in the one at 0.98 of `1000 / G`).
- **A present owes its own GPU time** (`pace_budget_settle`). A step's end charges each present the
  GPU figure in force, the median of the last 8 timed replays, but a scene's pictures are not all
  alike: keep frames and re-presents (a picture made again from the frame before) cost the GPU
  about a millisecond. The owner's phone at Frame rate 60 after the fix above (a test build's run,
  Enhanced) still showed the pause menu at 40.4 a second where the report allowed 43.5 to 46.3: its
  block, `404 pictures (31 keep frames)`, a mean span of 22.71 ms (`GPU between replays`) against
  per-second medians of 24.7, and charged 24.7 a present the balance allows 16.68 / 24.7 = 0.675
  presents a step, 405 in 600 steps; the block presented 404, `190 refused`, the GPU idle 0.82 s.
  When a presented picture's record comes (`perf_drain`, two pictures late) the charge less its
  own time goes back into the balance, within its bounds of the step that charged it; at most 8
  presents wait unsettled, a record with none charged settles nothing, an untimed one settles at
  the charge. On the allowance alone with the pause menu's pictures (`pace_policy_test`'s
  `testBudgetSettle`: new frames every other step, the in-betweens while it allows, the records
  two late) the presents go from 405 to 433 in 600 steps, of the 437 their mean allows. In the
  whole model (`pace_rate_test`'s `testPhoneKeep`: the phone's slots, the pause menu as G 24.4 ms
  with 7.7 % keep frames of 1.2 ms, the letterboxed first room and a cutscene hall with their own
  shares) the refusals fall from 253 to 76 but the pause menu stays at 0.93 of `1000 / the mean`:
  the next limit is the step rule's plan of a keep frame (the item below). Every other pacing cell
  moved by 0.4 a second at most. The losses of
  the five short scenes, block by block, are in
  [rc27_finding.txt](evidence/pacing/pace8/rc27_finding.txt) (with `lost_pictures.py` and its
  output): the pause menu's 160 lost pictures are 155 of GPU idle that the keep frames' cheapness
  and the charge account for (the log cannot tell those two apart), and the cutscenes' remaining
  idle tracks the step plan's back-off (blocks without back-off steps lose under 8 pictures to
  anything else; blocks with 44 to 380 of them lose 6 to 76). That back-off is the outlier rule's
  gap below (a picture's own reads far over their typical). The 10 s line's allowance part now carries the ledger that splits the idle
  time (`charged C s for N presents, their own O s (T timed), L s lost at its ceiling in S steps (R
  s where the step rule held, B s of it backed off)`; [DISPLAY_STATS.md](DISPLAY_STATS.md)); before, a
  256-byte buffer cut that part off, losing its GPU figure. B, the part lost in steps planned at
  the whole period, and the `GPU between replays` line's idle after keep frames split the
  cutscenes' idle between the back-off and the fades (`docs/port/evidence/pacing/pace9/`).
- **The GPU's idle after a keep frame is a stage load's held picture, not a hold** (`pace_rate_test`
  `testPhoneFade`). The phone's fade blocks idle the GPU about 10 to 15 ms a keep frame (one
  play-through's log at Enhanced, Frame rate 60: hall 43 99 keep frames of 397 pictures and 1.95 s
  idle in a block, hall 45 55 and 2.30 s, stage 40 38 and 1.41 s, the letterboxed room 163 and
  1.87 s). Each of those blocks holds a stage switch (its `stage switch request` line), and the game
  keeps the picture from the request to the load's end (`ico2/common/src/StageManager.c`: `fbKeep`
  1 at the request, 0 once the stage is loaded): 54, 32, 28 and 81 ticks, 1.8, 1.7, 1.4 and 2.0
  keep frames a tick. So a fade's keep frames come in one run: every present of those frames is a
  keep frame's (lists 11 and 12 over the picture held, about a millisecond of GPU; a tick's later
  presents draw the held picture again through the present chain), two a frame at Frame rate 60,
  and the GPU has nothing else to draw for the rest of each 16.7 ms. The cell models it (54 of every
  300 frames a load's, the other pictures 23.5 ms, reads 11.3 ms, the phone's slots, 90 Hz): the
  loads' frames presented at 59.0 a second of the 59.9 asked, the rest at 42.2 of the 42.4 their
  pictures allow, 15.7 ms of idle after each keep frame; nothing
  holds the picture after a keep frame there. The phone report's yardstick, 1000 / the pictures'
  mean GPU time, mixes the load's 1 ms pictures with the full ones and asks 0.83 of it where the
  pacing is at 0.99 of the two weighted by their time; a block with a load reads under 0.9 whatever
  the pacing does. Keep frames among full pictures (a quarter at random, the pause menu's form) are
  where the pacing held the next picture: the allowance charged a keep frame's present the scene's
  figure until its record came two pictures later, and refused further presents after it while the
  GPU ran dry (35 in the cell, 11.7 ms of idle after a keep frame, 47.2 presented a second).
  Charging a keep frame's present the keep frames' own typical instead was built and taken out
  again: the cell's refusals fell to 11, and on the Pixel 4 XL the pictures then overlapped on the
  GPU (the letterboxed room's GPU time 30.4 ms with the change, 21.6 ms with it reverted on the same
  head), so the allowance still charges the scene's figure. What it leaves is what the slots and
  the frames' arrival force: the picture after a keep
  frame records after the picture before the keep frame ends on the GPU (two frame slots, the calls
  one at a time) and, two times in three, after its own frame's closing step. The order designed
  against the slots (a third frame slot and the keep frame's present made as the next picture's job
  begins; its costs: every per-slot buffer one and a half times, one more picture in flight, the
  keep frame shown 18.4 ms later on average) leaves 10.1 ms of the 11.7 at random and nothing in a
  load, where there is nothing to draw: not built. Skipping a load's repeated presents (the panel
  holds the picture) gives the GPU no time it could use, halves the shown count against the rate
  asked and the present clock's cadence: not built. The `GPU between replays` 10 s line's
  `N after a keep frame (R of them keep frames too), the GPU idle before I of them (T s in all, TR s
  before the K keep frames')` tells the load's idle (before keep frames) from the idle before a
  full picture after one.
- **A keep frame's picture is planned by the keep frames' own GPU time** (`pace_rt_post_gpu_ns`,
  `PaceRtAsk.postGpuNs`). What a keep frame is on this path: a game frame closed with the keep flag
  (`rd_end_frame`'s keep: the game drew lists 11 and 12, a menu or a fade, over the picture held),
  whose first present draws those lists over DISPLAY and whose later presents show DISPLAY again (an
  empty keep frame, `rd_present`); both cost the GPU about a millisecond on the phone. With the frame
  slots one at a time (the submit thread on and no timeline semaphore: the Pixel 4 XL's
  `submit thread: the frame slots one at a time`) the picture after a keep frame waits, at its
  first graphics call, for the submit thread's job on the keep frame, whose present returns when
  the picture before the keep frame ends on the GPU, and for its own frame slot's fence, which is
  that same picture's (two frame slots: the slot's command lists, bind groups and upload rings are
  still the GPU's until then). Both waits protect what the GPU or the submit thread still uses, so
  they stay; the GPU, done with the keep frame in a millisecond, then idles for that picture's
  reads (about C less the keep frame's time). But the step rule's pipe gave the keep frame the
  scene's GPU figure (24.4 ms in the pause menu), so it saw the next picture's slot two pictures
  later than it came, and held further presents the GPU had time for: in the model the GPU idled 60
  ms a second, 40 of it after a keep frame. The window knows the frame it presents is a keep frame
  (`rd_last_frame_keep`), and the keep frames' presented records give their own typical
  (`perf_drain`'s `keepTyp`, a `PaceRtTyp`); a keep frame's picture is planned by that typical
  (only when it is under the scene's figure, and once one was timed). `pace_rate_test`'s
  `testPhoneKeep` asserts 0.95 of `1000 / the mean`: the pause menu 0.94 to 0.97 (Frame rate 60)
  and 0.94 to 0.96 (Uncapped), the GPU's idle 60 to 35 ms a second (40 to 30 after a keep frame,
  the slots' own part), the letterboxed room 0.96 to 0.99, the cutscene hall 0.99 either way (the
  cell prints the plan before beside it). On the refresh grid the pause menu shows 0.90: a keep
  frame that ends within the same refresh as the picture before it replaces that picture on a
  mailbox. Re-shown presents (`[dev] still_represent`, on by default: a between-tick present
  whose frame would draw the same bytes) are as cheap but not known before the render thread
  decides; they are still planned at the scene's figure.
- **FIFO keeps the whole-number rule** (vsync on without mailbox, the cap equal to the refresh,
  and the lock): a present there blocks until the display takes it, so the display's refresh, not
  the GPU, sets the pace; an in-between costs a whole refresh of the step's time whatever the GPU
  needs, and a balance of GPU time would allow presents the display then makes the step wait for.
  The display-wait excuse above already keeps that wait from counting against the GPU.

Presents that keep up never end a step half a period late, and then the whole-number allowance
binds nothing: the presents are those of the rule before (`pace_policy_test` (`testBudgetTimerLoop`): a GPU of 4 or 12 ms a
picture at 120 a second, and back-to-back presents of 1 ms (Uncapped without vsync, about 13 a
step), the same presents to the one; `testBudgetUnbound`: 15 presents a step on time are never
refused). At 120 Hz under the lock with the fence (a
replay waits for the GPU's picture two before, `RHI_FRAMES_IN_FLIGHT` 2) and 12 ms of GPU a
picture, the rule before ends steps up to 20 ms late with the skip guard dropping about one present
in three; the allowance holds the in-betweens to one a step, its probes failing back to one with
no step a period late (`pace_loop_test` (`test120Budget`), which prints both). On the timer path at 120 a second the rule
before keeps up to about 16 ms of GPU a picture in that model (the cost guard holds the presents to
the GPU's pace); at 20 ms its steps end 11.6 ms late and the allowance keeps them under half a
period. A GPU-bound phone (20 ms a picture at 60 Hz, n = 1) presents about its new frames only, 30 a
second and under 33 with the probes' pictures, where the rule before presented 50 a second with steps up to 32 ms late; the
allowance may reach 0 under the n = 1 lock. The reporters' sequences are replayed in
`pace_policy_test`: issue 130's one late step among 6 presents a step leaves it unbound, two within
60 steps hold it to 1 and 120 steps later it is unbound again with 1.2 ms of GPU, at 1 with 9 ms
(`testBudgetHitch130`); the item-3 case (cap 120, two presents a step 9 ms late) at 1 and issue
139's GPU-bound lock (19 ms of GPU, 4x supersampling) at 0, the game's own 30 with two failed
probes in 600 steps (`testBudgetSustained`); issue 126's OpenGL wait excused where Vulkan's same
numbers drop and come back, and its GPU-bound OpenGL blocks at 0 (`testBudgetGlWait126`); the
drop, climb, refused climb and 10 s words on those sequences (`testBudgetLines`, with the lock's
clock part, `pace_lock_timing_text`, and the paced words). The lock's probe as rates: issue 126's
D3D11 sequence (a step 21.2 ms late, the next 20.6 ms, a 15 ms span and a 3 ms step that the old
gate refused) back at 1 a step 120 steps after the drop and 600 presents in the next 600 steps,
60 a second (`testBudgetProbe126`); failed probes waiting 240, 480, 960 and 960 steps with the
new frames only between them, and a probe that holds setting the wait back to 120
(`testBudgetProbeWait`). The paced budget: `testBudgetPaced` (vsync off
and mailbox paced, FIFO not; the 12, 9, 17, 20, 25, 29 and 1 ms rates above over 120 steps with
the lowest balance each ends a step with, never past a period owed; a new frame every step on a
29 ms GPU holds the balance at a period owed, no in-between; no timestamps as before; the safety
net, the straight climb and the halving) and `testBudgetPacedLoop` (the timer path's fake clock,
back to back with a 3 ms step and a game frame every two steps: at 12, 9, 17, 20 and 25 ms no
step a quarter of a period late, no drop, no picture queued behind more than one picture of GPU
time, at least `600 x period / G - 5` presents in 600 steps and never more GPU time than there
was, 29 ms too; 1 ms the rule before's presents to the one).

Limits: D3D12 has no mailbox and may lack timestamps (as may OpenGL without `ARB_timer_query` and
Direct3D 11 where its timestamp queries cannot be made), so the timer path's climb
probes on time alone there: two steps a little late every 2 s while the GPU stays too slow (under
the lock the climb is a probe on every backend, the wait doubling up to 16 s). The Steam
Deck at a cap of 90 is the FIFO timer path with `pace_fifo_hold`; its present that returns on a
vblank up to a refresh past the deadline is the display's wait and is excused.

### The vsync lock

Under the lock the simulation steps on a grid of the wall clock whose period is n refreshes; each
step is followed by exactly n presents, the first at once and the others a refresh apart (the grid's
slots), and the k-th present since the last frame closed shows alpha `k / (n * perFrame)`,
`perFrame` the vsyncs between the last two closes (1..4; 2 until measured)
(`port/platform/pace_policy.h`, the vsync lock; `port/platform/pace_policy.c` (`pace_lock_vsync`,
`pace_lock_alpha`)). On a 60.00 Hz display the game then runs 0.1 % fast and the audio follows: the
lock starts the audio at `pace_lock_nominal_ratio` (the simulation's period over n reported
refreshes) and each 10 s block sets the measured `pace_lock_rate_ratio` (at least
`PACE_LOCK_RATE_MIN_STEPS` (100) steps; 1 when lag was dropped in the block or the ratio is over 2 %
from 1) through `ico_audio_set_rate_ratio` (`port/platform/window_host.c` (`window_pace_log`); `port/platform/window_present.c` (`pace_locked`)).

The grid's slot starts at the refresh the display reports (`window_refresh_ns`, from SDL's mode). A
display clock moves it onto the display; the clock never steps the simulation itself and the loop
never waits for it (`port/platform/pace_policy.h`, the vsync lock). `pace_locked` offers the clock
kind when a lock starts: SHOWN when the backend times presents (`rhi_present_timing`), else VBLANK
when the vblank clock started, else none (`port/platform/window_present.c` (`pace_locked`)). The
present mode follows: mailbox with SHOWN, FIFO otherwise (`video_settings`).

**PACE_CLOCK_KIND_VBLANK** (Windows, the vblank clock, FIFO). Every vblank noted goes into
`PaceLock.vb` against the report. Once `PACE_VB_MIN` (64) refreshes are in, the measured refresh
`Tm` is the mean over all of them and two laws run (`port/platform/pace_policy.c` (`vblank_take`)):

- **period**: each step `slot += (Tm - slot) * PACE_VB_KP_PERIOD` (1/64);
- **phase**: the step is wanted `slot / PACE_VB_OFFSET_DIV` (1/16 of a slot) after a vblank, the
  most time before the next one, so a picture finished within 15/16 of a refresh of its step is
  never a refresh late and a full queue cannot ratchet. For each vblank `v`,
  `ph = (v - due) mod slot` and the error `e = wrap_half(ph + slot / 16 - nudgeLeft)`, `nudgeLeft`
  the moves the steps still owe; the steps move later by `e * PACE_VB_KP_PHASE` (1/16), at most
  `PACE_GRID_NUDGE_MAX_NS` (20 us) a step. The first time 64 refreshes are in, and again after a
  resync or a pause, the grid moves by `e` at once (`phaseSet`, half a slot at most).

**The 1 % bound.** The clock is left, and the slot goes back to the report, when `Tm` is more than 1
% off the report at its first use (another output's vblanks) or the slot drifts past 1 % of it, so a
wrong clock never runs the game more than 1 % off its speed; a stopped clock is left the same way
(`PACE_CLOCK_LEFT_PERIOD`, `PACE_CLOCK_LEFT_ERROR`; `port/platform/pace_policy.c` (`clock_leave`)).
The window then keeps the grid on the report until the display or the settings change
(`port/platform/window_present.c` (`pace_locked`, `vblankGone`)). The noted times carry the thread's
wake-up (tens of microseconds), so the step sits that much later after the true vblank
(`port/platform/pace_policy.h`).

**PACE_CLOCK_KIND_SHOWN** (`ICO_VK_PRESENT_WAIT=1` on Vulkan, mailbox): a phase-locked loop on the
pictures shown. At each step the loop takes the presents the display showed; the refresh that showed
one, against the slot it was presented in and the wanted offset, wrapped to half a refresh, is the
error `e`; the steps move by `PACE_GRID_KP * e` (1/64, at most 20 us a step) and the slot by
`PACE_GRID_KI * e` (1/8192), within the same 1 % bound. The wanted offset is the first one seen,
moved a 64th of a refresh each time a picture is shown more than half a refresh later or earlier
than the median of the last `PACE_GRID_RING` (31), once `PACE_GRID_RING_MIN` (15) are in, until
`PACE_GRID_CLEAN` (300) pictures in a row are shown with the run, and half a refresh at most. A
present that started half a slot late or took a whole slot is not counted
(`port/platform/pace_policy.c` (`clock_take`, `clock_seen`)). When this clock stops or is left the
window presents FIFO until the next settings change (`port/platform/window_present.c` (`pace_locked`, `clockGone`)).

**Without a clock** (every platform but Windows, and a Windows clock that did not start) the grid
stays on the report and the presents go FIFO, which shows them in order whatever their phase against
the refreshes (`port/platform/pace_policy.h`; `pace_loop_test` `testNoClockMode`).

**Waited.** A present that waited a quarter of a slot or more waited for the display (FIFO's queue
was full) and is counted (`waited`, `waitedMaxNs`). The wait is the backend's own blocked time where
it gives one, never more than the present's whole time: on Vulkan the acquire
(`vkAcquireNextImageKHR`), `vkQueuePresentKHR` and the fence waits; on D3D12 the frame latency wait,
`Present` and the fence waits; the whole present where the backend times nothing
(`port/platform/window_present.c` (`present_once`, `lock_io_waited`); `port/rhi/rhi.h`
(`RhiStats`)).

**The skip guard.** A step that ends past the next step's due time skips the rest of its presents (a
frame already shown), unless the present before waited for the display and the step is less than a
slot behind: then the lateness is the display's own wait, the queue has pictures to show, and a skip
would show a picture twice. A step a slot or more behind (a slow GPU, a 30 ms step) still skips, so
the guard costs at most one slot (`port/platform/pace_policy.c` (`pace_lock_vsync`, `lastBlocked`)).
`pace_fifo_hold` is not used under the lock. The [present allowance](#the-present-allowance) runs
before the skip guard (`PaceLock.budget`, max n; `PaceLockIo.displayWaited` gives the last present's
wait for the display, and without it the allowance is not judged).

**The late-present skip under the lock.** A lock that presents every new frame keeps the game below
real time on presents slower than the frames, until the resync below. Before each present
the lock asks `pace_late_skip` with the next step's due time as the deadline and the slow arm off: a
frame not presented yet while the next step is a whole period or more late is left unpresented
(`PaceLock.skippedLate`), never two frames in a row (`pace_skipped_last` on the lock's count of
closes, `PaceLock.frames`; a present closes it, `skipOpen`), the same frame again while that holds
and presented once the step is less than a period late. On presents of 39 ms against a 30 frames
a second game (two 2.4 ms steps a frame) more than half the frames are presented, never two in a
row left out, and no lag is dropped, where presenting every frame falls behind by about 10 ms a
frame (43.8 ms of work against 33.4) until a resync
(`port/platform/test/pace_loop_test.c` (`testLateSkipLock`), which prints the counts). The window
adds the lock's count to the first stats line's `late` (`window_pace_log`).

**Resync and off the screen.** More than `PACE_LOCK_DEBT_VSYNCS` (6) periods behind (a stage load)
the lag is dropped and counted and the grid starts again from now. Off the screen (minimised,
hidden, occluded, 0 x 0) nothing is presented and the grid goes on; back on the screen the lock
starts again (`port/platform/pace_policy.c` (`pace_lock_vsync`); `port/platform/window_present.c`
(`pace`, `window_off_screen`)).

**The pause on a swapchain rebuild.** Rebuilding the swapchain (a present mode change, a size event,
fullscreen) idles the device, and the first acquire on the new chain can take ~140 ms on some
drivers; that time is a pause of the host, not lag. `video_apply` times the rebuild;
`pace_first_present_pause` takes the first present on a new swapchain's cost over a refresh
(`RhiStats.swapchains` tells a new one); `window_pace_paused` moves the deadline, the frame times and the
present grid by it, and under the lock `pace_lock_pause` moves the grid and everything timed on it
and has the vblank clock snap the phase again (`port/platform/window_host.c` (`window_pace_paused`); `port/platform/window_present.c` (`present_once`); `port/platform/pace_policy.c` (`pace_lock_pause`)).

**Log lines.** A new lock logs

```
window: vsync lock: the game steps every X ms (n refreshes of Y ms), n presents a step,
        present mode M, CLOCK
```

(one line)

and, on Windows, `window: vsync lock: DWM reports H Hz (P ms); SDL reports H Hz (P ms)`, the
compositor's refresh of the primary display as a cross-check, not a clock
(`ico_display_dwm_refresh`). A clock that stops or is left logs one line, and the first 48 presents
of a lock are logged as their intervals between returns, with the time from the slot to the refresh
that showed each where the clock saw it (`PACE_LOCK_TRACE_FIRST`, `pace_lock_trace_text`)
(`port/platform/window_present.c` (`pace_locked`, `lock_clock_words`)). The lock line, the DWM line,
the trace and the display clock's start line are logged for the first 8 locks of a session, a clock
change for the first 16 (`pace_locked`, `disp_clock_start`). Other pacing lines:
`window: the cap equals the refresh: the game steps every X ms (n refreshes), present mode M` or
`window: the cap ... the refresh: present mode ...` when `video_settings` changes its decision,
`window: present mode M` once at start, `window: display clock: stopped (...)` when the vblank
thread stops itself, and `window: off the screen` / `back on the screen`
(`port/platform/window_host.c` (`video_settings`, `ico_window_open`, `window_disp_take`); `port/platform/window_present.c` (`pace`)).

### The vblank clock

`display_clock.h` is the display's vblanks on the window's clock (`SDL_GetTicksNS`). On Windows
(`display_clock_win.c`) a thread waits on each vblank of the DXGI output whose monitor is the
window's (`MonitorFromWindow` against `DXGI_OUTPUT_DESC.Monitor`) with `IDXGIOutput::WaitForVBlank`
and notes when the wait returned. `dxgi.dll` and `dwmapi.dll` come from the system directory, so an
effects program's `dxgi.dll` beside the executable is not loaded for it. The thread runs at
time-critical priority (a late wake-up is a late note), keeps `ICO_DISPLAY_CLOCK_NOTES` (256) notes
in a ring under a mutex (the oldest dropped), and stops itself when a wait fails or 16 waits in a
row return within 1 ms of the one before (no vblank to wait for: a display switched off, a remote
session). Stopping never waits: a thread still in a wait is left to end on its own after it
(`port/platform/display_clock_win.c`, header comment, `dc_thread`, `ico_display_clock_stop`).

The API: `ico_display_clock_start(sdlWindow)` (false: no clock), `_restart`, `_next(&ns)` (1 a note
taken, 0 none yet, -1 not running), `_name` (the output's name for the log, `\\.\DISPLAY1`),
`_stop`, and `ico_display_dwm_refresh` (`port/platform/display_clock.h`). Every other platform links
`display_clock_none.c`: no clock, `_next` -1, the name `none`.

The window starts the clock with each new lock and stops it when the lock ends and at close; a
display change restarts it on the new output and starts the lock again. The lock takes the notes
when its clock kind is VBLANK; otherwise the window drains them every locked vsync for the display
line (`port/platform/window_host.c` (`window_disp_lock_start`, `window_disp_take`, `window_disp_vsync`,
`ico_window_pump`)).

## Presentation

`rd_present.c` shows the reduced DISPLAY frame (W x H/2) in a centred box of the output with the
shape of the columns it shows (`wExact / 384`, the exact width, with Full pixel on and off; 4:3 in
integer arithmetic at 512) in two blits: DISPLAY to a lines target, nearest, doubling each field
line (skipped with full height); then the lines target to the box, bilinear, black outside, the
columns past the exact width left out of the source rectangle; with Full pixel off on a cropped
frame its scissor is inset by the game's border ([the native frame](#the-native-frame), `rd__border_mask`). The
mirror mode flips the second blit. The output is the swapchain's backbuffer, or a headless RGBA8
texture for the tests and the [replay tool](ARCHITECTURE.md#terms) (`port/render/rd_present.c`,
header comment, `rd__present_box`). After the picture come the overlay (the port's popups and hints,
in output pixels), the deferred text (Enhanced: the frame's text items laid out on the output) and
the top layer (the touch controls); `rd_present_blank` draws the overlay alone (the start-up
screens). With supersampling, or without anti-aliasing when a scaled scene has more texels than the
box has pixels on both axes (never at scale 1), `aa_reduce_ps` box-averages DISPLAY to the box
(`reduceRecord`); with Upscaling: FSR 1.0 and fewer texels than the box has pixels on both axes,
EASU and RCAS draw it at the box's size first ([FSR 1.0 upscaling](#fsr-10-upscaling)); with an effects program
and `effects_depth` `blit_depth_ps` writes the scene's depth beside it (`port/render/rd_present.c`).
The UI box is the 4:3 part of the presentation box (`port/render/rd_present.c` (`rd_ui_box_of`)).
Movies draw their own box ([FMV.md](FMV.md#the-picture-on-screen)). Where the present from SCENE is on (off by
default: [RENDER_POST.md](RENDER_POST.md#the-present-from-scene-off-by-default-until-measured)) and
the replay left the reduction undrawn, the box blit samples SCENE through the reduction's steps
(`blit_scene_ps`) instead of DISPLAY; any of the steps above that reads DISPLAY itself (the CRT
filter, Downsampling, the doubled lines, the effects depth, a capture, the reduce, FSR 1.0) has
DISPLAY drawn from SCENE first (`rd__present_scene_present_why`, `rd__present_scene_draw`).

**The colour adjustment.** Options > Picture's Gamma, Picture brightness, Contrast and Saturation
(`RdSettings.toneGamma`, `toneBrightness`, `toneContrast`, `toneSaturation`, 1..100) are PCSX2's
shade boost: its arithmetic (`bin/resources/shaders/dx11/shadeboost.fx`
`ContrastSaturationBrightness`, luma weights 0.2125, 0.7154, 0.0721) with each value / 50 as its
factor (`pcsx2/GS/Renderers/Common/GSDevice.cpp` `GSDevice::ShadeBoost`), so 50 is the identity; the
one deviation is a 1e-6 floor before the power, where a contrast above 50 takes a dark channel below
0 (`port/shaders/tone.hlsli`). It acts on the finished picture in the box blit: `blit_tone_ps`
(`blit_depth_tone_ps` with the effects depth) in place of `blit_ps`, the factors in `DrawCB.param`,
the bars the cleared black (`port/render/rd_present.c` (`blit`, `depthBlit`), `port/render/rd_tone.c`).
The line doubling, the CRT filter's crop and overlay copies (`rd__present_blit`), the turn into a
pre-rotated swapchain and the MSAA resolve keep `blit_ps`. While every row is 50 (or 0, a zeroed
`RdSettings`) `rd__tone_active` is false and the present is the one without the rows byte for byte.
The deferred text and the overlay draw after the box blit and are not adjusted; the movies draw
their own box and are not adjusted either. The four keys are made at start-up on both outputs
(`rd__enumerate_reachable_screen`). Log: `present: colour adjustment gamma G, brightness B, contrast
C, saturation S (50 = the game's picture)` at start-up when on and at every change.

**The reduction stays a pass of its own.** Even where the box is the window's size (the phone's
Resolution Auto with Full pixel: DISPLAY 2366 texels, the window 2364 pixels), the present is not a
copy of DISPLAY at its own pixels: Full pixel's DISPLAY holds one guard texel more at each side
(`RD_FULL_PIXEL_GUARD`), which the box blit leaves out (`sourceCrop`), so the window's pixel x is
DISPLAY's texel x + 1. The reduction drawn straight into the swapchain image would need its own
viewport shifted by a pixel, which the GPU's floating-point viewport transform does not place to
the bit, and two attachments in one pass cannot be a pixel apart; the present's pass also draws the
text, the overlay and the touch controls, flips for the mirror mode and writes the swapchain's own
format. So the present samples DISPLAY as before; what the picture saves is the reduction's own
clear pass, now its draw's load ([WORK_BUFFERS.md](WORK_BUFFERS.md#passes-cut), the clear carry).

**Captures.** Two requests copy a present's output before the overlay (so never the port's popups,
hints or HUD; the deferred text and the CRT filter are in it), in one texture copy when both are
armed at one present, read back after the submit (`port/render/rd_present.c` (`captureRecord`,
`rd__capture_finish`)). `rd_capture_presented` writes the whole output to a PNG (photo mode, F12's
`-present.png`; `rd_capture_presented_max` box-downscales it first). `rd_capture_shot` is the save
state's pause picture ([PLATFORM.md](PLATFORM.md#saving-and-loading)): it takes only a present of a
frame begun by the time it was asked (`g_rd.frameCounter` then; the present's frame from
`rd_last_present_info`), so a later frame's present drops it, crops to the presentation box (the
CRT filter's box under the filter) and hands the RGBA to the caller, which frees it; a second
request, a failed copy or the shutdown tell the caller none. `rd_present_box_size` is the last
present's box size, the picture's shape on screen.
After the captures' copy and before the overlay, the title's icon capture's hold
(`rd_icon_hold`, `port/render/rd_icon_hold.c`) draws the last picture presented before the icon
pass over a present of a pass frame, so the shot reads the pass while the screen keeps the title
([APP_ICON.md](APP_ICON.md#the-capture-on-the-title)); without a hold nothing there runs.

**Present modes.** The window asks for mailbox through `rhi_prefer_mailbox`; what each backend then
takes is [RHI.md](RHI.md#vulkan)'s (Vulkan: mailbox when preferred, FIFO latest ready with
`ICO_VK_FIFO_LATEST_READY=1`, else FIFO; immediate without vsync) and [RHI.md](RHI.md#direct3d-12)'s
(D3D12: `fifo` with vsync and no mailbox mode with it; the waitable chain, `ICO_D3D12_FRAME_LATENCY`
default 2, puts the wait for the display in the replay's "acquire" phase). `ICO_VK_PRESENT_WAIT=1`
gives the lock its SHOWN clock. A vsync change idles the device and rebuilds the swapchain
(`port/render/rd_present.c` (`rd__apply_display`)).

### The turned swapchain

An Android phone held sideways shows the game's surface turned: the surface's current transform is
ROTATE_90 (or 270 held the other way round; issue 179's Mali-G52 and issue 188's PowerVR logs:
`surface transform 0x2 (offered 0x1ff)`), its extent the window's own, landscape (1612x720,
2400x1080). A swapchain made with the identity transform has the compositor turn every image on
the GPU before showing it, work that preempts the game's own (Google,
"Handling device orientation efficiently in Vulkan with pre-rotation",
android-developers.googleblog.com, February 2020: 1-3 ms a frame and a 40 % higher GPU clock on a
Pixel 4 XL; Arm's `surface_rotation` sample the same). So the swapchain is made with the current
transform as its preTransform and its images the extent turned (720x1612), as the spec asks of a
pre-rotated swapchain, and the compositor shows each image as it is (`port/rhi/vk/vk_swapchain.c`
(`vkr_swapchain_create`), the choice `vkr_prerotate_turns` in `port/rhi/vk/vk_present_mode.c`).
The renderer draws everything it drew into the backbuffer (the box blit, the CRT filter, the
deferred text, the overlay with the touch controls and the frame rate corner, the films, the blank
start-up frames) into a texture of the window's own size and orientation, exactly as before, and
one last pass turns that texture into the swapchain image (`port/render/rd_prerotate.c`:
`blit_vs` with `DrawCB.aux1.w` the quarter turns, the full-screen triangle reading the source at
the turned position, one texel a pixel, nearest, the bytes unchanged). `rhi_swapchain_size` stays
the window's size, so every target, every dump, the box, the touch coordinates (window pixels) and
the captures (F12's `-present.png`, photo mode and the save state's picture, taken from that
texture) are as they were; the picture on the screen is the same, and only the image the
compositor gets is turned.

The turn, from the spec (`VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR`: the image content is rotated
90 degrees clockwise), in the image's 0..1 position (U, V), V down, for the picture's (u, v): 90
(V, 1 - U), the picture's top-left at the image's top-right; 180 (1 - U, 1 - V); 270 (1 - V, U).
Android's present reports suboptimal whenever the swapchain's preTransform is not the surface's
transform (AOSP `frameworks/native/vulkan/libvulkan/swapchain.cpp`, `QueuePresentKHR`): with
identity on a turned surface at every present, which changes nothing and is ignored as before;
pre-rotated, when the phone is turned over (90 to 270), and then the swapchain is made again in the
new turn (`vkr_swap_differs`; the surface poll asks the same).

Where it does not apply: identity and the mirrored transforms (the desktop's surfaces are always
identity), a turn the surface does not offer, a quarter turn whose images would pass the surface's
largest image (Android's is 4096 x 4096 at least), and `[dev] prerotate = false`
(`ICO_VK_PREROTATE=0`), the escape, which keeps identity and the compositor's turn
([CONFIG.md](CONFIG.md)). Direct3D and OpenGL never turn (`rhi_swapchain_rotation` is 0).

The cost: the picture is drawn into its own texture and read once more by the turn, a full-screen
pass of the window's size (about 2 x 10 MB of memory traffic a picture at 2400x1080) and one more
texture of the window's size. It replaces the compositor's own full-screen turn of every image;
whether the trade pays on a given phone (a compositor that turns in the display hardware costs
nothing, and there the extra pass is a cost) shows in the GPU span and the frame rate of the 10 s
lines against a run with `[dev] prerotate = false`.

The lines: at a swapchain made in a new turn `rhi_vk: swapchain 2400x1080 pre-rotated 90 (the
surface's transform 0x2; the compositor no longer rotates): images 1080x2400, the present turns
the picture into them (turn change 1)`, back to identity
`rhi_vk: swapchain WxH no longer pre-rotated (...)`; a swapchain made again for a turn alone `rhi_vk: the surface turned (90 to 270
degrees) at a suboptimal present: the swapchain made again (N times so far)` (the first 8, then
every 100th); the renderer's first picture in a turn `rd: present: the 2400x1080 picture turned 90
degrees into the swapchain's 1080x2400 images in one pass (pre-rotated: the compositor shows them
as they are)`; with the escape, the old `rhi_vk: surface transform 0x2 (offered 0x1ff): presenting
with identity, the compositor rotates ([dev] prerotate = false, ICO_VK_PREROTATE=0)`. When the
texture before the turn cannot be made after an image was acquired, the image is cleared at its
own size and presented (`rd__prerotate_blank`: an acquired image is never left unpresented, the
films' rule), and `rd: present: no WxH texture for the picture before the turn; a blank image is
presented in its place (N times)` says so (the first 8, then every 100th).

**The twin.** A headless device has no swapchain to turn, so the tests use a twin: under
`ICO_VK_FAKE_TRANSFORM=90`, `180` or `270` a headless Vulkan device answers that turn
(`rhi_swapchain_rotation`), the present draws its picture as always and then turns it, in the same
pass, into a texture of the turned size, and `rd_read_presented` reads that texture back and turns
it back on the CPU by the table above (`rd__prerotate_twin_read`); `rd_replay_tool_prerotate`
holds the result to the identity present byte for byte ([Tests](#tests)). The twin turns back by
the shader's own table, so it cannot tell a 90 from a 270 swapped on both sides; the direction
itself is pinned in `shaders_pixel` (`checkTurns` in `port/shaders/test/shaders_pixel_test.c`):
`blit_vs` turning a 3x2 picture 90, 180 and 270 degrees against images written out by hand from
the spec's words and Google's sample (the picture's top-left at the image's top-right at 90).
Only a phone shows whether the spec's reading is the device's.

### The FIFO fallback

With vsync off a surface without immediate mode (Android) presents in mailbox mode with one image
over the surface's minimum. Qualcomm's own Adreno driver can then spend 376-453 ms in
`vkQueuePresentKHR`, one to eight times every 10 s, at the same length whatever the scene and with
the GPU at a steady 28 ms a picture: the queue's wait in the driver or the compositor, each one a
stutter. The window counts them and presents FIFO for the rest of the run once they repeat
(`port/platform/present_fallback.h`, the decision, pure; `port/platform/window_present_fallback.c`,
the window's side, called from `port/platform/window_host.c` (`video_settings`, `present_blocked`,
`ico_window_pace`, `perf_log`)):

- A block is a present that spent 200 ms or more in the driver's present call (the replay record's
  present time, `present_blocked`). Three within 30 s switch, once a run, when the vsync option is
  Off, the swapchain is in mailbox mode, the backend is Vulkan and the driver is Qualcomm's own (vendor id `0x5143`, text naming neither
  `Mesa` nor `turnip`: Turnip on the same tablet showed a few blocks of 230-238 ms in a whole run)
  (`ico_present_fallback_note`; the window's `gate()` asks `ico_present_fallback_gate`, which
  holds the whole decision without the window, `ico_present_fallback_qualcomm_own` in it). Any
  other driver answers
  `GATE_OTHER`: the blocks are counted, mailbox is kept, and the window writes `window: present
  blocked 3 times (204-240 ms) in 8 s on ADAPTER (DRIVER) under mailbox: mailbox kept (presents go
  FIFO by themselves only on Qualcomm's own driver, where the blocks were measured; [dev]
  present_fallback = fifo asks for FIFO here)` once (`ico_present_fallback_other_line`), with no
  `toward FIFO` words on the 10 s lines and no `FIFO fallback armed` on the start's line. A Mali-G52
  (issue 179) took the switch after three blocks of 204-240 ms and its present calls over
  100 ms went from 1-4 to 12-23 a 10 s block (blocks of 285-308 ms inside `vkQueuePresentKHR`), and
  the switch's evidence base, issue 123's Qualcomm logs, had the stall continue under FIFO.
- The switch line is `window: present blocked 3 times (376-382 ms) in 14 s on ADAPTER (DRIVER) under
  mailbox (vsync off, 6 images): presents now FIFO for this run ([dev] present_fallback=off keeps
  mailbox)`. At the step's end the backend's flag is set (`rhi_present_fifo_fallback`), the
  swapchain is made again at its own size as on any present mode change, its time taken out of the
  pacing (`pausePendingNs`), and `window: present mode fifo, FIFO fallback taken after N blocks`
  follows the backend's `rhi_vk: swapchain ... present mode fifo (vsync off, fifo fallback) ...`
  line. Every later swapchain is FIFO with exactly the surface's minimum image count (two when the
  minimum is one).
- The vsync option and `config.toml` are not touched: Options still says Off, and the next run
  starts in mailbox again.
- At 120 Hz a FIFO present waits a refresh (8.3 ms) at most; a 28 ms GPU never fills the queue, so
  the game's own 30 pictures a second stay, and vsync off keeps the paced allowance whatever the
  present mode (`pace_budget_paced_mode`; `pace_policy_test` (`testBudgetFifo120`)).
- The start's `window: present mode ...` line and the summary end `, FIFO fallback armed` where the
  switch can be taken (Qualcomm's own driver only), `, FIFO fallback taken after N blocks` once taken, `, FIFO fallback set by
  [dev] present_fallback=fifo` under that value.
- `[dev] present_fallback` ([CONFIG.md](CONFIG.md#dev)): `auto` (the default) as above, and FIFO from
  the start on Qualcomm's own driver (below); on other drivers `auto` keeps mailbox and `fifo` is the
  A/B; `off` keeps
  mailbox and writes `window: present blocked 3 times over 200 ms in N s under mailbox: mailbox kept
  ([dev] present_fallback=off)` once; `fifo` presents FIFO from the start.

The first two or three stutters (20 to 30 s) still happen before the switch, except on Qualcomm's
own driver, which starts FIFO:

- **FIFO from the start on Qualcomm's own driver (Android).** With `[dev] present_fallback` unset
  or `auto`, on Android only (`ico_present_fallback_start_asked`; Windows on Snapdragon reports the
  same vendor id with Qualcomm's own Vulkan driver, and its surface offers immediate mode, so Vsync
  Off stays immediate there), vsync off, the Vulkan backend and `vendorId` 0x5143 with a driver text naming neither `Mesa` nor
  `turnip` (`ico_present_fallback_qualcomm_own`, `ico_present_fallback_start`), the first swapchain
  is FIFO at the surface's fewest images, as the fallback's own swapchain is, so no mailbox to FIFO
  switch happens mid-run and the GPU draws nothing that is never shown. The window hands the
  rhi the question before the device exists (`window_fifo_set` -> `rhi_present_fifo_start`); the
  swapchain asks it with the device's ids when it is made (`vk_swapchain.c`), only with vsync off,
  and its `rhi_vk: swapchain` line ends `, fifo from the start`. The start line is `window: present
  fifo (Qualcomm's own driver: FIFO from the start; [dev] present_fallback = off keeps mailbox)`
  once, before the `window: present mode fifo` line, and the summary's present word is `, FIFO from
  the start (Qualcomm's own driver)`. `off` keeps mailbox for the whole run (the A/B); `fifo` is
  unchanged; every other device and vsync on are unchanged. The gate sees a FIFO swapchain, so no
  switch is counted or taken after it. The reason is Qualcomm's Adreno best-practices guide (FIFO
  with a minimum image count of 3; mailbox "can sometimes help with frame pacing/latency, but often
  can cost significant battery and generate significant heat for no benefit"). It is not the fix
  for issue 123: the stalls continued under FIFO in three logs. Pacing is the fallback's after its
  switch: vsync off keeps the uncapped rules and the paced allowance whatever the present mode
  (`pace_rt_as_made`, `pace_budget_paced_mode`; `pace_policy_test` (`testFifoFromStart`)).

### The refresh rate and the frame rate pin

Issue 123's log (Xiaomi Pad 6S Pro, 144 Hz LTPO panel, Qualcomm's own driver) shows a present blocking
344 to 365 ms five times in 150 s under mailbox and under the FIFO fallback alike, with the GPU
idle: not the GPU and not the present mode. What the log did not hold was the screen's refresh
rate, so the next log carries it (`port/platform/display_rate.h`, `window_display_rate.c`):

- `window: display refresh: 144.00 Hz, 3048x2032 "<display>" (run time 85.2 s, N changes this run)`
  at the start and in every 10 s block (SDL's `SDL_GetCurrentDisplayMode`; the rate from its
  numerator and denominator where it gives them), `window: display refresh changed: A Hz -> B Hz,
  WxH (run time T s, change N of this run)` for a change SDL announced
  (`SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED`), and `window: display refresh changed without an event
  from SDL: B Hz` for one no event announced. A change is more than 0.05 Hz. SDL posts the event
  from its own thread (Android's Java thread), and `SDL_GetCurrentDisplayMode` and
  `SDL_GetDisplayName` are main-thread calls, so the event watch only counts the events and keeps
  the last one's run time; the 10 s block's poll on the main thread reads the mode and writes the
  change's line with T the event's run time (`display_rate_poll`, pure; `display_rate_test`). The
  line can come up to 10 s after the change; its run time is the change's.
- `window: present calls: N timed (over 20 ms a, over 50 ms b, over 100 ms c, over 300 ms d), longest
  M ms, total T ms` in every 10 s block, on every platform: each presented replay's present time
  (the submit thread's own timing of its present call, `RdPerfRecord.presentMs`) in every row it
  is over (`port/platform/present_hist.h`). The older `window: present blocked N times over 50 ms`
  line and the first-8-then-every-100th `a present blocked` lines stay.
- Android, 11 and later: while the Frame rate row is a number the window asks the system for that rate
  as a fixed source (`window_frame_rate_pin`, from `video_settings`: `ANativeWindow_setFrameRateWithChangeStrategy`
  with only-if-seamless, or `ANativeWindow_setFrameRate` where that is the only one the phone has;
  both through `dlopen("libandroid.so")` and `dlsym`, so the APK keeps minSdk 29; the ANativeWindow
  from `SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER`). Original, `[dev] frame_rate_pin = off` and a rate
  above 1000 ask for none and release an earlier ask; the window closing releases it. Uncapped asks
  for the display's highest rate (the next item).
  A seamless change only: a mode change that blinks the screen is not asked for. The decisions are
  `display_pin_mode`, `display_pin_rate` and `display_pin_next` (pure; `display_rate_test`). The first
  call says `window: frame rate pin: on ([dev] frame_rate_pin = auto); the device offers the call` (or
  `does not offer`, or `(no native window from SDL)`), then one line each time the ask changes:
  `window: frame rate pin: asked 60 Hz (fixed source; the Frame rate row is 60) with <call>:
  returned 0` (`(refused)` after a return other than 0, tried again at the next change), and
  `window: frame rate pin: released (the Frame rate row is Uncapped) with <call>: returned 0`.
  The ask is a vote on the Surface: going to the background destroys the SurfaceView's surface and
  the foreground brings a new native window with no vote. The pin keeps the native window it asked
  on (`DisplayPin.surface`); a call with another one, or the pump's `resume_recheck` after the app
  came back (`window_frame_rate_pin_resumed`: the pointer may be reused), forgets the ask
  (`display_pin_surface`) and asks again: `window: frame rate pin: asked again for a new surface:
  60 Hz (fixed source; the Frame rate row is 60) with <call>: returned 0`. A new surface with no
  rate wanted asks and says nothing. Nothing runs on any other platform. It is a hint to the system's refresh rate governor: it does not
  change the game's own pacing. The Pixel 4 XL (Android 12) did not take it: in play its
  surfaceflinger dump shows the layer's `60.00fps ExactOrMultiple OnlySeamless` vote and the panel
  at 90 Hz, the display's primary range one rate (`[90.00fps 90.00fps]`), where Android's selector
  scores only a focused layer's ExplicitDefault or ExplicitExact vote; the fixed source votes
  ExactOrMultiple ([ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md), `ICO_RD_PIN_COMPAT`).
  Later runs on the same phone with the primary range `[0.00fps 90.00fps]` took it, with the fixed
  source as with the default compatibility: the dump's `Current mode: ... fps=60.00`, the display's
  refresh read back 16.70 ms. The game paces by the rate SDL read at the start under a number
  (`display_refresh_pick`), so it kept 90 Hz in its period and its lines while the panel ran at 60
  (a release candidate's `ICO_RD_PANEL_RATE=1` paces by the reported rate where it is the pin's
  own ask).
- Android, Uncapped: the owner's phone (Pixel 10 Pro Fold, a panel offering 60 and 120 Hz)
  ran four Uncapped runs at 120 Hz twice and at 60 Hz twice (the `window: display refresh:` lines),
  because Uncapped asked for nothing and the system chose; at 60 Hz Uncapped was capped at 60 (the
  uncapped-under-mailbox gap is one refresh). Under Uncapped the window now asks for the highest rate
  the display's own mode list offers at the current mode's size: `IcoActivity.displayModes`
  (`Display.getMode()`'s physical width and height, then each `Display.getSupportedModes()` mode's
  width, height and rate; `host_android.c` `ico_android_display_modes`, at most 64 modes read), the
  rates of that size chosen by `display_top_rate` (rates within 0.05 Hz are one; 0, negative and
  above 1000 Hz are not counted) and the rule by `display_pin_want` (pure; `display_rate_test`). No
  rate is written anywhere: the list is read again at every call of the pin (the options applied,
  SDL's display and mode events, a new size, the app coming back, a display report from the
  activity) and in every 10 s block while the row is Uncapped. The ask is the numbered rows' call
  with the same arguments: fixed source (the strongest vote the call has, as the numbered rows ask;
  at the panel's top rate there is no multiple to confuse it with) and
  `ANATIVEWINDOW_CHANGE_FRAME_RATE_ONLY_IF_SEAMLESS`, with the mode's own rate (119.88 is asked as
  119.88; the state keeps whole Hz). It is made only with `ANativeWindow_setFrameRateWithChangeStrategy`
  (Android 12, API 31): the NDK header says the plain call is the same with only-if-seamless, but that
  sentence was written with API 31 and Android 11's own behaviour is not documented there, so
  Android 11 keeps today's behaviour under Uncapped. Uncapped asks for none (today's behaviour) and says
  why once per reason: `window: frame rate pin: Uncapped asks for no rate: <reason>; the system
  chooses the refresh rate as before`, the reason one of no seamless-only call, `the display's modes
  could not be read`, `the display lists no mode at the current mode's size WxH (N modes listed)`,
  `the display offers one rate at WxH (60 Hz, N modes listed)`, and `the system refused the ask
  (returned R), so it is not made again this run` (after the refused ask's own line). A new ask is
  never made while the window has no input focus (`SDL_WINDOW_INPUT_FOCUS`; an ask already held is
  kept): `window: frame rate pin: Uncapped's ask waits for the window's focus (no new ask while the
  window has none)`; the 10 s block asks once the focus is back. The other guards are the numbered
  rows': a native window from SDL and a device that offers the call. `[dev] frame_rate_pin = off`
  turns Uncapped's ask off too (`display_pin_want` checks it before anything else). The ask's line:
  `window: frame rate pin: asked 120 Hz (fixed source; the display's highest of 60, 120 at 1080x2364;
  the Frame rate row is Uncapped) with ANativeWindow_setFrameRateWithChangeStrategy: returned 0`
  (`asked again for a new surface: 120 Hz ...` after the app came back; more than 8 rates: `of N
  rates, the highest 8: ...`). It is released exactly as the numbered rows' ask: Original, the window
  closing, and the Surface's end in the background (the vote goes with the Surface; the foreground
  asks again). The same rate for the other reason (the row 120, then Uncapped at a highest of 120) is
  a new ask, so the line says which (`DisplayPin.uncapped`). The vsync lock never applies under
  Uncapped (it needs a cap equal to the refresh), so nothing there changes. Where the highest rate is
  the one the panel already runs at, nothing visible changes: the ask only keeps the system from
  lowering it.
- Android, the refresh the game reads: SDL's Android side passes the display's rate only from
  `SDLSurface.surfaceChanged` (`mDisplay.getRefreshRate()` with the surface's size, SDL 3.4.18's
  Java), and a panel that switches rates without a resize leaves SDL's current mode at the old rate:
  no Android log in the evidence folders shows a `display refresh changed` line, including the
  issue 211 phone that started at 120 Hz and asked for 60 (its present mode stayed mailbox: the lock
  saw 120). So `IcoActivity` listens to `DisplayManager.DisplayListener.onDisplayChanged` while the
  activity is visible (`startDisplayWatch` in `onStart`, `stopDisplayWatch` in `onStop`) and pushes
  `Display.getRefreshRate()` when the display's rate or mode list changed (`nativeDisplayRate`,
  `host_android.c` `ico_android_display_hz`, with the mode list's hash). The game paces by that rate
  only while the Frame rate row is Uncapped (`display_refresh_pick`, pure; `display_rate_test`):
  `window_refresh_ns` (`window_host.c`) and the refresh line take it over SDL's there
  (`window_display_refresh_hz`), so under Uncapped the pacer's refresh period, the
  uncapped-under-mailbox gap (`window_present.c`, `pace_present_gap`), the performance hints' target
  (`window_perf_hint.c`, the gap) and the evenness line (`rd_even_line`) follow the panel: each reads
  `window_refresh_ns` at its use, none keeps a copy. A number and Original keep SDL's rate, so the
  vsync lock and the present mode are decided exactly as before the listener: at Android's default
  (60 with vsync on) a phone whose panel the pin moves to 60 and a touch boost back to 120 would
  otherwise flip the lock and remake the swapchain twice a touch. Under Uncapped a report cannot
  flip either: the lock needs a cap above 0 (`pace_cap_equals_refresh`, `pace_policy.c`, false for a
  cap of 0 or less), so `video_settings`' fifo is 0 and the mailbox choice does not read the
  refresh. The pump does no more than ask the pin again after a report under Uncapped
  (`window_display_rate_pump`: the mode list may have changed); it applies no video settings and
  makes no swapchain. A report equal to the last one is not sent (`IcoActivity.sendDisplay`,
  `Arrays.equals`) and one equal to the last one acted on does nothing (`display_report_new`: the
  rate within 0.05 Hz and the list's hash). The pin sets the row before `video_settings` decides the
  lock, so a change between Uncapped and a number decides on the new row's rate. The 10 s block writes
  `window: display refresh changed: 60.00 Hz -> 120.00 Hz ...` at the report's run time under
  Uncapped; a change of the row between Uncapped and a number can show as a change line too (the
  rate read switches between the report and SDL's). Nothing about it is measured on a device yet.
- Desktop (Windows, Linux, macOS) and iOS: no ask under any row (`window_frame_rate_pin` is empty
  there); Uncapped presents as fast as the present mode allows (one a refresh under mailbox, back to
  back with vsync off and an immediate mode), and SDL's display mode events keep the refresh current.
  A desktop display does not change its refresh rate by itself the way a phone's governor does, and a
  variable refresh display (the Steam Deck's, a VRR monitor) follows the presents; nothing there is
  touched. iOS has no frame rate request in the port (no `CADisableMinimumFrameDurationOnPhone` in
  `port/platform/ios/Info.plist.in`); whether a ProMotion iPhone holds the game at 60 Hz without it is
  not checked here.

- `window: present stalls: 1 over 250 ms in 10.0 s (340 ms at 120.00 Hz: the replay before began
  33.4 ms earlier, the present held 253.3 ms past the replay's GPU span, GPU idle before it not
  measured (the GPU clock restarted)); GPU clock restarts 1; GPU span 27.4 ms a replay (26.7-28.7
  ms, band 25-30 ms; stalled replays 87.1 ms); display 120.00 Hz; GPU clock not readable` in every
  10 s block from the run's first stall on, on every platform (`port/platform/present_stall_block.h`,
  fed every record from `window_stall_after`, closed in `window_stall_gpu_block`). Per stall (a
  present of 250 ms or more): its length, the display's rate as it popped (read, never asked:
  `window_refresh_ns`), the CPU-side interval since the replay before began (`RdPerfRecord.startMs`;
  it bounds the GPU's idle before the stall where the GPU's own counter cannot), the time the
  present held past the replay's GPU span, and the GPU idle before it (or why not measured: the
  clock restart of `rd_perf_gap_step_ex`). Then the block's GPU clock restarts (at a stall or not),
  its GPU span over the replays that did not stall (mean, range, 5 ms band) against the stalled
  spans, the display's rate at the block's end and the kernel driver's GPU clock where readable.
  The blocks before the first stall write nothing and still count. At the window's close:
  `window: present stalls this run: 7 over 250 ms in 3.3 min (2.1 a minute); 7 with the GPU clock
  restarted, 1 after a CPU-side gap of 80 ms or more (6 under, 0 not known), held past the GPU span
  248-262 ms; by display rate: 120.00 Hz 7 in 3.3 min (2.1 a minute); by the block's GPU span:
  25-30 ms 7 in 3.0 min (2.3 a minute), ...` (`window_stall_run_summary`; the last part block joins
  first; each stall counts at its own display rate, each block's time at the rate at its end).
  What each figure decides is in [ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#issue-123s-present-stalls-what-the-mechanisms-predict)
  (`present_stall_block_test`).

### Downsampling

`RdSettings.downsample` (Options > Picture > Downsampling: To original size; `[video] downsample =
"box"`, default `"off"`, kept outside the preset) draws the scene at the Resolution row's scale and
box-averages DISPLAY to its GS size, `w x h` of the target record (twice the rows with the full-height
scene), before the two blits above, which then draw it exactly as they draw Resolution 1x: the line
doubling, the crop of the columns past the exact width, the border mask and the mirror. The reduce
is `aa_reduce_ps` with no crop, into a texture of its own (`s_down`), integer with its rounding
defined, so its bytes are the same on every backend; the reduce to the window's box is skipped
after it (`port/render/rd_present.c` (`downsampleRecord`, `reduceInto`)). It is in force
(`g_rd.downsample`) with a scale or a fixed size and no CRT filter; never at the `window`
resolution (one texel an output pixel already); at 1x it is in force and does nothing (DISPLAY is
its GS size) (`port/render/rd_present.c` (`rd__apply_display`)). With it, supersampling is measured
against the GS grid instead of the window: `perPx` is the scale, so 4x with SSAA2 adds nothing (the
`skipped: the resolution has 4.00 texels an output pixel` note), 2x with SSAA4 draws 4x and 1x with
SSAA2 draws 2x, one reduce for both. The display line ends its options with `, downsampled to original
size` and is logged again when that changes. The replay tool's `--downsample` sets it, and `--stats`
prints `present: downsample WxH -> wxh, window reduce off|WxH -> wxh` (`rd__last_present_reduce`).

### FSR 1.0 upscaling

`RdSettings.upscale` = `RD_UPSCALE_FSR1` (Options > Picture > Upscaling: FSR 1.0; `[video]
upscaling = "fsr1"`, default `"off"`, kept outside the preset) runs AMD FidelityFX Super Resolution
1.0 at the present: where the picture the box blit would stretch (DISPLAY, line-doubled or full
height, after Downsampling when that ran) has fewer texels than the presentation box has pixels on
both axes, its visible columns (the width less `sourceCrop` at each side) are drawn into a texture
of the box's size by EASU (`fsr1_easu_ps`, AMD's edge-adaptive upscale; the crop through the
viewport and offset of `FsrEasuConOffset`) and sharpened into a second by RCAS (`fsr1_rcas_ps`),
which the box blit then draws one texel a pixel, nearest: the border mask, the mirror (a nearest
flip, as after the window's reduce, so the effects depth flips with the colour), the colour
adjustment, the deferred text, the capture and the overlay are as without it
(`port/render/rd_present.c` (`rd__present_record`), `port/render/rd_fsr1.c` (`rd__fsr1_record`)).
The step comes after the window's reduce: a picture with more texels than the box keeps the reduce
(supersampling, a resolution above the window's), one with as many (the `window` resolution, the
one-texel-a-pixel window of `snapWindow`) or a mixed case (more across, fewer down) the plain
blit. Never under the CRT filter (it draws its own box from the PS2's pixels) and never at the
`window` resolution (`rd__fsr1_apply`, from `rd__apply_display`). Off (or `RD_UPSCALE_FSR3`, the
temporal upscaler's value, [below](#fsr-31-upscaling)) nothing here runs and the present is the one
without the row byte for byte.

**The sharpness.** `RdSettings.upscaleSharpness` (Options > Picture > Sharpness, 0..100 in tens,
`[video] upscaling_sharpness`, default 80) is RCAS's stops of sharpness taken away,
`2 (1 - s / 100)`: 100 is RCAS at its sharpest (0 stops), 80 is 0.4 stops, 0 is 2 stops. AMD
specifies EASU for up to 2x a side (4x the area); past that on either axis (Resolution 1x on a
1440p or 4K screen, the phone's Auto at 1x stretched 2.1-2.4x) RCAS takes half a stop more, so it
does not sharpen the stretch's softness into edges (`rd__fsr1_stops`).

**The shaders and the constants.** `port/shaders/fsr1.hlsl` supplies the callbacks AMD's headers
ask for (`FsrEasuRF/GF/BF` the three gathers, `FsrRcasLoadF` a clamped `Load`) and includes
`port/third_party/fsr1/ffx_a.h` and `ffx_fsr1.h`, unmodified, on the 32-bit path (`FSR_EASU_F`,
`FSR_RCAS_F`, `FSR_RCAS_PASSTHROUGH_ALPHA`; no `A_HALF`: no 16-bit types, so SPIR-V 1.0 core and
GLSL 4.30 hold it on every backend). Both entries run behind `blit_vs` with `IcoFsrCB` in the DrawCB
slot ([SHADERS.md](SHADERS.md#files)); EASU's alpha is the input's, bilinear, at the pixel's
position (EASU filters colour alone). The constants are computed on the CPU by a C copy of AMD's
`FsrEasuConOffset` and `FsrRcasCon`, the same float operations in the same order
(`rd__fsr1_easu_con`, `rd__fsr1_rcas_con`). Two RGBA8 textures of the box's size (about 12 MB at
2340 x 1080), made on first use and remade on a change of size, freed at shutdown
(`rd__fsr1_shutdown`). Both keys are in the start-up set on every device that has the modules
while Upscaling is FSR 1.0 (`rd__enumerate_reachable_screen`, the CRT family); a change of the row
reruns the set before the next replay (`displayPipelines`), so a start with Upscaling Off or FSR 3.1
compiles neither (no FXC run on `fsr1.hlsl` on Direct3D 11, two pipelines fewer on a phone).

**Log lines.** The display line ends its options with `, upscaling fsr1 (sharpness S)` in force,
`, upscaling fsr1 off (the CRT filter draws its own box)` or `(the window resolution)` asked but
not in force, and is logged again when that or the sharpness changes. Each change of the pass's
sizes or stops logs `present: fsr1 WxH (C columns shown) -> wxh, sharpness S (RCAS K stops)`, with
`, past 2x a side: half a stop softer` when it applies (the first 8, then every 100th); a device
where a pass cannot be made logs once `present: fsr1 cannot draw here (...): the picture is
stretched as with Upscaling off`. The replay tool's `--fsr1 [S]` sets it (S the Sharpness, default
80), and `--stats` prints `present: fsr1 WxH -> wxh` or `present: fsr1 off`
(`rd__last_present_fsr1`).

**Licence.** AMD's two headers are MIT (Copyright (c) 2021 Advanced Micro Devices, Inc.), vendored
unmodified with their licence in `port/third_party/fsr1/`; the row, the pinned commit and the files'
SHA-256 are in [THIRD_PARTY.md](../THIRD_PARTY.md), and the notice ships in `NOTICES.txt`.

### FSR 3.1 upscaling

`RdSettings.upscale` = `RD_UPSCALE_FSR3` (Options > Picture > Upscaling: FSR 3.1; `[video] upscaling =
"fsr3"`) with `RdSettings.upscaleQuality` (Upscaling quality: Native AA / Quality / Balanced /
Performance = the ratios 1.0 / 1.5 / 1.7 / 2.0, `[video] upscaling_quality`, default `"native"`) is
AMD's temporal upscaler, FSR 3.1.4 from the FidelityFX SDK v1.1.4 built from source
([BUILDING.md](../BUILDING.md#fidelityfx-upscaler-fsr-31)), on Vulkan (Linux and Windows)
(`port/render/rd_fsr3.c`, `rd_upscale_temporal.c`, `rd_upscale.c`).

**What it does.** The scene is drawn at the render scale r = d / ratio (d the display scale the
Resolution row, "window" or Auto gives; [The render and display scales](#the-render-and-display-scales))
with a sub-pixel jitter a present (Halton (2, 3) at index % FSR's phase count,
`ceil(8 ratio^2)` for the pair of widths: 18 at 1.5); its colour, depth and motion vectors
([RENDER.md](RENDER.md), "Velocity") go to FSR 3.1 at the upscale point, after the whole post
chain, before the game's own 2D layer ([RENDER.md](RENDER.md), "The upscale point"), and FSR
writes UPSCALED (the composite) at the display scale from the jittered pictures it has accumulated;
the 2D layer (the brightness, fades, letterbox, film noise, save tile and text of lists 11-12) is
then drawn into it at the display scale and the reduction reads it in SCENE's place
([DISPLAY_LAYER.md](DISPLAY_LAYER.md)). **Native AA (ratio 1.0) is the
default**: the scene at the Resolution row's own scale, FSR as a temporal anti-aliasing of it. The
other qualities draw the scene smaller and rebuild it; this game's 512x448 picture costs little to
draw, so they buy little time and cost sharpness. MSAA and supersampling are off while it runs
(the row says "(off: FSR 3.1)"); the Sharpness row (shared with FSR 1.0) is FSR's sharpening at
Sharpness / 100, off at 0.

**The inputs** (`rd__fsr3_dispatch`): SCENE's RGBA8 colour; SCENE's `D32F_S8` depth read through its
depth aspect (in place, or the effects-depth copy where the device cannot sample it in place), the
context made with `INVERTED_DEPTH` because the GS Z grows toward the eye; VELOCITY (RGBA16F, pixels
of the render target from the current picture to the one before, FSR's own convention: motion
vector scale (1, 1) times `[dev] velocity_sign`), cleared to zero motion by the upscaler when the
replay drew no velocity pass; UPSCALED (RGBA8, a storage texture). The jitter in texels (x right, y
down; FSR's convention); `frameTimeDelta` the present clock's step times the presents since the
last dispatch; `reset` on the first dispatch, a new size, a camera cut (a discarded frame's
carried), the wall's cut or the interpolator's camera snap, the first picture after keep frames,
and a forgotten history, one reason counted ([DISPLAY_LAYER.md](DISPLAY_LAYER.md#history-resets));
the frame camera's near
and far (passed swapped, as FSR takes them under inverted depth) and the vertical angle from the
game's projection distance (`2 atan(gsH / 2 / zoom)`); pre-exposure 1; auto exposure on. The depth
is not the standard projective depth FSR models (GS Z, `z * 2^-33` on D32), so FSR's depth-based
disocclusion is approximate. In one sentence, three inputs are not what FSR assumes and are
accepted as quality-only, checked on hardware: the gamma-encoded RGBA8 colour is given as linear
(no `NON_LINEAR_COLOR` flag), auto exposure is on for a picture that is not HDR, and the depth is
the game's own GS Z rather than a projective depth. A re-shown present (the still re-present) does not dispatch: UPSCALED
stays and the next dispatch is told how many presents passed.

**The context** (one per render size, display size and flags): made at the first dispatch of a size
on the render thread, where `ffxCreateContext` builds FSR's compute pipelines (`upscaling: FSR 3.1
context made at frame N in T ms: render WxH -> display WxH (ratio R), jitter phase count P,
FidelityFX 3.1.4, GPU memory M MB (A MB aliasable)`; T is the stall it cost). When the targets are
made again (a display change, a window drag) and FSR 3.1 stays in force, the context is kept and the
next dispatch uses it if the render size, display size and flags are the same (`upscaling: FSR 3.1
context WxH -> WxH kept at frame N (the targets made again at the same sizes; K times so far)`, the
first 8 then every 100th); otherwise, and when FSR 3.1 leaves force, it is given back and destroyed
once the pictures that used it have finished (a few replays later; `... destroyed (the pictures
that used it finished)`), or at the renderer's shutdown with the GPU idle. **Memory:** FSR's own textures, 23.5 MB at 640x480 -> 960x720 and 32.3 MB at
640x480 -> 1280x960 on lavapipe, growing with the display size (AMD gives 45 to 300 MB at the
usual PC sizes); the line names it.

**What ghosts.** Everything drawn into SCENE without motion vectors is accumulated as if it stood
still: sprites and particles of the scene (the glow composites, the smoke, the sparks: zero
velocity) and the motion blur's ghost. Moving particles leave a trail; the motion blur's ghost smears
a little. The game's 2D layer is not among them: the brightness, the fades, the letterbox, the film
noise, the save tile, the subtitles and the game's text (lists 11-12 after their
last scene-class command) are drawn over the upscaled picture at the display scale, the display
layer ([DISPLAY_LAYER.md](DISPLAY_LAYER.md)), so they are neither accumulated nor sharpened. What
can still reach FSR of them: a frame whose lists 11-12 hold a scene-class command (a Z-tested world
line, mostly the game's debug draws) sends what precedes that command through FSR that frame
(counted in the 10 s line as `frames with the layer begun after a scene-class command`), and a frame
the layer refuses (`display layer: frame N: not begun (<why>)`) is upscaled whole, 2D included.
Keep frames (a stage switch's fade, the picture before darkened 112/128 a tick) do not dispatch: the
composite is held 1:1 and darkened once a tick, so the fade stays sharp while it darkens and the
next picture after it starts a new history. With `[dev] display_layer = false` the 2D layer is drawn
into SCENE and upscaled with it, and a keep frame upscales the darkened picture again each tick,
for an A/B. The follow-up: a reactive mask from the particle draws. The motion
vectors come from the VU vertex pre-pass's second record of each draw (`rd_replay_vu.c`): with the
pre-pass off (`[dev] vu_prepass = false`, a failed self-test, a record that could not be made)
FSR 3.1 still runs, but VELOCITY stays zero and every moving object trails; the first dispatch in
that state logs `FSR 3.1: the vertex pre-pass is off, so moving objects carry no motion: expect
trails (REASON)` (`rd_upscale.c prepassNote`), and the 10 s velocity line counts the draws left
at 0.

**The upscaler's pictures** (issue 203; `port/render/rd_upscale_capture.c`,
`port/platform/upscale_pictures.c`). A dump holds no history, so a replay here cannot show what
FSR 3.1 built on the reporter's GPU over many frames. With an upscaler in force, F12 and Settings'
bug-report row also write four pictures beside `frame-<stamp>-present.png`, taken at the next
dispatch of the upscale point (copies on the replay's command list after the dispatch, outside any
pass, into textures of the capture's own; read back and written after the submit of the present
that follows, before that present's own picture; no picture changes, `rd_replay_tool_fsr3_dump`
compares the present with and without them):

| file | what | how to read it |
| --- | --- | --- |
| `-scene.png` | SCENE as the upscaler received it: render size, the whole post chain drawn, jittered, opaque | the port's picture before the upscaler: a flaw here is the port's (a pass, the fog, the water) |
| `-velocity.png` | VELOCITY, render size: x and y in R and G about 128 (8 levels a texel), the length in B (16 a texel), black where no draw wrote a motion vector (`rd_replay_tool --velocity-dump`'s mapping) | what moves for the upscaler; black areas are drawn without motion vectors (list 2's sea, particles, list 11) |
| `-depth.png` | SCENE's depth as the upscaler received it, the 24-bit step (depth x 16777215): R its top 8 bits (a grey picture of the depth), G the next 8, B the low 8 | the depth FSR's disocclusion reads; a pattern in G or B the eye cannot see in R is still there; not written where the device cannot read depth back (D24S8; the line says so) |
| `-composite.png` | COMPOSITE right after the dispatch, display size, before the display layer's draws | the upscaler's output alone: a flaw here and not in `-scene.png` is the upscaler's |

The bug-report row's pictures are halved (a 2 x 2 box) until they are at most 2560 wide and go into
its zip while the zip stays under 24 MB (GitHub's limit is 25 MB; a picture that would pass it is
left out and named), in the order composite, scene, velocity, depth (they barely compress, about 3
bytes a pixel, so the cap leaves out the last first and keeps the pair that tells the port's lines
from the upscaler's); F12's are full size and stay loose, as its present picture. The lines: the
renderer's `upscale capture: frame N: <stem>-scene.png, -velocity.png, -depth.png, -composite.png:
scene.png WxH, ... (read back in T ms; the upscaler's inputs and output: lines in -scene.png are the
port's, lines only in -composite.png are the upscaler's)`, a picture not given to the upscaler named
"none (not given to the upscaler)"; the window's `window: F12: wrote <stem>-scene.png, -velocity.png,
-depth.png, -composite.png (the upscaler's inputs and output: lines in -scene.png are the port's,
lines only in -composite.png are the upscaler's)` and, for a report, `window: bug report: the
upscaler's pictures: <name> (N bytes) added; ... K of 4 in <zip>`. Without an upscaler the request is
dropped at the next present (`upscale capture: no upscaler in force at the present after the
request: ...`). While the request waits for a dispatch the still re-present is refused (a re-shown
present does not dispatch; the 10 s `interp: still re-present` line counts those presents: `(N of
them for an upscaler capture waiting for a dispatch)`), so the next present replays and dispatches.
A keep frame does not dispatch either (a fade, a loading picture): the request waits for the first
present that does (`upscale capture: the present after the request did not dispatch the upscaler
(a keep frame: ...): ... the bug-report zip waits for them (at most 60 presents and 2 s ...)`), at
most 60 presents and 2 s (both), then is dropped (`upscale capture: no dispatch of the upscaler in N
presents over T s after the request (keep frames throughout): ... the bug-report zip goes without
them`). `rd_upscale_capture_state` tells the window the outcome: while it is pending the window adds
the present's picture to the zip at once (`window: F12: the upscaler's pictures are not taken yet
...`) and the four when it comes (`window: F12: the upscaler's pictures came N pumps after the
present's`, then the usual lines); an upscaler that was asked and gave none is said (`window: F12:
the upscaler's pictures are not beside <present>: <why>; the bug-report zip goes without them`). The
renderer's line names the presents waited (`...; N presents without a dispatch before it; ...`). `rd_replay_tool --fsr3-dump DIR`
writes the same four from a dump (the last replay's dispatch), for a side-by-side with a reporter's.

**What the frames held** (the 10 s line under an upscaler, `rd__upscale_note_frame`): `upscale
point: 10 s: the N pictures dispatched held: the fog in F, the glow chain in G, the aura in A, the
depth of field in D, the motion blur in M, film noise in K, render-to-texture blocks (the water's
reflections) in R; FSR 3.1 fp16 <words>` (`off (the port's default; [dev] fsr3_fp16 = on for
the half-precision path)`, `on (dev)` or `off ([dev] fsr3_fp16 = on, the device offers no fp16)`:
`rd_fsr3.c rd__fsr3_fp16_word`; each frame's lists scanned once a frame number:
the post stubs by kind, a TARGET naming a block, the film noise), beside the velocity line's counts
of the draws left without motion vectors. **Precision.** FSR 3.1 runs in full precision on every GPU (`[dev] fsr3_fp16`, default `off`):
the FidelityFX context is made as on a device without fp16, so every pass takes its fp32 build
(`tools/ffx/patches/0004-vk-fp32-default.patch`: `GetDeviceCapabilitiesVK` reports fp16 only for
`ICO_RD_FSR3_FP16=1` or `on`, which the port exports for `[dev] fsr3_fp16 = on`; `rd_fsr3.c
rd__fsr3_fp16_dev_on` reads the same variable). Why: the lines below carry the mark of reduced
precision, and AMD's FSR 2.1 notes moved half-precision computations to full precision for colour
range and temporal stability; fp16 is only a speed path, and this game's picture is cheap. To opt
in: `[dev] fsr3_fp16 = on` (`auto`, the old default's word, reads as `off`). The display line, the
first dispatch's line, the summary and the 10 s line say `fp16 off (the port's default; [dev]
fsr3_fp16 = on for the half-precision path)` or `fp16 on (dev)` (`off ([dev] fsr3_fp16 = on, the
device offers no fp16)` where it asked and the device has none). One A/B switch, not a row: the
environment's `ICO_RD_FOG_JITTER=0`: the fog's draws take no jitter, so the fog dither's Bayer
phase (`fog_lut.hlsl`) stays at 0 while the scene is jittered (`rd_jitter.c rd__fog_jitter_in`, one
line when it acts).

**Issue 203's lines** (a GTX 1660, FSR 3.1 Quality at 2560x1440; the reporter's present
picture measured with `docs/port/evidence/display/` (`slant.py`, `comb.py`; the outputs
`reporter-*.txt`; the picture is not in the repository)): dark columns exactly vertical
on the screen (the column profiles of 60-row bands align at shift 0 with correlation 0.84 to 0.97
from the horizon to the grass), over the sea and the fogged cliff foot, absent where the sun's haze
is. Their spacing doubles at 1/16, 1/8 and 1/4 of the picture's width (about 4, 8, 15.5 and 31
window pixels in the four octaves left of the middle) and starts again at 1/2: a pattern keyed to
power-of-two fractions of a coordinate normalised to the width, the mark of reduced-precision
arithmetic on it; the port's shaders hold no half-precision type, FSR 3.1 runs every pass but RCAS
in fp16 on that GPU (before this default). No lavapipe replay of the dumps shows them (FSR 3.1 at Quality 80 and 0,
Native, `--presents 8|64`, `--repeat 8`, the blended dump, the reporter's filter, height, fog path
and DATE path, 2560x1440 and 1920x1080, with the water's blocks at their GS size (`--water-ps2`), the column high-pass 0.12 to 0.14
levels against the reporter's 0.9 to 1.4), and the dump draws the sea's three pack-textured layers
blank (the reporter's texture pack). Hence the full-precision default above; the pictures above
confirm it on the next report.

- **Support.** `rd_upscale_temporal_supported()` (`port/render/rd_fsr3.c`): a build with the
  upscaler (`ICO_FFX`), the Vulkan backend, a Vulkan 1.2 or later device, external compute offered
  (`rhi_device_compute_caps`) and the FidelityFX extensions whole (`RhiComputeCaps.externalExts`,
  [RHI.md](RHI.md#native-handles-for-external-compute)). Not on Direct3D 12 (not built: the
  SDK makes its DXIL with Windows-only tools), Direct3D 11, OpenGL or Metal. The answer is logged
  once and again when it changes: `upscaling: FSR 3.1 is available (Vulkan, FidelityFX SDK 3.1.4)`
  or `upscaling: FSR 3.1 is not available (REASON); ...`, the reasons being "this build has no FSR
  3.1 (built without the FidelityFX SDK)", "it runs on Vulkan; the Direct3D 12 path is not built",
  "it runs on Vulkan, and the graphics API in use is another", "the Vulkan driver is X.Y, FSR 3.1
  needs 1.2", "the device's compute support: ...", or the dedicated-allocation one;
  `rd_upscale_temporal_why()` returns it. A saved `"fsr3"` that is not supported shows "FSR 3.1
  (off: not available)", is drawn as Off and stays in the config.
- **Exclusions** (enforced in `rd__upscale_temporal_on`, reported by the settings layer): off under
  the CRT filter and while `downsample` is on (one or the other); at the Original preset or a
  display scale of 1x or less only Native AA (ratio 1.0, `rd__upscale_temporal_ratio`); MSAA and
  SSAA read as off while it runs (`rd__aa_requested`, `rd_aa_off_for_temporal`). Under Auto the
  host sends the window as the display and Auto's step as the cap on r (`rd_upscale_ratio_of`, the
  ratio for the settings about to be sent): the ratio in force is then d / r, logged.
- **Full pixel.** FSR 3.1 takes no source or destination offset, so SCENE's texture (the frame's
  exact width plus its guard texels at r) maps onto UPSCALED's whole (the same at d): the window lands
  within guard x (1 - r/d) display texels of its place, under a GS pixel.
- **One source of truth.** The upscale point's switch has two sources: the settings (FSR 3.1 in force,
  `rd__upscale_follow` from `rd__apply_display`, its ratio `rd__upscale_temporal_ratio`) and
  `rd__upscale_set` (`rd_replay_tool --upscale-test`, the tests, `[dev] upscale_test`, which run the
  test's bilinear stand-in); the second wins while on. `rd__upscale_by_fsr3()` says which the hook
  (`rd_upscale_hook.c`) runs.
- **Developer keys.** `[dev] upscale_debug_view = true` draws FSR's debug view in place of the
  picture (`FFX_UPSCALE_FLAG_DRAW_DEBUG_VIEW`: the motion vectors, the reactive and lock masks; the
  desktop check of the velocity's sign and of the depth, `[dev] velocity_sign`), `[dev]
  upscale_debug_checks = true` makes the context check its inputs, with FidelityFX's messages in the
  log (`upscaling: FidelityFX warning: ...`, the first 8 then every 100th).
- **Log lines.** The display line ends with `, upscaling fsr3 quality (ratio 1.5, render 1280x672 ->
  display 1920x1008, FFX 3.1.4, GPU memory N MB), sharpness S, fp16 on|off` in force (the memory once a context of those sizes
  was made, else "GPU memory on the context's line"; fp16 is whether the device runs FSR's 16-bit
  shaders, `rd__fsr3_fp16`; the line is logged again when the sharpness changes) and `, upscaling fsr3 off (not available:
  REASON | the CRT filter draws its own box | Downsampling is on)` asked for but not in force, and is
  logged again when that changes. A dispatch not made says why: `upscaling: FSR 3.1 not run at frame
  N (no depth | no motion vectors | no native handles | ...; K times so far)`, the first 8 then every
  100th.
- **Tests.** `rd_present` (the FSR 3.1 cases: not supported and identical to Off; on: display-sized
  and not black; the context made again at a new size, the old one destroyed; every context destroyed
  at shutdown), `rd_replay_tool_fsr3`, `rd_replay_tool_fsr3_keep` (20 keep frames held after one
dispatch), `ffx_link_test` (the dispatch with the port's formats under
  the validation layer), `rhi_native` (the extensions)
  ([TESTING_PROGRAMS_RENDER.md](TESTING_PROGRAMS_RENDER.md)).

### The render and display scales

A temporal upscaler (FSR 3.1, [above](#fsr-31-upscaling); the developer's stand-in, `[dev]
upscale_test = true` or `rd_replay_tool --upscale-test [R]`, upscales bilinearly) draws the
scene below the picture's size and upscales it where the game's reduction reads it
([RENDER.md](RENDER.md#the-upscale-point)). While one is asked and the CRT filter is off,
`rd__apply_display` splits the scale in two (`port/render/rd_present.c` (`rd__apply_display`),
`port/render/rd_upscale.c` (`rd__upscale_render_scale`)):

- **The display scale `d`** is what the Resolution row gives today: a scale (`2x`: 2), a fixed
  size, or the "window" resolution's box (one texel a window pixel, the frame's exact width over
  the box across, the PS2's pixel shape kept down, the [Full pixel](#the-native-frame) window's crop as
  without an upscaler); then the GPU's size limit. DISPLAY, its held copy and the upscaler's
  output UPSCALED (the composite, with its held copy for keep frames) are made at it, the game's
  2D layer is drawn into the composite at it ([DISPLAY_LAYER.md](DISPLAY_LAYER.md)), and everything
  from the reduction on (the present, FSR 1.0, the effects depth's box) is as at that scale
  without an upscaler. The motion blur's read of DISPLAY takes PRE_DISPLAY under the display layer,
  the reduction drawn at the render scale.
- **The render scale `r`** is `d` over the upscaler's ratio (1.5 is FSR's Quality, 1 a
  native-resolution pass), not below 1 (the game's own size: `2x` at ratio 3 draws at 1x) nor
  below `d / 3`. The scene-class targets (SCENE, WORK2, AURA_WORK, the DATE snapshot, a
  frame-sized render-to-texture block, and the display layer's PRE_DISPLAY and PRE_HELD) are made
  at it; `g_rd.sceneSx/Sy` hold it. A fractional
  `r` is drawn as any fractional scale is.
- **Supersampling and MSAA** are off (`rd__aa_mode`: the upscaler is the anti-aliasing), and
  **Downsampling** with them.
- **Auto** keeps the display at the window's size and steps the render scale instead: the host
  sends the "window" resolution and Auto's step as `RdSettings.upscaleRenderCap`, a cap on `r`'s
  vertical scale (both axes together, never below `d / 3`), and the steps start from the window's
  scale over the ratio (`port/platform/pace_policy.h` (`pace_auto_window_scale`)): a 2400 x 1080
  window (2.41x) at ratio 1.5 draws the scene at 1.61x and its first step is 1x.
- **The allocation fallback** halves `r` as it halves the scale without an upscaler; the display
  stays. The Resolution row's "lowered" note (`rd_scene_scale_lowered`) names only that fallback.

The display line says both when they differ: `display: scene RxR (WxH) (render scale RxR),
display WxH (scale DxD; upscaler ratio K asked, E in force[, under Auto's cap])`. Off, `d` is `r`,
every expression of `rd__apply_display` is the one before and every picture the same bytes.
Tests: `rd_upscale` (the scales, the window, Auto's cap) and `pace_policy` (the step's window
scale).

## Interpolation between ticks

With `RdSettings.interpolate` on (any frame rate but Original) `rd_end_frame` only closes the frame
and the window calls `rd_present(alpha)`: the last closed frame is replayed with every keyed draw
blended from its match in the frame before, weight alpha on the newer one, so the picture runs one
tick behind the simulation and never feeds back into it (`port/render/rd_interp.c`, header comment).
What blends: the VU draws' blocks (the UV scroll, the common block's matrices, the model and light
matrices, the bones), a grid's vertices, particles' positions and sizes, screen prims' XY, Z and
colour, shadow volumes prism by prism, and the overlay text's anchors and colours; matrices blend as
a slerped rotation and a lerped stretch, and the camera is one rigid blend for the frame that every
VU draw is re-based on. A draw snaps (shows the newer frame's data) without a match, when its shape
changed or when it jumped (a screen prim of one tick only fades in or out; the same prim redrawn
under a new key is drawn whole, [WORK_BUFFERS.md](WORK_BUFFERS.md#screen-sprites-redrawn-under-a-new-key-between-ticks)); the whole frame snaps on a camera cut, a fade edge, a keep frame, a large
camera turn or move, an eye whose path crossed a wall or a floor of the stage
([RENDER.md](RENDER.md#camera-blending)), and after the targets were recreated. CLUT animation, the rand-driven draws,
the dissolve and film noise are held at the tick, and the feedback passes read the tick's first
present's copies (`FEED_HELD`, `DISPLAY_HELD`), so the motion blur runs once a tick at any present
rate (`port/render/rd_interp.c`, header comment). Under Motion blur: Smooth
(`[video] effect_motion_blur_mode = "smooth"`, `RdSettings.motionBlurSmooth`) the motion blur's
sprite instead reads an RGBA16F accumulator of the scenes of every present, `A = S + a' (A - S)`,
with `a' = FIX' / 128` and `FIX' = clamp(round(128 (FIX / 128)^(dt / tick)), FIX, 127)` for a present
dt after the one before (dt held to [tick / 64, tick]), so the trail moves on at every present and
keeps the PS2's share over a tick whatever the count or spacing of the presents; no
`DISPLAY_HELD` copy is made then. What it gives up against Original: the light the passes after
the sprite add (the aura, the brightness step, the reduction's tint, a fade) is not fed
back into the trail, and the old frame's vertical halving (DISPLAY's H / 2 lines) is gone; a
still picture is the same within a level. dt is the present clock's time since the present before
on the timer path; under the vsync lock, with no clock, dt is tick / k, k the presents the tick
before counted (the refresh period), 1 for the first tick; at one present a tick FIX' is FIX
([RENDER_POST.md](RENDER_POST.md#the-motion-blur-under-smooth)).

**The still re-present.** A between-tick present whose frame would draw the bytes of the tick's last
rendered present shows that picture again instead of replaying it (`port/render/rd_reshow.c`,
header comment). `rd__interp_frame` hashes the frame it builds with xxh3 before the feedback head
copies (`outHash`): every list's commands, the payload, the start state, the camera, the VU common
block, the ticks' cameras, the head scalars (number, scene size, aspect, exact width, fade, text
items) and the scratch meshes of the present with the mesh each was made from (a scratch mesh's id
is reused across presents). The meshes the draws name are versioned by frame number, so a frame's
ids name the same bytes at every present of the tick. The hash is taken only with the camera still
(`s_cam.still`) or no blended camera, and never under Motion blur: Smooth (its trail is a
per-present accumulator) or with a video up. `rd__present_blended` shows the picture again when the
hash equals the last rendered present's of the same frame, no other replay ran since
(`g_rd.replayCounter`) and what the frame does not carry is unchanged: the settings, DISPLAY's and
SCENE's textures and sizes, no texture waiting to upload (`texDirtyCount`), the device alive. The
replay is the empty keep frame's (no pass; the present chain draws DISPLAY again) with the frame's
exact width and camera and the deferred text laid out from the frame
(`rd__overlay_reshow_text`). A tick's first present is always rendered. FEED128 and DISPLAY are
where the rendered present left them, which is where the skipped one would have left them (it
starts from the held copies and draws the same frame). `[dev] still_represent = false`
(`ICO_RD_STILL_REPRESENT=0`) renders every present; the 10 s `interp:` line says
`still re-present ([dev] still_represent = true): N of M presents shown again without a replay;
rendered: ...` with the reasons, the window's uploaded-KB line ends `; N presents re-shown without a
replay`, `RdPerfRecord.reshown` marks the replay, and `rd_replay_tool --presents` ends each present's
line `shown again` or `rendered`.
While the game is paused a re-shown present leaves the paused scene's hold alone: its replay runs
no list, so the copy of SCENE at list 11 and its chain stay for the tick's next full present, which
is then drawn from the held scene (lists 11-12 over the copy) where its lists key repeats
([RENDER.md](RENDER.md#the-paused-scenes-hold)). The keep frames of a stage load are not that: their
lists 0-10 are already not replayed (a keep frame replays lists 11-12 over DISPLAY, its later
presents the present chain alone), so the hold has nothing of theirs to skip.

**The glow between ticks.** A tick's later presents paste the glow its first present drew instead
of drawing list 7's glow chain again (`port/render/rd_glow_hold.c`; [WORK_BUFFERS.md](WORK_BUFFERS.md#the-glow-between-ticks),
[DIVERGENCES.md](DIVERGENCES.md) VD-25): the first copies WORK3 into WORK3_HELD after the chain,
the later ones skip the chain's 17 passes (the mask, the reduction, the blur, the eye blur) and copy
WORK3_HELD back before the paste. On a still tick the picture is the same bytes; during a pan the
glow's halo is the tick's first present's, half a tick behind the scene. The edit is made after the
still re-present's hash: two presents of a tick whose frames hash alike paste the same glow, so the
re-present stays exact. Options > Effects > Glow between frames (Original or Smooth, `[video]
effect_glow_mode`, `RdSettings.glowSmooth`; greyed at Frame rate Original or with Glow off; the
Enhanced preset sets Smooth) draws the chain at every present as well, from the next present, with
`rd: glow between ticks: drawn at every present (Glow between frames: Smooth), from the next
present` or `held (the tick's first present's)`; an explicit `ICO_RD_GLOW_REDRAW` wins over the
row. `[dev] glow_redraw = true` (`ICO_RD_GLOW_REDRAW=1`) draws the chain at every
present; the 10 s `interp:` line says `glow between ticks: held: N later presents pasted the tick's
glow without its chain; ...` (or `redrawn ([dev] glow_redraw = true)`) with the presents that drew it
and why, the window's uploaded-KB line ends `; N between-tick pictures pasted the tick's glow without
its chain`, `RdPerfRecord.glowHeld` marks the replay, and `rd_replay_tool --presents` names it before
`rendered`: `glow drawn (the tick's first present)`, `glow held`, `glow redrawn (...)` or `no glow`.

**The alpha.** On the timer path the window takes alpha from a present clock: it advances by the
running mean of the intervals between presents and moves towards the measured time by an eighth of
the error a present; an error over half a tick, a pause of more than four steps or time going
backwards resets it; `alpha = (clock - tickAt) / tick` in [0, 0.999], `tickAt` the simulated time
the frame closed and `tick` the last two closes apart, held to one to four periods. The step is held
above a quarter of the nominal interval (the Frame rate's gap, a refresh under FIFO), without one
(Uncapped) a 64th of a tick; a present less than a quarter of the nominal after the one before is a
doubled present: it moves neither the mean nor the step, and it moves the clock by its own interval
with no pull towards the measured time, so the clock never goes back at one (a whole step put the
clock ahead of the measured time and the next doubled present reset it backwards, up to 0.28 of a
tick at one every 7th); a reset while presents go on takes the step from that interval when it is at
most four steps or four nominals (a tick without a nominal), whichever is more (a longer one is a
pause and keeps the step), so a rate slower than four nominals is learnt at one reset (a 120 Hz FIFO
at 25 presented fps: one reset, then none). A reset that took a doubled present's 0.5 ms as the step
would hold it there, every later present being over four steps apart and resetting without learning
one (issue 193: Motion blur: Smooth read 64 presents a tick). Within one frame pair (the same
`tickAt` and `tick`) the clock never goes back: a reset, or a pull with the clock more than seven
steps ahead of the measured time, that would put it below its last value keeps that value, so a
picture shows the same moment as the one before it or a later one, never an earlier one (two quick
presents after a steady cadence: the first pulls the clock ahead, the second's error is over half
a tick, and a reset to the measured time would show a moment up to a tenth of a tick earlier on the
owner's 120 Hz phone). Time going backwards still resets it. The clock stays within 7/16 of a tick
of the measured time (a pull keeps 7/8 of an error of at most half a tick, a reset puts it on the
measured time, a held clock's lead only shrinks), so over any span the content's speed is real
time's within 7/8 of a tick over the span; no present is moved, held back or added, and the rate
is the same. The holds are counted in the 10 s `window: evenness` line
([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#the-evenness-line)). When the window presents pictures as made (vsync off,
uncapped, the render thread on: `pace_rt_as_made`), the alpha handed over is instead the measured
hand-over less the drain's running mean (`port/render/rd_rebase.c`, `rd_thread.c`
(`presentRebase`), set by `rd_present_as_made` from `pace`): `rd_present_post` waits for the
picture before (the drain) after the alpha was taken, and the picture's GPU work, which decides
when it reaches the screen, starts at the hand-over. The value is the measured ask (the clock's value
less its lead over the time asked) plus (drain - the drain's mean, a sixteenth of the difference a
present), the shift held to a quarter of a tick each way and a drain over a tick taken as one; within
a frame it never goes below the frame's last handed-over value; the clamp to [0, 0.999] is the
clock's. Between two pictures the content then moves by the hand-overs' interval within (the
largest drain - the smallest) / 16, across a frame's switch too; the present clock's smoothed moment
is up to 7/16 of a tick off the real time there (on the owner's 120 Hz phone it reset at up to
a fifth of the presents, and a quarter of the presents clamped at 0, the content repeating the
picture before). The window asks a frame's presents only between its close (never before its
deadline `tickAt`) and the next closing step's deadline, so the measured ask is never below 0 and
only the drain's shift can reach a clamp. Every other mode (the vsync lock, FIFO, the Frame rate
caps, vsync on) keeps the clock's alpha.

With pictures as made a second rule is computed beside it at every picture and drawn only with
`ICO_RD_PACE_GPU=1` (the tests' switch; `RD_PACE_GPU_DEFAULT 0`: off by default, the hand-over
rule's value drawn to the bit, `rd_pace_gpu_test`'s off-by-default case): the moment the picture's
GPU work is predicted to end, less the mean latency (`port/render/rd_pace_gpu.c`,
`rd_pace_gpu_live.c`, `rd_pace_gpu.h`; the call in `presentRebase`). It is off because the owner's
phone felt the motion more sped up with it drawn, in the opening at 47-56 pictures a second and in
stage 3 at 68-72, although the evenness line's own measure (the content's step against the GPU's
ends) was better there. Two defects show in that run's lines: the tick's first picture moved before
the frame's close, so the alpha drawn clamped at 0 (17-42 an `interp:` line in the opening against
0-1 with the hand-over's moment; 82, down to -0.53 of a tick, in a scene of keep frames), which
shows the end of the pair before and makes the step after it long; and where most pictures carry no
measurement (keep frames) the predicted queue ran away (its mean wait 205-426 ms, shifts of +-14
ms), which the model now caps at one picture's GPU time (`RD_PACE_GPU_IN_FLIGHT`: with two frames in
flight a picture's work is submitted only once the picture two before it ended). A picture reaches the screen after its GPU work, and where the hand-overs
are pinned to the game's step grid (two pictures a tick: the first after the closing step, the
second after the half-tick deadline, the third held by the step rule) the GPU's queue spaces them
evenly while the hand-overs are 0.3 and 0.7 of a tick apart (the owner's 120 Hz phone in the cage
with the hand-over's moment: steps .35/.70/.28/.66, every step's deviation .164-.187, the hand-over to the GPU's end
24.5-33.5 ms against 4 ms elsewhere). The model takes only what the port measures for each picture
handed over, at its record's collection (`rd_perf.c` `rd__perf_collect_gpu`, through a
single-producer ring to the poster's thread; no wait, no clock read): G the median of the last 15
GPU spans (a pipeline-compile replay is an outlier it skips), D the median of the last 15 hand-over
to first submit times (the slot clock's `firstSubmitNs`), and each picture's end: stamped where the
slot wait blocked, otherwise its first submit or the picture before's end, whichever is later, plus
its span, under the wait's bound where there is one. At a hand-over h the picture's GPU start is
max(h + D, the end of the picture before) and its end that plus G; the queue's wait q = start - (h +
D) and the shift is q less q's running mean (a sixteenth of the difference a picture, as the
drain's), so the moment is the predicted end less the mean latency and over a block the mean moment
is the hand-overs' (the shifts sum to 16 times the mean's change). A picture measured later
re-anchors the chain and the pictures after it are predicted again. The bound: the shift is held to
the larger of the 90th share less the mean and the mean less the 10th share of the last 32 measured
hand-over to end times (the real latencies' own spread, so a mispredicted spike moves a moment no
further than they differ), and the step from the picture before's moment to 0.5-2 times the
hand-overs' gap (the evenness line's own range: never back, never the same moment); the clamp and
the frame's hold above still apply. Where it changes nothing: an empty queue (q 0 at every picture:
the shift is 0 to the bit), one picture a tick (no further picture among the last 16: 0), before its
windows hold 15 spans, 15 leads and 10 latencies (after a start or a restart: 0), and a restart when
the frame number goes back or on by more than 8 or the hand-overs are over a second apart (a stage
load, a pause, a stall), as the evenness line's chain restarts. Paced modes (`rd_present_as_made`
false) empty it. A backend with no slot clock or span (OpenGL, Direct3D 11, timestamps off) never
fills its windows and keeps the hand-over's moment; the attempt ledger's row `in-between pictures for
the GPU's predicted end` says which ([ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS_LEDGERS.md#the-attempt-ledger)),
the evenness line's last clause what it did. No picture is moved, delayed, dropped or added, the
step rule, the hold, the back-off and the present allowance are untouched, and game time stays on
the grid. In `rd_pace_gpu_test`'s simulations (10 s, 120 Hz, a frame every 33.37 ms) every step's
deviation goes from .210 to .040 ticks in the cage at two a tick (.149 to .068 on the brief's cage
pattern), .101 to .039 at two to three a tick, .119 to .048 at three, .170 to .066 GPU-bound at one
to two, and stays the same at one a tick and with an idle GPU; the GPU's end is not the glass (the
display latches at its next refresh), so up to a refresh of that remains.

A third rule, also computed at every picture as made and drawn on Android where the screen's rule
below does not place a picture (`RD_AS_MADE_TIMER_DEFAULT 1`, see "The defaults" below), is an own timer (`port/render/rd_as_made_timer.c`, `.h`;
`rd_pace_rules.c` puts the three side by side). The present clock above is a timer too, and it was
taken out of this mode because it failed there: it steps each present by the running mean of the
present intervals and pulls an eighth of the error, so when the step rule holds a further picture
the interval is a picture's slot longer than the mean, seven eighths of it stay as a lag, the lags
add up past half a tick and the clock resets forward (35 to 154 presents a 10 s block on the owner's
phone, up to 22 %), and a lagging clock at a tick's first picture is before the frame's close: a
clamp at 0 (10 to 94 a block). The evenness line still counts that clock's clamps and resets, which
is why its `alpha clamped` figures stay at 38-66 at 0 although the alpha drawn clamps far less. The
own timer keeps the timer's even steps without those causes: each picture's moment is the one
before plus I, the mean hand-over interval over the last two ticks (the hand-overs' pattern is
pinned to the step grid and repeats every tick, so a whole-tick window removes it), corrected toward
the hand-over rule's moment: an error beyond half an interval is taken as whole slots (a held
picture's slot, which the present clock lacked), the rest pulled a quarter of the way; an error over
half a tick (a stall, a resync) puts it on the hand-over rule's moment; each step is at least a
quarter of I (never back, never the same moment). A tick's first picture keeps a lead after the
close (the largest distance below the close of the last 16 first pictures without it) and the
timer is held inside its frame's tick rather than the alpha clamped. In `rd_as_made_timer_test`'s
simulations (10 s, 120 Hz, a mailbox display that shows each picture at the first refresh at or
after its GPU end) every step's deviation with the hand-over / the GPU end / the timer: the cage
.210 / .040 / .067, stages 3 and 5 .101 / .039 / .037, three a tick .119 / .048 / .035, the GPU-bound
opening .170 / .066 / .081, one a tick .017 / .017 / .015; clamps at 0 of the GPU-end rule 67 in
stages 3 and 5 and 80 in the opening (0 with the hand-over), the timer 0 (held in its tick 0-18 times
in 10 s); the timer within 9.5 ms of the hand-over rule's moment, so over any span its speed is real
time's within that over the span. On the modelled display the content's speed against the display's
gaps deviates .40 (hand-over), .26 (GPU end) and .26 (timer) in the cage: the model favours both
later rules, the owner's eye did not favour the GPU end, so the display model is not trusted until
the on-glass line has measured a phone. The desktop paths correspond: the vsync lock's grid is a
timer by construction (k / (n x perFrame)), FIFO and the caps the present clock, which works there
because every present is a refresh apart and none is held by the step rule.

Where the device offers `VK_GOOGLE_display_timing` (the Pixel 10 Pro Fold does), on Android with pictures as made only (elsewhere and in capped or vsync modes nothing is chained, the present as without the extension), the display's own
time of each shown picture is read back (`rhi_present_glass`, `port/rhi/vk/vk_glass.c`: an id and a
desired time of 0, "any time", chained to each present, so nothing is asked of the display; the
past times read after each present on the presenting thread with no wait) and the 10 s `window: on
the glass in 10 s:` line puts each rule's content against it: the content's step over the display's
gap, 1.00 real time, for the rule drawn and for each rule computed, beside the same steps against
the hand-overs and the GPU's ends ([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#the-on-glass-line)).
One run per rule drawn then says on the glass which is evenest. Measured on no phone yet.

A fourth rule, also computed at every picture as made and drawn by default on Android only (`RD_PACE_SCREEN_DEFAULT 1`, see "The defaults" below; `port/render/rd_pace_screen.c`, `rd_pace_screen_live.c`, `.h`), draws each picture for the time the screen will show it. The owner's phone's log with the display's times (120 Hz, Uncapped, mailbox) showed why the other three score alike there: the GPU's ends are even (each rule's content against them 1.00, deviation 0.04-0.07) and the display's latch rounds them to whole refreshes, so at about 70 pictures a second a third are shown for one refresh (8.35 ms) and the rest for two; an even content step is then 1.7 times real speed on the one and 0.86 on the other (deviation 0.38-0.40 on the glass for the hand-over and the own timer alike, 23-32 % of pictures above 1.5). The rule: (1) the picture's GPU end as the GPU queue's model predicts it at the hand-over (`rd_pace_gpu_pred_end`, the model above); (2) the display's grid from the shown pictures' own times (`actualPresentTime`): over the last 64, each time's whole refreshes counted gap by gap with the refresh the display reports, the period the least-squares slope of the times over them (the phone reports 8.35 ms; the fit measures the true one), a time more than an eighth of a refresh off it counted, and more than one in eight off it, or a period over 2 % from the reported one, refused as not one grid; (3) the latch's offset X, fitted, not assumed: a shown picture says its predicted end plus X fell within the refresh before the one it was shown at, and X is the middle of the range most of the last 64 agree with (it holds the compositor's latch lead, the prediction's mean error and any offset between rd's clock and the display's); the same fit over the exact GPU ends gives the latch lead itself, logged; (4) the prediction's spread w from the fit's misses (with the phase spread evenly over a refresh, a Gaussian error of deviation w misses in a share w sqrt(2/pi) / P, so w = sqrt(pi/2) P x the share missed, at most half a refresh); (5) the expected time on the glass: each refresh at its probability under that spread (the refresh itself where every picture fitted). Mailbox's rule needs nothing more: a picture finished before the latch is shown there, and one replaced by the next before it gets the next one's refresh, the same time, so it takes no content time. The content drawn is that time less a lag L: L starts where the moment drawn otherwise is (no jump when the rule takes over after a start, a restart or a fall-back) and moves at most 0.25 ms a picture toward the middle of the range that keeps every one of the last 64 pictures inside its frame pair's tick (alpha 0 to 0.999: never before the frame's close, the failure of the GPU-end rule's first pictures of a tick, never past the newest frame the game has made); where no L keeps them all (a frame pair's pictures shown further apart than a tick: the hand-overs' spread in the tick and the latency to the glass together), toward the top of that range, so the pictures held are held at the newest frame rather than before the close. The moment never goes back (held at the one before) and is held at the tick's edges where it would leave them; each hold is counted. Where it cannot predict it draws the moment drawn otherwise (the hand-over rule, or the own timer where that is on) to the bit and counts why: no display time back (desktop, OpenGL, Direct3D, no `VK_GOOGLE_display_timing`), no predicted GPU end (the queue model not ready, no slot clock), under 32 shown pictures since the start, the newest shown picture's predicted end over 250 ms behind the hand-over (stale times), the times off one grid (a changing refresh rate) or a latch that fits under half of them; the attempt ledger's row `in-between pictures for the screen's refresh` says which applies ([ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS_LEDGERS.md#the-attempt-ledger)). Threads: the shown pictures' samples come from the thread that collects the records (the join of `rd_glass.c`: the render thread, or the poster's own for a present made in place, never both at once because the poster waits for the render thread's picture before it replays one itself) over a single-producer ring; the poster's thread (`window_present_pace`, which runs both `rd_present_post` and `rd_present_as_made`) takes them before it places a picture and owns the model; the 10 s sums are atomics. In `rd_pace_screen_test`'s simulations of the rule without the refinements of the next paragraph (10 s; the window, the render thread and the GPU queue as in the other rules' tests; a display grid of 1000/120 ms reported as 8.35, a latch lead of 2.5 ms with a jitter of 0.3, mailbox, each time back three refreshes after it was shown) the content's speed on the glass, deviation, for the hand-over / the own timer / the screen: play at one and two refreshes with the prediction's error of the log's better blocks (1.0 ms rms) .445 / .377 / .317 (above 1.5: 19.9 / 26.2 / 12.0 %; below 0.75: 15.7 / 2.2 / 9.4 %; the refresh predicted for 88.6 % of the pictures), the same at the log's worst blocks' error (2.15 ms) .477 / .397 / .423, the opening at two and three refreshes .344 / .234 / .182, a scene with kept frames .440 / .453 / .393, one a tick .035 / .034 / .030, and with an exact prediction .447 / .398 / .190 (the latch's jitter's misses and the holds at the tick's edges remain). So on the model it lowers the share of pictures shown sped up, but cannot reach an even 0.15 in play: the latch's rounding of a prediction about a ms off misses one picture in nine, and each miss is a step of a whole refresh. Only an even cadence on the glass (every picture held the same number of refreshes, which needs the present's timing or the frame rate changed) would; it is built and off by default (the even cadence below). The on-glass line has its measures and its score, the refresh predicted against the one shown, so one log says whether a miss is the model's or the display's ([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#the-on-glass-line)).

The owner's phone's log with the rule computed (not drawn) gave, in play, a deviation on the glass of .27-.35 against the own timer's .36-.41 in the same blocks, the refresh predicted for 74-92 % of the pictures. The blocks where the hits fell to 49-72 % with 43-105 pictures a refresh or more off were the three with most kept frames (the second opening scene, 203 of 624 pictures; the deja vu scene, 784 of 1004; the sacrifice scene, 418 of 858): a kept frame's present (a fade, a load, a menu drawn over the picture before; `rd_present`'s keep path draws no alpha and sends no measurement back) was stepped through the GPU queue's model at a scene picture's GPU time and never re-anchored, so its predicted end was one or two refreshes late and chained into the next picture's, and its shown time went into the latch's fit, which went to -21.6 and -32.3 ms with 37-41 of 64 agreeing while the exact GPU end's latch stayed at +4.6 and +8.5. A kept frame's present is now left out of the queue model (`rd_thread.c` `presentRebase`), of the screen's samples and score and of every rule's measure on the glass (its alpha is not drawn), counted as `a kept frame (a fade or a load, its GPU work not modelled)`. Two refinements of the fit go with it: hysteresis (the latch stays where it was unless another range agrees with 4 more of the 64) and, where 16 or more of the window's shown pictures have an exact GPU end, the expected time on the glass from their measured errors (the mean of the refreshes the picture would be shown at with each error, its predicted refresh their most frequent) instead of a symmetric spread: the cage's misses were one late against one early 1.3-2.0 to 1. A re-fit after a change of regime was tried and dropped: in no simulated regime did it trigger. In `rd_pace_screen_test` with the log's regimes (each step on in turn): the kept frames' scenes from .434 / .413 / .383 to .373 / .363 / .304, the hits from 57-65 % to 88-90 % and no picture further than one refresh off (from 145-260); play .304 to .273, the cage .338 to .319, about one picture a refresh .277 to .245; over twelve seeds the measured errors take a further .01-.02 off in play and the cage. The fall-backs and the holds are as above. The `present margin` figure on the line read the driver's unsigned `presentMargin` unsigned and summed it (the phone, asked no desired time, gave values that wrap below 0: the line printed -7373559260669.68 ms): it is read signed, averaged only within a second either way, and the rest counted as `present margin over a second either way N (... not a margin, no desired time was asked)`.

**The even cadence** (off by default: `RD_PACE_EVEN_DEFAULT 0`, `ICO_RD_PACE_EVEN=1` for the tests; `port/render/rd_pace_even.c`, `rd_pace_even_live.c`, `.h`). It shows every picture for the same whole number of refreshes N, so it lowers the pictures a second of Uncapped to the refresh rate over N (on a 120 Hz screen 60 a second where a picture takes about 8.1-16.7 ms, 40 at 16.7-25). N is the fewest refreshes the picture time (the larger of the GPU queue model's median span and its median hand-over to first submit) fits with 0.25 ms to spare, up at once or when 8 of the last 32 aims were late, down after 2 s. The window's pacer (`window_present.c` `window_present_pace`) asks `rd_present_even_hold` before each hand-over and waits until the picture's predicted GPU end sits a refresh before the latch of its refresh (the screen's grid and latch), the present carrying that refresh less half a refresh as its `desiredPresentTime` (`rhi_present_desire`, `port/rhi/vk/vk_glass.c`); a hand-over the step rule would hold is moved before that hold where N goes round the game's tick (`even_rule_ms`); the content is the screen's rule placed for that refresh. It turns itself off for the run where 4 of the last 32 aimed pictures were never shown or the presents with a desired time spend 3 ms more on their acquire and present call. In `rd_pace_screen_test` it takes play from .273 at 70.6 shown a second to .000 at 59.9 and the opening from .179 at 46.3 to .019 at 40.0. **Why it is off:** three runs on the owner's phone did not land the pictures on their refresh. The first aimed none: each hold's sleep overshot, the plan's target receded a refresh at every ask, and the fit starved (now committed at the first ask). The second, held at four refreshes, made the GPU idle 8-10 ms before each picture and take 23.7-25.4 ms for pictures of 16.7-19.2 ms as made (its clocks down), so the end's prediction was 6-32 ms off and 160-181 of 247-266 aimed pictures a block were shown on another refresh (hence the desired present time and the whole refresh of margin). The third, with the desired time, still showed 109-192 of 264-345 aimed pictures a block at four refreshes on another refresh, most of them earlier than asked. Off, nothing of it runs: the hold returns 0, no picture is aimed or given a desired time, its self-check takes no presents, the `on the glass` line has no clause for it, and its start line and attempt ledger row say `off by default (three phone rcs did not land pictures on their refresh)` ([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#the-on-glass-line), [DIVERGENCES.md](DIVERGENCES.md) TM-4).

**The defaults.** With pictures as made (vsync off, Frame rate Uncapped, the render thread on) on Android the moment drawn is the screen's rule where it can place the picture (`rd_pace_screen_decide`); where it cannot (no display times, too few shown pictures, stale times, off one grid, a kept frame) the own timer (`rd_as_made_timer_decide`: the owner's phone measured it steadier than the hand-over rule). Both were measured on Android phones only, so on every other build (a desktop, a Mac, an iPhone) neither is drawn: the hand-over rule is, and the screen's rule is computed and reported on the `on the glass` line as a what-if wherever the driver gives the display's times back (`VK_GOOGLE_display_timing` is read wherever it is offered). The owner's phone's run with these defaults (and the VU record by compute and the no-volume break on its PowerVR) was the fastest measured there (the opening 14.2-17.3 ms a picture against 18.3-22.3, stage 3 11.6-11.9 against 14.1) with 74-90 % of the pictures on their predicted refresh and a deviation on the glass of .27-.39. Off Android every picture as made is the hand-over rule's to the bit, with or without the display's times (`rd_pace_gpu_test`'s two off-Android cases: 600 of 600 each, the second with the times faked on and the screen's rule placing 566 pictures it does not draw). The GPU-end rule stays off (above). Each rule's start line and attempt ledger row say what is drawn and why ([ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS_LEDGERS.md#the-attempt-ledger)).

The clock itself (its step, resets and holds, Motion blur:
Smooth's interval and presents a tick, FSR's step) and every pacing input (the step rule's asks,
holds and estimates) are untouched: this changes only the alpha the render thread draws at, its
value in the `interp:` alpha line and in the present's record. Not under `ICO_RD_S2_LEGACY=1`, and
not for a present made in place without the render thread (no drain)
(`port/render/rd.h` (`RdPresentClock`); `port/render/rd_present_clock.c` (`rd_present_clock_alpha`);
`port/platform/window_present.c` (`pace`)). `ICO_RD_S2_LEGACY=1` takes the raw measured time instead
and turns off the finer blending (`port/render/rd_internal.h` (`rd__s2_legacy`)). Under the lock the
alpha is the grid's exact `k / (n * perFrame)` (`pace_lock_alpha`).

`tickAt` is the deadline the closing step was due, while the clock is a smoothed estimate, so a
present right after a tick closes can find the clock below it: its value is negative and the alpha
is clamped to exactly 0. Such a present is one between the ticks like any other, drawn through the
tick before's camera with every part of the world, matched or the tick's alone, placed by it
([RENDER.md](RENDER.md#camera-blending)). The 10 s summary counts every present's alpha
(`port/render/rd_interp.c` (`rd__alpha_bin`, `presentLog`)):

```
interp: alpha of the N presents: Z at 0 (C clamped from below, lowest -0.0123; E exactly 0), by tenths a b c d e f g h i j, T at 0.999, O at 1
```

C counts the presents whose clock value was below 0 (the lowest of them after it), E the other
zeros: a clock value of exactly 0, and every 0 of a present the clock did not time (the vsync
lock's alphas are never 0). The tenths count every 0 < alpha < 1 but exactly 0.999 by its first
decimal (a lock alpha such as 0.9995 among them, in the last tenth), T an alpha of exactly 0.999, the
clock's top, and O an alpha of 1, the lock's last slot (`port/render/rd_interp.c`
(`rd__alpha_bin`)); Z + the tenths + T + O = N, the presents of the block. With
`ICO_RD_S2_LEGACY=1` the bin of a 0 follows the clock's value, not the measured time that replaced
it (`rd__present_clock_raw`).

## The CRT filter

`rd_crt.c` is a present-time pass in place of the line doubling and the box blit, and the last pass
of the present but for the top layer. It reads SCENE and DISPLAY and never writes them, so dumps are
the same with it on (`port/render/rd_crt.c`, header comment). It works on the source grid: the PS2
picture's pixels, 512 across at 4:3 and DISPLAY's field lines; on a wider frame the columns the
present shows (the exact width in whole GS pixels, with Full pixel on and off; off, the last pass's
scissor masks the game's border at the grid's scale),
so a phosphor triad covers one of the picture's pixels at every aspect, in a box of the grid's shape
(`rd__crt_crop`, `rd__crt_box`). With the filter on the scene renders at 1x and no
text is deferred. The passes: the overlay drawn into a line-doubled layer and reduced back to the
grid (the UI is part of the picture the tube shows); `crt_bloom_ps` (linear light, a 9-tap
horizontal Gaussian into half the grid's size, RGBA16F); `crt_blur_ps` (the vertical Gaussian);
`crt_ps`, per output pixel: curvature, the source pixel and line the warped position falls in, the
phosphor its column lands on, the beam of its line, halation and bloom mixed in, vignette, rounded
corners, a soft shoulder and gamma (`port/render/rd_crt.c`, header comment; `port/shaders/crt.hlsl`,
header comment).

The modes (`s_modes`): scanlines (the beam alone, no mask), consumer (slot mask, glow, a curved
face), trinitron (aperture grille, flat vertically), pvm (a grille with darker gaps, sharp, flat),
shadow (a dot-triad mask, gently curved). `crt_strength` 0 draws nothing; the config-only overrides
replace the mode's scanline, mask, halation, bloom and curvature values (`rd__crt_resolve`). The
mask fades in with the box: none at 720 output lines or fewer, full at 1080 or more
(`rd__crt_mask_fade`). `crt.hlsl` binds `CrtCB` at b1 space1 (DrawCB's slot and size, `IcoCrtCB`),
the source at t1, the blurred target at t2 and a bilinear clamped sampler at s1, all in space2; it
does not include `common.hlsli` (`port/shaders/crt.hlsl`, header comment).

The colour adjustment ([Presentation](#presentation)) acts on the finished picture before the CRT
filter, so the filter's scanlines, mask, glow and gamma work on the adjusted colours: `crt.hlsl`'s
`toneOf` adjusts every source read (`linearAt` in `crt_bloom_ps`, `linearLoad` in `crt_ps`) before
the gamma decode, the factors in `IcoCrtCB.pad[0..3]` (`c_toneAdj`) and `pad[4]` 1 with it on
(`c_toneOn`; `port/render/rd_crt.c` (`compose`)). A uniform branch, not a pipeline of its own: with
every row at 50 it is not taken and each mode's present is the recorded one (`rd_crt_test`
`checkTone`). This order is the port's own; PCSX2 applies its shade boost to the merged frame before
its TV shader, by our reading of its source (not checked against PCSX2 on a device).

## Hotkeys for pictures

F12 (the frame shown), Shift+F12 (the aspect sweep in photo mode, below) and F11 (the stats lines
every second for 30 s) are [PLATFORM.md](PLATFORM.md#hotkeys-and-dump-zips)'s; `hotkeys_test` checks
them (`port/platform/hotkeys.h`, header comment; `port/platform/window_pictures.c` (`frame_dump`);
`port/platform/window_host.c` (`sweep_start`, `stats_fast_toggle`)).

F12's `-present.png` is taken by the first present after F12 arms the capture, and the line saying
it was written comes from a later pump, after which more presents may have run. So `present_once`
notes `rd_last_present_info` of the first present that succeeds after the arming
(`RdPresentInfo.alpha`, the alpha it was drawn at) and the line names that present:

```
window: F12: wrote <dumps>/frame-<time>-present.png (the present of frame F at alpha A, keep 0: rd_replay_tool --interp A rebuilds it from the zip)
```

`rd_replay_tool frame.zip out.png --interp A frame.zip` then draws the same picture from the zip's
two ticks ([RENDER.md](RENDER.md#dumps-and-the-replay-tool)). When a tick closed between F12 and
that present, the line says `a later frame than the zip's N` instead and the zip cannot rebuild it.
The rebuild is named only when the zip holds the tick before (its `-prev.rddump`): without it the
line says `keep 0; the zip has no tick before to rebuild it from`. A keep frame's present
(`RdPresentInfo.keep`) shows DISPLAY again, not an interpolated frame: `keep 1: the picture shown
again`;
with interpolation off the present is `rd_end_frame`'s, alpha 1 (`port/platform/window_pictures.c`
(`frame_dump`, `photo_pump`); `port/platform/window_present.c` (`present_once`);
`port/render/rd_interp.c` (`rd_present`); `port/render/rd_present_info.c`
(`rd_last_present_info`, `rd__note_frame_present`)). The alpha says which kind of present it was: 1 the tick's own picture,
below 1 one drawn between the tick before and the tick.

With the tick before in the zip, F12 also arms the same present's own frame
(`rd_dump_blended_arm`; the F12 line ends `; the next present's frame if between the ticks`). When
that present is drawn between the ticks the renderer writes it, and the pump moves it into the zip
(`ico_zip_move_file`) and says which present it was:

```
window: F12: the present of frame F at alpha A was drawn between the ticks: the zip holds the blended present's frame (rd_replay_tool replays it as drawn), <dumps>/frame-<time>-v<vsync>-blended.rddump
window: F12: the present of frame F at alpha 1 was the tick's own picture (the zip's frame)
window: F12: no present between the ticks followed (frame F): the zip holds the frame and the tick before, no blended present's frame
```

The first replays without `--interp`, as the device drew it, beside the zip's two ticks
([TESTING.md](TESTING.md#f12-dumps-and-the-replay-tool)); a zip it could not be added to keeps the loose
file (`; the .rddump is kept`). The third follows an arm that no present took: a present that drew
nothing (a movie, interpolation off), Frame rate set to Original before the next present, or two
frames closed without a present, after `rd: dump: no blended present followed F12 at frame F
(<why>); nothing written` (`port/render/rd_interp.c` (`blendedDumpExpire`)), so a later scene's
present never lands in an old zip. A second F12 collects the first one's result before it arms
again (`port/platform/window_blended.c` (`window_blended_arm`)), so the first zip still gets its
frame.

The sweep forces the native frame's aspect (`ico_video_frame_force_aspect`); the next flip latches
the new width and remakes the scene-sized targets, and the paused photo camera rebuilds the game's
matrices at that width each tick; after `SWEEP_SETTLE` (4) closed frames the F12 path takes the
frame. The presentation's aspect stays the live one; the forcing is cleared after the last aspect,
on leaving photo mode or on a timeout (`port/platform/window_host.c`, the sweep's comment;
`port/game/video_options.h` (`ico_video_frame_force_aspect`)). `tools/native_frame_check.py` reads
the sweep's zip.

## The perf CSV

With `[dev] perf_log = true` the window writes one line per replay to `ico-pc-perf.csv` in the logs
folder (`logs/` beside the executable, in the [user folder](ARCHITECTURE.md#terms) on macOS; none on
iOS) and logs its path (`port/platform/host_config.c` (`ico_host_logs_dir`)). The columns are the
`RdPerfRecord`: the replay and frame numbers, interpolated, keep, presented, the total and each CPU
phase in ms, the backend's fence wait, the creation, bind, draw, barrier, copy and upload counts,
the upload bytes, `gpu_valid`, the GPU total, uploads, each list `gpu_list<N>_ms`, the present, the
replay's start, alpha, `first_of_tick`, each picture effect `gpu_<effect>_ms`,
`gpu_effects_partial`, the VU vertex pre-pass's `gpu_prepass_ms`, `vu_pre_vertices`,
`vu_pre_draws` and `vu_pre_fallbacks` ([RENDER.md](PIPELINES.md#the-vertex-and-triangle-pre-passes)), the walk's
CPU time by list `walk_list<N>_ms`, the upload bytes by what they carry `upload_texture_bytes`,
`upload_uniform_bytes`, `upload_interp_bytes` (of the mesh bytes) and `upload_stream_bytes`, and
the per-pass timing's `passes` (the pieces begun, the display wait not among them), `pass_timed`
and `pass_count` ([RENDER.md](RENDER_PERF.md#the-per-pass-timing)), then `gpu_display_wait_ms` (the
scene list's end to the present's own list's start, `RdPerfRecord.gpuDisplayWaitMs`) and `submits`
(the queue submits counted with the record: 2 a presenting picture, its scene's list and the
present's, [RENDER.md](RENDER_PERF.md#the-presents-own-list))
(`port/platform/window_host.c` (`perf_csv_open`, `perf_csv_line`)). The file
is flushed after each drain, every vsync (`perf_drain`).

With `[dev] perf_passes = true` (`ICO_RD_PERF_PASSES=1`) every replay is timed pass by pass and the
window writes `ico-pc-passes.csv` beside it, logging `window: perf_passes: one line per pass of
every replay in <path>`: one line per piece of GPU work, `replay,frame,pass,kind,list,effect,
target,width,height,draws,pipeline_binds,gpu_us,cpu_us` (the kind in words: `uploads`, `VU
pre-pass`, `render pass`, `copy`, `snapshot`, `DATE snapshot`, `fog depth read`, `exact blend`,
`MSAA resolve`, `stencil clear`, `present`, `display wait`; the list -1 outside the lists; the effect `none` or
its name; the target `SCENE`, `WORK0`, ..., `block`, `temporary`, `window`, `record` or `none`;
`gpu_us` -1 when a stamp is missing), the replay and frame numbers those of the perf CSV's line
(`port/platform/window_host.c` (`perf_pass_csv_open`, `perf_passes_add`); `port/render/rd_perf.c`
(`rd_perf_pass_csv_header`, `rd_perf_pass_csv_line`)). Timing every pass adds a timestamp between
every two passes, which on a tile-based GPU can stop one pass's geometry overlapping the last
one's pixels: for a measurement, not for play.

## Tests

| test | checks |
| --- | --- |
| `port/platform/test/pace_loop_test.c` | the vsync lock's loop under a fake clock and swapchain (mailbox, FIFO, a FIFO queue, a vblank clock): grid, alphas, phase, drift (`testFifoDrift`), the ratchet (`testFifoRatchet`), D3D12's full queue (`testQueueBlocking`), the skip guard (`testSkipGuard`), the late-present skip under the lock (`testLateSkipLock`), the present allowance with the fence (`test120Budget`), clocks left, off the screen, long steps, pauses; FIFO latest ready (`testLatestReady`), the timer path's FIFO hold (`testFifoHold`), the audio's starting ratio (`testNominalRatio`), the log's trace (`testTrace`); the render thread's further presents: the step-deadline rule's rates and vsync off's pictures as made (`testStepRule`); the back-off's outlier misses and its end on evidence, by rates against the back-off before (`testBackoffEvidence`); the lock with Direct3D 11's wait for room in the present queue on the render thread, made after the picture before's present (`testRoomOffGame`) |
| `port/platform/test/pace_policy_test.c` | the slow-present rule, Auto resolution's steps, the present gap, cap versus refresh, the limiter grid, the lock's n and alphas, the grid's period check, the lock's pause, the vblank laws, the first-present pause, the display's intervals, the late-present skip and its loop under a fake clock, the present allowance's rule (`testBudgetRule`), the timer path's unbound start (`testBudgetUnbound`), the reporters' sequences (`testBudgetHitch130`, `testBudgetSustained`, `testBudgetGlWait126`), the window's allowance and clock words (`testBudgetLines`), the timer path with a GPU queue (`testBudgetTimerLoop`) and paced by the GPU (`testBudgetPaced`, `testBudgetPacedLoop`), vsync off under the FIFO fallback at 120 Hz (`testBudgetFifo120`), the step-deadline rule's arithmetic, its back-off, the reads' prediction and the as-made line (`testStepRule`) |
| `port/platform/test/present_fallback_test.c` | the FIFO fallback's decision over the stock driver's blocks (the third within 30 s switches, never a second time), blocks too far apart or too short, Turnip's driver text, `[dev] present_fallback=off`, the window's gate (`ico_present_fallback_gate`: Qualcomm's own yes, Mali, PowerVR, NVIDIA and AMD other, Mesa and Turnip, vsync on, not mailbox, not Vulkan and fifo no, off kept), FIFO from the start on Qualcomm's own driver (auto on Android yes; off, fifo, vsync on, Mesa or Turnip text, other vendors, any other platform no), the lines word for word |
| `port/platform/test/perf_block_test.c` | a block's sums and maxima, the replays over the threshold, the longest-phase text, a reset |
| `port/platform/test/window_video_test.c` | the window mode requests and their readback on SDL's offscreen driver (77 without one): fullscreen at the desktop's size, Borderless, Windowed back at 960 x 720; Fullscreen through `ico_window_video_mode` holds the desktop's mode (its size and refresh rate) or, where the driver takes none, no mode, and `ico_window_video_desktop_mode` returns which. Whether the display goes exclusive and the swapchain's `VK_EXT_full_screen_exclusive` request are the window system's and a Windows driver's: no test here sees them (lavapipe has no such extension) |
| `port/platform/test/video_start_test.c` | SDL's video start on its dummy driver, one process a case: a driver asked for by name that the library does not hold (by `SDL_VIDEODRIVER`, `SDL_VIDEO_DRIVER` and the hint; SDL's own init is shown to fail there first) opens the display on the second try with the request gone from the environment and the hint; a name that starts is taken as asked and left alone; both tries failing gives the box's sentence and no video; the build's order is gone through in its order, is not left behind as a request, yields to a name asked for and has its own second try; a window is made after a second try and two starts need two ends; the sentence word for word |
| `port/platform/test/hotkeys_test.c` | F11, F12, the stats period, F12's file names |
| `port/render/test/rd_present_test.c` | the display options from a config (an old file's `window_size` ignored and kept as written), the wide camera at 16:9, `rd__apply_display`'s scales, `rd__present_box`, and presented pictures on a Vulkan device |
| `port/render/test/rd_interp_test.c` | blending two synthetic frames: the ends, half way, the snaps, ordinals, grids, meshes, particles, shadows, the present clock |
| `port/render/test/rd_crt_test.c` | the CRT keys, the modes' table and overrides, and each mode's hash at two sizes on a Vulkan device |
| `port/render/test/rd_boot_present_test.c` | a saved start-up through the presenter, present by present, with DISPLAY's probe points |
| `port/rhi/test/rhi_vk_present_mode_test.c` | `vkr_choose_present_mode` (mailbox, FIFO latest ready, FIFO, immediate, and FIFO under the FIFO fallback over every set), `vkr_present_wait_wanted` and `vkr_prerotate_turns` (the turned swapchain's choice: 90, 180, 270; identity, a mirrored turn, a turn not offered, `[dev] prerotate = false` and images past the surface's largest keep identity) |
| `port/render/test/rd_replay_tool_prerotate.cmake` | the turned present's twin (`ICO_VK_FAKE_TRANSFORM=90`, `180`, `270`) read back turned back is the identity present byte for byte: rd_pixel's dump plain, wide (1280x720), with the overlay test pattern and under the CRT filter, and the fixtures of `port/render/test/fixtures/lists/prerotate.txt` at 640x480 and 2400x1080; each turned run must name its twin |

The ctest names are the file names without `_test`: `pace_loop`, `pace_policy`, `perf_block`,
`window_video`, `hotkeys`, and `video_start_<case>` for the ten cases of `video_start_test.c`
(`port/platform/CMakeLists.txt`), `rd_present`, `rd_interp`, `rd_crt`,
`rd_boot_present`, `rd_replay_tool_prerotate` (`port/render/CMakeLists.txt`), `rhi_vk_present_mode`
(`port/rhi/CMakeLists.txt`).
A pacing change runs ([BUILDING.md](../BUILDING.md#building-a-few-targets)):

```sh
tools/dev_build.sh . pace_policy_test pace_loop_test perf_block_test \
    -- -R '^(pace_policy|pace_loop|perf_block)$'
```

`display_clock_win.c` and the D3D12 waitable chain have no test of their own: `pace_loop_test`
drives the lock with a fake vblank clock and a fake FIFO queue, and on hardware the 10 s `lock held`
and `window: display:` lines are the check.
