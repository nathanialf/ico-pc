/* rd_reduce_window_test: the reduction into the window's image
 * (port/render/rd_reduce_window.h), on the CPU.
 *
 * The map (rd__rwin_map) against the box blit as the present draws it: for
 * each quarter turn, picture size, box (whole and inset, at an offset),
 * first source column, mirror and whole offset, every pixel of the turned
 * box (rd__turn_rect, the present's own) is put through blit_vs's
 * arithmetic (the pixel centre's place in the viewport, the turn of that
 * place by blit_vs's table, the source window's columns and rows) and read
 * nearest; that texel moved by the offset must be the map's SCENE texel.
 * Then the present's rule (rd__rwin_present_why) against its model over
 * every combination of its facts (the first failing condition in order).
 * --sabotage runs the map with the turn read the wrong way round (a
 * quarter turn one way taken for the other), which must be caught.
 * Exit 0 pass, 1 fail. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "rd_reduce_window.h"
#include "rd_turn_fold.h"

static int s_fail;

static void check(bool ok, const char *what)
{
    if (!ok) {
        s_fail++;
        if (s_fail <= 8) {
            fprintf(stderr, "rd_reduce_window_test: FAILED: %s\n", what);
        }
    }
}

/* blit_vs's source texel for image pixel (X, Y) of the viewport vb, the
 * turn q, the source window u0 .. u1 (mirrored: swapped) over rows 0 .. sh */
static void blitTexel(RhiRect vb, uint32_t q, double u0, double u1, double sh, int32_t X, int32_t Y,
                      int32_t *tx, int32_t *ty)
{
    double t0 = ((double)X + 0.5 - (double)vb.x) / (double)vb.w;
    double t1 = ((double)Y + 0.5 - (double)vb.y) / (double)vb.h;
    double a = t0, b = t1;
    if (q == 1u) {
        a = t1, b = 1.0 - t0;
    } else if (q == 2u) {
        a = 1.0 - t0, b = 1.0 - t1;
    } else if (q == 3u) {
        a = 1.0 - t1, b = t0;
    }
    const double u = u0 + a * (u1 - u0), v = b * sh;
    /* nearest: the texel the place falls in (the pixel centre lands on a
     * texel centre here, half a texel from either edge) */
    *tx = (int32_t)(u < 0.0 ? u - 1.0 : u);
    *ty = (int32_t)(v < 0.0 ? v - 1.0 : v);
}

typedef struct {
    uint64_t cases, pixels, differ;
} Count;

static void oneCase(uint32_t turns, uint32_t w, uint32_t h, RhiRect box, int32_t u0, bool mirror,
                    int32_t dx, int32_t dy, bool sabotage, Count *c)
{
    RdRwinMap m;
    const uint32_t mt = sabotage && (turns & 1u) ? 4u - turns : turns;
    if (!rd__rwin_map(mt, w, h, box, u0, mirror, dx, dy, &m)) {
        check(false, "the map refused a case");
        return;
    }
    const RhiRect vb = turns ? rd__turn_rect(turns, w, h, box) : box;
    const double a = (double)u0, b = (double)u0 + (double)box.w;
    c->cases++;
    for (int32_t Y = (int32_t)vb.y; Y < (int32_t)(vb.y + vb.h); Y++) {
        for (int32_t X = (int32_t)vb.x; X < (int32_t)(vb.x + vb.w); X++) {
            int32_t tx, ty;
            blitTexel(vb, turns, mirror ? b : a, mirror ? a : b, (double)box.h, X, Y, &tx, &ty);
            const int32_t qx = m.ax * X + m.bx * Y + m.cx;
            const int32_t qy = m.ay * X + m.by * Y + m.cy;
            c->pixels++;
            if (qx != tx + dx || qy != ty + dy) {
                c->differ++;
            }
        }
    }
}

