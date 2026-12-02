/* rd_zfirst.c: an alpha-test split drawn by depth first (rd_zfirst.h says
 * what, why and why it is exact), its count of every split, its start-up
 * self-test and the rc bench's two rows' switches. */
#include "rd_zfirst.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_mesh.h"
#include "rd_nodiscard.h" /* rd__pipeline_mark, rd__pipeline_forget_since */
#include "shader_consts.h"
#include "rd_rc_words.h" /* RD_RC_DEFAULT_WORDS */

/* ------------------------------------------------------------ the pure part */

int rd_zf_verdict(const RdDrawPass *pl, int n, bool pathOk)
{
    if (!pl || n != 2) {
        return RD_ZF_V_NONE;
    }
    const uint32_t t0 = pl[0].modeZ, t1 = pl[1].modeZ;
    if (!(t0 & (1u << 8)) || !(t1 & (1u << 8)) || ((t0 >> 16) & 3u) != 1u ||
        ((t1 >> 16) & 3u) != 2u) {
        return RD_ZF_V_NONE; /* not rd__plan_screen_draw_ex's split pair */
    }
    const RdPipeKeyInt *a = &pl[0].key, *b = &pl[1].key;
    if (a->gs.blend != RD_BLEND_COUNT || b->gs.blend != RD_BLEND_COUNT || pl[0].dstWant ||
        pl[1].dstWant) {
        return RD_ZF_V_BLEND;
    }
    if (a->gs.colorMask != b->gs.colorMask || a->gs.colorMask == 0u) {
        return RD_ZF_V_AFAIL;
    }
    if (a->gs.zwrite != RD_ZWRITE_ON || b->gs.zwrite != RD_ZWRITE_OFF ||
        (a->gs.ztst != RD_ZTST_GEQUAL && a->gs.ztst != RD_ZTST_ALWAYS) ||
        b->gs.ztst != a->gs.ztst) {
        return RD_ZF_V_ZTEST;
    }
    /* the two keys the same but for the Z write (B takes P2's), the same
       draw words but for the split's */
    RdPipeKeyInt ka = *a;
    ka.gs.zwrite = b->gs.zwrite;
    if (!pathOk || a->gs.aa1 || a->gs.date != RD_DATE_OFF || a->dst != 0u ||
        memcmp(&ka, b, sizeof(ka)) != 0 || pl[0].flags != pl[1].flags || pl[0].aref != pl[1].aref ||
        (t0 & 0xFFu) != (t1 & 0xFFu) || pl[0].csOnly || pl[1].csOnly) {
        return RD_ZF_V_PATH;
    }
    return RD_ZF_V_TAKES;
}

int rd_zf_expand(RdDrawPass *pl, bool sabotage)
{
    const RdDrawPass p1 = pl[0], p2 = pl[1];
    pl[0] = p1;
    pl[0].key.gs.colorMask = 0; /* A: the passing pixels' depth alone */
    pl[1] = p1;
    pl[1].modeZ = 0; /* B: every pixel, no discard */
    pl[1].key.gs.zwrite = RD_ZWRITE_OFF;
    pl[2] = p2; /* C: the failing pixels as before */
    return sabotage ? 2 : 3;
}

int rd_zf_as_class(uint8_t lo, uint8_t hi)
{
    return lo == 0u && hi == 255u ? RD_ZF_AS_UNKNOWN : RD_ZF_AS_BOTH;
}

const char *rd_zf_verdict_name(int v)
{
    switch (v) {
    case RD_ZF_V_NONE:
        return "not a split";
    case RD_ZF_V_TAKES:
        return "takes";
    case RD_ZF_V_BLEND:
        return "blended";
    case RD_ZF_V_AFAIL:
        return "RGB or Z only on failing";
    case RD_ZF_V_ZTEST:
        return "depth test";
    case RD_ZF_V_PATH:
        return "path";
    default:
        return "?";
    }
}

