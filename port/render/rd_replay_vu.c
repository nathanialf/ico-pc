/* rd_replay_vu.c: the replay's VU draws (rd_replay.c's command walk calls
 * rd__replay_vu for RDC_MESH, RDC_SKINNED, RDC_GRID and RDC_PARTICLES):
 * the VU stream, VuCB and VuBoneCB a draw binds, their group, and the draw
 * calls under the planned passes; and the vertex and triangle pre-passes
 * before list 0 (rd__vu_prepass: each mesh and grid command's vertices and
 * triangles once, each particle command's sprites once, into the record the
 * main shaders read).  The replay's state and helpers are rd_replay.h's. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/region.h" /* ico_region: the June 2001 demo draws its own VU programs */
#include "rd_internal.h"
#include "rd_why_fake.h"
#include "rd_shape.h" /* the optional paths' draw shapes */
#include "rd_mesh.h"
#include "rd_onepass.h" /* the one-pass blend (issue 179) */
#include "rd_passring.h"
#include "rd_perf_hooks.h"
#include "rd_plain_ab.h"   /* the tests' plain path A/B */
#include "rd_native.h"     /* the tests' native draw */
#include "rd_plain_draw.h" /* the tests' plain draw */
#include "rd_plain_camera.h"
#include "rd_replay.h"
#include "rd_velocity.h"
#include "rd_vu_audit.h"
#include "rd_vu_compact.h"
#include "rd_vu_flat0.h"
#include "rd_vu_rec_early.h"
#include "rd_vu_record.h"
#include "rd_vu_rec_sink.h"
#include "rd_vu_skin_check.h"
#include "rd_vu_share.h"
#include "rd_ab_run.h"
#include "rd_vu_zero.h"
#include "rd_fastps.h"
#include "rd_nodiscard.h"
#include "rd_vis.h"       /* rd__vis_mesh_gs_proof: the twins' proof in front of the eye */
#include "rd_walk_cost.h" /* the pre-pass's parts and memo (the render CPU line) */
#include "shader_consts.h"
#include "vu1_ref.h" /* vu1ref_region_mirror: ICO_VU_MIRROR */

/* -------------------------------------------------------------- VU draws
 * RDC_MESH / RDC_SKINNED (rd_draw_vu_mesh), RDC_GRID (rd_draw_vu_grid) and
 * RDC_PARTICLES (rd_draw_vu_particles) through the vu_*.hlsl vertex shaders
 * and vu_ps, with the GS state of the replay state block at the command
 * (the material and register packets were decoded into state commands in
 * order with the meshes).  Static meshes: indexed triangle lists over the
 * mesh's stream and index list, copied into the ring once per replay.
 * Scissor batches (code 36) are two draws per batch: the triangles
 * SCISSOR_COMMON clips (ICO_VU_CUT_ONLY) with PRIM.ABE forced on, as the
 * fans' PRIM 0x5D has it, then the strip's own kicks (ICO_VU_KICK_ONLY);
 * where the blend form and the plans allow, the kicks under the cut's
 * pipeline with their pixels unblended (ICO_VU_FUSED: the fused pair,
 * vuFuseVerdict), so the draw merge joins the two. */

/* replay counter of s_zeroBones.  g_rd.replayCounter starts again at every
 * rd_init, so a context's replay N would take the block the last context's
 * replay N wrote: an offset into another ring, never written in this one
 * (garbage under OpenGL, whose ring is filled from the CPU) and maybe below
 * this replay's t5 base, where the draw merge's run that holds it is not
 * drawn at all (vuRunLost).  rd__vu_prepass_shutdown forgets it. */
static uint32_t s_zeroBonesFor;

static uint64_t s_zeroBones;

static uint64_t ringCopy(const void *data, uint64_t size, uint64_t align)
{
    uint64_t off = rd__ring_alloc(size ? size : 16, align);
    if (off != ~0ull && size) {
        memcpy(g_rd.ringMap[rd__ring_slot()] + off, data, size);
    }
    return off;
}

/* a uniform block (DrawCB, VuCB, VuBoneCB) into the ring, counted as one
   (RdPerfRecord.uploadUniformBytes) */
static uint64_t cbCopy(const void *data, uint64_t size, uint64_t align)
{
    const uint64_t off = ringCopy(data, size, align);
    if (off != ~0ull) {
        g_rdPerf.uploadUniformBytes += size;
    }
    return off;
}

/* the velocity pass (below, "The velocity pass"): the draw note vuDraw
 * makes for the command doVuDraw arms, and the pass, drawn once a replay
 * when the walk has left list 0 */
typedef struct VuIdx VuIdx;
static void vuVelNote(Replay *r, uint8_t vs, RhiBuffer streamBuf, uint64_t streamBufSize,
                      uint64_t streamOff, uint64_t streamSize, const IcoVuCB *vcb,
                      uint64_t bonesOff, const VuIdx *ix, uint32_t first, uint32_t count);
static void vuVelMaybe(Replay *r);
static void vuVelBegin(void);

/* the VU blocks' copies outside the ring this replay (rd_walk_cost.h): the
 * sources, the VuBoneCBs built, the merge's takes and the bytes their
 * VuCBs, VuBoneCBs and held draws were written outside the ring, against
 * the bytes the form through the stack wrote (a VuCB zeroed and copied a
 * source, a VuBoneCB zeroed, filled and copied, a held draw built and
 * copied a take) */
static struct {
    uint32_t sources, boneBlocks, takes;
    uint64_t bytes, bytesStack;
} s_cpy;

/* the zero-area cull (rd_vu_zero.h) of the command doVuDraw draws: armed
   when it is drawn through the record, with its pre-pass entry's lattice
   word (0: none) and the reason it has none */
/* the discard-free twins' proof that the command being drawn lies wholly in
   front of the eye (EYEBOX: rd__vis_mesh_gs_proof, set per command in
   doVuDraw before its vuDraw calls) */
static bool s_ndFront;
/* the one-pass blend's (rd_onepass.h rd_op_safe_draw): the prelit mesh
   draw proved wholly in front of the eye, whatever the twins' state */
static bool s_opFront;
static bool s_zeroArmed;
static uint32_t s_zeroWord;
static int s_zeroWhy;

/* ------------------------------------------------ the record's buffers
 * The vertex and triangle pre-passes (docs/port/RENDER.md, "The vertex and
 * triangle pre-passes"; rd__vu_prepass below) draw a record per vertex,
 * sprite and triangle into three RGBA32_UINT textures, ICO_VU_REC_W texels
 * a row, shared by the frame slots (each replay's two passes move them to
 * RENDER_TARGET and back to COPY_SRC twice), and copy them into the frame
 * slot's record buffer, the three planes one after the other, which the
 * main shaders and vu_ps read (group 1 slot 4, vu_common.hlsli
 * vu_rec_buf).  Both grow by powers of two from
 * RD_VU_REC_ROWS_MIN rows to RD_VU_REC_ROWS_MAX.  Every VU group binds
 * slot 4: the slot's record buffer, or s_recNull before there is one. */
#define RD_VU_REC_ROWS_MIN 16u
#define RD_VU_REC_ROWS_MAX 1024u

static RhiTexture s_recTex[ICO_VU_REC_PLANES];
static RhiState s_recTexState[ICO_VU_REC_PLANES];
static uint32_t s_recTexRows;
static RhiBuffer s_recBuf[RHI_FRAMES_IN_FLIGHT];
static uint32_t s_recBufRows[RHI_FRAMES_IN_FLIGHT];
static RhiBuffer s_recNull;
/* Under the stores and the compute dispatches (rd_vu_record.h;
 * rd__vu_record_buffered) there are no textures: the pre-pass's vertex or
 * compute shaders store into the slot's buffer, bound at u6 of group 1's
 * store layout (g_rdRec.layoutVuPre) while a record pass is open
 * (s_groupPre).  s_recRows: the record's rows in either mode (the
 * textures' under the targets).  s_recSink: the self-test's STALE
 * sabotage's buffer under the stores, the record's size, made on demand:
 * replays k > 0 store there, so the slot's buffer keeps an earlier
 * replay's record as the targets' left-out copies would leave it (never
 * the other slot's buffer, which the other slot's main shaders may read) */
static uint32_t s_recRows;
static RhiBuffer s_recSink;
static uint32_t s_recSinkRows;
static bool s_groupPre;
static RhiBuffer recStoreBuffer(void);
static void recDrawGap(void);

/* the bytes of a record buffer of rows rows (its three planes, and the
   index compaction's fourth where it may run: rd_vu_compact.h) */
static uint64_t recBytes(uint32_t rows)
{
    return (uint64_t)rows * ICO_VU_REC_W * (ICO_VU_REC_BYTES + (rd__vu_compact_plane() ? 16u : 0u));
}

/* the record buffer group 1 binds in this replay's frame slot, and its
 * bytes: the slot's record, else the 256-byte placeholder, else (it could
 * not be made: rd__vu_prepass_init said so) the slot's upload ring, which
 * no shader reads there while the slot has no record */
static RhiBuffer recBinding(uint64_t *bytes)
{
    if (s_recBuf[rd__ring_slot()].id) {
        *bytes = recBytes(s_recBufRows[rd__ring_slot()]);
        return s_recBuf[rd__ring_slot()];
    }
    *bytes = 256;
    return s_recNull.id ? s_recNull : g_rd.ring[rd__ring_slot()];
}

/* recEnsure's failures in a row: the second turns the pre-pass off */
static uint32_t s_recFails;
/* the start-up preparation (rd_vu_rec_early.h rd__vu_rec_presize): the
   rows it made (0 none), and whether recEnsure runs inside it (its line) */
static uint32_t s_recEarlyRows;
static bool s_recEarlyNow;

/* the record's textures and buffers (not s_recNull) */
static void recFree(void)
{
    for (uint32_t i = 0; i < ICO_VU_REC_PLANES; i++) {
        if (s_recTex[i].id) {
            rhi_destroy_texture(s_recTex[i]);
        }
        s_recTex[i] = (RhiTexture){0};
        s_recTexState[i] = RHI_STATE_UNDEFINED;
    }
    s_recTexRows = 0;
    s_recRows = 0;
    for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        if (s_recBuf[i].id) {
            rhi_destroy_buffer(s_recBuf[i]);
        }
        s_recBuf[i] = (RhiBuffer){0};
        s_recBufRows[i] = 0;
    }
    if (s_recSink.id) {
        rhi_destroy_buffer(s_recSink);
    }
    s_recSink = (RhiBuffer){0};
    s_recSinkRows = 0;
    s_recEarlyRows = 0;
}

/* The textures (the targets only) and every slot's buffer hold rows rows
 * (every slot's at once, so the replays after the one that grew them create
 * nothing); false when this replay's could not be made (it then draws the
 * old way).  Under the stores and the compute dispatches the buffers are
 * written by the shaders too (RHI_BUF_STORAGE_WRITE) */
static bool recEnsure(uint32_t rows)
{
    const bool buffered = rd__vu_record_buffered();
    if (!buffered && s_recTexRows < rows) {
        for (uint32_t i = 0; i < ICO_VU_REC_PLANES; i++) {
            if (s_recTex[i].id) {
                rhi_destroy_texture(s_recTex[i]);
            }
            s_recTex[i] = rhi_create_texture(
                &(RhiTextureDesc){ICO_VU_REC_W, rows, 1, RHI_FMT_RGBA32_UINT,
                                  RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC, "rd vu record", 0});
            s_recTexState[i] = RHI_STATE_UNDEFINED;
        }
        s_recTexRows = rows;
        for (uint32_t i = 0; i < ICO_VU_REC_PLANES; i++) {
            if (!s_recTex[i].id) {
                recFree();
                return false;
            }
        }
    }
    if (s_recRows < rows) {
        const uint32_t before = s_recRows;
        s_recRows = rows;
        /* made at start-up, or grown in play (past what start-up made) */
        char when[96] = "";
        if (s_recEarlyNow) {
            snprintf(when, sizeof(when), "; made at start-up, before play");
        } else if (before != 0u) {
            /* a record that existed grown (not the first, the self-test's
               16 rows): counted for the memory line and the attempt ledger */
            rd__vu_rec_grew();
        }
        if (!s_recEarlyNow && s_recEarlyRows != 0u) {
            snprintf(when, sizeof(when), "; grown in play past the %u rows made at start-up",
                     s_recEarlyRows);
        }
        rd__log("VU pre-pass: the record holds %u slots (%u rows, %llu KB a frame slot; %s%s)",
                rows * ICO_VU_REC_W, rows, (unsigned long long)(recBytes(rows) / 1024u),
                rd__vu_record_compute() ? "stored by compute dispatches"
                : buffered              ? "stored by the vertex shaders"
                                        : "3 render targets copied",
                when);
    }
    for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        if (s_recBufRows[i] >= rows) {
            continue;
        }
        if (s_recBuf[i].id) {
            rhi_destroy_buffer(s_recBuf[i]); /* deferred past the frames that read it */
        }
        /* the index compaction's fourth plane is the draws' index list and
           its counters are copied out (rd_vu_compact.h) */
        const uint32_t use =
            RHI_BUF_STORAGE_READ | RHI_BUF_COPY_DST |
            (buffered ? (uint32_t)RHI_BUF_STORAGE_WRITE : 0u) |
            (rd__vu_compact_plane() ? (uint32_t)(RHI_BUF_INDEX | RHI_BUF_COPY_SRC) : 0u) |
            /* the zero-area cull's checks copy slot A and the vertices out
               (rd_vu_zero.h) */
            (rd__vu_zero_copyable() ? (uint32_t)RHI_BUF_COPY_SRC : 0u);
        /* host-visible where the CPU writes the compaction's lists first
           (its Mali-G52 form, rd_vu_compact.h) */
        s_recBuf[i] = rhi_create_buffer(&(RhiBufferDesc){
            recBytes(rows), use, rd__vu_compact_host_record() ? RHI_MEM_UPLOAD : RHI_MEM_DEVICE,
            "rd vu record"});
        s_recBufRows[i] = s_recBuf[i].id ? rows : 0u;
    }
    return s_recBuf[rd__ring_slot()].id != 0;
}

void rd__vu_rec_usage_changed(void)
{
    /* destroyed past the frames that read them and made again now at the
       rows they held (the start-up preparation's included: play grows
       nothing for it) with the usage now asked (rd_vu_zero.h); a slot that
       cannot be made is made at the next replay's need */
    uint32_t rows = 0;
    for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        rows = s_recBufRows[i] > rows ? s_recBufRows[i] : rows;
        if (s_recBuf[i].id) {
            rhi_destroy_buffer(s_recBuf[i]);
        }
        s_recBuf[i] = (RhiBuffer){0};
        s_recBufRows[i] = 0;
    }
    if (rows != 0u) {
        (void)recEnsure(rows);
    }
}

/* ---------------------------------- the record made at start-up
 * rd_vu_rec_early.h: every slot's buffer (and the targets) at rows rows
 * before play, through recEnsure as a replay would grow them; a slot that
 * could not be made frees the record, so play grows it from nothing as
 * before (not counted in s_recFails: no pre-pass turned off by it) */
uint32_t rd__vu_rec_rows(void)
{
    return s_recRows;
}

uint32_t rd__vu_rec_rows_min(void)
{
    return RD_VU_REC_ROWS_MIN;
}

uint32_t rd__vu_rec_rows_max(void)
{
    return RD_VU_REC_ROWS_MAX;
}

uint64_t rd__vu_rec_row_bytes(void)
{
    return recBytes(1u) * (RHI_FRAMES_IN_FLIGHT + (rd__vu_record_buffered() ? 0u : 1u));
}

void rd__vu_rec_release(void)
{
    recFree(); /* the destroys deferred past the frames that read it */
}

bool rd__vu_rec_presize(uint32_t rows)
{
    if (rows < RD_VU_REC_ROWS_MIN || rows > RD_VU_REC_ROWS_MAX || (rows & (rows - 1u)) != 0u) {
        return false;
    }
    s_recEarlyNow = true;
    bool ok = recEnsure(rows);
    s_recEarlyNow = false;
    for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        ok = ok && s_recBufRows[i] >= rows;
    }
    if (!ok) {
        recFree();
        return false;
    }
    s_recEarlyRows = rows;
    return true;
}

/* t5's first byte in the slot's upload ring this replay (vu_ring: the
 * pre-pass's batches and the draw merge read their VuCB, VuBoneCB and
 * tables there): the ring's offset when the replay's VU work begins
 * (rd__vu_prepass, after the texture and mesh uploads), 256-aligned, so a
 * ring that a frame's texture uploads grew past the device's largest
 * storage range still binds every block the VU draws put after it */
static uint64_t s_ringBase;

/* The bytes of the slot's upload ring t5 binds: the ring from s_ringBase,
 * to the device's largest storage range (16-byte elements) */
static uint64_t ringRange(void)
{
    const uint64_t cap = g_rd.ringCap[rd__ring_slot()];
    uint64_t range = cap > s_ringBase ? cap - s_ringBase : 0u;
    const uint64_t maxRange = rhi_limits()->maxStorageRange;
    if (maxRange && range > maxRange) {
        range = maxRange;
    }
    return range & ~(uint64_t)15u;
}

/* a block of size bytes at ring offset off as t5 reads it: its first
 * float4 from s_ringBase; false when t5 does not hold it whole */
static bool ringIndex(uint64_t off, uint64_t size, uint32_t *out)
{
    if (off == ~0ull || off < s_ringBase || off - s_ringBase + size > ringRange() ||
        (off - s_ringBase) / 16u > UINT32_MAX) {
        return false;
    }
    *out = (uint32_t)((off - s_ringBase) / 16u);
    return true;
}

bool rd__vu_ring_index(uint64_t off, uint64_t size, uint32_t *out)
{
    return ringIndex(off, size, out);
}

/* The VU layout's group binds the stream's whole buffer (the
 * mesh arena chunk or the ring) at t0, the ring at offset 0 for the
 * three dynamic uniforms, the slot's record buffer at t4 and the ring
 * again at t5 (from s_ringBase, ringRange), so it is made once per stream
 * buffer and replay;
 * a draw selects its stream through VuCB's vu_draw.x (the qword index of
 * its first batch, vu_common.hlsli) and its blocks through the bind-time
 * offsets.  A stream whose end lies past the device's largest storage range
 * gets a group of its own bound at its offset, vu_draw.x 0. */
/* every arena chunk and the ring, twice: the draws' groups and the record
   passes' under the stores (VuEntry.pre) */
#define RD_VU_GROUPS (2 * (RD_MESH_CHUNKS + 2))

typedef struct VuEntry {
    uint32_t epoch, buffer, rec, ring;
    bool pre; /* group 1's store layout (s_groupPre), rec the buffer written */
    uint64_t range, base;
    RhiBindGroup group;
} VuEntry;

static VuEntry s_vuGroups[RD_VU_GROUPS];

static RhiBindGroup vuGroupMake(RhiBuffer streamBuf, uint64_t streamOff, uint64_t streamSize)
{
    RhiBinding b[6];
    memset(b, 0, sizeof(b));
    b[0].slot = 0;
    b[0].type = RHI_BIND_STORAGE_BUFFER;
    b[0].buffer = streamBuf; /* the mesh arena, or the ring */
    b[0].offset = streamOff;
    b[0].size = streamSize ? streamSize : 16;
    static const uint32_t slot[3] = {1, 2, 3};
    static const uint32_t size[3] = {sizeof(IcoDrawCB), sizeof(IcoVuCB), sizeof(IcoVuBoneCB)};
    for (int i = 0; i < 3; i++) {
        b[1 + i].slot = slot[i];
        b[1 + i].type = RHI_BIND_UNIFORM_BUFFER_DYNAMIC;
        b[1 + i].buffer = g_rd.ring[rd__ring_slot()];
        b[1 + i].offset = 0;
        b[1 + i].size = size[i];
    }
    if (s_groupPre) {
        /* a record pass under the stores or the compute dispatches
         * (vuRecPassBegin): group 1's store layout, the record written at
         * u6 (the slot's buffer, or the STALE sabotage's sink) and read
         * there by pass T's stages, no t4 */
        uint64_t recSize;
        (void)recBinding(&recSize);
        b[4].slot = 5;
        b[4].type = RHI_BIND_STORAGE_BUFFER;
        b[4].buffer = g_rd.ring[rd__ring_slot()];
        b[4].offset = s_ringBase;
        b[4].size = ringRange();
        b[5].slot = 6;
        b[5].type = RHI_BIND_STORAGE_BUFFER_RW;
        b[5].buffer = recStoreBuffer();
        b[5].offset = 0;
        b[5].size = recSize;
        return rd__replay_bind_group(g_rdRec.layoutVuPre, b, 6);
    }
    b[4].slot = 4;
    b[4].type = RHI_BIND_STORAGE_BUFFER;
    b[4].buffer = recBinding(&b[4].size);
    /* t5, the ring the pre-pass's batch modules and the draw merge's
     * builds read: the layout keeps the slot everywhere.  On Direct3D 11 a
     * bound storage range is rewritten up to the written mark at every
     * submit (d3d11_cmd.c, the SRV part's touch), so with neither reader
     * (the pre-pass or its batches off: [dev] vu_prepass = false,
     * vu_prepass_batch = false, its self-test; the merge off by [dev]
     * vu_merge = false or a merge module missing) the bind is skipped and a
     * submit writes only the bytes its draws stream (the slot reads zeros,
     * which no module then reads); with either on, or the cluster entries'
     * ring builds ([dev] vu_bones = ring, g_rd.vuBonesRing), those bytes are
     * what their builds read */
    if (!g_rd.vuPreBatch && !g_rd.vuMerge && !g_rd.vuBonesRing &&
        rhi_backend() == RHI_BACKEND_D3D11) {
        return rd__replay_bind_group(g_rd.layoutVu, b, 5);
    }
    b[5].slot = 5;
    b[5].type = RHI_BIND_STORAGE_BUFFER;
    b[5].buffer = g_rd.ring[rd__ring_slot()];
    b[5].offset = s_ringBase;
    b[5].size = ringRange();
    return rd__replay_bind_group(g_rd.layoutVu, b, 6);
}

/* The group for a stream at streamOff of streamBuf (bufSize bytes); *base
 * receives the stream's first qword in the bound range (vu_draw.x). */
static RhiBindGroup vuGroup(RhiBuffer streamBuf, uint64_t bufSize, uint64_t streamOff,
                            uint64_t streamSize, uint32_t *base)
{
    uint64_t range = bufSize;
    const uint64_t maxRange = rhi_limits()->maxStorageRange;
    if (maxRange && range > maxRange) {
        range = maxRange & ~(uint64_t)15u;
    }
    if (streamOff + (streamSize ? streamSize : 16) > range || (streamOff & 15u) ||
        streamOff / 16u > UINT32_MAX) {
        *base = 0;
        return vuGroupMake(streamBuf, streamOff, streamSize);
    }
    *base = (uint32_t)(streamOff / 16u);
    uint64_t recSize;
    const uint32_t rec = s_groupPre ? recStoreBuffer().id : recBinding(&recSize).id;
    VuEntry *free = NULL;
    for (int i = 0; i < RD_VU_GROUPS; i++) {
        VuEntry *e = &s_vuGroups[i];
        if (e->epoch == rd__replay_bind_epoch() && e->buffer == streamBuf.id && e->rec == rec &&
            e->pre == s_groupPre && e->ring == g_rd.ring[rd__ring_slot()].id && e->range == range &&
            e->base == s_ringBase) {
            return e->group;
        }
        if (!free && e->epoch != rd__replay_bind_epoch()) {
            free = e;
        }
    }
    const RhiBindGroup g = vuGroupMake(streamBuf, 0, range);
    if (g.id && free) {
        free->epoch = rd__replay_bind_epoch();
        free->buffer = streamBuf.id;
        free->rec = rec;
        free->pre = s_groupPre;
        free->ring = g_rd.ring[rd__ring_slot()].id;
        free->range = range;
        free->base = s_ringBase;
        free->group = g;
    }
    return g;
}

/* The VU vertex shader of a recorded (RdProg, code). */
static uint8_t vuVs(uint8_t prog, uint8_t code)
{
    switch (prog) {
    case RD_PROG_PRELIT:
        return RD_VS_VU_PRELIT;
    case RD_PROG_LIT:
        return RD_VS_VU_LIT;
    case RD_PROG_LIT_SPEC:
        return RD_VS_VU_LIT_SPEC;
    case RD_PROG_REFLECT:
        return RD_VS_VU_REFLECT;
    case RD_PROG_SKIN:
        return RD_VS_VU_SKIN;
    case RD_PROG_SKIN_SPEC:
        return code == 24 ? RD_VS_VU_SKIN_DEBUG : RD_VS_VU_SKIN_SPEC;
    case RD_PROG_GRID:
        return RD_VS_VU_GRID;
    case RD_PROG_GRID_LIT:
        return code == 24 ? RD_VS_VU_GRID_SPEC : RD_VS_VU_GRID_LIT;
    default:
        return RD_VS_VU_PARTICLE;
    }
}

/* The pass split (g_rd.passSplit, ICO_RD_PASS_SPLIT / [dev] pass_split;
 * off by default): after every N VU draws of a render pass the pass is
 * ended and begun again on the same targets, both loaded, as dstPassMode
 * begins a pass again (the scissor taken back), so a GPU that holds a
 * pass's draws in one job gets them in jobs of N.  Not a pass of the loss
 * bisect's window (g_rdWin.noCount).  Refused, logged once, in a pass the
 * split would change the picture or the exact blend of: a multisampled
 * one (the MSAA epoch), a storage pass, one the exact blend's attachment
 * read made readable, or inside a draw taking DATE through the stencil bit
 * (r->dateStNow: its bit lives in this pass only).  A pass readable for
 * DATE's stencil bit or the fog's local read alone is split: the pass
 * begun again is readable as before, and the next DATE draw takes the bit
 * again in it (rd__replay_date_take's per-pass rule). */
static uint32_t s_splitSerial, s_splitCount;
/* the As range of the VU command being drawn (doVuDraw), which its
 * vuDraw calls plan with (rd_alpha_plan.c) */
static RdAlphaRange s_vuAlpha = {0, 255};

static void passSplit(Replay *r)
{
    if (!r->passOpen) {
        return;
    }
    if (s_splitSerial != r->passSerial) {
        s_splitSerial = r->passSerial;
        s_splitCount = 0;
    }
    if (++s_splitCount < g_rd.passSplit) {
        return;
    }
    s_splitCount = 0;
    if (r->passStorage || (r->passReadable && rd__replay_exact_readable(r->passColor)) ||
        r->dateStNow || g_rd.passSamples > 1 || rd__replay_msaa_want() > 1u) {
        static bool logged; /* once a run */
        if (!logged) {
            logged = true;
            rd__log("pass split: not in a multisampled or storage pass, the exact blend's "
                    "readable one or a DATE draw through the stencil bit (those are drawn "
                    "whole)");
        }
        return;
    }
    const uint32_t cid = r->passColor, did = r->passDepth;
    RdTargetRec *c = rd__target_rec(cid);
    if (!c) {
        return;
    }
    const RhiRect sc = r->sc;
    g_rdWin.noCount = true;
    rd__replay_begin_pass(r, c, did ? rd__target_rec(did) : NULL, cid, did, RHI_LOAD_LOAD, NULL,
                          RHI_LOAD_LOAD, 0.0f, false);
    g_rdWin.noCount = false;
    r->sc = sc;
    rhi_cmd_set_scissor(rd__replay_cl(), &sc);
    s_splitSerial = r->passSerial;
}

/* The draw-merge count (RdPerfRecord vuMergeDraws, vuMergeRuns,
 * vuMergeBlocked; counting only, beside what the merge draws: vuMergeIn,
 * vuMergeGpu, vuMergeAlone).  The last VU draw's tuple: a draw equal to it
 * on every key, with the predicates a merged draw needs, could join its run
 * in one GPU draw.  A new pass, a draw of anything else between
 * (rd__stats_here()->draws moved past what the VU draws drew, s_mergeExpect) or a
 * draw that cannot merge ends the run. */
typedef struct VuMergeLast {
    bool valid;
    uint32_t replay, pass, pipe, g1, g2, frame, frameOff, color;
    /* its DrawCB's bytes, compared whole (a 64-bit FNV of its 144 bytes, one
     * byte a step, had cost 0.1 ms a replay of the walk on lavapipe) */
    IcoDrawCB cb;
    RhiRect sc;
} VuMergeLast;

static VuMergeLast s_mergeLast;

/* rd__stats_here()->draws as it stands when nothing but the VU draws of this file
 * drew since the last note (ownDraw keeps it in step) */
static uint32_t s_mergeExpect;

/* a GPU draw of the VU draws: counted, and in step for the note */
static void ownDraw(void)
{
    rd__stats_here()->draws++;
    s_mergeExpect++;
}

/* eligible: single planned pass, no DATE stencil, no destination read, not
 * skinned.  Called once a VU draw is drawn or held in the merge's run */
static void vuMergeNote(const Replay *r, bool eligible, uint32_t pipe, uint32_t g1, uint32_t g2,
                        const IcoDrawCB *cb)
{
    const int list = rd__replay_list();
    if (list < 0 || list >= RD_LIST_COUNT) {
        return;
    }
    VuMergeLast *l = &s_mergeLast;
    const uint32_t replay = g_rdPerf.replay, pass = r->passSerial;
    const uint32_t frame = r->frameBG.group.id, frameOff = r->frameBG.offset, color = r->st.color;
    const bool samePass = l->valid && l->replay == replay && l->pass == pass;
    /* nothing drawn between but the VU draws' own */
    const bool adjacent = samePass && rd__stats_here()->draws == s_mergeExpect;
    const bool sameCb = samePass && memcmp(&l->cb, cb, sizeof(*cb)) == 0;
    if (adjacent && eligible && l->pipe == pipe && l->g2 == g2 && l->g1 == g1 && sameCb &&
        l->frame == frame && l->frameOff == frameOff && l->color == color &&
        memcmp(&l->sc, &r->sc, sizeof(l->sc)) == 0) {
        g_rdPerf.vuMergeDraws[list]++;
    } else {
        g_rdPerf.vuMergeRuns[list]++;
        if (samePass) {
            uint32_t why = 4;
            if (l->pipe != pipe) {
                why = 0;
            } else if (l->g2 != g2 || l->g1 != g1) {
                why = 1;
            } else if (!sameCb) {
                why = 2;
            } else if (!eligible || !adjacent) {
                why = 3;
            }
            g_rdPerf.vuMergeBlocked[why]++;
        }
    }
    l->valid = eligible;
    l->replay = replay;
    l->pass = pass;
    l->pipe = pipe;
    l->g1 = g1;
    l->g2 = g2;
    l->frame = frame;
    l->frameOff = frameOff;
    l->color = color;
    memcpy(&l->cb, cb, sizeof(*cb));
    l->sc = r->sc;
    s_mergeExpect = rd__stats_here()->draws;
}

/* ------------------------------------------------------ the merge's run
 * docs/port/VU1_PROGRAMS.md, "The draw merge".  With g_rd.vuMerge a VU
 * draw of one planned pass, indexed, through a merge build (vsMerge), with
 * no DATE through the stencil bit, no destination read, outside the loss
 * bisect's window and the pass split, is held in the open run instead of
 * drawn (vuRunTake); code 36's cut and kick draws too, since the merge
 * builds read each draw's own VuCB (its ICO_VU_CUT_ONLY / KICK_ONLY /
 * FUSED flags) through the table: a cut (ABE forced on) and its kick share
 * a pipeline key where the state has ABE on or the pair is fused
 * (vuFuseVerdict).  The next
 * such draw joins it when it has the same pipeline key, group 1 (the
 * stream buffer), group 2 (the textures), DrawCB bytes, FrameCB, scissor,
 * pass and GPU timing effect, up to RD_VU_MERGE_MAX draws whose raised
 * index values stay within the device's (maxDrawIndexedIndexValue).
 * Anything else recorded draws the run first (rd__replay_vu_flush: the
 * replay's endPass and rd__replay_flush_run, the walk before every command
 * but the VU draws and the state, a change of the timing effect, the
 * list's end, a VU draw under DATE, any VU draw drawn alone).  The run is
 * one draw: a run of one its own list; a longer one its draws' index lists
 * copied into the ring one after the other, each but the first raised past
 * the values before it, and a table in the ring (vu_common.hlsli
 * vu_merge_entry) giving each draw's first raised value, VuCB, VuBoneCB
 * and raise, the merge builds reading each draw's VuCB through t5 by it.
 * The same triangles in the same order through the same words: the
 * picture is the same byte for byte.
 * Without dual-source blending (g_rd.noDual: Mali-G52 class phones) a lerp
 * or Cd*FIX + Cs draw is two passes (rd__expand_no_dual: a colour pass,
 * then an alpha pass writing As with blending off and no Z write); such a
 * draw is held too, its two passes' keys, pipelines and DrawCBs the run's
 * (vuMergePasses), and the run draws its colour pass over every draw's
 * triangles and then its alpha pass over the same list.  The same pixels:
 * no colour pass reads the stored alpha (those blends never read Ad), the
 * alpha passes write no Z, so with Z write off each alpha pass admits what
 * its colour pass did, and with Z write on (GEQUAL, GREATER's alpha pass
 * GEQUAL, ALWAYS) the alpha left is the last fragment's at the final depth
 * either way: what the two passes already give for one draw's triangles,
 * now for the run's (docs/port/VU1_PROGRAMS.md, "The draw merge without
 * dual-source blending"). */
#define RD_VU_MERGE_MAX 16u /* vu_common.hlsli VU_MERGE_MAX */

/* A VU draw's index list: the bound list (buf at off; id 0: not indexed),
 * the same values on the CPU (a mesh's RdMeshRec.index) or, cpu NULL, a
 * grid's shape (ICO_VU_INDEX(b * vpb + v, c) for v 2 .. vpb - 1 of each
 * batch b, doVuDraw) */
