/* rd_vfetch_rows.c: the rc bench's vertex fetch rows (rd_vfetch_rows.h says what and why). */
#include "rd_vfetch_rows.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/bench_plan.h" /* IcoBenchRun, IcoBenchResult: the ranking line */
#include "rd_cost_split.h"          /* rd__cost_split_lost: no row on a start after a lost one */
#include "rd_replay.h"
#include "rd_thread.h"   /* rd__stats_here: the pipelines made counted */
#include "shaders_gen.h" /* ico_find_shader */

static const struct {
    const char *name; /* under 96 bytes: RdBenchVariant.name */
    const char *vs, *ps;
    uint8_t blocks; /* the pipeline has the storage blocks' group */
    uint8_t attr;   /* 1 the three planes a vertex, 2 every word an instance */
    const char *what;
} k_rows[RD_VF_ROWS] = {
    [RD_VF_ATTR] = {"vfetch a: plain vertex attributes, no buffer or texture read (the floor)",
                    "vf_attr_vs", "vf_ps", 0, 1,
                    "the three planes as vertex attributes (3 x float4, 48 bytes a vertex), no "
                    "buffer or texture read in the vertex stage, indexed draws"},
    [RD_VF_GATHER] = {"vfetch b: storage-block gather of vu_main_vs's reads", "vf_gather_vs",
                      "vf_ps", 1, 0,
                      "the verdict word and the three planes from two storage blocks by the "
                      "vertex index, the six flat words on corner 0, indexed draws"},
    [RD_VF_BTEX] = {"vfetch c: the gather's record block through a buffer texture", "vf_btex_vs",
                    "vf_ps", 1, 0,
                    "b's reads with the record's block (vu_rec_buf) read through a buffer texture "
                    "(texelFetch on usamplerBuffer, ICO_RHI_GL_RECORD_TEX=1), indexed draws"},
    [RD_VF_INST] = {"vfetch d: per-instance attributes, the offset rebound a draw", "vf_inst_vs",
                    "vf_ps", 0, 2,
                    "every word of the triangle as 16 per-instance attributes (256 bytes, divisor "
                    "1, 3 vertices an instance), the vertex buffer's offset rebound before each "
                    "draw"},
    [RD_VF_DEAD] = {"vfetch e: storage blocks bound, their reads dead at run time", "vf_dead_vs",
                    "vf_ps", 1, 1,
                    "a's attributes with b's two storage blocks declared and bound, their reads "
                    "behind a uniform word that is 0, indexed draws"},
    [RD_VF_WIDE] = {"vfetch f: the gather with vu_main_vs's ten outputs", "vf_wide_vs",
                    "vf_wide_ps", 1, 0,
                    "b's reads with vu_main_vs's outputs (three noperspective, seven flat, all "
                    "highp; every one read by the pixel shader), indexed draws"},
};

/* the corners in the scene and the record's layout: the planes at plane * RD_VF_VERTS + t * 3 +
   corner, the flat words after them at RD_VF_FLAT0 + t * 6 + i */
#define RD_VF_VERTS (RD_VF_TRIS * 3u)
#define RD_VF_FLAT0 (RD_VF_VERTS * 3u)
#define RD_VF_REC_ELEMS (RD_VF_FLAT0 + RD_VF_TRIS * 6u)

static struct {
    int force;
    uint32_t said;    /* each row's line said this frame (bit k) */
    uint32_t drawnAt; /* the replay (g_rd.replayCounter + 1) the row drew in */
    bool refused;     /* the buffers or layouts could not be made (said once) */
    RhiBuffer ub, stream, rec, attr, inst, idx, rb;
    RhiBindGroupLayout lCb, lBlocks;
    RhiShader vs[RD_VF_ROWS], ps, psWide;
    RhiPipeline pipe[RD_VF_ROWS];
    RhiFormat pipeFmt[RD_VF_ROWS];
    RhiTexture col, dep;
    RhiState colState, depState;
    uint32_t w, h;
    /* the picture check: each row's hash once read, the copy in flight */
    uint64_t hash[RD_VF_ROWS];
    uint32_t hashed; /* bit k */
    uint32_t hashSaid;
    int pendRow;
    uint32_t pendSlot, pendReplay, pendW, pendH;
    uint32_t listed; /* the rows the host's ROWS takes while the variants are listed (bit k) */
} s_vf = {.force = -1, .pendRow = -1};

