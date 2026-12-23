/* gl_cmd.c: command lists, render passes, draws, barriers and copies of the
 * OpenGL backend (gl_internal.h).
 *
 * A command list executes while it is recorded: each rhi_cmd_* call makes
 * its OpenGL calls at once (rhi.h: lists are recorded and submitted in
 * order), and rhi_submit places the frame slot's fence.  What a list sets
 * (pipeline, bind groups, vertex and index buffers, stencil reference,
 * dynamic state) is kept in its GlCmdList and given to OpenGL at the next
 * draw; the fixed-function state OpenGL holds is shadowed here
 * (GlRaster), so a draw changes only what differs.  A command on another
 * list than the last one sets that list's bindings, viewport, scissor and
 * framebuffer again.
 *
 * Render passes bind a framebuffer object from a cache keyed by the
 * attachments' texture names (gl_fbo_get; a texture's deferred delete drops
 * the framebuffers holding it, gl_fbo_forget_texture), clear with
 * glClearBuffer* with the scissor test off (a clear covers the attachment,
 * as D3D12's clear) and the write masks open, and invalidate the
 * attachments loaded DONT_CARE.  Barriers: OpenGL orders rendering, copies
 * and texture reads itself; only a texture leaving or entering
 * RHI_STATE_STORAGE (image loads and stores) takes a glMemoryBarrier. */
#include "gl_internal.h"
#include "../rhi_patience.h"
#include "gl_price.h" /* a release candidate's depth-stencil store price */
#include "../rhi_bind_cache.h"
#include "gl_es_pixels.h"
#include <stdlib.h>
#include <string.h>

/* The switches this file reads on its paths a pass, an upload or a picture
 * (the tests' fakes and a release candidate's A/B), read once at device
 * creation (gl_cmd_init: gl_env_read, at the file's end) instead of at each
 * use.  The draw clock's, the store draw drop's, the version check's and
 * the record stores' barrier's are read once already, where they are used. */
typedef struct GlCmdEnv {
    int invalidate;       /* ICO_GL_FAKE_INVALIDATE: 0 unset, 1 clear, 2 clear-loads */
    uint64_t callsNs;     /* ICO_GL_FAKE_CALLS_MS in ns (the GL calls' line's period), 10 s */
    uint64_t uploadTrial; /* ICO_GL_FAKE_UPLOAD_TRIAL: the uploads' trial's first present, 120 */
    bool texBusy;         /* ICO_GL_FAKE_TEX_BUSY=1: every texture of the frames in flight busy */
    bool renameOff;       /* ICO_RHI_GL_TEX_RENAME=0: busy uploads kept in place */
    bool busyWait;        /* ICO_GL_FAKE_BUSY_WAIT_MS set: an in-place busy upload waits */
    uint32_t busyWaitMs;  /* its ms */
    bool drawClockEvery;  /* ICO_GL_FAKE_DRAW_CLOCK=1: the draw clock at every slot's turn */
    bool uploadTrialSet;  /* ICO_GL_FAKE_UPLOAD_TRIAL set: 8 uploads in the trial, not 64 */
} GlCmdEnv;

static const GlCmdEnv *gl_env(void);
static void gl_env_read(void);

#define GL_UNKNOWN_NAME 0xFFFFFFFFu
#define GL_FBO_MAX 256u
/* the binding points whose binds gl_bind_groups shadows (uniform blocks,
 * storage buffers, texture and image units below it; the translated
 * shaders use up to 21) */
#define GL_SHADOW_POINTS 64u

/* the fixed-function state OpenGL holds, per draw buffer and face */
typedef struct GlRaster {
    bool blend[RHI_MAX_COLOR_TARGETS];
    GLenum src[RHI_MAX_COLOR_TARGETS], dst[RHI_MAX_COLOR_TARGETS], eq[RHI_MAX_COLOR_TARGETS];
    GLenum srcA[RHI_MAX_COLOR_TARGETS], dstA[RHI_MAX_COLOR_TARGETS], eqA[RHI_MAX_COLOR_TARGETS];
    uint8_t mask[RHI_MAX_COLOR_TARGETS];
    bool depthTest, depthWrite;
    GLenum depthFunc;
    bool stencilTest;
    GLenum sFunc[2], sFail[2], sZFail[2], sPass[2]; /* [0] front, [1] back */
    GLint sRef[2];
    GLuint sRead[2], sWrite[2];
} GlRaster;

/* a buffer range bound at an indexed binding point */
typedef struct GlRangeBind {
    GLuint name;
    uint64_t offset, size;
} GlRangeBind;

/* a cached framebuffer: its attachments' names (an attachment-less one
 * keyed by its default size) */
typedef struct GlFbo {
    GLuint fbo;
    GLuint color[RHI_MAX_COLOR_TARGETS];
    GLuint depth;
    uint32_t colorCount;
    uint32_t w, h;
    uint64_t used;
} GlFbo;

/* the 10 s line's render pass counts (OpenGL ES; at the file's end) */
static void gl_passes_count(const RhiRenderPassDesc *pass, GlTexture *const *colour,
                            const GlTexture *dt, bool readOnlyDepth, uint32_t invalidated,
                            GLuint fbo);
static void gl_passes_gone(uint32_t invalidated);
static void gl_passes_line(double pics);
static void gl_calls_upload_name(RhiTexture dst, uint64_t t0);
static void gl_calls_names_line(double pics);
static bool gl_es_upload_client(const GlBuffer *sb, uint64_t srcOffset, uint32_t rowPitch,
                                const GlTexture *t, const GlFormat *fm, uint32_t mip,
                                RhiRect region);
static void gl_es_upload_waited(uint64_t ns, const GlFormat *fm);
static bool gl_load_poison(const RhiRenderPassDesc *pass, GlTexture *const *colour,
                           const GlTexture *dt, bool readOnlyDepth);

static struct {
    bool rasterValid; /* raster is what OpenGL holds */
    GlRaster raster;
    GLuint ppo, vao;   /* bound now; GL_UNKNOWN_NAME when not known */
    bool discard;      /* GL_RASTERIZER_DISCARD enabled (GlPipeline.noRaster) */
    GlCmdList *active; /* the list the last command was on */
    /* what gl_bind_groups last gave each binding point, so a bind of the
     * same is skipped (gl_forget_units: every name GL_UNKNOWN_NAME) */
    GlRangeBind uniform[GL_SHADOW_POINTS], storage[GL_SHADOW_POINTS];
    GLuint texName[GL_SHADOW_POINTS], sampler[GL_SHADOW_POINTS], image[GL_SHADOW_POINTS];
    GLenum texTarget[GL_SHADOW_POINTS];

    /* PC port: the group each slot last had walked in full and the offsets
     * it had, with the points (per GL_BIND_* kind) its entries hold; a slot
     * set to the same group and offsets again binds nothing
     * (gl_bind_groups; id 0: none) */
    struct {
        uint32_t id;
        uint32_t off[RHI_MAX_DYNAMIC_OFFSETS];
        uint64_t points[4];
    } grp[RHI_MAX_BIND_SLOTS];

    GlFbo fbos[GL_FBO_MAX];
    uint32_t fboCount;
    uint64_t fboClock;
    uint32_t fboEvicted, fboIncomplete;
    /* log rates */
    uint32_t badDraws, badPasses, badCopies, passArea, readOnlyClears, unboundVb;
    /* the pipeline of the draw before (gl_flush's pipeline changes, gl_binds_note) */
    uint32_t lastPipe;
} s;

/* OpenGL ES's own copies (the file's end) */
static void gl_es_upload_bgra(const char *what, const GlBuffer *sb, uint64_t srcOffset,
                              uint32_t rowPitch, const GlTexture *t, uint32_t mip, RhiRect region);
static bool gl_es_copy_to_buffer(const char *what, GlTexture *t, RhiRect region, const GlBuffer *db,
                                 uint64_t dstOffset, uint32_t rowPitch);

/* a pass's DONT_CARE stores: their bits at its start, invalidated at its
   end (the file's end) */
static uint32_t gl_pass_store_bits(const RhiRenderPassDesc *pass, bool depthWritable,
                                   bool hasStencil);
static void gl_pass_store_end(GlCmdList *c);
/* ICO_RHI_GL_L3_DEPTH=invalidate (gl_price.h), at the file's end: a draw's
   depth and stencil writes noted; at the pass's end the aspects loaded and
   not written added to the store's invalidation */
static void gl_price_ds_note(GlCmdList *c, const GlRaster *w);
static void gl_price_ds_end(GlCmdList *c);

/* OpenGL ES: a pipeline's first draw's state read back (the file's end) */
static void gl_es_state_audit(const GlCmdList *c, GlPipeline *p);
static bool gl_es_audit_due(GlPipeline *p);

/* a store draw's check: the GL error before and after it, the program
   pipeline's validation, the storage points and the framebuffer (the
   file's end); returns the error before, given to _after */
static GLenum gl_store_draw_before(const GlPipeline *p);
static bool gl_store_draw_fake(const GlPipeline *p);
/* a pipeline's first draw validated (rc builds, and under the tests'
   ICO_GL_FAKE_VERSION_STRICT, which also refuses every draw of a pipeline
   whose stages' versions differ); true: the draw refused (the file's end) */
static bool gl_pipe_first_check(GlPipeline *p);

/* OpenGL ES's uploads into a texture an unfinished picture reads */
typedef struct GlTexRename {
    GLuint old;       /* the name it had, 0 when not renamed */
    int busy;         /* 1 an unfinished picture reads it or a GPU copy writes it */
    int why;          /* GL_TR_* when busy and kept */
    uint64_t lastUse; /* busy: the frame index + 1 of its last use */
} GlTexRename;

static GLuint gl_tex_bound_name(const GlBindEntry *e);
static GlTexRename gl_tex_rename(RhiBuffer src, uint64_t srcOffset, uint32_t rowPitch,
                                 RhiTexture dst, uint32_t mip, RhiRect region);
static void gl_tex_rename_finish(RhiTexture dst, uint32_t mip, RhiRect region, GlTexRename rn,
                                 uint64_t t0);
static void gl_tex_rename_line(double pics, const char *span);
static void gl_tex_due_all(void);
static void gl_dc_pass_begun(GLsizei w, GLsizei h, const RhiRenderPassDesc *pass, bool stencil,
                             bool readOnlyDepth);
static void gl_dc_pass_end(void);
static GLbitfield gl_store_end_bits(void);
static bool gl_ds_mode(const GlBindEntry *e, uint32_t pt);
static void gl_dc_shutdown(void);
static void gl_dc_draw(const GlCmdList *c, const GlPipeline *p, uint32_t count, uint32_t inst);
static void gl_store_draw_after(const GlPipeline *p, GLenum before, GLint first, GLsizei count,
                                GLsizei instances);
static void gl_binds_note(int kind);
static void gl_binds_line(double pics);

/* the tests' ICO_GL_FAKE_FIRST_PASS_DUAL=<k>[f] (OpenGL ES): the Adreno
 * 640's fault as the flat self-test's probe found it (rd_flat_hw.c fhProbe):
 * the first render pass of a command list, where that pass has no depth
 * attachment, blends with the second source read as the first output,
 * whatever the fragment module and whether or not the list before it was
 * waited for; every later pass of the list, and that pass with a depth
 * attached, blends right.  k (1 to 5): the second-source guard's remedies
 * below level k do not make it right (1: each does; 5: none).  f: under no
 * guard and under the first-pass remedies (levels 1 and 2) every pass
 * without a depth on a target 1100 to 1600 texels wide is wrong too (the
 * phone's fold check at its two smaller cases).  Here: in such a pass the
 * SRC1 factors are set as their SRC twins (the shadow keeps what was
 * asked). */
static bool s_fakeLost;

/* 0 off, else k; *small: the f form */
static int gl_fake_first_pass_on(bool *small)
{
    static int on = -1;
    static bool f;
    if (on < 0) {
        const char *e = getenv("ICO_GL_FAKE_FIRST_PASS_DUAL");
        on = e && e[0] >= '1' && e[0] <= '5' && gl_profile_es() ? e[0] - '0' : 0;
        f = on && e[1] == 'f';
        if (on) {
            GL_LOG("ICO_GL_FAKE_FIRST_PASS_DUAL=%d%s: a list's first pass, without a depth, "
                   "blends with the second source read as the first output; the guard's "
                   "remedies from level %d make it right%s (the tests' fake)",
                   on, f ? "f" : "", on,
                   f ? "; a pass without a depth on a target 1100 to 1600 texels wide is wrong "
                       "wherever it is in its list, under the first-pass remedies too"
                     : "");
        }
    }
    if (small) {
        *small = f;
    }
    return on;
}

static void gl_fake_lost(bool lost)
{
    if (lost != s_fakeLost) {
        s_fakeLost = lost;
        s.rasterValid = false; /* the factors set again */
    }
}

static GLenum gl_fake_first_factor(GLenum f)
{
    if (!s_fakeLost) {
        return f;
    }
    return f == GL_SRC1_COLOR             ? GL_SRC_COLOR
           : f == GL_ONE_MINUS_SRC1_COLOR ? GL_ONE_MINUS_SRC_COLOR
           : f == GL_SRC1_ALPHA           ? GL_SRC_ALPHA
           : f == GL_ONE_MINUS_SRC1_ALPHA ? GL_ONE_MINUS_SRC_ALPHA
                                          : f;
}

/* ------------------------------------------------------------ the shadow */
static void gl_apply_raster(const GlRaster *w)
{
    GlRaster *h = &s.raster;
    /* the bind cache off (rhi_bind_cache.h): every state at every draw */
    const bool all = !s.rasterValid || !rhi_bind_cache_enabled();
    for (uint32_t i = 0; i < RHI_MAX_COLOR_TARGETS; i++) {
        if (all || w->blend[i] != h->blend[i]) {
            if (w->blend[i]) {
                glf.Enablei(GL_BLEND, i);
            } else {
                glf.Disablei(GL_BLEND, i);
            }
        }
        if (all || w->src[i] != h->src[i] || w->dst[i] != h->dst[i] || w->srcA[i] != h->srcA[i] ||
            w->dstA[i] != h->dstA[i]) {
            glf.BlendFuncSeparatei(
                i, gl_fake_first_factor(w->src[i]), gl_fake_first_factor(w->dst[i]),
                gl_fake_first_factor(w->srcA[i]), gl_fake_first_factor(w->dstA[i]));
        }
        if (all || w->eq[i] != h->eq[i] || w->eqA[i] != h->eqA[i]) {
            glf.BlendEquationSeparatei(i, w->eq[i], w->eqA[i]);
        }
        if (all || w->mask[i] != h->mask[i]) {
            const uint8_t m = w->mask[i];
            glf.ColorMaski(i, (m & 1u) ? GL_TRUE : GL_FALSE, (m & 2u) ? GL_TRUE : GL_FALSE,
                           (m & 4u) ? GL_TRUE : GL_FALSE, (m & 8u) ? GL_TRUE : GL_FALSE);
        }
    }
    if (all || w->depthTest != h->depthTest) {
        if (w->depthTest) {
            glf.Enable(GL_DEPTH_TEST);
        } else {
            glf.Disable(GL_DEPTH_TEST);
        }
    }
    if (all || w->depthWrite != h->depthWrite) {
        glf.DepthMask(w->depthWrite ? GL_TRUE : GL_FALSE);
    }
    if (all || w->depthFunc != h->depthFunc) {
        glf.DepthFunc(w->depthFunc);
    }
    if (all || w->stencilTest != h->stencilTest) {
        if (w->stencilTest) {
            glf.Enable(GL_STENCIL_TEST);
        } else {
            glf.Disable(GL_STENCIL_TEST);
        }
    }
    static const GLenum faces[2] = {GL_FRONT, GL_BACK};
    for (int f = 0; f < 2; f++) {
        if (all || w->sFunc[f] != h->sFunc[f] || w->sRef[f] != h->sRef[f] ||
            w->sRead[f] != h->sRead[f]) {
            glf.StencilFuncSeparate(faces[f], w->sFunc[f], w->sRef[f], w->sRead[f]);
        }
        if (all || w->sFail[f] != h->sFail[f] || w->sZFail[f] != h->sZFail[f] ||
            w->sPass[f] != h->sPass[f]) {
            glf.StencilOpSeparate(faces[f], w->sFail[f], w->sZFail[f], w->sPass[f]);
        }
        if (all || w->sWrite[f] != h->sWrite[f]) {
            glf.StencilMaskSeparate(faces[f], w->sWrite[f]);
        }
    }
    *h = *w;
    s.rasterValid = true;
}

/* Mesa's virtual graphics device (virgl, g_gl.warm) with a dual-source blend
 * function: the other side sets the blend functions only with blending on and
 * just disables it otherwise (virglrenderer's vrend_hw_emit_blend), so the
 * function of the last blended draw stays there.  A draw with more colour
 * targets than the driver blends from two sources (one) and such a function
 * set is GL_INVALID_OPERATION, blending on or not (GL_ARB_blend_func_extended;
 * Mesa's draw_validate.c): the other side refuses the draw, and this side is
 * told nothing.  The VU pre-pass's draws into its three integer targets
 * drew nothing that way behind the first glyph, and its self-test turned it
 * off on every such device (issue 243).  So a draw that blends by the
 * second source is noted, and before a pass of several targets a point is
 * drawn into a target of the backend's own with a plain function
 * (gl_warm_plain_draw).  The tests' ICO_GL_FAKE_DUAL_KEPT=1: this side
 * refuses such a draw as the other would. */
static struct {
    bool dualLeft, said, fakeRead, fake;
} s_hb;

static bool gl_host_blend(const GlRaster *w, uint32_t colourCount)
{
    if (!s_hb.fakeRead) {
        const char *v = getenv("ICO_GL_FAKE_DUAL_KEPT");
        s_hb.fake = v && v[0] == '1';
        s_hb.fakeRead = true;
    }
    for (uint32_t i = 0; i < RHI_MAX_COLOR_TARGETS && i < colourCount; i++) {
        const GLenum f[4] = {w->src[i], w->dst[i], w->srcA[i], w->dstA[i]};
        for (int k = 0; w->blend[i] && k < 4; k++) {
            s_hb.dualLeft |= f[k] == GL_SRC1_COLOR || f[k] == GL_ONE_MINUS_SRC1_COLOR ||
                             f[k] == GL_SRC1_ALPHA || f[k] == GL_ONE_MINUS_SRC1_ALPHA;
        }
    }
    return !(s_hb.fake && s_hb.dualLeft && colourCount > 1u);
}

static void gl_host_blend_reset(void)
{
    if (!s_hb.dualLeft || !gl_warm_plain_draw()) {
        return;
    }
    s_hb.dualLeft = false;
    if (!s_hb.said) {
        s_hb.said = true;
        GL_LOG("a virtual graphics device keeps the blend function of the last blended draw, and "
               "refuses a draw into several targets under a dual-source one: a point is drawn "
               "with a plain function before such a pass (the first here)");
    }
}

/* OpenGL's defaults: no blending, every channel, no depth or stencil test */
static void gl_default_raster(GlRaster *w)
{
    memset(w, 0, sizeof(*w));
    for (uint32_t i = 0; i < RHI_MAX_COLOR_TARGETS; i++) {
        w->src[i] = w->srcA[i] = GL_ONE;
        w->dst[i] = w->dstA[i] = GL_ZERO;
        w->eq[i] = w->eqA[i] = GL_FUNC_ADD;
        w->mask[i] = 0xFu;
    }
    w->depthWrite = true;
    w->depthFunc = GL_LESS;
    for (int f = 0; f < 2; f++) {
        w->sFunc[f] = GL_ALWAYS;
        w->sFail[f] = w->sZFail[f] = w->sPass[f] = GL_KEEP;
        w->sRead[f] = w->sWrite[f] = 0xFFu;
    }
}

/* the write masks a clear honours, opened (colour draw buffers in
 * colourBits, the depth, the stencil) */
static void gl_open_masks(uint32_t colourBits, bool depth, bool stencil);
/* the read order (at the file's end) */
static void gl_read_order_pass(GlTexture *const *colour, uint32_t colourCount, GlTexture *depth);
static void gl_read_order(const GlTexture *src, const char *what);

void gl_cmd_open_colour_mask(void)
{
    gl_open_masks(1u, false, false);
}

static void gl_open_masks(uint32_t colourBits, bool depth, bool stencil)
{
    GlRaster w;
    if (s.rasterValid) {
        w = s.raster;
    } else {
        gl_default_raster(&w);
    }
    for (uint32_t i = 0; i < RHI_MAX_COLOR_TARGETS; i++) {
        if (colourBits & (1u << i)) {
            w.mask[i] = 0xFu;
        }
    }
    if (depth) {
        w.depthWrite = true;
    }
    if (stencil) {
        w.sWrite[0] = w.sWrite[1] = 0xFFu;
    }
    gl_apply_raster(&w);
}

/* --------------------------------------------------------- dynamic state */
static GlBlendDyn gl_blend_dyn(const RhiBlendState *b, RhiFormat target)
{
    GlBlendDyn d;
    memset(&d, 0, sizeof(d));
    /* OpenGL does not blend integer targets; off, as the other backends */
    d.enable = b->enable && !gl_format(target)->integer;
    d.src = gl_blend_factor(b->srcColor);
    d.dst = gl_blend_factor(b->dstColor);
    d.eq = gl_blend_op(b->colorOp);
    d.srcA = gl_blend_factor(b->srcAlpha);
    d.dstA = gl_blend_factor(b->dstAlpha);
    d.eqA = gl_blend_op(b->alphaOp);
    d.mask = (uint8_t)(b->writeMask & 0xFu);
    return d;
}

static GlDepthDyn gl_depth_dyn(bool test, bool write, RhiCompare cmp)
{
    GlDepthDyn d;
    memset(&d, 0, sizeof(d));
    d.test = test;
    d.write = test && write;
    d.func = gl_compare(cmp);
    return d;
}

/* The state a draw wants: the pipeline's, its dynamic groups' wanted
 * values, the list's stencil reference, no depth or stencil writes in a
 * read-only depth pass. */
static void gl_want_raster(const GlCmdList *c, const GlPipeline *p, GlRaster *w)
{
    gl_default_raster(w);
    for (uint32_t i = 0; i < RHI_MAX_COLOR_TARGETS; i++) {
        GlBlendDyn b;
        if (i == 0 && (p->dynamic & RHI_DYN_BLEND)) {
            b = c->blendWant;
        } else if (i < p->colorCount) {
            b = gl_blend_dyn(&p->blend[i], p->colorFormats[i]);
        } else {
            continue;
        }
        w->blend[i] = b.enable;
        w->src[i] = b.src;
        w->dst[i] = b.dst;
        w->eq[i] = b.eq;
        w->srcA[i] = b.srcA;
        w->dstA[i] = b.dstA;
        w->eqA[i] = b.eqA;
        w->mask[i] = b.mask;
    }
    const RhiDepthStencilState *ds = &p->depthStencil;
    const GlFormat *df = gl_format(p->depthFormat);
    if (p->depthFormat == RHI_FMT_UNKNOWN) {
        w->depthTest = false;
        w->depthWrite = false;
        w->depthFunc = GL_ALWAYS;
    } else {
        const GlDepthDyn d = (p->dynamic & RHI_DYN_DEPTH)
                                 ? c->depthWant
                                 : gl_depth_dyn(ds->depthTest, ds->depthWrite, ds->depthCompare);
        w->depthTest = d.test;
        w->depthWrite = d.write && !c->readOnlyDepth;
        w->depthFunc = d.func;
        if (p->depthFetch && !w->depthTest) {
            /* the same draw (every fragment passes, nothing written), the
               depth read by the fetch where a driver reads it only so */
            w->depthTest = true;
            w->depthWrite = false;
            w->depthFunc = GL_ALWAYS;
        }
    }
    w->stencilTest = ds->stencilTest && df->stencil;
    const RhiStencilFace *faces[2] = {&ds->front, &ds->back};
    for (int f = 0; f < 2; f++) {
        w->sFunc[f] = gl_compare(faces[f]->compare);
        w->sRef[f] = (GLint)c->stencilRef;
        w->sRead[f] = ds->stencilReadMask;
        w->sFail[f] = gl_stencil_op(faces[f]->fail);
        w->sZFail[f] = gl_stencil_op(faces[f]->depthFail);
        w->sPass[f] = gl_stencil_op(faces[f]->pass);
        w->sWrite[f] = c->readOnlyDepth ? 0u : ds->stencilWriteMask;
    }
}

/* the blend equation as the Vulkan backend records it: the factors and
 * operations with blending on, zero factors and adds with it off
 * (vk_pipeline.c vkr_blend_state), so the counts below match its */
static GlBlendDyn gl_count_eq(const GlBlendDyn *b)
{
    GlBlendDyn e;
    memset(&e, 0, sizeof(e));
    e.src = e.dst = e.srcA = e.dstA = GL_ZERO;
    e.eq = e.eqA = GL_FUNC_ADD;
    if (b->enable) {
        e.src = b->src;
        e.dst = b->dst;
        e.eq = b->eq;
        e.srcA = b->srcA;
        e.dstA = b->dstA;
        e.eqA = b->eqA;
    }
    return e;
}

static bool gl_dual_factor(GLenum f)
{
    return f == GL_SRC1_COLOR || f == GL_ONE_MINUS_SRC1_COLOR || f == GL_SRC1_ALPHA ||
           f == GL_ONE_MINUS_SRC1_ALPHA;
}

/* RhiStats.dynamicSets: the commands the Vulkan backend records for the
 * bound pipeline's dynamic groups at this draw (vk_cmd.c vkr_flush_dynamic):
 * every command of a group after a bind of a pipeline with it static, else
 * those whose value changed, the blend equation blending on or off (as
 * Vulkan forms it, gl_count_eq); blendEqOffSets and dualLeftovers likewise.
 * OpenGL itself sends the blend function and equation whenever they change,
 * whatever the enable (gl_apply_raster). */