struct VuIdx {
    RhiBuffer buf;
    uint64_t off;
    const uint32_t *cpu;
    uint32_t gridBatches, gridVpb;
    /* the index compaction's list (rd_vu_compact.h): buf the slot's record
       buffer, off its fourth plane's lists, the draw's first index the
       call's at; its values raised by the call's raise (NULL: the list as
       above) */
    const RdVuCmpCall *cmp;
    /* the shared vertices' list (rd_vu_share.h): plain the same draw's
       original list, which vuDraw takes where the shared one may not be
       drawn (NULL: this is no shared list); saved the vertex invocations
       its values save */
    const VuIdx *plain;
    uint32_t saved;
};

typedef struct VuRunDraw {
    IcoVuCB vcb;
    uint64_t bonesOff;
    VuIdx ix;
    uint32_t first, count;
    uint32_t lo, hi; /* its values' range (vuRunRange) */
    bool ranged;
} VuRunDraw;

static struct {
    uint32_t n; /* the draws held; 0: no run */
    uint32_t replay, pass;
    int post;
    uint32_t np; /* its passes: 1, or 2 (a colour pass and its alpha pass) */
    RdPipeKeyInt key[2];
    RhiPipeline p[2];
    RhiBindGroup g1, g2;
    RdUniform frame;
    RhiRect sc;
    IcoDrawCB cb[2];
    uint64_t dOff[2];
    uint64_t top; /* the next draw's first raised value (two draws or more) */
    VuRunDraw d[RD_VU_MERGE_MAX];
} s_run;

/* the largest index value a draw may hold (never the restart value
 * 0xFFFFFFFF) */
static uint32_t maxIndexValue(void)
{
    const uint32_t m = rhi_limits()->maxDrawIndexedIndexValue;
    return m == 0u ? 0xFFFFFFu : (m < 0xFFFFFFFEu ? m : 0xFFFFFFFEu);
}

/* the span instrumentation's list or range (rd_core.c rd__span_*) of a
 * draw's index list */
static void vuSpanOf(const VuIdx *ix)
{
    if (ix->cmp) {
        rd__span_range(ix->cmp->lo + ix->cmp->raise, ix->cmp->hi + ix->cmp->raise);
    } else if (ix->cpu) {
        rd__span_idx(ix->cpu);
    } else if (ix->gridVpb >= 3u && ix->gridBatches > 0u) {
        rd__span_range(ICO_VU_INDEX(2u, 0u), ICO_VU_INDEX(ix->gridBatches * ix->gridVpb - 1u, 2u));
    } else {
        rd__span_idx(NULL);
    }
}

/* a held draw's lowest and highest index value */
static void vuRunRange(VuRunDraw *d)
{
    if (d->ranged) {
        return;
    }
    if (d->ix.cmp) {
        /* the compaction's values: raised by the plan (rd_vu_compact.h) */
        d->lo = d->ix.cmp->lo + d->ix.cmp->raise;
        d->hi = d->ix.cmp->hi + d->ix.cmp->raise;
    } else if (d->ix.cpu) {
        uint32_t lo = UINT32_MAX, hi = 0;
        const uint32_t *v = d->ix.cpu + d->first;
        for (uint32_t i = 0; i < d->count; i++) {
            lo = v[i] < lo ? v[i] : lo;
            hi = v[i] > hi ? v[i] : hi;
        }
        d->lo = lo;
        d->hi = hi;
    } else {
        d->lo = ICO_VU_INDEX(2u, 0u);
        d->hi = ICO_VU_INDEX(d->ix.gridBatches * d->ix.gridVpb - 1u, 2u);
    }
    d->ranged = true;
}

/* the tests' bounds audit of an indexed VU draw (rd_vu_audit.h): ib at
 * ibOff, indices [first, first + count), its values lo .. hi; plane: the
 * index compaction's list (the slot's record buffer, its fourth plane) */
static void vuAuditDraw(const Replay *r, RhiBuffer ib, uint64_t ibOff, uint32_t first,
                        uint32_t count, uint32_t lo, uint32_t hi, bool plane)
{
    if (!rd_vu_audit_on()) {
        return;
    }
    const uint32_t slot = rd__ring_slot();
    RdVuAuditDraw d;
    memset(&d, 0, sizeof(d));
    d.kind = plane                         ? RD_VU_AUDIT_DRAW_PLANE
             : ib.id == g_rd.ring[slot].id ? RD_VU_AUDIT_DRAW_RING
                                           : RD_VU_AUDIT_DRAW_OWN;
    d.first = first;
    d.count = count;
    d.lo = lo;
    d.hi = hi;
    d.ibOff = ibOff;
    d.maxValue = maxIndexValue();
    d.pass = r->passSerial;
    d.list = rd__passring_list_now();
    if (plane) {
        d.ibBytes = ib.id == s_recBuf[slot].id ? recBytes(s_recBufRows[slot]) : 0u;
        d.planeBytes = (uint64_t)s_recBufRows[slot] * ICO_VU_REC_W * 16u;
    }
    rd__vu_audit_draw(&d);
}

/* a held draw's index values raised by add, into out (its count) */
static void vuRunWrite(const VuRunDraw *d, uint32_t add, uint32_t *out)
{
    if (d->ix.cpu) {
        const uint32_t *v = d->ix.cpu + d->first;
        for (uint32_t i = 0; i < d->count; i++) {
            out[i] = v[i] + add;
        }
        return;
    }
    const uint32_t vpb = d->ix.gridVpb;
    uint32_t k = 0;
    for (uint32_t b = 0; b < d->ix.gridBatches; b++) {
        for (uint32_t v = 2; v < vpb && k < d->count; v++) {
            for (uint32_t c = 0; c < 3u && k < d->count; c++) {
                out[k++] = ICO_VU_INDEX(b * vpb + v, c) + add;
            }
        }
    }
}

/* a run that could not be drawn (the ring full or past t5; a pass ended
 * without drawing it, which every endPass prevents): logged once */
static void vuRunLost(uint32_t n, const char *why)
{
    /* the first 8, then every 100th: a run lost is draws missing from the
     * picture, which one line a process hid (the lost run of the OpenGL
     * twin of rd_native, a stale zero block below t5's base) */
    static uint32_t s_lost;
    s_lost++;
    if (s_lost <= 8u || s_lost % 100u == 0u) {
        rd__log("VU merge: a run of %u draws not drawn (%s; replay %u, %u runs so far)", n, why,
                g_rd.replayCounter, s_lost);
    }
}

static void plainFlush(Replay *r);

void rd__replay_vu_flush(Replay *r)
{
    plainFlush(r); /* the plain draws' run (rd_plain_draw.h), drawn in its place */
    vuVelMaybe(r); /* the walk past list 0: the velocity pass first */
    const uint32_t n = s_run.n;
    if (n == 0) {
        return;
    }
    s_run.n = 0;
    if (s_run.replay != g_rd.replayCounter || !r->passOpen || s_run.pass != r->passSerial) {
        vuRunLost(n, "its pass ended first");
        return;
    }
    const RhiCommandList cl = rd__replay_cl();
    const uint64_t ua = rhi_limits()->uniformAlign;
    /* the table: x the draw's first raised value (draw 0: the draws), y
     * its VuCB, z its VuBoneCB (float4 indices in t5), w its raise */
    uint32_t tab[RD_VU_MERGE_MAX][4];
    uint32_t tAt;
    const uint64_t tOff = rd__ring_alloc((uint64_t)n * 16u, 16);
    if (!ringIndex(tOff, (uint64_t)n * 16u, &tAt)) {
        vuRunLost(n, "the ring full or its table past t5");
        return;
    }
    uint64_t vOff0 = 0;
    uint32_t total = 0, next = 0;
    for (uint32_t k = 0; k < n; k++) {
        VuRunDraw *d = &s_run.d[k];
        d->vcb.mark[3] = tAt; /* vu_merge_head.w: IcoVuCB.mark's lane nothing else reads */
        const uint64_t vOff = cbCopy(&d->vcb, sizeof(d->vcb), ua);
        uint32_t vAt, bAt;
        if (!ringIndex(vOff, sizeof(IcoVuCB), &vAt) ||
            !ringIndex(d->bonesOff, sizeof(IcoVuBoneCB), &bAt)) {
            vuRunLost(n, "the ring full or a VuCB past t5");
            return;
        }
        if (k == 0) {
            vOff0 = vOff;
        }
        /* the index compaction's lists: their values raised by the plan,
           each draw's raise its own (rd_vu_compact.h) */
        uint32_t add = d->ix.cmp ? d->ix.cmp->raise : 0u;
        if (n > 1) {
            vuRunRange(d); /* every draw of a run of two or more was ranged (vuRunTake) */
            if (d->ix.cmp) {
                /* raised already, one range after the other (vuRunTake) */
                if (k > 0) {
                    tab[k][0] = d->lo;
                }
                next = d->hi + 1u;
            } else if (k == 0) {
                next = d->hi + 1u;
            } else {
                add = next - d->lo;
                tab[k][0] = next;
                next += d->hi - d->lo + 1u;
            }
        }
        tab[k][1] = vAt;
        tab[k][2] = bAt;
        tab[k][3] = add;
        total += d->count;
    }
    tab[0][0] = n;
    memcpy(g_rd.ringMap[rd__ring_slot()] + tOff, tab, (size_t)n * 16u);
    /* the index list: a run of one its own, a longer one the draws' lists
     * raised one after the other */
    const VuRunDraw *d0 = &s_run.d[0];
    RhiBuffer ib = d0->ix.buf;
    uint64_t ibOff = d0->ix.off;
    uint32_t first = d0->first, count = d0->count;
    if (n > 1 && d0->ix.cmp) {
        /* the index compaction's lists, one after the other in the record's
           fourth plane (vuRunTake): the run's list as it lies */
        count = total;
        rd__span_range(d0->lo, next - 1u);
        g_rdPerf.vuMergeIn += n;
        g_rdPerf.vuMergeGpu++;
    } else if (n > 1) {
        const uint64_t iOff = rd__ring_alloc((uint64_t)total * 4u, 16);
        if (iOff == ~0ull) {
            vuRunLost(n, "the ring full");
            return;
        }
        uint32_t *out = (uint32_t *)(g_rd.ringMap[rd__ring_slot()] + iOff);
        for (uint32_t k = 0, at = 0; k < n; k++) {
            vuRunWrite(&s_run.d[k], tab[k][3], out + at);
            at += s_run.d[k].count;
        }
        g_rdPerf.uploadStreamBytes += (uint64_t)total * 4u;
        ib = g_rd.ring[rd__ring_slot()];
        ibOff = iOff;
        first = 0;
        count = total;
        rd__span_range(d0->lo, next - 1u);
        g_rdPerf.vuMergeIn += n;
        g_rdPerf.vuMergeGpu++;
    } else {
        vuSpanOf(&d0->ix);
        g_rdPerf.vuMergeAlone++;
    }
    /* the run's scissor where the draw being bound set its own since (it
     * is set back after) */
    const RhiRect now = r->sc;
    const bool scMoved = memcmp(&now, &s_run.sc, sizeof(now)) != 0;
    if (scMoved) {
        rhi_cmd_set_scissor(cl, &s_run.sc);
    }
    if (d0->ix.cmp) {
        /* the optional paths' draw shapes (rd_shape.h): the draw the GPU
           gets, its values the plan's raised range (no list scanned) */
        if (n == 1) {
            vuRunRange(&s_run.d[0]);
        }
        rd__shape_cmp_draw(first, count, s_run.d[0].lo, n > 1 ? next - 1u : s_run.d[0].hi);
    }
    rhi_cmd_set_index_buffer(cl, ib, ibOff, true);
    if (rd_vu_audit_on()) {
        if (n == 1) {
            vuRunRange(&s_run.d[0]);
        }
        vuAuditDraw(r, ib, ibOff, first, count, s_run.d[0].lo, n > 1 ? next - 1u : s_run.d[0].hi,
                    d0->ix.cmp != NULL);
    }
    /* each pass over the whole list (two: the colour pass, then the alpha
       pass, without dual-source blending), counted as one draw as vuDraw
       counts the pair */
    for (uint32_t i = 0; i < s_run.np; i++) {
        /* b2 the first draw's VuCB (its mark[3] the table), b3 its VuBoneCB
           (the merge builds read neither else) */
        const uint32_t offs[3] = {(uint32_t)s_run.dOff[i], (uint32_t)vOff0, (uint32_t)d0->bonesOff};
        rd__set_pipeline(cl, s_run.p[i], &s_run.key[i]);
        rd__bind_uniform(cl, 0, s_run.frame);
        rhi_cmd_set_bind_group_offsets(cl, 1, s_run.g1, offs, 3);
        rhi_cmd_set_bind_group(cl, 2, s_run.g2);
        rd__replay_dst_bind(r, &s_run.key[i]); /* the attachment read's group 3 (rd_uber.c) */
        rd__span_draw(first, i ? 0 : count);
        rd__replay_draw_indexed(cl, count, first, 0, 1);
    }
    ownDraw();
    if (scMoved) {
        rhi_cmd_set_scissor(cl, &now);
    }
}

/* a held draw from its parts, not yet ranged */
static void vuRunHold(VuRunDraw *d, const IcoVuCB *vcb, uint64_t bonesOff, const VuIdx *ix,
                      uint32_t first, uint32_t count)
{
    d->vcb = *vcb;
    s_cpy.bytes += sizeof(*d); /* rd_walk_cost.h */
    d->bonesOff = bonesOff;
    d->ix = *ix;
    d->first = first;
    d->count = count;
    d->lo = d->hi = 0;
    d->ranged = false;
}

/* Holds a draw of np passes (1, or the no-dual pair: vuMergePasses) in the
 * open run, or (it does not join) draws the run and opens one with it;
 * false when it cannot be held (a DrawCB not in the ring): the caller draws
 * it alone */
static bool vuRunTake(Replay *r, uint32_t np, const RdPipeKeyInt *key, const RhiPipeline *p,
                      RhiBindGroup g1, RhiBindGroup g2, const IcoDrawCB *cb, const IcoVuCB *vcb,
                      uint64_t bonesOff, const VuIdx *ix, uint32_t first, uint32_t count)
{
    bool same = s_run.n && s_run.n < RD_VU_MERGE_MAX && s_run.replay == g_rd.replayCounter &&
                r->passOpen && s_run.pass == r->passSerial && s_run.post == r->perfPost &&
                s_run.np == np && s_run.g1.id == g1.id && s_run.g2.id == g2.id &&
                s_run.frame.group.id == r->frameBG.group.id &&
                s_run.frame.offset == r->frameBG.offset &&
                memcmp(&s_run.sc, &r->sc, sizeof(r->sc)) == 0;
    for (uint32_t i = 0; same && i < np; i++) {
        same = s_run.p[i].id == p[i].id && memcmp(&s_run.key[i], &key[i], sizeof(key[i])) == 0 &&
               memcmp(&s_run.cb[i], &cb[i], sizeof(cb[i])) == 0;
    }
    /* the index compaction's lists join only each other (rd_vu_compact.h) */
    same = same && (ix->cmp != NULL) == (s_run.d[0].ix.cmp != NULL);
    s_cpy.takes++;
    s_cpy.bytesStack += sizeof(VuRunDraw) * 2u; /* built on the stack, then copied */
    /* the draw built where the run holds it: its next slot (s_run.n is
       under RD_VU_MERGE_MAX here) when it may join, else the new run's
       first after the flush; a draw that may join but does not is copied
       from its slot to the first */
    uint32_t held = 0;
    if (same) {
        VuRunDraw *nd = &s_run.d[s_run.n];
        vuRunHold(nd, vcb, bonesOff, ix, first, count);
        /* raised past the run's values, within the device's */
        if (s_run.n == 1) {
            vuRunRange(&s_run.d[0]);
            s_run.top = (uint64_t)s_run.d[0].hi + 1u;
        }
        vuRunRange(nd);
        if (nd->ix.cmp) {
            /* raised by the plan already: joins where its list follows the
               run's in the plane and its values lie past the run's (the
               plan's order, which is the walk's) */
            const VuRunDraw *e = &s_run.d[s_run.n - 1u];
            if (nd->ix.buf.id == e->ix.buf.id && nd->ix.off == e->ix.off &&
                nd->first == e->first + e->count && (uint64_t)nd->lo >= s_run.top) {
                s_run.n++;
                s_run.top = (uint64_t)nd->hi + 1u;
                return true;
            }
        } else {
            const uint64_t last = s_run.top + (nd->hi - nd->lo);
            if (last <= maxIndexValue()) {
                s_run.n++;
                s_run.top = last + 1u;
                return true;
            }
        }
        held = s_run.n; /* the flush draws d[0 .. held) and leaves d[held] */
    }
    rd__replay_vu_flush(r);
    uint64_t dOff[2];
    for (uint32_t i = 0; i < np; i++) {
        dOff[i] = rd__draw_cb_offset(&cb[i]);
        if (dOff[i] == ~0ull) {
            return false;
        }
    }
    s_run.replay = g_rd.replayCounter;
    s_run.pass = r->passSerial;
    s_run.post = r->perfPost;
    s_run.np = np;
    for (uint32_t i = 0; i < np; i++) {
        s_run.key[i] = key[i];
        s_run.p[i] = p[i];
        s_run.cb[i] = cb[i];
        s_run.dOff[i] = dOff[i];
    }
    s_run.g1 = g1;
    s_run.g2 = g2;
    s_run.frame = r->frameBG;
    s_run.sc = r->sc;
    s_run.top = 0;
    if (held) {
        s_run.d[0] = s_run.d[held];
        s_cpy.bytes += sizeof(VuRunDraw);
    } else {
        vuRunHold(&s_run.d[0], vcb, bonesOff, ix, first, count);
    }
    s_run.n = 1;
    return true;
}

void rd__replay_vu_flush_post(Replay *r, int post)
{
    if (s_run.n && s_run.post != post) {
        rd__replay_vu_flush(r); /* the run's draw belongs to the effect before */
    }
}

/* a pass the draw merge may hold: no destination read, or the attachment
 * read under GS state as shader data (vuDraw) */
static bool vuMergeDst(const RdPipeKeyInt *k)
{
    return k->dst == RHI_DST_READ_NONE || (k->dst == RHI_DST_READ_ATTACHMENT && rd__uber_on());
}

/* The passes a merged draw may have (vuDraw, vuRunTake): one, or without
 * dual-source blending a lerp or Cd*FIX + Cs pass's two, its colour pass
 * and the alpha pass after it (rd__expand_no_dual, rd__no_dual_second);
 * else 0 (an alpha-test split, an exact blend's passes: drawn alone) */
static uint32_t vuMergePasses(const RdDrawPass *dp, int np)
{
    if (np == 1) {
        return 1u;
    }
    return np == 2 && rd__no_dual_second(dp, 1) ? 2u : 0u;
}

/* Without dual-source blending (g_rd.noDual) a cut's lerp or Cd*FIX + Cs
 * pass is planned as a colour pass (ICO_DF_NODUAL_FACTOR, the mask's RGB)
 * and, the mask with A, an alpha pass (rd__expand_no_dual): *one receives
 * the pass as planned before that split, for vuFuseVerdict's rules; false
 * when cut is not such a split, or its alpha pass's Z test is not the
 * colour pass's (GREATER with Z write, whose alpha pass takes GEQUAL: a
 * fragment at the stored Z writes its alpha there, which the kick's own
 * one pass does not, so that pair stays apart) */
static bool vuNoDualJoin(const RdDrawPass *cut, int nc, RdDrawPass *one)
{
    if (nc < 1 || nc > 2 || !(cut[0].flags & ICO_DF_NODUAL_FACTOR)) {
        return false;
    }
    if (nc == 2 && (!rd__no_dual_second(cut, 1) || cut[1].key.gs.ztst != cut[0].key.gs.ztst)) {
        return false;
    }
    *one = cut[0];
    one->flags &= ~(uint32_t)ICO_DF_NODUAL_FACTOR;
    if (nc == 2) {
        one->key.gs.colorMask |= cut[1].key.gs.colorMask;
    }
    return true;
}

/* The passes of a VU draw under state s (vuDraw): the screen planner's,
 * the alpha plan's under the command's As range (s_vuAlpha, doVuDraw), as
 * VU keys (vs, the program, vu_ps or vu_texa_ps, the clip plane, the twin
 * without the planes at a fractional scale), the exact blend's and the
 * two-pass blend's expansion; their count */
static int vuPlan(const Replay *r, const RdStateBlock *s, const DrawSetup *ds, uint8_t prog,
                  uint8_t vs, const IcoVuCB *vcb, RdDrawPass dp[8])
{
    RdDrawPass pl[2];
    int npl = rd__plan_screen_draw(s, RD_PRIM_TRIANGLES, RD_SPACE_WORLD, ds->tc->format,
                                   ds->depthFmt, pl);
    rd__plan_screen_draw_alpha(s, s_vuAlpha, pl, &npl); /* the command's As range (doVuDraw) */
    for (int i = 0; i < npl; i++) {
        /* the meshes' main shader serves every program (RD_PROG_PRELIT);
         * the sprites' keeps the particles' program */
        pl[i].key.gs.program = vs == RD_VS_VU_MAIN ? RD_PROG_PRELIT : prog;
        pl[i].key.vs = vs;
        /* the planner's sprite_texa_ps becomes vu_texa_ps */
        pl[i].key.fs = pl[i].key.fs == RD_FS_SPRITE_TEXA ? RD_FS_VU_TEXA : RD_FS_VU;
        if (vcb->batch[2] != 0u) {
            /* a clip plane (rd_chain.h): the pixels past it are discarded,
             * which the exact blend's storage path must know (rd_dst_read.c
             * passDiscards) */
            pl[i].flags |= ICO_DF_PLANE;
        }
        /* the pixel side at a fractional scale (rd_pixel_plan.c) */
        pl[i].key.fs = (uint8_t)rd__vu_pixel_fs((RdFsId)pl[i].key.fs, s, ds->tc, &pl[i]);
    }
    /* the exact blend's passes, two passes without dual-source blend */
    return rd__replay_expand_passes(r, pl, npl, dp);
}

/* ------------------------------------------------ the fused scissor pair
 * docs/port/VU1_PROGRAMS.md, "The fused scissor pair".  A code 36 batch is
 * two draws (doVuDraw): its cut fans (ICO_VU_CUT_ONLY) under the state with
 * PRIM.ABE forced on, then its kicks (ICO_VU_KICK_ONLY) under the state.
 * With the state's ABE off the two draws differ in the pipeline key's blend
 * and the draw merge cannot join them.  Fused, the kick draw takes the
 * cut's state and so its pipeline, DrawCB and key, with ICO_VU_FUSED: the
 * merge builds mark its triangles (VuVSOut.r.w, vu_common.hlsli
 * vu_fused_out) and vu_ps writes their pixels as gs_dual_out writes a PABE
 * pixel whose As has its MSB clear, c0 = Cs and c1 1.0 for the lerps or 0
 * for Cd*FIX + Cs (DF_C1_DST), so the blender stores Cs: what the kick's own
 * pipeline (blending off) stores.  The same triangles in the same order (a
 * batch's cuts, then its kicks; the merge keeps the draws' order), the same
 * colour, alpha, depth and stencil arithmetic: byte for byte the same.
 * Fused only where that holds, for the whole command (its state, target and
 * pass are the same for every batch): the draw merge on and both entries
 * (the draw's and the fallback's) with a merge build (BUILD); each state's
 * plan one pass (PASSES: no alpha-test split, dual-source blending) with
 * no destination read and no DATE through the stencil bit (DST); the
 * cut's blend a lerp or Cd*FIX + Cs (BLEND: the premultiplied adds and
 * subtracts and the Ad forms cannot drop Cd); the cut's pixel shader one
 * that reads a mark (PLANES): vu_ps and vu_texa_ps read r.w, their
 * no-planes twins at a fractional scale (rd_pixel_plan.c) the plane
 * distance's sign, which vu_fused_out sets to -1 on the kick's triangles
 * where the draw has no clip plane (a twin never draws one; ICO_DF_PLANE
 * on a twin's pass would keep the pair apart); the kick's plan the
 * cut's but for the blend (PLANS: the key's blend, the flags FIX_FACTOR,
 * PREMUL and C1_DST, the clamped FIX and dstWant, as the alpha plan's
 * blending off normalises them, rd_alpha_plan.c).
 * Under GS state as shader data (rd_uber.c) both draws go through the
 * attachment read's twin, blending off, with one key: the cut's DrawCB
 * holds its ALPHA register, the kick's own the register 0x00 (Cs,
 * RdDrawPass.csOnly), and nothing else of the two plans differs (the
 * blend's flags and the clamped FIX are dropped by the read's image,
 * rd_dst_read.c dstPass); the kick drawn under the cut's DrawCB has its
 * pixels' register 0x00 in the shader (vu_common.hlsli VU_RETURN under
 * ICO_DST_MODE 2: the mark as above), so its colour is Cs and its alpha,
 * mask, PABE and FBA the pixel's own, what the kick's own pass stores, for
 * every blend form: DST and BLEND do not apply, PLANS compares the kick's
 * plan with the cut's under csOnly */
enum { VU_FUSE_YES = -1, VU_FUSE_SAME = -2 }; /* else RD_VU_FUSE_*, the reason kept apart */

static bool vuPassEqual(const RdDrawPass *a, const RdDrawPass *b)
{
    return memcmp(&a->key, &b->key, sizeof(a->key)) == 0 && a->flags == b->flags &&
           a->modeZ == b->modeZ && a->aref == b->aref && a->fix == b->fix && a->fixGs == b->fixGs &&
           a->dstWant == b->dstWant && a->csOnly == b->csOnly;
}

/* the verdict on the command's pairs: VU_FUSE_YES fused, VU_FUSE_SAME the
 * two draws under one plan already (the state's ABE on, or the alpha plan's
 * blending off on the cut), else the reason they are kept apart.  fan: the
 * cut's state (ABE on); vs, progVs: the draw's entry and the fallback's */
static int vuFuseVerdict(const Replay *r, const RdStateBlock *fan, const DrawSetup *ds,
                         uint8_t prog, uint8_t vs, uint8_t progVs, const IcoVuCB *vcb)
{
    if (r->st.ds.abe) {
        return VU_FUSE_SAME;
    }
    if (!g_rd.vuFuse) {
        return RD_VU_FUSE_OFF;
    }
    if (!g_rd.vsMerge[vs].id || !g_rd.vsMerge[progVs].id) {
        return RD_VU_FUSE_BUILD;
    }
    /* the planners' counts as they were: the draws plan again (vuDraw) */
    const uint32_t onePass = g_rdPerf.alphaOnePass, opaque = g_rdPerf.alphaOpaque;
    const uint32_t noPlanes = g_rdPerf.vuNoPlanes;
    RdDrawPass cut[8], kick[8];
    const int nc = vuPlan(r, fan, ds, prog, vs, vcb, cut);
    const int nk = vuPlan(r, &r->st, ds, prog, vs, vcb, kick);
    g_rdPerf.alphaOnePass = onePass;
    g_rdPerf.alphaOpaque = opaque;
    g_rdPerf.vuNoPlanes = noPlanes;
    bool same = nc == nk;
    for (int i = 0; same && i < nc; i++) {
        same = vuPassEqual(&cut[i], &kick[i]);
    }
    if (same) {
        return VU_FUSE_SAME;
    }
    /* without dual-source blending: the cut's two passes as one
       (vuNoDualJoin); the kick then draws them too, its pixels' colour
       pass at factor 1.0 (or 0 for Cd*FIX + Cs) and its alpha pass's As:
       vu_common.hlsli vu_dual_out_f's fused argument */
    RdDrawPass joined;
    const bool split = vuNoDualJoin(cut, nc, &joined);
    if ((!split && nc != 1) || nk != 1) {
        return RD_VU_FUSE_PASSES;
    }
    const RdDrawPass *c0 = split ? &joined : &cut[0];
    const bool uber = !split && rd__uber_on() && c0->key.dst == RHI_DST_READ_ATTACHMENT &&
                      kick[0].key.dst == RHI_DST_READ_ATTACHMENT;
    if (r->dateStNow ||
        (!uber && (c0->key.dst != RHI_DST_READ_NONE || kick[0].key.dst != RHI_DST_READ_NONE))) {
        return RD_VU_FUSE_DST;
    }
    const RdBlendPath bp =
        c0->key.colorFmt == RHI_FMT_RGBA8_UINT ? RD_BP_NONE : rd__blend_path(c0->key.gs.blend);
    if (!uber && bp != RD_BP_LERP && bp != RD_BP_DST_FIX) {
        return RD_VU_FUSE_BLEND;
    }
    const uint8_t fs = c0->key.fs;
    const bool planes = fs == RD_FS_VU || fs == RD_FS_VU_TEXA;
    const bool twin = (fs == RD_FS_VU_NP || fs == RD_FS_VU_TEXA_NP) && !(c0->flags & ICO_DF_PLANE);
    if (!planes && !twin) {
        return RD_VU_FUSE_PLANES;
    }
    /* the cut's pass as the planner makes it with ABE off (rd_alpha_plan.c
     * rd__plan_screen_draw_alpha's normalisation) */
    RdDrawPass off = *c0;
    if (uber) {
        off.csOnly = 1; /* the kick's own pass: the register 0x00 */
    } else {
        off.key.gs.blend = RD_BLEND_COUNT;
        off.flags &= ~(uint32_t)(ICO_DF_FIX_FACTOR | ICO_DF_PREMUL | ICO_DF_C1_DST);
        off.fix = r->st.ds.blendFix;
        off.dstWant = 0;
    }
    if (!vuPassEqual(&off, &kick[0])) {
        return RD_VU_FUSE_PLANS;
    }
    if (split && rd__op_unfuse(cut, nc, kick, nk, s_vuAlpha.hi)) {
        /* the one-pass blend (rd_onepass.h): a pair that would fuse, its
           cut's pair in one pass, so not fused: the cut once and the kick
           once, each under its own state (the draws the fusion stands for) */
        return RD_VU_FUSE_PASSES;
    }
    return VU_FUSE_YES;
}

/* One VU draw call under the planned passes of state s.  vs: the vertex
 * shader, RD_VS_VU_MAIN or RD_VS_VU_PARTICLE_MAIN for a command the
 * pre-passes recorded (vu_main_vs's pipelines carry RD_PROG_PRELIT whatever
 * the program: rd_mesh.c enumerateVuDraws), else the program's own entry
 * progVs, which the draw also takes when the main shader's pipeline cannot
 * be made.  Both draw with vu_ps / vu_texa_ps (the planned passes' ids:
 * VuVSOut, the planes as flat varyings either way).  ix: its index list
 * (not indexed: buf 0), first and count in it (vertices when not indexed).
 * With the draw merge (g_rd.vuMerge) a draw that can merge is held in the
 * run (vuRunTake); any other draws the run first, then itself, a table of
 * one where a pass goes through a merge build. */
/* the index compaction's lists (rd_vu_compact.h): the slot's record
 * buffer, its plane's bytes, the fourth plane's first byte (the lists'
 * first value) */
static RhiBuffer cmpIndexBuffer(void)
{
    return s_recBuf[rd__ring_slot()];
}

static uint64_t cmpPlaneBytes(void)
{
    return (uint64_t)s_recBufRows[rd__ring_slot()] * ICO_VU_REC_W * 16u;
}

static uint64_t cmpIndexOffset(void)
{
    return 3u * cmpPlaneBytes();
}

/* ------------------------------------------------------ the plain draws' run
 * (rd_plain_draw.h): consecutive plain draws of one pass with the same
 * pipelines, DrawCBs, textures, FrameCB, scissor and timing effect, nothing
 * drawn between, are one indexed draw of their lists one after the other
 * (their values are places in t5, the same in every draw: no table, no
 * raise).  Each pass over the whole list, as the merge's run.  Its first
 * draw's VuCB and VuBoneCB are bound (plain_corner_vs reads neither).  Drawn
 * by rd__replay_vu_flush (the walk before any other command, a pass's end)
 * and before any other VU draw */
#define RD_PLAIN_RUN_PASSES 8

static struct {
    uint32_t n; /* the draws held; 0: none */
    uint32_t replay, pass, expect;
    int post, np;
    bool joins; /* its passes let a next draw join (vuMergePasses) */
    RdPipeKeyInt key[RD_PLAIN_RUN_PASSES];
    RhiPipeline p[RD_PLAIN_RUN_PASSES];
    uint64_t dOff[RD_PLAIN_RUN_PASSES];
    bool second[RD_PLAIN_RUN_PASSES]; /* a no-dual pair's second pass (not a draw of its own) */
    RdUniform frame;
    RhiBindGroup g1, g2;
    uint64_t vOff, bonesOff;
    RhiRect sc;
    uint64_t lOff; /* its list in the ring (the draws' lists one after the other) */
    uint32_t used;
} s_plainRun;

