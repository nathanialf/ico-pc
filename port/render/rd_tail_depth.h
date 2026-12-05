/* rd_tail_depth.h: the last step's draws on SCENE without its dead depth
 * (port/render/rd_tail_depth.c; docs/port/WORK_BUFFERS.md, "The last step
 * without SCENE's dead depth").
 *
 * What the last step draws.  After list 10 the game's lists 11 and 12 draw
 * into SCENE only full-frame lerps of one colour (the dim, the brightness
 * step, a fade: Z ALWAYS, no Z write), the letterbox's two bars (black,
 * LERP FIX, Z ALWAYS with the Z write on) and, paused, the menu; list 12
 * reduces SCENE into DISPLAY.  In play the fades fold (rd_fades_fold.c)
 * applies that run in the reduction and list 11 draws nothing; where it
 * cannot (two steps between levels on a row, the bars fading in, the pause
 * menu) the sprites are drawn into SCENE with its depth attached: the bars'
 * Z write is a key rd_flat_hw.c's form refuses (sprite_ps, the general
 * module, draws them), and it makes the store plan load SCENE's depth into
 * that pass (rc50's effects-4228 and hall45-6938: 20.9 MB loaded).
 *
 * Why those writes are dead.  The store plan (rd_store_plan.c) walks the
 * replay's lists before the walk and knows every read of SCENE's depth: a
 * draw's Z test, DATE (its stencil bit), PRIM.AA1 (its stencil pairs), a
 * depth view sampled, the shadow commands, the fog and the crack fill's
 * read after it, a command it does not know (every depth), and past the
 * replay the present's effects depth, the temporal upscaler's capture at
 * the upscale point, a later replay that reads the depth before its clear
 * (a keep frame), a readback and a pass window (the tool's bisect).  A
 * screen draw's Z write under Z ALWAYS after the last of those reads is
 * read by nothing: not by a later list (no read follows), not by the next
 * picture (its list 0 clears the depth first, or the plan keeps every
 * store), not by the DATE snapshot (SCENE's colour alpha), the softening
 * (SCENE's colour), the fog's copy (taken from the depth before the fog,
 * inside the picture that wrote it).  So from SCENE depth's last kept
 * touch (PlanDepth.lastKept: a read, or a write that is not a screen
 * draw's) the walk may leave the write out, and the store plan counts those
 * writes as no touch (the passes begun after the last kept touch then load
 * and store no depth).  The unit takes them in lists 10 to 12 alone.
 *
 * The two forms, chosen per replay by the scan:
 *   - the writes off (form 1): every screen draw at or after the dead
 *     point whose key keeps SCENE's depth attached, has Z ALWAYS, the Z
 *     write on, no DATE, no stencil, no PRIM.AA1 and no alpha test's split
 *     has its Z write turned off (rd__tail_depth_key from rd_replay.c
 *     doScreen, after the alpha planner).  The colour is the same draw's;
 *     the key is then rd_flat_hw.c's form (the bars by the straight-line
 *     flat entries);
 *   - the depth off (form 2): a screen draw at or after the dead point on
 *     SCENE that uses no depth but such a write is given no depth target
 *     (rd__tail_depth_draw from prepareDrawEx: DrawSetup.tdId 0, depthFmt
 *     UNKNOWN; rd_pipeline.c gives the key Z ALWAYS and no write), so its
 *     pass begins without SCENE's depth or joins the open pass on SCENE
 *     that has none.  Taken in a replay only where every screen draw on
 *     SCENE in the dead zone is untextured or the scale is whole (the DATE
 *     cut's rule, rd_date_cut.h: at a fractional scale lavapipe sampled a
 *     textured draw a level apart with and without the depth attached) and
 *     no other draw kind lands on SCENE there; a draw while the open pass
 *     on SCENE has the depth joins it with the depth (form 1 alone).
 * Both keep every colour byte: the depth test is ALWAYS either way, the
 * depth is not read in the dead zone, and its writes are not read after.
 *
 * Exactness is checked on the device: a start-up self-test
 * (rd__tail_depth_selftest, rd_start_checks.c RD_CHECK_TAIL_DEPTH, the last
 * check) draws the last step's forms (the dim at As 0 and at 76, the
 * brightness at 7, a fade at 126, the bars at FIX 128 with the Z write on, a
 * band of corners apart under Cs As + Cd with the Z write on) through
 * sprite_ps over a random destination three ways: with SCENE's kind of
 * depth attached and the writes as the game sets them, with the depth and
 * every write off, and without the depth, at the Pixel 4 XL's 3040 x 1440
 * and at SCENE's own size, and compares every byte.  Each form has its own
 * verdict: the second arm against the first decides form 1, the third arm
 * form 2, and a device that draws a form apart without the depth (lavapipe's
 * linear path on the corners' band) keeps form 1 with form 2 refused.
 * Sabotage (ICO_RD_TAIL_DEPTH=sabotage): the bars at FIX 127 in the second
 * and third arms, so both forms are refused and the unit is off.
 *
 * Defaults: on in a release candidate (ICO_RC_TOOLS) behind its self-test,
 * off in a release; never on a start after a lost one (ICO_LOSS_ROW above
 * 0).  No config key: ICO_RD_TAIL_DEPTH=0|1|writes|sabotage is the tests'
 * word (writes: form 1 alone).  The rc bench's exact rows "the last
 * step's dead Z writes and SCENE's depth kept (...)" (both forms off) and
 * "the last step's passes with SCENE's depth attached (...)" (form 2 off)
 * draw the other way where the self-test passed and list 11 draws.
 *
 * List 11 apart (the pause menu's list while SCENE's depth is read after
 * the step).  Where the dead point is not taken because the depth is read
 * after the replay (the crack fill at the end in the present fold, the
 * upscale point, an effects program: RD_TD_WHY_AFTER) or a command the plan
 * does not know kept it (_UNKNOWN, _UNKNOWN_RUN), list 11 is drawn in a pass
 * of its own on SCENE that does not change the depth, decided per replay by
 * the store plan's scan from the draws' state (l11Cmd) and checked again per
 * draw at the walk (l11Draw):
 *   - form A, the pass without the depth: every draw of the list on SCENE a
 *     screen draw (not folded away) with its Z test off or ALWAYS, the Z
 *     write off, no DATE, no PRIM.AA1 and no depth view sampled.  The same
 *     draws in the same order with the same pipelines' colour state into
 *     the same colour target; only the attachment set differs (the keys
 *     without the depth: rd__enumerate_reachable_screen makes each state
 *     with and without it at the start).  No scale rule: a textured draw at
 *     a fractional scale is taken where its own start-up check passed
 *     (rd__tail_depth_l11_selftest: the menu's dim and text drawn with and
 *     without the depth at SCENE's scale, byte for byte), else the list
 *     takes form B;
 *   - form B, the depth read-only (rd_fog_ro.c's way: both aspects loaded,
 *     RhiDepthAttachment.readOnlyDepth, stored by no store op): where a draw
 *     tests the depth without writing it, or the textured check refused
 *     form A.  The same pipelines (the depth's format is the same).
 * The pass is begun at the list's first draw on SCENE: an open pass there
 * (the aura's paste) is ended, never joined.  The depth's bytes stay the
 * ones the last pass with it stored (the plan keeps those stores: the depth
 * is read after).  A list with a draw that writes the depth or stencil, or
 * that is no screen prim, keeps today's pass.  Under the unit (its
 * self-test passed); ICO_RD_L11_NODEPTH=0|1|sabotage is the tests' word (0
 * off, sabotage: a list whose draws write the depth taken by form A too, and
 * the textured check's second arm another dim).  The bench's rows
 * (rd__tail_depth_l11_force) draw the other way.
 *
 * Lines:
 *   rd: tail depth: asked, held until its start-up self-test passes ...
 *   rd: tail depth: on (self-test passed: ...)     (the self-test; "...; without
 *       the depth refused: texel T, X Y, of case C, ..." where form 2 failed)
 *   rd: tail depth: off for the run (self-test failed at texel ...)
 *   rd: tail depth: SCENE's dead Z writes left out from list L, frame F
 *       (...; reported once)
 *   rd: tail depth: a replay kept SCENE's depth in its last step: <why>
 *       (frame F; reported once for this reason)
 *   window: tail depth: R of S replays with SCENE's depth dead from list
 *       10 on, W dead Z writes left out, D draws without the depth (P
 *       passes begun without it, J joined an open pass without it, K kept
 *       on an open pass with it); kept: ...; list 11 with the depth read
 *       after it: L of M replays without the depth, D draws; the depth
 *       attached: ...                                  (the 10 s line)
 *   rd: tail depth: list 11 in a pass of its own without SCENE's depth
 *       while the depth is read after it, frame F (...; reported once)
 *   rd: tail depth: list 11 in a pass of its own with SCENE's depth
 *       read-only, frame F (<why>; reported once)
 *   rd: tail depth: list 11 keeps SCENE's depth attached: <why> (frame F;
 *       reported once for this reason)
 *   rd: tail depth: list 11's own pass without the depth: its check passed
 *       (...) | refused (...): ...                (the start-up check)
 *   stats: tail depth on|off (self-test ...): ...     (--stats) */
