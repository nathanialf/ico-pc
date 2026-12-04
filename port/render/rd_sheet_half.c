/* rd_sheet_half.c: lists 4-6's sheets at reduced size (rd_sheet_half.h says
 * what, why and what changes in the picture; docs/port/WORK_BUFFERS.md,
 * "Lists 4-6's sheets at reduced size").
 *
 *   rd__sheet_half_why, _size, _key, _blend  the gate, the target's size and
 *                       the pipelines' rule, pure
 *   rd__sheet_half_enter, _leave, _cmd, _list_end  the replay's hooks: a
 *                       span begun at its first taken draw (the target's
 *                       depth reduced from SCENE's, its pass begun cleared),
 *                       ended by the composite onto SCENE
 *   rd__sheet_half_selftest  the composite against SCENE T + C on a known
 *                       pattern (the file's end)
 *
 * No shader module of its own: the sheets draw SCENE's pipelines' shaders,
 * the reduced depth is depth_down_ps (the lamps' LOWRES), the composite
 * blit_copy_ps. */
#include "rd_sheet_half.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_jitter.h"     /* rd__frame_jitter_get */
#include "rd_layer.h"      /* RD_LAYER_SLOT_FIRST */
#include "rd_passring.h"   /* rd__passring_list_now */
#include "rd_replay.h"     /* Replay */
#include "rd_rc_words.h"   /* RD_RC_DEFAULT_WORDS */
#include "rd_thread.h"     /* rd__retire_texture, rd__stats_here */
#include "shader_consts.h" /* IcoDrawCB */

_Static_assert(RD_SHEET_HALF_SLOT == RD_LAYER_SLOT_FIRST - 1,
               "the sheets' slot lies just below the display layer's");

static const char *const kWhy[RD_SHH_WHY_COUNT] = {
    [RD_SHH_WHY_NONE] = "reduced",
    [RD_SHH_WHY_TARGET] = "not SCENE or another depth",
    [RD_SHH_WHY_DATE] = "DATE",
    [RD_SHH_WHY_ZWRITE] = "a Z write",
    [RD_SHH_WHY_OPAQUE] = "blending off",
    [RD_SHH_WHY_BLEND] = "not a lerp or an add",
    [RD_SHH_WHY_MASK] = "a colour mask without RGB",
    [RD_SHH_WHY_READ] = "its texture a target",
    [RD_SHH_WHY_DST] = "a destination read",
    [RD_SHH_WHY_NODUAL] = "no dual-source blending",
    [RD_SHH_WHY_MSAA] = "MSAA",
    [RD_SHH_WHY_UPSCALER] = "the upscaler's jitter",
    [RD_SHH_WHY_DEVICE] = "its target or a pipeline not made",
};

const char *rd__sheet_half_why_text(int why)
{
    return why >= 0 && why < RD_SHH_WHY_COUNT ? kWhy[why] : "?";
}

int rd__sheet_half_why(const RdSheetHalfDraw *d)
{
    if (!d->scene) {
        return RD_SHH_WHY_TARGET;
    }
    if (d->date) {
        return RD_SHH_WHY_DATE;
    }
    if (d->zwrite) {
        return RD_SHH_WHY_ZWRITE;
    }
    if (!d->abe) {
        return RD_SHH_WHY_OPAQUE;
    }
    const RdBlendPath bp = rd__blend_path(d->blend);
    if (bp != RD_BP_LERP && bp != RD_BP_PREMUL_ADD) {
        return RD_SHH_WHY_BLEND;
    }
    if ((d->mask & 7u) != 7u) {
        return RD_SHH_WHY_MASK;
    }
    if (d->readsTarget) {
        return RD_SHH_WHY_READ;
    }
    if (d->dst) {
        return RD_SHH_WHY_DST;
    }
    if (d->nodual) {
        return RD_SHH_WHY_NODUAL;
    }
    if (d->msaa) {
        return RD_SHH_WHY_MSAA;
    }
    return d->jitter ? RD_SHH_WHY_UPSCALER : RD_SHH_WHY_NONE;
}

void rd__sheet_half_size(uint32_t tw, uint32_t th, uint32_t *w, uint32_t *h)
{
    *w = (tw + RD_SHEET_HALF_DIV - 1u) / RD_SHEET_HALF_DIV;
    *h = (th + RD_SHEET_HALF_DIV - 1u) / RD_SHEET_HALF_DIV;
    *w = *w ? *w : 1u;
    *h = *h ? *h : 1u;
}

bool rd__sheet_half_key(const RdPipeKeyInt *k)
{
    if (k->colorFmt != (uint8_t)RD_SHEET_HALF_FORMAT || k->gs.program > RD_PROG_PARTICLE) {
        return false;
    }
    const RdBlendPath bp = rd__blend_path(k->gs.blend);
    return bp == RD_BP_LERP || bp == RD_BP_PREMUL_ADD;
}

