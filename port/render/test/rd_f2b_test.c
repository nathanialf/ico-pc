/* rd_f2b_test: list 0's front to back order's pure part (port/render/rd_f2b.c):
 * the apart rule, the order (each held pair in place, nearest or farthest
 * first), the alpha test's proof, the state's refusals, and a pixel model:
 * random draws of planes over a small target, drawn under GEQUAL and GREATER
 * with the Z write in the game's order and in the new one, the same colour
 * and depth at every pixel; the sabotaged order (no pair held) differs on a
 * tie.  No device. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_f2b.h"

static int s_fail;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "rd_f2b_test: %s:%d: %s\n", __FILE__, __LINE__, #c);                   \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

static uint32_t s_seed = 12345u;

static uint32_t rnd(void)
{
    s_seed = s_seed * 1664525u + 1013904223u;
    return s_seed >> 8;
}

/* a draw of the model: a rectangle x0..x1, y0..y1 (inclusive), its Z a
   plane z0 + dzx x + dzy y (integers), its colour */
typedef struct Draw {
    int x0, y0, x1, y1, z0, dzx, dzy, col;
} Draw;

enum { W = 24, H = 16 };

static void bound(const Draw *d, RdF2bUnit *u)
{
    int zs[4] = {d->z0 + d->dzx * d->x0 + d->dzy * d->y0, d->z0 + d->dzx * d->x1 + d->dzy * d->y0,
                 d->z0 + d->dzx * d->x0 + d->dzy * d->y1, d->z0 + d->dzx * d->x1 + d->dzy * d->y1};
    int lo = zs[0], hi = zs[0];
    for (int k = 1; k < 4; k++) {
        lo = zs[k] < lo ? zs[k] : lo;
        hi = zs[k] > hi ? zs[k] : hi;
    }
    u->lo[0] = d->x0;
    u->hi[0] = d->x1;
    u->lo[1] = d->y0;
    u->hi[1] = d->y1;
    u->lo[2] = lo;
    u->hi[2] = hi;
}

/* the draws in order ord under GEQUAL (greater 0) or GREATER, with the Z
   write: colour and depth */
static void drawAll(const Draw *d, const uint32_t *ord, int n, int greater, int *col, int *dep)
{
    for (int p = 0; p < W * H; p++) {
        col[p] = -1;
        dep[p] = 0;
    }
    for (int k = 0; k < n; k++) {
        const Draw *e = &d[ord[k]];
        for (int y = e->y0; y <= e->y1; y++) {
            for (int x = e->x0; x <= e->x1; x++) {
                const int z = e->z0 + e->dzx * x + e->dzy * y;
                const int p = y * W + x;
                if (greater ? z > dep[p] : z >= dep[p]) {
                    dep[p] = z;
                    col[p] = e->col;
                }
            }
        }
    }
}

static void model(void)
{
    enum { N = 40 };

    Draw d[N];
    RdF2bUnit u[N];
    uint32_t id[N], ord[N];
    static int c0[W * H], z0[W * H], c1[W * H], z1[W * H];
    int movedRuns = 0;
    for (int t = 0; t < 2000; t++) {
        const int n = 2 + (int)(rnd() % (N - 1));
        for (int i = 0; i < n; i++) {
            Draw *e = &d[i];
            e->x0 = (int)(rnd() % W);
            e->y0 = (int)(rnd() % H);
            e->x1 = e->x0 + (int)(rnd() % (W - e->x0));
            e->y1 = e->y0 + (int)(rnd() % (H - e->y0));
            e->z0 = 1 + (int)(rnd() % 40);
            e->dzx = (int)(rnd() % 3) - 1;
            e->dzy = (int)(rnd() % 3) - 1;
            e->z0 += 40; /* Z above 0 over the target */
            e->col = i;
            bound(e, &u[i]);
            u[i].first = u[i].last = (uint32_t)i;
            id[i] = (uint32_t)i;
        }
        for (int far = 0; far < 2; far++) {
            const uint32_t moved = rd_f2b_order(u, (uint32_t)n, ord, far != 0, false);
            movedRuns += moved ? 1 : 0;
            /* a permutation, each held pair in its order */
            int seen[N] = {0};
            int pos[N];
            for (int k = 0; k < n; k++) {
                CHECK(ord[k] < (uint32_t)n && !seen[ord[k]]);
                seen[ord[k]] = 1;
                pos[ord[k]] = k;
            }
            for (int i = 0; i < n; i++) {
                for (int j = i + 1; j < n; j++) {
                    if (!rd_f2b_apart(&u[i], &u[j])) {
                        CHECK(pos[i] < pos[j]);
                    }
                }
            }
            for (int g = 0; g < 2; g++) {
                drawAll(d, id, n, g, c0, z0);
                drawAll(d, ord, n, g, c1, z1);
                CHECK(memcmp(c0, c1, sizeof(c0)) == 0 && memcmp(z0, z1, sizeof(z0)) == 0);
            }
        }
    }
    CHECK(movedRuns > 1000); /* the model's orders mostly move something */
    /* the sabotage: two draws over one pixel at one Z, the later nearer
       bound first by a third draw's Z: no pair held, so the tie's winner
       changes */
    Draw s[2] = {{0, 0, 3, 3, 50, 0, 0, 0}, {0, 0, 3, 3, 50, 0, 1, 1}};
    for (int i = 0; i < 2; i++) {
        bound(&s[i], &u[i]);
        id[i] = (uint32_t)i;
    }
    CHECK(!rd_f2b_apart(&u[0], &u[1]));
    CHECK(rd_f2b_order(u, 2, ord, false, false) == 0); /* held: the game's order */
    CHECK(rd_f2b_order(u, 2, ord, false, true) == 2);  /* sabotaged: swapped */
    drawAll(s, id, 2, 0, c0, z0);
    drawAll(s, ord, 2, 0, c1, z1);
    CHECK(memcmp(c0, c1, sizeof(c0)) != 0); /* the model sees the tie */
}

