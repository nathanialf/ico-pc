/* gl_resource.c: buffers, textures, samplers, separable shader programs,
 * bind group layouts, transient bind groups, deferred deletes and the
 * synchronous readback of the OpenGL backend (gl_internal.h). */
#include "gl_internal.h"
#include <stdlib.h>
#include <string.h>

/* -------------------------------------------------------------- formats
 * BGRA8 is stored as RGBA8 and moved as GL_BGRA, so its bytes in buffers
 * are B, G, R, A as on the other backends; the swapchain itself is RGBA8
 * (gl_swapchain.c, rhi_swapchain_format). */
static const GlFormat s_formats[RHI_FMT_COUNT] = {
    [RHI_FMT_UNKNOWN] = {0, 0, 0, 0, false, false, false, false},
    [RHI_FMT_RGBA8_UNORM] = {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, 4, false, false, false, false},
    [RHI_FMT_RGBA8_UINT] = {GL_RGBA8UI, GL_RGBA_INTEGER, GL_UNSIGNED_BYTE, 4, false, false, true,
                            false},
    [RHI_FMT_R8_UNORM] = {GL_R8, GL_RED, GL_UNSIGNED_BYTE, 1, false, false, false, false},
    [RHI_FMT_R8_UINT] = {GL_R8UI, GL_RED_INTEGER, GL_UNSIGNED_BYTE, 1, false, false, true, false},
    [RHI_FMT_R16_UINT] = {GL_R16UI, GL_RED_INTEGER, GL_UNSIGNED_SHORT, 2, false, false, true,
                          false},
    [RHI_FMT_RGBA16F] = {GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, 8, false, false, false, false},
    [RHI_FMT_D32F] = {GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT, GL_FLOAT, 4, true, false, false,
                      false},
    [RHI_FMT_D32F_S8] = {GL_DEPTH32F_STENCIL8, GL_DEPTH_STENCIL, GL_FLOAT_32_UNSIGNED_INT_24_8_REV,
                         8, true, true, false, false},
    [RHI_FMT_BGRA8_UNORM] = {GL_RGBA8, GL_BGRA, GL_UNSIGNED_BYTE, 4, false, false, false, false},
    [RHI_FMT_BC1_UNORM] = {GL_COMPRESSED_RGBA_S3TC_DXT1_EXT, 0, 0, 8, false, false, false, true},
    [RHI_FMT_BC2_UNORM] = {GL_COMPRESSED_RGBA_S3TC_DXT3_EXT, 0, 0, 16, false, false, false, true},
    [RHI_FMT_BC3_UNORM] = {GL_COMPRESSED_RGBA_S3TC_DXT5_EXT, 0, 0, 16, false, false, false, true},
    [RHI_FMT_BC7_UNORM] = {GL_COMPRESSED_RGBA_BPTC_UNORM, 0, 0, 16, false, false, false, true},
    [RHI_FMT_R32_UINT] = {GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, 4, false, false, true, false},
    [RHI_FMT_RGBA32_UINT] = {GL_RGBA32UI, GL_RGBA_INTEGER, GL_UNSIGNED_INT, 16, false, false, true,
                             false},
    [RHI_FMT_RGBA16_UINT] = {GL_RGBA16UI, GL_RGBA_INTEGER, GL_UNSIGNED_SHORT, 8, false, false, true,
                             false},
};

const GlFormat *gl_format(RhiFormat f)
{
    return &s_formats[(f > RHI_FMT_UNKNOWN && f < RHI_FMT_COUNT) ? f : RHI_FMT_UNKNOWN];
}

static void gl_label(GLenum kind, GLuint name, const char *debugName)
{
    if (g_gl.debug && debugName && name) {
        glf.ObjectLabel(kind, name, -1, debugName);
    }
}

/* ----------------------------------------------------- deferred deletes */
static void gl_delete_now(uint8_t kind, GLuint name)
{
    switch (kind) {
    case GL_GARBAGE_BUFFER:
        gl_forget_units();
        glf.DeleteBuffers(1, &name);
        break;
    case GL_GARBAGE_TEXTURE:
        gl_fbo_forget_texture(name);
        gl_forget_units();
        glf.DeleteTextures(1, &name);
        break;
    case GL_GARBAGE_SAMPLER:
        gl_forget_units();
        glf.DeleteSamplers(1, &name);
        break;
    case GL_GARBAGE_PROGRAM:
        glf.DeleteProgram(name);
        break;
    case GL_GARBAGE_PIPELINE:
        glf.DeleteProgramPipelines(1, &name);
        break;
    case GL_GARBAGE_VAO:
        glf.DeleteVertexArrays(1, &name);
        break;
    case GL_GARBAGE_FRAMEBUFFER:
        glf.DeleteFramebuffers(1, &name);
        break;
    default:
        break;
    }
}

void gl_defer(uint8_t kind, GLuint name)
{
    if (!name || !g_gl.initialised) {
        return;
    }
    GlFrame *f = gl_cur_frame();
    if (f->garbageCount == f->garbageCap) {
        const uint32_t cap = f->garbageCap ? f->garbageCap * 2u : 256u;
        GlGarbage *g = realloc(f->garbage, cap * sizeof(*g));
        if (!g) {
            /* GL keeps the object for the queued commands that use it;
             * only its name can come back early */
            static uint32_t s_oom;
            if (gl_log_rate(&s_oom)) {
                GL_LOG("out of memory for deferred deletes: deleting at once (%u so far)", s_oom);
            }
            gl_delete_now(kind, name);
            return;
        }
        f->garbage = g;
        f->garbageCap = cap;
    }
    f->garbage[f->garbageCount].kind = kind;
    f->garbage[f->garbageCount].name = name;
    f->garbageCount++;
}

void gl_destroy_garbage(GlFrame *f)
{
    for (uint32_t i = 0; i < f->garbageCount; i++) {
        gl_delete_now(f->garbage[i].kind, f->garbage[i].name);
    }
    f->garbageCount = 0;
}

/* --------------------------------------------------------------- buffers */
GlBuffer *gl_get_buffer(RhiBuffer b)
{
    return d3dp_pool_get(&g_gl.buffers, b.id);
}

static RhiBuffer createBuffer(const RhiBufferDesc *desc);

/* timed into RhiStats.createNs */
RhiBuffer rhi_create_buffer(const RhiBufferDesc *desc)
{
    const uint64_t t0 = gl_now_ns();
    const RhiBuffer b = createBuffer(desc);
    g_gl.counts.createNs += gl_now_ns() - t0;
    return b;
}

/* Immutable storage (glBufferStorage): UPLOAD is mapped for writing,
 * READBACK for reading, both persistent and coherent, once at creation
 * (rhi.h: the same pointer each time); DEVICE buffers are written by
 * copies only. */
static RhiBuffer createBuffer(const RhiBufferDesc *desc)
{
    RhiBuffer out = {0};
    if (!desc || desc->size == 0 || !g_gl.initialised) {
        return out;
    }
    GlBuffer *b = NULL;
    const uint32_t id = d3dp_pool_alloc(&g_gl.buffers, (void **)&b);
    if (!id) {
        GL_LOG("buffer pool full");
        return out;
    }
    memset(b, 0, sizeof(*b));
    const uint64_t size = d3dp_align_up(desc->size, 16u);
    GLbitfield flags = 0;
    if (desc->memory == RHI_MEM_UPLOAD) {
        flags = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
        if (gl_upload_map_read()) {
            flags |= GL_MAP_READ_BIT; /* the texture uploads' client memory (gl_upload.c) */
        }
    } else if (desc->memory == RHI_MEM_READBACK) {
        flags = GL_MAP_READ_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
    }
    gl_check("before rhi_create_buffer");
    glf.GenBuffers(1, &b->name);
    glf.BindBuffer(GL_COPY_WRITE_BUFFER, b->name);
    b->size = size;
    b->usage = desc->usage;
    b->memory = desc->memory;
    /* OpenGL ES without buffer storage: a mutable buffer and a CPU copy
       (gl_es_fall.c) */
    const bool copies = (g_gl.esFall & GL_ES_FALL_BUFFER_COPIES) != 0;
    bool made = true;
    if (copies) {
        made = gl_es_fall_buffer_make(b, size);
    } else {
        glf.BufferStorage(GL_COPY_WRITE_BUFFER, (GLsizeiptr)size, NULL, flags);
        if (flags) {
            b->mapped = glf.MapBufferRange(GL_COPY_WRITE_BUFFER, 0, (GLsizeiptr)size, flags);
        }
    }
    glf.BindBuffer(GL_COPY_WRITE_BUFFER, 0);
    if (!gl_check("rhi_create_buffer") || !made || (flags && !b->mapped)) {
        GL_LOG("buffer %s: %llu bytes not made", desc->debugName ? desc->debugName : "?",
               (unsigned long long)size);
        glf.DeleteBuffers(1, &b->name);
        free(b->shadow);
        d3dp_pool_release(&g_gl.buffers, id);
        return out;
    }
    gl_es_fall_buffer_made(b, id);
    gl_label(GL_BUFFER, b->name, desc->debugName);
    g_gl.counts.buffersCreated++;
    out.id = id;
    return out;
}

