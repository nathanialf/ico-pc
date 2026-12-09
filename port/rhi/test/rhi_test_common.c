/* rhi_test_common.c: headless rendering through port/rhi/rhi.h on any
 * backend, checked texel by texel (generalised from rhi_vk_test.c; the
 * expected values are the same as there).
 *
 * A 64x32 RGBA8 target with a D32F+S8 depth-stencil is split into eight
 * 16x16 cells, each exercising one feature the GS emulation needs:
 *
 *   0  dual-source blend, SRC1_COLOR factors
 *   1  dual-source blend, SRC1_ALPHA factor with an RGB-only colour mask
 *      (0 and 1 keep the clear colour on a device without dual-source
 *      blending: rhi_vk_nodual and rhi_gl_nodual fake one)
 *   2  stencil DECR_WRAP 0 -> 255, then EQUAL 255
 *   3  stencil REPLACE 255, INCR_WRAP -> 0, then EQUAL 0
 *   4  reversed-Z: depth cleared to 0, GEQUAL with writes
 *   5  colour mask R|A
 *   6  texture uploaded by copy, sampled nearest, drawn indexed
 *   7  untouched (clear colour)
 *
 * Then cells of their own targets: BC textures, the fill rule (edges through
 * pixel centres), a list recorded on this thread and ended and submitted on
 * another (the window's render thread, port/platform/render_thread.c),
 * multisampling, the destination read, dynamic state.
 *
 * Plus an RGBA8_UINT target (integer clear and integer output), R8 texture
 * copies (a whole copy, then a second copy over part of it: same-state copy
 * ordering), a device-local vertex buffer filled by rhi_cmd_copy_buffer, depth
 * readback, and three frames to cycle the frame slots.  Every expected
 * value is exact.  Buffer-to-texture copies use rhi_limits()'s pitch and
 * offset alignment (1/4 on Vulkan, 256/512 on D3D12). */
#include "rhi_test_common.h"
#include "rhi.h"
#include "rhi_bind_cache.h"
#include "rhi_test_dxil.h"
#include "rhi_test_glsl.h"
#include "rhi_test_glsl_es.h"
#include "rhi_test_hlsl.h"
#include "rhi_test_spv.h"
#include "ico_thread.h"
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

FILE *g_rhiTestLog;

void rhi_test_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    fflush(stdout);
    if (g_rhiTestLog && g_rhiTestLog != stdout) {
        va_start(ap, fmt);
        vfprintf(g_rhiTestLog, fmt, ap);
        va_end(ap);
        fflush(g_rhiTestLog);
    }
}

#define W 64
#define H 32
#define CELL 16

typedef struct Vtx {
    float x, y, z;
    uint8_t rgba[4];
    float u, v;
} Vtx;

typedef struct TestCB {
    float src1[4];
    uint32_t uintValue[4];
} TestCB;

static int failures;
static const char *s_label = "rhi_test";

static void fail(const char *fmt, int a, int b, int c, const uint8_t *got, const uint8_t *want)
{
    char where[96];
    snprintf(where, sizeof(where), fmt, a, b, c);
    rhi_test_log("FAIL %s: got %3u %3u %3u %3u, expected %3u %3u %3u %3u\n", where, got[0], got[1],
                 got[2], got[3], want[0], want[1], want[2], want[3]);
    failures++;
}

/* Six vertices of a quad over pixels [x0,x1) x [y0,y1) of a w x h target,
 * in D3D-style NDC (y up); the backend's viewport maps it y-down. */
static void quad(Vtx *v, float x0, float y0, float x1, float y1, float w, float h, float z,
                 uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    float nx0 = x0 / w * 2.0f - 1.0f, nx1 = x1 / w * 2.0f - 1.0f;
    float ny0 = 1.0f - y0 / h * 2.0f, ny1 = 1.0f - y1 / h * 2.0f;
    const float px[6] = {nx0, nx1, nx0, nx0, nx1, nx1};
    const float py[6] = {ny0, ny0, ny1, ny1, ny0, ny1};
    const float pu[6] = {0, 1, 0, 0, 1, 1};
    const float pv[6] = {0, 0, 1, 1, 0, 1};
    for (int i = 0; i < 6; i++) {
        v[i] = (Vtx){px[i], py[i], z, {r, g, b, a}, pu[i], pv[i]};
    }
}

static void cellQuad(Vtx *v, int cell, float z, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    float x = (float)((cell % 4) * CELL), y = (float)((cell / 4) * CELL);
    quad(v, x, y, x + CELL, y + CELL, W, H, z, r, g, b, a);
}

typedef struct Ctx {
    RhiBindGroupLayout l0, l1, l2;
    RhiBindGroupLayout layouts[3]; /* l0, l1, l2, for the descriptions */
    RhiShader vs, psDual, psColor, psTex, psUint;
    RhiShader psDepthResolve;   /* multisampling: the depth's largest sample */
    RhiShader psRov, psSubpass; /* the destination read (dstReadCell) */
} Ctx;

/* color RHI_FMT_UNKNOWN: no colour target (a depth-only pass); samples the
 * targets' count (0: single-sampled) */
static void pipelineDesc(const Ctx *c, RhiShader ps, RhiFormat color, RhiFormat depth,
                         const RhiBlendState *blend, const RhiDepthStencilState *ds,
                         const char *name, uint32_t samples, RhiPipelineDesc *out)
{
    static const RhiVertexBinding vb = {0, sizeof(Vtx), false};
    static const RhiVertexAttr va[3] = {
        {0, 0, RHI_VTX_F32x3, offsetof(Vtx, x)},
        {1, 0, RHI_VTX_U8x4_UNORM, offsetof(Vtx, rgba)},
        {2, 0, RHI_VTX_F32x2, offsetof(Vtx, u)},
    };
    RhiPipelineDesc d = {0};
    d.vertex = c->vs;
    d.fragment = ps;
    d.layouts = c->layouts;
    d.layoutCount = 3;
    d.vertexBindings = &vb;
    d.vertexBindingCount = 1;
    d.vertexAttrs = va;
    d.vertexAttrCount = 3;
    d.topology = RHI_TOPO_TRIANGLE_LIST;
    d.cullNone = true;
    d.blend[0] = *blend;
    if (ds) {
        d.depthStencil = *ds;
    }
    d.colorFormats[0] = color;
    d.colorCount = color != RHI_FMT_UNKNOWN ? 1u : 0u;
    d.depthFormat = depth;
    d.debugName = name;
    d.samples = samples;
    *out = d;
}

static RhiPipeline makePipelineN(const Ctx *c, RhiShader ps, RhiFormat color, RhiFormat depth,
                                 const RhiBlendState *blend, const RhiDepthStencilState *ds,
                                 const char *name, uint32_t samples)
{
    RhiPipelineDesc d;
    pipelineDesc(c, ps, color, depth, blend, ds, name, samples, &d);
    RhiPipeline p = rhi_create_pipeline(&d);
    if (!p.id) {
        rhi_test_log("FAIL pipeline %s not created\n", name);
        failures++;
    }
    return p;
}

static RhiPipeline makePipeline(const Ctx *c, RhiShader ps, RhiFormat color, RhiFormat depth,
                                const RhiBlendState *blend, const RhiDepthStencilState *ds,
                                const char *name)
{
    return makePipelineN(c, ps, color, depth, blend, ds, name, 0u);
}

/* Direct3D 11 compiles the HLSL itself at run time (FXC): the test's one
 * source file as the table its includes resolve against (there are none) */
static const RhiShaderSource s_hlslSources[1] = {
    {"rhi_test.hlsl", rhi_test_hlsl, sizeof(rhi_test_hlsl) - 1u}};

static RhiShader makeShader(RhiShaderStage stage, const void *code, size_t size, const char *entry)
{
    RhiShaderDesc d = {0};
    d.stage = stage;
    d.bytecode = code;
    d.bytecodeSize = size;
    d.entryPoint = entry;
    d.debugName = entry;
    if (rhi_backend() == RHI_BACKEND_D3D11) {
        d.bytecode = NULL;
        d.bytecodeSize = 0;
        d.hlslFile = "rhi_test.hlsl";
        d.defines = "";
        d.sources = s_hlslSources;
        d.sourceCount = 1;
    }
    RhiShader s = rhi_create_shader(&d);
    if (!s.id) {
        rhi_test_log("FAIL shader %s not created\n", entry);
        failures++;
    }
    return s;
}

static void expectRGBA(const uint8_t *img, uint32_t pitch, int x, int y, uint8_t r, uint8_t g,
                       uint8_t b, uint8_t a, int frame)
{
    const uint8_t *p = img + (size_t)y * pitch + (size_t)x * 4;
    const uint8_t want[4] = {r, g, b, a};
    if (memcmp(p, want, 4) != 0) {
        fail("frame %d pixel (%d,%d)", frame, x, y, p, want);
    }
}

/* every pixel of a cell must hold the same value */
static void expectCell(const uint8_t *img, uint32_t pitch, int cell, uint8_t r, uint8_t g,
                       uint8_t b, uint8_t a, int frame)
{
    int x0 = (cell % 4) * CELL, y0 = (cell / 4) * CELL;
    int before = failures;
    for (int y = y0; y < y0 + CELL && failures == before; y++) {
        for (int x = x0; x < x0 + CELL && failures == before; x++) {
            expectRGBA(img, pitch, x, y, r, g, b, a, frame);
        }
    }
    if (failures != before) {
        rhi_test_log("     (cell %d)\n", cell);
    }
}

/* Texture packs: block-compressed textures.  A BC1 texture with a full
 * chain (8x8, 4x4 and the levels under one block, 2x2 and 1x1, which copy
 * their real size) and a BC3 4x4, uploaded by buffer copies at the
 * backend's pitch and offset alignment, each level drawn into its own
 * 16x16 cell through a nearest sampler pinned to it (minLod = maxLod) and
 * read back exactly: every block is one solid colour, so the decode is
 * exact on any implementation.  Skipped (not failed) on a device without
 * BC. */
static void bcBlock(uint8_t *o, uint16_t c565, int bc3, uint8_t alpha)
{
    if (bc3) {
        /* alpha0 = alpha1 = alpha, every 3-bit index 0 */
        memset(o, 0, 8);
        o[0] = o[1] = alpha;
        o += 8;
    }
    /* colour0 = colour1, every 2-bit index 0: colour0 */
    o[0] = o[2] = (uint8_t)(c565 & 0xFF);
    o[1] = o[3] = (uint8_t)(c565 >> 8);
    o[4] = o[5] = o[6] = o[7] = 0;
}

static void bcCell(const Ctx *c)
{
    const RhiLimits *lim = rhi_limits();
    if (!lim->bcTextures) {
        rhi_test_log("SKIP %s: BC cell (no BC formats on this device)\n", s_label);
        return;
    }

    enum { LEVELS = 4, BW = 5 * CELL, BH = CELL };

    static const uint16_t colour[LEVELS + 1] = {0xF800, 0x07E0, 0x001F, 0xFFFF, 0xF81F};
    static const uint8_t want[LEVELS + 1][4] = {{255, 0, 0, 255},
                                                {0, 255, 0, 255},
                                                {0, 0, 255, 255},
                                                {255, 255, 255, 255},
                                                {255, 0, 255, 128}};
    const RhiFormat CF = RHI_FMT_RGBA8_UNORM;
    const uint32_t pa = lim->copyRowPitchAlign ? lim->copyRowPitchAlign : 1u;
    uint32_t oa = lim->copyOffsetAlign ? lim->copyOffsetAlign : 1u;
    oa = oa < 16u ? 16u : oa; /* and a whole block */

    RhiTexture tgt = rhi_create_texture(
        &(RhiTextureDesc){BW, BH, 1, CF, RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC, "bc target", 0});
    RhiTexture bc1 = rhi_create_texture(&(RhiTextureDesc){
        8, 8, LEVELS, RHI_FMT_BC1_UNORM, RHI_TEX_SAMPLED | RHI_TEX_COPY_DST, "bc1", 0});
    RhiTexture bc3 = rhi_create_texture(&(RhiTextureDesc){
        4, 4, 1, RHI_FMT_BC3_UNORM, RHI_TEX_SAMPLED | RHI_TEX_COPY_DST, "bc3", 0});
    /* a block texture is never a target */
    RhiTexture bad = rhi_create_texture(
        &(RhiTextureDesc){4, 4, 1, RHI_FMT_BC1_UNORM, RHI_TEX_RENDER_TARGET, "bc target?", 0});
    RhiBuffer ring = rhi_create_buffer(
        &(RhiBufferDesc){65536, RHI_BUF_VERTEX | RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "bc ring"});
    uint8_t *map = ring.id ? rhi_map_buffer(ring) : NULL;
    RhiBlendState opaque = {.writeMask = 0xF};
    RhiPipeline pipe = makePipeline(c, c->psTex, CF, RHI_FMT_UNKNOWN, &opaque, NULL, "bc");
    RhiSampler smp[LEVELS];
    int ok = tgt.id && bc1.id && bc3.id && map && pipe.id;
    for (int l = 0; l < LEVELS; l++) {
        RhiSamplerDesc sd = {RHI_FILTER_NEAREST,
                             RHI_FILTER_NEAREST,
                             RHI_FILTER_NEAREST,
                             RHI_WRAP_CLAMP,
                             RHI_WRAP_CLAMP,
                             1.0f,
                             0.0f,
                             (float)l,
                             (float)l};
        smp[l] = rhi_create_sampler(&sd);
        ok = ok && smp[l].id;
    }
    if (bad.id) {
        rhi_test_log("FAIL %s: a BC render target was created\n", s_label);
        failures++;
        rhi_destroy_texture(bad);
    }
    if (!ok) {
        rhi_test_log("FAIL %s: BC cell resources\n", s_label);
        failures++;
        return;
    }

    /* the quads, then the levels' blocks */
    Vtx v[(LEVELS + 1) * 6];
    for (int i = 0; i <= LEVELS; i++) {
        quad(&v[i * 6], (float)(i * CELL), 0, (float)(i * CELL + CELL), CELL, BW, BH, 0.0f, 255,
             255, 255, 255);
    }
    memcpy(map, v, sizeof(v));
    uint64_t off = 4096;
    RhiCommandList cl = rhi_begin_commands();
    RhiTextureBarrier up[3] = {{bc1, RHI_STATE_UNDEFINED, RHI_STATE_COPY_DST},
                               {bc3, RHI_STATE_UNDEFINED, RHI_STATE_COPY_DST},
                               {tgt, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET}};
    rhi_cmd_barrier(cl, up, 3);
    for (int l = 0; l <= LEVELS; l++) {
        const int isBc3 = l == LEVELS;
        const uint32_t w = isBc3 ? 4u : 8u >> l, h = w;
        const uint32_t bb = isBc3 ? 16u : 8u;
        const uint32_t bw = (w + 3u) / 4u, bh = (h + 3u) / 4u;
        const uint32_t pitch = (bw * bb + pa - 1u) / pa * pa;
        off = (off + oa - 1u) / oa * oa;
        for (uint32_t by = 0; by < bh; by++) {
            for (uint32_t bx = 0; bx < bw; bx++) {
                bcBlock(map + off + (uint64_t)by * pitch + (uint64_t)bx * bb, colour[l], isBc3,
                        0x80);
            }
        }
        rhi_cmd_copy_buffer_to_texture(cl, ring, off, pitch, isBc3 ? bc3 : bc1,
                                       isBc3 ? 0u : (uint32_t)l, (RhiRect){0, 0, w, h});
        off += (uint64_t)pitch * bh;
    }
    RhiTextureBarrier rd[2] = {{bc1, RHI_STATE_COPY_DST, RHI_STATE_SHADER_READ},
                               {bc3, RHI_STATE_COPY_DST, RHI_STATE_SHADER_READ}};
    rhi_cmd_barrier(cl, rd, 2);
    RhiRenderPassDesc rp = {0};
    rp.color[0] = (RhiColorAttachment){
        tgt, RHI_LOAD_CLEAR, {0.0f, 0.0f, 0.0f, 0.0f}, RHI_STORE_STORE, false, {0}};
    rp.colorCount = 1;
    rp.width = BW;
    rp.height = BH;
    rhi_cmd_begin_render_pass(cl, &rp);
    rhi_cmd_set_pipeline(cl, pipe);
    rhi_cmd_set_vertex_buffer(cl, 0, ring, 0);
    for (int i = 0; i <= LEVELS; i++) {
        RhiBinding tb[2] = {{0}, {0}};
        tb[0].slot = 1;
        tb[0].type = RHI_BIND_SAMPLED_TEXTURE;
        tb[0].texture = i == LEVELS ? bc3 : bc1;
        tb[1].slot = 1;
        tb[1].type = RHI_BIND_SAMPLER;
        tb[1].sampler = smp[i == LEVELS ? 0 : i];
        RhiBindGroupDesc tbd = {c->l2, tb, 2};
        rhi_cmd_set_bind_group(cl, 2, rhi_create_bind_group(&tbd));
        rhi_cmd_draw(cl, 6, (uint32_t)i * 6u, 1);
    }
    rhi_cmd_end_render_pass(cl);
    RhiTextureBarrier post = {tgt, RHI_STATE_RENDER_TARGET, RHI_STATE_COPY_SRC};
    rhi_cmd_barrier(cl, &post, 1);
    rhi_end_commands(cl);
    rhi_submit(cl);

    static uint8_t img[BW * BH * 4];
    uint32_t pitch = 0;
    if (!rhi_readback_texture(tgt, RHI_ASPECT_COLOR, img, sizeof(img), &pitch)) {
        rhi_test_log("FAIL %s: BC target readback\n", s_label);
        failures++;
    } else {
        for (int i = 0; i <= LEVELS; i++) {
            for (int k = 0; k < 3; k++) {
                expectRGBA(img, pitch, i * CELL + 2 + k * 6, 2 + k * 6, want[i][0], want[i][1],
                           want[i][2], want[i][3], 100 + i);
            }
        }
    }
    rhi_destroy_pipeline(pipe);
    for (int l = 0; l < LEVELS; l++) {
        rhi_destroy_sampler(smp[l]);
    }
    rhi_destroy_texture(bc1);
    rhi_destroy_texture(bc3);
    rhi_destroy_texture(tgt);
    rhi_destroy_buffer(ring);
    if (!failures) {
        rhi_test_log("%s: BC cell passed (BC1 8x8 with 4 levels, BC3 4x4)\n", s_label);
    }
}

/* The fill rule (the renderer's GS emulation puts GS integer coordinates on
 * pixel centres, rd_replay.c, so its sprite and screen edges are ties): on a
 * 16 x 16 RGBA8 target cleared to 0, a red quad over (2.5, 2.5)-(6.5, 6.5)
 * and a green one under it over (2.5, 6.5)-(6.5, 10.5), every edge through
 * pixel centres.  Direct3D's and Vulkan's top-left rule takes the top and
 * left edges' pixels and leaves the bottom and right ones: red rows 2..5,
 * green rows 6..9 (the shared edge's row once, green's), columns 2..5,
 * everything else the clear.  On OpenGL the rule is the driver's (the
 * backend picks the clip origin that gives this one on Mesa,
 * docs/port/RHI.md "OpenGL"). */
