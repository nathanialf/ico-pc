/* rd_upload.c: what a replay uploads before its first pass, and the upload
 * ring it takes it from.
 *
 * The ring: one upload buffer a frame slot (g_rd.ring), sized for the frame
 * before its list is begun (rd__estimate_ring, rd__texture_ring_bytes) and
 * grown, never shrunk, by rd__ensure_ring; rd_replay.c rd__ring_alloc hands
 * out its bytes.  The uploads: dirty game textures and their levels, texture
 * pack replacements (rd__upload_dirty_textures), the static meshes into the
 * device arena (rd__upload_meshes), and the first clear of a target with a
 * new texture (rd__clear_new_targets).  Everything is recorded into the
 * replay's command list (rd__replay_cl) on the ring of its frame slot
 * (rd__ring_slot).  The texture uploads and the fog's table go after the VU
 * pre-pass, in a window of the ring reserved before it (rd_upload_late.h).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rd_internal.h"
#include "rd_cpu_phase.h"   /* a release candidate's split of the begin */
#include "rd_arena_guard.h" /* a rewrite into a fresh range */
#include "rd_plain_draw.h"
#include "rd_diag_notes.h" /* the grow line's words */
#include "rd_layer.h"
#include "rd_mblur_axis.h" /* the motion blur's table, uploaded with the picture's */
#include "rd_live_held.h"  /* the live check's held bytes written back */
#include "rd_velocity.h"
#include "rd_vu_skin_check.h"
#include "rd_vtx_pos.h" /* the position-only stream, the grids' shared lists */
#include "rd_vu_share.h"
#include "rd_mesh.h"
#include "rd_stencil_selftest.h"
#include "rd_tex.h"
#include "rd_tex_decode.h"
#include "rd_tex_need.h"   /* a changed texture no draw samples waits */
#include "rd_tex_phases.h" /* a content the device holds already */
#include "rd_hold.h"       /* a texture changed (the paused scene's hold) */
#include "rd_upload_late.h"
#include "rd_why_fake.h"
#include "rd_price_env.h" /* a release candidate's textures first on OpenGL */
#include "shader_consts.h"
#include "texpack.h"

/* The levels a game texture can take in the settings in force: the full
 * chain with power-of-two sides under the Enhanced filter or in the
 * Original preset, else 1.  What its draws do with its alpha is noted while
 * this is above 1 (rd_replay.c noteMipUse), made levels or not. */
uint8_t rd__tex_chain_levels(const RdTexRec *t)
{
    if (t->replacement) {
        return t->mipLevels; /* texture packs: the image's own levels, whatever the filter */
    }
    if (rd__tex_own_levels(t)) {
        return t->gsLevels; /* the TIM2's own levels, whatever the filter */
    }
    if ((!g_rd.filterUpgrade && g_rd.settings.preset != RD_PRESET_ORIGINAL) ||
        rd__texel_is_coverage(t->format) || t->w < 2 || t->h < 2 || (t->w & (t->w - 1)) ||
        (t->h & (t->h - 1))) {
        return 1;
    }
    uint8_t n = 1;
    for (uint32_t m = t->w > t->h ? t->w : t->h; m > 1; m >>= 1) {
        n++;
    }
    return n;
}

/* The levels it gets: those a draw can sample.  Under the original filter
 * only the Original preset's draws whose TEX1 mipmaps read past level 0, at
 * most level MXL (rd_replay.c drawGsLevels, gsLodWord), so the chain there
 * ends at the furthest MXL the texture was stored with or a picture drew it
 * with (RdTexRec.gsNeed, rd__tex_levels_hint, rd__tex_levels_scan), and most textures have level 0
 * alone: each level is an upload of its own. */
static uint8_t texLevels(const RdTexRec *t)
{
    static int s_all = -1; /* the tests' ICO_RD_FAKE_ALL_LEVELS=1: every chain whole */
    if (s_all < 0) {
        const char *e = getenv("ICO_RD_FAKE_ALL_LEVELS");
        s_all = e && e[0] == '1';
        if (s_all) {
            fprintf(stderr, "rd: every texture is uploaded with its whole mip chain "
                            "(ICO_RD_FAKE_ALL_LEVELS, the tests)\n");
        }
    }
    const uint8_t n = rd__tex_chain_levels(t);
    if (s_all || g_rd.filterUpgrade || t->replacement || (rd__tex_own_levels(t) && !t->gsReduced)) {
        return n;
    }
    const uint8_t need = t->gsNeed ? t->gsNeed : 1;
    return need < n ? need : n;
}

/* its uploaded mips are not the ones the settings in force ask for: the
   disc's own for the Original preset, built from the base for the others
   (RdTexRec.gsReduced) */
static bool otherMips(const RdTexRec *t, uint8_t levels)
{
    return levels > 1 && t->mipLevels > 1 && !t->replacement &&
           (t->mipOwn != 0) != rd__tex_own_levels(t);
}

/* What a game texture's next upload does: its levels and whether a sheet's
 * texels are baked, and `remake`, a new RHI texture for them.  Levels past
 * the ones wanted stay as they are while the texels do (no draw samples
 * them: texSampler, drawGsLevels), so a preset change uploads the textures
 * that miss a level and no other.  Returns whether it is uploaded. */
typedef struct TexNext {
    uint8_t levels, baked;
    bool remake;
} TexNext;

static bool texNext(const RdTexRec *t, TexNext *x)
{
    x->levels = texLevels(t);
    x->baked = (uint8_t)rd__sheet_baked(t);
    x->remake = t->rhi.id && (t->sheetBaked != x->baked || otherMips(t, x->levels) ||
                              (t->dirty ? t->mipLevels != x->levels : t->mipLevels < x->levels));
    return t->dirty || x->remake;
}

void rd__tex_levels_hint(RdTexRec *t, uint32_t tex1Lod)
{
    const uint8_t need = rd_tex1_mipmapped(tex1Lod) ? (uint8_t)(RD_TEX1_MXL(tex1Lod) + 1u) : 0u;
    if (t && need > t->gsNeed) {
        t->gsNeed = need;
    }
}

/* a texture bound under a TEX1: the levels its draws can reach */
static void levelsNeed(uint32_t id, uint32_t tex1Lod)
{
    RdTexRec *t = id && rd_tex1_mipmapped(tex1Lod) ? rd__tex_rec(id) : NULL;
    if (!t || t->kind != RD_TEXKIND_IMAGE || t->replacement) {
        return;
    }
    rd__tex_levels_hint(t, tex1Lod);
    if (!t->dirty && t->rhi.id && (t->mipLevels < texLevels(t) || otherMips(t, texLevels(t)))) {
        /* its levels made before this picture's draws */
        rd__hold_tex_changed(t, RD_HOLD_TEX_LEVELS);
        g_rd.texDirtyCount++;
        t->dirty = 1;
        t->dirtyX0 = t->dirtyY0 = 0;
        t->dirtyX1 = t->w;
        t->dirtyY1 = t->h;
    }
}

void rd__tex_levels_scan(const RdFrame *f, int keep)
{
    if (g_rd.settings.preset != RD_PRESET_ORIGINAL || g_rd.filterUpgrade) {
        return; /* no draw at the GS's level, or every chain whole */
    }
    /* the texture and the TEX1 in force at each command that is no state
       (texturing off counts too: never a level too few).  Not at the state
       commands: a bind writes TEX1 before the texture, and the texture of the
       bind before would take the next one's levels */
    uint32_t tex = f->startState.tex, lod = f->startState.tex1Lod;
    bool changed = true;
    for (int l = rd__first_list(keep); l < RD_LIST_COUNT; l++) {
        const RdCmdList *cl = &f->lists[l];
        for (uint32_t i = 0; i < cl->count; i++) {
            const RdCmd *c = &cl->cmds[i];
            if (c->type == RDC_TEXTURE) {
                tex = c->u[0];
                changed = true;
            } else if (c->type == RDC_FILTER) {
                lod = c->u[0];
                changed = true;
            } else if (changed && !rd__cmd_is_state(c->type) && c->type != RDC_NOP) {
                levelsNeed(tex, lod);
                changed = false;
            }
        }
    }
}