void rd__sheet_half_blend(const RdPipeKeyInt *k, RhiBlendState *b)
{
    if (!rd__sheet_half_key(k)) {
        return;
    }
    /* T, how much of SCENE shows through: T (1 - f) under a lerp (f the
     * factor c1 carries in all four lanes), T under an add; the colour's
     * blend is SCENE's own */
    b->srcAlpha = RHI_BF_ZERO;
    b->dstAlpha =
        rd__blend_path(k->gs.blend) == RD_BP_LERP ? RHI_BF_ONE_MINUS_SRC1_ALPHA : RHI_BF_ONE;
    b->alphaOp = RHI_BO_ADD;
    b->writeMask = (uint8_t)(b->writeMask | 8u);
}

/* a key of out[] a taken draw makes into SCENE: its twin is the target's */
static bool twinOf(const RdPipeKeyInt *k)
{
    const RdBlendPath bp = rd__blend_path(k->gs.blend);
    return k->colorFmt == (uint8_t)RHI_FMT_RGBA8_UNORM && k->gs.program <= RD_PROG_PARTICLE &&
           (bp == RD_BP_LERP || bp == RD_BP_PREMUL_ADD) && k->gs.zwrite == RD_ZWRITE_OFF &&
           k->gs.date == RD_DATE_OFF && k->dst == RHI_DST_READ_NONE && k->gs.nodual == 0u &&
           k->gs.msaa == 0u && (k->gs.colorMask & 7u) == 7u;
}

uint32_t rd__sheet_half_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    if (!rd__sheet_half_asked()) {
        return n; /* off: the set is today's */
    }
    const uint32_t had = n < max ? n : max;
    for (uint32_t i = 0; i < had; i++) {
        if (twinOf(&out[i])) {
            RdPipeKeyInt k = out[i];
            k.colorFmt = (uint8_t)RD_SHEET_HALF_FORMAT;
            n = rd__add_pipe_key(out, max, n, &k);
        }
    }
    const RdPipeKeyInt kc = rd__sheet_half_composite_key();
    return g_rd.fs[kc.fs].id ? rd__add_pipe_key(out, max, n, &kc) : n;
}

RdPipeKeyInt rd__sheet_half_composite_key(void)
{
    /* Cd*A + Cs's single-output colour pass (rd_pipeline.c blendState,
     * RD_BP_DST_FIX without dual-source): srcColor ONE, dstColor SRC_ALPHA,
     * RGB written; blit_copy_ps has no *_nodual twin, so the entry is its own */
    const RdFsId fs = g_rd.fs[RD_FS_SSTR_BLIT].id ? RD_FS_SSTR_BLIT : RD_FS_BLIT;
    RdPipeKeyInt k = rd__post_key(RD_VS_BLIT, fs, RHI_FMT_RGBA8_UNORM);
    k.gs.blend = RD_BLEND_CD_FIX_ADD_CS;
    k.gs.nodual = 1u;
    k.gs.colorMask = 7u;
    return k;
}

/* ------------------------------------------------------------ the switch */

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not decided */
    int force; /* the bench's: -1 none, 0, 1 */
    int test;  /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[240];
    uint64_t taken, refused, composites, spans, why[RD_SHH_WHY_COUNT];
    bool saidWhy[RD_SHH_WHY_COUNT], saidFirst;
    uint32_t saidW, saidH;
    RdDepthCopy copy; /* SCENE's depth where it cannot be sampled */
} s_sh = {.env = -2, .asked = -1, .force = -1};

/* this replay's span (the render thread's) */
static struct {
    uint32_t replay;
    bool fog;              /* list 4's fog passed */
    bool pending;          /* the target holds sheets not composited */
    uint32_t color, depth; /* the state's, while a taken draw is drawn */
} s_r;

/* the 10 s block's (__atomic: the render thread adds, the window's line takes) */
static struct {
    uint64_t taken, composites, spans, why[RD_SHH_WHY_COUNT];
} s_blk;

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

int rd__sheet_half_env(const char *env)
{
    if (env == NULL) {
        if (s_sh.env == -2) {
            const char *w = getenv("ICO_RD_SHEET_HALF"); /* the tests' word */
            s_sh.env = w ? rd__sheet_half_env(w) : -1;
        }
        return s_sh.env;
    }
    if (!env[0]) {
        return -1;
    }
    if (strcmp(env, "sabotage") == 0) {
        return 2;
    }
    if (strcmp(env, "1") == 0 || strcmp(env, "on") == 0) {
        return 1;
    }
    if (strcmp(env, "0") == 0 || strcmp(env, "off") == 0) {
        return 0;
    }
    return -1;
}

bool rd__sheet_half_asked(void)
{
    if (s_sh.asked < 0) {
        const int e = rd__sheet_half_env(NULL);
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_sh.asked = (e >= 1 || (e < 0 && RD_SHEET_HALF_DEFAULT)) && !lost ? 1 : 0;
        rd__log("sheet half: %s (%s): lists 4-6's lerp and add sheets after the fog drawn at "
                "1/%u of SCENE's size each way and composited onto SCENE (the picture changes: "
                "softer sheets)",
                s_sh.asked ? "asked, held until its start-up self-test passes" : "off",
                e == 0                  ? "ICO_RD_SHEET_HALF=0"
                : e == 1                ? "ICO_RD_SHEET_HALF=1"
                : e == 2                ? "ICO_RD_SHEET_HALF=sabotage"
                : lost                  ? "the loss ladder: a start after a lost one"
                : RD_SHEET_HALF_DEFAULT ? RD_RC_DEFAULT_WORDS
                                        : "the build's default",
                RD_SHEET_HALF_DIV);
    }
    return s_sh.asked != 0;
}

