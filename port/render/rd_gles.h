/* rd_gles.h: what the renderer does differently on OpenGL ES, said once at
 * the start (rd_gles.c; docs/port/PIPELINES.md, "OpenGL ES").
 *
 * The OpenGL library's ES profile (port/rhi/gl, RHI_BACKEND_OPENGL_ES) draws
 * the same picture as desktop OpenGL; three of the renderer's choices follow
 * from what the device reports and differ from desktop OpenGL's:
 *   - flat outputs: OpenGL ES takes them from the triangle's last corner
 *     (RhiLimits.provokingLast), so the main VU vertex shader's twins that
 *     compute the planes at every corner are made (rd_vu_flat0.h), and the
 *     plain path puts its planes on the last corner (rd_plain_draw.c);
 *   - the blend: without GL_EXT_blend_func_extended (RhiLimits.
 *     dualSourceBlend false) every draw with a second blend output takes the
 *     two-pass form through the _nodual twins (rd_set_no_dual), as desktop
 *     OpenGL does under ICO_RD_NO_DUAL=1;
 *   - the texture views: without GL_EXT_texture_view / GL_OES_texture_view
 *     (RhiLimits.uintView, stencilView false) the work targets' UINT views
 *     and the stencil read through a view are off (rd_profile.c), their
 *     fallbacks drawn instead. */
#ifndef RD_GLES_H
#define RD_GLES_H

#include <stdbool.h>
#include <stddef.h>

/* The line's text after "rd: " into buf (size bytes; snprintf's count
 * back): everyCorner, the every-corner twins in place (false: a twin could
 * not be made); dual, dual-source blending; uintView, stencilView, the
 * device's views */
int rd_gles_choices_line(char *buf, size_t size, bool everyCorner, bool dual, bool uintView,
                         bool stencilView);

/* At rd_init, on OpenGL ES alone (after rd__vu_flat0_init decided the flat
 * outputs: everyCorner as above): the line, once a start */
void rd__gles_line(bool everyCorner);

#endif
