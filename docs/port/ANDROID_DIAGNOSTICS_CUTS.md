# The cut watch (release candidates)

Part of [ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md) (its own file: that one is at the
repository's file size cap). The flicker watch it builds on is
[ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#the-flicker-watch).

## The cut watch

A side of the picture wrong for a few pictures at a cut (the right side of the screen flashing
between cutscenes on the PowerVR phone) changes with the whole picture, so the flicker watch's
rule, which needs the rest of the picture to stay put, leaves every cut out. The cut watch reads
the same tile means at each cut (the rule in `port/platform/cut_watch.h` and `cut_watch.c`, the
renderer's side in `port/render/rd_live_flick.c`, the window's in `port/platform/window_live.c`).
A release candidate only, on with the flicker watch.

- **The cut.** A watched picture opens a window when its frame snapped against the frame before
  by a cut (`RD_SNAP_CUT`, `RD_SNAP_CAMERA`, `RD_SNAP_WALL`) or a fade (`RD_SNAP_FADE`), read
  from `rd_last_present_info` at the tick's first picture, or when the stage changed. The window
  keeps the tile means of the picture before the cut, the cut's own and the next 10:
  12 pictures of 2240 bytes at 2364x1080. It closes full, at the next cut, or at a picture not
  watched, and is judged then.
- **The rule.** Over a run of 1 to 4 pictures from the cut's own to the 8th after it, with the picture before it, the
  picture after it (once it settled) and the window's last: per tile, the smallest of the run's
  pictures' differences from those three (its largest channel), each less the motion between
  them at the settled picture's own step a picture and 3 levels for the roundings. A run that
  holds the cut's own picture has the shot before the cut as its picture before, which differs
  anyway, so the window's last picture is a reference too: a side that differs from the shot as
  it goes on. A column scores its 8th largest tile of 16 (half the height at least: a side, not
  a thing in it); 2 or more neighbouring columns at 12 levels or more are the side, the widest
  run taken; at three quarters of the width or more it is a whole-picture run (a fade, a flash),
  counted apart. For a run that holds the cut's own picture, a side held from the picture before
  the cut (within 6 levels of the picture before the cut there while the cut moved the median tile 12 levels or more)
  is an event too. At most 2 events a window.
- **Where the bounds come from.** 12 levels at a column's median tile is twice the flicker
  watch's single tile threshold (its planted native draw fault moves its largest tile 17
  levels); the per-picture steps of the opening are 0.3 levels at the median tile and 1.3 at the
  90th percentile (`port/platform/flick_watch.h`'s thresholds), and the motion allowance takes the
  settled pictures' own steps off besides. 4 pictures is about two ticks at the phone's rates.
- **What it may take wrongly.** A thing that comes into a whole side within 4 pictures of the cut
  and stays: the cut's first pictures then differ from the shot before and the shot after.
  `cut_watch_test` holds the rule to this case on purpose. The event's picture verdict at the
  check (its quiet redraw, the native draw against the reference) tells the game's own picture
  from a fault.
- **What it cannot see.** A side wrong for 5 pictures or more, or under half the height, or
  under two tile columns (135 pixels at 2364x1080); a cut whose pictures are not watched; a
  fault outside a cut's window (the ladder in play, unless the camera snapped).
- **Its picture.** At the cut's own picture the live check's picture is armed (the copy taken in
  that picture's present list, or the next one it does not pass over), at least 2 s apart, 4 a
  stage visit, in the flicker watch's 4 held places. When the window closes, a picture inside an
  event's pictures is kept (rank 8) for the next check's quiet redraw and the native draw against
  the reference, and saved into the Share zip where it differs, as the flicker watch's are;
  otherwise it is let go. The window's tile means are not kept past the window: its line holds
  the side's columns, rows, pictures, frames, replays and levels.
- **The bisect.** One switch a window, in turn, each a change of this release put back, all
  exact (the same pictures by construction), applied at a replay's head before its command list
  and only in play (put back, the render thread drained, when play stops, so the bench and the
  checks run without it):
  - `none`;
  - the native draw's skinned and later-marked shared vertices off (`rd__native_share_force`);
  - the descriptor sets bound one a call (`rhi_bind_join_force`);
  - the driver's recording not timed (`rhi_drv_time_hold`: no frame slot timed);
  - the flicker watch's pass leaving DISPLAY as it found it (the attachment state round trip of
    the watch's first form).

  The next switch is set when a window closes full; each window is counted under the switch its
  pictures were recorded with, and a window holding two is counted apart. What cannot be
  switched in play: the watch's first form (two box passes; the cut watch needs the tiles), the
  one-pass blend's native pairs and the lit meshes' eye proof (off on a device that blends with
  two outputs: nothing to switch), the reduction's own entry at 1x (not used above 1x), the
  two-pass runs drawn pass by pass (nothing to join with dual-source blending), the present from
  SCENE (off), the bench's new variants (the bench's own), and the pipeline cache's cold start (a
  start's).
- **Cost.** No GPU work of its own. On the render thread each watched picture's 2240 bytes copied
  while a window is open and the rule once a window (at most 9 starts and 4 lengths over 560
  tiles), inside the flicker watch's 10 s line's render thread time; 27 KB of state; one live
  picture copy a cut armed (the live check's take: its frame's copy, logged in its keep line).
- **The lines.** At the start: `window: cut watch: on (a release candidate): at each cut ...`.
  Each window with an event (the first 32, then every 100th) and the first 4 without one:
  `window: cut watch: cut 3: frame 4567 (replay 8910, stage 43, a cutscene; the frame's cut
  snap), 12 pictures watched from the picture before it (to the window's end), under none: a
  side differing from the pictures before and after it: tile columns 26-34 of 35 (pixels
  1756-2364 of 2364), rows 0-15 of 16, 2 pictures from the cut's own (frames 4567 to 4568,
  replays 8910 to 8911), by 87 to 140 levels at the columns' median tile (the settled pictures'
  own step at most 2 levels a picture); its picture: kept (replay 8911, in the event's
  pictures)`. Each stage visit's and, at each check, the run's counts: `window: cut watch: stage
  43's visit: 5 cuts (3 by the frame's cut snap, 1 by its fade snap, 1 by a stage change, 0 by
  the tests' cut; ...), 1 event (...), 0 whole-picture runs; pictures: 2 armed, 1 kept, 1 let
  go, 3 not armed; 26 KB of tile means kept; by the switch in force: none 1 cut 0 events, the
  native draw's skinned and later-marked shared vertices off 1 cut 1 event, ...; 0 cuts with
  another switch inside`. At the check the event's verdict comes in the flicker watch's form:
  `bench: live 1 | flicker event: cut 3: ...; its picture against its quiet redraw: ...`.
- **Tests.** `cut_watch` (`port/platform/test/cut_watch_test.c`) and `cut_watch_mutant`
  ([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)); `rd_cut_ab`
  (`port/render/test/rd_cut_ab.cmake`): `rd_replay_tool --render-thread on --live-check DIR`
  with `ICO_RD_LIVE_CUT=clean`, `fault` or `bisect` and `ICO_RD_LIVE_CUT_PAIR` over the fixture
  pair of `lists/cut_watch.txt` (fx-drops-4657 and fx-drops-6818) at the phone's setting with the
  native draw on, the two frames posted in turn, 16 posts a shot, a cut marked at a shot's first
  post (a bench post has no snap of its own): the cuts alone no event and no whole-picture run;
  the planted side fault (`rd_live_cut_fault`: DISPLAY's right quarter cleared to magenta by a
  render pass of that area, in play's pictures alone) in the cut's first 3 pictures one event at
  the right edge's columns over every row, its picture kept, its verdict differing from its quiet
  redraw in the right quarter, the pair saved; under the bisect with the fault planted under its
  second switch alone, the tally names that switch with the one event and the other four with
  none.
