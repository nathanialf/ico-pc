/*
 * port/game/tex_zoom.c
 *
 * The game camera's zoom for the renderer's texture level (tex_zoom.h).
 *
 * gsb_SetVSMatrix hands tex_UpdateMipMapLevel the stage's view scale times
 * gsb_SetZoom's zoom times the camera's, and the North American disc's and
 * the August 2001 preview's tex_UpdateMipMapLevel scales every texture's K by
 * it.  For the other discs the renderer scales K by the last two alone.
 * The product is in the projection it makes at that moment
 * (RdCamera.zoom, vsParam[0]) times the camera's distance (gsb_ViewFocus), so
 * it is read back from the two: the game's variables have moved on by the
 * time the camera is recorded (the camera step eases debug_zoom_per after it
 * set the matrices).
 */
#include "main.h"   /* GlobalStageSetting */
#include "GsBase.h" /* gsb_ViewFocus */

#include "../core/region.h"
#include "rd.h"
#include "rd_tex_zoom.h"
#include "tex_zoom.h"

void ico_tex_zoom(const RdCamera *cam, RdTexZoom *out)
{
    float whole, alone;
    /* the full-screen camera's distance; after a reflection's own camera
       (puddle.c, pool.c) vsParam[0] is made at the distance's whole part */
    if (!rd_tex_zoom_percent(cam->zoom, gsb_ViewFocus(), GlobalStageSetting.viewScale, &whole,
                             &alone)) {
        float w2, a2;
        if (rd_tex_zoom_percent(cam->zoom, (float)currentFocusDistance,
                                GlobalStageSetting.viewScale, &w2, &a2)) {
            whole = w2;
            alone = a2;
        }
    }
    /* the June 2001 demo's own gsb_SetVSMatrix never calls
       tex_UpdateMipMapLevel (gsb_SetVSMatrix_jun26) */
    out->gameScales = ICO_NTSCAUG6 ? 1 : 0;
    /* the disc's own code scales by the whole product; the port leaves the
       stage's view scale out, so only a zoomed view changes K (VD-40) */
    out->percent = out->gameScales ? whole : alone;
}

void ico_tex_zoom_start(void)
{
#ifdef ICO_RD /* the headless program has no renderer */
    rd_set_tex_zoom_fn(ico_tex_zoom);
#endif
}
