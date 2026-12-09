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
drawn wrong once while everything moves would pass it by. Every picture watched is also looked at
apart, between its two neighbours (`flick_watch.h`, the lone picture's rule; `rd_live_flick.c`
`loneLook`): picture s is lone where at least 6 tiles have, in some channel, a step into it from
the picture before and a step out of it to the picture after of opposite signs, each 8 levels or
more, while the two neighbours differ by at most a quarter of the smaller step. A fade, a pan, an
edge moving and a lasting change step one way or keep the neighbours apart, so they are not lone;
a whole picture shown once (another frame's, a candidate's of a bench) is. Its shape, by the lone
tiles' centres in the unit square (the tiles are square): filling one triangle of a diagonal (the
tiles more than a tile from the top-left to bottom-right diagonal, or from the other, covered 60 %
or more on one side and 10 % or less on the other: one of a draw's two triangles drawn wrong);
along a diagonal (80 % of the lone tiles within one and a half tiles of it, spanning half the
width or more: a shard along a seam); or elsewhere. The first 12 a watch are a line each, `window:
flicker watch: lone picture 1: frame 812 (replay 2000, stage 3), 40 tiles 0,0-35,16 of 35x16,
steps of 30 levels each way, along the top-left to bottom-right diagonal`, and every 10 s `window:
flicker watch: lone pictures in 10.0 s: L of P pictures looked at (A along the top-left to
bottom-right diagonal, B along the top-right to bottom-left diagonal, C filling one triangle of
the top-left to bottom-right diagonal, D filling one triangle of the top-right to bottom-left
diagonal, E elsewhere; the largest N tiles)` (the largest since the watch began). No GPU work of
its own. `flick_watch_test` holds the rule (each shape, a pan, a fade, a lasting change, a few
tiles, the threshold's edge, neighbours that disagree); `rd_flick_lone` the whole path on lavapipe
and llvmpipe (OpenGL ES): the native draw's fault in one picture alone (`ICO_RD_LIVE_FLICK=lone`)
is lone picture 1 at its frame, no fault none.

## The flicker hunt

A flicker a person saw, with the build, the API and the scene unknown, is hunted with no one's
eyes by `tools/phone_shots.py flicker` ([ANDROID_REMOTE.md](ANDROID_REMOTE.md#the-flicker-hunt)): each run starts
the app plainly (the opening plays and is watched) with `ICO_RD_BENCH_OFF=1` (the bench neither
keeps frames nor starts by itself, so it never holds the picture or lays its line over it, and the
title is watched as play is), waits at the title, loads the quick slot's state (F9) and plays with
the left stick up and the right stick turning the camera, then reads the log's lone picture lines,
its 10 s lone and event counts and its API, and fails when the bench started. `--ab NAME=VALUE`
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
