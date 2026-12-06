/* rd_aura_move.h: the aura's small passes drawn at the shadow break and its
 * paste inside SCENE's open pass (port/render/rd_aura_move.c;
 * docs/port/RENDER_PERF.md, "The aura at the shadow break").
 *
 * Why.  staticBlur.c's aura (list 8) draws, before its paste, the AURA_WORK
 * fill under SCENE's Z test (AURA_WORK bound with SCENE's depth), AURA_WORK
 * into WORK0 and WORK0 into FEED128 (the feedback, blended over FEED128 as
 * the last picture left it); then FEED128 over SCENE (the paste, LERP As:
 * ((Cs - Cd) As >> 7) + Cd with As each FEED128 texel's alpha); then SCENE
 * into FEED128 for the next picture.  Where the pass cannot read its own
 * colour (no local read: every Adreno, the Mali class) SCENE's pass ends at
 * the first small pass and begins again for the paste: one end and begin
 * of SCENE a picture (the Pixel 4 XL's "aura" break, about 32.5 MB at
 * 3042 x 1440).
 *
 * What.  (a) The small passes need nothing of SCENE but its depth (the
 * fill's Z test) and their own targets.  At the shadow break (the last
 * shadow resolve: SCENE's pass ended there anyway, its depth and stencil
 * stored) SCENE's depth is already what list 8 tests against when no draw
 * between writes it, so list 8's commands up to its first TARGET on SCENE
 * are replayed there through the walk's own command step (rd_replay.c
 * replayCmd) with the state block the walk will have at list 8's start
 * (recorded by the plan's walk before the replay: the state emitter's
 * equivalent), the replay's state restored after; at list 8 the walk then
 * applies those commands' state and draws nothing of them.  The same
 * commands on the same inputs: the same bytes in AURA_WORK, WORK0 and
 * FEED128.  The plan (rd__aura_move_scan) takes a frame only where, from
 * the break to list 8, no draw writes SCENE's depth and nothing names
 * AURA_WORK, WORK0, FEED128 or AURA_TAP (as a target, a texture or a
 * clear), and the range holds only the aura's sprites (RD_POST_AURA) on
 * those targets with no DATE (the VU meshes of an aura object refuse:
 * fx-vu-1985's skinned draws).
 * The break is the last of two kinds before list 8: the shadow resolve
 * (RD_AM_BREAK_RESOLVE), or a TARGET binding SCENE again after a draw on
 * another colour target (RD_AM_BREAK_SMALL: SCENE's pass ended there for
 * the small passes, so the range adds no break).  The glow (list 7: WORK2,
 * then WORK0 and WORK1 twelve times, WORK3, cleanUpFB's alpha into WORK0,
 * then SCENE again for its paste) uses WORK0 after the shadow resolve: the
 * aura's 8:39 blends over WORK0 (Cs * As + Cd: RGB Cd's, alpha the
 * sprite's) and 8:47 reads all of WORK0 into FEED128, so its rows 112-127
 * (which 8:39 does not cover) hold the alpha the glow's last sprite left
 * (128); drawn before the glow they would hold the last picture's.  At the
 * glow's own break (the TARGET binding SCENE after its last small pass)
 * the range runs after the glow, as in place: WORK0 as the glow left it,
 * FEED128 and AURA_WORK untouched since the last picture, SCENE's depth
 * the same (no depth write between), so the same bytes; the glow's paste
 * and list 8's paste then draw in the one SCENE pass begun after it.
 * (b) The paste then draws without reading SCENE (the intent: in SCENE's
 * open pass; it does not on any committed frame: FEED128, the range's last
 * target, is still an attachment at the paste, so fxDraw ends the open pass
 * to make it readable, and above 1x the crack fill's own pass comes before
 * the paste: the passes are its break's, rd_aura_move_ab's 53, 48, 50 and
 * 50 both ways on lavapipe and the Pixel 4 XL's rc29 bench's 20 both
 * ways): a
 * per-texel factor, so not a constant: fx_frame_ps writes the source term
 * premultiplied, (Cs a') >> 7 with a' = min(As, 128) as the GS floors it,
 * and the factor a = a' / 128 as c0.a (RD_FXF_AS_FACTOR), the pipeline adds
 * Cd (1 - a) (ONE / ONE_MINUS_SRC_ALPHA: RD_NODUAL_CONSTLERP beside
 * RD_NODUAL_ONEPASS) and stores alpha as a times the constant's alpha
 * 128/255 (rd_onepass.h's one-pass key; rd__op_bind sets the constant):
 * As / 255, the GS's stored As for As <= 128.  (The first form, Cs a +
 * Cd (1 - a) by SRC_ALPHA / ONE_MINUS_SRC_ALPHA, failed its self-test on
 * lavapipe by 2 levels: an 8-bit blender holds a at 8 bits and rounds each
 * product, Cs 250, Cd 5, As 37 giving 73 + 4 = 77 where the GS gives 75.)  One
 * draw, no dual-source blending, no local read: the same on every device.
 * The destination alpha is written (not dropped): SCENE into FEED128 copies
 * it, and FEED128's alpha is the next picture's paste factor in the rows
 * the feedback sprite leaves (rd_aura_paste.c: FEED128's rows 112-127 at
 * 128), so a reader exists (rd_alpha_drop.c's proof would keep it).
 *
 * Not exact.  The GS floors ((Cs - Cd) As >> 7); the form takes Cs's term
 * at the GS's floor and the blender rounds Cd's to the nearest level: one
 * level either side (rd__aura_move_hw, the unit test's models: a exact or
 * at 10 or 16 bits with exact, half or single floats, lavapipe's 8-bit
 * fixed point; an 8-bit factor with half floats reaches 2 at As 60 and 67
 * and is left out), 0 and 128 exact.  An As above 128 (a factor above one
 * the GS extrapolates with) is drawn at one: not seen on a committed
 * fixture (the A/B holds every fixture to the gate).  The gate:
 *   per picture  every channel within RD_AM_GATE_LEVELS (1) of the GS's;
 *   steady state SCENE feeds FEED128, the paste's texel next picture,
 *                which MODULATE by RGBAQ g makes Cs (the game's g is 64:
 *                Cs half the texel), so e' <= ceil(ceil(e g / 128) a) + 1:
 *                2 levels for every As up to 128 while g <= 64 (the CPU
 *                loop: 2 under every model; with g 128 up to 7 for As 97
 *                to 127).  A paste whose RGBAQ's RGB is above
 *                RD_AM_RGBAQ_MAX (64) keeps its break (RD_AM_WHY_PASTE);
 *                the A/B replays the fixtures 12 pictures (--repeat) and
 *                holds the last to RD_AM_DRIFT_LEVELS (4).
 *
 * Start-up self-test (rd__aura_move_selftest): a frame of its own on SCENE
 * at its size (cells of alpha 0 to 128 into DISPLAY, dark cells into
 * SCENE, an aura paste of DISPLAY over SCENE in list 8) replayed off and on,
 * SCENE read at 256 texels: on must draw the paste by the form, off must
 * not, every channel (alpha too) within the gate.  ICO_RD_AURA_MOVE=sabotage
 * draws without RD_FXF_AS_FACTOR (Cs whole, not premultiplied, over
 * Cd (1 - As / 255)): the cells show it and it must refuse.
 *
 * Defaults: off everywhere.  On the Pixel 4 XL (Adreno 640, no local read)
 * the rc29 bench priced its break back 40.3 ms faster a picture (one frame,
 * 115.8 against 76.1 ms), about what the motion blur's constant blend in
 * the open pass cost in rc28 (rd_mblur_pass.h).  A release reads the device
 * table's AURA_MOVE, which no row sets; a release candidate (ICO_RC_TOOLS)
 * runs the self-test where nothing turned it off, so the bench's priced row
 * can draw it the other way (rd_bench.c); off after a lost start
 * (ICO_LOSS_ROW).  ICO_RD_AURA_MOVE=0|1|sabotage (the tests' word, no
 * config key) over all of them. */
