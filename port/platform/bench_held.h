/*
 * port/platform/bench_held.h
 *
 * A release candidate's held frames (docs/port/ANDROID_REMOTE.md "Held
 * frames", docs/port/ANDROID_DIAGNOSTICS_BENCH.md): frames of the picture
 * kept while the game plays so the bench can time exactly the moments that
 * are slow, then written as .rddump files the host pulls (window_held.h is
 * the window's side).  Two ways in, both asked for by the remote:
 *
 *   held-at STAGE:TICK[,STAGE:TICK...]   named moments, sent before the run
 *       (a file left in the remote folder before the start): the newest
 *       frame the renderer holds is kept at the first pump in stage STAGE
 *       (the disc's own number) at Main tick TICK or later, at most
 *       ICO_HELD_AT_LATE ticks later (else the moment is missed, said)
 *   held-worst                          the automatic mode, for the process:
 *       for each stage, the picture with the largest GPU time seen so far
 *       there, kept and replaced when a worse one comes
 *
 * The worst mode reads each replay's record (its GPU time, its frame).  A
 * record reaches the window after its frame closed, by then often after
 * the renderer's ring (the last two closed frames) let the frame go (the
 * Pixel 4 XL: several frames later, window_bench.c's follow): the copy then
 * takes the newest frame the ring holds, a few frames after the measured
 * one, and says so.  So that one picture's hitch or upload cannot take the
 * stage's place, a picture's score is the median GPU time of it and the
 * ICO_HELD_RUN - 1 pictures before it (in a row, in the same stage); the
 * first ICO_HELD_SETTLE pictures of a stage (its load and fade) do not
 * count.  A stage's held worst is replaced only by a score more than
 * ICO_HELD_MARGIN_MS (or 2 %) above it, at least ICO_HELD_GAP pictures
 * after the stage's last copy.
 *
 * Keeping must not disturb the time it measures: the copy is made by the
 * pump after the record that asks for it has its GPU time (the measured
 * picture is over on the GPU), on the game thread (the bench's own keep:
 * rd_dump_retained_frame_mem, one copy of the frame's dump bytes, about 5
 * to 16 MB on the Pixel 4 XL, its milliseconds in the log line), and the
 * records of the frames up to ICO_HELD_GUARD after the newest closed at the
 * copy (the pictures the copy may have delayed) are not counted.  Nothing is
 * written while playing: the frames stay in memory until held-save writes
 * them (the host sends it at the pause at the end), each then freed.
 *
 * The memory: at most ICO_HELD_SLOTS frames (one a stage for the worst mode,
 * at most ICO_HELD_WORST_STAGES stages, and one a moment) and ICO_HELD_BYTES
 * bytes held at once; a frame that does not fit is not kept (said).
 *
 * Pure C (no SDL, no renderer): tested by bench_held_test; compiled into the
 * program only with ICO_RC_TOOLS on Android (the root CMakeLists.txt's
 * "if(ICO_RC_TOOLS AND ANDROID)" block; tools/check_rc_text.py checks it).
 */
#ifndef ICO_PLATFORM_BENCH_HELD_H
#define ICO_PLATFORM_BENCH_HELD_H

#include <stddef.h>
#include <stdint.h>

#define ICO_HELD_SLOTS 16
#define ICO_HELD_WORST_STAGES 10
#define ICO_HELD_BYTES (160u << 20)
#define ICO_HELD_FRAME_BYTES (64u << 20) /* one frame at most (the bench's bound) */
#define ICO_HELD_AT_MAX 16
#define ICO_HELD_AT_LATE 90u /* Main ticks after a moment's tick it may still be kept */
#define ICO_HELD_SETTLE 30u  /* pictures of a stage before its worst counts */
#define ICO_HELD_RUN 3       /* pictures in a row whose median GPU time is the score */
#define ICO_HELD_GAP 30u     /* pictures of a stage between two copies of its worst */
#define ICO_HELD_GUARD 4u    /* frames after a copy whose records are not counted */
#define ICO_HELD_MARGIN_MS 0.5
#define ICO_HELD_MARGIN_PCT 2.0

enum { ICO_HELD_FREE = 0, ICO_HELD_WORST, ICO_HELD_AT };

enum {
    ICO_HELD_AT_PENDING = 0, /* not reached yet */
    ICO_HELD_AT_KEPT,        /* kept (its slot) */
    ICO_HELD_AT_MISSED,      /* the stage went past its tick and the late bound */
    ICO_HELD_AT_REFUSED      /* reached, but no frame could be kept (why) */
};

typedef struct IcoHeldAt {
    int stage;
    uint32_t tick;
    int state; /* ICO_HELD_AT_* */
    int slot;  /* KEPT: its slot */
    char why[64];
} IcoHeldAt;

