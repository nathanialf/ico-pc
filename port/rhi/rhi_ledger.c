/* rhi_ledger.c: a picture's attachment traffic pass by pass and the reader of
 * every load and store (rhi_ledger.h). */
#include "rhi_ledger.h"

#include <stdlib.h>
#include <string.h>

#include "rhi_traffic.h"

bool g_rhiLedgerOn;

/* ------------------------------------------------------------ the tables
   open addressing by handle, linear probing; an entry made again is
   overwritten (handles come back after a destroy) */
#define TEX_BITS 14u
#define PIPE_BITS 14u
#define BG_BITS 16u
#define BG_USES 8u
#define SH_BITS 13u

typedef struct TexSlot {
    uint32_t id;
    uint32_t w, h;
    uint8_t format, samples;
    char name[24];
} TexSlot;

typedef struct PipeSlot {
    uint32_t id;
    RhiDepthStencilState ds;
    RhiBlendState blend;
    uint8_t colorCount, dstRead, noRaster;
    uint32_t dynamic;
    char name[40];
    char fs[40]; /* the fragment shader's entry (the layers report) */
} PipeSlot;

typedef struct ShSlot {
    uint32_t id;
    char name[40];
} ShSlot;

typedef struct Use {
    uint32_t tex;
    uint8_t aspect;
} Use;

typedef struct BgSlot {
    uint32_t id;
    uint8_t n;
    Use use[BG_USES];
} BgSlot;

static TexSlot *s_tex;
static PipeSlot *s_pipe;
static BgSlot *s_bg;
static ShSlot *s_sh;

static uint32_t hashOf(uint32_t id, uint32_t bits)
{
    return (id * 2654435761u) >> (32u - bits);
}

#define FIND(table, bits, key, create)                                                             \
    do {                                                                                           \
        const uint32_t mask_ = (1u << (bits)) - 1u;                                                \
        uint32_t i_ = hashOf((key), (bits));                                                       \
        for (uint32_t k_ = 0; k_ <= mask_; k_++, i_ = (i_ + 1u) & mask_) {                         \
            if ((table)[i_].id == (key)) {                                                         \
                slot = &(table)[i_];                                                               \
                break;                                                                             \
            }                                                                                      \
            if ((table)[i_].id == 0u) {                                                            \
                if (create) {                                                                      \
                    slot = &(table)[i_];                                                           \
                    memset(slot, 0, sizeof(*slot));                                                \
                    slot->id = (key);                                                              \
                }                                                                                  \
                break;                                                                             \
            }                                                                                      \
        }                                                                                          \
    } while (0)

static TexSlot *texOf(uint32_t id)
{
    TexSlot *slot = NULL;
    if (s_tex && id) {
        FIND(s_tex, TEX_BITS, id, false);
    }
    return slot;
}

static PipeSlot *pipeOf(uint32_t id)
{
    PipeSlot *slot = NULL;
    if (s_pipe && id) {
        FIND(s_pipe, PIPE_BITS, id, false);
    }
    return slot;
}

static BgSlot *bgOf(uint32_t id)
{
    BgSlot *slot = NULL;
    if (s_bg && id) {
        FIND(s_bg, BG_BITS, id, false);
    }
    return slot;
}

/* ------------------------------------------------------------ the log */
enum { EV_PASS = 1, EV_END, EV_DRAW, EV_COPY };

enum { RD_COLOR = 1u, RD_DEPTH = 2u, RD_STENCIL = 4u };

typedef struct Ev {
    uint8_t kind;
    uint8_t reads;  /* a draw: RD_* of its pass's attachments it reads */
    uint8_t opaque; /* a draw: small, opaque, full mask, reads none */
    uint8_t aspect; /* a copy: the source's aspect */
    uint8_t full;   /* a copy: the whole destination written */
    uint32_t pass;  /* the pass it belongs to (UINT32_MAX none); a pass: its index */
    uint32_t pipe;
    uint32_t use0, nuse; /* a draw: its sampled textures */
    uint32_t src, dst;
    RhiRect region; /* a copy's destination region */
    /* a draw, for the layers report: its scissor within the render area,
       vertices, the state it was drawn under, its occlusion query (-1 none)
       and the frame slot the query is in */
    RhiRect box;
    uint32_t vertices;
    uint8_t indexed, blend, depthTest, depthWrite, stencilTest, writeMask, qslot;
    uint8_t srcColor, dstColor, srcAlpha, dstAlpha;
    int32_t query;
    int32_t tag; /* the tagger's word (rhi_ledger_set_tagger), -1 none */
} Ev;

typedef struct PassRec {
    RhiRenderPassDesc d;
    uint8_t stencilOp;   /* the effective stencil load (RHI_LOAD_COUNT: untouched) */
    uint8_t stencilKept; /* the stencil stored */
    char label[48];
    uint32_t picture;
    uint32_t ev, end, draws;
} PassRec;

static Ev *s_ev;
static uint32_t s_nev, s_cap;
static Use *s_use;
static uint32_t s_nuse, s_ucap;
static PassRec *s_pass;
static uint32_t s_npass, s_pcap;
static uint32_t s_picture, s_open = UINT32_MAX;
static char s_label[48];
bool g_rhiLedgerLayers;
static int (*s_tagger)(void);
static uint32_t s_nq[RHI_FRAMES_IN_FLIGHT];