void rhi_destroy_buffer(RhiBuffer h)
{
    GlBuffer *b = gl_get_buffer(h);
    if (!b) {
        return;
    }
    gl_es_fall_buffer_gone(b);            /* OpenGL ES replacements: its copy, its vertex texture */
    gl_defer(GL_GARBAGE_BUFFER, b->name); /* deleting it unmaps it */
    g_gl.counts.buffersDestroyed++;
    d3dp_pool_release(&g_gl.buffers, h.id);
}

void *rhi_map_buffer(RhiBuffer h)
{
    GlBuffer *b = gl_get_buffer(h);
    if (b && b->shadow) {
        gl_es_fall_map(b); /* OpenGL ES without buffer storage: a read-back copied out */
    }
    return b ? b->mapped : NULL;
}

void rhi_unmap_buffer(RhiBuffer h)
{
    (void)h; /* persistently mapped and coherent */
}

/* rhi.h: the GPU reads the mapped memory itself, so there is nothing to
 * write at a submit (Direct3D 11 uses the mark); OpenGL ES's replacements
 * send the bytes under it (gl_es_fall.c) */
void rhi_buffer_note_written(RhiBuffer h, uint64_t hi)
{
    GlBuffer *b = g_gl.esFall ? gl_get_buffer(h) : NULL;
    if (b) {
        gl_es_fall_note(b, hi);
    }
}

/* -------------------------------------------------------------- textures */
GlTexture *gl_get_texture(RhiTexture t)
{
    return d3dp_pool_get(&g_gl.textures, t.id);
}

/* the levels a w x h chain can have */
static uint32_t gl_max_levels(uint32_t w, uint32_t h)
{
    uint32_t m = w > h ? w : h, n = 1;
    while (m > 1u) {
        m >>= 1;
        n++;
    }
    return n;
}

/* A texture's own sampling state, in force where no sampler object is
 * bound (integer, multisampled and UINT-view textures, a group without a
 * sampler): point sampling, clamped, its levels only; integer textures are
 * incomplete under any filter but NEAREST. */
