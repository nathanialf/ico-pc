/* rd_ring.c: the upload ring's size, estimate and growth (rd_ring.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_ring.h"
#include "rd_batch_cull.h"
#include "rd_diag_notes.h" /* the grow line's words */
#include "rd_mblur_axis.h"
#include "rd_mesh.h"
#include "rd_native.h"
#include "rd_plain_draw.h"
#include "rd_tex_need.h"
#include "rd_velocity.h"
#include "rd_vtx_pos.h"
#include "rd_vu_compact.h"
#include "rd_vu_share.h"
#include "rd_vu_skin_check.h"
#include "rd_zero_cut.h"
#include "shader_consts.h"

uint64_t g_rdRingFailOver; /* rd_internal.h: a test's refusal of larger rings */
double g_rdRingMakeMs;     /* rd_ring.h: a test's time for making a ring */

/* the replay's own blocks (FrameCB, the post effects' DrawCBs, the pre-pass's),
   and what is kept free for them at every command of the walk */
#define RING_BASE (64u * 1024u)
/* rings a picture's growths can leave until its slot comes round: each
   growth but the tests' (ICO_RD_FAKE_RING_EVERY) at least doubles, so 14
   would do for 4 MB to 64 GB */
#define RING_KEPT 32

/* each slot's ring: when it was made, when last asked for (the grow
   line's words, rd_diag_notes.h) */
static RdRingNote s_note[RHI_FRAMES_IN_FLIGHT];

static struct {
    RhiBuffer kept[RHI_FRAMES_IN_FLIGHT][RING_KEPT];
    uint32_t keptN[RHI_FRAMES_IN_FLIGHT];
    uint64_t used[RHI_FRAMES_IN_FLIGHT]; /* the bytes the slot's last picture wrote */
    RdRingTerms t;                       /* the last estimate */
    /* the last estimate's pre-pass: the most its entries can write, and the
       most one command of the walk can */
    uint64_t prepass, cmdMax;
    uint64_t rest;   /* the present's overlay and the checks', free until the end */
    uint64_t likely; /* the bytes the estimate says are written */
    uint64_t moved;  /* the bytes this picture wrote into rings a growth left */
    bool refused;    /* a larger ring refused in this picture: not asked for again in it */
    bool estimated;  /* this picture's need is rd__estimate_ring's */
    bool force;      /* the tests' next room is a new ring whatever is left */
    uint32_t since;  /* commands since the last ring (the tests' ICO_RD_FAKE_RING_EVERY) */
    uint32_t lines;
    /* the shrink (rd__ensure_ring): the most a slot's pictures needed while
       they counted, whether it shrank since it last grew, and what the last
       ring took to make */
    uint64_t smallMost[RHI_FRAMES_IN_FLIGHT];
    bool shrunk[RHI_FRAMES_IN_FLIGHT];
    double makeMs;
    RdRingCounts n;
} s;

/* the 10 s line's figures: the render thread adds, the window's takes */
static struct {
    uint64_t cap[RHI_FRAMES_IN_FLIGHT];
    uint64_t peak, est;
    uint32_t pictures, grown, mid, past;
    uint32_t us, maxUs;
} s_block;

#define LOAD(x) __atomic_load_n(&(x), __ATOMIC_RELAXED)
#define STORE(x, v) __atomic_store_n(&(x), (v), __ATOMIC_RELAXED)
#define ADD(x, v) (void)__atomic_fetch_add(&(x), (v), __ATOMIC_RELAXED)
#define TAKE(x) __atomic_exchange_n(&(x), 0, __ATOMIC_RELAXED)

uint64_t rd__ring_terms_sum(const RdRingTerms *t)
{
    return t->base + t->screen + t->blocks + t->lists + t->streams + t->mesh + t->tex + t->other;
}

const RdRingTerms *rd__ring_terms(void)
{
    return &s.t;
}

/* the tests' ICO_RD_FAKE_RING=<KB>: the estimate's commands count as so many
   KB whatever they are, so the ring is too small in the middle of a picture;
   0 none.  Read once a run */
