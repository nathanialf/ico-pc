/* rd_dump.c: an RdFrame to a file and back.
 *
 * Dumps hold game assets (texture pixels) and are local only: never commit
 * one.  The format is the in-memory frame, little-endian, versioned by
 * RD_DUMP_VERSION; RdCmd, RdStateBlock and RdScreenVtx have fixed-width
 * fields and no implicit padding (static asserts in rd_internal.h), so the
 * 32-bit and 64-bit builds read each other's dumps.
 *
 *   char[8]  "ICORDMP\0"
 *   u32      version, sizeof(RdCmd), sizeof(RdStateBlock), sizeof(RdScreenVtx)
 *   u32      gsW, gsH
 *   (version 10: f32 aspect, f32 wExact, u32 cullW: the native frame the
 *            game built the tick for.  aspect is the display aspect
 *            (gsFrame.aspect), wExact the visible width in GS pixels
 *            (512 k; the presenter crops (cullW - wExact) / 2 a side), cullW
 *            the width the cull and the draws used (the head's gsW; the
 *            frame's own gsW is the renderer context's).  A version 3 to
 *            9 dump has none and loads as aspect 4/3, wExact 512, cullW 512)
 *   (version 12: char[8] region, the slug of the disc the frame was drawn
 *            on, NUL-padded (ico_region_cur()->slug, config/regions.txt):
 *            the reduction's crop and the border mask are the region's
 *            (rd_post.c rd__reduction_crop), so rd_replay_tool selects it
 *            before replaying.  A version 3 to 11 dump has none and is the
 *            European disc's, "pal")
 *   u32      number, keep, hasCamera
 *   RdCamera camera (raw)
 *   RdStateBlock startState, endState (version 3: without the trailing aa1,
 *            80 bytes; rd__load_frame reads it with AA1 off)
 *   13 x     u32 count, RdCmd[count]
 *   u32      payload size, payload bytes
 *   u32      texture count; per texture: u32 id, kind, src, bakedTexa, w, h,
 *            target, view; then the texels for images (version 9: then u32
 *            levels, 1 or the GS levels' count, and with more than 1 the
 *            levels after the base, RGBA8, each half the one before:
 *            RdTexRec.gsChain; version 18: an image's target word is 1 where
 *            they are reductions of its base, RdTexRec.gsReduced).  An image has no
 *            view: its view word holds the texel format (RD_TEXEL_*;
 *            0 RGBA8 in the dumps from before R8 images), and its texels
 *            are w*h*4 RGBA8 bytes or w*h R8 bytes.  Version 7: a sheet
 *            image (RD_TEXEL_SHEET, w*h coverage bytes) has its style
 *            above the format byte: bit 8 rimOn, bit 9 dither, bits
 *            10..15 the rim's weight in 64ths (0 full: the first version 7
 *            dumps have none), bits 16..23 rimLevel, 24..31 fillLevel
 *            (sheetView); a sheet's bakedTexa word holds its scale less
 *            one in bits 8..15 (0, a 1x sheet, in older dumps: sheetTexa).
 *            Version 11: a sheet's bakedTexa bits 16..23 are 0 and its
 *            image is as above.  Those bits set mark a dump whose sheet
 *            image is w x h at every scale, its coverage in the top half
 *            over a halo made on the CPU, bits 16..23 that halo's gain;
 *            such a sheet loads as its coverage, made into the image this
 *            renderer draws (sheetFromHalo), the halo and the gain dropped
 *   u32      temp target count; per target: u32 id, w, h, withDepth, keep
 *            (keep's bit 1: a render-to-texture block, RdTargetRec.block,
 *            which the loading context draws at the scene's scale, as the
 *            game does since v0.11.7 (v0.11.6's Water reflections: Sharp;
 *            the replay tool's --water-ps2, ICO_RD_WATER_SCALE=0, draws it
 *            at its GS size, as v0.11.6's Original did); 0 in the dumps
 *            from before the mark, whose blocks replay at their GS size as
 *            they were drawn; the version is unchanged.  No dump records
 *            which of the two the game used: one made under Original
 *            replays as made with --water-ps2)
 *   (version 5: RDC_OVERLAY_TEXT commands, their RdTextItem and
 *   RdTextOp payloads, and RDC_SCREEN's b[3]; no new section.  A version 4
 *   dump has none, so it replays unchanged in every preset)
 *   (version 6: RD_TARGET_FEED_HELD appended, so the temporary targets'
 *   slots start one later; an older dump's temps start at low half 17)
 *   (version 8: RD_TARGET_DISPLAY_HELD appended, the same again; a
 *   version 6 or 7 dump's temps start at low half 18)
 *   (version 13: RD_TARGET_WORK3_HELD appended, the same again; a version
 *   8 to 12 dump's temps start at low half 19)
 *   (RDC_MESH's b[4], RD_VU_VIEW_*, rd_mesh.h: 0 in the dumps from before
 *   it, which the interpolation takes for a part placed through the view,
 *   as it always did; the version is unchanged)
 *   (RDC_SCREEN's b[4] RD_SCREEN_FRAME_CAMERA and RDC_SHADOW_STRIP's b[1]
 *   RD_SHADOW_FRAME_CAMERA, rd_internal.h: 0 in the dumps from before them,
 *   whose CPU-projected draws the interpolation blends in screen space as
 *   it did; the version is unchanged)
 *   (RDC_SCREEN's b[5] RD_SCREEN_ST_SHIFT with f[0] and f[1], rd.h
 *   rd_frame_projected_st, the ripples' texture shift: 0 in the dumps from
 *   before it, whose re-projected vertices keep their tick's STs as they
 *   did; the version is unchanged)
 *   (RdCamera.freeCamera, photo mode's free camera: the byte was padding,
 *   0 in the dumps from before it; the version is unchanged)
 *   (RdCamera.cut RD_CAMERA_CUT_WALL, a frame not blended because the eye's
 *   path crossed the stage, rd_camera_cut_wall: the dumps from before it
 *   hold 0 or 1, and a reader that takes the byte as a flag still snaps;
 *   the version is unchanged)
 *   (RDC_GRID's b[5], f[0] and f[1], rd.h rd_grid_screen_st: 0 in the dumps
 *   from before them, whose pool grids blend their STs as they always did;
 *   the version is unchanged)
 *   (RDC_MESH's b[5] and f[0], a clip plane in the model's space (rd_chain.h,
 *   Natural chains): 0 in the dumps from before them, drawn whole as they
 *   were; the version is unchanged)
 *   (the VU draws' b[3] and b[6], RdCamera.pictureW/H of a reflection
 *   camera, rd_mesh.c pushVu: 0 in the dumps from before them, which
 *   replay with the full screen's picture as they did; the version is
 *   unchanged)
 *   (the VU draws' card verdicts, rd_mesh.h RdVuCards, after the
 *   materials in the payload of RDC_MESH, RDC_SKINNED and RDC_GRID: a draw
 *   recorded out of the box and every draw of the dumps from before them
 *   has none and gets them at load from its own payload and mesh
 *   (rd__vu_cards_fill_frame), so the frame replays alike at every
 *   setting; the version is unchanged)
 *   u32      VU mesh count (from version 3); per mesh: u32 id, vertexCount,
 *            qwPerVertex, indexCount, batchCount, char[24] name, then the
 *            stream (vertexCount * qwPerVertex * 16 bytes), the index list
 *            (u32 each) and the batch records (RdVuBatchRec, raw)
 *   (version 14: u32 hasTickCams, f32[2][16] tickCams: the ticks' cameras
 *            of a blended present's frame (rd_interp.c, the draws marked
 *            RD_VU_TICK_CAMERAS; rd.h rd_dump_blended_arm), 0 and zeros
 *            for a tick's frame.  A version 3 to 13 dump has none)
 *   (version 16: no new section: a VU draw's u[3] may carry RD_VU_PREV and
 *            the payload offset of its VuPrevCB, the fixed part of the
 *            draw's payload as the picture before drew it (rd_velocity.h),
 *            appended to the payload; a version 3 to 15 dump has none and
 *            replays with velocity 0.  A VuPrevCB whose bytes do not hold
 *            the draw's own header shape is dropped at load)
 *   (version 17: no new section: list 12 carries RDC_UPSCALE_POINT (u[0]
 *            the target the reduction reads, u[1] the one it writes, u[2]
 *            RD_UPSCALE_NO_HISTORY when the frame begins a new history,
 *            rd_velocity.h; 0 in a dump made before that was set) before
 *            the reduction binds DISPLAY, a state command with no state
 *            (rd_upscale.h); a version 3 to 16 dump has none, and replays
 *            with no upscale point: nothing is upscaled, as before)
 *   (version 15: u32 facing table count; per table: u32 mesh id (one of
 *            the meshes above), u32 vertexCount, then (vertexCount + 7) / 8
 *            bytes, bit v (LSB first) set when the triangle kicked at
 *            vertex v winds against its normals: the EE's facing table
 *            the mesh was made with (rd_mesh.h RdVuMeshDesc.facing,
 *            RdMeshRec.facingFrom RD_MESH_FACING_TABLE), which a prelit
 *            stream cannot rebuild (no normals in it).  A mesh without
 *            one loads as the stream says (lit and skinned: their normals;
 *            prelit: no facing, no side bands: the region rule's
 *            VU_RULE_CLIP_BESIDE).  A version 3 to 14 dump has none)
 *
 * Only the textures and temporary targets the frame references are written.
 * Target contents are not: a frame that reads a retained target (keep,
 * motion blur, FEED128) replays from whatever the loading context holds
 * (zero in a fresh rd_replay_tool).
 *
 * Loading creates the textures and temporary targets in the current context
 * and rewrites every id in the commands and state blocks to the new ones.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h> /* nanosleep: the loss dump waits for a copy in progress */
#include "host_fs.h"
#include "rd_internal.h"
#include "../core/region.h" /* the disc a dump was drawn on (version 12) */
#include "rd_ledger_live.h" /* the stage in play's ledger before a capture's zip */
#include "rd_mesh.h"
#include "rd_loss_keep.h"
#include "rd_loss_keep_block.h"
#include "rd_loss_pick.h"
#include "rd_loss_test.h" /* rd__dump_frame_copy */
#include "rd_passring.h"
#include "rd_dump_mem.h"
#include "rd_tex.h"
#include "rd_velocity.h"
#include "rd_vu_rec_early.h" /* rd_loss_keep_held_bytes */
#include "shader_consts.h"

#define MAX_REFS 4096

typedef struct IdSet {
    uint32_t ids[MAX_REFS];
    uint32_t n;
} IdSet;

static void idAdd(IdSet *s, uint32_t id)
{
    if (!id) {
        return;
    }
    for (uint32_t i = 0; i < s->n; i++) {
        if (s->ids[i] == id) {
            return;
        }
    }
    if (s->n < MAX_REFS) {
        s->ids[s->n++] = id;
    }
}

/* a temporary target's handle has a slot past the fixed targets in its low
   half; count is the fixed targets' count the dump was written with */
static int isTempOf(uint32_t targetId, uint32_t count)
{
    return targetId && (targetId & 0xFFFF) > count;
}

static int isTemp(uint32_t targetId)
{
    return isTempOf(targetId, RD_TARGET_COUNT);
}

/* an image's view word: its texel format, and a sheet's style above it
   (version 7; the header comment's layout) */
static uint32_t sheetView(const RdTexRec *t)
{
    if (t->format != RD_TEXEL_SHEET) {
        return t->format;
    }
    return (uint32_t)RD_TEXEL_SHEET | (uint32_t)(t->sheet[0] != 0) << 8 |
           (uint32_t)(t->sheet[0] & 63u) << 10 | (uint32_t)(t->sheet[3] & 1u) << 9 |
           (uint32_t)t->sheet[1] << 16 | (uint32_t)t->sheet[2] << 24;
}

/* an image's bakedTexa word: a sheet's scale less one above the byte */
static uint32_t sheetTexa(const RdTexRec *t)
{
    const uint32_t up = t->format == RD_TEXEL_SHEET && t->sheetScale > 1 ? t->sheetScale - 1u : 0u;
    return (uint32_t)t->bakedTexa | up << 8;
}

/* A sheet image of a version 11 dump with a gain in bakedTexa bits 16..23
   (w x h, its coverage in the top half over a halo, at every scale): the
   image rd_create_texture_sheet's callers make from that coverage (the
   coverage alone at 1x, where font_sheet_ps makes the rim; above 1x the
   coverage over rd_sheet_rim's rim of it), so the replay draws the text as
   the game does now; NULL without the memory or a coverage.  *hOut the
   new height. */
static uint8_t *sheetFromHalo(const uint8_t *px, uint32_t w, uint32_t h, uint32_t scale,
                              uint32_t *hOut)
{
    const uint32_t ch = h / 2u;
    const size_t n = (size_t)w * ch;
    uint8_t *out = n ? calloc(scale > 1 ? 2u * n : n, 1) : NULL;
    if (!out) {
        return NULL;
    }
    memcpy(out, px, n);
    if (scale > 1) {
        rd_sheet_rim(out, w, ch, scale, 0, 0, (int32_t)w, (int32_t)ch, out + n);
    }
    *hOut = scale > 1 ? 2u * ch : ch;
    return out;
}