static void gl_texture_params(GLenum target, uint32_t mips)
{
    if (target != GL_TEXTURE_2D) {
        return; /* multisampled textures take no sampling state */
    }
    glf.TexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glf.TexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glf.TexParameteri(target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glf.TexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glf.TexParameteri(target, GL_TEXTURE_BASE_LEVEL, 0);
    glf.TexParameteri(target, GL_TEXTURE_MAX_LEVEL, (GLint)(mips - 1u));
}

static RhiTexture createTexture(const RhiTextureDesc *desc, bool backbuffer);
static GLenum gl_stencil_view_internal(GLenum internal);
static void gl_storage_range_note(uint64_t size, GLuint name);
static char *gl_fake_dual_lost(char *text, const char *name);

/* timed into RhiStats.createNs */
RhiTexture rhi_create_texture(const RhiTextureDesc *desc)
{
    const uint64_t t0 = gl_now_ns();
    const RhiTexture t = createTexture(desc, false);
    g_gl.counts.createNs += gl_now_ns() - t0;
    return t;
}

static RhiTexture createTexture(const RhiTextureDesc *desc, bool backbuffer)
{
    RhiTexture out = {0};
    if (!desc || desc->format <= RHI_FMT_UNKNOWN || desc->format >= RHI_FMT_COUNT ||
        desc->width == 0 || desc->height == 0 || !g_gl.initialised) {
        return out;
    }
    const GlFormat *fm = gl_format(desc->format);
    if (fm->block && (!g_gl.limits.bcTextures ||
                      (desc->usage & (RHI_TEX_RENDER_TARGET | RHI_TEX_DEPTH_STENCIL)))) {
        /* texture packs: BC needs s3tc and bptc (RhiLimits.bcTextures) and
         * is sampled and copied into only, never drawn to */
        return out;
    }
    if (desc->width > g_gl.limits.maxTextureSize || desc->height > g_gl.limits.maxTextureSize) {
        GL_LOG("rhi_create_texture %s: %ux%u is over the limit %u",
               desc->debugName ? desc->debugName : "?", desc->width, desc->height,
               g_gl.limits.maxTextureSize);
        return out;
    }
    uint32_t mips = desc->mipLevels ? desc->mipLevels : 1u;
    const uint32_t samples = desc->samples > 1u ? desc->samples : 1u;
    if (samples > 1u &&
        ((g_gl.limits.msaaCounts & samples) == 0u || (samples & (samples - 1u)) != 0u ||
         mips != 1u || !(desc->usage & (RHI_TEX_RENDER_TARGET | RHI_TEX_DEPTH_STENCIL)))) {
        GL_LOG("rhi_create_texture: %u samples not taken", samples);
        return out;
    }
    if (mips > gl_max_levels(desc->width, desc->height)) {
        GL_LOG("rhi_create_texture %s: %u levels for %ux%u; %u made",
               desc->debugName ? desc->debugName : "?", mips, desc->width, desc->height,
               gl_max_levels(desc->width, desc->height));
        mips = gl_max_levels(desc->width, desc->height);
    }
    GlTexture *t = NULL;
    const uint32_t id = d3dp_pool_alloc(&g_gl.textures, (void **)&t);
    if (!id) {
        GL_LOG("texture pool full");
        return out;
    }
    memset(t, 0, sizeof(*t));
    snprintf(t->debugName, sizeof t->debugName, "%s", desc->debugName ? desc->debugName : "?");
    t->target = samples > 1u ? GL_TEXTURE_2D_MULTISAMPLE : GL_TEXTURE_2D;
    gl_check("before rhi_create_texture");
    glf.ActiveTexture(GL_TEXTURE0); /* the scratch unit (gl_internal.h) */
    glf.GenTextures(1, &t->name);
    glf.BindTexture(t->target, t->name);
    if (samples > 1u) {
        glf.TexStorage2DMultisample(t->target, (GLsizei)samples, fm->internal, (GLsizei)desc->width,
                                    (GLsizei)desc->height, GL_TRUE);
    } else {
        glf.TexStorage2D(t->target, (GLsizei)mips, fm->internal, (GLsizei)desc->width,
                         (GLsizei)desc->height);
    }
    gl_texture_params(t->target, mips);
    glf.BindTexture(t->target, 0);
    bool ok = gl_check("rhi_create_texture");
    if (ok && !backbuffer) {
        gl_poison_texture(t->name, t->target, desc->format, mips);
    }
    /* the RGBA8_UINT view of an RGBA8 texture (RHI_ASPECT_UINT): the same
     * texels read as integers, without a float conversion */
    if (ok && (desc->usage & RHI_TEX_UINT_VIEW) && desc->format == RHI_FMT_RGBA8_UNORM &&
        g_gl.limits.uintView) {
        glf.GenTextures(1, &t->uintView);
        glf.TextureView(t->uintView, t->target, t->name, GL_RGBA8UI, 0, mips, 0, 1);
        glf.BindTexture(t->target, t->uintView);
        gl_texture_params(t->target, mips);
        glf.BindTexture(t->target, 0);
        ok = gl_check("rhi_create_texture (UINT view)");
    }
    /* the stencil read (RHI_ASPECT_STENCIL: the shadow count's one draw): a
     * view of the same depth-stencil storage whose texture mode is the
     * stencil index, so a usampler2D reads the 8-bit value in red; the
     * texture itself keeps the depth mode the fog samples.  Optional: a
     * driver that refuses the view keeps the texture, and
     * RhiLimits.stencilView goes false for the context (logged once),
     * which turns the one draw off (rd_shadow_one.c: the seven draws) */
    if (ok && desc->format == RHI_FMT_D32F_S8 && (desc->usage & RHI_TEX_SAMPLED) && samples <= 1u &&
        g_gl.limits.stencilView && !g_gl.stencilByMode) {
        glf.GenTextures(1, &t->stencilView);
        glf.TextureView(t->stencilView, t->target, t->name, gl_stencil_view_internal(fm->internal),
                        0, mips, 0, 1);
        glf.BindTexture(t->target, t->stencilView);
        gl_texture_params(t->target, mips);
        glf.TexParameteri(t->target, GL_DEPTH_STENCIL_TEXTURE_MODE, GL_STENCIL_INDEX);
        glf.BindTexture(t->target, 0);
        if (!gl_check("rhi_create_texture (stencil view)")) {
            glf.DeleteTextures(1, &t->stencilView);
            t->stencilView = 0;
            g_gl.limits.stencilView = false;
            GL_LOG("texture %s: the stencil view was not made: no stencil views on this context "
                   "from now (the shadow count takes the seven draws)",
                   desc->debugName ? desc->debugName : "?");
        }
    }
    if (!ok) {
        GL_LOG("texture %s: %ux%u format %d, %u levels, %u samples not made",
               desc->debugName ? desc->debugName : "?", desc->width, desc->height,
               (int)desc->format, mips, samples);
        if (t->uintView) {
            glf.DeleteTextures(1, &t->uintView);
        }
        if (t->stencilView) {
            glf.DeleteTextures(1, &t->stencilView);
        }
        glf.DeleteTextures(1, &t->name);
        d3dp_pool_release(&g_gl.textures, id);
        return out;
    }
    t->format = desc->format;
    t->width = desc->width;
    t->height = desc->height;
    t->mips = mips;
    t->samples = samples;
    t->usage = desc->usage;
    t->backbuffer = backbuffer;
    gl_label(GL_TEXTURE, t->name, desc->debugName);
    if (!backbuffer) {
        g_gl.counts.texturesCreated++;
    }
    out.id = id;
    return out;
}

void rhi_destroy_texture(RhiTexture h)
{
    GlTexture *t = gl_get_texture(h);
    if (!t || t->backbuffer) {
        return; /* the swapchain's image is gl_swapchain.c's */
    }
    gl_defer(GL_GARBAGE_TEXTURE, t->uintView);
    gl_defer(GL_GARBAGE_TEXTURE, t->stencilView);
    gl_defer(GL_GARBAGE_TEXTURE, t->name);
    for (uint32_t i = 0; i < t->esPoolN && i < GL_TEX_POOL; i++) {
        if (t->esPool[i] != t->name) {
            gl_defer(GL_GARBAGE_TEXTURE, t->esPool[i]); /* the uploads' other storages */
        }
    }
    g_gl.counts.texturesDestroyed++;
    d3dp_pool_release(&g_gl.textures, h.id);
}

uint32_t gl_register_backbuffer(uint32_t w, uint32_t h)
{
    RhiTextureDesc d;
    memset(&d, 0, sizeof(d));
    d.width = w;
    d.height = h;
    d.mipLevels = 1;
    d.format = RHI_FMT_RGBA8_UNORM;
    d.usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC | RHI_TEX_COPY_DST;
    d.debugName = "backbuffer";
    return createTexture(&d, true).id;
}

void gl_release_backbuffer(uint32_t id)
{
    RhiTexture h = {id};
    GlTexture *t = gl_get_texture(h);
    if (!t) {
        return;
    }
    /* the device is idle (gl_swapchain.c): deleted now */
    gl_delete_now(GL_GARBAGE_TEXTURE, t->name);
    d3dp_pool_release(&g_gl.textures, id);
}

/* -------------------------------------------------------------- samplers */
GlSampler *gl_get_sampler(RhiSampler s)
{
    return d3dp_pool_get(&g_gl.samplers, s.id);
}

RhiSampler rhi_create_sampler(const RhiSamplerDesc *desc)
{
    RhiSampler out = {0};
    if (!desc || !g_gl.initialised) {
        return out;
    }
    GlSampler *s = NULL;
    const uint32_t id = d3dp_pool_alloc(&g_gl.samplers, (void **)&s);
    if (!id) {
        GL_LOG("sampler pool full (%u)", g_gl.samplers.cap);
        return out;
    }
    memset(s, 0, sizeof(*s));
    gl_check("before rhi_create_sampler"); /* an earlier error is not the sampler's */
    glf.GenSamplers(1, &s->name);
    const bool minLinear = desc->min == RHI_FILTER_LINEAR;
    const bool mipLinear = desc->mip == RHI_FILTER_LINEAR;
    const GLenum minFilter =
        minLinear ? (mipLinear ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR_MIPMAP_NEAREST)
                  : (mipLinear ? GL_NEAREST_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_NEAREST);
    glf.SamplerParameteri(s->name, GL_TEXTURE_MIN_FILTER, (GLint)minFilter);
    glf.SamplerParameteri(s->name, GL_TEXTURE_MAG_FILTER,
                          desc->mag == RHI_FILTER_LINEAR ? GL_LINEAR : GL_NEAREST);
    const GLint wrap[2] = {GL_REPEAT, GL_CLAMP_TO_EDGE};
    glf.SamplerParameteri(s->name, GL_TEXTURE_WRAP_S, wrap[desc->s & 1]);
    glf.SamplerParameteri(s->name, GL_TEXTURE_WRAP_T, wrap[desc->t & 1]);
    glf.SamplerParameteri(s->name, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    if (!gl_profile_es()) {
        glf.SamplerParameterf(s->name, GL_TEXTURE_LOD_BIAS, desc->lodBias);
    } else if (desc->lodBias != 0.0f) {
        /* OpenGL ES samplers have no LOD bias */
        static bool s_biasSaid;
        if (!s_biasSaid) {
            s_biasSaid = true;
            GL_LOG("OpenGL ES: a sampler with LOD bias %.3f made without it (no LOD bias on "
                   "OpenGL ES samplers; reported once)",
                   (double)desc->lodBias);
        }
    }
    s->filters = minLinear || mipLinear || desc->mag == RHI_FILTER_LINEAR;
    glf.SamplerParameterf(s->name, GL_TEXTURE_MIN_LOD, desc->minLod);
    glf.SamplerParameterf(s->name, GL_TEXTURE_MAX_LOD, desc->maxLod);
    glf.SamplerParameteri(s->name, GL_TEXTURE_COMPARE_MODE, GL_NONE);
    if (g_gl.hasAnisotropy) {
        float a = desc->maxAnisotropy;
        if (a < 1.0f) {
            a = 1.0f;
        }
        if (a > g_gl.limits.maxAnisotropy) {
            a = g_gl.limits.maxAnisotropy;
        }
        glf.SamplerParameterf(s->name, GL_TEXTURE_MAX_ANISOTROPY, a);
    }
    if (!gl_check("rhi_create_sampler")) {
        glf.DeleteSamplers(1, &s->name);
        d3dp_pool_release(&g_gl.samplers, id);
        return out;
    }
    out.id = id;
    return out;
}

void rhi_destroy_sampler(RhiSampler h)
{
    GlSampler *s = gl_get_sampler(h);
    if (!s) {
        return;
    }
    gl_defer(GL_GARBAGE_SAMPLER, s->name); /* a bind group of this frame may hold it */
    d3dp_pool_release(&g_gl.samplers, h.id);
}

/* --------------------------------------------------------------- shaders
 * Each shader is a separable program of its stage (glCreateShaderProgramv:
 * compile and link in one), so a pipeline pairs two programs in a program
 * pipeline object without a link of its own. */
GlShader *gl_get_shader(RhiShader s)
{
    return d3dp_pool_get(&g_gl.shaders, s.id);
}

/* The text of a description: the table's deflated GLSL (textSize its
 * length), or plain GLSL text with textSize 0 (the tests).  malloc'd. */
static char *gl_es_shader_text(char *text, const char *name);
static char *gl_strdup(const char *text);
static void gl_es_texture_sampler(const GlFormat *fm, GLuint *sampler, const RhiBindGroupDesc *d,
                                  const D3dpLayout *l, uint32_t slot);
static bool gl_es_readback(GlTexture *t, const GlFormat *fm, void *dst, uint32_t pitch);

static char *gl_shader_text(const RhiShaderDesc *desc)
{
    const char *bytes = (const char *)desc->bytecode;
    if (!bytes || desc->bytecodeSize == 0) {
        return NULL;
    }
    if (desc->textSize > 0) {
        /* the ES column's text on OpenGL ES (it must start #version 320 es) */
        return gl_profile_es() ? rhi_gl_inflate_glsl_es(bytes, desc->bytecodeSize, desc->textSize)
                               : rhi_gl_inflate_glsl(bytes, desc->bytecodeSize, desc->textSize);
    }
    if (desc->bytecodeSize < 8 || memcmp(bytes, "#version", 8) != 0) {
        return NULL;
    }
    size_t n = desc->bytecodeSize;
    while (n > 0 && bytes[n - 1] == '\0') {
        n--;
    }
    char *t = malloc(n + 1);
    if (t) {
        memcpy(t, bytes, n);
        t[n] = '\0';
    }
    return t;
}

/* A separable vertex program's built-in outputs go through gl_PerVertex,
 * which strict drivers want redeclared; inserted after the leading
 * preprocessor lines (#version, #extension, their #if guards) when the
 * text has none of its own and uses no clip or cull distance. */
static char *gl_redeclare_per_vertex(char *text)
{
    static const char block[] = "out gl_PerVertex\n{\n    vec4 gl_Position;\n"
                                "    float gl_PointSize;\n};\n";
    if (strstr(text, "gl_PerVertex") || strstr(text, "gl_ClipDistance") ||
        strstr(text, "gl_CullDistance")) {
        return text;
    }
    /* the first line that is neither blank nor a preprocessor line */
    const char *p = text;
    while (*p) {
        const char *q = p;
        while (*q == ' ' || *q == '\t') {
            q++;
        }
        if (*q != '#' && *q != '\n' && *q != '\r' && *q != '\0') {
            break;
        }
        const char *nl = strchr(p, '\n');
        p = nl ? nl + 1 : p + strlen(p);
    }
    const size_t at = (size_t)(p - text), len = strlen(text), add = sizeof(block) - 1u;
    char *out = malloc(len + add + 1u);
    if (!out) {
        return text;
    }
    memcpy(out, text, at);
    memcpy(out + at, block, add);
    memcpy(out + at + add, text + at, len - at + 1u);
    free(text);
    return out;
}

/* The vertex program's main wrapped so that gl_Position.y is negated after
 * it (every return included): the device draws with GL_LOWER_LEFT clip
 * control (gl_device.c gl_defaults), whose window y runs the same way as
 * the renderer's D3D-style clip y only with that negation.  The text's own
 * main is renamed by a #define after the #version line. */
static char *gl_flip_vertex_y(char *text)
{
    static const char rename[] = "#define main ico_gl_vertex_main\n";
    static const char tail[] = "\n#undef main\nvoid main()\n{\n    ico_gl_vertex_main();\n"
                               "    gl_Position.y = -gl_Position.y;\n}\n";
    const char *nl = strchr(text, '\n');
    if (!nl) {
        return text;
    }
    const size_t at = (size_t)(nl + 1 - text), len = strlen(text);
    const size_t addR = sizeof(rename) - 1u, addT = sizeof(tail) - 1u;
    char *out = malloc(len + addR + addT + 1u);
    if (!out) {
        return text;
    }
    memcpy(out, text, at);
    memcpy(out + at, rename, addR);
    memcpy(out + at + addR, text + at, len - at);
    memcpy(out + len + addR, tail, addT + 1u);
    free(text);
    return out;
}

RhiShader rhi_create_shader(const RhiShaderDesc *desc)
{
    RhiShader out = {0};
    static uint32_t s_failures;
    const char *name = desc && desc->debugName ? desc->debugName : "?";
    if (!desc || !g_gl.initialised) {
        return out;
    }
    char *text = gl_shader_text(desc);
    if (!text) {
        if (gl_log_rate(&s_failures)) {
            if (desc->textSize) {
                GL_LOG("shader %s: the GLSL (%zu bytes) does not inflate to %zu bytes", name,
                       desc->bytecodeSize, desc->textSize);
            } else {
                GL_LOG("shader %s: no GLSL (%zu bytes, neither deflated with its length nor text "
                       "starting #version)",
                       name, desc->bytecodeSize);
            }
        }
        return out;
    }
    const uint32_t textBytes = (uint32_t)strlen(text);
    uint32_t vsbPoints = 0;
    if (gl_profile_es()) {
        /* OpenGL ES: an ES 3.1 context takes #version 310 es with the
         * extensions the text uses (gl_glsl.h; precise through the
         * gpu_shader5 the device offers), no gl_PerVertex redeclaration
         * (ESSL has none without shader_io_blocks); the y flip as on desktop */
        /* the replacements for what the device lacks first (gl_es_fall.c:
           their `precise` seen by the 3.1 rewrite; a vertex text they wrap
           has the y negation in its wrapper) */
        bool wrapped = false;
        text = gl_es_fall_text(text, desc->stage == RHI_STAGE_VERTEX, name, &vsbPoints, &wrapped);
        if (!text && g_gl.esFall) {
            return out; /* its line said why */
        }
        text = gl_es_shader_text(text, name);
        if (text && desc->stage == RHI_STAGE_VERTEX && !wrapped) {
            text = gl_flip_vertex_y(text);
        }
        if (!text) {
            GL_LOG("shader %s: no memory for its GLSL", name);
            return out;
        }
        /* a second blend output on a device without dual-source blending:
           the caller takes the _nodual twin there (the renderer's two-pass
           form), so asking for this one is its mistake, refused and named
           (the driver would compile it under its own extension list) */
        if (!g_gl.limits.dualSourceBlend && strstr(text, "GL_EXT_blend_func_extended")) {
            GL_LOG("shader %s: refused: it has a second blend output and this device has no "
                   "dual-source blending (the caller takes its _nodual twin)",
                   name);
            free(text);
            return out;
        }
    } else if (desc->stage == RHI_STAGE_VERTEX) {
        text = gl_flip_vertex_y(gl_redeclare_per_vertex(text));
    }
    /* a 4.2 context: the version line #version 420 with the extensions the
     * text uses (gl_glsl.h); on 4.3 or later (and on OpenGL ES) the text as
     * it is, the same bytes */
    unsigned needs = 0;
    bool rewritten = false;
    if (!gl_profile_es()) {
        text = rhi_gl_glsl_for_version(text, g_gl.major, g_gl.minor, &needs, &rewritten);
    }
    if (!text) {
        GL_LOG("shader %s: no memory for its GLSL", name);
        return out;
    }
    if (rewritten && g_gl.glslRewritten++ == 0) {
        char exts[160] = "";
        size_t el = 0;
        for (unsigned i = 0; i < RHI_GL_GLSL_EXT_COUNT && el < sizeof exts; i++) {
            if (needs & (1u << i)) {
                const int k = snprintf(exts + el, sizeof exts - el, "%s%s", el ? ", " : "",
                                       rhi_gl_glsl_ext_name(1u << i));
                el += k > 0 ? (size_t)k : 0u;
            }
        }
        GL_LOG_DIRECT("GLSL on the OpenGL 4.2 context: each shader's #version 430 written as "
                      "#version 420 with an #extension line for each extension its text uses "
                      "(the first, %s: %s)",
                      name, el ? exts : "none");
    }
    text = gl_fake_dual_lost(text, name); /* the tests' ICO_GL_FAKE_DUAL_LOST */
    /* ICO_RHI_GL_TEXT_FIX and RhiShaderDesc.textFix (gl_es_fix.c) */
    text = text ? gl_es_text_fix(text, name, desc->textFix) : NULL;
    if (!text) {
        GL_LOG("shader %s: no memory for its GLSL", name);
        return out;
    }
    const GLenum type = desc->stage == RHI_STAGE_VERTEX ? GL_VERTEX_SHADER : GL_FRAGMENT_SHADER;
    /* OpenGL ES: the text kept for the pipelines' pairing (gl_es_iface.h) */
    char *esText = NULL;
    if (gl_profile_es()) {
        esText = gl_strdup(text);
        if (!esText) {
            GL_LOG("shader %s: no memory for its GLSL", name);
            free(text);
            return out;
        }
    }
    /* one the caller draws with only later: queued on the after-the-start
       thread, the handle returned at once (gl_compile.c; NULL: compiled
       now, as any other) */
    if (desc->later) {
        struct GlJob *job = gl_compile_later_post(type, text, name);
        if (job) {
            GlShader *s = NULL;
            const uint32_t id = d3dp_pool_alloc(&g_gl.shaders, (void **)&s);
            if (!id) {
                GL_LOG("shader pool full (%u)", g_gl.shaders.cap);
                gl_compile_later_forget(job);
                free(esText);
                return out;
            }
            s->program = 0;
            s->stage = desc->stage;
            s->job = job;
            s->esText = esText;
            snprintf(s->name, sizeof s->name, "%s", name);
            s->textBytes = textBytes;
            s->esVsbPoints = vsbPoints;
            out.id = id;
            return out;
        }
    }
    /* one of the start-up set: the progress screen (gl_start_screen.c) */
    gl_start_screen_shader(desc->planIndex, desc->planTotal);
    /* on the compile thread when the window set its wait hooks, held to
     * their limit (gl_compile.c); text is taken */
    GLint linked = GL_FALSE;
    char log[2048];
    const GLuint program =
        gl_compile_program(type, text, name, &linked, log, sizeof(log), desc->planIndex);
    if (!program || linked != GL_TRUE) {
        if (g_gl.compileStalled && !program) {
            /* the one given up on says so; the rest are not tried, counted
               in the summary's "M not tried after it" (gl_compile.c), not a
               line each (issue 233's log: 111 lines) */
            if (strcmp(name, g_gl.stalledName) == 0) {
                GL_LOG("shader %s: not made (the driver stalled compiling it; OpenGL does not "
                       "start)",
                       name);
            }
            return out;
        }
        if (gl_log_rate(&s_failures)) {
            size_t n = strlen(log);
            while (n > 0 && (log[n - 1] == '\n' || log[n - 1] == '\r')) {
                log[--n] = '\0';
            }
            GL_LOG("shader %s: %s", name, log[0] ? log : "the program was not made");
        }
        if (program) {
            glf.DeleteProgram(program);
        }
        free(esText);
        gl_check("rhi_create_shader");
        return out;
    }
    GlShader *s = NULL;
    const uint32_t id = d3dp_pool_alloc(&g_gl.shaders, (void **)&s);
    if (!id) {
        GL_LOG("shader pool full (%u)", g_gl.shaders.cap);
        glf.DeleteProgram(program);
        free(esText);
        return out;
    }
    s->program = program;
    s->stage = desc->stage;
    s->job = NULL;
    s->esText = esText;
    snprintf(s->name, sizeof s->name, "%s", name);
    s->textBytes = textBytes;
    s->esVsbPoints = vsbPoints;
    gl_label(GL_PROGRAM, program, desc->debugName);
    out.id = id;
    return out;
}

void rhi_destroy_shader(RhiShader h)
{
    GlShader *s = gl_get_shader(h);
    if (!s) {
        return;
    }
    if (s->job) {
        /* never taken by a pipeline: its compile dropped or its program
           deleted (gl_compile.c) */
        gl_compile_later_forget(s->job);
        s->job = NULL;
    }
    /* a program pipeline made with it may still be in use this frame */
    if (s->program) {
        gl_defer(GL_GARBAGE_PROGRAM, s->program);
    }
    if (s->esText) {
        gl_es_pairs_forget(h.id); /* OpenGL ES: its pairs' own programs */
        free(s->esText);
        s->esText = NULL;
    }
    d3dp_pool_release(&g_gl.shaders, h.id);
}

/* ----------------------------------------------------- bind group layouts
 * d3d12_plan.h's layout rules: at most 16 slots, 4 dynamic uniforms ranked
 * in ascending slot order (their bind-time offsets' order), one binding per
 * register.  An input attachment only with RhiLimits.localRead (OpenGL
 * ES's framebuffer fetch, gl_es_local.c): the shader reads the pass's
 * attachment itself, so the slot has no OpenGL object and is left out of
 * the layout (its binding in a group ignored). */
GlLayout *gl_get_layout(RhiBindGroupLayout l)
{
    return d3dp_pool_get(&g_gl.layouts, l.id);
}

RhiBindGroupLayout rhi_create_bind_group_layout(const RhiBindGroupLayoutDesc *desc)
{
    RhiBindGroupLayout out = {0};
    if (!desc || !g_gl.initialised) {
        return out;
    }
    D3dpLayout l;
    RhiBindSlot kept[D3DP_MAX_SLOTS];
    uint32_t keptCount = 0;
    bool fits = desc->slotCount <= D3DP_MAX_SLOTS && (desc->slots || !desc->slotCount);
    for (uint32_t i = 0; fits && i < desc->slotCount; i++) {
        if (desc->slots[i].type == RHI_BIND_INPUT_ATTACHMENT && g_gl.limits.localRead) {
            continue;
        }
        kept[keptCount++] = desc->slots[i];
    }
    if (!fits || !d3dp_layout_build(kept, keptCount, &l)) {
        GL_LOG("bind group layout %s: invalid", desc->debugName ? desc->debugName : "?");
        return out;
    }
    GlLayout *gl = NULL;
    const uint32_t id = d3dp_pool_alloc(&g_gl.layouts, (void **)&gl);
    if (!id) {
        GL_LOG("bind group layout pool full (%u)", g_gl.layouts.cap);
        return out;
    }
    gl->l = l;
    out.id = id;
    return out;
}

void rhi_destroy_bind_group_layout(RhiBindGroupLayout h)
{
    d3dp_pool_release(&g_gl.layouts, h.id); /* nothing on the GPU */
}

/* ---------------------------------------------------- transient bind groups
 * The frame slot's arena (gl_internal.h, "bind groups"): reset when the
 * slot is recycled (rhi_wait_frame).  Handle id: (frame tag << 20) |
 * (index + 1). */
GlBindGroup *gl_get_bind_group(RhiBindGroup g)
{
    GlFrame *f = gl_cur_frame();
    const uint32_t idx = g.id & D3DP_INDEX_MASK;
    if (idx == 0 || idx > f->groupCount || (g.id >> D3DP_GEN_SHIFT) != gl_frame_tag()) {
        return NULL;
    }
    return &f->groups[idx - 1];
}

static const RhiBinding *gl_find_binding(const RhiBindGroupDesc *d, uint32_t slot, RhiBindType type)
{
    for (uint32_t i = 0; i < d->bindingCount; i++) {
        if (d->bindings[i].slot == slot && d->bindings[i].type == type) {
            return &d->bindings[i];
        }
    }
    return NULL;
}

/* The sampler a texture at slot t samples through: the group's sampler at
 * slot t, else its lowest sampler slot (GLSL's combined samplers name no
 * sampler register; the game's shaders pair s1 with each texture they
 * filter); 0 when the group has none. */
static GLuint gl_texture_sampler(const RhiBindGroupDesc *d, const D3dpLayout *l, uint32_t slot)
{
    const RhiBinding *b = NULL;
    for (uint32_t i = 0; i < l->slotCount; i++) {
        const RhiBindSlot *s = &l->slots[i];
        if (s->type != RHI_BIND_SAMPLER) {
            continue;
        }
        const RhiBinding *c = gl_find_binding(d, s->slot, RHI_BIND_SAMPLER);
        if (!c || !gl_get_sampler(c->sampler)) {
            continue;
        }
        if (s->slot == slot) {
            b = c;
            break;
        }
        if (!b || c->slot < b->slot) {
            b = c;
        }
    }
    GlSampler *smp = b ? gl_get_sampler(b->sampler) : NULL;
    return smp ? smp->name : 0u;
}

/* A zeroed buffer bound where a uniform or storage slot has no usable
 * binding, so a shader that reads it reads zeros as on D3D12's null
 * views (64 KiB: GL_MAX_UNIFORM_BLOCK_SIZE's usual value; made at the
 * first need). */
#define GL_NULL_BUFFER_SIZE 65536u

static GLuint gl_null_buffer(void)
{
    if (g_gl.nullBuffer) {
        return g_gl.nullBuffer;
    }
    void *zeros = calloc(1, GL_NULL_BUFFER_SIZE);
    if (!zeros) {
        return 0;
    }
    glf.GenBuffers(1, &g_gl.nullBuffer);
    glf.BindBuffer(GL_COPY_WRITE_BUFFER, g_gl.nullBuffer);
    if (gl_profile_es() || (g_gl.esFall & GL_ES_FALL_BUFFER_COPIES)) {
        /* plain storage: never written again, and no extension asked of it
           (desktop OpenGL below 4.4 without GL_ARB_buffer_storage too) */
        glf.BufferData(GL_COPY_WRITE_BUFFER, GL_NULL_BUFFER_SIZE, zeros, GL_STATIC_DRAW);
    } else {
        glf.BufferStorage(GL_COPY_WRITE_BUFFER, GL_NULL_BUFFER_SIZE, zeros, 0);
    }
    glf.BindBuffer(GL_COPY_WRITE_BUFFER, 0);
    free(zeros);
    gl_label(GL_BUFFER, g_gl.nullBuffer, "null binding");
    return g_gl.nullBuffer;
}

static void gl_null_entry(GlBindEntry *e, const RhiBindSlot *s)
{
    if (s->type == RHI_BIND_UNIFORM_BUFFER || s->type == RHI_BIND_UNIFORM_BUFFER_DYNAMIC ||
        s->type == RHI_BIND_STORAGE_BUFFER) {
        e->kind = s->type == RHI_BIND_STORAGE_BUFFER ? GL_BIND_STORAGE : GL_BIND_UNIFORM;
        e->name = gl_null_buffer();
        e->offset = 0;
        e->size = GL_NULL_BUFFER_SIZE;
        /* a dynamic slot's bind-time offset is not added to the null range */
        e->dyn = GL_BIND_STATIC;
    }
}

/* One entry for a slot; false when the binding is unusable (logged once a
 * kind of fault) and the slot gets a null entry or none. */
static bool gl_make_entry(const RhiBindGroupDesc *d, const D3dpLayout *l, uint32_t i,
                          GlBindEntry *e)
{
    static bool s_logged[RHI_BIND_COUNT];
    const RhiBindSlot *s = &l->slots[i];
    const RhiBinding *b = gl_find_binding(d, s->slot, s->type);
    memset(e, 0, sizeof(*e));
    e->dyn = GL_BIND_STATIC;
    e->point = (uint16_t)gl_bind_point(s->type, s->slot);
    const char *why = NULL;
    if (e->point == GL_BIND_POINT_NONE) {
        /* OpenGL ES: a storage register the ES column has no point for */
        why = "no OpenGL ES binding point for the register (gl_es_bind.h)";
        goto refused;
    }
    switch (s->type) {
    case RHI_BIND_UNIFORM_BUFFER:
    case RHI_BIND_UNIFORM_BUFFER_DYNAMIC: {
        GlBuffer *buf = b ? gl_get_buffer(b->buffer) : NULL;
        const bool dynamic = s->type == RHI_BIND_UNIFORM_BUFFER_DYNAMIC;
        uint64_t size = 0;
        if (buf && b->offset < buf->size) {
            size = b->size ? b->size : buf->size - b->offset;
            if (!b->size && g_gl.maxUniformBlockSize > 0 &&
                size > (uint64_t)g_gl.maxUniformBlockSize) {
                size = (uint64_t)g_gl.maxUniformBlockSize; /* "to the end": one block's most */
            }
        }
        if (!buf) {
            why = b ? "invalid buffer" : "no binding";
        } else if (b->offset % (uint64_t)g_gl.limits.uniformAlign != 0) {
            why = "offset not a multiple of uniformAlign";
        } else if (size == 0 || size > buf->size - b->offset || (dynamic && !b->size)) {
            why = "range outside the buffer (a dynamic uniform needs its size)";
        }
        if (why) {
            break;
        }
        e->kind = GL_BIND_UNIFORM;
        e->name = buf->name;
        e->offset = b->offset;
        e->size = size;
        e->dyn = dynamic ? l->offset[i] : GL_BIND_STATIC;
        return true;
    }
    case RHI_BIND_STORAGE_BUFFER:
    case RHI_BIND_STORAGE_BUFFER_RW: {
        GlBuffer *buf = b ? gl_get_buffer(b->buffer) : NULL;
        uint64_t size = 0;
        if (buf && b->offset < buf->size) {
            size = b->size ? b->size : buf->size - b->offset;
        }
        if (!buf) {
            why = b ? "invalid buffer" : "no binding";
        } else if (g_gl.ssboAlign > 0 && b->offset % (uint64_t)g_gl.ssboAlign != 0) {
            why = "offset not a multiple of GL_SHADER_STORAGE_BUFFER_OFFSET_ALIGNMENT";
        } else if (size < 16 || size > buf->size - b->offset) {
            why = "range outside the buffer";
        }
        if (why) {
            break;
        }
        e->kind = GL_BIND_STORAGE;
        e->name = buf->name;
        e->offset = b->offset;
        e->size = size;
        gl_storage_range_note(size, buf->name);
        return true;
    }
    case RHI_BIND_SAMPLED_TEXTURE: {
        GlTexture *t = b ? gl_get_texture(b->texture) : NULL;
        if (!t) {
            why = b ? "invalid texture" : "no binding";
            break;
        }
        const GlFormat *fm = gl_format(t->format);
        const bool uintView = b->aspect == RHI_ASPECT_UINT && t->uintView;
        const bool stencilView = b->aspect == RHI_ASPECT_STENCIL && t->stencilView;
        /* no view: the stencil read through the texture's own mode, set at
           the bind (g_gl.stencilByMode; gl_cmd.c gl_ds_mode) */
        const bool byMode = g_gl.stencilByMode && t->format == RHI_FMT_D32F_S8 && !t->stencilView;
        const bool stencilMode = byMode && b->aspect == RHI_ASPECT_STENCIL;
        e->kind = GL_BIND_TEXTURE;
        e->name = uintView ? t->uintView : stencilView ? t->stencilView : t->name;
        e->texId = uintView || stencilView ? 0u : b->texture.id;
        e->dsMode = (uint8_t)(!byMode ? 0u : stencilMode ? GL_DS_MODE_STENCIL : GL_DS_MODE_DEPTH);
        e->target = t->target;
        /* GL filters neither integer nor multisampled textures (an
         * integer texture under a filtering sampler is incomplete); the
         * stencil index is an integer (its view's own NEAREST state) */
        e->sampler = (fm->integer || uintView || stencilView || stencilMode || t->samples > 1u)
                         ? 0u
                         : gl_texture_sampler(d, l, s->slot);
        if (gl_profile_es() && fm->depth && e->sampler) {
            gl_es_texture_sampler(fm, &e->sampler, d, l, s->slot);
        }
        return true;
    }
    case RHI_BIND_STORAGE_TEXTURE: {
        GlTexture *t = b ? gl_get_texture(b->texture) : NULL;
        if (!t || !(t->usage & RHI_TEX_STORAGE) || t->format != RHI_FMT_RGBA8_UNORM ||
            t->samples > 1u) {
            why = "invalid storage texture (an RGBA8 texture made with RHI_TEX_STORAGE)";
            break;
        }
        e->kind = GL_BIND_IMAGE;
        e->name = t->name;
        e->target = t->target;
        return true;
    }
    case RHI_BIND_SAMPLER:
    default:
        return false; /* folded into the texture entries */
    }
refused:
    if ((uint32_t)s->type < RHI_BIND_COUNT && !s_logged[s->type]) {
        s_logged[s->type] = true;
        GL_LOG("bind group: slot %u (type %d): %s (reported once a type)", s->slot, (int)s->type,
               why ? why : "unusable");
    }
    return false;
}

static bool gl_grow(void **p, uint32_t *cap, uint32_t need, size_t elem, uint32_t first)
{
    if (need <= *cap) {
        return true;
    }
    uint32_t c = *cap ? *cap : first;
    while (c < need) {
        c *= 2u;
    }
    void *q = realloc(*p, (size_t)c * elem);
    if (!q) {
        return false;
    }
    *p = q;
    *cap = c;
    return true;
}

RhiBindGroup rhi_create_bind_group(const RhiBindGroupDesc *desc)
{
    RhiBindGroup out = {0};
    GlLayout *gl = desc ? gl_get_layout(desc->layout) : NULL;
    if (!gl || !g_gl.initialised) {
        return out;
    }
    const D3dpLayout *l = &gl->l;
    GlFrame *f = gl_cur_frame();
    if (f->groupCount >= D3DP_INDEX_MASK ||
        !gl_grow((void **)&f->groups, &f->groupCap, f->groupCount + 1u, sizeof(GlBindGroup),
                 1024u) ||
        !gl_grow((void **)&f->entries, &f->entryCap, f->entryCount + l->slotCount,
                 sizeof(GlBindEntry), 4096u)) {
        GL_LOG("out of memory for this frame's bind groups");
        return out;
    }
    GlBindGroup *g = &f->groups[f->groupCount];
    g->layoutId = desc->layout.id;
    g->first = f->entryCount;
    g->dynCount = l->dynCount;
    for (uint32_t i = 0; i < l->slotCount; i++) {
        GlBindEntry *e = &f->entries[f->entryCount];
        if (gl_make_entry(desc, l, i, e)) {
            f->entryCount++;
            continue;
        }
        gl_null_entry(e, &l->slots[i]);
        if (e->name) {
            f->entryCount++;
        }
    }
    g->count = f->entryCount - g->first;
    f->groupCount++;
    g_gl.counts.bindGroups++;
    out.id = (gl_frame_tag() << D3DP_GEN_SHIFT) | f->groupCount;
    return out;
}

/* ---------------------------------------------------------------- readback
 * glFinish, then glReadPixels of level 0 through the scratch read
 * framebuffer into the caller's memory, rows tightly packed from row 0
 * (the top: gl_internal.h); depth as 32-bit floats (the depth of a D32F_S8
 * texture without its stencil).  The bindings it changes are put back. */
static bool gl_readback_texture_body(RhiTexture h, RhiViewAspect aspect, void *dst, size_t dstSize,
                                     uint32_t *outRowPitch)
{
    GlTexture *t = gl_get_texture(h);
    if (!t || !dst || t->samples > 1u || !g_gl.initialised) {
        return false; /* a multisampled texture is resolved first (rhi.h) */
    }
    const GlFormat *fm = gl_format(t->format);
    if (fm->block || (aspect == RHI_ASPECT_DEPTH && !fm->depth)) {
        return false;
    }
    const uint32_t texel = fm->depth ? 4u : fm->texelBytes;
    const uint32_t pitch = t->width * texel;
    const size_t size = (size_t)pitch * t->height;
    if (outRowPitch) {
        *outRowPitch = pitch;
    }
    if (dstSize < size) {
        return false;
    }
    g_gl.counts.readbacks++;
    gl_check("before rhi_readback_texture");
    const uint64_t t0 = gl_now_ns();
    glf.Finish(); /* work already submitted completes first (rhi.h) */
    g_gl.fenceWaitNs += gl_now_ns() - t0;
    GLint prevRead = 0, prevPack = 0, prevRowLength = 0;
    glf.GetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevRead);
    glf.GetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &prevPack);
    glf.GetIntegerv(GL_PACK_ROW_LENGTH, &prevRowLength);
    const GLenum attachment = !fm->depth    ? GL_COLOR_ATTACHMENT0
                              : fm->stencil ? GL_DEPTH_STENCIL_ATTACHMENT
                                            : GL_DEPTH_ATTACHMENT;
    glf.BindFramebuffer(GL_READ_FRAMEBUFFER, g_gl.scratchRead);
    glf.FramebufferTexture2D(GL_READ_FRAMEBUFFER, attachment, GL_TEXTURE_2D, t->name, 0);
    glf.ReadBuffer(fm->depth ? GL_NONE : GL_COLOR_ATTACHMENT0);
    bool ok = glf.CheckFramebufferStatus(GL_READ_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    if (ok && gl_profile_es()) {
        glf.BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        glf.PixelStorei(GL_PACK_ALIGNMENT, 1);
        ok = gl_es_readback(t, fm, dst, pitch);
    } else if (ok) {
        glf.BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        glf.PixelStorei(GL_PACK_ALIGNMENT, 1);
        glf.PixelStorei(GL_PACK_ROW_LENGTH, 0);
        if (fm->depth) {
            glf.ReadPixels(0, 0, (GLsizei)t->width, (GLsizei)t->height, GL_DEPTH_COMPONENT,
                           GL_FLOAT, dst);
        } else {
            glf.ReadPixels(0, 0, (GLsizei)t->width, (GLsizei)t->height, fm->format, fm->type, dst);
        }
    } else {
        GL_LOG("readback: texture %u (format %d) cannot be read through a framebuffer", h.id,
               (int)t->format);
    }
    glf.FramebufferTexture2D(GL_READ_FRAMEBUFFER, attachment, GL_TEXTURE_2D, 0, 0);
    glf.BindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)prevRead);
    glf.BindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)prevPack);
    glf.PixelStorei(GL_PACK_ROW_LENGTH, prevRowLength);
    return gl_check("rhi_readback_texture") && ok;
}

