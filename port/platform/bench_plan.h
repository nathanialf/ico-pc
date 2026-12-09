/*
 * port/platform/bench_plan.h
 *
 * The rc-only bench's pure parts (window_bench.h is the window's side,
 * port/render/rd_bench.h the renderer's, port/render/rd_bench_run.h the
 * loop that runs one kept frame): which pictures of the opening are kept,
 * the order the variants run in, the statistics over the timed replays and
 * the lines and CSV rows they make.  Pure C (no SDL, no renderer), tested
 * by bench_plan_test.  Compiled into the program only with ICO_RC_TOOLS on
 * Android (the root CMakeLists.txt's "if(ICO_RC_TOOLS AND ANDROID)" block,
 * tools/check_rc_text.py checks it), and into rd_replay_tool and the tests.
 *
 * The schedule.  Variant 0 is the baseline (the frame as drawn); 1 .. m
 * are the others.  Each of R rounds runs every other variant once, in the
 * order 1 .. m turned by o_r = r m / R (integer division) places: o_r + 1,
 * ..., m, 1, ..., o_r.  A round begins and ends with a baseline block and
 * holds one more after every `every` variants (not after its last), so each
 * variant's block lies between two baseline blocks of its own round.  A
 * block is W warm-up replays (not timed: the variant's pipelines, its
 * uploads and the frames in flight of the block before) then K timed ones.
 *
 * The statistics.  A quantile is type 7 (linear between the order
 * statistics: h = (n - 1) p, x[floor h] + (h - floor h) (x[floor h + 1] -
 * x[floor h])).  A variant's picture time is the median and quartiles of
 * its timed replays over all rounds; its delta is the mean over rounds of
 * (its block's median - the mean of the medians of the nearest baseline
 * blocks before and after it in that round with a sample; one side alone
 * when the other has none), so a drift slower than a block cancels.  A
 * part's saving is minus its delta.  The baseline's drift is the spread of
 * its blocks' medians over the frame's run.
 *
 * The paired schedule (ico_bench_schedule_pairs, the window's): each row in
 * turn beside its own baseline halves, ABBA; a row's paired differences are
 * its timed replays less its alternation's baseline half's at the same place,
 * their median and quartiles its paired time, each alternation's median the
 * range the noise flag reads; the check counters (the passes, draws, MB
 * loaded and stored, pass area) are differenced the same way, and a row that
 * leaves work out is flagged where they or its time rise (ICO_BENCH_FLAG_*).
 */
#ifndef ICO_PLATFORM_BENCH_PLAN_H
#define ICO_PLATFORM_BENCH_PLAN_H

#include <stddef.h>
#include <stdint.h>

/* the baseline included (the candidates with the floor's and the adreno rows reach 128) */
#define ICO_BENCH_VARIANTS 160
/* a row's name, its terminator included: the longest (rd_nodual_bench.c's leanold row) is 178
   characters; a name the buffer cut lost its own line (the tests find a row by its whole name) */
#define ICO_BENCH_NAME_MAX 192
#define ICO_BENCH_ROUNDS 3
#define ICO_BENCH_K_MAX 16
/* the run's numbers in the window (rd_replay_tool takes its own) */
#define ICO_BENCH_W 3
#define ICO_BENCH_K 10
#define ICO_BENCH_K_LEAST 5
#define ICO_BENCH_R 2
#define ICO_BENCH_EVERY 4
/* the time one frame's blocks may take, from which K is cut on a slow
   device, and the whole bench's cap */
#define ICO_BENCH_FRAME_BUDGET_MS 22000.0
#define ICO_BENCH_TOTAL_CAP_MS 300000.0
/* the paired schedule's (ico_bench_schedule_pairs): the window's alternations a
   row (ABBA ...), the replays passed over after each switch, the timed replays
   a half; the alternations at most */
#define ICO_BENCH_PAIRS 3
#define ICO_BENCH_PAIR_W 2
#define ICO_BENCH_PAIR_K 4
#define ICO_BENCH_PAIRS_MAX 3
#define ICO_BENCH_BLOCKS_ROUNDS                                                                    \
    (ICO_BENCH_ROUNDS * (ICO_BENCH_VARIANTS + ICO_BENCH_VARIANTS / 2 + 2))
#define ICO_BENCH_BLOCKS_PAIRED (2 * ICO_BENCH_PAIRS_MAX * ICO_BENCH_VARIANTS)
#define ICO_BENCH_BLOCKS                                                                           \
    (ICO_BENCH_BLOCKS_PAIRED > ICO_BENCH_BLOCKS_ROUNDS ? ICO_BENCH_BLOCKS_PAIRED                   \
                                                       : ICO_BENCH_BLOCKS_ROUNDS)