static void fillRuleCell(const Ctx *c)
{
    enum { FS = 16 };

    const RhiFormat CF = RHI_FMT_RGBA8_UNORM;
    RhiTexture tgt = rhi_create_texture(&(RhiTextureDesc){
        FS, FS, 1, CF, RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC, "fill rule target", 0});
    RhiBuffer ring = rhi_create_buffer(
        &(RhiBufferDesc){4096, RHI_BUF_VERTEX, RHI_MEM_UPLOAD, "fill rule verts"});
    uint8_t *map = ring.id ? rhi_map_buffer(ring) : NULL;
    RhiBlendState opaque = {.writeMask = 0xF};
    RhiPipeline pipe = makePipeline(c, c->psColor, CF, RHI_FMT_UNKNOWN, &opaque, NULL, "fill rule");
    if (!tgt.id || !map || !pipe.id) {
        rhi_test_log("FAIL %s: fill rule resources\n", s_label);
        failures++;
        return;
    }
    Vtx v[12];
    quad(&v[0], 2.5f, 2.5f, 6.5f, 6.5f, FS, FS, 0.0f, 255, 0, 0, 255);
    quad(&v[6], 2.5f, 6.5f, 6.5f, 10.5f, FS, FS, 0.0f, 0, 255, 0, 255);
    memcpy(map, v, sizeof(v));
    RhiCommandList cl = rhi_begin_commands();
    RhiTextureBarrier pre = {tgt, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET};
    rhi_cmd_barrier(cl, &pre, 1);
    RhiRenderPassDesc rp;
    memset(&rp, 0, sizeof(rp));
    rp.color[0].texture = tgt;
    rp.color[0].load = RHI_LOAD_CLEAR;
    rp.colorCount = 1;
    rp.width = FS;
    rp.height = FS;
    rhi_cmd_begin_render_pass(cl, &rp);
    rhi_cmd_set_pipeline(cl, pipe);
    rhi_cmd_set_vertex_buffer(cl, 0, ring, 0);
    rhi_cmd_draw(cl, 12, 0, 1);
    rhi_cmd_end_render_pass(cl);
    RhiTextureBarrier post = {tgt, RHI_STATE_RENDER_TARGET, RHI_STATE_COPY_SRC};
    rhi_cmd_barrier(cl, &post, 1);
    rhi_end_commands(cl);
    rhi_submit(cl);

    static uint8_t img[FS * FS * 4];
    uint32_t pitch = 0;
    if (!rhi_readback_texture(tgt, RHI_ASPECT_COLOR, img, sizeof(img), &pitch)) {
        rhi_test_log("FAIL %s: fill rule readback\n", s_label);
        failures++;
    } else {
        const int before = failures;
        for (int y = 0; y < FS; y++) {
            for (int x = 0; x < FS; x++) {
                const int in = x >= 2 && x <= 5;
                const uint8_t r = in && y >= 2 && y <= 5 ? 255 : 0;
                const uint8_t g = in && y >= 6 && y <= 9 ? 255 : 0;
                expectRGBA(img, pitch, x, y, r, g, 0, (r | g) != 0 ? 255 : 0, 200);
                if (failures - before >= 4) {
                    break;
                }
            }
            if (failures - before >= 4) {
                break;
            }
        }
        if (failures != before) {
            rhi_test_log("FAIL %s: the fill rule: edges through pixel centres are not the "
                         "top-left rule's\n",
                         s_label);
        } else {
            rhi_test_log("%s: fill rule cell passed (top and left edges in, bottom and right "
                         "out)\n",
                         s_label);
        }
    }
    rhi_destroy_pipeline(pipe);
    rhi_destroy_texture(tgt);
    rhi_destroy_buffer(ring);
}

/* A list recorded on this thread, ended and submitted on another (the
 * window's render thread: port/platform/render_thread.c; Vulkan and D3D12,
 * not a backend that takes every call on one thread,
 * RhiLimits.singleThreadCommands).  The fill rule's two squares are drawn
 * into a reference target whole on this thread, then the same list into a
 * second target, whose end and submit go to a thread of their own; the
 * call guard (rhi.h rhi_set_call_guard) says the other thread is busy, so
 * the readback that follows waits for it (the guard's wait joins it) before
 * it runs.  The two read back byte for byte equal, and the guard waited. */
typedef struct ThreadSubmit {
    RhiCommandList cl;
    int done;
} ThreadSubmit;

static _Thread_local int t_submitter; /* set on the submitting thread */
static IcoThread *s_submitThread;
static int s_submitBusy, s_guardWaits;

static void submitOnThread(void *arg)
{
    ThreadSubmit *s = arg;
    t_submitter = 1;
    rhi_end_commands(s->cl);
    rhi_submit(s->cl);
    __atomic_store_n(&s->done, 1, __ATOMIC_RELEASE);
}

static bool submitGuardBusy(void *u)
{
    (void)u;
    return !t_submitter && __atomic_load_n(&s_submitBusy, __ATOMIC_ACQUIRE) != 0;
}

static void submitGuardWait(void *u)
{
    (void)u;
    if (s_submitThread != NULL) {
        ico_thread_join(s_submitThread);
        s_submitThread = NULL;
    }
    __atomic_store_n(&s_submitBusy, 0, __ATOMIC_RELEASE);
    s_guardWaits++;
}

/* the fill rule cell's two squares into tgt (RENDER_TARGET from UNDEFINED,
 * then COPY_SRC); the list left open */
static RhiCommandList threadCellRecord(RhiTexture tgt, RhiPipeline pipe, RhiBuffer ring, int fs)
{
    RhiCommandList cl = rhi_begin_commands();
    RhiTextureBarrier pre = {tgt, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET};
    rhi_cmd_barrier(cl, &pre, 1);
    RhiRenderPassDesc rp;
    memset(&rp, 0, sizeof(rp));
    rp.color[0].texture = tgt;
    rp.color[0].load = RHI_LOAD_CLEAR;
    rp.colorCount = 1;
    rp.width = (uint32_t)fs;
    rp.height = (uint32_t)fs;
    rhi_cmd_begin_render_pass(cl, &rp);
    rhi_cmd_set_pipeline(cl, pipe);
    rhi_cmd_set_vertex_buffer(cl, 0, ring, 0);
    rhi_cmd_draw(cl, 12, 0, 1);
    rhi_cmd_end_render_pass(cl);
    RhiTextureBarrier post = {tgt, RHI_STATE_RENDER_TARGET, RHI_STATE_COPY_SRC};
    rhi_cmd_barrier(cl, &post, 1);
    return cl;
}

/* h rows of w RGBA8 texels, pitch bytes apart, equal */
static bool rowsEqual(const uint8_t *a, const uint8_t *b, uint32_t pitch, int w, int h)
{
    for (int y = 0; y < h; y++) {
        if (memcmp(a + (size_t)y * pitch, b + (size_t)y * pitch, (size_t)w * 4) != 0) {
            return false;
        }
    }
    return true;
}

static void threadSubmitCell(const Ctx *c)
{
    enum { FS = 16 };

    if (rhi_limits()->singleThreadCommands) {
        rhi_test_log("%s: thread submit cell skipped (this backend takes every call on one "
                     "thread)\n",
                     s_label);
        return;
    }
    const RhiFormat CF = RHI_FMT_RGBA8_UNORM;
    RhiTexture ref = rhi_create_texture(&(RhiTextureDesc){
        FS, FS, 1, CF, RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC, "thread submit reference", 0});
    RhiTexture tgt = rhi_create_texture(&(RhiTextureDesc){
        FS, FS, 1, CF, RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC, "thread submit target", 0});
    RhiBuffer ring = rhi_create_buffer(
        &(RhiBufferDesc){4096, RHI_BUF_VERTEX, RHI_MEM_UPLOAD, "thread submit verts"});
    uint8_t *map = ring.id ? rhi_map_buffer(ring) : NULL;
    RhiBlendState opaque = {.writeMask = 0xF};
    RhiPipeline pipe =
        makePipeline(c, c->psColor, CF, RHI_FMT_UNKNOWN, &opaque, NULL, "thread submit");
    if (!ref.id || !tgt.id || !map || !pipe.id) {
        rhi_test_log("FAIL %s: thread submit resources\n", s_label);
        failures++;
        return;
    }
    Vtx v[12];
    quad(&v[0], 2.5f, 2.5f, 6.5f, 6.5f, FS, FS, 0.0f, 255, 0, 0, 255);
    quad(&v[6], 2.5f, 6.5f, 6.5f, 10.5f, FS, FS, 0.0f, 0, 255, 0, 255);
    memcpy(map, v, sizeof(v));

    /* the reference: recorded, ended and submitted here */
    RhiCommandList cl = threadCellRecord(ref, pipe, ring, FS);
    rhi_end_commands(cl);
    rhi_submit(cl);
    static uint8_t want[FS * FS * 4], got[FS * FS * 4];
    uint32_t pitchWant = 0, pitchGot = 0;
    const bool haveRef =
        rhi_readback_texture(ref, RHI_ASPECT_COLOR, want, sizeof(want), &pitchWant);

    /* the same list into tgt, its end and submit on another thread */
    ThreadSubmit job = {threadCellRecord(tgt, pipe, ring, FS), 0};
    const RhiCallGuard guard = {NULL, submitGuardBusy, submitGuardWait, NULL};
    s_guardWaits = 0;
    rhi_set_call_guard(&guard);
    __atomic_store_n(&s_submitBusy, 1, __ATOMIC_RELEASE);
    s_submitThread = ico_thread_create(submitOnThread, &job);
    if (s_submitThread == NULL) {
        rhi_set_call_guard(NULL);
        __atomic_store_n(&s_submitBusy, 0, __ATOMIC_RELEASE);
        rhi_test_log("FAIL %s: thread submit: no thread\n", s_label);
        failures++;
        rhi_end_commands(job.cl);
        rhi_submit(job.cl);
        rhi_wait_idle();
        rhi_destroy_pipeline(pipe);
        rhi_destroy_texture(ref);
        rhi_destroy_texture(tgt);
        rhi_destroy_buffer(ring);
        return;
    }
    /* the readback waits for the other thread through the guard */
    const bool haveGot = rhi_readback_texture(tgt, RHI_ASPECT_COLOR, got, sizeof(got), &pitchGot);
    rhi_set_call_guard(NULL);
    if (s_submitThread != NULL) {
        submitGuardWait(NULL); /* the guard did not wait: joined here (a failure below) */
        s_guardWaits--;
    }
    if (!haveRef || !haveGot || pitchWant != pitchGot) {
        rhi_test_log("FAIL %s: thread submit readback\n", s_label);
        failures++;
    } else if (s_guardWaits != 1 || !__atomic_load_n(&job.done, __ATOMIC_ACQUIRE)) {
        rhi_test_log("FAIL %s: thread submit: the readback did not wait for the submitting "
                     "thread (guard waits %d)\n",
                     s_label, s_guardWaits);
        failures++;
    } else if (!rowsEqual(want, got, pitchGot, FS, FS)) {
        rhi_test_log("FAIL %s: thread submit: the list submitted on another thread drew other "
                     "pixels than the same list submitted here\n",
                     s_label);
        failures++;
    } else {
        const int before = failures;
        for (int y = 0; y < FS && failures - before < 4; y++) {
            for (int x = 0; x < FS && failures - before < 4; x++) {
                const int in = x >= 2 && x <= 5;
                const uint8_t r = in && y >= 2 && y <= 5 ? 255 : 0;
                const uint8_t g = in && y >= 6 && y <= 9 ? 255 : 0;
                expectRGBA(got, pitchGot, x, y, r, g, 0, (r | g) != 0 ? 255 : 0, 210);
            }
        }
        if (failures == before) {
            rhi_test_log("%s: thread submit cell passed (recorded here, ended and submitted on "
                         "another thread, read back equal; the readback waited for it)\n",
                         s_label);
        }
    }
    rhi_destroy_pipeline(pipe);
    rhi_destroy_texture(ref);
    rhi_destroy_texture(tgt);
    rhi_destroy_buffer(ring);
}

/* The submit thread's shape (port/render/rd_submit_thread.h): the list
 * recorded on one thread (A: the render thread), ended and submitted on
 * another (B: the submit thread), read back here, equal row by row to the
 * same list recorded, ended and submitted here and to the fill rule's two
 * squares; the readback waited for B through the call guard.  Skipped where
 * the backend takes every call on one thread (OpenGL, Direct3D 11). */
typedef struct ThreadRecord {
    RhiTexture tgt;
    RhiPipeline pipe;
    RhiBuffer ring;
    int fs;
    RhiCommandList cl;
} ThreadRecord;

static void recordOnThread(void *arg)
{
    ThreadRecord *r = arg;
    r->cl = threadCellRecord(r->tgt, r->pipe, r->ring, r->fs);
}

static void threadRecordCell(const Ctx *c)
{
    enum { FS = 16 };

    if (rhi_limits()->singleThreadCommands) {
        rhi_test_log("%s: thread record cell skipped (this backend takes every call on one "
                     "thread)\n",
                     s_label);
        return;
    }
    rhi_wait_frame(); /* a slot of its own for the four lists */
    const RhiFormat CF = RHI_FMT_RGBA8_UNORM;
    RhiTexture ref = rhi_create_texture(&(RhiTextureDesc){
        FS, FS, 1, CF, RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC, "thread record reference", 0});
    RhiTexture tgt = rhi_create_texture(&(RhiTextureDesc){
        FS, FS, 1, CF, RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC, "thread record target", 0});
    RhiBuffer ring = rhi_create_buffer(
        &(RhiBufferDesc){4096, RHI_BUF_VERTEX, RHI_MEM_UPLOAD, "thread record verts"});
    uint8_t *map = ring.id ? rhi_map_buffer(ring) : NULL;
    RhiBlendState opaque = {.writeMask = 0xF};
    RhiPipeline pipe =
        makePipeline(c, c->psColor, CF, RHI_FMT_UNKNOWN, &opaque, NULL, "thread record");
    if (!ref.id || !tgt.id || !map || !pipe.id) {
        rhi_test_log("FAIL %s: thread record resources\n", s_label);
        failures++;
        return;
    }
    Vtx v[12];
    quad(&v[0], 2.5f, 2.5f, 6.5f, 6.5f, FS, FS, 0.0f, 255, 0, 0, 255);
    quad(&v[6], 2.5f, 6.5f, 6.5f, 10.5f, FS, FS, 0.0f, 0, 255, 0, 255);
    memcpy(map, v, sizeof(v));

    /* the reference: recorded, ended and submitted here */
    RhiCommandList cl = threadCellRecord(ref, pipe, ring, FS);
    rhi_end_commands(cl);
    rhi_submit(cl);
    static uint8_t want[FS * FS * 4], got[FS * FS * 4];
    uint32_t pitchWant = 0, pitchGot = 0;
    const bool haveRef =
        rhi_readback_texture(ref, RHI_ASPECT_COLOR, want, sizeof(want), &pitchWant);

    /* A records the list into tgt and ends without ending it */
    ThreadRecord rec = {tgt, pipe, ring, FS, {0}};
    IcoThread *a = ico_thread_create(recordOnThread, &rec);
    if (a != NULL) {
        ico_thread_join(a);
    }
    if (a == NULL || !rec.cl.id) {
        rhi_test_log("FAIL %s: thread record: no thread or no list recorded on it\n", s_label);
        failures++;
        if (rec.cl.id) {
            rhi_end_commands(rec.cl);
            rhi_submit(rec.cl);
        }
        rhi_wait_idle();
        rhi_destroy_pipeline(pipe);
        rhi_destroy_texture(ref);
        rhi_destroy_texture(tgt);
        rhi_destroy_buffer(ring);
        return;
    }
    /* B ends and submits it; the readback here waits for B */
    ThreadSubmit job = {rec.cl, 0};
    const RhiCallGuard guard = {NULL, submitGuardBusy, submitGuardWait, NULL};
    s_guardWaits = 0;
    rhi_set_call_guard(&guard);
    __atomic_store_n(&s_submitBusy, 1, __ATOMIC_RELEASE);
    s_submitThread = ico_thread_create(submitOnThread, &job);
    if (s_submitThread == NULL) {
        rhi_set_call_guard(NULL);
        __atomic_store_n(&s_submitBusy, 0, __ATOMIC_RELEASE);
        rhi_test_log("FAIL %s: thread record: no second thread\n", s_label);
        failures++;
        rhi_end_commands(job.cl);
        rhi_submit(job.cl);
        rhi_wait_idle();
        rhi_destroy_pipeline(pipe);
        rhi_destroy_texture(ref);
        rhi_destroy_texture(tgt);
        rhi_destroy_buffer(ring);
        return;
    }
    const bool haveGot = rhi_readback_texture(tgt, RHI_ASPECT_COLOR, got, sizeof(got), &pitchGot);
    rhi_set_call_guard(NULL);
    if (s_submitThread != NULL) {
        submitGuardWait(NULL); /* the guard did not wait: joined here (a failure below) */
        s_guardWaits--;
    }
    if (!haveRef || !haveGot || pitchWant != pitchGot) {
        rhi_test_log("FAIL %s: thread record readback\n", s_label);
        failures++;
    } else if (s_guardWaits != 1 || !__atomic_load_n(&job.done, __ATOMIC_ACQUIRE)) {
        rhi_test_log("FAIL %s: thread record: the readback did not wait for the submitting "
                     "thread (guard waits %d)\n",
                     s_label, s_guardWaits);
        failures++;
    } else if (!rowsEqual(want, got, pitchGot, FS, FS)) {
        rhi_test_log("FAIL %s: thread record: the list recorded on one thread and submitted on "
                     "another drew other pixels than the same list made here\n",
                     s_label);
        failures++;
    } else {
        const int before = failures;
        for (int y = 0; y < FS && failures - before < 4; y++) {
            for (int x = 0; x < FS && failures - before < 4; x++) {
                const int in = x >= 2 && x <= 5;
                const uint8_t r = in && y >= 2 && y <= 5 ? 255 : 0;
                const uint8_t g = in && y >= 6 && y <= 9 ? 255 : 0;
                expectRGBA(got, pitchGot, x, y, r, g, 0, (r | g) != 0 ? 255 : 0, 210);
            }
        }
        if (failures == before) {
            rhi_test_log("%s: thread record cell passed (recorded on thread A, ended and "
                         "submitted on thread B, read back equal here; the readback waited for "
                         "B)\n",
                         s_label);
        }
    }
    rhi_destroy_pipeline(pipe);
    rhi_destroy_texture(ref);
    rhi_destroy_texture(tgt);
    rhi_destroy_buffer(ring);
}

/* The frame slots apart (RhiLimits.slotOverlap; port/rhi/vk/vk_cmd.c
 * "Frame slots", port/render/rd_submit_thread.h "the slots"): list A of
 * one slot is ended and submitted on thread B while this thread recycles
 * the other slot (rhi_wait_frame), begins list B there and records it, at
 * the same time (B waits until this thread has begun list B, then ends and
 * submits A).  The slot guard (rhi.h rhi_set_slot_guard) says the slot
 * calls of this thread are free while B's job is of the other slot, so
 * neither rhi_wait_frame, rhi_begin_commands nor list B's end (a slot
 * call: it touches only list B, of this slot's pool; the renderer ends a
 * picture's scene list before the present's own begins) waits for B; list
 * B's submit, not a slot call (the queue is one thread's at a time), waits
 * for it through the call guard (one wait).  Both
 * targets read back row by row equal to the same two lists made one after
 * the other on this thread, and to the squares each drew (A the fill rule
 * cell's red and green squares, B a blue square of its own).  Skipped where
 * the slots are not apart (Direct3D 12, OpenGL, Direct3D 11, Vulkan's fence
 * sync, ICO_VK_SLOT_OVERLAP=0). */
