/*
 * port/platform/test/start_symbol_draw_test.c
 *
 * The start-up screen's speaker symbol as the renderer draws it
 * (start_symbol_draw.c over port/ui/ui_prims.c), on the CPU: the overlay's
 * triangles caught by a stand-in rd_overlay_prims and filled into a coverage
 * grid of the box.  At several box sizes and places, On and Off: every
 * vertex inside the box (the slash's black band included) and inside the
 * output; the lit area inside the box only; On's arcs light the right part
 * Off leaves dark, Off's slash crosses the top left and the bottom right
 * corners On leaves dark; the body lit in both; the grey at the level asked
 * (0x80 white), opaque, the blend RD_BLEND_LERP_AS; nothing drawn for an
 * empty box.  Under 0.1 s.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "rd.h"
#include "start_symbol_draw.h"

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            failures++;                                                                            \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
        }                                                                                          \
    } while (0)

#define VMAX 4096

static RdScreenVtx s_v[VMAX];
static uint32_t s_n;
static int s_calls, s_badCall;

void rd_overlay_prims(RdPrim type, const RdScreenVtx *v, uint32_t n, RdTex tex, RdBlend blend)
{
    (void)tex;
    s_calls++;
    if (type != RD_PRIM_TRIANGLES || blend != RD_BLEND_LERP_AS || n % 3 != 0) {
        s_badCall = 1;
    }
    for (uint32_t i = 0; i < n && s_n < VMAX; i++) {
        s_v[s_n++] = v[i];
    }
}

static double edge(double ax, double ay, double bx, double by, double px, double py)
{
    return (bx - ax) * (py - ay) - (by - ay) * (px - ax);
}

/* the 32 x 32 cells of the box a triangle's colour covers (at a cell's
   centre): 1 grey, 2 black (the last drawn wins) */
static void coverage(const StartRectI *b, unsigned char cell[32][32])
{
    memset(cell, 0, 32 * 32);
    for (uint32_t t = 0; t + 2 < s_n; t += 3) {
        const RdScreenVtx *a = &s_v[t], *p = &s_v[t + 1], *q = &s_v[t + 2];
        const unsigned char what = a->rgba[0] == 0 ? 2 : 1;

        for (int y = 0; y < 32; y++) {
            for (int x = 0; x < 32; x++) {
                const double px = (b->x + (x + 0.5) * b->w / 32.0) * 16.0;
                const double py = (b->y + (y + 0.5) * b->h / 32.0) * 16.0;
                const double e0 = edge(a->x, a->y, p->x, p->y, px, py);
                const double e1 = edge(p->x, p->y, q->x, q->y, px, py);
                const double e2 = edge(q->x, q->y, a->x, a->y, px, py);

                if ((e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0)) {
                    cell[y][x] = what;
                }
            }
        }
    }
}

static int lit(unsigned char cell[32][32], int x0, int y0, int x1, int y1)
{
    int n = 0;

    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            n += cell[y][x] == 1;
        }
    }
    return n;
}

static void one(const StartRectI *b, uint32_t outW, uint32_t outH)
{
    static unsigned char on[32][32], off[32][32];
    const int x0 = b->x * 16, y0 = b->y * 16, x1 = (b->x + b->w) * 16, y1 = (b->y + b->h) * 16;

    for (int k = 0; k < 2; k++) {
        s_n = 0;
        s_calls = 0;
        s_badCall = 0;
        start_symbol_draw(b, k, 0.55f, outW, outH);
        CHECK(s_calls >= 1 && !s_badCall && s_n >= 12);
        for (uint32_t i = 0; i < s_n; i++) {
            const RdScreenVtx *v = &s_v[i];

            CHECK(v->x >= x0 - 1 && v->x <= x1 + 1 && v->y >= y0 - 1 && v->y <= y1 + 1);
            CHECK(v->x >= 0 && v->y >= 0 && v->x <= (int32_t)outW * 16 &&
                  v->y <= (int32_t)outH * 16);
            CHECK(v->rgba[3] == 0x80);
            CHECK(v->rgba[0] == 0 || v->rgba[0] == 70); /* 0.55 of 0x80, or the black band */
            CHECK(v->rgba[0] == v->rgba[1] && v->rgba[1] == v->rgba[2]);
        }
        coverage(b, k ? on : off);
    }
    CHECK(lit(on, 2, 12, 10, 20) > 20 && lit(off, 2, 12, 10, 20) > 10); /* the body */
    CHECK(lit(on, 22, 8, 32, 24) > 20 && lit(off, 22, 8, 32, 24) < lit(on, 22, 8, 32, 24) / 2);
    CHECK(lit(off, 0, 0, 8, 8) > 4 && lit(on, 0, 0, 8, 8) == 0);         /* the slash's top */
    CHECK(lit(off, 24, 24, 32, 32) > 4 && lit(on, 24, 24, 32, 32) == 0); /* and its bottom */
}

int main(void)
{
    static const StartRectI k[] = {
        {1193, 32, 65, 65}, {600, 14, 29, 29}, {2200, 40, 120, 120}, {0, 0, 20, 20}};
    static const StartRectI empty = {10, 10, 0, 0};

    one(&k[0], 1280, 720);
    one(&k[1], 640, 480);
    one(&k[2], 2400, 1080);
    one(&k[3], 640, 480);
    s_n = 0;
    s_calls = 0;
    start_symbol_draw(&empty, 1, 1.0f, 640, 480);
    CHECK(s_calls == 0 && s_n == 0);
    /* at full brightness: 0x80 */
    s_n = 0;
    start_symbol_draw(&k[0], 1, 1.0f, 1280, 720);
    CHECK(s_n > 0 && s_v[0].rgba[0] == 0x80);
    if (failures != 0) {
        printf("start_symbol_draw: %d failure(s)\n", failures);
        return 1;
    }
    printf("start_symbol_draw: all checks passed\n");
    return 0;
}