static void plainFlush(Replay *r)
{
    const uint32_t n = s_plainRun.n;
    if (n == 0u) {
        return;
    }
    s_plainRun.n = 0;
    if (s_plainRun.replay != g_rd.replayCounter || !r->passOpen ||
        s_plainRun.pass != r->passSerial || s_plainRun.used == 0u) {
        vuRunLost(n, "the plain draws' pass ended first");
        return;
    }
    const double tm0 = rd__now_ms();
    const uint64_t iOff = s_plainRun.lOff;
    const RhiCommandList cl = rd__replay_cl();
    const RhiRect now = r->sc;
    const bool scMoved = memcmp(&now, &s_plainRun.sc, sizeof(now)) != 0;
    if (scMoved) {
        rhi_cmd_set_scissor(cl, &s_plainRun.sc);
    }
    rhi_cmd_set_index_buffer(cl, g_rd.ring[rd__ring_slot()], iOff, true);
    rd__span_idx(NULL);
    for (int i = 0; i < s_plainRun.np; i++) {
        if (!s_plainRun.p[i].id) {
            continue;
        }
        const uint32_t offs[3] = {(uint32_t)s_plainRun.dOff[i], (uint32_t)s_plainRun.vOff,
                                  (uint32_t)s_plainRun.bonesOff};
        rd__set_pipeline(cl, s_plainRun.p[i], &s_plainRun.key[i]);
        rd__bind_uniform(cl, 0, s_plainRun.frame);
        rhi_cmd_set_bind_group_offsets(cl, 1, s_plainRun.g1, offs, 3);
        rhi_cmd_set_bind_group(cl, 2, s_plainRun.g2);
        rd__replay_dst_bind(r, &s_plainRun.key[i]);
        rd__span_draw(0, i ? 0 : s_plainRun.used);
        rd__replay_draw_indexed(cl, s_plainRun.used, 0, 0, 1);
        if (!s_plainRun.second[i]) {
            ownDraw();
        }
    }
    if (n > 1u) {
        g_rdPerf.vuMergeIn += n;
        g_rdPerf.vuMergeGpu++;
    }
    if (scMoved) {
        rhi_cmd_set_scissor(cl, &now);
    }
    s_plainRun.used = 0;
    rd__plain_note_ms(rd__now_ms() - tm0);
}

/* a plain draw of np passes (its DrawCBs from dp, its pipelines with
   plain_corner_vs, its list values[0 .. count)) joined to the open run, or
   the run drawn and one opened with it; a draw whose passes join nothing
   (vuMergePasses 0, a destination read, under DATE) is drawn at once */
static void plainHold(Replay *r, const RdDrawPass *dp, int np, RdPipeKeyInt *keys,
                      RhiPipeline *pipes, const DrawSetup *ds, RhiBindGroup g1, RhiBindGroup g2,
                      const IcoVuCB *vcb, uint64_t bonesOff, uint64_t lOff, uint32_t count,
                      uint32_t trisAsked, bool noteable)
{
    if (np > RD_PLAIN_RUN_PASSES || count == 0u) {
        return;
    }
    const double tm0 = rd__now_ms();
    RdPipeKeyInt key[RD_PLAIN_RUN_PASSES];
    RhiPipeline p[RD_PLAIN_RUN_PASSES];
    uint64_t dOff[RD_PLAIN_RUN_PASSES];
    IcoDrawCB cb0;
    bool joins = vuMergePasses(dp, np) == (uint32_t)np && !r->dateStNow && !g_rd.passSplit;
    for (int i = 0; i < np; i++) {
        key[i] = keys[i];
        p[i] = pipes[i];
        IcoDrawCB cb;
        rd__replay_fill_draw_cb(r, &dp[i], ds, &cb);
        rd__fps_pass(&key[i], &p[i], &cb, trisAsked);
        rd__replay_dst_pass_mode(r, &dp[i].key); /* a storage pass for a storage read */
        dOff[i] = rd__draw_cb_offset(&cb);       /* equal DrawCBs share one offset */
        if (i == 0) {
            cb0 = cb;
        }
        joins = joins && vuMergeDst(&key[i]) && dOff[i] != ~0ull;
        if (dp[i].key.gs.colorMask & 8) {
            r->writeSerial++;
        }
    }
    bool same = joins && s_plainRun.n != 0u && s_plainRun.joins &&
                s_plainRun.replay == g_rd.replayCounter && r->passOpen &&
                s_plainRun.pass == r->passSerial && s_plainRun.post == r->perfPost &&
                s_plainRun.np == np && s_plainRun.g2.id == g2.id &&
                s_plainRun.frame.group.id == r->frameBG.group.id &&
                s_plainRun.frame.offset == r->frameBG.offset &&
                memcmp(&s_plainRun.sc, &r->sc, sizeof(r->sc)) == 0 &&
                rd__stats_here()->draws == s_plainRun.expect &&
                lOff == s_plainRun.lOff + (uint64_t)s_plainRun.used * 4u; /* its list touches */
    for (int i = 0; same && i < np; i++) {
        same = s_plainRun.p[i].id == p[i].id &&
               memcmp(&s_plainRun.key[i], &key[i], sizeof(key[i])) == 0 &&
               s_plainRun.dOff[i] == dOff[i];
    }
    if (!same) {
        plainFlush(r);
        const uint64_t vOff = cbCopy(vcb, sizeof(*vcb), rhi_limits()->uniformAlign);
        if (vOff == ~0ull) {
            return;
        }
        s_plainRun.replay = g_rd.replayCounter;
        s_plainRun.pass = r->passSerial;
        s_plainRun.post = r->perfPost;
        s_plainRun.np = np;
        s_plainRun.joins = joins;
        for (int i = 0; i < np; i++) {
            s_plainRun.key[i] = key[i];
            s_plainRun.p[i] = p[i];
            s_plainRun.dOff[i] = dOff[i];
            s_plainRun.second[i] = rd__no_dual_second(dp, i);
        }
        s_plainRun.frame = r->frameBG;
        s_plainRun.g1 = g1;
        s_plainRun.g2 = g2;
        s_plainRun.vOff = vOff;
        s_plainRun.bonesOff = bonesOff;
        s_plainRun.sc = r->sc;
        s_plainRun.lOff = lOff;
        s_plainRun.used = 0;
    }
    s_plainRun.used += count;
    s_plainRun.n++;
    vuMergeNote(r, noteable, p[0].id, g1.id, g2.id, &cb0);
    s_plainRun.expect = rd__stats_here()->draws;
    rd__plain_note_ms(rd__now_ms() - tm0);
    if (!joins) {
        plainFlush(r);
    }
}

/* the plain draw's command (rd_plain_draw.h): the entry doVuDraw armed
   (NULL: none), and its evaluation (vuPlainCmd, after vuPrepassRun) */
typedef struct VuPre VuPre;
static const VuPre *s_plainArm;
static bool vuPlainCmd(const VuPre *e);

/* the plain draw held off: every start-up self-test's replays (the VU
   pre-pass's own and each attempt's: each tests its attempt against the
   record path, and the plain draw's corners are not the record's on every
   device; the plain path has its own check) */
static bool vuPlainHeld(void)
{
    return rd__vu_prepass_selftest_running() || rd__attempt_selftest_name() != NULL;
}

/* the native draw (rd_native.h) of the command doVuDraw draws: on for a
   prelit mesh command's draws (off for every other command, not counted),
   the command's verdict (-1 taken, else RD_NATIVE_NO_*), its list (the
   mesh's shared list or its list), the invocations the shared list's
   values save, whether the draw is a code 36 batch drawn once (joined), the
   mesh's name for the bisect's line, its vertex shader (RD_VS_VU_NATIVE, or
   _MARKS for the marks form: rd_native.h RD_NATIVE_FORM_MARKS); cut: a draw
   of the exact cut form (RD_NATIVE_FORM_CUT: code 36's cut or kick draw,
   the fused pair's kick taken too); uncut: a code 36 command proved uncut
   (RD_NATIVE_FORM_UNCUT: every corner at its GS position) */
static struct {
    bool on, joined, lit, cut, uncut;
    /* fusedOk: a fused pair's kick flag taken (the one fused draw and its
       count); only: the draw is drawn only if the native path takes it
       (vuDraw returns without drawing otherwise, taken false: the one fused
       draw's flags mean nothing to the reference's shaders) */
    bool fusedOk, only, taken;
    /* code 36's form of the draw (RD_NATIVE_C36_*: proved uncut, once
       within the gate, twice in the exact cut form; 0 another code) */
    uint8_t c36;
    /* left: the command was left out of the pre-pass (a refusal now is
       late); mesh: its mesh record (the late bit), NULL for a grid */
    bool left;
    RdMeshRec *rec;
    uint8_t vs, kind; /* kind: RD_NATIVE_KIND_* */
    int why;
    VuIdx ix;
    uint32_t saved;
    const char *mesh;
} s_nativeArm;

/* a grid's draw refused late (no mesh record to mark): every grid stays in
   the pre-pass from then on */
static bool s_gridLate;

/* the mesh programs the native draw takes (rd_native.h): normal_c and
   normal_l's three entries */
static bool vuNativeProg(uint8_t prog)
{
    return prog == RD_PROG_PRELIT || prog == RD_PROG_LIT || prog == RD_PROG_LIT_SPEC ||
           prog == RD_PROG_REFLECT || prog == RD_PROG_SKIN || prog == RD_PROG_SKIN_SPEC ||
           prog == RD_PROG_GRID || prog == RD_PROG_GRID_LIT;
}

/* a command the native draw asks for: a mesh command of normal_c or
   normal_l, a skinned one of cluster */
static bool vuNativeCmd(uint8_t type, uint8_t prog)
{
    const bool skin = prog == RD_PROG_SKIN || prog == RD_PROG_SKIN_SPEC;
    const bool grid = prog == RD_PROG_GRID || prog == RD_PROG_GRID_LIT;
    return vuNativeProg(prog) && (skin   ? type == RDC_SKINNED
                                  : grid ? type == RDC_GRID
                                         : type == RDC_MESH);
}

/* its kind (rd_native.h RD_NATIVE_KIND_*) */
static uint8_t vuNativeKind(uint8_t prog)
{
    return prog == RD_PROG_PRELIT                              ? RD_NATIVE_KIND_PRELIT
           : prog == RD_PROG_SKIN || prog == RD_PROG_SKIN_SPEC ? RD_NATIVE_KIND_SKIN
           : prog == RD_PROG_GRID || prog == RD_PROG_GRID_LIT  ? RD_NATIVE_KIND_GRID
                                                               : RD_NATIVE_KIND_LIT;
}

/* the native vertex shader of a program's form (the marks form or not) */
static uint8_t vuNativeVs(uint8_t prog, bool marks)
{
    if (prog == RD_PROG_PRELIT) {
        return marks ? RD_VS_VU_NATIVE_MARKS : RD_VS_VU_NATIVE;
    }
    if (prog == RD_PROG_SKIN || prog == RD_PROG_SKIN_SPEC) {
        return RD_VS_VU_NATIVE_SKIN; /* no marks the program reads */
    }
    if (prog == RD_PROG_GRID || prog == RD_PROG_GRID_LIT) {
        return RD_VS_VU_NATIVE_GRID; /* no mark bytes */
    }
    return marks ? RD_VS_VU_NATIVE_LIT_MARKS : RD_VS_VU_NATIVE_LIT;
}

/* the refusals that hold for every draw of the replay's moment (a code 36
   batch is drawn once only where none does) */
static int vuNativeHeld(void)
{
    /* the path's own start-up check (rd_native_selftest.c): its reference
       replay holds every native draw, its native replay draws them though
       a self-test runs; else held until that check passes, and held in
       every other self-test */
    const int self = rd__native_self();
    if (self == 1) {
        return RD_NATIVE_NO_SELFTEST;
    }
    if (self != 2 && rd__native_held()) {
        return RD_NATIVE_NO_HELD;
    }
    return self != 2 && vuPlainHeld()    ? RD_NATIVE_NO_SELFTEST
           : rd__pipeline_gathering()    ? RD_NATIVE_NO_GATHER
           : g_rdWin.first               ? RD_NATIVE_NO_WINDOW
           : g_rdSkinArm || g_rdSkinTwin ? RD_NATIVE_NO_SKIN
                                         : -1;
}

/* a draw of the armed command through the native path: each planned pass's
   key with vu_native_prelit_vs and its pixel shader's no-planes build (the
   discard-free twin's and the fast build's bits off: they read the planes)
   and its pipeline, into keys and pipes; false (counted by why, nothing
   changed) where the path keeps the reference, and under =count, which
   counts the draws it would take with the reference's own invocations
   (refInv).  The pipeline lookups are timed apart from the decisions (a
   first use makes the pipeline) */
static bool vuNativeTake(Replay *r, int np, RdPipeKeyInt *keys, RhiPipeline *pipes,
                         uint32_t drawFlags, uint32_t count, uint32_t refInv)
{
    const double t0 = rd__now_ms();
    double pipeMs = 0.0;
    int why = s_nativeArm.why;
    if (why < 0) {
        why = vuNativeHeld();
    }
    if (why < 0) {
        /* a fused pair's kick only in the exact cut form, whose vertex
           shader marks its kicked triangles' pixels unblended (the plane
           distance -1: vu_native_common.hlsli vu_native_cut_fate's caller) */
        const bool fusedOk = s_nativeArm.cut || s_nativeArm.uncut || s_nativeArm.fusedOk;
        why = (drawFlags & ICO_VU_FUSED) != 0u && !fusedOk ? RD_NATIVE_NO_FUSED
              : (drawFlags & ICO_VU_PROBE) != 0u           ? RD_NATIVE_NO_PROBE
                                                           : -1;
    }
    RdPipeKeyInt nk[8];
    RhiPipeline npp[8];
    const bool on = rd_native_draw_mode() == RD_NATIVE_DRAW_ON;
    for (int i = 0; why < 0 && i < np; i++) {
        nk[i] = keys[i];
        const uint8_t fs = rd__native_fs(nk[i].fs);
        if (fs == RD_NATIVE_FS_NONE || nk[i].dst == RHI_DST_READ_STORAGE) {
            why = RD_NATIVE_NO_PASS;
            break;
        }
        nk[i].vs = s_nativeArm.vs;
        /* one key for every mesh program (the native pipeline's description
           reads the vertex shader, not the program): the start-up set's */
        nk[i].gs.program = RD_PROG_PRELIT;
        nk[i].fs = fs;
        nk[i].gs.nodual = (uint8_t)(nk[i].gs.nodual & ~(RD_NODUAL_NODISCARD | RD_NODUAL_FAST));
        if (on) {
            const double p0 = rd__now_ms();
            npp[i] = rd__get_pipeline(&nk[i]);
            pipeMs += rd__now_ms() - p0;
            if (!npp[i].id) {
                why = RD_NATIVE_NO_PIPE;
            }
        }
    }
    rd__native_pipe_ms(pipeMs);
    const uint32_t tris = count / 3u;
    const uint32_t inv = count > s_nativeArm.saved ? count - s_nativeArm.saved : count;
    if (why < 0 && !on) {
        rd__native_counted(s_nativeArm.joined, tris, count, refInv);
        if (s_nativeArm.vs == RD_VS_VU_NATIVE_MARKS ||
            s_nativeArm.vs == RD_VS_VU_NATIVE_LIT_MARKS) {
            rd__native_marks(s_nativeArm.kind == RD_NATIVE_KIND_LIT, tris, count);
        }
        if (s_nativeArm.cut) {
            rd__native_cut_draw((drawFlags & ICO_VU_CUT_ONLY) != 0u, tris, count);
        }
        rd__native_c36_draw(s_nativeArm.c36, tris, count);
        rd__native_kind(s_nativeArm.kind, tris, refInv);
        rd__native_cpu(rd__now_ms() - t0 - pipeMs);
        return false;
    }
    if (why < 0 && !rd__native_take(r->passSerial, rd__replay_list(), s_nativeArm.mesh, tris,
                                    rd__vs_name(s_nativeArm.vs))) {
        why = RD_NATIVE_NO_MAX; /* counted by the take */
    } else if (why >= 0) {
        rd__native_refuse(why, s_nativeArm.kind, tris);
    }
    if (why >= 0 && on && s_nativeArm.left) {
        /* refused after its command left the pre-pass: drawn through the
           program's own entry now (counted); its mesh's commands stay in
           the pre-pass from the next replay */
        rd__native_late(why);
        if (s_nativeArm.rec != NULL) {
            s_nativeArm.rec->nativeLate = 1;
        } else {
            s_gridLate = true;
        }
    }
    if (why >= 0) {
        rd__native_cpu(rd__now_ms() - t0 - pipeMs);
        return false;
    }
    for (int i = 0; i < np; i++) {
        keys[i] = nk[i];
        pipes[i] = npp[i];
    }
    rd__native_drawn(s_nativeArm.joined, tris, count, inv, (uint32_t)sizeof(IcoVuCB));
    if (s_nativeArm.vs == RD_VS_VU_NATIVE_MARKS || s_nativeArm.vs == RD_VS_VU_NATIVE_LIT_MARKS) {
        rd__native_marks(s_nativeArm.kind == RD_NATIVE_KIND_LIT, tris, inv);
    }
    if (s_nativeArm.cut) {
        rd__native_cut_draw((drawFlags & ICO_VU_CUT_ONLY) != 0u, tris, inv);
    }
    rd__native_c36_draw(s_nativeArm.c36, tris, inv);
    rd__native_kind(s_nativeArm.kind, tris, inv);
    rd__native_cpu(rd__now_ms() - t0 - pipeMs);
    return true;
}

static void vuDraw(Replay *r, const RdStateBlock *s, const DrawSetup *ds, RhiBindGroup g2,
                   uint8_t prog, uint8_t vs, uint8_t progVs, RhiBuffer streamBuf,
                   uint64_t streamBufSize, uint64_t streamOff, uint64_t streamSize,
                   const IcoVuCB *vcb0, uint64_t bonesOff, const VuIdx *ix, uint32_t first,
                   uint32_t count, const RdVuCmpCall *cd)
{
    if (count == 0) {
        return;
    }
    g_rdPerf.vuDraws++;
    g_rdPerf.vuTris += count / 3u;
    vuVelNote(r, vs, streamBuf, streamBufSize, streamOff, streamSize, vcb0, bonesOff, ix, first,
              count); /* its velocity draw, when doVuDraw armed it */
    const bool indexed = ix->buf.id != 0;
    const bool recorded = vs == RD_VS_VU_MAIN || vs == RD_VS_VU_PARTICLE_MAIN;
    if (g_rd.vuPrepass && !recorded && (rd__vu_pre_vs(progVs) || progVs == RD_VS_VU_PARTICLE) &&
        !(s_nativeArm.on && s_nativeArm.why < 0)) {
        g_rdPerf.vuPreFallbacks++; /* a VU draw the pre-passes did not record */
    }
    /* one group per stream buffer; the stream's place in it
     * goes into vu_draw.x */
    IcoVuCB vcbAt = *vcb0;
    const IcoVuCB *vcb = &vcbAt;
    if (g_rdWin.first && g_rdWin.filter == 1) {
        /* the loss bisect's MASK_MARKS: every triangle drawn unmarked */
        memset(vcbAt.mark, 0, sizeof(vcbAt.mark));
    }
    const RhiBindGroup g1 =
        vuGroup(streamBuf, streamBufSize, streamOff, streamSize, &vcbAt.draw[0]);
    if (!g1.id) {
        return;
    }
    const uint64_t ua = rhi_limits()->uniformAlign;
    RdDrawPass dp[8];
    int np = vuPlan(r, s, ds, prog, vs, vcb, dp);
    /* a draw the native path will take keeps the two-pass plan (the
       one-pass blend's pairs were proven for the reference's pixel shaders,
       not the no-planes builds: review M3) */
    const bool nativeLikely = s_nativeArm.on && s_nativeArm.why < 0 &&
                              rd_native_draw_mode() == RD_NATIVE_DRAW_ON && vuNativeHeld() < 0;
    if (!g_rdSkinArm && !g_rdSkinTwin && !nativeLikely) {
        /* the one-pass blend (rd_onepass.h): a proven pair whose class is in
           use and whose pipeline is made drawn in one pass; not the skin
           check's draws (their twins read keys[0]) */
        rd__op_take(dp, &np, s_vuAlpha.hi, vcb->draw[2], count, prog == RD_PROG_PARTICLE,
                    s_opFront);
    }
    rd__perf_vu_draw(np == 2 && rd__no_dual_second(dp, 1),
                     np == 1 && (dp[0].flags & ICO_DF_NODUAL_FACTOR) != 0, count / 3u, np);
    for (int i = 0; i < np; i++) {
        if (dp[i].key.dst == RHI_DST_READ_STORAGE) {
            /* the _dstrov build writes depth before its shader runs, so a
             * pixel the side bands discard would leave its depth: the
             * PS2's drop (vu_common.hlsli VU_RULE_CLIP_BESIDE; the camera
             * rule discards nothing and stays) */
            vcbAt.draw[2] |= ICO_VU_NO_BESIDE;
        }
    }
    /* each pass's pipeline: the main shader's, or (it could not be made)
     * the program's own entry, which ignores the record (logged once) */
    RdPipeKeyInt keys[8];
    RhiPipeline pipes[8];
    bool own = false;
    for (int i = 0; i < np; i++) {
        keys[i] = dp[i].key;
        if (rd__why_fake_key(&keys[i], streamBuf, streamOff)) {
            dp[i].key = keys[i]; /* the why's planted state fault (rd_why_fake.h) */
        }
        pipes[i] = rd__get_pipeline(&keys[i]);
        if (!pipes[i].id && recorded && !rd__pipeline_gathering()) {
            static bool logged; /* once a run */
            if (!logged) {
                logged = true;
                rd__log("VU pre-pass: a pipeline of %s could not be made; its draws take their "
                        "programs' own vertex shaders (reported once)",
                        rd__vs_name(vs));
            }
            keys[i].vs = progVs;
            keys[i].gs.program = prog;
            pipes[i] = rd__get_pipeline(&keys[i]);
            g_rdPerf.vuPreFallbacks++;
            own = true;
        }
        /* the discard-free twin (rd_nodiscard.h): a pass the CPU proved
           none of the *_nodual build's discards can fire for takes its
           twin's pipeline once that is made (asked for in the background,
           never waited for); not the skin check's draws */
        if (!g_rdSkinArm && !g_rdSkinTwin) {
            rd__nd_pass(&keys[i], &pipes[i], &dp[i], vcb->draw[2], vcb->batch[2] != 0u,
                        prog == RD_PROG_PARTICLE, r->dateStNow != 0, prog == RD_PROG_PRELIT,
                        s_ndFront);
        }
    }
    /* the native draw (rd_native.h, the tests' ICO_RD_NATIVE_DRAW): a draw
     * of a prelit mesh command doVuDraw proved for it, from the mesh's own
     * stream and list through vu_native_prelit_vs, alone; under =count
     * counted and drawn as it is */
    const bool nativeDrawn =
        s_nativeArm.on && indexed &&
        vuNativeTake(r, np, keys, pipes, vcbAt.draw[2], count,
                     ix->plain && recorded && !own ? count - ix->saved : count);
    if (s_nativeArm.on && s_nativeArm.only) {
        /* the one fused draw: nothing drawn where the native path did not
           take it (doVuDraw then draws the command by its two-draw form) */
        s_nativeArm.taken = nativeDrawn;
        if (!nativeDrawn) {
            g_rdPerf.vuDraws--;
            g_rdPerf.vuTris -= count / 3u;
            return;
        }
    }
    if (nativeDrawn) {
        ix = &s_nativeArm.ix;
        /* vu_rec.w, read by nothing else in a native draw (no record):
           the lit, skinned and grid forms' variant by the program's own
           entry, and whether every triangle of the command is exact
           (vu_native_common.hlsli VU_NATIVE_EXACT: clip mode none or a
           proved region test, not code 36, not a grid taken unproved under
           the camera rule) */
        const bool v1 = progVs == RD_VS_VU_LIT_SPEC || progVs == RD_VS_VU_SKIN_SPEC ||
                        progVs == RD_VS_VU_GRID_LIT;
        const bool v2 = progVs == RD_VS_VU_REFLECT || progVs == RD_VS_VU_SKIN_DEBUG ||
                        progVs == RD_VS_VU_GRID_SPEC;
        const uint32_t clipMode = vcbAt.draw[2] & ICO_VU_CLIP_MASK;
        /* (code 36 proved uncut: every triangle kicked, so exact) */
        const bool scissor = clipMode == ICO_VU_CLIP_SCISSOR &&
                             (prog == RD_PROG_PRELIT || prog == RD_PROG_LIT) && !s_nativeArm.uncut;
        const bool gridUnproved = s_nativeArm.kind == RD_NATIVE_KIND_GRID &&
                                  (vcbAt.draw[2] & ICO_VU_CAMERA) != 0u &&
                                  (vcbAt.draw[2] & ICO_VU_TWO_SIDED) != 0u;
        vcbAt.rec[3] = (v1 ? 1u : v2 ? 2u : 0u) | (!scissor && !gridUnproved ? 4u : 0u);
    }
    /* the index compaction's list (rd_vu_compact.h): every pass through
     * the main shader, a merge build wherever its values are raised (the
     * table's raise); not for the skin check's draws (their twins read the
     * mesh's own list) nor the loss bisect's window.  Its triangles the
     * draw's own, in their order, those that draw nothing a clipped filler */
    bool cmpOk = !nativeDrawn && cd != NULL && indexed && !own && !g_rdSkinArm && !g_rdSkinTwin &&
                 !g_rdWin.first;
    for (int i = 0; cmpOk && i < np; i++) {
        cmpOk = !pipes[i].id || cd->raise == 0u || (g_rd.vuMerge && g_rd.vsMerge[keys[i].vs].id);
    }
    VuIdx cix;
    if (cmpOk) {
        cix = (VuIdx){cmpIndexBuffer(), cmpIndexOffset(), NULL, 0, 0, cd, NULL, 0};
        if (ix->plain) {
            rd__vu_share_kept(RD_VU_SHARE_ENTRY); /* the compaction's list instead */
        }
        ix = &cix;
        first = cd->at;
    } else if (ix->plain && (!recorded || own)) {
        /* the shared vertices' list through the main shader alone (a
           program's own entry reads its corner from the value: the list) */
        rd__vu_share_kept(RD_VU_SHARE_ENTRY);
        ix = ix->plain;
    } else if (ix->plain && s_zeroArmed && s_zeroWord != 0u && vs == RD_VS_VU_MAIN) {
        /* an entry the zero-area cull marks (rd_vu_zero.h): a value of the
           shared list is drawn for other triangles too, and a marked
           triangle's corners are culled, so its draws keep the original
           list (counted as the share's "other") */
        rd__vu_share_kept(RD_VU_SHARE_OTHER);
        rd__vu_zero_shared_given_up();
        ix = ix->plain;
    }
    /* the record's draws counted for the share, the shared list's own */
    if (recorded && !own && vs == RD_VS_VU_MAIN && !nativeDrawn) {
        rd__vu_share_note(count / 3u, ix->plain != NULL, ix->plain ? ix->saved : 0u);
        g_rdPerf.vuShareSaved += ix->plain ? ix->saved : 0u; /* the perf lines' invocations */
    }
    /* the zero-area cull (rd_vu_zero.h): an entry's triangles are marked
     * in its slot A for every draw of it; a draw of a marked entry in a
     * multisampled pass (not foreseen at the pre-pass) turns it off */
    if (s_zeroArmed && recorded && vs == RD_VS_VU_MAIN && !nativeDrawn) {
        if (s_zeroWord != 0u && g_rd.passSamples > 1u) {
            rd__vu_zero_fault_msaa();
        }
        rd__vu_zero_draw(s_zeroWord != 0u, s_zeroWord != 0u ? -1 : s_zeroWhy, count / 3u);
    }
    VuIdx sel; /* the shared list, held by value (the run copies it) without its plain */
    if (ix->plain) {
        sel = *ix;
        sel.plain = NULL;
        ix = &sel;
    }
    /* the plain draw (rd_plain_draw.h, the tests' ICO_RD_PLAIN_DRAW): a
     * recorded prelit mesh draw through the main shader from its CPU list,
     * drawn from the CPU's corners through plain_corner_vs, alone; under
     * =count counted and drawn as it is */
    uint64_t plainLOff = 0;
    bool plainDrawn = false;
    const uint32_t trisAsked = count / 3u; /* the fast pixel build's count: the draw's own */
    /* a draw of an armed command the plain path cannot take, counted by why
       (a self-test's gathering replay sets the pass window to draw nothing:
       counted as the self-test's, not the loss bisect's) */
    const int plainNo = !s_plainArm                   ? -1
                        : vuPlainHeld()               ? RD_PLAIN_NO_SELFTEST
                        : rd__pipeline_gathering()    ? RD_PLAIN_NO_GATHER
                        : g_rdWin.first               ? RD_PLAIN_NO_WINDOW
                        : g_rdSkinArm || g_rdSkinTwin ? RD_PLAIN_NO_SKIN
                        : vs != RD_VS_VU_MAIN || own  ? RD_PLAIN_NO_OWN
                        : ix->cmp                     ? RD_PLAIN_NO_COMPACT
                        : !indexed || ix->cpu == NULL ? RD_PLAIN_NO_LIST
                                                      : -1;
    if (plainNo >= 0 && rd_plain_draw_mode() == RD_PLAIN_DRAW_ON) {
        rd__plain_draw_refuse(plainNo);
    }
    if (s_plainArm && plainNo < 0 && !nativeDrawn) {
        if ((vcbAt.draw[2] & ICO_VU_FUSED) != 0u) {
            rd__plain_draw_fallback(RD_PLAIN_NO_FUSED,
                                    "a fused scissor pair (drawn by the merge's run)");
        } else if (rd_plain_draw_mode() == RD_PLAIN_DRAW_COUNT) {
            rd__plain_draw_count(count);
        } else if (rd__plain_draw_take(r->passSerial, rd__replay_list())) {
            RdPipeKeyInt pk[8];
            RhiPipeline pp[8];
            bool ok = true;
            for (int i = 0; i < np; i++) {
                pk[i] = keys[i];
                pk[i].vs = RD_VS_VU_PLAIN;
                pp[i] = pipes[i].id ? rd__get_pipeline(&pk[i]) : (RhiPipeline){0};
                ok = ok && (!pipes[i].id || pp[i].id);
            }
            uint64_t plOff = 0;
            uint32_t n = 0;
            const bool merge = g_rd.vuMerge && g_rd.vsMerge[RD_VS_VU_MAIN].id != 0;
            /* the workers' build of this draw, else the render thread's */
            bool built = false;
            if (!ok) {
                rd__plain_draw_fallback(RD_PLAIN_NO_PIPE, NULL);
            } else if (rd__plain_draw_find(s_plainArm, first, count, vcbAt.draw[2], &plOff, &n)) {
                built = true;
            } else if (vuPlainCmd(s_plainArm)) {
                built =
                    rd__plain_draw_build(ix->cpu + first, count, vcbAt.draw[2], merge, &plOff, &n);
            } else {
                rd__plain_draw_fallback(RD_PLAIN_NO_EVAL, NULL);
            }
            if (built) {
                for (int i = 0; i < np; i++) {
                    keys[i] = pk[i];
                    pipes[i] = pp[i];
                }
                plainLOff = plOff;
                first = 0;
                count = n;
                plainDrawn = true;
            }
        }
    }
    /* the passes a merged draw takes: one, or the no-dual pair; a
     * destination read only under GS state as shader data (rd_uber.c: the
     * attachment read in rasterization order, so a merged draw's triangles
     * read what the earlier ones wrote, as the draws one by one would) */
    const uint32_t mp = vuMergePasses(dp, np);
    bool mergeable = mp != 0u && !plainDrawn;
    for (uint32_t i = 0; mergeable && i < mp; i++) {
        mergeable = pipes[i].id && g_rd.vsMerge[keys[i].vs].id && vuMergeDst(&keys[i]);
    }
    /* M0's predicates for the count (vuMergeNote) */
    const bool noteable = mp != 0u && !r->dateStNow && vuMergeDst(&dp[0].key) &&
                          (mp == 1u || vuMergeDst(&dp[1].key)) &&
                          s_zeroBonesFor == g_rd.replayCounter && bonesOff == s_zeroBones;
    const RdStateBlock saved = r->st;
    r->st = *s; /* fillDrawCB reads the state the passes were planned from */
    if (plainDrawn) {
        /* the plain draws' run (above), the merge's run drawn first */
        if (s_run.n) {
            rd__replay_vu_flush(r);
        }
        plainHold(r, dp, np, keys, pipes, ds, g1, g2, vcb, bonesOff, plainLOff, count, trisAsked,
                  noteable);
        r->st = saved;
        return;
    }
    plainFlush(r); /* any other VU draw: the plain run drawn in its place first */
    /* the skin check's draw (g_rdSkinArm) and a twinned one (g_rdSkinTwin)
     * are drawn on their own, not held in the run: the note needs the
     * blocks and the pass now (the merge is the same bytes either way);
     * under the pre-pass a skinned draw takes vu_main_vs, which has a merge
     * build */
    if (g_rd.vuMerge && mergeable && indexed && !own && !r->dateStNow && !g_rdWin.first &&
        !g_rd.passSplit && r->passOpen && !g_rdSkinArm && !g_rdSkinTwin) {
        /* the draw merge: held in the run (drawn when it ends) */
        IcoDrawCB cb[2];
        for (uint32_t i = 0; i < mp; i++) {
            rd__replay_fill_draw_cb(r, &dp[i], ds, &cb[i]);
            /* the fast pixel build (rd_fastps.h): a pass whose DrawCB is in
               its set takes its pipeline once made (never waited for); not
               the skin check's draws (none are held in the run) nor a
               native draw (the fast build reads the planes) */
            if (!nativeDrawn) {
                rd__fps_pass(&keys[i], &pipes[i], &cb[i], count / 3u);
            }
            rd__replay_dst_pass_mode(r, &keys[i]); /* a storage pass ends first (its run drawn) */
        }
        if (vuRunTake(r, mp, keys, pipes, g1, g2, cb, vcb, bonesOff, ix, first, count)) {
            for (uint32_t i = 0; i < mp; i++) {
                if (dp[i].key.gs.colorMask & 8) {
                    r->writeSerial++;
                }
            }
            vuMergeNote(r, noteable, pipes[0].id, g1.id, g2.id, &cb[0]);
            r->st = saved;
            return;
        }
    }
    rd__replay_vu_flush(r); /* the run's draw before this one's */
    /* a merge build reads VuCB through a table, here of this draw alone */
    bool table = false;
    for (int i = 0; i < np; i++) {
        table = table || (g_rd.vuMerge && pipes[i].id && g_rd.vsMerge[keys[i].vs].id);
    }
    uint64_t tOff = ~0ull;
    uint32_t tAt = 0;
    if (table) {
        tOff = rd__ring_alloc(16, 16);
        if (!ringIndex(tOff, 16, &tAt)) {
            vuRunLost(1, "the ring full or its table past t5");
            r->st = saved;
            return;
        }
        vcbAt.mark[3] = tAt; /* vu_merge_head.w */
    }
    /* VuCB once a draw: every pass of it reads the same block */
    const uint64_t vOff = cbCopy(vcb, sizeof(*vcb), ua);
    if (vOff == ~0ull) {
        r->st = saved;
        return;
    }
    if (table) {
        /* w the raise of the compaction's list (rd_vu_compact.h), else 0 */
        uint32_t t[4] = {1u, 0u, 0u, ix->cmp ? ix->cmp->raise : 0u};
        if (!ringIndex(vOff, sizeof(IcoVuCB), &t[1]) ||
            !ringIndex(bonesOff, sizeof(IcoVuBoneCB), &t[2])) {
            vuRunLost(1, "a VuCB past t5");
            r->st = saved;
            return;
        }
        memcpy(g_rd.ringMap[rd__ring_slot()] + tOff, t, sizeof(t));
        g_rdPerf.vuMergeAlone++;
    }
    if (indexed) {
        rhi_cmd_set_index_buffer(rd__replay_cl(), ix->buf, ix->off, true);
        vuSpanOf(ix);
        if (ix->cmp) {
            /* the optional paths' draw shapes (rd_shape.h) */
            rd__shape_cmp_draw(first, count, ix->cmp->lo + ix->cmp->raise,
                               ix->cmp->hi + ix->cmp->raise);
        }
        if (rd_vu_audit_on()) {
            /* the tests' bounds audit (rd_vu_audit.h) */
            VuRunDraw ad;
            memset(&ad, 0, sizeof(ad));
            ad.ix = *ix;
            ad.first = first;
            ad.count = count;
            vuRunRange(&ad);
            vuAuditDraw(r, ix->buf, ix->off, first, count, ad.lo, ad.hi, ix->cmp != NULL);
        }
    }
    uint64_t dOff0 = ~0ull; /* the first pass's DrawCB (the skin check's) */
    for (int i = 0; i < np; i++) {
        RdPipeKeyInt key = keys[i];
        RhiPipeline p = pipes[i];
        if (!p.id) {
            continue;
        }
        IcoDrawCB cb;
        rd__replay_fill_draw_cb(r, &dp[i], ds, &cb);
        /* the fast pixel build (rd_fastps.h), as in the run above; not the
           skin check's draws (their twins and box check read keys[0]) nor a
           native draw (the fast build reads the planes) */
        if (!g_rdSkinArm && !g_rdSkinTwin && !nativeDrawn) {
            rd__fps_pass(&key, &p, &cb, trisAsked);
        }
        /* PC port: through the 2D draws' content cache, so equal DrawCBs
         * (across draws and passes) share one ring copy and one b1 offset */
        const uint64_t dOff = rd__draw_cb_offset(&cb);
        if (dOff == ~0ull) {
            continue;
        }
        const uint32_t offs[3] = {(uint32_t)dOff, (uint32_t)vOff, (uint32_t)bonesOff};
        dOff0 = dOff0 == ~0ull ? dOff : dOff0;
        rd__replay_dst_pass_mode(r, &dp[i].key); /* a storage pass for a storage destination read */
        rd__set_pipeline(rd__replay_cl(), p, &key);
        rd__bind_uniform(rd__replay_cl(), 0, r->frameBG);
        rhi_cmd_set_bind_group_offsets(rd__replay_cl(), 1, g1, offs, 3);
        rhi_cmd_set_bind_group(rd__replay_cl(), 2, g2);
        rd__replay_dst_bind(r, &dp[i].key);
        if (g_rdWin.first && g_rdWin.drawLast && g_rdWin.passes == g_rdWin.last) {
            /* its class (the second level's VS_ONLY) the program's own
               entry, whether it draws through it or the main shader */
            rd__win_vu_note(r->st.tex, &key, vcb, progVs, indexed, first, count);
        }
        if (indexed) {
            rd__span_draw(first, i ? 0 : count);
            rd__replay_draw_indexed(rd__replay_cl(), count, first, 0, 1);
        } else {
            rd__replay_draw(rd__replay_cl(), count, first, 1);
        }
        if (dp[i].key.gs.colorMask & 8) {
            r->writeSerial++;
        }
        if (!rd__no_dual_second(dp, i)) {
            ownDraw();
        }
        if (i == 0) {
            /* PC port: counting only (vuMergeNote) */
            vuMergeNote(r, noteable, p.id, g1.id, g2.id, &cb);
        }
    }
    if ((g_rdSkinArm || g_rdSkinTwin) && np > 0 && pipes[0].id && dOff0 != ~0ull) {
        /* the skin check's draw (rd_vu_skin_check.h): its blocks, its twins
         * and its box check here in its pass */
        const RdSkinDraw sd = {.key = &keys[0],
                               .pipe = pipes[0],
                               .g1 = g1,
                               .g2 = g2,
                               .vcb = vcb,
                               .vOff = vOff,
                               .dOff = dOff0,
                               .bonesOff = bonesOff,
                               .indexBuf = indexed ? ix->buf : (RhiBuffer){0},
                               .indexOff = ix->off,
                               .first = first,
                               .count = count,
                               .vs = progVs,
                               .prog = prog};
        rd__vu_skin_note(r, ds, &sd);
    }
    r->st = saved;
    if (g_rd.passSplit) {
        passSplit(r);
    }
}