static void rules(void)
{
    RdF2bUnit a = {0, 0, {0, 0, 10}, {10, 10, 20}}, b = a;
    CHECK(!rd_f2b_apart(&a, &b));
    b.lo[2] = 20.5;
    b.hi[2] = 30;
    CHECK(rd_f2b_apart(&a, &b)); /* Z apart */
    b = a;
    b.lo[0] = 11;
    b.hi[0] = 12;
    CHECK(rd_f2b_apart(&a, &b)); /* X apart */
    b = a;
    b.lo[2] = 20; /* touching: one Z shared */
    CHECK(!rd_f2b_apart(&a, &b));

    CHECK(rd_f2b_alpha_passes(false, RD_ATST_NEVER, 0, 0, 0));
    CHECK(rd_f2b_alpha_passes(true, RD_ATST_ALWAYS, 0, 0, 255));
    CHECK(rd_f2b_alpha_passes(true, RD_ATST_GREATER, 0x60, 0x61, 0x80));
    CHECK(!rd_f2b_alpha_passes(true, RD_ATST_GREATER, 0x60, 0x60, 0x80));
    CHECK(rd_f2b_alpha_passes(true, RD_ATST_GEQUAL, 0x60, 0x60, 0x80));
    CHECK(!rd_f2b_alpha_passes(true, RD_ATST_GREATER, 0x60, 0, 255));
    CHECK(rd_f2b_alpha_passes(true, RD_ATST_LESS, 0x60, 0, 0x5F));
    CHECK(!rd_f2b_alpha_passes(true, RD_ATST_NEVER, 0x60, 0, 255));

    RdStateBlock s;
    memset(&s, 0, sizeof(s));
    s.color = 1;
    s.depth = 1;
    s.ds.test.zte = 1;
    s.ds.test.ztst = RD_ZTST_GEQUAL;
    s.ds.zwrite = RD_ZWRITE_ON;
    s.ds.colorMask = 0xF;
    CHECK(rd_f2b_state_why(&s) == RD_F2B_W_TAKEN);
    RdStateBlock t = s;
    t.ds.abe = 1;
    CHECK(rd_f2b_state_why(&t) == RD_F2B_W_BLEND);
    t = s;
    t.ds.zwrite = RD_ZWRITE_OFF;
    CHECK(rd_f2b_state_why(&t) == RD_F2B_W_DEPTH);
    t = s;
    t.ds.test.ztst = RD_ZTST_ALWAYS;
    CHECK(rd_f2b_state_why(&t) == RD_F2B_W_DEPTH);
    t = s;
    t.ds.colorMask = 0x7;
    CHECK(rd_f2b_state_why(&t) == RD_F2B_W_MASK);
    t = s;
    t.ds.test.date = 1;
    CHECK(rd_f2b_state_why(&t) == RD_F2B_W_PATH);
    t = s;
    t.aa1 = 1;
    CHECK(rd_f2b_state_why(&t) == RD_F2B_W_PATH);
    for (int w = 0; w < RD_F2B_W_COUNT; w++) {
        CHECK(strcmp(rd_f2b_why_name(w), "?") != 0);
    }
}

int main(void)
{
    rules();
    model();
    if (s_fail) {
        fprintf(stderr, "rd_f2b_test: %d failures\n", s_fail);
        return 1;
    }
    printf("rd_f2b_test: ok\n");
    return 0;
}
