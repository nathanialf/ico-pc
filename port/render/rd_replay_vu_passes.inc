/* rd_replay_vu_passes.inc: the pre-pass's batches (preBatchesDraw and its
 * items) and the velocity pass (vuVelBegin to vuVelMaybe), included by
 * rd_replay_vu.c after the record passes' end, where they stood (moved
 * unchanged to keep rd_replay_vu.c under the 256 KiB file cap, as
 * rd_replay_aa1.inc does for rd_replay.c; the file's statics are this
 * text's). */

/* ------------------------------------------------ the pre-pass's batches
 * docs/port/VU1_PROGRAMS.md, "The pre-pass's batches".  Under g_rd.vuPreBatch
 * a pass's entry draws (vuStageDraw's: one an entry and stage) become items:
 * each still copies its VuCB (vu_tri.w its stage's) into the ring as
 * vuStageDraw does, with its VuBoneCB there already (vuSource); the items
 * are ordered by (stage key, FrameCB, group 1), the record's order kept
 * within each, and each run of up to RD_VU_PRE_BATCH_MAX items with the same
 * three is one point draw through the stage's batch build
 * (vu_X_batch_pre_vs): its table, a uint4 an item (the item's first
 * SV_VertexID in the draw, its VuCB's and VuBoneCB's float4 in the ring),
 * copied into the ring; its DrawCB (b1, which no record stage reads
 * otherwise) aux0.x the table's float4 in the ring, aux0.y its items.  The
 * shaders read the ring at t5 (vu_common.hlsli vu_ring,
 * vu_pre_batch_entry), the same bytes the cbuffers would hold, so each
 * entry writes the words it writes in its own draw, at the same texels; the
 * items of a pass write disjoint texels, so their order does not change
 * the record. */
#define RD_VU_PRE_BATCH_MAX 64u /* vu_common.hlsli VU_PRE_BATCH_MAX */

typedef struct PreItem {
    VuPre *e;
    RhiBindGroup g1;
    uint64_t vOff;  /* its VuCB in the ring */
    uint32_t count; /* its points */
    uint32_t seq;   /* its place in the record's order */
    RdPipeKeyInt key;
} PreItem;

static PreItem *s_items;
static uint32_t s_itemCap, s_itemN;
static uint32_t *s_itemOrder;

uint32_t rd__vu_prepass_entry_draws(void)
{
    return s_preEntryDraws;
}

/* room for n more items; false when it cannot be had */
static bool preItemsReserve(uint32_t n)
{
    if (s_itemN + n <= s_itemCap) {
        return true;
    }
    uint32_t cap = s_itemCap ? s_itemCap : 512u;
    while (cap < s_itemN + n) {
        cap *= 2u;
    }
    PreItem *items = realloc(s_items, (size_t)cap * sizeof(*items));
    if (!items) {
        return false;
    }
    s_items = items;
    uint32_t *order = realloc(s_itemOrder, (size_t)cap * sizeof(*order));
    if (!order) {
        return false;
    }
    s_itemOrder = order;
    s_itemCap = cap;
    return true;
}

/* entry e's draw of the stage key with VuCB vcb (vu_tri.w = w) as an item:
 * its group 1 (vu_draw.x), its VuCB in the ring; false when it could not be
 * (the ring full, its VuCB or VuBoneCB past what t5 binds, no group) */
static bool preItem(VuPre *e, IcoVuCB *vcb, const RdPipeKeyInt *key, uint32_t w, uint32_t count,
                    PreItem *out)
{
    vcb->tri[3] = w;
    if (g_rdWin.first && g_rdWin.filter == 1) {
        /* the loss bisect's MASK_MARKS (vuDraw's): every triangle unmarked */
        memset(vcb->mark, 0, sizeof(vcb->mark));
    }
    memset(out, 0, sizeof(*out));
    out->g1 = vuGroup(e->src.streamBuf, e->src.streamBufSize, e->src.streamOff, e->src.streamSize,
                      &vcb->draw[0]);
    out->vOff = cbCopy(vcb, sizeof(*vcb), rhi_limits()->uniformAlign);
    uint32_t at;
    if (!out->g1.id || !ringIndex(out->vOff, sizeof(IcoVuCB), &at) ||
        !ringIndex(e->src.bonesOff, sizeof(IcoVuBoneCB), &at)) {
        return false;
    }
    out->e = e;
    out->count = count;
    out->key = *key;
    return true;
}