static uint64_t fakeCommands(void)
{
    static int64_t fake = -1;
    if (fake < 0) {
        const char *e = getenv("ICO_RD_FAKE_RING");
        fake = e ? (int64_t)strtoul(e, NULL, 10) * 1024 : 0;
        if (fake) {
            fprintf(stderr,
                    "rd: the upload ring starts with %lld KB for a picture's commands "
                    "(ICO_RD_FAKE_RING, the tests)\n",
                    (long long)(fake / 1024));
        }
    }
    return (uint64_t)fake;
}

/* the tests' ICO_RD_FAKE_RING_EVERY=<n>: a new ring of the same size takes
   over before every nth command of the walk, up to the rings a slot keeps; 0
   none.  Read once a run */
static uint32_t fakeEvery(void)
{
    static int64_t every = -1;
    if (every < 0) {
        const char *e = getenv("ICO_RD_FAKE_RING_EVERY");
        every = e ? (int64_t)strtoul(e, NULL, 10) : 0;
        if (every) {
            fprintf(stderr,
                    "rd: a new upload ring before every %lld commands "
                    "(ICO_RD_FAKE_RING_EVERY, the tests)\n",
                    (long long)every);
        }
    }
    return (uint32_t)every;
}

/* ------------------------------------------------------------ the need */

/* the vertices n of a prim expand to (rd_replay.c expand) */
static uint64_t expanded(uint8_t prim, uint64_t n)
{
    return prim == RD_PRIM_POINTS                               ? n * 6u
           : prim == RD_PRIM_LINES || prim == RD_PRIM_TRIANGLES ? n
           : prim == RD_PRIM_LINE_STRIP                         ? n * 2u
                                                                : n * 3u;
}

/* the bytes a draw's uniform blocks take with their alignment */
static uint64_t blockBytes(uint64_t size, uint64_t align)
{
    return size + align;
}

/* the indices of the command's own batches, a sheet's appended tiles with
   them */
static uint64_t rangeIndices(const RdMeshRec *m, const RdVuPayload *p)
{
    if (!m->batches || p->firstBatch >= m->batchCount) {
        return m->indexCount;
    }
    uint32_t last = p->firstBatch + p->batchCount;
    if (last > m->batchCount || p->batchCount == 0) {
        return m->indexCount - m->batches[p->firstBatch].firstIndex;
    }
    const RdVuBatchRec *b = &m->batches[last - 1u];
    return (uint64_t)b->firstIndex + b->indexCount - m->batches[p->firstBatch].firstIndex;
}

/* whether m's bytes come from this replay's ring: the device copy missing or
   old, or made anew for a list or stream the upload is about to add
   (rd_vu_share.c, rd_vtx_pos.c consider) */
static bool meshUploads(const RdMeshRec *m)
{
    return m->transient || !m->gpuChunk || m->gpuDirty || !m->shareTried ||
           (!m->posTried && rd__vtx_pos_on());
}

/* A VU command's bytes.  worst: the most it can write in the walk, a code 36
 * command drawn a batch at a time, four passes a draw; else as it is most
 * likely drawn: once in two passes, a code 36 command a batch at a time only
 * where the native draw does not take it.  *pre: the most the pre-pass
 * writes for it (part of the total where the pre-pass is on) */
