/*
 * port/render/rd_bench_live.h
 *
 * The live picture check's quiet redraw (docs/port/ANDROID_DIAGNOSTICS.md,
 * "The live picture check"; the picture is rd_live_pic.h's, kept by the
 * window: port/platform/window_live.c; the pure parts and the lines:
 * port/platform/bench_live.h).  At a title or pause, inside the bench's held
 * screen, each kept picture's frame is loaded again (rd_bench.h
 * rd_bench_frame_load) and drawn ICO_LIVE_REDRAWS times quietly: the render
 * and submit threads idle and the GPU drained before each (rd_bench_settle,
 * rhi_wait_idle), posted alone, its DISPLAY read back.  The first redraw
 * follows another frame; the next two follow the frame itself.  Every
 * redraw of a sample (these, the why's, the native draw's and the
 * reference's, the bisect's) starts from the held targets' bytes its
 * picture read, kept at its record and written back at the replay's head
 * (rd_live_held.h; RdBenchLiveSample.held):
 *   - the first against the second differing: the frame's picture depends
 *     on the picture before through a target not kept (a feedback effect,
 *     a target carried from it): not compared, said so with the targets it
 *     reads before writing them that were not kept;
 *   - the second against the third differing: the frame does not reproduce
 *     its own picture: not compared, said so;
 *   - the frame reading a held target before any of its commands writes it
 *     (rd_bench.h rd_bench_held_read: a picture between ticks after its
 *     tick's first starts from FEED_HELD, the aura's FEED128 as that first
 *     picture found it, or DISPLAY_HELD, WORK3_HELD, PRE_HELD) whose bytes
 *     could not be kept or written back: not compared, said so with the
 *     target, its place and why.  Its dump carries no target's bytes and
 *     none of its commands writes the held target, so without them every
 *     quiet redraw reads the same stale bytes there and they agree with
 *     each other, never with the live picture (the rc23 phone: the aura's
 *     bottom band, the 8 rows whose paste reaches FEED128's rows 112-127,
 *     rd_aura_paste.c);
 *   - else the second against the live picture: the same bytes, or the box
 *     and count of the pixels that differ.
 * A difference is saved (the window's RdBenchRunCb.picture: both pictures
 * and the frame, ICO_LIVE_SAVES a run at most) and its why is run: the
 * condition (BENCHPIC's factor step against the live picture: each exact
 * candidate's switch, and the frame posted right behind a picture still on
 * the GPU, ICO_LIVE_WHY_ROUNDS rounds each: a condition whose redraw is the
 * live picture is named, or none: the difference needs the live timing).
 * Bounded by ICO_LIVE_CAP_MS from its start and the bench's cap; a tap
 * (RdBenchRunCb.poll) stops it.
 *
 * The native draw against the reference (docs/port/NATIVE_DRAW.md, "The live
 * check against the reference"): where the native draw is on, each kept
 * picture's frame is drawn once more quietly with the native draw held for
 * every command (rd_native.h rd__native_hold_only: the reference path, the
 * commands kept in the pre-pass), and the live picture is held to the
 * native draw's gate against it (rd_native_gate: RD_NATIVE_GATE_LEVELS
 * levels, no 2 x 2 block beyond them, the shares), with the box of the
 * pixels that differ; the native quiet redraw is held to it too (alone for a
 * frame that starts from a held target: both redraws read the same held
 * bytes; neither for a picture that depends on the picture before: each
 * redraw starts from what the one before it left).  A picture
 * outside the gate whose native quiet redraw is outside it as well is
 * bisected quietly: the frame drawn with only half the remaining commands
 * native, at most ICO_LIVE_NATIVE_BISECT redraws (each after the threads
 * idle and the GPU drained, inside the bench's held screen), then the one
 * command left drawn alone native to confirm it: its words
 * (rd__native_cmd_words), the vertex shader, kind and code 36 form its
 * native draws took (RdNativeSeen) and its own gate numbers.  Such a
 * picture is saved (RdBenchRunCb.picture: the frame's dump, the reference
 * picture as the baseline and the live one, ICO_LIVE_NATIVE_SAVES a run at
 * most, key ICO_LIVE_NATIVE_SAVE_KEY + i).  The tests' fault
 * (ICO_RD_NATIVE_FAULT, rd_native.h) makes a native draw wrong on purpose.
 *
 * Not in ico_render: compiled with rd_bench_run.c (rd_replay_tool, and the
 * program with ICO_RC_TOOLS on Android alone).
 */
