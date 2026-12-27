/* rd_profile.c: the device profile (rd_internal.h RdProfile;
 * docs/port/RENDER.md "The device profile").
 *
 * One renderer, one table: after rd__gpu_init the profile is decided once
 * from the device table's choices for this device (the class, its tile
 * columns, the blur fold: port/rhi/rhi_device_table.c, rd_device_rows.h,
 * docs/port/DEVICE_TABLE.md) and RhiLimits' capabilities (localRead,
 * uintView, the stencil view), and every vendor-dependent choice in the
 * renderer reads a flag of it or a choice of the table; no file of the
 * renderer branches on a vendor.  The device classes and their defaults:
 *
 *   flag          desktop  D3D12   Adreno    Adreno   Mali  PowerVR  Apple /
 *                 Vulkan           Qualcomm  Turnip                  MoltenVK
 *   blend         fixed-function on every class; [dev] blend opts into an
 *                 exact mode (rd_dst_read.c)
 *   fogLocal      on (1)   off     on where the device has local read (2)
 *   dateStencil   on (1)   off     on where the device has local read
 *   storePlan     on on every class: a pass after its depth's last touch in
 *                 the replay neither loads nor stores the depth and its
 *                 stencil (rd_store_plan.c, docs/port/WORK_BUFFERS.md "The
 *                 store plan"); D3D12, D3D11 and OpenGL keep the contents
 *                 either way.  [dev] store_plan = false keeps every load and
 *                 store; ICO_RD_STORE_PLAN=all (tests) drops every depth
 *                 store (storeAll)
 *   blurFold      on       on      on        on       off   on       on
 *   glowFold      on       on      off       off      off   off      off
 *                 (the glow's mask computed inside its reduction,
 *                 rd_glow_fold.c: on the immediate-mode classes, D3D11 and
 *                 OpenGL too, off on every tile-based one, another tiler
 *                 too; [dev] glow_fold = true|false, ICO_RD_GLOW_FOLD=1|0,
 *                 over it.  The fold leaves out a full-frame pass, which on
 *                 a tile-based GPU costs little (its tiles stay on the chip
 *                 until their store), and runs the mask's arithmetic and
 *                 its four reads of SCENE at every tap of the reduction's
 *                 box, about 70 a WORK0 texel at the phone's 2364 x 1080:
 *                 the PowerVR phone's folded reduction measured 8 ms more
 *                 a glow picture than the mask's pass and the plain
 *                 reduction together, v0.10.1 to v0.10.2-rc4)
 *   robust access off: the Vulkan backend's default (vk_device.c;
 *                 gpu_robust = true turns it on); D3D12 and D3D11 their
 *                 own bounds; OpenGL the backend's RhiLimits.robustText
 *   localRead     what the device offers (RhiLimits.localRead; none on
 *                 D3D12, D3D11 and OpenGL)
 *   uintViewWork  on       on      off       off      off   off      off
 *   uintViewScene on       on      off       off      off   off      off
 *                 (both only where the backend has the view,
 *                 RhiLimits.uintView)
 *   carefulSet    false here (the start-up set's careful policy is
 *                 RdPipelineSetPolicy's, rd_pipeline.c)
 *   alphaPlan     on on every class (rd_alpha_plan.c)
 *   fxPlan        on on every class (rd_fx_plan.c)
 *   fxDstLocal    on (1)   off     on where the device has local read
 *                 (fx_local_ps, rd_fx_plan.c)
 *   vuPlanesFrac  on on every class: the VU pixel side without the planes
 *                 at a fractional scale (rd_pixel_plan.c)
 *   auraBox       on on the tile-based classes (Adreno, Mali, PowerVR,
 *                 Apple, another tiler), off on desktop Vulkan, D3D12,
 *                 D3D11 and OpenGL: the aura's read of SCENE into FEED128
 *                 above 1x in two passes, the same bytes (rd_aura_box.c;
 *                 [dev] aura_box = auto|on|off, read there; the start line
 *                 ends "; aura box: two passes" or "; aura box: one pass")
 *   auraBand      on on every class: the aura's paste split
 *                 (rd_aura_paste.c) where there is no local read, its band
 *                 through a copy of the band's rows; its start-up check
 *                 turns it off on a wrong texel (rd_aura_band.c; no key)
 *   presentScene  on where a row of the device table sets PRESENT_SCENE
 *                 (none does: rhi_device_table.c says why), off on the
 *                 others: the present from SCENE by default
 *                 (rd_present_scene.c; within 2 levels of the reduction's
 *                 picture; no key)
 *   compTwoPass   on on the Mali class (the device table's COMP_TWO_PASS,
 *                 row mali), off on the others: the shadow composites and
 *                 levels by their own entry through the two-pass blend
 *                 (rd_comp_spec.c, behind its start-up self-test; no key)
 *   passArea      on on the tile-based classes, off on desktop Vulkan,
 *                 D3D12, D3D11 and OpenGL: a pass on a target with a depth
 *                 whose draws are all 2D and known before it begins gets a
 *                 render area of the tiles they touch (rd_pass_area.c;
 *                 [dev] pass_area = auto|on|off, read there; the start
 *                 line ends "; pass area: on" or "; pass area: off")
 *   passCut       on on the tile-based classes, off on the others: a
 *                 pending clear carried into the next pass, a clear
 *                 nothing reads not drawn, the depth store of the pass
 *                 holding its last touch dropped (rd_pass_cut.c; [dev]
 *                 clear_carry, clear_skip, last_store = auto|on|off, read
 *                 there, each with its start line)
 *   shadowMerge   on on the tile-based classes, off on the others: the
 *                 shadow volumes drawn in the scene's open pass, not a pass
 *                 of their own that loads and stores the scene's depth
 *                 (rd_shadow_merge.c; ICO_RD_SHADOW_MERGE=0|1, the tests')
 *   sheetBake2x   on on the tile-based classes, off on the others: menu
 *                 text pages baked on the CPU at scale 2 (rd_tex.c
 *                 rd__sheet_bake_scale; issue 126)
 *   crackFill     on on every class (the crack filler above 1x,
 *                 rd_crack_fill.c: on the local read's path it draws in
 *                 the pass the fog then keeps, so a tile-based GPU pays
 *                 its copies and one pass; [dev] crack_fill = true or
 *                 false sets it, read there, and the filler's own line
 *                 says which)
 *   shadowOne     on on every class whose backend reads a depth-stencil's
 *                 stencil through a view (RhiLimits.stencilView, with
 *                 depthSampled): the shadow count resolved in one draw
 *                 (rd_replay.c shadowCountOne), else the seven
 *                 stencil-tested draws and the box reduction; its
 *                 self-test (rd_shadow_selftest.c) compares the two
 *   shadowBspline off on every class: the shadow composites above 1x take
 *                 one bilinear tap, as at 1x; [dev] shadow_bspline = true
 *                 the cubic B-spline (rd_fx_plan.c rd__sprite_above1x)
 *
 * (1) The desktop's local reads: on where the device has local
 * read (VK_KHR_dynamic_rendering_local_read or Vulkan 1.4's) and the
 * renderer runs with a window (the game), guarded by the cost probe
 * (rd_local_probe.c), which runs once after the self-tests and turns the
 * three off where the local reads draw slower than the snapshots
 * ("(probe)").  The worry it answers: a readable attachment sits in the
 * local-read layout for the whole scene pass, which may cost an
 * immediate-mode GPU's colour and depth compression.  A headless run (the
 * replay tool, the tests: no window) keeps the snapshots unless
 * ICO_RD_LOCAL_PROBE is set: 1 the game's default and its probe (where the
 * self-tests run), 0 the local reads without the probe.  Where the device
 * has no local read the three stay off.
 *
 * (2) Not where the local read is the Vulkan VkRenderPass path's subpass
 * read (RhiLimits.localReadSubpass: a device without dynamic rendering,
 * port/rhi/vk/vk_renderpass.c), which reads the colour of a pass with a
 * depth target and nothing else: DATE's stencil setup is its one user;
 * fogLocal and fxDstLocal stay off there (their [dev] keys too, with a
 * line), and the profile's words say "local read yes (the subpass read:
 * a pass's colour with a depth target)".  DATE's self-test
 * (rd_date_selftest.c) decides it on the device as everywhere.
 *
 * The OpenGL and D3D11 classes take the desktop column whatever the
 * vendor (neither backend reports a tiler: gl_device.c, d3d11_device.c);
 * what differs from desktop Vulkan comes from their limits, not the class:
 * no UINT view on D3D11 (uintView false: both uint views off), the VU
 * vertex pre-pass on on both (colorBytesPerPixel 0, rd_replay_vu.c
 * rd__vu_prepass_init; on D3D11 its record copies are a compute shader,
 * d3d11_cmd.c, since v0.10.0), no local read on either
 * (docs/port/BACKENDS.md), so none of the local reads.
 *
 * The Mali row keeps the blur fold off: the G52 is bound by its ALU, which
 * the fold does not spare.  A tile-based GPU of another vendor (Samsung,
 * Broadcom, any Android GPU RhiLimits.tiler counts) takes the PowerVR row.
 * A flag is only a decision: its mechanism reads it where it lives (the
 * fog's local path, DATE through the stencil bit, the store plan, the
 * folded blur, the UINT views), and a flag whose mechanism is not in the
 * renderer changes nothing.
 *
 * The [dev] keys override one flag at a time, through the environment the
 * host exports (port/platform/host_config.c): ICO_RD_FOG_PATH=local
 * (fogLocal on; inplace, copy or buffer: off), ICO_RD_DATE_PATH=stencil|
 * snapshot, ICO_RD_STORE_PLAN=1|0|all, ICO_RD_BLUR_FOLD=1|0, ICO_RD_GLOW_FOLD=1|0, ICO_RD_UINT_VIEW=
 * 1|work|0 (both views, the work buffers' only, none), ICO_RD_ALPHA_PLAN=
 * 1|0, ICO_RD_FX_PLAN=1|0, ICO_RD_FX_DST_LOCAL=1|0, ICO_RD_VU_PLANES=1|0,
 * ICO_RD_SHADOW_ONE=1|0 (1 asks for the one draw, held to the view),
 * ICO_RD_SHADOW_BSPLINE=1|0.  A flag a [dev] key
 * set carries "([dev])" in the lines; one the device cannot do stays off
 * and gets a line of its own.  A self-test that finds its mechanism wrong
 * turns the flag off (rd__profile_self_test_off: "(self-test)"); the
 * desktop's probe turns the local reads off where they are slower
 * (rd__profile_probe_off: "(probe)").  A [dev] key that sets any of the
 * three local-read flags on the desktop class leaves the probe out.
 *
 *   rd: profile: tile-based GPU (Imagination, Vulkan): blend fixed-function;
 *     fog local on; DATE stencil; depth stores planned; blur fold on; glow
 *     fold off; robust access off (the default; gpu_robust = true turns it
 *     on); local read yes; uint views off; alpha plan on; fx plan on; fx
 *     local read on;
 *     VU planes whole scales only; shadow count one draw; shadow edges:
 *     bilinear; pipelines the start-up set
 *
 * and the summary's words (rd__profile_text, after the blend's):
 *   tile-based GPU (Imagination, Vulkan): fog local on, DATE stencil, depth
 *   stores planned, blur fold on, glow fold off, local read yes, uint views off, alpha
 *   plan on, fx plan on, fx local on, VU planes whole scales only, shadow
 *   count one draw, shadow edges: bilinear
 *
 * On the desktop class with local read both end with the desktop's local
 * reads ("; desktop local read on (the probe follows the self-tests)" in
 * the start line, ", desktop local read kept (probe 0.412 vs 0.530 ms)" in
 * the summary once the probe ran; rd_local_probe.c lists the words).
 */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rd_internal.h"