static void vuNeed(const RdFrame *f, const RdCmd *c, bool worst, RdRingTerms *t, uint64_t *pre)
{
    const uint64_t a = rhi_limits()->uniformAlign;
    const uint64_t vuCB = blockBytes(sizeof(IcoVuCB), a), drawCB = blockBytes(sizeof(IcoDrawCB), a);
    RdVuPayload p;
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    const RdMeshRec *m = c->type <= RDC_SKINNED ? rd__mesh_rec(c->u[0]) : NULL;
    const uint64_t batches = p.batchCount ? p.batchCount : m ? m->batchCount : 1u;
    const bool cut = p.clip == RD_VU_CLIP_SCISSOR && c->type != RDC_PARTICLES;
    const bool native = rd_native_draw_mode() == RD_NATIVE_DRAW_ON && !rd__native_held();
    uint64_t draws = 1, passes = 2;
    if (worst) {
        /* the once draw refused, then the cut and the kick draws */
        draws = c->type == RDC_PARTICLES ? RD_ZC_RUNS : cut ? 2u * batches + 1u : 2u;
        passes = 8; /* vuDraw's plan */
    } else if (cut && !native) {
        draws = 2u * batches;
    }
    t->blocks += draws * (vuCB + passes * drawCB + 32u);
    uint64_t blocks = 0, streams = 0;
    /* the bones, or the card verdicts (vuSource: none under the camera rule,
       where one zero block serves every other draw) */
    if (p.boneQw || !rd__region_camera()) {
        streams += blockBytes(sizeof(IcoVuBoneCB), a);
    }
    streams += (uint64_t)p.streamQw * 16u + a;
    if (g_rd.vuPrepass) {
        /* an entry's stages (rd_replay_vu.c rd__vu_prepass: a particle
           command's two, else the vertices, the rule and the planes, two
           more under the ticks' cameras), each a VuCB and a table entry;
           their batches' DrawCBs, at worst one each; the compaction's */
        const uint64_t stages = c->type == RDC_PARTICLES                        ? 2u
                                : (c->u[3] & RD_VU_TICK_CAMERAS) != 0u || worst ? 5u
                                                                                : 3u;
        blocks += stages * (vuCB + 16u) + (worst ? stages : 1u) * drawCB;
        if (worst && rd__vu_compact_active()) {
            blocks += vuCB + (cut ? 2u * batches : 1u) * drawCB;
        }
    }
    if (c->type != RDC_PARTICLES && (c->u[3] & RD_VU_PREV) != 0u) {
        /* the velocity ("The velocity pass"): the second record's VuCB,
           bones, stream and entry, a VuCB a velocity draw, the pass's
           DrawCB */
        blocks += vuCB + 32u + drawCB;
        streams += blockBytes(sizeof(IcoVuBoneCB), a) + (uint64_t)p.streamQw * 16u + a;
        t->blocks += draws * vuCB;
    }
    if (c->type == RDC_GRID) {
        /* its list, the native draw's shared one, and the merged run's */
        const uint64_t n = p.vertsPerBatch > 2u ? batches * (p.vertsPerBatch - 2u) * 12u : 0u;
        t->lists += 2u * n + 32u + rd__vtx_pos_grid_ring_bytes(p.batchCount, p.vertsPerBatch);
    } else if (m) {
        /* its range once more in a merged run (a cut and a kick draw take it
           twice) */
        t->lists += rangeIndices(m, &p) * 4u * (cut && (worst || !native) ? 2u : 1u) + 16u;
        t->lists += rd__bc_ring_bytes(c); /* its batches left, a list of their own */
        /* the tests' plain draw's corners and lists (rd_plain_draw.h) */
        const uint64_t plain = rd__plain_ring_bytes(m->indexCount);
        blocks += plain;
    }
    t->blocks += blocks;
    t->streams += streams;
    if (pre) {
        *pre += blocks + streams;
    }
}

