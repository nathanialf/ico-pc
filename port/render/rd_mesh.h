/* rd_mesh.h: the mesh draws on the VU1 program shaders (the interface).
 * Implemented in rd_mesh.c (recording, the
 * mesh registry, the per-list VU state) and rd_replay.c (the draws), called
 * from Packet.c / RegistPacket.c / MicroCode.c (static and skinned objects)
 * and Primitive.c (grids and particles).
 *
 * The shaders are port/shaders/vu_*.hlsl; the binding and constant
 * layouts are in shader_consts.h (IcoVuCB, IcoVuBoneCB). The CPU references
 * of the programs, the tests' oracles, are port/render/vu1_ref/vu1_ref.h;
 * rd_mesh.c keeps its per-list VU images in a Vu1Ref and runs
 * vu1ref_particle for the end-tag check.
 *
 * Principle: the GPU gets what the VU got. The vertex stream is the VIF
 * UNPACK payload Packet.c / Primitive.c built (float4 quadwords, the GIF tag
 * of each batch included), the per-draw block is the VU1 data memory the
 * program reads (RdVuBlock = VuCB.mem), and the MSCALF code mc_SetMicroCode
 * chose picks the shader entry and the clip mode. Nothing is re-derived from
 * semantic transforms, so no rounding or convention differs from the PS2's
 * before the shader runs.
 *
 * Relation to rd.h: RdProg, RdMesh, RdMaterial and RdKey are rd.h's. The
 * functions below are the exact path. */
#ifndef PORT_RENDER_RD_MESH_H
#define PORT_RENDER_RD_MESH_H

#include <stdint.h>

#include "rd.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------ programs
 *
 * resident program  code  RdProg            shader entry      clip mode
 * normal_c (id 1)   32    RD_PROG_PRELIT    vu_prelit_vs      REGION
 *                   34    RD_PROG_PRELIT    vu_prelit_vs      NONE
 *                   36    RD_PROG_PRELIT    vu_prelit_vs      SCISSOR
 * normal_l (id 2)   32    RD_PROG_LIT       vu_lit_vs         REGION
 *                   34    RD_PROG_LIT_SPEC  vu_lit_spec_vs    REGION
 *                   36    RD_PROG_LIT       vu_lit_vs         SCISSOR
 *                   38    RD_PROG_REFLECT   vu_reflect_vs     REGION
 * cluster (id 3)    20    RD_PROG_SKIN      vu_skin_vs        REGION
 *                   22    RD_PROG_SKIN_SPEC vu_skin_spec_vs   REGION
 *                   24    RD_PROG_SKIN_SPEC vu_skin_debug_vs  REGION (debug_specular_flag)
 * mesh (id 4)       20    RD_PROG_GRID      vu_grid_vs        REGION
 *                   22    RD_PROG_GRID_LIT  vu_grid_lit_vs    REGION
 *                   24    RD_PROG_GRID_LIT  vu_grid_spec_vs   REGION (debug_specular_flag)
 * particle (id 5)   18    RD_PROG_PARTICLE  vu_particle_vs    (per particle)
 *
 * Pixel shader: vu_ps for all (sprite_ps's texture function, TEXA, alpha
 * test, DATE, dual-source output, on STQ). The code is what mc_SetMicroCode
 * returns for (mode, light, pass, clip); which program is resident comes
 * from reg_transMicroCode (lightMtx->mode, model->disp), so the pair
 * (program, code) is what selects the row, not the code alone. A code with
 * no row for the resident program (normal_c 38: SET_GSREGISTER's first
 * bundle) never occurs with consistent data; record it as an error. */

typedef enum RdVuClip {
    RD_VU_CLIP_REGION = 0, /* ICO_VU_CLIP_REGION: a vertex outside the GS window (x, y in
                             * 0..4094 exclusive, 0 < w < 16777214; cluster: mem[0]..mem[1])
                             * kept every triangle that uses it from being drawn on the PS2;
                             * the port drops them too where they reach the camera's picture
                             * (GS X 2048 -+ 256) and draws them clipped by the GPU wholly
                             * beside it and under the free camera (vu_common.hlsli
                             * vu_triangle_out) */
    RD_VU_CLIP_NONE = 1,   /* ICO_VU_CLIP_NONE: normal_c 34, everything drawn, X/Y wrap */
    RD_VU_CLIP_SCISSOR = 2 /* ICO_VU_CLIP_SCISSOR: code 36, clip in mem[20..23]'s space */
} RdVuClip;

