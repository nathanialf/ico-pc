/* rd_sheet_fold_check.c: the sheet fold's start-up self-test
 * (RD_CHECK_SHEET_FOLD; rd_sheet_fold_draw.h says what the unit does).
 *
 * A frame on SCENE: its clear (colour 20 30 40 80, depth 0) and a flat
 * sprite over its left quarter at the largest Z (written); in list 4 the
 * fog reading SCENE's depth (where the device reads it in place, the boat's
 * form: list 5's run in the fog's read-only pass); in list 5 ten prelit
 * sheets over the whole target (each a quad of two triangles a little larger
 * than the target, Z write off, GEQUAL against the depth), drawn as Cs FIX +
 * Cd at FIX 2 to 20 (the sum mostly under 255, so a layer's difference is
 * not hidden by the clamp) of one 8 x 8 texture (a run has one) with a ramp
 * in each channel, vertex colours that differ at every corner (the planes
 * interpolated, each layer's own), the textures' UVs shifted a little per
 * sheet and the odd sheets' repeated hundreds of times (minified: the levels
 * the device's filter setting generates read, trilinear or anisotropic, as
 * the members' own taps read them); then in list 7 cleanUpFB's first sprite
 * (SCENE's alpha written whole).  Drawn layer by layer (the unit off),
 * folded (on), and layer by layer again.  Passed where the two draws without
 * agree byte for byte, every colour byte with the fold lies within 2 levels
 * of without, and the fold was drawn; otherwise the unit stays off with the
 * reason in the log.  The passed line names the form the fold took (the
 * fog's read-only pass or one begun for it, the texture's levels, the
 * sampler). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_mesh.h"
#include "rd_nodiscard.h" /* the twins' queue: rd__pipeline_twin_* */
#include "rd_sheet_fold_draw.h"
#include "shader_consts.h"

#define SF_SHEETS 10
#define SF_TEX 8
#define SF_MAKE_ROUNDS 5
#define SF_BUDGET 2u

static float bitsF(uint32_t u)
{
    float f;
    memcpy(&f, &u, 4);
    return f;
}

static void qw4(float *d, float x, float y, float z, float w)
{
    d[0] = x;
    d[1] = y;
    d[2] = z;
    d[3] = w;
}

/* rd_sheet_add_check.c saBlock's VU memory: GS X = 16 x / z + 2048, the same
   for Y; mem[2].xy the UV offset */
static void sfBlock(RdVuBlock *b, float du, float dv)
{
    float (*m)[4] = b->mem;
    memset(b, 0, sizeof(*b));
    qw4(m[0], 0, 0, 0, 1);
    qw4(m[1], 4095, 4095, 0, 16777215);
    qw4(m[2], du, dv, 0, 0);
    qw4(m[3], bitsF(0x8000u), bitsF(0x302EC000u), bitsF(0x512u), 0);
    qw4(m[4], 16, 0, 0, 0);
    qw4(m[5], 0, 16, 0, 0);
    qw4(m[6], 2048, 2048, 3145728, 1);
    qw4(m[7], 0, 0, -3145728, 0);
    for (int i = 0; i < 4; i++) {
        m[12 + i][i] = 1.0f;
        m[24 + i][i] = 1.0f;
    }
    memcpy(m[16], m[4], 4 * sizeof(m[0]));
}

/* texture k: a ramp in each channel, a different one each */
static RdTex sfTexture(int k)
{
    uint8_t px[SF_TEX * SF_TEX * 4];
    for (int y = 0; y < SF_TEX; y++) {
        for (int x = 0; x < SF_TEX; x++) {
            uint8_t *p = px + (y * SF_TEX + x) * 4;
            p[0] = (uint8_t)(40 + 25 * x + 3 * k);
            p[1] = (uint8_t)(220 - 20 * y - 5 * k);
            p[2] = (uint8_t)(90 + 11 * ((x + y + k) % 8));
            p[3] = 128;
        }
    }
    return rd_create_texture_src(SF_TEX, SF_TEX, px, RD_TEXSRC_RGBA32, "rd sheet fold self-test");
}

/* a quad over the target (w x h GS pixels about 2048) and 24 pixels past it,
   its corners' colours apart */