/* frames kept a run at most (the four of the opening, the four of the new
   game's scenes and the deja vu scene, the play picture with the effects,
   the first room in play, the paused picture, the remote's title screen), the bytes of one at
   most and of all held at once (a dump of the phone's frames is about 8 MB) */
#define ICO_BENCH_FRAMES 13
#define ICO_BENCH_FRAME_BYTES (64u << 20)
#define ICO_BENCH_HELD_BYTES (192u << 20)

/* ------------------------------------------------------------ the skip */

/* A tap skips the rest of the bench only when it is a new touch: an input
   whose own moment (SDL's event timestamp) is at least ICO_BENCH_SKIP_GUARD_NS
   after the bench began.  The pause the bench runs at on a phone is itself
   made by a touch on the on-screen control (the phone's pause bench ended
   "skipped by a tap" 0.2-0.3 s in, nothing timed); that touch, its release or a key repeat
   held from before must never end it.  The verdicts: */
#define ICO_BENCH_SKIP_GUARD_NS 500000000ull

enum {
    ICO_BENCH_INPUT_SKIPS = 1,  /* a new press: the bench skips the rest */
    ICO_BENCH_INPUT_BEFORE = 0, /* from before the bench (or no moment): passed over */
    ICO_BENCH_INPUT_GUARD = -1, /* inside the guard after its start: passed over */
    ICO_BENCH_INPUT_REPEAT = -2 /* a held key's repeat: passed over */
};

/* the verdict on an input of moment eventNs (0: unknown) for a bench that
   began at startNs (the same clock), repeat a key repeat */
int ico_bench_input_verdict(uint64_t eventNs, uint64_t startNs, int repeat);
/* the verdict's words ("a new press", "from before the bench", ...) */
const char *ico_bench_input_words(int verdict);

/* ------------------------------------------------------------ the picks */

/* the frames' kinds: four moments of the opening, the paused picture and
   four of the new game's scenes (kept in play, run at the next pause) */
enum {
    ICO_BENCH_LAMPS_VOLUME, /* a lamps picture with a shadow volume */
    ICO_BENCH_LAMPS_PLAIN,  /* a lamps picture without one */
    ICO_BENCH_DARK,         /* a dark picture (no lamp) */
    ICO_BENCH_SUN,          /* the glow's whole chain (the sun) */
    ICO_BENCH_PAUSE,        /* the paused picture (on demand) */
    ICO_BENCH_BOAT,         /* the boat (the European disc's stage 42): a heavy picture */
    ICO_BENCH_HALL43,       /* the hall cutscene (stage 43) with the statue or a guard drawn */
    ICO_BENCH_HALL45,       /* the hall cutscene (stage 45) likewise */
    ICO_BENCH_ROOM3,        /* the first room (stage 3) */
    ICO_BENCH_EFFECTS,      /* a play picture with the motion blur, the softening and the aura
                               (kept in play, run at the next pause, before the paused one) */
    ICO_BENCH_PLAY3,        /* the first room in play, the player in control (the play layout,
                               no movie), holding the motion blur where it is on: run first */
    ICO_BENCH_DEJA,         /* the deja vu scene (stage 40) with an aura object drawn (a Shadow
                               into AURA_WORK): the stage's slowest pictures on the Pixel 4 XL */
    ICO_BENCH_TITLE,        /* the title screen (its fog over the whole picture): kept by the
                               remote's `bench-keep title` alone, never picked by the bench */
    ICO_BENCH_KINDS
};

/* the effects a play picture holds (ico_bench_pick_effects: the window
   reads them from the record's passes begun under each effect, and checks
   the frame it keeps by the bench's own classes of its commands) */
#define ICO_BENCH_FX_MBLUR 1u
#define ICO_BENCH_FX_SOFTEN 2u
#define ICO_BENCH_FX_AURA 4u
#define ICO_BENCH_FX_ALL (ICO_BENCH_FX_MBLUR | ICO_BENCH_FX_SOFTEN | ICO_BENCH_FX_AURA)
/* pictures of play (outside the opening) before the effects' frame may be
   kept: about two seconds */
#define ICO_BENCH_EFFECTS_SETTLE 60u

/* The scenes' stages, by the European disc's numbers (the window maps them
   onto the disc in play, core/region.h ico_region_stage) */
