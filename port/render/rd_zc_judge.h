/* rd_zc_judge.h: the zero cut's sprite check (rd_zero_cut.h) timed in play
 * and kept only where it pays (docs/port/RENDER_PERF_3.md, "The sprite check
 * timed in play").
 *
 * The check is exact: a particle command it cuts gives the same picture as
 * the command drawn whole.  What it buys is the GPU's fill of the texels it
 * leaves out; what it costs is the render thread's: the check, and the draws
 * more where it splits a command into runs (each a scissor and a draw call,
 * dear where the driver hands every call to another machine).  Which is more
 * is the device's and the room's, so both are timed on the player's own
 * pictures.  The FIX 0 meshes the unit leaves out are not under it: that
 * takes one look at the state and never adds a draw.
 *
 * The judge, pure (no GPU, no clock, no renderer state: fed by
 * rd_zc_judge_run.c, tested by test/rd_zc_judge_test.c):
 *   - a trial begins RD_ZCJ_START_MS into a stage's scenery (play or a
 *     cutscene), once the last RD_ZCJ_READY pictures had particle commands
 *     the check may take, no other thing being timed;
 *   - its pictures go with the check, without, without, with (a drift of the
 *     content cancels); pictures 2k and 2k + 1 are a pair, compared when both
 *     have GPU times and the same work (their sprites within RD_ZCJ_WORK_TOL);
 *   - a picture's cost is the render thread's time in lists 4 to 6 (the check
 *     and those lists' recording) plus the GPU's: those lists' own stamps, or
 *     on a tile-based GPU, whose stamps inside a pass say nothing, the
 *     scene's whole work;
 *   - the answer: at RD_ZCJ_EARLY pairs when all of them say the same; else
 *     at RD_ZCJ_PAIRS: off when the median pair costs more with the check and
 *     RD_ZCJ_FAVOUR of them do, on when it costs less and as many do, else
 *     the arm in force stays;
 *   - an answer holds in its stage and is timed again after RD_ZCJ_AGAIN_MS
 *     of its scenery (a room's smoke comes and goes).  A stage without an
 *     answer takes the arm of the run's last one, the check on before any;
 *   - no answer (the stage or the scenery ended, a save state loaded, too few
 *     pictures of RD_ZCJ_GIVE_UP comparable): the arm stays; timed again
 *     RD_ZCJ_START_MS into the next scenery, after a trial given up
 *     RD_ZCJ_AGAIN_MS later;
 *   - a jump of the GPU's clock spoils its own pictures and nothing else: the
 *     check adds no kind of work a GPU could hang on.  Only a lost device
 *     ends the timing for the run, the arm in force staying;
 *   - a renderer made again forgets every answer.
 * The line (rd_zcj_take_line; "rd: " added by the renderer):
 *   zero cut timed in play, stage 32: 8 pairs (all one way), lists 4-6 with
 *     the sprite check 6.10 ms (render thread 5.80, GPU 0.30), without it
 *     1.20 ms (0.60, 0.60); the median pair 4.90 ms dearer with it, 8 of 8,
 *     1 left out: the check is off here from now on */
#ifndef PORT_RENDER_RD_ZC_JUDGE_H
#define PORT_RENDER_RD_ZC_JUDGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RD_ZCJ_START_MS 2000.0  /* into the scenery (as RD_AB_START_MS: past the fade) */
#define RD_ZCJ_AGAIN_MS 60000.0 /* of scenery from an answer to the next trial in its stage */
#define RD_ZCJ_READY 8u         /* pictures in a row with work before a trial */
#define RD_ZCJ_WORK_TOL 0.10    /* a pair's sprites (as RD_AB_WORK_TOL) */
#define RD_ZCJ_EARLY 8u         /* the early answer's pairs, all one way (as RD_AB_EARLY) */
#define RD_ZCJ_PAIRS 32u        /* the answer's pairs (as RD_AB_PAIRS) */
#define RD_ZCJ_FAVOUR 22u       /* of them, those that must agree (as RD_AB_FAVOUR) */
#define RD_ZCJ_GIVE_UP 320u     /* a trial's pictures at most */
#define RD_ZCJ_STAGES 128u      /* stages with an answer of their own */
#define RD_ZCJ_LINES 4
#define RD_ZCJ_LINE 480

