/* rd_sheet_fold_draw_test.c (rd_sheet_fold_draw, CPU): the sheet fold's gate and its triangle
 * table (port/render/rd_sheet_fold_draw.h; docs/port/RENDER_PERF_3.md "The boat's stacked sheets
 * folded"), no device:
 *   the gate on the frames' runs as the design measured them (the boat's 21 layers at 8.30 times
 *     their union over the whole target: taken; the bubbles' 32 layers at 1.97 times: refused
 *     for overlap; the window fog's 9 at 1.64: refused; 7 layers: refused; a union under half
 *     the target: refused) and at its edges (8 layers, exactly 4 times, exactly half: taken);
 *   a triangle's texels: its corners' values back from its planes, its inside positive, a point
 *     outside refused, a degenerate triangle refused;
 *   coverage as the table's triangles give it in float (the earlier form's test): a quad of two triangles and a
 *     fan of eight sampled on a 1/16 GS pixel grid, the shared edges and corners included:
 *     every sample inside the quad is covered by exactly one triangle, none outside by any;
 *   the lean form's layer (rd_sfd_lean) on one of the boat's sheets (its 8 triangles' corners as
 *     the frame has them): taken, 8 outline edges, the one UV map within RD_SFD_MAP_MISS, the
 *     outline's test (rd_sfd_lean_inside) and the triangles' union agreeing at every half GS
 *     pixel of its box and every sixteenth near its corners, and disagreeing once its reflex
 *     corners' unions are dropped; a planar colour taken, a colour off its plane refused, two
 *     triangles apart refused, a bent UV map refused; its outline's kind (rd_sfd_outline_kind)
 *     "other" with 8 edges, an axis-aligned quad's a box, a turned one's a turned rectangle;
 *   the split (rd_sfd_split) of a staggered stack of 19 boxes: at most RD_SFD_REGIONS
 *     rectangles tiling the union (their areas summing to it, none overlapping), each naming
 *     exactly the boxes that meet it, and fewer taps a fragment than the 19 of one draw.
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

/* the boat's sheet (worst-42-4436, list 5's run, its fourth folded layer): 8 triangles of a 3 x 3
   grid of corners on the 12.4 grid (a square turned about 35 degrees), S and T at its corners
   (Q 0.001652 at every one), colour 47 58 62 at every one */
static const double k_boat[8][3][4] = {
    {{2852.1875, 2522.5625, 0.000000, 0.001652},
     {2514.3750, 2280.4375, 0.000000, 0.000826},
     {3060.5625, 2126.8125, 0.000826, 0.001652}},
    {{2514.3750, 2280.4375, 0.000000, 0.000826},
     {3060.5625, 2126.8125, 0.000826, 0.001652},
     {2722.7500, 1884.6875, 0.000826, 0.000826}},
    {{3060.5625, 2126.8125, 0.000826, 0.001652},
     {2722.7500, 1884.6875, 0.000826, 0.000826},
     {2931.1250, 1489.0000, 0.001652, 0.000826}},
    {{2722.7500, 1884.6875, 0.000826, 0.000826},
     {2931.1250, 1489.0000, 0.001652, 0.000826},
     {2385.0000, 1642.6250, 0.000826, 0.000000}},
    {{2931.1250, 1489.0000, 0.001652, 0.000826},
     {2385.0000, 1642.6250, 0.000826, 0.000000},
     {2593.3750, 1246.8750, 0.001652, 0.000000}},
    {{2722.7500, 1884.6875, 0.000826, 0.000826},
     {2385.0000, 1642.6250, 0.000826, 0.000000},
     {2514.3750, 2280.4375, 0.000000, 0.000826}},
    {{2385.0000, 1642.6250, 0.000826, 0.000000},
     {2514.3750, 2280.4375, 0.000000, 0.000826},
     {2176.6250, 2038.3125, 0.000000, 0.000000}},
    {{3060.5625, 2126.8125, 0.000826, 0.001652},
     {3268.9375, 1731.0625, 0.001652, 0.001652},
     {2931.1250, 1489.0000, 0.001652, 0.000826}},
};

/* the lean layer of n triangles (k_boat's form: x, y, S, T; colour col[t][c] or the boat's) */
static bool leanOf(const double (*tri)[3][4], uint32_t n, const double (*col)[3][3], double q,
                   uint32_t t32[16][32], uint32_t *out, double *miss)
{
    int32_t t16[16][3][2];
    double val[16][3][6];
    const double ax = tri[0][0][0], ay = tri[0][0][1];
    for (uint32_t t = 0; t < n; t++) {
        double xy[3][2];
        for (int c = 0; c < 3; c++) {
            xy[c][0] = tri[t][c][0] - ax;
            xy[c][1] = tri[t][c][1] - ay;
            t16[t][c][0] = (int32_t)lround(xy[c][0] * 16.0);
            t16[t][c][1] = (int32_t)lround(xy[c][1] * 16.0);
            for (int k = 0; k < 3; k++) {
                val[t][c][k] = col ? col[t][c][k] : (k == 0 ? 47.0 : k == 1 ? 58.0 : 62.0);
            }
            val[t][c][3] = tri[t][c][2];
            val[t][c][4] = tri[t][c][3];
            val[t][c][5] = q;
        }
        if (!rd_sfd_tri(xy, (const double (*)[6])val[t], t32[t])) {
            return false;
        }
    }
    return rd_sfd_lean((const uint32_t (*)[32])t32, (const int32_t (*)[3][2])t16,
                       (const double (*)[3][6])val, n, 64.0, 64.0, out, miss);
}

