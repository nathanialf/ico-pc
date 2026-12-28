/* rd_vu_native_arm.c: the native draw's arm for the replay's VU draws
 * (rd_vu_native_arm.h), moved out of rd_replay_vu.c for its file cap. */
#include "rd_vu_native_arm.h"

#include <stdlib.h>
#include <string.h>

#include "rd_batch_cull.h"
#include "rd_native.h"
#include "rd_vis.h"
#include "rd_vu_share.h"

RdVun g_rdVun;
bool g_rdVunGridLate;

bool rd__vun_prog(uint8_t prog)
{
    return prog == RD_PROG_PRELIT || prog == RD_PROG_LIT || prog == RD_PROG_LIT_SPEC ||
           prog == RD_PROG_REFLECT || prog == RD_PROG_SKIN || prog == RD_PROG_SKIN_SPEC ||
           prog == RD_PROG_GRID || prog == RD_PROG_GRID_LIT;
}

bool rd__vun_cmd(uint8_t type, uint8_t prog)
{
    const bool skin = prog == RD_PROG_SKIN || prog == RD_PROG_SKIN_SPEC;
    const bool grid = prog == RD_PROG_GRID || prog == RD_PROG_GRID_LIT;
    return rd__vun_prog(prog) && (skin   ? type == RDC_SKINNED
                                  : grid ? type == RDC_GRID
                                         : type == RDC_MESH);
}

uint8_t rd__vun_kind(uint8_t prog)
{
    return prog == RD_PROG_PRELIT                              ? RD_NATIVE_KIND_PRELIT
           : prog == RD_PROG_SKIN || prog == RD_PROG_SKIN_SPEC ? RD_NATIVE_KIND_SKIN
           : prog == RD_PROG_GRID || prog == RD_PROG_GRID_LIT  ? RD_NATIVE_KIND_GRID
                                                               : RD_NATIVE_KIND_LIT;
}

uint8_t rd__vun_vs(uint8_t prog, bool marks)
{
    if (prog == RD_PROG_PRELIT) {
        return marks ? RD_VS_VU_NATIVE_MARKS : RD_VS_VU_NATIVE;
    }
    if (prog == RD_PROG_SKIN || prog == RD_PROG_SKIN_SPEC) {
        return RD_VS_VU_NATIVE_SKIN; /* no marks the program reads */
    }
    if (prog == RD_PROG_GRID || prog == RD_PROG_GRID_LIT) {
        return RD_VS_VU_NATIVE_GRID; /* no mark bytes */
    }
    return marks ? RD_VS_VU_NATIVE_LIT_MARKS : RD_VS_VU_NATIVE_LIT;
}

void rd__vun_batch(const RdMeshRec *m, uint32_t b, uint32_t firstIndex, uint32_t end,
                   uint64_t indexOff, const VuIdx *mix)
{
    const bool whole = end == m->batches[b].firstIndex + m->batches[b].indexCount;
    const bool known = m->indexShared != NULL && m->shareUnique != NULL && whole;
    g_rdVun.ix = *mix;
    g_rdVun.saved = 0;
    g_rdVun.why = -1;
    g_rdVun.cut = false;
    g_rdVun.uncut = false;
    g_rdVun.fusedOk = false;
    g_rdVun.only = false;
    g_rdVun.c36 = RD_NATIVE_C36_ONCE;
    g_rdVun.vs = rd__vun_vs(g_rdVun.lit ? RD_PROG_LIT : RD_PROG_PRELIT, false);
    /* (a batch hidden whole: never its fillers alone from the shared list,
       rd_vu_share.h RD_VU_SHARE_EMPTY; the marks form culls it) */
    if (known && (m->shareUnique[b] & RD_VU_SHARE_LATER) == 0u &&
        !(rd__native_share_on() && rd__vu_share_fillers_only(m, b, b + 1u))) {
        g_rdVun.ix.off = indexOff + (uint64_t)m->indexCount * 4u;
        g_rdVun.ix.cpu = m->indexShared;
        const uint32_t count = end - firstIndex, distinct = m->shareUnique[b] & RD_VU_SHARE_COUNT;
        g_rdVun.saved = count > distinct ? count - distinct : 0u;
    } else if (m->kickMark != NULL) {
        g_rdVun.vs = rd__vun_vs(g_rdVun.lit ? RD_PROG_LIT : RD_PROG_PRELIT, true);
    }
    g_rdVun.shareNew = false;
    g_rdVun.on = true;
}

