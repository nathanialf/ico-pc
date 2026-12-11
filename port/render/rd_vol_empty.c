/* rd_vol_empty.c: the shadow prisms that hold no scene point left out
 * (rd_vol_empty.h says what, where and why it is exact). */
#include "rd_vol_empty.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_start_checks.h"       /* rd__checks_open: no other check's replay */
#include "rd_try_rows.h"           /* the bench's row (RD_TR_V124_VOL_EMPTY) */
#include "rd_vol_empty_plan.h"     /* rd_ve_measure, rd_ve_drop */
#include "rd_volume_bounds_plan.h" /* rd_vb_prism */
#include "rd_volume_fs.h"          /* the shadow count's self-test frame's replay */

typedef struct VeRec {
    uint64_t sig;
    uint32_t nInc, nDec; /* triangles */
    IcoSpriteVertex *v;
    uint32_t cap; /* vertices v holds */
} VeRec;

typedef struct VeMask {
    uint64_t sig;
    uint32_t age;
    uint32_t prisms, empty;
    uint8_t bits[RD_VE_MASK_BYTES];
} VeMask;

static struct {
    bool envRead;
    int env;  /* rd__vol_empty_env */
    int test; /* 0 not run, 1 passed, 2 failed */
    char words[240];
    char stateSaid[480];
    bool testing;
    int testArm;
    uint32_t testDropped, testStrips; /* the arm's prisms left out, strips seen */

    /* the strip in flight (rd__vol_empty_want .. rd__vol_empty_strip) */
    bool take;
    uint32_t takeTarget, takeTex;
    RdVeDepth takeGeo;
    int32_t takeLim[4];

    /* this replay's records */
    uint32_t curReplay; /* g_rd.replayCounter + 1 */
    uint32_t curTarget, curTex;
    RdVeDepth curGeo;
    int32_t curLim[4];
    uint32_t nCur;
    VeRec cur[RD_VE_STRIPS];

    /* the measure in flight: its depth copied in replay mReplay, at slot mSlot */
    bool pending;
    uint32_t mSlot, mReplay;
    RhiBuffer buf;
    uint64_t bufSize;
    uint32_t pitch;
    RdVeDepth mGeo;
    int32_t mLim[4];
    uint32_t nM;
    VeRec m[RD_VE_STRIPS];

    VeMask mask[RD_VE_CACHE];
    uint32_t nMask, age;
    uint64_t seen[RD_VE_SEEN];
    uint32_t nSeen, seenAt;
    RdVeScratch scratch;
    bool firstSaid, cutSaid;
} s_ve;

/* the 10 s line's block */
static struct {
    uint64_t strips, cut, prisms, tris, measured;
} s_veBlk;

int rd__vol_empty_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_VOL_EMPTY"); /* the tests' and rc's word */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    return e[0] == '0' ? 0 : 1;
}

static void envRead(void)
{
    if (!s_ve.envRead) {
        s_ve.envRead = true;
        s_ve.env = rd__vol_empty_env(NULL);
    }
}

bool rd__vol_empty_asked(void)
{
    envRead();
    if (rd__tr_forced() == RD_TR_V124_VOL_EMPTY) {
        return true;
    }
    return s_ve.env >= 1 || (s_ve.env < 0 && RD_VOL_EMPTY_DEFAULT);
}

