/* rd_pp_judge.h: the VU pre-pass timed in play, where nobody can say before
 * the game runs whether it pays (issue 243; docs/port/PIPELINES.md, "The
 * pre-pass timed in play").
 *
 * The pre-pass (rd_replay_vu.c rd__vu_prepass) evaluates each vertex and
 * triangle once and costs passes and copies of its own; without it every
 * triangle evaluates its three corners three times.  The picture is the same
 * either way.  Which is quicker is the device's: behind a virtual graphics
 * device (RhiLimits.firstDrawCompiles: Mesa's virgl, ChromeOS's Linux) the
 * copies may wait for the other side of the machine and the chip there is
 * not known, so the game times both while it is played and keeps the quicker.
 * It starts without the pre-pass there (rd_pp_init startOff): the form whose
 * worst case is known.  An Intel chip behind virgl took 99.8 of a picture's
 * 118.0 ms of GPU for the pre-pass alone, about 7 pictures a second, against
 * about 21 ms a picture without it, so waiting for an answer with it on is
 * not a price a player should pay.
 *
 * The judge, pure (no GPU, no clock, no renderer state: fed by
 * rd_pp_judge_run.c, tested by test/rd_pp_judge_test.c), beside the attempts'
 * judge of rd_ab.h, whose rule (no difference: off, one answer a run) is not
 * this one's:
 *   - no trial where the device gives no GPU times (rd_pp_judge_run.c);
 *   - a trial starts RD_PP_START_MS into a stage's scenery (play, a cutscene
 *     or the title's scene; not a menu, a movie, nor right after a save state
 *     was loaded: rd_pp_scenery, rd_pp_break), once in a stage, a further one
 *     at least RD_PP_GAP_MS after the last answer, at most RD_PP_TRIALS a
 *     renderer.  The first RD_PP_TRIALS cut short on a renderer are not among
 *     them, those after that are (said once), so at most twice RD_PP_TRIALS
 *     begin; a stage has at most RD_PP_CUTS cut short, however often it is
 *     come back to.  So
 *     a dearer form cannot come back at every change of scene, and a player who
 *     goes on quickly still has a trial in the next new stage.  At most half of
 *     RD_PP_GIVE_UP pictures a trial have it, and 24 before the clear answer
 *     where the triangles hold steady;
 *   - its pictures go in spans of RD_PP_SPAN: with it, without, without, with
 *     (a drift of the content cancels).  A span's first picture is not
 *     counted: it waits for the picture of the other form before it.  A span's cost is the
 *     median of its other pictures' (rd_pp_cost: the larger of the GPU's work
 *     and the render thread's), so one picture held up by an upload says
 *     nothing;
 *   - two spans in a row are a pair, compared when their triangles are within
 *     RD_PP_WORK_TOL;
 *   - a clear answer: at RD_PP_CLEAR_PAIRS pairs, each of them at least
 *     RD_PP_CLEAR the same way: the trial ends there, and no other stage is
 *     timed on this renderer (the dearer form's pictures are the slow ones, and
 *     a difference of that size is the device's, not a stage's);
 *   - else the answer: at RD_PP_EARLY pairs all one way, the median pair at least
 *     RD_PP_GAIN that way; else at RD_PP_PAIRS pairs, the median at least
 *     RD_PP_GAIN and RD_PP_FAVOUR of them that way; else the form in force
 *     stays.  It holds from there on, in later stages until their own;
 *   - no answer (the stage or the scenery ended, a save state was loaded, too
 *     few pictures of RD_PP_GIVE_UP could be compared): the form in force
 *     stays;
 *   - rd_pp_stop (a device loss, or the GPU's own sign of a hang): no trial any
 *     more, the form in force stays.  A renderer made again (rd_pp_forget) is
 *     timed anew, but after a device loss.
 * The lines (rd_pp_take_line; "rd: " added by the renderer):
 *   VU pre-pass timed in play, stage 10: 8 pairs (all one way: the early
 *     answer), a picture with it 31.2 ms (GPU 31.2, render thread 25.0),
 *     without it 27.0 ms (GPU 27.0, render thread 24.0); the median pair
 *     15.6 % dearer with it, 8 of 8 dearer, 0 left out: it stays off
 *   VU pre-pass timed in play, stage 10: pictures a second: in the trial 5.0
 *     with it, 6.2 without it; in the 30 s after the answer 6.2 (off)
 *   VU pre-pass timed in play, stage 10: a trial begins (it is off)
 *   VU pre-pass timed in play, stage 10: 16 pairs, ...: no clear difference
 *     (5 % and 13 of 16 one way are asked): it stays off
 *   VU pre-pass timed in play, stage 10: no answer (the scenery ended, 3
 *     pairs, 0 left out): it stays off */
