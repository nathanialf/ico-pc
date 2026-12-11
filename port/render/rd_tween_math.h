/* rd_tween_math.h: the stub's re-projection matrix (rd_tween_math.c),
 * pure; rd_tween.h's stub (rd_tween_warp.c) draws with it. */
#ifndef PORT_RENDER_RD_TWEEN_MATH_H
#define PORT_RENDER_RD_TWEEN_MATH_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the copy's camera to this picture's, as the shader takes it: rows 0, 1
 * and 3 of M = Tout Ssrc Sdst^-1 Tin over (u, v, depth, 1), u and v SCENE's
 * 0..1 and depth its stored value (GS Z times zScale), the GS frame gsW x
 * gsH about (2048, 2048); the two matrices the same bits: the identity's
 * rows exactly; false when a matrix cannot be inverted or a row is not
 * finite */
bool rd_tween_warp_matrix(const float srcSv[16], const float dstSv[16], uint32_t gsW, uint32_t gsH,
                          float zScale, float rows[12]);

#ifdef __cplusplus
}
#endif

#endif