/* the lean layer's outline (rd_sfd_lean_inside, the shader's test) against its triangles'
   union, at every half GS pixel of its box and every sixteenth near its corners; returns the
   samples that disagree */
static uint64_t outlineAgainst(const double (*tri)[3][4], uint32_t n, const uint32_t t32[16][32],
                               const uint32_t *out, uint64_t *samples)
{
    const double ax = tri[0][0][0], ay = tri[0][0][1];
    double lo[2] = {1e30, 1e30}, hi[2] = {-1e30, -1e30};
    for (uint32_t t = 0; t < n; t++) {
        for (int c = 0; c < 3; c++) {
            for (int k = 0; k < 2; k++) {
                const double v = tri[t][c][k] - (k ? ay : ax);
                lo[k] = fmin(lo[k], v);
                hi[k] = fmax(hi[k], v);
            }
        }
    }
    uint64_t bad = 0;
    *samples = 0;
    for (int pass = 0; pass < 2; pass++) {
        for (uint32_t t = 0; t < (pass ? n : 1u); t++) {
            for (int c = 0; c < (pass ? 3 : 1); c++) {
                const double step = pass ? 1.0 / 16.0 : 0.5;
                const double x0 = pass ? tri[t][c][0] - ax - 2.0 : lo[0] - 2.0;
                const double x1 = pass ? tri[t][c][0] - ax + 2.0 : hi[0] + 2.0;
                const double y0 = pass ? tri[t][c][1] - ay - 2.0 : lo[1] - 2.0;
                const double y1 = pass ? tri[t][c][1] - ay + 2.0 : hi[1] + 2.0;
                for (double y = y0; y <= y1; y += step) {
                    for (double x = x0; x <= x1; x += step) {
                        bool any = false;
                        for (uint32_t k = 0; k < n && !any; k++) {
                            any = inside(t32[k], (float)x, (float)y);
                        }
                        bad += any != rd_sfd_lean_inside(out, (float)x, (float)y);
                        (*samples)++;
                    }
                }
            }
        }
    }
    return bad;
}

static void kinds(const uint32_t *boat);

static void lean(void)
{
    uint32_t t32[16][32], out[RD_SFD_LVEC * 4u];
    double miss = 0.0;
    check(leanOf(k_boat, 8, NULL, 0.001652, t32, out, &miss), "the boat's sheet taken as lean");
    uint32_t edges = 0, reflex = 0;
    for (uint32_t i = 0; i < RD_SFD_EDGES; i++) {
        const uint32_t *e = out + 4u * (7u + i);
        edges += !(ff(e[0]) == 0.0f && ff(e[1]) == 0.0f);
        reflex += (e[3] >> 1) & 1u;
    }
    uint64_t samples = 0;
    const uint64_t bad = outlineAgainst(k_boat, 8, t32, out, &samples);
    char msg[240];
    snprintf(msg, sizeof(msg),
             "the boat's sheet: %u outline edges, %u reflex corners, the one map's miss %.4f "
             "texels, %llu of %llu samples where the outline and the triangles disagree",
             edges, reflex, miss, (unsigned long long)bad, (unsigned long long)samples);
    check(edges == 8u && bad == 0u && miss < RD_SFD_MAP_MISS, msg);
    printf("rd_sheet_fold_draw_test: %s\n", msg);
    kinds(out);
    /* the reflex corners' union matters: the outline with every group closed (the half-planes
       intersected) leaves samples of the triangles out */
    for (uint32_t i = 0; i < RD_SFD_EDGES; i++) {
        out[4u * (7u + i) + 3u] &= ~2u;
    }
    const uint64_t bad2 = outlineAgainst(k_boat, 8, t32, out, &samples);
    check(reflex == 0u || bad2 > 0u, "the outline without its reflex unions disagrees");
    printf("rd_sheet_fold_draw_test: the outline without its reflex unions: %llu samples "
           "disagree\n",
           (unsigned long long)bad2);
    /* the colour one plane (the corners' colours a plane: taken; one corner off: refused) */
    double col[8][3][3];
    for (int t = 0; t < 8; t++) {
        for (int c = 0; c < 3; c++) {
            col[t][c][0] = 0.02 * k_boat[t][c][0];
            col[t][c][1] = 100.0 - 0.01 * k_boat[t][c][1];
            col[t][c][2] = 30.0;
        }
    }
    check(leanOf(k_boat, 8, (const double (*)[3][3])col, 0.001652, t32, out, &miss),
          "a planar colour taken");
    col[2][2][1] += 5.0;
    check(!leanOf(k_boat, 8, (const double (*)[3][3])col, 0.001652, t32, out, &miss),
          "a colour off its plane refused");
    /* two triangles apart: not one outline */
    const double apart[2][3][4] = {{{0, 0, 0, 0}, {16, 0, 1, 0}, {0, 16, 0, 1}},
                                   {{40, 40, 0, 0}, {56, 40, 1, 0}, {40, 56, 0, 1}}};
    check(!leanOf(apart, 2, NULL, 1.0, t32, out, &miss), "two triangles apart refused");
    /* a UV map that two triangles do not share: refused for its miss */
    const double bent[2][3][4] = {{{0, 0, 0, 0}, {32, 0, 1, 0}, {32, 32, 1, 1}},
                                  {{0, 0, 0, 0}, {32, 32, 1, 1}, {0, 32, 0.3, 1}}};
    check(!leanOf(bent, 2, NULL, 1.0, t32, out, &miss) && miss > RD_SFD_MAP_MISS,
          "a bent UV map refused");
}