#define ICO_BENCH_STAGE_BOAT 42
#define ICO_BENCH_STAGE_HALL43 43
#define ICO_BENCH_STAGE_HALL45 45
#define ICO_BENCH_STAGE_ROOM3 3
#define ICO_BENCH_STAGE_DEJA 40
/* pictures of the stage before its frame may be kept: the boat a heavy
   one after about ten seconds (the first whose VU triangles are at least
   the most of the stage so far), the hall's first with the statue or a
   guard drawn after a second, the room's first after five seconds */
#define ICO_BENCH_BOAT_SETTLE 600u
#define ICO_BENCH_HALL_SETTLE 60u
#define ICO_BENCH_ROOM_SETTLE 300u
/* pictures in real play in the first room, in a row, before its play frame
   may be kept: about two seconds after the player has control (the boat
   and the camera shot before it count as play to the effects' pick: the
   Pixel 4 XL's effects frame came from the boat) */
#define ICO_BENCH_PLAY_SETTLE 60u

/* a picture's glow plan (the window maps RD_GLOW_LIGHT_* onto these) */
enum { ICO_BENCH_PLAN_NONE, ICO_BENCH_PLAN_DARK, ICO_BENCH_PLAN_LAMPS, ICO_BENCH_PLAN_WHOLE };

#define ICO_BENCH_LAMPS_RUN 60u /* lamps pictures in a row before a lamps frame */
#define ICO_BENCH_DARK_RUN 60u  /* dark pictures in a row before the dark frame */
#define ICO_BENCH_SUN_RUN 20u   /* whole-chain pictures in a row before the sun frame */

typedef struct IcoBenchPick {
    int runPlan;   /* the plan of the run of pictures (NONE: no run) */
    uint32_t run;  /* its pictures in a row, the last one included */
    int haveFrame; /* lastFrame holds the last picture with a plan's frame */
    uint32_t lastFrame;
    unsigned used; /* bit per kind: kept (or tried and refused) */
    int armed;     /* the kind waiting for the pump to keep it, -1 none */
    uint32_t armedFrame;
    /* the scenes' picks: the stage's kind in play (-1 none), its pictures
       and the most VU triangles of one */
    int stageKind;
    uint32_t stagePics;
    uint64_t stageMost;
    /* the effects' pick: pictures of play seen, the effects of the armed
       or kept one (ICO_BENCH_FX_*) */
    uint32_t playPics;
    unsigned fxKept;
    /* the effects the play picture must hold (ICO_BENCH_FX_*: the window
       sets it from the effect switches, ico_bench_fx_need; ALL at the
       init) */
    unsigned fxNeed;
    /* arms moved to the newest frame the renderer holds because the armed
       one had left its ring first (ico_bench_pick_follow) */
    uint32_t followed;
    /* the first room's play pick: its pictures in real play in a row */
    uint32_t play3Pics;
} IcoBenchPick;

void ico_bench_pick_init(IcoBenchPick *p);
/* One replay's record: in the opening or not, its plan, whether it drew a
   shadow volume, its frame.  A picture with no plan of the same frame as
   the last plan-bearing one is a later present of that tick (passed over);
   of a new frame it ends the run.  Outside the opening every run ends and
   an armed kind is dropped.  Arms the first unused kind the picture meets
   (LAMPS: more than ICO_BENCH_LAMPS_RUN lamps pictures in a row, the
   kind by its volume; DARK and SUN likewise), and while one is armed a
   later picture of the same kind moves the arm to its frame (the pump keeps
   the frame only while the renderer still holds it).  Returns the kind
   armed or moved now, -1 none. */
int ico_bench_pick_picture(IcoBenchPick *p, int inOpening, int plan, int withVolume,
                           uint32_t frame);
/* The scene kind of stage (the disc's numbers of the five scenes given:
   boat, hall43, hall45, room3, deja, -1 for one the disc has not), -1 none.
   The deja vu scene's first picture after ICO_BENCH_HALL_SETTLE of the stage
   arms it; the window keeps its frame only where it draws an aura object
   (rd_bench_fx.h rd_frame_retained_aura_objects), the arm moving on with the
   later pictures until one does, as the hall's statue rule */
int ico_bench_stage_kind(int stage, int boat, int hall43, int hall45, int room3, int deja);
/* One replay's record outside the opening: its scene kind (-1 none), its VU
   triangles, its frame.  A change of kind starts the stage's count anew and
   drops an arm of another scene kind.  Arms the kind (or moves the arm to
   this frame) when it is unused and the picture passes its rule
   (ICO_BENCH_*_SETTLE above); while armed, a later picture of the stage
   moves the arm (the boat's only at nine tenths of the stage's most VU
   triangles or more), as the pump keeps a frame only while the renderer
   still holds it.  Returns the kind armed or moved now, -1 none */
