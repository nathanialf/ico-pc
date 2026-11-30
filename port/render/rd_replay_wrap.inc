/* rd_replay_wrap.inc: the COLCLAMP 0 wrap (rd__wrap_applies, its
 * pipelines, doScreenWrap), the exact blend's copy (doExact) and the copies
 * (doCopy), included by rd_replay.c after the presentation overlay, where
 * they stood (moved unchanged to keep rd_replay.c under the 256 KiB file
 * cap, as rd_replay_aa1.inc; the file's statics are this text's). */

/* ------------------------------------------------------- COLCLAMP 0 wrap
 * A screen-prim command whose blend result the GS masks to 8 bits instead of
 * clamping it (COLCLAMP 0) under an equation that adds or subtracts a term of
 * the source alone, Cs * F + Cd or Cd - Cs * F (ALPHA modes 0, 5 and 1, 6):
 * the result is Cd plus the sum of the fragments' terms, modulo 256, whatever
 * their order.  darkVolume.c's count buffer is the user (Shadow.c's count
 * has its own stencil path).  Two passes:
 *
 *   1. the prims through the state's vertex shader and wrap_acc_ps into an
 *      RGBA16F accumulator of the target's size, cleared to 0, with the bound
 *      depth target (Z test and Z write as the state has them): colour
 *      ONE + ONE of each term reduced to -128..127, alpha ONE / ZERO of
 *      As + 1 (the last fragment's As, as the GS stores it);
 *   2. wrap_resolve_ps over the target: (Cd + acc) mod 256, A from the
 *      accumulator where written, Cd read from a copy taken before pass 1,
 *      under the state's colour mask and scissor.
 *
 * Exact while no pixel takes more than 16 fragments of one command (|sum| <=
 * 2048, where half floats hold every integer).  Not modelled (logged once,
 * drawn by the clamping path): DATE, PABE, an alpha test with an AFAIL
 * other than KEEP, a non-RGBA8 target. */

static RhiTexture s_wrapAcc;

static RhiState s_wrapAccState;

static uint32_t s_wrapW, s_wrapH;

typedef struct WrapPipe {
    uint32_t key;
    RhiPipeline pipe;
} WrapPipe;

static WrapPipe s_wrapPipes[RD_WRAP_PIPES];

static uint32_t s_wrapPipeCount;

static int wrapEquation(const RdStateBlock *s)
{
    /* +1 add, -1 subtract, 0 none */
    if (!s->ds.abe || s->ds.colclamp) {
        return 0;
    }
    switch (s->ds.blend) {
    case RD_BLEND_CS_FIX_ADD_CD:
    case RD_BLEND_CS_AS_ADD_CD:
        return 1;
    case RD_BLEND_CD_SUB_CS_FIX:
    case RD_BLEND_CD_SUB_CS_AS:
        return -1;
    default:
        return 0;
    }
}

bool rd__wrap_applies(const RdStateBlock *s)
{
    if (wrapEquation(s) == 0) {
        return false;
    }
    const int ate = s->ds.test.ate && s->ds.test.atst != RD_ATST_ALWAYS;
    if (s->ds.test.date != RD_DATE_OFF || s->ds.pabe ||
        (ate && s->ds.test.afail != RD_AFAIL_KEEP)) {
        rd__log_once(RD_ONCE_WRAP, "COLCLAMP 0 draw with DATE, PABE or an AFAIL split: clamped");
        return false;
    }
    return true;
}

uint32_t rd__wrap_pipeline_count(void)
{
    return s_wrapPipeCount;
}

void rd__wrap_shutdown(void)
{
    for (uint32_t i = 0; i < s_wrapPipeCount; i++) {
        rhi_destroy_pipeline(s_wrapPipes[i].pipe);
    }
    s_wrapPipeCount = 0;
    if (s_wrapAcc.id) {
        rhi_destroy_texture(s_wrapAcc);
    }
    s_wrapAcc = (RhiTexture){0};
    s_wrapW = s_wrapH = 0;
}

/* The accumulation pipeline (resolve = 0: vs, prim, depth format, Z test, Z
 * write) or the resolve pipeline (resolve = 1: colour format, colour mask). */
