/* rd_comp_box.c: the shadow composites over the last measured shadow box
 * (rd_comp_box.h says what and where; not exact). */
#include "rd_comp_box.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_try_rows.h" /* the bench's row (RD_TR_V124_COMP_BOX) */

static struct {
    bool envRead;
    int env;

    struct {
        RhiBuffer buf;
        uint64_t size;
        uint32_t w, h, pitch;
        bool pending;
        RdSbBox used; /* the box its picture's composites were cut to */
        bool usedOk;
    } slot[RHI_FRAMES_IN_FLIGHT];

    RdSbBox last; /* the newest box read */
    uint32_t lastW, lastH;
    bool lastOk;
    RdSbBox apply;        /* this replay's cut (the last box plus the margin) */
    uint32_t applyReplay; /* g_rd.replayCounter + 1 it holds for */
    bool said, saidDiffer;
} s_cb;

/* the 10 s line's block */
static struct {
    uint64_t counts, cut, differ, read, texCut, texAll;
} s_cbBlk;

int rd__comp_box_parse(const char *env)
{
    return env && strcmp(env, "prev") == 0 ? 1 : 0;
}

int rd__comp_box_env(void)
{
    if (!s_cb.envRead) {
        s_cb.envRead = true;
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
        s_cb.env = rd__comp_box_parse(getenv("ICO_RD_COMP_BOX")); /* an rc's word, no config key */
#else
        s_cb.env = 0; /* a release reads no switch */
#endif
    }
    return s_cb.env;
}

bool rd__comp_box_on(void)
{
    return rd__tr_forced() == RD_TR_V124_COMP_BOX || rd__comp_box_env() == 1;
}

RdSbBox rd__comp_box_scan(const uint8_t *px, uint32_t w, uint32_t h, uint32_t pitch)
{
    RdSbBox b = {0, 0, 0, 0, 1};
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *row = px + (size_t)y * pitch;
        for (uint32_t x = 0; x < w; x++) {
            const uint8_t *t = row + (size_t)x * 4u;
            if ((t[0] | t[1] | t[2] | t[3]) == 0) {
                continue;
            }
            if (b.empty) {
                b = (RdSbBox){(int32_t)x, (int32_t)y, (int32_t)x, (int32_t)y, 0};
                continue;
            }
            b.x0 = (int32_t)x < b.x0 ? (int32_t)x : b.x0;
            b.x1 = (int32_t)x > b.x1 ? (int32_t)x : b.x1;
            b.y1 = (int32_t)y; /* rows in order */
        }
    }
    return b;
}

bool rd__comp_box_inside(RdSbBox a, RdSbBox b)
{
    if (a.empty) {
        return true;
    }
    return !b.empty && a.x0 >= b.x0 && a.y0 >= b.y0 && a.x1 <= b.x1 && a.y1 <= b.y1;
}

static uint64_t texelsOf(RdSbBox b)
{
    return b.empty ? 0u : (uint64_t)(b.x1 - b.x0 + 1) * (uint64_t)(b.y1 - b.y0 + 1);
}

/* the slot's last copy, done now that the slot comes round: its box */
static void readSlot(uint32_t slot)
{
    if (!s_cb.slot[slot].pending) {
        return;
    }
    s_cb.slot[slot].pending = false;
    const uint8_t *map = rhi_map_buffer(s_cb.slot[slot].buf);
    if (!map) {
        return;
    }
    const RdSbBox m =
        rd__comp_box_scan(map, s_cb.slot[slot].w, s_cb.slot[slot].h, s_cb.slot[slot].pitch);
    rhi_unmap_buffer(s_cb.slot[slot].buf);
    __atomic_add_fetch(&s_cbBlk.read, 1u, __ATOMIC_RELAXED);
    if (s_cb.slot[slot].usedOk && !rd__comp_box_inside(m, s_cb.slot[slot].used)) {
        __atomic_add_fetch(&s_cbBlk.differ, 1u, __ATOMIC_RELAXED);
        if (!s_cb.saidDiffer) {
            s_cb.saidDiffer = true;
            const RdSbBox u = s_cb.slot[slot].used;
            rd__log("shadow composites over the last shadow box: a shadow outside the box its "
                    "picture was cut to, frame %u: %d..%d x %d..%d against %d..%d x %d..%d%s "
                    "(that picture differs; reported once)",
                    g_rd.replayCounter, m.x0, m.x1, m.y0, m.y1, u.x0, u.x1, u.y0, u.y1,
                    u.empty ? " (empty)" : "");
        }
    }
    s_cb.last = m;
    s_cb.lastW = s_cb.slot[slot].w;
    s_cb.lastH = s_cb.slot[slot].h;
    s_cb.lastOk = true;
}

