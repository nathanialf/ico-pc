/* rd_tex_zoom.c: the view's zoom in the texture level (rd_tex_zoom.h). */
#include "rd_tex_zoom.h"

#include "rd.h"
#include "rd_internal.h"

static struct {
    RdTexZoomFn fn;
    float percent;   /* the zoom the frames' K carries; 0: none told, 100 */
    bool gameScales; /* the disc's own code scales K */
    /* the log: one line a zoom, at its end, the first RD_TEX_ZOOM_LINES */
    float most;
    uint32_t scaled, lines;
    int32_t kFrom, kTo; /* the nearest level's K at the zoom's peak */
} s;

#define RD_TEX_ZOOM_LINES 12u

void rd_set_tex_zoom_fn(RdTexZoomFn fn)
{
    s.fn = fn;
    s.percent = 100.0f;
    s.gameScales = false;
}

float rd__tex_zoom_now(void)
{
    return s.percent > 0.0f ? s.percent : 100.0f;
}

/* one zoom over: what it did */
static void logZoom(void)
{
    if (s.lines < RD_TEX_ZOOM_LINES) {
        s.lines++;
        if (s.gameScales) {
            rd__log("textures: zoomed view over, at most %.0f %%: the disc's own code scales the "
                    "texture level with the zoom",
                    (double)s.most);
        } else {
            rd__log("textures: zoomed view over, at most %.0f %%: the texture level followed the "
                    "zoom for %u texture binds (K %d as %d at the most)",
                    (double)s.most, s.scaled, s.kFrom, s.kTo);
        }
    }
    s.most = 0.0f;
    s.scaled = 0;
    s.kFrom = s.kTo = 0;
}

float rd__tex_zoom_camera(const RdCamera *cam)
{
    if (s.fn && cam) {
        RdTexZoom z = {100.0f, 0};
        s.fn(cam, &z);
        const float p = z.percent > 0.0f && isfinite(z.percent) ? z.percent : 100.0f;
        s.gameScales = z.gameScales != 0;
        /* the levels are drawn as the GS picks them in the Original preset
           alone (rd_replay.c drawGsLevels): the others keep the record's K */
        s.percent = s.gameScales || g_rd.settings.preset == RD_PRESET_ORIGINAL ? p : 100.0f;
        if (s.percent > 100.0f) {
            s.most = s.percent > s.most ? s.percent : s.most;
        } else if (s.most > 0.0f) {
            logZoom();
        }
    }
    return rd__tex_zoom_now();
}

uint32_t rd__tex_zoom_record(uint32_t tex1Lod)
{
    const float percent = rd__tex_zoom_now();
    const int32_t k = RD_TEX1_K(tex1Lod);
    if (s.gameScales || percent == 100.0f || k == 0) {
        return tex1Lod;
    }
    const int32_t z = rd_tex_zoom_k(k, percent);
    if (rd_tex1_mipmapped(tex1Lod)) {
        s.scaled++;
        if (z < s.kTo) {
            s.kFrom = k;
            s.kTo = z;
        }
    }
    return rd_tex1_with_k(tex1Lod, z);
}

uint32_t rd__tex_zoom_between(uint32_t tex1Lod, float from, float to)
{
    if (from == to || !(from > 0.0f) || !(to > 0.0f)) {
        return tex1Lod;
    }
    const float z = (float)RD_TEX1_K(tex1Lod) * (to / from);
    const int32_t k = z <= -2048.0f ? -2048 : z >= 2047.0f ? 2047 : (int32_t)floorf(z + 0.5f);
    return rd_tex1_with_k(tex1Lod, k);
}

float rd__tex_zoom_blend(RdFrame *out, const RdFrame *prev, const RdFrame *cur, float t)
{
    const float a = prev->texZoom > 0.0f ? prev->texZoom : 100.0f;
    const float b = cur->texZoom > 0.0f ? cur->texZoom : 100.0f;
    if (a == b) {
        return b;
    }
    const float z = a + (b - a) * t;
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        RdCmdList *cl = &out->lists[l];
        for (uint32_t i = 0; i < cl->count; i++) {
            RdCmd *c = &cl->cmds[i];
            if (c->type == RDC_FILTER) {
                c->u[0] = rd__tex_zoom_between(c->u[0], b, z);
            }
        }
    }
    out->texZoom = z;
    return z;
}
