# The bench's frames and cost rows (release candidates)

Part of [ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#the-bench-in-a-release-candidate) (its own
file: that one is at the repository's file size cap). The bench itself, its rows and its picture
check are described there; this file holds how its frames are chosen on a slow device and the
rows that split list 3, list 0 and the glow.

## The play picture with the effects

After 60 pictures of play, the first whose record began passes under each effect the switches let
the game draw is armed (`port/platform/bench_plan.c` `ico_bench_pick_effects`, `ico_bench_fx_need`:
the aura always, the softening where Screen softening is on and the motion blur where Motion blur
is on, in Options > Effects; the record's `RdPerfRecord.passEffects`). The frame kept is checked by
the bench's own classes of its commands (`port/render/rd_bench_fx.c`
`rd_frame_retained_effects`: `RD_BENCH_C_MOTION_BLUR`, `_SOFTEN`, `_AURA`), so the rows for those
effects apply to the frame they are timed on. With Motion blur Off the game draws no motion blur at
all (the switch gates the game's own pass), so no frame can hold it and the motion blur's rows
cannot run: a Pixel 4 XL log whose `video: Enhanced preset` line says `motion blur off` has no
motion blur pass in any block. The bench says at its start, and again
when a switch changes, what the picture must hold and what to do:

`window: bench: the play picture with the effects: the first after 60 of play holding the
softening, the aura, kept and run first at the next pause; the motion blur left out: Motion blur is
Off in Options > Effects, so the game draws none and the bench's motion blur rows cannot run (set
it to Original, play a moment and pause for them)`

Its keep: `window: bench: frame 4790 of stage 3 holds the softening, the aura (its commands'
classes; needed: the softening, the aura): kept for the bench's rows of those effects`. A frame
whose commands lack an effect needed is not kept, and the next record arms the pick again.

## An arm whose frame left the ring

The renderer holds the last two closed frames (`rd_frame_retained`), and a replay's record reaches
the window only after its GPU time is read, the frames in flight later. On a GPU-bound device that
is several frames after the frame closed: the Pixel 4 XL at Enhanced (about 11 pictures a second
while the game steps 18) kept no frame of the opening or of the scenes in four release candidates in a
row (`window: bench: starts at the title: 0 frames`), while the owner's faster phone kept them all with
the same build. Every arm waited on a frame already gone, silently, and the first room's arm, never
kept, held off the effects' arm (one arm at a time), so the paused picture was the only frame.

An armed frame the ring has let go is replaced by the newest frame it holds
(`ico_bench_pick_follow`; never the paused picture's arm, which is the pump's own), said once a
kind:

`window: bench: the first room (stage 3): frame 3954 had left the renderer's ring (the last two
frames) before its record reached the bench (6 frames later): frame 3960, the newest it holds,
taken in its place (said once a kind; 1 moved so far)`

The hall's frame is still checked for the statue or a guard and the effects' frame for its effects.
An opening frame taken so may differ in its glow plan from the record that armed it; its run line
lists what it holds (`bench: frame 1 of 2: ... holds ...`), and every row is offered only where the
frame has the class the row acts on.

## The order and the cap

A run takes the play picture with the effects first (`ico_bench_run_order`), then the rest as kept.
The run is capped at 150 s; on the Pixel 4 XL one frame's 41 rows took 145 s, so a
run times one frame. The frames the cap leaves unbegun (`RdBenchRunOut.begun`, the cap also checked
before each frame is loaded) are held for the next pause, not let go:

`window: bench: 1 frame not begun before the cap (the first: the paused picture, frame 4798): held
for the next pause; to time it, resume, play a moment and pause again`

A tap that skips the bench, a device loss or the app leaving still lets every held frame go.