static void targetRef(IdSet *temps, uint32_t id)
{
    if (isTemp(id)) {
        idAdd(temps, id);
    }
}

_Static_assert(sizeof(RdVuBatchRec) == 28, "RdVuBatchRec is dumped as raw bytes");

static void collectRefs(const RdFrame *f, IdSet *texs, IdSet *temps, IdSet *meshes)
{
    const RdStateBlock *st[2] = {&f->startState, &f->endState};
    for (int i = 0; i < 2; i++) {
        idAdd(texs, st[i]->tex);
        targetRef(temps, st[i]->color);
        targetRef(temps, st[i]->depth);
    }
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; i < f->lists[l].count; i++) {
            const RdCmd *c = &f->lists[l].cmds[i];
            switch (c->type) {
            case RDC_TEXTURE:
                idAdd(texs, c->u[0]);
                break;
            case RDC_TARGET:
            case RDC_EXACT_BLEND:
            case RDC_COPY:
                targetRef(temps, c->u[0]);
                targetRef(temps, c->u[1]);
                break;
            case RDC_CLEAR:
                targetRef(temps, c->u[0]);
                break;
            case RDC_MESH:
            case RDC_SKINNED:
                idAdd(meshes, c->u[0]);
                break;
            default:
                break;
            }
        }
    }
    for (uint32_t i = 0; i < texs->n; i++) {
        RdTexRec *t = rd__tex_rec(texs->ids[i]);
        if (t && t->kind == RD_TEXKIND_TARGET) {
            targetRef(temps, t->target);
        }
    }
}

/* Where a dump's bytes go: a file (rd__dump_frame: F12, the loss dump, which
 * streams as it always did) or a memory block (dumpFrameMem), so the game
 * thread pays a memory copy and a worker the disk (issues 123 and 179: the
 * automatic dumps' 0.8-1.5 s hitches were the file write and the zip on the
 * game thread). A memory dump is measured first and written into one block
 * of its size (dumpFrameMemMax), at most RD_DUMP_MEM_MAX bytes: a bigger
 * one fails. */
typedef struct DumpOut {
    FILE *file; /* set: the bytes go to it */
    uint8_t *buf;
    size_t len, cap;
    bool bad, big;
    /* a memory dump's two passes (dumpFrameMemMax), the slow-scene dump's
       two steps (rd_dump_mem.h) and the loss keep's block: count only the
       bytes (nothing copied, nothing allocated), or write into the
       caller's block of cap bytes (never grown: past it the dump stops,
       big set) */
    bool count, fixed;
    /* the reads-only mode (dumpFrame): the wait for the pictures' reads
       already handed over in place of the drain, and its ns (0 none) */
    bool readsOnly;
    uint64_t waitNs;
    /* a memory dump's write pass (dumpFrameMemMax): the count pass on the
       same thread just made the wait (drain or reads) and the decode
       pool's settle, and nothing was handed over or queued since, so it is
       not made again (review K3) */
    bool waited;
} DumpOut;

#define RD_DUMP_MEM_MAX ((size_t)192u << 20)

static bool dumpPut(DumpOut *o, const void *p, size_t n)
{
    if (o->file) {
        return fwrite(p, 1, n, o->file) == n;
    }
    if (o->bad) {
        return false;
    }
    if (o->count) {
        o->len += n;
        return true;
    }
    if (o->fixed) {
        if (n > o->cap - o->len) {
            o->bad = true;
            o->big = true;
            return false;
        }
        memcpy(o->buf + o->len, p, n);
        o->len += n;
        return true;
    }
    /* a memory dump is measured, then written into its block
       (dumpFrameMemMax): no block grows here */
    o->bad = true;
    return false;
}

