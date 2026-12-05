/* rd_float_shadow.h: the shadow composites' and the fog's per-pixel
 * arithmetic in exact float (port/render/rd_float_shadow.c;
 * docs/port/RENDER_PERF_3.md "The shadow composites and the fog in float").
 *
 * Two straight-line entries whose per-pixel work is integer arithmetic on
 * 8-bit values get a twin with the same statements in 32-bit float, as the
 * reduction's draw did (rd_reduce_float.h): every value an integer the float
 * holds exactly, every operation exact (products below 2^24, quotients by
 * powers of two, floor of exact values), so the twin writes the same bytes.
 *   RD_FSH_COMP  the shadow composites: sprite_straight_date_gt_ps (DATE by
 *                the snapshot, GREATER, MODULATE with TCC) by
 *                sprite_float_date_gt_ps (port/shaders/sprite_straight.hlsl
 *                SS_FLOAT=1), the alpha test on the sampled texel first and
 *                the snapshot read only past it (the two discards are one
 *                OR: the order does not change which fragments are kept)
 *   RD_FSH_FOG   the fog: fog_straight_ps by fog_float_ps
 *                (port/shaders/fog_float.hlsl), the GS Z's 32 bits as two
 *                16-bit halves, computed past the Z test's discard
 * Both dual-source only (a device without it keeps today's entries).
 *
 * The turn is made at the bind, after the straight-line entry's own turn
 * (rd_sprite_straight.c rd__sstr_turn, rd_fog_straight.c
 * rd__fog_straight_pipe): the key's slot changed to the twin's where the
 * twin's self-test passed.  The self-tests are the straight-line entries'
 * own, run again with the twin in the straight entry's arm, byte for byte
 * against the same reference (rd_sprite_straight.c's sprite test, a ramp of
 * texel values under several tints, references and snapshot bits;
 * rd_fog_straight.c's fog frame, plus a ramp of depths across the GS Z's
 * halves): a failure keeps today's entry and logs the first texel.
 *
 * Switches: ICO_RD_FLOAT_SHADOW (the composites) and ICO_RD_FLOAT_FOG (the
 * fog) =0|1|sabotage (tests only; no config key): on by default where the
 * self-test passed.  sabotage turns the twins' self-test
 * arms into the untextured entry (the composite) and the reference entry's
 * sprite Z off by one (the fog), which must refuse. */
#ifndef PORT_RENDER_RD_FLOAT_SHADOW_H
#define PORT_RENDER_RD_FLOAT_SHADOW_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifndef RD_FLOAT_SHADOW_DEFAULT
#define RD_FLOAT_SHADOW_DEFAULT 1
#endif

enum { RD_FSH_COMP = 0, RD_FSH_FOG, RD_FSH_COUNT };

/* -1 unset, 0 off, 1 on, 2 sabotage: env, else entry e's variable
 * (ICO_RD_FLOAT_SHADOW, ICO_RD_FLOAT_FOG) */
int rd__float_shadow_env(int e, const char *env);
/* the twin's module name, its slot, the entry it replaces */
const char *rd__float_shadow_entry_name(int e);
int rd__float_shadow_slot(int e);
const char *rd__float_shadow_replaced_name(int e);
/* the pipelines' module name for slot fs, or NULL (rd_pipeline.c) */
const char *rd__float_shadow_fs_name(int fs);

/* the bench: entry e forced on (1) past its self-test or off (0), -1 the
 * default again; row: the turns counted in g_rdPerf.rowReplaced */
void rd__float_shadow_force(int e, int v, bool row);
bool rd__float_shadow_on(int e);
bool rd__float_shadow_sabotage(int e);
/* 0 not run, 1 passed, 2 failed (or not run with a reason) */
int rd__float_shadow_test_state(int e, const char **words);
void rd__float_shadow_test_set(int e, int state, const char *words);
/* the self-tests' arms: the twin's module made (false: why in missing) */
bool rd__float_shadow_make(int e, char *missing, size_t size);
/* the self-tests running (their draws are not play's) */
void rd__float_shadow_testing(bool on);

/* the bind: key k drawn by entry e's straight-line slot; true and k's slot
 * the twin's where it takes the draws (n of them) */
bool rd__float_shadow_turn(int e, RdPipeKeyInt *k, uint32_t n);
/* the start-up pipeline set: each straight key's twin */
uint32_t rd__float_shadow_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);

void rd__float_shadow_init(void);
void rd__float_shadow_shutdown(void);
void rd__float_shadow_text(char *out, size_t size);
void rd__float_shadow_line(void);
/* taken and kept counts of entry e (the tests, the replay tool's stats) */
void rd__float_shadow_counts(int e, uint64_t *taken, uint64_t *kept);

#endif