static RdMesh sfMesh(uint32_t w, uint32_t h, int k)
{
    float q[1 + 6 * RD_VU_QW_PRELIT][4];
    static const float kCorner[6][2] = {{-1, -1}, {1, -1}, {-1, 1}, {1, -1}, {1, 1}, {-1, 1}};
    qw4(q[0], bitsF(0x8000u | 6u), bitsF(0x30064000u), bitsF(0x512u), 0);
    uint32_t at = 1;
    const float hx = (float)w * 0.5f + 24.0f, hy = (float)h * 0.5f + 24.0f;
    for (int v = 0; v < 6; v++) {
        const float gx = 2048.0f + hx * kCorner[v][0], gy = 2048.0f + hy * kCorner[v][1];
        const float z = 2.0f;
        qw4(q[at++], (gx - 2048.0f) * z / 16.0f, (gy - 2048.0f) * z / 16.0f, z, 1.0f);
        /* the odd sheets' UVs repeat the texture hundreds of times across
           the target: minified, so the Enhanced filter's generated chain is
           read at a level above 0, trilinear or anisotropic as the device's
           filter setting has it */
        const bool min = (k & 1) != 0;
        const float su = min ? 200.0f + 100.0f * (float)k : 1.0f;
        const float sv = min ? 100.0f + 60.0f * (float)k : 1.0f;
        qw4(q[at++], kCorner[v][0] > 0.0f ? su : 0.0f, kCorner[v][1] > 0.0f ? sv : 0.0f, 1.0f,
            v % 3 == 0 ? 0.0f : 1.0f);
        const float c0 = kCorner[v][0] > 0.0f ? 128.0f : 60.0f + 4.0f * (float)k;
        const float c1 = kCorner[v][1] > 0.0f ? 100.0f : 128.0f;
        qw4(q[at++], c0, c1, 90.0f + 3.0f * (float)k, 127.0f);
    }
    const RdVuBatchDesc batch = {0, 0, 0};
    const RdVuMeshDesc d = {(const float (*)[4])q,
                            at,
                            RD_VU_QW_PRELIT,
                            1,
                            &batch,
                            0,
                            "rd sheet fold self-test",
                            NULL,
                            0,
                            0};
    return rd_create_vu_mesh(&d);
}

static bool sfSheet(RdFrame *f, RdTex tex, RdMesh mesh, int k)
{
    RdCmd *b = rd__st_push(f, 5, RDC_BLEND);
    if (!b) {
        return false;
    }
    b->b[0] = RD_BLEND_CS_FIX_ADD_CD;
    b->b[1] = (uint8_t)(2 + 2 * k); /* FIX 2 .. 20 */
    b->b[2] = 1;
    if (!rd__st_push1(f, 5, RDC_ABE, 1) || !rd__st_push1(f, 5, RDC_ZWRITE, RD_ZWRITE_OFF) ||
        !rd__st_push1(f, 5, RDC_FBA, 0) || !rd__st_push1(f, 5, RDC_PABE, 0) ||
        !rd__st_test(f, 5, RD_TEST_Z_GEQUAL)) {
        return false;
    }
    RdCmd *c = rd__st_push(f, 5, RDC_TEXTURE);
    if (!c) {
        return false;
    }
    c->u[0] = tex.id;
    c->b[0] = RD_TEXFN_MODULATE;
    c->b[1] = RD_TCC_RGBA;
    c = rd__st_push(f, 5, RDC_FILTER);
    if (!c) {
        return false;
    }
    c->b[0] = RD_FILTER_LINEAR;
    c->b[1] = RD_FILTER_LINEAR;
    c->u[0] = 0;
    c = rd__st_push(f, 5, RDC_WRAP);
    if (!c) {
        return false;
    }
    c->b[0] = RD_WRAP_REPEAT;
    c->b[1] = RD_WRAP_REPEAT;
    uint8_t buf[sizeof(RdVuPayload) + sizeof(RdVuBlock)];
    RdVuPayload p;
    RdVuBlock vu;
    memset(&p, 0, sizeof(p));
    p.code = 34;
    p.clip = RD_VU_CLIP_NONE;
    p.prog = RD_PROG_PRELIT;
    p.batchCount = 1;
    p.qwPerVertex = RD_VU_QW_PRELIT;
    sfBlock(&vu, 0.013f * (float)k, -0.021f * (float)k);
    memcpy(buf, &p, sizeof(p));
    memcpy(buf + sizeof(p), &vu, sizeof(vu));
    const uint32_t off = rd__frame_payload(f, buf, (uint32_t)sizeof(buf));
    c = rd__st_push(f, 5, RDC_MESH);
    if (!c) {
        return false;
    }
    c->b[0] = p.prog;
    c->b[1] = p.code;
    c->b[2] = p.clip;
    c->u[0] = mesh.id;
    c->u[1] = off;
    c->u[2] = (uint32_t)sizeof(buf);
    c->keyLo = 1u + (uint32_t)k;
    return true;
}

