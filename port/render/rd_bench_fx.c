/* rd_bench_fx.c: the bench's classes of a frame the renderer still holds
 * (rd_bench_fx.h says what and why). */
#include "rd_bench_fx.h"

#include <stdlib.h>

#include "rd_bench.h"
#include "rd_internal.h"

static double noArea(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, void *user)
{
    (void)f;
    (void)c;
    (void)st;
    (void)user;
    return -1.0;
}

uint32_t rd_bench_frame_classes(const RdFrame *f)
{
    uint32_t *cls[RD_LIST_COUNT] = {0};
    uint32_t all = 0;
    bool ok = f != NULL;
    for (int l = 0; ok && l < RD_LIST_COUNT; l++) {
        /* one word for an empty list: rd_bench_classify writes none there */
        cls[l] = calloc(f->lists[l].count ? f->lists[l].count : 1u, sizeof(uint32_t));
        ok = cls[l] != NULL;
    }
    if (ok) {
        rd_bench_classify(f, NULL, noArea, NULL, cls);
        for (int l = 0; l < RD_LIST_COUNT; l++) {
            for (uint32_t i = 0; i < f->lists[l].count; i++) {
                all |= cls[l][i];
            }
        }
    }
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        free(cls[l]);
    }
    return all;
}

bool rd_frame_retained_classes(uint32_t number, uint32_t *classes)
{
    const RdFrame *f = rd__retained_frame(number);
    *classes = 0;
    if (!f || !f->closed) {
        return false;
    }
    *classes = rd_bench_frame_classes(f);
    return true;
}

bool rd_frame_retained_effects(uint32_t number, unsigned *fx)
{
    uint32_t c = 0;
    *fx = 0;
    if (!rd_frame_retained_classes(number, &c)) {
        return false;
    }
    *fx = ((c & RD_BENCH_BIT(RD_BENCH_C_MOTION_BLUR)) ? RD_BENCH_FX_MBLUR : 0u) |
          ((c & RD_BENCH_BIT(RD_BENCH_C_SOFTEN)) ? RD_BENCH_FX_SOFTEN : 0u) |
          ((c & RD_BENCH_BIT(RD_BENCH_C_AURA)) ? RD_BENCH_FX_AURA : 0u);
    return true;
}

uint32_t rd_bench_aura_objects(const RdFrame *f)
{
    if (!f) {
        return 0;
    }
    const uint32_t aura = rd_target(RD_TARGET_AURA_WORK).id;
    RdStateBlock st = f->startState;
    uint32_t n = 0;
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        const RdCmdList *list = &f->lists[l];
        for (uint32_t i = 0; i < list->count; i++) {
            const RdCmd *c = &list->cmds[i];
            if (rd__cmd_is_state(c->type)) {
                (void)rd__apply_state(&st, c);
            } else if (c->type >= RDC_MESH && c->type <= RDC_PARTICLES && aura != 0 &&
                       st.color == aura) {
                n++;
            }
        }
    }
    return n;
}

bool rd_frame_retained_aura_objects(uint32_t number, uint32_t *n)
{
    const RdFrame *f = rd__retained_frame(number);
    *n = 0;
    if (!f || !f->closed) {
        return false;
    }
    *n = rd_bench_aura_objects(f);
    return true;
}
