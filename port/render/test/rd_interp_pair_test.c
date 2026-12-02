/* rd_interp_pair_test.c: what an in-between picture keeps from its tick pair
 * (rd_interp_pair.c, rd_interp_pair.h).  Record only, no device; every frame
 * is recorded here through the renderer's own calls (no dump).
 *
 *   turn      rd__turn_apply on rd__turn_prep's keep against
 *             rdcb_blend_affine_turn, bit for bit: 600 random bone pairs
 *             (turns of 0 to 250 degrees, stretches, mirrors, singular and
 *             non-affine matrices), with and without a pivot, with no memory,
 *             the short way's, the long way's and a stray one, at seven t;
 *             the keep a hit only for the same bytes
 *   frames    one scene of four ticks (keyed sprites, one twice by its
 *             ordinal, an unkeyed one, a key in one tick only; a rigid mesh
 *             turning 25 degrees a tick; two instances of one key, one still
 *             and one moving, their order swapped at the last tick, so the
 *             pairing by place pairs them; a skinned draw whose four bones
 *             turn 10, 40, 100 and 135 degrees a tick), each pair built at
 *             alphas 0.3 (its first picture), 0, 0.5, 0.75, 0.999, 0.3, 1
 *             with ICO_RD_PAIR_EVERY's path and with the pairing kept: every
 *             frame the same bytes (lists, payload, camera, blocks, ticks'
 *             cameras); with it kept, one pairing a pair and the rest of its
 *             pictures kept (rd__pair_counts and the CPU phases' window), the
 *             bones' turns and the rigid centroids kept
 *   refused   no pairing made or kept across a camera cut, a keep frame or a
 *             dropped history (the cases that snap the frame); a new tick, a
 *             shutdown (a device restore's), frames with no serial (a dump's)
 *             and a paused game's repeated tick each pair again
 *   stale     the test's mutation (rd__pair_test_stale: a kept pairing replayed
 *             for another pair) gives another frame than the full path's, so
 *             the frames test above would catch a stale pairing
 *   centroid  a rigid mesh's centroid kept while its stream is unchanged and
 *             made again after rd_update_vu_mesh
 *   polar     the bones' polar decompositions kept by their nine doubles:
 *             rd__turn_pose against the same steps through
 *             rdcb_polar_rotation, bit for bit, over 14000 asks of 5000
 *             matrices (more than the table's 4096, so entries are taken
 *             again); a chain of three
 *             ticks' bones (p0 -> p1, p1 -> p2) takes p1's from the first
 *             pair and gives rdcb_blend_affine_turn's turns bit for bit;
 *             nothing kept under ICO_RD_PAIR_EVERY's path
 *   pivots    64 skinned meshes' bone pivots asked at two presents: all
 *             made at the first and all kept at the second (the 32-place
 *             table before kept fewer), the same doubles, the values the
 *             vertices' weighted centroid; a rewritten stream made again */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rd_camera_blend.h"
#include "rd_cpu_phase.h"
#include "rd_internal.h"
#include "rd_interp_pair.h"
#include "rd_mesh.h"
#include "rd_velocity.h"

static int failures;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* ---------------------------------------------------------------- turn */

static uint32_t s_rng = 0x2545F491u;

static double rnd(void)
{
    s_rng = s_rng * 1664525u + 1013904223u;
    return (double)(s_rng >> 8) / 16777216.0;
}

