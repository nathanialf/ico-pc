/* rd_fog_straight.h: the fog by a straight-line entry for its one case
 * (port/render/rd_fog_straight.c; port/shaders/fog_straight.hlsl;
 * docs/port/RENDER_PERF_2.md, "The fog by one entry for its one case").
 *
 * Why.  On the Pixel 4 XL (Adreno 640, Enhanced, SCENE 3042 x 1440) the
 * forms that won were larger but lost their loops and branches; the fog
 * (fog_DrawFog, 1 x SCENE a picture; "the fog in its own pass" priced at
 * about +3 ms on rc40's play frames) runs fog_lut_ps there: 36 conditional
 * branches (U 32, D 4), 100 blocks, 2 discards, counted from the pinned
 * DXC's SPIR-V.  Its per-draw words are the same at every fog the game
 * draws: ZFog.c sets PABE 0, ALPHA 0x44, TEX0 MODULATE with TCC, TEST
 * 0x50000 (Z GEQUAL, no alpha test); the phone's depth is D32F_S8 (PSMZ32
 * on a float depth), the scene above 1x.
 *
 * What.  fog_straight_ps (fog_straight.hlsl): fog_lut_ps for that case,
 * every choice the gate fixes left out and the rest selects: 3 blocks, one
 * branch (the Z test's discard, a stored depth nearer than the sprite's:
 * data, kept), the depth's one load and the table's two at the index from
 * it (the fog itself).  The gate (rd__fog_straight_why): fog_lut_ps's own
 * key (RD_FS_FOG, the dual-source build, no destination read, one sample),
 * Z GEQUAL, a float depth's GS Z scale (under 1.5e-10), no 24-bit steps, no
 * read sabotage, above 1x, MODULATE with TCC, no PABE, FIX or premultiplied
 * factor, no alpha test; FBA and Full pixel's crop read in the entry.  The
 * draw is the fog's own (rd_replay.c doFog): the pipeline of the twin key
 * in place of fog_lut_ps's, nothing else changed.
 *
 * Exact.  A start-up self-test (rd__fog_straight_selftest, its own check
 * after the fog fill's) makes the module (nothing of it exists on the
 * device before it), then replays a frame of its own on SCENE at its real
 * size and scale twice, fog_lut_ps and fog_straight_ps: cells of triangles
 * at fog indices and fractions across the table, one cell behind the
 * fog's Z (the discard), the clear's depth 0 between them; a band of
 * SCENE's rows across them read back after each and compared byte for
 * byte; the second replay must draw the entry.  Default on (exact) where
 * the self-test passed; off for a start after a lost one (ICO_LOSS_ROW).
 * ICO_RD_FOG_STRAIGHT=0|1|sabotage (the tests' switch, no config key; in
 * rd_replay_tool the self-test runs only where it is set): sabotage draws
 * the self-test's second replay with FBA the other way, so it must refuse. */
#ifndef PORT_RENDER_RD_FOG_STRAIGHT_H
#define PORT_RENDER_RD_FOG_STRAIGHT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

#ifndef RD_FOG_STRAIGHT_DEFAULT
#define RD_FOG_STRAIGHT_DEFAULT 1
#endif

#define RD_FOG_STRAIGHT_NAME "fog_straight_ps"

/* why a fog fog_lut_ps drew was not drawn by fog_straight_ps */
enum {
    RD_FST_WHY_NONE = 0, /* drawn by fog_straight_ps */
    RD_FST_WHY_OFF,      /* ICO_RD_FOG_STRAIGHT=0, the default 0, the bench's variant, the ladder */
    RD_FST_WHY_TEST,     /* its self-test has not passed (or its module is not in the table) */
    RD_FST_WHY_KEY,   /* not fog_lut_ps's dual-source key (a destination read, two passes, MSAA) */
    RD_FST_WHY_ZTEST, /* not Z GEQUAL */
    RD_FST_WHY_DEPTH, /* not a float depth's GS Z scale, 24-bit steps, or the reads sabotaged */
    RD_FST_WHY_SCALE, /* at 1x (the table read at its entries) */
    RD_FST_WHY_TFX,   /* not MODULATE with TCC */
    RD_FST_WHY_BLEND, /* PABE, the FIX factor or the premultiplied form */
    RD_FST_WHY_ATEST, /* the alpha test on */
    RD_FST_WHY_PIPE,  /* its pipeline not made */
    RD_FST_WHY_COUNT
};

const char *rd__fog_straight_why_text(int why);

/* ICO_RD_FOG_STRAIGHT: -1 unset, 0, 1, 2 sabotage; env NULL reads the
 * environment, else parses env */
int rd__fog_straight_env(const char *env);

/* the gate on the key and the DrawCB, pure */
int rd__fog_straight_why(const RdPipeKeyInt *k, const struct IcoDrawCB *cb);

/* rd_replay.c doFog, before its pipeline is set: where fog_straight_ps
 * takes the draw, *k becomes its twin and its pipeline is returned (the
 * self-test's sabotage changes cb); else pipe, k unchanged.  Only
 * fog_lut_ps's draws are counted. */
RhiPipeline rd__fog_straight_pipe(RdPipeKeyInt *k, struct IcoDrawCB *cb, RhiPipeline pipe);

/* the twins of fog_lut_ps's dual-source keys in out[0, n0), where on */
uint32_t rd__fog_straight_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);

/* in force: asked, its module made, its self-test passed */
bool rd__fog_straight_on(void);
/* the bench's switch: 0 off, 1 on (behind the self-test), -1 back to the
 * environment's and the default */
void rd__fog_straight_force(int v);

void rd__fog_straight_init(void);
bool rd__fog_straight_selftest(void);
void rd__fog_straight_line(void);
void rd__fog_straight_shutdown(void);
/* 0 not run, 1 passed, 2 failed or not run with a reason; the words */
int rd__fog_straight_test_state(const char **words);

/* the run's: fogs drawn by the entry, seen (fog_lut_ps's), the last reason */
void rd__fog_straight_counts(uint64_t *taken, uint64_t *seen, int *lastWhy);
/* the tool's --stats line: "fog straight on|off (self-test WORDS): T of S
 * fogs by fog_straight_ps[; last kept: WHY]" */
void rd__fog_straight_text(char *out, size_t size);

#ifdef __cplusplus
}
#endif

#endif
