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
 * most ICO_LIVE_PER_STAGE taken a stage visit (kept or not: the hitch is
 * paid at the take) and ICO_LIVE_PER_SCENE a cutscene.  Worst case between
 * two runs: those bounds' hitches of about 45 ms a stage visit and
 * cutscene; a full set does not stop the takes (below).
 *
 * The kept set (ico_live_place).  ICO_LIVE_HELD pictures held until the
 * next run, their bytes (a picture's w x h x 4 and its frame's dump,
 * window_live.c keep) at most ICO_LIVE_HELD_BYTES and at most
 * ICO_LIVE_MEM_SHARE of the phone's free memory read at the keep.  The set
 * covers the run: a picture of a stage with none held always takes a place
 * (one of the stage holding the most gives way; when each stage holds one,
 * the stage kept longest ago gives way, so the newest stages are never
 * starved by earlier ones); a picture of a stage that holds some takes one
 * from a stage holding two more than it, or else the place of its own
 * stage's lowest-ranked picture when it ranks above it (ico_live_rank: a
 * mesh range written again over a running reader, a mesh range written
 * again at all, a cutscene).  The run checks the pictures in
 * ico_live_order's order (each stage's best first, the newest stage
 * first), so the check's time bound (ICO_LIVE_CAP_MS, fixed) cuts the
 * stages' second pictures before any stage's first.  The stages seen in
 * play since the last run are followed (IcoLiveCover) and the run's end
 * line names those with no picture checked and why.
 */
#ifndef ICO_PLATFORM_BENCH_LIVE_H
#define ICO_PLATFORM_BENCH_LIVE_H

#include <stddef.h>
#include <stdint.h>

#include "bench_pic.h"

/* the pictures held: a picture costs its w x h x 4 bytes (10.2 MB at the
   Pixel's 2364x1080) and its frame's dump (15 KB to 15.3 MB in the PowerVR
   phone's kept lines), so 16 are at most about 410 MB there, under the
   bytes' bound; the stages seen followed between two runs */
#define ICO_LIVE_HELD 16
#define ICO_LIVE_PER_STAGE 2
#define ICO_LIVE_HELD_BYTES (512u << 20)
#define ICO_LIVE_MEM_SHARE 0.25
#define ICO_LIVE_HELD_BYTES_UNREAD (128u << 20) /* the free memory not read */
#define ICO_LIVE_STAGES 32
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
/* the picture check's save key of the live check's save s (s under
   ICO_LIVE_SAVES; bench_pic.h: one save a key a run; the bench's own keys
   are its switches, under 32; not the picture's index: 16 pictures would
   reach the native draw's keys below) */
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
   stageTaken the pictures taken this stage visit (kept or not) */
int ico_live_due(double sinceStageMs, double sinceArmMs, int stageTaken);
/* the same in a cutscene: sinceSceneMs its time, sceneTaken the pictures
   taken in it */
int ico_live_due_scene(double sinceSceneMs, double sinceArmMs, int sceneTaken);

/* a picture's place in the kept set */
typedef struct IcoLiveSlot {
    int used;
    int stage;
    int scene;          /* taken in a cutscene */
    unsigned again;     /* mesh ranges written again in its replay (IcoLiveFlight.writes[0]) */
    unsigned againOver; /* of them over a running reader (IcoLiveFlight.over[0]) */
    uint32_t seq;       /* the order taken, from 1 */
    /* the flicker watch's record whose jump armed it (port/render/
       rd_live_flick.h), 0 none */
    uint32_t flick;
} IcoLiveSlot;

/* 8 a flicker jump's picture (the flicker watch's: flick_watch.h), + 4 a
   mesh range written again over a running reader, + 2 a mesh range written
   again, + 1 a cutscene */
int ico_live_rank(const IcoLiveSlot *s);
/* the used slots of stage among cap */
int ico_live_count(const IcoLiveSlot *slots, int cap, int stage);

enum {
    ICO_LIVE_PLACE_NONE = 0, /* not kept: its stage holds pictures that rank as high */
    ICO_LIVE_PLACE_FREE,     /* a free place */
    ICO_LIVE_PLACE_STAGE,    /* its stage held none: one of another stage gave way */
    ICO_LIVE_PLACE_SHARE,    /* a stage holding two more than its stage gave one up */
    ICO_LIVE_PLACE_BETTER    /* in place of its own stage's lowest-ranked */
};

/* where cand goes among cap slots (used ones first, contiguous): room 1
   when a free place may be taken (the held count and bytes allow it);
   returns the slot (a free one, or the one it replaces), -1 none; *how
   ICO_LIVE_PLACE_* */
