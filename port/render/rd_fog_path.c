/* rd_fog_path.c: how the depth fog (rd_replay.c doFog) reads the scene
 * depth, and the two checks that say what that read gives on the device.
 *
 * The paths (RdFogPath):
 *   local    the depth read inside the scene pass, the pass's own depth
 *            attachment as an input attachment (Vulkan local read,
 *            RhiLimits.localRead; fog_lut_local_ps, rd_replay.c doFog):
 *            no pass ends and nothing is copied.  Offered where the
 *            device profile has it (RdProfile.fogLocal: a device with
 *            local read, a tile-based GPU or the desktop class where its
 *            probe kept it), tried first there; a fog whose depth is not
 *            its colour target's own at that size takes the copy;
 *   inplace  the depth target sampled where it is (RHI_STATE_DEPTH_READ);
 *   copy     a whole copy of it (vkCmdCopyImage into a second depth-stencil
 *            texture) sampled instead (rd_core.c rd__sampled_depth);
 *   buffer   its depth aspect copied into a device buffer and from there
 *            into an R32_UINT colour texture of the same size, read as words
 *            by fog_lut_buffer_ps (a float's bits on D32S8; on D24S8 the
 *            24-bit step in the low bits, the top byte undefined and masked
 *            off).  Two whole-picture transfers a fogged frame: a fallback
 *            only.  Vulkan and OpenGL (glReadPixels of the depth into a
 *            pixel-pack buffer, gl_cmd.c) only: D3D12 copies a depth only
 *            as a whole subresource into a placed footprint (not done
 *            there); D3D11 copies a texture only into a readback buffer and
 *            into a texture only from an upload buffer (d3d11_cmd.c).
 * Every target depth is made with every use the device allows (sampled
 * and copy source), so the path can change between two replays.
 *
 * The probe: on the first fogged replay after start and after SCENE is made
 * at a new size, five texels (centre, the corners 8 pixels in) of the depth
 * the fog read and of the colour it drew are copied out after the fog's
 * draw and logged at the next rd_begin_frame as GS Z, fog index and RGBA:
 *   fog: probe <path> z=<5 x GS Z> idx=<5 x index> out=<5 x RGBA>
 * then the table's entry 0, the colour the fog gives Z 0, which a pixel no
 * draw covered keeps from the clear (fog_lut.hlsl: the index is Z bits
 * 16..23), so a line or speck of that colour in a report's picture is a
 * gap in the geometry, not a texture:
 *   ...; pixels nothing drew take the fog's colour at Z 0, table entry 0 = <RGBA>
 * so a report's log says what the device returned.
 *
 * The self-test (rd_fog_selftest): a frame built here, never recorded (no
 * frame number, no LUT of the game's, no held targets touched), is replayed
 * on SCENE at its real size and scale: a 16 x 16 grid of cells at GS Z
 * (index << 16) | 0x8000, index 0..255 one per cell, then RD_POST_FOG with
 * a LUT whose every entry differs, as ZFog.c fogHostDraw records it.  The
 * cell centres and the probe's five points are read back and compared with
 * the GS arithmetic (index = Z >> 16, LUT, MODULATE by 0x80, the LERP with
 * As, alpha As; rd_fog_test's model) for each path in the platform's order
 * (desktop: inplace, copy, buffer; tile-based without the local read:
 * inplace, copy, buffer (rd_fog_one.h: the copy first, as before, under
 * ICO_RD_FOG_TILER=0 and after a lost start); D24S8 on a desktop GPU: copy,
 * inplace, buffer; local first wherever the profile offers it, so the
 * desktop's is local, inplace, copy, buffer).  The first that passes is the path from
 * then on; none passing, buffer is kept (if the device has it) and the log
 * says so loudly:
 *   fog: depth path <name> (self-test: inplace ok 0, copy ok 0, buffer ok 0)
 * A path the profile does not offer (local without local read) is left out of
 * the line.  The local path failing turns the profile's fogLocal off
 * ("(self-test)", rd__profile_self_test_off); the order is then the
 * local one without it (copy, inplace, buffer), so a later run picks what
 * this one did; on the desktop class it is the desktop order (inplace,
 * copy, buffer), as after the probe's "off".  The local trial counts only
 * where the fog drew through the local read (g_rdPerf.fogLocalDraws):
 * under MSAA it never does
 * (rd_replay.c fogLocalFor: the epoch), and the path then draws its MSAA
 * fallback (the per-sample fog or the copy), which is what the trial
 * measured; the line says so,
 *   fog: depth path local (self-test: local not measured (MSAA: its
 *        fallback ok 0), copy not tried, ...)
 * no failure there turns fogLocal off, and when the samples drop to 1
 * the self-test runs again (rd__scene_aa_note) and measures the local
 * read itself.  Without MSAA a local trial that drew no local fog is
 * "local not run", a failure.  The first run runs DATE's self-test
 * (rd_date_selftest.c) before its own, and the desktop's local-read cost
 * probe after it (rd_local_probe.c); when the probe turns the local reads
 * off, the self-test runs again without the local path (the desktop
 * order), so the path in force is one that passed.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_check_kept.h"
#include "rd_check_state.h"
#include "rd_internal.h"
#include "rd_start_checks.h" /* the start-up checks' order (its table runs them) */
#include "rd_device_rows.h"  /* rd__device_value */
#include "rd_turn_fold.h"
#include "rd_fog_early.h"  /* the fog inside SCENE's pass: its self-test */
#include "rd_turn_all.h"   /* the present turned whole: its self-test */
#include "rd_mblur_pass.h" /* the motion blur in SCENE's pass: its self-test */
#include "rd_aura_move.h"  /* the aura at the shadow break: its self-test */
#include "rd_aa0_pairs.h"  /* the softening's AA0 by bilinear pairs: its self-test */
#include "rd_aa0_quads.h"  /* and by bilinear quads: its self-test */
#include "rd_replay.h"     /* rd__msaa_shadow_selftest */
#include "rd_mblur_local.h"
#include "rd_stencil_selftest.h"
#include "rd_shadow_tile.h"
#include "rd_volume_fs.h" /* the volumes' stencil-only entry's self-test */
#include "rd_comp_spec.h" /* the shadow composites' own entry's self-test */
#include "rd_fog_one.h"   /* the tile-based order in place first, the fog fill's self-test */

static const char *const s_pathNames[RD_FOG_PATH_COUNT] = {"inplace", "copy", "buffer", "local"};

/* the order the self-test tries the paths in (local last where the profile
 * does not offer it: never tried, left out of the line) */
static const uint8_t kOrderDesktop[RD_FOG_PATH_COUNT] = {RD_FOG_INPLACE, RD_FOG_COPY, RD_FOG_BUFFER,
                                                         RD_FOG_LOCAL};
static const uint8_t kOrderTiler[RD_FOG_PATH_COUNT] = {RD_FOG_COPY, RD_FOG_INPLACE, RD_FOG_BUFFER,
                                                       RD_FOG_LOCAL};
/* the tile-based order without the local read, the depth read in place
 * first (rd__fog_tiler_inplace): no copy of the depth and no pass of its
 * own before the fog's; the stencil kept with the depth there
 * (rd_stencil_selftest.c decide) */
static const uint8_t kOrderTilerInplace[RD_FOG_PATH_COUNT] = {RD_FOG_INPLACE, RD_FOG_COPY,
                                                              RD_FOG_BUFFER, RD_FOG_LOCAL};
static const uint8_t kOrderLocal[RD_FOG_PATH_COUNT] = {RD_FOG_LOCAL, RD_FOG_COPY, RD_FOG_INPLACE,
                                                       RD_FOG_BUFFER};
/* the desktop class with its local read: local, then the desktop order */
static const uint8_t kOrderDesktopLocal[RD_FOG_PATH_COUNT] = {RD_FOG_LOCAL, RD_FOG_INPLACE,
                                                              RD_FOG_COPY, RD_FOG_BUFFER};

/* the environment, read at rd__fog_path_init */
static int s_override = -1; /* the path ICO_RD_FOG_PATH or ICO_RD_DEPTH_COPY names */
static const char *s_overrideWhy;
static bool s_testAll;     /* ICO_RD_FOG_PATH=test: the self-test tries every path */
static uint8_t s_sabotage; /* ICO_RD_FOG_SABOTAGE: a bit per path */

/* the buffer path's objects, at the size of the depth last read */
static struct {
    RhiBuffer buf;
    RhiTexture tex;
    RhiState state;
    uint32_t w, h;
} s_buf;

#define PROBE_POINTS 5

static struct {
    bool armed;   /* the next fogged replay records */
    bool pending; /* recorded, read back at the next rd_begin_frame */
    bool haveZ;   /* the depth texels were copied (not on D3D12's or D3D11's depth) */
    bool haveLut; /* lut0 holds the table's entry 0 */
    uint8_t lut0[4];
    bool d24;
    uint8_t path;
    float zScale;
    RhiBuffer buf; /* the depth texels, one per copyOffsetAlign */
    RhiTexture zTex, cTex;
    RhiState zState, cState;
    RhiFormat cFmt;
} s_probe;

static struct {
    bool armed;       /* rd_fog_selftest ran: a new SCENE size runs it again */
    bool running;     /* its replays: no probe */
    bool timing;      /* the local-read probe's replays: no probe, the fog as in a game frame */
    uint32_t samples; /* the MSAA sample count it last ran under (1: none) */
    bool localMsaa;   /* its local trial measured the MSAA fallback, not the local read */
    uint32_t w, h, tw, th;
} s_st;

/* ------------------------------------------------------------ the paths */

/* the backend copies a region of a depth aspect into a device buffer
 * (rhi_cmd_copy_texture_to_buffer) and the buffer on into a texture: the
 * buffer path, and the probes' depth texels */
static bool depthRegionCopies(void)
{
    const RhiBackendKind k = rhi_backend();
    return k == RHI_BACKEND_VULKAN || rhi_backend_is_gl(k);
}

const char *rd__fog_path_name(int path)
{
    return path >= 0 && path < RD_FOG_PATH_COUNT ? s_pathNames[path] : "?";
}

bool rd__fog_path_supported(int path)
{
    if (!g_rd.hasDevice) {
        return path == RD_FOG_INPLACE || path == RD_FOG_COPY;
    }
    switch (path) {
    case RD_FOG_INPLACE:
    case RD_FOG_COPY: /* the copy is the same format, sampled */
        return rhi_limits()->depthSampled;
    case RD_FOG_BUFFER:
        return depthRegionCopies();
    case RD_FOG_LOCAL:
        return rd__fog_local_offered();
    default:
        return false;
    }
}

/* the local read where the profile has it, with the pieces it needs (the
 * device's local read, the shader in either build, rd_replay.c's layout).
 * A device without dual-source blending makes fog_lut_local_ps's _nodual
 * build alone (rd_gpu_init.c rd__gpu_init), the one its fog draws through:
 * reading g_rd.fs alone left every such device on the in-place path where
 * a device with the feature, and the rc bench's rows without it, take the
 * local read (rd_nodual_bench_ab_local: 1 or 2 passes more).  OpenGL ES's
 * local read is the framebuffer fetch (port/rhi/gl/gl_es_local.c: the depth
 * by gl_LastFragDepthARM) */
bool rd__fog_local_offered(void)
{
    return g_rd.hasDevice && g_rd.profile.fogLocal && rhi_limits()->localRead &&
           (rhi_backend() == RHI_BACKEND_VULKAN || rhi_backend() == RHI_BACKEND_OPENGL_ES) &&
           (g_rd.fs[RD_FS_FOG_LOCAL].id || g_rd.fsNoDual[RD_FS_FOG_LOCAL].id) &&
           g_rd.layoutLocal.id;
}

