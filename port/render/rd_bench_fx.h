/* rd_bench_fx.h: the bench's classes of a frame the renderer still holds
 * (port/render/rd_bench_fx.c), for the rc bench's pick of a play picture
 * with the effects (port/platform/window_bench.c).
 *
 * Why.  The pick armed on a replay's record (RdPerfRecord.passEffects),
 * which on a GPU-bound device reaches the window several frames after its
 * frame was closed; the frame kept in its place is the newest the ring
 * holds (bench_plan.h ico_bench_pick_follow), so what that frame draws is
 * read from its own commands, by the same classes the bench's rows are
 * offered on (rd_bench.h RD_BENCH_C_*, rd_bench_classify), before it is
 * kept.  On the thread that records frames, as rd_frame_retained. */
#ifndef PORT_RENDER_RD_BENCH_FX_H
#define PORT_RENDER_RD_BENCH_FX_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct RdFrame;

/* the RD_BENCH_BIT mask of every class some command of f has (no area
   test: RD_BENCH_C_L0_LARGE never set); 0 when f is NULL or memory ran
   out */
uint32_t rd_bench_frame_classes(const struct RdFrame *f);
/* the same for frame number while the ring holds it closed; false (and
   *classes 0) when it does not */
bool rd_frame_retained_classes(uint32_t number, uint32_t *classes);

/* the effects of the play picture's pick, bench_plan.h ICO_BENCH_FX_*'s
   bits (window_bench.c asserts they match) */
#define RD_BENCH_FX_MBLUR 1u
#define RD_BENCH_FX_SOFTEN 2u
#define RD_BENCH_FX_AURA 4u
/* frame number's effects among those three by its commands' classes
   (RD_BENCH_C_MOTION_BLUR, _SOFTEN, _AURA); false (and *fx 0) when the ring
   does not hold it */
bool rd_frame_retained_effects(uint32_t number, unsigned *fx);

/* The deja vu scene's frame (bench_plan.h ICO_BENCH_DEJA) is kept only when
   it draws an aura object: a VU draw (a mesh, a skinned mesh, a grid,
   particles) into AURA_WORK, the Shadows drawn into the aura's buffer in
   list 8, which keep the aura's paste from being proven alpha 0 (its paste
   drawn whole: the Pixel 4 XL's slowest blocks of the stage).  The count of
   such draws in f; in frame number while the ring holds it closed (false,
   and *n 0, when it does not) */
uint32_t rd_bench_aura_objects(const struct RdFrame *f);
bool rd_frame_retained_aura_objects(uint32_t number, uint32_t *n);

#ifdef __cplusplus
}
#endif

#endif