/* Command c's bytes, but its mesh's (rd__estimate_ring counts a mesh once) */
static void cmdNeed(const RdFrame *f, const RdCmd *c, bool aa1, bool worst, RdRingTerms *t,
                    uint64_t *pre)
{
    const RhiLimits *lim = rhi_limits();
    const uint64_t a = lim->uniformAlign, drawCB = blockBytes(sizeof(IcoDrawCB), a);
    t->base += 4u * a;
    if (c->type == RDC_SCREEN) {
        const uint64_t n = c->u[1];
        if (worst) {
            /* an expanded vertex in every form, 7 vertices each under AA1 */
            t->screen += n * 6u * (sizeof(IcoSpriteVertex) + sizeof(IcoSpritePlaneVertex)) + 64u;
            t->screen += aa1 ? n * 6u * 7u * sizeof(IcoSpriteAa1Vertex) : 0u;
        } else {
            const uint8_t prim = c->b[0];
            const bool tri = prim >= RD_PRIM_TRIANGLES && prim <= RD_PRIM_TRIANGLE_FAN;
            const bool line = prim == RD_PRIM_LINES || prim == RD_PRIM_LINE_STRIP;
            /* a triangle's planes, a sprite's STQ form */
            uint64_t size = tri ? sizeof(IcoSpritePlaneVertex) : sizeof(IcoSpriteStqVertex);
            if (aa1 && (tri || line) && size < 7u * sizeof(IcoSpriteAa1Vertex)) {
                size = 7u * sizeof(IcoSpriteAa1Vertex);
            }
            t->screen += expanded(prim, n) * size + 16u;
        }
    } else if (c->type == RDC_SHADOW_STRIP) {
        /* the triangles, or a strip's 3 (n - 2) */
        t->screen += ((uint64_t)c->u[0] * 3u + c->u[3]) * sizeof(IcoSpriteVertex) + 64u;
    } else if (c->type == RDC_SHADOW_RESOLVE) {
        t->screen += (RD_SHADOW_RESOLVE_PASSES + 1u) * drawCB;
    } else if (c->type == RDC_POST_STUB && c->b[0] == RD_POST_FOG) {
        /* the fog: the sprite, the LUT upload, two DrawCBs */
        t->screen += 6u * sizeof(IcoSpriteVertex) + 16u + 256u * 4u + lim->copyRowPitchAlign +
                     lim->copyOffsetAlign + 2u * drawCB;
    } else if (c->type >= RDC_MESH && c->type <= RDC_PARTICLES) {
        vuNeed(f, c, worst, t, pre);
    }
}

uint64_t rd__estimate_ring(const RdFrame *f, int keep, bool look)
{
    const uint64_t a = rhi_limits()->uniformAlign;
    RdRingTerms *t = &s.t;
    memset(t, 0, sizeof(*t));
    s.prepass = s.cmdMax = 0;
    t->base = RING_BASE;
    uint64_t meshInWalk = 0; /* the interpolation's copies: the ring's in the pre-pass or walk */
    bool aa1 = f->startState.aa1 != 0;
    for (int l = rd__first_list(keep); l < RD_LIST_COUNT; l++) {
        const RdCmdList *cl = &f->lists[l];
        for (uint32_t i = 0; i < cl->count; i++) {
            const RdCmd *c = &cl->cmds[i];
            if (look) {
                rd__tex_need_cmd(c); /* a changed texture it samples (rd_tex_need.h) */
            }
            if (c->type == RDC_AA1) {
                aa1 = c->b[0] != 0;
            }
            cmdNeed(f, c, aa1, false, t, NULL);
            RdRingTerms w = {0};
            cmdNeed(f, c, aa1, true, &w, &s.prepass);
            uint64_t most = rd__ring_terms_sum(&w);
            RdMeshRec *m =
                c->type == RDC_MESH || c->type == RDC_SKINNED ? rd__mesh_rec(c->u[0]) : NULL;
            if (m && m->vu && meshUploads(m)) {
                /* its stream, marks and index lists, the shared vertices'
                   list wherever the upload may write it (rd_vu_share.h: the
                   same count the writes take) */
                RdVuPayload p;
                memcpy(&p, f->payload + c->u[1], sizeof(p));
                const uint64_t b = rd__mesh_ring_bytes(m, c, &p, a);
                most += b;
                if (m->ringCounted != g_rd.replayCounter) {
                    m->ringCounted = g_rd.replayCounter;
                    t->mesh += b;
                    meshInWalk += m->transient ? b : 0u;
                }
            }
            s.cmdMax = most > s.cmdMax ? most : s.cmdMax;
        }
    }
    rd__tex_need_end();
    s.prepass += meshInWalk;
    t->tex = rd__texture_ring_bytes();
    /* the skin check's probes and copies (rd_vu_skin_check.c rd__vu_skin_end),
       the motion blur's table (rd_mblur_axis.c), the overlay */
    s.rest = rd__vu_skin_ring_bytes() + rd__overlay_ring_bytes();
    t->other = s.rest + rd__mblur_axis_ring_bytes();
    const uint64_t ups = t->mesh + t->tex + t->other;
    uint64_t cmds = rd__ring_terms_sum(t) - ups;
    cmds += cmds / 4u; /* what the likely form of a draw does not count: exact
                          blends, snapshots, a second pass pair */
    const uint64_t fake = fakeCommands();
    s.likely = ups + (fake ? fake : cmds);
    /* and what the safeguard keeps free: before the last command the most a
       command can write (rd__ring_short), before the pre-pass the most its
       entries can (rd__ring_room_prepass), RING_BASE with each */
    const uint64_t walk = s.likely + RING_BASE + s.cmdMax;
    const uint64_t pre = g_rd.vuPrepass ? ups + RING_BASE + s.prepass : 0u;
    s.estimated = true;
    return fake ? s.likely : walk > pre ? walk : pre;
}