static uint32_t f2u(float f)
{
    uint32_t u;
    memcpy(&u, &f, sizeof(u));
    return u;
}

const char *rd__vf_name(int k)
{
    return k >= 0 && k < RD_VF_ROWS ? k_rows[k].name : "";
}

static bool recordTexAsked(void)
{
    const char *rt = getenv("ICO_RHI_GL_RECORD_TEX");
    return rt && strcmp(rt, "1") == 0;
}

bool rd__vf_offer(int k)
{
    if (!g_rd.hasDevice || rd__cost_split_lost() || k < 0 || k >= RD_VF_ROWS ||
        !((s_vf.listed >> k) & 1u)) {
        return false; /* not taken by ROWS: not listed, so it takes none of the bench's slots */
    }
    RdTargetRec *sc = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    if (!sc || !sc->color.id || !ico_find_shader(k_rows[k].vs) || !ico_find_shader(k_rows[k].ps)) {
        return false;
    }
    if (k == RD_VF_BTEX) {
        /* the buffer texture is OpenGL ES's form of the start's switch */
        return rhi_backend() == RHI_BACKEND_OPENGL_ES && recordTexAsked();
    }
    return true;
}

void rd__vf_plan(void)
{
    rd__vf_force(-1);
    s_vf.said = 0;
    s_vf.hashed = 0;
    s_vf.hashSaid = 0;
}

void rd__vf_force(int k)
{
    s_vf.force = k >= 0 && k < RD_VF_ROWS ? k : -1;
    s_vf.drawnAt = 0;
}

int rd__vf_forced(void)
{
    return s_vf.force;
}

bool rd__vf_due(int l)
{
    return s_vf.force >= 0 && l < 0 && s_vf.drawnAt != g_rd.replayCounter + 1u;
}

/* the row's line, once a frame */
static void said(int k, const char *what)
{
    if ((s_vf.said >> k) & 1u) {
        return;
    }
    s_vf.said |= 1u << k;
    rd__log("vfetch: %s: %s (the rc bench's row; replay %u; reported once a frame)", k_rows[k].name,
            what, g_rd.replayCounter);
}

/* ------------------------------------------------------------ the scene's words */

void rd__vf_tri_words(uint32_t t, uint32_t w[RD_VF_WORDS][4])
{
    const uint32_t q = t >> 1, cx = q % RD_VF_COLS, cy = q / RD_VF_COLS;
    const float x0 = (float)cx / (float)RD_VF_COLS, x1 = (float)(cx + 1u) / (float)RD_VF_COLS;
    const float y0 = (float)cy / (float)RD_VF_GRID_ROWS,
                y1 = (float)(cy + 1u) / (float)RD_VF_GRID_ROWS;
    /* even: (x0, y0) (x1, y0) (x0, y1); odd: (x1, y0) (x1, y1) (x0, y1) */
    const float xs[2][3] = {{x0, x1, x0}, {x1, x1, x0}};
    const float ys[2][3] = {{y0, y0, y1}, {y0, y1, y1}};
    const uint32_t odd = t & 1u;
    /* the verdict word: no flag (drawn), y to w words of the triangle */
    w[0][0] = 0u;
    w[0][1] = f2u(1.0f);
    w[0][2] = f2u(0.5f);
    w[0][3] = f2u((float)t / 65536.0f);
    for (uint32_t k = 0; k < 3u; k++) {
        uint32_t *p0 = w[1u + k * 3u], *p1 = w[2u + k * 3u], *p2 = w[3u + k * 3u];
        p0[0] = f2u(xs[odd][k]);
        p0[1] = f2u(ys[odd][k]);
        p0[2] = f2u(0.5f);
        p0[3] = f2u((float)((t * 37u + k * 11u) & 255u) / 255.0f);
        p1[0] = f2u((float)cx / (float)RD_VF_COLS);
        p1[1] = f2u((float)cy / (float)RD_VF_GRID_ROWS);
        p1[2] = f2u(0.25f + 0.125f * (float)k);
        p1[3] = f2u(0.75f);
        p2[0] = f2u(1.0f);
        p2[1] = f2u(0.5f);
        p2[2] = f2u(0.125f);
        p2[3] = f2u(0.375f + 0.0625f * (float)k);
    }
    for (uint32_t i = 0; i < 6u; i++) {
        for (uint32_t c = 0; c < 4u; c++) {
            w[10u + i][c] =
                f2u(0.0625f * (float)(i + 1u) + (float)c / 64.0f + (float)(t & 63u) / 1024.0f);
        }
    }
}