static RhiPipeline wrapPipeline(int resolve, uint8_t vs, uint8_t prim, RhiFormat fmt, uint8_t ztst,
                                uint8_t zwrite, uint8_t mask)
{
    const uint32_t key = (uint32_t)resolve | (uint32_t)vs << 1 | (uint32_t)prim << 6 |
                         (uint32_t)fmt << 10 | (uint32_t)ztst << 16 | (uint32_t)zwrite << 20 |
                         (uint32_t)mask << 24;
    for (uint32_t i = 0; i < s_wrapPipeCount; i++) {
        if (s_wrapPipes[i].key == key) {
            return s_wrapPipes[i].pipe;
        }
    }
    if (s_wrapPipeCount == RD_WRAP_PIPES) {
        rd__log_once(RD_ONCE_WRAP, "COLCLAMP 0 pipelines past RD_WRAP_PIPES: clamped");
        return (RhiPipeline){0};
    }
    static const RhiVertexBinding vb = {0, sizeof(IcoSpriteVertex), false};
    static const RhiVertexAttr va[4] = {
        {0, 0, RHI_VTX_U16x2_UINT, offsetof(IcoSpriteVertex, x)},
        {1, 0, RHI_VTX_U32x1, offsetof(IcoSpriteVertex, z)},
        {2, 0, RHI_VTX_U8x4_UINT, offsetof(IcoSpriteVertex, rgba)},
        {3, 0, RHI_VTX_F32x2, offsetof(IcoSpriteVertex, u)},
    };
    RhiBindGroupLayout layouts[3] = {g_rd.layoutFrame, g_rd.layoutDraw, g_rd.layoutTex};
    RhiPipelineDesc d;
    memset(&d, 0, sizeof(d));
    d.layouts = layouts;
    d.layoutCount = 3;
    d.cullNone = true;
    d.colorCount = 1;
    d.blend[0].srcColor = RHI_BF_ONE;
    d.blend[0].dstColor = RHI_BF_ZERO;
    d.blend[0].colorOp = RHI_BO_ADD;
    d.blend[0].srcAlpha = RHI_BF_ONE;
    d.blend[0].dstAlpha = RHI_BF_ZERO;
    d.blend[0].alphaOp = RHI_BO_ADD;
    d.topology = RHI_TOPO_TRIANGLE_LIST;
    if (resolve) {
        d.vertex = g_rd.vs[RD_VS_BLIT];
        d.fragment = g_rd.fs[RD_FS_WRAP_RESOLVE];
        d.blend[0].writeMask = mask;
        d.colorFormats[0] = fmt;
        d.debugName = "rd wrap resolve";
    } else {
        d.vertex = g_rd.vs[vs];
        d.fragment = g_rd.fs[RD_FS_WRAP_ACC];
        d.vertexBindings = &vb;
        d.vertexBindingCount = 1;
        d.vertexAttrs = va;
        d.vertexAttrCount = 4;
        d.topology = prim == RD_PRIM_LINES ? RHI_TOPO_LINE_LIST : RHI_TOPO_TRIANGLE_LIST;
        d.blend[0].enable = true;
        d.blend[0].dstColor = RHI_BF_ONE;
        d.blend[0].writeMask = 0xF;
        d.colorFormats[0] = RHI_FMT_RGBA16F;
        d.depthFormat = fmt;
        if (fmt != RHI_FMT_UNKNOWN) {
            d.depthStencil.depthTest = true;
            d.depthStencil.depthWrite = zwrite == RD_ZWRITE_ON;
            d.depthStencil.depthCompare = ztst == RD_ZTST_NEVER     ? RHI_CMP_NEVER
                                          : ztst == RD_ZTST_GEQUAL  ? RHI_CMP_GEQUAL
                                          : ztst == RD_ZTST_GREATER ? RHI_CMP_GREATER
                                                                    : RHI_CMP_ALWAYS;
        }
        d.debugName = "rd wrap accumulate";
    }
    rd__pipeline_note_begin(d.debugName);
    RhiPipeline p = rhi_create_pipeline(&d);
    rd__pipeline_note_end();
    if (!p.id) {
        rd__log("COLCLAMP 0 pipeline creation failed (resolve %d)", resolve);
        return p;
    }
    s_wrapPipes[s_wrapPipeCount].key = key;
    s_wrapPipes[s_wrapPipeCount].pipe = p;
    s_wrapPipeCount++;
    rd__stats_here()->pipelineCreates++;
    return p;
}