void rd__set_fog_path(int path)
{
    if (path < 0 || path >= RD_FOG_PATH_COUNT) {
        return;
    }
    g_rd.fogPath = (uint8_t)path;
    g_rd.depthCopy = path != RD_FOG_INPLACE;
    rd__stencil_cut_path(path); /* the stencil with the depth or not (rd_stencil_selftest.c) */
}

static bool depthIs24(void)
{
    const char *ds = g_rd.hasDevice ? rhi_limits()->depthStencilFormatName : NULL;
    return ds && strcmp(ds, "D24S8") == 0;
}

static const uint8_t *platformOrder(void)
{
    if (rd__fog_local_offered()) {
        const bool desk =
            g_rd.profile.desktopLocal && !rd__device_value(RHI_DC_FOG_ORDER_TILER) && !depthIs24();
        return desk ? kOrderDesktopLocal : kOrderLocal;
    }
    /* the local order without local, once its self-test turned it off;
     * not on the desktop class, whose order without local is its own (in
     * place first), as after the probe's "off" */
    const bool localOff =
        (g_rd.profile.selfTestOff & RD_PROFILE_FOG_LOCAL) != 0 && !g_rd.profile.desktopLocal;
    /* the device table's FOG_ORDER_TILER (the row tiler) */
    const bool tiler = g_rd.hasDevice && rd__device_value(RHI_DC_FOG_ORDER_TILER) != 0;
    if ((localOff || tiler) && rd__fog_tiler_inplace()) {
        return kOrderTilerInplace;
    }
    /* ICO_RD_FOG_TILER=0 (the tests' A/B): the tile-based order with the
     * copy first on any device, so a device the table gives no tile row
     * (lavapipe under the phone fakes: RhiLimits.tiler is set only by the
     * device table's rows, and no fake sets it) can run the order the
     * phone ran before */
    const bool copyFirst = rd__fog_tiler_env(NULL) == 0;
    return localOff || tiler || copyFirst || depthIs24() ? kOrderTiler : kOrderDesktop;
}

/* ICO_RD_FOG_TILER (the tests' A/B only, docs/port/TESTING.md; no config
 * key): 0 the tile-based order with the copy first, as before, on any
 * device without the local read (platformOrder); unset or 1 the depth read
 * in place first.  A start after a lost one (the loss
 * ladder, ICO_LOSS_ROW) keeps the copy first.  Read once a run. */
static int s_tilerInplace = -1;
static long s_tilerLost;

int rd__fog_tiler_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_FOG_TILER");
    if (!e || !e[0]) {
        return -1;
    }
    return e[0] == '0' ? 0 : 1;
}

bool rd__fog_tiler_inplace(void)
{
    if (s_tilerInplace < 0) {
        const int env = rd__fog_tiler_env(NULL);
        const char *row = getenv("ICO_LOSS_ROW");
        s_tilerLost = row != NULL ? strtol(row, NULL, 10) : 0;
        s_tilerLost = s_tilerLost > 0 ? s_tilerLost : 0;
        s_tilerInplace = env != 0 && s_tilerLost == 0;
    }
    return s_tilerInplace == 1;
}

const char *rd__fog_tiler_words(void)
{
    if (rd__fog_tiler_inplace()) {
        return "the depth read in place first, the copy after it (no copy of the depth, no pass "
               "of its own; the stencil kept with the depth)";
    }
    return s_tilerLost > 0 ? "the copy first: the loss ladder (a start after a lost one; nothing "
                             "written to the settings)"
                           : "the copy first (ICO_RD_FOG_TILER=0)";
}

void rd__fog_tiler_reset(void)
{
    s_tilerInplace = -1;
}

static int pathOf(const char *s, size_t n)
{
    for (int p = 0; p < RD_FOG_PATH_COUNT; p++) {
        if (strlen(s_pathNames[p]) == n && strncmp(s, s_pathNames[p], n) == 0) {
            return p;
        }
    }
    return -1;
}

void rd__fog_path_init(void)
{
    s_override = -1;
    s_overrideWhy = NULL;
    s_testAll = false;
    s_sabotage = 0;
    const char *fp = getenv("ICO_RD_FOG_PATH");
    const char *dc = getenv("ICO_RD_DEPTH_COPY");
    const char *sb = getenv("ICO_RD_FOG_SABOTAGE");
    if (fp && strcmp(fp, "test") == 0) {
        s_testAll = true;
        rd__log("fog: ICO_RD_FOG_PATH=test: the self-test tries every path");
    } else if (fp && fp[0]) {
        s_override = pathOf(fp, strlen(fp));
        if (s_override < 0) {
            rd__log("fog: ICO_RD_FOG_PATH=%s is not local, inplace, copy, buffer or test: ignored",
                    fp);
        } else {
            s_overrideWhy = "ICO_RD_FOG_PATH";
        }
    }
    if (s_override < 0 && dc && dc[0]) {
        s_override = dc[0] != '0' ? RD_FOG_COPY : RD_FOG_INPLACE;
        s_overrideWhy = "ICO_RD_DEPTH_COPY";
    }
    while (sb && *sb) {
        const char *e = strchr(sb, ',');
        const size_t n = e ? (size_t)(e - sb) : strlen(sb);
        const int p = pathOf(sb, n);
        if (p >= 0) {
            s_sabotage |= (uint8_t)(1u << p);
        }
        sb = e ? e + 1 : NULL;
    }
    const uint8_t *order = platformOrder();
    int path = s_override >= 0 ? s_override : order[0];
    const char *why = s_override >= 0                         ? s_overrideWhy
                      : rd__fog_local_offered()               ? "the profile's local read"
                      : g_rd.hasDevice && rhi_limits()->tiler ? "tile-based GPU"
                      : rd__fog_tiler_env(NULL) == 0          ? "ICO_RD_FOG_TILER=0"
                      : depthIs24()                           ? "D24S8"
                                                              : "desktop GPU";
    if (!rd__fog_path_supported(path)) {
        const int want = path;
        for (int i = 0; i < RD_FOG_PATH_COUNT; i++) {
            if (rd__fog_path_supported(order[i])) {
                path = order[i];
                break;
            }
        }
        rd__log("fog: the %s path is not available on this device: %s", rd__fog_path_name(want),
                rd__fog_path_name(path));
    }
    rd__set_fog_path(path);
    rd__log("fog: depth path %s at start (%s)", rd__fog_path_name(path), why);
    if (g_rd.hasDevice && (rhi_limits()->tiler || rd__fog_tiler_env(NULL) == 0) &&
        !rd__fog_local_offered()) {
        /* the tile-based order without the local read (platformOrder) */
        rd__log("fog: the tile-based order without the local read: %s", rd__fog_tiler_words());
    }
    if (s_sabotage) {
        rd__log("fog: ICO_RD_FOG_SABOTAGE: the depth reads of%s%s%s%s give 0",
                (s_sabotage & 1) ? " inplace" : "", (s_sabotage & 2) ? " copy" : "",
                (s_sabotage & 4) ? " buffer" : "", (s_sabotage & 8) ? " local" : "");
    }
    memset(&s_st, 0, sizeof(s_st));
    s_probe.armed = true;
    __atomic_store_n(&s_probe.pending, false, __ATOMIC_RELAXED);
}

/* ----------------------------------------------------- the depth source */

void rd__fog_buffer_free(void)
{
    if (s_buf.buf.id) {
        rhi_destroy_buffer(s_buf.buf);
    }
    if (s_buf.tex.id) {
        rhi_destroy_texture(s_buf.tex);
    }
    memset(&s_buf, 0, sizeof(s_buf));
}

void rd__fog_source_local(RdTargetRec *t, RdFogSource *out)
{
    memset(out, 0, sizeof(*out));
    out->sabotaged = (uint8_t)((s_sabotage >> RD_FOG_LOCAL) & 1u);
    out->tex = t->depth;
    out->state = &t->depthState;
    out->aspect = RHI_ASPECT_DEPTH;
}

/* the row pitch of w words, as the backend's buffer copies want it */
static uint32_t wordPitch(uint32_t w)
{
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    return (w * 4u + a - 1u) / a * a;
}

bool rd__fog_source(RhiCommandList cl, RdTargetRec *t, RdDepthCopy *copy, RdFogSource *out)
{
    memset(out, 0, sizeof(*out));
    out->sabotaged = (uint8_t)((s_sabotage >> g_rd.fogPath) & 1u);
    if (g_rd.fogPath != RD_FOG_BUFFER) {
        const RhiTexture z = rd__sampled_depth(cl, t, copy, "rd fog depth");
        if (!z.id) {
            return false;
        }
        out->tex = z;
        out->state = z.id == t->depth.id ? &t->depthState : &copy->state;
        out->aspect = RHI_ASPECT_DEPTH;
        return true;
    }
    const uint32_t w = t->tw, h = t->th, pitch = wordPitch(t->tw);
    if (!s_buf.tex.id || s_buf.w != w || s_buf.h != h) {
        rd__fog_buffer_free();
        /* device-local: the copies stay on the GPU */
        s_buf.buf = rhi_create_buffer(&(RhiBufferDesc){(uint64_t)pitch * h,
                                                       RHI_BUF_COPY_SRC | RHI_BUF_COPY_DST,
                                                       RHI_MEM_DEVICE, "rd fog depth words"});
        s_buf.tex = rhi_create_texture(&(RhiTextureDesc){
            w, h, 1, RHI_FMT_R32_UINT, RHI_TEX_SAMPLED | RHI_TEX_COPY_DST | RHI_TEX_COPY_SRC,
            "rd fog depth words", 0});
        s_buf.state = RHI_STATE_UNDEFINED;
        s_buf.w = w;
        s_buf.h = h;
        if (!s_buf.buf.id || !s_buf.tex.id) {
            rd__fog_buffer_free();
            rd__note_scene_pressure();
            return false;
        }
    }
    const RhiRect all = {0, 0, w, h};
    rd__transition(cl, t->depth, &t->depthState, RHI_STATE_COPY_SRC);
    rhi_cmd_copy_texture_to_buffer(cl, t->depth, RHI_ASPECT_DEPTH, all, s_buf.buf, 0, pitch);
    rd__transition(cl, s_buf.tex, &s_buf.state, RHI_STATE_COPY_DST);
    rhi_cmd_copy_buffer_to_texture(cl, s_buf.buf, 0, pitch, s_buf.tex, 0, all);
    rd__transition(cl, s_buf.tex, &s_buf.state, RHI_STATE_SHADER_READ);
    out->tex = s_buf.tex;
    out->state = &s_buf.state;
    out->aspect = RHI_ASPECT_COLOR;
    out->buffer = 1;
    return true;
}

/* ------------------------------------------------------------ the probe */

/* centre, then the corners 8 pixels in (top left, top right, bottom left,
 * bottom right) of a w x h texture */
static void probePoints(uint32_t w, uint32_t h, uint32_t xs[PROBE_POINTS],
                        uint32_t ys[PROBE_POINTS])
{
    const uint32_t x0 = w > 16 ? 8 : 0, x1 = w > 16 ? w - 9 : (w ? w - 1 : 0);
    const uint32_t y0 = h > 16 ? 8 : 0, y1 = h > 16 ? h - 9 : (h ? h - 1 : 0);
    /* an odd count: the middle texel's centre is exactly the middle of the
       picture, a cell edge of the self-test's grid (texel 967 of 1935),
       where a multisampled pixel resolves to a mix of two cells; one
       texel on is clear of it */
    const uint32_t px[PROBE_POINTS] = {w / 2 + ((w & 1u) && w > 2 ? 1u : 0u), x0, x1, x0, x1};
    const uint32_t py[PROBE_POINTS] = {h / 2 + ((h & 1u) && h > 2 ? 1u : 0u), y0, y0, y1, y1};
    memcpy(xs, px, sizeof(px));
    memcpy(ys, py, sizeof(py));
}