static void stateNote(void)
{
    char line[sizeof(s_ve.stateSaid)];
    const char *how = rd__tr_forced() == RD_TR_V124_VOL_EMPTY ? "the bench's row"
                      : s_ve.env == 0                         ? "ICO_RD_VOL_EMPTY=0"
                      : s_ve.env == 1                         ? "ICO_RD_VOL_EMPTY=1"
                      : s_ve.env == 2                         ? "ICO_RD_VOL_EMPTY=sabotage"
                      : RD_VOL_EMPTY_DEFAULT ? "the build's default"
                                             : "the build's default: off, a pricing unit";
    if (!rd__vol_empty_asked()) {
        snprintf(line, sizeof(line), "off (%s%s%s)", how, s_ve.words[0] ? "; self-test " : "",
                 s_ve.words);
    } else if (s_ve.test == 1) {
        snprintf(line, sizeof(line),
                 "on (%s: a strip seen before drawn without its prisms a measure of the depth "
                 "found wholly in front or behind; self-test %s)",
                 how, s_ve.words);
    } else {
        snprintf(line, sizeof(line), "off until its self-test passes (%s; self-test %s)", how,
                 s_ve.words[0] ? s_ve.words : "not run yet");
    }
    if (strcmp(line, s_ve.stateSaid) != 0) {
        snprintf(s_ve.stateSaid, sizeof(s_ve.stateSaid), "%s", line);
        rd__log("shadow prisms that hold no scene point: %s", line);
    }
}

int rd__vol_empty_test_state(const char **words)
{
    if (words) {
        *words = s_ve.words[0] ? s_ve.words : "not run";
    }
    return s_ve.test;
}

static bool on(void)
{
    if (s_ve.testing) {
        return s_ve.testArm == 1;
    }
    if (!g_rd.hasDevice || s_ve.test != 1 || rd__checks_open() || !rd__vol_empty_asked()) {
        return false;
    }
    stateNote(); /* a bench row's change said once */
    return true;
}

/* everything measured or kept forgotten (a new run of the unit, the
 * self-test's arms) */
static void forget(void)
{
    s_ve.take = false;
    s_ve.nCur = 0;
    s_ve.curReplay = 0;
    s_ve.pending = false;
    s_ve.nM = 0;
    s_ve.nMask = 0;
    s_ve.nSeen = 0;
    s_ve.seenAt = 0;
}

bool rd__vol_empty_want(const RdStateBlock *st, const uint32_t count[2])
{
    s_ve.take = false;
    if (!on() || !st || count[0] % 3u || count[1] % 3u) {
        return false;
    }
    const RdTargetRec *td = rd__target_rec(st->depth);
    const RhiLimits *lim = rhi_limits();
    if (!td || !td->withDepth || !td->depth.id || !st->ds.test.zte ||
        (st->ds.test.ztst != RD_ZTST_GEQUAL && st->ds.test.ztst != RD_ZTST_GREATER) ||
        td->zFormat != RD_ZFMT_32 || g_rd.passSamples > 1 || !lim || !lim->depthReadback ||
        td->w == 0 || td->h == 0) {
        return false;
    }
    /* GS x lands on texel (x - (2048 - w / 2)) sx - ox, a GS integer on a
     * texel's centre (rd__gs_texel_x; rd_replay.c rd__frame_group_ex) */
    s_ve.takeGeo = (RdVeDepth){NULL,
                               td->tw,
                               td->th,
                               td->tw,
                               (double)td->w * 0.5 * td->sx - td->ox + 0.5,
                               (double)td->h * 0.5 * td->sy + 0.5,
                               td->sx,
                               td->sy,
                               rd__target_z_scale(st->depth),
                               st->ds.test.ztst == RD_ZTST_GREATER};
    /* the corners the GPU rasterizes unclipped: rd_volume_bounds.c stripFits */
    const int64_t ox = (2048 - (int64_t)td->w / 2) * 16, oy = (2048 - (int64_t)td->h / 2) * 16;
    const int64_t rx = 8000 * 16 * (int64_t)td->w / td->tw,
                  ry = 8000 * 16 * (int64_t)td->h / td->th;
    s_ve.takeLim[0] = (int32_t)(ox - rx);
    s_ve.takeLim[1] = (int32_t)(oy - ry);
    s_ve.takeLim[2] = (int32_t)(ox + rx);
    s_ve.takeLim[3] = (int32_t)(oy + ry);
    s_ve.takeTarget = st->depth;
    s_ve.takeTex = td->depth.id;
    s_ve.take = true;
    return true;
}