static void gl_count_dynamic(GlCmdList *c, const GlPipeline *p)
{
    static bool s_unsetLogged;
    const uint32_t dyn = p->dynamic;
    if (!dyn) {
        return;
    }
    /* the cache off: every command of a dynamic group at every draw */
    const bool cache = rhi_bind_cache_enabled();
    if ((dyn & ~c->dynSet) != 0u && !s_unsetLogged) {
        s_unsetLogged = true;
        GL_LOG("dynamic state: a draw with its pipeline's %s%s%s left unset since the bind (the "
               "pipeline's own values used; reported once)",
               (dyn & ~c->dynSet & RHI_DYN_DEPTH) ? "depth" : "",
               (dyn & ~c->dynSet) == (RHI_DYN_DEPTH | RHI_DYN_BLEND) ? " and " : "",
               (dyn & ~c->dynSet & RHI_DYN_BLEND) ? "blend" : "");
    }
    if (dyn & RHI_DYN_DEPTH) {
        const bool all = !cache || !(c->dynValid & RHI_DYN_DEPTH);
        const GlDepthDyn *w = &c->depthWant, *h = &c->depthHave;
        const uint64_t sent = (uint64_t)(all || w->test != h->test) +
                              (uint64_t)(all || w->write != h->write) +
                              (uint64_t)(all || w->func != h->func);
        g_gl.counts.dynamicSets += sent;
        if (c->dynFresh & RHI_DYN_DEPTH) {
            g_gl.counts.stateSetsSkipped += 3u - sent; /* the set's values in force */
        }
        c->depthHave = *w;
        c->dynValid |= RHI_DYN_DEPTH;
    }
    if (dyn & RHI_DYN_BLEND) {
        const bool all = !cache || !(c->dynValid & RHI_DYN_BLEND);
        const GlBlendDyn *w = &c->blendWant;
        GlBlendDyn *h = &c->blendHave;
        const uint64_t before = g_gl.counts.dynamicSets;
        if (all || w->enable != h->enable) {
            g_gl.counts.dynamicSets++;
            h->enable = w->enable;
        }
        /* h holds the equation as counted (gl_count_eq), not OpenGL's */
        const GlBlendDyn e = gl_count_eq(w);
        if (all || e.src != h->src || e.dst != h->dst || e.eq != h->eq || e.srcA != h->srcA ||
            e.dstA != h->dstA || e.eqA != h->eqA) {
            g_gl.counts.dynamicSets++;
            if (!w->enable) {
                g_gl.counts.blendEqOffSets++;
                if (!all && (gl_dual_factor(h->src) || gl_dual_factor(h->dst) ||
                             gl_dual_factor(h->srcA) || gl_dual_factor(h->dstA))) {
                    g_gl.counts.dualLeftovers++;
                }
            }
            h->src = e.src;
            h->dst = e.dst;
            h->eq = e.eq;
            h->srcA = e.srcA;
            h->dstA = e.dstA;
            h->eqA = e.eqA;
        }
        if (all || w->mask != h->mask) {
            g_gl.counts.dynamicSets++;
            h->mask = w->mask;
        }
        if (c->dynFresh & RHI_DYN_BLEND) {
            g_gl.counts.stateSetsSkipped += 3u - (g_gl.counts.dynamicSets - before);
        }
        c->dynValid |= RHI_DYN_BLEND;
    }
    c->dynFresh = 0;
}

/* ------------------------------------------------------- framebuffers */
static void gl_fbo_delete_at(uint32_t i)
{
    glf.DeleteFramebuffers(1, &s.fbos[i].fbo);
    s.fbos[i] = s.fbos[--s.fboCount];
}

void gl_fbo_forget_texture(GLuint name)
{
    if (!name) {
        return;
    }
    for (uint32_t i = 0; i < s.fboCount;) {
        const GlFbo *f = &s.fbos[i];
        bool holds = f->depth == name;
        for (uint32_t k = 0; k < f->colorCount; k++) {
            holds = holds || f->color[k] == name;
        }
        if (holds) {
            gl_fbo_delete_at(i); /* the last one moved here: look at i again */
        } else {
            i++;
        }
    }
}

/* The framebuffer of a pass's attachments (or of a copy's or resolve's
 * texture: the same cache, so no attach and detach per copy), bound to
 * GL_FRAMEBUFFER; 0 when OpenGL finds it incomplete (logged as `what`'s,
 * with `outcome`).  w and h key only a framebuffer without attachments;
 * for the others they are the log's.  The one just returned is the most recently used, so a
 * second call never evicts it (the resolve's pair). */
static GLuint gl_fbo_get(GlTexture *const *colour, uint32_t colourCount, const GlTexture *depth,
                         uint32_t w, uint32_t h, const char *what, const char *outcome)
{
    GlFbo key;
    memset(&key, 0, sizeof(key));
    key.colorCount = colourCount;
    for (uint32_t i = 0; i < colourCount; i++) {
        key.color[i] = colour[i]->name;
    }
    key.depth = depth ? depth->name : 0u;
    if (colourCount == 0 && !depth) {
        key.w = w;
        key.h = h;
    }
    for (uint32_t i = 0; i < s.fboCount; i++) {
        GlFbo *f = &s.fbos[i];
        if (f->colorCount == key.colorCount && f->depth == key.depth && f->w == key.w &&
            f->h == key.h && memcmp(f->color, key.color, sizeof(key.color)) == 0) {
            f->used = ++s.fboClock;
            glf.BindFramebuffer(GL_FRAMEBUFFER, f->fbo);
            return f->fbo;
        }
    }
    if (s.fboCount == GL_FBO_MAX) {
        /* the least recently used goes; made again when a pass needs it */
        uint32_t lru = 0;
        for (uint32_t i = 1; i < s.fboCount; i++) {
            if (s.fbos[i].used < s.fbos[lru].used) {
                lru = i;
            }
        }
        gl_fbo_delete_at(lru);
        if (gl_log_rate(&s.fboEvicted)) {
            GL_LOG("framebuffer cache full (%u): the least recently used one deleted (%u so far)",
                   GL_FBO_MAX, s.fboEvicted);
        }
    }
    GLuint fbo = 0;
    glf.GenFramebuffers(1, &fbo);
    glf.BindFramebuffer(GL_FRAMEBUFFER, fbo);
    GLenum bufs[RHI_MAX_COLOR_TARGETS];
    for (uint32_t i = 0; i < colourCount; i++) {
        glf.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + i, colour[i]->target,
                                 colour[i]->name, 0);
        bufs[i] = GL_COLOR_ATTACHMENT0 + i;
    }
    if (depth) {
        glf.FramebufferTexture2D(GL_FRAMEBUFFER,
                                 gl_format(depth->format)->stencil ? GL_DEPTH_STENCIL_ATTACHMENT
                                                                   : GL_DEPTH_ATTACHMENT,
                                 depth->target, depth->name, 0);
    }
    if (colourCount == 0 && !depth) {
        /* a pass without attachments (the destination read's storage
         * image): its size is the framebuffer's default
         * (ARB_framebuffer_no_attachments, core in 4.3) */
        glf.FramebufferParameteri(GL_FRAMEBUFFER, GL_FRAMEBUFFER_DEFAULT_WIDTH, (GLint)w);
        glf.FramebufferParameteri(GL_FRAMEBUFFER, GL_FRAMEBUFFER_DEFAULT_HEIGHT, (GLint)h);
    }
    if (colourCount) {
        glf.DrawBuffers((GLsizei)colourCount, bufs);
        glf.ReadBuffer(GL_COLOR_ATTACHMENT0);
    } else if (gl_profile_es()) {
        const GLenum none = GL_NONE; /* OpenGL ES has glDrawBuffers only */
        glf.DrawBuffers(1, &none);
        glf.ReadBuffer(GL_NONE);
    } else {
        glf.DrawBuffer(GL_NONE);
        glf.ReadBuffer(GL_NONE);
    }
    const GLenum status = glf.CheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        if (gl_log_rate(&s.fboIncomplete)) {
            GL_LOG("%s: framebuffer incomplete (status 0x%04x; %u colour, %s, %ux%u); %s (%u so "
                   "far)",
                   what, (unsigned)status, colourCount, depth ? "depth" : "no depth", w, h, outcome,
                   s.fboIncomplete);
        }
        glf.BindFramebuffer(GL_FRAMEBUFFER, 0);
        glf.DeleteFramebuffers(1, &fbo);
        return 0;
    }
    key.fbo = fbo;
    key.used = ++s.fboClock;
    s.fbos[s.fboCount++] = key;
    return fbo;
}

/* ------------------------------------------------------------ lifecycle */
/* Nothing bound at the binding points is taken as known: the next bind of
 * each is made.  Needed where a name the shadow holds may stop being bound
 * there: a delete (OpenGL unbinds a deleted buffer, texture or sampler from
 * every point, and may hand its name out again), and a new list (the
 * deletes of a recycle ran before it), and OpenGL ES's read copy dispatch
 * (gl_es_readcopy.c: storage binding 0, a draws' point on OpenGL ES).
 * Nothing else binds these points inside a list: the creates, copies,
 * readbacks and the present use texture unit 0 and the non-indexed buffer
 * targets (gl_internal.h, scratch), and framebuffer attachments are not
 * bindings of a unit.  Inside a list the list's own groups are marked to
 * bind again too (rhi_cmd_set_bind_group_offsets skips a group the list
 * holds already: without the mark the next draw would walk none). */
void gl_forget_units(void)
{
    memset(s.uniform, 0xFF, sizeof(s.uniform));
    memset(s.storage, 0xFF, sizeof(s.storage));
    memset(s.texName, 0xFF, sizeof(s.texName));
    memset(s.sampler, 0xFF, sizeof(s.sampler));
    memset(s.image, 0xFF, sizeof(s.image));
    memset(s.texTarget, 0xFF, sizeof(s.texTarget));
    memset(s.grp, 0, sizeof(s.grp));
    if (s.active) {
        s.active->groupDirty = 0xFFu; /* as gl_cmd_activate */
    }
}

static void gl_forget_bindings(void)
{
    s.rasterValid = false;
    s.ppo = s.vao = GL_UNKNOWN_NAME;
    s.active = NULL;
    gl_forget_units();
}

/* ------------------------------------------- the second-source guard
 * rhi.h rhi_guard_dual_no_depth.  The Adreno 640's OpenGL ES driver blends
 * a command list's first pass without a depth attachment by the first
 * output where the factors name the second (GL_SRC1_COLOR and its kin), and
 * the same draws right where the pass has a depth attached (the renderer's
 * flat self-test's probe, rd_flat_hw.c fhProbe).  The remedies, by level
 * (the renderer takes the lowest its checks find sufficient on the device):
 *   1  a scratch pass first: before a list's first pass, where that pass
 *      has no depth, a 16 x 16 framebuffer of its own is bound, cleared
 *      and invalidated, so the real pass is not the list's first;
 *   2  a list's first pass, where it has no depth, takes a scratch depth
 *      (GL_DEPTH_COMPONENT16) at its start: never cleared, invalidated at
 *      the start and the end, so a tile-based GPU neither loads nor stores
 *      it;
 *   3  every pass without a depth that blends by the second source takes
 *      that depth: at the first such draw of the first pass on a colour
 *      target (the pass's framebuffer changed there: the driver ends and
 *      begins the pass, counted as split where draws came before), at the
 *      start of that target's later passes without a depth;
 *   4  level 3 with a D32F depth cleared at its attachment.
 * No pipeline of such a pass tests or writes the depth (its key has no
 * depth format: gl_want_raster), so the picture is the same bytes on a
 * driver without the fault.  A scratch depth is kept per colour size, the
 * GL_GUARD_MAX most recently used. */
#define GL_GUARD_MAX 4u
#define GL_GUARD_NAMES 8u

static struct {
    int level;
    bool ever; /* a level was asked for since the device's start: the passes counted */

    struct {
        GlTexture t;
        uint64_t used;
    } d[GL_GUARD_MAX];

    uint32_t n;
    uint64_t clock;
    uint32_t made;
    /* the scratch pass's framebuffer and its two textures (level 1) */
    GLuint scratchFbo, scratchTex[2];
    /* the 10 s line's counts (gl_guard_line): passes given the depth at
       their start, at a draw, of those after earlier draws of the pass,
       scratch passes, and the passes by colour target name */
    uint32_t atStart, atDraw, split, scratch;

    struct {
        char name[32];
        uint32_t w, h, n;
    } names[GL_GUARD_NAMES];

    uint32_t nameCount, others;
    bool said; /* the first guarded pass's line written */
} s_guard;

static void gl_guard_drop(uint32_t i)
{
    gl_fbo_forget_texture(s_guard.d[i].t.name);
    glf.DeleteTextures(1, &s_guard.d[i].t.name);
    s_guard.d[i] = s_guard.d[--s_guard.n];
}

static void gl_guard_free(void)
{
    while (s_guard.n) {
        gl_guard_drop(s_guard.n - 1u);
    }
    if (s_guard.scratchFbo) {
        glf.DeleteFramebuffers(1, &s_guard.scratchFbo);
        glf.DeleteTextures(2, s_guard.scratchTex);
        s_guard.scratchFbo = 0;
    }
}

int rhi_guard_dual_no_depth(int level)
{
    static const char *const kWords[5] = {
        "off",
        "level 1: a scratch pass before a list's first pass where that pass has no depth",
        "level 2: a list's first pass without a depth takes a scratch depth, not loaded, "
        "cleared or stored",
        "level 3: every pass without a depth that blends by the second source takes a scratch "
        "depth, not loaded, cleared or stored",
        "level 4: every pass without a depth that blends by the second source takes a scratch "
        "D32F depth, cleared",
    };
    level = level < 0 ? 0 : level > 4 ? 4 : level;
    if (level != s_guard.level) {
        s_guard.level = level;
        s_guard.ever = s_guard.ever || level != 0;
        gl_guard_free(); /* another level's depths are another format */
        s_guard.said = false;
        GL_LOG("second-source guard: %s", kWords[level]);
    }
    return level;
}

static bool gl_raster_dual(const GlRaster *w)
{
    for (uint32_t i = 0; i < RHI_MAX_COLOR_TARGETS; i++) {
        const GLenum f[4] = {w->src[i], w->dst[i], w->srcA[i], w->dstA[i]};
        for (int k = 0; w->blend[i] && k < 4; k++) {
            if (f[k] == GL_SRC1_COLOR || f[k] == GL_ONE_MINUS_SRC1_COLOR || f[k] == GL_SRC1_ALPHA ||
                f[k] == GL_ONE_MINUS_SRC1_ALPHA) {
                return true;
            }
        }
    }
    return false;
}

static GLuint gl_guard_storage(GLenum internal, uint32_t w, uint32_t h)
{
    GLuint name = 0;
    glf.ActiveTexture(GL_TEXTURE0); /* the scratch unit (gl_internal.h) */
    glf.GenTextures(1, &name);
    glf.BindTexture(GL_TEXTURE_2D, name);
    glf.TexStorage2D(GL_TEXTURE_2D, 1, internal, (GLsizei)w, (GLsizei)h);
    glf.BindTexture(GL_TEXTURE_2D, 0);
    return name;
}

static GlTexture *gl_guard_depth(uint32_t w, uint32_t h)
{
    for (uint32_t i = 0; i < s_guard.n; i++) {
        if (s_guard.d[i].t.width == w && s_guard.d[i].t.height == h) {
            s_guard.d[i].used = ++s_guard.clock;
            return &s_guard.d[i].t;
        }
    }
    if (s_guard.n == GL_GUARD_MAX) {
        uint32_t lru = 0;
        for (uint32_t i = 1; i < s_guard.n; i++) {
            lru = s_guard.d[i].used < s_guard.d[lru].used ? i : lru;
        }
        gl_guard_drop(lru);
    }
    GlTexture t;
    memset(&t, 0, sizeof(t));
    t.target = GL_TEXTURE_2D;
    t.format = RHI_FMT_D32F; /* a depth without a stencil (gl_fbo_get's attachment point) */
    t.width = w;
    t.height = h;
    t.mips = 1;
    t.samples = 1;
    snprintf(t.debugName, sizeof t.debugName, "second-source guard depth");
    gl_check("before the second-source guard's depth");
    t.name = gl_guard_storage(
        s_guard.level >= 4 ? gl_format(RHI_FMT_D32F)->internal : GL_DEPTH_COMPONENT16, w, h);
    if (!gl_check("the second-source guard's depth")) {
        glf.DeleteTextures(1, &t.name);
        return NULL;
    }
    s_guard.made++;
    s_guard.d[s_guard.n].t = t;
    s_guard.d[s_guard.n].used = ++s_guard.clock;
    return &s_guard.d[s_guard.n++].t;
}

/* a guarded pass counted for the 10 s line; the run's first one said */
static void gl_guard_count(const GlCmdList *c, const GlTexture *colour, const char *how)
{
    uint32_t i = 0;
    for (; i < s_guard.nameCount; i++) {
        if (strcmp(s_guard.names[i].name, colour->debugName) == 0 &&
            s_guard.names[i].w == colour->width && s_guard.names[i].h == colour->height) {
            break;
        }
    }
    if (i == s_guard.nameCount && i < GL_GUARD_NAMES) {
        memset(&s_guard.names[i], 0, sizeof(s_guard.names[i]));
        snprintf(s_guard.names[i].name, sizeof s_guard.names[i].name, "%s", colour->debugName);
        s_guard.names[i].w = colour->width;
        s_guard.names[i].h = colour->height;
        s_guard.nameCount++;
    }
    if (i < GL_GUARD_NAMES) {
        s_guard.names[i].n++;
    } else {
        s_guard.others++;
    }
    if (!s_guard.said) {
        s_guard.said = true;
        GL_LOG("second-source guard: level %d's first pass: %s, the pass on %s (%ux%u, pass %u "
               "of its list)",
               s_guard.level, how, colour->debugName, colour->width, colour->height, c->passNo);
    }
}

/* level 1: the scratch pass before a list's first pass */
static void gl_guard_scratch_pass(void)
{
    if (!s_guard.scratchFbo) {
        s_guard.scratchTex[0] = gl_guard_storage(GL_RGBA8, 16, 16);
        s_guard.scratchTex[1] = gl_guard_storage(GL_DEPTH_COMPONENT16, 16, 16);
        glf.GenFramebuffers(1, &s_guard.scratchFbo);
        glf.BindFramebuffer(GL_FRAMEBUFFER, s_guard.scratchFbo);
        glf.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                 s_guard.scratchTex[0], 0);
        glf.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D,
                                 s_guard.scratchTex[1], 0);
        const GLenum buf = GL_COLOR_ATTACHMENT0;
        glf.DrawBuffers(1, &buf);
        gl_check("the second-source guard's scratch pass");
    } else {
        glf.BindFramebuffer(GL_FRAMEBUFFER, s_guard.scratchFbo);
    }
    gl_open_masks(1u, true, false);
    glf.Disable(GL_SCISSOR_TEST);
    const GLfloat zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    glf.ClearBufferfv(GL_COLOR, 0, zero);
    glf.ClearBufferfv(GL_DEPTH, 0, zero);
    glf.Enable(GL_SCISSOR_TEST); /* the device's state (gl_defaults) */
    const GLenum gone[2] = {GL_COLOR_ATTACHMENT0, GL_DEPTH_ATTACHMENT};
    glf.InvalidateFramebuffer(GL_FRAMEBUFFER, 2, gone);
    s_guard.scratch++;
}

/* the scratch depth just attached to the bound framebuffer: level 4 clears
 * it, the others say nothing of it need be loaded */
static void gl_guard_fresh(void)
{
    if (s_guard.level >= 4) {
        gl_open_masks(0u, true, false);
        glf.Disable(GL_SCISSOR_TEST);
        const GLfloat zero = 0.0f;
        glf.ClearBufferfv(GL_DEPTH, 0, &zero);
        glf.Enable(GL_SCISSOR_TEST); /* the device's state (gl_defaults) */
    } else {
        const GLenum gone = GL_DEPTH_ATTACHMENT;
        glf.InvalidateFramebuffer(GL_FRAMEBUFFER, 1, &gone);
    }
}

/* levels 3 and 4: the open pass's framebuffer changed for the one with the
 * scratch depth, before the draw's state is applied (gl_flush) */
static void gl_guard_attach(GlCmdList *c)
{
    const GlTexture *d = gl_guard_depth(c->guardW, c->guardH);
    const GLuint fbo = d ? gl_fbo_get(c->guardColour, c->guardCount, d, c->guardW, c->guardH,
                                      "the second-source guard's pass",
                                      "the pass keeps its framebuffer without a depth")
                         : 0u;
    c->guardColour[0]->guardSeen = true; /* its later passes: at their start */
    if (!fbo) {
        glf.BindFramebuffer(GL_FRAMEBUFFER, c->passFbo);
        c->guardCount = 0; /* not asked again in this pass */
        return;
    }
    c->passFbo = fbo;
    c->guardDepth = true;
    gl_guard_fresh();
    if (s_fakeLost && s_guard.level >= gl_fake_first_pass_on(NULL)) {
        gl_fake_lost(false); /* the tests' fake: a depth attached blends right */
    }
    s_guard.atDraw++;
    s_guard.split += c->passDraws ? 1u : 0u;
    gl_guard_count(c, c->guardColour[0],
                   c->passDraws ? "the depth attached at a draw after earlier draws of the pass"
                                : "the depth attached at the pass's first draw");
}

/* the 10 s line */
static void gl_guard_line(double pics)
{
    const uint32_t passes = s_guard.atStart + s_guard.atDraw;
    if (s_guard.level && (passes || s_guard.scratch) && pics > 0.0) {
        char names[400];
        size_t at = 0;
        names[0] = '\0';
        for (uint32_t i = 0; i < s_guard.nameCount; i++) {
            const int m = snprintf(names + at, sizeof(names) - at, "%s%s %ux%u %.2f", i ? ", " : "",
                                   s_guard.names[i].name, s_guard.names[i].w, s_guard.names[i].h,
                                   (double)s_guard.names[i].n / pics);
            at += m > 0 && (size_t)m < sizeof(names) - at ? (size_t)m : 0u;
        }
        GL_LOG("second-source guard, level %d, a picture's mean: %.2f passes given the scratch "
               "depth (%.2f at their start, %.2f at a draw, %.2f of those after earlier draws: "
               "the pass split), %.2f scratch passes; on %s%s; %u scratch depths made so far",
               s_guard.level, (double)passes / pics, (double)s_guard.atStart / pics,
               (double)s_guard.atDraw / pics, (double)s_guard.split / pics,
               (double)s_guard.scratch / pics, names[0] ? names : "no target",
               s_guard.others ? " and others" : "", s_guard.made);
    }
    s_guard.atStart = s_guard.atDraw = s_guard.split = s_guard.scratch = 0;
    s_guard.nameCount = s_guard.others = 0;
}

void gl_cmd_init(void)
{
    gl_env_read();
    memset(&s, 0, sizeof(s));
    gl_forget_bindings();
    /* program pipeline objects draw only with no program current */
    glf.UseProgram(0);
}

void gl_cmd_shutdown(void)
{
    gl_guard_free(); /* the guard's scratch depths go with the context */
    memset(&s_guard, 0, sizeof(s_guard));
    gl_tex_rename_line(1.0, "the counts since the last line, at the end");
    gl_dc_shutdown(); /* the draw clock's queries go with the context */
    while (s.fboCount) {
        gl_fbo_delete_at(s.fboCount - 1u);
    }
    memset(&s, 0, sizeof(s));
}

/* --------------------------------------------------------- command lists */
static void gl_apply_viewport(const RhiViewport *v)
{
    if (gl_profile_es()) {
        gl_es_viewport(v->x, v->y, v->w, v->h); /* no glViewportIndexedf's plain name on ES */
    } else {
        glf.ViewportIndexedf(0, v->x, v->y, v->w, v->h);
    }
    glf.DepthRangef(v->minDepth, v->maxDepth);
}

static void gl_apply_scissor(const RhiRect *r)
{
    glf.Scissor(r->x, r->y, (GLsizei)(r->w > 0x7FFFFFFFu ? 0x7FFFFFFFu : r->w),
                (GLsizei)(r->h > 0x7FFFFFFFu ? 0x7FFFFFFFu : r->h));
}

/* A command on another list than the last one: its own state again. */
static void gl_cmd_activate(GlCmdList *c)
{
    s.active = c;
    c->groupDirty = 0xFFu;
    c->vbVao = 0;
    if (c->inPass && c->passFbo) {
        glf.BindFramebuffer(GL_FRAMEBUFFER, c->passFbo);
    }
    if (c->viewportSet) {
        gl_apply_viewport(&c->viewport);
    }
    if (c->scissorSet) {
        gl_apply_scissor(&c->scissor);
    }
    if (c->blendConstSet) {
        glf.BlendColor(c->blendConst[0], c->blendConst[1], c->blendConst[2], c->blendConst[3]);
    }
}

/* The list a command is recorded into; NULL for a stale id or a list not
 * recording. */
static GlCmdList *gl_cmd(RhiCommandList cl)
{
    rhi_patience_returned(); /* the call before this one came back */
    GlCmdList *c = gl_get_cmd(cl);
    if (!c || !c->recording) {
        return NULL;
    }
    if (s.active != c) {
        gl_cmd_activate(c);
    }
    return c;
}

RhiCommandList rhi_begin_commands(void)
{
    RhiCommandList out = {0};
    if (!g_gl.initialised) {
        return out;
    }
    gl_start_screen_end(); /* the renderer draws from here on */
    GlFrame *f = gl_cur_frame();
    if (f->listCount == GL_MAX_CMD_LISTS) {
        GL_LOG("more than %d command lists in one frame", GL_MAX_CMD_LISTS);
        return out;
    }
    GlCmdList *c = &f->lists[f->listCount];
    memset(c, 0, sizeof(*c));
    c->recording = true;
    c->serial = ++g_gl.listSerial;
    f->listCount++;
    /* objects deleted since the last list may have given their names to
     * new ones: nothing bound is taken as known */
    gl_forget_bindings();
    s.active = c;
    out.id = (gl_frame_tag() << D3DP_GEN_SHIFT) | f->listCount;
    return out;
}

void rhi_end_commands(RhiCommandList cl)
{
    GlCmdList *c = gl_get_cmd(cl);
    if (!c || !c->recording) {
        return;
    }
    if (c->inPass) {
        GL_LOG("rhi_end_commands inside a render pass");
        c->inPass = false;
    }
    c->recording = false;
}

void rhi_submit(RhiCommandList cl)
{
    GlCmdList *c = gl_get_cmd(cl);
    if (!c || c->submitted) {
        return;
    }
    if (c->recording) {
        rhi_end_commands(cl);
    }
    c->submitted = true;
    g_gl.counts.submits++;
    gl_frame_fence(); /* glFenceSync, then glFlush */
}

/* ---------------------------------------------------------------- barriers
 * No layouts and no hazards to order: OpenGL orders rendering, clears,
 * copies and texture fetches of one context itself.  Image loads and
 * stores (RHI_STATE_STORAGE, the destination read) are the exception: a
 * texture leaving or entering it takes a glMemoryBarrier for every later
 * kind of access, one per call. */