/* ---------------------------------------------------------------- teardown */
void gl_release_all_objects(void)
{
    gl_es_fall_shutdown(); /* the buffers' copies and vertex textures */
    if (g_gl.nullBuffer) {
        glf.DeleteBuffers(1, &g_gl.nullBuffer);
        g_gl.nullBuffer = 0;
    }
    for (uint32_t i = 0; i < g_gl.buffers.next; i++) {
        GlBuffer *b = d3dp_pool_at(&g_gl.buffers, i);
        if (b && b->name) {
            glf.DeleteBuffers(1, &b->name);
        }
    }
    for (uint32_t i = 0; i < g_gl.textures.next; i++) {
        GlTexture *t = d3dp_pool_at(&g_gl.textures, i);
        if (t) {
            if (t->uintView) {
                glf.DeleteTextures(1, &t->uintView);
            }
            if (t->name) {
                glf.DeleteTextures(1, &t->name);
            }
        }
    }
    for (uint32_t i = 0; i < g_gl.samplers.next; i++) {
        GlSampler *s = d3dp_pool_at(&g_gl.samplers, i);
        if (s && s->name) {
            glf.DeleteSamplers(1, &s->name);
        }
    }
    for (uint32_t i = 0; i < g_gl.shaders.next; i++) {
        GlShader *s = d3dp_pool_at(&g_gl.shaders, i);
        if (s && s->job) {
            gl_compile_later_forget(s->job); /* one still running is left to its thread */
            s->job = NULL;
        }
        if (s && s->program) {
            glf.DeleteProgram(s->program);
        }
        if (s && s->esText) {
            free(s->esText);
            s->esText = NULL;
        }
    }
    gl_es_pairs_release();
    for (uint32_t i = 0; i < g_gl.pipelines.next; i++) {
        GlPipeline *p = d3dp_pool_at(&g_gl.pipelines, i);
        if (p) {
            gl_share_release(p->ppo, p->vao); /* the shared objects deleted once */
        }
    }
}

