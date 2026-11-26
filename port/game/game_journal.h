/*
 * port/game/game_journal.h
 *
 * The game journal: what happened in the game, one log line an event, and
 * the gameplay values in effect with where each came from
 * (docs/port/GAME_JOURNAL.md has every line's form).  Observation only:
 * nothing here writes game memory or calls a game function that does.
 *
 * Two halves.  game_journal.c (this header's first part, in ico_options)
 * names no game symbol: it takes one sample a Main tick (IcoJnSample) and
 * the tick's signals (ico_gamestate.h's events), keeps the capture, fight
 * and fall trackers, writes the lines and keeps the last ones for the
 * report (game-journal.txt, port/platform/report.h).  game_journal_live.c
 * (the second part) is built with the game's headers into the program: it
 * reads the game's objects into a sample at the end of gamestate.c's
 * ico_gs_tick (host loop thread, every game thread parked) and calls the
 * first part.
 *
 * Every line starts
 *
 *     journal: tick <Main tick> stage <stage_no> "<stage name>": <event> ...
 *
 * and the event word is one of: stage, capture, capture end, fight, fight
 * end, fall, down, death, save, checkpoint, load, state load, new game,
 * game over, ending, movie, cutscene, weapon, values, value, journal full.
 *
 * Cost: one sample a Main tick (30 a second): a dozen pointer reads, the
 * enemies' kind list (at most ICO_JN_SHADOWS objects) and a few float
 * operations; no allocation, no I/O unless a line is written.  Size: each
 * kind of line has a budget a run (ICO_JN_BUDGET_*), past it every 100th
 * is written; the report keeps the last ICO_JN_RING lines of at most
 * ICO_JN_RING_LINE bytes each in a static ring.
 */
#ifndef ICO_PORT_GAME_JOURNAL_H
#define ICO_PORT_GAME_JOURNAL_H

#include <stddef.h>

#include "../include/ico_gamestate.h" /* ICO_GS_EV_*: the tick's signals */