/* the items' order: stage key (its vertex shader and colour mask, the only
   fields the record's keys differ in: rd__vu_stage_key), FrameCB, group 1,
   then the record's */
static int preItemCmp(const void *a, const void *b)
{
    const PreItem *x = &s_items[*(const uint32_t *)a], *y = &s_items[*(const uint32_t *)b];
    const uint32_t kx = (uint32_t)x->key.vs << 4 | x->key.gs.colorMask;
    const uint32_t ky = (uint32_t)y->key.vs << 4 | y->key.gs.colorMask;
    if (kx != ky) {
        return kx < ky ? -1 : 1;
    }
    if (x->e->frame.group.id != y->e->frame.group.id) {
        return x->e->frame.group.id < y->e->frame.group.id ? -1 : 1;
    }
    if (x->e->frame.offset != y->e->frame.offset) {
        return x->e->frame.offset < y->e->frame.offset ? -1 : 1;
    }
    if (x->g1.id != y->g1.id) {
        return x->g1.id < y->g1.id ? -1 : 1;
    }
    return x->seq < y->seq ? -1 : (x->seq > y->seq ? 1 : 0);
}

static bool preItemSameBatch(const PreItem *x, const PreItem *y)
{
    return x->key.vs == y->key.vs && x->key.gs.colorMask == y->key.gs.colorMask &&
           x->e->frame.group.id == y->e->frame.group.id &&
           x->e->frame.offset == y->e->frame.offset && x->g1.id == y->g1.id;
}

/* one batch: the items order[0 .. n) (n <= RD_VU_PRE_BATCH_MAX) as one point
 * draw: 1 drawn, 0 only its key named (rd__pipeline_gathering), -1 it could
 * not be drawn (the ring full, its pipeline missing) */
static int preBatchDraw(const uint32_t *order, uint32_t n)
{
    const PreItem *f = &s_items[order[0]];
    const RhiPipeline p = rd__get_pipeline(&f->key);
    if (!p.id) {
        return rd__pipeline_gathering() ? 0 : -1;
    }
    uint32_t tab[RD_VU_PRE_BATCH_MAX][4];
    uint32_t points = 0;
    for (uint32_t i = 0; i < n; i++) {
        const PreItem *it = &s_items[order[i]];
        tab[i][0] = points;
        tab[i][1] = (uint32_t)((it->vOff - s_ringBase) / 16u); /* in t5 (preItem) */
        tab[i][2] = (uint32_t)((it->e->src.bonesOff - s_ringBase) / 16u);
        tab[i][3] = 0;
        points += it->count;
    }
    const uint64_t ua = rhi_limits()->uniformAlign;
    const uint64_t tOff = cbCopy(tab, (uint64_t)n * 16u, 16);
    uint32_t tAt;
    if (!ringIndex(tOff, (uint64_t)n * 16u, &tAt)) {
        return -1;
    }
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.aux0[0] = tAt;
    cb.aux0[1] = n;
    cb.aux0[2] = points; /* a compute dispatch's point count (vu_common.hlsli VU_PRE_CS) */
    const uint64_t dOff = cbCopy(&cb, sizeof(cb), ua);
    if (dOff == ~0ull) {
        return -1;
    }
    /* VuCB and VuBoneCB bound at the first item's (the batch build reads
       neither: every item's are read through t5) */
    const uint32_t offs[3] = {(uint32_t)dOff, (uint32_t)f->vOff, (uint32_t)f->e->src.bonesOff};
    recDrawGap(); /* under the stores: a pass of its own after the first */
    rd__set_pipeline(rd__replay_cl(), p, &f->key);
    rd__bind_uniform(rd__replay_cl(), 0, f->e->frame); /* the commands' draws' FrameCB */
    rhi_cmd_set_bind_group_offsets(rd__replay_cl(), 1, f->g1, offs, 3);
    if (g_rdWin.first && g_rdWin.drawLast && g_rdWin.passes == g_rdWin.last) {
        /* the draw note: the batch's first command's, its class the
           program's own entry (rd__win_vu_note), the batch's points */
        const VuPre *e = f->e;
        g_rdVuCur.type = e->cmd->type;
        g_rdVuCur.prog = e->src.p.prog;
        g_rdVuCur.clip = e->src.p.clip;
        g_rdVuCur.batch = e->src.p.firstBatch;
        g_rdVuCur.index = NULL;
        g_rdVuCur.marks = NULL;
        g_rdVuCur.markCount = 0;
        g_rdVuCur.mesh = e->src.m ? e->src.m->name : NULL;
        rd__win_vu_note(0, &f->key, &e->src.vcb, e->src.vs, 0, e->first, points);
    }
    if (rd__vu_record_compute()) {
        rd__replay_dispatch(rd__replay_cl(), points); /* (points + 63) / 64 groups */
    } else {
        rd__replay_draw(rd__replay_cl(), points, 0, 1);
    }
    return 1;
}