/* Texture packs: a replacement's levels as rd__upload_dirty_textures lays them out,
 * each row of texels (or of 4x4 blocks) padded to copyRowPitchAlign, each
 * level at an offset aligned for the backend and the block.  Replacements
 * of more than RD_REPLACEMENT_RING_MAX bytes bypass the ring (a 4096 x
 * 4096 RGBA8 image with its chain is 85 MB; the ring of every frame slot
 * would keep that size) through a buffer of their own. */
#define RD_REPLACEMENT_RING_MAX (4ull << 20)

static uint64_t replacementOffsetAlign(const RdTexRec *t)
{
    const uint64_t oa = rhi_limits()->copyOffsetAlign ? rhi_limits()->copyOffsetAlign : 1u;
    const uint64_t bb = rd__texel_block_bytes(t->format);
    return oa > bb ? oa : bb; /* both powers of two: the larger is a multiple of the other */
}

static uint64_t replacementLevelPitch(const RdTexRec *t, uint32_t w)
{
    const uint64_t pa = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t bw = rd__texel_block_w(t->format);
    const uint64_t row = (uint64_t)((w + bw - 1) / bw) * rd__texel_block_bytes(t->format);
    return (row + pa - 1) / pa * pa;
}

static uint64_t replacementBytes(const RdTexRec *t)
{
    const TexpackImage *p = t->pending;
    const uint64_t oa = replacementOffsetAlign(t);
    const uint32_t bw = rd__texel_block_w(t->format);
    uint64_t total = 0;
    for (uint32_t l = 0; p && l < p->levels; l++) {
        total += replacementLevelPitch(t, p->lv[l].w) * ((p->lv[l].h + bw - 1) / bw) + oa;
    }
    return total;
}

static uint32_t s_tableWalks;

uint32_t rd__upload_table_walks(void)
{
    return s_tableWalks;
}

/* no texture is dirty but those that wait for a draw (rd_tex_need.h), and the
 * filter option is the last walk's: the texture table is not walked */
static bool nothingToUpload(void)
{
    return (g_rd.texDirtyCount == 0 || rd__tex_need_all_wait()) &&
           g_rd.texLevelsFilter == (int)g_rd.filterUpgrade;
}

/* the ring bytes rd__upload_dirty_textures will take now, as it lays them
 * out (the changed rectangle of a texture uploaded in place, a whole one
 * with its levels, a small replacement), so the window the late uploads
 * take wastes no ring bytes on a replay that re-uploads a rectangle (the
 * Direct3D 11 backend writes every byte up to the ring's end at a submit,
 * and the uploads' figure counts them); one it misses takes the ring's
 * end.  wholeRects: a changed rectangle as the whole texture (the ring's
 * size) */
static uint64_t textureBytes(bool wholeRects)
{
    const uint64_t pitchA = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint64_t offA = rhi_limits()->copyOffsetAlign ? rhi_limits()->copyOffsetAlign : 1u;
    if (nothingToUpload()) {
        return 0;
    }
    s_tableWalks++;
    uint64_t total = 0;
    for (uint32_t i = 0; i < RD_MAX_TEXTURES; i++) {
        const RdTexRec *t = &g_rd.textures[i];
        if (!t->live || t->kind != RD_TEXKIND_IMAGE || rd__tex_need_waits(t)) {
            continue;
        }
        if (t->replacement) {
            const uint64_t b = t->dirty && t->pending ? replacementBytes(t) : 0;
            total += b <= RD_REPLACEMENT_RING_MAX ? b : 0;
            continue;
        }
        TexNext x;
        if (!texNext(t, &x)) {
            continue;
        }
        const uint32_t bpp = rd__tex_device_bytes(t);
        const uint32_t dw = rd__tex_device_w(t), dh = rd__tex_device_h(t);
        uint32_t rx = 0, ry = 0, rw = dw, rh = dh;
        if (!wholeRects && t->rhi.id && !x.remake && x.levels <= 1 && t->dirtyX1 > t->dirtyX0 &&
            t->dirtyY1 > t->dirtyY0 && t->dirtyX1 <= t->w && t->dirtyY1 <= t->h) {
            rx = t->dirtyX0;
            ry = t->dirtyY0;
            rw = t->dirtyX1 - t->dirtyX0;
            rh = t->dirtyY1 - t->dirtyY0;
            if (x.baked) {
                rd__sheet_bake_grow(t, dw, dh, &rx, &ry, &rw, &rh);
            }
        }
        total += ((uint64_t)rw * bpp + pitchA - 1) / pitchA * pitchA * rh + offA;
        uint32_t w = t->w, h = t->h;
        for (uint32_t l = 1; l < x.levels; l++) {
            w = w > 1 ? w / 2 : 1;
            h = h > 1 ? h / 2 : 1;
            total += ((uint64_t)w * 4u + pitchA - 1) / pitchA * pitchA * h + offA;
        }
    }
    return total;
}

uint64_t rd__estimate_ring(const RdFrame *f, int keep, bool look)
{
    const uint64_t align = rhi_limits()->uniformAlign;
    const uint64_t pitchA = rhi_limits()->copyRowPitchAlign;
    uint64_t total = 64 * 1024; /* the vertex pre-pass's DrawCB among it */
    /* with PRIM.AA1 anywhere in the frame, room for every
     * screen command's AA1 geometry too (at most 7 vertices per expanded
     * vertex, 21 per vertex of a triangle strip) */
    int hasAa1 = f->startState.aa1 != 0;
    for (int l = rd__first_list(keep); l < RD_LIST_COUNT && !hasAa1; l++) {
        for (uint32_t i = 0; i < f->lists[l].count && !hasAa1; i++) {
            hasAa1 = f->lists[l].cmds[i].type == RDC_AA1;
        }
    }
    for (int l = rd__first_list(keep); l < RD_LIST_COUNT; l++) {
        const RdCmdList *cl = &f->lists[l];
        for (uint32_t i = 0; i < cl->count; i++) {
            const RdCmd *c = &cl->cmds[i];
            if (look) {
                rd__tex_need_cmd(c); /* a changed texture it samples (rd_tex_need.h) */
            }
            total += 4 * align;
            if (c->type == RDC_SCREEN) {
                total += (uint64_t)c->u[1] * 6 * sizeof(IcoSpriteVertex) + 16;
                /* a triangle command's planes: at most 3 vertices a vertex */
                total += (uint64_t)c->u[1] * 3 * sizeof(IcoSpritePlaneVertex) + 16;
                if (hasAa1) {
                    total += (uint64_t)c->u[1] * 21 * sizeof(IcoSpriteAa1Vertex) + 16;
                }
            } else if (c->type == RDC_SHADOW_STRIP) {
                /* the triangles, or a strip's 3 (n - 2) */
                total += ((uint64_t)c->u[0] * 3 + c->u[3]) * sizeof(IcoSpriteVertex) + 64;
            } else if (c->type == RDC_SHADOW_RESOLVE) {
                total += (RD_SHADOW_RESOLVE_PASSES + 1) * (sizeof(IcoDrawCB) + align);
            } else if (c->type == RDC_POST_STUB && c->b[0] == RD_POST_FOG) {
                /* the fog: the sprite, the LUT upload, two DrawCBs */
                total += 6 * sizeof(IcoSpriteVertex) + 16 + 256 * 4 + pitchA +
                         rhi_limits()->copyOffsetAlign + 2 * (sizeof(IcoDrawCB) + align);
            } else if (c->type >= RDC_MESH && c->type <= RDC_PARTICLES) {
                /* VU draws: per pass DrawCB + VuCB, the bones, the stream and
                 * the indices (a mesh drawn twice is counted twice) */
                RdVuPayload p;
                memcpy(&p, f->payload + c->u[1], sizeof(p));
                const uint64_t passes = 4 * (2 * (uint64_t)(p.batchCount ? p.batchCount : 1) + 1);
                total += passes * (sizeof(IcoDrawCB) + sizeof(IcoVuCB) + 2 * align);
                total += sizeof(IcoVuBoneCB) + align + (uint64_t)p.streamQw * 16 + align;
                /* the vertex pre-pass's VuCB (rd_replay_vu.c rd__vu_prepass) */
                total += sizeof(IcoVuCB) + align;
                /* its batches (g_rd.vuPreBatch, rd_replay_vu_passes.inc preBatchDraw):
                 * a table entry for each of the command's at most five
                 * stage draws, and at worst a batch (its DrawCB) each */
                total += 5 * 16 + 16 + 5 * (sizeof(IcoDrawCB) + align);
                total += (uint64_t)p.batchCount * (p.vertsPerBatch + 1) * 12 + 16;
                /* the draw merge (g_rd.vuMerge, rd_replay_vu.c vuDraw): a
                 * table entry each of the command's draws and its run's
                 * table, and its index list once more in its run's (a
                 * grid's from its shape, a mesh's at most its whole list) */
                total += (passes / 4u + 1u) * 32u + 256u;
                if (c->type != RDC_PARTICLES && (c->u[3] & RD_VU_PREV) != 0u) {
                    /* the velocity (rd_velocity.h; rd_replay_vu.c "the
                     * velocity pass"): the second record's VuCB, bones,
                     * stream and batch entry, a VuCB a velocity draw, the
                     * pass's DrawCB */
                    total += sizeof(IcoVuCB) + sizeof(IcoVuBoneCB) + (uint64_t)p.streamQw * 16 +
                             4 * align + 32;
                    total += (passes / 4u + 1u) * (sizeof(IcoVuCB) + align) + sizeof(IcoDrawCB);
                }
                total += (uint64_t)p.batchCount * (p.vertsPerBatch + 1) * 12 + 16;
                if (c->type == RDC_GRID) {
                    /* the native draw's shared list (rd_vtx_pos.h) */
                    total += rd__vtx_pos_grid_ring_bytes(p.batchCount, p.vertsPerBatch);
                }
                const RdMeshRec *m = c->type <= RDC_SKINNED ? rd__mesh_rec(c->u[0]) : NULL;
                if (m) {
                    /* its upload: stream, marks and index lists, the shared
                       vertices' list wherever the upload below may write it
                       (rd_vu_share.h: the same count the writes take) */
                    total += rd__mesh_ring_bytes(m, c, &p, align);
                    total += (uint64_t)m->indexCount * 4 + 16; /* its run's copy */
                    /* the tests' plain draw's corners and lists (rd_plain_draw.h) */
                    total += rd__plain_ring_bytes(m->indexCount);
                }
            }
        }
    }
    rd__tex_need_end();
    /* the skin check's probes and copies (rd_vu_skin_check.c rd__vu_skin_end) */
    return total + rd__texture_ring_bytes() + rd__vu_skin_ring_bytes() +
           rd__mblur_axis_ring_bytes(); /* the motion blur's table (rd_mblur_axis.c) */
}