static bool w32(DumpOut *fp, uint32_t v)
{
    uint8_t b[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
    return dumpPut(fp, b, 4);
}

static bool wraw(DumpOut *fp, const void *p, size_t n)
{
    return n == 0 || dumpPut(fp, p, n);
}

static bool wf32(DumpOut *fp, float v)
{
    uint32_t u;
    memcpy(&u, &v, sizeof(u));
    return w32(fp, u);
}

/* version 12: the disc's slug, NUL-padded to RD_DUMP_REGION_BYTES */
static bool wRegion(DumpOut *fp)
{
    char slug[RD_DUMP_REGION_BYTES] = {0};
    const char *s = ico_region_cur()->slug;

    strncpy(slug, s != NULL ? s : "pal", sizeof(slug) - 1);
    return wraw(fp, slug, sizeof(slug));
}

/* the frame into out (a file or memory); false when a write failed.
 *
 * The frames, textures and meshes as no present of the render thread reads
 * or changes them (rd_thread.h): the dump waits.  For what: the drain (the
 * render and submit threads' work in flight, a stalled picture's GPU work
 * included), or with out->readsOnly the reads of the pictures handed over
 * alone (rd_thread_reads_wait; issue 179: a kept copy's drain was the
 * 146-370 ms late game steps after a GPU stall, a slow-scene dump's 68.8
 * and 258.6 ms).  The reads-only mode is for the game thread's dumps (the
 * loss keep, the slow-scene dump's two steps): everything written here is
 * read from what the hand-over rule gives the game thread once the reads
 * end, the same records its own calls change after the same wait
 * (rd__texlock_wait):
 *   the frame f       a ring frame (or a copy of one) the game thread
 *                     records and closes; the render thread reads it in a
 *                     picture's reads only (rd_begin_frame and
 *                     rd_end_frame wait for them before they touch a slot)
 *   the texture records (rd__tex_rec: kind, size, pixels, levels, view,
 *                     the replacement flag) written by the game thread's
 *                     texture calls and the decode pool's settle (both
 *                     after rd__texlock_wait); the render thread's uploads
 *                     read the texels and clear the dirty ranges in its
 *                     reads (the ring and the uploads, before the walk)
 *   the target records (rd__target_rec: size, depth, keep, block) made
 *                     and freed by the game thread's calls, the frames'
 *                     temporaries at rd__frame_reset (after the wait);
 *                     made again only through rd__on_host, waited for
 *   the mesh records  (rd__mesh_rec: stream, index, batches, name, the
 *                     facing marks) the game thread's mesh calls (after
 *                     the wait); the render thread's walk reads them
 *   the region's slug the disc in play, fixed for the run
 * After its reads a job's rest touches none of them: the list posted to
 * the submit thread, the stats published, the next slot's fence wait
 * (rhi_wait_frame, the bind groups' epoch) and the display's wait ahead;
 * the submit thread ends, submits and presents lists and swapchain images
 * and reads no record (rd_submit_thread.c).  Another thread's dump (the
 * loss dump on the watchdog's) and F12's keep the drain. */
static bool dumpFrame(const RdFrame *f, DumpOut *out)
{
    if (!out->waited) {
        if (out->readsOnly) {
            out->waitNs = rd_thread_reads_wait();
        } else {
            (void)rd_thread_drain();
        }
        rdtex_settle(); /* the texels the decode pool still owes (rd_tex_decode.h) */
    }
    /* the call's own sets (16 KB each): a loss dump on the watchdog's
       thread and a copy on the game thread's may build at once (rd_dump.c
       "the lost frame"), so nothing here is shared between calls */
    IdSet *sets = calloc(3, sizeof(IdSet));
    if (sets == NULL) {
        return false;
    }
    IdSet *const texs = &sets[0], *const temps = &sets[1], *const meshes = &sets[2];
    collectRefs(f, texs, temps, meshes);
    DumpOut *fp = out;
    bool ok = wraw(fp, RD_DUMP_MAGIC, 8) && w32(fp, RD_DUMP_VERSION) &&
              w32(fp, (uint32_t)sizeof(RdCmd)) && w32(fp, (uint32_t)sizeof(RdStateBlock)) &&
              w32(fp, (uint32_t)sizeof(RdScreenVtx)) && w32(fp, f->gsW) && w32(fp, f->gsH) &&
              wf32(fp, f->aspect > 0.0f ? f->aspect : 4.0f / 3.0f) &&
              wf32(fp, f->wExact > 0.0f ? f->wExact : (float)f->gsW) &&
              w32(fp, f->cullW ? f->cullW : f->gsW) && wRegion(fp) && w32(fp, f->number) &&
              w32(fp, f->keep) && w32(fp, f->hasCamera) &&
              wraw(fp, &f->camera, sizeof(f->camera)) &&
              wraw(fp, &f->startState, sizeof(RdStateBlock)) &&
              wraw(fp, &f->endState, sizeof(RdStateBlock));
    for (int l = 0; ok && l < RD_LIST_COUNT; l++) {
        ok = w32(fp, f->lists[l].count) &&
             wraw(fp, f->lists[l].cmds, (size_t)f->lists[l].count * sizeof(RdCmd));
    }
    ok = ok && w32(fp, f->payloadSize) && wraw(fp, f->payload, f->payloadSize);
    uint32_t nt = 0;
    for (uint32_t i = 0; i < texs->n; i++) {
        nt += rd__tex_rec(texs->ids[i]) != NULL;
    }
    ok = ok && w32(fp, nt);
    for (uint32_t i = 0; ok && i < texs->n; i++) {
        RdTexRec *t = rd__tex_rec(texs->ids[i]);
        if (!t) {
            continue;
        }
        const int image = t->kind == RD_TEXKIND_IMAGE;
        if (image && t->replacement) {
            /* texture packs: a replacement keeps no CPU texels (and BC ones
               are no format the dump knows); it is written as a blank RGBA8
               image of the size its draws' UVs address, so the replay
               draws the same geometry without the pack's picture */
            const uint32_t w = t->uvW && t->uvH ? t->uvW : t->w;
            const uint32_t h = t->uvW && t->uvH ? t->uvH : t->h;
            static const uint8_t zero[4096];
            ok = w32(fp, texs->ids[i]) && w32(fp, t->kind) && w32(fp, t->src) &&
                 w32(fp, t->bakedTexa) && w32(fp, w) && w32(fp, h) && w32(fp, t->target) &&
                 w32(fp, RD_TEXEL_RGBA8);
            for (size_t left = (size_t)w * h * 4; ok && left;) {
                const size_t n = left < sizeof(zero) ? left : sizeof(zero);
                ok = wraw(fp, zero, n);
                left -= n;
            }
            ok = ok && w32(fp, 1); /* one level */
            continue;
        }
        ok = w32(fp, texs->ids[i]) && w32(fp, t->kind) && w32(fp, t->src) &&
             w32(fp, image ? sheetTexa(t) : t->bakedTexa) && w32(fp, t->w) && w32(fp, t->h) &&
             w32(fp, image ? t->gsReduced : t->target) && w32(fp, image ? sheetView(t) : t->view);
        if (ok && image) {
            ok = wraw(fp, t->pixels, (size_t)t->w * t->h * rd__texel_bytes(t->format));
            /* version 9: the GS levels (RdTexRec.gsLevels), 1 for none */
            const uint32_t nl = t->gsLevels > 1 && t->gsChain ? t->gsLevels : 1u;
            ok = ok && w32(fp, nl) &&
                 (nl < 2 || wraw(fp, t->gsChain, rd__gs_chain_bytes(t->w, t->h, nl)));
        }
    }
    uint32_t nr = 0;
    for (uint32_t i = 0; i < temps->n; i++) {
        nr += rd__target_rec(temps->ids[i]) != NULL;
    }
    ok = ok && w32(fp, nr);
    for (uint32_t i = 0; ok && i < temps->n; i++) {
        RdTargetRec *t = rd__target_rec(temps->ids[i]);
        if (t) {
            /* keep: bit 0 keepAcross, bit 1 a block (RdTargetRec.block) */
            ok = w32(fp, temps->ids[i]) && w32(fp, t->w) && w32(fp, t->h) &&
                 w32(fp, t->withDepth) &&
                 w32(fp, (uint32_t)t->keepAcross | ((uint32_t)t->block << 1));
        }
    }
    uint32_t nm = 0;
    for (uint32_t i = 0; i < meshes->n; i++) {
        const RdMeshRec *m = rd__mesh_rec(meshes->ids[i]);
        nm += m && m->vu;
    }
    ok = ok && w32(fp, nm);
    for (uint32_t i = 0; ok && i < meshes->n; i++) {
        const RdMeshRec *m = rd__mesh_rec(meshes->ids[i]);
        if (!m || !m->vu) {
            continue;
        }
        /* a sheet of the content table (rd_mesh.c extendSheet): the game's
         * own vertices, triangles and batch, without the appended tiles, so
         * the load makes it again under the table as the replay sets it
         * (ICO_RD_CONTENT_EXTEND) and tools/content_table_check.py decide
         * compares the sheet with and without them.  The layout is the
         * same: only the counts written are the stream's own. */
        const uint32_t nv = m->tiledFrom ? m->tiledFrom : m->vertexCount;
        const uint32_t ni = m->tiledFrom ? m->tiledIndexFrom : m->indexCount;
        ok = w32(fp, meshes->ids[i]) && w32(fp, nv) && w32(fp, m->qwPerVertex) && w32(fp, ni) &&
             w32(fp, m->batchCount) && wraw(fp, m->name, 24) &&
             wraw(fp, m->stream, (size_t)nv * m->qwPerVertex * 16) &&
             wraw(fp, m->index, (size_t)ni * 4);
        if (ok && m->tiledFrom && m->batchCount == 1) {
            /* extendSheet's one batch, over the whole stream */
            RdVuBatchRec b = m->batches[0];
            b.vertexCount = nv;
            b.indexCount = ni;
            ok = wraw(fp, &b, sizeof(b));
        } else if (ok) {
            ok = wraw(fp, m->batches, (size_t)m->batchCount * sizeof(RdVuBatchRec));
        }
    }
    /* version 14: the ticks' cameras (a blended present's frame) */
    ok = ok && w32(fp, f->hasTickCams ? 1u : 0u);
    for (int k = 0; ok && k < 2; k++) {
        for (int j = 0; ok && j < 16; j++) {
            ok = wf32(fp, f->hasTickCams ? f->tickCams[k][j] : 0.0f);
        }
    }
    /* version 15: the EE's facing tables of the meshes written above */
    uint32_t nf = 0;
    for (uint32_t i = 0; i < meshes->n; i++) {
        const RdMeshRec *m = rd__mesh_rec(meshes->ids[i]);
        nf += m && m->vu && !m->tiledFrom && m->facingFrom == RD_MESH_FACING_TABLE;
    }
    ok = ok && w32(fp, nf);
    for (uint32_t i = 0; ok && i < meshes->n; i++) {
        const RdMeshRec *m = rd__mesh_rec(meshes->ids[i]);
        if (!m || !m->vu || m->tiledFrom || m->facingFrom != RD_MESH_FACING_TABLE) {
            continue;
        }
        const uint32_t bytes = (m->vertexCount + 7u) / 8u;
        if (fp->count) {
            /* the table's size alone (rd_dump_mem.h): not built */
            ok = w32(fp, meshes->ids[i]) && w32(fp, m->vertexCount) && dumpPut(fp, NULL, bytes);
            continue;
        }
        uint8_t *bits = malloc(bytes ? bytes : 1u);
        ok = bits && rd__mesh_facing_bits(m, bits, bytes ? bytes : 1u) && w32(fp, meshes->ids[i]) &&
             w32(fp, m->vertexCount) && wraw(fp, bits, bytes);
        free(bits);
    }
    free(sets);
    return ok;
}

/* the frame into a memory block of at most max bytes (0: RD_DUMP_MEM_MAX);
   *big (may be NULL) set when it failed for the bound alone; readsOnly:
   dumpFrame's reads-only mode, its waits into *waitNs (may be NULL).
   The frame is measured first (dumpFrame counting, nothing copied) and
   then written into ONE allocation of exactly that size: no block grown by
   doubling from 1 MiB, whose reallocs moved the bytes so far and whose new
   pages were each touched for the first time on the calling thread (issue
   179: the loss keep's copies on the game thread, 27-49 ms each in its
   v0.11.14 log).  The bytes are those the growing block made (rd_state_test:
   the file's) */
static bool dumpFrameMemMax(const RdFrame *f, void **outBuf, size_t *outLen, size_t max, bool *big,
                            bool readsOnly, uint64_t *waitNs)
{
    DumpOut out = {0};
    const size_t bound = max && max < RD_DUMP_MEM_MAX ? max : RD_DUMP_MEM_MAX;
    uint8_t *buf = NULL;

    if (waitNs) {
        *waitNs = 0;
    }
    if (big) {
        *big = false;
    }
    if (!f || !outBuf || !outLen) {
        return false;
    }
    out.count = true;
    out.readsOnly = readsOnly;
    bool ok = dumpFrame(f, &out) && !out.bad;
    uint64_t waited = out.waitNs;

    if (ok && out.len > bound) {
        /* the bound passed: nothing allocated */
        ok = false;
        out.big = true;
    }
    if (ok) {
        DumpOut w = {0};
        const size_t need = out.len;

        buf = malloc(need ? need : 1u);
        w.fixed = true;
        w.buf = buf;
        w.cap = need;
        w.readsOnly = readsOnly;
        w.waited = true; /* the count pass's wait and settle stand */
        /* the same thread between the two passes: nothing the frame names
           changes, so the write takes exactly the measured bytes; a length
           that differs anyway is its own line, not "did not fit" */
        ok = buf != NULL && dumpFrame(f, &w) && !w.bad && w.len == need;
        if (buf != NULL && !ok && !w.big && w.len != need) {
            rd__log("dump: the frame's write took %zu bytes where its count took %zu: not kept",
                    w.len, need);
            free(buf);
            return false;
        }
    }
    if (waitNs) {
        *waitNs = waited;
    }
    if (!ok) {
        if (big) {
            *big = out.big;
        }
        if (!out.big || max == 0) {
            rd__log("dump: the frame did not fit in memory (%zu bytes, the limit %zu)", out.len,
                    bound);
        }
        free(buf);
        return false;
    }
    *outBuf = buf;
    *outLen = out.len;
    return true;
}

/* the frame written into block (cap bytes, never grown): OK with *len its
   bytes, SMALL when it needs more, FAILED when a part could not be read;
   readsOnly and *waitNs (may be NULL) as dumpFrameMemMax's */
static RdDumpInto dumpFrameInto(const RdFrame *f, void *block, size_t cap, size_t *len,
                                bool readsOnly, uint64_t *waitNs)
{
    DumpOut out = {0};

    *len = 0;
    out.fixed = true;
    out.buf = block;
    out.cap = cap;
    out.readsOnly = readsOnly;
    const bool ok = dumpFrame(f, &out) && !out.bad;

    if (waitNs) {
        *waitNs = out.waitNs;
    }
    if (!ok) {
        return out.big ? RD_DUMP_INTO_SMALL : RD_DUMP_INTO_FAILED;
    }
    *len = out.len;
    return RD_DUMP_INTO_OK;
}

/* a start-up check's frame copied for the loss dump (rd_loss_test.h): the
   loss keep's reads-only mode, one allocation of at most max bytes */
bool rd__dump_frame_copy(const RdFrame *f, size_t max, void **buf, size_t *len, bool *big)
{
    return dumpFrameMemMax(f, buf, len, max, big, true, NULL);
}

static bool dumpFrameMem(const RdFrame *f, void **outBuf, size_t *outLen)
{
    return dumpFrameMemMax(f, outBuf, outLen, 0, NULL, false, NULL);
}

bool rd__dump_frame_mem_of(const RdFrame *f, void **buf, size_t *len)
{
    *buf = NULL;
    *len = 0;
    /* the reads-only mode: called inside the picture's own reads on the
       render thread (rd_live_pic.c), where a drain would wait for itself */
    return f != NULL && dumpFrameMemMax(f, buf, len, 0, NULL, true, NULL);
}

bool rd__dump_frame(const RdFrame *f, const char *path)
{
    if (!f || !path) {
        return false;
    }
    FILE *fp = ico_fopen(path, "wb");
    if (!fp) {
        rd__log("dump: cannot open %s", path);
        return false;
    }
    DumpOut out = {0};
    out.file = fp;
    bool ok = dumpFrame(f, &out);
    ok = fclose(fp) == 0 && ok;
    if (!ok) {
        rd__log("dump: write to %s failed", path);
    }
    return ok;
}

bool rd_dump_frame_mem(void **buf, size_t *len)
{
    const RdFrame *f = rd__last_frame();
    return f ? dumpFrameMem(f, buf, len) : false;
}

bool rd_dump_prev_frame_mem(void **buf, size_t *len)
{
    const RdFrame *f = rd__last_frame(), *p = rd__prev_frame();
    return f && p && p->closed && p->number + 1 == f->number ? dumpFrameMem(p, buf, len) : false;
}

static bool retainedMem(uint32_t number, void **buf, size_t *len, uint32_t *dumped, bool readsOnly)
{
    const RdFrame *f = rd__retained_frame(number);

    if (dumped) {
        *dumped = 0;
    }
    if (!f || !f->closed || !dumpFrameMemMax(f, buf, len, 0, NULL, readsOnly, NULL)) {
        return false;
    }
    if (dumped) {
        *dumped = f->number;
    }
    return true;
}

bool rd_dump_retained_frame_mem(uint32_t number, void **buf, size_t *len, uint32_t *dumped)
{
    return retainedMem(number, buf, len, dumped, false);
}

bool rd_dump_retained_frame_mem_reads(uint32_t number, void **buf, size_t *len, uint32_t *dumped)
{
    return retainedMem(number, buf, len, dumped, true);
}

bool rd_dump_retained_frame_bytes(uint32_t number, size_t *bytes)
{
    const RdFrame *f = rd__retained_frame(number);
    DumpOut out = {0};

    *bytes = 0;
    if (!f || !f->closed) {
        return false;
    }
    out.count = true;
    out.readsOnly = true; /* the game thread's (rd_dump_mem.h) */
    if (!dumpFrame(f, &out)) {
        return false;
    }
    if (out.len > RD_DUMP_MEM_MAX) {
        /* the memory dump's bound, as dumpFrameMemMax's */
        rd__log("dump: the frame did not fit in memory (%zu bytes, the limit %zu)", out.len,
                (size_t)RD_DUMP_MEM_MAX);
        return false;
    }
    *bytes = out.len;
    return true;
}

RdDumpInto rd_dump_retained_frame_into(uint32_t number, void *block, size_t cap, size_t *len,
                                       uint32_t *dumped)
{
    const RdFrame *f = rd__retained_frame(number);

    *len = 0;
    if (dumped) {
        *dumped = 0;
    }
    if (!f || !f->closed || !block) {
        return RD_DUMP_INTO_GONE;
    }
    /* reads-only: the game thread's (rd_dump_mem.h) */
    const RdDumpInto r = dumpFrameInto(f, block, cap, len, true, NULL);

    if (r == RD_DUMP_INTO_OK && dumped) {
        *dumped = f->number;
    }
    return r;
}

/* ------------------------------------------------------------------ load */

static bool r32(FILE *fp, uint32_t *v)
{
    uint8_t b[4];
    if (fread(b, 1, 4, fp) != 4) {
        return false;
    }
    *v = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
    return true;
}

static bool rraw(FILE *fp, void *p, size_t n);

static bool rf32(FILE *fp, float *v)
{
    uint32_t u;
    if (!r32(fp, &u)) {
        return false;
    }
    memcpy(v, &u, sizeof(u));
    return true;
}

/* the version 10 frame fields must be a frame the renderer can size: an
 * aspect from 4:3 to the widest, a native (cull) width from 512 to the
 * widest frame and a visible width within it (ico_frame.h).  cullW is the
 * head's gsW; the frame's own gsW is the renderer's context width (512 at
 * 4:3 and in a record-only test), so the two are not compared. */
static bool frameFieldsOk(float aspect, float wExact, uint32_t cullW)
{
    return aspect >= 4.0f / 3.0f - 1e-4f && aspect <= ICO_FRAME_ASPECT_MAX + 1e-4f &&
           wExact >= (float)ICO_FRAME_BASE_W - 1e-3f && cullW >= (uint32_t)ICO_FRAME_BASE_W &&
           cullW <= (uint32_t)ICO_FRAME_W_MAX && wExact <= (float)cullW + 1e-3f;
}

/* version 12's region slug into out (NUL-terminated, a row's slug); "pal"
   for an older dump */
static bool rRegion(FILE *fp, uint32_t ver, char out[RD_DUMP_REGION_BYTES])
{
    memset(out, 0, RD_DUMP_REGION_BYTES);
    if (ver < 12u) {
        memcpy(out, "pal", 3);
        return true;
    }
    if (!rraw(fp, out, RD_DUMP_REGION_BYTES)) {
        return false;
    }
    out[RD_DUMP_REGION_BYTES - 1] = '\0';
    return ico_region_by_slug(out) != NULL;
}

bool rd__dump_peek(const char *path, RdDumpInfo *info)
{
    FILE *fp = ico_fopen(path, "rb");
    if (!fp || !info) {
        if (fp) {
            fclose(fp);
        }
        return false;
    }
    char magic[8];
    uint32_t skip = 0;
    memset(info, 0, sizeof(*info));
    bool ok = rraw(fp, magic, 8) && memcmp(magic, RD_DUMP_MAGIC, 8) == 0 &&
              r32(fp, &info->version) && info->version >= 3u && info->version <= RD_DUMP_VERSION &&
              r32(fp, &skip) && r32(fp, &skip) && r32(fp, &skip) && r32(fp, &info->gsW) &&
              r32(fp, &info->gsH);
    info->aspect = 4.0f / 3.0f;
    info->wExact = (float)ICO_FRAME_BASE_W;
    info->cullW = ICO_FRAME_BASE_W;
    if (ok && info->version >= 10u) {
        ok = rf32(fp, &info->aspect) && rf32(fp, &info->wExact) && r32(fp, &info->cullW) &&
             frameFieldsOk(info->aspect, info->wExact, info->cullW);
    }
    ok = ok && rRegion(fp, info->version, info->region);
    fclose(fp);
    return ok;
}

static bool rraw(FILE *fp, void *p, size_t n)
{
    return n == 0 || fread(p, 1, n, fp) == n;
}

typedef struct IdMap {
    uint32_t from[MAX_REFS], to[MAX_REFS];
    uint32_t n;
    uint32_t fixedCount; /* the targets map: RD_TARGET_COUNT when the dump was written */
} IdMap;

static uint32_t mapId(const IdMap *m, uint32_t id)
{
    for (uint32_t i = 0; i < m->n; i++) {
        if (m->from[i] == id) {
            return m->to[i];
        }
    }
    return id;
}

static uint32_t mapTarget(const IdMap *m, uint32_t id)
{
    return isTempOf(id, m->fixedCount) ? mapId(m, id) : id;
}

static void remapState(RdStateBlock *s, const IdMap *tex, const IdMap *tgt)
{
    s->tex = s->tex ? mapId(tex, s->tex) : 0;
    s->color = mapTarget(tgt, s->color);
    s->depth = mapTarget(tgt, s->depth);
}

typedef struct TexHeader {
    uint32_t id, kind, src, bakedTexa, w, h, target, view;
} TexHeader;

/* size bytes at off lie inside a payload of psz bytes */
static bool payloadRange(uint32_t psz, uint32_t off, uint64_t size)
{
    return off <= psz && size <= (uint64_t)(psz - off);
}

/* Every payload range a loaded command names lies inside the payload, and
 * the parts of a VU payload inside its command's range, as rd_replay.c reads
 * them: a corrupt dump is refused instead of read past at replay. */
bool rd__dump_cmd_valid(const uint8_t *payload, uint32_t psz, const RdCmd *c);

/* on a payload alone (rd_fixture.h: the fixtures' maker and expansion read
   the same rule) */
bool rd__dump_cmd_valid(const uint8_t *payload, uint32_t psz, const RdCmd *c)
{
    switch (c->type) {
    case RDC_SCREEN:
        return payloadRange(psz, c->u[0], (uint64_t)c->u[1] * sizeof(RdScreenVtx));
    case RDC_COPY:
        return payloadRange(psz, c->u[2], sizeof(RdCopyRec));
    case RDC_MESH:
    case RDC_SKINNED:
    case RDC_GRID:
    case RDC_PARTICLES: {
        const uint64_t head = sizeof(RdVuPayload) + sizeof(RdVuBlock);
        if (c->u[2] < head || !payloadRange(psz, c->u[1], c->u[2])) {
            return false;
        }
        RdVuPayload p;
        memcpy(&p, payload + c->u[1], sizeof(p));
        if (head + ((uint64_t)p.boneQw + p.streamQw) * 16 > c->u[2]) {
            return false;
        }
        if (c->type == RDC_GRID) {
            /* rd_draw_vu_grid: per strip the vertices and 4 header/trailer qwords */
            return p.vertsPerBatch >= 3 && p.qwPerVertex != 0 &&
                   (uint64_t)p.batchCount * ((uint64_t)p.vertsPerBatch * p.qwPerVertex + 4) <=
                       p.streamQw;
        }
        if (c->type == RDC_PARTICLES) {
            return 6 + 2 * (uint64_t)p.vertsPerBatch <= p.streamQw;
        }
        return true;
    }
    case RDC_SHADOW_STRIP:
        return c->b[0] == RD_SHADOW_TRIS
                   ? payloadRange(psz, c->u[1], ((uint64_t)c->u[0] + c->u[3]) * sizeof(RdScreenVtx))
                   : payloadRange(psz, c->u[1], (uint64_t)c->u[0] * 16);
    case RDC_POST_STUB: {
        if (!payloadRange(psz, c->u[1], sizeof(RdPostRec))) {
            return false;
        }
        RdPostRec r;
        memcpy(&r, payload + c->u[1], sizeof(r));
        /* the fog's LUT, or the reduction's four screen vertices */
        const uint64_t n =
            c->b[0] == RD_POST_REDUCTION ? 4 * (uint64_t)sizeof(RdScreenVtx) : 256 * 4;
        return r.lutOffset == ~0u || payloadRange(psz, r.lutOffset, n);
    }
    case RDC_WORLD_PRIMS:
        return payloadRange(psz, c->u[1], c->u[2]);
    case RDC_OVERLAY_TEXT: /* an item or an op, as recorded */
        return payloadRange(psz, c->u[1], c->u[2]) &&
               ((c->b[0] == RD_OTEXT_ITEM && c->u[2] == sizeof(RdTextItem)) ||
                (c->b[0] == RD_OTEXT_OP && c->u[2] == sizeof(RdTextOp)));
    default:
        return c->type < RDC_COUNT;
    }
}

static bool cmdValid(const RdFrame *f, const RdCmd *c)
{
    return rd__dump_cmd_valid(f->payload, f->payloadSize, c);
}

/* A dumped VU mesh as rd_create_vu_mesh builds them: every index a kick
 * (ICO_VU_INDEX: kick * 4 + corner 0..2) whose triangle k-2, k-1, k lies in
 * the stream, every batch inside the index list and the stream. */
static bool meshValid(uint32_t nv, uint32_t qpv, const uint32_t *ix, uint32_t ni,
                      const RdVuBatchRec *br, uint32_t nb)
{
    if (nv && qpv == 0) {
        return false;
    }
    for (uint32_t i = 0; i < ni; i++) {
        const uint32_t kick = ix[i] / 4, corner = ix[i] % 4;
        if (kick < 2 || kick >= nv || corner > 2) {
            return false;
        }
    }
    for (uint32_t b = 0; b < nb; b++) {
        if ((uint64_t)br[b].firstIndex + br[b].indexCount > ni ||
            (uint64_t)br[b].firstVertex + br[b].vertexCount > nv) {
            return false;
        }
    }
    return true;
}

bool rd__load_frame(const char *path, RdFrame *out)
{
    if (!g_rd.inited || !path || !out) {
        return false;
    }
    FILE *fp = ico_fopen(path, "rb");
    if (!fp) {
        rd__log("load: cannot open %s", path);
        return false;
    }
    static IdMap texMap, tgtMap, meshMap;
    texMap.n = tgtMap.n = meshMap.n = 0;
    memset(out, 0, sizeof(*out));
    char magic[8];
    uint32_t ver = 0, szCmd = 0, szState = 0, szVtx = 0;
    /* version 3 (before RDC_AA1 and RdStateBlock.aa1) loads with
     * AA1 off; its state blocks are the first RD_STATE_BLOCK_V3_SIZE bytes.
     * Versions 4 to 8 (before RdStateBlock.tex1Lod) load without TEX1's
     * mipmap fields and their textures without GS levels: level 0, as they
     * were drawn */
    const uint32_t wantState[] = {RD_STATE_BLOCK_V3_SIZE, RD_STATE_BLOCK_V8_SIZE,
                                  (uint32_t)sizeof(RdStateBlock)};
    bool ok = rraw(fp, magic, 8) && memcmp(magic, RD_DUMP_MAGIC, 8) == 0 && r32(fp, &ver) &&
              ver >= 3u && ver <= RD_DUMP_VERSION && r32(fp, &szCmd) && szCmd == sizeof(RdCmd) &&
              r32(fp, &szState) && szState == wantState[ver == 3u ? 0 : (ver <= 8u ? 1 : 2)] &&
              r32(fp, &szVtx) && szVtx == sizeof(RdScreenVtx);
    if (!ok) {
        rd__log("load: %s is not an rd dump of version 3 to %u", path, RD_DUMP_VERSION);
        fclose(fp);
        return false;
    }
    /* version 6 appended RD_TARGET_FEED_HELD: an older dump's handles have
       16 fixed targets, so its first temporary slot's low half is 17;
       version 8 RD_TARGET_DISPLAY_HELD: 17 before it, low half 18;
       version 13 RD_TARGET_WORK3_HELD: 18 before it, low half 19 */
    tgtMap.fixedCount = ver <= 5u ? 16u : (ver <= 7u ? 17u : (ver <= 12u ? 18u : RD_TARGET_COUNT));
    ok = r32(fp, &out->gsW) && r32(fp, &out->gsH);
    out->aspect = 4.0f / 3.0f;
    out->wExact = (float)ICO_FRAME_BASE_W;
    out->cullW = ICO_FRAME_BASE_W;
    if (ok && ver >= 10u) {
        ok = rf32(fp, &out->aspect) && rf32(fp, &out->wExact) && r32(fp, &out->cullW) &&
             frameFieldsOk(out->aspect, out->wExact, out->cullW);
    }
    {
        /* the region is the replay's to select (rd__dump_peek) */
        char region[RD_DUMP_REGION_BYTES];
        if (ok && !rRegion(fp, ver, region)) {
            if (region[0] != '\0') {
                rd__log("load: %s names the region '%s', no row of config/regions.txt", path,
                        region);
                fclose(fp);
                return false;
            }
            ok = false; /* truncated: the message below */
        }
    }
    ok = ok && r32(fp, &out->number) && r32(fp, &out->keep) && r32(fp, &out->hasCamera) &&
         rraw(fp, &out->camera, sizeof(out->camera)) && rraw(fp, &out->startState, szState) &&
         rraw(fp, &out->endState, szState);
    for (int l = 0; ok && l < RD_LIST_COUNT; l++) {
        uint32_t n = 0;
        ok = r32(fp, &n) && n < (1u << 24);
        if (ok && n) {
            out->lists[l].cmds = malloc((size_t)n * sizeof(RdCmd));
            out->lists[l].cap = n;
            out->lists[l].count = n;
            ok = out->lists[l].cmds && rraw(fp, out->lists[l].cmds, (size_t)n * sizeof(RdCmd));
        }
    }
    uint32_t psz = 0;
    ok = ok && r32(fp, &psz) && psz < (1u << 30);
    if (ok && psz) {
        out->payload = malloc(psz);
        out->payloadCap = out->payloadSize = psz;
        ok = out->payload && rraw(fp, out->payload, psz);
    }
    for (int l = 0; ok && l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; ok && i < out->lists[l].count; i++) {
            const RdCmd *c = &out->lists[l].cmds[i];
            ok = cmdValid(out, c);
            /* the count is not dumped; textCollect needs it */
            if (c->type == RDC_OVERLAY_TEXT && c->b[0] == RD_OTEXT_ITEM) {
                out->textItems++;
            }
        }
    }
    /* textures: images now, target views after the temp targets exist */
    uint32_t nt = 0;
    ok = ok && r32(fp, &nt) && nt <= MAX_REFS;
    static TexHeader views[MAX_REFS];
    uint32_t nViews = 0;
    for (uint32_t i = 0; ok && i < nt; i++) {
        TexHeader h;
        ok = r32(fp, &h.id) && r32(fp, &h.kind) && r32(fp, &h.src) && r32(fp, &h.bakedTexa) &&
             r32(fp, &h.w) && r32(fp, &h.h) && r32(fp, &h.target) && r32(fp, &h.view);
        if (!ok) {
            break;
        }
        if (h.kind == RD_TEXKIND_IMAGE) {
            /* an image's view word is its texel format (the uncompressed
               ones: a pack's BC replacement is never dumped); version 7 a
               sheet's, with its style above the format byte */
            const uint8_t fmt = (uint8_t)(h.view & 0xFFu);
            const int sheet = ver >= 7u && fmt == RD_TEXEL_SHEET;
            /* a sheet's bits 10..15 are its rim weight (16 for the faint
               class), so any value is valid there */
            ok = h.w && h.h && h.w <= 8192 && h.h <= 8192 && (sheet || h.view <= RD_TEXEL_R8);
            const size_t bytes = (size_t)h.w * h.h * rd__texel_bytes(fmt);
            uint8_t *px = ok ? malloc(bytes) : NULL;
            ok = px && rraw(fp, px, bytes);
            /* version 9: the GS levels after the texels (1: none) */
            uint32_t nl = 1;
            uint8_t *chain = NULL;
            if (ok && ver >= 9u) {
                ok = r32(fp, &nl) && nl >= 1u && nl <= 16u && (nl < 2 || fmt == RD_TEXEL_RGBA8);
                if (ok && nl > 1) {
                    const size_t cb = rd__gs_chain_bytes(h.w, h.h, nl);
                    chain = malloc(cb);
                    ok = chain && rraw(fp, chain, cb);
                }
            }
            if (ok) {
                /* the scale as the record below keeps it */
                const uint32_t up = (h.bakedTexa >> 8) & 0xFFu;
                const uint32_t scale =
                    up + 1u > ICO_SHEET_SCALE_MAX ? ICO_SHEET_SCALE_MAX : up + 1u;
                uint32_t th = h.h;
                uint8_t *made = NULL;
                if (sheet && ver >= 11u && (h.bakedTexa >> 16) & 0xFFu) {
                    made = sheetFromHalo(px, h.w, h.h, scale, &th);
                    ok = made != NULL;
                }
                RdTex t = ok ? rd__create_texture_fmt(h.w, th, made ? made : px, fmt,
                                                      (RdTexSrc)h.src, "dump")
                             : (RdTex){0};
                free(made);
                if (nl > 1) {
                    rd__tex_set_levels(t, chain, nl, ver >= 18u && h.target != 0);
                }
                RdTexRec *tr = rd__tex_rec(t.id);
                if (tr) {
                    tr->bakedTexa = (uint8_t)h.bakedTexa;
                    if (sheet) {
                        const uint32_t rw = (h.view >> 10) & 63u;
                        tr->sheet[0] = (h.view >> 8) & 1u ? (uint8_t)(rw ? rw : 64u) : 0u;
                        tr->sheet[1] = (uint8_t)(h.view >> 16);
                        tr->sheet[2] = (uint8_t)(h.view >> 24);
                        tr->sheet[3] = (uint8_t)((h.view >> 9) & 1u);
                        tr->sheetScale = (uint8_t)scale;
                    }
                }
                texMap.from[texMap.n] = h.id;
                texMap.to[texMap.n++] = t.id;
            }
            free(px);
            free(chain);
        } else {
            views[nViews++] = h;
        }
    }
    uint32_t nr = 0;
    ok = ok && r32(fp, &nr) && nr <= RD_MAX_TEMP_PER_FRAME * 4;
    for (uint32_t i = 0; ok && i < nr; i++) {
        uint32_t id, w, h, d, k;
        ok = r32(fp, &id) && r32(fp, &w) && r32(fp, &h) && r32(fp, &d) && r32(fp, &k) && w && h &&
             w <= 8192 && h <= 8192;
        if (ok) {
            /* keep's bit 1: a block, which takes the scene's scale but
             * under ICO_RD_WATER_SCALE=0 (the replay tool's --water-ps2) */
            uint32_t nid =
                rd__temp_target_alloc_ex(w, h, (int)d, (int)(k & 1u), (int)((k >> 1) & 1u));
            tgtMap.from[tgtMap.n] = id;
            tgtMap.to[tgtMap.n++] = nid;
            if (nid && out->tempCount < RD_MAX_TEMP_PER_FRAME) {
                out->tempTargets[out->tempCount++] = nid;
            }
        }
    }
    uint32_t nm = 0;
    ok = ok && r32(fp, &nm) && nm <= MAX_REFS;
    for (uint32_t i = 0; ok && i < nm; i++) {
        uint32_t id, nv, qpv, ni, nb;
        char name[25];
        ok = r32(fp, &id) && r32(fp, &nv) && r32(fp, &qpv) && r32(fp, &ni) && r32(fp, &nb) &&
             nv < (1u << 22) && qpv <= 8 && ni < (1u << 24) && nb < (1u << 20) &&
             rraw(fp, name, 24);
        if (!ok) {
            break;
        }
        name[24] = 0;
        float (*st)[4] = malloc((size_t)(nv ? nv : 1) * qpv * 16 + 16);
        uint32_t *ix = malloc((size_t)ni * 4 + 4);
        RdVuBatchRec *br = malloc((size_t)nb * sizeof(RdVuBatchRec) + 4);
        ok = st && ix && br && rraw(fp, st, (size_t)nv * qpv * 16) &&
             rraw(fp, ix, (size_t)ni * 4) && rraw(fp, br, (size_t)nb * sizeof(RdVuBatchRec));
        if (ok) {
            /* the lists are written unmarked (RdMeshRec.index); a value with
               the old mark bits (bits 28..30, before v0.8.0) is not expected,
               masked and logged so it loads as the dense value it stands for
               (shader_consts.h ICO_VU_INDEX_MASK) */
            uint32_t marked = 0;
            for (uint32_t k = 0; k < ni; k++) {
                marked += (ix[k] & ~ICO_VU_INDEX_MASK) != 0;
                ix[k] &= ICO_VU_INDEX_MASK;
            }
            if (marked) {
                rd__log("load: mesh %u \"%.24s\": %u index values carried mark bits; masked", id,
                        name, marked);
            }
        }
        ok = ok && meshValid(nv, qpv, ix, ni, br, nb);
        if (ok) {
            meshMap.from[meshMap.n] = id;
            meshMap.to[meshMap.n++] =
                rd__vu_mesh_create_raw((const float (*)[4])st, nv, qpv, ix, ni, br, nb, name);
        }
        free(st);
        free(ix);
        free(br);
    }
    if (ok && ver >= 14u) {
        /* the ticks' cameras of a blended present's frame */
        uint32_t has = 0;
        ok = r32(fp, &has) && has <= 1u;
        for (int k = 0; ok && k < 2; k++) {
            for (int j = 0; ok && j < 16; j++) {
                ok = rf32(fp, &out->tickCams[k][j]);
            }
        }
        out->hasTickCams = ok && has;
    }
    if (ok && ver >= 15u) {
        /* the EE's facing tables (a prelit mesh's only facing) */
        uint32_t nf = 0;
        ok = r32(fp, &nf) && nf <= MAX_REFS;
        for (uint32_t i = 0; ok && i < nf; i++) {
            uint32_t id = 0, nv = 0;
            ok = r32(fp, &id) && r32(fp, &nv) && nv < (1u << 22);
            const uint32_t bytes = ok ? (nv + 7u) / 8u : 0u;
            uint8_t *bits = ok ? malloc(bytes ? bytes : 1u) : NULL;
            ok = ok && bits && rraw(fp, bits, bytes);
            if (ok) {
                RdMeshRec *m = rd__mesh_rec(mapId(&meshMap, id));
                if (!m || !rd__mesh_set_facing(m, bits, nv)) {
                    rd__log("load: mesh %u: its facing table (%u vertices) does not fit it; drawn "
                            "without side bands",
                            id, nv);
                }
            }
            free(bits);
        }
    }
    fclose(fp);
    for (uint32_t i = 0; ok && i < nViews; i++) {
        RdTex t = rd_target_texture((RdTarget){mapTarget(&tgtMap, views[i].target)},
                                    (RdTexView)views[i].view);
        texMap.from[texMap.n] = views[i].id;
        texMap.to[texMap.n++] = t.id;
    }
    if (!ok) {
        rd__log("load: %s is truncated or corrupt", path);
        /* what the load created in the context goes with it (the images and
         * meshes here, the temporary targets with the frame) */
        for (uint32_t i = 0; i < texMap.n; i++) {
            rd_destroy_texture((RdTex){texMap.to[i]});
        }
        for (uint32_t i = 0; i < meshMap.n; i++) {
            rd_destroy_vu_mesh((RdMesh){meshMap.to[i]});
        }
        rd__frame_free(out);
        return false;
    }
    remapState(&out->startState, &texMap, &tgtMap);
    remapState(&out->endState, &texMap, &tgtMap);
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; i < out->lists[l].count; i++) {
            RdCmd *c = &out->lists[l].cmds[i];
            switch (c->type) {
            case RDC_TEXTURE:
                c->u[0] = mapId(&texMap, c->u[0]);
                break;
            case RDC_TARGET:
            case RDC_EXACT_BLEND:
            case RDC_COPY:
                c->u[0] = mapTarget(&tgtMap, c->u[0]);
                c->u[1] = mapTarget(&tgtMap, c->u[1]);
                break;
            case RDC_CLEAR:
                c->u[0] = mapTarget(&tgtMap, c->u[0]);
                break;
            case RDC_MESH:
            case RDC_SKINNED:
                c->u[0] = mapId(&meshMap, c->u[0]);
                break;
            default:
                break;
            }
            if (c->type >= RDC_MESH && c->type <= RDC_PARTICLES &&
                (ver < 16u || c->type == RDC_PARTICLES ||
                 ((c->u[3] & RD_VU_PREV) != 0u && !rd__velocity_prev(out, c)))) {
                /* VuPrevCB (version 16, rd_velocity.h): none in an older
                 * dump (u[3] 0 or RD_VU_TICK_CAMERAS), nor one whose bytes
                 * do not hold the draw's shape: velocity 0 */
                c->u[3] &= RD_VU_TICK_CAMERAS;
            }
        }
    }
    /* the card verdicts of the draws recorded without them (rd_mesh.h
     * RdVuCards), whatever settings the frame replays at */
    rd__vu_cards_fill_frame(out);
    out->closed = 1;
    return true;
}

