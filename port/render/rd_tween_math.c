/* rd_tween_math.c: the stub's re-projection matrix (rd_tween.h
 * rd_tween_warp_matrix), pure: the tests build it with no renderer
 * (rd_tween_warp_test).
 *
 * A screen-view matrix (RdVuCommon.screenView, column-major) takes a world
 * point to the GS screen, homogeneous: X / W, Y / W the GS pixel, Z / W
 * the GS depth.  SCENE stores the depth as GS Z times its scale
 * (rd_target_z_scale) and covers the gsW x gsH frame about (2048, 2048).
 * So a pixel (u, v) of this picture with the copy's stored depth d at it
 * is, in this picture's GS screen, (u gsW + 2048 - gsW / 2, v gsH + 2048 -
 * gsH / 2, d / scale, 1) (Tin); this picture's screen-view's inverse takes
 * it to the world, the copy's screen-view to the copy's GS screen, and
 * Tout back to the copy's (u, v) after the divide.  Only rows 0, 1 and 3
 * of the product are the shader's (the copy's u, v and w). */
#include <math.h>
#include <string.h>

#include "rd_tween_math.h"

static void mul4(const double *a, const double *b, double *o)
{
    /* column-major: o = a b */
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

static bool inv4(const double *m, double *o)
{
    double a[4][8];
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            a[r][c] = m[c * 4 + r];
            a[r][c + 4] = r == c ? 1.0 : 0.0;
        }
    }
    for (int c = 0; c < 4; c++) {
        int p = c;
        for (int r = c + 1; r < 4; r++) {
            if (fabs(a[r][c]) > fabs(a[p][c])) {
                p = r;
            }
        }
        if (!(fabs(a[p][c]) > 1e-300)) {
            return false;
        }
        if (p != c) {
            for (int k = 0; k < 8; k++) {
                const double t = a[c][k];
                a[c][k] = a[p][k];
                a[p][k] = t;
            }
        }
        const double d = a[c][c];
        for (int k = 0; k < 8; k++) {
            a[c][k] /= d;
        }
        for (int r = 0; r < 4; r++) {
            if (r != c && a[r][c] != 0.0) {
                const double f = a[r][c];
                for (int k = 0; k < 8; k++) {
                    a[r][k] -= f * a[c][k];
                }
            }
        }
    }
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            o[c * 4 + r] = a[r][c + 4];
        }
    }
    return true;
}

bool rd_tween_warp_matrix(const float srcSv[16], const float dstSv[16], uint32_t gsW, uint32_t gsH,
                          float zScale, float rows[12])
{
    if (gsW == 0 || gsH == 0 || !(zScale > 0.0f)) {
        return false;
    }
    if (memcmp(srcSv, dstSv, 16 * sizeof(float)) == 0) {
        /* the same camera: the copy where the pixel is, exactly */
        memset(rows, 0, 12 * sizeof(float));
        rows[0] = 1.0f;
        rows[5] = 1.0f;
        rows[11] = 1.0f;
        return true;
    }
    double s[16], d[16], di[16], tin[16], tout[16], a[16], b[16], m[16];
    for (int i = 0; i < 16; i++) {
        s[i] = srcSv[i];
        d[i] = dstSv[i];
    }
    if (!inv4(d, di)) {
        return false;
    }
    /* Tin: (u, v, depth, 1) to GS screen (X, Y, Z, 1); Tout: GS screen to
       (u, v, *, w), column-major */
    const double ox = 2048.0 - (double)(gsW / 2u), oy = 2048.0 - (double)(gsH / 2u);
    memset(tin, 0, sizeof(tin));
    tin[0] = (double)gsW;
    tin[5] = (double)gsH;
    tin[10] = 1.0 / (double)zScale;
    tin[12] = ox;
    tin[13] = oy;
    tin[15] = 1.0;
    memset(tout, 0, sizeof(tout));
    tout[0] = 1.0 / (double)gsW;
    tout[5] = 1.0 / (double)gsH;
    tout[10] = 1.0;
    tout[12] = -ox / (double)gsW;
    tout[13] = -oy / (double)gsH;
    tout[15] = 1.0;
    mul4(di, tin, a); /* (u, v, depth, 1) to the world */
    mul4(s, a, b);    /* to the copy's GS screen */
    mul4(tout, b, m); /* to the copy's (u, v) */
    for (int c = 0; c < 4; c++) {
        rows[0 + c] = (float)m[c * 4 + 0];
        rows[4 + c] = (float)m[c * 4 + 1];
        rows[8 + c] = (float)m[c * 4 + 3];
    }
    for (int i = 0; i < 12; i++) {
        if (!isfinite(rows[i])) {
            return false;
        }
    }
    return true;
}
