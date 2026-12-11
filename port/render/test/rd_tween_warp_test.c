/* rd_tween_warp_test.c: the stub's re-projection matrix
 * (port/render/rd_tween_math.c rd_tween_warp_matrix), CPU only.
 *
 * Two cameras made as the game's screen-view matrices are (a view, then a
 * projection to the GS screen about (2048, 2048) with GS Z = B / z): world
 * points seen by both are taken to each picture's (u, v, stored depth),
 * the destination's through the rows, and checked against the source's
 * (u, v):
 *   - the same camera: the identity's rows exactly (0 and 1 bits apart);
 *   - the camera moved sideways, forward and turned by a few degrees: every
 *     point within TOL of a texel (gsW x gsH) of the source's place;
 *   - a matrix that cannot be inverted, a zero frame, a zero depth scale:
 *     refused.
 * Exit 0 passed, 1 failed. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "rd_tween_math.h"

#define GSW 848u
#define GSH 448u
#define ZSCALE (1.0f / 16777216.0f) /* PSMZ24's */
#define FOCAL 600.0
#define ZB 1.0e9 /* GS Z = ZB / z: 1e7 at z 100 */
#define TOL 0.01 /* of a texel */

static int failures;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "rd_tween_warp: FAIL line %d: ", __LINE__);                            \
            fprintf(stderr, __VA_ARGS__);                                                          \
            fprintf(stderr, "\n");                                                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* column-major o = a b */
static void mul(const double *a, const double *b, double *o)
{
    for (int c = 0; c < 4; c++) {
        for (int r = 0; r < 4; r++) {
            double s = 0.0;
            for (int k = 0; k < 4; k++) {
                s += a[k * 4 + r] * b[c * 4 + k];
            }
            o[c * 4 + r] = s;
        }
    }
}

/* a screen-view: the view (a turn of yaw radians about Y, then the eye at
 * (ex, ey, ez)) and the projection to the GS screen */
static void screenView(double yaw, double ex, double ey, double ez, float out[16])
{
    double v[16], p[16], m[16];
    memset(v, 0, sizeof(v));
    const double c = cos(yaw), s = sin(yaw);
    /* view = R (x - e): rows of R */
    v[0] = c;
    v[8] = -s;
    v[5] = 1.0;
    v[2] = s;
    v[10] = c;
    v[15] = 1.0;
    v[12] = -(c * ex - s * ez);
    v[13] = -ey;
    v[14] = -(s * ex + c * ez);
    memset(p, 0, sizeof(p));
    p[0] = FOCAL;
    p[8] = 2048.0;
    p[5] = FOCAL;
    p[9] = 2048.0;
    p[14] = ZB;  /* Z = ZB (row 2: w-column ZB, z-column 0) */
    p[11] = 1.0; /* W = z */
    mul(p, v, m);
    for (int i = 0; i < 16; i++) {
        out[i] = (float)m[i];
    }
}

/* a world point's (u, v, stored depth) through sv; false behind the eye */
static int project(const float sv[16], const double w[3], double out[3])
{
    double h[4];
    for (int r = 0; r < 4; r++) {
        h[r] = sv[0 * 4 + r] * w[0] + sv[1 * 4 + r] * w[1] + sv[2 * 4 + r] * w[2] + sv[12 + r];
    }
    if (!(h[3] > 1e-6)) {
        return 0;
    }
    const double X = h[0] / h[3], Y = h[1] / h[3], Z = h[2] / h[3];
    out[0] = (X - (2048.0 - GSW / 2u)) / GSW;
    out[1] = (Y - (2048.0 - GSH / 2u)) / GSH;
    out[2] = Z * ZSCALE;
    return out[0] > 0.0 && out[0] < 1.0 && out[1] > 0.0 && out[1] < 1.0;
}

static double apply(const float rows[12], const double q[3], double *u, double *v)
{
    const double x = rows[0] * q[0] + rows[1] * q[1] + rows[2] * q[2] + rows[3];
    const double y = rows[4] * q[0] + rows[5] * q[1] + rows[6] * q[2] + rows[7];
    const double w = rows[8] * q[0] + rows[9] * q[1] + rows[10] * q[2] + rows[11];
    *u = x / w;
    *v = y / w;
    return w;
}

/* every grid point seen by both cameras within TOL texels; how many checked */
static int sweep(const float src[16], const float dst[16], double *worst)
{
    float rows[12];
    if (!rd_tween_warp_matrix(src, dst, GSW, GSH, ZSCALE, rows)) {
        return -1;
    }
    int n = 0;
    *worst = 0.0;
    for (int i = -20; i <= 20; i++) {
        for (int j = -10; j <= 10; j++) {
            for (int k = 1; k <= 8; k++) {
                const double w[3] = {i * 4.0, j * 3.0, 40.0 + k * 60.0};
                double a[3], b[3], u, v;
                if (!project(src, w, a) || !project(dst, w, b)) {
                    continue;
                }
                if (!(apply(rows, b, &u, &v) > 0.0)) {
                    *worst = 1e9;
                    continue;
                }
                const double e = fmax(fabs(u - a[0]) * GSW, fabs(v - a[1]) * GSH);
                *worst = fmax(*worst, e);
                n++;
            }
        }
    }
    return n;
}

int main(void)
{
    float a[16], b[16], rows[12];
    screenView(0.0, 0.0, 0.0, 0.0, a);
    CHECK(rd_tween_warp_matrix(a, a, GSW, GSH, ZSCALE, rows), "the same camera refused");
    static const float kId[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1};
    CHECK(memcmp(rows, kId, sizeof(kId)) == 0, "the same camera: not the identity's rows");

    static const double kMoves[][4] = {
        {0.0, 1.5, 0.0, 0.0},    /* sideways */
        {0.0, 0.0, 0.0, 4.0},    /* forward */
        {0.05, 0.0, 0.0, 0.0},   /* turned about 2.9 degrees */
        {-0.03, -2.0, 0.5, 3.0}, /* all of them */
    };
    for (size_t m = 0; m < sizeof(kMoves) / sizeof(kMoves[0]); m++) {
        screenView(kMoves[m][0], kMoves[m][1], kMoves[m][2], kMoves[m][3], b);
        double worst = 0.0;
        const int n = sweep(a, b, &worst);
        CHECK(n > 100, "move %zu: %d points seen by both cameras", m, n);
        CHECK(worst <= TOL, "move %zu: a point %.6f texels from the copy's place", m, worst);
        printf("rd_tween_warp: move %zu: %d points, the farthest %.2e texels\n", m, n, worst);
    }

    float z[16];
    memset(z, 0, sizeof(z));
    CHECK(!rd_tween_warp_matrix(a, z, GSW, GSH, ZSCALE, rows), "a singular camera taken");
    CHECK(!rd_tween_warp_matrix(a, b, 0, GSH, ZSCALE, rows), "a zero frame taken");
    CHECK(!rd_tween_warp_matrix(a, b, GSW, GSH, 0.0f, rows), "a zero depth scale taken");
    if (failures) {
        fprintf(stderr, "rd_tween_warp: %d failures\n", failures);
        return 1;
    }
    printf("rd_tween_warp: ok\n");
    return 0;
}
