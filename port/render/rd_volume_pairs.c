/* rd_volume_pairs.c: the shadow volumes' side quads that cancel left out
 * (rd_volume_pairs.h says what, where and how far it is exact). */
#include "rd_volume_pairs.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_blind.h" /* the blind test's arms (pairsall, v124pic) */
#include "rd_replay.h"
#include "rd_volume_fs.h"          /* the shadow count's self-test frame's replay */
#include "rd_volume_bounds_plan.h" /* rd_vb_prism, RD_VB_PRISM_TRIS */

static struct {
    bool envRead;
    int env;     /* rd__volume_pairs_env */
    int force;   /* -1, 0 off, 1 the exact form, 2 every shared pair */
    int test;    /* 0 not run, 1 passed, 2 failed: the exact form's */
    int testAll; /* the same for every shared pair (RD_VP_ALL): its bound */
    char words[400];
    char stateSaid[560];
    bool testing; /* the self-test's replays */
    int testArm;  /* 0 drawn, 1 the exact form left out, 2 every shared pair */
    bool firstSaid;
    int32_t lim[4];
    RdVpScratch scratch;
    /* the run's */
    uint64_t strips, cut, tris, dropped, pairs, quads, otherDiag, otherOrder;
    uint32_t testDropped; /* in the self-test's current replay */
} s_vp = {.force = -1};

/* the 10 s block's (__atomic: the render thread adds, the window's line takes) */
static struct {
    uint64_t strips, cut, tris, dropped, pairs, otherDiag, otherOrder;
} s_blk;

int rd__volume_pairs_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_VOLUME_PAIRS"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    if (strcmp(e, "all") == 0) {
        return 3; /* every shared pair (not exact): the bench's and the A/Bs' */
    }
    return e[0] == '0' ? 0 : 1;
}

static void envRead(void)
{
    if (!s_vp.envRead) {
        s_vp.envRead = true;
        s_vp.env = rd__volume_pairs_env(NULL);
    }
}

bool rd__volume_pairs_wanted(void)
{
    envRead();
    if (s_vp.force >= 0) {
        return s_vp.force >= 1;
    }
    if (rd__blind_pairs() >= 0) {
        return true; /* the blind test's arm: the exact form or every shared pair */
    }
    return s_vp.env >= 1 || (s_vp.env < 0 && RD_VOLUME_PAIRS_DEFAULT);
}

int rd__volume_pairs_mode(void)
{
    envRead();
    if (s_vp.testing) {
        return s_vp.testArm == 2 ? RD_VP_ALL : RD_VP_EXACT;
    }
    if (s_vp.force >= 0) {
        return s_vp.force == 2 ? RD_VP_ALL : RD_VP_EXACT;
    }
    if (rd__blind_pairs() >= 0) {
        return rd__blind_pairs() == 1 ? RD_VP_ALL : RD_VP_EXACT;
    }
    return s_vp.env == 3 ? RD_VP_ALL : RD_VP_EXACT;
}

bool rd__volume_pairs_on(void)
{
    return g_rd.hasDevice && rd__volume_pairs_wanted() &&
           (rd__volume_pairs_mode() == RD_VP_ALL ? s_vp.testAll == 1 : s_vp.test == 1);
}

bool rd__volume_pairs_testing(void)
{
    return s_vp.testing;
}

static void stateNote(void)
{
    char line[sizeof(s_vp.stateSaid)];
    const char *how = s_vp.force == 0   ? "the bench's variant: off"
                      : s_vp.force == 1 ? "the bench's variant: the exact pairs"
                      : s_vp.force == 2 ? "the bench's variant: every shared pair, not exact"
                      : s_vp.env == 0   ? "ICO_RD_VOLUME_PAIRS=0"
                      : s_vp.env == 1   ? "ICO_RD_VOLUME_PAIRS=1"
                      : s_vp.env == 2   ? "ICO_RD_VOLUME_PAIRS=sabotage"
                      : s_vp.env == 3   ? "ICO_RD_VOLUME_PAIRS=all, every shared pair, not exact"
                                        : "the build's default, on in a release";
    if (!rd__volume_pairs_wanted()) {
        snprintf(line, sizeof(line), "off (%s)", how);
    } else if (!g_rd.hasDevice) {
        snprintf(line, sizeof(line), "off (%s): no device", how);
    } else if (rd__volume_pairs_on()) {
        snprintf(line, sizeof(line), "on (%s; self-test %s)", how, s_vp.words);
    } else {
        snprintf(line, sizeof(line), "off until its self-test passes (%s; self-test %s)", how,
                 s_vp.words[0] ? s_vp.words : "not run yet");
    }
    if (strcmp(line, s_vp.stateSaid) != 0) {
        snprintf(s_vp.stateSaid, sizeof(s_vp.stateSaid), "%s", line);
        rd__log("shadow volumes' shared side quads: %s", line);
    }
}