/* ---------------------------------------------------------- OpenGL ES */
/* The ES text for this context: on 3.1 the #version 310 es line with the
 * extensions it uses (the first one rewritten logged) */
static char *gl_es_shader_text(char *text, const char *name)
{
    unsigned needs = 0;
    bool rewritten = false;
    text = rhi_gl_glsl_es_for_device(text, g_gl.major, g_gl.minor, g_gl.esGpuShader5, &needs,
                                     &rewritten);
    if (text && rewritten && g_gl.glslEsRewritten++ == 0) {
        char exts[160] = "";
        size_t el = 0;
        for (unsigned i = 0; i < RHI_GL_GLSL_ES_EXT_COUNT && el < sizeof exts; i++) {
            if (needs & (1u << i)) {
                const char *n = (i == 0 && g_gl.esGpuShader5) ? g_gl.esGpuShader5
                                                              : rhi_gl_glsl_es_ext_name(1u << i);
                const int k = snprintf(exts + el, sizeof exts - el, "%s%s", el ? ", " : "", n);
                el += k > 0 ? (size_t)k : 0u;
            }
        }
        GL_LOG_DIRECT("GLSL on the OpenGL ES 3.1 context: each shader's #version 320 es written as "
                      "#version 310 es with an #extension line for each extension its text uses "
                      "(the first, %s: %s)",
                      name, el ? exts : "none");
    }
    return text;
}