/* the state the draws are recorded under */
static PipeSlot s_cur;
static bool s_haveCur, s_dynDepth, s_dynBlend;
static bool s_depthTest, s_depthWrite;
static RhiCompare s_depthCmp;
static RhiBlendState s_blendDyn;
static RhiRect s_scissor;
static uint32_t s_groups[8];

typedef struct PendingJobs {
    const void *jobs;
    PipeSlot *slots;
    uint32_t n;
} PendingJobs;

static PendingJobs s_jobs[8];

static void *grow(void *p, uint32_t *cap, uint32_t need, size_t size)
{
    if (need <= *cap) {
        return p;
    }
    uint32_t c = *cap ? *cap * 2u : 1024u;
    while (c < need) {
        c *= 2u;
    }
    void *q = realloc(p, (size_t)c * size);
    if (!q) {
        return NULL;
    }
    *cap = c;
    return q;
}

static Ev *newEv(uint8_t kind)
{
    Ev *e = grow(s_ev, &s_cap, s_nev + 1u, sizeof(Ev));
    if (!e) {
        return NULL;
    }
    s_ev = e;
    Ev *v = &s_ev[s_nev++];
    memset(v, 0, sizeof(*v));
    v->kind = kind;
    v->pass = s_open;
    return v;
}

void rhi_ledger_enable(bool on)
{
    if (on && !s_tex) {
        s_tex = calloc(1u << TEX_BITS, sizeof(TexSlot));
        s_pipe = calloc(1u << PIPE_BITS, sizeof(PipeSlot));
        s_bg = calloc(1u << BG_BITS, sizeof(BgSlot));
        s_sh = calloc(1u << SH_BITS, sizeof(ShSlot));
        if (!s_tex || !s_pipe || !s_bg || !s_sh) {
            free(s_tex);
            free(s_pipe);
            free(s_bg);
            free(s_sh);
            s_tex = NULL;
            s_pipe = NULL;
            s_bg = NULL;
            s_sh = NULL;
            on = false;
        }
    }
    g_rhiLedgerOn = on;
}

void rhi_ledger_reset(void)
{
    s_nev = s_nuse = s_npass = 0;
    s_picture = 0;
    memset(s_nq, 0, sizeof(s_nq));
    s_open = UINT32_MAX;
    s_label[0] = '\0';
}

void rhi_ledger_mark(void)
{
    s_picture++;
}

void rhi_ledger_label(const char *label)
{
    if (!g_rhiLedgerOn) {
        return;
    }
    snprintf(s_label, sizeof(s_label), "%s", label ? label : "");
}

void rhi_ledger_texture_made(RhiTexture t, const RhiTextureDesc *desc)
{
    if (!g_rhiLedgerOn || !t.id || !desc || !s_tex) {
        return;
    }
    TexSlot *slot = NULL;
    FIND(s_tex, TEX_BITS, t.id, true);
    if (slot) {
        slot->w = desc->width;
        slot->h = desc->height;
        slot->format = (uint8_t)desc->format;
        slot->samples = (uint8_t)(desc->samples > 1u ? desc->samples : 1u);
        snprintf(slot->name, sizeof(slot->name), "%s", desc->debugName ? desc->debugName : "");
    }
}

void rhi_ledger_shader_made(RhiShader sh, const RhiShaderDesc *desc)
{
    if (!g_rhiLedgerOn || !sh.id || !desc || !s_sh) {
        return;
    }
    ShSlot *slot = NULL;
    FIND(s_sh, SH_BITS, sh.id, true);
    if (slot) {
        const char *n = desc->debugName && desc->debugName[0] ? desc->debugName
                        : desc->entryPoint                    ? desc->entryPoint
                                                              : "";
        snprintf(slot->name, sizeof(slot->name), "%s", n);
    }
}

static const char *shaderName(uint32_t id)
{
    ShSlot *slot = NULL;
    if (s_sh && id) {
        FIND(s_sh, SH_BITS, id, false);
    }
    return slot ? slot->name : "";
}

static void pipeFill(PipeSlot *slot, const RhiPipelineDesc *desc)
{
    const uint32_t id = slot->id;
    memset(slot, 0, sizeof(*slot));
    slot->id = id;
    slot->ds = desc->depthStencil;
    slot->blend = desc->blend[0];
    slot->colorCount = (uint8_t)desc->colorCount;
    slot->dstRead = (uint8_t)desc->dstRead;
    slot->noRaster = desc->noRaster ? 1u : 0u;
    slot->dynamic = desc->dynamic;
    snprintf(slot->name, sizeof(slot->name), "%s", desc->debugName ? desc->debugName : "");
    snprintf(slot->fs, sizeof(slot->fs), "%s",
             desc->noRaster ? "(no raster)" : shaderName(desc->fragment.id));
}

void rhi_ledger_pipeline_made(RhiPipeline p, const RhiPipelineDesc *desc)
{
    if (!g_rhiLedgerOn || !p.id || !desc || !s_pipe) {
        return;
    }
    PipeSlot *slot = NULL;
    FIND(s_pipe, PIPE_BITS, p.id, true);
    if (slot) {
        pipeFill(slot, desc);
    }
}