/* The GS Z a depth word stands for, as fog_lut.hlsl fog_gs_z computes it */
static uint32_t gsZOf(uint32_t word, bool d24, float scale)
{
    float d;
    if (d24) {
        d = (float)(word & 0xFFFFFFu) / 16777215.0f;
    } else {
        memcpy(&d, &word, sizeof(d));
    }
    if (!(d == d)) {
        d = 0.0f; /* NaN: what the device returned is no depth */
    }
    if (scale < 1.5e-10f && d >= 1.0f - 1.0f / 256.0f) {
        const float s = (d - (1.0f - 1.0f / 256.0f)) * 16777216.0f;
        return 0xFFFF0000u + (s > 65535.0f ? 65535u : (uint32_t)s);
    }
    float zf = scale > 0.0f ? d / scale : 0.0f;
    zf = zf < 0.0f ? 0.0f : (zf > 4294967040.0f ? 4294967040.0f : zf);
    return (uint32_t)zf;
}

/* SCENE's sizes the probe read at, this renderer's; past the list's end the
 * oldest goes, and that size is read once more */
#define PROBED_MAX 32

static struct {
    uint32_t size[PROBED_MAX][4]; /* the GS size and the texels */
    uint32_t n;
} s_probed;

static bool probedAt(uint32_t w, uint32_t h, uint32_t tw, uint32_t th)
{
    const uint32_t at[4] = {w, h, tw, th};
    const uint32_t n = s_probed.n < PROBED_MAX ? s_probed.n : PROBED_MAX;
    for (uint32_t i = 0; i < n; i++) {
        if (memcmp(s_probed.size[i], at, sizeof at) == 0) {
            return true;
        }
    }
    return false;
}

bool rd__fog_probe_wanted(void)
{
    return g_rd.hasDevice && s_probe.armed && !s_probe.pending && !s_st.running && !s_st.timing;
}

void rd__fog_timing(bool on)
{
    s_st.timing = on;
}

bool rd__fog_exact(void)
{
    return s_st.running || rd__fog_probe_wanted();
}

bool rd__fog_probe_pending(void)
{
    return __atomic_load_n(&s_probe.pending, __ATOMIC_RELAXED); /* the game thread asks */
}

static void probeFree(void)
{
    if (s_probe.buf.id) {
        rhi_destroy_buffer(s_probe.buf);
    }
    if (s_probe.zTex.id) {
        rhi_destroy_texture(s_probe.zTex);
    }
    if (s_probe.cTex.id) {
        rhi_destroy_texture(s_probe.cTex);
    }
    s_probe.buf = (RhiBuffer){0};
    s_probe.zTex = s_probe.cTex = (RhiTexture){0};
}

static uint32_t probeStride(void)
{
    const uint32_t a = rhi_limits()->copyOffsetAlign;
    return a > 4 ? a : 4;
}

void rd__fog_probe_record(RhiCommandList cl, const RdTargetRec *tz, uint32_t zid,
                          const RdFogSource *src, RdTargetRec *tc, const uint8_t *lut)
{
    s_probe.armed = false; /* one try for each arming */
    s_probe.haveLut = lut != NULL;
    if (lut) {
        memcpy(s_probe.lut0, lut, sizeof(s_probe.lut0));
    }
    if (s_probe.cTex.id && s_probe.cFmt != tc->format) {
        rhi_destroy_texture(s_probe.cTex);
        s_probe.cTex = (RhiTexture){0};
    }
    const uint32_t stride = probeStride(), pitch = wordPitch(1);
    if (!s_probe.buf.id) {
        s_probe.buf = rhi_create_buffer(&(RhiBufferDesc){(uint64_t)stride * PROBE_POINTS,
                                                         RHI_BUF_COPY_SRC | RHI_BUF_COPY_DST,
                                                         RHI_MEM_DEVICE, "rd fog probe"});
    }
    if (!s_probe.zTex.id) {
        s_probe.zTex = rhi_create_texture(&(RhiTextureDesc){PROBE_POINTS, 1, 1, RHI_FMT_R32_UINT,
                                                            RHI_TEX_COPY_DST | RHI_TEX_COPY_SRC,
                                                            "rd fog probe depth", 0});
        s_probe.zState = RHI_STATE_UNDEFINED;
    }
    if (!s_probe.cTex.id) {
        s_probe.cTex = rhi_create_texture(&(RhiTextureDesc){PROBE_POINTS, 1, 1, tc->format,
                                                            RHI_TEX_COPY_DST | RHI_TEX_COPY_SRC,
                                                            "rd fog probe", 0});
        s_probe.cState = RHI_STATE_UNDEFINED;
        s_probe.cFmt = tc->format;
    }
    if (!s_probe.buf.id || !s_probe.zTex.id || !s_probe.cTex.id) {
        rd__log("fog: probe: no texture or buffer for it");
        return;
    }
    uint32_t xs[PROBE_POINTS], ys[PROBE_POINTS];
    /* the depth: D3D12 copies a depth texture to a buffer only whole, D3D11
     * only into a readback buffer (the buffer path's words are a colour
     * texture: any backend that has the path) */
    s_probe.haveZ = depthRegionCopies() || src->aspect == RHI_ASPECT_COLOR;
    if (s_probe.haveZ) {
        probePoints(tz->tw, tz->th, xs, ys);
        rd__transition(cl, src->tex, src->state, RHI_STATE_COPY_SRC);
        for (uint32_t k = 0; k < PROBE_POINTS; k++) {
            rhi_cmd_copy_texture_to_buffer(cl, src->tex, src->aspect,
                                           (RhiRect){(int32_t)xs[k], (int32_t)ys[k], 1, 1},
                                           s_probe.buf, (uint64_t)k * stride, pitch);
        }
        rd__transition(cl, s_probe.zTex, &s_probe.zState, RHI_STATE_COPY_DST);
        for (uint32_t k = 0; k < PROBE_POINTS; k++) {
            rhi_cmd_copy_buffer_to_texture(cl, s_probe.buf, (uint64_t)k * stride, pitch,
                                           s_probe.zTex, 0, (RhiRect){(int32_t)k, 0, 1, 1});
        }
        rd__transition(cl, s_probe.zTex, &s_probe.zState, RHI_STATE_COPY_SRC);
    }
    /* the colour the fog drew */
    probePoints(tc->tw, tc->th, xs, ys);
    rd__transition(cl, tc->color, &tc->colorState, RHI_STATE_COPY_SRC);
    rd__transition(cl, s_probe.cTex, &s_probe.cState, RHI_STATE_COPY_DST);
    for (uint32_t k = 0; k < PROBE_POINTS; k++) {
        rhi_cmd_copy_texture(cl, tc->color, (RhiRect){(int32_t)xs[k], (int32_t)ys[k], 1, 1},
                             s_probe.cTex, (int32_t)k, 0);
    }
    rd__transition(cl, s_probe.cTex, &s_probe.cState, RHI_STATE_COPY_SRC);
    s_probe.path = g_rd.fogPath;
    s_probe.d24 = rd__depth_unorm_steps() > 0.0f;
    s_probe.zScale = rd__target_z_scale(zid);
    __atomic_store_n(&s_probe.pending, true, __ATOMIC_RELAXED);
}

void rd__fog_probe_finish(void)
{
    if (!s_probe.pending) {
        return;
    }
    __atomic_store_n(&s_probe.pending, false, __ATOMIC_RELAXED);
    if (!probedAt(s_st.w, s_st.h, s_st.tw, s_st.th)) {
        uint32_t *at = s_probed.size[s_probed.n++ % PROBED_MAX];
        at[0] = s_st.w;
        at[1] = s_st.h;
        at[2] = s_st.tw;
        at[3] = s_st.th;
    }
    uint8_t px[PROBE_POINTS * 4];
    uint32_t words[PROBE_POINTS];
    const bool okC =
        rd__read_rhi_texture(s_probe.cTex, &s_probe.cState, PROBE_POINTS, 1, px, sizeof(px));
    const bool okZ = s_probe.haveZ && rd__read_rhi_texture(s_probe.zTex, &s_probe.zState,
                                                           PROBE_POINTS, 1, words, sizeof(words));
    char z[PROBE_POINTS * 12], idx[PROBE_POINTS * 5], out[PROBE_POINTS * 12];
    size_t nz = 0, ni = 0, no = 0;
    z[0] = idx[0] = out[0] = '\0';
    for (int k = 0; k < PROBE_POINTS; k++) {
        const char *sep = k ? "," : "";
        if (okZ) {
            const uint32_t g = gsZOf(words[k], s_probe.d24, s_probe.zScale);
            nz += (size_t)snprintf(z + nz, sizeof(z) - nz, "%s%08X", sep, g);
            /* above the fog sprite's 0xFFFFFF the pixel is not fogged */
            if (g > 0xFFFFFFu) {
                ni += (size_t)snprintf(idx + ni, sizeof(idx) - ni, "%s-", sep);
            } else {
                ni += (size_t)snprintf(idx + ni, sizeof(idx) - ni, "%s%u", sep, (g >> 16) & 0xFFu);
            }
        }
        if (okC) {
            const uint8_t *p = &px[k * 4];
            no += (size_t)snprintf(out + no, sizeof(out) - no, "%s%02X%02X%02X%02X", sep, p[0],
                                   p[1], p[2], p[3]);
        }
    }
    char lut0[12];
    if (s_probe.haveLut) {
        snprintf(lut0, sizeof(lut0), "%02X%02X%02X%02X", s_probe.lut0[0], s_probe.lut0[1],
                 s_probe.lut0[2], s_probe.lut0[3]);
    } else {
        snprintf(lut0, sizeof(lut0), "n/a");
    }
    rd__log("fog: probe %s z=%s idx=%s out=%s (centre, then the corners 8 pixels in; %s); pixels "
            "nothing drew take the fog's colour at Z 0, table entry 0 = %s",
            rd__fog_path_name(s_probe.path), okZ ? z : "n/a", okZ ? idx : "n/a", okC ? out : "n/a",
            s_probe.d24 ? "D24S8" : "D32S8", lut0);
}

