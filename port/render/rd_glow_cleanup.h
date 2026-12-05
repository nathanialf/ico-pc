/* rd_glow_cleanup.h: the glow's cleanUpFB not drawn in a lamps picture
 * (docs/port/RENDER_PERF_2.md, "The glow's clean-up skipped in a lamps
 * picture").
 *
 * List 7's glow begins with cleanUpFB (staticBlur.c): two untextured
 * sprites over SCENE that write its alpha alone (alpha 0 over the frame,
 * then 192 on the background the Z test finds), the mask's input.  In a
 * LAMPS picture (rd_glow_light.c) the mask is not drawn, and the glow's
 * paste then writes every texel of SCENE's alpha (As written: no read of
 * the alpha before it).  On the lamps' worst frame the two sprites
 * rasterise 8.76 M fragments for nothing that is seen.
 *
 * Why exact (the scan proves each picture; the self-test the device):
 *   - the sprites write SCENE's alpha alone: untextured, no Z write, no
 *     DATE, the colour mask's A alone or a blend that keeps RGB for every
 *     Cd and Ad (rd__fx_fold), no alpha test that writes Z on a fail;
 *   - from them to the paste nothing reads SCENE (a texture of SCENE, DATE,
 *     a blend on Ad, a copy, a command the scan does not know), the mask
 *     excepted, which the LAMPS plan does not draw; a read before the
 *     glow's band forgets the sprites seen before it; the crack fill reads
 *     SCENE's alpha only to keep it (crack_fill_ps KEEP_A) and is placed
 *     from the recorded commands, so it neither moves nor changes RGB;
 *   - the paste rewrites SCENE's alpha whole (rd_glow_light.c
 *     rewritesSceneAlpha's test), and after it the LAMPS plan holds only
 *     where nothing reads SCENE before a draw rewrites its alpha whole.
 *   With the paste's inside over its live cells (rd_glow_cells.c) a dead
 *   cell keeps the alpha from before the paste: SCENE's RGB is the same,
 *   and the alpha there is the one nothing reads (the plan's rule above).
 *
 * ICO_RD_GLOW_CLEANUP_SKIP=0|1|sabotage (tests only; TESTING.md): 0 off, 1
 * asked (held until its self-test passes), sabotage the sprites skipped in
 * every frame with the glow, whatever its plan and reads (the self-test
 * and the A/B must refuse it).  Asked by default in a release candidate
 * (RD_GLOW_CLEANUP_DEFAULT), off in a release until ruled.  Counted: the
 * 10 s line "glow clean-up skip: ..." and rd_replay_tool --stats. */
#ifndef RD_GLOW_CLEANUP_H
#define RD_GLOW_CLEANUP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct RdCmd;

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_GLOW_CLEANUP_DEFAULT 1 /* a release candidate's default, behind its self-test */
#else
#define RD_GLOW_CLEANUP_DEFAULT 0 /* off in a release until ruled */
#endif

/* the alpha-only sprites one picture's scan holds before the band */
#define RD_GLOW_CLEANUP_MAX 4

/* why a picture's clean-up sprites were drawn (the 10 s line, --stats) */
enum {
    RD_GCLN_WHY_NONE = 0, /* not drawn */
    RD_GCLN_WHY_OFF,  /* ICO_RD_GLOW_CLEANUP_SKIP=0, a release's default, the ladder, the bench */
    RD_GCLN_WHY_TEST, /* its self-test has not passed */
    RD_GCLN_WHY_PLAN, /* not a LAMPS picture */
    RD_GCLN_WHY_READ, /* SCENE read before the paste, or the paste not rewriting its alpha */
    RD_GCLN_WHY_COUNT
};

const char *rd__glow_cleanup_why_text(int why);
/* ICO_RD_GLOW_CLEANUP_SKIP's word: -1 none, 0, 1, 2 sabotage (NULL: the
 * environment's, read once) */
int rd__glow_cleanup_env(const char *env);
bool rd__glow_cleanup_asked(void);
bool rd__glow_cleanup_on(void);
/* the rc bench's variant: -1 none, 0 off, 1 on (past the self-test) */
void rd__glow_cleanup_force(int v);
/* 0 not run, 1 passed, 2 failed or not run with a reason; *words its words */
int rd__glow_cleanup_test_state(const char **words);
void rd__glow_cleanup_set_test(int state, const char *words);
/* rd_start_checks.c RD_CHECK_GLOW_CLEANUP (rd_glow_selftest.c): true when
 * passed or not asked */
bool rd__glow_cleanup_selftest(void);

/* the scan's (rd_glow_light.c rd__glow_light_scan_*): a new picture; an
 * alpha-only sprite of SCENE before the band (c at ord); a read of SCENE
 * before the band (the sprites seen so far forgotten); a read of SCENE
 * from the band to the paste, or the paste not rewriting SCENE's alpha
 * (why: the log's words); the picture's plan (RD_GLOW_LIGHT_*) and whether
 * it has the glow */
void rd__glow_cleanup_scan_begin(void);
void rd__glow_cleanup_note(const struct RdCmd *c, uint32_t ord);
void rd__glow_cleanup_forget(void);
void rd__glow_cleanup_block(const char *why);
void rd__glow_cleanup_scan_end(bool glow, int plan, uint32_t frameNo);
/* rd_glow_light.c rd__glow_light_sprite: true where command c (at
 * g_rdStoreOrd) is one of this replay's clean-up sprites not drawn */
bool rd__glow_cleanup_take(const struct RdCmd *c);

/* the lines: the 10 s block's (rd_lamps.c), the --stats words; the counts
 * since rd_init (the tests): sprites not drawn, pictures that skipped them,
 * pictures that drew them (with candidates) */
void rd__glow_cleanup_line(void);
void rd__glow_cleanup_text(char *out, size_t size);
void rd__glow_cleanup_counts(uint64_t *skipped, uint64_t *frames, uint64_t *kept);

#ifdef __cplusplus
}
#endif

#endif
