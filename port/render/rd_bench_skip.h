/* rd_bench_skip.h: the rc bench's actions not drawn at the replay's walk,
 * every plan as the baseline's (port/render/rd_bench_skip.c;
 * docs/port/ANDROID_DIAGNOSTICS_BENCH.md, "Rows that keep the baseline's
 * plans").
 *
 * Why.  A knock-out row made its commands NOPs in the bench's copy of the
 * frame, so every scan before the walk saw the frame without them and
 * planned the rest anew: on the Pixel 4 XL "list 11 not drawn" let the
 * softening fold into the reduction (the pause menu's draws onto SCENE
 * refuse that fold), so the row also took the softening's composite pass
 * away; "list 3: the shadow count's pass not drawn" came out 3 passes and 6
 * draws more than the baseline (the volumes' merge, the count's clear and the
 * shadow box re-planned without the resolve); "list 0: its alpha-tested and
 * blended draws not drawn" read 15.9 ms slower with 17 draws fewer.  For the
 * rows whose commands are a part of the picture and not an effect with a
 * plan of its own (a list whole, list 0's and list 3's classes: rd_bench.c
 * RdBenchVariant.pin), the commands stay in the frame for every scan and
 * the walk passes over them: the plans are the baseline's, the row's draws
 * are not drawn.  What stays is the plans' own work for them (a pass held
 * open for them, a store a later read of theirs asked for, the vertex
 * pre-pass of their meshes).
 *
 * Set by the bench alone with the threads idle (rd_bench_apply), read by
 * the render thread's walk (rd_replay.c, one test a command); off in every
 * replay that is not a pinned row's.  No config key, no player setting. */
#ifndef PORT_RENDER_RD_BENCH_SKIP_H
#define PORT_RENDER_RD_BENCH_SKIP_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* list l's actions to pass over: bits[i] non-zero for command i (count
   commands; the array is the caller's and must outlive the replays), NULL
   none */
void rd__bench_skip_set(int l, const uint8_t *bits, uint32_t count);
/* every list's set dropped */
void rd__bench_skip_clear(void);
/* rd_replay.c's walk: command i of list l is not drawn */
bool rd__bench_skip(int l, uint32_t i);
/* the commands passed over since the last clear (every replay's) */
uint64_t rd__bench_skip_taken(void);

#ifdef __cplusplus
}
#endif

#endif