#ifndef ICO_RD_BENCH_LIVE_H
#define ICO_RD_BENCH_LIVE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_bench_run.h"

struct RdFrame;
struct RdArenaRewrites;

typedef struct RdBenchLiveSample {
    const void *frameBytes; /* the kept frame's dump bytes (NULL: the tool's own frame) */
    size_t frameLen;
    uint32_t number, replay;
    int stage;         /* the game's stage then (-1: not known) */
    const uint8_t *px; /* the live picture, w x h RGBA8 (DISPLAY's bytes) */
    uint32_t w, h;
    const char *flight; /* what was in flight (bench_live.h ico_live_flight_text) */
    int between;        /* a picture between ticks (its frame the blended one) */
    float alpha;        /* its alpha */
    /* the meshes the next replay wrote into the arena again while this
       picture may have been unfinished (RdLivePic.next); NULL not known */
    const struct RdArenaRewrites *next;
    /* the held targets' bytes its picture read (rd_live_held.h), written
       back before each of its quiet redraws; NULL none kept */
    const struct RdLiveHeld *held;
    /* the tests' fake (rd_bench_live_tool, ICO_RD_LIVE_HELD=...-skip):
       RD_BENCH_LIVE_HELD_FAKE_SKIP compares it as written back and writes
       nothing back; 0 in play */
    int heldFake;
    /* a flicker event's picture (rd_live_flick.h: armed by its jump): the
       event's words for its verdict line, NULL none */
    const char *flick;
} RdBenchLiveSample;

#define RD_BENCH_LIVE_HELD_FAKE_SKIP 1

typedef struct RdBenchLiveOut {
    int compared, same, differing, notCompared, saved;
    /* the native draw against the reference (below): pictures held to the
       gate, outside it, outside it in the quiet redraw too (bisected), the
       command found, saved */
    int nativeCompared, nativeOutside, nativeQuietOutside, nativeFound, nativeSaved;
    int checked; /* the samples begun before a stop (the first ones, in order) */
    int stopped; /* RD_BENCH_* */
} RdBenchLiveOut;

struct IcoLiveCover;

/* the samples in order; toolFrame non-NULL: every sample is that frame
   (rd_replay_tool's, adopted), else each one's bytes loaded through
   tmpPath.  cover (NULL: none, the tool's) the stages seen in play since the
   last run (bench_live.h): the end line names the stages with a picture
   checked and those with none, and why (ico_live_cover_text).  Returns
   out->stopped */
int rd_bench_live_run(const RdBenchLiveSample *s, int n, const char *tmpPath,
                      const struct RdFrame *toolFrame, const struct IcoLiveCover *cover,
                      const RdBenchRunCfg *cfg, const RdBenchRunCb *cb, RdBenchLiveOut *out);