void rhi_ledger_pipelines_begun(const void *jobs, const RhiPipelineDesc *descs, uint32_t n)
{
    if (!g_rhiLedgerOn || !jobs || !descs || !n) {
        return;
    }
    for (uint32_t k = 0; k < 8u; k++) {
        if (!s_jobs[k].jobs) {
            s_jobs[k].slots = calloc(n, sizeof(PipeSlot));
            if (!s_jobs[k].slots) {
                return;
            }
            for (uint32_t i = 0; i < n; i++) {
                pipeFill(&s_jobs[k].slots[i], &descs[i]);
            }
            s_jobs[k].jobs = jobs;
            s_jobs[k].n = n;
            return;
        }
    }
}

void rhi_ledger_pipelines_ended(const void *jobs, const RhiPipeline *out)
{
    for (uint32_t k = 0; jobs && k < 8u; k++) {
        if (s_jobs[k].jobs != jobs) {
            continue;
        }
        for (uint32_t i = 0; out && s_pipe && i < s_jobs[k].n; i++) {
            if (!out[i].id) {
                continue;
            }
            PipeSlot *slot = NULL;
            FIND(s_pipe, PIPE_BITS, out[i].id, true);
            if (slot) {
                *slot = s_jobs[k].slots[i];
                slot->id = out[i].id;
            }
        }
        free(s_jobs[k].slots);
        memset(&s_jobs[k], 0, sizeof(s_jobs[k]));
    }
}

void rhi_ledger_bind_group_made(RhiBindGroup g, const RhiBindGroupDesc *desc)
{
    if (!g_rhiLedgerOn || !g.id || !desc || !s_bg) {
        return;
    }
    BgSlot *slot = NULL;
    FIND(s_bg, BG_BITS, g.id, true);
    if (!slot) {
        return;
    }
    slot->n = 0;
    for (uint32_t i = 0; i < desc->bindingCount && desc->bindings; i++) {
        const RhiBinding *b = &desc->bindings[i];
        if ((b->type == RHI_BIND_SAMPLED_TEXTURE || b->type == RHI_BIND_STORAGE_TEXTURE ||
             b->type == RHI_BIND_INPUT_ATTACHMENT) &&
            b->texture.id && slot->n < BG_USES) {
            slot->use[slot->n].tex = b->texture.id;
            slot->use[slot->n].aspect = (uint8_t)b->aspect;
            slot->n++;
        }
    }
}

void rhi_ledger_pass(const RhiRenderPassDesc *pass, bool loadOpNone, bool stencilAttachRo)
{
    if (!g_rhiLedgerOn || !pass) {
        return;
    }
    PassRec *p = grow(s_pass, &s_pcap, s_npass + 1u, sizeof(PassRec));
    if (!p) {
        return;
    }
    s_pass = p;
    PassRec *r = &s_pass[s_npass];
    memset(r, 0, sizeof(*r));
    r->d = *pass;
    const RhiDepthAttachment *d = &pass->depth;
    r->stencilOp = (uint8_t)d->stencilLoad;
    r->stencilKept = !d->readOnlyDepth && d->stencilStore == RHI_STORE_STORE;
    if (d->readOnlyDepth && d->stencilUntouched && loadOpNone) {
        r->stencilOp = RHI_LOAD_COUNT;
        r->stencilKept = 0;
    } else if (d->readOnlyDepth && d->stencilDiscard && stencilAttachRo) {
        r->stencilOp = RHI_LOAD_DONT_CARE;
        r->stencilKept = 0;
    }
    snprintf(r->label, sizeof(r->label), "%s", s_label[0] ? s_label : "(no piece label)");
    s_label[0] = '\0';
    r->picture = s_picture;
    s_open = s_npass++;
    Ev *e = newEv(EV_PASS);
    if (e) {
        e->pass = s_open;
        r->ev = s_nev - 1u;
        r->end = UINT32_MAX;
    }
    s_scissor = pass->area.w ? pass->area : (RhiRect){0, 0, pass->width, pass->height};
    s_dynDepth = s_dynBlend = false;
}

void rhi_ledger_pass_end(void)
{
    if (!g_rhiLedgerOn || s_open == UINT32_MAX) {
        return;
    }
    Ev *e = newEv(EV_END);
    if (e) {
        s_pass[s_open].end = s_nev - 1u;
    }
    s_open = UINT32_MAX;
}

void rhi_ledger_set_pipeline(RhiPipeline p)
{
    if (!g_rhiLedgerOn) {
        return;
    }
    const PipeSlot *slot = pipeOf(p.id);
    s_haveCur = slot != NULL;
    if (slot) {
        s_cur = *slot;
    }
}

void rhi_ledger_set_bind_group(uint32_t group, RhiBindGroup g)
{
    if (g_rhiLedgerOn && group < 8u) {
        s_groups[group] = g.id;
    }
}

void rhi_ledger_depth_state(bool test, bool write, RhiCompare cmp)
{
    if (!g_rhiLedgerOn) {
        return;
    }
    s_dynDepth = true;
    s_depthTest = test;
    s_depthWrite = write;
    s_depthCmp = cmp;
}