/* ------------------------------------------------------------ the state */

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define ZF_RC_DEFAULT 1
#else
#define ZF_RC_DEFAULT 0
#endif

/* a note: verdict (bits 0..3), As class (bits 4..6), taken (bit 7) */
#define ZF_TAKEN 0x80u

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not read */
    int force; /* -1 none */
    int test;  /* -1 not run, 0 failed or not run here, 1 passed */
    char words[240];
    bool inSelftest, selfOn, saidTaken;
    uint8_t last;
    uint64_t selfSplits, selfTaken;
    /* the run's (render thread) */
    uint64_t draws, splits, taken, as[RD_ZF_AS_COUNT], v[RD_ZF_V_COUNT];
} s_zf = {.env = -2, .asked = -1, .force = -1, .test = -1};

/* the block's (the 10 s line, another thread) */
static struct {
    uint64_t draws, splits, taken, as[RD_ZF_AS_COUNT], v[RD_ZF_V_COUNT];
} s_blk;

/* the rc bench's alpha plan row: the profile's value before it */
static int s_planWas = -1;

int rd__zf_env(void)
{
    if (s_zf.env == -2) {
        const char *e = getenv("ICO_RD_ZFIRST"); /* the tests' word: no config key */
        s_zf.env = e == NULL || e[0] == '\0'                      ? -1
                   : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                   : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                   : strcmp(e, "sabotage") == 0                   ? 2
                                                                  : -1;
        if (e != NULL && e[0] != '\0' && s_zf.env < 0) {
            rd__log("depth first: ICO_RD_ZFIRST=%s is none of 0, 1, sabotage: unset", e);
        }
    }
    return s_zf.env;
}

bool rd__zf_asked(void)
{
    if (s_zf.asked < 0) {
        const int e = rd__zf_env();
        const bool rc = e < 0 && ZF_RC_DEFAULT;
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_zf.asked = (e >= 1 || rc) && !lost ? 1 : 0;
        rd__log("depth first: %s (%s): an alpha-test split without blending (FB_ONLY, Z GEQUAL "
                "or ALWAYS) drawn as the passing pixels' depth, then every pixel's colour at the "
                "depth test without the discard, then the failing pixels: the same bytes",
                s_zf.asked ? (e >= 1 ? "asked, held until its start-up self-test passes"
                                     : "tested at start-up, off in play (the rc bench's row)")
                           : "off",
                e == 0   ? "ICO_RD_ZFIRST=0"
                : e == 1 ? "ICO_RD_ZFIRST=1"
                : e == 2 ? "ICO_RD_ZFIRST=sabotage"
                : lost   ? "the loss ladder: a start after a lost one"
                : rc     ? RD_RC_DEFAULT_WORDS
                         : "the build's default");
    }
    return s_zf.asked != 0;
}

bool rd__zf_on(void)
{
    if (s_zf.inSelftest) {
        return s_zf.selfOn;
    }
    if (s_zf.force >= 0) {
        return s_zf.force == 1 && s_zf.test == 1;
    }
    return rd__zf_env() >= 1 && rd__zf_asked() && s_zf.test == 1;
}