/* What a VU command binds, as its payload, its mesh and the frame give it
 * (doVuDraw; rd__vu_prepass sets it up before the lists and doVuDraw takes
 * it): VuCB with the VU memory, the stream's layout and the draw's flags
 * (vu_draw.x is vuGroup's), VuBoneCB in the ring (the bones and the card
 * verdicts), the stream and the index list (the mesh arena or the ring),
 * the program's entry */
typedef struct VuSource {
    RdVuPayload p;
    RdMeshRec *m;
    IcoVuCB vcb;
    uint64_t bonesOff, streamBufSize, streamOff, streamSize, indexOff;
    RhiBuffer streamBuf, indexBuf;
    uint8_t vs;
    /* a skinned command's bones in the frame's payload (VuBoneCB from
       qword 0) and their qwords; NULL, 0 for the others (the native draw's
       proof, rd_native.h rd__native_skin_proof) */
    const float (*bones)[4];
    uint32_t boneQw;
    /* a grid command's stream in the payload and its qwords (the grid
       proof, rd__vis_grid_box); NULL, 0 for the others */
    const float (*grid)[4];
    uint32_t gridQw;
    /* the side bands or the camera rule off because the mesh has no
     * facing data: RD_VU_NOFACE_* + 1 (0: on, or off for another reason;
     * vuDropMode) */
    uint8_t noFacing;
    /* 1: the draw has side bands and card verdicts, whose cards keep the
     * drop beside the picture (RdPerfRecord.vuBesideCards) */
    uint8_t besideCards;
    /* 1: the camera rule draws its drops that face the eye (ICO_VU_CAMERA;
     * RdPerfRecord.vuCameraDraws) */
    uint8_t camera;
} VuSource;

/* What becomes of the triangles the PS2's region rule drops in a draw
 * (vu_common.hlsli vu_drop_fate, docs/port/VU1_PROGRAMS.md "The region
 * rule"; RD_DROPS_*).
 * RD_DROPS_CAMERA, the camera rule ([dev] region_rule = camera, the
 * default; rd__region_camera): in every preset and state a drop that faces
 * the eye is drawn clipped over the whole frame (ICO_VU_CAMERA); one that
 * faces away stays dropped.  A grid has no winding marks but open surfaces
 * (water): all its drops drawn (ICO_VU_TWO_SIDED).
 * RD_DROPS_BESIDE, the side bands under region_rule = ps2 (issue 29): a
 * front-facing drop drawn clipped beside the 4:3 picture on a wider frame,
 * unless the card test dropped it (issue 189); not on a frame not wider
 * than 4:3 (the picture is the frame), not for a grid, and not under
 * ICO_RD_VU_BESIDE=0 (the before/after compare, rd_sideband_ab); vuDraw
 * adds ICO_VU_NO_BESIDE for a pass whose pixel shader writes depth before
 * it runs (_dstrov: a discarded pixel would leave its depth).
 * RD_DROPS_KEPT, the PS2's drop (ICO_VU_NO_BESIDE): those cases, a mesh
 * without winding marks (RdMeshRec.facingFrom none: a prelit stream the EE
 * gave no table, an older dump's prelit meshes; counted by why, noFacing),
 * and on the device's plain set (g_rd.vuNoBeside: a device-table row or
 * Turnip, issue 163) its skinned draws under the camera rule and every
 * draw under region_rule = ps2 (rd_plain_camera.h rd__plain_keeps_drops):
 * the plain set hides the stray vertex a skinned draw's clipped triangles
 * showed there (a bone's address or matrix read wrong: a static mesh or a
 * grid reads no bone), and the side bands would draw those triangles
 * clipped again; the static meshes and grids take the camera rule there
 * as everywhere (issue 123's right wall at 3:2).  The profile line says
 * "side bands: off ...", the region rule's start line "the camera decides
 * for static meshes on this device's plain set". */
enum { RD_DROPS_KEPT, RD_DROPS_BESIDE, RD_DROPS_CAMERA, RD_DROPS_CAMERA_TWO_SIDED };

static int s_besideEnv = -1;

static int vuDropMode(const RdCmd *c, const RdMeshRec *m, uint8_t *noFacing)
{
    *noFacing = 0;
    const bool camera = rd__region_camera();
    if (s_besideEnv < 0) {
        const char *e = getenv("ICO_RD_VU_BESIDE");
        s_besideEnv = !(e && e[0] == '0' && e[1] == 0);
        if (!camera) {
            rd__log("VU side bands: %s (a front-facing triangle the region rule drops is drawn "
                    "beside the 4:3 picture on a wider frame, a card's kept off as inside it; "
                    "ICO_RD_VU_BESIDE=0 turns them off)",
                    s_besideEnv ? "on" : "off (ICO_RD_VU_BESIDE=0)");
        }
    }
    if (rd__plain_keeps_drops(g_rd.vuNoBeside, camera, c->type == RDC_SKINNED)) {
        /* the device's plain set (rd_plain_camera.h): its skinned draws,
         * and every draw under region_rule = ps2 (no side bands there) */
        return RD_DROPS_KEPT;
    }
    if (camera && c->type == RDC_GRID) {
        return RD_DROPS_CAMERA_TWO_SIDED;
    }
    if (!m || c->type == RDC_GRID ||
        (!camera && (!s_besideEnv || g_rd.gsW <= ICO_SH_FRAME_BASE_W))) {
        return RD_DROPS_KEPT;
    }
    if (m->facingFrom == RD_MESH_FACING_NONE) {
        /* the one reason a report cannot see from the start lines: counted
         * by why in the 10 s line (doVuDraw) */
        *noFacing =
            (uint8_t)(1u + (m->facingWhy < RD_VU_NOFACE_COUNT ? m->facingWhy : RD_VU_NOFACE_OTHER));
        return RD_DROPS_KEPT;
    }
    return camera ? RD_DROPS_CAMERA : RD_DROPS_BESIDE;
}

/* The discard-free twins' clipper check's trace (rd_nodiscard_selftest.c,
 * its tests' ICO_RD_VU_NODISCARD_TRACE=1): the first VU draw of a replay
 * as vuSource set it up (the draw word, the drops' mode, why without
 * facing); off (one branch) everywhere else */
static struct {
    bool on, have;
    RdVuTraceDraw d;
} s_vuTrace;

void rd__vu_trace(bool on)
{
    s_vuTrace.on = on;
    s_vuTrace.have = false;
}

bool rd__vu_trace_take(RdVuTraceDraw *out)
{
    const bool have = s_vuTrace.have;
    if (have) {
        *out = s_vuTrace.d;
    }
    s_vuTrace.have = false;
    return have;
}

static bool vuSource(const RdFrame *f, const RdCmd *c, VuSource *s)
{
    memset(s, 0, sizeof(*s));
    RdVuPayload p;
    const uint8_t *at = f->payload + c->u[1];
    memcpy(&p, at, sizeof(p));
    at += sizeof(p);
    /* the VuCB built where the source holds it (zeroed above) */
    IcoVuCB *const vcb = &s->vcb;
    s_cpy.sources++;
    s_cpy.bytesStack += sizeof(IcoVuCB) * 2u; /* the stack form's zeroed and copied VuCB */
    memcpy(vcb->mem, at, sizeof(RdVuBlock));
    at += sizeof(RdVuBlock);
    const uint8_t *bones = p.boneQw ? at : NULL;
    s->bones = c->type == RDC_SKINNED ? (const float (*)[4])(const void *)bones : NULL;
    s->boneQw = c->type == RDC_SKINNED && bones ? p.boneQw : 0u;
    at += (size_t)p.boneQw * 16;
    const uint8_t *stream = p.streamQw ? at : NULL;
    s->grid = c->type == RDC_GRID ? (const float (*)[4])(const void *)stream : NULL;
    s->gridQw = c->type == RDC_GRID && stream ? p.streamQw : 0u;

    RdMeshRec *m = NULL;
    if (c->type == RDC_MESH || c->type == RDC_SKINNED) {
        m = rd__mesh_rec(c->u[0]);
        if (!m || !m->vu || p.firstBatch >= m->batchCount) {
            return false;
        }
    }
    const uint64_t ua = rhi_limits()->uniformAlign;
    /* the card verdicts (rd_mesh.h RdVuCards, vu_common.hlsli
     * vu_strip_card), in a state other than out of the box when a strip of
     * the draw is a card at either tick (the plain variant, the fallback's
     * on a device of the table, has no card test and never reads them): in
     * VuBoneCB after the bones a skinned mesh reads (RdMeshRec.boneQwUsed),
     * from qword 0 for the others; vu_strip = (first kick, the card test,
     * kicks covered, first qword).  A draw with more kicks than VuBoneCB
     * holds covers the first ones (the others are no card) */
    RdVuCards cards;
    const uint8_t *pay = f->payload + c->u[1];
    const uint32_t cardWords = rd__vu_cards_at(pay, c->u[2], &cards);
    /* what becomes of the triangles the PS2's rule drops (vuDropMode): the
     * camera rule has no card test, so its draws skip the verdicts */
    uint8_t noFacing = 0;
    const int drops = c->type != RDC_PARTICLES ? vuDropMode(c, m, &noFacing) : RD_DROPS_KEPT;
    const bool cameraDrops = drops == RD_DROPS_CAMERA || drops == RD_DROPS_CAMERA_TWO_SIDED;
    const bool cardsRead = cardWords && cards.any && rd__vu_extended() && !cameraDrops;
    const bool withCards = cardsRead && (c->type != RDC_SKINNED || (m && m->boneQwUsed < 240u));
    if (cardsRead && !withCards && c->type == RDC_SKINNED) {
        /* bones reaching bone 59 (address 252; the game allows 0..59,
           Packet.c pac_makeClusterStrip) or a weight address below 16
           fill VuBoneCB: the card bits have no room and the draw's strips
           are no card.  Not seen in the dumps (bones 0..58,
           rd_stream_audit reports it) */
        static bool logged; /* once a run (rd__log_once's flags are full) */
        if (!logged) {
            logged = true;
            rd__log("card verdicts: a skinned draw's bones fill VuBoneCB (%u qwords): its "
                    "strips are drawn as no card",
                    m ? m->boneQwUsed : 0u);
        }
    }
    uint32_t cardQw = 0, cardKicks = 0;
    if (withCards) {
        cardQw = c->type == RDC_SKINNED ? m->boneQwUsed : 0u;
        cardKicks = cards.kickCount;
        if (cardKicks > (240u - cardQw) * 64u) {
            static bool logged; /* once a run (rd__log_once's flags are full) */
            if (!logged) {
                logged = true;
                rd__log("card verdicts: a draw of %u kicks past VuBoneCB's room; the rest are "
                        "drawn as no card",
                        cardKicks);
            }
            cardKicks = (240u - cardQw) * 64u;
        }
    }
    /* bones: VuBoneCB (VU memory 16..255); a zero block for the others */
    uint64_t bonesOff;
    if (bones || withCards) {
        /* built where the ring holds it (cbCopy's place, its bytes): the
           bones, zeros after them, the card verdicts over the zeros */
        const size_t nb = bones ? (size_t)(p.boneQw > 240 ? 240 : p.boneQw) * 16u : 0u;
        const size_t nc = withCards ? (size_t)((cardKicks + 15u) / 16u) * 4u : 0u;
        bonesOff = rd__ring_alloc(sizeof(IcoVuBoneCB), ua);
        if (bonesOff != ~0ull) {
            uint8_t *bc = g_rd.ringMap[rd__ring_slot()] + bonesOff;
            if (nb) {
                memcpy(bc, bones, nb);
            }
            memset(bc + nb, 0, sizeof(IcoVuBoneCB) - nb);
            if (nc) {
                memcpy(bc + (size_t)cardQw * 16u, pay + cardWords, nc);
            }
            g_rdPerf.uploadUniformBytes += sizeof(IcoVuBoneCB);
        }
        s_cpy.boneBlocks++;
        s_cpy.bytesStack += sizeof(IcoVuBoneCB) * 2u + nb + nc; /* zeroed, filled, copied */
    } else {
        if (s_zeroBonesFor != g_rd.replayCounter) {
            static const IcoVuBoneCB zero;
            s_zeroBones = cbCopy(&zero, sizeof(zero), ua);
            s_zeroBonesFor = g_rd.replayCounter;
        }
        bonesOff = s_zeroBones;
    }
    uint64_t streamOff, streamSize, indexOff = 0;
    RhiBuffer streamBuf = g_rd.ring[rd__ring_slot()], indexBuf = g_rd.ring[rd__ring_slot()];
    uint64_t streamBufSize = g_rd.ringCap[rd__ring_slot()];
    if (m && m->gpuChunk && !m->gpuDirty && !m->transient) {
        /* the device copy rd__upload_meshes keeps */
        streamBuf = indexBuf = rd__mesh_gpu_buffer(m->gpuChunk);
        streamBufSize = rd__mesh_gpu_buffer_size(m->gpuChunk);
        streamOff = m->gpuOff;
        streamSize = ((uint64_t)m->vertexCount * m->qwPerVertex + rd__mesh_mark_qw(m)) * 16;
        indexOff = m->gpuIndexOff;
        vcb->draw[1] = m->qwPerVertex;
    } else if (m) {
        /* the stream and its mark bytes after it, as in the arena */
        const uint64_t vb = (uint64_t)m->vertexCount * m->qwPerVertex * 16;
        const uint64_t mb = (uint64_t)rd__mesh_mark_qw(m) * 16;
        if (m->replaySeen != g_rd.replayCounter) {
            m->ringStream = rd__ring_alloc((vb + mb) ? (vb + mb) : 16, ua);
            if (m->ringStream != ~0ull) {
                memcpy(g_rd.ringMap[rd__ring_slot()] + m->ringStream, m->stream, vb);
                rd__mesh_write_marks(m, g_rd.ringMap[rd__ring_slot()] + m->ringStream + vb);
            }
            /* the list, and its shared vertices' list after it (rd_vu_share.h) */
            const uint64_t ib = rd__mesh_index_bytes(m);
            m->ringIndex = rd__ring_alloc(ib ? ib : 16, 16);
            if (m->ringIndex != ~0ull) {
                rd__mesh_write_indices(m, g_rd.ringMap[rd__ring_slot()] + m->ringIndex);
            }
            m->replaySeen = g_rd.replayCounter;
            g_rdPerf.meshUploads++;
            g_rdPerf.meshUploadBytes += vb + mb + ib;
            if (m->transient) {
                /* the interpolation's blended copy, made for this present */
                g_rdPerf.uploadInterpBytes += vb + mb + ib;
            }
        }
        streamOff = m->ringStream;
        streamSize = vb + mb;
        indexOff = m->ringIndex;
        vcb->draw[1] = m->qwPerVertex;
    } else {
        streamSize = (uint64_t)p.streamQw * 16;
        streamOff = ringCopy(stream, streamSize, ua);
        g_rdPerf.uploadStreamBytes += streamSize;
        vcb->draw[1] = p.qwPerVertex;
    }
    if (bonesOff == ~0ull || streamOff == ~0ull || indexOff == ~0ull) {
        return false;
    }
    vcb->draw[0] = 0;
    vcb->draw[2] = p.clip;
    if (c->type == RDC_MESH && c->b[5] != 0) {
        /* a clip plane in the model's space (rd_chain.h, rd_mesh.c's b[5]
         * and f[0]): vu_batch.z its code, w its offset (vu_common.hlsli
         * vu_plane_distance) */
        vcb->batch[2] = c->b[5];
        memcpy(&vcb->batch[3], &c->f[0], sizeof(vcb->batch[3]));
    }
    if (f->camera.freeCamera) {
        /* photo mode: behind-eye triangles clipped, not dropped */
        vcb->draw[2] |= ICO_VU_BEHIND_EYE;
    }
    if (ico_region == ICO_REGION_JUN26) {
        /* the demo's cluster, mesh, normal_c and normal_l programs
         * (vu_common.hlsli g_vuVariant); nothing reads it yet */
        vcb->draw[2] |= ICO_VU_JUN26;
    }
    if (rd__vu_extended()) {
        /* a triangle the region test drops is clipped unless it belongs
         * to a card (vu_region_rule); a clipped triangle's corner whose GS
         * Z alone saturated keeps its GS position when it has no scissor
         * clip flag (vu_corner_cut_position) */
        vcb->draw[2] |= ICO_VU_EXTENDED;
        static bool logged; /* once a run (rd__log_once's flags are full) */
        if (!logged) {
            logged = true;
            rd__log("VU corners: not out of the box (Enhanced, wider than 4:3 or above 1x): a "
                    "triangle the region test drops is drawn clipped unless it is a card, and a "
                    "clipped triangle's corner whose GS Z saturated (within about 8 units of the "
                    "eye) keeps its GS position, as the exact triangle beside it has it, unless "
                    "code 36's scissor flagged it (clipped at its true depth, as the PS2's cut)");
        }
    }
    if (c->type != RDC_PARTICLES) {
        /* the facing: the sign of the matrix h is made with (normal_c,
         * normal_l, mesh: VU memory 16..18; cluster: 4..6), and what
         * becomes of the triangles the PS2's rule drops (vuDropMode) */
        const unsigned at = c->type == RDC_SKINNED ? 4u : 16u;
        if (vu1ref_region_mirror(vcb->mem[at], vcb->mem[at + 1], vcb->mem[at + 2])) {
            vcb->draw[2] |= ICO_VU_MIRROR;
        }
        s->noFacing = noFacing;
        s->camera = cameraDrops ? 1u : 0u;
        if (s_vuTrace.on && !s_vuTrace.have) {
            /* (the draw word's camera flags are added just below: kept as
               the drops' mode says) */
            s_vuTrace.have = true;
            s_vuTrace.d = (RdVuTraceDraw){
                vcb->draw[2] | (cameraDrops ? (uint32_t)(ICO_VU_CAMERA | ICO_VU_NO_BESIDE)
                                : drops == RD_DROPS_KEPT ? (uint32_t)ICO_VU_NO_BESIDE
                                                         : 0u),
                drops,
                noFacing,
                p.code,
                p.clip,
                m != NULL ? (int)m->facingFrom : -1};
        }
        if (cameraDrops) {
            /* drawn clipped over the whole frame when they face the eye
             * (vu_drop_fate); no side bands */
            vcb->draw[2] |= ICO_VU_CAMERA | ICO_VU_NO_BESIDE;
            if (drops == RD_DROPS_CAMERA_TWO_SIDED) {
                vcb->draw[2] |= ICO_VU_TWO_SIDED;
            }
        } else if (drops == RD_DROPS_KEPT) {
            vcb->draw[2] |= ICO_VU_NO_BESIDE;
        } else {
            /* its cards keep the drop beside the picture (vu_rule_beside) */
            s->besideCards = withCards ? 1u : 0u;
        }
    } else if (rd__region_camera()) {
        /* a sprite the VU skips for its x/y window is drawn whole
         * (vu_particle_vs): the camera decides, in every state */
        vcb->draw[2] |= ICO_VU_CAMERA;
        s->camera = 1;
    }
    if (m && m->kickMark) {
        /* the triangles' marks, a byte a kick after the stream
           (vu_common.hlsli vu_kick_marks) */
        vcb->mark[0] = m->vertexCount * m->qwPerVertex;
        vcb->mark[2] = rd__mesh_mark_qw(m);
    }
    if (c->type != RDC_PARTICLES) {
        /* the card test (vu_region_rule): its verdicts in VuBoneCB above */
        vcb->strip[0] = withCards ? cards.firstKick : 0u;
        vcb->strip[1] = 1;
        vcb->strip[2] = cardKicks;
        vcb->strip[3] = cardQw;
    }
    if (f->hasTickCams && (c->u[3] & RD_VU_TICK_CAMERAS) != 0u) {
        /* drawn through a camera blended between two ticks'; a
         * triangle the rule drops there is clipped when the rule draws it
         * at either tick's camera (vu_region_rule) */
        vcb->draw[2] |= ICO_VU_TICKS;
        memcpy(vcb->ticks, f->tickCams, sizeof(vcb->ticks));
    }
    if (c->type == RDC_GRID) {
        /* the Mesh3D buffer as it is: per strip the VIF qword, tag and colour
         * before the vertices, MSCNT after them */
        vcb->draw[3] = p.vertsPerBatch;
        vcb->batch[0] = 3;
        vcb->batch[1] = 1;
        /* strip i is the grid's rows i and i + 1
         * (Primitive.c prim_UpdateMesh3D), so with two strips or more
         * every strip shares a row of positions with a neighbour: joined,
         * never a card (vu_region_rule), the draw's mark */
        vcb->mark[1] = p.batchCount >= 2 ? ICO_VU_MARK_JOINED : 0u;
    }
    s->p = p;
    s->m = m;
    s->bonesOff = bonesOff;
    s->streamBuf = streamBuf;
    s->streamBufSize = streamBufSize;
    s->streamOff = streamOff;
    s->streamSize = streamSize;
    s->indexBuf = indexBuf;
    s->indexOff = indexOff;
    s->vs = vuVs(p.prog, p.code);
    if (g_rd.vuBonesRing && s->vs >= RD_VS_VU_SKIN && s->vs <= RD_VS_VU_SKIN_DEBUG &&
        !ringIndex(bonesOff, sizeof(IcoVuBoneCB), &s->vcb.mark[3])) {
        /* the cluster entries' ring builds (issue 123's ladder, [dev]
         * vu_bones = ring; vu_common.hlsli ICO_VU_BONES_RING) read the bones
         * at t5 from the qword in mark[3], the lane no cbuffer build reads:
         * a block t5 does not hold whole has no index, and the draw is not
         * drawn rather than drawn from other bytes (counted, said once) */
        rd__vu_bones_ring_miss(bonesOff);
        return false;
    }
    return true;
}

/* --------------------------------------- the vertex and triangle pre-passes
 * docs/port/PIPELINES.md, "The vertex and triangle pre-passes".  Before list 0
 * (replayFrame, after the uploads and the first clears) every mesh, grid
 * and particle command of the replayed lists gets its VuSource (kept for
 * its draws); a mesh or grid command the vertices its index range reads,
 * the lowest kick less 2 to the highest (a grid: every strip's), and a
 * record slot A and B for each of its kicks (and C under ICO_VU_TICKS), a
 * particle command a slot A and B for each sprite.  Pass V (the pass ring's
 * RD_PASSK_VU_PRE) draws each command's vertices as points through its
 * program's pre-pass entry (rd__vu_pre_key) at consecutive texels and each
 * particle command's sprites through vu_particle_pre_vs, twice (slots A
 * and B), into the record textures' first rows, which are copied into the
 * slot's record buffer; pass T (RD_PASSK_VU_TRI) reads them there and
 * draws each mesh or grid command's triangles as points (vu_tri_rule_pre_vs
 * into slot A, vu_tri_tick_pre_vs twice into slot C under the colour masks
 * R and G, vu_tri_planes_pre_vs into slot B: rd__vu_stage_key) into the rows
 * after them, copied the same way.  doVuDraw then draws the command
 * through vu_main_vs (vu_particle_main_vs) with VuCB's vu_rec, vu_lo, vu_hi
 * and vu_tri set (vuPreRecord).  A command past the record's
 * RD_VU_REC_ROWS_MAX rows, or one of whose pipelines is missing, keeps its
 * VuSource and is drawn the old way. */
typedef struct VuPre {
    const RdCmd *cmd;
    VuSource src;
    uint32_t first, count; /* the vertices [first, first + count); particles: count sprites */
    uint32_t base;         /* the first vertex's record texel */
    uint32_t slotA, slotB; /* slot A and B of kick first + 2 (particles: of sprite 0) */
    uint32_t slotC;        /* slot C of kick first + 2, ~0u: no tick slots */
    uint8_t preVs;         /* its pre-pass entry (0: a particle command) */
    uint8_t particle;      /* RDC_PARTICLES */
    uint8_t ticks;         /* ICO_VU_TICKS: slot C, the tick stage's draws */
    uint8_t rec;           /* drawn into the record */
    /* the velocity (rd_velocity.h): its vertices recorded a second time
     * through its VuPrevCB at prevBase (vuVelClone), for the velocity pass */
    uint8_t vel;
    uint32_t prevBase;
    /* the FrameCB its draws bind (rd__replay_vu_frame: the walk's state
     * at the command), which the record stages read too, and the walk's
     * (target, depth, GS size, offset, picture) it was made from: the
     * draw's own must be the same (doVuDraw) */
    RdUniform frame;
    uint32_t frameKey[6];
    /* the list it is in, and the index compaction's planned draws of it
     * (rd_vu_compact.h: calls [cmpFirst, cmpFirst + cmpN) of this
     * replay's plan; cmpN 0: none, its draws read their own lists) */
    uint8_t list;
    uint32_t cmpFirst, cmpN;
    /* the zero-area cull's lattice word for its rule stage (rd_vu_zero.h;
     * vu_tri.w of its rule stage's draw), 0 none, and why none */
    uint32_t zeroWord;
    int8_t zeroWhy;
    /* left out of the pre-pass for the native draw (rd_native.h): a draw of
       it the native path refuses is a late refusal */
    uint8_t nativeLeft;
    /* the native draw's verdict as the exclusion computed it (nativeHave:
       computed), its list form and the shared list's saving, reused by the
       command's draw (review L7) */
    uint8_t nativeHave, nativeForm;
    int8_t nativeWhy;
    uint32_t nativeSaved;
} VuPre;

static VuPre *s_pre;
static uint32_t s_preCap, s_preN, s_preAt;
static uint32_t s_preReplay; /* g_rd.replayCounter of the entries, 0: none */

/* the pre-pass's entry for command c of this replay, NULL when it has none
 * (the commands come in the pre-pass's order: a cursor) */
static const VuPre *vuPreFind(const RdCmd *c)
{
    if (s_preReplay != g_rd.replayCounter || s_preN == 0) {
        return NULL;
    }
    for (uint32_t k = 0; k < s_preN; k++) {
        const uint32_t i = (s_preAt + k) % s_preN;
        if (s_pre[i].cmd == c) {
            s_preAt = i + 1;
            return &s_pre[i];
        }
    }
    return NULL;
}

/* the vertices command c's draws read: [*first, *first + *count) */
static void vuPreRange(const RdCmd *c, const VuSource *s, uint32_t *first, uint32_t *count)
{
    *first = *count = 0;
    if (c->type == RDC_GRID) {
        /* every strip's vertices (the index list doVuDraw builds) */
        if (s->p.vertsPerBatch >= 3u) {
            *count = s->p.batchCount * s->p.vertsPerBatch;
        }
        return;
    }
    const RdMeshRec *m = s->m;
    uint32_t last = s->p.firstBatch + s->p.batchCount;
    if (last > m->batchCount || s->p.batchCount == 0) {
        last = m->batchCount;
    }
    /* the indices doVuDraw draws (the sheet's tiles included: their
     * vertices are few, and a state change draws them) */
    const uint32_t i0 = m->batches[s->p.firstBatch].firstIndex;
    const uint32_t i1 = m->batches[last - 1].firstIndex + m->batches[last - 1].indexCount;
    uint32_t lo = UINT32_MAX, hi = 0;
    for (uint32_t i = i0; i < i1 && i < m->indexCount; i++) {
        const uint32_t kick = m->index[i] >> 2;
        lo = kick < lo ? kick : lo;
        hi = kick > hi ? kick : hi;
    }
    if (lo == UINT32_MAX || lo < 2u || hi >= m->vertexCount) {
        return; /* no triangle, or a kick past the stream: the old way */
    }
    *first = lo - 2u;
    *count = hi + 1u - *first;
}

/* the triangle stage's program rule (VuCB vu_rec.w, vu_lo, vu_hi) of a
 * program entry vs, as that entry's own main has it (vu_prelit.hlsl,
 * vu_lit.hlsl, vu_skin.hlsl, vu_grid.hlsl) */
