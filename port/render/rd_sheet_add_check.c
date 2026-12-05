/* rd_sheet_add_check.c: the additive sheets unit's start-up self-test
 * (RD_CHECK_SHEET_ADD; rd_sheet_add.h says what the unit does).
 *
 * A frame on SCENE: its clear (colour 20 30 40 80, depth 0); in list 5
 * prelit band meshes drawn as Cs FIX + Cd at FIX 1 (Z write off, GEQUAL
 * against the clear) of 8 x 8 textures of one grey T (alpha 128) at vertex
 * colour 128 (Cs = T), each band in its own row of the unit's cells:
 *   band 1  T 63:  the term 63/128 of a level (to nearest it adds 0)
 *   band 2  T 191: 191/128 (to nearest 1)
 *   band 3  T 255: 255/128 (to nearest 2)
 *   band 4  T 0 once (bound 0: exact), then T 160 six times (160/128:
 *           bound 1 to nearest, 2 by the ceiling; at least a level each on a
 *           blender that rounds down, so six where all are left out)
 * and in list 7 cleanUpFB's first sprite (SCENE's alpha written whole).
 * Drawn without the unit: the three probes' increments over the clear give
 * the blend's rounding kind (rd_sadd_round_kind); with the unit at that
 * kind; without again.  Passed where the two draws without agree byte for
 * byte, every byte with the unit lies within RD_SADD_BUDGET levels of
 * without, and draws were left out (an exact one among them).  The
 * sabotage (the budget 255) leaves out all six T 160 sheets: band 4 six
 * levels darker, refused. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_mesh.h"
#include "rd_nodiscard.h" /* the twins' queue: rd__pipeline_twin_* */
#include "rd_sheet_add_int.h"
#include "shader_consts.h"

#define SA_BANDS 4
#define SA_TEX 8
#define SA_MAKE_ROUNDS 5

/* each band's GS Y centre (half height 20): cells 29, 31, 33 and 34 of
   RD_SADD_CELL GS pixels */
static const float kBandY[SA_BANDS] = {1880.0f, 2010.0f, 2140.0f, 2208.0f};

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

