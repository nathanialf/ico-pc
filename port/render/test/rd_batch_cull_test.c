/* rd_batch_cull_test.c: the batches left out of a kept mesh command
 * (rd_batch_cull.h).
 *
 * --rule (no device): random cameras (inside, beside and facing away from
 *   small boxes), random triangles in each batch's box, each corner worked
 *   out in float as the program does (vu_common.hlsli: M p, the six flags,
 *   the divide).  A batch left out must hold no triangle that could draw on
 *   the target; the wrong tests (rd__bc_sabotage) must be caught, and every
 *   verdict must be met.
 * --room: a room of 288 batches in four meshes round the camera and
 *   a table of small batches in it, seen from POSES, drawn with the test and
 *   with ICO_RD_CULL_BATCH's comparison arm: SCENE and its depth byte for
 *   byte the same, the triangles and vertex invocations drawn as stated,
 *   never a draw more, a picture shown again answered from the one before,
 *   and a wrong test seen in the picture.  Then at 2x from three of the
 *   poses: the same room, with triangles marked hidden and later, with a
 *   clip plane through it, and with every draw carrying the block of the
 *   picture before (RD_VU_PREV): the same bytes, VELOCITY's with them.
 * 77 without a device. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1 /* asan_keep_driver.h */
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../test/ico_check.h"
#include "asan_keep_driver.h"
#include "rd_batch_cull.h"
#include "rd_internal.h"
#include "rd_mesh.h"
#include "rd_native.h"
#include "rd_velocity.h"
#include "rd_vis.h"
#include "rhi.h"
#include "shader_consts.h"

static uint32_t s_rand = 12345u;

static double rnd(double lo, double hi)
{
    s_rand = s_rand * 1664525u + 1013904223u;
    return lo + (hi - lo) * (double)(s_rand >> 8) / 16777216.0;
}

/* VU memory 16..23 of a camera at e, yaw about Y, pitch: GS X and Y about
 * 2048 at focal length f, the GS Z 1e8 / w, the clip window 1024 GS pixels
 * each side and the depths zn .. zf (gsb_SetVSMatrix's shapes) */
static void camera(float (*mem)[4], const double e[3], double yaw, double pitch, double f,
                   double zn, double zf)
{
    const double cy = cos(yaw), sy = sin(yaw), cp = cos(pitch), sp = sin(pitch);
    const double r[3] = {cy, 0.0, -sy}, w[3] = {sy * cp, sp, cy * cp};
    const double u[3] = {-sy * sp, cp, -cy * sp};
    const double zs = (zf + zn) / (zf - zn), zo = -2.0 * zf * zn / (zf - zn);
    memset(mem, 0, 36 * sizeof(mem[0]));
    for (int k = 0; k < 4; k++) {
        double x, y, z;
        if (k < 3) {
            x = r[k];
            y = u[k];
            z = w[k];
        } else {
            x = -(r[0] * e[0] + r[1] * e[1] + r[2] * e[2]);
            y = -(u[0] * e[0] + u[1] * e[1] + u[2] * e[2]);
            z = -(w[0] * e[0] + w[1] * e[1] + w[2] * e[2]);
        }
        mem[16 + k][0] = (float)(f * x + 2048.0 * z);
        mem[16 + k][1] = (float)(-f * y + 2048.0 * z);
        mem[16 + k][2] = k == 3 ? 1e8f : 0.0f;
        mem[16 + k][3] = (float)z;
        mem[20 + k][0] = (float)(f * x / 1024.0);
        mem[20 + k][1] = (float)(-f * y / 1024.0);
        mem[20 + k][2] = (float)(zs * z + (k == 3 ? zo : 0.0));
        mem[20 + k][3] = (float)z;
    }
}

/* ------------------------------------------------------------ the rule */

typedef struct Corner {
    double x, y, z, w; /* the drawn position, homogeneous GS */
    uint32_t flags;
} Corner;

static void mul(float out[4], const float (*m)[4], const float p[4])
{
    for (int l = 0; l < 4; l++) {
        out[l] = m[0][l] * p[0] + m[1][l] * p[1] + m[2][l] * p[2] + m[3][l] * p[3];
    }
}

