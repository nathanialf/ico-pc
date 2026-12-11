/* rd_fog_early.h: the fog drawn inside SCENE's open pass from a copy of the
 * depth taken where SCENE's pass is ended anyway (port/render/rd_fog_early.c;
 * docs/port/RENDER_PERF.md, "The fog inside SCENE's pass").
 *
 * On a device without the local read the fog (list 4, rd_replay.c doFog)
 * reads SCENE's depth through a copy (rd_fog_path.c, the copy path): doFog
 * ended SCENE's pass to copy the depth, drew the fog in a pass of SCENE's
 * colour alone, and the next draw that needs the depth (the rest of list 4,
 * lists 5 and 6) began SCENE's pass again.  Two full-target passes a fogged
 * picture: on the Pixel 4 XL at 3042 x 1440 the breaks "copies" and one
 * "again" of p4xl-rc27-enhanced.log:5591, 52.8 MB and about 37 to 54 MB.
 *
 * Two forms, both exact (the same depth bytes in the copy, the same fog
 * draw, its shader, blend and DrawCB; only the pass it lies in differs):
 *
 *   held   the copy is taken at the first pass on SCENE's depth begun in a
 *          list after the last command that may write SCENE's depth before
 *          the fog (the scan below), which on a fogged room with shadows is
 *          the pass begun again after the shadow count (the "shadow" break,
 *          which the count's read of the stencil forces without a local
 *          read).  The depth cannot change between that copy and the fog,
 *          so the fog draws in the open pass from it, with SCENE's depth
 *          still bound (not sampled: the copy is another texture), its test
 *          ALWAYS and no write (fog_lut_ps tests Z itself).  Neither the
 *          pass before the fog nor the one after it ends.
 *   here   no such pass began (no break between the last write and the fog,
 *          or the copy could not be taken then): the copy is taken at the
 *          fog as before, after ending the pass, and the fog draws in a pass
 *          with SCENE's depth bound, so the draws after it stay in that pass
 *          (one pass fewer than before where a draw on SCENE's depth follows
 *          the fog before SCENE's pass ends anyway; none where nothing does).
 *
 * Both forms keep the pass after the fog open only where nothing ends it: the
 * fog's probe (the run's first fogged replay and each new scene size) and its
 * edge read (every 32nd fogged replay, rd_fog_path.c) read back after the
 * fog and end the pass, so in those pictures the pass after it is begun
 * again as before (held: one pass fewer, here: none).
 *
 * The scan (rd__fog_early_scan_step: pure, from rd_store_plan.c's walk):
 * the last command before the replay's first fog that may write SCENE's
 * depth (a draw or post sprite with SCENE's depth bound and ZWRITE on, a
 * clear of its depth, a copy, an exact blend, an upscale point or a command
 * the scan does not know), its list, and the fog's own command; the fog
 * must read SCENE's depth into SCENE.  A command in a later list than that
 * write is replayed after every deferred draw of it (a list's end flushes
 * the screen run and the VU merge: rd_replay.c), so a pass begun there sees
 * the depth as the fog will.
 *
 * Where: every backend and class whose fog reads a copy of the depth (the
 * copy path, or the in-place path where the depth is not sampled or copies
 * are forced: rd_core.c rd__sampled_depth), single-sampled, the fixed-
 * function blend (no exact blend, no GS state as shader data); not on the
 * local read (the fog is in the scene pass already), the buffer path or in
 * place.  On by default in a release and a release candidate alike behind
 * its start-up self-test (the owner's word of 2026-12-05; the device
 * table's FOG_EARLY, set by no row, adds nothing); off for a start after a
 * lost one (ICO_LOSS_ROW).  ICO_RD_FOG_EARLY=0|1 is the tests' switch (1
 * forces it on whatever the default; the self-test still decides);
 * =sabotage makes the self-test's own replay take the copy before the
 * depth is drawn, so it must refuse. */
#ifndef PORT_RENDER_RD_FOG_EARLY_H
#define PORT_RENDER_RD_FOG_EARLY_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

/* the build's default, on in a release too (rd_native.c's pattern) */
#define RD_FOG_EARLY_DEFAULT 1

/* how a fog was drawn (rd__fog_early_at_fog) */
enum {
    RD_FE_NONE = 0, /* as before: its own pass of SCENE's colour */
    RD_FE_HELD,     /* in the open pass, from the copy taken at an earlier pass's begin */
    RD_FE_HERE      /* the copy taken at the fog, the fog in a pass with the depth bound */
};

/* why a fog was drawn as before (RD_FE_NONE) */
enum {
    RD_FE_WHY_DRAWN = 0, /* not kept: drawn held or here */
    RD_FE_WHY_OFF,       /* off (the switch, the default, the self-test, the loss ladder) */
    RD_FE_WHY_PATH,      /* the fog reads the depth in place, by the local read or a buffer */
    RD_FE_WHY_MSAA,      /* the MSAA epoch open or asked */
    RD_FE_WHY_EXACT,     /* the exact blend or GS state as shader data */
    RD_FE_WHY_TARGET,    /* the fog's colour and depth not one target */
    RD_FE_WHY_COUNT
};

/* ------------------------------------------------------------ the scan */

#define RD_FE_ORD_NONE 0xFFFFFFFFu