/* the pass's items as batches; an item of a batch that could not be drawn
 * leaves its command to the old way (VuPre.rec 0); the draws made */
static uint32_t preBatchesDraw(void)
{
    const double t0 = rd__now_ms();
    for (uint32_t i = 0; i < s_itemN; i++) {
        s_itemOrder[i] = i;
    }
    qsort(s_itemOrder, s_itemN, sizeof(*s_itemOrder), preItemCmp);
    const double t1 = rd__now_ms();
    s_preT.sort += t1 - t0; /* the render CPU line's parts (rd_walk_cost.h) */
    uint32_t draws = 0;
    for (uint32_t i = 0; i < s_itemN;) {
        uint32_t n = 1;
        while (i + n < s_itemN && n < RD_VU_PRE_BATCH_MAX &&
               preItemSameBatch(&s_items[s_itemOrder[i]], &s_items[s_itemOrder[i + n]])) {
            n++;
        }
        const int drawn = preBatchDraw(&s_itemOrder[i], n);
        if (drawn >= 0) {
            draws += (uint32_t)drawn;
        } else {
            for (uint32_t k = 0; k < n; k++) {
                s_items[s_itemOrder[i + k]].e->rec = 0; /* drawn the old way */
            }
        }
        i += n;
    }
    s_itemN = 0;
    s_preT.draws += rd__now_ms() - t1;
    return draws;
}

/* ------------------------------------------------------ the velocity pass
 * docs/port/RENDER.md, "Velocity"; rd_velocity.h.  While the temporal
 * upscaler's switch is on, each mesh, skinned or grid command of list 0
 * drawn into SCENE with its depth writes on, recorded by the pre-pass and
 * carrying a VuPrevCB (rd__velocity_prev), has its vertices recorded twice
 * in pass V: through its own VuCB at its base (as ever) and through its
 * VuPrevCB at prevBase, the next count texels (vuVelClone: the same pre-pass
 * entry and pipeline, VuCB's memory, VuBoneCB's bones and a grid's stream
 * the VuPrevCB's; plane 0 of the record is the homogeneous position h
 * before the divide, unsnapped, and the frame group's offsets, the
 * jitter's included, are applied after it, in vu_homogeneous_position).
 * Each draw vuDraw makes of such a command through vu_main_vs is noted
 * (vuVelNote: its FrameCB, group 1 with a copy of its VuCB whose mark.w is
 * prevBase - base, its index range).  When the walk has left list 0 (the
 * first VU flush or VU command of a later list, vuVelMaybe), the pass
 * draws them again into VELOCITY, cleared to 0, through
 * vu_velocity_main_vs and velocity_ps with SCENE's depth read-only and
 * EQUAL: the pixels where the draw's surface is the one the scene kept get
 * its motion, every other pixel keeps 0.  Nothing of it runs while the
 * switch is off: no slot, no draw, no pass. */