/* Quadwords per vertex in the stream (pac_makeNormalStrip,
 * pac_makeClusterStrip, prim_makePacketMesh3D, PrimParticleObj). */
enum {
    RD_VU_QW_PRELIT = 3,   /* pos, ST (s, t, 1, strip flag), colour (r, g, b, 127) floats */
    RD_VU_QW_LIT = 4,      /* pos, normal, ST, colour */
    RD_VU_QW_SKIN = 5,     /* pos, normal, weights (int addr0, w0, int addr1, w1), ST, colour */
    RD_VU_QW_GRID = 2,     /* pos, ST; per batch: GIF tag, colour (two header qwords) */
    RD_VU_QW_GRID_LIT = 3, /* pos, normal, ST */
    RD_VU_QW_PARTICLE = 2  /* (x, y, z, size), (u, v, grey, alpha); header: 6 qwords */
};

/* ---------------------------------------------------- static meshes
 *
 * One RdMesh per PObjPart (pac_MakePacket), built once at load from the
 * packet Packet.c already makes: every VIF UNPACK payload (GIF tag, then
 * vertices; the DMA tags, VIF codes and the closing MSCNT left out) back to
 * back in the stream, in packet order. */

typedef struct RdVuBatchDesc {
    uint32_t firstQw;  /* the batch's GIF tag in qw[] (its NLOOP is the vertex count) */
    uint16_t material; /* index into the RdMaterial array of the draw (PacHeader.mat) */
    uint16_t group;    /* the PObjGroup / PacHeader it came from, for the dissolve and
                             specular passes that draw one group again */
} RdVuBatchDesc;

typedef struct RdVuMeshDesc {
    const float (*qw)[4]; /* the stream as Packet.c built it, read at creation */
    uint32_t qwCount;
    uint32_t qwPerVertex; /* RD_VU_QW_PRELIT / _LIT / _SKIN */
    uint32_t batchCount;
    const RdVuBatchDesc *batches;
    uint32_t materialCount;
    const char *debugName;
    /* The triangles' facing, from the EE (Packet.c, the packet's build: the
     * p2o strip records' normals, prelit parts included): bit v (of
     * facing[v >> 3], LSB first) set when the triangle the strip kicks at
     * vertex v (its corners v-2, v-1, v in the stream's order, numbered
     * across the batches without their GIF tags) winds against the sum of
     * its three normals; facingCount the stream's vertex count.  NULL when
     * the EE has none: a lit or skinned mesh takes its marks from the
     * stream's normals, a prelit one has none (rd_mesh.c markWinding,
     * ICO_VU_MARK_FLIP; the region rule's side bands are off for it) */
    const uint8_t *facing;
    uint32_t facingCount;
    /* The desc's identity (rd_vu_mesh_desc_hash) when the caller already
     * has it: rd_vu_facing_attach sets it (the packet's stream hashed once
     * for the facing store, the model pack's lookup and the record).  0:
     * rd_create_vu_mesh and rd_create_vu_mesh_replacement compute it.  It
     * must be the hash of qw as it is when the mesh is made: a caller that
     * changes the stream after the attach sets it to 0 or attaches again. */
    uint64_t hash;
} RdVuMeshDesc;

/* Builds, once:
 *   - the device vertex buffer (t0, space1): the batches' vertices without
 *     their GIF tags, numbered 0.. across the mesh in batch order (the
 *     shaders read no tag field: the count is in the index list, and each
 *     batch's PRIM bits, TME and ABE, are kept per batch for the material
 *     state); drawn with vu_draw = (0, qwPerVertex, flags, 0), vu_batch = 0;
 *   - the index buffer (uint32): for each batch and each of its vertices k
 *     (k-th in the batch, K in the mesh numbering) with k >= 2 and neither
 *     vertex k nor k-1 carrying the strip flag (ST.w < 1), the three indices
 *     ICO_VU_INDEX(K, 0..2) = K * 4 + corner (vu1ref_static_kicks is the
 *     rule); per batch its (firstIndex, indexCount).
 * Replay draws a run of batches with one material in one indexed draw
 * (REGION, NONE), or batch by batch, twice, under SCISSOR (see below). */
RdMesh rd_create_vu_mesh(const RdVuMeshDesc *desc);