/* rd_zero_cut.c zcBlock's VU memory: GS X = 16 x / z + 2048, the same for Y */
static void saBlock(RdVuBlock *b)
{
    float (*m)[4] = b->mem;
    memset(b, 0, sizeof(*b));
    qw4(m[0], 0, 0, 0, 1);
    qw4(m[1], 4095, 4095, 0, 16777215);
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

static RdTex saTexture(uint8_t grey)
{
    uint8_t px[SA_TEX * SA_TEX * 4];
    for (int i = 0; i < SA_TEX * SA_TEX; i++) {
        px[i * 4 + 0] = px[i * 4 + 1] = px[i * 4 + 2] = grey;
        px[i * 4 + 3] = 128;
    }
    return rd_create_texture_src(SA_TEX, SA_TEX, px, RD_TEXSRC_RGBA32, "rd sheet add self-test");
}

/* a band over GS X 1700 .. 2396 and Y gy - 20 .. gy + 20, vertex colour 128 */
static RdMesh saMesh(float gy)
{
    float q[1 + 6 * RD_VU_QW_PRELIT][4];
    static const float kCorner[6][2] = {{-1, -1}, {1, -1}, {-1, 1}, {1, -1}, {1, 1}, {-1, 1}};
    qw4(q[0], bitsF(0x8000u | 6u), bitsF(0x30064000u), bitsF(0x512u), 0);
    uint32_t at = 1;
    for (int v = 0; v < 6; v++) {
        const float gx = 2048.0f + 348.0f * kCorner[v][0], y = gy + 20.0f * kCorner[v][1];
        const float z = 2.0f;
        qw4(q[at++], (gx - 2048.0f) * z / 16.0f, (y - 2048.0f) * z / 16.0f, z, 1.0f);
        qw4(q[at++], kCorner[v][0] > 0.0f ? 1.0f : 0.0f, kCorner[v][1] > 0.0f ? 1.0f : 0.0f, 1.0f,
            v % 3 == 0 ? 0.0f : 1.0f);
        qw4(q[at++], 128.0f, 128.0f, 128.0f, 127.0f);
    }
    const RdVuBatchDesc batch = {0, 0, 0};
    const RdVuMeshDesc d = {(const float (*)[4])q,
                            at,
                            RD_VU_QW_PRELIT,
                            1,
                            &batch,
                            0,
                            "rd sheet add self-test",
                            NULL,
                            0,
                            0};
    return rd_create_vu_mesh(&d);
}

static bool saSheet(RdFrame *f, RdTex tex, RdMesh mesh, uint32_t key)
{
    RdCmd *b = rd__st_push(f, 5, RDC_BLEND);
    if (!b) {
        return false;
    }
    b->b[0] = RD_BLEND_CS_FIX_ADD_CD;
    b->b[1] = 1; /* FIX */
    b->b[2] = 1;
    if (!rd__st_push1(f, 5, RDC_ZWRITE, RD_ZWRITE_OFF) || !rd__st_push1(f, 5, RDC_FBA, 0) ||
        !rd__st_push1(f, 5, RDC_PABE, 0) || !rd__st_test(f, 5, RD_TEST_Z_GEQUAL)) {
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
    c->b[0] = RD_WRAP_CLAMP;
    c->b[1] = RD_WRAP_CLAMP;
    uint8_t buf[sizeof(RdVuPayload) + sizeof(RdVuBlock)];
    RdVuPayload p;
    RdVuBlock vu;
    memset(&p, 0, sizeof(p));
    p.code = 34;
    p.clip = RD_VU_CLIP_NONE;
    p.prog = RD_PROG_PRELIT;
    p.batchCount = 1;
    p.qwPerVertex = RD_VU_QW_PRELIT;
    saBlock(&vu);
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
    c->keyLo = key;
    return true;
}

/* cleanUpFB's first sprite (rd_alpha_drop.h's overwrite): SCENE's alpha
   written whole (rd_zero_cut.c zcPushOverwrite's form) */
static bool saOverwrite(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h)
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

static bool saFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h, const RdMesh *mesh,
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
    ok = ok && c && rd__st_push1(f, 0, RDC_COLCLAMP, 1) && rd__st_push1(f, 0, RDC_SHADE, 1) &&
         rd__st_push1(f, 0, RDC_TEXA, RD_TEXA_80_80);
    /* textures: 0 T 63, 1 T 191, 2 T 255, 3 T 0, 4 T 160 */
    ok = ok && saSheet(f, tex[0], mesh[0], 1u) && saSheet(f, tex[1], mesh[1], 2u) &&
         saSheet(f, tex[2], mesh[2], 3u) && saSheet(f, tex[3], mesh[3], 4u);
    for (uint32_t k = 0; k < 6u && ok; k++) {
        ok = saSheet(f, tex[4], mesh[3], 5u + k);
    }
    return ok && saOverwrite(f, scene, w, h);
}

static bool saReplayRead(const RdFrame *f, RdTargetRec *t, uint8_t *px, size_t size)
{
    if (!rd__replay_frame(f, 0, false) || rhi_device_lost()) {
        return false;
    }
    return rd__read_rhi_texture(t->color, &t->colorState, t->tw, t->th, px, size) &&
           !rhi_device_lost();
}

/* the frame's pipelines made before the compared replays (rd_zero_cut.c
   zcGatherAll's form) */
static void saGatherAll(const RdFrame *f)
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
    for (int round = 0; round < SA_MAKE_ROUNDS && !rhi_device_lost(); round++) {
        (void)rd__replay_frame(f, 0, false);
        rhi_wait_idle();
        if (rd__pipeline_twin_queued() == 0u) {
            break;
        }
        (void)rd__pipeline_twin_make_all();
    }
}