void rhi_ledger_blend_state(const RhiBlendState *blend)
{
    if (g_rhiLedgerOn && blend) {
        s_dynBlend = true;
        s_blendDyn = *blend;
    }
}

void rhi_ledger_scissor(const RhiRect *r)
{
    if (g_rhiLedgerOn && r) {
        s_scissor = *r;
    }
}

static bool dstFactor(RhiBlendFactor f)
{
    return f == RHI_BF_DST_COLOR || f == RHI_BF_ONE_MINUS_DST_COLOR || f == RHI_BF_DST_ALPHA ||
           f == RHI_BF_ONE_MINUS_DST_ALPHA;
}

static bool stencilOpReads(RhiStencilOp o)
{
    return o != RHI_SO_KEEP && o != RHI_SO_ZERO && o != RHI_SO_REPLACE;
}

static bool faceReads(const RhiStencilFace *f)
{
    return f->compare != RHI_CMP_ALWAYS || stencilOpReads(f->pass) || stencilOpReads(f->fail) ||
           stencilOpReads(f->depthFail);
}

void rhi_ledger_draw(uint32_t vertices, bool indexed)
{
    if (!g_rhiLedgerOn || s_open == UINT32_MAX) {
        return;
    }
    PassRec *p = &s_pass[s_open];
    p->draws++;
    Ev *e = newEv(EV_DRAW);
    if (!e) {
        return;
    }
    uint8_t reads = 0;
    bool fullMask = false;
    e->query = -1;
    e->tag = s_tagger ? s_tagger() : -1;
    e->vertices = vertices;
    e->indexed = indexed ? 1u : 0u;
    if (s_haveCur && !s_cur.noRaster) {
        e->pipe = s_cur.id;
        const RhiBlendState b =
            (s_cur.dynamic & RHI_DYN_BLEND) && s_dynBlend ? s_blendDyn : s_cur.blend;
        const bool dyn = (s_cur.dynamic & RHI_DYN_DEPTH) && s_dynDepth;
        const bool test = dyn ? s_depthTest : s_cur.ds.depthTest;
        const RhiCompare cmp = dyn ? s_depthCmp : s_cur.ds.depthCompare;
        if (p->d.colorCount && s_cur.colorCount) {
            if (s_cur.dstRead != RHI_DST_READ_NONE ||
                (b.enable && b.writeMask &&
                 (b.dstColor != RHI_BF_ZERO || b.dstAlpha != RHI_BF_ZERO || dstFactor(b.srcColor) ||
                  dstFactor(b.srcAlpha)))) {
                reads |= RD_COLOR;
            }
            fullMask = b.writeMask == 0xFu;
            e->writeMask = (uint8_t)b.writeMask;
            e->blend = b.enable && b.writeMask ? 1u : 0u;
            e->srcColor = (uint8_t)b.srcColor;
            e->dstColor = (uint8_t)b.dstColor;
            e->srcAlpha = (uint8_t)b.srcAlpha;
            e->dstAlpha = (uint8_t)b.dstAlpha;
        }
        e->depthTest = p->d.depth.texture.id && test && cmp != RHI_CMP_ALWAYS;
        e->depthWrite =
            p->d.depth.texture.id && !p->d.depth.readOnlyDepth &&
            ((s_cur.dynamic & RHI_DYN_DEPTH) && s_dynDepth ? s_depthWrite : s_cur.ds.depthWrite);
        e->stencilTest = p->d.depth.texture.id && s_cur.ds.stencilTest;
        if (p->d.depth.texture.id && test && cmp != RHI_CMP_ALWAYS) {
            reads |= RD_DEPTH;
        }
        if (p->d.depth.texture.id && s_cur.ds.stencilTest &&
            (faceReads(&s_cur.ds.front) || faceReads(&s_cur.ds.back))) {
            reads |= RD_STENCIL;
        }
    }
    e->reads = reads;
    const RhiRect a = p->d.area.w ? p->d.area : (RhiRect){0, 0, p->d.width, p->d.height};
    {
        const int64_t x0 = s_scissor.x > a.x ? s_scissor.x : a.x;
        const int64_t y0 = s_scissor.y > a.y ? s_scissor.y : a.y;
        const int64_t x1s = (int64_t)s_scissor.x + s_scissor.w, x1a = (int64_t)a.x + a.w;
        const int64_t y1s = (int64_t)s_scissor.y + s_scissor.h, y1a = (int64_t)a.y + a.h;
        const int64_t x1 = x1s < x1a ? x1s : x1a, y1 = y1s < y1a ? y1s : y1a;
        if (x1 > x0 && y1 > y0) {
            e->box = (RhiRect){(int32_t)x0, (int32_t)y0, (uint32_t)(x1 - x0), (uint32_t)(y1 - y0)};
        }
    }
    e->opaque = !reads && fullMask && !indexed && vertices <= 6u && s_scissor.x <= a.x &&
                s_scissor.y <= a.y && (int64_t)s_scissor.x + s_scissor.w >= (int64_t)a.x + a.w &&
                (int64_t)s_scissor.y + s_scissor.h >= (int64_t)a.y + a.h;
    e->use0 = s_nuse;
    for (uint32_t g = 0; g < 8u; g++) {
        const BgSlot *bg = bgOf(s_groups[g]);
        for (uint32_t k = 0; bg && k < bg->n; k++) {
            Use *u = grow(s_use, &s_ucap, s_nuse + 1u, sizeof(Use));
            if (!u) {
                return;
            }
            s_use = u;
            s_use[s_nuse++] = bg->use[k];
            e->nuse++;
        }
    }
}