/* The morph path (reg_setShape) rewrites the
 * vertex quadwords of a packet in place every tick; the PS2's DMA reads
 * them when the frame's lists are kicked, so every draw of the frame being
 * recorded sees the last write.  rd_update_vu_mesh re-reads the stream (the
 * same layout as at creation: desc->qw with the same batches) with that
 * meaning; it returns false (nothing written) for no such mesh, a NULL
 * stream or a replaced mesh (rd_create_vu_mesh_replacement), true otherwise.
 * Destroy frees the mesh; a mesh no frame has drawn for a while
 * may also be evicted when the registry fills (rd_vu_mesh_valid tells the
 * seki side to build it again from its packet; false too for a mesh
 * rd_vu_mesh_retire marked stale). */
bool rd_update_vu_mesh(RdMesh m, const float (*qw)[4]);

/* The EE's facing tables (RdVuMeshDesc.facing; Packet.c's packet builder,
 * the game thread only).  A packet's table is made while its strips are
 * written: rd_vu_facing_begin when the packet starts, then
 * rd_vu_facing_vertex for every vertex in the stream's order (stripFirst
 * on the first vertex of each strip; pos the p2o record's position, nrm
 * its normal, NULL when the record has none, which voids the packet's
 * table).  Bit v is set when the triangle kicked at vertex v (v-2, v-1, v,
 * the third vertex of its strip or later) winds against na + nb + nc:
 * dot(cross(b - a, c - a), na + nb + nc) < 0 in double, rd_mesh.c's
 * markWinding's test.  rd_vu_facing_attach, where the packet's mesh desc
 * is made: the table being made, when it has d's vertex count, is kept
 * under d's mesh hash (rd_vu_mesh_desc_hash), so a mesh built again later
 * from the same packet (an eviction, a morph copy, a model pack refusal)
 * finds it; d->facing and d->facingCount are set from the table kept under
 * d's hash (none: left as they are).  Returns d's hash, also set in
 * d->hash (0 for a desc rd_create_vu_mesh would refuse), so the caller's
 * model pack lookup and the mesh's record do not hash the stream again.  A hash two different tables were
 * kept under has none (counted and logged).  The tables live until the
 * process ends (about a bit a vertex of every packet built: the whole
 * disc's geometry is about half a megabyte; the store is emptied past
 * 32 MiB, logged). */
void rd_vu_facing_begin(void);
void rd_vu_facing_vertex(int stripFirst, const float *pos, const float *nrm);
uint64_t rd_vu_facing_attach(RdVuMeshDesc *d);
void rd_destroy_vu_mesh(RdMesh m);
bool rd_vu_mesh_valid(RdMesh m);

/* ------------------------------------------- model packs
 *
 * The identity of a mesh: XXH3-64 (xxh3_64, xxh3.h) over one byte stream,
 * little-endian:
 *   "ICOMESH1"                       8 bytes, no terminator
 *   u32 qwPerVertex
 *   u32 batchCount
 *   u32 vertexCount                  per batch, in batch order (the NLOOP)
 *   the vertex quadwords             every batch's, without its GIF tag, in
 *                                    batch order (vertexCount x qwPerVertex
 *                                    x 16 bytes; the stream rd_create_vu_mesh
 *                                    keeps)
 * PRIM, material, group, the model name and the GIF tags' other bits are
 * not in the key. rd_vu_mesh_desc_hash validates the desc as rd_create_vu_mesh
 * does and returns 0 for one rd_create_vu_mesh would refuse (a valid desc
 * hashing to 0 is not special-cased). vertexCount (may be NULL) receives
 * the total vertex count, normalW (may be NULL) the first vertex's normal.w
 * (quadword 1's w) for the lit and skinned layouts (qwPerVertex >= 4),
 * 0 for prelit or an empty stream; both 0 on a malformed desc.
 * rd_create_vu_mesh stores the same hash in the record (rd_vu_mesh_hash). */
uint64_t rd_vu_mesh_desc_hash(const RdVuMeshDesc *d, uint32_t *vertexCount, float *normalW);

/* A replacement's vertices: vertexCount x qwPerVertex quadwords in the
 * original's layout (RD_VU_QW_*: ST = (s, t, 1, flag), the strip flag
 * ST.w < 1 on a strip's first vertex; skinned weights as the original
 * packet holds them), and per batch the run of qw it draws.  Runs may be
 * in any order and may share vertices; the mesh copies them batch by batch.
 * batchCount <= the original's: batch i of the replacement draws in the
 * place of the original's batch i, batches past batchCount are empty. */
