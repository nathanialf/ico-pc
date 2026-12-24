/* gl_pipeline.c: pipelines of the OpenGL backend (gl_internal.h).
 *
 * A pipeline is a program pipeline object pairing the two separable
 * programs (rhi_create_shader), a vertex array object holding the vertex
 * layout (glVertexAttribFormat / glVertexAttribIFormat, glVertexAttribBinding,
 * glVertexBindingDivisor: ARB_vertex_attrib_binding, core in 4.3; the
 * buffers are bound per draw with glBindVertexBuffer and the strides kept
 * here), and the fixed-function state in the RHI's own terms, which the
 * command code applies at each draw (gl_cmd.c).  OpenGL compiles nothing
 * here (the programs are linked; the driver may still specialise at the
 * first draw, which gl_warm.c makes here on a driver that does all of it
 * there), so rhi_create_pipelines makes its batch on the calling thread. */
#include "gl_internal.h"
#include "gl_es_iface.h"
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------- enum maps */
GLenum gl_blend_factor(RhiBlendFactor f)
{
    static const GLenum map[RHI_BF_COUNT] = {
        [RHI_BF_ZERO] = GL_ZERO,
        [RHI_BF_ONE] = GL_ONE,
        [RHI_BF_SRC_COLOR] = GL_SRC_COLOR,
        [RHI_BF_ONE_MINUS_SRC_COLOR] = GL_ONE_MINUS_SRC_COLOR,
        [RHI_BF_DST_COLOR] = GL_DST_COLOR,
        [RHI_BF_ONE_MINUS_DST_COLOR] = GL_ONE_MINUS_DST_COLOR,
        [RHI_BF_SRC_ALPHA] = GL_SRC_ALPHA,
        [RHI_BF_ONE_MINUS_SRC_ALPHA] = GL_ONE_MINUS_SRC_ALPHA,
        [RHI_BF_DST_ALPHA] = GL_DST_ALPHA,
        [RHI_BF_ONE_MINUS_DST_ALPHA] = GL_ONE_MINUS_DST_ALPHA,
        /* the constant's alpha where an alpha factor names the colour, as
         * Vulkan's and D3D12's */
        [RHI_BF_CONSTANT] = GL_CONSTANT_COLOR,
        [RHI_BF_ONE_MINUS_CONSTANT] = GL_ONE_MINUS_CONSTANT_COLOR,
        [RHI_BF_SRC1_COLOR] = GL_SRC1_COLOR,
        [RHI_BF_ONE_MINUS_SRC1_COLOR] = GL_ONE_MINUS_SRC1_COLOR,
        [RHI_BF_SRC1_ALPHA] = GL_SRC1_ALPHA,
        [RHI_BF_ONE_MINUS_SRC1_ALPHA] = GL_ONE_MINUS_SRC1_ALPHA,
    };
    return (unsigned)f < RHI_BF_COUNT ? map[f] : GL_ONE;
}

GLenum gl_blend_op(RhiBlendOp op)
{
    switch (op) {
    case RHI_BO_SUBTRACT:
        return GL_FUNC_SUBTRACT;
    case RHI_BO_REVERSE_SUBTRACT:
        return GL_FUNC_REVERSE_SUBTRACT;
    case RHI_BO_ADD:
    default:
        return GL_FUNC_ADD;
    }
}

GLenum gl_compare(RhiCompare c)
{
    static const GLenum map[RHI_CMP_COUNT] = {
        [RHI_CMP_NEVER] = GL_NEVER,     [RHI_CMP_LESS] = GL_LESS,
        [RHI_CMP_EQUAL] = GL_EQUAL,     [RHI_CMP_LEQUAL] = GL_LEQUAL,
        [RHI_CMP_GREATER] = GL_GREATER, [RHI_CMP_NOTEQUAL] = GL_NOTEQUAL,
        [RHI_CMP_GEQUAL] = GL_GEQUAL,   [RHI_CMP_ALWAYS] = GL_ALWAYS,
    };
    return (unsigned)c < RHI_CMP_COUNT ? map[c] : GL_ALWAYS;
}

GLenum gl_stencil_op(RhiStencilOp op)
{
    static const GLenum map[RHI_SO_COUNT] = {
        [RHI_SO_KEEP] = GL_KEEP,           [RHI_SO_ZERO] = GL_ZERO,
        [RHI_SO_REPLACE] = GL_REPLACE,     [RHI_SO_INCR_WRAP] = GL_INCR_WRAP,
        [RHI_SO_DECR_WRAP] = GL_DECR_WRAP, [RHI_SO_INCR_CLAMP] = GL_INCR,
        [RHI_SO_DECR_CLAMP] = GL_DECR,     [RHI_SO_INVERT] = GL_INVERT,
    };
    return (unsigned)op < RHI_SO_COUNT ? map[op] : GL_KEEP;
}

static const GLenum s_topology[RHI_TOPO_COUNT] = {
    [RHI_TOPO_TRIANGLE_LIST] = GL_TRIANGLES,
    [RHI_TOPO_TRIANGLE_STRIP] = GL_TRIANGLE_STRIP,
    [RHI_TOPO_LINE_LIST] = GL_LINES,
    [RHI_TOPO_POINT_LIST] = GL_POINTS,
};

/* A vertex format: components, type, normalised, read as integers by the
 * shader (glVertexAttribIFormat). */