uint64_t rd__vf_hash_words(const uint32_t *words, size_t n)
{
    uint64_t h = 1469598103934665603ull; /* FNV-1a, a 32-bit word a step */
    for (size_t i = 0; i < n; i++) {
        h ^= words[i];
        h *= 1099511628211ull;
    }
    return h;
}

bool rd__vf_hash_of(int k, uint64_t *hash)
{
    if (k < 0 || k >= RD_VF_ROWS || !((s_vf.hashed >> k) & 1u)) {
        return false;
    }
    *hash = s_vf.hash[k];
    return true;
}

/* an upload buffer of size bytes written by fill (persistently mapped, written once) */
static RhiBuffer upload(uint64_t size, uint32_t usage, const char *name)
{
    const RhiBuffer b = rhi_create_buffer(&(RhiBufferDesc){size, usage, RHI_MEM_UPLOAD, name});
    return b;
}

/* the buffers, the layouts and the uniform block (once a run); false: refused (said) */
static bool makeData(void)
{
    if (s_vf.ub.id) {
        return true;
    }
    if (s_vf.refused) {
        return false;
    }
    const uint64_t nt = RD_VF_TRIS;
    s_vf.ub = upload(256u, RHI_BUF_UNIFORM, "rd vfetch cb");
    s_vf.stream = upload(nt * 16u, RHI_BUF_STORAGE_READ, "rd vfetch verdict words");
    s_vf.rec = upload((uint64_t)RD_VF_REC_ELEMS * 16u, RHI_BUF_STORAGE_READ, "rd vfetch record");
    s_vf.attr = upload(nt * 4u * 48u, RHI_BUF_VERTEX, "rd vfetch vertex attributes");
    s_vf.inst = upload(nt * RD_VF_WORDS * 16u, RHI_BUF_VERTEX, "rd vfetch instance attributes");
    s_vf.idx = upload(nt * 3u * 4u, RHI_BUF_INDEX, "rd vfetch indices");

    enum { VS = 1u << RHI_STAGE_VERTEX, FS = 1u << RHI_STAGE_FRAGMENT };

    static const RhiBindSlot cb[1] = {{0, RHI_BIND_UNIFORM_BUFFER, VS | FS}};
    static const RhiBindSlot blocks[2] = {{0, RHI_BIND_STORAGE_BUFFER, VS},
                                          {4, RHI_BIND_STORAGE_BUFFER, VS}};
    s_vf.lCb = rhi_create_bind_group_layout(&(RhiBindGroupLayoutDesc){cb, 1, "rd vfetch cb"});
    s_vf.lBlocks =
        rhi_create_bind_group_layout(&(RhiBindGroupLayoutDesc){blocks, 2, "rd vfetch blocks"});
    uint32_t *u = s_vf.ub.id ? rhi_map_buffer(s_vf.ub) : NULL;
    uint32_t *st = s_vf.stream.id ? rhi_map_buffer(s_vf.stream) : NULL;
    uint32_t *rc = s_vf.rec.id ? rhi_map_buffer(s_vf.rec) : NULL;
    uint32_t *at = s_vf.attr.id ? rhi_map_buffer(s_vf.attr) : NULL;
    uint32_t *in = s_vf.inst.id ? rhi_map_buffer(s_vf.inst) : NULL;
    uint32_t *ix = s_vf.idx.id ? rhi_map_buffer(s_vf.idx) : NULL;
    if (!u || !st || !rc || !at || !in || !ix || !s_vf.lCb.id || !s_vf.lBlocks.id) {
        rd__log("vfetch: the rows' buffers or layouts could not be made (about %.1f MB): no row "
                "draws this run",
                (double)((nt * 16u + (uint64_t)RD_VF_REC_ELEMS * 16u + nt * 4u * 48u +
                          nt * RD_VF_WORDS * 16u + nt * 12u)) /
                    1048576.0);
        rd__vf_shutdown();
        s_vf.refused = true;
        return false;
    }
    memset(u, 0, 256u);
    u[0] = RD_VF_VERTS; /* vf_n.x: the planes' stride */
    u[1] = RD_VF_FLAT0; /* vf_n.y: the flat words' first element */
    u[2] = 0u;          /* vf_n.z: the dead row's gate, 0 */
    memset(at, 0, (size_t)(nt * 4u * 48u));
    for (uint32_t t = 0; t < RD_VF_TRIS; t++) {
        uint32_t w[RD_VF_WORDS][4];
        rd__vf_tri_words(t, w);
        memcpy(st + (size_t)t * 4u, w[0], 16u);
        for (uint32_t k = 0; k < 3u; k++) {
            const size_t v = (size_t)t * 3u + k;
            for (uint32_t p = 0; p < 3u; p++) {
                memcpy(rc + ((size_t)p * RD_VF_VERTS + v) * 4u, w[1u + k * 3u + p], 16u);
                memcpy(at + (((size_t)t * 4u + k) * 3u + p) * 4u, w[1u + k * 3u + p], 16u);
            }
            ix[(size_t)t * 3u + k] = t * 4u + k; /* vu_main_vs's vertex index: kick * 4 + corner */
        }
        for (uint32_t i = 0; i < 6u; i++) {
            memcpy(rc + ((size_t)RD_VF_FLAT0 + (size_t)t * 6u + i) * 4u, w[10u + i], 16u);
        }
        memcpy(in + (size_t)t * RD_VF_WORDS * 4u, w, sizeof(w));
    }
    return true;
}