void rhi_ledger_copy(RhiTexture src, RhiViewAspect aspect, RhiTexture dst, RhiRect region)
{
    if (!g_rhiLedgerOn) {
        return;
    }
    s_label[0] = '\0'; /* a copy's piece label is not the next pass's */
    Ev *e = newEv(EV_COPY);
    if (!e) {
        return;
    }
    e->src = src.id;
    e->dst = dst.id;
    if (e->pass == UINT32_MAX && s_npass) {
        e->pass = s_npass - 1u; /* outside a pass: the pass before it (its name) */
    }
    const TexSlot *t = texOf(src.id);
    e->aspect = (uint8_t)aspect;
    if (aspect == RHI_ASPECT_COLOR && t &&
        (t->format == RHI_FMT_D32F || t->format == RHI_FMT_D32F_S8)) {
        e->aspect = RHI_ASPECT_DEPTH; /* a depth texture's copy: its depth aspect */
    }
    const TexSlot *d = texOf(dst.id);
    e->region = region;
    e->full = d && region.x == 0 && region.y == 0 && region.w >= d->w && region.h >= d->h;
}

/* the phone's lines' megabyte (rd_pass_order.h: 2^20 bytes) */
#define MIB 1048576.0

/* ------------------------------------------------------------ the analysis */
static bool aspectMatch(uint8_t aspect, int at)
{
    if (at == RHI_LEDGER_AT_COLOR) {
        return aspect == RHI_ASPECT_COLOR || aspect == RHI_ASPECT_UINT;
    }
    return aspect == (at == RHI_LEDGER_AT_DEPTH ? RHI_ASPECT_DEPTH : RHI_ASPECT_STENCIL);
}

static bool samples(const Ev *e, uint32_t tex, int at)
{
    for (uint32_t k = 0; k < e->nuse; k++) {
        if (s_use[e->use0 + k].tex == tex && aspectMatch(s_use[e->use0 + k].aspect, at)) {
            return true;
        }
    }
    return false;
}

/* the pass's attachment of aspect `at` that is tex: its load op (LOAD_COUNT:
   untouched) and whether it is stored; false when tex is not attached so */
static bool attached(const PassRec *p, uint32_t tex, int at, uint8_t *op, bool *stored)
{
    if (at == RHI_LEDGER_AT_COLOR) {
        for (uint32_t i = 0; i < p->d.colorCount && i < RHI_MAX_COLOR_TARGETS; i++) {
            if (p->d.color[i].texture.id == tex) {
                *op = (uint8_t)p->d.color[i].load;
                *stored = p->d.color[i].store == RHI_STORE_STORE;
                return true;
            }
        }
        return false;
    }
    if (!p->d.depth.texture.id || p->d.depth.texture.id != tex) {
        return false;
    }
    if (at == RHI_LEDGER_AT_DEPTH) {
        *op = (uint8_t)p->d.depth.depthLoad;
        *stored = !p->d.depth.readOnlyDepth && p->d.depth.store == RHI_STORE_STORE;
    } else {
        *op = p->stencilOp;
        *stored = p->stencilKept != 0;
    }
    return true;
}

static bool wholeArea(const PassRec *p)
{
    const RhiRect a = p->d.area;
    return a.w == 0 || a.h == 0 ||
           (a.x <= 0 && a.y <= 0 && a.w >= p->d.width && a.h >= p->d.height);
}

static const uint8_t k_readBit[RHI_LEDGER_AT_COUNT] = {RD_COLOR, RD_DEPTH, RD_STENCIL};

/* the first draw of pass q reading (tex, at): its why (kind NONE: none) */
static RhiLedgerWhy readerIn(const PassRec *q, uint32_t qi, uint32_t tex, int at)
{
    RhiLedgerWhy w = {RHI_LEDGER_WHY_NONE, 0, false, qi, 0, UINT32_MAX, 0};
    uint32_t draw = 0;
    const uint32_t end = q->end == UINT32_MAX ? s_nev : q->end;
    for (uint32_t i = q->ev + 1u; i < end; i++) {
        const Ev *e = &s_ev[i];
        if (e->kind != EV_DRAW) {
            continue;
        }
        if (e->reads & k_readBit[at]) {
            w.kind = RHI_LEDGER_WHY_DRAW;
            w.reads = (uint8_t)(at + 1);
        } else if (samples(e, tex, at)) {
            w.kind = RHI_LEDGER_WHY_SAMPLED;
        }
        if (w.kind != RHI_LEDGER_WHY_NONE) {
            w.draw = draw;
            w.pipe = e->pipe;
            return w;
        }
        draw++;
    }
    return w;
}