typedef struct GlVertexFormat {
    GLint size;
    GLenum type;
    GLboolean normalized;
    bool integer;
} GlVertexFormat;

static const GlVertexFormat s_vertexFormats[RHI_VTX_COUNT] = {
    [RHI_VTX_F32x1] = {1, GL_FLOAT, GL_FALSE, false},
    [RHI_VTX_F32x2] = {2, GL_FLOAT, GL_FALSE, false},
    [RHI_VTX_F32x3] = {3, GL_FLOAT, GL_FALSE, false},
    [RHI_VTX_F32x4] = {4, GL_FLOAT, GL_FALSE, false},
    [RHI_VTX_U8x4_UNORM] = {4, GL_UNSIGNED_BYTE, GL_TRUE, false},
    [RHI_VTX_U8x4_UINT] = {4, GL_UNSIGNED_BYTE, GL_FALSE, true},
    [RHI_VTX_U16x2_UINT] = {2, GL_UNSIGNED_SHORT, GL_FALSE, true},
    [RHI_VTX_U32x1] = {1, GL_UNSIGNED_INT, GL_FALSE, true},
};

/* -------------------------------------------------------------- checks */
static bool gl_valid_pipeline_desc(const RhiPipelineDesc *d)
{
    if (d->topology >= RHI_TOPO_COUNT || d->colorCount > RHI_MAX_COLOR_TARGETS ||
        d->depthFormat >= RHI_FMT_COUNT || d->vertexAttrCount > RHI_MAX_VERTEX_ATTRS ||
        d->vertexBindingCount > RHI_MAX_VERTEX_ATTRS || d->layoutCount > RHI_MAX_BIND_SLOTS ||
        (d->vertexAttrCount && !d->vertexAttrs) || (d->vertexBindingCount && !d->vertexBindings) ||
        (d->layoutCount && !d->layouts)) {
        return false;
    }
    for (uint32_t i = 0; i < d->colorCount; i++) {
        const RhiBlendState *b = &d->blend[i];
        if (d->colorFormats[i] <= RHI_FMT_UNKNOWN || d->colorFormats[i] >= RHI_FMT_COUNT ||
            b->srcColor >= RHI_BF_COUNT || b->dstColor >= RHI_BF_COUNT ||
            b->srcAlpha >= RHI_BF_COUNT || b->dstAlpha >= RHI_BF_COUNT ||
            b->colorOp >= RHI_BO_COUNT || b->alphaOp >= RHI_BO_COUNT) {
            return false;
        }
    }
    const RhiDepthStencilState *ds = &d->depthStencil;
    const RhiStencilFace *faces[2] = {&ds->front, &ds->back};
    for (int i = 0; i < 2; i++) {
        if (faces[i]->compare >= RHI_CMP_COUNT || faces[i]->pass >= RHI_SO_COUNT ||
            faces[i]->fail >= RHI_SO_COUNT || faces[i]->depthFail >= RHI_SO_COUNT) {
            return false;
        }
    }
    for (uint32_t i = 0; i < d->vertexAttrCount; i++) {
        if (d->vertexAttrs[i].format >= RHI_VTX_COUNT ||
            d->vertexAttrs[i].binding >= RHI_MAX_VERTEX_ATTRS ||
            d->vertexAttrs[i].location >= RHI_MAX_VERTEX_ATTRS) {
            return false;
        }
    }
    for (uint32_t i = 0; i < d->vertexBindingCount; i++) {
        if (d->vertexBindings[i].binding >= RHI_MAX_VERTEX_ATTRS) {
            return false;
        }
    }
    return ds->depthCompare < RHI_CMP_COUNT;
}

static bool gl_is_dual_factor(RhiBlendFactor f)
{
    return f == RHI_BF_SRC1_COLOR || f == RHI_BF_ONE_MINUS_SRC1_COLOR || f == RHI_BF_SRC1_ALPHA ||
           f == RHI_BF_ONE_MINUS_SRC1_ALPHA;
}

static bool gl_uses_dual_source(const RhiPipelineDesc *d)
{
    for (uint32_t i = 0; i < d->colorCount; i++) {
        const RhiBlendState *b = &d->blend[i];
        if (b->enable && (gl_is_dual_factor(b->srcColor) || gl_is_dual_factor(b->dstColor) ||
                          gl_is_dual_factor(b->srcAlpha) || gl_is_dual_factor(b->dstAlpha))) {
            return true;
        }
    }
    return false;
}

/* The vertex program's active inputs (GL_PROGRAM_INPUT) that no attribute
 * of the description feeds: OpenGL would read the attribute's current
 * value, (0, 0, 0, 1), where Vulkan reads undefined data.  Logged, not
 * refused (DXC gives every input its location, so this is a description
 * that names the wrong location). */
static void gl_dual_outputs_note(GLuint program, bool padded, const char *module);

static void gl_check_inputs(const RhiPipelineDesc *d, GLuint program, const char *name)
{
    static uint32_t s_unfed;
    GLint n = 0;
    glf.GetProgramInterfaceiv(program, GL_PROGRAM_INPUT, GL_ACTIVE_RESOURCES, &n);
    for (GLint i = 0; i < n && i < 64; i++) {
        const GLenum prop = GL_LOCATION;
        GLint loc = -1;
        glf.GetProgramResourceiv(program, GL_PROGRAM_INPUT, (GLuint)i, 1, &prop, 1, NULL, &loc);
        if (loc < 0) {
            continue; /* a built-in (gl_VertexID, gl_InstanceID) */
        }
        bool fed = false;
        for (uint32_t k = 0; k < d->vertexAttrCount && !fed; k++) {
            fed = d->vertexAttrs[k].location == (uint32_t)loc;
        }
        if (!fed && gl_log_rate(&s_unfed)) {
            GL_LOG("pipeline %s: the vertex shader reads location %d, which no vertex attribute "
                   "feeds (%u so far)",
                   name, loc, s_unfed);
        }
    }
}