void rd__vun_cut_arm(const VuIdx *mix, uint8_t prog)
{
    g_rdVun.ix = *mix;
    g_rdVun.saved = 0;
    g_rdVun.why = -1;
    g_rdVun.vs = rd__vun_vs(prog, true);
    g_rdVun.joined = false;
    g_rdVun.cut = true;
    g_rdVun.uncut = false;
    g_rdVun.fusedOk = false;
    g_rdVun.only = false;
    g_rdVun.c36 = RD_NATIVE_C36_TWICE;
    g_rdVun.shareNew = false;
    g_rdVun.on = true;
}

void rd__vun_once_arm(const VuIdx *mix, uint8_t prog)
{
    g_rdVun.ix = *mix;
    g_rdVun.saved = 0;
    g_rdVun.why = -1;
    g_rdVun.vs = rd__vun_vs(prog, true);
    g_rdVun.joined = false;
    g_rdVun.cut = false;
    g_rdVun.uncut = false;
    g_rdVun.fusedOk = false;
    g_rdVun.only = true;
    g_rdVun.taken = false;
    g_rdVun.c36 = RD_NATIVE_C36_ONCE;
    g_rdVun.shareNew = false;
    g_rdVun.on = true;
}

void rd__vun_fused_arm(const VuIdx *mix, uint8_t prog, bool only)
{
    g_rdVun.ix = *mix;
    g_rdVun.saved = 0;
    g_rdVun.why = -1;
    g_rdVun.vs = rd__vun_vs(prog, true);
    g_rdVun.joined = true;
    g_rdVun.cut = false;
    g_rdVun.uncut = false;
    g_rdVun.fusedOk = true;
    g_rdVun.only = only;
    g_rdVun.taken = false;
    g_rdVun.c36 = RD_NATIVE_C36_FUSED;
    g_rdVun.shareNew = false;
    g_rdVun.on = true;
}

bool rd__vun_batch_uncut(uint32_t id, const RdMeshRec *m, uint32_t b, const IcoVuCB *vcb)
{
    RdVisBox box;
    rd__bc_orig(&m, &b); /* the command's own list: the mesh's batch */
    return rd__vis_mesh_batches_box(id, m, b, b + 1u, &box) &&
           rd__native_scissor_proof((const float (*)[4]) & vcb->mem[20], &box);
}

void rd__vun_uncut_arm(const RdMeshRec *m, uint32_t b0, uint32_t b1, uint32_t firstIndex,
                       uint32_t end, uint64_t indexOff, const VuIdx *mix, uint8_t prog)
{
    g_rdVun.ix = *mix;
    g_rdVun.saved = 0;
    g_rdVun.why = -1;
    g_rdVun.joined = false;
    g_rdVun.cut = false;
    g_rdVun.uncut = true;
    g_rdVun.fusedOk = false;
    g_rdVun.only = false;
    g_rdVun.c36 = RD_NATIVE_C36_PROVED;
    g_rdVun.vs = rd__vun_vs(prog, false);
    const bool whole = end == m->batches[b1 - 1u].firstIndex + m->batches[b1 - 1u].indexCount;
    bool shared = m->indexShared != NULL && m->shareUnique != NULL && whole;
    uint32_t distinct = 0;
    for (uint32_t b = b0; shared && b < b1; b++) {
        shared = (m->shareUnique[b] & RD_VU_SHARE_LATER) == 0u;
        distinct += m->shareUnique[b] & RD_VU_SHARE_COUNT;
    }
    /* (batches hidden whole alone: never fillers alone from the shared
       list, rd_vu_share.h RD_VU_SHARE_EMPTY; the marks form culls them) */
    shared = shared && !(rd__native_share_on() && rd__vu_share_fillers_only(m, b0, b1));
    if (shared) {
        g_rdVun.ix.off = indexOff + (uint64_t)m->indexCount * 4u;
        g_rdVun.ix.cpu = m->indexShared;
        const uint32_t count = end - firstIndex;
        g_rdVun.saved = count > distinct ? count - distinct : 0u;
    } else if (m->kickMark != NULL) {
        g_rdVun.vs = rd__vun_vs(prog, true);
    }
    g_rdVun.shareNew = false;
    g_rdVun.on = true;
}

bool rd__vun_twice_forced(void)
{
    static int s_forced = -1; /* read once */
    if (s_forced < 0) {
        const char *e = getenv("ICO_RD_NATIVE_TWICE");
        s_forced = e != NULL && strcmp(e, "1") == 0 ? 1 : 0;
    }
    return s_forced == 1;
}

bool rd__vun_split_exact(void)
{
    static int s_exact = -1; /* read once */
    if (s_exact < 0) {
        const char *e = getenv("ICO_RD_NATIVE_SPLIT_EXACT");
        s_exact = e != NULL && strcmp(e, "1") == 0 ? 1 : 0;
    }
    return s_exact == 1;
}