/* OpenGL ES filters no depth texture (one under a filtering sampler is
 * incomplete and reads zero): its own NEAREST state instead, as the
 * renderer's depth reads (texelFetch) want; the first one logged */
static void gl_es_texture_sampler(const GlFormat *fm, GLuint *sampler, const RhiBindGroupDesc *d,
                                  const D3dpLayout *l, uint32_t slot)
{
    static bool s_said;
    (void)fm;
    for (uint32_t i = 0; i < l->slotCount; i++) {
        const RhiBindSlot *s = &l->slots[i];
        if (s->type != RHI_BIND_SAMPLER) {
            continue;
        }
        const RhiBinding *b = gl_find_binding(d, s->slot, RHI_BIND_SAMPLER);
        GlSampler *smp = b ? gl_get_sampler(b->sampler) : NULL;
        if (smp && smp->name == *sampler && smp->filters) {
            *sampler = 0u;
            if (!s_said) {
                s_said = true;
                GL_LOG("OpenGL ES: a depth texture (slot %u) under a filtering sampler: sampled "
                       "with its own NEAREST state (OpenGL ES filters no depth texture; reported "
                       "once)",
                       slot);
            }
            return;
        }
    }
}

/* rhi_readback_texture's read on OpenGL ES (the texture at the bound read
 * framebuffer): depth by GL_NV_read_depth or the draw (gl_es_read.c),
 * colour tight or wide and narrowed */