#ifndef PORT_RENDER_RD_TAIL_DEPTH_H
#define PORT_RENDER_RD_TAIL_DEPTH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_TAIL_DEPTH_DEFAULT 1
#else
#define RD_TAIL_DEPTH_DEFAULT 0
#endif

/* the first list the unit takes writes in */
#define RD_TAIL_DEPTH_LIST 10

/* why a replay's last step kept SCENE's depth (form 1; the 10 s line,
   --stats) */
enum {
    RD_TD_WHY_NONE = 0,    /* the dead point found: form 1 in force */
    RD_TD_WHY_OFF,         /* off: the switch, a release's default, the loss ladder, the bench */
    RD_TD_WHY_TEST,        /* its self-test has not passed */
    RD_TD_WHY_PLAN,        /* the store plan not in force (its profile, a pass window, full) */
    RD_TD_WHY_AFTER,       /* SCENE's depth read past the replay (effects, upscaler, keep) */
    RD_TD_WHY_UNKNOWN,     /* a command the store plan does not know (every depth) */
    RD_TD_WHY_UNKNOWN_RUN, /* such a command met in an earlier replay of the run (below) */
    RD_TD_WHY_COUNT
};

/* list 11 with the depth read after the step (the 10 s line) */
#define RD_TAIL_DEPTH_L11 11