#ifndef PORT_RENDER_RD_AURA_MOVE_H
#define PORT_RENDER_RD_AURA_MOVE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_aura_cost.h" /* the rc bench's rows at the shadow break */
#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* a release candidate's build: the self-test run where the path is not
   asked, for the bench's priced row; the path itself off by default there
   too (it priced slower than its break on the Adreno 640) */
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_AURA_MOVE_BENCH 1
#else
#define RD_AURA_MOVE_BENCH 0
#endif

/* the list the aura is drawn in (staticBlur.c auraInspireBefore/After) */
#define RD_AURA_LIST 8
/* the gate (the A/B reads these from this header) */
#define RD_AM_GATE_LEVELS 1u  /* a picture: every channel within this of the GS's */
#define RD_AM_DRIFT_LEVELS 4u /* after 12 pictures through FEED128's feedback */
/* the paste's RGBAQ RGB at most this (the game's 64): the feedback's gain
   at most a half, the drift bound 2 for every As up to 128 */
#define RD_AM_RGBAQ_MAX 64u

/* why a frame's aura kept its break (the 10 s line, --stats) */
enum {
    RD_AM_WHY_MOVED = 0, /* the small passes at the shadow break, the paste in the pass */
    RD_AM_WHY_OFF,       /* off: the word, the default, the loss ladder, the bench */
    RD_AM_WHY_TEST,      /* its self-test has not passed */
    RD_AM_WHY_RESOLVE,   /* no break of SCENE's pass before list 8 (no shadow resolve, no
                            small pass; or a keep frame from after it) */
    RD_AM_WHY_DEPTH,     /* a draw between writes SCENE's depth */
    RD_AM_WHY_TOUCH,     /* an aura target named after the last break */
    RD_AM_WHY_RANGE,     /* the range holds more than the aura's sprites on its targets */
    RD_AM_WHY_PASTE,     /* the paste not LERP As into SCENE, or with PABE, FBA, DATE, a test */
    RD_AM_WHY_PATH,      /* local read, the exact blend, GS state as data, MSAA, a window */
    RD_AM_WHY_PIPE,      /* the paste's pipeline not made (the move kept, the paste drawn
                            through its snapshot) */
    RD_AM_WHY_COUNT
};