#ifdef __cplusplus
extern "C" {
#endif

/* active Shadows a sample lists (the game's enemy kind list, kind 4) */
#define ICO_JN_SHADOWS 32
/* lines the report keeps, and the bytes kept of each */
#define ICO_JN_RING 160
#define ICO_JN_RING_LINE 480
/* the longest line written (the log's own line limit is 1024) */
#define ICO_JN_LINE 960

/* one active Shadow: its object (identity only, never followed) and label */
typedef struct IcoJnShadow {
    const void *id;
    int label;
} IcoJnShadow;

/* One Main tick of the game as game_journal_live.c reads it.  Positions are
   the objects' root positions in world units (x, y up, z). */
typedef struct IcoJnSample {
    int valid;              /* the game's globals read (the title and loads too) */
    unsigned int tick;      /* the Main tick (trace_host.h ico_host_main_ticks) */
    int stage;              /* stage_no */
    const char *stage_name; /* the game's stageData name, NULL unknown */
    int tick_hz;            /* Main ticks a second (ico_gs_tick_hz) */
    int gameover;           /* gameover_flag */
    int actors;             /* the boy's object readable (no stage torn down, no movie) */
    int boy_mode;           /* his actMode */
    float boy[3];
    int girl; /* her object on the stage */
    int girl_mode;
    float girl_pos[3];
    /* an enemy (kind 4) holds her: her `carrier` */
    int carried;
    const void *carrier;          /* identity only */
    int c_label;                  /* its layout label */
    int c_mother;                 /* the generator it came from (its label, -1 none) */
    int c_model;                  /* its model id (the enemy table row's model) */
    int c_motion;                 /* the motion it plays (ctrl.motion) */
    int c_brain;                  /* its brain mode (brainModeTable's row: 5 TO_GENE) */
    int c_way_mode;               /* its way follow state: 0 none, 1 search, 2 follow */
    int c_act_mode;               /* its actMode (6: flying, actEnemyFly) */
    unsigned long long c_flags20; /* its flags20 word (bit 0 and bit 9: the after-fly bits) */
    float c_pos[3];
    float c_node[3]; /* the next way node it walks to */
    /* its brain's target when that is a generator (a portal, kind 33) */
    int portal;
    int portal_label;
    float portal_pos[3];
    /* the active Shadows */
    int n_shadows;
    IcoJnShadow shadows[ICO_JN_SHADOWS];
} IcoJnSample;

/* What the values block reads that only the program knows (the live half
   fills it; tests fill it by hand). */
typedef struct IcoJnValuesIn {
    int tick_hz;             /* Main ticks a second */
    int video_hz;            /* 50 or 60: systemStatus[0]'s mode */
    int video_setting;       /* [video] video_mode: -1 not set, 0 60hz, 1 pal50 */
    int fixed_60hz;          /* the disc has no 50 Hz mode */
    const char *tables;      /* "73 rows (27938 records) from SCUS_971.13 ..." */
    const char *enemy_table; /* "the North American disc's own (45 rows ...)" */
} IcoJnValuesIn;

/* The motion kinds a carrier's motion is counted in. */
typedef enum IcoJnMotion {
    ICO_JN_MOT_OTHER = 0,
    ICO_JN_MOT_CARRY_RUN,
    ICO_JN_MOT_CARRY_WALK,
    ICO_JN_MOT_CARRY_FLY,
    ICO_JN_MOT_RUN,  /* walking and running without her */
    ICO_JN_MOT_FLY,  /* flying without her */
    ICO_JN_MOT_DIVE, /* the pit dive (actEnemyKidnapEnd's five SINK motions) */
    ICO_JN_MOT_COUNT
} IcoJnMotion;

/* The kind a Shadow's motion (a motionKind index) is on a disc (its region
   slug), from each disc's motion table: options.h ico_opt_shadow_speed_motion's
   lists and enemy_act.c actEnemyKidnapEnd's SINK ranges. */
IcoJnMotion ico_journal_motion_kind(const char *slug, int motion);
const char *ico_journal_motion_name(IcoJnMotion m);

/* --- the first half (game_journal.c) ------------------------------------- */

/* One Main tick: the sample and the tick's signals (count and argument a
   ICO_GS_EV_* event, as ico_gs_signaled and ico_gs_signal_arg answer). */
void ico_journal_feed(const IcoJnSample *s, const int count[ICO_GS_EV_COUNT],
                      const int arg[ICO_GS_EV_COUNT], const IcoJnValuesIn *v);
/* A save state was loaded: a capture or fight in progress ends ("cut off"),
   the "state load" line and the values block. */
void ico_journal_state_loaded(const IcoJnSample *s, const IcoJnValuesIn *v);
/* The values block's lines into out (each ending in a newline, without the
   journal head); the length (snprintf's: past cap when cut). */
int ico_journal_values_text(char *out, size_t cap, const IcoJnValuesIn *v);
/* The report's game-journal.txt: the last values block and the last
   ICO_JN_RING lines, oldest first; static data and snprintf only (the
   crash path calls it).  The length written (at most cap - 1). */
size_t ico_journal_report_text(char *out, size_t cap);
/* Forgets everything (tests). */
void ico_journal_reset(void);
/* The ring's slot k (k modulo ICO_JN_RING), ICO_JN_RING_LINE bytes (tests:
   a slot another thread is rewriting, its NUL not yet put). */
char *ico_journal__ring_slot(unsigned k);
/* Where the lines go (NULL: stderr, the log); tests. */
void ico_journal_set_sink(void (*fn)(const char *line));
/* Lines written this run, and lines past their kind's budget left out. */
unsigned long ico_journal_lines(void);
unsigned long ico_journal_left_out(void);

/* --- the second half (game_journal_live.c, the program only) ------------- */

/* gamestate.c, at the end of each ico_gs_tick and after ico_gs_rebaseline. */
void ico_journal_live_tick(void);
void ico_journal_live_state_loaded(void);

#ifdef __cplusplus
}
#endif

#endif /* ICO_PORT_GAME_JOURNAL_H */