static void takeKept(void);

uint64_t rd__texture_ring_bytes(void)
{
    /* the decodes in flight into their textures first: their dirty
       rectangles are what the ring holds (rd_tex_decode.h) */
    rdtex__settle_jobs();
    takeKept();
    /* as rd__upload_dirty_textures lays them out, but a changed rectangle
       counted whole (a decode or a draw's mip use can widen it), and the
       window's alignment (rd__upload_late_reserve) */
    return textureBytes(true) + 256u;
}

uint64_t g_rdRingFailOver; /* rd_internal.h: a test's refusal of larger rings */

/* each slot's ring: when it was made, when last asked for (the grow
   line's words, rd_diag_notes.h) */
static RdRingNote s_ringNote[RHI_FRAMES_IN_FLIGHT];

static bool newRing(uint64_t cap)
{
    if (g_rdRingFailOver && cap > g_rdRingFailOver) {
        return false;
    }
    const RhiBuffer b = rhi_create_buffer(&(RhiBufferDesc){
        cap,
        RHI_BUF_VERTEX | RHI_BUF_INDEX | RHI_BUF_UNIFORM | RHI_BUF_STORAGE_READ | RHI_BUF_COPY_SRC,
        RHI_MEM_UPLOAD, "rd ring"});
    uint8_t *map = b.id ? rhi_map_buffer(b) : NULL;
    if (!map) {
        if (b.id) {
            rhi_destroy_buffer(b);
        }
        return false;
    }
    if (g_rd.ring[rd__ring_slot()].id) {
        rhi_destroy_buffer(
            g_rd.ring[rd__ring_slot()]); /* deferred: this slot's last use may be in flight */
    }
    g_rd.ring[rd__ring_slot()] = b;
    g_rd.ringMap[rd__ring_slot()] = map;
    g_rd.ringCap[rd__ring_slot()] = cap;
    rd_ring_note_made(&s_ringNote[rd__ring_slot()], rd__now_ms());
    return true;
}

/* The slot's ring of at least `need` bytes: a new one is made before the
   old one goes, so when it cannot be had (issue 87: a full PCIe BAR
   window) the old ring stays and the next frame that fits draws */
bool rd__ensure_ring(uint64_t need)
{
    const uint32_t slot = rd__ring_slot();
    const uint64_t have = g_rd.ringCap[slot];

    if (have >= need) {
        /* a ring that grew for a stage change's burst (68 MB needed, 128 MB
           held) stays in video memory for good, which a 1 GB card pays for
           in fence waits (issue 126): after RD_RING_SHRINK_REPLAYS replays
           in a row of this slot needing under a quarter of it, it is
           remade at half (newRing's deferred destroy covers the old one's
           frames in flight) */
        rd_ring_note_use(&s_ringNote[slot], rd__now_ms(), need); /* two stores a replay */
        if (need >= have / 4u) {
            g_rd.ringSmall[slot] = 0;
        } else if (++g_rd.ringSmall[slot] >= RD_RING_SHRINK_REPLAYS) {
            g_rd.ringSmall[slot] = 0;
            if (have / 2u >= RD_RING_SHRINK_FLOOR && newRing(have / 2u)) {
                rd__log("the upload ring of frame slot %d shrinks to %llu MB (needed under %llu "
                        "MB for %u replays)",
                        (int)slot, (unsigned long long)(g_rd.ringCap[slot] >> 20),
                        (unsigned long long)((have / 4u) >> 20), RD_RING_SHRINK_REPLAYS);
            }
        }
        return true;
    }
    g_rd.ringSmall[slot] = 0;
    uint64_t cap = g_rd.ringCap[rd__ring_slot()] ? g_rd.ringCap[rd__ring_slot()] : 4u << 20;
    while (cap < need) {
        cap *= 2;
    }
    /* a frame that uploads many pack replacements at once (a
       stage change) can need a ring of hundreds of MB; the large sizes are
       named in the log, and the ring shrinks again when the need stays low
       (above) */
    const uint64_t exact = (need + (1u << 20) - 1) & ~(uint64_t)((1u << 20) - 1);
    const RdRingNote old = s_ringNote[slot]; /* the ring it replaces (rd_diag_notes.h) */
    if (!newRing(cap) && !(exact < cap && newRing(exact))) {
        rd_ring_note_use(&s_ringNote[slot], rd__now_ms(), need);
        rd__log("the upload ring of frame slot %d could not grow to %llu MB (this frame needs "
                "%llu MB; it keeps %llu MB)",
                (int)rd__ring_slot(), (unsigned long long)(cap >> 20),
                (unsigned long long)(need >> 20),
                (unsigned long long)(g_rd.ringCap[rd__ring_slot()] >> 20));
        return false;
    }
    if (g_rd.ringCap[rd__ring_slot()] >= (64ull << 20)) {
        char was[128];
        (void)rd_ring_note_text(&old, have, rd__now_ms(), was, sizeof was);
        rd__log("the upload ring of frame slot %d grows to %llu MB (this frame needs %llu MB%s)",
                (int)rd__ring_slot(), (unsigned long long)(g_rd.ringCap[rd__ring_slot()] >> 20),
                (unsigned long long)(need >> 20), was);
    }
    rd_ring_note_use(&s_ringNote[slot], rd__now_ms(), need);
    return true;
}

/* The alpha scans of the textures as uploaded (rd_tex.h rdtex_alpha_scan,
 * rd__tex_alpha_scan), one a texture slot: the texture's id and RHI
 * texture when its every level was copied and scanned, else 0.  Written by
 * every upload that clears a texture's dirty flag (the only place that
 * clears it), so a texture that is not dirty holds its last upload's scan. */
typedef struct TexAlpha {
    uint32_t id, rhi;
    RdTexAlphaScan scan;
} TexAlpha;