void rhi_cmd_barrier(RhiCommandList cl, const RhiTextureBarrier *barriers, uint32_t count)
{
    GlCmdList *c = gl_cmd(cl);
    if (!c || (!barriers && count)) {
        return;
    }
    GLbitfield bits = 0;
    for (uint32_t i = 0; i < count; i++) {
        const RhiTextureBarrier *b = &barriers[i];
        if (!gl_get_texture(b->texture) || b->before >= RHI_STATE_COUNT ||
            b->after >= RHI_STATE_COUNT) {
            GL_LOG("rhi_cmd_barrier: invalid barrier %u", i);
            continue;
        }
        if (b->before == RHI_STATE_STORAGE || b->after == RHI_STATE_STORAGE) {
            /* every bit: the named ones do not list glCopyImageSubData
               (rhi_cmd_copy_texture) among the reads and writes they order,
               and a storage transition is rare (an interlock driver's
               destination read only) */
            bits |= GL_ALL_BARRIER_BITS;
        }
    }
    if (bits) {
        glf.MemoryBarrier(bits);
        g_gl.counts.barriers++;
    }
}

/* Inside a pass, between draws: Vulkan's by-region barrier.  OpenGL ES's
 * coherent framebuffer fetch (gl_es_local.c) is ordered without one; its
 * non-coherent form (ICO_RHI_GL_LOCAL_READ=noncoherent) takes
 * glFramebufferFetchBarrierQCOM, where Vulkan takes its barrier; desktop
 * OpenGL has no local read (RhiLimits.localRead false) */
void rhi_cmd_local_read_barrier(RhiCommandList cl, uint32_t mask)
{
    (void)mask;
    if (g_gl.localNonCoherent && gl_get_cmd(cl)) {
        glf.FramebufferFetchBarrierQCOM();
    }
}

/* ------------------------------------------------------------ render passes */
/* A pass larger than an attachment would draw past it: logged once with
 * the sizes and the area clamped to the smallest attachment, as the other
 * backends do (vk_cmd.c vkr_pass_area_fits). */
static void gl_pass_area_check(uint32_t *w, uint32_t *h, GlTexture *const *colour,
                               uint32_t colourCount, const GlTexture *depth)
{
    uint32_t mw = *w, mh = *h;
    for (uint32_t i = 0; i < colourCount; i++) {
        mw = colour[i]->width < mw ? colour[i]->width : mw;
        mh = colour[i]->height < mh ? colour[i]->height : mh;
    }
    if (depth) {
        mw = depth->width < mw ? depth->width : mw;
        mh = depth->height < mh ? depth->height : mh;
    }
    if (mw == *w && mh == *h) {
        return;
    }
    if (s.passArea++ == 0) {
        GL_LOG("render pass %ux%u is larger than an attachment (depth %ux%u): drawn at %ux%u "
               "(reported once)",
               *w, *h, depth ? depth->width : 0u, depth ? depth->height : 0u, mw, mh);
    }
    *w = mw;
    *h = mh;
}

void rhi_cmd_begin_render_pass(RhiCommandList cl, const RhiRenderPassDesc *pass)
{
    /* pass->area (rhi.h RhiRenderPassDesc) is ignored: OpenGL has no render area; the
     * pass covers its whole size, and the caller's draws lie inside the
     * area anyway (a tile-based GPU's saving, Vulkan only) */
    GlCmdList *c = gl_cmd(cl);
    if (!c || !pass) {
        return;
    }
    if (c->inPass) {
        GL_LOG("rhi_cmd_begin_render_pass inside a render pass");
    }
    gl_tex_due_all(); /* the uploads' levels still owed, outside any pass (gl_tex_rename) */
    if (g_gl.warm && pass->colorCount > 1u) {
        gl_host_blend_reset();
    }
    c->inPass = true;
    c->passBad = true; /* until the framebuffer is bound */
    c->passFbo = 0;
    c->readOnlyDepth = false;
    if (pass->colorCount > RHI_MAX_COLOR_TARGETS) {
        GL_LOG("render pass: %u colour targets", pass->colorCount);
        return;
    }
    GlTexture *colour[RHI_MAX_COLOR_TARGETS] = {NULL, NULL, NULL};
    for (uint32_t i = 0; i < pass->colorCount; i++) {
        colour[i] = gl_get_texture(pass->color[i].texture);
        const GlFormat *fm = colour[i] ? gl_format(colour[i]->format) : NULL;
        if (!fm || fm->depth || fm->block) {
            if (gl_log_rate(&s.badPasses)) {
                GL_LOG("render pass: invalid colour target %u (%u so far)", i, s.badPasses);
            }
            return;
        }
    }
    GlTexture *dt = NULL;
    if (pass->depth.texture.id) {
        dt = gl_get_texture(pass->depth.texture);
        if (!dt || !gl_format(dt->format)->depth) {
            if (gl_log_rate(&s.badPasses)) {
                GL_LOG("render pass: invalid depth target (%u so far)", s.badPasses);
            }
            return;
        }
    }
    uint32_t areaW = pass->width, areaH = pass->height;
    gl_pass_area_check(&areaW, &areaH, colour, pass->colorCount, dt);
    /* the second-source guard (above): a pass without a depth, its colours
       single-sampled */
    bool guardPlain = !dt && pass->colorCount != 0u;
    for (uint32_t i = 0; guardPlain && i < pass->colorCount; i++) {
        guardPlain = colour[i]->target == GL_TEXTURE_2D && colour[i]->samples <= 1u;
    }
    const bool listFirst = c->passNo == 0u;
    bool scratchFirst = false;
    if (s_guard.level == 1 && listFirst && guardPlain) {
        gl_guard_scratch_pass();
        scratchFirst = true;
    }
    const GlTexture *gd = NULL;
    if (guardPlain &&
        ((s_guard.level == 2 && listFirst) || (s_guard.level >= 3 && colour[0]->guardSeen))) {
        gd = gl_guard_depth(colour[0]->width, colour[0]->height);
    }
    GLuint fbo = gd ? gl_fbo_get(colour, pass->colorCount, gd, areaW, areaH,
                                 "the second-source guard's pass",
                                 "the pass keeps its framebuffer without a depth")
                    : 0u;
    if (!fbo) {
        gd = NULL;
        fbo = gl_fbo_get(colour, pass->colorCount, dt, areaW, areaH, "render pass",
                         "the pass draws nothing");
    }
    if (!fbo) {
        return;
    }
    c->passFbo = fbo;
    c->passBad = false;
    c->readOnlyDepth = dt && pass->depth.readOnlyDepth;
    c->passNo++;
    c->passDraws = 0;
    c->passDual = false;
    c->guardDepth = gd != NULL;
    c->guardCount = 0;
    if (guardPlain) {
        for (uint32_t i = 0; i < pass->colorCount; i++) {
            c->guardColour[i] = colour[i];
        }
        c->guardCount = pass->colorCount;
        c->guardW = colour[0]->width;
        c->guardH = colour[0]->height;
    }
    if (gd) {
        gl_guard_fresh();
        s_guard.atStart++;
        gl_guard_count(c, colour[0], "the depth attached at the pass's start");
    }
    {
        /* the tests' fake (the file's head) */
        bool small = false;
        const int k = gl_fake_first_pass_on(&small);
        const bool cures = s_guard.level >= k;
        bool lost = k && !dt && listFirst && !(scratchFirst && cures);
        if (k && !dt && small && s_guard.level < 3 && pass->colorCount &&
            colour[0]->width > 1100u && colour[0]->width < 1600u) {
            lost = true;
        }
        gl_fake_lost(lost && !(gd && cures));
    }
    g_gl.counts.renderPasses++;
    gl_read_order_pass(colour, pass->colorCount, dt);

    /* the clears: unscissored, through open write masks */
    uint32_t clearBits = 0;
    for (uint32_t i = 0; i < pass->colorCount; i++) {
        clearBits |= pass->color[i].load == RHI_LOAD_CLEAR ? 1u << i : 0u;
    }
    const bool hasStencil = dt && gl_format(dt->format)->stencil;
    bool clearDepth = dt && pass->depth.depthLoad == RHI_LOAD_CLEAR;
    bool clearStencil = hasStencil && pass->depth.stencilLoad == RHI_LOAD_CLEAR;
    if ((clearDepth || clearStencil) && c->readOnlyDepth) {
        if (gl_log_rate(&s.readOnlyClears)) {
            GL_LOG("render pass: a read-only depth target cannot be cleared; clear ignored (%u "
                   "so far)",
                   s.readOnlyClears);
        }
        clearDepth = clearStencil = false;
    }
    if (clearBits || clearDepth || clearStencil) {
        gl_open_masks(clearBits, clearDepth, clearStencil);
        glf.Disable(GL_SCISSOR_TEST);
        for (uint32_t i = 0; i < pass->colorCount; i++) {
            const RhiColorAttachment *a = &pass->color[i];
            if (a->load != RHI_LOAD_CLEAR) {
                continue;
            }
            if (gl_format(colour[i]->format)->integer) {
                /* the integer per channel, rounded as on Vulkan */
                GLuint u[4];
                for (int k = 0; k < 4; k++) {
                    u[k] = (GLuint)d3dp_int_clear_value(a->clear[k]);
                }
                glf.ClearBufferuiv(GL_COLOR, (GLint)i, u);
            } else {
                glf.ClearBufferfv(GL_COLOR, (GLint)i, a->clear);
            }
        }
        const GLfloat depthValue = pass->depth.clearDepth;
        const GLint stencilValue = pass->depth.clearStencil;
        if (clearDepth && clearStencil) {
            glf.ClearBufferfi(GL_DEPTH_STENCIL, 0, depthValue, stencilValue);
        } else if (clearDepth) {
            glf.ClearBufferfv(GL_DEPTH, 0, &depthValue);
        } else if (clearStencil) {
            glf.ClearBufferiv(GL_STENCIL, 0, &stencilValue);
        }
        glf.Enable(GL_SCISSOR_TEST); /* the device's state (gl_defaults) */
    }
    /* DONT_CARE: the contents need not be kept */
    GLenum discard[RHI_MAX_COLOR_TARGETS + 2];
    GLsizei n = 0;
    for (uint32_t i = 0; i < pass->colorCount; i++) {
        if (pass->color[i].load == RHI_LOAD_DONT_CARE) {
            discard[n++] = GL_COLOR_ATTACHMENT0 + i;
        }
    }
    if (dt && !c->readOnlyDepth) {
        const bool depthGone = pass->depth.depthLoad == RHI_LOAD_DONT_CARE;
        const bool stencilGone = hasStencil && pass->depth.stencilLoad == RHI_LOAD_DONT_CARE;
        if (depthGone && (stencilGone || !hasStencil)) {
            discard[n++] = hasStencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT;
        } else if (depthGone) {
            discard[n++] = GL_DEPTH_ATTACHMENT;
        } else if (stencilGone) {
            discard[n++] = GL_STENCIL_ATTACHMENT;
        }
    }
    if (n && !gl_load_poison(pass, colour, dt, c->readOnlyDepth)) {
        glf.InvalidateFramebuffer(GL_FRAMEBUFFER, n, discard);
    }
    /* the store ops: DONT_CARE attachments invalidated at the pass's end
     * (gl_pass_store_end), so a tile-based GPU writes nothing of them back.
     * The defaults are given whatever the list held (the bind cache forgets
     * the viewport and scissor at a pass's start) */
    c->storeGone = gl_pass_store_bits(pass, dt != NULL && !c->readOnlyDepth, hasStencil);
    /* a release candidate's ICO_RHI_GL_L3_DEPTH=invalidate (gl_price.h) */
    c->dsLoaded = (uint8_t)((dt && pass->depth.depthLoad == RHI_LOAD_LOAD ? 1u : 0u) |
                            (hasStencil && pass->depth.stencilLoad == RHI_LOAD_LOAD ? 2u : 0u));
    c->dsWritten = 0;
    c->storeInt = 0;
    for (uint32_t i = 0; i < pass->colorCount; i++) {
        c->storeInt |= gl_format(colour[i]->format)->integer ? 1u << i : 0u;
    }
    gl_passes_count(pass, colour, dt, c->readOnlyDepth, (uint32_t)n, fbo); /* the 10 s line */
    c->viewportSet = c->scissorSet = false;
    const RhiViewport vp = {0.0f, 0.0f, (float)areaW, (float)areaH, 0.0f, 1.0f};
    const RhiRect sc = {0, 0, areaW, areaH};
    rhi_cmd_set_viewport(cl, &vp);
    rhi_cmd_set_scissor(cl, &sc);
    gl_dc_pass_begun((GLsizei)areaW, (GLsizei)areaH, pass, hasStencil,
                     c->readOnlyDepth); /* the draw clock's pass start */
}

void rhi_cmd_end_render_pass(RhiCommandList cl)
{
    gl_passes_end();
    GlCmdList *c = gl_cmd(cl);
    if (c) {
        if (c->inPass && !c->passBad && c->passFbo) {
            gl_price_ds_end(c); /* a release candidate's price (gl_price.h) */
        }
        if (c->inPass && !c->passBad && c->passFbo && c->guardDepth) {
            /* the guard's scratch depth: nothing of it written back */
            const GLenum gone = GL_DEPTH_ATTACHMENT;
            glf.InvalidateFramebuffer(GL_FRAMEBUFFER, 1, &gone);
        }
        c->guardDepth = false;
        c->guardCount = 0;
        if (c->inPass && !c->passBad && c->passFbo && c->storeGone) {
            gl_pass_store_end(c);
        }
        if (c->inPass && !c->passBad && c->passFbo) {
            gl_dc_pass_end(); /* after the stores' invalidation */
        }
        c->storeGone = 0;
        c->inPass = false;
        c->passBad = false;
        c->readOnlyDepth = false;
        /* every colour channel writable between passes, so no blit (a
         * resolve, the present's) depends on whether a driver applies the
         * last draw's colour mask to it; nothing is called when they are */
        gl_open_masks((1u << RHI_MAX_COLOR_TARGETS) - 1u, false, false);
        if (s.discard) {
            /* a noRaster pipeline's GL_RASTERIZER_DISCARD (gl_flush)
             * ends with its pass: under it glClear and glClearBuffer* are
             * ignored (the glEnable reference page), so the next pass's
             * load-op clear would not happen */
            glf.Disable(GL_RASTERIZER_DISCARD);
            s.discard = false;
        }
    }
}

/* The renderer's clip space is OpenGL's under clip control (gl_internal.h):
 * no flip */
void rhi_cmd_set_viewport(RhiCommandList cl, const RhiViewport *v)
{
    GlCmdList *c = gl_cmd(cl);
    if (!c || !v) {
        return;
    }
    /* the list's viewport is OpenGL's while the list is the active one
     * (gl_cmd_activate gives it again on a switch) */
    if (rhi_bind_cache_enabled() && c->viewportSet && memcmp(&c->viewport, v, sizeof(*v)) == 0) {
        g_gl.counts.stateSetsSkipped++;
        return;
    }
    c->viewport = *v;
    c->viewportSet = true;
    gl_apply_viewport(v);
}

void rhi_cmd_set_scissor(RhiCommandList cl, const RhiRect *r)
{
    GlCmdList *c = gl_cmd(cl);
    if (!c || !r) {
        return;
    }
    if (rhi_bind_cache_enabled() && c->scissorSet && memcmp(&c->scissor, r, sizeof(*r)) == 0) {
        g_gl.counts.stateSetsSkipped++;
        return;
    }
    c->scissor = *r;
    c->scissorSet = true;
    gl_apply_scissor(r);
}

/* ----------------------------------------------------------------- state */
void rhi_cmd_set_pipeline(RhiCommandList cl, RhiPipeline p)
{
    GlCmdList *c = gl_cmd(cl);
    GlPipeline *pp = d3dp_pool_get(&g_gl.pipelines, p.id);
    if (!c || !pp) {
        return;
    }
    if (!rhi_bind_cache_enabled() || c->pipeline != p.id) {
        c->pipeline = p.id;
        g_gl.counts.pipelineBinds++;
        /* a group the new pipeline has static: its own values replace the
         * ones given before, which a later dynamic pipeline gives again */
        c->dynValid &= pp->dynamic;
    } else {
        g_gl.counts.pipelineBindsSkipped++;
    }
    /* the next draw's dynamic values: the pipeline's own until a set */
    c->dynSet = 0;
    c->dynFresh = 0;
    const RhiDepthStencilState *ds = &pp->depthStencil;
    c->depthWant = gl_depth_dyn(ds->depthTest, ds->depthWrite, ds->depthCompare);
    c->blendWant =
        gl_blend_dyn(&pp->blend[0], pp->colorCount ? pp->colorFormats[0] : RHI_FMT_RGBA8_UNORM);
}

void rhi_cmd_set_bind_group_offsets(RhiCommandList cl, uint32_t group, RhiBindGroup bg,
                                    const uint32_t *offsets, uint32_t count)
{
    GlCmdList *c = gl_cmd(cl);
    if (!c || group >= RHI_MAX_BIND_SLOTS) {
        return;
    }
    GlBindGroup *g = bg.id ? gl_get_bind_group(bg) : NULL;
    if (bg.id && !g) {
        GL_LOG("rhi_cmd_set_bind_group: bind group %08x is not from this frame", bg.id);
        bg.id = 0;
    }
    /* the layout's dynamic slots take the given offsets, the missing ones 0 */
    const uint32_t dyn = g ? g->dynCount : 0u;
    if (count > dyn) {
        GL_LOG("rhi_cmd_set_bind_group_offsets: %u offsets for %u dynamic slots", count, dyn);
        count = dyn;
    }
    uint32_t off[RHI_MAX_DYNAMIC_OFFSETS] = {0};
    for (uint32_t i = 0; i < count && offsets && i < RHI_MAX_DYNAMIC_OFFSETS; i++) {
        off[i] = offsets[i];
    }
    /* the group already bound with the same offsets is not bound again */
    if (!rhi_bind_cache_enabled() || c->groups[group] != bg.id ||
        memcmp(c->offsets[group], off, sizeof(off)) != 0) {
        c->groups[group] = bg.id;
        memcpy(c->offsets[group], off, sizeof(off));
        c->groupDirty |= 1u << group;
    } else {
        g_gl.counts.bindGroupBindsSkipped++;
    }
}

void rhi_cmd_set_bind_group(RhiCommandList cl, uint32_t group, RhiBindGroup bg)
{
    rhi_cmd_set_bind_group_offsets(cl, group, bg, NULL, 0);
}

void rhi_cmd_set_vertex_buffer(RhiCommandList cl, uint32_t binding, RhiBuffer b, uint64_t offset)
{
    GlCmdList *c = gl_cmd(cl);
    GlBuffer *buf = gl_get_buffer(b);
    if (!c || !buf || binding >= RHI_MAX_VERTEX_ATTRS || offset >= buf->size) {
        return;
    }
    if (!rhi_bind_cache_enabled() || c->vbName[binding] != buf->name ||
        c->vbOffset[binding] != offset) {
        c->vbName[binding] = buf->name;
        c->vbOffset[binding] = offset;
        c->vbDirty |= 1u << binding;
    } else {
        g_gl.counts.stateSetsSkipped++;
    }
}

/* GL_ELEMENT_ARRAY_BUFFER is the vertex array object's: bound at the draw,
 * after the pipeline's VAO */
void rhi_cmd_set_index_buffer(RhiCommandList cl, RhiBuffer b, uint64_t offset, bool u32)
{
    GlCmdList *c = gl_cmd(cl);
    GlBuffer *buf = gl_get_buffer(b);
    if (!c || !buf || offset >= buf->size) {
        return;
    }
    if (rhi_bind_cache_enabled() && c->ibName == buf->name && c->ibOffset == offset &&
        c->ibU32 == u32) {
        g_gl.counts.stateSetsSkipped++;
        return;
    }
    /* the binding is the VAO's: bound again only for another buffer (a
     * VAO change binds it again too, gl_flush); the offset and type are
     * the draw's arguments */
    if (!rhi_bind_cache_enabled() || c->ibName != buf->name) {
        c->ibDirty = true;
    }
    c->ibName = buf->name;
    c->ibOffset = offset;
    c->ibU32 = u32;
}

void rhi_cmd_set_stencil_ref(RhiCommandList cl, uint8_t ref)
{
    GlCmdList *c = gl_cmd(cl);
    if (c && rhi_bind_cache_enabled() && c->stencilRef == ref) {
        g_gl.counts.stateSetsSkipped++; /* the next draw's already */
    } else if (c) {
        c->stencilRef = ref; /* glStencilFuncSeparate at the next draw */
    }
}

void rhi_cmd_set_blend_constant(RhiCommandList cl, const float rgba[4])
{
    GlCmdList *c = gl_cmd(cl);
    if (!c || !rgba) {
        return;
    }
    if (rhi_bind_cache_enabled() && c->blendConstSet &&
        memcmp(c->blendConst, rgba, sizeof(c->blendConst)) == 0) {
        g_gl.counts.stateSetsSkipped++;
        return;
    }
    memcpy(c->blendConst, rgba, sizeof(c->blendConst));
    c->blendConstSet = true;
    glf.BlendColor(rgba[0], rgba[1], rgba[2], rgba[3]);
}

/* Dynamic state (rhi.h; docs/port/RHI.md "Dynamic state"): the sets keep
 * what the next draw wants, for a bound pipeline with that group dynamic
 * (for any other they do nothing: its own values are in force); the draw
 * gives OpenGL what differs (gl_apply_raster) and counts the commands the
 * Vulkan backend would record (gl_count_dynamic). */
void rhi_cmd_set_depth_state(RhiCommandList cl, bool test, bool write, RhiCompare cmp)
{
    GlCmdList *c = gl_cmd(cl);
    const GlPipeline *p = c ? d3dp_pool_get(&g_gl.pipelines, c->pipeline) : NULL;
    if (!p || !(p->dynamic & RHI_DYN_DEPTH) || cmp >= RHI_CMP_COUNT) {
        return;
    }
    c->depthWant = gl_depth_dyn(test, write, cmp);
    c->dynSet |= RHI_DYN_DEPTH;
    c->dynFresh |= RHI_DYN_DEPTH;
}

/* no depth bounds test on this backend (RhiLimits.depthBounds false): a
 * no-op */
void rhi_cmd_set_depth_bounds(RhiCommandList cl, float min, float max)
{
    (void)cl;
    (void)min;
    (void)max;
}

void rhi_cmd_set_blend_state(RhiCommandList cl, const RhiBlendState *blend)
{
    GlCmdList *c = gl_cmd(cl);
    const GlPipeline *p = c ? d3dp_pool_get(&g_gl.pipelines, c->pipeline) : NULL;
    if (!p || !blend || !(p->dynamic & RHI_DYN_BLEND) || blend->srcColor >= RHI_BF_COUNT ||
        blend->dstColor >= RHI_BF_COUNT || blend->srcAlpha >= RHI_BF_COUNT ||
        blend->dstAlpha >= RHI_BF_COUNT || blend->colorOp >= RHI_BO_COUNT ||
        blend->alphaOp >= RHI_BO_COUNT) {
        return;
    }
    c->blendWant = gl_blend_dyn(blend, p->colorCount ? p->colorFormats[0] : RHI_FMT_RGBA8_UNORM);
    c->dynSet |= RHI_DYN_BLEND;
    c->dynFresh |= RHI_DYN_BLEND;
}

/* ------------------------------------------------------------------ draws */
/* An indexed buffer range: true when the point already holds it (the
 * shadow), else the shadow takes it and the caller binds. */
static bool gl_range_bound(GlRangeBind *shadow, uint32_t point, GLuint name, uint64_t offset,
                           uint64_t size)
{
    if (point >= GL_SHADOW_POINTS) {
        return false;
    }
    GlRangeBind *h = &shadow[point];
    if (h->name == name && h->offset == offset && h->size == size) {
        return true;
    }
    h->name = name;
    h->offset = offset;
    h->size = size;
    return false;
}

/* The bind groups set since the last draw: each entry one bind
 * (gl_internal.h, "bind groups"), a dynamic uniform at its base plus the
 * group's bind-time offset of its rank; an entry whose point already holds
 * what it binds (the shadow, s.uniform ...) is skipped and counted
 * (RhiStats.entryBindsSkipped).  Groups are dirty at almost every draw (a
 * frame's groups are made per draw, the dynamic offsets move), while most
 * of their entries bind what the draw before bound. */