/* the measure in flight read: its slot has come round in a later replay,
 * or (force) the GPU is idle (the self-test) */
static void harvest(bool force)
{
    if (!s_ve.pending) {
        return;
    }
    if (!force) {
        if (s_ve.mReplay == g_rd.replayCounter + 1u) {
            return; /* this replay's own copy */
        }
        if (rhi_frame_slot() % RHI_FRAMES_IN_FLIGHT != s_ve.mSlot) {
            /* a replay on the other slot: once RHI_FRAMES_IN_FLIGHT replays
             * have passed (the unit's replays need not alternate with the
             * slots: the bench interleaves its baseline), the copy is waited
             * for outright, once a measure */
            if (g_rd.replayCounter + 1u < s_ve.mReplay + RHI_FRAMES_IN_FLIGHT) {
                return;
            }
            rhi_wait_idle();
        }
    }
    s_ve.pending = false;
    const float *map = rhi_map_buffer(s_ve.buf);
    if (!map) {
        return;
    }
    RdVeDepth d = s_ve.mGeo;
    d.z = map;
    d.pitch = s_ve.pitch / 4u;
    const double t0 = rd__now_ms();
    uint32_t prisms = 0, closed = 0, empty = 0;
    uint64_t texels = 0;
    if (rd_ve_scratch_fit(&s_ve.scratch, (size_t)d.tw * d.th)) {
        for (uint32_t i = 0; i < s_ve.nM; i++) {
            const VeRec *r = &s_ve.m[i];
            VeMask *k = NULL;
            for (uint32_t j = 0; j < s_ve.nMask && !k; j++) {
                k = s_ve.mask[j].sig == r->sig ? &s_ve.mask[j] : NULL;
            }
            if (!k && s_ve.nMask < RD_VE_CACHE) {
                k = &s_ve.mask[s_ve.nMask++];
            }
            if (!k) {
                k = &s_ve.mask[0];
                for (uint32_t j = 1; j < s_ve.nMask; j++) {
                    k = s_ve.mask[j].age < k->age ? &s_ve.mask[j] : k; /* the oldest replaced */
                }
            }
            RdVeCounts c;
            if (!k || !rd_ve_measure(r->v, r->nInc, r->nDec, &d, s_ve.mLim, &s_ve.scratch, k->bits,
                                     sizeof(k->bits), s_ve.env == 2, &c)) {
                if (k) {
                    memset(k->bits, 0, sizeof(k->bits));
                    k->sig = r->sig;
                    k->empty = k->prisms = 0;
                    k->age = ++s_ve.age;
                }
                continue;
            }
            k->sig = r->sig;
            k->age = ++s_ve.age;
            k->prisms = c.prisms;
            k->empty = c.empty;
            prisms += c.prisms;
            closed += c.closed;
            empty += c.empty;
            texels += c.texels;
        }
    }
    rhi_unmap_buffer(s_ve.buf);
    const double ms = rd__now_ms() - t0;
    if (!s_ve.firstSaid && !s_ve.testing && s_ve.nM) {
        s_ve.firstSaid = true;
        rd__log("shadow prisms that hold no scene point: first measure, frame %u: %u strips, %u "
                "prisms, %u closed, %u hold no scene point, %llu texels visited in %.1f ms "
                "(reported once)",
                (unsigned)s_ve.mReplay - 1u, s_ve.nM, prisms, closed, empty,
                (unsigned long long)texels, ms);
    }
    s_veBlk.measured += s_ve.nM;
    s_ve.nM = 0;
}

static bool seenHas(uint64_t sig)
{
    for (uint32_t i = 0; i < s_ve.nSeen; i++) {
        if (s_ve.seen[i] == sig) {
            return true;
        }
    }
    return false;
}