static void vuTriRule(uint8_t vs, IcoVuCB *v)
{
    const uint32_t clip = v->draw[2] & ICO_VU_CLIP_MASK;
    uint32_t rule = ICO_VU_CLIP_REGION;
    bool chain = false, memBounds = false;
    switch (vs) {
    case RD_VS_VU_PRELIT:
        rule = clip; /* codes 32, 34 and 36 by VuCB's clip mode */
        chain = true;
        break;
    case RD_VS_VU_LIT:
        rule = clip == ICO_VU_CLIP_SCISSOR ? ICO_VU_CLIP_SCISSOR : ICO_VU_CLIP_REGION;
        chain = true;
        break;
    case RD_VS_VU_LIT_SPEC:
    case RD_VS_VU_REFLECT:
        chain = true; /* codes 34 and 38: the region test */
        break;
    case RD_VS_VU_SKIN:
    case RD_VS_VU_SKIN_SPEC:
    case RD_VS_VU_SKIN_DEBUG:
        memBounds = true; /* the cluster's bounds are VU memory 0 and 1 */
        break;
    default:
        break; /* the grids */
    }
    if (chain) {
        rule |= ICO_VU_TRI_CHAIN | ICO_VU_TRI_HIDE;
    }
    v->rec[3] = rule;
    if (memBounds) {
        memcpy(v->lo, v->mem[0], sizeof(v->lo));
        memcpy(v->hi, v->mem[1], sizeof(v->hi));
    } else {
        /* vu_common.hlsli VU_LO0, VU_HI4094 */
        static const float lo[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        static const float hi[4] = {4094.0f, 4094.0f, 0.0f, 16777214.0f};
        memcpy(v->lo, lo, sizeof(v->lo));
        memcpy(v->hi, hi, sizeof(v->hi));
    }
}

/* VuCB's pre-pass fields for entry e: vertex v's texel base - first + v,
 * kick k's slots vu_tri.xyz + k (a sprite i's vu_tri.xy + i) */
static void vuPreRecord(const VuPre *e, IcoVuCB *v)
{
    v->rec[1] = s_recBufRows[rd__ring_slot()] * ICO_VU_REC_W;
    if (e->particle) {
        v->rec[0] = v->rec[2] = v->rec[3] = 0;
        v->tri[0] = e->slotA;
        v->tri[1] = e->slotB;
        v->tri[2] = ~0u;
        v->tri[3] = 0;
        return;
    }
    v->rec[0] = e->base - e->first; /* wrapping: the shader adds the vertex */
    v->rec[2] = e->first;
    vuTriRule(e->src.vs, v);
    const uint32_t k0 = e->first + 2u; /* wrapping: the shader adds the kick */
    v->tri[0] = e->slotA - k0;
    v->tri[1] = e->slotB - k0;
    v->tri[2] = e->ticks ? e->slotC - k0 : ~0u;
    v->tri[3] = 0;
}

/* the record slots entry e takes in pass V's rows (its vertices, a
 * particle command's slots A and B) and in pass T's (A, B and C of its
 * kicks) */
static uint32_t vuPreVSlots(const VuPre *e)
{
    return e->particle ? 2u * e->count : e->count * (e->vel ? 2u : 1u);
}

static uint32_t vuPreTSlots(const VuPre *e)
{
    return e->particle ? 0u : (e->ticks ? 3u : 2u) * (e->count - 2u);
}

/* the rows of n texels */
static uint32_t vuRows(uint64_t n)
{
    return (uint32_t)((n + ICO_VU_REC_W - 1u) / ICO_VU_REC_W);
}

/* the record stages' pipeline keys of entry e (*n of them): its pre-pass
 * entry's, the rule, tick (masks R and G) and planes stages' for a mesh or
 * grid command, the sprite stage's for a particle command */
static uint32_t vuPreKeys(const VuPre *e, RdPipeKeyInt keys[5])
{
    if (e->particle) {
        keys[0] = rd__vu_stage_key(RD_VS_VU_PARTICLE_PRE, 0xF);
        return 1;
    }
    uint32_t n = 0;
    keys[n++] = rd__vu_pre_key(e->preVs);
    keys[n++] = rd__vu_stage_key(rd__vu_zero_rule_vs(e->zeroWord), 0xF); /* rd_vu_zero.h */
    if (e->ticks) {
        keys[n++] = rd__vu_stage_key(RD_VS_VU_TRI_TICK_PRE, 0x1);
        keys[n++] = rd__vu_stage_key(RD_VS_VU_TRI_TICK_PRE, 0x2);
    }
    keys[n++] = rd__vu_stage_key(RD_VS_VU_TRI_PLANES_PRE, 0xF);
    return n;
}

/* vuPreKeys' count without the keys */
static uint32_t vuPreKeyCount(const VuPre *e)
{
    return e->particle ? 1u : (e->ticks ? 5u : 3u);
}

/* step 3's look-ups through the pre-pass's memo (rd_walk_cost.h): the
 * entry's keys made on the first ask */
typedef struct PreLookCtx {
    const VuPre *e;
    RdPipeKeyInt keys[5];
    bool built;
} PreLookCtx;

static const RdPipeKeyInt *preLookKey(PreLookCtx *x, uint32_t k)
{
    if (!x->built) {
        (void)vuPreKeys(x->e, x->keys);
        x->built = true;
    }
    return &x->keys[k];
}

static uint32_t preLook(void *ctx, uint32_t k, bool *made)
{
    const RhiPipeline p = rd__get_pipeline(preLookKey(ctx, k));
    *made = p.id || rd__pipeline_gathering();
    return p.id;
}

static void preNote(void *ctx, uint32_t k, uint32_t id)
{
    rd__pipeline_hit_note(preLookKey(ctx, k), (RhiPipeline){id});
}

static RdPreMemo s_preMemo;

/* the pre-pass's parts this replay (rd_walk_cost.h): the clock at step 3's
 * start and end, the batches' sort and draws */
static struct {
    double t0, pipes0, pipes1, sort, draws;
} s_preT;

/* the pre-pass's draws' DrawCB */
static IcoDrawCB s_preDrawCB;

/* rd__vu_prepass_sabotage's mode (RD_VU_SABOTAGE_*) */
static int s_preSabotage;

/* rd__vu_prepass is recording (rd__vu_prepass_running) */
static bool s_preRunning;

/* rd__vu_prepass_entry_draws: the last pre-pass's draws one an entry and
   stage */
static uint32_t s_preEntryDraws;

bool rd__vu_prepass_running(void)
{
    return s_preRunning;
}

void rd__vu_prepass_sabotage(int mode)
{
    s_preSabotage = mode;
}

static void vuPrepassRun(const RdFrame *f, int keep);

void rd__vu_prepass(const RdFrame *f, int keep)
{
    /* t5's base this replay: past the uploads (ringRange) */
    s_ringBase = rd__ring_alloc(0, 256);
    if (s_ringBase == ~0ull || s_ringBase + 256u > g_rd.ringCap[rd__ring_slot()]) {
        s_ringBase = 0; /* the ring full: t5 from its start, as before */
    }
    s_preN = s_preAt = 0;
    s_preReplay = 0;
    s_preEntryDraws = 0;
    /* the replay before's copies into the render CPU line (rd_walk_cost.h) */
    if (s_cpy.sources || s_cpy.takes) {
        rd_walk_cost_vu(s_cpy.sources, s_cpy.boneBlocks, s_cpy.takes, s_cpy.bytes,
                        s_cpy.bytesStack);
    }
    memset(&s_cpy, 0, sizeof(s_cpy));
    vuVelBegin();           /* the velocity pass's replay (rd_velocity.h) */
    rd__nd_replay_begin();  /* the discard-free twins' picture count (rd_nodiscard.h) */
    rd__fps_replay_begin(); /* the fast pixel build's (rd_fastps.h) */
    rd__op_replay_begin();  /* the one-pass blend's (rd_onepass.h) */
    if (!g_rd.vuPrepass) {
        return;
    }
    if (rd__vu_record_buffered() && !rd__vu_record_compute() && !rd__vu_rec_sink_ready()) {
        /* the store passes' targets could not be made: the stores off for
           the run before this replay's record (rd_vu_rec_sink.h) */
        (void)rd__vu_record_fall_back("the store passes' throwaway targets could not be made");
    }
    s_preRunning = true;
    /* the index compaction's counters this slot's last copy read back (its
       frame done: the slot came round; rd_vu_compact.h) */
    rd__vu_compact_slot_begin(rd__ring_slot());
    rd__vu_zero_slot_begin(rd__ring_slot());  /* the zero-area cull's checks (rd_vu_zero.h) */
    rd__vu_audit_slot_begin(rd__ring_slot()); /* the tests' bounds audit (rd_vu_audit.h) */
    g_rdPerf.vuTrisLeftOut = rd__vu_compact_last_left_out(); /* that picture's (rd.h) */
    memset(&s_preT, 0, sizeof(s_preT));
    rd_pre_memo_begin(&s_preMemo);
    s_preT.t0 = rd__now_ms();
    vuPrepassRun(f, keep);
    /* its parts into the render CPU line (rd_walk_cost.h): the entries to
       step 3, step 3, the passes after it less their sorts and draws */
    {
        const double end = rd__now_ms();
        const double p0 = s_preT.pipes0 ? s_preT.pipes0 : end;
        const double p1 = s_preT.pipes1 ? s_preT.pipes1 : p0;
        double ms[RD_WALK_PRE_PARTS];
        ms[RD_WALK_PRE_ENTRIES] = p0 - s_preT.t0;
        ms[RD_WALK_PRE_PIPES] = p1 - p0;
        ms[RD_WALK_PRE_SORT] = s_preT.sort;
        ms[RD_WALK_PRE_DRAWS] = s_preT.draws;
        ms[RD_WALK_PRE_ITEMS] = end - p1 - s_preT.sort - s_preT.draws;
        rd_walk_cost_prepass(ms, s_preMemo.looked, s_preMemo.memo);
    }
    s_preRunning = false;
}

/* The pre-pass's batch count (RdPerfRecord prepassBatches; counting only):
 * the distinct (stage key, FrameCB group and offset, stream buffer, bones
 * class: the shared zero block or not) of the draws vuStageDraw makes, a
 * table stamped with the replay so it needs no clearing */
#define VU_BATCH_SLOTS 8192u
static uint64_t s_batchKey[VU_BATCH_SLOTS];
static uint32_t s_batchStamp[VU_BATCH_SLOTS];

static void vuBatchNote(const VuPre *e, const RdPipeKeyInt *key)
{
    const bool zero = s_zeroBonesFor == g_rd.replayCounter && e->src.bonesOff == s_zeroBones;
    uint64_t h = 1469598103934665603ull;
    const uint64_t parts[5] = {key->vs, key->gs.colorMask, e->frame.group.id,
                               ((uint64_t)e->frame.offset << 32) | e->src.streamBuf.id,
                               zero ? 1u : 0u};
    for (int i = 0; i < 5; i++) {
        h = (h ^ parts[i]) * 1099511628211ull;
        h ^= h >> 29;
    }
    h |= 1u;
    uint32_t at = (uint32_t)(h % VU_BATCH_SLOTS);
    for (uint32_t n = 0; n < VU_BATCH_SLOTS; n++, at = (at + 1u) % VU_BATCH_SLOTS) {
        if (s_batchStamp[at] != g_rdPerf.replay) {
            s_batchStamp[at] = g_rdPerf.replay;
            s_batchKey[at] = h;
            g_rdPerf.prepassBatches++;
            return;
        }
        if (s_batchKey[at] == h) {
            return;
        }
    }
}

/* one draw of entry e into the record (pass V's vertex and sprite stages,
 * pass T's stages): its VuCB with vu_tri.w = w, its draws' FrameCB, the
 * key, count points; false when it could not be recorded (the ring full, a
 * pipeline missing) */
static bool vuStageDraw(const VuPre *e, IcoVuCB *vcb, uint64_t dOff, const RdPipeKeyInt *key,
                        uint32_t w, uint32_t count)
{
    vcb->tri[3] = w;
    if (g_rdWin.first && g_rdWin.filter == 1) {
        /* the loss bisect's MASK_MARKS (vuDraw's): every triangle unmarked */
        memset(vcb->mark, 0, sizeof(vcb->mark));
    }
    const RhiBindGroup g1 = vuGroup(e->src.streamBuf, e->src.streamBufSize, e->src.streamOff,
                                    e->src.streamSize, &vcb->draw[0]);
    const uint64_t vOff = cbCopy(vcb, sizeof(*vcb), rhi_limits()->uniformAlign);
    const RhiPipeline p = rd__get_pipeline(key);
    if (!g1.id || vOff == ~0ull || (!p.id && !rd__pipeline_gathering())) {
        return false;
    }
    if (!p.id) {
        return true; /* only naming keys */
    }
    if (rd__vu_record_compute()) {
        /* a dispatch's point count is its DrawCB's aux0.z (vu_common.hlsli
           VU_PRE_CS): a DrawCB of its own, the pass's zeros but that */
        IcoDrawCB cb = s_preDrawCB;
        cb.aux0[2] = count;
        dOff = cbCopy(&cb, sizeof(cb), rhi_limits()->uniformAlign);
        if (dOff == ~0ull) {
            return false;
        }
    }
    const uint32_t offs[3] = {(uint32_t)dOff, (uint32_t)vOff, (uint32_t)e->src.bonesOff};
    recDrawGap(); /* under the stores: a pass of its own after the first */
    rd__set_pipeline(rd__replay_cl(), p, key);
    rd__bind_uniform(rd__replay_cl(), 0, e->frame); /* the command's draws' FrameCB */
    rhi_cmd_set_bind_group_offsets(rd__replay_cl(), 1, g1, offs, 3);
    if (g_rdWin.first && g_rdWin.drawLast && g_rdWin.passes == g_rdWin.last) {
        /* the draw note: the command's, its class the program's own
           entry (rd__win_vu_note) */
        g_rdVuCur.type = e->cmd->type;
        g_rdVuCur.prog = e->src.p.prog;
        g_rdVuCur.clip = e->src.p.clip;
        g_rdVuCur.batch = e->src.p.firstBatch;
        g_rdVuCur.index = NULL;
        g_rdVuCur.marks = NULL;
        g_rdVuCur.markCount = 0;
        g_rdVuCur.mesh = e->src.m ? e->src.m->name : NULL;
        rd__win_vu_note(0, key, vcb, e->src.vs, 0, e->first, count);
    }
    if (rd__vu_record_compute()) {
        rd__replay_dispatch(rd__replay_cl(), count); /* (count + 63) / 64 groups */
    } else {
        rd__replay_draw(rd__replay_cl(), count, 0, 1);
    }
    vuBatchNote(e, key);
    return true;
}

/* one of the two passes into the record's textures, rows [row0, row0 +
 * rows): begun on the targets (load DONT_CARE: the rows before row0 were
 * copied already), the shaders' mapping the slot buffer's rows (vu_common.hlsli
 * vu_rec_point_out), the scissor the rows drawn.  The render area is the
 * pass's own rows (rhi.h RhiRenderPassDesc.area): pass T's starts at row0,
 * so a tile-based GPU neither loads nor stores pass V's rows again (their
 * DONT_CARE contents would be written back as garbage; they are in the
 * buffer already, and no copy reads them from the textures after) */
/* The buffer the record passes store into under the stores: the slot's
 * record buffer, or under the self-test's STALE sabotage the sink (made on
 * demand at the record's size; the slot's own when it cannot be made, said
 * once: the sabotage then shows nothing) */
static RhiBuffer recStoreBuffer(void)
{
    const RhiBuffer own = s_recBuf[rd__ring_slot()];
    const uint32_t rows = s_recBufRows[rd__ring_slot()];
    if (s_preSabotage != RD_VU_SABOTAGE_STALE) {
        return own;
    }
    if (s_recSinkRows < rows) {
        if (s_recSink.id) {
            rhi_destroy_buffer(s_recSink);
        }
        s_recSink = rhi_create_buffer(
            &(RhiBufferDesc){recBytes(rows), RHI_BUF_STORAGE_READ | RHI_BUF_STORAGE_WRITE,
                             RHI_MEM_DEVICE, "rd vu record (the sabotage's sink)"});
        s_recSinkRows = s_recSink.id ? rows : 0u;
        if (!s_recSink.id) {
            rd__log("VU pre-pass: the STALE sabotage's sink (%llu KB) could not be made: the "
                    "record is stored into the slot's buffer",
                    (unsigned long long)(recBytes(rows) / 1024u));
        }
    }
    return s_recSink.id ? s_recSink : own;
}

/* the stores: the bracket's begin (after every earlier use of the buffer),
 * then a pass on the throwaway target alone where it is wanted
 * (rd_vu_rec_sink.h: the Intel driver row, the subpass read), without
 * attachments elsewhere (as v0.11.2), ICO_VU_REC_W x 1, its whole area; the
 * pass's default viewport and scissor stand (no point is rasterised:
 * RhiPipelineDesc.noRaster, the shaders' position outside the clip volume).
 * The compute dispatches: the compute bracket's begin alone (dispatches are
 * recorded outside render passes) */
static bool s_recDrawn; /* a draw in the open store pass (recDrawGap) */

static void recStorePassOpen(void)
{
    if (rd__vu_record_compute()) {
        if (!rhi_cmd_buffer_compute_begin(rd__replay_cl(), recStoreBuffer())) {
            static bool saidCompute; /* once a run */
            if (!saidCompute) {
                saidCompute = true;
                rd__log("VU pre-pass: the backend refused the compute bracket (%s): the "
                        "record's dispatches go unordered",
                        rhi_limits()->computeStores ? "the buffer" : "no compute stores");
            }
        }
        s_recDrawn = false;
        return;
    }
    /* the throwaway target the store pipelines name where it is wanted
     * (rd_vu_rec_sink.h), in its state before the bracket; {0} elsewhere:
     * the pass begins without an attachment, as v0.11.2's */
    const RhiTexture sink = rd__vu_rec_sink(rd__replay_cl());
    if (!rhi_cmd_buffer_store_begin(rd__replay_cl(), recStoreBuffer())) {
        static bool said; /* once a run */
        if (!said) {
            said = true;
            rd__log("VU pre-pass: the backend refused the stores' bracket (%s): the "
                    "record's passes go unordered",
                    rhi_limits()->vertexStores ? "the buffer" : "no vertex stores");
        }
    }
    RhiRenderPassDesc rp;
    memset(&rp, 0, sizeof(rp));
    rp.color[0].texture = sink;
    rp.color[0].load = RHI_LOAD_DONT_CARE;
    rp.color[0].store = RHI_STORE_DONT_CARE;
    rp.colorCount = sink.id ? 1u : 0u;
    rp.width = ICO_VU_REC_W;
    rp.height = 1;
    rp.area = (RhiRect){0, 0, ICO_VU_REC_W, 1};
    rhi_cmd_begin_render_pass(rd__replay_cl(), &rp);
    s_recDrawn = false;
}

/* Before each record draw under the stores (vuStageDraw, preBatchDraw),
 * ahead of its pipeline and groups, only under the validation layer
 * (RhiLimits.validationLayer): the second and later draws of a record pass
 * each get a pass of their own, the bracket's end and begin between them
 * (one barrier, the vertex shaders' stores before the next draw's).  The
 * draws of a pass write disjoint slots of the buffer (vuPrepassRun's step
 * 3: pass V's commands at vAt, each its vuPreVSlots; pass T's slots A, B
 * and C at tAt, each its vuPreTSlots, the two tick draws different lanes of
 * slot C; pass T reads only pass V's slots), which the memory model does
 * not order, so a release run draws them in one pass with no barrier; but
 * every draw binds the whole buffer at u6 and synchronisation validation
 * takes a descriptor's whole range as what the draw writes (it cannot see
 * the ranges are disjoint), so two draws in one pass would be a
 * write-after-write hazard to it.  The compute dispatches likewise: the
 * second and later of a pass each get the compute bracket's end and begin
 * before them (dispatches are unordered without a barrier, and their slots
 * as disjoint).  Nothing under the targets (the draws write colour
 * attachments, in rasterization order) */
static void recDrawGap(void)
{
    if (!s_groupPre || !rhi_limits()->validationLayer) {
        return;
    }
    if (s_recDrawn) {
        if (rd__vu_record_compute()) {
            (void)rhi_cmd_buffer_compute_end(rd__replay_cl(), recStoreBuffer());
        } else {
            rhi_cmd_end_render_pass(rd__replay_cl());
            (void)rhi_cmd_buffer_store_end(rd__replay_cl(), recStoreBuffer());
        }
        recStorePassOpen();
    }
    s_recDrawn = true;
}

/* the pass ring's colour field of a record pass (rd_passring.c): the
 * record's write, 0 targets, 1 stores, 2 compute dispatches */
static uint32_t recPassMode(void)
{
    return rd__vu_record_compute() ? 2u : rd__vu_record_buffered() ? 1u : 0u;
}

static void vuRecPassBegin(uint32_t row0, uint32_t rows)
{
    if (rd__vu_record_buffered()) {
        recStorePassOpen();
        s_groupPre = true;
        (void)row0;
        (void)rows;
        return;
    }
    for (uint32_t k = 0; k < ICO_VU_REC_PLANES; k++) {
        rd__transition(rd__replay_cl(), s_recTex[k], &s_recTexState[k], RHI_STATE_RENDER_TARGET);
    }
    RhiRenderPassDesc rp;
    memset(&rp, 0, sizeof(rp));
    for (uint32_t k = 0; k < ICO_VU_REC_PLANES; k++) {
        rp.color[k].texture = s_recTex[k];
        rp.color[k].load = RHI_LOAD_DONT_CARE;
        rp.color[k].store = RHI_STORE_STORE;
    }
    rp.colorCount = ICO_VU_REC_PLANES;
    rp.width = ICO_VU_REC_W;
    rp.height = row0 + rows;
    rp.area = (RhiRect){0, (int32_t)row0, ICO_VU_REC_W, rows};
    rhi_cmd_begin_render_pass(rd__replay_cl(), &rp);
    const RhiViewport vp = {0.0f, 0.0f, (float)ICO_VU_REC_W, (float)s_recBufRows[rd__ring_slot()],
                            0.0f, 1.0f};
    rhi_cmd_set_viewport(rd__replay_cl(), &vp);
    const RhiRect sc = {0, (int32_t)row0, ICO_VU_REC_W, rows};
    rhi_cmd_set_scissor(rd__replay_cl(), &sc);
}

/* The pass's end: under the stores the bracket's end (the stores visible
 * to every later read: rhi.h rhi_cmd_buffer_store_end); under the targets
 * the pass's rows of the planes into the slot's record buffer, plane after
 * plane (visible to the shaders after: rhi.h rhi_cmd_copy_texture_to_buffer),
 * not under muted (the loss bisect's window and the STALE sabotage: the
 * draws, or the copies, left out; under the stores the window leaves the
 * draws out and the sabotage stores into the sink, recStoreBuffer) */
static void vuRecPassEnd(uint32_t row0, uint32_t rows, bool muted)
{
    if (rd__vu_record_compute()) {
        /* no render pass: the compute bracket's end (the stores visible to
           every later read, compute ones too: rhi.h
           rhi_cmd_buffer_compute_end) */
        s_groupPre = false;
        (void)rhi_cmd_buffer_compute_end(rd__replay_cl(), recStoreBuffer());
        (void)row0;
        (void)rows;
        (void)muted;
        return;
    }
    rhi_cmd_end_render_pass(rd__replay_cl());
    if (rd__vu_record_buffered()) {
        s_groupPre = false;
        (void)rhi_cmd_buffer_store_end(rd__replay_cl(), recStoreBuffer());
        (void)row0;
        (void)rows;
        (void)muted;
        return;
    }
    const uint64_t plane = (uint64_t)s_recBufRows[rd__ring_slot()] * ICO_VU_REC_W * 16u;
    for (uint32_t k = 0; k < ICO_VU_REC_PLANES; k++) {
        rd__transition(rd__replay_cl(), s_recTex[k], &s_recTexState[k], RHI_STATE_COPY_SRC);
        const RhiRect region = {0, (int32_t)row0, ICO_VU_REC_W, rows};
        if (!muted) {
            rhi_cmd_copy_texture_to_buffer(
                rd__replay_cl(), s_recTex[k], RHI_ASPECT_COLOR, region, s_recBuf[rd__ring_slot()],
                plane * k + (uint64_t)row0 * ICO_VU_REC_W * 16u, ICO_VU_REC_W * 16u);
        }
    }
}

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
                      uint64_t streamOff, uint64_t streamSize, const IcoVuCB *vcb,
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

/* Whether command e's index list can be read by the keep stage through t0
 * (vu_stream): its stream's group binds the whole buffer from its start
 * (vuGroup's shared form: the stream 16-byte aligned within the device's
 * storage range), the list in the same buffer, 4-byte aligned, wholly in
 * that range; *u its first value in uint units */
static bool cmpSource(const VuPre *e, uint32_t *u)
{
    const VuSource *src = &e->src;
    const RdMeshRec *m = src->m;
    if (m == NULL || m->index == NULL || src->indexBuf.id != src->streamBuf.id ||
        (src->indexOff & 3u) != 0u) {
        return false;
    }
    uint64_t range = src->streamBufSize;
    const uint64_t maxRange = rhi_limits()->maxStorageRange;
    if (maxRange && range > maxRange) {
        range = maxRange & ~(uint64_t)15u;
    }
    if (src->streamOff + (src->streamSize ? src->streamSize : 16) > range ||
        (src->streamOff & 15u) || src->streamOff / 16u > UINT32_MAX) {
        return false; /* a group of its own at the stream: the list not in it */
    }
    const uint64_t end = src->indexOff + (uint64_t)m->indexCount * 4u;
    if (end > range || src->indexOff / 4u > UINT32_MAX - m->indexCount) {
        return false;
    }
    *u = (uint32_t)(src->indexOff / 4u);
    return true;
}

/* Pass K, the index compaction (rd_vu_compact.h): the plan of this
 * replay's mesh draws (each recorded mesh or skinned command's draws as
 * doVuDraw makes them: one over its batches, or a code 36 command's cut and
 * kick draws a batch, the sheets' ends as rd__vu_sheet_end gives them),
 * then a dispatch of the keep stage a planned draw, outside render passes
 * in the compute bracket, and the counters copied for the readback.  The
 * draws find their call by (pass, first, count) (cmpCall); one without
 * reads its own list */
static void vuCompactPass(void)
{
    if (!rd__vu_compact_active()) {
        return;
    }
    const uint32_t slot = rd__ring_slot();
    const RhiBuffer rec = s_recBuf[slot];
    if (!rec.id || s_recBufRows[slot] == 0u) {
        return;
    }
    const uint64_t plane = (uint64_t)s_recBufRows[slot] * ICO_VU_REC_W; /* texels */
    const uint64_t capValues = plane * 4u; /* the fourth plane's uint values */
    /* the values raised where the main shader's merge build reads the
       table (vu_merge_entry subtracts w); else as they are */
    const bool raise = g_rd.vuMerge && g_rd.vsMerge[RD_VS_VU_MAIN].id != 0;
    const RdVuCmpPlan *plan =
        rd__vu_compact_plan_begin(capValues > UINT32_MAX ? UINT32_MAX : (uint32_t)capValues, raise);
    const bool extended = rd__vu_extended();
    uint32_t srcU = 0;
    for (uint32_t i = 0; i < s_preN; i++) {
        VuPre *e = &s_pre[i];
        e->cmpFirst = plan->calls;
        e->cmpN = 0;
        if (!e->rec || e->particle || (e->cmd->type != RDC_MESH && e->cmd->type != RDC_SKINNED) ||
            (e->src.vcb.draw[2] & ICO_VU_PROBE) != 0u || !cmpSource(e, &srcU)) {
            continue;
        }
        const RdMeshRec *m = e->src.m;
        const RdVuPayload *p = &e->src.p;
#if ICO_DIAG179
        rd__vu_compact_diag_mesh(m->name); /* the test build's sub-steps name their draws */
#endif
        uint32_t last = p->firstBatch + p->batchCount;
        if (last > m->batchCount || p->batchCount == 0) {
            last = m->batchCount;
        }
        const uint8_t list0 = e->list == 0u ? 1u : 0u;
        if (p->clip != RD_VU_CLIP_SCISSOR) {
            const RdVuBatchRec *b0 = &m->batches[p->firstBatch], *b1 = &m->batches[last - 1];
            const uint32_t end = rd__vu_sheet_end(m, b1->firstIndex + b1->indexCount, extended);
            if (end > b0->firstIndex) {
                (void)rd__vu_compact_add(m->index, b0->firstIndex, end - b0->firstIndex,
                                         RD_VU_CMP_WHOLE, list0);
            }
        } else {
            for (uint32_t b = p->firstBatch; b < last; b++) {
                const RdVuBatchRec *br = &m->batches[b];
                const uint32_t end = rd__vu_sheet_end(m, br->firstIndex + br->indexCount, extended);
                if (end <= br->firstIndex) {
                    continue;
                }
                (void)rd__vu_compact_add(m->index, br->firstIndex, end - br->firstIndex,
                                         RD_VU_CMP_CUT, list0);
                (void)rd__vu_compact_add(m->index, br->firstIndex, end - br->firstIndex,
                                         RD_VU_CMP_KICK, list0);
            }
        }
        e->cmpN = plan->calls - e->cmpFirst;
    }
    if (plan->calls == 0u) {
        return;
    }
    const RhiCommandList cl = rd__replay_cl();
    const uint64_t ua = rhi_limits()->uniformAlign;
    const RhiPipeline pipe = rd__vu_compact_pipeline();
    /* the fourth plane's first value and the counts' first texel, from the
       record's start */
    const uint32_t head = (uint32_t)(3u * plane * 4u);
    const uint32_t counts = (uint32_t)(3u * plane) + rd_vu_cmp_counts_base(plan);
    if (!rd__vu_compact_lists_first(rec, head)) {
        for (uint32_t i = 0; i < s_preN; i++) {
            s_pre[i].cmpN = 0; /* the CPU could not write them: every draw its own list */
        }
        return;
    }
    /* the lists into the slot's own buffer even under the self-test's STALE
       sabotage (which stores pass V's and T's records into the sink): a
       stale record then draws an earlier picture, never a value outside
       the draws' own lists */
    const int sabotage = s_preSabotage;
    s_preSabotage = RD_VU_SABOTAGE_OFF;
    vuRecPassBegin(0, 0); /* the compute bracket: after pass T's stores */
    bool all = true;      /* every planned command dispatched (its counts written) */
    for (uint32_t i = 0; i < s_preN; i++) {
        VuPre *e = &s_pre[i];
        if (e->cmpN == 0u || !cmpSource(e, &srcU)) {
            continue;
        }
        IcoVuCB vcb = e->src.vcb;
        vuPreRecord(e, &vcb);
        const RhiBindGroup g1 = vuGroup(e->src.streamBuf, e->src.streamBufSize, e->src.streamOff,
                                        e->src.streamSize, &vcb.draw[0]);
        const uint64_t vOff = cbCopy(&vcb, sizeof(vcb), ua);
        bool ok = g1.id != 0 && vOff != ~0ull;
        for (uint32_t k = 0; ok && k < e->cmpN; k++) {
            const RdVuCmpCall *c = rd__vu_compact_call(e->cmpFirst + k);
            IcoDrawCB cb = s_preDrawCB;
            cb.aux0[0] = srcU + c->first;
            cb.aux0[1] = head + c->at;
            cb.aux0[2] = c->count / 3u;
            cb.aux0[3] = c->raise;
            cb.aux1[0] = c->pass == RD_VU_CMP_CUT    ? (uint32_t)ICO_VU_CUT_ONLY
                         : c->pass == RD_VU_CMP_KICK ? (uint32_t)ICO_VU_KICK_ONLY
                                                     : 0u;
            cb.aux1[1] = counts + c->group;
            cb.aux1[2] = c->list0;
            cb.aux1[3] = rd__vu_compact_aux_flags(); /* the tests' sabotage, the CPU's lists */
            const uint64_t dOff = cbCopy(&cb, sizeof(cb), ua);
            ok = dOff != ~0ull;
            if (ok) {
                const uint32_t offs[3] = {(uint32_t)dOff, (uint32_t)vOff,
                                          (uint32_t)e->src.bonesOff};
                recDrawGap(); /* under the validation layer: a bracket a dispatch */
                rd__set_pipeline(cl, pipe, NULL);
                rd__bind_uniform(cl, 0, e->frame);
                rhi_cmd_set_bind_group_offsets(cl, 1, g1, offs, 3);
                rhi_cmd_dispatch(cl, (c->count / 3u + 63u) / 64u, 1, 1);
            }
        }
        if (!ok) {
            /* a block not in the ring: the command's draws read their own
               lists (the stage did not write them) */
            e->cmpN = 0;
            all = false;
        }
    }
    vuRecPassEnd(0, 0, false);
    s_preSabotage = sabotage;
    /* every planned workgroup's counts texel; none where a command was not
       dispatched (its texels hold an earlier picture's, or nothing) */
    if (all) {
        rd__vu_compact_readback(cl, slot, rec, (uint64_t)counts * 16u, plan->groups);
        rd__vu_compact_check_copy(cl, rec, head, counts); /* its own start-up test's */
    }
    if (rd_vu_audit_on()) {
        /* the tests' bounds audit (rd_vu_audit.h): each dispatched list's
           expectation, then the plane's lists copied for its readback */
        for (uint32_t i = 0; i < s_preN; i++) {
            const VuPre *e = &s_pre[i];
            for (uint32_t k = 0; k < e->cmpN; k++) {
                const RdVuCmpCall *c = rd__vu_compact_call(e->cmpFirst + k);
                if (c != NULL) {
                    rd__vu_audit_call(slot, c->at, c->count, c->raise, e->src.m->index + c->first);
                }
            }
        }
        rd__vu_audit_copy(cl, slot, rec, (uint64_t)head * 4u, plan->used);
    }
}

/* The tests' bounds audit of the entries (rd_vu_audit.h): every recorded
 * mesh command's slots and the index values its draws read, the ranges
 * vuCompactPass plans (one over the batches, or a code 36 command's
 * batches one by one), with or without the compaction */
static void vuAuditEntries(void)
{
    if (!rd_vu_audit_on()) {
        return;
    }
    const uint64_t planeSlots = (uint64_t)s_recBufRows[rd__ring_slot()] * ICO_VU_REC_W;
    const bool extended = rd__vu_extended();
    for (uint32_t i = 0; i < s_preN; i++) {
        const VuPre *e = &s_pre[i];
        if (!e->rec || e->particle || (e->cmd->type != RDC_MESH && e->cmd->type != RDC_SKINNED) ||
            e->src.m == NULL || e->src.m->index == NULL) {
            continue;
        }
        const RdMeshRec *m = e->src.m;
        const RdVuPayload *p = &e->src.p;
        const RdVuAuditEntry ae = {
            i,          e->list,        m->name,  e->first, e->count,
            e->base,    vuPreVSlots(e), e->slotA, e->slotB, e->ticks ? e->slotC : ~0u,
            planeSlots, maxIndexValue()};
        uint32_t last = p->firstBatch + p->batchCount;
        if (last > m->batchCount || p->batchCount == 0) {
            last = m->batchCount;
        }
        if (last == 0u || p->firstBatch >= last) {
            continue;
        }
        const uint32_t b0 = p->clip != RD_VU_CLIP_SCISSOR ? p->firstBatch : 0u;
        for (uint32_t b = p->clip != RD_VU_CLIP_SCISSOR ? last - 1u : p->firstBatch; b < last;
             b++) {
            const RdVuBatchRec *bf = &m->batches[p->clip != RD_VU_CLIP_SCISSOR ? b0 : b];
            const RdVuBatchRec *bl = &m->batches[b];
            const uint32_t end = rd__vu_sheet_end(m, bl->firstIndex + bl->indexCount, extended);
            if (end > bf->firstIndex && end <= m->indexCount) {
                rd__vu_audit_entry(&ae, m->index + bf->firstIndex, end - bf->firstIndex);
            }
        }
    }
}

/* The tests' plain path A/B (rd_plain_ab.h): every prelit mesh command
 * recorded this replay, its vertices' record and its kicks' slots A, B
 * and (under the tick cameras) C copied for the readback and evaluated on the CPU from the VuCB of its
 * pre-pass draws, its FrameCB's and VuBoneCB's bytes in the ring and the
 * mesh's stream with its mark bytes after it (the bytes the ring or the
 * arena holds; draw.x counted from the stream's start), after pass T (the
 * bracket's end orders the passes' writes before the copies, as for the
 * zero-area cull's) */
static bool vuPlainAbEntry(const VuPre *e)
{
    return e->rec && !e->particle && e->cmd->type == RDC_MESH && e->src.vs == RD_VS_VU_PRELIT &&
           e->src.m != NULL && e->src.m->stream != NULL && e->count >= 3u;
}

/* the mesh's stream and its mark bytes after it, as a draw binds them, in
   one buffer of this file's (the check's and the plain draw's); NULL when
   it cannot be had */
static uint32_t (*s_abStream)[4];
static uint64_t s_abStreamCap;

static const uint32_t (*vuPlainStream(const RdMeshRec *m, uint32_t *qwOut))[4]
{
    const uint64_t vq = (uint64_t)m->vertexCount * m->qwPerVertex;
    const uint64_t qw = vq + rd__mesh_mark_qw(m);
    if (qw > UINT32_MAX) {
        return NULL;
    }
    if (qw > s_abStreamCap) {
        uint32_t (*g)[4] = realloc(s_abStream, (size_t)qw * 16u);
        if (g == NULL) {
            return NULL;
        }
        s_abStream = g;
        s_abStreamCap = qw;
    }
    memcpy(s_abStream, m->stream, (size_t)vq * 16u);
    rd__mesh_write_marks(m, (uint8_t *)(s_abStream + vq));
    *qwOut = (uint32_t)qw;
    return (const uint32_t (*)[4])s_abStream;
}

static void vuPlainAb(void)
{
    if (!rd_plain_ab_on()) {
        return;
    }
    const uint32_t slot = rd__ring_slot();
    uint64_t vertices = 0;
    for (uint32_t i = 0; i < s_preN; i++) {
        vertices += vuPlainAbEntry(&s_pre[i]) ? s_pre[i].count : 0u;
    }
    rd__plain_ab_slot_begin(slot, vertices > UINT32_MAX ? UINT32_MAX : (uint32_t)vertices);
    const uint64_t plane = (uint64_t)s_recBufRows[slot] * ICO_VU_REC_W;
    const uint8_t *ring = g_rd.ringMap[slot];
    for (uint32_t i = 0; i < s_preN && ring != NULL; i++) {
        const VuPre *e = &s_pre[i];
        if (!vuPlainAbEntry(e)) {
            continue;
        }
        const RdMeshRec *m = e->src.m;
        uint32_t qw = 0;
        const uint32_t (*stream)[4] = vuPlainStream(m, &qw);
        if (stream == NULL) {
            continue;
        }
        IcoVuCB vcb = e->src.vcb;
        vuPreRecord(e, &vcb);
        vcb.draw[0] = 0; /* the stream from its first qword */
        const RdPlainAbEntry ae = {
            e->base,
            e->count,
            e->slotA,
            e->slotB,
            e->ticks ? e->slotC : ~0u,
            &vcb,
            (const IcoFrameCB *)(const void *)(ring + e->frame.offset),
            (const uint32_t (*)[4])(const void *)(ring + e->src.bonesOff),
            stream,
            qw,
            e->zeroWord != 0u ? rd__vu_zero_gpu_word(e->zeroWord) : 0u,
            m->name,
        };
        rd__plain_ab_copy(rd__replay_cl(), slot, s_recBuf[slot], plane, &ae);
    }
}

/* The plain draw's commands of this replay (rd_plain_draw.h): every entry
 * the draws can take added with the bytes its record stages read (as
 * vuPlainAb takes them) and handed to the workers, after pass T; the first
 * draw that needs one joins them */
/* entry e as the plain draw's command: its inputs as its record stages read
   them (the mesh's own stream and marks), and its draws as doVuDraw makes
   them (the batches' range, a code 36 command's cut and kick draws), at
   most RD_PLAIN_VARS_MAX of them in vars */
static bool vuPlainCmdOf(const VuPre *e, const uint8_t *ring, IcoVuCB *vcb, RdPlainVarSpec *vars,
                         RdPlainCmd *c)
{
    const RdMeshRec *m = e->src.m;
    const uint64_t vq = (uint64_t)m->vertexCount * m->qwPerVertex;
    if (vq > UINT32_MAX || m->index == NULL) {
        return false;
    }
    *vcb = e->src.vcb;
    vuPreRecord(e, vcb);
    vcb->draw[0] = 0;
    uint32_t nVar = 0;
    const RdVuPayload *p = &e->src.p;
    uint32_t last = p->firstBatch + p->batchCount;
    if (last > m->batchCount || p->batchCount == 0) {
        last = m->batchCount;
    }
    const bool extended = rd__vu_extended();
    const uint32_t z = e->src.vcb.draw[2];
    if (p->firstBatch < last && p->clip != RD_VU_CLIP_SCISSOR) {
        const RdVuBatchRec *b0 = &m->batches[p->firstBatch], *b1 = &m->batches[last - 1];
        const uint32_t end = rd__vu_sheet_end(m, b1->firstIndex + b1->indexCount, extended);
        if (end > b0->firstIndex) {
            vars[nVar++] = (RdPlainVarSpec){b0->firstIndex, end - b0->firstIndex, z};
        }
    }
    for (uint32_t b = p->firstBatch; p->clip == RD_VU_CLIP_SCISSOR && b < last; b++) {
        const RdVuBatchRec *br = &m->batches[b];
        const uint32_t end = rd__vu_sheet_end(m, br->firstIndex + br->indexCount, extended);
        if (end <= br->firstIndex || nVar + 2u > RD_PLAIN_VARS_MAX) {
            continue;
        }
        vars[nVar++] = (RdPlainVarSpec){br->firstIndex, end - br->firstIndex, z | ICO_VU_CUT_ONLY};
        vars[nVar++] = (RdPlainVarSpec){br->firstIndex, end - br->firstIndex, z | ICO_VU_KICK_ONLY};
    }
    *c = (RdPlainCmd){
        e,
        vcb,
        (const IcoFrameCB *)(const void *)(ring + e->frame.offset),
        (const uint32_t (*)[4])(const void *)(ring + e->src.bonesOff),
        (const uint32_t (*)[4])(const void *)m->stream,
        (uint32_t)vq,
        m->kickMark,
        m->markCount,
        rd__mesh_mark_qw(m),
        e->zeroWord != 0u ? rd__vu_zero_gpu_word(e->zeroWord) : 0u,
        e->first,
        e->count,
        m->name,
        m->index,
        g_rd.vuMerge && g_rd.vsMerge[RD_VS_VU_MAIN].id != 0,
        vars,
        nVar,
    };
    return true;
}

/* The plain draw's commands of this replay (rd_plain_draw.h): every entry
 * the draws can take added with its draws and handed to the workers, after
 * pass K (the index compaction's plan known); the first draw that needs
 * one joins them.  An entry whose draws would not take the plain path is
 * decided here, before any evaluation, and counted by why: its draws read
 * a start-up self-test's replay (vuPlainHeld), the index compaction's lists
 * (the compaction plans them and vuDraw takes its list first), the
 * start-up set's pipelines still gathered, the loss bisect's window, the
 * tests' ICO_RD_PLAIN_DRAW_MAX reached */
static void vuPlainStart(void)
{
    if (!rd_plain_draw_on()) {
        return;
    }
    rd__plain_replay_begin();
    const uint8_t *ring = g_rd.ringMap[rd__ring_slot()];
    const bool compact = rd__vu_compact_active();
    for (uint32_t i = 0; i < s_preN && ring != NULL; i++) {
        const VuPre *e = &s_pre[i];
        if (!vuPlainAbEntry(e)) {
            continue;
        }
        IcoVuCB vcb;
        RdPlainVarSpec vars[RD_PLAIN_VARS_MAX];
        RdPlainCmd c;
        if (!vuPlainCmdOf(e, ring, &vcb, vars, &c)) {
            continue;
        }
        const int no = vuPlainHeld()              ? RD_PLAIN_NO_SELFTEST
                       : compact && e->cmpN != 0u ? RD_PLAIN_NO_COMPACT
                       : rd__pipeline_gathering() ? RD_PLAIN_NO_GATHER
                       : g_rdWin.first            ? RD_PLAIN_NO_WINDOW
                       : !rd__plain_cmd_takes()   ? RD_PLAIN_NO_MAX
                                                  : -1;
        if (no >= 0) {
            rd__plain_cmd_refuse(no, c.nVar);
            continue;
        }
        (void)rd__plain_cmd_add(&c);
    }
    rd__plain_eval_start();
}

/* The plain draw's command (rd_plain_draw.h): entry e evaluated on the CPU
 * once a replay from the bytes its record stages read (as vuPlainAb takes
 * them); false when it cannot be */
static bool vuPlainCmd(const VuPre *e)
{
    if (rd__plain_cmd_ready(e)) {
        return true;
    }
    const uint8_t *ring = g_rd.ringMap[rd__ring_slot()];
    IcoVuCB vcb;
    RdPlainVarSpec vars[RD_PLAIN_VARS_MAX];
    RdPlainCmd c;
    if (ring == NULL || !vuPlainCmdOf(e, ring, &vcb, vars, &c)) {
        return false;
    }
    c.nVar = 0; /* drawn by the render thread's own build */
    return rd__plain_cmd_set(&c);
}

static int vuNativeVerdict(const RdCmd *c, const VuSource *src, int *form, uint32_t *saved);
static int vuNativeVerdictSt(const RdCmd *c, const VuSource *src, const RdStateBlock *st,
                             const RdFrame *f, int *form, uint32_t *saved);

static void vuPrepassRun(const RdFrame *f, int keep)
{
    /* 1. every mesh, grid and particle command: its source, its vertices
     * or sprites, the FrameCB of its draws (the state block followed as
     * the walk does, replayFrame: rd__apply_state from the frame's start
     * state, and after a TARGET command the half pixel the walk adds to a
     * later SCENE target, rd__replay_scene_keeps_half; consecutive commands
     * of one target, size, offset, depth and picture share one) */
    RdStateBlock st = f->startState;
    const uint32_t headHalf = rd__replay_scene_head_half(f);
    RdUniform frame = {{0}, 0};
    uint32_t zeroWord = 0; /* the frame's lattice word (rd_vu_zero.h) and why none */
    int zeroWhy = RD_VU_ZERO_OFF;
    uint32_t frameKey[6];
    memset(frameKey, 0xFF, sizeof(frameKey));
    for (int l = rd__first_list(keep); l < RD_LIST_COUNT; l++) {
        const RdCmdList *list = &f->lists[l];
        for (uint32_t i = 0; i < list->count; i++) {
            const RdCmd *c = &list->cmds[i];
            if (rd__apply_state(&st, c)) {
                if (c->type == RDC_TARGET) {
                    rd__replay_scene_keeps_half(&st, l, headHalf);
                }
                continue;
            }
            if (c->type != RDC_MESH && c->type != RDC_SKINNED && c->type != RDC_GRID &&
                c->type != RDC_PARTICLES) {
                continue;
            }
            if (s_preN == s_preCap) {
                const uint32_t cap = s_preCap ? s_preCap * 2u : 256u;
                VuPre *grown = realloc(s_pre, (size_t)cap * sizeof(*grown));
                if (!grown) {
                    break; /* the rest drawn the old way */
                }
                s_pre = grown;
                s_preCap = cap;
            }
            VuPre *e = &s_pre[s_preN];
            memset(e, 0, sizeof(*e));
            if (!vuSource(f, c, &e->src)) {
                continue;
            }
            e->cmd = c;
            e->slotC = ~0u;
            e->list = (uint8_t)l;
            const uint32_t picture = (uint32_t)c->b[3] | ((uint32_t)c->b[6] << 8);
            const uint32_t fk[6] = {st.color, st.depth, st.gsW, st.gsH, st.useOffset, picture};
            if (memcmp(fk, frameKey, sizeof(fk)) != 0) {
                frame = rd__replay_vu_frame(&st, picture);
                zeroWord = rd__vu_zero_entry_word(&st, &zeroWhy);
                memcpy(frameKey, fk, sizeof(fk));
            }
            e->frame = frame;
            e->zeroWord = zeroWord;
            e->zeroWhy = (int8_t)zeroWhy;
            memcpy(e->frameKey, fk, sizeof(fk));
            if (c->type == RDC_PARTICLES) {
                e->zeroWord = 0; /* the sprites' own slots */
                e->particle = 1;
                e->count = e->src.p.vertsPerBatch;
                if (e->count && e->frame.group.id && rd_native_draw_mode() != RD_NATIVE_DRAW_OFF) {
                    /* the pre-pass's entries left (rd_native.h): no native form */
                    rd__native_left(RD_NATIVE_LEFT_PARTICLES, RD_NATIVE_LEFT_PROGRAM, e->count);
                }
            } else {
                e->preVs = rd__vu_pre_vs(e->src.vs);
                e->ticks = (e->src.vcb.draw[2] & ICO_VU_TICKS) != 0u;
                vuPreRange(c, &e->src, &e->first, &e->count);
                if (!e->preVs || e->count < 3u) {
                    e->count = 0; /* no triangle: the old way */
                }
                if (g_rd.vuBonesRing && !g_rd.vuPreBatch && c->type == RDC_SKINNED) {
                    /* issue 123's step 1 ([dev] vu_bones = ring) with the
                     * pre-pass's batches off: the one-an-entry pre-pass
                     * entries read the bones through VuBoneCB, the read
                     * step 1 replaces, so a skinned command takes its
                     * entry's ring build the old way (the batch builds
                     * read them through t5 already) */
                    e->count = 0;
                    static bool said; /* once a run */
                    if (!said) {
                        said = true;
                        rd__log("VU pre-pass: the skinned commands are drawn the old way, "
                                "through their entries' ring builds ([dev] vu_bones = ring with "
                                "the pre-pass's batches off: its own entries read VuBoneCB)");
                    }
                }
                /* the velocity's second record (vuVelWanted) */
                e->vel = e->count && vuVelWanted(f, c, &st, l) ? 1u : 0u;
                /* the zero-area cull's word kept where every reader of the
                   slots is tested (rd_vu_zero.h) */
                int keepWhy = zeroWhy;
                e->zeroWord =
                    rd__vu_zero_entry_keep(e->zeroWord, c->type == RDC_SKINNED, e->vel != 0u,
                                           (e->src.vcb.draw[2] & ICO_VU_PROBE) != 0u, &keepWhy);
                e->zeroWhy = (int8_t)keepWhy;
                /* a command the native draw takes (rd_native.h) needs no
                   record: left out of the pre-pass (not one whose velocity
                   the record gives, nor in a moment that holds the native
                   draw back; a draw the native path then refuses takes the
                   program's own entry) */
                const bool natCmd = vuNativeCmd(c->type, e->src.p.prog);
                /* what a draw could refuse that the command cannot know
                   here keeps it in the pre-pass: the skin check's picks
                   (made at the draw), a mesh or grid refused late before */
                const int natEarly = !natCmd ? -1
                                     : c->type == RDC_SKINNED && rd__vu_skin_check_on()
                                         ? RD_NATIVE_NO_SKIN
                                     : (e->src.m != NULL && e->src.m->nativeLate) ||
                                             (c->type == RDC_GRID && s_gridLate)
                                         ? RD_NATIVE_NO_LATE
                                         : -1;
                const int natHeld = natCmd && rd_native_draw_on() ? vuNativeHeld() : -1;
                int natForm = RD_NATIVE_FORM_OWN;
                uint32_t natSaved = 0;
                const bool natAsk = natEarly < 0 && e->count && !e->vel && natCmd &&
                                    rd_native_draw_on() && natHeld < 0;
                const int natWhy = natEarly >= 0 ? natEarly
                                   : natAsk
                                       ? vuNativeVerdictSt(c, &e->src, &st, f, &natForm, &natSaved)
                                       : -1;
                if (natAsk) {
                    /* kept for the command's draw (review L7) */
                    e->nativeHave = 1;
                    e->nativeForm = (uint8_t)natForm;
                    e->nativeWhy = (int8_t)natWhy;
                    e->nativeSaved = natSaved;
                    rd__native_verdict_note(true);
                }
                if (e->count && !e->vel && natCmd && rd_native_draw_on() && natHeld < 0 &&
                    natWhy < 0) {
                    rd__native_prepass_left(e->count);
                    e->count = 0;
                    e->nativeLeft = 1;
                }
                if (e->count && e->frame.group.id && rd_native_draw_mode() != RD_NATIVE_DRAW_OFF) {
                    /* what the pre-pass still records, by kind and why
                       (rd_native.h rd__native_left) */
                    const int why = !natCmd                ? RD_NATIVE_LEFT_PROGRAM
                                    : !rd_native_draw_on() ? RD_NATIVE_LEFT_COUNTED
                                    : e->vel               ? RD_NATIVE_LEFT_VELOCITY
                                    : natHeld >= 0         ? RD_NATIVE_LEFT_HELD
                                    : natWhy >= 0          ? RD_NATIVE_LEFT_NO + natWhy
                                                           : RD_NATIVE_LEFT_PROGRAM;
                    rd__native_left(natCmd                   ? (int)vuNativeKind(e->src.p.prog)
                                    : c->type == RDC_GRID    ? RD_NATIVE_KIND_GRID
                                    : c->type == RDC_SKINNED ? RD_NATIVE_KIND_SKIN
                                    : c->type == RDC_MESH
                                        ? (e->src.p.prog == RD_PROG_PRELIT ? RD_NATIVE_KIND_PRELIT
                                                                           : RD_NATIVE_KIND_LIT)
                                        : RD_NATIVE_LEFT_PARTICLES,
                                    why, e->count);
                }
            }
            if (!e->frame.group.id) {
                e->count = 0; /* no FrameCB for its target: the old way */
            }
            s_preN++;
        }
    }
    s_preReplay = g_rd.replayCounter;
    /* 2. the record's rows: pass V's (vertices, then sprites) and pass T's
     * (the kicks' slots) for the commands in order while both fit
     * RD_VU_REC_ROWS_MAX rows (the rest the old way); its size powers of two
     * from the least */
    uint64_t nv = 0, nt = 0;
    uint32_t taken = 0;
    for (uint32_t i = 0; i < s_preN; i++) {
        const VuPre *e = &s_pre[i];
        if (!e->count) {
            continue;
        }
        const uint64_t v = nv + vuPreVSlots(e), t = nt + vuPreTSlots(e);
        if ((uint64_t)vuRows(v) + vuRows(t) > RD_VU_REC_ROWS_MAX) {
            break;
        }
        nv = v;
        nt = t;
        taken = i + 1u;
    }
    /* the memory line's figures (rd_vu_rec_early.h rd_vu_record_memory):
       this picture's need, the rows held as it begins, the upload rings */
    {
        uint64_t ring = 0;
        for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
            ring += g_rd.ringCap[i];
        }
        rd__vu_rec_note(vuRows(nv) + vuRows(nt), s_recRows,
                        s_recRows ? recBytes(s_recRows) * RHI_FRAMES_IN_FLIGHT +
                                        (rd__vu_record_buffered() ? 0u : recBytes(s_recTexRows))
                                  : 0u,
                        ring);
    }
    if (nv == 0) {
        return;
    }
    if (rd__vu_record_skip(nv + nt)) {
        return; /* [dev] vu_prepass_min: every entry keeps rec 0, the old way */
    }
    const uint32_t rowsV = vuRows(nv), rowsT = vuRows(nt);
    uint32_t rows = s_recRows > RD_VU_REC_ROWS_MIN ? s_recRows : RD_VU_REC_ROWS_MIN;
    while (rows < rowsV + rowsT && rows < RD_VU_REC_ROWS_MAX) {
        rows *= 2u;
    }
    {
        uint32_t past = 0, want = 0;
        for (uint32_t i = 0; i < s_preN; i++) {
            want += s_pre[i].count != 0u;
            past += i >= taken && s_pre[i].count != 0u;
        }
        static bool logged; /* once a run */
        if (past && !logged) {
            logged = true;
            rd__log("VU pre-pass: a frame past the record's %u rows: %u of its %u VU commands "
                    "are drawn the old way (reported once)",
                    RD_VU_REC_ROWS_MAX, past, want);
        }
    }
    if (!recEnsure(rows)) {
        /* drawn the old way; tried once more at the next replay, then the
           pre-pass is off for the run (no allocation asked for again a
           replay) */
        if (++s_recFails >= 2u) {
            g_rd.vuPrepass = false;
            snprintf(g_rd.vuPrepassWhy, sizeof(g_rd.vuPrepassWhy),
                     "for the run: its record could not be made");
            rd__log("VU pre-pass: off for the run: the record (%u rows, %llu KB a frame slot) "
                    "could not be made twice; every VU draw the old way",
                    rows, (unsigned long long)(recBytes(rows) / 1024u));
        } else {
            static uint32_t s_lines; /* the first 8 */
            if (s_lines++ < 8u) {
                rd__log("VU pre-pass: the record (%u rows, %llu KB a frame slot) could not be "
                        "made: this replay draws the old way, the next tries once more",
                        rows, (unsigned long long)(recBytes(rows) / 1024u));
            }
        }
        return;
    }
    s_recFails = 0;
    /* 3. the slots: pass V's from texel 0, pass T's from row rowsV; a
     * command whose pipelines are all made is drawn into the record.  The
     * pipelines single-sampled whatever the last pass was (rd__get_pipeline's
     * drawKey) */
    const uint8_t samples = g_rd.passSamples;
    g_rd.passSamples = 1;
    s_preT.pipes0 = rd__now_ms();
    const uint32_t t0 = rowsV * ICO_VU_REC_W;
    uint32_t vAt = 0, tAt = t0, vEnd = 0, tEnd = t0;
    for (uint32_t i = 0; i < taken; i++) {
        VuPre *e = &s_pre[i];
        if (!e->count) {
            continue;
        }
        if (e->particle) {
            e->slotA = vAt;
            e->slotB = vAt + e->count;
        } else {
            const uint32_t k = e->count - 2u;
            e->base = vAt;
            e->prevBase = vAt + e->count; /* e->vel: the second record (vuPreVSlots) */
            e->slotA = tAt;
            e->slotB = tAt + k;
            e->slotC = e->ticks ? tAt + 2u * k : ~0u;
            tAt += vuPreTSlots(e);
        }
        vAt += vuPreVSlots(e);
        /* the stages' pipelines, looked up once a (pre-pass entry, rule
           stage, ticks) this pre-pass: the keys are a function of those
           alone (rd_walk_cost.h, the pre-pass's memo) */
        PreLookCtx lx;
        lx.e = e;
        lx.built = false;
        const uint32_t nk = vuPreKeyCount(e);
        const uint32_t tuple = e->particle ? 1u : ((uint32_t)e->preVs << 2 | (e->ticks ? 2u : 0u));
        const uint8_t ruleVs = e->particle ? 0u : rd__vu_zero_rule_vs(e->zeroWord);
        uint32_t failed = nk;
        const bool made =
            rd_pre_memo_made(&s_preMemo, tuple, ruleVs, nk, preLook, preNote, &lx, &failed);
        if (!made && failed < nk) {
            static bool logged; /* once a run */
            if (!logged) {
                logged = true;
                rd__log("VU pre-pass: the pipeline of %s could not be made: its commands are "
                        "drawn the old way (reported once)",
                        rd__vs_name(preLookKey(&lx, failed)->vs));
            }
        }
        if (!made) {
            continue;
        }
        e->rec = 1;
        vEnd = vAt;
        tEnd = e->particle ? tEnd : tAt;
    }
    s_preT.pipes1 = rd__now_ms();
    {
        /* the pre-pass's work this replay (rd_native.h's line, both runs) */
        uint64_t vs = 0, ts = 0, verts = 0;
        uint32_t ents = 0;
        for (uint32_t i = 0; i < taken; i++) {
            if (s_pre[i].rec) {
                ents++;
                verts += s_pre[i].particle ? 0u : s_pre[i].count;
                vs += vuPreVSlots(&s_pre[i]);
                ts += vuPreTSlots(&s_pre[i]);
            }
        }
        rd__native_prepass(ents, verts, (vs + ts) * ICO_VU_REC_PLANES * 16u);
    }
    const uint32_t usedV = vuRows(vEnd), usedT = vuRows((uint64_t)tEnd - t0);
    /* the draws' DrawCB (b1 of group 1; no record stage reads it) */
    const uint64_t ua = rhi_limits()->uniformAlign;
    memset(&s_preDrawCB, 0, sizeof(s_preDrawCB));
    const uint64_t dOff = usedV ? cbCopy(&s_preDrawCB, sizeof(s_preDrawCB), ua) : ~0ull;
    if (dOff == ~0ull) {
        for (uint32_t i = 0; i < s_preN; i++) {
            s_pre[i].rec = 0; /* the ring is full: drawn the old way */
        }
        g_rd.passSamples = samples;
        return;
    }
    /* 4. pass V: a draw a mesh or grid command (its vertices), two a
     * particle command (its slots A and B).  A piece of the GPU timing (rd_perf.c
     * rd__perf_pass) with its copies; the pass ring's entry (rd_passring.h
     * RD_PASSK_VU_PRE: the rows drawn and the vertices); the loss bisect's
     * pass window numbers it pass 1 (rd_window.c): outside the window its
     * draws and copies are left out, and the slot's record buffer keeps what
     * an earlier replay of the frame wrote */
    uint32_t verts = 0, sprites = 0, draws = 0, triSlots = 0, passes = 0;
    uint32_t vertDraws = 0;
    rd__perf_pass(rd__replay_cl(), RD_PERF_PASS_PREPASS, RD_PERF_ID_RECORD, ICO_VU_REC_W, usedV,
                  -1);
    rhi_cmd_checkpoint(rd__replay_cl(),
                       rd__replay_pass_push(RD_PASSK_VU_PRE, recPassMode(), ICO_VU_REC_W, usedV, 0,
                                            vEnd, 0, 0, -1));
    bool muted = rd__win_muted();
    vuVelReserve(); /* the second records' entries */
    vuRecPassBegin(0, usedV);
    const bool batched = g_rd.vuPreBatch;
    uint32_t entryDraws = 0;
    for (uint32_t i = 0; batched && i < s_preN; i++) {
        /* the batches' items (one an entry, two a particle command), then
         * their draws */
        VuPre *e = &s_pre[i];
        if (!e->rec) {
            continue;
        }
        IcoVuCB vcb = e->src.vcb;
        vuPreRecord(e, &vcb);
        PreItem it[2];
        if (e->particle) {
            /* the sprite stage, slot A then slot B */
            const RdPipeKeyInt key = rd__vu_stage_key(RD_VS_VU_PARTICLE_PRE, 0xF);
            if (!preItemsReserve(2) || !preItem(e, &vcb, &key, 0, e->count, &it[0]) ||
                !preItem(e, &vcb, &key, 1, e->count, &it[1])) {
                e->rec = 0; /* drawn the old way */
                continue;
            }
            for (uint32_t k = 0; k < 2; k++) {
                it[k].seq = s_itemN;
                s_items[s_itemN++] = it[k];
            }
            continue;
        }
        if (s_preSabotage == RD_VU_SABOTAGE_VERTEX && vertDraws == 0) {
            vcb.rec[0] += 1u; /* rd_vuprepass_selftest's sabotage: written a texel on */
        }
        const RdPipeKeyInt key = rd__vu_pre_key(e->preVs);
        if (!preItemsReserve(1) || !preItem(e, &vcb, &key, 0, e->count, &it[0])) {
            e->rec = 0; /* drawn the old way */
            continue;
        }
        it[0].seq = s_itemN;
        s_items[s_itemN++] = it[0];
        vertDraws++;
        VuPre *pv = vuVelClone(f, i); /* the velocity's second record */
        if (pv) {
            IcoVuCB vp = pv->src.vcb;
            vuPreRecord(pv, &vp);
            if (preItemsReserve(1) && preItem(pv, &vp, &key, 0, pv->count, &it[1])) {
                it[1].seq = s_itemN;
                s_items[s_itemN++] = it[1];
            } else {
                e->vel = 0;
            }
        }
    }
    if (batched) {
        draws += preBatchesDraw();
        for (uint32_t i = 0; i < s_preN && i < s_velPreCap; i++) {
            if (s_pre[i].vel && !s_velPre[i].rec) {
                s_pre[i].vel = 0; /* its batch could not be drawn */
            }
        }
        for (uint32_t i = 0; i < s_preN; i++) {
            const VuPre *e = &s_pre[i];
            if (e->rec) {
                sprites += e->particle ? e->count : 0u;
                verts += e->particle ? 0u : e->count;
                entryDraws += e->particle ? 2u : 1u;
            }
        }
    }
    for (uint32_t i = 0; !batched && i < s_preN; i++) {
        VuPre *e = &s_pre[i];
        if (!e->rec) {
            continue;
        }
        IcoVuCB vcb = e->src.vcb;
        vuPreRecord(e, &vcb);
        if (e->particle) {
            /* the sprite stage, slot A then slot B */
            const RdPipeKeyInt key = rd__vu_stage_key(RD_VS_VU_PARTICLE_PRE, 0xF);
            if (!vuStageDraw(e, &vcb, dOff, &key, 0, e->count) ||
                !vuStageDraw(e, &vcb, dOff, &key, 1, e->count)) {
                e->rec = 0; /* drawn the old way */
                continue;
            }
            sprites += e->count;
            draws += 2;
            continue;
        }
        if (s_preSabotage == RD_VU_SABOTAGE_VERTEX && vertDraws == 0) {
            vcb.rec[0] += 1u; /* rd_vuprepass_selftest's sabotage: written a texel on */
        }
        const RdPipeKeyInt key = rd__vu_pre_key(e->preVs);
        if (!vuStageDraw(e, &vcb, dOff, &key, 0, e->count)) {
            e->rec = 0; /* drawn the old way */
            continue;
        }
        verts += e->count;
        vertDraws++;
        draws++;
        VuPre *pv = vuVelClone(f, i); /* the velocity's second record */
        if (pv) {
            IcoVuCB vp = pv->src.vcb;
            vuPreRecord(pv, &vp);
            if (vuStageDraw(pv, &vp, dOff, &key, 0, pv->count)) {
                draws++;
            } else {
                e->vel = 0;
            }
        }
    }
    vuRecPassEnd(0, usedV, muted || s_preSabotage == RD_VU_SABOTAGE_STALE);
    passes++;
    /* 5. pass T over the vertex records in the buffer: per mesh or grid
     * command the rule stage (slot A), the tick stage under the masks R and
     * G (slot C: ticks 0 and 1), the planes stage (slot B), a point a kick;
     * its piece, its pass ring entry (RD_PASSK_VU_TRI: the rows drawn and
     * the slots), pass 2 of the loss bisect's window; its copies */
    if (usedT) {
        rd__perf_pass(rd__replay_cl(), RD_PERF_PASS_PREPASS, RD_PERF_ID_RECORD, ICO_VU_REC_W, usedT,
                      -1);
        rhi_cmd_checkpoint(rd__replay_cl(),
                           rd__replay_pass_push(RD_PASSK_VU_TRI, recPassMode(), ICO_VU_REC_W, usedT,
                                                0, tEnd - t0, 0, 0, -1));
        muted = rd__win_muted();
        vuRecPassBegin(rowsV, usedT);
        bool firstTri = true;
        for (uint32_t i = 0; batched && i < s_preN; i++) {
            /* the batches' items: the rule, tick (R, G) and planes stages
             * of each command, then their draws */
            VuPre *e = &s_pre[i];
            if (!e->rec || e->particle) {
                continue;
            }
            IcoVuCB vcb = e->src.vcb;
            vuPreRecord(e, &vcb);
            const uint32_t kicks = e->count - 2u;
            IcoVuCB rule = vcb;
            if (s_preSabotage == RD_VU_SABOTAGE_TRI && firstTri) {
                rule.tri[0] += 1u; /* the self-test's sabotage: slot A written a slot on */
            }
            firstTri = false;
            PreItem it[4];
            uint32_t n = 0;
            const RdPipeKeyInt kr = rd__vu_stage_key(rd__vu_zero_rule_vs(e->zeroWord), 0xF);
            /* vu_tri.w of the rule stage: the zero-area cull's word */
            bool ok = preItemsReserve(4) &&
                      preItem(e, &rule, &kr, rd__vu_zero_gpu_word(e->zeroWord), kicks, &it[n++]);
            if (ok && e->ticks) {
                IcoVuCB tick = vcb;
                if (s_preSabotage == RD_VU_SABOTAGE_TICKS) {
                    /* the self-test's sabotage: tick 1 tested at tick 0's
                       camera */
                    memcpy(tick.ticks[4], tick.ticks[0], 4 * sizeof(tick.ticks[0]));
                }
                const RdPipeKeyInt k0 = rd__vu_stage_key(RD_VS_VU_TRI_TICK_PRE, 0x1);
                const RdPipeKeyInt k1 = rd__vu_stage_key(RD_VS_VU_TRI_TICK_PRE, 0x2);
                ok = preItem(e, &tick, &k0, 0, kicks, &it[n++]) &&
                     preItem(e, &tick, &k1, 1, kicks, &it[n++]);
            }
            const RdPipeKeyInt kp = rd__vu_stage_key(RD_VS_VU_TRI_PLANES_PRE, 0xF);
            ok = ok && preItem(e, &vcb, &kp, 0, kicks, &it[n++]);
            if (!ok) {
                e->rec = 0; /* drawn the old way (its vertices' slots unread) */
                continue;
            }
            for (uint32_t k = 0; k < n; k++) {
                it[k].seq = s_itemN;
                s_items[s_itemN++] = it[k];
            }
        }
        if (batched) {
            draws += preBatchesDraw();
            for (uint32_t i = 0; i < s_preN; i++) {
                const VuPre *e = &s_pre[i];
                if (e->rec && !e->particle) {
                    entryDraws += e->ticks ? 4u : 2u;
                    triSlots += vuPreTSlots(e);
                }
            }
        }
        for (uint32_t i = 0; !batched && i < s_preN; i++) {
            VuPre *e = &s_pre[i];
            if (!e->rec || e->particle) {
                continue;
            }
            IcoVuCB vcb = e->src.vcb;
            vuPreRecord(e, &vcb);
            const uint32_t kicks = e->count - 2u;
            IcoVuCB rule = vcb;
            if (s_preSabotage == RD_VU_SABOTAGE_TRI && firstTri) {
                rule.tri[0] += 1u; /* the self-test's sabotage: slot A written a slot on */
            }
            firstTri = false;
            const RdPipeKeyInt kr = rd__vu_stage_key(rd__vu_zero_rule_vs(e->zeroWord), 0xF);
            bool ok = vuStageDraw(e, &rule, dOff, &kr, rd__vu_zero_gpu_word(e->zeroWord), kicks);
            if (ok && e->ticks) {
                IcoVuCB tick = vcb;
                if (s_preSabotage == RD_VU_SABOTAGE_TICKS) {
                    /* the self-test's sabotage: tick 1 tested at tick 0's
                       camera */
                    memcpy(tick.ticks[4], tick.ticks[0], 4 * sizeof(tick.ticks[0]));
                }
                const RdPipeKeyInt k0 = rd__vu_stage_key(RD_VS_VU_TRI_TICK_PRE, 0x1);
                const RdPipeKeyInt k1 = rd__vu_stage_key(RD_VS_VU_TRI_TICK_PRE, 0x2);
                ok = vuStageDraw(e, &tick, dOff, &k0, 0, kicks) &&
                     vuStageDraw(e, &tick, dOff, &k1, 1, kicks);
                draws += ok ? 2u : 0u;
            }
            const RdPipeKeyInt kp = rd__vu_stage_key(RD_VS_VU_TRI_PLANES_PRE, 0xF);
            ok = ok && vuStageDraw(e, &vcb, dOff, &kp, 0, kicks);
            if (!ok) {
                e->rec = 0; /* drawn the old way (its vertices' slots unread) */
                continue;
            }
            draws += 2;
            triSlots += vuPreTSlots(e);
        }
        vuRecPassEnd(rowsV, usedT, muted || s_preSabotage == RD_VU_SABOTAGE_STALE);
        passes++;
        /* the zero-area cull (rd_vu_zero.h): the probation's count of the
           pictures it marks, and the checks (the self-test's and the tests'
           alone): the entries' slot A and vertices copied for the readback
           (not in a muted pass, nor the sabotage's sink) */
        bool zCulling = false;
        for (uint32_t i = 0; i < s_preN && !zCulling; i++) {
            zCulling = s_pre[i].rec && s_pre[i].zeroWord != 0u;
        }
        rd__vu_zero_picture(zCulling);
        bool zAll = false;
        if (!muted && s_preSabotage != RD_VU_SABOTAGE_STALE && rd__vu_zero_check_now(&zAll)) {
            const uint32_t slot = rd__ring_slot();
            const uint64_t plane = (uint64_t)s_recBufRows[slot] * ICO_VU_REC_W;
            for (uint32_t i = 0; i < s_preN; i++) {
                const VuPre *e = &s_pre[i];
                if (!e->rec || e->particle) {
                    continue;
                }
                IcoVuCB rv = e->src.vcb;
                vuTriRule(e->src.vs, &rv);
                rd__vu_zero_copy(rd__replay_cl(), slot, s_recBuf[slot], plane, e->base, e->count,
                                 e->slotA, rv.rec[3] & ICO_VU_CLIP_MASK, e->zeroWord);
            }
        }
        if (!muted && s_preSabotage != RD_VU_SABOTAGE_STALE) {
            vuPlainAb(); /* the tests' plain path A/B (rd_plain_ab.h) */
        }
        /* 6. pass K: the index compaction (rd_vu_compact.h), its own
         * bracket after pass T's (the stage reads slots A and C) */
        vuCompactPass();
        if (!muted && s_preSabotage != RD_VU_SABOTAGE_STALE) {
            /* the plain draw's evaluation (rd_plain_draw.h): after the
               compaction's plan, which decides the draws it takes */
            vuPlainStart();
        }
        vuAuditEntries(); /* the tests' bounds audit (rd_vu_audit.h) */
    }
    g_rd.passSamples = samples;
    g_rdPerf.vuPrePasses = passes;
    g_rdPerf.vuPreVertices = verts;
    g_rdPerf.vuPreSprites = sprites;
    g_rdPerf.vuTriSlots = triSlots;
    /* the draws made: one a batch under g_rd.vuPreBatch, else one an
       entry and stage (s_preEntryDraws either way) */
    g_rdPerf.vuPreDraws = draws;
    s_preEntryDraws = batched ? entryDraws : draws;
}