/* ------------------------------------------------------ dump on demand */

/* The window build's F12 (port/platform/window_host.c): the
 * last closed frame as a dump (rd_dump_frame) and the DISPLAY target as it
 * was last presented as a PNG (rd_read_display: a synchronous readback, so
 * for a key press, not for every frame).  Either path may be NULL.  True
 * when everything asked for was written. */
bool rd_dump_on_demand(const char *dumpPath, const char *pngPath);

/* PC port: the dumped frame's box cull drops as one
 * log line (rd_note_cull_drop): each as model:part, the rule (2 the
 * object's box, 3 the part's) and, when the cull tested the blend span's
 * cameras, "/5" with their count; "none" when nothing was
 * dropped.  A part is -1 for a whole object (rule 2).  Before the list,
 * the drops culled with this tick's camera alone counted by why (the
 * Original frame rate, the camera standing still, a cut, ...), so a drop
 * without "/5" says whether the pictures between the ticks could show it.
 * The length written (at most cap - 1). */
static const char *cullOneWhy(unsigned why)
{
    static const char *const kWhy[] = {
        "reason not noted",           "the Original frame rate",
        "the stage's first picture",  "a camera cut",
        "the camera did not move",    "a camera jump past the blend",
        "a part fixed to the camera", "a camera matrix with no inverse"};
    return kWhy[why < sizeof(kWhy) / sizeof(kWhy[0]) ? why : 0];
}