static void seenAdd(uint64_t sig)
{
    if (seenHas(sig)) {
        return;
    }
    s_ve.seen[s_ve.seenAt] = sig;
    s_ve.seenAt = (s_ve.seenAt + 1u) % RD_VE_SEEN;
    s_ve.nSeen += s_ve.nSeen < RD_VE_SEEN ? 1u : 0u;
}

static bool record(const IcoSpriteVertex *v, const uint32_t count[2], uint64_t sig)
{
    if (s_ve.nCur >= RD_VE_STRIPS || (s_ve.nCur && s_ve.curTex != s_ve.takeTex)) {
        return false;
    }
    for (uint32_t i = 0; i < s_ve.nCur; i++) {
        if (s_ve.cur[i].sig == sig) {
            return false; /* the same strip twice in a replay: once is enough */
        }
    }
    VeRec *r = &s_ve.cur[s_ve.nCur];
    const uint32_t n = count[0] + count[1];
    if (r->cap < n) {
        IcoSpriteVertex *b = realloc(r->v, (size_t)n * sizeof(IcoSpriteVertex));
        if (!b) {
            return false;
        }
        r->v = b;
        r->cap = n;
    }
    memcpy(r->v, v, (size_t)n * sizeof(IcoSpriteVertex));
    r->sig = sig;
    r->nInc = count[0] / 3u;
    r->nDec = count[1] / 3u;
    if (s_ve.nCur == 0) {
        s_ve.curTarget = s_ve.takeTarget;
        s_ve.curTex = s_ve.takeTex;
        s_ve.curGeo = s_ve.takeGeo;
        memcpy(s_ve.curLim, s_ve.takeLim, sizeof(s_ve.curLim));
    }
    s_ve.nCur++;
    return true;
}

bool rd__vol_empty_strip(IcoSpriteVertex *v, uint32_t count[2])
{
    if (!s_ve.take) {
        return false;
    }
    s_ve.take = false;
    if (s_ve.curReplay != g_rd.replayCounter + 1u) {
        s_ve.curReplay = g_rd.replayCounter + 1u; /* a new replay: the last one's records go */
        s_ve.nCur = 0;
        harvest(false);
    }
    const uint64_t sig = rd_ve_sig(v, count[0] / 3u, count[1] / 3u);
    s_veBlk.strips++;
    s_ve.testStrips++;
    for (uint32_t j = 0; j < s_ve.nMask; j++) {
        VeMask *k = &s_ve.mask[j];
        if (k->sig != sig) {
            continue;
        }
        k->age = ++s_ve.age;
        if (k->empty == 0) {
            return false;
        }
        const uint32_t before = (count[0] + count[1]) / 3u;
        const uint32_t left = rd_ve_drop(v, count, k->bits, sizeof(k->bits));
        s_veBlk.cut++;
        s_veBlk.prisms += k->empty;
        s_veBlk.tris += before - left;
        s_ve.testDropped += k->empty;
        if (s_ve.testing) {
            return left != before;
        }
        if (!s_ve.cutSaid) {
            s_ve.cutSaid = true;
            rd__log("shadow prisms that hold no scene point: first strip drawn without them, frame "
                    "%u: %u of %u prisms, %u of %u triangles left out (reported once)",
                    (unsigned)g_rd.replayCounter, k->empty, k->prisms, before - left, before);
        }
        if (rd__tr_forced() == RD_TR_V124_VOL_EMPTY && rd__tr_bench_row()) {
            g_rdPerf.rowReplaced++; /* the bench's count of the strips cut */
        }
        return left != before;
    }
    if (seenHas(sig)) {
        record(v, count, sig); /* seen before: measured after this replay's count */
    } else {
        seenAdd(sig);
    }
    return false;
}

