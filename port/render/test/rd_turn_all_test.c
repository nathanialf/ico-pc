/* rd_turn_all_test.c: the pure parts of the present turned in one pass
 * (port/render/rd_turn_all.c, CPU only): the reasons in their order, a
 * 12.4 point turned for each quarter turn (the pixel table of rd_prerotate.c)
 * and its range, the gate's counts and verdicts, the 10 s line's text. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_turn_all.h"

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

int main(void)
{
    /* the reasons: the scaled blit and the overlay are none; the others in order */
    RdTurnFoldPresent fp;
    memset(&fp, 0, sizeof(fp));
    fp.formatOk = true;
    fp.batches = 9;
    fp.oneToOne = false;
    CHECK(rd__turn_all_why(&fp, false, true) == RD_TA_FOLD);
    CHECK(rd__turn_all_why(&fp, false, false) == RD_TA_RANGE);
    CHECK(rd__turn_all_why(&fp, true, false) == RD_TA_GRID);
    fp.formatOk = false;
    CHECK(rd__turn_all_why(&fp, true, true) == RD_TA_FORMAT);
    fp.capture = true;
    CHECK(rd__turn_all_why(&fp, true, true) == RD_TA_CAPTURE);
    fp.scene = true;
    CHECK(rd__turn_all_why(&fp, true, true) == RD_TA_SCENE);
    fp.depth = true;
    CHECK(rd__turn_all_why(&fp, true, true) == RD_TA_DEPTH);
    fp.crt = true;
    CHECK(rd__turn_all_why(&fp, true, true) == RD_TA_CRT);
    for (int i = 0; i < RD_TA_COUNT; i++) {
        CHECK(strcmp(rd__turn_all_words(i), "?") != 0);
    }
    /* a pixel (x, y) of a 10 x 6 picture: its centre (x + 0.5, y + 0.5) in
       12.4 lands on the centre of the image's pixel by the table: 1
       (h - 1 - y, x), 2 (w - 1 - x, h - 1 - y), 3 (y, w - 1 - x) */
    for (uint32_t q = 0; q < 4; q++) {
        for (int32_t y = 0; y < 6; y++) {
            for (int32_t x = 0; x < 10; x++) {
                int32_t X, Y;
                CHECK(rd__turn_xy16(q, 10, 6, x * 16 + 8, y * 16 + 8, &X, &Y));
                const int32_t ex = q == 1 ? 5 - y : q == 2 ? 9 - x : q == 3 ? y : x;
                const int32_t ey = q == 1 ? x : q == 2 ? 5 - y : q == 3 ? 9 - x : y;
                CHECK(X == ex * 16 + 8 && Y == ey * 16 + 8);
            }
        }
    }
    /* the range: below the picture's far edge turns negative */
    int32_t X, Y;
    CHECK(!rd__turn_xy16(1, 10, 6, 0, 7 * 16, &X, &Y));
    CHECK(rd__turn_xy16(1, 10, 6, 0, 6 * 16, &X, &Y) && X == 0);
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    v[1].x = 10 * 16;
    v[1].y = 6 * 16;
    CHECK(rd__turn_all_range_ok(v, 2, 3, 10, 6));
    v[1].x = 11 * 16;
    CHECK(!rd__turn_all_range_ok(v, 2, 3, 10, 6));

    /* the fill rule's nudge, against brute force: for each rule (a tie at the
       low or the high edge of each framebuffer axis), each quarter turn and
       every sprite of a 10 x 6 picture with corners on the half and quarter
       pixel grid, the pixels the turned sprite covers once moved by the
       nudge are the turned pixels the upright one covers (a pixel centre
       c, in 12.4, inside [e0, e1) under a low rule, (e0, e1] under a high) */
    {
        enum { PW = 10, PH = 6 };

        uint32_t mismatches = 0, tiesSeen = 0;
        for (int rule = 0; rule < 4; rule++) {
            const bool lx = (rule & 1) != 0, ly = (rule & 2) != 0;
            for (uint32_t q = 0; q < 4; q++) {
                float nx, ny;
                rd__turn_all_nudge(q, lx, ly, &nx, &ny);
                CHECK(nx == 0.0f || nx == RD_TA_NUDGE || nx == -RD_TA_NUDGE);
                CHECK(ny == 0.0f || ny == RD_TA_NUDGE || ny == -RD_TA_NUDGE);
                CHECK(q != 0 || (nx == 0.0f && ny == 0.0f));
                for (int32_t x0 = 0; x0 < PW * 16; x0 += 4) {
                    for (int32_t x1 = x0 + 4; x1 <= PW * 16; x1 += 12) {
                        for (int32_t y0 = 8; y0 < PH * 16; y0 += 20) {
                            const int32_t y1 = y0 + 24 <= PH * 16 ? y0 + 24 : PH * 16;
                            int32_t ax, ay, bx, by;
                            (void)rd__turn_xy16(q, PW, PH, x0, y0, &ax, &ay);
                            (void)rd__turn_xy16(q, PW, PH, x1, y1, &bx, &by);
                            const float X0 = (float)(ax < bx ? ax : bx) + nx * 16.0f;
                            const float X1 = (float)(ax < bx ? bx : ax) + nx * 16.0f;
                            const float Y0 = (float)(ay < by ? ay : by) + ny * 16.0f;
                            const float Y1 = (float)(ay < by ? by : ay) + ny * 16.0f;
                            for (int32_t py = 0; py < PH; py++) {
                                for (int32_t px = 0; px < PW; px++) {
                                    const int32_t cx = px * 16 + 8, cy = py * 16 + 8;
                                    tiesSeen += cx == x0 || cx == x1 || cy == y0 || cy == y1;
                                    const bool up =
                                        (lx ? (x0 <= cx && cx < x1) : (x0 < cx && cx <= x1)) &&
                                        (ly ? (y0 <= cy && cy < y1) : (y0 < cy && cy <= y1));
                                    const int32_t ex = q == 1   ? PH - 1 - py
                                                       : q == 2 ? PW - 1 - px
                                                       : q == 3 ? py
                                                                : px;
                                    const int32_t ey = q == 1   ? px
                                                       : q == 2 ? PH - 1 - py
                                                       : q == 3 ? PW - 1 - px
                                                                : py;
                                    const float CX = (float)(ex * 16 + 8),
                                                CY = (float)(ey * 16 + 8);
                                    const bool tu =
                                        (lx ? (X0 <= CX && CX < X1) : (X0 < CX && CX <= X1)) &&
                                        (ly ? (Y0 <= CY && CY < Y1) : (Y0 < CY && CY <= Y1));
                                    mismatches += up != tu;
                                }
                            }
                        }
                    }
                }
            }
        }
        printf("rd_turn_all: nudge: %u ties seen, %u pixels the turn moved\n", tiesSeen,
               mismatches);
        CHECK(tiesSeen > 0);
        CHECK(mismatches == 0);
        /* the measured case's numbers: without the nudge a 180-degree turn
           moves the self-test's sprite at four half-pixel edges by a pixel
           both ways (rd_turn_all.h) */
        float nx, ny;
        rd__turn_all_nudge(2, true, true, &nx, &ny);
        CHECK(nx == RD_TA_NUDGE && ny == RD_TA_NUDGE);
        rd__turn_all_nudge(2, false, true, &nx, &ny);
        CHECK(nx == -RD_TA_NUDGE && ny == RD_TA_NUDGE);
    }

    /* the texture coordinates taken back by the nudge: a triangle's u and v
       read at a pixel centre after the drawing moved by (nx, ny) are what
       the unmoved triangle gave there; a line's along it; none moved
       without a nudge */
    {
        IcoSpriteVertex t[6];
        memset(t, 0, sizeof(t));
        /* a sprite's two triangles (expand's order) at 12.4 corners
           (100.5, 40.25) to (164.5, 72.5), u 3..67, v 10..42.5, and a
           slanted triangle */
        static const uint16_t xy[6][2] = {{1608, 644},  {2632, 644}, {1608, 1160},
                                          {1608, 1160}, {2632, 644}, {2600, 1400}};
        static const float uv[6][2] = {{3.0f, 10.0f}, {67.0f, 10.0f}, {3.0f, 42.5f},
                                       {3.0f, 42.5f}, {67.0f, 10.0f}, {60.0f, 77.0f}};
        for (int i = 0; i < 6; i++) {
            t[i].x = xy[i][0];
            t[i].y = xy[i][1];
            t[i].u = uv[i][0];
            t[i].v = uv[i][1];
        }
        IcoSpriteVertex m[6];
        memcpy(m, t, sizeof(m));
        const float nx = -RD_TA_NUDGE, ny = RD_TA_NUDGE;
        rd__turn_all_shift_attrs(m, 6, RD_PRIM_TRIANGLES, nx, ny);
        double worst = 0.0;
        for (int tri = 0; tri < 2; tri++) {
            const IcoSpriteVertex *a = t + tri * 3, *b = m + tri * 3;
            /* the centroid and two points inside: barycentric weights */
            static const double kw[3][3] = {
                {1.0 / 3, 1.0 / 3, 1.0 / 3}, {0.6, 0.3, 0.1}, {0.15, 0.15, 0.7}};
            for (int k = 0; k < 3; k++) {
                double qx = 0.0, qy = 0.0, ua = 0.0, va = 0.0;
                for (int j = 0; j < 3; j++) {
                    qx += kw[k][j] * a[j].x / 16.0;
                    qy += kw[k][j] * a[j].y / 16.0;
                    ua += kw[k][j] * a[j].u;
                    va += kw[k][j] * a[j].v;
                }
                /* the moved triangle's weights at (qx, qy): its vertices at
                   p + n, so the weights of (qx - nx, qy - ny) on the old */
                const double px = qx - nx, py = qy - ny;
                const double x0 = a[0].x / 16.0, y0 = a[0].y / 16.0;
                const double x1 = a[1].x / 16.0, y1 = a[1].y / 16.0;
                const double x2 = a[2].x / 16.0, y2 = a[2].y / 16.0;
                const double det = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
                const double w1 = ((px - x0) * (y2 - y0) - (x2 - x0) * (py - y0)) / det;
                const double w2 = ((x1 - x0) * (py - y0) - (px - x0) * (y1 - y0)) / det;
                const double w0 = 1.0 - w1 - w2;
                const double ub = w0 * b[0].u + w1 * b[1].u + w2 * b[2].u;
                const double vb = w0 * b[0].v + w1 * b[1].v + w2 * b[2].v;
                const double e = fabs(ub - ua) > fabs(vb - va) ? fabs(ub - ua) : fabs(vb - va);
                worst = e > worst ? e : worst;
            }
        }
        printf("rd_turn_all: texture coordinates after the nudge: %.6f texels at most off\n",
               worst);
        CHECK(worst < 1e-4);
        /* the sprite's u moves by its 1 texel a pixel times nx */
        CHECK(fabs((double)m[0].u - (3.0 + nx)) < 1e-5);
        /* a line from (10, 10) to (30, 10), u 0..40: 2 a pixel along x */
        IcoSpriteVertex l[2];
        memset(l, 0, sizeof(l));
        l[0].x = 160;
        l[0].y = 160;
        l[1].x = 480;
        l[1].y = 160;
        l[1].u = 40.0f;
        rd__turn_all_shift_attrs(l, 2, RD_PRIM_LINES, nx, ny);
        CHECK(fabs((double)l[0].u - 2.0 * nx) < 1e-6 &&
              fabs((double)l[1].u - (40.0 + 2.0 * nx)) < 1e-5);
        /* no nudge: untouched */
        memcpy(m, t, sizeof(m));
        rd__turn_all_shift_attrs(m, 6, RD_PRIM_TRIANGLES, 0.0f, 0.0f);
        CHECK(memcmp(m, t, sizeof(m)) == 0);
    }

    /* the gate: 100 x 100 */
    enum { W = 100, H = 100 };

    static uint8_t a[W * H * 4], b[W * H * 4];
    for (int i = 0; i < W * H * 4; i++) {
        a[i] = b[i] = (uint8_t)(i * 7);
    }
    RdTurnAllGate g;
    rd__turn_all_gate(a, W * 4, b, W * 4, W, H, &g);
    CHECK(g.holds && g.differ == 0 && g.pixels == W * H);
    b[5 * W * 4 + 7 * 4] ^= 1; /* one level */
    rd__turn_all_gate(a, W * 4, b, W * 4, W, H, &g);
    CHECK(g.holds && g.differ == 1 && g.wide == 0 && g.largest == 1);
    for (int y = 10; y < 40; y++) { /* a wide line one pixel across: 30 pixels */
        b[y * W * 4 + 50 * 4 + 1] ^= 0x40;
    }
    rd__turn_all_gate(a, W * 4, b, W * 4, W, H, &g);
    CHECK(g.holds && g.wide == 30 && !g.block);
    b[20 * W * 4 + 51 * 4] ^= 0x40; /* a 2 x 2 wide block */
    b[21 * W * 4 + 51 * 4] ^= 0x40;
    rd__turn_all_gate(a, W * 4, b, W * 4, W, H, &g);
    CHECK(!g.holds && g.block);
    memcpy(b, a, sizeof(b));
    for (int i = 0; i < 200; i++) { /* 200 pixels a level apart, scattered: past 128 */
        b[(i * 37 % (W * H)) * 4] ^= 1;
    }
    rd__turn_all_gate(a, W * 4, b, W * 4, W, H, &g);
    CHECK(!g.holds && g.wide == 0);
    /* the line */
    uint64_t why[RD_TA_COUNT];
    memset(why, 0, sizeof(why));
    why[RD_TA_CRT] = 2;
    char line[1024];
    (void)rd__turn_all_line_text(line, sizeof(line), 10, 4, 6, why, 3040, 1440);
    CHECK(strstr(line,
                 "window: turn all: 10 presents drawn turned in one pass (4 with the box "
                 "blit scaled, 6 with the overlay), 2 kept the turn pass (2 the CRT filter") !=
          NULL);
    CHECK(strstr(line, "10 full-window passes fewer (43.8 Mpx of 3040x1440") != NULL);
    printf("%s\n", line);
    if (failures) {
        printf("rd_turn_all: %d failures\n", failures);
        return 1;
    }
    printf("rd_turn_all: ok\n");
    return 0;
}