static Corner corner(const float (*mem)[4], const float p[4], bool scissor)
{
    float h[4], c[4];
    Corner k;
    mul(h, &mem[16], p);
    k = (Corner){h[0], h[1], h[2], h[3], 0u};
    if (scissor) {
        mul(c, &mem[20], p);
        for (int a = 0; a < 3; a++) {
            k.flags |= c[a] > fabsf(c[3]) ? 1u << (2 * a) : 0u;
            k.flags |= c[a] < -fabsf(c[3]) ? 2u << (2 * a) : 0u;
        }
    }
    return k;
}

/* whether the triangle can touch the target's rectangle: the polygon left of
   it after the clip to w > 0 and the four sides */
static bool touches(const Corner *k, const RdVisRect *r)
{
    double a[12][3], b[12][3];
    int n = 3;
    for (int i = 0; i < 3; i++) {
        a[i][0] = k[i].x;
        a[i][1] = k[i].y;
        a[i][2] = k[i].w;
    }
    for (int s = 0; s < 5 && n; s++) {
        double d[12];
        int m = 0;
        for (int i = 0; i < n; i++) {
            const double *v = a[i];
            d[i] = s == 0   ? v[2] - 1e-9
                   : s == 1 ? v[0] - r->x0 * v[2]
                   : s == 2 ? r->x1 * v[2] - v[0]
                   : s == 3 ? v[1] - r->y0 * v[2]
                            : r->y1 * v[2] - v[1];
        }
        for (int i = 0; i < n; i++) {
            const int j = (i + 1) % n;
            if (d[i] >= 0.0) {
                memcpy(b[m++], a[i], sizeof(b[0]));
            }
            if ((d[i] >= 0.0) != (d[j] >= 0.0)) {
                const double t = d[i] / (d[i] - d[j]);
                for (int l = 0; l < 3; l++) {
                    b[m][l] = a[i][l] + (a[j][l] - a[i][l]) * t;
                }
                m++;
            }
        }
        memcpy(a, b, sizeof(a));
        n = m;
    }
    return n > 0;
}

/* whether the program draws the triangle on the target.  Under code 36 one
   with no flag is drawn at its GS positions whatever w is */
static bool draws(const Corner *k, bool scissor, const RdVisRect *r)
{
    if (scissor) {
        if ((k[0].flags & k[1].flags & k[2].flags) != 0u) {
            return false;
        }
        if ((k[0].flags | k[1].flags | k[2].flags) == 0u) {
            Corner g[3];
            for (int i = 0; i < 3; i++) {
                if (k[i].w == 0.0) {
                    return true;
                }
                g[i] = (Corner){k[i].x / k[i].w, k[i].y / k[i].w, 0.0, 1.0, 0u};
            }
            return touches(g, r);
        }
    }
    return touches(k, r);
}

/* the batches left out that held a triangle that draws */
static uint32_t wrongs(int cases, uint32_t seen[RD_BC_VERDICTS], bool scissor)
{
    uint32_t wrong = 0;
    s_rand = 12345u;
    for (int n = 0; n < cases; n++) {
        float mem[36][4];
        const double e[3] = {rnd(-9, 9), rnd(-3, 3), rnd(-9, 9)};
        /* a camera, or one the game never makes: the eye's plane not between
           the near planes, so nothing is flagged for being behind it */
        const bool odd = n % 7 == 0;
        camera(mem, e, rnd(-3.2, 3.2), rnd(-0.6, 0.6), rnd(200, 700), rnd(0.05, 2), 200.0);
        if (odd) {
            for (int k = 0; k < 4; k++) {
                mem[20 + k][3] = k == 3 ? 50.0f : 0.0f;
            }
        }
        const uint32_t gw = n % 3 == 0 ? 1064u : 512u;
        const RdVisRect r = rd__vis_rect(gw, 448, gw, 448);
        RdVisBox whole = {{-10, -4, -10, 1}, {10, 4, 10, 1}, 100};
        RdBcRule rule;
        const bool flags = n % 5 != 0, rejects = n % 4 != 0;
        if (!rd__bc_rule(&rule, (const float (*)[4])mem,
                         scissor ? RD_VU_CLIP_SCISSOR : RD_VU_CLIP_REGION, flags, rejects, &r,
                         &whole)) {
            continue;
        }
        for (int b = 0; b < 12; b++) {
            float p[9][4];
            RdVisBox bx;
            const double c[3] = {rnd(-8, 8), rnd(-3, 3), rnd(-8, 8)}, s = rnd(0.1, 2.0);
            for (int i = 0; i < 9; i++) {
                p[i][0] = (float)(c[0] + rnd(-s, s));
                p[i][1] = (float)(c[1] + rnd(-s, s) * 0.5);
                p[i][2] = (float)(c[2] + rnd(-s, s));
                p[i][3] = 1.0f;
            }
            (void)rd__vis_box((const float (*)[4])p, 9, 1, &bx);
            const int v = rd__bc_box(&rule, &bx);
            seen[v]++;
            for (int t = 0; v != RD_BC_KEEP && t < 27; t++) {
                Corner k[3];
                for (int i = 0; i < 3; i++) {
                    k[i] = corner((const float (*)[4])mem, p[(t * (i + 1) + i * 3) % 9],
                                  scissor && flags);
                }
                if (!rejects) {
                    /* drawn whatever its common flag */
                    for (int i = 0; i < 3; i++) {
                        k[i].flags = k[i].flags ? 64u << i : 0u;
                    }
                }
                if (draws(k, scissor, &r)) {
                    wrong++;
                    break;
                }
            }
        }
    }
    return wrong;
}