static void gl_bind_groups(GlCmdList *c)
{
    /* the bind cache off (rhi_bind_cache.h): every entry bound again */
    const bool cache = rhi_bind_cache_enabled();
    for (uint32_t g = 0; g < RHI_MAX_BIND_SLOTS && c->groupDirty; g++) {
        if (!(c->groupDirty & (1u << g)) || !c->groups[g]) {
            continue;
        }
        GlBindGroup *bg = gl_get_bind_group((RhiBindGroup){c->groups[g]});
        if (!bg) {
            continue;
        }
        /* PC port: the group and offsets this slot already holds (set to
         * another group and back between two draws): nothing to walk */
        if (cache && s.grp[g].id == c->groups[g] &&
            memcmp(s.grp[g].off, c->offsets[g], sizeof(s.grp[g].off)) == 0) {
            g_gl.counts.entryBinds += bg->count;
            g_gl.counts.entryBindsSkipped += bg->count;
            g_gl.counts.bindGroupBinds++;
            continue;
        }
        /* the dynamic uniforms to bind, in one glBindBuffersRange per run of
         * consecutive points when the driver has it (ARB_multi_bind) */
        GLuint mName[RHI_MAX_BIND_SLOTS * 4];
        GLintptr mOff[RHI_MAX_BIND_SLOTS * 4];
        GLsizeiptr mSize[RHI_MAX_BIND_SLOTS * 4];
        uint32_t mPt[RHI_MAX_BIND_SLOTS * 4], mN = 0;
        uint64_t held[4] = {0, 0, 0, 0}, changed[4] = {0, 0, 0, 0};
        bool tracked = true;
        const GlBindEntry *e = gl_bind_entries(bg);
        for (uint32_t k = 0; k < bg->count; k++, e++) {
            const uint32_t pt = e->point;
            bool skipped = false;
            switch (e->kind) {
            case GL_BIND_UNIFORM: {
                const uint64_t off =
                    e->offset + (e->dyn < RHI_MAX_DYNAMIC_OFFSETS ? c->offsets[g][e->dyn] : 0u);
                skipped = cache && gl_range_bound(s.uniform, pt, e->name, off, e->size);
                if (skipped) {
                    break;
                }
                if (g_gl.hasMultiBind && mN < RHI_MAX_BIND_SLOTS * 4u) {
                    mPt[mN] = pt;
                    mName[mN] = e->name;
                    mOff[mN] = (GLintptr)off;
                    mSize[mN] = (GLsizeiptr)e->size;
                    mN++;
                } else {
                    glf.BindBufferRange(GL_UNIFORM_BUFFER, pt, e->name, (GLintptr)off,
                                        (GLsizeiptr)e->size);
                }
                break;
            }
            case GL_BIND_STORAGE:
                if (g_gl.esFall) {
                    /* OpenGL ES's vertex textures read what the point holds */
                    gl_es_fall_storage_bound(pt, e->name, e->offset, e->size);
                }
                skipped = cache && gl_range_bound(s.storage, pt, e->name, e->offset, e->size);
                if (!skipped) {
                    glf.BindBufferRange(GL_SHADER_STORAGE_BUFFER, pt, e->name, (GLintptr)e->offset,
                                        (GLsizeiptr)e->size);
                }
                break;
            case GL_BIND_TEXTURE: {
                /* the texture (per target: a unit holds one of each) and the
                   sampler apart */
                const bool known = pt < GL_SHADOW_POINTS;
                const GLuint texName = gl_tex_bound_name(e); /* its name now, the read marked */
                const bool texSame =
                    cache && known && s.texName[pt] == texName && s.texTarget[pt] == e->target;
                const bool samplerSame = cache && known && s.sampler[pt] == e->sampler;
                if (!texSame) {
                    glf.ActiveTexture(GL_TEXTURE0 + pt);
                    glf.BindTexture(e->target, texName);
                }
                if (!samplerSame) {
                    glf.BindSampler(pt, e->sampler);
                }
                if (known) {
                    s.texName[pt] = texName;
                    s.texTarget[pt] = e->target;
                    s.sampler[pt] = e->sampler;
                }
                skipped = texSame && samplerSame;
                if (e->dsMode && gl_ds_mode(e, pt)) {
                    skipped = false; /* the texture's mode switched */
                }
                break;
            }
            case GL_BIND_IMAGE:
                skipped = cache && pt < GL_SHADOW_POINTS && s.image[pt] == e->name;
                if (!skipped) {
                    glf.BindImageTexture(pt, e->name, 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA8);
                    if (pt < GL_SHADOW_POINTS) {
                        s.image[pt] = e->name;
                    }
                }
                break;
            default:
                break;
            }
            if (e->kind < 4u) {
                if (pt < GL_SHADOW_POINTS) {
                    held[e->kind] |= 1ull << pt;
                    changed[e->kind] |= skipped ? 0ull : 1ull << pt;
                } else {
                    tracked = false;
                }
            }
            g_gl.counts.entryBinds++;
            g_gl.counts.entryBindsSkipped += skipped;
        }
        for (uint32_t i = 0; i < mN;) {
            uint32_t n = 1;
            while (i + n < mN && mPt[i + n] == mPt[i] + n) {
                n++;
            }
            if (n == 1) {
                glf.BindBufferRange(GL_UNIFORM_BUFFER, mPt[i], mName[i], mOff[i], mSize[i]);
            } else {
                glf.BindBuffersRange(GL_UNIFORM_BUFFER, mPt[i], (GLsizei)n, mName + i, mOff + i,
                                     mSize + i);
            }
            i += n;
        }
        /* a point this walk changed is no longer what another slot's group
         * left there */
        for (uint32_t h = 0; h < RHI_MAX_BIND_SLOTS; h++) {
            for (uint32_t k = 0; k < 4u && h != g && s.grp[h].id; k++) {
                if (s.grp[h].points[k] & changed[k]) {
                    s.grp[h].id = 0;
                }
            }
        }
        s.grp[g].id = tracked ? c->groups[g] : 0u;
        memcpy(s.grp[g].off, c->offsets[g], sizeof(s.grp[g].off));
        memcpy(s.grp[g].points, held, sizeof(held));
        g_gl.counts.bindGroupBinds++;
    }
    c->groupDirty = 0;
}

/* Everything a draw needs given to OpenGL: the program pipeline and VAO,
 * the vertex (and index) buffers into that VAO, the bind groups, the
 * fixed-function state.  NULL (the draw skipped) outside a usable pass or
 * without a live pipeline. */
static const GlPipeline *gl_flush(GlCmdList *c, bool indexed)
{
    const GlPipeline *p = d3dp_pool_get(&g_gl.pipelines, c->pipeline);
    if (!c->inPass || c->passBad || !p || (indexed && !c->ibName)) {
        if (gl_log_rate(&s.badDraws)) {
            GL_LOG("a draw skipped: %s (%u so far)",
                   !c->inPass   ? "outside a render pass"
                   : c->passBad ? "its render pass has no framebuffer"
                   : !p         ? "no pipeline"
                                : "no index buffer",
                   s.badDraws);
        }
        return NULL;
    }
    /* the bind cache off (rhi_bind_cache.h): the program pipeline, the
     * VAO and its buffers bound again at every draw */
    const bool cache = rhi_bind_cache_enabled();
    if (c->pipeline != s.lastPipe) {
        gl_binds_note(0); /* a pipeline change */
        s.lastPipe = c->pipeline;
    }
    if (!cache || s.ppo != p->ppo) {
        glf.BindProgramPipeline(p->ppo);
        s.ppo = p->ppo;
        gl_binds_note(1);
    }
    if (gl_pipe_first_check((GlPipeline *)p)) {
        return NULL; /* the tests' ICO_GL_FAKE_VERSION_STRICT refused it */
    }
    if (!cache || s.vao != p->vao) {
        glf.BindVertexArray(p->vao);
        s.vao = p->vao;
        gl_binds_note(2);
    }
    if (!cache || s.discard != p->noRaster) {
        /* rhi.h RhiPipelineDesc.noRaster: on while such a pipeline draws */
        if (p->noRaster) {
            glf.Enable(GL_RASTERIZER_DISCARD);
        } else {
            glf.Disable(GL_RASTERIZER_DISCARD);
        }
        s.discard = p->noRaster;
    }
    if (!cache || c->vbVao != p->vao) {
        /* the buffer bindings are the VAO's state */
        c->vbVao = p->vao;
        c->vbDirty = 0xFFFFFFFFu;
        c->ibDirty = true;
    }
    const uint32_t dirty = c->vbDirty & p->bindingMask;
    for (uint32_t b = 0; dirty && b < RHI_MAX_VERTEX_ATTRS; b++) {
        if (!(dirty & (1u << b))) {
            continue;
        }
        if (!c->vbName[b]) {
            if (gl_log_rate(&s.unboundVb)) {
                GL_LOG("a draw with vertex binding %u unset (%u so far)", b, s.unboundVb);
            }
            continue;
        }
        glf.BindVertexBuffer(b, c->vbName[b], (GLintptr)c->vbOffset[b], (GLsizei)p->strides[b]);
        c->vbDirty &= ~(1u << b);
        gl_binds_note(3);
    }
    if (indexed && c->ibDirty) {
        glf.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, c->ibName);
        c->ibDirty = false;
        gl_binds_note(4);
    }
    gl_bind_groups(c);
    if (g_gl.esFall) {
        /* OpenGL ES's replacements: the CPU copies' new bytes, the vertex
           textures (gl_es_fall.c) */
        gl_es_fall_draw(c, p);
    }
    GlRaster w;
    gl_want_raster(c, p, &w);
    if (g_gl.warm && !gl_host_blend(&w, p->colorCount)) {
        return NULL; /* the tests' fake: refused on the other side, unseen here */
    }
    if (s_guard.ever && c->guardCount && !c->passDual && gl_raster_dual(&w)) {
        /* the second-source guard (rhi.h): the pass counted, and from level 3
           given its scratch depth here where it has none yet */
        c->passDual = true;
        g_gl.counts.dualNoDepthPasses++;
        if (s_guard.level >= 3 && !c->guardDepth) {
            gl_guard_attach(c);
        }
    }
    c->passDraws++;
    gl_apply_raster(&w);
    gl_price_ds_note(c, &w); /* the depth and stencil written (gl_price.h) */
    gl_count_dynamic(c, p);
    if (gl_profile_es() && gl_es_audit_due((GlPipeline *)p)) {
        gl_es_state_audit(c, (GlPipeline *)p);
    }
    return p;
}

void rhi_cmd_draw(RhiCommandList cl, uint32_t vertexCount, uint32_t firstVertex,
                  uint32_t instanceCount)
{
    GlCmdList *c = gl_cmd(cl);
    uint64_t ct = gl_calls_begin();
    const GlPipeline *p = c ? gl_flush(c, false) : NULL;
    gl_calls_end(GL_CALL_BIND, ct);
    if (!p) {
        return;
    }
    ct = gl_calls_begin();
    if (g_gl.esFall) {
        gl_es_fall_vertices(c, p, firstVertex, vertexCount, instanceCount, 0u, 0);
    }
    const GLenum storeBefore = p->noRaster ? gl_store_draw_before(p) : GL_NO_ERROR;
    if (p->noRaster && gl_store_draw_fake(p)) {
        /* the tests' ICO_GL_FAKE_STORE_DRAW_DROP=1: the draw left out with
           GL_INVALID_OPERATION raised, as the Adreno 640's stores read */
    } else if (instanceCount > 1u) {
        glf.DrawArraysInstanced(p->mode, (GLint)firstVertex, (GLsizei)vertexCount,
                                (GLsizei)instanceCount);
    } else {
        glf.DrawArrays(p->mode, (GLint)firstVertex, (GLsizei)vertexCount);
    }
    if (p->noRaster) {
        gl_store_draw_after(p, storeBefore, (GLint)firstVertex, (GLsizei)vertexCount,
                            (GLsizei)instanceCount);
    }
    gl_dc_draw(c, p, vertexCount, instanceCount);
    gl_calls_end(GL_CALL_DRAW, ct);
    g_gl.counts.draws++;
}

void rhi_cmd_draw_indexed(RhiCommandList cl, uint32_t indexCount, uint32_t firstIndex,
                          int32_t vertexOffset, uint32_t instanceCount)
{
    GlCmdList *c = gl_cmd(cl);
    uint64_t ct = gl_calls_begin();
    const GlPipeline *p = c ? gl_flush(c, true) : NULL;
    gl_calls_end(GL_CALL_BIND, ct);
    if (!p) {
        return;
    }
    ct = gl_calls_begin();
    if (g_gl.esFall) {
        gl_es_fall_vertices(c, p, firstIndex, indexCount, instanceCount, indexCount, vertexOffset);
    }
    const GLenum type = c->ibU32 ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT;
    const uintptr_t at = (uintptr_t)(c->ibOffset + (uint64_t)firstIndex * (c->ibU32 ? 4u : 2u));
    if (instanceCount > 1u) {
        glf.DrawElementsInstancedBaseVertex(p->mode, (GLsizei)indexCount, type, (const void *)at,
                                            (GLsizei)instanceCount, vertexOffset);
    } else {
        glf.DrawElementsBaseVertex(p->mode, (GLsizei)indexCount, type, (const void *)at,
                                   vertexOffset);
    }
    gl_dc_draw(c, p, indexCount, instanceCount);
    gl_calls_end(GL_CALL_DRAW, ct);
    g_gl.counts.draws++;
}

/* ------------------------------------------------------------------ copies
 * Outside render passes.  The binding points they use are scratch
 * (gl_internal.h).  The texture to buffer copy and the resolve read and
 * draw through the cached framebuffer of their texture (gl_fbo_get), so a
 * copy changes no attachment; they leave framebuffer 0 bound. */
static bool gl_copy_refused(const char *what, const char *why)
{
    if (gl_log_rate(&s.badCopies)) {
        GL_LOG("%s: %s (%u so far)", what, why, s.badCopies);
    }
    return false;
}

static bool gl_region_fits(const RhiRect *r, uint32_t w, uint32_t h)
{
    return r->x >= 0 && r->y >= 0 && r->w > 0 && r->h > 0 && (uint32_t)r->x <= w &&
           (uint32_t)r->y <= h && r->w <= w - (uint32_t)r->x && r->h <= h - (uint32_t)r->y;
}

/* Into a device buffer: the copy waits for earlier reads of it (OpenGL
 * orders them) and the written range is seen by every later read. */
static void gl_copy_buffer_body(RhiCommandList cl, RhiBuffer src, uint64_t srcOffset, RhiBuffer dst,
                                uint64_t dstOffset, uint64_t size)
{
    GlCmdList *c = gl_cmd(cl);
    GlBuffer *sb = gl_get_buffer(src);
    GlBuffer *db = gl_get_buffer(dst);
    if (!c || !sb || !db || size == 0) {
        return;
    }
    if (db->memory == RHI_MEM_UPLOAD) {
        gl_copy_refused("rhi_cmd_copy_buffer", "an upload buffer cannot be a copy destination");
        return;
    }
    if (srcOffset > sb->size || size > sb->size - srcOffset || dstOffset > db->size ||
        size > db->size - dstOffset) {
        gl_copy_refused("rhi_cmd_copy_buffer", "the range is outside a buffer");
        return;
    }
    if (g_gl.esFall) {
        gl_es_fall_read(c, sb, srcOffset, srcOffset + size); /* OpenGL ES: its new bytes sent */
    }
    glf.BindBuffer(GL_COPY_READ_BUFFER, sb->name);
    glf.BindBuffer(GL_COPY_WRITE_BUFFER, db->name);
    glf.CopyBufferSubData(GL_COPY_READ_BUFFER, GL_COPY_WRITE_BUFFER, (GLintptr)srcOffset,
                          (GLintptr)dstOffset, (GLsizeiptr)size);
    glf.BindBuffer(GL_COPY_READ_BUFFER, 0);
    glf.BindBuffer(GL_COPY_WRITE_BUFFER, 0);
    if (g_gl.esFall) {
        gl_es_fall_wrote(db, dstOffset, dstOffset + size); /* its vertex texture stale there */
    }
    g_gl.counts.copies++;
}

/* From the buffer bound as GL_PIXEL_UNPACK_BUFFER, rows rowPitch bytes
 * apart (GL_UNPACK_ROW_LENGTH; row by row when the pitch is no whole number
 * of texels); block formats as whole block rows. */
static void gl_copy_buffer_to_texture_body(RhiCommandList cl, RhiBuffer src, uint64_t srcOffset,
                                           uint32_t rowPitch, RhiTexture dst, uint32_t mip,
                                           RhiRect region)
{
    static const char what[] = "rhi_cmd_copy_buffer_to_texture";
    GlCmdList *c = gl_cmd(cl);
    GlBuffer *sb = gl_get_buffer(src);
    GlTexture *t = gl_get_texture(dst);
    if (!c || !sb || !t) {
        return;
    }
    const GlFormat *fm = gl_format(t->format);
    if (mip >= t->mips || t->samples > 1u || fm->depth) {
        gl_copy_refused(what, "not a single-sampled colour texture level");
        return;
    }
    const uint32_t lw = t->width >> mip ? t->width >> mip : 1u;
    const uint32_t lh = t->height >> mip ? t->height >> mip : 1u;
    if (!gl_region_fits(&region, lw, lh)) {
        gl_copy_refused(what, "the region is outside the level");
        return;
    }
    const uint32_t rows = fm->block ? (region.h + 3u) / 4u : region.h;
    const uint64_t rowBytes = fm->block ? (uint64_t)((region.w + 3u) / 4u) * fm->texelBytes
                                        : (uint64_t)region.w * fm->texelBytes;
    if (rowPitch < rowBytes || srcOffset > sb->size ||
        (uint64_t)rowPitch * (rows - 1u) + rowBytes > sb->size - srcOffset) {
        gl_copy_refused(what, "the rows are outside the buffer");
        return;
    }
    if (gl_profile_es() && fm->format == GL_BGRA) {
        /* OpenGL ES takes BGRA only into a BGRA texture: swapped here */
        gl_es_upload_bgra(what, sb, srcOffset, rowPitch, t, mip, region);
        return;
    }
    if (g_gl.esFall) {
        /* OpenGL ES without buffer storage: the rows' new bytes sent */
        gl_es_fall_read(c, sb, srcOffset, srcOffset + (uint64_t)rowPitch * (rows - 1u) + rowBytes);
    }
    if (gl_es_upload_client(sb, srcOffset, rowPitch, t, fm, mip, region)) {
        g_gl.counts.copies++;
        return;
    }
    glf.BindBuffer(GL_PIXEL_UNPACK_BUFFER, sb->name);
    glf.ActiveTexture(GL_TEXTURE0); /* the scratch unit */
    glf.BindTexture(GL_TEXTURE_2D, t->name);
    if (fm->block) {
        if (rowPitch == rowBytes) {
            glf.CompressedTexSubImage2D(
                GL_TEXTURE_2D, (GLint)mip, region.x, region.y, (GLsizei)region.w, (GLsizei)region.h,
                fm->internal, (GLsizei)(rowBytes * rows), (const void *)(uintptr_t)srcOffset);
        } else {
            /* one row of blocks at a time: 4 texel rows, the last reaching
             * the region's edge */
            for (uint32_t r = 0; r < rows; r++) {
                const uint32_t h = region.h - r * 4u < 4u ? region.h - r * 4u : 4u;
                glf.CompressedTexSubImage2D(
                    GL_TEXTURE_2D, (GLint)mip, region.x, region.y + (GLint)(r * 4u),
                    (GLsizei)region.w, (GLsizei)h, fm->internal, (GLsizei)rowBytes,
                    (const void *)(uintptr_t)(srcOffset + (uint64_t)r * rowPitch));
            }
        }
    } else if (rowPitch % fm->texelBytes == 0) {
        const uint64_t t0 = gl_now_ns();
        glf.PixelStorei(GL_UNPACK_ROW_LENGTH, (GLint)(rowPitch / fm->texelBytes));
        glf.TexSubImage2D(GL_TEXTURE_2D, (GLint)mip, region.x, region.y, (GLsizei)region.w,
                          (GLsizei)region.h, fm->format, fm->type,
                          (const void *)(uintptr_t)srcOffset);
        glf.PixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        gl_es_upload_waited(gl_now_ns() - t0, fm);
    } else {
        for (uint32_t r = 0; r < region.h; r++) {
            glf.TexSubImage2D(GL_TEXTURE_2D, (GLint)mip, region.x, region.y + (GLint)r,
                              (GLsizei)region.w, 1, fm->format, fm->type,
                              (const void *)(uintptr_t)(srcOffset + (uint64_t)r * rowPitch));
        }
    }
    glf.BindTexture(GL_TEXTURE_2D, 0);
    glf.BindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    g_gl.counts.copies++;
}

void rhi_cmd_copy_texture(RhiCommandList cl, RhiTexture src, RhiRect srcRegion, RhiTexture dst,
                          int32_t dstX, int32_t dstY)
{
    static const char what[] = "rhi_cmd_copy_texture";
    GlCmdList *c = gl_cmd(cl);
    GlTexture *st = gl_get_texture(src);
    GlTexture *dt = gl_get_texture(dst);
    if (!c || !st || !dt) {
        return;
    }
    if (st->samples > 1u || dt->samples > 1u) {
        gl_copy_refused(what, "a multisampled texture is not copied (resolve it)");
        return;
    }
    const RhiRect dr = {dstX, dstY, srcRegion.w, srcRegion.h};
    if (!gl_region_fits(&srcRegion, st->width, st->height) ||
        !gl_region_fits(&dr, dt->width, dt->height)) {
        gl_copy_refused(what, "a region is outside its texture");
        return;
    }
    /* the uploads' rename (gl_tex_rename): a read of the source and a GPU
       write of the destination in this picture */
    st->esReadFrame = g_gl.frameIndex + 1u;
    dt->esWriteFrame = g_gl.frameIndex + 1u;
    gl_read_order(st, what);
    /* depth and stencil together for a depth-stencil format */
    glf.CopyImageSubData(st->name, st->target, 0, srcRegion.x, srcRegion.y, 0, dt->name, dt->target,
                         0, dstX, dstY, 0, (GLsizei)srcRegion.w, (GLsizei)srcRegion.h, 1);
    g_gl.counts.copies++;
}

/* Through the texture's cached framebuffer (its colour at attachment 0 and
 * read buffer, or its depth alone) into the buffer bound as
 * GL_PIXEL_PACK_BUFFER (glReadPixels), rows rowPitch bytes apart; the depth
 * aspect as 32-bit floats; integer formats as integers.  No memory barrier
 * after it, also into a buffer the shaders read (the VU pre-pass's record,
 * read as a storage buffer by the next draws): glReadPixels is not a shader
 * write, and OpenGL orders a GL command's buffer writes before the commands
 * after it; glMemoryBarrier is for the writes of shaders (image stores,
 * buffer variables, atomic counters: the glMemoryBarrier reference page).
 * A source the shaders wrote as a storage image took its barrier at its
 * RHI_STATE_STORAGE transition (rhi_cmd_barrier). */
static void gl_copy_texture_to_buffer_body(RhiCommandList cl, RhiTexture src, RhiViewAspect aspect,
                                           RhiRect region, RhiBuffer dst, uint64_t dstOffset,
                                           uint32_t rowPitch)
{
    static const char what[] = "rhi_cmd_copy_texture_to_buffer";
    GlCmdList *c = gl_cmd(cl);
    GlTexture *t = gl_get_texture(src);
    GlBuffer *db = gl_get_buffer(dst);
    if (!c || !t || !db) {
        return;
    }
    const GlFormat *fm = gl_format(t->format);
    if (db->memory == RHI_MEM_UPLOAD || t->samples > 1u || fm->block ||
        (aspect == RHI_ASPECT_DEPTH && !fm->depth)) {
        gl_copy_refused(what, "not a single-sampled texture into a device or readback buffer");
        return;
    }
    if (!gl_region_fits(&region, t->width, t->height)) {
        gl_copy_refused(what, "the region is outside the texture");
        return;
    }
    gl_read_order(t, what);
    const uint32_t texel = fm->depth ? 4u : fm->texelBytes;
    const GLenum format = fm->depth ? GL_DEPTH_COMPONENT : fm->format;
    const GLenum type = fm->depth ? GL_FLOAT : fm->type;
    const uint64_t rowBytes = (uint64_t)region.w * texel;
    if (rowPitch < rowBytes || dstOffset > db->size ||
        (uint64_t)rowPitch * (region.h - 1u) + rowBytes > db->size - dstOffset) {
        gl_copy_refused(what, "the rows are outside the buffer");
        return;
    }
    GlTexture *const one[1] = {t};
    if (gl_profile_es()) {
        if (gl_es_copy_to_buffer(what, t, region, db, dstOffset, rowPitch)) {
            g_gl.counts.copies++;
            if (g_gl.esPackBarrier) {
                glf.MemoryBarrier(GL_ALL_BARRIER_BITS); /* gl_es_read.c's record copy test */
            }
            /* a vertex texture of the buffer is stale there (gl_es_fall.c) */
            gl_es_fall_wrote(db, dstOffset,
                             dstOffset + (uint64_t)rowPitch * (region.h - 1u) + rowBytes);
        }
        glf.BindFramebuffer(GL_FRAMEBUFFER, 0);
        return;
    }
    const GLuint fbo = fm->depth
                           ? gl_fbo_get(NULL, 0, t, t->width, t->height, what, "nothing copied")
                           : gl_fbo_get(one, 1, NULL, t->width, t->height, what, "nothing copied");
    if (!fbo) {
        gl_copy_refused(what, "the texture cannot be read through a framebuffer");
    } else {
        glf.BindBuffer(GL_PIXEL_PACK_BUFFER, db->name);
        if (rowPitch % texel == 0) {
            glf.PixelStorei(GL_PACK_ROW_LENGTH, (GLint)(rowPitch / texel));
            glf.ReadPixels(region.x, region.y, (GLsizei)region.w, (GLsizei)region.h, format, type,
                           (void *)(uintptr_t)dstOffset);
            glf.PixelStorei(GL_PACK_ROW_LENGTH, 0);
        } else {
            for (uint32_t r = 0; r < region.h; r++) {
                glf.ReadPixels(region.x, region.y + (GLint)r, (GLsizei)region.w, 1, format, type,
                               (void *)(uintptr_t)(dstOffset + (uint64_t)r * rowPitch));
            }
        }
        glf.BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        g_gl.counts.copies++;
    }
    glf.BindFramebuffer(GL_FRAMEBUFFER, 0);
}

/* A multisampled RGBA8 texture into a single-sampled one of its size:
 * glBlitFramebuffer from the source's cached framebuffer to the
 * destination's (gl_fbo_get), the scissor test off for it (each pixel the
 * mean of its samples). */
