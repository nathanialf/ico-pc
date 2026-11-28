/*
 * port/platform/bench_live.h
 *
 * The live picture check's pure parts (docs/port/ANDROID_DIAGNOSTICS.md,
 * "The live picture check"; port/render/rd_live_pic.h takes the picture,
 * port/platform/window_live.c keeps it, port/render/rd_bench_live.c draws it
 * again and compares): when a picture is taken in play, and the lines.  Pure
 * C, tested by bench_plan_test; compiled into the program only with
 * ICO_RC_TOOLS on Android (the root CMakeLists.txt's rc block) and into
 * rd_replay_tool.
 *
 * The spacing.  A picture is a tick's own or one between ticks (its blended
 * frame's dump copied at its record, rd_live_pic.h), read back as play drew
 * it (no wait: its frame slot's recycle) with its frame's dump kept; what it costs play is the frame's copy on the game thread (the
 * bench's keep: about 41 ms in the rc logs' "kept ... ms on the game thread"
 * lines, a hitch), the picture's copy out of the readback on the render
 * thread (a few ms) and one texture-to-buffer copy on the GPU.  The quiet
 * redraw is not made in play (it would hold the threads and drain the GPU:
 * a hitch of two pictures and a readback at least); it is made at the next
 * title or pause, inside the bench's held screen.  So the spacing is set by
 * the copy's hitch: in a stage's first ICO_LIVE_EARLY_MS, one picture every
 * ICO_LIVE_EARLY_EVERY_MS (not before ICO_LIVE_FIRST_MS: the stage's first
 * pictures make their pipelines), after it one every ICO_LIVE_EVERY_MS; at
 * most ICO_LIVE_PER_STAGE a stage visit and ICO_LIVE_HELD held until the
 * next run, ICO_LIVE_HELD_BYTES in all (frames and pictures).  Worst case
 * between two runs: ICO_LIVE_HELD hitches of about 45 ms.
 */
#ifndef ICO_PLATFORM_BENCH_LIVE_H
#define ICO_PLATFORM_BENCH_LIVE_H

#include <stddef.h>
#include <stdint.h>

#include "bench_pic.h"

#define ICO_LIVE_HELD 6
#define ICO_LIVE_PER_STAGE 2
#define ICO_LIVE_HELD_BYTES (128u << 20)
/* in a cutscene (the game's cutscene layout: the owner watches those for
   the native draw's faults): one every ICO_LIVE_SCENE_EVERY_MS from
   ICO_LIVE_FIRST_MS into it, at most ICO_LIVE_PER_SCENE a cutscene, the
   held bounds above.  The cost a picture: the frame's copy, 16 to 27 ms in
   the PowerVR phone's rc21 log (the bench's keeps of 3.9 to 13.6 MB frames
   on the game thread; a picture between ticks copies its blended frame on
   the render thread instead), so at most one such hitch every 2 s */
#define ICO_LIVE_SCENE_EVERY_MS 2000.0
#define ICO_LIVE_PER_SCENE 3
#define ICO_LIVE_FIRST_MS 1000.0
#define ICO_LIVE_EARLY_MS 10000.0
#define ICO_LIVE_EARLY_EVERY_MS 3000.0
#define ICO_LIVE_EVERY_MS 30000.0
/* the quiet redraws a picture (the first after another frame, then two of
   its own), the rounds of each condition in the why, the differences
   saved a run and the check's time at most (a run's share) */
#define ICO_LIVE_REDRAWS 3
#define ICO_LIVE_WHY_ROUNDS 3
#define ICO_LIVE_SAVES 2
#define ICO_LIVE_CAP_MS 40000.0
/* the picture check's save key of the live picture i (bench_pic.h: one save
   a key a run; the bench's own keys are its switches, under 32) */
#define ICO_LIVE_SAVE_KEY 40
/* the native draw against the reference (rd_bench_live.h): the pictures
   outside the gate saved a run at most, their save key (48 + i: bits the
   bench's own keys and the live check's above never take), the bisect's
   redraws at most */
#define ICO_LIVE_NATIVE_SAVES 2
#define ICO_LIVE_NATIVE_SAVE_KEY 48
#define ICO_LIVE_NATIVE_BISECT 12

/* 1 when a picture is to be armed now: sinceStageMs the stage's time in
   play, sinceArmMs the time since the last arm (< 0: none this stage),
   held the pictures held, stageHeld those taken this stage visit */
int ico_live_due(double sinceStageMs, double sinceArmMs, int held, int stageHeld);
/* the same in a cutscene: sinceSceneMs its time, sceneHeld the pictures
   taken in it */
int ico_live_due_scene(double sinceSceneMs, double sinceArmMs, int held, int sceneHeld);

/* what was in flight at the picture (the gap in numbers' figures of its
   replay, port/render/rd_overlap.h, as plain numbers) */
typedef struct IcoLiveFlight {
    int known;          /* the gap figures held (its replay was still followed) */
    int beforeAtRecord; /* RD_OV_BEFORE_*: 1 finished, 2 running, 3 queued, 4 not known, 0 none */
    int beforeAtSubmit;
    unsigned writes[3]; /* mesh ranges again, textures in place, the VU record */
    unsigned over[3];   /* of them over a running reader */
    uint64_t bytes[3];
    double gapMs[3];   /* to that reader's end, < 0 not seen */
    uint64_t uploadKB; /* its replay's uploads */
    int wideScopes;    /* 1 wide, 0 narrow */
} IcoLiveFlight;

/* "the picture before running on the GPU at its record and running on the
   GPU at its hand-over; uploads 1200 KB (mesh ranges again 3, 48 KB, over a
   running reader, its end 2.10 ms after the write's submission; textures in
   place 0; the VU record written); the barrier scopes narrow"; the length
   written, as snprintf */
int ico_live_flight_text(char *out, size_t size, const IcoLiveFlight *f);

enum {
    ICO_LIVE_SAME = 0,
    ICO_LIVE_DIFFERS,
    ICO_LIVE_CARRIED,  /* its picture depends on the picture before */
    ICO_LIVE_UNSTEADY, /* its quiet redraws differ from each other */
    ICO_LIVE_SIZE,     /* the quiet redraw is another size */
    ICO_LIVE_NOT_LOADED,
    ICO_LIVE_NOT_READ /* DISPLAY could not be read back */
};

/* "bench: live 1 of 3: frame 1234 (stage 43, replay 5678, 2364x1080): <the
   verdict>; in flight: <flight>", the verdict one of
     the same bytes as its quiet redraw
     differs from its quiet redraw: box x0,y0-x1,y1, P pixels
     not compared: its picture depends on the picture before (its first quiet
       redraw after another frame differs from the next: a feedback effect or
       a target carried from the picture before)
     not compared: its quiet redraws differ from each other (the frame does
       not reproduce its own picture)
     not compared: the quiet redraw is WxH (size), the live picture is not
     not compared: its frame could not be loaded again
     not compared: DISPLAY could not be read back
   stage < 0 is left out; the length written, as snprintf */
int ico_live_verdict_line(char *out, size_t size, int i, int n, uint32_t number, int stage,
                          uint32_t replay, uint32_t w, uint32_t h, int verdict,
                          const IcoBenchPicDiff *d, uint32_t quietW, uint32_t quietH,
                          const char *flight);

#endif /* ICO_PLATFORM_BENCH_LIVE_H */