/* a creation that failed other than for a full pool (RhiStats
 * pipelineFailures): err the GL error, 0 for a description this backend
 * refused (its line already written) */
static void gl_pipe_failed(GLenum err)
{
    g_gl.counts.pipelineFailures++;
    g_gl.counts.pipelineLastError = (int64_t)err;
}

/* The first GL error pending (all of them drained), GL_NO_ERROR for none. */
static GLenum gl_first_error(void)
{
    GLenum first = GL_NO_ERROR;
    for (int i = 0; i < 16; i++) {
        const GLenum e = glf.GetError();
        if (e == GL_NO_ERROR) {
            break;
        }
        if (first == GL_NO_ERROR) {
            first = e;
        }
    }
    return first;
}

/* ------------------------------------------------------------ creation */
static RhiPipeline gl_pipe_create(const RhiPipelineDesc *d, float *ms)
{
    RhiPipeline out = {0};
    const char *name = d && d->debugName ? d->debugName : "?";
    if (ms) {
        *ms = 0.0f;
    }
    if (!g_gl.initialised) {
        return out;
    }
    if (!d || !gl_valid_pipeline_desc(d)) {
        GL_LOG("pipeline %s: invalid description", name);
        gl_pipe_failed(GL_NO_ERROR);
        return out;
    }
    /* the destination read: a storage image in rasterization order only
     * (ARB_fragment_shader_interlock), with no colour target (the fragment
     * shader writes the target through its image); GLSL has no input
     * attachments */
    if (d->dstRead == RHI_DST_READ_ATTACHMENT ||
        (d->dstRead == RHI_DST_READ_STORAGE &&
         (!g_gl.limits.fragmentInterlock || d->colorCount != 0)) ||
        d->dstRead >= RHI_DST_READ_COUNT) {
        GL_LOG("pipeline %s: destination read %d not available", name, (int)d->dstRead);
        gl_pipe_failed(GL_NO_ERROR);
        return out;
    }
    if (gl_uses_dual_source(d) && !g_gl.limits.dualSourceBlend) {
        GL_LOG("pipeline %s: dual-source blend factors without dual-source blending", name);
        gl_pipe_failed(GL_NO_ERROR);
        return out;
    }
    GlShader *vs = gl_get_shader(d->vertex);
    GlShader *fs = d->fragment.id ? gl_get_shader(d->fragment) : NULL;
    if (!vs || vs->stage != RHI_STAGE_VERTEX) {
        GL_LOG("pipeline %s: no vertex shader", name);
        gl_pipe_failed(GL_NO_ERROR);
        return out;
    }
    if (d->fragment.id && (!fs || fs->stage != RHI_STAGE_FRAGMENT)) {
        GL_LOG("pipeline %s: the fragment shader is not one", name);
        gl_pipe_failed(GL_NO_ERROR);
        return out;
    }
    /* a module compiled after the start (RhiShaderDesc.later): taken here,
       waited for where its compile has not ended (gl_compile.c) */
    GlShader *const stages[2] = {vs, fs};
    for (int i = 0; i < 2; i++) {
        if (stages[i] && stages[i]->job) {
            struct GlJob *job = stages[i]->job;
            stages[i]->job = NULL;
            stages[i]->program = gl_compile_later_take(job);
        }
        if (stages[i] && !stages[i]->program) {
            GL_LOG("pipeline %s: its %s shader was not made after the start (the line above says "
                   "why)",
                   name, i == 0 ? "vertex" : "fragment");
            gl_pipe_failed(GL_NO_ERROR);
            return out;
        }
    }
    GlPipeline *p = NULL;
    const uint32_t id = d3dp_pool_alloc(&g_gl.pipelines, (void **)&p);
    if (!id) {
        /* the first 8 then every 100th, as the other backends' line; the
           10 s summary has the count */
        const uint64_t full = g_gl.pipelines.full;
        if (full <= 8u || full % 100u == 0u) {
            GL_LOG("pipeline pool full (%u); %llu refused so far%s", g_gl.pipelines.cap,
                   (unsigned long long)full,
                   full == 8u ? "; from here every 100th is written" : "");
        }
        return out;
    }
    memset(p, 0, sizeof(*p));
    const uint64_t t0 = gl_now_ns();
    gl_check("before rhi_create_pipeline");

    /* OpenGL ES: the two programs' varyings made to match (gl_es_iface.h),
       and a fragment program where the pipeline has none */
    GLuint vsProg = vs->program, fsProg = fs ? fs->program : 0u;
    int vsVer = 0, fsVer = 0;
    if (gl_profile_es() && !gl_es_pair_programs(d->vertex.id, vs, fs ? d->fragment.id : 0u, fs,
                                                name, &vsProg, &fsProg, &vsVer, &fsVer)) {
        d3dp_pool_release(&g_gl.pipelines, id);
        gl_pipe_failed(GL_NO_ERROR);
        return out;
    }
    /* the vertex program the draws set the vertex textures' bases in
       (OpenGL ES without enough vertex storage blocks: gl_es_fall.c) */
    p->esVsProg = vsProg;
    p->esVsVer = vsVer;
    p->esFsVer = fsVer;
    p->esVsbPoints = vs->esVsbPoints;
    /* the program pipeline and the VAO shared with every pipeline of the same two programs and
       the same vertex layout (gl_share_ppo, gl_share_vao): a change between two such pipelines
       binds neither again, nor the vertex buffers the VAO holds */
    bool vaoMade = false;
    p->ppo = gl_share_ppo(vsProg, fsProg);
    p->vao = gl_share_vao(d, &vaoMade);
    for (uint32_t i = 0; i < d->vertexAttrCount; i++) {
        p->bindingMask |= 1u << d->vertexAttrs[i].binding;
    }
    for (uint32_t i = 0; i < d->vertexBindingCount; i++) {
        const RhiVertexBinding *b = &d->vertexBindings[i];
        p->strides[b->binding] = b->stride;
        p->instanceMask |= b->perInstance ? 1u << b->binding : 0u;
    }
    const GLenum err = gl_first_error();
    if (err != GL_NO_ERROR || !p->ppo || !p->vao) {
        GL_LOG("pipeline %s not created: GL error 0x%04x", name, (unsigned)err);
        gl_unshare_ppo(p->ppo, false);
        gl_unshare_vao(p->vao, false);
        d3dp_pool_release(&g_gl.pipelines, id);
        gl_pipe_failed(err);
        return out;
    }
    gl_check_inputs(d, vsProg, name);
    if (gl_profile_es() && fs && fs->esText && strstr(fs->esText, "index = 1) out") != NULL) {
        gl_dual_outputs_note(fsProg, fsProg != fs->program, fs->name);
    }

    p->mode = s_topology[d->topology];
    memcpy(p->blend, d->blend, sizeof(p->blend));
    p->depthStencil = d->depthStencil;
    memcpy(p->colorFormats, d->colorFormats, sizeof(p->colorFormats));
    p->colorCount = d->colorCount;
    p->depthFormat = d->depthFormat;
    p->samples = d->samples > 1u ? d->samples : 1u;
    p->dstRead = d->dstRead;
    p->noRaster = d->noRaster;
    p->depthFetch =
        gl_profile_es() && fs && fs->esText && strstr(fs->esText, "gl_LastFragDepthARM") != NULL;
    snprintf(p->vsName, sizeof p->vsName, "%s", vs->name);
    snprintf(p->fsName, sizeof p->fsName, "%s", fs ? fs->name : "none");
    /* as Vulkan's (vk_pipeline.c): depth dynamic only with a depth target,
     * blend only on a pipeline with one colour target */
    if ((d->dynamic & RHI_DYN_DEPTH) && g_gl.limits.dynamicDepth &&
        d->depthFormat != RHI_FMT_UNKNOWN) {
        p->dynamic |= RHI_DYN_DEPTH;
    }
    if ((d->dynamic & RHI_DYN_BLEND) && g_gl.limits.dynamicBlend && d->colorCount == 1) {
        p->dynamic |= RHI_DYN_BLEND;
    }
    p->layoutCount = d->layoutCount;
    for (uint32_t g = 0; g < d->layoutCount; g++) {
        p->layoutIds[g] = d->layouts[g].id;
    }
    /* the VAO has been bound, so it exists for the label; the program
     * pipeline object only once a draw binds it */
    if (g_gl.debug && d->debugName && vaoMade) {
        glf.ObjectLabel(GL_VERTEX_ARRAY, p->vao, -1, d->debugName);
    }
    gl_warm_pipeline(id, name,
                     d->drawOnce                                 ? UINT32_MAX
                     : vs->textBytes > (fs ? fs->textBytes : 0u) ? vs->textBytes
                     : fs ? fs->textBytes
                          : 0u); /* its compile finished now, where the driver waits for a draw */
    if (ms) {
        *ms = (float)((double)(gl_now_ns() - t0) / 1e6);
    }
    out.id = id;
    return out;
}