static bool vulkan(void)
{
    return g_rd.hasDevice && rhi_backend() == RHI_BACKEND_VULKAN;
}

bool rd__sheet_half_on(void)
{
    const bool asked = s_sh.force >= 0 ? s_sh.force == 1 : rd__sheet_half_asked();
    return asked && rd__sheet_half_asked() && vulkan() && s_sh.test == 1;
}

void rd__sheet_half_force(int v)
{
    s_sh.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__sheet_half_test_state(const char **words)
{
    if (words) {
        *words = s_sh.words[0] ? s_sh.words : "not run";
    }
    return s_sh.test;
}

int rd__sheet_half_temp_end(void)
{
    return s_sh.asked == 1 ? RD_SHEET_HALF_SLOT : RD_LAYER_SLOT_FIRST;
}

static uint32_t slotId(void)
{
    const RdTargetRec *t = &g_rd.targets[RD_SHEET_HALF_SLOT];
    return ((uint32_t)t->gen << 16) | (uint32_t)(RD_SHEET_HALF_SLOT + 1);
}

bool rd__sheet_half_keeps_depth(uint32_t did)
{
    if (s_sh.asked != 1 || !rd__sheet_half_on()) {
        return false;
    }
    if (did == slotId()) {
        return true;
    }
    return did == rd_target(RD_TARGET_SCENE).id &&
           rd__passring_list_now() <= RD_SHEET_HALF_LIST_LAST;
}

/* ------------------------------------------------------------ the span */

static void newReplay(void)
{
    if (s_r.replay != g_rd.replayCounter) {
        memset(&s_r, 0, sizeof(s_r));
        s_r.replay = g_rd.replayCounter;
    }
}

static RdSheetHalfDraw drawFacts(const Replay *r)
{
    const RdStateBlock *st = &r->st;
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    RdSheetHalfDraw d;
    memset(&d, 0, sizeof(d));
    d.scene = st->color == scene && (st->depth == 0u || st->depth == scene);
    d.date = st->ds.test.date != RD_DATE_OFF;
    d.zwrite = st->ds.zwrite == RD_ZWRITE_ON;
    d.abe = st->ds.abe != 0u;
    d.blend = st->ds.blend;
    d.mask = st->ds.colorMask;
    const RdTexRec *t = st->ds.texEnabled && st->tex ? rd__tex_rec(st->tex) : NULL;
    d.readsTarget = t != NULL && t->kind == RD_TEXKIND_TARGET;
    d.dst = g_rd.dstMode != RD_BLEND_EXACT_OFF || rd__uber_on();
    d.nodual = g_rd.noDual;
    d.msaa = rd__aa_mode() >= RD_AA_MSAA2;
    float j[2];
    d.jitter = rd__frame_jitter_get(j);
    return d;
}

/* the target at SCENE's size over RD_SHEET_HALF_DIV, made at a new size */
static RdTargetRec *ensureTarget(void)
{
    const RdTargetRec *sc = &g_rd.targets[RD_TARGET_SCENE];
    RdTargetRec *t = &g_rd.targets[RD_SHEET_HALF_SLOT];
    uint32_t w, h;
    rd__sheet_half_size(sc->tw, sc->th, &w, &h);
    if (!(t->live && t->color.id && t->depth.id && t->tw == w && t->th == h)) {
        if (t->color.id || t->depth.id) {
            rd__target_destroy_gpu(t); /* retired once the GPU is done with them */
        }
        const uint32_t gen = (t->gen + 1u) & 0xFFFFu;
        memset(t, 0, sizeof(*t));
        t->gen = gen ? gen : 1u;
        t->tw = w;
        t->th = h;
        t->format = RD_SHEET_HALF_FORMAT;
        t->withDepth = 1;
        t->keepAcross = 1;
        t->colorState = t->depthState = t->snapState = RHI_STATE_UNDEFINED;
        if (!rd__target_create_gpu(t, "rd sheets half") || !t->color.id || !t->depth.id) {
            rd__target_destroy_gpu(t);
            const uint32_t keep = t->gen;
            memset(t, 0, sizeof(*t));
            t->gen = keep;
            return NULL;
        }
        t->live = 1;
        if (s_sh.saidW != w || s_sh.saidH != h) {
            s_sh.saidW = w;
            s_sh.saidH = h;
            rd__log("sheet half: the sheets target %ux%u (SCENE's %ux%u over %u each way), BGRA8 "
                    "with depth",
                    w, h, sc->tw, sc->th, RD_SHEET_HALF_DIV);
        }
    }
    t->w = sc->w;
    t->h = sc->h;
    t->sx = sc->sx / (float)RD_SHEET_HALF_DIV;
    t->sy = sc->sy / (float)RD_SHEET_HALF_DIV;
    t->ox = sc->ox / (float)RD_SHEET_HALF_DIV;
    t->zFormat = sc->zFormat;
    return t;
}

static RhiBindGroup depthGroup(RhiTexture src)
{
    RhiBinding b[3];
    memset(b, 0, sizeof(b));
    b[0].slot = 1;
    b[0].type = RHI_BIND_SAMPLED_TEXTURE;
    b[0].texture = src;
    b[0].aspect = RHI_ASPECT_DEPTH;
    b[1].slot = 1;
    b[1].type = RHI_BIND_SAMPLER;
    b[1].sampler = rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
    b[2].slot = 2;
    b[2].type = RHI_BIND_SAMPLED_TEXTURE;
    b[2].texture = g_rd.dummy;
    return rd__replay_bind_group(g_rd.layoutTex, b, 3);
}

static RdPipeKeyInt depthKey(void)
{
    RdPipeKeyInt k = rd__post_key(RD_VS_BLIT, RD_FS_DEPTH_DOWN, RHI_FMT_UNKNOWN);
    k.depthFmt = RHI_FMT_D32F_S8;
    k.gs.ztst = RD_ZTST_ALWAYS;
    k.gs.zwrite = RD_ZWRITE_ON;
    return k;
}

/* the target's depth: SCENE's, the farthest of each 2x2 block
 * (depth_down_ps at SCENE texel 2p + 0.5, the four around it); a
 * depth-only pass of its own, the stencil cleared */
static bool depthFill(Replay *r, RdTargetRec *t, RdTargetRec *sc, uint32_t id)
{
    const RdPipeKeyInt k = depthKey();
    const RhiPipeline pipe = g_rd.fs[RD_FS_DEPTH_DOWN].id ? rd__get_pipeline(&k) : (RhiPipeline){0};
    if (!pipe.id || !sc->depth.id) {
        return false;
    }
    rd__replay_end_pass(r);
    RhiCommandList cl = rd__replay_cl();
    RhiTexture src;
    if (sc->depthSampled) {
        rd__transition(cl, sc->depth, &sc->depthState, RHI_STATE_DEPTH_READ);
        src = sc->depth;
    } else {
        src = rd__depth_copy_take(cl, sc, &s_sh.copy, "rd sheets SCENE depth copy");
    }
    const RhiBindGroup g = src.id ? depthGroup(src) : (RhiBindGroup){0};
    if (!g.id) {
        return false;
    }
    const uint32_t w = t->tw, h = t->th;
    rd__transition(cl, t->depth, &t->depthState, RHI_STATE_DEPTH_WRITE);
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.colorCount = 0;
    p.depth.texture = t->depth;
    p.depth.depthLoad = RHI_LOAD_DONT_CARE;
    p.depth.stencilLoad = RHI_LOAD_CLEAR;
    p.depth.clearStencil = 0;
    p.depth.store = RHI_STORE_STORE;
    p.depth.stencilStore = RHI_STORE_STORE;
    p.width = w;
    p.height = h;
    rd__perf_pass(cl, RD_PERF_PASS_RENDER, id, w, h, r->perfPost);
    rhi_cmd_checkpoint(cl, rd__replay_pass_push(RD_PASSK_PASS, id, w, h, id, w, h, 0, r->perfPost));
    rhi_cmd_begin_render_pass(cl, &p);
    rd__replay_viewport(w, h);
    const RhiRect all = {0, 0, w, h};
    rhi_cmd_set_scissor(cl, &all);
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.tex[0] = (float)sc->tw;
    cb.tex[1] = (float)sc->th;
    cb.tex[2] = 1.0f / (float)sc->tw;
    cb.tex[3] = 1.0f / (float)sc->th;
    /* SCENE's texels per the target's (its crop is SCENE's over the same
     * factor: none between them), no whole-number shortcut, the sample
     * point half a SCENE texel into the block */
    cb.param[0] = sc->sx / t->sx;
    cb.param[1] = sc->sy / t->sy;
    cb.param[2] = 0.0f;
    cb.param[3] = 0.0f;
    cb.scale[0] = cb.scale[1] = 0.5f;
    cb.uvRect[0] = (float)RD_SHEET_HALF_DEPTH_FORM;
    cb.uvRect[2] = 1.0f;
    rd__set_pipeline(cl, pipe, &k);
    rd__bind_uniform(cl, 0, rd__frame_group(w, h, 0.0f, 0.0f));
    rd__bind_uniform(cl, 1, rd__draw_group(&cb));
    rhi_cmd_set_bind_group(cl, 2, g);
    rd__replay_draw(cl, 3, 0, 1);
    rd__stats_here()->draws++;
    rhi_cmd_end_render_pass(cl);
    return true;
}

/* the composite's DrawCB: the target (tw x th) over SCENE's sw x sh, the
 * source shifted by `shift` target texels (the self-test's sabotage) */
static void compositeCB(IcoDrawCB *cb, uint32_t tw, uint32_t th, uint32_t sw, uint32_t sh,
                        float shift)
{
    memset(cb, 0, sizeof(*cb));
    for (int i = 0; i < 4; i++) {
        cb->col[i] = 0x80; /* modulate by 1.0 (blit_ps; blit_copy_ps reads none) */
    }
    cb->mode[0] = ICO_DF_TEXTURED | ICO_DF_TCC_RGBA;
    cb->uvRect[0] = shift;
    cb->uvRect[1] = 0.0f;
    cb->uvRect[2] = (float)sw / (float)RD_SHEET_HALF_DIV + shift;
    cb->uvRect[3] = (float)sh / (float)RD_SHEET_HALF_DIV;
    cb->tex[0] = (float)tw;
    cb->tex[1] = (float)th;
    cb->tex[2] = 1.0f / (float)tw;
    cb->tex[3] = 1.0f / (float)th;
}

static RhiPipeline compositePipe(RdPipeKeyInt *k)
{
    *k = rd__sheet_half_composite_key();
    return g_rd.fs[k->fs].id && g_rd.vs[RD_VS_BLIT].id ? rd__get_pipeline(k) : (RhiPipeline){0};
}

/* SCENE' = SCENE T + C, the target bilinear over SCENE; the target free */
static void composite(Replay *r)
{
    rd__replay_flush_run(r); /* the held sheets into the target first */
    rd__replay_end_pass(r);
    s_r.pending = false;
    RdTargetRec *t = &g_rd.targets[RD_SHEET_HALF_SLOT];
    RdTargetRec *sc = &g_rd.targets[RD_TARGET_SCENE];
    RdPipeKeyInt k;
    const RhiPipeline pipe = compositePipe(&k);
    if (!pipe.id || !t->color.id) {
        return; /* made at the span's start: cannot happen */
    }
    RhiCommandList cl = rd__replay_cl();
    const uint32_t sid = rd_target(RD_TARGET_SCENE).id, w = sc->tw, h = sc->th;
    const bool readable = rd__pass_wants_readable(sc);
    rd__transition(cl, t->color, &t->colorState, RHI_STATE_SHADER_READ);
    rd__transition(cl, sc->color, &sc->colorState,
                   readable ? RHI_STATE_RENDER_TARGET_READ : RHI_STATE_RENDER_TARGET);
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = sc->color;
    p.color[0].load = RHI_LOAD_LOAD;
    p.color[0].store = RHI_STORE_STORE;
    p.color[0].readable = readable;
    p.colorCount = 1;
    p.width = w;
    p.height = h;
    rd__perf_pass(cl, RD_PERF_PASS_RENDER, sid, w, h, r->perfPost);
    rhi_cmd_checkpoint(cl, rd__replay_pass_push(RD_PASSK_PASS, sid, w, h, 0, 0, 0, 0, r->perfPost));
    rhi_cmd_begin_render_pass(cl, &p);
    rd__replay_viewport(w, h);
    const RhiRect all = {0, 0, w, h};
    rhi_cmd_set_scissor(cl, &all);
    IcoDrawCB cb;
    compositeCB(&cb, t->tw, t->th, w, h, 0.0f);
    rd__set_pipeline(cl, pipe, &k);
    rd__bind_uniform(cl, 0, rd__frame_group(w, h, 0.0f, 0.0f));
    rd__bind_uniform(cl, 1, rd__draw_group(&cb));
    rhi_cmd_set_bind_group(cl, 2,
                           rd__tex_group(t->color, rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR,
                                                               RD_WRAP_CLAMP, RD_WRAP_CLAMP)));
    rd__replay_draw(cl, 3, 0, 1);
    rd__stats_here()->draws++;
    rhi_cmd_end_render_pass(cl);
    s_sh.composites++;
    blkAdd(&s_blk.composites, 1);
}

