/* rd_shader_plan.c: the size of rd__gpu_init's shader set, counted before
 * it is made (rd_internal.h rd__shader_plan).
 *
 * The device's start makes its shaders one after the other (rd_replay.c
 * rd__gpu_init: the vertex entries, the VU policy's plain modules, the
 * fragment entries with their _nodual and destination-read twins).  On
 * OpenGL that is where the time goes on a cold start (NVIDIA's GLSL
 * compiler: a long while for the set on an RTX 3090, the rc3 report),
 * and nothing of the renderer can draw yet, so the backend draws its own
 * progress screen from the count (rhi.h rhi_plan_shaders, port/rhi/gl/
 * gl_start_screen.c).  The count walks the same tests rd__gpu_init's loops
 * make, in the same order, and counts each name rd__make_shader would hand
 * to rhi_create_shader (in the table, with this backend's form: OpenGL's
 * GLSL, OpenGL ES's ESSL: rd__shader_in_column); the VU policy's plain
 * modules are added by rd__vu_policy_init when it takes them
 * (rd_pipeline.c), since only it decides.  Should the count and the loops
 * drift apart, the dispatcher's line at the first frame says by how much
 * (rhi_backend.c), and the screens only count wrong.
 *
 * rd__shader_plan_walk is the same walk for any backend kind, each name it
 * asks for handed to a visitor with whether it is made: the test
 * rd_gles_plan holds OpenGL ES's start set to the modules that have ES
 * text (docs/port/PIPELINES.md, "OpenGL ES"). */
#include <stdio.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_native.h"
#include "rd_plain_draw.h"
#include "rd_shader_plan.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static bool esLocalRead(int set);

uint32_t rd__shader_plan(const RhiLimits *lim, bool dstStorage, bool dstAttach)
{
    return rd__shader_plan_walk(rhi_backend(), lim, dstStorage, dstAttach, NULL, NULL);
}

/* ------------------------------------------------- the walk, any kind */

/* name asked for: visited (optional: its absence leaves a feature out, not
 * the start), counted where kind's column has it */
static uint32_t planAsk(const RdPlanWalk *w, const char *name, bool optional)
{
    const bool made = rd__shader_in_column(ico_find_shader(name), w->kind);
    if (w->visit) {
        w->visit(w->ctx, name, optional, made);
    }
    return made ? 1u : 0u;
}

uint32_t rd__shader_plan_walk(RhiBackendKind kind, const RhiLimits *lim, bool dstStorage,
                              bool dstAttach, RdPlanVisit visit, void *ctx)
{
    const RdPlanWalk w = {kind, visit, ctx};
    uint32_t n = 0;
    (void)esLocalRead(lim && lim->localRead ? 1 : 0);
    char twin[64];

    /* the optional entries where built (rd__gpu_init's optionalBuilt is the
     * column's test), the rest asked for and made where the column has them */
    for (int i = 0; i < RD_VS_COUNT; i++) {
        /* the zero-area cull's rule stage: not made at the start; the plain
           draw's vertex shader only under the tests' ICO_RD_PLAIN_DRAW=1,
           the native draw's under ICO_RD_NATIVE_DRAW=1, the snapshot path's
           tile quads by their self-test */
        if (!rd__vs_is_vu_zero((uint8_t)i) && (i != RD_VS_VU_PLAIN || rd_plain_draw_on()) &&
            (!rd__vs_is_native((uint8_t)i) || rd_native_draw_on()) &&
            i != RD_VS_SNAP_TILE_QUAD /* rd_snap_tile.c: its self-test's */) {
            n += planAsk(&w, rd__vs_name((uint8_t)i), i >= RD_VS_OPTIONAL_FIRST);
        }
    }
    for (int i = 0; i < RD_FS_COUNT; i++) {
        const char *name = rd__fs_name((uint8_t)i);
        if (i == RD_FS_FOG_MS && !lim->sampleRateShading) {
            continue;
        }
        /* Vulkan's alone (rd__gpu_init): the shadow tiles, two blur pairs a pass */
        if ((i == RD_FS_SHADOW_TILE_MASK || i == RD_FS_SHADOW_TILE_MARK || i == RD_FS_FX_BLUR4) &&
            kind != RHI_BACKEND_VULKAN) {
            continue;
        }
        if (i >= RD_FS_OPTIONAL_FIRST && !rd__shader_in_column(ico_find_shader(name), w.kind)) {
            (void)planAsk(&w, name, true); /* left out: its feature with it */
            continue;
        }
#if !(defined(ICO_RC_TOOLS) && ICO_RC_TOOLS && defined(__ANDROID__))
        if (i == RD_FS_FLICK_TILES) {
            continue; /* made at the start by the rc program alone (rd__gpu_init) */
        }
#endif
        /* rd__make_dst_twins (rd_uber.c) */
        if (rd__fs_has_dst((uint8_t)i)) {
            if (dstStorage) {
                snprintf(twin, sizeof(twin), "%s_dstrov", name);
                n += planAsk(&w, twin, true);
            }
            if (dstAttach) {
                snprintf(twin, sizeof(twin), "%s_dstatt", name);
                n += planAsk(&w, twin, true);
            }
        } else if (dstAttach && (i == RD_FS_VU_NP || i == RD_FS_VU_TEXA_NP) &&
                   rd__uber_wanted(NULL)) {
            snprintf(twin, sizeof(twin), "%s_dstatt", name);
            n += planAsk(&w, twin, true);
        }
        if (rd__fs_has_no_dual((uint8_t)i)) {
            snprintf(twin, sizeof(twin), "%s_nodual", name);
            n += planAsk(&w, twin, false);
            if (!lim->dualSourceBlend) {
                continue;
            }
        }
        n += planAsk(&w, name, i >= RD_FS_OPTIONAL_FIRST);
    }
    return n;
}

bool rd__shader_in_column(const IcoShaderBlob *b, RhiBackendKind kind)
{
    if (!b) {
        return false;
    }
    switch (kind) {
    case RHI_BACKEND_OPENGL:
        return b->glsl != NULL; /* the desktop GLSL */
    case RHI_BACKEND_OPENGL_ES:
        /* the ESSL column (none: tools/spirv_to_glsl.py --es); a text that
           reads the pass's attachments only where the device has the
           local read (the last walk's limits) */
        return b->glsl_es != NULL && (!b->glsl_es_local_read || esLocalRead(-1));
    default:
        return true; /* SPIR-V, DXIL, the HLSL: every entry */
    }
}

/* the last walk's RhiLimits.localRead (set 0 or 1; -1 reads it): OpenGL
 * ES's local-read texts need the driver's framebuffer fetch, so before a
 * walk (no limits seen) they are not in the column */
static bool esLocalRead(int set)
{
    static bool s_on;
    if (set >= 0) {
        s_on = set == 1;
    }
    return s_on;
}