/* rd__gpu_shutdown: the record's textures and buffers, the entries */
static void vuMergeFree(void); /* the draw merge's modules (below) */

void rd__vu_prepass_shutdown(void)
{
    /* the zero block and an unflushed run name the ring of this context:
     * the next context's replays count from 1 again (s_zeroBonesFor) */
    s_zeroBonesFor = 0;
    s_zeroBones = 0;
    s_run.n = 0;
    recFree();
    rd__vu_rec_sink_free(); /* the store passes' throwaway target */
    s_groupPre = false;
    rd__vu_compact_shutdown(); /* its pipeline before the store layout (rd_vu_compact.h) */
    rd__vu_record_shutdown();  /* the store builds and their layout */
    rd__vu_zero_shutdown();    /* the zero-area cull's read back buffers (rd_vu_zero.h) */
    rd__plain_ab_shutdown();   /* the tests' plain path A/B's (rd_plain_ab.h) */
    rd__plain_draw_shutdown(); /* the tests' plain draw's (rd_plain_draw.h) */
    memset(&s_plainRun, 0, sizeof(s_plainRun)); /* the plain draws' run */
    rd__nd_shutdown();  /* the discard-free twins' modules (rd_nodiscard.h) */
    rd__fps_shutdown(); /* the fast pixel build's modules (rd_fastps.h) */
    for (int v = 0; v < RD_VS_COUNT; v++) {
        if (g_rd.vsBatch[v].id) {
            rhi_destroy_shader(g_rd.vsBatch[v]);
        }
        g_rd.vsBatch[v] = (RhiShader){0};
    }
    g_rd.vuPreBatch = false;
    vuMergeFree();
    free(s_items);
    free(s_itemOrder);
    s_items = NULL;
    s_itemOrder = NULL;
    s_itemCap = s_itemN = 0;
    if (s_recNull.id) {
        rhi_destroy_buffer(s_recNull);
    }
    s_recNull = (RhiBuffer){0};
    free(s_pre);
    s_pre = NULL;
    s_preCap = s_preN = s_preAt = 0;
    s_preReplay = 0;
    /* the velocity pass's notes and second records, its texture and
       pipeline (rd_velocity.c) */
    free(s_velItems);
    free(s_velPre);
    s_velItems = NULL;
    s_velPre = NULL;
    s_velCap = s_velN = s_velPreCap = 0;
    memset(&s_vel, 0, sizeof(s_vel));
    s_velArm = NULL;
    rd__velocity_shutdown();
}