void rd__zf_force(int v)
{
    s_zf.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__zf_test_state(const char **words)
{
    if (words) {
        *words = s_zf.words[0] ? s_zf.words : "not run";
    }
    return s_zf.test;
}

bool rd__zf_key_on(void)
{
    return rd__zf_on();
}

int rd__zf_plan(const RdStateBlock *s, RdAlphaRange as, bool dateStencil, RdDrawPass *pl, int n)
{
    const bool pathOk = g_rd.dstMode == RD_BLEND_EXACT_OFF && !rd__uber_on() && !dateStencil &&
                        s != NULL && s->ds.test.date == RD_DATE_OFF;
    const int v = rd_zf_verdict(pl, n, pathOk);
    uint8_t note = (uint8_t)v;
    if (v != RD_ZF_V_NONE) {
        note |= (uint8_t)(rd_zf_as_class(as.lo, as.hi) << 4);
    }
    if (v == RD_ZF_V_TAKES && rd__zf_on()) {
        n = rd_zf_expand(pl, rd__zf_env() == 2);
        note |= ZF_TAKEN;
    }
    s_zf.last = note;
    return n;
}

uint8_t rd__zf_last(void)
{
    return s_zf.last;
}

void rd__zf_set_last(uint8_t note)
{
    s_zf.last = note;
}

static void blkAdd(uint64_t *p, uint64_t v)
{
    __atomic_fetch_add(p, v, __ATOMIC_RELAXED);
}

void rd__zf_note_draw(void)
{
    const uint8_t note = s_zf.last;
    const int v = note & 0x0Fu;
    const int as = (note >> 4) & 0x07u;
    const bool taken = (note & ZF_TAKEN) != 0u;
    if (s_zf.inSelftest) {
        s_zf.selfSplits += v != RD_ZF_V_NONE;
        s_zf.selfTaken += taken;
        return;
    }
    s_zf.draws++;
    blkAdd(&s_blk.draws, 1u);
    if (v == RD_ZF_V_NONE || v >= RD_ZF_V_COUNT || as >= RD_ZF_AS_COUNT) {
        return;
    }
    s_zf.splits++;
    s_zf.as[as]++;
    s_zf.v[v]++;
    blkAdd(&s_blk.splits, 1u);
    blkAdd(&s_blk.as[as], 1u);
    blkAdd(&s_blk.v[v], 1u);
    if (taken) {
        s_zf.taken++;
        blkAdd(&s_blk.taken, 1u);
        if (!s_zf.saidTaken) {
            s_zf.saidTaken = true;
            rd__log("depth first: an alpha-test split drawn as its passing pixels' depth, every "
                    "pixel's colour, then its failing pixels (replay %u; reported once)",
                    (unsigned)g_rd.replayCounter);
        }
    }
}

/* ------------------------------------------------------------ the lines */

static uint64_t take(uint64_t *p)
{
    return __atomic_exchange_n(p, 0, __ATOMIC_RELAXED);
}

void rd__zf_line(void)
{
    const uint64_t draws = take(&s_blk.draws), splits = take(&s_blk.splits);
    const uint64_t taken = take(&s_blk.taken);
    uint64_t as[RD_ZF_AS_COUNT], v[RD_ZF_V_COUNT];
    for (int i = 0; i < RD_ZF_AS_COUNT; i++) {
        as[i] = take(&s_blk.as[i]);
    }
    for (int i = 0; i < RD_ZF_V_COUNT; i++) {
        v[i] = take(&s_blk.v[i]);
    }
    if (splits == 0u) {
        return;
    }
    const bool on = rd__zf_on();
    fprintf(stderr,
            "window: alpha splits: %llu of %llu VU draws split in two by the alpha test (%llu "
            "with As not known (0..255), %llu with As known on both sides of the reference); "
            "depth first %s: %llu drawn by it, %llu it takes%s (refused: blended %llu, RGB or Z "
            "only on failing %llu, depth test %llu, path %llu)\n",
            (unsigned long long)splits, (unsigned long long)draws,
            (unsigned long long)as[RD_ZF_AS_UNKNOWN], (unsigned long long)as[RD_ZF_AS_BOTH],
            on ? "on" : "off", (unsigned long long)taken, (unsigned long long)v[RD_ZF_V_TAKES],
            on ? "" : " (the rc bench's row)", (unsigned long long)v[RD_ZF_V_BLEND],
            (unsigned long long)v[RD_ZF_V_AFAIL], (unsigned long long)v[RD_ZF_V_ZTEST],
            (unsigned long long)v[RD_ZF_V_PATH]);
}

int rd__zf_stats_text(char *out, size_t cap)
{
    const char *w = NULL;
    (void)rd__zf_test_state(&w);
    return snprintf(
        out, cap,
        "alpha splits %llu of %llu VU draws (As not known %llu, on both sides %llu); "
        "depth first %s (self-test %s): %llu drawn by it, %llu it takes (refused: "
        "blended %llu, RGB or Z only on failing %llu, depth test %llu, path %llu)",
        (unsigned long long)s_zf.splits, (unsigned long long)s_zf.draws,
        (unsigned long long)s_zf.as[RD_ZF_AS_UNKNOWN], (unsigned long long)s_zf.as[RD_ZF_AS_BOTH],
        rd__zf_on() ? "on" : "off", w, (unsigned long long)s_zf.taken,
        (unsigned long long)s_zf.v[RD_ZF_V_TAKES], (unsigned long long)s_zf.v[RD_ZF_V_BLEND],
        (unsigned long long)s_zf.v[RD_ZF_V_AFAIL], (unsigned long long)s_zf.v[RD_ZF_V_ZTEST],
        (unsigned long long)s_zf.v[RD_ZF_V_PATH]);
}

void rd__zf_bench_alpha_plan(int v)
{
    if (v > 0) {
        if (s_planWas < 0) {
            s_planWas = g_rd.profile.alphaPlan ? 1 : 0;
        }
        static bool said; /* once a run */
        if (!said) {
            said = true;
            rd__log("alpha plan: off for the rc bench's row (no draw made one pass by its As "
                    "range; replay %u; reported once)",
                    (unsigned)g_rd.replayCounter);
        }
        g_rd.profile.alphaPlan = false;
        return;
    }
    if (s_planWas >= 0) {
        g_rd.profile.alphaPlan = s_planWas != 0;
        s_planWas = -1;
    }
}

/* ------------------------------------------------------------ the self-test
 * A frame of its own on SCENE at its start size: SCENE cleared (colour
 * 20 30 40 80, depth 0); list 0's state for the world (TEST GREATER 0x60
 * AFAIL FB_ONLY, Z GEQUAL, the Z write, no blending, MODULATE TCC, linear,
 * REPEAT) with an 8 x 8 RGBA32 texture of random colours whose alphas lie
 * in 0..128, so a draw's As straddles the reference and the alpha plan
 * leaves it two passes; two prelit meshes (clip mode none, every corner in
 * front of the eye, both windings) whose triangles overlap each other and
 * themselves at several depths, one pair coplanar (a tie at Zf), one
 * tilted through the others; then a probe: an untextured quad over the
 * whole target at a depth between them, Z write off, so a depth one arm
 * wrote and the other did not shows in the colour.  Replayed with the form
 * off (the split's two passes) and on, SCENE read whole each time: the
 * bytes the same, the on arm's draws taken, the off arm's none, both arms'
 * draws splits.  ICO_RD_ZFIRST=sabotage draws the on arm without its C
 * (the failing pixels), so it must refuse. */
#define ZF_TRIS 5
#define ZF_VERTS (ZF_TRIS * 6) /* each triangle in both windings */

static float zfBits(uint32_t u)
{
    float f;
    memcpy(&f, &u, 4);
    return f;
}

static void zfQw(float *d, float x, float y, float z, float w)
{
    d[0] = x;
    d[1] = y;
    d[2] = z;
    d[3] = w;
}

/* rd_onepass_selftest.c sceneBlock's VU memory:
   h = (16 x + 2048 z, 16 y + 2048 z, 3145728 (z - 1), z) */
static void zfBlock(RdVuBlock *b)
{
    float (*m)[4] = b->mem;
    memset(b, 0, sizeof(*b));
    zfQw(m[0], 0, 0, 0, 1);
    zfQw(m[1], 4095, 4095, 0, 16777215);
    zfQw(m[3], zfBits(0x8000u), zfBits(0x302EC000u), zfBits(0x512u), 0);
    zfQw(m[4], 16, 0, 0, 0);
    zfQw(m[5], 0, 16, 0, 0);
    zfQw(m[6], 2048, 2048, 3145728, 1);
    zfQw(m[7], 0, 0, -3145728, 0);
    zfQw(m[8], 1024, 0, 0, 0);
    zfQw(m[9], 0, 1024, 0, 0);
    zfQw(m[10], 0, 0, 1048576, 0);
    zfQw(m[11], 2048, 2048, 1048576, 1);
    for (int i = 0; i < 4; i++) {
        m[12 + i][i] = 1.0f;
        m[24 + i][i] = 1.0f;
    }
    memcpy(m[16], m[4], 4 * sizeof(m[0]));
    zfQw(m[20], 0.015625f, 0, 0, 0);
    zfQw(m[21], 0, 0.015625f, 0, 0);
    zfQw(m[22], 0, 0, 2, 1);
    zfQw(m[23], 0, 0, -3, 0);
}

/* a corner (x, y) in fractions of the half target from its centre at
   depth z (w = z: GS Z 3145728 (z - 1) / z) */
typedef struct ZfCorner {
    float x, y, z;
} ZfCorner;

/* a prelit mesh of n triangles (3 corners each), each drawn in both
   windings as strips of their own, STs over 2 x 2 repeats of the texture,
   alpha 127 at every corner (As the texel's, less a level) */
static RdMesh zfMesh(const ZfCorner (*tri)[3], int n, uint32_t w, uint32_t h, float shade)
{
    static float q[1 + ZF_VERTS * RD_VU_QW_PRELIT][4];
    const int verts = n * 6;
    zfQw(q[0], zfBits(0x8000u | (uint32_t)verts), zfBits(0x30064000u), zfBits(0x512u), 0);
    static const float kSt[3][2] = {{0, 0}, {2, 0}, {0, 2}};
    static const int kOrder[2][3] = {{0, 1, 2}, {0, 2, 1}};
    uint32_t at = 1;
    const float hw = (float)w / 2.0f, hh = (float)h / 2.0f;
    for (int t = 0; t < n; t++) {
        for (int wd = 0; wd < 2; wd++) {
            for (int k = 0; k < 3; k++) {
                const int c = kOrder[wd][k];
                const ZfCorner *p = &tri[t][c];
                /* model units: 16 a pixel at depth 1 (zfBlock) */
                zfQw(q[at++], p->x * hw * p->z / 16.0f, p->y * hh * p->z / 16.0f, p->z, 1.0f);
                zfQw(q[at++], kSt[c][0], kSt[c][1], 1.0f, k == 0 ? 0.0f : 1.0f);
                zfQw(q[at++], shade + (float)(31 * t), 210.0f - shade - (float)(17 * c),
                     (float)(40 + 50 * c + 9 * t), 127.0f);
            }
        }
    }
    const RdVuBatchDesc batch = {0, 0, 0};
    const RdVuMeshDesc d = {(const float (*)[4])q,
                            at,
                            RD_VU_QW_PRELIT,
                            1,
                            &batch,
                            0,
                            "rd depth first check",
                            NULL,
                            0,
                            0};
    RdMesh m = rd_create_vu_mesh(&d);
    static const uint8_t kNoFlip[(ZF_VERTS + 7) / 8] = {0};
    RdMeshRec *rec = m.id ? rd__mesh_rec(m.id) : NULL;
    if (m.id && (rec == NULL || !rd__mesh_set_facing(rec, kNoFlip, (uint32_t)verts))) {
        rd_destroy_vu_mesh(m);
        m = (RdMesh){0};
    }
    return m;
}

/* an 8 x 8 RGBA32 texture of random colours, its alphas 0..128 */
static RdTex zfTexture(void)
{
    uint8_t px[8 * 8 * 4];
    for (uint32_t i = 0; i < sizeof(px); i++) {
        uint32_t x = i * 2654435761u + 0x51ED270Bu;
        x ^= x >> 15;
        x *= 2246822519u;
        x ^= x >> 13;
        px[i] = (uint8_t)(x >> 24);
        if (i % 4u == 3u) {
            px[i] = (uint8_t)(px[i] % 129u);
        }
    }
    return rd_create_texture(8, 8, px, RD_TEXA_80_80, "rd depth first check RGBA32");
}

/* a MESH command of mesh at clip mode none (code 34) */
static bool zfPushMesh(RdFrame *f, RdMesh mesh, uint32_t key)
{
    uint8_t buf[sizeof(RdVuPayload) + sizeof(RdVuBlock)];
    RdVuPayload p;
    RdVuBlock vu;
    memset(&p, 0, sizeof(p));
    p.code = 34;
    p.clip = RD_VU_CLIP_NONE;
    p.prog = RD_PROG_PRELIT;
    p.batchCount = 1;
    p.qwPerVertex = RD_VU_QW_PRELIT;
    zfBlock(&vu);
    memcpy(buf, &p, sizeof(p));
    memcpy(buf + sizeof(p), &vu, sizeof(vu));
    const uint32_t off = rd__frame_payload(f, buf, (uint32_t)sizeof(buf));
    RdCmd *c = rd__st_push(f, 0, RDC_MESH);
    if (!c) {
        return false;
    }
    c->b[0] = p.prog;
    c->b[1] = p.code;
    c->b[2] = p.clip;
    c->u[0] = mesh.id;
    c->u[1] = off;
    c->u[2] = (uint32_t)sizeof(buf);
    c->u[3] = 0;
    c->keyLo = key;
    return true;
}

/* ATE GREATER 0x60 AFAIL FB_ONLY, ZTE, ZTST GEQUAL: list 0's world */
#define ZF_TEST_WORLD 0x5160Du

static bool zfFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h, const RdMesh m[2],
                    RdTex tex, RdMesh probe)
{
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    bool ok = rd__st_target(f, 0, scene, w, h);
    RdCmd *c = rd__st_push(f, 0, RDC_CLEAR);
    if (c) {
        c->u[0] = scene;
        c->b[0] = 0x20;
        c->b[1] = 0x30;
        c->b[2] = 0x40;
        c->b[3] = 0x80;
        c->b[4] = 1;
        c->u[1] = 0;
    }
    RdCmd *b = ok && c ? rd__st_push(f, 0, RDC_BLEND) : NULL;
    if (b) {
        b->b[0] = RD_BLEND_LERP_AS;
        b->b[1] = 0x80;
        b->b[2] = 0; /* no ABE */
    }
    RdCmd *t = b ? rd__st_push(f, 0, RDC_TEXTURE) : NULL;
    if (t) {
        t->u[0] = tex.id;
        t->b[0] = RD_TEXFN_MODULATE;
        t->b[1] = RD_TCC_RGBA;
    }
    RdCmd *fl = t ? rd__st_push(f, 0, RDC_FILTER) : NULL;
    if (fl) {
        fl->b[0] = RD_FILTER_LINEAR;
        fl->b[1] = RD_FILTER_LINEAR;
        fl->u[0] = 0;
    }
    RdCmd *wr = fl ? rd__st_push(f, 0, RDC_WRAP) : NULL;
    if (wr) {
        wr->b[0] = RD_WRAP_REPEAT;
        wr->b[1] = RD_WRAP_REPEAT;
    }
    ok = ok && wr && rd__st_test(f, 0, ZF_TEST_WORLD) &&
         rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_ON) && rd__st_push1(f, 0, RDC_FBA, 0) &&
         rd__st_push1(f, 0, RDC_PABE, 0) && rd__st_push1(f, 0, RDC_COLCLAMP, 1) &&
         rd__st_push1(f, 0, RDC_SHADE, 1) && zfPushMesh(f, m[0], 1u) && zfPushMesh(f, m[1], 2u);
    /* the probe: untextured, no alpha test, Z write off */
    ok = ok && rd__st_push(f, 0, RDC_TEXTURE_OFF) && rd__st_test(f, 0, RD_TEST_Z_GEQUAL) &&
         rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_OFF) && zfPushMesh(f, probe, 3u);
    return ok;
}