void rd__volume_pairs_force(int v)
{
    s_vp.force = v < 0 ? -1 : v > 2 ? 2 : v;
    stateNote();
}

int rd__volume_pairs_test_state(const char **words)
{
    if (words) {
        *words = s_vp.words[0] ? s_vp.words : "not run";
    }
    return s_vp.test;
}

void rd__volume_pairs_counts(uint64_t *strips, uint64_t *cut, uint64_t *tris, uint64_t *dropped,
                             uint64_t *pairs)
{
    *strips = s_vp.strips;
    *cut = s_vp.cut;
    *tris = s_vp.tris;
    *dropped = s_vp.dropped;
    *pairs = s_vp.pairs;
}

/* rd_volume_pairs.h's "Where" (rd_volume_bounds.c's stripFits, the depth
 * format aside): the corners' limit in s_vp.lim */
static bool fits(const RdStateBlock *st)
{
    const RdTargetRec *td = rd__target_rec(st->depth);
    if (!td || !td->withDepth || !st->ds.test.zte ||
        (st->ds.test.ztst != RD_ZTST_GEQUAL && st->ds.test.ztst != RD_ZTST_GREATER) ||
        g_rd.passSamples > 1 || td->tw * 2u < td->w || td->th * 2u < td->h) {
        return false;
    }
    const int64_t ox = (2048 - (int64_t)td->w / 2) * 16, oy = (2048 - (int64_t)td->h / 2) * 16;
    const int64_t rx = 8000 * 16 * (int64_t)td->w / td->tw,
                  ry = 8000 * 16 * (int64_t)td->h / td->th;
    s_vp.lim[0] = (int32_t)(ox - rx);
    s_vp.lim[1] = (int32_t)(oy - ry);
    s_vp.lim[2] = (int32_t)(ox + rx);
    s_vp.lim[3] = (int32_t)(oy + ry);
    return true;
}

bool rd__volume_pairs_want(const RdStateBlock *st)
{
    const bool want = s_vp.testing ? s_vp.testArm >= 1 : rd__volume_pairs_on();
    if (!s_vp.testing && s_vp.force == 0 && fits(st)) {
        g_rdPerf.rowReplaced++; /* the bench's all-drawn row: a strip it drew whole */
    }
    return want && fits(st);
}

uint32_t rd__volume_pairs_cut(IcoSpriteVertex *v, uint32_t count[2])
{
    uint32_t ni = count[0] / 3u, nd = count[1] / 3u;
    const uint32_t n = ni + nd;
    RdVpStats st;
    const bool sabotage = s_vp.testing && s_vp.testArm == 1 && s_vp.env == 2;
    const uint32_t dropped =
        rd_vp_cut(v, &ni, &nd, s_vp.lim, rd__volume_pairs_mode(), sabotage, &s_vp.scratch, &st);
    if (s_vp.testing) {
        s_vp.testDropped += dropped;
    } else {
        s_vp.strips++;
        s_vp.tris += n;
        __atomic_add_fetch(&s_blk.strips, 1, __ATOMIC_RELAXED);
        __atomic_add_fetch(&s_blk.tris, n, __ATOMIC_RELAXED);
        s_vp.otherDiag += st.otherDiag;
        s_vp.otherOrder += st.otherOrder;
        __atomic_add_fetch(&s_blk.otherDiag, st.otherDiag, __ATOMIC_RELAXED);
        __atomic_add_fetch(&s_blk.otherOrder, st.otherOrder, __ATOMIC_RELAXED);
        if (s_vp.force >= 1) {
            g_rdPerf.rowReplaced += st.pairs; /* the bench's left-out rows: the pairs */
        }
        if (dropped) {
            s_vp.cut++;
            s_vp.dropped += dropped;
            s_vp.pairs += st.pairs;
            s_vp.quads += st.quads;
            __atomic_add_fetch(&s_blk.cut, 1, __ATOMIC_RELAXED);
            __atomic_add_fetch(&s_blk.dropped, dropped, __ATOMIC_RELAXED);
            __atomic_add_fetch(&s_blk.pairs, st.pairs, __ATOMIC_RELAXED);
            if (!s_vp.firstSaid) {
                s_vp.firstSaid = true;
                rd__log("shadow volumes' shared side quads: first strip cut, frame %u: %u of %u "
                        "side quads paired, %u of %u triangles left out (reported once)",
                        g_rd.replayCounter, st.pairs * 2u, st.quads, dropped, n);
            }
        }
    }
    if (dropped) {
        count[0] = ni * 3u;
        count[1] = nd * 3u;
    }
    return dropped;
}