#include "rd_vis.h"
#include "rhi_driver_version.h" /* rhi_mesa_version_text */
#include "rd_vu_skin_check.h"
#include "rd_stencil_selftest.h" /* rd__profile_powervr */
#include "rd_shadow_tile.h"      /* rd__profile_tile_class */
#include "rd_subpass_probe.h"    /* rd__subpass_probe_begin */
#include "rd_device_rows.h"      /* rd__device_value */

/* the device classes of the table */
typedef enum ProfileClass {
    PC_DESKTOP,
    PC_D3D12,
    PC_OPENGL, /* the desktop column on the OpenGL backend */
    PC_D3D11,  /* the desktop column on the D3D11 backend */
    PC_ADRENO_QUALCOMM,
    PC_ADRENO_TURNIP,
    PC_MALI,
    PC_POWERVR,
    PC_APPLE,
    PC_TILER, /* another tile-based GPU: the PowerVR row */
} ProfileClass;

#define VENDOR_AMD 0x1002u
#define VENDOR_NVIDIA 0x10DEu
#define VENDOR_INTEL 0x8086u
#define VENDOR_QUALCOMM 0x5143u
#define VENDOR_ARM 0x13B5u
#define VENDOR_IMAGINATION 0x1010u
#define VENDOR_APPLE 0x106Bu
#define VENDOR_SAMSUNG 0x144Du
#define VENDOR_BROADCOM 0x14E4u
#define VENDOR_MESA 0x10005u /* VK_VENDOR_ID_MESA: lavapipe */
#define VENDOR_MICROSOFT 0x1414u