void rd__vol_empty_pass_ended(void)
{
    if (s_ve.nCur == 0 || s_ve.curReplay != g_rd.replayCounter + 1u) {
        return;
    }
    const uint32_t depthTex = s_ve.curTex;
    if (s_ve.pending || !(s_ve.testing ? s_ve.testArm == 1 : on())) {
        s_ve.nCur = 0; /* one measure in flight at a time */
        return;
    }
    RdTargetRec *td = rd__target_rec(s_ve.curTarget);
    const RhiCommandList cl = rd__replay_cl();
    if (!td || td->depth.id != depthTex || !cl.id) {
        s_ve.nCur = 0;
        return;
    }
    const RhiLimits *lim = rhi_limits();
    const uint32_t pa = lim && lim->copyRowPitchAlign ? lim->copyRowPitchAlign : 1u;
    const uint32_t pitch = (td->tw * 4u + pa - 1u) / pa * pa;
    const uint64_t need = (uint64_t)pitch * td->th;
    if (s_ve.buf.id && s_ve.bufSize < need) {
        rhi_destroy_buffer(s_ve.buf);
        s_ve.buf = (RhiBuffer){0};
    }
    if (!s_ve.buf.id) {
        s_ve.buf = rhi_create_buffer(&(RhiBufferDesc){need, RHI_BUF_COPY_DST | RHI_BUF_READBACK,
                                                      RHI_MEM_READBACK, "rd shadow prisms depth"});
        s_ve.bufSize = s_ve.buf.id ? need : 0u;
        if (!s_ve.buf.id) {
            s_ve.nCur = 0;
            return;
        }
    }
    /* the barrier alone (not rd__transition: the count's guard watches the
     * depth for a draw, and a copy of it changes nothing there) */
    RhiTextureBarrier b = {td->depth, td->depthState, RHI_STATE_COPY_SRC};
    if (td->depthState != RHI_STATE_COPY_SRC) {
        rhi_cmd_barrier(cl, &b, 1);
        td->depthState = RHI_STATE_COPY_SRC;
    }
    rhi_cmd_copy_texture_to_buffer(cl, td->depth, RHI_ASPECT_DEPTH, (RhiRect){0, 0, td->tw, td->th},
                                   s_ve.buf, 0, pitch);
    s_ve.pending = true;
    s_ve.mSlot = rhi_frame_slot() % RHI_FRAMES_IN_FLIGHT;
    s_ve.mReplay = g_rd.replayCounter + 1u;
    s_ve.pitch = pitch;
    s_ve.mGeo = s_ve.curGeo;
    memcpy(s_ve.mLim, s_ve.curLim, sizeof(s_ve.mLim));
    for (uint32_t i = 0; i < s_ve.nCur; i++) {
        const VeRec t = s_ve.m[i]; /* the buffers swapped, so both lists keep theirs */
        s_ve.m[i] = s_ve.cur[i];
        s_ve.cur[i] = t;
    }
    s_ve.nM = s_ve.nCur;
    s_ve.nCur = 0;
}

void rd__vol_empty_line(void)
{
    const uint64_t strips = __atomic_exchange_n(&s_veBlk.strips, 0, __ATOMIC_RELAXED);
    const uint64_t cut = __atomic_exchange_n(&s_veBlk.cut, 0, __ATOMIC_RELAXED);
    const uint64_t prisms = __atomic_exchange_n(&s_veBlk.prisms, 0, __ATOMIC_RELAXED);
    const uint64_t tris = __atomic_exchange_n(&s_veBlk.tris, 0, __ATOMIC_RELAXED);
    const uint64_t measured = __atomic_exchange_n(&s_veBlk.measured, 0, __ATOMIC_RELAXED);
    if (strips == 0) {
        return; /* off, or no volume strip: nothing to say each 10 s */
    }
    fprintf(stderr,
            "window: prisms that hold no scene point: %llu of %llu strips drawn without some "
            "prisms (%llu prisms, %llu triangles left out); %llu strips measured\n",
            (unsigned long long)cut, (unsigned long long)strips, (unsigned long long)prisms,
            (unsigned long long)tris, (unsigned long long)measured);
}