static void doScreenWrap(Replay *r, const RdFrame *f, const RdCmd *c)
{
    DrawSetup ds;
    if (!prepareDraw(r, &ds, NULL)) {
        return;
    }
    ds.screenCopy = screenCopy(r, &ds, c->b[0], c->b[1]);
    RdTargetRec *tc = ds.tc;
    RdTargetRec *td = ds.tdId ? rd__target_rec(ds.tdId) : NULL;
    setUvShift(tc->sx, tc->sy);
    if (tc->format != RHI_FMT_RGBA8_UNORM || (td && (td->tw != tc->tw || td->th != tc->th))) {
        rd__log_once(RD_ONCE_WRAP, "COLCLAMP 0 draw on a non-RGBA8 target or a depth of another "
                                   "size: not drawn");
        return;
    }
    const uint32_t n = c->u[1];
    const RdScreenVtx *v = (const RdScreenVtx *)(f->payload + c->u[0]);
    ds.screenPrim = 1; /* drawWrap's block rule, as doScreen's */
    const uint64_t vOff = rd__ring_alloc((uint64_t)n * 6 * sizeof(IcoSpriteVertex), 16);
    if (vOff == ~0ull) {
        return;
    }
    uint8_t topo;
    IcoSpriteVertex *out = vxScratch((uint64_t)n * 6);
    if (!out) {
        return;
    }
    const uint32_t nv = expand(v, n, c->b[0], c->b[2], (float)ds.tw, (float)ds.th, r->st.uvOffset,
                               out, &topo, r->st.gouraud != 0);
    if (nv == 0) {
        return;
    }
    if (mirrorUi(r, c->b[1])) {
        mirrorDraw(r, tc, out, nv, topo); /* the mirror mode's UI flip */
    }
    memcpy(g_rd.ringMap[s_slot] + vOff, out, (size_t)nv * sizeof(*out)); /* built locally */
    /* the planner's flags, FIX and alpha test for this state (COLCLAMP set on
     * the copy: the planner logs COLCLAMP 0 as clamped, which this path is
     * not) */
    RdStateBlock st = r->st;
    st.ds.colclamp = 1;
    RdDrawPass dp[2];
    if (rd__plan_screen_draw(&st, topo, c->b[1], tc->format, ds.depthFmt, dp) != 1) {
        return;
    }
    RhiRect sc;
    if (!scissorRect(r, tc, &sc)) {
        return;
    }
    RhiPipeline pa = wrapPipeline(0, dp[0].key.vs, topo, ds.depthFmt, dp[0].key.gs.ztst,
                                  dp[0].key.gs.zwrite, 0xF);
    RhiPipeline pr = wrapPipeline(1, 0, 0, tc->format, 0, 0, dp[0].key.gs.colorMask);
    if (!pa.id || !pr.id) {
        return;
    }
    if (!s_wrapAcc.id || s_wrapW != tc->tw || s_wrapH != tc->th) {
        if (s_wrapAcc.id) {
            endPass(r);
            rhi_destroy_texture(s_wrapAcc);
        }
        s_wrapAcc = rhi_create_texture(&(RhiTextureDesc){tc->tw, tc->th, 1, RHI_FMT_RGBA16F,
                                                         RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED,
                                                         "rd wrap accumulator", 0});
        s_wrapAccState = RHI_STATE_UNDEFINED;
        s_wrapW = tc->tw;
        s_wrapH = tc->th;
        if (!s_wrapAcc.id) {
            rd__note_scene_pressure();
            return;
        }
    }
    /* the destination before the command, whole */
    if (!takeSnap(r, tc, (RhiRect){0, 0, tc->tw, tc->th})) {
        return;
    }
    if (ds.textured && ds.tex.id == tc->color.id) {
        ds.tex = tc->snap; /* the GS reads the buffer it draws into */
    }

    /* 1. the terms into the accumulator */
    rd__transition(s_cl, s_wrapAcc, &s_wrapAccState, RHI_STATE_RENDER_TARGET);
    if (td) {
        rd__transition(s_cl, td->depth, &td->depthState, RHI_STATE_DEPTH_WRITE);
    }
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = s_wrapAcc;
    p.color[0].load = RHI_LOAD_CLEAR;
    p.colorCount = 1;
    if (td) {
        p.depth.texture = td->depth;
        p.depth.depthLoad = RHI_LOAD_LOAD;
        /* the stencil as beginPass has it (a pending reset was flushed by
         * the endPass above) */
        rd__stencil_ops_packed(&s_stencil.w, td->depth.id, false, RHI_LOAD_LOAD,
                               &p.depth.stencilLoad, &p.depth.stencilStore);
    }
    p.width = tc->tw;
    p.height = tc->th;
    rd__stencil_cut_pass(&p, false);
    rd__perf_pass(s_cl, RD_PERF_PASS_RENDER, r->st.color, tc->tw, tc->th, r->perfPost);
    rhi_cmd_begin_render_pass(s_cl, &p);
    setViewport(tc->tw, tc->th);
    rhi_cmd_set_scissor(s_cl, &sc);
    float ox = 2048.0f - (float)(r->st.gsW >> 1);
    float oy = 2048.0f - (float)(r->st.gsH >> 1);
    if (drawOffset(r, &ds) & RD_TARGET_HALF_Y) {
        oy += 0.5f;
    }
    IcoDrawCB cb;
    fillDrawCB(r, &dp[0], &ds, &cb);
    cb.mode[0] &= ~(uint32_t)ICO_DF_PREMUL;
    cb.param[0] = (float)wrapEquation(&r->st);
    RhiSampler smp =
        ds.gsLevels
            ? gsLodSampler(r, &ds)
            : texSampler((RdFilter)r->st.ds.magFilter, (RdFilter)r->st.ds.minFilter,
                         drawWrap(r, &ds, (RdWrap)r->st.ds.wrap.s),
                         drawWrap(r, &ds, (RdWrap)r->st.ds.wrap.t), ds.mipmapped, ds.replacement);
    rd__set_pipeline(s_cl, pa, NULL); /* wrapPipeline: every state static */
    rd__bind_uniform(s_cl, 0, frameGroupOf(tc, ox, oy, rd__target_z_scale(ds.tdId)));
    rd__bind_uniform(s_cl, 1, rd__draw_group(&cb));
    rhi_cmd_set_bind_group(s_cl, 2, rd__tex_group(ds.tex, smp));
    rhi_cmd_set_vertex_buffer(s_cl, 0, g_rd.ring[s_slot], vOff);
    drawCmd(s_cl, nv, 0, 1);
    rhi_cmd_end_render_pass(s_cl);
    rd__transition(s_cl, s_wrapAcc, &s_wrapAccState, RHI_STATE_SHADER_READ);

    /* 2. (Cd + acc) mod 256 into the target */
    beginPass(r, tc, NULL, r->st.color, 0, RHI_LOAD_LOAD, NULL, RHI_LOAD_LOAD, 0.0f, false);
    rhi_cmd_set_scissor(s_cl, &sc);
    IcoDrawCB rb;
    memset(&rb, 0, sizeof(rb));
    rd__set_pipeline(s_cl, pr, NULL); /* wrapPipeline: every state static */
    rd__bind_uniform(s_cl, 0, rd__frame_group(tc->tw, tc->th, 0.0f, 0.0f));
    rd__bind_uniform(s_cl, 1, rd__draw_group(&rb));
    rhi_cmd_set_bind_group(s_cl, 2,
                           rd__tex_group_date(s_wrapAcc,
                                              rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST,
                                                          RD_WRAP_CLAMP, RD_WRAP_CLAMP),
                                              tc->snap));
    drawCmd(s_cl, 3, 0, 1);
    endPass(r);
    r->writeSerial++;
}