void rd__volume_pairs_line(void)
{
    const uint64_t strips = __atomic_exchange_n(&s_blk.strips, 0, __ATOMIC_RELAXED);
    const uint64_t cut = __atomic_exchange_n(&s_blk.cut, 0, __ATOMIC_RELAXED);
    const uint64_t tris = __atomic_exchange_n(&s_blk.tris, 0, __ATOMIC_RELAXED);
    const uint64_t dropped = __atomic_exchange_n(&s_blk.dropped, 0, __ATOMIC_RELAXED);
    const uint64_t pairs = __atomic_exchange_n(&s_blk.pairs, 0, __ATOMIC_RELAXED);
    const uint64_t od = __atomic_exchange_n(&s_blk.otherDiag, 0, __ATOMIC_RELAXED);
    const uint64_t oo = __atomic_exchange_n(&s_blk.otherOrder, 0, __ATOMIC_RELAXED);
    if (strips == 0) {
        return; /* off, or no volume strip: nothing to say each 10 s */
    }
    fprintf(stderr,
            "window: volume pairs: %llu of %llu volume triangles left out (%llu side-quad pairs in "
            "%llu of %llu strips, %s; shared quads drawn as not the same primitives: %llu cut "
            "along the other diagonal, %llu with a triangle's corners in another order)\n",
            (unsigned long long)dropped, (unsigned long long)tris, (unsigned long long)pairs,
            (unsigned long long)cut, (unsigned long long)strips,
            rd__volume_pairs_mode() == RD_VP_ALL ? "every shared pair, not exact"
                                                 : "the exact pairs",
            (unsigned long long)od, (unsigned long long)oo);
}

/* ------------------------------------------------------------ the self-test
 * Three meshes of VP_GX x VP_GY grid cells, each cell two caster triangles
 * (the corners shared between neighbours, counter-clockwise), each caster
 * triangle extruded by its corners' own offsets (shared too) into
 * emitVolumeStrip's prism.  Band 0 (the top third) in front of SCENE's
 * cleared depth, band 1 across it, band 2 behind it; each mesh and its
 * extrusion inside its band. */
#define VP_ZC 0x80000000u
#define VP_GX 10
#define VP_GY 3
#define VP_BANDS 3
#define VP_CORNERS ((VP_GX + 1) * (VP_GY + 1))
#define VP_PRISMS (VP_BANDS * VP_GX * VP_GY * 2)

static int32_t gsAt(uint32_t size, int32_t sixteenths)
{
    return (2048 - (int32_t)(size / 2)) * 16 + sixteenths;
}

/* a small deterministic jitter in [-r, r] */
static int32_t jit(uint32_t i, uint32_t salt, int32_t r)
{
    uint32_t h = (i + 1u) * 0x9E3779B1u ^ salt * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return r ? (int32_t)(h % (uint32_t)(2 * r + 1)) - r : 0;
}

/* corner c of band b: top (x, y, z) and its extruded end */
static void cornerOf(int b, int c, uint32_t w, uint32_t h, int32_t top[2], int32_t bot[2],
                     uint32_t z[2])
{
    const int i = c % (VP_GX + 1), j = c / (VP_GX + 1);
    const int32_t cw = (int32_t)(w * 16u / (VP_GX + 2)), ch = (int32_t)(h * 16u / (VP_BANDS * 5));
    const int32_t x0 = cw / 2, y0 = (int32_t)(h * 16u / VP_BANDS) * b + ch / 2;
    const uint32_t k = (uint32_t)(b * VP_CORNERS + c);
    top[0] = gsAt(w, x0 + i * cw + jit(k, 1, cw / 8));
    top[1] = gsAt(h, y0 + j * ch + jit(k, 2, ch / 8));
    bot[0] = top[0] + cw * 3 / 10 + jit(k, 3, cw / 16);
    bot[1] = top[1] + ch * 12 / 100 + jit(k, 4, ch / 16); /* no cell edge's way */
    const uint32_t zj = (uint32_t)jit(k, 5, 0x40000) + 0x40000u;
    switch (b) {
    case 0: /* in front */
        z[0] = VP_ZC + 0x30000000u + zj;
        z[1] = VP_ZC + 0x20000000u + zj;
        break;
    case 1: /* across */
        z[0] = VP_ZC + 0x30000000u + zj;
        z[1] = VP_ZC - 0x30000000u + zj;
        break;
    default: /* behind */
        z[0] = VP_ZC - 0x20000000u + zj;
        z[1] = VP_ZC - 0x30000000u + zj;
        break;
    }
}