/* ------------------------------------------------------------ the self-test
 * One strip of single prisms over SCENE, Z GEQUAL against its depth cleared
 * to VE_ZC: VE_COLS prisms a band in three bands, wholly in front of the
 * depth, across it and behind it.  Replayed with the unit off (arm 0) and on
 * (arm 1: seen, measured, then drawn with the masks). */
#define VE_ZC 0x80000000u
#define VE_COLS 4
#define VE_BANDS 3
#define VE_PRISMS (VE_COLS * VE_BANDS)

static int32_t gsAt(uint32_t size, int32_t sixteenths)
{
    return (2048 - (int32_t)(size / 2)) * 16 + sixteenths;
}

static bool pushStrip(RdFrame *f, const int32_t (*xs)[6], const int32_t (*ys)[6],
                      const uint32_t (*zs)[6])
{
    const uint32_t nt = (uint32_t)VE_PRISMS * RD_VB_PRISM_TRIS;
    RdScreenVtx *v = calloc((size_t)nt * 3u, sizeof(*v));
    if (!v) {
        return false;
    }
    static bool incOf[VE_PRISMS * RD_VB_PRISM_TRIS];
    static uint8_t corner[VE_PRISMS * RD_VB_PRISM_TRIS][3];
    uint32_t nInc = 0;
    for (int p = 0; p < VE_PRISMS; p++) {
        rd_vb_prism(xs[p], ys[p], (p & 1) ? 1 : -1, &corner[p * RD_VB_PRISM_TRIS],
                    &incOf[p * RD_VB_PRISM_TRIS]);
        for (int k = 0; k < RD_VB_PRISM_TRIS; k++) {
            nInc += incOf[p * RD_VB_PRISM_TRIS + k];
        }
    }
    uint32_t at[2] = {0, nInc};
    for (uint32_t t = 0; t < nt; t++) {
        const uint32_t p = t / RD_VB_PRISM_TRIS;
        uint32_t *a = &at[incOf[t] ? 0 : 1];
        for (int j = 0; j < 3; j++) {
            RdScreenVtx *o = &v[*a * 3u + (uint32_t)j];
            const int c = corner[t][j];
            o->x = xs[p][c];
            o->y = ys[p][c];
            o->z = zs[p][c];
            o->q = 1.0f;
            const uint32_t tag = t + 1u;
            o->rgba[0] = (uint8_t)tag;
            o->rgba[1] = (uint8_t)(tag >> 8);
            o->rgba[2] = (uint8_t)(tag >> 16);
            o->rgba[3] = (uint8_t)(tag >> 24);
        }
        (*a)++;
    }
    const uint32_t bytes = nt * 3u * (uint32_t)sizeof(*v);
    const uint32_t off = rd__frame_payload(f, v, bytes);
    free(v);
    RdCmd *c = rd__st_push(f, 3, RDC_SHADOW_STRIP);
    if (!c) {
        return false;
    }
    c->b[0] = RD_SHADOW_TRIS;
    c->u[0] = nInc * 3u;
    c->u[1] = off;
    c->u[2] = bytes;
    c->u[3] = (nt - nInc) * 3u;
    return true;
}