RhiPipeline rhi_create_pipeline(const RhiPipelineDesc *d)
{
    gl_start_screen_end(); /* the shaders made: the renderer's screens from here on */
    return gl_pipe_create(d, NULL);
}

/* Several at once (rhi.h): OpenGL has no threads for this, so the batch
 * is made on the calling thread in order, the caller's wait function
 * called about every RHI_PIPELINE_WAIT_MS with the count made so far. */
uint32_t rhi_create_pipelines(const RhiPipelineDesc *descs, uint32_t n, RhiPipeline *out,
                              RhiPipelineBatch *batch)
{
    uint32_t made = 0;
    gl_start_screen_end(); /* the shaders made: the renderer's screens from here on */
    if (batch) {
        batch->threads = 1;
    }
    if (!descs || !out || n == 0) {
        return 0;
    }
    uint64_t last = gl_now_ns();
    for (uint32_t i = 0; i < n; i++) {
        float ms = 0.0f;
        out[i] = gl_pipe_create(&descs[i], &ms);
        made += out[i].id != 0;
        if (batch && batch->ms) {
            batch->ms[i] = ms;
        }
        const uint64_t now = gl_now_ns();
        if (batch && batch->wait && i + 1 < n &&
            now - last >= (uint64_t)RHI_PIPELINE_WAIT_MS * 1000000ull) {
            batch->wait(batch->ctx, i + 1);
            last = gl_now_ns();
        }
    }
    return made;
}