int ico_bench_pick_stage(IcoBenchPick *p, int kind, uint64_t tris, uint32_t frame);
/* 1 for the scene kinds */
int ico_bench_kind_is_scene(int kind);
/* One replay's record: in the opening or not, the effects it holds
   (ICO_BENCH_FX_*), its frame.  Outside the opening counts the pictures of
   play; after ICO_BENCH_EFFECTS_SETTLE of them, the first picture holding
   every effect of p->fxNeed arms ICO_BENCH_EFFECTS while it is unused and
   no other kind is armed, and while armed a later such picture moves the
   arm to its frame (the pump keeps the frame only while the renderer still
   holds it).  A picture without them leaves an arm where it is.  Returns
   the kind armed or moved now, -1 none */
int ico_bench_pick_effects(IcoBenchPick *p, int inOpening, unsigned fx, uint32_t frame);
/* One replay's record: whether the game is in real play now (the play
   layout, the player in control, no movie: what the pause menu and the
   touch controls' scene fade key on), whether in the first room's stage,
   the effects it holds, its frame.  Counts the pictures of real play in
   the first room in a row (anything else starts the count anew and drops
   this kind's arm); after ICO_BENCH_PLAY_SETTLE of them the first picture
   holding the motion blur where p->fxNeed asks for it arms ICO_BENCH_PLAY3
   while it is unused and no other kind is armed, and while armed a later
   such picture moves the arm.  Returns the kind armed or moved now, -1
   none */
int ico_bench_pick_play(IcoBenchPick *p, int inPlay, int room3, unsigned fx, uint32_t frame);
/* The effects a play picture can hold under the effect switches (1 on):
   the aura always (no switch), the softening and the motion blur where
   their switch is on (the game draws neither with it off) */
unsigned ico_bench_fx_need(int motionBlurOn, int softeningOn);
/* The armed frame had left the renderer's ring (it holds the last two
   closed frames) before the pump looked: on a GPU-bound device a replay's
   record reaches the window several frames after its frame was closed (the
   Pixel 4 XL: no scene or opening frame kept in four release candidates).
   The arm moves to newest, the newest frame the ring holds (newestHeld),
   when it is later than the armed one; the paused picture's arm is the
   pump's own and never moves.  1 when moved (p->followed counts them) */
int ico_bench_pick_follow(IcoBenchPick *p, uint32_t newest, int newestHeld);
/* The order a run takes its held frames in (n kinds, order[] the indices):
   the first room in play first, then the play picture with the effects,
   then the deja vu scene, then the opening's lamps pictures (their rows are
   the reason they are kept, and a slow device's cap ends the run after
   about two frames), then the rest as kept */
void ico_bench_run_order(const int *kinds, int n, int *order);
/* "the motion blur, the softening, the aura" (the effects of fx present),
   "none" for none; buf of n bytes */
const char *ico_bench_fx_words(unsigned fx, char *buf, size_t n);
/* the pump kept the armed frame (ok) or could not (the kind is used either
   way, so a refused frame is not tried again); the arm is dropped */
void ico_bench_pick_done(IcoBenchPick *p, int ok);
/* "a lamps picture with a shadow volume", ... */
const char *ico_bench_kind_name(int kind);
/* "lamps", "dark", ... (RdPerfRecord.glowLight's RD_GLOW_LIGHT_* order:
   none, dark, lamps, whole, off) */
const char *ico_bench_plan_name(uint32_t glowLight);

/* ---------------------------------------------------------- the schedule */

typedef struct IcoBenchBlock {
    uint8_t variant, round;
    uint16_t pair; /* the paired schedule's: the alternation's serial (its row's and its
                      baseline's halves share it), 0 in the rounds' schedule */
} IcoBenchBlock;

/* The blocks of `variants` variants (the baseline as 0) over `rounds`
   rounds, a baseline after every `every` (the head comment), into out
   (max blocks); the count, 0 when it does not fit or an argument is out of
   range (variants 1 .. ICO_BENCH_VARIANTS, rounds 1 .. ICO_BENCH_ROUNDS,
   every >= 1). */