/* the frame; *across the self-test's bound for band 1 (GS pixels of its
 * side quads' edges, each quad's longer edge plus two) */
static bool buildFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h, uint32_t step,
                       uint32_t *across)
{
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    const uint8_t b0 = (uint8_t)(step == 8 ? 8 : 0);
    bool ok = rd__st_target(f, 3, scene, w, h);
    RdCmd *cl = ok ? rd__st_push(f, 3, RDC_CLEAR) : NULL;
    if (cl) {
        cl->u[0] = scene;
        cl->b[4] = 1;
        cl->u[1] = VP_ZC;
    }
    RdCmd *rc = NULL;
    ok = cl && rd__st_push(f, 3, RDC_TEXTURE_OFF) && rd__st_push1(f, 3, RDC_ABE, 0) &&
         rd__st_test(f, 3, RD_TEST_Z_GEQUAL) && rd__st_push1(f, 3, RDC_ZWRITE, RD_ZWRITE_OFF) &&
         (rc = rd__st_push(f, 3, RDC_SHADOW_RESET)) != NULL;
    if (!ok) {
        return false;
    }
    rc->b[0] = b0;
    const uint32_t nt = VP_PRISMS * RD_VB_PRISM_TRIS;
    RdScreenVtx *v = calloc((size_t)nt * 3u, sizeof(*v));
    bool *incOf = calloc(nt, sizeof(bool));
    uint8_t (*corner)[3] = calloc(nt, 3);
    int32_t (*px)[6][2] = calloc(VP_PRISMS, sizeof(*px));
    uint32_t (*pz)[6] = calloc(VP_PRISMS, sizeof(*pz));
    if (!v || !incOf || !corner || !px || !pz) {
        free(v);
        free(incOf);
        free(corner);
        free(px);
        free(pz);
        return false;
    }
    uint32_t nInc = 0;
    double edge = 0.0;
    for (int p = 0; p < VP_PRISMS; p++) {
        const int b = p / (VP_GX * VP_GY * 2), cell = (p / 2) % (VP_GX * VP_GY);
        const int ci = cell % VP_GX, cj = cell / VP_GX, half = p & 1;
        const int c00 = cj * (VP_GX + 1) + ci, c10 = c00 + 1, c01 = c00 + VP_GX + 1, c11 = c01 + 1;
        /* counter-clockwise on the screen (y down): the cell's diagonal by
         * its parity, so both cuts of a cell are seen */
        int cs[3];
        if ((ci + cj) & 1) {
            const int a[2][3] = {{c00, c01, c10}, {c10, c01, c11}};
            memcpy(cs, a[half], sizeof(cs));
        } else {
            const int a[2][3] = {{c00, c01, c11}, {c00, c11, c10}};
            memcpy(cs, a[half], sizeof(cs));
        }
        /* a third of the caster triangles turned clockwise (corners
         * reversed, from a rotated start) and extruded with the opposite
         * sign, as a caster mesh of mixed winding gives: where such a
         * triangle and a neighbour walk their shared edge the same way
         * from the same place, their two side quads there are the same two
         * primitives (the exact form's pairs) */
        int s0 = 1;
        if (jit((uint32_t)p, 6, 1) == 1) {
            const int r = jit((uint32_t)p, 7, 1) + 1;
            const int t[3] = {cs[r % 3], cs[(r + 2) % 3], cs[(r + 1) % 3]};
            memcpy(cs, t, sizeof(cs));
            s0 = -1;
        }
        int32_t xs[6], ys[6];
        for (int k = 0; k < 3; k++) {
            int32_t top[2], bot[2];
            uint32_t z[2];
            cornerOf(b, cs[k], w, h, top, bot, z);
            xs[k] = top[0];
            ys[k] = top[1];
            xs[3 + k] = bot[0];
            ys[3 + k] = bot[1];
            pz[p][k] = z[0];
            pz[p][3 + k] = z[1];
        }
        for (int k = 0; k < 6; k++) {
            px[p][k][0] = xs[k];
            px[p][k][1] = ys[k];
        }
        rd_vb_prism(xs, ys, s0, &corner[p * RD_VB_PRISM_TRIS], &incOf[p * RD_VB_PRISM_TRIS]);
        for (int k = 0; k < RD_VB_PRISM_TRIS; k++) {
            nInc += incOf[p * RD_VB_PRISM_TRIS + k];
        }
        if (b == 1) {
            /* the three side quads' longer edge, GS pixels, plus two */
            for (int k = 0; k < 3; k++) {
                const int a = k, c = (k + 1) % 3;
                const double e0 = hypot((double)(xs[c] - xs[a]), (double)(ys[c] - ys[a])) / 16.0;
                const double e1 =
                    hypot((double)(xs[3 + c] - xs[3 + a]), (double)(ys[3 + c] - ys[3 + a])) / 16.0;
                edge += ceil(e0 > e1 ? e0 : e1) + 2.0;
            }
        }
    }
    *across = (uint32_t)edge;
    uint32_t at[2] = {0, nInc};
    for (uint32_t t = 0; t < nt; t++) {
        const uint32_t p = t / RD_VB_PRISM_TRIS;
        uint32_t *a = &at[incOf[t] ? 0 : 1];
        for (int j = 0; j < 3; j++) {
            RdScreenVtx *o = &v[*a * 3u + (uint32_t)j];
            const int c = corner[t][j];
            o->x = px[p][c][0];
            o->y = px[p][c][1];
            o->z = pz[p][c];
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
    free(incOf);
    free(corner);
    free(px);
    free(pz);
    RdCmd *c = rd__st_push(f, 3, RDC_SHADOW_STRIP);
    if (!c) {
        return false;
    }
    c->b[0] = RD_SHADOW_TRIS;
    c->u[0] = nInc * 3u;
    c->u[1] = off;
    c->u[2] = bytes;
    c->u[3] = (nt - nInc) * 3u;
    RdCmd *rv = rd__st_push(f, 3, RDC_SHADOW_RESOLVE);
    if (rv) {
        rv->b[0] = b0;
    }
    return rv != NULL;
}

bool rd__volume_pairs_selftest(void)
{
    envRead();
    s_vp.test = 0;
    s_vp.testAll = 0;
    s_vp.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !(rd__volume_pairs_wanted() || rd__blind_asks_pairs())) {
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    s_vp.test = 2;
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    RdTargetRec *t = scene ? rd__target_rec(scene) : NULL;
    if (!t || !t->withDepth || !t->color.id || !t->depth.id || t->format != RHI_FMT_RGBA8_UNORM) {
        snprintf(s_vp.words, sizeof(s_vp.words), "not run: no SCENE target to run it on");
        stateNote();
        return false;
    }
    /* the targets still owed their first clear: owed it again afterwards
     * (rd_volume_fs.c rd__volume_fs_selftest says why) */
    static uint32_t owed[RD_MAX_TARGETS];
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        const RdTargetRec *o = &g_rd.targets[i];
        owed[i] = o->live && o->clearPending ? o->color.id : 0u;
    }
    const uint32_t w = t->w, h = t->h;
    const size_t texels = (size_t)w * h, size = texels * 4u;
    uint8_t *px[3] = {malloc(size), malloc(size), malloc(size)};
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true; /* SCENE's colour is this count's target */
    uint32_t dropped[3] = {0, 0, 0}, bound = 0;
    const char *err = NULL;
    static RdFrame f;
    memset(&f, 0, sizeof(f));
    if (!px[0] || !px[1] || !px[2]) {
        err = "no memory for its readbacks";
    } else if (!buildFrame(&f, scene, w, h, rd__shadow_disc_step(), &bound)) {
        err = "could not build its frame";
    } else {
        for (int arm = 0; arm < 3 && !err; arm++) {
            s_vp.testing = true;
            s_vp.testArm = arm;
            s_vp.testDropped = 0;
            const bool done = rd__shadow_selftest_replay(&f, scene, px[arm], size, w, h);
            dropped[arm] = s_vp.testDropped;
            s_vp.testing = false;
            if (!done) {
                err = "replay or readback error";
            }
        }
    }
    rd__frame_free(&f);
    s_vp.testing = false;
    g_rd.msaaBlocked = wasBlocked;
    rd__shadow_count_forget(); /* the count's target was SCENE */
    t->clearPending = 1;       /* the next replay starts SCENE from its clear */
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        RdTargetRec *o = &g_rd.targets[i];
        if (owed[i] && o->live && o->color.id == owed[i]) {
            o->clearPending = 1;
        }
    }
    /* the texels that differ from the drawn arm, by band (0 in front, 1
     * across, 2 behind): [0] the exact form's, [1] every shared pair's */
    size_t diff[2][VP_BANDS] = {{0, 0, 0}, {0, 0, 0}}, first[2][VP_BANDS] = {{0, 0, 0}, {0, 0, 0}};
    size_t lit = 0;
    if (!err) {
        const uint32_t bandH = h / VP_BANDS;
        for (size_t i = 0; i < texels; i++) {
            const uint8_t *a = &px[0][i * 4u];
            lit += (a[0] | a[1] | a[2] | a[3]) != 0;
            uint32_t band = (uint32_t)(i / w) / (bandH ? bandH : 1u);
            band = band >= VP_BANDS ? VP_BANDS - 1u : band;
            for (int f = 0; f < 2; f++) {
                if (memcmp(a, &px[1 + f][i * 4u], 4) != 0 && !diff[f][band]++) {
                    first[f][band] = i;
                }
            }
        }
    }
    const bool sabotage = s_vp.env == 2;
    s_vp.testAll = 2;
    if (err) {
        snprintf(s_vp.words, sizeof(s_vp.words), "not run: %s", err);
    } else if (dropped[1] == 0 || dropped[2] == 0 || dropped[0] != 0) {
        snprintf(s_vp.words, sizeof(s_vp.words),
                 "not run: the pairs not left out as asked, %u triangles by the exact form, %u by "
                 "every shared pair, %u drawn whole",
                 dropped[1], dropped[2], dropped[0]);
    } else if (lit == 0) {
        snprintf(s_vp.words, sizeof(s_vp.words),
                 "not run: the count is empty, the depth test did not act");
    } else if (diff[0][0] || diff[0][1] || diff[0][2]) {
        const int b = diff[0][0] ? 0 : diff[0][1] ? 1 : 2;
        const size_t at = first[0][b];
        snprintf(s_vp.words, sizeof(s_vp.words), "failed in the %s band",
                 b == 0   ? "in-front"
                 : b == 2 ? "behind"
                          : "across");
        rd__log("shadow volumes' shared side quads: self-test failed: the exact pairs left out "
                "change the count at %zu texels in front, %zu across, %zu behind, the first in the "
                "%s band (%zu,%zu)%s",
                diff[0][0], diff[0][1], diff[0][2],
                b == 0   ? "in-front"
                : b == 2 ? "behind"
                         : "across",
                at % w, at / w, sabotage ? " (ICO_RD_VOLUME_PAIRS=sabotage)" : "");
    } else {
        s_vp.test = 1;
        /* every shared pair (the bench's form): the same in front and
         * behind, across within the sliver's bound */
        s_vp.testAll = diff[1][0] || diff[1][2] || diff[1][1] > bound ? 2 : 1;
        snprintf(s_vp.words, sizeof(s_vp.words),
                 "passed: the exact pairs, %u of %u triangles left out over %ux%u, the count the "
                 "same in every band, %zu texels shadowed; every shared pair (%u left out): %zu "
                 "texels apart across (the bound %u), %zu in front or behind, %s",
                 dropped[1], (unsigned)(VP_PRISMS * RD_VB_PRISM_TRIS), w, h, lit, dropped[2],
                 diff[1][1], bound, diff[1][0] + diff[1][2],
                 s_vp.testAll == 1 ? "within" : "refused");
    }
    free(px[0]);
    free(px[1]);
    free(px[2]);
    stateNote();
    return s_vp.test == 1;
}

int rd__volume_pairs_test_all(void)
{
    return s_vp.testAll;
}

/* the self-test's frame (the tests' synthetic shadow scenes: rd_blind_test) */
bool rd__volume_pairs_test_frame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h)
{
    uint32_t across = 0;
    return buildFrame(f, scene, w, h, rd__shadow_disc_step(), &across);
}