void rhi_destroy_pipeline(RhiPipeline h)
{
    GlPipeline *p = d3dp_pool_get(&g_gl.pipelines, h.id);
    if (!p) {
        return;
    }
    /* a list recorded this frame may still name them */
    gl_unshare_ppo(p->ppo, true);
    gl_unshare_vao(p->vao, true);
    d3dp_pool_release(&g_gl.pipelines, h.id);
}

/* Compiled while the caller goes on (rhi.h rhi_create_pipelines_begin):
 * not offered here (the background finisher is for the Vulkan phones whose
 * start-up set stopped at the free-memory floor) */
RhiPipelineJobs *rhi_create_pipelines_begin(const RhiPipelineDesc *descs, uint32_t n,
                                            uint32_t maxThreads, bool lowPriority)
{
    (void)descs;
    (void)n;
    (void)maxThreads;
    (void)lowPriority;
    return NULL;
}

bool rhi_create_pipelines_end(RhiPipelineJobs *jobs, bool wait, RhiPipeline *out, float *ms,
                              uint32_t *threads)
{
    (void)jobs;
    (void)wait;
    (void)out;
    (void)ms;
    (void)threads;
    return false;
}

/* ---------------------------------------------------------- OpenGL ES
 * gl_internal.h gl_es_pair_programs: one entry per (vertex, fragment)
 * shader pair a pipeline was made of, with the programs it draws with:
 * the shaders' own where their varyings match, else padded copies
 * (gl_es_iface.h) the entry owns. */
typedef struct GlEsPair {
    uint32_t vsId, fsId;
    GLuint vsProg, fsProg;
    bool ownVs, ownFs;
    int vsVer, fsVer;
} GlEsPair;

static GlEsPair *s_esPairs;
static uint32_t s_esPairCount, s_esPairCap;
static uint32_t s_esPadded;

static GLuint gl_es_pad_compile(GLenum type, const char *text, const GlEsVarying *add, int n,
                                bool asOutputs, const char *name)
{
    char *padded = gl_es_iface_pad(text, add, n, asOutputs);
    if (!padded) {
        GL_LOG("pipeline %s: no memory for the matched varyings", name);
        return 0;
    }
    GLint linked = GL_FALSE;
    char log[1024];
    log[0] = '\0';
    const GLuint p = gl_compile_program(type, padded, name, &linked, log, sizeof(log), 0u);
    if (!p || linked != GL_TRUE) {
        GL_LOG("pipeline %s: the %s program with matched varyings was not made: %s", name,
               type == GL_VERTEX_SHADER ? "vertex" : "fragment", log[0] ? log : "no log");
        if (p) {
            glf.DeleteProgram(p);
        }
        return 0;
    }
    return p;
}

bool gl_es_pair_programs(uint32_t vsId, const GlShader *vs, uint32_t fsId, const GlShader *fs,
                         const char *name, GLuint *vsProg, GLuint *fsProg, int *vsVer, int *fsVer)
{
    for (uint32_t i = 0; i < s_esPairCount; i++) {
        if (s_esPairs[i].vsId == vsId && s_esPairs[i].fsId == fsId) {
            *vsProg = s_esPairs[i].vsProg;
            *fsProg = s_esPairs[i].fsProg;
            *vsVer = s_esPairs[i].vsVer;
            *fsVer = s_esPairs[i].fsVer;
            return true;
        }
    }
    if (!vs->esText) {
        return true; /* nothing to pair from: the programs as they are */
    }
    /* a pipeline without a fragment shader: the empty fragment text with
       the vertex text's #version line (gl_es_iface.h: one version rule) */
    char *emptyFs = fs ? NULL : gl_es_iface_empty_fragment_for(vs->esText);
    const char *fsText = fs ? fs->esText : emptyFs ? emptyFs : gl_es_iface_empty_fragment;
    if (!fsText) {
        return true;
    }
    *vsVer = gl_es_text_version(vs->esText);
    *fsVer = gl_es_text_version(fsText);
    if (!gl_es_versions_agree(name, *vsVer, *fsVer, fs ? fs->name : NULL)) {
        free(emptyFs);
        return false;
    }
    GlEsVarying outs[GL_ES_IFACE_MAX], ins[GL_ES_IFACE_MAX];
    GlEsVarying addFs[GL_ES_IFACE_MAX], addVs[GL_ES_IFACE_MAX];
    const int no = gl_es_iface_list(vs->esText, true, outs, GL_ES_IFACE_MAX);
    const int ni = gl_es_iface_list(fsText, false, ins, GL_ES_IFACE_MAX);
    int nf = 0, nv = 0;
    for (int o = 0; o < no; o++) {
        int match = -1;
        for (int i = 0; i < ni && match < 0; i++) {
            match = ins[i].location == outs[o].location ? i : -1;
        }
        if (match < 0) {
            addFs[nf++] = outs[o];
        } else if (gl_es_iface_differs(&outs[o], &ins[match]) != 0) {
            GL_LOG("pipeline %s: the varyings at location %d differ (vertex \"%s\", fragment "
                   "\"%s\"): OpenGL ES fails its draws",
                   name, outs[o].location, outs[o].line, ins[match].line);
        }
    }
    for (int i = 0; i < ni; i++) {
        bool found = false;
        for (int o = 0; o < no && !found; o++) {
            found = outs[o].location == ins[i].location;
        }
        if (!found) {
            addVs[nv++] = ins[i];
        }
    }
    GlEsPair e;
    memset(&e, 0, sizeof(e));
    e.vsId = vsId;
    e.fsId = fsId;
    e.vsProg = vs->program;
    e.fsProg = fs ? fs->program : 0u;
    if (nv > 0) {
        e.vsProg = gl_es_pad_compile(GL_VERTEX_SHADER, vs->esText, addVs, nv, true, name);
        e.ownVs = e.vsProg != 0;
    }
    if (nf > 0 || !fs) {
        e.fsProg = gl_es_pad_compile(GL_FRAGMENT_SHADER, fsText, addFs, nf, false, name);
        e.ownFs = e.fsProg != 0;
    }
    free(emptyFs);
    e.vsVer = *vsVer;
    e.fsVer = *fsVer;
    if (!e.vsProg || !e.fsProg) {
        if (e.ownVs) {
            glf.DeleteProgram(e.vsProg);
        }
        if (e.ownFs) {
            glf.DeleteProgram(e.fsProg);
        }
        return false;
    }
    if (s_esPairCount == s_esPairCap) {
        const uint32_t cap = s_esPairCap ? s_esPairCap * 2u : 64u;
        GlEsPair *grown = realloc(s_esPairs, (size_t)cap * sizeof(GlEsPair));
        if (!grown) {
            GL_LOG("pipeline %s: no memory for the pairs of OpenGL ES programs", name);
            if (e.ownVs) {
                glf.DeleteProgram(e.vsProg);
            }
            if (e.ownFs) {
                glf.DeleteProgram(e.fsProg);
            }
            return false;
        }
        s_esPairs = grown;
        s_esPairCap = cap;
    }
    s_esPairs[s_esPairCount++] = e;
    if ((nf > 0 || nv > 0) && s_esPadded++ == 0) {
        GL_LOG("OpenGL ES: the stages' varyings matched by declaration (the first, pipeline %s: %d "
               "declared unread in the fragment program, %d unwritten in the vertex program; "
               "OpenGL ES fails a draw whose programs' varyings differ)",
               name, nf, nv);
    }
    *vsProg = e.vsProg;
    *fsProg = e.fsProg;
    return true;
}