static bool buildFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h, uint32_t step)
{
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    const uint8_t b0 = (uint8_t)(step == 8 ? 8 : 0);
    bool ok = rd__st_target(f, 3, scene, w, h);
    RdCmd *cl = ok ? rd__st_push(f, 3, RDC_CLEAR) : NULL; /* colour 0, depth VE_ZC */
    if (cl) {
        cl->u[0] = scene;
        cl->b[4] = 1;
        cl->u[1] = VE_ZC;
    }
    RdCmd *rc = NULL;
    ok = cl && rd__st_push(f, 3, RDC_TEXTURE_OFF) && rd__st_push1(f, 3, RDC_ABE, 0) &&
         rd__st_test(f, 3, RD_TEST_Z_GEQUAL) && rd__st_push1(f, 3, RDC_ZWRITE, RD_ZWRITE_OFF) &&
         (rc = rd__st_push(f, 3, RDC_SHADOW_RESET)) != NULL;
    if (!ok) {
        return false;
    }
    rc->b[0] = b0;
    static int32_t xs[VE_PRISMS][6], ys[VE_PRISMS][6];
    static uint32_t zs[VE_PRISMS][6];
    /* rd_volume_zfail.c's single prism, wide on every face */
    static const float kTop[3][2] = {{0.10f, 0.10f}, {0.55f, 0.18f}, {0.15f, 0.50f}};
    static const float kMove[3][2] = {{0.30f, 0.40f}, {0.33f, 0.36f}, {0.28f, 0.42f}};
    const int32_t cw = (int32_t)(w * 16u / VE_COLS), ch = (int32_t)(h * 16u / VE_BANDS);
    for (int p = 0; p < VE_PRISMS; p++) {
        const int band = p / VE_COLS, col = p % VE_COLS;
        const int32_t cx = cw * col, cy = ch * band;
        for (int i = 0; i < 3; i++) {
            xs[p][i] = gsAt(w, cx + (int32_t)(kTop[i][0] * (float)cw) + 7);
            ys[p][i] = gsAt(h, cy + (int32_t)(kTop[i][1] * (float)ch) + 5);
            xs[p][3 + i] = gsAt(w, cx + (int32_t)((kTop[i][0] + kMove[i][0]) * (float)cw) + 3);
            ys[p][3 + i] = gsAt(h, cy + (int32_t)((kTop[i][1] + kMove[i][1]) * (float)ch) + 11);
            const uint32_t zj = (uint32_t)i * 0x10000u;
            zs[p][i] = (band == 2 ? VE_ZC - 0x20000000u : VE_ZC + 0x30000000u) + zj;
            zs[p][3 + i] = (band == 0 ? VE_ZC + 0x20000000u : VE_ZC - 0x30000000u) + zj;
        }
    }
    if (!pushStrip(f, (const int32_t (*)[6])xs, (const int32_t (*)[6])ys,
                   (const uint32_t (*)[6])zs)) {
        return false;
    }
    RdCmd *rv = rd__st_push(f, 3, RDC_SHADOW_RESOLVE);
    if (rv) {
        rv->b[0] = b0;
    }
    return rv != NULL;
}

/* the self-test is asked: the switch, the bench's build, or the tests' row */
static bool testAsked(void)
{
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
    const bool bench = true; /* a release candidate: the bench's row can draw it */
#else
    const bool bench = false;
#endif
    return rd__vol_empty_asked() || s_ve.env == 2 || bench;
}