/* NULL for 0 (unknown: the D3D12 backend; OpenGL when the GL_VENDOR and
 * GL_RENDERER strings name none of AMD, NVIDIA or Intel, as llvmpipe) */
static const char *vendorName(uint32_t v, char *buf, size_t n)
{
    switch (v) {
    case VENDOR_AMD:
        return "AMD";
    case VENDOR_NVIDIA:
        return "NVIDIA";
    case VENDOR_INTEL:
        return "Intel";
    case VENDOR_QUALCOMM:
        return "Qualcomm";
    case VENDOR_ARM:
        return "Arm";
    case VENDOR_IMAGINATION:
        return "Imagination";
    case VENDOR_APPLE:
        return "Apple";
    case VENDOR_SAMSUNG:
        return "Samsung";
    case VENDOR_BROADCOM:
        return "Broadcom";
    case VENDOR_MESA:
        return "Mesa";
    case VENDOR_MICROSOFT:
        return "Microsoft";
    case 0:
        return NULL;
    default:
        snprintf(buf, n, "vendor 0x%04x", (unsigned)v);
        return buf;
    }
}

void rd__turnip_note(const RhiLimits *lim, char *out, size_t n)
{
    char mesa[32];
    if (n == 0) {
        return;
    }
    out[0] = '\0';
    if (!rd__driver_is_turnip(lim)) {
        return;
    }
    snprintf(out, n, "; turnip: %s",
             lim->mesa.known ? rhi_mesa_version_text(&lim->mesa, mesa, sizeof mesa)
                             : "Mesa version not named by the driver");
}

/* the class: the device table's PROFILE_CLASS (port/rhi/rhi_device_table.c:
 * by backend D3D12, OpenGL, D3D11; on Vulkan the rows adreno (Qualcomm's
 * vendor id, not through MoltenVK; turnip-adreno over it where the driver
 * is Turnip, rd__driver_is_turnip), moltenvk, mali, powervr, and
 * other-tiler (RhiLimits.tiler: another tile-based GPU), else desktop) */