#ifndef PORT_RENDER_RD_PP_JUDGE_H
#define PORT_RENDER_RD_PP_JUDGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RD_PP_START_MS 2000.0 /* a trial's start into a stage's scenery (as RD_AB_START_MS) */
#define RD_PP_GAP_MS 60000.0  /* from an answer to the next trial, in another stage */
#define RD_PP_TRIALS 8u       /* trials a renderer at most, its first 8 cut short apart */
#define RD_PP_CUTS 2u         /* trials cut short a stage at most */
#define RD_PP_STAGE_IDS 256   /* the stages' numbers under it (the game's end at 105) */
#define RD_PP_SPAN 4u         /* pictures a span, the first not counted */
#define RD_PP_SPAN_LEAST 2u   /* counted pictures a span must have */
#define RD_PP_WORK_TOL 0.10   /* a pair's triangles within 10 % of the larger */
#define RD_PP_GAIN 0.05       /* the least gain that changes the form (ln: about 5 %) */
#define RD_PP_CLEAR_PAIRS 4u  /* the clear answer's pairs: a whole turn of the spans, twice */
#define RD_PP_CLEAR 0.405     /* each of them at least this far apart (ln 1.5) */
#define RD_PP_EARLY 8u        /* the early answer's pairs (all one way) */
#define RD_PP_PAIRS 16u       /* the answer's pairs */
#define RD_PP_FAVOUR 13u      /* of RD_PP_PAIRS, those that must agree */
#define RD_PP_GIVE_UP 320u    /* a trial's pictures at most */

#define RD_PP_RATE_AFTER_MS 30000.0 /* the pictures a second after an answer, in its scenery */

#define RD_PP_STAGES 16 /* stages' answers kept (RD_PP_TRIALS keeps it under) */
#define RD_PP_LINES 4
#define RD_PP_LINE 480

/* what a replay was recorded under (kept in its record) */
typedef struct RdPpTag {
    uint32_t trial, seq; /* the trial's serial (0 none), its place in it */
    int32_t stage;
    uint16_t epoch; /* the renderer it was drawn by (rd_pp_forget moves it) */
    uint8_t off;    /* drawn without the pre-pass */
} RdPpTag;

/* a replay's figures, read back */
typedef struct RdPpIn {
    RdPpTag tag;
    bool counted; /* its GPU work measured, work for the pre-pass in it, every pipeline made */
    double gpuMs; /* the scene's GPU work (rd_ab.h rd_ab_scene_ms) */
    double cpuMs; /* the render thread's own (its waits on the display out) */
    double tris;  /* the VU triangles */
} RdPpIn;

typedef struct RdPpSpan {
    uint32_t n, index; /* counted pictures; the span's place in the trial */
    bool open;
    double cost[RD_PP_SPAN], gpu[RD_PP_SPAN], cpu[RD_PP_SPAN], tris;
} RdPpSpan;

#define RD_PP_WHY 96

typedef struct RdPpJudge {
    bool off;      /* the form in force: without the pre-pass */
    bool startOff; /* the form a renderer begins with */
    int32_t from;  /* the stage of the answer in force, -1 none yet */
    int32_t stage; /* the replays' (-1 none yet) */
    double stageMs, answerMs;
    bool scenery, stopped, answered, capSaid;
    bool lost;    /* stopped by a device loss: a renderer made again too */
    bool settled; /* a clear answer: no other stage is timed on this renderer */
    bool tied;    /* a trial found no clear difference, and none has an answer */
    char stopWhy[RD_PP_WHY];
    uint16_t epoch;
    uint32_t serial, trials, cuts; /* cuts: the trials cut short and given back */

    struct {
        int32_t stage;
        bool off, answered; /* timed; with an answer, not only given up */
    } mem[RD_PP_STAGES];

    int nMem;
    uint8_t cut[RD_PP_STAGE_IDS]; /* the trials cut short in each stage */

    struct {
        bool active;
        int32_t stage;
        uint32_t serial, seq, pairs, dropped;
        RdPpSpan span;
        /* the even span waiting for its pair */
        bool have;
        uint32_t haveIndex;
        double r[RD_PP_PAIRS];
        double pend[4];              /* cost, gpu, cpu, triangles */
        double v[2][3][RD_PP_PAIRS]; /* [without][cost, gpu, cpu] */
    } t;

    /* the pictures a second the player sees: in the trial by form, [1] without
       the pre-pass; after the answer in the same stage's scenery */
    struct {
        double ms[2], atMs, afterMs;
        uint32_t n[2], afterN;
        bool open, after; /* the last picture is one to count */
        int off;
        int32_t stage;
    } rate;

    char lines[RD_PP_LINES][RD_PP_LINE];
    int lineHead, lineN;
} RdPpJudge;