static bool zfRun(const RdFrame *f, RdTargetRec *t, bool on, uint8_t *px, size_t bytes,
                  uint64_t *splits, uint64_t *taken)
{
    s_zf.inSelftest = true;
    s_zf.selfOn = on;
    s_zf.selfSplits = 0;
    s_zf.selfTaken = 0;
    const bool ok = rd__replay_frame(f, 0, false) && !rhi_device_lost();
    *splits = s_zf.selfSplits;
    *taken = s_zf.selfTaken;
    s_zf.inSelftest = false;
    s_zf.selfOn = false;
    return ok && rd__read_rhi_texture(t->color, &t->colorState, t->tw, t->th, px, bytes) &&
           !rhi_device_lost();
}

static void zfVerdict(int test, const char *words)
{
    s_zf.test = test;
    snprintf(s_zf.words, sizeof(s_zf.words), "%s", words);
    rd__log("depth first: %s (self-test %s)",
            test == 1 ? (rd__zf_on() ? "on" : "off in play (the rc bench's row)")
                      : "off for the run",
            s_zf.words);
}

void rd__zf_selftest_skip(const char *why)
{
    if (!rd__zf_asked()) {
        return;
    }
    char w[200];
    snprintf(w, sizeof(w), "not run: %s", why ? why : "?");
    zfVerdict(0, w);
}