_Static_assert((int)PC_DESKTOP == RHI_DT_CLASS_DESKTOP && (int)PC_D3D12 == RHI_DT_CLASS_D3D12 &&
                   (int)PC_OPENGL == RHI_DT_CLASS_OPENGL && (int)PC_D3D11 == RHI_DT_CLASS_D3D11 &&
                   (int)PC_ADRENO_QUALCOMM == RHI_DT_CLASS_ADRENO_QUALCOMM &&
                   (int)PC_ADRENO_TURNIP == RHI_DT_CLASS_ADRENO_TURNIP &&
                   (int)PC_MALI == RHI_DT_CLASS_MALI && (int)PC_POWERVR == RHI_DT_CLASS_POWERVR &&
                   (int)PC_APPLE == RHI_DT_CLASS_APPLE && (int)PC_TILER == RHI_DT_CLASS_TILER,
               "ProfileClass is the table's PROFILE_CLASS");
_Static_assert((int)RHI_BACKEND_VULKAN == RHI_DT_VULKAN && (int)RHI_BACKEND_D3D12 == RHI_DT_D3D12 &&
                   (int)RHI_BACKEND_OPENGL == RHI_DT_OPENGL &&
                   (int)RHI_BACKEND_D3D11 == RHI_DT_D3D11 &&
                   (int)RHI_BACKEND_OPENGL_ES == RHI_DT_OPENGL_ES,
               "RhiBackendKind is the table's backend");

int32_t rd__device_value(RhiDeviceChoice choice)
{
    /* the backend zeroes its limits at rhi_init and at rhi_shutdown and fills
       them after the table's evaluation (vk_device.c vkr_pick_device,
       gl_device.c, d3d11_device.c, d3d12_device.c): a device's limits have
       a render target size */
    const RhiLimits *lim = rhi_limits();
    return rd_device_rows_value(rhi_device_table_current(), (int)rhi_backend(),
                                lim != NULL && lim->maxRenderTargetSize != 0u, choice);
}

static ProfileClass classOf(void)
{
    return (ProfileClass)rd__device_value(RHI_DC_PROFILE_CLASS);
}

bool rd__profile_adreno(void)
{
    return rd_device_rows_adreno(classOf());
}

/* rd_stencil_selftest.h: classOf's PowerVR class (Imagination's vendor id on
 * Vulkan, not through MoltenVK); another tiler that takes its row is not it */
bool rd__profile_powervr(void)
{
    return classOf() == PC_POWERVR;
}

/* rd_shadow_tile.h: 1 the PowerVR class, 2 a desktop class, 0 any other
 * (the table's TILE_CLASS) */
int rd__profile_tile_class(void)
{
    return (int)rd__device_value(RHI_DC_TILE_CLASS);
}

/* ICO_<name>: -1 unset, else 1 for 1/true/on/yes, 0 for anything else */
static int envBool(const char *name)
{
    const char *e = getenv(name);
    if (!e || !e[0]) {
        return -1;
    }
    return strcmp(e, "1") == 0 || strcmp(e, "true") == 0 || strcmp(e, "on") == 0 ||
           strcmp(e, "yes") == 0;
}

/* " ([dev])", " (self-test)" or "" after a flag of bits */
static const char *mark(const RdProfile *p, unsigned bits)
{
    if (p->selfTestOff & bits) {
        return " (self-test)";
    }
    if (p->probeOff & bits) {
        return " (probe)";
    }
    return (p->devSet & bits) ? " ([dev])" : "";
}

#define UINT_BITS ((unsigned)RD_PROFILE_UINT_WORK | (unsigned)RD_PROFILE_UINT_SCENE)

static const char *uintWords(const RdProfile *p)
{
    return p->uintViewWork && p->uintViewScene ? "work and scene"
           : p->uintViewWork                   ? "work"
           : p->uintViewScene                  ? "scene"
                                               : "off";
}

/* the VU planes' words: vuPlanesFrac drops them at a fractional scale */
static const char *planesWords(const RdProfile *p)
{
    return p->vuPlanesFrac ? "whole scales only" : "every scale";
}

/* the shadow count's words: "one draw" or "seven draws" */
static const char *shadowWords(const RdProfile *p)
{
    return p->shadowOne ? "one draw" : "seven draws";
}

/* the depth stores' words: "planned", "kept" or "all dropped (test)" */
static const char *storeWords(const RdProfile *p)
{
    return !p->storePlan ? "kept" : p->storeAll ? "all dropped (test)" : "planned";
}

/* the shadow composites' kernel above 1x: "bilinear" or "b-spline" */
static const char *edgeWords(const RdProfile *p)
{
    return p->shadowBspline ? "b-spline" : "bilinear";
}