static void rules(void)
{
    static const char *const kSab[3] = {"", "each box half its size",
                                        "a batch across the near plane left out"};
    for (int code = 0; code < 2; code++) {
        for (int how = 0; how < 3; how++) {
            uint32_t seen[RD_BC_VERDICTS] = {0};
            rd__bc_sabotage(how);
            const uint32_t w = wrongs(8000, seen, code == 0);
            rd__bc_sabotage(0);
            printf("code %d%s%s: %u kept, %u past a clip plane, %u beside, %u behind; %u wrong\n",
                   code ? 32 : 36, how ? ", " : "", kSab[how], seen[0], seen[1], seen[2], seen[3],
                   w);
            if (how) {
                CHECK(w > 0, "a wrong test is not seen");
                continue;
            }
            CHECK(w == 0, "%u batches left out hold a triangle that draws", w);
            CHECK(seen[RD_BC_KEEP] > 1000 && seen[RD_BC_BESIDE] > 1000 &&
                      seen[code ? RD_BC_BEHIND : RD_BC_CLIP] > 1000,
                  "a verdict is not met");
        }
    }
}

/* ------------------------------------------------------------ the room */

#define HX 6.0f /* the room: 12 x 5 x 24 */
#define HY 2.5f
#define HZ 12.0f
#define NU 6    /* batches across a side, */
#define NV 12   /* along it */
#define QUADS 4 /* a batch: QUADS x QUADS quads, in strips */
#define BATCH_V (QUADS * 2 * (QUADS + 1))
#define BATCH_T (QUADS * QUADS * 2)
/* the codes tested: 36, then 32 */
#define CODES 2
#define MESHES 5
#define ROOM_T (4u * NU * NV * BATCH_T + 18u * BATCH_T) /* a picture draws: 9792 */
#define W_MAX 1064
#define H 448

static RdFrame s_f;
static uint32_t s_scene, s_mesh[2][MESHES], s_tris[MESHES];
/* the same meshes with triangles marked hidden and later */
static uint32_t s_marked[2][MESHES];

/* what build adds to the room */
enum { ADD_NONE = 0, ADD_MARKS, ADD_PLANE, ADD_PREV, ADDS };

static int s_add;

/* one flat side of nu x nv batches, corner o, edges u and v; or, for the
   last mesh, a table: boxes' tops at different heights */