size_t rd__cull_drop_line(const RdFrame *f, char *line, size_t cap)
{
    size_t at = 0;
    uint32_t byWhy[8] = {0};
    const uint32_t n = f->cullDropCount < RD_CULL_DROPS_MAX ? f->cullDropCount : RD_CULL_DROPS_MAX;
    if (cap == 0) {
        return 0;
    }
    line[0] = 0;
#define CULL_PUT(...)                                                                              \
    do {                                                                                           \
        const int k_ = at < cap ? snprintf(line + at, cap - at, __VA_ARGS__) : -1;                 \
        if (k_ > 0) {                                                                              \
            at = at + (size_t)k_ < cap ? at + (size_t)k_ : cap - 1;                                \
        }                                                                                          \
    } while (0)
    if (f->cullDropCount == 0) {
        CULL_PUT("frame %u: the box cull dropped none", f->number);
        return at;
    }
    for (uint32_t i = 0; i < n; i++) {
        if (f->cullDrops[i].views <= 1) {
            byWhy[f->cullDrops[i].oneWhy < 8 ? f->cullDrops[i].oneWhy : 0]++;
        }
    }
    CULL_PUT("frame %u: the box cull dropped %u%s", f->number, f->cullDropCount,
             f->cullDropCount > n ? " (the first listed)" : "");
    {
        /* first, so a long list cannot cut it off */
        const char *sep = " (with one camera:";
        for (unsigned w = 0; w < 8; w++) {
            if (byWhy[w]) {
                CULL_PUT("%s %u %s", sep, byWhy[w], cullOneWhy(w));
                sep = ",";
            }
        }
        if (sep[0] == ',') {
            CULL_PUT(")");
        }
    }
    CULL_PUT(":");
    for (uint32_t i = 0; i < n; i++) {
        const RdCullDrop *d = &f->cullDrops[i];
        if (d->views > 1) {
            CULL_PUT(" %s:%d rule %u/5 (%u cameras)", d->model, d->part, d->rule, d->views);
        } else {
            CULL_PUT(" %s:%d rule %u", d->model, d->part, d->rule);
        }
    }
#undef CULL_PUT
    return at;
}

static void logCullDrops(const RdFrame *f)
{
    char line[3072];
    rd__cull_drop_line(f, line, sizeof(line));
    rd__log("dump: %s", line);
}

void rd_dump_on_demand_log(void)
{
    /* the stage in play so far (rd_ledger.h): the capture's zip takes the
       log after this line, so the zip says what the scene held and left out
       up to the moment, beside the frame */
    rd__ledger_log_now("so far, at this capture");
    const RdFrame *last = rd__last_frame();
    if (last) {
        logCullDrops(last);
        /* the water's blocks and the draws on them (issue 106) */
        char line[1536];
        rd__water_dump_line(last, line, sizeof(line));
        rd__log("dump: %s", line);
    }
}

bool rd_dump_on_demand(const char *dumpPath, const char *pngPath)
{
    bool ok = true;
    rd_dump_on_demand_log();
    if (dumpPath) {
        ok = rd_dump_frame(dumpPath);
    }
    if (pngPath) {
        const RdTargetRec *t = rd__target_rec(RD_TARGET_DISPLAY + 1);
        uint32_t w = 0, h = 0;
        uint8_t *px = t ? malloc((size_t)t->tw * t->th * 4) : NULL;
        const bool shot =
            px && rd_read_display_here(px, &w, &h) && rd_write_png(pngPath, px, w, h, w * 4, 0);
        if (!shot) {
            rd__log("dump: no screenshot %s", pngPath);
        }
        free(px);
        ok = ok && shot;
    }
    return ok;
}