void rhi_cmd_resolve_color(RhiCommandList cl, RhiTexture src, RhiTexture dst)
{
    GlCmdList *c = gl_cmd(cl);
    GlTexture *st = gl_get_texture(src);
    GlTexture *dt = gl_get_texture(dst);
    if (!c || !st || !dt) {
        return;
    }
    const GlFormat *fm = gl_format(st->format);
    if (st->samples <= 1u || dt->samples > 1u || st->width != dt->width ||
        st->height != dt->height || st->format != dt->format || fm->depth || fm->integer) {
        gl_copy_refused("rhi_cmd_resolve_color",
                        "needs a multisampled colour texture and a single-sampled one of its size "
                        "and format");
        return;
    }
    static const char what[] = "rhi_cmd_resolve_color";
    GlTexture *const from[1] = {st};
    GlTexture *const to[1] = {dt};
    /* each framebuffer holds its texture at attachment 0, the read and draw
       buffer (gl_fbo_get) */
    const GLuint srcFbo =
        gl_fbo_get(from, 1, NULL, st->width, st->height, what, "nothing resolved");
    const GLuint dstFbo =
        srcFbo ? gl_fbo_get(to, 1, NULL, dt->width, dt->height, what, "nothing resolved") : 0u;
    if (srcFbo && dstFbo) {
        glf.BindFramebuffer(GL_READ_FRAMEBUFFER, srcFbo);
        glf.BindFramebuffer(GL_DRAW_FRAMEBUFFER, dstFbo);
        glf.Disable(GL_SCISSOR_TEST);
        glf.BlitFramebuffer(0, 0, (GLint)st->width, (GLint)st->height, 0, 0, (GLint)dt->width,
                            (GLint)dt->height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glf.Enable(GL_SCISSOR_TEST);
        g_gl.counts.copies++;
    } else {
        gl_copy_refused(what, "a texture cannot be used through a framebuffer");
    }
    glf.BindFramebuffer(GL_FRAMEBUFFER, 0);
}

/* rhi.h rhi_cmd_buffer_store_begin / _end: where the vertex shaders store
 * (RhiLimits.vertexStores: OpenGL ES with the blocks, gl_device.c
 * gl_es_vertex_stores) a glMemoryBarrier each.  _begin: the storage bit, so
 * the record passes' stores come after the stores of earlier passes into
 * the buffer (reads and copies are ordered by OpenGL itself: the
 * glMemoryBarrier reference page orders the incoherent writes of shaders
 * only).  _end: the bits of every read rhi.h names (vertex, index, uniform,
 * storage, copy, and the buffer as a texture's source), so the main draws
 * see the record.  Nothing and false on desktop OpenGL this release: the
 * renderer draws the VU record into render targets there */
bool rhi_cmd_buffer_store_begin(RhiCommandList cl, RhiBuffer buf)
{
    (void)cl;
    if (!g_gl.limits.vertexStores || !gl_get_buffer(buf)) {
        return false;
    }
    glf.MemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
    return true;
}

bool rhi_cmd_buffer_store_end(RhiCommandList cl, RhiBuffer buf)
{
    (void)cl;
    if (!g_gl.limits.vertexStores || !gl_get_buffer(buf)) {
        return false;
    }
    glf.MemoryBarrier(gl_store_end_bits());
    return true;
}

/* rhi.h rhi_cmd_buffer_compute_begin / _end, rhi_cmd_dispatch: no compute
 * stores on OpenGL this release (RhiLimits.computeStores false; GL 4.3 compute and glMemoryBarrier are later work), so
 * the renderer never dispatches here: the bracket refuses and a dispatch
 * is a no-op, said once */
bool rhi_cmd_buffer_compute_begin(RhiCommandList cl, RhiBuffer buf)
{
    (void)cl;
    (void)buf;
    return false;
}

bool rhi_cmd_buffer_compute_end(RhiCommandList cl, RhiBuffer buf)
{
    (void)cl;
    (void)buf;
    return false;
}

void rhi_cmd_dispatch(RhiCommandList cl, uint32_t gx, uint32_t gy, uint32_t gz)
{
    static bool s_said;
    (void)cl;
    if (!s_said) {
        s_said = true;
        GL_LOG("rhi_cmd_dispatch: no compute dispatches on OpenGL in this release (%u x %u x %u "
               "groups not recorded)",
               gx, gy, gz);
    }
}

/* ---------------------------------------------------------- OpenGL ES
 * gl_internal.h gl_cmd_backend_draw */
void gl_cmd_backend_draw(void)
{
    GlRaster w;
    gl_default_raster(&w);
    gl_apply_raster(&w);
    if (s.discard) {
        glf.Disable(GL_RASTERIZER_DISCARD);
        s.discard = false;
    }
    s.ppo = s.vao = GL_UNKNOWN_NAME;
    if (s.active) {
        s.active->viewportSet = s.active->scissorSet = false;
        s.active->vbVao = 0; /* the buffers are bound into the pipeline's VAO again */
    }
}

bool gl_cmd_warm_draw(uint32_t pipelineId, GLuint fbo, uint32_t w, uint32_t h, GLuint zeros,
                      GLuint sink, uint32_t bytes)
{
    const GlPipeline *p = d3dp_pool_get(&g_gl.pipelines, pipelineId);
    if (!p || !fbo) {
        glf.BindFramebuffer(GL_FRAMEBUFFER, 0);
        gl_forget_bindings(); /* what the caller bound: an open list binds its own again */
        return false;
    }
    const RhiStats counts = g_gl.counts; /* no draw of a picture: not counted */
    if (p->colorCount > 1u) {
        gl_host_blend_reset();
    }
    GlCmdList c;
    memset(&c, 0, sizeof(c));
    c.recording = c.inPass = true;
    c.passFbo = fbo;
    c.pipeline = pipelineId;
    c.vbDirty = 0xFFFFFFFFu;
    if (p->colorCount) {
        c.blendWant = gl_blend_dyn(&p->blend[0], p->colorFormats[0]);
    }
    c.depthWant = gl_depth_dyn(p->depthStencil.depthTest, p->depthStencil.depthWrite,
                               p->depthStencil.depthCompare);
    for (uint32_t b = 0; b < RHI_MAX_VERTEX_ATTRS; b++) {
        c.vbName[b] = zeros;
    }
    gl_forget_bindings();
    glf.BindFramebuffer(GL_FRAMEBUFFER, fbo);
    const RhiViewport vp = {0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f};
    const RhiRect sc = {0, 0, w, h};
    gl_apply_viewport(&vp);
    gl_apply_scissor(&sc);
    const uint32_t written = gl_bind_point(RHI_BIND_STORAGE_BUFFER_RW, 6u); /* the record */
    for (uint32_t i = 0; i < GL_UNIT_STORAGE_BASE; i++) {
        glf.BindBufferRange(GL_UNIFORM_BUFFER, i, zeros, 0, (GLsizeiptr)bytes);
    }
    for (uint32_t i = 0; i < 7u; i++) {
        const uint32_t pt = gl_bind_point(RHI_BIND_STORAGE_BUFFER, i);
        if (pt != GL_BIND_POINT_NONE && pt != written) {
            glf.BindBufferRange(GL_SHADER_STORAGE_BUFFER, pt, zeros, 0, (GLsizeiptr)bytes);
        }
    }
    if (written != GL_BIND_POINT_NONE) {
        glf.BindBufferRange(GL_SHADER_STORAGE_BUFFER, written, sink, 0, (GLsizeiptr)bytes);
    }
    const bool drawn = gl_flush(&c, false) != NULL;
    if (drawn) {
        glf.DrawArrays(p->mode, 0, 3);
    }
    if (s.discard) {
        glf.Disable(GL_RASTERIZER_DISCARD);
        s.discard = false;
    }
    /* the open list's own bindings come back at its next command */
    glf.BindFramebuffer(GL_FRAMEBUFFER, 0);
    gl_forget_bindings();
    g_gl.counts = counts;
    return drawn;
}

/* A BGRA8 upload on OpenGL ES (stored as RGBA8): the rows from the upload
 * buffer's mapping, swapped (gl_es_pixels.h), handed over from client
 * memory; the first one logged.  A source the CPU cannot read (a device
 * buffer) is refused. */
static void gl_es_upload_bgra(const char *what, const GlBuffer *sb, uint64_t srcOffset,
                              uint32_t rowPitch, const GlTexture *t, uint32_t mip, RhiRect region)
{
    static bool s_said;
    if (!sb->mapped) {
        gl_copy_refused(what, "a BGRA8 upload on OpenGL ES needs an upload buffer (swapped on "
                              "the CPU)");
        return;
    }
    const size_t tight = (size_t)region.w * 4u;
    uint8_t *rgba = malloc(tight * region.h);
    if (!rgba) {
        gl_copy_refused(what, "no memory for the BGRA8 swap");
        return;
    }
    gl_es_pix_swap_rb((const uint8_t *)sb->mapped + srcOffset, rowPitch, region.w, region.h, rgba,
                      tight);
    if (!s_said) {
        s_said = true;
        GL_LOG("OpenGL ES: BGRA8 uploads swapped to RGBA on the CPU (the first: %ux%u)", region.w,
               region.h);
    }
    glf.BindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glf.ActiveTexture(GL_TEXTURE0); /* the scratch unit */
    glf.BindTexture(GL_TEXTURE_2D, t->name);
    glf.TexSubImage2D(GL_TEXTURE_2D, (GLint)mip, region.x, region.y, (GLsizei)region.w,
                      (GLsizei)region.h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glf.BindTexture(GL_TEXTURE_2D, 0);
    free(rgba);
    g_gl.counts.copies++;
}

/* rhi_cmd_copy_texture_to_buffer on OpenGL ES: depth by GL_NV_read_depth or
 * the backend's draw (gl_es_read.c), colour tight or wide and narrowed */
static bool gl_es_copy_to_buffer(const char *what, GlTexture *t, RhiRect region, const GlBuffer *db,
                                 uint64_t dstOffset, uint32_t rowPitch)
{
    const GlFormat *fm = gl_format(t->format);
    /* the depth into a read-back buffer: a compute dispatch too, no draw
       and no glReadPixels (gl_es_readcopy.c, the depth copies) */
    if (fm->depth && gl_es_read_copy_depth(t, region, db, dstOffset, rowPitch)) {
        t->esReadFrame = g_gl.frameIndex + 1u;
        return true;
    }
    if (fm->depth && !g_gl.hasReadDepth) {
        gl_ds_mode_depth(t); /* the stencil mode a draw left (gl_cmd.c gl_ds_mode) */
        if (!gl_es_depth_draw(t->name, t->width, t->height)) {
            return gl_copy_refused(what, "the depth could not be drawn for the read");
        }
        glf.BindBuffer(GL_PIXEL_PACK_BUFFER, db->name);
        if (rowPitch % 4u == 0) {
            glf.PixelStorei(GL_PACK_ROW_LENGTH, (GLint)(rowPitch / 4u));
            glf.ReadPixels(region.x, region.y, (GLsizei)region.w, (GLsizei)region.h, GL_RGBA,
                           GL_UNSIGNED_BYTE, (void *)(uintptr_t)dstOffset);
            glf.PixelStorei(GL_PACK_ROW_LENGTH, 0);
        } else {
            for (uint32_t r = 0; r < region.h; r++) {
                glf.ReadPixels(region.x, region.y + (GLint)r, (GLsizei)region.w, 1, GL_RGBA,
                               GL_UNSIGNED_BYTE,
                               (void *)(uintptr_t)(dstOffset + (uint64_t)r * rowPitch));
            }
        }
        glf.BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        glf.BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        return true;
    }
    /* RGBA8 into a read-back buffer: a compute dispatch, nothing on the CPU
       waits for it (gl_es_readcopy.c); the texture read by this picture's
       GPU work, as a draw's sampling (gl_tex_rename) */
    if (!fm->depth && gl_es_read_copy(t, region, db, dstOffset, rowPitch)) {
        t->esReadFrame = g_gl.frameIndex + 1u;
        return true;
    }
    GlTexture *const one[1] = {t};
    const GLuint fbo = fm->depth
                           ? gl_fbo_get(NULL, 0, t, t->width, t->height, what, "nothing copied")
                           : gl_fbo_get(one, 1, NULL, t->width, t->height, what, "nothing copied");
    if (!fbo) {
        return gl_copy_refused(what, "the texture cannot be read through a framebuffer");
    }
    if (fm->depth) {
        /* GL_NV_read_depth: the floats as on desktop */
        glf.BindBuffer(GL_PIXEL_PACK_BUFFER, db->name);
        if (rowPitch % 4u == 0) {
            glf.PixelStorei(GL_PACK_ROW_LENGTH, (GLint)(rowPitch / 4u));
            glf.ReadPixels(region.x, region.y, (GLsizei)region.w, (GLsizei)region.h,
                           GL_DEPTH_COMPONENT, GL_FLOAT, (void *)(uintptr_t)dstOffset);
            glf.PixelStorei(GL_PACK_ROW_LENGTH, 0);
        } else {
            for (uint32_t r = 0; r < region.h; r++) {
                glf.ReadPixels(region.x, region.y + (GLint)r, (GLsizei)region.w, 1,
                               GL_DEPTH_COMPONENT, GL_FLOAT,
                               (void *)(uintptr_t)(dstOffset + (uint64_t)r * rowPitch));
            }
        }
        glf.BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        return true;
    }
    return gl_es_read_colour_to_buffer(t->format, region.x, region.y, region.w, region.h, db->name,
                                       dstOffset, rowPitch);
}

/* OpenGL ES (the Adreno 640's first run: picture self-tests that pass on
 * Vulkan and on llvmpipe's OpenGL ES failed with the reference draw's
 * colour kept and its alpha written): at the first draw of each pipeline
 * with each blend form (gl_es_audit_due: the blend is dynamic state), after
 * its state is applied, draw buffer 0's blend enable, factors, equations
 * and write mask, the bound program pipeline and the plain program read
 * back with glGetIntegerv and compared with what the backend set (the
 * shadow, s.raster) and bound (p->ppo, no plain program).  Once a form
 * (a handful of state reads: no GPU work); the first GL_ES_AUDIT_LINES
 * differences each get a line, and a summary line follows every
 * GL_ES_AUDIT_SUMMARY forms checked (and the GL_ES_AUDIT_FIRST-th) */
#define GL_ES_AUDIT_LINES 8u
#define GL_ES_AUDIT_SUMMARY 256u
#define GL_ES_AUDIT_FIRST 32u

static uint32_t s_auditChecked, s_auditDiffer;
static void gl_es_audit_dual_note(const GlPipeline *p, const GlRaster *h, const GLint v[12],
                                  bool same);

static void gl_es_state_audit(const GlCmdList *c, GlPipeline *p)
{
    (void)c;
    p->audited = true;
    if (!s.rasterValid) {
        return;
    }
    const GlRaster *h = &s.raster;
    GLint v[12];
    memset(v, 0, sizeof(v));
    glf.GetIntegerv(GL_BLEND, &v[0]);
    glf.GetIntegerv(GL_BLEND_SRC_RGB, &v[1]);
    glf.GetIntegerv(GL_BLEND_DST_RGB, &v[2]);
    glf.GetIntegerv(GL_BLEND_SRC_ALPHA, &v[3]);
    glf.GetIntegerv(GL_BLEND_DST_ALPHA, &v[4]);
    glf.GetIntegerv(GL_BLEND_EQUATION_RGB, &v[5]);
    glf.GetIntegerv(GL_BLEND_EQUATION_ALPHA, &v[6]);
    glf.GetIntegerv(GL_COLOR_WRITEMASK, &v[7]); /* four values: v[7..10] */
    GLint ppo = 0, prog = 0;
    glf.GetIntegerv(GL_PROGRAM_PIPELINE_BINDING, &ppo);
    glf.GetIntegerv(GL_CURRENT_PROGRAM, &prog);
    const uint8_t mask =
        (uint8_t)((v[7] ? 1u : 0u) | (v[8] ? 2u : 0u) | (v[9] ? 4u : 0u) | (v[10] ? 8u : 0u));
    s_auditChecked++;
    const bool same = (v[0] != 0) == h->blend[0] &&
                      (!h->blend[0] || ((GLenum)v[1] == h->src[0] && (GLenum)v[2] == h->dst[0] &&
                                        (GLenum)v[3] == h->srcA[0] && (GLenum)v[4] == h->dstA[0] &&
                                        (GLenum)v[5] == h->eq[0] && (GLenum)v[6] == h->eqA[0])) &&
                      mask == h->mask[0] && (GLuint)ppo == p->ppo && prog == 0;
    if (!same) {
        s_auditDiffer++;
        if (s_auditDiffer <= GL_ES_AUDIT_LINES) {
            GL_LOG_DIRECT("state audit: a pipeline's first draw (program pipeline %u) differs from "
                          "what the backend set: blend %d (set %d), factors 0x%04x 0x%04x 0x%04x "
                          "0x%04x (set 0x%04x 0x%04x 0x%04x 0x%04x), equations 0x%04x 0x%04x "
                          "(set 0x%04x 0x%04x), write mask 0x%x (set 0x%x), program pipeline %d, "
                          "plain program %d",
                          p->ppo, v[0] != 0, (int)h->blend[0], (unsigned)v[1], (unsigned)v[2],
                          (unsigned)v[3], (unsigned)v[4], (unsigned)h->src[0], (unsigned)h->dst[0],
                          (unsigned)h->srcA[0], (unsigned)h->dstA[0], (unsigned)v[5],
                          (unsigned)v[6], (unsigned)h->eq[0], (unsigned)h->eqA[0], (unsigned)mask,
                          (unsigned)h->mask[0], (int)ppo, (int)prog);
        }
    }
    gl_es_audit_dual_note(p, h, v, same);
    if (s_auditChecked == GL_ES_AUDIT_FIRST || s_auditChecked % GL_ES_AUDIT_SUMMARY == 0u) {
        GL_LOG_DIRECT(
            "state audit: %u first draws of a pipeline and blend form checked, %u differed from what the "
            "backend set (blend, write mask, program)",
            s_auditChecked, s_auditDiffer);
    }
}

/* ---------------------------------------------- the pass's store ops
 * RHI_STORE_DONT_CARE: the attachment's contents after the pass are not
 * needed, so glInvalidateFramebuffer at the pass's end tells the driver
 * (a tile-based GPU then writes nothing of it back to memory; an
 * immediate-mode one ignores it).  A read-only depth is never invalidated
 * (the pass did not own it).  The tests' ICO_GL_FAKE_INVALIDATE=clear
 * clears each such attachment to a value no picture holds instead (colour
 * 1, 0, 1, 0.5 or the integer 0xDEAD, depth 0.123, stencil 0x5A), so a
 * contents read after a DONT_CARE store differs from the reference on
 * llvmpipe, whose invalidate keeps the bytes */
#define GL_STORE_DEPTH_BIT 0x100u
#define GL_STORE_STENCIL_BIT 0x200u

/* the first pass's line (the next phone run's proof that the store ops
   reach the driver) */
static bool s_storeNoted;

static void gl_store_note(uint32_t bits, bool cleared)
{
    if (s_storeNoted) {
        return;
    }
    s_storeNoted = true;
    GL_LOG_DIRECT("render pass stores: DONT_CARE attachments %s at the pass's end (the first: "
                  "colour bits 0x%x%s%s)",
                  cleared ? "cleared (ICO_GL_FAKE_INVALIDATE=clear, tests)"
                          : "invalidated (glInvalidateFramebuffer)",
                  bits & 0xFFu, (bits & GL_STORE_DEPTH_BIT) ? ", depth" : "",
                  (bits & GL_STORE_STENCIL_BIT) ? ", stencil" : "");
}

static uint32_t gl_pass_store_bits(const RhiRenderPassDesc *pass, bool depthWritable,
                                   bool hasStencil)
{
    uint32_t bits = 0;
    for (uint32_t i = 0; i < pass->colorCount && i < RHI_MAX_COLOR_TARGETS; i++) {
        bits |= pass->color[i].store == RHI_STORE_DONT_CARE ? 1u << i : 0u;
    }
    if (depthWritable) {
        bits |= pass->depth.store == RHI_STORE_DONT_CARE ? GL_STORE_DEPTH_BIT : 0u;
        bits |= hasStencil && pass->depth.stencilStore == RHI_STORE_DONT_CARE ? GL_STORE_STENCIL_BIT
                                                                              : 0u;
    }
    return bits;
}

static void gl_pass_store_end(GlCmdList *c)
{
    const bool clear = gl_env()->invalidate == 1;
    glf.BindFramebuffer(GL_FRAMEBUFFER, c->passFbo);
    if (clear) {
        gl_open_masks((1u << RHI_MAX_COLOR_TARGETS) - 1u, (c->storeGone & GL_STORE_DEPTH_BIT) != 0,
                      (c->storeGone & GL_STORE_STENCIL_BIT) != 0);
        glf.Disable(GL_SCISSOR_TEST);
        static const GLfloat kColour[4] = {1.0f, 0.0f, 1.0f, 0.5f};
        static const GLuint kWord[4] = {0xDEADu, 0xDEADu, 0xDEADu, 0xDEADu};
        for (uint32_t i = 0; i < RHI_MAX_COLOR_TARGETS; i++) {
            if (!(c->storeGone & (1u << i))) {
                continue;
            }
            if (c->storeInt & (1u << i)) {
                glf.ClearBufferuiv(GL_COLOR, (GLint)i, kWord);
            } else {
                glf.ClearBufferfv(GL_COLOR, (GLint)i, kColour);
            }
        }
        const GLfloat z = 0.123f;
        const GLint st = 0x5A;
        if (c->storeGone & GL_STORE_DEPTH_BIT) {
            glf.ClearBufferfv(GL_DEPTH, 0, &z);
        }
        if (c->storeGone & GL_STORE_STENCIL_BIT) {
            glf.ClearBufferiv(GL_STENCIL, 0, &st);
        }
        glf.Enable(GL_SCISSOR_TEST); /* the device's state (gl_defaults) */
        gl_store_note(c->storeGone, true);
        return;
    }
    GLenum gone[RHI_MAX_COLOR_TARGETS + 2];
    GLsizei n = 0;
    for (uint32_t i = 0; i < RHI_MAX_COLOR_TARGETS; i++) {
        if (c->storeGone & (1u << i)) {
            gone[n++] = GL_COLOR_ATTACHMENT0 + i;
        }
    }
    const bool d = (c->storeGone & GL_STORE_DEPTH_BIT) != 0;
    const bool st = (c->storeGone & GL_STORE_STENCIL_BIT) != 0;
    if (d && st) {
        gone[n++] = GL_DEPTH_STENCIL_ATTACHMENT;
    } else if (d) {
        gone[n++] = GL_DEPTH_ATTACHMENT;
    } else if (st) {
        gone[n++] = GL_STENCIL_ATTACHMENT;
    }
    if (n) {
        glf.InvalidateFramebuffer(GL_FRAMEBUFFER, n, gone);
        gl_store_note(c->storeGone, false);
        gl_passes_gone((uint32_t)n);
    }
}

/* OpenGL ES's state audit is due at the first draw of each pipeline with
 * each blend state of draw buffer 0 (enable, factors, equations, write
 * mask): the blend is dynamic state, so one pipeline (sprite_ps's) draws
 * the LERP, the PABE and the FIX forms; the first form alone was checked
 * before.  Up to GL_ES_AUDIT_KEYS forms a run, then each pipeline's first
 * draw alone */
#define GL_ES_AUDIT_KEYS 2048u

static bool gl_es_audit_due(GlPipeline *p)
{
    static uint64_t keys[GL_ES_AUDIT_KEYS];
    static uint32_t nKeys;
    if (!s.rasterValid) {
        return !p->audited;
    }
    const GlRaster *h = &s.raster;
    const bool dual = h->blend[0] && (gl_dual_factor(h->src[0]) || gl_dual_factor(h->dst[0]) ||
                                      gl_dual_factor(h->srcA[0]) || gl_dual_factor(h->dstA[0]));
    const uint8_t before = p->blendSeen;
    p->blendSeen |= dual ? 2u : 1u;
    p->blendBefore = before;
    uint64_t k = 1469598103934665603ull;
    const uint64_t parts[9] = {p->ppo,     h->blend[0], h->src[0], h->dst[0], h->srcA[0],
                               h->dstA[0], h->eq[0],    h->eqA[0], h->mask[0]};
    for (int i = 0; i < 9; i++) {
        k = (k ^ parts[i]) * 1099511628211ull;
    }
    k |= 1u; /* never 0, the empty slot */
    for (uint32_t i = 0; i < nKeys; i++) {
        if (keys[i] == k) {
            return false;
        }
    }
    if (nKeys == GL_ES_AUDIT_KEYS) {
        return !p->audited;
    }
    keys[nKeys++] = k;
    return true;
}

/* a blend state that reads the second source (SRC1): its first draw's
 * state as read back, a line each for the first GL_ES_AUDIT_DUAL (the
 * flat self-test's LERP, PABE and FIX bands among them), so a device's
 * wrong band says whether its GL state was the one set */
#define GL_ES_AUDIT_DUAL 96u

static void gl_es_audit_dual_note(const GlPipeline *p, const GlRaster *h, const GLint v[12],
                                  bool same)
{
    static uint32_t said;
    const GLenum f[4] = {h->src[0], h->dst[0], h->srcA[0], h->dstA[0]};
    bool dual = false;
    for (int i = 0; i < 4; i++) {
        dual = dual || gl_dual_factor(f[i]);
    }
    if (!h->blend[0] || !dual || said >= GL_ES_AUDIT_DUAL) {
        return;
    }
    said++;
    GL_LOG_DIRECT(
        "state audit: a dual-source blend's first draw (program pipeline %u, form %u of "
        "%u written): read back blend %d, factors 0x%04x 0x%04x 0x%04x 0x%04x, "
        "equations 0x%04x 0x%04x, write mask 0x%x: %s; the pipeline drew %s before; its "
        "fragment module %s, its pass %s a depth",
        p->ppo, said, GL_ES_AUDIT_DUAL, v[0] != 0, (unsigned)v[1], (unsigned)v[2], (unsigned)v[3],
        (unsigned)v[4], (unsigned)v[5], (unsigned)v[6],
        (unsigned)((v[7] ? 1u : 0u) | (v[8] ? 2u : 0u) | (v[9] ? 4u : 0u) | (v[10] ? 8u : 0u)),
        same ? "as set" : "DIFFERS from what the backend set (the line above)",
        (p->blendBefore & 1u)   ? "without the second source"
        : (p->blendBefore & 2u) ? "only with the second source"
                                : "nothing",
        p->fsName[0] ? p->fsName : "?", p->depthFormat != RHI_FMT_UNKNOWN ? "with" : "without");
}

/* ------------------------------------------ OpenGL ES's GL calls by class
 * The render thread's 110 ms a picture on the Adreno 640 (rc6) against a
 * GPU span of 117 ms: where its time goes, by the class of GL call, each
 * timed around the call (two clock reads, OpenGL ES only), the fence waits
 * and the swap from the RhiStats sums.  A line every 10 s from the present:
 *   GL calls on the render thread, a picture's mean over N pictures in
 *   10.0 s: draws C (T ms), binds C (T ms), uploads C (T ms), read-backs C
 *   (T ms), queries C (T ms), fence waits C (T ms), swap C (T ms); the rest
 *   of the walk outside them is the renderer's own CPU */
static struct {
    uint64_t n[GL_CALL_COUNT], ns[GL_CALL_COUNT];
    uint64_t since, pictures, waits0, waitNs0, swaps0, swapNs0;
    /* the uploads apart: [0] buffer to buffer, [1] buffer to texture */
    uint64_t upN[2], upBytes[2], upNs[2];
    uint64_t worstNs, worstBytes;
    /* render passes (gl_passes_count): begun, attachments loaded (kept:
       no clear, no invalidate: a tiler's restore) and their bytes, cleared,
       invalidated at the start and at the end; timestamps and uploads made
       while a pass is open (a tiler's pass split), the framebuffer of the
       pass before begun again */
    uint64_t passes, loaded, loadedBytes, cleared, startGone, endGone, stampsIn, uploadsIn, again;
    GLuint lastFbo;
    bool inPass;
    uint32_t worstW, worstH;
    int worstKind;
    char worstName[32];

    /* buffer-to-texture uploads by texture name (the first GL_UP_NAMES
       names of the 10 s; the rest "other") */
    struct {
        char name[32];
        uint64_t n, ns;
    } byName[8];
} s_calls;

/* an upload's share of the 10 s line (OpenGL ES) */
static void gl_calls_upload(int kind, uint64_t t0, uint64_t bytes, uint32_t w, uint32_t h)
{
    if (!t0) {
        return;
    }
    const uint64_t ns = gl_now_ns() - t0;
    s_calls.upN[kind]++;
    s_calls.upBytes[kind] += bytes;
    s_calls.upNs[kind] += ns;
    if (ns > s_calls.worstNs) {
        s_calls.worstNs = ns;
        s_calls.worstBytes = bytes;
        s_calls.worstW = w;
        s_calls.worstH = h;
        s_calls.worstKind = kind;
    }
}

uint64_t gl_calls_begin(void)
{
    return gl_profile_es() ? gl_now_ns() : 0u;
}

void gl_calls_end(int cls, uint64_t t0)
{
    if (t0 && cls >= 0 && cls < GL_CALL_COUNT) {
        s_calls.n[cls]++;
        s_calls.ns[cls] += gl_now_ns() - t0;
    }
}

void gl_calls_picture(void)
{
    if (!gl_profile_es()) {
        return;
    }
    const uint64_t now = gl_now_ns();
    if (!s_calls.since) {
        memset(&s_calls, 0, sizeof(s_calls));
        s_calls.since = now;
        s_calls.waits0 = g_gl.fenceWaits;
        s_calls.waitNs0 = g_gl.fenceWaitNs;
        s_calls.swaps0 = g_gl.presents;
        s_calls.swapNs0 = g_gl.presentNs;
        return;
    }
    s_calls.pictures++;
    s_calls.inPass = false;
    /* the tests' ICO_GL_FAKE_CALLS_MS: a shorter period than 10 s (0: a
       line at every picture) */
    const uint64_t periodNs = gl_env()->callsNs;
    if (now - s_calls.since < periodNs) {
        return;
    }
    const double pics = (double)s_calls.pictures;
    char part[GL_CALL_COUNT][48];
    for (int i = 0; i < GL_CALL_COUNT; i++) {
        snprintf(part[i], sizeof part[i], "%.1f (%.2f ms)", (double)s_calls.n[i] / pics,
                 (double)s_calls.ns[i] / 1e6 / pics);
    }
    GL_LOG(
        "GL calls on the render thread, a picture's mean over %llu pictures in %.1f s: draws %s, "
        "binds %s, uploads %s, read-backs %s, queries %s, fence waits %.1f (%.2f ms), swap "
        "%.1f (%.2f ms); the rest of a picture's walk is the renderer's own CPU",
        (unsigned long long)s_calls.pictures, (double)(now - s_calls.since) / 1e9,
        part[GL_CALL_DRAW], part[GL_CALL_BIND], part[GL_CALL_UPLOAD], part[GL_CALL_READ],
        part[GL_CALL_QUERY], (double)(g_gl.fenceWaits - s_calls.waits0) / pics,
        (double)(g_gl.fenceWaitNs - s_calls.waitNs0) / 1e6 / pics,
        (double)(g_gl.presents - s_calls.swaps0) / pics,
        (double)(g_gl.presentNs - s_calls.swapNs0) / 1e6 / pics);
    GL_LOG("GL calls' uploads apart, a picture's mean: buffer to buffer %.1f (%.1f KB, %.2f ms), "
           "buffer to texture %.1f (%.1f KB, %.2f ms); the slowest in the 10 s %.2f ms, %s of "
           "%.1f KB (%ux%u%s%s)",
           (double)s_calls.upN[0] / pics, (double)s_calls.upBytes[0] / 1024.0 / pics,
           (double)s_calls.upNs[0] / 1e6 / pics, (double)s_calls.upN[1] / pics,
           (double)s_calls.upBytes[1] / 1024.0 / pics, (double)s_calls.upNs[1] / 1e6 / pics,
           (double)s_calls.worstNs / 1e6, s_calls.worstKind ? "a texture region" : "a buffer range",
           (double)s_calls.worstBytes / 1024.0, s_calls.worstW, s_calls.worstH,
           s_calls.worstName[0] ? ", texture " : "", s_calls.worstName);
    gl_calls_names_line(pics);
    gl_es_read_names_line(pics); /* the read-backs by source texture (gl_es_readcopy.c) */
    gl_passes_line(pics);
    gl_guard_line(pics);
    gl_tex_rename_line(pics, "a picture's mean");
    gl_binds_line(pics);
    s_calls.since = 0; /* the next present starts the next 10 s */
}

void rhi_cmd_copy_buffer(RhiCommandList cl, RhiBuffer src, uint64_t srcOffset, RhiBuffer dst,
                         uint64_t dstOffset, uint64_t size)
{
    const uint64_t t = gl_calls_begin();
    gl_copy_buffer_body(cl, src, srcOffset, dst, dstOffset, size);
    gl_calls_upload(0, t, size, 0, 0);
    gl_calls_end(GL_CALL_UPLOAD, t);
}

void rhi_cmd_copy_buffer_to_texture(RhiCommandList cl, RhiBuffer src, uint64_t srcOffset,
                                    uint32_t rowPitch, RhiTexture dst, uint32_t mip, RhiRect region)
{
    const uint64_t t = gl_calls_begin();
    /* OpenGL ES: a texture an unfinished picture reads is written into a
       fresh one (gl_tex_rename), the rest of its texels copied on the GPU
       after the upload, where the driver would wait for that picture */
    const uint64_t tw = gl_now_ns();
    const GlTexRename rn = gl_tex_rename(src, srcOffset, rowPitch, dst, mip, region);
    gl_copy_buffer_to_texture_body(cl, src, srcOffset, rowPitch, dst, mip, region);
    gl_tex_rename_finish(dst, mip, region, rn, tw);
    gl_calls_upload_name(dst, t); /* before gl_calls_upload takes the slowest */
    gl_calls_upload(1, t, (uint64_t)rowPitch * region.h, region.w, region.h);
    s_calls.uploadsIn += s_calls.inPass ? 1u : 0u;
    gl_calls_end(GL_CALL_UPLOAD, t);
}

void rhi_cmd_copy_texture_to_buffer(RhiCommandList cl, RhiTexture src, RhiViewAspect aspect,
                                    RhiRect region, RhiBuffer dst, uint64_t dstOffset,
                                    uint32_t rowPitch)
{
    const uint64_t t = gl_calls_begin();
    const uint64_t c0 = gl_es_read_cpu0();
    gl_copy_texture_to_buffer_body(cl, src, aspect, region, dst, dstOffset, rowPitch);
    gl_es_read_note(src, t, c0, region.w, region.h); /* by source texture (gl_es_readcopy.c) */
    gl_calls_end(GL_CALL_READ, t);
}

/* ------------------------------------------- the render passes' counts
 * OpenGL ES (the Adreno 640's title at 117-175 ms of GPU work a picture
 * where Vulkan keeps the display's rate): what a tile-based GPU pays for
 * at a pass's edges.  A colour or depth attachment whose load is LOAD is
 * restored from memory into the tiles at the pass's start (no clear, no
 * glInvalidateFramebuffer tells the driver the contents may go); a
 * timestamp or an upload while a pass is open may make the driver end
 * the tiles' pass and begin it again (a store and a restore of every
 * attachment).  Counted a picture, printed in the 10 s line's third line */
static void gl_passes_count(const RhiRenderPassDesc *pass, GlTexture *const *colour,
                            const GlTexture *dt, bool readOnlyDepth, uint32_t invalidated,
                            GLuint fbo)
{
    if (!gl_profile_es() || !s_calls.since) {
        return;
    }
    s_calls.passes++;
    s_calls.startGone += invalidated;
    for (uint32_t i = 0; i < pass->colorCount; i++) {
        if (pass->color[i].load == RHI_LOAD_LOAD) {
            s_calls.loaded++;
            s_calls.loadedBytes += (uint64_t)colour[i]->width * colour[i]->height *
                                   gl_format(colour[i]->format)->texelBytes;
        } else if (pass->color[i].load == RHI_LOAD_CLEAR) {
            s_calls.cleared++;
        }
    }
    if (dt) {
        const bool kept = readOnlyDepth || pass->depth.depthLoad == RHI_LOAD_LOAD;
        if (kept) {
            s_calls.loaded++;
            s_calls.loadedBytes += (uint64_t)dt->width * dt->height * 4u;
        } else if (pass->depth.depthLoad == RHI_LOAD_CLEAR) {
            s_calls.cleared++;
        }
    }
    s_calls.again += fbo == s_calls.lastFbo ? 1u : 0u;
    s_calls.lastFbo = fbo;
    s_calls.inPass = true;
}

static void gl_passes_gone(uint32_t invalidated)
{
    s_calls.endGone += invalidated;
}

/* a pass's end (rhi_cmd_end_render_pass's wrapper) and a timestamp's
   (gl_device.c) */
void gl_passes_end(void)
{
    s_calls.inPass = false;
}

void gl_passes_stamp(void)
{
    s_calls.stampsIn += s_calls.inPass ? 1u : 0u;
}

static void gl_passes_line(double pics)
{
    GL_LOG("GL render passes, a picture's mean: %.1f begun (%.1f on the framebuffer of the pass "
           "before), %.1f attachments loaded (%.1f MB restored: no clear, no invalidate), %.1f "
           "cleared, %.1f invalidated at the start and %.1f at the end; while a pass is open: "
           "%.1f timestamps, %.1f texture uploads",
           (double)s_calls.passes / pics, (double)s_calls.again / pics,
           (double)s_calls.loaded / pics, (double)s_calls.loadedBytes / 1048576.0 / pics,
           (double)s_calls.cleared / pics, (double)s_calls.startGone / pics,
           (double)s_calls.endGone / pics, (double)s_calls.stampsIn / pics,
           (double)s_calls.uploadsIn / pics);
}

/* The tests' ICO_GL_FAKE_INVALIDATE=clear-loads: a pass's DONT_CARE loads
 * cleared to values no picture holds (the colour words 0xDEAD, the floats
 * magenta at half alpha; depth 0.123, stencil 0x5A) in place of
 * glInvalidateFramebuffer, as a tile-based GPU leaves an invalidated
 * attachment's pixels no draw of the pass writes (llvmpipe keeps them);
 * true when it cleared */
static bool gl_load_poison(const RhiRenderPassDesc *pass, GlTexture *const *colour,
                           const GlTexture *dt, bool readOnlyDepth)
{
    if (gl_env()->invalidate != 2) {
        return false;
    }
    static bool s_said;
    if (!s_said) {
        s_said = true;
        GL_LOG("render pass: DONT_CARE loads cleared to values no picture holds "
               "(ICO_GL_FAKE_INVALIDATE=clear-loads, tests)");
    }
    gl_open_masks((1u << RHI_MAX_COLOR_TARGETS) - 1u, dt != NULL, dt != NULL);
    glf.Disable(GL_SCISSOR_TEST);
    static const GLfloat kColour[4] = {1.0f, 0.0f, 1.0f, 0.5f};
    static const GLuint kWord[4] = {0xDEADu, 0xDEADu, 0xDEADu, 0xDEADu};
    for (uint32_t i = 0; i < pass->colorCount; i++) {
        if (pass->color[i].load != RHI_LOAD_DONT_CARE) {
            continue;
        }
        if (gl_format(colour[i]->format)->integer) {
            glf.ClearBufferuiv(GL_COLOR, (GLint)i, kWord);
        } else {
            glf.ClearBufferfv(GL_COLOR, (GLint)i, kColour);
        }
    }
    if (dt && !readOnlyDepth && pass->depth.depthLoad == RHI_LOAD_DONT_CARE) {
        const GLfloat z = 0.123f;
        glf.ClearBufferfv(GL_DEPTH, 0, &z);
    }
    glf.Enable(GL_SCISSOR_TEST); /* the device's state (gl_defaults) */
    return true;
}

/* a buffer-to-texture upload's time by its texture's name (the 10 s
   line's names; t0 from gl_calls_begin, 0 off OpenGL ES) */
static void gl_calls_upload_name(RhiTexture dst, uint64_t t0)
{
    const GlTexture *t = gl_get_texture(dst);
    if (!t0 || !t) {
        return;
    }
    const uint64_t ns = gl_now_ns() - t0;
    if (ns > s_calls.worstNs) {
        snprintf(s_calls.worstName, sizeof s_calls.worstName, "%s", t->debugName);
    }
    const size_t n = sizeof s_calls.byName / sizeof s_calls.byName[0];
    for (size_t i = 0; i < n; i++) {
        if (s_calls.byName[i].name[0] == '\0' || i == n - 1u ||
            strcmp(s_calls.byName[i].name, t->debugName) == 0) {
            if (s_calls.byName[i].name[0] == '\0') {
                snprintf(s_calls.byName[i].name, sizeof s_calls.byName[i].name, "%s",
                         i == n - 1u ? "other" : t->debugName);
            }
            s_calls.byName[i].n++;
            s_calls.byName[i].ns += ns;
            return;
        }
    }
}

static void gl_calls_names_line(double pics)
{
    char text[512] = "";
    size_t at = 0;
    const size_t n = sizeof s_calls.byName / sizeof s_calls.byName[0];
    for (size_t i = 0; i < n && s_calls.byName[i].name[0]; i++) {
        const int w = snprintf(text + at, sizeof text - at, "%s%s %.1f (%.2f ms)", at ? ", " : "",
                               s_calls.byName[i].name, (double)s_calls.byName[i].n / pics,
                               (double)s_calls.byName[i].ns / 1e6 / pics);
        if (w < 0 || (size_t)w >= sizeof text - at) {
            break;
        }
        at += (size_t)w;
    }
    GL_LOG("GL calls' uploads into textures by name, a picture's mean: %s", at ? text : "none");
}

/* OpenGL ES's uploads into textures, the form measured on the device (the
 * Adreno 640's title: 17 uploads a picture of 172 KB took 81 ms on the
 * render thread, the slowest a 32x32 region at 95 ms: a GL call that
 * waits for the GPU).  From the 120th present, GL_UP_TRIAL uploads that
 * can take either form (the source mapped, no block format; BGRA8 has its
 * own) alternate between the upload buffer as the pixel unpack buffer (the
 * form so far) and its mapped bytes handed over as client memory, each
 * timed (the tests' ICO_GL_FAKE_UPLOAD_TRIAL: the first present, and 8
 * uploads); then the form whose mean is under half the other's is kept for
 * the run, else the unpack buffer, and the line says which:
 *   texture uploads on OpenGL ES: from the upload buffer M ms, from client
 *   memory N ms a call (K of each, from present P): ... kept
 * True when this upload was made from client memory */
#define GL_UP_TRIAL 64u

/* An upload from the upload buffer that waited: the trial does not wait for
 * the 120th present.  Through a virtual graphics device (Mesa's virgl, on
 * the project's replica of ChromeOS's Linux with a Direct3D 12 host) each
 * glTexSubImage2D from a pixel unpack buffer was an exchange with the other
 * side, 12 to 68 ms a call whatever its size (4x4 texels: 26 ms), where the
 * same call from client memory took 0.14 ms: the logo's 23 uploads a
 * picture took 1566 ms and the game drew 0.6 pictures a second, so the
 * 120th present was minutes away.  GL_UP_WAITED_NS is far above a call that
 * only hands its bytes over (0.036 ms on the Adreno 640) and under every
 * wait seen. */
#define GL_UP_WAITED_NS 5000000u
static bool s_upWaited;

static void gl_es_upload_waited(uint64_t ns, const GlFormat *fm)
{
    /* only where the buffers keep copies (no GL_EXT_buffer_storage, as on
       that device): the devices whose trial has always begun at the 120th
       present keep it there */
    if (s_upWaited || ns < GL_UP_WAITED_NS || !gl_profile_es() || fm->block ||
        !(g_gl.esFall & GL_ES_FALL_BUFFER_COPIES)) {
        return;
    }
    s_upWaited = true;
    GL_LOG("texture uploads on OpenGL ES: one from the upload buffer took %.1f ms at present "
           "%llu (a call that waits, over %.0f ms), so the two forms are measured from here, "
           "not from the 120th present",
           (double)ns / 1e6, (unsigned long long)g_gl.presents, (double)GL_UP_WAITED_NS / 1e6);
}

static bool gl_es_upload_client(const GlBuffer *sb, uint64_t srcOffset, uint32_t rowPitch,
                                const GlTexture *t, const GlFormat *fm, uint32_t mip,
                                RhiRect region)
{
    static struct {
        uint32_t n[2];
        uint64_t ns[2];
        int chosen; /* -1 measuring, 0 unpack buffer, 1 client memory */
        uint64_t from;
    } u = {{0, 0}, {0, 0}, -1, 0};

    /* the tests' ICO_GL_FAKE_UPLOAD_TRIAL=<present>: the trial's first
       present (120 without it; at once after an upload that waited,
       gl_es_upload_waited) */
    const uint64_t first = s_upWaited && !gl_env()->uploadTrialSet ? 0u : gl_env()->uploadTrial;
    if (!gl_profile_es() || !sb->mapped || fm->block ||
        /* GL_ES_FALL_BUFFER_COPIES: the mapped bytes are the buffer's copy in
           memory, the bytes the unpack buffer was just sent */
        (g_gl.esFall &
         ~(unsigned)(GL_ES_FALL_BUFFER_TEX | GL_ES_FALL_RECORD_TEX | GL_ES_FALL_BUFFER_COPIES)) ||
        g_gl.presents < first || rowPitch % fm->texelBytes != 0 || u.chosen == 0) {
        return false;
    }
    int form = 1;
    if (u.chosen < 0) {
        u.from = u.from ? u.from : g_gl.presents;
        form = (int)((u.n[0] + u.n[1]) & 1u);
    }
    const uint64_t t0 = gl_now_ns();
    glf.ActiveTexture(GL_TEXTURE0); /* the scratch unit */
    glf.BindTexture(GL_TEXTURE_2D, t->name);
    glf.PixelStorei(GL_UNPACK_ROW_LENGTH, (GLint)(rowPitch / fm->texelBytes));
    if (form) {
        glf.BindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
        glf.TexSubImage2D(GL_TEXTURE_2D, (GLint)mip, region.x, region.y, (GLsizei)region.w,
                          (GLsizei)region.h, fm->format, fm->type,
                          (const uint8_t *)sb->mapped + srcOffset);
    } else {
        glf.BindBuffer(GL_PIXEL_UNPACK_BUFFER, sb->name);
        glf.TexSubImage2D(GL_TEXTURE_2D, (GLint)mip, region.x, region.y, (GLsizei)region.w,
                          (GLsizei)region.h, fm->format, fm->type,
                          (const void *)(uintptr_t)srcOffset);
        glf.BindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    }
    glf.PixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glf.BindTexture(GL_TEXTURE_2D, 0);
    if (u.chosen < 0) {
        u.n[form]++;
        u.ns[form] += gl_now_ns() - t0;
        if (u.n[0] + u.n[1] >= (gl_env()->uploadTrialSet ? 8u : GL_UP_TRIAL)) {
            const double m0 = (double)u.ns[0] / 1e6 / (double)u.n[0];
            const double m1 = (double)u.ns[1] / 1e6 / (double)u.n[1];
            u.chosen = m1 * 2.0 < m0 ? 1 : 0;
            GL_LOG("texture uploads on OpenGL ES: from the upload buffer %.3f ms, from client "
                   "memory %.3f ms a call (%u of each, from present %llu): %s kept",
                   m0, m1, u.n[0], (unsigned long long)u.from,
                   u.chosen ? "client memory (under half the other)" : "the upload buffer");
        }
    }
    return true;
}

/* ------------------------------------------------- the store draws' check
 * A noRaster pipeline's draws (the VU record's store passes: rhi.h
 * RhiPipelineDesc.noRaster), the first GL_STORE_DRAW_CHECKS of a run: the
 * GL error left before the draw (drained, so it is not taken for the
 * draw's), the error after it, the program pipeline's validation
 * (glValidateProgramPipeline, whose log names why a draw would fail with
 * GL_INVALID_OPERATION) and the storage points 0-3 (gl_es_bind.h: the
 * buffer, its offset and size) and the draw framebuffer and its status.  The Adreno 640 (OpenGL ES, rc11) logged one GL error
 * 0x0502 in the stores' start-up self-test, the first since its start, and
 * the stores drew nothing a picture could show; this line names the call.
 * After the first GL_STORE_DRAW_CHECKS only a draw whose error is not
 * GL_NO_ERROR is written, up to GL_STORE_DRAW_CHECKS more; the checks cost
 * a few queries a draw, so they end there.  Logged:
 *   store draw check N (vertex shader NAME, points, first F, count C, 1
 *   instance): GL error before none | 0x..., after none | 0x...; the program
 *   pipeline valid | not valid: LOG; storage points: 0 buffer B at O size S,
 *   ...; draw framebuffer F complete | status 0x... */
#define GL_STORE_DRAW_CHECKS 8u

static struct {
    uint32_t checked, errors;
} s_sdc;

static bool gl_store_draw_due(void)
{
    return s_sdc.checked < GL_STORE_DRAW_CHECKS || s_sdc.errors < GL_STORE_DRAW_CHECKS;
}

static GLenum gl_store_draw_before(const GlPipeline *p)
{
    (void)p;
    if (!gl_store_draw_due() || !glf.GetError) {
        return GL_NO_ERROR;
    }
    GLenum first = GL_NO_ERROR;
    for (int i = 0; i < 16; i++) {
        const GLenum e = glf.GetError();
        if (e == GL_NO_ERROR) {
            break;
        }
        first = first == GL_NO_ERROR ? e : first;
    }
    return first;
}

static void gl_store_draw_after(const GlPipeline *p, GLenum before, GLint first, GLsizei count,
                                GLsizei instances)
{
    if (!gl_store_draw_due() || !glf.GetError) {
        return;
    }
    const GLenum after = glf.GetError();
    for (int i = 0; i < 15 && after != GL_NO_ERROR; i++) {
        if (glf.GetError() == GL_NO_ERROR) {
            break;
        }
    }
    const bool bad = before != GL_NO_ERROR || after != GL_NO_ERROR;
    if (s_sdc.checked >= GL_STORE_DRAW_CHECKS && !bad) {
        return;
    }
    if (s_sdc.checked >= GL_STORE_DRAW_CHECKS) {
        s_sdc.errors++;
    }
    s_sdc.checked++;
    char valid[300] = "not asked (no entry point)";
    if (glf.ValidateProgramPipeline && glf.GetProgramPipelineiv) {
        glf.ValidateProgramPipeline(p->ppo);
        GLint ok = GL_FALSE;
        glf.GetProgramPipelineiv(p->ppo, GL_VALIDATE_STATUS, &ok);
        char log[240] = "";
        if (glf.GetProgramPipelineInfoLog) {
            glf.GetProgramPipelineInfoLog(p->ppo, (GLsizei)sizeof log, NULL, log);
        }
        for (char *q = log; *q; q++) {
            *q = *q == '\n' || *q == '\r' ? ' ' : *q;
        }
        snprintf(valid, sizeof valid, "%s%s%s", ok == GL_TRUE ? "valid" : "not valid",
                 log[0] ? ": " : "", log);
    }
    char points[200] = "not read";
    if (glf.GetIntegeri_v) {
        int n = 0;
        for (GLuint k = 0; k < 4u; k++) {
            GLint buf = 0, at = 0, size = 0;
            glf.GetIntegeri_v(GL_SHADER_STORAGE_BUFFER_BINDING, k, &buf);
            glf.GetIntegeri_v(GL_SHADER_STORAGE_BUFFER_START, k, &at);
            glf.GetIntegeri_v(GL_SHADER_STORAGE_BUFFER_SIZE, k, &size);
            n += snprintf(points + n, sizeof points - (size_t)n, "%s%u buffer %d at %d size %d",
                          k ? ", " : "", k, buf, at, size);
            if (n < 0 || n >= (int)sizeof points) {
                break;
            }
        }
    }
    const GLenum fb =
        glf.CheckFramebufferStatus ? glf.CheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) : 0u;
    GLint fbo = 0;
    glf.GetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &fbo);
    char fbs[24] = "complete";
    if (fb != GL_FRAMEBUFFER_COMPLETE) {
        snprintf(fbs, sizeof fbs, "status 0x%04x", (unsigned)fb);
    }
    (void)glf.GetError(); /* the queries' own, if any, not the next draw's */
    char eb[16] = "none", ea[16] = "none";
    if (before != GL_NO_ERROR) {
        snprintf(eb, sizeof eb, "0x%04x", (unsigned)before);
    }
    if (after != GL_NO_ERROR) {
        snprintf(ea, sizeof ea, "0x%04x", (unsigned)after);
    }
    GL_LOG("store draw check %u (vertex shader %s, %s, first %d, count %d, %d instance%s): GL "
           "error before %s, after %s; the program pipeline %s; storage points: %s; "
           "draw framebuffer %d %s",
           s_sdc.checked, p->vsName, p->mode == GL_POINTS ? "points" : "not points", (int)first,
           (int)count, (int)(instances > 1 ? instances : 1), instances > 1 ? "s" : "", eb, ea,
           valid, points, (int)fbo, fbs);
}