/* m (column-major) = T R(deg about axis) S */
static void affine(double *m, double deg, const double ax[3], const double sc[3],
                   const double tr[3])
{
    const double n = sqrt(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
    const double x = ax[0] / n, y = ax[1] / n, z = ax[2] / n;
    const double a = deg * 3.14159265358979323846 / 180.0, c = cos(a), s = sin(a), k = 1.0 - c;
    const double r[3][3] = {{c + x * x * k, x * y * k - z * s, x * z * k + y * s},
                            {y * x * k + z * s, c + y * y * k, y * z * k - x * s},
                            {z * x * k - y * s, z * y * k + x * s, c + z * z * k}};
    memset(m, 0, 16 * sizeof(double));
    for (int col = 0; col < 3; col++) {
        for (int row = 0; row < 3; row++) {
            m[col * 4 + row] = r[row][col] * sc[col];
        }
    }
    for (int row = 0; row < 3; row++) {
        m[12 + row] = tr[row];
    }
    m[15] = 1.0;
}

static void toQw(const double *m, float (*q)[4], double *back)
{
    for (int col = 0; col < 4; col++) {
        for (int row = 0; row < 4; row++) {
            q[col][row] = (float)m[col * 4 + row];
            back[col * 4 + row] = q[col][row];
        }
    }
}

static void testTurn(void)
{
    static const double ts[7] = {0.0, 0.125, 0.25, 0.5, 0.731, 0.999, 1.0};
    static const double turns[8] = {0.0, 5.0, 45.0, 119.0, 121.0, 170.0, 190.0, 250.0};
    uint32_t compared = 0, differ = 0, failed = 0;
    for (int n = 0; n < 600; n++) {
        double ax[3] = {rnd() - 0.5, rnd() - 0.5, rnd() - 0.5 + 0.01};
        double sp[3] = {0.5 + rnd() * 1.5, 0.5 + rnd() * 1.5, 0.5 + rnd() * 1.5};
        double tp[3] = {rnd() * 200 - 100, rnd() * 200 - 100, rnd() * 200 - 100};
        double dp[16], dc[16], mp[16], mc[16];
        const double base = rnd() * 360.0;
        affine(dp, base, ax, sp, tp);
        double sc[3] = {sp[0] * (0.9 + 0.2 * rnd()), sp[1], sp[2] * (0.9 + 0.2 * rnd())};
        double tc[3] = {tp[0] + rnd() * 20 - 10, tp[1] + rnd() * 20 - 10, tp[2]};
        const double turn = turns[n % 8] * (n & 8 ? -1.0 : 1.0);
        affine(dc, base + turn, ax, sc, tc);
        if (n % 13 == 5) {
            for (int r = 0; r < 3; r++) {
                dc[r] = -dc[r]; /* a mirror between the ticks */
            }
        }
        if (n % 17 == 3) {
            memset(dp + 4, 0, 4 * sizeof(double)); /* singular */
        }
        if (n % 19 == 7) {
            dp[3] = 0.5; /* not affine */
        }
        float fp[4][4], fc[4][4];
        toQw(dp, fp, mp);
        toQw(dc, fc, mc);
        double pivot[3] = {rnd() * 40 - 20, rnd() * 40 - 20, rnd() * 40 - 20};
        const double *pv = n % 3 == 0 ? NULL : pivot;
        /* the memory: none, the short way's, the long way's, a stray turn */
        double vs[3], o0[16], deg;
        int way;
        (void)rdcb_blend_affine_turn(mp, mc, 0.5, pv, NULL, RD_INTERP_TURN_KEEP,
                                     RD_INTERP_TURN_LONG, o0, &deg, vs, &way);
        const double as = sqrt(vs[0] * vs[0] + vs[1] * vs[1] + vs[2] * vs[2]);
        double prefer[3];
        for (int k = 0; k < 3; k++) {
            prefer[k] = n % 4 == 1 ? vs[k]
                        : n % 4 == 2
                            ? (as > 1e-9 ? -vs[k] / as * (2.0 * 3.14159265358979 - as) : 0.0)
                            : rnd() * 2.0 - 1.0;
        }
        const double *pf = n % 4 == 0 ? NULL : prefer;
        rd__turn_present();
        const RdTurnPrep *k = rd__turn_prep((const float (*)[4])fp, (const float (*)[4])fc, pv);
        if (!k) {
            CHECK(0, "no keep made");
            return;
        }
        CHECK(!k->posePDone && !k->poseCDone, "pair %d: a pose made before it was asked for", n);
        for (int i = 0; i < 7; i++) {
            double a[16], b[16], da = -1.0, db = -1.0, va[3] = {9, 9, 9}, vb[3] = {9, 9, 9};
            int wa = -1, wb = -1;
            for (int q = 0; q < 16; q++) {
                a[q] = b[q] = 1234.5; /* untouched on failure */
            }
            const int ra = rdcb_blend_affine_turn(mp, mc, ts[i], pv, pf, RD_INTERP_TURN_KEEP,
                                                  RD_INTERP_TURN_LONG, a, &da, va, &wa);
            const int rb = rd__turn_apply(k, ts[i], pf, RD_INTERP_TURN_KEEP, RD_INTERP_TURN_LONG, b,
                                          &db, vb, &wb);
            compared++;
            failed += ra == 0;
            const bool same = ra == rb && memcmp(a, b, sizeof(a)) == 0 &&
                              memcmp(&da, &db, sizeof(da)) == 0 &&
                              memcmp(va, vb, sizeof(va)) == 0 && wa == wb;
            differ += !same;
            if (!same && differ <= 5) {
                CHECK(0,
                      "pair %d (turn %.0f) at t %.3f: kept %d, way %d, %.17g degrees; "
                      "made %d, way %d, %.17g degrees",
                      n, turn, ts[i], rb, wb, db, ra, wa, da);
            }
        }
    }
    CHECK(differ == 0, "%u of %u kept turns not the made ones bit for bit", differ, compared);
    CHECK(failed > 0 && failed < compared, "the cases cover failures (%u of %u)", failed, compared);
    /* the keep: a hit for the same bytes, made again for others */
    float fp[4][4], fc[4][4];
    double dp[16], dc[16], mp[16], mc[16];
    const double ax[3] = {0, 1, 0}, s1[3] = {1, 1, 1}, t0[3] = {0, 0, 0};
    affine(dp, 0.0, ax, s1, t0);
    affine(dc, 30.0, ax, s1, t0);
    toQw(dp, fp, mp);
    toQw(dc, fc, mc);
    const double pivot[3] = {1, 2, 3};
    uint64_t made0, kept0, made1, kept1;
    rd__turn_counts(&made0, &kept0);
    rd__turn_present();
    (void)rd__turn_prep((const float (*)[4])fp, (const float (*)[4])fc, pivot);
    rd__turn_present();
    (void)rd__turn_prep((const float (*)[4])fp, (const float (*)[4])fc, pivot);
    fc[3][0] += 1.0f;
    rd__turn_present();
    (void)rd__turn_prep((const float (*)[4])fp, (const float (*)[4])fc, pivot);
    rd__turn_counts(&made1, &kept1);
    CHECK(made1 - made0 == 2 && kept1 - kept0 == 1,
          "the keep: %llu made, %llu kept (2 and 1 expected)", (unsigned long long)(made1 - made0),
          (unsigned long long)(kept1 - kept0));
    rd__pair_set_every(1);
    rd__turn_present();
    CHECK(rd__turn_prep((const float (*)[4])fp, (const float (*)[4])fc, pivot) == NULL,
          "ICO_RD_PAIR_EVERY's path keeps a turn");
    rd__pair_set_every(-1);
    printf("rd_interp_pair_test: turn: %u kept turns compared, %u of them failures of both\n",
           compared, failed);
}

/* --------------------------------------------------------------- scene */

#define TW 256
#define TH 128
#define OX ((2048 - TW / 2) * 16)
#define OY ((2048 - TH / 2) * 16)

static const char kSpriteA, kSpriteB, kSpriteC, kRigid, kInst, kSkin;

static void frameHead(void)
{
    static const uint8_t black[4] = {0, 0, 0, 0x80};
    rd_select_list(0);
    rd_set_target(rd_target(RD_TARGET_WORK0), (RdTarget){0}, TW, TH, 0);
    rd_clear_target(rd_target(RD_TARGET_WORK0), black, 0, 0);
    rd_test_gs(RD_TEST_Z_ALWAYS);
    rd_z_write(0);
    rd_blend(RD_BLEND_LERP_AS, 0x80, 0);
    rd_pabe(0);
    rd_fba(0);
    rd_texture_off();
}

static void sprite(int x0, int y0, int x1, int y1, const uint8_t c[4], RdKey key)
{
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    v[0].x = OX + x0 * 16;
    v[0].y = OY + y0 * 16;
    v[1].x = OX + x1 * 16;
    v[1].y = OY + y1 * 16;
    v[0].q = v[1].q = 1.0f;
    memcpy(v[0].rgba, c, 4);
    memcpy(v[1].rgba, c, 4);
    rd_screen_prims(RD_PRIM_SPRITES, v, 2, RD_SPACE_UI, 0, key);
}

/* a PRELIT mesh's stream: three vertices from (x, 0, 0) by (10, 7, 3) */
static void rigidStream(float (*qw)[4], float x)
{
    memset(qw, 0, 10 * sizeof(qw[0]));
    const uint32_t tag = 0x8003u;
    memcpy(&qw[0][0], &tag, 4);
    for (int k = 0; k < 3; k++) {
        qw[1 + k * 3][0] = (float)(k * 10) + x;
        qw[1 + k * 3][1] = (float)(k * 7);
        qw[1 + k * 3][2] = (float)(k * 3);
        qw[1 + k * 3][3] = 1.0f;
        qw[1 + k * 3 + 1][3] = k == 0 ? 0.0f : 1.0f; /* ST.w: the strip flag */
        qw[1 + k * 3 + 2][0] = 128.0f;
    }
}

static RdMesh makeRigid(float x)
{
    float qw[10][4];
    rigidStream(qw, x);
    const RdVuBatchDesc bd = {0, 0, 0};
    RdVuMeshDesc md;
    memset(&md, 0, sizeof(md));
    md.qw = (const float (*)[4])qw;
    md.qwCount = 10;
    md.qwPerVertex = RD_VU_QW_PRELIT;
    md.batchCount = 1;
    md.batches = &bd;
    return rd_create_vu_mesh(&md);
}

/* three vertices bound to the four bones two each (v0: 0 and 1, v1: 2 and
 * 3, v2: 0 and 3), so every bone has a pivot */
static RdMesh makeSkin(void)
{
    float qw[1 + 3 * 5][4];
    static const float pos[3][3] = {
        {0.0f, -10.0f, 0.0f}, {10.0f, -12.0f, 4.0f}, {-6.0f, 8.0f, 2.0f}};
    static const uint32_t bone[3][2] = {{0, 1}, {2, 3}, {0, 3}};
    memset(qw, 0, sizeof(qw));
    const uint32_t tag = 0x8003u;
    memcpy(&qw[0][0], &tag, 4);
    for (int k = 0; k < 3; k++) {
        qw[1 + k * 5][0] = pos[k][0];
        qw[1 + k * 5][1] = pos[k][1];
        qw[1 + k * 5][2] = pos[k][2];
        qw[1 + k * 5][3] = 1.0f;
        qw[1 + k * 5 + 3][3] = k == 0 ? 0.0f : 1.0f;
        const uint32_t a0 = 16u + 4u * bone[k][0], a1 = 16u + 4u * bone[k][1];
        memcpy(&qw[1 + k * 5 + 2][0], &a0, 4);
        qw[1 + k * 5 + 2][1] = 0.5f;
        memcpy(&qw[1 + k * 5 + 2][2], &a1, 4);
        qw[1 + k * 5 + 2][3] = 0.5f;
    }
    const RdVuBatchDesc bd = {0, 0, 0};
    RdVuMeshDesc md;
    memset(&md, 0, sizeof(md));
    md.qw = (const float (*)[4])qw;
    md.qwCount = 16;
    md.qwPerVertex = RD_VU_QW_SKIN;
    md.batchCount = 1;
    md.batches = &bd;
    return rd_create_vu_mesh(&md);
}

static RdMesh s_rigid, s_skin;

static void identity(float (*m)[4], int at)
{
    for (int c = 0; c < 4; c++) {
        for (int r = 0; r < 4; r++) {
            m[at + c][r] = c == r ? 1.0f : 0.0f;
        }
    }
}

/* a PRELIT draw of mesh with S the identity, its model to screen turned deg
 * about y and placed at (x, y, 0) */
static void rigidDraw(RdMesh mesh, double deg, float x, float y, RdKey key)
{
    RdVuDraw d;
    memset(&d, 0, sizeof(d));
    d.prog = RD_PROG_PRELIT;
    d.code = 32;
    identity(d.vu.mem, 4);
    identity(d.vu.mem, 12);
    identity(d.vu.mem, 16);
    identity(d.vu.mem, 20);
    identity(d.vu.mem, 24);
    const double a = deg * 3.14159265358979323846 / 180.0;
    d.vu.mem[16][0] = (float)cos(a);
    d.vu.mem[16][2] = (float)-sin(a);
    d.vu.mem[18][0] = (float)sin(a);
    d.vu.mem[18][2] = (float)cos(a);
    d.vu.mem[19][0] = x;
    d.vu.mem[19][1] = y;
    rd_select_list(0);
    rd_draw_vu_mesh(mesh, &d, key);
}

static void skinDraw(int tick, RdKey key)
{
    static const double rate[4] = {10.0, 40.0, 100.0, 135.0};
    static const double axes[4][3] = {{0, 1, 0}, {1, 0, 0}, {0.3, 0.9, 0.1}, {0, 0, 1}};
    static float bones[16][4];
    for (int b = 0; b < 4; b++) {
        double m[16];
        const double s1[3] = {1.0, 1.0 + 0.01 * b, 1.0};
        const double tr[3] = {5.0 * b + 2.0 * tick, -3.0 * tick, 1.0 * b};
        affine(m, rate[b] * tick, axes[b], s1, tr);
        for (int c = 0; c < 4; c++) {
            for (int r = 0; r < 4; r++) {
                bones[b * 4 + c][r] = (float)m[c * 4 + r];
            }
        }
    }
    RdVuDraw d;
    memset(&d, 0, sizeof(d));
    identity(d.vu.mem, 4);
    identity(d.vu.mem, 12);
    identity(d.vu.mem, 16);
    identity(d.vu.mem, 20);
    identity(d.vu.mem, 24);
    d.prog = RD_PROG_SKIN;
    d.code = 24;
    d.bones = (const float (*)[4])bones;
    d.boneQw = 16;
    rd_select_list(0);
    rd_draw_vu_mesh(s_skin, &d, key);
}

/* the scene's tick: sprites, the rigid mesh, the instances, the skin */
static void recordScene(int tick)
{
    static const uint8_t c0[4] = {200, 40, 0, 0x80}, grey[4] = {90, 90, 90, 0x80};
    rd_begin_frame();
    frameHead();
    sprite(4 * tick, 8, 4 * tick + 32, 40, c0, RD_KEY(&kSpriteA, 0, 0));
    sprite(10 + tick, 50, 20 + tick, 60, grey, RD_KEY(&kSpriteB, 0, 0));
    sprite(10 + 2 * tick, 70, 20 + 2 * tick, 80, grey, RD_KEY(&kSpriteB, 0, 0));
    sprite(100 + tick, 90, 110 + tick, 100, grey, 0);
    if (tick == 3) {
        sprite(200, 8, 240, 40, grey, RD_KEY(&kSpriteC, 0, 0)); /* this tick only */
    }
    rigidDraw(s_rigid, 25.0 * tick, 2048.0f, 2048.0f, RD_KEY(&kRigid, 0, 32));
    /* the instances: one still, one moving 3 units a tick; swapped at tick 4 */
    const RdKey ki = RD_KEY(&kInst, 0, 32);
    const float still = 1000.0f, moving = 1600.0f + 3.0f * (float)tick;
    if (tick == 4) {
        rigidDraw(s_rigid, 0.0, moving, 2048.0f, ki);
        rigidDraw(s_rigid, 0.0, still, 2048.0f, ki);
    } else {
        rigidDraw(s_rigid, 0.0, still, 2048.0f, ki);
        rigidDraw(s_rigid, 0.0, moving, 2048.0f, ki);
    }
    skinDraw(tick, RD_KEY(&kSkin, 0, 24));
    rd_end_frame(0);
}

/* the bytes of a built frame the walk reads (not its number or serial) */
typedef struct Snap {
    uint8_t *b;
    size_t n, cap;
} Snap;

static void snapPut(Snap *s, const void *p, size_t n)
{
    if (s->n + n > s->cap) {
        size_t cap = s->cap ? s->cap : 4096;
        while (cap < s->n + n) {
            cap *= 2;
        }
        uint8_t *q = realloc(s->b, cap);
        if (!q) {
            abort();
        }
        s->b = q;
        s->cap = cap;
    }
    if (n) {
        memcpy(s->b + s->n, p, n);
    }
    s->n += n;
}

static Snap snapOf(const RdFrame *f)
{
    Snap s = {0};
    const uint32_t none = 0xFFFFFFFFu;
    if (!f) {
        snapPut(&s, &none, 4);
        return s;
    }
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        snapPut(&s, &f->lists[l].count, 4);
        snapPut(&s, f->lists[l].cmds, (size_t)f->lists[l].count * sizeof(RdCmd));
    }
    snapPut(&s, &f->payloadSize, 4);
    snapPut(&s, f->payload, f->payloadSize);
    snapPut(&s, &f->hasCamera, 4);
    snapPut(&s, &f->camera, sizeof(f->camera));
    snapPut(&s, &f->hasVu, 4);
    if (f->hasVu) {
        snapPut(&s, &f->vu, sizeof(f->vu));
    }
    snapPut(&s, &f->hasTickCams, 4);
    snapPut(&s, f->tickCams, sizeof(f->tickCams));
    snapPut(&s, &f->textItems, 4);
    snapPut(&s, &f->startState, sizeof(f->startState));
    return s;
}