/* ------------------------------------------------------- loss dump */

void rd_dump_retained_frames(RdRetainedFrame *last, RdRetainedFrame *prev)
{
    /* read once each: on the watchdog's thread (the loss dump of a GPU
     * hang) the game thread may be closing frames meanwhile */
    const RdFrame *l = rd__last_frame();
    const RdFrame *p = rd__prev_frame();
    if (last) {
        last->held = l != NULL;
        last->closed = l && l->closed;
        last->number = l ? l->number : 0u;
    }
    if (prev) {
        prev->held = p != NULL;
        prev->closed = p && p->closed;
        prev->number = p ? p->number : 0u;
    }
}

const RdFrame *rd__retained_frame(uint32_t number)
{
    const RdFrame *last = rd__last_frame();
    const RdFrame *prev = rd__prev_frame();

    if (last && last->closed && last->number == number) {
        return last;
    }
    return prev && prev->closed && prev->number == number ? prev : NULL;
}

bool rd_frame_retained(uint32_t number)
{
    return rd__retained_frame(number) != NULL;
}

bool rd_dump_retained_frame(uint32_t number, const char *path, uint32_t *dumped)
{
    const RdFrame *f = rd__retained_frame(number);

    if (dumped) {
        *dumped = 0;
    }
    if (!f || !f->closed || !path || !rd__dump_frame(f, path)) {
        return false;
    }
    if (dumped) {
        *dumped = f->number;
    }
    return true;
}

/* ------------------------------------------- the lost frame (issue 179) */

/* The ring holds three frames and the game thread records ahead of the GPU
 * (the render and submit threads), so by the time a loss is seen the ring
 * can hold only frames newer than the lost one: v0.11.3's reporter lost
 * frame 129 and the dump held 132 and 131.  A frame the GPU may not have
 * finished when the ring reuses its slot is therefore copied to memory first
 * (rd__loss_keep_recycle, the game thread, before the slot is reset), as an
 * ordinary dump in dumpFrame's reads-only mode (the GPU's stalled work not
 * waited for), and freed again once the GPU has moved two frames past it.
 * A frame no picture of which was handed to a replay (rd__frame_sent: with
 * Frame rate Original, a picture the gate left out) is never copied: it
 * was never on the GPU (counted, "not copied: never handed to the GPU").
 *
 * Only while a slot wait has stalled (rd_loss_pick.h rd_loss_keep_stalled:
 * a wait in progress blocked 100 ms or more, RhiGpuProgress.waitingNs; no
 * driver call is made for it), and with the head's time known (Vulkan:
 * RhiGpuProgress.headKnown), for a frame queued behind an older open one,
 * only the part of the wait the GPU's current picture has run counts
 * (rd_loss_keep_stalled_head: a wait queued behind the picture before is
 * RD_LOSS_KEEP_NOT_HEAD, each wait counted once, not copied; the frame
 * that is the GPU's current one counts the whole wait, so a hang of it
 * leaves its copy; a picture stuck on the GPU for 100 ms still is): a
 * copy serializes the
 * frame (about 7 MB at 2x; until v0.11.13 it drained the render and submit
 * threads first, the stalled picture's GPU work included), which must not
 * happen in steady play, where a GPU-bound phone still has the recycled
 * frame's submission open (frames in flight) but no wait blocks that long.
 * So the lost frame is held when a stall preceded the loss (issues 179 and
 * 211 stalled first); a loss without one finds no copy and the pick falls
 * back to the frames the ring holds, as before the copies.  The copies are
 * further throttled (rd_loss_keep_decide: at most 4 attempts in any 64
 * recycled frames, every attempt counted; a copy over RD_LOSS_KEEP_BYTES
 * is not made and pauses the attempts for 600 recycled frames).
 *
 * The copy goes into a block the dump worker made (rd_loss_keep_block.h:
 * asked for after the run's first copy, sized from the last, given back
 * under the free-memory floor), else the frame is measured and ONE
 * allocation of its size made here (dumpFrameMemMax); no block is grown on
 * the game thread (issue 179's v0.11.14 log: 27-49 ms a copy).  One line
 * every 10 s with anything to say (keepLine): the copies, their mean and
 * longest times, how many went into a worker's block, the frames not sent
 * and the waits not at the head.
 * The memory: at most RD_LOSS_KEEP_SLOTS copies of at most
 * RD_LOSS_KEEP_BYTES and one block not used yet (80 MiB at the worst).
 * Nothing is kept on a backend that does not track its submissions
 * (Direct3D 12 and 11, OpenGL).
 *
 * The loss dump reads the copies from another thread (the watchdog's,
 * while the main thread may be blocked inside a copy): s_keepStop,
 * set by the loss dump (rd_loss_plan) and by the recycle itself once the
 * device is lost, makes every later recycle return at once, and the loss
 * dump waits up to RD_LOSS_KEEP_WAIT_MS for a recycle in progress
 * (s_keepBusy) to finish before it reads them; past that it leaves the
 * copies alone (writes from the ring only) and says so. */
#define RD_LOSS_KEEP_SLOTS 4
#define RD_LOSS_KEEP_BYTES RD_KEEP_BLOCK_MAX
#define RD_LOSS_KEEP_WAIT_MS 3000.0
#define RD_LOSS_KEEP_LINE_MS 10000.0

static struct {
    uint32_t frame[RD_LOSS_KEEP_SLOTS];
    void *buf[RD_LOSS_KEEP_SLOTS];
    size_t len[RD_LOSS_KEEP_SLOTS];
    size_t cap[RD_LOSS_KEEP_SLOTS]; /* the allocation's bytes: a worker's block, else len */
    uint64_t seen, taken, big, failed, throttled, freed;
    uint64_t notSent; /* RD_LOSS_KEEP_NOT_SENT: not copied, never handed to the GPU */
    uint64_t
        notHead; /* RD_LOSS_KEEP_NOT_HEAD waits (each once): queued behind the picture before */
    uint64_t notHeadWait; /* the last of them (RhiGpuProgress.waitingFor) */
    size_t maxBytes;
    RdLossThrottle throttle;
    RdKeepBlock blk; /* the worker's block (rd_loss_keep_block.h) */

    struct {
        double startMs, sumMs, maxMs;
        uint32_t copies, into, notSent, notHead;
    } win; /* the 10 s line's (keepLine) */
} s_keep;

static int s_keepStop, s_keepBusy;       /* __atomic: the loss dump's flag, a recycle at work */
static bool s_keepGone;                  /* the loss dump did not wait: the copies left alone */
static const RdLossKeepHost *s_keepHost; /* __atomic: rd_loss_keep_set_host */

/* the bytes the copies' allocations and the block not used yet hold, for
   the window's memory line (another thread: __atomic; rd_vu_rec_early.h
   rd_loss_keep_held_bytes) */
static uint64_t s_keepHeld;

uint64_t rd_loss_keep_held_bytes(void)
{
    return __atomic_load_n(&s_keepHeld, __ATOMIC_RELAXED);
}

void rd_loss_keep_set_host(const RdLossKeepHost *host)
{
    __atomic_store_n(&s_keepHost, host, __ATOMIC_RELEASE);
}

static const RdLossKeepHost *keepHost(void)
{
    return __atomic_load_n(&s_keepHost, __ATOMIC_ACQUIRE);
}

static size_t keepBytes(void)
{
    size_t n = 0;

    for (int i = 0; i < RD_LOSS_KEEP_SLOTS; i++) {
        n += s_keep.len[i];
    }
    return n;
}

static void keepHeldNote(void)
{
    uint64_t n = s_keep.blk.block != NULL ? (uint64_t)s_keep.blk.size : 0u;

    for (int i = 0; i < RD_LOSS_KEEP_SLOTS; i++) {
        n += s_keep.cap[i];
    }
    __atomic_store_n(&s_keepHeld, n, __ATOMIC_RELAXED);
}

static void keepFree(int i)
{
    free(s_keep.buf[i]);
    s_keep.buf[i] = NULL;
    s_keep.len[i] = 0;
    s_keep.cap[i] = 0;
    s_keep.frame[i] = 0;
    s_keep.freed++;
    keepHeldNote();
}

/* the worker's block at a recycle (rd_keep_block_tick): taken when made,
   given back under the memory floor, asked for when wanted; a give-back
   and a block the worker could not make logged (the first 8, then every
   100th) */
static void keepBlockTick(void)
{
    const RdLossKeepHost *h = keepHost();
    char why[160];

    if (h == NULL) {
        return;
    }
    const RdKeepBlockEvent ev = rd_keep_block_tick(&s_keep.blk, h, rd__now_ms(), why, sizeof(why));

    keepHeldNote();
    if (ev == RD_KEEP_BLOCK_RELEASED &&
        (s_keep.blk.released <= 8 || s_keep.blk.released % 100 == 0)) {
        rd__log("loss keep: the dump worker's block for the next copy given back (%s): none is "
                "asked for until the memory is above the floor again, a copy meanwhile measures "
                "the frame and allocates it here (%llu given back so far)",
                why[0] ? why : "the memory under the floor",
                (unsigned long long)s_keep.blk.released);
    } else if (ev == RD_KEEP_BLOCK_FAILED &&
               (s_keep.blk.failed <= 8 || s_keep.blk.failed % 100 == 0)) {
        rd__log("loss keep: the dump worker could not make a block of %zu KB for the next copy: "
                "it measures the frame and allocates it here, a block is asked for again after "
                "it (%llu so far)",
                rd_keep_block_want(s_keep.blk.lastLen) >> 10,
                (unsigned long long)s_keep.blk.failed);
    }
}

/* the copy of f into a new slot (s_keepBusy held): into the worker's block
   when one is held, else measured and allocated once here */
static void keepTake(const RdFrame *f, const RhiGpuProgress *p)
{
    const RdLossKeepHost *h = keepHost();
    void *buf = NULL;
    size_t len = 0, cap = 0, bsize = 0;
    bool big = false, into = false;
    uint64_t waitNs = 0;
    const double t0 = rd__now_ms();
    void *blk = rd_keep_block_get(&s_keep.blk, &bsize);

    /* reads-only: the GPU's stalled work and the submit thread's not
       waited for (dumpFrame); rd_begin_frame waited for the reads already,
       so the wait is about nothing */
    if (blk != NULL) {
        const RdDumpInto r = dumpFrameInto(f, blk, bsize, &len, true, &waitNs);

        if (r == RD_DUMP_INTO_OK) {
            buf = blk;
            cap = bsize;
            into = true;
        } else if (r == RD_DUMP_INTO_SMALL) {
            rd_keep_block_small(&s_keep.blk, h, blk); /* the measured allocation below */
        } else {
            h->giveBack(blk);
            s_keep.failed++;
            keepHeldNote();
            return;
        }
    }
    if (buf == NULL) {
        uint64_t w2 = 0;
        const bool ok = dumpFrameMemMax(f, &buf, &len, RD_LOSS_KEEP_BYTES, &big, true, &w2);

        waitNs += w2;
        if (!ok) {
            if (big) {
                s_keep.big++;
                rd_loss_keep_big(&s_keep.throttle, s_keep.seen);
                rd__log("loss keep: frame %u is over the %zu KB a kept copy may be (measured, "
                        "nothing copied): not kept, no copy tried for the next %u recycled "
                        "frames (%llu so far)",
                        f->number, RD_LOSS_KEEP_BYTES >> 10, (unsigned)RD_LOSS_KEEP_BIG_PAUSE,
                        (unsigned long long)s_keep.big);
            } else {
                s_keep.failed++;
            }
            keepHeldNote();
            return;
        }
        cap = len;
    }
    const double waitMs = (double)waitNs / 1e6;
    const double copyMs0 = rd__now_ms() - t0 - waitMs;
    const double copyMs = copyMs0 > 0.0 ? copyMs0 : 0.0;
    const uint32_t slot = rd_loss_keep_slot(s_keep.frame, RD_LOSS_KEEP_SLOTS);

    if (s_keep.buf[slot]) {
        keepFree(slot);
    }
    s_keep.buf[slot] = buf;
    s_keep.len[slot] = len;
    s_keep.cap[slot] = cap;
    s_keep.frame[slot] = f->number;
    s_keep.taken++;
    rd_keep_block_copied(&s_keep.blk, len, into);
    keepHeldNote();
    if (keepBytes() > s_keep.maxBytes) {
        s_keep.maxBytes = keepBytes();
    }
    s_keep.win.copies++;
    s_keep.win.into += into;
    s_keep.win.sumMs += copyMs;
    s_keep.win.maxMs = copyMs > s_keep.win.maxMs ? copyMs : s_keep.win.maxMs;
    if (s_keep.taken <= 8 || s_keep.taken % 100 == 0) {
        char how[64];

        if (into) {
            snprintf(how, sizeof(how), "into the dump worker's block of %zu KB", cap >> 10);
        } else {
            snprintf(how, sizeof(how), "measured and allocated here");
        }
        rd__log("loss keep: frame %u copied to memory, %zu KB, as the GPU had not finished it "
                "when the ring reused its slot and the slot wait had blocked %.0f ms (the "
                "GPU's current picture %.0f ms; the backend's first open submission is frame %u "
                "replay %u, newest tag replay %u frame %u); %u kept (%zu KB), copy %llu of %llu "
                "recycled frames (%llu not copied: never handed to the GPU); copy %.1f ms (%s), "
                "reads wait %.1f ms",
                f->number, len >> 10, (double)p->waitingNs / 1e6,
                (double)rd_loss_keep_counted_ns(p->waitingNs, p->headKnown, p->headNs) / 1e6,
                p->openFrame, p->openReplay, p->replay, p->frame,
                (unsigned)(s_keep.taken - s_keep.freed), keepBytes() >> 10,
                (unsigned long long)s_keep.taken, (unsigned long long)s_keep.seen,
                (unsigned long long)s_keep.notSent, copyMs, how, waitMs);
    }
}