static TexAlpha s_texAlpha[RD_MAX_TEXTURES];

/* slot i's texture t uploaded: its scan a, NULL when not every level it
 * holds was scanned */
static void texAlphaKeep(uint32_t i, const RdTexRec *t, const RdTexAlphaScan *a)
{
    TexAlpha *e = &s_texAlpha[i];
    e->id = a ? (t->gen << 16) | (i + 1u) : 0u;
    e->rhi = a ? t->rhi.id : 0u;
    if (a) {
        e->scan = *a;
    } else {
        rdtex_alpha_scan_begin(&e->scan);
    }
}

bool rd__tex_alpha_scan(uint32_t id, RdTexAlphaScan *out)
{
    const RdTexRec *t = rd__tex_rec(id);
    if (!t || t->kind != RD_TEXKIND_IMAGE || t->dirty || t->refused || !t->rhi.id ||
        t->state != RHI_STATE_SHADER_READ) {
        return false;
    }
    const TexAlpha *e = &s_texAlpha[(id & 0xFFFFu) - 1u];
    if (e->id != id || e->rhi != t->rhi.id || !e->scan.any) {
        return false;
    }
    *out = e->scan;
    return true;
}

/* slot i's dirty texture t drawn from a content kept, if it is one */
static bool takeKeptOne(uint32_t i, RdTexRec *t, uint8_t levels)
{
    RdTexAlphaScan scan;
    bool scanned = false;
    if (!rd__tex_phases_find(t, levels, &scan, &scanned)) {
        return false;
    }
    texAlphaKeep(i, t, scanned ? &scan : NULL);
    t->dirty = t->left = 0;
    t->dirtyX0 = t->dirtyY0 = t->dirtyX1 = t->dirtyY1 = 0;
    return true;
}

/* Levels 1.. of a game texture: its GS levels when it has them
 * (RdTexRec.gsChain, the TIM2's own pictures), else 2x2 box filtered from
 * the base (rdtex_build_mip_chain; colour weighted by alpha when the alpha
 * byte is the draws' alpha), alpha coverage kept (rdtex_keep_alpha_coverage)
 * for the textures rd__mip_boost names, at their draws' reference, each level
 * copied into the ring and onto its subresource. */
static bool uploadMips(RdTexRec *t, uint8_t levels, RdTexAlphaScan *scan)
{
    const uint32_t pitchA = rhi_limits()->copyRowPitchAlign;
    const uint32_t offA = rhi_limits()->copyOffsetAlign;
    uint8_t *chain = NULL;
    const uint8_t *src;
    uint32_t n;
    t->mipOwn = rd__tex_own_levels(t) ? 1u : 0u;
    if (t->mipOwn) {
        /* the TIM2's own levels (rdtex_store_levels), as the GS has them:
           no box filter, no alpha coverage kept */
        src = t->gsChain;
        n = t->gsLevels - 1u;
        t->mipBuiltBoost = 0;
        t->mipBuiltRef = 0;
    } else {
        chain = malloc(rdtex_mip_chain_bytes(t->w, t->h) + 4);
        if (!chain) {
            return false;
        }
        n = rdtex_build_mip_chain(t->pixels, t->w, t->h, chain, t->src == RD_TEXSRC_RGBA32);
        uint8_t ref;
        t->mipBuiltBoost = (uint8_t)rd__mip_boost(t, &ref);
        t->mipBuiltRef = ref;
        if (t->mipBuiltBoost) {
            rdtex_keep_alpha_coverage(t->pixels, t->w, t->h, chain, n, ref);
        }
        src = chain;
    }
    uint32_t w = t->w, h = t->h;
    uint32_t l = 1;
    for (; l < levels && l <= n; l++) {
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
        const uint32_t pitch = (w * 4 + pitchA - 1) / pitchA * pitchA;
        const uint64_t off = rd__ring_alloc((uint64_t)pitch * h, offA);
        if (off == ~0ull) {
            break;
        }
        rdtex_alpha_scan(scan, src, (size_t)w * h); /* the level as the device gets it */
        for (uint32_t y = 0; y < h; y++) {
            memcpy(g_rd.ringMap[rd__ring_slot()] + off + (uint64_t)y * pitch,
                   src + (size_t)y * w * 4, (size_t)w * 4);
        }
        rhi_cmd_copy_buffer_to_texture(rd__replay_cl(), g_rd.ring[rd__ring_slot()], off, pitch,
                                       t->rhi, l, (RhiRect){0, 0, w, h});
        src += (size_t)w * h * 4;
    }
    free(chain);
    return l == levels; /* every level the texture has holds what was scanned */
}

/* Texture packs: a replacement's RHI texture and every level of its
 * pending image, through the ring when small, else through a buffer of
 * its own (destroyed right after recording: rhi_destroy_buffer waits for
 * the frames in flight).  The pending image is freed once the copies are
 * recorded.  Returns 0 when the upload must wait for the next replay (no
 * room), 1 when the texture is done with (uploaded, or dropped because the
 * device refused it: marked refused, it draws as an untextured placeholder
 * for the rest of this frame, and the next bind's rdtex_find misses and
 * decodes the game's own texture). */
