/* rd_replay_l0fill.c: rd_replay_tool --l0-fill WxH, list 0's fill counted on the CPU
 * (rd_zhide.h rd_zhide_l0): fragments, depth passes in draw order, what an ideal
 * occlusion test could leave out, what the culler's Hi-Z test leaves out (rd_vis.c,
 * run here once in its frustum mode and once in full: the list 0 draws only full
 * leaves out), and the passes under the two front to back orders.  One line:
 *   <dump>: l0 fill: D draws (C commands), F frags, P pass depth in draw order; hidden by
 *   earlier list 0 depth: T of N triangles (TF frags), H draws (HF frags); Hi-Z test on:
 *   Z draws (ZF frags); may move Q draws (A alpha-tested, QF frags, QP pass); front to
 *   back exact: M moved, P1 pass (Q1 of the movable); by depth alone: M2 moved, P2 pass
 *   (Q2)[; a depth writer not modelled] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_replay_l0fill.h"
#include "rd_tex.h"
#include "rd_vis.h"
#include "rd_zhide.h"

/* the list 0 commands rd__vis_frame leaves out in mode (cut[i] = 1) */
static void cutOf(const RdFrame *f, int mode, uint8_t *cut, uint32_t n)
{
    memset(cut, 0, n);
    rd__vis_set_mode(mode);
    const RdFrame *s = rd__vis_frame(f, (int)f->keep);
    for (uint32_t i = 0; i < n; i++) {
        cut[i] = rd__vis_culled(s, 0, i) != NULL;
    }
}

bool rd_replay_l0_fill(const char *dump, const RdFrame *f, unsigned w, unsigned h)
{
    if (!f->gsW || !f->gsH || !w || !h) {
        fprintf(stderr, "%s: l0 fill: no GS size\n", dump);
        return false;
    }
    rd__join_parts(f, (int)f->keep); /* as the model's walk has them */
    const uint32_t n = f->lists[0].count;
    uint8_t *full = calloc(n ? n : 1, 1), *fr = calloc(n ? n : 1, 1);
    if (!full || !fr) {
        free(full);
        free(fr);
        return false;
    }
    cutOf(f, RD_VIS_FRUSTUM, fr, n);
    cutOf(f, RD_VIS_FULL, full, n);
    RdVisCounts vc;
    rd__vis_counts(&vc); /* the full walk's */
    rdtex_settle();      /* the decodes in, for the model's alpha proofs */
    uint32_t occ = 0;
    for (uint32_t i = 0; i < n; i++) {
        full[i] = full[i] && !fr[i]; /* the occlusion test's alone */
        occ += full[i];
    }
    rd__vis_set_mode(-1);
    RdZhideL0 o;
    const bool ok = rd_zhide_l0(f, w, h, full, n, &o);
    if (ok) {
        printf(
            "%s: l0 fill: the culler walked %u draws, its Hi-Z test %u (%u occluder triangles); %u draws (%u commands), %llu frags, %llu pass depth in draw order; "
            "hidden by earlier list 0 depth: %u of %u triangles (%llu frags), %u draws (%llu "
            "frags); Hi-Z test on: %u draws (%llu frags; %u commands); may move %u draws (%u "
            "alpha-tested, %llu frags, %llu pass); front to back exact: %u moved, %llu pass "
            "(%llu of the movable); by depth alone: %u moved, %llu pass (%llu); GS Z %.0f..%.0f; depth writers %u sure, %u maybe (%u triangles of them sure)%s\n",
            dump, vc.draws, vc.hizTested, vc.hizTris, o.draws, o.cmds, (unsigned long long)o.frags,
            (unsigned long long)o.pass, o.trisHidden, o.tris, (unsigned long long)o.triHidFrags,
            o.drawsHidden, (unsigned long long)o.drawHidFrags, o.hizDraws,
            (unsigned long long)o.hizFrags, occ, o.qualDraws, o.qualAlpha,
            (unsigned long long)o.qualFrags, (unsigned long long)o.qualPass, o.movedExact,
            (unsigned long long)o.passExact, (unsigned long long)o.qualPassExact, o.movedDepth,
            (unsigned long long)o.passDepth, (unsigned long long)o.qualPassDepth, o.zLo, o.zHi,
            o.sureWrites, o.mayWrites, o.sureTris,
            o.stopped ? "; a depth writer not modelled" : "");
    } else {
        fprintf(stderr, "%s: l0 fill: no memory\n", dump);
    }
    free(full);
    free(fr);
    return ok && rd_replay_l0_account(dump, f, w, h); /* rd_replay_l0acct.c */
}