/* a span's start: the target made, its depth reduced, its pass begun
 * cleared (C 0, T 1) */
static bool beginSpan(Replay *r)
{
    RdTargetRec *t = ensureTarget();
    RdPipeKeyInt k;
    if (!t || !compositePipe(&k).id) {
        return false;
    }
    RdTargetRec *sc = &g_rd.targets[RD_TARGET_SCENE];
    const uint32_t id = slotId();
    rd__replay_flush_run(r); /* SCENE's held draws in their pass */
    if (!depthFill(r, t, sc, id)) {
        return false;
    }
    static const float kClear[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    rd__replay_begin_pass(r, t, t, id, id, RHI_LOAD_CLEAR, kClear, RHI_LOAD_LOAD, 0.0f, false);
    s_r.pending = true;
    s_sh.spans++;
    blkAdd(&s_blk.spans, 1);
    if (!s_sh.saidFirst) {
        s_sh.saidFirst = true;
        rd__log("sheet half: the first sheet reduced, frame %u, list %d (reported once)",
                g_rd.replayCounter, rd__passring_list_now());
    }
    return true;
}

static void refuse(int why)
{
    s_sh.refused++;
    s_sh.why[why]++;
    blkAdd(&s_blk.why[why], 1);
    if (!s_sh.saidWhy[why]) {
        s_sh.saidWhy[why] = true;
        rd__log("sheet half: a sheet drawn at full size: %s (frame %u, list %d; reported once "
                "for this reason)",
                kWhy[why], g_rd.replayCounter, rd__passring_list_now());
    }
}

bool rd__sheet_half_enter(Replay *r)
{
    if (s_sh.asked != 1) {
        return false; /* off: today's path */
    }
    newReplay();
    const int l = rd__passring_list_now();
    const bool scope = l >= RD_SHEET_HALF_LIST_FIRST && l <= RD_SHEET_HALF_LIST_LAST &&
                       (l > RD_SHEET_HALF_LIST_FIRST || s_r.fog);
    if (!scope || !rd__sheet_half_on()) {
        if (s_r.pending) {
            composite(r);
        }
        return false;
    }
    const RdSheetHalfDraw d = drawFacts(r);
    int why = rd__sheet_half_why(&d);
    if (why == RD_SHH_WHY_NONE && !s_r.pending && !beginSpan(r)) {
        why = RD_SHH_WHY_DEVICE;
    }
    if (why != RD_SHH_WHY_NONE) {
        if (s_r.pending) {
            composite(r);
        }
        refuse(why);
        return false;
    }
    const uint32_t id = slotId();
    s_r.color = r->st.color;
    s_r.depth = r->st.depth;
    r->st.color = id;
    r->st.depth = r->st.depth ? id : 0u;
    s_sh.taken++;
    blkAdd(&s_blk.taken, 1);
    return true;
}

void rd__sheet_half_leave(Replay *r, bool taken)
{
    if (taken) {
        r->st.color = s_r.color;
        r->st.depth = s_r.depth;
    }
}

void rd__sheet_half_cmd(Replay *r, const RdCmd *c)
{
    if (s_sh.asked != 1) {
        return;
    }
    newReplay();
    if (rd__cmd_is_state(c->type) || c->type == RDC_NOP || c->type == RDC_OVERLAY_TEXT ||
        (c->type >= RDC_MESH && c->type <= RDC_PARTICLES)) {
        return; /* no touch of SCENE; a VU draw decides in rd__sheet_half_enter */
    }
    if (s_r.pending) {
        composite(r);
    }
    if (c->type == RDC_POST_STUB && c->b[0] == RD_POST_FOG) {
        s_r.fog = true;
    }
}

void rd__sheet_half_list_end(Replay *r, int l)
{
    if (s_sh.asked == 1 && s_r.pending && s_r.replay == g_rd.replayCounter &&
        (l >= RD_SHEET_HALF_LIST_LAST || g_rdWin.stop)) {
        composite(r);
    }
}

/* ------------------------------------------------------------ lines */

void rd__sheet_half_init(void)
{
    const int env = s_sh.env;
    rd__depth_copy_free(&s_sh.copy);
    memset(&s_sh, 0, sizeof(s_sh));
    s_sh.env = env;
    s_sh.asked = -1;
    s_sh.force = -1;
    memset(&s_r, 0, sizeof(s_r));
    memset(&s_blk, 0, sizeof(s_blk));
    (void)rd__sheet_half_asked(); /* decided before the first temporary is made */
}

/* the refusals as "reason n, ..." (the counts given), "none" without */
static void whyList(char *out, size_t size, const uint64_t *w)
{
    size_t at = 0;
    out[0] = '\0';
    for (int i = RD_SHH_WHY_NONE + 1; i < RD_SHH_WHY_COUNT && at < size; i++) {
        if (w[i]) {
            const int n = snprintf(out + at, size - at, "%s%s %llu", at ? ", " : "", kWhy[i],
                                   (unsigned long long)w[i]);
            at += n > 0 ? (size_t)n : 0u;
        }
    }
    if (!out[0]) {
        snprintf(out, size, "none");
    }
}

void rd__sheet_half_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t comps = __atomic_exchange_n(&s_blk.composites, 0, __ATOMIC_RELAXED);
    const uint64_t spans = __atomic_exchange_n(&s_blk.spans, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_SHH_WHY_COUNT], refused = 0;
    for (int i = 0; i < RD_SHH_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
        refused += w[i];
    }
    if (taken + refused == 0) {
        return; /* off, or no sheet: nothing to say each 10 s */
    }
    char list[400];
    whyList(list, sizeof(list), w);
    fprintf(stderr,
            "window: sheet half: %llu sheets reduced in %llu spans (%llu composites); %llu at "
            "full size: %s\n",
            (unsigned long long)taken, (unsigned long long)spans, (unsigned long long)comps,
            (unsigned long long)refused, list);
}