static const float kAlphas[7] = {0.3f, 0.0f, 0.5f, 0.75f, 0.999f, 0.3f, 1.0f};

#define SCENE_PICTURES (3 * 7)

/* the scene's four ticks, each pair at kAlphas (the first its first
 * picture); every frame's bytes into out */
static void runScene(int every, Snap *out, RdInterpStats *stats)
{
    rd__pair_set_every(every);
    rd__interp_shutdown(); /* both runs from the same history */
    rd__velocity_forget(); /* the motion vectors' picture before too */
    int k = 0;
    for (int tick = 1; tick <= 4; tick++) {
        recordScene(tick);
        if (tick == 1) {
            continue;
        }
        for (int a = 0; a < 7; a++, k++) {
            const RdFrame *f =
                rd__interp_frame(rd__prev_frame(), rd__last_frame(), kAlphas[a], a == 0, &stats[k]);
            out[k] = snapOf(f);
        }
    }
    rd__pair_set_every(-1);
}

static void testFrames(void)
{
    static Snap full[SCENE_PICTURES], kept[SCENE_PICTURES];
    static RdInterpStats fullSt[SCENE_PICTURES], keptSt[SCENE_PICTURES];
    uint64_t made0, kept0, made1, kept1, made2, kept2, tm0, tk0, tm1, tk1, cm0, ck0, cm1, ck1;
    RdCpuWindow w;
    rd_cpu_phase_take(&w); /* empty */
    rd__pair_counts(&made0, &kept0);
    runScene(1, full, fullSt);
    rd__pair_counts(&made1, &kept1);
    rd_cpu_phase_take(&w);
    CHECK(made1 - made0 == 18 && kept1 - kept0 == 0 && w.pairings == 18 && w.paired == 18,
          "ICO_RD_PAIR_EVERY's path: %llu pairings made, %llu kept (18 and 0 expected); the "
          "window %llu of %llu",
          (unsigned long long)(made1 - made0), (unsigned long long)(kept1 - kept0),
          (unsigned long long)w.pairings, (unsigned long long)w.paired);
    rd__turn_counts(&tm0, &tk0);
    rd__interp_centroid_counts(&cm0, &ck0);
    runScene(0, kept, keptSt);
    rd__pair_counts(&made2, &kept2);
    rd__turn_counts(&tm1, &tk1);
    rd__interp_centroid_counts(&cm1, &ck1);
    rd_cpu_phase_take(&w);
    /* three pairs of six blended pictures (alpha 1 blends nothing): one
     * pairing a pair, the five later pictures kept */
    CHECK(made2 - made1 == 3 && kept2 - kept1 == 15 && w.pairings == 3 && w.paired == 18,
          "kept: %llu pairings made, %llu pictures kept (3 and 15 expected); the window: %llu "
          "pairings made for %llu blended pictures",
          (unsigned long long)(made2 - made1), (unsigned long long)(kept2 - kept1),
          (unsigned long long)w.pairings, (unsigned long long)w.paired);
    CHECK(tk1 > tk0 && tm1 > tm0, "the bones' turns: %llu made, %llu kept",
          (unsigned long long)(tm1 - tm0), (unsigned long long)(tk1 - tk0));
    CHECK(ck1 > ck0, "the rigid centroids: %llu made, %llu kept", (unsigned long long)(cm1 - cm0),
          (unsigned long long)(ck1 - ck0));
    uint32_t same = 0, rotated = 0, placed = 0, lerped = 0, snapped = 0;
    for (int k = 0; k < SCENE_PICTURES; k++) {
        const bool eq = full[k].n == kept[k].n && memcmp(full[k].b, kept[k].b, full[k].n) == 0;
        same += eq;
        if (!eq) {
            size_t at = 0;
            while (at < full[k].n && at < kept[k].n && full[k].b[at] == kept[k].b[at]) {
                at++;
            }
            CHECK(0,
                  "picture %d (pair %d, alpha %.3f): kept %zu bytes, full %zu, first "
                  "difference at byte %zu",
                  k, k / 7 + 1, (double)kAlphas[k % 7], kept[k].n, full[k].n, at);
        }
        CHECK(memcmp(&fullSt[k], &keptSt[k], sizeof(RdInterpStats)) == 0,
              "picture %d: the stats differ (lerped %u / %u, placed %u / %u)", k, keptSt[k].lerped,
              fullSt[k].lerped, keptSt[k].placed, fullSt[k].placed);
        rotated += keptSt[k].rotated;
        placed += keptSt[k].placed;
        lerped += keptSt[k].lerped;
        snapped += keptSt[k].turnSnap;
        free(full[k].b);
        free(kept[k].b);
    }
    /* the scene covers what it is for: turns, the pairing by place, a turn
     * over the snap */
    CHECK(rotated > 0 && placed > 0 && lerped > 0 && snapped > 0,
          "the scene: %u rotated, %u placed, %u blended, %u turns snapped", rotated, placed, lerped,
          snapped);
    printf("rd_interp_pair_test: frames: %u of %d pictures the same bytes; %llu pairings for "
           "%llu kept pictures; %llu turns kept of %llu; %llu centroids kept of %llu\n",
           same, SCENE_PICTURES, (unsigned long long)(made2 - made1),
           (unsigned long long)(kept2 - kept1), (unsigned long long)(tk1 - tk0),
           (unsigned long long)(tk1 - tk0 + tm1 - tm0), (unsigned long long)(ck1 - ck0),
           (unsigned long long)(ck1 - ck0 + cm1 - cm0));
}