/* rd_set_vu_prepass_off's reason ("" none) */
static char s_preHostWhy[128];

void rd_set_vu_prepass_off(const char *reason)
{
    snprintf(s_preHostWhy, sizeof(s_preHostWhy), "%s", reason != NULL ? reason : "");
}

bool rd_vu_prepass_on(void)
{
    return g_rd.vuPrepass;
}

/* how the pre-pass draws (rd__vu_prepass_init's line) */
static char s_preBatchWhy[192];

/* The pre-pass's batches (g_rd.vuPreBatch) with the pre-pass on: the batch
 * builds of the ten pre-pass entries and the four record stages
 * (vu_X_pre_vs's is vu_X_batch_pre_vs), unless [dev] vu_prepass_batch =
 * false (ICO_RD_VU_PREPASS_BATCH=0); one missing keeps one draw an entry.
 * Before any pipeline (the keys are the same either way, rd_pipeline.c) */
static void preBatchInit(void)
{
    for (int v = 0; v < RD_VS_COUNT; v++) {
        if (g_rd.vsBatch[v].id) {
            rhi_destroy_shader(g_rd.vsBatch[v]);
        }
        g_rd.vsBatch[v] = (RhiShader){0};
    }
    g_rd.vuPreBatch = false;
    const char *env = getenv("ICO_RD_VU_PREPASS_BATCH");
    if (env && strcmp(env, "0") == 0) {
        snprintf(s_preBatchWhy, sizeof(s_preBatchWhy),
                 "one an entry and stage ([dev] vu_prepass_batch = false, "
                 "ICO_RD_VU_PREPASS_BATCH=0)");
        return;
    }
    if (!g_rd.vuPrepass) {
        s_preBatchWhy[0] = '\0';
        return;
    }
    /* counted into the start-up set's progress (rd_shader_plan.c) */
    uint32_t planned = 0;
    for (int v = 0; v < RD_VS_COUNT; v++) {
        planned += rd__vs_is_vu_pre((uint8_t)v) || rd__vs_is_vu_stage((uint8_t)v) ? 1u : 0u;
    }
    rhi_plan_shaders(planned);
    bool ok = true;
    for (int v = 0; v < RD_VS_COUNT && ok; v++) {
        if (!rd__vs_is_vu_pre((uint8_t)v) && !rd__vs_is_vu_stage((uint8_t)v)) {
            continue;
        }
        /* vu_X_pre_vs -> vu_X_batch_pre_vs */
        const char *e = rd__vs_name((uint8_t)v);
        const size_t n = strlen(e);
        char name[64];
        if (n < 7 || strcmp(e + n - 7, "_pre_vs") != 0) {
            ok = false;
            break;
        }
        snprintf(name, sizeof(name), "%.*s_batch_pre_vs", (int)(n - 7), e);
        g_rd.vsBatch[v] = rd__make_shader(name);
        if (!g_rd.vsBatch[v].id) {
            rd__log("VU pre-pass: %s could not be made: its draws are one an entry", name);
            ok = false;
        }
    }
    if (!ok) {
        for (int v = 0; v < RD_VS_COUNT; v++) {
            if (g_rd.vsBatch[v].id) {
                rhi_destroy_shader(g_rd.vsBatch[v]);
            }
            g_rd.vsBatch[v] = (RhiShader){0};
        }
        snprintf(s_preBatchWhy, sizeof(s_preBatchWhy),
                 "one an entry and stage (a batch module could not be made)");
        return;
    }
    g_rd.vuPreBatch = true;
    snprintf(s_preBatchWhy, sizeof(s_preBatchWhy),
             "batched: one point draw a run of up to %u entries with the same stage, FrameCB and "
             "group 1 ([dev] vu_prepass_batch = false: one an entry and stage)",
             RD_VU_PRE_BATCH_MAX);
}

/* ------------------------------------------------------- the draw merge
 * docs/port/VU1_PROGRAMS.md, "The draw merge".  g_rd.vuMerge: every draw
 * of a mesh or grid program's entry and of vu_main_vs goes through the
 * program's merge build (vsMerge: vu_X_merge_vs, vu_X_merge_plain_vs where
 * the fallback takes the plain variant, vu_merge_main_vs), which reads its
 * VuCB and VuBoneCB through t5 by a table (vu_common.hlsli vu_merge_entry),
 * so consecutive draws with the same state are one indexed draw (vuDraw,
 * vuRunTake, rd__replay_vu_flush).  Off: [dev] vu_merge = false
 * (ICO_RD_VU_MERGE=0) or a merge module missing.  On Direct3D 11 a module
 * is only its description here (rhi_create_shader: FXC compiles it in the
 * pipeline workers at the first pipeline that uses it), so a build FXC
 * refuses shows as that pipeline's failure line, its draws skipped as any
 * failed key's (rd_pipeline.c keepPipeline names the merge build and the
 * setting that avoids it).  Before any pipeline (the keys are the same
 * either way, rd_pipeline.c) */
static char s_mergeWhy[288];

/* the mesh and grid programs' entries and the main shader with a merge
 * build (the skinned programs and the particles have none: their draws are
 * drawn one a command) */
static const uint8_t kMergeVs[] = {RD_VS_VU_PRELIT,    RD_VS_VU_LIT,  RD_VS_VU_LIT_SPEC,
                                   RD_VS_VU_REFLECT,   RD_VS_VU_GRID, RD_VS_VU_GRID_LIT,
                                   RD_VS_VU_GRID_SPEC, RD_VS_VU_MAIN};

void rd__vu_merge_name(uint8_t vs, bool plain, char *out, size_t size)
{
    if (vs == RD_VS_VU_MAIN) {
        snprintf(out, size, "vu_merge_main_vs");
        return;
    }
    /* vu_X_vs -> vu_X_merge_vs, vu_X_merge_plain_vs */
    const char *e = rd__vs_name(vs);
    const size_t n = strlen(e);
    snprintf(out, size, "%.*s_merge%s_vs", (int)(n > 3 ? n - 3 : 0), e, plain ? "_plain" : "");
}

const char *rd__vu_merge_text(void)
{
    return g_rd.vuMerge ? "on" : "off";
}

const char *rd__vu_fuse_text(void)
{
    return g_rd.vuFuse ? "on" : "off";
}

static void vuMergeFree(void)
{
    for (int v = 0; v < RD_VS_COUNT; v++) {
        if (g_rd.vsMerge[v].id) {
            rhi_destroy_shader(g_rd.vsMerge[v]);
        }
        g_rd.vsMerge[v] = (RhiShader){0};
    }
    g_rd.vuMerge = false;
    g_rd.vuFuse = false;
}

/* the fallback (rd_internal.h rd__vu_merge_build_failed): the build the
 * driver refused, noted until the next replay begins */
static bool s_mergeOffPending;
static char s_mergeOffBuild[64];

void rd__vu_merge_build_failed(const char *build)
{
    if (!g_rd.vuMerge || s_mergeOffPending) {
        return;
    }
    s_mergeOffPending = true;
    snprintf(s_mergeOffBuild, sizeof(s_mergeOffBuild), "%s", build && build[0] ? build : "?");
}

static const char *backendWords(void)
{
    switch (rhi_backend()) {
    case RHI_BACKEND_D3D11:
        return "Direct3D 11";
    case RHI_BACKEND_D3D12:
        return "Direct3D 12";
    case RHI_BACKEND_OPENGL:
        return "OpenGL";
    default:
        return "Vulkan";
    }
}

void rd__vu_merge_fallback(void)
{
    if (!s_mergeOffPending) {
        return;
    }
    s_mergeOffPending = false;
    if (!g_rd.vuMerge) {
        return;
    }
    /* no list of an earlier replay holds a pipeline or a merge build
       destroyed here; the start-up set's keys are made again on first use */
    rhi_wait_idle();
    rd__pipeline_cache_clear();
    vuMergeFree();
    snprintf(s_mergeWhy, sizeof(s_mergeWhy),
             "off: the driver could not compile %s (%s); one GPU draw a VU draw from here",
             s_mergeOffBuild, backendWords());
    rd__log("VU merge: %s", s_mergeWhy);
}

static void vuMergeInit(void)
{
    vuMergeFree();
    s_mergeOffPending = false;
    const char *env = getenv("ICO_RD_VU_MERGE");
    if (env && strcmp(env, "0") == 0) {
        snprintf(s_mergeWhy, sizeof(s_mergeWhy),
                 "off ([dev] vu_merge = false, ICO_RD_VU_MERGE=0): one GPU draw a VU draw");
    } else {
        bool ok = true;
        rhi_plan_shaders((uint32_t)sizeof(kMergeVs)); /* the start-up set's progress */
        for (size_t i = 0; i < sizeof(kMergeVs) && ok; i++) {
            const uint8_t v = kMergeVs[i];
            char name[64];
            rd__vu_merge_name(v, v != RD_VS_VU_MAIN && g_rd.vuFallbackPlain, name, sizeof(name));
            g_rd.vsMerge[v] = rd__make_shader(name);
            if (!g_rd.vsMerge[v].id) {
                snprintf(s_mergeWhy, sizeof(s_mergeWhy),
                         "off (%s could not be made): one GPU draw a VU draw", name);
                ok = false;
            }
        }
        if (ok) {
            g_rd.vuMerge = true;
            snprintf(s_mergeWhy, sizeof(s_mergeWhy),
                     "on: consecutive mesh and grid draws with the same pipeline, textures, "
                     "DrawCB, FrameCB and scissor drawn as one indexed draw of up to %u, through "
                     "the programs' merge builds%s ([dev] vu_merge = false draws one a command)",
                     RD_VU_MERGE_MAX,
                     rhi_backend() == RHI_BACKEND_D3D11
                         ? " (Direct3D 11: compiled at their first pipeline, t5 bound)"
                         : "");
        } else {
            vuMergeFree();
        }
    }
    for (uint8_t v = RD_VS_VU_NATIVE; g_rd.vuMerge && rd_native_draw_on() && v < RD_VS_COUNT; v++) {
        /* the native draw's merge builds (rd_native.h): its draws joined in
           the run as the programs' are; without one each is drawn alone */
        if (!rd__vs_is_native(v)) {
            continue;
        }
        char name[64];
        rd__vu_merge_name(v, false, name, sizeof(name));
        g_rd.vsMerge[v] = rd__make_shader(name);
        rd__log("native draw: %s %s", name,
                g_rd.vsMerge[v].id ? "made: its draws joined in the merge's run"
                                   : "could not be made: each native draw alone");
    }
    /* the fused scissor pair (vuFuseVerdict): with the merge alone */
    const char *fenv = getenv("ICO_RD_VU_FUSE");
    const bool fuseOff = fenv && strcmp(fenv, "0") == 0;
    g_rd.vuFuse = g_rd.vuMerge && !fuseOff;
    rd__log("VU merge: %s; %s", s_mergeWhy,
            g_rd.vuFuse ? "code 36's cut and kick draws of a batch fused: the kicks under the "
                          "cut's pipeline, their pixels unblended, where the blend is a lerp or "
                          "Cd*FIX + Cs and the plans agree ([dev] vu_fuse = false keeps the "
                          "kicks' own pipeline)"
            : fuseOff   ? "the fuse off ([dev] vu_fuse = false, ICO_RD_VU_FUSE=0): code 36's "
                          "kicks under their own pipeline"
                        : "the fuse off with the merge");
}

/* On or off for the run, before the start-up self-test judges the device
 * (rd_vuprepass_selftest.c: four replays across both frame slots, each
 * against its own reference; a failure turns it off there).  A tile-based
 * GPU takes it like any other since v0.11.0: v0.10.x kept it off there
 * after a PowerVR phone's pictures shook between two ticks through the
 * record, a blanket rule placed in front of the self-test, which never
 * judged that phone; reading and synchronisation validation find no rule
 * the record's passes, copies and reads break (issue 179: a Mali phone
 * drew 9 vertex shader invocations a triangle without it).  The order: the
 * host's reason (a restart's step), [dev] vu_prepass = false, the device
 * table (RhiLimits.vuPrepassOff: the Adreno 740 under Qualcomm's own
 * driver, issue 123, where v0.11.0's record path drew noise and hung the
 * GPU; [dev] vu_prepass = true written in config.toml, ICO_RD_VU_PREPASS=on,
 * passes it), the phones' loss rung (RhiLimits.vuPrepassLoss: a start
 * after a lost one on a tile-based phone GPU, this start only; the same
 * key passes it), then the colour targets' byte bound (the record drawn
 * into render targets only; the vertex stores hold it in buffers). */
void rd__vu_prepass_init(const RhiLimits *lim)
{
    g_rd.vuPrepassWhy[0] = '\0';
    rd__vu_record_init(lim); /* render targets or vertex stores (rd_vu_record.h) */
    rd__vu_zero_init();      /* the zero-area cull's state (rd_vu_zero.h) */
    rd__nd_init();           /* the discard-free twins' (rd_nodiscard.h) */
    rd__fps_init();          /* the fast pixel build's (rd_fastps.h) */
    rd__op_init();           /* the one-pass blend's (rd_onepass.h) */
    rd__ab_renderer();       /* the in-play judge: a renderer made again forgets (rd_ab_run.h) */
    const char *env = getenv("ICO_RD_VU_PREPASS");
    const uint32_t bytes = lim ? lim->colorBytesPerPixel : 0u;
    if (s_preHostWhy[0] != '\0') {
        snprintf(g_rd.vuPrepassWhy, sizeof(g_rd.vuPrepassWhy), "%s", s_preHostWhy);
    } else if (env && strcmp(env, "0") == 0) {
        snprintf(g_rd.vuPrepassWhy, sizeof(g_rd.vuPrepassWhy),
                 "by the settings ([dev] vu_prepass = false, ICO_RD_VU_PREPASS=0)");
    } else if (lim && lim->vuPrepassOff && !(env && strcmp(env, "on") == 0)) {
        /* the device table (the row adreno-740-qualcomm's VU_PREPASS_OFF,
         * issue 123); "on" is [dev] vu_prepass = true written in the file
         * (host_config.c), over the table alone, never the byte bound */
        snprintf(g_rd.vuPrepassWhy, sizeof(g_rd.vuPrepassWhy),
                 "by the device table (%s; [dev] vu_prepass = true draws with it anyway)",
                 lim->vuPrepassOff);
    } else if (lim && lim->vuPrepassLoss && !(env && strcmp(env, "on") == 0)) {
        /* the phones' loss rung (rhi_tile_rule.h: a tile-based phone GPU, a
         * start after a lost one), as the device table's row */
        snprintf(g_rd.vuPrepassWhy, sizeof(g_rd.vuPrepassWhy),
                 "by the loss ladder (a tile-based phone GPU; %s: this start only; [dev] "
                 "vu_prepass = true draws with it anyway)",
                 lim->vuPrepassLoss);
    } else if (!rd__vu_record_buffered() && bytes != 0u && bytes < ICO_VU_REC_BYTES) {
        /* an Apple A9 or A10 GPU under MoltenVK (rhi_metal_color_bytes);
         * Direct3D 11 reports 0 since v0.10.0 (its record copies are a
         * compute shader, d3d11_cmd.c), 32 only below feature level 11_0,
         * which its rhi_init never takes */
        snprintf(g_rd.vuPrepassWhy, sizeof(g_rd.vuPrepassWhy),
                 "on this device (its colour targets hold %u bytes a pixel together, the record "
                 "%u%s)",
                 bytes, ICO_VU_REC_BYTES, lim->moltenvk ? ": an Apple A9 or A10 GPU" : "");
    }
    g_rd.vuPrepass = g_rd.vuPrepassWhy[0] == '\0';
    if (!s_recNull.id) {
        /* group 1's slot 4 before the slot has a record buffer */
        s_recNull = rhi_create_buffer(&(RhiBufferDesc){256, RHI_BUF_STORAGE_READ | RHI_BUF_COPY_DST,
                                                       RHI_MEM_DEVICE, "rd vu record (none)"});
        if (!s_recNull.id) {
            rd__log("VU pre-pass: its 256-byte placeholder buffer could not be made; group 1's "
                    "slot 4 binds the upload ring until a record is made");
        }
    }
    s_recFails = 0;
    if (lim != NULL && lim->moltenvk && bytes == 0u && rhi_adapter_name() != NULL &&
        strncmp(rhi_adapter_name(), "Apple ", 6) == 0) {
        /* rhi_metal_color_bytes does not read this Apple GPU's name: no
           bound assumed (the families it names grow, never shrink); the
           self-test turns the pre-pass off if a pipeline of it cannot be
           made or draws wrong */
        rd__log("VU pre-pass: the Apple GPU \"%s\" is not one the colour-target table names: "
                "no bound on its bytes a pixel assumed; the start-up self-test checks it",
                rhi_adapter_name());
    }
    preBatchInit();
    rd__vu_record_shaders(); /* the store or compute builds (rd_vu_record.h) */
    vuMergeInit();           /* the draw merge's modules (the fallback's variant is chosen) */
    rd__vu_flat0_init();     /* the main shader's flat outputs: the line (rd_vu_flat0.h) */
    if (s_recRows != 0u) {
        /* a record made before (an init without the shutdown): made again
           at the fourth plane's size the compaction now fixes (the
           destroys are deferred past the frames that read it) */
        recFree();
    }
    rd__vu_compact_init(lim); /* the index compaction (rd_vu_compact.h) */
    if (g_rd.vuPrepass) {
        rd__log("VU pre-pass: on: each mesh and grid vertex and triangle and each sprite "
                "evaluated once before the lists (two passes), %u bytes a record slot in %u "
                "planes, two slots a triangle (three under the tick cameras); [dev] "
                "vu_prepass = false draws the old way; its draws %s; the record %s%s%s%s",
                ICO_VU_REC_BYTES, ICO_VU_REC_PLANES, s_preBatchWhy, g_rdRec.why,
                lim && lim->vuPrepassOff ? "; [dev] vu_prepass = true over the device table (" : "",
                lim && lim->vuPrepassOff ? lim->vuPrepassOff : "",
                lim && lim->vuPrepassOff ? ")" : "");
    } else {
        rd__log("VU pre-pass: off %s: every VU draw evaluates its triangle's corners in the "
                "triangle's own vertex shader",
                g_rd.vuPrepassWhy);
    }
}

void rd__set_vu_prepass(bool on)
{
    const uint32_t bytes = g_rd.hasDevice ? rhi_limits()->colorBytesPerPixel : 0u;
    g_rd.vuPrepass = on && (rd__vu_record_buffered() || bytes == 0u || bytes >= ICO_VU_REC_BYTES);
    snprintf(g_rd.vuPrepassWhy, sizeof(g_rd.vuPrepassWhy), "%s",
             g_rd.vuPrepass ? "" : "by the tests (rd__set_vu_prepass)");
}

static void doVuDraw(Replay *r, const RdFrame *f, const RdCmd *c);

/* A VU draw under its camera's picture (Replay.picture: the frame group's
 * g_frame.yz) */
void rd__replay_vu(Replay *r, const RdFrame *f, const RdCmd *c)
{
    r->picture = (uint32_t)c->b[3] | ((uint32_t)c->b[6] << 8);
    vuVelMaybe(r); /* the walk past list 0: the velocity pass first */
    doVuDraw(r, f, c);
    s_velArm = NULL;
    s_nativeArm.on = false;
    r->picture = 0;
}

/* the index compaction's planned draw for command e's draw over [first,
 * first + count) with pass rule pass (rd_vu_compact.h; vuCompactPass), NULL
 * where none was planned this replay (the draw reads its own list) */
static const RdVuCmpCall *cmpCall(const VuPre *e, uint8_t pass, uint32_t first, uint32_t count)
{
    if (e == NULL || !e->rec || e->cmpN == 0u || !rd__vu_compact_active()) {
        return NULL;
    }
    return rd__vu_compact_find(e->cmpFirst, e->cmpN, pass, first, count);
}

/* the native draw's verdict on a prelit mesh command c of source src
   (rd_native.h rd__native_command over the command's batch range and its
   sheet's end, as doVuDraw draws it): -1 taken, else why not; *form and
   *saved its list's choice (either may be NULL) */
/* the verdict under the command's state st (review M6) for code 36, whose
   reference draws a batch's cut triangles first under the fans' state (ABE
   on, blended by As), then its kicked ones (rd_native.h RD_NATIVE_FORM_*):
   - every vertex of the mesh inside the clip window under the command's
     clip matrix (rd__native_scissor_proof): no triangle is cut, the command
     drawn once at its GS positions (RD_NATIVE_FORM_UNCUT on the form);
   - else drawn once where its cut triangles drawn under the material's own
     state hold the gate (rd__native_cut_verdict);
   - else the exact cut form (RD_NATIVE_FORM_CUT: the reference's two draws a
     batch, each native) where its draws' pipelines are in the start-up set
     (the marks form's keys: no DATE, no Z test ALWAYS) and no destination
     read goes through storage (the native draw has no build of it);
   - else the cut rule's refusal (cut-blend, cut-vertex-alpha,
     cut-texel-alpha, cut-formula). */
static int vuNativeVerdictSt(const RdCmd *c, const VuSource *src, const RdStateBlock *st,
                             const RdFrame *f, int *form, uint32_t *saved)
{
    const int why = vuNativeVerdict(c, src, form, saved);
    const RdVuPayload *p = &src->p;
    if (why >= 0 || p->clip != RD_VU_CLIP_SCISSOR ||
        (p->prog != RD_PROG_PRELIT && p->prog != RD_PROG_LIT)) {
        return why;
    }
    RdVisBox box;
    if (src->m != NULL && rd__vis_mesh_box(c->u[0], src->m, &box) &&
        rd__native_scissor_proof((const float (*)[4]) & src->vcb.mem[20], &box)) {
        if (form) {
            *form |= (int)RD_NATIVE_FORM_UNCUT;
        }
        return -1;
    }
    RdAlphaRange as = {0, 255}, av = {0, 255};
    RdAlphaSrc asrc = {.kind = RD_ALPHA_SRC_VU,
                       .prog = p->prog,
                       .cmdType = c->type,
                       .f = f,
                       .c = c,
                       .mesh = src->m,
                       .vcb = &src->vcb};
    if (!st->ds.abe) {
        rd__alpha_range_of_draw(st, &asrc, &as);
        /* the vertices' alone: the same state untextured */
        RdStateBlock sv = *st;
        sv.ds.texEnabled = 0;
        rd__alpha_range_of_draw(&sv, &asrc, &av);
    }
    const int cut = rd__native_cut_verdict(
        st->ds.abe != 0, st->ds.blend, as.lo, as.hi, av.lo, av.hi, st->ds.test.ate != 0,
        st->ds.test.atst, st->ds.test.aref, st->ds.test.afail, st->ds.zwrite == RD_ZWRITE_ON);
    if (cut < 0) {
        return why;
    }
    const bool keys = st->ds.test.date == RD_DATE_OFF && st->ds.test.zte != 0 &&
                      st->ds.test.ztst != RD_ZTST_ALWAYS;
    if (keys && g_rd.dstMode != RD_BLEND_EXACT_STORAGE) {
        if (form) {
            *form = RD_NATIVE_FORM_CUT;
        }
        if (saved) {
            *saved = 0;
        }
        return -1;
    }
    return cut;
}

static int vuNativeVerdict(const RdCmd *c, const VuSource *src, int *form, uint32_t *saved)
{
    const RdMeshRec *m = src->m;
    const RdVuPayload *p = &src->p;
    if (c->type == RDC_GRID) {
        if (form) {
            *form = RD_NATIVE_FORM_OWN;
        }
        if (saved) {
            *saved = 0;
        }
        return rd__native_grid_command(src->vcb.draw[2], (const float (*)[4])src->vcb.mem,
                                       src->grid, src->gridQw, p->batchCount, p->vertsPerBatch,
                                       p->qwPerVertex);
    }
    if (m == NULL || m->batches == NULL || p->firstBatch >= m->batchCount) {
        return RD_NATIVE_NO_MARKS;
    }
    if (c->type == RDC_SKINNED) {
        /* cluster: always the region test (memory 0 and 1), the bones'
           proof; the mesh's own list, no marks it reads */
        if (form) {
            *form = RD_NATIVE_FORM_OWN;
        }
        if (saved) {
            *saved = 0;
        }
        const RdVisSkin *sk = rd__vis_mesh_skin(c->u[0], m);
        return rd__native_skin_proof((const float (*)[4])src->vcb.mem, src->bones, src->boneQw, sk)
                   ? -1
                   : RD_NATIVE_NO_REGION;
    }
    uint32_t last = p->firstBatch + p->batchCount;
    if (last > m->batchCount || p->batchCount == 0) {
        last = m->batchCount;
    }
    const RdVuBatchRec *b0 = &m->batches[p->firstBatch], *b1 = &m->batches[last - 1];
    const uint32_t end = rd__vu_sheet_end(m, b1->firstIndex + b1->indexCount, rd__vu_extended());
    int fm = RD_NATIVE_FORM_OWN;
    uint32_t sv = 0;
    /* the program's clip mode (vu_lit.hlsl vu_lit_mode: normal_l's codes
       32, 34 and 38 the region test, 36 the scissor) */
    const uint32_t clip = p->prog == RD_PROG_PRELIT ? p->clip
                          : p->prog == RD_PROG_LIT && p->clip == RD_VU_CLIP_SCISSOR
                              ? RD_VU_CLIP_SCISSOR
                              : RD_VU_CLIP_REGION;
    const int why =
        rd__native_command(c->u[0], m, (const float (*)[4])src->vcb.mem, src->vcb.draw[2], clip,
                           c->b[5], p->firstBatch, last, b0->firstIndex, end, &fm, &sv);
    if (form) {
        *form = fm;
    }
    if (saved) {
        *saved = sv;
    }
    return why;
}