/* ------------------------------------------------------- the edge probe
 * Every RD_FOG_EDGE_EVERY-th fogged replay (rd_replay.c doFog asks, at
 * every aspect and Full pixel either way) copies the depth the fog read
 * for the frame's first RD_FOG_EDGE_COLS and last RD_FOG_EDGE_COLS GS
 * columns, every row, into a readback buffer; a later replay, once the GPU
 * is past the one that copied (RHI_FRAMES_IN_FLIGHT replays on: no wait),
 * counts the rows at GS Z 0 in each column, which no draw covered and the
 * fog paints with its table's entry 0 (issue 129: a bright band at a
 * phone's left edge in one room; issue 26: the same band at 16:9, spread in
 * by the glow).  A GS column is read at its first texel
 * (rd__fog_edge_texel: the first at or right of the column's left edge,
 * through the depth target's scale and Full pixel's crop ox), so a frame
 * whose target holds only Full pixel's window reports the columns it holds
 * and "-" for the ones left out.  The depth is the game's: SCENE's repeat
 * of its outer columns (rd_blur_border.c) copies the colour alone, later.
 * A probe that finds none logs nothing; one that finds some logs, the
 * first RD_FOG_EDGE_LINES in each 10 s,
 *   fog: probe: outer columns: depth 0 per column [n0 n1 ... n7] of M rows
 *        (rows a..b) | [n(W-8) ... n(W-1)]; frame W GS wide, crop C columns
 *        a side, border <where those columns go>, table entry 0 = RRGGBB
 * (the rows: the first held column's run on the left, left out when it has
 * none; C: the GS columns the present leaves out at each side, (W - the
 * exact width) / 2) where those columns go being one of
 * (rd__scene_border_state, at the copy)
 *   open at the frame's exact width: they reach the screen, SCENE repeats
 *        columns 2 and W-3 over them before the glow
 *   cropped by the present: the glow reads them, SCENE repeats columns 2
 *        and W-3 over them before it
 *   closed: the reduction shows black there but the glow reads them, SCENE
 *        keeps them (the PS2's picture)                     (W = 512)
 *   closed (wider than the PS2's): the reduction shows black there but the
 *        glow reads them, SCENE repeats columns 2 and W-3 over them before
 *        it
 *   in Full pixel's window: SCENE repeats columns 2 and W-3 over the texels
 *        of them it holds before the glow
 * and the rest of those 10 s as one total at the next probe after them
 *   fog: probe: outer columns: depth 0 there in N more probes in the
 *        last 10 s (T in all)
 * Nothing is copied or counted in the self-test's replays, on the
 * multisampled read, or on D3D12's depth (copied to a buffer only whole). */
#define RD_FOG_EDGE_EVERY 32u
#define RD_FOG_EDGE_LINES 3u

static struct {
    RhiBuffer buf;
    uint64_t size;
    bool pending;    /* copies recorded, not counted yet */
    uint64_t replay; /* g_rd.replayCounter when they were */
    uint32_t th, pitch, half, gsW;
    /* each GS column's word in its block (left block from texel 0, right
     * from texel right0); -1: the column is not in the target */
    int32_t word[2 * RD_FOG_EDGE_COLS];
    float crop; /* the GS columns the present leaves out a side */
    int state;  /* rd__scene_border_state at the copy */
    bool d24, haveLut;
    float zScale;
    uint8_t lut0[4];
    uint32_t fogged; /* fogged replays asked */
    double windowMs; /* the 10 s window's start */
    uint32_t lines, more, total;
    uint32_t noBuf; /* the readback buffer could not be made, times */
    char last[512]; /* the last line logged (tests) */
} s_edge;

int32_t rd__fog_edge_texel(float sx, float ox, uint32_t tw, int32_t x)
{
    /* texel t lies at GS (t + ox) / sx (rd__gs_texel_x); the column's
     * texels are those from ceil(x sx - ox) up to ceil((x + 1) sx - ox) */
    const double t0 = ceil((double)x * (double)sx - (double)ox - 1e-4);
    const double t1 = ceil((double)(x + 1) * (double)sx - (double)ox - 1e-4);
    const double t = t0 < 0.0 ? 0.0 : t0;
    return t < t1 && t < (double)tw ? (int32_t)t : -1;
}

void rd__fog_edge_column(const uint8_t *data, uint32_t pitch, uint32_t rows, uint32_t index,
                         bool d24, float zScale, uint32_t column, RdFogEdgeColumn *out)
{
    memset(out, 0, sizeof(*out));
    out->column = column;
    out->rows = rows;
    for (uint32_t y = 0; y < rows; y++) {
        uint32_t w;
        memcpy(&w, data + (size_t)y * pitch + (size_t)index * 4u, sizeof(w));
        if (gsZOf(w, d24, zScale) != 0) {
            continue;
        }
        if (out->zero == 0) {
            out->first = y;
        }
        out->last = y;
        out->zero++;
    }
}

/* "[n0 n1 ...]" for RD_FOG_EDGE_COLS columns, "-" for one not held */
static size_t edgeCounts(char *out, size_t size, const RdFogEdgeColumn *c)
{
    size_t n = 0;
    for (int k = 0; k < RD_FOG_EDGE_COLS && n < size; k++) {
        const char *sep = k ? " " : "[";
        n += c[k].rows ? (size_t)snprintf(out + n, size - n, "%s%u", sep, c[k].zero)
                       : (size_t)snprintf(out + n, size - n, "%s-", sep);
    }
    if (n < size) {
        n += (size_t)snprintf(out + n, size - n, "]");
    }
    return n;
}

size_t rd__fog_edge_line(char *out, size_t size, const RdFogEdgeColumn c[2 * RD_FOG_EDGE_COLS],
                         uint32_t gsW, float crop, int state, const uint8_t *lut0)
{
    size_t n = (size_t)snprintf(out, size, "fog: probe: outer columns: depth 0 per column ");
    if (n < size) {
        n += edgeCounts(out + n, size - n, c);
    }
    /* M rows and the run: the first held column on the left (else the
     * first on the right) */
    const RdFogEdgeColumn *first = NULL;
    for (int k = 0; k < 2 * RD_FOG_EDGE_COLS && !first; k++) {
        first = c[k].rows ? &c[k] : NULL;
    }
    if (n < size) {
        n += (size_t)snprintf(out + n, size - n, " of %u rows", first ? first->rows : 0u);
    }
    if (n < size && first && first->zero && first < c + RD_FOG_EDGE_COLS) {
        n += (size_t)snprintf(out + n, size - n, " (rows %u..%u)", first->first, first->last);
    }
    if (n < size) {
        n += (size_t)snprintf(out + n, size - n, " | ");
    }
    if (n < size) {
        n += edgeCounts(out + n, size - n, c + RD_FOG_EDGE_COLS);
    }
    if (n < size) {
        n += (size_t)snprintf(out + n, size - n, "; frame %u GS wide, crop %.2f columns a side, ",
                              gsW, (double)crop);
    }
    const unsigned w3 = gsW >= 3u ? gsW - 3u : 0u;
    if (n < size && state == RD_BORDER_OPEN) {
        n += (size_t)snprintf(out + n, size - n,
                              "border open at the frame's exact width: they reach the screen, "
                              "SCENE repeats columns 2 and %u over them before the glow",
                              w3);
    } else if (n < size && state == RD_BORDER_CROPPED) {
        n += (size_t)snprintf(out + n, size - n,
                              "border cropped by the present: the glow reads them, SCENE repeats "
                              "columns 2 and %u over them before it",
                              w3);
    } else if (n < size && state == RD_BORDER_WINDOW) {
        n += (size_t)snprintf(out + n, size - n,
                              "border in Full pixel's window: SCENE repeats columns 2 and %u over "
                              "the texels of them it holds before the glow",
                              w3);
    } else if (n < size && gsW != ICO_FRAME_BASE_W) {
        n += (size_t)snprintf(out + n, size - n,
                              "border closed (wider than the PS2's): the reduction shows black "
                              "there but the glow reads them, SCENE repeats columns 2 and %u over "
                              "them before it",
                              w3);
    } else if (n < size) {
        n += (size_t)snprintf(out + n, size - n,
                              "border closed: the reduction shows black there but the glow reads "
                              "them, SCENE keeps them (the PS2's picture)");
    }
    if (n < size) {
        n += (size_t)snprintf(out + n, size - n, ", table entry 0 = ");
    }
    if (n < size) {
        n += lut0 ? (size_t)snprintf(out + n, size - n, "%02X%02X%02X", lut0[0], lut0[1], lut0[2])
                  : (size_t)snprintf(out + n, size - n, "n/a");
    }
    return n < size ? n : (size ? size - 1 : 0);
}

const char *rd__fog_edge_last(void)
{
    return s_edge.last;
}

/* the 10 s window's total, once it is over */
static void edgeWindow(double now)
{
    if (now - s_edge.windowMs < 10000.0) {
        return;
    }
    if (s_edge.more) {
        rd__log("fog: probe: outer columns: depth 0 there in %u more probes in the last 10 s (%u "
                "in all)",
                s_edge.more, s_edge.total);
    }
    s_edge.windowMs = now;
    s_edge.lines = 0;
    s_edge.more = 0;
}

/* the copies of a replay the GPU is past, counted and logged */
static void edgeHarvest(void)
{
    if (!s_edge.pending || g_rd.replayCounter < s_edge.replay + RHI_FRAMES_IN_FLIGHT) {
        return;
    }
    s_edge.pending = false;
    const uint8_t *m = (const uint8_t *)rhi_map_buffer(s_edge.buf);
    if (!m) {
        return;
    }
    RdFogEdgeColumn c[2 * RD_FOG_EDGE_COLS];
    uint32_t any = 0;
    for (int k = 0; k < 2 * RD_FOG_EDGE_COLS; k++) {
        const uint32_t x =
            k < RD_FOG_EDGE_COLS ? (uint32_t)k : s_edge.gsW - (uint32_t)(2 * RD_FOG_EDGE_COLS - k);
        if (s_edge.word[k] < 0) {
            memset(&c[k], 0, sizeof(c[k]));
            c[k].column = x;
            continue;
        }
        rd__fog_edge_column(m + (k < RD_FOG_EDGE_COLS ? 0u : s_edge.half), s_edge.pitch, s_edge.th,
                            (uint32_t)s_edge.word[k], s_edge.d24, s_edge.zScale, x, &c[k]);
        any |= c[k].zero;
    }
    rhi_unmap_buffer(s_edge.buf);
    const double now = rd__now_ms();
    edgeWindow(now);
    if (!any) {
        return;
    }
    s_edge.total++;
    if (s_edge.lines >= RD_FOG_EDGE_LINES) {
        s_edge.more++;
        return;
    }
    s_edge.lines++;
    rd__fog_edge_line(s_edge.last, sizeof(s_edge.last), c, s_edge.gsW, s_edge.crop, s_edge.state,
                      s_edge.haveLut ? s_edge.lut0 : NULL);
    rd__log("%s", s_edge.last);
}

bool rd__fog_edge_due(bool want, const RdFogSource *src, const RdTargetRec *tz)
{
    edgeHarvest();
    if (!want || !g_rd.hasDevice || s_st.running || s_st.timing || s_edge.pending || !tz ||
        tz->tw < 4 || tz->th == 0 || g_rd.gsW < 2u * RD_FOG_EDGE_COLS ||
        !(depthRegionCopies() || src->aspect == RHI_ASPECT_COLOR)) {
        return false;
    }
    return s_edge.fogged++ % RD_FOG_EDGE_EVERY == 0;
}

bool rd__fog_edge_may_be_due(void)
{
    /* rd__fog_edge_due returns true only when its count stood at a
     * multiple of RD_FOG_EDGE_EVERY, and only it moves the count */
    return s_edge.fogged % RD_FOG_EDGE_EVERY == 0;
}