static void doExact(Replay *r, const RdCmd *c)
{
    RdTargetRec *src = rd__target_rec(c->u[0]);
    RdTargetRec *dst = rd__target_rec(c->u[1]);
    if (!src || !dst || !src->color.id || !dst->color.id) {
        return;
    }
    endPass(r);
    rd__perf_pass(s_cl, RD_PERF_PASS_EXACT, c->u[1], dst->tw, dst->th, r->perfPost);
    rhi_cmd_checkpoint(s_cl, passPush(RD_PASSK_EXACT, c->u[0], src->tw, src->th, c->u[1], dst->tw,
                                      dst->th, 0, r->perfPost));
    r->writeSerial++;
    uint32_t w = dst->tw, h = dst->th;
    if (src->tw != w || src->th != h) {
        rd__log_once(RD_ONCE_EXACT_SIZE, "exact blend between targets of different sizes: the "
                                         "common top-left rectangle is blended");
        w = src->tw < w ? src->tw : w;
        h = src->th < h ? src->th : h;
    }
    const RhiRect all = {0, 0, w, h};
    if (!r->st.ds.abe) {
        /* no blending: the GS writes Cs */
        rd__transition(s_cl, src->color, &src->colorState, RHI_STATE_COPY_SRC);
        rd__transition(s_cl, dst->color, &dst->colorState, RHI_STATE_COPY_DST);
        copyCmd(s_cl, src->color, all, dst->color, 0, 0);
        return;
    }
    RdScratch *cs = scratchGet(w, h, 0), *cd = scratchGet(w, h, 1), *co = scratchGet(w, h, 2);
    if (!cs || !cd || !co) {
        return;
    }
    g_rdPerf.exactBlends++;
    rd__transition(s_cl, src->color, &src->colorState, RHI_STATE_COPY_SRC);
    rd__transition(s_cl, cs->tex, &cs->state, RHI_STATE_COPY_DST);
    copyCmd(s_cl, src->color, all, cs->tex, 0, 0);
    rd__transition(s_cl, dst->color, &dst->colorState, RHI_STATE_COPY_SRC);
    rd__transition(s_cl, cd->tex, &cd->state, RHI_STATE_COPY_DST);
    copyCmd(s_cl, dst->color, all, cd->tex, 0, 0);
    rd__transition(s_cl, cs->tex, &cs->state, RHI_STATE_SHADER_READ);
    rd__transition(s_cl, cd->tex, &cd->state, RHI_STATE_SHADER_READ);
    rd__transition(s_cl, co->tex, &co->state, RHI_STATE_RENDER_TARGET);

    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = co->tex;
    p.color[0].load = RHI_LOAD_DONT_CARE;
    p.colorCount = 1;
    p.width = w;
    p.height = h;
    rhi_cmd_begin_render_pass(s_cl, &p);
    setViewport(w, h);
    rhi_cmd_set_scissor(s_cl, &all);
    RdPipeKeyInt k = rd__post_key(RD_VS_BLEND_INT, RD_FS_BLEND_INT, RHI_FMT_RGBA8_UINT);
    RhiPipeline pipe = rd__get_pipeline(&k);
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.blend[0] = rd__alpha_register(r->st.ds.blend);
    cb.blend[1] = r->st.ds.blendFix;
    cb.blend[2] = r->st.ds.colclamp;
    RhiBinding b[2];
    memset(b, 0, sizeof(b));
    b[0].slot = 1;
    b[0].type = RHI_BIND_SAMPLED_TEXTURE;
    b[0].texture = cs->tex;
    b[1].slot = 2;
    b[1].type = RHI_BIND_SAMPLED_TEXTURE;
    b[1].texture = cd->tex;
    if (pipe.id) {
        rd__set_pipeline(s_cl, pipe, &k);
        rd__bind_uniform(s_cl, 0, rd__frame_group(w, h, 0.0f, 0.0f));
        rd__bind_uniform(s_cl, 1, rd__draw_group(&cb));
        rhi_cmd_set_bind_group(s_cl, 2, bindGroup(g_rd.layoutInt, b, 2));
        drawCmd(s_cl, 3, 0, 1);
    }
    rhi_cmd_end_render_pass(s_cl);
    rd__transition(s_cl, co->tex, &co->state, RHI_STATE_COPY_SRC);
    rd__transition(s_cl, dst->color, &dst->colorState, RHI_STATE_COPY_DST);
    copyCmd(s_cl, co->tex, all, dst->color, 0, 0);
}