/* the largest increment over the clear along band b's middle row, its
   middle half of columns (the window's origin at GS 2048 - w / 2, 2048 -
   h / 2) */
static uint32_t bandRise(const uint8_t *px, const RdTargetRec *t, int b)
{
    static const uint8_t kClear[3] = {0x20, 0x30, 0x40};
    const double oy = 2048.0 - t->h / 2.0;
    const long row = lround((kBandY[b] - oy) * (double)t->th / (double)t->h);
    if (row < 0 || row >= (long)t->th) {
        return 255u;
    }
    uint32_t rise = 0;
    for (uint32_t x = t->tw / 4u; x < t->tw * 3u / 4u; x++) {
        const uint8_t *p = px + ((size_t)row * t->tw + x) * 4u;
        for (int ch = 0; ch < 3; ch++) {
            const int d = (int)p[ch] - (int)kClear[ch];
            rise = d > (int)rise ? (uint32_t)d : rise;
        }
    }
    return rise;
}

static void saVerdict(bool pass, const char *words)
{
    g_rdSadd.test = pass ? 1 : 0;
    g_rdSadd.state = pass ? SADD_ON : SADD_OFF;
    snprintf(g_rdSadd.why, sizeof(g_rdSadd.why), "%s (self-test %s)",
             pass ? "on" : "off for the run", words);
    rd__sadd_state_line();
}