void rd__sheet_half_text(char *out, size_t size)
{
    const char *words = NULL;
    (void)rd__sheet_half_test_state(&words);
    char list[400];
    whyList(list, sizeof(list), s_sh.why);
    snprintf(out, size,
             "sheet half %s (self-test %s): %llu sheets reduced, %llu refused, %llu composites; "
             "refused by reason: %s",
             rd__sheet_half_on() ? "on" : "off", words, (unsigned long long)s_sh.taken,
             (unsigned long long)s_sh.refused, (unsigned long long)s_sh.composites, list);
}

void rd__sheet_half_counts(uint64_t *taken, uint64_t *refused, uint64_t *composites)
{
    if (taken) {
        *taken = s_sh.taken;
    }
    if (refused) {
        *refused = s_sh.refused;
    }
    if (composites) {
        *composites = s_sh.composites;
    }
}

/* ------------------------------------------------------------ the self-test
 * A 16x16 RGBA8 picture of 4x4 blocks (picAt: each its colour and alpha)
 * and an 8x8 sheets target of 2x2 blocks (sheetAt: C and T), both filled by
 * CLEAR loads in render areas of their own; the composite drawn over the
 * picture as the replay draws it; read back.  Passed: every texel's RGB
 * within RD_SHEET_HALF_TEST_BOUND levels of S T + C, C and T the bilinear
 * taps of the target at the texel's centre (each tap's channel at 8 bits,
 * the interpolated value at 8 bits as blit_copy_ps rounds it), and its
 * alpha the picture's own.  Sabotage: the source one target texel right. */