static uint32_t side(uint32_t qpv, const float o[3], const float u[3], const float v[3], int nu,
                     int nv, bool table, uint32_t *tris, const char *name)
{
    const uint32_t nb = (uint32_t)(nu * nv), nvtx = nb * BATCH_V;
    float (*st)[4] = calloc((size_t)nvtx * qpv, sizeof(*st));
    uint32_t *ix = malloc((size_t)nb * BATCH_T * 3u * sizeof(*ix));
    RdVuBatchRec *b = calloc(nb, sizeof(*b));
    uint32_t id = 0;
    if (st && ix && b) {
        uint32_t at = 0, ni = 0;
        for (int j = 0; j < nv; j++) {
            for (int i = 0; i < nu; i++) {
                RdVuBatchRec *r = &b[j * nu + i];
                r->firstVertex = at;
                r->vertexCount = BATCH_V;
                r->firstIndex = ni;
                r->indexCount = BATCH_T * 3;
                for (int s = 0; s < QUADS; s++) {
                    for (int k = 0; k < 2 * (QUADS + 1); k++, at++) {
                        const float a = ((float)i + (float)(s + (k & 1)) / QUADS) / (float)nu;
                        const float c = ((float)j + (float)(k >> 1) / QUADS) / (float)nv;
                        float *p = st[at * qpv];
                        for (int l = 0; l < 3; l++) {
                            p[l] = o[l] + u[l] * a + v[l] * c;
                        }
                        p[1] += table ? 0.2f * (float)((i * 7 + j * 3) % 5) : 0.0f;
                        p[3] = 1.0f;
                        float *t = st[at * qpv + qpv - 2], *g = st[at * qpv + qpv - 1];
                        if (qpv == 4) {
                            st[at * qpv + 1][1] = 1.0f; /* the normal */
                        }
                        t[0] = a;
                        t[1] = c;
                        t[2] = 1.0f;
                        t[3] = k < 2 ? 0.0f : 1.0f; /* the strip flag */
                        g[0] = 20.0f + 200.0f * a;
                        g[1] = 30.0f + 180.0f * c;
                        g[2] = (float)(40 + (i * 31 + j * 57 + s * 13) % 180);
                        g[3] = (float)(40 + (i + j) % 4 * 20);
                        if (k >= 2) {
                            for (uint32_t m = 0; m < 3; m++) {
                                ix[ni++] = ICO_VU_INDEX(at, m);
                            }
                        }
                    }
                }
            }
        }
        CHECK(at == nvtx && ni == nb * BATCH_T * 3u, "the mesh's sizes");
        id = rd__vu_mesh_create_raw((const float (*)[4])st, nvtx, qpv, ix, ni, b, nb, name);
        *tris = ni / 3u;
    }
    free(st);
    free(ix);
    free(b);
    CHECK(id != 0, "a mesh not made");
    return id;
}

/* some of the mesh's triangles hidden, some later, before its first upload */
static void markRoomMesh(uint32_t id)
{
    RdMeshRec *m = rd__mesh_rec(id);
    CHECK(m != NULL, "a marked mesh not made");
    if (m && !m->kickMark) {
        m->kickMark = calloc(m->vertexCount, 1);
        m->markCount = m->kickMark ? m->vertexCount : 0u;
    }
    CHECK(m && m->kickMark, "no marks");
    for (uint32_t v = 0; m && v < m->markCount; v++) {
        if (v % (2 * (QUADS + 1)) >= 2) { /* a vertex that ends a triangle */
            m->kickMark[v] |= v % 7 == 0 ? ICO_VU_MARK_HIDE : 0;
            m->kickMark[v] |= v % 5 == 3 ? ICO_VU_MARK_LATER : 0;
        }
    }
}

static void room(void)
{
    static const float o[MESHES][3] = {
        {-HX, -HY, -HZ}, {-HX, HY, -HZ}, {-HX, -HY, -HZ}, {HX, -HY, -HZ}, {-2, -1.5f, -4}};
    static const float u[MESHES][3] = {
        {2 * HX, 0, 0}, {2 * HX, 0, 0}, {0, 2 * HY, 0}, {0, 2 * HY, 0}, {4, 0, 0}};
    static const float v[3] = {0, 0, 2 * HZ}, tv[3] = {0, 0, 8};
    static const char *const n[MESHES] = {"floor", "ceiling", "left", "right", "table"};
    for (int k = 0; k < 2; k++) {
        for (int m = 0; m < MESHES; m++) {
            s_mesh[k][m] = side(k ? 4 : 3, o[m], u[m], m == 4 ? tv : v, m == 4 ? 4 : NU,
                                m == 4 ? 6 : NV, m == 4, &s_tris[m], n[m]);
            s_marked[k][m] = side(k ? 4 : 3, o[m], u[m], m == 4 ? tv : v, m == 4 ? 4 : NU,
                                  m == 4 ? 6 : NV, m == 4, &s_tris[m], n[m]);
            markRoomMesh(s_marked[k][m]);
        }
    }
}

typedef struct Pose {
    const char *name;
    double e[3], yaw, pitch;
    uint32_t w;       /* the frame's GS width */
    bool ticks;       /* the camera halfway between two */
    uint32_t left[2]; /* the triangles left of the picture's, code 36 and 32 */
} Pose;