/* the frame left uncopied as no picture of it reached the GPU (the first 8,
   then every 100th) */
static void keepNotSent(const RdFrame *f, const RhiGpuProgress *p)
{
    s_keep.notSent++;
    s_keep.win.notSent++;
    if (s_keep.notSent <= 8 || s_keep.notSent % 100 == 0) {
        rd__log("loss keep: frame %u not copied: the slot wait had blocked %.0f ms and the "
                "backend's first open submission is frame %u (newest tag replay %u frame %u), "
                "but no picture of frame %u was handed to the GPU (a picture left out); %llu "
                "not copied so, %llu copies, of %llu recycled frames",
                f->number, (double)p->waitingNs / 1e6, p->openFrame, p->replay, p->frame, f->number,
                (unsigned long long)s_keep.notSent, (unsigned long long)s_keep.taken,
                (unsigned long long)s_keep.seen);
    }
}

/* the 10 s line, at a recycle once 10 s have passed since the last, when
   the window copied, left a frame not sent or counted a wait not at the
   head (nothing in steady play) */
static void keepLine(void)
{
    const double now = rd__now_ms();

    if (s_keep.win.startMs <= 0.0) {
        s_keep.win.startMs = now;
        return;
    }
    const double span = now - s_keep.win.startMs;

    if (span < RD_LOSS_KEEP_LINE_MS) {
        return;
    }
    if (s_keep.win.copies || s_keep.win.notSent || s_keep.win.notHead) {
        const uint32_t n = s_keep.win.copies;

        rd__log("loss keep: in %.1f s: %u copies (mean %.1f ms, longest %.1f ms; %u into a block "
                "the dump worker made, %u measured and allocated here), %u frames not copied as "
                "never handed to the GPU, %u slot waits of %.0f ms or more not counted as "
                "stalled (the GPU's current picture had run less: the wait was queued behind "
                "the picture before)",
                span / 1000.0, n, n ? s_keep.win.sumMs / n : 0.0, s_keep.win.maxMs, s_keep.win.into,
                n - s_keep.win.into, s_keep.win.notSent, s_keep.win.notHead,
                (double)RD_LOSS_KEEP_STALL_NS / 1e6);
    }
    memset(&s_keep.win, 0, sizeof(s_keep.win));
    s_keep.win.startMs = now;
}

void rd__loss_keep_recycle(const RdFrame *f)
{
    RhiGpuProgress p;

    if (__atomic_load_n(&s_keepStop, __ATOMIC_SEQ_CST)) {
        return; /* a loss dump runs or ran: the copies are its */
    }
    if (rhi_device_lost()) {
        __atomic_store_n(&s_keepStop, 1, __ATOMIC_SEQ_CST);
        return;
    }
    __atomic_store_n(&s_keepBusy, 1, __ATOMIC_SEQ_CST);
    if (__atomic_load_n(&s_keepStop, __ATOMIC_SEQ_CST)) {
        __atomic_store_n(&s_keepBusy, 0, __ATOMIC_SEQ_CST);
        return;
    }
    s_keep.seen++;
    if (rhi_gpu_progress(&p)) {
        keepBlockTick();
        for (int i = 0; i < RD_LOSS_KEEP_SLOTS; i++) {
            if (s_keep.buf[i] && rd_loss_keep_release(s_keep.frame[i], p.openFrame)) {
                keepFree(i);
            }
        }
        bool have = false;

        for (int i = 0; f && i < RD_LOSS_KEEP_SLOTS; i++) {
            have = have || (s_keep.buf[i] && s_keep.frame[i] == f->number);
        }
        if (f && f->closed && f->number != 0 && !have) {
            const bool sent = rd__frame_sent(f);

            switch (rd_loss_keep_decide_head(&s_keep.throttle, s_keep.seen, f->number, sent,
                                             p.openFrame, p.waitingFor, p.waitingNs, p.headKnown,
                                             p.headNs)) {
            case RD_LOSS_KEEP_TAKE:
                keepTake(f, &p);
                break;
            case RD_LOSS_KEEP_NOT_SENT:
                keepNotSent(f, &p);
                break;
            case RD_LOSS_KEEP_NOT_HEAD:
                /* each wait once, however many recycles see it (review K2) */
                if (rd_loss_keep_wait_new(&s_keep.notHeadWait, p.waitingFor)) {
                    s_keep.notHead++;
                    s_keep.win.notHead++;
                }
                break;
            case RD_LOSS_KEEP_THROTTLED:
            case RD_LOSS_KEEP_PAUSED:
                s_keep.throttled++;
                break;
            default:
                break;
            }
        }
        keepLine();
    }
    __atomic_store_n(&s_keepBusy, 0, __ATOMIC_SEQ_CST);
}

bool rd__loss_keep_test_copy(const RdFrame *f, RdLossKeepTestCopy *out)
{
    const RhiGpuProgress p = {0};

    memset(out, 0, sizeof(*out));
    if (f == NULL || __atomic_load_n(&s_keepStop, __ATOMIC_SEQ_CST)) {
        return false;
    }
    __atomic_store_n(&s_keepBusy, 1, __ATOMIC_SEQ_CST);
    keepBlockTick();
    for (int i = 0; i < RD_LOSS_KEEP_SLOTS; i++) {
        if (s_keep.buf[i] && s_keep.frame[i] == f->number) {
            keepFree(i);
        }
    }
    const uint64_t used = s_keep.blk.used, taken = s_keep.taken;

    keepTake(f, &p);
    for (int i = 0; s_keep.taken > taken && i < RD_LOSS_KEEP_SLOTS; i++) {
        if (s_keep.buf[i] && s_keep.frame[i] == f->number) {
            out->bytes = s_keep.buf[i];
            out->len = s_keep.len[i];
            out->cap = s_keep.cap[i];
        }
    }
    out->intoBlock = s_keep.blk.used > used;
    out->asks = s_keep.blk.asks;
    out->made = s_keep.blk.made;
    out->used = s_keep.blk.used;
    out->small = s_keep.blk.small;
    out->released = s_keep.blk.released;
    out->held = rd_loss_keep_held_bytes();
    __atomic_store_n(&s_keepBusy, 0, __ATOMIC_SEQ_CST);
    return out->bytes != NULL;
}

void rd__loss_keep_test_tick(void)
{
    keepBlockTick();
}

void rd__loss_keep_shutdown(void)
{
    /* (a recycle still at work keeps its copies: a leak at the end of a lost
       run, never a free under it) */
    if (!__atomic_load_n(&s_keepBusy, __ATOMIC_SEQ_CST)) {
        for (int i = 0; i < RD_LOSS_KEEP_SLOTS; i++) {
            if (s_keep.buf[i]) {
                keepFree(i);
            }
        }
        rd_keep_block_end(&s_keep.blk, keepHost());
        keepHeldNote();
        s_keepGone = false;
        __atomic_store_n(&s_keepStop, 0, __ATOMIC_SEQ_CST);
    }
}

#ifdef _WIN32
__declspec(dllimport) void __stdcall Sleep(unsigned long ms);
#endif

/* the loss dump's side (rd_loss_plan): no recycle after this one, and the
 * one in progress, if any, waited for; false when it did not finish in
 * time (the copies are then left alone) */
static bool keepStopWait(void)
{
    __atomic_store_n(&s_keepStop, 1, __ATOMIC_SEQ_CST);
    if (s_keepGone) {
        return false;
    }
    const double t0 = rd__now_ms();

    while (__atomic_load_n(&s_keepBusy, __ATOMIC_SEQ_CST)) {
        if (rd__now_ms() - t0 > RD_LOSS_KEEP_WAIT_MS) {
            s_keepGone = true;
            rd__log("loss keep: a copy in progress did not finish in %.0f s (its wait for the "
                    "render thread's reads blocks): the copies in memory are not used",
                    RD_LOSS_KEEP_WAIT_MS / 1000.0);
            return false;
        }
#ifdef _WIN32
        Sleep(1);
#else
        const struct timespec ts = {0, 1000000L};
        nanosleep(&ts, NULL);
#endif
    }
    return true;
}

/* the closed frame numbered `number` in any ring slot */
static const RdFrame *ringFrame(uint32_t number)
{
    for (int i = 0; number && i < RD_FRAME_RING; i++) {
        const RdFrame *f = &g_rd.frames[i];

        if (f->closed && f->number == number) {
            return f;
        }
    }
    return NULL;
}

static int keepSlotOf(uint32_t number)
{
    for (int i = 0; number && !s_keepGone && i < RD_LOSS_KEEP_SLOTS; i++) {
        if (s_keep.buf[i] && s_keep.frame[i] == number) {
            return i;
        }
    }
    return -1;
}

/* the frames held (ring slots that are closed and kept copies), ascending
 * without repeats; the count */
static uint32_t heldFrames(uint32_t *out, uint32_t cap)
{
    uint32_t n = 0;

    for (int pass = 0; pass < 2; pass++) {
        const int count = pass == 0 ? RD_FRAME_RING : RD_LOSS_KEEP_SLOTS;

        for (int i = 0; i < count; i++) {
            const uint32_t num = pass == 0 ? (g_rd.frames[i].closed ? g_rd.frames[i].number : 0u)
                                           : (s_keep.buf[i] && !s_keepGone ? s_keep.frame[i] : 0u);
            bool have = num == 0;

            for (uint32_t k = 0; k < n && !have; k++) {
                have = out[k] == num;
            }
            if (!have && n < cap) {
                uint32_t k = n++;

                while (k > 0 && out[k - 1] > num) {
                    out[k] = out[k - 1];
                    k--;
                }
                out[k] = num;
            }
        }
    }
    return n;
}

void rd_loss_plan(RdLossPlan *plan)
{
    uint32_t held[RD_FRAME_RING + RD_LOSS_KEEP_SLOTS], replayed[RD_PASSRING_REPLAYS];
    uint32_t nr = 0;
    RhiGpuProgress p;
    RdLossInput in = {0};
    RdLossChoice c;

    memset(plan, 0, sizeof(*plan));
    plan->copiesUnused = !keepStopWait();
    if (rhi_gpu_progress(&p)) {
        in.waitReplay = p.lostReplay;
        in.waitFrame = p.lostFrame;
        in.openReplay = p.openReplay;
        in.openFrame = p.openFrame;
        in.newestReplay = p.replay;
        in.newestFrame = p.frame;
    }
    for (uint32_t i = 0; i < rd_passring_replay_count() && nr < RD_PASSRING_REPLAYS; i++) {
        const uint32_t fr = rd_passring_replay_get(i)->frame;

        if (nr == 0 || replayed[nr - 1] != fr) {
            replayed[nr++] = fr;
        }
    }
    in.replayed = replayed;
    in.replayedCount = nr;
    if (rd_passring_replay_count() > 0) {
        const RdPassReplay *last = rd_passring_replay_get(rd_passring_replay_count() - 1);

        in.ringReplay = last->replay;
        in.ringFrame = last->frame;
    }
    in.held = held;
    in.heldCount = heldFrames(held, sizeof(held) / sizeof(held[0]));
    rd_loss_choose(&in, &c);
    plan->how = (int)c.how;
    plan->replay = c.replay;
    plan->frame = c.frame;
    plan->before = c.before;
    plan->frameHeld = c.frameHeld;
    plan->beforeHeld = c.beforeHeld;
    plan->writeFrame = c.writeFrame;
    plan->writeBefore = c.writeBefore;
    plan->waitFrame = in.waitFrame;
    plan->openFrame = in.openFrame;
    plan->newestFrame = in.newestFrame;
    plan->newestReplay = in.newestReplay;
    plan->heldCount = in.heldCount;
    plan->heldOldest = in.heldCount ? held[0] : 0;
    plan->heldNewest = in.heldCount ? held[in.heldCount - 1] : 0;
    if (!s_keepGone) {
        /* (with a recycle still at work the counts are not read: it may be
           changing them) */
        for (int i = 0; i < RD_LOSS_KEEP_SLOTS; i++) {
            plan->copies += s_keep.buf[i] != NULL;
        }
        plan->copyKB = (uint32_t)(keepBytes() >> 10);
        plan->copiesTaken = s_keep.taken;
        plan->copiesSeen = s_keep.seen;
        plan->copiesBig = s_keep.big;
        plan->copiesFailed = s_keep.failed;
        plan->copiesThrottled = s_keep.throttled;
        plan->copyMaxKB = (uint32_t)(s_keep.maxBytes >> 10);
    }
    plan->writeFromCopy = c.writeFrame != 0 && !ringFrame(c.writeFrame);
    plan->writeBeforeFromCopy = c.writeBefore != 0 && !ringFrame(c.writeBefore);
}