static struct {
    uint32_t replay; /* g_rd.replayCounter of the pass's state */
    bool on;         /* this replay draws the pass */
    bool done;       /* the pass was drawn */
    uint32_t noRecord;
    uint64_t dOff; /* the pass's DrawCB (zeros; nothing in its shaders reads it) */
} s_vel;

typedef struct VelItem {
    RdUniform frame;
    RhiBindGroup g1;
    uint32_t offs[3];
    RhiBuffer ib;
    uint64_t ibOff;
    uint32_t first, count;
} VelItem;

static VelItem *s_velItems;
static uint32_t s_velN, s_velCap;
static VuPre *s_velPre; /* pass V's second records (s_pre's indices) */
static uint32_t s_velPreCap;
static const VuPre *s_velArm; /* the command doVuDraw draws, when it has a second record */

/* the replay's pass state (rd__vu_prepass, before the pre-pass's own) */
static void vuVelBegin(void)
{
    s_vel.replay = g_rd.replayCounter;
    s_vel.done = false;
    s_vel.noRecord = 0;
    s_vel.dOff = ~0ull;
    s_velN = 0;
    s_velArm = NULL;
    RhiTexture t;
    RhiState *st;
    uint32_t w, h;
    s_vel.on = rd__velocity_on() && rd__velocity_target(&t, &st, &w, &h) &&
               rd__velocity_pipeline().id != 0;
}

/* command c of list l under state st has a second record */
static bool vuVelWanted(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, int l)
{
    if (!s_vel.on) {
        return false;
    }
    if (l != 0 || c->type == RDC_PARTICLES) {
        rd__velocity_note_skip(0);
        return false;
    }
    if (st->ds.zwrite != RD_ZWRITE_ON) {
        rd__velocity_note_skip(1);
        return false;
    }
    const RdTargetRec *scene = &g_rd.targets[RD_TARGET_SCENE];
    if (rd__target_rec(st->color) != scene || rd__target_rec(st->depth) != scene) {
        rd__velocity_note_skip(2);
        return false;
    }
    return rd__velocity_prev(f, c) != NULL;
}

/* A new ring took over in the middle of the picture (rd_ring.h): t5 is it
 * from its first byte, and the blocks kept for later draws are written again
 * where one needs them */
void rd__vu_ring_moved(void)
{
    s_ringBase = 0;
    s_zeroBonesFor = 0;
    s_vel.dOff = ~0ull;
    rd__plain_ring_moved();
    rd__vu_skin_ring_moved();
}

/* entry e's bones and stream in the slot's ring: written again from the
 * command's payload where a new ring took over since the pre-pass; false
 * when they cannot be */
static bool vuPreAgain(const RdFrame *f, const VuPre *e)
{
    const uint32_t ring = g_rd.ring[rd__ring_slot()].id;
    if (e->ring == ring) {
        return true;
    }
    VuSource s;
    if (!vuSource(f, e->cmd, &s)) {
        return false;
    }
    VuPre *w = &s_pre[e - s_pre];
    w->ring = ring;
    w->src.bonesOff = s.bonesOff;
    w->src.streamBuf = s.streamBuf;
    w->src.streamBufSize = s.streamBufSize;
    w->src.streamOff = s.streamOff;
    w->src.streamSize = s.streamSize;
    w->src.indexBuf = s.indexBuf;
    w->src.indexOff = s.indexOff;
    w->src.vcb.mark[3] = s.vcb.mark[3]; /* the bones' place at t5 (the ring builds) */
    return true;
}

/* entry e's source with its VuPrevCB's memory, bones and stream; false when
 * the ring cannot hold them */