/* ------------------------------------------------------------ the ring */

static void destroyKept(uint32_t slot)
{
    for (uint32_t i = 0; i < s.keptN[slot]; i++) {
        rhi_destroy_buffer(s.kept[slot][i]);
    }
    s.keptN[slot] = 0;
}

/* The slot's ring of cap bytes.  A new one is made before the old one goes.
 * mid: in the middle of a picture.  The old ring is then kept until the slot
 * comes round, as the commands recorded so far read it, and the new one
 * starts empty: nothing is copied (the mapping is for writing: a read of it
 * is undefined on OpenGL and Direct3D 12 and slow on Vulkan), and whatever
 * remembers a place in the ring forgets it (rd__replay_ring_moved) */
static bool newRing(uint64_t cap, bool mid)
{
    const uint32_t slot = rd__ring_slot();
    if ((g_rdRingFailOver && cap > g_rdRingFailOver) || (mid && s.keptN[slot] >= RING_KEPT)) {
        return false;
    }
    const double t0 = rd__now_ms();
    const RhiBuffer b = rhi_create_buffer(&(RhiBufferDesc){
        cap,
        RHI_BUF_VERTEX | RHI_BUF_INDEX | RHI_BUF_UNIFORM | RHI_BUF_STORAGE_READ | RHI_BUF_COPY_SRC,
        RHI_MEM_UPLOAD, "rd ring"});
    uint8_t *map = b.id ? rhi_map_buffer(b) : NULL;
    if (!map) {
        if (b.id) {
            rhi_destroy_buffer(b);
        }
        return false;
    }
    if (fakeCommands() || fakeEvery()) {
        memset(map, 0xFF, (size_t)cap); /* the tests': a byte read before it is written shows */
    }
    if (mid) {
        s.kept[slot][s.keptN[slot]++] = g_rd.ring[slot];
    } else if (g_rd.ring[slot].id) {
        rhi_destroy_buffer(g_rd.ring[slot]); /* deferred: this slot's last use may be in flight */
    }
    g_rd.ring[slot] = b;
    g_rd.ringMap[slot] = map;
    g_rd.ringCap[slot] = cap;
    STORE(s_block.cap[slot], cap);
    if (mid) {
        s.moved += rd__ring_at();
        rd__replay_ring_moved();
    }
    s.makeMs = rd__now_ms() - t0;
    rd_ring_note_made(&s_note[slot], rd__now_ms());
    return true;
}

static unsigned kb(uint64_t b)
{
    return (unsigned)((b + 1023u) >> 10);
}

/* the size a ring of `have` bytes doubles to for `need` */
static uint64_t ringDoubled(uint64_t have, uint64_t need)
{
    uint64_t cap = have ? have : 4u << 20;
    while (cap < need) {
        cap *= 2;
    }
    return cap;
}