/* how the lost frame was found, in words (a switch: adjacent string
 * literals in an array initializer are -Werror=string-concatenation under
 * the Android clang) */
static const char *lossHowText(int how)
{
    switch (how) {
    case RD_LOSS_HOW_WAIT:
        return "the submission whose wait failed";
    case RD_LOSS_HOW_OPEN:
        return "the first submission the GPU was not seen to finish";
    case RD_LOSS_HOW_NEXT:
        return "a picture recorded after the newest numbered submission, whose submit failed (it "
               "has no number)";
    case RD_LOSS_HOW_SIDE:
        return "a submit that failed outside a picture (a capture, a readback or a check): the "
               "newest numbered picture is the frame";
    case RD_LOSS_HOW_NEWEST:
        return "the newest frame held (the backend names no submission)";
    default:
        return "nothing is known";
    }
}

void rd_loss_plan_text(const RdLossPlan *p, char *out, size_t size)
{
    char held[160] = "";

    if (p->frame == 0) {
        snprintf(out, size,
                 "no lost frame could be named (the backend names no submission and "
                 "the renderer holds %u frame%s)",
                 p->heldCount, p->heldCount == 1 ? "" : "s");
        return;
    }
    if (p->heldCount > 0) {
        snprintf(held, sizeof(held),
                 "; held now: frames %u..%u (%u, %u of them copies in memory, "
                 "%u KB)",
                 p->heldOldest, p->heldNewest, p->heldCount, p->copies, p->copyKB);
    }
    snprintf(out, size,
             "the lost submission is replay %u, frame %u (%s; wait failed on frame %u, first open "
             "frame %u, newest numbered frame %u); the frame before it is %u%s%s",
             p->replay, p->frame, lossHowText(p->how), p->waitFrame, p->openFrame, p->newestFrame,
             p->before, p->frameHeld ? "" : "; frame is NOT held any more", held);
}

bool rd_dump_loss_frame(uint32_t number, const char *path, uint32_t *dumped, bool *fromCopy)
{
    const RdFrame *f = ringFrame(number);
    const int slot = f ? -1 : keepSlotOf(number);
    bool ok = false;

    if (dumped) {
        *dumped = 0;
    }
    if (fromCopy) {
        *fromCopy = slot >= 0;
    }
    if (f && path) {
        ok = rd__dump_frame(f, path);
    } else if (slot >= 0 && path) {
        FILE *fp = ico_fopen(path, "wb");

        ok = fp != NULL && fwrite(s_keep.buf[slot], 1, s_keep.len[slot], fp) == s_keep.len[slot];
        if (fp != NULL) {
            ok = fclose(fp) == 0 && ok;
        }
        if (!ok) {
            rd__log("dump: write to %s failed", path);
        }
    }
    if (ok && dumped) {
        *dumped = number;
    }
    return ok;
}

/* ------------------------------------------------------- loss bisect */

bool rd_dump_frame_size(const char *path, uint32_t *gsW, uint32_t *gsH, float *aspect)
{
    RdDumpInfo info;
    if (!path || !rd__dump_peek(path, &info) || !info.gsW || !info.gsH || info.gsW > 4096 ||
        info.gsH > 4096) {
        return false;
    }
    *gsW = info.gsW;
    *gsH = info.gsH;
    *aspect = info.aspect;
    return true;
}

/* the pass ring's entry with sequence number seq (the replay just made),
 * NULL when the ring has moved past it */
static const RdPassRec *ringEntry(uint64_t seq)
{
    const uint32_t n = rd_passring_count();
    for (uint32_t i = n; seq && i-- > 0;) {
        const RdPassRec *e = rd_passring_get(i);
        if (e->seq == seq) {
            return e;
        }
        if (e->seq < seq) {
            break;
        }
    }
    return NULL;
}

/* the bisect's replays that only name the frame's pipelines, at most */
#define RD_BISECT_GATHER_ROUNDS 4

/* The frame's pipelines first, as the start-up set makes its own: a
 * replay with nothing drawn that only names the keys it finds no pipeline
 * for, then those compiled on worker threads (rd_loss_bisect,
 * rd_loss_bisect_step).  false when the progress function stopped it
 * (line says so). */
static bool bisectPipelines(RdFrame *f, char *line, size_t size)
{
    rd__replay_set_window(UINT32_MAX, 0);
    for (int round = 0; round < RD_BISECT_GATHER_ROUNDS && !rhi_device_lost(); round++) {
        bool stopped = false;
        rd__pipeline_gather(true);
        (void)rd__replay_frame(f, (int)f->keep, false);
        rd__pipeline_gather(false);
        rhi_wait_idle();
        if (rhi_device_lost() || rd__pipeline_create_gathered(&stopped) == 0) {
            break;
        }
        if (stopped) {
            snprintf(line, size,
                     "stopped while creating the frame's pipelines (the game is "
                     "closing)");
            rd__replay_set_window(0, 0);
            return false;
        }
    }
    return true;
}

void rd_loss_bisect_step(const char *path, uint32_t pass, uint32_t drawFirst, uint32_t drawLast,
                         int filter, uint32_t arg, RdLossStep *out)
{
    memset(out, 0, sizeof(*out));
    const double t0 = rd__now_ms();
    if (!g_rd.inited || !g_rd.hasDevice || rhi_device_lost()) {
        snprintf(out->line, sizeof(out->line), "the renderer has no device");
        return;
    }
    RdFrame f;
    if (!path || !rd__load_frame(path, &f)) {
        snprintf(out->line, sizeof(out->line), "the dump %s could not be read",
                 path ? path : "(none)");
        return;
    }
    RdReplayWindowStats st;
    if (!bisectPipelines(&f, out->line, sizeof(out->line))) {
        rd__frame_free(&f);
        out->ms = rd__now_ms() - t0;
        return;
    }
    /* the window: passes 1 .. pass - 1 whole, pass `pass`'s draws
     * drawFirst .. drawLast through the filter */
    rd__replay_set_window_draws(1, pass ? pass : 1u, drawFirst, drawLast, filter, arg);
    if (!rhi_device_lost()) {
        (void)rd__replay_frame(&f, (int)f.keep, false);
        rhi_wait_idle();
    }
    rd__replay_window_stats(&st);
    rd__replay_window_note(&out->note);
    out->passes = st.passes;
    out->draws = st.lastDraws;
    out->drawn = st.drawn;
    out->result = rhi_device_lost() ? RD_BISECT_LOST : RD_BISECT_CLEAN;
    rd__replay_set_window(0, 0);
    rd__frame_free(&f);
    out->ms = rd__now_ms() - t0;
}

void rd_loss_bisect(const char *path, RdLossBisect *out)
{
    memset(out, 0, sizeof(*out));
    const double t0 = rd__now_ms();
    if (!g_rd.inited || !g_rd.hasDevice || rhi_device_lost()) {
        snprintf(out->line, sizeof(out->line), "the renderer has no device");
        return;
    }
    RdFrame f;
    if (!path || !rd__load_frame(path, &f)) {
        snprintf(out->line, sizeof(out->line), "the dump %s could not be read",
                 path ? path : "(none)");
        return;
    }
    out->frame = f.number;
    RdReplayWindowStats st;
    /* the frame's pipelines first, as the start-up set makes its own: a
     * replay with nothing drawn that only names the keys it finds no
     * pipeline for (rd__pipeline_gather), then those keys compiled on
     * worker threads with the progress function (the window's start-up
     * screen and event pump), not one by one on this thread.  Again while
     * a replay names new keys (one a draw asks for only once another was
     * made: the second pass of a fallback pair), at most
     * RD_BISECT_GATHER_ROUNDS times; what is left is made as the replays
     * below need it (bisectPipelines) */
    if (!bisectPipelines(&f, out->line, sizeof(out->line))) {
        rd__frame_free(&f);
        out->ms = rd__now_ms() - t0;
        return;
    }
    /* the passes counted, nothing drawn: their clears and layout changes
     * run, and every pipeline the frame binds is made (any the rounds
     * above left) */
    if (!rhi_device_lost()) {
        (void)rd__replay_frame(&f, (int)f.keep, false);
        rhi_wait_idle();
    }
    out->replays = 1; /* the count (the rounds above are not the bisect's) */
    rd__replay_window_stats(&st);
    out->passes = st.passes;
    if (rhi_device_lost()) {
        out->result = RD_BISECT_LOST;
        snprintf(out->line, sizeof(out->line),
                 "the frame's %u passes with no draw recorded (their clears and layout changes "
                 "only)",
                 (unsigned)st.passes);
    }
    for (uint32_t k = 1; out->result == RD_BISECT_NOT_RUN && k <= out->passes; k++) {
        /* passes 1..k, the walk stopped where pass k + 1 begins */
        rd__replay_set_window(1, k);
        (void)rd__replay_frame(&f, (int)f.keep, false);
        rhi_wait_idle();
        out->replays++;
        rd__replay_window_stats(&st);
        if (!rhi_device_lost()) {
            continue;
        }
        out->result = RD_BISECT_LOST;
        out->pass = k;
        out->draws = st.lastDraws;
        const RdPassRec *e = ringEntry(st.lastSeq);
        if (e) {
            rd_passring_format_bisect(e, k, out->passes, st.lastDraws, rd_perf_post_name, out->line,
                                      sizeof(out->line));
        } else {
            snprintf(out->line, sizeof(out->line), "pass %u of %u (not in the pass ring)",
                     (unsigned)k, (unsigned)out->passes);
        }
        const RdPassRec *nx = ringEntry(st.nextSeq);
        if (nx) {
            rd_passring_format_bisect(nx, k + 1, out->passes, 0, rd_perf_post_name, out->next,
                                      sizeof(out->next));
        }
    }
    if (out->result == RD_BISECT_NOT_RUN) {
        out->result = RD_BISECT_CLEAN;
    }
    rd__replay_set_window(0, 0);
    /* the frame's lists, payload and temporary targets; its textures and
     * meshes stay in this renderer until its shutdown */
    rd__frame_free(&f);
    out->ms = rd__now_ms() - t0;
}

/* The overlap step (rd.h rd_loss_overlap): the two frames replayed
 * alternately with no wait for the GPU between them */
void rd_loss_overlap(const char *lostPath, const char *beforePath, uint32_t rounds,
                     RdLossOverlap *out)
{
    memset(out, 0, sizeof(*out));
    const double t0 = rd__now_ms();
    RdFrame lost, before;
    bool haveBefore = false;

    if (!g_rd.inited || !g_rd.hasDevice || rhi_device_lost()) {
        snprintf(out->line, sizeof(out->line), "the renderer has no device");
        return;
    }
    if (!lostPath || !rd__load_frame(lostPath, &lost)) {
        snprintf(out->line, sizeof(out->line), "the dump %s could not be read",
                 lostPath ? lostPath : "(none)");
        return;
    }
    if (beforePath && beforePath[0] != '\0') {
        haveBefore = rd__load_frame(beforePath, &before);
    }
    out->lostFrame = lost.number;
    out->beforeFrame = haveBefore ? before.number : 0;
    out->rounds = rounds ? rounds : 1u;
    /* each frame's pipelines first, as the first level makes the lost
     * frame's (the replays below then record and submit only) */
    bool ok = bisectPipelines(&lost, out->line, sizeof(out->line)) &&
              (!haveBefore || bisectPipelines(&before, out->line, sizeof(out->line)));

    rd__replay_set_window(0, 0);
    for (uint32_t r = 0; ok && r < out->rounds && !rhi_device_lost(); r++) {
        for (int k = 0; k < (haveBefore ? 2 : 1) && !rhi_device_lost(); k++) {
            RdFrame *f = haveBefore && k == 0 ? &before : &lost;

            (void)rd__replay_frame(f, (int)f->keep, false);
            out->replays++;
        }
    }
    if (ok) {
        const bool lostBeforeWait = rhi_device_lost();

        out->lostAt = lostBeforeWait ? out->replays : 0;
        if (!lostBeforeWait) {
            rhi_wait_idle();
        }
        out->result = rhi_device_lost() ? RD_BISECT_LOST : RD_BISECT_CLEAN;
    } else {
        out->result = RD_BISECT_NOT_RUN;
    }
    if (haveBefore) {
        rd__frame_free(&before);
    }
    rd__frame_free(&lost);
    out->ms = rd__now_ms() - t0;
}