int ico_bench_schedule(int variants, int rounds, int every, IcoBenchBlock *out, int max);
/* The paired schedule (the window's): for each row 1 .. m in turn, `pairs`
   alternations of a baseline half and the row's half, ABBA (the first
   alternation the baseline first, the next the row first, ...), so a drift
   slower than a half cancels in each alternation and a linear one over two;
   both halves of an alternation share its serial (IcoBenchBlock.pair, 1 ..)
   and the round is the alternation's place (0 ..).  A half is W replays not
   timed (the switch's pipelines, the frames in flight of the half before, the
   tile caches) and K timed.  Variants 1 alone: one baseline block.  The
   count, 0 when it does not fit or an argument is out of range (variants 1 ..
   ICO_BENCH_VARIANTS, pairs 1 .. ICO_BENCH_PAIRS_MAX) */
int ico_bench_schedule_pairs(int variants, int pairs, IcoBenchBlock *out, int max);
/* K for blocks of w + K replays of about pictureMs each so that `blocks`
   of them take at most budgetMs: floor(budgetMs / (pictureMs blocks)) - w,
   kept to [least, most]; most when pictureMs is not above 0 */
int ico_bench_k(double pictureMs, int blocks, int w, double budgetMs, int least, int most);

/* ----------------------------------------------------------- statistics */

/* the type 7 quantile p of n values (a sorted copy; n 0: 0) */
double ico_bench_quantile(const float *v, int n, double p);

typedef struct IcoBenchStat {
    double median, q1, q3;
    int n;
} IcoBenchStat;

IcoBenchStat ico_bench_stat(const float *v, int n);

/* one timed replay */
typedef struct IcoBenchSample {
    float pictureMs; /* present to present: this replay's start less the one before's */
    float gpuMs;     /* the GPU span (first stamp to last), gpuValid */
    float waitMs;    /* the render thread's wait for the GPU (the slot two pictures back) */
    uint32_t passes, draws, tris;
    uint16_t plan, noVolume, emptyComposites, merged, crackFills, presentScene;
    uint16_t replaced; /* the draws a row replaced by its own body (RdPerfRecord rowReplaced) */
    uint8_t gpuValid;
    uint8_t excluded; /* a pipeline made in it, or not presented: left out */
    /* the check counters (RdPerfRecord): the attachments' bytes loaded and
       stored by the passes' load and store ops (colour and depth, MB), and the
       passes' render areas (Mpx: the texels each pass covers, not fragments) */
    float loadMB, storeMB, areaMpx;
    /* the calibration pass's GPU time (port/render/rd_gpuclock.h: the same
       fixed work at the end of every replay, taken out of gpuMs), calValid;
       the GPU's clock in MHz (0: not read) and its busy percentage
       (busyValid) when the replay was posted, where the app can read them */
    float calMs;
    uint8_t calValid, busyValid;
    int16_t mhz, busy;
} IcoBenchSample;

/* a variant as the lines name it */
typedef struct IcoBenchVariantInfo {
    char name[ICO_BENCH_NAME_MAX];
    uint8_t knock;    /* a knock-out: ranked by what removing it saves */
    uint8_t sum;      /* 1 a list, 2 a part of the parts' sum check, 0 neither */
    uint8_t exact;    /* a candidate whose picture must be the baseline's (bench_pic.h) */
    uint8_t priced;   /* a candidate that changes the picture: timed only */
    uint32_t removed; /* commands made NOPs */
    uint8_t removes;  /* the row leaves work out: its passes and loaded bytes must not rise,
                         its delta must not be above 0 (the flags) */
    uint8_t pin;      /* its knock-out passed over at the walk, every plan the baseline's */
    uint8_t fam;      /* its families (bench_rows.h ICO_BENCH_FAM_*) */
    uint8_t floor;    /* a floor row's place in the frame's account (ICO_BENCH_FLOOR_*), 0 none */
    uint8_t replaces; /* a row that replaces draws by its own body: the draws it replaced are
                         counted, a row that replaced none in a timed replay is flagged */
} IcoBenchVariantInfo;

/* One frame's run: the variants, the schedule, every block's timed samples */
typedef struct IcoBenchRun {
    int frame, frames; /* this frame's place, 1-based, of how many */
    int kind;
    uint32_t number; /* the frame's number */
    int w, k, rounds, every;
    int nVariants;
    IcoBenchVariantInfo info[ICO_BENCH_VARIANTS];
    int nBlocks;
    IcoBenchBlock block[ICO_BENCH_BLOCKS];
    IcoBenchSample s[ICO_BENCH_BLOCKS][ICO_BENCH_K_MAX];
    uint8_t ns[ICO_BENCH_BLOCKS];
    uint32_t excluded; /* timed samples left out */
    int pairs;         /* the paired schedule's alternations (0: the rounds' schedule) */
} IcoBenchRun;