/* ------------------------------------------------------------ refused */

static void counts(uint64_t *made, uint64_t *kept)
{
    rd__pair_counts(made, kept);
}

static uint32_t present(float alpha, int first)
{
    RdInterpStats st;
    (void)rd__interp_frame(rd__prev_frame(), rd__last_frame(), alpha, first, &st);
    return st.snap;
}

static void testRefused(void)
{
    uint64_t m0, k0, m1, k1;
    rd__interp_shutdown();
    recordScene(1);
    recordScene(2);
    counts(&m0, &k0);
    (void)present(0.4f, 1);
    (void)present(0.6f, 0);
    counts(&m1, &k1);
    CHECK(m1 - m0 == 1 && k1 - k0 == 1, "a pair: %llu made, %llu kept",
          (unsigned long long)(m1 - m0), (unsigned long long)(k1 - k0));
    /* a new tick pairs again */
    recordScene(3);
    counts(&m0, &k0);
    (void)present(0.5f, 1);
    counts(&m1, &k1);
    CHECK(m1 - m0 == 1 && k1 == k0, "a new tick: %llu made, %llu kept",
          (unsigned long long)(m1 - m0), (unsigned long long)(k1 - k0));
    /* a camera cut: the frame snaps, nothing paired */
    rd_begin_frame();
    frameHead();
    rd_camera_cut();
    rd_end_frame(0);
    counts(&m0, &k0);
    const uint32_t cut = present(0.5f, 1);
    counts(&m1, &k1);
    CHECK(cut == RD_SNAP_CUT && m1 == m0 && k1 == k0, "a cut: snap %u, %llu made, %llu kept", cut,
          (unsigned long long)(m1 - m0), (unsigned long long)(k1 - k0));
    /* a keep frame */
    recordScene(4);
    rd_begin_frame();
    frameHead();
    rd_end_frame(1);
    counts(&m0, &k0);
    const uint32_t keep = present(0.5f, 1);
    counts(&m1, &k1);
    CHECK(keep == RD_SNAP_KEEP && m1 == m0 && k1 == k0, "a keep frame: snap %u, %llu made", keep,
          (unsigned long long)(m1 - m0));
    /* the history dropped (a resize, the targets recreated) */
    recordScene(5);
    recordScene(6);
    g_rd.interpFloor = rd__last_frame()->number;
    counts(&m0, &k0);
    const uint32_t hist = present(0.5f, 1);
    counts(&m1, &k1);
    g_rd.interpFloor = 0;
    CHECK(hist == RD_SNAP_HISTORY && m1 == m0 && k1 == k0, "a history drop: snap %u, %llu made",
          hist, (unsigned long long)(m1 - m0));
    /* a shutdown (a device restore's) forgets the pairing */
    counts(&m0, &k0);
    (void)present(0.5f, 1);
    rd__interp_shutdown();
    (void)present(0.5f, 0);
    counts(&m1, &k1);
    CHECK(m1 - m0 == 2 && k1 == k0, "a shutdown between two pictures: %llu made, %llu kept",
          (unsigned long long)(m1 - m0), (unsigned long long)(k1 - k0));
    /* frames with no serial (a dump's): paired at every picture */
    RdFrame p = *rd__prev_frame(), c = *rd__last_frame();
    p.serial = c.serial = 0;
    counts(&m0, &k0);
    (void)rd__interp_frame(&p, &c, 0.25f, 1, NULL);
    (void)rd__interp_frame(&p, &c, 0.5f, 0, NULL);
    counts(&m1, &k1);
    CHECK(m1 - m0 == 2 && k1 == k0, "frames with no serial: %llu made, %llu kept",
          (unsigned long long)(m1 - m0), (unsigned long long)(k1 - k0));
    /* a paused game's tick drawn again the same: its own pair */
    recordScene(6);
    counts(&m0, &k0);
    (void)present(0.5f, 1);
    (void)present(0.7f, 0);
    counts(&m1, &k1);
    CHECK(m1 - m0 == 1 && k1 - k0 == 1, "the same tick again: %llu made, %llu kept",
          (unsigned long long)(m1 - m0), (unsigned long long)(k1 - k0));
}