/* the first reader of (tex, at) from event i on */
static RhiLedgerWhy walk(uint32_t i, uint32_t tex, int at)
{
    RhiLedgerWhy w = {RHI_LEDGER_WHY_NONE, 0, false, 0, 0, UINT32_MAX, 0};
    for (; i < s_nev; i++) {
        const Ev *e = &s_ev[i];
        if (e->kind == EV_PASS) {
            const PassRec *q = &s_pass[e->pass];
            uint8_t op;
            bool stored;
            if (!attached(q, tex, at, &op, &stored)) {
                continue;
            }
            const uint32_t end = q->end == UINT32_MAX ? s_nev : q->end;
            if (op == RHI_LOAD_COUNT) {
                i = end; /* untouched: the bytes pass */
                continue;
            }
            if (op != RHI_LOAD_LOAD) {
                if (wholeArea(q)) {
                    return w; /* cleared or discarded: killed */
                }
                i = end; /* outside its area the bytes pass */
                continue;
            }
            const RhiLedgerWhy r = readerIn(q, e->pass, tex, at);
            if (r.kind != RHI_LEDGER_WHY_NONE) {
                const uint32_t c = w.carrier;
                w = r;
                w.carrier = c;
                return w;
            }
            if (!stored && wholeArea(q)) {
                return w; /* loaded, unread, not stored: gone */
            }
            if (w.carrier == UINT32_MAX) {
                w.carrier = e->pass;
            }
            i = end;
            continue;
        }
        if (e->kind == EV_DRAW && samples(e, tex, at)) {
            w.kind = RHI_LEDGER_WHY_SAMPLED;
            w.pass = e->pass;
            w.pipe = e->pipe;
            uint32_t draw = 0;
            for (uint32_t k = e->pass != UINT32_MAX ? s_pass[e->pass].ev + 1u : i; k < i; k++) {
                draw += s_ev[k].kind == EV_DRAW;
            }
            w.draw = draw;
            return w;
        }
        if (e->kind == EV_COPY) {
            if (e->src == tex && aspectMatch(e->aspect, at)) {
                w.kind = RHI_LEDGER_WHY_COPIED;
                w.pass = e->pass;
                return w;
            }
            if (e->dst == tex && e->full) {
                return w;
            }
        }
    }
    w.kind = texOf(tex) ? RHI_LEDGER_WHY_END : RHI_LEDGER_WHY_PRESENTED;
    return w;
}

static uint64_t attBytes(const PassRec *p, uint32_t tex, int at)
{
    const TexSlot *t = texOf(tex);
    uint64_t w = p->d.width, h = p->d.height;
    if (p->d.area.w && p->d.area.h) {
        const int64_t x = p->d.area.x > 0 ? p->d.area.x : 0, y = p->d.area.y > 0 ? p->d.area.y : 0;
        const int64_t x1 = (int64_t)p->d.area.x + p->d.area.w,
                      y1 = (int64_t)p->d.area.y + p->d.area.h;
        w = (uint64_t)((x1 < (int64_t)p->d.width ? x1 : (int64_t)p->d.width) - x);
        h = (uint64_t)((y1 < (int64_t)p->d.height ? y1 : (int64_t)p->d.height) - y);
    }
    const RhiViewAspect aspect = at == RHI_LEDGER_AT_COLOR   ? RHI_ASPECT_COLOR
                                 : at == RHI_LEDGER_AT_DEPTH ? RHI_ASPECT_DEPTH
                                                             : RHI_ASPECT_STENCIL;
    const uint64_t texel = t ? rhi_traffic_texel_bytes((RhiFormat)t->format, aspect) : 4u;
    return w * h * texel * (t ? t->samples : 1u);
}

uint32_t rhi_ledger_analyse(RhiLedgerPassInfo *out, uint32_t max)
{
    for (uint32_t pi = 0; pi < s_npass && pi < max; pi++) {
        const PassRec *p = &s_pass[pi];
        RhiLedgerPassInfo *o = &out[pi];
        memset(o, 0, sizeof(*o));
        snprintf(o->label, sizeof(o->label), "%s", p->label);
        o->w = p->d.width;
        o->h = p->d.height;
        o->area = p->d.area;
        o->draws = p->draws;
        o->picture = p->picture;
        const TexSlot *ct = texOf(p->d.colorCount ? p->d.color[0].texture.id : 0u);
        const TexSlot *dt = texOf(p->d.depth.texture.id);
        snprintf(o->texName, sizeof(o->texName), "%s",
                 ct ? ct->name : (p->d.colorCount ? "window" : (dt ? dt->name : "-")));
        const uint32_t end = p->end == UINT32_MAX ? s_nev : p->end;
        for (uint32_t i = p->ev + 1u; i < end; i++) {
            if (s_ev[i].kind == EV_DRAW) {
                o->firstOpaque = s_ev[i].opaque != 0;
                break;
            }
        }
        for (int at = 0; at < RHI_LEDGER_AT_COUNT; at++) {
            const uint32_t tex = at == RHI_LEDGER_AT_COLOR
                                     ? (p->d.colorCount ? p->d.color[0].texture.id : 0u)
                                     : p->d.depth.texture.id;
            RhiLedgerAttach *a = &o->at[at];
            if (!tex || (at == RHI_LEDGER_AT_STENCIL && dt && dt->format != RHI_FMT_D32F_S8)) {
                continue;
            }
            uint8_t op = 0;
            bool stored = false;
            (void)attached(p, tex, at, &op, &stored);
            a->tex = tex;
            a->loadOp = op;
            a->store = stored;
            const uint64_t bytes = attBytes(p, tex, at);
            a->loadBytes = op == RHI_LOAD_LOAD ? bytes : 0u;
            a->storeBytes = stored ? bytes : 0u;
            const RhiLedgerWhy na = {RHI_LEDGER_WHY_NA, 0, false, 0, 0, UINT32_MAX, 0};
            a->st = stored ? walk(end + 1u, tex, at) : na;
            a->load = na;
            if (op == RHI_LOAD_LOAD) {
                a->load = readerIn(p, pi, tex, at);
                if (a->load.kind == RHI_LEDGER_WHY_NONE && stored &&
                    a->st.kind != RHI_LEDGER_WHY_NONE) {
                    a->load = a->st;
                    a->load.kept = true;
                }
            }
        }
    }
    return s_npass;
}