/* the scratch target at SCENE's size (made again where it changed) and the readback */
static bool makeTargets(uint32_t w, uint32_t h)
{
    if (s_vf.col.id && s_vf.w == w && s_vf.h == h) {
        return true;
    }
    if (s_vf.col.id) {
        rhi_destroy_texture(s_vf.col);
        s_vf.col = (RhiTexture){0};
    }
    if (s_vf.dep.id) {
        rhi_destroy_texture(s_vf.dep);
        s_vf.dep = (RhiTexture){0};
    }
    if (s_vf.rb.id) {
        rhi_destroy_buffer(s_vf.rb); /* a copy in flight dropped with it */
        s_vf.rb = (RhiBuffer){0};
        s_vf.pendRow = -1;
    }
    s_vf.col = rhi_create_texture(&(RhiTextureDesc){w, h, 1, RHI_FMT_RGBA8_UNORM,
                                                    RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC,
                                                    "rd vfetch scratch", 0});
    s_vf.dep = rhi_create_texture(&(RhiTextureDesc){w, h, 1, RHI_FMT_D32F_S8, RHI_TEX_DEPTH_STENCIL,
                                                    "rd vfetch scratch depth", 0});
    s_vf.colState = s_vf.depState = RHI_STATE_UNDEFINED;
    s_vf.rb = rhi_create_buffer(&(RhiBufferDesc){(uint64_t)w * h * 4u,
                                                 RHI_BUF_COPY_DST | RHI_BUF_READBACK,
                                                 RHI_MEM_READBACK, "rd vfetch readback"});
    s_vf.w = w;
    s_vf.h = h;
    return s_vf.col.id && s_vf.dep.id;
}