uint64_t rd__ring_growth(uint64_t more)
{
    /* the last picture's need but its textures, and what the safeguard keeps */
    const uint64_t rest = rd__ring_terms_sum(&s.t) - s.t.tex + RING_BASE + s.cmdMax;
    uint64_t sum = 0;
    for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        sum += ringDoubled(g_rd.ringCap[i], rest + more) - g_rd.ringCap[i];
    }
    return sum;
}

/* The slot's ring grown to hold need bytes, doubling (else the size itself,
   where the doubled one cannot be had: issue 87, a full PCIe BAR window) */
static bool grow(uint64_t need, bool mid)
{
    const uint32_t slot = rd__ring_slot();
    const uint64_t have = g_rd.ringCap[slot];
    uint64_t cap = ringDoubled(have, need);
    const uint64_t exact = (need + (1u << 20) - 1) & ~(uint64_t)((1u << 20) - 1);
    if (fakeCommands() && !mid) {
        cap = (need + 0xFFFFu) & ~(uint64_t)0xFFFFu; /* the tests': no larger than asked */
    }
    const RdRingNote old = s_note[slot];
    const double t0 = rd__now_ms();
    const bool ok = newRing(cap, mid) || (exact < cap && newRing(exact, mid));
    const double ms = rd__now_ms() - t0;
    /* the first 40 lines of a run, then every 20th: a ring that grows is
       rare, one that grows and shrinks for hours must not fill the log */
    const bool say = s.lines < 40u || s.lines % 20u == 0u;
    s.lines++;
    if (!ok) {
        if (say) {
            rd__log("the upload ring of frame slot %d could not grow to %llu MB (this frame needs "
                    "%llu MB; it keeps %llu MB)",
                    (int)slot, (unsigned long long)(cap >> 20), (unsigned long long)(need >> 20),
                    (unsigned long long)(have >> 20));
        }
        return false;
    }
    s.n.grown++;
    s.n.mid += mid;
    s.shrunk[slot] = false;
    s.n.growMs += ms;
    s.n.growMaxMs = ms > s.n.growMaxMs ? ms : s.n.growMaxMs;
    ADD(s_block.grown, 1u);
    ADD(s_block.mid, mid);
    const uint32_t us = (uint32_t)(ms * 1000.0);
    ADD(s_block.us, us);
    if (us > LOAD(s_block.maxUs)) {
        STORE(s_block.maxUs, us);
    }
    if (say) {
        char was[128];
        (void)rd_ring_note_text(&old, have, rd__now_ms(), was, sizeof was);
        const RdRingTerms *t = &s.t;
        rd__log("the upload ring of frame slot %d grows to %llu MB%s in %.1f ms (this frame needs "
                "%llu KB%s); the slot's last picture wrote %u KB; the estimate in KB: 2D %u, "
                "blocks %u, lists %u, streams %u, meshes %u, textures %u, the rest %u",
                (int)slot, (unsigned long long)(g_rd.ringCap[slot] >> 20),
                mid ? " in the middle of a picture" : "", ms,
                (unsigned long long)((need + 1023u) >> 10), was, kb(s.used[slot]), kb(t->screen),
                kb(t->blocks), kb(t->lists), kb(t->streams), kb(t->mesh), kb(t->tex),
                kb(t->base + t->other));
    }
    return true;
}

/* The size a slot's ring shrinks to: the pictures counted needed at most
   `most` bytes, twice that in the start size's doublings, not under the floor */
static uint64_t shrinkTo(uint64_t most)
{
    uint64_t cap = RD_RING_SHRINK_FLOOR;
    while (cap < most * 2u) {
        cap *= 2u;
    }
    return cap;
}

/* whether the bytes a shrink frees are worth a new ring in the middle of
   play: where making a ring costs little here (the last one's time), or
   where the bytes are a large part of the device's memory budget */