typedef struct RdVuReplacementBatch {
    uint32_t firstVertex, vertexCount; /* a vertex index into qw[] and a count */
} RdVuReplacementBatch;

typedef struct RdVuReplacement {
    const float (*qw)[4]; /* vertexCount * qwPerVertex quadwords */
    uint32_t vertexCount;
    uint32_t qwPerVertex; /* must equal the original's */
    const RdVuReplacementBatch *batches;
    uint32_t batchCount;
} RdVuReplacement;

/* Builds a mesh from rep that draws in the place of the mesh orig would
 * build: the index list from rep's strip flags by rd_create_vu_mesh's rule
 * (per batch, vertex k >= 2 kicks unless k or k-1 carries the flag), each
 * batch's PRIM from the original's GIF tag and material and group from
 * orig->batches, the original's batch and material counts; the record's
 * hash is orig's (rd_vu_mesh_desc_hash) and it is marked replaced.  name (NULL:
 * orig->debugName) names the record.  {0} when orig is malformed, the
 * layouts differ, rep has more batches than orig, a run lies outside
 * rep->qw, the total reaches 2^30 vertices, or memory runs out. */
RdMesh rd_create_vu_mesh_replacement(const RdVuMeshDesc *orig, const RdVuReplacement *rep,
                                     const char *name);

/* The record's hash (0: no such mesh, or one created from a raw stream)
 * and whether rd_create_vu_mesh_replacement built it.  rd_update_vu_mesh on a
 * replaced mesh returns false without writing (the morph path must fall
 * back to the original). */
uint64_t rd_vu_mesh_hash(RdMesh m);
bool rd_vu_mesh_replaced(RdMesh m);

/* Marks stale every live VU mesh for which pred(hash, replaced, user) is
 * true (pred NULL: every one; the interpolation's scratch meshes are never
 * offered).  A stale mesh fails rd_vu_mesh_valid at once, so the seki side
 * builds it again on its next draw (with or without the pack), while the
 * record stays for the frames already recorded with it: it is freed at a
 * rd_begin_frame once three frames have opened since its last draw (the
 * retained interpolation frames keep theirs), not while photo mode holds a
 * pinned frame.  Recording only, no device needed. */
void rd_vu_mesh_retire(bool (*pred)(uint64_t hash, bool replaced, void *user), void *user);

/* Save states (port/game/state_host.c).  A load brings back packets whose
 * mesh ids (PacHeader.pad9C) were handed out by the saving run, which may
 * name meshes of this run.  rd_vu_mesh_gen_high: the highest generation any
 * slot has had (a save stores it).  rd_drop_vu_meshes: every live VU mesh
 * retired (rd_vu_mesh_retire with no predicate) and every slot's next
 * generation put above savedGenHigh and this run's highest, so no id the
 * saving run made names a mesh made after the load (16-bit generations:
 * 65535 of them before a wrap).  Recording only, no device needed.  It
 * also has the occlusion test's verdicts forgotten (rd__occ_pay_forget,
 * rd_occ_pay.h): a load is a change of the measure's basis. */
uint32_t rd_vu_mesh_gen_high(void);
void rd_drop_vu_meshes(uint32_t savedGenHigh);

/* The fields of the game's memory a mesh id was written into (Packet.c
 * writes each packet's into PacHeader.pad9C): rd_vu_mesh_note_field records
 * the 4-byte field at `field` and the id written, the latest per field, for
 * the life of the process (a load keeps the list: the restored packets
 * hold ids this list knows).  rd_vu_mesh_each_field calls fn for every
 * field inside [lo, hi) (only those are read: a field elsewhere may be
 * freed memory) that still holds the id last noted for it: a save state's hash of
 * the game's memory leaves those out (port/game/state_host.c dev_hash), a
 * host handle two runs of the same play hold differently.  Returns the
 * fields reported.  A full table stops noting (one log line). */
void rd_vu_mesh_note_field(void *field, uint32_t id);
size_t rd_vu_mesh_each_field(const void *lo, const void *hi,
                             void (*fn)(const void *field, void *user), void *user);

/* --------------------------------------------------------- per draw */