/* row k's pipeline on RGBA8 (made at its first draw) */
static RhiPipeline rowPipe(int k)
{
    if (s_vf.pipe[k].id) {
        return s_vf.pipe[k];
    }
    if (!s_vf.vs[k].id) {
        s_vf.vs[k] = rd__make_shader(k_rows[k].vs);
    }
    const bool wide = k == RD_VF_WIDE;
    RhiShader *ps = wide ? &s_vf.psWide : &s_vf.ps;
    if (!ps->id) {
        *ps = rd__make_shader(k_rows[k].ps);
    }
    if (!s_vf.vs[k].id || !ps->id) {
        return (RhiPipeline){0};
    }
    const RhiBindGroupLayout layouts[2] = {s_vf.lCb, s_vf.lBlocks};
    RhiVertexBinding vb = {0, k_rows[k].attr == 2 ? RD_VF_WORDS * 16u : 48u, k_rows[k].attr == 2};
    RhiVertexAttr va[RD_VF_WORDS];
    const uint32_t na = k_rows[k].attr == 2 ? RD_VF_WORDS : k_rows[k].attr == 1 ? 3u : 0u;
    for (uint32_t i = 0; i < na; i++) {
        va[i] = (RhiVertexAttr){i, 0, RHI_VTX_F32x4, i * 16u};
    }
    RhiPipelineDesc d;
    memset(&d, 0, sizeof(d));
    d.vertex = s_vf.vs[k];
    d.fragment = *ps;
    d.layouts = layouts;
    d.layoutCount = k_rows[k].blocks ? 2u : 1u;
    d.vertexBindings = na ? &vb : NULL;
    d.vertexBindingCount = na ? 1u : 0u;
    d.vertexAttrs = na ? va : NULL;
    d.vertexAttrCount = na;
    d.topology = RHI_TOPO_TRIANGLE_LIST;
    d.cullNone = true;
    d.blend[0].srcColor = RHI_BF_ONE;
    d.blend[0].dstColor = RHI_BF_ZERO;
    d.blend[0].colorOp = RHI_BO_ADD;
    d.blend[0].srcAlpha = RHI_BF_ONE;
    d.blend[0].dstAlpha = RHI_BF_ZERO;
    d.blend[0].alphaOp = RHI_BO_ADD;
    d.blend[0].writeMask = 0xF;
    d.depthStencil.depthTest = true;
    d.depthStencil.depthWrite = true;
    d.depthStencil.depthCompare = RHI_CMP_GEQUAL;
    d.colorFormats[0] = RHI_FMT_RGBA8_UNORM;
    d.colorCount = 1;
    d.depthFormat = RHI_FMT_D32F_S8;
    d.debugName = k_rows[k].vs;
    rd__pipeline_note_begin(d.debugName);
    s_vf.pipe[k] = rhi_create_pipeline(&d);
    rd__pipeline_note_end();
    if (s_vf.pipe[k].id) {
        rd__stats_here()->pipelineCreates++;
    }
    return s_vf.pipe[k];
}

/* a copy read back whose frame slot came round: hashed for its row (said once) */
static void hashTake(void)
{
    if (s_vf.pendRow < 0 || rhi_frame_slot() != s_vf.pendSlot ||
        g_rd.replayCounter == s_vf.pendReplay) {
        return;
    }
    const int k = s_vf.pendRow;
    s_vf.pendRow = -1;
    const uint32_t *px = rhi_map_buffer(s_vf.rb);
    if (!px) {
        return;
    }
    const size_t n = (size_t)s_vf.pendW * s_vf.pendH;
    s_vf.hash[k] = rd__vf_hash_words(px, n);
    s_vf.hashed |= 1u << k;
    if (!((s_vf.hashSaid >> k) & 1u)) {
        s_vf.hashSaid |= 1u << k;
        /* the texels a triangle wrote (alpha 255; the clear's is 0): the grid covers them all */
        size_t drawn = 0;
        for (size_t i = 0; i < n; i++) {
            drawn += (px[i] >> 24) == 255u;
        }
        const bool haveA = (s_vf.hashed >> RD_VF_ATTR) & 1u;
        rd__log("vfetch: %s: picture: the scratch target's %ux%u hash %016llx, %zu of %zu texels "
                "drawn (%s)",
                k_rows[k].name, s_vf.pendW, s_vf.pendH, (unsigned long long)s_vf.hash[k], drawn, n,
                k == RD_VF_ATTR                         ? "row a's, the others' reference"
                : !haveA                                ? "row a's not read yet"
                : s_vf.hash[k] == s_vf.hash[RD_VF_ATTR] ? "the same as row a's"
                                                        : "DIFFERS from row a's");
    }
}