int ico_live_place(const IcoLiveSlot *slots, int cap, int room, const IcoLiveSlot *cand, int *how);
/* the words of a place ("" for FREE and NONE) */
const char *ico_live_place_words(int how);
/* the run's order of the n used slots into order[n]: each stage's best
   (highest rank, then newest) first, the stage taken most recently first;
   then the rest by rank, then newest.  Returns n */
int ico_live_order(const IcoLiveSlot *slots, int n, int *order);

/* the stages seen in play since the last run, and why one has no picture
   held */
enum {
    ICO_LIVE_LOST_NONE = 0, /* none taken: under 1 s of play there, or none armed */
    ICO_LIVE_LOST_PASSED,   /* its armed picture was passed over */
    ICO_LIVE_LOST_FRAME,    /* taken, its frame no longer held or not copied */
    ICO_LIVE_LOST_BYTES,    /* taken, over the held bytes' bound */
    ICO_LIVE_LOST_GAVE_WAY, /* kept, then gave way to a later stage's */
    ICO_LIVE_LOST_LET_GO    /* taken for a flicker jump, let go (no return, or after it) */
};

typedef struct IcoLiveCover {
    int n;
    int stage[ICO_LIVE_STAGES];
    unsigned char lost[ICO_LIVE_STAGES]; /* ICO_LIVE_LOST_*: the last loss */
    int past;                            /* stages seen past the table */
} IcoLiveCover;

void ico_live_cover_reset(IcoLiveCover *c);
/* stage seen in play (once each); its index, -1 past the table */
int ico_live_cover_seen(IcoLiveCover *c, int stage);
void ico_live_cover_lost(IcoLiveCover *c, int stage, int lost);
/* the end line's part: "; stages with a picture checked: 3, 40; seen with
   none: 44 (<why>), ..." for the samples' stages stage[n] in the run's
   order, the first checked of them checked, cap the held bound (its
   words), stopWords the run's stop (rd_bench_stop_words) for those not
   reached; the length written, as snprintf */
int ico_live_cover_text(char *out, size_t size, const IcoLiveCover *c, const int *stage, int n,
                        int checked, int cap, const char *stopWords);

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
    ICO_LIVE_NOT_READ, /* DISPLAY could not be read back */
    /* it starts from a held target (rd_bench.h rd_bench_held_read): a
       picture between ticks after its tick's first, whose dump does not
       carry what that first picture held for it */
    ICO_LIVE_FROM_HELD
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
     not compared: it starts from a target its tick's first picture held for
       it (the aura's feedback, the motion blur's old frame or the held
       glow), whose bytes its dump does not carry: its quiet redraws read
       whatever that target holds now
   stage < 0 is left out; the length written, as snprintf */
int ico_live_verdict_line(char *out, size_t size, int i, int n, uint32_t number, int stage,
                          uint32_t replay, uint32_t w, uint32_t h, int verdict,
                          const IcoBenchPicDiff *d, uint32_t quietW, uint32_t quietH,
                          const char *flight);

/* A flicker event's kept picture at the run (port/render/rd_bench_live.c):
   the native draw against the reference path's outcome */
enum {
    ICO_LIVE_NATIVE_OFF = 0,   /* the native draw off or held: not compared */
    ICO_LIVE_NATIVE_NOT_READ,  /* its reference redraw could not be read */
    ICO_LIVE_NATIVE_INSIDE,    /* inside the gate */
    ICO_LIVE_NATIVE_LIVE_ONLY, /* outside in the live picture, its quiet redraw inside */
    ICO_LIVE_NATIVE_QUIET,     /* outside in its quiet redraw too, no single command found */
    ICO_LIVE_NATIVE_FOUND      /* outside in its quiet redraw too, the command found */
};

/* "bench: live 3 | flicker event: <the event's words>; its picture against
   its quiet redraw: the same bytes (the frame draws it so) | differs: box
   x0,y0-x1,y1, P pixels (play's timing drew it) | not compared (<why>);
   the native draw against the reference path: <outcome>[: the command:
   <cmd>]"; the length written, as snprintf */
int ico_live_flick_verdict_line(char *out, size_t size, int i, const char *eventWords, int verdict,
                                const IcoBenchPicDiff *d, int native, const char *cmd);
/* the run's end line's part: "; flicker events: 3 seen in play, 2 with a
   picture kept, 2 with a verdict"; the length written, as snprintf */
int ico_live_flick_done_text(char *out, size_t size, int seen, int kept, int verdicts);

#endif /* ICO_PLATFORM_BENCH_LIVE_H */