/* VU1 data memory 0..35 as the program reads it: IcoVuCB.mem, the slot map
 * in vu_common.hlsli. Filled by the seki sites from the packets they build:
 *   0..15  the RdVuCommon block in force at the draw's list position
 *          (rd_get_vu_common)
 *          with qw 2 as SET_UVOFFSET left it (xy: the bound texture's
 *          t->uv scroll or clearUVOffset's zero; it persists in VU memory
 *          until the next SET_UVOFFSET or common block, so a draw without
 *          its own texture packet inherits it) and, for cluster, w = the
 *          fade alpha of reg_setCMatrixPacket
 *   16..27 normal programs: reg_setNMatrixPacket / reg_setMMatrixPacket's 12
 *          qwords (+0x140 x node, +0x200 x node, +0x80 x node). Mesh:
 *          setMatrix's matrix at 16..19. Particle: mtx at 16..19, lmtx
 *          (matrixptr + 0xC0) at 20..23
 *   28..35 the 8 light qwords (normal: reg_set*MatrixPacket_setLight;
 *          cluster: reg_setCMatrixPacket_light; mesh: setLight's lb then la) */
typedef struct RdVuBlock {
    float mem[36][4];
} RdVuBlock;

/* The kind of the UV scroll in mem[2].xy (RdVuDraw.scroll,
 * RdVuPayload.scroll).  Texture.c's sine scroll (ampU / ampV) is never
 * wrapped, so the interpolation blends it straight; a linear scroll's step
 * of more than 1 is its wrap by 2 (rd_interp.c lerpWrap).  The seki side
 * marks a sine axis in the texture's SET_UVOFFSET quadword (z for U, w for
 * V, nonzero; the microprograms move only x and y), rd_vu_call keeps it per
 * list until the next one or the next common block. */
#define RD_VU_SCROLL_SINE_U 1u
#define RD_VU_SCROLL_SINE_V 2u

/* How a normal program's model matrices (mem 16..27) relate to the frame's
 * camera (RdVuDraw.view, the recorded RDC_MESH's b[4]).  reg_setMMatrixPacket
 * (RegistPacket.c) builds a part whose node has flag 2 in the camera's space
 * (+0x640, the 500 unit screen, times the node's own place in view space:
 * the part follows the camera) and one with flag 4 as a billboard (+0xC0
 * times a matrix whose rotation is the view's: the part faces the camera
 * from its place in the world).  rd_interp.c re-bases a draw on the blended
 * camera by its view; 0 in every other draw and in older dumps. */
#define RD_VU_VIEW_WORLD 0u  /* the model matrices are through the view */
#define RD_VU_VIEW_LOCKED 1u /* node flag 2: in the camera's space */
#define RD_VU_VIEW_FACING 2u /* node flag 4: placed in the world, facing the camera */

typedef struct RdVuDraw {
    RdProg prog;
    uint8_t code;   /* the MSCALF code */
    uint8_t clip;   /* RdVuClip, from the table above */
    uint8_t scroll; /* RD_VU_SCROLL_*: which axes of mem[2]'s UV offset are sine scrolls */
    uint8_t view;   /* RD_VU_VIEW_* */
    /* a clip plane in the model's space (rd_chain.h, Natural chains):
     * plane RD_CHAIN_PLANE_* (0 none), drawn where the vertex's coordinate
     * on the plane's axis, negated for RD_CHAIN_PLANE_NEG, + planeOffset
     * is not negative; static prelit and lit meshes */
    uint8_t plane;
    float planeOffset;
    RdVuBlock vu;
    /* skinned: the quadwords SET_CLUSTER_MATRIX copied to VU memory 16..
     * (bone i at 16 + 4 i: nodeMtx x clusterMtx), boneQw = 4 x bones; the
     * draw binds them as VuBoneCB (b3, space1) */
    const float (*bones)[4];
    uint32_t boneQw;
    /* batches to draw (a reg_disp* pass draws a material group or all) */
    uint32_t firstBatch, batchCount;
    const RdMaterial *materials; /* the mesh's materialCount entries */
} RdVuDraw;

/* reg_dispNObj / reg_dispLObj / reg_dispCObj and the specular, reflection
 * and dissolve passes: records an RDC_MESH (or RDC_SKINNED when bones is
 * set) with the payload below.
 *
 * materials may be NULL, and the seki sites pass NULL. The
 * GS state a batch draws with (TEX0, TEX1, CLAMP, ALPHA, FBA, TEST, the
 * batch tag's PRIM.ABE/TME, ...) is the state block at the command's
 * position: the material, texture, dissolve, specular and reflection
 * packets reach the GS through SET_GSREGISTER in order with the meshes, so
 * the seki layer decodes them into ordinary rd state commands
 * (GifPacket.c's decoder, gif_HostWriteRegs) and they leak between draws
 * and lists exactly as on the GS. A non-NULL materials array is recorded
 * but not applied. */