void rd__fog_edge_record(RhiCommandList cl, const RdTargetRec *tz, uint32_t zid,
                         const RdFogSource *src, const uint8_t *lut)
{
    /* each GS column's first texel, and the two blocks that hold them:
     * texels [0, left) and [right0, tw) */
    const uint32_t gsW = g_rd.gsW;
    int32_t tex[2 * RD_FOG_EDGE_COLS];
    int32_t left = 0, right0 = (int32_t)tz->tw;
    for (int k = 0; k < 2 * RD_FOG_EDGE_COLS; k++) {
        const int32_t x = k < RD_FOG_EDGE_COLS ? k : (int32_t)gsW - (2 * RD_FOG_EDGE_COLS - k);
        tex[k] = rd__fog_edge_texel(tz->sx, tz->ox, tz->tw, x);
        if (tex[k] >= 0 && k < RD_FOG_EDGE_COLS && tex[k] + 1 > left) {
            left = tex[k] + 1;
        }
        if (tex[k] >= 0 && k >= RD_FOG_EDGE_COLS && tex[k] < right0) {
            right0 = tex[k];
        }
    }
    const uint32_t wl = (uint32_t)left, wr = tz->tw - (uint32_t)right0;
    if (wl == 0 && wr == 0) {
        return; /* no column held (a window cropping more than 8 a side) */
    }
    const uint32_t pitch = wordPitch(wl > wr ? wl : wr), a = probeStride();
    const uint64_t half = ((uint64_t)pitch * tz->th + a - 1u) / a * a;
    if (!s_edge.buf.id || s_edge.size < 2u * half) {
        if (s_edge.buf.id) {
            rhi_destroy_buffer(s_edge.buf);
        }
        s_edge.size = 2u * half;
        s_edge.buf =
            rhi_create_buffer(&(RhiBufferDesc){s_edge.size, RHI_BUF_COPY_DST | RHI_BUF_READBACK,
                                               RHI_MEM_READBACK, "rd fog edge probe"});
        if (!s_edge.buf.id) {
            s_edge.size = 0;
            /* the first 3, then every 100th */
            if (++s_edge.noBuf <= 3u || s_edge.noBuf % 100u == 0u) {
                rd__log("fog: probe: outer columns: no readback buffer (%llu bytes; %u times, "
                        "reported the first 3 and every 100th)",
                        (unsigned long long)(2u * half), s_edge.noBuf);
            }
            return;
        }
    }
    rd__transition(cl, src->tex, src->state, RHI_STATE_COPY_SRC);
    if (wl) {
        rhi_cmd_copy_texture_to_buffer(cl, src->tex, src->aspect, (RhiRect){0, 0, wl, tz->th},
                                       s_edge.buf, 0, pitch);
    }
    if (wr) {
        rhi_cmd_copy_texture_to_buffer(cl, src->tex, src->aspect, (RhiRect){right0, 0, wr, tz->th},
                                       s_edge.buf, half, pitch);
    }
    for (int k = 0; k < 2 * RD_FOG_EDGE_COLS; k++) {
        s_edge.word[k] = tex[k] < 0 ? -1 : k < RD_FOG_EDGE_COLS ? tex[k] : tex[k] - right0;
    }
    s_edge.pending = true;
    s_edge.replay = g_rd.replayCounter;
    s_edge.th = tz->th;
    s_edge.pitch = pitch;
    s_edge.half = (uint32_t)half;
    s_edge.gsW = gsW;
    const float wexact = rd__frame_wexact();
    s_edge.crop = (float)gsW > wexact ? ((float)gsW - wexact) * 0.5f : 0.0f;
    s_edge.state = rd__scene_border_state(rd__target_rec(RD_TARGET_SCENE + 1u));
    s_edge.d24 = rd__depth_unorm_steps() > 0.0f;
    s_edge.zScale = rd__target_z_scale(zid);
    s_edge.haveLut = lut != NULL;
    if (lut) {
        memcpy(s_edge.lut0, lut, sizeof(s_edge.lut0));
    }
}

static void edgeFree(void)
{
    if (s_edge.buf.id) {
        rhi_destroy_buffer(s_edge.buf);
    }
    memset(&s_edge, 0, sizeof(s_edge));
}

/* ------------------------------------------------------------ self-test */

#define ST_CELLS 16
#define ST_SAMPLES (PROBE_POINTS + ST_CELLS * ST_CELLS)
#define ST_TOLERANCE 2

static const uint8_t kStClear[4] = {30, 60, 90, 0x80};

static void stLut(int i, uint8_t out[4])
{
    out[0] = (uint8_t)i;
    out[1] = (uint8_t)(i * 97 + 13);
    out[2] = (uint8_t)(255 - i);
    out[3] = (uint8_t)(0x10 + i * 0x70 / 255); /* 0x10 .. 0x80: As within 1.0 */
}

static void stCellColor(int c, uint8_t out[4])
{
    out[0] = (uint8_t)(c * 53 + 17);
    out[1] = (uint8_t)(c * 101 + 71);
    out[2] = (uint8_t)(c * 29 + 200);
    out[3] = 0x40;
}

RdCmd *rd__st_push(RdFrame *f, int list, uint8_t type)
{
    RdCmdList *cl = &f->lists[list];
    if (cl->count == cl->cap) {
        const uint32_t cap = cl->cap ? cl->cap * 2 : 32;
        RdCmd *p = realloc(cl->cmds, (size_t)cap * sizeof(RdCmd));
        if (!p) {
            return NULL;
        }
        cl->cmds = p;
        cl->cap = cap;
    }
    RdCmd *c = &cl->cmds[cl->count++];
    memset(c, 0, sizeof(*c));
    c->type = type;
    return c;
}

bool rd__st_push1(RdFrame *f, int list, uint8_t type, uint8_t v)
{
    RdCmd *c = rd__st_push(f, list, type);
    if (c) {
        c->b[0] = v;
    }
    return c != NULL;
}

bool rd__st_test(RdFrame *f, int list, uint64_t word)
{
    const RdTestState t = rd_test_from_gs(word);
    RdCmd *c = rd__st_push(f, list, RDC_TEST);
    if (c) {
        c->b[0] = t.ate;
        c->b[1] = t.atst;
        c->b[2] = t.aref;
        c->b[3] = t.afail;
        c->b[4] = t.date;
        c->b[5] = t.zte;
        c->b[6] = t.ztst;
    }
    return c != NULL;
}

bool rd__st_target(RdFrame *f, int list, uint32_t scene, uint32_t w, uint32_t h)
{
    RdCmd *c = rd__st_push(f, list, RDC_TARGET);
    if (c) {
        c->u[0] = scene;
        c->u[1] = scene;
        c->u[2] = (w & 0xFFFF) | ((h & 0xFFFF) << 16);
        c->b[0] = RD_TARGET_OFFSET;
    }
    return c != NULL;
}

/* the cell (cx, cy) of the GS pixel column x, row y */
static int stCellAt(uint32_t w, uint32_t h, uint32_t x, uint32_t y)
{
    int cx = 0, cy = 0;
    while (cx + 1 < ST_CELLS && x >= (uint32_t)(cx + 1) * w / ST_CELLS) {
        cx++;
    }
    while (cy + 1 < ST_CELLS && y >= (uint32_t)(cy + 1) * h / ST_CELLS) {
        cy++;
    }
    return cy * ST_CELLS + cx;
}

/* What rd_fog_test case p and ZFog.c record, built directly: list 0 the
 * cells (sprites in full-screen space, so they span the whole texture as
 * the fog's sprite does, wide or not), list 4 fog_DrawFog's state and the
 * RD_POST_FOG record. */
static bool stBuildFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h)
{
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    bool ok = rd__st_target(f, 0, scene, w, h);
    RdCmd *c = rd__st_push(f, 0, RDC_CLEAR);
    if (c) {
        c->u[0] = scene;
        memcpy(c->b, kStClear, 4);
        c->b[4] = 1;
        c->u[1] = 0;
    }
    ok = ok && c && rd__st_push(f, 0, RDC_TEXTURE_OFF) && rd__st_push1(f, 0, RDC_ABE, 0) &&
         rd__st_test(f, 0, RD_TEST_Z_ALWAYS) && rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_ON) &&
         rd__st_push1(f, 0, RDC_FBA, 0) && rd__st_push1(f, 0, RDC_SHADE, 0);
    RdScreenVtx v[ST_CELLS * ST_CELLS * 2];
    memset(v, 0, sizeof(v));
    const int32_t ox = 2048 - (int32_t)(w / 2), oy = 2048 - (int32_t)(h / 2);
    for (int cell = 0; cell < ST_CELLS * ST_CELLS; cell++) {
        const int cx = cell % ST_CELLS, cy = cell / ST_CELLS;
        const int32_t x0 = (int32_t)((uint32_t)cx * w / ST_CELLS);
        const int32_t x1 = (int32_t)((uint32_t)(cx + 1) * w / ST_CELLS);
        const int32_t y0 = (int32_t)((uint32_t)cy * h / ST_CELLS);
        const int32_t y1 = (int32_t)((uint32_t)(cy + 1) * h / ST_CELLS);
        uint8_t rgba[4];
        stCellColor(cell, rgba);
        for (int k = 0; k < 2; k++) {
            RdScreenVtx *p = &v[cell * 2 + k];
            p->x = (ox + (k ? x1 : x0)) * 16;
            p->y = (oy + (k ? y1 : y0)) * 16;
            /* index cell, 0x8000 into its band: on D24S8 too far from
             * either edge for the 24-bit step to cross it */
            p->z = ((uint32_t)cell << 16) | 0x8000u;
            p->q = 1.0f;
            memcpy(p->rgba, rgba, 4);
        }
    }
    c = rd__st_push(f, 0, RDC_SCREEN);
    if (c) {
        c->b[0] = RD_PRIM_SPRITES;
        c->b[1] = RD_SPACE_FULLFRAME;
        c->u[0] = rd__frame_payload(f, v, (uint32_t)sizeof(v));
        c->u[1] = ST_CELLS * ST_CELLS * 2;
    }
    ok = ok && c;
    /* ZFog.c fogHostDraw */
    const RdTex depthView = rd_target_texture((RdTarget){scene}, RD_VIEW_DEPTH);
    ok = ok && depthView.id && rd__st_target(f, 4, scene, w, h) && rd__st_push1(f, 4, RDC_PABE, 0);
    c = rd__st_push(f, 4, RDC_ALPHA);
    if (c) {
        c->b[0] = RD_BLEND_LERP_AS;
        c->b[1] = 128;
    }
    ok = ok && c;
    c = rd__st_push(f, 4, RDC_TEXTURE);
    if (c) {
        c->u[0] = depthView.id;
        c->b[0] = RD_TEXFN_MODULATE;
        c->b[1] = RD_TCC_RGBA;
    }
    ok = ok && c && rd__st_push1(f, 4, RDC_ZWRITE, RD_ZWRITE_OFF) &&
         rd__st_test(f, 4, RD_TEST_Z_GEQUAL);
    c = rd__st_push(f, 4, RDC_FILTER);
    if (c) {
        c->b[0] = RD_FILTER_NEAREST;
        c->b[1] = RD_FILTER_NEAREST;
    }
    ok = ok && c && rd__st_push1(f, 4, RDC_ABE, 1) && rd__st_push1(f, 4, RDC_SHADE, 0);
    uint8_t lut[256 * 4];
    for (int i = 0; i < 256; i++) {
        stLut(i, &lut[i * 4]);
    }
    RdPostRec p;
    memset(&p, 0, sizeof(p));
    p.rgba[0] = p.rgba[1] = p.rgba[2] = 0x80;
    p.rgba[3] = 0x80; /* fogStrength */
    p.z = 0xFFFFFF;
    p.rect[0] = (float)(0x8000 - (int32_t)w * 8);
    p.rect[1] = (float)(0x8000 - (int32_t)h * 8);
    p.rect[2] = (float)(0x8000 + (int32_t)w * 8);
    p.rect[3] = (float)(0x8000 + (int32_t)h * 8);
    p.uv[0] = 8.0f;
    p.uv[1] = 8.0f;
    p.uv[2] = (float)(8 + w * 16);
    p.uv[3] = (float)(8 + h * 16);
    p.lutOffset = rd__frame_payload(f, lut, sizeof(lut));
    c = rd__st_push(f, 4, RDC_POST_STUB);
    if (c) {
        c->b[0] = RD_POST_FOG;
        c->u[1] = rd__frame_payload(f, &p, (uint32_t)sizeof(p));
        c->u[2] = (uint32_t)sizeof(p);
    }
    return ok && c;
}