enum {
    RD_TD3_WHY_NONE = 0, /* form A: list 11 in a pass without the depth */
    RD_TD3_WHY_OFF,      /* off (ICO_RD_L11_NODEPTH=0, the unit off, the bench) or not this case */
    RD_TD3_WHY_EMPTY,    /* list 11 draws nothing on SCENE */
    RD_TD3_WHY_DEPTH,    /* kept: a draw that writes the depth or stencil (or a depth view) */
    RD_TD3_WHY_TEXTURED, /* form B: a textured draw at a fractional scale, its check refused A */
    RD_TD3_WHY_OTHER,    /* kept: a draw on SCENE that is no screen prim */
    RD_TD3_WHY_RO_TEST,  /* form B: a draw tests the depth without writing it */
    RD_TD3_WHY_COUNT
};

/* why form 2 was not taken in a replay with the dead point */
enum {
    RD_TD2_WHY_NONE = 0, /* taken */
    RD_TD2_WHY_OFF,      /* form 1 alone: ICO_RD_TAIL_DEPTH=writes or the bench's row */
    RD_TD2_WHY_TEXTURED, /* a textured screen draw on SCENE at a fractional scale */
    RD_TD2_WHY_OTHER,    /* a draw on SCENE that is no screen prim (a post sprite, a VU draw) */
    RD_TD2_WHY_TEST,     /* its self-test's arm without the depth differed on this device */
    RD_TD2_WHY_COUNT
};