/* cleanUpFB's first sprite: SCENE's alpha written whole (rd_sheet_add_check.c's) */
static bool sfOverwrite(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h)
{
    bool ok = rd__st_target(f, 7, scene, w, h) && rd__st_push(f, 7, RDC_COLORMASK) != NULL &&
              rd__st_test(f, 7, RD_TEST_Z_ALWAYS) &&
              rd__st_push1(f, 7, RDC_ZWRITE, RD_ZWRITE_OFF) && rd__st_push1(f, 7, RDC_PABE, 0);
    RdCmd *c = ok ? rd__st_push(f, 7, RDC_ALPHA) : NULL;
    if (c) {
        c->b[0] = RD_BLEND_CS_AS_ADD_CD;
        c->b[1] = 0;
    }
    ok = c && rd__st_push(f, 7, RDC_TEXTURE_OFF) && rd__st_push1(f, 7, RDC_ABE, 1) &&
         rd__st_push1(f, 7, RDC_SHADE, 0);
    RdPostRec p;
    memset(&p, 0, sizeof(p));
    p.exactInt = 1;
    p.rect[0] = (float)(0x8000 - (int32_t)w * 8);
    p.rect[1] = (float)(0x8000 - (int32_t)h * 8);
    p.rect[2] = (float)(0x8000 + (int32_t)w * 8);
    p.rect[3] = (float)(0x8000 + (int32_t)h * 8);
    p.scalar[0] = 1024.0f;
    p.scalar[1] = 1024.0f;
    p.scalar[2] = 1.0f;
    p.lutOffset = ~0u;
    c = ok ? rd__st_push(f, 7, RDC_POST_STUB) : NULL;
    if (c) {
        c->b[0] = RD_POST_FLARE;
        c->u[1] = rd__frame_payload(f, &p, (uint32_t)sizeof(p));
        c->u[2] = (uint32_t)sizeof(p);
    }
    return c != NULL;
}

/* list 0 after the clear: a flat sprite over the target's left quarter at
   the largest Z, written (the sheets' GEQUAL fails there: the fold's depth
   test read), so SCENE's pass holds a draw before the fog (the clear its
   load, not the fog's) */
static bool sfDepthBlock(RdFrame *f, uint32_t w, uint32_t h)
{
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    for (int k = 0; k < 2; k++) {
        v[k].x = (int32_t)(2048 - w / 2 + (k ? w / 4 : 0)) * 16;
        v[k].y = (int32_t)(2048 - h / 2 + (k ? h : 0)) * 16;
        v[k].z = 0xFFFFFFu;
        v[k].q = 1.0f;
        v[k].rgba[0] = 90;
        v[k].rgba[1] = 60;
        v[k].rgba[2] = 30;
        v[k].rgba[3] = 0x80;
    }
    if (!rd__st_push(f, 0, RDC_TEXTURE_OFF) || !rd__st_push1(f, 0, RDC_ABE, 0) ||
        !rd__st_test(f, 0, RD_TEST_Z_ALWAYS) || !rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_ON) ||
        !rd__st_push1(f, 0, RDC_FBA, 0) || !rd__st_push1(f, 0, RDC_SHADE, 0)) {
        return false;
    }
    RdCmd *c = rd__st_push(f, 0, RDC_SCREEN);
    if (c) {
        c->b[0] = RD_PRIM_SPRITES;
        c->b[1] = RD_SPACE_FULLFRAME;
        c->u[0] = rd__frame_payload(f, v, (uint32_t)sizeof(v));
        c->u[1] = 2;
    }
    return c != NULL;
}

/* list 4: the fog over SCENE, reading its depth (rd_fog_early.c
   feBuildFrame's): on a device that reads it in place, list 5's run follows
   in the fog's read-only pass, the form the boat's run takes */
