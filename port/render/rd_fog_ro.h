/* rd_fog_ro.h: the fog sampling SCENE's depth in place inside SCENE's pass,
 * that pass's depth bound read-only (port/render/rd_fog_ro.c;
 * docs/port/RENDER_PERF_2.md, "The fog's depth read in place").
 *
 * Fog early (rd_fog_early.h) draws the fog inside SCENE's open pass from a
 * copy of the depth taken at that pass's begin (held), or at the fog in a
 * pass with the depth bound (here); without it, on the tile-based order the
 * fog reads the depth in place in a pass of its own on SCENE's colour.  On
 * the Pixel 4 XL (Adreno 640, 3042 x 1440) the copy moves 16.7 MB each way
 * and the pass that holds the fog loads and stores the whole depth while
 * none of its draws writes it (the per-draw Z write of all 16 phone frames
 * of the pass audit).  Where RhiLimits.depthSampledReadOnly allows it, that
 * pass is begun with its depth read-only (RhiDepthAttachment.readOnlyDepth:
 * both aspects loaded, neither stored, the texture in RHI_STATE_DEPTH_READ)
 * and the fog samples SCENE's depth itself:
 *
 *   held  the pass fog early would take its copy at (rd_replay.c beginPass,
 *         rd__fog_early_take) is begun read-only and no copy is taken: one
 *         full-target depth copy and one depth store fewer a picture;
 *   here  where fog early would keep the fog as before because the fog
 *         reads the depth in place (no pass began after the depth's last
 *         write: the boat's stage 41), the fog draws in a pass with the depth
 *         bound read-only, and the draws after it stay in that pass: the
 *         fog's own pass (a colour load and store) and the depth's store go.
 *
 * Exact: the fog reads the same depth bytes (no draw of the pass writes
 * them, and the copy was of the same bytes); the draws test the same
 * depth; a store of unchanged bytes is not made.  The stencil of the same
 * image: loaded and not stored, tested by whatever tests it (the shadow
 * composites' resolve tests read it), written by nothing (a pass a stencil
 * write could reach is not begun read-only).
 *
 * The plan (rd__fog_ro_scan_step: pure, from the store plan's walk through
 * rd_fog_early.c's scan): after the frame's first fog, up to the first
 * command that certainly ends SCENE's pass (a draw into another colour
 * target, or on SCENE's colour without SCENE's depth), no command may
 * write SCENE's depth or stencil: a draw on SCENE with its depth bound and
 * ZWRITE on (a depth write), with DATE or PRIM.AA1 (the stencil bit), a
 * shadow command, a clear of SCENE, a copy, an exact blend or a command
 * the scan does not know (each a refusal with its reason); and before the
 * fog no stencil write may lie at or after the pass's begin.  Two of those
 * tests are judged as the draw is drawn, not by the GS register alone (the
 * boat's stage 42 copied its depth on every picture for want of it): DATE
 * is a stencil write only where the profile's DATE path is the stencil bit
 * (RdProfile.dateStencil; else the R8 snapshot or the uber read, neither
 * of which writes it), and a VU draw's ZWRITE is no depth write where its
 * alpha test fails at every pixel by the As range the alpha plan plans it
 * under and its AFAIL writes no depth (rd__fog_ro_alpha_no_zw: the plan
 * drops the passing pixels' pass, the only one with the Z write); the
 * guard below judges the same draw by the range it is drawn under, and
 * vuDraw's planned passes are checked (rd__fog_ro_pass_check).
 * ICO_RD_FOG_RO=wide (the tests' switch) keeps today's wider tests.  A frame the
 * plan refuses keeps today's path (fog early's copy or the fog's own pass),
 * counted by its reason.  The walk's guard (rd__fog_ro_breaks, bindDrawEx):
 * a draw that could write the depth or stencil meeting the read-only pass
 * ends it and begins its own pass, counted (it would mean the plan missed
 * a path); a held fog whose read-only pass ended before it then takes the
 * here form or today's.
 *
 * Where: the device's capability, fog early on (its switch, its self-test),
 * the fog's path in place (not the copy, the buffer or the local read; no
 * forced depth copies, SCENE's depth made sampleable), single-sampled, the
 * fixed-function blend.  On by default behind its start-up self-test (it
 * is exact); ICO_RD_FOG_RO=0|1|sabotage|wide the tests' switch (1 forces it
 * on whatever the default, the self-test still decides; sabotage makes the
 * self-test's read-only arm read zeros, so it must refuse; wide is 1 with
 * today's wider DATE and Z write tests); the rc bench's row each way
 * (rd_bench.c RD_BENCH_S_FOG_RO) and the pair by the narrowed tests and
 * today's (RD_BENCH_S_FOG_RO_NARROW, _WIDE).
 *
 * The lines:
 *   fog in place: on (self-test passed: ...) | off (...) | not applicable
 *       (...)                                                   (start)
 *   fog in place: the fog read SCENE's depth in its read-only pass (held|
 *       here, command N, WxH; ...; reported once)
 *   fog in place: a draw that may write SCENE's depth or stencil met the
 *       read-only pass at command N: the pass ended there (N so far)
 *   window: fog in place: H held, E here (D depth copies and S depth stores
 *       not made), K by today's path (reasons)               (10 s line) */