#define SHT_W 16u
#define SHT_H 16u
#define SHT_TW (SHT_W / RD_SHEET_HALF_DIV)
#define SHT_TH (SHT_H / RD_SHEET_HALF_DIV)
#define SHT_PB 4u /* the picture's blocks */
#define SHT_SB 2u /* the target's blocks */

/* the picture's channel c over its 4x4 blocks, and the target's over its
 * 2x2 blocks (C in R, G and B, at most 127; T in A, 255 in every fifth
 * block): spread over the levels by multiplication, both sides of 128 */
static uint8_t picAt(uint32_t x, uint32_t y, int c)
{
    const uint32_t b = (x / SHT_PB) + 4u * (y / SHT_PB);
    return (uint8_t)(((b * 53u + (uint32_t)c * 89u + 7u) * 29u) & 255u);
}

static uint8_t sheetAt(uint32_t x, uint32_t y, int c)
{
    const uint32_t b = (x / SHT_SB) + 4u * (y / SHT_SB);
    if (c < 3) {
        return (uint8_t)((((b * 37u + (uint32_t)c * 71u + 3u) * 13u) & 255u) >> 1);
    }
    return b % 5u == 0u ? 255u : (uint8_t)(((b * 61u + 11u) * 7u) & 255u);
}

/* the target's channel c, bilinear at target coordinate (u, v) in texels
 * (centres at k + 0.5), clamped to the edge, rounded to 8 bits */