void rd__zf_selftest(RdTargetRec *t)
{
    if (!g_rd.inited || !g_rd.hasDevice || !rd__zf_asked()) {
        return; /* not asked here: nothing to check */
    }
    if (t == NULL || !t->color.id || !t->withDepth || t->format != RHI_FMT_RGBA8_UNORM) {
        rd__zf_selftest_skip("no SCENE target with a depth to run it on");
        return;
    }
    const double t0 = rd__now_ms();
    /* the triangles, in fractions of the half target and their depth */
    static const ZfCorner kA[ZF_TRIS][3] = {
        {{-0.8f, -0.8f, 2.0f}, {0.8f, -0.8f, 2.0f}, {-0.8f, 0.8f, 2.0f}}, /* mid */
        {{-0.2f, -0.6f, 3.0f}, {0.9f, -0.2f, 3.0f}, {0.0f, 0.9f, 3.0f}},  /* nearer, after */
        {{-0.9f, -0.1f, 1.5f}, {0.5f, -0.9f, 1.5f}, {0.6f, 0.7f, 1.5f}},  /* farther, after */
        {{-0.5f, -0.5f, 2.0f}, {0.7f, 0.0f, 2.0f}, {-0.3f, 0.6f, 2.0f}},  /* a tie with the first */
        {{-0.7f, 0.7f, 1.2f}, {0.8f, 0.6f, 3.5f}, {0.1f, -0.8f, 2.2f}},   /* tilted through */
    };
    static const ZfCorner kB[2][3] = {
        {{0.9f, 0.9f, 1.3f}, {-0.9f, 0.2f, 3.2f}, {0.2f, -0.9f, 2.0f}},  /* tilted the other way */
        {{-0.6f, -0.9f, 2.0f}, {0.9f, -0.9f, 2.0f}, {0.9f, 0.5f, 2.0f}}, /* a tie with the first */
    };
    static const ZfCorner kP[2][3] = {
        {{-1.1f, -1.1f, 1.8f}, {1.1f, -1.1f, 1.8f}, {-1.1f, 1.1f, 1.8f}},
        {{1.1f, -1.1f, 1.8f}, {1.1f, 1.1f, 1.8f}, {-1.1f, 1.1f, 1.8f}},
    };
    RdMesh m[2];
    m[0] = zfMesh(kA, ZF_TRIS, t->w, t->h, 30.0f);
    m[1] = zfMesh(kB, 2, t->w, t->h, 90.0f);
    const RdMesh probe = zfMesh(kP, 2, t->w, t->h, 200.0f);
    const RdTex tex = zfTexture();
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    const size_t bytes = (size_t)t->tw * t->th * 4u;
    uint8_t *p0 = malloc(bytes), *p1 = malloc(bytes);
    static RdFrame f;
    const bool built = m[0].id && m[1].id && probe.id && tex.id && p0 && p1 &&
                       zfFrame(&f, scene, t->w, t->h, m, tex, probe);
    const uint32_t pipeMark = rd__pipeline_mark();
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true;
    uint64_t s0 = 0, k0 = 0, s1 = 0, k1 = 0;
    const bool ran = built && zfRun(&f, t, false, p0, bytes, &s0, &k0) &&
                     zfRun(&f, t, true, p1, bytes, &s1, &k1);
    g_rd.msaaBlocked = wasBlocked;
    rd__frame_free(&f);
    const uint32_t released = rd__pipeline_forget_since(pipeMark);
    for (int i = 0; i < 2; i++) {
        if (m[i].id) {
            rd_destroy_vu_mesh(m[i]);
        }
    }
    if (probe.id) {
        rd_destroy_vu_mesh(probe);
    }
    if (tex.id) {
        rd_destroy_texture(tex);
    }
    t->clearPending = 1; /* the next replay starts SCENE from its clear */
    char words[240];
    if (!built || !ran) {
        free(p0);
        free(p1);
        snprintf(words, sizeof(words), "not run: %s",
                 !built              ? "its frame could not be built"
                 : rhi_device_lost() ? "the device was lost in its replays"
                                     : "a replay or the readback failed");
        zfVerdict(0, words);
        return;
    }
    /* the clear's texels: a picture that is the clear drew nothing */
    size_t drawn = 0, differ = 0, first = 0;
    for (size_t k = 0; k < bytes; k += 4u) {
        drawn += p0[k] != 0x20u || p0[k + 1] != 0x30u || p0[k + 2] != 0x40u;
        if (memcmp(p0 + k, p1 + k, 4) != 0 && differ++ == 0u) {
            first = k;
        }
    }
    if (differ == 0u && drawn != 0u && s0 >= 2u && s1 >= 2u && k1 >= 2u && k0 == 0u) {
        snprintf(words, sizeof(words),
                 "passed: the same bytes on %ux%u texels, %zu drawn, %llu splits drawn by depth "
                 "first, in %.1f ms; its %u pipelines released",
                 t->tw, t->th, drawn, (unsigned long long)k1, rd__now_ms() - t0,
                 (unsigned)released);
        zfVerdict(1, words);
    } else if (differ != 0u) {
        const uint8_t *a = p0 + first, *b = p1 + first;
        snprintf(words, sizeof(words),
                 "failed: %zu of %ux%u texels differ, the first at texel %zu: "
                 "%02X%02X%02X%02X for %02X%02X%02X%02X (%llu splits taken)",
                 differ, t->tw, t->th, first / 4u, b[0], b[1], b[2], b[3], a[0], a[1], a[2], a[3],
                 (unsigned long long)k1);
        zfVerdict(0, words);
    } else {
        snprintf(words, sizeof(words),
                 "failed: not tested (%zu texels drawn; splits %llu off, %llu on; taken %llu off, "
                 "%llu on)",
                 drawn, (unsigned long long)s0, (unsigned long long)s1, (unsigned long long)k0,
                 (unsigned long long)k1);
        zfVerdict(0, words);
    }
    free(p0);
    free(p1);
}