/* the GS LERP (Cs - Cd) * A >> 7 + Cd, arithmetic shift, clamped */
static int stLerp(int cs, int cd, int a)
{
    const int v = (((cs - cd) * a) >> 7) + cd;
    return v < 0 ? 0 : (v > 255 ? 255 : v);
}

/* The sample points in SCENE's texels: the probe's five, then the centre
 * of every cell; cell[k] the cells sample k may lie in.  A texel whose
 * centre is within one texel of a cell edge (the probe's centre is exactly
 * on one whenever the texel count is odd: texel 853 of 1707 is GS x 320.0,
 * the edge of cells 7 and 8) is drawn by whichever sprite the rasteriser's
 * fill rule and the field offset give it, so both neighbours count; a cell
 * centre has one. */
#define ST_CANDIDATES 4

static void stSamples(const RdTargetRec *t, uint32_t xs[ST_SAMPLES], uint32_t ys[ST_SAMPLES],
                      int cell[ST_SAMPLES][ST_CANDIDATES])
{
    probePoints(t->tw, t->th, xs, ys);
    for (int c = 0; c < ST_CELLS * ST_CELLS; c++) {
        const uint32_t cx = (uint32_t)(c % ST_CELLS), cy = (uint32_t)(c / ST_CELLS);
        /* the cell's middle in GS pixels, then in texels */
        const double gx =
            ((double)(cx * t->w / ST_CELLS) + (double)((cx + 1) * t->w / ST_CELLS)) / 2;
        const double gy =
            ((double)(cy * t->h / ST_CELLS) + (double)((cy + 1) * t->h / ST_CELLS)) / 2;
        /* a Full pixel target holds the frame's exact width alone
           (RdTargetRec.ox): a cell past it is sampled at its edge */
        const double tx = t->ox > 0.0f ? gx * t->sx - t->ox : gx * t->tw / t->w;
        xs[PROBE_POINTS + c] = tx < 0.0 ? 0u : (tx >= (double)t->tw ? t->tw - 1u : (uint32_t)tx);
        ys[PROBE_POINTS + c] = (uint32_t)(gy * t->th / t->h);
    }
    /* one texel in GS pixels */
    const double dx = (double)t->w / t->tw, dy = (double)t->h / t->th;
    for (int k = 0; k < ST_SAMPLES; k++) {
        /* the texel's centre in GS pixels, one texel either side */
        const double cx =
            t->ox > 0.0f ? ((double)xs[k] + 0.5 + t->ox) / t->sx : ((double)xs[k] + 0.5) * dx;
        const double cy = ((double)ys[k] + 0.5) * dy;
        const double gx[2] = {cx - dx < 0.0 ? 0.0 : cx - dx, cx + dx};
        const double gy[2] = {cy - dy < 0.0 ? 0.0 : cy - dy, cy + dy};
        for (int j = 0; j < ST_CANDIDATES; j++) {
            cell[k][j] = stCellAt(t->w, t->h, (uint32_t)gx[j & 1], (uint32_t)gy[j >> 1]);
        }
    }
}

static struct {
    RhiTexture tex;
    RhiState state;
} s_stRead;

/* One replay of f on the path in force; *maxErr the largest channel
 * difference from the model at the sample points.  False when the replay
 * or the readback could not be done. */
static bool stRun(const RdFrame *f, RdTargetRec *t, int *maxErr, int *worst, bool *drewLocal)
{
    if (!rd__replay_frame(f, 0, false)) {
        return false;
    }
    *drewLocal = g_rdPerf.fogLocalDraws > 0; /* the replay's own record (rd__perf_begin) */
    if (!s_stRead.tex.id) {
        s_stRead.tex = rhi_create_texture(&(RhiTextureDesc){ST_SAMPLES, 1, 1, t->format,
                                                            RHI_TEX_COPY_DST | RHI_TEX_COPY_SRC,
                                                            "rd fog self-test", 0});
        s_stRead.state = RHI_STATE_UNDEFINED;
        if (!s_stRead.tex.id) {
            return false;
        }
    }
    uint32_t xs[ST_SAMPLES], ys[ST_SAMPLES];
    static int cell[ST_SAMPLES][ST_CANDIDATES];
    stSamples(t, xs, ys, cell);
    RhiCommandList cl = rhi_begin_commands();
    if (!cl.id) {
        return false;
    }
    rd__transition(cl, t->color, &t->colorState, RHI_STATE_COPY_SRC);
    rd__transition(cl, s_stRead.tex, &s_stRead.state, RHI_STATE_COPY_DST);
    for (uint32_t k = 0; k < ST_SAMPLES; k++) {
        rhi_cmd_copy_texture(cl, t->color, (RhiRect){(int32_t)xs[k], (int32_t)ys[k], 1, 1},
                             s_stRead.tex, (int32_t)k, 0);
    }
    rhi_end_commands(cl);
    rhi_submit(cl);
    static uint8_t px[ST_SAMPLES * 4];
    if (!rd__read_rhi_texture(s_stRead.tex, &s_stRead.state, ST_SAMPLES, 1, px, sizeof(px))) {
        return false;
    }
    int m = 0;
    *worst = 0;
    for (int k = 0; k < ST_SAMPLES; k++) {
        /* the closest of the cells the texel may lie in; for a texel
           within one texel of an edge (the candidates differ) also a
           mix of them: under MSAA the pixel's samples straddle the two
           cells and the resolve averages them, so per channel any value
           between the candidates' expected ones is right */
        int best = 256;
        int lo[4] = {255, 255, 255, 255}, hi[4] = {0, 0, 0, 0};
        bool differ = false;
        for (int j = 0; j < ST_CANDIDATES; j++) {
            uint8_t lut[4], cd[4];
            stLut(cell[k][j], lut);
            stCellColor(cell[k][j], cd);
            /* MODULATE by (0x80, 0x80, 0x80, strength 0x80), the LERP with As */
            const int as = (lut[3] * 0x80) >> 7;
            int want[4];
            for (int ch = 0; ch < 3; ch++) {
                want[ch] = stLerp((lut[ch] * 0x80) >> 7, cd[ch], as > 0x80 ? 0x80 : as);
            }
            want[3] = as;
            int e = 0;
            for (int ch = 0; ch < 4; ch++) {
                const int d = abs((int)px[k * 4 + ch] - want[ch]);
                e = d > e ? d : e;
                lo[ch] = want[ch] < lo[ch] ? want[ch] : lo[ch];
                hi[ch] = want[ch] > hi[ch] ? want[ch] : hi[ch];
            }
            best = e < best ? e : best;
            differ = differ || cell[k][j] != cell[k][0];
        }
        if (differ) {
            int e = 0;
            for (int ch = 0; ch < 4; ch++) {
                const int v = (int)px[k * 4 + ch];
                const int d = v < lo[ch] ? lo[ch] - v : (v > hi[ch] ? v - hi[ch] : 0);
                e = d > e ? d : e;
            }
            best = e < best ? e : best;
        }
        if (best > m) {
            m = best;
            *worst = k;
        }
    }
    *maxErr = m;
    return true;
}

/* the tests' ICO_RD_FOG_ERROR=<path>: while it is set that path's replay
   counts as failed */
static bool errorAsked(int path)
{
    const char *e = getenv("ICO_RD_FOG_ERROR");
    return e != NULL && e[0] != '\0' && pathOf(e, strlen(e)) == path;
}

/* whether DISPLAY has another size or scale than at the last call */
static bool displayRemade(void)
{
    static struct {
        uint32_t size[4];
        float scale[3];
    } was;

    const RdTargetRec *d = rd__target_rec(rd_target(RD_TARGET_DISPLAY).id);
    if (!d) {
        return false;
    }
    const uint32_t size[4] = {d->w, d->h, d->tw, d->th};
    const float scale[3] = {d->sx, d->sy, d->ox};
    const bool same =
        memcmp(was.size, size, sizeof(size)) == 0 && memcmp(was.scale, scale, sizeof(scale)) == 0;
    memcpy(was.size, size, sizeof(size));
    memcpy(was.scale, scale, sizeof(scale));
    return !same;
}