/* --------------------------------------------------------------- stale */

static void testStale(void)
{
    /* a pair paired in order (the instances in one order at both ticks),
     * then one whose instances swapped places in the list: the same lists'
     * shape and keyed draws, another pairing (by place: crossed) */
    rd__interp_shutdown();
    recordScene(5);
    recordScene(6);
    (void)present(0.3f, 1);
    recordScene(4);
    uint64_t m0, k0, m1, k1;
    counts(&m0, &k0);
    rd__pair_test_stale(true);
    Snap stale = snapOf(rd__interp_frame(rd__prev_frame(), rd__last_frame(), 0.5f, 1, NULL));
    rd__pair_test_stale(false);
    counts(&m1, &k1);
    CHECK(k1 - k0 == 1 && m1 == m0, "the mutation replayed the pairing (%llu kept, %llu made)",
          (unsigned long long)(k1 - k0), (unsigned long long)(m1 - m0));
    rd__pair_set_every(1);
    Snap full = snapOf(rd__interp_frame(rd__prev_frame(), rd__last_frame(), 0.5f, 0, NULL));
    rd__pair_set_every(-1);
    CHECK(stale.n != full.n || memcmp(stale.b, full.b, full.n) != 0,
          "a stale pairing gave the full path's bytes: the frames test could not catch it");
    free(stale.b);
    free(full.b);
}