/* the tests' ICO_GL_FAKE_STORE_DRAW_DROP=1 (gl_store_draw_after's tests):
   true, with GL_INVALID_OPERATION raised (a program pipeline name never
   made bound, then the draw's bound again), for a noRaster draw to be
   left out */
static bool gl_store_draw_fake(const GlPipeline *p)
{
    static int s_on = -1;
    if (s_on < 0) {
        const char *e = getenv("ICO_GL_FAKE_STORE_DRAW_DROP");
        s_on = e != NULL && e[0] == '1';
    }
    if (s_on) {
        glf.BindProgramPipeline(0x7FFFFFF0u);
        glf.BindProgramPipeline(p->ppo);
    }
    return s_on != 0;
}

/* ------------------------------------------- the pipelines' first draw check
 * In a release candidate (ICO_RC_TOOLS), and under the tests'
 * ICO_GL_FAKE_VERSION_STRICT=1, every pipeline's program pipeline is
 * validated at its first draw (glValidateProgramPipeline: what a driver
 * would refuse its draws for, the Adreno 640's "shader version mismatch"
 * among them); the first GL_PIPE_CHECK_LINES not valid each get a line,
 * and a count every GL_PIPE_CHECK_SUMMARY pipelines:
 *   pipeline check: pipeline P (vertex V, versions 320/310): not valid: LOG
 *   pipeline check: N pipelines validated at their first draw, K not valid
 * ICO_GL_FAKE_VERSION_STRICT=1 also refuses every draw of a pipeline whose
 * stages' #version lines differ, with GL_INVALID_OPERATION raised, as that
 * driver does (Mesa draws it): its line
 *   pipeline check: pipeline P (vertex V, versions 320/310): refused
 *   (ICO_GL_FAKE_VERSION_STRICT: its stages' versions differ) */