typedef struct RdFogEarlyScan {
    uint32_t scene;     /* SCENE's target id */
    uint32_t lastWrite; /* the last command that may write SCENE's depth before the fog */
    int lastList;       /* its list, -1 none */
    uint32_t fogOrd;    /* the first fog's command, RD_FE_ORD_NONE none */
    bool done;          /* the first fog seen (a frame fogs once) */
    bool ok;            /* it reads SCENE's depth into SCENE */
} RdFogEarlyScan;

/* the scan's start for a frame whose SCENE is scene (pure) */
void rd__fog_early_scan_reset(RdFogEarlyScan *s, uint32_t scene);
/* one command of the walk (pure): st after the command's state, state true
 * for a state command, ord its place, list its list, viewTarget the target
 * whose depth view st's texture is (0 none: the fog then reads st's depth) */
void rd__fog_early_scan_step(RdFogEarlyScan *s, const RdCmd *c, const RdStateBlock *st, bool state,
                             uint32_t ord, int list, uint32_t viewTarget);
/* the copy may be taken at a pass on did begun at command ord of list
 * (pure): the scan found the fog, did is SCENE's, ord after the last write
 * and in a later list, and not after the fog */
bool rd__fog_early_scan_due(const RdFogEarlyScan *s, uint32_t did, uint32_t ord, int list);

/* rd_store_plan.c's walk: begin (every replay), each command, end */
void rd__fog_early_scan_begin(const RdFrame *f);
void rd__fog_early_scan_cmd(const RdCmd *c, const RdStateBlock *st, bool state, uint32_t ord,
                            int list);

/* ------------------------------------------------------------ the walk */

/* on for this replay: asked (the switch, the device table, a release
 * candidate's default), its self-test passed (or the switch forces it), not
 * after a lost start; the bench's force in between */
bool rd__fog_early_on(void);
/* asked at all (the start-up set's keys, the self-test's run) */
bool rd__fog_early_asked(void);
/* ICO_RD_FOG_EARLY: -1 unset, 0, 1, 2 sabotage */
int rd__fog_early_env(void);
/* the rc bench (rd_bench.c): 0 off, 1 on, -1 back to the run's own */
void rd__fog_early_force(int v);
/* the self-test's verdict: -1 not run, 0 failed, 1 passed, 2 not
 * applicable here; words its line's words */
int rd__fog_early_test_state(const char **words);

/* rd_replay.c beginPass, with no pass open: the copy is due now for a pass
 * on did at the walk's command (g_rdStoreOrd, rd__replay_list); loaded: the
 * pass loads the depth (not its clear) */
bool rd__fog_early_due(uint32_t did, bool loaded);
/* the copy taken (ok) or not at that pass's begin */
void rd__fog_early_taken(bool ok);
/* whether the depth this fog reads can be a copy at all here: the path
 * (copy, or in place with copies), the target the same for colour and
 * depth (pure but for g_rd's path) */
bool rd__fog_early_path_ok(const RdTargetRec *tz, const RdTargetRec *tc);
/* the held form's path: the copy or the in-place read (rd_fog_one.h's
 * tile-based order), where the copy taken at a pass's begin replaces the
 * read in place; not the local read or the buffer */
bool rd__fog_early_held_path_ok(const RdTargetRec *tz, const RdTargetRec *tc);
/* doFog: how this fog draws (RD_FE_*), the reason one is kept as before
 * into *why; local the fog's local read, ms the MSAA epoch open or asked,
 * exact the exact blend or GS state as shader data */
int rd__fog_early_at_fog(const RdTargetRec *tz, const RdTargetRec *tc, uint32_t zid, bool local,
                         bool ms, bool exact, int *why);
/* the form rd__fog_early_at_fog gave the fog at the walk's command
 * (g_rdStoreOrd) this replay, RD_FE_NONE for any other command: held or here,
 * SCENE's depth is bound in the fog's pass and holds what the fog reads
 * (rd_fog_ztest.c) */
int rd__fog_early_now(void);
/* the fog's planned passes drawn with SCENE's depth bound: its format, the
 * test ALWAYS, no write (as the local read's keys) */
void rd__fog_early_keys_of(RdDrawPass *pl, int n);
/* the start-up set's keys (rd_pipeline.c rd__enumerate_reachable_fog) */
uint32_t rd__fog_early_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n);
/* a fog drawn: how (RD_FE_*), why (RD_FE_WHY_*), the target's texels */
void rd__fog_early_drawn(int how, int why, uint32_t w, uint32_t h);

/* ------------------------------------------------------------ the lines */

/* this replay's fogs: held, here, kept as before; the last kept one's why */
void rd__fog_early_replay(uint32_t *held, uint32_t *here, uint32_t *kept, int *why);
/* the run's */
void rd__fog_early_counts(uint64_t *held, uint64_t *here, uint64_t *kept);
const char *rd__fog_early_why_text(int why);
/* the 10 s line (rd_lamps.c rd_lamps_line): "window: fog early: ..." */
void rd__fog_early_line(void);
/* its text for a block (pure, for the tests): n written or needed */
int rd__fog_early_line_text(char *buf, size_t n, uint64_t held, uint64_t here, uint64_t kept,
                            const uint64_t why[RD_FE_WHY_COUNT], uint32_t w, uint32_t h);

/* the start-up self-test (rd_fog_path.c rd_fog_selftest's first run, after
 * the depth path is chosen): a frame of its own replayed with the path off
 * and on, SCENE read back at its cells and compared byte for byte; false
 * when it failed (or could not run where it applies) */
bool rd__fog_early_selftest(void);

#endif