bool rd__vol_empty_selftest(void)
{
    envRead();
    s_ve.test = 0;
    s_ve.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !testAsked()) {
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    s_ve.test = 2;
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    RdTargetRec *t = scene ? rd__target_rec(scene) : NULL;
    if (!t || !t->withDepth || !t->color.id || !t->depth.id || t->format != RHI_FMT_RGBA8_UNORM ||
        !rhi_limits() || !rhi_limits()->depthReadback) {
        snprintf(s_ve.words, sizeof(s_ve.words),
                 "not run: no SCENE target with a depth read back to run it on");
        stateNote();
        return false;
    }
    static uint32_t owed[RD_MAX_TARGETS];
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        const RdTargetRec *o = &g_rd.targets[i];
        owed[i] = o->live && o->clearPending ? o->color.id : 0u;
    }
    const uint32_t w = t->w, h = t->h;
    const size_t texels = (size_t)w * h, size = texels * 4u;
    uint8_t *px[2] = {malloc(size), malloc(size)};
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true; /* SCENE's colour is this count's target */
    const char *err = NULL;
    uint32_t dropped = 0, measured = 0;
    static RdFrame f;
    memset(&f, 0, sizeof(f));
    if (!px[0] || !px[1]) {
        err = "no memory for its readbacks";
    } else if (!buildFrame(&f, scene, w, h, rd__shadow_disc_step())) {
        err = "could not build its frame";
    } else {
        s_ve.testing = true;
        forget();
        s_ve.testArm = 0;
        if (!rd__shadow_selftest_replay(&f, scene, px[0], size, w, h)) {
            err = "replay or readback error";
        }
        s_ve.testArm = 1;
        for (int k = 0; k < 3 && !err; k++) {
            /* 0: seen, 1: recorded and its depth copied, 2: drawn with the masks */
            s_ve.testDropped = 0;
            if (!rd__shadow_selftest_replay(&f, scene, px[1], size, w, h)) {
                err = "replay or readback error";
            } else if (k == 1) {
                measured = s_ve.pending ? s_ve.nM : 0u;
                harvest(true); /* the readback waited for the GPU */
            }
        }
        dropped = s_ve.testDropped;
        s_ve.testing = false;
        forget();
    }
    rd__frame_free(&f);
    g_rd.msaaBlocked = wasBlocked;
    rd__shadow_count_forget(); /* the count's target was SCENE */
    t->clearPending = 1;       /* the next replay starts SCENE from its clear */
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        RdTargetRec *o = &g_rd.targets[i];
        if (owed[i] && o->live && o->color.id == owed[i]) {
            o->clearPending = 1;
        }
    }
    size_t nd = 0, first = 0, lit = 0;
    if (!err) {
        for (size_t i = 0; i < texels; i++) {
            if (memcmp(&px[0][i * 4u], &px[1][i * 4u], 4) != 0 && !nd++) {
                first = i;
            }
            const uint8_t *q = &px[0][i * 4u];
            lit += (q[0] | q[1] | q[2] | q[3]) != 0;
        }
    }
    const uint32_t want = VE_COLS * (VE_BANDS - 1); /* the bands in front and behind */
    if (err) {
        snprintf(s_ve.words, sizeof(s_ve.words), "not run: %s", err);
    } else if (measured == 0) {
        snprintf(s_ve.words, sizeof(s_ve.words),
                 "not run: the strip was not measured (the gates: Z GEQUAL, a 32-bit Z, one "
                 "sample)");
    } else if (nd) {
        const uint8_t *a = &px[1][first * 4u], *b = &px[0][first * 4u];
        snprintf(s_ve.words, sizeof(s_ve.words), "failed at texel %zu, %u prisms left out", first,
                 dropped);
        rd__log("shadow prisms that hold no scene point: self-test failed: the count differs at "
                "%zu of %zu texels, the first (%zu,%zu): %02X%02X%02X%02X for %02X%02X%02X%02X, "
                "%u prisms left out%s",
                nd, texels, first % w, first / w, a[0], a[1], a[2], a[3], b[0], b[1], b[2], b[3],
                dropped, s_ve.env == 2 ? " (ICO_RD_VOL_EMPTY=sabotage)" : "");
    } else if (dropped != want) {
        snprintf(s_ve.words, sizeof(s_ve.words),
                 "failed: %u prisms left out, the %u in front of the depth and behind it asked",
                 dropped, want);
    } else if (lit == 0) {
        snprintf(s_ve.words, sizeof(s_ve.words),
                 "not run: the count is empty, the depth test did not act");
    } else {
        s_ve.test = 1;
        snprintf(s_ve.words, sizeof(s_ve.words),
                 "passed: the same count over %ux%u with the %u prisms in front of the depth "
                 "and behind it left out and the %u across it kept, %zu texels shadowed",
                 w, h, dropped, (unsigned)VE_COLS, lit);
    }
    free(px[0]);
    free(px[1]);
    stateNote();
    return s_ve.test == 1;
}