/* ------------------------------------------------------------ centroid */

static void testCentroid(void)
{
    RdMesh m = makeRigid(0.0f);
    double a[3], b[3], c[3];
    uint64_t made0, kept0, made1, kept1;
    rd__interp_centroid_counts(&made0, &kept0);
    const bool okA = rd__interp_mesh_centroid(m.id, a);
    const bool okB = rd__interp_mesh_centroid(m.id, b);
    rd__interp_centroid_counts(&made1, &kept1);
    CHECK(okA && okB && memcmp(a, b, sizeof(a)) == 0 && made1 - made0 == 1 && kept1 - kept0 == 1,
          "asked twice: %llu made, %llu kept, the same %d", (unsigned long long)(made1 - made0),
          (unsigned long long)(kept1 - kept0), memcmp(a, b, sizeof(a)) == 0);
    CHECK(fabs(a[0] - 10.0) < 1e-9 && fabs(a[1] - 7.0) < 1e-9 && fabs(a[2] - 3.0) < 1e-9,
          "the centroid %g %g %g, 10 7 3 expected", a[0], a[1], a[2]);
    float qw[10][4];
    rigidStream(qw, 6.0f);
    CHECK(rd_update_vu_mesh(m, (const float (*)[4])qw), "the mesh rewritten");
    const bool okC = rd__interp_mesh_centroid(m.id, c);
    uint64_t made2, kept2;
    rd__interp_centroid_counts(&made2, &kept2);
    CHECK(okC && fabs(c[0] - 16.0) < 1e-9 && made2 - made1 == 1 && kept2 == kept1,
          "after a rewrite: %g (16 expected), %llu made, %llu kept", c[0],
          (unsigned long long)(made2 - made1), (unsigned long long)(kept2 - kept1));
    rd_destroy_vu_mesh(m);
}

/* --------------------------------------------------------------- polar */

