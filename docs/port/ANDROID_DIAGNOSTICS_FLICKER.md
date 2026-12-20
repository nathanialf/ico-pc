# The lone pictures and the flicker hunt (release candidates)

Part of [ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md) (its own file: that one is at the
repository's file size cap). This file holds the flicker watch itself (the tiles read on the GPU,
the jump's rule, the keep), the lone picture's rule, the bench's screen while it runs, and the
hunt for a flicker a person saw.

The watch runs on Vulkan, OpenGL and OpenGL ES: its tiles are read back at the frame slot's
recycle, after the slot's fence, where the copy is done and the map waits for nothing (on the
OpenGL backends a pixel buffer, as the paused scene's readback, `rd_hold.c`). The live check's
picture that an event arms stays Vulkan's (`rd_live_pic.c`), so on the OpenGL backends an event is
logged and counted with no picture kept.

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
  tile-based GPU can book one's work to the other). Its first form cost more
  ([ANDROID_DIAGNOSTICS_FLICKER.md](ANDROID_DIAGNOSTICS_FLICKER.md#the-watchs-first-form)). On the render
  thread the rule (measured and logged a picture) and the 2.2 KB read. On Vulkan, OpenGL and
  OpenGL ES; an event's picture is kept on Vulkan alone.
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
  line's counts; without it no jump (both `ICO_RD_REDUCE_WINDOW=0`: none from SCENE); the
  fault at the default (the reduction into the window) and with `ICO_RD_PRESENT_SCENE=1`: over
  half from SCENE, caught alike; all at 35 x 16 tiles and 2240 bytes a picture, the pass one render pass and one draw a
  picture storing 2240 bytes, loading none and reading 35840 texels.

The lone pictures and the flicker hunt: [ANDROID_DIAGNOSTICS_FLICKER.md](ANDROID_DIAGNOSTICS_FLICKER.md).

## The bench and the screen

Every replay of the bench ([ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#the-bench-in-a-release-candidate))
is presented as play presents one, and a priced candidate changes the picture by design (a
knock-out leaves the fog, the softening or the aura out), so the screen would flicker between the
rows. Under its line the screen holds one picture a frame instead: the output covered (opaque
black) and the frame's baseline picture (DISPLAY read after the frame's first untimed replay of the
baseline, before any candidate's) drawn over the presentation box, the same draw at every replay
whatever the row (`window_bench.c` `heldDraw`, `rd_bench_run.c` `heldOut`). The rows' pictures are
drawn and timed as before, and the picture check reads DISPLAY, not the output. The log says it
once: `window: bench: the screen holds each frame's baseline picture (WxH) while the bench runs,
over an opaque cover: no row's picture is shown`.

The run switch `ICO_RD_BENCH_OFF=1` (no config key; `bench_plan.c` `ico_bench_off_word`) keeps the
bench from keeping frames by its picks and from starting by itself at the title or a pause, and has
the flicker watch look at the title's pictures as at play's, for runs that watch the presented
pictures ([the flicker hunt](#the-flicker-hunt)): `window: bench: ICO_RD_BENCH_OFF=1: no frame kept
by the bench's picks and no run by itself (at the title or a pause) this run; the flicker watch
looks at the title's pictures as at play's`. The remote's `bench-run` still runs what it is given.

## The lone pictures

The jump's rule looks only at still tiles; in play the camera and the player move, so a picture
drawn wrong once while everything moves would pass it by. Every picture watched is also judged
apart, two pictures after it arrives, over five pictures: itself, the two before and the two after
(`flick_watch.h`, the lone picture's rule; `rd_live_flick.c` `loneLook`). In a tile, each step
between two pictures is the sum of its three channels' sizes; the picture differs from both
neighbours where both steps into and out of it are 8 or more and the neighbours differ by at most
a quarter of the smaller. Three pictures are not enough: with the camera turning more than about a
tile a picture, each tile shows a new part of the scene each picture, and in a few dozen of the
544 tiles a picture's mean falls between two neighbours that agree by chance (a release
candidate's picture panned steadily gives 5 to 48 such tiles a picture from 1.2 to 9 tiles a
picture; a phone run with the right stick turning flagged every picture in play that way). So a
tile counts only with a fourth and fifth picture agreeing too, which chance under motion does not
give:

- **Shown once**: the two pictures before agree, and the two after, each within a quarter of the
  smaller step; and the picture is quiet, 80 % of its tiles or more moving at most 4 levels in
  every channel between those four pictures. In a picture in motion a thin thing crossing a tile
  in one picture is lone in that tile, so no single picture is judged there; such pictures are
  counted as in motion.
- **Two in turn**: the picture after next agrees with this one as the two neighbours agree with
  each other (A B A B), judged in a still or a moving picture.

A picture is lone where 6 tiles or more count one way (two in turn first where both do). Its shape,
by the lone tiles' centres in the unit square (the tiles are square): filling one triangle of a
diagonal (the tiles more than a tile from the top-left to bottom-right diagonal, or from the
other, covered 60 % or more on one side and 10 % or less on the other: one of a draw's two
triangles drawn wrong); along a diagonal (80 % of the lone tiles within one and a half tiles of
it, spanning half the width or more: a shard along a seam); or elsewhere. The first 12 a watch are
a line each, `window: flicker watch: lone picture 1: frame 812 (replay 2000, stage 3), 40 tiles
0,0-35,16 of 35x16, steps of 30 levels each way (the channels summed), along the top-left to
bottom-right diagonal, shown once` (or `two pictures shown in turn`), and every 10 s `window:
flicker watch: lone pictures in 10.0 s: L of P pictures looked at (A along the top-left to
bottom-right diagonal, B along the top-right to bottom-left diagonal, C filling one triangle of the
top-left to bottom-right diagonal, D filling one triangle of the top-right to bottom-left diagonal,
E elsewhere; the largest N tiles); T of them two pictures shown in turn, O shown once; M of the
pictures looked at in motion (a picture shown once not judged there)` (the largest since the watch
began). No GPU work of its own. `flick_watch_test` holds the rule (each shape, a slow brightening,
a fade, a lasting change, a few tiles, the threshold's edge, neighbours that disagree, five
pictures needed; a textured scene panned at half a tile to nine tiles a picture never lone; a
whole picture 30 % darker every other picture lone as two in turn, still and panned a tile a
picture); `rd_flick_lone` the whole path on lavapipe and llvmpipe (OpenGL ES): the native draw's
fault in one picture alone (`ICO_RD_LIVE_FLICK=lone`) is lone picture 1 at its frame, no fault
none; on OpenGL ES also the fault in every other picture (`alt`) lone as two in turn, and the
watch's read panned 72 pixels a picture (`pan`, about a tile, `rd_live_flick_test_pan`) none
lone.

## The swap peek

The watch reads what the renderer draws; what reaches the screen is one blit and a swap further.
On OpenGL and OpenGL ES the run switch `ICO_RHI_GL_SWAP_PEEK=N[,P]` (no config key;
`gl_swapchain.c`) reads it there: windows of N consecutive presents (1 to 300), the first P seconds
after the first present and every P seconds after (5 to 600, 30 when not given; 0 for one window
from the first present). Each present of a window reads framebuffer 0 after the backbuffer's
blit, just before `SDL_GL_SwapWindow`: scaled by a quarter on each axis into a texture (a linear
blit) and read into a pixel buffer behind a fence, mapped at a later present once the fence has
passed (no wait; at most 4 reads in flight, a present with none free is not read and the count
logged), and logged as 64 x 36 cells, each the mean of its pixels, top row first:

`rhi_gl: swap peek: present 1234 (window 2, 5 of 60, 33.4 ms after the present before): mean
82,75,61; luma from the present before 3.2, from the one before it 6.1 (the mean over the cells);
the same picture as the present before: no; 64x36 luma: 4a4b.../...` (two hex digits a cell, rows
apart by `/`).

Two pictures shown in turn read as a step from the present before well above the step from the
one before it; a steady pan the other way round; a present repeated without a new picture as the
same picture. The reads still in flight when the surface ends are waited for (100 ms each at most)
and logged. `rhi_gles_swap_peek` holds it on llvmpipe's OpenGL ES over `rhi_gl_test`'s swapchain
frames: each present's line its frame's colour, one luma over the cells, the steps between them.

## The flicker hunt

A flicker a person saw, with the build, the API and the scene unknown, is hunted with no one's
eyes by `tools/phone_shots.py flicker` ([ANDROID_REMOTE.md](ANDROID_REMOTE.md#the-flicker-hunt)): each run starts
the app plainly (the opening plays and is watched) with `ICO_RD_BENCH_OFF=1` (the bench neither
keeps frames nor starts by itself, so it never holds the picture or lays its line over it, and the
title is watched as play is), waits at the title, loads slot 1's state through the remote (`title`, which brings the title menu back from the attract movie, then `state-load 1`) and plays with
the left stick up and the right stick turning the camera, then reads the log's lone picture lines,
its 10 s lone and event counts and its API, and fails when the bench started. `--peek N[,P]`
adds the swap peek's switch and counts its presents (those stepping from the present before at
least twice as far as from the one before it, those the other way, those repeated). `--ab NAME=VALUE`
runs the A run, then one B run per switch with it added, the same steps. The switches to bisect a
picture fault on OpenGL ES with, each a path of the renderer put back or forced:
`ICO_RHI_GL_LOCAL_READ=0` (no framebuffer fetch), `ICO_RD_SCENE_HOLD=0` (the held scene off),
`ICO_RD_STENCIL_PACKED=1` (the stencil kept whole), `ICO_RHI_GL_TEX_RENAME=0` (no texture
renaming), `ICO_RD_LATE_PASS=0` (no late pass), `ICO_RD_FOG_PATH=inplace`, `copy`, `buffer` or
`local` (the fog by another path, `rd_profile.c`), `ICO_RHI_GL_TEXT_FIX=both` (the ES texts' rewrites), and the self-tested paths'
own words set to 0 (`ICO_RD_AA0_FIXED=0`, `ICO_RD_AA0_ROWS=0`, `ICO_RD_AURA_ROWS=0`,
`ICO_RD_AURA_ALPHA=0`, `ICO_RD_CRACK_STRAIGHT=0`): a switch under which the lone pictures go away
names the path.

## The watch's first form

The first form of the watch, two box passes (DISPLAY read whole into 280 x 128 texels, then
35 x 16), cost the PowerVR phone 4 to 7 ms of GPU a picture: its per-pass timing booked it to the
reduction just before (1.1 to 1.3 ms a picture before the watch, 5.6 to 7.8 with it, at the same
1 pass and 9.7 MB stored, DISPLAY's own 2366 x 1080 store), and the watch's own piece read 0.1 to
1.4 ms. The one pass of [ANDROID_DIAGNOSTICS.md](#the-flicker-watch) replaced
it.
