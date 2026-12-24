/*
 * port/game/capsule.h
 *
 * The replay capsule (docs/port/REPLAY_CAPSULE.md): a save state taken at a
 * pause the game already makes (the anchor), the pad inputs the game read
 * from that tick on, and a manifest, so the owner can put a report's game
 * back to the anchor and play the same inputs again.
 *
 * Where the anchor is taken (state_host.c, at the host loop's quiescent
 * point, never on a timer in play):
 *   - a stage change: the first poll after stage_no changed at which every
 *     load condition holds (no stage switch, the drive idle, no card
 *     command, no movie: ico_state_conditions without the pause rule), so
 *     the room has loaded and its first ticks are starting;
 *   - a card save: the poll at which the disc's save-complete layout
 *     appears (the couch's menu is up).
 * A stage change sooner than ICO_CAPSULE_MIN_GAP_MS after the last anchor
 * is skipped (the inputs since that anchor cover it); a card save is never
 * skipped for the gap.  A trigger waits at most ICO_CAPSULE_WAIT_POLLS
 * polls for its conditions, then is dropped with a line.
 *
 * This file holds the decisions and the texts, no game and no files:
 * capsule_test drives it.
 */
#ifndef ICO_PORT_GAME_CAPSULE_H
#define ICO_PORT_GAME_CAPSULE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ICO_CAPSULE_MIN_GAP_MS 60000.0 /* a stage change's anchor at most once a minute */
#define ICO_CAPSULE_WAIT_POLLS 1800    /* 30 s of vsyncs at 60 a second */

typedef enum IcoCapsuleWhy {
    ICO_CAPSULE_NONE = 0,
    ICO_CAPSULE_STAGE, /* a stage change */
    ICO_CAPSULE_SAVE   /* a card save completed */
} IcoCapsuleWhy;

/* What one poll sees (state_host.c samples it). */
typedef struct IcoCapsuleSeen {
    int on;           /* save states on (ico_state_available) */
    int stage;        /* stage_no */
    int stage_title;  /* the disc's title stage: no anchor at or before it */
    int layout;       /* current_layout_id */
    int layout_saved; /* the disc's save-complete layout (region.h layout_save_complete) */
    int conds_ok;     /* ico_state_conditions(c, 0) == ICO_STATE_OK */
    int writer_free;  /* no state write in flight, no slot save waiting for its picture */
    double now_ms;    /* a monotonic clock */
} IcoCapsuleSeen;

typedef struct IcoCapsuleSched {
    int started; /* the first poll seen */
    int last_stage, last_layout;
    IcoCapsuleWhy pending;
    unsigned waited; /* polls the pending trigger has waited */
    int have_anchor;
    double last_ms; /* the last anchor's time */
    unsigned taken, skipped_gap, dropped;
} IcoCapsuleSched;

void ico_capsule_sched_reset(IcoCapsuleSched *s);
/* One poll: the trigger to take an anchor for now (and the caller takes it,
   then calls ico_capsule_taken), or ICO_CAPSULE_NONE.  *dropped set to the
   trigger given up this poll (its wait ran out), else NONE. */
IcoCapsuleWhy ico_capsule_step(IcoCapsuleSched *s, const IcoCapsuleSeen *in,
                               IcoCapsuleWhy *dropped);
void ico_capsule_taken(IcoCapsuleSched *s, double now_ms);
const char *ico_capsule_why_name(IcoCapsuleWhy w);

/* The anchor's manifest (anchor.txt beside anchor.ics). */
typedef struct IcoCapsuleManifest {
    const char *commit;   /* ICO_BUILD_COMMIT */
    const char *build_id; /* the build id in hex */
    const char *platform; /* ico_state_platform_tag */
    const char *slug;     /* the disc's region slug */
    const char *disc_id;  /* "SCUS-97113" */
    int stage;
    unsigned tick; /* the Main tick the state holds */
    unsigned vsync;
    IcoCapsuleWhy why;
    long long saved_at;        /* time(NULL) */
    double copy_ms;            /* on the host loop's thread */
    double syms_ms;            /* on the writer thread, the game going on */
    int copy_reused;           /* the copy went into the last anchor's buffers */
    int syms_built;            /* the symbols record is built (syms_ms is its time): at the write */
    const char *keys;          /* the simulation keys, "key=value\n" (the state header's) */
    const char *inputs_header; /* the pad recording's header lines, NULL none */
    int no_state;              /* the platform keeps no anchor state (ico_capsule_keeps_state) */
    int no_inputs;             /* no inputs: the pad recording is off ([dev] input_record) */
} IcoCapsuleManifest;

/* The manifest text: identity, the anchor, the settings that must match,
   and the replay's steps; the length (snprintf's: past cap when cut). */
int ico_capsule_manifest_text(char *out, size_t cap, const IcoCapsuleManifest *m);

/* 1 when the platform (state_file.h ico_state_platform_tag) keeps an
   anchor state: the desktops.  On the phones ("android-*", "ios-*") no
   anchor state is taken: its copy (about 264 ms on the host loop's thread
   on a phone, about 54 MB held) would pause the game at every stage change
   and add that memory; the capsule there is the manifest, the inputs and
   the journal.  The one place this rule lives. */
int ico_capsule_keeps_state(const char *platform_tag);

