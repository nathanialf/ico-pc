# The lone pictures and the flicker hunt (release candidates)

Part of [ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#the-flicker-watch) (its own file: that one
is at the repository's file size cap). The flicker watch itself (the tiles read on the GPU, the
jump's rule, the keep) is described there; this file holds the lone picture's rule, the bench's
screen while it runs, and the hunt for a flicker a person saw.

The watch runs on Vulkan, OpenGL and OpenGL ES: its tiles are read back at the frame slot's
recycle, after the slot's fence, where the copy is done and the map waits for nothing (on the
OpenGL backends a pixel buffer, as the paused scene's readback, `rd_hold.c`). The live check's
picture that an event arms stays Vulkan's (`rd_live_pic.c`), so on the OpenGL backends an event is
logged and counted with no picture kept.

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
1.4 ms. The one pass of [ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#the-flicker-watch) replaced
it.