static bool gl_es_readback(GlTexture *t, const GlFormat *fm, void *dst, uint32_t pitch)
{
    if (!fm->depth) {
        return gl_es_read_colour(t->format, 0, 0, t->width, t->height, dst, pitch);
    }
    if (g_gl.hasReadDepth) {
        glf.ReadPixels(0, 0, (GLsizei)t->width, (GLsizei)t->height, GL_DEPTH_COMPONENT, GL_FLOAT,
                       dst);
        return true;
    }
    GLint prevRead = 0;
    glf.GetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevRead);
    gl_ds_mode_depth(t); /* the stencil mode a draw left (gl_cmd.c gl_ds_mode) */
    if (!gl_es_depth_draw(t->name, t->width, t->height)) {
        glf.BindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)prevRead);
        return false;
    }
    glf.ReadPixels(0, 0, (GLsizei)t->width, (GLsizei)t->height, GL_RGBA, GL_UNSIGNED_BYTE, dst);
    glf.BindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)prevRead);
    return true;
}

/* a copy of text (OpenGL ES: the shader's text kept) */
static char *gl_strdup(const char *text)
{
    const size_t n = strlen(text) + 1u;
    char *c = malloc(n);
    if (c) {
        memcpy(c, text, n);
    }
    return c;
}

/* the errors OpenGL holds, drained; the first one returned (GL_NO_ERROR
   none), none counted in gl_check's tally (a probe's own) */
static GLenum gl_take_error(void)
{
    GLenum first = GL_NO_ERROR;
    for (int i = 0; i < 16 && glf.GetError; i++) {
        const GLenum e = glf.GetError();
        if (e == GL_NO_ERROR) {
            break;
        }
        first = first == GL_NO_ERROR ? e : first;
    }
    return first;
}

/* gl_internal.h gl_stencil_view_probe: a 1x1 depth-stencil texture of the
 * game's depth format (D32F_S8), its view and the view's stencil mode, each
 * step's error read apart; everything made is deleted.  ICO_GL_FAKE_STENCIL_VIEW
 * =refused (tests) asks the view in a colour format, which every driver
 * refuses with GL_INVALID_OPERATION, the step a refusing driver gives */
bool gl_stencil_view_probe(char *why, size_t whySize)
{
    if (whySize) {
        why[0] = '\0';
    }
    if (!glf.TextureView || !glf.TexStorage2D) {
        snprintf(why, whySize, "no glTextureView");
        return false;
    }
    const bool refuse = gl_stencil_view_internal(GL_DEPTH32F_STENCIL8) != GL_DEPTH32F_STENCIL8;
    (void)gl_take_error(); /* a leftover is not the probe's */
    /* a refusal is the probe's answer, not a debug-output error: the
       output paused for it where it is on (gl_device.c gl_debug_message) */
    const bool debugOn = g_gl.debug;
    if (debugOn) {
        glf.Disable(GL_DEBUG_OUTPUT);
    }
    GLuint base = 0, view = 0;
    glf.ActiveTexture(GL_TEXTURE0); /* the scratch unit (gl_internal.h) */
    glf.GenTextures(1, &base);
    glf.BindTexture(GL_TEXTURE_2D, base);
    glf.TexStorage2D(GL_TEXTURE_2D, 1, gl_format(RHI_FMT_D32F_S8)->internal, 1, 1);
    GLenum e = gl_take_error();
    const char *step = "the depth-stencil texture (glTexStorage2D)";
    if (e == GL_NO_ERROR) {
        glf.GenTextures(1, &view);
        glf.TextureView(view, GL_TEXTURE_2D, base,
                        gl_stencil_view_internal(gl_format(RHI_FMT_D32F_S8)->internal), 0, 1, 0, 1);
        e = gl_take_error();
        step = "a view of the depth-stencil storage (glTextureView)";
    }
    if (e == GL_NO_ERROR) {
        glf.BindTexture(GL_TEXTURE_2D, view);
        glf.TexParameteri(GL_TEXTURE_2D, GL_DEPTH_STENCIL_TEXTURE_MODE, GL_STENCIL_INDEX);
        e = gl_take_error();
        step = "the view's stencil mode (GL_DEPTH_STENCIL_TEXTURE_MODE, GL_STENCIL_INDEX)";
    }
    glf.BindTexture(GL_TEXTURE_2D, 0);
    if (view) {
        glf.DeleteTextures(1, &view);
    }
    if (base) {
        glf.DeleteTextures(1, &base);
    }
    (void)gl_take_error();
    if (debugOn) {
        glf.Enable(GL_DEBUG_OUTPUT);
    }
    if (e != GL_NO_ERROR) {
        snprintf(why, whySize, "%s refused with GL error 0x%04x%s", step, (unsigned)e,
                 refuse ? " (ICO_GL_FAKE_STENCIL_VIEW=refused, tests)" : "");
        return false;
    }
    return true;
}

/* the stencil view's format: the storage's own, or under the tests'
   ICO_GL_FAKE_STENCIL_VIEW=refused a colour format every driver refuses
   for a depth-stencil storage (GL_INVALID_OPERATION), at the probe and at a
   texture's creation alike: a driver that refuses the view */
static GLenum gl_stencil_view_internal(GLenum internal)
{
    const char *fake = getenv("ICO_GL_FAKE_STENCIL_VIEW");
    return fake && strcmp(fake, "refused") == 0 ? (GLenum)GL_RGBA8 : internal;
}