#define GL_PIPE_CHECK_LINES 24u
#define GL_PIPE_CHECK_SUMMARY 128u

static int gl_pipe_strict(void)
{
    static int s_strict = -1;
    if (s_strict < 0) {
        const char *e = getenv("ICO_GL_FAKE_VERSION_STRICT");
        s_strict = e != NULL && e[0] == '1';
    }
    return s_strict;
}

static bool gl_pipe_first_check(GlPipeline *p)
{
    static uint32_t s_checked, s_invalid;
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
    const bool rc = true;
#else
    const bool rc = false;
#endif
    const bool strict = gl_pipe_strict() != 0;
    if (!rc && !strict) {
        return false;
    }
    const bool mixed = gl_profile_es() && p->esVsVer != p->esFsVer;
    if (!p->validated) {
        p->validated = true;
        s_checked++;
        GLint ok = GL_TRUE;
        char log[240] = "";
        if (glf.ValidateProgramPipeline && glf.GetProgramPipelineiv) {
            glf.ValidateProgramPipeline(p->ppo);
            glf.GetProgramPipelineiv(p->ppo, GL_VALIDATE_STATUS, &ok);
            if (ok != GL_TRUE && glf.GetProgramPipelineInfoLog) {
                glf.GetProgramPipelineInfoLog(p->ppo, (GLsizei)sizeof log, NULL, log);
            }
            for (char *q = log; *q; q++) {
                *q = *q == '\n' || *q == '\r' ? ' ' : *q;
            }
        }
        if (ok != GL_TRUE && s_invalid++ < GL_PIPE_CHECK_LINES) {
            GL_LOG("pipeline check: pipeline %u (vertex %s, versions %d/%d): not valid: %s",
                   (unsigned)p->ppo, p->vsName, p->esVsVer, p->esFsVer, log[0] ? log : "no log");
        }
        if (mixed && strict) {
            GL_LOG("pipeline check: pipeline %u (vertex %s, versions %d/%d): refused "
                   "(ICO_GL_FAKE_VERSION_STRICT: its stages' versions differ)",
                   (unsigned)p->ppo, p->vsName, p->esVsVer, p->esFsVer);
        }
        if (s_checked == 1u || s_checked % GL_PIPE_CHECK_SUMMARY == 0u) {
            GL_LOG("pipeline check: %u pipelines validated at their first draw, %u not valid",
                   s_checked, s_invalid);
        }
    }
    if (mixed && strict) {
        glf.BindProgramPipeline(0x7FFFFFF0u); /* GL_INVALID_OPERATION, as the driver */
        glf.BindProgramPipeline(p->ppo);
        return true;
    }
    return false;
}

/* ------------------------------------- OpenGL ES: uploads into a busy texture
 * The Adreno 640's title on OpenGL ES (rc13, rc14): the render thread's
 * 80-86 ms a picture held about 61 ms of uploads into the game's textures,
 * 3 a picture into a texture an earlier, unfinished picture samples at
 * 20.4 ms each (rc14's line), the other 14 at 0.036 ms: glTexSubImage2D
 * into a texture the GPU still reads waits there (the driver keeps no
 * copy).  None of them lands inside an open pass (rc14: "while a pass is
 * open: 0.0 texture uploads"): the uploads come before the picture's first
 * pass (rd_upload.c rd__upload_late), the order Vulkan records them in.
 * Vulkan records the copy behind a barrier and does not wait.  rc14's
 * fix in v1 refused all three as "form": at Enhanced the game's textures
 * carry mip levels (rd_upload.c texLevels), and v1 took one level only.
 *
 * Here such an upload goes into another storage of the texture, from a
 * pool of up to GL_TEX_POOL storages a texture (its first name and the
 * ones made here, each with the frame of its last use): one no unfinished
 * picture uses, made where there is none (glTexStorage2D at its first
 * need, the pool's storages kept until the texture is destroyed, so play
 * makes none once a texture has its storages).  The rectangle uploaded
 * first; then
 *   - one level: the rest of the old texels copied into it on the GPU
 *     (glCopyImageSubData, after the upload in the GPU's order and outside
 *     its rectangle);
 *   - levels (level 0 whole only, as rd_upload.c uploads a texture with
 *     levels): each level above 0 the caller uploads next clears it from
 *     the levels owed; the ones still owed at the next render pass's start
 *     or the texture's next bind are copied from the old storage on the GPU.
 * The bind groups take a texture's name at the bind (gl_tex_bound_name),
 * so every draw after the upload samples the new texels and every draw
 * before it the old ones: the same bytes as the upload in place.
 *
 * Busy: sampled (a bind) or written by a GPU copy in this picture, or in an
 * earlier one whose frame slot's fence has not signalled (glClientWaitSync
 * with no wait); a slot recycled is done.  Kept in place (each counted
 * apart, the window's first named with its size, format, levels and
 * region): a view, multisampled, a block format, a render target, depth or
 * storage, the backbuffer (form); a level above 0 or a part of a texture
 * with levels (levels); a region outside the texture or the buffer
 * (region); no glCopyImageSubData where a copy is owed (no copy); every
 * storage busy with the pool full (pool); GL refused a new storage
 * (refused); ICO_RHI_GL_TEX_RENAME=0 (switched off, a release candidate's
 * A/B).  The tests' ICO_GL_FAKE_TEX_BUSY=1 takes every texture used in the
 * frames in flight as busy; ICO_GL_FAKE_BUSY_WAIT_MS=<ms> makes each upload
 * kept in place into a busy texture wait that long (the device's wait).
 *
 * The line, every 10 s with the GL calls' (gl_calls_picture), and once at
 * the end with the counts since the last one:
 *   uploads into a texture an unfinished picture reads, a picture's mean:
 *   U uploads into textures, B of them busy (the reader this picture X,
 *   the picture before Y, older Z): R into another storage (A storages
 *   made, C GPU copies of the rest, K KB, L levels copied later), P kept
 *   in place (form, levels, region, no copy, pool, refused, switched off
 *   in the 10 s; the first: NAME WxH format F, N levels, level M, region
 *   x,y wxh, WHY), D of them with the reader done after the call; ms a
 *   call: another storage S (its making M, its copies C), busy in place P,
 *   not busy N */
enum {
    GL_TR_FORM = 1,
    GL_TR_LEVELS,
    GL_TR_REGION,
    GL_TR_NOCOPY,
    GL_TR_POOL,
    GL_TR_REFUSED,
    GL_TR_OFF,
    GL_TR_KINDS
};

#define GL_TEX_DUE_MAX 64u

static struct {
    uint64_t n, busy, renamed, kept[GL_TR_KINDS], copies, copyBytes, made, levelsLater;
    uint64_t reader[3], doneAfter;
    uint64_t nsRenamed, nsMade, nsCopies, nsKept, nsIdle;
    char first[200];
} s_tr;

/* textures owing levels (gl_tex_rename), their handles */
static uint32_t s_due[GL_TEX_DUE_MAX], s_dueN;

/* 1 while an unfinished picture may use what was last used at frame last
 * - 1 (0 never) */
static int gl_use_busy(uint64_t last)
{
    if (!last) {
        return 0;
    }
    const uint64_t f = last - 1u;
    if (f == g_gl.frameIndex) {
        return 1;
    }
    if (g_gl.frameIndex - f >= RHI_FRAMES_IN_FLIGHT) {
        return 0; /* its slot recycled: waited for */
    }
    if (gl_env()->texBusy) {
        return 1;
    }
    const GlFrame *fr = &g_gl.frames[f % RHI_FRAMES_IN_FLIGHT];
    if (!fr->fence) {
        return fr->needFinish ? 1 : 0;
    }
    const GLenum r = glf.ClientWaitSync(fr->fence, 0, 0);
    return r == GL_ALREADY_SIGNALED || r == GL_CONDITION_SATISFIED ? 0 : 1;
}

static uint64_t gl_tex_last_use(const GlTexture *t)
{
    return t->esReadFrame > t->esWriteFrame ? t->esReadFrame : t->esWriteFrame;
}

/* the levels a texture still owes copied from its old storage on the GPU */
static void gl_tex_due(GlTexture *t)
{
    if (!t->esLevelsDue) {
        return;
    }
    const uint64_t t0 = gl_now_ns();
    const GlFormat *fm = gl_format(t->format);
    for (uint32_t l = 1; l < t->mips && l < 32u; l++) {
        if (!(t->esLevelsDue & (1u << l))) {
            continue;
        }
        const uint32_t w = t->width >> l ? t->width >> l : 1u;
        const uint32_t h = t->height >> l ? t->height >> l : 1u;
        glf.CopyImageSubData(t->esDueFrom, GL_TEXTURE_2D, (GLint)l, 0, 0, 0, t->name, GL_TEXTURE_2D,
                             (GLint)l, 0, 0, 0, (GLsizei)w, (GLsizei)h, 1);
        s_tr.copies++;
        s_tr.levelsLater++;
        s_tr.copyBytes += (uint64_t)w * h * fm->texelBytes;
    }
    t->esLevelsDue = 0;
    t->esDueFrom = 0;
    t->esWriteFrame = g_gl.frameIndex + 1u;
    s_tr.nsCopies += gl_now_ns() - t0;
}

static void gl_tex_due_all(void)
{
    for (uint32_t i = 0; i < s_dueN; i++) {
        GlTexture *t = gl_get_texture((RhiTexture){s_due[i]});
        if (t) {
            gl_tex_due(t);
        }
    }
    s_dueN = 0;
}

static GLuint gl_tex_bound_name(const GlBindEntry *e)
{
    GlTexture *t = e->texId ? gl_get_texture((RhiTexture){e->texId}) : NULL;
    if (!t) {
        return e->name;
    }
    gl_tex_due(t); /* owed levels before the first draw that samples it */
    t->esReadFrame = g_gl.frameIndex + 1u;
    return t->name;
}

static void gl_tex_refusal(const GlTexture *t, uint32_t mip, RhiRect region, int why)
{
    static const char *const words[GL_TR_KINDS] = {"?",       "form", "levels",  "region",
                                                   "no copy", "pool", "refused", "switched off"};
    if (s_tr.first[0]) {
        return;
    }
    snprintf(s_tr.first, sizeof s_tr.first,
             "%s %ux%u format %d, %u levels, level %u, region %d,%d %ux%u, %s", t->debugName,
             t->width, t->height, (int)t->format, t->mips, mip, region.x, region.y, region.w,
             region.h, words[why > 0 && why < GL_TR_KINDS ? why : 0]);
}

static GlTexRename gl_tex_rename(RhiBuffer src, uint64_t srcOffset, uint32_t rowPitch,
                                 RhiTexture dst, uint32_t mip, RhiRect region)
{
    GlTexRename rn = {0, 0, 0, 0};
    GlTexture *t = gl_get_texture(dst);
    const GlBuffer *sb = gl_get_buffer(src);
    if (!gl_profile_es() || !t || !sb) {
        return rn;
    }
    if (t->esLevelsDue && mip == 0u) {
        gl_tex_due(t); /* level 0 again before its owed levels were taken */
    }
    rn.lastUse = gl_tex_last_use(t);
    rn.busy = gl_use_busy(rn.lastUse);
    if (!rn.busy) {
        return rn;
    }
    const GlFormat *fm = gl_format(t->format);
    const uint32_t lw = t->width >> mip ? t->width >> mip : 1u;
    const uint32_t lh = t->height >> mip ? t->height >> mip : 1u;
    const uint64_t rowBytes = (uint64_t)region.w * fm->texelBytes;
    const bool fits = mip < t->mips && region.x >= 0 && region.y >= 0 && region.w > 0 &&
                      region.h > 0 && (uint64_t)region.x + region.w <= lw &&
                      (uint64_t)region.y + region.h <= lh && rowPitch >= rowBytes &&
                      srcOffset <= sb->size &&
                      (uint64_t)rowPitch * (region.h - 1u) + rowBytes <= sb->size - srcOffset;
    const bool whole = region.x == 0 && region.y == 0 && region.w == lw && region.h == lh;
    if (gl_env()->renameOff) {
        rn.why = GL_TR_OFF;
    } else if (t->samples > 1u || t->uintView || t->stencilView || t->backbuffer || fm->block ||
               fm->depth || t->target != GL_TEXTURE_2D ||
               (t->usage & (RHI_TEX_RENDER_TARGET | RHI_TEX_DEPTH_STENCIL | RHI_TEX_STORAGE))) {
        rn.why = GL_TR_FORM;
    } else if (!fits) {
        rn.why = GL_TR_REGION;
    } else if (t->mips > 1u && (mip != 0u || !whole || t->mips > 32u)) {
        rn.why = GL_TR_LEVELS;
    } else if ((t->mips > 1u || !whole) && !glf.CopyImageSubData) {
        rn.why = GL_TR_NOCOPY;
    }
    if (rn.why) {
        gl_tex_refusal(t, mip, region, rn.why);
        return rn;
    }
    /* the pool: the current storage's use noted, another one no
       unfinished picture uses taken, or one made */
    if (!t->esPoolN) {
        t->esPool[0] = t->name;
        t->esPoolN = 1;
    }
    int cur = -1, pick = -1;
    for (uint32_t i = 0; i < t->esPoolN; i++) {
        if (t->esPool[i] == t->name) {
            cur = (int)i;
        }
    }
    if (cur < 0) {
        rn.why = GL_TR_REFUSED; /* not reached: the name is always in its pool */
        gl_tex_refusal(t, mip, region, rn.why);
        return rn;
    }
    t->esPoolUse[cur] = rn.lastUse;
    for (uint32_t i = 0; i < t->esPoolN && pick < 0; i++) {
        if ((int)i != cur && !gl_use_busy(t->esPoolUse[i])) {
            pick = (int)i;
        }
    }
    if (pick < 0 && t->esPoolN < GL_TEX_POOL) {
        const uint64_t m0 = gl_now_ns();
        const GLuint made = gl_texture_storage_again(t);
        s_tr.nsMade += gl_now_ns() - m0;
        if (!made) {
            rn.why = GL_TR_REFUSED;
            gl_tex_refusal(t, mip, region, rn.why);
            return rn;
        }
        s_tr.made++;
        pick = (int)t->esPoolN++;
        t->esPool[pick] = made;
        t->esPoolUse[pick] = 0;
    }
    if (pick < 0) {
        rn.why = GL_TR_POOL;
        gl_tex_refusal(t, mip, region, rn.why);
        return rn;
    }
    rn.old = t->name;
    t->name = t->esPool[pick];
    t->esReadFrame = 0;
    t->esWriteFrame = 0;
    if (t->mips > 1u) {
        /* every level above 0 owed until the caller uploads it */
        t->esLevelsDue = (t->mips >= 32u ? 0xFFFFFFFFu : (1u << t->mips) - 1u) & ~1u;
        t->esDueFrom = rn.old;
        if (s_dueN < GL_TEX_DUE_MAX) {
            s_due[s_dueN++] = dst.id;
        }
    }
    /* the bind caches forget the old name: every group binds again */
    for (uint32_t pt = 0; pt < GL_SHADOW_POINTS; pt++) {
        if (s.texName[pt] == rn.old) {
            s.texName[pt] = 0;
        }
    }
    for (uint32_t g = 0; g < RHI_MAX_BIND_SLOTS; g++) {
        s.grp[g].id = 0;
    }
    return rn;
}

static void gl_tex_rename_finish(RhiTexture dst, uint32_t mip, RhiRect region, GlTexRename rn,
                                 uint64_t t0)
{
    if (!gl_profile_es()) {
        return;
    }
    GlTexture *t = gl_get_texture(dst);
    if (t && rn.old && t->mips == 1u) {
        /* the rest of the old texels: the bands above and below the
           rectangle, then its left and right */
        const uint64_t c0 = gl_now_ns();
        const int32_t W = (int32_t)t->width, H = (int32_t)t->height;
        const int32_t x1 = region.x + (int32_t)region.w, y1 = region.y + (int32_t)region.h;
        const int32_t r[4][4] = {{0, 0, W, region.y},
                                 {0, y1, W, H - y1},
                                 {0, region.y, region.x, (int32_t)region.h},
                                 {x1, region.y, W - x1, (int32_t)region.h}};
        const GlFormat *fm = gl_format(t->format);
        for (int i = 0; i < 4; i++) {
            if (r[i][2] <= 0 || r[i][3] <= 0) {
                continue;
            }
            glf.CopyImageSubData(rn.old, GL_TEXTURE_2D, 0, r[i][0], r[i][1], 0, t->name,
                                 GL_TEXTURE_2D, 0, r[i][0], r[i][1], 0, r[i][2], r[i][3], 1);
            s_tr.copies++;
            s_tr.copyBytes += (uint64_t)r[i][2] * (uint64_t)r[i][3] * fm->texelBytes;
            t->esWriteFrame = g_gl.frameIndex + 1u;
        }
        s_tr.nsCopies += gl_now_ns() - c0;
    }
    if (t && !rn.old && !rn.busy && t->esLevelsDue) {
        /* a level above 0 uploaded whole into the new storage: no longer
           owed (the caller's next upload of a level with levels) */
        const uint32_t w = t->width >> mip ? t->width >> mip : 1u;
        const uint32_t h = t->height >> mip ? t->height >> mip : 1u;
        if (mip > 0u && mip < 32u && region.x == 0 && region.y == 0 && region.w == w &&
            region.h == h) {
            t->esLevelsDue &= ~(1u << mip);
        }
    }
    if (rn.busy && !rn.old) {
        /* the in place wait the device pays (the tests' fake) */
        if (gl_env()->busyWait) {
            SDL_Delay(gl_env()->busyWaitMs);
        }
    }
    const uint64_t ns = gl_now_ns() - t0;
    s_tr.n++;
    if (rn.busy) {
        const uint64_t f = rn.lastUse ? rn.lastUse - 1u : g_gl.frameIndex;
        const uint64_t ago = g_gl.frameIndex - f;
        s_tr.reader[ago < 2u ? ago : 2u]++;
        s_tr.busy++;
    }
    if (rn.old) {
        s_tr.renamed++;
        s_tr.nsRenamed += ns;
    } else if (rn.busy) {
        s_tr.kept[rn.why > 0 && rn.why < GL_TR_KINDS ? rn.why : 0]++;
        s_tr.nsKept += ns;
        s_tr.doneAfter += gl_use_busy(rn.lastUse) ? 0u : 1u;
    } else {
        s_tr.nsIdle += ns;
    }
}

static void gl_tex_rename_line(double pics, const char *span)
{
    if (s_tr.n) {
        const uint64_t kept = s_tr.busy - s_tr.renamed, idle = s_tr.n - s_tr.busy;
        GL_LOG(
            "uploads into a texture an unfinished picture reads, %s: %.1f uploads into "
            "textures, %.1f of them busy (the reader this picture %.1f, the picture before "
            "%.1f, older %.1f): %.1f into another storage (%llu storages made, %.1f GPU copies "
            "of the rest, %.1f KB, %llu levels copied later), %.1f kept in place (form %llu, "
            "levels %llu, region %llu, no copy %llu, pool %llu, refused %llu, switched off "
            "%llu in the 10 s; the first: %s), %llu of them with the reader done after the "
            "call; ms a call: another storage %.3f (its making %.3f, its copies %.3f), busy in "
            "place %.3f, not busy %.3f",
            span, (double)s_tr.n / pics, (double)s_tr.busy / pics, (double)s_tr.reader[0] / pics,
            (double)s_tr.reader[1] / pics, (double)s_tr.reader[2] / pics,
            (double)s_tr.renamed / pics, (unsigned long long)s_tr.made, (double)s_tr.copies / pics,
            (double)s_tr.copyBytes / 1024.0 / pics, (unsigned long long)s_tr.levelsLater,
            (double)kept / pics, (unsigned long long)s_tr.kept[GL_TR_FORM],
            (unsigned long long)s_tr.kept[GL_TR_LEVELS],
            (unsigned long long)s_tr.kept[GL_TR_REGION],
            (unsigned long long)s_tr.kept[GL_TR_NOCOPY], (unsigned long long)s_tr.kept[GL_TR_POOL],
            (unsigned long long)s_tr.kept[GL_TR_REFUSED], (unsigned long long)s_tr.kept[GL_TR_OFF],
            s_tr.first[0] ? s_tr.first : "none", (unsigned long long)s_tr.doneAfter,
            s_tr.renamed ? (double)s_tr.nsRenamed / 1e6 / (double)s_tr.renamed : 0.0,
            s_tr.renamed ? (double)s_tr.nsMade / 1e6 / (double)s_tr.renamed : 0.0,
            s_tr.renamed ? (double)s_tr.nsCopies / 1e6 / (double)s_tr.renamed : 0.0,
            kept ? (double)s_tr.nsKept / 1e6 / (double)kept : 0.0,
            idle ? (double)s_tr.nsIdle / 1e6 / (double)idle : 0.0);
    }
    memset(&s_tr, 0, sizeof(s_tr));
}

/* ------------------------------------------------- OpenGL ES: the draw clock
 * The Adreno 640's title (rc13-rc15): SCENE's pass of list 3 and the lists
 * after it, 28-32 draws, at 46.9 ms of GPU time on OpenGL ES against
 * 13.7 ms on Vulkan for the same draws (the passes' line); its loads and
 * stores are one colour and one depth-stencil round trip (16.7 + 20.9 MB
 * each way), and the pass is begun once.  Which draws hold the time: one
 * picture every 10 s gets a GPU timestamp (glQueryCounter, GL_TIMESTAMP)
 * at each render pass's start and after each of its draws, at most
 * GL_DC_MAX; each draw's time is its stamp less the one before in its
 * pass.  A picture is a frame slot's turn (rhi_wait_frame calls
 * gl_draw_clock_frame).  The results are read at a later one once the last is
 * available (never waited for); a disjoint GPU clock (EXT_disjoint_timer_
 * query) drops the picture.  A tile-based GPU that bins a pass may run its
 * draws out of the stamps' order: the line says the figures are the
 * stamps' differences, not the draws' own cost.  On in a release
 * candidate (ICO_RC_TOOLS) on OpenGL ES; ICO_RHI_GL_DRAW_CLOCK=0 turns it
 * off there; the tests' ICO_GL_FAKE_DRAW_CLOCK=1 takes it on in any build,
 * a picture every picture.  The line:
 *   draw clock (one picture every 10 s; GPU stamps after each draw, the
 *   differences in each pass's order): picture P, N draws in K passes,
 *   S ms between the first and the last stamp; the slowest draws: pass J
 *   WxH draw I FS (C vertices x I, blend off|on|dual, depth test T write W)
 *   X.XX ms; ...; by fragment shader: FS N draws X.XX ms; ... */
#define GL_DC_MAX 384u
#define GL_DC_TOP 12u
#define GL_DC_BY 10u

#define GL_DC_DRAW 0u
#define GL_DC_START 1u
#define GL_DC_END 2u

typedef struct GlDcEvent {
    char fs[40]; /* "" a pass's start */
    uint32_t count, inst;
    uint16_t pass, draw;
    uint16_t w, h;
    uint8_t blend; /* 0 off, 1 on, 2 dual-source */
    uint8_t depthTest, depthWrite;
    uint8_t kind; /* GL_DC_DRAW, GL_DC_START, GL_DC_END */
    char ops[20]; /* a pass start's load and store ops, "c L/S d L/S s L/S" */
} GlDcEvent;

static void gl_dc_ops(GlDcEvent *ev, const RhiRenderPassDesc *pass, bool stencil,
                      bool readOnlyDepth);
static void gl_dc_passes_line(const GLuint64 *ts);
static uint32_t gl_dc_odd_stamps(GLuint64 *ts, uint32_t n);

static struct {
    int state; /* 0 idle, 1 recording this picture, 2 waiting for its results */
    bool queried, on;
    bool flush;   /* ICO_RHI_GL_DRAW_CLOCK=flush */
    uint32_t odd; /* the picture's stamps out of order, taken as the one before */
    uint64_t picture, lastNs;
    uint32_t n, passes;
    uint16_t passW, passH, drawInPass;
    GLuint q[GL_DC_MAX];
    GlDcEvent e[GL_DC_MAX];
} s_dc;

static bool gl_dc_enabled(void)
{
    if (!s_dc.queried) {
        s_dc.queried = true;
        const char *fake = getenv("ICO_GL_FAKE_DRAW_CLOCK");
        const char *off = getenv("ICO_RHI_GL_DRAW_CLOCK");
        bool on = fake && fake[0] == '1';
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
        on = true;
#endif
        if (off && off[0] == '0') {
            on = false;
        }
        if (off && strcmp(off, "flush") == 0) {
            on = true;
            s_dc.flush = true;
        }
        s_dc.on =
            on && gl_profile_es() && glf.QueryCounter && glf.GetQueryObjectui64v && glf.GenQueries;
        if (s_dc.on) {
            glf.GenQueries((GLsizei)GL_DC_MAX, s_dc.q);
        }
    }
    return s_dc.on;
}

static void gl_dc_stamp(const GlDcEvent *ev)
{
    if (s_dc.state != 1 || s_dc.n >= GL_DC_MAX) {
        return;
    }
    s_dc.e[s_dc.n] = *ev;
    glf.QueryCounter(s_dc.q[s_dc.n], GL_TIMESTAMP);
    s_dc.n++;
}

static void gl_dc_pass_begun(GLsizei w, GLsizei h, const RhiRenderPassDesc *pass, bool stencil,
                             bool readOnlyDepth)
{
    if (s_dc.state != 1) {
        return;
    }
    s_dc.passes++;
    s_dc.passW = (uint16_t)(w > 65535 ? 65535 : w);
    s_dc.passH = (uint16_t)(h > 65535 ? 65535 : h);
    s_dc.drawInPass = 0;
    GlDcEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.pass = (uint16_t)s_dc.passes;
    ev.kind = GL_DC_START;
    ev.w = s_dc.passW;
    ev.h = s_dc.passH;
    gl_dc_ops(&ev, pass, stencil, readOnlyDepth);
    gl_dc_stamp(&ev);
}