/* the summary's words, as in force */
static void makeText(RdProfile *p)
{
    snprintf(p->text, sizeof p->text,
             "%s: fog local %s%s, DATE %s%s, depth stores %s%s, blur fold %s%s, glow fold %s%s, "
             "local read %s, "
             "uint views %s%s, alpha plan %s%s, fx plan %s%s, fx local %s%s, VU planes %s%s, "
             "shadow count %s%s, shadow edges: %s%s%s%s%s",
             p->cls, p->fogLocal ? "on" : "off", mark(p, RD_PROFILE_FOG_LOCAL),
             p->dateStencil ? "stencil" : "snapshot", mark(p, RD_PROFILE_DATE_STENCIL),
             storeWords(p), mark(p, RD_PROFILE_STORE_PLAN), p->blurFold ? "on" : "off",
             mark(p, RD_PROFILE_BLUR_FOLD), p->glowFold ? "on" : "off",
             mark(p, RD_PROFILE_GLOW_FOLD), p->localRead ? "yes" : "no", uintWords(p),
             mark(p, UINT_BITS), p->alphaPlan ? "on" : "off", mark(p, RD_PROFILE_ALPHA_PLAN),
             p->fxPlan ? "on" : "off", mark(p, RD_PROFILE_FX_PLAN), p->fxDstLocal ? "on" : "off",
             mark(p, RD_PROFILE_FX_DST_LOCAL), planesWords(p), mark(p, RD_PROFILE_VU_PLANES),
             shadowWords(p), mark(p, RD_PROFILE_SHADOW_ONE), edgeWords(p),
             mark(p, RD_PROFILE_SHADOW_BSPLINE), p->localWords[0] ? ", desktop local read " : "",
             p->localWords,
             rd__vis_profile_default()
                 ? ", cull frustum (the profile: the occlusion test costs more on this chip's CPU "
                   "than it saves)"
                 : "");
    /* the Vulkan backend's barrier scopes and submission wait (rhi.h
       RhiLimits.barrierWords, rhi_tile_rule.h; issues 179 and 211): the
       summary says which of v0.11.2's and v0.11.3's this start ran */
    const RhiLimits *lim = rhi_limits();
    if (lim != NULL && lim->barrierWords != NULL && lim->waitWords != NULL) {
        const size_t n = strlen(p->text);
        snprintf(p->text + n, sizeof p->text - n, ", barriers %s, submission wait %s",
                 lim->barrierWords, lim->waitWords);
    }
}