void rd_draw_vu_mesh(RdMesh m, const RdVuDraw *d, RdKey key);

/* ------------------------------------- VU1 state per list
 *
 * VU1 data memory and the VF registers the programs keep between MSCALs
 * persist across draws and across lists (one VU, the 13 lists kicked in
 * order). Every list's chain, though, re-establishes what its draws read
 * before drawing: gsb_MakeCommonMatrix references the common block from the
 * current position of all 13 lists (and gsb_SetGsDefault at their heads),
 * and each object chains its own matrix and light packets into every list
 * it draws in. So rd keeps, at record time, one VU image per list, as the
 * chains recorded into that list so far leave it: the common block
 * (rd_set_vu_common updates all 13), the SET_* uploads, the UV offset
 * (SET_UVOFFSET, which persists until the next one or the next common
 * block), the resident program (mc_TransMicroCode) and the BEGIN code of
 * the last MSCALF. A draw takes its VuCB from the image of its list at its
 * position.
 *
 * rd_vu_program  the resident program of the current list: 1 normal_c,
 *               2 normal_l, 3 cluster, 4 mesh, 5 particle (MicroCodeAddress)
 * rd_vu_call     MSCAL / MSCALF code with the quadwords the preceding VIF
 *               UNPACKs left at TOP: SET_UVOFFSET (2), SET_*_MATRIX (16),
 *               SET_*_LIGHT (18; particle: BEGIN_PARTICLE), and the BEGIN
 *               codes (20..24, 32..38), which are remembered for the next
 *               batches. Code 0 (SET_GSREGISTER) is the caller's: the A+D
 *               payload goes to the GS register decoder.
 * rd_vu_draw_from_state
 *               fills prog, code, clip, vu and bones of a draw from the
 *               current list's image; false (and a once-per-pair log) when
 *               the (program, code) pair has no row in the table above. */
void rd_vu_program(int id);
int rd_vu_current_program(void);
void rd_vu_call(int code, const float (*top)[4], uint32_t qw);
bool rd_vu_draw_from_state(RdVuDraw *d);

/* ------------------------------------------------------ grids (mesh.vsm)
 * prim_DispMesh3D: the Mesh3D packet buffer of the frame (m->bufs[buffer_ID],
 * Mesh3D.qwc quadwords) copied into the frame as it is. Per strip it holds
 * the DpkHead's VIF qword, the GIF tag, the colour, stripLen vertices and
 * the MSCNT qword; every strip has stripLen vertices, so one draw covers the
 * grid: vu_draw = (0, qwPerVertex, flags, stripLen), vu_batch = (3, 1): the
 * shader skips the VIF qword with the header and the MSCNT with the
 * trailer, and reads the colour as the header's last qword. Indices: per
 * strip b, k = 2 .. stripLen - 1 (no strip flag in mesh.vsm). */
typedef struct RdVuGridDraw {
    const float (*qw)[4]; /* Mesh3D.bufs[buffer_ID], Mesh3D.qwc quadwords */
    uint32_t strips;      /* Mesh3D.strips */
    uint32_t stripLen;    /* Mesh3D.stripLen: vertices per batch */
    uint32_t lit;         /* Mesh3D.lit: RD_VU_QW_GRID_LIT layout */
    uint8_t code;         /* 20, 22 or 24 */
    uint8_t _pad[3];
    RdVuBlock vu; /* mem[16..19] = setMatrix, mem[28..35] = setLight (lb, la) */
    RdMaterial material;
} RdVuGridDraw;

void rd_draw_vu_grid(const RdVuGridDraw *d, RdKey key);

/* -------------------------------------------------- particles (particle.vsm)
 * prim_DispParticle: the PrimParticleObj of the frame from num on (count,
 * the two GIF tags, clip window, (size scale, du, dv), two qwords per
 * particle), 6 + 2 * count quadwords, copied. Drawn non-indexed, six
 * vertices per particle; a skipped particle (alpha 0, a corner outside the
 * window) gives an empty quad. */