void rd__vf_draw(Replay *r)
{
    const int k = s_vf.force;
    if (k < 0) {
        return;
    }
    s_vf.drawnAt = g_rd.replayCounter + 1u;
    if (g_rdWin.first) {
        return; /* the pass window's replay */
    }
    hashTake();
    RdTargetRec *sc = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    if (!sc || !sc->color.id) {
        said(k, "no draw: no SCENE");
        return;
    }
    if (r->passOpen) {
        said(k, "no draw: a pass still open at the walk's end");
        return;
    }
    if (!makeData()) {
        said(k, "no draw: its buffers not made");
        return;
    }
    if (!makeTargets(sc->tw, sc->th)) {
        said(k, "no draw: its scratch target not made");
        return;
    }
    const RhiPipeline pipe = rowPipe(k);
    if (!pipe.id) {
        said(k, "no draw: its modules or pipeline not made");
        return;
    }
    const RhiCommandList cl = rd__replay_cl();
    rd__transition(cl, s_vf.col, &s_vf.colState, RHI_STATE_RENDER_TARGET);
    rd__transition(cl, s_vf.dep, &s_vf.depState, RHI_STATE_DEPTH_WRITE);
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = s_vf.col;
    p.color[0].load = RHI_LOAD_CLEAR;
    p.color[0].store = RHI_STORE_STORE;
    p.colorCount = 1;
    p.depth.texture = s_vf.dep;
    p.depth.depthLoad = RHI_LOAD_CLEAR;
    p.depth.stencilLoad = RHI_LOAD_CLEAR;
    p.depth.clearDepth = 0.0f;
    p.depth.store = RHI_STORE_STORE;
    p.depth.stencilStore = RHI_STORE_DONT_CARE;
    p.width = s_vf.w;
    p.height = s_vf.h;
    rhi_cmd_begin_render_pass(cl, &p);
    const RhiViewport vp = {0.0f, 0.0f, (float)s_vf.w, (float)s_vf.h, 0.0f, 1.0f};
    rhi_cmd_set_viewport(cl, &vp);
    const RhiRect full = {0, 0, s_vf.w, s_vf.h};
    rhi_cmd_set_scissor(cl, &full);
    rd__set_pipeline(cl, pipe, NULL); /* every state static */
    const RhiBinding cbB = {
        .slot = 0, .type = RHI_BIND_UNIFORM_BUFFER, .buffer = s_vf.ub, .offset = 0, .size = 256u};
    rhi_cmd_set_bind_group(cl, 0, rd__replay_bind_group(s_vf.lCb, &cbB, 1));
    if (k_rows[k].blocks) {
        const RhiBinding bb[2] = {{.slot = 0,
                                   .type = RHI_BIND_STORAGE_BUFFER,
                                   .buffer = s_vf.stream,
                                   .offset = 0,
                                   .size = (uint64_t)RD_VF_TRIS * 16u},
                                  {.slot = 4,
                                   .type = RHI_BIND_STORAGE_BUFFER,
                                   .buffer = s_vf.rec,
                                   .offset = 0,
                                   .size = (uint64_t)RD_VF_REC_ELEMS * 16u}};
        rhi_cmd_set_bind_group(cl, 1, rd__replay_bind_group(s_vf.lBlocks, bb, 2));
    }
    if (k_rows[k].attr == 2) {
        /* one instance a triangle: the draw's first triangle by the buffer's offset */
        for (uint32_t i = 0; i < RD_VF_DRAWS; i++) {
            rhi_cmd_set_vertex_buffer(cl, 0, s_vf.inst,
                                      (uint64_t)i * RD_VF_TRIS_DRAW * RD_VF_WORDS * 16u);
            rd__replay_draw(cl, 3, 0, RD_VF_TRIS_DRAW);
        }
    } else {
        if (k_rows[k].attr == 1) {
            rhi_cmd_set_vertex_buffer(cl, 0, s_vf.attr, 0);
        }
        rhi_cmd_set_index_buffer(cl, s_vf.idx, 0, true);
        for (uint32_t i = 0; i < RD_VF_DRAWS; i++) {
            rd__replay_draw_indexed(cl, RD_VF_TRIS_DRAW * 3u, i * RD_VF_TRIS_DRAW * 3u, 0, 1);
        }
    }
    rhi_cmd_end_render_pass(cl);
    rhi_cmd_set_scissor(cl, &r->sc);
    /* the picture check: one copy at a time, read when its slot comes round */
    const bool copy = !((s_vf.hashed >> k) & 1u) && s_vf.pendRow < 0 && s_vf.rb.id;
    if (copy) {
        rd__transition(cl, s_vf.col, &s_vf.colState, RHI_STATE_COPY_SRC);
        rhi_cmd_copy_texture_to_buffer(cl, s_vf.col, RHI_ASPECT_COLOR,
                                       (RhiRect){0, 0, s_vf.w, s_vf.h}, s_vf.rb, 0, s_vf.w * 4u);
        s_vf.pendRow = k;
        s_vf.pendSlot = rhi_frame_slot();
        s_vf.pendReplay = g_rd.replayCounter;
        s_vf.pendW = s_vf.w;
        s_vf.pendH = s_vf.h;
    }
    char what[512];
    snprintf(what, sizeof(what),
             "%s: %u draws of %u triangles (%u triangles, %u vertices submitted by construction; "
             "pipeline statistics not read) in a pass of its own after the walk on a %ux%u "
             "scratch target with a depth (both cleared and stored)",
             k_rows[k].what, RD_VF_DRAWS, RD_VF_TRIS_DRAW, RD_VF_TRIS, RD_VF_TRIS * 3u, s_vf.w,
             s_vf.h);
    said(k, what);
}