void rd__profile_init(void)
{
    RdProfile *p = &g_rd.profile;
    const RhiLimits *lim = rhi_limits();
    memset(p, 0, sizeof(*p));
    const ProfileClass c = classOf();
    if (rhi_backend() == RHI_BACKEND_OPENGL_ES) {
        /* the device table's PROFILE_CLASS default (rhi_device_table.c) */
        rd__log("profile: OpenGL ES takes %s",
                c == PC_OPENGL ? "the OpenGL column of the device table (not a tile-based vendor)"
                               : "the tile-based class of the device table (a tile-based "
                                 "vendor's GPU: the tile-vendors row)");
    }
    /* D3D12 and D3D11: no local read in the API ("n/a") and the API's own
     * bounds on buffer access (both report robustText NULL) */
    const bool d3d = c == PC_D3D12 || c == PC_D3D11;
    /* the table's TILE_COLUMNS: a class not desktop, D3D12, OpenGL or D3D11
       (the row tile-classes) */
    const bool tile = rd__device_value(RHI_DC_TILE_COLUMNS) != 0;
    p->tiler = rd__device_value(RHI_DC_TILER) != 0; /* RhiLimits.tiler */
    p->localRead = lim->localRead;
    /* the desktop's local reads (the file comment's (1)): with a window, or
       as ICO_RD_LOCAL_PROBE asks in a headless run */
    const bool desk = c == PC_DESKTOP && p->localRead;
    const int probeEnv = envBool("ICO_RD_LOCAL_PROBE");
    p->desktopLocal = desk && (g_rd.windowed || probeEnv >= 0);
    p->localProbe = p->desktopLocal && probeEnv != 0;
    const bool local = (tile || p->desktopLocal) && p->localRead;
    /* the Vulkan VkRenderPass path's subpass read (RhiLimits
     * .localReadSubpass, port/rhi/vk/vk_renderpass.c): the colour of a pass
     * with a depth target only, so DATE's stencil setup alone (its draws
     * always have the scene's depth bound: rd_replay.c dateStencilFor).
     * The fog reads the depth (and its shader's input attachment has no
     * index, which only dynamic rendering's read maps: fog_lut.hlsl), the
     * fx plan's reads land in the scene's colour-only passes (the post
     * effects', the crack fill's paste): both stay on their snapshots */
    const bool subpass = lim->localReadSubpass;

    /* the table (the file comment) */
    p->fogLocal = local && !subpass;
    p->dateStencil = local;
    p->storePlan = true; /* rd_store_plan.c; nothing changes where the device keeps the contents */
    p->blurFold = !rd__device_value(RHI_DC_BLUR_FOLD_OFF); /* the row mali */
    /* the glow's mask in its reduction on the immediate-mode classes only
     * (the table's glowFold row; rd_glow_fold.c reads it) */
    p->glowFold = !tile;
    p->uintViewWork = !tile && lim->uintView;
    p->uintViewScene = !tile && lim->uintView;
    p->carefulSet = false;
    p->alphaPlan = true;
    p->fxPlan = true;
    p->fxDstLocal = local && !subpass;
    p->vuPlanesFrac = true;
    p->crackFill = true; /* rd_crack_fill.c reads ICO_RD_CRACK_FILL over it */
    const bool stencilView = lim->stencilView && lim->depthSampled;
    p->shadowOne = stencilView;
    p->shadowBspline = false; /* one bilinear tap above 1x (rd__sprite_above1x) */
    /* the aura's read in two passes on the tile-based classes, where its
     * one long loop a texel was measured (rd_aura_box.c reads
     * ICO_RD_AURA_BOX over it) */
    p->auraBox = tile;
    /* the aura's paste split by the band's snapshot where there is no
     * local read (the whole paste's shading was 3.86 ms of the Mali-G52's
     * 42.4 a picture, issue 179, and 2.7 to 3.4 ms of a desktop OpenGL
     * GPU's 11 to 16 in the model viewer, issue 270; rd_aura_paste.c), behind
     * its start-up check (rd_aura_band.c) */
    p->auraBand = true;
    /* the shadow composites' own entry through the two-pass blend where the
     * table's class row takes it (the Mali class: rd_comp_spec.c, behind
     * its start-up self-test; issue 179: list 3's composites through
     * sprite_ps_nodual were 7.15 ms of the Mali-G52's 42.4 a picture) */
    p->compTwoPass = rd__device_value(RHI_DC_COMP_TWO_PASS) != 0;
    /* the present from SCENE where a row of the table takes it (none
     * does: the right side flashed on the owner's Pixel with it on in
     * release candidate 25; the PowerVR phone's bench: about 0.9 ms a
     * picture where it applies) */
    p->presentScene = rd__device_value(RHI_DC_PRESENT_SCENE) != 0;
    /* the pass area on the tile-based classes, where a pass loads and
     * stores its target's tiles (rd_pass_area.c reads ICO_RD_PASS_AREA
     * over it) */
    p->passArea = tile;
    /* the passes cut on the tile-based classes, where a pass's loads and
     * stores cost most (rd_pass_cut.c reads ICO_RD_CLEAR_CARRY,
     * ICO_RD_CLEAR_SKIP and ICO_RD_LAST_STORE over it) */
    p->passCut = tile;
    /* the shadow volumes in the scene's open pass on the tile-based
     * classes, where their own pass loaded and stored the scene's depth
     * (rd_shadow_merge.c reads ICO_RD_SHADOW_MERGE over it, the tests') */
    p->shadowMerge = tile;
    /* scale 2 menu text baked on the tile-based classes only (rd_tex.c
     * rd__sheet_bake_scale; issue 126: on the others the bake's upload held
     * a picture back) */
    p->sheetBake2x = tile;

    /* the [dev] keys, through the host's environment */
    const char *notHere = NULL; /* a [dev] key asked for what the device lacks */
    const char *fog = getenv("ICO_RD_FOG_PATH");
    if (fog && strcmp(fog, "local") == 0) {
        p->fogLocal = p->localRead && !subpass;
        p->devSet |= RD_PROFILE_FOG_LOCAL;
        notHere = !p->localRead ? "[dev] fog_path = local (no local read)"
                  : subpass     ? "[dev] fog_path = local (the subpass read reads no depth)"
                                : notHere;
    } else if (fog && (strcmp(fog, "inplace") == 0 || strcmp(fog, "copy") == 0 ||
                       strcmp(fog, "buffer") == 0)) {
        p->fogLocal = false;
        p->devSet |= RD_PROFILE_FOG_LOCAL;
    }
    const char *date = getenv("ICO_RD_DATE_PATH");
    if (date && strcmp(date, "stencil") == 0) {
        p->dateStencil = p->localRead;
        p->devSet |= RD_PROFILE_DATE_STENCIL;
        notHere = p->localRead ? notHere : "[dev] date_path = stencil (no local read)";
    } else if (date && strcmp(date, "snapshot") == 0) {
        p->dateStencil = false;
        p->devSet |= RD_PROFILE_DATE_STENCIL;
    }
    const int store = envBool("ICO_RD_STORE_PLAN");
    const char *storeEnv = getenv("ICO_RD_STORE_PLAN");
    if (storeEnv && strcmp(storeEnv, "all") == 0) {
        /* the tests' wrong plan: every depth store dropped (rd_store_plan_ab) */
        p->storePlan = p->storeAll = true;
        p->devSet |= RD_PROFILE_STORE_PLAN;
    } else if (store >= 0) {
        p->storePlan = store == 1;
        p->devSet |= RD_PROFILE_STORE_PLAN;
    }
    const int fold = envBool("ICO_RD_BLUR_FOLD");
    if (fold >= 0) {
        p->blurFold = fold == 1;
        p->devSet |= RD_PROFILE_BLUR_FOLD;
    }
    /* [dev] glow_fold: rd_glow_fold.c rd__glow_fold_on reads the key
       itself as well (it forces the fold on even without an output, the
       A/B); here for the lines' "([dev])" */
    const int glow = envBool("ICO_RD_GLOW_FOLD");
    if (glow >= 0) {
        p->glowFold = glow == 1;
        p->devSet |= RD_PROFILE_GLOW_FOLD;
    }
    const char *uv = getenv("ICO_RD_UINT_VIEW");
    if (uv && uv[0]) {
        const bool work = strcmp(uv, "work") == 0;
        const bool all = !work && envBool("ICO_RD_UINT_VIEW") == 1;
        p->uintViewWork = (work || all) && lim->uintView;
        p->uintViewScene = all && lim->uintView;
        p->devSet |= UINT_BITS;
        notHere = (work || all) && !lim->uintView ? "[dev] uint_view (no UINT view on this backend)"
                                                  : notHere;
    }
    const int alpha = envBool("ICO_RD_ALPHA_PLAN");
    if (alpha >= 0) {
        p->alphaPlan = alpha == 1;
        p->devSet |= RD_PROFILE_ALPHA_PLAN;
    }
    const int fx = envBool("ICO_RD_FX_PLAN");
    if (fx >= 0) {
        p->fxPlan = fx == 1;
        p->devSet |= RD_PROFILE_FX_PLAN;
    }
    const int fxLocal = envBool("ICO_RD_FX_DST_LOCAL");
    if (fxLocal >= 0) {
        p->fxDstLocal = fxLocal == 1 && p->localRead && !subpass;
        p->devSet |= RD_PROFILE_FX_DST_LOCAL;
        notHere = fxLocal == 1 && !p->localRead ? "[dev] fx_dst_local (no local read)"
                  : fxLocal == 1 && subpass
                      ? "[dev] fx_dst_local (the subpass read: no read in a colour-only pass)"
                      : notHere;
    }
    const int planes = envBool("ICO_RD_VU_PLANES");
    if (planes >= 0) {
        p->vuPlanesFrac = planes == 1;
        p->devSet |= RD_PROFILE_VU_PLANES;
    }
    const int shadow = envBool("ICO_RD_SHADOW_ONE");
    if (shadow >= 0) {
        p->shadowOne = shadow == 1 && stencilView;
        p->devSet |= RD_PROFILE_SHADOW_ONE;
        notHere = shadow == 1 && !stencilView ? "[dev] shadow_one (no stencil view on this backend)"
                                              : notHere;
    }
    const int bspline = envBool("ICO_RD_SHADOW_BSPLINE");
    if (bspline >= 0) {
        p->shadowBspline = bspline == 1;
        p->devSet |= RD_PROFILE_SHADOW_BSPLINE;
    }

    /* the desktop's local-read words before the probe (rd_local_probe.c
       sets them after it) */
    if (desk) {
        const bool any = p->fogLocal || p->dateStencil || p->fxDstLocal;
        if (p->devSet & RD_PROFILE_LOCAL_BITS) {
            p->localProbe = false; /* the [dev] keys decide: no probe */
            snprintf(p->localWords, sizeof p->localWords, "%s ([dev])", any ? "on" : "off");
        } else if (!p->desktopLocal) {
            snprintf(p->localWords, sizeof p->localWords,
                     "off (no window: the game's probe not run; ICO_RD_LOCAL_PROBE=1 asks for "
                     "it)");
        } else if (!p->localProbe) {
            snprintf(p->localWords, sizeof p->localWords, "on (not probed: ICO_RD_LOCAL_PROBE=0)");
        } else {
            snprintf(p->localWords, sizeof p->localWords, "on (the probe follows the self-tests)");
        }
    }

    /* the class's name: "tile-based GPU (Imagination, Vulkan)" */
    {
        char vbuf[24];
        const char *vendor = vendorName(lim->vendorId, vbuf, sizeof vbuf);
        const char *driver = c == PC_ADRENO_QUALCOMM ? "Qualcomm's driver, "
                             : c == PC_ADRENO_TURNIP ? "Turnip, "
                             : c == PC_APPLE         ? "MoltenVK, "
                                                     : "";
        snprintf(p->cls, sizeof p->cls, "%s GPU (%s%s%s%s)", tile ? "tile-based" : "immediate-mode",
                 vendor ? vendor : "", vendor ? ", " : "", driver,
                 rhi_backend_kind_name(rhi_backend()));
    }
    makeText(p);
    /* the subpass read's probe as a phase of the run, where the device
       made its shape for this start's probe (rd_subpass_probe.c) */
    rd__subpass_probe_begin();

    /* the start line: the blend as rd__dst_init will set it (the ask read
     * now, as rd__gpu_init read it), robust access as the backend made the
     * device */
    const int asked = rd__dst_asked_env();
    const bool exact = (asked == RD_BLEND_EXACT_ATTACHMENT && lim->rasterOrderAttachment) ||
                       (asked == RD_BLEND_EXACT_STORAGE && (lim->fragmentInterlock || lim->rov));
    /* Turnip: the Mesa version its driverInfo names, which a report of the
     * extended set's sliver (issue 163) is compared by; the plain set stays
     * for every Turnip whatever it is (rd_pipeline.c rd__vu_set_choose) */
    char turnip[112];
    rd__turnip_note(lim, turnip, sizeof turnip);
    /* the ask is [dev] blend's, or GS state as shader data's (rd_uber.c) */
    const char *blendAsk = getenv("ICO_RD_BLEND");
    const char *exactMark = blendAsk && blendAsk[0] ? " ([dev])" : " (GS state as shader data)";
    rd__log(
        "profile: %s: blend %s%s; fog local %s%s; DATE %s%s; depth stores %s%s; blur fold "
        "%s%s; glow fold %s%s; robust access %s; local read %s; uint views %s%s; alpha plan "
        "%s%s; fx plan "
        "%s%s; fx local read %s%s; VU planes %s%s; shadow count %s%s; shadow edges: %s%s; "
        "pipelines the start-up set%s%s%s; %s; %s; %s%s%s",
        p->cls, exact ? rd__blend_exact_name(asked) : "fixed-function", exact ? exactMark : "",
        p->fogLocal ? "on" : "off", mark(p, RD_PROFILE_FOG_LOCAL),
        p->dateStencil ? "stencil" : "snapshot", mark(p, RD_PROFILE_DATE_STENCIL), storeWords(p),
        mark(p, RD_PROFILE_STORE_PLAN), p->blurFold ? "on" : "off", mark(p, RD_PROFILE_BLUR_FOLD),
        p->glowFold ? "on" : "off", mark(p, RD_PROFILE_GLOW_FOLD),
        lim->robustText ? lim->robustText
        : c == PC_D3D11 ? "D3D11's own"
        : d3d           ? "D3D12's own"
                        : "off",
        d3d            ? "n/a"
        : subpass      ? "yes (the subpass read: a pass's colour with a depth target)"
        : p->localRead ? "yes"
                       : "no",
        uintWords(p), mark(p, UINT_BITS), p->alphaPlan ? "on" : "off",
        mark(p, RD_PROFILE_ALPHA_PLAN), p->fxPlan ? "on" : "off", mark(p, RD_PROFILE_FX_PLAN),
        p->fxDstLocal ? "on" : "off", mark(p, RD_PROFILE_FX_DST_LOCAL), planesWords(p),
        mark(p, RD_PROFILE_VU_PLANES), shadowWords(p), mark(p, RD_PROFILE_SHADOW_ONE), edgeWords(p),
        mark(p, RD_PROFILE_SHADOW_BSPLINE), p->carefulSet ? " (careful)" : "",
        p->localWords[0] ? "; desktop local read " : "", p->localWords, rd__uber_profile_words(),
        rd__aura_box_profile_words(), rd__pass_area_profile_words(), turnip,
        /* the device's plain VU set keeps the side bands off
         * (rd_pipeline.c rd__vu_policy_init, before this line) */
        g_rd.vuNoBeside ? "; side bands: off on this device's plain set (issue 163)" : "");
    if (notHere) {
        rd__log("profile: %s: not on this device, the flag stays off", notHere);
    }
}