/* the outline's kind: an axis-aligned quad a box, a turned quad a turned rectangle */
static void kinds(const uint32_t *boat)
{
    uint32_t edges = 0;
    check(rd_sfd_outline_kind(boat, &edges) == 2 && edges == 8u,
          "the boat's sheet's outline is neither a box nor a turned rectangle (8 edges)");
    uint32_t t32[16][32], out[RD_SFD_LVEC * 4u];
    double miss = 0.0;
    const double box[2][3][4] = {{{100, 100, 0, 0}, {132, 100, 1, 0}, {132, 132, 1, 1}},
                                 {{100, 100, 0, 0}, {132, 132, 1, 1}, {100, 132, 0, 1}}};
    check(leanOf(box, 2, NULL, 1.0, t32, out, &miss), "an axis-aligned quad taken as lean");
    check(rd_sfd_outline_kind(out, &edges) == 0 && edges == 4u, "an axis-aligned quad is a box");
    const double turned[2][3][4] = {{{100, 100, 0, 0}, {132, 108, 1, 0}, {124, 140, 1, 1}},
                                    {{100, 100, 0, 0}, {124, 140, 1, 1}, {92, 132, 0, 1}}};
    check(leanOf(turned, 2, NULL, 1.0, t32, out, &miss), "a turned quad taken as lean");
    check(rd_sfd_outline_kind(out, &edges) == 1 && edges == 4u,
          "a turned quad is a turned rectangle");
}

/* the split of a staggered stack of 19 boxes over a 3040 x 1440 target */
static void split(void)
{
    double box[19][4];
    for (int l = 0; l < 19; l++) {
        const double x = 40.0 + 130.0 * l, y = 20.0 + 40.0 * (l % 7);
        box[l][0] = x;
        box[l][1] = y;
        box[l][2] = x + 900.0;
        box[l][3] = y + 1100.0;
    }
    const int32_t uni[4] = {40, 20, 3280 < 3040 ? 3280 : 3040, 1360};
    RdSfdSplit s;
    rd_sfd_split((const double (*)[4])box, 19, uni, RD_SFD_REGIONS, &s);
    double area = 0.0;
    bool overlap = false, names = true;
    for (uint32_t i = 0; i < s.regions; i++) {
        const int32_t *r = s.rect[i];
        area += (double)(r[2] - r[0]) * (r[3] - r[1]);
        for (uint32_t j = i + 1; j < s.regions; j++) {
            const int32_t *q = s.rect[j];
            overlap = overlap || (r[0] < q[2] && q[0] < r[2] && r[1] < q[3] && q[1] < r[3]);
        }
        uint32_t c = 0;
        for (int l = 0; l < 19; l++) {
            const bool meets =
                box[l][0] < r[2] && box[l][2] > r[0] && box[l][1] < r[3] && box[l][3] > r[1];
            if (meets) {
                names = names && c < s.count[i] && s.layer[i][c] == (uint8_t)l;
                c++;
            }
        }
        names = names && c == s.count[i];
    }
    double taps = 0.0;
    uint32_t most = 0;
    rd_sfd_split_taps(&s, &taps, &most);
    char msg[240];
    snprintf(msg, sizeof(msg),
             "the split of 19 staggered boxes: %u regions, %u draws, area %.0f of %.0f, taps a "
             "fragment %.2f (largest %u)",
             s.regions, rd_sfd_split_draws(&s), area, (double)(uni[2] - uni[0]) * (uni[3] - uni[1]),
             taps, most);
    check(s.regions >= 2u && s.regions <= RD_SFD_REGIONS && !overlap && names &&
              area == (double)(uni[2] - uni[0]) * (uni[3] - uni[1]) && taps < 19.0,
          msg);
    printf("rd_sheet_fold_draw_test: %s\n", msg);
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
    lean();
    split();
    printf("rd_sheet_fold_draw_test: %s\n", s_fail ? "FAILED" : "ok");
    return s_fail ? 1 : 0;
}