const char *rd__tail_depth_why_text(int why);
const char *rd__tail_depth_why2_text(int why);

/* ---------------------------------------------------------------- pure */

/* the dead point, an ordinal (the store plan's count): SCENE depth's last
   kept touch plus one (lastKept: 0 none), a command the plan does not know
   plus one (anyTouch: 0 none), the first ordinal of list 10 (list10); after:
   the depth is read past the replay (PlanDepth.last or lastKept PLAN_AFTER).
   UINT32_MAX: none */
uint32_t rd__tail_depth_dead_from(uint32_t lastKept, uint32_t anyTouch, uint32_t list10,
                                  bool after);

/* A replay's verdict (RD_TD_WHY_*): wanted the switch, test the self-test's
   state, mode and have the store plan's (in force, SCENE's depth listed),
   after the depth read past the replay, anyTouch a command the plan does not
   know in this replay, unknownSeen one met in an earlier replay of the run.

   The one picture (the second render review's L6).  The dead writes are read
   by a later picture only where it reads SCENE's depth before its own clear.
   The store plan learns that in the later picture's own scan (its read
   before its clear: kept from then on), so the picture before it, the
   unit's, has already left the writes out: that one picture reads a depth
   without the last step's Z writes (the letterbox bars' rows), where the
   rows are not drawn over opaquely again (the bars fading in).  For a game
   whose pictures all read before their clear the unit never takes the
   point (each picture's own scan refuses it: RD_TD_WHY_AFTER), so the case
   is a switch from pictures that clear first to one that reads first, or
   a command the plan does not know: such a command reads every depth and
   never marks the depth as carried, so a later picture's unknown command
   may read the writes again and again.  So after the first one met in a
   replay of the game (not a start-up check's) the unit keeps the depth for
   the run (RD_TD_WHY_UNKNOWN_RUN).  Inferred from the code: no picture
   seen to differ */
int rd__tail_depth_verdict(bool wanted, int test, int mode, bool have, bool after,
                           uint32_t anyTouch, bool unknownSeen);

/* a key form 1 takes: SCENE's depth attached (depthFmt not UNKNOWN), the
   screen program, Z ALWAYS, the Z write on, no DATE, no stencil, no PRIM.AA1,
   no alpha test's split, single-sampled */
bool rd__tail_depth_key_dead(const RdPipeKeyInt *k);

/* a state form 2 may take: the draw reads no depth (its Z test off or
   ALWAYS, no DATE, no PRIM.AA1, no depth view sampled: depthView) */
bool rd__tail_depth_state_free(const RdDrawState *d, int aa1, bool depthView);

/* form 2 at this scale: an untextured draw at any, a textured one where
   texels a GS pixel are whole on both axes (rd_date_cut.h's rule) */
bool rd__tail_depth_scale_ok(bool textured, float sx, float sy);

/* list 11 apart: a draw state that neither tests nor writes the depth
   (rd__tail_depth_state_free and the Z write off): form A's */
bool rd__tail_depth_l11_free(const RdDrawState *d, int aa1, bool depthView);
/* a draw state that writes nothing of the depth or stencil and samples no
   depth view (its Z test may read): form B's */
bool rd__tail_depth_l11_ro_free(const RdDrawState *d, int aa1, bool depthView);

/* list 11 apart's verdict (RD_TD3_WHY_*): env ICO_RD_L11_NODEPTH's, on the
   unit in force and not the bench's off, texOk the textured check passed,
   why the replay's RD_TD_WHY_*, any a draw on SCENE in list 11, bad a draw
   that keeps today's pass plus one (0 none) and its why, roTest a draw that
   tests the depth, texFrac a textured draw at a fractional scale.  NONE is
   form A; TEXTURED and RO_TEST form B */
int rd__tail_depth_l11_verdict(int env, bool on, bool texOk, int why, bool any, uint32_t bad,
                               int badWhy, bool roTest, bool texFrac);