static double sheetTap(double u, double v, int c)
{
    const double fu = u - 0.5, fv = v - 0.5;
    int x0 = (int)(fu < 0.0 ? -1 : (int)fu), y0 = (int)(fv < 0.0 ? -1 : (int)fv);
    const double ax = fu - (double)x0, ay = fv - (double)y0;
    double s = 0.0;
    for (int j = 0; j < 2; j++) {
        for (int i = 0; i < 2; i++) {
            int x = x0 + i, y = y0 + j;
            x = x < 0 ? 0 : x >= (int)SHT_TW ? (int)SHT_TW - 1 : x;
            y = y < 0 ? 0 : y >= (int)SHT_TH ? (int)SHT_TH - 1 : y;
            const double wgt = (i ? ax : 1.0 - ax) * (j ? ay : 1.0 - ay);
            s += wgt * (double)sheetAt((uint32_t)x, (uint32_t)y, c);
        }
    }
    return (double)(int)(s + 0.5);
}

static bool shtFail(const char *words)
{
    s_sh.test = 2;
    snprintf(s_sh.words, sizeof(s_sh.words), "%s", words);
    rd__log("sheet half: off for the run (self-test %s): lists 4-6's sheets drawn into SCENE "
            "as before",
            words);
    return false;
}

/* t (w x h, format) filled by CLEAR loads over blocks of `blk` texels from at */
static void shtFill(RhiCommandList cl, RhiTexture t, RhiState *st, uint32_t w, uint32_t h,
                    uint32_t blk, uint8_t (*at)(uint32_t, uint32_t, int))
{
    rd__transition(cl, t, st, RHI_STATE_RENDER_TARGET);
    for (uint32_t y = 0; y < h; y += blk) {
        for (uint32_t x = 0; x < w; x += blk) {
            RhiRenderPassDesc p;
            memset(&p, 0, sizeof(p));
            p.color[0].texture = t;
            p.color[0].load = RHI_LOAD_CLEAR;
            for (int c = 0; c < 4; c++) {
                p.color[0].clear[c] = (float)at(x, y, c) / 255.0f;
            }
            p.color[0].store = RHI_STORE_STORE;
            p.colorCount = 1;
            p.width = w;
            p.height = h;
            p.area = (RhiRect){(int32_t)x, (int32_t)y, blk, blk};
            rhi_cmd_begin_render_pass(cl, &p);
            rhi_cmd_end_render_pass(cl);
        }
    }
}