void gl_es_pairs_forget(uint32_t shaderId)
{
    for (uint32_t i = 0; i < s_esPairCount;) {
        GlEsPair *e = &s_esPairs[i];
        if (e->vsId != shaderId && e->fsId != shaderId) {
            i++;
            continue;
        }
        if (e->ownVs) {
            gl_defer(GL_GARBAGE_PROGRAM, e->vsProg);
        }
        if (e->ownFs) {
            gl_defer(GL_GARBAGE_PROGRAM, e->fsProg);
        }
        s_esPairs[i] = s_esPairs[--s_esPairCount];
    }
}

void gl_es_pairs_release(void)
{
    for (uint32_t i = 0; i < s_esPairCount; i++) {
        if (s_esPairs[i].ownVs && glf.DeleteProgram) {
            glf.DeleteProgram(s_esPairs[i].vsProg);
        }
        if (s_esPairs[i].ownFs && glf.DeleteProgram) {
            glf.DeleteProgram(s_esPairs[i].fsProg);
        }
    }
    free(s_esPairs);
    s_esPairs = NULL;
    s_esPairCount = s_esPairCap = 0;
    s_esPadded = 0;
}

/* OpenGL ES, a pipeline whose blend reads the second source: the linked
 * fragment program's outputs as the driver reports them (GL_PROGRAM_OUTPUT,
 * GL_LOCATION and GL_LOCATION_INDEX_EXT of GL_EXT_blend_func_extended).  The
 * Adreno 640 (driver V@0490.0) drew sprite_ps's LERP with the destination's
 * colour kept (rd_flat_hw.c's band 0) while sprite_flat_ps, the same output
 * code, blended: this line says whether the driver's program still has an
 * output at index 1 (the layout(index = 1) declaration kept through the
 * link, the program cache and the padded copy).  The first program of each
 * pipeline's form written, up to 24, then only one without index 1 */
#define GL_DUAL_NOTE_PROGRAMS 64
#define GL_DUAL_NOTE_LINES 24
#ifndef GL_LOCATION_INDEX_EXT
#define GL_LOCATION_INDEX_EXT 0x930F
#endif
static void gl_dual_outputs_note(GLuint program, bool padded, const char *module)
{
    static GLuint seen[GL_DUAL_NOTE_PROGRAMS];
    static unsigned nSeen, lines, missing;
    if (!program || !glf.GetProgramInterfaceiv || !glf.GetProgramResourceiv) {
        return;
    }
    for (unsigned i = 0; i < nSeen; i++) {
        if (seen[i] == program) {
            return;
        }
    }
    if (nSeen < GL_DUAL_NOTE_PROGRAMS) {
        seen[nSeen++] = program;
    }
    GLint n = 0;
    glf.GetProgramInterfaceiv(program, GL_PROGRAM_OUTPUT, GL_ACTIVE_RESOURCES, &n);
    char list[160] = "";
    size_t l = 0;
    bool second = false;
    for (GLint i = 0; i < n && i < 8; i++) {
        const GLenum props[2] = {GL_LOCATION, GL_LOCATION_INDEX_EXT};
        GLint v[2] = {-1, -1};
        glf.GetProgramResourceiv(program, GL_PROGRAM_OUTPUT, (GLuint)i, 2, props, 2, NULL, v);
        second = second || v[1] == 1;
        const int k = snprintf(list + l, sizeof list - l, "%slocation %d index %d", i ? ", " : "",
                               v[0], v[1]);
        l += k > 0 && (size_t)k < sizeof list - l ? (size_t)k : 0u;
    }
    const GLenum err = gl_first_error();
    if (second && lines >= GL_DUAL_NOTE_LINES) {
        return;
    }
    if (!second && missing++ > 0 && lines >= GL_DUAL_NOTE_LINES) {
        return;
    }
    lines++;
    GL_LOG("dual-source outputs: %s, fragment program %u (%s): %d outputs (%s)%s%s",
           module[0] ? module : "?", program,
           padded ? "its padded copy, gl_es_iface.h" : "the shader's own", (int)n,
           l ? list : "none read", err != GL_NO_ERROR ? "; the query refused with a GL error" : "",
           second ? "" : ": NO output at index 1, the second source reads undefined");
}