/* rd_replay_tool --live-check DIR: the tool's loaded frame posted six times
   back to back as play posts them (the render and submit threads on: the
   tool's --render-thread on), the live picture armed on the first
   (rd_live_pic.h) and taken after them; then rd_bench_live_run over it, a
   difference's two pictures written as DIR/live-f1-quiet.png and
   -live.png.  0 when the picture was taken and compared (the same or
   differing: the tests read the lines), 1 when it could not be.
   The tests' held sequence (ICO_RD_LIVE_HELD, no dump: the frame given a
   tick's head copy as rd_interp.c feedback inserts it, and FEED_HELD copied
   into DISPLAY at GS 100,100 at list 12's end so the picture shows it; f
   edited in place; the picture drawn with P2 is compared with the live one
   first, its count of differing pixels said, the dependence):
     held      list 0 begins FEED_HELD -> FEED128 (a later present), FEED_HELD
               written with a pattern P1 before the posts, so the live
               picture reads P1; then P2 (P1 inverted) written into it, as
               play's next tick would leave it, before the check: the check
               writes P1 back (kept at the record) and compares;
     carried   list 0 begins FEED128 -> FEED_HELD (the tick's first
               present), the patterns written into FEED128;
     ...-skip  the bytes kept, none written back (the rc23 phone's case:
               the redraws read P2): the picture differs;
     ...-wrong another sample's bytes (P2 in the kept layout) written back:
               it differs.
   The tests' flicker sequence (ICO_RD_LIVE_FLICK=fault, lone, alt, pan or
   clean, no dump; lone: the fault in picture RD_BENCH_LIVE_FLICK_FIRST
   alone; alt: in every other picture of RD_BENCH_LIVE_FLICK_FIRST to
   RD_BENCH_LIVE_FLICK_ALT_LAST, two pictures shown in turn; pan: no fault,
   the watch's read moved RD_BENCH_LIVE_FLICK_PAN pixels a picture over the
   picture's left two thirds' width, a camera turning steadily):
   the flicker watch on (rd_live_flick.h), the frame posted
   RD_BENCH_LIVE_FLICK_POSTS times back to back, numbered from its own
   number + 1; with fault, the native draw's fault (rd_native.h
   rd__native_fault_frames, RD_BENCH_LIVE_FLICK_TRIS triangles) in pictures
   RD_BENCH_LIVE_FLICK_FIRST to RD_BENCH_LIVE_FLICK_FIRST +
   RD_BENCH_LIVE_FLICK_COUNT - 1 alone, and in the quiet redraws of a
   picture of those (its frame carries the fault); the watch's lines, its
   counts ("bench: live check: flicker watch in ..."), and the kept
   picture of an event checked as a live sample with its verdict line;
   the lone pictures' lines and counts (flick_watch.h's lone picture's
   rule: "bench: live check: flicker watch: lone pictures in ...").
   0 when the sequence ran (the tests read the lines), 1 when it could not. */
#define RD_BENCH_LIVE_FLICK_POSTS 21
#define RD_BENCH_LIVE_FLICK_FIRST 7
#define RD_BENCH_LIVE_FLICK_COUNT 3
#define RD_BENCH_LIVE_FLICK_TRIS 64
#define RD_BENCH_LIVE_FLICK_ALT_LAST 15
#define RD_BENCH_LIVE_FLICK_PAN 72
/* The tests' cut sequence (ICO_RD_LIVE_CUT=clean, fault or bisect, with
   ICO_RD_LIVE_CUT_PAIR the path of a second dump, the fixture pair): the
   flicker watch and its cut watch on (rd_live_flick.h), the tool's frame
   and the pair's posted in turn, RD_BENCH_LIVE_CUT_SHOTS shots
   (RD_BENCH_LIVE_CUT_BISECT_SHOTS under bisect) of RD_BENCH_LIVE_CUT_POSTS
   posts back to back, each shot's first post after the first shot marked a
   cut (rd_live_cut_mark: a bench post has no snap of its own); with fault
   the last shot's alone (the pair's frame back to the tool's, whose quiet
   redraws reproduce its picture) and the planted side fault
   (rd_live_cut_fault: DISPLAY's right quarter magenta) in its first
   RD_BENCH_LIVE_CUT_FAULT_PICS pictures, not in a quiet redraw; with
   bisect the bisect on and the fault in the first
   pictures of each cut drawn under its second switch (RD_CUT_SW_SHARE)
   alone, so the tally names that switch.  Every window's line ("bench: live
   check: cut watch: cut N: ..."), the counts ("... cut watch: the
   sequence: ..."), the flicker watch's counts, and a cut's picture kept in
   its event's pictures checked as a live sample with its verdict line (its
   frame the pair's dump where it is the pair's).  0 when the sequence ran,
   1 when it could not. */
#define RD_BENCH_LIVE_CUT_SHOTS 3
#define RD_BENCH_LIVE_CUT_BISECT_SHOTS 7
#define RD_BENCH_LIVE_CUT_POSTS 16
#define RD_BENCH_LIVE_CUT_FAULT_PICS 3
int rd_bench_live_tool(struct RdFrame *f, const char *dir, const char *dump);
/* the flicker watch's events seen in play since the last run and those
   with a picture kept (the window's counts), for the run's end line; -1
   (after each run): the watch off, nothing said */
void rd_bench_live_flick(int seen, int kept);

#endif /* ICO_RD_BENCH_LIVE_H */