typedef struct IcoHeldSlot {
    int use;           /* ICO_HELD_FREE, _WORST, _AT */
    int stage, kind;   /* the stage it was kept in; the bench kind it is labelled with */
    uint32_t tick;     /* the Main tick at the copy */
    uint32_t frame;    /* the frame copied (the dump's own number) */
    uint32_t recFrame; /* WORST: the frame of the record that asked for it */
    double scoreMs;    /* WORST: the score (the median of ICO_HELD_RUN pictures) */
    double pictureMs;  /* WORST: that record's own GPU time */
    double ownMs;      /* the copied frame's own record's GPU time, < 0 not seen */
    double copyMs;     /* the copy's time on the game thread */
    unsigned copies;   /* WORST: copies of this stage's worst so far */
    size_t len;        /* the dump's bytes */
    void *bytes;       /* held (malloc'd), NULL once written or let go */
    int saved;         /* written by held-save */
    int at;            /* AT: the moment's index */
} IcoHeldSlot;

typedef struct IcoHeld {
    int worstOn;
    IcoHeldSlot slot[ICO_HELD_SLOTS];
    IcoHeldAt at[ICO_HELD_AT_MAX];
    int nAt;
    size_t bytes; /* held now */
    /* the worst mode's run of pictures in the stage now */
    int curStage;
    uint32_t stagePics; /* counted pictures of the stage */
    uint32_t sinceCopy; /* counted pictures of the stage since its last copy */
    double last[ICO_HELD_RUN];
    int nLast;
    uint32_t guardFrame; /* records of frames up to this one are not counted */
    /* the arm the pump takes: the stage, the record's frame, its score */
    int armed, armStage;
    uint32_t armRecFrame;
    double armScore, armPicture;
    /* counters */
    unsigned copies, notFit, gone;
} IcoHeld;

void ico_held_init(IcoHeld *h);

/* "STAGE:TICK[,STAGE:TICK...]" (STAGE 0 .. 999, TICK 1 .. 99999999) read into
   out (max entries, each pending): the count, or -1 with the reason in why */
int ico_held_at_read(const char *list, IcoHeldAt *out, int max, char *why, size_t n);
/* the moments of list added to h (at most ICO_HELD_AT_MAX in all): the count
   added, or -1 (why) with nothing added */
int ico_held_at_add(IcoHeld *h, const char *list, char *why, size_t n);

/* One replay's record for the worst mode: the stage now, whether it counts
   (presented, its GPU time valid, not the pause, no movie, no bench run;
   0 ends the run of pictures), its frame and GPU time.  It also gives a held
   frame its own GPU time when this is that frame's record.  1 when it arms
   a copy now (h->arm*), 0 not */
int ico_held_see(IcoHeld *h, int stage, int counts, uint32_t frame, double gpuMs);
/* the arm dropped (the pump could not copy; gone counts the frames the ring
   had let go) */
void ico_held_disarm(IcoHeld *h, int gone);

/* The moment due at (stage, tick): its index, -1 none; a pending moment of
   this stage whose tick is more than ICO_HELD_AT_LATE behind is marked
   missed */
int ico_held_at_due(IcoHeld *h, int stage, uint32_t tick);

/* The slot a frame of len bytes takes: WORST (the stage's own, else a free
   one while fewer than ICO_HELD_WORST_STAGES stages are held) or AT (a free
   one); the bytes held after it within ICO_HELD_BYTES (a replaced frame's
   own given back).  The slot, or -1 with the reason in why */
int ico_held_slot_for(const IcoHeld *h, int use, int stage, size_t len, char *why, size_t n);

/* The copy put in slot i (its bytes the held store's from here; a frame it
   replaces freed): WORST takes the arm's record, score and picture and starts
   the guard (records up to newest + ICO_HELD_GUARD not counted) and the
   stage's gap; AT marks moment `at` kept */
void ico_held_put(IcoHeld *h, int i, int use, int stage, int kind, uint32_t tick, uint32_t frame,
                  void *bytes, size_t len, double copyMs, uint32_t newest, int at);
/* a moment that was due but kept nothing */
void ico_held_at_refuse(IcoHeld *h, int at, const char *why);
/* slot i written by held-save: its bytes freed */
void ico_held_saved(IcoHeld *h, int i);

/* slot i's file name: "worst-<stage>-<tick>.rddump", "at-<stage>-<tick>.rddump"
   (tick: the moment's for AT) */
int ico_held_name(const IcoHeld *h, int i, char *out, size_t n);
/* held.tsv's header, and slot i's line (kind the bench's kind name given) */
int ico_held_index_header(char *out, size_t n);
int ico_held_index_line(const IcoHeld *h, int i, const char *kind, char *out, size_t n);

/* The status's lists: the worst frames "<stage>@<tick>#<frame>:<score>/<own>"
   (own "-" not seen; ":saved" once written) and the moments
   "<stage>@<tick>:<pending|missed|refused>" or "<stage>@<tick>#<frame>:<held|saved>",
   joined by ',' ("" none) */
void ico_held_worst_words(const IcoHeld *h, char *out, size_t n);
void ico_held_at_words(const IcoHeld *h, char *out, size_t n);
/* the frames held now (bytes not yet written) */
int ico_held_count(const IcoHeld *h);

#endif /* ICO_PLATFORM_BENCH_HELD_H */