static bool vuVelSource(const RdFrame *f, const VuPre *e, VuSource *o)
{
    const uint8_t *pp = rd__velocity_prev(f, e->cmd);
    if (!pp) {
        return false;
    }
    RdVuPayload h;
    memcpy(&h, pp, sizeof(h));
    *o = e->src;
    memcpy(o->vcb.mem, pp + sizeof(RdVuPayload), sizeof(RdVuBlock));
    const uint8_t *bones = pp + sizeof(RdVuPayload) + sizeof(RdVuBlock);
    const uint64_t ua = rhi_limits()->uniformAlign;
    if (h.boneQw) {
        IcoVuBoneCB bc;
        memset(&bc, 0, sizeof(bc));
        memcpy(bc.bone, bones, (size_t)(h.boneQw > 240u ? 240u : h.boneQw) * 16u);
        o->bonesOff = cbCopy(&bc, sizeof(bc), ua);
        if (o->bonesOff == ~0ull) {
            return false;
        }
        if (g_rd.vuBonesRing && o->vs >= RD_VS_VU_SKIN && o->vs <= RD_VS_VU_SKIN_DEBUG &&
            !ringIndex(o->bonesOff, sizeof(IcoVuBoneCB), &o->vcb.mark[3])) {
            return false; /* the ring builds read the bones through t5 (vuSource) */
        }
    }
    if (e->cmd->type == RDC_GRID && h.streamQw) {
        const uint64_t size = (uint64_t)h.streamQw * 16u;
        o->streamOff = ringCopy(bones + (size_t)h.boneQw * 16u, size, ua);
        if (o->streamOff == ~0ull) {
            return false;
        }
        g_rdPerf.uploadStreamBytes += size;
        o->streamBuf = g_rd.ring[rd__ring_slot()];
        o->streamBufSize = g_rd.ringCap[rd__ring_slot()];
        o->streamSize = size;
    }
    return true;
}

/* s_pre[i]'s second record's entry (its VuPrevCB's source, its vertices at
 * prevBase), NULL when it has none (then it has no velocity draw) */
static VuPre *vuVelClone(const RdFrame *f, uint32_t i)
{
    VuPre *e = &s_pre[i];
    if (!e->vel || !e->rec || e->particle || i >= s_velPreCap) {
        return NULL;
    }
    VuPre *v = &s_velPre[i];
    *v = *e;
    v->base = e->prevBase;
    v->vel = 0;
    if (!vuVelSource(f, e, &v->src)) {
        e->vel = 0;
        return NULL;
    }
    return v;
}

/* room for the second records' entries of this replay's s_preN commands;
 * none without it */
static void vuVelReserve(void)
{
    if (!s_vel.on || s_preN <= s_velPreCap) {
        return;
    }
    VuPre *p = realloc(s_velPre, (size_t)s_preN * sizeof(*p));
    if (!p) {
        for (uint32_t i = 0; i < s_preN; i++) {
            s_pre[i].vel = 0;
        }
        return;
    }
    s_velPre = p;
    s_velPreCap = s_preN;
}

static void vuVelNote(Replay *r, uint8_t vs, RhiBuffer streamBuf, uint64_t streamBufSize,
                      uint64_t streamOff, uint64_t streamSize, const IcoVuCB *vcb, uint32_t or2,
                      uint64_t bonesOff, const VuIdx *ix, uint32_t first, uint32_t count)
{
    const VuPre *e = s_velArm;
    if (!e || vs != RD_VS_VU_MAIN || !ix->buf.id || s_vel.done) {
        return;
    }
    if (g_rd.passSamples > 1u) {
        s_vel.noRecord++; /* a multisampled SCENE: its depth is the twin's */
        return;
    }
    const uint64_t ua = rhi_limits()->uniformAlign;
    if (s_vel.dOff == ~0ull) {
        IcoDrawCB zero;
        memset(&zero, 0, sizeof(zero));
        s_vel.dOff = cbCopy(&zero, sizeof(zero), ua);
    }
    IcoVuCB v = *vcb;
    v.draw[2] |= or2; /* the draw's flags (vuDraw) */
    v.mark[3] = e->prevBase - e->base; /* vu_velocity_main_vs: the second record's texels */
    const RhiBindGroup g1 = vuGroup(streamBuf, streamBufSize, streamOff, streamSize, &v.draw[0]);
    const uint64_t vOff = cbCopy(&v, sizeof(v), ua);
    if (!g1.id || vOff == ~0ull || s_vel.dOff == ~0ull) {
        s_vel.noRecord++;
        return;
    }
    if (s_velN == s_velCap) {
        const uint32_t cap = s_velCap ? s_velCap * 2u : 256u;
        VelItem *p = realloc(s_velItems, (size_t)cap * sizeof(*p));
        if (!p) {
            s_vel.noRecord++;
            return;
        }
        s_velItems = p;
        s_velCap = cap;
    }
    VelItem *it = &s_velItems[s_velN++];
    it->frame = r->frameBG;
    it->g1 = g1;
    it->offs[0] = (uint32_t)s_vel.dOff;
    it->offs[1] = (uint32_t)vOff;
    it->offs[2] = (uint32_t)bonesOff;
    it->ib = ix->buf;
    it->ibOff = ix->off;
    it->first = first;
    it->count = count;
}