/* OpenGL ES's one version rule (gl_es_iface.h gl_es_text_version): a
 * pair whose texts' #version lines differ is refused, as the Adreno 640's
 * driver refuses its draws ("shader version mismatch" in the program
 * pipeline's validation, GL_INVALID_OPERATION at each draw) while Mesa
 * draws it.  The first GL_ES_VERSION_LINES refusals each get a line:
 *   pipeline NAME: refused: its stages' #version lines differ (vertex 320,
 *   fragment 310 (the empty fragment text)); OpenGL ES drivers may refuse
 *   every draw of it */
#define GL_ES_VERSION_LINES 16u

bool gl_es_versions_agree(const char *name, int vsVer, int fsVer, const char *fsName)
{
    static uint32_t s_refused;
    if (vsVer == fsVer) {
        return true;
    }
    if (s_refused++ < GL_ES_VERSION_LINES) {
        GL_LOG("pipeline %s: refused: its stages' #version lines differ (vertex %d, fragment %d "
               "(%s)); OpenGL ES drivers may refuse every draw of it (%u so far)",
               name, vsVer, fsVer, fsName ? fsName : "the empty fragment text", s_refused);
    }
    return false;
}

/* ------------------------------------- the shared program pipelines and VAOs
 * A program pipeline object is its two programs; a VAO is the vertex layout (each attribute's
 * location, format, offset and binding, each binding's divisor; the strides go with
 * glBindVertexBuffer, gl_cmd.c gl_flush, so they are in the key too: a shared VAO keeps the
 * buffers bound with them).  Pipelines that differ only in their fixed-function state (blend,
 * depth, stencil, raster) share both, so gl_flush's shadow (s.ppo, s.vao, the command list's
 * vbVao) binds neither again between them: the same programs and the same layout, the same
 * draws.  Counted; the last pipeline's release defers the object's delete as before. */
#define GL_SHARE_MAX 1024u

typedef struct GlVaoKey {
    uint32_t attrCount, bindingCount;
    uint32_t attr[RHI_MAX_VERTEX_ATTRS][4];    /* location, format, offset, binding */
    uint32_t binding[RHI_MAX_VERTEX_ATTRS][3]; /* binding, stride, per instance */
} GlVaoKey;

static struct {
    struct {
        GLuint vs, fs, ppo;
        uint32_t refs;
    } ppo[GL_SHARE_MAX];

    uint32_t ppoN;

    struct {
        GlVaoKey key;
        GLuint vao;
        uint32_t refs;
    } vao[GL_SHARE_MAX];

    uint32_t vaoN;
    uint64_t ppoShared, vaoShared; /* pipelines given an object another one holds */
    uint64_t asked;                /* pipelines made (each asks for its program pipeline) */
} s_share;

static void gl_vao_key(const RhiPipelineDesc *d, GlVaoKey *k)
{
    memset(k, 0, sizeof(*k));
    k->attrCount =
        d->vertexAttrCount < RHI_MAX_VERTEX_ATTRS ? d->vertexAttrCount : RHI_MAX_VERTEX_ATTRS;
    k->bindingCount =
        d->vertexBindingCount < RHI_MAX_VERTEX_ATTRS ? d->vertexBindingCount : RHI_MAX_VERTEX_ATTRS;
    for (uint32_t i = 0; i < k->attrCount; i++) {
        const RhiVertexAttr *a = &d->vertexAttrs[i];
        k->attr[i][0] = a->location;
        k->attr[i][1] = (uint32_t)a->format;
        k->attr[i][2] = a->offset;
        k->attr[i][3] = a->binding;
    }
    for (uint32_t i = 0; i < k->bindingCount; i++) {
        const RhiVertexBinding *b = &d->vertexBindings[i];
        k->binding[i][0] = b->binding;
        k->binding[i][1] = b->stride;
        k->binding[i][2] = b->perInstance ? 1u : 0u;
    }
}