static const Pose POSES[] = {
    {"along the room", {0, 0, -11}, 0.0, 0.0, 512, false, {7616, 7616}},
    {"from the middle, half of it behind", {0.5, 0.3, 0}, 0.35, -0.1, 512, false, {2432, 2432}},
    {"at a wall", {4.5, 0.2, 1}, 1.5707963, 0.0, 512, false, {192, 192}},
    {"along a wall, batches across the near plane",
     {5.95, -2.3, -3},
     0.1,
     0.2,
     512,
     false,
     {2496, 2496}},
    {"a wide frame", {0.5, 0.3, 0}, 0.35, -0.1, W_MAX, false, {3040, 3040}},
    {"between two ticks", {-1, 0.4, 3}, 2.4, 0.15, 512, true, {3840, 3840}},
    {"away from it, outside", {0, 0, 30}, 0.0, 0.0, 512, false, {0, 0}},
};
#define NPOSE ((int)(sizeof(POSES) / sizeof(POSES[0])))

static RdCmd *push(uint8_t type)
{
    static RdCmd none;
    RdCmd *c = rd__st_push(&s_f, 0, type);
    CHECK(c != NULL, "the frame could not be built");
    return c ? c : &none;
}

static void mesh(int kind, int m, const Pose *p, uint8_t clip)
{
    struct {
        RdVuPayload p;
        RdVuBlock vu;
    } b;

    memset(&b, 0, sizeof(b));
    b.p.clip = clip;
    b.p.code = clip == RD_VU_CLIP_SCISSOR ? 36 : 32;
    b.p.prog = kind ? RD_PROG_LIT : RD_PROG_PRELIT;
    /* a part of the table's batches: a draw of a range */
    b.p.firstBatch = m == 4 ? 3 : 0;
    b.p.batchCount = m == 4 ? 18 : 0;
    camera(b.vu.mem, p->e, p->yaw, p->pitch, 420.0, 0.4, 200.0);
    if (p->ticks) {
        float t[36][4];
        const double e[3] = {p->e[0] + 0.6, p->e[1], p->e[2] - 0.4};
        camera(t, e, p->yaw + 0.25, p->pitch, 420.0, 0.4, 200.0);
        for (int k = 16; k < 24; k++) {
            for (int l = 0; l < 4; l++) {
                b.vu.mem[k][l] = 0.5f * (b.vu.mem[k][l] + t[k][l]);
            }
        }
    }
    for (int k = 0; k < 4; k++) {
        b.vu.mem[12 + k][k] = 1.0f;
        b.vu.mem[24 + k][k] = 1.0f;
        b.vu.mem[4 + k][k] = 1.0f;
    }
    b.vu.mem[0][3] = 1.0f;
    b.vu.mem[1][0] = b.vu.mem[1][1] = 4095.0f;
    b.vu.mem[1][3] = 16777215.0f;
    const uint32_t off = rd__frame_payload(&s_f, &b, (uint32_t)sizeof(b));
    uint32_t prev = 0;
    if (s_add == ADD_PREV) {
        /* the picture before: the eye a little to the side */
        float t[36][4];
        const double e[3] = {p->e[0] - 0.1, p->e[1], p->e[2] - 0.05};
        camera(t, e, p->yaw + 0.02, p->pitch, 420.0, 0.4, 200.0);
        memcpy(b.vu.mem[16], t[16], 8 * sizeof(t[0]));
        prev = RD_VU_PREV | rd__frame_payload(&s_f, &b, (uint32_t)sizeof(b));
    }
    RdCmd *c = push(RDC_MESH);
    c->u[0] = s_add == ADD_MARKS ? s_marked[kind][m] : s_mesh[kind][m];
    c->u[1] = off;
    c->u[2] = (uint32_t)sizeof(b);
    c->u[3] = prev | (p->ticks ? RD_VU_TICK_CAMERAS : 0u);
    if (s_add == ADD_PLANE) {
        c->b[5] = 2; /* rd_chain.h: drawn where y + 1 >= 0, through the walls' batches */
        c->f[0] = 1.0f;
    }
    c->b[0] = b.p.prog;
    c->b[1] = b.p.code;
    c->b[2] = b.p.clip;
    c->keyLo = 2u + (uint32_t)(kind * MESHES + m);
}

/* the room under clip: the floor, ceiling and one wall prelit, the other
   lit, the table blended over them with no depth written */