#ifndef PORT_RENDER_RD_FOG_RO_H
#define PORT_RENDER_RD_FOG_RO_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

/* why a fog did not read the depth in place (RD_FRO_OK: it did) */
enum {
    RD_FRO_OK = 0,
    RD_FRO_CAP,     /* the device has no read-only depth sampled by its pass */
    RD_FRO_OFF,     /* off: the switch, the self-test, fog early off, the rc bench */
    RD_FRO_PATH,    /* the fog's path not in place, depth copies forced, the depth not
                        sampleable */
    RD_FRO_DEPTH,   /* a draw after the fog writes SCENE's depth before the pass ends */
    RD_FRO_STENCIL, /* a stencil write (DATE, PRIM.AA1, a shadow command) in the pass */
    RD_FRO_OTHER,   /* a clear of SCENE, a copy, an exact blend or a command the plan does
                        not know after the fog */
    RD_FRO_OPS,     /* the pass's stencil load a clear (a shadow reset taken as its load) */
    RD_FRO_MET,     /* the read-only pass ended before the fog (a write met it) */
    RD_FRO_ENDS,    /* SCENE's pass ends between the pass's begin and the fog (narrowed) */
    RD_FRO_WHY_COUNT
};

enum { RD_FRO_HELD = 1, RD_FRO_HERE = 2 };

/* ------------------------------------------------------------ the plan */

typedef struct RdFogRoScan {
    uint32_t scene;       /* SCENE's target id (0: no plan) */
    bool dateStencil;     /* a DATE draw writes the stencil bit (RdProfile.dateStencil; the
                             reset's true): off, DATE takes the R8 snapshot or the uber read */
    uint32_t lastStencil; /* the last stencil write before the fog plus one, 0 none */
    bool ends;            /* track lastEnd (the narrowed plan; the reset's false) */
    uint32_t lastEnd;     /* the last command before the fog SCENE's pass may end at, 0 none:
                             a draw into another colour target or on SCENE's colour without
                             its depth, a copy, a shadow command, SCENE's clear, a DATE draw
                             after a draw that is not one (its R8 snapshot may be taken again) */
    bool prevDate;        /* the last draw on SCENE before the fog drew with DATE */
    uint32_t fogOrd;      /* the first fog's command */
    bool fog;             /* the first fog seen */
    bool closed;          /* a command after it that certainly ends SCENE's pass */
    int why;              /* RD_FRO_OK, or the first refusal after the fog */
    uint32_t whyOrd;      /* its command */
    int whyList;          /* its list */
} RdFogRoScan;

void rd__fog_ro_scan_reset(RdFogRoScan *s, uint32_t scene);
/* one command of the walk (pure): st after the command's state */
void rd__fog_ro_scan_step(RdFogRoScan *s, const RdCmd *c, const RdStateBlock *st, bool state,
                          uint32_t ord, int list);
/* the same with the draw's depth write as it is drawn (zw; the step above
 * passes the GS's ZWRITE) */
void rd__fog_ro_scan_step_zw(RdFogRoScan *s, const RdCmd *c, const RdStateBlock *st, bool state,
                             uint32_t ord, int list, bool zw);
/* the draw under st with the source alpha As in as writes no depth as the
 * alpha plan (alphaPlan: RdProfile.alphaPlan) draws it (pure): ZWRITE off,
 * or the alpha test failing for every As in as with an AFAIL that writes no
 * depth (KEEP, FB_ONLY, RGB_ONLY), no DATE and no PRIM.AA1 (the plan's own
 * conditions: rd_alpha_plan.c rd__plan_screen_draw_alpha drops the passing
 * pixels' pass, the only one with the Z write) */
bool rd__fog_ro_alpha_no_zw(const RdStateBlock *st, RdAlphaRange as, bool alphaPlan);
/* the plan's verdict for a read-only pass begun at command ord (pure):
 * RD_FRO_OK, or the refusal */
int rd__fog_ro_scan_verdict(const RdFogRoScan *s, uint32_t ord);

/* rd_fog_early.c's scan: begin (every replay), each command */
void rd__fog_ro_scan_begin(uint32_t scene, const RdFrame *f);
void rd__fog_ro_scan_cmd(const RdCmd *c, const RdStateBlock *st, bool state, uint32_t ord,
                         int list);

/* ------------------------------------------------------------ the state */