/* The anchor a report describes (state_host.c keeps one; any thread may
   read it at a crash, with no lock): its set of files, what it was taken
   at, and where its state is.  A new anchor's copy goes into the held
   buffers, so while it runs the anchor before is no longer held but is
   still the one described: its set, cause, stage and tick change only
   once the copy is done (ico_capsule_slot_taken), never before.  The
   switch to the new anchor (its inputs file begun, the fields moved) runs
   between ico_capsule_slot_change_begin and _end; a report's reads of the
   slot (and of the inputs' status) between ico_capsule_slot_read_begin and
   _end are told when they may mix the two anchors (the switch was under
   way, or happened during the reads): the report then says its pairing is
   not certain. */
typedef struct IcoCapsuleSlot {
    unsigned gen; /* __atomic: odd while the described anchor changes */
    unsigned n;   /* anchors taken this run */
    int set;      /* the described anchor's set of files: 0 a, 1 b */
    IcoCapsuleWhy why;
    int stage;
    unsigned tick;
    int held;      /* its copy is in memory */
    int replacing; /* a newer anchor's copy is going into its buffers */
    int writing;   /* its state's write is in flight */
    int written;   /* its state is in its set's .ics */
    int released;  /* not held: 1 the system was low on memory, 2 a newer copy failed */
} IcoCapsuleSlot;

/* The switch to a new anchor starts (gen odd) and ends (gen even): the
   writer's (the host loop's thread) only. */
void ico_capsule_slot_change_begin(IcoCapsuleSlot *s);
void ico_capsule_slot_change_end(IcoCapsuleSlot *s);
/* A report's reads of the slot (any thread, no lock, no wait: the crash
   path calls them): _begin before them, its count to _end after them,
   which gives 1 when they are one anchor's and 0 when they may mix two (a
   switch under way or made between; the writer may be the thread that
   crashed, so it is never waited for: the caller may try again a few
   times and then says so). */
unsigned ico_capsule_slot_read_begin(const IcoCapsuleSlot *s);
int ico_capsule_slot_read_end(const IcoCapsuleSlot *s, unsigned begun);

/* The set a new anchor goes into: the one the described anchor is not in. */
int ico_capsule_slot_next_set(const IcoCapsuleSlot *s);
/* A newer anchor's copy starts over the held buffers. */
void ico_capsule_slot_replacing(IcoCapsuleSlot *s);
/* It is done: the new anchor is the one described (keeps_state 0: a
   phone, no state held). */
void ico_capsule_slot_taken(IcoCapsuleSlot *s, IcoCapsuleWhy why, int stage, unsigned tick,
                            int keeps_state);
/* It failed: the buffers are gone; the anchor before is still described,
   with no state. */
void ico_capsule_slot_copy_failed(IcoCapsuleSlot *s);
/* The held copy freed (the system is low on memory). */
void ico_capsule_slot_released(IcoCapsuleSlot *s);
/* The report's words for the described anchor's state. */
const char *ico_capsule_slot_state_words(const IcoCapsuleSlot *s, int keeps_state);

/* A held anchor section's buffer for n bytes (state_host.c copy_live):
   *p itself when its capacity *cap is at least n, so the next anchor's copy
   goes into the pages the last one touched (no allocation and no
   first-touch page faults, which are most of a fresh 54 MB copy's time);
   else *p is freed and a new buffer of n bytes made (*cap = n).  NULL when
   memory ran out (*p NULL, *cap 0). */
void *ico_capsule_buf(void **p, uint64_t *cap, size_t n);

/* The held copy's `count` buffers made before the first anchor needs them,
   n[i] bytes each (0: none), their pages touched: with src[i] copied from
   there, so the source's pages are read for the first time here too, else
   filled with 0.  A buffer that memory runs out for stays NULL (the first
   copy asks again).  Returns the bytes made ready. */
uint64_t ico_capsule_reserve(void **p, uint64_t *cap, const void *const *src, const size_t *n,
                             int count);

/* The [dev] tick at which the replay loads the anchor: early in the run,
   and before the anchor's own tick (a load puts the tick back to it, and
   the inputs start there).  0 when the anchor's tick is too early. */
unsigned ico_capsule_load_tick(unsigned anchor_tick);

/* The anchors' cost for the window's 10 s line: each anchor's copy on the
   host loop's thread is noted; the line takes the block's
   count, total, longest and its stage, then starts again.  Any thread
   (atomics). */
void ico_capsule_cost_note(double ms, unsigned long long bytes, int stage);
/* "capsule: N anchors in the block, X ms on the host loop's thread (the
   longest Y ms at stage S), Z MB held": the length, 0 when the block had
   none (out untouched then). */
int ico_capsule_cost_line(char *out, size_t cap);

/* The low-memory signal (Android's onLowMemory, window_host.c's lifecycle
   step; any thread): the anchor held in memory is released at the next
   poll (state_host.c), and so are a save's buffers made ahead
   (state_ready.h). */
void ico_state_anchor_low_memory(void);
/* A report is being made in the running session (Settings > Save a picture
   for a bug report, F12, an rc build's Share a bug report; any thread): the
   anchor held in memory is written to its set's .ics at the next poll. */
void ico_state_anchor_write(const char *why);
/* 1 while a write asked for is waiting or in flight (Share waits for it). */
int ico_state_anchor_busy(void);

#ifdef __cplusplus
}
#endif

#endif /* ICO_PORT_GAME_CAPSULE_H */