typedef struct IcoBenchResult {
    IcoBenchStat pic, gpu, wait;
    /* the calibration pass's times (IcoBenchSample.calMs, cal.n 0: none),
       the clock's and busy percentage's medians (-1: not read) */
    IcoBenchStat cal;
    double mhz, busy;
    double passes, draws, tris; /* medians */
    double delta, deltaLo, deltaHi;
    int deltaRounds;     /* rounds with a delta (0: none) */
    IcoBenchSample last; /* the last timed sample (its cut counters) */
    int ran;             /* timed samples kept */
    /* the check counters' medians, and each against the baseline's: the
       median of the paired differences (a row's timed replay less its
       alternation's baseline replay at the same place) where the schedule is
       paired, else the row's median less the baseline's */
    double loadMB, storeMB, areaMpx;
    double dPasses, dDraws, dLoadMB, dStoreMB, dAreaMpx;
    /* the paired picture times (the paired schedule): the differences' median
       and quartiles (pair.n of them), and the alternations' range (each
       alternation's median difference, the least and the most: pairLo ..
       pairHi over pairRuns alternations) */
    IcoBenchStat pair;
    double pairLo, pairHi;
    int pairRuns;
    /* a row that replaces draws (IcoBenchVariantInfo.replaces): the draws
       it replaced over its timed samples kept, and the samples that
       replaced at least one */
    uint32_t replaced;
    int replacedIn;
    unsigned flags; /* ICO_BENCH_FLAG_* */
} IcoBenchResult;

/* A row's flags (ico_bench_results; the CSV's last column, the variant
   line's end): its difference inside the noise (the alternations' range, or
   the rounds', spans 0; two of them at least); and for a row that leaves
   work out (IcoBenchVariantInfo.removes) what contradicts its name: its
   passes up, its loaded MB up (more than ICO_BENCH_FLAG_MB), its picture
   slower outside the noise; for a row that replaces draws
   (IcoBenchVariantInfo.replaces) that none was replaced in any timed replay
   (replaced_none), or none in some of them (replaced_part) */
#define ICO_BENCH_FLAG_NOISE 1u
#define ICO_BENCH_FLAG_PASSES_UP 2u
#define ICO_BENCH_FLAG_LOAD_UP 4u
#define ICO_BENCH_FLAG_SLOWER 8u
#define ICO_BENCH_FLAG_REPLACED_NONE 16u
#define ICO_BENCH_FLAG_REPLACED_PART 32u
#define ICO_BENCH_FLAG_MB 0.25
/* "inside_noise+passes_up+loaded_up+slower+replaced_none+replaced_part" (the
   CSV's words, no commas), "none" for 0 */
const char *ico_bench_flag_words(unsigned flags, char *buf, size_t n);
/* the flags of a result (r's differences and ranges set) for a row that
   leaves work out (removes) or not */
unsigned ico_bench_flags_of(const IcoBenchResult *r, int removes);

typedef struct IcoBenchDrift {
    double first, last, lo, hi;
    int blocks;
} IcoBenchDrift;

/* every variant's result and the baseline's drift */
void ico_bench_results(const IcoBenchRun *run, IcoBenchResult *out, IcoBenchDrift *drift);
/* the variants that ran at least one kept timed replay */
int ico_bench_variants_ran(const IcoBenchResult *res, int n);

/* ---------------------------------------------------------------- lines */

/* The lines, each without an end of line, into out (size); the length
   written, as snprintf (cut to size).
   head      "bench: frame F of N: <kind> (frame number, C commands, B KB):
             V variants, R rounds of W warm-up and K timed replays each, a
             baseline after every E; present mode P; GPU stamps yes/no"
             (gpuStamps 1 yes: the baseline's timed replays hold GPU times;
             0 no: they were timed without; -1 "not known (no replay was
             timed)": the run ended before any timed replay, the line is
             written after the run)
   variant   "bench: frame F | <name> | P passes, D draws, T triangles |
             picture M ms (Q1-Q3, n N) | GPU G ms (Q1-Q3) | wait W ms | +D
             ms against the baselines (rounds +A to +B) | removed C | cuts:
             plan lamps, no volume 1, composites skipped 3, volumes merged
             1, crack fills 1, SCENE presented 0"
   drift     "bench: frame F: the baseline over B blocks: first M ms, last
             M ms, from L to H ms (drift D ms)"
   rank      "bench: frame F: what removing each part saves (the picture
             M ms): <name> S ms, ..." from the part at `from` (sorted by
             saving, most first), at most `count` parts; *next the place
             after the last written (the caller stops at the knock-outs'
             count)
   sum       "bench: frame F: the lists' savings add up to L ms of the
             picture's M ms (P %), the parts' (the shadow window, the
             composites, the fog with the crack fill it arms, the glow's
             parts, the aura, the other effects, the reduction) to Q ms
             (P %); what neither holds is the present, the uploads, the
             passes' own loads and stores and what a part enables in a
             later pass" */