/* the form a verdict takes: 0 none, 1 A, 2 B */
int rd__tail_depth_l11_form(int verdict);
/* the bench (rd_bench.c): 0 off, 1 on, -1 back */
void rd__tail_depth_l11_force(int v);
/* list 11 apart in force (the unit on, not off by the word or the bench) */
bool rd__tail_depth_l11_on(void);
/* 0 not run, 1 passed, 2 refused or not run (form A's textured draws at a
   fractional scale), its words */
int rd__tail_depth_l11_test_state(const char **words);

/* ICO_RD_L11_NODEPTH: -1 unset, 0, 1, 2 sabotage (env NULL: the
   environment's, read once; else env parsed) */
int rd__tail_depth_l11_env(const char *env);

/* ICO_RD_TAIL_DEPTH: -1 unset, 0, 1, 2 sabotage, 3 writes (form 1 alone)
   (env NULL: the environment's, read once; else env parsed) */
int rd__tail_depth_env(const char *env);

/* ---------------------------------------------------------- the switch */

/* asked: the switch or the build's default, not on a start after a lost
   one (said once) */
bool rd__tail_depth_asked(void);
/* in force (form 1): asked or the bench's variant, the self-test passed */
bool rd__tail_depth_on(void);
/* form 2 wanted besides (and its own arm of the self-test passed) */
bool rd__tail_depth_form2(void);
/* the bench (rd_bench.c): 0 off, 1 form 1 alone, 2 both, -1 back */
void rd__tail_depth_force(int v);
/* 0 not run, 1 passed, 2 failed or not run with a reason; words its line's */
int rd__tail_depth_test_state(const char **words);

/* ------------------------------------------------------- the store plan */

/* rd_store_plan.c rd__store_plan_scan: the scan's commands (after the
   state's own; state: a state command), then its verdict from SCENE depth's
   plan (mode the plan's; p NULL: no SCENE depth in the plan).  _end returns
   the ordinal the plan's last touch of SCENE's depth may move back to
   (UINT32_MAX: unchanged) */
void rd__tail_depth_scan_begin(const RdFrame *f);
void rd__tail_depth_scan_cmd(const RdCmd *c, const RdStateBlock *st, bool state, uint32_t ord,
                             int l);
uint32_t rd__tail_depth_scan_end(int mode, bool have, uint32_t last, uint32_t lastKept,
                                 uint32_t anyTouch, bool after);

/* ------------------------------------------------------------ the walk */

struct Replay;
struct DrawSetup;
/* rd_replay.c prepareDrawEx (after the late pass's join): form 2 */
void rd__tail_depth_draw(struct Replay *r, struct DrawSetup *ds);
/* rd_replay.c doScreen (after the alpha planner): form 1 on the passes */
void rd__tail_depth_key(const struct DrawSetup *ds, RdDrawPass *dp, int np);

/* --------------------------------------------------------- the rest */

/* form B's read-only pass (rd_fog_ro.c calls these beside its own):
   the depth's state at the pass's begin, the pass made read-only, a draw
   that would write in it ends it */
bool rd__tail_depth_ro_pending(uint32_t did);
void rd__tail_depth_ro_pass(struct Replay *r, uint32_t did, RhiRenderPassDesc *p);
bool rd__tail_depth_ro_breaks(const struct Replay *r, const struct DrawSetup *ds);

/* rd_lamps.c: this renderer's state (nothing made) */
void rd__tail_depth_init(void);
/* rd_start_checks.c RD_CHECK_TAIL_DEPTH: true when passed or not asked */
bool rd__tail_depth_selftest(void);
/* the 10 s line (rd_lamps.c rd_lamps_line) */
void rd__tail_depth_line(void);
/* --stats (rd_replay_tool.c) */
void rd__tail_depth_text(char *out, size_t size);
/* the run's counts since rd_init: replays with the dead point, writes left
   out, draws without the depth */
void rd__tail_depth_counts(uint64_t *replays, uint64_t *writes, uint64_t *nodepth);

#ifdef __cplusplus
}
#endif

#endif