void rd__profile_self_test_off(unsigned flag)
{
    RdProfile *p = &g_rd.profile;

    static const struct {
        unsigned bit;
        size_t offset;
        const char *name;
    } kFlags[] = {
        {RD_PROFILE_FOG_LOCAL, offsetof(RdProfile, fogLocal), "fog local"},
        {RD_PROFILE_DATE_STENCIL, offsetof(RdProfile, dateStencil), "DATE stencil"},
        {RD_PROFILE_STORE_PLAN, offsetof(RdProfile, storePlan), "depth store plan"},
        {RD_PROFILE_BLUR_FOLD, offsetof(RdProfile, blurFold), "blur fold"},
        {RD_PROFILE_UINT_WORK, offsetof(RdProfile, uintViewWork), "uint view (work)"},
        {RD_PROFILE_UINT_SCENE, offsetof(RdProfile, uintViewScene), "uint view (scene)"},
        {RD_PROFILE_ALPHA_PLAN, offsetof(RdProfile, alphaPlan), "alpha plan"},
        {RD_PROFILE_FX_PLAN, offsetof(RdProfile, fxPlan), "fx plan"},
        {RD_PROFILE_FX_DST_LOCAL, offsetof(RdProfile, fxDstLocal), "fx local read"},
        {RD_PROFILE_VU_PLANES, offsetof(RdProfile, vuPlanesFrac), "VU planes rule"},
        {RD_PROFILE_SHADOW_ONE, offsetof(RdProfile, shadowOne), "shadow count one draw"},
    };

    for (size_t i = 0; i < sizeof kFlags / sizeof kFlags[0]; i++) {
        bool *f = (bool *)((char *)p + kFlags[i].offset);
        if ((flag & kFlags[i].bit) && *f) {
            *f = false;
            p->selfTestOff |= (uint16_t)kFlags[i].bit;
            rd__log("profile: %s off (self-test)", kFlags[i].name);
        }
    }
    makeText(p);
}

void rd__profile_local_words(const char *words)
{
    RdProfile *p = &g_rd.profile;
    snprintf(p->localWords, sizeof p->localWords, "%s", words ? words : "");
    p->localProbe = false;
    makeText(p);
}

void rd__profile_probe_off(void)
{
    RdProfile *p = &g_rd.profile;

    static const struct {
        unsigned bit;
        size_t offset;
        const char *name;
    } kLocal[] = {
        {RD_PROFILE_FOG_LOCAL, offsetof(RdProfile, fogLocal), "fog local"},
        {RD_PROFILE_DATE_STENCIL, offsetof(RdProfile, dateStencil), "DATE stencil"},
        {RD_PROFILE_FX_DST_LOCAL, offsetof(RdProfile, fxDstLocal), "fx local read"},
    };

    for (size_t i = 0; i < sizeof kLocal / sizeof kLocal[0]; i++) {
        bool *f = (bool *)((char *)p + kLocal[i].offset);
        if (*f) {
            *f = false;
            p->probeOff |= (uint16_t)kLocal[i].bit;
            rd__log("profile: %s off (probe)", kLocal[i].name);
        }
    }
    makeText(p);
}

const char *rd__profile_text(void)
{
    return g_rd.profile.text;
}