static void build(const Pose *p, uint8_t clip, uint32_t number)
{
    rd__frame_free(&s_f);
    memset(&s_f, 0, sizeof(s_f));
    rd__reset_state_block(&s_f.startState);
    s_f.gsW = p->w;
    s_f.gsH = H;
    s_f.number = number;
    if (p->ticks) {
        s_f.hasTickCams = 1;
        for (int k = 0; k < 2; k++) {
            for (int l = 0; l < 4; l++) {
                s_f.tickCams[k][l * 5] = 1.0f;
            }
            s_f.tickCams[k][12] = k ? 0.05f : -0.05f;
        }
    }
    CHECK(rd__st_target(&s_f, 0, s_scene, p->w, H), "the target");
    RdCmd *c = push(RDC_CLEAR);
    c->u[0] = s_scene;
    c->b[0] = 0x20;
    c->b[1] = 0x30;
    c->b[2] = 0x40;
    c->b[3] = 0x80;
    c->b[4] = 1;
    CHECK(rd__st_push1(&s_f, 0, RDC_COLCLAMP, 1) && rd__st_push1(&s_f, 0, RDC_SHADE, 1) &&
              rd__st_push1(&s_f, 0, RDC_ZWRITE, RD_ZWRITE_ON) &&
              rd__st_test(&s_f, 0, RD_TEST_Z_GEQUAL),
          "the state");
    (void)push(RDC_TEXTURE_OFF);
    for (int m = 0; m < 4; m++) {
        mesh(m == 3, m, p, clip);
    }
    c = push(RDC_ALPHA);
    c->b[0] = RD_BLEND_CS_AS_ADD_CD;
    CHECK(rd__st_push1(&s_f, 0, RDC_ABE, 1) && rd__st_push1(&s_f, 0, RDC_ZWRITE, RD_ZWRITE_OFF),
          "the table's state");
    mesh(0, 4, p, clip);
}

typedef struct Shot {
    uint8_t *px;
    float *z;
    size_t bytes;
    uint32_t zw, zh, tris, inv, draws;
    uint64_t gpuDraws;
} Shot;

static void shoot(Shot *s)
{
    RhiStats a, b;
    rhi_get_stats(&a);
    CHECK(rd__replay_frame(&s_f, 0, false) && !rhi_device_lost(), "a replay failed");
    rhi_get_stats(&b);
    s->tris = g_rdPerf.vuTris;
    s->draws = g_rdPerf.vuDraws;
    s->inv = g_rdPerf.vuNativeInv + 3u * (g_rdPerf.vuTris - g_rdPerf.vuNativeTris);
    s->gpuDraws = b.draws - a.draws;
    RdTargetRec *t = rd__target_rec(s_scene);
    s->bytes = t ? (size_t)t->tw * t->th * 4u : 0u;
    free(s->px);
    free(s->z);
    s->px = calloc(1, s->bytes + 1u);
    s->z = calloc(1, s->bytes + 1u);
    CHECK(t != NULL && s->px && s->z &&
              rd__read_rhi_texture(t->color, &t->colorState, t->tw, t->th, s->px, s->bytes),
          "SCENE not read");
    if (rhi_limits()->depthReadback && s->z) {
        CHECK(rd__read_target_depth(rd_target(RD_TARGET_SCENE), s->z, s->bytes, &s->zw, &s->zh),
              "the depth not read");
    }
}

static bool same(const Shot *a, const Shot *b)
{
    return a->bytes == b->bytes && memcmp(a->px, b->px, a->bytes) == 0 &&
           memcmp(a->z, b->z, a->bytes) == 0;
}