static int uploadReplacement(RdTexRec *t)
{
    const TexpackImage *p = t->pending;
    if (!p || p->levels == 0) {
        return 1;
    }
    if (!t->rhi.id) {
        t->rhi = rhi_create_texture(
            &(RhiTextureDesc){t->w, t->h, p->levels, rd__texel_rhi_format(t->format),
                              RHI_TEX_SAMPLED | RHI_TEX_COPY_DST, t->name, 0});
        t->state = RHI_STATE_UNDEFINED;
        t->mipLevels = (uint8_t)p->levels;
        if (!t->rhi.id) {
            rd__log("textures: the graphics card refused \"%s\" (%ux%u); the game's own "
                    "texture is shown instead",
                    t->name, t->w, t->h);
            t->refused = 1;
            texAlphaKeep((uint32_t)(t - g_rd.textures), t, NULL);
            rd__free_pending(t);
            return 1;
        }
    }
    const uint64_t bytes = replacementBytes(t);
    const uint64_t oa = replacementOffsetAlign(t);
    const uint32_t bw = rd__texel_block_w(t->format);
    RhiBuffer own = {0};
    uint8_t *map = g_rd.ringMap[rd__ring_slot()];
    RhiBuffer src = g_rd.ring[rd__ring_slot()];
    uint64_t next = 0;
    if (bytes > RD_REPLACEMENT_RING_MAX) {
        own = rhi_create_buffer(
            &(RhiBufferDesc){bytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd replacement upload"});
        map = own.id ? rhi_map_buffer(own) : NULL;
        if (!map) {
            if (own.id) {
                rhi_destroy_buffer(own);
            }
            /* the replacement waits for a later replay; named once */
            static int s_ownFailLogged;
            if (!s_ownFailLogged) {
                s_ownFailLogged = 1;
                rd__log("textures: no room for the %llu MB upload of \"%s\" (%ux%u); it waits "
                        "for a later frame (reported once)",
                        (unsigned long long)(bytes >> 20), t->name, t->w, t->h);
            }
            return 0;
        }
        src = own;
    }
    rd__transition(rd__replay_cl(), t->rhi, &t->state, RHI_STATE_COPY_DST);
    /* the levels' alpha (an RGBA8 image; a compressed one is not scanned) */
    RdTexAlphaScan scan;
    rdtex_alpha_scan_begin(&scan);
    bool scanned = t->format == RD_TEXEL_RGBA8;
    uint32_t copied = 0;
    for (uint32_t l = 0; l < p->levels; l++) {
        const TexpackImageLevel *lv = &p->lv[l];
        const uint64_t pitch = replacementLevelPitch(t, lv->w);
        const uint32_t rows = (lv->h + bw - 1) / bw;
        const size_t rowBytes = (size_t)((lv->w + bw - 1) / bw) * rd__texel_block_bytes(t->format);
        uint64_t off;
        if (own.id) {
            off = (next + oa - 1) / oa * oa;
            next = off + pitch * rows;
        } else {
            off = rd__ring_alloc(pitch * rows, oa);
            if (off == ~0ull) {
                /* rd__estimate_ring counted it: only a level the image does not
                   describe can get here; the texture stays as far as it got */
                break;
            }
        }
        for (uint32_t y = 0; y < rows; y++) {
            memcpy(map + off + (uint64_t)y * pitch, lv->data + (size_t)y * lv->pitch, rowBytes);
            if (scanned) {
                rdtex_alpha_scan(&scan, lv->data + (size_t)y * lv->pitch, lv->w);
            }
        }
        rhi_cmd_copy_buffer_to_texture(rd__replay_cl(), src, off, (uint32_t)pitch, t->rhi, l,
                                       (RhiRect){0, 0, lv->w, lv->h});
        copied++;
    }
    texAlphaKeep((uint32_t)(t - g_rd.textures), t,
                 scanned && copied == p->levels && copied == t->mipLevels ? &scan : NULL);
    rd__transition(rd__replay_cl(), t->rhi, &t->state, RHI_STATE_SHADER_READ);
    if (own.id) {
        rhi_destroy_buffer(own);
    }
    rd__free_pending(t);
    return 1;
}

/* The dirty textures whose content the device holds already (rd_tex_phases.h)
 * take it here, before the ring is sized for what is left to upload */
static void takeKept(void)
{
    rd__tex_phases_replay();
    uint32_t left = rd__tex_need_all_wait() ? 0u : g_rd.texDirtyCount;
    s_tableWalks += left != 0u;
    for (uint32_t i = 0; left != 0u && i < RD_MAX_TEXTURES; i++) {
        RdTexRec *t = &g_rd.textures[i];
        if (!t->live || t->kind != RD_TEXKIND_IMAGE || !t->dirty) {
            continue;
        }
        left--;
        if (rd__tex_need_waits(t)) {
            continue; /* no draw samples it: its content is not asked for */
        }
        TexNext x;
        (void)texNext(t, &x);
        if (!x.remake && takeKeptOne(i, t, x.levels)) {
            g_rd.texDirtyCount--;
        }
    }
}

/* the 1x1 white dummy's one upload (once a device: it is never in
 * SHADER_READ before it, so no barrier of it waits for fragment work) */
static void uploadDummy(void)
{
    const uint32_t pitchA = rhi_limits()->copyRowPitchAlign;
    const uint32_t offA = rhi_limits()->copyOffsetAlign;
    /* a full ring gives ~0, whose write would land past the map: the
     * next replay uploads it */
    const uint64_t dummyOff =
        g_rd.dummyState != RHI_STATE_SHADER_READ ? rd__ring_alloc(4, offA) : ~0ull;
    if (dummyOff != ~0ull) {
        static const uint8_t white[4] = {255, 255, 255, 255};
        memcpy(g_rd.ringMap[rd__ring_slot()] + dummyOff, white, 4);
        rd__transition(rd__replay_cl(), g_rd.dummy, &g_rd.dummyState, RHI_STATE_COPY_DST);
        rhi_cmd_copy_buffer_to_texture(rd__replay_cl(), g_rd.ring[rd__ring_slot()], dummyOff,
                                       pitchA > 4 ? pitchA : 4, g_rd.dummy, 0,
                                       (RhiRect){0, 0, 1, 1});
        rd__transition(rd__replay_cl(), g_rd.dummy, &g_rd.dummyState, RHI_STATE_SHADER_READ);
    }
}

void rd__upload_dirty_textures(void)
{
    rdtex__settle_jobs();                /* no texture is uploaded before its decode is in it */
    rd_cpu_mark_begin(RD_CPU_UB_SETTLE); /* inside the begin only (rd_cpu_phase.h) */
    const uint32_t pitchA = rhi_limits()->copyRowPitchAlign;
    const uint32_t offA = rhi_limits()->copyOffsetAlign;
    uploadDummy();
    /* the table is walked only while a texture is dirty or the filter
     * option changed since the last walk */
    if (nothingToUpload()) {
        return;
    }
    s_tableWalks++;
    g_rd.texLevelsFilter = (int)g_rd.filterUpgrade;
    uint32_t stillDirty = 0;
    for (uint32_t i = 0; i < RD_MAX_TEXTURES; i++) {
        RdTexRec *t = &g_rd.textures[i];
        if (!t->live || t->kind != RD_TEXKIND_IMAGE) {
            continue;
        }
        if (rd__tex_need_waits(t)) {
            stillDirty++; /* changed, and no draw of this replay samples it */
            continue;
        }
        if (t->replacement) {
            /* texture packs: uploaded once, from the pending image */
            stillDirty += t->dirty;
            if (t->dirty && uploadReplacement(t)) {
                t->dirty = 0;
                stillDirty--;
                rd__stats_here()->textureUploads++;
                g_rdPerf.textureUploads++;
            }
            continue;
        }
        /* a sheet's texels baked at 1x, and 2x on the tile-based
         * classes (rd__sheet_baked), its coverage above */
        TexNext x;
        (void)texNext(t, &x);
        const uint8_t levels = x.levels, baked = x.baked;
        if (x.remake) {
            /* the filter option changed, or the levels its draws reach, or a
             * sheet's layout (its scale, ICO_RD_SHEET_SHADER): a new texture
             * with the new level count or layout (the old one is destroyed
             * after the frames in flight, rhi_destroy_texture) */
            rd__tex_phases_relayout(t);
            rhi_destroy_texture(t->rhi);
            t->rhi = (RhiTexture){0};
            t->dirty = 1;
        }
        stillDirty += t->dirty; /* less the ones uploaded below */
        if (!t->dirty) {
            continue;
        }
        if (takeKeptOne(i, t, levels)) {
            stillDirty--;
            continue;
        }
        rd__tex_phases_aside(t); /* a content not seen before gets a texture of its own */
        /* the format's bytes per texel; the changed rectangle only, unless
         * the RHI texture is new or has a mip chain to rebuild */
        const uint32_t bpp = rd__tex_device_bytes(t);
        const uint32_t dw = rd__tex_device_w(t), dh = rd__tex_device_h(t);
        int whole = levels > 1;
        /* written in place: an image earlier pictures sample (rd_overlap.h) */
        bool inPlace = t->rhi.id != 0;
        if (!inPlace) {
            const double from = rd__now_ms();
            t->rhi = rhi_create_texture(
                &(RhiTextureDesc){dw, dh, levels, rd__tex_rhi_format(t),
                                  RHI_TEX_SAMPLED | RHI_TEX_COPY_DST | rd__tex_phases_usage(t),
                                  t->name[0] ? t->name : "rd texture", 0});
            rd__tex_phases_created(t, rd__now_ms() - from);
            t->state = RHI_STATE_UNDEFINED;
            t->mipLevels = levels;
            t->sheetBaked = baked;
            inPlace = !t->rhi.id && rd__tex_phases_refused(t);
            if (!t->rhi.id) {
                rdtex_text_upload_failed(t->name, t->w, t->h, t->format,
                                         "the graphics card refused the texture");
                continue;
            }
            whole = 1;
        }
        /* the rectangle in the device texture's texels */
        uint32_t rx = 0, ry = 0, rw = dw, rh = dh;
        if (!whole && t->dirtyX1 > t->dirtyX0 && t->dirtyY1 > t->dirtyY0 && t->dirtyX1 <= t->w &&
            t->dirtyY1 <= t->h) {
            rx = t->dirtyX0;
            ry = t->dirtyY0;
            rw = t->dirtyX1 - t->dirtyX0;
            rh = t->dirtyY1 - t->dirtyY0;
            if (baked) {
                /* every texel that reads a changed one (rd_tex.c
                 * rd__sheet_bake_grow: at 1x the rim's reach and one, above
                 * it the rims' sheet texels), in the page and its apron;
                 * the page's (x, y) is the device's (x + AX, y + AY) */
                rd__sheet_bake_grow(t, dw, dh, &rx, &ry, &rw, &rh);
            }
        }
        const uint32_t pitch = (rw * bpp + pitchA - 1) / pitchA * pitchA;
        uint64_t off = rd__ring_alloc((uint64_t)pitch * rh, offA);
        if (off == ~0ull) {
            rdtex_text_upload_failed(t->name, t->w, t->h, t->format, "no room in the upload ring");
            rd__tex_phases_undo(t);
            continue;
        }
        if (baked) {
            /* the finished texels (rd_tex.c rd__sheet_bake_rect at 1x,
             * rd__sheet_bake_scaled_rect above), in the page's
             * coordinates */
            if (!rd__sheet_bake_texels(t, (int32_t)rx - ICO_SHEET_BAKE_AX,
                                       (int32_t)ry - ICO_SHEET_BAKE_AY, (int32_t)rw, (int32_t)rh,
                                       g_rd.ringMap[rd__ring_slot()] + off, pitch)) {
                rdtex_text_upload_failed(t->name, t->w, t->h, t->format,
                                         "no memory to bake the menu text");
                continue;
            }
        } else {
            for (uint32_t y = 0; y < rh; y++) {
                memcpy(g_rd.ringMap[rd__ring_slot()] + off + (uint64_t)y * pitch,
                       t->pixels + ((size_t)(ry + y) * t->w + rx) * bpp, (size_t)rw * bpp);
            }
        }
        rd__transition(rd__replay_cl(), t->rhi, &t->state, RHI_STATE_COPY_DST);
        rhi_cmd_copy_buffer_to_texture(rd__replay_cl(), g_rd.ring[rd__ring_slot()], off, pitch,
                                       t->rhi, 0, (RhiRect){(int32_t)rx, (int32_t)ry, rw, rh});
        if (inPlace) {
            rd__overlap_write(RD_OV_TEX, (uint64_t)pitch * rh);
        }
        /* the alpha of every texel the device now holds: level 0 whole (the
         * texels outside the rectangle are the earlier uploads'), padding
         * included, and every further level as uploadMips copies it */
        RdTexAlphaScan scan;
        rdtex_alpha_scan_begin(&scan);
        const bool rgba8 = t->format == RD_TEXEL_RGBA8;
        if (rgba8) {
            rdtex_alpha_scan(&scan, t->pixels, (size_t)t->w * t->h);
        }
        bool allLevels = true;
        if (levels > 1) {
            allLevels = uploadMips(t, levels, &scan);
        }
        texAlphaKeep(i, t, rgba8 && allLevels ? &scan : NULL);
        rd__transition(rd__replay_cl(), t->rhi, &t->state, RHI_STATE_SHADER_READ);
        rd__tex_phases_made(t, allLevels, rgba8 && allLevels ? &scan : NULL);
        t->dirty = t->left = 0;
        t->dirtyX0 = t->dirtyY0 = t->dirtyX1 = t->dirtyY1 = 0;
        stillDirty--;
        rd__stats_here()->textureUploads++;
        g_rdPerf.textureUploads++;
        /* a texture uploaded on 60 replays in a row is named once */
        t->uploadStreak = t->lastUpload + 2 >= g_rd.replayCounter ? t->uploadStreak + 1 : 0;
        t->lastUpload = g_rd.replayCounter;
        if (t->uploadStreak == 60 && !t->streakLogged) {
            t->streakLogged = 1;
            rd__log("texture \"%s\" (%ux%u) uploaded on 60 replays in a row: its content "
                    "changes every frame%s",
                    t->name, t->w, t->h,
                    rd__tex_phases_keeps(t) ? " and is kept: no upload when it comes back" : "");
        }
    }
    g_rd.texDirtyCount = stillDirty;
}

static uint64_t s_lateBytes; /* the window's size (rd__upload_late_reserve) */
/* the wide scopes' replay: the late uploads were recorded at the reserve,
 * in v0.11.2's place (rd__upload_late then records nothing) */
static bool s_lateDone;

static bool texFirstGl(void); /* at the file's end */

uint64_t rd__upload_late_reserve(const RdFrame *f, int keep)
{
    const RhiLimits *lim = rhi_limits();
    s_lateDone = false;
    rd_cpu_mark_begin(RD_CPU_UB_PASSRING); /* the pass ring's push, before (rd_cpu_phase.h) */
    /* OpenGL under a release candidate's ICO_RHI_GL_TEXTURES_FIRST=1 too */
    if (lim->wideBarriers || texFirstGl()) {
        /* v0.11.2's order (rhi.h RhiLimits.wideBarriers, rhi_tile_rule.h: a
           tile-based phone GPU by default but where the device table's
           NARROW_SCOPES holds, or a start after a lost one): the
           texture uploads and the fog's table here, first, before the
           meshes; the same bytes at the same ring offsets as v0.11.2 */
        const uint64_t texOff = rd__ring_alloc(0, 1);
        rd__upload_dirty_textures();
        g_rdPerf.uploadTextureBytes = rd__ring_alloc(0, 1) - texOff;
        rd__fog_lut_upload(f, keep); /* the fog's table, outside any pass (doFog) */
        rd__mblur_axis_upload();     /* the motion blur's table (rd_mblur_axis.c) */
        rd_cpu_mark_begin(RD_CPU_UB_TEXTURES);
        s_lateDone = true;
        return ~0ull;
    }
    const uint64_t pitchA = lim->copyRowPitchAlign ? lim->copyRowPitchAlign : 1u;
    const uint64_t offA = lim->copyOffsetAlign ? lim->copyOffsetAlign : 1u;
    /* the dummy's 4 bytes and the fog's 256 texels, each at its alignment */
    const uint64_t lut = (256u * 4u + pitchA - 1u) / pitchA * pitchA;
    rdtex__settle_jobs(); /* the decodes in flight into their textures first, as the uploads do */
    rd_cpu_mark_begin(RD_CPU_UB_SETTLE);
    s_lateBytes = textureBytes(false) + (4u + offA) + (lut + offA);
    const uint64_t win = rd__ring_alloc(s_lateBytes, 256);
    uploadDummy(); /* the dummy's first upload stays first in the list */
    rd_cpu_mark_begin(RD_CPU_UB_RING);
    return win;
}

void rd__upload_late(const RdFrame *f, int keep, uint64_t win)
{
    if (s_lateDone) {
        s_lateDone = false; /* recorded before the meshes (the wide scopes) */
        return;
    }
    /* their GPU time in the uploads' (rd_perf.c), the record's held-back
       end sent before their barriers */
    rd__perf_stamp(rd__replay_cl(), RD_PERF_TS_LATE);
    const uint64_t end0 = rd__ring_alloc(0, 1); /* the ring's end (no window yet) */
    const bool haveWin = win != ~0ull;
    const uint64_t winEnd = haveWin ? win + s_lateBytes : 0u;
    if (haveWin) {
        (void)rd__ring_window(win, winEnd);
    }
    rd__upload_dirty_textures();
    const uint64_t winNext = rd__ring_window(0, 0); /* off: the end below is the ring's */
    /* the window's bytes taken and any it could not hold (the ring's end) */
    g_rdPerf.uploadTextureBytes = (haveWin ? winNext - win : 0u) + (rd__ring_alloc(0, 1) - end0);
    if (haveWin) {
        (void)rd__ring_window(winNext, winEnd);
    }
    rd__fog_lut_upload(f, keep); /* the fog's table, outside any pass (doFog) */
    (void)rd__ring_window(0, 0);
    rd__mblur_axis_upload(); /* the motion blur's table, outside any pass (rd_mblur_axis.c) */
}

/* m's bytes laid in the ring as they lie in the arena and copied there:
 * the stream and its marks from gpuOff (stream), the lists at gpuIndexOff
 * (lists), or both in one copy where they lie as made (the lists right
 * after the stream's span); vb the stream's bytes, ib the lists'.  False:
 * the ring is full (nothing copied of that part) */
static bool meshCopy(RdMeshRec *m, uint32_t id, bool stream, bool lists, uint64_t vb, uint64_t ib)
{
    const uint64_t sb = vb + (uint64_t)rd__mesh_mark_qw(m) * 16;
    const bool one = stream && lists && m->gpuIndexOff == m->gpuOff + m->gpuStreamSpan;
    if (stream && lists && !one) {
        return meshCopy(m, id, true, false, vb, ib) && meshCopy(m, id, false, true, vb, ib);
    }
    const uint64_t from = stream ? m->gpuOff : m->gpuIndexOff;
    const uint64_t span = one      ? m->gpuIndexOff - m->gpuOff + (ib ? ib : 4)
                          : stream ? (sb ? sb : 16)
                                   : (ib ? ib : 4);
    const uint64_t off = rd__ring_alloc(span, 16);
    if (off == ~0ull) {
        return false;
    }
    uint8_t *at = g_rd.ringMap[rd__ring_slot()] + off;
    if (stream) {
        if (vb) {
            memcpy(at, m->stream, vb);
            rd__why_fake_corrupt(m, at, vb);
        }
        rd__mesh_write_marks(m, at + vb);
    }
    if (lists && ib) {
        rd__mesh_write_indices(m, at + (m->gpuIndexOff - from));
    }
    rhi_cmd_copy_buffer(rd__replay_cl(), g_rd.ring[rd__ring_slot()], off,
                        rd__mesh_gpu_buffer(m->gpuChunk), from, span);
    rd__arena_write(m->gpuChunk, from, span);
    if (stream && g_rdWin.first) {
        /* the why steps' replays: the range's bytes in the ring (rd_why_fake.h) */
        rd__why_note_upload(id, rd__ring_slot(), off, span);
    }
    return true;
}

/* The static meshes a frame draws live in the device arena
 * (rd_mesh.c): uploaded the first time a replay draws them and again only
 * after rd_update_vu_mesh rewrote them (gpuDirty, the morphs), through the
 * ring and one buffer copy each, all before the first pass.  A mesh written
 * again goes to a fresh range, the old one retired until every picture
 * that could draw from it is finished (rd_arena_guard.h); its lists stay
 * unless they changed.  The interpolation's scratch meshes (transient) and
 * a mesh the arena has no room for stay on the ring path in rd_replay_vu.c
 * doVuDraw. */
void rd__upload_meshes(const RdFrame *f, int keep)
{
    const uint64_t ua = rhi_limits()->uniformAlign;
    /* the spans retired RHI_FRAMES_IN_FLIGHT replays ago free again: this
       replay's rd__wait_frame waited for their readers' frame slots */
    rd__mesh_gpu_reclaim();
    rd__arena_replay();
    const bool inPlace = rd__arena_in_place();
    /* the shared vertices' lists first, every command before any upload
       (rd_vu_share.h: a list made marks its device copy for the upload
       below; rd__estimate_ring counted it) */
    for (int l = rd__first_list(keep); l < RD_LIST_COUNT; l++) {
        const RdCmdList *cl = &f->lists[l];
        for (uint32_t i = 0; i < cl->count; i++) {
            const RdCmd *c = &cl->cmds[i];
            /* (a skinned command's mesh too: the native draw's skinned form) */
            RdMeshRec *m =
                c->type == RDC_MESH || c->type == RDC_SKINNED ? rd__mesh_rec(c->u[0]) : NULL;
            if (m && m->vu && !m->shareTried &&
                (uint64_t)c->u[1] + sizeof(RdVuPayload) <= f->payloadSize) {
                RdVuPayload p;
                memcpy(&p, f->payload + c->u[1], sizeof(p));
                rd__vu_share_consider(m, c, &p);
            }
            /* the native draw's position-only stream (rd_vtx_pos.h), after
               the lists it follows */
            rd__vtx_pos_consider(m);
        }
    }
    for (int l = rd__first_list(keep); l < RD_LIST_COUNT; l++) {
        const RdCmdList *cl = &f->lists[l];
        for (uint32_t i = 0; i < cl->count; i++) {
            const RdCmd *c = &cl->cmds[i];
            if (c->type != RDC_MESH && c->type != RDC_SKINNED) {
                continue;
            }
            RdMeshRec *m = rd__mesh_rec(c->u[0]);
            if (m && rd__why_fake_reupload(m) && m->replaySeen != g_rd.replayCounter) {
                m->gpuDirty = 1; /* the why's planted fault: uploaded at every replay */
            }
            if (!m || !m->vu || m->transient || (m->gpuChunk && !m->gpuDirty) ||
                m->replaySeen == g_rd.replayCounter) {
                continue;
            }
            m->replaySeen = g_rd.replayCounter;
            /* a mesh the arena held before (the gap in numbers, rd_overlap.h) */
            const bool again = m->gpuChunk != 0;
            /* the stream, then its mark bytes (vu_common.hlsli
             * vu_kick_marks), then the indices */
            const uint64_t vb = (uint64_t)m->vertexCount * m->qwPerVertex * 16;
            const uint64_t sb = vb + (uint64_t)rd__mesh_mark_qw(m) * 16;
            /* the list, and its shared vertices' list after it (rd_vu_share.h) */
            const uint64_t ib = rd__mesh_index_bytes(m);
            const bool stream = true;
            bool lists = true;
            if (again) {
                /* the spans the pictures before drew from (the tests' late read) */
                m->gpuPrevChunk = m->gpuChunk;
                m->gpuPrevOff = m->gpuOff;
                m->gpuPrevIndexOff = m->gpuIndexOff;
                m->gpuPrevStreamBytes = sb;
                m->gpuRewriteReplay = g_rd.replayCounter;
            }
            if (again && !inPlace) {
                /* (a position-only stream is the stream's copy: rewritten
                   with it, rd_vtx_pos.h) */
                const bool changed = m->gpuIndexDirty || ib != m->gpuIndexBytes || m->posQw != 0u;
                if (!rd__mesh_gpu_restream(m, sb, ib, ua, changed, &lists)) {
                    /* no room for a fresh range: drawn from this replay's
                     * ring (doVuDraw: gpuDirty), never from a range being
                     * written; the next replay tries again */
                    m->replaySeen = 0;
                    rd__arena_ring();
                    continue;
                }
            } else if (!rd__mesh_gpu_reserve(m, sb, ib, ua)) {
                m->replaySeen = 0; /* doVuDraw's ring path */
                continue;
            }
            if (!meshCopy(m, c->u[0], stream, lists, vb, ib)) {
                /* the range is reserved but not written: doVuDraw must not draw
                 * from it, and the next replay uploads it */
                m->replaySeen = 0;
                m->gpuDirty = 1;
                m->gpuIndexDirty = lists ? 1 : m->gpuIndexDirty;
                continue;
            }
            m->gpuDirty = 0;
            if (lists) {
                m->gpuIndexBytes = ib;
                m->gpuIndexDirty = 0;
            }
            const uint64_t bytes = sb + (lists ? ib : 0u);
            g_rdPerf.meshUploads++;
            g_rdPerf.meshUploadBytes += bytes;
            if (again) {
                rd__overlap_write(RD_OV_MESH, bytes);
                /* in place: the spans it had (the tests' word; a block that
                   grew went to a fresh one either way) */
                const bool same = m->gpuChunk == m->gpuPrevChunk && m->gpuOff == m->gpuPrevOff;
                rd__arena_rewrite(m, inPlace && same, lists, bytes);
            }
        }
    }
}

/* A target with a new texture starts cleared: zero colour and stencil, and
 * depth 1.0, above every GS Z (gs_z_to_depth: the depth grows with Z).  That
 * is every named target after rd_core.c createNamedTargets (a start, or a
 * display change), and a temporary target that took a pooled texture
 * (rd__temp_target_alloc) or a new one.  Every pending target is cleared,
 * whichever frame it belongs to: none of them was drawn since it was taken.
 * Without the named ones a start's first frames, which only keep and fade
 * the frame buffer, show what the driver's memory held before (the last
 * run's picture). */
static void workClear(void);

void rd__clear_new_targets(void)
{
    rd__clear_skip_begin(); /* a clear an earlier replay left undrawn (rd_pass_cut.c) */
    int named = 0;
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        RdTargetRec *t = &g_rd.targets[i];
        if (!t->live || !t->clearPending || !t->color.id || t->ahead) {
            continue;
        }
        t->clearPending = 0;
        /* a shadow count target nothing reads before its resolve: left
         * undrawn (rd_shadow_merge.c; the tests' poison clears it to 0x5A) */
        const int cnt = i >= RD_TARGET_COUNT ? rd__shadow_count_clear(t) : 0;
        if (cnt == 1) {
            continue;
        }
        /* in the state the target's passes take (rd_replay.c beginPass): no transition
         * back and forth between this pass and the next */
        const bool readable = rd__pass_wants_readable(t);
        rd__transition(rd__replay_cl(), t->color, &t->colorState,
                       readable ? RHI_STATE_RENDER_TARGET_READ : RHI_STATE_RENDER_TARGET);
        RhiRenderPassDesc p;
        memset(&p, 0, sizeof(p));
        p.color[0].texture = t->color;
        p.color[0].load = RHI_LOAD_CLEAR;
        p.color[0].readable = readable;
        if (cnt == 2) {
            p.color[0].clear[0] = p.color[0].clear[1] = p.color[0].clear[2] = p.color[0].clear[3] =
                90.0f / 255.0f; /* 0x5A */
        }
        p.colorCount = 1;
        if (t->withDepth && t->depth.id) {
            rd__transition(rd__replay_cl(), t->depth, &t->depthState, RHI_STATE_DEPTH_WRITE);
            p.depth.texture = t->depth;
            p.depth.depthLoad = RHI_LOAD_CLEAR;
            p.depth.clearDepth = 1.0f; /* above every GS Z (gs_z_to_depth) */
            /* the stencil cleared, and stored only inside a shadow window
             * (none is open before the walk) */
            rd__stencil_ops_packed(rd__replay_stencil(), t->depth.id, true, RHI_LOAD_CLEAR,
                                   &p.depth.stencilLoad, &p.depth.stencilStore);
        }
        p.width = t->tw;
        p.height = t->th;
        rd__stencil_cut_pass(&p, false); /* the stencil's store counted (rd_stencil_selftest.c) */
        rhi_cmd_begin_render_pass(rd__replay_cl(), &p);
        rhi_cmd_end_render_pass(rd__replay_cl());
        if (i >= RD_TARGET_COUNT) {
            g_rdPerf.tempClears++;
        } else {
            named++;
        }
    }
    /* the named targets made again (a start, a new scale or frame width):
     * the work buffers hold nothing of an earlier frame from here */
    static int s_madeLogged;
    if (named > 0 && s_madeLogged < 8) {
        s_madeLogged++;
        rd__log("work targets: %d named targets made and cleared (the frame %u GS pixels wide): "
                "what the work buffers held from earlier frames is gone (reported for the first "
                "8)",
                named, (unsigned)g_rd.gsW);
    }
    workClear();
    /* the live check's quiet redraws: the held targets' bytes its picture
       read, while the bench has them on (rd_live_held.h) */
    rd__live_held_restore_head();
}

/* ------------------------------------------------------- the work clear */

static struct {
    int state;    /* -1 the environment not read yet, 0 off, 1 on */
    uint32_t rgb; /* 0xRRGGBB */
    uint64_t count;
} s_wc = {-1, 0, 0};

void rd__set_work_clear(bool on, uint32_t rgb)
{
    s_wc.state = on ? 1 : 0;
    s_wc.rgb = rgb & 0xFFFFFFu;
}

uint64_t rd__work_clear_count(void)
{
    return s_wc.count;
}

/* ICO_RD_WORK_CLEAR=RRGGBB (six hex digits; anything else leaves it off) */
static void workClearEnv(void)
{
    s_wc.state = 0;
    const char *e = getenv("ICO_RD_WORK_CLEAR");
    if (!e || !e[0]) {
        return;
    }
    char *end = NULL;
    const unsigned long v = strtoul(e, &end, 16);
    if (!end || *end != '\0' || end - e != 6) {
        rd__log("work clear: ICO_RD_WORK_CLEAR=%s is not six hex digits (RRGGBB): off", e);
        return;
    }
    s_wc.state = 1;
    s_wc.rgb = (uint32_t)v;
}

/* the targets read across frames by design, or the frame's own picture;
 * the display layer's slots (COMPOSITE, COMPOSITE_HELD, PRE_DISPLAY,
 * PRE_HELD: rd_layer.h) are read across replays (a keep frame's hold, the
 * motion blur's PRE_DISPLAY) */
static bool workClearKeeps(int i)
{
    return i == RD_TARGET_SCENE || i == RD_TARGET_DISPLAY || i == RD_TARGET_DISPLAY_HELD ||
           i == RD_TARGET_FEED128 || i == RD_TARGET_FEED_HELD || i == RD_TARGET_WORK3_HELD ||
           i >= RD_LAYER_SLOT_FIRST;
}

/* rd_internal.h rd__set_work_clear: every other live target's colour
 * cleared to the colour, outside any pass, in the state its passes take */
static void workClear(void)
{
    if (s_wc.state < 0) {
        workClearEnv();
    }
    if (s_wc.state != 1) {
        return;
    }
    const float k[3] = {(float)((s_wc.rgb >> 16) & 0xFF), (float)((s_wc.rgb >> 8) & 0xFF),
                        (float)(s_wc.rgb & 0xFF)};
    int named = 0, temps = 0;
    char names[256];
    size_t at = 0;
    names[0] = '\0';
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        RdTargetRec *t = &g_rd.targets[i];
        if (!t->live || !t->color.id || (i < RD_TARGET_COUNT && workClearKeeps(i))) {
            continue;
        }
        const bool readable = rd__pass_wants_readable(t);
        rd__transition(rd__replay_cl(), t->color, &t->colorState,
                       readable ? RHI_STATE_RENDER_TARGET_READ : RHI_STATE_RENDER_TARGET);
        RhiRenderPassDesc p;
        memset(&p, 0, sizeof(p));
        p.color[0].texture = t->color;
        p.color[0].load = RHI_LOAD_CLEAR;
        p.color[0].readable = readable;
        const bool uint = t->format == RHI_FMT_RGBA8_UINT || t->format == RHI_FMT_R8_UINT;
        for (int c = 0; c < 3; c++) {
            p.color[0].clear[c] = uint ? k[c] : k[c] / 255.0f;
        }
        p.color[0].clear[3] = uint ? 128.0f : 128.0f / 255.0f;
        p.colorCount = 1;
        p.width = t->tw;
        p.height = t->th;
        rhi_cmd_begin_render_pass(rd__replay_cl(), &p);
        rhi_cmd_end_render_pass(rd__replay_cl());
        if (i < RD_TARGET_COUNT) {
            named++;
            const char *nm = rd__target_name((uint32_t)i + 1u);
            const int w = snprintf(names + at, sizeof(names) - at, "%s%s", at ? " " : "", nm);
            if (w > 0 && (size_t)w < sizeof(names) - at) {
                at += (size_t)w;
            }
        } else {
            temps++;
        }
    }
    if (s_wc.count++ == 0) {
        rd__log("work clear: every target but SCENE, DISPLAY and the feedback kept across frames "
                "(DISPLAY_HELD, FEED128, FEED_HELD, WORK3_HELD, the display layer's COMPOSITE, "
                "COMPOSITE_HELD, PRE_DISPLAY, PRE_HELD) cleared to %06X before every frame "
                "(ICO_RD_WORK_CLEAR, a diagnostic): %d named (%s) and %d temporaries; a texel a "
                "frame reads before drawing it shows that colour",
                (unsigned)s_wc.rgb, named, names, temps);
    }
}