/* what a picture was recorded under (kept in its record) */
typedef struct RdZcjTag {
    uint32_t trial, seq; /* the trial's serial (0 none), its place in it */
    bool off;            /* drawn without the check */
} RdZcjTag;

/* a picture's figures, read back */
typedef struct RdZcjIn {
    RdZcjTag tag;
    bool timed;     /* its GPU times are there */
    double cpuMs;   /* the render thread in lists 4 to 6 */
    double gpuMs;   /* the GPU's (above) */
    double sprites; /* the sprites of the commands the check may take, on either arm */
} RdZcjIn;

typedef struct RdZcJudge {
    bool off;      /* the arm in force */
    bool scenery;  /* now */
    bool stopped;  /* a device was lost */
    int32_t stage; /* -1 none yet */
    double lastMs; /* the picture before's time */
    double inMs;   /* of scenery without a break, in the stage */
    uint32_t serial, answers, trials;

    struct {
        uint8_t set, off; /* an answer, and which */
        double waitMs;    /* of its scenery until it is timed again */
    } at[RD_ZCJ_STAGES];

    struct {
        bool active, have;
        uint32_t seq, pairs, dropped, haveSeq;
        RdZcjIn pend;
        double d[RD_ZCJ_PAIRS]; /* with less without */
        double cpu[2], gpu[2];  /* sums over the pairs, [1] without */
    } t;

    char lines[RD_ZCJ_LINES][RD_ZCJ_LINE];
    int lineHead, lineN;
} RdZcJudge;

void rd_zcj_init(RdZcJudge *j);
/* a picture begins at nowMs in stage: its arm and tag.  ready: a trial may
   begin (RD_ZCJ_READY pictures in a row had work, nothing else is timed);
   keep: a picture shown again, in no trial */
RdZcjTag rd_zcj_begin(RdZcJudge *j, int32_t stage, bool scenery, double nowMs, bool keep,
                      bool ready);
void rd_zcj_collect(RdZcJudge *j, const RdZcjIn *in);
/* the pictures jump (a save state loaded), or the GPU's clock says it was
   reset: a trial ends with no answer; nothing else changes */
void rd_zcj_break(RdZcJudge *j, const char *why);
void rd_zcj_forget(RdZcJudge *j);
void rd_zcj_stop(RdZcJudge *j, const char *why);
bool rd_zcj_take_line(RdZcJudge *j, char *out, size_t cap);
/* the state in one number, for another thread; and its words for the 10 s
   line: "the sprite check timed in play: off in stage 32 (its answer; 3
   answers of 4 trials)"; the length, 0 for a state of 0 */
uint64_t rd_zcj_state(const RdZcJudge *j);
size_t rd_zcj_state_text(uint64_t state, char *out, size_t cap);

/* ---------------------------------------------- the renderer's side
 * (rd_zc_judge_run.c), called by rd_ab_run.c beside the other timings */
struct RdPerfRecord;
/* a replay's record begins: its arm into r.  judged: the timing applies (the
   unit on by itself and ICO_RD_AB unset); busy: another timing runs */
void rd__zcj_begin(struct RdPerfRecord *r, int32_t stage, bool scenery, bool judged, bool busy);
void rd__zcj_end(void);
void rd__zcj_collect(const struct RdPerfRecord *r);
bool rd__zcj_busy(void);
/* the replay being made draws its particle commands without the check */
bool rd__zcj_off(void);
/* a particle command of n sprites the check may take, on either arm */
void rd__zcj_command(uint32_t n);
void rd__zcj_break(const char *why); /* on the thread that replays */
void rd__zcj_jump(void);             /* a save state was loaded (any thread) */
void rd__zcj_renderer(void);         /* a renderer made again */
void rd__zcj_stop(const char *why);  /* the device was lost */
/* the state for the 10 s line, "" where the timing does not apply (any thread) */
size_t rd__zcj_state(char *out, size_t cap);

#endif