/* ICO_RD_FOG_RO: -1 unset, 0, 1, 2 sabotage */
int rd__fog_ro_env(void);
/* on for this replay: the capability, fog early on, asked, its self-test
 * passed (or forced); the bench's and the self-test's force first */
bool rd__fog_ro_on(void);
/* the rc bench (rd_bench.c) and the self-test: 0 off, 1 on, -1 the run's own */
void rd__fog_ro_force(int v);
/* the self-test's verdict: -1 not run, 0 failed, 1 passed, 2 not
 * applicable; words its line's */
int rd__fog_ro_test_state(const char **words);
const char *rd__fog_ro_why_text(int why);

/* ------------------------------------------------------------ the walk */

struct Replay;
struct DrawSetup;
/* rd_replay.c beginPass, no pass open (fog early's copy point): the copy,
 * or the pass about to begin made read-only and the fog's source SCENE's
 * depth itself (rd_fog_early.h rd__fog_early_due) */
void rd__fog_early_take(struct Replay *r, RdTargetRec *d, uint32_t did, RhiLoadOp depthLoad,
                        RhiLoadOp stencilLoad);
/* rd_replay.c: the fog's depth copy (doFog's and the take's) */
RdDepthCopy *rd__replay_fog_depth(void);
/* the source taken there (doFog's held fog) */
const RdFogSource *rd__fog_early_src(void);
/* rd_fog_early.c rd__fog_early_at_fog: a held fog's source still good (its
 * read-only pass open, or a copy); a fog fog early would keep as before
 * because it reads the depth in place drawn here in a read-only pass
 * (true: the pass the fog begins is read-only) */
/* whether r's open pass is the read-only one (SCENE's depth bound
   read-only: a draw in it may sample that depth; rd_sheet_price.c) */
bool rd__fog_ro_open_for(const struct Replay *r);
bool rd__fog_ro_held_ok(void);
bool rd__fog_ro_here(const RdTargetRec *tz, const RdTargetRec *tc, uint32_t zid);
/* doFog, after its probe or edge read ended the read-only pass: the next
   pass on zid begun read-only again (rd_fog_ro.c) */
void rd__fog_ro_resume(uint32_t zid);
/* replayFrame, at the walk's end: r is about to leave its stack, so the
   unit's pointer to it is dropped (a walk can be made more than once under
   one replay counter: the tools' pass dumps) */
void rd__fog_ro_walk_end(const struct Replay *r);
/* beginPass: the state the depth of a pass on did is put in */
RhiState rd__fog_ro_depth_state(uint32_t did);
/* beginPass, just before the pass begins: a pass made read-only here */
void rd__fog_ro_pass(struct Replay *r, uint32_t did, RhiRenderPassDesc *p);
/* bindDrawEx: the read-only pass open and this draw may write its depth or
 * stencil (it then begins its own pass: counted) */
bool rd__fog_ro_breaks(const struct Replay *r, const struct DrawSetup *ds);
/* rd_replay_vu.c doVuDraw, before the bind: the command's As range (the
 * one its passes are planned under), so the guard above judges the Z write
 * as drawn */
void rd__fog_ro_draw_range(RdAlphaRange as);
/* rd_replay_vu.c vuDraw, the passes planned: a pass with the Z write in the
 * read-only pass would be the narrowed tests' error (counted and logged;
 * never expected) */
void rd__fog_ro_pass_check(const struct Replay *r, const RdDrawPass *dp, int np);
/* the narrowed tests (the DATE draws' stencil and list 5's Z write judged
 * as drawn) or today's (ICO_RD_FOG_RO=wide, the tests' switch); the rc
 * bench's row pair: 1 today's, 0 narrowed, -1 the run's own */
void rd__fog_ro_wide_force(int v);
bool rd__fog_ro_wide_now(void);

/* ------------------------------------------------------------ the lines */

/* this replay's fogs read in place (held, here) and the last refusal */
void rd__fog_ro_replay(uint32_t *held, uint32_t *here, uint32_t *kept, int *why);
/* the 10 s line's text (pure, for the tests) */
int rd__fog_ro_line_text(char *buf, size_t n, uint64_t held, uint64_t here, uint64_t met,
                         const uint64_t why[RD_FRO_WHY_COUNT]);
/* the 10 s line (from rd__fog_early_line) */
void rd__fog_ro_line(void);

/* the start-up self-test's read-only arm (rd_fog_early.c's self-test):
 * the frame replayed with the fog read in place against px0 (the frame
 * with fog early off) at its grid; the verdict set and logged */
typedef bool (*RdFogRoRun)(const RdFrame *f, RdTargetRec *t, uint8_t *px, uint32_t *held,
                           uint32_t *here);
void rd__fog_ro_selftest(const RdFrame *f, RdTargetRec *t, const uint8_t *px0, uint32_t samples,
                         RdFogRoRun run);

#endif