GLuint gl_share_ppo(GLuint vsProg, GLuint fsProg)
{
    uint32_t freeAt = s_share.ppoN;
    s_share.asked++;
    for (uint32_t i = 0; i < s_share.ppoN; i++) {
        if (s_share.ppo[i].refs && s_share.ppo[i].vs == vsProg && s_share.ppo[i].fs == fsProg) {
            s_share.ppo[i].refs++;
            s_share.ppoShared++;
            return s_share.ppo[i].ppo;
        }
        if (!s_share.ppo[i].refs && freeAt == s_share.ppoN) {
            freeAt = i;
        }
    }
    GLuint ppo = 0;
    glf.GenProgramPipelines(1, &ppo);
    glf.UseProgramStages(ppo, GL_VERTEX_SHADER_BIT, vsProg);
    glf.UseProgramStages(ppo, GL_FRAGMENT_SHADER_BIT, fsProg);
    if (freeAt < GL_SHARE_MAX) {
        /* past the table's size a pipeline keeps an object of its own (refs 0 never matches) */
        s_share.ppo[freeAt].vs = vsProg;
        s_share.ppo[freeAt].fs = fsProg;
        s_share.ppo[freeAt].ppo = ppo;
        s_share.ppo[freeAt].refs = 1;
        s_share.ppoN += freeAt == s_share.ppoN ? 1u : 0u;
    }
    return ppo;
}

GLuint gl_share_vao(const RhiPipelineDesc *d, bool *made)
{
    GlVaoKey k;
    gl_vao_key(d, &k);
    *made = false;
    uint32_t freeAt = s_share.vaoN;
    for (uint32_t i = 0; i < s_share.vaoN; i++) {
        if (s_share.vao[i].refs && memcmp(&s_share.vao[i].key, &k, sizeof(k)) == 0) {
            s_share.vao[i].refs++;
            s_share.vaoShared++;
            return s_share.vao[i].vao;
        }
        if (!s_share.vao[i].refs && freeAt == s_share.vaoN) {
            freeAt = i;
        }
    }
    /* the vertex layout; the VAO bound before is bound again after */
    GLint prevVao = 0;
    GLuint vao = 0;
    glf.GetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
    glf.GenVertexArrays(1, &vao);
    glf.BindVertexArray(vao);
    for (uint32_t i = 0; i < d->vertexAttrCount; i++) {
        const RhiVertexAttr *a = &d->vertexAttrs[i];
        const GlVertexFormat *vf = &s_vertexFormats[a->format];
        glf.EnableVertexAttribArray(a->location);
        if (vf->integer) {
            glf.VertexAttribIFormat(a->location, vf->size, vf->type, a->offset);
        } else {
            glf.VertexAttribFormat(a->location, vf->size, vf->type, vf->normalized, a->offset);
        }
        glf.VertexAttribBinding(a->location, a->binding);
    }
    for (uint32_t i = 0; i < d->vertexBindingCount; i++) {
        const RhiVertexBinding *b = &d->vertexBindings[i];
        glf.VertexBindingDivisor(b->binding, b->perInstance ? 1u : 0u);
    }
    glf.BindVertexArray((GLuint)prevVao);
    *made = true;
    if (freeAt < GL_SHARE_MAX && d->vertexAttrCount <= RHI_MAX_VERTEX_ATTRS &&
        d->vertexBindingCount <= RHI_MAX_VERTEX_ATTRS) {
        s_share.vao[freeAt].key = k;
        s_share.vao[freeAt].vao = vao;
        s_share.vao[freeAt].refs = 1;
        s_share.vaoN += freeAt == s_share.vaoN ? 1u : 0u;
    }
    return vao;
}

/* a pipeline's release: the object deleted when no other pipeline holds it (deferred past the
   frames in flight where the pipeline was live, at once where its creation failed) */
void gl_unshare_ppo(GLuint ppo, bool deferred)
{
    if (!ppo) {
        return;
    }
    for (uint32_t i = 0; i < s_share.ppoN; i++) {
        if (s_share.ppo[i].refs && s_share.ppo[i].ppo == ppo) {
            if (--s_share.ppo[i].refs) {
                return;
            }
            break;
        }
    }
    if (deferred) {
        gl_defer(GL_GARBAGE_PIPELINE, ppo);
    } else {
        glf.DeleteProgramPipelines(1, &ppo);
    }
}

void gl_unshare_vao(GLuint vao, bool deferred)
{
    if (!vao) {
        return;
    }
    for (uint32_t i = 0; i < s_share.vaoN; i++) {
        if (s_share.vao[i].refs && s_share.vao[i].vao == vao) {
            if (--s_share.vao[i].refs) {
                return;
            }
            break;
        }
    }
    if (deferred) {
        gl_defer(GL_GARBAGE_VAO, vao);
    } else {
        glf.DeleteVertexArrays(1, &vao);
    }
}

/* the shutdown (gl_resource.c): every shared object deleted once, the table emptied */
void gl_share_release(GLuint ppo, GLuint vao)
{
    gl_unshare_ppo(ppo, false);
    gl_unshare_vao(vao, false);
}

void gl_share_counts(uint64_t *ppoShared, uint64_t *vaoShared, uint64_t *made, uint32_t *ppos,
                     uint32_t *vaos)
{
    *made = s_share.asked;
    uint32_t a = 0, b = 0;
    for (uint32_t i = 0; i < s_share.ppoN; i++) {
        a += s_share.ppo[i].refs ? 1u : 0u;
    }
    for (uint32_t i = 0; i < s_share.vaoN; i++) {
        b += s_share.vao[i].refs ? 1u : 0u;
    }
    *ppoShared = s_share.ppoShared;
    *vaoShared = s_share.vaoShared;
    *ppos = a;
    *vaos = b;
}