int ico_bench_head_line(char *out, size_t size, const IcoBenchRun *run, uint32_t commands,
                        uint32_t kb, const char *presentMode, int gpuStamps);
int ico_bench_variant_line(char *out, size_t size, const IcoBenchRun *run, int v,
                           const IcoBenchResult *r);
int ico_bench_drift_line(char *out, size_t size, const IcoBenchRun *run, const IcoBenchDrift *d);
/* the knock-outs with a delta, sorted by saving (most first, then the
   variant's number); the count written into order (max) */
int ico_bench_rank(const IcoBenchRun *run, const IcoBenchResult *res, int *order, int max);
int ico_bench_rank_line(char *out, size_t size, const IcoBenchRun *run, const IcoBenchResult *res,
                        const int *order, int n, int from, int count);
int ico_bench_sum_line(char *out, size_t size, const IcoBenchRun *run, const IcoBenchResult *res);

/* What a lamp frame's undoing did on the frame (port/render/rd_bench.h
 * rd_bench_undo_of; rd_bench_pipes.h): the pipelines made again (PIPES:
 * through the driver's cache asked or not, made through it and without
 * it, failed, past the bound; the creations' time on the drawing thread;
 * the binds seen, those turned to a pipeline made again, those left as they
 * were for not being the cache's pipeline or outside the lamps' keys); the
 * meshes placed by the old arena's rule (ARENA: the frame's meshes, every
 * retired span freed at once first and its bytes, those the old rule placed
 * in another place and chunk than the fix had them, those put back where
 * they were after it and those that could not be, the meshes written again
 * in its blocks and those in place); the bytes held once more (HELD: asked
 * and written). */
enum { ICO_BENCH_UNDO_NONE = 0, ICO_BENCH_UNDO_PIPES, ICO_BENCH_UNDO_ARENA, ICO_BENCH_UNDO_HELD };

typedef struct IcoBenchUndo {
    int kind;
    int cacheAsked; /* PIPES: 1 through the driver's cache, 0 without it */
    uint32_t made, viaCache, noCache, failed, overBound, lampsKeys;
    uint64_t binds, turned, notCached, outside;
    double ms, longestMs;
    uint32_t meshes, retiredFreed, moved, chunkMoved, back, notBack, placedKnown;
    uint64_t retiredBytes, rewrites, inPlace;
    uint64_t heldAsked, heldWritten;
} IcoBenchUndo;

/* "bench: frame F | NAME | made again: ..." (PIPES), "| placed by the old
   arena's rule: ..." (ARENA), "| held once more: ..." (HELD); 0 and "" for
   NONE */
int ico_bench_undo_line(char *out, size_t size, int frame, const char *name, const IcoBenchUndo *u);

/* the CSV's header and one row a variant (the variant's name quoted) */
int ico_bench_csv_header(char *out, size_t size);
int ico_bench_csv_row(char *out, size_t size, const IcoBenchRun *run, int v,
                      const IcoBenchResult *r, const IcoBenchDrift *d);

/* ------------------------------------------------------------ the floor
 * A top-down account of a picture (port/render/rd_floor.h, the bench's
 * floor rows; docs/port/ANDROID_DIAGNOSTICS_BENCH.md, "The floor").  Each
 * row is a picture with layers of the frame left out, each built on the one
 * below, so the difference of two neighbours is what the upper one adds.
 * A row's place (IcoBenchVariantInfo.floor), from the bottom of the account
 * up; the baseline is the account's top. */