static bool shrinkPays(uint64_t freed)
{
    const double ms = g_rdRingMakeMs > 0.0 ? g_rdRingMakeMs : s.makeMs;
    if (ms <= RD_RING_SHRINK_MS) {
        return true;
    }
    RhiStats st;
    rhi_get_stats(&st);
    return st.videoMemBudget != 0u && freed >= st.videoMemBudget / RD_RING_SHRINK_PART;
}

/* The slot's ring of at least `need` bytes; when it cannot be had the old
   ring stays and the next frame that fits draws */
bool rd__ensure_ring(uint64_t need)
{
    const uint32_t slot = rd__ring_slot();
    const uint64_t have = g_rd.ringCap[slot];
    if (!s.estimated) {
        s.likely = need; /* a picture without a replay: a film's, a start-up check's */
    }
    s.estimated = false;
    if (have < need) {
        g_rd.ringSmall[slot] = 0;
        const bool ok = grow(need, false);
        rd_ring_note_use(&s_note[slot], rd__now_ms(), need);
        return ok;
    }
    rd_ring_note_use(&s_note[slot], rd__now_ms(), need); /* two stores a replay */
    /* a ring that grew for a stage change's burst (68 MB needed, 128 MB
       held) stays in video memory for good, which a 1 GB card pays for in
       fence waits (issue 126): after RD_RING_SHRINK_REPLAYS replays in a row
       of this slot needing, and writing, under a quarter of it, it is remade
       once, at the size they need (newRing's deferred destroy covers the old
       one's frames in flight), and not again until it has grown.  A new
       buffer in calm play is a stop where each call is slow, so there the
       ring is kept (shrinkPays) */
    const uint64_t most = need > s.used[slot] ? need : s.used[slot];
    if (most >= have / 4u) {
        g_rd.ringSmall[slot] = 0;
        return true;
    }
    if (g_rd.ringSmall[slot] == 0u || most > s.smallMost[slot]) {
        s.smallMost[slot] = most;
    }
    if (++g_rd.ringSmall[slot] < RD_RING_SHRINK_REPLAYS) {
        return true;
    }
    g_rd.ringSmall[slot] = 0;
    const uint64_t to = shrinkTo(s.smallMost[slot]);
    if (s.shrunk[slot] || to >= have) {
        return true;
    }
    s.shrunk[slot] = true; /* asked once a growth, made or not */
    if (!shrinkPays(have - to)) {
        rd__log("the upload ring of frame slot %d stays at %llu MB (%u replays needed at most %u "
                "KB): the last ring took %.1f ms to make here",
                (int)slot, (unsigned long long)(have >> 20), RD_RING_SHRINK_REPLAYS,
                kb(s.smallMost[slot]), g_rdRingMakeMs > 0.0 ? g_rdRingMakeMs : s.makeMs);
        return true;
    }
    const double t0 = rd__now_ms();
    if (newRing(to, false)) {
        s.n.shrunk++;
        rd__log("the upload ring of frame slot %d shrinks from %llu to %llu MB in %.1f ms (%u "
                "replays needed at most %u KB)",
                (int)slot, (unsigned long long)(have >> 20), (unsigned long long)(to >> 20),
                rd__now_ms() - t0, RD_RING_SHRINK_REPLAYS, kb(s.smallMost[slot]));
    }
    return true;
}

/* a larger ring in the middle of a picture with `need` bytes free.  What the
   commands still to come read of the old one's bytes (the pre-pass's bones
   and streams) is written again into the new one, so its room is counted */
static bool growMid(uint64_t need)
{
    s.refused = !grow(rd__ring_at() + need, true);
    s.since = 0;
    return !s.refused;
}

bool rd__ring_room(uint64_t need)
{
    const bool force = s.force;
    s.force = false;
    if (!force && rd__ring_at() + need <= g_rd.ringCap[rd__ring_slot()]) {
        return true;
    }
    return !s.refused && growMid(need);
}