void rd__vf_shutdown(void)
{
    if (g_rd.hasDevice) {
        for (int k = 0; k < RD_VF_ROWS; k++) {
            if (s_vf.pipe[k].id) {
                rhi_destroy_pipeline(s_vf.pipe[k]);
            }
            if (s_vf.vs[k].id) {
                rhi_destroy_shader(s_vf.vs[k]);
            }
        }
        if (s_vf.ps.id) {
            rhi_destroy_shader(s_vf.ps);
        }
        if (s_vf.psWide.id) {
            rhi_destroy_shader(s_vf.psWide);
        }
        const RhiBuffer bufs[7] = {s_vf.ub,   s_vf.stream, s_vf.rec, s_vf.attr,
                                   s_vf.inst, s_vf.idx,    s_vf.rb};
        for (int i = 0; i < 7; i++) {
            if (bufs[i].id) {
                rhi_destroy_buffer(bufs[i]);
            }
        }
        if (s_vf.col.id) {
            rhi_destroy_texture(s_vf.col);
        }
        if (s_vf.dep.id) {
            rhi_destroy_texture(s_vf.dep);
        }
        if (s_vf.lCb.id) {
            rhi_destroy_bind_group_layout(s_vf.lCb);
        }
        if (s_vf.lBlocks.id) {
            rhi_destroy_bind_group_layout(s_vf.lBlocks);
        }
    }
    const bool refused = s_vf.refused;
    memset(&s_vf, 0, sizeof(s_vf));
    s_vf.force = -1;
    s_vf.pendRow = -1;
    s_vf.refused = refused;
}

/* ------------------------------------------------------------ the ranking line */

