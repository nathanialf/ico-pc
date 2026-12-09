/* rd_gles.c: the renderer's OpenGL ES choices, said once at the start
 * (rd_gles.h says which and why). */
#include <stdio.h>

#include "rd_gles.h"
#include "rd_internal.h"

int rd_gles_choices_line(char *buf, size_t size, bool everyCorner, bool dual, bool uintView,
                         bool stencilView)
{
    return snprintf(
        buf, size, "OpenGL ES choices: flat outputs %s; blend %s; UINT views %s; stencil read %s",
        everyCorner ? "from every corner (the device takes them from the last corner: "
                      "vu_all_main_vs and vu_merge_all_main_vs)"
                    : "at corner 0 alone (a twin could not be made: the line above names it)",
        dual ? "one pass (GL_EXT_blend_func_extended)"
             : "in two passes (no GL_EXT_blend_func_extended: the _nodual twins)",
        uintView ? "on" : "off (no texture view extension: the profile's UINT views off)",
        stencilView ? "on (a view, or the texture's own stencil mode: the backend's stencil view "
                      "line says which)"
                    : "off (no view and no stencil mode: the profile's shadowOne off)");
}

void rd__gles_line(bool everyCorner)
{
    const RhiLimits *l = rhi_limits(); /* inside rd__gpu_init: the device is up */
    if (l == NULL || rhi_backend() != RHI_BACKEND_OPENGL_ES) {
        return;
    }
    char line[512];
    (void)rd_gles_choices_line(line, sizeof(line), everyCorner, l->dualSourceBlend, l->uintView,
                               l->stencilView);
    rd__log("%s", line);
}