uint64_t rd__ring_short(const RdFrame *f, const RdCmd *c, bool aa1, uint64_t held)
{
    const uint32_t slot = rd__ring_slot();
    const uint64_t at = rd__ring_at(), cap = g_rd.ringCap[slot];
    uint64_t left = cap > at ? cap - at : 0u;
    const uint64_t base = RING_BASE + s.rest + held;
    if (fakeEvery() && ++s.since >= fakeEvery() && s.keptN[slot] < RING_KEPT) {
        left = 0; /* the tests': as if it were full */
        s.force = true;
    }
    if (left >= base + s.cmdMax || c->type == RDC_NOP) {
        return 0; /* any command of the frame fits */
    }
    RdRingTerms t = {0};
    cmdNeed(f, c, aa1, true, &t, NULL);
    const RdMeshRec *m =
        c->type == RDC_MESH || c->type == RDC_SKINNED ? rd__mesh_rec(c->u[0]) : NULL;
    if (m && m->vu && (!m->gpuChunk || m->gpuDirty || m->transient) &&
        (m->replaySeen != g_rd.replayCounter || m->ringId != g_rd.ring[slot].id)) {
        RdVuPayload p;
        memcpy(&p, f->payload + c->u[1], sizeof(p));
        t.mesh = rd__mesh_ring_bytes(m, c, &p, rhi_limits()->uniformAlign);
    }
    const uint64_t need = base + rd__ring_terms_sum(&t);
    return left >= need || s.refused ? 0u : need;
}

bool rd__ring_room_prepass(uint64_t meshTook)
{
    /* a mesh the arena had no room for is the ring's too */
    const uint64_t mesh = s.t.mesh > meshTook ? s.t.mesh - meshTook : 0u;
    const uint32_t mid = s.n.mid;
    if (g_rd.vuPrepass) {
        (void)rd__ring_room(RING_BASE + s.rest + s.prepass + mesh);
    }
    return s.n.mid != mid;
}

void rd__ring_begin(void)
{
    destroyKept(rd__ring_slot());
    s.refused = false;
    s.moved = 0;
    s.since = 0;
}

void rd__ring_end(uint64_t used)
{
    used += s.moved; /* the rings a growth left, too */
    if (used > s.likely) {
        s.n.past++;
        ADD(s_block.past, 1u);
    }
    const double use = s.likely ? (double)used / (double)s.likely : 0.0;
    s.n.use = use > s.n.use ? use : s.n.use;
    s.used[rd__ring_slot()] = used;
    ADD(s_block.pictures, 1u);
    if (used > LOAD(s_block.peak)) {
        STORE(s_block.peak, used);
    }
    if (s.likely > LOAD(s_block.est)) {
        STORE(s_block.est, s.likely);
    }
}

void rd__ring_shutdown(void)
{
    for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        destroyKept(i);
        STORE(s_block.cap[i], 0u);
    }
    memset(&s, 0, sizeof(s));
    memset(s_note, 0, sizeof(s_note));
}

void rd__ring_counts(RdRingCounts *out)
{
    *out = s.n;
}

int rd_ring_block(char *out, size_t size)
{
    if (size) {
        out[0] = '\0';
    }
    const uint32_t n = TAKE(s_block.pictures), grown = TAKE(s_block.grown);
    const uint32_t mid = TAKE(s_block.mid), past = TAKE(s_block.past), us = TAKE(s_block.us),
                   maxUs = TAKE(s_block.maxUs);
    const uint64_t peak = TAKE(s_block.peak), est = TAKE(s_block.est);
    if (n == 0u) {
        return 0;
    }
    uint64_t held = 0;
    for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        held += LOAD(s_block.cap[i]);
    }
    return snprintf(
        out, size,
        "upload ring: %u MB held over %u frame slots; the most a picture wrote %u KB, "
        "the most estimated %u KB (%u pictures past it); %u growths (%u in the middle of a picture), %.1f "
        "ms in all, the longest %.1f ms",
        (unsigned)(held >> 20), (unsigned)RHI_FRAMES_IN_FLIGHT, kb(peak), kb(est), past, grown, mid,
        us / 1000.0, maxUs / 1000.0);
}