/* rd__turn_pose's steps through rdcb_polar_rotation itself (the made form) */
static bool poseMade(const double *m, double q[4])
{
    double a[3][3], r[3][3];
    if (!rdcb_is_affine(m)) {
        return false;
    }
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            a[i][j] = m[j * 4 + i];
        }
    }
    if (!rdcb_polar_rotation((const double (*)[3])a, r)) {
        return false;
    }
    if (rdcb_det3((const double (*)[3])r) < 0.0) {
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++) {
                r[i][j] = -r[i][j];
            }
        }
    }
    rdcb_quat_from_rot((const double (*)[3])r, q);
    return isfinite(q[0]) && isfinite(q[1]) && isfinite(q[2]) && isfinite(q[3]);
}

#define POLAR_MATS 5000
#define POLAR_ASKS (2 * POLAR_MATS + 4000)

static void testPolar(void)
{
    static double mats[POLAR_MATS][16];
    for (int n = 0; n < POLAR_MATS; n++) {
        const double ax[3] = {rnd() - 0.5, rnd() - 0.5, rnd() - 0.5 + 0.01};
        const double sc[3] = {0.5 + rnd() * 1.5, 0.5 + rnd() * 1.5, 0.5 + rnd() * 1.5};
        const double tr[3] = {rnd() * 200 - 100, rnd() * 200 - 100, rnd() * 200 - 100};
        double d[16];
        float f[4][4];
        affine(d, rnd() * 360.0, ax, sc, tr);
        if (n % 11 == 4) {
            memset(d + 4, 0, 4 * sizeof(double)); /* singular */
        }
        toQw(d, f, mats[n]); /* the doubles of a recorded bone's floats */
    }
    uint64_t asked0, kept0, asked1, kept1;
    rd__polar_counts(&asked0, &kept0);
    uint32_t differ = 0, failed = 0;
    for (int ask = 0; ask < POLAR_ASKS; ask++) {
        if (ask % 40 == 0) {
            rd__turn_present(); /* a picture: the table's age */
        }
        /* each matrix asked twice in a row, then asked again much later
           (after more matrices than the table holds) */
        const int n =
            ask < 2 * POLAR_MATS ? ask / 2 : (int)((uint32_t)ask * 7919u % (uint32_t)POLAR_MATS);
        double qa[4] = {9, 9, 9, 9}, qb[4] = {9, 9, 9, 9};
        const bool ra = poseMade(mats[n], qa);
        const bool rb = rd__turn_pose(mats[n], qb);
        failed += !ra;
        if (ra != rb || (ra && memcmp(qa, qb, sizeof(qa)) != 0)) {
            if (++differ <= 5) {
                CHECK(0, "ask %d (matrix %d): made %d, through the keep %d", ask, n, ra, rb);
            }
        }
    }
    rd__polar_counts(&asked1, &kept1);
    CHECK(differ == 0, "%u of %d poses through the keep not the made ones bit for bit", differ,
          POLAR_ASKS);
    CHECK(failed > 0 && failed < POLAR_ASKS, "the asks cover singular matrices (%u)", failed);
    CHECK(asked1 - asked0 == POLAR_ASKS && kept1 - kept0 >= POLAR_MATS &&
              kept1 - kept0 < asked1 - asked0,
          "the keep answered %llu of %llu asks", (unsigned long long)(kept1 - kept0),
          (unsigned long long)(asked1 - asked0));
    /* a chain of three ticks: the second pair's prev is the first's cur */
    const double ax[3] = {0.3, 1, 0.2}, s1[3] = {1, 1.2, 0.9}, t0[3] = {1, 2, 3};
    double d0[16], d1[16], d2[16], m0[16], m1[16], m2[16];
    float f0[4][4], f1[4][4], f2[4][4];
    affine(d0, 10.0, ax, s1, t0);
    affine(d1, 40.0, ax, s1, t0);
    affine(d2, 75.0, ax, s1, t0);
    toQw(d0, f0, m0);
    toQw(d1, f1, m1);
    toQw(d2, f2, m2);
    const double pivot[3] = {0.5, -1, 2};
    rd__turn_present();
    const RdTurnPrep *k1 = rd__turn_prep((const float (*)[4])f0, (const float (*)[4])f1, pivot);
    rd__polar_counts(&asked0, &kept0);
    rd__turn_present();
    const RdTurnPrep *k2 = rd__turn_prep((const float (*)[4])f1, (const float (*)[4])f2, pivot);
    rd__polar_counts(&asked1, &kept1);
    CHECK(k1 && k2 && asked1 - asked0 == 2 && kept1 - kept0 == 1,
          "the chain's second pair: %llu asked, %llu kept (2 and 1 expected)",
          (unsigned long long)(asked1 - asked0), (unsigned long long)(kept1 - kept0));
    for (int i = 0; k2 && i < 5; i++) {
        const double t = i * 0.25;
        double a[16], b[16], da, db, va[3], vb[3];
        int wa, wb;
        const int ra = rdcb_blend_affine_turn(m1, m2, t, pivot, NULL, RD_INTERP_TURN_KEEP,
                                              RD_INTERP_TURN_LONG, a, &da, va, &wa);
        const int rb =
            rd__turn_apply(k2, t, NULL, RD_INTERP_TURN_KEEP, RD_INTERP_TURN_LONG, b, &db, vb, &wb);
        CHECK(ra == rb && ra && memcmp(a, b, sizeof(a)) == 0 && memcmp(&da, &db, sizeof(da)) == 0,
              "the chain's second pair at t %.2f: kept %d, made %d", t, rb, ra);
    }
    /* ICO_RD_PAIR_EVERY's path: nothing asked of the keep */
    rd__pair_set_every(1);
    double q[4];
    rd__polar_counts(&asked0, &kept0);
    (void)rd__turn_pose(m1, q);
    rd__polar_counts(&asked1, &kept1);
    rd__pair_set_every(-1);
    CHECK(asked1 == asked0 && kept1 == kept0, "ICO_RD_PAIR_EVERY's path asked the keep");
    printf("rd_interp_pair_test: polar: %d poses compared, %llu asks kept since the start\n",
           POLAR_ASKS, (unsigned long long)kept1);
}