typedef struct ThreadSlots {
    RhiCommandList cl;
    int go, done;
} ThreadSlots;

static int s_slotsJob; /* the frame slot of thread B's job */

static void slotsOnThread(void *arg)
{
    ThreadSlots *s = arg;
    t_submitter = 1;
    /* until this thread's next list has begun (a bound: a failure below) */
    const double t0 = ico_thread_now_ms();
    while (!__atomic_load_n(&s->go, __ATOMIC_ACQUIRE) && ico_thread_now_ms() - t0 < 5000.0) {}
    rhi_end_commands(s->cl);
    rhi_submit(s->cl);
    __atomic_store_n(&s->done, 1, __ATOMIC_RELEASE);
}

static bool slotsFree(void *u, uint32_t slot)
{
    (void)u;
    return !t_submitter && (int)slot != s_slotsJob;
}

static bool slotsPending(void *u, uint32_t slot)
{
    (void)u;
    return __atomic_load_n(&s_submitBusy, __ATOMIC_ACQUIRE) != 0 && (int)slot == s_slotsJob;
}

static bool slotsWorker(void *u)
{
    (void)u;
    return t_submitter != 0;
}

/* list B: a blue square (2..5, 10..13) from the ring's second quad, the
 * list left open; begun by the caller */
static void slotsRecordB(RhiCommandList cl, RhiTexture tgt, RhiPipeline pipe, RhiBuffer ring,
                         int fs)
{
    RhiTextureBarrier pre = {tgt, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET};
    rhi_cmd_barrier(cl, &pre, 1);
    RhiRenderPassDesc rp;
    memset(&rp, 0, sizeof(rp));
    rp.color[0].texture = tgt;
    rp.color[0].load = RHI_LOAD_CLEAR;
    rp.colorCount = 1;
    rp.width = (uint32_t)fs;
    rp.height = (uint32_t)fs;
    rhi_cmd_begin_render_pass(cl, &rp);
    rhi_cmd_set_pipeline(cl, pipe);
    rhi_cmd_set_vertex_buffer(cl, 0, ring, 12u * sizeof(Vtx));
    rhi_cmd_draw(cl, 6, 0, 1);
    rhi_cmd_end_render_pass(cl);
    RhiTextureBarrier post = {tgt, RHI_STATE_RENDER_TARGET, RHI_STATE_COPY_SRC};
    rhi_cmd_barrier(cl, &post, 1);
}

static void threadSlotsCell(const Ctx *c)
{
    enum { FS = 16 };

    if (rhi_limits()->singleThreadCommands || !rhi_limits()->slotOverlap) {
        rhi_test_log("%s: thread slots cell skipped (the frame slots are not apart on this "
                     "device: one call at a time)\n",
                     s_label);
        return;
    }
    const RhiFormat CF = RHI_FMT_RGBA8_UNORM;
    const uint32_t use = RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC;
    RhiTexture refA = rhi_create_texture(&(RhiTextureDesc){FS, FS, 1, CF, use, "slots ref A", 0});
    RhiTexture refB = rhi_create_texture(&(RhiTextureDesc){FS, FS, 1, CF, use, "slots ref B", 0});
    RhiTexture tgtA = rhi_create_texture(&(RhiTextureDesc){FS, FS, 1, CF, use, "slots A", 0});
    RhiTexture tgtB = rhi_create_texture(&(RhiTextureDesc){FS, FS, 1, CF, use, "slots B", 0});
    RhiBuffer ring = rhi_create_buffer(
        &(RhiBufferDesc){4096, RHI_BUF_VERTEX, RHI_MEM_UPLOAD, "thread slots verts"});
    uint8_t *map = ring.id ? rhi_map_buffer(ring) : NULL;
    RhiBlendState opaque = {.writeMask = 0xF};
    RhiPipeline pipe =
        makePipeline(c, c->psColor, CF, RHI_FMT_UNKNOWN, &opaque, NULL, "thread slots");
    if (!refA.id || !refB.id || !tgtA.id || !tgtB.id || !map || !pipe.id) {
        rhi_test_log("FAIL %s: thread slots resources\n", s_label);
        failures++;
        return;
    }
    Vtx v[18];
    quad(&v[0], 2.5f, 2.5f, 6.5f, 6.5f, FS, FS, 0.0f, 255, 0, 0, 255);
    quad(&v[6], 2.5f, 6.5f, 6.5f, 10.5f, FS, FS, 0.0f, 0, 255, 0, 255);
    quad(&v[12], 2.5f, 10.5f, 6.5f, 14.5f, FS, FS, 0.0f, 0, 0, 255, 255);
    memcpy(map, v, sizeof(v));

    /* the serial run: A then B, each in a slot of its own, on this thread */
    static uint8_t wantA[FS * FS * 4], wantB[FS * FS * 4], gotA[FS * FS * 4], gotB[FS * FS * 4];
    uint32_t pA = 0, pB = 0, qA = 0, qB = 0;
    rhi_wait_frame();
    RhiCommandList cl = threadCellRecord(refA, pipe, ring, FS);
    rhi_end_commands(cl);
    rhi_submit(cl);
    rhi_wait_frame();
    cl = rhi_begin_commands();
    slotsRecordB(cl, refB, pipe, ring, FS);
    rhi_end_commands(cl);
    rhi_submit(cl);
    const bool haveRef = rhi_readback_texture(refA, RHI_ASPECT_COLOR, wantA, sizeof(wantA), &pA) &&
                         rhi_readback_texture(refB, RHI_ASPECT_COLOR, wantB, sizeof(wantB), &pB);

    /* the slots apart: A recorded here in this slot, its end and submit on
       thread B while this thread recycles the other slot and records B */
    rhi_wait_frame();
    s_slotsJob = (int)rhi_frame_slot();
    ThreadSlots job = {threadCellRecord(tgtA, pipe, ring, FS), 0, 0};
    const RhiCallGuard guard = {NULL, submitGuardBusy, submitGuardWait, NULL};
    const RhiSlotGuard slots = {NULL, slotsFree, slotsPending, slotsWorker};
    s_guardWaits = 0;
    rhi_set_call_guard(&guard);
    rhi_set_slot_guard(&slots);
    __atomic_store_n(&s_submitBusy, 1, __ATOMIC_RELEASE);
    s_submitThread = ico_thread_create(slotsOnThread, &job);
    if (s_submitThread == NULL) {
        rhi_set_slot_guard(NULL);
        rhi_set_call_guard(NULL);
        __atomic_store_n(&s_submitBusy, 0, __ATOMIC_RELEASE);
        rhi_test_log("FAIL %s: thread slots: no second thread\n", s_label);
        failures++;
        rhi_end_commands(job.cl);
        rhi_submit(job.cl);
        rhi_wait_idle();
        rhi_destroy_pipeline(pipe);
        rhi_destroy_texture(refA);
        rhi_destroy_texture(refB);
        rhi_destroy_texture(tgtA);
        rhi_destroy_texture(tgtB);
        rhi_destroy_buffer(ring);
        return;
    }
    rhi_wait_frame(); /* the other slot: a slot call the slot guard lets through */
    const bool otherSlot = (int)rhi_frame_slot() != s_slotsJob;
    RhiCommandList clB = rhi_begin_commands();
    __atomic_store_n(&job.go, 1, __ATOMIC_RELEASE);
    if (clB.id) {
        slotsRecordB(clB, tgtB, pipe, ring, FS);
    }
    const int waitsRecording = s_guardWaits;
    /* a slot call too (rhi.h rhi_set_slot_guard): the end touches only its
       own list, of this slot's pool, beside thread B's end and submit of
       the other slot's (the renderer ends a picture's scene list so before
       it begins the present's own, port/render/rd_submit.c) */
    if (clB.id) {
        rhi_end_commands(clB);
    }
    const int waitsEnd = s_guardWaits;
    /* not a slot call: the submit waits for thread B (the guard's wait
       joins it; the queue is one thread's at a time) */
    if (clB.id) {
        rhi_submit(clB);
    }
    const int waitsSubmit = s_guardWaits;
    rhi_set_slot_guard(NULL);
    rhi_set_call_guard(NULL);
    if (s_submitThread != NULL) {
        submitGuardWait(NULL); /* the guard did not wait: joined here (a failure below) */
        s_guardWaits--;
    }
    const bool haveGot = rhi_readback_texture(tgtA, RHI_ASPECT_COLOR, gotA, sizeof(gotA), &qA) &&
                         rhi_readback_texture(tgtB, RHI_ASPECT_COLOR, gotB, sizeof(gotB), &qB);
    if (!haveRef || !haveGot || !clB.id || pA != qA || pB != qB) {
        rhi_test_log("FAIL %s: thread slots readback\n", s_label);
        failures++;
    } else if (!otherSlot || waitsRecording != 0 || waitsEnd != 0 || waitsSubmit != 1 ||
               !__atomic_load_n(&job.done, __ATOMIC_ACQUIRE)) {
        rhi_test_log("FAIL %s: thread slots: the recycle, the next list's recording and its end "
                     "waited for the other thread, or its submit did not (waits %d while "
                     "recording, %d at the end, %d at the submit, other slot %d)\n",
                     s_label, waitsRecording, waitsEnd, waitsSubmit, otherSlot ? 1 : 0);
        failures++;
    } else if (!rowsEqual(wantA, gotA, qA, FS, FS) || !rowsEqual(wantB, gotB, qB, FS, FS)) {
        rhi_test_log("FAIL %s: thread slots: a list ended and submitted on another thread while "
                     "the next slot's list was recorded here drew other pixels than the two "
                     "made one after the other (A %s, B %s)\n",
                     s_label, rowsEqual(wantA, gotA, qA, FS, FS) ? "equal" : "differs",
                     rowsEqual(wantB, gotB, qB, FS, FS) ? "equal" : "differs");
        failures++;
    } else {
        const int before = failures;
        for (int y = 0; y < FS && failures - before < 4; y++) {
            for (int x = 0; x < FS && failures - before < 4; x++) {
                const int in = x >= 2 && x <= 5;
                const uint8_t r = in && y >= 2 && y <= 5 ? 255 : 0;
                const uint8_t g = in && y >= 6 && y <= 9 ? 255 : 0;
                const uint8_t b = in && y >= 10 && y <= 13 ? 255 : 0;
                expectRGBA(gotA, qA, x, y, r, g, 0, (r | g) != 0 ? 255 : 0, 210);
                expectRGBA(gotB, qB, x, y, 0, 0, b, b, 211);
            }
        }
        if (failures == before) {
            rhi_test_log("%s: thread slots cell passed (slot %d's list ended and submitted on "
                         "thread B while this thread recycled the other slot and recorded its "
                         "list and ended it without waiting; both read back equal to the serial "
                         "run; the next list's submit waited once)\n",
                         s_label, s_slotsJob);
        }
    }
    rhi_destroy_pipeline(pipe);
    rhi_destroy_texture(refA);
    rhi_destroy_texture(refB);
    rhi_destroy_texture(tgtA);
    rhi_destroy_texture(tgtB);
    rhi_destroy_buffer(ring);
}

/* Multisampling, for each of 2, 4 and 8 samples the device takes
 * (RhiLimits.msaaCounts; the others are skipped): a 16 x 16 multisampled
 * RGBA8 target with a multisampled D32F_S8 depth, cleared, a full quad at
 * depth 0.25 in red, then a triangle over the top-left half (the diagonal
 * x + y = 16 through pixel corners) at 0.75 in green, GEQUAL with writes.
 * The colour is resolved (rhi_cmd_resolve_color) and read back: every pixel
 * the triangle covers whole is green, every pixel it misses red, and the
 * pixels on the diagonal lie between (at least one of them strictly: the
 * samples saw both).  The depth is resolved by ps_depth_resolve (the
 * largest sample, SV_Depth) into a single-sampled depth target and read
 * back (with RhiLimits.depthReadback): 0.75 where any sample is green, else
 * 0.25.  A multisampled texture is never read back. */
static void msaaCell(const Ctx *c)
{
    enum { MS = 16 };

    const RhiLimits *lim = rhi_limits();
    const RhiFormat CF = RHI_FMT_RGBA8_UNORM, DF = RHI_FMT_D32F_S8;
    const uint8_t red[4] = {255, 0, 0, 255}, green[4] = {0, 255, 0, 255};
    if (!c->psDepthResolve.id) {
        rhi_test_log("SKIP %s: the multisample cell (no ps_depth_resolve on this backend: ESSL "
                     "has no textureSamples)\n",
                     s_label);
        return;
    }
    for (uint32_t n = 2u; n <= 8u; n *= 2u) {
        if ((lim->msaaCounts & n) == 0u) {
            rhi_test_log("SKIP %s: %u samples (msaaCounts 0x%x)\n", s_label, n, lim->msaaCounts);
            continue;
        }
        rhi_wait_frame();
        RhiTextureDesc mcd = {MS,          MS, 1, CF, RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED,
                              "ms colour", n};
        RhiTextureDesc mdd = {MS,         MS, 1, DF, RHI_TEX_DEPTH_STENCIL | RHI_TEX_SAMPLED,
                              "ms depth", n};
        RhiTextureDesc rcd = {MS,
                              MS,
                              1,
                              CF,
                              RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_DST |
                                  RHI_TEX_COPY_SRC,
                              "resolved colour",
                              0};
        RhiTextureDesc rdd = {
            MS, MS, 1, DF, RHI_TEX_DEPTH_STENCIL | RHI_TEX_COPY_SRC, "resolved depth", 0};
        RhiTexture msC = rhi_create_texture(&mcd), msD = rhi_create_texture(&mdd);
        RhiTexture rc = rhi_create_texture(&rcd), rdep = rhi_create_texture(&rdd);
        RhiBuffer ring =
            rhi_create_buffer(&(RhiBufferDesc){4096, RHI_BUF_VERTEX, RHI_MEM_UPLOAD, "ms verts"});
        uint8_t *map = ring.id ? rhi_map_buffer(ring) : NULL;
        RhiBlendState opaque = {.writeMask = 0xF};
        RhiDepthStencilState geq;
        memset(&geq, 0, sizeof(geq));
        geq.depthTest = true;
        geq.depthWrite = true;
        geq.depthCompare = RHI_CMP_GEQUAL;
        RhiDepthStencilState always = geq;
        always.depthCompare = RHI_CMP_ALWAYS;
        RhiPipeline pDraw = makePipelineN(c, c->psColor, CF, DF, &opaque, &geq, "ms draw", n);
        RhiPipeline pRes = makePipelineN(c, c->psDepthResolve, RHI_FMT_UNKNOWN, DF, &opaque,
                                         &always, "ms depth resolve", 0u);
        if (!msC.id || !msD.id || !rc.id || !rdep.id || !map || !pDraw.id || !pRes.id) {
            rhi_test_log("FAIL %s: %u-sample resources\n", s_label, n);
            failures++;
            return;
        }
        Vtx v[15];
        quad(&v[0], 0, 0, MS, MS, MS, MS, 0.25f, 255, 0, 0, 255);
        /* the triangle (0,0) (16,0) (0,16) in pixels */
        v[6] = (Vtx){-1.0f, 1.0f, 0.75f, {0, 255, 0, 255}, 0, 0};
        v[7] = (Vtx){1.0f, 1.0f, 0.75f, {0, 255, 0, 255}, 0, 0};
        v[8] = (Vtx){-1.0f, -1.0f, 0.75f, {0, 255, 0, 255}, 0, 0};
        quad(&v[9], 0, 0, MS, MS, MS, MS, 0.0f, 255, 255, 255, 255); /* the depth resolve */
        memcpy(map, v, sizeof(v));

        RhiCommandList cl = rhi_begin_commands();
        RhiTextureBarrier b0[2] = {{msC, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET},
                                   {msD, RHI_STATE_UNDEFINED, RHI_STATE_DEPTH_WRITE}};
        rhi_cmd_barrier(cl, b0, 2);
        RhiRenderPassDesc rp;
        memset(&rp, 0, sizeof(rp));
        rp.color[0].texture = msC;
        rp.color[0].load = RHI_LOAD_CLEAR;
        rp.color[0].clear[2] = 1.0f;
        rp.color[0].clear[3] = 1.0f;
        rp.colorCount = 1;
        rp.depth.texture = msD;
        rp.depth.depthLoad = RHI_LOAD_CLEAR;
        rp.depth.stencilLoad = RHI_LOAD_CLEAR;
        rp.depth.clearDepth = 0.0f;
        rp.width = MS;
        rp.height = MS;
        rhi_cmd_begin_render_pass(cl, &rp);
        rhi_cmd_set_pipeline(cl, pDraw);
        rhi_cmd_set_vertex_buffer(cl, 0, ring, 0);
        rhi_cmd_draw(cl, 9, 0, 1);
        rhi_cmd_end_render_pass(cl);
        /* the colour resolve */
        RhiTextureBarrier b1[3] = {{msC, RHI_STATE_RENDER_TARGET, RHI_STATE_COPY_SRC},
                                   {rc, RHI_STATE_UNDEFINED, RHI_STATE_COPY_DST},
                                   {msD, RHI_STATE_DEPTH_WRITE, RHI_STATE_SHADER_READ}};
        rhi_cmd_barrier(cl, b1, 3);
        rhi_cmd_resolve_color(cl, msC, rc);
        /* the depth resolve */
        RhiTextureBarrier b2[2] = {{rc, RHI_STATE_COPY_DST, RHI_STATE_COPY_SRC},
                                   {rdep, RHI_STATE_UNDEFINED, RHI_STATE_DEPTH_WRITE}};
        rhi_cmd_barrier(cl, b2, 2);
        RhiRenderPassDesc dp;
        memset(&dp, 0, sizeof(dp));
        dp.depth.texture = rdep;
        dp.depth.depthLoad = RHI_LOAD_CLEAR;
        dp.depth.stencilLoad = RHI_LOAD_CLEAR;
        dp.depth.clearDepth = 0.0f;
        dp.width = MS;
        dp.height = MS;
        rhi_cmd_begin_render_pass(cl, &dp);
        rhi_cmd_set_pipeline(cl, pRes);
        RhiBinding tb;
        memset(&tb, 0, sizeof(tb));
        tb.slot = 1;
        tb.type = RHI_BIND_SAMPLED_TEXTURE;
        tb.texture = msD;
        tb.aspect = RHI_ASPECT_DEPTH;
        RhiBindGroupDesc tbd = {c->l2, &tb, 1};
        rhi_cmd_set_bind_group(cl, 2, rhi_create_bind_group(&tbd));
        rhi_cmd_set_vertex_buffer(cl, 0, ring, 0);
        rhi_cmd_draw(cl, 6, 9, 1);
        rhi_cmd_end_render_pass(cl);
        RhiTextureBarrier b3 = {rdep, RHI_STATE_DEPTH_WRITE, RHI_STATE_COPY_SRC};
        rhi_cmd_barrier(cl, &b3, 1);
        rhi_end_commands(cl);
        rhi_submit(cl);

        static uint8_t img[MS * MS * 4];
        static float dep[MS * MS];
        uint32_t pitch = 0;
        int mixed = 0, bad = 0;
        if (!rhi_readback_texture(rc, RHI_ASPECT_COLOR, img, sizeof(img), &pitch)) {
            rhi_test_log("FAIL %s: %u samples: resolved colour readback\n", s_label, n);
            failures++;
        } else {
            for (int y = 0; y < MS; y++) {
                for (int x = 0; x < MS; x++) {
                    const uint8_t *p = img + (size_t)y * pitch + (size_t)x * 4;
                    if (x + y <= MS - 2) {
                        bad += memcmp(p, green, 4) != 0;
                    } else if (x + y >= MS) {
                        bad += memcmp(p, red, 4) != 0;
                    } else {
                        mixed += memcmp(p, green, 4) != 0 && memcmp(p, red, 4) != 0;
                        /* between: R falls as G rises, B 0, A 255 */
                        bad += p[2] != 0 || p[3] != 255 || p[0] + p[1] < 254 || p[0] + p[1] > 256;
                    }
                }
            }
            rhi_test_log("%s: %u samples: %d of %d edge pixels mixed, %d wrong\n", s_label, n,
                         mixed, MS - 1, bad);
            if (bad || mixed == 0) {
                rhi_test_log("FAIL %s: %u samples: the resolved colour\n", s_label, n);
                failures++;
            }
        }
        if (lim->depthReadback) {
            if (rhi_readback_texture(rdep, RHI_ASPECT_DEPTH, dep, sizeof(dep), &pitch)) {
                int dbad = 0;
                for (int y = 0; y < MS; y++) {
                    for (int x = 0; x < MS; x++) {
                        const float want = x + y <= MS - 1 ? 0.75f : 0.25f;
                        dbad += dep[(size_t)y * (pitch / 4u) + (size_t)x] != want;
                    }
                }
                if (dbad) {
                    rhi_test_log("FAIL %s: %u samples: the depth resolve (%d wrong)\n", s_label, n,
                                 dbad);
                    failures++;
                }
            } else {
                rhi_test_log("FAIL %s: %u samples: resolved depth readback\n", s_label, n);
                failures++;
            }
        }
        if (rhi_readback_texture(msC, RHI_ASPECT_COLOR, img, sizeof(img), &pitch)) {
            rhi_test_log("FAIL %s: a multisampled texture was read back\n", s_label);
            failures++;
        }
        rhi_destroy_pipeline(pDraw);
        rhi_destroy_pipeline(pRes);
        rhi_destroy_texture(msC);
        rhi_destroy_texture(msD);
        rhi_destroy_texture(rc);
        rhi_destroy_texture(rdep);
        rhi_destroy_buffer(ring);
    }
}