/* a storage range larger than the driver's largest storage block
 * (GL_MAX_SHADER_STORAGE_BLOCK_SIZE, RhiLimits.maxStorageRange): a shader's
 * reads past that size are undefined, so the first such bind is named (the
 * Adreno 640's first run drew some meshes as long streaks; the VU record
 * and the upload ring are the largest ranges the renderer binds) */
static bool s_storageRangeNoted;

static void gl_storage_range_note(uint64_t size, GLuint name)
{
    const uint64_t max = g_gl.limits.maxStorageRange;
    if (s_storageRangeNoted || max == 0u || size <= max) {
        return;
    }
    s_storageRangeNoted = true;
    GL_LOG_DIRECT("a storage range of %llu bytes (buffer object %u) is past the driver's largest "
                  "storage block, %llu bytes: a shader's reads past it are undefined (noted once)",
                  (unsigned long long)size, (unsigned)name, (unsigned long long)max);
}

/* the tests' ICO_GL_FAKE_DUAL_LOST=<module>[,<module>...] (OpenGL ES; * for
 * every module): the named fragment modules' second blend output written as
 * their first at their end, so the blend reads the first output's colour as
 * the second source: what the Adreno 640 (Qualcomm's driver V@0490.0) drew
 * for sprite_ps in the flat self-test (rd_flat_hw.c), its three failed
 * bands' first texels matched within one level and their counts of
 * differing texels exactly on llvmpipe with this fake.  The text freed and
 * a new one returned (NULL: no memory) */
static char *gl_fake_dual_lost(char *text, const char *name)
{
    const char *list = getenv("ICO_GL_FAKE_DUAL_LOST");
    if (!gl_profile_es() || !list || !list[0] || !name || !text ||
        strstr(text, "out_var_SV_Target1") == NULL) {
        return text;
    }
    const size_t nl = strlen(name);
    bool named = false;
    for (const char *p = list; p && *p;) {
        const char *e = strchr(p, ',');
        const size_t k = e ? (size_t)(e - p) : strlen(p);
        named = named || (k == nl && strncmp(p, name, k) == 0) || (k == 1 && p[0] == '*');
        p = e ? e + 1 : NULL;
    }
    char *end = named ? strrchr(text, '}') : NULL;
    if (!end) {
        return text;
    }
    static const char kLine[] =
        "    out_var_SV_Target1 = out_var_SV_Target0; /* ICO_GL_FAKE_DUAL_LOST */\n";
    const size_t head = (size_t)(end - text), tl = strlen(text);
    char *out = malloc(tl + sizeof kLine);
    if (!out) {
        free(text);
        return NULL;
    }
    memcpy(out, text, head);
    memcpy(out + head, kLine, sizeof kLine - 1);
    memcpy(out + head + sizeof kLine - 1, end, tl - head + 1);
    free(text);
    return out;
}

/* rhi.h; timed as a read-back (gl_cmd.c gl_calls_picture) */
bool rhi_readback_texture(RhiTexture h, RhiViewAspect aspect, void *dst, size_t dstSize,
                          uint32_t *outRowPitch)
{
    const uint64_t t = gl_calls_begin();
    const uint64_t c0 = gl_es_read_cpu0();
    const bool ok = gl_readback_texture_body(h, aspect, dst, dstSize, outRowPitch);
    const GlTexture *tx = gl_get_texture(h);
    gl_es_read_note(h, t, c0, tx ? tx->width : 0u, tx ? tx->height : 0u); /* gl_es_readcopy.c */
    gl_calls_end(GL_CALL_READ, t);
    return ok;
}

/* OpenGL ES's uploads into a texture an unfinished picture reads (gl_cmd.c
 * gl_tex_rename): a fresh name with the same storage (the texture's levels,
 * format and size) and sampling state, labelled as the texture; 0 where GL
 * refused it (one GL error read, after: a read before would wait for the
 * driver's queue too) */
GLuint gl_texture_storage_again(const GlTexture *t)
{
    const GlFormat *fm = gl_format(t->format);
    GLuint name = 0;
    glf.ActiveTexture(GL_TEXTURE0); /* the scratch unit (gl_internal.h) */
    glf.GenTextures(1, &name);
    glf.BindTexture(GL_TEXTURE_2D, name);
    glf.TexStorage2D(GL_TEXTURE_2D, (GLsizei)t->mips, fm->internal, (GLsizei)t->width,
                     (GLsizei)t->height);
    gl_texture_params(GL_TEXTURE_2D, t->mips);
    glf.BindTexture(GL_TEXTURE_2D, 0);
    if (!gl_check("an upload's fresh texture")) {
        glf.DeleteTextures(1, &name);
        return 0;
    }
    gl_poison_texture(name, GL_TEXTURE_2D, t->format, t->mips);
    gl_label(GL_TEXTURE, name, t->debugName);
    return name;
}

/* gl_internal.h gl_stencil_mode_probe: OpenGL ES 3.1's GL_DEPTH_STENCIL_
 * TEXTURE_MODE on a 1x1 depth-stencil texture of the game's depth format
 * (D32F_S8), set to GL_STENCIL_INDEX and back to GL_DEPTH_COMPONENT, each
 * step's error read apart; the texture deleted.  The stencil read without
 * a view: the texture's mode switched where a draw binds it (gl_cmd.c
 * gl_ds_mode); the renderer's shadow count compares its one draw with the
 * seven draws byte for byte before it takes it (rd_shadow_selftest.c) */
bool gl_stencil_mode_probe(char *why, size_t whySize)
{
    if (whySize) {
        why[0] = '\0';
    }
    if (!glf.TexStorage2D) {
        snprintf(why, whySize, "no glTexStorage2D");
        return false;
    }
    (void)gl_take_error(); /* a leftover is not the probe's */
    const bool debugOn = g_gl.debug;
    if (debugOn) {
        glf.Disable(GL_DEBUG_OUTPUT);
    }
    GLuint base = 0;
    glf.ActiveTexture(GL_TEXTURE0); /* the scratch unit (gl_internal.h) */
    glf.GenTextures(1, &base);
    glf.BindTexture(GL_TEXTURE_2D, base);
    glf.TexStorage2D(GL_TEXTURE_2D, 1, gl_format(RHI_FMT_D32F_S8)->internal, 1, 1);
    GLenum e = gl_take_error();
    const char *step = "the depth-stencil texture (glTexStorage2D)";
    if (e == GL_NO_ERROR) {
        glf.TexParameteri(GL_TEXTURE_2D, GL_DEPTH_STENCIL_TEXTURE_MODE, GL_STENCIL_INDEX);
        e = gl_take_error();
        step = "its stencil mode (GL_DEPTH_STENCIL_TEXTURE_MODE, GL_STENCIL_INDEX)";
    }
    if (e == GL_NO_ERROR) {
        glf.TexParameteri(GL_TEXTURE_2D, GL_DEPTH_STENCIL_TEXTURE_MODE, GL_DEPTH_COMPONENT);
        e = gl_take_error();
        step = "its depth mode again (GL_DEPTH_COMPONENT)";
    }
    glf.BindTexture(GL_TEXTURE_2D, 0);
    glf.DeleteTextures(1, &base);
    (void)gl_take_error();
    if (debugOn) {
        glf.Enable(GL_DEBUG_OUTPUT);
    }
    if (e != GL_NO_ERROR) {
        snprintf(why, whySize, "%s refused with GL error 0x%04x", step, (unsigned)e);
        return false;
    }
    return true;
}

/* gl_internal.h gl_poison_texture: each level of a colour texture cleared through the scratch
 * draw framebuffer (depth, stencil and BC storage left as made); the framebuffer binding put back */
void gl_poison_texture(GLuint name, GLenum target, RhiFormat format, uint32_t mips)
{
    static int s_on = -1;
    if (s_on < 0) {
        const char *e = getenv("ICO_GL_FAKE_POISON_TEXTURES");
        s_on = e && e[0] == '1';
        if (s_on) {
            GL_LOG("textures: new storage cleared to values no picture holds "
                   "(ICO_GL_FAKE_POISON_TEXTURES=1, tests)");
        }
    }
    const GlFormat *fm = gl_format(format);
    if (!s_on || !name || fm->block || fm->depth || !g_gl.scratchDraw) {
        return;
    }
    GLint prevDraw = 0;
    glf.GetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDraw);
    glf.BindFramebuffer(GL_DRAW_FRAMEBUFFER, g_gl.scratchDraw);
    gl_cmd_open_colour_mask();
    glf.Disable(GL_SCISSOR_TEST);
    static const GLfloat kColour[4] = {1.0f, 0.0f, 1.0f, 0.5f};
    static const GLuint kWord[4] = {0xDEADu, 0xDEADu, 0xDEADu, 0xDEADu};
    for (uint32_t l = 0; l < (mips ? mips : 1u); l++) {
        glf.FramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, target, name, (GLint)l);
        if (glf.CheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            break; /* not renderable: left as made */
        }
        if (fm->integer) {
            glf.ClearBufferuiv(GL_COLOR, 0, kWord);
        } else {
            glf.ClearBufferfv(GL_COLOR, 0, kColour);
        }
    }
    glf.FramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, target, 0, 0);
    glf.Enable(GL_SCISSOR_TEST); /* the device's state (gl_defaults) */
    glf.BindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)prevDraw);
    (void)gl_check("the poisoned texture (ICO_GL_FAKE_POISON_TEXTURES)");
}