void rd__comp_box_count(RhiCommandList cl, RhiTexture dst, RhiState *dstState, uint32_t w,
                        uint32_t h)
{
    if (!rd__comp_box_on() || !g_rd.hasDevice || !dst.id || w == 0 || h == 0) {
        s_cb.lastOk = s_cb.lastOk && rd__comp_box_on(); /* a new run of it starts unmeasured */
        s_cb.applyReplay = 0;
        return;
    }
    const uint32_t slot = rhi_frame_slot() % RHI_FRAMES_IN_FLIGHT;
    readSlot(slot);
    s_cb.applyReplay = 0;
    bool ok = false;
    if (s_cb.lastOk && s_cb.lastW == w && s_cb.lastH == h) {
        RdSbBox a = s_cb.last;
        if (!a.empty) {
            a.x0 -= RD_CB_MARGIN;
            a.y0 -= RD_CB_MARGIN;
            a.x1 += RD_CB_MARGIN;
            a.y1 += RD_CB_MARGIN;
            a = rd_sb_clip(a, w, h);
        }
        s_cb.apply = a;
        s_cb.applyReplay = g_rd.replayCounter + 1u;
        ok = true;
    }
    /* this count into the slot's buffer, read when the slot comes round */
    const RhiLimits *lim = rhi_limits();
    const uint32_t pa = lim && lim->copyRowPitchAlign ? lim->copyRowPitchAlign : 1u;
    const uint32_t pitch = (w * 4u + pa - 1u) / pa * pa;
    const uint64_t need = (uint64_t)pitch * h;
    if (s_cb.slot[slot].buf.id && s_cb.slot[slot].size < need) {
        rhi_destroy_buffer(s_cb.slot[slot].buf);
        s_cb.slot[slot].buf = (RhiBuffer){0};
    }
    if (!s_cb.slot[slot].buf.id) {
        s_cb.slot[slot].buf = rhi_create_buffer(&(RhiBufferDesc){
            need, RHI_BUF_COPY_DST | RHI_BUF_READBACK, RHI_MEM_READBACK, "rd shadow box read"});
        s_cb.slot[slot].size = s_cb.slot[slot].buf.id ? need : 0u;
        if (!s_cb.slot[slot].buf.id) {
            return;
        }
    }
    rd__transition(cl, dst, dstState, RHI_STATE_COPY_SRC);
    rhi_cmd_copy_texture_to_buffer(cl, dst, RHI_ASPECT_COLOR, (RhiRect){0, 0, w, h},
                                   s_cb.slot[slot].buf, 0, pitch);
    s_cb.slot[slot].pending = true;
    s_cb.slot[slot].w = w;
    s_cb.slot[slot].h = h;
    s_cb.slot[slot].pitch = pitch;
    s_cb.slot[slot].used = s_cb.apply;
    s_cb.slot[slot].usedOk = ok;
    __atomic_add_fetch(&s_cbBlk.counts, 1u, __ATOMIC_RELAXED);
}

bool rd__comp_box_cut(RdSbBox *b, uint32_t w, uint32_t h)
{
    if (s_cb.applyReplay != g_rd.replayCounter + 1u || b->empty || w == 0 || h == 0) {
        return false;
    }
    const RdSbBox was = *b;
    RdSbBox c = was;
    const RdSbBox a = s_cb.apply;
    if (a.empty) {
        c.empty = 1;
    } else {
        c.x0 = c.x0 > a.x0 ? c.x0 : a.x0;
        c.y0 = c.y0 > a.y0 ? c.y0 : a.y0;
        c.x1 = c.x1 < a.x1 ? c.x1 : a.x1;
        c.y1 = c.y1 < a.y1 ? c.y1 : a.y1;
        c.empty = c.x1 < c.x0 || c.y1 < c.y0;
    }
    *b = c;
    __atomic_add_fetch(&s_cbBlk.cut, 1u, __ATOMIC_RELAXED);
    __atomic_add_fetch(&s_cbBlk.texCut, texelsOf(c), __ATOMIC_RELAXED);
    __atomic_add_fetch(&s_cbBlk.texAll, texelsOf(was), __ATOMIC_RELAXED);
    if (rd__tr_bench_row()) {
        g_rdPerf.rowReplaced++; /* the bench's row: a count's box cut */
    }
    if (!s_cb.said) {
        s_cb.said = true;
        rd__log("shadow composites over the last shadow box: on (%s): the count's box %d..%d x "
                "%d..%d of %ux%u cut to %d..%d x %d..%d, the box read %u GS pixels wider, frame "
                "%u (not exact where a shadow leaves it; reported once)",
                rd__tr_forced() == RD_TR_V124_COMP_BOX ? "the bench's row" : "ICO_RD_COMP_BOX=prev",
                was.x0, was.x1, was.y0, was.y1, w, h, c.x0, c.x1, c.y0, c.y1,
                (unsigned)RD_CB_MARGIN, g_rd.replayCounter);
    }
    return true;
}

void rd__comp_box_line(void)
{
    const uint64_t counts = __atomic_exchange_n(&s_cbBlk.counts, 0, __ATOMIC_RELAXED);
    const uint64_t cut = __atomic_exchange_n(&s_cbBlk.cut, 0, __ATOMIC_RELAXED);
    const uint64_t differ = __atomic_exchange_n(&s_cbBlk.differ, 0, __ATOMIC_RELAXED);
    const uint64_t rd = __atomic_exchange_n(&s_cbBlk.read, 0, __ATOMIC_RELAXED);
    const uint64_t tc = __atomic_exchange_n(&s_cbBlk.texCut, 0, __ATOMIC_RELAXED);
    const uint64_t ta = __atomic_exchange_n(&s_cbBlk.texAll, 0, __ATOMIC_RELAXED);
    if (counts == 0 && rd == 0) {
        return; /* off, or no count: nothing to say each 10 s */
    }
    fprintf(stderr,
            "window: composites over the last shadow box: %llu of %llu counts cut to the last box "
            "(%.1f %% of the volumes' box's GS pixels), %llu with the shadow outside the box they "
            "were cut to (those pictures differ), %llu read\n",
            (unsigned long long)cut, (unsigned long long)counts,
            ta ? 100.0 * (double)tc / (double)ta : 0.0, (unsigned long long)differ,
            (unsigned long long)rd);
}