/* the native draw's arm for one code 36 batch [firstIndex, end) of mesh m
   (rd_native.h), where the command is drawn by the reference's cut and kick
   draws (counted under =count, refused by why where held): its shared list
   where it has one and the batch carries no later mark, else the marks form
   where the mesh has marks, else its list */
static void vuNativeBatch(const RdMeshRec *m, uint32_t b, uint32_t firstIndex, uint32_t end,
                          uint64_t indexOff, const VuIdx *mix)
{
    const bool whole = end == m->batches[b].firstIndex + m->batches[b].indexCount;
    const bool known = m->indexShared != NULL && m->shareUnique != NULL && whole;
    s_nativeArm.ix = *mix;
    s_nativeArm.saved = 0;
    s_nativeArm.why = -1;
    s_nativeArm.cut = false;
    s_nativeArm.uncut = false;
    s_nativeArm.fusedOk = false;
    s_nativeArm.only = false;
    s_nativeArm.c36 = RD_NATIVE_C36_ONCE;
    s_nativeArm.vs = vuNativeVs(s_nativeArm.lit ? RD_PROG_LIT : RD_PROG_PRELIT, false);
    if (known && (m->shareUnique[b] & RD_VU_SHARE_LATER) == 0u) {
        s_nativeArm.ix.off = indexOff + (uint64_t)m->indexCount * 4u;
        s_nativeArm.ix.cpu = m->indexShared;
        const uint32_t count = end - firstIndex, distinct = m->shareUnique[b] & RD_VU_SHARE_COUNT;
        s_nativeArm.saved = count > distinct ? count - distinct : 0u;
    } else if (m->kickMark != NULL) {
        s_nativeArm.vs = vuNativeVs(s_nativeArm.lit ? RD_PROG_LIT : RD_PROG_PRELIT, true);
    }
    s_nativeArm.on = true;
}

/* the exact cut form's arm (rd_native.h RD_NATIVE_FORM_CUT) for one of a
   code 36 batch's two draws, the cut draw or the kick draw: the marks form
   of the program (prelit or lit) on the mesh's own list, the reference's
   list for the same draw, nothing saved */
static void vuNativeCutArm(const VuIdx *mix, uint8_t prog)
{
    s_nativeArm.ix = *mix;
    s_nativeArm.saved = 0;
    s_nativeArm.why = -1;
    s_nativeArm.vs = vuNativeVs(prog, true);
    s_nativeArm.joined = false;
    s_nativeArm.cut = true;
    s_nativeArm.uncut = false;
    s_nativeArm.fusedOk = false;
    s_nativeArm.only = false;
    s_nativeArm.c36 = RD_NATIVE_C36_TWICE;
    s_nativeArm.on = true;
}

/* the one fused draw's arm (rd_native.h RD_NATIVE_C36_FUSED): the whole
   command once in strip order under the fans' state with ICO_VU_FUSED alone
   in its VuCB, through the marks form on the mesh's own list, each corner
   giving its triangle the reference's verdict (vu_native_cut_fate: cut
   blended, kicked written unblended, rejected culled); only: drawn only
   where the native path takes it (under =count its kick draws counted) */
static void vuNativeFusedArm(const VuIdx *mix, uint8_t prog, bool only)
{
    s_nativeArm.ix = *mix;
    s_nativeArm.saved = 0;
    s_nativeArm.why = -1;
    s_nativeArm.vs = vuNativeVs(prog, true);
    s_nativeArm.joined = true;
    s_nativeArm.cut = false;
    s_nativeArm.uncut = false;
    s_nativeArm.fusedOk = true;
    s_nativeArm.only = only;
    s_nativeArm.taken = false;
    s_nativeArm.c36 = RD_NATIVE_C36_FUSED;
    s_nativeArm.on = true;
}

/* whether no vertex of batch b of mesh m (command id) has a clip flag under
   the command's clip matrix this picture (rd_native.h
   rd__native_scissor_proof over the batch's own box, kept per batch by the
   culler: rd_vis.h rd__vis_mesh_batches_box), so its reference cut draw
   draws nothing and its kick draw kicks every triangle at its GS position */
static bool vuBatchUncut(uint32_t id, const RdMeshRec *m, uint32_t b, const IcoVuCB *vcb)
{
    RdVisBox box;
    return rd__vis_mesh_batches_box(id, m, b, b + 1u, &box) &&
           rd__native_scissor_proof((const float (*)[4]) & vcb->mem[20], &box);
}

/* the arm of a run of batches b0 .. b1 - 1 over [firstIndex, end) of a
   command in the exact cut form, every one proved uncut (vuBatchUncut):
   drawn once as the uncut commands are (every corner at its GS position),
   through the shared list where the run has one and no later mark, else the
   marks form where the mesh has marks, else its list; a fused kick taken
   (its pixels are Cs either way: every triangle is kicked) */
static void vuNativeUncutArm(const RdMeshRec *m, uint32_t b0, uint32_t b1, uint32_t firstIndex,
                             uint32_t end, uint64_t indexOff, const VuIdx *mix, uint8_t prog)
{
    s_nativeArm.ix = *mix;
    s_nativeArm.saved = 0;
    s_nativeArm.why = -1;
    s_nativeArm.joined = false;
    s_nativeArm.cut = false;
    s_nativeArm.uncut = true;
    s_nativeArm.fusedOk = false;
    s_nativeArm.only = false;
    s_nativeArm.c36 = RD_NATIVE_C36_PROVED;
    s_nativeArm.vs = vuNativeVs(prog, false);
    const bool whole = end == m->batches[b1 - 1u].firstIndex + m->batches[b1 - 1u].indexCount;
    bool shared = m->indexShared != NULL && m->shareUnique != NULL && whole;
    uint32_t distinct = 0;
    for (uint32_t b = b0; shared && b < b1; b++) {
        shared = (m->shareUnique[b] & RD_VU_SHARE_LATER) == 0u;
        distinct += m->shareUnique[b] & RD_VU_SHARE_COUNT;
    }
    if (shared) {
        s_nativeArm.ix.off = indexOff + (uint64_t)m->indexCount * 4u;
        s_nativeArm.ix.cpu = m->indexShared;
        const uint32_t count = end - firstIndex;
        s_nativeArm.saved = count > distinct ? count - distinct : 0u;
    } else if (m->kickMark != NULL) {
        s_nativeArm.vs = vuNativeVs(prog, true);
    }
    s_nativeArm.on = true;
}

static void doVuDraw(Replay *r, const RdFrame *f, const RdCmd *c)
{
    rd__span_idx(NULL);
    s_nativeArm.on = false; /* armed below for a prelit mesh command's draws */
    s_nativeArm.cut = false;
    s_nativeArm.uncut = false;
    s_nativeArm.fusedOk = false;
    s_nativeArm.only = false;
    s_nativeArm.c36 = RD_NATIVE_C36_NONE;
    if (r->st.ds.test.date != RD_DATE_OFF) {
        /* DATE: its snapshot or its stencil bit is recorded as the draw is
           bound (rd__replay_prepare_draw, rd__replay_bind_draw_keep), after
           the merge's run */
        rd__replay_vu_flush(r);
    }
    /* the source rd__vu_prepass set up, or the command's own now */
    const VuPre *pre = vuPreFind(c);
    VuSource local;
    const VuSource *src = pre ? &pre->src : &local;
    if (!pre && !vuSource(f, c, &local)) {
        return;
    }
    /* the native draw's late refusals (rd_native.h): this command left the
       pre-pass for it */
    s_nativeArm.left = pre != NULL && pre->nativeLeft != 0u;
    s_nativeArm.rec = src->m;
    /* a draw under the ticks' cameras (vuSource), once a draw */
    g_rdPerf.vuTickDraws += (src->vcb.draw[2] & ICO_VU_TICKS) != 0u;
    if (src->noFacing) {
        /* the PS2's drops kept: its mesh has no facing data (vuDropMode) */
        g_rdPerf.vuBesideNoFacing[src->noFacing - 1u]++;
    }
    g_rdPerf.vuBesideCards += src->besideCards;
    g_rdPerf.vuCameraDraws += src->camera;
    if (g_rd.vuNoBeside && c->type != RDC_PARTICLES) {
        /* the device's plain set: the meshes and grids the camera rule
           holds, the skinned draws that keep the PS2's drops (vuDropMode) */
        rd__plain_camera_note(src->camera != 0u, c->type == RDC_SKINNED, &g_rdPerf.vuPlainCamera,
                              &g_rdPerf.vuPlainKept);
    }
    if (rd_native_draw_mode() != RD_NATIVE_DRAW_OFF && c->type != RDC_PARTICLES) {
        /* the geometry kinds the frame has (rd_native.h), taken or not */
        rd__native_seen(c->type == RDC_SKINNED          ? RD_NATIVE_KIND_SKIN
                        : c->type == RDC_GRID           ? RD_NATIVE_KIND_GRID
                        : src->p.prog == RD_PROG_PRELIT ? RD_NATIVE_KIND_PRELIT
                                                        : RD_NATIVE_KIND_LIT);
    }
    DrawSetup ds;
    if (!rd__replay_prepare_draw(r, &ds, NULL)) {
        return;
    }
    const RdVuPayload p = src->p;
    RdMeshRec *m = src->m;
    IcoVuCB vcb = src->vcb;
    rd__alpha_range_of_draw(&r->st,
                            &(RdAlphaSrc){.kind = RD_ALPHA_SRC_VU,
                                          .prog = p.prog,
                                          .cmdType = c->type,
                                          .f = f,
                                          .c = c,
                                          .mesh = m,
                                          .vcb = &vcb},
                            &s_vuAlpha);
    const uint8_t progVs = src->vs;
    uint8_t vs = progVs;
    if (pre && pre->rec) {
        /* the record's stages ran under the FrameCB of the pre-pass's walk:
         * a draw under another state (a walk that did not follow
         * replayFrame's) takes the old way, counted and logged once */
        const uint32_t fk[6] = {r->st.color, r->st.depth,     r->st.gsW,
                                r->st.gsH,   r->st.useOffset, r->picture};
        if (memcmp(fk, pre->frameKey, sizeof(fk)) != 0) {
            static bool logged; /* once a run */
            if (!logged) {
                logged = true;
                rd__log("VU pre-pass: a command's state at its draw is not the pre-pass's "
                        "(target %u/%u, offset %u/%u): drawn the old way (reported once)",
                        r->st.color, pre->frameKey[0], r->st.useOffset, pre->frameKey[4]);
            }
            pre = NULL;
        }
    }
    if (pre && pre->rec) {
        /* the main shaders over the pre-passes' record */
        vuPreRecord(pre, &vcb);
        vs = pre->particle ? RD_VS_VU_PARTICLE_MAIN : RD_VS_VU_MAIN;
    }
    /* its velocity draws (vuVelNote), or a velocity left at 0 counted */
    s_velArm = pre && pre->rec && pre->vel ? pre : NULL;
    /* the discard-free twins' proof for vuDraw (rd_nodiscard.h, EYEBOX): a
       prelit mesh draw of a clip mode other than none whose every vertex
       keeps its GS position (rd_vis.c rd__vis_mesh_gs_proof: the culler's
       box of the whole stream under the draw's own matrix); asked only
       where a twin could take it */
    {
        const uint32_t clip = vcb.draw[2] & ICO_VU_CLIP_MASK;
        /* the one-pass blend's own is the same proof (every corner at its
           GS position, so its colour stays within its corners':
           rd_op_safe_draw), a pure function of the command's mesh, matrix
           and clip mode: worked out once where both ask (rd_vis_cost.h) */
        const bool asks =
            c->type == RDC_MESH && p.prog == RD_PROG_PRELIT && clip != ICO_VU_CLIP_NONE;
        const bool nd = asks && rd__nd_on(), op = asks && rd__op_on();
        const bool front =
            (nd || op) && rd__vis_mesh_gs_proof(c->u[0], m, (const float (*)[4])vcb.mem,
                                                clip == ICO_VU_CLIP_SCISSOR);
        s_ndFront = nd && front;
        s_opFront = op && front;
        rd__vis_proof_count((nd ? 1u : 0u) + (op ? 1u : 0u), (nd || op) ? 1u : 0u);
    }
    /* the zero-area cull's word for vuDraw (rd_vu_zero.h) */
    s_zeroArmed = pre && pre->rec && !pre->particle;
    /* the plain draw's command (rd_plain_draw.h) */
    s_plainArm =
        rd_plain_draw_mode() != RD_PLAIN_DRAW_OFF && pre && vuPlainAbEntry(pre) ? pre : NULL;
    s_zeroWord = s_zeroArmed ? pre->zeroWord : 0u;
    s_zeroWhy = s_zeroArmed ? pre->zeroWhy : RD_VU_ZERO_ENTRY;
    if (!s_velArm && s_vel.on && !s_vel.done && rd__passring_list_now() == 0 &&
        (c->u[3] & RD_VU_PREV) != 0u && c->type != RDC_PARTICLES) {
        s_vel.noRecord++;
    }
    const RhiBuffer streamBuf = src->streamBuf, indexBuf = src->indexBuf;
    const uint64_t streamBufSize = src->streamBufSize, streamOff = src->streamOff;
    const uint64_t streamSize = src->streamSize, indexOff = src->indexOff;
    const uint64_t bonesOff = src->bonesOff;

    if (g_rdWin.first && g_rdWin.drawLast) {
        /* the draw note's command (rd__win_vu_note) */
        g_rdVuCur.type = c->type;
        g_rdVuCur.prog = p.prog;
        g_rdVuCur.clip = p.clip;
        g_rdVuCur.batch = p.firstBatch;
        g_rdVuCur.index = m ? m->index : NULL;
        g_rdVuCur.marks = m ? m->kickMark : NULL;
        g_rdVuCur.markCount = m ? m->markCount : 0u;
        g_rdVuCur.mesh = m ? m->name : NULL;
    }
    if (c->type == RDC_GRID) {
        /* indices k = 2 .. stripLen-1 of every strip (mesh.vsm has no
         * strip flag); the stream's layout and the draw's mark: vuSource */
        const uint32_t vpb = p.vertsPerBatch;
        const uint32_t ni = p.batchCount * (vpb - 2) * 3;
        const uint64_t iOff = rd__ring_alloc((uint64_t)ni * 4, 16);
        if (iOff == ~0ull) {
            return;
        }
        g_rdPerf.uploadStreamBytes += (uint64_t)ni * 4;
        uint32_t *idx = (uint32_t *)(g_rd.ringMap[rd__ring_slot()] + iOff);
        if (g_rdWin.first && g_rdWin.drawLast) {
            g_rdVuCur.index = idx;
        }
        /* the span from the grid's shape, not from idx (the mapped ring is
         * uncached memory): ICO_VU_INDEX(2, 0) to ICO_VU_INDEX(the last
         * batch's last vertex, 2) (vuSpanOf); the merge rewrites the list
         * from the shape too (vuRunWrite) */
        const VuIdx gix = {
            g_rd.ring[rd__ring_slot()], iOff, NULL, p.batchCount, vpb, NULL, NULL, 0};
        if (rd_native_draw_mode() != RD_NATIVE_DRAW_OFF && vuNativeCmd(c->type, p.prog)) {
            /* the native draw (rd_native.h): the same list and stream */
            const double t0 = rd__now_ms();
            s_nativeArm.why = vuNativeVerdict(c, src, NULL, NULL);
            s_nativeArm.ix = gix;
            s_nativeArm.saved = 0;
            s_nativeArm.joined = false;
            s_nativeArm.lit = true;
            s_nativeArm.kind = RD_NATIVE_KIND_GRID;
            s_nativeArm.vs = RD_VS_VU_NATIVE_GRID;
            s_nativeArm.mesh = "grid";
            s_nativeArm.on = true;
            rd__native_cpu(rd__now_ms() - t0);
        }
        for (uint32_t b = 0, k = 0; b < p.batchCount; b++) {
            for (uint32_t v = 2; v < vpb; v++) {
                for (uint32_t cc = 0; cc < 3; cc++) {
                    idx[k++] = ICO_VU_INDEX(b * vpb + v, cc);
                }
            }
        }
        RhiBindGroup g2 = rd__replay_bind_draw_keep(r, &ds);
        if (!g2.id) {
            return;
        }
        vuDraw(r, &r->st, &ds, g2, p.prog, vs, progVs, streamBuf, streamBufSize, streamOff,
               streamSize, &vcb, bonesOff, &gix, 0, ni, NULL);
        return;
    }
    if (c->type == RDC_PARTICLES) {
        RhiBindGroup g2 = rd__replay_bind_draw_keep(r, &ds);
        if (!g2.id) {
            return;
        }
        const VuIdx none = {{0}, 0, NULL, 0, 0, NULL, NULL, 0}; /* not indexed */
        vuDraw(r, &r->st, &ds, g2, p.prog, vs, progVs, streamBuf, streamBufSize, streamOff,
               streamSize, &vcb, bonesOff, &none, 0, 6 * p.vertsPerBatch, NULL);
        return;
    }
    /* static and skinned meshes: the device's list, the same on the CPU */
    RhiBindGroup g2 = rd__replay_bind_draw_keep(r, &ds);
    if (!g2.id) {
        return;
    }
    const VuIdx mix = {indexBuf, indexOff, m->index, 0, 0, NULL, NULL, 0};
    uint32_t last = p.firstBatch + p.batchCount;
    if (last > m->batchCount || p.batchCount == 0) {
        last = m->batchCount;
    }
    /* a sheet of the content table out of the box: its own triangles
     * only, never the appended tiles (rd__vu_sheet_end) */
    const bool extended = rd__vu_extended();
    /* the native draw's verdict on the command (rd_native.h), once for its
       draws */
    const bool nativeAsks =
        rd_native_draw_mode() != RD_NATIVE_DRAW_OFF && vuNativeCmd(c->type, p.prog);
    /* code 36 under the native draw: the command once, as the other codes
       (the reference's cut and kick draws of every batch joined, the GPU
       clipping what the VU cut), where it takes the command and nothing
       holds every draw back */
    /* the command's verdict once (review L7): the pre-pass's where it made
       it, else computed here */
    int cmdForm = RD_NATIVE_FORM_OWN;
    uint32_t cmdSaved = 0;
    int cmdWhy = -1;
    if (nativeAsks) {
        if (pre != NULL && pre->nativeHave) {
            cmdWhy = pre->nativeWhy;
            cmdForm = pre->nativeForm;
            cmdSaved = pre->nativeSaved;
            rd__native_verdict_note(false);
        } else {
            cmdWhy = vuNativeVerdictSt(c, src, &r->st, f, &cmdForm, &cmdSaved);
            rd__native_verdict_note(true);
        }
    }
    /* code 36's forms (rd_native.h): the list's form, and whether the
       command was proved uncut (drawn once, every corner at its GS
       position) or takes the exact cut form (the reference's cut and kick
       draws of every batch below, each drawn natively).  The form is the
       command's this picture (its verdict: the pre-pass's or computed
       above); it changes no pipeline key: the exact cut form's draws take
       the marks form's vertex shader under the reference's own states */
    const int cmdBase = cmdForm & (int)RD_NATIVE_FORM_MASK;
    const bool cmdUncut = (cmdForm & (int)RD_NATIVE_FORM_UNCUT) != 0;
    const bool exactCut =
        nativeAsks && p.clip == RD_VU_CLIP_SCISSOR && cmdWhy < 0 && cmdBase == RD_NATIVE_FORM_CUT;
    const bool scissorOnce = nativeAsks && p.clip == RD_VU_CLIP_SCISSOR &&
                             rd_native_draw_mode() == RD_NATIVE_DRAW_ON && vuNativeHeld() < 0 &&
                             cmdWhy < 0 && !exactCut;
    if (nativeAsks && p.clip == RD_VU_CLIP_SCISSOR && cmdWhy < 0 && (exactCut || cmdUncut) &&
        vuNativeHeld() < 0) {
        rd__native_cut_command(cmdUncut); /* the line's commands of each form */
    }
    if (p.clip != RD_VU_CLIP_SCISSOR || scissorOnce) {
        const RdVuBatchRec *b0 = &m->batches[p.firstBatch], *b1 = &m->batches[last - 1];
        const uint32_t end = rd__vu_sheet_end(m, b1->firstIndex + b1->indexCount, extended);
        if (nativeAsks) {
            const double t0 = rd__now_ms();
            const int form = cmdBase;
            const uint32_t nSaved = cmdSaved;
            s_nativeArm.why = cmdWhy;
            s_nativeArm.uncut = cmdUncut && p.clip == RD_VU_CLIP_SCISSOR;
            s_nativeArm.c36 = p.clip != RD_VU_CLIP_SCISSOR ? RD_NATIVE_C36_NONE
                              : cmdUncut                   ? RD_NATIVE_C36_PROVED
                                                           : RD_NATIVE_C36_ONCE;
            if (p.clip == RD_VU_CLIP_SCISSOR) {
                rd__native_c36_command(s_nativeArm.c36);
                rd__native_c36_batches(s_nativeArm.c36, last - p.firstBatch);
            }
            /* its list: the shared one where it has one; the marks form's
               vertex shader on the mesh's own list */
            const bool sh = form == RD_NATIVE_FORM_SHARED && s_nativeArm.why < 0;
            s_nativeArm.vs = vuNativeVs(p.prog, form == RD_NATIVE_FORM_MARKS);
            s_nativeArm.lit = p.prog != RD_PROG_PRELIT;
            s_nativeArm.kind = vuNativeKind(p.prog);
            s_nativeArm.ix = (VuIdx){indexBuf,
                                     indexOff + (sh ? (uint64_t)m->indexCount * 4u : 0u),
                                     sh ? m->indexShared : m->index,
                                     0,
                                     0,
                                     NULL,
                                     NULL,
                                     0};
            s_nativeArm.saved = sh ? nSaved : 0u;
            s_nativeArm.joined = scissorOnce;
            s_nativeArm.mesh = m->name;
            s_nativeArm.on = true;
            rd__native_cpu(rd__now_ms() - t0);
        }
        if (c->type == RDC_SKINNED) {
            rd__vu_skin_pick(f, c, m); /* the skin check's round robin (rd_vu_skin_check.h) */
        }
        if (end > b0->firstIndex) {
            /* a clip-mode-none mesh draw through the record: its shared
               vertices' list, right after the list (rd_vu_share.h) */
            uint32_t saved = 0;
            const int why = rd__vu_share_draw(m, c->type, vcb.rec[3], vcb.batch[2], vcb.draw[2],
                                              pre && pre->rec && !pre->particle, p.firstBatch, last,
                                              b0->firstIndex, end, &saved);
            const VuIdx six = {
                indexBuf, indexOff + (uint64_t)m->indexCount * 4u, m->indexShared, 0, 0, NULL, &mix,
                saved};
            if (why > RD_VU_SHARE_YES) {
                rd__vu_share_kept(why);
            }
            vuDraw(r, &r->st, &ds, g2, p.prog, vs, progVs, streamBuf, streamBufSize, streamOff,
                   streamSize, &vcb, bonesOff, why == RD_VU_SHARE_YES ? &six : &mix, b0->firstIndex,
                   end - b0->firstIndex,
                   cmpCall(pre, RD_VU_CMP_WHOLE, b0->firstIndex, end - b0->firstIndex));
        }
        return;
    }
    /* code 36 on the reference's draws (rd_native.h): in the exact cut form
       (exactCut) both draws of every batch drawn natively (under =count
       counted), each through the marks form, which draws only the
       triangles the reference's draw of that pass draws, the kick under
       the fused pair's state where vuFuseVerdict fuses it (its kicked
       pixels unblended); else under =count the kick draw of each batch
       counted as the native path's (its triangles), the cut draw not; under
       =1 a command scissorOnce did not take, each kick draw refused by why
       (the command's verdict, or what holds the draws back: its kick draw
       never draws the batch natively) */
    int nativeWhy = -1;
    if (nativeAsks) {
        const double t0 = rd__now_ms();
        s_nativeArm.mesh = m->name;
        s_nativeArm.joined = true;
        s_nativeArm.saved = 0;
        s_nativeArm.lit = p.prog != RD_PROG_PRELIT;
        s_nativeArm.kind = vuNativeKind(p.prog);
        nativeWhy = cmdWhy;
        rd__native_cpu(rd__now_ms() - t0);
    }
    IcoVuCB cut = vcb, kick = vcb;
    cut.draw[2] |= ICO_VU_CUT_ONLY;
    kick.draw[2] |= ICO_VU_KICK_ONLY;
    RdStateBlock fan = r->st;
    fan.ds.abe = 1; /* the fans' PRIM is the common block's 0x5D: ABE on */
    /* the fused pair: the kicks under the cut's state, their pixels
     * unblended (vuFuseVerdict) */
    int fuse = vuFuseVerdict(r, &fan, &ds, p.prog, vs, progVs, &vcb);
    if (exactCut && fuse == VU_FUSE_YES && vcb.batch[2] != 0u) {
        /* the exact cut form's kick marks its pixels unblended by the plane
           distance's sign, which a chain plane's draw carries its distance
           in (vu_native_common.hlsli): the kick under its own state */
        fuse = RD_VU_FUSE_PLANES;
    }
    rd__op_cut_fused(fuse == VU_FUSE_YES); /* its cut draws' class (rd_onepass.h) */
    if (fuse == VU_FUSE_YES) {
        kick.draw[2] |= ICO_VU_FUSED;
    }
    const RdStateBlock *kickSt = fuse == VU_FUSE_YES ? &fan : &r->st;
    /* the one fused draw (rd_native.h RD_NATIVE_C36_FUSED): where the pair
       fuses (vuFuseVerdict: the kick drawn under the fans' state writes what
       its own state writes), the whole command is one native draw in strip
       order under the fans' state, cut triangles blended as the reference's
       fans, kicked ones written unblended, rejected ones culled.  It differs
       from the reference only where a cut triangle and a kicked triangle of
       the command cover one pixel in another order than the reference's
       (each batch's cut triangles before its kicks, the batches in turn):
       there a lerp's cut pixel blends over the kick instead of what was
       behind it, by (128 - As) / 128 of the difference between the two
       (rd_native_ab's gate is the judge; the start-up check carries such a
       case).  Not with a velocity draw (vuVelNote would note it twice). */
    const bool oneFused = exactCut && fuse == VU_FUSE_YES && s_velArm == NULL;
    const bool held = vuNativeHeld() >= 0;
    if (nativeAsks && p.clip == RD_VU_CLIP_SCISSOR && cmdWhy >= 0 && !held) {
        rd__native_c36_command(RD_NATIVE_C36_KEPT);
    }
    if (oneFused && rd_native_draw_mode() == RD_NATIVE_DRAW_ON && !held) {
        const RdVuBatchRec *b0 = &m->batches[p.firstBatch], *b1 = &m->batches[last - 1];
        const uint32_t end = rd__vu_sheet_end(m, b1->firstIndex + b1->indexCount, extended);
        if (end > b0->firstIndex) {
            IcoVuCB one = vcb;
            one.draw[2] |= ICO_VU_FUSED;
            vuNativeFusedArm(&mix, p.prog, true);
            vuDraw(r, &fan, &ds, g2, p.prog, vs, progVs, streamBuf, streamBufSize, streamOff,
                   streamSize, &one, bonesOff, &mix, b0->firstIndex, end - b0->firstIndex, NULL);
            const bool taken = s_nativeArm.taken;
            s_nativeArm.only = false;
            if (taken) {
                rd__native_c36_command(RD_NATIVE_C36_FUSED);
                rd__native_c36_batches(RD_NATIVE_C36_FUSED, last - p.firstBatch);
                return;
            }
        }
    }
    /* under =count the one fused draw's command counted by its kick draws */
    const bool fusedCount = oneFused && rd_native_draw_mode() == RD_NATIVE_DRAW_COUNT && !held;
    if (fusedCount) {
        rd__native_c36_command(RD_NATIVE_C36_FUSED);
    } else if (exactCut && !held) {
        rd__native_c36_command(RD_NATIVE_C36_TWICE);
    } else if (nativeAsks && p.clip == RD_VU_CLIP_SCISSOR && cmdWhy < 0 && !held) {
        /* (=count: a command the native run draws once) */
        rd__native_c36_command(cmdUncut ? RD_NATIVE_C36_PROVED : RD_NATIVE_C36_ONCE);
    }
    /* the exact cut form's batches proved uncut this picture (vuBatchUncut):
       the reference's cut draw of such a batch draws nothing and its kick
       draw kicks every triangle, so a run of them is one native draw under
       the command's own state, in the reference's order (each batch's kicks
       in strip order, the runs between the other batches' cut and kick
       draws), no clip flag read; under =count (and in a held moment) each
       batch's kick draw is counted (or refused) as that run's part */
    const bool runs =
        exactCut && !fusedCount && rd_native_draw_mode() == RD_NATIVE_DRAW_ON && !held;
    const bool counting = exactCut && !fusedCount && !held;
    for (uint32_t b = p.firstBatch; b < last; b++) {
        const RdVuBatchRec *br = &m->batches[b];
        const uint32_t end = rd__vu_sheet_end(m, br->firstIndex + br->indexCount, extended);
        if (end <= br->firstIndex) {
            continue;
        }
        if (g_rdWin.first && g_rdWin.drawLast) {
            g_rdVuCur.batch = b;
        }
        const bool uncutB = exactCut && !fusedCount && vuBatchUncut(c->u[0], m, b, &vcb);
        if (uncutB && runs) {
            uint32_t e = b + 1u, runEnd = end;
            while (e < last) {
                const RdVuBatchRec *bn = &m->batches[e];
                const uint32_t en = rd__vu_sheet_end(m, bn->firstIndex + bn->indexCount, extended);
                if (en <= bn->firstIndex || bn->firstIndex != runEnd ||
                    !vuBatchUncut(c->u[0], m, e, &vcb)) {
                    break;
                }
                runEnd = en;
                e++;
            }
            rd__native_c36_batches(RD_NATIVE_C36_PROVED, e - b);
            vuNativeUncutArm(m, b, e, br->firstIndex, runEnd, indexOff, &mix, p.prog);
            vuDraw(r, &r->st, &ds, g2, p.prog, vs, progVs, streamBuf, streamBufSize, streamOff,
                   streamSize, &vcb, bonesOff, &mix, br->firstIndex, runEnd - br->firstIndex, NULL);
            b = e - 1u;
            continue;
        }
        if (fusedCount) {
            rd__native_c36_batches(RD_NATIVE_C36_FUSED, 1u);
        } else if (counting) {
            rd__native_c36_batches(uncutB ? RD_NATIVE_C36_PROVED : RD_NATIVE_C36_TWICE, 1u);
        } else if (nativeAsks && cmdWhy < 0 && !held) {
            /* (=count: a once command's) */
            rd__native_c36_batches(cmdUncut ? RD_NATIVE_C36_PROVED : RD_NATIVE_C36_ONCE, 1u);
        }
        if (fuse == VU_FUSE_YES) {
            g_rdPerf.vuFusePairs++;
        } else if (fuse == VU_FUSE_SAME) {
            g_rdPerf.vuFuseSame++;
        } else {
            g_rdPerf.vuFuseKept[fuse]++;
        }
        if (exactCut && !uncutB && !fusedCount) {
            vuNativeCutArm(&mix, p.prog);
        } else {
            s_nativeArm.on = false; /* (=count: the cut draw is not one the native path draws) */
        }
        vuDraw(r, &fan, &ds, g2, p.prog, vs, progVs, streamBuf, streamBufSize, streamOff,
               streamSize, &cut, bonesOff, &mix, br->firstIndex, end - br->firstIndex,
               cmpCall(pre, RD_VU_CMP_CUT, br->firstIndex, end - br->firstIndex));
        if (fusedCount) {
            vuNativeFusedArm(&mix, p.prog, false); /* counted, the reference drawing */
        } else if (exactCut && uncutB) {
            vuNativeUncutArm(m, b, b + 1u, br->firstIndex, end, indexOff, &mix, p.prog);
        } else if (exactCut) {
            vuNativeCutArm(&mix, p.prog);
        } else if (nativeAsks) {
            vuNativeBatch(m, b, br->firstIndex, end, indexOff, &mix);
            if (nativeWhy >= 0) {
                s_nativeArm.why = nativeWhy;
            }
        }
        vuDraw(r, kickSt, &ds, g2, p.prog, vs, progVs, streamBuf, streamBufSize, streamOff,
               streamSize, &kick, bonesOff, &mix, br->firstIndex, end - br->firstIndex,
               cmpCall(pre, RD_VU_CMP_KICK, br->firstIndex, end - br->firstIndex));
    }
}