static void doCopy(Replay *r, const RdFrame *f, const RdCmd *c)
{
    RdTargetRec *src = rd__target_rec(c->u[0]);
    RdTargetRec *dst = rd__target_rec(c->u[1]);
    if (!src || !dst || src == dst || src->format != dst->format) {
        return;
    }
    RdCopyRec cr;
    memcpy(&cr, f->payload + c->u[2], sizeof(cr));
    if (cr.srcX < 0 || cr.srcY < 0 || cr.dstX < 0 || cr.dstY < 0) {
        return;
    }
    /* the rectangle in each texture's texels; between targets of
     * different scales the copy cannot resample (logged once) and copies the
     * source's texels */
    if (src->sx != dst->sx || src->sy != dst->sy) {
        rd__log_once(RD_ONCE_COPY_SCALE, "copy between targets of different resolution scales: "
                                         "not resampled");
    }
    uint32_t sx0 = (uint32_t)((float)cr.srcX * src->sx);
    const uint32_t sy0 = (uint32_t)((float)cr.srcY * src->sy);
    uint32_t dx0 = (uint32_t)((float)cr.dstX * dst->sx);
    const uint32_t dy0 = (uint32_t)((float)cr.dstY * dst->sy);
    uint32_t w = src->sx == 1.0f ? cr.w : (uint32_t)((float)cr.w * src->sx + 0.5f);
    uint32_t h = src->sy == 1.0f ? cr.h : (uint32_t)((float)cr.h * src->sy + 0.5f);
    if (src->ox > 0.0f || dst->ox > 0.0f) {
        /* Full pixel: the columns from ox texels in (rd__gs_texel_x); what
         * starts left of a texture's first column is left out of both */
        const float fs = floorf(rd__gs_texel_x(src, (float)cr.srcX));
        const float fd = floorf(rd__gs_texel_x(dst, (float)cr.dstX));
        const float cut = fs < fd ? (fs < 0.0f ? -fs : 0.0f) : (fd < 0.0f ? -fd : 0.0f);
        if ((float)w <= cut) {
            return;
        }
        sx0 = (uint32_t)(fs + cut);
        dx0 = (uint32_t)(fd + cut);
        w -= (uint32_t)cut;
    }
    if (sx0 >= src->tw || sy0 >= src->th || dx0 >= dst->tw || dy0 >= dst->th) {
        return;
    }
    /* clipped without forming x0 + w, which wraps for a w near 2^32 */
    if (w > src->tw - sx0) {
        w = src->tw - sx0;
    }
    if (w > dst->tw - dx0) {
        w = dst->tw - dx0;
    }
    if (h > src->th - sy0) {
        h = src->th - sy0;
    }
    if (h > dst->th - dy0) {
        h = dst->th - dy0;
    }
    if (w == 0 || h == 0) {
        return;
    }
    endPass(r);
    rd__perf_pass(s_cl, RD_PERF_PASS_COPY, c->u[0], w, h, r->perfPost);
    r->writeSerial++;
    rd__transition(s_cl, src->color, &src->colorState, RHI_STATE_COPY_SRC);
    rd__transition(s_cl, dst->color, &dst->colorState, RHI_STATE_COPY_DST);
    rhi_cmd_checkpoint(s_cl, passPush(RD_PASSK_COPY, c->u[0], src->tw, src->th, c->u[1], dst->tw,
                                      dst->th, 0, r->perfPost));
    copyCmd(s_cl, src->color, (RhiRect){(int32_t)sx0, (int32_t)sy0, w, h}, dst->color, (int32_t)dx0,
            (int32_t)dy0);
}