const char *rhi_ledger_pipe_name(uint32_t pipe)
{
    const PipeSlot *s = pipeOf(pipe);
    return s && s->name[0] ? s->name : "?";
}

int rhi_ledger_why_text(const RhiLedgerWhy *w, const RhiLedgerPassInfo *passes, uint32_t n,
                        char *buf, size_t len)
{
    static const char *const k_reads[4] = {"reads it", "blends over it", "depth-tests against it",
                                           "stencil-tests it"};
    char carrier[96] = "";
    if (w->carrier != UINT32_MAX && w->carrier < n) {
        snprintf(carrier, sizeof(carrier), "carried by pass %u (%s), then ", w->carrier,
                 passes[w->carrier].label);
    }
    const char *kept = w->kept ? "kept for " : "";
    const char *label = w->pass < n ? passes[w->pass].label : "outside a pass";
    switch (w->kind) {
    case RHI_LEDGER_WHY_NONE:
        return snprintf(buf, len, "%snone", carrier);
    case RHI_LEDGER_WHY_DRAW:
        return snprintf(buf, len, "%s%spass %u (%s) draw %u %s [%s]", kept, carrier, w->pass, label,
                        w->draw, k_reads[w->reads < 4 ? w->reads : 0],
                        rhi_ledger_pipe_name(w->pipe));
    case RHI_LEDGER_WHY_SAMPLED:
        return snprintf(buf, len, "%s%spass %u (%s) draw %u samples it [%s]", kept, carrier,
                        w->pass, label, w->draw, rhi_ledger_pipe_name(w->pipe));
    case RHI_LEDGER_WHY_COPIED:
        return snprintf(buf, len, "%s%scopied or read back (the copy after pass %u)", kept, carrier,
                        w->pass);
    case RHI_LEDGER_WHY_PRESENTED:
        return snprintf(buf, len, "%s%spresented", kept, carrier);
    case RHI_LEDGER_WHY_END:
        return snprintf(buf, len, "%s%sno reader before the log ends", kept, carrier);
    default:
        return snprintf(buf, len, "-");
    }
}

static const char *opName(uint8_t op)
{
    switch (op) {
    case RHI_LOAD_LOAD:
        return "LOAD";
    case RHI_LOAD_CLEAR:
        return "CLEAR";
    case RHI_LOAD_DONT_CARE:
        return "DONT_CARE";
    default:
        return "NONE";
    }
}