static bool runSelftest(void)
{
    RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    if (!t || !t->withDepth || !t->color.id || !t->depth.id || t->format != RHI_FMT_RGBA8_UNORM) {
        rd__log("fog: self-test: no SCENE target to run it on");
        return false;
    }
    s_st.w = t->w;
    s_st.h = t->h;
    s_st.tw = t->tw;
    s_st.th = t->th;
    (void)displayRemade(); /* the checks after it run at DISPLAY's size too */
    /* the scene as the settings ask for it: the replays below draw it
       multisampled when MSAA is asked for, and the paths are tried on that */
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = false;
    s_st.samples = rd_aa_samples(rd__aa_requested());

    /* this size and state, checked before in this run: its path, its answers */
    static struct {
        uint8_t path;
        bool blocked, localMsaa;
        char sum[sizeof g_rdSumFog];
    } s_keep;

    bool keptOk;
    if (s_sabotage || s_testAll) {
        rd__kept_not(); /* the tests' words */
        rd__check_will_run(NULL);
    } else if (RD_CHECK_KEPT(&keptOk, RD_KEPT_P(s_keep.path), RD_KEPT_P(s_keep.blocked),
                             RD_KEPT_P(s_keep.localMsaa), RD_KEPT_P(s_keep.sum))) {
        rd__set_fog_path(s_keep.path);
        g_rd.msaaBlocked = s_keep.blocked;
        s_st.localMsaa = s_keep.localMsaa;
        memcpy(g_rdSumFog, s_keep.sum, sizeof g_rdSumFog);
        return keptOk;
    }
    static RdFrame f;
    if (!stBuildFrame(&f, rd_target(RD_TARGET_SCENE).id, t->w, t->h)) {
        /* the paths were not run: what was known before stays known, not
           MSAA on with the depth path unchecked */
        g_rd.msaaBlocked = wasBlocked;
        rd__frame_free(&f);
        rd__kept_not();
        rd__log("fog: self-test: could not build its frame");
        return false;
    }
    /* the platform's order, an override's path first */
    uint8_t order[RD_FOG_PATH_COUNT];
    memcpy(order, platformOrder(), sizeof(order));
    if (s_override >= 0) {
        for (int i = RD_FOG_PATH_COUNT - 1; i > 0; i--) {
            if (order[i] == s_override) {
                order[i] = order[i - 1];
                order[i - 1] = (uint8_t)s_override;
            }
        }
    }
    const int before = g_rd.fogPath;

    enum { ST_NOT_TRIED, ST_UNSUPPORTED, ST_ERROR, ST_NOT_RUN, ST_FAIL, ST_OK };

    /* the paths in order up to the first that passes: a path past it is
       not tried (each one copies the depth its own way, and a device need
       not run a way it does not use), unless ICO_RD_FOG_PATH=test */
    int result[RD_FOG_PATH_COUNT], err[RD_FOG_PATH_COUNT], worst[RD_FOG_PATH_COUNT];
    bool found = false;
    bool localMsaa = false;
    s_st.running = true;
    for (int i = 0; i < RD_FOG_PATH_COUNT; i++) {
        const int p = order[i];
        err[p] = worst[p] = 0;
        if (found && !s_testAll) {
            result[p] = ST_NOT_TRIED;
            continue;
        }
        if (!rd__fog_path_supported(p)) {
            result[p] = ST_UNSUPPORTED;
            continue;
        }
        rd__set_fog_path(p);
        bool drewLocal = false;
        if (errorAsked(p) || !stRun(&f, t, &err[p], &worst[p], &drewLocal)) {
            result[p] = ST_ERROR;
            rd__kept_not(); /* a replay or its readback failed: asked again */
            /* under MSAA nothing says the local read itself was at fault */
            localMsaa = localMsaa || (p == RD_FOG_LOCAL && s_st.samples > 1u);
        } else {
            result[p] = err[p] <= ST_TOLERANCE ? ST_OK : ST_FAIL;
            if (p == RD_FOG_LOCAL && !drewLocal) {
                /* under MSAA the fallback the path draws there was measured;
                 * without, the local read did not run: a failure */
                localMsaa = s_st.samples > 1u;
                result[p] = localMsaa ? result[p] : ST_NOT_RUN;
            }
        }
        found = found || result[p] == ST_OK;
    }
    s_st.running = false;
    s_st.localMsaa = localMsaa;
    rd__frame_free(&f);
    if (s_stRead.tex.id) {
        rhi_destroy_texture(s_stRead.tex);
    }
    s_stRead.tex = (RhiTexture){0};
    /* the next replay starts SCENE from its clear, not from the grid */
    t->clearPending = 1;

    int chosen = -1;
    for (int i = 0; i < RD_FOG_PATH_COUNT && chosen < 0; i++) {
        if (result[order[i]] == ST_OK) {
            chosen = order[i];
        }
    }
    const bool passed = chosen >= 0;
    if (s_override >= 0 && rd__fog_path_supported(s_override)) {
        chosen = s_override;
    } else if (chosen < 0) {
        chosen = rd__fog_path_supported(RD_FOG_BUFFER) ? RD_FOG_BUFFER : before;
    }
    rd__set_fog_path(chosen);
    /* the local read wrong on this device (and not forced): the profile's
     * flag off, so no pass binds its depth readable from now on */
    const bool localOffered = rd__fog_local_offered();
    if (localOffered && chosen != RD_FOG_LOCAL && !localMsaa &&
        (result[RD_FOG_LOCAL] == ST_FAIL || result[RD_FOG_LOCAL] == ST_ERROR ||
         result[RD_FOG_LOCAL] == ST_NOT_RUN)) {
        rd__profile_self_test_off(RD_PROFILE_FOG_LOCAL);
        /* no other size's verdict may bring it back */
        rd__kept_drop(RD_CHECK_FOG);
        rd__kept_not();
    }
    /* the reconciliation: the sampled paths were tried first on the MSAA
       scene; the buffer path cannot read multisampled depth, so if it is
       all that passed there is no MSAA on this device */
    if (s_st.samples > 1u && chosen == RD_FOG_BUFFER) {
        g_rd.msaaBlocked = true;
    }
    char res[200];
    size_t n = 0;
    res[0] = '\0';
    for (int i = 0, shown = 0; i < RD_FOG_PATH_COUNT; i++) {
        const int p = order[i];
        if (p == RD_FOG_LOCAL && !localOffered) {
            continue; /* not offered on this device: not a result */
        }
        const char *sep = shown++ ? ", " : "";
        if (p == RD_FOG_LOCAL && localMsaa && result[p] >= ST_FAIL) {
            n += (size_t)snprintf(res + n, sizeof(res) - n,
                                  "%slocal not measured (MSAA: its fallback %s %d)", sep,
                                  result[p] == ST_OK ? "ok" : "fail", err[p]);
            continue;
        }
        switch (result[p]) {
        case ST_OK:
            n += (size_t)snprintf(res + n, sizeof(res) - n, "%s%s ok %d", sep, rd__fog_path_name(p),
                                  err[p]);
            break;
        case ST_FAIL:
            n += (size_t)snprintf(res + n, sizeof(res) - n, "%s%s fail %d", sep,
                                  rd__fog_path_name(p), err[p]);
            break;
        case ST_ERROR:
            n +=
                (size_t)snprintf(res + n, sizeof(res) - n, "%s%s error", sep, rd__fog_path_name(p));
            break;
        case ST_NOT_TRIED:
            n += (size_t)snprintf(res + n, sizeof(res) - n, "%s%s not tried", sep,
                                  rd__fog_path_name(p));
            break;
        case ST_NOT_RUN:
            n += (size_t)snprintf(res + n, sizeof(res) - n, "%s%s not run", sep,
                                  rd__fog_path_name(p));
            break;
        default:
            n += (size_t)snprintf(res + n, sizeof(res) - n, "%s%s unsupported", sep,
                                  rd__fog_path_name(p));
            break;
        }
    }
    snprintf(g_rdSumFog, sizeof g_rdSumFog, "%s (self-test: %s)", rd__fog_path_name(chosen), res);
    s_keep.path = g_rd.fogPath;
    s_keep.blocked = g_rd.msaaBlocked;
    s_keep.localMsaa = localMsaa;
    memcpy(s_keep.sum, g_rdSumFog, sizeof s_keep.sum);
    rd__log("fog: depth path %s (self-test: %s)%s%s on SCENE %ux%u at %ux%u texels",
            rd__fog_path_name(chosen), res, s_override >= 0 ? "; kept by " : "",
            s_override >= 0 ? s_overrideWhy : "", t->w, t->h, t->tw, t->th);
    if (!passed) {
        rd__log("fog: WARNING: no way of reading the depth passed the self-test on this device; "
                "the fog may cover the whole picture (%s kept)",
                rd__fog_path_name(chosen));
    }
    if (g_rd.msaaBlocked) {
        rd__log("msaa: off: no depth path reads multisampled depth on this device");
    }
    for (int i = 0; i < RD_FOG_PATH_COUNT; i++) {
        const int p = order[i];
        if (result[p] == ST_FAIL) {
            uint32_t xs[ST_SAMPLES], ys[ST_SAMPLES];
            static int cell[ST_SAMPLES][ST_CANDIDATES];
            stSamples(t, xs, ys, cell);
            rd__log("fog: self-test: %s differs most (%d) at texel %u,%u (index %d)",
                    rd__fog_path_name(p), err[p], xs[worst[p]], ys[worst[p]], cell[worst[p]][0]);
        }
    }
    if (!passed) {
        /* on Direct3D 11: the state of the test's last draw (issue 126:
           both paths read back the cleared target), from the backend
           (RhiStats.lastDrawText, NULL on the other backends) */
        RhiStats st;
        memset(&st, 0, sizeof(st));
        rhi_get_stats(&st);
        const char *draw = st.lastDrawText ? st.lastDrawText() : NULL;
        if (draw) {
            rd__log("fog: self-test failed on Direct3D 11; its last draw: %s", draw);
        }
    }
    return result[chosen] == ST_OK;
}

/* The depth path the local-read probe's snapshot replays fog through: the
 * one asked for, else the first the desktop order has on this device (the
 * path the self-test would try first without the local read) */
static int probeOffPath(void)
{
    if (s_override >= 0 && s_override != RD_FOG_LOCAL && rd__fog_path_supported(s_override)) {
        return s_override;
    }
    for (int i = 0; i < RD_FOG_PATH_COUNT; i++) {
        const int p = kOrderDesktop[i];
        if (p != RD_FOG_LOCAL && rd__fog_path_supported(p)) {
            return p;
        }
    }
    return RD_FOG_COPY;
}

/* the window's hook (rd.h rd_set_selftest_fn): each self-test's name */
static void (*s_selftestFn)(const char *name);

void rd_set_selftest_fn(void (*fn)(const char *name))
{
    s_selftestFn = fn;
}

static void selftestName(const char *name)
{
    /* between two of the start's checks: the window's screen may draw */
    rd__start_pulse(name);
    if (s_selftestFn != NULL && name != NULL) {
        s_selftestFn(name);
    }
}

bool rd_fog_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice) {
        return false;
    }
    if (rhi_device_lost()) {
        /* the run ends (window_host.c device_lost_quit): what the checks
           would read of such a device is no result of theirs */
        rd__log("start-up checks: the fog self-test and the checks after it not run: the graphics "
                "device was lost before them (tried again at the next start)");
        return false;
    }
    /* DATE's self-test once a renderer (rd_init clears it), before the
       fog's first; each named before it runs (issue 215: logs/last-run.txt
       said "the fog self-test" for all of them; seventeen names, each one
       synced write of that file) */
    const bool first = !g_rd.dateRan;
    if (first) {
        g_rd.dateRan = true;
        /* DATE, the effects' local read (it reads the readable passes
           DATE's path keeps), the shadow count's one draw, the volumes'
           stencil entry, the shadow composites' own entry, the crack fill's
           swap (with the lamps' list inside it), the turn in the present's
           blit and the present turned whole: the table's order
           (rd_start_checks.c) */
        rd__checks_run(RD_CHECK_DATE, RD_CHECK_TURN_ALL, selftestName);
        selftestName(rd__check_hook(RD_CHECK_FOG));
    }
    s_st.armed = true;
    rd__check_begin(RD_CHECK_FOG);
    rd__kept_begin_fresh(RD_CHECK_FOG);
    bool ok = runSelftest();
    (void)rd__kept_end(RD_CHECK_FOG, ok);
    rd__check_end(RD_CHECK_FOG);
    /* the desktop's local reads timed against the snapshots, once a
       renderer after its self-tests (rd_local_probe.c); turned off, the
       depth path is chosen again without the local read */
    if (first) {
        selftestName(rd__check_hook(RD_CHECK_LOCAL_PROBE));
        rd__check_begin(RD_CHECK_LOCAL_PROBE);
        if (rd__local_probe(probeOffPath()) == 0) {
            rd__kept_drop(RD_CHECK_FOG); /* the verdict above was with the local read */
            ok = runSelftest();
        }
        rd__check_end(RD_CHECK_LOCAL_PROBE);
    }
    if (first) {
        /* the shadow count in the MSAA epoch, where it is asked for */
        selftestName(rd__check_hook(RD_CHECK_MSAA_SHADOW));
        rd__check_begin(RD_CHECK_MSAA_SHADOW);
        rd__kept_begin_fresh(RD_CHECK_MSAA_SHADOW);
        const bool shOk = rd__msaa_shadow_selftest(rd_aa_samples(rd__aa_requested()));
        (void)rd__kept_end(RD_CHECK_MSAA_SHADOW, shOk);
        rd__check_end(RD_CHECK_MSAA_SHADOW);
        s_st.running = true;
        /* the stencil outside the shadow window on the path chosen (its fogs
           read the exact entry, no probe), the shadow tiles, the fog
           inside SCENE's pass on the depth path just chosen (its fog reads
           the exact entry, no probe), the motion blur and the aura's paste
           in SCENE's open pass, the motion blur on the local read, the
           softening's AA0 by bilinear pairs and by quads: the table's order
           (rd_start_checks.c) */
        rd__checks_run(RD_CHECK_STENCIL_CUT, RD_CHECK_AA0_QUADS, selftestName);
        s_st.running = false;
        /* the crack fill in the fog's pass on the path chosen, the fog as
           in a game frame (rd_fog_one.c), and the fog's one case by its own
           entry (rd_fog_straight.c) */
        rd__checks_run(RD_CHECK_FOG_FILL, RD_CHECK_FOG_STRAIGHT, selftestName);
        /* the shadow count by a fixed window (rd_count_straight.c), after the
           count's own check chose its gathers or loads */
        rd__checks_run(RD_CHECK_COUNT_STRAIGHT, RD_CHECK_COUNT_STRAIGHT, selftestName);
        /* the depth copied without its stencil (rd_depth_alone.c): small
           textures of its own, once a renderer (no SCENE size in it) */
        rd__checks_run(RD_CHECK_DEPTH_ALONE, RD_CHECK_DEPTH_ALONE, selftestName);
        /* the table's last checks, in its order, to its end (every check
           appended there runs here; the last step's dead depth was in the
           table but outside every range, so it was never run and its unit
           stayed held): the motion blur's inside by its table
           (rd_mblur_axis.c: after fx_mblur_ps's and the straight-line
           entries' checks, at SCENE's own size where it and DISPLAY are
           made), the last step without SCENE's dead depth (rd_tail_depth.c),
           the early twins of the entries with a discard (rd_vu_early.c:
           after the lean and premultiplied entries' own checks, on SCENE),
           the glow's rows over the lamps' rows alone (rd_glow_band.c: after
           the rows pass's own entries' check, textures of its own) */
        rd__checks_run(RD_CHECK_MBLUR_AXIS, (RdCheckId)(RD_CHECK_COUNT - 1), selftestName);
        /* what the window does after them is not the last test's */
        selftestName("the start after the self-tests");
        /* the checks' sizes, times and turns (rd_start_checks.h) */
        rd__checks_round_end("the start");
    }
    return ok;
}