/* startOff: without the pre-pass until an answer says otherwise */
void rd_pp_init(RdPpJudge *j, bool startOff);
/* a picture's cost: the larger of its GPU work and the render thread's, the
   two that run side by side */
double rd_pp_cost(double gpuMs, double cpuMs);
/* whether the pre-pass is to be timed on a device at all: it is on, the
   device compiles behind a virtual one (what tells that nobody knows which
   form is quicker), nothing asked for it by name.  (Its self-test passed then,
   or it is off; a virtual device's translation may leave a level at a few bytes
   between the forms there, as the self-test allows: the forms are exchanged
   all the same) */
bool rd_pp_wanted(bool prepassOn, bool virtualDevice, bool forced);
/* the title's scene, timed as play is: the title's stage outside the menus that
   cover it.  The camera's flight over the castle is 3D work like a stage's, and
   whoever stays there plays nothing else; the logos and the movie of that stage
   have no work for the pre-pass, so none of their pictures begins a trial */
bool rd_pp_title_scene(bool menu, int stage, int titleStage);
/* whether a trial may still come in the stage now, or runs */
bool rd_pp_may_time(const RdPpJudge *j);
/* whether a picture may still come with it: a trial in this stage or a later
   one on this renderer, an answer in force or kept */
bool rd_pp_may_on(const RdPpJudge *j);
/* a replay begins: its form and its tag.  ready: a trial may begin now (work
   for the pre-pass, both forms' pipelines made, no other attempt on trial) */
RdPpTag rd_pp_begin(RdPpJudge *j, int32_t stage, double nowMs, bool keep, bool ready);
/* why no trial runs now, in words (one runs: "being timed"); ready as above */
const char *rd_pp_why_none(const RdPpJudge *j, double nowMs, bool ready);
void rd_pp_collect(RdPpJudge *j, const RdPpIn *in);
/* game scenery now (rd_ab.h rd_ab_scenery_of), or the title's scene */
void rd_pp_scenery(RdPpJudge *j, bool scenery, double nowMs);
/* the pictures jump (a save state loaded): a trial ends with no answer, the
   next one RD_PP_START_MS from here */
void rd_pp_break(RdPpJudge *j, const char *why, double nowMs);
/* the renderer made again: every answer forgotten, the start's form, and timed
   anew unless the device was lost */
void rd_pp_forget(RdPpJudge *j, bool startOff);
/* no trial any more on this renderer (why: the log's words); lost: the device
   was, so on none made later either */
void rd_pp_stop(RdPpJudge *j, const char *why, bool lost);

/* what a player is told of it (rd.h rd_scene_way) */
typedef enum RdPpWay {
    RD_PP_WAY_NONE = 0,     /* not timed on this device: nothing to tell */
    RD_PP_WAY_OFF_UNTIMED,  /* without it, no answer yet */
    RD_PP_WAY_OFF_MEASURED, /* without it, the quicker of the two */
    RD_PP_WAY_ON_MEASURED,  /* with it, the quicker of the two */
    RD_PP_WAY_OFF_SAME,     /* without it, timed: no clear difference */
    RD_PP_WAY_OFF_NEVER,    /* without it, no answer, and no trial any more */
} RdPpWay;

RdPpWay rd_pp_way(const RdPpJudge *j);
bool rd_pp_take_line(RdPpJudge *j, char *out, size_t cap);

/* The 10 s line: each form's pictures apart, so one log says what the
 * pre-pass costs and what the draws cost without it */
typedef struct RdPpBlock {
    uint32_t n[2]; /* [without]; timed pictures with work for the pre-pass */
    double gpu[2], cpu[2], pre[2], vertices[2], slots[2], tris[2];
} RdPpBlock;

void rd_pp_block_add(RdPpBlock *b, bool off, double gpuMs, double cpuMs, double preMs,
                     double vertices, double slots, double tris);
/* "VU pre-pass in play: off (stage 10's answer); 10 s: with it 8 pictures:
   GPU 31.2 ms, of it the pre-pass 8.1 (2.1k vertices, 9.4k triangle slots),
   render thread 25.0 ms, 32.0k triangles; without it 230: ..." */
size_t rd_pp_block_text(const RdPpBlock *b, const RdPpJudge *j, char *out, size_t cap);

#endif