static void mapCases(bool sabotage, Count *c)
{
    static const uint32_t sizes[][2] = {{3040, 1440}, {64, 40}, {17, 13}, {1612, 720}};
    static const int32_t offs[][2] = {{1, 0}, {0, 0}, {1, 1}, {-2, 3}};
    for (uint32_t s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
        const uint32_t w = sizes[s][0], h = sizes[s][1];
        /* the whole window, and a box inset at an offset (a scissored or
         * letterboxed present) */
        const RhiRect boxes[2] = {{0, 0, w, h}, {w / 7u, h / 5u, w - w / 7u - w / 9u, h - h / 3u}};
        for (uint32_t bi = 0; bi < 2; bi++) {
            for (uint32_t t = 0; t < 4; t++) {
                for (int u0 = 0; u0 <= 3; u0 += 1 + (s == 0 ? 2 : 0)) {
                    for (int mi = 0; mi < 2; mi++) {
                        for (uint32_t o = 0; o < 4; o++) {
                            if (s == 0 && (o > 1 || mi)) {
                                continue; /* the phone's size: its own offsets, upright source */
                            }
                            oneCase(t, w, h, boxes[bi], u0, mi != 0, offs[o][0], offs[o][1],
                                    sabotage, c);
                        }
                    }
                }
            }
        }
    }
}

static int modelWhy(const RdRwinPresent *p)
{
    if (p->presentWhy) {
        return RD_RWIN_P_PRESENT;
    }
    if (!p->oneTexel) {
        return RD_RWIN_P_SCALED;
    }
    if (!p->whole) {
        return RD_RWIN_P_WHOLE;
    }
    if (p->tone) {
        return RD_RWIN_P_TONE;
    }
    return p->pipe ? RD_RWIN_P_TAKEN : RD_RWIN_P_PIPE;
}

static void ruleCases(uint64_t *n, uint64_t *taken)
{
    for (uint32_t bits = 0; bits < 64u; bits++) {
        RdRwinPresent p;
        memset(&p, 0, sizeof(p));
        p.presentWhy = (bits & 1u) ? 9 : 0;
        p.oneTexel = (bits & 2u) != 0;
        p.whole = (bits & 4u) != 0;
        p.tone = (bits & 8u) != 0;
        p.pipe = (bits & 16u) != 0;
        const int why = rd__rwin_present_why(&p);
        check(why == modelWhy(&p), "the present's rule against its model");
        check(rd__rwin_present_text(why)[0] != '?', "a reason without words");
        (*n)++;
        *taken += why == RD_RWIN_P_TAKEN;
    }
}

int main(int argc, char **argv)
{
    const bool sabotage = argc > 1 && strcmp(argv[1], "--sabotage") == 0;
    Count c;
    memset(&c, 0, sizeof(c));
    mapCases(sabotage, &c);
    if (sabotage) {
        printf("rd_reduce_window_test --sabotage (the turn read the wrong way round): %llu cases, "
               "%llu of %llu pixels differ\n",
               (unsigned long long)c.cases, (unsigned long long)c.differ,
               (unsigned long long)c.pixels);
        if (c.differ == 0 || s_fail) {
            fprintf(stderr, "rd_reduce_window_test: FAILED: the sabotage was not caught\n");
            return 1;
        }
        printf("rd_reduce_window_test: sabotage caught\n");
        return 0;
    }
    check(c.differ == 0, "the map against the box blit's texel");
    check(c.pixels > 10000000u, "the cases ran");
    uint64_t n = 0, taken = 0;
    ruleCases(&n, &taken);
    check(taken == 2u, "the rule takes exactly the combinations with every condition held");
    RdRwinMap m;
    check(!rd__rwin_map(4, 8, 8, (RhiRect){0, 0, 8, 8}, 0, false, 0, 0, &m), "a fifth turn");
    check(!rd__rwin_map(0, 8, 8, (RhiRect){0, 0, 0, 8}, 0, false, 0, 0, &m), "an empty box");
    printf("rd_reduce_window_test: the map: %llu cases, %llu pixels, %llu differ; the rule: %llu "
           "combinations, %llu taken: %s\n",
           (unsigned long long)c.cases, (unsigned long long)c.pixels, (unsigned long long)c.differ,
           (unsigned long long)n, (unsigned long long)taken, s_fail ? "FAILED" : "ok");
    return s_fail ? 1 : 0;
}