/* -------------------------------------------------------------- pivots */

#define PIVOT_MESHES 64

/* three vertices, each bound to bone 0 alone (weight 1), from (dx, -100, 0) */
static void pivotSkinQw(float (*qw)[4], float dx)
{
    static const float pos[3][3] = {
        {0.0f, -100.0f, 0.0f}, {10.0f, -100.0f, 0.0f}, {0.0f, -90.0f, 0.0f}};
    memset(qw, 0, 16 * sizeof(qw[0]));
    const uint32_t tag = 0x8003u;
    memcpy(&qw[0][0], &tag, 4);
    for (int k = 0; k < 3; k++) {
        qw[1 + k * 5][0] = pos[k][0] + dx;
        qw[1 + k * 5][1] = pos[k][1];
        qw[1 + k * 5][2] = pos[k][2];
        qw[1 + k * 5][3] = 1.0f;
        qw[1 + k * 5 + 3][3] = k == 0 ? 0.0f : 1.0f;
        const uint32_t addr = 16u;
        memcpy(&qw[1 + k * 5 + 2][0], &addr, 4);
        qw[1 + k * 5 + 2][1] = 1.0f;
        memcpy(&qw[1 + k * 5 + 2][2], &addr, 4);
    }
}

static RdMesh pivotSkin(float dx)
{
    float qw[16][4];
    pivotSkinQw(qw, dx);
    const RdVuBatchDesc bd = {0, 0, 0};
    RdVuMeshDesc md;
    memset(&md, 0, sizeof(md));
    md.qw = (const float (*)[4])qw;
    md.qwCount = 16;
    md.qwPerVertex = RD_VU_QW_SKIN;
    md.batchCount = 1;
    md.batches = &bd;
    return rd_create_vu_mesh(&md);
}

/* bone 0's pivot is (10 / 3 + dx, -290 / 3, 0) of weight 3, bone 1 none */
static bool pivotAt(const double (*p)[4], float dx)
{
    return p && fabs(p[0][0] - (10.0 / 3.0 + dx)) < 1e-9 && fabs(p[0][1] + 290.0 / 3.0) < 1e-9 &&
           p[0][2] == 0.0 && p[0][3] == 3.0 && p[1][3] == 0.0;
}

static void testPivots(void)
{
    static double first[PIVOT_MESHES][4];
    RdMesh m[PIVOT_MESHES];
    for (int i = 0; i < PIVOT_MESHES; i++) {
        m[i] = pivotSkin((float)i);
        CHECK(m[i].id != 0, "skinned mesh %d", i);
    }
    uint64_t made0, kept0, made1, kept1, made2, kept2;
    rd__interp_pivot_counts(&made0, &kept0);
    rd__interp_pivots_present();
    for (int i = 0; i < PIVOT_MESHES; i++) {
        const double (*p)[4] = rd__interp_skin_pivots(m[i].id);
        CHECK(pivotAt(p, (float)i), "mesh %d: its pivot the vertices' centroid", i);
        if (p) {
            memcpy(first[i], p[0], sizeof(first[i]));
        }
    }
    rd__interp_pivot_counts(&made1, &kept1);
    rd__interp_pivots_present();
    int same = 0;
    for (int i = 0; i < PIVOT_MESHES; i++) {
        const double (*p)[4] = rd__interp_skin_pivots(m[i].id);
        same += p && memcmp(first[i], p[0], sizeof(first[i])) == 0;
    }
    rd__interp_pivot_counts(&made2, &kept2);
    CHECK(made1 - made0 == PIVOT_MESHES && kept1 == kept0,
          "the first present: %llu made, %llu kept", (unsigned long long)(made1 - made0),
          (unsigned long long)(kept1 - kept0));
    CHECK(kept2 - kept1 == PIVOT_MESHES && made2 == made1 && same == PIVOT_MESHES,
          "the second present: %llu kept, %llu made (%d and 0 expected), %d the same",
          (unsigned long long)(kept2 - kept1), (unsigned long long)(made2 - made1), PIVOT_MESHES,
          same);
    /* a rewritten stream: made again, moved */
    float qw[16][4];
    pivotSkinQw(qw, 500.0f);
    CHECK(rd_update_vu_mesh(m[3], (const float (*)[4])qw), "mesh 3 rewritten");
    rd__interp_pivots_present();
    CHECK(pivotAt(rd__interp_skin_pivots(m[3].id), 500.0f), "mesh 3's pivot moved with its stream");
    uint64_t made3, kept3;
    rd__interp_pivot_counts(&made3, &kept3);
    CHECK(made3 - made2 == 1 && kept3 == kept2, "after the rewrite: %llu made, %llu kept",
          (unsigned long long)(made3 - made2), (unsigned long long)(kept3 - kept2));
    for (int i = 0; i < PIVOT_MESHES; i++) {
        rd_destroy_vu_mesh(m[i]);
    }
}

int main(void)
{
    printf("rd_interp_pair_test\n");
    testTurn();
    testPolar();
    if (!rd__init_record_only(512, 512)) {
        printf("rd_interp_pair_test: no context\n");
        return 1;
    }
    RdSettings s = *rd_get_settings();
    s.interpolate = 1;
    rd_set_settings(&s);
    s_rigid = makeRigid(0.0f);
    s_skin = makeSkin();
    CHECK(s_rigid.id && s_skin.id, "the meshes");
    testFrames();
    testRefused();
    testStale();
    testCentroid();
    testPivots();
    rd_destroy_vu_mesh(s_rigid);
    rd_destroy_vu_mesh(s_skin);
    rd_shutdown();
    if (failures) {
        printf("rd_interp_pair_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_interp_pair_test: ok\n");
    return 0;
}