typedef struct RdVuParticleDraw {
    const float (*qw)[4];
    uint32_t count; /* PrimParticle.num (at most 80) */
    uint32_t _pad;
    RdVuBlock vu;        /* mem[16..19] = mtx, mem[20..23] = lmtx (SET_PARTICLE_MATRIX) */
    RdMaterial material; /* the particle texture; PRIM 0xD6: TME, ABE (AA1: no effect on sprites) */
} RdVuParticleDraw;

void rd_draw_vu_particles(const RdVuParticleDraw *d, RdKey key);

/* ------------------------------------------------- the recorded payload
 *
 * RDC_MESH / RDC_SKINNED / RDC_GRID / RDC_PARTICLES keep their rd_internal.h
 * meaning (u[0] mesh, b[0] RdProg, u[1] payload offset, u[2] payload size)
 * with this payload in the frame arena, 8-byte aligned (rd__frame_payload):
 *
 *   RdVuPayload                  the fixed part
 *   RdVuBlock                    VuCB.mem for the draw
 *   bones[boneQw][4]             RDC_SKINNED only
 *   stream[streamQw][4]          RDC_GRID / RDC_PARTICLES only (the frame's copy)
 *   RdMaterial[materialCount]
 *   RdVuCards, words[cards.words]  the card verdicts (below), RDC_MESH /
 *                                RDC_SKINNED / RDC_GRID under the region
 *                                rule's card test; absent otherwise and in
 *                                the dumps from before it
 *
 * Replay per batch in order (the PS2 draws batch after batch, material
 * packets between them): bind the batch's material state, then
 *   REGION / NONE: one indexed draw of the batch's index range;
 *   SCISSOR: two, vu_draw.z | ICO_VU_CUT_ONLY then | ICO_VU_KICK_ONLY:
 *     SCISSOR_COMMON kicks its fans during the loop, before the batch's own
 *     packet, so the clipped triangles of a batch come first;
 * merging batches with the same material and clip mode into one draw is
 * correct except under SCISSOR (the cut-first order is per batch). */
typedef struct RdVuPayload {
    uint8_t code, clip, prog, scroll; /* scroll: RD_VU_SCROLL_* */
    uint32_t firstBatch, batchCount;
    uint32_t boneQw;        /* RDC_SKINNED */
    uint32_t streamQw;      /* RDC_GRID / RDC_PARTICLES: the copied stream */
    uint32_t vertsPerBatch; /* RDC_GRID: stripLen; RDC_PARTICLES: count */
    uint32_t qwPerVertex;
    uint32_t materialCount;
} RdVuPayload;

/* The card verdicts of a draw (the region rule's card test,
 * vu_common.hlsli vu_strip_card; docs/port/VU1_PROGRAMS.md "The card
 * test"): rd_draw_vu_mesh and rd_draw_vu_grid decide, once per tick and
 * only in a state other than out of the box (rd__vu_extended), whether
 * each free-standing strip of the draw is a card (no triangle of it passes
 * the region test at the tick's camera, vu1_ref.h vu1ref_strip_card) and
 * write two bits per vertex of the vertices firstKick .. firstKick +
 * kickCount - 1 (the span of the draw's free-standing strips; every
 * vertex of a card's strip, so every one of its kicks, carries them):
 * vertex i's are bits 2 (i % 16) and 2 (i % 16) + 1 of words[i / 16], the
 * first the verdict at the tick before, the second at this tick.  The
 * draw records both as this tick's; rd_interp.c, blending the draw from
 * the tick before's, sets the first from that tick's (rd__vu_cards_merge).
 * any: bit 0 some vertex's first bit is set, bit 1 some second; words a
 * multiple of 4 (whole quadwords, as the replay hands them to VuBoneCB).
 * The section's size depends only on the mesh and the batch range, but it
 * is recorded only under the region rule (rd_mesh.c cardKind: clip mode
 * REGION), and the game switches a packet to the SCISSOR code when its box
 * crosses the screen's edge (reg_clipPacketBoundingBox), so the two ticks'
 * payloads of a draw can differ by the section: the interpolation pairs
 * them by their headers and each side's own size (rd_interp.c blendVu,
 * rd__vu_cards_merge).  A dump
 * whose draws have none (one from before them, or recorded out of the box)
 * gets them at load (rd__vu_cards_fill_frame), whatever its replay's
 * settings. */
typedef struct RdVuCards {
    uint32_t firstKick, kickCount, any, words;
} RdVuCards;

#ifdef __cplusplus
}
#endif

#endif