const char *rd__aura_move_why_text(int why);

/* the break the range is drawn at (RdAuraMovePlan.kind) */
enum {
    RD_AM_BREAK_RESOLVE = 0, /* the shadow resolve (SCENE's pass ended for the count) */
    RD_AM_BREAK_SMALL = 1    /* a TARGET binding SCENE again after a draw on another
                                target (the glow's small passes in list 7) */
};

/* the plan of one frame (rd__aura_move_scan) */
typedef struct RdAuraMovePlan {
    int resolveList;     /* the last break of SCENE's pass before list 8: the range is */
    uint32_t resolveIdx; /* drawn after this command */
    int kind;            /* RD_AM_BREAK_* */
    uint32_t count;      /* list 8's commands [0, count) moved */
    uint32_t base;       /* list 8's first ordinal, as the store plan counts */
    uint32_t pasteIdx;   /* list 8's paste command */
    RdStateBlock st;     /* the walk's state at list 8's start */
} RdAuraMovePlan;

/* The plan's walk, pure but for the texture records (a texture whose record
   is a target's view names that target): ids the targets' ids (SCENE,
   AURA_WORK, WORK0, FEED128, AURA_TAP).  RD_AM_WHY_MOVED with *out filled,
   a reason, or -1 when list 8 draws no aura (not counted). */
int rd__aura_move_scan(const RdFrame *f, int firstList, const uint32_t ids[5], RdAuraMovePlan *out);
/* the paste's state against the form, pure */
int rd__aura_move_paste_why(const RdDrawState *d, int textured);
/* the paste's RGBAQ within RD_AM_RGBAQ_MAX (RGB), pure */
bool rd__aura_move_gain_ok(const uint8_t rgba[4]);
/* the GS's channel ((cs - cd) as >> 7) + cd, and the form's under a blender
   model (rd_mblur_pass.h rd__mblur_pass_hw's): the source term (cs a') >> 7,
   a' = min(as, 128), from the shader; a = a' / 128 held at abits (0 exact);
   with perTerm 8-bit fixed point (cd (1 - a) rounded to a level and
   added), else the sum in a float of mbits significant bits (0 exact) */
int rd__aura_move_gs(int cs, int cd, int as);
int rd__aura_move_hw(int cs, int cd, int as, int abits, int mbits, int perTerm);

/* ICO_RD_AURA_MOVE: -1 unset, 0, 1, 2 sabotage */
int rd__aura_move_env(void);
bool rd__aura_move_asked(void);
bool rd__aura_move_on(void);
/* the bench: 0 off, 1 on (behind the self-test, which a release candidate
   runs where the path is not asked), -1 back */
void rd__aura_move_force(int v);
/* -1 not run, 0 failed, 1 passed, 2 not applicable; words its line's */
int rd__aura_move_test_state(const char **words);

/* the replay (rd_replay.c): the plan before the walk; whether the walk
   moves list l's range after its command i (the shadow break) and the
   range; whether list l's command i was moved (state alone at list 8);
   the range's run done, end past the last command it drew (a fold reading
   past the range takes those too, and the paste then draws as before); the
   rc bench's rows there (rd_aura_cost.h RD_AC_OPEN: the open pass ended
   and FEED128 made readable; RD_AC_NO_LOAD: SCENE's next pass armed) */
void rd__aura_move_plan(const RdFrame *f, int keep);
bool rd__aura_move_due(int l, uint32_t i, const RdAuraMovePlan **plan);
bool rd__aura_move_moved(int l, uint32_t i);
struct Replay;
void rd__aura_move_ran(struct Replay *r, uint32_t end);

/* rd_fx_plan.c fxPlanDraw: the paste of a moved aura (or the self-test's),
   its key and flags; the draw's outcome */
struct RdFxDraw;
bool rd__aura_move_paste_due(const struct RdFxDraw *x);
void rd__aura_move_key_of(RdPipeKeyInt *k);
uint32_t rd__aura_move_flags(void);
void rd__aura_move_paste_note(bool drawn, uint32_t w, uint32_t h);
/* the start-up set: its key where asked or where a release candidate runs
   the self-test for the bench */
uint32_t rd__aura_move_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n);

/* the last replay's and the run's counts (the tool's --stats) */
void rd__aura_move_replay(uint32_t *moved, uint32_t *kept, int *why);
/* the last replay's range: the break it ran after (list, command) and its
   kind RD_AM_BREAK_*, or -1 when no range ran in it */
int rd__aura_move_replay_break(int *list, uint32_t *cmd);
void rd__aura_move_counts(uint64_t *moved, uint64_t *kept);
/* the 10 s line and its text (the unit test) */
int rd__aura_move_line_text(char *buf, size_t n, uint64_t moved,
                            const uint64_t why[RD_AM_WHY_COUNT], uint32_t w, uint32_t h);
void rd__aura_move_line(void);
/* rd_fog_path.c rd_fog_selftest, and the tool */
bool rd__aura_move_selftest(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_RENDER_RD_AURA_MOVE_H */
