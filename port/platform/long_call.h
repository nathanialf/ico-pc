/*
 * port/platform/long_call.h
 *
 * The renderer's single calls that took far longer than they usually do, and
 * the swap's time with the window selected and not (docs/port/DISPLAY_STATS.md,
 * "A long call and a window not selected"):
 *
 *   window: long call: the swap 912.4 ms (typical 0.6, over 100.0; replay
 *     5120), with the window selected; the last window event: system theme
 *     changed, 0.31 s before it; the game thread meanwhile: 54 steps, 870 ms
 *     in them (longest 41.0), 2 ms in the window's events, 40 ms between; the
 *     replay's own work: 3 textures and 412 KB uploaded, 1 pipelines created
 *   window: long calls: 4 in the block, 3 written: the swap 3 (longest 912.4
 *     ms), the fence wait 1 (longest 140.2 ms)
 *   window: not selected for 6.2 s of the block's 10.0 s (covered 0.0,
 *     minimised 0.0, hidden 0.0): the swap while selected 210 calls, 0.4 ms
 *     average, longest 3.1; while not 118 calls, 50.9 ms average, longest
 *     52.0, 117 of them SDL's whole 50 ms wait for the compositor
 *
 * The limit comes from the run: LONG_CALL_TIMES times the median of the last
 * LONG_CALL_KEPT calls of the same kind (the swap's kept apart for a window
 * selected and not), never under LONG_CALL_REFRESHES of the display's
 * refreshes (a shorter one is no freeze a player sees).  A kind is judged
 * from LONG_CALL_FIRST calls on.
 *
 * SDL's wait (SDL 3.4, SDL_waylandopengles.c Wayland_GLES_SwapWindow): with
 * a swap interval, on Wayland, SDL waits at most a twentieth of a second for
 * the compositor's frame callback and then swaps without it, so a swap of
 * 50 ms is a compositor that asked for no picture, not the driver.
 *
 * Pure C with no clock: every time is given, ms on one clock
 * (ico_thread_now_ms).  One thread.  No allocation; a call under the
 * refreshes' floor costs one store.
 */
#ifndef ICO_PLATFORM_LONG_CALL_H
#define ICO_PLATFORM_LONG_CALL_H

#include <stdbool.h>
#include <stddef.h>

typedef enum LongCallKind {
    LONG_CALL_SWAP,     /* the driver's present call (OpenGL: SDL_GL_SwapWindow) */
    LONG_CALL_PRESENT,  /* the present outside that call (OpenGL: the last blit) */
    LONG_CALL_ACQUIRE,  /* the window's image */
    LONG_CALL_FENCE,    /* the picture's slot: the GPU done with an earlier picture */
    LONG_CALL_READBACK, /* reading the GPU's memory */
    LONG_CALL_UPLOAD,   /* textures and buffers handed over */
    LONG_CALL_WALK,     /* the draws recorded, the pipelines they needed made */
    LONG_CALL_SUBMIT,   /* the lists handed to the driver */
    LONG_CALL_KINDS
} LongCallKind;

/* the window's state, bits */
#define LONG_CALL_SELECTED 1u
#define LONG_CALL_COVERED 2u
#define LONG_CALL_MINIMISED 4u
#define LONG_CALL_HIDDEN 8u

#define LONG_CALL_KEPT 64
#define LONG_CALL_FIRST 16
#define LONG_CALL_TIMES 5.0
#define LONG_CALL_REFRESHES 6.0
#define LONG_CALL_LINES 3 /* a block */
#define LONG_CALL_EVENTS 32
#define LONG_CALL_SPANS 256
/* SDL's wait: a swap this long and no longer */
#define LONG_CALL_SDL_WAIT_MS 50.0
#define LONG_CALL_SDL_WAIT_SLACK_MS 6.0

typedef enum LongCallSpan { LONG_CALL_STEP, LONG_CALL_EVENTS_PUMP } LongCallSpan;

typedef struct LongCallTimes {
    float ms[LONG_CALL_KEPT];
    unsigned n; /* every call of the run */
} LongCallTimes;

typedef struct LongCallSwaps {
    unsigned n, sdlWait;
    double sum, longest;
} LongCallSwaps;

typedef struct LongCalls {
    /* the usual times: the swap's with the window not selected at the end */
    LongCallTimes times[LONG_CALL_KINDS + 1];

    /* the window's events, the newest at (events - 1) % LONG_CALL_EVENTS; the
       names are string literals; state the window's after it */
    struct {
        double at;
        unsigned state;
        const char *name;
    } event[LONG_CALL_EVENTS];

    unsigned events;

    struct {
        double t0, t1;
        LongCallSpan what;
    } span[LONG_CALL_SPANS]; /* the game thread's, the newest at (spans - 1) % LONG_CALL_SPANS */

    unsigned spans;

    /* the block's */
    double blockAt;                        /* its start; 0 not begun */
    double stateAt;                        /* the state's time counted up to here */
    double offMs, coveredMs, minMs, hidMs; /* not selected, covered, minimised, hidden */
    LongCallSwaps swap[2];                 /* [1] selected */
    unsigned longN[LONG_CALL_KINDS], written;
    double longMax[LONG_CALL_KINDS];
} LongCalls;

/* A call judged long */
typedef struct LongCall {
    LongCallKind kind;
    double ms, endMs, typicalMs, limitMs;
    unsigned state; /* the window's as it began */
} LongCall;

/* A window event at `now` and the window's state after it; name NULL: the
   state alone, taken when it differs (the first call begins the block) */
void long_call_event(LongCalls *c, double now, unsigned state, const char *name);
/* The state at a time (the newest event's at or before it; selected before
   the first) */
unsigned long_call_state_at(const LongCalls *c, double at);
/* A span of the game thread */
void long_call_span(LongCalls *c, LongCallSpan what, double t0, double t1);
/* A call of ms that ended at endMs; refreshMs the display's refresh.  True
   when it is long: *out is it, and the block counts it; *line: it may have a
   line of its own (the block's first LONG_CALL_LINES) */
bool long_call_add(LongCalls *c, LongCallKind kind, double ms, double endMs, double refreshMs,
                   LongCall *out, bool *line);
/* The kind's usual time (the median of the kept), -1 under LONG_CALL_FIRST */
double long_call_typical(const LongCalls *c, LongCallKind kind, bool selected);

/* A present's calls in their order: `split` is RdPerfRecord.presentSplit (0 not
   timed apart, 1 and 3 with the driver's call, 2 no driver call made), msAfter
   the time from each one's end to the present's.  Their count, 0 to 2. */
int long_call_present(unsigned split, double presentMs, double callMs, LongCallKind kind[2],
                      double ms[2], double msAfter[2]);

/* The texts, without "window: "; each returns the length, 0 for nothing */
int long_call_text(const LongCalls *c, const LongCall *l, unsigned replay, char *buf, size_t size);
int long_call_block_text(const LongCalls *c, char *buf, size_t size);
int long_call_focus_text(LongCalls *c, double now, bool sdlWaits, char *buf, size_t size);
/* The next block begins */
void long_call_block_end(LongCalls *c, double now);

#endif
