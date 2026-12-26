/* rd_pp_ahead.c: the pipelines a VU command would ask for with the
 * pre-pass, planned before any draw of the picture (rd_pp_judge_run.h
 * rd__ppj_command).  A command is known by them and by its state: another
 * mesh, texture or fade that changes the plan makes it another command, one
 * that does not leaves it the same.  Nothing is drawn and nothing made here. */
#include "rd_pp_judge_run.h"

#include <string.h>

#include "rd_internal.h"
#include "rd_cmd_skip.h"
#include "rd_replay.h"
#include "rd_zfirst.h"

#define AHEAD_KEYS 24u

typedef struct Ahead {
    RdPipeKeyInt k[AHEAD_KEYS];
    uint32_t n;
} Ahead;

static void plan(Ahead *a, const Replay *r, const RdStateBlock *s, const DrawSetup *ds,
                 uint8_t prog, uint8_t vs, bool plane, RdAlphaRange as)
{
    RdDrawPass dp[8];
    const int n = rd__cmdskip_plan_compute(r, s, ds, prog, vs, plane, as, dp);
    for (int i = 0; i < n; i++) {
        a->n = rd__add_pipe_key(a->k, AHEAD_KEYS, a->n, &dp[i].key);
    }
}

uint64_t rd__ppj_command(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, uint8_t prog,
                         uint8_t progVs, bool cuts, const RdMeshRec *m, const IcoVuCB *vcb,
                         const RdPipeKeyInt *pre, uint32_t npre)
{
    if (!rd__ppj_asks()) {
        return 0u;
    }
    Ahead a;
    memset(&a, 0, sizeof(a));
    const uint8_t vs = rd__ppj_with_vs(progVs);
    for (uint32_t i = 0; i < npre; i++) {
        a.n = rd__add_pipe_key(a.k, AHEAD_KEYS, a.n, &pre[i]); /* the record's stages */
    }
    DrawSetup ds;
    memset(&ds, 0, sizeof(ds));
    ds.tc = rd__target_rec(st->color);
    if (ds.tc != NULL && ds.tc->color.id != 0u) {
        const RdTargetRec *td = rd__target_rec(st->depth);
        ds.depthFmt = td != NULL && td->withDepth ? RHI_FMT_D32F_S8 : RHI_FMT_UNKNOWN;
        RdAlphaRange as;
        rd__alpha_range_of_draw(st,
                                &(RdAlphaSrc){.kind = RD_ALPHA_SRC_VU,
                                              .prog = prog,
                                              .cmdType = c->type,
                                              .f = f,
                                              .c = c,
                                              .mesh = m,
                                              .vcb = vcb},
                                &as);
        RdStateBlock fan = *st; /* code 36's cut triangles: ABE on (doVuDraw) */
        fan.ds.abe = 1;
        /* the planners' counts and the last split's note as they were: the
           draws plan again */
        const uint32_t onePass = g_rdPerf.alphaOnePass, opaque = g_rdPerf.alphaOpaque;
        const uint32_t noPlanes = g_rdPerf.vuNoPlanes;
        const uint8_t zf = rd__zf_last();
        const bool plane = vcb->batch[2] != 0u;
        /* what only the draw knows of its pass, each way it can be: DATE by
           the snapshot or by the stencil bit, a pass whose destination the
           shader can read or not */
        const int dates =
            st->ds.test.date != RD_DATE_OFF && g_rd.profile.dateStencil && ds.depthFmt ? 2 : 1;
        const int reads = g_rd.dstMode != RD_BLEND_EXACT_OFF ? 2 : 1;
        static Replay r; /* (no pass open; large for a stack) */
        memset(&r, 0, sizeof(r));
        r.passColor = st->color;
        for (int i = 0; i < dates * reads; i++) {
            r.dateStNow = i % dates;
            r.passOpen = r.passReadable = i / dates;
            plan(&a, &r, st, &ds, prog, vs, plane, as);
            if (cuts && !st->ds.abe) {
                plan(&a, &r, &fan, &ds, prog, vs, plane, as);
            }
        }
        g_rdPerf.alphaOnePass = onePass;
        g_rdPerf.alphaOpaque = opaque;
        g_rdPerf.vuNoPlanes = noPlanes;
        rd__zf_set_last(zf);
    }
    return rd__ppj_cmd_sig(&st->ds, st->color, st->depth, c->type, progVs, a.k, a.n);
}