bool rd__sadd_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || g_rdSadd.state != SADD_HELD) {
        return true; /* off, or forced on: nothing to check */
    }
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    RdTargetRec *t = rd__target_rec(scene);
    if (t == NULL || !t->color.id || !t->withDepth || t->format != RHI_FMT_RGBA8_UNORM) {
        g_rdSadd.test = -1;
        snprintf(g_rdSadd.why, sizeof(g_rdSadd.why),
                 "held (self-test not run: no SCENE target with a depth to run it on)");
        rd__sadd_state_line();
        return true;
    }
    const double t0 = rd__now_ms();
    static const uint8_t kGrey[5] = {63, 191, 255, 0, 160};
    RdMesh mesh[SA_BANDS];
    RdTex tex[5];
    bool made = true;
    for (int b = 0; b < SA_BANDS; b++) {
        mesh[b] = saMesh(kBandY[b]);
        made = made && mesh[b].id;
    }
    for (int k = 0; k < 5; k++) {
        tex[k] = saTexture(kGrey[k]);
        made = made && tex[k].id;
    }
    const size_t size = (size_t)t->tw * t->th * 4u;
    uint8_t *a = malloc(size), *b = malloc(size), *c = malloc(size);
    static RdFrame f;
    const bool built = made && a && b && c && saFrame(&f, scene, t->w, t->h, mesh, tex);
    const uint32_t pipeMark = rd__pipeline_mark();
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true;
    bool okA = false, okB = false, okC = false;
    size_t differ = 0, unsteady = 0, first = 0;
    uint32_t worst = 0, d63 = 255, d191 = 255, d255 = 255;
    int kind = RD_SADD_ROUND_NONE;
    g_rdSadd.selfTaken = g_rdSadd.selfExact = 0;
    if (built) {
        g_rdSadd.holding = true;
        g_rdSadd.round = RD_SADD_ROUND_CEIL; /* the gather's on arm: any kind */
        g_rdSadd.testing = true;
        saGatherAll(&f);
        g_rdSadd.testing = false;
        okC = saReplayRead(&f, t, c, size);
        if (okC) {
            d63 = bandRise(c, t, 0);
            d191 = bandRise(c, t, 1);
            d255 = bandRise(c, t, 2);
            kind = rd_sadd_round_kind(d63, d191, d255);
        }
        g_rdSadd.round = kind;
        g_rdSadd.testing = true;
        g_rdSadd.selfTaken = g_rdSadd.selfExact = 0;
        okA = okC && kind != RD_SADD_ROUND_NONE && saReplayRead(&f, t, a, size);
        g_rdSadd.testing = false;
        okB = okA && saReplayRead(&f, t, b, size);
        g_rdSadd.holding = false;
        if (okA && okB && okC) {
            for (size_t k = 0; k < size; k++) {
                unsteady += b[k] != c[k];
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
    char words[900];
    bool pass = false, notRun = false;
    if (!built || !okC) {
        notRun = true;
        snprintf(words, sizeof(words), "not run: %s",
                 !built              ? "its frame could not be built"
                 : rhi_device_lost() ? "the device was lost in its replays"
                                     : "a replay or the readback failed");
    } else if (kind == RD_SADD_ROUND_NONE) {
        snprintf(words, sizeof(words),
                 "failed: the blend's rounding of a term not bounded (the probes added %u, %u "
                 "and %u levels for the terms 63, 191 and 255 of 128)",
                 d63, d191, d255);
    } else if (!okA || !okB) {
        notRun = true;
        snprintf(words, sizeof(words), "not run: a replay or the readback failed");
    } else if (unsteady != 0u) {
        notRun = true;
        snprintf(words, sizeof(words),
                 "not run: its frame drawn twice without the unit gave %zu bytes apart (no "
                 "verdict)",
                 unsteady);
    } else if (worst > RD_SADD_BUDGET) {
        snprintf(words, sizeof(words),
                 "failed: %zu bytes differ, by up to %u levels (the bound %u), the first at "
                 "texel %zu of %ux%u (%llu sheets left out, %llu exact, %s)%s",
                 differ, worst, RD_SADD_BUDGET, first, t->tw, t->th,
                 (unsigned long long)g_rdSadd.selfTaken, (unsigned long long)g_rdSadd.selfExact,
                 kind == RD_SADD_ROUND_NEAR ? "the term rounded to nearest" : "the term's ceiling",
                 g_rdSadd.env == 2 ? ", ICO_RD_SHEET_ADD=sabotage" : "");
    } else if (g_rdSadd.selfTaken < 4u || g_rdSadd.selfExact == 0u) {
        notRun = true;
        snprintf(words, sizeof(words),
                 "not run: its frame did not reach it (%llu sheets left out, %llu exact)",
                 (unsigned long long)g_rdSadd.selfTaken, (unsigned long long)g_rdSadd.selfExact);
    } else {
        pass = true;
        snprintf(words, sizeof(words),
                 "passed: %llu of 10 sheets left out (%llu exact), %zu of %zu bytes differ by up "
                 "to %u levels (the bound %u); the blend's term %s (the probes added %u, %u and "
                 "%u levels for 63, 191 and 255 of 128), in %.1f ms",
                 (unsigned long long)g_rdSadd.selfTaken, (unsigned long long)g_rdSadd.selfExact,
                 differ, size, worst, RD_SADD_BUDGET,
                 kind == RD_SADD_ROUND_NEAR ? "rounded to nearest" : "within a level", d63, d191,
                 d255, rd__now_ms() - t0);
    }
    rd__frame_free(&f);
    (void)rd__pipeline_forget_since(pipeMark);
    for (int k = 0; k < SA_BANDS; k++) {
        if (mesh[k].id) {
            rd_destroy_vu_mesh(mesh[k]);
        }
    }
    for (int k = 0; k < 5; k++) {
        if (tex[k].id) {
            rd_destroy_texture(tex[k]);
        }
    }
    t->clearPending = 1; /* the next replay starts SCENE from its clear */
    free(a);
    free(b);
    free(c);
    if (notRun) {
        g_rdSadd.test = -1;
        g_rdSadd.round = RD_SADD_ROUND_NONE;
        snprintf(g_rdSadd.why, sizeof(g_rdSadd.why),
                 "held (self-test %s; tried again at the next start: nothing left out until it "
                 "passes)",
                 words);
        rd__sadd_state_line();
        return true;
    }
    if (!pass) {
        g_rdSadd.round = RD_SADD_ROUND_NONE;
    }
    saVerdict(pass, words);
    return pass;
}