bool rd__sheet_half_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || !rd__sheet_half_asked()) {
        return true; /* not asked here: nothing made, nothing to check */
    }
    s_sh.test = 0;
    s_sh.words[0] = '\0';
    if (!vulkan()) {
        return shtFail("not run: under Vulkan alone");
    }
    RdPipeKeyInt k;
    const RhiPipeline pipe = compositePipe(&k);
    if (!pipe.id) {
        return shtFail("not run: the composite's pipeline could not be made");
    }
    if (!g_rd.fs[RD_FS_DEPTH_DOWN].id) {
        return shtFail("not run: depth_down_ps not in this build");
    }
    RhiTexture pic = rhi_create_texture(&(RhiTextureDesc){
        SHT_W, SHT_H, 1, RHI_FMT_RGBA8_UNORM,
        RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC, "rd sheet half picture", 0});
    RhiTexture sheet = rhi_create_texture(&(RhiTextureDesc){SHT_TW, SHT_TH, 1, RD_SHEET_HALF_FORMAT,
                                                            RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED,
                                                            "rd sheet half target", 0});
    const size_t size = (size_t)(SHT_W * 4u + 256u) * SHT_H;
    uint8_t *back = malloc(size);
    uint32_t pitch = 0;
    const bool sabotage = rd__sheet_half_env(NULL) == 2;
    const char *err = NULL;
    if (!pic.id || !sheet.id) {
        err = "not run: its textures could not be made";
    } else if (!back) {
        err = "not run: no memory for its readback";
    }
    RhiState sPic = RHI_STATE_UNDEFINED, sSheet = RHI_STATE_UNDEFINED;
    if (!err) {
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            err = "not run: no command list";
        } else {
            shtFill(cl, pic, &sPic, SHT_W, SHT_H, SHT_PB, picAt);
            shtFill(cl, sheet, &sSheet, SHT_TW, SHT_TH, SHT_SB, sheetAt);
            rd__transition(cl, sheet, &sSheet, RHI_STATE_SHADER_READ);
            rd__transition(cl, pic, &sPic, RHI_STATE_RENDER_TARGET);
            IcoDrawCB cb;
            compositeCB(&cb, SHT_TW, SHT_TH, SHT_W, SHT_H, sabotage ? 1.0f : 0.0f);
            const RdUniform frame = rd__frame_group(SHT_W, SHT_H, 0.0f, 0.0f);
            const RdUniform draw = rd__draw_group(&cb);
            const RhiBindGroup g =
                rd__tex_group(sheet, rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP,
                                                 RD_WRAP_CLAMP));
            if (!frame.group.id || !draw.group.id || !g.id) {
                err = "not run: no bind group";
            } else {
                RhiRenderPassDesc p;
                memset(&p, 0, sizeof(p));
                p.color[0].texture = pic;
                p.color[0].load = RHI_LOAD_LOAD;
                p.color[0].store = RHI_STORE_STORE;
                p.colorCount = 1;
                p.width = SHT_W;
                p.height = SHT_H;
                rhi_cmd_begin_render_pass(cl, &p);
                const RhiViewport vp = {0.0f, 0.0f, (float)SHT_W, (float)SHT_H, 0.0f, 1.0f};
                rhi_cmd_set_viewport(cl, &vp);
                const RhiRect all = {0, 0, SHT_W, SHT_H};
                rhi_cmd_set_scissor(cl, &all);
                rd__set_pipeline(cl, pipe, &k);
                rd__bind_uniform(cl, 0, frame);
                rd__bind_uniform(cl, 1, draw);
                rhi_cmd_set_bind_group(cl, 2, g);
                rhi_cmd_draw(cl, 3, 0, 1);
                rhi_cmd_end_render_pass(cl);
            }
            rd__transition(cl, pic, &sPic, RHI_STATE_COPY_SRC);
            rhi_end_commands(cl);
            rhi_submit(cl);
            rhi_wait_idle();
            if (!err && (rhi_device_lost() ||
                         !rhi_readback_texture(pic, RHI_ASPECT_COLOR, back, size, &pitch) ||
                         pitch < SHT_W * 4u || (size_t)pitch * SHT_H > size)) {
                err = rhi_device_lost() ? "not run: the graphics device was lost"
                                        : "not run: a readback failed";
            }
        }
    }
    char words[200];
    words[0] = '\0';
    int worst = 0;
    for (uint32_t i = 0; i < SHT_W * SHT_H && !err && !words[0]; i++) {
        const uint32_t x = i % SHT_W, y = i / SHT_W;
        const double u = ((double)x + 0.5) / (double)RD_SHEET_HALF_DIV;
        const double v = ((double)y + 0.5) / (double)RD_SHEET_HALF_DIV;
        const double tt = sheetTap(u, v, 3) / 255.0;
        for (int c = 0; c < 4; c++) {
            const uint8_t got = back[(size_t)y * pitch + x * 4u + (uint32_t)c];
            double want = (double)picAt(x, y, c);
            if (c < 3) {
                want = want * tt + sheetTap(u, v, c);
                want = want > 255.0 ? 255.0 : want;
            }
            const int d = (int)got - (int)(want + 0.5);
            const int ad = d < 0 ? -d : d;
            worst = ad > worst ? ad : worst;
            /* no brackets in the words: the tests read them up to the next ')' */
            if (ad > (c < 3 ? RD_SHEET_HALF_TEST_BOUND : 0)) {
                snprintf(words, sizeof(words),
                         "failed at texel %u, %u %u, channel %d: %u for %d, bound %d%s", i, x, y, c,
                         got, (int)(want + 0.5), c < 3 ? RD_SHEET_HALF_TEST_BOUND : 0,
                         sabotage ? ", ICO_RD_SHEET_HALF=sabotage" : "");
                break;
            }
        }
    }
    free(back);
    rd__retire_texture(sheet);
    rd__retire_texture(pic);
    if (err) {
        return shtFail(err);
    }
    if (words[0]) {
        return shtFail(words);
    }
    s_sh.test = 1;
    snprintf(s_sh.words, sizeof(s_sh.words),
             "passed: %ux%u texels composited from a %ux%u target within %d levels of S T + C, "
             "largest difference %d, the alpha unchanged",
             SHT_W, SHT_H, SHT_TW, SHT_TH, RD_SHEET_HALF_TEST_BOUND, worst);
    rd__log("sheet half: on (self-test %s)", s_sh.words);
    return true;
}
