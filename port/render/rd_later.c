/* rd_later.c: the VU program entries compiled after the start on OpenGL
 * (rd_later.h says which and why). */
#include "rd_later.h"

#include <stdlib.h>
#include <string.h>

void rd__log(const char *fmt, ...); /* rd_internal.h */

static bool s_on;    /* this start makes the later modules with the flag */
static bool s_merge; /* the draw merge asked for (its builds made) */
static bool s_now;   /* the module being made goes after the start */
static uint32_t s_count;

/* the ten mesh and grid program entries and the particles' (rd_internal.h
   RD_VS_VU_PRELIT .. RD_VS_VU_PARTICLE) */
static const char *const kEntries[] = {"vu_prelit_vs",     "vu_lit_vs",     "vu_lit_spec_vs",
                                       "vu_reflect_vs",    "vu_skin_vs",    "vu_skin_spec_vs",
                                       "vu_skin_debug_vs", "vu_grid_vs",    "vu_grid_lit_vs",
                                       "vu_grid_spec_vs",  "vu_particle_vs"};

static bool isEntry(const char *vs)
{
    for (size_t i = 0; vs && i < sizeof(kEntries) / sizeof(kEntries[0]); i++) {
        if (strcmp(vs, kEntries[i]) == 0) {
            return true;
        }
    }
    return false;
}

bool rd__later_rule(const char *vs, bool merge, bool mergeAsked)
{
    if (!isEntry(vs)) {
        return false; /* the sprites', the record's, the pre-pass entries, vu_merge_main_vs */
    }
    const bool selfTest = strcmp(vs, "vu_prelit_vs") == 0 || strcmp(vs, "vu_lit_vs") == 0;
    if (merge) {
        /* the self-test's prelit and lit references draw through these */
        return !selfTest;
    }
    if (strcmp(vs, "vu_skin_vs") == 0 || strcmp(vs, "vu_particle_vs") == 0) {
        return false; /* the self-test's skin and sprites; no merge build */
    }
    return selfTest ? mergeAsked : true;
}

void rd__later_start(const RhiLimits *lim)
{
    s_now = false;
    s_count = 0;
    const char *m = getenv("ICO_RD_VU_MERGE");
    s_merge = !(m && strcmp(m, "0") == 0);
    s_on = rhi_backend_is_gl(rhi_backend()) && rd__vu_prepass_maybe(lim);
    if (rhi_backend_is_gl(rhi_backend())) {
        rd__log("VU shaders on %s: %s", rhi_backend_kind_name(rhi_backend()),
                s_on ? "the program entries the vertex pre-pass draws without (all but the "
                       "start-up self-test's) and their merge builds compiled after the start, "
                       "the first pipeline that needs one waiting for it"
                     : "every program entry in the start-up set (the vertex pre-pass is off "
                       "at this start)");
    }
}

void rd__later_begin(const char *vs, bool merge)
{
    s_now = s_on && rd__later_rule(vs, merge, s_merge);
    s_count += s_now;
}

void rd__later_end(void)
{
    s_now = false;
}

bool rd__later_now(void)
{
    return s_now;
}

uint32_t rd__later_count(void)
{
    return s_count;
}