enum {
    ICO_BENCH_FLOOR_NONE = 0,
    /* the picture, the bottom up */
    ICO_BENCH_FLOOR_C,     /* B less the reduction's draws: the passes and the present */
    ICO_BENCH_FLOOR_B,     /* A less the draws of lists 0 to 2, their passes kept */
    ICO_BENCH_FLOOR_B0,    /* A less list 0's draws, its passes kept */
    ICO_BENCH_FLOOR_A,     /* lists 0 to 2, the reduction and the present */
    ICO_BENCH_FLOOR_L3,    /* A with list 3 */
    ICO_BENCH_FLOOR_L6,    /* A with lists 3 to 6 */
    ICO_BENCH_FLOOR_CRACK, /* A with lists 3 to 6 and the crack fill */
    ICO_BENCH_FLOOR_L7,    /* that with list 7 */
    ICO_BENCH_FLOOR_L9,    /* that with lists 8 and 9 */
    ICO_BENCH_FLOOR_L10,   /* that with list 10 and the softening's fold (the baseline less
                              lists 11 and 12) */
    /* the passes: the baseline's own skeleton */
    ICO_BENCH_FLOOR_E, /* every list's actions passed over: no pass of the lists */
    ICO_BENCH_FLOOR_D, /* every list's draws left out, every pass kept */
    /* list 0's work: each against A or the baseline */
    ICO_BENCH_FLOOR_A_UNTEX, /* A, list 0 untextured (no texture, alpha test or blending) */
    ICO_BENCH_FLOOR_A_DEPTH, /* A, list 0 depth-only (its colour writes masked) */
    ICO_BENCH_FLOOR_UNTEX,   /* the baseline, list 0 untextured */
    ICO_BENCH_FLOOR_DEPTH,   /* the baseline, list 0 depth-only */
    /* the loads and stores, against the baseline */
    ICO_BENCH_FLOOR_X_COLOR, /* one pass more loading and storing SCENE's colour */
    ICO_BENCH_FLOOR_X_ALL,   /* one pass more loading and storing its colour, depth and stencil */
    ICO_BENCH_FLOOR_AREA,    /* SCENE's passes over their draws' boxes (the pass area widened) */
    ICO_BENCH_FLOOR_X_COPY,  /* SCENE's depth not copied for the fog (the copy before read again) */
    ICO_BENCH_FLOOR_A_SCISSOR,   /* A, list 0 under a one-pixel scissor (its vertices and draws) */
    ICO_BENCH_FLOOR_A_NOZW,      /* A, list 0 without its Z write (its depth test kept) */
    ICO_BENCH_FLOOR_A_NOZ,       /* A, list 0 with neither depth test nor Z write */
    ICO_BENCH_FLOOR_RED_NEAREST, /* the reduction's texture read by one nearest tap (a bound) */
    /* lists 1 and 2's work, each against A */
    ICO_BENCH_FLOOR_B1,         /* A less list 1's draws, its passes kept */
    ICO_BENCH_FLOOR_B2,         /* A less list 2's draws, its passes kept */
    ICO_BENCH_FLOOR_A1_SCISSOR, /* A, list 1 under a one-pixel scissor */
    ICO_BENCH_FLOOR_A2_SCISSOR, /* A, list 2 under a one-pixel scissor */
    ICO_BENCH_FLOOR_A1_UNTEX,   /* A, list 1 untextured (no texture, alpha test or blending) */
    ICO_BENCH_FLOOR_A2_UNTEX,   /* A, list 2 untextured */
    ICO_BENCH_FLOOR_A12_NOZ,    /* A, lists 1 and 2 with neither depth test nor Z write */
    ICO_BENCH_FLOOR_A12_NOZW,   /* A, lists 1 and 2 without their Z write (the test kept) */
    ICO_BENCH_FLOOR_KINDS
};

/* The floor's account of run (res its results: ico_bench_results), one line
   at a time: line i (0 ..) into out, its length; 0 past the last, and for a
   run without a floor row.  The lines: a head with the baseline's picture;
   the picture from the bottom up (each layer the time it adds to the
   nearest layer below it the run has: its row's difference against the
   baseline less that one's, the spread from their quartiles; the bottom
   layer's own time and the running total); the passes (E, D, the
   baseline's draws); list 0's work (each form against A or the baseline);
   the loads and stores (each against the baseline).  The differences are
   the paired ones where the schedule is paired, else the rounds' deltas
   (their range as the spread). */
int ico_bench_floor_line(char *out, size_t size, const IcoBenchRun *run, const IcoBenchResult *res,
                         int i);

/* ICO_RD_BENCH_OFF's word (a release candidate's run switch, no config
   key: the flicker hunt's runs, tools/phone_shots.py flicker): 1 for "1"
   or "on" (the bench neither keeps frames nor starts by itself), 0 for
   unset, empty, "0" or "off" (the build's bench), -1 for any other word */
int ico_bench_off_word(const char *v);

#endif /* ICO_PLATFORM_BENCH_PLAN_H */
