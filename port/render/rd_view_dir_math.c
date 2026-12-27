/* rd_view_dir_math.c: a view matrix's eye and direction (rd_view_dir.h). */
#include "rd_view_dir.h"

#include <math.h>

bool rd_view_dir_of(const float view[16], const float proj[16], float eye[3], float dir[3])
{
    /* x' = R x + t: the eye is -R^-1 t; R's rows r0, r1, r2 */
    const double r0[3] = {view[0], view[4], view[8]}, r1[3] = {view[1], view[5], view[9]},
                 r2[3] = {view[2], view[6], view[10]};
    const double t[3] = {view[12], view[13], view[14]};
    /* R^-1's columns: r1 x r2, r2 x r0, r0 x r1 over the determinant */
    const double c0[3] = {r1[1] * r2[2] - r1[2] * r2[1], r1[2] * r2[0] - r1[0] * r2[2],
                          r1[0] * r2[1] - r1[1] * r2[0]};
    const double c1[3] = {r2[1] * r0[2] - r2[2] * r0[1], r2[2] * r0[0] - r2[0] * r0[2],
                          r2[0] * r0[1] - r2[1] * r0[0]};
    const double c2[3] = {r0[1] * r1[2] - r0[2] * r1[1], r0[2] * r1[0] - r0[0] * r1[2],
                          r0[0] * r1[1] - r0[1] * r1[0]};
    const double det = r0[0] * c0[0] + r0[1] * c0[1] + r0[2] * c0[2];
    const double len = sqrt(r2[0] * r2[0] + r2[1] * r2[1] + r2[2] * r2[2]);
    const double sign = proj[11] < 0.0f ? -1.0 : 1.0;

    if (!(fabs(det) > 1e-12) || !(len > 0.0)) {
        return false;
    }
    for (int i = 0; i < 3; i++) {
        eye[i] = (float)(-(c0[i] * t[0] + c1[i] * t[1] + c2[i] * t[2]) / det);
        dir[i] = (float)(sign * r2[i] / len);
    }
    return true;
}