/* ICO_RHI_GL_TEXTURES_FIRST=1 (rd_price_env.h): OpenGL and OpenGL ES take
 * the wide scopes' order, the texture uploads and the fog's table before the
 * meshes and the VU pre-pass.  The late order exists for Vulkan's barriers,
 * which OpenGL has none of; nothing the pre-pass draws reads a texture or
 * the table (rd_upload_late.h), so either order draws the same bytes.  The
 * replay tool sets it in any build (rd__upload_tex_first_set), the OpenGL
 * ES A/B's twin; checked at every replay (the graphics API can change while
 * the game runs) */
static int s_texFirstSet = -1; /* -1 the environment's word */

void rd__upload_tex_first_set(bool on)
{
    s_texFirstSet = on ? 1 : 0;
}

static bool texFirstGl(void)
{
    static bool s_said;
    if (!rhi_backend_is_gl(rhi_backend()) ||
        !(s_texFirstSet < 0 ? rd__price_tex_first() : s_texFirstSet == 1)) {
        return false;
    }
    if (!s_said) {
        s_said = true;
        rd__log("ICO_RHI_GL_TEXTURES_FIRST=1: the texture uploads and the fog's table recorded "
                "before the meshes and the VU pre-pass on OpenGL, the wide scopes' order (the "
                "same bytes drawn; reported once)");
    }
    return true;
}