void rhi_ledger_print(FILE *f, const char *prefix, uint32_t picture)
{
    RhiLedgerPassInfo *info = calloc(s_npass ? s_npass : 1u, sizeof(*info));
    if (!info) {
        return;
    }
    const uint32_t n = rhi_ledger_analyse(info, s_npass);
    static const char *const k_at[3] = {"c", "d", "s"};
    double load = 0, store = 0, deadLoad = 0, deadStore = 0;
    uint32_t passes = 0;
    char why[320];
    for (uint32_t pi = 0; pi < n; pi++) {
        const RhiLedgerPassInfo *o = &info[pi];
        if (o->picture != picture) {
            continue;
        }
        passes++;
        char area[48] = "";
        if (o->area.w) {
            snprintf(area, sizeof(area), " area %ux%u at %d,%d", o->area.w, o->area.h, o->area.x,
                     o->area.y);
        }
        fprintf(f, "%spass %u: %s on %s %ux%u%s, %u draws%s\n", prefix, pi, o->label, o->texName,
                o->w, o->h, area, o->draws, o->firstOpaque ? ", first draw opaque full-mask" : "");
        for (int at = 0; at < RHI_LEDGER_AT_COUNT; at++) {
            const RhiLedgerAttach *a = &o->at[at];
            if (!a->tex) {
                continue;
            }
            const double lm = (double)a->loadBytes / MIB, sm = (double)a->storeBytes / MIB;
            load += lm;
            store += sm;
            rhi_ledger_why_text(&a->load, info, n, why, sizeof(why));
            fprintf(f, "%s  %s load %s %.1f MB: %s\n", prefix, k_at[at], opName(a->loadOp), lm,
                    a->loadOp == RHI_LOAD_LOAD ? why : "-");
            if (a->loadOp == RHI_LOAD_LOAD && a->load.kind == RHI_LEDGER_WHY_NONE) {
                deadLoad += lm;
            }
            rhi_ledger_why_text(&a->st, info, n, why, sizeof(why));
            if (a->store && a->st.kind == RHI_LEDGER_WHY_NONE &&
                strncmp(o->label, "present ", 8) == 0) {
                snprintf(why, sizeof(why), "presented (the present's target)");
            } else if (a->store && a->st.kind == RHI_LEDGER_WHY_NONE) {
                deadStore += sm;
            }
            fprintf(f, "%s  %s store %s %.1f MB: %s\n", prefix, k_at[at],
                    a->store ? "STORE" : "none", sm, a->store ? why : "-");
        }
        /* the copies between this pass and the next */
        const uint32_t e1 = pi + 1u < s_npass ? s_pass[pi + 1u].ev : s_nev;
        for (uint32_t i = s_pass[pi].end == UINT32_MAX ? e1 : s_pass[pi].end; i < e1; i++) {
            if (s_ev[i].kind != EV_COPY) {
                continue;
            }
            const TexSlot *src = texOf(s_ev[i].src), *dst = texOf(s_ev[i].dst);
            why[0] = '\0';
            if (s_ev[i].dst) {
                /* the copy's bytes: their first reader as a store's */
                const RhiLedgerWhy cw = walk(
                    i + 1u, s_ev[i].dst,
                    s_ev[i].aspect == RHI_ASPECT_DEPTH ? RHI_LEDGER_AT_DEPTH : RHI_LEDGER_AT_COLOR);
                rhi_ledger_why_text(&cw, info, n, why, sizeof(why));
            }
            fprintf(f, "%s  then a copy of %ux%u at %d,%d (%.1f MB): %s (%s) into %s%s%s%s\n",
                    prefix, s_ev[i].region.w, s_ev[i].region.h, s_ev[i].region.x, s_ev[i].region.y,
                    (double)s_ev[i].region.w * s_ev[i].region.h * 4.0 / MIB, src ? src->name : "?",
                    s_ev[i].aspect == RHI_ASPECT_DEPTH ? "depth" : "colour",
                    s_ev[i].dst ? (dst ? dst->name : "?") : "a buffer (read back)",
                    s_ev[i].full ? " (whole)" : "", why[0] ? ", read by: " : "", why);
        }
    }
    fprintf(
        f,
        "%stotal (MB of 2^20 bytes): %u passes, %.1f MB loaded, %.1f MB stored, %.1f MB a picture; with no reader: "
        "%.1f MB loaded, %.1f MB stored\n",
        prefix, passes, load, store, load + store, deadLoad, deadStore);
    free(info);
}

/* ------------------------------------------------------------ the layers
   (rhi_ledger.h: the replay tool's --layers) */
int rhi_ledger_layers_query(uint32_t slot)
{
    if (!g_rhiLedgerOn || !g_rhiLedgerLayers || s_picture != 1u || s_open == UINT32_MAX || !s_nev ||
        s_ev[s_nev - 1u].kind != EV_DRAW || slot >= RHI_FRAMES_IN_FLIGHT || !s_haveCur ||
        s_cur.noRaster || s_nq[slot] >= RHI_MAX_OCCLUSION) {
        return -1;
    }
    Ev *e = &s_ev[s_nev - 1u];
    e->query = (int32_t)s_nq[slot]++;
    e->qslot = (uint8_t)slot;
    return e->query;
}

uint32_t rhi_ledger_draws(uint32_t picture, RhiLedgerDrawInfo *out, uint32_t max)
{
    uint32_t n = 0;
    uint32_t inPass = 0, pass = UINT32_MAX;
    for (uint32_t i = 0; i < s_nev; i++) {
        const Ev *e = &s_ev[i];
        if (e->kind == EV_PASS) {
            pass = e->pass;
            inPass = 0;
            continue;
        }
        if (e->kind != EV_DRAW || e->pass >= s_npass || s_pass[e->pass].picture != picture) {
            continue;
        }
        if (out && n < max) {
            RhiLedgerDrawInfo *d = &out[n];
            memset(d, 0, sizeof(*d));
            d->pass = e->pass;
            d->draw = e->pass == pass ? inPass : 0u;
            d->vertices = e->vertices;
            d->indexed = e->indexed;
            d->blend = e->blend;
            d->reads = e->reads;
            d->depthTest = e->depthTest;
            d->depthWrite = e->depthWrite;
            d->stencilTest = e->stencilTest;
            d->writeMask = e->writeMask;
            d->srcColor = e->srcColor;
            d->dstColor = e->dstColor;
            d->srcAlpha = e->srcAlpha;
            d->dstAlpha = e->dstAlpha;
            d->box = e->box;
            d->query = e->query;
            d->slot = e->qslot;
            d->tag = e->tag;
            const PipeSlot *ps = pipeOf(e->pipe);
            snprintf(d->fs, sizeof(d->fs), "%s", ps ? ps->fs : "?");
        }
        n++;
        inPass++;
    }
    return n;
}

void rhi_ledger_set_tagger(int (*fn)(void))
{
    s_tagger = fn;
}

const char *rhi_ledger_pass_label(uint32_t pass)
{
    return pass < s_npass ? s_pass[pass].label : "";
}