/* The destination read (rhi.h RhiDstRead), each kind the device reports
 * (RhiLimits.fragmentInterlock or .rov: STORAGE; .rasterOrderAttachment:
 * ATTACHMENT), else skipped and logged: a 16 x 16 RGBA8 target cleared to
 * (10, 200, 30, 0x55), then ps_rov / ps_subpass compute the GS LERP
 * ((Cs - Cd) * As >> 7) + Cd of the vertex colour over the target's own
 * pixel: one draw of two full quads in (200, 100, 50, 0x40), so every pixel
 * takes the second over the first inside one draw (the rasterization
 * order), then a draw of the left half in (0, 255, 255, 0x90) (As past
 * 0x80 overshoots, clamped).  Every texel is the integer formula's,
 * exactly; the fixed-function blender's rounding would put channels one
 * level up. */
static int gsLerpRef(int s, int d, int a)
{
    const int v = (((s - d) * a) >> 7) + d;
    return v < 0 ? 0 : (v > 255 ? 255 : v);
}

static void dstReadCell(const Ctx *c, RhiDstRead kind)
{
    enum { DS = 16 };

    const RhiLimits *lim = rhi_limits();
    const bool storage = kind == RHI_DST_READ_STORAGE;
    const char *name = storage ? "storage (interlock / ROV)" : "attachment read";
    if (storage ? !(lim->fragmentInterlock || lim->rov) : !lim->rasterOrderAttachment) {
        rhi_test_log("SKIP %s: destination read, %s: not reported (fragmentInterlock %d, rov %d, "
                     "rasterOrderAttachment %d)\n",
                     s_label, name, lim->fragmentInterlock, lim->rov, lim->rasterOrderAttachment);
        return;
    }
    rhi_wait_frame();
    const RhiFormat CF = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage =
        RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
        (storage ? (uint32_t)RHI_TEX_STORAGE : (uint32_t)RHI_TEX_INPUT_ATTACHMENT);
    RhiTexture tgt = rhi_create_texture(&(RhiTextureDesc){DS, DS, 1, CF, usage, "dst read", 0});
    const RhiBindSlot s3 = {0, storage ? RHI_BIND_STORAGE_TEXTURE : RHI_BIND_INPUT_ATTACHMENT,
                            1u << RHI_STAGE_FRAGMENT};
    const RhiBindGroupLayout l3 =
        rhi_create_bind_group_layout(&(RhiBindGroupLayoutDesc){&s3, 1, "dst read group"});
    RhiBuffer ring =
        rhi_create_buffer(&(RhiBufferDesc){4096, RHI_BUF_VERTEX, RHI_MEM_UPLOAD, "dst verts"});
    uint8_t *map = ring.id ? rhi_map_buffer(ring) : NULL;

    static const RhiVertexBinding vb = {0, sizeof(Vtx), false};
    static const RhiVertexAttr va[3] = {
        {0, 0, RHI_VTX_F32x3, offsetof(Vtx, x)},
        {1, 0, RHI_VTX_U8x4_UNORM, offsetof(Vtx, rgba)},
        {2, 0, RHI_VTX_F32x2, offsetof(Vtx, u)},
    };
    RhiBindGroupLayout layouts[4] = {c->l0, c->l1, c->l2, l3};
    RhiPipelineDesc d;
    memset(&d, 0, sizeof(d));
    d.vertex = c->vs;
    d.fragment = storage ? c->psRov : c->psSubpass;
    d.layouts = layouts;
    d.layoutCount = 4;
    d.vertexBindings = &vb;
    d.vertexBindingCount = 1;
    d.vertexAttrs = va;
    d.vertexAttrCount = 3;
    d.topology = RHI_TOPO_TRIANGLE_LIST;
    d.cullNone = true;
    d.blend[0].writeMask = 0xF; /* blending off: the shader blends */
    d.colorFormats[0] = CF;
    d.colorCount = storage ? 0u : 1u; /* the storage form writes the target itself */
    d.depthFormat = RHI_FMT_UNKNOWN;
    d.debugName = storage ? "dst read storage" : "dst read attachment";
    d.dstRead = kind;
    RhiPipeline pipe = rhi_create_pipeline(&d);
    if (!tgt.id || !l3.id || !map || !pipe.id) {
        rhi_test_log("FAIL %s: destination read, %s: resources (target %u, layout %u, pipeline "
                     "%u)\n",
                     s_label, name, tgt.id, l3.id, pipe.id);
        failures++;
        return;
    }
    Vtx v[18];
    quad(&v[0], 0, 0, DS, DS, DS, DS, 0.0f, 200, 100, 50, 0x40);
    quad(&v[6], 0, 0, DS, DS, DS, DS, 0.0f, 200, 100, 50, 0x40);
    quad(&v[12], 0, 0, DS / 2, DS, DS, DS, 0.0f, 0, 255, 255, 0x90);
    memcpy(map, v, sizeof(v));

    static const float clearCol[4] = {10.0f / 255.0f, 200.0f / 255.0f, 30.0f / 255.0f,
                                      85.0f / 255.0f};
    RhiCommandList cl = rhi_begin_commands();
    RhiRenderPassDesc rp;
    memset(&rp, 0, sizeof(rp));
    rp.color[0].texture = tgt;
    rp.color[0].load = RHI_LOAD_CLEAR;
    memcpy(rp.color[0].clear, clearCol, sizeof(clearCol));
    rp.colorCount = 1;
    rp.width = DS;
    rp.height = DS;
    /* the clear as a pass of its own (as rd records a clear before a pass
     * that reads the target), then the target as the ROV, or as an
     * attachment the next pass loads and reads */
    RhiTextureBarrier b0 = {tgt, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET};
    rhi_cmd_barrier(cl, &b0, 1);
    rhi_cmd_begin_render_pass(cl, &rp);
    rhi_cmd_end_render_pass(cl);
    RhiTextureBarrier b1 = {tgt, RHI_STATE_RENDER_TARGET,
                            storage ? RHI_STATE_STORAGE : RHI_STATE_RENDER_TARGET_READ};
    rhi_cmd_barrier(cl, &b1, 1);
    if (storage) {
        RhiRenderPassDesc sp;
        memset(&sp, 0, sizeof(sp));
        sp.width = DS;
        sp.height = DS;
        rhi_cmd_begin_render_pass(cl, &sp);
    } else {
        rp.color[0].load = RHI_LOAD_LOAD;
        rp.color[0].readable = true;
        rhi_cmd_begin_render_pass(cl, &rp);
    }
    RhiBinding tb;
    memset(&tb, 0, sizeof(tb));
    tb.slot = 0;
    tb.type = s3.type;
    tb.texture = tgt;
    RhiBindGroupDesc tbd = {l3, &tb, 1};
    rhi_cmd_set_pipeline(cl, pipe);
    rhi_cmd_set_bind_group(cl, 3, rhi_create_bind_group(&tbd));
    rhi_cmd_set_vertex_buffer(cl, 0, ring, 0);
    rhi_cmd_draw(cl, 12, 0, 1); /* the two quads: one over the other in one draw */
    rhi_cmd_draw(cl, 6, 12, 1); /* the left half: the next draw */
    rhi_cmd_end_render_pass(cl);
    RhiTextureBarrier b2 = {tgt, storage ? RHI_STATE_STORAGE : RHI_STATE_RENDER_TARGET_READ,
                            RHI_STATE_COPY_SRC};
    rhi_cmd_barrier(cl, &b2, 1);
    rhi_end_commands(cl);
    rhi_submit(cl);

    static uint8_t img[DS * DS * 4];
    uint32_t pitch = 0;
    if (!rhi_readback_texture(tgt, RHI_ASPECT_COLOR, img, sizeof(img), &pitch)) {
        rhi_test_log("FAIL %s: destination read, %s: readback\n", s_label, name);
        failures++;
    } else {
        static const int bg[4] = {10, 200, 30, 0x55}, s1[4] = {200, 100, 50, 0x40},
                         s2[4] = {0, 255, 255, 0x90};
        uint8_t wantR[4], wantL[4];
        for (int k = 0; k < 3; k++) {
            const int once = gsLerpRef(s1[k], bg[k], s1[3]);
            const int twice = gsLerpRef(s1[k], once, s1[3]);
            wantR[k] = (uint8_t)twice;
            wantL[k] = (uint8_t)gsLerpRef(s2[k], twice, s2[3]);
        }
        wantR[3] = (uint8_t)s1[3];
        wantL[3] = (uint8_t)s2[3];
        const int before = failures;
        for (int y = 0; y < DS && failures == before; y++) {
            for (int x = 0; x < DS && failures == before; x++) {
                const uint8_t *w = x < DS / 2 ? wantL : wantR;
                expectRGBA(img, pitch, x, y, w[0], w[1], w[2], w[3], 200 + (int)kind);
            }
        }
        if (failures == before) {
            rhi_test_log("%s: destination read, %s: every texel the GS's (%u %u %u %u / %u %u %u "
                         "%u)\n",
                         s_label, name, wantL[0], wantL[1], wantL[2], wantL[3], wantR[0], wantR[1],
                         wantR[2], wantR[3]);
        }
    }
    rhi_destroy_pipeline(pipe);
    rhi_destroy_bind_group_layout(l3);
    rhi_destroy_texture(tgt);
    rhi_destroy_buffer(ring);
}

/* The blend equation on a draw with blending off (vk_cmd.c
 * vkr_flush_dynamic, issues 146 and 154): on one dynamic-blend pipeline
 * with the dual-source shader, a SRC1 lerp quad on the left half of a
 * 16 x 8 target, then the opaque blend state and a quad on the right half.
 * The second draw records exactly 2 dynamic commands (the enable and the
 * equation: the zeroed one replaces the SRC1 one; the mask is unchanged),
 * blendEqOffSets and dualLeftovers each +1, and the quad's colour is exact
 * at an even and an odd column (RADV on Mesa 25 on RDNA3 left the odd one
 * wrong while the SRC1 equation stayed).  Skipped without dual-source
 * blending or dynamic blend. */
static void dualLeftoverCell(const Ctx *c)
{
    enum { TW = 16, TH = 8 };

    const RhiLimits *lim = rhi_limits();
    if (!lim->dualSourceBlend || !lim->dynamicBlend || !c->psDual.id) {
        rhi_test_log("SKIP %s: dynamic state: the dual-source equation on a draw without "
                     "blending (dual-source %d, dynamic blend %d)\n",
                     s_label, (int)lim->dualSourceBlend, (int)lim->dynamicBlend);
        return;
    }
    rhi_wait_frame();
    const RhiFormat CF = RHI_FMT_RGBA8_UNORM;
    const RhiBlendState opaque = {.writeMask = 0xF};
    const RhiBlendState lerp1 = {true,
                                 RHI_BF_SRC1_ALPHA,
                                 RHI_BF_ONE_MINUS_SRC1_ALPHA,
                                 RHI_BO_ADD,
                                 RHI_BF_ONE,
                                 RHI_BF_ZERO,
                                 RHI_BO_ADD,
                                 0xF};
    RhiPipelineDesc d;
    pipelineDesc(c, c->psDual, CF, RHI_FMT_UNKNOWN, &opaque, NULL, "dyn dual leftover", 0u, &d);
    d.dynamic = RHI_DYN_BLEND;
    RhiPipeline pipe = rhi_create_pipeline(&d);
    RhiTexture tgt = rhi_create_texture(&(RhiTextureDesc){
        TW, TH, 1, CF, RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC, "dyn dual colour", 0});
    /* the uniform block at 0, the vertices after it (at 256 or the
     * uniform alignment) */
    const uint64_t ua = lim->uniformAlign > 256u ? lim->uniformAlign : 256u;
    const uint64_t vtxOff = ua;
    RhiBuffer buf = rhi_create_buffer(&(RhiBufferDesc){vtxOff + 12u * sizeof(Vtx),
                                                       RHI_BUF_VERTEX | RHI_BUF_UNIFORM,
                                                       RHI_MEM_UPLOAD, "dyn dual ring"});
    uint8_t *map = buf.id ? rhi_map_buffer(buf) : NULL;
    RhiBinding b0 = {0};
    b0.slot = 0;
    b0.type = RHI_BIND_UNIFORM_BUFFER_DYNAMIC;
    b0.buffer = buf;
    b0.offset = 0;
    b0.size = sizeof(TestCB);
    RhiBindGroupDesc bd0 = {c->l0, &b0, 1};
    const RhiBindGroup g0 = map ? rhi_create_bind_group(&bd0) : (RhiBindGroup){0};
    if (!pipe.id || !tgt.id || !map || !g0.id) {
        rhi_test_log("FAIL %s: dynamic state: the dual-source leftover's resources\n", s_label);
        failures++;
        return;
    }
    const TestCB cb = {{0.0f, 0.0f, 0.0f, 0.5f}, {0, 0, 0, 0}};
    memcpy(map, &cb, sizeof(cb));
    Vtx v[12];
    quad(&v[0], 0, 0, TW / 2, TH, TW, TH, 0.0f, 255, 255, 0, 255);   /* the SRC1 lerp */
    quad(&v[6], TW / 2, 0, TW, TH, TW, TH, 0.0f, 60, 140, 220, 255); /* the opaque quad */
    memcpy(map + vtxOff, v, sizeof(v));

    RhiCommandList cl = rhi_begin_commands();
    RhiTextureBarrier b = {tgt, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET};
    rhi_cmd_barrier(cl, &b, 1);
    RhiRenderPassDesc rp;
    memset(&rp, 0, sizeof(rp));
    rp.color[0].texture = tgt;
    rp.color[0].load = RHI_LOAD_CLEAR;
    rp.color[0].clear[0] = rp.color[0].clear[1] = rp.color[0].clear[2] = 10.0f / 255.0f;
    rp.color[0].clear[3] = 1.0f;
    rp.colorCount = 1;
    rp.width = TW;
    rp.height = TH;
    rhi_cmd_begin_render_pass(cl, &rp);
    rhi_cmd_set_vertex_buffer(cl, 0, buf, vtxOff);
    rhi_cmd_set_pipeline(cl, pipe);
    const uint32_t zero = 0;
    rhi_cmd_set_bind_group_offsets(cl, 0, g0, &zero, 1);
    rhi_cmd_set_blend_state(cl, &lerp1);
    rhi_cmd_draw(cl, 6, 0, 1);
    RhiStats s0, s1;
    rhi_get_stats(&s0);
    rhi_cmd_set_blend_state(cl, &opaque);
    rhi_cmd_draw(cl, 6, 6, 1);
    rhi_get_stats(&s1);
    rhi_cmd_end_render_pass(cl);
    RhiTextureBarrier b1 = {tgt, RHI_STATE_RENDER_TARGET, RHI_STATE_COPY_SRC};
    rhi_cmd_barrier(cl, &b1, 1);
    rhi_end_commands(cl);
    rhi_submit(cl);
    static uint8_t img[TW * TH * 4];
    uint32_t pitch = 0;
    if (!rhi_readback_texture(tgt, RHI_ASPECT_COLOR, img, sizeof(img), &pitch)) {
        rhi_test_log("FAIL %s: dynamic state: the dual-source leftover's readback\n", s_label);
        failures++;
        return;
    }
    const uint64_t sets = s1.dynamicSets - s0.dynamicSets;
    const uint64_t off = s1.blendEqOffSets - s0.blendEqOffSets;
    const uint64_t left = s1.dualLeftovers - s0.dualLeftovers;
    /* the bind cache off (ICO_RHI_BIND_CACHE=0, rhi_vk_nobindcache): every
     * command of the group sent again (3), the equation no leftover (nothing
     * is kept to be left over) */
    const bool cache = rhi_bind_cache_enabled();
    rhi_test_log("%s: dynamic state: an opaque draw after a dual-source one: %llu dynamic "
                 "commands, %llu equations for a draw without blending, %llu replacing a "
                 "dual-source one (want %d, 1, %d)\n",
                 s_label, (unsigned long long)sets, (unsigned long long)off,
                 (unsigned long long)left, cache ? 2 : 3, cache ? 1 : 0);
    if (sets != (cache ? 2u : 3u) || off != 1 || left != (cache ? 1u : 0u)) {
        rhi_test_log("FAIL %s: dynamic state: the dual-source equation on a draw without "
                     "blending was not replaced\n",
                     s_label);
        failures++;
    }
    const int before = failures;
    expectRGBA(img, pitch, 10, 3, 60, 140, 220, 255, 310); /* an even column */
    expectRGBA(img, pitch, 11, 3, 60, 140, 220, 255, 310); /* an odd column */
    if (failures != before) {
        rhi_test_log("FAIL %s: dynamic state: the opaque quad after a dual-source draw\n", s_label);
    }
    rhi_destroy_pipeline(pipe);
    rhi_destroy_texture(tgt);
    rhi_destroy_buffer(buf);
}