/* The pass: SCENE's pass ended, VELOCITY cleared and the notes drawn with
 * SCENE's depth read-only, then VELOCITY readable */
static void vuVelPass(Replay *r)
{
    RhiTexture tex;
    RhiState *st;
    uint32_t w, h;
    const RhiPipeline p = rd__velocity_pipeline();
    if (!rd__velocity_target(&tex, &st, &w, &h)) {
        return;
    }
    rd__replay_end_pass(r);
    const RhiCommandList cl = rd__replay_cl();
    RdTargetRec *scene = &g_rd.targets[RD_TARGET_SCENE];
    const bool draw = s_velN && p.id && scene->depth.id && scene->tw == w && scene->th == h;
    rd__transition(cl, tex, st, RHI_STATE_RENDER_TARGET);
    if (draw) {
        rd__transition(cl, scene->depth, &scene->depthState, RHI_STATE_DEPTH_READ);
    }
    RhiRenderPassDesc rp;
    memset(&rp, 0, sizeof(rp));
    rp.color[0].texture = tex;
    rp.color[0].load = RHI_LOAD_CLEAR;
    rp.colorCount = 1;
    if (draw) {
        rp.depth.texture = scene->depth;
        rp.depth.depthLoad = RHI_LOAD_LOAD;
        rp.depth.stencilLoad = RHI_LOAD_LOAD;
        rp.depth.readOnlyDepth = true;
    }
    rp.width = w;
    rp.height = h;
    rhi_cmd_begin_render_pass(cl, &rp);
    uint32_t drawn = 0;
    if (draw) {
        /* the scene passes' exact viewport (rd_replay.c setViewport), so
         * the positions land on the texels they drew */
        const uint32_t pw = rd__velocity_vp_extent(w), ph = rd__velocity_vp_extent(h);
        const RhiViewport vp = {floorf(((float)w - (float)pw) * 0.5f),
                                floorf(((float)h - (float)ph) * 0.5f),
                                (float)pw,
                                (float)ph,
                                0.0f,
                                1.0f};
        rhi_cmd_set_viewport(cl, &vp);
        const RhiRect sc = {0, 0, w, h};
        rhi_cmd_set_scissor(cl, &sc);
        rd__set_pipeline(cl, p, NULL);
        for (uint32_t i = 0; i < s_velN; i++) {
            const VelItem *it = &s_velItems[i];
            rd__bind_uniform(cl, 0, it->frame);
            rhi_cmd_set_bind_group_offsets(cl, 1, it->g1, it->offs, 3);
            rhi_cmd_set_index_buffer(cl, it->ib, it->ibOff, true);
            rd__replay_draw_indexed(cl, it->count, it->first, 0, 1);
            drawn++;
        }
    }
    rhi_cmd_end_render_pass(cl);
    rd__transition(cl, tex, st, RHI_STATE_SHADER_READ);
    rd__velocity_note_replay(drawn, s_vel.noRecord);
}

static void vuVelMaybe(Replay *r)
{
    if (!s_vel.on || s_vel.done || s_vel.replay != g_rd.replayCounter ||
        rd__passring_list_now() < 1) {
        return;
    }
    s_vel.done = true;
    s_velArm = NULL;
    vuVelPass(r);
}