static void poses(float scale, uint32_t *number)
{
    Shot off = {0}, on = {0}, bad = {0};
    uint32_t wrong[3] = {0};
    for (int k = 0; k < NPOSE; k++) {
        const Pose *p = &POSES[k];
        for (int code = 0; code < CODES; code++) {
            /* the reference draws each triangle of code 36 twice, the cut and the kick */
            const uint32_t times = !code && !rd_native_draw_on() ? 2u : 1u;
            const uint32_t left = p->left[code] * times;
            build(p, code ? RD_VU_CLIP_REGION : RD_VU_CLIP_SCISSOR, ++*number);
            rd__bc_force(0);
            shoot(&off);
            rd__bc_force(-1); /* the default, or ICO_RD_CULL_BATCH */
            shoot(&on);
            RdBcCounts c;
            rd__bc_counts(&c);
            printf("%.2fx, code %d, %s: %u triangles of %u, %u invocations of %u, %u draws of %u "
                   "(%llu of %llu on the GPU), %u boxes, %u lists, %.3f ms\n",
                   (double)scale, code ? 32 : 36, p->name, on.tris, off.tris, on.inv, off.inv,
                   on.draws, off.draws, (unsigned long long)on.gpuDraws,
                   (unsigned long long)off.gpuDraws, c.boxes, c.lists, c.ms);
            CHECK(same(&off, &on), "%s, code %d: the picture differs with the test", p->name,
                  code ? 32 : 36);
            CHECK(on.tris == left, "%s, code %d: %u triangles drawn, %u stated", p->name,
                  code ? 32 : 36, on.tris, left);
            CHECK((code || (off.tris == ROOM_T * times && off.inv >= 28000u * times)) &&
                      on.inv <= 3u * on.tris,
                  "%s: %u triangles and %u invocations without the test, %u with it", p->name,
                  off.tris, off.inv, on.inv);
            CHECK(on.draws <= off.draws && on.gpuDraws <= off.gpuDraws, "%s: more draws", p->name);
            CHECK(c.code[code].gapTris == 0, "%s: triangles drawn through a gap", p->name);
            /* shown again: the verdicts of the picture before */
            shoot(&bad);
            rd__bc_counts(&c);
            CHECK(c.boxes == 0 && c.kept == c.code[0].cmds + c.code[1].cmds &&
                      bad.tris == on.tris && same(&off, &bad),
                  "%s: shown again, %u boxes worked out", p->name, c.boxes);
            for (int how = 1; how < 3; how++) {
                rd__bc_sabotage(how);
                shoot(&bad);
                wrong[how] += !same(&off, &bad);
            }
            rd__bc_sabotage(0);
        }
    }
    printf("a wrong test: %u pictures differ with each box half its size, %u with a batch across "
           "the near plane left out\n",
           wrong[1], wrong[2]);
    CHECK(wrong[1] > 0 && wrong[2] > 0, "a wrong test is not seen in the picture");
    free(off.px);
    free(off.z);
    free(on.px);
    free(on.z);
    free(bad.px);
    free(bad.z);
}

/* VELOCITY as the last replay left it (NULL: no velocity pass here), *moved
   its texels a draw wrote */
static float *velocityOf(size_t *n, uint32_t *moved)
{
    const RdTargetRec *t = rd__target_rec(s_scene);
    const size_t cap = t ? (size_t)t->tw * t->th * 4u : 0u;
    float *v = cap ? malloc(cap * sizeof(*v)) : NULL;
    uint32_t w = 0, h = 0;
    *n = 0;
    *moved = 0;
    if (!v || !rd__velocity_read(v, cap, &w, &h)) {
        free(v);
        return NULL;
    }
    *n = (size_t)w * h * 4u;
    for (size_t i = 3; i < *n; i += 4) {
        *moved += v[i] != 0.0f;
    }
    return v;
}

/* what else a draw can carry, from three of the poses (from the middle,
   along a wall, between two ticks) */