static void gl_dc_draw(const GlCmdList *c, const GlPipeline *p, uint32_t count, uint32_t inst)
{
    if (s_dc.state != 1 || !c || !c->inPass) {
        return;
    }
    GlDcEvent ev;
    memset(&ev, 0, sizeof(ev));
    snprintf(ev.fs, sizeof ev.fs, "%s", p->fsName[0] ? p->fsName : "?");
    ev.count = count;
    ev.inst = inst ? inst : 1u;
    ev.pass = (uint16_t)s_dc.passes;
    ev.draw = ++s_dc.drawInPass;
    ev.w = s_dc.passW;
    ev.h = s_dc.passH;
    if (s.rasterValid && s.raster.blend[0]) {
        const GlRaster *r = &s.raster;
        ev.blend = gl_dual_factor(r->src[0]) || gl_dual_factor(r->dst[0]) ||
                           gl_dual_factor(r->srcA[0]) || gl_dual_factor(r->dstA[0])
                       ? 2u
                       : 1u;
    }
    ev.depthTest = p->depthStencil.depthTest;
    ev.depthWrite = p->depthStencil.depthWrite && !c->readOnlyDepth;
    gl_dc_stamp(&ev);
    if (s_dc.flush) {
        glf.Flush(); /* ICO_RHI_GL_DRAW_CLOCK=flush: each draw rendered before the next */
    }
}

typedef struct GlDcRow {
    uint32_t i;
    double ms;
} GlDcRow;

static int gl_dc_row_cmp(const void *a, const void *b)
{
    const double x = ((const GlDcRow *)a)->ms, y = ((const GlDcRow *)b)->ms;
    return x < y ? 1 : x > y ? -1 : 0;
}

static void gl_dc_read(void)
{
    GLuint avail = 0;
    glf.GetQueryObjectuiv(s_dc.q[s_dc.n - 1u], GL_QUERY_RESULT_AVAILABLE, &avail);
    if (!avail) {
        return; /* a later picture reads them */
    }
    GLint disjoint = 0;
    glf.GetIntegerv(0x8FBB /* GL_GPU_DISJOINT_EXT */, &disjoint);
    static GLuint64 ts[GL_DC_MAX];
    static GlDcRow rows[GL_DC_MAX];
    for (uint32_t i = 0; i < s_dc.n; i++) {
        glf.GetQueryObjectui64v(s_dc.q[i], GL_QUERY_RESULT, &ts[i]);
    }
    s_dc.state = 0;
    if (disjoint) {
        GL_LOG("draw clock: picture %llu dropped (the GPU's clock was disjoint)",
               (unsigned long long)s_dc.picture);
        return;
    }
    s_dc.odd = gl_dc_odd_stamps(ts, s_dc.n);
    uint32_t nr = 0, draws = 0;
    for (uint32_t i = 1; i < s_dc.n; i++) {
        if (s_dc.e[i].kind != GL_DC_DRAW) {
            continue; /* a pass's start or end */
        }
        draws++;
        const double ms = ts[i] >= ts[i - 1] ? (double)(ts[i] - ts[i - 1]) / 1e6 : 0.0;
        rows[nr++] = (GlDcRow){i, ms};
    }
    char top[2048], by[1024];
    size_t at = 0;
    top[0] = by[0] = '\0';

    /* by fragment shader, before the rows are sorted */
    struct {
        const char *fs;
        uint32_t n;
        double ms;
    } g[GL_DC_MAX];

    uint32_t ng = 0;
    for (uint32_t k = 0; k < nr; k++) {
        const char *fs = s_dc.e[rows[k].i].fs;
        uint32_t j = 0;
        while (j < ng && strcmp(g[j].fs, fs) != 0) {
            j++;
        }
        if (j == ng) {
            g[ng].fs = fs;
            g[ng].n = 0;
            g[ng].ms = 0.0;
            ng++;
        }
        g[j].n++;
        g[j].ms += rows[k].ms;
    }
    qsort(rows, nr, sizeof(rows[0]), gl_dc_row_cmp);
    for (uint32_t k = 0; k < nr && k < GL_DC_TOP && at < sizeof top; k++) {
        const GlDcEvent *e = &s_dc.e[rows[k].i];
        static const char *const bw[3] = {"off", "on", "dual"};
        const int w =
            snprintf(top + at, sizeof top - at,
                     "%spass %u %ux%u draw %u %s (%u vertices x %u, blend %s, depth test "
                     "%u write %u) %.2f ms",
                     k ? "; " : "", e->pass, e->w, e->h, e->draw, e->fs, e->count, e->inst,
                     bw[e->blend < 3 ? e->blend : 0], e->depthTest, e->depthWrite, rows[k].ms);
        at += w > 0 ? (size_t)w : 0u;
    }
    at = 0;
    for (uint32_t k = 0; k < GL_DC_BY && ng > 0 && at < sizeof by; k++) {
        uint32_t best = 0;
        for (uint32_t j = 1; j < ng; j++) {
            best = g[j].ms > g[best].ms ? j : best;
        }
        const int w = snprintf(by + at, sizeof by - at, "%s%s %u draws %.2f ms", k ? "; " : "",
                               g[best].fs, g[best].n, g[best].ms);
        at += w > 0 ? (size_t)w : 0u;
        g[best] = g[--ng];
    }
    const double span = s_dc.n > 1 ? (double)(ts[s_dc.n - 1u] - ts[0]) / 1e6 : 0.0;
    GL_LOG("draw clock (one picture every 10 s; GPU stamps after each draw, the differences in "
           "each pass's order, not the draws' own cost on a GPU that bins): picture %llu, %u draws "
           "in %u passes%s, %.2f ms between the first and the last stamp; the slowest draws: %s; "
           "by fragment shader: %s",
           (unsigned long long)s_dc.picture, draws, s_dc.passes,
           s_dc.n >= GL_DC_MAX ? " (the stamps' limit reached)" : "", span, top[0] ? top : "none",
           by[0] ? by : "none");
    gl_dc_passes_line(ts);
}

void gl_draw_clock_frame(void)
{
    if (!gl_dc_enabled()) {
        return;
    }
    const uint64_t now = gl_now_ns();
    const bool every = gl_env()->drawClockEvery;
    if (s_dc.state == 1) {
        s_dc.state = s_dc.n ? 2 : 0;
    } else if (s_dc.state == 2) {
        gl_dc_read();
    } else if (every || now - s_dc.lastNs >= 10000000000ull) {
        s_dc.lastNs = now;
        s_dc.state = 1;
        s_dc.n = 0;
        s_dc.passes = 0;
        s_dc.picture = g_gl.frameIndex;
    }
}

/* the context ends: the draw clock's queries deleted, its state cleared (a
 * later device makes its own; the owed levels' list too) */
static void gl_dc_shutdown(void)
{
    if (s_dc.on && glf.DeleteQueries) {
        glf.DeleteQueries((GLsizei)GL_DC_MAX, s_dc.q);
    }
    memset(&s_dc, 0, sizeof(s_dc));
    s_dueN = 0;
}

/* ---------------------------------------- the draw clock: the passes' line
 * A tile-based GPU bins a pass's draws and renders its tiles where the
 * pass's work is flushed (the end of the pass, the next framebuffer's
 * first work): stamps after each draw then differ by almost nothing, and
 * the time lands at a pass's edges (rc16: 294 draws, 80.5 ms between the
 * first and the last stamp, the draws' differences about 14 ms of it).
 * Each pass gets a stamp at its start (after its framebuffer's bind, its
 * clears and its load invalidation), after each draw and at its end
 * (after its store invalidation, gl_pass_store_end); the line gives each
 * pass's four spans: its start to its first draw, its first draw to its
 * last, its last draw to its end, and its end to the next pass's start
 * (where the next bind lands the work the end left), with the pass's load
 * and store ops (c, d, s: colour, depth, stencil; L load, C clear, D
 * DONT_CARE, R read-only; S store, D DONT_CARE).  ICO_RHI_GL_DRAW_CLOCK=
 * flush (a release candidate's switch) calls glFlush after each sampled
 * draw, so a driver that renders what a flush hands it puts each draw's
 * tiles before the next stamp (the picture sampled is slower for it).
 * The line:
 *   draw clock passes: picture P (flush after each draw: yes|no): pass J
 *   WxH c L/S d L/S s L/S, N draws: A + B + C + D ms; ...; the spans
 *   summed: start to the first draw A, the draws B, the last draw to the
 *   end C, the end to the next pass D */
static char gl_dc_load_letter(RhiLoadOp op)
{
    return op == RHI_LOAD_CLEAR ? 'C' : op == RHI_LOAD_DONT_CARE ? 'D' : 'L';
}

static char gl_dc_store_letter(RhiStoreOp op)
{
    return op == RHI_STORE_DONT_CARE ? 'D' : 'S';
}

static void gl_dc_ops(GlDcEvent *ev, const RhiRenderPassDesc *pass, bool stencil,
                      bool readOnlyDepth)
{
    char c[4] = "-/-", d[4] = "-/-", st[4] = "-/-";
    if (pass && pass->colorCount) {
        c[0] = gl_dc_load_letter(pass->color[0].load);
        c[2] = gl_dc_store_letter(pass->color[0].store);
    }
    if (pass && pass->depth.texture.id) {
        d[0] = gl_dc_load_letter(pass->depth.depthLoad);
        d[2] = readOnlyDepth ? 'R' : gl_dc_store_letter(pass->depth.store);
        if (stencil) {
            st[0] = gl_dc_load_letter(pass->depth.stencilLoad);
            st[2] = readOnlyDepth ? 'R' : gl_dc_store_letter(pass->depth.stencilStore);
        }
    }
    snprintf(ev->ops, sizeof ev->ops, "c %s d %s s %s", c, d, st);
}

static void gl_dc_pass_end(void)
{
    if (s_dc.state != 1 || s_dc.passes == 0) {
        return;
    }
    GlDcEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.pass = (uint16_t)s_dc.passes;
    ev.kind = GL_DC_END;
    ev.w = s_dc.passW;
    ev.h = s_dc.passH;
    gl_dc_stamp(&ev);
}

static double gl_dc_ms(const GLuint64 *ts, uint32_t a, uint32_t b)
{
    return ts[b] >= ts[a] ? (double)(ts[b] - ts[a]) / 1e6 : 0.0;
}

static void gl_dc_passes_line(const GLuint64 *ts)
{
    static char line[6144];
    size_t at = 0;
    double sum[4] = {0.0, 0.0, 0.0, 0.0};
    line[0] = '\0';
    for (uint32_t i = 0; i < s_dc.n; i++) {
        if (s_dc.e[i].kind != GL_DC_START) {
            continue;
        }
        const GlDcEvent *st = &s_dc.e[i];
        uint32_t first = UINT32_MAX, last = UINT32_MAX, end = UINT32_MAX, next = UINT32_MAX;
        uint32_t draws = 0;
        for (uint32_t j = i + 1u; j < s_dc.n; j++) {
            const GlDcEvent *e = &s_dc.e[j];
            if (e->kind == GL_DC_START) {
                next = j;
                break;
            }
            if (e->kind == GL_DC_END && e->pass == st->pass) {
                end = j;
            } else if (e->kind == GL_DC_DRAW && e->pass == st->pass) {
                first = first == UINT32_MAX ? j : first;
                last = j;
                draws++;
            }
        }
        double span[4] = {0.0, 0.0, 0.0, 0.0};
        const uint32_t closed = end != UINT32_MAX ? end : last;
        if (first != UINT32_MAX) {
            span[0] = gl_dc_ms(ts, i, first);
            span[1] = gl_dc_ms(ts, first, last);
            span[2] = end != UINT32_MAX ? gl_dc_ms(ts, last, end) : 0.0;
        } else if (end != UINT32_MAX) {
            span[2] = gl_dc_ms(ts, i, end);
        }
        if (next != UINT32_MAX) {
            span[3] = gl_dc_ms(ts, closed != UINT32_MAX ? closed : i, next);
        }
        for (int k = 0; k < 4; k++) {
            sum[k] += span[k];
        }
        if (at < sizeof line) {
            const int w = snprintf(line + at, sizeof line - at,
                                   "%spass %u %ux%u %s, %u draws: %.2f + %.2f + %.2f + %.2f ms",
                                   at ? "; " : "", st->pass, st->w, st->h, st->ops, draws, span[0],
                                   span[1], span[2], span[3]);
            at += w > 0 ? (size_t)w : 0u;
        }
    }
    GL_LOG("draw clock passes: picture %llu (flush after each draw: %s; %u stamps out of order "
           "taken as the one before): %s; the spans summed: start to the first draw %.2f, the "
           "draws %.2f, the last draw to the end %.2f, the end to the next pass %.2f ms",
           (unsigned long long)s_dc.picture, s_dc.flush ? "yes" : "no", s_dc.odd,
           line[0] ? line : "none", sum[0], sum[1], sum[2], sum[3]);
}

/* ------------------------- OpenGL ES: the stencil read by the texture's mode
 * g_gl.stencilByMode (gl_device.c gl_stencil_mode_limit): a depth-stencil
 * texture's GL_DEPTH_STENCIL_TEXTURE_MODE switched where a draw binds it,
 * to GL_STENCIL_INDEX for its stencil (RHI_ASPECT_STENCIL, no sampler: the
 * texture's own NEAREST filters) and to GL_DEPTH_COMPONENT for its depth,
 * on the draw's own unit right before the draw (the bind loop has just
 * bound it there or found it bound).  The mode is left as the last draw
 * set it: a switch at a pass's end through the scratch unit, with the
 * texture still bound on the draw's unit, gave the fog's next read of it
 * other bytes on llvmpipe (Mesa 25.0.7: rd_gles_ab's fx-vu-plain-0300
 * replayed without texture views, SCENE apart over its geometry), the
 * switch at the bind the same bytes as the view.  The backend's own depth read through a draw
 * (gl_es_depth_draw) puts the depth mode back first (gl_ds_mode_depth) */
static bool gl_ds_mode(const GlBindEntry *e, uint32_t pt)
{
    GlTexture *t = e->texId ? gl_get_texture((RhiTexture){e->texId}) : NULL;
    if (!t) {
        return false;
    }
    const uint8_t now = t->esDsMode ? t->esDsMode : (uint8_t)GL_DS_MODE_DEPTH;
    if (now == e->dsMode) {
        return false;
    }
    glf.ActiveTexture(GL_TEXTURE0 + pt);
    glf.TexParameteri(e->target, GL_DEPTH_STENCIL_TEXTURE_MODE,
                      e->dsMode == GL_DS_MODE_STENCIL ? GL_STENCIL_INDEX : GL_DEPTH_COMPONENT);
    t->esDsMode = e->dsMode;
    return true;
}

/* gl_internal.h: the texture in the depth mode before a read of its depth
 * outside the bind loop (the scratch unit; the bind cache forgets every
 * unit that holds it, so the next draw binds it again) */
void gl_ds_mode_depth(GlTexture *t)
{
    if (!t || t->esDsMode != GL_DS_MODE_STENCIL) {
        return;
    }
    glf.ActiveTexture(GL_TEXTURE0); /* the scratch unit */
    glf.BindTexture(t->target, t->name);
    glf.TexParameteri(t->target, GL_DEPTH_STENCIL_TEXTURE_MODE, GL_DEPTH_COMPONENT);
    glf.BindTexture(t->target, 0);
    t->esDsMode = GL_DS_MODE_DEPTH;
    for (uint32_t pt = 0; pt < GL_SHADOW_POINTS; pt++) {
        if (s.texName[pt] == t->name) {
            s.texName[pt] = 0;
        }
    }
}

/* ------------------------------------- OpenGL ES: the record stores' barrier
 * rhi_cmd_buffer_store_end's bits: every read rhi.h names (vertex, index,
 * uniform, storage, copy, the buffer as a texture's source).  The draws
 * after the VU record read it as a read-only storage block in their vertex
 * shaders alone (vu_rec_buf), so ICO_RHI_GL_STORE_BARRIER=storage (a
 * release candidate's A/B) asks GL_SHADER_STORAGE_BARRIER_BIT alone: on a
 * driver that drains more work for the wider set, the difference shows in
 * the passes after the record.  Said once */
static GLbitfield gl_store_end_bits(void)
{
    static int s_narrow = -1;
    if (s_narrow < 0) {
        const char *e = getenv("ICO_RHI_GL_STORE_BARRIER");
        s_narrow = e && strcmp(e, "storage") == 0 ? 1 : 0;
        GL_LOG("VU record stores' barrier: %s",
               s_narrow ? "GL_SHADER_STORAGE_BARRIER_BIT alone (ICO_RHI_GL_STORE_BARRIER=storage)"
                        : "every read's bit (storage, vertex, index, uniform, command, buffer "
                          "update, pixel buffer)");
    }
    /* ICO_RHI_GL_RECORD_TEX: the draws after read the record through a
       buffer texture */
    const GLbitfield fetch =
        (g_gl.esFall & GL_ES_FALL_RECORD_TEX) ? (GLbitfield)GL_TEXTURE_FETCH_BARRIER_BIT : 0u;
    return fetch | (s_narrow ? (GLbitfield)GL_SHADER_STORAGE_BARRIER_BIT
                             : (GLbitfield)(GL_SHADER_STORAGE_BARRIER_BIT |
                                            GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT |
                                            GL_ELEMENT_ARRAY_BARRIER_BIT | GL_UNIFORM_BARRIER_BIT |
                                            GL_COMMAND_BARRIER_BIT | GL_BUFFER_UPDATE_BARRIER_BIT |
                                            GL_PIXEL_BUFFER_BARRIER_BIT));
}

/* a stamp before the one before it, or more than 10 s after the picture's
 * first, is out of order (the Adreno 640 gave pass starts 608030 ms and
 * 939971 ms before their first draws): taken as the one before, so no span
 * holds it, and counted on the passes' line */
static uint32_t gl_dc_odd_stamps(GLuint64 *ts, uint32_t n)
{
    uint32_t odd = 0;
    if (n > 1u && (ts[1] < ts[0] || ts[1] - ts[0] > 10000000000ull)) {
        ts[0] = ts[1]; /* the first itself out of order */
        odd++;
    }
    for (uint32_t i = 1; i < n; i++) {
        if (ts[i] < ts[i - 1u] || ts[i] - ts[0] > 10000000000ull) {
            ts[i] = ts[i - 1u];
            odd++;
        }
    }
    return odd;
}

/* ------------------------------------------------ the draws' object binds
 * gl_flush's binds a picture, by kind: the pipeline changes (another RhiPipeline than the draw
 * before's), the program pipelines and VAOs bound (a change between two pipelines that share
 * them binds neither: gl_pipeline.c gl_share_ppo, gl_share_vao), the vertex buffers bound into
 * a VAO and the index buffers.  The 10 s line, after the GL calls' lines:
 *   GL binds at the draws, a picture's mean: pipeline changes C, program pipelines bound P,
 *   VAOs bound V, vertex buffers B, index buffers I; pipelines sharing another's program
 *   pipeline S of N made (K program pipelines live), another's VAO T (L VAOs live) */
static struct {
    uint64_t n[5];
} s_binds;

static void gl_binds_note(int kind)
{
    if (kind >= 0 && kind < 5) {
        s_binds.n[kind]++;
    }
}

static void gl_binds_line(double pics)
{
    uint64_t ppoShared = 0, vaoShared = 0, made = 0;
    uint32_t ppos = 0, vaos = 0;
    gl_share_counts(&ppoShared, &vaoShared, &made, &ppos, &vaos);
    GL_LOG("GL binds at the draws, a picture's mean: pipeline changes %.1f, program pipelines "
           "bound %.1f, VAOs bound %.1f, vertex buffers %.1f, index buffers %.1f; pipelines "
           "sharing another's program pipeline %llu of %llu made (%u program pipelines live), "
           "another's VAO %llu (%u VAOs live)",
           (double)s_binds.n[0] / pics, (double)s_binds.n[1] / pics, (double)s_binds.n[2] / pics,
           (double)s_binds.n[3] / pics, (double)s_binds.n[4] / pics, (unsigned long long)ppoShared,
           (unsigned long long)made, ppos, (unsigned long long)vaoShared, vaos);
    memset(&s_binds, 0, sizeof(s_binds));
}

/* ------------------------------------------------------- the read order
 * Mesa's llvmpipe (its rasterizer threads on) runs a copy that reads a
 * texture (glCopyImageSubData's source, glReadPixels into a buffer) at once
 * when no scene it still holds writes the texture; to learn that it asks its
 * scenes in their slots' order and takes the first answer that names the
 * texture at all (lp_setup.c lp_setup_is_resource_referenced,
 * lp_scene_is_resource_referenced: "read" for a texture a scene samples).  A
 * scene in an earlier slot that only sampled the texture (one done, its slot
 * not yet reused, or one still queued) hides a later scene that draws into
 * it, and the copy reads the texels from before that scene's draws.  OpenGL
 * orders the copy after them (glCopyImageSubData is a command like any
 * other), so the backend waits for the driver's queue (glFinish) before such
 * a read on that driver: when the source was an attachment of a pass begun
 * since the last wait.  The held scene's border repeat (rd_blur_border.c,
 * after rd_hold.c's restore) read the picture before list 11's draws this
 * way, 1 run in 3 to 6 on llvmpipe; rhi_gl_test's read order cell makes the
 * case every round.  Other drivers order the copy themselves: no wait */
static struct {
    int on; /* -1 not read yet, 0 off, 1 llvmpipe */
    uint64_t passes, waited, waits;
} s_ro = {-1, 0, 0, 0};

static void gl_read_order_pass(GlTexture *const *colour, uint32_t colourCount, GlTexture *depth)
{
    s_ro.passes++;
    for (uint32_t i = 0; i < colourCount && i < RHI_MAX_COLOR_TARGETS; i++) {
        if (colour[i]) {
            colour[i]->readOrderPass = s_ro.passes;
        }
    }
    if (depth) {
        depth->readOrderPass = s_ro.passes;
    }
}

static void gl_read_order(const GlTexture *src, const char *what)
{
    if (s_ro.on < 0) {
        const char *r = (const char *)glf.GetString(GL_RENDERER);
        /* behind a virtual device too: "virgl (LLVMPIPE (...))" */
        s_ro.on = r && SDL_strcasestr(r, "llvmpipe") != NULL;
        GL_LOG("read order: %s", s_ro.on ? "a copy out of a texture drawn since the last wait "
                                           "waits for the driver's queue first (glFinish): "
                                           "Mesa's llvmpipe can start it before the draws "
                                           "(gl_cmd.c gl_read_order)"
                                         : "the driver's own (no wait before a copy)");
    }
    if (!s_ro.on || !src || src->readOrderPass <= s_ro.waited) {
        return;
    }
    glf.Finish();
    s_ro.waited = s_ro.passes;
    s_ro.waits++;
    if (s_ro.waits == 1u || s_ro.waits % 1000u == 0u) {
        GL_LOG("read order: waited before %s out of %s (%llu waits so far)", what, src->debugName,
               (unsigned long long)s_ro.waits);
    }
}

static GlCmdEnv s_glEnv;

static const GlCmdEnv *gl_env(void)
{
    return &s_glEnv;
}

static void gl_env_read(void)
{
    GlCmdEnv *e = &s_glEnv;
    const char *v = getenv("ICO_GL_FAKE_INVALIDATE");
    e->invalidate = !v ? 0 : strcmp(v, "clear") == 0 ? 1 : strcmp(v, "clear-loads") == 0 ? 2 : 0;
    v = getenv("ICO_GL_FAKE_CALLS_MS");
    e->callsNs = v && v[0] && atoi(v) >= 0 ? (uint64_t)atoi(v) * 1000000ull : 10000000000ull;
    v = getenv("ICO_GL_FAKE_UPLOAD_TRIAL");
    e->uploadTrialSet = v && v[0];
    e->uploadTrial = e->uploadTrialSet ? (uint64_t)strtoull(v, NULL, 10) : 120u;
    v = getenv("ICO_GL_FAKE_TEX_BUSY");
    e->texBusy = v && v[0] == '1';
    v = getenv("ICO_RHI_GL_TEX_RENAME");
    e->renameOff = v && v[0] == '0';
    v = getenv("ICO_GL_FAKE_BUSY_WAIT_MS");
    e->busyWait = v && v[0];
    e->busyWaitMs = e->busyWait && atoi(v) > 0 ? (uint32_t)atoi(v) : 0u;
    v = getenv("ICO_GL_FAKE_DRAW_CLOCK");
    e->drawClockEvery = v && v[0] == '1';
}

/* ------------------------------------------------ ICO_RHI_GL_L3_DEPTH */

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
static void gl_price_ds_note(GlCmdList *c, const GlRaster *w)
{
    if (!c->dsLoaded) {
        return;
    }
    c->dsWritten |= (uint8_t)((w->depthTest && w->depthWrite ? 1u : 0u) |
                              (w->stencilTest && (w->sWrite[0] | w->sWrite[1]) != 0u ? 2u : 0u));
}

static struct {
    uint64_t passes, depth, stencil; /* since the start */
    uint32_t said;
} s_priceDs;

static void gl_price_ds_end(GlCmdList *c)
{
    const unsigned gone = gl_price_ds_gone(gl_price_ds_invalidate(), c->dsLoaded, c->dsWritten);
    const uint32_t bits =
        ((gone & 1u) ? GL_STORE_DEPTH_BIT : 0u) | ((gone & 2u) ? GL_STORE_STENCIL_BIT : 0u);
    if (!bits || (c->storeGone & bits) == bits) {
        return;
    }
    c->storeGone |= bits;
    s_priceDs.passes++;
    s_priceDs.depth += (gone & 1u) != 0u;
    s_priceDs.stencil += (gone & 2u) != 0u;
    if (s_priceDs.said < 1u || s_priceDs.passes % 1000u == 0u) {
        s_priceDs.said++;
        GL_LOG("ICO_RHI_GL_L3_DEPTH=invalidate: a pass's %s, loaded and not written by its draws, "
               "invalidated at its end (not stored; a price: a later reader may see other "
               "bytes); %llu passes so far (depth %llu, stencil %llu; the first, then every "
               "1000th)",
               gone == 3u   ? "depth and stencil"
               : gone == 1u ? "depth"
                            : "stencil",
               (unsigned long long)s_priceDs.passes, (unsigned long long)s_priceDs.depth,
               (unsigned long long)s_priceDs.stencil);
    }
}
#else
static void gl_price_ds_note(GlCmdList *c, const GlRaster *w)
{
    (void)c;
    (void)w; /* a release candidate's price alone (gl_price.h) */
}

static void gl_price_ds_end(GlCmdList *c)
{
    (void)c;
}
#endif
