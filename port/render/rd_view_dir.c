/* rd_view_dir.c: the last closed frame's camera (rd_view_dir.h). */
#include "rd_view_dir.h"

#include "rd_internal.h"

bool rd_view_dir_last(float eye[3], float dir[3], float *zoom)
{
    const RdFrame *f = rd__last_frame();

    if (f == NULL || !rd_view_dir_of(f->camera.view, f->camera.proj, eye, dir)) {
        return false;
    }
    *zoom = f->camera.zoom;
    return true;
}