static bool sfFog(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h)
{
    const RdTex depthView = rd_target_texture((RdTarget){scene}, RD_VIEW_DEPTH);
    bool ok = depthView.id && rd__st_target(f, 4, scene, w, h) && rd__st_push1(f, 4, RDC_PABE, 0);
    RdCmd *c = ok ? rd__st_push(f, 4, RDC_ALPHA) : NULL;
    if (c) {
        c->b[0] = RD_BLEND_LERP_AS;
        c->b[1] = 128;
    }
    c = c ? rd__st_push(f, 4, RDC_TEXTURE) : NULL;
    if (c) {
        c->u[0] = depthView.id;
        c->b[0] = RD_TEXFN_MODULATE;
        c->b[1] = RD_TCC_RGBA;
    }
    ok = c && rd__st_push1(f, 4, RDC_ZWRITE, RD_ZWRITE_OFF) && rd__st_test(f, 4, RD_TEST_Z_GEQUAL);
    c = ok ? rd__st_push(f, 4, RDC_FILTER) : NULL;
    if (c) {
        c->b[0] = RD_FILTER_NEAREST;
        c->b[1] = RD_FILTER_NEAREST;
    }
    ok = c && rd__st_push1(f, 4, RDC_ABE, 1) && rd__st_push1(f, 4, RDC_SHADE, 0);
    uint8_t lut[256 * 4];
    for (int i = 0; i < 256; i++) {
        lut[i * 4 + 0] = (uint8_t)(i * 3);
        lut[i * 4 + 1] = (uint8_t)(200 - i / 2);
        lut[i * 4 + 2] = (uint8_t)(i * 11);
        lut[i * 4 + 3] = (uint8_t)(0x20 + (i & 0x1F));
    }
    RdPostRec p;
    memset(&p, 0, sizeof(p));
    p.rgba[0] = p.rgba[1] = p.rgba[2] = p.rgba[3] = 0x80;
    p.z = 0xFFFFFF;
    p.rect[0] = (float)(0x8000 - (int32_t)w * 8);
    p.rect[1] = (float)(0x8000 - (int32_t)h * 8);
    p.rect[2] = (float)(0x8000 + (int32_t)w * 8);
    p.rect[3] = (float)(0x8000 + (int32_t)h * 8);
    p.uv[0] = 8.0f;
    p.uv[1] = 8.0f;
    p.uv[2] = (float)(8 + w * 16);
    p.uv[3] = (float)(8 + h * 16);
    p.lutOffset = ok ? rd__frame_payload(f, lut, sizeof(lut)) : ~0u;
    c = ok ? rd__st_push(f, 4, RDC_POST_STUB) : NULL;
    if (c) {
        c->b[0] = RD_POST_FOG;
        c->u[1] = rd__frame_payload(f, &p, (uint32_t)sizeof(p));
        c->u[2] = (uint32_t)sizeof(p);
    }
    return c != NULL && rd__st_target(f, 5, scene, w, h);
}

static bool sfFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h, const RdMesh *mesh,
                    const RdTex *tex)
{
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    bool ok = rd__st_target(f, 0, scene, w, h);
    RdCmd *c = ok ? rd__st_push(f, 0, RDC_CLEAR) : NULL;
    if (c) {
        c->u[0] = scene;
        c->b[0] = 0x20;
        c->b[1] = 0x30;
        c->b[2] = 0x40;
        c->b[3] = 0x80;
        c->b[4] = 1;
        c->u[1] = 0;
    }
    ok = ok && c && sfDepthBlock(f, w, h) && rd__st_push1(f, 0, RDC_COLCLAMP, 1) &&
         rd__st_push1(f, 0, RDC_SHADE, 1) && rd__st_push1(f, 0, RDC_TEXA, RD_TEXA_80_80) &&
         sfFog(f, scene, w, h);
    for (int k = 0; k < SF_SHEETS && ok; k++) {
        ok = sfSheet(f, tex[0], mesh[k], k); /* one texture: the run's */
    }
    return ok && sfOverwrite(f, scene, w, h);
}

static bool sfReplayRead(const RdFrame *f, RdTargetRec *t, uint8_t *px, size_t size)
{
    if (!rd__replay_frame(f, 0, false) || rhi_device_lost()) {
        return false;
    }
    return rd__read_rhi_texture(t->color, &t->colorState, t->tw, t->th, px, size) &&
           !rhi_device_lost();
}

/* the frame's pipelines made before the compared replays (rd_sheet_add_check.c's) */
static void sfGatherAll(const RdFrame *f)
{
    rd__replay_set_window(UINT32_MAX, 0);
    rd__pipeline_gather(true);
    (void)rd__replay_frame(f, 0, false);
    rd__pipeline_gather(false);
    rd__replay_set_window(0, 0);
    rhi_wait_idle();
    if (!rhi_device_lost()) {
        bool stopped = false;
        (void)rd__pipeline_create_gathered(&stopped);
    }
    for (int round = 0; round < SF_MAKE_ROUNDS && !rhi_device_lost(); round++) {
        (void)rd__replay_frame(f, 0, false);
        rhi_wait_idle();
        if (rd__pipeline_twin_queued() == 0u) {
            break;
        }
        (void)rd__pipeline_twin_make_all();
    }
}