static void additions(float scale, uint32_t *number)
{
    static const char *const kAdd[ADDS] = {"nothing more", "marks", "a clip plane",
                                           "the block before"};
    static const int kPose[] = {1, 3, 5};
    Shot plain = {0}, off = {0}, on = {0};
    for (int k = 0; k < (int)(sizeof(kPose) / sizeof(kPose[0])); k++) {
        const Pose *p = &POSES[kPose[k]];
        for (int code = 0; code < CODES; code++) {
            for (int add = 0; add < ADDS; add++) {
                size_t n[2] = {0, 0};
                uint32_t moved[2] = {0, 0};
                float *vel[2] = {NULL, NULL};
                s_add = add;
                rd__velocity_set(add == ADD_PREV);
                build(p, code ? RD_VU_CLIP_REGION : RD_VU_CLIP_SCISSOR, ++*number);
                rd__bc_force(0);
                shoot(add == ADD_NONE ? &plain : &off);
                if (add == ADD_PREV) {
                    vel[0] = velocityOf(&n[0], &moved[0]);
                }
                rd__bc_force(-1);
                shoot(&on);
                if (add == ADD_PREV) {
                    vel[1] = velocityOf(&n[1], &moved[1]);
                }
                const Shot *o = add == ADD_NONE ? &plain : &off;
                RdBcCounts c;
                rd__bc_counts(&c);
                printf("%.2fx, code %d, %s, with %s: %u triangles of %u, %u draws of %u, "
                       "VELOCITY %u texels\n",
                       (double)scale, code ? 32 : 36, p->name, kAdd[add], on.tris, o->tris,
                       on.draws, o->draws, moved[1]);
                CHECK(same(o, &on), "%s, code %d, %s: the picture differs with the test", p->name,
                      code ? 32 : 36, kAdd[add]);
                CHECK(on.tris > 0 && on.tris < o->tris && on.draws <= o->draws,
                      "%s, code %d, %s: %u triangles of %u, %u draws of %u", p->name,
                      code ? 32 : 36, kAdd[add], on.tris, o->tris, on.draws, o->draws);
                CHECK(c.code[code].gapTris == 0, "%s, %s: triangles drawn through a gap", p->name,
                      kAdd[add]);
                CHECK((add != ADD_MARKS && add != ADD_PLANE) || !same(&plain, &off),
                      "%s, code %d: %s changed nothing", p->name, code ? 32 : 36, kAdd[add]);
                CHECK((vel[0] == NULL) == (vel[1] == NULL) && n[0] == n[1] &&
                          (!vel[0] || memcmp(vel[0], vel[1], n[0] * sizeof(float)) == 0),
                      "%s, code %d: VELOCITY differs with the test (%u and %u texels)", p->name,
                      code ? 32 : 36, moved[0], moved[1]);
                /* its draws come from the vertex pre-pass's records
                   (rd_replay_vu_passes.inc vuVelWanted): with the pre-pass
                   off (OpenGL ES's default) every texel stays 0 */
                CHECK(!vel[0] || (moved[0] > 0) == g_rd.vuPrepass,
                      "%s, code %d: %u texels in VELOCITY with the pre-pass %s", p->name,
                      code ? 32 : 36, moved[0], g_rd.vuPrepass ? "on" : "off");
                free(vel[0]);
                free(vel[1]);
            }
        }
    }
    s_add = ADD_NONE;
    rd__velocity_set(false);
    free(plain.px);
    free(plain.z);
    free(off.px);
    free(off.z);
    free(on.px);
    free(on.z);
}

/* a mesh written again for every picture is not tested, a settled one is */
static void moving(uint32_t *number)
{
    RdBcCounts c;
    Shot s = {0};
    build(&POSES[1], RD_VU_CLIP_SCISSOR, ++*number);
    shoot(&s);
    rd__bc_counts(&c);
    const uint32_t all = c.code[0].cmds;
    RdMeshRec *m = rd__mesh_rec(s_mesh[0][0]);
    for (int k = 0; k < 3; k++) {
        m->streamSerial += 1000000u;
        shoot(&s);
        rd__bc_counts(&c);
        CHECK(c.code[0].cmds == all - 1u, "a mesh written for this picture is tested (%u of %u)",
              c.code[0].cmds, all);
    }
    shoot(&s);
    rd__bc_counts(&c);
    CHECK(c.code[0].cmds == all, "a settled mesh is not tested (%u of %u)", c.code[0].cmds, all);
    free(s.px);
    free(s.z);
}

static int rooms(void)
{
    static const float kScale[] = {1.0f, 1.5f};
    uint32_t number = 100;
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.outputWidth = 640;
    st.outputHeight = 480;
    st.aspect = 4.0f / 3.0f;
    st.preset = RD_PRESET_ORIGINAL;
    st.sceneScale = 1.0f;
    if (!rd_init(W_MAX, H, &st, NULL)) {
        printf("rd_batch_cull_test: SKIP: no device\n");
        return 77;
    }
    asan_keep_driver();
    s_scene = rd_target(RD_TARGET_SCENE).id;
    room();
    for (int k = 0; k < 2; k++) {
        if (k) {
            st.preset = RD_PRESET_ENHANCED;
            st.sceneScale = kScale[k];
            rd_set_settings(&st);
        }
        poses(kScale[k], &number);
    }
    moving(&number);
    st.sceneScale = 2.0f;
    rd_set_settings(&st);
    additions(2.0f, &number);
    char l[1536];
    (void)rd__bc_text(l, sizeof(l));
    printf("%s\n", l);
    CHECK(strstr(l, "batch cull: ") == l && strstr(l, "through a gap") != NULL &&
              strlen(l) + 1u < sizeof(l),
          "the 10 s line");
    rd__frame_free(&s_f);
    rd_shutdown();
    return ico_check_summary("rd_batch_cull_test --room");
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--rule") == 0) {
        rules();
        return ico_check_summary("rd_batch_cull_test --rule");
    }
    if (argc == 2 && strcmp(argv[1], "--room") == 0) {
        return rooms();
    }
    printf("rd_batch_cull_test --rule | --room\n");
    return 2;
}