/* The dynamic depth and blend state (rhi.h RhiPipelineDesc.dynamic,
 * rhi_cmd_set_depth_state, rhi_cmd_set_blend_state; RhiLimits.dynamicDepth,
 * dynamicBlend): a 64 x 16 RGBA8 target with a D32F+S8 depth cleared to 0,
 * sixteen 8 x 8 cells, each a base quad (Z 0.5, written, GEQUAL), the
 * cell's quad under its depth test, Z write, blend and mask (the renderer's
 * Z tests, its blend equations and masks), then a probe quad on the cell's
 * right half (Z 0.6, GEQUAL, no write: it shows whether the cell's quad
 * wrote its Z).  Drawn twice: once with every state static (one pipeline a
 * cell, made by one rhi_create_pipelines batch with maxThreads 1: one
 * worker), once with the groups the device leaves dynamic out of the
 * pipelines (their static values the normalised ones: ALWAYS, no write,
 * blending off, mask F) and set after each bind; the two pictures are
 * equal texel for texel.  The base and probe pipelines are static, so every
 * cell's draw sets its group again (3 commands a group); after the cells
 * a repeat of the values in force sets nothing, on the same pipeline and on
 * another dynamic one (RhiStats.dynamicSets).  Without dynamic state only
 * the static pass and its maxThreads batch run.  Then dualLeftoverCell: the
 * equation an opaque draw after a dual-source one records. */
static void dynamicCell(const Ctx *c)
{
    enum { DW = 64, DH = 16, DC = 8, NCASE = 16, NV = NCASE * 18 + 3 };

    const RhiLimits *lim = rhi_limits();
    const uint32_t dyn = (lim->dynamicDepth ? (uint32_t)RHI_DYN_DEPTH : 0u) |
                         (lim->dynamicBlend ? (uint32_t)RHI_DYN_BLEND : 0u);
    rhi_test_log("%s: dynamic state: depth %d, blend %d\n", s_label, (int)lim->dynamicDepth,
                 (int)lim->dynamicBlend);
    rhi_wait_frame();
    const RhiFormat CF = RHI_FMT_RGBA8_UNORM, DF = RHI_FMT_D32F_S8;
    RhiTexture col = rhi_create_texture(&(RhiTextureDesc){
        DW, DH, 1, CF, RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC, "dyn colour", 0});
    RhiTexture dep =
        rhi_create_texture(&(RhiTextureDesc){DW, DH, 1, DF, RHI_TEX_DEPTH_STENCIL, "dyn depth", 0});
    RhiBuffer ring = rhi_create_buffer(
        &(RhiBufferDesc){NV * sizeof(Vtx) + 256u, RHI_BUF_VERTEX, RHI_MEM_UPLOAD, "dyn verts"});
    uint8_t *map = ring.id ? rhi_map_buffer(ring) : NULL;

    typedef struct DynCase {
        RhiBlendState b;
        RhiCompare cmp;
        bool write;
        float z;
    } DynCase;

    const RhiBlendState opaque = {.writeMask = 0xF};
    const RhiBlendState lerp = {true,
                                RHI_BF_SRC_ALPHA,
                                RHI_BF_ONE_MINUS_SRC_ALPHA,
                                RHI_BO_ADD,
                                RHI_BF_ONE,
                                RHI_BF_ZERO,
                                RHI_BO_ADD,
                                0xF};
    RhiBlendState add = lerp, revsub = lerp, adAdd = lerp, adLerp = lerp, keep = lerp;
    add.srcColor = add.dstColor = RHI_BF_ONE;
    revsub.srcColor = revsub.dstColor = RHI_BF_ONE;
    revsub.colorOp = RHI_BO_REVERSE_SUBTRACT;
    adAdd.srcColor = RHI_BF_DST_ALPHA;
    adAdd.dstColor = RHI_BF_ONE;
    adLerp.srcColor = RHI_BF_DST_ALPHA;
    adLerp.dstColor = RHI_BF_ONE_MINUS_DST_ALPHA;
    keep.srcColor = RHI_BF_ZERO;
    keep.dstColor = RHI_BF_ONE;
    RhiBlendState mask7 = opaque, mask9 = lerp, mask0 = opaque;
    mask7.writeMask = 0x7;
    mask9.writeMask = 0x9;
    mask0.writeMask = 0x0;
    const DynCase cases[NCASE] = {
        {opaque, RHI_CMP_GEQUAL, true, 0.75f},  {opaque, RHI_CMP_GEQUAL, true, 0.25f},
        {opaque, RHI_CMP_GREATER, false, 0.5f}, {opaque, RHI_CMP_ALWAYS, false, 0.25f},
        {opaque, RHI_CMP_NEVER, true, 0.75f},   {opaque, RHI_CMP_LESS, true, 0.25f},
        {lerp, RHI_CMP_ALWAYS, false, 0.5f},    {add, RHI_CMP_ALWAYS, false, 0.5f},
        {revsub, RHI_CMP_ALWAYS, false, 0.5f},  {adAdd, RHI_CMP_ALWAYS, false, 0.5f},
        {adLerp, RHI_CMP_ALWAYS, false, 0.5f},  {keep, RHI_CMP_ALWAYS, false, 0.5f},
        {mask7, RHI_CMP_GEQUAL, true, 0.75f},   {mask9, RHI_CMP_GEQUAL, false, 0.75f},
        {mask0, RHI_CMP_GEQUAL, true, 0.75f},   {lerp, RHI_CMP_GEQUAL, true, 0.75f},
    };
    RhiDepthStencilState dsBase;
    memset(&dsBase, 0, sizeof(dsBase));
    dsBase.depthTest = true;
    dsBase.depthWrite = true;
    dsBase.depthCompare = RHI_CMP_GEQUAL;
    RhiDepthStencilState dsProbe = dsBase;
    dsProbe.depthWrite = false;
    RhiPipeline pBase = makePipeline(c, c->psColor, CF, DF, &opaque, &dsBase, "dyn base");
    RhiPipeline pProbe = makePipeline(c, c->psColor, CF, DF, &opaque, &dsProbe, "dyn probe");
    /* the static cells' pipelines: one batch on one worker (maxThreads) */
    RhiPipelineDesc sd[NCASE], dd[NCASE];
    RhiPipeline ps[NCASE], pd[NCASE];
    RhiDepthStencilState dss[NCASE];
    for (int i = 0; i < NCASE; i++) {
        memset(&dss[i], 0, sizeof(dss[i]));
        dss[i].depthTest = true;
        dss[i].depthWrite = cases[i].write;
        dss[i].depthCompare = cases[i].cmp;
        pipelineDesc(c, c->psColor, CF, DF, &cases[i].b, &dss[i], "dyn static", 0u, &sd[i]);
    }
    RhiPipelineBatch one = {NULL, NULL, NULL, 0, 1, NULL, NULL};
    const uint32_t made = rhi_create_pipelines(sd, NCASE, ps, &one);
    rhi_test_log("%s: dynamic state: the static cells' %u of %u pipelines on %u thread%s "
                 "(maxThreads 1)\n",
                 s_label, made, (unsigned)NCASE, one.threads, one.threads == 1 ? "" : "s");
    if (made != NCASE || one.threads != 1) {
        rhi_test_log("FAIL %s: rhi_create_pipelines with maxThreads 1: %u made on %u threads\n",
                     s_label, made, one.threads);
        failures++;
    }
    /* the dynamic cells' pipelines: the dynamic groups at their normalised
       values */
    const RhiBlendState normB = opaque;
    RhiDepthStencilState normD = dsProbe;
    normD.depthCompare = RHI_CMP_ALWAYS;
    for (int i = 0; dyn && i < NCASE; i++) {
        pipelineDesc(c, c->psColor, CF, DF, (dyn & RHI_DYN_BLEND) ? &normB : &cases[i].b,
                     (dyn & RHI_DYN_DEPTH) ? &normD : &dss[i], "dyn dynamic", 0u, &dd[i]);
        dd[i].dynamic = dyn;
        pd[i] = rhi_create_pipeline(&dd[i]);
        if (!pd[i].id) {
            rhi_test_log("FAIL %s: dynamic state: pipeline %d not created\n", s_label, i);
            failures++;
        }
    }
    if (!col.id || !dep.id || !map || !pBase.id || !pProbe.id || failures) {
        rhi_test_log("FAIL %s: dynamic state: resources\n", s_label);
        failures++;
        return;
    }
    Vtx v[NV];
    for (int i = 0; i < NCASE; i++) {
        const float x = (float)((i % 8) * DC), y = (float)((i / 8) * DC);
        quad(&v[i * 18], x, y, x + DC, y + DC, DW, DH, 0.5f, 20, 220, 40, 0x80);
        quad(&v[i * 18 + 6], x, y, x + DC, y + DC, DW, DH, cases[i].z, 200, 100, 50, 0x60);
        quad(&v[i * 18 + 12], x + DC / 2, y, x + DC, y + DC, DW, DH, 0.6f, 0, 0, 255, 255);
    }
    for (int k = 0; k < 3; k++) {
        v[NCASE * 18 + k] = (Vtx){0.0f, 0.0f, 0.5f, {0, 0, 0, 0}, 0, 0}; /* covers no pixel */
    }
    memcpy(map, v, sizeof(v));

    static uint8_t img[2][DW * DH * 4];
    uint32_t pitch[2] = {0, 0};
    uint64_t sets[2] = {0, 0}, repeat = 0, repeatSkips = 0;
    for (int run = 0; run < (dyn ? 2 : 1); run++) {
        RhiStats s0, s1;
        rhi_wait_frame();
        RhiCommandList cl = rhi_begin_commands();
        RhiTextureBarrier b0[2] = {{col, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET},
                                   {dep, RHI_STATE_UNDEFINED, RHI_STATE_DEPTH_WRITE}};
        rhi_cmd_barrier(cl, b0, 2);
        RhiRenderPassDesc rp;
        memset(&rp, 0, sizeof(rp));
        rp.color[0].texture = col;
        rp.color[0].load = RHI_LOAD_CLEAR;
        rp.color[0].clear[0] = rp.color[0].clear[1] = rp.color[0].clear[2] = 10.0f / 255.0f;
        rp.color[0].clear[3] = 1.0f;
        rp.colorCount = 1;
        rp.depth.texture = dep;
        rp.depth.depthLoad = RHI_LOAD_CLEAR;
        rp.depth.stencilLoad = RHI_LOAD_CLEAR;
        rp.depth.clearDepth = 0.0f;
        rp.width = DW;
        rp.height = DH;
        rhi_get_stats(&s0);
        rhi_cmd_begin_render_pass(cl, &rp);
        rhi_cmd_set_vertex_buffer(cl, 0, ring, 0);
        for (int i = 0; i < NCASE; i++) {
            rhi_cmd_set_pipeline(cl, pBase);
            rhi_cmd_draw(cl, 6, (uint32_t)(i * 18), 1);
            if (run == 0) {
                rhi_cmd_set_pipeline(cl, ps[i]);
            } else {
                rhi_cmd_set_pipeline(cl, pd[i]);
                rhi_cmd_set_depth_state(cl, true, cases[i].write, cases[i].cmp);
                rhi_cmd_set_blend_state(cl, &cases[i].b);
            }
            rhi_cmd_draw(cl, 6, (uint32_t)(i * 18 + 6), 1);
            rhi_cmd_set_pipeline(cl, pProbe);
            rhi_cmd_draw(cl, 6, (uint32_t)(i * 18 + 12), 1);
        }
        rhi_get_stats(&s1);
        sets[run] = s1.dynamicSets - s0.dynamicSets;
        if (run == 1) {
            /* the values in force again: on the same pipeline, then on
               another dynamic one (no static bind between) */
            rhi_cmd_set_pipeline(cl, pd[0]);
            rhi_cmd_set_depth_state(cl, true, cases[0].write, cases[0].cmp);
            rhi_cmd_set_blend_state(cl, &cases[0].b);
            rhi_cmd_draw(cl, 3, NCASE * 18, 1);
            rhi_get_stats(&s0);
            rhi_cmd_set_depth_state(cl, true, cases[0].write, cases[0].cmp);
            rhi_cmd_set_blend_state(cl, &cases[0].b);
            rhi_cmd_draw(cl, 3, NCASE * 18, 1);
            rhi_cmd_set_pipeline(cl, pd[1]);
            rhi_cmd_set_depth_state(cl, true, cases[0].write, cases[0].cmp);
            rhi_cmd_set_blend_state(cl, &cases[0].b);
            rhi_cmd_draw(cl, 3, NCASE * 18, 1);
            rhi_get_stats(&s1);
            repeat = s1.dynamicSets - s0.dynamicSets;
            repeatSkips = s1.stateSetsSkipped - s0.stateSetsSkipped;
        }
        rhi_cmd_end_render_pass(cl);
        RhiTextureBarrier b1 = {col, RHI_STATE_RENDER_TARGET, RHI_STATE_COPY_SRC};
        rhi_cmd_barrier(cl, &b1, 1);
        rhi_end_commands(cl);
        rhi_submit(cl);
        if (!rhi_readback_texture(col, RHI_ASPECT_COLOR, img[run], sizeof(img[run]), &pitch[run])) {
            rhi_test_log("FAIL %s: dynamic state: readback %d\n", s_label, run);
            failures++;
            return;
        }
    }
    /* the opaque cells' texels are exact on any device */
    const int before = failures;
    expectRGBA(img[0], pitch[0], 1, 1, 200, 100, 50, 0x60, 300);  /* 0: passes, writes */
    expectRGBA(img[0], pitch[0], 6, 1, 200, 100, 50, 0x60, 300);  /* its Z hides the probe */
    expectRGBA(img[0], pitch[0], 9, 1, 20, 220, 40, 0x80, 300);   /* 1: fails */
    expectRGBA(img[0], pitch[0], 14, 1, 0, 0, 255, 255, 300);     /* the probe */
    expectRGBA(img[0], pitch[0], 17, 1, 20, 220, 40, 0x80, 300);  /* 2: GREATER, equal Z */
    expectRGBA(img[0], pitch[0], 25, 1, 200, 100, 50, 0x60, 300); /* 3: ALWAYS */
    expectRGBA(img[0], pitch[0], 30, 1, 0, 0, 255, 255, 300);     /* no Z written */
    expectRGBA(img[0], pitch[0], 33, 1, 20, 220, 40, 0x80, 300);  /* 4: NEVER */
    expectRGBA(img[0], pitch[0], 33, 9, 200, 100, 50, 0x80, 300); /* 12: mask RGB */
    expectRGBA(img[0], pitch[0], 49, 9, 20, 220, 40, 0x80, 300);  /* 14: mask 0, Z written */
    expectRGBA(img[0], pitch[0], 54, 9, 20, 220, 40, 0x80, 300);  /* the probe hidden */
    if (failures != before) {
        rhi_test_log("FAIL %s: dynamic state: the static cells\n", s_label);
    }
    if (!dyn) {
        rhi_test_log("SKIP %s: dynamic state: none on this device (the static cells only)\n",
                     s_label);
        return;
    }
    uint32_t diff = 0;
    for (int y = 0; y < DH; y++) {
        diff += memcmp(img[0] + (size_t)y * pitch[0], img[1] + (size_t)y * pitch[1], DW * 4u) != 0;
    }
    const uint64_t perDraw = ((dyn & RHI_DYN_DEPTH) ? 3u : 0u) + ((dyn & RHI_DYN_BLEND) ? 3u : 0u);
    rhi_test_log("%s: dynamic state: static and dynamic pictures %s (%u rows differ); %llu "
                 "dynamic commands for %u cells (%llu each), %llu for the repeats\n",
                 s_label, diff ? "differ" : "equal texel for texel", diff,
                 (unsigned long long)sets[1], (unsigned)NCASE, (unsigned long long)perDraw,
                 (unsigned long long)repeat);
    /* the two repeats: nothing sent, every command of their groups counted
     * in RhiStats.stateSetsSkipped (the bind cache's count); with the bind
     * cache off (ICO_RHI_BIND_CACHE=0, rhi_vk_nobindcache, rhi_gl_nobindcache)
     * every command is sent again and none is counted */
    const bool cache = rhi_bind_cache_enabled();
    const uint64_t wantRepeat = cache ? 0u : 2u * perDraw;
    const uint64_t wantSkips = cache ? 2u * perDraw : 0u;
    if (diff || sets[0] != 0 || sets[1] != perDraw * NCASE || repeat != wantRepeat) {
        rhi_test_log("FAIL %s: dynamic state: %u rows differ, %llu static and %llu dynamic "
                     "commands (want 0 and %llu), %llu on the repeats (want %llu)\n",
                     s_label, diff, (unsigned long long)sets[0], (unsigned long long)sets[1],
                     (unsigned long long)(perDraw * NCASE), (unsigned long long)repeat,
                     (unsigned long long)wantRepeat);
        failures++;
    }
    if (repeatSkips != wantSkips) {
        rhi_test_log("FAIL %s: dynamic state: %llu commands of the repeats counted as skipped "
                     "(want %llu)\n",
                     s_label, (unsigned long long)repeatSkips, (unsigned long long)wantSkips);
        failures++;
    }
    dualLeftoverCell(c);
    rhi_destroy_pipeline(pBase);
    rhi_destroy_pipeline(pProbe);
    for (int i = 0; i < NCASE; i++) {
        rhi_destroy_pipeline(ps[i]);
        rhi_destroy_pipeline(pd[i]);
    }
    rhi_destroy_texture(col);
    rhi_destroy_texture(dep);
    rhi_destroy_buffer(ring);
}

/* The bind cache (docs/port/RHI.md "The bind cache"): a bind or a state set
 * equal to what the list holds records nothing, and nothing else is
 * skipped.  The same list is recorded twice: run 0 gives each bind once,
 * run 1 gives every one of them REP times in a row (the pipeline, a group
 * with its offset, the viewport, the scissor, the stencil reference, the
 * blend constant, the vertex and index buffers).  The two pictures are
 * equal texel for texel and exact, the recorded binds are the same, and run
 * 1 counts exactly REP - 1 more skips for each repeated call
 * (RhiStats.*Skipped).  In both runs: the group bound again with another
 * dynamic offset draws that offset's value and is not skipped; a second
 * pass that binds the texture group the first pass bound draws the
 * texture (Direct3D 11 unbinds the shader resources at a pass's start); a
 * pipeline destroyed inside the list, a new one made in its pool slot (the
 * same index, a new id) and bound draws with the new one's write mask, not
 * the old one's (by id, not by the slot's pointer).  With the bind cache
 * off (ICO_RHI_BIND_CACHE=0: rhi_vk_nobindcache, rhi_gl_nobindcache) the
 * same pictures, no skip counted, the repeated pipeline binds recorded
 * (REP - 1 more at each of the three sites) and the group binds the same
 * (a repeated set marks the slot dirty once). */