/* what a display change left for the checks, until they ran
 * (rd__scene_checks_end): SCENE's new size, its new sample count, DISPLAY's
 * new size alone */
static struct {
    bool scene, aa, display;
} s_due;

void rd__scene_aa_note(void)
{
    if (!g_rd.hasDevice || !s_st.armed || s_st.running) {
        return;
    }
    const uint32_t n = rd_aa_samples(rd__aa_requested());
    if (n == s_st.samples) {
        return;
    }
    if (n <= 1u) {
        /* no MSAA asked for: nothing to read multisampled; the path in force
           stays, but a local read the MSAA run could not measure (its
           fallback drew) is measured now, before the fog draws through it */
        g_rd.msaaBlocked = false;
        s_st.samples = n;
        s_due.aa = s_st.localMsaa && rd__fog_local_offered();
        return;
    }
    s_due.aa = true; /* the depth path, then the shadow count in the epoch at this count */
}

/* The checks run again at a new SCENE size, in the table's order
 * (rd_start_checks.h), each through rd__checks_run but the fog's depth path
 * and the count under MSAA, bracketed here.  A check is here when its
 * verdict holds at the SCENE size and scale it drew at and no other: a
 * case at SCENE's own size or scale ("own"), a fit or a window chosen by
 * the steps, a table, or a gate measured within a level.  The rest of the
 * table keeps the start's verdict: exact by construction at any scale, a
 * property of the device, or off in a release (tools/check_scene_rerun.py
 * holds every check that draws at SCENE's size to this list or to its
 * reasons; the first render review's L2).  Where DISPLAY's size alone is new
 * (its rows), the ones that draw at it too run: rd_check_state.c's table.
 *   SHADOW          the count's one draw at the new size and scale
 *   PASTE .. MASK   the glow's paste, the reduction, the motion blur's entry,
 *                   the softening fold's gate, the constant fold, the mask:
 *                   each a case at SCENE's own size
 *   MBLUR_FORMS     its forms' filter precision, measured ("own")
 *   MBG             the motion blur's gathers ("own")
 *   FOG, MSAA       the depth path, the count in the MSAA epoch
 *   AA0_PAIRS/QUADS the softening's AA0 within a level at SCENE's scale
 *   FOG_FILL ..     the fill in the fog's pass, the fog's one case
 *   COUNT_STRAIGHT  the count's window at the new scale
 *   MBLUR_AXIS      the motion blur's table at SCENE's own size
 *   TAIL_DEPTH      the last step's dead depth at SCENE's own size
 *   GLOW_BOX        the glow's two passes at SCENE's own scale
 *   VOLUME_BOUNDS   the volumes' depth bounds at SCENE's scale (the snap)
 *   VOLUME_PAIRS    the volumes' shared side quads at SCENE's scale (the snap)
 *   FOG_ZTEST       the fog's Z test by the depth test at SCENE's own size and scale (after
 *                   FOG_STRAIGHT, of whose entry it is a form)
 *   AURA_LOCAL      the aura's paste's own entry on the local read at SCENE's scale
 * The start's own round is at play's size wherever the window knows the
 * game's first frame before it makes the renderer (the platform's
 * window_start_frame: the display options' width, the boot's video mode's
 * height), so the game's first step finds SCENE at the size they ran at and
 * runs none again (the line below says so); a size that changes in play (a
 * resolution, an aspect, the window, the 50/60 Hz mode) runs them as before. */
static const RdCheckId kSceneRerun[] = {
    RD_CHECK_SHADOW,       RD_CHECK_PASTE,      RD_CHECK_REDUCE,       RD_CHECK_MBLUR_SPEC,
    RD_CHECK_SOFT_FOLD,    RD_CHECK_CONST,      RD_CHECK_MASK,         RD_CHECK_MBLUR_FORMS,
    RD_CHECK_MBG,          RD_CHECK_FOG,        RD_CHECK_MSAA_SHADOW,  RD_CHECK_AA0_PAIRS,
    RD_CHECK_AA0_QUADS,    RD_CHECK_FOG_FILL,   RD_CHECK_FOG_STRAIGHT, RD_CHECK_COUNT_STRAIGHT,
    RD_CHECK_MBLUR_AXIS,   RD_CHECK_TAIL_DEPTH, RD_CHECK_GLOW_BOX,     RD_CHECK_VOLUME_BOUNDS,
    RD_CHECK_VOLUME_PAIRS, RD_CHECK_FOG_ZTEST,  RD_CHECK_AURA_LOCAL,
};

static void rerunMark(int on); /* at the end */

void rd__scene_checks_note(void)
{
    if (!g_rd.hasDevice) {
        return;
    }
    const RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    if (!t || (t->w == s_st.w && t->h == s_st.h && t->tw == s_st.tw && t->th == s_st.th)) {
        s_due.display = (t && displayRemade() && s_st.armed) || s_due.display;
        if (t && s_st.armed && !s_due.display) {
            /* the targets made again at the size the checks ran at (the
               game's first frame where the window made the renderer at
               it, a save state's load): every verdict stands */
            rd__log("start-up checks: SCENE made again at %ux%u texels for %ux%u GS pixels, the "
                    "size they ran at: none runs again",
                    t->tw, t->th, t->w, t->h);
        }
        return;
    }
    s_st.w = t->w;
    s_st.h = t->h;
    s_st.tw = t->tw;
    s_st.th = t->th;
    (void)displayRemade();
    s_probe.armed = !probedAt(t->w, t->h, t->tw, t->th); /* read once a size: it copies and waits */
    s_due.scene = s_st.armed;
}

bool rd__scene_check_due(int id)
{
    if (!g_rd.hasDevice) {
        return false;
    }
    if (id == RD_CHECK_BLEND) {
        return rd__blend_scene_due(); /* the blend's own count of SCENE's size */
    }
    if (id == RD_CHECK_FOG && s_due.aa) {
        return true;
    }
    if (id == RD_CHECK_MSAA_SHADOW && s_due.aa && rd_aa_samples(rd__aa_requested()) > 1u) {
        return true;
    }
    for (size_t i = 0; s_due.scene && i < sizeof(kSceneRerun) / sizeof(kSceneRerun[0]); i++) {
        if ((int)kSceneRerun[i] == id) {
            return true;
        }
    }
    /* DISPLAY's rows, SCENE as it was: the checks that draw at its size */
    return s_due.display && rd__cs_row(id) && !rd__cs_carries(id, RD_CS_DISPLAY);
}

void rd__scene_check_run(int id)
{
    /* the depth path, the count in the MSAA epoch where it is asked for
       (rd_msaa_shadow.c) and the blend's bracketed by their callers, the
       rest from the table */
    rerunMark(1); /* no start-up screen pulse inside these (rd__start_pulse_nested) */
    if (id == RD_CHECK_BLEND) {
        rd__blend_scene_remade();
    } else if (id == RD_CHECK_FOG) {
        rd__check_begin(RD_CHECK_FOG);
        rd__kept_begin(RD_CHECK_FOG);
        const bool ok = runSelftest();
        rd__checks_kept_note(rd__kept_end(RD_CHECK_FOG, ok));
        rd__check_end(RD_CHECK_FOG);
    } else if (id == RD_CHECK_MSAA_SHADOW) {
        rd__check_begin(RD_CHECK_MSAA_SHADOW);
        rd__kept_begin(RD_CHECK_MSAA_SHADOW);
        const bool ok = rd__msaa_shadow_selftest(rd_aa_samples(rd__aa_requested()));
        rd__checks_kept_note(rd__kept_end(RD_CHECK_MSAA_SHADOW, ok));
        rd__check_end(RD_CHECK_MSAA_SHADOW);
    } else {
        rd__checks_run((RdCheckId)id, (RdCheckId)id, NULL);
    }
    rerunMark(0);
}

bool rd__scene_checks_end(void)
{
    const bool scene = s_due.scene, aa = s_due.aa, display = s_due.display;
    char why[64];
    s_due.scene = s_due.aa = s_due.display = false;
    if (scene) {
        snprintf(why, sizeof(why), "a new SCENE size, %ux%u texels", s_st.tw, s_st.th);
    } else if (aa) {
        snprintf(why, sizeof(why), "a new sample count, %u", s_st.samples);
    } else if (display) {
        snprintf(why, sizeof(why), "a new DISPLAY size");
    } else {
        return false;
    }
    rd__checks_round_end(why);
    return true;
}

void rd__fog_scene_remade(void)
{
    rd__scene_checks_note();
    for (int i = 0; i < RD_CHECK_COUNT; i++) {
        if (rd__scene_check_due(i) &&
            !(rd__check_waits((RdCheckId)i) && rd__checks_above1x_waiting() > 0u)) {
            rd__scene_check_run(i);
        }
    }
    if (!rd__scene_checks_end()) {
        rd__checks_round_end("a new SCENE size"); /* the blend's alone, when it ran */
    }
}

void rd__fog_path_shutdown(void)
{
    rd__blend_selftest_shutdown();
    rd__fog_buffer_free();
    probeFree();
    edgeFree();
    if (s_stRead.tex.id) {
        rhi_destroy_texture(s_stRead.tex);
    }
    s_stRead.tex = (RhiTexture){0};
    __atomic_store_n(&s_probe.pending, false, __ATOMIC_RELAXED);
    s_probed.n = 0;
    s_st.armed = false;
    s_due.scene = s_due.aa = s_due.display = false;
}

/* the window's start-up screen between two self-tests (rd.h
   rd_set_start_pulse_fn; rd_start_checks.h rd__start_pulse) */
static void (*s_pulseFn)(const char *next);

void rd_set_start_pulse_fn(void (*fn)(const char *next))
{
    s_pulseFn = fn;
}

void rd__start_pulse(const char *next)
{
    if (s_pulseFn != NULL && rd__checks_idle()) {
        s_pulseFn(next);
    }
}

/* a SCENE-size rerun in progress (rd__fog_scene_remade): no pulse */
static int s_rerun;

static void rerunMark(int on)
{
    s_rerun = on;
}

void rd__start_pulse_nested(const char *next)
{
    if (s_pulseFn != NULL && !s_rerun) {
        s_pulseFn(next);
    }
}
