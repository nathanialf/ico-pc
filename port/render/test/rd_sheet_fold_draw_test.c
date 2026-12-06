/* rd_sheet_fold_draw_test.c (rd_sheet_fold_draw, CPU): the sheet fold's gate and its triangle
 * table (port/render/rd_sheet_fold_draw.h; docs/port/RENDER_PERF_3.md "The boat's stacked sheets
 * folded"), no device:
 *   the gate on the frames' runs as the design measured them (the boat's 21 layers at 8.30 times
 *     their union over the whole target: taken; the bubbles' 32 layers at 1.97 times: refused
 *     for overlap; the window fog's 9 at 1.64: refused; 7 layers: refused; a union under half
 *     the target: refused) and at its edges (8 layers, exactly 4 times, exactly half: taken);
 *   a triangle's texels: its corners' values back from its planes, its inside positive, a point
 *     outside refused, a degenerate triangle refused;
 *   coverage as sheet_fold.hlsl evaluates it in float (sf_inside): a quad of two triangles and a
 *     fan of eight sampled on a 1/16 GS pixel grid, the shared edges and corners included:
 *     every sample inside the quad is covered by exactly one triangle, none outside by any.
 *   rd_sheet_fold_draw_test sabotage: the gate without its overlap rule: the bubbles' and the
 *     window fog's runs are then taken, which must be caught (exit 0 when caught).
 * Exits 1 on the first failure in the normal form, naming it. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "rd_sheet_fold_draw.h"

static int s_fail;

static void check(bool ok, const char *what)
{
    if (!ok) {
        fprintf(stderr, "rd_sheet_fold_draw_test: FAILED: %s\n", what);
        s_fail++;
    }
}

static float ff(uint32_t u)
{
    float f;
    memcpy(&f, &u, 4);
    return f;
}

/* sheet_fold.hlsl sf_inside, in float */
static bool inside(const uint32_t t[32], float x, float y)
{
    const uint32_t tl = t[3];
    for (int e = 0; e < 3; e++) {
        const float a = ff(t[4 * e]), b = ff(t[4 * e + 1]), c = ff(t[4 * e + 2]);
        const float v = a * x + b * y + c;
        if (!(v > 0.0f || (v == 0.0f && ((tl >> e) & 1u)))) {
            return false;
        }
    }
    return true;
}

static void gate(bool sabotage)
{
    const double tgt = 3042.0 / 3.2 * 448.0; /* any whole target */
    /* the boat (4436): 21 layers, 8.30 times, the union the whole target */
    check(rd_sfd_gate_form(21, 8.30 * tgt, tgt, tgt, sabotage) == RD_SFD_WHY_TAKEN,
          "the boat's run taken");
    /* the bubbles (at-42-4534): 32 layers, 1.97 times */
    check(rd_sfd_gate_form(32, 1.97 * tgt * 0.6, tgt * 0.6, tgt, sabotage) == RD_SFD_WHY_OVERLAP,
          "the bubbles' run refused for overlap");
    /* the window fog: 9 layers, 1.64 times */
    check(rd_sfd_gate_form(9, 1.64 * tgt * 0.7, tgt * 0.7, tgt, sabotage) == RD_SFD_WHY_OVERLAP,
          "the window fog's run refused for overlap");
    check(rd_sfd_gate_form(7, 8.0 * tgt, tgt, tgt, sabotage) == RD_SFD_WHY_LAYERS,
          "7 layers refused");
    check(rd_sfd_gate_form(12, 6.0 * tgt * 0.4, tgt * 0.4, tgt, sabotage) == RD_SFD_WHY_UNION,
          "a union under half the target refused");
    check(rd_sfd_gate_form(8, 4.0 * tgt * 0.5, tgt * 0.5, tgt, sabotage) == RD_SFD_WHY_TAKEN,
          "8 layers at exactly 4 times over exactly half the target taken");
    check(rd_sfd_gate_form(8, 4.0 * tgt, tgt, tgt, sabotage) == rd_sfd_gate(8, 4.0 * tgt, tgt, tgt),
          "rd_sfd_gate is the form without sabotage");
    for (int k = 0; k < RD_SFD_WHY_COUNT; k++) {
        check(strlen(rd_sfd_why_text(k)) > 0 && strcmp(rd_sfd_why_text(k), "?") != 0,
              "a verdict's words");
    }
}