static void bindCacheCell(const Ctx *c)
{
    enum { UW = 8, UH = 2, CW = 4, CH = 1, REP = 3 };

    const RhiLimits *lim = rhi_limits();
    /* the uniforms' stride: a whole TestCB (32 bytes) in steps of the
     * device's offset alignment, which may be 16 (llvmpipe: Vulkan and
     * OpenGL), so the second block does not write over the first one's
     * uint value */
    const uint32_t ua = (uint32_t)((sizeof(TestCB) + lim->uniformAlign - 1u) / lim->uniformAlign *
                                   lim->uniformAlign);
    const RhiFormat CF = RHI_FMT_RGBA8_UNORM, UF = RHI_FMT_RGBA8_UINT;
    rhi_wait_frame();
    RhiTexture ut = rhi_create_texture(&(RhiTextureDesc){
        UW, UH, 1, UF, RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC, "bind cache uint", 0});
    RhiTexture ct = rhi_create_texture(&(RhiTextureDesc){
        CW, CH, 1, CF, RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC, "bind cache colour", 0});
    RhiTexture src = rhi_create_texture(&(RhiTextureDesc){
        2, 2, 1, CF, RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED, "bind cache texture", 0});
    const RhiSamplerDesc sd = {RHI_FILTER_NEAREST,
                               RHI_FILTER_NEAREST,
                               RHI_FILTER_NEAREST,
                               RHI_WRAP_CLAMP,
                               RHI_WRAP_CLAMP,
                               1.0f,
                               0.0f,
                               0.0f,
                               0.0f};
    RhiSampler smp = rhi_create_sampler(&sd);
    /* the ring: the uint target's column quads, the indexed column's four
     * corners and six indices, the colour target's column quads, the
     * uniforms at three offsets */
    const uint64_t offVerts = 0, offIdxVerts = 2048, offIdx = 2304, offCVerts = 2560;
    const uint64_t offUbo = (4096u + ua - 1u) / ua * ua;
    RhiBuffer ring = rhi_create_buffer(
        &(RhiBufferDesc){offUbo + 4u * ua, RHI_BUF_VERTEX | RHI_BUF_INDEX | RHI_BUF_UNIFORM,
                         RHI_MEM_UPLOAD, "bind cache ring"});
    uint8_t *map = ring.id ? rhi_map_buffer(ring) : NULL;
    const RhiBlendState opaque = {.writeMask = 0xF};
    RhiBlendState maskRG = opaque;
    maskRG.writeMask = 0x3;
    RhiPipeline pU = makePipeline(c, c->psUint, UF, RHI_FMT_UNKNOWN, &opaque, NULL, "bc uint");
    RhiPipeline pT = makePipeline(c, c->psTex, CF, RHI_FMT_UNKNOWN, &opaque, NULL, "bc tex");
    if (!ut.id || !ct.id || !src.id || !smp.id || !map || !pU.id || !pT.id) {
        rhi_test_log("FAIL %s: bind cache: resources\n", s_label);
        failures++;
        return;
    }
    Vtx v[UW * 6];
    for (int i = 0; i < UW; i++) {
        quad(&v[i * 6], (float)i, 0.0f, (float)i + 1.0f, (float)UH, (float)UW, (float)UH, 0.0f, 0,
             0, 0, 0);
    }
    memcpy(map + offVerts, v, sizeof(v));
    const Vtx corners[4] = {v[6 * 6 + 0], v[6 * 6 + 1], v[6 * 6 + 2], v[6 * 6 + 5]};
    memcpy(map + offIdxVerts, corners, sizeof(corners));
    static const uint16_t idx[6] = {0, 1, 2, 2, 1, 3};
    memcpy(map + offIdx, idx, sizeof(idx));
    Vtx cv[CW * 6];
    for (int i = 0; i < CW; i++) {
        quad(&cv[i * 6], (float)i, 0.0f, (float)i + 1.0f, (float)CH, (float)CW, (float)CH, 0.0f, 0,
             0, 0, 0);
    }
    memcpy(map + offCVerts, cv, sizeof(cv));
    const TestCB cbA = {{0, 0, 0, 0}, {11, 22, 33, 44}}, cbB = {{0, 0, 0, 0}, {55, 66, 77, 88}};
    memcpy(map + offUbo, &cbA, sizeof(cbA));
    memcpy(map + offUbo + ua, &cbB, sizeof(cbB));
    const uint32_t offA = 0, offB = ua;

    /* the texture: a clear to magenta, then read by the shader */
    {
        RhiCommandList cl = rhi_begin_commands();
        RhiTextureBarrier b0 = {src, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET};
        rhi_cmd_barrier(cl, &b0, 1);
        RhiRenderPassDesc rp;
        memset(&rp, 0, sizeof(rp));
        rp.color[0].texture = src;
        rp.color[0].load = RHI_LOAD_CLEAR;
        rp.color[0].clear[0] = rp.color[0].clear[2] = rp.color[0].clear[3] = 1.0f;
        rp.colorCount = 1;
        rp.width = 2;
        rp.height = 2;
        rhi_cmd_begin_render_pass(cl, &rp);
        rhi_cmd_end_render_pass(cl);
        RhiTextureBarrier b1 = {src, RHI_STATE_RENDER_TARGET, RHI_STATE_SHADER_READ};
        rhi_cmd_barrier(cl, &b1, 1);
        rhi_end_commands(cl);
        rhi_submit(cl);
    }

    static uint8_t uimg[2][UW * UH * 4], cimg[2][CW * CH * 4];
    uint32_t upitch[2] = {0, 0}, cpitch[2] = {0, 0};
    uint64_t skip[2][3], binds[2][2];
    bool sameSlot = false;
    for (int run = 0; run < 2; run++) {
        const int rep = run ? REP : 1;
        rhi_wait_frame();
        RhiBinding b0 = {0};
        b0.slot = 0;
        b0.type = RHI_BIND_UNIFORM_BUFFER_DYNAMIC;
        b0.buffer = ring;
        b0.offset = offUbo;
        b0.size = sizeof(TestCB);
        const RhiBindGroup g0 = rhi_create_bind_group(&(RhiBindGroupDesc){c->l0, &b0, 1});
        RhiBinding tb[2] = {{0}, {0}};
        tb[0].slot = 1;
        tb[0].type = RHI_BIND_SAMPLED_TEXTURE;
        tb[0].texture = src;
        tb[1].slot = 1;
        tb[1].type = RHI_BIND_SAMPLER;
        tb[1].sampler = smp;
        const RhiBindGroup gT = rhi_create_bind_group(&(RhiBindGroupDesc){c->l2, tb, 2});
        RhiPipeline pOld = makePipeline(c, c->psUint, UF, RHI_FMT_UNKNOWN, &opaque, NULL, "bc old");
        if (!g0.id || !gT.id || !pOld.id) {
            rhi_test_log("FAIL %s: bind cache: run %d groups or pipeline\n", s_label, run);
            failures++;
            return;
        }
        RhiStats s0, s1;
        rhi_get_stats(&s0);
        RhiCommandList cl = rhi_begin_commands();
        const RhiState was = run ? RHI_STATE_COPY_SRC : RHI_STATE_UNDEFINED;
        RhiTextureBarrier pre[2] = {{ut, was, RHI_STATE_RENDER_TARGET},
                                    {ct, was, RHI_STATE_RENDER_TARGET}};
        rhi_cmd_barrier(cl, pre, 2);
        RhiRenderPassDesc rp;
        memset(&rp, 0, sizeof(rp));
        rp.color[0].texture = ut;
        rp.color[0].load = RHI_LOAD_CLEAR;
        rp.color[0].clear[0] = 1.0f;
        rp.color[0].clear[1] = 2.0f;
        rp.color[0].clear[2] = 3.0f;
        rp.color[0].clear[3] = 4.0f;
        rp.colorCount = 1;
        rp.width = UW;
        rp.height = UH;
        rhi_cmd_begin_render_pass(cl, &rp);
        const RhiViewport vp = {0.0f, 0.0f, (float)UW, (float)UH, 0.0f, 1.0f};
        const RhiRect sc = {0, 0, UW, UH};
        static const float zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        /* column 0: the first binds */
        for (int k = 0; k < rep; k++) {
            rhi_cmd_set_vertex_buffer(cl, 0, ring, offVerts);
            rhi_cmd_set_pipeline(cl, pU);
            rhi_cmd_set_bind_group_offsets(cl, 0, g0, &offA, 1);
        }
        rhi_cmd_draw(cl, 6, 0 * 6, 1);
        /* column 1: every one of them again, and the state in force */
        for (int k = 0; k < rep; k++) {
            rhi_cmd_set_pipeline(cl, pU);
            rhi_cmd_set_bind_group_offsets(cl, 0, g0, &offA, 1);
            rhi_cmd_set_viewport(cl, &vp);
            rhi_cmd_set_scissor(cl, &sc);
            rhi_cmd_set_stencil_ref(cl, 0);
            rhi_cmd_set_blend_constant(cl, zero);
            rhi_cmd_set_vertex_buffer(cl, 0, ring, offVerts);
        }
        rhi_cmd_draw(cl, 6, 1 * 6, 1);
        /* column 2: the same group at another offset (bound), 3: back */
        rhi_cmd_set_bind_group_offsets(cl, 0, g0, &offB, 1);
        rhi_cmd_draw(cl, 6, 2 * 6, 1);
        rhi_cmd_set_bind_group_offsets(cl, 0, g0, &offA, 1);
        rhi_cmd_draw(cl, 6, 3 * 6, 1);
        /* column 4: the old pipeline; 5: destroyed, a new one (red and
           green only) made in its slot and bound */
        rhi_cmd_set_pipeline(cl, pOld);
        rhi_cmd_draw(cl, 6, 4 * 6, 1);
        rhi_destroy_pipeline(pOld);
        RhiPipeline pNew = makePipeline(c, c->psUint, UF, RHI_FMT_UNKNOWN, &maskRG, NULL, "bc new");
        sameSlot = pNew.id && (pNew.id & 0xFFFFFu) == (pOld.id & 0xFFFFFu);
        if (pNew.id == pOld.id) {
            rhi_test_log("FAIL %s: bind cache: the new pipeline has the destroyed one's id %08x\n",
                         s_label, pNew.id);
            failures++;
        }
        rhi_cmd_set_pipeline(cl, pNew);
        rhi_cmd_draw(cl, 6, 5 * 6, 1);
        /* column 6: indexed, the index buffer given REP times */
        rhi_cmd_set_pipeline(cl, pU);
        rhi_cmd_set_vertex_buffer(cl, 0, ring, offIdxVerts);
        for (int k = 0; k < rep; k++) {
            rhi_cmd_set_index_buffer(cl, ring, offIdx, false);
        }
        rhi_cmd_draw_indexed(cl, 6, 0, 0, 1);
        rhi_cmd_end_render_pass(cl);
        /* the texture group in two passes: the second binds it again */
        memset(&rp, 0, sizeof(rp));
        rp.color[0].texture = ct;
        rp.color[0].load = RHI_LOAD_CLEAR;
        rp.colorCount = 1;
        rp.width = CW;
        rp.height = CH;
        rhi_cmd_begin_render_pass(cl, &rp);
        rhi_cmd_set_pipeline(cl, pT);
        rhi_cmd_set_bind_group_offsets(cl, 0, g0, &offA, 1);
        rhi_cmd_set_bind_group(cl, 2, gT);
        rhi_cmd_set_vertex_buffer(cl, 0, ring, offCVerts);
        rhi_cmd_draw(cl, 6, 0 * 6, 1);
        rhi_cmd_end_render_pass(cl);
        rp.color[0].load = RHI_LOAD_LOAD;
        rhi_cmd_begin_render_pass(cl, &rp);
        for (int k = 0; k < rep; k++) {
            rhi_cmd_set_pipeline(cl, pT);
            rhi_cmd_set_bind_group_offsets(cl, 0, g0, &offA, 1);
            rhi_cmd_set_bind_group(cl, 2, gT);
            rhi_cmd_set_vertex_buffer(cl, 0, ring, offCVerts);
        }
        rhi_cmd_draw(cl, 6, 1 * 6, 1);
        rhi_cmd_end_render_pass(cl);
        RhiTextureBarrier post[2] = {{ut, RHI_STATE_RENDER_TARGET, RHI_STATE_COPY_SRC},
                                     {ct, RHI_STATE_RENDER_TARGET, RHI_STATE_COPY_SRC}};
        rhi_cmd_barrier(cl, post, 2);
        rhi_end_commands(cl);
        rhi_submit(cl);
        rhi_get_stats(&s1);
        skip[run][0] = s1.pipelineBindsSkipped - s0.pipelineBindsSkipped;
        skip[run][1] = s1.bindGroupBindsSkipped - s0.bindGroupBindsSkipped;
        skip[run][2] = s1.stateSetsSkipped - s0.stateSetsSkipped;
        binds[run][0] = s1.pipelineBinds - s0.pipelineBinds;
        binds[run][1] = s1.bindGroupBinds - s0.bindGroupBinds;
        const bool okU =
            rhi_readback_texture(ut, RHI_ASPECT_COLOR, uimg[run], sizeof(uimg[run]), &upitch[run]);
        const bool okC =
            rhi_readback_texture(ct, RHI_ASPECT_COLOR, cimg[run], sizeof(cimg[run]), &cpitch[run]);
        rhi_destroy_pipeline(pNew);
        if (!okU || !okC) {
            rhi_test_log("FAIL %s: bind cache: readback %d\n", s_label, run);
            failures++;
            return;
        }
    }
    const int before = failures;
    for (int run = 0; run < 2; run++) {
        for (int y = 0; y < UH; y++) {
            expectRGBA(uimg[run], upitch[run], 0, y, 11, 22, 33, 44, 400 + run); /* first binds */
            expectRGBA(uimg[run], upitch[run], 1, y, 11, 22, 33, 44, 400 + run); /* repeats */
            expectRGBA(uimg[run], upitch[run], 2, y, 55, 66, 77, 88, 400 + run); /* offset B */
            expectRGBA(uimg[run], upitch[run], 3, y, 11, 22, 33, 44, 400 + run); /* back to A */
            expectRGBA(uimg[run], upitch[run], 4, y, 11, 22, 33, 44, 400 + run); /* the old */
            expectRGBA(uimg[run], upitch[run], 5, y, 11, 22, 3, 4, 400 + run);   /* the new: RG */
            expectRGBA(uimg[run], upitch[run], 6, y, 11, 22, 33, 44, 400 + run); /* indexed */
            expectRGBA(uimg[run], upitch[run], 7, y, 1, 2, 3, 4, 400 + run);     /* the clear */
        }
        expectRGBA(cimg[run], cpitch[run], 0, 0, 255, 0, 255, 255, 410 + run); /* first pass */
        expectRGBA(cimg[run], cpitch[run], 1, 0, 255, 0, 255, 255, 410 + run); /* second */
        expectRGBA(cimg[run], cpitch[run], 2, 0, 0, 0, 0, 0, 410 + run);
    }
    bool same = upitch[0] == upitch[1] && cpitch[0] == cpitch[1];
    for (int y = 0; same && y < UH; y++) {
        same =
            memcmp(uimg[0] + (size_t)y * upitch[0], uimg[1] + (size_t)y * upitch[1], UW * 4u) == 0;
    }
    same = same && memcmp(cimg[0], cimg[1], CW * 4u) == 0;
    const bool cache = rhi_bind_cache_enabled();
    const uint64_t want[3] = {cache ? 3u * (REP - 1) : 0u, cache ? 4u * (REP - 1) : 0u,
                              cache ? 8u * (REP - 1) : 0u};
    const uint64_t wantPipes = binds[0][0] + (cache ? 0u : 3u * (REP - 1));
    const uint64_t got[3] = {skip[1][0] - skip[0][0], skip[1][1] - skip[0][1],
                             skip[1][2] - skip[0][2]};
    rhi_test_log("%s: bind cache: repeats skipped %llu pipeline, %llu bind group and %llu state "
                 "binds more with each given %d times (want %llu, %llu, %llu); recorded binds "
                 "%llu and %llu, then %llu and %llu (want %llu and the same); the pictures %s; "
                 "the new pipeline %s; the cache %s\n",
                 s_label, (unsigned long long)got[0], (unsigned long long)got[1],
                 (unsigned long long)got[2], (int)REP, (unsigned long long)want[0],
                 (unsigned long long)want[1], (unsigned long long)want[2],
                 (unsigned long long)binds[0][0], (unsigned long long)binds[0][1],
                 (unsigned long long)binds[1][0], (unsigned long long)binds[1][1],
                 (unsigned long long)wantPipes, same ? "equal texel for texel" : "differ",
                 sameSlot ? "in the destroyed one's pool slot" : "in another pool slot",
                 cache ? "on" : "off (ICO_RHI_BIND_CACHE=0)");
    if (!same || got[0] != want[0] || got[1] != want[1] || got[2] != want[2] ||
        binds[1][0] != wantPipes || binds[0][1] != binds[1][1]) {
        rhi_test_log("FAIL %s: bind cache: the repeats changed what was recorded or drawn\n",
                     s_label);
        failures++;
    } else if (failures == before) {
        rhi_test_log("%s: bind cache cell passed\n", s_label);
    }
    rhi_destroy_pipeline(pU);
    rhi_destroy_pipeline(pT);
    rhi_destroy_sampler(smp);
    rhi_destroy_texture(ut);
    rhi_destroy_texture(ct);
    rhi_destroy_texture(src);
    rhi_destroy_buffer(ring);
}

/* rhi_create_pipelines' wait function: the finished count never goes
 * back */
typedef struct BatchWait {
    uint32_t calls, last, backwards;
} BatchWait;

static void batchWait(void *ctx, uint32_t finished)
{
    BatchWait *w = ctx;
    w->backwards += finished < w->last;
    w->last = finished;
    w->calls++;
}