bool rd__sfd_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || !rd__sfd_held()) {
        return true; /* off, or forced on: nothing to check */
    }
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    RdTargetRec *t = rd__target_rec(scene);
    if (t == NULL || !t->color.id || !t->withDepth || t->format != RHI_FMT_RGBA8_UNORM) {
        rd__sfd_verdict(-1, "not run: no SCENE target with a depth to run it on");
        return true;
    }
    const double t0 = rd__now_ms();
    RdMesh mesh[SF_SHEETS];
    RdTex tex[SF_SHEETS];
    bool made = true;
    for (int k = 0; k < SF_SHEETS; k++) {
        mesh[k] = sfMesh(t->w, t->h, k);
        tex[k] = sfTexture(k);
        made = made && mesh[k].id && tex[k].id;
    }
    const size_t size = (size_t)t->tw * t->th * 4u;
    uint8_t *a = malloc(size), *b = malloc(size), *c = malloc(size);
    static RdFrame f;
    const bool built = made && a && b && c && sfFrame(&f, scene, t->w, t->h, mesh, tex);
    const uint32_t pipeMark = rd__pipeline_mark();
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true;
    bool okA = false, okB = false, okC = false;
    size_t differ = 0, unsteady = 0, first = 0;
    uint32_t worst = 0, folded = 0;
    if (built) {
        rd__fog_timing(true); /* no probe or edge read: the fog as in a game frame */
        rd__sfd_force(1);
        sfGatherAll(&f);
        rd__sfd_force(0);
        okC = sfReplayRead(&f, t, c, size);
        rd__sfd_force(1);
        const uint64_t before = rd__sfd_folded_count();
        okA = okC && sfReplayRead(&f, t, a, size);
        folded = (uint32_t)(rd__sfd_folded_count() - before);
        rd__sfd_force(0);
        okB = okA && sfReplayRead(&f, t, b, size);
        rd__sfd_force(-1);
        rd__fog_timing(false);
        if (okA && okB && okC) {
            for (size_t k = 0; k < size; k++) {
                unsteady += b[k] != c[k];
                if ((k & 3u) == 3u) {
                    continue; /* SCENE's alpha: written whole after the run */
                }
                const uint32_t d = a[k] > b[k] ? (uint32_t)(a[k] - b[k]) : (uint32_t)(b[k] - a[k]);
                if (d != 0u && differ++ == 0u) {
                    first = k / 4u;
                }
                worst = d > worst ? d : worst;
            }
        }
    }
    g_rd.msaaBlocked = wasBlocked;
    rd__pipeline_twin_forget_queued();
    char words[600];
    int verdict = 0;
    if (!built || !okA || !okB || !okC) {
        verdict = -1;
        snprintf(words, sizeof(words), "not run: %s",
                 !built              ? "its frame could not be built"
                 : rhi_device_lost() ? "the device was lost in its replays"
                                     : "a replay or the readback failed");
    } else if (unsteady != 0u) {
        verdict = -1;
        snprintf(words, sizeof(words),
                 "not run: its frame drawn twice layer by layer gave %zu bytes apart (no verdict)",
                 unsteady);
    } else if (folded == 0u) {
        verdict = -1;
        snprintf(words, sizeof(words),
                 "not run: its frame's run was not folded (see the "
                 "sheet fold's refusal line)");
    } else if (worst > SF_BUDGET) {
        snprintf(words, sizeof(words),
                 "failed: %zu colour bytes differ, by up to %u levels (the bound %u), the first at "
                 "texel %zu of %ux%u",
                 differ, worst, SF_BUDGET, first, t->tw, t->th);
    } else {
        verdict = 1;
        bool began = false, lean = false;
        uint32_t levels = 0;
        const char *sampler = "";
        rd__sfd_last_form(&began, &levels, &sampler, &lean);
        snprintf(words, sizeof(words),
                 "passed: %d sheets folded into one draw of the lean form in %s, the run's "
                 "texture of %u levels %s the %s sampler, %zu of %zu colour bytes differ by up "
                 "to %u levels (the bound %u), in %.1f ms",
                 SF_SHEETS,
                 began ? "a read-only depth pass begun for it" : "the fog's read-only depth pass",
                 levels, lean ? "read at each layer's level of" : "through", sampler, differ,
                 size / 4u * 3u, worst, SF_BUDGET, rd__now_ms() - t0);
    }
    rd__frame_free(&f);
    (void)rd__pipeline_forget_since(pipeMark);
    for (int k = 0; k < SF_SHEETS; k++) {
        if (mesh[k].id) {
            rd_destroy_vu_mesh(mesh[k]);
        }
        if (tex[k].id) {
            rd_destroy_texture(tex[k]);
        }
    }
    t->clearPending = 1; /* the next replay starts SCENE from its clear */
    free(a);
    free(b);
    free(c);
    rd__sfd_verdict(verdict, words);
    return verdict != 0;
}