static void planes(void)
{
    const double xy[3][2] = {{0.0, 0.0}, {37.25, 3.5}, {4.0625, 29.875}};
    const double v[3][6] = {
        {63, 50, 41, 0.1, 0.2, 1.0}, {12, 63, 0, 0.9, 0.25, 1.0}, {40, 1, 63, 0.3, 0.95, 0.5}};
    uint32_t t[32];
    check(rd_sfd_tri(xy, v, t), "a triangle's texels made");
    for (int e = 0; e < 3; e++) {
        const double x = xy[e][0], y = xy[e][1];
        /* texels 3..5 (R G B S), 6 (T a0 gx gy, Q a0), 7 (Q gx gy) */
        for (int k = 0; k < 4; k++) {
            const double p = ff(t[12 + k]) + ff(t[16 + k]) * x + ff(t[20 + k]) * y;
            check(fabs(p - v[e][k]) < 1e-3 * (1.0 + fabs(v[e][k])), "a corner's value back");
        }
        const double pt = ff(t[24]) + ff(t[25]) * x + ff(t[26]) * y;
        const double pq = ff(t[27]) + ff(t[28]) * x + ff(t[29]) * y;
        check(fabs(pt - v[e][4]) < 1e-5 && fabs(pq - v[e][5]) < 1e-5, "T and Q back");
    }
    check(inside(t, 12.0f, 10.0f), "the inside covered");
    check(!inside(t, -1.0f, -1.0f) && !inside(t, 40.0f, 30.0f), "outside points not covered");
    const double flat[3][2] = {{0, 0}, {1, 1}, {2, 2}};
    check(!rd_sfd_tri(flat, v, t), "a degenerate triangle refused");
}

/* n triangles (corners xy) tiling a convex outline: every 1/16 GS pixel sample of the box
   covered once inside, never outside (in: the outline's test) */
static void partition(const double (*tri)[3][2], int n, double lo, double hi,
                      bool (*in)(double, double), const char *what)
{
    uint32_t t[16][32];
    const double v[3][6] = {{0}};
    for (int k = 0; k < n; k++) {
        check(rd_sfd_tri(tri[k], v, t[k]), "a tiling triangle made");
    }
    uint64_t twice = 0, holes = 0, outside = 0, samples = 0;
    for (double y = lo; y <= hi; y += 1.0 / 16.0) {
        for (double x = lo; x <= hi; x += 1.0 / 16.0) {
            int cov = 0;
            for (int k = 0; k < n; k++) {
                cov += inside(t[k], (float)x, (float)y);
            }
            samples++;
            twice += cov > 1;
            if (in(x, y)) {
                holes += cov == 0;
            } else {
                outside += cov != 0;
            }
        }
    }
    char msg[200];
    snprintf(msg, sizeof(msg), "%s: %llu samples, %llu covered twice, %llu holes, %llu outside",
             what, (unsigned long long)samples, (unsigned long long)twice,
             (unsigned long long)holes, (unsigned long long)outside);
    check(twice == 0 && holes == 0 && outside == 0, msg);
    printf("rd_sheet_fold_draw_test: %s\n", msg);
}

/* the open-closed square [0, 32) x [0, 32) under the top-left rule */
static bool inSquare(double x, double y)
{
    return x >= 0.0 && x < 32.0 && y >= 0.0 && y < 32.0;
}

int main(int argc, char **argv)
{
    const bool sabotage = argc > 1 && strcmp(argv[1], "sabotage") == 0;
    gate(sabotage);
    if (sabotage) {
        printf("rd_sheet_fold_draw_test: sabotage (the gate without its overlap rule): %s\n",
               s_fail ? "caught" : "NOT caught");
        return s_fail ? 0 : 1;
    }
    planes();
    const double quad[2][3][2] = {{{0, 0}, {32, 0}, {32, 32}}, {{0, 0}, {32, 32}, {0, 32}}};
    partition(quad, 2, -2.0, 34.0, inSquare, "a quad of two triangles");
    /* the sheets' shape: a 2 x 2 grid of quads about the centre, each split in two */
    double fan[8][3][2];
    int n = 0;
    for (int qy = 0; qy < 2; qy++) {
        for (int qx = 0; qx < 2; qx++) {
            const double x0 = 16.0 * qx, y0 = 16.0 * qy, x1 = x0 + 16.0, y1 = y0 + 16.0;
            const double a[3][2] = {{x0, y0}, {x1, y0}, {x1, y1}};
            const double b[3][2] = {{x0, y0}, {x1, y1}, {x0, y1}};
            memcpy(fan[n++], a, sizeof(a));
            memcpy(fan[n++], b, sizeof(b));
        }
    }
    partition((const double (*)[3][2])fan, 8, -2.0, 34.0, inSquare, "a 2 x 2 grid of 8");
    printf("rd_sheet_fold_draw_test: %s\n", s_fail ? "FAILED" : "ok");
    return s_fail ? 1 : 0;
}