int rhi_test_run_cells(const RhiTestConfig *cfg)
{
    failures = 0;
    s_label = cfg->label ? cfg->label : cfg->backend;
    if (!rhi_create_backend(cfg->backend)) {
        rhi_test_log("SKIP %s: backend %s is not linked into this build\n", s_label, cfg->backend);
        return 77;
    }
    RhiDeviceDesc dd = {NULL, false, cfg->debugLayers, s_label, NULL};
    if (!rhi_init(&dd)) {
        rhi_test_log("SKIP %s: no usable %s device (see messages above)\n", s_label, cfg->backend);
        return 77;
    }
    if (cfg->accept && !cfg->accept()) {
        rhi_shutdown();
        return 77;
    }
    rhi_test_log("%s: adapter %s\n", s_label, rhi_adapter_name());
    const RhiLimits *lim = rhi_limits();
    if (!lim->stencilWrap || lim->uniformAlign == 0) {
        rhi_test_log("FAIL limits\n");
        failures++;
    }
    /* dual-source blending is optional; without it cells 0
     * and 1 are not drawn and keep the clear colour */
    const bool dual = lim->dualSourceBlend;
    const char *fakeD24 = getenv("ICO_VK_FAKE_D24S8"); /* rhi_vk_d24s8 */
    if (fakeD24 && fakeD24[0] == '1' && rhi_backend() == RHI_BACKEND_VULKAN &&
        (lim->depthReadback || strcmp(lim->depthStencilFormatName, "D24S8") != 0)) {
        rhi_test_log("FAIL ICO_VK_FAKE_D24S8 set but %s reported\n", lim->depthStencilFormatName);
        return 1;
    }
    /* rhi_vk_nodual, rhi_gl_nodual */
    const char *fakeDualName =
        rhi_backend_is_gl(rhi_backend()) ? "ICO_GL_FAKE_NO_DUAL" : "ICO_VK_FAKE_NO_DUAL";
    const char *fake = getenv(fakeDualName);
    if (dual && fake && fake[0] && fake[0] != '0') {
        rhi_test_log("FAIL %s set but dualSourceBlend reported\n", fakeDualName);
        failures++;
    }
    if (!dual) {
        rhi_test_log("%s: no dual-source blending: cells 0 and 1 skipped\n", s_label);
    }
    /* the destination read (dstReadCell): reported, and off when faked off */
    rhi_test_log("%s: destination read: fragmentInterlock %d, rov %d, rasterOrderAttachment %d\n",
                 s_label, lim->fragmentInterlock, lim->rov, lim->rasterOrderAttachment);
    const char *fakeDst = getenv(rhi_backend() == RHI_BACKEND_D3D12 ? "ICO_DX_FAKE_NO_DST"
                                 : rhi_backend_is_gl(rhi_backend()) ? "ICO_GL_FAKE_NO_DST"
                                                                    : "ICO_VK_FAKE_NO_DST");
    if (fakeDst && fakeDst[0] && fakeDst[0] != '0' &&
        (lim->fragmentInterlock || lim->rov || lim->rasterOrderAttachment)) {
        rhi_test_log("FAIL the destination read faked off but reported\n");
        failures++;
    }
    failures += rhi_test_native_surface(s_label);
    const uint32_t ua = lim->uniformAlign;

    Ctx c;
    /* TestCB is a dynamic uniform, one group bound at three
     * offsets (the game's FrameCB and DrawCB are too) */
    static const RhiBindSlot s0[1] = {{0, RHI_BIND_UNIFORM_BUFFER_DYNAMIC,
                                       (1u << RHI_STAGE_VERTEX) | (1u << RHI_STAGE_FRAGMENT)}};
    static const RhiBindSlot s2[2] = {{1, RHI_BIND_SAMPLED_TEXTURE, 1u << RHI_STAGE_FRAGMENT},
                                      {1, RHI_BIND_SAMPLER, 1u << RHI_STAGE_FRAGMENT}};
    RhiBindGroupLayoutDesc ld0 = {s0, 1, "group0"};
    RhiBindGroupLayoutDesc ld1 = {NULL, 0, "group1"};
    RhiBindGroupLayoutDesc ld2 = {s2, 2, "group2"};
    c.l0 = rhi_create_bind_group_layout(&ld0);
    c.l1 = rhi_create_bind_group_layout(&ld1);
    c.l2 = rhi_create_bind_group_layout(&ld2);
    c.layouts[0] = c.l0;
    c.layouts[1] = c.l1;
    c.layouts[2] = c.l2;
    /* the blob the backend understands: DXIL for D3D12, GLSL text for
     * OpenGL (plain, with textSize 0: rhi.h RhiShaderDesc; the ES column's
     * ESSL on OpenGL ES), SPIR-V otherwise (Direct3D 11 takes the HLSL
     * instead: makeShader) */
    const bool dxil = rhi_backend() == RHI_BACKEND_D3D12;
    const bool glsl = rhi_backend() == RHI_BACKEND_OPENGL;
    const bool essl = rhi_backend() == RHI_BACKEND_OPENGL_ES;
#define BLOB(n)                                                                                    \
    (dxil   ? (const void *)dxil_##n                                                               \
     : glsl ? (const void *)glsl_##n                                                               \
     : essl ? (const void *)glsl_es_##n                                                            \
            : (const void *)spv_##n),                                                              \
        (dxil   ? sizeof(dxil_##n)                                                                 \
         : glsl ? sizeof(glsl_##n)                                                                 \
         : essl ? sizeof(glsl_es_##n)                                                              \
                : sizeof(spv_##n))
    c.vs = makeShader(RHI_STAGE_VERTEX, BLOB(vs_main), "vs_main");
    c.psDual = (RhiShader){0};
    if (dual) {
        c.psDual = makeShader(RHI_STAGE_FRAGMENT, BLOB(ps_dual), "ps_dual");
    }
    c.psColor = makeShader(RHI_STAGE_FRAGMENT, BLOB(ps_color), "ps_color");
    c.psTex = makeShader(RHI_STAGE_FRAGMENT, BLOB(ps_tex), "ps_tex");
    c.psUint = makeShader(RHI_STAGE_FRAGMENT, BLOB(ps_uint), "ps_uint");
    /* OpenGL ES: no text (ESSL has no textureSamples; msaaCell skips) */
    c.psDepthResolve = (RhiShader){0};
    if (!essl || sizeof(glsl_es_ps_depth_resolve) > 1) {
        c.psDepthResolve =
            makeShader(RHI_STAGE_FRAGMENT, BLOB(ps_depth_resolve), "ps_depth_resolve");
    }
    /* a destination-read shader only where its capability is enabled: the
     * interlock's SPIR-V declares FragmentShaderPixelInterlockEXT, which a
     * device without VK_EXT_fragment_shader_interlock enabled rejects */
    c.psRov = (RhiShader){0};
    c.psSubpass = (RhiShader){0};
    if (lim->fragmentInterlock || lim->rov) {
        c.psRov = makeShader(RHI_STAGE_FRAGMENT, BLOB(ps_rov), "ps_rov");
    }
    if (lim->rasterOrderAttachment) {
        c.psSubpass = makeShader(RHI_STAGE_FRAGMENT, BLOB(ps_subpass), "ps_subpass");
    }
#undef BLOB

    const RhiFormat CF = RHI_FMT_RGBA8_UNORM, DF = RHI_FMT_D32F_S8;
    RhiBlendState opaque = {.writeMask = 0xF};
    RhiBlendState dualColor = {true,
                               RHI_BF_SRC1_COLOR,
                               RHI_BF_ONE_MINUS_SRC1_COLOR,
                               RHI_BO_ADD,
                               RHI_BF_SRC1_ALPHA,
                               RHI_BF_ONE_MINUS_SRC1_ALPHA,
                               RHI_BO_ADD,
                               0xF};
    RhiBlendState dualAlpha = {true,
                               RHI_BF_SRC1_ALPHA,
                               RHI_BF_ONE_MINUS_SRC1_ALPHA,
                               RHI_BO_ADD,
                               RHI_BF_SRC1_ALPHA,
                               RHI_BF_ONE_MINUS_SRC1_ALPHA,
                               RHI_BO_ADD,
                               0x7}; /* RGB only */
    RhiBlendState noColor = {.writeMask = 0};
    RhiBlendState maskRA = {.writeMask = 0x9};

    RhiDepthStencilState dsNone = {0};
    RhiDepthStencilState dsMark = {
        .stencilTest = true, .stencilReadMask = 0xFF, .stencilWriteMask = 0xFF};
    dsMark.front = (RhiStencilFace){RHI_CMP_ALWAYS, RHI_SO_DECR_WRAP, RHI_SO_KEEP, RHI_SO_KEEP};
    dsMark.back = dsMark.front;
    RhiDepthStencilState dsDecr = dsMark;
    dsMark.front.pass = dsMark.back.pass = RHI_SO_REPLACE;
    RhiDepthStencilState dsReplace = dsMark;
    dsMark.front.pass = dsMark.back.pass = RHI_SO_INCR_WRAP;
    RhiDepthStencilState dsIncr = dsMark;
    dsMark.front = (RhiStencilFace){RHI_CMP_EQUAL, RHI_SO_KEEP, RHI_SO_KEEP, RHI_SO_KEEP};
    dsMark.back = dsMark.front;
    RhiDepthStencilState dsEqual = dsMark;
    RhiDepthStencilState dsGequal = {
        .depthTest = true, .depthWrite = true, .depthCompare = RHI_CMP_GEQUAL};

    RhiPipeline pDualColor = {0}, pDualAlpha = {0};
    if (dual) {
        pDualColor = makePipeline(&c, c.psDual, CF, DF, &dualColor, &dsNone, "dualColor");
        pDualAlpha = makePipeline(&c, c.psDual, CF, DF, &dualAlpha, &dsNone, "dualAlpha");
    }
    /* these seven through rhi_create_pipelines (the renderer's start-up
     * set), with one description that cannot be created among them: the
     * cells below draw with them, and the failed one fails alone */
    RhiPipelineDesc batchDesc[8];
    RhiPipeline batchPipe[8];
    float batchMs[8];
    BatchWait bw = {0, 0, 0};
    RhiPipelineBatch batch = {batchWait, &bw, batchMs, 0, 0, NULL, NULL};
    pipelineDesc(&c, c.psColor, CF, DF, &noColor, &dsDecr, "stencilDecr", 0u, &batchDesc[0]);
    pipelineDesc(&c, c.psColor, CF, DF, &noColor, &dsReplace, "stencilRep", 0u, &batchDesc[1]);
    pipelineDesc(&c, c.psColor, CF, DF, &noColor, &dsIncr, "stencilIncr", 0u, &batchDesc[2]);
    pipelineDesc(&c, c.psColor, CF, DF, &opaque, &dsGequal, "depthGequal", 0u, &batchDesc[3]);
    pipelineDesc(&c, c.psColor, CF, DF, &opaque, &dsNone, "noVertexShader", 0u, &batchDesc[4]);
    batchDesc[4].vertex = (RhiShader){0};
    pipelineDesc(&c, c.psColor, CF, DF, &opaque, &dsEqual, "stencilEqual", 0u, &batchDesc[5]);
    pipelineDesc(&c, c.psColor, CF, DF, &maskRA, &dsNone, "maskRA", 0u, &batchDesc[6]);
    pipelineDesc(&c, c.psTex, CF, DF, &opaque, &dsNone, "tex", 0u, &batchDesc[7]);
    const uint32_t batchMade = rhi_create_pipelines(batchDesc, 8, batchPipe, &batch);
    rhi_test_log("%s: rhi_create_pipelines: %u of 8 on %u threads, %u waits\n", s_label, batchMade,
                 batch.threads, bw.calls);
    /* one compile at a time where the driver's compiler is not thread-safe
       (RhiLimits.serialPipelines, issue 188; ICO_VK_FAKE_SERIAL=1 on any
       Vulkan device): one thread, the batch made as anywhere */
    const char *serial = rhi_limits()->serialPipelines;
    const char *fakeSerial = getenv("ICO_VK_FAKE_SERIAL");
    if (rhi_backend() == RHI_BACKEND_VULKAN && fakeSerial != NULL && fakeSerial[0] == '1' &&
        serial == NULL) {
        rhi_test_log("FAIL ICO_VK_FAKE_SERIAL=1: RhiLimits.serialPipelines not set\n");
        failures++;
    }
    if (serial != NULL) {
        rhi_test_log("%s: pipelines one at a time (%s)\n", s_label, serial);
        if (batch.threads != 1) {
            rhi_test_log("FAIL rhi_create_pipelines: %u threads under the serial rule (%s)\n",
                         batch.threads, serial);
            failures++;
        }
    }
    if (batchMade != 7 || batchPipe[4].id != 0 || batch.threads < 1 ||
        batch.threads > RHI_PIPELINE_THREADS_MAX || bw.backwards || bw.last > 8) {
        rhi_test_log("FAIL rhi_create_pipelines: %u made, the failed one %u, %u threads, "
                     "finished went back %u times, last %u\n",
                     batchMade, batchPipe[4].id, batch.threads, bw.backwards, bw.last);
        failures++;
    }
    for (uint32_t i = 0; i < 8; i++) {
        for (uint32_t k = 0; k < i; k++) {
            if (batchPipe[i].id && batchPipe[i].id == batchPipe[k].id) {
                rhi_test_log("FAIL rhi_create_pipelines: pipelines %u and %u share id %u\n", k, i,
                             batchPipe[i].id);
                failures++;
            }
        }
        if (batchMs[i] < 0.0f || (i == 4 && batchMs[i] != 0.0f)) {
            rhi_test_log("FAIL rhi_create_pipelines: pipeline %u took %.3f ms\n", i,
                         (double)batchMs[i]);
            failures++;
        }
    }
    /* the same eight compiled while the caller goes on
     * (rhi_create_pipelines_begin, the renderer's background set): on
     * Vulkan the seven made and the failed one failed alone, on at most the
     * two threads asked for, ids of their own, destroyed again; the other
     * backends offer none (NULL, and an end of NULL is false) */
    {
        RhiPipeline bgPipe[8];
        float bgMs[8];
        uint32_t bgThreads = 0, bgMade = 0, polls = 0;
        RhiGpuProgress gp0, gp1;
        (void)rhi_gpu_progress(&gp0);
        RhiPipelineJobs *jobs = rhi_create_pipelines_begin(batchDesc, 8, 2, true);
        if (rhi_backend() != RHI_BACKEND_VULKAN) {
            if (jobs != NULL || rhi_create_pipelines_end(NULL, true, bgPipe, bgMs, &bgThreads)) {
                rhi_test_log("FAIL rhi_create_pipelines_begin: offered on %s\n", s_label);
                failures++;
            }
        } else if (jobs == NULL) {
            rhi_test_log("FAIL rhi_create_pipelines_begin: not offered on Vulkan\n");
            failures++;
        } else {
            if (serial != NULL) {
                /* a first-use creation on this thread while the background
                   compiles run: it waits for the lock, then is made */
                const RhiPipeline mid = rhi_create_pipeline(&batchDesc[0]);
                if (!mid.id) {
                    rhi_test_log("FAIL rhi_create_pipeline beside the background set under the "
                                 "serial rule: not made\n");
                    failures++;
                } else {
                    rhi_destroy_pipeline(mid);
                }
            }
            /* not waited: false while a compile goes on, then the end */
            while (!rhi_create_pipelines_end(jobs, false, bgPipe, bgMs, &bgThreads) &&
                   polls < 1000000u) {
                polls++;
            }
            if (polls >= 1000000u) {
                (void)rhi_create_pipelines_end(jobs, true, bgPipe, bgMs, &bgThreads);
            }
            for (uint32_t i = 0; i < 8; i++) {
                bgMade += bgPipe[i].id != 0;
                for (uint32_t k = 0; k < 8; k++) {
                    if (bgPipe[i].id && batchPipe[k].id == bgPipe[i].id) {
                        rhi_test_log("FAIL rhi_create_pipelines_end: pipeline %u has batch "
                                     "pipeline %u's id %u\n",
                                     i, k, bgPipe[i].id);
                        failures++;
                    }
                }
            }
            rhi_test_log("%s: rhi_create_pipelines_begin/end: %u of 8 on %u threads, %u polls\n",
                         s_label, bgMade, bgThreads, polls);
            /* the watchdog's heartbeat of the background compiles (rhi.h
               RhiGpuProgress): the eight returned (the failed one too),
               none left once they have */
            (void)rhi_gpu_progress(&gp1);
            if (gp1.bgPipesDone != gp0.bgPipesDone + 8u || gp1.bgPipesLeft != 0 ||
                gp0.bgPipesLeft != 0) {
                rhi_test_log("FAIL rhi_gpu_progress: the background compiles %u -> %u returned, "
                             "%u -> %u left (want 8 more returned, none left)\n",
                             gp0.bgPipesDone, gp1.bgPipesDone, gp0.bgPipesLeft, gp1.bgPipesLeft);
                failures++;
            }
            if (bgMade != 7 || bgPipe[4].id != 0 || bgThreads < 1 || bgThreads > 2 ||
                (serial != NULL && bgThreads != 1) || bgMs[4] != 0.0f) {
                rhi_test_log("FAIL rhi_create_pipelines_end: %u made, the failed one %u, %u "
                             "threads\n",
                             bgMade, bgPipe[4].id, bgThreads);
                failures++;
            }
            for (uint32_t i = 0; i < 8; i++) {
                if (bgPipe[i].id) {
                    rhi_destroy_pipeline(bgPipe[i]);
                }
            }
        }
    }
    RhiPipeline pDecr = batchPipe[0];
    RhiPipeline pReplace = batchPipe[1];
    RhiPipeline pIncr = batchPipe[2];
    RhiPipeline pDepth = batchPipe[3];
    RhiPipeline pEqual = batchPipe[5];
    RhiPipeline pMask = batchPipe[6];
    RhiPipeline pTex = batchPipe[7];
    RhiPipeline pUint =
        makePipeline(&c, c.psUint, RHI_FMT_RGBA8_UINT, RHI_FMT_UNKNOWN, &opaque, NULL, "uint");

    /* geometry: every quad of the frame, in one array */
    enum {
        Q_DUAL_COLOR,
        Q_DUAL_ALPHA,
        Q_DECR,
        Q_DECR_EQ,
        Q_REPLACE,
        Q_INCR,
        Q_INCR_EQ,
        Q_Z50,
        Q_Z25,
        Q_Z75,
        Q_Z75_EQ,
        Q_MASK,
        Q_UINT,
        Q_COUNT
    };

    Vtx verts[Q_COUNT * 6];
    cellQuad(&verts[Q_DUAL_COLOR * 6], 0, 0.0f, 255, 255, 0, 255);
    cellQuad(&verts[Q_DUAL_ALPHA * 6], 1, 0.0f, 128, 128, 128, 255);
    cellQuad(&verts[Q_DECR * 6], 2, 0.0f, 255, 0, 0, 255);
    cellQuad(&verts[Q_DECR_EQ * 6], 2, 0.0f, 0, 255, 0, 255);
    cellQuad(&verts[Q_REPLACE * 6], 3, 0.0f, 255, 0, 0, 255);
    cellQuad(&verts[Q_INCR * 6], 3, 0.0f, 255, 0, 0, 255);
    cellQuad(&verts[Q_INCR_EQ * 6], 3, 0.0f, 0, 0, 255, 255);
    cellQuad(&verts[Q_Z50 * 6], 4, 0.5f, 255, 0, 0, 255);
    cellQuad(&verts[Q_Z25 * 6], 4, 0.25f, 0, 0, 255, 255);
    cellQuad(&verts[Q_Z75 * 6], 4, 0.75f, 0, 255, 0, 255);
    cellQuad(&verts[Q_Z75_EQ * 6], 4, 0.75f, 255, 255, 0, 255);
    cellQuad(&verts[Q_MASK * 6], 5, 0.0f, 255, 255, 255, 255);
    quad(&verts[Q_UINT * 6], 0, 0, 2, 4, 4, 4, 0.0f, 0, 0, 0, 0); /* left half of 4x4 */
    /* cell 6 is indexed: four corners */
    Vtx texVerts[4];
    {
        Vtx q[6];
        cellQuad(q, 6, 0.0f, 255, 255, 255, 255);
        texVerts[0] = q[0]; /* top-left */
        texVerts[1] = q[1]; /* top-right */
        texVerts[2] = q[2]; /* bottom-left */
        texVerts[3] = q[5]; /* bottom-right */
    }
    static const uint16_t texIdx[6] = {0, 1, 2, 2, 1, 3};

    /* buffers: an upload ring holding vertices, indices, uniforms and
     * texel data; a device vertex buffer filled from it */
    const uint64_t offVerts = 0, offTexVerts = 4096, offIdx = 4096 + 512, offUbo = 8192;
    /* texel rows and offsets for buffer-to-texture copies follow the
     * backend's alignment (D3D12: pitch 256, offset 512) */
    const uint32_t pa = lim->copyRowPitchAlign ? lim->copyRowPitchAlign : 1u;
    const uint32_t oa = lim->copyOffsetAlign ? lim->copyOffsetAlign : 1u;
    const uint32_t pitchTex = (8u + pa - 1u) / pa * pa, pitchR8 = (4u + pa - 1u) / pa * pa;
    const uint64_t offTexels = 16384;
    const uint64_t offR8 = (offTexels + 2u * pitchTex + oa - 1u) / oa * oa;
    const uint64_t ringSize = (offR8 + 4u * pitchR8 + 32767u) / 32768u * 32768u;
    RhiBufferDesc rd = {ringSize,
                        RHI_BUF_VERTEX | RHI_BUF_INDEX | RHI_BUF_UNIFORM | RHI_BUF_COPY_SRC,
                        RHI_MEM_UPLOAD, "ring"};
    RhiBuffer ring = rhi_create_buffer(&rd);
    RhiBufferDesc vd = {sizeof(verts), RHI_BUF_VERTEX | RHI_BUF_COPY_DST, RHI_MEM_DEVICE, "verts"};
    RhiBuffer vbuf = rhi_create_buffer(&vd);
    uint8_t *map = rhi_map_buffer(ring);
    if (!ring.id || !vbuf.id || !map) {
        rhi_test_log("FAIL buffers\n");
        rhi_shutdown();
        return 1;
    }
    if (rhi_map_buffer(ring) != map) {
        rhi_test_log("FAIL rhi_map_buffer is not persistent\n");
        failures++;
    }

    /* textures */
    RhiTextureDesc td = {W, H, 1, CF, RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC, "scene", 0};
    RhiTexture scene = rhi_create_texture(&td);
    RhiTextureDesc dsd = {W, H, 1, DF, RHI_TEX_DEPTH_STENCIL | RHI_TEX_SAMPLED, "depth", 0};
    RhiTexture depth = rhi_create_texture(&dsd);
    RhiTextureDesc ud = {4, 4, 1, RHI_FMT_RGBA8_UINT, RHI_TEX_RENDER_TARGET, "uint", 0};
    RhiTexture utex = rhi_create_texture(&ud);
    RhiTextureDesc xd = {2, 2, 1, CF, RHI_TEX_SAMPLED | RHI_TEX_COPY_DST, "tex2x2", 0};
    RhiTexture tex = rhi_create_texture(&xd);
    RhiTextureDesc r8d = {4, 4, 1, RHI_FMT_R8_UNORM, RHI_TEX_COPY_SRC | RHI_TEX_COPY_DST, "r8", 0};
    RhiTexture r8a = rhi_create_texture(&r8d);
    RhiTexture r8b = rhi_create_texture(&r8d);
    /* OpenGL ES: a texture with levels uploaded every frame (level 0, level
       1 on the first frame alone) and copied from (its read), so its later
       uploads find it busy under ICO_GL_FAKE_TEX_BUSY=1 and owe level 1
       (gl_cmd.c gl_tex_rename; rhi_gles_tex_busy) */
    const bool esLevels = rhi_backend() == RHI_BACKEND_OPENGL_ES;
    RhiTextureDesc lvd = {
        2, 2, 2, CF, RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC | RHI_TEX_COPY_DST, "levels2x2", 0};
    RhiTextureDesc lcd = {2, 2, 1, CF, RHI_TEX_COPY_SRC | RHI_TEX_COPY_DST, "levels copy", 0};
    RhiTexture lev = esLevels ? rhi_create_texture(&lvd) : (RhiTexture){0};
    RhiTexture levCopy = esLevels ? rhi_create_texture(&lcd) : (RhiTexture){0};
    RhiSamplerDesc sd = {RHI_FILTER_NEAREST,
                         RHI_FILTER_NEAREST,
                         RHI_FILTER_NEAREST,
                         RHI_WRAP_CLAMP,
                         RHI_WRAP_CLAMP,
                         1.0f,
                         0.0f,
                         0.0f,
                         0.0f};
    RhiSampler smp = rhi_create_sampler(&sd);
    if (!scene.id || !depth.id || !utex.id || !tex.id || !r8a.id || !r8b.id || !smp.id) {
        rhi_test_log("FAIL textures\n");
        rhi_shutdown();
        return 1;
    }

    static const uint8_t texels[16] = {10, 20,  30,  40,  50,  60,  70,  80,
                                       90, 100, 110, 120, 130, 140, 150, 160};

    for (int frame = 0; frame < 3; frame++) {
        rhi_wait_frame();
        /* the ring is rewritten every frame, as rd_core would */
        memcpy(map + offVerts, verts, sizeof(verts));
        memcpy(map + offTexVerts, texVerts, sizeof(texVerts));
        memcpy(map + offIdx, texIdx, sizeof(texIdx));
        for (int row = 0; row < 2; row++) {
            memcpy(map + offTexels + (uint64_t)row * pitchTex, &texels[row * 8], 8);
        }
        for (int i = 0; i < 16; i++) {
            map[offR8 + (uint64_t)(i / 4) * pitchR8 + (uint64_t)(i % 4)] = (uint8_t)(i * 16 + 1);
        }
        const TestCB cbs[3] = {
            {{1.0f, 0.0f, 1.0f, 0.0f}, {0, 0, 0, 0}},
            {{0.0f, 0.0f, 0.0f, 0.5f}, {0, 0, 0, 0}},
            {{0.0f, 0.0f, 0.0f, 0.0f}, {7, 128, 250, 255}},
        };
        for (int i = 0; i < 3; i++) {
            memcpy(map + offUbo + (uint64_t)i * ua, &cbs[i], sizeof(TestCB));
        }
        RhiBinding b0 = {0};
        b0.slot = 0;
        b0.type = RHI_BIND_UNIFORM_BUFFER_DYNAMIC;
        b0.buffer = ring;
        b0.offset = offUbo;
        b0.size = sizeof(TestCB);
        RhiBindGroupDesc bd0 = {c.l0, &b0, 1};
        const RhiBindGroup g0 = rhi_create_bind_group(&bd0);
        const uint32_t cbOff[3] = {0, ua, 2 * ua};
        RhiBinding tb[2] = {{0}, {0}};
        tb[0].slot = 1;
        tb[0].type = RHI_BIND_SAMPLED_TEXTURE;
        tb[0].texture = tex;
        tb[1].slot = 1;
        tb[1].type = RHI_BIND_SAMPLER;
        tb[1].sampler = smp;
        RhiBindGroupDesc tbd = {c.l2, tb, 2};
        RhiBindGroup g2 = rhi_create_bind_group(&tbd);
        if (!g0.id || !g2.id) {
            rhi_test_log("FAIL bind groups\n");
            failures++;
            break;
        }

        RhiCommandList cl = rhi_begin_commands();
        if (!cl.id) {
            rhi_test_log("FAIL command list\n");
            failures++;
            break;
        }
        rhi_cmd_begin_label(cl, "upload");
        rhi_cmd_copy_buffer(cl, ring, offVerts, vbuf, 0, sizeof(verts));
        RhiTextureBarrier up[3] = {{tex, RHI_STATE_UNDEFINED, RHI_STATE_COPY_DST},
                                   {r8a, RHI_STATE_UNDEFINED, RHI_STATE_COPY_DST},
                                   {r8b, RHI_STATE_UNDEFINED, RHI_STATE_COPY_DST}};
        rhi_cmd_barrier(cl, up, 3);
        if (frame > 0 && rhi_backend() == RHI_BACKEND_OPENGL_ES) {
            /* OpenGL ES: the second row alone into the texture the frame
               before sampled (the same texels), so the upload into a busy
               texture copies the first row on the GPU (gl_cmd.c
               gl_tex_rename; rhi_gles_tex_busy) */
            rhi_cmd_copy_buffer_to_texture(cl, ring, offTexels + pitchTex, pitchTex, tex, 0,
                                           (RhiRect){0, 1, 2, 1});
        } else {
            rhi_cmd_copy_buffer_to_texture(cl, ring, offTexels, pitchTex, tex, 0,
                                           (RhiRect){0, 0, 2, 2});
        }
        rhi_cmd_copy_buffer_to_texture(cl, ring, offR8, pitchR8, r8a, 0, (RhiRect){0, 0, 4, 4});
        if (lev.id && levCopy.id) {
            rhi_cmd_copy_buffer_to_texture(cl, ring, offTexels, pitchTex, lev, 0,
                                           (RhiRect){0, 0, 2, 2});
            if (frame == 0) {
                rhi_cmd_copy_buffer_to_texture(cl, ring, offTexels, pitchTex, lev, 1,
                                               (RhiRect){0, 0, 1, 1});
            }
            rhi_cmd_copy_texture(cl, lev, (RhiRect){0, 0, 2, 2}, levCopy, 0, 0);
        }
        RhiTextureBarrier r8s = {r8a, RHI_STATE_COPY_DST, RHI_STATE_COPY_SRC};
        rhi_cmd_barrier(cl, &r8s, 1);
        /* full copy, then a 2x2 block from (2,2) over (0,0) */
        rhi_cmd_copy_texture(cl, r8a, (RhiRect){0, 0, 4, 4}, r8b, 0, 0);
        rhi_cmd_copy_texture(cl, r8a, (RhiRect){2, 2, 2, 2}, r8b, 0, 0);
        rhi_cmd_end_label(cl);

        RhiTextureBarrier pre[4] = {
            {tex, RHI_STATE_COPY_DST, RHI_STATE_SHADER_READ},
            {scene, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET},
            {depth, RHI_STATE_UNDEFINED, RHI_STATE_DEPTH_WRITE},
            {utex, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET},
        };
        rhi_cmd_barrier(cl, pre, 4);

        RhiRenderPassDesc rp = {0};
        rp.color[0] =
            (RhiColorAttachment){scene,
                                 RHI_LOAD_CLEAR,
                                 {64.0f / 255.0f, 64.0f / 255.0f, 64.0f / 255.0f, 64.0f / 255.0f},
                                 RHI_STORE_STORE,
                                 false,
                                 {0}};
        rp.colorCount = 1;
        rp.depth = (RhiDepthAttachment){.texture = depth,
                                        .depthLoad = RHI_LOAD_CLEAR,
                                        .stencilLoad = RHI_LOAD_CLEAR,
                                        .clearDepth = 0.0f,
                                        .clearStencil = 0,
                                        .readOnlyDepth = false,
                                        .stencilUntouched = false,
                                        .stencilDiscard = false,
                                        .store = RHI_STORE_STORE,
                                        .stencilStore = RHI_STORE_STORE,
                                        .readable = false};
        rp.width = W;
        rp.height = H;
        rhi_cmd_begin_label(cl, "scene");
        rhi_cmd_begin_render_pass(cl, &rp);
        rhi_cmd_set_vertex_buffer(cl, 0, vbuf, 0);

        if (dual) {
            rhi_cmd_set_pipeline(cl, pDualColor);
            rhi_cmd_set_bind_group_offsets(cl, 0, g0, &cbOff[0], 1);
            rhi_cmd_draw(cl, 6, Q_DUAL_COLOR * 6, 1);
            rhi_cmd_set_pipeline(cl, pDualAlpha);
            rhi_cmd_set_bind_group_offsets(cl, 0, g0, &cbOff[1], 1);
            rhi_cmd_draw(cl, 6, Q_DUAL_ALPHA * 6, 1);
        }

        rhi_cmd_set_pipeline(cl, pDecr);
        rhi_cmd_set_stencil_ref(cl, 0);
        rhi_cmd_draw(cl, 6, Q_DECR * 6, 1);
        rhi_cmd_set_pipeline(cl, pEqual);
        rhi_cmd_set_stencil_ref(cl, 255);
        rhi_cmd_draw(cl, 6, Q_DECR_EQ * 6, 1);

        rhi_cmd_set_pipeline(cl, pReplace);
        rhi_cmd_set_stencil_ref(cl, 255);
        rhi_cmd_draw(cl, 6, Q_REPLACE * 6, 1);
        rhi_cmd_set_pipeline(cl, pIncr);
        rhi_cmd_draw(cl, 6, Q_INCR * 6, 1);
        rhi_cmd_set_pipeline(cl, pEqual);
        rhi_cmd_set_stencil_ref(cl, 0);
        rhi_cmd_draw(cl, 6, Q_INCR_EQ * 6, 1);

        rhi_cmd_set_pipeline(cl, pDepth);
        rhi_cmd_draw(cl, 6, Q_Z50 * 6, 1);
        rhi_cmd_draw(cl, 6, Q_Z25 * 6, 1);
        rhi_cmd_draw(cl, 6, Q_Z75 * 6, 1);
        rhi_cmd_draw(cl, 6, Q_Z75_EQ * 6, 1);

        rhi_cmd_set_pipeline(cl, pMask);
        rhi_cmd_draw(cl, 6, Q_MASK * 6, 1);

        rhi_cmd_set_pipeline(cl, pTex);
        rhi_cmd_set_bind_group(cl, 2, g2);
        rhi_cmd_set_vertex_buffer(cl, 0, ring, offTexVerts);
        rhi_cmd_set_index_buffer(cl, ring, offIdx, false);
        rhi_cmd_draw_indexed(cl, 6, 0, 0, 1);
        rhi_cmd_end_render_pass(cl);
        rhi_cmd_end_label(cl);

        RhiRenderPassDesc up2 = {0};
        up2.color[0] = (RhiColorAttachment){
            utex, RHI_LOAD_CLEAR, {1.0f, 2.0f, 3.0f, 4.0f}, RHI_STORE_STORE, false, {0}};
        up2.colorCount = 1;
        up2.width = 4;
        up2.height = 4;
        rhi_cmd_begin_render_pass(cl, &up2);
        rhi_cmd_set_pipeline(cl, pUint);
        rhi_cmd_set_bind_group_offsets(cl, 0, g0, &cbOff[2], 1);
        rhi_cmd_set_vertex_buffer(cl, 0, vbuf, 0);
        rhi_cmd_draw(cl, 6, Q_UINT * 6, 1);
        rhi_cmd_end_render_pass(cl);

        RhiTextureBarrier post[4] = {
            {scene, RHI_STATE_RENDER_TARGET, RHI_STATE_COPY_SRC},
            {depth, RHI_STATE_DEPTH_WRITE, RHI_STATE_COPY_SRC},
            {utex, RHI_STATE_RENDER_TARGET, RHI_STATE_COPY_SRC},
            {r8b, RHI_STATE_COPY_DST, RHI_STATE_COPY_SRC},
        };
        rhi_cmd_barrier(cl, post, 4);
        rhi_end_commands(cl);
        rhi_submit(cl);

        /* --- checks --- */
        static uint8_t img[W * H * 4];
        uint32_t pitch = 0;
        if (!rhi_readback_texture(scene, RHI_ASPECT_COLOR, img, sizeof(img), &pitch) ||
            pitch != W * 4) {
            rhi_test_log("FAIL scene readback\n");
            failures++;
            break;
        }
        if (dual) {
            expectCell(img, pitch, 0, 255, 64, 0, 64, frame);
            expectCell(img, pitch, 1, 96, 96, 96, 64, frame);
        } else {
            expectCell(img, pitch, 0, 64, 64, 64, 64, frame);
            expectCell(img, pitch, 1, 64, 64, 64, 64, frame);
        }
        expectCell(img, pitch, 2, 0, 255, 0, 255, frame);
        expectCell(img, pitch, 3, 0, 0, 255, 255, frame);
        expectCell(img, pitch, 4, 255, 255, 0, 255, frame);
        expectCell(img, pitch, 5, 255, 64, 64, 255, frame);
        expectCell(img, pitch, 7, 64, 64, 64, 64, frame);
        for (int ty = 0; ty < 2; ty++) {
            for (int tx = 0; tx < 2; tx++) {
                const uint8_t *t = &texels[(ty * 2 + tx) * 4];
                for (int k = 0; k < 2; k++) {
                    int x = 2 * CELL + tx * 8 + 1 + k * 6, y = CELL + ty * 8 + 1 + k * 6;
                    expectRGBA(img, pitch, x, y, t[0], t[1], t[2], t[3], frame);
                }
            }
        }

        static float dep[W * H];
        if (!lim->depthReadback) {
            /* D24S8 gives no float depth; the readback must fail cleanly */
            if (rhi_readback_texture(depth, RHI_ASPECT_DEPTH, dep, sizeof(dep), &pitch)) {
                rhi_test_log("FAIL depth readback succeeded without depthReadback\n");
                failures++;
            }
        } else if (!rhi_readback_texture(depth, RHI_ASPECT_DEPTH, dep, sizeof(dep), &pitch) ||
                   pitch != W * 4) {
            rhi_test_log("FAIL depth readback\n");
            failures++;
            break;
        } else {
            for (int y = 0; y < H; y++) {
                for (int x = 0; x < W; x++) {
                    int cell = (y / CELL) * 4 + x / CELL;
                    float want = cell == 4 ? 0.75f : 0.0f;
                    if (dep[y * W + x] != want) {
                        rhi_test_log("FAIL frame %d depth (%d,%d) = %.9g, expected %.9g\n", frame,
                                     x, y, (double)dep[y * W + x], (double)want);
                        failures++;
                        y = H;
                        break;
                    }
                }
            }
        }

        uint8_t u[4 * 4 * 4];
        if (!rhi_readback_texture(utex, RHI_ASPECT_COLOR, u, sizeof(u), &pitch) || pitch != 16) {
            rhi_test_log("FAIL uint readback\n");
            failures++;
            break;
        }
        for (int y = 0; y < 4; y++) {
            for (int x = 0; x < 4; x++) {
                if (x < 2) {
                    expectRGBA(u, pitch, x, y, 7, 128, 250, 255, frame);
                } else {
                    expectRGBA(u, pitch, x, y, 1, 2, 3, 4, frame);
                }
            }
        }

        uint8_t lv[16];
        if (levCopy.id &&
            (!rhi_readback_texture(levCopy, RHI_ASPECT_COLOR, lv, sizeof(lv), &pitch) ||
             pitch != 8 || memcmp(lv, texels, sizeof(lv)) != 0)) {
            rhi_test_log("FAIL frame %d: the texture with levels' level 0 after its uploads\n",
                         frame);
            failures++;
        }
        uint8_t r8[16];
        if (!rhi_readback_texture(r8b, RHI_ASPECT_COLOR, r8, sizeof(r8), &pitch) || pitch != 4) {
            rhi_test_log("FAIL r8 readback\n");
            failures++;
            break;
        }
        for (int y = 0; y < 4; y++) {
            for (int x = 0; x < 4; x++) {
                int sx = x, sy = y;
                if (x < 2 && y < 2) {
                    sx += 2;
                    sy += 2;
                }
                uint8_t want = (uint8_t)((sy * 4 + sx) * 16 + 1);
                if (r8[y * 4 + x] != want) {
                    rhi_test_log("FAIL frame %d r8 (%d,%d) = %u, expected %u\n", frame, x, y,
                                 r8[y * 4 + x], want);
                    failures++;
                }
            }
        }
        if (failures) {
            break;
        }
    }

    if (!failures) {
        rhi_wait_frame();
        bcCell(&c);
    }
    if (!failures) {
        fillRuleCell(&c);
    }
    if (!failures) {
        threadSubmitCell(&c);
    }
    if (!failures) {
        threadRecordCell(&c);
    }
    if (!failures) {
        threadSlotsCell(&c);
    }
    if (!failures) {
        msaaCell(&c);
    }
    if (!failures) {
        dstReadCell(&c, RHI_DST_READ_STORAGE);
        dstReadCell(&c, RHI_DST_READ_ATTACHMENT);
    }
    if (!failures) {
        dynamicCell(&c);
    }
    if (!failures) {
        bindCacheCell(&c);
    }

    /* destroys are deferred; the frames in flight retire them */
    rhi_destroy_pipeline(pUint);
    rhi_destroy_texture(r8b);
    if (esLevels) {
        rhi_destroy_texture(lev);
        rhi_destroy_texture(levCopy);
    }
    rhi_destroy_buffer(vbuf);
    rhi_destroy_sampler(smp);
    rhi_destroy_shader(c.psUint);
    rhi_destroy_shader(c.psDepthResolve);
    rhi_destroy_shader(c.psRov);
    rhi_destroy_shader(c.psSubpass);
    rhi_wait_frame();
    rhi_wait_frame();
    rhi_wait_idle();
    rhi_shutdown();

    uint32_t verr = cfg->validationErrors ? cfg->validationErrors() : 0u;
    if (verr) {
        rhi_test_log("FAIL %u validation error(s)\n", verr);
        failures++;
    }
    if (failures) {
        rhi_test_log("%s: %d failure(s)\n", s_label, failures);
        return 1;
    }
    rhi_test_log("%s: all checks passed\n", s_label);
    return 0;
}