#define PUTS(...)                                                                                  \
    do {                                                                                           \
        if (at < size) {                                                                           \
            const int w_ = snprintf(out + at, size - at, __VA_ARGS__);                             \
            at = w_ > 0 ? at + (size_t)w_ : at;                                                    \
        }                                                                                          \
    } while (0)

int rd__vf_rank_line(char *out, size_t size, const IcoBenchRun *run, const IcoBenchResult *res)
{
    size_t at = 0;
    if (size) {
        out[0] = '\0';
    }
    int v[RD_VF_ROWS], row[RD_VF_ROWS], n = 0;
    bool stamps = true;
    for (int i = 1; i < run->nVariants && n < RD_VF_ROWS; i++) {
        for (int k = 0; k < RD_VF_ROWS; k++) {
            if (strcmp(run->info[i].name, k_rows[k].name) == 0 && res[i].ran > 0) {
                v[n] = i;
                row[n] = k;
                stamps = stamps && res[i].gpu.n > 0;
                n++;
            }
        }
    }
    if (n == 0) {
        return 0;
    }
    /* by GPU time a picture (the whole picture's stamps), else by picture time; least first */
    for (int i = 1; i < n; i++) {
        for (int j = i; j > 0; j--) {
            const double a = stamps ? res[v[j - 1]].gpu.median : res[v[j - 1]].pic.median;
            const double b = stamps ? res[v[j]].gpu.median : res[v[j]].pic.median;
            if (a <= b) {
                break;
            }
            const int tv = v[j], tr = row[j];
            v[j] = v[j - 1];
            row[j] = row[j - 1];
            v[j - 1] = tv;
            row[j - 1] = tr;
        }
    }
    int ia = -1;
    for (int i = 0; i < n; i++) {
        ia = row[i] == RD_VF_ATTR ? v[i] : ia;
    }
    PUTS("bench: frame %d | vfetch: the rows by %s a picture (median; the baseline %.2f ms), least "
         "first:",
         run->frame,
         stamps ? "GPU time (the whole picture's stamps)" : "picture time (no GPU stamps)",
         stamps ? res[0].gpu.median : res[0].pic.median);
    for (int i = 0; i < n; i++) {
        const IcoBenchResult *r = &res[v[i]];
        const double t = stamps ? r->gpu.median : r->pic.median;
        PUTS("%s %c %.2f ms (%+.2f over the baseline", i ? "," : "", k_rows[row[i]].name[7], t,
             t - (stamps ? res[0].gpu.median : res[0].pic.median));
        if (ia >= 0 && v[i] != ia) {
            const double ta = stamps ? res[ia].gpu.median : res[ia].pic.median;
            PUTS(", %+.2f over a", t - ta);
        }
        PUTS(")");
    }
    /* the picture check: each row's scratch picture against row a's */
    uint64_t ha = 0;
    const bool haveA = rd__vf_hash_of(RD_VF_ATTR, &ha);
    int same = 0, differ = 0, unread = 0;
    char bad[RD_VF_ROWS * 3 + 16] = "";
    for (int i = 0; i < n; i++) {
        uint64_t h = 0;
        if (!rd__vf_hash_of(row[i], &h) || !haveA) {
            unread++;
        } else if (h == ha) {
            same++;
        } else {
            const size_t l = strlen(bad);
            snprintf(bad + l, sizeof(bad) - l, "%s%c", differ ? " " : " (", k_rows[row[i]].name[7]);
            differ++;
        }
    }
    if (differ) {
        const size_t l = strlen(bad);
        snprintf(bad + l, sizeof(bad) - l, ")");
    }
    PUTS(" | pictures: %d the same as row a's, %d differing%s, %d not read | %u triangles, %u "
         "draws, %u vertices submitted a row (pipeline statistics not read)",
         same, differ, bad, unread, RD_VF_TRIS, RD_VF_DRAWS, RD_VF_TRIS * 3u);
    return (int)at;
}

void rd__vf_listed(uint32_t rows)
{
    s_vf.listed = rows;
}
